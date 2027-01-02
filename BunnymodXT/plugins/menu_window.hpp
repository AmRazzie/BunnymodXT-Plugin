// [Plugins] Added start: this whole file is new, it isn't in the original Bunnymod XT.
#pragma once

#include <filesystem>
#include <map>
#include <optional>
#include <string>
#include <utility>
#include <vector>

#include "canvas.hpp"

namespace Plugins
{
	class Manager;
	class MenuTools;
	class Plugin;

	// The window that menus are in: the frame, the title, moving, resizing and closing. The Plugins menu and the menus
	// of plugins use the same code, so that they look and work alike.
	namespace MenuWindow
	{
		constexpr float EDGE = 4; // The free room between a window and the sides of the screen.

		// Where the player has put it. x and y are a part of the free room: 0 is at the left or the top. -1 is where all
		// menus start.
		struct Place
		{
			float x = -1, y = -1;
			float width = 0, height = 0;
		};

		struct Limits
		{
			float min_width, min_height, max_width, max_height;
			bool resizable = true;
		};

		enum class Part { NONE, INSIDE, TITLE, CLOSE, RIGHT, BOTTOM, CORNER };

		// What a menu that is dragged sticks to.
		struct Snapping
		{
			float grid = 0, distance = 0; // 0 is off.
			float top = 0; // Where a menu is right below the bar.
			std::vector<Canvas::Area> others;
		};
		// A place for the corner at the top left of a menu of this size.
		void Snap(float& x, float& y, float width, float height, float screen_width, float screen_height, const Snapping& snapping);
		// A place for the right or the bottom edge, for changing the size.
		float SnapEdge(float edge, bool horizontal, float screen_size, const Snapping& snapping);

		float TitleHeight(const MenuTools& tools);
		float FooterHeight(const MenuTools& tools);

		// The window on a screen of this size, as it is kept without the bar. It's never bigger than the room below the
		// bar, which is above high with the gap. start_x and start_y are where menus that weren't moved are.
		Canvas::Area Layout(const Place& place, const Limits& limits, float screen_width, float screen_height, float above,
			float start_x, float start_y);
		Canvas::Area CloseArea(const Canvas::Area& window, float title_height);
		Canvas::Area CornerArea(const Canvas::Area& window);
		Canvas::Area RightArea(const Canvas::Area& window);
		Canvas::Area BottomArea(const Canvas::Area& window);
		// The room for buttons on the title bar counts as inside.
		Part PartAt(const Canvas::Area& window, float title_height, float room, bool resizable, float x, float y);
		Canvas::Area TitleRoom(const Canvas::Area& window, float title_height, float room);

		// The parts that are drawn before what's inside, and after it.
		void DrawTitle(Canvas& canvas, const MenuTools& tools, const Canvas::Area& window, const std::string& title, float room, float pointer_x,
			float pointer_y);
		void DrawFooter(Canvas& canvas, const MenuTools& tools, const Canvas::Area& window, const std::string& help);
		void DrawFrame(Canvas& canvas, const MenuTools& tools, const Canvas::Area& window, bool resizable, float pointer_x, float pointer_y);
		// Text in several lines. Returns the height.
		float Paragraph(Canvas& canvas, const Canvas::Area& area, const std::string& text, const Color& color, float line_height, int most_lines);

		// Moving or resizing with the mouse, from the moment the button goes down.
		struct Drag
		{
			Part part = Part::NONE;
			Canvas::Area start = {};
			float held_x = 0, held_y = 0;
			float kept_y = 0; // Where it is kept without the bar, see MenuTools::Top.

			static Drag Start(Part part, const Canvas::Area& window, float pointer_x, float pointer_y);
			void Apply(Place& place, const Limits& limits, float screen_width, float screen_height, float pointer_x, float pointer_y,
				const Snapping& snapping) const;
		};
	}

	// What a plugin asks for. Sizes of 0 get normal values.
	struct WindowOptions
	{
		std::string name; // For a plugin with more than one window.
		std::string title;
		float width = 0, height = 0;
		float min_width = 0, min_height = 0, max_width = 0, max_height = 0;
		bool resizable = true;
		bool footer = false; // Room at the bottom for a help text.
		float title_room = 0; // For buttons of the plugin on the title bar, left of the close button.
	};

	// The windows of the menus of plugins. It remembers where the player puts them, in a file.
	class MenuWindows
	{
	public:
		explicit MenuWindows(Manager& manager, std::filesystem::path path);

		// Draws the top of the window and gives the area inside. Returns false if the menu of the plugin isn't open.
		// title is the room for buttons on the title bar.
		bool Begin(const Plugin& plugin, const WindowOptions& options, Canvas::Area& inside, Canvas::Area& title);
		// Draws the rest, above what the plugin has drawn in between.
		void End(const Plugin& plugin, const std::string& help);
		// A mouse button or the wheel. Returns true if it was for a window.
		bool TakeClick(int code);
		// Called after all drawing of a frame.
		void EndFrame();
		void Forget(const Plugin& plugin);
		// Puts all windows back where menus start. The sizes stay.
		void ResetPlaces();
		// The window that the player is dragging now.
		bool Moving() const { return held.has_value(); }
		// The windows that were shown in the last frame.
		std::vector<Canvas::Area> Areas() const;

	private:
		using Key = std::pair<const Plugin*, std::string>;
		struct Window
		{
			Key key;
			std::string saved_as;
			Canvas::Area area;
			float title_height, title_room;
			bool resizable, footer;
			bool ended;
			float kept_y; // Where it is without the bar.
		};

		void Load();
		void Save();
		bool Dragging() const;
		void StopDrag();

		Manager& manager;
		const std::filesystem::path path;
		std::map<std::string, MenuWindow::Place> places; // By the name of the plugin, and of the window.
		std::vector<Window> drawing, shown; // In this frame, and in the last one.
		struct Held
		{
			Key key;
			std::string saved_as;
			MenuWindow::Drag drag;
			MenuWindow::Limits limits;
		};
		std::optional<Held> held;
	};
}
// [Plugins] Added end.
