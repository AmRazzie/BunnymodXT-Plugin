/* [Plugins] Added start: this whole file is new, it isn't in the original Bunnymod XT. */
#ifndef BXT_PLUGIN_H
#define BXT_PLUGIN_H

/*
 * The interface for native Bunnymod XT plugins, usable from C, C++ and other languages that can make a 32-bit DLL.
 *
 * A native plugin is a folder in bxt_plugins with plugin.dll (Windows) or plugin.so (Linux). The library exports one
 * function, bxt_plugin_main, which is called when the plugin is loaded. It returns 1, or 0 if the plugin can't work.
 *
 * Everything is called on the game's main thread, and the functions below can only be used from there. The pointers
 * to the API and to the plugin stay valid until the plugin is unloaded. Before that happens the plugin gets the
 * BXT_EVENT_UNLOAD event, where it must stop its threads and undo the changes it made without using this API.
 *
 * Unlike scripts, native plugins have full access to the game and to the computer, and their mistakes can crash
 * the game.
 */

#include <stddef.h>

#ifdef _WIN32
#define BXT_CALL __cdecl
#else
#define BXT_CALL
#endif

#ifdef _WIN32
#define BXT_PLUGIN_EXPORT_ __declspec(dllexport)
#else
#define BXT_PLUGIN_EXPORT_ __attribute__((visibility("default")))
#endif
#ifdef __cplusplus
#define BXT_PLUGIN_EXPORT extern "C" BXT_PLUGIN_EXPORT_
extern "C" {
#else
#define BXT_PLUGIN_EXPORT BXT_PLUGIN_EXPORT_
#endif

/* Functions are only ever added to the end of bxt_api, and the version increases when that happens. */
#define BXT_PLUGIN_API_VERSION 14

typedef struct bxt_plugin bxt_plugin;
typedef struct bxt_cvar bxt_cvar;

typedef enum bxt_event
{
	BXT_EVENT_HUD,    /* Drawing the HUD. Doesn't come while the player has hidden it, see hud_hidden(). */
	BXT_EVENT_WORLD,  /* Drawing the transparent part of the world. Doesn't come either while the HUD is hidden. */
	BXT_EVENT_FRAME,  /* Every client frame. */
	BXT_EVENT_MAP,    /* The server has loaded a map. The text is its name. */
	BXT_EVENT_TIMER,  /* The BXT timer has changed. The text is "start", "stop" or "reset". */
	BXT_EVENT_STUCK,  /* The player is stuck during the player movement. */
	BXT_EVENT_UNLOAD, /* The plugin is about to be unloaded. */
	/* The events below were added in version 5, and older versions never send them. */
	BXT_EVENT_PLUGIN_LOAD,   /* Another plugin has been loaded. The text is its name. */
	BXT_EVENT_PLUGIN_UNLOAD, /* Another plugin is about to be unloaded. The text is its name. See request(). */
	/* The events below were added in version 7. See demo_write(). */
	BXT_EVENT_DEMO_RECORD, /* Recording a demo has started, or goes on in another level. */
	BXT_EVENT_DEMO_PLAY,   /* A demo has started to play, or goes on in another level. */
	BXT_EVENT_DEMO_STOP,   /* Recording or playing has ended. */
	BXT_EVENT_DEMO_DATA,   /* The playing demo has data from this plugin. See demo_read(). */
	/* The event below was added in version 8. See draw_labels(). */
	BXT_EVENT_LABELS,      /* Drawing texts that belong to places in the level, right after BXT_EVENT_HUD. */
	/* The events below were added in version 10. See mouse_show(). */
	BXT_EVENT_KEY,         /* A key or mouse button while this plugin shows the pointer. The text is its name. */
	BXT_EVENT_MOUSE_LOST,  /* The pointer was taken away from this plugin, so close the menu. */
	BXT_EVENT_COUNT
} bxt_event;

typedef enum bxt_render_mode
{
	BXT_RENDER_NORMAL,
	BXT_RENDER_COLOR,
	BXT_RENDER_ADD,
	BXT_RENDER_ALPHA
} bxt_render_mode;

typedef enum bxt_primitive
{
	BXT_TRIANGLES,
	BXT_QUADS,
	BXT_LINES
} bxt_primitive;

typedef struct bxt_player
{
	float origin[3];
	float velocity[3];
	float viewangles[3];
	float health;
	float armor;
	int waterlevel;
	/* 0 if the values come from the client prediction, for example in demos or on other servers. */
	int accurate;
} bxt_player;

typedef struct bxt_screen
{
	int width, height, line_height;
} bxt_screen;

/* Seconds that a plugin has used on the main thread since measuring was turned on. */
typedef struct bxt_plugin_times
{
	double hud, world, frame; /* In these events. */
	double other_events;
	double commands;
} bxt_plugin_times;

/* The fonts of menus. All of them change with the size of text that the player has chosen. */
typedef enum bxt_font
{
	BXT_FONT_SMALL,
	BXT_FONT_SMALL_BOLD,
	BXT_FONT_NORMAL,
	BXT_FONT_BOLD,
	BXT_FONT_TITLE,
	BXT_FONT_LARGE,
	BXT_FONT_COUNT
} bxt_font;

typedef enum bxt_align
{
	BXT_ALIGN_LEFT,
	BXT_ALIGN_MIDDLE,
	BXT_ALIGN_RIGHT
} bxt_align;

typedef enum bxt_icon
{
	BXT_ICON_CLOSE,
	BXT_ICON_DOWN,
	BXT_ICON_PIN,
	BXT_ICON_LOCK,
	BXT_ICON_UNLOCK,
	BXT_ICON_PLAY,
	BXT_ICON_PAUSE,
	BXT_ICON_BACK,
	BXT_ICON_FORWARD,
	BXT_ICON_PREVIOUS,
	BXT_ICON_NEXT,
	BXT_ICON_FOLDER,
	BXT_ICON_RECORD,
	BXT_ICON_PLUS,
	BXT_ICON_MINUS,
	BXT_ICON_CHECK,
	BXT_ICON_COUNT
} bxt_icon;

/* How menus look. The player can change it at any time. New versions can add more to the end. */
typedef struct bxt_menu_look
{
	float width, height; /* Of the screen, in the same units as everything in a menu. */
	float scale; /* Pixels of the screen for each unit. */
	float text_size; /* Of BXT_FONT_NORMAL. */
	float row_height;
	float cursor_speed;
	/* Colors are red, green, blue and opacity, from 0 to 1. The background is as transparent as the player wants it. */
	float accent[4], background[4], title[4], control[4], text[4], gray_text[4], border[4], divider[4], error[4];
	/* Since version 12. The bar for switching menus is this high, at the top of the screen. Keep menus below it. */
	float top;
} bxt_menu_look;

/*
 * For menu_window_begin, since version 13. Set size to sizeof(bxt_menu_window), and everything that you don't use to 0.
 */
typedef struct bxt_menu_window
{
	size_t size;
	const char* title;
	const char* name; /* NULL, or a name for each window of a plugin with more than one. */
	/*
	 * In the units of menus. All sizes are of the room inside, so the title and the footer come on top of the height.
	 * width and height are the size at first. 0 gives a normal size.
	 */
	float width, height;
	float min_width, min_height, max_width, max_height; /* For resizing, 0 for no special limit. */
	int fixed; /* 1 if the player can't resize it. It always has width and height then. */
	int footer; /* 1 for room at the bottom for the help text of menu_window_end(). */
	float title_room; /* For buttons of your own on the title bar, left of the close button. */
} bxt_menu_window;

/* A pinned menu, for pin_begin(). Set size to sizeof(bxt_menu_pin), and what isn't needed to 0. */
typedef struct bxt_menu_pin
{
	size_t size;
	const char* name; /* Which of the pinned menus of the plugin. */
	const char* title;
	float width, height; /* Of the room inside. */
} bxt_menu_pin;

typedef struct bxt_menu_pin_state
{
	float x, y, width, height; /* The room inside. */
	float mouse_x, mouse_y;
	int mouse; /* The pointer is on it, or the button that was pressed on it is still down. */
	int clicked; /* 1 for the left button and 2 for the right one, only once for each click. */
	int held; /* The left button that was pressed on it is still down. */
	int wheel; /* 1 up and -1 down. */
} bxt_menu_pin_state;

/* The room inside of a window, below its title and above its footer. */
typedef struct bxt_menu_area
{
	float x, y, width, height;
	/* The room for your buttons on the title bar, as wide as title_room. */
	float title_x, title_y, title_width, title_height;
} bxt_menu_area;

typedef void (BXT_CALL *bxt_event_fn)(bxt_plugin* plugin, const char* text, void* user);
typedef void (BXT_CALL *bxt_command_fn)(bxt_plugin* plugin, int argc, const char* const* argv, void* user);

typedef struct bxt_api
{
	int version;

	/* Prints to the console. */
	void (BXT_CALL *print)(bxt_plugin* plugin, const char* text);
	/* Puts a console command into the queue. */
	void (BXT_CALL *run)(bxt_plugin* plugin, const char* command);

	void (BXT_CALL *on)(bxt_plugin* plugin, bxt_event event, bxt_event_fn function, void* user);

	/*
	 * The names are the same in the console. These return 0 if the name isn't allowed or is taken. If it's taken by
	 * another plugin, this plugin is unloaded, and the player chooses which of the two to disable.
	 */
	int (BXT_CALL *command)(bxt_plugin* plugin, const char* name, bxt_command_fn function, void* user);
	bxt_cvar* (BXT_CALL *cvar)(bxt_plugin* plugin, const char* name, const char* default_value);
	/* Like strncpy, but always terminates the string. Returns the length of the full value. */
	size_t (BXT_CALL *cvar_string)(bxt_plugin* plugin, bxt_cvar* cvar, char* out, size_t size);
	float (BXT_CALL *cvar_float)(bxt_plugin* plugin, bxt_cvar* cvar);
	void (BXT_CALL *cvar_set)(bxt_plugin* plugin, bxt_cvar* cvar, const char* value);

	void (BXT_CALL *player)(bxt_plugin* plugin, bxt_player* out);
	void (BXT_CALL *screen)(bxt_plugin* plugin, bxt_screen* out);

	/* For BXT_EVENT_HUD. Color is three floats from 0 to 1, or NULL. Returns the x coordinate where the text ends. */
	int (BXT_CALL *draw_text)(bxt_plugin* plugin, int x, int y, const char* text, const float* color);
	/* For BXT_EVENT_HUD. Returns 0 if the point is behind the camera. */
	int (BXT_CALL *world_to_screen)(bxt_plugin* plugin, const float* point, int* x, int* y);

	/* For BXT_EVENT_WORLD. Color is four floats from 0 to 1. Vertices are three floats each. */
	void (BXT_CALL *draw_mode)(bxt_plugin* plugin, bxt_render_mode mode);
	void (BXT_CALL *draw_color)(bxt_plugin* plugin, const float* color);
	void (BXT_CALL *draw_line_width)(bxt_plugin* plugin, float width);
	void (BXT_CALL *draw_vertices)(bxt_plugin* plugin, bxt_primitive primitive, const float* vertices, size_t count);

	/*
	 * The game's own interfaces, for use with the Half-Life SDK. Returns NULL if it's not available at the moment.
	 * "enginefuncs": enginefuncs_t* of the server library.
	 * "cl_enginefuncs": cl_enginefunc_t* of the client library.
	 * "globals": globalvars_t*.
	 * "edicts": edict_t*, only while a server is running.
	 * "player": edict_t*, only while a server is running.
	 * "playermove": playermove_t* of the server library, only while a server is running.
	 * "world_graph": CGraph*, only after the server has loaded the node graph.
	 * Since version 3, also these variables of the engine. Some of them aren't found in every version of the game:
	 * "engine:studio": engine_studio_api_t*.
	 * "engine:movevars": movevars_t*.
	 * "engine:scr_fov_value": float*, the field of view.
	 * "engine:host_frametime": double*.
	 * "engine:demorecording", "engine:demoplayback": int*.
	 * "engine:cvar_vars": cvar_t**, the list of all variables.
	 * "engine:cls", "engine:cl", "engine:svs", "engine:sv": client_static_t*, client_state_t*, server_static_t* and
	 * server_t*. Their layout depends on the version of the game.
	 */
	void* (BXT_CALL *get_interface)(bxt_plugin* plugin, const char* name);

	/* Module is "engine", "client", "server" or a file name. These return NULL if nothing was found. */
	void* (BXT_CALL *module)(bxt_plugin* plugin, const char* module, size_t* size);
	void* (BXT_CALL *symbol)(bxt_plugin* plugin, const char* module, const char* name);
	/* Pattern is hexadecimal bytes, with ?? for any byte: "8B 44 ?? 04". */
	void* (BXT_CALL *find_pattern)(bxt_plugin* plugin, const char* module, const char* pattern);
	/* Returns 0 if the memory can't be read. */
	int (BXT_CALL *read_memory)(bxt_plugin* plugin, const void* address, void* out, size_t size);

	/*
	 * Makes calls to the target go to the detour, and writes a pointer for calling the original function. It's
	 * undone when the plugin is unloaded. Returns 0 if the hook wasn't made, which happens for the functions that are
	 * already hooked by Bunnymod XT or by this plugin. Only works on Windows for now.
	 *
	 * Since version 5 several plugins can hook the same function. The detour of the last plugin is called first, and
	 * its original is the detour of the plugin before it. Older versions return 0 for the second plugin.
	 */
	int (BXT_CALL *hook)(bxt_plugin* plugin, void* target, void* detour, void** original);
	int (BXT_CALL *unhook)(bxt_plugin* plugin, void* target);

	/* The build of the game's engine, for example 6153, or 0 if it's not known. */
	int (BXT_CALL *build_number)(bxt_plugin* plugin);

	/* The functions below were added in version 3. */

	/*
	 * Puts the detour in front of a function that Bunnymod XT hooks. This is the way to use those functions, because
	 * hook() can't. Bunnymod XT finds them in each version of the game, so the plugin doesn't need patterns.
	 *
	 * The name has the module and the function: "client:V_CalcRefdef", "engine:R_Clear", "server:PM_Move". The names
	 * are the ones in HOOK_DECL in BunnymodXT/modules. The detour needs the same parameters and calling convention as
	 * there: __cdecl, or __fastcall for the functions of game classes on Windows.
	 *
	 * Call next to run Bunnymod XT's code and the game's function, or don't call it to skip both. It's a variable of
	 * the plugin, and it changes when other plugins hook the same function, so don't copy its value.
	 *
	 * Can be used before the game's libraries are loaded, and stays after they are loaded again. It's undone when the
	 * plugin is unloaded. Don't unload the plugin from a detour. Returns 0 if Bunnymod XT has no such hook, or if the
	 * plugin already has a detour for it. A detour is never called if the function isn't found in this version of the
	 * game, see game_function().
	 */
	int (BXT_CALL *hook_bxt)(bxt_plugin* plugin, const char* name, void* detour, void** next);
	int (BXT_CALL *unhook_bxt)(bxt_plugin* plugin, const char* name);
	/*
	 * The game's own function, without Bunnymod XT's code and other plugins. Returns NULL if it wasn't found in this
	 * version of the game, or if the library with it isn't loaded yet. Get it again after every map load.
	 */
	void* (BXT_CALL *game_function)(bxt_plugin* plugin, const char* name);

	/* The functions below were added in version 5. */

	/*
	 * Offers functions to other plugins until this plugin is unloaded. They are a pointer to a struct of the plugin,
	 * usually with function pointers, which other plugins get with request(). Give them the struct in a header.
	 *
	 * Start the name with the name of the plugin, such as "camera". Like in bxt_api, only add to the end of the struct,
	 * and increase the version when that happens. If something else changes, offer it with a new name. Use BXT_CALL for
	 * the functions, and only call them on the game's main thread.
	 *
	 * Returns 0 if the name is already taken.
	 */
	int (BXT_CALL *offer)(bxt_plugin* plugin, const char* name, int version, const void* functions);
	/*
	 * Gets what another plugin offers. Returns NULL if no loaded plugin offers this name, or if its version is older
	 * than min_version.
	 *
	 * The pointer can't be used after the other plugin is unloaded, so ask for it every time instead of keeping it. To
	 * keep it, or to give the other plugin a pointer to something in this plugin, handle BXT_EVENT_PLUGIN_UNLOAD. In
	 * that event request() already returns NULL for the functions of that plugin, but calling them still works. It
	 * comes before the BXT_EVENT_UNLOAD of that plugin.
	 *
	 * Plugins are loaded in alphabetical order and can be loaded again at any time, so the other plugin may not be
	 * there yet. BXT_EVENT_PLUGIN_LOAD tells when to try again.
	 */
	const void* (BXT_CALL *request)(bxt_plugin* plugin, const char* name, int min_version);

	/* The functions below were added in version 6. They are for plugins that watch the other ones. */

	/*
	 * Turns measuring the plugins on (1) or off (0). It's off by default, and while it's on for any plugin, the time of
	 * all plugins is measured. Unloading the plugin turns it off.
	 */
	void (BXT_CALL *measure)(bxt_plugin* plugin, int on);
	/*
	 * Gets the name of a loaded plugin and the time it has used. The index starts at 0. Returns NULL if there are no
	 * more plugins. The name can be used until something is loaded or unloaded.
	 *
	 * The time is only from events and commands. What a plugin does in its detours isn't in it, and neither is the time
	 * that other plugins use in the middle of its events.
	 */
	const char* (BXT_CALL *plugin_times)(bxt_plugin* plugin, int index, bxt_plugin_times* out);
	/*
	 * The name of the plugin that is printing to the console right now, for detours of the engine's functions for
	 * printing. Returns NULL if the text isn't from a plugin.
	 */
	const char* (BXT_CALL *printing_plugin)(bxt_plugin* plugin);

	/* The functions below were added in version 7. */

	/*
	 * Saves any data of up to 1 MB in the demo that is being recorded. When the demo is played, the plugin gets it back
	 * at the same moment, with BXT_EVENT_DEMO_DATA. The game and other plugins ignore it, so the demo also plays without
	 * the plugin. The data belongs to the name of the plugin's folder.
	 *
	 * Start your data with a number for its version, so that newer versions of the plugin can still read old demos.
	 *
	 * At BXT_EVENT_DEMO_RECORD, save everything that is needed from there on. A demo that is played can start again at
	 * any time, so at BXT_EVENT_DEMO_PLAY, forget everything from before. Plugins that are loaded in the middle of a demo
	 * get these events too.
	 *
	 * Returns 0 if no demo is being recorded, if BXT_EVENT_DEMO_RECORD hasn't come yet, or if the data is too big.
	 */
	int (BXT_CALL *demo_write)(bxt_plugin* plugin, const void* data, size_t size);
	/* The data for BXT_EVENT_DEMO_DATA, only valid during the event. Returns NULL at other times. */
	const void* (BXT_CALL *demo_read)(bxt_plugin* plugin, size_t* size);

	/* The function below was added in version 8. */

	/*
	 * Sends BXT_EVENT_LABELS to all plugins again. For a plugin that shows another view of the level, such as a camera:
	 * it changes where world_to_screen() puts points, and calls this once for each view. Only call it while the HUD is
	 * drawn, and not from an event.
	 */
	void (BXT_CALL *draw_labels)(bxt_plugin* plugin);

	/* The functions below were added in version 9. */

	/*
	 * Returns 1 while the player has hidden everything that this plugin draws, with bxt_plugins_hud. The plugin doesn't
	 * get the events for drawing then, and draw_text() and draw_vertices() do nothing. If it also draws in other places,
	 * such as detours, check this there. Close an open menu, so that it doesn't keep the mouse.
	 */
	int (BXT_CALL *hud_hidden)(bxt_plugin* plugin);
	/*
	 * Returns 1 while the player has turned off the keybinds of all plugins, with bxt_plugins_keys. Close an open menu
	 * that needs keys then.
	 *
	 * Meanwhile the detours of "engine:Key_Event" and "client:HUD_Key_Event" are only called when a key is released, and
	 * keys don't run the commands of plugins. Commands that start with a minus still come.
	 */
	int (BXT_CALL *keys_off)(bxt_plugin* plugin);
	/*
	 * For a plugin that needs its detours of those two functions for something else than its keybinds. After this they are
	 * always called, and the plugin has to check keys_off() there and give all keys to the game.
	 */
	void (BXT_CALL *always_get_keys)(bxt_plugin* plugin);

	/* The functions below were added in version 10. */

	/* For BXT_EVENT_HUD. Color is four floats from 0 to 1. */
	void (BXT_CALL *fill_box)(bxt_plugin* plugin, int x, int y, int width, int height, const float* color);
	/*
	 * Shows a mouse pointer for a menu. Until it's hidden, the mouse doesn't turn the player, and the plugin gets
	 * BXT_EVENT_KEY. Speed is from 0.05 to 20, with 1 as normal. Since version 11 it can also be 0, for the speed that the
	 * player has chosen for all menus. Returns 0 if the pointer can't be shown, for example
	 * because no level is loaded, the plugin is hidden, or keys_off().
	 *
	 * Only one plugin has the pointer. BXT_EVENT_MOUSE_LOST comes at the next frame if another plugin takes it, if the
	 * player presses Esc and the plugin doesn't keep that key, if the player hides the plugin or turns the keybinds off, or
	 * if the level ends. While the console is open, the game has the mouse and the keys.
	 */
	int (BXT_CALL *mouse_show)(bxt_plugin* plugin, float speed);
	void (BXT_CALL *mouse_hide)(bxt_plugin* plugin);
	/* In the same coordinates as draw_text(). Returns 0 if this plugin doesn't show the pointer. */
	int (BXT_CALL *mouse_position)(bxt_plugin* plugin, int* x, int* y);
	/*
	 * For BXT_EVENT_KEY. The names are the ones for the command bind, in lowercase: "a", "mouse1", "mwheelup", "escape".
	 * key_down() returns 1 if the key is pressed, also when the system repeats it, and 0 if it's released.
	 *
	 * keep_key() keeps a pressed key from the game. The game never gets the mouse buttons, the wheel and Esc, and the plugin
	 * never gets the key for the console.
	 */
	int (BXT_CALL *key_down)(bxt_plugin* plugin);
	void (BXT_CALL *keep_key)(bxt_plugin* plugin);

	/* The functions below were added in version 11. They are for menus that look like the Plugins menu. */

	/* Can be used at any time. Size is sizeof(bxt_menu_look). */
	void (BXT_CALL *menu_look)(bxt_plugin* plugin, bxt_menu_look* out, size_t size);
	/*
	 * Starts drawing a menu, and menu_end() shows it. The functions below only draw between these two. They work where
	 * the HUD is drawn: in BXT_EVENT_HUD and BXT_EVENT_LABELS, or in a detour of a function that draws it. Other drawing of
	 * this plugin can come in between and is above what was drawn before.
	 *
	 * Returns 0 if the plugin is hidden, and then there's nothing to draw.
	 */
	int (BXT_CALL *menu_begin)(bxt_plugin* plugin);
	void (BXT_CALL *menu_end)(bxt_plugin* plugin);
	/*
	 * All places and sizes are in units: pixels when the menus have a size of 100%. Color is four floats from 0 to 1.
	 * Radius is 0, 4, 7 or 8. Other sizes have no round corners.
	 */
	void (BXT_CALL *menu_fill)(bxt_plugin* plugin, float x, float y, float width, float height, const float* color, float radius);
	void (BXT_CALL *menu_border)(bxt_plugin* plugin, float x, float y, float width, float height, const float* color, float radius);
	/* In the middle of the height. Text is UTF-8, and gets "..." at its end if it doesn't fit. */
	void (BXT_CALL *menu_text)(bxt_plugin* plugin, float x, float y, float width, float height, const char* text, const float* color, bxt_font font,
		bxt_align align);
	/* Can be used at any time. */
	float (BXT_CALL *menu_text_width)(bxt_plugin* plugin, const char* text, bxt_font font);
	/* Around this point. The diameter is 10 or 14. */
	void (BXT_CALL *menu_circle)(bxt_plugin* plugin, float x, float y, float diameter, const float* color);
	/* In the middle of this area. Icons are 16 units wide and high. */
	void (BXT_CALL *menu_icon)(bxt_plugin* plugin, float x, float y, float width, float height, bxt_icon icon, const float* color);
	/* Nothing is drawn outside of this until menu_unclip(), and also not outside of the ones before it. */
	void (BXT_CALL *menu_clip)(bxt_plugin* plugin, float x, float y, float width, float height);
	void (BXT_CALL *menu_unclip)(bxt_plugin* plugin);
	/* Where the pointer is, in units. Can be used at any time. Returns 0 if this plugin doesn't show the pointer. */
	int (BXT_CALL *menu_mouse)(bxt_plugin* plugin, float* x, float* y);

	/* The function below was added in version 12. Also put "api": 12 in plugin.json. */

	/*
	 * Tells that the menu of the plugin opens (1) or closes (0). This is only for the full menu, not for things that stay
	 * on the screen without it, such as pinned buttons. While it's open, there's a bar at the top of the screen for
	 * switching to the menus of other plugins, which need "menu" in their plugin.json. "title" there is the name on the
	 * bar, and without it the folder's name is used.
	 *
	 * Only one menu is open at a time: opening this one sends BXT_EVENT_MOUSE_LOST to the plugins with another open
	 * menu, also if they don't have the pointer. Call this before mouse_show(), which returns 0 while another menu has
	 * the pointer and this one isn't open, so that pinned things don't close it. BXT_EVENT_MOUSE_LOST also means that
	 * this menu isn't open anymore. Returns 0 if the menu can't be open now, for example because no level is loaded.
	 */
	int (BXT_CALL *menu_open)(bxt_plugin* plugin, int open);

	/* The functions below were added in version 13. Also put "api": 13 in plugin.json. */

	/*
	 * The window of a menu, which works like the one of the Plugins menu: the plugin system draws its frame, title and
	 * close button, moves and resizes it with the mouse, and remembers where the player has put it. It's optional, and a
	 * plugin can draw a window of its own instead.
	 *
	 * Call menu_window_begin where menu_begin() would be, draw what's inside of the area with the menu_ functions, and
	 * then call menu_window_end. It also starts and shows the drawing, so menu_begin() and menu_end() aren't needed.
	 *
	 * Returns 0 if there's nothing to draw, which is when the menu isn't open with menu_open(1) or the plugin is hidden.
	 * Don't call menu_window_end then.
	 *
	 * Clicks on the title, the close button and the edges aren't sent to the plugin, but the ones in title_room are. The close button closes the menu
	 * with BXT_EVENT_MOUSE_LOST.
	 */
	int (BXT_CALL *menu_window_begin)(bxt_plugin* plugin, const bxt_menu_window* window, bxt_menu_area* inside);
	/* help is the text for the footer, or NULL. */
	void (BXT_CALL *menu_window_end)(bxt_plugin* plugin, const char* help);

	/* The functions below were added in version 14. Also put "api": 14 in plugin.json. */

	/*
	 * A pinned menu, which stays on the screen also without the full menu. The plugin system draws its frame, header and
	 * pin button, moves it with the mouse, and remembers where it is and whether it's pinned. Each plugin decides which
	 * of its menus can be pinned, and pins them with pin_set().
	 *
	 * Call pin_begin in BXT_EVENT_HUD for each of them, draw what's inside with the menu_ functions, and then call
	 * pin_end. Returns 0 if there's nothing to draw, because it isn't pinned or it's hidden. Don't call pin_end then.
	 *
	 * Clicks on a pinned menu don't come as BXT_EVENT_KEY and never close a menu. They are in the state, also when
	 * another plugin has the pointer. size is sizeof(bxt_menu_pin_state).
	 */
	int (BXT_CALL *pin_begin)(bxt_plugin* plugin, const bxt_menu_pin* pin, bxt_menu_pin_state* state, size_t size);
	void (BXT_CALL *pin_end)(bxt_plugin* plugin);
	/*
	 * Returns -1 if this pinned menu was never pinned or unpinned, 0 if it isn't pinned and 1 if it is. x and y get the
	 * place of its corner at the top left, or -1 if it doesn't have one yet. They can be NULL.
	 */
	int (BXT_CALL *pin_get)(bxt_plugin* plugin, const char* name, float* x, float* y);
	/* Pins or unpins it. With x and y from 0 it's also moved there, otherwise it keeps its place. */
	void (BXT_CALL *pin_set)(bxt_plugin* plugin, const char* name, int pinned, float x, float y);
	/*
	 * Hides all pinned menus of this plugin (1) or shows them again (0), for example while its HUD is hidden. While the
	 * plugin has the pointer, they are shown anyway.
	 */
	void (BXT_CALL *pins_hidden)(bxt_plugin* plugin, int hidden);
} bxt_api;

typedef int (BXT_CALL *bxt_plugin_main_fn)(const bxt_api* api, bxt_plugin* plugin);

#ifdef __cplusplus
}
#endif

#endif
/* [Plugins] Added end. */
