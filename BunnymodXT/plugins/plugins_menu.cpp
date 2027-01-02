// [Plugins] Added start: this whole file is new, it isn't in the original Bunnymod XT.
#include "../stdafx.hpp"

#include "plugins_menu.hpp"

namespace Plugins
{
	namespace
	{
		using Align = Canvas::Align;

		constexpr Color Hex(unsigned color, float opacity = 1)
		{
			return { (color >> 16 & 0xFF) / 255.0f, (color >> 8 & 0xFF) / 255.0f, (color & 0xFF) / 255.0f, opacity };
		}
		constexpr Color SWITCH_OFF = Hex(0x616872), DARK = Hex(0x111214);
		constexpr float EDGE = MenuWindow::EDGE, BAR = 5;
		constexpr char COMMAND[] = "bxt_plugins_menu";
		// The steps of the slider for the size of the menus. The first one is the size that fits the window.
		constexpr float STEP = MenuSettings::SIZE_STEP, FIT = MenuSettings::MIN_SIZE - STEP;

		Color Mix(const Color& from, const Color& to, float part)
		{
			return { from.r + (to.r - from.r) * part, from.g + (to.g - from.g) * part, from.b + (to.b - from.b) * part, 1 };
		}

		Canvas::Area Cut(const Canvas::Area& a, const Canvas::Area& b)
		{
			const float left = std::max(a.x, b.x), top = std::max(a.y, b.y);
			return { left, top, std::max(std::min(a.x + a.width, b.x + b.width) - left, 0.0f), std::max(std::min(a.y + a.height, b.y + b.height) - top, 0.0f) };
		}

		bool Has(const Canvas::Area& area, float x, float y)
		{
			return x >= area.x && x < area.x + area.width && y >= area.y && y < area.y + area.height;
		}

		// What a key types, or nothing. The names are from KeyName().
		std::string Typed(const std::string& name, bool shift)
		{
			static const std::map<std::string, std::string> names = {
				{ "space", " " }, { "semicolon", ";" }, { "kp_ins", "0" }, { "kp_end", "1" }, { "kp_downarrow", "2" }, { "kp_pgdn", "3" },
				{ "kp_leftarrow", "4" }, { "kp_5", "5" }, { "kp_rightarrow", "6" }, { "kp_home", "7" }, { "kp_uparrow", "8" }, { "kp_pgup", "9" },
				{ "kp_del", "." }, { "kp_slash", "/" }, { "kp_minus", "-" }, { "kp_plus", "+" }, { "kp_mul", "*" },
			};
			const auto it = names.find(name);
			if (it == names.end() && name.size() != 1)
				return "";
			auto text = it != names.end() ? it->second : name;
			if (!shift || name.compare(0, 3, "kp_") == 0)
				return text;
			// The same as in the game's console.
			constexpr char NORMAL[] = "1234567890-=[]\\;',./", SHIFTED[] = "!@#$%^&*()_+{}|:\"<>?";
			if (const auto place = std::strchr(NORMAL, text[0]))
				text[0] = SHIFTED[place - NORMAL];
			else
				text[0] = static_cast<char>(std::toupper(static_cast<unsigned char>(text[0])));
			return text;
		}

		std::string Upper(std::string text)
		{
			for (auto& c : text)
				c = static_cast<char>(std::toupper(static_cast<unsigned char>(c)));
			return text;
		}

		// The pointer always belongs to a plugin, so the menu looks like one for it.
		class MenuOwner : public Plugin
		{
		public:
			explicit MenuOwner(Manager& manager) : Plugin(manager, {}) { built_in = true; }
			bool Load(std::string&) override { return true; }
			bool OnEvent(Event, const char*, std::string&) override { return true; }
			bool OnCommand(int, const std::vector<std::string>&, std::string&) override { return true; }
		};
	}

	PluginsMenu::PluginsMenu(Manager& manager)
		: manager(manager)
		, engine(manager.Engine())
		, owner(std::make_unique<MenuOwner>(manager))
		, tools(manager.GetMenuTools())
	{
	}

	PluginsMenu::~PluginsMenu() = default;

	void PluginsMenu::Toggle(std::optional<bool> wanted)
	{
		if (wanted.value_or(!open) == open)
			return;
		if (open) {
			manager.GetMouse().Hide(*owner);
			Close();
			return;
		}
		if (engine.MapName().empty()) {
			engine.Print("Load a map first.\n");
			return;
		}
		tools.Update(true);
		std::string error;
		manager.MenuOpen(*owner, true);
		if (!manager.GetMouse().Show(*owner, tools.settings.values.cursor_speed, error)) {
			engine.Print("The menu can't be opened: " + error + ".\n");
			return;
		}
		open = true;
		changes = -1;
		shift = false;
	}

	void PluginsMenu::Close()
	{
		if (!open)
			return;
		open = false;
		EndEdit(true);
		question.reset();
		drag = nullptr;
		release = nullptr;
		sliding.reset();
		choosing.reset();
		tools.changing = false;
		targets.clear();
		tools.settings.Save();
	}

	void PluginsMenu::Refresh()
	{
		tools.changing = drag != nullptr;
		tools.Update();
		if (std::exchange(changes, manager.Changes()) != manager.Changes())
			plugins = manager.List();
		if (!selected.empty() && !Selected())
			selected.clear();
		// If another plugin has taken the pointer, this is about to close.
		int x, y;
		std::string error;
		if (manager.GetMouse().Position(*owner, x, y))
			manager.GetMouse().Show(*owner, tools.settings.values.cursor_speed, error);
	}

	void PluginsMenu::Run(const std::string& command)
	{
		// Not at once, because plugins shouldn't come and go in the middle of a key.
		engine.RunCommand(command);
	}

	const Manager::Listed* PluginsMenu::Selected() const
	{
		for (const auto& plugin : plugins)
			if (plugin.info.name == selected)
				return &plugin;
		return nullptr;
	}

	bool PluginsMenu::Matches(const std::string& text) const
	{
		return search.empty() || Lower(text).find(Lower(search)) != std::string::npos;
	}

	void PluginsMenu::Scroll(List& list, int rows)
	{
		list.first = std::max(std::min(list.first + rows, list.count - list.visible), 0);
	}

	void PluginsMenu::StartEdit(const std::string& id, const std::string& text, std::function<void(const std::string&)> done)
	{
		edit = Edit{ id, text, text.size(), std::move(done) };
	}

	void PluginsMenu::EndEdit(bool keep)
	{
		const auto ended = std::exchange(edit, {});
		if (ended && keep && ended->done)
			ended->done(ended->text);
	}

	void PluginsMenu::EditKey(const std::string& name)
	{
		constexpr size_t MAX_LENGTH = 200;
		auto& text = edit->text;
		auto& caret = edit->caret;
		if (name == "enter" || name == "kp_enter" || name == "tab") {
			EndEdit(true);
			return;
		}
		if (name == "escape") {
			if (edit->id == "search")
				search.clear();
			EndEdit(false);
			return;
		}
		if (name == "backspace" && caret > 0)
			text.erase(--caret, 1);
		else if (name == "del" && caret < text.size())
			text.erase(caret, 1);
		else if (name == "leftarrow" && caret > 0)
			--caret;
		else if (name == "rightarrow" && caret < text.size())
			++caret;
		else if (name == "home")
			caret = 0;
		else if (name == "end")
			caret = text.size();
		else if (const auto typed = Typed(name, shift); !typed.empty() && text.size() < MAX_LENGTH)
			text.insert(caret++, typed);
		if (edit->id == "search" && search != text) {
			search = text;
			plugin_list.first = setting_list.first = 0;
		}
	}

	void PluginsMenu::Press()
	{
		// The last one is on top.
		const auto target = std::find_if(targets.rbegin(), targets.rend(), [&](const Target& target) { return Has(target.area, pointer_x, pointer_y); });
		const auto found = target != targets.rend() ? *target : Target{};
		// Also when the click was next to everything. Clicking the box again keeps the text in it.
		EndEdit(true);
		if (found.drag) {
			drag = found.drag;
			release = found.release;
			drag(pointer_x, pointer_y);
		} else if (found.click) {
			found.click();
		}
	}

	void PluginsMenu::OnKey(const std::string& name, Mouse::Key& key)
	{
		if (choosing && choosing->key.empty() && key.down) {
			ChooseKey(name, key);
			return;
		}
		if (name == "shift") {
			shift = key.down;
			key.kept = edit.has_value();
			return;
		}
		if (!key.down) {
			if (name == "mouse1" && drag) {
				drag = nullptr;
				if (const auto ended = std::exchange(release, nullptr))
					ended();
				sliding.reset();
				tools.settings.Save();
			}
			return;
		}

		int x, y;
		if (manager.GetMouse().Position(*owner, x, y)) {
			pointer_x = x / tools.Scale();
			pointer_y = y / tools.Scale();
		}
		if (name == "mouse1") {
			Press();
			return;
		}
		if (name == "mwheelup" || name == "mwheeldown") {
			const int rows = name == "mwheelup" ? -3 : 3;
			for (const auto list : { &plugin_list, &setting_list })
				if (!question && !drag && Has(list->area, pointer_x, pointer_y))
					Scroll(*list, rows);
			return;
		}
		if (edit) {
			key.kept = true;
			EditKey(name);
			return;
		}
		if (name == "escape") {
			key.kept = true;
			if (question)
				question.reset();
			else
				Toggle(false);
			return;
		}
		if (question && (name == "enter" || name == "kp_enter")) {
			key.kept = true;
			const auto answered = std::exchange(question, {});
			answered->yes();
			return;
		}
		if (name == "pgup" || name == "pgdn") {
			auto& list = Has(plugin_list.area, pointer_x, pointer_y) ? plugin_list : setting_list;
			Scroll(list, name == "pgup" ? -list.visible : list.visible);
			key.kept = true;
			return;
		}
		// Studio and HLinspect have their own pointer on this key.
		if (name == "alt")
			key.kept = true;
		if (name == "i" && !question) {
			key.kept = true;
			StartEdit("search", search, nullptr);
		}
	}

	void PluginsMenu::ChooseKey(const std::string& name, Mouse::Key& key)
	{
		// A click next to it also ends this. The names of keys that can't be used are like key200.
		key.kept = true;
		if (name == "escape" || name.compare(0, 5, "mouse") == 0 || name.compare(0, 6, "mwheel") == 0 || (name.size() > 3 && name.compare(0, 3, "key") == 0)) {
			choosing.reset();
			return;
		}
		if (name == "backspace" || name == "del") {
			choosing.reset();
			const auto old = engine.KeyFor(COMMAND);
			if (!old.empty())
				Run("unbind \"" + old + "\"");
			return;
		}
		choosing->key = name;
		// The game gives the key to TakeBinding() with what it does now. In demos it would open its own menu instead.
		key.kept = engine.PlayingDemo();
	}

	bool PluginsMenu::TakeBinding(const std::string& key, const char* binding)
	{
		if (!choosing || choosing->key != key)
			return false;
		choosing->binding = binding ? binding : "";
		return true;
	}

	void PluginsMenu::UseChosenKey()
	{
		if (!choosing || choosing->key.empty())
			return;
		const auto chosen = *std::exchange(choosing, {});
		const auto use = [this, key = chosen.key] {
			const auto old = engine.KeyFor(COMMAND);
			if (!old.empty() && Lower(old) != key)
				Run("unbind \"" + old + "\"");
			Run("bind \"" + key + "\" \"" + COMMAND + "\"");
		};
		if (chosen.binding && (chosen.binding->empty() || Lower(*chosen.binding) == COMMAND)) {
			use();
			return;
		}
		const auto title = Upper(chosen.key);
		question = Question{ "Use " + title + " for this menu?", chosen.binding ? title + " runs this now: " + *chosen.binding : title + " may already do something else.", "Use it", use };
	}

	bool PluginsMenu::Over(const Area& area) const
	{
		return !drag && Has(clips.empty() ? area : Cut(area, clips.back()), pointer_x, pointer_y);
	}

	void PluginsMenu::Click(const Area& area, std::function<void()> click)
	{
		targets.push_back({ clips.empty() ? area : Cut(area, clips.back()), std::move(click), nullptr, nullptr });
	}

	void PluginsMenu::Help(const Area& area, const std::string& text)
	{
		if (Over(area))
			help = text;
	}

	void PluginsMenu::Header(const Area& row, const std::string& name)
	{
		const auto& look = tools.settings.values;
		canvas->Fill({ row.x, row.y + 1, row.width, row.height - 2 }, Mix(look.background, look.accent, 0.15f), 0, true);
		canvas->Text({ row.x + 6, row.y, row.width - 12, row.height }, name, Font::MEDIUM_BOLD, look.accent);
	}

	void PluginsMenu::Name(const Area& row, const std::string& name, const std::string& about)
	{
		const auto& look = tools.settings.values;
		if (Over(row))
			canvas->Fill({ row.x, row.y, row.width, row.height - 1 }, Mix(look.background, look.control, 0.5f));
		Help(row, about);
		canvas->Text({ row.x + 6, row.y, row.width * 0.46f, row.height }, name, Font::MEDIUM, look.text);
		canvas->Fill({ row.x, row.y + row.height - 1, row.width, 1 }, { MenuTools::DIVIDER.r, MenuTools::DIVIDER.g, MenuTools::DIVIDER.b, 0.5f });
	}

	void PluginsMenu::Switch(const Area& area, bool on, bool usable, std::function<void()> click)
	{
		const auto& look = tools.settings.values;
		const Area box = { area.x + area.width - 36, area.y + area.height / 2 - 8, 30, 16 };
		canvas->Fill(box, on ? usable ? look.accent : Mix(look.background, look.accent, 0.5f) : SWITCH_OFF, 8);
		canvas->Circle(box.x + (on ? 22 : 8), box.y + 8, 10, on ? DARK : look.text);
		Click(area, std::move(click));
	}

	void PluginsMenu::SwitchRow(const Area& row, const std::string& name, const std::string& about, bool on, std::function<void()> click)
	{
		Name(row, name, about);
		Switch(row, on, true, std::move(click));
	}

	void PluginsMenu::Slider(const Area& row, const std::string& name, const std::string& about, float value, float min, float max, float step,
		const std::function<std::string(float)>& text, std::function<void(float)> set)
	{
		const auto& look = tools.settings.values;
		Name(row, name, about);
		if (sliding && sliding->name == name)
			value = sliding->value;
		const float x = row.x + row.width * 0.46f, width = row.width * 0.28f, middle = row.y + row.height / 2;
		const float part = std::max(std::min((value - min) / (max - min), 1.0f), 0.0f);
		canvas->Fill({ x, middle - 3, width, 6 }, look.control);
		canvas->Fill({ x, middle - 3, width * part, 6 }, look.accent);
		canvas->Circle(x + width * part, middle, 14, look.accent);
		canvas->Text({ x + width + 12, row.y, row.x + row.width - x - width - 18, row.height }, text(value), Font::MEDIUM, look.text, Align::RIGHT);

		// The value changes when the button is released. The size of the menu would move the slider away otherwise.
		const Area area = { x - 8, row.y, width + 16, row.height };
		targets.push_back({ clips.empty() ? area : Cut(area, clips.back()), nullptr, [=](float pointer, float) {
			const float place = std::max(std::min((pointer - x) / width, 1.0f), 0.0f);
			sliding = Sliding{ name, min + std::round(place * (max - min) / step) * step };
		}, [this, set = std::move(set)] { if (sliding) set(sliding->value); } });
	}

	void PluginsMenu::Button(const Area& area, const std::string& name, const std::string& about, std::function<void()> click, bool important)
	{
		const auto& look = tools.settings.values;
		const auto color = important ? look.accent : look.control;
		canvas->Fill(area, Over(area) ? Mix(color, look.text, 0.12f) : color, 4);
		canvas->Text({ area.x + 4, area.y, area.width - 8, area.height }, name,
			important ? Font::MEDIUM_BOLD : Font::MEDIUM, important ? DARK : look.text, Align::MIDDLE);
		Help(area, about);
		Click(area, std::move(click));
	}

	void PluginsMenu::TextBox(const Area& area, const std::string& id, const std::string& text, const std::string& empty, bool live,
		std::function<void(const std::string&)> done)
	{
		const auto& look = tools.settings.values;
		const auto font = Font::MEDIUM;
		const bool editing = edit && edit->id == id;
		canvas->Fill(area, Mix(look.background, { 0, 0, 0, 1 }, 0.3f), 4);
		canvas->Border(area, editing ? look.accent : Over(area) ? look.gray_text : look.border, 4);
		const Area inside = { area.x + 7, area.y, area.width - 14, area.height };
		if (!editing) {
			canvas->Text(inside, text.empty() ? empty : text, font, text.empty() ? look.gray_text : look.text);
		} else {
			// Long text moves to the left, so that the caret is always in the box.
			const float caret = canvas->TextWidth(edit->text.substr(0, edit->caret), font);
			const float moved = std::max(caret - inside.width + 2, 0.0f);
			canvas->PushClip(inside);
			canvas->Text({ inside.x - moved, inside.y, canvas->TextWidth(edit->text, font) + 10, inside.height }, edit->text, font, look.text);
			canvas->Fill({ inside.x + caret - moved, inside.y + inside.height / 2 - 8, 1, 16 }, look.accent);
			canvas->PopClip();
		}
		Click(area, [=] { StartEdit(id, text, live ? nullptr : done); });
	}

	float PluginsMenu::Paragraph(const Area& area, const std::string& text, const Color& color, int most_lines)
	{
		return MenuWindow::Paragraph(*canvas, area, text, color, 18 + Extra(), most_lines);
	}

	void PluginsMenu::DrawList(List& list, const Area& area, const std::vector<Row>& rows)
	{
		const auto& look = tools.settings.values;
		const float row_height = static_cast<float>(look.RowHeight());
		list.count = static_cast<int>(rows.size());
		list.visible = std::max(static_cast<int>(area.height / row_height), 1);
		list.area = area;
		Scroll(list, 0);
		const bool bar = list.count > list.visible;
		const float width = bar ? area.width - BAR - 3 : area.width;
		clips.push_back(area);
		canvas->PushClip(area);
		for (int i = 0; i < list.visible && list.first + i < list.count; ++i)
			rows[list.first + i]({ area.x, area.y + i * row_height, width, row_height });
		canvas->PopClip();
		clips.pop_back();
		if (!bar)
			return;

		const Area track = { area.x + area.width - BAR, area.y, BAR, list.visible * row_height };
		const float length = std::max(track.height * list.visible / list.count, 20.0f);
		const float way = track.height - length;
		canvas->Fill(track, look.control);
		const Area handle = { track.x, track.y + way * list.first / (list.count - list.visible), BAR, length };
		canvas->Fill(handle, look.gray_text);
		const float held = Has({ handle.x - 4, handle.y, handle.width + 8, handle.height }, pointer_x, pointer_y) ? pointer_y - handle.y : length / 2;
		targets.push_back({ { track.x - 4, track.y, track.width + 8, track.height }, nullptr, [=, &list](float, float y) {
			list.first = static_cast<int>(std::lround((y - held - track.y) / std::max(way, 1.0f) * (list.count - list.visible)));
			Scroll(list, 0);
		}, nullptr });
	}

	void PluginsMenu::DrawPlugins(const Area& area)
	{
		const auto& look = tools.settings.values;
		const float box_height = 24 + Extra();
		TextBox({ area.x, area.y, area.width, box_height }, "search", search, "Search (I)", true, nullptr);
		Help({ area.x, area.y, area.width, box_height }, "Finds plugins and their settings.");

		const auto row = [&](const std::string& name, const std::string& title, const Manager::Listed* plugin) {
			return [this, &look, name, title, plugin](const Area& row) {
				const bool chosen = selected == name;
				const Area box = { row.x, row.y + 1, row.width, row.height - 2 };
				if (chosen) {
					canvas->Fill(box, Mix(look.background, look.accent, 0.235f));
					canvas->Fill({ row.x, row.y + 1, 3, row.height - 2 }, look.accent);
				} else if (Over(box)) {
					canvas->Fill(box, look.control);
				}
				const bool grayed = plugin && (!plugin->on || !manager.IsEnabled());
				canvas->Text({ row.x + 9, row.y, row.width - (plugin ? 50 : 12), row.height }, title,
					chosen ? Font::MEDIUM_BOLD : Font::MEDIUM,
					plugin && !plugin->error.empty() && plugin->on ? MenuTools::BAD : chosen ? look.accent : grayed ? look.gray_text : look.text);
				Click(row, [this, name] {
					if (selected != name)
						setting_list.first = 0;
					selected = name;
				});
				if (!plugin)
					return;
				Help(row, !plugin->error.empty() && plugin->on ? "Error: " + plugin->error : plugin->info.description);
				const Area toggle = { row.x + row.width - 42, row.y, 42, row.height };
				Help(toggle, !manager.IsEnabled() ? "Plugins are off. Turn them on under Options." : plugin->on ? "Turns " + name + " off. Its settings are kept." : "Turns " + name + " on.");
				Switch(toggle, plugin->on, manager.IsEnabled(), [this, name, on = plugin->on] {
					selected = name;
					if (manager.IsEnabled())
						Run((on ? "bxt_plugins_unload " : "bxt_plugins_load ") + name);
				});
			};
		};
		std::vector<Row> rows = { row("", "Options", nullptr) };
		for (const auto& plugin : plugins) {
			bool found = Matches(plugin.info.name) || Matches(plugin.info.description);
			if (!found)
				for (const auto& setting : manager.Settings(plugin.info.name))
					if (Matches(setting.name)) {
						found = true;
						break;
					}
			if (found)
				rows.push_back(row(plugin.info.name, plugin.info.name, &plugin));
		}
		DrawList(plugin_list, { area.x, area.y + box_height + 4, area.width, area.height - box_height - 4 }, rows);
	}

	void PluginsMenu::DrawOptions(const Area& area)
	{
		auto& look = tools.settings.values;
		const float title = 30 + Extra();
		canvas->Text({ area.x + 4, area.y, area.width - 8, title }, "Options", Font::LARGE, look.text);
		std::vector<Row> rows;
		rows.push_back([this](const Area& row) { Header(row, "All plugins"); });
		rows.push_back([this](const Area& row) {
			const bool on = manager.IsEnabled();
			SwitchRow(row, "Plugins", "Turns the whole plugin system on or off. Command: bxt_plugins_enable", on, [this, on] {
				if (!on) {
					Run("bxt_plugins_enable 1");
					return;
				}
				question = Question{ "Turn off all plugins?", "You can turn them on again here. Their settings are kept.", "Turn off",
					[this] { Run("bxt_plugins_enable 0"); } };
			});
		});
		rows.push_back([this](const Area& row) {
			const bool on = !manager.HudHidden("all");
			SwitchRow(row, "Show what plugins draw", "Hides or shows everything that plugins draw. Command: bxt_plugins_hud all", on,
				[this, on] { Run(on ? "bxt_plugins_hud all 0" : "bxt_plugins_hud all 1"); });
		});
		rows.push_back([this](const Area& row) {
			const bool on = !manager.KeysOff();
			SwitchRow(row, "Plugin keybinds", "Turns off the keys of all plugins, for example during a run. Command: bxt_plugins_keys", on,
				[this, on] { Run(on ? "bxt_plugins_keys 0" : "bxt_plugins_keys 1"); });
		});
		rows.push_back([this](const Area& row) { Header(row, "Menus"); });
		rows.push_back([this, &look](const Area& row) {
			const auto screen = engine.Screen();
			const float fitting = MenuScale(screen.width, screen.height) * 100;
			Slider(row, "Menu size", "How big the menus are. Auto fits your resolution.", look.size ? static_cast<float>(look.size) : FIT, FIT, MenuSettings::MAX_SIZE, STEP,
				[=](float value) { return value == FIT ? "Auto (" + std::to_string(static_cast<int>(fitting)) + "%)" : std::to_string(static_cast<int>(value)) + "%"; },
				[&look](float value) { look.size = value == FIT ? 0 : static_cast<int>(value); });
		});
		const auto whole = [](const char* unit) { return [unit](float value) { return std::to_string(static_cast<int>(value)) + unit; }; };
		rows.push_back([this, &look, whole](const Area& row) {
			Slider(row, "Text size", "How big the letters are in all menus.", static_cast<float>(look.text_size), MenuSettings::MIN_TEXT, MenuSettings::MAX_TEXT, 1, whole(""), [&look](float value) { look.text_size = static_cast<int>(value); });
		});
		rows.push_back([this, &look, whole](const Area& row) {
			Slider(row, "Row height", "How high each row is. Lower rows fit more in the menu.", static_cast<float>(look.row_height), MenuSettings::MIN_ROW, MenuSettings::MAX_ROW, 1, whole(""),
				[&look](float value) { look.row_height = static_cast<int>(value); });
		});
		rows.push_back([this, &look, whole](const Area& row) {
			Slider(row, "Menu opacity", "How solid the menus are. Lower lets you see more of the game. Text stays solid.", static_cast<float>(look.opacity), MenuSettings::MIN_OPACITY, MenuSettings::MAX_OPACITY, 1, whole("%"),
				[&look](float value) { look.opacity = static_cast<int>(value); });
		});
		rows.push_back([this, &look, whole](const Area& row) {
			Slider(row, "Pin opacity", "The same for pinned menus. Headers and buttons can have their own, see bxt_plugins/menus.json.",
				static_cast<float>(look.pinned_opacity), MenuSettings::MIN_OPACITY, MenuSettings::MAX_OPACITY, 1, whole("%"),
				[&look](float value) { look.pinned_opacity = static_cast<int>(value); });
		});
		rows.push_back([this, &look](const Area& row) {
			Slider(row, "Cursor speed", "How fast the cursor moves in the menus.", look.cursor_speed, MenuSettings::MIN_SPEED, MenuSettings::MAX_SPEED, 0.1f,
				[](float value) { const int tenths = static_cast<int>(std::lround(value * 10)); return std::to_string(tenths / 10) + "." + std::to_string(tenths % 10); },
				[&look](float value) { look.cursor_speed = value; });
		});
		rows.push_back([this, &look, whole](const Area& row) {
			Slider(row, "Cursor size", "How big the cursor is in all menus.", static_cast<float>(look.cursor_size), MenuSettings::MIN_CURSOR, MenuSettings::MAX_CURSOR, MenuSettings::CURSOR_STEP, whole("%"),
				[&look](float value) { look.cursor_size = static_cast<int>(value); });
		});
		rows.push_back([this](const Area& row) {
			Name(row, "Key for this menu", "Click, and then press a key. Backspace takes the key away, and Esc cancels.");
			const auto key = engine.KeyFor(COMMAND);
			const Area box = { row.x + row.width * 0.5f, row.y + 2, row.width * 0.5f - 3, row.height - 5 };
			Button(box, choosing ? "Press a key..." : key.empty() ? "None" : Upper(key), "Click, and then press a key. Backspace takes the key away, and Esc cancels.",
				[this] { choosing = Choosing{}; }, choosing.has_value());
		});
		rows.push_back([this, &look](const Area& row) {
			Name(row, "Colors and more", "Open this file in a text editor. Changes show when you save it.");
			canvas->Text({ row.x + row.width * 0.46f, row.y, row.width * 0.54f - 6, row.height }, "bxt_plugins/" + tools.settings.path.filename().u8string(),
				Font::MEDIUM, look.gray_text, Align::RIGHT);
		});
		rows.push_back([this](const Area& row) { Header(row, "Corners, dragging and top bar"); });
		rows.push_back([this, &look, whole](const Area& row) {
			Slider(row, "Corner roundness", "How round the corners of menus and buttons are. 0 is square.", static_cast<float>(look.corner_roundness),
				0, MenuSettings::MAX_ROUNDNESS, 1, whole(""), [&look](float value) { look.corner_roundness = static_cast<int>(value); });
		});
		rows.push_back([this, &look](const Area& row) {
			SwitchRow(row, "Snapping", "Dragged menus stick to the edges of the screen and of each other.", look.snap != 0, [this, &look] {
				look.snap = !look.snap;
				tools.settings.Save();
			});
		});
		rows.push_back([this, &look](const Area& row) {
			Slider(row, "Grid size", "Dragged menus stay on a grid of this size.", static_cast<float>(look.grid_size), 0, MenuSettings::MAX_GRID, 4,
				[](float value) { return value == 0 ? std::string("Off") : std::to_string(static_cast<int>(value)); },
				[&look](float value) { look.grid_size = static_cast<int>(value); });
		});
		rows.push_back([this, &look](const Area& row) {
			SwitchRow(row, "Top bar", "The bar at the top while a menu is open, for switching between menus.", look.top_bar != 0, [this, &look] {
				look.top_bar = !look.top_bar;
				tools.settings.Save();
			});
		});
		rows.push_back([this, &look, whole](const Area& row) {
			Slider(row, "Top bar height", "How high the top bar is.", static_cast<float>(look.top_bar_height), MenuSettings::MIN_BAR, MenuSettings::MAX_BAR, 2,
				whole(""), [&look](float value) { look.top_bar_height = static_cast<int>(value); });
		});
		rows.push_back([this, &look, whole](const Area& row) {
			Slider(row, "Top bar gap", "The least room between the top bar and menus. If a menu is closer, all of them move down while the bar shows.",
				static_cast<float>(look.top_bar_gap), 0, MenuSettings::MAX_GAP, 2, whole(""), [&look](float value) { look.top_bar_gap = static_cast<int>(value); });
		});
		rows.push_back([this, &look](const Area& row) {
			Slider(row, "Top bar opacity", "How solid the top bar is. Lower lets you see more of the game.", static_cast<float>(look.top_bar_opacity), -1,
				MenuSettings::MAX_OPACITY, 1,
				[](float value) { return value < 0 ? std::string("Like menus") : std::to_string(static_cast<int>(value)) + "%"; },
				[&look](float value) { look.top_bar_opacity = value < 0 ? -1 : std::max(static_cast<int>(value), static_cast<int>(MenuSettings::MIN_OPACITY)); });
		});
		const float button = 28 + Extra();
		DrawList(setting_list, { area.x, area.y + title + 4, area.width, area.height - title - button - 10 }, rows);
		Button({ area.x, area.y + area.height - button, tools.TextWidth("Reset the look of menus", Font::MEDIUM) + 36, button }, "Reset the look of menus", "Sets everything under Menus and the colors to their normal values.", [this] {
			question = Question{ "Reset the look of menus?", "The size, colors and everything else under Menus get their normal values.", "Reset", [this] {
				const auto old = tools.settings.values;
				tools.settings.values = {};
				tools.settings.values.x = old.x;
				tools.settings.values.y = old.y;
				tools.settings.Save();
			} };
		});
		const float reset_width = tools.TextWidth("Reset the look of menus", Font::MEDIUM) + 36;
		Button({ area.x + reset_width + 4, area.y + area.height - button, tools.TextWidth("Reset menu positions", Font::MEDIUM) + 36, button },
			"Reset menu positions", "Puts all menus back where they start, also the pinned ones. Sizes and opacity stay.",
			[this] { manager.ResetMenuPlaces(); });
	}

	void PluginsMenu::DrawPlugin(const Area& area, const Manager::Listed& plugin)
	{
		const auto& look = tools.settings.values;
		const auto& name = plugin.info.name;
		const auto font = Font::MEDIUM;
		const auto about = plugin.info.version + (plugin.info.version.empty() || plugin.info.author.empty() ? "" : ", ") + (plugin.info.author.empty() ? "" : "by " + plugin.info.author);
		const float about_width = std::min(canvas->TextWidth(about, font) + 2, area.width / 2);
		canvas->Text({ area.x + 4, area.y, area.width - about_width - 16, 30 + Extra() }, name, Font::LARGE, look.text);
		canvas->Text({ area.x + area.width - about_width - 4, area.y, about_width, 30 + Extra() }, about, font, look.gray_text, Align::RIGHT);
		float y = area.y + 32 + Extra();
		const auto paragraph = [&](const std::string& text, const Color& color, int lines) {
			y += Paragraph({ area.x + 4, y, area.width - 8, 0 }, text, color, lines);
		};
		if (!plugin.info.description.empty())
			paragraph(plugin.info.description, look.gray_text, 2);
		if (!manager.IsEnabled())
			paragraph("Plugins are off. Turn them on under Options.", look.accent, 1);
		else if (plugin.on && !plugin.error.empty())
			paragraph("It can't be loaded: " + plugin.error + ".", MenuTools::BAD, 3);
		else if (!plugin.on)
			paragraph("Off. Its settings are kept.", look.accent, 1);
		y += 6;

		const bool hidden = manager.HudHidden(name);
		const bool all_hidden = manager.HudHidden("all");
		const float HEIGHT = 28 + Extra();
		constexpr float GAP = 4;
		const bool has_menu = plugin.loaded && !plugin.info.menu.empty();
		const float width = (area.width - (has_menu ? 3 : 2) * GAP) / (has_menu ? 4 : 3);
		float x = area.x;
		if (has_menu) {
			const bool usable = !hidden && !manager.KeysOff();
			Button({ x, y, width, HEIGHT }, "Open menu", usable ? "Closes this menu and opens the one of " + name + ". Command: " + plugin.info.menu
				: hidden ? "Its menu can't be opened while it's hidden." : "Its menu needs the plugin keybinds. Turn them on under Options.", [this, usable, command = plugin.info.menu] {
				if (!usable)
					return;
				Toggle(false);
				Run(command);
			}, usable);
			x += width + GAP;
		}
		Button({ x, y, width, HEIGHT }, hidden ? "Show" : "Hide",
			all_hidden ? "The drawings of all plugins are hidden. Show them under Options." : "Hides everything that this plugin draws, also its menus. It keeps running.",
			[this, name, hidden, all_hidden] {
				if (!all_hidden)
					Run("bxt_plugins_hud " + name + (hidden ? " 1" : " 0"));
			});
		Button({ x + width + GAP, y, width, HEIGHT }, plugin.on && !plugin.error.empty() ? "Try again" : "Reload", "Loads the plugin again, for example after you replaced its files.", [this, name] {
			if (manager.IsEnabled())
				Run("bxt_plugins_load " + name);
		});
		Button({ x + 2 * (width + GAP), y, width, HEIGHT }, "Reset", "Sets all settings of this plugin to their default values.", [this, name] {
			question = Question{ "Reset the settings of " + name + "?", "This also resets its keys, and the places of its menus. Its own files, such as saved cameras, stay.", "Reset",
				[this, name] { Run("bxt_plugins_reset " + name); } };
		});
		y += HEIGHT + 6;

		std::vector<Row> rows;
		// Everything if only the name of the plugin matches.
		auto list = manager.Settings(name);
		if (std::any_of(list.begin(), list.end(), [&](const auto& setting) { return Matches(setting.name); }))
			list.erase(std::remove_if(list.begin(), list.end(), [&](const auto& setting) { return !Matches(setting.name); }), list.end());
		for (const auto& setting : list)
			rows.push_back([this, setting, &look](const Area& row) {
				const auto value = engine.CVarString(setting.cvar);
				Name(row, setting.name, setting.name + (setting.default_value.empty() ? ". It's normally empty." : ". Normally " + setting.default_value + "."));
				const Area box = { row.x + row.width * 0.5f, row.y + 2, row.width * 0.5f - 3, row.height - 5 };
				TextBox(box, setting.name, value, "", false, [this, cvar = setting.cvar, value](const std::string& text) {
					if (text != value)
						engine.CVarSet(cvar, text);
				});
				(void)look;
			});
		const float row_height = static_cast<float>(look.RowHeight());
		Header({ area.x, y, area.width, row_height }, list.empty() ? plugin.loaded ? "No settings" : "Settings show when the plugin is on" : "Settings");
		y += row_height;
		DrawList(setting_list, { area.x, y, area.width, std::max(area.y + area.height - y, row_height) }, rows);
	}

	void PluginsMenu::DrawQuestion(float screen_width, float screen_height)
	{
		if (!question)
			return;
		const auto& look = tools.settings.values;
		targets.clear();
		help.clear();
		const float TITLE_HEIGHT = 28 + Extra(), BUTTON = 28 + Extra(), WIDTH = 360 + 12 * Extra(), HEIGHT = TITLE_HEIGHT + BUTTON + 24 + 3 * (18 + Extra());
		const Area box = { std::max(std::min(window.x + (window.width - WIDTH) / 2, screen_width - WIDTH), 0.0f),
			std::max(std::min(window.y + (window.height - HEIGHT) / 2, screen_height - HEIGHT), 0.0f), WIDTH, HEIGHT };
		canvas->Fill(window, { 0, 0, 0, 0.45f }, 7);
		canvas->Fill(box, look.background, 7);
		canvas->Fill({ box.x, box.y, box.width, TITLE_HEIGHT }, look.title, 7);
		canvas->Text({ box.x + 10, box.y, box.width - 20, TITLE_HEIGHT }, question->title, Font::MEDIUM_BOLD, look.text);
		Paragraph({ box.x + 10, box.y + TITLE_HEIGHT + 6, box.width - 20, 0 }, question->text, look.text, 3);
		canvas->Border(box, look.border, 7);
		const float y = box.y + box.height - BUTTON - 8, width = (box.width - 24) / 2;
		Button({ box.x + 10, y, width, BUTTON }, "Cancel", "", [this] { question.reset(); });
		Button({ box.x + 14 + width, y, width, BUTTON }, question->button, "", [this] {
			const auto answered = std::exchange(question, {});
			answered->yes();
		}, true);
	}

	void PluginsMenu::DrawWindow(float screen_width, float screen_height)
	{
		auto& look = tools.settings.values;
		const float TITLE_HEIGHT = MenuWindow::TitleHeight(tools), FOOTER_HEIGHT = MenuWindow::FooterHeight(tools);
		const float bar = tools.BarHeight();
		window = MenuWindow::Layout(Place(), Limits(), screen_width, screen_height, bar > 0 ? bar + look.top_bar_gap : 0,
			static_cast<float>(look.menu_start_x), static_cast<float>(look.menu_start_y));
		kept_y = window.y;
		tools.Top("plugins", kept_y);
		window.y = std::max(std::min(window.y + tools.Shift(bar), screen_height - window.height), 0.0f);

		MenuWindow::DrawTitle(*canvas, tools, window, "Plugins", 0, pointer_x, pointer_y);
		const Area title = { window.x, window.y, window.width, TITLE_HEIGHT };
		targets.push_back({ title, nullptr, Dragged(MenuWindow::Part::TITLE, screen_width, screen_height), nullptr });
		const Area close = MenuWindow::CloseArea(window, TITLE_HEIGHT);
		Help(close, "Closes the menu. Esc does the same.");
		Click(close, [this] { Toggle(false); });

		const Area inside = { window.x + 6, window.y + TITLE_HEIGHT + 6, window.width - 12, window.height - TITLE_HEIGHT - FOOTER_HEIGHT - 12 };
		const float left = std::floor(inside.width * 0.32f);
		canvas->Fill({ inside.x + left + 5, inside.y - 6, 1, inside.height + 12 }, MenuTools::DIVIDER);
		DrawPlugins({ inside.x, inside.y, left, inside.height });
		const Area right = { inside.x + left + 11, inside.y, inside.width - left - 11, inside.height };
		if (const auto plugin = Selected())
			DrawPlugin(right, *plugin);
		else
			DrawOptions(right);

		DrawQuestion(screen_width, screen_height);
		if (!question) {
			if (help.empty())
				help = plugins.empty() ? "No plugins are installed. Put their folders in bxt_plugins and open this menu again."
					: choosing ? "Press a key for this menu. Backspace takes the key away, and Esc cancels."
					: edit ? "Enter keeps the text. Esc cancels." : engine.KeyFor(COMMAND).empty() ? "Point at something for help. Under Options you can choose a key for this menu." : "Point at something for help.";
			MenuWindow::DrawFooter(*canvas, tools, window, help);
		}
		MenuWindow::DrawFrame(*canvas, tools, window, true, pointer_x, pointer_y);
		if (!question)
			DrawEdges(screen_width, screen_height);
	}

	MenuWindow::Place PluginsMenu::Place() const
	{
		const auto& look = tools.settings.values;
		return { look.x, look.y, static_cast<float>(look.width), static_cast<float>(look.height) };
	}

	MenuWindow::Limits PluginsMenu::Limits()
	{
		return { MenuSettings::MIN_WIDTH, MenuSettings::MIN_HEIGHT, MenuSettings::MAX_WIDTH, MenuSettings::MAX_HEIGHT, true };
	}

	std::function<void(float x, float y)> PluginsMenu::Dragged(MenuWindow::Part part, float screen_width, float screen_height)
	{
		auto start = MenuWindow::Drag::Start(part, window, pointer_x, pointer_y);
		start.kept_y = kept_y;
		return [this, screen_width, screen_height, drag = start](float x, float y) {
			auto place = Place();
			drag.Apply(place, Limits(), screen_width, screen_height, x, y, tools.Snapping(manager.GetMenuPins().Areas()));
			tools.Keep(place, drag, "plugins");
			auto& look = tools.settings.values;
			look.x = place.x;
			look.y = place.y;
			// A size that is only smaller because of the screen isn't kept.
			if (drag.part == MenuWindow::Part::RIGHT || drag.part == MenuWindow::Part::CORNER)
				look.width = static_cast<int>(place.width);
			if (drag.part == MenuWindow::Part::BOTTOM || drag.part == MenuWindow::Part::CORNER)
				look.height = static_cast<int>(place.height);
		};
	}

	void PluginsMenu::DrawEdges(float screen_width, float screen_height)
	{
		const auto pull = [&](const Area& area, MenuWindow::Part part) {
			if (Over(area))
				help = "Pull to change the size of this menu.";
			targets.push_back({ area, nullptr, Dragged(part, screen_width, screen_height), nullptr });
		};
		pull(MenuWindow::RightArea(window), MenuWindow::Part::RIGHT);
		pull(MenuWindow::BottomArea(window), MenuWindow::Part::BOTTOM);
		pull(MenuWindow::CornerArea(window), MenuWindow::Part::CORNER);
	}

	void PluginsMenu::Draw()
	{
		if (!open)
			return;
		const auto screen = engine.Screen();
		if (screen.width <= 0 || screen.height <= 0)
			return;
		Refresh();
		if (!open)
			return;
		UseChosenKey();
		const float scale = tools.Scale();

		int x = 0, y = 0;
		manager.GetMouse().Position(*owner, x, y);
		pointer_x = x / scale;
		pointer_y = y / scale;
		if (drag)
			drag(pointer_x, pointer_y);

		targets.clear();
		clips.clear();
		help.clear();
		auto drawing = tools.Start();
		canvas = &drawing.canvas;
		canvas->SetStyle(tools.Style(false));
		DrawWindow(screen.width / scale, screen.height / scale);
		canvas = nullptr;
		tools.Show(drawing);
	}
}
// [Plugins] Added end.
