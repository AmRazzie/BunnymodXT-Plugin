// [Plugins] Added start: this whole file is new, it isn't in the original Bunnymod XT.
#pragma once

#include <chrono>
#include <filesystem>
#include <functional>
#include <map>
#include <memory>
#include <optional>
#include <set>
#include <string>
#include <unordered_map>
#include <vector>

#include "demo_data.hpp"
#include "hidden_commands.hpp"
#include "hook_points.hpp"
#include "menu_pins.hpp"
#include "menu_tools.hpp"
#include "menu_window.hpp"
#include "mouse.hpp"
#include "plugin.hpp"

namespace Plugins
{
	class PluginsMenu;
	class MenuBar;

	// Finds plugins in the folder, loads and unloads them and passes events and commands to them.
	// Everything happens on the game's main thread.
	class Manager
	{
	public:
		Manager(IEngine& engine, std::filesystem::path folder);
		~Manager();

		// Turns the plugins on if they were on when the game was closed. Does nothing after the first call.
		void Restore();
		// Turning the plugins on loads the plugins that the player has loaded before with Load(). New ones in the
		// folder aren't loaded. Turning them off unloads everything. Both are remembered for the next time the game is started.
		void SetEnabled(bool enable);
		bool IsEnabled() const { return enabled; }

		// In the four functions below the name can also be "all".
		// Loads a plugin, or reloads it if it's already loaded.
		bool Load(const std::string& name);
		// The plugin stays unloaded, also after restarting the game, until it's loaded with Load().
		bool Unload(const std::string& name);
		// Unloads a plugin, and asks the player whether to load it again. Its files can be replaced before the answer.
		void Reload(const std::string& name);
		// Sets all variables of the plugin to their default values.
		void Reset(const std::string& name);
		void PrintList();
		// Shows what plugin.json says about the plugin, and its error.
		void PrintInfo(const std::string& name);

		// Hides a command or a variable from the console's suggestions, also after restarting the game. It still works.
		// In the name * is any text.
		void Hide(const std::string& name);
		// The name can also be "all".
		void Unhide(const std::string& name);
		void PrintHidden();

		// Shows or hides everything that one plugin draws, or without a value changes it to the other one. The plugin keeps
		// running. With the name "all", everything is hidden until "all" is shown again, and then the plugins that were
		// hidden by their own name stay hidden. Remembered after restarting the game, like the keybinds below.
		void SetHud(const std::string& name, std::optional<bool> show);
		// Turns the keybinds of all plugins on or off.
		void SetKeys(std::optional<bool> on);
		// Reminds of what is off for all plugins. Prints nothing if everything is on.
		void PrintToggles();
		void PrintHiddenHuds();
		bool KeysOff() const { return keys_off; }
		// The name can also be "all".
		bool HudHidden(const std::string& name) const;
		// What's left of the commands of a key without the ones that belong to plugins.
		std::string WithoutPlugins(const std::string& commands) const { return WithoutPlugins(commands, 0); }
		// For the plugins that get all keys while the keybinds are off, by the owner of their detours.
		void AlwaysGetKeys(const void* owner) { always_get_keys.insert(owner); }
		void ForgetKeys(const void* owner) { always_get_keys.erase(owner); }
		bool AlwaysGetsKeys(const void* owner) const { return always_get_keys.count(owner) != 0; }
		bool AnyLoaded() const { return !entries.empty(); }

		void Dispatch(Event event, const char* text = "");
		// Sends LABELS, unless an event is running.
		void DrawLabels();
		// The first argument is the command name.
		void OnCommand(const std::vector<std::string>& args);

		// The game has started its client library, maybe after loading it again.
		void OnClientInit() { demo_data.OnClientInit(); mouse.OnClientInit(); }
		// A demo has started, or the one that is recorded or played goes on in another level. The plugins are told about it
		// at the next frame, or before the first data from the demo.
		void OnDemoStart();

		// Forgets the commands, for when the engine with everything registered in it goes away.
		void OnEngineUnload();

		// Used by the plugins.
		// Names of commands and variables belong to one loaded plugin at a time. If another plugin wants one, it isn't
		// loaded, and the player chooses which of the two to disable. These return false or null with the reason in
		// error.
		bool AddCommand(Plugin& plugin, const std::string& name, int handler, std::string& error);
		CVar* AddCVar(Plugin& plugin, const std::string& name, const std::string& default_value, std::string& error);
		IEngine& Engine() const { return engine; }
		FunctionHooks& Hooks() { return hooks; }
		// The pointer and the keys for the menus of plugins.
		Mouse& GetMouse() { return mouse; }
		MenuTools& GetMenuTools() { return menu_tools; }

		// For the menu of the plugin system.
		PluginsMenu& GetMenu() { return *menu; }

		// A plugin tells that its menu opens or closes. Only one is open at a time, so opening one closes the others.
		// Returns false if it can't be open now.
		bool MenuOpen(Plugin& plugin, bool open);
		// Closes the menu of this plugin, like the cross of its window does.
		void CloseMenu(const Plugin& plugin);
		MenuWindows& GetMenuWindows() { return *menu_windows; }
		MenuPins& GetMenuPins() { return *menu_pins; }
		// Puts all menus back where menus start, also the pinned ones. Sizes and what is pinned stay.
		void ResetMenuPlaces();
		// Closes all menus but this one's, which can be null.
		void CloseMenus(const Plugin* keep);
		// The plugin whose menu is open, or null.
		const Plugin* CurrentMenu() const;
		struct MenuItem
		{
			const Plugin* plugin;
			std::string command, title;
		};
		// The menus that the player can switch between, the one of the plugin system first.
		std::vector<MenuItem> MenuItems() const;
		// The menu of the plugin system, the bar above menus and the pointer, above everything that plugins draw.
		void DrawOverlay();
		struct Listed
		{
			Info info;
			bool on; // The player wants it to be loaded.
			bool loaded;
			std::string error; // Why it can't be loaded.
		};
		// All plugins in the folder, by name.
		std::vector<Listed> List() const;
		struct Setting
		{
			std::string name;
			CVar* cvar;
			std::string default_value;
		};
		// The variables of a loaded plugin.
		std::vector<Setting> Settings(const std::string& name) const;
		// Changes when List() can be different from before.
		int Changes() const { return changes; }
		// Functions that a native plugin offers to the others until it's unloaded. Returns false if the name is taken.
		bool Offer(const Plugin& plugin, const std::string& name, int version, const void* functions);
		// Returns null if nothing with this name is offered, or its version is older.
		const void* Request(const std::string& name, int min_version) const;

		// Saves data in the demo that is being recorded. Returns false if there's none, or if the plugin hasn't got the
		// event for it yet. The size is at most DemoData::MAX_SIZE.
		bool WriteDemo(const Plugin& plugin, const void* data, size_t size);
		// The data for Event::DEMO_DATA, and null at other times.
		const std::string* DemoBlock() const { return demo_block; }

		// Prints a text that comes from the plugin itself.
		void PrintFrom(const Plugin& plugin, const std::string& text);
		// The plugin that is in PrintFrom() now, or null.
		const Plugin* Printing() const { return printing; }

		// Seconds that a plugin has used in each kind of call since measuring was turned on.
		struct Times
		{
			double hud = 0, world = 0, frame = 0, other_events = 0, commands = 0;
		};
		// Measures while at least one plugin wants it.
		void Measure(const Plugin& plugin, bool on);
		// Returns null if there are fewer plugins.
		const Plugin* GetTimes(size_t index, Times& out) const;

		struct Loaded
		{
			std::string name;
			std::string version;
			uint64_t hash;
		};
		std::vector<Loaded> GetLoaded() const;

		// Called after a plugin is loaded or unloaded.
		std::function<void(const Loaded& plugin, bool loaded)> on_change;

	private:
		bool MenuUsable(const Plugin& plugin) const;

		struct Entry
		{
			std::unique_ptr<Plugin> plugin;
			bool loaded = false; // Whether it has finished loading.
			bool failed = false;

			struct Variable
			{
				CVar* cvar;
				std::string default_value;
			};
			std::map<std::string, Variable> variables; // By name.
			std::map<std::string, std::string> saved; // Changed values from the plugin's settings file, by name.
			bool save_failed = false;
			Times times;
			Event demo = Event::DEMO_STOP; // What the plugin was last told about demos.
			bool demo_start = false; // It has to be told again.
		};
		// While this exists, the time goes to the plugin, except for what is measured inside of this for another one.
		class Timer
		{
		public:
			Timer(Manager& manager, double& seconds);
			~Timer();
			Timer(const Timer&) = delete;
			Timer& operator=(const Timer&) = delete;

		private:
			Manager& manager;
			double& seconds;
			const bool on;
			double outer_inside = 0;
			std::chrono::steady_clock::time_point start;
		};
		struct Command
		{
			Plugin* plugin = nullptr; // Null after the plugin is unloaded.
			int handler = 0;
		};
		struct Offered
		{
			const Plugin* plugin;
			int version;
			const void* functions;
		};
		struct Conflict
		{
			std::string plugin; // The one that couldn't be loaded.
			std::string other; // The loaded one.
			std::string name; // What both of them use.
		};

		std::vector<Info> Scan() const;
		Info ReadInfo(const std::filesystem::path& folder) const;
		bool Load(const Info& info);
		void LoadAll();
		void LoadEverything();
		void UnloadEverything();
		// Unloads the plugin if it's loaded, without remembering it.
		bool Remove(const std::string& name);
		void UnloadEntry(Entry& entry);
		// Tells the other plugins that this one was loaded or is about to be unloaded. Plugins that fail because of it
		// stay in the list until the next Sweep().
		void TellOthers(const Entry& entry, Event event);
		// Only for one plugin. If it fails, it stays in the list until the next Sweep().
		void Tell(Entry& entry, Event event, const char* text = "");
		// Tells the plugins what has happened with demos.
		void UpdateDemo();
		void OnDemoData(const std::string& plugin, const std::string& data);
		void Fail(Entry& entry, const std::string& error);
		bool Claim(Plugin& plugin, const std::string& name, std::string& error);
		// Loads the plugins that were waiting for a plugin which isn't loaded anymore, and asks about the rest.
		void ResolveConflicts();
		void PrintConflict();
		void Choose(int number);
		void AskToLoad();
		void AnswerToLoad(bool load);
		// Deletes the plugins in stopped if none of their code can be running anymore, and then loads the plugins that
		// waited for it. Called at every frame.
		void DeleteStopped();
		// Whether the plugin is loaded, or the reason why it isn't.
		std::string State(const Info& info);
		// Finds out if hidden names are from plugins, from Bunnymod XT or from the game.
		void GroupHidden();
		bool WillLoad(const std::string& name) const;
		std::string WithoutPlugins(const std::string& commands, int depth) const;
		bool EnabledNextTime() const { return enabled || (!restored && enable_at_start); }
		// Unloads the failed plugins once none of their code is running.
		void Sweep();
		void SweepAndResolve();
		void SweepAndResolveFailed(); // Does nothing if no plugin has failed.
		Entry* Find(const std::string& name);
		void UnloadAll();
		void Print(const std::string& text);
		// Every plugin has a file in its folder with the variables that aren't at their default values.
		void ReadVariables(Entry& entry);
		void SaveVariables(Entry& entry);
		void ReadSettings();
		void SaveSettings(bool enable_next_time);

		IEngine& engine;
		const std::filesystem::path folder;
		bool enabled = false;
		bool restored = false;
		bool enable_at_start = false; // Whether Restore() turns the plugins on.
		// Lowercase names of the plugins that the player has loaded and not unloaded. They are loaded when the plugins are
		// turned on. The ones with errors stay here too, so that they work again after they are fixed.
		std::set<std::string> remembered;
		bool converted = false; // The list was made from the settings of an older version, and isn't saved yet.
		int depth = 0; // How many calls into plugins are running.
		std::set<const Plugin*> measuring; // The plugins that want the times.
		double measured_inside = 0; // Seconds of the timers that have ended inside of the current one.
		const Plugin* printing = nullptr;
		FunctionHooks hooks; // Plugins remove their hooks when they are stopped or destroyed, so this is before them.
		HiddenCommands hidden;
		std::set<std::string> hidden_huds; // Lowercase names of plugins, and "all".
		bool keys_off = false;
		const Plugin* opening = nullptr; // Runs the command of its menu now.
		std::set<const void*> always_get_keys;
		DemoData demo_data;
		Mouse mouse;
		MenuTools menu_tools;
		std::unique_ptr<PluginsMenu> menu;
		std::unique_ptr<MenuBar> menu_bar;
		std::unique_ptr<MenuWindows> menu_windows;
		std::unique_ptr<MenuPins> menu_pins;
		int changes = 0;
		const std::string* demo_block = nullptr;
		std::map<std::string, Offered> offered; // By name.
		std::vector<std::unique_ptr<Entry>> entries;
		// Unloaded native plugins, which stay in memory for a moment. A plugin can have a detour around the function that
		// runs the console commands, so the command that unloads it can be running inside of its own code. The game has to
		// return from there before the library goes away. Another thread can also be in one of its detours.
		std::vector<std::unique_ptr<Plugin>> stopped;
		int stopped_frames = 0; // How many frames have started after the last plugin was stopped.
		std::chrono::steady_clock::time_point stopped_time;
		// What to load after that. The same library can't be loaded again before it's gone, because Windows would only
		// return the old one, with its old state.
		bool load_all_later = false;
		std::vector<std::string> load_later; // Lowercase names.
		std::unordered_map<std::string, Command> commands; // By lowercase name.
		std::unordered_map<std::string, Plugin*> names; // Lowercase names of the commands and variables in use.
		// Which plugin the value of a variable comes from, by lowercase name. Variables stay in the engine with their
		// values after the plugin is unloaded.
		std::unordered_map<std::string, std::string> value_owners;
		std::chrono::steady_clock::time_point last_save;
		std::unique_ptr<Conflict> new_conflict; // From the plugin that is running now.
		std::vector<Conflict> conflicts; // The player is asked about the first one.
		bool choices_registered = false;
		// The plugins that Reload() has unloaded, while it waits for the answer.
		std::vector<std::string> asked;
		bool answers_registered = false;
		std::map<std::string, std::string> errors; // By plugin name, for the list.
	};
}
// [Plugins] Added end.
