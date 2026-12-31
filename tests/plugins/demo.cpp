// [Plugins] Added start: a small native plugin for the tests, which saves data in demos and prints what it gets back.

#include <bxt_plugin.h>

#include <string>

static const bxt_api* api;

static void BXT_CALL OnRecord(bxt_plugin* plugin, const char*, void*)
{
	const char data[] = { 'a', 0, 'b' };
	api->print(plugin, api->demo_write(plugin, data, sizeof(data)) ? "native: saved\n" : "native: not saved\n");
}

static void BXT_CALL OnData(bxt_plugin* plugin, const char*, void*)
{
	size_t size;
	const auto data = static_cast<const char*>(api->demo_read(plugin, &size));
	const bool same = size == 3 && data[0] == 'a' && data[1] == 0 && data[2] == 'b';
	api->print(plugin, same ? "native: same\n" : "native: different\n");
}

BXT_PLUGIN_EXPORT int BXT_CALL bxt_plugin_main(const bxt_api* bxt, bxt_plugin* plugin)
{
	api = bxt;
	api->on(plugin, BXT_EVENT_DEMO_RECORD, OnRecord, nullptr);
	api->on(plugin, BXT_EVENT_DEMO_DATA, OnData, nullptr);
	if (api->demo_write(plugin, "", 0) || api->demo_read(plugin, nullptr))
		api->print(plugin, "native: wrong\n");
	return 1;
}
// [Plugins] Added end.
