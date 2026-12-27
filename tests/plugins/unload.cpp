// [Plugins] Added start: a small native plugin for the tests. It has a detour around the game's function that runs the
// console commands, so the command that unloads it runs inside of its own code.

#include <bxt_plugin.h>

#include <stdio.h>

static const bxt_api* api;
static bxt_plugin* self;
static void (*next_Cbuf_Execute)();
static int (BXT_CALL *original)(int x);

static int BXT_CALL Detour(int x)
{
	return original(x) + 1;
}

static void BXT_CALL OnCommand(bxt_plugin* plugin, int, const char* const*, void*)
{
	api->print(plugin, "unload-test: command\n");
}

static void Cbuf_Execute()
{
	int (BXT_CALL *const kept)(int) = original;
	next_Cbuf_Execute();
	// The plugin can be unloaded now, and it still has to get back to the game from here.
	void* next;
	char text[128];
	snprintf(text, sizeof(text), "unload-test: after %d %d, command %d, hook %d\n", kept(5), original(5),
		api->command(self, "bxt_unload_test_late", OnCommand, NULL),
		api->hook_bxt(self, "engine:Cbuf_Execute", reinterpret_cast<void*>(Cbuf_Execute), &next));
	api->print(self, text);
}

BXT_PLUGIN_EXPORT int BXT_CALL bxt_plugin_main(const bxt_api* bxt, bxt_plugin* plugin)
{
	static int times;
	api = bxt;
	self = plugin;
	char text[64];
	snprintf(text, sizeof(text), "unload-test: main %d\n", ++times);
	api->print(plugin, text);
	return api->hook_bxt(plugin, "engine:Cbuf_Execute", reinterpret_cast<void*>(Cbuf_Execute),
			reinterpret_cast<void**>(&next_Cbuf_Execute))
		&& api->hook(plugin, api->get_interface(plugin, "test_function"), reinterpret_cast<void*>(Detour),
			reinterpret_cast<void**>(&original));
}
// [Plugins] Added end.
