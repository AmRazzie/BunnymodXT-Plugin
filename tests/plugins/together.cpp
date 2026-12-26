// [Plugins] Added start: two small native plugins for the tests. One offers functions, and the other one asks for them.
// Both hook the same function of the fake game.

#include <bxt_plugin.h>

#include <stdio.h>
#include <string.h>

typedef struct test_functions
{
	int (BXT_CALL *answer)();
} test_functions;

static const bxt_api* api;
static int (BXT_CALL *original)(int x);

static int Hook(bxt_plugin* plugin, int (BXT_CALL *detour)(int x))
{
	void* const target = api->get_interface(plugin, "test_function");
	return api->hook(plugin, target, reinterpret_cast<void*>(detour), reinterpret_cast<void**>(&original));
}

#ifdef OFFER

static int BXT_CALL Detour(int x)
{
	return original(x) * 2 - 9;
}

static int BXT_CALL Answer()
{
	return 42;
}

static void BXT_CALL OnUnload(bxt_plugin* plugin, const char*, void*)
{
	api->print(plugin, "offer: unload\n");
}

BXT_PLUGIN_EXPORT int BXT_CALL bxt_plugin_main(const bxt_api* bxt, bxt_plugin* plugin)
{
	static const test_functions functions = { Answer };
	api = bxt;
	api->on(plugin, BXT_EVENT_UNLOAD, OnUnload, NULL);
	return api->offer(plugin, "test", 2, &functions) && !api->offer(plugin, "test", 3, &functions)
		&& !api->offer(plugin, "", 1, &functions) && !api->offer(plugin, "nothing", 1, NULL)
		&& Hook(plugin, Detour);
}

#else

static const test_functions* kept;

static int BXT_CALL Detour(int x)
{
	return original(x) + 100;
}

static void BXT_CALL OnPlugin(bxt_plugin* plugin, const char* name, void* user)
{
	const auto functions = static_cast<const test_functions*>(api->request(plugin, "test", 2));
	char text[128];
	if (user) {
		snprintf(text, sizeof(text), "a-request: load %s %d\n", name, functions != NULL);
		kept = functions;
	} else {
		snprintf(text, sizeof(text), "a-request: unload %s %d, kept %d\n", name, functions != NULL,
			kept && !functions ? kept->answer() : 0);
		if (!functions)
			kept = NULL;
	}
	api->print(plugin, text);
}

static void BXT_CALL OnCommand(bxt_plugin* plugin, int, const char* const*, void*)
{
	const auto functions = static_cast<const test_functions*>(api->request(plugin, "test", 1));
	if (!functions) {
		api->print(plugin, "nothing\n");
		return;
	}
	char text[128];
	snprintf(text, sizeof(text), "answer %d, newer %d, unknown %d\n", functions->answer(),
		api->request(plugin, "test", 3) != NULL, api->request(plugin, "unknown", 0) != NULL);
	api->print(plugin, text);
}

BXT_PLUGIN_EXPORT int BXT_CALL bxt_plugin_main(const bxt_api* bxt, bxt_plugin* plugin)
{
	static int load;
	api = bxt;
	api->on(plugin, BXT_EVENT_PLUGIN_LOAD, OnPlugin, &load);
	api->on(plugin, BXT_EVENT_PLUGIN_UNLOAD, OnPlugin, NULL);
	return api->command(plugin, "bxt_request", OnCommand, NULL) && Hook(plugin, Detour);
}

#endif
// [Plugins] Added end.
