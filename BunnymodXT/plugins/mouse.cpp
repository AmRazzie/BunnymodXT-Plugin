// [Plugins] Added start: this whole file is new, it isn't in the original Bunnymod XT.
#include "../stdafx.hpp"

#include "mouse.hpp"

#include "hook_points.hpp"

namespace Plugins
{
	namespace
	{
		MouseReader* instance = nullptr; // The one that has hooked the function.

		cl_enginefunc_t* Client(IEngine& engine)
		{
			return static_cast<cl_enginefunc_t*>(engine.Interface("cl_enginefuncs"));
		}

		// Turns looking up and down with the mouse on for a moment.
		class MouseLook
		{
		public:
			explicit MouseLook(IEngine& engine)
			{
				if (const auto find = reinterpret_cast<Button* (__cdecl*)(const char*)>(engine.Symbol("client", "KB_Find")))
					button = find("in_mlook");
				if (button)
					old = std::exchange(button->state, button->state | 1);
			}
			~MouseLook()
			{
				if (button)
					button->state = old;
			}

		private:
			struct Button
			{
				int down[2], state;
			};
			Button* button = nullptr;
			int old = 0;
		};

		// The settings of the mouse for a moment, so that its movement can be found in the angles and in the movement of the
		// player. They turn so little that a fast mouse can't turn around or reach the limits for looking up and down.
		//
		// With +strafe, or without +mlook, the game walks with the mouse instead of turning. The settings for that are so
		// strong that it's easy to see in the movement, and then how far the mouse went.
		class MouseSettings
		{
		public:
			explicit MouseSettings(IEngine& engine)
				: yaw(engine, "m_yaw", TURN), pitch(engine, "m_pitch", TURN), side(engine, "m_side", STRENGTH), forward(engine, "m_forward", STRENGTH), strafe(engine, "lookstrafe", 0)
			{
			}

			void ReadTurn(const float* angles, float& x, float& y) const
			{
				x = yaw.value ? -std::remainder(angles[1], 360.0f) / TURN : 0;
				y = pitch.value ? angles[0] / TURN : 0;
			}

			// Returns false if the mouse didn't do this.
			bool ReadWalk(const usercmd_t& cmd, float& x, float& y) const
			{
				const auto moved = [](const Variable& variable, float movement) {
					return variable.value && std::abs(movement) > LEAST ? movement / STRENGTH : 0;
				};
				x = moved(side, cmd.sidemove);
				// In noclip, the mouse goes up and down instead.
				y = -moved(forward, cmd.forwardmove) - moved(forward, cmd.upmove);
				return x != 0 || y != 0;
			}

		private:
			static constexpr float TURN = 0.005f, STRENGTH = 10000000, LEAST = 100000;

			struct Variable
			{
				float* value;
				float old;

				Variable(IEngine& engine, const char* name, float changed)
					: value(engine.CVarNumber(name)), old(value ? *value : 0)
				{
					if (value)
						*value = changed;
				}
				~Variable()
				{
					if (value)
						*value = old;
				}
			};
			const Variable yaw, pitch, side, forward, strafe;
		};

		bool IsMouse(int code)
		{
			return code == K_MWHEELDOWN || code == K_MWHEELUP || (code >= K_MOUSE1 && code <= K_MOUSE5);
		}
	}

	bool StillPointer::Correct(int& x, int& y, double now)
	{
		constexpr double LONG_ENOUGH = 0.25;
		if (since < 0 || x != last_x || y != last_y) {
			last_x = x;
			last_y = y;
			since = now;
		} else if (now - since >= LONG_ENOUGH) {
			still_x = x;
			still_y = y;
		}
		x -= still_x;
		y -= still_y;
		return x || y;
	}

	MouseReader::MouseReader(IEngine& engine, FunctionHooks& hooks)
		: engine(engine)
		, hooks(hooks)
	{
	}

	MouseReader::~MouseReader()
	{
		Unhook();
	}

	bool MouseReader::Hook()
	{
		if (hooked)
			return true;
		instance = this;
		// The detours of plugins come first, because they can use the mouse for a camera and call this one for it.
		hooked = Client(engine) && hooks.Add(this, reinterpret_cast<void*>(engine.Symbol("client", "CL_CreateMove")),
			reinterpret_cast<void*>(&CL_CreateMove), reinterpret_cast<void**>(&next), true);
		return hooked;
	}

	void MouseReader::Unhook()
	{
		hooks.RemoveAll(this);
		hooked = false;
	}

	void MouseReader::Start()
	{
		source = Source::UNKNOWN;
		started = false;
		read_by_game = false;
	}

	void __cdecl MouseReader::CL_CreateMove(float frame_time, usercmd_s* cmd, int active)
	{
		if (!active || !cmd || !instance->wants()) {
			instance->next(frame_time, cmd, active);
			return;
		}
		instance->read_by_game = true;
		instance->Read(frame_time, cmd);
	}

	bool MouseReader::Read(float frame_time, usercmd_s* cmd)
	{
		const auto client = Client(engine);
		float player[3], turned[3] = {}, x = 0, y = 0, walked_x = 0, walked_y = 0;
		client->GetViewAngles(player);
		client->SetViewAngles(turned);
		bool walked;
		{
			const MouseLook look(engine);
			const MouseSettings settings(engine);
			next(frame_time, cmd, 1);
			client->GetViewAngles(turned);
			settings.ReadTurn(turned, x, y);
			walked = settings.ReadWalk(*cmd, walked_x, walked_y);
		}
		if (walked) {
			// The mouse doesn't move anymore, so this is only the player's keys.
			usercmd_t keys = {};
			next(0, &keys, 1);
			cmd->forwardmove = keys.forwardmove;
			cmd->sidemove = keys.sidemove;
			cmd->upmove = keys.upmove;
		}
		client->SetViewAngles(player);
		for (int i = 0; i < 3; ++i)
			cmd->viewangles[i] = player[i];

		const auto sensitivity = engine.CVarNumber("sensitivity");
		if (!sensitivity || *sensitivity == 0)
			return false;
		x = (x + walked_x) / *sensitivity;
		y = (y + walked_y) / *sensitivity;

		constexpr float LEAST = 0.1f; // Less isn't from the mouse.
		if (!(std::hypot(x, y) > LEAST))
			return false;
		on_move(x, y);
		return true;
	}

	void MouseReader::Frame()
	{
		const auto client = Client(engine);
		if (!client || !wants() || !Hook()) {
			started = false;
			return;
		}
		// If the game has already asked for the movement, the mouse was read there.
		if (std::exchange(read_by_game, false) || !engine.PlayingDemo()) {
			started = false;
			return;
		}

		usercmd_t unused = {};
		const bool moved = Read(0, &unused);
		if (moved && source == Source::UNKNOWN)
			source = Source::GAME;
		// Some versions of the game don't use the mouse in demos.
		int x = 0, y = 0;
		if (source == Source::GAME || !engine.MovePointer(client->GetWindowCenterX(), client->GetWindowCenterY(), x, y)) {
			started = false;
			return;
		}
		// The first time only puts the pointer in the middle.
		if (!std::exchange(started, true)) {
			still = {};
			return;
		}
		const std::chrono::duration<double> now = std::chrono::steady_clock::now().time_since_epoch();
		if (!still.Correct(x, y, now.count()))
			return;
		source = Source::SYSTEM;
		on_move(static_cast<float>(x), static_cast<float>(y));
	}

	Mouse::Mouse(IEngine& engine, FunctionHooks& hooks)
		: engine(engine)
		, reader(engine, hooks)
	{
		reader.wants = [this] { return owner && Problem(*owner).empty() && !ConsoleOpen(); };
		reader.on_move = [this](float right, float down) {
			const auto screen = this->engine.Screen();
			x = std::max(std::min(x + right * speed, screen.width - 1.0f), 0.0f);
			y = std::max(std::min(y + down * speed, screen.height - 1.0f), 0.0f);
		};
	}

	std::string Mouse::Problem(const Plugin& plugin) const
	{
		if (!plugin.built_in && keys_off())
			return "the keybinds of all plugins are off, turn them on with bxt_plugins_keys 1";
		if (plugin.hud_hidden)
			return "the plugin is hidden, show it with bxt_plugins_hud " + plugin.info.name + " 1 or bxt_plugins_hud all 1";
		if (engine.MapName().empty())
			return "no level is loaded";
		return "";
	}

	bool Mouse::ConsoleOpen() const
	{
		const auto client = Client(engine);
		return client && client->Con_IsVisible && client->Con_IsVisible();
	}

	std::string Mouse::Name(const Plugin* plugin)
	{
		return !plugin ? "nobody" : plugin->built_in ? "the Plugins menu" : plugin->info.name;
	}

	void Mouse::Log(const std::string& what)
	{
		const auto developer = engine.CVarNumber("developer");
		// Some plugins ask again every frame, so the same line isn't printed twice in a row.
		if (!developer || *developer == 0 || what == last_log)
			return;
		last_log = what;
		engine.Print("[menus] " + what + "\n");
	}

	bool Mouse::Show(const Plugin& plugin, float new_speed, std::string& error)
	{
		error = Problem(plugin);
		if (error.empty() && !reader.Hook())
			error = "the mouse can't be read in this version of the game";
		if (!error.empty() || (owner && owner != &plugin && may_take && !may_take(plugin, *owner, error))) {
			Log("pointer refused to " + Name(&plugin) + ": " + error);
			return false;
		}

		speed = new_speed;
		lost.erase(std::remove(lost.begin(), lost.end(), &plugin), lost.end());
		if (owner == &plugin)
			return true;
		Log("pointer to " + Name(&plugin) + ", taken from " + Name(owner));
		if (owner)
			Lose();
		owner = &plugin;
		if (std::exchange(keep_place, {}) < std::chrono::steady_clock::now()) {
			const auto screen = engine.Screen();
			x = screen.width / 2.0f;
			y = screen.height / 2.0f;
		}
		reader.Start();
		return true;
	}

	void Mouse::Hide(const Plugin& plugin)
	{
		if (owner == &plugin) {
			Log(Name(owner) + " gives the pointer back");
			owner = nullptr;
		}
	}

	void Mouse::Lose()
	{
		Log(Name(owner) + " loses the pointer");
		lost.push_back(owner);
		owner = nullptr;
	}

	void Mouse::Close(const Plugin& plugin)
	{
		Log(Name(&plugin) + " is asked to close its menu");
		Hide(plugin);
		Stay(plugin);
		lost.push_back(&plugin);
	}

	void Mouse::Stay(const Plugin& plugin)
	{
		lost.erase(std::remove(lost.begin(), lost.end(), &plugin), lost.end());
	}

	void Mouse::KeepPlace()
	{
		keep_place = std::chrono::steady_clock::now() + std::chrono::seconds(1);
	}

	bool Mouse::Place(int& out_x, int& out_y) const
	{
		if (!owner)
			return false;
		out_x = static_cast<int>(x);
		out_y = static_cast<int>(y);
		return true;
	}

	void Mouse::Forget(const Plugin& plugin)
	{
		Hide(plugin);
		lost.erase(std::remove(lost.begin(), lost.end(), &plugin), lost.end());
		for (auto it = told.begin(); it != told.end();)
			it = it->second == &plugin ? told.erase(it) : std::next(it);
	}

	bool Mouse::Position(const Plugin& plugin, int& out_x, int& out_y) const
	{
		if (owner != &plugin)
			return false;
		out_x = static_cast<int>(x);
		out_y = static_cast<int>(y);
		return true;
	}

	void Mouse::TellKey(const Plugin* plugin, Key& key)
	{
		const auto outer = std::exchange(current, &key);
		tell(plugin, Event::KEY, KeyName(key.code).c_str());
		current = outer;
	}

	bool Mouse::TakeKey(int code, bool down)
	{
		const auto now = std::chrono::steady_clock::now();
		if (!down) {
			// If the key was already down before the pointer came, the game has to know that it's up.
			const bool was_kept = kept.erase(code) != 0;
			const bool was_in_game = in_game.erase(code) != 0;
			const auto pressed = told.find(code);
			if (pressed != told.end()) {
				const auto plugin = pressed->second;
				told.erase(pressed);
				Key key{ code, false, false };
				TellKey(plugin, key);
			}
			return was_kept && !was_in_game;
		}

		if (owner && !Problem(*owner).empty())
			Lose();
		if (!owner || code == '`' || code == '~' || ConsoleOpen()) {
			// The system repeats keys that are held down. If one of them closed the menu, the repeated one would open the game's
			// menu, or the same menu again. The time is there because the game can miss that a key is up while a level loads.
			constexpr std::chrono::seconds LONGEST_REPEAT(1);
			const auto before = kept.find(code);
			if (before != kept.end() && !IsMouse(code) && now - before->second < LONGEST_REPEAT) {
				before->second = now;
				return true;
			}
			kept.erase(code);
			in_game.insert(code);
			return false;
		}
		// The same for the keys that were already down for the game. The mouse buttons never repeat.
		if (!IsMouse(code) && in_game.count(code))
			return false;

		if (IsMouse(code) && intercept && intercept(code)) {
			kept[code] = now;
			return true;
		}

		const auto had = owner;
		told[code] = had;
		Key key{ code, true, false };
		TellKey(had, key);
		if (code == K_ESCAPE && !key.kept && owner == had && owner)
			Lose();
		if (key.kept || code == K_ESCAPE || IsMouse(code)) {
			kept[code] = now;
			return true;
		}
		in_game.insert(code);
		return false;
	}

	void Mouse::Frame()
	{
		if (owner && !Problem(*owner).empty())
			Lose();
		// They can show the pointer again, and then another one loses it.
		for (const auto plugin : std::exchange(lost, {}))
			tell(plugin, Event::MOUSE_LOST, "");
		reader.Frame();
	}

	void Mouse::Draw(int size_percent)
	{
		if (!owner || owner->hud_hidden || ConsoleOpen())
			return;

		// The black edge and the white inside of an arrow, for each line from the top.
		static constexpr int LINES = 16;
		static constexpr struct { int edge, inside; } widths[LINES] = {
			{ 1, 0 }, { 2, 0 }, { 3, 1 }, { 4, 2 }, { 5, 3 }, { 6, 4 }, { 7, 5 }, { 8, 6 }, { 9, 7 }, { 10, 8 }, { 11, 6 }, { 7, 5 },
			{ 6, 3 }, { 4, 2 }, { 3, 1 }, { 2, 0 },
		};
		const float size = std::max(1, engine.Screen().height / 720) * size_percent / 100.0f;
		// The edges of the boxes are rounded, so that there are no gaps between them.
		const auto at = [size](int units) { return static_cast<int>(std::lround(units * size)); };
		const int left = static_cast<int>(x), top = static_cast<int>(y);
		for (int i = 0; i < LINES; ++i) {
			const int y = top + at(i), height = std::max(at(i + 1) - at(i), 1);
			engine.FillBox(left, y, std::max(at(widths[i].edge), 1), height, { 0, 0, 0, 1 });
			if (widths[i].inside)
				engine.FillBox(left + at(1), y, std::max(at(1 + widths[i].inside) - at(1), 1), height, { 1, 1, 1, 1 });
		}
	}

	void Mouse::OnEngineUnload()
	{
		reader.Unhook();
		owner = nullptr;
		lost.clear();
		kept.clear();
		in_game.clear();
		told.clear();
	}

	std::string KeyName(int code)
	{
		static const std::unordered_map<int, std::string> names = {
			{ K_TAB, "tab" }, { K_ENTER, "enter" }, { K_ESCAPE, "escape" }, { K_SPACE, "space" }, { K_BACKSPACE, "backspace" },
			{ K_UPARROW, "uparrow" }, { K_DOWNARROW, "downarrow" }, { K_LEFTARROW, "leftarrow" }, { K_RIGHTARROW, "rightarrow" },
			{ K_ALT, "alt" }, { K_CTRL, "ctrl" }, { K_SHIFT, "shift" }, { K_INS, "ins" }, { K_DEL, "del" }, { K_PGDN, "pgdn" },
			{ K_PGUP, "pgup" }, { K_HOME, "home" }, { K_END, "end" }, { K_KP_HOME, "kp_home" }, { K_KP_UPARROW, "kp_uparrow" },
			{ K_KP_PGUP, "kp_pgup" }, { K_KP_LEFTARROW, "kp_leftarrow" }, { K_KP_5, "kp_5" }, { K_KP_RIGHTARROW, "kp_rightarrow" },
			{ K_KP_END, "kp_end" }, { K_KP_DOWNARROW, "kp_downarrow" }, { K_KP_PGDN, "kp_pgdn" }, { K_KP_ENTER, "kp_enter" },
			{ K_KP_INS, "kp_ins" }, { K_KP_DEL, "kp_del" }, { K_KP_SLASH, "kp_slash" }, { K_KP_MINUS, "kp_minus" },
			{ K_KP_PLUS, "kp_plus" }, { K_KP_MUL, "kp_mul" }, { K_CAPSLOCK, "capslock" }, { K_WIN, "win" },
			{ K_MWHEELDOWN, "mwheeldown" }, { K_MWHEELUP, "mwheelup" }, { K_PAUSE, "pause" }, { ';', "semicolon" },
		};
		const auto it = names.find(code);
		if (it != names.end())
			return it->second;
		const std::tuple<const char*, int, int> numbered[] = {
			{ "f", K_F1, K_F12 }, { "mouse", K_MOUSE1, K_MOUSE5 }, { "joy", K_JOY1, K_JOY4 }, { "aux", K_AUX1, K_AUX32 },
		};
		for (const auto& [name, first, last] : numbered)
			if (code >= first && code <= last)
				return name + std::to_string(code - first + 1);
		if (code > ' ' && code < K_BACKSPACE)
			return std::string(1, static_cast<char>(std::tolower(code)));
		return "key" + std::to_string(code);
	}
}
// [Plugins] Added end.
