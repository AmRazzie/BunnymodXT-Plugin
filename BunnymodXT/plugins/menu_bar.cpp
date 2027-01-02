// [Plugins] Added start: this whole file is new, it isn't in the original Bunnymod XT.
#include "../stdafx.hpp"

#include "menu_bar.hpp"

namespace Plugins
{
	namespace
	{
		bool Has(const Canvas::Area& area, float x, float y)
		{
			return x >= area.x && x < area.x + area.width && y >= area.y && y < area.y + area.height;
		}
	}

	void MenuBar::Draw()
	{
		targets.clear();
		bar = list = {};
		const auto current = manager.CurrentMenu();
		const auto screen = manager.Engine().Screen();
		if (!current || !manager.GetMenuTools().settings.values.top_bar || screen.width <= 0 || screen.height <= 0) {
			more = false;
			return;
		}

		auto& tools = manager.GetMenuTools();
		tools.Update();
		const auto& look = tools.settings.values;
		scale = tools.Scale();
		auto drawing = tools.Start();
		auto& canvas = drawing.canvas;

		float pointer_x = -1, pointer_y = -1;
		int x, y;
		if (manager.GetMouse().Place(x, y)) {
			pointer_x = x / scale;
			pointer_y = y / scale;
		}

		const float alpha = look.top_bar_opacity < 0 ? tools.Background().a : std::max(look.top_bar_opacity, static_cast<int>(MenuSettings::MIN_OPACITY)) / 100.0f;
		const Color back = { 13 / 255.0f, 14 / 255.0f, 17 / 255.0f, alpha };
		const Color chosen = { back.r + (look.accent.r - back.r) * 0.2f, back.g + (look.accent.g - back.g) * 0.2f,
			back.b + (look.accent.b - back.b) * 0.2f, 1 };
		constexpr float PAD = 12, EDGE = 6;
		const auto font = Font::MEDIUM_BOLD;
		const float height = tools.BarHeight(), width = screen.width / scale;
		bar = { 0, 0, width, height };
		canvas.Fill(bar, back);
		canvas.Fill({ 0, height - 1, width, 1 }, MenuTools::DIVIDER);

		const auto text = [&](const Canvas::Area& area, const std::string& name, const Color& color) {
			canvas.Text(area, name, font, color, Canvas::Align::MIDDLE);
		};

		// Close and its key, at the right.
		const float close_width = canvas.TextWidth("Close", font), key_width = canvas.TextWidth("Esc", font);
		const Canvas::Area close = { width - close_width - key_width - 8 - 2 * PAD, 0, close_width + key_width + 8 + 2 * PAD, height };
		if (Has(close, pointer_x, pointer_y))
			canvas.Fill(close, look.control);
		text({ close.x + PAD, 0, close_width, height }, "Close", look.text);
		text({ close.x + PAD + close_width + 8, 0, key_width, height }, "Esc", look.accent);
		targets.push_back({ close, Target::Kind::CLOSE, {} });

		const auto items = manager.MenuItems();
		std::vector<float> widths;
		float all = 0;
		for (const auto& item : items) {
			widths.push_back(std::min(canvas.TextWidth(item.title, font) + 2 * PAD, 200.0f));
			all += widths.back();
		}
		const float room = std::max(close.x - EDGE - PAD, 0.0f);
		const float more_width = canvas.TextWidth("More", font) + 2 * PAD;
		size_t shown = items.size();
		if (all > room) {
			float used = more_width;
			shown = 0;
			while (shown < items.size() && used + widths[shown] <= room)
				used += widths[shown++];
		} else {
			more = false;
		}

		const auto tab = [&](const Canvas::Area& area, const std::string& name, bool active, Target::Kind kind, const Manager::MenuItem& item) {
			if (active) {
				canvas.Fill(area, chosen);
				canvas.Fill({ area.x, area.y + area.height - 2, area.width, 2 }, look.accent);
			} else if (Has(area, pointer_x, pointer_y)) {
				canvas.Fill(area, look.control);
			}
			canvas.Text({ area.x + 4, area.y, area.width - 8, area.height }, name, font, active ? look.accent : look.text, Canvas::Align::MIDDLE);
			targets.push_back({ area, kind, item });
		};

		float left = EDGE;
		for (size_t i = 0; i < shown; ++i) {
			tab({ left, 0, widths[i], height }, items[i].title, items[i].plugin == current, Target::Kind::MENU, items[i]);
			left += widths[i];
		}
		if (shown < items.size()) {
			bool inside = false;
			float list_width = more_width;
			for (size_t i = shown; i < items.size(); ++i) {
				inside = inside || items[i].plugin == current;
				list_width = std::max(list_width, widths[i]);
			}
			tab({ left, 0, more_width, height }, "More", inside, Target::Kind::MORE, {});
			if (more) {
				const float row = static_cast<float>(look.RowHeight());
				list = { std::max(std::min(left, width - list_width), 0.0f), height, list_width, row * (items.size() - shown) };
				canvas.Fill(list, back);
				for (size_t i = shown; i < items.size(); ++i)
					tab({ list.x, list.y + row * (i - shown), list.width, row }, items[i].title, items[i].plugin == current, Target::Kind::MENU, items[i]);
				canvas.Border(list, look.border);
			}
		}
		tools.Show(drawing);
	}

	bool MenuBar::TakeClick(int code)
	{
		const auto current = manager.CurrentMenu();
		int x, y;
		if (!current || targets.empty() || !manager.GetMouse().Place(x, y))
			return false;
		const float pointer_x = x / scale, pointer_y = y / scale;
		if (!Has(bar, pointer_x, pointer_y) && !Has(list, pointer_x, pointer_y)) {
			// A click next to the open list only closes it.
			return std::exchange(more, false);
		}
		if (code != K_MOUSE1)
			return true;

		const auto target = std::find_if(targets.rbegin(), targets.rend(), [&](const Target& target) { return Has(target.area, pointer_x, pointer_y); });
		if (target == targets.rend()) {
			more = false;
			return true;
		}
		const auto found = *target;
		more = found.kind == Target::Kind::MORE && !more;
		if (found.kind == Target::Kind::CLOSE) {
			manager.CloseMenus(nullptr);
		} else if (found.kind == Target::Kind::MENU && found.item.plugin != current) {
			manager.GetMouse().KeepPlace();
			manager.CloseMenus(found.item.plugin);
			// The same as when the player types it. It runs after the others have closed theirs.
			manager.Engine().RunCommand(found.item.command);
		}
		return true;
	}
}
// [Plugins] Added end.
