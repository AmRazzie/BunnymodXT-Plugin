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
	static_assert(static_cast<int>(Font::SMALL) == BXT_FONT_SMALL);
	static_assert(static_cast<int>(Font::MEDIUM) == BXT_FONT_NORMAL);
	static_assert(static_cast<int>(Font::TITLE) == BXT_FONT_TITLE);
	static_assert(static_cast<int>(Font::LARGE) == BXT_FONT_LARGE);
	static_assert(static_cast<int>(Font::COUNT) == BXT_FONT_COUNT);
	static_assert(static_cast<int>(Icon::CLOSE) == BXT_ICON_CLOSE);
	static_assert(static_cast<int>(Icon::FOLDER) == BXT_ICON_FOLDER);
	static_assert(static_cast<int>(Icon::CHECK) == BXT_ICON_CHECK);
	static_assert(static_cast<int>(Icon::COUNT) == BXT_ICON_COUNT);
	static_assert(static_cast<int>(Canvas::Align::LEFT) == BXT_ALIGN_LEFT);
	static_assert(static_cast<int>(Canvas::Align::MIDDLE) == BXT_ALIGN_MIDDLE);
	static_assert(static_cast<int>(Canvas::Align::RIGHT) == BXT_ALIGN_RIGHT);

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

		static MenuTools& Tools(bxt_plugin* plugin)
		{
			return Self(plugin).manager.GetMenuTools();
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
			Tools(plugin).Show(Self(plugin));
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
			if (width <= 0 || height <= 0 || !color || Self(plugin).hud_hidden)
				return;
			Tools(plugin).Show(Self(plugin));
			Engine(plugin).FillBox(x, y, width, height, { color[0], color[1], color[2], color[3] });
		}

		static int BXT_CALL MouseShow(bxt_plugin* plugin, float speed)
		{
			std::string error;
			if (speed == 0)
				speed = Tools(plugin).settings.values.cursor_speed;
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

		static void BXT_CALL MenuLook(bxt_plugin* plugin, bxt_menu_look* out, size_t size)
		{
			auto& tools = Tools(plugin);
			tools.Update();
			const auto& look = tools.settings.values;
			bxt_menu_look now = {};
			now.width = tools.Width();
			now.height = tools.Height();
			now.scale = tools.Scale();
			now.text_size = static_cast<float>(look.text_size);
			now.row_height = static_cast<float>(look.RowHeight());
			now.cursor_speed = look.cursor_speed;
			const auto copy = [](float (&to)[4], const Color& color) {
				to[0] = color.r;
				to[1] = color.g;
				to[2] = color.b;
				to[3] = color.a;
			};
			copy(now.accent, look.accent);
			copy(now.background, tools.Background());
			copy(now.title, look.title);
			copy(now.control, look.control);
			copy(now.text, look.text);
			copy(now.gray_text, look.gray_text);
			copy(now.border, tools.Border());
			copy(now.divider, MenuTools::DIVIDER);
			copy(now.error, MenuTools::BAD);
			now.top = tools.BarHeight();
			// The plugin can be made for a newer version, with more in it.
			std::memset(out, 0, size);
			std::memcpy(out, &now, std::min(size, sizeof(now)));
		}

		static int BXT_CALL MenuOpen(bxt_plugin* plugin, int open)
		{
			auto& self = Self(plugin);
			return !self.stopped && self.manager.MenuOpen(self, open != 0);
		}

		static int BXT_CALL MenuWindowBegin(bxt_plugin* plugin, const bxt_menu_window* window, bxt_menu_area* inside)
		{
			auto& self = Self(plugin);
			self.manager.GetMenuPins().End(self);
			// What's left if the plugin has forgotten the end.
			Tools(plugin).Close(self, !self.hud_hidden);
			if (self.stopped || !window || !inside)
				return 0;
			// The plugin can be made for an older version, with less in it.
			bxt_menu_window given = {};
			std::memcpy(&given, window, std::min(window->size, sizeof(given)));
			WindowOptions options;
			options.name = given.name ? given.name : "";
			options.title = given.title ? given.title : "";
			options.width = MenuNumber(given.width);
			options.height = MenuNumber(given.height);
			options.min_width = MenuNumber(given.min_width);
			options.min_height = MenuNumber(given.min_height);
			options.max_width = MenuNumber(given.max_width);
			options.max_height = MenuNumber(given.max_height);
			options.resizable = !given.fixed;
			options.footer = given.footer != 0;
			options.title_room = MenuNumber(given.title_room);
			Canvas::Area area, title;
			if (!self.manager.GetMenuWindows().Begin(self, options, area, title))
				return 0;
			*inside = { area.x, area.y, area.width, area.height, title.x, title.y, title.width, title.height };
			return 1;
		}

		static void BXT_CALL MenuWindowEnd(bxt_plugin* plugin, const char* help)
		{
			auto& self = Self(plugin);
			self.manager.GetMenuWindows().End(self, help ? help : "");
			Tools(plugin).Close(self, !self.hud_hidden);
		}

		static int BXT_CALL PinBegin(bxt_plugin* plugin, const bxt_menu_pin* pin, bxt_menu_pin_state* out, size_t size)
		{
			auto& self = Self(plugin);
			if (self.stopped || !pin || !out)
				return 0;
			// The plugin can be made for an older version, with less in it.
			bxt_menu_pin given = {};
			std::memcpy(&given, pin, std::min(pin->size, sizeof(given)));
			PinOptions options;
			options.name = given.name ? given.name : "";
			options.title = given.title ? given.title : "";
			options.width = MenuNumber(given.width);
			options.height = MenuNumber(given.height);
			PinState state;
			if (!self.manager.GetMenuPins().Begin(self, options, state))
				return 0;
			const bxt_menu_pin_state now = { state.inside.x, state.inside.y, state.inside.width, state.inside.height,
				state.x, state.y, state.pointer, state.clicked, state.held, state.wheel };
			std::memset(out, 0, size);
			std::memcpy(out, &now, std::min(size, sizeof(now)));
			return 1;
		}

		static void BXT_CALL PinEnd(bxt_plugin* plugin)
		{
			auto& self = Self(plugin);
			self.manager.GetMenuPins().End(self);
		}

		static int BXT_CALL PinGet(bxt_plugin* plugin, const char* name, float* x, float* y)
		{
			auto& self = Self(plugin);
			const std::string pin = name ? name : "";
			float at_x = -1, at_y = -1;
			self.manager.GetMenuPins().Place(self, pin, at_x, at_y);
			if (x)
				*x = at_x;
			if (y)
				*y = at_y;
			return self.manager.GetMenuPins().Pinned(self, pin);
		}

		static void BXT_CALL PinSet(bxt_plugin* plugin, const char* name, int pinned, float x, float y)
		{
			auto& self = Self(plugin);
			std::optional<std::pair<float, float>> at;
			if (x >= 0 && y >= 0)
				at = { MenuNumber(x), MenuNumber(y) };
			self.manager.GetMenuPins().Set(self, name ? name : "", pinned != 0, at);
		}

		static void BXT_CALL PinsHidden(bxt_plugin* plugin, int hidden)
		{
			Self(plugin).pins_hidden = hidden != 0;
		}

		static int BXT_CALL MenuBegin(bxt_plugin* plugin)
		{
			auto& self = Self(plugin);
			self.manager.GetMenuPins().End(self);
			// What's left if the plugin has forgotten the end.
			Tools(plugin).Close(self, !self.hud_hidden);
			if (self.stopped || self.hud_hidden)
				return 0;
			Tools(plugin).Open(self);
			return 1;
		}

		static void BXT_CALL MenuEnd(bxt_plugin* plugin)
		{
			Self(plugin).manager.GetMenuPins().End(Self(plugin));
			Tools(plugin).Close(Self(plugin), !Self(plugin).hud_hidden);
		}

		static Canvas::Area ToArea(float x, float y, float width, float height)
		{
			return { MenuNumber(x), MenuNumber(y), MenuNumber(width), MenuNumber(height) };
		}

		static Color ToColor(const float* color)
		{
			return { MenuNumber(color[0]), MenuNumber(color[1]), MenuNumber(color[2]), MenuNumber(color[3]) };
		}

		static bool IsFont(bxt_font font)
		{
			return font >= 0 && font < BXT_FONT_COUNT;
		}

		static void BXT_CALL MenuFill(bxt_plugin* plugin, float x, float y, float width, float height, const float* color, float radius)
		{
			if (const auto canvas = Tools(plugin).Find(Self(plugin)))
				canvas->Fill(ToArea(x, y, width, height), ToColor(color), MenuNumber(radius));
		}

		static void BXT_CALL MenuBorder(bxt_plugin* plugin, float x, float y, float width, float height, const float* color, float radius)
		{
			if (const auto canvas = Tools(plugin).Find(Self(plugin)))
				canvas->Border(ToArea(x, y, width, height), ToColor(color), MenuNumber(radius));
		}

		static void BXT_CALL MenuText(bxt_plugin* plugin, float x, float y, float width, float height, const char* text, const float* color, bxt_font font, bxt_align align)
		{
			const auto canvas = Tools(plugin).Find(Self(plugin));
			if (canvas && text && IsFont(font))
				canvas->Text(ToArea(x, y, width, height), text, static_cast<Font>(font), ToColor(color), static_cast<Canvas::Align>(align));
		}

		static float BXT_CALL MenuTextWidth(bxt_plugin* plugin, const char* text, bxt_font font)
		{
			return text && IsFont(font) ? Tools(plugin).TextWidth(text, static_cast<Font>(font)) : 0;
		}

		static void BXT_CALL MenuCircle(bxt_plugin* plugin, float x, float y, float diameter, const float* color)
		{
			if (const auto canvas = Tools(plugin).Find(Self(plugin)))
				canvas->Circle(MenuNumber(x), MenuNumber(y), MenuNumber(diameter), ToColor(color));
		}

		static void BXT_CALL MenuIcon(bxt_plugin* plugin, float x, float y, float width, float height, bxt_icon icon, const float* color)
		{
			const auto canvas = Tools(plugin).Find(Self(plugin));
			if (canvas && icon >= 0 && icon < BXT_ICON_COUNT)
				canvas->DrawIcon(ToArea(x, y, width, height), static_cast<Icon>(icon), ToColor(color));
		}

		static void BXT_CALL MenuClip(bxt_plugin* plugin, float x, float y, float width, float height)
		{
			if (const auto canvas = Tools(plugin).Find(Self(plugin)))
				canvas->PushClip(ToArea(x, y, width, height));
		}

		static void BXT_CALL MenuUnclip(bxt_plugin* plugin)
		{
			if (const auto canvas = Tools(plugin).Find(Self(plugin)))
				canvas->PopClip();
		}

		static int BXT_CALL MenuMouse(bxt_plugin* plugin, float* x, float* y)
		{
			int pixel_x, pixel_y;
			if (!Self(plugin).manager.GetMouse().Position(Self(plugin), pixel_x, pixel_y))
				return 0;
			const float scale = Tools(plugin).Scale();
			*x = pixel_x / scale;
			*y = pixel_y / scale;
			return 1;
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
		NativeApi::MenuLook,
		NativeApi::MenuBegin,
		NativeApi::MenuEnd,
		NativeApi::MenuFill,
		NativeApi::MenuBorder,
		NativeApi::MenuText,
		NativeApi::MenuTextWidth,
		NativeApi::MenuCircle,
		NativeApi::MenuIcon,
		NativeApi::MenuClip,
		NativeApi::MenuUnclip,
		NativeApi::MenuMouse,
		NativeApi::MenuOpen,
		NativeApi::MenuWindowBegin,
		NativeApi::MenuWindowEnd,
		NativeApi::PinBegin,
		NativeApi::PinEnd,
		NativeApi::PinGet,
		NativeApi::PinSet,
		NativeApi::PinsHidden,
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
