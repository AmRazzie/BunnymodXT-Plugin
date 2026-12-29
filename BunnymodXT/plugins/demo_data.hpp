// [Plugins] Added start: this whole file is new, it isn't in the original Bunnymod XT.
#pragma once

#include <cstddef>
#include <cstdint>
#include <functional>
#include <map>
#include <string>

#include "hook_points.hpp"

namespace Plugins
{
	class IEngine;

	// Lets plugins save their own data in demos, and gives it back when the demo is played.
	//
	// The engine can save data of the client library in demos. The game's client library starts its data with a number
	// for the type, and ignores the types that it doesn't know. That way demos also play without Bunnymod XT.
	//
	// The data is saved in one or more blocks:
	//   4 bytes  "BXPD"
	//   1 byte   version of this format. Blocks with a newer version are skipped.
	//   1 byte   1 for the first block of the data, plus 2 for the last one. The other bits are 0.
	//   1 byte   length of the plugin's name, followed by the name
	//   the rest is the data
	class DemoData
	{
	public:
		// For one Write().
		static constexpr size_t MAX_SIZE = 1024 * 1024;

		DemoData(IEngine& engine, FunctionHooks& hooks);
		~DemoData();
		DemoData(const DemoData&) = delete;
		DemoData& operator=(const DemoData&) = delete;

		// Hooks the game's function once the client library is there. Returns false once if it can't be hooked.
		bool Update();
		// The client library may have been loaded again, so the function has to be hooked again.
		void OnClientInit();
		void OnEngineUnload();

		void Write(const std::string& plugin, const void* data, size_t size);
		// Forgets the data that hasn't come to its end.
		void Reset() { unfinished.clear(); }

		// Called for the data from the playing demo.
		std::function<void(const std::string& plugin, const std::string& data)> on_data;

	private:
		static void __cdecl ReadBuffer(int size, unsigned char* buffer);
		// Returns false if it's something else than data of a plugin.
		bool Read(const unsigned char* buffer, size_t size);

		IEngine& engine;
		FunctionHooks& hooks;
		bool hooked = false;
		bool failed = false;
		void (__cdecl* next)(int, unsigned char*) = nullptr;
		std::map<std::string, std::string> unfinished; // By the name of the plugin.
	};
}
// [Plugins] Added end.
