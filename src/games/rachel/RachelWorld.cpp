#include "games/rachel/RachelWorld.h"

#include "games/rachel/scene/Scene.h"
#include "games/rachel/ui/GameWindow.h"
#include "script/ScriptContext.h"

namespace choco::games::rachel {

void RachelWorld::tick(double nowMs) {
  if (GameWindow* w = gameWindow()) w->tick(nowMs);
}

GameWindow* RachelWorld::gameWindow() const {
  return gameWindow_ ? dynamic_cast<GameWindow*>(ctx_.wm.window(gameWindow_)) : nullptr;
}

int RachelWorld::registerScene(Scene& scene) {
  const int id = nextScene_++;
  scenes_[id] = &scene;
  return id;
}

Scene* RachelWorld::scene(int id) const {
  auto it = scenes_.find(id);
  return it == scenes_.end() ? nullptr : it->second;
}

void RachelWorld::setObjectState(const std::string& id, const std::string& state) {
  Scene* fallback = nullptr;
  for (const auto& entry : scenes_) {
    Scene* scene = entry.second;
    if (!scene || !scene->find(id)) continue;
    if (scene->path().find("lua_windows") != std::string::npos) {
      scene->setState(id, state);
      return;
    }
    if (!fallback) fallback = scene;
  }
  if (fallback) fallback->setState(id, state);
}

RachelWorld* worldOf(script::ScriptContext& ctx) { return dynamic_cast<RachelWorld*>(ctx.gameState.get()); }

}  // namespace choco::games::rachel
