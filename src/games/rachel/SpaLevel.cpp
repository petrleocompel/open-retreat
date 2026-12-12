#include "games/rachel/SpaLevel.h"

#include <algorithm>
#include <cmath>
#include <cstdio>
#include <cstring>
#include <map>

#include "assets/Xml.h"
#include "games/rachel/scene/SceneDoc.h"

namespace choco::games::rachel {

namespace {

std::string secs(double s) {
  char buf[32];
  if (std::abs(s - std::round(s)) < 0.05) std::snprintf(buf, sizeof buf, "%d", static_cast<int>(std::lround(s)));
  else std::snprintf(buf, sizeof buf, "%.1f", s);
  return buf;
}

std::string joinTypes(const std::vector<std::string>& types) {
  std::string out;
  for (const std::string& t : types) {
    if (!out.empty()) out += ",";
    out += t;
  }
  return out;
}

std::vector<std::string> splitTypes(std::string_view text) {
  std::vector<std::string> out;
  std::string cur;
  for (char c : text) {
    if (c == ',' || c == ' ' || c == '\t') {
      if (!cur.empty()) {
        out.push_back(cur);
        cur.clear();
      }
    } else {
      cur += c;
    }
  }
  if (!cur.empty()) out.push_back(cur);
  return out;
}

// A client crosses the floor at this speed. The M4 clicks land on the waiting spot, so the walk does not have to
// finish before those clicks.
constexpr float kWalkPxPerSec = 160.f;
constexpr int kWalkLogPx = 40;

int rounded(float v) { return static_cast<int>(std::lround(v)); }

const pugi::xml_node childNamed(const pugi::xml_node& parent, const char* name) {
  for (pugi::xml_node c = parent.first_child(); c; c = c.next_sibling())
    if (std::strcmp(c.name(), name) == 0) return c;
  return {};
}

int attrInt(const pugi::xml_node& n, const char* attr, int def) { return n.attribute(attr).as_int(def); }

}  // namespace

SpaLevelPlan readSpaLevel(std::string_view xml, std::string_view locationId, std::string_view levelId) {
  SpaLevelPlan out;
  out.goals = readLevelGoals(xml, locationId, levelId);
  out.scenePath = "scenes/locations/" + std::string(locationId) + "/" + std::string(locationId) + ".sxm";
  out.guiPath = "scenes/locations/" + std::string(locationId) + "/" + std::string(locationId) + "gui.sxm";
  assets::Xml doc;
  if (!doc.parse(xml)) return out;

  std::map<std::string, std::pair<int, int>> timing;  // type -> client_time, intake_manna
  const auto readGlobals = [&](const pugi::xml_node& globals) {
    for (pugi::xml_node station = childNamed(globals, "stations").child("station"); station;
         station = station.next_sibling("station")) {
      const std::string id = station.attribute("id").value();
      if (!id.empty()) timing[id] = {attrInt(station, "client_time", 10), attrInt(station, "intake_manna", 0)};
    }
  };
  const auto readLocation = [&](const pugi::xml_node& loc) {
    if (loc.attribute("id").value() != locationId) return;
    out.zoneFile = loc.child("zones").attribute("file").value();
    for (pugi::xml_node station = childNamed(loc, "start_stations").child("station"); station;
         station = station.next_sibling("station")) {
      SpaStation s;
      s.type = station.attribute("type").value();
      s.cell = attrInt(station, "cell", 0);
      const auto it = timing.find(s.type);
      if (it != timing.end()) {
        s.clientTime = it->second.first;
        s.intakeManna = it->second.second;
      }
      if (!s.type.empty()) out.stations.push_back(std::move(s));
    }
    for (pugi::xml_node level = loc.child("levels").child("level"); level; level = level.next_sibling("level")) {
      if (level.attribute("id").value() != levelId) continue;
      out.daySeconds = level.child("day_time").attribute("value").as_double(0);
      for (pugi::xml_node client = level.child("clients").child("client"); client; client = client.next_sibling("client")) {
        SpaClient c;
        c.arrive = client.attribute("arrive_time").as_double(0);
        c.patience = client.child("correct_station").attribute("value").as_double(20);
        c.accepts = splitTypes(client.attribute("station").value());
        out.clients.push_back(std::move(c));
      }
      out.found = true;
      return;
    }
  };

  const auto walk = [&](auto& self, const pugi::xml_node& n) -> void {
    if (std::strcmp(n.name(), "globals") == 0) readGlobals(n);
    if (std::strcmp(n.name(), "location") == 0) readLocation(n);
    for (pugi::xml_node c = n.first_child(); c; c = c.next_sibling()) self(self, c);
  };
  walk(walk, doc.root());
  return out;
}

namespace {

void takePoint(const pugi::xml_node& n, gfx::PointF& into, bool& found) {
  if (found) return;
  const std::vector<double> nums = parseNumbers(n.attribute("pos").value());
  if (nums.size() < 2) return;
  into = {static_cast<float>(nums[0]), static_cast<float>(nums[1])};
  found = true;
}

}  // namespace

ZoneLayout readZoneLayout(std::string_view zoneXml) {
  ZoneLayout out;
  assets::Xml doc;
  if (!doc.parse(zoneXml)) return out;
  const auto walk = [&](auto& self, const pugi::xml_node& n) -> void {
    if (std::strcmp(n.name(), "waiting") == 0) {
      const std::vector<double> nums = parseNumbers(n.attribute("pos").value());
      for (std::size_t i = 0; i + 1 < nums.size(); i += 2)
        out.waiting.push_back({static_cast<float>(nums[i]), static_cast<float>(nums[i + 1])});
    } else if (std::strcmp(n.name(), "door") == 0) {
      takePoint(n, out.door, out.hasDoor);
    } else if (std::strcmp(n.name(), "exit") == 0) {
      takePoint(n, out.exitPoint, out.hasExit);
    }
    for (pugi::xml_node c = n.first_child(); c; c = c.next_sibling()) self(self, c);
  };
  walk(walk, doc.root());
  return out;
}

std::vector<gfx::PointF> readWaitingPoints(std::string_view zoneXml) { return readZoneLayout(zoneXml).waiting; }

SpaSim::SpaSim(SpaLevelPlan plan, std::function<void(const std::string&)> log, std::function<void(const std::string&)> cue)
    : plan_(std::move(plan)), log_(std::move(log)), cue_(std::move(cue)), runs_(plan_.clients.size()),
      occupant_(plan_.stations.size(), -1) {}

void SpaSim::note(const std::string& line) {
  if (log_) log_(line);
}

void SpaSim::cue(const std::string& name) {
  if (cue_) cue_(name);
}

void SpaSim::placeStation(const std::string& type, float x, float y) {
  for (SpaStation& s : plan_.stations) {
    if (s.type != type || s.placed) continue;
    s.x = x;
    s.y = y;
    s.placed = true;
    return;
  }
}

void SpaSim::hud() {
  if (hudKarma_ == karma_ && hudNirvana_ == nirvana_) return;
  hudKarma_ = karma_;
  hudNirvana_ = nirvana_;
  char buf[96];
  std::snprintf(buf, sizeof buf, "[rachel] hud karma=%d/%d nirvana=%d/%d t=%.1f", karma_, plan_.goals.karma, nirvana_,
                plan_.goals.clients, time_);
  note(buf);
}

void SpaSim::start() {
  if (startedOnce_ || stopped_) return;
  startedOnce_ = true;
  playing_ = true;
  time_ = 0;
  note("[rachel] clock started");
  for (const SpaStation& s : plan_.stations) {
    if (!s.placed) continue;
    char buf[80];
    std::snprintf(buf, sizeof buf, "[rachel] station %s at %d,%d", s.type.c_str(), static_cast<int>(std::lround(s.x)),
                  static_cast<int>(std::lround(s.y)));
    note(buf);
  }
  for (std::size_t i = 0; i < plan_.clients.size() && !plan_.waiting.empty(); ++i) {
    const gfx::PointF p = plan_.waiting[std::min(i, plan_.waiting.size() - 1)];
    char buf[80];
    std::snprintf(buf, sizeof buf, "[rachel] client %zu at %d,%d", i, static_cast<int>(std::lround(p.x)),
                  static_cast<int>(std::lround(p.y)));
    note(buf);
  }
  hud();
}

void SpaSim::retry() {
  if (end_ == SpaEnd::None || stopped_) {
    note("[rachel] OnRetry ignored");
    return;
  }
  for (ClientRun& r : runs_) r = {};
  std::fill(occupant_.begin(), occupant_.end(), -1);
  selected_ = -1;
  karma_ = 0;
  nirvana_ = 0;
  time_ = 0;
  end_ = SpaEnd::None;
  endFresh_ = false;
  hudKarma_ = -1;
  hudNirvana_ = -1;
  stopped_ = false;
  startedOnce_ = false;
  playing_ = false;
  note("[rachel] retry");
  start();
}

void SpaSim::stop() {
  if (stopped_) return;
  playing_ = false;
  stopped_ = true;
  note("[rachel] level stopped");
}

void SpaSim::resolve(SpaEnd end) {
  if (end_ != SpaEnd::None || stopped_) return;
  end_ = end;
  endFresh_ = true;
  playing_ = false;
  if (end == SpaEnd::Win) {
    char buf[80];
    std::snprintf(buf, sizeof buf, "[rachel] win karma=%d/%d nirvana=%d/%d", karma_, plan_.goals.karma, nirvana_,
                  plan_.goals.clients);
    note(buf);
  } else {
    char buf[96];
    std::snprintf(buf, sizeof buf, "[rachel] fail %s nirvana=%d/%d karma=%d/%d",
                  end == SpaEnd::FailKarma ? "karma" : "clients", nirvana_, plan_.goals.clients, karma_, plan_.goals.karma);
    note(buf);
  }
  note("[rachel] clock paused");
}

SpaEnd SpaSim::takeEnd() {
  if (!endFresh_) return SpaEnd::None;
  endFresh_ = false;
  return end_;
}

int SpaSim::unserved() const {
  int n = 0;
  for (const ClientRun& r : runs_)
    if (r.phase != Phase::Departed) ++n;
  return n;
}

gfx::PointF SpaSim::waitPoint(std::size_t client) const {
  if (plan_.waiting.empty()) return {};
  return plan_.waiting[std::min(client, plan_.waiting.size() - 1)];
}

gfx::PointF SpaSim::arrivalPoint(std::size_t client) const {
  if (plan_.hasDoor) return plan_.door;
  return waitPoint(client);
}

void SpaSim::logWalkAt(std::size_t client) {
  ClientRun& r = runs_[client];
  const int x = rounded(r.pos.x), y = rounded(r.pos.y);
  if (r.hasLog && r.logX == x && r.logY == y) return;
  r.hasLog = true;
  r.logX = x;
  r.logY = y;
  char buf[80];
  std::snprintf(buf, sizeof buf, "[rachel] walk client %zu at %d,%d", client, x, y);
  note(buf);
}

void SpaSim::beginWalk(std::size_t client, gfx::PointF to) {
  ClientRun& r = runs_[client];
  const float dx = to.x - r.pos.x, dy = to.y - r.pos.y;
  const float dist = std::sqrt(dx * dx + dy * dy);
  r.goal = to;
  if (dist < 1.5f) {
    r.pos = to;
    r.walking = false;
    return;
  }
  r.from = r.pos;
  r.dirX = dx;
  r.dirY = dy;
  r.walking = true;
  r.walkDur = std::max(0.35, static_cast<double>(dist) / static_cast<double>(kWalkPxPerSec));
  r.walkLeft = r.walkDur;
  r.hasLog = true;
  r.logX = rounded(r.pos.x);
  r.logY = rounded(r.pos.y);
  char buf[96];
  std::snprintf(buf, sizeof buf, "[rachel] walk client %zu from %d,%d to %d,%d", client, r.logX, r.logY, rounded(to.x),
                rounded(to.y));
  note(buf);
}

void SpaSim::departWalk(std::size_t client) {
  ClientRun& r = runs_[client];
  if (plan_.hasExit) beginWalk(client, plan_.exitPoint);
  else {
    r.walking = false;
    r.shown = false;
  }
}

void SpaSim::advanceWalks(double dt) {
  for (std::size_t i = 0; i < runs_.size(); ++i) {
    ClientRun& r = runs_[i];
    if (!r.shown || !r.walking) continue;
    r.walkLeft -= dt;
    const float u = r.walkDur > 0 ? static_cast<float>(1.0 - std::max(0.0, r.walkLeft) / r.walkDur) : 1.f;
    const float t = std::clamp(u, 0.f, 1.f);
    r.pos = {r.from.x + (r.goal.x - r.from.x) * t, r.from.y + (r.goal.y - r.from.y) * t};
    const bool done = r.walkLeft <= 0;
    if (done) {
      r.pos = r.goal;
      r.walking = false;
    }
    const int x = rounded(r.pos.x), y = rounded(r.pos.y);
    if (done || std::abs(x - r.logX) >= kWalkLogPx || std::abs(y - r.logY) >= kWalkLogPx) logWalkAt(i);
    if (done && (r.phase == Phase::Departed || r.phase == Phase::Left)) r.shown = false;
  }
}

void SpaSim::arriveAndWait() {
  for (std::size_t i = 0; i < runs_.size(); ++i) {
    ClientRun& r = runs_[i];
    const SpaClient& c = plan_.clients[i];
    if (r.phase == Phase::Scheduled && time_ + 0.001 >= c.arrive) {
      r.phase = Phase::Waiting;
      r.shown = true;
      r.pos = arrivalPoint(i);
      note("[rachel] arrive client " + std::to_string(i) + " at " + secs(c.arrive) + "s wants " + joinTypes(c.accepts));
      beginWalk(i, waitPoint(i));
    }
    if (r.phase == Phase::Waiting && time_ + 0.001 >= c.arrive + c.patience) {
      r.phase = Phase::Left;
      if (selected_ == static_cast<int>(i)) selected_ = -1;
      note("[rachel] leave client " + std::to_string(i) + " unserved");
      departWalk(i);
    }
  }
}

void SpaSim::serve(double dt) {
  for (std::size_t i = 0; i < runs_.size(); ++i) {
    ClientRun& r = runs_[i];
    if (r.phase != Phase::Serving) continue;
    r.serveLeft -= dt;
    if (r.serveLeft > 0) continue;
    if (r.station >= 0 && r.station < static_cast<int>(occupant_.size())) occupant_[static_cast<std::size_t>(r.station)] = -1;
    r.phase = Phase::Departed;
    karma_ += r.award;
    ++nirvana_;
    const std::string station = r.station >= 0 ? plan_.stations[static_cast<std::size_t>(r.station)].type : std::string();
    char buf[120];
    std::snprintf(buf, sizeof buf, "[rachel] depart client %zu station %s karma +%d = %d nirvana %d/%d", i, station.c_str(),
                  r.award, karma_, nirvana_, plan_.goals.clients);
    note(buf);
    cue("client_finish");
    departWalk(i);
    hud();
    if (nirvana_ >= plan_.goals.clients && karma_ >= plan_.goals.karma) resolve(SpaEnd::Win);
    if (!playing_) return;
  }
}

void SpaSim::tick(double dtSeconds) {
  if (!playing_ || stopped_ || end_ != SpaEnd::None) return;
  if (dtSeconds < 0) dtSeconds = 0;
  time_ += dtSeconds;
  arriveAndWait();
  if (!playing_) return;
  advanceWalks(dtSeconds);
  if (!playing_) return;
  serve(dtSeconds);
  if (!playing_) return;
  if (plan_.daySeconds > 0 && time_ + 0.001 >= plan_.daySeconds) {
    if (nirvana_ >= plan_.goals.clients && karma_ >= plan_.goals.karma) resolve(SpaEnd::Win);
    else if (nirvana_ < plan_.goals.clients) resolve(SpaEnd::FailClients);
    else resolve(SpaEnd::FailKarma);
  }
}

bool SpaSim::nearestClient(float x, float y, int& index) const {
  int best = -1;
  float bestD = 16.f * 16.f;
  for (std::size_t i = 0; i < runs_.size(); ++i) {
    if (runs_[i].phase != Phase::Waiting || plan_.waiting.empty()) continue;
    const gfx::PointF p = plan_.waiting[std::min(i, plan_.waiting.size() - 1)];
    const float dx = x - p.x, dy = y - p.y;
    const float d = dx * dx + dy * dy;
    if (d <= bestD) {
      bestD = d;
      best = static_cast<int>(i);
    }
  }
  if (best < 0) return false;
  index = best;
  return true;
}

bool SpaSim::nearestStation(float x, float y, int& index) const {
  int best = -1;
  float bestD = 36.f * 36.f;
  for (std::size_t i = 0; i < plan_.stations.size(); ++i) {
    const SpaStation& s = plan_.stations[i];
    if (!s.placed) continue;
    const float dx = x - s.x, dy = y - s.y;
    const float d = dx * dx + dy * dy;
    if (d <= bestD) {
      bestD = d;
      best = static_cast<int>(i);
    }
  }
  if (best < 0) return false;
  index = best;
  return true;
}

bool SpaSim::hotspot(float x, float y) const {
  if (!playing_ && end_ == SpaEnd::None) return false;
  int unused = 0;
  return nearestClient(x, y, unused) || nearestStation(x, y, unused);
}

void SpaSim::tryAssign(int client, int station) {
  if (client < 0 || station < 0 || static_cast<std::size_t>(client) >= runs_.size()) return;
  ClientRun& r = runs_[static_cast<std::size_t>(client)];
  if (r.phase != Phase::Waiting) return;
  const SpaStation& s = plan_.stations[static_cast<std::size_t>(station)];
  const SpaClient& c = plan_.clients[static_cast<std::size_t>(client)];
  const bool match = std::find(c.accepts.begin(), c.accepts.end(), s.type) != c.accepts.end();
  if (!match) {
    note("[rachel] mismatch " + s.type + " rejected client " + std::to_string(client) + " wants " + joinTypes(c.accepts));
    return;
  }
  if (occupant_[static_cast<std::size_t>(station)] >= 0) {
    note("[rachel] busy " + s.type + " rejected client " + std::to_string(client));
    return;
  }
  r.phase = Phase::Serving;
  r.station = station;
  r.serveLeft = s.clientTime;
  r.award = s.intakeManna * s.clientTime;
  occupant_[static_cast<std::size_t>(station)] = client;
  selected_ = -1;
  if (s.placed) beginWalk(static_cast<std::size_t>(client), {s.x, s.y});
  char buf[96];
  std::snprintf(buf, sizeof buf, "[rachel] assign client %d -> %s service=%ds", client, s.type.c_str(), s.clientTime);
  note(buf);
  cue("client_place");
}

std::vector<SpaSim::SpaWalker> SpaSim::walkers() const {
  std::vector<SpaWalker> out;
  for (std::size_t i = 0; i < runs_.size(); ++i) {
    const ClientRun& r = runs_[i];
    if (!r.shown) continue;
    out.push_back({static_cast<int>(i), r.pos.x, r.pos.y, r.dirX, r.dirY, r.walking});
  }
  return out;
}

bool SpaSim::press(float x, float y) {
  if (!playing_) return false;
  int client = -1, station = -1;
  const bool onClient = nearestClient(x, y, client);
  const bool onStation = nearestStation(x, y, station);
  if (onClient) {
    selected_ = client;
    note("[rachel] select client " + std::to_string(client));
    return true;
  }
  if (onStation) {
    if (selected_ < 0) note("[rachel] station " + plan_.stations[static_cast<std::size_t>(station)].type + " needs a client");
    else tryAssign(selected_, station);
    return true;
  }
  return false;
}

}  // namespace choco::games::rachel
