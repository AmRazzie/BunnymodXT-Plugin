// [Plugins] Added start: this whole file is new, it isn't in the original Bunnymod XT.
#include "../stdafx.hpp"

#include "hook_points.hpp"

#include "engine.hpp"

#ifndef _WIN32
#include <sys/mman.h>
#endif

namespace Plugins
{
	// The hook points are made before main() in any order, so this can't need a constructor.
	HookPoint* HookPoints::first = nullptr;

	HookPoint::HookPoint(const char* class_name, const char* name, void* bxt, void* (*original)())
		: class_name(class_name)
		, name(name)
		, bxt(bxt)
		, original(original)
		, next_point(HookPoints::first)
	{
		HookPoints::first = this;
	}

	void* HookPoint::Link(bool (*skip)(const void* owner))
	{
		void* next = bxt;
		for (const auto& entry : detours) {
			// The ones that are left out also get it, because they can still be running.
			*entry.next = next;
			if (!skip || !skip(entry.owner))
				next = entry.function;
		}
		detour = filter ? filter : detours.empty() ? nullptr : next;
		return next;
	}

	HookPoint* HookPoints::Find(const std::string& name)
	{
		static const std::pair<const char*, const char*> modules[] = {
			{ "engine:", "HwDLL" }, { "client:", "ClientDLL" }, { "server:", "ServerDLL" }, { "sdl:", "SDL" },
		};
		for (const auto& module : modules) {
			const auto length = std::strlen(module.first);
			if (name.compare(0, length, module.first))
				continue;
			for (auto point = first; point; point = point->next_point)
				if (!std::strcmp(point->class_name, module.second) && name.compare(length, std::string::npos, point->name) == 0)
					return point;
		}
		return nullptr;
	}

	bool HookPoints::Add(const void* owner, const std::string& name, void* function, void** next, bool outer)
	{
		const auto point = Find(name);
		if (!point || !function || !next)
			return false;
		for (const auto& entry : point->detours)
			if (entry.owner == owner)
				return false;

		// The last one in the list is called first.
		auto place = point->detours.end();
		while (!outer && place != point->detours.begin() && (place - 1)->outer)
			--place;
		point->detours.insert(place, { owner, function, next, outer });
		point->Link();
		return true;
	}

	bool HookPoints::Remove(const void* owner, const std::string& name)
	{
		const auto point = Find(name);
		if (!point)
			return false;
		const auto it = std::find_if(point->detours.begin(), point->detours.end(), [&](const auto& entry) {
			return entry.owner == owner;
		});
		if (it == point->detours.end())
			return false;

		// The plugin can still be inside of its detour, so what it calls next has to stay valid.
		*it->next = point->bxt;
		point->detours.erase(it);
		point->Link();
		return true;
	}

	void HookPoints::RemoveAll(const void* owner)
	{
		for (auto point = first; point; point = point->next_point)
			for (const auto& entry : point->detours)
				if (entry.owner == owner) {
					*entry.next = point->bxt;
					point->detours.erase(point->detours.begin() + (&entry - point->detours.data()));
					point->Link();
					break;
				}
	}

	void* HookPoints::Original(const std::string& name)
	{
		const auto point = Find(name);
		return point ? point->original() : nullptr;
	}

	bool HookPoints::SetFilter(const std::string& name, void* function)
	{
		const auto point = Find(name);
		if (!point)
			return false;
		point->filter = function;
		point->Link();
		return true;
	}

	void* HookPoints::Chain(const std::string& name, bool (*skip)(const void* owner))
	{
		const auto point = Find(name);
		return point ? point->Link(skip) : nullptr;
	}

	namespace
	{
		// The instruction, and then the address it reads.
		constexpr size_t JUMP_SIZE = 16;
		constexpr size_t JUMP_TARGET = 8;
		static_assert(sizeof(void*) <= JUMP_SIZE - JUMP_TARGET);

		std::vector<uint8_t*>& FreeJumps()
		{
			static std::vector<uint8_t*> jumps;
			return jumps;
		}
	}

	Jump::Jump()
		: code(nullptr)
	{
		auto& free = FreeJumps();
		if (free.empty()) {
			// The memory is used again, but never given back to the system.
			constexpr size_t SIZE = 4096;
			#ifdef _WIN32
			const auto memory = VirtualAlloc(NULL, SIZE, MEM_COMMIT | MEM_RESERVE, PAGE_EXECUTE_READWRITE);
			#else
			auto memory = mmap(nullptr, SIZE, PROT_READ | PROT_WRITE | PROT_EXEC, MAP_PRIVATE | MAP_ANONYMOUS, -1, 0);
			if (memory == MAP_FAILED)
				memory = nullptr;
			#endif
			if (!memory)
				return;
			for (size_t offset = SIZE; offset > 0; offset -= JUMP_SIZE)
				free.push_back(static_cast<uint8_t*>(memory) + offset - JUMP_SIZE);
		}

		const auto bytes = free.back();
		free.pop_back();
		code = bytes;
		*Target() = nullptr;

		// jmp dword ptr [target]. On 64 bits, where only the tests run, the address is relative to the next instruction.
		bytes[0] = 0xFF;
		bytes[1] = 0x25;
		const auto address = sizeof(void*) == 4
			? static_cast<uint32_t>(reinterpret_cast<uintptr_t>(Target()))
			: static_cast<uint32_t>(JUMP_TARGET - 6);
		std::memcpy(bytes + 2, &address, sizeof(address));
	}

	Jump::~Jump()
	{
		if (code)
			FreeJumps().push_back(static_cast<uint8_t*>(code));
	}

	void** Jump::Target() const
	{
		return reinterpret_cast<void**>(static_cast<uint8_t*>(code) + JUMP_TARGET);
	}

	void FunctionHooks::Link(void* target, Function& function)
	{
		void* next = function.original ? function.original : target;
		for (const auto& entry : function.detours) {
			*entry.next->Target() = next;
			next = entry.function;
		}
		*function.first.Target() = next;
	}

	bool FunctionHooks::Install(void* target, Function& function)
	{
		const auto address = reinterpret_cast<uintptr_t>(target);
		if (!engine.ReadMemory(address, function.before.data(), function.before.size()))
			return false;

		// The game can call the function from another thread as soon as it's hooked, so the first plugin's jump gets the
		// original before that.
		auto& original = *function.detours.front().next->Target();
		original = target;
		if (!engine.Hook(&original, function.first.Address())) {
			original = target;
			return false;
		}
		function.original = original;
		engine.ReadMemory(address, function.after.data(), function.after.size());
		return true;
	}

	bool FunctionHooks::WasLoadedAgain(void* target, const Function& function)
	{
		// The game can load its client and server libraries again, often to the same address, and then the function isn't
		// hooked anymore. Other changes to its start come from other programs that hook it too, so leave them alone.
		auto now = function.after;
		return function.before != function.after
			&& engine.ReadMemory(reinterpret_cast<uintptr_t>(target), now.data(), now.size())
			&& now == function.before;
	}

	bool FunctionHooks::Add(const void* owner, void* target, void* detour, void** original, bool after_others)
	{
		if (!target || !detour || !original)
			return false;

		const auto it = functions.try_emplace(target).first;
		auto& function = it->second;
		for (const auto& entry : function.detours)
			if (entry.owner == owner)
				return false;

		auto next = std::make_unique<Jump>();
		if (!function.first || !*next) {
			if (function.detours.empty())
				functions.erase(it);
			return false;
		}

		if (function.original && WasLoadedAgain(target, function)) {
			engine.Unhook(&function.original);
			function.original = nullptr;
		}

		// The detour can be called before this returns.
		*original = next->Address();
		const size_t added = after_others ? 0 : function.detours.size();
		function.detours.insert(function.detours.begin() + added, { owner, detour, original, std::move(next) });
		Link(target, function);
		if (!function.original && !Install(target, function)) {
			*original = target;
			function.detours.erase(function.detours.begin() + added);
			if (function.detours.empty())
				functions.erase(it);
			else
				Link(target, function);
			return false;
		}
		return true;
	}

	void FunctionHooks::Remove(std::map<void*, Function>::iterator it, size_t index)
	{
		auto& function = it->second;
		*function.detours[index].next->Target() = it->first;
		removed.push_back(std::move(function.detours[index].next));
		if (function.detours.size() == 1) {
			if (function.original)
				engine.Unhook(&function.original);
			functions.erase(it);
			return;
		}
		function.detours.erase(function.detours.begin() + index);
		Link(it->first, function);
	}

	bool FunctionHooks::Remove(const void* owner, void* target)
	{
		const auto it = functions.find(target);
		if (it == functions.end())
			return false;
		const auto& detours = it->second.detours;
		for (size_t i = 0; i < detours.size(); ++i)
			if (detours[i].owner == owner) {
				// The plugin can still be inside of its detour, so what it calls next has to stay valid.
				*detours[i].out = target;
				Remove(it, i);
				return true;
			}
		return false;
	}

	void FunctionHooks::RemoveAll(const void* owner)
	{
		for (auto it = functions.begin(); it != functions.end();) {
			const auto current = it++;
			const auto& detours = current->second.detours;
			for (size_t i = 0; i < detours.size(); ++i)
				if (detours[i].owner == owner) {
					Remove(current, i);
					break;
				}
		}
	}
}
// [Plugins] Added end.
