-- [Plugins] Added start: this whole file is new, it isn't in the original Bunnymod XT.
-- A small menu to start from, in the same style as the Plugins menu. Open it there, or with a key: bind F8 bxt_menu_example

local menu = bxt.menu

local show_speed = bxt.cvar("bxt_menu_example_speed", "1")
local show_health = bxt.cvar("bxt_menu_example_health", "0")
local size = bxt.cvar("bxt_menu_example_size", "2")

local MIN_SIZE, MAX_SIZE = 1, 9
local open = false
local areas = {} -- What can be clicked, from the last time the menu was drawn.
local drag -- What to do with the pointer while the button is down.

local function close()
	open = false
	drag = nil
	menu.open(false)
	bxt.mouse.hide()
end

bxt.command("bxt_menu_example", function()
	if open then
		close()
		return
	end
	-- This closes the menu of another plugin, and puts the bar for switching menus on the screen.
	menu.open(true)
	local shown, reason = bxt.mouse.show()
	if shown then
		open = true
	else
		menu.open(false)
		print("The menu can't be opened: " .. reason .. ".")
	end
end)

-- Esc, hiding the plugin, or another menu.
bxt.on("mouse_lost", function()
	menu.open(false)
	open = false
	drag = nil
end)

local function inside(area)
	local mouse_x, mouse_y = menu.mouse()
	return mouse_x ~= nil and mouse_x >= area.x and mouse_x < area.x + area.width and mouse_y >= area.y and mouse_y < area.y + area.height
end

local function resize(step)
	size:set(math.clamp(size:int() + step, MIN_SIZE, MAX_SIZE))
end

bxt.on("key", function(key, down)
	if key == "mouse1" then
		drag = nil
		if down then
			-- The last one is on top.
			for i = #areas, 1, -1 do
				if inside(areas[i]) then
					areas[i].click()
					break
				end
			end
		end
	elseif down and (key == "mwheelup" or key == "mwheeldown") then
		resize(key == "mwheelup" and 1 or -1)
	end
	-- The other keys go to the game, so the player can still walk. Return true to keep one from the game.
end)

local function add_area(area_x, area_y, width, height, click)
	local area = { x = area_x, y = area_y, width = width, height = height, click = click }
	table.insert(areas, area)
	return area
end

-- The name on the left of a row, and a line below it. A row is { x, y, width, height }.
local function draw_name(row, name)
	if not drag and inside(row) then
		menu.fill(row.x + 1, row.y, row.width - 2, row.height - 1, "control", 0, 0.5)
	end
	menu.text(row.x + 10, row.y, row.width / 2, row.height, name, "text")
	menu.fill(row.x + 1, row.y + row.height - 1, row.width - 2, 1, "divider", 0, 0.5)
end

local function draw_switch(row, name, variable)
	local on = variable:bool()
	draw_name(row, name)
	local left, top = row.x + row.width - 40, row.y + row.height / 2 - 8
	menu.fill(left, top, 30, 16, on and "accent" or "#616872", 8)
	menu.circle(left + (on and 22 or 8), top + 8, 10, on and "#111214" or "text")
	add_area(row.x, row.y, row.width, row.height, function() variable:set(not on) end)
end

local function draw_slider(row, name, variable, min, max)
	draw_name(row, name)
	local left, width, middle = row.x + row.width * 0.5, row.width * 0.35, row.y + row.height / 2
	local part = math.clamp((variable:number() - min) / (max - min), 0, 1)
	menu.fill(left, middle - 3, width, 6, "control")
	menu.fill(left, middle - 3, width * part, 6, "accent")
	menu.circle(left + width * part, middle, 14, "accent")
	menu.text(left + width, row.y, row.width * 0.15 - 10, row.height, tostring(variable:int()), "text", "normal", "right")
	add_area(left - 8, row.y, width + 16, row.height, function()
		drag = function(mouse_x)
			variable:set(math.round(min + math.clamp((mouse_x - left) / width, 0, 1) * (max - min)))
		end
	end)
end

-- A pinned menu stays on the screen also without the menu. The plugin system draws its header, moves it and remembers
-- where it is, and you only draw what's inside. It's clicked while a pointer is shown, also the one of another plugin.
local function draw_pinned()
	local pin = menu.pin({ name = "bars", title = "Bars", width = 150, height = 32 })
	if not pin then
		return -- It isn't pinned.
	end
	local function button(number, name, variable)
		local left, top, width, height = pin.x + 6 + (number - 1) * 72, pin.y + 5, 66, 22
		local on = variable:bool()
		menu.fill(left, top, width, height, on and "accent" or "control", 4)
		menu.text(left, top, width, height, name, on and "#111214" or "text", "small", "middle")
		-- The pointer and clicks come from menu.pin, not from the "key" event.
		local over = pin.mouse_x and pin.mouse_x >= left and pin.mouse_x < left + width and pin.mouse_y >= top and pin.mouse_y < top + height
		if over and pin.clicked == 1 then
			variable:set(not on)
		end
	end
	button(1, "Speed", show_speed)
	button(2, "Health", show_health)
	menu.pin_end()
end

local function draw_menu()
	-- The plugin system draws the window, and moves, resizes and closes it, like the Plugins menu. You only draw what's
	-- inside. To make a design of your own, leave this out and draw the whole window yourself with menu.fill and so on.
	local height = menu.look().row_height
	local rows = height * 3 + 8 -- The room that the three rows need.
	local x, y, width, _, title_x, title_y, title_width, title_height = menu.window({ title = "Menu example", width = 300, height = rows,
		min_width = 240, min_height = rows, footer = true, title_room = 30 })
	if not x then
		return
	end

	local mouse_x, mouse_y = menu.mouse()
	if drag and mouse_x then
		drag(mouse_x, mouse_y)
	end

	local function row(number)
		return { x = x, y = y + 4 + height * (number - 1), width = width, height = height }
	end

	areas = {}
	-- A button on the title bar, which pins and unpins.
	local pinned = menu.pinned("bars")
	menu.icon(title_x, title_y, title_width, title_height, "pin", pinned and "accent" or "gray_text")
	add_area(title_x, title_y, title_width, title_height, function() menu.set_pinned("bars", not pinned) end)
	draw_switch(row(1), "Show speed", show_speed)
	draw_switch(row(2), "Show health", show_health)
	draw_slider(row(3), "Bar size", size, MIN_SIZE, MAX_SIZE)
	-- The text at the bottom of the window.
	menu.window_end(inside(row(3)) and "The mouse wheel changes it too." or "Point at something for help.")
end

bxt.on("hud", function(hud)
	local player = bxt.player()
	local bar_y = hud.height / 2 + 40
	local function bar(part, r, g, b)
		local height = size:int() * 4
		hud:fill(hud.width / 2 - 100, bar_y, 200, height, 0, 0, 0, 120)
		hud:fill(hud.width / 2 - 100, bar_y, 200 * math.clamp(part, 0, 1), height, r, g, b, 200)
		bar_y += height + 4
	end
	if show_speed:bool() then
		bar(math.sqrt(player.velocity.x ^ 2 + player.velocity.y ^ 2) / 1000, 255, 160, 0)
	end
	if show_health:bool() then
		bar(player.health / 100, 0, 200, 0)
	end
	draw_pinned()
	if open then
		draw_menu()
	end
end)
-- [Plugins] Added end.
