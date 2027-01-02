// [Plugins] Added start: a native plugin for the tests, which shows the mouse pointer.

#include <bxt_plugin.h>

#include <stdio.h>
#include <string.h>

static const bxt_api* api;
static int draws = 0; /* 1 draws a menu, and 2 forgets the end of it. 3 draws a window. */

static void BXT_CALL OnKey(bxt_plugin* plugin, const char* key, void*)
{
	int x = 0, y = 0;
	const int shown = api->mouse_position(plugin, &x, &y);
	char text[64];
	snprintf(text, sizeof(text), "%s %d %d %d %d\n", key, api->key_down(plugin), shown, x, y);
	api->print(plugin, text);
	if (!strcmp(key, "k"))
		api->keep_key(plugin);
}

static void BXT_CALL OnLost(bxt_plugin* plugin, const char*, void*)
{
	api->print(plugin, "lost\n");
}

static void BXT_CALL OnHud(bxt_plugin* plugin, const char*, void*)
{
	const float color[] = { 1, 0, 0, 0.5f };
	api->fill_box(plugin, 1, 2, 3, 4, color);
	api->fill_box(plugin, 1, 2, 0, 4, color);

	/* Without the beginning nothing is drawn. */
	api->menu_fill(plugin, 0, 0, 500, 500, color, 0);
	if (draws == 3) {
		bxt_menu_window window;
		memset(&window, 0, sizeof(window));
		window.size = sizeof(window);
		window.title = "Native";
		window.width = 300;
		window.height = 200;
		window.fixed = 1;
		window.footer = 1;
		bxt_menu_area inside;
		if (!api->menu_window_begin(plugin, &window, &inside))
			return;
		char text[64];
		snprintf(text, sizeof(text), "inside %.0f %.0f\n", inside.width, inside.height);
		api->print(plugin, text);
		api->menu_fill(plugin, inside.x, inside.y, 10, 10, color, 0);
		api->menu_window_end(plugin, "Help");
		return;
	}
	if (!draws || !api->menu_begin(plugin))
		return;
	bxt_menu_look look;
	api->menu_look(plugin, &look, sizeof(look));
	api->menu_fill(plugin, 10, 20, 100, 40, look.background, 7);
	api->menu_border(plugin, 10, 20, 100, 40, look.border, 7);
	api->menu_clip(plugin, 10, 20, 100, 40);
	api->menu_text(plugin, 10, 20, 300, 20, "Some text", look.text, BXT_FONT_NORMAL, BXT_ALIGN_MIDDLE);
	api->menu_circle(plugin, 20, 50, 14, look.accent);
	api->menu_icon(plugin, 90, 40, 40, 40, BXT_ICON_CHECK, look.accent);
	api->menu_unclip(plugin);
	api->menu_unclip(plugin);
	api->menu_text(plugin, 10, 20, 300, 20, "Some text", look.text, (bxt_font)99, BXT_ALIGN_MIDDLE);
	api->fill_box(plugin, 5, 5, 7, 7, color);
	api->menu_icon(plugin, 50, 40, 20, 20, BXT_ICON_CLOSE, look.accent);
	if (draws == 1)
		api->menu_end(plugin);
}

static void BXT_CALL OnDraw(bxt_plugin* plugin, int argc, const char* const* argv, void*)
{
	draws = argc ? argv[0][0] - '0' : 0;
	if (draws == 3)
		api->menu_open(plugin, 1);
	/* A plugin that only knows the beginning of the look. */
	bxt_menu_look look;
	memset(&look, 1, sizeof(look));
	const float before = look.scale;
	api->menu_look(plugin, &look, offsetof(bxt_menu_look, scale));
	float x = 0, y = 0;
	const int shown = api->menu_mouse(plugin, &x, &y);
	char text[100];
	snprintf(text, sizeof(text), "%.0f %.0f %d %d %.0f %.0f %d\n", look.width, look.height, look.scale == before, shown, x, y,
		api->menu_text_width(plugin, "Wide", BXT_FONT_LARGE) > api->menu_text_width(plugin, "Wide", BXT_FONT_NORMAL));
	api->print(plugin, text);
}

static void BXT_CALL OnCommand(bxt_plugin* plugin, int argc, const char* const*, void*)
{
	if (argc)
		api->mouse_hide(plugin);
	else
		api->print(plugin, api->mouse_show(plugin, 0.01f) || !api->mouse_show(plugin, 0) || !api->mouse_show(plugin, 1) ? "not shown\n" : "shown\n");
}

BXT_PLUGIN_EXPORT int BXT_CALL bxt_plugin_main(const bxt_api* bxt, bxt_plugin* plugin)
{
	api = bxt;
	if (api->version < 11)
		return 0;
	api->on(plugin, BXT_EVENT_KEY, OnKey, NULL);
	api->on(plugin, BXT_EVENT_MOUSE_LOST, OnLost, NULL);
	api->on(plugin, BXT_EVENT_HUD, OnHud, NULL);
	api->command(plugin, "bxt_native_draw", OnDraw, NULL);
	return api->command(plugin, "bxt_native_menu", OnCommand, NULL);
}
// [Plugins] Added end.
