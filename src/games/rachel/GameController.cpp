#include "games/rachel/GameController.h"

#include <algorithm>
#include <cstdio>
#include <cstdlib>
#include <optional>
#include <vector>

#include "games/rachel/ui/LevelScreen.h"
#include "games/rachel/ui/MainMenuScreen.h"
#include "games/rachel/ui/SceneScreen.h"
#include "script/AudioBridge.h"
#include "script/ScriptContext.h"
#include "script/ScriptHost.h"
#include "sdk/Users.h"
#include "ui/Window.h"

namespace choco::games::rachel {

namespace {

constexpr const char* kIntroComic = "scenes/comics/scene_01/comics.sxm";
constexpr const char* kEndingComic = "scenes/comics/scene_08/comics_scene_08.sxm";
// FUN_00476c30: first visit to a later retreat (location 1–4). Bamboo (0) has no location comic.
constexpr const char* kLocationComics[] = {
    nullptr,
    "scenes/comics/scene_03/comics_scene_03.sxm",
    "scenes/comics/scene_04/comics_scene_04.sxm",
    "scenes/comics/scene_05/comics_scene_05.sxm",
    "scenes/comics/scene_07/comics_scene_07.sxm",
};
constexpr double kBootDelayMs = 200;

// States and events below 10 in decimal, the rest in hex, as docs/re/rachel-menu.md writes them.
std::string num(int n) {
  char buf[16];
  std::snprintf(buf, sizeof buf, n < 10 ? "%d" : "0x%x", n);
  return buf;
}

// atoi of the text after the first `skip` characters ("location04" + 9 -> 4); 0 for a shorter string.
int numberAfter(const std::string& s, std::size_t skip) { return s.size() > skip ? std::atoi(s.c_str() + skip) : 0; }

// "location0Nlevel0M" -> N, M. The map's level dots are named that way (0..4, 0..9).
bool parseLevelId(const std::string& id, int& location, int& level) {
  int a = -1, b = -1;
  if (std::sscanf(id.c_str(), "location0%dlevel0%d", &a, &b) != 2) return false;
  if (a < 0 || a > 4 || b < 0 || b > 9) return false;
  location = a;
  level = b;
  return true;
}

void setLabel(script::ScriptContext& ctx, const char* name, const std::string& text) {
  if (ui::Window* w = ctx.wm.findInTopModal(name))
    if (w->hasLabel()) w->setLabel(text);
}

// guru_awards is "; "-separated "location0Nlevel0M GOLD! +75" entries. Replacing one flag keeps the others.
std::string mergeGuruList(const std::string& all, const std::string& flag, const std::string& text) {
  const std::string entry = flag + " " + text;
  std::string next;
  std::size_t i = 0;
  while (i < all.size()) {
    const std::size_t j = all.find("; ", i);
    const std::string part = all.substr(i, j == std::string::npos ? std::string::npos : j - i);
    const bool same = part.size() >= flag.size() && part.compare(0, flag.size(), flag) == 0 &&
                      (part.size() == flag.size() || part[flag.size()] == ' ');
    if (!part.empty() && !same) {
      if (!next.empty()) next += "; ";
      next += part;
    }
    if (j == std::string::npos) break;
    i = j + 2;
  }
  if (!next.empty()) next += "; ";
  return next + entry;
}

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
      {8, 6, 0xd, &G::toMap, 0x476690},        {6, 7, 0xb, &G::startLevel, 0x476800},
      {6, 1, 0xa, &G::toMenu, 0x4766f0},       {3, 7, 0xb, &G::startLevel, 0x476800},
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
  noteSavedGuru();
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
  script::soundEvent(ctx_, "stop_environments");
  if (spa_) {
    spa_->stop();
    spa_ = nullptr;
  }
  auto next = std::make_unique<SceneScreen>(ctx_, "CanlComicsScreen");
  next->load(kEndingComic);
  replace(comics_, std::move(next));
}

// 0x476690 (and 0x4767a0, back from a level). Progress is the current user's prefs (last_location, level flags),
// already on disk; the map reads them here.
void GameController::toMap(int, int) {
  // The level bed is one music-channel loop. Stop it, and any station loop the scene started, before the map is shown
  // so a return does not leave the bed running under the map.
  script::soundEvent(ctx_, "stop_music");
  script::soundEvent(ctx_, "stop_environments");
  script::soundEvent(ctx_, "stop_sfx");
  if (spa_) {
    spa_->stop();
    spa_ = nullptr;
  }
  if (!map_) ctx_.log.write("[rachel] the map screen is made late (the menu's texture load never finished)");
  swapTo(sceneScreen(map_, "CanlMapScreen", "scenes/map_screen/map_screen.sxm"));
  refreshMap();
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

// 0x477b60. without_crown (Continue → map) when fewer than 50 GOLD crowns; else with_crown (Main Menu).
// Ending copy challenges the player to replay for missing golden crowns; Silver does not count.
// EXE FUN_0040d030 tallies trophy slots == 1 (50); prefs `guru_<flag>` with GOLD are the port stand-in.
void GameController::finalScreen(int, int) {
  SceneScreen* screen = sceneScreen(final_, "CFinalScreen", "scenes/final_screen/final_screen.sxm");
  swapTo(screen);
  Scene* scene = screen ? screen->scene() : nullptr;
  if (!scene) return;
  int gold = 0;
  int any = 0;
  if (sdk::UserStore* users = ctx_.users.get()) {
    for (int loc = 0; loc < 5; ++loc) {
      for (int lvl = 0; lvl < 10; ++lvl) {
        char key[40];
        std::snprintf(key, sizeof key, "guru_location0%dlevel0%d", loc, lvl);
        const std::string text = users->pref(key);
        if (text.empty()) continue;
        ++any;
        if (parseGuruTier(text) == GuruTier::Gold) ++gold;
      }
    }
  }
  const bool withCrown = gold >= 50;
  if (auto* a = scene->find("without_crown")) a->visible = !withCrown;
  if (auto* b = scene->find("with_crown")) b->visible = withCrown;
  ctx_.log.write(std::string("[rachel] CFinalScreen ") + (withCrown ? "with_crown" : "without_crown") +
                 " gold=" + std::to_string(gold) + " crowns=" + std::to_string(any));
}

bool GameController::putPref(const std::string& key, const std::string& value) {
  sdk::UserStore* users = ctx_.users.get();
  if (!users || users->current() < 0) return false;
  if (!users->setPref(key, value)) {
    ctx_.log.write("[rachel] could not save " + key);
    return false;
  }
  ctx_.gameStateTouched = true;
  return true;
}

bool GameController::campaignEnded() const {
  sdk::UserStore* users = ctx_.users.get();
  return users && std::atoi(users->pref("endornot", "0").c_str()) == 2;
}

// The Continue target. Written when a level actually starts, so a quit mid-level comes back here. endornot stays 0
// until the campaign ending (FUN_00478e40 writes 2 on the final Roman L10 win).
void GameController::saveContinue() {
  const int loc = numberAfter(location_, 9), lvl = numberAfter(level_, 6);
  char a[16], b[16];
  std::snprintf(a, sizeof a, "%d", loc);
  std::snprintf(b, sizeof b, "%d", lvl);
  if (!putPref("last_location", a) || !putPref("last_level", b)) {
    ctx_.log.write("[rachel] save skipped: no current user");
    return;
  }
  if (sdk::UserStore* users = ctx_.users.get())
    if (users->pref("endornot").empty()) putPref("endornot", "0");
  if (!location_.empty()) putPref(location_ + "_is_played", "1");
  ctx_.log.write("[rachel] save last_location=" + std::string(a) + " last_level=" + std::string(b));
}

void GameController::saveGuru(const std::string& flag, const std::string& text) {
  putPref("guru_" + flag, text);
  const std::string previous = ctx_.users ? ctx_.users->pref("guru_awards") : std::string();
  putPref("guru_awards", mergeGuruList(previous, flag, text));
  ctx_.log.write("[rachel] guru award " + flag + " " + text);
}

void GameController::noteSavedGuru() {
  sdk::UserStore* users = ctx_.users.get();
  if (!users || users->current() < 0) return;
  const std::string all = users->pref("guru_awards");
  std::size_t i = 0;
  while (i < all.size()) {
    const std::size_t j = all.find("; ", i);
    const std::string part = all.substr(i, j == std::string::npos ? std::string::npos : j - i);
    if (!part.empty()) ctx_.log.write("[rachel] guru award " + part);
    if (j == std::string::npos) break;
    i = j + 2;
  }
}

bool GameController::levelDone(int location, int level) const {
  sdk::UserStore* users = ctx_.users.get();
  if (!users) return false;
  char key[40];
  std::snprintf(key, sizeof key, "location0%dlevel0%d", location, level);
  return std::atoi(users->pref(key, "0").c_str()) != 0;
}

// A fresh profile can start Bamboo Island's first level only. Winning a level opens the next one in that retreat.
// The next retreat opens only after level 9 of the previous one (the original's event 0x14 is that boundary).
bool GameController::levelOpen(int location, int level) const {
  if (location == 0 && level == 0) return true;
  if (level > 0) return levelDone(location, level - 1);
  return location > 0 && levelDone(location - 1, 9);
}

LevelGoals GameController::goalsOf(int location, int level) {
  if (!configRead_) {
    configRead_ = true;
    if (std::optional<std::string> text = ctx_.fs.readText("configs/config.xml")) configXml_ = std::move(*text);
    else ctx_.log.write("[rachel] configs/config.xml is not in the assets");
  }
  char loc[32], lvl[32];
  std::snprintf(loc, sizeof loc, "location0%d", location);
  std::snprintf(lvl, sizeof lvl, "level0%d", level);
  return readLevelGoals(configXml_, loc, lvl);
}

void GameController::refreshMap() {
  Scene* scene = map_ ? map_->scene() : nullptr;
  if (!scene) return;
  if (auto* paper = scene->find("newspaper")) paper->visible = false;
  int savedLoc = -1, savedLvl = -1;
  std::string user = "(none)";
  if (sdk::UserStore* users = ctx_.users.get()) {
    if (users->current() >= 0) user = users->currentName();
    savedLoc = std::atoi(users->pref("last_location", "-1").c_str());
    savedLvl = std::atoi(users->pref("last_level", "-1").c_str());
  }
  const bool cont = savedLoc >= 0 && savedLvl >= 0 && levelOpen(savedLoc, savedLvl);
  if (scene->find("play_button")) scene->setState("play_button", cont ? "normal" : "disabled");
  std::string locked, open;
  for (int loc = 0; loc < 5; ++loc) {
    char place[32];
    std::snprintf(place, sizeof place, "location0%d", loc);
    const bool placeOpen = levelOpen(loc, 0);
    if (scene->find(place)) scene->setState(place, placeOpen ? "current" : "disabled");
    for (int lvl = 0; lvl < 10; ++lvl) {
      char id[40];
      std::snprintf(id, sizeof id, "location0%dlevel0%d", loc, lvl);
      const bool isOpen = levelOpen(loc, lvl);
      if (scene->find(id)) scene->setState(id, isOpen ? "current" : "disabled");
      if (isOpen) open += std::string(open.empty() ? "" : " ") + id;
      if (!isOpen && lvl == 0) locked += std::string(locked.empty() ? "" : " ") + place;
    }
  }
  const LevelGoals bamboo = goalsOf(0, 0);
  ctx_.log.write("[rachel] map " + (bamboo.place.empty() ? std::string("location00") : bamboo.place) + " open; locked " +
                 locked);
  ctx_.log.write("[rachel] levels open " + open);
  if (cont) {
    char id[40];
    std::snprintf(id, sizeof id, "location0%d level0%d", savedLoc, savedLvl);
    ctx_.log.write("[rachel] user " + user + " continue " + id);
  } else {
    ctx_.log.write("[rachel] user " + user + " continue none");
  }
}

// OnLevelDown (0x4c8620). The original always posts 0xb when the dot has a parent; locked dots are not hit-testable.
// The check is here as well, so a dot that is still hit-testable cannot start a level past the open one.
bool GameController::hasMidDaySnapshot(int location, int level) const {
  sdk::UserStore* users = ctx_.users.get();
  if (!users || users->current() < 0) return false;
  const std::string rel = spaSnapshotRel(users->folder(users->current()));
  if (rel.empty()) return false;
  const std::optional<std::string> text = users->readFile(rel);
  if (!text) return false;
  const std::optional<SpaSnapshot> snap = readSpaSnapshot(*text);
  if (!snap) return false;
  char locId[32], lvlId[32];
  std::snprintf(locId, sizeof locId, "location0%d", location);
  std::snprintf(lvlId, sizeof lvlId, "level0%d", level);
  return snap->location == locId && snap->level == lvlId && !snap->clients.empty();
}

void GameController::onLevelDown(const std::string& id) {
  script::soundEvent(ctx_, "stop_music");
  int loc = 0, lvl = 0;
  if (!parseLevelId(id, loc, lvl)) {
    resumeSnapshot_ = false;
    ctx_.log.write("[rachel] OnLevelDown ignored " + id);
    return;
  }
  if (!levelOpen(loc, lvl)) {
    resumeSnapshot_ = false;
    ctx_.log.write("[rachel] locked " + id);
    return;
  }
  char locId[32], lvlId[32];
  std::snprintf(locId, sizeof locId, "location0%d", loc);
  std::snprintf(lvlId, sizeof lvlId, "level0%d", lvl);
  location_ = locId;
  level_ = lvlId;
  const LevelGoals goals = goalsOf(loc, lvl);
  ctx_.log.write("[rachel] OnLevelDown " + id + (goals.place.empty() ? std::string() : " (" + goals.place + ")"));
  postEvent(0xb);
}

// OnContinueButtonDown (0x4c7040): continue at the saved location and level, then the same path as a level dot.
// A mid-day file skips the pre-level dialog. After a win or a fail the file is gone, so Continue opens pre-level.
void GameController::onContinue() {
  int loc = -1, lvl = -1;
  if (sdk::UserStore* users = ctx_.users.get()) {
    loc = std::atoi(users->pref("last_location", "-1").c_str());
    lvl = std::atoi(users->pref("last_level", "-1").c_str());
  }
  resumeSnapshot_ = false;
  if (loc < 0 || lvl < 0 || !levelOpen(loc, lvl)) {
    ctx_.log.write("[rachel] continue ignored");
    return;
  }
  if (hasMidDaySnapshot(loc, lvl)) {
    resumeSnapshot_ = true;
    if (sdk::UserStore* users = ctx_.users.get())
      ctx_.log.write("[rachel] OnBeginLevelFromFile " + spaSnapshotRel(users->folder(users->current())));
    char prefs[80];
    std::snprintf(prefs, sizeof prefs, "[rachel] OnBeginLevelFromPrefs location0%d level0%d", loc, lvl);
    ctx_.log.write(prefs);
  }
  char id[40];
  std::snprintf(id, sizeof id, "location0%dlevel0%d", loc, lvl);
  onLevelDown(id);
}

void GameController::onLeaveToMap() {
  ctx_.log.write("[rachel] OnExitToMap");
  if (state_ != 7) {
    ctx_.log.write("[rachel] OnExitToMap ignored");
    return;
  }
  // Event 4 returns to the map. stop() writes a mid-day snapshot and leaves a resolved day cleared.
  postEvent(4);
}

void GameController::onBuyRetreat() {
  // Map "BUY" / buy_location_dialog1. Retail cost_locations (loc1=55000 …) feed that dialog's manna
  // check; campaign access itself is unlock-only via levelOpen after location N-1 level 9 (prefs
  // flag). Event 0x14 marks the next location owned in the EXE; this port uses the same prefs gate.
  ctx_.log.write("[rachel] OnBuyRetreatButtunClick unlock-only (cost_locations not required for levelOpen)");
}

// 0x476800. Creates CanlLevelScreen, shows the loading screen, and queues the pre-level dialog. A location intro comic
// (0x476c30) plays for a later retreat the first time it is opened; Bamboo Island is location 0 and skips that.
void GameController::startLevel(int, int) {
  handedOff_ = false;
  if (!levelScreen_) {
    levelScreen_ = std::make_unique<SceneScreen>(ctx_, "CanlLevelScreen");
    ctx_.log.write("[rachel] screen CanlLevelScreen");
  }
  if (resumeSnapshot_) {
    resumeSnapshot_ = false;
    handedOff_ = true;
    beginSpa(true);
    if (spa_) saveContinue();
    return;
  }
  const int loc = numberAfter(location_, 9), lvl = numberAfter(level_, 6);
  if (loc > 0 && loc <= 4 && lvl == 0) {
    sdk::UserStore* users = ctx_.users.get();
    const std::string playedKey = location_ + "_is_played";
    const bool played = users && std::atoi(users->pref(playedKey, "0").c_str()) != 0;
    if (!played) {
      putPref(playedKey, "1");
      showLocationComic(loc);
      return;
    }
  }
  swapTo(sceneScreen(loading_, "CanlLoadingScreen", "scenes/loading/loading.sxm"));
  openPreLevel();
}

void GameController::showLocationComic(int location) {
  const char* path = (location >= 1 && location <= 4) ? kLocationComics[location] : nullptr;
  if (!path) {
    continueAfterLocationComic();
    return;
  }
  ctx_.log.write(std::string("[rachel] location comic ") + path);
  auto next = std::make_unique<SceneScreen>(ctx_, "CanlComicsScreen");
  next->load(path);
  replace(comics_, std::move(next));
}

void GameController::continueAfterLocationComic() {
  handedOff_ = false;
  swapTo(sceneScreen(loading_, "CanlLoadingScreen", "scenes/loading/loading.sxm"));
  openPreLevel();
}

void GameController::openPreLevel() {
  if (!ctx_.host) return;
  ctx_.host->runString(
      "table.insert(gCommandQueue, function() DoModal('scripts/pre_level_dialog.lua') end)");
}

// InitPreLevelWindow (the dialog calls it after MakeDialog). Titles are pre_level_N_title / level_N_main_text with
// N = location * 10 + level + 1. The goal sentences are the string table with the config's numbers.
void GameController::initPreLevelWindow() {
  const int loc = numberAfter(location_, 9), lvl = numberAfter(level_, 6);
  const int n = loc * 10 + lvl + 1;
  const LevelGoals goals = goalsOf(loc, lvl);
  const auto fill = [&](const std::string& key, const std::string& arg) {
    return ctx_.strings.sdkLookup(key, arg.empty() ? std::vector<std::string>{} : std::vector<std::string>{arg});
  };
  const std::string title = fill("pre_level_" + std::to_string(n) + "_title", "");
  const std::string body = fill("level_" + std::to_string(n) + "_main_text", "");
  const std::string clients = fill("pr_level_client_goal", std::to_string(goals.clients));
  const std::string karma = fill("pr_level_karma_goal", std::to_string(goals.karma));
  const std::string guruClients = fill("pr_level_client_guru", std::to_string(goals.guruClients));
  const std::string guruKarma = fill("pr_level_karma_guru", std::to_string(goals.guruKarma));
  setLabel(ctx_, "level_num", title);
  setLabel(ctx_, "main_text", body);
  setLabel(ctx_, "goal_client_text", clients);
  setLabel(ctx_, "goal_karma_text", karma);
  setLabel(ctx_, "guru_client_text", guruClients);
  setLabel(ctx_, "guru_karma_text", guruKarma);
  ctx_.log.write("[rachel] prelevel " + title + " | " + clients + " | " + karma);
}

// OnStartLevel (0x477e20). The dialog has already closed itself. One handoff, then the level scene and the clock.
// A second press does not start again. Returning to the map is Win / OnExit (event 4), not this callback.
void GameController::onStartLevel() {
  if (handedOff_) return;
  handedOff_ = true;
  ctx_.log.write("[rachel] handoff " + location_ + " " + level_);
  beginSpa(false);
  if (spa_) saveContinue();
}

void GameController::beginSpa(bool resume) {
  if (!configRead_) goalsOf(numberAfter(location_, 9), numberAfter(level_, 6));
  auto screen = std::make_unique<LevelScreen>(ctx_);
  if (!screen->open(configXml_, location_, level_, now_, resume)) {
    ctx_.log.write("[rachel] level did not start");
    return;
  }
  if (levelScreen_) retired_.push_back(std::move(levelScreen_));
  spa_ = screen.get();
  levelScreen_ = std::move(screen);
  swapTo(spa_);
}

void GameController::onRetry() {
  if (spa_) spa_->retry();
  else ctx_.log.write("[rachel] OnRetry ignored");
}

void GameController::onGongDown() {
  if (spa_) spa_->onGongDown();
  else ctx_.log.write("[rachel] OnGongDown ignored");
}

void GameController::onDownClosedTimer() {
  if (spa_) spa_->onDownClosedTimer();
  else ctx_.log.write("[rachel] DownClosedTimer ignored");
}

void GameController::onClickBuildTab() {
  if (spa_) spa_->onClickBuildTab();
  else ctx_.log.write("[rachel] OnClickBildTab ignored");
}

void GameController::onStationButtonDown(const std::string& type) {
  if (spa_) spa_->onStationButtonDown(type);
  else ctx_.log.write("[rachel] OnStationButtonDown ignored");
}

void GameController::onDownPlatformButton() {
  if (spa_) spa_->onDownPlatformButton();
  else ctx_.log.write("[rachel] OnDownPlatformButton ignored");
}

void GameController::onUpPlatformButton() {
  if (spa_) spa_->onUpPlatformButton();
  else ctx_.log.write("[rachel] OnUpPlatformButton ignored");
}

void GameController::onClickImproveTab() {
  if (spa_) spa_->onClickImproveTab();
  else ctx_.log.write("[rachel] OnClickImproveTab ignored");
}

void GameController::onClickHireTab() {
  if (spa_) spa_->onClickHireTab();
  else ctx_.log.write("[rachel] OnClickHireTab ignored");
}

void GameController::onHireWorkmanDown() {
  if (spa_) spa_->onHireWorkmanDown();
  else ctx_.log.write("[rachel] OnHireWorkmanDown ignored");
}

void GameController::onHireAssistantDown() {
  if (spa_) spa_->onHireAssistantDown();
  else ctx_.log.write("[rachel] OnHireAssistantDown ignored");
}

void GameController::onRushSeat() {
  if (spa_) spa_->rushSeat();
  else ctx_.log.write("[rachel] OnRushSeat ignored");
}

void GameController::onPlaceButtonDown(const std::string& placeId) {
  if (spa_) spa_->onPlaceButtonDown(placeId);
}

void GameController::onFixButtonDown() {
  if (spa_) spa_->onFixButtonDown();
}

void GameController::onCleanButtonDown() {
  if (spa_) spa_->onCleanButtonDown();
}

void GameController::onFurnitureChair(const std::string& id, const std::string& tier) {
  if (spa_) spa_->onFurnitureChair(id, tier);
}

void GameController::onFurnitureTable(const std::string& id, const std::string& tier) {
  if (spa_) spa_->onFurnitureTable(id, tier);
}

void GameController::onDrinkDown(const std::string& deviceId) {
  if (spa_) spa_->onDrinkDown(deviceId);
  else ctx_.log.write("[rachel] OnDrinkDown ignored");
}

void GameController::onClickDrinkDevice(DrinkKind kind) {
  if (spa_) spa_->onClickDrinkDevice(kind);
  else ctx_.log.write("[rachel] OnClickDrinkDevice ignored");
}

void GameController::onEndWorkDrink(DrinkKind kind) {
  if (spa_) spa_->onEndWorkDrink(kind);
  else ctx_.log.write("[rachel] OnEndWorkDrink ignored");
}

void GameController::onCushionClick(const std::string& seatId) {
  if (spa_) spa_->onCushionClick(seatId);
  else ctx_.log.write("[rachel] OnCushionClick ignored");
}

void GameController::onSkipNirvana() {
  if (spa_) spa_->onSkipNirvana();
  else ctx_.log.write("[rachel] OnSkipNirvana ignored");
}

void GameController::onToNirvanaRoom() {
  if (spa_) spa_->onToNirvanaRoom();
  else ctx_.log.write("[rachel] OnToNirvanaRoom ignored");
}

void GameController::onExitFromNirvana() {
  if (spa_) spa_->onExitFromNirvana();
  else ctx_.log.write("[rachel] OnExitFromNirvana ignored");
}

void GameController::onCrystalClick() {
  if (spa_) spa_->onCrystalClickCenter();
  else ctx_.log.write("[rachel] OnCrystalClick ignored");
}

void GameController::onWin() {
  if (state_ != 7) {
    ctx_.log.write("[rachel] Win ignored");
    return;
  }
  if (spa_) spa_->commitRetreat();
  if (spa_) spa_->discardSnapshot();
  const int loc = numberAfter(location_, 9), lvl = numberAfter(level_, 6);
  const int karma = spa_ ? spa_->karma() : 0;
  const std::string flag = location_ + level_;
  const bool already = levelDone(loc, lvl);
  putPref(flag, "1");
  putPref("last_score", std::to_string(karma));
  // Crowns may improve on replay (ordinary→Silver/Gold, Silver→Gold). Same-or-worse tiers must not
  // re-grant the award or re-log the offline hiscore (R10 / R21).
  const GuruAward earned = spa_ ? spa_->guruAward() : GuruAward{};
  GuruTier stored = GuruTier::None;
  if (sdk::UserStore* users = ctx_.users.get()) stored = parseGuruTier(users->pref("guru_" + flag));
  std::string crown;
  if (earned.tier != GuruTier::None) {
    crown = earned.name + " +" + std::to_string(earned.count);
  }
  const bool improved = guruTierBetter(earned.tier, stored);
  if (improved) {
    saveGuru(flag, crown);
    if (already) {
      ctx_.log.write("[rachel] crown upgrade " + flag + " → " + crown);
    }
  }
  if (!already) {
    if (sdk::UserStore* users = ctx_.users.get()) users->logScore(static_cast<double>(karma), flag, crown);
    ctx_.log.write("[rachel] hiscore offline " + std::to_string(karma) + " " + flag);
  } else if (!improved) {
    ctx_.log.write("[rachel] replay win " + flag + " (no award re-count)");
  }
  ctx_.log.write("[rachel] saved " + flag);
  // Final day: FUN_00478e40 writes endornot=2, then event 0xc → scene_08 (only once).
  if (loc == 4 && lvl == 9 && !campaignEnded()) {
    putPref("endornot", "2");
    ctx_.log.write("[rachel] campaign complete endornot=2");
    postEvent(0xc);
    return;
  }
  postEvent(4);
}

void GameController::onExitLevel() {
  if (state_ != 7) {
    ctx_.log.write("[rachel] OnExit ignored");
    return;
  }
  if (spa_) spa_->discardSnapshot();
  postEvent(4);
}

std::string GameController::levelSummary() const { return spa_ ? spa_->summary() : std::string(); }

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
// Ending comic (loc 4, level != 0) → final screen (0x12). Location intro (loc != 0, level 0) → start that day.
void GameController::onSkipComics() {
  script::soundEvent(ctx_, "stop_sfx");
  script::soundEvent(ctx_, "button_click");
  const int lvl = numberAfter(level_, 6), loc = numberAfter(location_, 9);
  if (loc == 4 && lvl != 0) postEvent(0x12);
  else if (loc != 0 && lvl == 0) continueAfterLocationComic();
  else postEvent(0xd);
}

// OnCloseFinalScreen (0x477e20): 0 → map (event 4), 1 → main menu (event 0xa).
void GameController::onCloseFinalScreen(int choice) {
  if (state_ != 0xe) {
    ctx_.log.write("[rachel] OnCloseFinalScreen ignored");
    return;
  }
  ctx_.log.write("[rachel] OnCloseFinalScreen " + std::to_string(choice));
  if (choice == 0) postEvent(4);
  else if (choice == 1) postEvent(0xa);
  else ctx_.log.write("[rachel] OnCloseFinalScreen bad choice");
}

}  // namespace choco::games::rachel
