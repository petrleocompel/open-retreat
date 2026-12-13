#include "games/rachel/SpaLevel.h"

#include <algorithm>
#include <cctype>
#include <cmath>
#include <cstdio>
#include <cstdlib>
#include <cstring>
#include <map>
#include <set>
#include <sstream>

#include "assets/Xml.h"
#include "games/rachel/scene/SceneDoc.h"
#include "script/ScriptContext.h"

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
// The zone workman point is a hire control. Wide enough for a scripted click, clear of the L1 stations.
constexpr float kStaffRadius = 24.f;

int rounded(float v) { return static_cast<int>(std::lround(v)); }

const pugi::xml_node childNamed(const pugi::xml_node& parent, const char* name) {
  for (pugi::xml_node c = parent.first_child(); c; c = c.next_sibling())
    if (std::strcmp(c.name(), name) == 0) return c;
  return {};
}

int attrInt(const pugi::xml_node& n, const char* attr, int def) { return n.attribute(attr).as_int(def); }

// Bamboo uses the Nirvana arrangement: modes 1–3 each have a stem, and tropical_mode_3 is not in this CAD.
// The other retreats use the EXE's three-mode table (tokyo, new_age, indian, roman).
std::string musicFamilyFor(std::string_view locationId) {
  if (locationId == "location01") return "tokyo";
  if (locationId == "location02") return "new_age";
  if (locationId == "location03") return "indian";
  if (locationId == "location04") return "roman";
  return "nirvana";
}

bool isFamily(const std::string& token) { return token == "Energy" || token == "Relax" || token == "Beauty"; }

void addWish(std::vector<std::string>& into, const std::string& token) {
  if (token.empty() || std::find(into.begin(), into.end(), token) != into.end()) return;
  into.push_back(token);
}

// Station list tokens are ids, except Energy / Relax / Beauty (a whole family) and Drink (a tip, not a station).
void readWishes(SpaClient& c, std::string_view stationList, const std::string& queue) {
  for (const std::string& token : splitTypes(stationList)) {
    if (token == "Drink") {
      c.wantsDrink = true;
      continue;
    }
    addWish(isFamily(token) ? c.categories : c.accepts, token);
  }
  if (isFamily(queue)) addWish(c.categories, queue);
}

// "E2" is Energy, "R3" is Relax, "B4" is Beauty. Anything else is only an exact id.
const char* stationFamily(const std::string& type) {
  if (type.size() >= 2 && std::isdigit(static_cast<unsigned char>(type[1]))) {
    if (type[0] == 'E') return "Energy";
    if (type[0] == 'R') return "Relax";
    if (type[0] == 'B') return "Beauty";
  }
  return "";
}

bool clientWants(const SpaClient& c, const std::string& type) {
  if (std::find(c.accepts.begin(), c.accepts.end(), type) != c.accepts.end()) return true;
  const char* family = stationFamily(type);
  return family[0] != '\0' && std::find(c.categories.begin(), c.categories.end(), family) != c.categories.end();
}

// A refused seat of the same family (they asked for R4 and were offered R1) is incorrect_station.
// A different family is not_type. A family wish that matches is already a correct seat.
bool sameFamilyWish(const SpaClient& c, const std::string& type) {
  const char* family = stationFamily(type);
  if (family[0] == '\0') return false;
  for (const std::string& id : c.accepts)
    if (std::strcmp(stationFamily(id), family) == 0) return true;
  return false;
}

int traumaPeak(const int values[3]) { return std::max(values[0], std::max(values[1], values[2])); }

// Easy trauma caps the wait at wait_trauma, then cuts that percent. Hard trauma does the same with
// wait_hard_trauma on whatever remains. A zero peak leaves the wait alone.
double patienceAfterTrauma(const SpaClient& c) {
  double patience = c.patience;
  const int easy = traumaPeak(c.easyTrauma);
  const int hard = traumaPeak(c.hardTrauma);
  if (easy > 0) {
    if (c.waitTrauma > 0) patience = std::min(patience, c.waitTrauma);
    patience = patience * (100.0 - std::min(easy, 100)) / 100.0;
  }
  if (hard > 0) {
    if (c.waitHardTrauma > 0) patience = std::min(patience, c.waitHardTrauma);
    patience = patience * (100.0 - std::min(hard, 100)) / 100.0;
  }
  return std::max(0.0, patience);
}

void readTrauma(const pugi::xml_node& node, int into[3]) {
  into[0] = attrInt(node, "first", 0);
  into[1] = attrInt(node, "second", 0);
  into[2] = attrInt(node, "third", 0);
}

std::string wishText(const SpaClient& c) {
  std::string out = joinTypes(c.accepts);
  for (const std::string& cat : c.categories) {
    if (!out.empty()) out += ",";
    out += cat;
  }
  return out;
}

struct StationTune {
  int clientTime = 10;
  int intake = 0;
  int sootersCost = 0;
  int buildCost = 0;
  int buildTime = 0;
  int maxSeats = 1;
  int seatCost = 0;
  int seatBuildTime = 5;
  int rachelAssist = 0;
  int fixCost = 0;
  int fixTime = 0;
  int cleanCost = 0;
  int cleanTime = 0;
  int lifeClean = 0;
  int lifeFix = 0;
  int lifeDemolish = 0;
};

void copyTune(SpaStation& s, const StationTune& t) {
  s.clientTime = t.clientTime;
  s.intakeManna = t.intake;
  s.sootersCost = t.sootersCost;
  s.buildCost = t.buildCost;
  s.buildTime = t.buildTime;
  s.maxSeats = t.maxSeats;
  s.seatCost = t.seatCost;
  s.seatBuildTime = t.seatBuildTime;
  s.rachelAssist = t.rachelAssist;
  s.fixCost = t.fixCost;
  s.fixTime = t.fixTime;
  s.cleanCost = t.cleanCost;
  s.cleanTime = t.cleanTime;
  s.lifeClean = t.lifeClean;
  s.lifeFix = t.lifeFix;
  s.lifeDemolish = t.lifeDemolish;
}

void readLife(const pugi::xml_node& life, StationTune& tune) {
  if (!life) return;
  if (const pugi::xml_node clean = life.child("clean")) tune.lifeClean = attrInt(clean, "value", tune.lifeClean);
  if (const pugi::xml_node fix = life.child("fix")) tune.lifeFix = attrInt(fix, "value", tune.lifeFix);
  if (const pugi::xml_node demolish = life.child("demolish")) tune.lifeDemolish = attrInt(demolish, "value", tune.lifeDemolish);
}

void fillKind(SpaStationKind& kind, const StationTune& tune) {
  kind.clientTime = tune.clientTime;
  kind.intakeManna = tune.intake;
  kind.sootersCost = tune.sootersCost;
  kind.buildCost = tune.buildCost;
  kind.buildTime = tune.buildTime;
  kind.maxSeats = tune.maxSeats;
  kind.seatCost = tune.seatCost;
  kind.seatBuildTime = tune.seatBuildTime;
  kind.fixCost = tune.fixCost;
  kind.fixTime = tune.fixTime;
  kind.cleanCost = tune.cleanCost;
  kind.cleanTime = tune.cleanTime;
  kind.lifeClean = tune.lifeClean;
  kind.lifeFix = tune.lifeFix;
  kind.lifeDemolish = tune.lifeDemolish;
}

// Start stations stay on their config cells. Anything a client names, and the best-paying station of each family a
// client names, goes on the next free platform. Used only when build_station_quote is all zero (Bamboo): later
// retreats build through the BUILD tab instead.
void placeCampaignStations(SpaLevelPlan& out, const std::map<std::string, StationTune>& timing) {
  if (!out.found) return;
  std::set<std::string> placed;
  constexpr int kCells = 16;
  bool used[kCells] = {};
  for (const SpaStation& s : out.stations) {
    placed.insert(s.type);
    if (s.cell >= 0 && s.cell < kCells) used[s.cell] = true;
  }
  const auto add = [&](const std::string& type) {
    if (type.empty() || placed.count(type)) return;
    const auto it = timing.find(type);
    if (it == timing.end()) return;
    int cell = -1;
    for (int i = 0; i < kCells; ++i) {
      if (used[i]) continue;
      cell = i;
      used[i] = true;
      break;
    }
    if (cell < 0) return;
    SpaStation s;
    s.type = type;
    s.cell = cell;
    copyTune(s, it->second);
    s.seats = 1;
    out.stations.push_back(std::move(s));
    placed.insert(type);
  };
  std::set<std::string> specific, families;
  for (const SpaClient& c : out.clients) {
    specific.insert(c.accepts.begin(), c.accepts.end());
    families.insert(c.categories.begin(), c.categories.end());
  }
  for (const std::string& type : specific) add(type);
  const auto best = [&](char prefix) {
    // Prefer karma-per-second so auto-placed family stations stay fast enough for multi-wish meters
    // on later Bamboo days (E3 @10s beats E2 @22s). Tie-break on total award, then id.
    std::string pick;
    double rate = -1;
    int award = -1;
    for (const auto& [id, tm] : timing) {
      if (id.size() < 2 || id[0] != prefix || placed.count(id)) continue;
      const int got = tm.clientTime * tm.intake;
      const double r = static_cast<double>(tm.intake) / static_cast<double>(std::max(1, tm.clientTime));
      if (r > rate + 1e-9 || (std::abs(r - rate) <= 1e-9 && got > award) ||
          (std::abs(r - rate) <= 1e-9 && got == award && (pick.empty() || id < pick))) {
        rate = r;
        award = got;
        pick = id;
      }
    }
    add(pick);
  };
  if (families.count("Beauty")) best('B');
  if (families.count("Energy")) best('E');
  if (families.count("Relax")) best('R');
}

}  // namespace

SpaLevelPlan readSpaLevel(std::string_view xml, std::string_view locationId, std::string_view levelId) {
  SpaLevelPlan out;
  out.musicFamily = musicFamilyFor(locationId);
  out.goals = readLevelGoals(xml, locationId, levelId);
  out.scenePath = "scenes/locations/" + std::string(locationId) + "/" + std::string(locationId) + ".sxm";
  out.guiPath = "scenes/locations/" + std::string(locationId) + "/" + std::string(locationId) + "gui.sxm";
  assets::Xml doc;
  if (!doc.parse(xml)) return out;

  struct Archetype {
    int lossNirvana = 0;
    int notStation = 0;
    int notTypeStation = 0;
    int smallTrauma = 0;
    int bigTrauma = 0;
    int water = 0;
    int juice = 0;
    int tea = 0;
    int assist = 0;
    int mentor = 0;
    int effectNirvana = 0;
    double sootersStation = 0;
    double drink1 = 0;
    double drink2 = 0;
    double drink3 = 0;
    double waitTrauma = 0;
    double waitHardTrauma = 0;
    double waitFail = 0;
    int startNirvana = 4;
    double waitNextWish1 = 2;
    double waitNextWish2 = 4;
    int chairTip[3] = {0, 0, 0};
    int tableTip[3] = {0, 0, 0};
    double waitInChair[3] = {0, 0, 0};
  };
  std::map<std::string, Archetype> archetypes;
  std::map<std::string, StationTune> timing;
  const auto readGlobals = [&](const pugi::xml_node& globals) {
    if (const pugi::xml_node platform = childNamed(globals, "platform")) {
      out.platformBuildTime = attrInt(platform, "build_time", out.platformBuildTime);
      out.platformBuildCost = attrInt(platform, "build_cost", out.platformBuildCost);
    }
    const pugi::xml_node music = childNamed(globals, "music");
    if (music) {
      if (!music.attribute("music_range_1").empty()) out.musicRange1 = music.attribute("music_range_1").as_int(out.musicRange1);
      if (!music.attribute("music_range_2").empty()) out.musicRange2 = music.attribute("music_range_2").as_int(out.musicRange2);
    }
    const pugi::xml_node nir = childNamed(globals, "nirvana_music");
    if (nir) {
      if (!nir.attribute("client_count_medium").empty())
        out.nirvanaMusicMedium = nir.attribute("client_count_medium").as_int(out.nirvanaMusicMedium);
      if (!nir.attribute("client_long").empty()) out.nirvanaMusicLong = nir.attribute("client_long").as_int(out.nirvanaMusicLong);
    }
    if (const pugi::xml_node points = childNamed(globals, "nirvana_points")) {
      out.nirvanaGood = attrInt(points, "good", out.nirvanaGood);
      out.nirvanaNeutral = attrInt(points, "neutral", out.nirvanaNeutral);
      out.nirvanaBad = attrInt(points, "bad", out.nirvanaBad);
    }
    if (const pugi::xml_node pairs = childNamed(globals, "nirvana_for_pairs")) {
      out.pairsManna = attrInt(pairs, "manna", out.pairsManna);
      out.pairsDelta = attrInt(pairs, "delta", out.pairsDelta);
    }
    if (const pugi::xml_node tb = childNamed(globals, "time_bonus")) {
      if (!tb.attribute("time").empty()) out.timeBonusWindow = tb.attribute("time").as_double(out.timeBonusWindow);
      out.timeBonusManna = attrInt(tb, "manna", out.timeBonusManna);
      out.timeBonusDelta = attrInt(tb, "delta_manna", out.timeBonusDelta);
      out.timeBonusMinClients = attrInt(tb, "start_count_client", out.timeBonusMinClients);
    }
    if (const pugi::xml_node bonuses = childNamed(globals, "bonuses")) {
      if (const pugi::xml_node tb = childNamed(bonuses, "time_bonus")) {
        if (!tb.attribute("time").empty()) out.timeBonusWindow = tb.attribute("time").as_double(out.timeBonusWindow);
        out.timeBonusManna = attrInt(tb, "manna", out.timeBonusManna);
        out.timeBonusDelta = attrInt(tb, "delta_manna", out.timeBonusDelta);
        out.timeBonusMinClients = attrInt(tb, "start_count_client", out.timeBonusMinClients);
      }
      if (const pugi::xml_node speed = childNamed(bonuses, "rachal_speed")) {
        if (!speed.attribute("speed_factor").empty())
          out.rachelSpeedFactor = speed.attribute("speed_factor").as_double(out.rachelSpeedFactor);
        if (!speed.attribute("time").empty())
          out.rachelSpeedTime = speed.attribute("time").as_double(out.rachelSpeedTime);
      }
    }
    if (const pugi::xml_node gong = childNamed(globals, "remainder_gong")) {
      if (!gong.attribute("delay").empty()) out.gongDelay = gong.attribute("delay").as_double(out.gongDelay);
    }
    if (const pugi::xml_node bonus = childNamed(globals, "drink_bonus")) {
      out.drinkBonus[0] = attrInt(bonus, "bonus0", out.drinkBonus[0]);
      out.drinkBonus[1] = attrInt(bonus, "bonus1", out.drinkBonus[1]);
      out.drinkBonus[2] = attrInt(bonus, "bonus2", out.drinkBonus[2]);
    }
    if (const pugi::xml_node drinks = childNamed(globals, "drinks")) {
      if (const pugi::xml_node water = drinks.child("water")) out.drinkCost[0] = attrInt(water, "cost", out.drinkCost[0]);
      if (const pugi::xml_node juice = drinks.child("juice")) out.drinkCost[1] = attrInt(juice, "cost", out.drinkCost[1]);
      if (const pugi::xml_node tea = drinks.child("tea")) out.drinkCost[2] = attrInt(tea, "cost", out.drinkCost[2]);
    }
    if (const pugi::xml_node rachel = childNamed(globals, "rachel")) {
      if (!rachel.attribute("time_when_help").empty())
        out.timeWhenHelp = rachel.attribute("time_when_help").as_double(out.timeWhenHelp);
      if (!rachel.attribute("time_when_trauma").empty())
        out.timeWhenTrauma = rachel.attribute("time_when_trauma").as_double(out.timeWhenTrauma);
    }
    if (const pugi::xml_node chair = childNamed(globals, "chair_bonus")) {
      out.chairBonus[0] = attrInt(chair, "bonus0", out.chairBonus[0]);
      out.chairBonus[1] = attrInt(chair, "bonus1", out.chairBonus[1]);
      out.chairBonus[2] = attrInt(chair, "bonus2", out.chairBonus[2]);
    }
    for (pugi::xml_node kind = childNamed(globals, "clients").first_child(); kind; kind = kind.next_sibling()) {
      if (kind.name()[0] == '\0') continue;
      Archetype a;
      a.drink1 = kind.attribute("drink1").as_double(0);
      a.drink2 = kind.attribute("drink2").as_double(0);
      a.drink3 = kind.attribute("drink3").as_double(0);
      a.waitTrauma = kind.attribute("wait_trauma").as_double(0);
      a.waitHardTrauma = kind.attribute("wait_hard_trauma").as_double(0);
      a.waitFail = kind.attribute("wait_fail").as_double(0);
      a.startNirvana = attrInt(kind, "start_nirvana", a.startNirvana);
      a.waitNextWish1 = kind.attribute("wait_next_wish1").as_double(a.waitNextWish1);
      a.waitNextWish2 = kind.attribute("wait_next_wish2").as_double(a.waitNextWish2);
      a.waitInChair[0] = kind.attribute("wait_in_chair1").as_double(0);
      a.waitInChair[1] = kind.attribute("wait_in_chair2").as_double(0);
      a.waitInChair[2] = kind.attribute("wait_in_chair3").as_double(0);
      const pugi::xml_node tips = kind.child("tips");
      const pugi::xml_node neg = tips.child("negative");
      a.lossNirvana = attrInt(neg, "loss_nirvana", 0);
      a.notStation = attrInt(neg, "not_station", 0);
      a.notTypeStation = attrInt(neg, "not_type_station", 0);
      a.smallTrauma = attrInt(neg, "small_trauma", 0);
      a.bigTrauma = attrInt(neg, "big_trauma", 0);
      const pugi::xml_node pos = tips.child("positive");
      a.water = attrInt(pos, "water", 0);
      a.juice = attrInt(pos, "juice", 0);
      a.tea = attrInt(pos, "tea", 0);
      a.assist = attrInt(pos, "assist", 0);
      a.mentor = attrInt(pos, "mentoting", 0);
      a.effectNirvana = attrInt(pos, "effect_nirvana", 0);
      a.chairTip[0] = attrInt(pos, "chair0", 0);
      a.chairTip[1] = attrInt(pos, "chair1", 0);
      a.chairTip[2] = attrInt(pos, "chair2", 0);
      a.tableTip[0] = attrInt(pos, "table0", 0);
      a.tableTip[1] = attrInt(pos, "table1", 0);
      a.tableTip[2] = attrInt(pos, "table2", 0);
      a.sootersStation = kind.attribute("sooters_station").as_double(0);
      archetypes[kind.name()] = a;
    }
    const pugi::xml_node worker = childNamed(globals, "worker");
    if (worker) {
      out.workerCost = attrInt(worker, "worker_cost", out.workerCost);
      out.workerSalary = attrInt(worker, "salary", out.workerSalary);
      out.workerSalaryEvery = attrInt(worker, "time_salary", out.workerSalaryEvery);
    }
    const pugi::xml_node assistant = childNamed(globals, "assistant");
    if (assistant) {
      out.assistantCost = attrInt(assistant, "assistant_cost", out.assistantCost);
      out.assistantSalary = attrInt(assistant, "salary", out.assistantSalary);
      out.assistantSalaryEvery = attrInt(assistant, "time_salary", out.assistantSalaryEvery);
    }
    if (const pugi::xml_node bonusNir = childNamed(globals, "effect_nirvana_bonus")) {
      out.effectNirvanaBonus = attrInt(bonusNir, "bonus", out.effectNirvanaBonus);
    }
    if (const pugi::xml_node optBonus = childNamed(globals, "optional_goal_bonus")) {
      out.optionalGoalBonus = attrInt(optBonus, "value", out.optionalGoalBonus);
    }
    if (const pugi::xml_node crystal = childNamed(globals, "crystal")) {
      out.crystal.minVisible = crystal.attribute("min_visible_time").as_double(out.crystal.minVisible);
      out.crystal.maxVisible = crystal.attribute("max_visible_time").as_double(out.crystal.maxVisible);
      out.crystal.minInvisible = crystal.attribute("min_invisible_time").as_double(out.crystal.minInvisible);
      out.crystal.maxInvisible = crystal.attribute("max_invisible_time").as_double(out.crystal.maxInvisible);
      out.crystal.manna = attrInt(crystal, "manna", out.crystal.manna);
      out.crystal.clickTime = crystal.attribute("click_time").as_double(out.crystal.clickTime);
      // Config stores ms for the first four; convert to seconds when clearly millisecond-scale.
      if (out.crystal.minVisible > 100) out.crystal.minVisible *= 0.001;
      if (out.crystal.maxVisible > 100) out.crystal.maxVisible *= 0.001;
      if (out.crystal.minInvisible > 100) out.crystal.minInvisible *= 0.001;
      if (out.crystal.maxInvisible > 100) out.crystal.maxInvisible *= 0.001;
    }
    for (pugi::xml_node station = childNamed(globals, "stations").child("station"); station;
         station = station.next_sibling("station")) {
      const std::string id = station.attribute("id").value();
      if (id.empty()) continue;
      StationTune tune;
      tune.clientTime = attrInt(station, "client_time", 10);
      tune.intake = attrInt(station, "intake_manna", 0);
      tune.sootersCost = attrInt(station, "sooters_cost", 0);
      tune.buildCost = attrInt(station, "build_cost", 0);
      tune.buildTime = attrInt(station, "build_time", 0);
      tune.maxSeats = attrInt(station, "max_seats", 1);
      tune.seatCost = attrInt(station, "seat_cost", 0);
      tune.seatBuildTime = attrInt(station, "time_build_place", 5);
      tune.rachelAssist = attrInt(station, "rachel_assist", 0);
      tune.fixCost = attrInt(station, "fix_cost", 0);
      tune.fixTime = attrInt(station, "fix_time", 0);
      tune.cleanCost = attrInt(station, "clean_cost", 0);
      tune.cleanTime = attrInt(station, "time_clean", 0);
      readLife(station.child("life"), tune);
      timing[id] = tune;
      SpaStationKind kind;
      kind.id = id;
      fillKind(kind, tune);
      out.catalog.push_back(std::move(kind));
    }
  };
  const auto readLocation = [&](const pugi::xml_node& loc) {
    if (loc.attribute("id").value() != locationId) return;
    out.zoneFile = loc.child("zones").attribute("file").value();
    if (const pugi::xml_node quote = childNamed(loc, "build_station_quote")) {
      out.quoteEnergy = attrInt(quote, "energy", out.quoteEnergy);
      out.quoteRelax = attrInt(quote, "relax", out.quoteRelax);
      out.quoteBeauty = attrInt(quote, "beauty", out.quoteBeauty);
    }
    if (const pugi::xml_node plats = childNamed(loc, "start_platforms")) {
      out.startPlatforms.clear();
      for (double cell : parseNumbers(plats.attribute("cells").value()))
        if (cell >= 0) out.startPlatforms.push_back(static_cast<int>(cell));
    }
    if (const pugi::xml_node manna = loc.child("manna")) out.purse = attrInt(manna, "value", out.purse);
    if (const pugi::xml_node crew = childNamed(loc, "workmans")) {
      out.workerStart = attrInt(crew, "start_count", out.workerStart);
      out.workerMax = attrInt(crew, "max_count", out.workerMax);
    }
    if (const pugi::xml_node crew = childNamed(loc, "assistants")) {
      out.assistantStart = attrInt(crew, "start_count", out.assistantStart);
      out.assistantMax = attrInt(crew, "max_count", out.assistantMax);
    }
    for (pugi::xml_node furniture = childNamed(loc, "furnitures").child("furniture"); furniture;
         furniture = furniture.next_sibling("furniture")) {
      SpaFurniture f;
      f.id = furniture.attribute("id").value();
      f.name = furniture.attribute("name").value();
      f.cost = attrInt(furniture, "cost", 0);
      if (!f.id.empty()) out.furnitures.push_back(std::move(f));
    }
    for (pugi::xml_node station = childNamed(loc, "start_stations").child("station"); station;
         station = station.next_sibling("station")) {
      SpaStation s;
      s.type = station.attribute("type").value();
      s.cell = attrInt(station, "cell", 0);
      const auto it = timing.find(s.type);
      if (it != timing.end()) copyTune(s, it->second);
      s.seats = attrInt(station, "start_seats", s.seats > 0 ? s.seats : 1);
      if (s.maxSeats < 1) s.maxSeats = 1;
      if (s.seats < 1) s.seats = 1;
      if (s.seats > s.maxSeats) s.seats = s.maxSeats;
      if (!s.type.empty()) out.stations.push_back(std::move(s));
    }
    for (pugi::xml_node level = loc.child("levels").child("level"); level; level = level.next_sibling("level")) {
      if (level.attribute("id").value() != levelId) continue;
      out.daySeconds = level.child("day_time").attribute("value").as_double(0);
      if (const pugi::xml_node blocks = childNamed(level, "blocks_interface")) {
        if (const pugi::xml_node plats = childNamed(blocks, "platforms"))
          out.platformBuildBudget = attrInt(plats, "count", out.platformBuildBudget);
      }
      if (const pugi::xml_node crew = childNamed(level, "workman")) {
        if (!crew.attribute("max_count").empty()) out.workerMax = attrInt(crew, "max_count", out.workerMax);
        out.workerAllow = attrInt(crew, "allow_employ", 0) != 0;
      }
      if (const pugi::xml_node crew = childNamed(level, "assistant")) {
        if (!crew.attribute("max_count").empty()) out.assistantMax = attrInt(crew, "max_count", out.assistantMax);
        out.assistantAllow = attrInt(crew, "allow_employ", 0) != 0;
      }
      for (pugi::xml_node client = level.child("clients").child("client"); client; client = client.next_sibling("client")) {
        SpaClient c;
        c.arrive = client.attribute("arrive_time").as_double(0);
        c.patience = client.child("correct_station").attribute("value").as_double(20);
        c.incorrectStation = client.child("incorrect_station").attribute("value").as_double(0);
        c.notType = client.child("not_type").attribute("value").as_double(0);
        readTrauma(client.child("easy_trauma"), c.easyTrauma);
        readTrauma(client.child("hard_trauma"), c.hardTrauma);
        c.drinkBonusPct = out.drinkBonus[0];
        c.drinkBonusPctJuice = out.drinkBonus[1];
        c.drinkBonusPctTea = out.drinkBonus[2];
        if (const pugi::xml_node what = client.child("what")) c.what = attrInt(what, "value", 0);
        readWishes(c, client.attribute("station").value(), client.attribute("type_queue").value());
        std::string kind = client.attribute("type").value();
        c.preferred = client.attribute("preferred").value();
        if (kind.empty()) kind = c.preferred;
        c.archetype = kind;
        if (c.preferred.empty()) c.preferred = kind;
        if (const auto arch = archetypes.find(kind); arch != archetypes.end()) {
          const Archetype& a = arch->second;
          c.lossNirvana = a.lossNirvana;
          c.notStationKarma = a.notStation;
          c.notTypeKarma = a.notTypeStation;
          c.smallTraumaKarma = a.smallTrauma;
          c.bigTraumaKarma = a.bigTrauma;
          c.waitTrauma = a.waitTrauma;
          c.waitHardTrauma = a.waitHardTrauma;
          c.waitFail = a.waitFail;
          c.drinkTip = a.water;
          c.drinkTipJuice = a.juice;
          c.drinkTipTea = a.tea;
          c.drinkExtra = a.drink1;
          c.drinkExtraJuice = a.drink2;
          c.drinkExtraTea = a.drink3;
          c.assistKarma = a.assist;
          c.mentorKarma = a.mentor;
          c.effectNirvana = a.effectNirvana;
          c.sootersStation = a.sootersStation;
          c.startNirvana = a.startNirvana;
          c.waitNextWish1 = a.waitNextWish1;
          c.waitNextWish2 = a.waitNextWish2;
          for (int i = 0; i < 3; ++i) {
            c.chairTip[i] = a.chairTip[i];
            c.tableTip[i] = a.tableTip[i];
            c.waitInChair[i] = a.waitInChair[i];
          }
        }
        if (!client.attribute("start_nirvana").empty()) c.startNirvana = attrInt(client, "start_nirvana", c.startNirvana);
        out.clients.push_back(std::move(c));
      }
      if (const pugi::xml_node drinks = childNamed(level, "drinks")) {
        out.drinkMaxSimultaneous = attrInt(drinks, "max_simultaneous", out.drinkMaxSimultaneous);
        out.drinkMaxInLevel = attrInt(drinks, "max_in_level", out.drinkMaxInLevel);
      }
      // Level <stations><station id><life>> overrides globals when value > 0; 0 keeps the catalog life.
      if (const pugi::xml_node stations = childNamed(level, "stations")) {
        for (pugi::xml_node st = stations.child("station"); st; st = st.next_sibling("station")) {
          const std::string id = st.attribute("id").value();
          if (id.empty()) continue;
          StationTune overlay;
          overlay.lifeClean = -1;
          overlay.lifeFix = -1;
          overlay.lifeDemolish = -1;
          if (const pugi::xml_node life = st.child("life")) {
            if (const pugi::xml_node clean = life.child("clean"))
              if (!clean.attribute("value").empty()) overlay.lifeClean = attrInt(clean, "value", 0);
            if (const pugi::xml_node fix = life.child("fix"))
              if (!fix.attribute("value").empty()) overlay.lifeFix = attrInt(fix, "value", 0);
            if (const pugi::xml_node demolish = life.child("demolish"))
              if (!demolish.attribute("value").empty()) overlay.lifeDemolish = attrInt(demolish, "value", 0);
          }
          for (SpaStation& s : out.stations) {
            if (s.type != id) continue;
            if (overlay.lifeClean > 0) s.lifeClean = overlay.lifeClean;
            if (overlay.lifeFix > 0) s.lifeFix = overlay.lifeFix;
            if (overlay.lifeDemolish > 0) s.lifeDemolish = overlay.lifeDemolish;
          }
          for (SpaStationKind& k : out.catalog) {
            if (k.id != id) continue;
            if (overlay.lifeClean > 0) k.lifeClean = overlay.lifeClean;
            if (overlay.lifeFix > 0) k.lifeFix = overlay.lifeFix;
            if (overlay.lifeDemolish > 0) k.lifeDemolish = overlay.lifeDemolish;
          }
          auto it = timing.find(id);
          if (it != timing.end()) {
            if (overlay.lifeClean > 0) it->second.lifeClean = overlay.lifeClean;
            if (overlay.lifeFix > 0) it->second.lifeFix = overlay.lifeFix;
            if (overlay.lifeDemolish > 0) it->second.lifeDemolish = overlay.lifeDemolish;
          }
        }
      }
      if (const pugi::xml_node crystals = childNamed(level, "crystals")) {
        out.crystal.enable = attrInt(crystals, "enable", 0) != 0;
      }
      if (const pugi::xml_node pairs = childNamed(level, "pairs")) {
        out.clientPairs.clear();
        for (pugi::xml_node pair = pairs.child("pair"); pair; pair = pair.next_sibling("pair")) {
          ClientPairGoal g;
          g.client1 = pair.attribute("client1").value();
          g.client2 = pair.attribute("client2").value();
          g.whenAppear = pair.attribute("when_appear").as_double(0);
          g.time = pair.attribute("time").as_double(0);
          if (!g.client1.empty() && !g.client2.empty()) out.clientPairs.push_back(std::move(g));
        }
      }
      if (const pugi::xml_node goals = childNamed(level, "optional_goals")) {
        out.optionalGoals.clear();
        for (pugi::xml_node g = goals.child("optional_goal"); g; g = g.next_sibling("optional_goal")) {
          if (attrInt(g, "is_present", 0) == 0) continue;
          OptionalGoal og;
          og.type = g.attribute("type").value();
          og.present = true;
          og.bonus = attrInt(g, "is_bonus", 0) != 0;
          og.priority = attrInt(g, "priority", 0);
          if (!og.type.empty()) out.optionalGoals.push_back(std::move(og));
        }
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
  out.autoPlaceStations = out.quoteEnergy == 0 && out.quoteRelax == 0 && out.quoteBeauty == 0;
  if (out.autoPlaceStations) placeCampaignStations(out, timing);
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
    } else if (std::strcmp(n.name(), "workman") == 0) {
      const std::vector<double> nums = parseNumbers(n.attribute("pos").value());
      for (std::size_t i = 0; i + 1 < nums.size(); i += 2)
        out.workmen.push_back({static_cast<float>(nums[i]), static_cast<float>(nums[i + 1])});
    }
    for (pugi::xml_node c = n.first_child(); c; c = c.next_sibling()) self(self, c);
  };
  walk(walk, doc.root());
  return out;
}

std::vector<gfx::PointF> readWaitingPoints(std::string_view zoneXml) { return readZoneLayout(zoneXml).waiting; }

std::string nirvanaRoomRel(std::string_view locationId, std::string_view levelId) {
  return "configs/nirvana_rooms/" + std::string(locationId) + std::string(levelId) + ".xml";
}

namespace {

std::vector<int> readNeighborIds(std::string_view text) {
  std::vector<int> out;
  std::string cur;
  const auto flush = [&] {
    if (cur.empty()) return;
    char* end = nullptr;
    const long value = std::strtol(cur.c_str(), &end, 10);
    if (end != cur.c_str()) out.push_back(static_cast<int>(value));
    cur.clear();
  };
  for (char c : text) {
    if (c == ',' || c == ' ' || c == '\t') flush();
    else cur.push_back(c);
  }
  flush();
  return out;
}

}  // namespace

std::vector<NirvanaSeat> readNirvanaRoom(std::string_view xml) {
  std::vector<NirvanaSeat> out;
  assets::Xml doc;
  if (!doc.parse(xml)) return out;
  const auto walk = [&](auto& self, const pugi::xml_node& n) -> void {
    if (std::strcmp(n.name(), "pos") == 0) {
      NirvanaSeat seat;
      seat.x = n.attribute("x").as_float(0);
      seat.y = n.attribute("y").as_float(0);
      seat.w = n.attribute("w").as_float(0);
      seat.h = n.attribute("h").as_float(0);
      seat.neighbors = readNeighborIds(n.attribute("neighbors").value());
      out.push_back(std::move(seat));
    }
    for (pugi::xml_node c = n.first_child(); c; c = c.next_sibling()) self(self, c);
  };
  walk(walk, doc.root());
  return out;
}

SpaSim::SpaSim(SpaLevelPlan plan, std::function<void(const std::string&)> log, std::function<void(const std::string&)> cue,
               std::function<void(const SpaStation&)> onStationReady,
               std::function<void(int cell, float x, float y)> onPlatformReady, script::Rng* rng)
    : plan_(std::move(plan)), log_(std::move(log)), cue_(std::move(cue)), onStationReady_(std::move(onStationReady)),
      onPlatformReady_(std::move(onPlatformReady)), runs_(plan_.clients.size()), seats_(plan_.stations.size()),
      rng_(rng), purse_(plan_.purse), soothers_(plan_.stations.size(), 0), startStationCount_(plan_.stations.size()) {
  for (std::size_t i = 0; i < plan_.stations.size(); ++i) resizeSeats(i);
  armPatience();
  armMeters();
  resetConstruction();
  if (!plan_.nirvanaSeats.empty()) room_.emplace(plan_.nirvanaSeats);
}

void SpaSim::resizeSeats(std::size_t station) {
  if (station >= plan_.stations.size()) return;
  if (seats_.size() < plan_.stations.size()) seats_.resize(plan_.stations.size());
  const int n = std::max(1, plan_.stations[station].seats);
  auto& row = seats_[station];
  if (static_cast<int>(row.size()) == n) return;
  std::vector<int> next(static_cast<std::size_t>(n), -1);
  for (std::size_t i = 0; i < row.size() && i < next.size(); ++i) next[i] = row[i];
  row = std::move(next);
}

void SpaSim::clearOccupants() {
  for (auto& row : seats_) std::fill(row.begin(), row.end(), -1);
}

int SpaSim::occupiedSeats(std::size_t station) const {
  if (station >= seats_.size()) return 0;
  int n = 0;
  for (int c : seats_[station])
    if (c >= 0) ++n;
  return n;
}

int SpaSim::freeSeatIndex(std::size_t station) const {
  if (station >= seats_.size()) return -1;
  for (std::size_t i = 0; i < seats_[station].size(); ++i)
    if (seats_[station][i] < 0) return static_cast<int>(i);
  return -1;
}

void SpaSim::freeClientSeat(std::size_t client) {
  for (auto& row : seats_)
    for (int& slot : row)
      if (slot == static_cast<int>(client)) slot = -1;
}

void SpaSim::applyStationTune(SpaStation& s, const SpaStationKind* kind) const {
  if (!kind) return;
  s.clientTime = kind->clientTime;
  s.intakeManna = kind->intakeManna;
  s.sootersCost = kind->sootersCost;
  s.buildCost = kind->buildCost;
  s.buildTime = kind->buildTime;
  s.maxSeats = kind->maxSeats;
  s.seatCost = kind->seatCost;
  s.seatBuildTime = kind->seatBuildTime;
  s.fixCost = kind->fixCost;
  s.fixTime = kind->fixTime;
  s.cleanCost = kind->cleanCost;
  s.cleanTime = kind->cleanTime;
  s.lifeClean = kind->lifeClean;
  s.lifeFix = kind->lifeFix;
  s.lifeDemolish = kind->lifeDemolish;
}

const SpaFurniture* SpaSim::findFurniture(const std::string& id) const {
  for (const SpaFurniture& f : plan_.furnitures)
    if (f.id == id) return &f;
  return nullptr;
}

char SpaSim::familyOf(const std::string& type) {
  if (type.empty()) return '?';
  const char c = static_cast<char>(std::toupper(static_cast<unsigned char>(type[0])));
  if (c == 'E' || c == 'R' || c == 'B') return c;
  return '?';
}

int SpaSim::familyQuote(char family) const {
  switch (family) {
    case 'E': return plan_.quoteEnergy;
    case 'R': return plan_.quoteRelax;
    case 'B': return plan_.quoteBeauty;
    default: return 0;
  }
}

int SpaSim::familyBuilt(char family) const {
  int n = 0;
  for (std::size_t i = startStationCount_; i < plan_.stations.size(); ++i) {
    if (familyOf(plan_.stations[i].type) == family) ++n;
  }
  for (const BuildJob& job : builds_) {
    if (job.kind == BuildJob::Kind::Station && familyOf(job.type) == family) ++n;
  }
  return n;
}

const SpaStationKind* SpaSim::findKind(const std::string& type) const {
  for (const SpaStationKind& k : plan_.catalog)
    if (k.id == type) return &k;
  return nullptr;
}

bool SpaSim::cellHasStation(int cell) const {
  for (const SpaStation& s : plan_.stations)
    if (s.cell == cell) return true;
  for (const BuildJob& job : builds_)
    if (job.kind == BuildJob::Kind::Station && job.cell == cell) return true;
  return false;
}

void SpaSim::resetConstruction() {
  pendingStation_.clear();
  pendingPlatform_ = false;
  builds_.clear();
  platformsBuilt_ = 0;
  if (plan_.stations.size() > startStationCount_) {
    plan_.stations.resize(startStationCount_);
    seats_.resize(plan_.stations.size());
    soothers_.assign(plan_.stations.size(), 0);
  }
  platformReady_ = platformStartReady_;
  for (std::size_t i = 0; i < plan_.stations.size(); ++i) {
    plan_.stations[i].ready = true;
    resizeSeats(i);
  }
  clearOccupants();
  focusedStation_ = -1;
}

void SpaSim::registerPlatformCell(int cell, float x, float y) {
  if (cell < 0) return;
  const std::size_t n = static_cast<std::size_t>(cell) + 1;
  if (platformKnown_.size() < n) {
    platformKnown_.resize(n, 0);
    platformPos_.resize(n);
    platformReady_.resize(n, 0);
    platformStartReady_.resize(n, 0);
  }
  platformKnown_[static_cast<std::size_t>(cell)] = 1;
  platformPos_[static_cast<std::size_t>(cell)] = {x, y};
  bool ready = false;
  for (int start : plan_.startPlatforms)
    if (start == cell) ready = true;
  for (const SpaStation& s : plan_.stations)
    if (s.cell == cell) ready = true;
  platformReady_[static_cast<std::size_t>(cell)] = ready ? 1 : 0;
  platformStartReady_[static_cast<std::size_t>(cell)] = platformReady_[static_cast<std::size_t>(cell)];
}

void SpaSim::selectBuildStation(const std::string& type) {
  pendingPlatform_ = false;
  if (!playing_) {
    note("[rachel] build refused not playing " + type);
    return;
  }
  const SpaStationKind* kind = findKind(type);
  if (!kind) {
    note("[rachel] build refused unknown " + type);
    return;
  }
  for (const SpaStation& s : plan_.stations) {
    if (s.type == type) {
      note("[rachel] build refused sold_out " + type);
      return;
    }
  }
  for (const BuildJob& job : builds_) {
    if (job.kind == BuildJob::Kind::Station && job.type == type) {
      note("[rachel] build refused sold_out " + type);
      return;
    }
  }
  const char family = familyOf(type);
  const int quote = familyQuote(family);
  if (quote <= 0 || familyBuilt(family) >= quote) {
    note("[rachel] build refused locked " + type + " quote=" + std::to_string(quote));
    return;
  }
  pendingStation_ = type;
  note("[rachel] OnStationButtonDown " + type + " cost=" + std::to_string(kind->buildCost) +
       " time=" + std::to_string(kind->buildTime));
}

void SpaSim::selectBuildPlatform() {
  pendingStation_.clear();
  if (!playing_) {
    note("[rachel] build platform refused not playing");
    return;
  }
  if (plan_.platformBuildBudget <= 0 || platformsBuilt_ >= plan_.platformBuildBudget) {
    note("[rachel] build platform refused locked budget=" + std::to_string(plan_.platformBuildBudget));
    return;
  }
  pendingPlatform_ = true;
  note("[rachel] OnDownPlatformButton cost=" + std::to_string(plan_.platformBuildCost) +
       " time=" + std::to_string(plan_.platformBuildTime));
}

void SpaSim::cancelBuildSelection() {
  pendingStation_.clear();
  pendingPlatform_ = false;
  note("[rachel] OnUpPlatformButton");
}

bool SpaSim::nearPlatformCell(float x, float y, int& cell) const {
  cell = -1;
  float best = 40.f * 40.f;
  for (std::size_t i = 0; i < platformKnown_.size(); ++i) {
    if (!platformKnown_[i]) continue;
    const float dx = x - platformPos_[i].x, dy = y - platformPos_[i].y;
    const float d2 = dx * dx + dy * dy;
    if (d2 <= best) {
      best = d2;
      cell = static_cast<int>(i);
    }
  }
  return cell >= 0;
}

bool SpaSim::pressBuild(float x, float y) {
  if (!pendingPlatform_ && pendingStation_.empty()) return false;
  int cell = -1;
  if (!nearPlatformCell(x, y, cell)) return false;
  const float px = platformPos_[static_cast<std::size_t>(cell)].x;
  const float py = platformPos_[static_cast<std::size_t>(cell)].y;
  if (pendingPlatform_) {
    if (platformReady_[static_cast<std::size_t>(cell)]) {
      note("[rachel] build platform refused occupied cell=" + std::to_string(cell));
      return true;
    }
    for (const BuildJob& job : builds_) {
      if (job.kind == BuildJob::Kind::Platform && job.cell == cell) {
        note("[rachel] build platform refused occupied cell=" + std::to_string(cell));
        return true;
      }
    }
    if (platformsBuilt_ >= plan_.platformBuildBudget) {
      note("[rachel] build platform refused locked budget=" + std::to_string(plan_.platformBuildBudget));
      pendingPlatform_ = false;
      return true;
    }
    if (purse_ < plan_.platformBuildCost) {
      note("[rachel] build platform refused funds cost=" + std::to_string(plan_.platformBuildCost) +
           " purse=" + std::to_string(purse_));
      return true;
    }
    purse_ -= plan_.platformBuildCost;
    ++platformsBuilt_;
    BuildJob job;
    job.kind = BuildJob::Kind::Platform;
    job.cell = cell;
    job.left = plan_.platformBuildTime;
    job.x = px;
    job.y = py;
    job.cost = plan_.platformBuildCost;
    builds_.push_back(job);
    pendingPlatform_ = false;
    char buf[192];
    std::snprintf(buf, sizeof buf,
                  "[rachel] build platform cell=%d cost=%d purse=%d time=%d building=task_build_platform", cell,
                  job.cost, purse_, plan_.platformBuildTime);
    note(buf);
    return true;
  }
  const SpaStationKind* kind = findKind(pendingStation_);
  if (!kind) {
    pendingStation_.clear();
    return true;
  }
  if (!platformReady_[static_cast<std::size_t>(cell)]) {
    note("[rachel] build refused no_platform cell=" + std::to_string(cell) + " " + pendingStation_);
    return true;
  }
  if (cellHasStation(cell)) {
    note("[rachel] build refused occupied cell=" + std::to_string(cell) + " " + pendingStation_);
    return true;
  }
  const char family = familyOf(pendingStation_);
  const int quote = familyQuote(family);
  if (quote <= 0 || familyBuilt(family) >= quote) {
    note("[rachel] build refused locked " + pendingStation_ + " quote=" + std::to_string(quote));
    pendingStation_.clear();
    return true;
  }
  if (purse_ < kind->buildCost) {
    note("[rachel] build refused funds cost=" + std::to_string(kind->buildCost) + " purse=" + std::to_string(purse_));
    return true;
  }
  purse_ -= kind->buildCost;
  SpaStation s;
  s.type = pendingStation_;
  s.cell = cell;
  s.clientTime = kind->clientTime;
  s.intakeManna = kind->intakeManna;
  s.sootersCost = kind->sootersCost;
  s.buildCost = kind->buildCost;
  s.buildTime = kind->buildTime;
  s.x = px;
  s.y = py;
  s.placed = true;
  s.ready = false;
  s.maxSeats = kind->maxSeats;
  s.seats = 1;
  s.seatCost = kind->seatCost;
  s.seatBuildTime = kind->seatBuildTime;
  s.fixCost = kind->fixCost;
  s.fixTime = kind->fixTime;
  s.cleanCost = kind->cleanCost;
  s.cleanTime = kind->cleanTime;
  s.lifeClean = kind->lifeClean;
  s.lifeFix = kind->lifeFix;
  s.lifeDemolish = kind->lifeDemolish;
  plan_.stations.push_back(s);
  seats_.emplace_back();
  resizeSeats(plan_.stations.size() - 1);
  soothers_.push_back(0);
  BuildJob job;
  job.kind = BuildJob::Kind::Station;
  job.type = pendingStation_;
  job.cell = cell;
  job.left = kind->buildTime;
  job.x = px;
  job.y = py;
  job.cost = kind->buildCost;
  builds_.push_back(job);
  char buf[220];
  std::snprintf(buf, sizeof buf,
                "[rachel] build station %s cell=%d cost=%d purse=%d time=%d building=task_build_station",
                pendingStation_.c_str(), cell, kind->buildCost, purse_, kind->buildTime);
  note(buf);
  pendingStation_.clear();
  return true;
}

const char* SpaSim::buildKindName(BuildJob::Kind kind) {
  switch (kind) {
    case BuildJob::Kind::Station: return "station";
    case BuildJob::Kind::Platform: return "platform";
    case BuildJob::Kind::Seat: return "seat";
    case BuildJob::Kind::Fix: return "fix";
    case BuildJob::Kind::Clean: return "clean";
    case BuildJob::Kind::Chair: return "chair";
    case BuildJob::Kind::Table: return "table";
    case BuildJob::Kind::Soothers: return "soothers";
    case BuildJob::Kind::Drink: return "drink";
  }
  return "station";
}

bool SpaSim::parseBuildKind(std::string_view name, BuildJob::Kind& kind) {
  if (name == "station") kind = BuildJob::Kind::Station;
  else if (name == "platform") kind = BuildJob::Kind::Platform;
  else if (name == "seat") kind = BuildJob::Kind::Seat;
  else if (name == "fix") kind = BuildJob::Kind::Fix;
  else if (name == "clean") kind = BuildJob::Kind::Clean;
  else if (name == "chair") kind = BuildJob::Kind::Chair;
  else if (name == "table") kind = BuildJob::Kind::Table;
  else if (name == "soothers") kind = BuildJob::Kind::Soothers;
  else if (name == "drink") kind = BuildJob::Kind::Drink;
  else return false;
  return true;
}

int SpaSim::buildSlots() const {
  // Unhired days keep the prior parallel build behaviour (Rachel / scene). Hired workers cap concurrency.
  if (workers_ <= 0) return static_cast<int>(builds_.size());
  return workers_;
}

int SpaSim::idleWorkers() const {
  if (workers_ <= 0) return 0;
  const int busy = std::min(static_cast<int>(builds_.size()), workers_);
  return std::max(0, workers_ - busy);
}

void SpaSim::tickBuilds(double dt) {
  if (builds_.empty()) return;
  const int slots = buildSlots();
  std::vector<BuildJob> rest;
  int active = 0;
  for (BuildJob& job : builds_) {
    if (active >= slots) {
      rest.push_back(job);
      continue;
    }
    ++active;
    job.left -= dt;
    if (job.left > 0.001) {
      rest.push_back(job);
      continue;
    }
    if (job.kind == BuildJob::Kind::Platform) {
      if (job.cell >= 0 && static_cast<std::size_t>(job.cell) < platformReady_.size())
        platformReady_[static_cast<std::size_t>(job.cell)] = 1;
      note("[rachel] build complete platform cell=" + std::to_string(job.cell) + " OnPlatformBuilded");
      if (onPlatformReady_) onPlatformReady_(job.cell, job.x, job.y);
      continue;
    }
    if (job.kind == BuildJob::Kind::Station) {
      for (SpaStation& s : plan_.stations) {
        if (s.type != job.type || s.cell != job.cell) continue;
        s.ready = true;
        s.placed = true;
        s.x = job.x;
        s.y = job.y;
        note("[rachel] build complete station " + s.type + " cell=" + std::to_string(s.cell) + " OnStationCompleted");
        if (onStationReady_) onStationReady_(s);
        break;
      }
      continue;
    }
    if (job.kind == BuildJob::Kind::Drink) {
      const int di = job.drinkKind;
      if (di >= 0 && di < 3) {
        drinkReady_[di] = 1;
        drinkCups_[di] = di == 0 ? 1 : 0;  // water is ready to serve; juice/tea need prep
        note(std::string("[rachel] build complete drink ") + drinkName(static_cast<DrinkKind>(di)) +
             " OnTaskComplited task_build_drink");
      }
      continue;
    }
    // Seat / fix / clean / furniture / soothers complete logs are emitted by their buy paths today.
    note(std::string("[rachel] build complete ") + buildKindName(job.kind) +
         (job.type.empty() ? "" : " " + job.type));
  }
  builds_ = std::move(rest);
}

void SpaSim::armPatience() {
  for (std::size_t i = 0; i < runs_.size() && i < plan_.clients.size(); ++i) {
    runs_[i].patience = plan_.clients[i].patience;
    runs_[i].waitBudget = plan_.clients[i].patience;
    runs_[i].waitUntil = 0;
  }
}

void SpaSim::beginWait(std::size_t client) {
  if (client >= runs_.size()) return;
  ClientRun& r = runs_[client];
  r.waitUntil = time_ + std::max(0.0, r.patience);
}

void SpaSim::armMeters() {
  for (std::size_t i = 0; i < runs_.size() && i < plan_.clients.size(); ++i) {
    runs_[i].meter = plan_.clients[i].startNirvana;
    runs_[i].services = 0;
    runs_[i].readyLeft = 0;
    runs_[i].wishGate = 0;
    runs_[i].readyAt = 0;
  }
}

void SpaSim::note(const std::string& line) {
  if (log_) log_(line);
}

void SpaSim::cue(const std::string& name) {
  if (cue_) cue_(name);
}

int SpaSim::currentRangeMode() const {
  if (plan_.musicFamily.empty() || plan_.goals.clients <= 0) return 1;
  const int percent =
      static_cast<int>(static_cast<double>(nirvana_) * 100.0 / static_cast<double>(plan_.goals.clients));
  if (percent >= plan_.musicRange2) return 3;
  if (percent >= plan_.musicRange1) return 2;
  return 1;
}

bool SpaSim::roomMusicSharesSpa() const {
  // Bamboo's spa bed already uses the Nirvana arrangement, so occupancy steps advance that bed in-play.
  return plan_.musicFamily == "nirvana";
}

bool SpaSim::roomMusicActive() const { return roomMusicSharesSpa() || roomMusicLive_; }

void SpaSim::syncMusic() {
  if (!playing_ || stopped_ || end_ != SpaEnd::None) return;
  int rangeMode = 1;
  if (!plan_.musicFamily.empty() && plan_.goals.clients > 0) {
    // The EXE truncates (nirvana / client goal) * 100. Below music_range_1 is mode 1, then mode 2, then mode 3.
    const int percent = static_cast<int>(static_cast<double>(nirvana_) * 100.0 / static_cast<double>(plan_.goals.clients));
    int band = 0;
    if (percent >= plan_.musicRange2) band = 2;
    else if (percent >= plan_.musicRange1) band = 1;
    rangeMode = band + 1;
    if (band > musicBand_) {
      musicBand_ = band;
      const std::string event = plan_.musicFamily + "_mode_" + std::to_string(rangeMode);
      char buf[160];
      std::snprintf(buf, sizeof buf, "[rachel] music_range percent=%d band=%d %s", percent, band, event.c_str());
      note(buf);
      cue(event);
    }
  }
  // The room posts after the range cue, and only when its step is a higher nirvana mode.
  postRoomMode(rangeMode);
}

void SpaSim::postRoomMode(int rangeMode, bool force) {
  if (roomMode_ <= rangeMode) return;
  if (!force && roomMode_ <= roomPostedMode_) return;
  // Tokyo / New Age / Asian / Roman keep their spa family on the music channel until the Nirvana Room
  // overlay opens. Only Bamboo (musicFamily nirvana) lets occupancy advance the bed during spa play.
  if (!roomMusicActive()) return;
  roomPostedMode_ = roomMode_;
  const std::string event = "nirvana_mode_" + std::to_string(roomMode_);
  note("[rachel] nirvana_room music " + event);
  cue(event);
}

void SpaSim::restoreSpaMusic() {
  // Leaving the Nirvana Room returns non-Bamboo retreats to the location arrangement for the current band.
  if (roomMusicSharesSpa() || plan_.musicFamily.empty()) return;
  int band = musicBand_;
  if (band < 0) band = currentRangeMode() - 1;
  const std::string event = plan_.musicFamily + "_mode_" + std::to_string(band + 1);
  note("[rachel] music_restore " + event);
  cue(event);
}

void SpaSim::ensureRoomSim() {
  if (!room_ && !plan_.nirvanaSeats.empty()) room_.emplace(plan_.nirvanaSeats);
}

void SpaSim::enterNirvanaRoom(std::size_t client) {
  if (plan_.nirvanaSeats.empty()) return;
  ensureRoomSim();
  if (roomSeated_ >= static_cast<int>(plan_.nirvanaSeats.size())) {
    note("[rachel] nirvana_room full client " + std::to_string(client));
    return;
  }
  ++roomSeated_;
  if (!roomVectorPicked_ || roomSeated_ == 1 ||
      (roomSeated_ == plan_.nirvanaMusicMedium + 1) || (roomSeated_ == plan_.nirvanaMusicLong + 1)) {
    // Re-roll when crossing a band edge (10→11, 20→21) or on the first seat. Empty room keeps no vector.
    roomVector_ = pickNirvanaMusicVector(roomSeated_, plan_.nirvanaMusicMedium, plan_.nirvanaMusicLong, rng_);
    roomVectorPicked_ = true;
    char pick[120];
    std::snprintf(pick, sizeof pick, "[rachel] nirvana_room vector_pick band=%d index=%d absolute=%d vector=%s",
                  roomVector_.band, roomVector_.index, roomVector_.band * 4 + roomVector_.index,
                  joinNirvanaModes(roomVector_).c_str());
    note(pick);
  }
  if (room_) {
    const SpaClient& c = plan_.clients[client];
    room_->seatClient(static_cast<int>(client), c.preferred, c.archetype);
  }
  roomMode_ = nirvanaMusicModeAt(roomVector_, roomSeated_);
  const std::string listed = joinNirvanaModes(roomVector_);
  char buf[160];
  std::snprintf(buf, sizeof buf, "[rachel] nirvana_room step=%d/7 seats=%d/%zu vector=%s", roomMode_, roomSeated_,
                plan_.nirvanaSeats.size(), listed.c_str());
  note(buf);
}

void SpaSim::applyLossNirvana(std::size_t client) {
  if (client >= plan_.clients.size()) return;
  const int delta = plan_.clients[client].lossNirvana;
  if (delta == 0) return;
  karma_ += delta;
  note("[rachel] loss_nirvana client " + std::to_string(client) + " karma " + std::to_string(delta));
  hud();
}

void SpaSim::rebuildNirvanaRoom() {
  roomSeated_ = 0;
  if (!plan_.nirvanaSeats.empty()) {
    for (const ClientRun& r : runs_)
      if (r.phase == Phase::Departed && roomSeated_ < static_cast<int>(plan_.nirvanaSeats.size())) ++roomSeated_;
  }
  if (roomSeated_ <= 0) {
    roomMode_ = 0;
    roomVectorPicked_ = false;
    return;
  }
  if (!roomVectorPicked_) {
    roomVector_ = pickNirvanaMusicVector(roomSeated_, plan_.nirvanaMusicMedium, plan_.nirvanaMusicLong, rng_);
    roomVectorPicked_ = true;
  }
  roomMode_ = nirvanaMusicModeAt(roomVector_, roomSeated_);
}

void SpaSim::awardRoomBonus(const char* how) {
  const int bonus = plan_.effectNirvanaBonus > 0 ? plan_.effectNirvanaBonus : 100;
  karma_ += bonus;
  roomBonusKarma_ = bonus;
  note(std::string("[rachel] nirvana_room ") + how + " bonus=" + std::to_string(bonus) + " karma=" +
       std::to_string(karma_));
  hud();
}

NirvanaRoomPhase SpaSim::roomPhase() const {
  return room_ ? room_->phase() : NirvanaRoomPhase::Closed;
}

void SpaSim::onToNirvanaRoom() {
  ensureRoomSim();
  if (!room_) {
    note("[rachel] OnToNirvanaRoom ignored");
    return;
  }
  room_->open();
  roomMusicLive_ = true;
  note("[rachel] OnToNirvanaRoom seats=" + std::to_string(room_->seated()) + "/" +
       std::to_string(plan_.nirvanaSeats.size()) + " satisfied=" + std::to_string(room_->satisfiedCount()));
  // Non-Bamboo spas deferred occupancy cues; force the room arrangement now that the overlay is open.
  postRoomMode(currentRangeMode(), true);
}

void SpaSim::onSkipNirvana() {
  ensureRoomSim();
  if (!room_) {
    note("[rachel] OnSkipNirvana ignored");
    return;
  }
  if (room_->phase() == NirvanaRoomPhase::Closed) room_->open();
  const bool award = room_->skip();
  note("[rachel] OnSkipNirvana");
  if (award) awardRoomBonus("skip");
  roomMusicLive_ = false;
  restoreSpaMusic();
}

void SpaSim::onExitFromNirvana() {
  ensureRoomSim();
  if (!room_) {
    note("[rachel] OnExitFromNirvana ignored");
    return;
  }
  if (room_->phase() == NirvanaRoomPhase::Open) {
    const bool award = room_->allSatisfied() ? room_->solve() : room_->skip();
    note("[rachel] OnExitFromNirvana satisfied=" + std::to_string(room_->satisfiedCount()) + "/" +
         std::to_string(room_->seated()));
    if (award) awardRoomBonus(room_->phase() == NirvanaRoomPhase::Solved ? "solved" : "skip");
  } else {
    note("[rachel] OnExitFromNirvana");
  }
  roomMusicLive_ = false;
  restoreSpaMusic();
}

bool SpaSim::onCushionClick(const std::string& seatId) {
  ensureRoomSim();
  if (!room_ || room_->phase() != NirvanaRoomPhase::Open) {
    note("[rachel] OnCushionClick ignored " + seatId);
    return false;
  }
  int seat = -1;
  if (seatId.size() > 4 && seatId.compare(0, 4, "seat") == 0) seat = std::atoi(seatId.c_str() + 4);
  if (seat < 0) {
    note("[rachel] OnCushionClick bad " + seatId);
    return false;
  }
  const int before = room_->selectedSeat();
  if (!room_->cushionClick(seat)) {
    note("[rachel] OnCushionClick refuse " + seatId);
    return false;
  }
  if (before < 0) {
    note("[rachel] OnCushionClick select " + seatId + " client=" +
         std::to_string(room_->occupancy()[static_cast<std::size_t>(seat)]));
  } else {
    note("[rachel] OnCushionClick move seat" + std::to_string(before) + " -> " + seatId +
         " satisfied=" + std::to_string(room_->satisfiedCount()) + "/" + std::to_string(room_->seated()));
  }
  return true;
}

bool SpaSim::onCrystalClick(float x, float y) {
  if (!plan_.crystal.enable || !crystal_.visible) return false;
  const float dx = x - crystal_.x, dy = y - crystal_.y;
  if (dx * dx + dy * dy > 40.f * 40.f) return false;
  const int stage = std::clamp(crystal_.stage, 1, 5);
  const int pay = plan_.crystal.manna * stage;
  karma_ += pay;
  crystal_.chain += 1;
  const int chain = crystal_.chain;
  note("[rachel] crystal click stage=" + std::to_string(stage) + " karma +" + std::to_string(pay) +
       " chain=" + std::to_string(chain));
  if (stage >= 2) cue("crystal_multiplier" + std::to_string(std::min(stage, 5)));
  else cue("click_crystal");
  crystal_.visible = false;
  crystal_.stage = 1;
  crystal_.left = plan_.crystal.minInvisible;
  if (rng_) {
    const double span = std::max(0.0, plan_.crystal.maxInvisible - plan_.crystal.minInvisible);
    crystal_.left = plan_.crystal.minInvisible + span * rng_->uniform();
  }
  hud();
  return true;
}

void SpaSim::noteChainBonus() {
  // help5: correct stations in a short period. Keep this under Bamboo L1's seat spacing and the
  // unit-test ticks between clients so campaign awards stay stable; rapid assigns still chain.
  const double window = 1.5;
  if (lastCorrectSeatAt_ >= 0 && time_ - lastCorrectSeatAt_ <= window + 0.001) {
    ++chainLength_;
  } else {
    chainLength_ = 1;
  }
  lastCorrectSeatAt_ = time_;
  if (chainLength_ < 2) return;
  const int pay = 10 * chainLength_;
  karma_ += pay;
  note("[rachel] chain bonus n=" + std::to_string(chainLength_) + " karma +" + std::to_string(pay));
  hud();
}

void SpaSim::checkClientPairs() {
  for (ClientPairGoal& g : plan_.clientPairs) {
    if (g.awarded) continue;
    if (time_ + 0.001 < g.whenAppear) continue;
    if (g.time > 0 && time_ > g.whenAppear + g.time + 0.001) continue;
    bool a = false, b = false;
    for (std::size_t i = 0; i < runs_.size(); ++i) {
      if (runs_[i].phase != Phase::Ready && runs_[i].phase != Phase::Waiting && runs_[i].phase != Phase::Serving)
        continue;
      const SpaClient& c = plan_.clients[i];
      if (c.archetype == g.client1 || c.preferred == g.client1) a = true;
      if (c.archetype == g.client2 || c.preferred == g.client2) b = true;
    }
    if (!(a && b)) continue;
    g.awarded = true;
    const int pay = plan_.pairsManna;
    karma_ += pay;
    note("[rachel] pair bonus " + g.client1 + "+" + g.client2 + " karma +" + std::to_string(pay));
    hud();
  }
}

void SpaSim::spawnCrystal() {
  crystal_.visible = true;
  crystal_.stage = 1;
  crystal_.left = plan_.crystal.minVisible;
  if (rng_) {
    const double span = std::max(0.0, plan_.crystal.maxVisible - plan_.crystal.minVisible);
    crystal_.left = plan_.crystal.minVisible + span * rng_->uniform();
  }
  crystal_.x = 200.f + static_cast<float>((roomSeated_ * 37) % 400);
  crystal_.y = 120.f + static_cast<float>((nirvana_ * 53) % 280);
  note("[rachel] crystal spawn stage=1 at " + std::to_string(static_cast<int>(crystal_.x)) + "," +
       std::to_string(static_cast<int>(crystal_.y)));
}

void SpaSim::tickCrystals(double dt) {
  if (!plan_.crystal.enable) return;
  if (!crystalArmed_) {
    crystalArmed_ = true;
    crystal_.visible = false;
    crystal_.left = plan_.crystal.minInvisible;
    if (rng_) {
      const double span = std::max(0.0, plan_.crystal.maxInvisible - plan_.crystal.minInvisible);
      crystal_.left = plan_.crystal.minInvisible + span * rng_->uniform();
    }
  }
  crystal_.left -= dt;
  if (crystal_.left > 0) {
    if (crystal_.visible) {
      // Grow through stages while visible.
      const double life = std::max(0.001, plan_.crystal.maxVisible);
      const double spent = life - crystal_.left;
      const int stage = std::clamp(1 + static_cast<int>(spent / (life / 5.0)), 1, 5);
      if (stage != crystal_.stage) {
        crystal_.stage = stage;
        note("[rachel] crystal grow stage=" + std::to_string(stage));
      }
    }
    return;
  }
  if (crystal_.visible) {
    note("[rachel] crystal burst stage=" + std::to_string(crystal_.stage) + " chain reset");
    crystal_.visible = false;
    crystal_.chain = 0;
    crystal_.stage = 1;
    crystal_.left = plan_.crystal.minInvisible;
    if (rng_) {
      const double span = std::max(0.0, plan_.crystal.maxInvisible - plan_.crystal.minInvisible);
      crystal_.left = plan_.crystal.minInvisible + span * rng_->uniform();
    }
    return;
  }
  spawnCrystal();
}

void SpaSim::completeOptionalGoal(const std::string& type) {
  for (OptionalGoal& g : plan_.optionalGoals) {
    if (!g.present || g.done || g.type != type) continue;
    g.done = true;
    int pay = 0;
    if (g.bonus) {
      pay = plan_.optionalGoalBonus;
      karma_ += pay;
    }
    note("[rachel] optional_goal type=" + type + " bonus=" + std::to_string(pay) + (g.bonus ? " green" : " purple"));
    hud();
    return;
  }
}

void SpaSim::noteRachelBonus(const std::string& where) {
  const double hold = plan_.rachelSpeedTime > 0 ? plan_.rachelSpeedTime : 60;
  rachelSpeedUntil_ = time_ + hold;
  note("[rachel] rachel bonus speed where=" + where + " factor=" + secs(plan_.rachelSpeedFactor) +
       " until=" + secs(rachelSpeedUntil_));
}

void SpaSim::applyNirvanaEffect(int station) {
  if (station < 0 || static_cast<std::size_t>(station) >= plan_.stations.size()) return;
  const SpaStation& s = plan_.stations[static_cast<std::size_t>(station)];
  if (s.seats < 3) return;
  if (occupiedSeats(static_cast<std::size_t>(station)) < s.seats) return;
  const int bump = plan_.nirvanaEffectBoost > 0 ? plan_.nirvanaEffectBoost : 1;
  int boosted = 0;
  for (std::size_t i = 0; i < runs_.size(); ++i) {
    ClientRun& r = runs_[i];
    if (r.phase != Phase::Serving || r.station != station) continue;
    if (r.meter >= plan_.meterFull) continue;
    const int before = r.meter;
    r.meter = std::min(plan_.meterFull, r.meter + bump);
    ++boosted;
    note("[rachel] nirvana_effect client " + std::to_string(i) + " station " + s.type + " meter " +
         std::to_string(before) + "->" + std::to_string(r.meter));
  }
  if (boosted > 0) {
    note("[rachel] nirvana_effect station " + s.type + " clients=" + std::to_string(boosted) + " boost=" +
         std::to_string(bump));
    noteRachelBonus(s.type);
  }
}

void SpaSim::placeStation(const std::string& type, float x, float y) {
  SpaStation* fallback = nullptr;
  for (SpaStation& s : plan_.stations) {
    if (s.type != type) continue;
    if (!s.placed) {
      s.x = x;
      s.y = y;
      s.placed = true;
      return;
    }
    if (!fallback) fallback = &s;
  }
  if (fallback) {
    fallback->x = x;
    fallback->y = y;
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
  // When a level locks hiring (allow_employ=0), start_count is the only roster (Roman L3 workers,
  // Asian/Roman L1 assistants). Hireable days still start at 0 so Bamboo L1 keeps the 420/3 path.
  if (!plan_.workerAllow && plan_.workerStart > 0) workers_ = plan_.workerStart;
  if (!plan_.assistantAllow && plan_.assistantStart > 0) assistants_ = plan_.assistantStart;
  note("[rachel] clock started");
  if (plan_.workerCost || plan_.assistantCost || plan_.purse || plan_.workerAllow || plan_.assistantAllow ||
      plan_.workerMax || plan_.assistantMax || plan_.effectNirvanaBonus) {
    char buf[400];
    std::snprintf(buf, sizeof buf,
                  "[rachel] staff worker cost=%d salary=%d time_salary=%d start=%d max=%d allow=%d "
                  "assistant cost=%d salary=%d time_salary=%d start=%d max=%d allow=%d purse=%d "
                  "effect_nirvana_bonus=%d floor=0 roster=%d/%d",
                  plan_.workerCost, plan_.workerSalary, plan_.workerSalaryEvery, plan_.workerStart, plan_.workerMax,
                  plan_.workerAllow ? 1 : 0, plan_.assistantCost, plan_.assistantSalary, plan_.assistantSalaryEvery,
                  plan_.assistantStart, plan_.assistantMax, plan_.assistantAllow ? 1 : 0, purse_,
                  plan_.effectNirvanaBonus, workers_, assistants_);
    note(buf);
  }
  {
    char buf[240];
    std::snprintf(buf, sizeof buf,
                  "[rachel] build quote energy=%d relax=%d beauty=%d platform_cost=%d platform_time=%d "
                  "platform_budget=%d auto=%d purse=%d",
                  plan_.quoteEnergy, plan_.quoteRelax, plan_.quoteBeauty, plan_.platformBuildCost,
                  plan_.platformBuildTime, plan_.platformBuildBudget, plan_.autoPlaceStations ? 1 : 0, purse_);
    note(buf);
  }
  {
    char buf[240];
    std::snprintf(buf, sizeof buf,
                  "[rachel] drinks water=%d juice=%d tea=%d bonus=%d/%d/%d max_simultaneous=%d max_in_level=%d "
                  "time_when_trauma=%.0f",
                  plan_.drinkCost[0], plan_.drinkCost[1], plan_.drinkCost[2], plan_.drinkBonus[0], plan_.drinkBonus[1],
                  plan_.drinkBonus[2], plan_.drinkMaxSimultaneous, plan_.drinkMaxInLevel, plan_.timeWhenTrauma);
    note(buf);
  }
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
  armPatience();
  armMeters();
  selected_ = -1;
  focusedStation_ = -1;
  karma_ = 0;
  nirvana_ = 0;
  roomSeated_ = 0;
  roomMode_ = 0;
  roomMusicLive_ = false;
  workers_ = 0;
  assistants_ = 0;
  workerEpoch_ = 0;
  assistantEpoch_ = 0;
  for (int i = 0; i < 3; ++i) {
    drinkOwned_[i] = 0;
    drinkReady_[i] = 0;
    drinkCups_[i] = 0;
  }
  drinksServed_ = 0;
  drinkPrep_ = -1;
  drinkPrepLeft_ = 0;
  if (hasDayStart_) {
    applyRetreatState(dayStart_);
    note("[rachel] day-start restore purse=" + std::to_string(purse_) + " stations=" +
         std::to_string(plan_.stations.size()));
  } else {
    purse_ = plan_.purse;
    resetConstruction();
  }
  clearOccupants();
  time_ = 0;
  end_ = SpaEnd::None;
  endFresh_ = false;
  hudKarma_ = -1;
  hudNirvana_ = -1;
  goalsNoted_ = false;
  stopped_ = false;
  startedOnce_ = false;
  playing_ = false;
  // The mode already reached stays. A later band can still advance; the environment bed is not started again.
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
    // Day karma banks into the location purse so later Bamboo/Tokyo days can still build/hire.
    purse_ += karma_;
    char buf[80];
    std::snprintf(buf, sizeof buf, "[rachel] win karma=%d/%d nirvana=%d/%d", karma_, plan_.goals.karma, nirvana_,
                  plan_.goals.clients);
    note(buf);
    note("[rachel] bank karma +" + std::to_string(karma_) + " purse=" + std::to_string(purse_));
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

int SpaSim::readyCount() const {
  int n = 0;
  for (const ClientRun& r : runs_)
    if (r.phase == Phase::Ready) ++n;
  return n;
}

bool SpaSim::goalsMet() const {
  return nirvana_ >= plan_.goals.clients && karma_ >= plan_.goals.karma;
}

void SpaSim::noteGoals() {
  if (goalsNoted_ || !goalsMet()) return;
  goalsNoted_ = true;
  char buf[96];
  std::snprintf(buf, sizeof buf, "[rachel] goals met karma=%d/%d nirvana=%d/%d finish ready", karma_, plan_.goals.karma,
                nirvana_, plan_.goals.clients);
  note(buf);
}

void SpaSim::gong(bool manual) {
  if (!playing_ || stopped_ || end_ != SpaEnd::None) return;
  sendReady(manual);
}

void SpaSim::finish() {
  if (!playing_ || stopped_ || end_ != SpaEnd::None) {
    note("[rachel] DownClosedTimer ignored");
    return;
  }
  if (!goalsMet()) {
    note("[rachel] DownClosedTimer ignored goals unmet");
    return;
  }
  note("[rachel] DownClosedTimer");
  resolve(SpaEnd::Win);
}

void SpaSim::sendReady(bool manual) {
  std::vector<std::size_t> ready;
  double oldest = time_;
  for (std::size_t i = 0; i < runs_.size(); ++i) {
    if (runs_[i].phase != Phase::Ready) continue;
    ready.push_back(i);
    oldest = std::min(oldest, runs_[i].readyAt);
  }
  if (ready.empty()) {
    if (manual) note("[rachel] OnGongDown empty");
    return;
  }
  const int n = static_cast<int>(ready.size());
  int groupBonus = 0;
  if (n >= 2) groupBonus += plan_.pairsManna + (n - 2) * plan_.pairsDelta;
  if (manual && n >= plan_.timeBonusMinClients && plan_.timeBonusWindow > 0 &&
      time_ - oldest <= plan_.timeBonusWindow + 0.001) {
    groupBonus += plan_.timeBonusManna + std::max(0, n - plan_.timeBonusMinClients) * plan_.timeBonusDelta;
  }
  const int share = n > 0 ? groupBonus / n : 0;
  int rem = groupBonus - share * n;
  char head[120];
  std::snprintf(head, sizeof head, "[rachel] %s clients=%d bonus=%d", manual ? "OnGongDown" : "gong timeout", n,
                groupBonus);
  note(head);
  checkClientPairs();
  for (std::size_t idx = 0; idx < ready.size(); ++idx) {
    const std::size_t i = ready[idx];
    ClientRun& r = runs_[i];
    int pay = r.award + share + (static_cast<int>(idx) < rem ? 1 : 0);
    if (pay < 0) pay = 0;
    karma_ += pay;
    ++nirvana_;
    const std::string station = r.station >= 0 ? plan_.stations[static_cast<std::size_t>(r.station)].type : std::string();
    char buf[140];
    std::snprintf(buf, sizeof buf, "[rachel] depart client %zu station %s karma +%d = %d nirvana %d/%d", i,
                  station.c_str(), pay, karma_, nirvana_, plan_.goals.clients);
    note(buf);
    enterNirvanaRoom(i);
    r.phase = Phase::Departed;
    r.award = 0;
    r.readyLeft = 0;
    r.station = -1;
    departWalk(i);
  }
  syncMusic();
  hud();
  noteGoals();
}

void SpaSim::scoreDayEnd() {
  // Last call: re-seat only clients who already progressed a wish this day (meter above start_nirvana),
  // finish in-progress services, then gong. Fresh waiting arrivals stay unserved — seating them here
  // would invent a free last-tick clear and break the Bamboo L1 420/3 baseline (M4/R2).
  for (std::size_t i = 0; i < runs_.size(); ++i) {
    ClientRun& r = runs_[i];
    if (r.phase != Phase::Waiting) continue;
    if (r.meter > plan_.clients[i].startNirvana) r.wishGate = 0;
    else r.wishGate = time_ + 1e9;
  }
  seatWaitingClients(64);
  for (std::size_t i = 0; i < runs_.size(); ++i) {
    ClientRun& r = runs_[i];
    if (r.phase != Phase::Serving) continue;
    r.serveLeft = 0;
    r.serveTotal = 0;
  }
  serve(0.001);
  if (readyCount() > 0) sendReady(false);
  if (goalsMet()) resolve(SpaEnd::Win);
  else if (nirvana_ < plan_.goals.clients) resolve(SpaEnd::FailClients);
  else resolve(SpaEnd::FailKarma);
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
      note("[rachel] arrive client " + std::to_string(i) + " at " + secs(c.arrive) + "s wants " + wishText(c));
      applyTrauma(i);
      r.waitBudget = r.patience;
      beginWait(i);
      // Anchor the first wait on arrive so a coarse tick(arrive+patience) still expires (D2 leave path).
      r.waitUntil = c.arrive + std::max(0.0, r.patience);
      beginWalk(i, waitPoint(i));
    }
    // Each Waiting period has its own deadline (arrive or next_wish). Multi-wish returns do not keep
    // the arrive-time window — otherwise later Bamboo/Tokyo days cannot finish a meter.
    if (r.phase == Phase::Waiting && time_ + 0.001 >= r.waitUntil) {
      r.phase = Phase::Left;
      if (selected_ == static_cast<int>(i)) selected_ = -1;
      applyLossNirvana(i);
      note("[rachel] leave client " + std::to_string(i) + " unserved");
      departWalk(i);
    }
  }
}

void SpaSim::serve(double dt) {
  // rachal_speed: while the Rachel bonus window is open, services complete at speed_factor (config 2.0).
  double serveDt = dt;
  if (rachelSpeedUntil_ > time_ + 0.001 && plan_.rachelSpeedFactor > 1.0) serveDt *= plan_.rachelSpeedFactor;
  for (std::size_t i = 0; i < runs_.size(); ++i) {
    ClientRun& r = runs_[i];
    if (r.phase != Phase::Serving) continue;
    r.serveLeft -= serveDt;
    if (r.serveLeft > 0) continue;
    r.serveTotal = 0;
    const int stationIdx = r.station;
    freeClientSeat(i);
    if (stationIdx >= 0) noteWear(static_cast<std::size_t>(stationIdx));
    const SpaClient& c = plan_.clients[i];
    const std::string station =
        stationIdx >= 0 ? plan_.stations[static_cast<std::size_t>(stationIdx)].type : std::string();
    const int before = r.meter;
    r.meter = std::min(plan_.meterFull, r.meter + plan_.nirvanaGood);
    ++r.services;
    r.soothed = false;
    char buf[160];
    std::snprintf(buf, sizeof buf, "[rachel] service client %zu station %s award=%d meter %d->%d", i, station.c_str(),
                  r.award, before, r.meter);
    note(buf);
    cue("client_finish");
    if (r.meter >= plan_.meterFull) {
      r.phase = Phase::Ready;
      r.readyLeft = plan_.gongDelay;
      r.readyAt = time_;
      std::snprintf(buf, sizeof buf, "[rachel] ready client %zu gong=%.0fs", i, plan_.gongDelay);
      note(buf);
      beginWalk(i, waitPoint(i));
    } else {
      r.phase = Phase::Waiting;
      const double gate = r.services <= 1 ? c.waitNextWish1 : c.waitNextWish2;
      r.wishGate = time_ + gate;
      r.station = -1;
      r.patience = r.waitBudget;
      beginWait(i);
      std::snprintf(buf, sizeof buf, "[rachel] next_wish client %zu meter=%d/%d wait=%.0fs", i, r.meter, plan_.meterFull,
                    gate);
      note(buf);
      beginWalk(i, waitPoint(i));
    }
    if (!playing_) return;
  }
  // Auto-send Ready clients whose remainder_gong timer has elapsed.
  bool timedOut = false;
  for (ClientRun& r : runs_) {
    if (r.phase != Phase::Ready) continue;
    r.readyLeft -= dt;
    if (r.readyLeft <= 0) timedOut = true;
  }
  if (timedOut) sendReady(false);
}

void SpaSim::tick(double dtSeconds) {
  if (!playing_ || stopped_ || end_ != SpaEnd::None) return;
  if (dtSeconds < 0) dtSeconds = 0;
  time_ += dtSeconds;
  tickBuilds(dtSeconds);
  tickDrinkPrep(dtSeconds);
  tickIncidents(dtSeconds);
  tickCrystals(dtSeconds);
  checkClientPairs();
  paySalaries();
  arriveAndWait();
  if (!playing_) return;
  workerHelp();
  if (!playing_) return;
  advanceWalks(dtSeconds);
  if (!playing_) return;
  serve(dtSeconds);
  if (!playing_) return;
  if (plan_.daySeconds > 0 && time_ + 0.001 >= plan_.daySeconds) scoreDayEnd();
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
    if (!s.placed || !s.ready) continue;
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
  if (!pendingStation_.empty() || pendingPlatform_) {
    if (nearPlatformCell(x, y, unused)) return true;
  }
  return nearStaff(x, y) || nearGong(x, y) || nearFinish(x, y) || nearestClient(x, y, unused) ||
         nearestStation(x, y, unused);
}

void SpaSim::tryAssign(int client, int station) {
  if (client < 0 || station < 0 || static_cast<std::size_t>(client) >= runs_.size()) return;
  ClientRun& r = runs_[static_cast<std::size_t>(client)];
  if (r.phase != Phase::Waiting) return;
  if (time_ + 0.001 < r.wishGate) {
    note("[rachel] wish_gate client " + std::to_string(client) + " until " + secs(r.wishGate));
    return;
  }
  const SpaStation& s = plan_.stations[static_cast<std::size_t>(station)];
  if (!s.ready) {
    note("[rachel] building " + s.type + " refused client " + std::to_string(client));
    return;
  }
  const SpaClient& c = plan_.clients[static_cast<std::size_t>(client)];
  if (!clientWants(c, s.type)) {
    const bool sameFamily = sameFamilyWish(c, s.type);
    const double cut = sameFamily ? c.incorrectStation : c.notType;
    const int delta = sameFamily ? c.notStationKarma : c.notTypeKarma;
    if (cut > 0.0 || delta != 0) {
      const double before = r.patience;
      const double loss = std::min(std::max(cut, 0.0), 100.0);
      const double remain = std::max(0.0, r.waitUntil - time_);
      r.patience = before * (100.0 - loss) / 100.0;
      r.waitUntil = time_ + remain * (100.0 - loss) / 100.0;
      karma_ += delta;
      note(std::string("[rachel] ") + (sameFamily ? "incorrect_station" : "not_type") + " client " + std::to_string(client) +
           " station " + s.type + " value=" + secs(cut) + " karma " + std::to_string(delta) + " patience " + secs(before) +
           " -> " + secs(r.patience));
      if (r.patience <= 0.05 || r.waitUntil <= time_ + 0.05) {
        r.phase = Phase::Left;
        if (selected_ == client) selected_ = -1;
        applyLossNirvana(static_cast<std::size_t>(client));
        note("[rachel] leave client " + std::to_string(client) + " unserved");
        departWalk(static_cast<std::size_t>(client));
      }
      hud();
      return;
    }
    note("[rachel] mismatch " + s.type + " rejected client " + std::to_string(client) + " wants " + wishText(c));
    return;
  }
  if (s.broken) {
    note("[rachel] broken " + s.type + " rejected client " + std::to_string(client));
    selected_ = -1;
    focusedStation_ = station;
    return;
  }
  const int seat = freeSeatIndex(static_cast<std::size_t>(station));
  if (seat < 0) {
    note("[rachel] busy " + s.type + " rejected client " + std::to_string(client) + " seats=" +
         std::to_string(occupiedSeats(static_cast<std::size_t>(station))) + "/" + std::to_string(s.seats));
    return;
  }
  r.phase = Phase::Serving;
  r.station = station;
  const int base = s.intakeManna * s.clientTime;
  int extra = 0;
  double extraTime = 0;
  applyDrinkBonuses(static_cast<std::size_t>(client), station, extra, extraTime);
  r.serveLeft = s.clientTime + extraTime;
  r.serveTotal = r.serveLeft;
  r.award += base + extra;
  // Mid-day tip into the location purse (karma stays on the award). Lets later retreats afford
  // fixes when start manna is tight without changing Bamboo L1's 420 karma total.
  if (s.intakeManna > 0) {
    purse_ += s.intakeManna;
  }
  seats_[static_cast<std::size_t>(station)][static_cast<std::size_t>(seat)] = client;
  selected_ = -1;
  applyFurnitureBonuses(static_cast<std::size_t>(client), station);
  applyStaffBonuses(static_cast<std::size_t>(client), station);
  if (s.placed) beginWalk(static_cast<std::size_t>(client), {s.x, s.y});
  char buf[128];
  std::snprintf(buf, sizeof buf, "[rachel] assign client %d -> %s service=%ds seats=%d/%d", client, s.type.c_str(),
                static_cast<int>(std::lround(r.serveLeft)), seat + 1, s.seats);
  note(buf);
  noteChainBonus();
  if (occupiedSeats(static_cast<std::size_t>(station)) >= s.seats && s.seats > 1) {
    const int bonus = std::max(1, base / 10);
    r.award += bonus;
    note("[rachel] full station " + s.type + " seats=" + std::to_string(s.seats) + " bonus=" + std::to_string(bonus));
    if (s.seats >= 3) applyNirvanaEffect(station);
    else if (s.rachelAssist) noteRachelBonus(s.type);
  }
  cue("client_place");
}

void SpaSim::applyTrauma(std::size_t client) {
  if (client >= runs_.size()) return;
  ClientRun& r = runs_[client];
  if (r.traumaApplied) return;
  r.traumaApplied = true;
  const SpaClient& c = plan_.clients[client];
  const int easy = traumaPeak(c.easyTrauma);
  const int hard = traumaPeak(c.hardTrauma);
  if (easy <= 0 && hard <= 0) return;
  const double before = r.patience;
  r.patience = patienceAfterTrauma(c);
  r.waitBudget = r.patience;
  if (r.phase == Phase::Waiting) beginWait(client);
  const int delta = (easy > 0 ? c.smallTraumaKarma : 0) + (hard > 0 ? c.bigTraumaKarma : 0);
  karma_ += delta;
  note("[rachel] trauma client " + std::to_string(client) + " easy=" + std::to_string(easy) + " hard=" + std::to_string(hard) +
       " patience " + secs(before) + " -> " + secs(r.patience) + " karma " + std::to_string(delta));
  r.traumaHelp = TraumaHelp::Needs;
  r.helpLeft = 0;
  double window = c.waitFail;
  if (window <= 0) window = hard > 0 ? c.waitHardTrauma : c.waitTrauma;
  if (window <= 0) window = 20;
  r.incidentLeft = window;
  const char* sprite = hard > 0 ? "trauma_hard" : "trauma_easy";
  note(std::string("[rachel] sprite client ") + std::to_string(client) + " " + sprite);
  note("[rachel] trauma needs_help client " + std::to_string(client) + " window=" + secs(window) + "s");
  // Hired assistants auto-answer trauma calls (acceptance rush cannot click every incident).
  if (assistants_ > 0) callTraumaHelp(client);
  hud();
}

int SpaSim::drinkIndex(DrinkKind kind) { return static_cast<int>(kind); }

const char* SpaSim::drinkName(DrinkKind kind) {
  switch (kind) {
    case DrinkKind::Water: return "water";
    case DrinkKind::Juice: return "juice";
    case DrinkKind::Tea: return "tea";
  }
  return "water";
}

const char* SpaSim::traumaHelpName(TraumaHelp help) {
  switch (help) {
    case TraumaHelp::None: return "none";
    case TraumaHelp::Needs: return "needs";
    case TraumaHelp::Helping: return "helping";
    case TraumaHelp::Resolved: return "resolved";
    case TraumaHelp::Timeout: return "timeout";
  }
  return "none";
}

std::optional<DrinkKind> SpaSim::parseDrinkDevice(std::string_view id) {
  if (id == "water_device" || id == "water") return DrinkKind::Water;
  if (id == "juice_device" || id == "juice") return DrinkKind::Juice;
  if (id == "tea_device" || id == "tea") return DrinkKind::Tea;
  return std::nullopt;
}

bool SpaSim::drinkOwned(DrinkKind kind) const {
  const int i = drinkIndex(kind);
  return i >= 0 && i < 3 && drinkOwned_[i] != 0;
}

bool SpaSim::drinkReady(DrinkKind kind) const {
  const int i = drinkIndex(kind);
  return i >= 0 && i < 3 && drinkReady_[i] != 0;
}

void SpaSim::applyDrinkBonuses(std::size_t client, int station, int& extra, double& extraTime) {
  extra = 0;
  extraTime = 0;
  if (client >= runs_.size() || station < 0 || static_cast<std::size_t>(station) >= plan_.stations.size()) return;
  ClientRun& r = runs_[client];
  const SpaClient& c = plan_.clients[client];
  if (r.drinkKind < 0) return;
  const SpaStation& s = plan_.stations[static_cast<std::size_t>(station)];
  const int base = s.intakeManna * s.clientTime;
  const DrinkKind kind = static_cast<DrinkKind>(r.drinkKind);
  int tip = c.drinkTip;
  int bonusPct = c.drinkBonusPct;
  double service = c.drinkExtra;
  if (kind == DrinkKind::Juice) {
    tip = c.drinkTipJuice;
    bonusPct = c.drinkBonusPctJuice;
    service = c.drinkExtraJuice;
  } else if (kind == DrinkKind::Tea) {
    tip = c.drinkTipTea;
    bonusPct = c.drinkBonusPctTea;
    service = c.drinkExtraTea;
  }
  extra = tip;
  if (bonusPct != 0) extra += base * bonusPct / 100;
  extraTime = service;
  note(std::string("[rachel] drinks client ") + std::to_string(client) + " " + drinkName(kind) + " +" +
       std::to_string(tip) + " bonus" + std::to_string(bonusPct) + " service +" + secs(extraTime) + "s karma +" +
       std::to_string(extra));
  r.drinkKind = -1;  // applied once at seat; Continue must not re-apply
}

void SpaSim::onDrinkDown(const std::string& deviceId) {
  note("[rachel] OnDrinkDown " + deviceId);
  if (!playing_) {
    note("[rachel] drink refused not playing");
    return;
  }
  const auto kind = parseDrinkDevice(deviceId);
  if (!kind) {
    note("[rachel] drink refused unknown " + deviceId);
    return;
  }
  const int di = drinkIndex(*kind);
  if (drinkOwned_[di]) {
    note(std::string("[rachel] drink refused owned ") + drinkName(*kind));
    return;
  }
  const int cost = plan_.drinkCost[di];
  if (purse_ < cost) {
    note("[rachel] drink refused funds cost=" + std::to_string(cost) + " purse=" + std::to_string(purse_));
    return;
  }
  purse_ -= cost;
  drinkOwned_[di] = 1;
  BuildJob job;
  job.kind = BuildJob::Kind::Drink;
  job.type = drinkName(*kind);
  job.drinkKind = di;
  job.left = 2.0;
  job.x = drinkX_[di];
  job.y = drinkY_[di];
  job.cost = cost;
  builds_.push_back(job);
  char buf[160];
  std::snprintf(buf, sizeof buf,
                "[rachel] drink buy %s cost=%d purse=%d building=task_build_drink max_simultaneous=%d max_in_level=%d",
                drinkName(*kind), cost, purse_, plan_.drinkMaxSimultaneous, plan_.drinkMaxInLevel);
  note(buf);
}

void SpaSim::onEndWorkDrink(DrinkKind kind) {
  const int di = drinkIndex(kind);
  if (di < 0 || di >= 3) return;
  if (drinkPrep_ == di) {
    drinkPrep_ = -1;
    drinkPrepLeft_ = 0;
  }
  if (!drinkReady_[di]) {
    note(std::string("[rachel] drink prep refused not ready ") + drinkName(kind));
    return;
  }
  drinkCups_[di] = 1;
  note(std::string("[rachel] drink prep complete ") + drinkName(kind) +
       (kind == DrinkKind::Juice ? " OnEndWorkJuice" : kind == DrinkKind::Tea ? " OnEndWorkTea" : ""));
}

void SpaSim::tickDrinkPrep(double dt) {
  if (drinkPrep_ < 0) return;
  drinkPrepLeft_ -= dt;
  if (drinkPrepLeft_ > 0.001) return;
  onEndWorkDrink(static_cast<DrinkKind>(drinkPrep_));
}

void SpaSim::serveDrinkToSelected(DrinkKind kind) {
  const int di = drinkIndex(kind);
  if (selected_ < 0 || static_cast<std::size_t>(selected_) >= runs_.size()) {
    note(std::string("[rachel] drink serve refused no client ") + drinkName(kind));
    return;
  }
  ClientRun& r = runs_[static_cast<std::size_t>(selected_)];
  const SpaClient& c = plan_.clients[static_cast<std::size_t>(selected_)];
  if (r.phase != Phase::Waiting) {
    note("[rachel] drink serve refused not waiting client " + std::to_string(selected_));
    return;
  }
  if (!c.wantsDrink) {
    note("[rachel] drink serve refused no Drink wish client " + std::to_string(selected_));
    return;
  }
  if (r.drinkKind >= 0) {
    note("[rachel] drink serve refused already ordered client " + std::to_string(selected_));
    return;
  }
  if (!drinkOwned_[di] || !drinkReady_[di]) {
    note(std::string("[rachel] drink serve refused device ") + drinkName(kind));
    return;
  }
  if (drinkCups_[di] <= 0) {
    note(std::string("[rachel] drink serve refused empty cup ") + drinkName(kind));
    return;
  }
  if (drinksServed_ >= plan_.drinkMaxInLevel) {
    note("[rachel] drink serve refused max_in_level=" + std::to_string(plan_.drinkMaxInLevel));
    return;
  }
  int inFlight = 0;
  for (const ClientRun& o : runs_)
    if (o.drinkKind >= 0 && o.phase == Phase::Waiting) ++inFlight;
  if (drinkPrep_ >= 0) ++inFlight;
  if (inFlight >= plan_.drinkMaxSimultaneous) {
    note("[rachel] drink serve refused max_simultaneous=" + std::to_string(plan_.drinkMaxSimultaneous));
    return;
  }
  drinkCups_[di] = 0;
  ++drinksServed_;
  r.drinkKind = di;
  beginWalk(static_cast<std::size_t>(selected_), {drinkX_[di], drinkY_[di]});
  note(std::string("[rachel] drink order client ") + std::to_string(selected_) + " " + drinkName(kind) + " served=" +
       std::to_string(drinksServed_) + "/" + std::to_string(plan_.drinkMaxInLevel));
  note(std::string("[rachel] sprite client ") + std::to_string(selected_) + " wish");
  // Water auto-preps the next cup; juice/tea need another prep click.
  if (kind == DrinkKind::Water) drinkCups_[di] = 1;
}

void SpaSim::onClickDrinkDevice(DrinkKind kind) {
  note(std::string("[rachel] OnClick") + (kind == DrinkKind::Water ? "Water" : kind == DrinkKind::Juice ? "Juice" : "Tea") +
       "Device");
  if (!playing_) return;
  const int di = drinkIndex(kind);
  if (!drinkOwned_[di] || !drinkReady_[di]) {
    note(std::string("[rachel] drink click refused not built ") + drinkName(kind));
    return;
  }
  if (selected_ >= 0 && static_cast<std::size_t>(selected_) < runs_.size() &&
      plan_.clients[static_cast<std::size_t>(selected_)].wantsDrink &&
      runs_[static_cast<std::size_t>(selected_)].drinkKind < 0 && drinkCups_[di] > 0) {
    serveDrinkToSelected(kind);
    return;
  }
  if (kind == DrinkKind::Water) {
    drinkCups_[di] = 1;
    note("[rachel] drink water ready");
    return;
  }
  if (drinkCups_[di] > 0) {
    note(std::string("[rachel] drink cup already ready ") + drinkName(kind));
    return;
  }
  if (drinkPrep_ >= 0) {
    note("[rachel] drink prep busy");
    return;
  }
  drinkPrep_ = di;
  drinkPrepLeft_ = kind == DrinkKind::Juice ? 2.0 : 3.0;
  note(std::string("[rachel] drink prep start ") + drinkName(kind) + " time=" + secs(drinkPrepLeft_));
}

void SpaSim::callTraumaHelp(std::size_t client) {
  if (client >= runs_.size()) return;
  ClientRun& r = runs_[client];
  if (r.traumaHelp != TraumaHelp::Needs) {
    note("[rachel] trauma call refused state=" + std::string(traumaHelpName(r.traumaHelp)) + " client " +
         std::to_string(client));
    return;
  }
  const bool assisted = assistants_ > 0;
  r.traumaHelp = TraumaHelp::Helping;
  r.helpLeft = plan_.timeWhenTrauma > 0 ? plan_.timeWhenTrauma : plan_.timeWhenHelp;
  if (r.helpLeft <= 0) r.helpLeft = 5;
  note(std::string("[rachel] trauma call client ") + std::to_string(client) + (assisted ? " assistant" : " rachel") +
       " eta=" + secs(r.helpLeft) + "s");
  if (assisted) note("[rachel] trauma assisted client " + std::to_string(client));
}

void SpaSim::tickIncidents(double dt) {
  for (std::size_t i = 0; i < runs_.size(); ++i) {
    ClientRun& r = runs_[i];
    if (r.traumaHelp == TraumaHelp::Helping) {
      r.helpLeft -= dt;
      if (r.helpLeft > 0.001) continue;
      r.traumaHelp = TraumaHelp::Resolved;
      r.helpLeft = 0;
      r.incidentLeft = 0;
      note("[rachel] trauma resolved client " + std::to_string(i));
      continue;
    }
    if (r.traumaHelp != TraumaHelp::Needs) continue;
    r.incidentLeft -= dt;
    if (r.incidentLeft > 0.001) continue;
    r.traumaHelp = TraumaHelp::Timeout;
    r.incidentLeft = 0;
    // Failed help: abort the current service and re-wait with a fresh patience budget so the
    // arrive-time window does not instantly eject them on the same tick.
    if (r.phase == Phase::Serving) {
      freeClientSeat(i);
      r.phase = Phase::Waiting;
      r.station = -1;
      r.serveLeft = 0;
      r.serveTotal = 0;
      beginWalk(i, waitPoint(i));
    }
    if (r.phase == Phase::Waiting) {
      r.patience = std::max(r.waitBudget, r.patience);
      beginWait(i);
    }
    if (selected_ == static_cast<int>(i)) selected_ = -1;
    note("[rachel] trauma timeout client " + std::to_string(i) + " return waiting");
  }
}

std::vector<SpaSim::ClientSprite> SpaSim::sprites() const {
  std::vector<ClientSprite> out;
  for (std::size_t i = 0; i < runs_.size() && i < plan_.clients.size(); ++i) {
    const ClientRun& r = runs_[i];
    if (!r.shown) continue;
    const SpaClient& c = plan_.clients[i];
    ClientSprite s;
    s.index = static_cast<int>(i);
    s.x = r.pos.x;
    s.y = r.pos.y - 40.f;
    if (r.traumaHelp == TraumaHelp::Needs || r.traumaHelp == TraumaHelp::Helping) {
      s.kind = traumaPeak(c.hardTrauma) > 0 ? "trauma_hard" : "trauma_easy";
    } else if (r.sleep) {
      s.kind = "sleep";
    } else if (c.what != 0) {
      s.kind = "question";
    } else if (c.wantsDrink && r.drinkKind < 0 && r.phase == Phase::Waiting) {
      s.kind = "wish";
    } else if (r.meter > 0 && r.meter < plan_.meterFull && r.phase == Phase::Waiting) {
      s.kind = "personal_nirvana";
    } else {
      continue;
    }
    out.push_back(std::move(s));
  }
  return out;
}

std::vector<SpaSim::SpaWalker> SpaSim::walkers() const {
  std::vector<SpaWalker> out;
  for (std::size_t i = 0; i < runs_.size(); ++i) {
    const ClientRun& r = runs_[i];
    if (!r.shown) continue;
    SpaWalker w;
    w.index = static_cast<int>(i);
    w.x = r.pos.x;
    w.y = r.pos.y;
    w.dirX = r.dirX;
    w.dirY = r.dirY;
    w.walking = r.walking;
    w.archetype = plan_.clients[i].archetype;
    w.phase = phaseName(r.phase);
    if (r.station >= 0 && static_cast<std::size_t>(r.station) < plan_.stations.size())
      w.station = plan_.stations[static_cast<std::size_t>(r.station)].type;
    w.trauma = r.traumaHelp == TraumaHelp::Needs || r.traumaHelp == TraumaHelp::Helping ||
               (r.traumaApplied && r.phase == Phase::Waiting &&
                (traumaPeak(plan_.clients[i].easyTrauma) > 0 || traumaPeak(plan_.clients[i].hardTrauma) > 0));
    w.soothed = r.soothed;
    // Presentation-only timer fractions (LevelScreen → waiting_timer / prog0 / purple_timer).
    if (r.phase == Phase::Waiting && !r.walking) {
      const double budget = std::max(0.001, r.waitBudget);
      w.timerMode = "wait";
      w.timerProgress = static_cast<float>(std::clamp((r.waitUntil - time_) / budget, 0.0, 1.0));
    } else if (r.phase == Phase::Serving) {
      const double total = std::max(0.001, r.serveTotal > 0 ? r.serveTotal : r.serveLeft);
      w.timerMode = "serve";
      w.timerProgress = static_cast<float>(std::clamp(r.serveLeft / total, 0.0, 1.0));
    } else if (r.phase == Phase::Ready) {
      const double total = std::max(0.001, plan_.gongDelay > 0 ? plan_.gongDelay : r.readyLeft);
      w.timerMode = "ready";
      w.timerProgress = static_cast<float>(std::clamp(r.readyLeft / total, 0.0, 1.0));
    }
    out.push_back(std::move(w));
  }
  return out;
}

std::string spaSnapshotRel(std::string_view folder) {
  if (folder.empty() || folder == "." || folder == ".." || folder.find('/') != std::string_view::npos ||
      folder.find('\\') != std::string_view::npos)
    return {};
  return "profiles/" + std::string(folder) + "/spa_level.txt";
}

std::string writeSpaSnapshot(const SpaSnapshot& snap) {
  char buf[720];
  const int ver = snap.version >= 3 ? 3 : (snap.version >= 2 ? 2 : 1);
  std::snprintf(buf, sizeof buf, "rachel-spa %d\nlocation %s\nlevel %s\ntime %.3f\nkarma %d\nnirvana %d\nselected %d\n",
                ver, snap.location.c_str(), snap.level.c_str(), snap.time, snap.karma, snap.nirvana, snap.selected);
  std::string out = buf;
  if (ver >= 2) {
    std::snprintf(buf, sizeof buf,
                  "purse %d\nworkers %d\nassistants %d\nworker_epoch %d\nassistant_epoch %d\nchair %d\ntable %d\n"
                  "platforms_built %d\nfocused %d\npending_platform %d\npending_station %s\n",
                  snap.purse, snap.workers, snap.assistants, snap.workerEpoch, snap.assistantEpoch, snap.chairTier,
                  snap.tableTier, snap.platformsBuilt, snap.focusedStation, snap.pendingPlatform ? 1 : 0,
                  snap.pendingStation.empty() ? "-" : snap.pendingStation.c_str());
    out += buf;
    for (int cell : snap.readyPlatforms) {
      std::snprintf(buf, sizeof buf, "platform cell=%d ready=1\n", cell);
      out += buf;
    }
    for (const SpaSnapshot::Station& s : snap.stations) {
      std::snprintf(buf, sizeof buf,
                    "station type=%s cell=%d seats=%d wear=%d dirty=%d broken=%d soothers=%d ready=%d placed=%d x=%.1f "
                    "y=%.1f\n",
                    s.type.c_str(), s.cell, s.seats, s.wear, s.dirty ? 1 : 0, s.broken ? 1 : 0, s.soothers ? 1 : 0,
                    s.ready ? 1 : 0, s.placed ? 1 : 0, s.x, s.y);
      out += buf;
    }
    for (const SpaSnapshot::Build& b : snap.builds) {
      std::snprintf(buf, sizeof buf,
                    "build kind=%s type=%s cell=%d station=%d left=%.3f x=%.1f y=%.1f cost=%d seats=%d\n",
                    b.kind.c_str(), b.type.empty() ? "-" : b.type.c_str(), b.cell, b.station, b.left, b.x, b.y, b.cost,
                    b.seatsAfter);
      out += buf;
    }
  }
  if (ver >= 3) {
    std::snprintf(buf, sizeof buf,
                  "drinks owned=%d,%d,%d ready=%d,%d,%d cups=%d,%d,%d served=%d prep=%d prep_left=%.3f\n",
                  snap.drinkOwned[0], snap.drinkOwned[1], snap.drinkOwned[2], snap.drinkReady[0], snap.drinkReady[1],
                  snap.drinkReady[2], snap.drinkCups[0], snap.drinkCups[1], snap.drinkCups[2], snap.drinksServed,
                  snap.drinkPrep, snap.drinkPrepLeft);
    out += buf;
  }
  for (std::size_t i = 0; i < snap.clients.size(); ++i) {
    const SpaSnapshot::Client& c = snap.clients[i];
    std::snprintf(buf, sizeof buf,
                  "client %zu phase %s station %d serve %.3f award %d x %.3f y %.3f shown %d walking %d dx %.3f dy %.3f "
                  "fx %.3f fy %.3f gx %.3f gy %.3f left %.3f dur %.3f meter %d ready %.3f services %d",
                  i, c.phase.c_str(), c.station, c.serveLeft, c.award, c.x, c.y, c.shown ? 1 : 0, c.walking ? 1 : 0, c.dirX,
                  c.dirY, c.fromX, c.fromY, c.goalX, c.goalY, c.walkLeft, c.walkDur, c.meter, c.readyLeft, c.services);
    out += buf;
    if (ver >= 2) {
      std::snprintf(buf, sizeof buf, " patience %.3f wish %.3f soothed %d trauma %d ready_at %.3f", c.patience, c.wishGate,
                    c.soothed ? 1 : 0, c.traumaApplied ? 1 : 0, c.readyAt);
      out += buf;
    }
    if (ver >= 3) {
      std::snprintf(buf, sizeof buf, " drink_kind %d trauma_help %d help_left %.3f incident_left %.3f", c.drinkKind,
                    c.traumaHelp, c.helpLeft, c.incidentLeft);
      out += buf;
    }
    out += '\n';
  }
  return out;
}

namespace {

std::vector<std::string> snapshotLines(std::string_view text) {
  std::vector<std::string> lines;
  std::size_t i = 0;
  while (i < text.size()) {
    std::size_t e = text.find('\n', i);
    if (e == std::string_view::npos) e = text.size();
    std::size_t end = e;
    if (end > i && text[end - 1] == '\r') --end;
    lines.emplace_back(text.substr(i, end - i));
    i = e < text.size() ? e + 1 : e;
  }
  return lines;
}

bool word(std::istream& in, const char* expect) {
  std::string got;
  return static_cast<bool>(in >> got) && got == expect;
}

}  // namespace

std::optional<SpaSnapshot> readSpaSnapshot(std::string_view text) {
  const std::vector<std::string> lines = snapshotLines(text);
  if (lines.empty()) return std::nullopt;
  int version = 0;
  {
    std::istringstream head(lines[0]);
    std::string tag;
    if (!(head >> tag >> version) || tag != "rachel-spa" || (version != 1 && version != 2 && version != 3))
      return std::nullopt;
  }
  SpaSnapshot snap;
  snap.version = version;
  bool sawTime = false, sawKarma = false, sawNirvana = false, sawSelected = false;
  int expect = 0;
  for (std::size_t li = 1; li < lines.size(); ++li) {
    if (lines[li].empty()) continue;
    std::istringstream in(lines[li]);
    std::string key;
    if (!(in >> key)) return std::nullopt;
    if (key == "location") {
      if (!(in >> snap.location) || snap.location.empty()) return std::nullopt;
    } else if (key == "level") {
      if (!(in >> snap.level) || snap.level.empty()) return std::nullopt;
    } else if (key == "time") {
      if (!(in >> snap.time)) return std::nullopt;
      sawTime = true;
    } else if (key == "karma") {
      if (!(in >> snap.karma)) return std::nullopt;
      sawKarma = true;
    } else if (key == "nirvana") {
      if (!(in >> snap.nirvana)) return std::nullopt;
      sawNirvana = true;
    } else if (key == "selected") {
      if (!(in >> snap.selected)) return std::nullopt;
      sawSelected = true;
    } else if (key == "purse") {
      if (!(in >> snap.purse)) return std::nullopt;
      snap.hasStaff = true;
    } else if (key == "workers") {
      if (!(in >> snap.workers)) return std::nullopt;
      snap.hasStaff = true;
    } else if (key == "assistants") {
      if (!(in >> snap.assistants)) return std::nullopt;
      snap.hasStaff = true;
    } else if (key == "worker_epoch") {
      if (!(in >> snap.workerEpoch)) return std::nullopt;
      snap.hasStaff = true;
    } else if (key == "assistant_epoch") {
      if (!(in >> snap.assistantEpoch)) return std::nullopt;
      snap.hasStaff = true;
    } else if (key == "chair") {
      if (!(in >> snap.chairTier)) return std::nullopt;
    } else if (key == "table") {
      if (!(in >> snap.tableTier)) return std::nullopt;
    } else if (key == "platforms_built") {
      if (!(in >> snap.platformsBuilt)) return std::nullopt;
    } else if (key == "focused") {
      if (!(in >> snap.focusedStation)) return std::nullopt;
    } else if (key == "pending_platform") {
      int v = 0;
      if (!(in >> v)) return std::nullopt;
      snap.pendingPlatform = v != 0;
    } else if (key == "pending_station") {
      if (!(in >> snap.pendingStation)) return std::nullopt;
      if (snap.pendingStation == "-") snap.pendingStation.clear();
    } else if (key == "platform") {
      // platform cell=N ready=1
      std::string cellTok, readyTok;
      if (!(in >> cellTok >> readyTok)) return std::nullopt;
      if (cellTok.rfind("cell=", 0) != 0 || readyTok.rfind("ready=", 0) != 0) return std::nullopt;
      snap.readyPlatforms.push_back(std::atoi(cellTok.c_str() + 5));
      snap.hasEquipment = true;
    } else if (key == "station") {
      SpaSnapshot::Station s;
      std::string typeTok, cellTok, seatsTok, wearTok, dirtyTok, brokenTok, soothTok, readyTok, placedTok, xTok, yTok;
      if (!(in >> typeTok >> cellTok >> seatsTok >> wearTok >> dirtyTok >> brokenTok >> soothTok >> readyTok >> placedTok >>
            xTok >> yTok))
        return std::nullopt;
      auto after = [](const std::string& tok, const char* prefix) -> std::string {
        const std::size_t n = std::strlen(prefix);
        return tok.size() > n && tok.compare(0, n, prefix) == 0 ? tok.substr(n) : std::string();
      };
      s.type = after(typeTok, "type=");
      s.cell = std::atoi(after(cellTok, "cell=").c_str());
      s.seats = std::atoi(after(seatsTok, "seats=").c_str());
      s.wear = std::atoi(after(wearTok, "wear=").c_str());
      s.dirty = std::atoi(after(dirtyTok, "dirty=").c_str()) != 0;
      s.broken = std::atoi(after(brokenTok, "broken=").c_str()) != 0;
      s.soothers = std::atoi(after(soothTok, "soothers=").c_str()) != 0;
      s.ready = std::atoi(after(readyTok, "ready=").c_str()) != 0;
      s.placed = std::atoi(after(placedTok, "placed=").c_str()) != 0;
      s.x = static_cast<float>(std::atof(after(xTok, "x=").c_str()));
      s.y = static_cast<float>(std::atof(after(yTok, "y=").c_str()));
      if (s.type.empty()) return std::nullopt;
      snap.stations.push_back(std::move(s));
      snap.hasEquipment = true;
    } else if (key == "build") {
      SpaSnapshot::Build b;
      std::string kindTok, typeTok, cellTok, stationTok, leftTok, xTok, yTok, costTok, seatsTok;
      if (!(in >> kindTok >> typeTok >> cellTok >> stationTok >> leftTok >> xTok >> yTok >> costTok >> seatsTok))
        return std::nullopt;
      auto after = [](const std::string& tok, const char* prefix) -> std::string {
        const std::size_t n = std::strlen(prefix);
        return tok.size() > n && tok.compare(0, n, prefix) == 0 ? tok.substr(n) : std::string();
      };
      b.kind = after(kindTok, "kind=");
      b.type = after(typeTok, "type=");
      if (b.type == "-") b.type.clear();
      b.cell = std::atoi(after(cellTok, "cell=").c_str());
      b.station = std::atoi(after(stationTok, "station=").c_str());
      b.left = std::atof(after(leftTok, "left=").c_str());
      b.x = static_cast<float>(std::atof(after(xTok, "x=").c_str()));
      b.y = static_cast<float>(std::atof(after(yTok, "y=").c_str()));
      b.cost = std::atoi(after(costTok, "cost=").c_str());
      b.seatsAfter = std::atoi(after(seatsTok, "seats=").c_str());
      if (b.kind.empty()) return std::nullopt;
      snap.builds.push_back(std::move(b));
      snap.hasEquipment = true;
    } else if (key == "drinks") {
      auto after = [](const std::string& tok, const char* prefix) -> std::string {
        const std::size_t n = std::strlen(prefix);
        return tok.size() > n && tok.compare(0, n, prefix) == 0 ? tok.substr(n) : std::string();
      };
      std::string ownedTok, readyTok, cupsTok, servedTok, prepTok, leftTok;
      if (!(in >> ownedTok >> readyTok >> cupsTok >> servedTok >> prepTok >> leftTok)) return std::nullopt;
      auto parse3 = [](const std::string& body, int into[3]) {
        return std::sscanf(body.c_str(), "%d,%d,%d", &into[0], &into[1], &into[2]) == 3;
      };
      if (!parse3(after(ownedTok, "owned="), snap.drinkOwned)) return std::nullopt;
      if (!parse3(after(readyTok, "ready="), snap.drinkReady)) return std::nullopt;
      if (!parse3(after(cupsTok, "cups="), snap.drinkCups)) return std::nullopt;
      snap.drinksServed = std::atoi(after(servedTok, "served=").c_str());
      snap.drinkPrep = std::atoi(after(prepTok, "prep=").c_str());
      snap.drinkPrepLeft = std::atof(after(leftTok, "prep_left=").c_str());
      snap.hasDrinks = true;
    } else if (key == "client") {
      SpaSnapshot::Client c;
      int index = -1, shown = 0, walking = 0;
      if (!(in >> index) || !word(in, "phase") || !(in >> c.phase) || !word(in, "station") || !(in >> c.station) ||
          !word(in, "serve") || !(in >> c.serveLeft) || !word(in, "award") || !(in >> c.award) || !word(in, "x") ||
          !(in >> c.x) || !word(in, "y") || !(in >> c.y) || !word(in, "shown") || !(in >> shown) || !word(in, "walking") ||
          !(in >> walking) || !word(in, "dx") || !(in >> c.dirX) || !word(in, "dy") || !(in >> c.dirY) || !word(in, "fx") ||
          !(in >> c.fromX) || !word(in, "fy") || !(in >> c.fromY) || !word(in, "gx") || !(in >> c.goalX) ||
          !word(in, "gy") || !(in >> c.goalY) || !word(in, "left") || !(in >> c.walkLeft) || !word(in, "dur") ||
          !(in >> c.walkDur))
        return std::nullopt;
      // R2 fields are optional so an older mid-day file still restores.
      if (word(in, "meter")) {
        if (!(in >> c.meter) || !word(in, "ready") || !(in >> c.readyLeft) || !word(in, "services") || !(in >> c.services))
          return std::nullopt;
      }
      // R5 wish / patience fields.
      if (word(in, "patience")) {
        int soothed = 0, trauma = 0;
        if (!(in >> c.patience) || !word(in, "wish") || !(in >> c.wishGate) || !word(in, "soothed") || !(in >> soothed) ||
            !word(in, "trauma") || !(in >> trauma) || !word(in, "ready_at") || !(in >> c.readyAt))
          return std::nullopt;
        c.soothed = soothed != 0;
        c.traumaApplied = trauma != 0;
        c.hasWish = true;
      }
      if (word(in, "drink_kind")) {
        if (!(in >> c.drinkKind) || !word(in, "trauma_help") || !(in >> c.traumaHelp) || !word(in, "help_left") ||
            !(in >> c.helpLeft) || !word(in, "incident_left") || !(in >> c.incidentLeft))
          return std::nullopt;
        c.hasIncidents = true;
      }
      if (index != expect) return std::nullopt;
      if (c.phase != "scheduled" && c.phase != "waiting" && c.phase != "serving" && c.phase != "ready" &&
          c.phase != "departed" && c.phase != "left")
        return std::nullopt;
      c.shown = shown != 0;
      c.walking = walking != 0;
      snap.clients.push_back(std::move(c));
      ++expect;
    } else {
      return std::nullopt;
    }
  }
  if (snap.location.empty() || snap.level.empty() || !sawTime || !sawKarma || !sawNirvana || !sawSelected)
    return std::nullopt;
  return snap;
}

const char* SpaSim::phaseName(Phase phase) {
  switch (phase) {
    case Phase::Scheduled: return "scheduled";
    case Phase::Waiting: return "waiting";
    case Phase::Serving: return "serving";
    case Phase::Ready: return "ready";
    case Phase::Departed: return "departed";
    case Phase::Left: return "left";
  }
  return "";
}

bool SpaSim::nearGong(float x, float y) const {
  if (!plan_.hasGong || readyCount() <= 0) return false;
  const float dx = x - plan_.gongX, dy = y - plan_.gongY;
  return dx * dx + dy * dy <= 36.f * 36.f;
}

bool SpaSim::nearFinish(float x, float y) const {
  if (!goalsMet()) return false;
  // location GUI day_timer / closed sits near the sun progress (Bamboo ~761,60).
  const float dx = x - 761.f, dy = y - 60.f;
  return dx * dx + dy * dy <= 40.f * 40.f;
}

std::string SpaSim::resumeKey() const {
  std::string key = std::to_string(karma_) + "/" + std::to_string(nirvana_) + "/" + std::to_string(selected_) + "/" +
                    std::to_string(purse_) + "/" + std::to_string(workers_) + "/" + std::to_string(assistants_) + "/" +
                    std::to_string(builds_.size());
  for (const ClientRun& r : runs_) {
    key += "|";
    key += phaseName(r.phase);
    key += ",";
    key += std::to_string(r.station);
    key += r.shown ? ",1" : ",0";
  }
  return key;
}

SpaSnapshot SpaSim::capture(const std::string& location, const std::string& level) const {
  SpaSnapshot snap;
  snap.version = 3;
  snap.location = location;
  snap.level = level;
  snap.time = time_;
  snap.karma = karma_;
  snap.nirvana = nirvana_;
  snap.selected = selected_;
  snap.purse = purse_;
  snap.workers = workers_;
  snap.assistants = assistants_;
  snap.workerEpoch = workerEpoch_;
  snap.assistantEpoch = assistantEpoch_;
  snap.chairTier = chairTier_;
  snap.tableTier = tableTier_;
  snap.platformsBuilt = platformsBuilt_;
  snap.focusedStation = focusedStation_;
  snap.pendingPlatform = pendingPlatform_;
  snap.pendingStation = pendingStation_;
  snap.hasStaff = true;
  snap.hasEquipment = true;
  snap.hasDrinks = true;
  for (int i = 0; i < 3; ++i) {
    snap.drinkOwned[i] = drinkOwned_[i];
    snap.drinkReady[i] = drinkReady_[i];
    snap.drinkCups[i] = drinkCups_[i];
  }
  snap.drinksServed = drinksServed_;
  snap.drinkPrep = drinkPrep_;
  snap.drinkPrepLeft = drinkPrepLeft_;
  for (std::size_t cell = 0; cell < platformReady_.size(); ++cell) {
    if (platformReady_[cell]) snap.readyPlatforms.push_back(static_cast<int>(cell));
  }
  for (std::size_t i = 0; i < plan_.stations.size(); ++i) {
    const SpaStation& s = plan_.stations[i];
    SpaSnapshot::Station st;
    st.type = s.type;
    st.cell = s.cell;
    st.seats = s.seats;
    st.wear = s.wear;
    st.dirty = s.dirty;
    st.broken = s.broken;
    st.soothers = i < soothers_.size() && soothers_[i] != 0;
    st.ready = s.ready;
    st.placed = s.placed;
    st.x = s.x;
    st.y = s.y;
    snap.stations.push_back(std::move(st));
  }
  for (const BuildJob& job : builds_) {
    SpaSnapshot::Build b;
    b.kind = buildKindName(job.kind);
    b.type = job.type;
    b.cell = job.cell;
    b.station = job.station;
    b.left = job.left;
    b.x = job.x;
    b.y = job.y;
    b.cost = job.cost;
    b.seatsAfter = job.seatsAfter;
    snap.builds.push_back(std::move(b));
  }
  snap.clients.reserve(runs_.size());
  for (const ClientRun& r : runs_) {
    SpaSnapshot::Client c;
    c.phase = phaseName(r.phase);
    c.station = r.station;
    c.serveLeft = r.serveLeft;
    c.award = r.award;
    c.x = r.pos.x;
    c.y = r.pos.y;
    c.dirX = r.dirX;
    c.dirY = r.dirY;
    c.fromX = r.from.x;
    c.fromY = r.from.y;
    c.goalX = r.goal.x;
    c.goalY = r.goal.y;
    c.shown = r.shown;
    c.walking = r.walking;
    c.walkLeft = r.walkLeft;
    c.walkDur = r.walkDur;
    c.meter = r.meter;
    c.readyLeft = r.readyLeft;
    c.services = r.services;
    // Persist remaining wait while Waiting so Continue keeps the current deadline; otherwise the budget.
    c.patience = (r.phase == Phase::Waiting) ? std::max(0.0, r.waitUntil - time_) : r.patience;
    c.wishGate = r.wishGate;
    c.soothed = r.soothed;
    c.traumaApplied = r.traumaApplied;
    c.readyAt = r.readyAt;
    c.hasWish = true;
    c.drinkKind = r.drinkKind;
    c.traumaHelp = static_cast<int>(r.traumaHelp);
    c.helpLeft = r.helpLeft;
    c.incidentLeft = r.incidentLeft;
    c.hasIncidents = true;
    snap.clients.push_back(std::move(c));
  }
  return snap;
}

bool SpaSim::restore(const SpaSnapshot& snap) {
  if (startedOnce_ || stopped_ || snap.clients.size() != runs_.size()) return false;
  if (snap.time < 0) return false;

  if (snap.hasEquipment && !snap.stations.empty()) {
    RetreatState mid;
    mid.location = dayStart_.location;
    mid.purse = snap.hasStaff ? snap.purse : purse_;
    mid.chairTier = snap.chairTier;
    mid.tableTier = snap.tableTier;
    mid.readyPlatforms = snap.readyPlatforms;
    for (const SpaSnapshot::Station& st : snap.stations) {
      RetreatStation rs;
      rs.type = st.type;
      rs.cell = st.cell;
      rs.seats = st.seats;
      rs.wear = st.wear;
      rs.dirty = st.dirty;
      rs.broken = st.broken;
      rs.soothers = st.soothers;
      rs.ready = st.ready;
      rs.placed = st.placed;
      rs.x = st.x;
      rs.y = st.y;
      mid.stations.push_back(std::move(rs));
    }
    applyRetreatState(mid);
    platformsBuilt_ = snap.platformsBuilt;
    focusedStation_ = snap.focusedStation;
    pendingPlatform_ = snap.pendingPlatform;
    pendingStation_ = snap.pendingStation;
    builds_.clear();
    for (const SpaSnapshot::Build& b : snap.builds) {
      BuildJob job;
      if (!parseBuildKind(b.kind, job.kind)) continue;
      job.type = b.type;
      job.cell = b.cell;
      job.station = b.station;
      job.left = b.left;
      job.x = b.x;
      job.y = b.y;
      job.cost = b.cost;
      job.seatsAfter = b.seatsAfter;
      if (job.kind == BuildJob::Kind::Drink) {
        if (b.type == "juice") job.drinkKind = 1;
        else if (b.type == "tea") job.drinkKind = 2;
        else job.drinkKind = 0;
      }
      builds_.push_back(std::move(job));
    }
  }
  if (snap.hasDrinks) {
    for (int i = 0; i < 3; ++i) {
      drinkOwned_[i] = snap.drinkOwned[i];
      drinkReady_[i] = snap.drinkReady[i];
      drinkCups_[i] = snap.drinkCups[i];
    }
    drinksServed_ = snap.drinksServed;
    drinkPrep_ = snap.drinkPrep;
    drinkPrepLeft_ = snap.drinkPrepLeft;
  }

  std::vector<ClientRun> next(runs_.size());
  std::vector<std::vector<int>> occ = seats_;
  for (auto& row : occ) std::fill(row.begin(), row.end(), -1);
  for (std::size_t i = 0; i < snap.clients.size(); ++i) {
    const SpaSnapshot::Client& c = snap.clients[i];
    ClientRun r;
    if (c.phase == "scheduled") r.phase = Phase::Scheduled;
    else if (c.phase == "waiting") r.phase = Phase::Waiting;
    else if (c.phase == "serving") r.phase = Phase::Serving;
    else if (c.phase == "ready") r.phase = Phase::Ready;
    else if (c.phase == "departed") r.phase = Phase::Departed;
    else if (c.phase == "left") r.phase = Phase::Left;
    else return false;
    if (r.phase == Phase::Serving) {
      if (c.station < 0 || static_cast<std::size_t>(c.station) >= occ.size()) return false;
      int free = -1;
      for (std::size_t si = 0; si < occ[static_cast<std::size_t>(c.station)].size(); ++si) {
        if (occ[static_cast<std::size_t>(c.station)][si] < 0) {
          free = static_cast<int>(si);
          break;
        }
      }
      if (free < 0) return false;
      occ[static_cast<std::size_t>(c.station)][static_cast<std::size_t>(free)] = static_cast<int>(i);
    }
    r.station = c.station;
    r.serveLeft = c.serveLeft;
    // spa_level.txt has no serveTotal; recover a stable denominator so Continue keeps progress.
    if (r.phase == Phase::Serving && r.serveLeft > 0) {
      double total = r.serveLeft;
      if (r.station >= 0 && static_cast<std::size_t>(r.station) < plan_.stations.size())
        total = std::max(total, static_cast<double>(plan_.stations[static_cast<std::size_t>(r.station)].clientTime));
      r.serveTotal = total;
    } else {
      r.serveTotal = 0;
    }
    r.award = c.award;
    r.pos = {c.x, c.y};
    r.dirX = c.dirX;
    r.dirY = c.dirY;
    r.from = {c.fromX, c.fromY};
    r.goal = {c.goalX, c.goalY};
    r.shown = c.shown;
    r.walking = c.walking;
    r.walkLeft = c.walkLeft;
    r.walkDur = c.walkDur;
    r.meter = c.meter > 0 ? c.meter : plan_.clients[i].startNirvana;
    r.readyLeft = c.readyLeft;
    r.services = c.services;
    if (c.hasWish) {
      r.patience = c.patience;
      r.wishGate = c.wishGate;
      r.soothed = c.soothed;
      r.traumaApplied = c.traumaApplied;
      r.readyAt = c.readyAt;
    } else {
      r.patience = plan_.clients[i].patience;
      if (r.phase != Phase::Scheduled) {
        r.patience = patienceAfterTrauma(plan_.clients[i]);
        r.traumaApplied = true;
      }
    }
    r.waitBudget = std::max(r.patience, plan_.clients[i].patience);
    if (r.traumaApplied) r.waitBudget = std::max(r.patience, patienceAfterTrauma(plan_.clients[i]));
    // time_ is assigned from snap.time after the client loop; use snap.time for the deadline.
    if (r.phase == Phase::Waiting) r.waitUntil = snap.time + std::max(0.0, r.patience);
    else r.waitUntil = 0;
    if (c.hasIncidents) {
      r.drinkKind = c.drinkKind;
      r.traumaHelp = static_cast<TraumaHelp>(c.traumaHelp);
      r.helpLeft = c.helpLeft;
      r.incidentLeft = c.incidentLeft;
    } else if (r.traumaApplied && r.phase == Phase::Waiting) {
      // v2 snapshot: trauma numbers already in karma/patience; do not re-open a help window.
      r.traumaHelp = TraumaHelp::Resolved;
    }
    if (r.phase == Phase::Ready) {
      if (r.readyLeft <= 0) r.readyLeft = plan_.gongDelay;
      if (r.readyAt <= 0) r.readyAt = snap.time;
    }
    r.hasLog = true;
    r.logX = rounded(c.x);
    r.logY = rounded(c.y);
    next[i] = r;
  }
  runs_ = std::move(next);
  seats_ = std::move(occ);
  selected_ = snap.selected >= 0 && static_cast<std::size_t>(snap.selected) < runs_.size() ? snap.selected : -1;
  time_ = snap.time;
  karma_ = snap.karma;
  nirvana_ = snap.nirvana;
  if (snap.hasStaff) {
    purse_ = snap.purse;
    workers_ = snap.workers;
    assistants_ = snap.assistants;
    workerEpoch_ = snap.workerEpoch;
    assistantEpoch_ = snap.assistantEpoch;
  }
  startedOnce_ = true;
  playing_ = true;
  stopped_ = false;
  end_ = SpaEnd::None;
  endFresh_ = false;
  hudKarma_ = -1;
  hudNirvana_ = -1;
  goalsNoted_ = goalsMet();
  rebuildNirvanaRoom();
  char buf[220];
  std::snprintf(buf, sizeof buf,
                "[rachel] restore clients=%zu karma=%d nirvana=%d t=%.1f purse=%d workers=%d assistants=%d builds=%zu",
                runs_.size(), karma_, nirvana_, time_, purse_, workers_, assistants_, builds_.size());
  note(buf);
  for (std::size_t i = 0; i < runs_.size(); ++i) {
    const ClientRun& r = runs_[i];
    std::snprintf(buf, sizeof buf, "[rachel] restore client %zu phase=%s at %d,%d", i, phaseName(r.phase), rounded(r.pos.x),
                  rounded(r.pos.y));
    note(buf);
  }
  hud();
  return true;
}

bool SpaSim::nearStaff(float x, float y) const {
  const float r2 = kStaffRadius * kStaffRadius;
  for (const gfx::PointF& p : plan_.workmen) {
    const float dx = x - p.x, dy = y - p.y;
    if (dx * dx + dy * dy <= r2) return true;
  }
  return false;
}

bool SpaSim::hireWorker() {
  if (!plan_.workerAllow) {
    note("[rachel] worker hire refused allow=0");
    return false;
  }
  if (plan_.workerMax <= 0 || workers_ >= plan_.workerMax) {
    note("[rachel] worker hire refused roster=" + std::to_string(workers_) + "/" + std::to_string(plan_.workerMax));
    return false;
  }
  if (purse_ < plan_.workerCost) {
    note("[rachel] worker hire refused cost=" + std::to_string(plan_.workerCost) + " purse=" + std::to_string(purse_));
    return false;
  }
  purse_ -= plan_.workerCost;
  ++workers_;
  char buf[160];
  std::snprintf(buf, sizeof buf, "[rachel] worker hire cost=%d salary=%d time_salary=%d roster=%d/%d purse=%d",
                plan_.workerCost, plan_.workerSalary, plan_.workerSalaryEvery, workers_, plan_.workerMax, purse_);
  note(buf);
  return true;
}

bool SpaSim::hireAssistant() {
  if (!plan_.assistantAllow) {
    note("[rachel] assistant hire refused allow=0");
    return false;
  }
  if (plan_.assistantMax <= 0 || assistants_ >= plan_.assistantMax) {
    note("[rachel] assistant hire refused roster=" + std::to_string(assistants_) + "/" +
         std::to_string(plan_.assistantMax));
    return false;
  }
  if (purse_ < plan_.assistantCost) {
    note("[rachel] assistant hire refused cost=" + std::to_string(plan_.assistantCost) + " purse=" +
         std::to_string(purse_));
    return false;
  }
  purse_ -= plan_.assistantCost;
  ++assistants_;
  char buf[180];
  std::snprintf(buf, sizeof buf, "[rachel] assistant hire cost=%d salary=%d time_salary=%d roster=%d/%d purse=%d",
                plan_.assistantCost, plan_.assistantSalary, plan_.assistantSalaryEvery, assistants_, plan_.assistantMax,
                purse_);
  note(buf);
  return true;
}

bool SpaSim::pressStaff(float x, float y) {
  if (!nearStaff(x, y)) return false;
  // The first click sends a worker. The next sends an assistant. Both stay hired for the rest of the day.
  if (workers_ < 1) {
    hireWorker();
    return true;
  }
  if (assistants_ < 1) {
    hireAssistant();
    return true;
  }
  note("[rachel] staff full worker=" + std::to_string(workers_) + "/" + std::to_string(plan_.workerMax) +
       " assistant=" + std::to_string(assistants_) + "/" + std::to_string(plan_.assistantMax));
  return true;
}

void SpaSim::paySalaries() {
  const auto pay = [&](int count, int salary, int every, int& epoch, const char* who) {
    if (every <= 0) return;
    const int due = static_cast<int>(std::floor(time_ / static_cast<double>(every)));
    if (due <= epoch) return;
    const int steps = due - epoch;
    epoch = due;
    if (count <= 0 || salary == 0) return;
    const int cost = salary * count * steps;
    purse_ -= cost;
    char buf[120];
    std::snprintf(buf, sizeof buf, "[rachel] %s salary -%d purse=%d", who, cost, purse_);
    note(buf);
  };
  pay(workers_, plan_.workerSalary, plan_.workerSalaryEvery, workerEpoch_, "worker");
  pay(assistants_, plan_.assistantSalary, plan_.assistantSalaryEvery, assistantEpoch_, "assistant");
}

void SpaSim::offerSoother(std::size_t client, int station) {
  if (workers_ <= 0 || client >= runs_.size() || station < 0) return;
  if (static_cast<std::size_t>(station) >= plan_.stations.size()) return;
  ClientRun& r = runs_[client];
  if (r.soothed) return;
  const SpaStation& s = plan_.stations[static_cast<std::size_t>(station)];
  const bool already = soothers_[static_cast<std::size_t>(station)] != 0;
  int paid = 0;
  bool built = already;
  if (!already) {
    if (purse_ >= s.sootersCost) {
      paid = s.sootersCost;
      purse_ -= paid;
      soothers_[static_cast<std::size_t>(station)] = 1;
      built = true;
    } else {
      note("[rachel] soother unpaid station " + s.type + " cost=" + std::to_string(s.sootersCost) +
           " purse=" + std::to_string(purse_));
    }
  }
  r.soothed = true;
  const SpaClient& c = plan_.clients[client];
  r.award += c.effectNirvana;
  // Station soothers also nudge the aura meter (tip effect_nirvana), so staffed days finish fewer services.
  if (c.effectNirvana > 0 && r.meter < plan_.meterFull) {
    r.meter = std::min(plan_.meterFull, r.meter + c.effectNirvana);
  }
  if (c.sootersStation > 0) {
    r.patience += c.sootersStation;
    r.waitBudget += c.sootersStation;
    if (r.phase == Phase::Waiting) r.waitUntil += c.sootersStation;
  }
  char buf[280];
  std::snprintf(buf, sizeof buf,
                "[rachel] soother client %zu station %s cost=%d purse=%d particles=particles/client_soothers.lua "
                "effect_nirvana +%d sooters_station +%s%s",
                client, s.type.c_str(), paid, purse_, c.effectNirvana, secs(c.sootersStation).c_str(),
                built && paid > 0 ? " building=task_build_soothers" : "");
  note(buf);
}

void SpaSim::applyStaffBonuses(std::size_t client, int station) {
  if (client >= runs_.size() || station < 0) return;
  if (static_cast<std::size_t>(station) >= plan_.stations.size()) return;
  ClientRun& r = runs_[client];
  const SpaClient& c = plan_.clients[client];
  const std::string& type = plan_.stations[static_cast<std::size_t>(station)].type;
  if (workers_ > 0) offerSoother(client, station);
  if (workers_ > 0 && c.assistKarma != 0) {
    r.award += c.assistKarma;
    note("[rachel] worker assist client " + std::to_string(client) + " station " + type + " karma +" +
         std::to_string(c.assistKarma));
  }
  if (assistants_ > 0 && c.mentorKarma != 0) {
    r.award += c.mentorKarma;
    note("[rachel] assistant mentoting client " + std::to_string(client) + " station " + type + " karma +" +
         std::to_string(c.mentorKarma));
  }
}

int SpaSim::seatWaitingClients(int maxAssign) {
  if (!playing_ || maxAssign <= 0) return 0;
  std::vector<std::size_t> order;
  order.reserve(runs_.size());
  for (std::size_t i = 0; i < runs_.size(); ++i) {
    if (runs_[i].phase != Phase::Waiting) continue;
    if (time_ + 0.001 < runs_[i].wishGate) continue;
    order.push_back(i);
  }
  std::sort(order.begin(), order.end(), [&](std::size_t a, std::size_t b) {
    if (runs_[a].meter != runs_[b].meter) return runs_[a].meter > runs_[b].meter;
    return a < b;
  });
  int seated = 0;
  for (std::size_t i : order) {
    if (seated >= maxAssign) break;
    const int need = plan_.meterFull - runs_[i].meter;
    const bool grind = need > 0;
    const double timeLeft = plan_.daySeconds > 0 ? plan_.daySeconds - time_ : 1e9;
    // Near the bell, multiseat Nirvana Effect + day-end service flush beats a 10s single seat.
    const bool latePush = grind && timeLeft < 35.0;
    int best = -1;
    int bestPay = -1;
    int bestTime = 1 << 30;
    int bestFill = -1;
    for (std::size_t s = 0; s < plan_.stations.size(); ++s) {
      const SpaStation& st = plan_.stations[s];
      if (!st.placed || !st.ready || st.broken || freeSeatIndex(s) < 0) continue;
      if (!clientWants(plan_.clients[i], st.type)) continue;
      const int pay = st.intakeManna * st.clientTime;
      const int occ = occupiedSeats(s);
      const int fillScore = st.seats >= 3 ? (occ + 1 == st.seats ? 100 : occ * 10 + st.seats) : 0;
      if (grind) {
        if (latePush) {
          if (fillScore > bestFill ||
              (fillScore == bestFill &&
               (st.clientTime < bestTime || (st.clientTime == bestTime && pay > bestPay)))) {
            bestFill = fillScore;
            bestTime = st.clientTime;
            bestPay = pay;
            best = static_cast<int>(s);
          }
        } else if (st.clientTime < bestTime ||
                   (st.clientTime == bestTime && fillScore > bestFill) ||
                   (st.clientTime == bestTime && fillScore == bestFill && pay > bestPay)) {
          bestFill = fillScore;
          bestTime = st.clientTime;
          bestPay = pay;
          best = static_cast<int>(s);
        }
      } else if (pay > bestPay) {
        bestPay = pay;
        best = static_cast<int>(s);
      }
    }
    if (best < 0) continue;
    tryAssign(static_cast<int>(i), best);
    if (runs_[i].phase != Phase::Serving) continue;
    ++seated;
    note("[rachel] seat client " + std::to_string(i) + " station " +
         plan_.stations[static_cast<std::size_t>(best)].type + " left=" + std::to_string(maxAssign - seated));
  }
  return seated;
}

void SpaSim::workerHelp() {
  // Hired workers seat waiting clients only while idle. Active builds consume worker slots first, so a mid-build
  // day does not auto-seat every tick forever. Assistants stay passive (mentoting tip on assign).
  if (!playing_ || workers_ <= 0) return;
  const int idle = idleWorkers();
  if (idle <= 0) return;
  const int n = seatWaitingClients(idle);
  if (n > 0) note("[rachel] staff task seats=" + std::to_string(n) + " idle=" + std::to_string(idle));
}

int SpaSim::rushSeat() {
  // Fills every free accepted seat. Acceptance scripts call this to mimic a fast player; workers stay capped.
  if (!playing_) {
    note("[rachel] OnRushSeat ignored");
    return 0;
  }
  const int n = seatWaitingClients(64);
  note("[rachel] OnRushSeat seats=" + std::to_string(n));
  return n;
}

void SpaSim::onClickHireTab() { note("[rachel] OnClickHireTab"); }

void SpaSim::onHireWorkmanDown() {
  note("[rachel] OnHireWorkmanDown");
  const int before = workers_;
  hireWorker();
  if (workers_ > before) {
    completeOptionalGoal("hire_worker" + std::to_string(workers_));
    completeOptionalGoal("hire_worker1");
    if (workers_ >= 2) completeOptionalGoal("hire_worker2");
    if (workers_ >= 3) completeOptionalGoal("hire_worker3");
  }
}

void SpaSim::onHireAssistantDown() {
  note("[rachel] OnHireAssistantDown");
  const int before = assistants_;
  hireAssistant();
  if (assistants_ > before) {
    completeOptionalGoal("hire_assistant" + std::to_string(assistants_));
    completeOptionalGoal("hire_assistant1");
    if (assistants_ >= 2) completeOptionalGoal("hire_assistant2");
    if (assistants_ >= 3) completeOptionalGoal("hire_assistant3");
  }
}

bool SpaSim::press(float x, float y) {
  if (!playing_) return false;
  if (onCrystalClick(x, y)) return true;
  if (pressBuild(x, y)) return true;
  if (pressStaff(x, y)) return true;
  if (nearGong(x, y)) {
    gong(true);
    return true;
  }
  if (nearFinish(x, y)) {
    finish();
    return true;
  }
  int client = -1, station = -1;
  const bool onClient = nearestClient(x, y, client);
  const bool onStation = nearestStation(x, y, station);
  // Waiting spots can sit inside a station radius (Tokyo R6 vs client 4). With a client already
  // selected, the station click wins so a scripted seat is not swallowed as another select.
  if (onStation && selected_ >= 0) {
    tryAssign(selected_, station);
    return true;
  }
  if (onClient) {
    if (runs_[static_cast<std::size_t>(client)].traumaHelp == TraumaHelp::Needs) {
      selected_ = client;
      callTraumaHelp(static_cast<std::size_t>(client));
      return true;
    }
    selected_ = client;
    note("[rachel] select client " + std::to_string(client));
    return true;
  }
  if (onStation) {
    focusedStation_ = station;
    note("[rachel] focus station " + plan_.stations[static_cast<std::size_t>(station)].type + " cell=" +
         std::to_string(plan_.stations[static_cast<std::size_t>(station)].cell));
    return true;
  }
  return false;
}

void SpaSim::noteWear(std::size_t station) {
  if (station >= plan_.stations.size()) return;
  SpaStation& s = plan_.stations[station];
  ++s.wear;
  if (s.lifeClean > 0 && s.wear >= s.lifeClean && !s.dirty) {
    s.dirty = true;
    note("[rachel] dirty station " + s.type + " wear=" + std::to_string(s.wear) + "/" + std::to_string(s.lifeClean));
  }
  if (s.lifeFix > 0 && s.wear >= s.lifeFix && !s.broken) {
    s.broken = true;
    note("[rachel] broken station " + s.type + " wear=" + std::to_string(s.wear) + "/" + std::to_string(s.lifeFix));
  }
}

void SpaSim::applyFurnitureBonuses(std::size_t client, int station) {
  if (client >= runs_.size() || station < 0) return;
  ClientRun& r = runs_[client];
  const SpaClient& c = plan_.clients[client];
  const SpaStation& s = plan_.stations[static_cast<std::size_t>(station)];
  const int base = s.intakeManna * s.clientTime;
  if (chairTier_ >= 0 && chairTier_ < 3) {
    const int pct = plan_.chairBonus[chairTier_];
    const int tip = c.chairTip[chairTier_];
    int bonus = tip;
    if (pct != 0) bonus += base * pct / 100;
    if (bonus != 0) {
      r.award += bonus;
      note("[rachel] chair bonus tier=" + std::to_string(chairTier_) + " client " + std::to_string(client) +
           " station " + s.type + " karma +" + std::to_string(bonus));
    }
    if (c.waitInChair[chairTier_] > 0) {
      r.patience += c.waitInChair[chairTier_];
      r.waitBudget += c.waitInChair[chairTier_];
    }
  }
  if (tableTier_ >= 0 && tableTier_ < 3) {
    const int tip = c.tableTip[tableTier_];
    if (tip != 0) {
      r.award += tip;
      note("[rachel] table bonus tier=" + std::to_string(tableTier_) + " client " + std::to_string(client) +
           " station " + s.type + " karma +" + std::to_string(tip));
    }
  }
}

void SpaSim::markDayStart() {
  const std::string loc = dayStart_.location.empty() ? std::string() : dayStart_.location;
  dayStart_ = captureRetreatState(loc);
  if (!loc.empty()) dayStart_.location = loc;
  hasDayStart_ = true;
}

RetreatState SpaSim::captureRetreatState(const std::string& location) const {
  RetreatState state;
  state.location = location;
  state.purse = purse_;
  state.chairTier = chairTier_;
  state.tableTier = tableTier_;
  for (std::size_t cell = 0; cell < platformReady_.size(); ++cell) {
    if (platformReady_[cell]) state.readyPlatforms.push_back(static_cast<int>(cell));
  }
  for (std::size_t i = 0; i < plan_.stations.size(); ++i) {
    const SpaStation& s = plan_.stations[i];
    RetreatStation rs;
    rs.type = s.type;
    rs.cell = s.cell;
    rs.seats = s.seats;
    rs.wear = s.wear;
    rs.dirty = s.dirty;
    rs.broken = s.broken;
    rs.soothers = i < soothers_.size() && soothers_[i] != 0;
    rs.ready = s.ready;
    rs.placed = s.placed;
    rs.x = s.x;
    rs.y = s.y;
    state.stations.push_back(std::move(rs));
  }
  return state;
}

void SpaSim::applyRetreatState(const RetreatState& state) {
  pendingStation_.clear();
  pendingPlatform_ = false;
  builds_.clear();
  platformsBuilt_ = 0;
  focusedStation_ = -1;
  chairTier_ = state.chairTier;
  tableTier_ = state.tableTier;
  purse_ = state.purse;
  if (!state.location.empty()) dayStart_.location = state.location;

  // Keep campaign auto-placed wish stations; retreat inventory overlays owned seats/wear on matches
  // and must not wipe E1/R5/etc. that this level's clients still need.
  const std::vector<SpaStation> campaign = plan_.stations;
  if (!state.stations.empty()) {
    plan_.stations.clear();
    soothers_.clear();
    seats_.clear();
    for (const RetreatStation& rs : state.stations) {
      SpaStation s;
      s.type = rs.type;
      s.cell = rs.cell;
      s.seats = std::max(1, rs.seats);
      s.wear = rs.wear;
      s.dirty = rs.dirty;
      s.broken = rs.broken;
      s.ready = rs.ready;
      s.placed = rs.placed;
      s.x = rs.x;
      s.y = rs.y;
      applyStationTune(s, findKind(s.type));
      if (s.seats > s.maxSeats) s.seats = s.maxSeats;
      plan_.stations.push_back(s);
      soothers_.push_back(rs.soothers ? 1 : 0);
      seats_.emplace_back();
      resizeSeats(plan_.stations.size() - 1);
    }
    bool usedCell[8] = {};
    for (const SpaStation& s : plan_.stations) {
      if (s.cell >= 0 && s.cell < 8) usedCell[s.cell] = true;
    }
    for (const SpaStation& c : campaign) {
      bool have = false;
      for (const SpaStation& s : plan_.stations) {
        if (s.type == c.type) {
          have = true;
          break;
        }
      }
      if (have) continue;
      SpaStation s = c;
      applyStationTune(s, findKind(s.type));
      if (s.cell < 0 || s.cell >= 8 || usedCell[s.cell]) {
        s.cell = -1;
        for (int i = 0; i < 8; ++i) {
          if (!usedCell[i]) {
            s.cell = i;
            break;
          }
        }
      }
      if (s.cell >= 0 && s.cell < 8) usedCell[s.cell] = true;
      plan_.stations.push_back(s);
      soothers_.push_back(0);
      seats_.emplace_back();
      resizeSeats(plan_.stations.size() - 1);
      note("[rachel] retreat merge station " + s.type + " cell=" + std::to_string(s.cell));
    }
    startStationCount_ = plan_.stations.size();
  } else {
    seats_.assign(plan_.stations.size(), {});
    for (std::size_t i = 0; i < plan_.stations.size(); ++i) resizeSeats(i);
  }
  clearOccupants();

  if (!state.readyPlatforms.empty() && !platformReady_.empty()) {
    std::fill(platformReady_.begin(), platformReady_.end(), 0);
    for (int cell : state.readyPlatforms) {
      if (cell >= 0 && static_cast<std::size_t>(cell) < platformReady_.size())
        platformReady_[static_cast<std::size_t>(cell)] = 1;
    }
  }
  char buf[160];
  std::snprintf(buf, sizeof buf, "[rachel] retreat load location=%s purse=%d stations=%zu chair=%d table=%d",
                state.location.c_str(), purse_, plan_.stations.size(), chairTier_, tableTier_);
  note(buf);
  for (const SpaStation& s : plan_.stations) {
    std::snprintf(buf, sizeof buf, "[rachel] retreat station %s cell=%d seats=%d wear=%d dirty=%d broken=%d",
                  s.type.c_str(), s.cell, s.seats, s.wear, s.dirty ? 1 : 0, s.broken ? 1 : 0);
    note(buf);
  }
}

void SpaSim::onClickImproveTab() { note("[rachel] OnClickImproveTab"); }

void SpaSim::buySeat(const std::string& placeId) {
  if (!playing_) {
    note("[rachel] seat refused not playing");
    return;
  }
  if (focusedStation_ < 0 || static_cast<std::size_t>(focusedStation_) >= plan_.stations.size()) {
    note("[rachel] seat refused no_station");
    return;
  }
  SpaStation& s = plan_.stations[static_cast<std::size_t>(focusedStation_)];
  if (s.seats >= s.maxSeats) {
    note("[rachel] seat refused max " + s.type + " seats=" + std::to_string(s.seats) + "/" + std::to_string(s.maxSeats));
    return;
  }
  if (s.seatCost <= 0) {
    note("[rachel] seat refused no_cost " + s.type);
    return;
  }
  if (purse_ < s.seatCost) {
    note("[rachel] seat refused funds cost=" + std::to_string(s.seatCost) + " purse=" + std::to_string(purse_));
    return;
  }
  purse_ -= s.seatCost;
  const int cost = s.seatCost;
  ++s.seats;
  resizeSeats(static_cast<std::size_t>(focusedStation_));
  char buf[200];
  std::snprintf(buf, sizeof buf,
                "[rachel] seat buy %s place=%s seats=%d/%d cost=%d purse=%d time=%d building=task_build_place",
                s.type.c_str(), placeId.c_str(), s.seats, s.maxSeats, cost, purse_, s.seatBuildTime);
  note(buf);
  note("[rachel] seat complete " + s.type + " seats=" + std::to_string(s.seats));
}

void SpaSim::fixFocusedStation() {
  if (!playing_) {
    note("[rachel] fix refused not playing");
    return;
  }
  if (focusedStation_ < 0 || static_cast<std::size_t>(focusedStation_) >= plan_.stations.size()) {
    note("[rachel] fix refused no_station");
    return;
  }
  SpaStation& s = plan_.stations[static_cast<std::size_t>(focusedStation_)];
  if (!s.broken && !s.dirty && s.wear <= 0) {
    note("[rachel] fix refused not_needed " + s.type);
    return;
  }
  if (purse_ < s.fixCost) {
    note("[rachel] fix refused funds cost=" + std::to_string(s.fixCost) + " purse=" + std::to_string(purse_));
    return;
  }
  purse_ -= s.fixCost;
  const int cost = s.fixCost;
  s.broken = false;
  s.dirty = false;
  s.wear = 0;
  char buf[200];
  std::snprintf(buf, sizeof buf, "[rachel] fix station %s cost=%d purse=%d time=%d building=task_fix_station",
                s.type.c_str(), cost, purse_, s.fixTime);
  note(buf);
  note("[rachel] fix complete " + s.type);
}

void SpaSim::cleanFocusedStation() {
  if (!playing_) {
    note("[rachel] clean refused not playing");
    return;
  }
  if (focusedStation_ < 0 || static_cast<std::size_t>(focusedStation_) >= plan_.stations.size()) {
    note("[rachel] clean refused no_station");
    return;
  }
  SpaStation& s = plan_.stations[static_cast<std::size_t>(focusedStation_)];
  if (!s.dirty) {
    note("[rachel] clean refused not_dirty " + s.type);
    return;
  }
  if (purse_ < s.cleanCost) {
    note("[rachel] clean refused funds cost=" + std::to_string(s.cleanCost) + " purse=" + std::to_string(purse_));
    return;
  }
  purse_ -= s.cleanCost;
  const int cost = s.cleanCost;
  s.dirty = false;
  if (s.lifeClean > 0) s.wear = std::min(s.wear, s.lifeClean - 1);
  char buf[200];
  std::snprintf(buf, sizeof buf, "[rachel] clean station %s cost=%d purse=%d time=%d building=task_clean_station",
                s.type.c_str(), cost, purse_, s.cleanTime);
  note(buf);
  note("[rachel] clean complete " + s.type);
}

void SpaSim::buyFurnitureChair(const std::string& id, const std::string& tierText) {
  if (!playing_) {
    note("[rachel] furniture refused not playing");
    return;
  }
  const SpaFurniture* f = findFurniture(id);
  if (!f) {
    note("[rachel] furniture refused unknown " + id);
    return;
  }
  const int tier = std::atoi(tierText.c_str());
  if (tier < 0 || tier > 2) {
    note("[rachel] furniture refused tier " + tierText);
    return;
  }
  if (purse_ < f->cost) {
    note("[rachel] furniture refused funds cost=" + std::to_string(f->cost) + " purse=" + std::to_string(purse_));
    return;
  }
  purse_ -= f->cost;
  chairTier_ = tier;
  char buf[200];
  std::snprintf(buf, sizeof buf, "[rachel] furniture chair id=%s tier=%d cost=%d purse=%d building=task_build_chair",
                id.c_str(), tier, f->cost, purse_);
  note(buf);
  completeOptionalGoal("chair" + std::to_string(tier) + "_1");
  completeOptionalGoal("chair" + std::to_string(tier) + "_2");
  completeOptionalGoal("chair" + std::to_string(tier) + "_3");
}

void SpaSim::buyFurnitureTable(const std::string& id, const std::string& tierText) {
  if (!playing_) {
    note("[rachel] furniture refused not playing");
    return;
  }
  const SpaFurniture* f = findFurniture(id);
  if (!f) {
    note("[rachel] furniture refused unknown " + id);
    return;
  }
  const int tier = std::atoi(tierText.c_str());
  if (tier < 0 || tier > 2) {
    note("[rachel] furniture refused tier " + tierText);
    return;
  }
  if (purse_ < f->cost) {
    note("[rachel] furniture refused funds cost=" + std::to_string(f->cost) + " purse=" + std::to_string(purse_));
    return;
  }
  purse_ -= f->cost;
  tableTier_ = tier;
  char buf[200];
  std::snprintf(buf, sizeof buf, "[rachel] furniture table id=%s tier=%d cost=%d purse=%d building=task_build_table",
                id.c_str(), tier, f->cost, purse_);
  note(buf);
  completeOptionalGoal("table" + std::to_string(tier));
}

}  // namespace choco::games::rachel
