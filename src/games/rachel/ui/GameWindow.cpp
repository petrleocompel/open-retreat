#include "games/rachel/ui/GameWindow.h"

#include "games/rachel/RachelWorld.h"
#include "games/rachel/ui/SceneScreen.h"
#include "script/ScriptContext.h"

namespace choco::games::rachel {

GameWindow::GameWindow(ui::WindowManager& wm, script::ScriptContext& ctx) : ui::Window(wm), ctx_(ctx), controller_(ctx) {}

GameWindow::~GameWindow() {
  if (RachelWorld* w = worldOf(ctx_); w && w->gameWindowId() == id()) w->setGameWindow(0);
}

void GameWindow::init(const ui::Style& style) {
  ui::Window::init(style);
  if (RachelWorld* w = worldOf(ctx_)) w->setGameWindow(id());
}

// After the children: the screen covers the window's own backgrounds/intro Bitmap once the menu exists.
void GameWindow::postDraw(ui::DrawContext& ctx) const { controller_.draw(ctx.renderer, ctx.origin, ctx.alpha); }

// The game owns the whole window: every press, release and move is the active screen's, taken or not.
bool GameWindow::onMouseDown(int x, int y) {
  if (SceneScreen* s = controller_.active()) s->mouseDown(static_cast<float>(x), static_cast<float>(y));
  return true;
}

bool GameWindow::onMouseUp(int x, int y) {
  if (SceneScreen* s = controller_.active()) s->mouseUp(static_cast<float>(x), static_cast<float>(y));
  return true;
}

bool GameWindow::onMouseMove(int x, int y) {
  if (SceneScreen* s = controller_.active()) s->mouseMove(static_cast<float>(x), static_cast<float>(y));
  return true;
}

void GameWindow::onMouseLeave() {
  if (SceneScreen* s = controller_.active()) s->mouseLeave();
}

std::string GameWindow::detail() const {
  const SceneScreen* s = controller_.active();
  std::string out = " fsm=" + std::to_string(controller_.state());
  if (!s) return out;
  out += " screen=" + s->className() + " scene=\"" + s->path() + "\"";
  out += controller_.levelSummary();
  if (controller_.state() == 1 && s->scene()) {
    for (const char* id : {"loading1", "b_play"})
      if (const auto* obj = s->scene()->find(id)) out += " " + obj->id() + "=" + obj->stateId();
  }
  return out;
}

}  // namespace choco::games::rachel
