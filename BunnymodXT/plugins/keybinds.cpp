// [Plugins] Added start: this whole file is new, it isn't in the original Bunnymod XT.
#include "../stdafx.hpp"

#include "keybinds.hpp"

#include "hook_points.hpp"
#include "manager.hpp"
#include "plugins_menu.hpp"

namespace Plugins
{
	namespace
	{
		Manager* manager = nullptr;
		IEngine* engine = nullptr;

		// All keys come through these two functions, and a key can also have a command of a plugin, which
		// the engine puts in the queue with Cbuf_AddText() in the middle of Key_Event().
		void (__cdecl* next_Cbuf_AddText)(const char*);
		int current_key = -1;

		// The key can also be the one that runs what the player has typed in the console.
		bool MaybeTyped(int key)
		{
			if (key != K_ENTER && key != K_KP_ENTER && key != K_MOUSE1)
				return false;
			const auto client = static_cast<cl_enginefunc_t*>(engine->Interface("cl_enginefuncs"));
			return !client || !client->Con_IsVisible || client->Con_IsVisible();
		}

		void* KeyDetours(const char* name, int down)
		{
			// Plugins always hear about released keys, because they can have seen the press.
			if (!down || !manager->KeysOff())
				return HookPoints::Chain(name, nullptr);
			return HookPoints::Chain(name, [](const void* owner) { return !manager->AlwaysGetsKeys(owner); });
		}

		void __cdecl Key_Event(int key, int down)
		{
			if (manager->GetMouse().TakeKey(key, down != 0))
				return;
			const auto outer = std::exchange(current_key, key);
			reinterpret_cast<void (__cdecl*)(int, int)>(KeyDetours("engine:Key_Event", down))(key, down);
			current_key = outer;
		}

		int __cdecl HUD_Key_Event(int down, int key, const char* binding)
		{
			// Without Key_Event(), this is the only place to take keys and to stop the commands.
			if (current_key == -1 && manager->GetMouse().TakeKey(key, down != 0))
				return 0;
			if (down && manager->GetMenu().TakeBinding(KeyName(key), binding))
				return 0;
			if (current_key == -1 && down && binding && manager->KeysOff()) {
				const auto left = manager->WithoutPlugins(binding);
				if (left != binding) {
					if (!left.empty())
						engine->RunCommand(left);
					return 0;
				}
			}
			return reinterpret_cast<int (__cdecl*)(int, int, const char*)>(KeyDetours("client:HUD_Key_Event", down))(down, key, binding);
		}

		void __cdecl Cbuf_AddText(const char* text)
		{
			if (!text || current_key == -1 || !manager->KeysOff() || MaybeTyped(current_key)) {
				next_Cbuf_AddText(text);
				return;
			}
			const auto left = manager->WithoutPlugins(text);
			if (!left.empty())
				next_Cbuf_AddText(left.c_str());
		}
	}

	void HookKeys(Manager& used_manager, IEngine& used_engine)
	{
		manager = &used_manager;
		engine = &used_engine;
		HookPoints::Add(&next_Cbuf_AddText, "engine:Cbuf_AddText", reinterpret_cast<void*>(&Cbuf_AddText), reinterpret_cast<void**>(&next_Cbuf_AddText));
		HookPoints::SetFilter("engine:Key_Event", reinterpret_cast<void*>(&Key_Event));
		HookPoints::SetFilter("client:HUD_Key_Event", reinterpret_cast<void*>(&HUD_Key_Event));
	}
}
// [Plugins] Added end.
