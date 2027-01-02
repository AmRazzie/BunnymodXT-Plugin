// [Plugins] Added start: this whole file is new, it isn't in the original Bunnymod XT.
#pragma once

#include <array>
#include <cstdint>
#include <map>
#include <optional>
#include <string>
#include <utility>
#include <vector>

#include "engine.hpp"

// The drawing tools for menus: text in the plugin system's own font, boxes with round corners, and icons.
//
// Everything comes from one picture, the atlas, which is made for the size of the game's window. A menu is a list of
// rectangles with parts of it, and the engine draws them all at once. This code doesn't need the game.

namespace Plugins
{
	enum class Font
	{
		// These are the sizes for a text size of 13. They all change with it.
		SMALL, SMALL_BOLD, // 12 pixels.
		MEDIUM, MEDIUM_BOLD, // 13 pixels.
		TITLE, // 14 pixels, bold.
		LARGE, // 18 pixels, bold.
		COUNT
	};

	enum class Icon
	{
		CLOSE, DOWN, PIN, LOCK, UNLOCK, PLAY, PAUSE, BACK, FORWARD, PREVIOUS, NEXT, FOLDER, RECORD, PLUS, MINUS, CHECK, COUNT
	};

	class Atlas
	{
	public:
		// The scale is in steps of a quarter, like from MenuScale().
		Atlas(float scale, int text_size);

		struct Place
		{
			int x = 0, y = 0, width = 0, height = 0; // In the picture.
			int left = 0, top = 0; // Where it goes, from the pen on the baseline.
		};
		struct Glyph
		{
			// For small text, a letter that starts between two pixels has its own picture.
			std::array<Place, 4> places;
			float advance = 0; // In pixels of the screen.
		};

		const Picture& GetPicture() const { return picture; }
		const Glyph& GetGlyph(Font font, int letter) const;
		int Shifts(Font font) const;
		// Only the corner at the top left. Radius is in pixels of the screen.
		const Place& Corner(int radius, bool border) const;
		const Place& Circle(int diameter) const;
		const Place& GetIcon(Icon icon) const { return icons[static_cast<size_t>(icon)]; }
		const Place& White() const { return white; }
		float Scale() const { return scale; }
		int TextSize() const { return text_size; }
		int BorderWidth() const { return border_width; }
		// The size of the font in pixels of the screen.
		float Size(Font font) const;

	private:
		Place Add(int width, int height);
		uint8_t& Pixel(const Place& place, int x, int y) { return picture.alpha[static_cast<size_t>(place.y + y) * picture.width + place.x + x]; }
		void AddFont(Font font);
		void AddCorner(int radius, bool border);
		void AddCircle(int diameter);
		void AddIcon(Icon icon);

		const float scale;
		const int text_size, border_width;
		Picture picture;
		int shelf_x = 0, shelf_y = 0, shelf_height = 0;
		Place white;
		std::array<std::map<int, Glyph>, static_cast<size_t>(Font::COUNT)> fonts;
		std::map<std::pair<int, bool>, Place> corners;
		std::map<int, Place> circles;
		std::array<Place, static_cast<size_t>(Icon::COUNT)> icons;
	};

	// 1 up to 1920x1080, 1.25 in 2560x1440, and 1.75 in 3840x2160. It's always a step of a quarter, so
	// that text is drawn in the size it was made for.
	float MenuScale(int screen_width, int screen_height);

	// Collects what a menu draws. Places and sizes are for a scale of 1.
	class Canvas
	{
	public:
		enum class Align { LEFT, MIDDLE, RIGHT };
		struct Area
		{
			float x, y, width, height;
		};

		explicit Canvas(const Atlas& atlas) : atlas(atlas) {}

		// How the boxes of a menu look: how see-through each kind is, and how round the corners are. Text, icons and
		// circles are always as given.
		struct Style
		{
			// Boxes in these colors are backgrounds and headers, and all others are buttons. The background has the
			// transparency that the look gives it.
			Color background, title;
			float background_alpha, header_alpha, button_alpha;
			float corner; // For corners of 7, which windows have. Smaller ones change with it.
		};
		void SetStyle(const Style& new_style) { style = new_style; }

		// header is for a header in a color that isn't the one of titles.
		void Fill(const Area& area, const Color& color, float radius = 0, bool header = false);
		// The line is inside of the area.
		void Border(const Area& area, const Color& color, float radius = 0);
		// In the middle of the height. Text that doesn't fit gets "..." at its end.
		void Text(const Area& area, const std::string& text, Font font, const Color& color, Align align = Align::LEFT);
		// Around this point. The diameter is 10 or 14.
		void Circle(float x, float y, float diameter, const Color& color);
		void DrawIcon(const Area& area, Icon icon, const Color& color);
		float TextWidth(const std::string& text, Font font) const;

		// Nothing is drawn outside of this until PopClip(), and also not outside of the ones before it.
		void PushClip(const Area& area);
		void PopClip() { if (!clips.empty()) clips.pop_back(); }

		const std::vector<Vertex>& Vertices() const { return vertices; }
		// The clips stay.
		void Clear() { vertices.clear(); }

	private:
		struct Pixels
		{
			int left, top, right, bottom;
		};
		Pixels ToPixels(const Area& area) const;
		Color Styled(const Color& color, bool header) const;
		float Rounded(const Area& area, float radius) const;
		void FillPlain(const Area& area, const Color& color, float radius);
		enum Flip { NONE = 0, HORIZONTAL = 1, VERTICAL = 2 };
		void Add(Pixels to, const Atlas::Place& from, const Color& color, int flip = NONE);
		void AddPart(const Pixels& to, const Color& color) { Add(to, atlas.White(), color); }
		void Corners(const Pixels& to, int radius, bool border, const Color& color);
		float WidthInPixels(const std::vector<int>& letters, Font font) const;
		int RadiusFor(const Pixels& to, float radius) const;

		const Atlas& atlas;
		std::vector<Vertex> vertices;
		std::vector<Pixels> clips;
		std::optional<Style> style;
	};

	// The letters of a text in UTF-8. Bytes that aren't UTF-8 are read as Latin-1, which older names of files have.
	std::vector<int> Letters(const std::string& text);
}
// [Plugins] Added end.
