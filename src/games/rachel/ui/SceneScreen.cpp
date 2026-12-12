#include "games/rachel/ui/SceneScreen.h"

#include "games/rachel/RachelWorld.h"
#include "script/AudioBridge.h"
#include "script/ScriptContext.h"
#include "ui/WindowManager.h"

namespace choco::games::rachel {

SceneScreen::SceneScreen(script::ScriptContext& ctx, std::string className)
    : ctx_(ctx), class_(std::move(className)), script_(ctx) {}

SceneScreen::~SceneScreen() {
  if (sceneId_)
    if (RachelWorld* w = worldOf(ctx_)) w->unregisterScene(sceneId_);
}

bool SceneScreen::load(const std::string& sxmPath) {
  path_ = sxmPath;
  auto scene = std::make_unique<Scene>(*this, ctx_.wm.textures(), ctx_.wm.textSystem());
  std::string error;
  if (!scene->load(ctx_.fs, sxmPath, error)) {
    ctx_.log.write("[rachel] " + class_ + ": " + error);
    return false;
  }
  if (sceneId_)
    if (RachelWorld* w = worldOf(ctx_)) w->unregisterScene(sceneId_);
  script_.clear();
  scene_ = std::move(scene);
  if (RachelWorld* w = worldOf(ctx_)) sceneId_ = w->registerScene(*scene_);
  scene_->setId(sceneId_);
  return true;
}

void SceneScreen::activate(double nowMs) {
  ctx_.log.write("[rachel] screen " + class_ + " " + path_);
  if (scene_ && !scene_->started()) scene_->start(nowMs);
}

void SceneScreen::deactivate() {
  if (scene_) scene_->mouseLeave();
}

void SceneScreen::update(double nowMs) {
  if (scene_) scene_->update(nowMs);
}

void SceneScreen::draw(gfx::Renderer& r, gfx::PointF origin, float alpha) const {
  if (scene_) scene_->draw(r, origin, alpha);
}

bool SceneScreen::mouseMove(float x, float y) { return scene_ && scene_->mouseMove(x, y); }
bool SceneScreen::mouseDown(float x, float y) { return scene_ && scene_->mouseDown(x, y); }
bool SceneScreen::mouseUp(float x, float y) { return scene_ && scene_->mouseUp(x, y); }
void SceneScreen::mouseLeave() {
  if (scene_) scene_->mouseLeave();
}

void SceneScreen::runScript(Scene& scene, SceneObject& self, const std::string& code, bool window) {
  if (window) script_.runWindow(scene, self, code);
  else script_.runLocal(scene, self, code);
}

void SceneScreen::playSound(const std::string& name) { script::soundEvent(ctx_, name); }

std::string SceneScreen::lookupText(const std::string& txt) {
  return ctx_.strings.has(txt) ? ctx_.strings.sdkLookup(txt) : txt;
}

void SceneScreen::log(const std::string& line) { ctx_.log.write(line); }

}  // namespace choco::games::rachel
