// [Plugins] Added start: this whole file is new, it isn't in the original Bunnymod XT.
#include "../stdafx.hpp"

#include "native_plugin.hpp"

#ifndef _WIN32
#include <dlfcn.h>
#endif

#include "hook_points.hpp"
#include "manager.hpp"

namespace Plugins
{
	static_assert(BXT_PLUGIN_API_VERSION == API_VERSION);
	static_assert(static_cast<int>(Event::HUD) == BXT_EVENT_HUD);
	static_assert(static_cast<int>(Event::WORLD) == BXT_EVENT_WORLD);
	static_assert(static_cast<int>(Event::FRAME) == BXT_EVENT_FRAME);
	static_assert(static_cast<int>(Event::MAP) == BXT_EVENT_MAP);
	static_assert(static_cast<int>(Event::TIMER) == BXT_EVENT_TIMER);
	static_assert(static_cast<int>(Event::STUCK) == BXT_EVENT_STUCK);
	static_assert(static_cast<int>(Event::UNLOAD) == BXT_EVENT_UNLOAD);
	static_assert(static_cast<int>(Event::PLUGIN_LOAD) == BXT_EVENT_PLUGIN_LOAD);
	static_assert(static_cast<int>(Event::PLUGIN_UNLOAD) == BXT_EVENT_PLUGIN_UNLOAD);
	static_assert(static_cast<int>(Event::DEMO_RECORD) == BXT_EVENT_DEMO_RECORD);
	static_assert(static_cast<int>(Event::DEMO_PLAY) == BXT_EVENT_DEMO_PLAY);
	static_assert(static_cast<int>(Event::DEMO_STOP) == BXT_EVENT_DEMO_STOP);
	static_assert(static_cast<int>(Event::DEMO_DATA) == BXT_EVENT_DEMO_DATA);
	static_assert(static_cast<int>(Event::LABELS) == BXT_EVENT_LABELS);
	static_assert(static_cast<int>(Event::KEY) == BXT_EVENT_KEY);
	static_assert(static_cast<int>(Event::MOUSE_LOST) == BXT_EVENT_MOUSE_LOST);
	static_assert(static_cast<int>(Event::COUNT) == BXT_EVENT_COUNT);
	static_assert(static_cast<int>(RenderMode::NORMAL) == BXT_RENDER_NORMAL);
	static_assert(static_cast<int>(RenderMode::COLOR) == BXT_RENDER_COLOR);
	static_assert(static_cast<int>(RenderMode::ADD) == BXT_RENDER_ADD);
	static_assert(static_cast<int>(RenderMode::ALPHA) == BXT_RENDER_ALPHA);
	static_assert(static_cast<int>(Primitive::TRIANGLES) == BXT_TRIANGLES);
	static_assert(static_cast<int>(Primitive::QUADS) == BXT_QUADS);
	static_assert(static_cast<int>(Primitive::LINES) == BXT_LINES);
	static_assert(sizeof(Vec3) == 3 * sizeof(float));

	// Functions available to the native plugins.
	struct NativeApi
	{
		static NativePlugin& Self(bxt_plugin* plugin)
		{
			return *reinterpret_cast<NativePlugin*>(plugin);
		}

		static IEngine& Engine(bxt_plugin* plugin)
		{
			return Self(plugin).Engine();
		}

		static void BXT_CALL Print(bxt_plugin* plugin, const char* text)
		{
			Self(plugin).manager.PrintFrom(Self(plugin), text);
		}

		static void BXT_CALL Run(bxt_plugin* plugin, const char* command)
		{
			Engine(plugin).RunCommand(command);
		}

		static void BXT_CALL On(bxt_plugin* plugin, bxt_event event, bxt_event_fn function, void* user)
		{
			if (!Self(plugin).stopped && function && event >= 0 && event < BXT_EVENT_COUNT)
				Self(plugin).handlers[event].push_back({ function, user });
		}

		static int BXT_CALL Command(bxt_plugin* plugin, const char* name, bxt_command_fn function, void* user)
		{
			auto& self = Self(plugin);
			std::string error;
			if (self.stopped || !function || !self.manager.AddCommand(self, name, static_cast<int>(self.commands.size()), error))
				return 0;
			self.commands.push_back({ function, user });
			return 1;
		}

		static bxt_cvar* BXT_CALL AddCVar(bxt_plugin* plugin, const char* name, const char* default_value)
		{
			auto& self = Self(plugin);
			std::string error;
			if (self.stopped)
				return nullptr;
			return reinterpret_cast<bxt_cvar*>(self.manager.AddCVar(self, name, default_value, error));
		}

		static size_t BXT_CALL CVarString(bxt_plugin* plugin, bxt_cvar* cvar, char* out, size_t size)
		{
			const auto value = Engine(plugin).CVarString(reinterpret_cast<CVar*>(cvar));
			if (size > 0) {
				const auto length = std::min(value.size(), size - 1);
				std::memcpy(out, value.data(), length);
				out[length] = 0;
			}
			return value.size();
		}

		static float BXT_CALL CVarFloat(bxt_plugin* plugin, bxt_cvar* cvar)
		{
			return Engine(plugin).CVarFloat(reinterpret_cast<CVar*>(cvar));
		}

		static void BXT_CALL CVarSet(bxt_plugin* plugin, bxt_cvar* cvar, const char* value)
		{
			Engine(plugin).CVarSet(reinterpret_cast<CVar*>(cvar), value);
		}

		static void BXT_CALL Player(bxt_plugin* plugin, bxt_player* out)
		{
			const auto player = Engine(plugin).Player();
			std::memcpy(out->origin, &player.origin, sizeof(out->origin));
			std::memcpy(out->velocity, &player.velocity, sizeof(out->velocity));
			std::memcpy(out->viewangles, &player.viewangles, sizeof(out->viewangles));
			out->health = player.health;
			out->armor = player.armor;
			out->waterlevel = player.waterlevel;
			out->accurate = player.accurate;
		}

		static void BXT_CALL Screen(bxt_plugin* plugin, bxt_screen* out)
		{
			const auto screen = Engine(plugin).Screen();
			*out = { screen.width, screen.height, screen.line_height };
		}

		static int BXT_CALL DrawText(bxt_plugin* plugin, int x, int y, const char* text, const float* color)
		{
			if (Self(plugin).hud_hidden)
				return x + Engine(plugin).StringWidth(text);
			if (!color)
				return Engine(plugin).DrawString(x, y, text, nullptr);
			const Color c{ color[0], color[1], color[2], 1 };
			return Engine(plugin).DrawString(x, y, text, &c);
		}

		static int BXT_CALL WorldToScreen(bxt_plugin* plugin, const float* point, int* x, int* y)
		{
			return Engine(plugin).WorldToScreen({ point[0], point[1], point[2] }, *x, *y);
		}

		static void BXT_CALL DrawMode(bxt_plugin* plugin, bxt_render_mode mode)
		{
			Engine(plugin).SetRenderMode(static_cast<RenderMode>(mode));
		}

		static void BXT_CALL DrawColor(bxt_plugin* plugin, const float* color)
		{
			Engine(plugin).SetColor({ color[0], color[1], color[2], color[3] });
		}

		static void BXT_CALL DrawLineWidth(bxt_plugin* plugin, float width)
		{
			Engine(plugin).SetLineWidth(width);
		}

		static void BXT_CALL DrawVertices(bxt_plugin* plugin, bxt_primitive primitive, const float* vertices, size_t count)
		{
			if (!Self(plugin).hud_hidden)
				Engine(plugin).DrawVertices(static_cast<Primitive>(primitive), reinterpret_cast<const Vec3*>(vertices), count);
		}

		static void* BXT_CALL Interface(bxt_plugin* plugin, const char* name)
		{
			return Engine(plugin).Interface(name);
		}

		static void* BXT_CALL Module(bxt_plugin* plugin, const char* module, size_t* size)
		{
			uintptr_t base;
			size_t module_size;
			if (!Engine(plugin).Module(module, base, module_size))
				return nullptr;
			if (size)
				*size = module_size;
			return reinterpret_cast<void*>(base);
		}

		static void* BXT_CALL Symbol(bxt_plugin* plugin, const char* module, const char* name)
		{
			return reinterpret_cast<void*>(Engine(plugin).Symbol(module, name));
		}

		static void* BXT_CALL Find(bxt_plugin* plugin, const char* module, const char* pattern)
		{
			uintptr_t address;
			FindPattern(Engine(plugin), module, pattern, address);
			return reinterpret_cast<void*>(address);
		}

		static int BXT_CALL ReadMemory(bxt_plugin* plugin, const void* address, void* out, size_t size)
		{
			return Engine(plugin).ReadMemory(reinterpret_cast<uintptr_t>(address), out, size);
		}

		static int BXT_CALL Hook(bxt_plugin* plugin, void* target, void* detour, void** original)
		{
			return !Self(plugin).stopped && Self(plugin).manager.Hooks().Add(plugin, target, detour, original);
		}

		static int BXT_CALL Unhook(bxt_plugin* plugin, void* target)
		{
			return Self(plugin).manager.Hooks().Remove(plugin, target);
		}

		static int BXT_CALL BuildNumber(bxt_plugin* plugin)
		{
			return Engine(plugin).BuildNumber();
		}

		static int BXT_CALL HookBXT(bxt_plugin* plugin, const char* name, void* detour, void** next)
		{
			return !Self(plugin).stopped && HookPoints::Add(plugin, name, detour, next);
		}

		static int BXT_CALL UnhookBXT(bxt_plugin* plugin, const char* name)
		{
			return HookPoints::Remove(plugin, name);
		}

		static void* BXT_CALL GameFunction(bxt_plugin* plugin, const char* name)
		{
			return HookPoints::Original(name);
		}

		static int BXT_CALL Offer(bxt_plugin* plugin, const char* name, int version, const void* functions)
		{
			auto& self = Self(plugin);
			return !self.stopped && self.manager.Offer(self, name, version, functions);
		}

		static const void* BXT_CALL Request(bxt_plugin* plugin, const char* name, int min_version)
		{
			return Self(plugin).manager.Request(name, min_version);
		}

		static void BXT_CALL Measure(bxt_plugin* plugin, int on)
		{
			if (!Self(plugin).stopped)
				Self(plugin).manager.Measure(Self(plugin), on != 0);
		}

		static const char* BXT_CALL PluginTimes(bxt_plugin* plugin, int index, bxt_plugin_times* out)
		{
			Manager::Times times;
			const auto other = index < 0 ? nullptr : Self(plugin).manager.GetTimes(static_cast<size_t>(index), times);
			if (!other)
				return nullptr;
			*out = { times.hud, times.world, times.frame, times.other_events, times.commands };
			return other->info.name.c_str();
		}

		static const char* BXT_CALL PrintingPlugin(bxt_plugin* plugin)
		{
			const auto printing = Self(plugin).manager.Printing();
			return printing ? printing->info.name.c_str() : nullptr;
		}

		static int BXT_CALL DemoWrite(bxt_plugin* plugin, const void* data, size_t size)
		{
			return !Self(plugin).stopped && (data || size == 0) && Self(plugin).manager.WriteDemo(Self(plugin), data, size);
		}

		static const void* BXT_CALL DemoRead(bxt_plugin* plugin, size_t* size)
		{
			const auto block = Self(plugin).manager.DemoBlock();
			if (size)
				*size = block ? block->size() : 0;
			return block ? block->data() : nullptr;
		}

		static void BXT_CALL DrawLabels(bxt_plugin* plugin)
		{
			if (!Self(plugin).stopped)
				Self(plugin).manager.DrawLabels();
		}

		static int BXT_CALL HudHidden(bxt_plugin* plugin)
		{
			return Self(plugin).hud_hidden;
		}

		static int BXT_CALL KeysOff(bxt_plugin* plugin)
		{
			return Self(plugin).manager.KeysOff();
		}

		static void BXT_CALL AlwaysGetKeys(bxt_plugin* plugin)
		{
			if (!Self(plugin).stopped)
				Self(plugin).manager.AlwaysGetKeys(plugin);
		}

		static void BXT_CALL FillBox(bxt_plugin* plugin, int x, int y, int width, int height, const float* color)
		{
			if (width > 0 && height > 0 && color && !Self(plugin).hud_hidden)
				Engine(plugin).FillBox(x, y, width, height, { color[0], color[1], color[2], color[3] });
		}

		static int BXT_CALL MouseShow(bxt_plugin* plugin, float speed)
		{
			std::string error;
			return !Self(plugin).stopped && speed >= MIN_MOUSE_SPEED && speed <= MAX_MOUSE_SPEED
				&& Self(plugin).manager.GetMouse().Show(Self(plugin), speed, error);
		}

		static void BXT_CALL MouseHide(bxt_plugin* plugin)
		{
			Self(plugin).manager.GetMouse().Hide(Self(plugin));
		}

		static int BXT_CALL MousePosition(bxt_plugin* plugin, int* x, int* y)
		{
			return Self(plugin).manager.GetMouse().Position(Self(plugin), *x, *y);
		}

		static int BXT_CALL KeyDown(bxt_plugin* plugin)
		{
			const auto key = Self(plugin).manager.GetMouse().CurrentKey();
			return key && key->down;
		}

		static void BXT_CALL KeepKey(bxt_plugin* plugin)
		{
			if (const auto key = Self(plugin).manager.GetMouse().CurrentKey())
				key->kept = true;
		}
	};

	static const bxt_api API = {
		BXT_PLUGIN_API_VERSION,
		NativeApi::Print,
		NativeApi::Run,
		NativeApi::On,
		NativeApi::Command,
		NativeApi::AddCVar,
		NativeApi::CVarString,
		NativeApi::CVarFloat,
		NativeApi::CVarSet,
		NativeApi::Player,
		NativeApi::Screen,
		NativeApi::DrawText,
		NativeApi::WorldToScreen,
		NativeApi::DrawMode,
		NativeApi::DrawColor,
		NativeApi::DrawLineWidth,
		NativeApi::DrawVertices,
		NativeApi::Interface,
		NativeApi::Module,
		NativeApi::Symbol,
		NativeApi::Find,
		NativeApi::ReadMemory,
		NativeApi::Hook,
		NativeApi::Unhook,
		NativeApi::BuildNumber,
		NativeApi::HookBXT,
		NativeApi::UnhookBXT,
		NativeApi::GameFunction,
		NativeApi::Offer,
		NativeApi::Request,
		NativeApi::Measure,
		NativeApi::PluginTimes,
		NativeApi::PrintingPlugin,
		NativeApi::DemoWrite,
		NativeApi::DemoRead,
		NativeApi::DrawLabels,
		NativeApi::HudHidden,
		NativeApi::KeysOff,
		NativeApi::AlwaysGetKeys,
		NativeApi::FillBox,
		NativeApi::MouseShow,
		NativeApi::MouseHide,
		NativeApi::MousePosition,
		NativeApi::KeyDown,
		NativeApi::KeepKey,
	};

	NativePlugin::NativePlugin(Manager& manager, Info info)
		: Plugin(manager, std::move(info))
	{
	}

	bool NativePlugin::Stop()
	{
		stopped = true;
		manager.ForgetKeys(Handle());
		HookPoints::RemoveAll(Handle());
		manager.Hooks().RemoveAll(Handle());
		return library != nullptr;
	}

	NativePlugin::~NativePlugin()
	{
		Stop();

		if (library) {
			#ifdef _WIN32
			FreeLibrary(static_cast<HMODULE>(library));
			#else
			dlclose(library);
			#endif
		}
	}

	bool NativePlugin::Load(std::string& error)
	{
		std::string contents;
		if (!ReadFile(info.entry, contents)) {
			error = "couldn't read " + info.entry.filename().u8string();
			return false;
		}
		AddToHash(contents);

		// The path has to be absolute for the plugin's own dependencies to be found next to it.
		std::error_code ec;
		const auto path = std::filesystem::absolute(info.entry, ec);

		#ifdef _WIN32
		library = LoadLibraryExW(path.c_str(), NULL, LOAD_WITH_ALTERED_SEARCH_PATH);
		if (!library) {
			const auto code = GetLastError();
			if (code == ERROR_BAD_EXE_FORMAT)
				error = "plugin.dll isn't a 32-bit library";
			else if (code == ERROR_MOD_NOT_FOUND)
				error = "plugin.dll needs another library which is missing";
			else
				error = "couldn't load plugin.dll, Windows error " + std::to_string(code);
			return false;
		}
		const auto main = reinterpret_cast<bxt_plugin_main_fn>(
			GetProcAddress(static_cast<HMODULE>(library), "bxt_plugin_main"));
		#else
		library = dlopen(path.c_str(), RTLD_NOW | RTLD_LOCAL);
		if (!library) {
			const auto message = dlerror();
			error = message ? message : "couldn't load plugin.so";
			return false;
		}
		const auto main = reinterpret_cast<bxt_plugin_main_fn>(dlsym(library, "bxt_plugin_main"));
		#endif

		if (!main) {
			error = "it doesn't export bxt_plugin_main";
			return false;
		}

		if (!main(&API, Handle())) {
			error = "it refused to load";
			return false;
		}
		return true;
	}

	bool NativePlugin::OnEvent(Event event, const char* text, std::string& error)
	{
		// By index, because the plugin can add more functions from inside of the event.
		const auto& functions = handlers[static_cast<size_t>(event)];
		for (size_t i = 0; i < functions.size(); ++i) {
			const auto handler = functions[i];
			handler.function(Handle(), text, handler.user);
		}
		return true;
	}

	bool NativePlugin::OnCommand(int handler, const std::vector<std::string>& args, std::string& error)
	{
		std::vector<const char*> argv;
		for (const auto& arg : args)
			argv.push_back(arg.c_str());
		argv.push_back(nullptr);

		const auto command = commands[handler];
		command.function(Handle(), static_cast<int>(args.size()), argv.data(), command.user);
		return true;
	}
}
// [Plugins] Added end.
