// [Plugins] Added start: a native plugin for the tests, which measures the other plugins.

#include <bxt_plugin.h>

#include <stdio.h>
#include <string.h>

static const bxt_api* api;

static void BXT_CALL OnMeasure(bxt_plugin* plugin, int argc, const char* const* argv, void*)
{
	api->measure(plugin, argc == 1 && !strcmp(argv[0], "1"));
}

// Prints milliseconds.
static void BXT_CALL OnTimes(bxt_plugin* plugin, int, const char* const*, void*)
{
	bxt_plugin_times times;
	if (api->plugin_times(plugin, -1, &times))
		api->print(plugin, "wrong index\n");
	for (int i = 0; const char* const name = api->plugin_times(plugin, i, &times); ++i) {
		char text[256];
		snprintf(text, sizeof(text), "%s: %.0f %.0f %.0f %.0f %.0f\n", name, times.hud * 1000, times.world * 1000,
			times.frame * 1000, times.other_events * 1000, times.commands * 1000);
		api->print(plugin, text);
	}
}

BXT_PLUGIN_EXPORT int BXT_CALL bxt_plugin_main(const bxt_api* bxt, bxt_plugin* plugin)
{
	api = bxt;
	return api->version >= 6 && !api->printing_plugin(plugin) && api->command(plugin, "bxt_watch", OnMeasure, NULL)
		&& api->command(plugin, "bxt_watch_times", OnTimes, NULL);
}
// [Plugins] Added end.
