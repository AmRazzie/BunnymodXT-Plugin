# Plugins for Bunnymod XT

## Using plugins

1. Make a folder called `bxt_plugins` next to `BunnymodXT-Plugin.dll` (or `libBunnymodXT.so` on Linux).
2. Copy the plugin's folder into it, for example `bxt_plugins/tankfird/main.lua`.
3. Run `bxt_plugins_enable 1` in the console, and then `bxt_plugins_load tankfird`, with the name of the plugin's folder. You only need to do this once for each plugin.

| Command | What it does |
| --- | --- |
| `bxt_plugins_enable 1` | Turns plugins on and loads the ones you have loaded before. They are off by default. |
| `bxt_plugins_enable 0` | Unloads everything and turns plugins off. |
| `bxt_plugins_load <name>` | Loads one plugin, or reloads it after a change to its files. It stays loaded until you unload it. |
| `bxt_plugins_unload <name>` | Unloads one plugin. It stays unloaded until you load it again. |
| `bxt_plugins_reload <name>` | Unloads one plugin, and asks if it should be loaded again. Replace its files, and then type `y`. With `n` it stays unloaded. |
| `bxt_plugins_reset <name>` | Sets all variables of one plugin to their default values. |
| `bxt_plugins_load all`, `bxt_plugins_unload all`, `bxt_plugins_reset all` | Do the same for all plugins in the folder. `bxt_plugins_reload all` is for the loaded ones. |
| `bxt_plugins_menu` | Opens the menu of the plugin system, or closes it. |
| `bxt_plugins_list` | Shows the loaded plugins, and then the unloaded ones. |
| `bxt_plugins_info <name>` | Shows the version, author, description and error of one plugin, or of `all`. |
| `bxt_plugins_hud <name>` | Hides everything that one plugin draws, or shows it again. With `all` it's for all plugins. Add `0` to hide or `1` to show. |
| `bxt_plugins_keys` | Turns the keybinds of all plugins off, or on again. Add `0` for off or `1` for on. |
| `_bxt_plugins_hide <name>` | Hides a command or variable from the console's suggestions. Without a name it shows how to use it, and what's hidden. |
| `_bxt_plugins_unhide <name>` | Shows it in the suggestions again. `all` brings back everything. |

All of this is remembered after restarting the game, in `bxt_plugins/settings.json`. Its `loaded` list has the plugins that come back. New plugins in the folder stay off until you load them with `bxt_plugins_load`. If a plugin crashes the game at startup and you can't turn it off, remove its name from the list or delete its folder.

Older versions had an `unloaded` list instead. It's converted the first time the game starts, and the same plugins stay loaded.

### The menu

`bxt_plugins_menu` opens a menu in a loaded level, where you can turn plugins on and off and change their settings with the mouse. Give it a key under Options, or with `bind F7 bxt_plugins_menu`. Pull its corner or edges to change its size. If a plugin has its own menu, a button opens it. It also works while plugins or their keybinds are off. You can still walk while it's open. Press Esc to close it.

Close the menu of another plugin first if that plugin moves its pointer itself, without the plugin system.

Under Options you can change how big the menus are, and how they look, such as how see-through they are, how round the corners are, whether dragged menus snap or stay on a grid, and the top bar. **Reset menu positions** puts all menus back: full menus start at the top left and pinned menus at the top right. Menus keep a small gap below the top bar: if one of them is closer to it, all menus move down together while the bar shows, just far enough. **Top bar gap** sets how big it is. The opacity sliders say how solid menus are: 100 is solid, and the lower the number, the more of the game you see through them. This is saved in `bxt_plugins/menus.json`, which also has the colors. You can change that file in a text editor while the game is running, and the menu changes when you save it. If you delete the file, everything is normal again.

### Hiding HUDs and turning keybinds off

`bxt_plugins_hud` hides texts, menus and pictures, and also what the plugin draws in the level. The plugin keeps running. `bxt_plugins_hud all 0` hides everything until `bxt_plugins_hud all 1`, and then the plugins that you have hidden by name stay hidden.

`bxt_plugins_keys 0` stops the keys that plugins read themselves, and the commands and variables of plugins in your binds and in the aliases that they use. If a key also does something else, that still works. Everything still works when you type it in the console. A config file that a key runs with `exec` isn't checked.

Both commands belong to Bunnymod XT, so they also work from a key while the keybinds are off, for example `bind F9 bxt_plugins_keys` and `bind F10 "bxt_plugins_hud all"`.

A native plugin that draws or reads keys in its own way may need an update for this.

### Hiding commands

Hidden commands and variables still work when you type them, bind them or run them from a config. They can be from plugins, Bunnymod XT or the game. In the name `*` is any text, so `_bxt_plugins_hide bxt_hud_*` hides everything that starts with `bxt_hud_`. The names are in the `hidden` list in `settings.json`, grouped into `plugins`, `bxt` and `game`.

The variables of the plugins are remembered too. The ones that aren't at their default values are in `settings.json` in the folder of each plugin, so keep that file when you update a plugin. Values from your config files are applied after it.

Plugins work with `sv_cheats 0`. Demos record which plugins were loaded. **Only use plugins from people you trust**, especially native ones, which can do anything on your computer.

If two plugins use the same command or variable, only one of them can be loaded. The console then asks which one to disable, and you answer by typing `1` or `2`:

```
PLUGIN CONFLICT: first and second both use bxt_something, so only one of them can be loaded.
Type a number to choose which plugin to disable:
  1 - disable first (loaded now)
  2 - disable second (not loaded now)
```

The question is repeated when a map loads and in `bxt_plugins_list`. `bxt_plugins_load` brings back a disabled plugin.

Included here:

- `speed-meter`: a small example to start from.
- `tankfird`: the features from Tankfird's version of Bunnymod XT.
- `hlinspect`: shows monster schedules, routes, sounds, scripted sequences and nodes. A port of HLInspect, under the GNU GPL version 3.
- `strafe-guide`: shows whether you strafe too slow or too fast, the timing of your jumps and scrolling, and the time you lose.
- `menu-example`: a small menu with the mouse, for writing your own. Open it with `bxt_menu_example`. It can be pinned with the button on its title bar. Needs API 14.
- `native-example`: the speed meter as a native plugin, which has to be compiled first.

## Writing a script

A plugin is a folder with `main.lua`, written in [Luau](https://luau.org). The name of the folder can have letters, digits, `-` and `_`. Edit the file, run `bxt_plugins_load <name>`, and the change is in the game.

```lua
local enabled = bxt.cvar("bxt_my_plugin_enabled", "1")

bxt.on("hud", function(hud)
	if enabled:bool() then
		local velocity = bxt.player().velocity
		hud:text(10, 200, string.format("%.1f", math.sqrt(velocity.x ^ 2 + velocity.y ^ 2)))
	end
end)
```

Commands and variables have the same name in the console as in the script, so features from other versions of Bunnymod XT can keep their names. A plugin can't use the names of the game's or Bunnymod XT's own commands and variables: it isn't loaded, and the console shows the name.

If a script has an error, it's unloaded, and the console shows the file and the line. The same happens if one call takes longer than 250 ms, or if the script uses more than 64 MB of memory. Scripts can't start programs, and the only files they can write are text files in their own folder.

The optional `plugin.json` has text for `bxt_plugins_info`. `api` is the lowest plugin API version the plugin needs, currently `14`. `menu` is the command that opens the plugin's menu, and then the Plugins menu has a button for it:

```json
{ "version": "1.0", "author": "You", "description": "What it does.", "menu": "bxt_my_menu", "api": 1 }
```

### Basics

Positions, velocities and angles are Luau [vectors](https://luau.org/library#vector-library): `vector.create(x, y, z)`, `v.x`, `a + b`, `vector.magnitude(v)`.

| Function | |
| --- | --- |
| `bxt.print(...)`, `print(...)` | Prints to the console. |
| `bxt.run(text)` | Runs a console command after the current ones. |
| `bxt.command(name, function(...))` | Adds a command. The function gets its arguments as strings. `"+name"` and `"-name"` also work. |
| `bxt.cvar(name, default)` | Adds a variable, which is remembered after restarting the game, with `:bool()`, `:number()`, `:int()`, `:string()` and `:set(value)`. |
| `bxt.getcvar(name)` | The value of any variable in the game as a string, or `nil`. |
| `bxt.append_text(name, text)` | Adds text to the end of `name.txt` in the plugin's folder. Needs API 2. |
| `bxt.date()` | The date and time of the computer, such as `2026-01-31 18:30:00`. Needs API 2. |
| `bxt.clock()` | Seconds, for measuring how long something takes. Unlike `bxt.time()` it also changes during a frame. Needs API 4. |
| `require("file")` | Runs `file.lua` from the plugin's folder once and returns what it returned. |
| `bxt.time()`, `bxt.map()`, `bxt.build()` | Game time, map name, and engine build such as `6153`. |
| `bxt.timer()` | The BXT timer in seconds, and whether it's running. |
| `bxt.player()` | A table with `origin`, `velocity`, `viewangles`, `health`, `armor`, `waterlevel` and `accurate`. |
| `bxt.view()` | Position and angles of the camera. |
| `bxt.angle_vectors(angles)` | The forward, right and up vectors. |
| `bxt.plugin`, `bxt.system`, `bxt.api` | Name of the plugin's folder, `"windows"` or `"linux"`, and the plugin API version. |

### Events

`bxt.on(event, function)` calls the function when something happens:

| Event | |
| --- | --- |
| `"hud"` | Drawing the HUD. Gets `hud`. |
| `"world"` | Drawing the world. Gets `world`. |
| `"labels"` | Drawing texts that belong to places in the level. Gets `hud`, like `"hud"`, and comes right after it. A plugin with cameras sends it again for each of its views, so only draw here, and use `bxt.to_screen`. Needs API 8. |
| `"frame"` | Every frame, also in the menu. |
| `"map"` | The server has loaded a map. Gets its name. The entities don't exist yet. |
| `"timer"` | The BXT timer has changed. Gets `"start"`, `"stop"` or `"reset"`. |
| `"stuck"` | The player is stuck. `bxt.set_ground_entity(number)` works only here. |
| `"unload"` | The plugin is about to be unloaded. |
| `"plugin_load"`, `"plugin_unload"` | Another plugin has been loaded, or is about to be unloaded. Gets its name. Needs API 5. |
| `"key"` | A key or mouse button, while the plugin shows the [mouse pointer](#menus-with-the-mouse). Gets its name, and `true` if it's pressed or `false` if it's released. Needs API 10. |
| `"mouse_lost"` | The mouse pointer was taken away from the plugin, so close the menu. Needs API 10. |
| `"demo_record"` | Recording a demo has started, or goes on in another level. Needs API 7, like the ones below. |
| `"demo_play"` | A demo has started to play, or goes on in another level. |
| `"demo_stop"` | Recording or playing has ended. |
| `"demo_data"` | The playing demo has data from this plugin. Gets it as a [buffer](https://luau.org/library#buffer-library). |

### Drawing

Colors are from 0 to 255. In the `"hud"` and `"labels"` events:

| Function | |
| --- | --- |
| `hud:text(x, y, text [, r, g, b])` | Draws text and returns where it ends. The default color is `con_color`. |
| `hud:list(x, y, lines)` | Draws a list of lines, continuing in the next column at the bottom of the screen. |
| `hud:text_width(text)` | |
| `hud:fill(x, y, width, height, r, g, b [, a])` | Draws a filled box. With `a` below 255 what's behind it shows through. Needs API 10. |
| `hud:place(x, y, offset, anchor)` | The position with strings like the ones in `bxt_hud_*_offset` and `bxt_hud_*_anchor`. |
| `hud.width`, `hud.height`, `hud.line_height` | |
| `bxt.to_screen(point)` | Where a point in the world is on the screen, or `nil` if it's behind the camera. |

In the `"world"` event:

| Function | |
| --- | --- |
| `world:color(r, g, b [, a])`, `world:line_width(width)` | |
| `world:mode(name)` | `"add"` (default), `"color"`, `"alpha"` or `"normal"`. |
| `world:line(from, to)` | |
| `world:lines(points)` | Many lines at once from an array of vectors, two for each line. Much faster than separate lines. |
| `world:triangles(points)` | |
| `world:box(corner, corner)`, `world:wirebox(corner, corner)` | |
| `world:pyramid(base, width, height)`, `world:sphere(center, radius)` | |

### Menus with the mouse

A plugin can show a mouse pointer and use the mouse and the keys for its menu. It works in the same way in demos and with `sv_cheats 0`. Needs API 10. [`menu-example`](menu-example/main.lua) is a complete menu.

| Function | |
| --- | --- |
| `bxt.mouse.show([speed])` | Shows the pointer in the middle of the screen. The mouse doesn't turn the player until it's hidden again. The speed is from 0.05 to 20, with 1 as normal. Without it, the player's own speed for menus is used. Returns `true`, or `false` and the reason, for example if no level is loaded. |
| `bxt.mouse.hide()` | Gives the mouse and the keys back to the game. |
| `bxt.mouse.position()` | `x` and `y` on the HUD, or `nil` if this plugin doesn't show the pointer. |

```lua
bxt.command("bxt_my_menu", function()
	local shown, reason = bxt.mouse.show()
	if not shown then
		print(reason)
	end
end)

bxt.on("hud", function(hud)
	if bxt.mouse.position() then
		hud:fill(100, 100, 200, 50, 0, 0, 0, 200)
		hud:text(110, 110, "Click to close", 255, 255, 255)
	end
end)

bxt.on("key", function(key, down)
	if key == "mouse1" and down then
		bxt.mouse.hide()
	end
	return key == "enter" -- Keeps Enter from the game.
end)
```

- The names of the keys are the ones for `bind`, in lowercase, such as `"a"`, `"uparrow"`, `"mouse1"`, `"mwheelup"` or `"escape"`.
- Return `true` from `"key"` to keep a pressed key from the game. The others still do what they are bound to, so the player can walk while the menu is open, and the key that has opened the menu runs its command again.
- The game never gets the mouse buttons, the wheel and Esc while the pointer is shown. The plugin never gets the key for the console.
- The system repeats keys that are held down, and then `"key"` comes again with `true`.
- A plugin that got a press also gets the release, also if it has hidden the pointer since then.
- Only one plugin at a time has the pointer. The plugin gets `"mouse_lost"` at the next frame if another plugin shows it, if the player presses Esc and the plugin doesn't keep it, after `bxt_plugins_hud` or `bxt_plugins_keys` turn it off, or when the player leaves the level. If the plugin is unloaded or has an error, everything goes back to the game too.
- While the console is open, the game has the mouse and the keys, and the menu gets them back after that.
- While a demo plays, the game opens its own menu for every key that the plugin doesn't keep, and the key for your menu needs `bxt_allow_keypresses_in_demo 1`.
- On Linux the pointer can't be shown yet.

### Menus that look like the Plugins menu

With these functions a menu gets the font, the colors, the size and the transparency that the player has chosen for all menus. Needs API 11.

All places and sizes are in units. With a menu size of 100% a unit is one pixel, and with 125% it's 1.25 pixels, so your menu doesn't have to care about the resolution. The screen is `look().width` units wide.

| Function | |
| --- | --- |
| `bxt.menu.look()` | A table with `width` and `height` of the screen, `scale`, `text_size`, `row_height`, `cursor_speed` and `top`, the height of [the bar above menus](#the-bar-above-menus-and-one-menu-at-a-time). Get it every time you draw, because the player can change it. |
| `bxt.menu.fill(x, y, width, height, color [, radius [, opacity]])` | A filled box. The radius of its corners is 0, 4, 7 or 8. |
| `bxt.menu.border(x, y, width, height, color [, radius [, opacity]])` | The line around a box. |
| `bxt.menu.text(x, y, width, height, text, color [, font [, align]])` | Text in the middle of the height. If it's too long it ends with "…". The font is `"normal"`, `"bold"`, `"small"`, `"small_bold"`, `"title"` or `"large"`, and align is `"left"`, `"middle"` or `"right"`. |
| `bxt.menu.text_width(text [, font])` | |
| `bxt.menu.circle(x, y, diameter, color [, opacity])` | Around this point. The diameter is 10 or 14. |
| `bxt.menu.icon(x, y, width, height, name, color [, opacity])` | In the middle of this area. The names are `"close"`, `"down"`, `"pin"`, `"lock"`, `"unlock"`, `"play"`, `"pause"`, `"back"`, `"forward"`, `"previous"`, `"next"`, `"folder"`, `"record"`, `"plus"`, `"minus"` and `"check"`. |
| `bxt.menu.clip(x, y, width, height)`, `bxt.menu.unclip()` | Nothing is drawn outside of the area until `unclip`. For lists that scroll. |
| `bxt.menu.mouse()` | Like `bxt.mouse.position()`, but in units. |

- A color is a name from the player's look: `"accent"`, `"background"`, `"title"`, `"control"`, `"text"`, `"gray_text"`, `"border"`, `"divider"` or `"error"`. It can also be your own, such as `"#FFB01A"` or `"#FFB01A80"` with its opacity at the end. The opacity argument is from 0 to 1.
- `look`, `text_width` and `mouse` work everywhere, and the others only in `"hud"` and `"labels"`.
- [`menu-example`](menu-example/main.lua) has switches and a slider, in [a window of the plugin system](#windows).

### Windows

The plugin system can draw the window of your menu, so that it looks and works like the Plugins menu: the frame, the title and the close button, moving it by its title, resizing it by its corner and edges, and remembering where the player has put it (in `bxt_plugins/windows.json`). Needs API 13.

It's optional. To make a design of your own, draw the whole window with the functions above and handle the mouse yourself, as before.

```lua
bxt.on("hud", function()
	local x, y, width, height = bxt.menu.window({ title = "My menu", width = 400, height = 300, footer = true })
	if not x then
		return -- The menu isn't open.
	end
	bxt.menu.text(x + 10, y, width - 20, 26, "Inside of the window", "text")
	bxt.menu.window_end("The help text at the bottom.")
end)
```

`bxt.menu.window` only draws while the menu is open with `bxt.menu.open(true)`. It returns the room inside, and you draw there. Call `bxt.menu.window_end([help])` after that. Its table has:

| Name | |
|---|---|
| `title` | The text at the top. |
| `width`, `height` | The size of the room inside, at first. The title and the footer come on top. |
| `min_width`, `min_height`, `max_width`, `max_height` | How far the player can resize it. |
| `resizable` | `false` for a window that always has `width` and `height`. |
| `footer` | `true` for room at the bottom for the text of `window_end`. |
| `title_room` | Room on the title bar, left of the close button, for buttons of your own. |
| `name` | Only for a second window of the same plugin, so that each keeps its own place. |

The close button sends `"mouse_lost"`, so close the menu there like always. Clicks on the title, the close button and the edges don't come as `"key"` events. For buttons of your own on the title bar, ask for `title_room`. After the room inside, `window` also returns `x`, `y`, `width` and `height` of that room, and clicks there come as `"key"` events.

### Pinned menus

A pinned menu is a small menu that stays on the screen. The plugin system draws its frame, header and pin button, moves it with the mouse, and remembers where it is and whether it's pinned (in `bxt_plugins/pins.json`). Your plugin decides which of its menus can be pinned, and draws what's inside. Needs API 14.

```lua
bxt.on("hud", function()
	local pin = bxt.menu.pin({ name = "tools", title = "Tools", width = 150, height = 32 })
	if not pin then
		return -- It isn't pinned.
	end
	bxt.menu.fill(pin.x + 6, pin.y + 5, 66, 22, "control", 4)
	bxt.menu.pin_end()
end)
```

| Function | |
| --- | --- |
| `bxt.menu.set_pinned(name, pinned [, x, y])` | Pins or unpins it, for example from a button in your menu. With `x` and `y` it's also moved there, for saved layouts. |
| `bxt.menu.pinned([name])` | `true`, `false`, or `nil` if it was never pinned or unpinned, and then `x` and `y` of its place if it has one. |
| `bxt.menu.pin({ name, title, width, height })` | In the `"hud"` event, for each pinned menu. The sizes are of the room inside. Returns nothing if it isn't shown, or a table. Then draw inside with the `bxt.menu` functions and call `pin_end`. |
| `bxt.menu.pin_end()` | |
| `bxt.menu.pins_hidden(hidden)` | Hides your pinned menus, for example while your HUD is hidden. They still show while your plugin has the pointer. |

The table has `x`, `y`, `width` and `height` of the room inside, `mouse_x` and `mouse_y` while the pointer is on it or the button that was pressed on it is down, `clicked` (1 for the left button, 2 for the right one, and 0), `held` and `wheel` (1 up and -1 down). Clicks on pinned menus don't come as `"key"` events, and never close an open menu. They work with any pointer, also while another plugin's menu is open.

### The bar above menus, and one menu at a time

While a menu is open, there's a bar at the top of the screen for switching to the menus of other plugins. Only one menu is open at a time. This works for every menu, also one that draws everything itself. Needs API 12.

1. Put `"api": 12` and `"menu": "bxt_my_menu"` in `plugin.json`. The command has to open the menu, and close it when it's open. `"title"` is the name on the bar, and without it the folder's name is used.
2. Call `bxt.menu.open(true)` when the menu opens, **before** `bxt.mouse.show()`, and `bxt.menu.open(false)` when it closes. Only do this for the full menu, not for things that stay on the screen without it, such as pinned buttons.
3. On `"mouse_lost"`, close the menu. It also comes when another menu opens, even if your plugin doesn't have the pointer.
4. Keep the menu below the bar, which is `bxt.menu.look().top` units high (`top * scale` pixels).

`bxt.menu.open` returns `false` if the menu can't be open now, such as while the plugin is hidden. While another menu is open, `bxt.mouse.show()` returns `false` for a plugin whose own menu isn't open, so pinned buttons don't close it. Older plugins don't have to call this: one with `"menu"` in `plugin.json` counts as open while it has the pointer. While another menu is open, such a plugin only gets the pointer during its menu command, not from a key that it watches itself.

The bar and the pointer are drawn after everything else, so nothing of a plugin covers them. The player chooses the size of the pointer in the Plugins menu, under Options. To see what happens to the pointer and the menus, type `developer 1` in the console, which prints lines that start with `[menus]`.

### Entities

These need a running server, so they return `nil` or an empty list in demos and on other servers.

| Function | |
| --- | --- |
| `bxt.entities([filter])` | An array of entities. The filter is a class name, or a table with any of `classname` (`"monster_*"` matches a prefix), `min`, `max`, `movetype`, `solid`, `not_solid` and `rotating`. It's faster than checking them in the script. |
| `bxt.entity(number)`, `bxt.player_entity()` | |
| `bxt.trace(from, to [, options])` | Options: `hull` (`"point"`, `"stand"`, `"duck"`, `"large"`), `entity` (use its size instead of a hull), `ignore` (the player by default), `ignore_monsters`, and `only` (just this entity, even if it's a trigger that isn't solid, needs API 4). Returns `fraction`, `endpos`, `normal`, `entity`, `all_solid`, `start_solid`, `in_open`, `in_water`, `plane_distance` and `hitgroup`. |
| `bxt.in_pvs(entity)` | Whether the entity's eyes are in the area potentially visible from the camera. |
| `bxt.move()` | The player movement state: `on_ground`, `count`, and `physents` with `index`, `name`, `info`, `active` and `entity`. |

Entities have the fields of `entvars_t`, such as `entity.classname`, `entity.origin`, `entity.health` or `entity.groundentity`, and also `index`, `valid`, `private_data` and `entvars`. Fields that aren't set are `nil`, and so are all fields after the entity is removed. Entities can't be changed from scripts.

### Demos

A plugin can save its own data in the demos that the player records, and gets it back at the same moment when the demo is played. Demos with data also play without the plugin. Needs API 7.

| Function | |
| --- | --- |
| `bxt.demo.write(data)` | Saves a string or a buffer of up to 1 MB. Returns `false` if no demo is being recorded, or if `"demo_record"` hasn't come yet. |
| `bxt.demo.recording()`, `bxt.demo.playing()` | |

```lua
bxt.on("demo_record", function()
	bxt.demo.write("1 hello") -- 1 is the version of the data.
end)

bxt.on("demo_data", function(data)
	print(buffer.tostring(data))
end)
```

- At `"demo_record"`, save everything that is needed from there on, and later only what changes, to keep demos small.
- At `"demo_play"`, forget everything from before. A demo can start again at any time, for example when the camera plugin goes back in it.
- Start the data with a number for its version, so that newer versions of the plugin can still read old demos.
- The data belongs to the name of the plugin's folder. If the folder gets another name, the plugin doesn't get the data of older demos.
- Plugins that are loaded in the middle of a demo get `"demo_record"` or `"demo_play"` too.

### Memory

For debugging tools. Addresses differ between game versions, so check `bxt.build()`. Reading a wrong address returns `nil` and doesn't crash the game.

| Function | |
| --- | --- |
| `bxt.memory.read(address, size)` | A Luau [buffer](https://luau.org/library#buffer-library). |
| `bxt.memory.string(address [, max])` | |
| `bxt.memory.module(name)` | Address and size of `"engine"`, `"client"`, `"server"` or a file name. |
| `bxt.memory.find(module, "8B 44 ?? 04")` | |
| `bxt.memory.symbol(module, name)` | |
| `bxt.memory.world_graph()` | Address of the node graph. |
| `bxt.entity_from_address(address)` | |

## Writing a native plugin

For things that scripts can't do, a plugin can be a 32-bit library: `plugin.dll` for Windows, `plugin.so` for Linux. The interface is in [`bxt_plugin.h`](../BunnymodXT/plugins/bxt_plugin.h), and [`native-example`](native-example/plugin.cpp) is a complete plugin. A mistake in a native plugin can crash the game.

Native plugins can add features to the game without a new version of Bunnymod XT:

- `hook_bxt` puts the plugin's function in front of any function that Bunnymod XT hooks, such as `client:V_CalcRefdef` or `server:AddToFullPack`. The names are the ones in `HOOK_DECL` in the [modules](../BunnymodXT/modules). Bunnymod XT has already found these functions in each version of the game.
- `game_function` gives the game's own function. It returns `NULL` if the function isn't found in this version of the game, so check it before relying on a hook, and tell the player what doesn't work.
- `hook` is for other functions, which the plugin has to find itself with `find_pattern` or `symbol`.

The first two need API 3.

Since API 5 native plugins can work together:

- Several plugins can `hook` the same function. The last plugin that was loaded is called first, and its original is the plugin before it. Plugins made for older versions can do this too, without any changes.
- `offer` gives a struct with functions a name, and other plugins get it with `request`. For example, a plugin can ask another one where its camera is.
- `BXT_EVENT_PLUGIN_LOAD` and `BXT_EVENT_PLUGIN_UNLOAD` tell when another plugin comes or goes. The functions of a plugin can't be used after it's unloaded.

Since API 6 a native plugin can watch the others. After `measure(plugin, 1)`, `plugin_times` gives the time that each plugin has used in its events and commands. In a detour of the function that prints to the console, `printing_plugin` tells which plugin the text is from.

Since API 7 a native plugin can save its own data in demos with `demo_write`, and read it back with `demo_read` in the event `BXT_EVENT_DEMO_DATA`. It works like in [scripts](#demos).

Since API 8 there's the event `BXT_EVENT_LABELS`, and `draw_labels` sends it again, for plugins that show other views of the level.

Since API 9 the player can hide everything that a plugin draws, and turn off the keybinds of all plugins:

- The events for drawing don't come while the HUD is hidden, so do everything else in `BXT_EVENT_FRAME`. If the plugin draws in a detour, check `hud_hidden` there. Scripts don't have to do anything: they get their events, but nothing is drawn.
- The detours of `engine:Key_Event` and `client:HUD_Key_Event` only hear about released keys while the keybinds are off. After `always_get_keys` they are always called, and have to check `keys_off` themselves.
- Close an open menu in both cases, so that it doesn't keep the mouse or the keys.

Since API 10 a native plugin can also show the mouse pointer for a menu with `mouse_show`, get the keys with `BXT_EVENT_KEY`, and draw boxes with `fill_box`. It works like in [scripts](#menus-with-the-mouse), and hides the pointer by itself in the cases above.

Since API 12, `menu_open` and `bxt_menu_look.top` work like in [scripts](#the-bar-above-menus-and-one-menu-at-a-time).

Since API 13, `menu_window_begin` and `menu_window_end` draw [windows](#windows). Fill in a `bxt_menu_window` with `size` set to `sizeof(bxt_menu_window)`, draw inside of the area that you get with the `menu_` functions, and end it. `menu_begin` and `menu_end` aren't needed then.

Since API 11 a native plugin can draw menus that look like the Plugins menu, like [scripts](#menus-that-look-like-the-plugins-menu). Draw between `menu_begin` and `menu_end`. `menu_look` gives the player's colors and sizes.

After `bxt_plugins_unload`, the plugin is off right away, but its library stays in memory for about 0.1 seconds, until the game has left its code. Loading the plugin again waits for that. If the plugin has its own threads, stop them in `BXT_EVENT_UNLOAD`.

Libraries written in Go can't be unloaded, so the game has to be restarted to update them.
