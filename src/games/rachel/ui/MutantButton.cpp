#include "games/rachel/ui/MutantButton.h"

#include "games/rachel/RachelWorld.h"
#include "script/AudioBridge.h"
#include "script/ScriptContext.h"
#include "script/ScriptHost.h"

namespace choco::games::rachel {

MutantButton::MutantButton(ui::WindowManager& wm, script::ScriptContext& ctx)
    : ui::Window(wm), ctx_(ctx), script_(ctx) {}

MutantButton::~MutantButton() {
  if (sceneId_)
    if (RachelWorld* w = worldOf(ctx_)) w->unregisterScene(sceneId_);
}

void MutantButton::init(const ui::Style& style) {
  ui::Window::init(style);
  const std::optional<std::string> path = style.string("scene");
  if (!path || path->empty()) return;
  auto scene = std::make_unique<Scene>(*this, ctx_.wm.textures(), ctx_.wm.textSystem());
  std::string error;
  if (!scene->load(ctx_.fs, *path, error)) {
    ctx_.log.write("[rachel] CMutantButton: " + error);
    return;
  }
  scene_ = std::move(scene);
  if (RachelWorld* w = worldOf(ctx_)) sceneId_ = w->registerScene(*scene_);
  scene_->setId(sceneId_);
  scene_->start(0);
}

void MutantButton::postDraw(ui::DrawContext& ctx) const {
  if (scene_) scene_->draw(ctx.renderer, ctx.origin, ctx.alpha);
}

bool MutantButton::onMouseDown(int x, int y) {
  if (scene_) scene_->mouseDown(static_cast<float>(x), static_cast<float>(y));
  return true;
}

bool MutantButton::onMouseUp(int x, int y) {
  if (!scene_) return true;
  scene_->mouseUp(static_cast<float>(x), static_cast<float>(y));
  // The image sits inside the widget. A click the image did not take (or whose <watch t/> gate missed) still runs
  // the button's window script: pre-level Start, options OK, quit No, choose-player OK.
  if (!scene_->windowScriptRan()) scene_->runButtonWindowScript();
  return true;
}

bool MutantButton::onMouseMove(int x, int y) {
  if (scene_) scene_->mouseMove(static_cast<float>(x), static_cast<float>(y));
  return true;
}

void MutantButton::onMouseLeave() {
  if (scene_) scene_->mouseLeave();
}

void MutantButton::runScript(Scene& scene, SceneObject& self, const std::string& code, bool window) {
  if (window) script_.runWindow(scene, self, code);
  else script_.runLocal(scene, self, code);
}

void MutantButton::playSound(const std::string& name) { script::soundEvent(ctx_, name); }

std::string MutantButton::lookupText(const std::string& txt) {
  return ctx_.strings.has(txt) ? ctx_.strings.sdkLookup(txt) : txt;
}

void MutantButton::log(const std::string& line) { ctx_.log.write(line); }

}  // namespace choco::games::rachel
