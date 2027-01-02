// [Plugins] Added start: this whole file is new, it isn't in the original Bunnymod XT.
#pragma once

#include <cstdint>
#include <filesystem>
#include <functional>
#include <string>
#include <vector>

#include "engine.hpp"

namespace Plugins
{
	class Manager;

	// For both scripts and native plugins. Increase it when adding something to either.
	constexpr int API_VERSION = 14;

	enum class Event
	{
		HUD,    // Drawing the HUD.
		WORLD,  // Drawing the transparent part of the world.
		FRAME,  // Every client frame.
		MAP,    // The server has loaded a map. The text is its name.
		TIMER,  // The BXT timer has changed. The text is "start", "stop" or "reset".
		STUCK,  // The player is stuck during the player movement.
		UNLOAD, // The plugin is about to be unloaded.
		PLUGIN_LOAD,   // Another plugin has been loaded. The text is its name.
		PLUGIN_UNLOAD, // Another plugin is about to be unloaded. The text is its name.
		DEMO_RECORD, // Recording a demo has started, or goes on in another level.
		DEMO_PLAY,   // A demo has started to play, or goes on in another level.
		DEMO_STOP,   // Recording or playing has ended.
		DEMO_DATA,   // The playing demo has data from this plugin, see Manager::DemoBlock().
		LABELS,      // Drawing texts that belong to places in the level, after HUD and for every other view.
		KEY,         // A key or mouse button while the plugin shows the pointer. The text is its name, see Mouse::CurrentKey().
		MOUSE_LOST,  // The pointer was taken away from the plugin.
		COUNT
	};

	// Returns Event::COUNT if there's no such event.
	Event EventByName(const std::string& name);

	enum class Type
	{
		SCRIPT,
		NATIVE,
	};

	// What's known about a plugin from its folder, without loading it.
	struct Info
	{
		std::string name; // Folder name.
		std::filesystem::path folder;
		std::filesystem::path entry;
		Type type = Type::SCRIPT;
		std::string version;
		std::string author;
		std::string description;
		std::string menu; // The command that opens its menu, if it has one.
		std::string title; // The name on the bar above menus, if the folder's name isn't good enough.
		int api = 0; // The version of the API that plugin.json asks for.
		std::string error; // Why it can't be loaded.
	};

	class Plugin
	{
	public:
		Plugin(Manager& manager, Info info);
		virtual ~Plugin() = default;

		// These return false if the plugin has failed, with the reason in error.
		virtual bool Load(std::string& error) = 0;
		virtual bool OnEvent(Event event, const char* text, std::string& error) = 0;
		virtual bool OnCommand(int handler, const std::vector<std::string>& args, std::string& error) = 0;

		// Called after the last event, when nothing should call the plugin anymore. Returns whether some of its code can
		// still be running, and then it can't be deleted yet.
		virtual bool Stop() { return false; }

		IEngine& Engine() const;

		const Info info;
		// Of all files loaded by the plugin.
		uint64_t hash;
		// Nothing that the plugin draws is shown. Set by the manager.
		bool hud_hidden = false;
		// The plugin has hidden its pinned menus for now, see MenuPins::Visible().
		bool pins_hidden = false;
		// It's the plugin system's own menu, which always works.
		bool built_in = false;

		// For the menu of the whole plugin, not what's pinned: whether it's open, and whether the plugin tells at all.
		bool menu_is_open = false;
		bool says_menu = false;
		// Whether it tells when its menu opens. Older plugins don't.
		bool TellsMenu() const { return says_menu || info.api >= 12; }

	protected:
		void AddToHash(const std::string& contents);

		Manager& manager;
	};

	// While this exists, numbers have a decimal point on this thread, also when the computer uses a comma.
	// Convert() in SPTLib switches the whole library to the computer's language for a moment. When two threads do that
	// at once, it can stay that way, and then "0.01" isn't a number anymore.
	class DecimalPoint
	{
	public:
		DecimalPoint();
		~DecimalPoint();
		DecimalPoint(const DecimalPoint&) = delete;
		DecimalPoint& operator=(const DecimalPoint&) = delete;

	private:
		void* previous = nullptr;
	};

	std::string Lower(std::string s);
	bool ReadFile(const std::filesystem::path& path, std::string& contents);
	// Pattern is hexadecimal bytes separated by spaces, with ?? for any byte. Returns 0 if it's not found.
	// Returns false if the pattern is malformed.
	bool FindPattern(IEngine& engine, const std::string& module, const std::string& pattern, uintptr_t& address);
}
// [Plugins] Added end.
