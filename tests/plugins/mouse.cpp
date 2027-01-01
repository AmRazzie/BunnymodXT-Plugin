// [Plugins] Added start: a native plugin for the tests, which shows the mouse pointer.

#include <bxt_plugin.h>

#include <stdio.h>
#include <string.h>

static const bxt_api* api;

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
}

static void BXT_CALL OnCommand(bxt_plugin* plugin, int argc, const char* const*, void*)
{
	if (argc)
		api->mouse_hide(plugin);
	else
		api->print(plugin, api->mouse_show(plugin, 0) || !api->mouse_show(plugin, 1) ? "not shown\n" : "shown\n");
}

BXT_PLUGIN_EXPORT int BXT_CALL bxt_plugin_main(const bxt_api* bxt, bxt_plugin* plugin)
{
	api = bxt;
	if (api->version < 10)
		return 0;
	api->on(plugin, BXT_EVENT_KEY, OnKey, NULL);
	api->on(plugin, BXT_EVENT_MOUSE_LOST, OnLost, NULL);
	api->on(plugin, BXT_EVENT_HUD, OnHud, NULL);
	return api->command(plugin, "bxt_native_menu", OnCommand, NULL);
}
// [Plugins] Added end.
