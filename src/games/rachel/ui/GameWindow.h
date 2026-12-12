#pragma once

// GameWindow (port/GAP-M2.md section 4 row 5): the native window scripts/main.lua builds, full screen, over a Bitmap of
// backgrounds/intro. It owns the game controller (docs/re/rachel-menu.md section 3), draws the controller's active screen
// over its children and gives that screen the mouse. RachelWorld ticks it once per frame.

#include <memory>

#include "games/rachel/GameController.h"
#include "ui/Window.h"

namespace choco::script {
struct ScriptContext;
}

namespace choco::games::rachel {

class GameWindow : public ui::Window {
 public:
  GameWindow(ui::WindowManager& wm, script::ScriptContext& ctx);
  ~GameWindow() override;
  std::string_view typeName() const override { return "GameWindow"; }
  void init(const ui::Style& style) override;
  void postDraw(ui::DrawContext& ctx) const override;
  bool onMouseDown(int x, int y) override;
  bool onMouseUp(int x, int y) override;
  bool onMouseMove(int x, int y) override;
  void onMouseLeave() override;
  std::string detail() const override;

  void tick(double nowMs) { controller_.update(nowMs); }
  GameController& controller() { return controller_; }

 private:
  script::ScriptContext& ctx_;
  GameController controller_;
};

}  // namespace choco::games::rachel
