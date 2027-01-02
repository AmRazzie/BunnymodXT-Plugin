-- [Plugins] Added start: this whole file is new, it isn't in the original Bunnymod XT.
-- A small menu to start from, in the same style as the Plugins menu. Open it there, or with a key: bind F8 bxt_menu_example

local menu = bxt.menu

local show_speed = bxt.cvar("bxt_menu_example_speed", "1")
local show_health = bxt.cvar("bxt_menu_example_health", "0")
local size = bxt.cvar("bxt_menu_example_size", "2")

local WIDTH = 300
local MIN_SIZE, MAX_SIZE = 1, 9
local x, y = 100, 100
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

-- The name on the left of a row, and a line below it.
local function draw_name(row_y, height, name)
	if not drag and inside({ x = x, y = row_y, width = WIDTH, height = height }) then
		menu.fill(x + 1, row_y, WIDTH - 2, height - 1, "control", 0, 0.5)
	end
	menu.text(x + 10, row_y, WIDTH / 2, height, name, "text")
	menu.fill(x + 1, row_y + height - 1, WIDTH - 2, 1, "divider", 0, 0.5)
end

local function draw_switch(row_y, height, name, variable)
	local on = variable:bool()
	draw_name(row_y, height, name)
	local left, top = x + WIDTH - 40, row_y + height / 2 - 8
	menu.fill(left, top, 30, 16, on and "accent" or "#616872", 8)
	menu.circle(left + (on and 22 or 8), top + 8, 10, on and "#111214" or "text")
	add_area(x, row_y, WIDTH, height, function() variable:set(not on) end)
end

local function draw_slider(row_y, height, name, variable, min, max)
	draw_name(row_y, height, name)
	local left, width, middle = x + WIDTH * 0.5, WIDTH * 0.35, row_y + height / 2
	local part = math.clamp((variable:number() - min) / (max - min), 0, 1)
	menu.fill(left, middle - 3, width, 6, "control")
	menu.fill(left, middle - 3, width * part, 6, "accent")
	menu.circle(left + width * part, middle, 14, "accent")
	menu.text(left + width, row_y, WIDTH * 0.15 - 10, height, tostring(variable:int()), "text", "normal", "right")
	add_area(left - 8, row_y, width + 16, height, function()
		drag = function(mouse_x)
			variable:set(math.round(min + math.clamp((mouse_x - left) / width, 0, 1) * (max - min)))
		end
	end)
end

local function draw_menu()
	local look = menu.look()
	local row = look.row_height
	local title = row + 2
	local height = title + row * 3 + 8

	local mouse_x, mouse_y = menu.mouse()
	if drag and mouse_x then
		drag(mouse_x, mouse_y)
	end
	x = math.clamp(x, 0, math.max(look.width - WIDTH, 0))
	-- Below the bar.
	y = math.clamp(y, look.top, math.max(look.height - height, look.top))

	areas = {}
	menu.fill(x, y, WIDTH, height, "background", 7)
	menu.fill(x, y, WIDTH, title, "title", 7)
	menu.text(x + 10, y, WIDTH - 50, title, "Menu example", "text", "bold")
	add_area(x, y, WIDTH, title, function()
		local now_x, now_y = menu.mouse()
		local held_x, held_y = now_x - x, now_y - y
		drag = function(to_x, to_y)
			x, y = to_x - held_x, to_y - held_y
		end
	end)
	local cross = add_area(x + WIDTH - 30, y, 30, title, close)
	menu.icon(cross.x, cross.y, cross.width, cross.height, "close", inside(cross) and "text" or "gray_text")

	draw_switch(y + title + 4, row, "Show speed", show_speed)
	draw_switch(y + title + 4 + row, row, "Show health", show_health)
	draw_slider(y + title + 4 + row * 2, row, "Bar size", size, MIN_SIZE, MAX_SIZE)
	menu.border(x, y, WIDTH, height, "border", 7)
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
	if open then
		draw_menu()
	end
end)
-- [Plugins] Added end.
