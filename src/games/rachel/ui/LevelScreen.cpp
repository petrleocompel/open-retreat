#include "games/rachel/ui/LevelScreen.h"

#include <algorithm>
#include <cctype>
#include <cmath>
#include <cstdio>
#include <cstdlib>
#include <optional>
#include <string_view>

#include "games/rachel/RachelWorld.h"
#include "script/ScriptContext.h"
#include "script/ScriptHost.h"
#include "sdk/Users.h"
#include "ui/Window.h"
#include "ui/widgets/Widgets.h"

namespace choco::games::rachel {

namespace {

void reveal(SceneObject& obj) {
  for (SceneObject* p = &obj; p; p = p->parent()) p->visible = true;
}

void paint(Scene& scene, const char* id, const std::string& text) {
  SceneObject* obj = scene.find(id);
  if (!obj) return;
  reveal(*obj);
  scene.setText(*obj, text);
}

void moveTo(SceneObject& obj, gfx::PointF world) {
  const gfx::PointF parent = obj.parent() ? obj.parent()->scenePos() : gfx::PointF{0, 0};
  obj.pos = {world.x - parent.x, world.y - parent.y};
}

// The EXE posts the singular name. The CAD mixer is `bamboo_environments` and the table aliases it.
const char* environmentEvent(const std::string& location) {
  const int n = location.size() > 9 ? std::atoi(location.c_str() + 9) : 0;
  switch (n) {
    case 1: return "tokyo_environment";
    case 2: return "newage_environment";
    case 3: return "asian_environment";
    case 4: return "roman_environment";
    default: return "bamboo_environment";
  }
}

void showQuiet(Scene& scene, SceneObject& obj) {
  const StateDoc* visible = obj.doc().state("visible");
  if (visible && visible->inScript.empty() && visible->inWindowScript.empty()) scene.setState(obj, "visible");
  else obj.visible = true;
}

SceneObject* childOf(SceneObject& parent, std::string_view id) {
  for (const auto& c : parent.children())
    if (c->id() == id) return c.get();
  return nullptr;
}

// Quiet chrome on a TClient so SpaSim keeps click authority (no OnClientClick / dead panel targets).
// Visibility of wish/trauma icons is restored by syncClientChrome; hitTest stays off.
void disarmClientChrome(SceneObject& client) {
  client.hitTest = false;
  for (const auto& c : client.children()) {
    c->hitTest = false;
    if (c->id() == "body") {
      for (const auto& gc : c->children()) gc->hitTest = false;
    } else if (c->id() == "panel") {
      c->hitTest = false;
      for (const auto& gc : c->children()) gc->hitTest = false;
    } else if (c->id() == "visible_buf") {
      c->hitTest = false;
      for (const auto& gc : c->children()) gc->hitTest = false;
    } else if (c->id() == "indicator" || c->id() == "prog0" || c->id() == "contour" ||
               c->id() == "waiting_timer" || c->id() == "purple_timer" || c->id() == "help" || c->id() == "corrupt" ||
               c->id() == "whattodo" || c->id() == "small" || c->id() == "big" || c->id() == "splash" ||
               c->id() == "emotion" || c->id() == "subsystem" || c->id() == "effect_nirvana_icon" ||
               c->id() == "effect_nirvana_icon1") {
      c->hitTest = false;
    }
  }
}

SceneObject* findDescendant(SceneObject& parent, std::string_view id) {
  for (const auto& c : parent.children()) {
    if (c->id() == id) return c.get();
    if (SceneObject* nested = findDescendant(*c, id)) return nested;
  }
  return nullptr;
}

// Map remaining fraction [0,1] onto ct_/ct1_/tg_ frame 0..59 (0 = full ring, 59 = empty).
std::string timerFrameName(const char* prefix, float remain01) {
  const float t = std::clamp(remain01, 0.f, 1.f);
  const int frame = std::clamp(static_cast<int>(std::lround((1.f - t) * 59.f)), 0, 59);
  char buf[16];
  std::snprintf(buf, sizeof buf, "%s%02d", prefix, frame);
  return buf;
}

void setTimerObject(Scene& scene, SceneObject* timer, bool on, const char* prefix, float remain01) {
  if (!timer) return;
  timer->hitTest = false;
  if (!on) {
    if (timer->doc().state("invisible")) scene.setState(*timer, "invisible");
    else timer->visible = false;
    return;
  }
  // Prefer static visible + manual frame so SpaSim remaining time owns the rate (not TFrameAnimator delay).
  if (timer->doc().state("visible")) scene.setState(*timer, "visible");
  else timer->visible = true;
  timer->visible = true;
  if (prefix && prefix[0]) timer->frame = timerFrameName(prefix, remain01);
}

void setProg0(Scene& scene, SceneObject* prog, bool on, bool blink) {
  if (!prog) return;
  prog->hitTest = false;
  if (!on) {
    if (prog->doc().state("invisible")) scene.setState(*prog, "invisible");
    else prog->visible = false;
    return;
  }
  const char* want = blink && prog->doc().state("blink") ? "blink" : "visible";
  if (prog->doc().state(want)) scene.setState(*prog, want);
  else prog->visible = true;
  prog->visible = true;
}

void hideChromeChild(SceneObject* obj) {
  if (!obj) return;
  obj->visible = false;
  obj->hitTest = false;
}

// Map SpaSim sprite kinds onto retail TClientPanel icon objects (still non-interactive).
const char* chromeIconId(const std::string& kind) {
  if (kind == "trauma_easy" || kind == "trauma_hard") return "big";
  if (kind == "wish" || kind == "question") return "whattodo";
  if (kind == "sleep") return "small";
  if (kind == "personal_nirvana") return "effect_nirvana_icon";
  return nullptr;
}

std::string walkBodyState(float dirX, float dirY) {
  const bool down = dirY >= 0;
  const bool right = dirX > 0;
  if (down && right) return "dr";
  if (down) return "dl";
  if (right) return "ur";
  return "ul";
}

std::string stationBodyState(SceneObject& body, const std::string& type, bool trauma) {
  if (type.empty()) return {};
  auto has = [&](const std::string& id) { return body.findState(id) != nullptr; };
  if (trauma) {
    const std::string candidates[] = {"bt_" + type + "place0", "bt_" + type, "wtd_" + type + "place0",
                                      "wtd_" + type};
    for (const std::string& id : candidates)
      if (has(id)) return id;
  }
  std::string lower = type;
  for (char& c : lower) c = static_cast<char>(std::tolower(static_cast<unsigned char>(c)));
  const std::string candidates[] = {"h_" + type + "place0", "in_" + lower + "p0", "in_" + lower + "_place",
                                    type + "place0", std::string("sidet")};
  for (const std::string& id : candidates)
    if (has(id)) return id;
  return {};
}

std::string pickBodyState(SceneObject& body, const SpaSim::SpaWalker& w) {
  auto has = [&](const std::string& id) { return body.findState(id) != nullptr; };
  if (w.walking) {
    const std::string walk = walkBodyState(w.dirX, w.dirY);
    if (has(walk)) return walk;
  }
  if (w.phase == "ready") {
    if (has("normal_ex")) return "normal_ex";
    if (has("normal")) return "normal";
  }
  if (w.phase == "serving" || (w.phase == "ready" && !w.station.empty())) {
    if (const std::string sit = stationBodyState(body, w.station, w.trauma); !sit.empty()) return sit;
  }
  if (w.trauma) {
    if (const std::string bad = stationBodyState(body, w.station.empty() ? "R1" : w.station, true); !bad.empty())
      return bad;
  }
  if (has("normal_w")) return "normal_w";
  if (has("normal")) return "normal";
  return {};
}

}  // namespace

LevelScreen::LevelScreen(script::ScriptContext& ctx) : SceneScreen(ctx, "CanlLevelScreen") {}

LevelScreen::~LevelScreen() {
  if (sim_ && sim_->resumable() && !snapshotCleared_) persist(true);
  if (RachelWorld* w = worldOf(ctx_)) {
    if (guiId_) w->unregisterScene(guiId_);
    if (nirId_) w->unregisterScene(nirId_);
  }
}

bool LevelScreen::open(const std::string& configXml, const std::string& location, const std::string& level, double nowMs,
                       bool resume) {
  location_ = location;
  level_ = level;
  plan_ = readSpaLevel(configXml, location, level);
  if (!plan_.found) {
    log("[rachel] level " + location + " " + level + " is not in configs/config.xml");
    return false;
  }
  if (std::optional<std::string> zone = ctx_.fs.readText(plan_.zoneFile)) {
    const ZoneLayout layout = readZoneLayout(*zone);
    plan_.waiting = layout.waiting;
    plan_.door = layout.door;
    plan_.exitPoint = layout.exitPoint;
    plan_.hasDoor = layout.hasDoor;
    plan_.hasExit = layout.hasExit;
    plan_.workmen = layout.workmen;
  } else {
    log("[rachel] level zones missing: " + plan_.zoneFile);
  }

  if (!ctx_.fs.exists(plan_.scenePath)) {
    log("[rachel] level scene missing: " + plan_.scenePath);
    return false;
  }
  if (!load(plan_.scenePath)) return false;
  if (scene()) scene()->start(nowMs);

  if (ctx_.fs.exists(plan_.guiPath)) {
    gui_ = std::make_unique<Scene>(*this, ctx_.wm.textures(), ctx_.wm.textSystem());
    std::string error;
    if (!gui_->load(ctx_.fs, plan_.guiPath, error)) {
      log("[rachel] level gui failed: " + plan_.guiPath);
      gui_.reset();
    } else {
      if (RachelWorld* w = worldOf(ctx_)) guiId_ = w->registerScene(*gui_);
      gui_->setId(guiId_);
      gui_->start(nowMs);
    }
  } else {
    log("[rachel] level gui missing: " + plan_.guiPath);
  }

  const std::string roomFile = nirvanaRoomRel(location, level);
  if (std::optional<std::string> room = ctx_.fs.readText(roomFile)) {
    plan_.nirvanaSeats = readNirvanaRoom(*room);
    log("[rachel] nirvana_room file=" + roomFile + " seats=" + std::to_string(plan_.nirvanaSeats.size()));
  } else {
    log("[rachel] nirvana_room missing " + roomFile);
  }

  if (Scene* level = scene()) {
    if (SceneObject* gong = level->find("gong")) {
      const gfx::PointF at = gong->scenePos();
      plan_.gongX = at.x;
      plan_.gongY = at.y;
      plan_.hasGong = true;
    }
  }
  sim_ = std::make_unique<SpaSim>(
      plan_, [this](const std::string& line) { log(line); },
      [this](const std::string& name) { playSound(name); },
      [this](const SpaStation& s) { revealStation(s); },
      [this](int cell, float, float) { revealPlatform(cell); }, &ctx_.rng);
  particles_ = std::make_unique<ParticleRuntime>(ctx_);
  registerPlatforms();
  loadOrSeedRetreat();
  showStations();
  // Nirvana room scene is large; load on first OnToNirvanaRoom so spa timing stays D2-stable.

  std::string stations;
  for (const SpaStation& s : sim_->plan().stations) {
    if (!stations.empty()) stations += ",";
    stations += s.type + "@" + std::to_string(s.cell);
  }
  char day[32];
  std::snprintf(day, sizeof day, "%.0f", plan_.daySeconds);
  log("[rachel] play " + location + " " + level + " day=" + day + " clients=" + std::to_string(plan_.clients.size()) +
      " stations=" + stations + " scene=" + plan_.scenePath + " gui=" + plan_.guiPath + " zones=" + plan_.zoneFile);
  log("[rachel] guru thresholds clients=" + std::to_string(plan_.goals.guruClients) +
      " karma=" + std::to_string(plan_.goals.guruKarma) + " silver=" + std::to_string(plan_.goals.guruSilver) +
      " gold=" + std::to_string(plan_.goals.guruGold));
  if (resume && tryRestore()) {
    armSnapshot(nowMs);
  } else {
    if (resume) log("[rachel] OnBeginLevelFromPrefs missed; fresh start");
    // Start, and a snapshot that does not match this level, begin a new day. Continue will not resume the old one.
    forgetSnapshotForNewDay();
    sim_->start();
    armSnapshot(nowMs);
  }
  refreshHud();
  if (gui_) {
    const int levelNumber = (level.size() > 6 ? std::atoi(level.c_str() + 6) : 0) + 1;
    const std::string title = (plan_.goals.place.empty() ? location : plan_.goals.place) + " " + std::to_string(levelNumber);
    paint(*gui_, "level_value", title);
  }
  // One location bed on the music channel. The mode for the current nirvana percent is posted next and
  // replaces it (they share the channel). Retry leaves both alone; the map stops the channel.
  const char* bed = environmentEvent(location);
  log(std::string("[rachel] music ") + bed);
  playSound(bed);
  if (sim_) sim_->syncMusic();
  return true;
}

void LevelScreen::registerPlatforms() {
  Scene* level = scene();
  if (!level || !sim_) return;
  for (int cell = 0; cell < 16; ++cell) {
    SceneObject* platform = level->find("platform" + std::to_string(cell));
    if (!platform) break;
    const gfx::PointF at = platform->scenePos();
    sim_->registerPlatformCell(cell, at.x, at.y);
  }
}

void LevelScreen::revealStation(const SpaStation& s) {
  Scene* level = scene();
  if (!level) return;
  SceneObject* platform = level->find("platform" + std::to_string(s.cell));
  SceneObject* station = level->find(s.type);
  if (!platform || !station) {
    log("[rachel] station " + s.type + " has no platform" + std::to_string(s.cell));
    return;
  }
  const gfx::PointF at = platform->scenePos();
  moveTo(*station, at);
  showQuiet(*level, *station);
  if (const StateDoc* normal = station->doc().state("normal"))
    if (normal->attrs.has("f")) station->frame = normal->attrs.get("f");
  if (SceneObject* parts = level->find(s.type + "objects")) showQuiet(*level, *parts);
  if (sim_) sim_->placeStation(s.type, at.x, at.y);
}

void LevelScreen::revealPlatform(int cell) {
  Scene* level = scene();
  if (!level) return;
  if (SceneObject* platform = level->find("platform" + std::to_string(cell))) {
    showQuiet(*level, *platform);
    if (platform->doc().state("builded")) level->setState(*platform, "builded");
    else if (platform->doc().state("normal")) level->setState(*platform, "normal");
  }
}

void LevelScreen::showStations() {
  if (!sim_) return;
  for (const SpaStation& s : sim_->plan().stations) {
    if (!s.ready) continue;
    revealStation(s);
  }
}

void LevelScreen::noteSprite() {
  if (spriteNoted_ || !sim_) return;
  const std::vector<SpaSim::SpaWalker> walkers = sim_->walkers();
  if (walkers.empty()) return;
  spriteNoted_ = true;
  const SpaSim::SpaWalker& w = walkers.front();
  // Housewife art is g_*; F1 logged hippie h_* by mistake. R12 drives real TBody packs from states_table.
  log("[rachel] tclient client " + std::to_string(w.index) + " archetype=" +
      (w.archetype.empty() ? std::string("?") : w.archetype));
}

void LevelScreen::syncClientChrome(SceneObject& client, int index, const std::string& kind, bool sittingSidet) {
  Scene* level = scene();
  if (!level) return;
  SceneObject* panel = childOf(client, "panel");
  if (!panel) return;

  // Icons only — waiting_timer / prog0 / purple_timer are driven by syncClientTimers (R18).
  const char* iconIds[] = {"whattodo", "big", "small", "corrupt", "indicator", "effect_nirvana_icon", "help",
                           "splash"};
  for (const char* id : iconIds) hideChromeChild(childOf(*panel, id));
  // Contour / emotion stay quiet; panel itself carries sit offset + icon children.
  hideChromeChild(childOf(client, "contour"));
  hideChromeChild(childOf(client, "emotion"));
  hideChromeChild(childOf(client, "subsystem"));

  const std::string wantPanel = sittingSidet ? "sidet" : (kind.empty() ? "invisible" : "visible");
  if (panel->stateId() != wantPanel && panel->doc().state(wantPanel)) level->setState(*panel, wantPanel);
  // sidet/visible states may omit v=; force visibility from the chrome kind we want.
  panel->visible = wantPanel != "invisible";
  panel->hitTest = false;

  if (kind.empty()) {
    if (static_cast<std::size_t>(index) < clientChromeKinds_.size()) clientChromeKinds_[static_cast<std::size_t>(index)].clear();
    return;
  }

  const char* iconId = chromeIconId(kind);
  SceneObject* icon = iconId ? childOf(*panel, iconId) : nullptr;
  if (!icon) {
    if (static_cast<std::size_t>(index) < clientChromeKinds_.size()) clientChromeKinds_[static_cast<std::size_t>(index)] = kind;
    return;
  }

  const bool kindChanged =
      static_cast<std::size_t>(index) >= clientChromeKinds_.size() ||
      clientChromeKinds_[static_cast<std::size_t>(index)] != kind;
  if (kindChanged) {
    // Retail icons chain visible → visible1 → visible2; force the entry state once per kind.
    if (icon->doc().state("visible")) level->setState(*icon, "visible");
    else if (icon->doc().state("show")) level->setState(*icon, "show");
    else {
      icon->visible = true;
    }
    if (static_cast<std::size_t>(index) < clientChromeKinds_.size())
      clientChromeKinds_[static_cast<std::size_t>(index)] = kind;
    char buf[128];
    std::snprintf(buf, sizeof buf, "[rachel] tclient chrome client %d kind=%s icon=%s", index, kind.c_str(),
                  iconId ? iconId : "?");
    log(buf);
  } else if (!icon->visible) {
    icon->visible = true;
  }
  icon->hitTest = false;
}

void LevelScreen::syncClientTimers(SceneObject& client, int index, const SpaSim::SpaWalker& w) {
  Scene* level = scene();
  if (!level) return;
  SceneObject* panel = childOf(client, "panel");
  SceneObject* buf = panel ? childOf(*panel, "visible_buf") : nullptr;
  SceneObject* waiting = buf ? childOf(*buf, "waiting_timer") : findDescendant(client, "waiting_timer");
  SceneObject* prog = buf ? childOf(*buf, "prog0") : findDescendant(client, "prog0");
  SceneObject* purple = panel ? childOf(*panel, "purple_timer") : findDescendant(client, "purple_timer");
  if (buf) {
    buf->visible = true;
    buf->hitTest = false;
  }

  const std::string& mode = w.timerMode;
  const bool waitOrServe = mode == "wait" || mode == "serve";
  const bool ready = mode == "ready";
  setTimerObject(*level, waiting, waitOrServe, "ct1_", w.timerProgress);
  setTimerObject(*level, purple, ready, "tg_", w.timerProgress);
  // prog0 marks an active wait/serve ring while the client is planted; blink while Ready for gong.
  setProg0(*level, prog, waitOrServe || ready, ready);

  if (static_cast<std::size_t>(index) >= clientTimerModes_.size()) return;
  const int frame = (waitOrServe || ready)
                        ? std::clamp(static_cast<int>(std::lround((1.f - std::clamp(w.timerProgress, 0.f, 1.f)) * 59.f)),
                                     0, 59)
                        : -1;
  const bool modeChanged = clientTimerModes_[static_cast<std::size_t>(index)] != mode;
  const int prevFrame = clientTimerFrames_[static_cast<std::size_t>(index)];
  // Log mode changes and ~10% steps so acceptance can prove motion without spamming every tick.
  const bool stepped = frame >= 0 && (prevFrame < 0 || std::abs(frame - prevFrame) >= 6);
  if (modeChanged || stepped) {
    char bufLog[160];
    if (mode.empty()) {
      std::snprintf(bufLog, sizeof bufLog, "[rachel] tclient timer client %d mode=clear", index);
    } else {
      std::snprintf(bufLog, sizeof bufLog, "[rachel] tclient timer client %d mode=%s remain=%.2f frame=%d", index,
                    mode.c_str(), w.timerProgress, frame);
    }
    log(bufLog);
    clientTimerModes_[static_cast<std::size_t>(index)] = mode;
    clientTimerFrames_[static_cast<std::size_t>(index)] = frame;
  }
}

void LevelScreen::syncClients() {
  Scene* level = scene();
  if (!level || !sim_) return;
  if (!clientsArmed_) {
    clientsArmed_ = true;
    clientArchetypes_.clear();
    clientChromeKinds_.clear();
    clientTimerModes_.clear();
    clientTimerFrames_.clear();
    for (int i = 0;; ++i) {
      SceneObject* client = level->find("client" + std::to_string(i));
      if (!client) break;
      client->visible = false;
      client->alpha = 1;
      disarmClientChrome(*client);
      clientArchetypes_.push_back({});
      clientChromeKinds_.push_back({});
      clientTimerModes_.push_back({});
      clientTimerFrames_.push_back(-1);
    }
  }
  std::vector<std::string> spriteKind(clientArchetypes_.size());
  for (const SpaSim::ClientSprite& sp : sim_->sprites()) {
    if (sp.index >= 0 && static_cast<std::size_t>(sp.index) < spriteKind.size())
      spriteKind[static_cast<std::size_t>(sp.index)] = sp.kind;
  }
  std::vector<char> seen(clientArchetypes_.size(), 0);
  for (const SpaSim::SpaWalker& w : sim_->walkers()) {
    if (w.index < 0 || static_cast<std::size_t>(w.index) >= clientArchetypes_.size()) continue;
    SceneObject* client = level->find("client" + std::to_string(w.index));
    if (!client) continue;
    seen[static_cast<std::size_t>(w.index)] = 1;
    SceneObject* body = childOf(*client, "body");
    const std::string& arch = w.archetype.empty() ? std::string("housewife") : w.archetype;
    if (body && clientArchetypes_[static_cast<std::size_t>(w.index)] != arch) {
      if (const std::vector<StateDoc>* pack = level->stateTable(arch)) {
        body->replaceStates(*pack);
        clientArchetypes_[static_cast<std::size_t>(w.index)] = arch;
        log("[rachel] tclient body client " + std::to_string(w.index) + " pack=" + arch +
            " states=" + std::to_string(pack->size()));
      } else {
        log("[rachel] tclient missing states_table pack '" + arch + "'");
        clientArchetypes_[static_cast<std::size_t>(w.index)] = arch;
      }
    }
    moveTo(*client, {w.x, w.y});
    client->visible = true;
    client->alpha = 1;
    disarmClientChrome(*client);
    bool sittingSidet = false;
    if (body) {
      body->visible = true;
      body->alpha = 1;
      body->hitTest = false;
      const std::string want = pickBodyState(*body, w);
      if (!want.empty()) {
        const std::string& cur = body->stateId();
        const bool inFamily =
            cur == want ||
            (want == "normal_ex" && cur.rfind("normal_ex", 0) == 0) ||
            (want == "normal_w" && (cur.rfind("normal_w", 0) == 0 || cur.rfind("emotions_", 0) == 0)) ||
            (want == "in_r4p0" && (cur == "pre_in_r4" || cur == "pre_in_r4_1" || cur.rfind("in_r4", 0) == 0)) ||
            (want == "sidet" && (cur == "sidet" || cur.rfind("sidet_", 0) == 0 || cur.rfind("emotion_", 0) == 0));
        if (!inFamily) {
          if (level->setState(*body, want)) {
            char buf[160];
            std::snprintf(buf, sizeof buf, "[rachel] tclient client %d phase=%s body=%s%s%s", w.index, w.phase.c_str(),
                          want.c_str(), w.station.empty() ? "" : " station=",
                          w.station.empty() ? "" : w.station.c_str());
            log(buf);
          }
        }
        const std::string& after = body->stateId();
        sittingSidet = (w.phase == "serving" || w.phase == "ready") &&
                       (after == "sidet" || after.rfind("sidet_", 0) == 0 || want == "sidet");
      }
    }
    syncClientChrome(*client, w.index, spriteKind[static_cast<std::size_t>(w.index)], sittingSidet);
    syncClientTimers(*client, w.index, w);
  }
  for (std::size_t i = 0; i < seen.size(); ++i) {
    if (seen[i]) continue;
    if (SceneObject* client = level->find("client" + std::to_string(i))) {
      client->visible = false;
      if (i < clientTimerModes_.size() && !clientTimerModes_[i].empty()) {
        SpaSim::SpaWalker cleared;
        cleared.index = static_cast<int>(i);
        syncClientTimers(*client, static_cast<int>(i), cleared);
      }
    }
    if (i < clientChromeKinds_.size()) clientChromeKinds_[i].clear();
  }
}

void LevelScreen::drawClients(gfx::Renderer& r, gfx::PointF origin, float alpha) const {
  Scene* level = scene();
  if (!level || !sim_ || alpha <= 0) return;
  // Prefer TClientPanel icons (R16). Colored dots remain only when the matching icon object is missing.
  for (const SpaSim::ClientSprite& sp : sim_->sprites()) {
    if (chromeIconId(sp.kind)) {
      SceneObject* client = level->find("client" + std::to_string(sp.index));
      SceneObject* panel = client ? childOf(*client, "panel") : nullptr;
      SceneObject* icon = panel ? childOf(*panel, chromeIconId(sp.kind)) : nullptr;
      if (icon) continue;  // scene chrome draws the marker
    }
    const gfx::PointF at{origin.x + sp.x, origin.y + sp.y};
    gfx::ColorF color{0.95f, 0.85f, 0.2f, alpha};
    if (sp.kind == "trauma_easy") color = {0.95f, 0.55f, 0.15f, alpha};
    else if (sp.kind == "trauma_hard") color = {0.9f, 0.15f, 0.15f, alpha};
    else if (sp.kind == "question") color = {0.4f, 0.7f, 1.f, alpha};
    else if (sp.kind == "sleep") color = {0.55f, 0.55f, 0.85f, alpha};
    else if (sp.kind == "personal_nirvana") color = {0.7f, 0.35f, 0.9f, alpha};
    else if (sp.kind == "wish") color = {0.25f, 0.85f, 0.95f, alpha};
    r.fillRect({at.x - 5, at.y - 5, 10, 10}, color, gfx::Blend::Normal);
  }
}

void LevelScreen::refreshHud() {
  if (!sim_ || !gui_) return;
  const std::string karma = std::to_string(sim_->karma());
  paint(*gui_, "manna_value", karma);
  paint(*gui_, "karma_goaltext", karma + "/" + std::to_string(plan_.goals.karma));
  paint(*gui_, "client_goaltext", std::to_string(sim_->nirvana()) + "/" + std::to_string(plan_.goals.clients));
  // Retail HUD: goal_char silhouette + goal_cliet_text_x ("x") + goal_cliet_text near MENU.
  // Scene default txt="88" left a literal ×88 in Bamboo/Tokyo; bind remaining client-nirvana goal.
  const int left = std::max(0, plan_.goals.clients - sim_->nirvana());
  paint(*gui_, "goal_cliet_text", std::to_string(left));
  if (SceneObject* mark = gui_->find("goal_cliet_text_x")) reveal(*mark);
  if (SceneObject* icon = gui_->find("goal_char")) reveal(*icon);
  if (left != goalClientsLeft_) {
    goalClientsLeft_ = left;
    log("[rachel] goal_cliet " + std::to_string(left));
  }
}

void LevelScreen::retry() {
  if (!sim_) return;
  // SpaSim only resets after a resolved day (fail/win). Mid-day OnRetry is ignored — leave particles alone.
  if (sim_->end() == SpaEnd::None) return;
  wantDialog_ = false;
  dialogFilled_ = false;
  spriteNoted_ = false;
  clientsArmed_ = false;
  clientArchetypes_.clear();
  clientChromeKinds_.clear();
  clientTimerModes_.clear();
  clientTimerFrames_.clear();
  goalClientsLeft_ = -1;
  award_ = {};
  snapshotCleared_ = false;
  clearParticles();
  sim_->retry();
  if (Scene* level = scene()) {
    for (const SpaStationKind& k : plan_.catalog) {
      if (SceneObject* station = level->find(k.id)) station->visible = false;
      if (SceneObject* parts = level->find(k.id + "objects")) parts->visible = false;
    }
  }
  showStations();
  armSnapshot(last_);
  refreshHud();
}

void LevelScreen::stop() {
  wantDialog_ = false;
  clearParticles();
  if (sim_ && sim_->resumable() && !snapshotCleared_) persist(true);
  if (sim_) sim_->stop();
}

void LevelScreen::discardSnapshot() {
  if (sim_ && sim_->end() == SpaEnd::None) return;
  clearSnapshot();
}

void LevelScreen::deactivate() {
  if (sim_ && sim_->resumable() && !snapshotCleared_) persist(true);
  SceneScreen::deactivate();
}

std::string LevelScreen::snapshotRel() const {
  if (!ctx_.users || ctx_.users->current() < 0) return {};
  return spaSnapshotRel(ctx_.users->folder(ctx_.users->current()));
}

bool LevelScreen::eraseSnapshotFile() {
  const std::string rel = snapshotRel();
  if (rel.empty() || !ctx_.users) return false;
  const std::optional<std::string> existing = ctx_.users->readFile(rel);
  if (!existing || existing->empty()) return false;
  if (!ctx_.users->removeFile(rel)) {
    log("[rachel] level snapshot clear failed");
    return false;
  }
  return true;
}

void LevelScreen::clearSnapshot() {
  if (snapshotCleared_) return;
  snapshotCleared_ = true;
  savedKey_.clear();
  if (eraseSnapshotFile()) log("[rachel] level snapshot cleared");
}

void LevelScreen::forgetSnapshotForNewDay() {
  snapshotCleared_ = false;
  savedKey_.clear();
  savedAtMs_ = -1;
  if (eraseSnapshotFile()) log("[rachel] level snapshot cleared");
}

void LevelScreen::armSnapshot(double nowMs) {
  snapshotCleared_ = false;
  savedKey_ = sim_ ? sim_->resumeKey() : std::string();
  savedAtMs_ = nowMs;
}

bool LevelScreen::tryRestore() {
  const std::string rel = snapshotRel();
  if (rel.empty() || !ctx_.users || !sim_) return false;
  const std::optional<std::string> text = ctx_.users->readFile(rel);
  if (!text) return false;
  const std::optional<SpaSnapshot> snap = readSpaSnapshot(*text);
  if (!snap || snap->location != location_ || snap->level != level_) return false;
  return sim_->restore(*snap);
}

void LevelScreen::persist(bool force) {
  if (snapshotCleared_ || !sim_ || !sim_->resumable()) return;
  const std::string key = sim_->resumeKey();
  const bool changed = key != savedKey_;
  const bool due = savedAtMs_ < 0 || last_ - savedAtMs_ >= 2000.0;
  if (!force && !changed && !due) return;
  const std::string rel = snapshotRel();
  if (rel.empty() || !ctx_.users) return;
  const SpaSnapshot snap = sim_->capture(location_, level_);
  if (!ctx_.users->writeFile(rel, writeSpaSnapshot(snap))) {
    log("[rachel] level snapshot failed");
    return;
  }
  savedKey_ = key;
  savedAtMs_ = last_ < 0 ? 0 : last_;
  if (force || changed) {
    char buf[192];
    std::snprintf(buf, sizeof buf, "[rachel] level snapshot saved %s %s karma=%d nirvana=%d t=%.1f clients=%zu",
                  location_.c_str(), level_.c_str(), snap.karma, snap.nirvana, snap.time, snap.clients.size());
    log(buf);
  }
}

int LevelScreen::karma() const { return sim_ ? sim_->karma() : 0; }

std::string LevelScreen::summary() const {
  if (!sim_) return {};
  char buf[120];
  const int parts = particles_ ? particles_->activeCount() : 0;
  std::snprintf(buf, sizeof buf, " karma=%d/%d nirvana=%d/%d particles=%d", sim_->karma(), plan_.goals.karma,
                sim_->nirvana(), plan_.goals.clients, parts);
  return buf;
}

void LevelScreen::syncParticles() {
  if (!sim_ || !particles_) return;
  for (const SpaSim::SpaWalker& w : sim_->walkers()) {
    if (w.soothed) {
      particles_->spawnSoother(w.index, w.x, w.y);
      particles_->followClient(w.index, w.x, w.y);
    }
  }
}

void LevelScreen::clearParticles() {
  if (particles_) particles_->clear();
}

void LevelScreen::syncGongAndFinish() {
  if (!sim_) return;
  if (Scene* level = scene()) {
    if (SceneObject* gong = level->find("gong")) {
      const char* want = sim_->readyCount() > 0 ? "glow" : "check_gong";
      if (gong->stateId() != want && gong->stateId() != "gong") level->setState(*gong, want);
    }
  }
  if (gui_) {
    if (SceneObject* closed = gui_->find("closed")) {
      const int teg = sim_->goalsMet() ? 1 : 0;
      if (closed->t != teg) {
        closed->t = teg;
        if (teg) closed->frame = "finish_1";
        else closed->frame = "t_closed";
      }
    }
  }
}

void LevelScreen::onGongDown() {
  if (sim_) sim_->gong(true);
}

void LevelScreen::onDownClosedTimer() {
  if (sim_) sim_->finish();
}

void LevelScreen::onClickBuildTab() {
  log("[rachel] OnClickBildTab");
}

void LevelScreen::onStationButtonDown(const std::string& type) {
  if (sim_) sim_->selectBuildStation(type);
  else log("[rachel] OnStationButtonDown ignored");
}

void LevelScreen::onDownPlatformButton() {
  if (sim_) sim_->selectBuildPlatform();
  else log("[rachel] OnDownPlatformButton ignored");
}

void LevelScreen::onUpPlatformButton() {
  if (sim_) sim_->cancelBuildSelection();
  else log("[rachel] OnUpPlatformButton ignored");
}

void LevelScreen::onClickImproveTab() {
  if (sim_) sim_->onClickImproveTab();
  else log("[rachel] OnClickImproveTab");
}

void LevelScreen::onClickHireTab() {
  if (sim_) sim_->onClickHireTab();
  else log("[rachel] OnClickHireTab");
}

void LevelScreen::onHireWorkmanDown() {
  if (sim_) sim_->onHireWorkmanDown();
  else log("[rachel] OnHireWorkmanDown");
}

void LevelScreen::onHireAssistantDown() {
  if (sim_) sim_->onHireAssistantDown();
  else log("[rachel] OnHireAssistantDown");
}

void LevelScreen::rushSeat() {
  if (sim_) sim_->rushSeat();
  else log("[rachel] OnRushSeat ignored");
}

void LevelScreen::onPlaceButtonDown(const std::string& placeId) {
  if (sim_) sim_->buySeat(placeId);
}

void LevelScreen::onFixButtonDown() {
  if (sim_) sim_->fixFocusedStation();
}

void LevelScreen::onCleanButtonDown() {
  if (sim_) sim_->cleanFocusedStation();
}

void LevelScreen::onFurnitureChair(const std::string& id, const std::string& tier) {
  if (sim_) sim_->buyFurnitureChair(id, tier);
}

void LevelScreen::onFurnitureTable(const std::string& id, const std::string& tier) {
  if (sim_) sim_->buyFurnitureTable(id, tier);
}

void LevelScreen::revealDrink(DrinkKind kind) {
  Scene* level = scene();
  if (!level) return;
  const char* id = kind == DrinkKind::Water ? "water_device" : kind == DrinkKind::Juice ? "juice_device" : "tea_device";
  if (SceneObject* drink = level->find(id)) {
    drink->visible = true;
    if (drink->doc().state("bilded")) level->setState(*drink, "bilded");
    else if (drink->doc().state("init")) level->setState(*drink, "init");
  }
}

void LevelScreen::onDrinkDown(const std::string& deviceId) {
  if (!sim_) {
    log("[rachel] OnDrinkDown ignored");
    return;
  }
  sim_->onDrinkDown(deviceId);
  if (deviceId.find("juice") != std::string::npos) revealDrink(DrinkKind::Juice);
  else if (deviceId.find("tea") != std::string::npos) revealDrink(DrinkKind::Tea);
  else revealDrink(DrinkKind::Water);
}

void LevelScreen::onClickDrinkDevice(DrinkKind kind) {
  if (sim_) {
    sim_->onClickDrinkDevice(kind);
    revealDrink(kind);
  } else {
    log("[rachel] OnClickDrinkDevice ignored");
  }
}

void LevelScreen::onEndWorkDrink(DrinkKind kind) {
  if (sim_) sim_->onEndWorkDrink(kind);
  else log("[rachel] OnEndWorkDrink ignored");
}

void LevelScreen::loadNirvanaScene(double nowMs) {
  const std::string path = nirvanaSceneRel(location_);
  if (!ctx_.fs.exists(path)) {
    log("[rachel] nirvana scene missing " + path);
    return;
  }
  nir_ = std::make_unique<Scene>(*this, ctx_.wm.textures(), ctx_.wm.textSystem());
  std::string error;
  if (!nir_->load(ctx_.fs, path, error)) {
    log("[rachel] nirvana scene failed: " + path + " " + error);
    nir_.reset();
    return;
  }
  if (RachelWorld* w = worldOf(ctx_)) nirId_ = w->registerScene(*nir_);
  nir_->setId(nirId_);
  nir_->start(nowMs);
  setNirvanaVisible(false);
  syncNirvanaSeats();
  log("[rachel] nirvana scene " + path + " seats=" + std::to_string(plan_.nirvanaSeats.size()));
}

void LevelScreen::setNirvanaVisible(bool on) {
  nirVisible_ = on;
  if (!nir_) return;
  if (SceneObject* bg = nir_->find("bg")) bg->visible = on;
  if (SceneObject* skip = nir_->find("b_skip")) skip->visible = on;
  syncNirvanaSeats();
}

void LevelScreen::syncNirvanaSeats() {
  if (!nir_ || !sim_) return;
  const NirvanaRoomSim* room = sim_->room();
  const std::vector<NirvanaSeat>& seats = plan_.nirvanaSeats;
  for (std::size_t i = 0; i < seats.size(); ++i) {
    SceneObject* seat = nir_->find("seat" + std::to_string(i));
    if (!seat) continue;
    // Room XML cells → scene pixels (isometric-ish mapping used by the cushion overlay).
    seat->pos = {40.f + seats[i].x * 12.f, 20.f + seats[i].y * 10.f};
    seat->visible = nirVisible_;
    const int client = room && i < room->occupancy().size() ? room->occupancy()[i] : -1;
    auto child = [&](const char* id) -> SceneObject* {
      for (const auto& ch : seat->children())
        if (ch && ch->id() == id) return ch.get();
      return nullptr;
    };
    if (SceneObject* over = child("over")) over->visible = nirVisible_ && client >= 0;
    if (SceneObject* glow = child("glow_nb")) glow->visible = nirVisible_ && client >= 0;
    if (SceneObject* hi = child("highlighter"))
      hi->visible = nirVisible_ && room && room->selectedSeat() == static_cast<int>(i);
  }
}

void LevelScreen::onCushionClick(const std::string& seatId) {
  if (!sim_) {
    log("[rachel] OnCushionClick ignored");
    return;
  }
  sim_->onCushionClick(seatId);
  syncNirvanaSeats();
}

void LevelScreen::onSkipNirvana() {
  if (!sim_) {
    log("[rachel] OnSkipNirvana ignored");
    return;
  }
  sim_->onSkipNirvana();
  setNirvanaVisible(false);
  syncNirvanaSeats();
}

void LevelScreen::onToNirvanaRoom() {
  if (!sim_) {
    log("[rachel] OnToNirvanaRoom ignored");
    return;
  }
  if (!nir_) loadNirvanaScene(last_ >= 0 ? last_ : 0);
  sim_->onToNirvanaRoom();
  setNirvanaVisible(true);
  syncNirvanaSeats();
}

void LevelScreen::onExitFromNirvana() {
  if (!sim_) {
    log("[rachel] OnExitFromNirvana ignored");
    return;
  }
  sim_->onExitFromNirvana();
  setNirvanaVisible(false);
  syncNirvanaSeats();
}

void LevelScreen::onCrystalClickCenter() {
  if (!sim_) {
    log("[rachel] OnCrystalClick ignored");
    return;
  }
  if (!sim_->onCrystalClick(sim_->crystalX(), sim_->crystalY()))
    log("[rachel] OnCrystalClick miss");
}

std::string LevelScreen::retreatRel() const {
  if (!ctx_.users || ctx_.users->current() < 0) return {};
  return retreatStateRel(ctx_.users->folder(ctx_.users->current()), location_);
}

void LevelScreen::saveRetreat(const RetreatState& state) {
  const std::string rel = retreatRel();
  if (rel.empty() || !ctx_.users) return;
  if (!ctx_.users->writeFile(rel, writeRetreatState(state))) {
    log("[rachel] retreat save failed");
    return;
  }
  log("[rachel] retreat saved " + location_ + " purse=" + std::to_string(state.purse) +
      " stations=" + std::to_string(state.stations.size()) + " chair=" + std::to_string(state.chairTier) +
      " table=" + std::to_string(state.tableTier));
}

void LevelScreen::commitRetreat() {
  if (!sim_) return;
  saveRetreat(sim_->captureRetreatState(location_));
}

void LevelScreen::loadOrSeedRetreat() {
  if (!sim_) return;
  RetreatState state;
  state.location = location_;
  bool loaded = false;
  const std::string rel = retreatRel();
  if (!rel.empty() && ctx_.users) {
    if (const std::optional<std::string> text = ctx_.users->readFile(rel)) {
      if (std::optional<RetreatState> parsed = readRetreatState(*text)) {
        if (parsed->location.empty() || parsed->location == location_) {
          state = *parsed;
          state.location = location_;
          loaded = true;
        }
      }
    }
  }
  if (!loaded) {
    state.purse = sim_->purse();
    for (int cell : sim_->plan().startPlatforms) state.readyPlatforms.push_back(cell);
    for (const SpaStation& s : sim_->plan().stations) {
      if (s.cell >= 0) {
        bool have = false;
        for (int c : state.readyPlatforms)
          if (c == s.cell) have = true;
        if (!have) state.readyPlatforms.push_back(s.cell);
      }
      RetreatStation rs;
      rs.type = s.type;
      rs.cell = s.cell;
      rs.seats = s.seats;
      rs.wear = s.wear;
      rs.dirty = s.dirty;
      rs.broken = s.broken;
      rs.ready = s.ready;
      rs.placed = s.placed;
      rs.x = s.x;
      rs.y = s.y;
      state.stations.push_back(std::move(rs));
    }
  }
  sim_->applyRetreatState(state);
  sim_->markDayStart();
}

void LevelScreen::update(double nowMs) {
  SceneScreen::update(nowMs);
  if (gui_) gui_->update(nowMs);
  if (nir_ && nirVisible_) {
    nir_->update(nowMs);
    syncNirvanaSeats();
  }
  // nowMs is the engine clock in milliseconds. SpaSim counts seconds, matching arrive_time and day_time.
  const double dtMs = last_ < 0 ? 0 : std::max(0.0, nowMs - last_);
  last_ = nowMs;
  if (sim_ && sim_->playing()) {
    sim_->tick(dtMs / 1000.0);
    refreshHud();
    syncClients();
    syncParticles();
    noteSprite();
    syncGongAndFinish();
  } else if (sim_) {
    // Mid-day Continue / paused restore still needs visible TClient poses.
    syncClients();
  }
  if (particles_ && dtMs > 0) particles_->update(dtMs / 1000.0);
  if (sim_ && sim_->end() != SpaEnd::None) clearSnapshot();
  else if (sim_ && sim_->resumable()) persist(false);
  if (sim_)
    if (const SpaEnd end = sim_->takeEnd(); end != SpaEnd::None) openDialog(end);
  if (wantDialog_) fillDialog();
}

void LevelScreen::draw(gfx::Renderer& r, gfx::PointF origin, float alpha) const {
  SceneScreen::draw(r, origin, alpha);
  drawClients(r, origin, alpha);
  if (particles_) particles_->draw(r, origin, alpha);
  if (gui_) gui_->draw(r, origin, alpha);
  if (nir_ && nirVisible_) nir_->draw(r, origin, alpha);
}

bool LevelScreen::mouseMove(float x, float y) {
  // Active GUI first, then the level scene, then SpaSim hotspots — no double-fire.
  if (nir_ && nirVisible_ && nir_->mouseMove(x, y)) {
    mouseLeave();
    if (gui_) gui_->mouseLeave();
    return true;
  }
  if (gui_ && gui_->mouseMove(x, y)) {
    mouseLeave();
    return true;
  }
  if (SceneScreen::mouseMove(x, y)) {
    if (gui_) gui_->mouseLeave();
    return true;
  }
  if (sim_ && sim_->hotspot(x, y)) {
    mouseLeave();
    if (gui_) gui_->mouseLeave();
    return true;
  }
  return false;
}

bool LevelScreen::mouseDown(float x, float y) {
  if (nir_ && nirVisible_ && nir_->mouseDown(x, y)) return true;
  if (gui_ && gui_->mouseDown(x, y)) return true;
  if (SceneScreen::mouseDown(x, y)) return true;
  if (sim_ && sim_->press(x, y)) return true;
  return false;
}

bool LevelScreen::mouseUp(float x, float y) {
  if (gui_ && gui_->mouseUp(x, y)) return true;
  if (SceneScreen::mouseUp(x, y)) return true;
  return false;
}

void LevelScreen::openDialog(SpaEnd end) {
  dialogScript_ = end == SpaEnd::Win            ? "scripts/result_level_dialog.lua"
                  : end == SpaEnd::FailKarma    ? "scripts/fail_level_dialog_karma.lua"
                                                : "scripts/fail_level_dialog.lua";
  wantDialog_ = true;
  dialogFilled_ = false;
  log("[rachel] result " + dialogScript_);
  if (!ctx_.host) return;
  ctx_.host->runString("table.insert(gCommandQueue, function() DoModal('" + dialogScript_ + "') end)");
}

void LevelScreen::setNumber(const char* name, int value) const {
  if (ui::Window* w = ctx_.wm.findInTopModal(name))
    if (w->hasLabel()) w->setLabel(std::to_string(value));
}

void LevelScreen::setLiteral(const char* name, const std::string& text) const {
  if (ui::Window* w = ctx_.wm.findInTopModal(name))
    if (w->hasLabel()) w->setLabel(text);
}

void LevelScreen::hideInDialog(const char* name) const {
  if (ui::Window* w = ctx_.wm.findInTopModal(name)) w->setShown(false);
}

void LevelScreen::setCrown(const char* image) const {
  ui::Window* w = ctx_.wm.findInTopModal("crown_image");
  if (!w) return;
  w->setShown(true);
  if (auto* bitmap = dynamic_cast<ui::BitmapWindow*>(w)) bitmap->setBitmap(image, 1.0);
}

std::string LevelScreen::awardLabel(GuruTier tier) const {
  const char* key = tier == GuruTier::Gold ? "guru_award_name_g" : "guru_award_name_s";
  const char* fallback = tier == GuruTier::Gold ? "GOLD!" : "SILVER!";
  if (!ctx_.strings.has(key)) return fallback;
  const std::string text = ctx_.strings.sdkLookup(key);
  return text.empty() ? fallback : text;
}

void LevelScreen::fillDialog() {
  if (dialogFilled_ || !sim_) return;
  const ui::ModalWindow* modal = ctx_.wm.topModal();
  if (!modal || modal->scriptPath() != dialogScript_) return;
  setNumber("manna_gained_text", sim_->karma());
  setNumber("client_to_nirvana_text", sim_->nirvana());
  setNumber("time_text", static_cast<int>(std::lround(sim_->time())));
  setNumber("lost_clients_text", sim_->unserved());
  setNumber("need_clients_text", plan_.goals.clients);
  setNumber("earned_karma_text", sim_->karma());
  setNumber("need_karma_text", plan_.goals.karma);
  // These labels are string keys the result script does not resolve. A missing key draws as "#####", which the
  // menu check treats as a failure, so the slice writes the stand-in text itself.
  setLiteral("client_to_nirvana", "Clients to Nirvana");
  setLiteral("nirvana_bonus_text", "0");
  setLiteral("guru_clients", "Guru clients");
  setLiteral("guru_manna", "Guru karma");
  // help5_text_4: the client guru threshold is the silver crown (<silver>), and both thresholds are the gold crown
  // (<gold>). The dialog's own placeholders are "Gold!" and "+75"; a miss must clear them. check_1 sits on the client
  // row and check_2 on the karma row.
  award_ = scoreGuruAward(sim_->nirvana(), sim_->karma(), plan_.goals);
  std::string shown = "none";
  if (award_.tier == GuruTier::None) {
    setLiteral("guru_award_name", "");
    setLiteral("guru_award_count", "");
    for (const char* name : {"check_1", "check_2", "crown_image"}) hideInDialog(name);
  } else {
    award_.name = awardLabel(award_.tier);
    const std::string count = "+" + std::to_string(award_.count);
    setLiteral("guru_award_name", award_.name);
    setLiteral("guru_award_count", count);
    shown = award_.name + " " + count;
    if (award_.tier == GuruTier::Silver) hideInDialog("check_2");
    setCrown(award_.tier == GuruTier::Gold ? "backgrounds/pre_and_post/rs_gold"
                                           : "backgrounds/pre_and_post/rs_silver");
  }
  dialogFilled_ = true;
  log("[rachel] result filled karma=" + std::to_string(sim_->karma()) + " nirvana=" + std::to_string(sim_->nirvana()) +
      " guru=" + shown);
}

}  // namespace choco::games::rachel
