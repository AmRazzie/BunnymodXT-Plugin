// [Plugins] Added start: this whole file is new, it isn't in the original Bunnymod XT.
#pragma once

#include <chrono>
#include <functional>
#include <map>
#include <set>
#include <string>
#include <vector>

#include "plugin.hpp"

struct usercmd_s;

namespace Plugins
{
	class FunctionHooks;

	// The pointer sometimes moves without the mouse, because the game puts it in a slightly different place than the
	// plugin system. That looks like the same movement in every frame, so this finds it and takes it away.
	class StillPointer
	{
	public:
		// Returns false if the mouse didn't move. The time is in seconds.
		bool Correct(int& x, int& y, double now);

	private:
		int still_x = 0, still_y = 0;
		int last_x = 0, last_y = 0;
		double since = -1;
	};

	// Finds out how far the mouse moves while it's not for the game.
	//
	// Every version of the game reads the mouse in its own way, so this lets the game do it. The client library turns
	// the player in CL_CreateMove(). For that moment the player looks straight ahead, and the new angles tell how far the
	// mouse went. The player's own angles don't change.
	class MouseReader
	{
	public:
		MouseReader(IEngine& engine, FunctionHooks& hooks);
		~MouseReader();
		MouseReader(const MouseReader&) = delete;
		MouseReader& operator=(const MouseReader&) = delete;

		// Hooks the game's function if it isn't yet. Returns false if that doesn't work.
		bool Hook();
		// The client library may have been loaded again, so the function has to be hooked again.
		void Unhook();
		// The mouse starts to be used.
		void Start();
		// Called at every frame. Not every version of the game asks for the player's movement while a demo plays.
		void Frame();

		std::function<bool()> wants; // Whether the mouse is not for the game now.
		std::function<void(float right, float down)> on_move; // In steps of the mouse, without the sensitivity.

	private:
		static void __cdecl CL_CreateMove(float frame_time, usercmd_s* cmd, int active);
		// Returns whether the mouse moved.
		bool Read(float frame_time, usercmd_s* cmd);

		IEngine& engine;
		FunctionHooks& hooks;
		bool hooked = false;
		void (__cdecl* next)(float, usercmd_s*, int) = nullptr;
		bool read_by_game = false; // Since the last frame.
		// Who reads the mouse in demos.
		enum class Source { UNKNOWN, GAME, SYSTEM } source = Source::UNKNOWN;
		bool started = false; // The system's pointer was put in the middle.
		StillPointer still;
	};

	// The mouse pointer for the menus of plugins. One plugin at a time can show it, and gets the keys meanwhile. The game
	// only gets the ones that the plugin doesn't want.
	class Mouse
	{
	public:
		Mouse(IEngine& engine, FunctionHooks& hooks);

		// Takes the pointer away from another plugin. Returns false with the reason if it can't be shown.
		bool Show(const Plugin& plugin, float speed, std::string& error);
		void Hide(const Plugin& plugin);
		// Returns false if this plugin doesn't show the pointer.
		bool Position(const Plugin& plugin, int& x, int& y) const;
		// Takes the pointer away from this plugin, if it has it, and it gets Event::MOUSE_LOST at the next frame.
		void Close(const Plugin& plugin);
		// Forgets that it was going to get that event, because its menu is open again.
		void Stay(const Plugin& plugin);
		// The next plugin that shows the pointer gets it where it is now.
		void KeepPlace();
		const Plugin* Owner() const { return owner; }
		// Whether this key is down and not for the game.
		bool Held(int code) const { return kept.count(code) != 0; }
		// Where the pointer is, also for the bar above menus. Returns false if there's none.
		bool Place(int& x, int& y) const;
		// The plugin is unloaded.
		void Forget(const Plugin& plugin);

		struct Key
		{
			int code;
			bool down;
			bool kept; // The game doesn't get it.
		};
		// The key for Event::KEY, and null at other times.
		Key* CurrentKey() { return current; }
		// Has to get all keys, also when there's no pointer. Returns true if the game shouldn't get this one.
		bool TakeKey(int code, bool down);

		void Frame();
		// The size is in percent of the one that fits the window.
		void Draw(int size_percent);
		void OnClientInit() { reader.Unhook(); }
		void OnEngineUnload();

		// The plugin may already be unloaded for Event::MOUSE_LOST.
		std::function<void(const Plugin* plugin, Event event, const char* text)> tell;
		std::function<bool()> keys_off;
		// Whether the first one can take the pointer from the other one.
		std::function<bool(const Plugin& plugin, const Plugin& owner, std::string& error)> may_take;
		// A mouse button or the wheel before the owner gets it. Returns true if it's used up.
		std::function<bool(int code)> intercept;

	private:
		// Why the plugin can't have the pointer now, or an empty text.
		std::string Problem(const Plugin& plugin) const;
		bool ConsoleOpen() const;
	public:
		// Prints what happens to the pointer and the menus, while developer is on. It helps to find problems between
		// plugins.
		void Log(const std::string& what);
		static std::string Name(const Plugin* plugin);
	private:
		// The plugin gets Event::MOUSE_LOST at the next frame.
		void Lose();
		void TellKey(const Plugin* plugin, Key& key);

		IEngine& engine;
		MouseReader reader;
		const Plugin* owner = nullptr; // The one that shows the pointer.
		float x = 0, y = 0, speed = 1;
		std::vector<const Plugin*> lost;
		std::chrono::steady_clock::time_point keep_place = {}; // Until when.
		Key* current = nullptr;
		std::string last_log;
		std::map<int, std::chrono::steady_clock::time_point> kept; // The keys that are down and not for the game, with their last press.
		std::set<int> in_game; // The keys that are down for the game.
		// The keys that are down for a plugin, with the one that got the press. It also gets the release, also if it has given
		// the pointer back since then.
		std::map<int, const Plugin*> told;
	};

	// How fast the pointer can be, with 1 as normal.
	constexpr float MIN_MOUSE_SPEED = 0.05f, MAX_MOUSE_SPEED = 20;

	// The same names as in the command bind, in lowercase, such as "a", "mouse1", "mwheelup" or "escape".
	std::string KeyName(int code);
}
// [Plugins] Added end.
