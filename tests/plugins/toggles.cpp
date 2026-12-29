// [Plugins] Added start: a native plugin for the tests, which draws and reads keys.

#include <bxt_plugin.h>

#include <stdio.h>
#include <string.h>

#ifndef _WIN32
#define __cdecl __attribute__((cdecl))
#endif

static const bxt_api* api;
static bxt_plugin* self;

static void (__cdecl* next_Key_Event)(int, int);
static int (__cdecl* next_HUD_Key_Event)(int, int, const char*);

static void __cdecl Key_Event(int key, int down)
{
	char text[64];
	snprintf(text, sizeof(text), "key %d %d %d\n", key, down, api->keys_off(self));
	api->print(self, text);
	next_Key_Event(key, down);
}

static int __cdecl HUD_Key_Event(int down, int key, const char* binding)
{
	char text[64];
	snprintf(text, sizeof(text), "game key %d %d\n", key, down);
	api->print(self, text);
	return next_HUD_Key_Event(down, key, binding);
}

static void BXT_CALL OnDraw(bxt_plugin* plugin, const char*, void* name)
{
	api->draw_text(plugin, 0, 0, static_cast<const char*>(name), NULL);
}

// Draws outside of the events.
static void BXT_CALL OnFrame(bxt_plugin* plugin, const char*, void*)
{
	const float line[6] = {};
	api->draw_vertices(plugin, BXT_LINES, line, 2);
	char text[64];
	snprintf(text, sizeof(text), "right %d, hidden %d\n", api->draw_text(plugin, 10, 0, "frame", NULL), api->hud_hidden(plugin));
	api->print(plugin, text);
}

static void BXT_CALL OnCommand(bxt_plugin* plugin, int, const char* const*, void* name)
{
	if (!strcmp(static_cast<const char*>(name), "always"))
		api->always_get_keys(plugin);
}

BXT_PLUGIN_EXPORT int BXT_CALL bxt_plugin_main(const bxt_api* bxt, bxt_plugin* plugin)
{
	api = bxt;
	self = plugin;
	static char hud[] = "hud", world[] = "world", labels[] = "labels", always[] = "always", other[] = "other";
	api->on(plugin, BXT_EVENT_HUD, OnDraw, hud);
	api->on(plugin, BXT_EVENT_WORLD, OnDraw, world);
	api->on(plugin, BXT_EVENT_LABELS, OnDraw, labels);
	api->on(plugin, BXT_EVENT_FRAME, OnFrame, NULL);
	return api->version >= 9 && api->command(plugin, "bxt_toggles_always", OnCommand, always)
		&& api->command(plugin, "+bxt_toggles", OnCommand, other) && api->command(plugin, "-bxt_toggles", OnCommand, other)
		&& api->cvar(plugin, "bxt_toggles_x", "0")
		&& api->hook_bxt(plugin, "engine:Key_Event", (void*)Key_Event, (void**)&next_Key_Event)
		&& api->hook_bxt(plugin, "client:HUD_Key_Event", (void*)HUD_Key_Event, (void**)&next_HUD_Key_Event);
}
// [Plugins] Added end.
