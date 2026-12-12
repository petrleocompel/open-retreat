#pragma once

// Rachel's Retreat's per-context state (docs/design/rachel.md section 2). It knows the live GameWindow (which owns the game
// controller and its screens) and the running scenes by id, so natives and scene-script closures never hold a pointer
// into a window. Windows die before it.

#include <map>

#include "script/GameModule.h"
#include "ui/Message.h"

namespace choco::script {
struct ScriptContext;
}

namespace choco::games::rachel {

class GameWindow;
class Scene;

class RachelWorld : public script::GameState {
 public:
  explicit RachelWorld(script::ScriptContext& ctx) : ctx_(ctx) {}
  // Once per frame with the script clock: the game window's controller and its active screen. They run while a dialog
  // covers them (docs/re/rachel-menu.md section 4: the menu keeps loading and animating behind the name entry).
  void tick(double nowMs) override;
  void setForeground(bool, double) override {}

  // The GameWindow of scripts/main.lua; null when there is none (before main.lua runs, or after it is destroyed).
  GameWindow* gameWindow() const;
  void setGameWindow(ui::WindowId id) { gameWindow_ = id; }
  ui::WindowId gameWindowId() const { return gameWindow_; }

  // Scenes by id, for the closures the scene verbs keep.
  int registerScene(Scene& scene);
  void unregisterScene(int id) { scenes_.erase(id); }
  Scene* scene(int id) const;
  // SetStateToScene: the named object in a dialog scene (lua_windows), else the first scene that has it.
  void setObjectState(const std::string& id, const std::string& state);

 private:
  script::ScriptContext& ctx_;
  ui::WindowId gameWindow_ = 0;
  std::map<int, Scene*> scenes_;
  int nextScene_ = 1;
};

// The context's world, or null when the context runs another game.
RachelWorld* worldOf(script::ScriptContext& ctx);

}  // namespace choco::games::rachel
