// [Plugins] Added start: this whole file is new, it isn't in the original Bunnymod XT.
#include "../stdafx.hpp"

#include "test_panel.hpp"

namespace Plugins
{
	namespace
	{
		using Area = Canvas::Area;
		using Align = Canvas::Align;

		constexpr Color Hex(unsigned color, float opacity = 1)
		{
			return { (color >> 16 & 0xFF) / 255.0f, (color >> 8 & 0xFF) / 255.0f, (color & 0xFF) / 255.0f, opacity };
		}
		constexpr Color TITLE = Hex(0x23262B), FOOTER = Hex(0x0D0E11), BORDER = Hex(0x565B61), DIVIDER = Hex(0x35383D), CONTROL = Hex(0x30343A),
			TEXT = Hex(0xF4F4F2), GRAY = Hex(0xBEC4CB), ACCENT = Hex(0xFFB01A), ON_ACCENT = Hex(0x111214), ACTIVE = Hex(0x382D1B),
			SELECTED = Hex(0x49371B), CATEGORY = Hex(0x342B1A), CATEGORY_TEXT = Hex(0xFFBE47), BAD = Hex(0xFF948B), SWITCH_OFF = Hex(0x616872);
		constexpr Color PANEL = Hex(0x101114, 0.96f), PIN = Hex(0x101114, 0.93f);
		constexpr float ROW = 26;

		class Style
		{
		public:
			Style(Canvas& canvas, bool medium)
				: canvas(canvas)
				, normal(medium ? Font::MEDIUM : Font::SMALL)
				, bold(medium ? Font::MEDIUM_BOLD : Font::SMALL_BOLD)
			{
			}

			void Bar(float width)
			{
				canvas.Fill({ 0, 0, width, 42 }, Hex(0x101114, 0.96f));
				canvas.Fill({ 0, 41, width, 1 }, DIVIDER);
				float x = 12;
				for (const std::string name : { "Plugins", "Studio", "HLinspect", "Presets" }) {
					const bool active = name == "Studio";
					const float wide = canvas.TextWidth(name, Font::TITLE) + 24;
					if (active) {
						canvas.Fill({ x, 0, wide, 42 }, ACTIVE, 4);
						canvas.Fill({ x, 39, wide, 3 }, ACCENT);
					}
					canvas.Text({ x, 0, wide, 42 }, name, Font::TITLE, active ? ACCENT : TEXT, Align::MIDDLE);
					x += wide;
				}
				canvas.Text({ width - 300, 0, 288, 42 }, "Test panel: nothing here can be clicked", normal, GRAY, Align::RIGHT);
			}

			void Window(const Area& area, const std::string& name, const Color& color, float title)
			{
				canvas.Fill(area, color, 7);
				canvas.Fill({ area.x, area.y, area.width, title }, TITLE, 7);
				canvas.Text({ area.x + 10, area.y, area.width - 60, title }, name, bold, TEXT);
			}

			void Header(const Area& row, const std::string& name)
			{
				canvas.Fill({ row.x, row.y + 1, row.width, row.height - 2 }, CATEGORY);
				canvas.DrawIcon({ row.x + 2, row.y, 16, row.height }, Icon::MINUS, CATEGORY_TEXT);
				canvas.Text({ row.x + 20, row.y, row.width - 24, row.height }, name, bold, CATEGORY_TEXT);
			}

			void Camera(const Area& row, const std::string& name, bool selected, int lock)
			{
				if (selected) {
					canvas.Fill({ row.x, row.y + 1, row.width, row.height - 2 }, SELECTED);
					canvas.Fill({ row.x, row.y + 1, 3, row.height - 2 }, ACCENT);
				}
				canvas.Text({ row.x + 9, row.y, row.width - 34, row.height }, name, selected ? bold : normal, selected ? CATEGORY_TEXT : TEXT);
				if (lock)
					canvas.DrawIcon({ row.x + row.width - 24, row.y, 20, row.height }, lock == 2 ? Icon::LOCK : Icon::UNLOCK, lock == 2 ? ACCENT : GRAY);
			}

			void Name(const Area& row, const std::string& name)
			{
				canvas.Text({ row.x + 6, row.y, row.width * 0.44f, row.height }, name, normal, TEXT);
				canvas.Fill({ row.x, row.y + row.height - 1, row.width, 1 }, Hex(0x35383D, 0.5f));
			}

			void Slider(const Area& row, const std::string& name, float part, const std::string& value)
			{
				Name(row, name);
				const float x = row.x + row.width * 0.46f, width = row.width * 0.42f, middle = row.y + row.height / 2;
				canvas.Fill({ x, middle - 3, width, 6 }, CONTROL);
				canvas.Fill({ x, middle - 3, width * part, 6 }, ACCENT);
				canvas.Circle(x + width * part, middle, 14, ACCENT);
				canvas.Text({ row.x + row.width - 50, row.y, 44, row.height }, value, normal, TEXT, Align::RIGHT);
			}

			void Choice(const Area& row, const std::string& name, const std::string& value)
			{
				Name(row, name);
				const float x = row.x + row.width * 0.38f;
				const Area box = { x, row.y + 2, row.x + row.width - x - 3, row.height - 4 };
				canvas.Fill(box, CONTROL, 4);
				canvas.Text({ box.x + 8, box.y, box.width - 30, box.height }, value, normal, TEXT);
				canvas.DrawIcon({ box.x + box.width - 20, box.y, 16, box.height }, Icon::DOWN, GRAY);
			}

			void Switch(const Area& row, const std::string& name, bool on)
			{
				Name(row, name);
				const Area box = { row.x + row.width - 36, row.y + row.height / 2 - 8, 30, 16 };
				canvas.Fill(box, on ? ACCENT : SWITCH_OFF, 8);
				canvas.Circle(box.x + (on ? 22 : 8), box.y + 8, 10, on ? ON_ACCENT : TEXT);
			}

			void Button(const Area& area, const std::string& name, bool important = false)
			{
				canvas.Fill(area, important ? ACCENT : CONTROL, 4);
				canvas.Text({ area.x + 4, area.y, area.width - 8, area.height }, name, important ? bold : normal, important ? ON_ACCENT : TEXT, Align::MIDDLE);
			}

			void Button(const Area& area, Icon icon, const Color& color = TEXT)
			{
				canvas.Fill(area, CONTROL, 4);
				canvas.DrawIcon(area, icon, color);
			}

			void Pin(const Area& area, const std::string& name, const std::vector<std::pair<std::string, std::string>>& buttons)
			{
				Window(area, name, PIN, 26);
				canvas.DrawIcon({ area.x + area.width - 24, area.y, 20, 26 }, Icon::PIN, ACCENT);
				Area row = { area.x + 5, area.y + 28, area.width - 10, ROW };
				for (const auto& [text, key] : buttons) {
					canvas.Text({ row.x + 4, row.y, row.width - 50, ROW }, text, normal, TEXT);
					canvas.Text({ row.x, row.y, row.width - 4, ROW }, key, normal, GRAY, Align::RIGHT);
					row.y += ROW;
					canvas.Fill({ row.x, row.y - 1, row.width, 1 }, Hex(0x35383D, 0.5f));
				}
				canvas.Border(area, BORDER, 7);
			}

			Canvas& canvas;
			const Font normal, bold;
		};

		void DrawMenu(Canvas& canvas, bool medium, float width, const std::string& about, const std::string& speed)
		{
			Style style(canvas, medium);
			const Font normal = style.normal, bold = style.bold;
			style.Bar(width);

			const Area panel = { 16, 58, 604, 514 };
			style.Window(panel, "Studio", PANEL, 28);
			canvas.DrawIcon({ panel.x + panel.width - 26, panel.y, 20, 28 }, Icon::CLOSE, GRAY);
			float x = panel.x + 6;
			for (const std::string name : { "Cameras", "Campath", "Demos", "Saves", "Options" }) {
				const bool active = name == "Cameras";
				const float wide = canvas.TextWidth(name, bold) + 18;
				if (active) {
					canvas.Fill({ x, 88, wide, 28 }, ACTIVE, 4);
					canvas.Fill({ x, 114, wide, 2 }, ACCENT);
				}
				canvas.Text({ x, 86, wide, 32 }, name, bold, active ? ACCENT : TEXT, Align::MIDDLE);
				x += wide;
			}
			const Area search = { x + 8, 90, panel.x + panel.width - x - 14, 24 };
			canvas.Fill(search, FOOTER, 4);
			canvas.Border(search, BORDER, 4);
			canvas.Text({ search.x + 8, search.y, 100, search.height }, "Search", normal, GRAY);
			canvas.Text({ search.x, search.y, search.width - 8, search.height }, "I", normal, GRAY, Align::RIGHT);

			const float top = 120, bottom = panel.y + panel.height - 44;
			canvas.Fill({ panel.x + 193, top, 1, bottom - top }, DIVIDER);
			Area row = { panel.x + 6, top + 4, 182, ROW };
			style.Header(row, "Cameras");
			const struct { const char* name; bool selected; int lock; } cameras[] = {
				{ "Free camera", false, 1 }, { "Third person", false, 0 }, { "Free camera 2", false, 2 }, { "Watch an entity", true, 1 },
				{ "K\xC3\xA4yt\xC3\xA4v\xC3\xA4, a camera with a long name", false, 1 },
			};
			for (const auto& camera : cameras) {
				row.y += ROW;
				style.Camera(row, camera.name, camera.selected, camera.lock);
			}
			style.Button({ panel.x + 8, bottom - 64, 148, 28 }, "New camera", true);
			style.Button({ panel.x + 160, bottom - 64, 26, 28 }, "?");
			style.Button({ panel.x + 8, bottom - 32, 178, 28 }, "Simple settings");

			const Area list = { panel.x + 198, top + 34, 400, bottom - top - 38 };
			canvas.Text({ list.x + 4, top, 240, 34 }, "Watch an entity", Font::LARGE, TEXT);
			style.Button({ list.x + 322, top + 4, 74, 26 }, "Actions");
			canvas.PushClip(list);
			row = { list.x, list.y, list.width, ROW };
			const auto next = [&row] { const auto current = row; row.y += ROW; return current; };
			style.Header(next(), "View");
			style.Slider(next(), "Field of view", 0.57f, "90");
			style.Switch(next(), "Camera grid", false);
			style.Switch(next(), "Plugin drawings", true);
			style.Header(next(), "Following");
			style.Choice(next(), "Follow", "An entity");
			style.Choice(next(), "Follow style", "Stays and watches");
			style.Slider(next(), "Turn left/right", 0.5f, "0");
			style.Slider(next(), "Tilt", 0.5f, "0");
			style.Slider(next(), "Smoothness", 0.1f, "0.2");
			style.Slider(next(), "Steady in jumps", 0.0f, "0");
			style.Choice(next(), "Up and down", "Follows you");
			style.Choice(next(), "When out of view", "Keeps following");
			canvas.PopClip();

			canvas.Fill({ panel.x, bottom, panel.width, 44 }, FOOTER, 7);
			canvas.Fill({ panel.x, bottom, panel.width, 1 }, DIVIDER);
			canvas.Text({ panel.x + 10, bottom + 3, panel.width - 20, 20 }, about, normal, TEXT);
			canvas.Text({ panel.x + 10, bottom + 21, panel.width - 20, 20 }, speed, normal, GRAY);
			canvas.Border(panel, BORDER, 7);

			style.Pin({ width - 198, 50, 190, 212 }, "Cameras", { { "New camera", "N" }, { "Place last preset", "P" }, { "Control camera", "" },
				{ "Remove", "Del" }, { "Lock", "K" }, { "Undo", "Backspace" }, { "Turn with mouse", "T" } });
			style.Pin({ width - 380, 50, 176, 238 }, "Controls", { { "Freecam", "F" }, { "Switch view", "C" }, { "Camera grid", "" },
				{ "Previous camera", "" }, { "Next camera", "X" }, { "Record video", "V" }, { "Hide picture", "H" }, { "Hide HUD", "U" } });
			const Area demos = { width - 608, 50, 222, 238 };
			style.Pin(demos, "Demos", { { "demos", "" }, { "Projectile test", "1:30" }, { "Run 00", "0:42" }, { "Run 01", "0:42" } });
			canvas.Fill({ demos.x + 8, demos.y + 144, 206, 6 }, CONTROL);
			canvas.Fill({ demos.x + 8, demos.y + 144, 84, 6 }, ACCENT);
			canvas.Circle(demos.x + 92, demos.y + 147, 14, ACCENT);
			constexpr Icon icons[] = { Icon::PREVIOUS, Icon::BACK, Icon::PLAY, Icon::FORWARD, Icon::NEXT, Icon::MINUS, Icon::PAUSE, Icon::PLUS, Icon::FOLDER, Icon::RECORD };
			for (int i = 0; i < 10; ++i)
				style.Button({ demos.x + 6 + i % 5 * 42.5f, demos.y + 166 + i / 5 * 32.0f, 40, 28 }, icons[i], icons[i] == Icon::RECORD ? BAD : TEXT);
		}
	}

	void TestPanel::Draw()
	{
		if (mode == Mode::OFF)
			return;
		const auto screen = engine.Screen();
		if (screen.width <= 0 || screen.height <= 0)
			return;
		const auto seconds = [] { return std::chrono::duration<double>(std::chrono::steady_clock::now().time_since_epoch()).count(); };
		const float scale = chosen_scale > 0 ? chosen_scale : MenuScale(screen.width, screen.height);
		if (!atlas || atlas->Scale() != scale) {
			atlas = std::make_unique<Atlas>(scale);
			++version;
		}

		const double start = seconds();
		const bool medium = mode == Mode::MEDIUM_TEXT;
		std::ostringstream about;
		about << "Text size " << (medium ? 13 : 12) << ". Window " << screen.width << "x" << screen.height << ", menus " << scale * 100 << "%. Game " << engine.BuildNumber() << ".";
		Canvas canvas(*atlas);
		DrawMenu(canvas, medium, screen.width / scale, about.str(), speed);
		engine.DrawPicture(atlas->GetPicture(), version, canvas.Vertices());
		const double end = seconds();

		drawing += end - start;
		++frames;
		constexpr double HALF = 0.5;
		if (since == 0 || end - since > 10 * HALF) {
			// The first frame, or the panel wasn't there for a while.
			since = end;
			drawing = 0;
			frames = 0;
		} else if (end - since >= HALF) {
			std::ostringstream text;
			text << std::fixed << std::setprecision(2) << "Drawing this takes " << drawing / frames * 1000 << " ms of each frame, at "
				<< std::setprecision(0) << frames / (end - since) << " frames per second.";
			speed = text.str();
			since = end;
			drawing = 0;
			frames = 0;
		}
	}
}
// [Plugins] Added end.
