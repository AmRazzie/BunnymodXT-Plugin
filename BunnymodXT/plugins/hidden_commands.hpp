// [Plugins] Added start: this whole file is new, it isn't in the original Bunnymod XT.
#pragma once

#include <deque>
#include <map>
#include <string>
#include <vector>

#include "hook_points.hpp"

namespace Plugins
{
	// Keeps commands and variables out of the suggestions that the console shows while typing. They still work, because
	// the game finds them in its own lists, which don't change.
	//
	// The console gets the first command and the first variable from two functions of the engine, and follows the lists
	// from there. When something is hidden, these functions return copies of the lists without it.
	class HiddenCommands
	{
	public:
		enum class Group
		{
			PLUGINS,
			BXT,
			GAME,
			COUNT
		};

		HiddenCommands(IEngine& engine, FunctionHooks& hooks);
		~HiddenCommands();
		HiddenCommands(const HiddenCommands&) = delete;
		HiddenCommands& operator=(const HiddenCommands&) = delete;

		// Whether the name matches the pattern, where * is any text. Upper and lower case are the same.
		static bool Matches(const char* pattern, const char* name);

		// The pattern that hides this name, or nullptr.
		const std::string* Find(const char* name) const;
		// All commands and variables of the game that match the pattern.
		std::vector<std::string> FindInGame(const std::string& pattern) const;

		// Hooks the functions once something is hidden and the game has started. Returns false once if they can't be hooked.
		bool Update();
		bool Failed() const { return failed; }
		void OnEngineUnload();

		std::map<std::string, Group> patterns; // Lowercase.

	private:
		static void* FirstCommand();
		static cvar_t* FirstVariable();

		void* CopyCommands();
		cvar_t* CopyVariables();

		IEngine& engine;
		FunctionHooks& hooks;
		bool hooked = false;
		bool failed = false;
		void* (*next_command)() = nullptr;
		cvar_t* (*next_variable)() = nullptr;

		// The console keeps pointers to these until it asks for the lists again, so they never move or go away.
		struct Variable
		{
			cvar_t copy;
			std::string value; // The game frees its own when the value changes.
		};
		std::deque<cmd_function_t> commands;
		std::deque<Variable> variables;
	};
}
// [Plugins] Added end.
