// [Plugins] Added start: this whole file is new, it isn't in the original Bunnymod XT.
#pragma once

#include <chrono>
#include <map>
#include <memory>
#include <optional>
#include <string>

#include "canvas.hpp"
#include "menu_settings.hpp"
#include "menu_window.hpp"

namespace Plugins
{
	class Plugin;

	// What the Plugins menu and the menus of plugins share: the look from the player's settings, and the picture with the
	// letters and shapes.
	class MenuTools
	{
	public:
		MenuTools(IEngine& engine, const std::filesystem::path& folder);

		// These don't change with the settings.
		static const Color DIVIDER, BAD;
		const Color& Border() const { return settings.values.border; }

		MenuSettingsFile settings;
		// The player is moving something in the Plugins menu, so the settings aren't read from the file now.
		bool changing = false;

		// Sees if the file with the settings has changed, at most once a second unless it has to be now.
		void Update(bool at_once = false);
		float Scale() const;
		// How high the bar above menus is.
		float BarHeight() const
		{
			if (!settings.values.top_bar)
				return 0;
			return settings.values.top_bar_height + std::max(std::round((settings.values.text_size - 13) * 1.4f), 0.0f);
		}
		// The size of the screen for a scale of 1.
		// Menus are kept where they are without the bar. While it shows, they all move down together if one of them is
		// closer to it than the gap, just as far as that one needs. Each menu says where it is kept, by a name.
		void Top(const std::string& name, float y) { tops[name] = y; }
		// How far down they are drawn. without is a name that doesn't count.
		float Shift(float bar, const std::string& without = {}) const;
		// Where a menu of this height that the player puts at y is kept.
		float WithoutBar(const std::string& name, float y, float height, float bar) const;
		// The same for a menu that is dragged or resized.
		void Keep(MenuWindow::Place& place, const MenuWindow::Drag& drag, const std::string& name) const;
		void EndFrame() { last_tops = std::move(tops); tops.clear(); }

		float Width() const { return engine.Screen().width / Scale(); }
		float Height() const { return engine.Screen().height / Scale(); }
		// See through like the player wants it.
		Color Background() const;
		// For the canvas of a full menu, or of a pinned one.
		Canvas::Style Style(bool pinned) const;
		// For a menu that is dragged. others are the menus that it can stick to.
		MenuWindow::Snapping Snapping(std::vector<Canvas::Area> others) const;
		float TextWidth(const std::string& text, Font font);

		// Something that is being drawn. It keeps its picture, also if the size changes meanwhile.
		struct Drawing
		{
			std::shared_ptr<const Atlas> atlas;
			int version;
			Canvas canvas;
		};
		Drawing Start();
		// Draws what was collected until now, and goes on with an empty canvas.
		void Show(Drawing& drawing);

		// The same for plugins, with one drawing for each. Everything in it is above what the plugin has drawn before.
		Canvas& Open(const Plugin& plugin);
		Canvas* Find(const Plugin& plugin); // Null if it's not open.
		// Until EndPin(), Open() and Find() give a canvas for a pinned menu, which is drawn later, above everything
		// that plugins draw.
		void BeginPin(const Plugin& plugin);
		// Gives the drawing of the pinned menu.
		std::shared_ptr<Drawing> EndPin(const Plugin& plugin);
		// Has to be called before the plugin draws something else, so that it's above this.
		void Show(const Plugin& plugin);
		// Without show, nothing of it is drawn.
		void Close(const Plugin& plugin, bool show);

	private:
		std::shared_ptr<const Atlas> GetAtlas();
		// The highest of the menus, by where they are kept, or nothing if there are none.
		std::optional<float> Highest(const std::string& without) const;

		IEngine& engine;
		std::shared_ptr<const Atlas> atlas;
		int version = 0; // Of the picture in the atlas.
		std::map<const Plugin*, Drawing> drawings, pins;
		std::map<std::string, float> tops, last_tops; // Of menus, in this frame and in the last one.
		std::optional<std::chrono::steady_clock::time_point> last_check;
	};

	// A number from a plugin that is safe to draw with. Anything else becomes 0.
	float MenuNumber(double number);

	// The color of the look with this name, such as "accent", or one like "#FFB01A" or "#FFB01A80". Returns false if it's neither.
	bool ColorByName(const MenuTools& tools, const std::string& name, Color& color);
	// The names are in lowercase. These return the COUNT if there's none with this name.
	Font FontByName(const std::string& name);
	Icon IconByName(const std::string& name);
}
// [Plugins] Added end.
