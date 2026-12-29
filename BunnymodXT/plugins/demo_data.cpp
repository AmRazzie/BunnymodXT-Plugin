// [Plugins] Added start: this whole file is new, it isn't in the original Bunnymod XT.
#include "../stdafx.hpp"

#include "demo_data.hpp"

#include "engine.hpp"

namespace Plugins
{
	namespace
	{
		constexpr char MAGIC[4] = { 'B', 'X', 'P', 'D' };
		constexpr uint8_t FORMAT_VERSION = 1;
		constexpr uint8_t FIRST = 1;
		constexpr uint8_t LAST = 2;
		constexpr size_t HEADER_SIZE = sizeof(MAGIC) + 3; // Without the name.
		// The engine reads the blocks into a buffer of 32 KB.
		constexpr size_t MAX_BLOCK = 16 * 1024;

		DemoData* instance = nullptr; // The one that has hooked the function.
	}

	DemoData::DemoData(IEngine& engine, FunctionHooks& hooks)
		: engine(engine)
		, hooks(hooks)
	{
	}

	DemoData::~DemoData()
	{
		OnEngineUnload();
	}

	bool DemoData::Update()
	{
		if (hooked || failed || !engine.Interface("cl_enginefuncs"))
			return true;

		instance = this;
		hooked = hooks.Add(this, reinterpret_cast<void*>(engine.Symbol("client", "Demo_ReadBuffer")),
			reinterpret_cast<void*>(&ReadBuffer), reinterpret_cast<void**>(&next));
		failed = !hooked;
		return hooked;
	}

	void DemoData::OnClientInit()
	{
		hooks.RemoveAll(this);
		hooked = false;
		failed = false;
		unfinished.clear();
	}

	void DemoData::OnEngineUnload()
	{
		OnClientInit();
	}

	void DemoData::Write(const std::string& plugin, const void* data_, size_t size)
	{
		const auto data = static_cast<const char*>(data_);
		const auto name = plugin.substr(0, UINT8_MAX);
		const size_t max = MAX_BLOCK - HEADER_SIZE - name.size();
		size_t written = 0;
		do {
			const auto part = std::min(max, size - written);
			std::string block(MAGIC, sizeof(MAGIC));
			block += static_cast<char>(FORMAT_VERSION);
			block += static_cast<char>((written == 0 ? FIRST : 0) | (written + part == size ? LAST : 0));
			block += static_cast<char>(name.size());
			block += name;
			block.append(data + written, part);
			engine.WriteDemo(block.data(), block.size());
			written += part;
		} while (written < size);
	}

	bool DemoData::Read(const unsigned char* buffer, size_t size)
	{
		if (size < HEADER_SIZE || std::memcmp(buffer, MAGIC, sizeof(MAGIC)))
			return false;
		const auto version = buffer[4];
		const auto flags = buffer[5];
		const size_t name_size = buffer[6];
		if (version != FORMAT_VERSION || size < HEADER_SIZE + name_size)
			return true;

		const auto text = reinterpret_cast<const char*>(buffer);
		const std::string name(text + HEADER_SIZE, name_size);
		if (flags & FIRST)
			unfinished[name].clear();
		const auto it = unfinished.find(name);
		if (it == unfinished.end())
			return true; // The start is missing.
		it->second.append(text + HEADER_SIZE + name_size, size - HEADER_SIZE - name_size);
		if (it->second.size() > MAX_SIZE) {
			unfinished.erase(it);
			return true;
		}
		if (flags & LAST) {
			const auto data = std::move(it->second);
			unfinished.erase(it);
			if (on_data)
				on_data(name, data);
		}
		return true;
	}

	void __cdecl DemoData::ReadBuffer(int size, unsigned char* buffer)
	{
		if (size <= 0 || !buffer || !instance->Read(buffer, static_cast<size_t>(size)))
			instance->next(size, buffer);
	}
}
// [Plugins] Added end.
