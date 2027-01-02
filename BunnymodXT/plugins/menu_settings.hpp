// [Plugins] Added start: this whole file is new, it isn't in the original Bunnymod XT.
#pragma once

#include <algorithm>
#include <chrono>
#include <filesystem>
#include <string>

#include "engine.hpp"

namespace Plugins
{
	// How menus look and behave. The player can change it in the Plugins menu, and in a text file.
	struct MenuSettings
	{
		static constexpr int MIN_SIZE = 75, MAX_SIZE = 300, SIZE_STEP = 25;
		static constexpr int MIN_TEXT = 10, MAX_TEXT = 20;
		static constexpr int MIN_ROW = 18, MAX_ROW = 60;
		static constexpr int MIN_OPACITY = 5, MAX_OPACITY = 100; // In percent. 100 is solid.
		static constexpr int MAX_SHARE = 1000; // Of a menu's opacity, in percent.
		static constexpr int MAX_ROUNDNESS = 14, MAX_GRID = 64, MAX_SNAP = 32, MAX_START = 4000;
		static constexpr int MIN_BAR = 24, MAX_BAR = 60, MAX_GAP = 64;
		static constexpr int MIN_WIDTH = 520, MAX_WIDTH = 2000, MIN_HEIGHT = 360, MAX_HEIGHT = 2000;
		static constexpr float MIN_SPEED = 0.1f, MAX_SPEED = 10;
		static constexpr int MIN_CURSOR = 50, MAX_CURSOR = 300, CURSOR_STEP = 25;

		int size = 0; // In percent. 0 is the one that fits the window, see MenuScale().
		int text_size = 13;
		int row_height = 26; // See RowHeight().
		int opacity = 96; // In percent. The lower, the more of the game shows through.
		int pinned_opacity = 96;
		// How solid headers and buttons are, in percent of the opacity of the menu they are in.
		int header_share = 100, button_share = 100, pinned_header_share = 100, pinned_button_share = 100;
		int corner_roundness = 7; // Of windows. Buttons are a bit less round.
		int grid_size = 0; // Dragged menus stay on this grid. 0 is no grid.
		int snap = 1, snap_distance = 8; // Dragged menus stick to the edges of the screen and of each other.
		// Where menus are until the player moves them. Full menus from the top left, and pinned ones from the top right.
		int menu_start_x = 8, menu_start_y = 8, pin_start_x = 8, pin_start_y = 8;
		int top_bar = 1, top_bar_height = 30;
		int top_bar_opacity = -1; // -1 is the same as the menus.
		int top_bar_gap = 8; // The least room between the bar and menus.
		float cursor_speed = 1;
		int cursor_size = 100; // In percent, of the size that fits the window.

		Color accent = { 1, 176 / 255.0f, 26 / 255.0f, 1 };
		Color background = { 16 / 255.0f, 17 / 255.0f, 20 / 255.0f, 1 };
		Color title = { 35 / 255.0f, 38 / 255.0f, 43 / 255.0f, 1 };
		Color control = { 48 / 255.0f, 52 / 255.0f, 58 / 255.0f, 1 };
		Color text = { 244 / 255.0f, 244 / 255.0f, 242 / 255.0f, 1 };
		Color gray_text = { 190 / 255.0f, 196 / 255.0f, 203 / 255.0f, 1 };
		Color border = { 86 / 255.0f, 91 / 255.0f, 97 / 255.0f, 1 };

		// Where the Plugins menu is, as a part of the free room: 0 is at the left or the top, and 1 at the right or the bottom.
		// -1 is the start of all menus.
		float x = -1, y = -1;
		int width = 650, height = 514; // For a size of 100%. It's never bigger than the screen.

		// High enough for the text.
		int RowHeight() const { return std::max(row_height, text_size + 5); }

		bool operator==(const MenuSettings& other) const;
		bool operator!=(const MenuSettings& other) const { return !(*this == other); }
	};

	// From a text like #FFB01A. Returns false if it isn't a color.
	bool ColorFromText(const std::string& text, Color& color);

	// Keeps the settings in a file. When the player saves the file in another program, they change in the game too.
	class MenuSettingsFile
	{
	public:
		MenuSettingsFile(IEngine& engine, std::filesystem::path path);

		// Reads the file if it has changed. Makes it if there's none.
		void Update();
		// Does nothing if the settings are the same as in the file, or if the file has a mistake that the player has to
		// find first.
		void Save();

		MenuSettings values;
		const std::filesystem::path path;

	private:
		void Read();
		bool Changed(); // Since it was read or saved.

		IEngine& engine;
		MenuSettings saved;
		bool exists = false, broken = false, save_failed = false;
		std::filesystem::file_time_type time{};
		uintmax_t size = 0;
	};
}
// [Plugins] Added end.
