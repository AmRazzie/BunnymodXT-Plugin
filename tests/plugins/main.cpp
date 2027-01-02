// [Plugins] Added start: tests for the plugin system. They run the real plugin code with a fake game.

#include "../../BunnymodXT/stdafx.hpp"

#include <clocale>
#include <deque>
#include <filesystem>
#include <functional>
#include <iostream>
#include <map>
#include <set>
#include <thread>

#include "../../BunnymodXT/plugins/bxt_plugin.h"
#include "../../BunnymodXT/plugins/canvas.hpp"
#include "../../BunnymodXT/plugins/engine.hpp"
#include "../../BunnymodXT/plugins/keybinds.hpp"
#include "../../BunnymodXT/plugins/manager.hpp"
#include "../../BunnymodXT/plugins/menu_pins.hpp"
#include "../../BunnymodXT/plugins/menu_window.hpp"
#include "../../BunnymodXT/plugins/plugins_menu.hpp"

using namespace Plugins;
namespace fs = std::filesystem;

static int failures = 0;
static int checks = 0;

#define CHECK(condition) \
	do { \
		++checks; \
		if (!(condition)) { \
			++failures; \
			std::cout << "FAILED line " << __LINE__ << ": " << #condition << "\n"; \
		} \
	} while (0)

struct FakeEntity
{
	bool valid = true;
	int serial = 1;
	std::map<Field, FieldValue> fields;

	FakeEntity& Set(Field field, const char* value)
	{
		fields[field].type = FieldType::STRING;
		fields[field].string = value;
		return *this;
	}
	FakeEntity& Set(Field field, double value)
	{
		fields[field].type = FieldType::NUMBER;
		fields[field].number = value;
		return *this;
	}
	FakeEntity& Set(Field field, Vec3 value)
	{
		fields[field].type = FieldType::VECTOR;
		fields[field].vector = value;
		return *this;
	}
	FakeEntity& SetAddress(Field field, uintptr_t value)
	{
		fields[field].type = FieldType::ADDRESS;
		fields[field].address = value;
		return *this;
	}
	FakeEntity& SetEntity(Field field, int value)
	{
		fields[field].type = FieldType::ENTITY;
		fields[field].entity = value;
		return *this;
	}
};

// A function of the game that isn't hooked by Bunnymod XT. Its address is the address of this, and hooking it changes
// what it runs. It's in the memory of a Jump, so it can also be called with its address.
struct FakeFunction
{
	static int BXT_CALL Double(int x) { return x * 2; }

	char jump[8];
	void* code;

	void Reload() { code = reinterpret_cast<void*>(&Double); }
	int Call(int x) const { return reinterpret_cast<int (BXT_CALL*)(int)>(code)(x); }
};

struct FakeEngine : IEngine
{
	struct Text
	{
		int x, y;
		std::string text;
	};
	struct Drawn
	{
		Primitive primitive;
		RenderMode mode;
		Color color;
		std::vector<Vec3> vertices;
	};

	std::string console;
	std::vector<std::string> commands_run;
	std::map<std::string, std::string> cvars; // With the values.
	std::map<std::string, std::string> game_cvars = { { "sv_cheats", "0" }, { "bxt_game_taken", "1" } };
	std::set<std::string> commands;
	std::vector<FakeEntity> entities;
	bool active = true;
	PlayerInfo player{};
	Vec3 view_angles{};
	TraceInfo trace{};
	Vec3 trace_start{}, trace_end{};
	TraceOptions trace_options;
	MoveInfo move{};
	int ground_entity = -1;
	std::vector<Text> texts;
	std::vector<Drawn> drawn;
	RenderMode mode = RenderMode::NORMAL;
	Color color{};

	void Print(const std::string& text) override
	{
		console += text;
		if (on_print)
			on_print();
	}
	std::function<void()> on_print;
	void RunCommand(const std::string& text) override { commands_run.push_back(text); }

	CVar* RegisterCVar(const std::string& name, const std::string& value) override
	{
		if (game_cvars.count(name))
			return nullptr;
		return reinterpret_cast<CVar*>(&*cvars.emplace(name, value).first);
	}
	static std::string& Value(CVar* cvar)
	{
		return reinterpret_cast<std::pair<const std::string, std::string>*>(cvar)->second;
	}
	std::string CVarString(CVar* cvar) override { return Value(cvar); }
	float CVarFloat(CVar* cvar) override { return static_cast<float>(std::atof(Value(cvar).c_str())); }
	void CVarSet(CVar* cvar, const std::string& value) override { Value(cvar) = value; }
	bool FindCVar(const std::string& name, std::string& value) override
	{
		if (!game_cvars.count(name))
			return false;
		value = game_cvars[name];
		return true;
	}
	std::map<std::string, float> numbers;
	std::map<std::string, std::string> keys; // By command.
	std::string KeyFor(const std::string& command) override { return keys.count(command) ? keys[command] : ""; }
	float* CVarNumber(const char* name) override
	{
		const auto it = numbers.find(name);
		return it == numbers.end() ? nullptr : &it->second;
	}
	bool RegisterCommand(const std::string& name) override { return commands.insert(name).second; }

	std::map<std::string, std::string> aliases;
	const char* FindAlias(const std::string& name) override
	{
		const auto it = aliases.find(name);
		return it != aliases.end() ? it->second.c_str() : nullptr;
	}

	int BuildNumber() override { return 6153; }
	float time = 12.5f;
	float Time() override { return time; }
	std::string map = "c1a0";
	std::string MapName() override { return map; }
	double TimerSeconds(bool& running) override { running = true; return 61.5; }
	PlayerInfo Player() override { return player; }
	void View(Vec3& origin, Vec3& angles) override { origin = { 1, 2, 3 }; angles = view_angles; }

	bool recording = false, playing = false;
	std::vector<std::string> demo; // Blocks for the client library.
	static inline std::vector<std::string> client_blocks; // The ones that the client library got.
	static void __cdecl ClientReadBuffer(int size, unsigned char* buffer)
	{
		client_blocks.emplace_back(reinterpret_cast<const char*>(buffer), size);
	}
	bool RecordingDemo() override { return recording; }
	bool PlayingDemo() override { return playing; }
	void WriteDemo(const void* data, size_t size) override { demo.emplace_back(static_cast<const char*>(data), size); }
	void ReadBlock(std::string block)
	{
		reinterpret_cast<void (__cdecl*)(int, unsigned char*)>(read_buffer.code)(static_cast<int>(block.size()), reinterpret_cast<unsigned char*>(&block[0]));
	}

	bool ServerActive() override { return active; }
	int PlayerEntity() override { return 1; }
	bool EntityValid(int i) override { return i >= 0 && i < static_cast<int>(entities.size()) && entities[i].valid; }
	int EntitySerial(int i) override { return entities[i].serial; }
	FieldValue EntityField(int i, Field field) override { return entities[i].fields[field]; }
	void FindEntities(const EntityFilter& filter, std::vector<int>& out) override
	{
		for (int i = filter.min; i < static_cast<int>(entities.size()) && i <= filter.max; ++i) {
			if (!entities[i].valid)
				continue;
			auto& fields = entities[i].fields;
			const auto& avel = fields[Field::avelocity].vector;
			if (filter.rotating && avel.x == 0 && avel.y == 0 && avel.z == 0)
				continue;
			if (filter.movetype != -1 && fields[Field::movetype].number != filter.movetype)
				continue;
			if (filter.not_solid != -1 && fields[Field::solid].number == filter.not_solid)
				continue;
			const auto value = fields[Field::classname].string;
			const std::string classname = value ? value : "";
			if (!filter.classname.empty() && filter.classname.back() == '*') {
				if (classname.compare(0, filter.classname.size() - 1, filter.classname, 0, filter.classname.size() - 1))
					continue;
			} else if (!filter.classname.empty() && filter.classname != classname) {
				continue;
			}
			out.push_back(i);
		}
	}
	bool PlayerInPVS(int) override { return true; }
	int EntityFromAddress(uintptr_t address) override
	{
		for (size_t i = 0; i < entities.size(); ++i)
			for (const auto field : { Field::private_data, Field::entvars })
				if (address && entities[i].fields[field].address == address)
					return static_cast<int>(i);
		return -1;
	}
	TraceInfo Trace(const Vec3& start, const Vec3& end, const TraceOptions& options) override
	{
		trace_start = start;
		trace_end = end;
		trace_options = options;
		return trace;
	}
	bool Move(MoveInfo& out) override { out = move; return true; }
	bool SetGroundEntity(int index) override { ground_entity = index; return true; }

	ScreenInfo screen{ 640, 480, 10 };
	ScreenInfo Screen() override { return screen; }
	int DrawString(int x, int y, const char* text, const Color*) override
	{
		texts.push_back({ x, y, text });
		return x + StringWidth(text);
	}
	int StringWidth(const char* text) override { return static_cast<int>(std::strlen(text)) * 5; }
	struct Box
	{
		int x, y, width, height;
		Color color;
	};
	std::vector<Box> boxes;
	std::vector<Vertex> picture_vertices;
	std::set<int> picture_versions;
	std::vector<std::string> hud_order; // The order of pictures and boxes.
	void DrawPicture(const Picture&, int version, const std::vector<Vertex>& vertices) override
	{
		hud_order.push_back("picture");
		picture_versions.insert(version);
		picture_vertices = vertices;
	}
	void FillBox(int x, int y, int width, int height, const Color& color) override
	{
		boxes.push_back({ x, y, width, height, color });
		hud_order.push_back("box");
	}
	bool WorldToScreen(const Vec3& point, int& x, int& y) override
	{
		x = static_cast<int>(point.x);
		y = static_cast<int>(point.y);
		return point.z >= 0;
	}
	void SetRenderMode(RenderMode value) override { mode = value; }
	void SetColor(const Color& value) override { color = value; }
	void SetLineWidth(float) override {}
	void DrawVertices(Primitive primitive, const Vec3* vertices, size_t count) override
	{
		drawn.push_back({ primitive, mode, color, { vertices, vertices + count } });
	}

	// The system's pointer, from the middle of the window.
	bool has_window = false;
	int system_x = 0, system_y = 0;
	bool MovePointer(int, int, int& x, int& y) override
	{
		x = std::exchange(system_x, 0);
		y = std::exchange(system_y, 0);
		return has_window;
	}

	bool ReadMemory(uintptr_t address, void* out, size_t size) override
	{
		for (const auto fake : { &function, &first_command, &first_variable, &read_buffer, &create_move })
			if (address == reinterpret_cast<uintptr_t>(fake) && size <= 16) {
				// Hooking changes the start of a real function.
				void* const start[16 / sizeof(void*)] = { fake->code };
				std::memcpy(out, start, size);
				return true;
			}
		if (address < memory || address - memory > memory_size || size > memory_size - (address - memory))
			return false;
		std::memcpy(out, reinterpret_cast<const void*>(address), size);
		return true;
	}
	bool Module(const std::string& name, uintptr_t& base, size_t& size) override
	{
		base = memory;
		size = memory_size;
		return name == "server";
	}
	uintptr_t Symbol(const std::string& module, const std::string& name) override
	{
		if (module == "client" && name == "CL_CreateMove")
			return reinterpret_cast<uintptr_t>(&create_move);
		return module == "client" && name == "Demo_ReadBuffer" ? reinterpret_cast<uintptr_t>(&read_buffer) : 0;
	}
	uintptr_t WorldGraph() override { return world_graph; }
	void* Interface(const char* name) override
	{
		if (!std::strcmp(name, "cl_enginefuncs"))
			return started ? &functions : nullptr;
		return std::strcmp(name, "test_function") ? nullptr : &function;
	}
	bool Hook(void** target, void* detour) override
	{
		const auto hooked = reinterpret_cast<FakeFunction*>(*target);
		if (!can_hook || hooks.count(hooked))
			return false;
		hooks[hooked] = hooked->code;
		*target = hooked->code;
		hooked->code = detour;
		++times_hooked;
		return true;
	}
	void Unhook(void** target) override
	{
		for (const auto& hook : hooks)
			if (hook.second == *target) {
				hook.first->code = hook.second;
				*target = hook.first;
				hooks.erase(hook.first);
				return;
			}
		std::cout << "Unhooked a function that wasn't hooked\n";
		++failures;
	}

	Jump function_memory;
	FakeFunction& function = *static_cast<FakeFunction*>(function_memory.Address());
	// Where the console starts to go through all commands and variables.
	Jump first_command_memory, first_variable_memory;
	FakeFunction& first_command = *static_cast<FakeFunction*>(first_command_memory.Address());
	FakeFunction& first_variable = *static_cast<FakeFunction*>(first_variable_memory.Address());
	Jump read_buffer_memory;
	FakeFunction& read_buffer = *static_cast<FakeFunction*>(read_buffer_memory.Address());
	Jump create_move_memory;
	FakeFunction& create_move = *static_cast<FakeFunction*>(create_move_memory.Address());
	cl_enginefunc_t functions{};
	bool started = false;
	std::map<FakeFunction*, void*> hooks; // With their original code.
	bool can_hook = true;
	int times_hooked = 0;

	FakeEngine()
	{
		function.Reload();
		read_buffer.code = reinterpret_cast<void*>(&ClientReadBuffer);
		CHECK(function_memory.Target() == &function.code);
	}

	uintptr_t memory = 0;
	size_t memory_size = 0;
	uintptr_t world_graph = 0;

	bool Has(const std::string& text) const { return console.find(text) != std::string::npos; }
	bool Drew(const std::string& text) const
	{
		return std::any_of(texts.begin(), texts.end(), [&](const Text& t) { return t.text == text; });
	}
};

// A plugin folder which is removed after the test.
// Only the plugins that the player has loaded are loaded when the plugins are turned on.
static void TurnOnAll(Manager& manager)
{
	manager.SetEnabled(true);
	manager.Load("all");
}

struct Game
{
	FakeEngine engine;
	fs::path folder;
	std::unique_ptr<Manager> manager;

	Game()
	{
		static int number = 0;
		folder = fs::temp_directory_path()
			/ ("bxt-plugin-tests-" + std::to_string(std::chrono::steady_clock::now().time_since_epoch().count()) + "-" + std::to_string(number++));
		fs::create_directories(folder);
		manager = std::make_unique<Manager>(engine, folder);
	}
	~Game()
	{
		manager.reset();
		std::error_code ec;
		fs::remove_all(folder, ec);
	}

	void Write(const std::string& path, const std::string& contents)
	{
		fs::create_directories((folder / path).parent_path());
		std::ofstream(folder / path, std::ios::binary) << contents;
	}
	void Copy(const std::string& plugin)
	{
		fs::copy(fs::path(PLUGINS_FOLDER) / plugin, folder / plugin, fs::copy_options::recursive);
	}
	// Loads a script and returns what it printed.
	std::string Run(const std::string& source)
	{
		Write("test/main.lua", source);
		if (!manager->IsEnabled())
			TurnOnAll(*manager);
		else
			manager->Load("test");
		return engine.console;
	}
	// Until the unloaded native plugins are gone, and the ones that waited for it are loaded.
	void Wait()
	{
		std::this_thread::sleep_for(std::chrono::milliseconds(110));
		manager->Dispatch(Event::FRAME);
		manager->Dispatch(Event::FRAME);
	}
	void Hud()
	{
		engine.texts.clear();
		manager->Dispatch(Event::HUD);
	}
	void World()
	{
		engine.drawn.clear();
		manager->Dispatch(Event::WORLD);
	}
};

static bool Near(double a, double b, double tolerance = 1e-3)
{
	return std::fabs(a - b) <= tolerance;
}

static void TestManager()
{
	Game game;
	auto& engine = game.engine;
	auto& manager = *game.manager;
	std::vector<std::string> changes;
	manager.on_change = [&](const Manager::Loaded& plugin, bool loaded) {
		changes.push_back((loaded ? "+" : "-") + plugin.name);
	};

	game.Write("a/main.lua", "bxt.command('bxt_a_hi', function(...) print('hi', ...) end) bxt.on('unload', function() print('bye a') end)");
	game.Write("a/plugin.json", "{ \"version\": \"1.2\", \"author\": \"Someone\", \"description\": \"Says hi.\", }");
	game.Write("b-c/main.lua", "bxt.cvar('bxt_b_c_x', 5)");
	game.Write("bad name/main.lua", "");
	game.Write("empty/readme.txt", "");
	game.Write("nested/nested/main.lua", "");
	game.Write("new/main.lua", "");
	game.Write("new/plugin.json", "{ \"api\": 999 }");
	game.Write("json/main.lua", "");
	game.Write("json/plugin.json", "{ nope");
	game.Write("syntax/main.lua", "\n\nlocal = 5");
	game.Write("crash/main.lua", "\nerror('oops')");
	game.Write("both/main.lua", "");
	game.Write("both/plugin.dll", "");
	game.Write("both/plugin.so", "");

	CHECK(!manager.Load("a"));
	CHECK(engine.Has("bxt_plugins_enable 1"));
	CHECK(!manager.AnyLoaded());

	TurnOnAll(manager);
	CHECK(engine.Has("Loaded plugin a 1.2."));
	CHECK(engine.Has("Loaded plugin b-c."));
	CHECK(engine.Has("bad name can't be loaded: the folder name can only have"));
	CHECK(engine.Has("empty can't be loaded: there's no main.lua"));
	CHECK(engine.Has("Move nested from it to bxt_plugins"));
	CHECK(engine.Has("new can't be loaded: it needs a newer version"));
	CHECK(engine.Has("json can't be loaded: plugin.json isn't valid"));
	CHECK(engine.Has("syntax was turned off because of an error: main.lua:3:"));
	CHECK(engine.Has("crash was turned off because of an error: main.lua:2: oops"));
	CHECK(engine.Has("both can't be loaded: it has both"));
	CHECK(manager.GetLoaded().size() == 2);
	CHECK((changes == std::vector<std::string>{ "+a", "+b-c" }));
	CHECK(engine.cvars["bxt_b_c_x"] == "5");

	engine.console.clear();
	manager.OnCommand({ "BXT_A_HI", "there", "you" });
	CHECK(engine.console == "hi there you\n");

	engine.console.clear();
	manager.PrintList();
	CHECK(engine.Has("Loaded Plugins:\n - a 1.2\n - b-c\nUnloaded Plugins:\n"));
	CHECK(engine.Has(" - crash (error, see bxt_plugins_info crash)\n"));
	CHECK(engine.console.find("Loaded Plugins:") < engine.console.find("Unloaded Plugins:"));
	CHECK(!engine.Has("Says hi."));
	engine.console.clear();
	manager.PrintInfo("A");
	CHECK(engine.Has("a:\n  State: loaded\n  Version: 1.2\n  Author: Someone\n  Description: Says hi.\n  Type: script\n  Folder: "));
	CHECK(!engine.Has("crash"));
	manager.PrintInfo("all");
	CHECK(engine.Has("crash:\n  State: error, main.lua:2: oops"));
	manager.PrintInfo("nope");
	CHECK(engine.Has("There's no plugin nope"));

	// Unloaded commands stay in the engine but do nothing, and work again after loading.
	engine.console.clear();
	CHECK(manager.Unload("A"));
	CHECK(engine.Has("bye a"));
	CHECK(!manager.Unload("a"));
	manager.OnCommand({ "bxt_a_hi" });
	CHECK(engine.Has("isn't loaded"));
	CHECK(manager.Load("a"));
	engine.console.clear();
	manager.OnCommand({ "bxt_a_hi" });
	CHECK(engine.console == "hi\n");

	// Reloading picks up the changes to the file, and keeps the values of variables.
	const auto hash = manager.GetLoaded()[0].hash;
	engine.cvars["bxt_b_c_x"] = "7";
	game.Write("b-c/main.lua", "print('x is', bxt.cvar('bxt_b_c_x', 5):int())");
	engine.console.clear();
	CHECK(manager.Load("b-c"));
	CHECK(engine.Has("x is 7"));
	CHECK(manager.GetLoaded().back().name == "b-c" && manager.GetLoaded().back().hash != hash);

	CHECK(!manager.Load("missing"));
	CHECK(engine.Has("There's no plugin missing"));

	manager.SetEnabled(false);
	CHECK(!manager.AnyLoaded());
	manager.Dispatch(Event::HUD);
}

static void TestRemembering()
{
	Game game;
	auto& engine = game.engine;
	// Like closing and starting the game.
	const auto restart = [&] {
		game.manager->OnEngineUnload();
		game.manager = std::make_unique<Manager>(engine, game.folder);
		engine.console.clear();
		game.manager->Restore();
	};
	const auto loaded = [&] {
		std::string names;
		for (const auto& plugin : game.manager->GetLoaded())
			names += plugin.name + " ";
		return names;
	};

	game.Write("a/main.lua", "");
	game.Write("B/main.lua", "");
	game.Write("crash/main.lua", "error('oops')");

	// Off until the player turns them on.
	restart();
	CHECK(!game.manager->IsEnabled());

	// Nothing is loaded until the player loads it.
	game.manager->SetEnabled(true);
	CHECK(loaded() == "");
	CHECK(engine.Has("you haven't loaded any"));
	game.manager->PrintList();
	CHECK(engine.Has("Unloaded Plugins:\n - a\n - B\n - crash\n"));
	CHECK(game.manager->Load("a"));
	restart();
	CHECK(loaded() == "a ");
	CHECK(!engine.Has("you haven't loaded any"));

	game.manager->Load("all");
	CHECK(loaded() == "B a ");
	restart();
	CHECK(game.manager->IsEnabled());
	CHECK(loaded() == "B a ");
	CHECK(engine.Has("crash was turned off"));

	// Unloaded plugins stay unloaded, also after turning the plugins off and on. New ones aren't loaded.
	CHECK(game.manager->Unload("b"));
	CHECK(game.manager->Unload("crash"));
	CHECK(!game.manager->Unload("crash"));
	CHECK(!game.manager->Unload("missing"));
	game.Write("new/main.lua", "");
	restart();
	CHECK(loaded() == "a ");
	CHECK(!engine.Has("crash"));
	CHECK(game.manager->Load("new"));
	game.manager->SetEnabled(false);
	game.manager->SetEnabled(true);
	CHECK(loaded() == "a new ");
	game.manager->PrintList();
	CHECK(engine.Has("Loaded Plugins:\n - a\n - new\nUnloaded Plugins:\n - B\n - crash\n"));

	CHECK(game.manager->Load("B"));
	restart();
	CHECK(loaded() == "B a new ");

	// Restoring happens only once.
	game.manager->SetEnabled(false);
	game.manager->Restore();
	CHECK(!game.manager->IsEnabled());
	restart();
	CHECK(!game.manager->IsEnabled());

	// The engine can also be unloaded and loaded again without a new manager.
	game.manager->SetEnabled(true);
	game.manager->OnEngineUnload();
	CHECK(!game.manager->IsEnabled());
	game.manager->Restore();
	CHECK(loaded() == "B a new ");

	// While plugins are loading, the file says that they're off, in case the game crashes.
	std::string during;
	game.manager->SetEnabled(false);
	game.manager->on_change = [&](const Manager::Loaded&, bool) {
		ReadFile(game.folder / "settings.json", during);
	};
	game.manager->SetEnabled(true);
	CHECK(during.find("\"enabled\": false") != std::string::npos);

	game.manager->on_change = nullptr;

	// The list is saved before a plugin is unloaded, in case the game crashes.
	const auto settings = [&] {
		std::string text;
		ReadFile(game.folder / "settings.json", text);
		return text;
	};
	game.manager->on_change = [&](const Manager::Loaded&, bool) { during = settings(); };
	CHECK(game.manager->Unload("new"));
	CHECK(during.find("\"enabled\": true") != std::string::npos);
	CHECK(during.find("\"a\"") != std::string::npos && during.find("\"new\"") == std::string::npos);
	CHECK(game.manager->Unload("all"));
	CHECK(during.find("\"a\"") == std::string::npos);
	CHECK(game.manager->Load("a"));
	game.manager->SetEnabled(false);
	CHECK(during.find("\"enabled\": false") != std::string::npos);
	game.manager->on_change = nullptr;

	// Settings from older versions, with the unloaded plugins, are converted once.
	game.Write("settings.json", "{ \"enabled\": true, \"unloaded\": [\"b\", \"crash\", \"gone\"] }");
	restart();
	CHECK(game.manager->IsEnabled() && loaded() == "a new ");
	CHECK(settings().find("\"unloaded\"") == std::string::npos);
	CHECK(game.manager->Unload("new"));
	restart();
	CHECK(loaded() == "a ");

	// Also when the plugins are off, so that plugins that are added later aren't in the list.
	game.Write("settings.json", "{ \"enabled\": false, \"unloaded\": [\"b\", \"crash\"] }");
	restart();
	CHECK(!game.manager->IsEnabled());
	game.Write("later/main.lua", "");
	restart();
	game.manager->SetEnabled(true);
	CHECK(loaded() == "a new ");

	game.Write("settings.json", "{ nope");
	restart();
	CHECK(!game.manager->IsEnabled());
}

static void TestVariables()
{
	Game game;
	auto& engine = game.engine;
	const auto restart = [&] {
		game.manager->OnEngineUnload();
		engine.cvars.clear();
		engine.commands.clear();
		engine.console.clear();
		game.manager = std::make_unique<Manager>(engine, game.folder);
		game.manager->Restore();
	};
	const auto settings = [&](const std::string& name) {
		std::string text;
		return ReadFile(game.folder / name / "settings.json", text) ? text : std::string("none");
	};

	game.Write("a/main.lua", "local x = bxt.cvar('bxt_x', 1) bxt.cvar('bxt_y', 'text') print('x is', x:string())");
	game.Write("b/main.lua", "bxt.cvar('bxt_z', 0)");
	TurnOnAll(*game.manager);
	game.manager->Dispatch(Event::FRAME);
	CHECK(settings("a") == "none");

	// Only the changed values are saved, and only for the plugin with the variable.
	engine.cvars["bxt_x"] = "5";
	restart();
	CHECK(engine.cvars["bxt_x"] == "5" && engine.cvars["bxt_y"] == "text");
	CHECK(engine.Has("x is 5"));
	CHECK(settings("a").find("\"bxt_x\": \"5\"") != std::string::npos && settings("a").find("bxt_y") == std::string::npos);
	CHECK(settings("b") == "none");

	// Quotes and so on. Changing it back to the default forgets it.
	engine.cvars["bxt_y"] = "a \"b\" \\ c";
	engine.cvars["bxt_x"] = "1";
	restart();
	CHECK(engine.cvars["bxt_x"] == "1" && engine.cvars["bxt_y"] == "a \"b\" \\ c");
	CHECK(settings("a").find("bxt_x") == std::string::npos);

	// Unloading and reloading doesn't change the values.
	engine.cvars["bxt_x"] = "7";
	CHECK(game.manager->Load("a"));
	CHECK(engine.cvars["bxt_x"] == "7");
	CHECK(game.manager->Unload("a"));
	restart();
	CHECK(game.manager->Load("a"));
	CHECK(engine.cvars["bxt_x"] == "7");

	// It's also saved while playing, once a second.
	game.manager->Dispatch(Event::FRAME);
	engine.cvars["bxt_x"] = "8";
	std::this_thread::sleep_for(std::chrono::milliseconds(1100));
	game.manager->Dispatch(Event::FRAME);
	CHECK(settings("a").find("\"8\"") != std::string::npos);

	// Resetting one plugin doesn't touch the others.
	engine.cvars["bxt_z"] = "3";
	game.manager->Reset("A");
	CHECK(engine.Has("The variables of a have their default values again."));
	CHECK(engine.cvars["bxt_x"] == "1" && engine.cvars["bxt_y"] == "text" && engine.cvars["bxt_z"] == "3");
	CHECK(settings("a") == "none");
	restart();
	CHECK(engine.cvars["bxt_x"] == "1" && engine.cvars["bxt_z"] == "3");

	// Resetting a plugin that isn't loaded.
	CHECK(game.manager->Unload("b"));
	CHECK(settings("b") != "none");
	game.manager->Reset("b");
	CHECK(settings("b") == "none");
	CHECK(game.manager->Load("b"));
	CHECK(engine.cvars["bxt_z"] == "0");
	game.manager->Reset("nope");
	CHECK(engine.Has("There's no plugin nope"));

	// Another plugin with the same variable has its own value.
	engine.cvars["bxt_z"] = "4";
	game.Write("c/main.lua", "bxt.cvar('bxt_z', 9)");
	CHECK(game.manager->Unload("b"));
	CHECK(game.manager->Load("c"));
	CHECK(engine.cvars["bxt_z"] == "9");
	CHECK(game.manager->Unload("c"));
	CHECK(game.manager->Load("b"));
	CHECK(engine.cvars["bxt_z"] == "4");

	// A plugin with an error keeps its settings, and a broken file doesn't stop the plugin.
	game.Write("b/main.lua", "error('oops')");
	CHECK(!game.manager->Load("b"));
	CHECK(settings("b").find("\"4\"") != std::string::npos);
	game.Write("a/settings.json", "{ nope");
	restart();
	CHECK(engine.Has("Couldn't read the settings of a"));
	CHECK(engine.cvars["bxt_x"] == "1");
}

// Finnish computers write 0.01 as 0,01.
static void TestDecimalComma()
{
	const auto use_comma = [] {
		for (const auto name : { "fi_FI.UTF-8", "Finnish_Finland.1252" })
			if (std::setlocale(LC_ALL, name) && std::strtod("0.5", nullptr) == 0)
				return true;
		return false;
	};
	bool comma = false;
	std::thread([&] { comma = use_comma(); }).join();
	if (!comma) {
		std::cout << "Finnish isn't installed, so the decimal comma isn't tested\n";
		std::setlocale(LC_ALL, "C");
		return;
	}

	Game game;
	game.Write("a/main.lua", "local x = 0.01 bxt.command('bxt_test', function(n)"
		"bxt.print(tostring(x), tostring(tonumber(n)), string.format('%.2f', 1.5)) end)");
	TurnOnAll(*game.manager);
	CHECK(game.manager->GetLoaded().size() == 1);
	std::thread([&] { use_comma(); }).join();
	game.manager->OnCommand({ "bxt_test", "2.25" });
	CHECK(game.engine.Has("0.01 2.25 1.50"));
	std::setlocale(LC_ALL, "C");
}

static void TestAll()
{
	Game game;
	auto& engine = game.engine;
	const auto loaded = [&] { return game.manager->GetLoaded().size(); };
	game.Write("a/main.lua", "bxt.cvar('bxt_x', 1)");
	game.Write("b/main.lua", "bxt.cvar('bxt_y', 1)");
	game.Write("c/main.lua", "bxt.cvar('bxt_y', 1)");
	game.Write("All/main.lua", "");

	CHECK(!game.manager->Load("all"));
	TurnOnAll(*game.manager);
	CHECK(loaded() == 2);
	CHECK(engine.Has("All can't be loaded: the commands use this name"));

	engine.cvars["bxt_x"] = "2";
	engine.cvars["bxt_y"] = "3";
	engine.console.clear();
	CHECK(game.manager->Unload("all"));
	CHECK(loaded() == 0 && engine.Has("Unloaded all plugins.") && !engine.Has("CONFLICT"));
	CHECK(game.manager->IsEnabled());

	// It's remembered, like for one plugin.
	game.manager->OnEngineUnload();
	game.manager->Restore();
	CHECK(game.manager->IsEnabled() && loaded() == 0);

	engine.console.clear();
	CHECK(game.manager->Load("ALL"));
	CHECK(loaded() == 2);
	CHECK(engine.Has("PLUGIN CONFLICT: b and c both use bxt_y"));
	CHECK(engine.cvars["bxt_x"] == "2" && engine.cvars["bxt_y"] == "3");
	CHECK(game.manager->Load("all"));
	CHECK(loaded() == 2);

	game.manager->Reset("all");
	CHECK(engine.cvars["bxt_x"] == "1" && engine.cvars["bxt_y"] == "1");
	CHECK(!fs::exists(game.folder / "a/settings.json") && !fs::exists(game.folder / "b/settings.json"));
	CHECK(fs::exists(game.folder / "settings.json"));
}

static void TestConflicts()
{
	Game game;
	auto& engine = game.engine;
	const auto loaded = [&] {
		std::string names;
		for (const auto& plugin : game.manager->GetLoaded())
			names += plugin.name + " ";
		return names;
	};

	game.Write("a/main.lua", "bxt.cvar('bxt_x', 1) bxt.command('bxt_a', function() print('from a') end)");
	game.Write("b/main.lua", "bxt.cvar('bxt_b', 1) pcall(bxt.command, 'BXT_X', print)");
	game.Write("c/main.lua", "bxt.cvar('bxt_c', 1)");
	game.Write("d/main.lua", "bxt.command('bxt_a', function() print('from d') end)");

	// The question comes after everything is loaded, one conflict at a time.
	TurnOnAll(*game.manager);
	CHECK(loaded() == "a c ");
	CHECK(engine.Has("PLUGIN CONFLICT: a and b both use BXT_X"));
	CHECK(!engine.Has("a and d both use"));
	CHECK(engine.console.find("PLUGIN CONFLICT") > engine.console.find("Loaded plugin c"));
	CHECK(engine.commands.count("1") && engine.commands.count("2"));

	// It's repeated when a map is loaded, and in the list.
	engine.console.clear();
	game.manager->Dispatch(Event::MAP, "c1a0");
	CHECK(engine.Has("1 - disable a (loaded now)"));
	engine.console.clear();
	game.manager->PrintList();
	CHECK(engine.Has(" - b (error, see bxt_plugins_info b)"));
	game.manager->PrintInfo("b");
	CHECK(engine.Has("  State: error, it uses BXT_X like a"));
	CHECK(engine.Has("2 - disable b"));

	engine.console.clear();
	game.manager->OnCommand({ "2" });
	CHECK(engine.Has("Disabled plugin b."));
	CHECK(engine.Has("PLUGIN CONFLICT: a and d both use bxt_a"));
	CHECK(loaded() == "a c ");

	// Disabling the loaded one loads the other one.
	engine.console.clear();
	game.manager->OnCommand({ "1" });
	CHECK(engine.Has("Disabled plugin a.") && !engine.Has("CONFLICT"));
	CHECK(loaded() == "c d ");
	game.manager->OnCommand({ "bxt_a" });
	CHECK(engine.Has("from d"));
	game.manager->OnCommand({ "1" });
	CHECK(engine.Has("There are no plugin conflicts"));
	CHECK(loaded() == "c d ");

	// The choice is remembered.
	game.manager->OnEngineUnload();
	engine.commands.clear();
	engine.console.clear();
	game.manager->Restore();
	CHECK(loaded() == "c d ");
	CHECK(!engine.Has("CONFLICT"));

	// Loading the disabled one asks again, and unloading with the command works as an answer too.
	CHECK(!game.manager->Load("a"));
	CHECK(engine.Has("PLUGIN CONFLICT: d and a both use bxt_a"));
	CHECK(game.manager->Unload("d"));
	CHECK(loaded() == "c a ");

	// A name that is added later. The same name can be used by the same plugin after reloading it.
	game.Write("e/main.lua", "bxt.on('hud', function() bxt.cvar('bxt_c', 1) end)");
	CHECK(game.manager->Load("e"));
	CHECK(game.manager->Load("c"));
	engine.console.clear();
	game.Hud();
	CHECK(engine.Has("PLUGIN CONFLICT: c and e both use bxt_c"));
	CHECK(loaded() == "a c ");
	game.manager->OnCommand({ "2" });
	CHECK(loaded() == "a c ");

	// Names of BXT itself. There's nothing to choose, because BXT can't be disabled.
	engine.game_cvars["bxt_hud"] = "1";
	game.Write("f/main.lua", "bxt.cvar('bxt_hud', 0)");
	engine.console.clear();
	CHECK(!game.manager->Load("f"));
	CHECK(engine.Has("couldn't add the variable bxt_hud, the game or Bunnymod XT already uses this name"));
	CHECK(!engine.Has("CONFLICT"));

	// Similar names are fine.
	game.Write("f/main.lua", "bxt.cvar('bxt_hud_2', 0)");
	CHECK(game.manager->Load("f"));
}

static void TestSandbox()
{
	Game game;
	const auto& console = game.engine.console;

	game.Run("for _, name in { 'os', 'io', 'package', 'loadstring', 'load', 'dofile' } do print(name, getfenv()[name]) end");
	CHECK(game.engine.Has("os nil\nio nil\npackage nil\nloadstring nil\nload nil\ndofile nil"));

	const std::pair<const char*, const char*> bad[] = {
		{ "bxt.on('frame', function() while true do end end)", "it ran for longer than 250 ms" },
		{ "bxt.on('frame', function() while true do pcall(function() while true do end end) end end)", "it ran for longer than 250 ms" },
		{ "bxt.on('frame', function() local t = {} while true do table.insert(t, string.rep('x', 1e6) .. #t) end end)", "not enough memory" },
		{ "bxt.on('frame', function() local function f() return f() + 1 end f() end)", "stack overflow" },
		{ "bxt.on('frame', function() string.format = nil end)", "readonly" },
		{ "bxt.on('frame', function() local x = nil; x.y = 1 end)", "main.lua:1: attempt to index nil with 'y'" },
	};
	for (const auto& test : bad) {
		game.engine.console.clear();
		game.Run(test.first);
		CHECK(game.manager->AnyLoaded());
		game.manager->Dispatch(Event::FRAME);
		CHECK(game.engine.Has(test.second));
		CHECK(!game.manager->AnyLoaded());
		if (!game.engine.Has(test.second))
			std::cout << console;
	}

	// A script that uses up its memory and catches the errors can't take the game down with it.
	game.engine.console.clear();
	game.Run(
		"local t = {}\n"
		"pcall(function() while true do table.insert(t, string.rep('x', 1e5) .. #t) end end)\n"
		"pcall(function() while true do table.insert(t, tostring(#t)) end end)\n"
		"bxt.on('hud', function(hud) table.insert(t, {}) end)\n"
		"bxt.command('bxt_test_c', function() end)\n");
	for (int i = 0; i < 1000 && game.manager->AnyLoaded(); ++i) {
		game.Hud();
		game.manager->OnCommand({ "bxt_test_c", std::string(100000, 'y') + std::to_string(i) });
	}
	CHECK(game.engine.Has("not enough memory"));
}

static void TestApi()
{
	Game game;
	auto& engine = game.engine;
	engine.entities.resize(5);
	engine.entities[0].Set(Field::classname, "worldspawn");
	engine.entities[1].Set(Field::classname, "player").SetEntity(Field::groundentity, 3);
	engine.entities[2].valid = false;
	engine.entities[3].Set(Field::classname, "func_door").Set(Field::origin, Vec3{ 1, 2, 3 }).Set(Field::health, 50);
	engine.entities[4].Set(Field::classname, "func_door");

	game.Write("test/sub/util.lua", "print('util loaded') return { answer = 42 }");
	game.Write("test/loop.lua", "require('loop')");
	game.Run(R"(
		assert(require("sub/util").answer == 42 and require("sub/util") == require("sub/util"))
		local ok, err = pcall(require, "../other")
		assert(not ok and string.find(err, "names can only"))
		ok, err = pcall(require, "loop")
		assert(not ok and string.find(err, "requires itself"), err)

		assert(bxt.getcvar("sv_cheats") == "0" and bxt.getcvar("nope") == nil and tonumber(bxt.getcvar("nope")) == nil)
		assert(bxt.build() == 6153 and bxt.time() == 12.5 and bxt.map() == "c1a0" and bxt.plugin == "test" and bxt.api == 14)
		local clock = bxt.clock()
		assert(clock > 0 and bxt.clock() >= clock)
		local seconds, running = bxt.timer()
		assert(seconds == 61.5 and running)

		local c = bxt.cvar("bxt_test_flag", true)
		assert(c:bool() and c:string() == "1" and typeof(c) == "cvar")
		c:set(false) assert(not c:bool())
		c:set(3.7) assert(c:int() == 3 and math.abs(c:number() - 3.7) < 1e-5)
		assert(not pcall(bxt.cvar, "bad name") and not pcall(bxt.command, "", print) and not pcall(bxt.command, "1", print) and not pcall(bxt.cvar, "+x"))
		bxt.command("+bxt_test_hold", function() print("held") end)

		local doors = bxt.entities("func_door")
		assert(#doors == 2 and doors[1].index == 3 and doors[1].origin == vector.create(1, 2, 3))
		assert(doors[1].health == 50 and doors[1].targetname == nil and doors[1].valid)
		assert(bxt.player_entity().groundentity == doors[1] and doors[1] ~= doors[2])
		assert(bxt.entity(2) == nil and bxt.entity(99) == nil and tostring(doors[1]) == "entity 3")
		ok, err = pcall(function() return doors[1].nope end)
		assert(not ok and string.find(err, "don't have a field called nope"))
		assert(not pcall(bxt.set_ground_entity, 1))
		assert(not pcall(bxt.on, "nope", print))

		local f, r, u = bxt.angle_vectors(vector.create(0, 90, 0))
		assert(vector.magnitude(f - vector.create(0, 1, 0)) < 1e-5)
		assert(vector.magnitude(r - vector.create(1, 0, 0)) < 1e-5)
		assert(vector.magnitude(u - vector.create(0, 0, 1)) < 1e-5)

		bxt.run("echo hello")
		bxt.on("map", function(name) print("map", name) end)
		bxt.on("timer", function(state) print("timer", state) end)
		bxt.command("bxt_test_trace", function() bxt.trace(vector.zero, vector.one, { hull = "duck", only = doors[1] }) end)
		bxt.command("bxt_test_door", function() print("door", doors[1].valid, doors[1].health) end)
		local kept
		bxt.on("hud", function(hud)
			kept = hud
			local x = hud:text(5, 6, "one\ntwo!")
			assert(x == 25 and hud:text_width("abc") == 15)
			assert(hud.width == 640 and hud.height == 480 and hud.line_height == 10)
			local px, py = hud:place(1, 2, "", "0.5 1") assert(px == 321 and py == 482)
			px, py = hud:place(1, 2, "7 8", "0 0") assert(px == 7 and py == 8)
			assert(bxt.to_screen(vector.create(3, 4, 5)) == 3 and bxt.to_screen(vector.create(0, 0, -1)) == nil)
			local lines = {}
			for i = 1, 60 do lines[i] = "line " .. i end
			hud:list(100, 0, lines)
		end)
		bxt.on("frame", function() if kept then print(pcall(kept.text, kept, 1, 1, "x")) end end)
		bxt.on("world", function(world)
			world:mode("add") world:color(255, 0, 0, 51)
			world:lines({ vector.create(1, 1, 1), vector.create(2, 2, 2), vector.create(3, 3, 3) })
			local b = buffer.create(24) buffer.writef32(b, 0, 9) buffer.writef32(b, 20, 8)
			world:lines(b)
			world:wirebox(vector.create(0, 0, 0), vector.create(1, 1, 1))
			world:box(vector.create(0, 0, 0), vector.create(1, 1, 1))
			world:pyramid(vector.create(0, 0, 0), 10, 20)
			world:sphere(vector.create(0, 0, 0), 5)
		end)
	)");
	CHECK(engine.Has("Loaded plugin test."));
	if (!engine.Has("Loaded plugin test."))
		std::cout << engine.console;
	CHECK(engine.console.find("util loaded") == engine.console.rfind("util loaded"));
	CHECK(engine.commands.count("+bxt_test_hold") == 1);
	CHECK(engine.commands_run == std::vector<std::string>{ "echo hello" });
	game.manager->OnCommand({ "+bxt_test_hold", "32" });
	CHECK(engine.Has("held"));
	game.manager->Dispatch(Event::MAP, "c2a1");
	game.manager->Dispatch(Event::TIMER, "stop");
	CHECK(engine.Has("map c2a1\ntimer stop"));

	// Trace against one entity.
	engine.trace.entity = -1;
	game.manager->OnCommand({ "bxt_test_trace" });
	CHECK(engine.trace_options.only == 3 && engine.trace_options.hull == 3 && engine.trace_options.entity == -1);

	// An entity that was removed, or replaced by another one.
	game.manager->OnCommand({ "bxt_test_door" });
	CHECK(engine.Has("door true 50"));
	engine.entities[3].serial = 2;
	game.manager->OnCommand({ "bxt_test_door" });
	CHECK(engine.Has("door false nil"));
	engine.entities.clear();
	engine.active = false;
	game.manager->OnCommand({ "bxt_test_door" });

	game.Hud();
	CHECK(game.manager->AnyLoaded());
	CHECK(engine.texts.size() == 62);
	CHECK(engine.texts[1].text == "two!" && engine.texts[1].x == 5 && engine.texts[1].y == 16);
	// 47 lines fit on the screen, the rest goes to the next column.
	CHECK(engine.texts[2 + 46].y == 460 && engine.texts[2 + 46].x == 100);
	CHECK(engine.texts[2 + 47].y == 0 && engine.texts[2 + 47].x == 100 + 7 * 5 + 10);
	game.manager->Dispatch(Event::FRAME);
	CHECK(engine.Has("can only be used in the \"hud\" event"));

	game.World();
	CHECK(engine.drawn.size() == 7);
	CHECK(engine.drawn[0].vertices.size() == 2 && engine.drawn[0].mode == RenderMode::ADD);
	CHECK(Near(engine.drawn[0].color.r, 1) && Near(engine.drawn[0].color.a, 0.2));
	CHECK(engine.drawn[1].vertices.size() == 2 && engine.drawn[1].vertices[0].x == 9 && engine.drawn[1].vertices[1].z == 8);
	for (size_t i = 0; i < engine.drawn[2].vertices.size(); i += 2) {
		const auto a = engine.drawn[2].vertices[i], b = engine.drawn[2].vertices[i + 1];
		CHECK(std::fabs(a.x - b.x) + std::fabs(a.y - b.y) + std::fabs(a.z - b.z) == 1); // An edge.
	}
	CHECK(engine.drawn[3].vertices.size() == 24);
	for (size_t i = 0; i < 24; i += 4) {
		const auto v = &engine.drawn[3].vertices[i];
		CHECK((v[0].x == v[2].x) + (v[0].y == v[2].y) + (v[0].z == v[2].z) == 1); // Opposite corners of a face.
		CHECK(v[0].x + v[2].x == v[1].x + v[3].x && v[0].y + v[2].y == v[1].y + v[3].y && v[0].z + v[2].z == v[1].z + v[3].z);
	}

	// Without a server.
	engine.console.clear();
	game.Run("print(#bxt.entities(), bxt.player_entity(), bxt.trace(vector.zero, vector.one), bxt.move())");
	CHECK(engine.Has("0"));
	CHECK(engine.Has("Loaded plugin test."));

	// Taken names.
	engine.game_cvars["bxt_test_taken"] = "1";
	engine.commands.insert("bxt_test_busy");
	engine.console.clear();
	game.Run("print(pcall(bxt.cvar, 'bxt_test_taken')) print(pcall(bxt.command, 'bxt_test_busy', print))");
	CHECK(engine.Has("couldn't add the variable bxt_test_taken"));
	CHECK(engine.Has("couldn't add the command bxt_test_busy"));
}

static void TestLabels()
{
	Game game;
	game.Write("a/main.lua",
		"local frames = 0\n"
		"bxt.on('labels', function(hud)\n"
		"	local x, y = bxt.to_screen(vector.create(1, 2, 3))\n"
		"	hud:text(x or 0, y or 0, 'label ' .. frames)\n"
		"end)\n"
		"bxt.on('hud', function(hud) frames += 1 hud:text(0, 0, 'fixed') end)");
	TurnOnAll(*game.manager);
	auto& engine = game.engine;

	game.Hud();
	CHECK(engine.texts.size() == 1);
	// A camera draws them once more for every view.
	engine.texts.clear();
	game.manager->DrawLabels();
	game.manager->DrawLabels();
	CHECK(engine.texts.size() == 2);
}

static void TestMemory()
{
	Game game;
	std::vector<uint8_t> memory(3 * 0x1000);
	memory[0x0FFE] = 0xDE;
	memory[0x0FFF] = 0xAD;
	memory[0x1000] = 0x12;
	memory[0x1001] = 0xBE;
	std::memcpy(&memory[0x1800], "scientist", 10);
	game.engine.memory = reinterpret_cast<uintptr_t>(memory.data());
	game.engine.memory_size = memory.size();

	game.Run(R"(
		local m = bxt.memory
		local base, size = m.module("server")
		assert(size == 3 * 0x1000 and m.module("nope") == nil)
		local found = m.find("server", "DE AD ?? BE")
		assert(found == base + 0xFFE)
		assert(m.find("server", "DE AD ?? BF") == nil and m.find("nope", "DE") == nil)
		assert(not pcall(m.find, "server", "?? AD") and not pcall(m.find, "server", "XY"))
		assert(buffer.readu8(m.read(found, 4), 2) == 0x12)
		assert(m.read(0, 4) == nil and m.read(base + size - 2, 4) == nil and m.string(16) == nil)
		assert(m.string(base + 0x1800) == "scientist" and m.string(base + 0x1800, 3) == "sci")
		assert(m.read(-1, 4) == nil and m.read(1e12, 4) == nil and m.read(0/0, 4) == nil and m.string(1e12) == nil)
		assert(not pcall(m.read, base, 1e12))
	)");
	CHECK(game.engine.Has("Loaded plugin test."));
	if (!game.engine.Has("Loaded plugin test."))
		std::cout << game.engine.console;
}

static void TestFiles()
{
	Game game;
	game.Run("bxt.append_text('log', 'one\\n') bxt.append_text('log', 'two\\n') print('date ' .. bxt.date())");
	std::string contents;
	CHECK(ReadFile(game.folder / "test" / "log.txt", contents));
	contents.erase(std::remove(contents.begin(), contents.end(), '\r'), contents.end());
	CHECK(contents == "one\ntwo\n");
	CHECK(game.engine.Has("date 20"));

	for (const auto name : { "", "../log", "a/b", "a.lua", "c:x" }) {
		game.engine.console.clear();
		game.Run("bxt.append_text('" + std::string(name) + "', 'x')");
		CHECK(game.engine.Has("was turned off because of an error"));
	}
	game.engine.console.clear();
	game.Run("bxt.append_text('log', string.rep('x', 2e6))");
	CHECK(game.engine.Has("the text is too long"));
}

static void TestSpeedMeter()
{
	Game game;
	game.Copy("speed-meter");
	TurnOnAll(*game.manager);
	game.engine.player.velocity = { 300, 400, 1000 };
	game.Hud();
	game.engine.player.velocity = { 3, 4, 0 };
	game.Hud();
	CHECK(game.engine.Drew("Speed: 5.0"));
	CHECK(game.engine.Drew("Best: 500.0"));
	CHECK(game.engine.texts.size() == 2 && game.engine.texts[0].x == 10 && game.engine.texts[0].y == 240);
	game.manager->OnCommand({ "bxt_speed_meter_reset" });
	game.Hud();
	CHECK(game.engine.Drew("Best: 5.0"));
	game.engine.cvars["bxt_speed_meter_enabled"] = "0";
	game.Hud();
	CHECK(game.engine.texts.empty());
}

static void TestTankfird()
{
	Game game;
	auto& engine = game.engine;
	auto& cvars = engine.cvars;
	game.Copy("tankfird");
	engine.entities.resize(5);
	engine.entities[0].Set(Field::classname, "worldspawn");
	engine.entities[1].Set(Field::classname, "player")
		.Set(Field::origin, Vec3{ 100, 20, 30 })
		.Set(Field::mins, Vec3{ -16, -16, -36 }).Set(Field::maxs, Vec3{ 16, 16, 36 })
		.SetEntity(Field::groundentity, 0);
	engine.entities[2].Set(Field::classname, "func_rotating").Set(Field::targetname, "fan")
		.Set(Field::origin, Vec3{ 10, 20, 30 }).Set(Field::angles, Vec3{ 0, 45, 0 })
		.Set(Field::avelocity, Vec3{ 0, 100, 0 }).Set(Field::movetype, 7).Set(Field::solid, 4)
		.Set(Field::nextthink, 12).Set(Field::ltime, 2)
		.Set(Field::absmin, Vec3{ 0, 0, 0 }).Set(Field::absmax, Vec3{ 5, 6, 7 });
	engine.entities[3].Set(Field::classname, "func_rotating")
		.Set(Field::avelocity, Vec3{ 0, 100, 0 }).Set(Field::movetype, 7).Set(Field::solid, 0.0);
	engine.entities[4].Set(Field::classname, "func_door").Set(Field::avelocity, Vec3{ 0, 0, 0 }).Set(Field::movetype, 7).Set(Field::solid, 4);
	engine.move = { 1, 2, { { "world", 0, true }, { "*5", 2, true }, { "*9", 4, false } } };

	TurnOnAll(*game.manager);
	CHECK(engine.Has("Loaded plugin tankfird 1.0."));

	// Everything is off at first.
	game.Hud();
	game.World();
	CHECK(engine.texts.empty() && engine.drawn.empty());

	engine.cvars["bxt_hud_entities_range"] = "1";
	cvars["bxt_hud_entities_min"] = "1";
	cvars["bxt_hud_entities_max"] = "2";
	game.Hud();
	CHECK(engine.texts.size() == 2);
	CHECK(engine.Drew("1: player") && engine.Drew("2: func_rotating - fan"));
	CHECK(engine.texts[0].x == 2 && engine.texts[0].y == 32);
	engine.cvars["bxt_hud_entities_range"] = "0";

	cvars["bxt_hud_entities_avel"] = "1";
	game.Hud();
	CHECK(engine.texts.size() == 1 && engine.Drew("2: func_rotating - fan 0 100 0"));
	cvars["bxt_hud_entities_avel"] = "2";
	game.Hud();
	CHECK(engine.Drew("2: func_rotating - fan 0 100 0 | 12 2 | 10"));
	cvars["bxt_hud_entities_avel"] = "0";

	const auto physents = [&](const char* value, size_t texts, size_t drawn) {
		cvars["bxt_hud_physents"] = value;
		game.Hud();
		game.World();
		CHECK(engine.texts.size() == texts);
		CHECK(engine.drawn.size() == drawn);
	};
	physents("1", 6, 0);
	CHECK(engine.Drew("worldspawn") && engine.Drew("gEnt#: 0") && engine.Drew("onground: 1"));
	CHECK(engine.Drew("+|0: world | 0: worldspawn"));
	CHECK(engine.Drew("=|1: *5 | 2: func_rotating"));
	CHECK(engine.Drew("-|2: *9 | 4: func_door"));
	physents("2", 6, 1);
	physents("3", 6, 2);
	physents("4", 0, 2);
	physents("0", 0, 0);

	game.manager->Dispatch(Event::STUCK);
	CHECK(engine.ground_entity == -1);
	cvars["bxt_ch_set_groundentity"] = "19";
	game.manager->Dispatch(Event::STUCK);
	CHECK(engine.ground_entity == 19);

	// Copy the entity in front of the camera.
	engine.trace.entity = 2;
	game.manager->OnCommand({ "bxt_ch_rot_ent" });
	CHECK(engine.Has("Origin: 10 20 30") && engine.Has("AVelocity: 0 100 0"));
	CHECK(Near(engine.trace_end.x, 8193) && Near(engine.trace_end.y, 2));

	// The player is 90 units from the center, and it turns by 100 * 0.1 = 10 degrees.
	game.manager->OnCommand({ "bxt_ch_rot_ft", "0.1" });
	engine.trace = { false, false, true, false, 0.5f, { 101, 21, 30 }, 4, { 1, 0, 0 }, 2, 0 };
	cvars["bxt_hud_rotate_trace"] = "1";
	cvars["bxt_show_rotate_trace"] = "1";
	game.Hud();
	const double angle = 10 * M_PI / 180;
	CHECK(engine.trace_options.entity == 1);
	CHECK(Near(engine.trace_start.x, 100));
	CHECK(Near(engine.trace_end.x, 10 + 90 * std::cos(angle)));
	CHECK(Near(engine.trace_end.y, 20 + 90 * std::sin(angle)));
	CHECK(Near(engine.trace_end.z, 30));
	CHECK(engine.Drew("flFraction: 0.5") && engine.Drew("fInOpen: 1") && engine.Drew("pHit: func_rotating 2"));
	CHECK(engine.Drew("Frametime: 0.1"));
	game.World();
	CHECK(engine.drawn.size() == 4);

	game.manager->OnCommand({ "bxt_ch_rot_trace" });
	cvars["bxt_show_rotate_trace"] = "2";
	game.World();
	CHECK(engine.drawn.size() == 8);

	game.manager->OnCommand({ "bxt_ch_rot_pos", "1", "2" });
	CHECK(engine.Has("Usage: bxt_ch_rot_pos <x> <y> <z>"));
	game.manager->OnCommand({ "bxt_ch_rot_pos", "1", "2", "3" });
	game.manager->OnCommand({ "bxt_ch_rot_ft", "x" });

	// All displays on without a server, like in the main menu or in a demo.
	engine.active = false;
	engine.cvars["bxt_hud_entities_range"] = "1";
	cvars["bxt_hud_entities_avel"] = "2";
	cvars["bxt_hud_physents"] = "3";
	game.Hud();
	game.World();
	game.manager->OnCommand({ "bxt_ch_rot_ent" });
	CHECK(game.manager->AnyLoaded());
}

// Moves the fake player like pm_shared.c of the game does, on a flat floor at 0.
struct FakePlayerMove
{
	static constexpr int JUMP = 2, DUCK = 4, FORWARD = 8, LEFT = 512, RIGHT = 1024;

	Game& game;
	double dt = 0.01;
	double x = 0, y = 0, z = 0, vx = 0, vy = 0, vz = 0;
	bool on_ground = true;
	bool ducking = false;
	int old_buttons = 0;

	double Speed() const { return std::hypot(vx, vy); }

	void Accelerate(double yaw, double wish_speed, double cap)
	{
		const double add = cap - (vx * std::cos(yaw) + vy * std::sin(yaw));
		if (add <= 0)
			return;
		const double accel = std::min(10 * wish_speed * dt, add);
		vx += accel * std::cos(yaw);
		vy += accel * std::sin(yaw);
	}

	void Move(int buttons, double yaw)
	{
		vz -= 400 * dt;
		if ((buttons & JUMP) && !(old_buttons & JUMP) && on_ground) {
			on_ground = false;
			vz = std::sqrt(2 * 800 * 45.0) - 400 * dt;
		}
		if (on_ground) {
			vz = 0;
			const double speed = Speed();
			if (speed > 0) {
				const double scale = std::max(speed - std::max(speed, 100.0) * 4 * dt, 0.0) / speed;
				vx *= scale;
				vy *= scale;
			}
		}

		const int forward = buttons & FORWARD ? 1 : 0;
		const int side = (buttons & RIGHT ? 1 : 0) - (buttons & LEFT ? 1 : 0);
		if (forward || side) {
			const double wish_speed = 320 * (ducking ? 0.333 : 1);
			Accelerate(yaw + std::atan2(-side, forward), wish_speed, on_ground ? wish_speed : std::min(wish_speed, 30.0));
		}

		x += vx * dt;
		y += vy * dt;
		z += vz * dt;
		if (!on_ground) {
			vz -= 400 * dt;
			if (z <= 0 && vz <= 0) {
				z = vz = 0;
				on_ground = true;
			}
		}
		old_buttons = buttons;
		game.engine.time += static_cast<float>(dt);
		Publish(buttons, yaw);
	}

	void Publish(int buttons, double yaw)
	{
		game.engine.entities.resize(2);
		game.engine.entities[1]
			.Set(Field::movetype, 3).Set(Field::waterlevel, 0.0).Set(Field::health, 100.0).Set(Field::friction, 1)
			.Set(Field::maxspeed, 0.0).Set(Field::button, buttons)
			.Set(Field::flags, (on_ground ? 512 : 0) | (ducking ? 16384 : 0))
			.Set(Field::origin, Vec3{ float(x), float(y), float(z) })
			.Set(Field::velocity, Vec3{ float(vx), float(vy), float(vz) })
			.Set(Field::v_angle, Vec3{ 0, float(yaw * 180 / 3.14159265358979), 0 });
		game.manager->Dispatch(Event::FRAME);
	}

	// Strafes to the left with the keys, off the best angle by this many degrees. Returns the gained speed.
	double Strafe(int count, double degrees, int side = LEFT)
	{
		const double before = Speed();
		for (int i = 0; i < count; ++i) {
			const double accel = 10 * 320 * (ducking ? 0.333 : 1) * dt;
			const double best = std::acos(std::max(0.0, std::min(1.0, (30 - accel) / Speed())));
			const double sign = side == LEFT ? 1 : -1;
			// The keys point 90 degrees to the side of the view.
			const double yaw = std::atan2(vy, vx) + sign * (best + degrees * 3.14159265358979 / 180 - 3.14159265358979 / 2);
			Move(side, yaw);
		}
		return Speed() - before;
	}

	// Falls to the ground, and presses jump this many frames after the first ground frame. Negative is too early.
	// With hold, the button is held from the press on. Returns whether the player is in the air.
	bool LandAndJump(int offset, bool hold, int second_press = 1000)
	{
		on_ground = false;
		x = y = 0;
		vx = 400;
		vy = 0;
		// Find the landing with a copy which the plugin doesn't see.
		z = 40;
		vz = 0;
		int landing = 0;
		for (double h = z, v = vz; ; ++landing) {
			v -= 400 * dt;
			h += v * dt;
			v -= 400 * dt;
			if (h <= 0)
				break;
		}
		Publish(0, 0);
		for (int i = 0; i <= landing + 1 + std::max(offset, second_press == 1000 ? 0 : second_press) + 5; ++i) {
			const int press = landing + 1 + offset;
			const bool jump = i == press || (hold && i > press) || i == landing + 1 + second_press;
			Move(jump ? JUMP : 0, 0);
		}
		return !on_ground;
	}
};

static void TestStrafeGuide()
{
	Game game;
	auto& engine = game.engine;
	game.Copy("strafe-guide");
	TurnOnAll(*game.manager);
	CHECK(engine.Has("Loaded plugin strafe-guide"));
	game.Hud();
	CHECK(engine.texts.empty());

	const auto drew = [&](const std::string& start) {
		game.Hud();
		return std::any_of(engine.texts.begin(), engine.texts.end(), [&](const auto& t) {
			return t.text.compare(0, start.size(), start) == 0;
		});
	};
	const auto mark = [&] {
		game.Hud();
		for (const auto& t : engine.texts)
			if (t.text == "o")
				return t.x;
		return -1;
	};

	FakePlayerMove player{ game };
	const auto start = [&](double speed) {
		player.on_ground = false;
		player.z = 100000; // Doesn't land.
		player.vz = 0;
		player.vx = speed;
		player.vy = 0;
	};

	// Different frame rates, speeds, sides and ducking have different best angles.
	for (const double dt : { 0.01, 0.004, 0.001 })
		for (const double speed : { 320.0, 600.0, 1500.0 })
			for (const int side : { FakePlayerMove::LEFT, FakePlayerMove::RIGHT })
				for (const bool ducking : { false, true }) {
					game.manager->Load("strafe-guide");
					player.dt = dt;
					player.ducking = ducking;
					const int count = static_cast<int>(0.5 / dt);

					start(speed);
					const double best = player.Strafe(count, 0, side);
					CHECK(best > 0);
					CHECK(drew("Good 100%") || drew("Good 99%"));
					CHECK(std::abs(mark() - 318) <= 1);

					start(speed);
					CHECK(player.Strafe(count, -6, side) < best);
					CHECK(drew("Too slow"));
					CHECK(mark() < 310);

					start(speed);
					CHECK(player.Strafe(count, 6, side) < best);
					CHECK(drew("Too fast"));
					CHECK(mark() > 326);
				}

	// The percentage is the part of the possible speed which the player really gained.
	{
		game.manager->Load("strafe-guide");
		player.dt = 0.01;
		player.ducking = false;
		start(600);
		const double gained = player.Strafe(60, -1);
		start(600);
		const double part = gained / player.Strafe(60, 0);
		start(600);
		player.Strafe(60, -1);
		game.Hud();
		int percent = -1;
		for (const auto& t : engine.texts)
			if (const auto space = t.text.find(' '); t.text.back() == '%')
				percent = std::atoi(t.text.c_str() + space);
		CHECK(Near(percent, part * 100, 2));
	}

	// No strafe without the keys, and the text goes away.
	for (int i = 0; i < 60; ++i)
		player.Move(0, 0);
	game.Hud();
	CHECK(engine.texts.empty());
	start(400);
	for (int i = 0; i < 60; ++i)
		player.Move(FakePlayerMove::FORWARD, 0);
	game.Hud();
	CHECK(engine.texts.empty());

	// Jumps.
	player.LandAndJump(0, false);
	CHECK(drew("1 FOG") && drew("Perfect"));
	CHECK(Near(player.Speed(), 400)); // 1 FOG has no friction.
	player.LandAndJump(1, false);
	CHECK(drew("2 FOG") && drew("Too late by 1 frame"));
	CHECK(player.Speed() < 400);
	player.LandAndJump(4, true);
	CHECK(drew("5 FOG") && drew("Too late by 4 frames"));
	// The closer press is shown.
	player.LandAndJump(-2, false, 3);
	CHECK(drew("4 FOG") && drew("Too early by 2 frames"));
	player.LandAndJump(-5, false, 2);
	CHECK(drew("3 FOG") && drew("Too late by 2 frames"));
	// An early press doesn't matter if the jump was perfect.
	player.LandAndJump(-3, false, 0);
	CHECK(drew("1 FOG") && drew("Perfect"));
	// Held from before the landing, so there's no jump.
	CHECK(!player.LandAndJump(-1, true));
	for (int i = 0; i < 60; ++i)
		player.Move(FakePlayerMove::JUMP, 0);
	CHECK(drew("No jump") && drew("Too early by 1 frame"));
	// Standing for long before the jump.
	for (int i = 0; i < 250; ++i)
		player.Move(0, 0);
	player.Move(FakePlayerMove::JUMP, 0);
	CHECK(!player.on_ground);
	game.Hud();
	CHECK(engine.texts.empty());

	// Pausing on the ground doesn't add frames.
	player.LandAndJump(-20, false, -20);
	player.on_ground = true;
	game.manager->Load("strafe-guide");
	player.on_ground = false;
	player.z = 0.1;
	player.vz = -100;
	player.old_buttons = 0;
	player.Publish(0, 0);
	player.Move(0, 0);
	CHECK(player.on_ground);
	for (int i = 0; i < 50; ++i)
		game.manager->Dispatch(Event::FRAME);
	player.Move(FakePlayerMove::JUMP, 0);
	CHECK(drew("1 FOG"));

	// Ducktap: the player is moved up without a jump.
	player.z = 0.1;
	player.vz = -100;
	player.Move(0, 0);
	player.Move(FakePlayerMove::DUCK, 0);
	player.on_ground = false;
	player.z = 18;
	player.Move(0, 0);
	CHECK(drew("2 FOG") && drew("Ducktap"));

	engine.cvars["bxt_hud_jump_guide"] = "0";
	start(600);
	player.Strafe(20, 0);
	CHECK(drew("Good") && !drew("2 FOG"));
	engine.cvars["bxt_hud_strafe_guide"] = "0";
	game.Hud();
	CHECK(engine.texts.empty());

	// Without a server and in the menu.
	engine.cvars["bxt_hud_strafe_guide"] = engine.cvars["bxt_hud_jump_guide"] = "1";
	engine.active = false;
	game.manager->Dispatch(Event::FRAME);
	game.manager->Dispatch(Event::MAP, "c1a0");
	game.Hud();
	CHECK(engine.texts.empty());
	CHECK(game.manager->GetLoaded().size() == 1);

	// The time it takes in one frame.
	engine.active = true;
	start(600);
	const auto begin = std::chrono::steady_clock::now();
	for (int i = 0; i < 1000; ++i) {
		player.Strafe(1, 0);
		game.Hud();
	}
	const std::chrono::duration<double, std::micro> time = std::chrono::steady_clock::now() - begin;
	std::cout << "Strafe guide: " << time.count() / 1000 << " microseconds per frame\n";
}

static void TestStrafeGuideStats()
{
	// Bunnyhops for some seconds and returns the distance.
	struct Run
	{
		Game game;
		FakePlayerMove player{ game };
		double distance = 0;

		Run()
		{
			game.Copy("strafe-guide");
			TurnOnAll(*game.manager);
			player.vx = 320;
			player.Publish(0, 0);
		}
		void Hop(double seconds, int fog, double degrees)
		{
			int ground = 0;
			for (int i = 0; i < seconds / player.dt; ++i) {
				ground = player.on_ground ? ground + 1 : 0;
				distance += player.Speed() * player.dt;
				const bool jump = ground == fog;
				if (player.on_ground && !jump)
					player.Move(0, 0);
				else
					player.Strafe(1, degrees, FakePlayerMove::LEFT | (jump ? FakePlayerMove::JUMP : 0));
			}
		}
		std::string Stats()
		{
			game.engine.console.clear();
			game.manager->OnCommand({ "bxt_strafe_guide_stats" });
			return game.engine.console;
		}
		// Reads the numbers of the first line with this map.
		void Lost(const char* map, double& fog, double& strafes)
		{
			const auto text = Stats();
			const auto at = text.find(std::string(map) + ": ");
			fog = strafes = -1;
			if (at != std::string::npos)
				std::sscanf(text.c_str() + text.find('(', at), "(FOG %lf s, strafes %lf s)", &fog, &strafes);
		}
	};
	double fog, strafes;

	{
		Run run;
		CHECK(run.Stats().find("There are no jumps") != std::string::npos);
	}

	Run perfect;
	perfect.Hop(5, 1, 0);
	perfect.Lost("c1a0", fog, strafes);
	CHECK(fog >= 0 && fog < 0.02 && strafes >= 0 && strafes < 0.02);
	CHECK(perfect.Stats().find("100% with 1 FOG, average 1.0 FOG, 0 too early, 0 too late, strafes 100%") != std::string::npos);

	// Compares the estimate with a perfect run which needs less time for the same distance.
	const auto real_loss = [](double seconds, double distance) {
		Run run;
		int moves = 0;
		int ground = 0;
		while (run.distance < distance) {
			ground = run.player.on_ground ? ground + 1 : 0;
			run.distance += run.player.Speed() * run.player.dt;
			run.player.Strafe(1, 0, FakePlayerMove::LEFT | (ground == 1 ? FakePlayerMove::JUMP : 0));
			++moves;
		}
		return seconds - moves * run.player.dt;
	};

	Run bad_fog;
	bad_fog.Hop(5, 4, 0);
	bad_fog.Lost("c1a0", fog, strafes);
	double real = real_loss(5, bad_fog.distance);
	std::cout << "Bad FOG: estimated " << fog << " + " << strafes << ", real " << real << "\n";
	CHECK(real > 0.2 && std::fabs(fog - real) < real * 0.35 && strafes < 0.05);

	Run bad_strafes;
	bad_strafes.Hop(5, 1, -2);
	bad_strafes.Lost("c1a0", fog, strafes);
	real = real_loss(5, bad_strafes.distance);
	std::cout << "Bad strafes: estimated " << fog << " + " << strafes << ", real " << real << "\n";
	CHECK(real > 0.2 && std::fabs(strafes - real) < real * 0.35 && fog < 0.05);

	// Stopping isn't lost time.
	Run stop;
	stop.Hop(2, 1, 0);
	for (int i = 0; i < 300; ++i)
		stop.player.Move(0, 0);
	stop.Lost("c1a0", fog, strafes);
	CHECK(fog < 0.02 && strafes < 0.02);

	// Another map, the total, saving and the timer.
	auto& game = bad_fog.game;
	game.Hud();
	CHECK(!game.engine.Drew("Last map: c1a0"));
	game.manager->Dispatch(Event::MAP, "c1a0"); // Loading a save on the same map.
	game.Hud();
	CHECK(!game.engine.Drew("Last map: c1a0"));
	game.manager->Dispatch(Event::MAP, "c1a1");
	game.Hud();
	CHECK(game.engine.Drew("Last map: c1a0") && game.engine.Drew("Time lost: 0.94 s") && game.engine.Drew("Too early: 0, too late: 6"));
	// It stays for 10 seconds, even if the game time jumps while loading.
	game.engine.time += 500;
	const auto show = [&](int frames) {
		for (int i = 0; i < frames; ++i) {
			game.engine.time += 0.125f;
			game.Hud();
		}
		return game.engine.Drew("Last map: c1a0");
	};
	CHECK(show(78));
	CHECK(!show(4));
	// Nothing happened on this map. Then it's turned off.
	game.manager->Dispatch(Event::MAP, "c1a2");
	CHECK(!show(1) && !game.engine.Drew("Last map: c1a1"));
	game.manager->Dispatch(Event::MAP, "c1a0");
	game.manager->Dispatch(Event::MAP, "c1a1");
	CHECK(show(1));
	game.engine.cvars["bxt_hud_strafe_guide_map_stats"] = "0";
	CHECK(!show(1));
	bad_fog.player.Publish(0, 0);
	bad_fog.Hop(3, 3, 0);
	const auto text = bad_fog.Stats();
	CHECK(text.find("c1a0: ") < text.find("c1a1: ") && text.find("c1a1: ") < text.find("All maps: "));
	std::cout << text;
	std::string file;
	const auto path = game.folder / "strafe-guide" / "stats.txt";
	game.engine.console.clear();
	game.manager->Dispatch(Event::TIMER, "stop");
	CHECK(game.engine.console.empty());
	game.engine.cvars["bxt_strafe_guide_stats_auto"] = "1";
	game.manager->Dispatch(Event::TIMER, "stop");
	CHECK(game.engine.Has("All maps: ") && !ReadFile(path, file));
	game.engine.cvars["bxt_strafe_guide_stats_auto"] = "2";
	game.manager->Dispatch(Event::TIMER, "stop");
	CHECK(ReadFile(path, file) && file.find("BXT timer 1:01.500") != std::string::npos && file.find("All maps: ") != std::string::npos);

	// The settings and the stats are both in the plugin's folder, and stay there after restarting the game.
	game.manager->OnEngineUnload();
	game.engine.cvars.clear();
	game.engine.commands.clear();
	game.manager = std::make_unique<Manager>(game.engine, game.folder);
	game.manager->Restore();
	CHECK(game.manager->AnyLoaded() && game.engine.cvars["bxt_strafe_guide_stats_auto"] == "2");
	std::string after;
	CHECK(ReadFile(path, after) && after == file);

	game.manager->Dispatch(Event::TIMER, "reset");
	CHECK(bad_fog.Stats().find("There are no jumps") != std::string::npos);
	CHECK(game.manager->AnyLoaded());

	// Scrolling: presses every this many frames.
	const auto scroll = [](int every, int count, int length = 1) {
		Run run;
		run.player.on_ground = false;
		run.player.z = 100000;
		for (int i = 0; i < every * count + 20; ++i)
			run.player.Move(i < every * count && i % every < length ? FakePlayerMove::JUMP : 0, 0);
		run.game.Hud();
		std::string result;
		for (const auto& t : run.game.engine.texts)
			result += t.text + "\n";
		return result;
	};
	CHECK(scroll(2, 10) == "Scroll good\n50 per second\n");
	CHECK(scroll(3, 10) == "Scroll good\n33 per second\n");
	CHECK(scroll(6, 10) == "Scroll too slow\n17 per second\n");
	CHECK(scroll(4, 10, 3) == "Scroll too fast\n76 per second, 20 of 30 ignored\n");
	CHECK(scroll(2, 2).empty()); // Too short.
	CHECK(scroll(12, 5, 8).empty()); // A key.
	CHECK(scroll(1, 50).empty()); // Holding a key.
}

// Memory of a fake server library with the functions and objects that the plugin looks for. The state is the offset
// of m_MonsterState, which is different in the versions of the game.
static void TestHlinspect(uint32_t state, uint8_t active_sound)
{
	Game game;
	auto& engine = game.engine;
	std::vector<uint8_t> memory(0x20000);
	const auto base = static_cast<uint32_t>(reinterpret_cast<uintptr_t>(memory.data()));
	engine.memory = reinterpret_cast<uintptr_t>(memory.data());
	engine.memory_size = memory.size();
	const auto put = [&](uint32_t offset, auto value) { std::memcpy(&memory[offset], &value, sizeof(value)); };
	const auto put_vector = [&](uint32_t offset, Vec3 value) { put(offset, value); };
	const auto code = [&](uint32_t offset, std::initializer_list<int> bytes) {
		for (const int byte : bytes)
			memory[offset++] = static_cast<uint8_t>(byte);
	};

	// CBaseMonster::ChangeSchedule.
	code(0x1000, { 0x8B, 0x44, 0x24, 0x04, 0x33, 0xD2, 0x89, 0x81 });
	put(0x1008, state + 0xc);
	for (const uint32_t i : { 0, 1, 2, 3 }) {
		code(0x100C + i * 6, { 0x89, 0x91 });
		put(0x100E + i * 6, std::array<uint32_t, 4>{ state + 0x10, state + 8, 0xF0, 0x268 }[i]);
	}
	// CBaseMonster::RouteNew.
	code(0x1100, { 0x33, 0xC0, 0x89, 0x81, 0, 0, 0, 0, 0x89, 0x81, 0, 0, 0, 0, 0xC3, 0x90, 0x8B, 0x81, 0, 0, 0, 0, 0xC1, 0xE0, 0x04 });
	put(0x1104, state + 0x14 + 0xc);
	put(0x110A, state + 0x98);
	// CSoundEnt::ActiveList.
	code(0x1200, { 0xA1, 0, 0, 0, 0, 0x85, 0xC0, 0x75, 0x04, 0x83, 0xC8, 0xFF, 0xC3, 0x8B, 0x40, active_sound, 0xC3 });
	put(0x1201, base + 0x2000);

	// Two sounds, the second one is the last.
	put(0x2000, base + 0x3000);
	put(0x3000 + active_sound, 5);
	const auto pool = 0x3000 + active_sound + 12;
	put_vector(pool + 5 * 0x20, { 1, 2, 3 });
	put(pool + 5 * 0x20 + 0xc, 1 | 32);
	put(pool + 5 * 0x20 + 0x18, 0);
	put_vector(pool, { 4, 5, 6 });
	put(pool + 0xc, 4);
	put(pool + 0x18, -1);

	// A monster in a script, with a schedule and a route of two points.
	const uint32_t monster = 0x5000, script = 0x6000;
	put(monster + state, 2);
	put(monster + state + 0xc, base + 0x7000);
	put(monster + state + 0x10, 1);
	put(monster + state + 0x124, base + script);
	put(monster + state + 0xb0, 5);
	put(monster + state + 0x98, 1);
	const auto route = monster + state + 0x14;
	put(route + 0xc, 1);
	put_vector(route + 0x10, { 10, 0, 0 });
	put(route + 0x1c, 1 << 5);
	put_vector(route + 0x20, { 20, 0, 0 });
	put(route + 0x2c, 1 << 7);
	put(route + 0x3c, 1 << 7);
	put(0x7000, base + 0x7100);
	put(0x7004, 2);
	put(0x7010, base + 0x7200);
	put(0x7108, 18);
	put(0x710C, 0.5f);
	std::memcpy(&memory[0x7200], "Chase Enemy", 12);
	put(script + state + 0x13c, 64.0f);
	put(script + state + 0x158, 1);

	// Three nodes with two links, one of them through a door.
	engine.world_graph = base + 0x8000;
	put(0x8000 + 0xc, base + 0x9000);
	put(0x8000 + 0x10, base + 0xA000);
	put(0x8000 + 0x18, 3);
	put(0x8000 + 0x1c, 2);
	for (const uint32_t i : { 0, 1, 2 })
		put_vector(0x9000 + i * 0x58, { i * 100.0f, 0, 0 });
	put(0xA004, 1);
	put(0xA018, 1);
	put(0xA01C, 2);
	put(0xA020, base + 0xB000);

	engine.entities.resize(6);
	engine.entities[1].Set(Field::classname, "player").Set(Field::origin, Vec3{});
	engine.entities[2].Set(Field::classname, "monster_scientist").Set(Field::origin, Vec3{ 5, 6, 7 })
		.Set(Field::angles, Vec3{ 0, 90, 0 }).Set(Field::mins, Vec3{ -16, -16, 0 }).Set(Field::maxs, Vec3{ 16, 16, 72 })
		.SetAddress(Field::private_data, base + monster);
	engine.entities[3].Set(Field::classname, "scripted_sequence").Set(Field::targetname, "script").Set(Field::origin, Vec3{ 9, 9, 9 })
		.SetAddress(Field::private_data, base + script);
	engine.entities[4].Set(Field::classname, "func_door").Set(Field::origin, Vec3{}).Set(Field::mins, Vec3{}).Set(Field::maxs, Vec3{ 1, 1, 1 })
		.SetAddress(Field::entvars, base + 0xB000);
	engine.entities[5].Set(Field::classname, "info_bigmomma").Set(Field::origin, Vec3{});

	game.Copy("hlinspect");
	TurnOnAll(*game.manager);
	CHECK(engine.Has("Loaded plugin hlinspect 1.0."));
	game.Hud();
	game.World();
	CHECK(engine.texts.empty() && engine.drawn.empty());

	engine.trace.entity = 3;
	game.manager->OnCommand({ "hli_npc_track_add" });
	CHECK(engine.Has("Aim at a monster."));
	engine.trace.entity = 2;
	game.manager->OnCommand({ "hli_npc_track_add" });
	game.manager->OnCommand({ "hli_npc_track_add" });
	game.Hud();
	CHECK(engine.texts.size() == 7);
	CHECK(engine.Drew("State: Combat") && engine.Drew("Schedule: Chase Enemy") && engine.Drew("Task: RunPath (0.5)"));
	CHECK(engine.Drew("0 90") && engine.Drew("5 6 7") && engine.Drew("Interruptible") && engine.Drew("In PVS"));
	engine.console.clear();
	game.manager->OnCommand({ "hli_npc_track_list" });
	CHECK(engine.console == "2: monster_scientist\n");
	game.manager->OnCommand({ "hli_npc_track_del" });

	engine.cvars["hli_sounds"] = "1";
	game.Hud();
	CHECK(engine.texts.size() == 2 && engine.Drew("Combat Danger") && engine.Drew("Player"));
	engine.cvars["hli_sounds"] = "0";

	const auto lines = [&] {
		std::vector<Vec3> found;
		for (const auto& drawn : engine.drawn)
			if (drawn.primitive == Primitive::LINES)
				found.insert(found.end(), drawn.vertices.begin(), drawn.vertices.end());
		return found;
	};
	engine.cvars["hli_routes"] = "1";
	game.World();
	CHECK(lines().size() == 4 && lines()[0].x == 5 && lines()[1].x == 10 && lines()[2].x == 10 && lines()[3].x == 20);
	engine.cvars["hli_routes"] = "0";

	engine.cvars["hli_sound_links"] = "1";
	game.World();
	CHECK(lines().size() == 2 && lines()[0].x == 5 && lines()[1].x == 1 && lines()[1].z == 3);
	engine.cvars["hli_sound_links"] = "0";

	engine.cvars["hli_nodes"] = "1";
	game.World();
	CHECK(lines().size() == 4 && lines()[1].x == 100 && lines()[3].x == 200);
	// Two parts for each of the three nodes, the links and the door.
	const auto with_links = engine.drawn.size();
	engine.cvars["hli_node_links"] = "0";
	game.World();
	CHECK(engine.drawn.size() == 6 && with_links == 8);
	engine.cvars["hli_nodes"] = "0";

	engine.cvars["hli_cine"] = "1";
	game.World();
	CHECK(lines().size() == 2 && lines()[0].x == 9 && lines()[1].x == 5);
	// Upside down, because it's interruptible.
	CHECK(engine.drawn[0].vertices[0].z == 29 && engine.drawn[1].vertices[0].z == 9);
	const auto without_radius = engine.drawn.size();
	game.manager->OnCommand({ "hli_cine_radius_nearest_add" });
	CHECK(engine.Has("Showing the radius of 3: scripted_sequence - script"));
	game.World();
	CHECK(engine.drawn.size() > without_radius);
	float top = 0;
	for (const auto& drawn : engine.drawn)
		for (const auto& vertex : drawn.vertices)
			top = std::max(top, vertex.z);
	CHECK(Near(top, 9 + 64));
	game.manager->OnCommand({ "hli_cine_radius_nearest_del" });
	game.World();
	CHECK(engine.drawn.size() == without_radius);
	game.manager->OnCommand({ "hli_cine_radius_all" });
	game.World();
	CHECK(engine.drawn.size() > without_radius);
	game.manager->OnCommand({ "hli_cine_radius_clear" });
	engine.cvars["hli_cine"] = "0";

	engine.cvars["hli_bbox"] = "1";
	engine.cvars["hli_bigmomma"] = "1";
	game.World();
	CHECK(engine.drawn.size() == 3);
	engine.console.clear();
	game.manager->OnCommand({ "hli_status" });
	CHECK(engine.Has("Monsters: Half-Life, m_MonsterState at 0x") && engine.Has("Routes: found") && engine.Has("Sounds: found"));

	// Everything on with broken pointers, with an unknown game library and without a server.
	for (const auto name : { "nodes", "node_links", "cine", "routes", "sounds", "sound_links" })
		engine.cvars["hli_" + std::string(name)] = "1";
	game.manager->OnCommand({ "hli_npc_track_add" });
	const auto all = [&] {
		game.Hud();
		game.World();
		CHECK(game.manager->AnyLoaded());
		if (!game.manager->AnyLoaded())
			std::cout << engine.console;
	};
	std::fill(memory.begin() + 0x2000, memory.end(), 0xFF);
	all();
	std::fill(memory.begin() + 0x2000, memory.end(), 0x7F);
	all();
	std::fill(memory.begin(), memory.end(), 0);
	engine.memory_size -= 0x1000;
	engine.console.clear();
	all();
	all();
	CHECK(engine.console.find("isn't supported") != std::string::npos);
	CHECK(engine.console.find("isn't supported") == engine.console.rfind("isn't supported"));
	engine.active = false;
	all();
	for (const auto name : { "npc_track_add", "npc_track_list", "npc_track_del", "cine_radius_nearest_add", "cine_radius_nearest_del", "status" })
		game.manager->OnCommand({ "hli_" + std::string(name) });
	CHECK(game.manager->AnyLoaded());
	if (!game.manager->AnyLoaded())
		std::cout << engine.console;
}

// Hooks made in the same way as in Bunnymod XT.
class ClientDLL
{
	HOOK_DECL(int, __cdecl, Add, int a, int b)
	HOOK_DECL(void, __cdecl, Count)
	HOOK_DECL(int, __cdecl, HUD_Key_Event, int down, int key, const char* binding)

public:
	static ClientDLL& GetInstance()
	{
		static ClientDLL instance;
		return instance;
	}
	void Found() { ORIG_Add = [](int a, int b) { return a + b; }; }
	int count = 0;
};
HOOK_DEF_2(ClientDLL, int, __cdecl, Add, int, a, int, b)
{
	return ORIG_Add(a, b) * 10;
}
HOOK_DEF_0(ClientDLL, void, __cdecl, Count)
{
	++count;
}
HOOK_DEF_3(ClientDLL, int, __cdecl, HUD_Key_Event, int, down, int, key, const char*, binding)
{
	return 1;
}

static int (*next_a)(int, int);
static int (*next_b)(int, int);

static void TestHooks()
{
	const auto detour_a = [](int a, int b) { return next_a(a, b) + 1; };
	const auto detour_b = [](int a, int b) { return a < 0 ? -1 : next_b(a, b) + 2; };
	int (*const a)(int, int) = detour_a;
	int (*const b)(int, int) = detour_b;
	const auto add = [](const void* owner, const char* name, int (*detour)(int, int), int (**next)(int, int)) {
		return HookPoints::Add(owner, name, reinterpret_cast<void*>(detour), reinterpret_cast<void**>(next));
	};
	auto& client = ClientDLL::GetInstance();
	int first, second;

	// Can be hooked before the function is found.
	CHECK(!HookPoints::Original("client:Add"));
	CHECK(add(&first, "client:Add", a, &next_a));
	client.Found();
	CHECK(reinterpret_cast<int (*)(int, int)>(HookPoints::Original("client:Add"))(2, 3) == 5);
	CHECK(ClientDLL::HOOKED_Add(2, 3) == 51);

	CHECK(!add(&first, "client:Add", a, &next_a));
	CHECK(!add(&first, "client:Nope", a, &next_a) && !add(&first, "server:Add", a, &next_a));
	CHECK(!add(&first, "Add", a, &next_a) && !add(&first, "client:", a, &next_a));
	CHECK(!HookPoints::Original("client:Nope") && !HookPoints::Remove(&second, "client:Add"));

	// Two plugins, and the first one is unloaded first.
	CHECK(add(&second, "client:Add", b, &next_b));
	CHECK(ClientDLL::HOOKED_Add(2, 3) == 53);
	CHECK(ClientDLL::HOOKED_Add(-2, 3) == -1);
	CHECK(HookPoints::Remove(&first, "client:Add"));
	CHECK(ClientDLL::HOOKED_Add(2, 3) == 52);
	HookPoints::RemoveAll(&second);
	CHECK(ClientDLL::HOOKED_Add(2, 3) == 50);

	ClientDLL::HOOKED_Count();
	CHECK(client.count == 1);
	void (*const nothing)() = [] {};
	void* next;
	CHECK(HookPoints::Add(&first, "client:Count", reinterpret_cast<void*>(nothing), &next));
	ClientDLL::HOOKED_Count();
	CHECK(client.count == 1);
	reinterpret_cast<void (*)()>(next)();
	CHECK(client.count == 2);
	HookPoints::RemoveAll(&first);
	ClientDLL::HOOKED_Count();
	CHECK(client.count == 3);

	// An outer detour is called first, also when other ones come after it.
	CHECK(HookPoints::Add(&first, "client:Add", reinterpret_cast<void*>(a), reinterpret_cast<void**>(&next_a), true));
	CHECK(add(&second, "client:Add", b, &next_b));
	CHECK(ClientDLL::HOOKED_Add(-2, 3) == 0);
	HookPoints::RemoveAll(&second);
	CHECK(ClientDLL::HOOKED_Add(2, 3) == 51);
	HookPoints::RemoveAll(&first);
	CHECK(ClientDLL::HOOKED_Add(2, 3) == 50);
}

static int (BXT_CALL *original_a)(int);
static int (BXT_CALL *original_b)(int);
static int (BXT_CALL *original_c)(int);

static void TestFunctionHooks()
{
	FakeEngine engine;
	auto& game = engine.function;
	const auto target = static_cast<void*>(&game);
	int first, second, third;

	struct Detours
	{
		static int BXT_CALL A(int x) { return original_a(x) + 1; }
		static int BXT_CALL B(int x) { return x < 0 ? -1 : original_b(x) * 10; }
		static int BXT_CALL C(int x) { return original_c(x) + 3; }
	};
	const auto a = reinterpret_cast<void*>(&Detours::A);
	const auto b = reinterpret_cast<void*>(&Detours::B);
	const auto c = reinterpret_cast<void*>(&Detours::C);
	const auto out_a = reinterpret_cast<void**>(&original_a);
	const auto out_b = reinterpret_cast<void**>(&original_b);
	const auto out_c = reinterpret_cast<void**>(&original_c);

	{
		FunctionHooks hooks(engine);
		CHECK(!hooks.Add(&first, nullptr, a, out_a) && !hooks.Add(&first, target, nullptr, out_a));
		CHECK(!hooks.Add(&first, target, a, nullptr) && !hooks.Remove(&first, target));

		// The game doesn't let it be hooked, for example because Bunnymod XT already does.
		engine.can_hook = false;
		CHECK(!hooks.Add(&first, target, a, out_a) && *out_a == target);
		engine.can_hook = true;

		CHECK(hooks.Add(&first, target, a, out_a));
		CHECK(game.Call(5) == 11 && original_a(5) == 10);
		CHECK(!hooks.Add(&first, target, c, out_c) && !original_c);
		CHECK(!hooks.Remove(&second, target));

		// The last one is called first, and the pointers of the others don't change.
		const auto kept = original_a;
		CHECK(hooks.Add(&second, target, b, out_b));
		CHECK(game.Call(5) == 110 && game.Call(-5) == -1);
		const auto kept_b = original_b;
		CHECK(hooks.Add(&third, target, c, out_c));
		CHECK(game.Call(5) == 113);
		CHECK(engine.times_hooked == 1 && original_a == kept && original_b == kept_b);

		// Unloading the one in the middle, the first and the last. What it called before still gets to the function.
		CHECK(hooks.Remove(&second, target));
		CHECK(static_cast<void*>(&game) == reinterpret_cast<void*>(original_b));
		CHECK(game.Call(5) == 14);
		CHECK(hooks.Add(&second, target, b, out_b));
		CHECK(game.Call(5) == 140);
		hooks.RemoveAll(&first);
		CHECK(game.Call(5) == 130);
		hooks.RemoveAll(&second);
		CHECK(game.Call(5) == 13);
		CHECK(engine.times_hooked == 1);
		hooks.RemoveAll(&third);
		CHECK(game.Call(5) == 10 && engine.hooks.empty());
		CHECK(kept(5) == 10 && kept_b(5) == 10 && original_c(5) == 10);
		hooks.ForgetRemoved();

		// The plugin system's own detour is called after the ones that are already there, also when it can't be hooked at first.
		CHECK(hooks.Add(&first, target, a, out_a) && hooks.Add(&third, target, b, out_b, true));
		CHECK(game.Call(5) == 101 && engine.times_hooked == 2);
		hooks.RemoveAll(&first);
		CHECK(game.Call(5) == 100);
		hooks.RemoveAll(&third);
		CHECK(game.Call(5) == 10 && engine.hooks.empty());

		// The library is loaded again to the same address. Both plugins hook it again, one after the other.
		CHECK(hooks.Add(&first, target, a, out_a) && hooks.Add(&second, target, b, out_b));
		game.Reload();
		CHECK(game.Call(5) == 10);
		CHECK(hooks.Remove(&second, target) && hooks.Add(&second, target, b, out_b));
		CHECK(game.Call(5) == 110);
		CHECK(hooks.Remove(&first, target) && hooks.Add(&first, target, a, out_a));
		CHECK(game.Call(5) == 101);
		CHECK(engine.times_hooked == 4);

		// It can't be hooked again, so the new one is refused, and the others don't stop the game's function.
		game.Reload();
		engine.can_hook = false;
		CHECK(!hooks.Add(&third, target, c, out_c));
		engine.can_hook = true;
		CHECK(game.Call(5) == 10);
		CHECK(hooks.Add(&third, target, c, out_c));
		CHECK(game.Call(5) == 104);

		// Another program has hooked it over this, which isn't undone.
		const auto ours = game.code;
		game.code = a;
		hooks.RemoveAll(&third);
		CHECK(hooks.Add(&third, target, c, out_c) && game.code == a);
		game.code = ours;
		CHECK(game.Call(5) == 104);
		hooks.RemoveAll(&first);
		hooks.RemoveAll(&second);
		hooks.RemoveAll(&third);
		CHECK(game.Call(5) == 10 && engine.hooks.empty());
	}

	// More of them than what fits into one page of memory.
	std::vector<std::unique_ptr<Jump>> jumps;
	for (int i = 0; i < 1000; ++i) {
		jumps.push_back(std::make_unique<Jump>());
		*jumps.back()->Target() = game.code;
	}
	CHECK(std::all_of(jumps.begin(), jumps.end(), [](const auto& jump) {
		return reinterpret_cast<int (BXT_CALL*)(int)>(jump->Address())(4) == 8;
	}));
}

// Two native plugins that hook the same function, and one uses the functions of the other.
static void TestTogether()
{
	Game game;
	auto& engine = game.engine;
	auto& manager = *game.manager;
	const auto file = fs::path(OFFER_LIBRARY).extension().string();
	const auto add = [&](const std::string& name, const char* library) {
		fs::create_directories(game.folder / name);
		fs::copy_file(library, game.folder / name / ("plugin" + file));
	};
	const auto reset = [&] { engine.console.clear(); };
	const auto ask = [&] {
		reset();
		manager.OnCommand({ "bxt_request" });
		return engine.console;
	};
	add("a-request", REQUEST_LIBRARY);
	add("offer", OFFER_LIBRARY);
	game.Write("script/main.lua", R"(
		bxt.on("plugin_load", function(name) print("script: load", name) end)
		bxt.on("plugin_unload", function(name) print("script: unload", name) end)
	)");

	// The plugin that asks is loaded first.
	TurnOnAll(manager);
	CHECK(engine.Has("a-request: load offer 1"));
	CHECK(engine.function.Call(5) == 211);
	CHECK(ask() == "answer 42, newer 0, unknown 0\n");

	reset();
	CHECK(manager.Unload("offer"));
	CHECK(engine.Has("a-request: unload offer 0, kept 42\n"));
	CHECK(engine.Has("script: unload offer") || engine.Has("script: unload\toffer"));
	CHECK(engine.console.find("a-request: unload offer") < engine.console.find("offer: unload"));
	CHECK(engine.function.Call(5) == 110);
	CHECK(ask() == "nothing\n");

	reset();
	CHECK(manager.Load("offer"));
	game.Wait();
	CHECK(engine.Has("a-request: load offer 1"));
	CHECK(engine.Has("script: load offer") || engine.Has("script: load\toffer"));
	CHECK(ask() == "answer 42, newer 0, unknown 0\n");

	// Loading it again without unloading it, and the other one after it.
	reset();
	CHECK(manager.Load("offer"));
	game.Wait();
	CHECK(engine.Has("a-request: unload offer 0, kept 42") && engine.Has("a-request: load offer 1"));
	CHECK(manager.Load("a-request"));
	game.Wait();
	CHECK(ask() == "answer 42, newer 0, unknown 0\n");
	CHECK(engine.function.Call(5) == 111);

	// A script that fails when it's told about another plugin.
	game.Write("fail/main.lua", "bxt.on('plugin_unload', function() error('oops') end)");
	CHECK(manager.Load("fail"));
	reset();
	CHECK(manager.Unload("script"));
	CHECK(engine.Has("fail was turned off because of an error"));
	CHECK(manager.GetLoaded().size() == 2);
	CHECK(manager.Load("fail"));
	manager.Unload("all");
	CHECK(!manager.AnyLoaded());
	CHECK(engine.function.Call(5) == 10 && engine.hooks.empty());
}

static void TestNative()
{
	Game game;
	auto& engine = game.engine;
	#ifdef _WIN32
	const std::string name = "native-example/plugin.dll";
	#else
	const std::string name = "native-example/plugin.so";
	#endif
	fs::create_directories(game.folder / "native-example");
	fs::copy_file(NATIVE_LIBRARY, game.folder / name);
	game.Write("broken/" + name.substr(name.find('/') + 1), "not a library");

	TurnOnAll(*game.manager);
	CHECK(engine.Has("Loaded plugin native-example."));
	CHECK(engine.Has("Plugin broken was turned off because of an error"));

	engine.player.velocity = { 3, 4, 0 };
	game.Hud();
	CHECK(engine.Drew("Speed: 5.0") && engine.Drew("Best: 5.0"));
	engine.player.velocity = {};
	game.Hud();
	CHECK(engine.Drew("Speed: 0.0") && engine.Drew("Best: 5.0"));
	game.manager->OnCommand({ "bxt_native_example_reset" });
	CHECK(engine.Has("The best speed was reset."));
	game.Hud();
	CHECK(engine.Drew("Best: 0.0"));
	engine.cvars["bxt_native_example_enabled"] = "0";
	game.Hud();
	CHECK(engine.texts.empty());

	CHECK(game.manager->Unload("native-example"));
	CHECK(game.manager->Load("native-example"));
	CHECK(!game.manager->AnyLoaded());
	game.Wait();
	CHECK(game.manager->AnyLoaded());
	game.manager->OnEngineUnload();
	CHECK(!game.manager->AnyLoaded());
}

// Plugins saving their data in demos.
static void TestDemos()
{
	Game game;
	auto& engine = game.engine;
	auto& manager = *game.manager;
	const auto frame = [&] { manager.Dispatch(Event::FRAME); };
	const auto said = [&](const std::string& text) {
		const bool has = engine.console == text;
		if (!has)
			std::cout << "The console has: " << engine.console << "\n";
		engine.console.clear();
		return has;
	};
	FakeEngine::client_blocks.clear();
	engine.started = true;

	game.Write("test/main.lua", R"(
		for _, name in { "demo_record", "demo_play", "demo_stop" } do
			bxt.on(name, function() print(name, bxt.demo.recording(), bxt.demo.playing()) end)
		end
		bxt.on("demo_record", function() bxt.demo.write("start") end)
		bxt.on("demo_data", function(data)
			local text = buffer.tostring(data)
			print("data", if #text > 20 then #text else text, string.byte(text, #text))
		end)
		bxt.command("t_write", function(text) print(bxt.demo.write(text)) end)
		bxt.command("t_big", function(size) print(bxt.demo.write(buffer.create(tonumber(size)))) end)
		bxt.command("t_wrong", function() bxt.demo.write(nil) end)
	)");
	game.Write("other/main.lua", "bxt.on('demo_data', function() print('wrong plugin') end)");
	TurnOnAll(manager);
	engine.console.clear();
	frame();
	CHECK(said(""));
	manager.OnCommand({ "t_write", "x" });
	CHECK(said("false\n"));

	// Nothing goes into the demo before the plugin knows about it.
	engine.recording = true;
	manager.OnCommand({ "t_write", "x" });
	CHECK(said("false\n") && engine.demo.empty());
	frame();
	frame();
	CHECK(said("demo_record true false\n"));
	manager.OnCommand({ "t_write", "x" });
	manager.OnCommand({ "t_write", "" });
	CHECK(engine.demo.size() == 3);
	CHECK(engine.demo[1] == std::string("BXPD\1\3\4testx"));
	manager.OnCommand({ "t_big", "100000" });
	manager.OnCommand({ "t_big", "1048576" });
	CHECK(engine.demo.size() == 3 + 7 + 65);
	for (const auto& block : engine.demo)
		CHECK(block.size() <= 16 * 1024);
	CHECK(said("true\ntrue\ntrue\ntrue\n"));

	// The next level, or a new recording in the same frame.
	const auto first_demo = std::exchange(engine.demo, {});
	manager.OnDemoStart();
	manager.OnCommand({ "t_write", "x" });
	CHECK(engine.demo.empty());
	frame();
	CHECK(engine.demo.size() == 1);
	CHECK(said("false\ndemo_record true false\n"));
	engine.recording = false;
	frame();
	CHECK(said("demo_stop false false\n"));

	// The first data can come before the first frame.
	engine.playing = true;
	for (const auto& block : first_demo)
		engine.ReadBlock(block);
	CHECK(said("demo_play false true\ndata start 116\ndata x 120\ndata \ndata 100000 0\ndata 1048576 0\n"));
	CHECK(FakeEngine::client_blocks.empty());

	// The demo starts again in the middle of some data.
	engine.ReadBlock(first_demo[3]);
	manager.OnDemoStart();
	engine.ReadBlock(first_demo[4]);
	engine.ReadBlock(first_demo[9]);
	CHECK(said(""));
	engine.ReadBlock(first_demo[1]);
	frame();
	CHECK(said("demo_play false true\ndata x 120\n"));

	// What isn't from a plugin goes to the game, and the rest is ignored if nobody wants it.
	engine.ReadBlock(std::string("BXCS\1\3\4testx", 12));
	engine.ReadBlock("ab");
	CHECK(FakeEngine::client_blocks.size() == 2);
	engine.ReadBlock("BXPD\1\3\5abcdex");
	engine.ReadBlock("BXPD\2\3\4testx");
	engine.ReadBlock("BXPD\1\3\x7Ftest");
	engine.ReadBlock("BXPD\1\2\4testx");
	CHECK(FakeEngine::client_blocks.size() == 2);
	CHECK(said(""));

	// A plugin that is loaded in the middle of a demo.
	manager.Load("test");
	engine.console.clear();
	frame();
	CHECK(said("demo_play false true\n"));
	manager.OnClientInit();
	engine.read_buffer.code = reinterpret_cast<void*>(&FakeEngine::ClientReadBuffer);
	frame();
	engine.ReadBlock(first_demo[1]);
	CHECK(said("data x 120\n"));
	engine.playing = false;
	frame();
	CHECK(said("demo_stop false false\n"));

	engine.recording = true;
	frame();
	engine.console.clear();
	manager.OnCommand({ "t_big", "1048577" });
	CHECK(engine.Has("the data is too big"));
	manager.Load("test");
	manager.OnCommand({ "t_wrong" });
	CHECK(engine.Has("test was turned off because of an error"));
	manager.Unload("test");
	manager.SetEnabled(false);
	engine.recording = false;

	#ifdef _WIN32
	const std::string name = "native/plugin.dll";
	#else
	const std::string name = "native/plugin.so";
	#endif
	fs::create_directories(game.folder / "native");
	fs::copy_file(DEMO_LIBRARY, game.folder / name);
	manager.SetEnabled(true);
	manager.Load("native");
	engine.console.clear();
	engine.demo.clear();
	engine.recording = true;
	frame();
	CHECK(said("native: saved\n"));
	engine.recording = false;
	engine.playing = true;
	CHECK(engine.demo.size() == 1);
	engine.ReadBlock(engine.demo[0]);
	CHECK(said("native: same\n"));
	manager.OnEngineUnload();
	CHECK(engine.hooks.empty());

	// A game where the function can't be hooked says it once.
	Game old;
	old.engine.started = true;
	old.engine.can_hook = false;
	old.Write("a/main.lua", "");
	TurnOnAll(*old.manager);
	old.engine.console.clear();
	old.manager->Dispatch(Event::FRAME);
	CHECK(old.engine.Has("can't read their data from demos"));
	old.engine.console.clear();
	old.manager->Dispatch(Event::FRAME);
	CHECK(old.engine.console.empty());
}

// Unloading a plugin, replacing its files, and loading it again after the player's answer.
// A native plugin that measures the others, and finds out who prints.
static void TestWatching()
{
	Game game;
	auto& engine = game.engine;
	auto& manager = *game.manager;
	const auto library = fs::path(WATCH_LIBRARY);
	fs::create_directories(game.folder / "watch");
	fs::copy_file(library, game.folder / "watch" / ("plugin" + library.extension().string()));
	game.Write("slow/main.lua", R"(
		local function wait(ms)
			local start = bxt.clock()
			while bxt.clock() - start < ms / 1000 do end
		end
		bxt.on("hud", function() wait(20) end)
		bxt.on("frame", function() wait(10) end)
		bxt.on("map", function() wait(30) end)
		bxt.command("bxt_slow", function() wait(40) print("done") end)
	)");
	game.Write("still/main.lua", "bxt.on('hud', function() end)");
	TurnOnAll(manager);

	struct Milliseconds { int hud = -1, world = -1, frame = -1, other = -1, commands = -1; };
	const auto times = [&](const std::string& name) {
		engine.console.clear();
		manager.OnCommand({ "bxt_watch_times" });
		Milliseconds ms;
		const auto at = engine.console.find(name + ": ");
		if (at != std::string::npos)
			std::sscanf(engine.console.c_str() + at + name.size() + 2, "%d %d %d %d %d", &ms.hud, &ms.world, &ms.frame, &ms.other, &ms.commands);
		return ms;
	};
	const auto run = [&] {
		game.Hud();
		game.World();
		manager.Dispatch(Event::FRAME);
		manager.Dispatch(Event::MAP, "c1a0");
		manager.OnCommand({ "bxt_slow" });
	};

	run();
	auto slow = times("slow");
	CHECK(slow.hud == 0 && slow.world == 0 && slow.frame == 0 && slow.other == 0 && slow.commands == 0);
	CHECK(!engine.Has("wrong index"));

	manager.OnCommand({ "bxt_watch", "1" });
	run();
	slow = times("slow");
	// The computer can be busy with something else, so these have no exact upper limit.
	CHECK(slow.hud >= 20 && slow.hud < 200 && slow.world < 20 && slow.frame >= 10 && slow.frame < 200);
	CHECK(slow.other >= 30 && slow.other < 200 && slow.commands >= 40 && slow.commands < 200);
	const auto still = times("still");
	CHECK(still.hud >= 0 && still.hud < 20 && still.commands == 0);
	CHECK(times("nothing").hud == -1);

	manager.OnCommand({ "bxt_watch", "0" });
	const auto before = times("slow");
	run();
	CHECK(times("slow").hud == before.hud);
	manager.OnCommand({ "bxt_watch", "1" });
	CHECK(times("slow").hud == 0);

	// Whose text it is.
	std::vector<std::string> printed;
	engine.on_print = [&] { printed.push_back(manager.Printing() ? manager.Printing()->info.name : ""); };
	manager.OnCommand({ "bxt_slow" });
	manager.PrintList();
	CHECK(printed.size() >= 2 && printed[0] == "slow" && printed[1].empty());
	engine.on_print = nullptr;

	// Unloading the plugin that measures ends it.
	CHECK(manager.Unload("watch"));
	Manager::Times now, later;
	CHECK(manager.GetTimes(0, now));
	run();
	CHECK(manager.GetTimes(0, later) && later.hud == now.hud && later.commands == now.commands);
	CHECK(!manager.GetTimes(2, now));
}

// A plugin that makes another one run in the middle of its own event only gets its own time.
static void TestTimesInside()
{
	Game game;
	auto& manager = *game.manager;
	const std::string wait = "local start = bxt.clock() while bxt.clock() - start < 0.03 do end ";
	game.Write("inner/main.lua", "bxt.command('bxt_inner', function() " + wait + " end)");
	game.Write("outer/main.lua", "bxt.on('hud', function() print('now') " + wait + " end)");
	TurnOnAll(manager);
	Manager::Times inner, outer;
	const auto plugin = manager.GetTimes(0, inner);
	CHECK(plugin && plugin->info.name == "inner");
	manager.Measure(*plugin, true);
	game.engine.on_print = [&] { manager.OnCommand({ "bxt_inner" }); };
	game.Hud();
	game.engine.on_print = nullptr;
	CHECK(manager.GetTimes(0, inner) && manager.GetTimes(1, outer));
	CHECK(inner.commands >= 0.03 && inner.hud < 0.03);
	CHECK(outer.hud >= 0.03 && outer.hud < inner.commands + 0.02);
}

static void TestReload()
{
	Game game;
	auto& engine = game.engine;
	auto& manager = *game.manager;
	const auto file = "plugin" + fs::path(UNLOAD_LIBRARY).extension().string();
	fs::create_directories(game.folder / "dll");
	fs::copy_file(UNLOAD_LIBRARY, game.folder / "dll" / file);
	game.Write("a/main.lua", "print('version 1')");
	game.Write("b/main.lua", "");
	const auto loaded = [&] {
		std::string names;
		for (const auto& plugin : game.manager->GetLoaded())
			names += plugin.name + " ";
		return names;
	};
	const auto say = [&](const char* command) {
		engine.console.clear();
		game.manager->OnCommand({ command });
	};

	manager.Reload("a");
	CHECK(engine.Has("Plugins are off.") && !engine.commands.count("y"));
	TurnOnAll(manager);
	game.Wait();
	CHECK(loaded() == "a b dll ");
	manager.Unload("b");

	engine.console.clear();
	manager.Reload("A");
	CHECK(engine.console == "Unloaded plugin a.\nLoad a again? Y/N\n" && loaded() == "dll ");
	CHECK(engine.commands.count("y") && engine.commands.count("n") && engine.commands.count("yes") && engine.commands.count("no"));
	game.Write("a/main.lua", "print('version 2')");
	game.Wait();
	CHECK(loaded() == "dll ");
	say("y");
	CHECK(engine.Has("version 2") && loaded() == "dll a ");

	// The answers do nothing after that.
	say("y");
	CHECK(engine.console == "Unknown command: y\n" && loaded() == "dll a ");
	say("NO");
	CHECK(engine.console == "Unknown command: NO\n" && loaded() == "dll a ");

	// The file of a library is free once the game has left it.
	manager.Reload("dll");
	game.Wait();
	std::error_code ec;
	fs::copy_file(UNLOAD_LIBRARY, game.folder / "dll" / file, fs::copy_options::overwrite_existing, ec);
	CHECK(!ec);
	say("YES");
	CHECK(engine.Has("unload-test: main 1") && loaded() == "a dll ");
	// Without waiting.
	manager.Reload("dll");
	say("yes");
	CHECK(loaded() == "a ");
	game.Wait();
	CHECK(loaded() == "a dll ");

	// The question is repeated in the list and when a map loads.
	manager.Reload("a");
	engine.console.clear();
	manager.PrintList();
	CHECK(engine.Has("Load a again? Y/N"));
	engine.console.clear();
	manager.Dispatch(Event::MAP, "c1a0");
	CHECK(engine.Has("Load a again? Y/N"));
	say("n");
	CHECK(engine.console == "Plugin a stays unloaded. Load it with bxt_plugins_load a.\n" && loaded() == "dll ");
	manager.SetEnabled(false);
	manager.SetEnabled(true);
	game.Wait();
	CHECK(loaded() == "dll ");

	// Loading or unloading it in another way closes the question.
	manager.Load("a");
	manager.Reload("a");
	manager.Load("a");
	say("n");
	CHECK(engine.Has("Unknown command") && loaded() == "dll a ");
	manager.Reload("a");
	manager.Unload("A");
	say("y");
	CHECK(engine.Has("Unknown command") && loaded() == "dll ");
	manager.Reload("nope");
	CHECK(engine.Has("There's no plugin nope"));

	// Several of them.
	manager.Load("a");
	engine.console.clear();
	manager.Reload("all");
	CHECK(engine.Has("Load a and dll again? Y/N") && loaded().empty());
	say("y");
	game.Wait();
	CHECK(loaded() == "a dll ");

	// All of them are waiting to be loaded, except for the one with the question.
	manager.Load("all");
	manager.Reload("a");
	game.Wait();
	CHECK(loaded() == "b dll ");
	say("y");
	CHECK(loaded() == "b dll a ");

	// The game is closed before the answer.
	manager.Reload("a");
	manager.OnEngineUnload();
	game.manager = std::make_unique<Manager>(engine, game.folder);
	game.manager->Restore();
	CHECK(loaded() == "a b dll ");
}

static cmd_function_t* all_commands;
static cvar_t* all_variables;

// Hiding commands and variables from the suggestions of the console.
static void TestHiding()
{
	CHECK(HiddenCommands::Matches("bxt_hud", "BXT_hud") && !HiddenCommands::Matches("bxt_hud", "bxt_hud_x"));
	CHECK(!HiddenCommands::Matches("bxt_hud_x", "bxt_hud") && !HiddenCommands::Matches("", "a") && HiddenCommands::Matches("*", "a"));
	CHECK(HiddenCommands::Matches("bxt_*", "bxt_") && HiddenCommands::Matches("*_x", "a_x_x") && !HiddenCommands::Matches("*_x", "a_xy"));
	CHECK(HiddenCommands::Matches("a*b*c", "aXbXbc") && !HiddenCommands::Matches("a*b*c", "aXcXb"));

	Game game;
	auto& engine = game.engine;
	std::deque<std::string> texts;
	std::deque<cmd_function_t> commands;
	std::deque<cvar_t> variables;
	const auto text = [&](const char* value) { return &texts.emplace_back(value)[0]; };
	const auto add_command = [&](const char* name) {
		commands.push_back({ all_commands, text(name), [] {}, 0 });
		all_commands = &commands.back();
	};
	const auto add_variable = [&](const char* name, const char* value) {
		variables.push_back({ text(name), text(value), 0, 0, all_variables });
		all_variables = &variables.back();
	};
	all_commands = nullptr;
	all_variables = nullptr;
	for (const auto name : { "bxt_plugin_go", "quit", "+bxt_jump", "map", "bxt_run" })
		add_command(name);
	add_variable("fps_max", "72");
	add_variable("bxt_hud_x", "1");
	add_variable("bxt_hud_y", "2");
	add_variable("hud_z", "3");
	void* (*const first_command)() = [] { return static_cast<void*>(all_commands); };
	cvar_t* (*const first_variable)() = [] { return all_variables; };
	engine.first_command.code = reinterpret_cast<void*>(first_command);
	engine.first_variable.code = reinterpret_cast<void*>(first_variable);
	engine.functions.pfnGetFirstCmdFunctionHandle = reinterpret_cast<void* (*)()>(&engine.first_command);
	engine.functions.pfnGetFirstCvarPtr = reinterpret_cast<cvar_t* (*)()>(&engine.first_variable);

	// What the console finds.
	const auto shown = [&] {
		std::string names;
		for (auto command = static_cast<cmd_function_t*>(engine.functions.pfnGetFirstCmdFunctionHandle()); command; command = command->next)
			names += std::string(command->name) + " ";
		for (auto variable = engine.functions.pfnGetFirstCvarPtr(); variable; variable = variable->next)
			names += std::string(variable->name) + "=" + variable->string + " ";
		return names;
	};
	const std::string everything = "bxt_run map +bxt_jump quit bxt_plugin_go hud_z=3 bxt_hud_y=2 bxt_hud_x=1 fps_max=72 ";
	const auto settings = [&] {
		std::ifstream file(game.folder / "settings.json", std::ios::binary);
		std::string json(std::istreambuf_iterator<char>(file), {});
		json.erase(std::remove_if(json.begin(), json.end(), [](char c) { return std::isspace(static_cast<unsigned char>(c)); }), json.end());
		return json;
	};
	const auto restart = [&] {
		game.manager->OnEngineUnload();
		CHECK(engine.hooks.empty() && shown() == everything);
		game.manager = std::make_unique<Manager>(engine, game.folder);
		engine.console.clear();
		game.manager->Restore();
		game.manager->Dispatch(Event::FRAME);
	};

	// Before the game has started, and with the plugins off.
	game.Write("a/main.lua", "bxt.command('bxt_plugin_go', function() end)");
	game.manager->Hide("Quit");
	CHECK(engine.Has("Nothing is called Quit now"));
	engine.started = true;
	CHECK(shown() == everything && engine.hooks.empty());
	game.manager->Dispatch(Event::FRAME);
	CHECK(engine.hooks.size() == 2);
	CHECK(shown() == "bxt_run map +bxt_jump bxt_plugin_go hud_z=3 bxt_hud_y=2 bxt_hud_x=1 fps_max=72 ");
	CHECK(all_commands == &commands.back() && all_commands->next->next->next == &commands[1]);

	TurnOnAll(*game.manager);
	engine.console.clear();
	game.manager->Hide("bxt_hud_*");
	CHECK(engine.Has("Hid 2 names that match bxt_hud_*."));
	game.manager->Hide("fps_max");
	game.manager->Hide("bxt_plugin_go");
	game.manager->Hide("+bxt_jump");
	CHECK(engine.Has("Hid fps_max. It still works."));
	CHECK(shown() == "bxt_run map hud_z=3 ");
	game.manager->Hide("BXT_HUD_X");
	CHECK(engine.Has("BXT_HUD_X is already hidden by bxt_hud_*."));
	game.manager->Hide("two words");
	CHECK(engine.Has("can't have spaces"));
	engine.console.clear();
	game.manager->PrintHidden();
	CHECK(engine.Has("Hidden from plugins:\n - bxt_plugin_go\nHidden from Bunnymod XT:\n - +bxt_jump\n - bxt_hud_*\n"
		"Hidden from the game:\n - fps_max\n - quit\n"));
	const std::string saved = "\"hidden\":{\"plugins\":[\"bxt_plugin_go\"],\"bxt\":[\"+bxt_jump\",\"bxt_hud_*\"],\"game\":[\"fps_max\",\"quit\"]},\"hidden_huds\":[],\"keys_off\":false}";
	CHECK(settings().find("\"loaded\":[\"a\"]," + saved) != std::string::npos);

	// The game frees the old text when a variable changes, and the console can still have the copy.
	game.manager->Unhide("bxt_hud_*");
	auto variable = engine.functions.pfnGetFirstCvarPtr()->next;
	const auto old = variables[2].string;
	std::string changed = "5";
	variables[2].string = &changed[0];
	old[0] = '?';
	CHECK(variable->string == std::string("2"));
	CHECK(shown() == "bxt_run map hud_z=3 bxt_hud_y=5 bxt_hud_x=1 ");
	old[0] = '2';
	variables[2].string = old;
	game.manager->Hide("bxt_hud_*");

	// A plugin that isn't loaded keeps its group.
	game.manager->SetEnabled(false);
	restart();
	CHECK(shown() == "bxt_run map hud_z=3 ");
	const auto plugin_command = all_commands->next->next->next->next;
	all_commands->next->next->next->next = nullptr;
	game.manager->PrintHidden();
	CHECK(engine.Has("Hidden from plugins:\n - bxt_plugin_go\n"));
	all_commands->next->next->next->next = plugin_command;

	engine.console.clear();
	game.manager->Unhide("bxt_hud_x");
	CHECK(engine.Has("bxt_hud_x is hidden by bxt_hud_*."));
	game.manager->Unhide("map");
	CHECK(engine.Has("map isn't hidden."));
	game.manager->Unhide("QUIT");
	CHECK(engine.Has("QUIT is shown again."));
	CHECK(shown() == "bxt_run map quit hud_z=3 ");
	game.manager->Hide("*");
	CHECK(shown().empty());
	game.manager->Unhide("all");
	CHECK(shown() == everything);
	restart();
	CHECK(shown() == everything && engine.hooks.empty());

	// The game's functions can't be hooked. Then nothing is said to be hidden.
	game.manager->Hide("map");
	engine.can_hook = false;
	restart();
	CHECK(engine.Has("Commands can't be hidden in this version"));
	engine.console.clear();
	game.manager->Hide("quit");
	CHECK(engine.console == "Couldn't hide quit, because commands can't be hidden in this version of the game.\n");
	CHECK(settings().find("quit") == std::string::npos && shown() == everything);
	engine.console.clear();
	game.manager->Dispatch(Event::FRAME);
	CHECK(engine.console.empty() && shown() == everything);
}

// The game's function that runs the console commands.
class HwDLL
{
	HOOK_DECL(void, __cdecl, Cbuf_Execute)
	HOOK_DECL(void, __cdecl, Key_Event, int key, int down)
	HOOK_DECL(void, __cdecl, Cbuf_AddText, const char* text)

public:
	static HwDLL& GetInstance()
	{
		static HwDLL instance;
		return instance;
	}
	std::function<void()> commands;
	std::map<int, std::string> bound;
	std::string queue;
};
HOOK_DEF_0(HwDLL, void, __cdecl, Cbuf_Execute)
{
	commands();
}
// In the same way as the engine does it.
HOOK_DEF_2(HwDLL, void, __cdecl, Key_Event, int, key, int, down)
{
	const auto binding = bound[key];
	if (!ClientDLL::HOOKED_HUD_Key_Event(down, key, binding.c_str()))
		return;
	if (!binding.empty() && binding[0] == '+')
		HOOKED_Cbuf_AddText(((down ? binding : "-" + binding.substr(1)) + " " + std::to_string(key) + "\n").c_str());
	else if (down && !binding.empty()) {
		HOOKED_Cbuf_AddText(binding.c_str());
		HOOKED_Cbuf_AddText("\n");
	}
}
HOOK_DEF_1(HwDLL, void, __cdecl, Cbuf_AddText, const char*, text)
{
	queue += text;
}

// Hiding what the plugins draw, and turning their keybinds off.
static void TestToggles()
{
	Game game;
	auto& engine = game.engine;
	auto& manager = *game.manager;
	auto& hw = HwDLL::GetInstance();
	const auto said = [&](const std::string& text) {
		const bool result = engine.console == text;
		if (!result)
			std::cout << "Printed: " << engine.console;
		engine.console.clear();
		return result;
	};
	const auto drawn = [&] {
		game.Hud();
		manager.DrawLabels();
		game.World();
		std::string names;
		for (const auto& text : engine.texts)
			names += text.text + " ";
		return names + std::to_string(engine.drawn.size());
	};
	const auto settings = [&] {
		std::string json;
		ReadFile(game.folder / "settings.json", json);
		return json;
	};

	const auto file = "plugin" + fs::path(TOGGLES_LIBRARY).extension().string();
	fs::create_directories(game.folder / "Native");
	fs::copy_file(TOGGLES_LIBRARY, game.folder / "Native" / file);
	game.Write("script/main.lua", R"(
		events = 0
		bxt.on('hud', function(hud)
			events += 1
			assert(hud:text(10, 0, 'text') == 30)
			hud:list(0, 0, { 'list' })
		end)
		bxt.on('world', function(world)
			world:line(vector.create(0, 0, 0), vector.create(1, 1, 1))
			world:box(vector.create(0, 0, 0), vector.create(1, 1, 1))
			world:pyramid(vector.create(0, 0, 0), 1, 1)
			world:lines({ vector.create(0, 0, 0), vector.create(1, 1, 1) })
		end)
		bxt.command('bxt_script_events', function() print(events) end)
	)");
	TurnOnAll(manager);
	const std::string all = "hud text list labels world 5";
	CHECK(drawn() == all);
	engine.console.clear();

	manager.SetHud("native", {});
	CHECK(said("The HUD of Native is hidden.\n"));
	CHECK(drawn() == "text list 5");
	engine.texts.clear();
	engine.drawn.clear();
	manager.Dispatch(Event::FRAME);
	CHECK(said("right 35, hidden 1\n") && engine.texts.empty() && engine.drawn.empty());
	manager.PrintList();
	CHECK(engine.Has(" - Native (HUD hidden)\n - script"));
	manager.PrintInfo("native");
	CHECK(engine.Has("  HUD: hidden\n"));

	// The script still gets its events.
	manager.SetHud("ALL", false);
	engine.console.clear();
	CHECK(drawn() == "0");
	manager.OnCommand({ "bxt_script_events" });
	CHECK(said("3\n"));
	CHECK(manager.AnyLoaded() && manager.GetLoaded().size() == 2);
	manager.PrintHiddenHuds();
	CHECK(said("The HUDs of all plugins are hidden. Show them with bxt_plugins_hud all 1.\nHidden HUDs:\n - native\n"));
	manager.SetHud("script", true);
	CHECK(said("The HUD of script is shown again after bxt_plugins_hud all 1, which shows the HUDs of all plugins.\n"));

	// Also after loading them again.
	manager.Load("script");
	CHECK(drawn() == "0");
	engine.console.clear();
	manager.SetHud("0", {});
	manager.SetHud("all", {});
	CHECK(engine.Has("The HUDs of all plugins are shown, except for the ones that you have hidden by name: native.\n"));
	CHECK(drawn() == "text list 5");
	CHECK(settings().find("\"hidden_huds\": [\n        \"native\"\n    ]") != std::string::npos);

	engine.console.clear();
	manager.SetHud("nope", {});
	CHECK(engine.Has("There's no plugin nope"));
	engine.console.clear();
	manager.SetHud("Native", true);
	CHECK(said("The HUD of Native is shown.\n"));
	manager.PrintHiddenHuds();
	CHECK(said("No HUDs are hidden.\n"));
	const auto after = drawn();
	CHECK(after == all || after == "text list hud labels world 5");

	// Keybinds.
	HookKeys(manager, engine);
	hw.bound = { { 'a', "bxt_script_events" }, { 'b', "say \"a;bxt_script_events\"; bxt_toggles_x 1;echo b" }, { 'c', "+bxt_toggles" },
		{ 'd', "+attack" }, { 'e', "\"BXT_script_events\" 1" }, { 'f', "both" }, { 'g', "loop" }, { 'h', "same" }, { 13, "bxt_script_events" } };
	engine.aliases = { { "both", "echo 1; inner; echo 2\n" }, { "inner", "bxt_script_events\n" }, { "loop", "loop; echo\n" }, { "same", "echo;\n" } };
	const auto press = [&](int key) {
		hw.queue.clear();
		HwDLL::HOOKED_Key_Event(key, 1);
		HwDLL::HOOKED_Key_Event(key, 0);
		return hw.queue;
	};
	engine.console.clear();
	CHECK(press('a') == "bxt_script_events\n");
	CHECK(said("key 97 1 0\ngame key 97 1\nkey 97 0 0\ngame key 97 0\n"));
	CHECK(press('c') == "+bxt_toggles 99\n-bxt_toggles 99\n" && press('f') == "both\n");

	engine.console.clear();
	manager.SetKeys({});
	CHECK(said("The keybinds of all plugins are off. Turn them on with bxt_plugins_keys 1.\n") && manager.KeysOff());
	CHECK(press('a') == "\n");
	CHECK(said("key 97 0 1\ngame key 97 0\n"));
	CHECK(press('b') == "say \"a;bxt_script_events\";echo b\n");
	CHECK(press('c') == "-bxt_toggles 99\n");
	CHECK(press('d') == "+attack 100\n-attack 100\n");
	CHECK(press('e') == "\n");
	CHECK(press('f') == "echo 1; echo 2\n");
	CHECK(press('g') == "loop\n" && press('h') == "same\n");

	// The Enter key can run what was typed in the console, if the console is open.
	static int console_open;
	engine.functions.Con_IsVisible = [] { return console_open; };
	engine.started = true;
	console_open = 1;
	CHECK(press(13) == "bxt_script_events\n" && press('a') == "\n");
	console_open = 0;
	CHECK(press(13) == "\n");
	engine.started = false;
	CHECK(press(13) == "bxt_script_events\n");

	// Commands that don't come from a key.
	hw.queue.clear();
	HwDLL::HOOKED_Cbuf_AddText("bxt_script_events\n");
	CHECK(hw.queue == "bxt_script_events\n");

	// If the engine's function wasn't found, only the client library hears about the keys.
	engine.commands_run.clear();
	CHECK(ClientDLL::HOOKED_HUD_Key_Event(1, 'a', "bxt_script_events") == 0 && engine.commands_run.empty());
	CHECK(ClientDLL::HOOKED_HUD_Key_Event(1, 'b', "bxt_script_events;echo") == 0 && engine.commands_run == std::vector<std::string>{ "echo" });
	CHECK(ClientDLL::HOOKED_HUD_Key_Event(1, 'd', "+attack") == 1 && ClientDLL::HOOKED_HUD_Key_Event(1, 'x', nullptr) == 1);

	// A plugin that takes care of it by itself.
	manager.OnCommand({ "bxt_toggles_always" });
	engine.console.clear();
	CHECK(press('a') == "\n");
	CHECK(said("key 97 1 1\ngame key 97 1\nkey 97 0 1\ngame key 97 0\n"));

	// After restarting the game.
	manager.SetHud("script", false);
	manager.OnEngineUnload();
	game.manager.reset();
	engine.commands.clear();
	game.manager = std::make_unique<Manager>(engine, game.folder);
	HookKeys(*game.manager, engine);
	engine.console.clear();
	game.manager->Restore();
	CHECK(engine.Has("The keybinds of all plugins are off.") && game.manager->KeysOff());
	engine.texts.clear();
	game.manager->Dispatch(Event::HUD);
	CHECK(engine.texts.size() == 1);
	engine.console.clear();
	game.manager->SetKeys(true);
	CHECK(said("The keybinds of all plugins are on.\n"));
	CHECK(press('a') == "bxt_script_events\n");
	CHECK(said("key 97 1 0\ngame key 97 1\nkey 97 0 0\ngame key 97 0\n"));
	// A plugin that is unloaded doesn't own the command anymore, and the game says so.
	game.manager->SetKeys(false);
	game.manager->Unload("script");
	CHECK(press('a') == "bxt_script_events\n");
	HookPoints::SetFilter("engine:Key_Event", nullptr);
	HookPoints::SetFilter("client:HUD_Key_Event", nullptr);
}

// The game's code for the mouse, which turns the player or walks with +strafe.
struct FakeMouse
{
	static inline FakeEngine* engine;
	static inline float angles[3];
	static inline int right, down; // How far the mouse went since the game has read it.
	static inline bool walks;
	static inline int console_open;
	static inline int moves;

	static void __cdecl CreateMove(float, usercmd_s* cmd, int active)
	{
		++moves;
		*cmd = {};
		if (!active)
			return;
		cmd->forwardmove = 400; // The player also holds a key.
		cmd->buttons = 8;
		const float x = std::exchange(right, 0) * engine->numbers["sensitivity"], y = std::exchange(down, 0) * engine->numbers["sensitivity"];
		if (walks) {
			cmd->sidemove += engine->numbers["m_side"] * x;
			cmd->forwardmove -= engine->numbers["m_forward"] * y;
		} else {
			angles[1] -= engine->numbers["m_yaw"] * x;
			angles[0] = std::max(std::min(angles[0] + engine->numbers["m_pitch"] * y, 89.0f), -89.0f);
		}
		std::copy(angles, angles + 3, &cmd->viewangles[0]);
	}

	static usercmd_t Move()
	{
		usercmd_t cmd = {};
		reinterpret_cast<void (__cdecl*)(float, usercmd_s*, int)>(engine->create_move.code)(0.01f, &cmd, 1);
		return cmd;
	}

	static void Start(FakeEngine& used)
	{
		engine = &used;
		engine->create_move.code = reinterpret_cast<void*>(&CreateMove);
		engine->numbers = { { "sensitivity", 2.0f }, { "m_yaw", 0.022f }, { "m_pitch", -0.022f }, { "m_side", 0.8f }, { "m_forward", 1.0f },
			{ "lookstrafe", 0.0f } };
		engine->functions.GetViewAngles = [](float* out) { std::copy(angles, angles + 3, out); };
		engine->functions.SetViewAngles = [](float* in) { std::copy(in, in + 3, angles); };
		engine->functions.Con_IsVisible = [] { return console_open; };
		engine->functions.GetWindowCenterX = engine->functions.GetWindowCenterY = [] { return 0; };
		engine->started = true;
		angles[0] = 10;
		angles[1] = 20;
		right = down = console_open = moves = 0;
		walks = false;
	}
};

static void TestMouse()
{
	Game game;
	auto& engine = game.engine;
	auto& manager = *game.manager;
	auto& hw = HwDLL::GetInstance();
	FakeMouse::Start(engine);
	HookKeys(manager, engine);
	const auto said = [&](const std::string& text) {
		const bool result = engine.console == text;
		if (!result)
			std::cout << "Printed: " << engine.console;
		engine.console.clear();
		return result;
	};
	const auto run = [&](const std::string& code) {
		manager.OnCommand({ "bxt_menu", code });
	};
	const auto key = [&](int code, int down) {
		hw.queue.clear();
		HwDLL::HOOKED_Key_Event(code, down);
		return hw.queue;
	};
	const std::string menu = R"(
		local name = bxt.plugin
		bxt.command(name == 'menu' and 'bxt_menu' or 'bxt_other', function(what)
			if what == 'show' then print(bxt.mouse.show())
			elseif what == 'fast' then print(bxt.mouse.show(4))
			elseif what == 'wrong' then print(pcall(bxt.mouse.show, 0))
			elseif what == 'hide' then bxt.mouse.hide()
			else print(bxt.mouse.position()) end
		end)
		bxt.on('key', function(key, down)
			print(name, key, down)
			if key == 'x' and down then bxt.mouse.hide() end
			if key == 'e' then error('oops') end
			return key == 'k' or key == 'x'
		end)
		bxt.on('mouse_lost', function() print(name, 'lost', bxt.mouse.position()) end)
		bxt.on('hud', function(hud)
			hud:fill(1.5, 2, 30, 40, 255, 0, 51, 102)
			hud:fill(1, 2, 0, 40, 255, 0, 0)
			hud:fill(0/0, 2, 1/0, 40, 255, 0, 0)
		end)
	)";
	game.Write("menu/main.lua", menu);
	game.Write("other/main.lua", menu);
	TurnOnAll(manager);
	hw.bound = { { 'k', "kill" }, { 'w', "+forward" }, { 'm', "bxt_menu show" }, { 'x', "bxt_menu show" }, { K_MOUSE1, "+attack" }, { K_ESCAPE, "escape" } };
	engine.console.clear();

	// Filled boxes.
	game.Hud();
	CHECK(engine.boxes.size() == 4 && engine.boxes[0].x == 1 && engine.boxes[0].y == 2 && engine.boxes[0].width == 30 && engine.boxes[0].height == 40);
	CHECK(engine.boxes[0].color.r == 1 && engine.boxes[0].color.g == 0 && Near(engine.boxes[0].color.b, 0.2) && Near(engine.boxes[0].color.a, 0.4));
	manager.SetHud("menu", false);
	engine.boxes.clear();
	game.Hud();
	CHECK(engine.boxes.size() == 2);
	manager.SetHud("menu", true);
	engine.console.clear();

	// Without the pointer, the game has everything.
	CHECK(key('k', 1) == "kill\n");
	key('k', 0);
	run("position");
	CHECK(said("\n"));
	FakeMouse::right = 100;
	FakeMouse::Move();
	CHECK(Near(FakeMouse::angles[1], 20 - 4.4) && FakeMouse::moves == 1);
	FakeMouse::angles[1] = 20;

	// The key that opens the menu is still down, and the system repeats it.
	CHECK(key('m', 1) == "bxt_menu show\n");
	run("show");
	CHECK(said("true\n"));
	key('m', 1);
	key('m', 0);
	CHECK(said(""));
	run("position");
	CHECK(said("320 240\n"));

	// The mouse moves the pointer, and the player stays the same.
	const auto still = [&](const usercmd_t& cmd) {
		return FakeMouse::angles[0] == 10 && FakeMouse::angles[1] == 20 && cmd.viewangles[0] == 10 && cmd.viewangles[1] == 20
			&& cmd.forwardmove == 400 && cmd.sidemove == 0 && cmd.buttons == 8
			&& engine.numbers["m_yaw"] == 0.022f && engine.numbers["m_pitch"] == -0.022f && engine.numbers["m_side"] == 0.8f && engine.numbers["m_forward"] == 1;
	};
	const auto at = [&](int x, int y) {
		run("position");
		int now_x = -1, now_y = -1;
		std::sscanf(engine.console.c_str(), "%d %d", &now_x, &now_y);
		const bool result = std::abs(now_x - x) <= 1 && std::abs(now_y - y) <= 1;
		if (!result)
			std::cout << "The pointer is at " << engine.console;
		engine.console.clear();
		return result;
	};
	FakeMouse::right = 100;
	FakeMouse::down = -50;
	CHECK(still(FakeMouse::Move()) && at(420, 190));
	FakeMouse::walks = true;
	FakeMouse::right = -20;
	FakeMouse::down = 10;
	CHECK(still(FakeMouse::Move()) && at(400, 200));
	CHECK(still(FakeMouse::Move()) && at(400, 200));
	FakeMouse::walks = false;
	FakeMouse::right = 5000;
	CHECK(still(FakeMouse::Move()) && at(639, 200));
	FakeMouse::right = -5000;
	CHECK(still(FakeMouse::Move()) && at(0, 200));
	run("fast");
	FakeMouse::right = 10;
	CHECK(said("true\n") && still(FakeMouse::Move()) && at(40, 200));
	run("wrong");
	CHECK(engine.Has("the speed must be from 0.05 to 20"));
	engine.boxes.clear();
	manager.GetMouse().Draw(100);
	CHECK(engine.boxes.size() > 16 && std::abs(engine.boxes[0].x - 40) <= 1);
	const auto height = [&] {
		int bottom = 0;
		for (const auto& box : engine.boxes)
			bottom = std::max(bottom, box.y + box.height);
		return bottom - engine.boxes[0].y;
	};
	const int normal = height();
	engine.boxes.clear();
	manager.GetMouse().Draw(200);
	CHECK(height() == 2 * normal);
	engine.console.clear();

	// Keys that the plugin wants, and others.
	CHECK(key('k', 1).empty() && key('k', 0).empty());
	CHECK(said("menu k true\nmenu k false\n"));
	CHECK(key('w', 1) == "+forward 119\n" && key('w', 0) == "-forward 119\n");
	CHECK(said("menu w true\nmenu w false\n"));
	CHECK(key(K_MOUSE1, 1).empty() && key(K_MOUSE1, 0).empty() && key(K_MWHEELUP, 1).empty() && key(K_MWHEELUP, 0).empty());
	CHECK(said("menu mouse1 true\nmenu mouse1 false\nmenu mwheelup true\nmenu mwheelup false\n"));

	// The console has everything while it's open, but a button that was held is still told to the plugin.
	key(K_MOUSE1, 1);
	engine.console.clear();
	FakeMouse::console_open = 1;
	key(K_MOUSE1, 0);
	CHECK(said("menu mouse1 false\n"));
	CHECK(key('k', 1) == "kill\n" && key('k', 0) != "x" && said(""));
	FakeMouse::right = 100;
	FakeMouse::Move();
	CHECK(FakeMouse::angles[1] != 20 && at(40, 200));
	FakeMouse::angles[1] = 20;
	FakeMouse::console_open = 0;
	CHECK(!key('`', 1).empty() || said(""));
	key('`', 0);
	engine.console.clear();

	// A plugin that closes the menu with a key, which is held down for a while.
	key('x', 1);
	CHECK(said("menu x true\n"));
	CHECK(key('x', 1).empty() && key('x', 0).empty() && said("menu x false\n"));
	CHECK(key('x', 1) == "bxt_menu show\n");
	key('x', 0);

	// Esc always gives everything back, and doesn't open the game's menu.
	run("show");
	engine.console.clear();
	CHECK(key(K_ESCAPE, 1).empty() && said("menu escape true\n"));
	run("position");
	CHECK(said("\n"));
	CHECK(key(K_ESCAPE, 1).empty() && key(K_ESCAPE, 0).empty() && said("menu escape false\n"));
	manager.Dispatch(Event::FRAME);
	CHECK(said("menu lost\n"));
	CHECK(key(K_ESCAPE, 1) == "escape\n");
	key(K_ESCAPE, 0);

	// A button that the game had before the menu.
	CHECK(key(K_MOUSE1, 1) == "+attack 241\n");
	run("show");
	CHECK(key(K_MOUSE1, 0) == "-attack 241\n");
	engine.console.clear();

	// Another plugin takes it.
	manager.OnCommand({ "bxt_other", "show" });
	manager.Dispatch(Event::FRAME);
	CHECK(said("true\nmenu lost\n"));
	key('k', 1);
	key('k', 0);
	CHECK(said("other k true\nother k false\n"));
	run("hide");
	manager.OnCommand({ "bxt_other", "position" });
	CHECK(said("320 240\n"));
	manager.OnCommand({ "bxt_other", "hide" });
	manager.Dispatch(Event::FRAME);
	CHECK(said(""));

	// The things that take the pointer away, and don't let it come back.
	const auto loses = [&](const std::function<void()>& change, const std::string& reason, const std::function<void()>& undo) {
		run("show");
		change();
		engine.console.clear();
		CHECK(key('k', 1) != "x" && said(""));
		key('k', 0);
		manager.Dispatch(Event::FRAME);
		CHECK(said("menu lost\n"));
		run("show");
		CHECK(said("false " + reason + "\n"));
		undo();
		engine.console.clear();
	};
	loses([&] { manager.SetKeys(false); }, "the keybinds of all plugins are off, turn them on with bxt_plugins_keys 1", [&] { manager.SetKeys(true); });
	loses([&] { manager.SetHud("menu", false); }, "the plugin is hidden, show it with bxt_plugins_hud menu 1 or bxt_plugins_hud all 1",
		[&] { manager.SetHud("menu", true); });
	loses([&] { engine.map = ""; }, "no level is loaded", [&] { engine.map = "c1a0"; });

	// In demos the game may not ask for the movement.
	run("show");
	engine.console.clear();
	engine.playing = true;
	FakeMouse::right = 50;
	manager.Dispatch(Event::FRAME);
	CHECK(at(370, 240) && FakeMouse::angles[1] == 20);
	FakeMouse::right = 50;
	FakeMouse::Move();
	manager.Dispatch(Event::FRAME);
	CHECK(at(420, 240));
	// Or not even read the mouse.
	run("hide");
	run("show");
	engine.has_window = true;
	engine.system_x = 1000;
	manager.Dispatch(Event::FRAME);
	engine.system_x = 30;
	manager.Dispatch(Event::FRAME);
	CHECK((engine.console.clear(), at(350, 240)));
	engine.playing = engine.has_window = false;

	// After the client library was loaded again.
	manager.OnClientInit();
	FakeMouse::Start(engine);
	manager.Dispatch(Event::FRAME);
	FakeMouse::right = 10;
	FakeMouse::Move();
	CHECK(at(360, 240) && FakeMouse::angles[1] == 20);

	// Without Key_Event(), the client library hears about the keys.
	CHECK(ClientDLL::HOOKED_HUD_Key_Event(1, 'k', "kill") == 0 && ClientDLL::HOOKED_HUD_Key_Event(0, 'k', "kill") == 0);
	CHECK(ClientDLL::HOOKED_HUD_Key_Event(1, 'w', "+forward") == 1 && ClientDLL::HOOKED_HUD_Key_Event(0, 'w', "+forward") == 1);

	// An error, and unloading.
	key('e', 1);
	key('e', 0);
	CHECK(engine.Has("oops") && manager.GetLoaded().size() == 1);
	CHECK(key('k', 1) == "kill\n");
	key('k', 0);
	manager.Load("menu");
	run("show");
	manager.Unload("menu");
	FakeMouse::right = 100;
	FakeMouse::Move();
	CHECK(FakeMouse::angles[1] != 20 && key('k', 1) == "kill\n");
	key('k', 0);

	// A native plugin.
	const auto file = "plugin" + fs::path(MOUSE_LIBRARY).extension().string();
	fs::create_directories(game.folder / "native");
	fs::copy_file(MOUSE_LIBRARY, game.folder / "native" / file);
	manager.Load("native");
	engine.boxes.clear();
	game.Hud();
	CHECK(std::any_of(engine.boxes.begin(), engine.boxes.end(), [](const auto& box) { return box.width == 3 && box.color.a == 0.5f; }));
	engine.console.clear();
	manager.OnCommand({ "bxt_native_menu" });
	CHECK(key('k', 1).empty() && key('k', 0).empty() && key('w', 1) == "+forward 119\n");
	key('w', 0);
	CHECK(said("shown\nk 1 1 320 240\nk 0 1 320 240\nw 1 1 320 240\nw 0 1 320 240\n"));
	key(K_ESCAPE, 1);
	key(K_ESCAPE, 0);
	manager.Dispatch(Event::FRAME);
	CHECK(said("escape 1 1 320 240\nescape 0 0 0 0\nlost\n"));
	manager.OnCommand({ "bxt_native_menu" });
	manager.OnCommand({ "bxt_native_menu", "hide" });
	CHECK(key('k', 1) == "kill\n");
	key('k', 0);

	// Drawing a menu, in the order that the plugin asks for.
	manager.Unload("other");
	const auto order = [&] {
		engine.hud_order.clear();
		engine.picture_vertices.clear();
		game.Hud();
		std::string text;
		for (const auto& item : engine.hud_order)
			text += item[0];
		return text;
	};
	engine.console.clear();
	engine.screen = { 2560, 1440, 10 };
	CHECK(order() == "b");
	manager.OnCommand({ "bxt_native_draw", "1" });
	CHECK(said("2048 1152 1 0 0 0 1\n"));
	CHECK(order() == "bpbp");
	CHECK(engine.picture_vertices.size() == 4 && engine.picture_vertices[0].x >= 62);
	manager.OnCommand({ "bxt_native_draw", "2" });
	CHECK(order() == "bpbp" && order() == "bpbp");
	// The window of the plugin system. The room inside is what it asks for.
	engine.screen = { 640, 480, 10 };
	manager.OnCommand({ "bxt_native_draw", "3" });
	engine.console.clear();
	CHECK(order() == "bp" && said("inside 300 200\n"));
	manager.SetHud("native", false);
	CHECK(order().empty());
	manager.SetHud("native", true);
	engine.screen = { 640, 480, 10 };
	manager.Unload("native");

	// If the function can't be hooked.
	manager.Load("menu");
	manager.OnClientInit();
	engine.can_hook = false;
	engine.console.clear();
	run("show");
	CHECK(said("false the mouse can't be read in this version of the game\n"));

	manager.OnEngineUnload();
	HookPoints::SetFilter("engine:Key_Event", nullptr);
	HookPoints::SetFilter("client:HUD_Key_Event", nullptr);

	CHECK(KeyName('A') == "a" && KeyName(';') == "semicolon" && KeyName(K_F12) == "f12" && KeyName(K_MOUSE3) == "mouse3" && KeyName(K_AUX32) == "aux32"
		&& KeyName(K_BACKSPACE) == "backspace" && KeyName(200) == "key200" && KeyName(K_SPACE) == "space");
}

static void TestMenuExample()
{
	Game game;
	auto& engine = game.engine;
	auto& manager = *game.manager;
	FakeMouse::Start(engine);
	// The places below are from a start at 10 and 48, without snapping.
	game.Write("menus.json", R"({ "menu_start_x": 10, "menu_start_y": 48, "snap": 0, "pinned_opacity": 96 })");
	game.Copy("menu-example");
	TurnOnAll(manager);
	const auto toggle = [&] { manager.OnCommand({ "bxt_menu_example" }); };
	// Where the menu is, or nothing if it isn't drawn.
	const auto place = [&]() -> std::optional<std::pair<float, float>> {
		engine.picture_vertices.clear();
		game.Hud();
		std::optional<std::pair<float, float>> corner;
		for (const auto& vertex : engine.picture_vertices)
			corner = corner ? std::pair{ std::min(corner->first, vertex.x), std::min(corner->second, vertex.y) } : std::pair{ vertex.x, vertex.y };
		manager.DrawOverlay();
		return corner;
	};
	// One frame of the game.
	const auto frame = [&] {
		game.Hud();
		manager.DrawOverlay();
	};
	const auto move = [&](int right, int down) {
		FakeMouse::right = right;
		FakeMouse::down = down;
		FakeMouse::Move();
		frame();
	};
	const auto click = [&](int key = K_MOUSE1) {
		manager.GetMouse().TakeKey(key, true);
		frame();
		manager.GetMouse().TakeKey(key, false);
	};
	const auto value = [&](const std::string& name) { return engine.cvars["bxt_menu_example_" + name]; };

	CHECK(manager.List()[0].info.menu == "bxt_menu_example");
	CHECK(!place());
	toggle();
	// At first it's where the Plugins menu is.
	CHECK((place() == std::pair{ 10.0f, 48.0f }));
	// Move it by its title to a round place, and the pointer back to the middle.
	move(60 - 320, 62 - 240);
	manager.GetMouse().TakeKey(K_MOUSE1, true);
	move(90, 52);
	manager.GetMouse().TakeKey(K_MOUSE1, false);
	move(320 - 150, 240 - 114);
	CHECK((place() == std::pair{ 100.0f, 100.0f }));
	// The title has 28 pixels and each row 26. The pointer goes from the middle to the second one.
	move(200 - 320, 100 + 32 + 26 + 13 - 240);
	click();
	CHECK(value("health") == "1");
	click(K_MWHEELUP);
	CHECK(value("size") == "3");
	for (int i = 0; i < 3; ++i)
		click(K_MWHEELDOWN);
	CHECK(value("size") == "1");
	// The slider is from 250 to 355.
	move(255 - 200, 26);
	manager.GetMouse().TakeKey(K_MOUSE1, true);
	move(303 - 255, 0);
	CHECK(value("size") == "5");
	move(200, 50);
	CHECK(value("size") == "9");
	manager.GetMouse().TakeKey(K_MOUSE1, false);
	move(-100, 0);
	CHECK(value("size") == "9");

	// Moving it by its title, also out of the screen.
	move(150 - 403, 110 - (100 + 32 + 52 + 13 + 50));
	manager.GetMouse().TakeKey(K_MOUSE1, true);
	move(50, 20);
	CHECK((place() == std::pair{ 150.0f, 120.0f }));
	move(-190, 0);
	CHECK((place() == std::pair{ 0.0f, 120.0f }));
	manager.GetMouse().TakeKey(K_MOUSE1, false);
	move(0, 100);
	CHECK((place() == std::pair{ 0.0f, 120.0f }));

	click(K_ESCAPE);
	manager.Dispatch(Event::FRAME);
	CHECK(!place());
	toggle();
	CHECK(place());
	// The cross.
	move(285 - 320, 134 - 240);
	click();
	manager.Dispatch(Event::FRAME);
	CHECK(!place());
	// Pulling the corner, which stops at the smallest size. The window is from 0 to 300 and 120 to 278.
	// It opens again where it was.
	toggle();
	CHECK((place() == std::pair{ 0.0f, 120.0f }));
	move(0, 0);
	const auto right_edge = [&] {
		place();
		engine.picture_vertices.clear();
		game.Hud();
		std::pair<float, float> most = { 0, 0 };
		for (const auto& vertex : engine.picture_vertices)
			most = { std::max(most.first, vertex.x), std::max(most.second, vertex.y) };
		manager.DrawOverlay();
		return most;
	};
	CHECK((right_edge() == std::pair{ 300.0f, 278.0f }));
	move(295 - 320, 273 - 240);
	manager.GetMouse().TakeKey(K_MOUSE1, true);
	move(60, 40);
	manager.GetMouse().TakeKey(K_MOUSE1, false);
	CHECK((right_edge() == std::pair{ 360.0f, 318.0f }) && (place() == std::pair{ 0.0f, 120.0f }));
	move(0, 0);
	manager.GetMouse().TakeKey(K_MOUSE1, true);
	move(-300, -300);
	manager.GetMouse().TakeKey(K_MOUSE1, false);
	CHECK((right_edge() == std::pair{ 240.0f, 278.0f }) && (place() == std::pair{ 0.0f, 120.0f }));
	// It's remembered, also after the plugin is loaded again.
	std::ifstream saved(game.folder / "windows.json");
	const std::string places{ std::istreambuf_iterator<char>(saved), {} };
	CHECK(places.find("\"menu-example\"") != std::string::npos && places.find("\"width\": 240.0") != std::string::npos);
	toggle();
	frame();
	manager.Unload("menu-example");
	manager.Load("menu-example");
	toggle();
	CHECK((place() == std::pair{ 0.0f, 120.0f }) && (right_edge() == std::pair{ 240.0f, 278.0f }));
	// The button on the title bar pins a small menu, which stays when the menu is closed, and one of its buttons.
	int at_x = 0, at_y = 0;
	CHECK(manager.GetMouse().Place(at_x, at_y));
	move(195 - at_x, 134 - at_y);
	click();
	frame();
	frame();
	CHECK(manager.GetMenuPins().Areas().size() == 1);
	const auto pin = manager.GetMenuPins().Areas()[0];
	move(static_cast<int>(pin.x) + 20 - 195, static_cast<int>(pin.y) + 22 + 15 - 134);
	const auto speed = value("speed");
	click();
	frame();
	CHECK(value("speed") != speed);
	toggle();
	frame();
	frame();
	CHECK(manager.GetMenuPins().Areas().size() == 1);

	manager.SetKeys(false);
	engine.console.clear();
	toggle();
	CHECK(engine.Has("The menu can't be opened: the keybinds of all plugins are off") && !place());
	CHECK(manager.GetLoaded().size() == 1);
}

// Pinned menus, and where menus go.
static void TestPinnedMenus()
{
	using Areas = std::vector<Canvas::Area>;
	// The bar pushes the ones it would cover down, and the ones below that they would land on.
	auto pushed = MenuPins::PushedDown(Areas{ { 0, 0, 100, 50 }, { 0, 60, 100, 50 }, { 200, 0, 100, 50 }, { 0, 300, 100, 50 } }, 30, 480);
	CHECK(pushed[0].y == 30 && pushed[1].y == 90 && pushed[2].y == 30 && pushed[3].y == 330);
	// One at the bottom stays on the screen, and holds back the one above it.
	pushed = MenuPins::PushedDown(Areas{ { 0, 370, 100, 50 }, { 0, 430, 100, 50 } }, 30, 480);
	CHECK(pushed[0].y == 380 && pushed[1].y == 430);
	pushed = MenuPins::PushedDown(Areas{ { 0, 0, 100, 50 } }, 0, 480);
	CHECK(pushed[0].y == 0);

	// Dragged menus stick to edges and to each other, or stay on the grid.
	MenuWindow::Snapping snapping;
	snapping.distance = 8;
	snapping.others = { { 100, 100, 50, 50 } };
	float x = 155, y = 104;
	MenuWindow::Snap(x, y, 40, 40, 640, 480, snapping);
	CHECK(x == 150 && y == 100);
	snapping.distance = 0;
	snapping.grid = 16;
	x = 155, y = 104;
	MenuWindow::Snap(x, y, 40, 40, 640, 480, snapping);
	CHECK(x == 160 && y == 112);

	Game game;
	auto& engine = game.engine;
	auto& manager = *game.manager;
	auto& mouse = manager.GetMouse();
	auto& pins = manager.GetMenuPins();
	FakeMouse::Start(engine);
	game.Write("test/main.lua", R"(
		local menu = bxt.menu
		bxt.command("test_menu", function() menu.open(true) bxt.mouse.show() end)
		bxt.command("test_pin", function(a, x, y)
			if x then menu.set_pinned(a, true, tonumber(x), tonumber(y)) else menu.set_pinned(a, true) end
		end)
		bxt.command("test_hide", function(a) menu.pins_hidden(a == "1") end)
		bxt.command("test_get", function(a) print(a, menu.pinned(a)) end)
		bxt.on("key", function(key, down) print("key", key, down) end)
		bxt.on("hud", function()
			for _, name in { "one", "two" } do
				local pin = menu.pin({ name = name, title = name, width = 100, height = 40 })
				if pin then
					menu.fill(pin.x, pin.y, 20, 20, "control")
					if pin.clicked > 0 then print("clicked", name, pin.clicked) end
					if pin.wheel ~= 0 then print("wheel", pin.wheel) end
					menu.pin_end()
				end
			end
		end)
	)");
	TurnOnAll(manager);
	const auto frame = [&] {
		engine.picture_vertices.clear();
		game.Hud();
		manager.DrawOverlay();
	};
	const auto place = [&](const std::string& name) {
		engine.console.clear();
		manager.OnCommand({ "test_get", name });
		return engine.console;
	};
	CHECK(place("one") == "one nil\n");
	frame();
	CHECK(engine.picture_vertices.empty());
	// They start at the top right, side by side. The header is 22 high.
	manager.OnCommand({ "test_pin", "one" });
	frame();
	manager.OnCommand({ "test_pin", "two" });
	frame();
	CHECK(place("one") == "one true 532 8\n" && place("two") == "two true 428 8\n");

	// With the menu open, the bar is at the top. They are closer to it than the gap, so both move down. Their places stay.
	manager.OnCommand({ "test_menu" });
	frame();
	const auto click = [&](int to_x, int to_y, int code = K_MOUSE1) {
		int now_x = 0, now_y = 0;
		CHECK(mouse.Place(now_x, now_y));
		FakeMouse::right = to_x - now_x;
		FakeMouse::down = to_y - now_y;
		FakeMouse::Move();
		frame();
		engine.console.clear();
		mouse.TakeKey(code, true);
		frame();
		mouse.TakeKey(code, false);
	};
	CHECK(place("one") == "one true 532 8\n");
	// A click inside goes to the pinned menu, and not as a key, and the menu stays open.
	click(550, 30 + 22 + 10);
	CHECK(engine.console == "clicked one 1\n" && manager.CurrentMenu());
	click(450, 60, K_MOUSE2);
	CHECK(engine.console == "clicked two 2\n");
	click(450, 60, K_MWHEELUP);
	CHECK(engine.console.find("wheel 1\n") == 0);
	// Next to them, keys go on as before.
	click(100, 300);
	CHECK(engine.Has("key mouse1 true"));

	// Dragging by the header, to the left edge, where it sticks. The other one stays.
	click(540, 43); // Moves the pointer to the header, and presses and releases there.
	CHECK(engine.console.empty());
	mouse.TakeKey(K_MOUSE1, true);
	FakeMouse::right = -527;
	FakeMouse::down = 100;
	FakeMouse::Move();
	frame();
	frame();
	mouse.TakeKey(K_MOUSE1, false);
	frame();
	CHECK(place("one") == "one true 0 108\n" && place("two") == "two true 428 8\n");

	// The pin button unpins it.
	click(428 + 100 - 11, 30 + 8 + 11);
	CHECK(place("two") == "two false 428 8\n");
	frame();

	// Where the plugin puts it, and back to the start.
	manager.OnCommand({ "test_pin", "two", "200", "300" });
	frame();
	CHECK(place("two") == "two true 200 300\n");
	manager.ResetMenuPlaces();
	frame();
	frame();
	CHECK(place("one") == "one true 532 8\n" && place("two") == "two true 428 8\n");

	// They all move down together if one of them is closer to the bar than the gap, just as far as that one needs.
	const auto drawn_at = [&](float one, float two) {
		manager.OnCommand({ "test_pin", "one", "0", std::to_string(static_cast<int>(one)) });
		manager.OnCommand({ "test_pin", "two", "200", std::to_string(static_cast<int>(two)) });
		frame();
		frame();
		const auto areas = pins.Areas();
		return areas.size() == 2 ? std::pair{ areas[0].y, areas[1].y } : std::pair{ -1.0f, -1.0f };
	};
	CHECK((drawn_at(0, 200) == std::pair{ 38.0f, 238.0f }));
	CHECK((drawn_at(100, 200) == std::pair{ 100.0f, 200.0f }));
	// One that is dragged right below the bar goes to the top, and then the others move down too.
	drawn_at(100, 200);
	int pointer_x = 0, pointer_y = 0;
	CHECK(mouse.Place(pointer_x, pointer_y));
	FakeMouse::right = 20 - pointer_x;
	FakeMouse::down = 110 - pointer_y;
	FakeMouse::Move();
	frame();
	mouse.TakeKey(K_MOUSE1, true);
	FakeMouse::right = 0;
	FakeMouse::down = -90;
	FakeMouse::Move();
	frame();
	frame();
	mouse.TakeKey(K_MOUSE1, false);
	frame();
	frame();
	CHECK(place("one") == "one true 0 8\n" && place("two") == "two true 200 200\n");
	CHECK(pins.Areas().size() == 2 && pins.Areas()[0].y == 38 && pins.Areas()[1].y == 230);
	manager.ResetMenuPlaces();
	frame();
	frame();
	std::ifstream file(game.folder / "pins.json");
	const std::string saved{ std::istreambuf_iterator<char>(file), {} };
	CHECK(saved.find("\"test/one\"") != std::string::npos && saved.find("\"pinned\": true") != std::string::npos);

	// The plugin hides its own, but not while it has the pointer.
	manager.OnCommand({ "test_hide", "1" });
	frame();
	CHECK(pins.Areas().size() == 2);
	mouse.TakeKey(K_ESCAPE, true);
	mouse.TakeKey(K_ESCAPE, false);
	manager.Dispatch(Event::FRAME);
	frame();
	CHECK(pins.Areas().empty() && engine.picture_vertices.empty());
	manager.OnCommand({ "test_hide", "0" });
	frame();
	CHECK(pins.Areas().size() == 2);
	// Without a bar, and hidden together with the rest of the plugin.
	manager.SetHud("test", false);
	frame();
	CHECK(pins.Areas().empty() && engine.picture_vertices.empty());
	manager.SetHud("test", true);
	manager.Unload("test");
	frame();
	CHECK(pins.Areas().empty());
}

// Buttons of a plugin on the title bar of its window.
static void TestWindowTitle()
{
	Game game;
	auto& engine = game.engine;
	auto& manager = *game.manager;
	auto& mouse = manager.GetMouse();
	FakeMouse::Start(engine);
	game.Write("menus.json", R"({ "menu_start_x": 10, "menu_start_y": 53, "pinned_opacity": 96 })");
	game.Write("test/main.lua", R"(
		local menu = bxt.menu
		bxt.command("test_menu", function() menu.open(true) bxt.mouse.show() end)
		bxt.on("key", function(key, down) print(key, down) end)
		bxt.on("hud", function()
			local x, y, w, h, tx, ty, tw, th = menu.window({ title = "Test", width = 300, height = 100, title_room = 80 })
			if x then
				print(y - ty == th, w, h, math.round(tx - x), tw, th)
				menu.window_end()
			end
		end)
	)");
	TurnOnAll(manager);
	const auto frame = [&] {
		game.Hud();
		manager.DrawOverlay();
	};
	manager.OnCommand({ "test_menu" });
	engine.console.clear();
	frame();
	// The window starts where the Plugins menu does, which is set to 10 and 53 here.
	CHECK(engine.Has("true 300 100 190 80 28"));
	const auto click = [&](int x, int y) {
		int now_x = 0, now_y = 0;
		CHECK(mouse.Place(now_x, now_y));
		FakeMouse::right = x - now_x;
		FakeMouse::down = y - now_y;
		FakeMouse::Move();
		frame();
		engine.console.clear();
		mouse.TakeKey(K_MOUSE1, true);
		mouse.TakeKey(K_MOUSE1, false);
	};
	click(230, 66); // The room for buttons.
	CHECK(engine.Has("mouse1 true"));
	click(100, 66); // The title.
	CHECK(!engine.Has("mouse1"));
}

// What scripts get for their menus.
static void TestMenuDrawing()
{
	Game game;
	auto& engine = game.engine;
	auto& manager = *game.manager;
	FakeMouse::Start(engine);
	engine.screen = { 2560, 1440, 10 };
	game.Write("menus.json", "{ \"text_size\": 20, \"row_height\": 16, \"cursor_speed\": 2, \"transparency\": 50, \"accent_color\": \"#FF0000\" }");
	game.Write("test/main.lua", R"(
		local menu = bxt.menu
		local look = menu.look()
		print(look.width, look.height, look.scale, look.text_size, look.row_height, look.cursor_speed)
		print(menu.text_width("Wide") > menu.text_width("Wide", "small"), menu.text_width("") == 0, menu.mouse() == nil)
		print(pcall(menu.fill, 0, 0, 1, 1, "text"))
		local part = "fill"
		bxt.command("part", function(name) part = name end)
		local tests = {
			fill = function() menu.fill(8, 8, 80, 40, "accent", 7, 0.5) end,
			background = function() menu.fill(8, 8, 80, 40, "background") end,
			custom = function() menu.fill(8, 8, 80, 40, "#00FF0080") end,
			strange = function() menu.fill(0/0, -1/0, 1/0, 1/0, "text", 0/0) menu.unclip() menu.clip(1/0, 0, 0/0, 5) menu.text(0, 0, 9, 9, "\255", "text") end,
			clip = function() menu.clip(8, 8, 8, 8) menu.fill(0, 0, 80, 80, "text") menu.icon(0, 0, 16, 16, "pin", "text") menu.circle(8, 8, 14, "text") menu.border(0, 0, 50, 50, "text") end,
			order = function(hud) menu.fill(8, 8, 8, 8, "text") hud:fill(0, 0, 5, 5, 255, 255, 255) hud:text(0, 0, "a") menu.text(8, 8, 50, 20, "a", "text", "bold", "right") end,
			color = function() menu.fill(8, 8, 8, 8, "pink") end,
			color2 = function() menu.fill(8, 8, 8, 8, "#00FF00GG") end,
			font = function() menu.text(8, 8, 8, 8, "a", "text", "huge") end,
			align = function() menu.text(8, 8, 8, 8, "a", "text", "bold", "center") end,
			icon = function() menu.icon(8, 8, 8, 8, "cat", "text") end,
			circle = function() menu.circle(8, 8, 11, "text") end,
			fails = function() menu.fill(8, 8, 8, 8, "text") error("oops") end,
		}
		bxt.on("hud", function(hud)
			if part == "pcall" then
				for _, name in { "color", "color2", "font", "align", "icon", "circle" } do print(select(2, pcall(tests[name]))) end
			else
				tests[part](hud)
			end
		end)
	)");
	TurnOnAll(manager);
	CHECK(engine.Has("2048 1152 1.25 20 25 2") && engine.Has("true true true") && engine.Has("this can only be used in the \"hud\" event"));
	const auto draw = [&](const std::string& part) {
		manager.OnCommand({ "part", part });
		engine.hud_order.clear();
		engine.picture_vertices.clear();
		game.Hud();
		return !engine.picture_vertices.empty();
	};
	const auto color = [&] {
		const auto& c = engine.picture_vertices.back().color;
		return std::array<int, 4>{ c[0], c[1], c[2], c[3] };
	};
	CHECK(draw("fill") && color() == (std::array<int, 4>{ 255, 0, 0, 64 }) && engine.picture_vertices[0].x == 10);
	CHECK(draw("background") && color() == (std::array<int, 4>{ 16, 17, 20, 128 }));
	// Boxes of menus are as see-through as the player wants, here half.
	CHECK(draw("custom") && color() == (std::array<int, 4>{ 0, 255, 0, 64 }));
	draw("strange");
	CHECK(draw("clip"));
	for (const auto& vertex : engine.picture_vertices)
		CHECK(vertex.x >= 10 && vertex.x <= 20 && vertex.y >= 10 && vertex.y <= 20);
	CHECK(draw("order") && engine.hud_order == (std::vector<std::string>{ "picture", "box", "picture" }));
	engine.console.clear();
	CHECK(!draw("pcall"));
	for (const auto text : { "no color called \"pink\"", "no color called \"#00FF00GG\"", "no font called \"huge\"", "it's \"left\", \"middle\" or \"right\"", "no icon called \"cat\"", "circles are 10 or 14 wide" })
		CHECK(engine.Has(text));
	// Hidden plugins draw nothing, and neither do the ones with an error.
	manager.SetHud("test", false);
	CHECK(!draw("fill"));
	manager.SetHud("test", true);
	CHECK(manager.GetLoaded().size() == 1);
	CHECK(!draw("fails") && manager.GetLoaded().empty());
}

static void TestStillPointer()
{
	StillPointer still;
	const auto moved = [&](int x, int y, double now, int real_x, int real_y) {
		const bool result = still.Correct(x, y, now);
		return x == real_x && y == real_y && result == (x || y);
	};
	CHECK(moved(1, 0, 0, 1, 0) && moved(1, 0, 0.1, 1, 0) && moved(1, 0, 0.3, 0, 0) && moved(1, 0, 0.4, 0, 0));
	CHECK(moved(5, 3, 0.5, 4, 3) && moved(1, 0, 0.6, 0, 0));
}

// A native plugin is unloaded and loaded by a command that runs inside of its own detour. This crashed when its library
// was removed from memory right away.
static void TestUnloadInside()
{
	Game game;
	auto& engine = game.engine;
	auto& manager = *game.manager;
	const auto file = "plugin" + fs::path(UNLOAD_LIBRARY).extension().string();
	fs::create_directories(game.folder / "unload-test");
	fs::copy_file(UNLOAD_LIBRARY, game.folder / "unload-test" / file);
	const std::string after = "unload-test: after 10 10, command 0, hook 0\n";
	const auto run = [&](std::function<void()> commands) {
		engine.console.clear();
		HwDLL::GetInstance().commands = std::move(commands);
		HwDLL::HOOKED_Cbuf_Execute();
	};
	const auto loads = [&] {
		int count = 0;
		// It's always 1, because the library is new every time.
		for (size_t at = 0; (at = engine.console.find("unload-test: main 1\n", at)) != std::string::npos; ++at)
			++count;
		return count;
	};
	const auto wait_loaded = [&] {
		engine.console.clear();
		game.Wait();
		CHECK(loads() == 1 && engine.Has("Loaded plugin unload-test."));
		CHECK(manager.GetLoaded().size() == 1 && engine.function.Call(5) == 11);
	};

	TurnOnAll(manager);
	CHECK(loads() == 1 && engine.function.Call(5) == 11);

	run([&] { CHECK(manager.Unload("unload-test")); });
	CHECK(engine.Has("Unloaded plugin unload-test.") && engine.Has(after));
	// It's off right away, and nothing of it runs anymore.
	CHECK(!manager.AnyLoaded() && engine.function.Call(5) == 10 && engine.hooks.empty());
	run([] {});
	CHECK(engine.console.empty());
	game.Wait();
	CHECK(!manager.AnyLoaded());

	// Loading it again, first after it's gone, and then before that.
	CHECK(manager.Load("unload-test") && manager.AnyLoaded());
	run([&] { CHECK(manager.Load("unload-test")); });
	CHECK(engine.Has(after) && !manager.AnyLoaded());
	manager.Dispatch(Event::FRAME);
	CHECK(!manager.AnyLoaded());
	manager.PrintList();
	CHECK(engine.Has("Loaded Plugins:\n - unload-test (will be loaded in a moment)\n"));
	wait_loaded();

	run([&] {
		manager.Unload("unload-test");
		manager.Load("unload-test");
		manager.Load("unload-test");
	});
	CHECK(engine.Has(after));
	wait_loaded();

	run([&] {
		manager.Load("unload-test");
		manager.Unload("unload-test");
	});
	game.Wait();
	CHECK(!manager.AnyLoaded() && loads() == 0);
	CHECK(manager.Load("unload-test"));

	// All of them. The ones without a library also wait, so that the order stays the same.
	game.Write("script/main.lua", "print('script: main')");
	CHECK(manager.Load("script"));
	run([&] { manager.Load("all"); });
	CHECK(engine.Has(after) && !manager.AnyLoaded());
	CHECK(manager.Load("script") && !manager.AnyLoaded());
	engine.console.clear();
	game.Wait();
	CHECK(manager.GetLoaded().size() == 2 && loads() == 1);
	CHECK(engine.console.find("script: main") == engine.console.rfind("script: main"));
	CHECK(engine.console.find("unload-test: main") > engine.console.find("script: main"));

	run([&] { manager.Unload("all"); });
	CHECK(engine.Has(after));
	game.Wait();
	CHECK(!manager.AnyLoaded());
	CHECK(manager.Load("unload-test"));

	run([&] { manager.SetEnabled(false); });
	CHECK(engine.Has(after));
	manager.SetEnabled(true);
	manager.SetEnabled(false);
	game.Wait();
	CHECK(!manager.AnyLoaded());
	run([&] {
		manager.SetEnabled(true);
		manager.SetEnabled(false);
		manager.SetEnabled(true);
	});
	wait_loaded();

	// The game's libraries go away in the middle of it, and come back.
	run([&] {
		manager.OnEngineUnload();
		manager.Restore();
	});
	CHECK(engine.Has(after));
	wait_loaded();
	run([&] { manager.SetEnabled(false); });
}

// The drawing tools, which make a list of rectangles with parts of a picture.
static void TestCanvas()
{
	CHECK(MenuScale(640, 480) == 1);
	CHECK(MenuScale(1280, 720) == 1);
	CHECK(MenuScale(1360, 768) == 1);
	CHECK(MenuScale(1600, 900) == 1);
	CHECK(MenuScale(1920, 1080) == 1);
	CHECK(MenuScale(2560, 1440) == 1.25f);
	CHECK(MenuScale(3840, 2160) == 1.75f);

	CHECK((Letters("a\xC3\xA4\xE2\x82\xAC") == std::vector<int>{ 'a', 0xE4, 0x20AC }));
	CHECK((Letters("\xE4\xE4") == std::vector<int>{ 0xE4, 0xE4 })); // Latin-1.
	CHECK((Letters("a\xC3") == std::vector<int>{ 'a', 0xC3 })); // Cut off in the middle of a letter.

	// Every size and every text size, but not all pairs of them.
	for (const auto& [scale, text_size] : { std::pair{ 0.75f, 10 }, { 1.0f, 13 }, { 1.25f, 13 }, { 1.75f, 12 }, { 2.0f, 20 }, { 3.0f, 13 }, { 3.0f, 20 } }) {
		const Atlas atlas(scale, text_size);
		const auto& picture = atlas.GetPicture();
		CHECK(picture.alpha.size() == static_cast<size_t>(picture.width) * picture.height);
		CHECK(picture.height <= 4096 && (picture.height & (picture.height - 1)) == 0);
		// An unknown letter is a question mark.
		CHECK(&atlas.GetGlyph(Font::SMALL, 0x4E00) == &atlas.GetGlyph(Font::SMALL, '?'));
		CHECK(atlas.GetGlyph(Font::SMALL, 0xE4).places[0].width > 0);

		const Color white{ 1, 1, 1, 1 };
		const auto edges = [&](const Canvas& canvas) {
			std::array<float, 4> edges{ 10000, 10000, -10000, -10000 };
			for (const auto& vertex : canvas.Vertices()) {
				CHECK(vertex.u >= 0 && vertex.u <= 1 && vertex.v >= 0 && vertex.v <= 1);
				edges = { std::min(edges[0], vertex.x), std::min(edges[1], vertex.y), std::max(edges[2], vertex.x), std::max(edges[3], vertex.y) };
			}
			return edges;
		};
		Canvas box(atlas);
		box.Fill({ 8, 16, 100, 40 }, white, 7);
		box.Border({ 8, 16, 100, 40 }, white, 7);
		CHECK((edges(box) == std::array<float, 4>{ 8 * scale, 16 * scale, 108 * scale, 56 * scale }));
		CHECK(box.Vertices().size() % 4 == 0);

		Canvas circle(atlas);
		circle.Circle(50, 50, 14, white);
		const auto round = edges(circle);
		CHECK(round[2] - round[0] == round[3] - round[1] && round[2] - round[0] >= 14 * scale - 1);

		// Nothing is outside of the clip, and nothing is left of what is completely outside.
		Canvas clipped(atlas);
		clipped.PushClip({ 20, 20, 40, 20 });
		clipped.Fill({ 0, 0, 100, 100 }, white, 7);
		clipped.Text({ 30, 10, 100, 20 }, "Some text", Font::SMALL, white);
		CHECK((edges(clipped) == std::array<float, 4>{ 20 * scale, 20 * scale, 60 * scale, 40 * scale }));
		const auto before = clipped.Vertices().size();
		clipped.PushClip({ 200, 200, 10, 10 });
		clipped.Fill({ 20, 20, 40, 20 }, white);
		CHECK(clipped.Vertices().size() == before);
		clipped.PopClip();
		clipped.PopClip();
		clipped.Fill({ 200, 200, 10, 10 }, white);
		CHECK(clipped.Vertices().size() > before);

		// Text that is too long is cut off with dots.
		Canvas text(atlas);
		text.Text({ 0, 0, 60, 20 }, "This text doesn't fit in there", Font::SMALL, white);
		CHECK(!text.Vertices().empty() && edges(text)[2] <= 60 * scale + 1);
		Canvas tiny(atlas);
		tiny.Text({ 0, 0, 0, 20 }, "Text", Font::SMALL, white);
		CHECK(text.TextWidth("Text", Font::MEDIUM) > text.TextWidth("Text", Font::SMALL));
	}
}

// Presses a place in the menu, in parts of its size at 100%.
struct MenuUser
{
	Game& game;
	float scale = 1;
	void Key(int code) { HwDLL::HOOKED_Key_Event(code, 1); HwDLL::HOOKED_Key_Event(code, 0); }
	void Frame()
	{
		game.manager->Dispatch(Event::FRAME);
		game.manager->GetMenu().Draw();
		// The menu asks for commands like the player.
		for (const auto& line : std::exchange(game.engine.commands_run, {})) {
			ran += line + "\n";
			const auto space = line.find(' ');
			const auto name = line.substr(space + 1);
			if (line.compare(0, space, "bxt_plugins_load") == 0)
				game.manager->Load(name);
			else if (line.compare(0, space, "bxt_plugins_unload") == 0)
				game.manager->Unload(name);
			else if (line == "bxt_plugins_enable 0")
				game.manager->SetEnabled(false);
			else if (line == "bxt_plugins_enable 1")
				game.manager->SetEnabled(true);
			else if (line.compare(0, space, "bxt_plugins_reset") == 0)
				game.manager->Reset(name);
		}
	}
	void Move(float x, float y)
	{
		int now_x = 0, now_y = 0;
		game.manager->GetMouse().Position(game.manager->GetMenu().Owner(), now_x, now_y);
		FakeMouse::right = static_cast<int>(std::lround(x * scale - now_x));
		FakeMouse::down = static_cast<int>(std::lround(y * scale - now_y));
		FakeMouse::Move();
		Frame();
	}
	void Click(float x, float y) { Move(x, y); Key(K_MOUSE1); Frame(); }
	void Drag(float x, float y, float to_x, float to_y)
	{
		Move(x, y);
		HwDLL::HOOKED_Key_Event(K_MOUSE1, 1);
		Move(to_x, to_y);
		HwDLL::HOOKED_Key_Event(K_MOUSE1, 0);
		Frame();
	}
	std::string Ran() { return std::exchange(ran, ""); }
	std::string ran;
};

static void TestPluginsMenu()
{
	Game game;
	auto& engine = game.engine;
	auto& manager = *game.manager;
	auto& menu = manager.GetMenu();
	FakeMouse::Start(engine);
	engine.screen = { 1280, 720, 10 };
	HookKeys(manager, engine);
	MenuUser user{ game };
	game.Write("alpha/main.lua", "bxt.cvar('alpha_speed', '5') bxt.cvar('alpha_name', '') bxt.on('hud', function() end)");
	game.Write("beta/main.lua", "bxt.cvar('beta_size', '1')");
	game.Write("broken/main.lua", "error('oops')");
	const auto settings = [&] {
		std::string text;
		ReadFile(game.folder / "menus.json", text);
		return text;
	};

	// No level.
	engine.map.clear();
	menu.Toggle();
	CHECK(!menu.IsOpen() && engine.Has("Load a map first."));
	engine.map = "c1a0";

	// It works while all plugins are off, and while their keybinds are off.
	manager.SetKeys(false);
	menu.Toggle();
	user.Frame();
	CHECK(menu.IsOpen() && !engine.picture_vertices.empty());
	CHECK(settings().find("\"size\": 0") != std::string::npos && settings().find("\"accent_color\": \"#FFB01A\"") != std::string::npos);

	// At 1280x720 the window is at 8, 38, and the rows of the options start at 105 in steps of 26.
	const float left = 8, top = 38; // Where all menus start.
	const float right_x = left + 6 + 204 + 11, rows_y = top + 34 + 34, row = 26;
	const float switch_x = left + 650 - 6 - 20;
	const auto option = [&](int i) { return rows_y + row * i + row / 2; };
	user.Click(switch_x, option(1));
	CHECK(user.Ran() == "bxt_plugins_enable 1\n" && manager.IsEnabled());
	const auto plugin_y = [&](int i) { return top + 34 + 28 + row * i + row / 2; };
	const float plugin_switch = left + 6 + 204 - 20;
	user.Click(plugin_switch, plugin_y(1));
	user.Click(plugin_switch, plugin_y(2));
	user.Click(plugin_switch, plugin_y(3));
	CHECK(user.Ran() == "bxt_plugins_load alpha\nbxt_plugins_load beta\nbxt_plugins_load broken\n");
	CHECK(manager.GetLoaded().size() == 2);
	const auto list = manager.List();
	CHECK(list.size() == 3 && list[0].loaded && list[0].on && !list[2].loaded && list[2].on && list[2].error.find("oops") != std::string::npos);
	user.Click(plugin_switch, plugin_y(2));
	CHECK(user.Ran() == "bxt_plugins_unload beta\n" && manager.GetLoaded().size() == 1);

	// Text of a variable. The plugin has no description, so its settings start below the buttons.
	user.Click(left + 40, plugin_y(1));
	const float value_y = top + 34 + 32 + 6 + 28 + 6 + row + row + row / 2, value_x = left + 650 - 60;
	user.Click(value_x, value_y);
	for (const int code : { K_BACKSPACE, static_cast<int>('1'), static_cast<int>('2'), static_cast<int>(';'), K_BACKSPACE, static_cast<int>('a'), static_cast<int>('i') })
		user.Key(code);
	HwDLL::HOOKED_Key_Event(K_SHIFT, 1);
	user.Key('b');
	user.Key('-');
	HwDLL::HOOKED_Key_Event(K_SHIFT, 0);
	CHECK(engine.cvars["alpha_speed"] == "5");
	user.Key(K_ENTER);
	CHECK(engine.cvars["alpha_speed"] == "12aiB_");
	user.Frame();
	user.Click(value_x, value_y);
	user.Key('x');
	user.Key(K_ESCAPE);
	CHECK(engine.cvars["alpha_speed"] == "12aiB_" && menu.IsOpen());
	// Resetting asks first.
	user.Frame();
	user.Click(left + 650 - 60, top + 34 + 32 + 6 + 14);
	user.Key(K_ESCAPE);
	user.Frame();
	CHECK(user.Ran().empty() && menu.IsOpen());
	user.Click(left + 650 - 60, top + 34 + 32 + 6 + 14);
	user.Key(K_ENTER);
	user.Frame();
	CHECK(user.Ran() == "bxt_plugins_reset alpha\n" && engine.cvars["alpha_speed"] == "5");

	// The size changes when the button is released, and is saved.
	user.Click(left + 40, plugin_y(0));
	const float slider = right_x + (650 - 12 - 204 - 11) * 0.46f, slider_width = (650 - 12 - 204 - 11) * 0.28f;
	const auto pictures = engine.picture_versions.size();
	user.Drag(slider, option(5), slider + slider_width * 2 / 5, option(5));
	CHECK(engine.picture_versions.size() == pictures + 1 && settings().find("\"size\": 150") != std::string::npos);
	// Every setting is in the file, in a section. A file from before the sections gets them, and keeps its values.
	const auto count = [](const std::string& text, const std::string& part) {
		int found = 0;
		for (size_t at = text.find(part); at != std::string::npos; at = text.find(part, at + 1))
			++found;
		return found;
	};
	CHECK(count(settings(), "// ---- ") == 7 && count(settings(), "\n\t\"") == 34);
	CHECK(settings().find("// ---- Full menus ----") < settings().find("\"button_share\""));
	std::this_thread::sleep_for(std::chrono::milliseconds(1010));
	game.Write("menus.json", "// How the menus of the plugin system look.\n{ \"size\": 150, \"transparency\": 50, \"pinned_transparency\": 19, \"button_share\": 40, \"top_bar_transparency\": 30 }");
	user.Frame();
	CHECK(count(settings(), "// ---- ") == 7 && settings().find("\"size\": 150") != std::string::npos
		&& settings().find("\"pinned_opacity\": 81") != std::string::npos);
	// Transparency from before the sliders were turned around becomes opacity, and everything looks the same: buttons
	// that were 20 percent see-through on a background of 50 are now 160 percent as solid as it.
	CHECK(settings().find("\"opacity\": 50,") != std::string::npos && settings().find("\"button_share\": 160") != std::string::npos
		&& settings().find("\"header_share\": 100") != std::string::npos && settings().find("\"top_bar_opacity\": 70") != std::string::npos
		&& settings().find("transparency\":") == std::string::npos);
	engine.console.clear();

	// The player changes the file.
	std::this_thread::sleep_for(std::chrono::milliseconds(1010));
	game.Write("menus.json", "{ \"size\": 110, \"text_size\": 12, \"row_height\": \"tall\", \"accent_color\": \"#00FF00\", }");
	user.Frame();
	CHECK(engine.picture_versions.size() == pictures + 2 && engine.Has("The value of row_height"));
	engine.console.clear();
	std::this_thread::sleep_for(std::chrono::milliseconds(1010));
	game.Write("menus.json", "{\n\"size\": 125\n\"text_size\": 12 }");
	user.Frame();
	CHECK(engine.picture_versions.size() == pictures + 2 && engine.Has("near line 3"));
	// A file with a mistake isn't replaced.
	menu.Toggle();
	CHECK(!menu.IsOpen() && settings().find("125") != std::string::npos);
	fs::remove(game.folder / "menus.json");

	// The keys that the menu doesn't use are for the game.
	menu.Toggle(true);
	user.Frame();
	auto& hw = HwDLL::GetInstance();
	hw.bound = { { 'w', "+forward" }, { K_MOUSE1, "+attack" }, { K_ALT, "+strafe" } };
	const auto key = [&](int code) {
		hw.queue.clear();
		user.Key(code);
		return hw.queue;
	};
	CHECK(!key('w').empty() && key(K_MOUSE1).empty() && key(K_ALT).empty());
	user.Key('i');
	CHECK(key('w').empty());
	user.Key(K_ESCAPE);
	CHECK(menu.IsOpen());
	user.Key(K_ESCAPE);
	CHECK(!menu.IsOpen());
	engine.picture_vertices.clear();
	user.Frame();
	CHECK(engine.picture_vertices.empty());

	// Pulling the corner and the edges. The corner at the top left stays, and the file remembers it.
	game.Write("menus.json", "{}");
	menu.Toggle(true);
	user.Frame();
	user.Drag(left + 650 - 4, top + 514 - 4, left + 650 + 96, top + 514 + 46);
	CHECK(settings().find("\"width\": 750") != std::string::npos && settings().find("\"height\": 564") != std::string::npos);
	const auto edge = [&](bool across, bool last) {
		float edge = last ? -10000.0f : 10000.0f;
		for (const auto& vertex : engine.picture_vertices)
			edge = last ? std::max(edge, across ? vertex.x : vertex.y) : std::min(edge, across ? vertex.x : vertex.y);
		return edge;
	};
	CHECK(std::abs(edge(true, false) - left) <= 1 && std::abs(edge(false, false) - top) <= 1 && std::abs(edge(true, true) - left - 750) <= 1);
	user.Drag(left + 750, top + 200, 10, top + 200);
	user.Drag(left + 100, top + 564, left + 100, 719);
	CHECK(settings().find("\"width\": 520") != std::string::npos && edge(false, true) <= 720 - 3);
	// Bigger text needs more room, and it still works.
	menu.Toggle(false);
	game.Write("menus.json", "{ \"text_size\": 20 }");
	menu.Toggle(true);
	user.Frame();
	CHECK(menu.IsOpen() && !engine.picture_vertices.empty());
	menu.Toggle(false);
	game.Write("menus.json", "{}");

	// Choosing the key of the menu, which is row 12 of the options.
	menu.Toggle(true);
	user.Frame();
	user.Click(left + 40, plugin_y(0));
	user.Ran();
	const auto choose = [&](int code) {
		user.Click(left + 650 - 60, option(12));
		user.Key(code);
		user.Frame();
		return user.Ran();
	};
	hw.bound = { { 'w', "+forward" }, { K_F7, "" }, { K_F8, "bxt_plugins_menu" } };
	hw.queue.clear();
	CHECK(choose(K_F7) == "bind \"f7\" \"bxt_plugins_menu\"\n");
	engine.keys["bxt_plugins_menu"] = "F7";
	CHECK(choose(K_ESCAPE).empty() && menu.IsOpen());
	CHECK(choose(K_MOUSE2).empty());
	CHECK(choose(200).empty());
	CHECK(choose(K_F8) == "unbind \"F7\"\nbind \"f8\" \"bxt_plugins_menu\"\n");
	// A key that does something else asks first, and doesn't do it.
	CHECK(choose('w').empty() && hw.queue.find("+forward") == std::string::npos);
	user.Key(K_ESCAPE);
	CHECK(menu.IsOpen());
	CHECK(choose('w').empty() && hw.queue.find("+forward") == std::string::npos);
	user.Key(K_ENTER);
	user.Frame();
	CHECK(user.Ran() == "unbind \"F7\"\nbind \"w\" \"bxt_plugins_menu\"\n");
	CHECK(choose(K_BACKSPACE) == "unbind \"F7\"\n");
	CHECK(menu.IsOpen());
	menu.Toggle(false);
	hw.bound.clear();

	// Opening the menu of a plugin closes this one.
	game.Write("alpha/main.lua", "bxt.command('alpha_menu', function() print('opened', bxt.mouse.show()) end)");
	game.Write("alpha/plugin.json", "{ \"menu\": \"alpha_menu\" }");
	manager.SetKeys(true);
	manager.Load("alpha");
	menu.Toggle(true);
	user.Frame();
	user.Click(left + 40, plugin_y(1));
	user.Ran();
	user.Click(right_x + 40, top + 34 + 32 + 6 + 14);
	CHECK(!menu.IsOpen() && user.Ran() == "alpha_menu\n");
	manager.OnCommand({ "alpha_menu" });
	CHECK(engine.Has("opened true"));
	// And the other way around.
	menu.Toggle(true);
	CHECK(menu.IsOpen());
	int x, y;
	CHECK(manager.GetMouse().Position(menu.Owner(), x, y));
	// Without the keybinds of plugins, their menus don't work.
	manager.SetKeys(false);
	user.Frame();
	user.Click(right_x + 40, top + 34 + 32 + 6 + 14);
	CHECK(menu.IsOpen() && user.Ran().empty());
	menu.Toggle(false);

	// A plugin takes the pointer, and the level ends.
	game.Write("alpha/main.lua", "bxt.command('alpha_menu', function() bxt.mouse.show() end)");
	manager.SetKeys(true);
	manager.Load("alpha");
	menu.Toggle(true);
	user.Frame();
	manager.OnCommand({ "alpha_menu" });
	menu.Draw();
	user.Frame();
	CHECK(!menu.IsOpen());
	menu.Toggle(true);
	CHECK(menu.IsOpen());
	engine.map.clear();
	user.Frame();
	CHECK(!menu.IsOpen());
}

// How long the plugins take in a frame of a big map.
static void MeasureTime()
{
	Game game;
	auto& engine = game.engine;
	game.Copy("tankfird");
	engine.entities.resize(900);
	for (auto& entity : engine.entities)
		entity.Set(Field::classname, "func_wall").Set(Field::targetname, "name");
	TurnOnAll(*game.manager);
	engine.cvars["bxt_hud_entities_range"] = "1";

	constexpr int FRAMES = 300;
	const auto start = std::chrono::steady_clock::now();
	for (int i = 0; i < FRAMES; ++i)
		game.Hud();
	const std::chrono::duration<double, std::micro> time = std::chrono::steady_clock::now() - start;
	CHECK(!engine.texts.empty());
	std::cout << "Listing 900 entities: " << time.count() / FRAMES << " microseconds per frame\n";
}

// The bar for switching menus, and that only one menu is open at a time.
static void TestMenuBar()
{
	Game game;
	auto& engine = game.engine;
	auto& manager = *game.manager;
	auto& mouse = manager.GetMouse();
	FakeMouse::Start(engine);
	engine.screen = { 1280, 720, 10 };
	// Two plugins that tell when their menu is open, and an older one that doesn't.
	const std::string menu = R"(
		local name = bxt.plugin
		local open = false
		local function close()
			open = false
			bxt.menu.open(false)
			bxt.mouse.hide()
		end
		bxt.command(name .. '_menu', function(what)
			if what == 'pins' then print(bxt.mouse.show()) return end
			if open then close() return end
			print(name, bxt.menu.open(true))
			open = bxt.mouse.show()
		end)
		bxt.on('key', function(key, down)
			print(name, key, down)
			if key == 'mouse3' and down then bxt.mouse.hide() end
		end)
		bxt.on('mouse_lost', function() print(name, 'lost') open = false bxt.menu.open(false) end)
		bxt.on('hud', function() end)
	)";
	const std::string old = R"(
		bxt.command('old_menu', function() bxt.mouse.show() end)
		bxt.command('old_pins', function() print(bxt.mouse.show()) end)
		bxt.on('mouse_lost', function() print('old lost') end)
		bxt.on('hud', function() end)
	)";
	for (const std::string name : { "alpha", "beta" }) {
		game.Write(name + "/main.lua", menu);
		game.Write(name + "/plugin.json", "{ \"api\": 12, \"menu\": \"" + name + "_menu\" }");
	}
	game.Write("gamma/main.lua", old);
	game.Write("gamma/plugin.json", "{ \"api\": 11, \"menu\": \"old_menu\", \"title\": \"The old one\" }");
	TurnOnAll(manager);
	const auto frame = [&] { manager.Dispatch(Event::FRAME); manager.DrawOverlay(); };
	const auto current = [&] { const auto plugin = manager.CurrentMenu(); return plugin ? plugin->info.name : std::string("none"); };
	const auto run = [&](const std::string& command) { manager.OnCommand({ command }); frame(); };
	const auto button = [&](int code) { mouse.TakeKey(code, true); mouse.TakeKey(code, false); };

	const auto items = manager.MenuItems();
	CHECK(items.size() == 4 && items[0].title == "Plugins" && items[1].title == "Alpha" && items[3].title == "The old one");
	frame();
	CHECK(current() == "none" && engine.picture_vertices.empty());

	run("alpha_menu");
	CHECK(current() == "alpha" && !engine.picture_vertices.empty());
	// Opening another one closes it, also without the pointer.
	mouse.Hide(*manager.CurrentMenu());
	engine.console.clear();
	run("beta_menu");
	CHECK(current() == "beta" && engine.Has("alpha lost"));
	// Pins can't take the pointer from an open menu.
	engine.console.clear();
	manager.OnCommand({ "alpha_menu", "pins" });
	CHECK(engine.Has("false the menu of another plugin has the pointer") && current() == "beta");

	// The bar: the pointer goes from the middle to the tab of the first one, which is after "Plugins".
	const auto tab = [&](int index) {
		auto& tools = manager.GetMenuTools();
		float x = 6;
		const auto all = manager.MenuItems();
		for (int i = 0; i <= index; ++i) {
			const float width = tools.TextWidth(all[i].title, Font::MEDIUM_BOLD) + 24;
			x += i == index ? width / 2 : width;
		}
		return static_cast<int>(x);
	};
	const auto point = [&](int x, int y) {
		int now_x = 0, now_y = 0;
		CHECK(mouse.Place(now_x, now_y));
		FakeMouse::right = x - now_x;
		FakeMouse::down = y - now_y;
		FakeMouse::Move();
		manager.DrawOverlay();
	};
	engine.console.clear();
	engine.commands_run.clear();
	point(tab(1), 15);
	button(K_MOUSE1);
	// The plugin doesn't get the click, and its menu is asked to close.
	CHECK(engine.commands_run == std::vector<std::string>{ "alpha_menu" });
	frame();
	CHECK(engine.Has("beta lost") && !engine.Has("beta mouse1"));
	run("alpha_menu");
	int x = 0, y = 0;
	CHECK(current() == "alpha" && mouse.Place(x, y) && x == tab(1) && y == 15);

	// The older plugin has the pointer, so it's the current one.
	engine.commands_run.clear();
	point(tab(3), 15);
	button(K_MOUSE1);
	frame();
	run("old_menu");
	CHECK(current() == "gamma" && engine.commands_run == std::vector<std::string>{ "old_menu" });
	engine.console.clear();
	run("beta_menu");
	CHECK(current() == "beta" && engine.Has("old lost"));
	// An older plugin can't take the pointer from an open menu, only with the command of its menu.
	engine.console.clear();
	manager.OnCommand({ "old_pins" });
	CHECK(engine.Has("false the menu of another plugin has the pointer") && current() == "beta");
	run("old_menu");
	CHECK(current() == "gamma" && engine.Has("beta lost"));
	run("beta_menu");

	// The menu of the plugin system closes the others, and the other way around.
	manager.GetMenu().Toggle(true);
	frame();
	CHECK(current() != "beta" && manager.GetMenu().IsOpen() && manager.CurrentMenu() == &manager.GetMenu().Owner());
	run("beta_menu");
	CHECK(current() == "beta" && !manager.GetMenu().IsOpen());

	// Close, at the right.
	point(1280 - 30, 15);
	button(K_MOUSE1);
	frame();
	CHECK(current() == "none");

	// The release goes to the plugin that got the press, also when it has hidden the pointer in between, and another
	// one doesn't get it.
	run("alpha_menu");
	engine.console.clear();
	mouse.TakeKey(K_MOUSE3, true);
	CHECK(engine.Has("alpha mouse3 true") && !mouse.Owner());
	engine.console.clear();
	mouse.TakeKey(K_MOUSE3, false);
	CHECK(engine.Has("alpha mouse3 false"));
	run("alpha_menu");
	run("alpha_menu");
	mouse.TakeKey(K_MOUSE3, true);
	run("beta_menu");
	engine.console.clear();
	mouse.TakeKey(K_MOUSE3, false);
	CHECK(engine.Has("alpha mouse3 false") && !engine.Has("beta mouse3"));
	button(K_ESCAPE);
	frame();

	// When they don't fit, the rest is in a list.
	engine.screen = { 300, 720, 10 };
	run("alpha_menu");
	CHECK(current() == "alpha");
	manager.SetKeys(false);
	CHECK(manager.MenuItems().size() == 1);
}

int main()
{
	TestManager();
	TestRemembering();
	TestVariables();
	TestDecimalComma();
	TestAll();
	TestConflicts();
	TestSandbox();
	TestApi();
	TestLabels();
	TestMemory();
	TestFiles();
	TestSpeedMeter();
	TestTankfird();
	TestStrafeGuide();
	TestStrafeGuideStats();
	TestHlinspect(0x138, 0x24); // WON.
	TestHlinspect(0x16c, 0x58); // Steam.
	TestHlinspect(0x160, 0x58); // A version with other offsets.
	TestHooks();
	TestFunctionHooks();
	TestNative();
	TestDemos();
	TestTogether();
	TestWatching();
	TestTimesInside();
	TestReload();
	TestHiding();
	TestUnloadInside();
	TestToggles();
	TestMouse();
	TestStillPointer();
	TestMenuExample();
	TestWindowTitle();
	TestPinnedMenus();
	TestMenuDrawing();
	TestCanvas();
	TestPluginsMenu();
	TestMenuBar();
	MeasureTime();
	std::cout << checks - failures << " of " << checks << " checks passed\n";
	return failures != 0;
}
// [Plugins] Added end.
