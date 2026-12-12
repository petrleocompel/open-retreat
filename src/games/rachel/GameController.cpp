#include "games/rachel/GameController.h"

#include <algorithm>
#include <cstdio>
#include <cstdlib>

#include "games/rachel/ui/MainMenuScreen.h"
#include "games/rachel/ui/SceneScreen.h"
#include "script/AudioBridge.h"
#include "script/ScriptContext.h"
#include "sdk/Users.h"

namespace choco::games::rachel {

namespace {

constexpr const char* kIntroComic = "scenes/comics/scene_01/comics.sxm";
constexpr const char* kEndingComic = "scenes/comics/scene_08/comics_scene_08.sxm";
constexpr double kBootDelayMs = 200;

// States and events below 10 in decimal, the rest in hex, as docs/re/rachel-menu.md writes them.
std::string num(int n) {
  char buf[16];
  std::snprintf(buf, sizeof buf, n < 10 ? "%d" : "0x%x", n);
  return buf;
}

// atoi of the text after the first `skip` characters ("location04" + 9 -> 4); 0 for a shorter string.
int numberAfter(const std::string& s, std::size_t skip) { return s.size() > skip ? std::atoi(s.c_str() + skip) : 0; }

}  // namespace

// The transition table of FUN_004757b0 (docs/re/rachel-menu.md section 3.3), in the original's order.
GameController::GameController(script::ScriptContext& ctx) : ctx_(ctx) {
  using G = GameController;
  table_ = {
      {1, 9, 2, &G::play, 0x477770},           {9, 5, 8, &G::introComic, 0x477670},
      {9, 6, 5, &G::toMap, 0x476690},          {5, 6, 0xd, &G::toMap, 0x476690},
      {7, 0xa, 0xe, &G::trophyRoom, 0x477a60}, {1, 0xb, 0xf, &G::trophyRoom, 0x477a60},
      {6, 0xc, 0x10, &G::trophyRoom, 0x477a60}, {3, 0xd, 0x10, &G::trophyRoom, 0x477a60},
      {0xa, 7, 0x11, &G::closeTrophies, 0x477af0}, {0xb, 1, 0x11, &G::closeTrophies, 0x477af0},
      {0xc, 6, 0x11, &G::closeTrophies, 0x477af0}, {0xd, 3, 0x11, &G::closeTrophies, 0x477af0},
      {8, 6, 0xd, &G::toMap, 0x476690},        {6, 7, 0xb, &G::notYet, 0x476800},
      {6, 1, 0xa, &G::toMenu, 0x4766f0},       {3, 7, 0xb, &G::notYet, 0x476800},
      {3, 1, 0xa, &G::toMenu, 0x4766f0},       {7, 6, 4, &G::toMap, 0x4767a0},
      {7, 3, 6, &G::toMap, 0x4767a0},          {7, 3, 7, &G::notYet, 0x47c4a0},
      {3, 3, 7, &G::notYet, 0x47c5d0},         {6, 3, 7, &G::notYet, 0x47c5d0},
      {7, 3, 0x14, &G::notYet, 0x478af0},      {7, 1, 0xa, &G::toMenu, 0x4766f0},
      {7, 8, 0xc, &G::endingComic, 0x4778f0},  {0xa, 8, 0xc, &G::endingComic, 0x4778f0},
      {7, 0xe, 0x12, &G::finalScreen, 0x477b60}, {0xa, 0xe, 0x12, &G::finalScreen, 0x477b60},
      {8, 0xe, 0x12, &G::finalScreen, 0x477b60}, {0xe, 6, 4, &G::toMap, 0x4767a0},
      {0xe, 1, 0xa, &G::toMenu, 0x4766f0},
  };
}

GameController::~GameController() = default;

void GameController::postEvent(int event) {
  for (const Row& r : table_) {
    if (r.from != state_ || r.event != event) continue;
    ctx_.log.write("[rachel] fsm " + num(r.from) + " -(" + num(event) + ")-> " + num(r.to));
    state_ = r.to;
    const Row* outer = running_;
    running_ = &r;
    (this->*r.handler)(r.from, r.to);
    running_ = outer;
    return;
  }
  ctx_.log.write("[rachel] fsm event " + num(event) + " ignored in state " + num(state_));
}

void GameController::update(double nowMs) {
  const double dt = last_ < 0 ? 0 : std::max(0.0, nowMs - last_);
  last_ = now_ = nowMs;
  retired_.clear();
  if (state_ == 0) {
    bootWait_ += dt;
    if (bootWait_ >= kBootDelayMs) buildMenu();
    return;
  }
  if (menu_ && menu_->takeLoadingRequest()) {
    menu_->finishLoading();
    createMapAndLoading();
  }
  if (active_) active_->update(nowMs);
}

void GameController::draw(gfx::Renderer& r, gfx::PointF origin, float alpha) const {
  if (active_) active_->draw(r, origin, alpha);
}

// FUN_00476410.
void GameController::buildMenu() {
  menu_ = std::make_unique<MainMenuScreen>(ctx_);
  menu_->build();
  ctx_.log.write("[rachel] fsm 0 -> 1 (main menu built)");
  state_ = 1;
  swapTo(menu_.get());
}

// FUN_0047d8f0, the loader's done path. configs/config.xml (the level data) waits for the levels (M4).
void GameController::createMapAndLoading() {
  sceneScreen(map_, "CanlMapScreen", "scenes/map_screen/map_screen.sxm");
  sceneScreen(loading_, "CanlLoadingScreen", "scenes/loading/loading.sxm");
}

SceneScreen* GameController::sceneScreen(std::unique_ptr<SceneScreen>& slot, const char* className, const std::string& path) {
  if (!slot) {
    slot = std::make_unique<SceneScreen>(ctx_, className);
    slot->load(path);
  }
  return slot.get();
}

void GameController::swapTo(SceneScreen* s) {
  if (!s || s == active_) return;
  if (active_) active_->deactivate();
  active_ = s;
  s->activate(now_);
}

void GameController::replace(std::unique_ptr<SceneScreen>& slot, std::unique_ptr<SceneScreen> next) {
  swapTo(next.get());
  if (slot) retired_.push_back(std::move(slot));
  slot = std::move(next);
}

// 0x477770: a new player sees the intro comic once (`<location>_is_played`, set here); a returning one, or one who has
// finished the game (`endornot` 2), goes to the map.
void GameController::play(int, int) {
  script::soundEvent(ctx_, "stop_music");
  sdk::UserStore* users = ctx_.users.get();
  const std::string key = location_ + "_is_played";
  const bool played = users && std::atoi(users->pref(key, "0").c_str()) != 0;
  const bool ended = users && std::atoi(users->pref("endornot", "0").c_str()) == 2;
  if (ended || played) {
    postEvent(5);
    return;
  }
  if (users && !users->setPref(key, "1")) ctx_.log.write("[rachel] could not save " + key);
  postEvent(8);
}

// 0x477670.
void GameController::introComic(int, int) {
  auto next = std::make_unique<SceneScreen>(ctx_, "CanlComicsScreen");
  next->load(kIntroComic);
  replace(comics_, std::move(next));
}

// 0x4778f0: the ending comic, with the music and effects stopped.
void GameController::endingComic(int, int) {
  script::soundEvent(ctx_, "stop_music");
  script::soundEvent(ctx_, "stop_sfx");
  auto next = std::make_unique<SceneScreen>(ctx_, "CanlComicsScreen");
  next->load(kEndingComic);
  replace(comics_, std::move(next));
}

// 0x476690 (and 0x4767a0, back from a level): the original also reloads the user's game state and refreshes the map's
// locations first (M5, M4).
void GameController::toMap(int, int) {
  if (!map_) ctx_.log.write("[rachel] the map screen is made late (the menu's texture load never finished)");
  swapTo(sceneScreen(map_, "CanlMapScreen", "scenes/map_screen/map_screen.sxm"));
  // Until the map has player progress and newspaper content, leave the map visible and level entry disabled.
  if (Scene* scene = map_->scene()) {
    if (auto* paper = scene->find("newspaper")) paper->visible = false;
    if (auto* button = scene->find("play_button")) scene->setState(*button, "disabled");
  }
}

// 0x4766f0: the same menu object; `loading1` stays `normal`.
void GameController::toMenu(int, int) { swapTo(menu_.get()); }

// 0x477a60.
void GameController::trophyRoom(int, int) {
  swapTo(sceneScreen(trophies_, "CanlTrophyRoomScreen", "scenes/trophy_room/trophy_room.sxm"));
}

// 0x477af0: back to the screen of the state the row leads to.
void GameController::closeTrophies(int, int to) {
  if (to == 1) swapTo(menu_.get());
  else if (to == 6 || to == 3) swapTo(sceneScreen(map_, "CanlMapScreen", "scenes/map_screen/map_screen.sxm"));
  else notYet(0, to);
}

// 0x477b60.
void GameController::finalScreen(int, int) {
  swapTo(sceneScreen(final_, "CFinalScreen", "scenes/final_screen/final_screen.sxm"));
}

void GameController::notYet(int, int) {
  char buf[96];
  std::snprintf(buf, sizeof buf, "[rachel] fsm handler 0x%x is not implemented (levels are M4); the screen stays",
                running_ ? running_->address : 0u);
  ctx_.log.write(buf);
}

void GameController::onTexturesLoadingStart() {
  if (menu_) menu_->requestLoading();
}

// OnSkipComics (0x477ce0): after the intro comic both strings are empty and the comic ends on the map (event 0xd).
void GameController::onSkipComics() {
  script::soundEvent(ctx_, "stop_sfx");
  script::soundEvent(ctx_, "button_click");
  const int lvl = numberAfter(level_, 6), loc = numberAfter(location_, 9);
  if (loc == 4 && lvl != 0) postEvent(0x12);
  else if (loc != 0 && lvl == 0) ctx_.log.write("[rachel] OnSkipComics: starting " + location_ + " directly is not implemented (M4)");
  else postEvent(0xd);
}

}  // namespace choco::games::rachel
