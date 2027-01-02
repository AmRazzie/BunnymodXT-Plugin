// [Plugins] Added start: this whole file is new, it isn't in the original Bunnymod XT.
#include "../stdafx.hpp"

#include "menu_tools.hpp"

namespace Plugins
{
	const Color MenuTools::DIVIDER = { 53 / 255.0f, 56 / 255.0f, 61 / 255.0f, 1 };
	const Color MenuTools::BAD = { 1, 148 / 255.0f, 139 / 255.0f, 1 };

	MenuTools::MenuTools(IEngine& engine, const std::filesystem::path& folder)
		: settings(engine, folder / "menus.json")
		, engine(engine)
	{
	}

	void MenuTools::Update(bool at_once)
	{
		const auto now = std::chrono::steady_clock::now();
		if (changing || (!at_once && last_check && now - *last_check < std::chrono::seconds(1)))
			return;
		last_check = now;
		settings.Update();
	}

	float MenuTools::Scale() const
	{
		const auto screen = engine.Screen();
		return settings.values.size ? settings.values.size / 100.0f : MenuScale(screen.width, screen.height);
	}

	Color MenuTools::Background() const
	{
		auto color = settings.values.background;
		color.a = settings.values.opacity / 100.0f;
		return color;
	}

	Canvas::Style MenuTools::Style(bool pinned) const
	{
		const auto& look = settings.values;
		const int main = pinned ? look.pinned_opacity : look.opacity;
		const auto alpha = [main](int share) {
			return std::max(std::min(main * share / 100.0f, static_cast<float>(MenuSettings::MAX_OPACITY)), static_cast<float>(MenuSettings::MIN_OPACITY)) / 100;
		};
		return { Background(), look.title, alpha(100), alpha(pinned ? look.pinned_header_share : look.header_share),
			alpha(pinned ? look.pinned_button_share : look.button_share), static_cast<float>(look.corner_roundness) };
	}

	std::optional<float> MenuTools::Highest(const std::string& without) const
	{
		std::optional<float> highest;
		// The ones of this frame are newer.
		for (const auto list : { &tops, &last_tops })
			for (const auto& [name, y] : *list)
				if (name != without && (list == &tops || !tops.count(name)))
					highest = highest ? std::min(*highest, y) : y;
		return highest;
	}

	float MenuTools::Shift(float bar, const std::string& without) const
	{
		const auto highest = Highest(without);
		return bar > 0 && highest ? std::max(bar + settings.values.top_bar_gap - *highest, 0.0f) : 0.0f;
	}

	float MenuTools::WithoutBar(const std::string& name, float y, float height, float bar) const
	{
		if (bar <= 0)
			return y;
		const float gap = static_cast<float>(settings.values.top_bar_gap);
		// As close to the bar as it goes is the top, so that it goes back there when the bar is hidden.
		if (y <= bar + gap + 0.5f) {
			const auto highest = Highest(name);
			return highest ? std::min(gap, *highest) : gap;
		}
		// At the bottom of the screen it stays at the bottom.
		return y >= Height() - height - 0.5f ? y : y - Shift(bar, name);
	}

	void MenuTools::Keep(MenuWindow::Place& place, const MenuWindow::Drag& drag, const std::string& name) const
	{
		const float height = drag.part == MenuWindow::Part::TITLE ? drag.start.height : place.height;
		const float room = std::max(Height() - height, 1.0f);
		const float y = place.y * room;
		// A click or a change of the size doesn't move it.
		const float kept = std::abs(y - drag.start.y) < 0.5f ? drag.kept_y : WithoutBar(name, y, height, BarHeight());
		place.y = std::max(std::min(kept / room, 1.0f), 0.0f);
	}

	MenuWindow::Snapping MenuTools::Snapping(std::vector<Canvas::Area> others) const
	{
		const auto& look = settings.values;
		return { static_cast<float>(look.grid_size), look.snap ? static_cast<float>(look.snap_distance) : 0.0f,
			BarHeight() > 0 ? BarHeight() + look.top_bar_gap : 0.0f, std::move(others) };
	}

	std::shared_ptr<const Atlas> MenuTools::GetAtlas()
	{
		const float scale = Scale();
		const int text_size = settings.values.text_size;
		if (!atlas || atlas->Scale() != scale || atlas->TextSize() != text_size) {
			atlas = std::make_shared<const Atlas>(scale, text_size);
			++version;
		}
		return atlas;
	}

	float MenuTools::TextWidth(const std::string& text, Font font)
	{
		return Canvas(*GetAtlas()).TextWidth(text, font);
	}

	MenuTools::Drawing MenuTools::Start()
	{
		const auto now = GetAtlas();
		return { now, version, Canvas(*now) };
	}

	void MenuTools::Show(Drawing& drawing)
	{
		if (!drawing.canvas.Vertices().empty())
			engine.DrawPicture(drawing.atlas->GetPicture(), drawing.version, drawing.canvas.Vertices());
		drawing.canvas.Clear();
	}

	Canvas& MenuTools::Open(const Plugin& plugin)
	{
		const auto pin = pins.find(&plugin);
		if (pin != pins.end())
			return pin->second.canvas;
		auto it = drawings.find(&plugin);
		if (it == drawings.end()) {
			Update();
			it = drawings.emplace(&plugin, Start()).first;
			it->second.canvas.SetStyle(Style(false));
		}
		return it->second.canvas;
	}

	void MenuTools::BeginPin(const Plugin& plugin)
	{
		auto drawing = Start();
		drawing.canvas.SetStyle(Style(true));
		pins.erase(&plugin);
		pins.emplace(&plugin, std::move(drawing));
	}

	std::shared_ptr<MenuTools::Drawing> MenuTools::EndPin(const Plugin& plugin)
	{
		const auto it = pins.find(&plugin);
		if (it == pins.end())
			return nullptr;
		auto drawing = std::make_shared<Drawing>(std::move(it->second));
		pins.erase(it);
		return drawing;
	}

	Canvas* MenuTools::Find(const Plugin& plugin)
	{
		const auto pin = pins.find(&plugin);
		if (pin != pins.end())
			return &pin->second.canvas;
		const auto it = drawings.find(&plugin);
		return it != drawings.end() ? &it->second.canvas : nullptr;
	}

	void MenuTools::Show(const Plugin& plugin)
	{
		const auto it = drawings.find(&plugin);
		if (it != drawings.end())
			Show(it->second);
	}

	void MenuTools::Close(const Plugin& plugin, bool show)
	{
		if (show)
			Show(plugin);
		drawings.erase(&plugin);
	}

	float MenuNumber(double number)
	{
		constexpr double MOST = 100000;
		return number == number ? static_cast<float>(std::max(std::min(number, MOST), -MOST)) : 0;
	}

	bool ColorByName(const MenuTools& tools, const std::string& name, Color& color)
	{
		const auto& look = tools.settings.values;
		if (name.empty() || name[0] == '#') {
			if (name.size() != 9)
				return ColorFromText(name, color);
			if (!ColorFromText(name.substr(0, 7), color) || !std::isxdigit(static_cast<unsigned char>(name[7])) || !std::isxdigit(static_cast<unsigned char>(name[8])))
				return false;
			color.a = std::strtoul(name.c_str() + 7, nullptr, 16) / 255.0f;
			return true;
		}
		const std::pair<const char*, Color> colors[] = {
			{ "accent", look.accent }, { "background", tools.Background() }, { "title", look.title }, { "control", look.control }, { "text", look.text },
			{ "gray_text", look.gray_text }, { "border", look.border }, { "divider", MenuTools::DIVIDER }, { "error", MenuTools::BAD },
		};
		for (const auto& [known, value] : colors)
			if (name == known) {
				color = value;
				return true;
			}
		return false;
	}

	Font FontByName(const std::string& name)
	{
		return name == "normal" ? Font::MEDIUM : name == "bold" ? Font::MEDIUM_BOLD : name == "small" ? Font::SMALL : name == "small_bold" ? Font::SMALL_BOLD
			: name == "title" ? Font::TITLE : name == "large" ? Font::LARGE : Font::COUNT;
	}

	Icon IconByName(const std::string& name)
	{
		static constexpr const char* NAMES[] = {
			"close", "down", "pin", "lock", "unlock", "play", "pause", "back", "forward", "previous", "next", "folder", "record", "plus", "minus", "check",
		};
		static_assert(std::size(NAMES) == static_cast<size_t>(Icon::COUNT));
		return static_cast<Icon>(std::find(std::begin(NAMES), std::end(NAMES), name) - std::begin(NAMES));
	}
}
// [Plugins] Added end.
