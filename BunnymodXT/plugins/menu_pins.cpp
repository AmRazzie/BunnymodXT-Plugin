// [Plugins] Added start: this whole file is new, it isn't in the original Bunnymod XT.
#include "../stdafx.hpp"

#include "menu_pins.hpp"

#include <numeric>

#include <rapidjson/document.h>
#include <rapidjson/prettywriter.h>
#include <rapidjson/stringbuffer.h>

#include "manager.hpp"
#include "plugin.hpp"

namespace Plugins
{
	namespace
	{
		constexpr float GAP = 4, MIN_WIDTH = 80, WIDTH = 160, BUTTON = 22, MAX_SIZE = 100000;

		bool Has(const Canvas::Area& area, float x, float y)
		{
			return x >= area.x && x < area.x + area.width && y >= area.y && y < area.y + area.height;
		}

		bool Overlap(const Canvas::Area& a, const Canvas::Area& b)
		{
			return a.x < b.x + b.width && b.x < a.x + a.width && a.y < b.y + b.height && b.y < a.y + a.height;
		}

		float HeaderHeight(const MenuTools& tools)
		{
			return 22 + std::max(std::round((tools.settings.values.text_size - 13) * 1.4f), 0.0f);
		}

		Canvas::Area PinButton(const Canvas::Area& area, float header)
		{
			return { area.x + area.width - BUTTON, area.y, BUTTON, header };
		}

		std::string SavedAs(const Plugin& plugin, const std::string& name)
		{
			return name.empty() ? plugin.info.name : plugin.info.name + "/" + name;
		}

		Canvas::Area OnScreen(Canvas::Area area, float screen_width, float screen_height)
		{
			area.x = std::max(std::min(area.x, screen_width - area.width), 0.0f);
			area.y = std::max(std::min(area.y, screen_height - area.height), 0.0f);
			return area;
		}
	}

	Canvas::Area MenuPins::Saved::At(float screen_width, float screen_height) const
	{
		return OnScreen({ right ? screen_width - width - x : x, bottom ? screen_height - height - y : y, width, height }, screen_width, screen_height);
	}

	void MenuPins::Saved::MoveTo(const Canvas::Area& area, float screen_width, float screen_height)
	{
		// From the sides that are nearer, so that it stays there in other sizes of the window, and when what's inside
		// changes its size.
		right = area.x + area.width / 2 > screen_width / 2;
		bottom = area.y + area.height / 2 > screen_height / 2;
		x = right ? screen_width - area.x - area.width : area.x;
		y = bottom ? screen_height - area.y - area.height : area.y;
		width = area.width;
		height = area.height;
		placed = true;
		choose_sides = false;
	}

	std::vector<Canvas::Area> MenuPins::PushedDown(std::vector<Canvas::Area> areas, float by, float screen_height)
	{
		if (by <= 0)
			return areas;
		const auto before = areas;
		std::vector<size_t> order(areas.size());
		std::iota(order.begin(), order.end(), size_t{ 0 });
		// From the bottom, so that one that can't go further down holds back the ones above it.
		std::stable_sort(order.begin(), order.end(), [&](size_t a, size_t b) { return before[a].y > before[b].y; });
		for (size_t i = 0; i < order.size(); ++i) {
			auto& area = areas[order[i]];
			const auto& old = before[order[i]];
			area.y = std::max(std::min(old.y + by, screen_height - area.height), 0.0f);
			for (size_t j = 0; j < i; ++j) {
				const auto& below = areas[order[j]];
				// Not one that it was on top of already.
				if (old.y + old.height <= before[order[j]].y && Overlap(area, below))
					area.y = std::max(below.y - area.height, 0.0f);
			}
		}
		return areas;
	}

	MenuPins::MenuPins(Manager& manager, std::filesystem::path path)
		: manager(manager)
		, path(std::move(path))
	{
		Load();
	}

	void MenuPins::Load()
	{
		std::string json;
		if (!ReadFile(path, json))
			return;
		rapidjson::Document document;
		document.Parse<rapidjson::kParseCommentsFlag | rapidjson::kParseTrailingCommasFlag>(json.c_str());
		if (document.HasParseError() || !document.IsObject())
			return;
		for (const auto& member : document.GetObject()) {
			const auto& value = member.value;
			if (!value.IsObject())
				continue;
			Saved pin;
			const auto flag = [&](const char* name, bool& to) {
				const auto it = value.FindMember(name);
				if (it != value.MemberEnd() && it->value.IsBool())
					to = it->value.GetBool();
			};
			const auto number = [&](const char* name, float& to) {
				const auto it = value.FindMember(name);
				if (it != value.MemberEnd() && it->value.IsNumber())
					to = static_cast<float>(std::max(std::min<double>(it->value.GetDouble(), MAX_SIZE), 0.0));
			};
			flag("pinned", pin.pinned);
			flag("placed", pin.placed);
			flag("right", pin.right);
			flag("bottom", pin.bottom);
			flag("choose_sides", pin.choose_sides);
			number("x", pin.x);
			number("y", pin.y);
			number("width", pin.width);
			number("height", pin.height);
			saved[member.name.GetString()] = pin;
		}
	}

	void MenuPins::Save()
	{
		rapidjson::StringBuffer buffer;
		rapidjson::PrettyWriter<rapidjson::StringBuffer> writer(buffer);
		writer.SetIndent('\t', 1);
		writer.SetMaxDecimalPlaces(3);
		writer.StartObject();
		for (const auto& [name, pin] : saved) {
			writer.Key(name.c_str());
			writer.StartObject();
			const auto flag = [&](const char* key, bool value) {
				writer.Key(key);
				writer.Bool(value);
			};
			const auto number = [&](const char* key, float value) {
				writer.Key(key);
				writer.Double(value);
			};
			flag("pinned", pin.pinned);
			flag("placed", pin.placed);
			flag("right", pin.right);
			flag("bottom", pin.bottom);
			if (pin.choose_sides)
				flag("choose_sides", true);
			number("x", pin.x);
			number("y", pin.y);
			number("width", pin.width);
			number("height", pin.height);
			writer.EndObject();
		}
		writer.EndObject();

		std::error_code ec;
		std::filesystem::create_directories(path.parent_path(), ec);
		std::ofstream file(path, std::ios::binary | std::ios::trunc);
		file << buffer.GetString() << '\n';
		file.close();
		if (!file)
			manager.Engine().Print("Couldn't save " + path.u8string() + ", so the pinned menus won't be remembered.\n");
	}

	bool MenuPins::Visible(const Plugin& plugin) const
	{
		// They stay on the screen. A plugin can hide its own for now, and then they show while it has the pointer.
		return !plugin.hud_hidden && (!plugin.pins_hidden || manager.GetMouse().Owner() == &plugin);
	}

	std::vector<Canvas::Area> MenuPins::Others(const std::string& saved_as, bool as_drawn) const
	{
		std::vector<Canvas::Area> areas;
		std::vector<std::string> found;
		// The ones of this frame are newer.
		for (const auto list : { &drawing, &shown })
			for (const auto& pin : *list)
				if (pin.saved_as != saved_as && std::find(found.begin(), found.end(), pin.saved_as) == found.end()) {
					found.push_back(pin.saved_as);
					areas.push_back(as_drawn ? pin.area : pin.place);
				}
		return areas;
	}

	std::vector<Canvas::Area> MenuPins::Areas() const
	{
		std::vector<Canvas::Area> areas;
		for (const auto& pin : shown)
			areas.push_back(pin.area);
		return areas;
	}

	Canvas::Area MenuPins::FreeSpot(const std::string& saved_as, float width, float height) const
	{
		auto& tools = manager.GetMenuTools();
		const auto& look = tools.settings.values;
		const float screen_width = tools.Width(), screen_height = tools.Height();
		const auto others = Others(saved_as);
		const float first = std::max(screen_width - look.pin_start_x - width, 0.0f);
		Canvas::Area spot = OnScreen({ first, static_cast<float>(look.pin_start_y), width, height }, screen_width, screen_height);
		// From right to left, and then in the next row.
		float next_row = screen_height;
		for (int tries = 0; tries < 200; ++tries) {
			const auto other = std::find_if(others.begin(), others.end(), [&](const Canvas::Area& area) { return Overlap(spot, area); });
			if (other == others.end())
				return spot;
			next_row = std::min(next_row, other->y + other->height + GAP);
			if (other->x - GAP - width >= 0) {
				spot.x = other->x - GAP - width;
			} else {
				if (next_row + height > screen_height)
					break;
				spot.x = first;
				spot.y = next_row;
				next_row = screen_height;
			}
		}
		return spot;
	}

	void MenuPins::StopMove()
	{
		moved.reset();
		Save();
	}

	bool MenuPins::Begin(const Plugin& plugin, const PinOptions& options, PinState& state)
	{
		End(plugin);
		if (!Visible(plugin))
			return false;
		const auto saved_as = SavedAs(plugin, options.name);
		const auto found = saved.find(saved_as);
		if (found == saved.end() || !found->second.pinned)
			return false;

		auto& tools = manager.GetMenuTools();
		tools.Update();
		const float screen_width = tools.Width(), screen_height = tools.Height();
		if (screen_width <= 0 || screen_height <= 0)
			return false;
		const auto& look = tools.settings.values;
		const Key key{ &plugin, options.name };
		// A second time in the same frame, such as for another view, replaces the first one.
		drawing.erase(std::remove_if(drawing.begin(), drawing.end(), [&](const Pin& pin) { return pin.key == key; }), drawing.end());

		const float header = HeaderHeight(tools);
		const float title_width = tools.TextWidth(options.title, Font::SMALL_BOLD) + 16 + BUTTON;
		const float inside_width = options.width > 0 ? options.width : WIDTH;
		const float width = std::ceil(std::min(std::max({ inside_width, title_width, MIN_WIDTH }), screen_width));
		const float height = std::min(header + std::max(options.height, 0.0f), screen_height);

		float pointer_x = -1, pointer_y = -1;
		int x, y;
		const bool has_pointer = manager.GetMouse().Place(x, y);
		if (has_pointer) {
			pointer_x = x / tools.Scale();
			pointer_y = y / tools.Scale();
		}

		auto& pin = found->second;
		const float bar = manager.CurrentMenu() ? tools.BarHeight() : 0;
		const bool moving = moved && moved->key == key;
		if (moving) {
			if (has_pointer && manager.GetMouse().Held(K_MOUSE1)) {
				Canvas::Area to = { pointer_x - moved->held_x, pointer_y - moved->held_y, width, height };
				auto snapping = tools.Snapping(Others(saved_as, true));
				const auto windows = manager.GetMenuWindows().Areas();
				snapping.others.insert(snapping.others.end(), windows.begin(), windows.end());
				MenuWindow::Snap(to.x, to.y, width, height, screen_width, screen_height, snapping);
				to = OnScreen(to, screen_width, screen_height);
				// A click doesn't move it.
				to.y = std::abs(to.y - moved->start_y) < 0.5f ? moved->kept_y : tools.WithoutBar("pin:" + saved_as, to.y, height, bar);
				pin.MoveTo(to, screen_width, screen_height);
			} else {
				StopMove();
			}
		}
		bool changed = false;
		if (!pin.placed) {
			pin.MoveTo(FreeSpot(saved_as, width, height), screen_width, screen_height);
			changed = true;
		} else if (pin.choose_sides) {
			const Canvas::Area at = { pin.x, pin.y, width, height };
			pin.MoveTo(OnScreen(at, screen_width, screen_height), screen_width, screen_height);
			changed = true;
		}
		changed = changed || pin.width != width || pin.height != height;
		pin.width = width;
		pin.height = height;
		if (changed && !moved)
			Save();

		const auto place = pin.At(screen_width, screen_height);
		auto areas = Others(saved_as);
		areas.push_back(place);
		tools.Top("pin:" + saved_as, place.y);
		auto area = PushedDown(std::move(areas), tools.Shift(bar), screen_height).back();

		tools.BeginPin(plugin);
		auto& canvas = *tools.Find(plugin);
		const bool on_top = [&] {
			const auto top = At(pointer_x, pointer_y);
			return !top || top->key == key;
		}();
		// Like the window of a menu, without a background behind the header.
		canvas.PushClip({ area.x, area.y + header, area.width, area.height - header });
		canvas.Fill(area, tools.Background(), 7);
		canvas.PopClip();
		canvas.PushClip({ area.x, area.y, area.width, header });
		canvas.Fill(area, look.title, 7);
		canvas.PopClip();
		canvas.Text({ area.x + 8, area.y, std::max(area.width - BUTTON - 10, 0.0f), header }, options.title, Font::SMALL_BOLD, look.text);
		const auto button = PinButton(area, header);
		canvas.DrawIcon(button, Icon::PIN, on_top && Has(button, pointer_x, pointer_y) ? look.text : look.accent);
		drawing.push_back({ key, saved_as, place, area, header, nullptr });

		state = {};
		state.inside = { area.x, area.y + header, area.width, std::max(area.height - header, 0.0f) };
		state.held = held == key && manager.GetMouse().Held(K_MOUSE1);
		state.pointer = has_pointer && (state.held || (on_top && Has(state.inside, pointer_x, pointer_y)));
		state.x = pointer_x;
		state.y = pointer_y;
		const auto clicks = pressed.find(key);
		if (clicks != pressed.end()) {
			state.clicked = clicks->second.clicked;
			state.wheel = clicks->second.wheel;
			// A click that is over before the frame still counts.
			state.pointer = state.pointer || state.clicked != 0;
			pressed.erase(clicks);
		}
		return true;
	}

	void MenuPins::End(const Plugin& plugin)
	{
		auto& tools = manager.GetMenuTools();
		const auto canvas = tools.Find(plugin);
		const auto pin = std::find_if(drawing.rbegin(), drawing.rend(), [&](const Pin& pin) { return pin.key.first == &plugin && !pin.drawing; });
		if (pin != drawing.rend() && canvas)
			canvas->Border(pin->area, tools.settings.values.border, 7);
		auto finished = tools.EndPin(plugin);
		if (pin != drawing.rend() && finished)
			pin->drawing = std::move(finished);
	}

	int MenuPins::Pinned(const Plugin& plugin, const std::string& name) const
	{
		const auto found = saved.find(SavedAs(plugin, name));
		return found == saved.end() ? -1 : found->second.pinned;
	}

	void MenuPins::Set(const Plugin& plugin, const std::string& name, bool pinned, std::optional<std::pair<float, float>> at)
	{
		const auto saved_as = SavedAs(plugin, name);
		const bool known = saved.count(saved_as) != 0;
		auto& pin = saved[saved_as];
		bool changed = !known || pin.pinned != pinned;
		pin.pinned = pinned;
		if (at) {
			changed = changed || !pin.placed || !pin.choose_sides || pin.x != at->first || pin.y != at->second;
			pin.placed = pin.choose_sides = true;
			pin.right = pin.bottom = false;
			pin.x = std::max(at->first, 0.0f);
			pin.y = std::max(at->second, 0.0f);
		}
		if (changed)
			Save();
	}

	bool MenuPins::Place(const Plugin& plugin, const std::string& name, float& x, float& y) const
	{
		const auto found = saved.find(SavedAs(plugin, name));
		if (found == saved.end() || !found->second.placed)
			return false;
		const auto& tools = manager.GetMenuTools();
		const auto area = found->second.At(tools.Width(), tools.Height());
		x = area.x;
		y = area.y;
		return true;
	}

	const MenuPins::Pin* MenuPins::At(float x, float y) const
	{
		// The last one is on top.
		const auto pin = std::find_if(shown.rbegin(), shown.rend(), [&](const Pin& pin) { return Has(pin.area, x, y); });
		return pin == shown.rend() ? nullptr : &*pin;
	}

	bool MenuPins::TakeClick(int code)
	{
		int x, y;
		if (!manager.GetMouse().Place(x, y))
			return false;
		const float scale = manager.GetMenuTools().Scale();
		const float pointer_x = x / scale, pointer_y = y / scale;
		const auto pin = At(pointer_x, pointer_y);
		if (!pin)
			return false;
		held.reset();
		if (code == K_MOUSE1) {
			if (Has(PinButton(pin->area, pin->header), pointer_x, pointer_y)) {
				saved[pin->saved_as].pinned = false;
				Save();
			} else if (pointer_y < pin->area.y + pin->header) {
				moved = Moved{ pin->key, pin->saved_as, pointer_x - pin->area.x, pointer_y - pin->area.y, pin->area.y, pin->place.y };
			} else {
				held = pin->key;
				pressed[pin->key].clicked = 1;
			}
		} else if (code == K_MOUSE2) {
			pressed[pin->key].clicked = 2;
		} else if (code == K_MWHEELUP || code == K_MWHEELDOWN) {
			pressed[pin->key].wheel += code == K_MWHEELUP ? 1 : -1;
		}
		return true;
	}

	void MenuPins::Draw()
	{
		auto& tools = manager.GetMenuTools();
		const auto& look = tools.settings.values;
		// The grid, while something is dragged on it.
		if (look.grid_size >= 4 && (moved || manager.GetMenuWindows().Moving())) {
			auto grid = tools.Start();
			const float width = tools.Width(), height = tools.Height(), step = static_cast<float>(look.grid_size);
			const Color line = { look.gray_text.r, look.gray_text.g, look.gray_text.b, 0.18f };
			for (float x = step; x < width; x += step)
				grid.canvas.Fill({ x, 0, 1, height }, line);
			for (float y = step; y < height; y += step)
				grid.canvas.Fill({ 0, y, width, 1 }, line);
			tools.Show(grid);
		}
		for (auto& pin : drawing)
			if (pin.drawing)
				tools.Show(*pin.drawing);
	}

	void MenuPins::EndFrame()
	{
		shown = std::move(drawing);
		drawing.clear();
		for (auto& pin : shown)
			pin.drawing.reset();
		// Clicks for a pinned menu that wasn't drawn again are forgotten.
		for (auto it = pressed.begin(); it != pressed.end();)
			it = std::any_of(shown.begin(), shown.end(), [&](const Pin& pin) { return pin.key == it->first; }) ? std::next(it) : pressed.erase(it);
		// The button may be released after the menu is gone.
		if (moved && !manager.GetMouse().Held(K_MOUSE1))
			StopMove();
		if (held && !manager.GetMouse().Held(K_MOUSE1))
			held.reset();
	}

	void MenuPins::Forget(const Plugin& plugin)
	{
		const auto of = [&](const Pin& pin) { return pin.key.first == &plugin; };
		drawing.erase(std::remove_if(drawing.begin(), drawing.end(), of), drawing.end());
		shown.erase(std::remove_if(shown.begin(), shown.end(), of), shown.end());
		for (auto it = pressed.begin(); it != pressed.end();)
			it = it->first.first == &plugin ? pressed.erase(it) : std::next(it);
		if (held && held->first == &plugin)
			held.reset();
		if (moved && moved->key.first == &plugin)
			StopMove();
	}

	void MenuPins::ResetPlaces()
	{
		moved.reset();
		shown.clear();
		drawing.clear();
		for (auto& [name, pin] : saved)
			pin.placed = pin.choose_sides = false;
		Save();
	}
}
// [Plugins] Added end.
