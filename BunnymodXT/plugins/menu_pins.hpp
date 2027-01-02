// [Plugins] Added start: this whole file is new, it isn't in the original Bunnymod XT.
#pragma once

#include <filesystem>
#include <map>
#include <memory>
#include <optional>
#include <string>
#include <utility>
#include <vector>

#include "canvas.hpp"
#include "menu_tools.hpp"

namespace Plugins
{
	class Manager;
	class Plugin;

	// What a plugin asks for. The sizes are of the room inside.
	struct PinOptions
	{
		std::string name; // Which of the pinned menus of the plugin.
		std::string title;
		float width = 0, height = 0;
	};

	// What a plugin gets for one of its pinned menus in a frame.
	struct PinState
	{
		Canvas::Area inside = {};
		// Whether the pointer is on the menu, or the button that was pressed on it is still down.
		bool pointer = false;
		float x = 0, y = 0;
		int clicked = 0; // 1 for the left button and 2 for the right one.
		bool held = false; // The left button is still down.
		int wheel = 0; // 1 up and -1 down.
	};

	// Pinned menus: small menus that stay on the screen. The plugin system draws their frame, header and pin button,
	// moves them and remembers where they are, and plugins only draw what's inside. Clicks on them never close a menu.
	class MenuPins
	{
	public:
		explicit MenuPins(Manager& manager, std::filesystem::path path);

		// Draws the top of the pinned menu. Returns false if it isn't pinned or isn't shown.
		bool Begin(const Plugin& plugin, const PinOptions& options, PinState& state);
		// Finishes it. Does nothing if none is open.
		void End(const Plugin& plugin);

		// -1 if this pinned menu was never pinned or unpinned, 0 if it isn't pinned and 1 if it is.
		int Pinned(const Plugin& plugin, const std::string& name) const;
		// With a place, which is the corner at the top left, it's also moved there.
		void Set(const Plugin& plugin, const std::string& name, bool pinned, std::optional<std::pair<float, float>> at = {});
		// Where it is. Returns false if it doesn't have a place yet.
		bool Place(const Plugin& plugin, const std::string& name, float& x, float& y) const;

		// A mouse button or the wheel. Returns true if it was for a pinned menu.
		bool TakeClick(int code);
		// Draws the pinned menus of this frame, above everything that plugins draw.
		void Draw();
		// Called after all drawing of a frame.
		void EndFrame();
		void Forget(const Plugin& plugin);
		// Puts all of them back where menus start.
		void ResetPlaces();

		// The pinned menus that were shown last, for dragged menus to stick to.
		std::vector<Canvas::Area> Areas() const;

		// Where they are drawn when all of them move down by this much, see MenuTools::Shift. None goes off the screen.
		static std::vector<Canvas::Area> PushedDown(std::vector<Canvas::Area> areas, float by, float screen_height);

	private:
		// Whether the pinned menus of this plugin are shown. This is the only place that decides it.
		bool Visible(const Plugin& plugin) const;

		// Where a pinned menu is, as the distance from two sides of the screen.
		struct Saved
		{
			bool pinned = false;
			bool placed = false;
			bool right = false, bottom = false; // Which sides.
			bool choose_sides = false; // The nearest ones, once the size is known.
			float x = 0, y = 0, width = 0, height = 0;

			Canvas::Area At(float screen_width, float screen_height) const;
			void MoveTo(const Canvas::Area& area, float screen_width, float screen_height);
		};
		using Key = std::pair<const Plugin*, std::string>;
		struct Pin
		{
			Key key;
			std::string saved_as;
			Canvas::Area place, area; // Where it is, and where it's drawn, below the bar.
			float header;
			std::shared_ptr<MenuTools::Drawing> drawing;
		};
		struct Pressed
		{
			int clicked = 0, wheel = 0;
		};
		struct Moved
		{
			Key key;
			std::string saved_as;
			float held_x, held_y;
			float start_y, kept_y; // Where it was drawn and kept when the button went down.
		};

		void Load();
		void Save();
		void StopMove();
		Canvas::Area FreeSpot(const std::string& saved_as, float width, float height) const;
		// The other pinned menus of this frame and the last one, without this one.
		std::vector<Canvas::Area> Others(const std::string& saved_as, bool as_drawn = false) const;
		// The one on top at this place, from the last frame.
		const Pin* At(float x, float y) const;

		Manager& manager;
		const std::filesystem::path path;
		std::map<std::string, Saved> saved; // By the name of the plugin, and of the pinned menu.
		std::vector<Pin> drawing, shown; // In this frame, and in the last one.
		std::map<Key, Pressed> pressed; // Since the plugin has drawn it.
		std::optional<Moved> moved;
		std::optional<Key> held; // The left button was pressed inside of it and is still down.
	};
}
// [Plugins] Added end.
