# [Plugins] Added start: tests for the plugin system, which use a fake game.
# Build and run them with: cmake --build build --target plugin-tests && ctest --test-dir build -R plugins
add_library (plugin-tests-library MODULE EXCLUDE_FROM_ALL "${CMAKE_SOURCE_DIR}/plugins/native-example/plugin.cpp")
target_include_directories (plugin-tests-library PRIVATE "${CMAKE_SOURCE_DIR}/BunnymodXT/plugins")

# Two plugins that work together.
add_library (plugin-tests-offer MODULE EXCLUDE_FROM_ALL together.cpp)
target_compile_definitions (plugin-tests-offer PRIVATE OFFER)
add_library (plugin-tests-request MODULE EXCLUDE_FROM_ALL together.cpp)
target_include_directories (plugin-tests-offer PRIVATE "${CMAKE_SOURCE_DIR}/BunnymodXT/plugins")
target_include_directories (plugin-tests-request PRIVATE "${CMAKE_SOURCE_DIR}/BunnymodXT/plugins")

# Is unloaded while its own code runs.
add_library (plugin-tests-unload MODULE EXCLUDE_FROM_ALL unload.cpp)
target_include_directories (plugin-tests-unload PRIVATE "${CMAKE_SOURCE_DIR}/BunnymodXT/plugins")

# Measures the other plugins.
add_library (plugin-tests-watch MODULE EXCLUDE_FROM_ALL watch.cpp)
target_include_directories (plugin-tests-watch PRIVATE "${CMAKE_SOURCE_DIR}/BunnymodXT/plugins")

# Saves data in demos.
add_library (plugin-tests-demo MODULE EXCLUDE_FROM_ALL demo.cpp)
target_include_directories (plugin-tests-demo PRIVATE "${CMAKE_SOURCE_DIR}/BunnymodXT/plugins")

# Draws and hooks the keys, for hiding its HUD and turning its keybinds off.
add_library (plugin-tests-toggles MODULE EXCLUDE_FROM_ALL toggles.cpp)
target_include_directories (plugin-tests-toggles PRIVATE "${CMAKE_SOURCE_DIR}/BunnymodXT/plugins")

# Shows the mouse pointer and gets the keys.
add_library (plugin-tests-mouse MODULE EXCLUDE_FROM_ALL mouse.cpp)
target_include_directories (plugin-tests-mouse PRIVATE "${CMAKE_SOURCE_DIR}/BunnymodXT/plugins")

add_executable (plugin-tests EXCLUDE_FROM_ALL
	main.cpp
	"${CMAKE_SOURCE_DIR}/BunnymodXT/plugins/canvas.cpp"
	"${CMAKE_SOURCE_DIR}/BunnymodXT/plugins/demo_data.cpp"
	"${CMAKE_SOURCE_DIR}/BunnymodXT/plugins/font_data.cpp"
	"${CMAKE_SOURCE_DIR}/BunnymodXT/plugins/hidden_commands.cpp"
	"${CMAKE_SOURCE_DIR}/BunnymodXT/plugins/hook_points.cpp"
	"${CMAKE_SOURCE_DIR}/BunnymodXT/plugins/keybinds.cpp"
	"${CMAKE_SOURCE_DIR}/BunnymodXT/plugins/manager.cpp"
	"${CMAKE_SOURCE_DIR}/BunnymodXT/plugins/menu_bar.cpp"
	"${CMAKE_SOURCE_DIR}/BunnymodXT/plugins/menu_pins.cpp"
	"${CMAKE_SOURCE_DIR}/BunnymodXT/plugins/menu_settings.cpp"
	"${CMAKE_SOURCE_DIR}/BunnymodXT/plugins/menu_tools.cpp"
	"${CMAKE_SOURCE_DIR}/BunnymodXT/plugins/menu_window.cpp"
	"${CMAKE_SOURCE_DIR}/BunnymodXT/plugins/mouse.cpp"
	"${CMAKE_SOURCE_DIR}/BunnymodXT/plugins/native_plugin.cpp"
	"${CMAKE_SOURCE_DIR}/BunnymodXT/plugins/plugin.cpp"
	"${CMAKE_SOURCE_DIR}/BunnymodXT/plugins/plugins_menu.cpp"
	"${CMAKE_SOURCE_DIR}/BunnymodXT/plugins/script_plugin.cpp")
target_compile_definitions (plugin-tests PRIVATE
	PLUGINS_FOLDER="${CMAKE_SOURCE_DIR}/plugins"
	NATIVE_LIBRARY="$<TARGET_FILE:plugin-tests-library>"
	OFFER_LIBRARY="$<TARGET_FILE:plugin-tests-offer>"
	REQUEST_LIBRARY="$<TARGET_FILE:plugin-tests-request>"
	UNLOAD_LIBRARY="$<TARGET_FILE:plugin-tests-unload>"
	WATCH_LIBRARY="$<TARGET_FILE:plugin-tests-watch>"
	DEMO_LIBRARY="$<TARGET_FILE:plugin-tests-demo>"
	TOGGLES_LIBRARY="$<TARGET_FILE:plugin-tests-toggles>"
	MOUSE_LIBRARY="$<TARGET_FILE:plugin-tests-mouse>")
set_target_properties (plugin-tests plugin-tests-library plugin-tests-offer plugin-tests-request plugin-tests-unload plugin-tests-watch plugin-tests-demo plugin-tests-toggles plugin-tests-mouse PROPERTIES
	CXX_STANDARD 17
	CXX_STANDARD_REQUIRED ON)
target_link_libraries (plugin-tests hltas-cpp hlstrafe Luau.Compiler Luau.VM)
if (NOT MSVC)
	target_link_libraries (plugin-tests dl)
endif ()
add_dependencies (plugin-tests plugin-tests-library plugin-tests-offer plugin-tests-request plugin-tests-unload plugin-tests-watch plugin-tests-demo plugin-tests-toggles plugin-tests-mouse)
add_test (NAME plugins COMMAND plugin-tests)
# [Plugins] Added end.
