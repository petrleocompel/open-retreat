#pragma once

// A screen of the game controller (docs/re/rachel-menu.md section 3): a native class (CanlMainMenuScreen, CanlMapScreen,
// CanlComicsScreen, ...) that loads one `.sxm`, is swapped in and out by the controller, and runs and draws its scene
// while it is the active one. The classes without their own behaviour yet are this generic screen.

#include <memory>
#include <string>

#include "games/rachel/scene/Scene.h"
#include "games/rachel/scene/SceneScript.h"

namespace choco::script {
struct ScriptContext;
}

namespace choco::games::rachel {

class SceneScreen : public SceneHost {
 public:
  SceneScreen(script::ScriptContext& ctx, std::string className);
  ~SceneScreen() override;
  SceneScreen(const SceneScreen&) = delete;
  SceneScreen& operator=(const SceneScreen&) = delete;

  // Loads the scene (screen->vtbl[0x50](path)); a failure is logged and leaves the screen empty.
  bool load(const std::string& sxmPath);
  const std::string& className() const { return class_; }
  const std::string& path() const { return path_; }
  Scene* scene() const { return scene_.get(); }

  // vtbl[0x34]: becomes the active screen (its scene starts on the first activation). Logs `[rachel] screen <class> <path>`.
  virtual void activate(double nowMs);
  // vtbl[0x38]: stops being the active screen.
  virtual void deactivate();
  virtual void update(double nowMs);
  virtual void draw(gfx::Renderer& r, gfx::PointF origin, float alpha) const;
  virtual bool mouseMove(float x, float y);
  virtual bool mouseDown(float x, float y);
  virtual bool mouseUp(float x, float y);
  void mouseLeave();

  // SceneHost
  void runScript(Scene& scene, SceneObject& self, const std::string& code, bool window) override;
  void playSound(const std::string& name) override;
  std::string lookupText(const std::string& txt) override;
  void log(const std::string& line) override;

 protected:
  script::ScriptContext& ctx_;

 private:
  std::string class_, path_;
  std::unique_ptr<Scene> scene_;
  SceneScript script_;
  int sceneId_ = 0;
};

}  // namespace choco::games::rachel
