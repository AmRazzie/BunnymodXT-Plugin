// [Plugins] Added start: this whole file is new, it isn't in the original Bunnymod XT.
#pragma once

#include <memory>

#include "canvas.hpp"

namespace Plugins
{
	// A picture of a menu in the new style, for testing in the game how the text looks, how long it takes to draw, and if
	// it disturbs the game. Nothing in it can be clicked. It goes away when the real menus use the drawing tools.
	class TestPanel
	{
	public:
		explicit TestPanel(IEngine& engine) : engine(engine) {}

		enum class Mode { OFF, SMALL_TEXT, MEDIUM_TEXT };
		Mode mode = Mode::OFF;
		float chosen_scale = 0; // 0 is the one from MenuScale().
		// Called when the HUD is drawn.
		void Draw();

	private:
		IEngine& engine;
		std::unique_ptr<Atlas> atlas;
		int version = 0;
		// What the panel says about itself, which changes only twice in a second so that it can be read.
		double drawing = 0; // Seconds since the texts below were made.
		int frames = 0;
		double since = 0;
		std::string speed = "Measuring...";
	};
}
// [Plugins] Added end.
