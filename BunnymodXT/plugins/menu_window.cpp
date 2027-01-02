// [Plugins] Added start: this whole file is new, it isn't in the original Bunnymod XT.
#include "../stdafx.hpp"

#include "menu_window.hpp"
#include "menu_tools.hpp"

#include <rapidjson/document.h>
#include <rapidjson/prettywriter.h>
#include <rapidjson/stringbuffer.h>

#include "manager.hpp"
#include "menu_pins.hpp"
#include "plugin.hpp"

namespace Plugins
{
	namespace MenuWindow
	{
		namespace
		{
			constexpr float THICK = 6, CORNER = 16, CLOSE_WIDTH = 30;

			float Extra(const MenuTools& tools)
			{
				return std::max(std::round((tools.settings.values.text_size - 13) * 1.4f), 0.0f);
			}

			bool Has(const Canvas::Area& area, float x, float y)
			{
				return x >= area.x && x < area.x + area.width && y >= area.y && y < area.y + area.height;
			}
		}

		float TitleHeight(const MenuTools& tools) { return 28 + Extra(tools); }
		float FooterHeight(const MenuTools& tools) { return 8 + 2 * (18 + Extra(tools)); }

		void Snap(float& x, float& y, float width, float height, float screen_width, float screen_height, const Snapping& snapping)
		{
			// The nearest one of these places that is close enough, and else the grid.
			const auto snap = [&](float at, std::vector<float> places) {
				float best = snapping.grid > 0 ? std::round(at / snapping.grid) * snapping.grid : at;
				float closest = snapping.distance;
				for (const float place : places) {
					const float distance = std::abs(at - place);
					if (snapping.distance > 0 && distance <= closest) {
						closest = distance;
						best = place;
					}
				}
				return best;
			};
			std::vector<float> across = { 0, screen_width - width }, down = { 0, snapping.top, screen_height - height };
			for (const auto& other : snapping.others) {
				across.insert(across.end(), { other.x, other.x + other.width, other.x - width, other.x + other.width - width });
				down.insert(down.end(), { other.y, other.y + other.height, other.y - height, other.y + other.height - height });
			}
			x = snap(x, std::move(across));
			y = snap(y, std::move(down));
		}

		float SnapEdge(float edge, bool horizontal, float screen_size, const Snapping& snapping)
		{
			float best = snapping.grid > 0 ? std::round(edge / snapping.grid) * snapping.grid : edge;
			if (snapping.distance <= 0)
				return best;
			float closest = snapping.distance;
			const auto consider = [&](float place) {
				if (std::abs(edge - place) <= closest) {
					closest = std::abs(edge - place);
					best = place;
				}
			};
			consider(screen_size - EDGE);
			for (const auto& other : snapping.others) {
				consider(horizontal ? other.x : other.y);
				consider(horizontal ? other.x + other.width : other.y + other.height);
			}
			return best;
		}

		Canvas::Area Layout(const Place& place, const Limits& limits, float screen_width, float screen_height, float above,
			float start_x, float start_y)
		{
			Canvas::Area window = {};
			window.width = std::min(std::max(std::min(place.width, limits.max_width), limits.min_width), screen_width - 2 * EDGE);
			window.height = std::min(std::max(std::min(place.height, limits.max_height), limits.min_height), screen_height - above - EDGE);
			window.x = place.x < 0 ? std::max(std::min(start_x, screen_width - window.width), 0.0f)
				: place.x * std::max(screen_width - window.width, 1.0f);
			window.y = place.y < 0 ? std::max(std::min(start_y, screen_height - window.height), 0.0f)
				: place.y * std::max(screen_height - window.height, 1.0f);
			return window;
		}

		Canvas::Area CloseArea(const Canvas::Area& window, float title_height)
		{
			return { window.x + window.width - CLOSE_WIDTH, window.y, CLOSE_WIDTH, title_height };
		}

		Canvas::Area TitleRoom(const Canvas::Area& window, float title_height, float room)
		{
			room = std::max(std::min(room, window.width - CLOSE_WIDTH), 0.0f);
			return { window.x + window.width - CLOSE_WIDTH - room, window.y, room, title_height };
		}

		Canvas::Area CornerArea(const Canvas::Area& window)
		{
			return { window.x + window.width - CORNER, window.y + window.height - CORNER, CORNER + 2, CORNER + 2 };
		}

		Canvas::Area RightArea(const Canvas::Area& window)
		{
			return { window.x + window.width - THICK / 2, window.y, THICK, window.height };
		}

		Canvas::Area BottomArea(const Canvas::Area& window)
		{
			return { window.x, window.y + window.height - THICK / 2, window.width, THICK };
		}

		Part PartAt(const Canvas::Area& window, float title_height, float room, bool resizable, float x, float y)
		{
			if (resizable) {
				if (Has(CornerArea(window), x, y))
					return Part::CORNER;
				if (Has(BottomArea(window), x, y))
					return Part::BOTTOM;
				if (Has(RightArea(window), x, y))
					return Part::RIGHT;
			}
			if (!Has(window, x, y))
				return Part::NONE;
			if (Has(CloseArea(window, title_height), x, y))
				return Part::CLOSE;
			if (Has(TitleRoom(window, title_height, room), x, y))
				return Part::INSIDE;
			return y < window.y + title_height ? Part::TITLE : Part::INSIDE;
		}

		void DrawTitle(Canvas& canvas, const MenuTools& tools, const Canvas::Area& window, const std::string& title, float room, float pointer_x,
			float pointer_y)
		{
			const auto& look = tools.settings.values;
			const float height = TitleHeight(tools);
			// The background isn't behind the title, so that each is as see-through as the player wants. Both are drawn
			// as the whole window, cut off, so that the corners fit.
			canvas.PushClip({ window.x, window.y + height, window.width, window.height - height });
			canvas.Fill(window, tools.Background(), 7);
			canvas.PopClip();
			canvas.PushClip({ window.x, window.y, window.width, height });
			canvas.Fill(window, look.title, 7);
			canvas.PopClip();
			canvas.Text({ window.x + 10, window.y, std::max(window.width - 60 - room, 0.0f), height }, title, Font::MEDIUM_BOLD, look.text);
			const auto close = CloseArea(window, height);
			canvas.DrawIcon(close, Icon::CLOSE, Has(close, pointer_x, pointer_y) ? look.text : look.gray_text);
		}

		void DrawFooter(Canvas& canvas, const MenuTools& tools, const Canvas::Area& window, const std::string& help)
		{
			const float height = FooterHeight(tools), top = window.y + window.height - height;
			canvas.Fill({ window.x, top, window.width, 1 }, MenuTools::DIVIDER);
			Paragraph(canvas, { window.x + 10, top + 4, window.width - 20, 0 }, help, tools.settings.values.gray_text, 18 + Extra(tools), 2);
		}

		void DrawFrame(Canvas& canvas, const MenuTools& tools, const Canvas::Area& window, bool resizable, float pointer_x, float pointer_y)
		{
			const auto& look = tools.settings.values;
			canvas.Border(window, look.border, 7);
			if (!resizable)
				return;
			const float right = window.x + window.width, bottom = window.y + window.height;
			const bool over = Has(CornerArea(window), pointer_x, pointer_y);
			static constexpr struct { float x, y; } dots[] = { { 7, 7 }, { 11, 7 }, { 7, 11 }, { 15, 7 }, { 11, 11 }, { 7, 15 } };
			for (const auto& dot : dots)
				canvas.Fill({ right - dot.x, bottom - dot.y, 2, 2 }, over ? look.accent : look.gray_text);
		}

		float Paragraph(Canvas& canvas, const Canvas::Area& area, const std::string& text, const Color& color, float line_height, int most_lines)
		{
			const auto font = Font::MEDIUM;
			std::string line, rest = text;
			int lines = 0;
			while (!rest.empty() && lines < most_lines) {
				line = rest;
				size_t end = rest.size();
				// The last line gets "..." instead.
				while (lines + 1 < most_lines && canvas.TextWidth(line, font) > area.width) {
					const auto space = rest.rfind(' ', end - 1);
					if (space == std::string::npos || space == 0)
						break;
					end = space;
					line = rest.substr(0, end);
				}
				canvas.Text({ area.x, area.y + lines * line_height, area.width, line_height }, line, font, color);
				rest = end < rest.size() ? rest.substr(end + 1) : "";
				++lines;
			}
			return lines * line_height;
		}

		Drag Drag::Start(Part part, const Canvas::Area& window, float pointer_x, float pointer_y)
		{
			if (part == Part::TITLE)
				return { part, window, pointer_x - window.x, pointer_y - window.y };
			return { part, window, window.x + window.width - pointer_x, window.y + window.height - pointer_y };
		}

		void Drag::Apply(Place& place, const Limits& limits, float screen_width, float screen_height, float pointer_x, float pointer_y,
			const Snapping& snapping) const
		{
			const auto part_of = [](float at, float room) { return std::max(std::min(at / std::max(room, 1.0f), 1.0f), 0.0f); };
			if (part == Part::TITLE) {
				float x = pointer_x - held_x, y = pointer_y - held_y;
				Snap(x, y, start.width, start.height, screen_width, screen_height, snapping);
				place.x = part_of(x, screen_width - start.width);
				place.y = part_of(y, screen_height - start.height);
				return;
			}
			// The corner at the top left stays where it is.
			const auto fit = [](float size, float min, float max, float room) {
				return std::max(std::min({ std::round(size), max, std::floor(room) }), min);
			};
			if (part == Part::RIGHT || part == Part::CORNER)
				place.width = fit(SnapEdge(pointer_x + held_x, true, screen_width, snapping) - start.x, limits.min_width, limits.max_width, screen_width - EDGE - start.x);
			if (part == Part::BOTTOM || part == Part::CORNER)
				place.height = fit(SnapEdge(pointer_y + held_y, false, screen_height, snapping) - start.y, limits.min_height, limits.max_height, screen_height - EDGE - start.y);
			place.x = part_of(start.x, screen_width - place.width);
			place.y = part_of(start.y, screen_height - place.height);
		}
	}

	namespace
	{
		// The sizes of a window that a plugin doesn't give.
		constexpr float WIDTH = 520, HEIGHT = 360, MIN_WIDTH = 240, MIN_HEIGHT = 160, MAX_SIZE = 100000;

		MenuWindow::Limits LimitsOf(const WindowOptions& options)
		{
			const float width = options.width > 0 ? options.width : WIDTH, height = options.height > 0 ? options.height : HEIGHT;
			if (!options.resizable)
				return { width, height, width, height, false };
			const float min_width = options.min_width > 0 ? options.min_width : std::min(MIN_WIDTH, width);
			const float min_height = options.min_height > 0 ? options.min_height : std::min(MIN_HEIGHT, height);
			return { min_width, min_height, options.max_width > 0 ? std::max(options.max_width, min_width) : MAX_SIZE,
				options.max_height > 0 ? std::max(options.max_height, min_height) : MAX_SIZE, true };
		}
	}

	MenuWindows::MenuWindows(Manager& manager, std::filesystem::path path)
		: manager(manager)
		, path(std::move(path))
	{
		Load();
	}

	void MenuWindows::Load()
	{
		std::string json;
		if (!ReadFile(path, json))
			return;
		rapidjson::Document document;
		document.Parse<rapidjson::kParseCommentsFlag | rapidjson::kParseTrailingCommasFlag>(json.c_str());
		// The windows are just where they were at first then.
		if (document.HasParseError() || !document.IsObject())
			return;
		for (const auto& member : document.GetObject()) {
			const auto& value = member.value;
			if (!value.IsObject())
				continue;
			MenuWindow::Place place;
			const auto read = [&](const char* name, float& to, float max, float min = 0) {
				const auto it = value.FindMember(name);
				if (it != value.MemberEnd() && it->value.IsNumber())
					to = static_cast<float>(std::max<double>(std::min<double>(it->value.GetDouble(), max), min));
			};
			read("x", place.x, 1, -1);
			read("y", place.y, 1, -1);
			read("width", place.width, MAX_SIZE);
			read("height", place.height, MAX_SIZE);
			places[member.name.GetString()] = place;
		}
	}

	void MenuWindows::Save()
	{
		rapidjson::StringBuffer buffer;
		rapidjson::PrettyWriter<rapidjson::StringBuffer> writer(buffer);
		writer.SetIndent('\t', 1);
		writer.SetMaxDecimalPlaces(3);
		writer.StartObject();
		for (const auto& [name, place] : places) {
			writer.Key(name.c_str());
			writer.StartObject();
			writer.Key("x");
			writer.Double(place.x);
			writer.Key("y");
			writer.Double(place.y);
			writer.Key("width");
			writer.Double(place.width);
			writer.Key("height");
			writer.Double(place.height);
			writer.EndObject();
		}
		writer.EndObject();

		std::error_code ec;
		std::filesystem::create_directories(path.parent_path(), ec);
		std::ofstream file(path, std::ios::binary | std::ios::trunc);
		file << buffer.GetString() << '\n';
		file.close();
		if (!file)
			manager.Engine().Print("Couldn't save " + path.u8string() + ", so the places of the menus won't be remembered.\n");
	}

	bool MenuWindows::Dragging() const
	{
		return held && manager.GetMouse().Owner() == held->key.first && manager.GetMouse().Held(K_MOUSE1);
	}

	void MenuWindows::StopDrag()
	{
		held.reset();
		Save();
	}

	bool MenuWindows::Begin(const Plugin& plugin, const WindowOptions& options, Canvas::Area& inside, Canvas::Area& title_area)
	{
		if (!plugin.menu_is_open || plugin.hud_hidden)
			return false;
		const Key key{ &plugin, options.name };
		const auto same = [&](const Window& window) { return window.key == key; };
		// A second time in the same frame, such as for another view, replaces the first one.
		drawing.erase(std::remove_if(drawing.begin(), drawing.end(), same), drawing.end());

		auto& tools = manager.GetMenuTools();
		tools.Update();
		const float scale = tools.Scale(), screen_width = tools.Width(), screen_height = tools.Height();
		if (screen_width <= 0 || screen_height <= 0)
			return false;
		const auto saved_as = options.name.empty() ? plugin.info.name : plugin.info.name + "/" + options.name;
		// The plugin gives the sizes of the room inside, so that they fit with any size of the text.
		const float title = MenuWindow::TitleHeight(tools);
		const float footer = options.footer ? MenuWindow::FooterHeight(tools) : 0;
		auto limits = LimitsOf(options);
		limits.min_height += title + footer;
		limits.max_height += title + footer;

		MenuWindow::Place place;
		const auto found = places.find(saved_as);
		if (found != places.end()) {
			place = found->second;
			if (place.height > 0)
				place.height += title + footer;
		}
		// A window that the player can't resize always has the size that the plugin gives.
		if (!limits.resizable || place.width <= 0 || place.height <= 0) {
			place.width = options.width > 0 ? options.width : WIDTH;
			place.height = (options.height > 0 ? options.height : HEIGHT) + title + footer;
		}

		float pointer_x = -1, pointer_y = -1;
		int x, y;
		if (manager.GetMouse().Position(plugin, x, y)) {
			pointer_x = x / scale;
			pointer_y = y / scale;
		}
		if (held && held->key == key) {
			if (Dragging()) {
				held->limits = limits;
				const auto part = held->drag.part;
				const float before_width = place.width, before_height = place.height;
				held->drag.Apply(place, limits, screen_width, screen_height, pointer_x, pointer_y,
					tools.Snapping(manager.GetMenuPins().Areas()));
				tools.Keep(place, held->drag, "window:" + saved_as);
				auto& kept = places[saved_as];
				kept = { place.x, place.y, before_width, before_height - title - footer };
				// A size that is only smaller because of the screen isn't kept.
				if (part == MenuWindow::Part::RIGHT || part == MenuWindow::Part::CORNER)
					kept.width = place.width;
				if (part == MenuWindow::Part::BOTTOM || part == MenuWindow::Part::CORNER)
					kept.height = place.height - title - footer;
			} else {
				StopDrag();
			}
		}

		const float bar = tools.BarHeight();
		auto area = MenuWindow::Layout(place, limits, screen_width, screen_height, bar > 0 ? bar + tools.settings.values.top_bar_gap : 0,
			static_cast<float>(tools.settings.values.menu_start_x), static_cast<float>(tools.settings.values.menu_start_y));
		const float kept_y = area.y;
		tools.Top("window:" + saved_as, kept_y);
		area.y = std::max(std::min(area.y + tools.Shift(bar), screen_height - area.height), 0.0f);
		title_area = MenuWindow::TitleRoom(area, title, options.title_room);
		MenuWindow::DrawTitle(tools.Open(plugin), tools, area, options.title, title_area.width, pointer_x, pointer_y);
		drawing.push_back({ key, saved_as, area, title, title_area.width, limits.resizable, options.footer, false, kept_y });
		inside = { area.x, area.y + title, area.width, std::max(area.height - title - footer, 0.0f) };
		return true;
	}

	void MenuWindows::End(const Plugin& plugin, const std::string& help)
	{
		const auto window = std::find_if(drawing.rbegin(), drawing.rend(), [&](const Window& window) { return window.key.first == &plugin && !window.ended; });
		if (window == drawing.rend())
			return;
		window->ended = true;
		auto& tools = manager.GetMenuTools();
		const auto canvas = tools.Find(plugin);
		if (!canvas)
			return;
		float pointer_x = -1, pointer_y = -1;
		int x, y;
		if (manager.GetMouse().Position(plugin, x, y)) {
			pointer_x = x / tools.Scale();
			pointer_y = y / tools.Scale();
		}
		if (window->footer)
			MenuWindow::DrawFooter(*canvas, tools, window->area, help);
		MenuWindow::DrawFrame(*canvas, tools, window->area, window->resizable, pointer_x, pointer_y);
	}

	bool MenuWindows::TakeClick(int code)
	{
		const auto owner = manager.GetMouse().Owner();
		int x, y;
		if (code != K_MOUSE1 || !owner || !owner->menu_is_open || !manager.GetMouse().Place(x, y))
			return false;
		const float scale = manager.GetMenuTools().Scale();
		const float pointer_x = x / scale, pointer_y = y / scale;
		// The last one is on top.
		for (auto window = shown.rbegin(); window != shown.rend(); ++window) {
			if (window->key.first != owner)
				continue;
			const auto part = MenuWindow::PartAt(window->area, window->title_height, window->title_room, window->resizable, pointer_x, pointer_y);
			if (part == MenuWindow::Part::NONE)
				continue;
			if (part == MenuWindow::Part::INSIDE)
				return false;
			if (part == MenuWindow::Part::CLOSE) {
				manager.CloseMenu(*owner);
				return true;
			}
			// The limits are set again at the next drawing.
			held = Held{ window->key, window->saved_as, MenuWindow::Drag::Start(part, window->area, pointer_x, pointer_y), {} };
			held->drag.kept_y = window->kept_y;
			return true;
		}
		return false;
	}

	void MenuWindows::EndFrame()
	{
		shown = std::move(drawing);
		drawing.clear();
		// The button may be released after the window is gone.
		if (held && !Dragging())
			StopDrag();
	}

	void MenuWindows::ResetPlaces()
	{
		held.reset();
		for (auto& [name, place] : places)
			place.x = place.y = -1;
		Save();
	}

	std::vector<Canvas::Area> MenuWindows::Areas() const
	{
		std::vector<Canvas::Area> areas;
		for (const auto& window : shown)
			areas.push_back(window.area);
		return areas;
	}

	void MenuWindows::Forget(const Plugin& plugin)
	{
		const auto of = [&](const Window& window) { return window.key.first == &plugin; };
		drawing.erase(std::remove_if(drawing.begin(), drawing.end(), of), drawing.end());
		shown.erase(std::remove_if(shown.begin(), shown.end(), of), shown.end());
		if (held && held->key.first == &plugin)
			StopDrag();
	}
}
// [Plugins] Added end.
