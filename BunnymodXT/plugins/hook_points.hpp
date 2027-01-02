// [Plugins] Added start: this whole file is new, it isn't in the original Bunnymod XT.
#pragma once

#include <array>
#include <cstddef>
#include <cstdint>
#include <map>
#include <memory>
#include <string>
#include <vector>

// Lets native plugins put their own functions in front of the ones that Bunnymod XT hooks.
//
// The game calls HOOKED_name() of Bunnymod XT. When a plugin has a detour for it, that is called first, and the
// detour decides whether to call Bunnymod XT's code. HOOK_DECL and HOOK_DEF in stdafx.hpp make a HookPoint for every
// hook, so none of them needs its own code.

namespace Plugins
{
	class IEngine;

	class HookPoint
	{
	public:
		HookPoint(const char* class_name, const char* name, void* bxt, void* (*original)());

		// The first detour, or nullptr when there are no plugins for this function.
		void* detour = nullptr;

	private:
		friend class HookPoints;

		struct Detour
		{
			const void* owner;
			void* function;
			void** next; // Where the plugin keeps the function to call after its own.
			bool outer; // Is called before all the others, also the ones that come later.
		};

		// Leaves out the plugins that skip returns true for, until it's called again.
		void* Link(bool (*skip)(const void* owner) = nullptr);

		const char* const class_name;
		const char* const name;
		void* const bxt; // Runs Bunnymod XT's code, and the game's function from there.
		void* (*const original)(); // The game's function, or nullptr if it wasn't found.
		std::vector<Detour> detours; // From the last one that is called to the first one.
		void* filter = nullptr; // Is called instead of the detours, also when there are none.
		HookPoint* const next_point;
	};

	// Names have the module and the function, such as "client:V_CalcRefdef", "engine:R_Clear" or "server:PM_Move".
	class HookPoints
	{
	public:
		// Returns false if there's no such hook in this version of Bunnymod XT, or the owner already has one there.
		// An outer one is called before the other detours, so what it does after calling the next one comes last.
		static bool Add(const void* owner, const std::string& name, void* function, void** next, bool outer = false);
		static bool Remove(const void* owner, const std::string& name);
		static void RemoveAll(const void* owner);
		// The game's function without Bunnymod XT's code, or nullptr if this version of the game doesn't have it or its
		// library isn't loaded yet.
		static void* Original(const std::string& name);
		// Makes all calls go to this function first, and it calls the plugins with Chain().
		static bool SetFilter(const std::string& name, void* function);
		// The first detour, or Bunnymod XT's code if there are none. Leaves out the plugins that skip returns true for.
		// Get it for every call, because it changes the order in which the detours call each other.
		static void* Chain(const std::string& name, bool (*skip)(const void* owner));

	private:
		friend class HookPoint;

		static HookPoint* Find(const std::string& name);
		static HookPoint* first;
	};

	// A jump to a function that can be changed at any time, while the address of the jump stays the same. It doesn't
	// touch the parameters, so it works with every calling convention.
	class Jump
	{
	public:
		Jump();
		~Jump();
		Jump(const Jump&) = delete;
		Jump& operator=(const Jump&) = delete;

		explicit operator bool() const { return code != nullptr; }
		void* Address() const { return code; }
		// Where it jumps to. The pointer stays valid as long as the jump.
		void** Target() const;

	private:
		void* code; // Null if the system didn't give memory for it.
	};

	// Lets several native plugins hook the same function of the game, for the functions that aren't hooked by Bunnymod
	// XT. The game's code is changed once for each function, and jumps to the detour of the last plugin. That one calls
	// the plugin before it, and the first plugin calls the game's function.
	class FunctionHooks
	{
	public:
		explicit FunctionHooks(IEngine& engine) : engine(engine) {}

		// Returns false if the function can't be hooked, or the owner already has a detour for it. With after_others it's
		// called after the detours that are already there, right before the game's function.
		bool Add(const void* owner, void* target, void* function, void** original, bool after_others = false);
		bool Remove(const void* owner, void* target);
		void RemoveAll(const void* owner);
		// Gives back the memory of the removed jumps, for when no removed detour can be running anymore.
		void ForgetRemoved() { removed.clear(); }

	private:
		struct Detour
		{
			const void* owner;
			void* function;
			void** out; // Where the plugin keeps the function to call after its own.
			// What the plugin calls, so that its pointer stays right when other plugins come and go.
			std::unique_ptr<Jump> next;
		};
		struct Function
		{
			Jump first; // Where the game's code jumps to.
			void* original = nullptr; // Runs the game's function, or null if it isn't hooked.
			std::vector<Detour> detours; // From the last one that is called to the first one.
			// The start of the function before and after it was hooked.
			std::array<uint8_t, 5> before{}, after{};
		};

		bool Install(void* target, Function& function);
		bool WasLoadedAgain(void* target, const Function& function);
		static void Link(void* target, Function& function);
		void Remove(std::map<void*, Function>::iterator function, size_t index);

		IEngine& engine;
		std::map<void*, Function> functions; // By their address in the game.
		// What the removed detours call. They can still be running, and then they get to the game's function with these.
		std::vector<std::unique_ptr<Jump>> removed;
	};
}

// Used by HOOK_DECL.
#define PLUGINS_HOOK_DECL(ret, call, name, ...) \
	public: \
		static ret call PLUGINS_BXT_##name(__VA_ARGS__); \
		static void* PLUGINS_ORIG_##name();

// Used by HOOK_DEF, the parameters and the arguments are in parentheses.
#define PLUGINS_HOOK_DEF(class, ret, call, name, parameters, arguments) \
	ret call class::PLUGINS_BXT_##name parameters { \
		return class::GetInstance().HOOKED_##name##_Func arguments; \
	} \
	void* class::PLUGINS_ORIG_##name() { \
		return reinterpret_cast<void*>(class::GetInstance().ORIG_##name); \
	} \
	static Plugins::HookPoint class##_##name##_hook_point(#class, #name, \
		reinterpret_cast<void*>(&class::PLUGINS_BXT_##name), &class::PLUGINS_ORIG_##name);

#define PLUGINS_HOOK_CALL(class, name, arguments) \
	if (class##_##name##_hook_point.detour) \
		return reinterpret_cast<_##name>(class##_##name##_hook_point.detour) arguments;
// [Plugins] Added end.
