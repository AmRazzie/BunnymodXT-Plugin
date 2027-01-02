// [Plugins] Added start: this whole file is new, it isn't in the original Bunnymod XT.
#include "../stdafx.hpp"

#include "manager.hpp"

#include <rapidjson/document.h>
#include <rapidjson/prettywriter.h>
#include <rapidjson/stringbuffer.h>

#include "native_plugin.hpp"
#include "menu_bar.hpp"
#include "plugins_menu.hpp"
#include "script_plugin.hpp"

namespace Plugins
{
	namespace fs = std::filesystem;

	namespace
	{
		constexpr char SETTINGS_NAME[] = "settings.json";
		constexpr char ALL[] = "all";
		// In the order of HiddenCommands::Group.
		constexpr const char* HIDDEN_GROUPS[] = { "plugins", "bxt", "game" };
		// How long the unloaded native plugins stay in memory. Everything that the main thread was running when they were
		// unloaded is done at the next frame, and the time is for the other threads.
		constexpr int STOPPED_FRAMES = 2;
		constexpr std::chrono::milliseconds STOPPED_TIME(100);
		constexpr char SCRIPT_NAME[] = "main.lua";
		#ifdef _WIN32
		constexpr char LIBRARY_NAME[] = "plugin.dll";
		constexpr char OTHER_LIBRARY_NAME[] = "plugin.so";
		constexpr char THIS_SYSTEM[] = "Windows";
		#else
		constexpr char LIBRARY_NAME[] = "plugin.so";
		constexpr char OTHER_LIBRARY_NAME[] = "plugin.dll";
		constexpr char THIS_SYSTEM[] = "Linux";
		#endif

		bool Exists(const fs::path& path)
		{
			std::error_code ec;
			return fs::is_regular_file(path, ec);
		}
	}

	Manager::Manager(IEngine& engine, fs::path folder)
		: engine(engine)
		, folder(std::move(folder))
		, hooks(engine)
		, hidden(engine, hooks)
		, demo_data(engine, hooks)
		, mouse(engine, hooks)
		, menu_tools(engine, this->folder)
		, menu(std::make_unique<PluginsMenu>(*this))
		, menu_bar(std::make_unique<MenuBar>(*this))
		, menu_windows(std::make_unique<MenuWindows>(*this, this->folder / "windows.json"))
		, menu_pins(std::make_unique<MenuPins>(*this, this->folder / "pins.json"))
	{
		// Pins of one plugin can't take the pointer away from the menu of another one.
		mouse.may_take = [this](const Plugin& plugin, const Plugin& owner, std::string& error) {
			const bool open = &owner == &menu->Owner() ? menu->IsOpen() : owner.menu_is_open;
			// An older plugin doesn't tell when its menu opens, so only the command of its menu shows that.
			if (!open || plugin.built_in || plugin.menu_is_open || &plugin == opening || (!plugin.TellsMenu() && plugin.info.menu.empty()))
				return true;
			error = "the menu of another plugin has the pointer";
			return false;
		};
		mouse.intercept = [this](int code) { return menu_bar->TakeClick(code) || menu_pins->TakeClick(code) || menu_windows->TakeClick(code); };
		mouse.keys_off = [this] { return keys_off; };
		mouse.tell = [this](const Plugin* plugin, Event event, const char* text) {
			if (plugin == &menu->Owner()) {
				if (event == Event::KEY) {
					// A release can come after the menu has closed.
					if (menu->IsOpen())
						menu->OnKey(text, *mouse.CurrentKey());
				} else
					menu->Close();
				return;
			}
			for (auto& entry : entries)
				if (entry->plugin.get() == plugin) {
					if (event == Event::MOUSE_LOST)
						entry->plugin->menu_is_open = false;
					if (!entry->failed)
						Tell(*entry, event, text);
					break;
				}
			SweepAndResolveFailed();
		};
		demo_data.on_data = [this](const std::string& plugin, const std::string& data) { OnDemoData(plugin, data); };
		ReadSettings();
	}

	Manager::~Manager() = default;

	void Manager::Print(const std::string& text)
	{
		engine.Print(text + "\n");
	}

	Info Manager::ReadInfo(const fs::path& folder) const
	{
		Info info;
		info.folder = folder;
		info.name = folder.filename().u8string();

		for (const unsigned char c : info.name) {
			if (c >= 0x80 || (!std::isalnum(c) && c != '_' && c != '-')) {
				info.error = "the folder name can only have letters, digits, - and _";
				return info;
			}
		}
		if (Lower(info.name) == ALL) {
			info.error = "the commands use this name for all plugins, so rename the folder";
			return info;
		}

		const bool script = Exists(folder / SCRIPT_NAME);
		const bool library = Exists(folder / LIBRARY_NAME);
		if (script && library) {
			info.error = std::string("it has both ") + SCRIPT_NAME + " and " + LIBRARY_NAME;
			return info;
		}
		if (!script && !library) {
			if (Exists(folder / OTHER_LIBRARY_NAME)) {
				info.type = Type::NATIVE;
				info.error = std::string("it has no version for ") + THIS_SYSTEM;
				return info;
			}

			info.error = std::string("there's no ") + SCRIPT_NAME + " or " + LIBRARY_NAME + " in its folder";
			// Extracting an archive often makes a folder inside a folder.
			std::error_code ec;
			for (const auto& inner : fs::directory_iterator(folder, ec))
				if (Exists(inner.path() / SCRIPT_NAME) || Exists(inner.path() / LIBRARY_NAME)) {
					info.error += ". Move " + inner.path().filename().u8string() + " from it to bxt_plugins";
					break;
				}
			return info;
		}
		info.type = script ? Type::SCRIPT : Type::NATIVE;
		info.entry = folder / (script ? SCRIPT_NAME : LIBRARY_NAME);

		std::string json;
		if (ReadFile(folder / "plugin.json", json)) {
			rapidjson::Document document;
			document.Parse<rapidjson::kParseCommentsFlag | rapidjson::kParseTrailingCommasFlag>(json.c_str());
			if (document.HasParseError() || !document.IsObject()) {
				info.error = "plugin.json isn't valid JSON";
				return info;
			}

			const auto get = [&](const char* key) {
				const auto it = document.FindMember(key);
				return it != document.MemberEnd() && it->value.IsString() ? std::string(it->value.GetString()) : std::string();
			};
			info.version = get("version");
			info.author = get("author");
			info.description = get("description");
			info.menu = get("menu");
			info.title = get("title");

			const auto api = document.FindMember("api");
			if (api != document.MemberEnd() && api->value.IsInt())
				info.api = api->value.GetInt();
			if (api != document.MemberEnd() && (!api->value.IsInt() || api->value.GetInt() > API_VERSION))
				info.error = "it needs a newer version of Bunnymod XT";
		}

		return info;
	}

	std::vector<Info> Manager::Scan() const
	{
		std::vector<Info> found;

		std::error_code ec;
		for (fs::directory_iterator it(folder, ec), end; !ec && it != end; it.increment(ec)) {
			std::error_code type_ec;
			// Folders starting with a dot are made by other programs, like .git.
			if (it->is_directory(type_ec) && it->path().filename().u8string()[0] != '.')
				found.push_back(ReadInfo(it->path()));
		}

		std::sort(found.begin(), found.end(), [](const Info& a, const Info& b) { return a.name < b.name; });

		for (size_t i = 1; i < found.size(); ++i)
			for (size_t j = 0; j < i; ++j)
				if (found[i].error.empty() && found[j].error.empty() && Lower(found[i].name) == Lower(found[j].name))
					found[i].error = "its name only differs in upper and lower case from " + found[j].name;

		return found;
	}

	void Manager::ReadVariables(Entry& entry)
	{
		std::string json;
		if (!ReadFile(entry.plugin->info.folder / SETTINGS_NAME, json))
			return;

		rapidjson::Document document;
		document.Parse(json.c_str());
		if (document.HasParseError() || !document.IsObject()) {
			Print("Couldn't read the settings of " + entry.plugin->info.name + ", so its variables have their default values.");
			return;
		}
		for (const auto& member : document.GetObject())
			if (member.value.IsString())
				entry.saved[member.name.GetString()] = member.value.GetString();
	}

	void Manager::SaveVariables(Entry& entry)
	{
		// Variables that the plugin didn't add this time, for example because of an error, keep their saved values.
		auto values = entry.saved;
		for (const auto& variable : entry.variables) {
			const auto value = engine.CVarString(variable.second.cvar);
			if (value == variable.second.default_value)
				values.erase(variable.first);
			else
				values[variable.first] = value;
		}
		if (values == entry.saved)
			return;
		entry.saved = std::move(values);

		rapidjson::StringBuffer buffer;
		rapidjson::PrettyWriter<rapidjson::StringBuffer> writer(buffer);
		writer.StartObject();
		for (const auto& value : entry.saved) {
			writer.Key(value.first.c_str());
			writer.String(value.second.c_str());
		}
		writer.EndObject();

		const auto path = entry.plugin->info.folder / SETTINGS_NAME;
		std::ofstream file(path, std::ios::binary | std::ios::trunc);
		file << buffer.GetString() << '\n';
		file.close();
		if (!file && !entry.save_failed) {
			entry.save_failed = true;
			Print("Couldn't save " + path.u8string() + ", so its variables won't be remembered after restarting the game.");
		}
	}

	void Manager::Reset(const std::string& name)
	{
		if (Lower(name) == ALL) {
			for (const auto& info : Scan())
				if (Lower(info.name) != ALL)
					Reset(info.name);
			return;
		}

		if (const auto entry = Find(name)) {
			for (const auto& variable : entry->variables)
				engine.CVarSet(variable.second.cvar, variable.second.default_value);
			// Also forgets the variables that the plugin doesn't have anymore.
			entry->saved.clear();
			std::error_code ec;
			fs::remove(entry->plugin->info.folder / SETTINGS_NAME, ec);
			SaveVariables(*entry);
			Print("The variables of " + entry->plugin->info.name + " have their default values again.");
			return;
		}

		for (const auto& info : Scan()) {
			if (Lower(info.name) != Lower(name))
				continue;
			std::error_code ec;
			fs::remove(info.folder / SETTINGS_NAME, ec);
			for (auto& owner : value_owners)
				if (owner.second == info.name)
					owner.second.clear();
			Print("The variables of " + info.name + " will have their default values when it's loaded.");
			return;
		}
		Print("There's no plugin " + name + " in " + folder.u8string());
	}

	void Manager::ReadSettings()
	{
		std::string json;
		if (!ReadFile(folder / SETTINGS_NAME, json))
			return;

		rapidjson::Document document;
		document.Parse(json.c_str());
		if (document.HasParseError() || !document.IsObject())
			return;

		const auto read_names = [&](const char* key, std::set<std::string>& result) {
			const auto names = document.FindMember(key);
			if (names == document.MemberEnd() || !names->value.IsArray())
				return false;
			for (const auto& name : names->value.GetArray())
				if (name.IsString())
					result.insert(Lower(name.GetString()));
			return true;
		};

		// Older versions remembered the unloaded plugins instead, and loaded all others in the folder.
		std::set<std::string> unloaded;
		if (!read_names("loaded", remembered) && read_names("unloaded", unloaded)) {
			for (const auto& info : Scan())
				if (!unloaded.count(Lower(info.name)))
					remembered.insert(Lower(info.name));
			converted = true;
		}

		read_names("hidden_huds", hidden_huds);
		const auto keys = document.FindMember("keys_off");
		keys_off = keys != document.MemberEnd() && keys->value.IsBool() && keys->value.GetBool();

		const auto groups = document.FindMember("hidden");
		if (groups != document.MemberEnd() && groups->value.IsObject())
			for (size_t i = 0; i < std::size(HIDDEN_GROUPS); ++i) {
				const auto names = groups->value.FindMember(HIDDEN_GROUPS[i]);
				if (names != groups->value.MemberEnd() && names->value.IsArray())
					for (const auto& name : names->value.GetArray())
						if (name.IsString() && name.GetStringLength() > 0)
							hidden.patterns[Lower(name.GetString())] = static_cast<HiddenCommands::Group>(i);
			}

		const auto enable = document.FindMember("enabled");
		enable_at_start = enable != document.MemberEnd() && enable->value.IsBool() && enable->value.GetBool();
	}

	void Manager::SaveSettings(bool enable_next_time)
	{
		++changes;
		rapidjson::StringBuffer buffer;
		rapidjson::PrettyWriter<rapidjson::StringBuffer> writer(buffer);
		writer.StartObject();
		writer.Key("enabled");
		writer.Bool(enable_next_time);
		writer.Key("loaded");
		writer.StartArray();
		for (const auto& name : remembered)
			writer.String(name.c_str());
		writer.EndArray();
		writer.Key("hidden");
		writer.StartObject();
		for (size_t i = 0; i < std::size(HIDDEN_GROUPS); ++i) {
			writer.Key(HIDDEN_GROUPS[i]);
			writer.StartArray();
			for (const auto& pattern : hidden.patterns)
				if (static_cast<size_t>(pattern.second) == i)
					writer.String(pattern.first.c_str());
			writer.EndArray();
		}
		writer.EndObject();
		writer.Key("hidden_huds");
		writer.StartArray();
		for (const auto& name : hidden_huds)
			writer.String(name.c_str());
		writer.EndArray();
		writer.Key("keys_off");
		writer.Bool(keys_off);
		writer.EndObject();

		std::ofstream file(folder / SETTINGS_NAME, std::ios::binary | std::ios::trunc);
		file << buffer.GetString() << '\n';
		file.close();
		if (!file)
			Print("Couldn't save " + (folder / SETTINGS_NAME).u8string() + ", so this won't be remembered after restarting the game.");
	}

	void Manager::Restore()
	{
		if (restored)
			return;
		restored = true;

		// On Windows this keeps the numbers of Bunnymod XT's own variables right too.
		const DecimalPoint decimal_point;

		// Otherwise plugins that are added later would be in the converted list too.
		if (converted)
			SaveSettings(enabled || enable_at_start);
		converted = false;

		if (enable_at_start && !enabled)
			SetEnabled(true);
	}

	void Manager::SetEnabled(bool enable)
	{
		if (enable == enabled) {
			Print(enabled ? "Plugins are already on." : "Plugins are already off.");
			return;
		}

		enabled = enable;
		errors.clear();

		if (!enable) {
			// Saved first, in case a native plugin crashes the game while unloading.
			SaveSettings(false);
			UnloadAll();
			load_all_later = false;
			load_later.clear();
			conflicts.clear();
			asked.clear();
			Print("Plugins are off.");
			return;
		}

		std::error_code ec;
		if (!fs::is_directory(folder, ec)) {
			fs::create_directories(folder, ec);
			if (ec) {
				Print("Couldn't create the plugin folder " + folder.u8string() + ": " + ec.message());
				return;
			}
		}

		// If a native plugin crashes the game while loading, plugins will be off the next time.
		SaveSettings(false);
		LoadAll();
		SaveSettings(true);
	}

	void Manager::LoadAll()
	{
		if (!stopped.empty()) {
			// All of them together, so that the order of loading stays the same.
			load_all_later = true;
			return;
		}

		const auto found = Scan();
		bool any = false;
		for (const auto& info : found)
			if (remembered.count(Lower(info.name))) {
				any = true;
				if (std::find(asked.begin(), asked.end(), info.name) != asked.end())
					continue;
				Load(info);
			}

		ResolveConflicts();

		if (found.empty())
			Print("Plugins are on, but there are none in " + folder.u8string());
		else if (!any)
			Print("Plugins are on, but you haven't loaded any. Load one with bxt_plugins_load <name>, or all of them with"
				" bxt_plugins_load all. bxt_plugins_list shows their names.");
		// It could be from long ago.
		if (any)
			PrintToggles();
	}

	Manager::Entry* Manager::Find(const std::string& name)
	{
		for (auto& entry : entries)
			if (Lower(entry->plugin->info.name) == Lower(name))
				return entry.get();
		return nullptr;
	}

	bool Manager::Load(const std::string& name)
	{
		if (!enabled) {
			Print("Plugins are off. Turn them on with bxt_plugins_enable 1.");
			return false;
		}
		if (Lower(name) == ALL) {
			LoadEverything();
			return true;
		}

		for (const auto& info : Scan())
			if (Lower(info.name) == Lower(name)) {
				if (depth == 0 && remembered.insert(Lower(name)).second)
					SaveSettings(true);
				if (depth == 0)
					asked.erase(std::remove(asked.begin(), asked.end(), info.name), asked.end());
				const bool loaded = Load(info);
				if (depth == 0)
					ResolveConflicts();
				return loaded;
			}

		Print("There's no plugin " + name + " in " + folder.u8string());
		return false;
	}

	bool Manager::Load(const Info& info)
	{
		if (depth > 0) {
			Print("Plugins can't be loaded from inside of another plugin.");
			return false;
		}

		Remove(info.name);

		++changes;
		if (!info.error.empty()) {
			errors[info.name] = info.error;
			Print("Plugin " + info.name + " can't be loaded: " + info.error + ".");
			return false;
		}
		errors.erase(info.name);

		if (load_all_later)
			return true;
		if (std::any_of(stopped.begin(), stopped.end(), [&](const auto& plugin) { return Lower(plugin->info.name) == Lower(info.name); })) {
			if (std::find(load_later.begin(), load_later.end(), Lower(info.name)) == load_later.end())
				load_later.push_back(Lower(info.name));
			return true;
		}

		auto entry = std::make_unique<Entry>();
		if (info.type == Type::SCRIPT)
			entry->plugin = std::make_unique<ScriptPlugin>(*this, info);
		else
			entry->plugin = std::make_unique<NativePlugin>(*this, info);
		entry->plugin->hud_hidden = HudHidden(info.name);
		auto& added = *entry;
		entries.push_back(std::move(entry));

		std::string error;
		++depth;
		new_conflict.reset();
		ReadVariables(added);
		const bool loaded = added.plugin->Load(error) && !new_conflict;
		--depth;

		if (!loaded) {
			Fail(added, error);
			Sweep();
			return false;
		}

		added.loaded = true;
		Print("Loaded plugin " + info.name + (info.version.empty() ? "" : " " + info.version) + ".");
		if (on_change)
			on_change({ info.name, info.version, added.plugin->hash }, true);
		TellOthers(added, Event::PLUGIN_LOAD);
		Sweep();
		return true;
	}

	void Manager::TellOthers(const Entry& entry, Event event)
	{
		++depth;
		for (auto& other : entries) {
			if (other.get() == &entry || other->failed)
				continue;
			std::string error;
			const Timer timer(*this, other->times.other_events);
			if (!other->plugin->OnEvent(event, entry.plugin->info.name.c_str(), error) || new_conflict)
				Fail(*other, error);
		}
		--depth;
	}

	void Manager::UnloadEntry(Entry& entry)
	{
		++changes;
		// Nobody can ask for its functions anymore, but the plugins that already have them can still use them in the
		// event, to undo what they did with them.
		for (auto it = offered.begin(); it != offered.end();)
			it = it->second.plugin == entry.plugin.get() ? offered.erase(it) : std::next(it);
		if (entry.loaded) {
			new_conflict.reset();
			TellOthers(entry, Event::PLUGIN_UNLOAD);
		}

		// Failed plugins are in an unknown state, so don't run their code again.
		if (!entry.failed) {
			std::string error;
			++depth;
			if (!entry.plugin->OnEvent(Event::UNLOAD, "", error))
				Print("Plugin " + entry.plugin->info.name + " had an error while unloading: " + error);
			--depth;
		}

		new_conflict.reset();
		SaveVariables(entry);

		for (auto& command : commands)
			if (command.second.plugin == entry.plugin.get())
				command.second.plugin = nullptr;
		for (auto& name : names)
			if (name.second == entry.plugin.get())
				name.second = nullptr;

		measuring.erase(entry.plugin.get());
		mouse.Forget(*entry.plugin);
		menu_tools.Close(*entry.plugin, false);
		menu_windows->Forget(*entry.plugin);
		menu_pins->Forget(*entry.plugin);

		const Loaded loaded{ entry.plugin->info.name, entry.plugin->info.version, entry.plugin->hash };
		if (entry.plugin->Stop()) {
			stopped.push_back(std::move(entry.plugin));
			stopped_frames = 0;
			stopped_time = std::chrono::steady_clock::now();
		} else {
			entry.plugin.reset();
		}
		if (entry.loaded && on_change)
			on_change(loaded, false);
	}

	bool Manager::WillLoad(const std::string& name) const
	{
		return (load_all_later && remembered.count(Lower(name)))
			|| std::find(load_later.begin(), load_later.end(), Lower(name)) != load_later.end();
	}

	void Manager::DeleteStopped()
	{
		if (stopped.empty() || depth > 0)
			return;
		if (++stopped_frames < STOPPED_FRAMES || std::chrono::steady_clock::now() - stopped_time < STOPPED_TIME)
			return;

		stopped.clear();
		hooks.ForgetRemoved();

		const bool all = load_all_later;
		const auto names = std::move(load_later);
		load_all_later = false;
		load_later.clear();
		if (!enabled || (!all && names.empty()))
			return;

		// Like in SetEnabled(), in case a native plugin crashes the game while loading.
		SaveSettings(false);
		if (all) {
			LoadAll();
		} else {
			for (const auto& info : Scan())
				if (std::find(names.begin(), names.end(), Lower(info.name)) != names.end())
					Load(info);
			ResolveConflicts();
		}
		SaveSettings(true);
	}

	void Manager::LoadEverything()
	{
		if (depth > 0) {
			Print("Plugins can't be loaded from inside of another plugin.");
			return;
		}

		UnloadAll();
		conflicts.clear();
		asked.clear();
		for (const auto& info : Scan())
			remembered.insert(Lower(info.name));
		// Like in SetEnabled(), in case a native plugin crashes the game while loading.
		SaveSettings(false);
		LoadAll();
		SaveSettings(true);
	}

	void Manager::UnloadEverything()
	{
		if (depth > 0) {
			Print("Plugins can't be unloaded from inside of another plugin.");
			return;
		}

		// Saved first, in case a native plugin crashes the game while unloading.
		remembered.clear();
		SaveSettings(enabled || (!restored && enable_at_start));
		UnloadAll();
		load_all_later = false;
		load_later.clear();
		conflicts.clear();
		asked.clear();
		Print("Unloaded all plugins.");
	}

	bool Manager::Unload(const std::string& name)
	{
		if (Lower(name) == ALL) {
			UnloadEverything();
			return true;
		}

		// Saved first, in case a native plugin crashes the game while unloading. A plugin with an error isn't loaded,
		// but this keeps it from being tried again.
		const bool forgotten = depth == 0 && remembered.erase(Lower(name)) > 0;
		if (forgotten)
			SaveSettings(enabled || (!restored && enable_at_start));

		const bool removed = Remove(name);
		if (depth > 0)
			return false;
		load_later.erase(std::remove(load_later.begin(), load_later.end(), Lower(name)), load_later.end());
		asked.erase(std::remove_if(asked.begin(), asked.end(), [&](const auto& other) { return Lower(other) == Lower(name); }), asked.end());

		Print(removed || forgotten ? "Unloaded plugin " + name + "." : "Plugin " + name + " isn't loaded.");
		ResolveConflicts();
		return removed || forgotten;
	}

	void Manager::Reload(const std::string& name)
	{
		if (!enabled) {
			Print("Plugins are off. Turn them on with bxt_plugins_enable 1.");
			return;
		}
		if (depth > 0) {
			Print("Plugins can't be unloaded from inside of another plugin.");
			return;
		}

		const bool all = Lower(name) == ALL;
		std::vector<std::string> found;
		for (const auto& info : Scan())
			if (all ? Find(info.name) || WillLoad(info.name) : Lower(info.name) == Lower(name))
				found.push_back(info.name);
		if (found.empty()) {
			Print(all ? "No plugins are loaded." : "There's no plugin " + name + " in " + folder.u8string());
			return;
		}

		// They stay in the list of loaded plugins, so if the game is closed before the answer, they are loaded the next time.
		for (const auto& plugin : found) {
			load_later.erase(std::remove(load_later.begin(), load_later.end(), Lower(plugin)), load_later.end());
			Print(Remove(plugin) ? "Unloaded plugin " + plugin + "." : "Plugin " + plugin + " isn't loaded.");
			if (std::find(asked.begin(), asked.end(), plugin) == asked.end())
				asked.push_back(plugin);
		}
		AskToLoad();
	}

	void Manager::AskToLoad()
	{
		if (asked.empty())
			return;

		if (!answers_registered) {
			for (const auto answer : { "y", "n", "yes", "no" })
				engine.RegisterCommand(answer);
			answers_registered = true;
		}

		std::string plugins;
		for (size_t i = 0; i < asked.size(); ++i)
			plugins += std::string(i == 0 ? "" : i + 1 == asked.size() ? " and " : ", ") + asked[i];
		Print("Load " + plugins + " again? Y/N");
	}

	void Manager::AnswerToLoad(bool load)
	{
		const auto plugins = std::move(asked);
		asked.clear();
		if (load) {
			for (const auto& plugin : plugins)
				Load(plugin);
			return;
		}

		for (const auto& plugin : plugins) {
			remembered.erase(Lower(plugin));
			Print("Plugin " + plugin + " stays unloaded. Load it with bxt_plugins_load " + plugin + ".");
		}
		SaveSettings(true);
		ResolveConflicts();
	}

	bool Manager::Remove(const std::string& name)
	{
		auto entry = Find(name);
		if (!entry)
			return false;

		if (depth > 0) {
			Print("Plugins can't be unloaded from inside of another plugin.");
			return false;
		}

		UnloadEntry(*entry);
		entries.erase(std::find_if(entries.begin(), entries.end(), [&](const auto& e) { return e.get() == entry; }));
		Sweep();
		return true;
	}

	void Manager::UnloadAll()
	{
		// In the reverse order of loading.
		while (!entries.empty()) {
			UnloadEntry(*entries.back());
			entries.pop_back();
		}
	}

	void Manager::Fail(Entry& entry, const std::string& error)
	{
		++changes;
		entry.failed = true;
		if (new_conflict) {
			// The player is asked about it later, when all plugins are loaded.
			errors[new_conflict->plugin] = "it uses " + new_conflict->name + " like " + new_conflict->other;
			conflicts.push_back(*new_conflict);
			new_conflict.reset();
			return;
		}
		errors[entry.plugin->info.name] = error;
		Print("Plugin " + entry.plugin->info.name + " was turned off because of an error: " + error);
	}

	void Manager::Sweep()
	{
		if (depth > 0)
			return;

		// Other plugins can fail when they are told about it, so start again after each one.
		for (size_t i = entries.size(); i-- > 0;)
			if (entries[i]->failed) {
				UnloadEntry(*entries[i]);
				entries.erase(entries.begin() + i);
				i = entries.size();
			}
	}

	void Manager::SweepAndResolve()
	{
		if (depth > 0)
			return;
		Sweep();
		ResolveConflicts();
	}

	Manager::Timer::Timer(Manager& manager, double& seconds)
		: manager(manager)
		, seconds(seconds)
		, on(!manager.measuring.empty())
	{
		if (on) {
			outer_inside = manager.measured_inside;
			manager.measured_inside = 0;
			start = std::chrono::steady_clock::now();
		}
	}

	Manager::Timer::~Timer()
	{
		if (on) {
			const auto all = std::chrono::duration<double>(std::chrono::steady_clock::now() - start).count();
			seconds += all - manager.measured_inside;
			manager.measured_inside = outer_inside + all;
		}
	}

	void Manager::Measure(const Plugin& plugin, bool on)
	{
		if (!on) {
			measuring.erase(&plugin);
			return;
		}
		if (measuring.empty())
			for (auto& entry : entries)
				entry->times = {};
		measuring.insert(&plugin);
	}

	const Plugin* Manager::GetTimes(size_t index, Times& out) const
	{
		for (const auto& entry : entries)
			if (entry->loaded && !entry->failed && index-- == 0) {
				out = entry->times;
				return entry->plugin.get();
			}
		return nullptr;
	}

	void Manager::PrintFrom(const Plugin& plugin, const std::string& text)
	{
		const auto outer = printing;
		printing = &plugin;
		engine.Print(text);
		printing = outer;
	}

	void Manager::Tell(Entry& entry, Event event, const char* text)
	{
		std::string error;
		++depth;
		{
			const Timer timer(*this, entry.times.other_events);
			if (!entry.plugin->OnEvent(event, text, error) || new_conflict)
				Fail(entry, error);
		}
		--depth;
	}

	void Manager::OnDemoStart()
	{
		demo_data.Reset();
		for (auto& entry : entries)
			entry->demo_start = true;
	}

	void Manager::UpdateDemo()
	{
		if (depth > 0 || entries.empty())
			return;

		const auto now = engine.PlayingDemo() ? Event::DEMO_PLAY : engine.RecordingDemo() ? Event::DEMO_RECORD : Event::DEMO_STOP;
		for (size_t i = 0; i < entries.size(); ++i) {
			auto& entry = *entries[i];
			const bool start = std::exchange(entry.demo_start, false) && now != Event::DEMO_STOP;
			if (entry.failed || (entry.demo == now && !start))
				continue;
			// Set first, because the plugin can write to the demo from the event.
			entry.demo = now;
			Tell(entry, now);
		}
		SweepAndResolveFailed();
	}

	bool Manager::WriteDemo(const Plugin& plugin, const void* data, size_t size)
	{
		if (!engine.RecordingDemo() || size > DemoData::MAX_SIZE)
			return false;
		for (const auto& entry : entries)
			if (entry->plugin.get() == &plugin) {
				if (entry->demo != Event::DEMO_RECORD || entry->demo_start)
					return false;
				demo_data.Write(plugin.info.name, data, size);
				return true;
			}
		return false;
	}

	void Manager::OnDemoData(const std::string& plugin, const std::string& data)
	{
		// This comes from the engine, so it can't be inside of a plugin, unless that does something strange.
		if (depth > 0)
			return;
		UpdateDemo();
		const auto entry = Find(plugin);
		if (!entry || entry->failed || entry->demo != Event::DEMO_PLAY)
			return;
		demo_block = &data;
		Tell(*entry, Event::DEMO_DATA);
		demo_block = nullptr;
		SweepAndResolveFailed();
	}

	void Manager::SweepAndResolveFailed()
	{
		if (std::any_of(entries.begin(), entries.end(), [](const auto& entry) { return entry->failed; }))
			SweepAndResolve();
	}

	bool Manager::MenuUsable(const Plugin& plugin) const
	{
		return plugin.built_in || (!keys_off && !plugin.hud_hidden && !engine.MapName().empty());
	}

	bool Manager::MenuOpen(Plugin& plugin, bool open)
	{
		plugin.says_menu = true;
		mouse.Log(Mouse::Name(&plugin) + (open ? " opens its menu" : " closes its menu"));
		if (!open) {
			plugin.menu_is_open = false;
			return true;
		}
		if (!MenuUsable(plugin))
			return false;
		mouse.Stay(plugin);
		CloseMenus(&plugin);
		plugin.menu_is_open = true;
		return true;
	}

	void Manager::CloseMenu(const Plugin& plugin)
	{
		for (auto& entry : entries)
			if (entry->plugin.get() == &plugin) {
				mouse.Log(Mouse::Name(&plugin) + "'s window is closed with its cross");
				entry->plugin->menu_is_open = false;
				mouse.Close(plugin);
			}
	}

	void Manager::CloseMenus(const Plugin* keep)
	{
		if (keep != &menu->Owner())
			menu->Toggle(false);
		for (auto& entry : entries) {
			auto& plugin = *entry->plugin;
			// Older plugins don't tell, so all of them that have a menu are asked to close it.
			if (&plugin == keep || !(plugin.menu_is_open || mouse.Owner() == &plugin || (!plugin.TellsMenu() && !plugin.info.menu.empty())))
				continue;
			plugin.menu_is_open = false;
			mouse.Close(plugin);
		}
	}

	const Plugin* Manager::CurrentMenu() const
	{
		if (menu->IsOpen())
			return &menu->Owner();
		for (const auto& entry : entries)
			if (!entry->failed && entry->plugin->menu_is_open && MenuUsable(*entry->plugin))
				return entry->plugin.get();
		// For older plugins, the one with the pointer and a menu is it.
		const auto owner = mouse.Owner();
		return owner && !owner->TellsMenu() && !owner->info.menu.empty() && MenuUsable(*owner) ? owner : nullptr;
	}

	std::vector<Manager::MenuItem> Manager::MenuItems() const
	{
		std::vector<MenuItem> items = { { &menu->Owner(), "bxt_plugins_menu", "Plugins" } };
		for (const auto& entry : entries) {
			const auto& plugin = *entry->plugin;
			if (!entry->loaded || entry->failed || plugin.info.menu.empty() || !MenuUsable(plugin))
				continue;
			auto title = plugin.info.title;
			if (title.empty()) {
				title = plugin.info.name;
				title[0] = static_cast<char>(std::toupper(static_cast<unsigned char>(title[0])));
			}
			items.push_back({ &plugin, plugin.info.menu, title });
		}
		return items;
	}

	void Manager::DrawOverlay()
	{
		menu->Draw();
		menu_pins->Draw();
		menu_bar->Draw();
		mouse.Draw(menu_tools.settings.values.cursor_size);
		menu_windows->EndFrame();
		menu_pins->EndFrame();
		menu_tools.EndFrame();
	}

	void Manager::ResetMenuPlaces()
	{
		menu_windows->ResetPlaces();
		menu_pins->ResetPlaces();
		menu_tools.settings.values.x = menu_tools.settings.values.y = -1;
		menu_tools.settings.Save();
	}

	void Manager::DrawLabels()
	{
		// A plugin that calls this from an event would get it again and again.
		if (depth == 0)
			Dispatch(Event::LABELS);
	}

	void Manager::Dispatch(Event event, const char* text)
	{
		if (event == Event::FRAME) {
			DeleteStopped();
			if (!hidden.Update())
				Print("Commands can't be hidden in this version of the game.");
		}

		if (entries.empty()) {
			if (event == Event::FRAME)
				mouse.Frame();
			return;
		}

		if (event == Event::FRAME) {
			if (!demo_data.Update())
				Print("Plugins can't read their data from demos in this version of the game.");
			UpdateDemo();
			mouse.Frame();
		}

		bool failed = false;
		++depth;
		// The list can't change while depth is above zero.
		for (auto& entry : entries) {
			if (entry->failed)
				continue;
			// Native plugins can draw without the functions of the API, so they don't get these at all.
			if (entry->plugin->hud_hidden && entry->plugin->info.type == Type::NATIVE
				&& (event == Event::HUD || event == Event::LABELS || event == Event::WORLD))
				continue;

			if (event == Event::WORLD) {
				// Every plugin starts with the same settings, no matter what the previous one did.
				engine.SetRenderMode(RenderMode::ADD);
				engine.SetColor({ 1, 1, 1, 1 });
				engine.SetLineWidth(1);
			}

			auto& times = entry->times;
			auto& seconds = event == Event::HUD || event == Event::LABELS ? times.hud : event == Event::WORLD ? times.world
				: event == Event::FRAME ? times.frame : times.other_events;
			std::string error;
			const Timer timer(*this, seconds);
			const bool ok = entry->plugin->OnEvent(event, text, error) && !new_conflict;
			// What's left if the plugin has forgotten the end of a pinned menu.
			if (event == Event::HUD || event == Event::LABELS)
				menu_pins->End(*entry->plugin);
			if (event == Event::HUD || event == Event::LABELS)
				menu_tools.Close(*entry->plugin, ok && !entry->plugin->hud_hidden);
			if (!ok) {
				Fail(*entry, error);
				failed = true;
			}
		}
		--depth;

		if (event == Event::FRAME && depth == 0) {
			// The values can change in many ways, so check them once a second.
			const auto now = std::chrono::steady_clock::now();
			if (now - last_save >= std::chrono::seconds(1)) {
				last_save = now;
				for (auto& entry : entries)
					SaveVariables(*entry);
			}
		}

		if (failed)
			SweepAndResolve();
		else if (event == Event::MAP && depth == 0) {
			// These are easy to miss among everything that is printed when the game starts.
			PrintConflict();
			AskToLoad();
		}
	}

	bool Manager::Claim(Plugin& plugin, const std::string& name, std::string& error)
	{
		const bool sign = name[0] == '+' || name[0] == '-';
		const auto rest = name.substr(sign ? 1 : 0);
		// Names starting with a digit would mix up with the choices in Choose().
		if (rest.empty() || rest.size() > 64 || std::isdigit(static_cast<unsigned char>(rest[0]))
			|| !std::all_of(rest.begin(), rest.end(), [](unsigned char c) { return c < 0x80 && (std::isalnum(c) || c == '_'); })) {
			error = "names can only have letters, digits and _, and can't start with a digit";
			return false;
		}

		auto& owner = names[Lower(name)];
		if (owner && owner != &plugin) {
			error = name + " is also used by the plugin " + owner->info.name;
			if (!new_conflict)
				new_conflict = std::make_unique<Conflict>(Conflict{ plugin.info.name, owner->info.name, name });
			return false;
		}
		owner = &plugin;
		return true;
	}

	bool Manager::AddCommand(Plugin& plugin, const std::string& name, int handler, std::string& error)
	{
		if (!Claim(plugin, name, error))
			return false;

		const auto key = Lower(name);
		if (!commands.count(key) && !engine.RegisterCommand(name)) {
			names.erase(key);
			error = "couldn't add the command " + name + ", the game or Bunnymod XT already uses this name";
			return false;
		}
		commands[key] = { &plugin, handler };
		return true;
	}

	CVar* Manager::AddCVar(Plugin& plugin, const std::string& name, const std::string& default_value, std::string& error)
	{
		if (name[0] == '+' || name[0] == '-') {
			error = "names of variables can't start with + or -";
			return nullptr;
		}
		if (!Claim(plugin, name, error))
			return nullptr;

		const auto key = Lower(name);
		const auto cvar = commands.count(key) ? nullptr : engine.RegisterCVar(name, default_value);
		if (!cvar) {
			if (!commands.count(key) || !commands[key].plugin)
				names.erase(key);
			error = "couldn't add the variable " + name + ", the game or Bunnymod XT already uses this name";
			return nullptr;
		}

		const auto entry = Find(plugin.info.name);
		// After reloading the plugin the variable still has its value.
		auto& owner = value_owners[key];
		if (owner != plugin.info.name) {
			owner = plugin.info.name;
			const auto saved = entry->saved.find(name);
			const auto& value = saved != entry->saved.end() ? saved->second : default_value;
			if (engine.CVarString(cvar) != value)
				engine.CVarSet(cvar, value);
		}
		entry->variables[name] = { cvar, default_value };
		return cvar;
	}

	bool Manager::Offer(const Plugin& plugin, const std::string& name, int version, const void* functions)
	{
		return functions && !name.empty() && offered.try_emplace(name, Offered{ &plugin, version, functions }).second;
	}

	const void* Manager::Request(const std::string& name, int min_version) const
	{
		const auto it = offered.find(name);
		return it != offered.end() && it->second.version >= min_version ? it->second.functions : nullptr;
	}

	void Manager::ResolveConflicts()
	{
		const auto pending = std::move(conflicts);
		conflicts.clear();
		for (const auto& conflict : pending) {
			if (Find(conflict.plugin) || !remembered.count(Lower(conflict.plugin)))
				continue;
			if (Find(conflict.other)) {
				conflicts.push_back(conflict);
				continue;
			}
			for (const auto& info : Scan())
				if (info.name == conflict.plugin)
					Load(info);
		}
		PrintConflict();
	}

	void Manager::PrintConflict()
	{
		if (conflicts.empty())
			return;

		if (!choices_registered) {
			engine.RegisterCommand("1");
			engine.RegisterCommand("2");
			choices_registered = true;
		}

		const auto& conflict = conflicts.front();
		Print("");
		Print("PLUGIN CONFLICT: " + conflict.other + " and " + conflict.plugin + " both use " + conflict.name
			+ ", so only one of them can be loaded.");
		Print("Type a number to choose which plugin to disable:");
		Print("  1 - disable " + conflict.other + " (loaded now)");
		Print("  2 - disable " + conflict.plugin + " (not loaded now)");
	}

	void Manager::Choose(int number)
	{
		if (conflicts.empty()) {
			Print("There are no plugin conflicts to choose from.");
			return;
		}

		const auto name = number == 1 ? conflicts.front().other : conflicts.front().plugin;
		Print("Disabled plugin " + name + ". You can load it again with bxt_plugins_load " + name + ".");
		Unload(name);
	}

	void Manager::OnCommand(const std::vector<std::string>& args)
	{
		if (args.empty())
			return;

		if (args[0] == "1" || args[0] == "2") {
			if (depth == 0)
				Choose(args[0] == "1" ? 1 : 2);
			return;
		}

		// The engine ignores the case of commands.
		const auto name = Lower(args[0]);
		const bool yes = name == "y" || name == "yes";
		const bool no = name == "n" || name == "no";
		if ((yes || no) && !asked.empty()) {
			if (depth == 0)
				AnswerToLoad(yes);
			return;
		}

		const auto it = commands.find(name);
		if (it == commands.end()) {
			// The engine doesn't let these be removed after the question, so this is what it would say.
			if (yes || no)
				Print("Unknown command: " + args[0]);
			return;
		}

		const auto command = it->second;
		if (!command.plugin) {
			Print("The plugin with the command " + args[0] + " isn't loaded.");
			return;
		}

		for (auto& entry : entries) {
			if (entry->plugin.get() != command.plugin || entry->failed)
				continue;

			std::string error;
			bool ok;
			++depth;
			{
				const Timer timer(*this, entry->times.commands);
				const auto outer = std::exchange(opening, !entry->plugin->TellsMenu() && name == Lower(entry->plugin->info.menu) ? command.plugin : opening);
				ok = entry->plugin->OnCommand(command.handler, { args.begin() + 1, args.end() }, error);
				opening = outer;
			}
			--depth;
			if (!ok || new_conflict) {
				Fail(*entry, error);
				SweepAndResolve();
			}
			return;
		}
	}

	void Manager::OnEngineUnload()
	{
		// This isn't saved, because the player didn't turn the plugins off.
		enable_at_start = enabled || (!restored && enable_at_start);
		restored = false;
		enabled = false;
		errors.clear();
		UnloadAll();
		hidden.OnEngineUnload();
		demo_data.OnEngineUnload();
		mouse.OnEngineUnload();
		menu->Close();
		load_all_later = false;
		load_later.clear();
		commands.clear();
		names.clear();
		value_owners.clear();
		conflicts.clear();
		choices_registered = false;
		asked.clear();
		answers_registered = false;
	}

	std::vector<Manager::Loaded> Manager::GetLoaded() const
	{
		std::vector<Loaded> loaded;
		for (const auto& entry : entries)
			if (!entry->failed)
				loaded.push_back({ entry->plugin->info.name, entry->plugin->info.version, entry->plugin->hash });
		return loaded;
	}

	std::string Manager::State(const Info& info)
	{
		if (Find(info.name))
			return "loaded";
		if (WillLoad(info.name))
			return "will be loaded in a moment";
		if (!info.error.empty())
			return "can't be loaded, " + info.error;
		const auto error = errors.find(info.name);
		if (error != errors.end() && remembered.count(Lower(info.name)))
			return "error, " + error->second;
		return "not loaded, load it with bxt_plugins_load " + info.name;
	}

	std::vector<Manager::Listed> Manager::List() const
	{
		std::vector<Listed> list;
		for (auto& info : Scan()) {
			const auto name = Lower(info.name);
			const bool on = remembered.count(name) != 0;
			const bool loaded = std::any_of(entries.begin(), entries.end(), [&](const auto& entry) { return Lower(entry->plugin->info.name) == name; });
			const auto error = errors.find(info.name);
			const auto reason = !info.error.empty() ? info.error : !loaded && error != errors.end() ? error->second : "";
			list.push_back({ std::move(info), on, loaded, reason });
		}
		std::sort(list.begin(), list.end(), [](const Listed& a, const Listed& b) { return Lower(a.info.name) < Lower(b.info.name); });
		return list;
	}

	std::vector<Manager::Setting> Manager::Settings(const std::string& name) const
	{
		std::vector<Setting> settings;
		for (const auto& entry : entries)
			if (entry->plugin->info.name == name)
				for (const auto& variable : entry->variables)
					settings.push_back({ variable.first, variable.second.cvar, variable.second.default_value });
		return settings;
	}

	void Manager::PrintList()
	{
		auto found = Scan();
		std::sort(found.begin(), found.end(), [](const Info& a, const Info& b) { return Lower(a.name) < Lower(b.name); });

		std::string loaded, not_loaded;
		for (const auto& info : found) {
			const auto state = State(info);
			const auto line = "\n - " + info.name + (info.version.empty() ? "" : " " + info.version);
			if (Find(info.name) || WillLoad(info.name))
				loaded += line + (Find(info.name) ? "" : " (" + state + ")") + (hidden_huds.count(Lower(info.name)) ? " (HUD hidden)" : "");
			else if (state.compare(0, 10, "not loaded") == 0)
				not_loaded += line;
			else
				not_loaded += line + " (error, see bxt_plugins_info " + info.name + ")";
		}

		if (!enabled)
			Print("Plugins are off. Turn them on with bxt_plugins_enable 1.");
		if (found.empty())
			Print("There are no plugins in " + folder.u8string());
		if (!loaded.empty())
			Print("Loaded Plugins:" + loaded);
		if (!not_loaded.empty())
			Print("Unloaded Plugins:" + not_loaded);
		PrintToggles();
		PrintConflict();
		AskToLoad();
	}

	void Manager::PrintInfo(const std::string& name)
	{
		const bool all = Lower(name) == ALL;
		bool any = false;
		for (const auto& info : Scan()) {
			if (!all && Lower(info.name) != Lower(name))
				continue;
			any = true;
			Print(info.name + ":");
			const auto line = [&](const char* title, const std::string& text) {
				if (!text.empty())
					Print(std::string("  ") + title + ": " + text);
			};
			line("State", State(info));
			line("HUD", HudHidden(info.name) ? "hidden" : "");
			line("Version", info.version);
			line("Author", info.author);
			line("Description", info.description);
			line("Type", info.entry.empty() ? "" : info.type == Type::SCRIPT ? "script" : "native");
			line("Folder", info.folder.u8string());
		}
		if (!any)
			Print(all ? "There are no plugins in " + folder.u8string() : "There's no plugin " + name + " in " + folder.u8string());
	}

	void Manager::GroupHidden()
	{
		using Group = HiddenCommands::Group;
		const auto group = [&](const std::string& name) {
			if (names.count(Lower(name)))
				return Group::PLUGINS;
			const auto start = name.find_first_not_of("+-_");
			return start != std::string::npos && Lower(name).compare(start, 4, "bxt_") == 0 ? Group::BXT : Group::GAME;
		};
		for (auto& pattern : hidden.patterns) {
			// Where most of the names are from. If nothing has the name now, for example because its plugin isn't loaded,
			// it stays in the group from last time.
			std::array<int, static_cast<size_t>(Group::COUNT)> counts{};
			for (const auto& name : hidden.FindInGame(pattern.first))
				++counts[static_cast<size_t>(group(name))];
			const auto most = std::max_element(counts.begin(), counts.end());
			if (*most > 0)
				pattern.second = static_cast<Group>(most - counts.begin());
			else if (pattern.second == Group::COUNT)
				pattern.second = group(pattern.first);
		}
	}

	void Manager::Hide(const std::string& name)
	{
		const auto key = Lower(name);
		if (key.empty() || !std::all_of(key.begin(), key.end(), [](unsigned char c) { return c > ' ' && c < 0x7F && c != '"'; })) {
			Print("Names of commands can't have spaces or special letters.");
			return;
		}
		if (const auto pattern = hidden.Find(key.c_str())) {
			Print(name + " is already hidden" + (*pattern == key ? "." : " by " + *pattern + "."));
			return;
		}

		const auto count = hidden.FindInGame(key).size();
		hidden.patterns[key] = HiddenCommands::Group::COUNT;
		hidden.Update();
		if (hidden.Failed()) {
			hidden.patterns.erase(key);
			Print("Couldn't hide " + name + ", because commands can't be hidden in this version of the game.");
			return;
		}
		GroupHidden();
		SaveSettings(enabled || (!restored && enable_at_start));

		if (count == 0)
			Print("Nothing is called " + name + " now, but it will be hidden if it's added later.");
		else if (key.find('*') != std::string::npos)
			Print("Hid " + std::to_string(count) + (count == 1 ? " name" : " names") + " that match " + name + ". They still work.");
		else
			Print("Hid " + name + ". It still works.");
		Print("Show it again with _bxt_plugins_unhide " + name + ".");
	}

	void Manager::Unhide(const std::string& name)
	{
		const auto key = Lower(name);
		if (key == ALL && !hidden.patterns.count(key)) {
			hidden.patterns.clear();
			Print("Nothing is hidden anymore.");
		} else if (hidden.patterns.erase(key)) {
			const auto pattern = hidden.Find(key.c_str());
			Print(pattern ? name + " is still hidden by " + *pattern + "." : name + " is shown again.");
		} else {
			const auto pattern = hidden.Find(key.c_str());
			Print(pattern ? name + " is hidden by " + *pattern + ". Show all of them with _bxt_plugins_unhide " + *pattern + "."
				: name + " isn't hidden.");
			return;
		}
		GroupHidden();
		SaveSettings(enabled || (!restored && enable_at_start));
	}

	bool Manager::HudHidden(const std::string& name) const
	{
		return hidden_huds.count(ALL) || hidden_huds.count(Lower(name));
	}

	void Manager::SetHud(const std::string& name, std::optional<bool> show)
	{
		// It's easy to forget the name.
		if (!show && (name == "0" || name == "1")) {
			SetHud(ALL, name == "1");
			return;
		}

		const auto key = Lower(name);
		const bool all = key == ALL;
		std::string title = name;
		if (!all) {
			const auto found = Scan();
			const auto info = std::find_if(found.begin(), found.end(), [&](const Info& info) { return Lower(info.name) == key; });
			if (info != found.end()) {
				title = info->name;
			} else if (!hidden_huds.count(key)) {
				Print("There's no plugin " + name + " in " + folder.u8string());
				return;
			}
		}

		const bool now = show ? *show : hidden_huds.count(key) != 0;
		if (now)
			hidden_huds.erase(key);
		else
			hidden_huds.insert(key);
		for (auto& entry : entries)
			entry->plugin->hud_hidden = HudHidden(entry->plugin->info.name);
		SaveSettings(EnabledNextTime());

		if (!all) {
			Print("The HUD of " + title + " is " + (now ? "shown" : "hidden")
				+ (now && hidden_huds.count(ALL) ? " again after bxt_plugins_hud all 1, which shows the HUDs of all plugins." : "."));
			return;
		}
		std::string still;
		if (now)
			for (const auto& other : hidden_huds)
				still += (still.empty() ? "" : ", ") + other;
		Print(std::string("The HUDs of all plugins are ") + (now ? "shown" : "hidden")
			+ (still.empty() ? "." : ", except for the ones that you have hidden by name: " + still + "."));
	}

	void Manager::SetKeys(std::optional<bool> on)
	{
		keys_off = on ? !*on : !keys_off;
		SaveSettings(EnabledNextTime());
		Print(keys_off ? "The keybinds of all plugins are off. Turn them on with bxt_plugins_keys 1." : "The keybinds of all plugins are on.");
	}

	void Manager::PrintHiddenHuds()
	{
		std::string names;
		for (const auto& name : hidden_huds)
			if (name != ALL)
				names += "\n - " + name;
		if (hidden_huds.count(ALL))
			Print("The HUDs of all plugins are hidden. Show them with bxt_plugins_hud all 1.");
		if (!names.empty())
			Print("Hidden HUDs:" + names);
		else if (!hidden_huds.count(ALL))
			Print("No HUDs are hidden.");
	}

	void Manager::PrintToggles()
	{
		if (hidden_huds.count(ALL))
			Print("The HUDs of all plugins are hidden. Show them with bxt_plugins_hud all 1.");
		if (keys_off)
			Print("The keybinds of all plugins are off. Turn them on with bxt_plugins_keys 1.");
	}

	std::string Manager::WithoutPlugins(const std::string& text, int depth) const
	{
		// Aliases can run themselves.
		constexpr int MAX_DEPTH = 8;
		std::string result;
		for (size_t start = 0; start < text.size();) {
			// The same way as the engine finds the end of a command.
			bool quoted = false;
			size_t end = start;
			for (; end < text.size() && text[end] != '\n' && (quoted || text[end] != ';'); ++end)
				if (text[end] == '"')
					quoted = !quoted;
			const auto command = text.substr(start, end - start);
			const auto separator = end < text.size() ? text.substr(end, 1) : "";
			start = end + 1;

			std::string name;
			auto letter = std::find_if(command.begin(), command.end(), [](unsigned char c) { return c > ' '; });
			const bool in_quotes = letter != command.end() && *letter == '"';
			for (letter += in_quotes; letter != command.end() && (in_quotes ? *letter != '"' : static_cast<unsigned char>(*letter) > ' ' && *letter != '"'); ++letter)
				name += *letter;

			// Something that started before the keybinds were turned off has to end when the key is released.
			const auto owner = names.find(Lower(name));
			if (name.empty() || name[0] == '-') {
				result += command + separator;
				continue;
			}
			if (owner != names.end() && owner->second)
				continue;

			const auto alias = depth < MAX_DEPTH ? engine.FindAlias(name) : nullptr;
			if (alias) {
				const std::string before = alias;
				auto after = WithoutPlugins(before, depth + 1);
				if (after != before) {
					while (!after.empty() && (after.back() == '\n' || after.back() == ';'))
						after.pop_back();
					if (!after.empty())
						result += after + separator;
					continue;
				}
			}
			result += command + separator;
		}
		return result;
	}

	void Manager::PrintHidden()
	{
		if (hidden.patterns.empty()) {
			Print("Nothing is hidden.");
			return;
		}
		GroupHidden();
		constexpr const char* TITLES[] = { "Hidden from plugins", "Hidden from Bunnymod XT", "Hidden from the game" };
		for (size_t i = 0; i < std::size(TITLES); ++i) {
			std::string text;
			for (const auto& pattern : hidden.patterns)
				if (static_cast<size_t>(pattern.second) == i)
					text += "\n - " + pattern.first;
			if (!text.empty())
				Print(std::string(TITLES[i]) + ":" + text);
		}
	}
}
// [Plugins] Added end.
