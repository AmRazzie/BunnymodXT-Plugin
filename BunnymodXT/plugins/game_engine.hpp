// [Plugins] Added start: this whole file is new, it isn't in the original Bunnymod XT.
#pragma once

#include <optional>

#include "engine.hpp"
#include "plugin.hpp"

namespace Plugins
{
	class Manager;

	// The plugin manager connected to the game.
	Manager& GetManager();

	// Passes an event to the plugins. Does nothing if they are off.
	void Dispatch(Event event, const char* text = "");

	// The game's state shouldn't be touched for the plugins when there are none.
	bool AnyLoaded();

	// Turns the plugins on if they were on when the game was closed. Called when the engine runs its commands,
	// so the first time is before the config files.
	void Restore();
	// A picture of a menu in the new style, which the player turns on with bxt_plugins_test_panel: 0 is off, 1 has text of
	// 12 pixels and 2 of 13. Without a number it goes to the next one.
	void SetTestPanel(std::optional<int> mode, int percent = 0);
	void DrawTestPanel();
	// Unloads everything before the engine goes away.
	void OnEngineUnload();

	// Implements the interface for the plugins using the BXT modules.
	class GameEngine : public IEngine
	{
	public:
		void Print(const std::string& text) override;
		void RunCommand(const std::string& text) override;

		CVar* RegisterCVar(const std::string& name, const std::string& default_value) override;
		std::string CVarString(CVar* cvar) override;
		float CVarFloat(CVar* cvar) override;
		void CVarSet(CVar* cvar, const std::string& value) override;
		bool FindCVar(const std::string& name, std::string& value) override;
		float* CVarNumber(const char* name) override;
		bool RegisterCommand(const std::string& name) override;

		const char* FindAlias(const std::string& name) override;

		int BuildNumber() override;
		float Time() override;
		std::string MapName() override;
		double TimerSeconds(bool& running) override;
		PlayerInfo Player() override;
		void View(Vec3& origin, Vec3& angles) override;

		bool RecordingDemo() override;
		bool PlayingDemo() override;
		void WriteDemo(const void* data, size_t size) override;

		bool ServerActive() override;
		int PlayerEntity() override;
		bool EntityValid(int index) override;
		int EntitySerial(int index) override;
		void FindEntities(const EntityFilter& filter, std::vector<int>& out) override;
		FieldValue EntityField(int index, Field field) override;
		bool PlayerInPVS(int index) override;
		int EntityFromAddress(uintptr_t address) override;
		TraceInfo Trace(const Vec3& start, const Vec3& end, const TraceOptions& options) override;
		bool Move(MoveInfo& out) override;
		bool SetGroundEntity(int index) override;

		ScreenInfo Screen() override;
		int DrawString(int x, int y, const char* text, const Color* color) override;
		int StringWidth(const char* text) override;
		void FillBox(int x, int y, int width, int height, const Color& color) override;
		void DrawPicture(const Picture& picture, int version, const std::vector<Vertex>& vertices) override;
		bool WorldToScreen(const Vec3& point, int& x, int& y) override;
		void SetRenderMode(RenderMode mode) override;
		void SetColor(const Color& color) override;
		void SetLineWidth(float width) override;
		void DrawVertices(Primitive primitive, const Vec3* vertices, size_t count) override;

		bool MovePointer(int middle_x, int middle_y, int& x, int& y) override;

		bool ReadMemory(uintptr_t address, void* out, size_t size) override;
		bool Module(const std::string& name, uintptr_t& base, size_t& size) override;
		uintptr_t Symbol(const std::string& module, const std::string& name) override;
		uintptr_t WorldGraph() override;

		void* Interface(const char* name) override;
		bool Hook(void** target, void* detour) override;
		void Unhook(void** target) override;

		void ForgetCVars();

	private:
		// Shared by all commands from the plugins.
		static void CommandHandler();
		edict_t* Edict(int index);
		int IndexOf(const edict_t* edict);
		playermove_t* PlayerMove();

		std::unordered_map<std::string, CVarWrapper*> cvars; // By lowercase name.
	};
}
// [Plugins] Added end.
