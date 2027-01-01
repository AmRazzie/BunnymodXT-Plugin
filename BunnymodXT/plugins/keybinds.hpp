// [Plugins] Added start: this whole file is new, it isn't in the original Bunnymod XT.
#pragma once

namespace Plugins
{
	class IEngine;
	class Manager;

	// Gives the keys to the menus of plugins, and stops the keybinds of plugins while they are turned off. Called once, when the manager is made.
	void HookKeys(Manager& manager, IEngine& engine);
}
// [Plugins] Added end.
