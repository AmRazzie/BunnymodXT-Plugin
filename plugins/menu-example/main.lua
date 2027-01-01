-- [Plugins] Added start: this whole file is new, it isn't in the original Bunnymod XT.
-- A small menu to start from. Open it with a key: bind F8 bxt_menu_example

local show_speed = bxt.cvar("bxt_menu_example_speed", "1")
local show_health = bxt.cvar("bxt_menu_example_health", "0")
local size = bxt.cvar("bxt_menu_example_size", "2")

local WIDTH = 260
local x, y = 100, 100
local open = false
local drag_x, drag_y -- Where the title was grabbed.
local areas = {} -- What can be clicked, from the last time the menu was drawn.

local function close()
	open = false
	drag_x = nil
	bxt.mouse.hide()
end

bxt.command("bxt_menu_example", function()
	if open then
		close()
		return
	end
	local shown, reason = bxt.mouse.show()
	if shown then
		open = true
	else
		print("The menu can't be opened: " .. reason .. ".")
	end
end)

-- Esc, hiding the plugin, or another menu.
bxt.on("mouse_lost", function()
	open = false
	drag_x = nil
end)

local function pointed()
	local mouse_x, mouse_y = bxt.mouse.position()
	if mouse_x then
		for _, area in areas do
			if mouse_x >= area.x and mouse_x < area.x + area.width and mouse_y >= area.y and mouse_y < area.y + area.height then
				return area
			end
		end
	end
	return nil
end

local function resize(step)
	size:set(math.clamp(size:int() + step, 1, 9))
end

bxt.on("key", function(key, down)
	if key == "mouse1" then
		if not down then
			drag_x = nil
			return
		end
		local area = pointed()
		if area then
			area.click()
		end
	elseif down and (key == "mwheelup" or key == "mwheeldown") then
		resize(key == "mwheelup" and 1 or -1)
	end
	-- The other keys go to the game, so the player can still walk. Return true to keep one from the game.
end)

local function draw_menu(hud)
	local line = hud.line_height + 6
	local mouse_x, mouse_y = bxt.mouse.position()
	if drag_x and mouse_x then
		x = math.clamp(mouse_x - drag_x, 0, math.max(hud.width - WIDTH, 0))
		y = math.clamp(mouse_y - drag_y, 0, math.max(hud.height - line * 5, 0))
	end

	hud:fill(x, y, WIDTH, line * 5, 0, 0, 0, 200)
	hud:fill(x, y, WIDTH, line, 255, 160, 0, 90)
	hud:text(x + 6, y + 3, "Menu example", 255, 255, 255)

	areas = {
		{ x = x, y = y, width = WIDTH, height = line, click = function()
			local now_x, now_y = bxt.mouse.position()
			drag_x, drag_y = now_x - x, now_y - y
		end },
	}
	local function row(number, text, click)
		local area = { x = x, y = y + line * number, width = WIDTH, height = line, click = click }
		table.insert(areas, area)
		if pointed() == area then
			hud:fill(area.x, area.y, area.width, area.height, 255, 255, 255, 40)
		end
		hud:text(area.x + 6, area.y + 3, text, 255, 255, 255)
	end
	row(1, (show_speed:bool() and "[x]" or "[  ]") .. " Show speed", function() show_speed:set(not show_speed:bool()) end)
	row(2, (show_health:bool() and "[x]" or "[  ]") .. " Show health", function() show_health:set(not show_health:bool()) end)
	row(3, "Bar size: " .. size:int() .. " (use the wheel)", function() resize(1) end)
	row(4, "Close", close)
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
		draw_menu(hud)
	end
end)
-- [Plugins] Added end.
