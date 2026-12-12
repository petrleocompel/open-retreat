#include "games/rachel/ui/MainMenuScreen.h"

#include <cstring>

#include "assets/Xml.h"
#include "script/ScriptContext.h"
#include "sdk/Users.h"

namespace choco::games::rachel {

std::vector<LogoDoc> MainMenuScreen::readLogos(const std::string& xmlText) {
  std::vector<LogoDoc> out;
  assets::Xml xml;
  if (!xml.parse(xmlText) || std::strcmp(xml.root().name(), "logos") != 0) return out;
  for (pugi::xml_node l = xml.root().child("logo"); l && out.size() < 10; l = l.next_sibling("logo")) {
    LogoDoc d;
    d.normal = l.attribute("normal").value();
    d.over = l.attribute("over").value();
    d.down = l.attribute("down").value();
    d.url = l.attribute("url").value();
    const std::vector<double> p = parseNumbers(l.attribute("position").value());
    if (p.size() >= 2) d.position = {static_cast<float>(p[0]), static_cast<float>(p[1])};
    out.push_back(std::move(d));
  }
  return out;
}

bool MainMenuScreen::build() {
  if (!load(kScene)) return false;
  if (const std::optional<std::string> logos = ctx_.fs.readText("logo/logo.xml"))
    scene()->attachLogos(readLogos(*logos));
  else
    log("[rachel] logo/logo.xml is not in the assets: no logo");
  return true;
}

void MainMenuScreen::activate(double nowMs) {
  SceneScreen::activate(nowMs);
  showPlayer();  // Clear the scene's sample name while the first-run dialog is open.
  playSound("menu_music");
}

void MainMenuScreen::finishLoading() {
  Scene* s = scene();
  if (!s) return;
  if (SceneObject* bar = s->find("progress")) {
    bar->hasWindowRect = true;
    bar->windowRect = {0, 1};
  }
  s->setState("loading1", "stoped");
}

void MainMenuScreen::showPlayer() {
  Scene* s = scene();
  if (!s) return;
  SceneObject* name = s->find("username");
  if (!name || name->kind != ObjectKind::Text) return;
  s->setText(*name, ctx_.users && ctx_.users->count() > 0 ? ctx_.users->currentName() : std::string());
}

}  // namespace choco::games::rachel
