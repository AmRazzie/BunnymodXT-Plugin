// [Plugins] Added start: this whole file is new, it isn't in the original Bunnymod XT.
#pragma once

#include <string>
#include <vector>

#include "canvas.hpp"
#include "manager.hpp"

namespace Plugins
{
	// The bar at the top of the screen while a menu is open, for switching between the menus of plugins. When they don't
	// fit, the last place is a list with the rest.
	class MenuBar
	{
	public:
		explicit MenuBar(Manager& manager) : manager(manager) {}

		// Called after the menus are drawn.
		void Draw();
		// A mouse button or the wheel. Returns true if it was for the bar.
		bool TakeClick(int code);

	private:
		struct Target
		{
			Canvas::Area area;
			enum class Kind { MENU, MORE, CLOSE } kind;
			Manager::MenuItem item;
		};

		Manager& manager;
		bool more = false; // The list of the rest is open.
		// From the last time it was drawn.
		std::vector<Target> targets;
		Canvas::Area bar = {}, list = {};
		float scale = 1;
	};
}
// [Plugins] Added end.
