// [Plugins] Added start: this whole file is new, it isn't in the original Bunnymod XT.
#include "../stdafx.hpp"

#include "hidden_commands.hpp"

#include <cctype>

#include "engine.hpp"

namespace Plugins
{
	namespace
	{
		HiddenCommands* instance = nullptr; // The one that has hooked the functions.
	}

	HiddenCommands::HiddenCommands(IEngine& engine, FunctionHooks& hooks)
		: engine(engine)
		, hooks(hooks)
	{
	}

	HiddenCommands::~HiddenCommands()
	{
		OnEngineUnload();
	}

	bool HiddenCommands::Matches(const char* pattern, const char* name)
	{
		// After a difference, the last * takes one more letter.
		const char* star = nullptr;
		const char* star_name = nullptr;
		while (*name) {
			if (*pattern == '*') {
				star = ++pattern;
				star_name = name;
			} else if (std::tolower(static_cast<unsigned char>(*pattern)) == std::tolower(static_cast<unsigned char>(*name))) {
				++pattern;
				++name;
			} else if (star) {
				pattern = star;
				name = ++star_name;
			} else {
				return false;
			}
		}
		while (*pattern == '*')
			++pattern;
		return !*pattern;
	}

	const std::string* HiddenCommands::Find(const char* name) const
	{
		for (const auto& pattern : patterns)
			if (Matches(pattern.first.c_str(), name))
				return &pattern.first;
		return nullptr;
	}

	std::vector<std::string> HiddenCommands::FindInGame(const std::string& pattern) const
	{
		std::vector<std::string> found;
		const auto functions = static_cast<const cl_enginefunc_t*>(engine.Interface("cl_enginefuncs"));
		if (!functions)
			return found;

		const auto first_command = hooked ? next_command : functions->pfnGetFirstCmdFunctionHandle;
		const auto first_variable = hooked ? next_variable : functions->pfnGetFirstCvarPtr;
		if (first_command)
			for (auto command = static_cast<const cmd_function_t*>(first_command()); command; command = command->next)
				if (command->name && Matches(pattern.c_str(), command->name))
					found.push_back(command->name);
		if (first_variable)
			for (auto variable = first_variable(); variable; variable = variable->next)
				if (variable->name && Matches(pattern.c_str(), variable->name))
					found.push_back(variable->name);
		return found;
	}

	bool HiddenCommands::Update()
	{
		if (hooked || failed || patterns.empty())
			return true;
		const auto functions = static_cast<const cl_enginefunc_t*>(engine.Interface("cl_enginefuncs"));
		if (!functions)
			return true;

		instance = this;
		hooked = hooks.Add(this, reinterpret_cast<void*>(functions->pfnGetFirstCmdFunctionHandle),
				reinterpret_cast<void*>(&FirstCommand), reinterpret_cast<void**>(&next_command))
			&& hooks.Add(this, reinterpret_cast<void*>(functions->pfnGetFirstCvarPtr),
				reinterpret_cast<void*>(&FirstVariable), reinterpret_cast<void**>(&next_variable));
		if (!hooked) {
			hooks.RemoveAll(this);
			failed = true;
		}
		return hooked;
	}

	void HiddenCommands::OnEngineUnload()
	{
		hooks.RemoveAll(this);
		hooked = false;
		failed = false;
	}

	void* HiddenCommands::FirstCommand()
	{
		return instance->patterns.empty() ? instance->next_command() : instance->CopyCommands();
	}

	cvar_t* HiddenCommands::FirstVariable()
	{
		return instance->patterns.empty() ? instance->next_variable() : instance->CopyVariables();
	}

	void* HiddenCommands::CopyCommands()
	{
		size_t count = 0;
		cmd_function_t* last = nullptr;
		for (auto command = static_cast<const cmd_function_t*>(next_command()); command; command = command->next) {
			if (command->name && Find(command->name))
				continue;
			if (count == commands.size())
				commands.emplace_back();
			auto& copy = commands[count++];
			copy = *command;
			copy.next = nullptr;
			if (last)
				last->next = &copy;
			last = &copy;
		}
		return count ? &commands.front() : nullptr;
	}

	cvar_t* HiddenCommands::CopyVariables()
	{
		size_t count = 0;
		cvar_t* last = nullptr;
		for (auto variable = next_variable(); variable; variable = variable->next) {
			if (variable->name && Find(variable->name))
				continue;
			if (count == variables.size())
				variables.emplace_back();
			auto& added = variables[count++];
			added.copy = *variable;
			added.copy.next = nullptr;
			if (variable->string) {
				added.value = variable->string;
				added.copy.string = &added.value[0];
			}
			if (last)
				last->next = &added.copy;
			last = &added.copy;
		}
		return count ? &variables.front().copy : nullptr;
	}
}
// [Plugins] Added end.
