// [Plugins] Added start: this whole file is new, it isn't in the original Bunnymod XT.
#include "../stdafx.hpp"

#include "menu_settings.hpp"

#include <vector>

#include <rapidjson/document.h>
#include <rapidjson/error/en.h>

#include "plugin.hpp"

namespace Plugins
{
	namespace
	{
		struct Number
		{
			const char* name;
			int MenuSettings::* value;
			int min, max;
			const char* about;
		};
		constexpr Number NUMBERS[] = {
			{ "size", &MenuSettings::size, 0, MenuSettings::MAX_SIZE, "The size of the menus in percent, from 75 to 300 in steps of 25. 0 fits your resolution." },
			{ "text_size", &MenuSettings::text_size, MenuSettings::MIN_TEXT, MenuSettings::MAX_TEXT, "The size of the text, from 10 to 20." },
			{ "row_height", &MenuSettings::row_height, MenuSettings::MIN_ROW, MenuSettings::MAX_ROW, "The height of each row, from 18 to 60. Rows are always high enough for the text." },
			{ "opacity", &MenuSettings::opacity, MenuSettings::MIN_OPACITY, MenuSettings::MAX_OPACITY, "How solid the menus are, from 5 to 100 percent. The lower, the more you see the game through them." },
			{ "pinned_opacity", &MenuSettings::pinned_opacity, MenuSettings::MIN_OPACITY, MenuSettings::MAX_OPACITY, "The same for pinned menus." },
			{ "header_share", &MenuSettings::header_share, 0, MenuSettings::MAX_SHARE, "How solid headers are, in percent of opacity. 100 is like the background and lower is more see-through.\n\t// For example, 50 with an opacity of 80 gives headers an opacity of 40. Text is always solid." },
			{ "button_share", &MenuSettings::button_share, 0, MenuSettings::MAX_SHARE, "The same for buttons, such as 120 for buttons that are more solid than the background." },
			{ "pinned_header_share", &MenuSettings::pinned_header_share, 0, MenuSettings::MAX_SHARE, "How solid the headers of pinned menus are, in percent of pinned_opacity." },
			{ "pinned_button_share", &MenuSettings::pinned_button_share, 0, MenuSettings::MAX_SHARE, "The same for their buttons." },
			{ "corner_roundness", &MenuSettings::corner_roundness, 0, MenuSettings::MAX_ROUNDNESS, "How round the corners of menus and buttons are, from 0 (square) to 14." },
			{ "grid_size", &MenuSettings::grid_size, 0, MenuSettings::MAX_GRID, "Menus that you drag stay on a grid of this size. 0 is no grid." },
			{ "snap", &MenuSettings::snap, 0, 1, "1 makes dragged menus stick to the edges of the screen and of each other, and 0 doesn't." },
			{ "snap_distance", &MenuSettings::snap_distance, 0, MenuSettings::MAX_SNAP, "How close a menu has to be to stick." },
			{ "menu_start_x", &MenuSettings::menu_start_x, 0, MenuSettings::MAX_START, "Where full menus are until you move them: this far from the left and from below the top bar." },
			{ "menu_start_y", &MenuSettings::menu_start_y, 0, MenuSettings::MAX_START, "" },
			{ "pin_start_x", &MenuSettings::pin_start_x, 0, MenuSettings::MAX_START, "Where pinned menus are until you move them, from the right and from the top. More of them are placed side by side." },
			{ "pin_start_y", &MenuSettings::pin_start_y, 0, MenuSettings::MAX_START, "" },
			{ "top_bar", &MenuSettings::top_bar, 0, 1, "1 shows the bar at the top while a menu is open, and 0 doesn't." },
			{ "top_bar_height", &MenuSettings::top_bar_height, MenuSettings::MIN_BAR, MenuSettings::MAX_BAR, "" },
			{ "top_bar_opacity", &MenuSettings::top_bar_opacity, -1, MenuSettings::MAX_OPACITY, "From 5 to 100, or -1 for the same as opacity." },
			{ "top_bar_gap", &MenuSettings::top_bar_gap, 0, MenuSettings::MAX_GAP, "The least room between the top bar and menus. If a menu is closer, all of them move down while the bar shows." },
			{ "width", &MenuSettings::width, MenuSettings::MIN_WIDTH, MenuSettings::MAX_WIDTH, "The width of the Plugins menu. You can also pull its edges with the mouse." },
			{ "height", &MenuSettings::height, MenuSettings::MIN_HEIGHT, MenuSettings::MAX_HEIGHT, "" },
			{ "cursor_size", &MenuSettings::cursor_size, MenuSettings::MIN_CURSOR, MenuSettings::MAX_CURSOR, "The size of the cursor in percent, from 50 to 300." },
		};
		struct Decimal
		{
			const char* name;
			float MenuSettings::* value;
			float min, max;
			const char* about;
		};
		constexpr Decimal DECIMALS[] = {
			{ "cursor_speed", &MenuSettings::cursor_speed, MenuSettings::MIN_SPEED, MenuSettings::MAX_SPEED, "How fast the cursor moves, from 0.1 to 10." },
			{ "x", &MenuSettings::x, -1, 1, "Where you have put the Plugins menu: 0 is left and 1 is right. -1 is where all menus start." },
			{ "y", &MenuSettings::y, -1, 1, "0 is at the top and 1 at the bottom." },
		};
		struct Colored
		{
			const char* name;
			Color MenuSettings::* value;
			const char* about;
		};
		constexpr Colored COLORS[] = {
			{ "accent_color", &MenuSettings::accent, "Selected things, switches and sliders." },
			{ "background_color", &MenuSettings::background, "" },
			{ "title_color", &MenuSettings::title, "" },
			{ "control_color", &MenuSettings::control, "Buttons and the empty part of sliders." },
			{ "text_color", &MenuSettings::text, "" },
			{ "gray_text_color", &MenuSettings::gray_text, "Explanations and less important text." },
			{ "border_color", &MenuSettings::border, "The line around menus." },
		};

		// Starts the title of each section of the file.
		constexpr char SECTION[] = "// ---- ";
		constexpr char FIRST_LINE[] = "// How the menus of the plugin system look.";

		int ToByte(float value)
		{
			return static_cast<int>(std::lround(value * 255));
		}

		std::string ToText(const Color& color)
		{
			char text[8];
			std::snprintf(text, sizeof(text), "#%02X%02X%02X", ToByte(color.r), ToByte(color.g), ToByte(color.b));
			return text;
		}
	}

	bool ColorFromText(const std::string& text, Color& color)
	{
		if (text.size() != 7 || text[0] != '#' || !std::all_of(text.begin() + 1, text.end(), [](unsigned char c) { return std::isxdigit(c); }))
			return false;
		const auto number = std::strtoul(text.c_str() + 1, nullptr, 16);
		color = { (number >> 16 & 0xFF) / 255.0f, (number >> 8 & 0xFF) / 255.0f, (number & 0xFF) / 255.0f, 1 };
		return true;
	}


	bool MenuSettings::operator==(const MenuSettings& other) const
	{
		const auto same = [&](const auto& list) {
			return std::all_of(std::begin(list), std::end(list), [&](const auto& item) { return this->*item.value == other.*item.value; });
		};
		return same(NUMBERS) && same(DECIMALS)
			&& std::all_of(std::begin(COLORS), std::end(COLORS), [&](const auto& item) { return ToText(this->*item.value) == ToText(other.*item.value); });
	}

	MenuSettingsFile::MenuSettingsFile(IEngine& engine, std::filesystem::path path)
		: path(std::move(path))
		, engine(engine)
	{
	}

	bool MenuSettingsFile::Changed()
	{
		std::error_code ec;
		const auto new_time = std::filesystem::last_write_time(path, ec);
		const bool now = !ec;
		const auto new_size = now ? std::filesystem::file_size(path, ec) : 0;
		if (now == exists && (!now || (new_time == time && new_size == size)))
			return false;
		exists = now;
		time = now ? new_time : std::filesystem::file_time_type{};
		size = new_size;
		return true;
	}

	void MenuSettingsFile::Update()
	{
		if (Changed() && exists)
			Read();
		if (!exists && !save_failed) {
			// A new one always has everything, so that the player sees what can be changed.
			broken = false;
			saved = values;
			saved.size = -1;
			Save();
		}
	}

	void MenuSettingsFile::Read()
	{
		std::string json;
		if (!ReadFile(path, json))
			return;
		rapidjson::Document document;
		document.Parse<rapidjson::kParseCommentsFlag | rapidjson::kParseTrailingCommasFlag>(json.c_str());
		broken = document.HasParseError() || !document.IsObject();
		if (broken) {
			const auto end = json.begin() + std::min(document.GetErrorOffset(), json.size());
			engine.Print("The menus keep their old settings, because " + path.filename().u8string() + " has a mistake near line "
				+ std::to_string(1 + std::count(json.begin(), end, '\n')) + ".\n");
			return;
		}

		// What isn't in the file has its normal value, so the player can delete lines.
		values = {};
		const auto find = [&](const char* name) -> const rapidjson::Value* {
			const auto it = document.FindMember(name);
			return it != document.MemberEnd() ? &it->value : nullptr;
		};
		std::string wrong;
		for (const auto& number : NUMBERS)
			if (const auto value = find(number.name)) {
				if (value->IsNumber())
					values.*number.value = static_cast<int>(std::lround(std::max<double>(std::min<double>(value->GetDouble(), number.max), number.min)));
				else
					wrong = number.name;
			}
		for (const auto& number : DECIMALS)
			if (const auto value = find(number.name)) {
				if (value->IsNumber())
					values.*number.value = static_cast<float>(std::max<double>(std::min<double>(value->GetDouble(), number.max), number.min));
				else
					wrong = number.name;
			}
		for (const auto& color : COLORS)
			if (const auto value = find(color.name))
				if (!value->IsString() || !ColorFromText(value->GetString(), values.*color.value))
					wrong = color.name;
		// Text and pictures are only sharp in these sizes.
		if (values.size > 0)
			values.size = std::max(static_cast<int>(std::lround(static_cast<float>(values.size) / MenuSettings::SIZE_STEP)) * MenuSettings::SIZE_STEP, static_cast<int>(MenuSettings::MIN_SIZE));
		if (!wrong.empty())
			engine.Print("The value of " + wrong + " in " + path.filename().u8string() + " isn't right, so it has its normal value.\n");
		// Files from before the sliders were turned around say how see-through things are, where 0 is solid.
		// They are turned into how solid things are, so that the menus look the same.
		const auto old_number = [&](const char* name, int normal) {
			const auto value = find(name);
			return value && value->IsNumber() ? static_cast<int>(std::lround(std::max(std::min(value->GetDouble(), 95.0), -1.0))) : normal;
		};
		const bool see_through = !find("opacity") && !find("pinned_opacity") && (find("transparency") || find("pinned_transparency"));
		if (see_through) {
			const auto turn = [&](const char* name, int& opacity, int& header, int& button) {
				const int old = std::max(old_number(name, 4), 0);
				opacity = 100 - old;
				// The shares were of the transparency, and are now of the opacity.
				for (int* share : { &header, &button }) {
					const double part = 100 - std::min(old * *share / 100.0, 95.0);
					*share = std::min(static_cast<int>(std::lround(part * 100 / opacity)), static_cast<int>(MenuSettings::MAX_SHARE));
				}
			};
			turn("transparency", values.opacity, values.header_share, values.button_share);
			turn("pinned_transparency", values.pinned_opacity, values.pinned_header_share, values.pinned_button_share);
			const int bar = old_number("top_bar_transparency", -1);
			values.top_bar_opacity = bar < 0 ? -1 : 100 - bar;
		}
		saved = values;
		// A file from before pinned menus. Its places for the Plugins menu were the normal ones if nobody moved it, and
		// it's written again so that the player sees the new settings.
		const bool before_pins = !find("pinned_transparency") && !find("pinned_opacity");
		if (before_pins && std::abs(values.x - 0.03f) < 0.0005f && std::abs(values.y - 0.15f) < 0.0005f)
			values.x = values.y = -1;
		// A file that the menus wrote before it had sections gets them too.
		if (before_pins || see_through || (json.rfind(FIRST_LINE, 0) == 0 && json.find(SECTION) == std::string::npos)) {
			saved.size = -1;
			Save();
		}
	}

	void MenuSettingsFile::Save()
	{
		if (values == saved || broken)
			return;
		// The player may have saved the file a moment ago, and that is newer than what the menu has changed.
		if (Changed() && exists) {
			Read();
			return;
		}

		std::ostringstream text;
		text.imbue(std::locale::classic());
		text << FIRST_LINE << " You can change this while the game is running.\n"
			"// The changes show when you save the file. Delete the file to get the normal settings back.\n{\n";
		// In sections, so that the player finds things. Every setting is in exactly one of them.
		struct Section
		{
			const char* title;
			std::vector<const char*> names;
		};
		const Section sections[] = {
			{ "All menus", { "size", "text_size", "row_height", "corner_roundness", "cursor_size", "cursor_speed" } },
			{ "Full menus", { "opacity", "header_share", "button_share", "menu_start_x", "menu_start_y" } },
			{ "Pinned menus", { "pinned_opacity", "pinned_header_share", "pinned_button_share", "pin_start_x", "pin_start_y" } },
			{ "Top bar", { "top_bar", "top_bar_height", "top_bar_opacity", "top_bar_gap" } },
			{ "Dragging menus", { "snap", "snap_distance", "grid_size" } },
			{ "The Plugins menu", { "width", "height", "x", "y" } },
			{ "Colors", { "accent_color", "background_color", "title_color", "control_color", "border_color", "text_color", "gray_text_color" } },
		};
		bool first = true;
		const auto line = [&](const char* name, const char* about, const auto& value) {
			text << (first ? "" : ",\n");
			first = false;
			if (*about)
				text << "\t// " << about << '\n';
			text << "\t\"" << name << "\": " << value;
		};
		for (const auto& section : sections) {
			// The comma comes before the title of the next section.
			text << (first ? "" : ",\n\n") << "\t" << SECTION << section.title << " ----\n";
			first = true;
			for (const std::string name : section.names) {
				for (const auto& number : NUMBERS)
					if (name == number.name)
						line(number.name, number.about, values.*number.value);
				for (const auto& number : DECIMALS)
					if (name == number.name)
						line(number.name, number.about, std::round(values.*number.value * 1000.0) / 1000.0);
				for (const auto& color : COLORS)
					if (name == color.name)
						line(color.name, color.about, '"' + ToText(values.*color.value) + '"');
			}
		}
		text << "\n}\n";

		std::error_code ec;
		std::filesystem::create_directories(path.parent_path(), ec);
		std::ofstream file(path, std::ios::binary | std::ios::trunc);
		file << text.str();
		file.close();
		if (!file) {
			if (!std::exchange(save_failed, true))
				engine.Print("Couldn't save " + path.u8string() + ", so the settings of the menus won't be remembered.\n");
			return;
		}
		save_failed = false;
		saved = values;
		Changed();
	}
}
// [Plugins] Added end.
