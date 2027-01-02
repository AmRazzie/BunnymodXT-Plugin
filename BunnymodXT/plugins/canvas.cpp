// [Plugins] Added start: this whole file is new, it isn't in the original Bunnymod XT.
#include "../stdafx.hpp"

#include "canvas.hpp"
#include "font_data.hpp"

#ifdef _MSC_VER
#pragma warning(push, 0)
#else
#pragma GCC diagnostic push
#pragma GCC diagnostic ignored "-Wunused-function"
#endif
#define STBTT_STATIC
#define STB_TRUETYPE_IMPLEMENTATION
#include "stb_truetype.h"
#ifdef _MSC_VER
#pragma warning(pop)
#else
#pragma GCC diagnostic pop
#endif

namespace Plugins
{
	namespace
	{
		// The sizes of round corners in the menus.
		constexpr int MAX_RADIUS = 16;
		// The sizes of the knobs of switches and sliders.
		constexpr float CIRCLES[] = { 10, 14 };
		constexpr float ICON_SIZE = 16;
		constexpr float QUARTER = 4; // One divided by a step of the scale.

		struct FontInfo
		{
			const unsigned char* data;
			float size; // When normal text has NORMAL_SIZE.
		};
		constexpr float NORMAL_SIZE = 13;
		const FontInfo& InfoOf(Font font)
		{
			static const FontInfo fonts[] = {
				{ FONT_REGULAR, 12 }, { FONT_BOLD, 12 }, { FONT_REGULAR, NORMAL_SIZE }, { FONT_BOLD, NORMAL_SIZE }, { FONT_BOLD, 14 }, { FONT_BOLD, 18 },
			};
			static_assert(std::size(fonts) == static_cast<size_t>(Font::COUNT));
			return fonts[static_cast<size_t>(font)];
		}

		// Closed shapes of straight lines in a square of 16. Where an even number of them overlap is a hole.
		using Shape = std::vector<std::pair<float, float>>;
		Shape Box(float left, float top, float right, float bottom)
		{
			return { { left, top }, { right, top }, { right, bottom }, { left, bottom } };
		}
		Shape Circle(float x, float y, float radius)
		{
			Shape shape;
			constexpr int SIDES = 32;
			for (int i = 0; i < SIDES; ++i) {
				const float angle = i * 2 * 3.14159265f / SIDES;
				shape.push_back({ x + radius * std::cos(angle), y + radius * std::sin(angle) });
			}
			return shape;
		}

		std::vector<Shape> ShapesOf(Icon icon)
		{
			const auto right = [](float x, float width) { return Shape{ { x, 3.5f }, { x + width, 8 }, { x, 12.5f } }; };
			const auto left = [](float x, float width) { return Shape{ { x + width, 3.5f }, { x + width, 12.5f }, { x, 8 } }; };
			switch (icon) {
			case Icon::CLOSE:
				return { { { 4.5f, 3.5f }, { 8, 7 }, { 11.5f, 3.5f }, { 12.5f, 4.5f }, { 9, 8 }, { 12.5f, 11.5f }, { 11.5f, 12.5f }, { 8, 9 },
					{ 4.5f, 12.5f }, { 3.5f, 11.5f }, { 7, 8 }, { 3.5f, 4.5f } } };
			case Icon::DOWN:
				return { { { 4, 6 }, { 12, 6 }, { 8, 11 } } };
			case Icon::PIN:
				return { { { 4, 1 }, { 12, 1 }, { 12, 3 }, { 11, 3 }, { 11, 8 }, { 13, 10 }, { 13, 11 }, { 9, 11 }, { 8, 15 }, { 7, 11 }, { 3, 11 },
					{ 3, 10 }, { 5, 8 }, { 5, 3 }, { 4, 3 } } };
			case Icon::LOCK:
			case Icon::UNLOCK: {
				const float open = icon == Icon::UNLOCK ? 7.0f : 0.0f;
				Shape bow = { { 4.25f, 7 }, { 4.25f, 4.5f }, { 5.5f, 2.3f }, { 8, 1.5f }, { 10.5f, 2.3f }, { 11.75f, 4.5f }, { 11.75f, open ? 5.5f : 7 },
					{ 10.25f, open ? 5.5f : 7 }, { 10.25f, 4.75f }, { 9.6f, 3.5f }, { 8, 3 }, { 6.4f, 3.5f }, { 5.75f, 4.75f }, { 5.75f, 7 } };
				return { Box(3, 7, 13, 14.5f), Box(4.5f, 8.5f, 11.5f, 13), bow };
			}
			case Icon::PLAY:
				return { { { 4.5f, 3 }, { 13, 8 }, { 4.5f, 13 } } };
			case Icon::PAUSE:
				return { Box(4.5f, 3.5f, 7, 12.5f), Box(9, 3.5f, 11.5f, 12.5f) };
			case Icon::BACK:
				return { left(1, 7), left(8, 7) };
			case Icon::FORWARD:
				return { right(1, 7), right(8, 7) };
			case Icon::PREVIOUS:
				return { Box(3, 3.5f, 4.75f, 12.5f), left(4.75f, 8) };
			case Icon::NEXT:
				return { right(3.25f, 8), Box(11.25f, 3.5f, 13, 12.5f) };
			case Icon::FOLDER:
				return { { { 2, 3.5f }, { 6.5f, 3.5f }, { 8, 5 }, { 14, 5 }, { 14, 12.5f }, { 2, 12.5f } } };
			case Icon::RECORD:
				return { Circle(8, 8, 3.5f) };
			case Icon::PLUS:
				return { { { 7.25f, 4 }, { 8.75f, 4 }, { 8.75f, 7.25f }, { 12, 7.25f }, { 12, 8.75f }, { 8.75f, 8.75f }, { 8.75f, 12 }, { 7.25f, 12 },
					{ 7.25f, 8.75f }, { 4, 8.75f }, { 4, 7.25f }, { 7.25f, 7.25f } } };
			case Icon::MINUS:
				return { Box(4, 7.25f, 12, 8.75f) };
			case Icon::CHECK:
				return { { { 3.2f, 7.8f }, { 6.5f, 11 }, { 12.8f, 4 }, { 13.9f, 5 }, { 6.6f, 13.2f }, { 2.1f, 8.9f } } };
			default:
				return {};
			}
		}

		bool Inside(const std::vector<Shape>& shapes, float x, float y)
		{
			bool inside = false;
			for (const auto& shape : shapes)
				for (size_t i = 0, j = shape.size() - 1; i < shape.size(); j = i++) {
					const auto [xi, yi] = shape[i];
					const auto [xj, yj] = shape[j];
					if ((yi > y) != (yj > y) && x < (xj - xi) * (y - yi) / (yj - yi) + xi)
						inside = !inside;
				}
			return inside;
		}

		// How much of a pixel is covered, from 0 to 255.
		template<typename F>
		uint8_t Coverage(int x, int y, F inside)
		{
			constexpr int PARTS = 8;
			int count = 0;
			for (int i = 0; i < PARTS; ++i)
				for (int j = 0; j < PARTS; ++j)
					count += inside(x + (i + 0.5f) / PARTS, y + (j + 0.5f) / PARTS);
			return static_cast<uint8_t>(count * 255 / (PARTS * PARTS));
		}

		int Round(float value)
		{
			return static_cast<int>(std::floor(value + 0.5f));
		}

		uint8_t ToByte(float value)
		{
			return static_cast<uint8_t>(std::min(std::max(value, 0.0f), 1.0f) * 255 + 0.5f);
		}
	}

	float MenuScale(int screen_width, int screen_height)
	{
		constexpr float GROWTH = 0.625f; // 1.25 at 2560x1440, where a row is about as high as in the menus of Studio 2.63.
		const float ratio = std::min(screen_width / 1280.0f, screen_height / 720.0f);
		return std::min(std::max(std::floor(ratio * GROWTH * QUARTER) / QUARTER, 1.0f), 2.0f);
	}

	std::vector<int> Letters(const std::string& text)
	{
		std::vector<int> letters;
		letters.reserve(text.size());
		for (size_t i = 0; i < text.size();) {
			const int first = static_cast<unsigned char>(text[i++]);
			const int more = first >= 0xF0 && first < 0xF5 ? 3 : first >= 0xE0 && first < 0xF0 ? 2 : first >= 0xC2 && first < 0xE0 ? 1 : 0;
			int letter = more ? first & (0x3F >> more) : first;
			bool valid = more && i + more <= text.size();
			for (int j = 0; valid && j < more; ++j) {
				const int next = static_cast<unsigned char>(text[i + j]);
				valid = (next & 0xC0) == 0x80;
				letter = letter << 6 | (next & 0x3F);
			}
			letters.push_back(valid || !more ? letter : first);
			if (valid)
				i += more;
		}
		return letters;
	}

	Atlas::Atlas(float scale, int text_size)
		: scale(scale)
		, text_size(text_size)
		, border_width(std::max(1, static_cast<int>(scale)))
	{
		// Wide enough for all sizes, and it gets higher when it's full.
		picture.width = text_size * scale > 24 ? 2048 : 1024;
		picture.height = 128;
		picture.alpha.resize(static_cast<size_t>(picture.width) * picture.height);

		white = Add(4, 4);
		for (int y = 0; y < white.height; ++y)
			for (int x = 0; x < white.width; ++x)
				Pixel(white, x, y) = 255;
		// The pixels at the edge are left out, so that nothing else can be mixed into it.
		white = { white.x + 1, white.y + 1, 2, 2 };

		for (int radius = 1; radius <= MAX_RADIUS; ++radius)
			for (const bool border : { false, true })
				if (!Corner(Round(radius * scale), border).width)
					AddCorner(Round(radius * scale), border);
		for (const float diameter : CIRCLES)
			AddCircle(Round(diameter * scale));
		for (int i = 0; i < static_cast<int>(Icon::COUNT); ++i)
			AddIcon(static_cast<Icon>(i));
		for (int i = 0; i < static_cast<int>(Font::COUNT); ++i)
			AddFont(static_cast<Font>(i));
	}

	Atlas::Place Atlas::Add(int width, int height)
	{
		// The free pixel between them keeps them apart when the picture is smoothed.
		if (shelf_x + width + 1 > picture.width) {
			shelf_y += shelf_height;
			shelf_x = shelf_height = 0;
		}
		Place place;
		place.x = shelf_x;
		place.y = shelf_y;
		place.width = width;
		place.height = height;
		shelf_x += width + 1;
		shelf_height = std::max(shelf_height, height + 1);
		// Old graphics cards need sizes like 256 and 512.
		while (shelf_y + shelf_height > picture.height)
			picture.height *= 2;
		picture.alpha.resize(static_cast<size_t>(picture.width) * picture.height);
		return place;
	}

	float Atlas::Size(Font font) const
	{
		return std::round(InfoOf(font).size * text_size / NORMAL_SIZE) * scale;
	}

	int Atlas::Shifts(Font font) const
	{
		// In big text nobody sees a part of a pixel, and the picture has to fit in the memory of the graphics card.
		const float size = Size(font);
		return size < 20 ? 4 : size < 34 ? 2 : 1;
	}

	void Atlas::AddFont(Font font)
	{
		const auto& info = InfoOf(font);
		stbtt_fontinfo file;
		if (!stbtt_InitFont(&file, info.data, 0))
			return;
		const float size = stbtt_ScaleForMappingEmToPixels(&file, Size(font));
		const int shifts = Shifts(font);

		// Every letter that the font has. The dots are for text that doesn't fit.
		std::vector<int> letters;
		for (int letter = ' '; letter < 0x100; ++letter)
			letters.push_back(letter);
		for (int letter = 0x100; letter < 0x2300; ++letter)
			letters.push_back(letter);
		for (const int letter : letters) {
			const int index = stbtt_FindGlyphIndex(&file, letter);
			if (!index)
				continue;
			Glyph glyph;
			int advance = 0, bearing = 0;
			stbtt_GetGlyphHMetrics(&file, index, &advance, &bearing);
			glyph.advance = advance * size;
			for (int shift = 0; shift < shifts; ++shift) {
				const float offset = static_cast<float>(shift) / shifts;
				int left, top, right, bottom;
				stbtt_GetGlyphBitmapBoxSubpixel(&file, index, size, size, offset, 0, &left, &top, &right, &bottom);
				if (right <= left || bottom <= top)
					continue;
				auto place = Add(right - left, bottom - top);
				place.left = left;
				place.top = top;
				stbtt_MakeGlyphBitmapSubpixel(&file, &Pixel(place, 0, 0), place.width, place.height, picture.width, size, size, offset, 0, index);
				glyph.places[shift] = place;
			}
			fonts[static_cast<size_t>(font)].emplace(letter, glyph);
		}
	}

	const Atlas::Glyph& Atlas::GetGlyph(Font font, int letter) const
	{
		const auto& glyphs = fonts[static_cast<size_t>(font)];
		auto it = glyphs.find(letter);
		if (it == glyphs.end())
			it = glyphs.find('?');
		static const Glyph none;
		return it != glyphs.end() ? it->second : none;
	}

	void Atlas::AddCorner(int radius, bool border)
	{
		const auto place = Add(radius, radius);
		const float inner = static_cast<float>(radius - border_width);
		for (int y = 0; y < radius; ++y)
			for (int x = 0; x < radius; ++x)
				Pixel(place, x, y) = Coverage(x, y, [&](float px, float py) {
					const float distance = std::hypot(radius - px, radius - py);
					return distance <= radius && (!border || distance > inner);
				});
		corners[{ radius, border }] = place;
	}

	const Atlas::Place& Atlas::Corner(int radius, bool border) const
	{
		static const Place none;
		const auto it = corners.find({ radius, border });
		return it != corners.end() ? it->second : none;
	}

	void Atlas::AddCircle(int diameter)
	{
		const auto place = Add(diameter, diameter);
		const float radius = diameter / 2.0f;
		for (int y = 0; y < diameter; ++y)
			for (int x = 0; x < diameter; ++x)
				Pixel(place, x, y) = Coverage(x, y, [&](float px, float py) { return std::hypot(radius - px, radius - py) <= radius; });
		circles[diameter] = place;
	}

	const Atlas::Place& Atlas::Circle(int diameter) const
	{
		static const Place none;
		const auto it = circles.find(diameter);
		return it != circles.end() ? it->second : none;
	}

	void Atlas::AddIcon(Icon icon)
	{
		const int size = Round(ICON_SIZE * scale);
		const auto shapes = ShapesOf(icon);
		const auto place = Add(size, size);
		for (int y = 0; y < size; ++y)
			for (int x = 0; x < size; ++x)
				Pixel(place, x, y) = Coverage(x, y, [&](float px, float py) { return Inside(shapes, px / scale, py / scale); });
		icons[static_cast<size_t>(icon)] = place;
	}

	Canvas::Pixels Canvas::ToPixels(const Area& area) const
	{
		const float scale = atlas.Scale();
		return { Round(area.x * scale), Round(area.y * scale), Round((area.x + area.width) * scale), Round((area.y + area.height) * scale) };
	}

	void Canvas::PushClip(const Area& area)
	{
		auto clip = ToPixels(area);
		if (!clips.empty()) {
			const auto& outer = clips.back();
			clip = { std::max(clip.left, outer.left), std::max(clip.top, outer.top), std::min(clip.right, outer.right), std::min(clip.bottom, outer.bottom) };
		}
		clips.push_back(clip);
	}

	void Canvas::Add(Pixels to, const Atlas::Place& from, const Color& color, int flip)
	{
		if (to.right <= to.left || to.bottom <= to.top || from.width <= 0)
			return;
		float left = static_cast<float>(from.x), right = static_cast<float>(from.x + from.width);
		float top = static_cast<float>(from.y), bottom = static_cast<float>(from.y + from.height);
		if (flip & HORIZONTAL)
			std::swap(left, right);
		if (flip & VERTICAL)
			std::swap(top, bottom);

		// What's outside is cut off here, because the scissor test of OpenGL belongs to the game and to other plugins.
		if (!clips.empty()) {
			const auto& clip = clips.back();
			const Pixels cut = { std::max(to.left, clip.left), std::max(to.top, clip.top), std::min(to.right, clip.right), std::min(to.bottom, clip.bottom) };
			if (cut.right <= cut.left || cut.bottom <= cut.top)
				return;
			const float across = (right - left) / (to.right - to.left), down = (bottom - top) / (to.bottom - to.top);
			right = left + (cut.right - to.left) * across;
			left += (cut.left - to.left) * across;
			bottom = top + (cut.bottom - to.top) * down;
			top += (cut.top - to.top) * down;
			to = cut;
		}

		const auto& picture = atlas.GetPicture();
		const auto add = [&](int x, int y, float u, float v) {
			vertices.push_back({ static_cast<float>(x), static_cast<float>(y), u / picture.width, v / picture.height,
				{ ToByte(color.r), ToByte(color.g), ToByte(color.b), ToByte(color.a) } });
		};
		add(to.left, to.top, left, top);
		add(to.right, to.top, right, top);
		add(to.right, to.bottom, right, bottom);
		add(to.left, to.bottom, left, bottom);
	}

	int Canvas::RadiusFor(const Pixels& to, float radius) const
	{
		const int pixels = Round(radius * atlas.Scale());
		// There's no picture for other sizes, and the corners can't overlap.
		return pixels > 0 && atlas.Corner(pixels, false).width && 2 * pixels <= std::min(to.right - to.left, to.bottom - to.top) ? pixels : 0;
	}

	void Canvas::Corners(const Pixels& to, int radius, bool border, const Color& color)
	{
		const auto& corner = atlas.Corner(radius, border);
		Add({ to.left, to.top, to.left + radius, to.top + radius }, corner, color);
		Add({ to.right - radius, to.top, to.right, to.top + radius }, corner, color, HORIZONTAL);
		Add({ to.left, to.bottom - radius, to.left + radius, to.bottom }, corner, color, VERTICAL);
		Add({ to.right - radius, to.bottom - radius, to.right, to.bottom }, corner, color, HORIZONTAL | VERTICAL);
	}

	Color Canvas::Styled(const Color& color, bool header) const
	{
		if (!style)
			return color;
		const auto same = [&](const Color& other) {
			return std::abs(color.r - other.r) < 0.002f && std::abs(color.g - other.g) < 0.002f && std::abs(color.b - other.b) < 0.002f;
		};
		auto result = color;
		if (!header && same(style->background)) {
			// The system's background, and the plugin's when it uses the color of the look.
			if (std::abs(color.a - style->background.a) < 0.01f)
				result.a = style->background_alpha;
		} else {
			result.a *= header || same(style->title) ? style->header_alpha : style->button_alpha;
		}
		return result;
	}

	float Canvas::Rounded(const Area& area, float round) const
	{
		const float most = std::min(area.width, area.height) / 2;
		// Things that are round at their ends, such as switches, stay like they are.
		if (!style || round <= 0 || round >= most)
			return round;
		return std::min(std::round(round * style->corner / 7), std::floor(most));
	}

	void Canvas::Fill(const Area& area, const Color& color, float round, bool header)
	{
		FillPlain(area, Styled(color, header), Rounded(area, round));
	}

	void Canvas::FillPlain(const Area& area, const Color& color, float round)
	{
		const auto to = ToPixels(area);
		const int radius = RadiusFor(to, round);
		if (radius) {
			Corners(to, radius, false, color);
			AddPart({ to.left + radius, to.top, to.right - radius, to.top + radius }, color);
			AddPart({ to.left + radius, to.bottom - radius, to.right - radius, to.bottom }, color);
		}
		AddPart({ to.left, to.top + radius, to.right, to.bottom - radius }, color);
	}

	void Canvas::Border(const Area& area, const Color& color, float round)
	{
		const auto to = ToPixels(area);
		const int radius = RadiusFor(to, Rounded(area, round)), width = atlas.BorderWidth();
		if (radius)
			Corners(to, radius, true, color);
		// Without round corners, the lines at the top and the bottom have the corners.
		const int side = radius ? radius : width;
		AddPart({ to.left + radius, to.top, to.right - radius, to.top + width }, color);
		AddPart({ to.left + radius, to.bottom - width, to.right - radius, to.bottom }, color);
		AddPart({ to.left, to.top + side, to.left + width, to.bottom - side }, color);
		AddPart({ to.right - width, to.top + side, to.right, to.bottom - side }, color);
	}

	float Canvas::WidthInPixels(const std::vector<int>& letters, Font font) const
	{
		float width = 0;
		for (const int letter : letters)
			width += atlas.GetGlyph(font, letter).advance;
		return width;
	}

	float Canvas::TextWidth(const std::string& text, Font font) const
	{
		return WidthInPixels(Letters(text), font) / atlas.Scale();
	}

	void Canvas::Text(const Area& area, const std::string& text, Font font, const Color& color, Align align)
	{
		const float scale = atlas.Scale(), room = area.width * scale;
		auto letters = Letters(text);
		float width = WidthInPixels(letters, font);
		if (width > room) {
			constexpr int DOTS = 0x2026;
			while (!letters.empty() && width + atlas.GetGlyph(font, DOTS).advance > room) {
				width -= atlas.GetGlyph(font, letters.back()).advance;
				letters.pop_back();
			}
			letters.push_back(DOTS);
			width += atlas.GetGlyph(font, DOTS).advance;
		}

		float pen = area.x * scale;
		if (align != Align::LEFT)
			pen += (room - width) / (align == Align::MIDDLE ? 2 : 1);
		// Capital letters are in the middle.
		constexpr float CAPITAL_HEIGHT = 1490.0f / 2048;
		const int baseline = Round((area.y + area.height / 2) * scale + atlas.Size(font) * CAPITAL_HEIGHT / 2);
		const int shifts = atlas.Shifts(font);
		for (const int letter : letters) {
			const auto& glyph = atlas.GetGlyph(font, letter);
			const int step = Round(pen * shifts);
			const int x = static_cast<int>(std::floor(static_cast<float>(step) / shifts));
			const auto& place = glyph.places[step - x * shifts];
			Add({ x + place.left, baseline + place.top, x + place.left + place.width, baseline + place.top + place.height }, place, color);
			pen += glyph.advance;
		}
	}

	void Canvas::Circle(float x, float y, float diameter, const Color& color)
	{
		const float scale = atlas.Scale();
		const int size = Round(diameter * scale);
		const int left = Round(x * scale - size / 2.0f), top = Round(y * scale - size / 2.0f);
		Add({ left, top, left + size, top + size }, atlas.Circle(size), color);
	}

	void Canvas::DrawIcon(const Area& area, Icon icon, const Color& color)
	{
		const auto& place = atlas.GetIcon(icon);
		const auto to = ToPixels(area);
		const int x = (to.left + to.right - place.width) / 2, y = (to.top + to.bottom - place.height) / 2;
		Add({ x, y, x + place.width, y + place.height }, place, color);
	}
}
// [Plugins] Added end.
