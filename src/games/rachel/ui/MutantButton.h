#pragma once

// CMutantButton: a button whose look is a small scene (scripts pass scene="....sxm"). The pre-level dialog's start
// button is scenes/lua_windows/pre_level/pre_level.sxm; its mouse-up window script closes the dialog and calls
// OnStartLevel.

#include <memory>
#include <string>

#include "games/rachel/scene/Scene.h"
#include "games/rachel/scene/SceneScript.h"
#include "ui/Window.h"

namespace choco::script {
struct ScriptContext;
}

namespace choco::games::rachel {

class MutantButton : public ui::Window, public SceneHost {
 public:
  MutantButton(ui::WindowManager& wm, script::ScriptContext& ctx);
  ~MutantButton() override;
  std::string_view typeName() const override { return "CMutantButton"; }
  void init(const ui::Style& style) override;
  void postDraw(ui::DrawContext& ctx) const override;
  bool onMouseDown(int x, int y) override;
  bool onMouseUp(int x, int y) override;
  bool onMouseMove(int x, int y) override;
  void onMouseLeave() override;

  void runScript(Scene& scene, SceneObject& self, const std::string& code, bool window) override;
  void playSound(const std::string& name) override;
  std::string lookupText(const std::string& txt) override;
  void log(const std::string& line) override;

 private:
  script::ScriptContext& ctx_;
  std::unique_ptr<Scene> scene_;
  SceneScript script_;
  int sceneId_ = 0;
};

}  // namespace choco::games::rachel
