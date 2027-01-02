// [Plugins] Added start: this whole file is new, it isn't in the original Bunnymod XT.
#pragma once

#include <cmath>
#include <functional>
#include <map>
#include <memory>
#include <optional>
#include <string>
#include <vector>

#include "canvas.hpp"
#include "manager.hpp"
#include "menu_tools.hpp"
#include "menu_window.hpp"

namespace Plugins
{
	// The menu of the plugin system itself: turns plugins on and off, and changes their settings and how menus look.
	//
	// It's drawn from the beginning in every frame. Everything that can be clicked is put in a list while it's drawn, and a
	// click looks for it there. Changes to plugins go through the same commands that the player could type.
	class PluginsMenu
	{
	public:
		explicit PluginsMenu(Manager& manager);
		~PluginsMenu();

		// Without a value it changes to the other one.
		void Toggle(std::optional<bool> open = {});
		bool IsOpen() const { return open; }
		// Called after everything else on the HUD is drawn. Also draws the pointer.
		void Draw();

		// The pointer belongs to this while the menu is open.
		const Plugin& Owner() const { return *owner; }
		void OnKey(const std::string& name, Mouse::Key& key);
		void Close();
		// The game is about to do what this key does. Returns true if the player has pressed it to choose it for the menu.
		bool TakeBinding(const std::string& key, const char* binding);

	private:
		using Area = Canvas::Area;
		using Row = std::function<void(const Area&)>;
		struct Target
		{
			Area area; // Only the part that isn't cut off.
			std::function<void()> click;
			// Instead of a click: called with the place of the pointer as long as the button is down, and then release.
			std::function<void(float x, float y)> drag;
			std::function<void()> release;
		};
		struct List
		{
			int first = 0; // The row at the top.
			int visible = 0, count = 0;
			Area area = {};
		};
		struct Edit
		{
			std::string id;
			std::string text;
			size_t caret = 0;
			std::function<void(const std::string& text)> done;
		};
		struct Question
		{
			std::string title, text, button;
			std::function<void()> yes;
		};

		void Refresh();
		void Run(const std::string& command);
		const Manager::Listed* Selected() const;
		bool Matches(const std::string& text) const; // What the player searches for.
		void Scroll(List& list, int rows);
		void StartEdit(const std::string& id, const std::string& text, std::function<void(const std::string&)> done);
		void EndEdit(bool keep);
		void EditKey(const std::string& name);
		void Press();
		void ChooseKey(const std::string& name, Mouse::Key& key);
		void UseChosenKey();

		// The parts of the menu. They use the canvas of this frame.
		void DrawWindow(float screen_width, float screen_height);
		void DrawPlugins(const Area& area);
		void DrawPlugin(const Area& area, const Manager::Listed& plugin);
		void DrawOptions(const Area& area);
		void DrawQuestion(float screen_width, float screen_height);
		void DrawEdges(float screen_width, float screen_height); // For changing the size of the window.
		void DrawList(List& list, const Area& area, const std::vector<Row>& rows);

		// The window itself, which works like the ones of plugins.
		MenuWindow::Place Place() const;
		static MenuWindow::Limits Limits();
		std::function<void(float x, float y)> Dragged(MenuWindow::Part part, float screen_width, float screen_height);

		// Building blocks.
		// How much higher everything with text has to be than with the normal size of text.
		float Extra() const { return std::max(std::round((tools.settings.values.text_size - 13) * 1.4f), 0.0f); }
		bool Over(const Area& area) const;
		void Click(const Area& area, std::function<void()> click);
		void Help(const Area& area, const std::string& text);
		void Header(const Area& row, const std::string& name);
		void Name(const Area& row, const std::string& name, const std::string& help);
		void Switch(const Area& area, bool on, bool usable, std::function<void()> click);
		void SwitchRow(const Area& row, const std::string& name, const std::string& help, bool on, std::function<void()> click);
		void Slider(const Area& row, const std::string& name, const std::string& help, float value, float min, float max, float step,
			const std::function<std::string(float)>& text, std::function<void(float)> set);
		void Button(const Area& area, const std::string& name, const std::string& help, std::function<void()> click, bool important = false);
		void TextBox(const Area& area, const std::string& id, const std::string& text, const std::string& empty, bool live, std::function<void(const std::string&)> done);
		float Paragraph(const Area& area, const std::string& text, const Color& color, int most_lines); // Returns the height.

		Manager& manager;
		IEngine& engine;
		const std::unique_ptr<Plugin> owner;
		MenuTools& tools;

		bool open = false;
		std::vector<Manager::Listed> plugins;
		int changes = -1; // What plugins is from, see Manager::Changes().
		std::string selected; // The name of a plugin, or nothing for the options.
		std::string search;
		List plugin_list, setting_list;
		std::optional<Edit> edit;
		std::optional<Question> question;
		bool shift = false;
		struct Choosing
		{
			std::string key; // Empty until the player presses one.
			std::optional<std::string> binding; // What it does now, if that's known.
		};
		std::optional<Choosing> choosing;

		struct Sliding
		{
			std::string name;
			float value;
		};
		std::optional<Sliding> sliding;
		std::function<void(float x, float y)> drag;
		std::function<void()> release;

		// For one frame.
		std::vector<Target> targets;
		std::vector<Area> clips;
		float pointer_x = 0, pointer_y = 0;
		Canvas* canvas = nullptr;
		std::string help;
		Area window = {};
		float kept_y = 0; // Where the window is without the bar.
	};
}
// [Plugins] Added end.
