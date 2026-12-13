// The Rachel's Retreat module stub (port/DECISIONS.md M0): registration, detection, the assets.pfp requirement.
#include <doctest/doctest.h>

#include <algorithm>
#include <cstdint>
#include <filesystem>
#include <fstream>
#include <iterator>
#include <memory>
#include <optional>
#include <string>
#include <vector>

#include "assets/AssetFS.h"
#include "audio/Audio.h"
#include "audio/EventTable.h"
#include "audio/OggStream.h"
#include "audio/Pcm.h"
#include "games/Registry.h"
#include "games/rachel/AudioEvents.h"
#include "games/rachel/LevelGoals.h"
#include "games/rachel/NirvanaRoom.h"
#include "games/rachel/SpaLevel.h"
#include "games/rachel/scene/SceneDoc.h"
#include "script/ScriptContext.h"
#include "sdk/Users.h"

using namespace choco;

namespace {

// A loose tree that looks like Rachel's Retreat to detection but has no archive.
std::string looseTree() {
  const std::filesystem::path dir = std::filesystem::path(CHOCO_TEST_OUT) / "rachel_loose";
  std::filesystem::remove_all(dir);
  std::filesystem::create_directories(dir / "scripts");
  std::ofstream(dir / "settings.xml") << "<settings><game>Rachel's Retreat</game></settings>\n";
  std::ofstream(dir / "scripts" / "mainloop.lua") << "function Main() end\nreturn Main\n";
  return dir.string();
}

}  // namespace


namespace {
// R2: one correct service fills a meter that starts at 9; gongDelay 0 auto-sends Ready clients on the same tick.
void armOneServiceLoop(games::rachel::SpaLevelPlan& plan, int startMeter = 9) {
  plan.gongDelay = 0;
  for (games::rachel::SpaClient& c : plan.clients) c.startNirvana = startMeter;
}
}  // namespace

TEST_CASE("rachel module: registered, detected from settings.xml, refuses a tree without assets.pfp") {
  const script::GameModule* m = games::findModule("rachel");
  REQUIRE(m != nullptr);
  CHECK(std::string(m->profile().mainloop) == "scripts/mainloop.lua");

  assets::AssetFS fs(looseTree(), "");
  REQUIRE(fs.ok());
  std::string why;
  CHECK(std::string(games::detectGame(fs, "", why).profile().id) == "rachel");
  CHECK(why.find("Rachel's Retreat") != std::string::npos);
  CHECK(m->refuseAssets(fs).find("no assets.pfp") != std::string::npos);

  const games::rachel::LevelGoals bamboo = games::rachel::readLevelGoals(
      "<game><location id=\"location00\" type=\"Bamboo Island\"><levels><level id=\"level00\">"
      "<goals><client_nirvana value=\"3\"/><karma value=\"350\"/></goals>"
      "<guru><client_nirvana value=\"4\"/><manna value=\"500\"/><silver value=\"50\"/><gold value=\"75\"/></guru></level></levels></location>"
      "<location id=\"location01\" type=\"Other\"><levels><level id=\"level00\">"
      "<goals><client_nirvana value=\"9\"/><karma value=\"1\"/></goals></level></levels></location></game>",
      "location00", "level00");
  CHECK(bamboo.found);
  CHECK(bamboo.place == "Bamboo Island");
  CHECK(bamboo.clients == 3);
  CHECK(bamboo.karma == 350);
  CHECK(bamboo.guruClients == 4);
  CHECK(bamboo.guruKarma == 500);
  CHECK(bamboo.guruSilver == 50);
  CHECK(bamboo.guruGold == 75);
  const games::rachel::GuruAward miss = games::rachel::scoreGuruAward(3, 420, bamboo);
  CHECK(miss.tier == games::rachel::GuruTier::None);
  CHECK(miss.count == 0);
  const games::rachel::GuruAward silver = games::rachel::scoreGuruAward(4, 420, bamboo);
  CHECK(silver.tier == games::rachel::GuruTier::Silver);
  CHECK(silver.count == 50);
  const games::rachel::GuruAward gold = games::rachel::scoreGuruAward(4, 500, bamboo);
  CHECK(gold.tier == games::rachel::GuruTier::Gold);
  CHECK(gold.count == 75);
  CHECK(games::rachel::scoreGuruAward(4, 499, bamboo).tier == games::rachel::GuruTier::Silver);
  CHECK(games::rachel::scoreGuruAward(3, 900, bamboo).tier == games::rachel::GuruTier::None);
  CHECK(games::rachel::parseGuruTier("GOLD! +75") == games::rachel::GuruTier::Gold);
  CHECK(games::rachel::parseGuruTier("SILVER! +50") == games::rachel::GuruTier::Silver);
  CHECK(games::rachel::parseGuruTier("") == games::rachel::GuruTier::None);
  CHECK(games::rachel::guruTierBetter(games::rachel::GuruTier::Gold, games::rachel::GuruTier::Silver));
  CHECK(games::rachel::guruTierBetter(games::rachel::GuruTier::Silver, games::rachel::GuruTier::None));
  CHECK_FALSE(games::rachel::guruTierBetter(games::rachel::GuruTier::Gold, games::rachel::GuruTier::Gold));
  CHECK_FALSE(games::rachel::guruTierBetter(games::rachel::GuruTier::Silver, games::rachel::GuruTier::Gold));

  games::rachel::SceneDoc doc;
  std::string error;
  const char* sxm =
      "<scene id=\"t\"><templates><internal>"
      "<template name=\"level_template\"><on_mouse_down><script>OnLevelDown($this.id);</script></on_mouse_down>"
      "<states><st id=\"normal\" ht=\"1\"/></states></template>"
      "<template name=\"loc\" expand_func=\"KEEP;\">"
      "<st id=\"disabled\"><script>%expand_func%</script></st></template>"
      "</internal></templates><objects>"
      "<object id=\"location00level00\" template=\"level_template\"/>"
      "<object id=\"location01\"><states template=\"loc\">"
      "<params expand_func=\"location01_Expand(true);\"/></states></object>"
      "</objects></scene>";
  REQUIRE(games::rachel::SceneDoc::parse(sxm, doc, error));
  REQUIRE(doc.objects.size() == 2);
  CHECK(doc.objects[0].mouseDown.script.find("OnLevelDown") != std::string::npos);
  CHECK(doc.objects[0].states.size() == 1);
  REQUIRE(doc.objects[1].states.size() == 1);
  CHECK(doc.objects[1].states[0].id == "disabled");
  CHECK(doc.objects[1].states[0].inScript == "location01_Expand(true);");

  const std::filesystem::path empty = std::filesystem::path(CHOCO_TEST_OUT) / "rachel_empty";
  std::filesystem::remove_all(empty);
  std::filesystem::create_directories(empty);
  assets::AssetFS none(empty.string(), "");
  REQUIRE(none.ok());
  CHECK_FALSE(m->refuseAssets(none).empty());
}

TEST_CASE("rachel spa: config, busy station, service, win, failure, retry, stop") {
  const char* xml =
      "<configs><globals><stations>"
      "<station id=\"R4\" client_time=\"10\" intake_manna=\"12\"/>"
      "<station id=\"R2\" client_time=\"10\" intake_manna=\"18\"/>"
      "</stations></globals><locations>"
      "<location id=\"location00\" type=\"Bamboo Island\">"
      "<zones file=\"configs/zone00.zxm\"/>"
      "<start_stations><station type=\"R2\" cell=\"0\"/><station type=\"R4\" cell=\"5\"/></start_stations>"
      "<levels><level id=\"level00\">"
      "<clients><client arrive_time=\"2\" station=\"R4, R2\"><correct_station value=\"20\"/></client></clients>"
      "<day_time value=\"55\"/>"
      "<goals><client_nirvana value=\"3\"/><karma value=\"350\"/></goals>"
      "</level></levels></location></locations></configs>";
  const games::rachel::SpaLevelPlan bamboo = games::rachel::readSpaLevel(xml, "location00", "level00");
  CHECK(bamboo.found);
  CHECK(bamboo.daySeconds == doctest::Approx(55));
  CHECK(bamboo.zoneFile == "configs/zone00.zxm");
  CHECK(bamboo.scenePath == "scenes/locations/location00/location00.sxm");
  CHECK(bamboo.goals.clients == 3);
  CHECK(bamboo.goals.karma == 350);
  REQUIRE(bamboo.stations.size() == 2);
  CHECK(bamboo.stations[0].type == "R2");
  CHECK(bamboo.stations[0].cell == 0);
  CHECK(bamboo.stations[0].clientTime == 10);
  CHECK(bamboo.stations[0].intakeManna == 18);
  CHECK(bamboo.stations[1].type == "R4");
  CHECK(bamboo.stations[1].intakeManna == 12);
  REQUIRE(bamboo.clients.size() == 1);
  CHECK(bamboo.clients[0].arrive == doctest::Approx(2));
  CHECK(bamboo.clients[0].patience == doctest::Approx(20));
  CHECK(bamboo.clients[0].accepts.size() == 2);

  const std::vector<gfx::PointF> waiting = games::rachel::readWaitingPoints(
      "<zones><waiting pos=\"382,230, 410,244\"/></zones>");
  REQUIRE(waiting.size() == 2);
  CHECK(waiting[0].x == doctest::Approx(382));
  CHECK(waiting[1].y == doctest::Approx(244));

  const games::rachel::ZoneLayout zone = games::rachel::readZoneLayout(
      "<zones><door pos=\"750, 50\"/><exit pos=\"795,0\"/><waiting pos=\"382,230, 410,244\"/>"
      "<workman pos=\"176,106, 176,106\"/></zones>");
  CHECK(zone.hasDoor);
  CHECK(zone.door.x == doctest::Approx(750));
  CHECK(zone.door.y == doctest::Approx(50));
  CHECK(zone.hasExit);
  CHECK(zone.exitPoint.x == doctest::Approx(795));
  CHECK(zone.exitPoint.y == doctest::Approx(0));
  REQUIRE(zone.waiting.size() == 2);
  REQUIRE(zone.workmen.size() == 2);
  CHECK(zone.workmen[0].x == doctest::Approx(176));
  CHECK(zone.workmen[0].y == doctest::Approx(106));

  games::rachel::SpaLevelPlan plan;
  plan.goals.clients = 2;
  plan.goals.karma = 200;
  plan.daySeconds = 30;
  plan.clients.push_back({0, 20, {"R4"}, {}});
  plan.clients.push_back({0, 20, {"R4"}, {}});
  plan.stations.push_back({"R4", 5, 2, 50});
  plan.stations.push_back({"R1", 1, 2, 10});
  plan.waiting = {{10, 10}, {40, 10}};
  armOneServiceLoop(plan);

  std::vector<std::string> lines, cues;
  games::rachel::SpaSim sim(
      plan, [&](const std::string& line) { lines.push_back(line); },
      [&](const std::string& name) { cues.push_back(name); });
  sim.placeStation("R4", 100, 100);
  sim.placeStation("R1", 200, 100);
  sim.start();
  sim.tick(0.05);
  CHECK(sim.press(10, 10));
  CHECK(sim.press(200, 100));  // R1 is not what client 0 asked for
  CHECK(sim.press(100, 100));
  CHECK(sim.press(40, 10));
  CHECK(sim.press(100, 100));  // R4 is busy with client 0
  sim.tick(2);
  CHECK(sim.karma() == 100);
  CHECK(sim.nirvana() == 1);
  CHECK(sim.end() == games::rachel::SpaEnd::None);
  CHECK(sim.press(40, 10));
  CHECK(sim.press(100, 100));  // service freed R4
  sim.tick(2);
  CHECK(sim.karma() == 200);
  CHECK(sim.nirvana() == 2);
  CHECK(sim.goalsMet());
  sim.finish();
  CHECK(sim.end() == games::rachel::SpaEnd::Win);
  CHECK(sim.takeEnd() == games::rachel::SpaEnd::Win);
  CHECK(sim.takeEnd() == games::rachel::SpaEnd::None);
  sim.tick(10);  // paused: the win is not repeated and the clock does not move
  CHECK(sim.time() == doctest::Approx(4.05));
  CHECK(sim.end() == games::rachel::SpaEnd::Win);

  // A waiting spot inside a station radius: select, then the same click assigns.
  {
    games::rachel::SpaLevelPlan overlap;
    overlap.goals.clients = 1;
    overlap.goals.karma = 100;
    overlap.daySeconds = 30;
    overlap.clients.push_back({0, 20, {"R6"}, {}});
    overlap.stations.push_back({"R6", 5, 2, 50});
    overlap.waiting = {{508, 256}};
    armOneServiceLoop(overlap);
    std::vector<std::string> olines;
    games::rachel::SpaSim osim(overlap, [&](const std::string& line) { olines.push_back(line); });
    osim.placeStation("R6", 508, 247);
    osim.start();
    osim.tick(0.05);
    CHECK(osim.press(518, 256));
    CHECK(osim.press(508, 247));
    osim.tick(2);
    CHECK(osim.nirvana() == 1);
    CHECK(osim.goalsMet());
    osim.finish();
    CHECK(osim.end() == games::rachel::SpaEnd::Win);
    bool assigned = false;
    for (const std::string& line : olines) assigned = assigned || line.find("assign client 0 -> R6") != std::string::npos;
    CHECK(assigned);
  }

  int wins = 0, busy = 0, mismatch = 0;
  for (const std::string& line : lines) {
    wins += line.find("[rachel] win ") == 0;
    busy += line.find("[rachel] busy R4 rejected client 1") != std::string::npos;
    mismatch += line.find("[rachel] mismatch R1 rejected client 0") != std::string::npos;
  }
  CHECK(wins == 1);
  CHECK(busy == 1);
  CHECK(mismatch == 1);
  CHECK(std::count(cues.begin(), cues.end(), "client_place") == 2);
  CHECK(std::count(cues.begin(), cues.end(), "client_finish") == 2);

  games::rachel::SpaLevelPlan failPlan;
  failPlan.goals.clients = 3;
  failPlan.goals.karma = 350;
  failPlan.daySeconds = 5;
  failPlan.clients.push_back({1, 10, {"R4"}, {}});
  failPlan.stations.push_back({"R4", 5, 10, 12});
  failPlan.waiting = {{10, 10}};
  lines.clear();
  games::rachel::SpaSim fail(failPlan, [&](const std::string& line) { lines.push_back(line); });
  fail.placeStation("R4", 10, 10);
  fail.start();
  CHECK(fail.playing());
  fail.tick(5);
  CHECK(fail.end() == games::rachel::SpaEnd::FailClients);
  fail.tick(5);
  int fails = 0;
  for (const std::string& line : lines) fails += line.find("[rachel] fail clients") == 0;
  CHECK(fails == 1);
  const double atFail = fail.time();
  fail.retry();
  CHECK(fail.playing());
  CHECK(fail.karma() == 0);
  CHECK(fail.nirvana() == 0);
  CHECK(fail.time() == doctest::Approx(0));
  CHECK(fail.end() == games::rachel::SpaEnd::None);
  fail.stop();
  fail.tick(20);
  CHECK(fail.stopped());
  CHECK(fail.time() == doctest::Approx(0));
  CHECK(atFail == doctest::Approx(5));
  int stopped = 0, clocks = 0;
  for (const std::string& line : lines) {
    stopped += line.find("[rachel] level stopped") == 0;
    clocks += line.find("[rachel] clock started") == 0;
  }
  CHECK(stopped == 1);
  CHECK(clocks == 2);
}

TEST_CASE("rachel spa: a client walks door, waiting spot, station, exit") {
  games::rachel::SpaLevelPlan plan;
  plan.goals.clients = 2;
  plan.goals.karma = 500;
  plan.daySeconds = 30;
  plan.hasDoor = true;
  plan.door = {0, 0};
  plan.hasExit = true;
  plan.exitPoint = {0, 100};
  plan.waiting = {{80, 0}};
  plan.clients.push_back({0, 20, {"R4"}, {}});
  plan.stations.push_back({"R4", 5, 1, 100});
  armOneServiceLoop(plan);

  std::vector<std::string> lines;
  games::rachel::SpaSim sim(plan, [&](const std::string& line) { lines.push_back(line); });
  sim.placeStation("R4", 80, 40);
  sim.start();
  sim.tick(0.25);
  const std::vector<games::rachel::SpaSim::SpaWalker> mid = sim.walkers();
  REQUIRE(mid.size() == 1);
  CHECK(mid[0].walking);
  CHECK(mid[0].x == doctest::Approx(40).epsilon(0.05));
  sim.tick(1);
  const std::vector<games::rachel::SpaSim::SpaWalker> waited = sim.walkers();
  REQUIRE(waited.size() == 1);
  CHECK_FALSE(waited[0].walking);
  CHECK(waited[0].x == doctest::Approx(80));
  CHECK(sim.press(80, 0));
  CHECK(sim.press(80, 40));
  const std::vector<games::rachel::SpaSim::SpaWalker> toStation = sim.walkers();
  REQUIRE(toStation.size() == 1);
  CHECK(toStation[0].walking);
  sim.tick(0.1);
  CHECK(sim.walkers()[0].y > 1);
  sim.tick(1);
  CHECK(sim.karma() == 100);
  REQUIRE(sim.walkers().size() == 1);
  CHECK(sim.walkers()[0].walking);
  sim.tick(1);
  CHECK(sim.walkers().empty());
  CHECK(sim.end() == games::rachel::SpaEnd::None);

  int fromDoor = 0, toStationLeg = 0, toExit = 0, ats = 0;
  for (const std::string& line : lines) {
    fromDoor += line.find("[rachel] walk client 0 from 0,0 to 80,0") != std::string::npos;
    toStationLeg += line.find("[rachel] walk client 0 from 80,0 to 80,40") != std::string::npos;
    toExit += line.find("[rachel] walk client 0 from 80,40 to 0,100") != std::string::npos;
    ats += line.find("[rachel] walk client 0 at ") != std::string::npos;
  }
  CHECK(fromDoor == 1);
  CHECK(toStationLeg == 1);
  CHECK(toExit == 1);
  CHECK(ats >= 2);
}

TEST_CASE("rachel spa: walker timer progress follows patience and service remaining") {
  games::rachel::SpaLevelPlan plan;
  plan.goals.clients = 2;
  plan.goals.karma = 500;
  plan.daySeconds = 60;
  plan.gongDelay = 10;
  plan.hasDoor = false;
  plan.waiting = {{40, 0}};
  plan.clients.push_back({0, 20, {"R4"}, {}});
  plan.clients[0].startNirvana = 9;
  {
    games::rachel::SpaStation st;
    st.type = "R4";
    st.clientTime = 10;
    st.seats = 1;
    st.intakeManna = 100;
    plan.stations.push_back(st);
  }

  games::rachel::SpaSim sim(plan, [](const std::string&) {});
  sim.placeStation("R4", 40, 40);
  sim.start();
  sim.tick(0.01);
  REQUIRE(sim.walkers().size() == 1);
  CHECK(sim.walkers()[0].timerMode == "wait");
  CHECK(sim.walkers()[0].timerProgress == doctest::Approx(1.0).epsilon(0.05));
  sim.tick(10);
  REQUIRE(sim.walkers().size() == 1);
  CHECK(sim.walkers()[0].timerMode == "wait");
  CHECK(sim.walkers()[0].timerProgress == doctest::Approx(0.5).epsilon(0.08));
  REQUIRE(sim.press(40, 0));
  REQUIRE(sim.press(40, 40));
  REQUIRE(sim.walkers().size() == 1);
  CHECK(sim.walkers()[0].timerMode == "serve");
  CHECK(sim.walkers()[0].timerProgress == doctest::Approx(1.0).epsilon(0.05));
  sim.tick(5);
  REQUIRE(sim.walkers().size() == 1);
  CHECK(sim.walkers()[0].timerMode == "serve");
  CHECK(sim.walkers()[0].timerProgress == doctest::Approx(0.5).epsilon(0.08));
  sim.tick(4.9);
  REQUIRE(sim.walkers().size() == 1);
  CHECK(sim.walkers()[0].timerMode == "serve");
  CHECK(sim.walkers()[0].timerProgress == doctest::Approx(0.01).epsilon(0.05));
  sim.tick(0.2);
  REQUIRE(sim.walkers().size() == 1);
  CHECK(sim.walkers()[0].timerMode == "ready");
  CHECK(sim.walkers()[0].timerProgress > 0.7f);
  // Continue mid-serve must keep remaining fraction, not restart at 1.0.
  games::rachel::SpaLevelPlan plan2 = plan;
  games::rachel::SpaSim first(plan2, [](const std::string&) {});
  first.placeStation("R4", 40, 40);
  first.start();
  first.tick(0.01);
  REQUIRE(first.press(40, 0));
  REQUIRE(first.press(40, 40));
  first.tick(4);
  const auto mid = first.walkers();
  REQUIRE(mid.size() == 1);
  CHECK(mid[0].timerMode == "serve");
  const float midRemain = mid[0].timerProgress;
  CHECK(midRemain == doctest::Approx(0.6).epsilon(0.08));
  const games::rachel::SpaSnapshot snap = first.capture("location00", "level00");
  first.stop();
  games::rachel::SpaSim again(plan, [](const std::string&) {});
  again.placeStation("R4", 40, 40);
  REQUIRE(again.restore(snap));
  again.start();
  REQUIRE(again.walkers().size() == 1);
  CHECK(again.walkers()[0].timerMode == "serve");
  CHECK(again.walkers()[0].timerProgress == doctest::Approx(midRemain).epsilon(0.08));
}

TEST_CASE("rachel spa: a mid-day snapshot restores the clock, the score and the client") {
  games::rachel::SpaLevelPlan plan;
  plan.goals.clients = 2;
  plan.goals.karma = 500;
  plan.daySeconds = 40;
  plan.hasDoor = true;
  plan.door = {0, 0};
  plan.hasExit = true;
  plan.exitPoint = {0, 80};
  plan.waiting = {{40, 0}};
  plan.clients.push_back({0, 30, {"R4"}, {}});
  plan.stations.push_back({"R4", 5, 2, 50});
  armOneServiceLoop(plan);

  std::vector<std::string> lines;
  games::rachel::SpaSim sim(plan, [&](const std::string& line) { lines.push_back(line); });
  sim.placeStation("R4", 40, 40);
  sim.start();
  sim.tick(0.05);
  CHECK(sim.press(40, 0));
  CHECK(sim.press(40, 40));
  sim.tick(0.05);
  CHECK(sim.resumable());
  CHECK(sim.karma() == 0);
  const games::rachel::SpaSnapshot taken = sim.capture("location00", "level00");
  CHECK(taken.clients.size() == 1);
  CHECK(taken.clients[0].phase == "serving");
  CHECK(taken.clients[0].walking);
  CHECK(taken.time == doctest::Approx(0.1));
  const std::string text = games::rachel::writeSpaSnapshot(taken);
  const std::optional<games::rachel::SpaSnapshot> back = games::rachel::readSpaSnapshot(text);
  REQUIRE(back);
  CHECK(back->location == "location00");
  CHECK(back->karma == 0);
  CHECK(back->clients[0].phase == "serving");
  CHECK(back->clients[0].walking);
  CHECK(back->clients[0].serveLeft == doctest::Approx(taken.clients[0].serveLeft));
  CHECK(back->clients[0].x == doctest::Approx(taken.clients[0].x).epsilon(0.001));
  CHECK_FALSE(games::rachel::readSpaSnapshot("nope"));
  CHECK_FALSE(games::rachel::readSpaSnapshot("rachel-spa 1\nlocation location00\n"));
  CHECK(games::rachel::spaSnapshotRel("Avery") == "profiles/Avery/spa_level.txt");
  CHECK(games::rachel::spaSnapshotRel("..").empty());
  CHECK(games::rachel::spaSnapshotRel("a/b").empty());

  const std::filesystem::path dir = std::filesystem::path(CHOCO_TEST_OUT) / "rachel_snapshot";
  std::filesystem::remove_all(dir);
  sdk::UserStore users(dir.string());
  REQUIRE(users.create("Avery") == 0);
  const std::string rel = games::rachel::spaSnapshotRel(users.folder(0));
  REQUIRE(users.writeFile(rel, text));
  REQUIRE(users.readFile(rel) == text);

  lines.clear();
  games::rachel::SpaSim again(plan, [&](const std::string& line) { lines.push_back(line); });
  again.placeStation("R4", 40, 40);
  REQUIRE(again.restore(*back));
  CHECK(again.resumable());
  CHECK(again.time() == doctest::Approx(0.1));
  REQUIRE(again.walkers().size() == 1);
  CHECK(again.walkers()[0].walking);
  CHECK(again.walkers()[0].x == doctest::Approx(taken.clients[0].x).epsilon(0.001));
  CHECK_FALSE(again.restore(*back));  // already started
  again.tick(taken.clients[0].serveLeft + 0.05);
  CHECK(again.karma() == 100);
  CHECK(again.nirvana() == 1);
  CHECK(again.end() == games::rachel::SpaEnd::None);
  int restores = 0, phases = 0, clocks = 0;
  for (const std::string& line : lines) {
    restores += line.find("[rachel] restore clients=1 karma=0 nirvana=0") == 0;
    phases += line.find("[rachel] restore client 0 phase=serving") == 0;
    clocks += line.find("[rachel] clock started") == 0;
  }
  CHECK(restores == 1);
  CHECK(phases == 1);
  CHECK(clocks == 0);

  games::rachel::SpaSnapshot other = *back;
  other.clients.push_back(other.clients[0]);
  games::rachel::SpaSim reject(plan, [](const std::string&) {});
  CHECK_FALSE(reject.restore(other));
  CHECK_FALSE(reject.resumable());

  REQUIRE(users.removeFile(rel));
  CHECK_FALSE(users.readFile(rel));
  CHECK(users.removeFile(rel));
  CHECK_FALSE(users.removeFile("../spa_level.txt"));
}

TEST_CASE("rachel cadi project: a UI cue, a service cue and a music bed, plus stops") {
  const std::filesystem::path dir = std::filesystem::path(CHOCO_TEST_OUT) / "rachel_cadi_proj";
  std::filesystem::remove_all(dir);
  std::filesystem::create_directories(dir / "cadi" / "audio");
  for (const char* name : {"button_click.ogg", "client_finish.ogg", "Gyro_loop.ogg", "BambooIsland.ogg", "UI_Music1_3.ogg"})
    std::ofstream(dir / "cadi" / "audio" / name) << "x";
  std::ofstream(dir / "cadi" / "project.xml") << R"xml(<?xml version="1.0" ?>
<Project>
  <PropertySet>
    <Name>button_click</Name>
    <PlayerType>MixerChannel</PlayerType>
    <Parent>New Mixer 2</Parent>
    <ChildName>button_click.ogg clip</ChildName>
  </PropertySet>
  <PropertySet>
    <Name>button_click.ogg clip</Name>
    <PlayerType>LoopBox</PlayerType>
    <ResourceName>SFX\button_click.ogg</ResourceName>
  </PropertySet>
  <PropertySet>
    <Name>client_finish</Name>
    <PlayerType>MixerChannel</PlayerType>
    <Parent>New Mixer 2</Parent>
    <ChildName>client_finish.ogg clip</ChildName>
  </PropertySet>
  <PropertySet>
    <Name>client_finish.ogg clip</Name>
    <PlayerType>LoopBox</PlayerType>
    <ResourceName>SFX\client_finish.ogg</ResourceName>
  </PropertySet>
  <PropertySet>
    <Name>Gyro_loop</Name>
    <PlayerType>MixerChannel</PlayerType>
    <Parent>New Mixer 2</Parent>
    <ChildName>Gyro_loop.ogg clip</ChildName>
  </PropertySet>
  <PropertySet>
    <Name>Gyro_loop.ogg clip</Name>
    <PlayerType>LoopBox</PlayerType>
    <ResourceLoopEnabled>true</ResourceLoopEnabled>
    <ResourceName>SFX\Gyro_loop.ogg</ResourceName>
  </PropertySet>
  <PropertySet>
    <Name>bamboo_environments</Name>
    <PlayerType>MixerChannel</PlayerType>
    <Parent>New Mixer 3</Parent>
    <ChildName>BambooIsland.ogg clip</ChildName>
  </PropertySet>
  <PropertySet>
    <Name>BambooIsland.ogg clip</Name>
    <PlayerType>LoopBox</PlayerType>
    <ResourceLoopEnabled>true</ResourceLoopEnabled>
    <ResourceName>environments\BambooIsland.ogg</ResourceName>
  </PropertySet>
  <PropertySet>
    <Name>menu_music</Name>
    <PlayerType>ArrangementClip</PlayerType>
    <ResourceName>New Arrangement 2</ResourceName>
    <TimeLineLoopEnabled>true</TimeLineLoopEnabled>
  </PropertySet>
  <PropertySet>
    <Name>New Arrangement 2</Name>
    <PlayerType>Arrangement</PlayerType>
    <SoundList><StringList><String>UI_Music1_3</String><String>not_a_sample</String></StringList></SoundList>
  </PropertySet>
  <PropertySet>
    <Name>UI_Music1_3</Name>
    <PlayerType>MixerChannel</PlayerType>
    <Parent>Track 4</Parent>
    <ChildName>UI_Music1_3.ogg clip</ChildName>
  </PropertySet>
  <PropertySet>
    <Name>UI_Music1_3.ogg clip</Name>
    <PlayerType>LoopBox</PlayerType>
    <ResourceLoopEnabled>true</ResourceLoopEnabled>
    <ResourceName>music\UI_Music1_3.ogg</ResourceName>
  </PropertySet>
  <PropertySet>
    <Name>Music Volume</Name>
    <PlayerType>Arrangement</PlayerType>
    <Parent>Events</Parent>
  </PropertySet>
</Project>
)xml";

  assets::AssetFS fs(dir.string(), "");
  REQUIRE(fs.ok());
  const auto table = games::rachel::cadiAudioEvents(fs);
  REQUIRE(table);
  const audio::EventDef* click = table->lookup("button_click");
  REQUIRE(click);
  CHECK(click->kind == audio::Kind::Oneshot);
  CHECK(click->group == audio::Group::Sfx);
  CHECK(click->files.at(0) == "button_click.ogg");
  const audio::EventDef* service = table->lookup("client_finish");
  REQUIRE(service);
  CHECK(service->kind == audio::Kind::Oneshot);
  CHECK(service->fileRes.at(0).primary == "cadi/audio/client_finish.ogg");
  const audio::EventDef* loop = table->lookup("Gyro_loop");
  REQUIRE(loop);
  CHECK(loop->kind == audio::Kind::Loop);
  const audio::EventDef* bed = table->lookup("bamboo_environment");
  REQUIRE(bed);
  CHECK(bed->kind == audio::Kind::MusicFile);
  CHECK(bed->loop);
  CHECK(bed->files.at(0) == "BambooIsland.ogg");
  CHECK(table->lookup("bamboo_environments")->files.at(0) == "BambooIsland.ogg");
  const audio::EventDef* menu = table->lookup("menu_music");
  REQUIRE(menu);
  CHECK(menu->kind == audio::Kind::MusicFile);
  CHECK(menu->files.size() == 1);
  CHECK(menu->files.at(0) == "UI_Music1_3.ogg");
  CHECK(table->lookup("stop_music")->stopGroup == audio::StopGroup::Music);
  CHECK(table->lookup("stop_sfx")->stopGroup == audio::StopGroup::Sfx);
  CHECK(table->lookup("stop_environments")->stopGroup == audio::StopGroup::Environments);
  CHECK(table->lookup("stop_Gyro_loop")->stopTarget >= 0);
  CHECK(table->lookup("Music Volume")->kind == audio::Kind::Volume);
  std::filesystem::remove_all(dir);
}

TEST_CASE("rachel CAD bank: symbol lookup and decode of one UI cue, one service cue and one music bed") {
  const std::filesystem::path real = std::filesystem::path(CHOCO_RACHEL_ASSETS).parent_path() / "RachelsRetreat11-18.CAD";
  if (!std::filesystem::is_regular_file(real)) return;
  const std::filesystem::path root = std::filesystem::path(CHOCO_TEST_OUT) / "rachel_cad_mount";
  std::filesystem::remove_all(root);
  std::filesystem::create_directories(root / "assets");
  std::error_code ec;
  std::filesystem::create_symlink(real, root / "RachelsRetreat11-18.CAD", ec);
  if (ec) return;

  assets::AssetFS fs((root / "assets").string(), "");
  REQUIRE(fs.ok());
  const auto click = fs.readFile("cadi/audio/button_click.ogg");
  const auto service = fs.readFile("cadi/audio/client_finish.ogg");
  const auto bed = fs.readFile("cadi/audio/BambooIsland.ogg");
  const auto menu = fs.readFile("cadi/audio/UI_Music1_3.ogg");
  REQUIRE(click);
  REQUIRE(service);
  REQUIRE(bed);
  REQUIRE(menu);
  REQUIRE(fs.readText("cadi/project.xml"));

  const auto table = games::rachel::cadiAudioEvents(fs);
  REQUIRE(table);
  CHECK(table->lookup("button_click")->kind == audio::Kind::Oneshot);
  CHECK(table->lookup("client_finish")->kind == audio::Kind::Oneshot);
  CHECK(table->lookup("client_place")->kind == audio::Kind::Oneshot);
  const audio::EventDef* music = table->lookup("menu_music");
  REQUIRE(music);
  CHECK(music->kind == audio::Kind::MusicFile);
  CHECK(music->files.at(0) == "UI_Music1_3.ogg");
  const audio::EventDef* env = table->lookup("bamboo_environment");
  REQUIRE(env);
  CHECK(env->kind == audio::Kind::MusicFile);
  CHECK(env->files.at(0) == "BambooIsland.ogg");
  CHECK(env->delayImmediate);
  CHECK(env->delayMinMs == 0);
  CHECK(env->delayMaxMs == 1000);
  CHECK(env->repeatsMin == 1);
  CHECK(env->repeatsMax == 1);
  CHECK(env->attackMs == 1001);
  CHECK(env->releaseMs == 1001);
  CHECK(env->exclusive);
  CHECK(env->volVary == 0.0f);
  CHECK(env->pitchVary == 0.0f);
  REQUIRE(env->branches.size() == 1);
  CHECK(env->branches.at(0) == "BambooIsland");
  const audio::EventDef* clickEv = table->lookup("button_click");
  REQUIRE(clickEv);
  CHECK(clickEv->delayImmediate);
  CHECK(clickEv->delayMinMs == 0);
  CHECK(clickEv->delayMaxMs == 1000);
  CHECK(clickEv->repeatsMin == 1);
  CHECK(clickEv->repeatsMax == 1);
  CHECK(clickEv->attackMs == -1);
  CHECK_FALSE(clickEv->exclusive);
  CHECK(clickEv->branches.empty());
  CHECK(table->lookup("tokyo_environment")->branches.at(0) == "TokyoRain");
  CHECK(table->lookup("tokyo_environment")->attackMs == 1001);
  CHECK(table->lookup("tokyo_environment")->exclusive);
  CHECK(music->delayMinMs == -1);
  CHECK(table->lookup("tokyo_environment")->files.at(0) == "TokyoRain.ogg");
  CHECK(table->lookup("newage_environment")->files.at(0) == "NewAgeContemp.ogg");
  CHECK(table->lookup("asian_environment")->files.at(0) == "mystic.ogg");
  CHECK(table->lookup("roman_environment")->files.at(0) == "RomanBath.ogg");
  CHECK(table->lookup("tokyo_mode_3") == nullptr);
  const audio::EventDef* mode1 = table->lookup("nirvana_mode_1");
  const audio::EventDef* mode2 = table->lookup("nirvana_mode_2");
  const audio::EventDef* mode7 = table->lookup("nirvana_mode_7");
  REQUIRE(mode1);
  REQUIRE(mode2);
  REQUIRE(mode7);
  CHECK(mode1->delayMinMs == -1);
  CHECK(mode1->branches.empty());
  CHECK(mode1->kind == audio::Kind::Music);
  CHECK(mode1->music.present);
  CHECK(mode1->files.size() == 1);
  CHECK(mode1->files.at(0) == "nirvana1.ogg");
  CHECK(mode1->music.layers == mode1->files);
  CHECK(mode2->files.at(0) == "nirvana2.ogg");
  CHECK(mode7->files.at(0) == "nirvana7.ogg");
  CHECK(mode2->files.at(0) != mode1->files.at(0));
  CHECK(table->lookup("tropical_mode_2")->files.at(0) == "tropical2.ogg");
  CHECK(table->lookup("indian_mode_3")->files.at(0) == "indian3.ogg");

  for (const assets::Bytes* bytes : {&*click, &*service}) {
    audio::DecodeError err = audio::DecodeError::None;
    const auto pcm = audio::decodeOgg(reinterpret_cast<const std::uint8_t*>(bytes->data()), bytes->size(), &err);
    REQUIRE(pcm);
    CHECK(pcm->frames() > 0);
    CHECK(err == audio::DecodeError::None);
  }
  auto stream = audio::OggStream::open(reinterpret_cast<const std::uint8_t*>(bed->data()), bed->size());
  REQUIRE(stream);
  CHECK(stream->totalFrames() > 0);
  int16_t frame[2] = {};
  CHECK(stream->read(frame, 1) == 1);
  std::filesystem::remove_all(root);
}

TEST_CASE("rachel spa: BUILD places a paid station from the purse") {
  const char* xml =
      "<configs><globals><platform build_time=\"2\" build_cost=\"500\"/>"
      "<stations>"
      "<station id=\"E2\" build_time=\"3\" build_cost=\"2900\" client_time=\"22\" intake_manna=\"12\"/>"
      "<station id=\"R3\" build_time=\"12\" build_cost=\"2400\" client_time=\"22\" intake_manna=\"24\"/>"
      "</stations></globals><locations>"
      "<location id=\"location01\" type=\"Tokyo Rain\">"
      "<build_station_quote energy=\"3\" relax=\"3\" beauty=\"2\"/>"
      "<zones file=\"configs/zone01.zxm\"/>"
      "<start_stations><station type=\"R3\" cell=\"2\"/></start_stations>"
      "<start_platforms cells=\"\"/>"
      "<manna value=\"4000\"/>"
      "<levels><level id=\"level00\"><day_time value=\"60\"/>"
      "<blocks_interface><platforms count=\"5\"/></blocks_interface>"
      "<clients><client arrive_time=\"1\" station=\"Energy\"><correct_station value=\"20\"/></client></clients>"
      "<goals><client_nirvana value=\"1\"/><karma value=\"100\"/></goals>"
      "</level></levels></location></locations></configs>";

  const games::rachel::SpaLevelPlan plan = games::rachel::readSpaLevel(xml, "location01", "level00");
  REQUIRE(plan.found);
  CHECK(plan.stations.size() == 1);
  CHECK(plan.autoPlaceStations == false);
  CHECK(plan.platformBuildCost == 500);
  CHECK(plan.quoteEnergy == 3);

  std::vector<std::string> lines;
  auto has = [&](const char* needle) {
    for (const std::string& line : lines)
      if (line.find(needle) != std::string::npos) return true;
    return false;
  };
  games::rachel::SpaSim sim(plan, [&](const std::string& line) { lines.push_back(line); });
  sim.registerPlatformCell(0, 10, 10);
  sim.registerPlatformCell(2, 50, 10);
  sim.placeStation("R3", 50, 10);
  sim.start();
  sim.selectBuildStation("E2");
  CHECK(sim.press(10, 10));  // no platform yet
  CHECK(has("build refused no_platform"));
  sim.selectBuildPlatform();
  CHECK(sim.press(10, 10));
  sim.tick(2.1);
  CHECK(has("build complete platform"));
  sim.selectBuildStation("E2");
  CHECK(sim.press(50, 10));  // occupied by R3
  CHECK(has("build refused occupied"));
  CHECK(sim.press(10, 10));
  CHECK(sim.purse() == 600);
  sim.tick(3.1);
  CHECK(has("build complete station E2"));
  lines.clear();
  sim.selectBuildStation("E2");
  CHECK(has("build refused sold_out"));
}

TEST_CASE("rachel spa: multiseat, wear/fix, furniture, retreat persistence") {
  const char* xml =
      "<configs><globals><chair_bonus bonus0=\"5\" bonus1=\"15\" bonus2=\"25\"/>"
      "<stations>"
      "<station id=\"R1\" client_time=\"2\" intake_manna=\"10\" max_seats=\"3\" seat_cost=\"100\" "
      "fix_cost=\"50\" fix_time=\"1\" clean_cost=\"20\" time_clean=\"1\">"
      "<life><clean value=\"1\"/><fix value=\"2\"/><demolish value=\"9\"/></life>"
      "</station>"
      "</stations>"
      "<clients><housewife start_nirvana=\"9\" wait_in_chair1=\"10\">"
      "<tips><positive chair0=\"1\" table0=\"1\"/></tips></housewife></clients>"
      "</globals><locations>"
      "<location id=\"location00\" type=\"Bamboo Island\">"
      "<zones file=\"configs/zone00.zxm\"/>"
      "<start_stations><station type=\"R1\" cell=\"1\" start_seats=\"1\"/></start_stations>"
      "<furnitures><furniture id=\"fu0\" name=\"small chair\" cost=\"100\"/></furnitures>"
      "<manna value=\"1000\"/>"
      "<levels><level id=\"level00\"><day_time value=\"60\"/>"
      "<clients>"
      "<client arrive_time=\"0\" type=\"housewife\" station=\"R1\" start_nirvana=\"9\">"
      "<correct_station value=\"20\"/></client>"
      "<client arrive_time=\"0\" type=\"housewife\" station=\"R1\" start_nirvana=\"9\">"
      "<correct_station value=\"20\"/></client>"
      "</clients>"
      "<goals><client_nirvana value=\"1\"/><karma value=\"10\"/></goals>"
      "</level></levels></location></locations></configs>";

  games::rachel::SpaLevelPlan plan = games::rachel::readSpaLevel(xml, "location00", "level00");
  REQUIRE(plan.found);
  REQUIRE(plan.stations.size() >= 1);
  CHECK(plan.stations[0].maxSeats == 3);
  CHECK(plan.stations[0].seats == 1);
  CHECK(plan.stations[0].lifeFix == 2);
  CHECK(plan.furnitures.size() == 1);
  CHECK(plan.chairBonus[0] == 5);
  plan.waiting = {{10, 10}, {40, 10}};
  plan.meterFull = 10;
  plan.nirvanaGood = 1;

  std::vector<std::string> lines;
  auto has = [&](const char* needle) {
    for (const std::string& line : lines)
      if (line.find(needle) != std::string::npos) return true;
    return false;
  };
  games::rachel::SpaSim sim(plan, [&](const std::string& line) { lines.push_back(line); });
  sim.registerPlatformCell(1, 100, 100);
  sim.placeStation("R1", 100, 100);
  sim.markDayStart();
  sim.start();
  sim.buyFurnitureChair("fu0", "0");
  CHECK(sim.purse() == 900);
  CHECK(has("furniture chair id=fu0 tier=0"));
  CHECK(sim.press(100, 100));
  CHECK(has("focus station R1"));
  sim.buySeat("place1");
  CHECK(sim.purse() == 800);
  CHECK(has("seat buy R1"));
  sim.tick(0.05);
  CHECK(sim.press(10, 10));
  CHECK(sim.press(100, 100));
  CHECK(sim.press(40, 10));
  CHECK(sim.press(100, 100));  // second seat, not busy
  CHECK(has("assign client 1 -> R1"));
  CHECK(has("full station R1 seats=2"));
  sim.tick(2.1);  // both finish → wear 2 → dirty then broken
  CHECK(has("dirty station R1"));
  CHECK(has("broken station R1"));
  games::rachel::RetreatState mid = sim.captureRetreatState("location00");
  REQUIRE(!mid.stations.empty());
  mid.stations[0].broken = true;
  mid.stations[0].wear = 2;
  mid.purse = sim.purse();
  const std::string blob = games::rachel::writeRetreatState(mid);
  const auto parsed = games::rachel::readRetreatState(blob);
  REQUIRE(parsed);
  CHECK(parsed->stations[0].broken);
  CHECK(parsed->purse == mid.purse);

  // Same-day seat/furniture undo on retry.
  lines.clear();
  sim.tick(100);
  if (sim.end() == games::rachel::SpaEnd::None) sim.finish();
  REQUIRE(sim.end() != games::rachel::SpaEnd::None);
  sim.retry();
  CHECK(sim.purse() == 1000);
  CHECK(sim.chairTier() == -1);

  // Fresh sim proves broken refuse + fix.
  games::rachel::SpaLevelPlan plan2 = plan;
  lines.clear();
  games::rachel::SpaSim sim2(plan2, [&](const std::string& line) { lines.push_back(line); });
  sim2.registerPlatformCell(1, 100, 100);
  sim2.placeStation("R1", 100, 100);
  mid.location = "location00";
  mid.stations[0].seats = 2;
  mid.stations[0].broken = true;
  mid.chairTier = 0;
  mid.purse = 500;
  sim2.applyRetreatState(mid);
  sim2.markDayStart();
  sim2.start();
  sim2.tick(0.05);
  CHECK(sim2.press(10, 10));
  CHECK(sim2.press(100, 100));
  CHECK(has("broken R1 rejected"));
  sim2.press(100, 100);
  sim2.fixFocusedStation();
  CHECK(has("fix station R1"));
  CHECK(has("fix complete R1"));
  CHECK(sim2.purse() == 450);
  lines.clear();
  CHECK(sim2.press(10, 10));
  CHECK(sim2.press(100, 100));
  CHECK(has("assign client 0 -> R1"));
}

TEST_CASE("rachel spa: multi-wish wait refreshes patience each period") {
  // sn=7 needs three services; correct_station=8 would expire under arrive+patience after the first.
  const char* xml =
      "<configs><globals><nirvana_points good=\"1\"/>"
      "<stations><station id=\"R4\" client_time=\"2\" intake_manna=\"10\"/></stations>"
      "<clients><housewife start_nirvana=\"7\" wait_next_wish1=\"0\" wait_next_wish2=\"0\"/></clients>"
      "</globals><locations>"
      "<location id=\"location00\" type=\"Bamboo Island\">"
      "<zones file=\"configs/zone00.zxm\"/>"
      "<start_stations><station type=\"R4\" cell=\"5\"/></start_stations>"
      "<levels><level id=\"level00\"><day_time value=\"60\"/>"
      "<clients><client arrive_time=\"0\" type=\"housewife\" station=\"R4\" start_nirvana=\"7\">"
      "<correct_station value=\"8\"/></client></clients>"
      "<goals><client_nirvana value=\"1\"/><karma value=\"1\"/></goals>"
      "</level></levels></location></locations></configs>";
  games::rachel::SpaLevelPlan plan = games::rachel::readSpaLevel(xml, "location00", "level00");
  REQUIRE(plan.found);
  plan.waiting = {{10, 10}};
  plan.meterFull = 10;
  plan.nirvanaGood = 1;
  plan.gongDelay = 1;
  std::vector<std::string> lines;
  auto has = [&](const char* needle) {
    for (const std::string& line : lines)
      if (line.find(needle) != std::string::npos) return true;
    return false;
  };
  games::rachel::SpaSim sim(std::move(plan), [&](const std::string& line) { lines.push_back(line); });
  sim.placeStation("R4", 100, 100);
  sim.start();
  sim.tick(0.05);
  for (int n = 0; n < 3; ++n) {
    CHECK(sim.press(10, 10));
    CHECK(sim.press(100, 100));
    sim.tick(2.2);
  }
  CHECK(has("ready client 0"));
  CHECK(!has("leave client 0 unserved"));
  sim.tick(1.2);
  CHECK(has("depart client 0"));
  CHECK(sim.nirvana() == 1);
}

TEST_CASE("rachel spa: later levels place the stations their wishes name") {
  const char* xml =
      "<configs><globals><stations>"
      "<station id=\"R1\" client_time=\"20\" intake_manna=\"18\"/>"
      "<station id=\"R2\" client_time=\"10\" intake_manna=\"18\"/>"
      "<station id=\"R3\" client_time=\"22\" intake_manna=\"24\"/>"
      "<station id=\"R4\" client_time=\"10\" intake_manna=\"12\"/>"
      "<station id=\"R5\" client_time=\"22\" intake_manna=\"12\"/>"
      "<station id=\"E1\" client_time=\"20\" intake_manna=\"12\"/>"
      "<station id=\"E2\" client_time=\"22\" intake_manna=\"12\"/>"
      "<station id=\"E3\" client_time=\"10\" intake_manna=\"18\"/>"
      "</stations></globals><locations>"
      "<location id=\"location00\" type=\"Bamboo Island\">"
      "<zones file=\"configs/zone00.zxm\"/>"
      "<start_stations><station type=\"R2\" cell=\"0\"/><station type=\"R4\" cell=\"5\"/>"
      "<station type=\"R1\" cell=\"1\"/></start_stations>"
      "<levels>"
      "<level id=\"level00\"><day_time value=\"55\"/>"
      "<clients><client arrive_time=\"2\" station=\"R4\"><correct_station value=\"20\"/></client></clients>"
      "<goals><client_nirvana value=\"3\"/><karma value=\"350\"/></goals></level>"
      "<level id=\"level09\"><day_time value=\"200\"/>"
      "<clients>"
      "<client arrive_time=\"3\" type_queue=\"Relax\" station=\"R1, Energy\"><correct_station value=\"20\"/></client>"
      "<client arrive_time=\"5\" type_queue=\"Energy\" station=\"R5, Energy\"><correct_station value=\"20\"/></client>"
      "</clients>"
      "<goals><client_nirvana value=\"13\"/><karma value=\"5000\"/></goals></level>"
      "</levels></location></locations></configs>";

  const games::rachel::SpaLevelPlan first = games::rachel::readSpaLevel(xml, "location00", "level00");
  REQUIRE(first.stations.size() == 3);
  CHECK(first.stations[0].type == "R2");
  CHECK(first.stations[1].type == "R4");
  CHECK(first.stations[2].type == "R1");
  REQUIRE(first.clients.size() == 1);
  CHECK(first.clients[0].categories.empty());

  const games::rachel::SpaLevelPlan last = games::rachel::readSpaLevel(xml, "location00", "level09");
  REQUIRE(last.stations.size() == 6);
  CHECK(last.stations[3].type == "R5");
  CHECK(last.stations[3].cell == 2);
  CHECK(last.stations[4].type == "E3");
  CHECK(last.stations[4].cell == 3);
  CHECK(last.stations[4].clientTime == 10);
  CHECK(last.stations[4].intakeManna == 18);
  CHECK(last.stations[5].type == "R3");
  CHECK(last.stations[5].cell == 4);
  CHECK(last.stations[5].intakeManna == 24);
  REQUIRE(last.clients.size() == 2);
  CHECK(last.clients[0].accepts.size() == 1);
  CHECK(last.clients[0].accepts[0] == "R1");
  REQUIRE(last.clients[0].categories.size() == 2);
  CHECK(last.clients[0].categories[0] == "Energy");
  CHECK(last.clients[0].categories[1] == "Relax");
  CHECK(last.clients[1].accepts[0] == "R5");
  CHECK(last.clients[1].categories.size() == 1);
  CHECK(last.clients[1].categories[0] == "Energy");

  games::rachel::SpaLevelPlan plan;
  plan.goals.clients = 1;
  plan.goals.karma = 100;
  plan.daySeconds = 40;
  plan.clients.push_back({0, 30, {"R1"}, {"Energy"}});
  plan.stations.push_back({"E2", 3, 10, 12});
  plan.stations.push_back({"R4", 5, 10, 12});
  plan.waiting = {{10, 10}};
  std::vector<std::string> lines;
  games::rachel::SpaSim sim(plan, [&](const std::string& line) { lines.push_back(line); });
  sim.placeStation("E2", 100, 100);
  sim.placeStation("R4", 400, 100);
  sim.start();
  sim.tick(0.05);
  CHECK(sim.press(10, 10));
  CHECK(sim.press(400, 100));
  CHECK(sim.press(100, 100));
  bool mismatched = false, assigned = false;
  for (const std::string& line : lines) {
    mismatched = mismatched || line.find("mismatch R4") != std::string::npos;
    assigned = assigned || line.find("assign client 0 -> E2") != std::string::npos;
  }
  CHECK(mismatched);
  CHECK(assigned);
}

TEST_CASE("rachel cadi project: a mode window layers every stem it covers and the next window switches") {
  const std::filesystem::path dir = std::filesystem::path(CHOCO_TEST_OUT) / "rachel_cadi_modes";
  std::filesystem::remove_all(dir);
  std::filesystem::create_directories(dir / "cadi" / "audio");
  for (const char* name : {"stem_a.ogg", "stem_b.ogg", "stem_c.ogg"})
    std::ofstream(dir / "cadi" / "audio" / name) << "x";
  std::ofstream(dir / "cadi" / "project.xml") << R"xml(<?xml version="1.0" ?>
<Project>
  <PropertySet>
    <Name>nirvana_mode_1</Name>
    <PlayerType>ArrangementClip</PlayerType>
    <ResourceName>Arr</ResourceName>
    <TimeLineStartPosition>0</TimeLineStartPosition>
    <TimeLineEndPosition>1000</TimeLineEndPosition>
    <TimeLineLoopEnabled>true</TimeLineLoopEnabled>
    <MasterModeFadeTime>900</MasterModeFadeTime>
    <SourceModeFadeTime>800</SourceModeFadeTime>
  </PropertySet>
  <PropertySet>
    <Name>nirvana_mode_2</Name>
    <PlayerType>ArrangementClip</PlayerType>
    <ResourceName>Arr</ResourceName>
    <TimeLineStartPosition>1000</TimeLineStartPosition>
    <TimeLineEndPosition>2000</TimeLineEndPosition>
    <TimeLineLoopEnabled>true</TimeLineLoopEnabled>
  </PropertySet>
  <PropertySet>
    <Name>Arr</Name>
    <PlayerType>Arrangement</PlayerType>
    <SoundList><StringList><String>TrackA</String><String>TrackB</String><String>TrackC</String></StringList></SoundList>
  </PropertySet>
  <PropertySet>
    <Name>TrackA</Name>
    <PlayerType>MixerChannel</PlayerType>
    <ChildName>stem_a.wav clip</ChildName>
  </PropertySet>
  <PropertySet>
    <Name>stem_a.wav clip</Name>
    <PlayerType>LoopBox</PlayerType>
    <TimeLineStartPosition>0</TimeLineStartPosition>
    <TimeLineEndPosition>1000</TimeLineEndPosition>
    <ResourceLoopEnabled>true</ResourceLoopEnabled>
    <ResourceName>music\stem_a.ogg</ResourceName>
  </PropertySet>
  <PropertySet>
    <Name>TrackB</Name>
    <PlayerType>MixerChannel</PlayerType>
    <ChildName>stem_b.wav clip</ChildName>
  </PropertySet>
  <PropertySet>
    <Name>stem_b.wav clip</Name>
    <PlayerType>LoopBox</PlayerType>
    <TimeLineStartPosition>0</TimeLineStartPosition>
    <TimeLineEndPosition>1000</TimeLineEndPosition>
    <ResourceLoopEnabled>true</ResourceLoopEnabled>
    <ResourceName>music\stem_b.ogg</ResourceName>
  </PropertySet>
  <PropertySet>
    <Name>TrackC</Name>
    <PlayerType>MixerChannel</PlayerType>
    <ChildName>stem_c.wav clip</ChildName>
  </PropertySet>
  <PropertySet>
    <Name>stem_c.wav clip</Name>
    <PlayerType>LoopBox</PlayerType>
    <TimeLineStartPosition>1000</TimeLineStartPosition>
    <TimeLineEndPosition>2000</TimeLineEndPosition>
    <ResourceLoopEnabled>true</ResourceLoopEnabled>
    <ResourceName>music\stem_c.ogg</ResourceName>
  </PropertySet>
</Project>
)xml";

  assets::AssetFS fs(dir.string(), "");
  REQUIRE(fs.ok());
  const auto table = games::rachel::cadiAudioEvents(fs);
  REQUIRE(table);
  const audio::EventDef* first = table->lookup("nirvana_mode_1");
  const audio::EventDef* second = table->lookup("nirvana_mode_2");
  REQUIRE(first);
  REQUIRE(second);
  CHECK(first->kind == audio::Kind::Music);
  CHECK(first->music.present);
  CHECK(first->music.loop);
  REQUIRE(first->files.size() == 2);
  CHECK(first->files.at(0) == "stem_a.ogg");
  CHECK(first->files.at(1) == "stem_b.ogg");
  CHECK(first->music.layers == first->files);
  CHECK(first->fadeMs == 900);
  CHECK(first->srcFadeMs == 800);
  REQUIRE(second->files.size() == 1);
  CHECK(second->files.at(0) == "stem_c.ogg");
  CHECK(second->files.at(0) != first->files.at(0));
  std::filesystem::remove_all(dir);
}

TEST_CASE("rachel spa: nirvana count crosses music_range and posts the next mode") {
  const char* xml =
      "<configs><globals>"
      "<music music_range_1=\"10\" music_range_2=\"40\"/>"
      "<stations><station id=\"R4\" client_time=\"10\" intake_manna=\"12\"/></stations>"
      "</globals><locations>"
      "<location id=\"location00\" type=\"Bamboo Island\">"
      "<levels><level id=\"level00\"><day_time value=\"55\"/>"
      "<goals><client_nirvana value=\"3\"/><karma value=\"350\"/></goals>"
      "</level></levels></location>"
      "<location id=\"location01\" type=\"Tokyo Rain\">"
      "<levels><level id=\"level00\"><day_time value=\"55\"/>"
      "<goals><client_nirvana value=\"3\"/><karma value=\"1\"/></goals>"
      "</level></levels></location>"
      "</locations></configs>";
  const games::rachel::SpaLevelPlan bamboo = games::rachel::readSpaLevel(xml, "location00", "level00");
  CHECK(bamboo.musicFamily == "nirvana");
  CHECK(bamboo.musicRange1 == 10);
  CHECK(bamboo.musicRange2 == 40);
  CHECK(games::rachel::readSpaLevel(xml, "location01", "level00").musicFamily == "tokyo");

  games::rachel::SpaLevelPlan plan;
  plan.goals.clients = 3;
  plan.goals.karma = 100000;
  plan.daySeconds = 100;
  plan.musicFamily = "nirvana";
  plan.musicRange1 = 25;
  plan.musicRange2 = 50;
  plan.clients.push_back({0, 20, {"R4"}, {}});
  plan.clients.push_back({0, 20, {"R4"}, {}});
  plan.stations.push_back({"R4", 5, 1, 10});
  plan.waiting = {{10, 10}, {40, 10}};
  armOneServiceLoop(plan);

  std::vector<std::string> lines, cues;
  games::rachel::SpaSim sim(
      plan, [&](const std::string& line) { lines.push_back(line); },
      [&](const std::string& name) { cues.push_back(name); });
  sim.placeStation("R4", 100, 100);
  sim.start();
  sim.syncMusic();
  sim.tick(0.05);
  CHECK(sim.press(10, 10));
  CHECK(sim.press(100, 100));
  sim.tick(1);
  CHECK(sim.nirvana() == 1);
  sim.press(40, 10);
  sim.press(100, 100);
  sim.tick(1);
  CHECK(sim.nirvana() == 2);
  CHECK(sim.end() == games::rachel::SpaEnd::None);
  REQUIRE(cues.size() >= 3);
  CHECK(cues[0] == "nirvana_mode_1");
  CHECK(std::find(cues.begin(), cues.end(), "nirvana_mode_2") != cues.end());
  CHECK(std::find(cues.begin(), cues.end(), "nirvana_mode_3") != cues.end());
  int ranges = 0;
  for (const std::string& line : lines) ranges += line.find("[rachel] music_range ") == 0;
  CHECK(ranges == 3);
  const std::size_t posted = cues.size();
  sim.syncMusic();
  CHECK(cues.size() == posted);
}

TEST_CASE("rachel spa: Tokyo keeps tokyo_mode during spa; Nirvana Room posts nirvana_mode then restores") {
  games::rachel::SpaLevelPlan plan;
  plan.goals.clients = 3;
  plan.goals.karma = 100000;
  plan.daySeconds = 100;
  plan.musicFamily = "tokyo";
  plan.musicRange1 = 25;
  plan.musicRange2 = 50;
  plan.nirvanaMusicMedium = 10;
  plan.nirvanaMusicLong = 20;
  plan.effectNirvanaBonus = 100;
  for (int i = 0; i < 3; ++i) plan.clients.push_back({0, 20, {"R4"}, {}});
  plan.stations.push_back({"R4", 5, 1, 10});
  plan.waiting = {{10, 10}, {40, 10}, {70, 10}};
  for (int i = 0; i < 10; ++i) plan.nirvanaSeats.push_back({});
  armOneServiceLoop(plan);

  script::Rng rng(1);
  std::vector<std::string> lines, cues;
  games::rachel::SpaSim sim(
      plan, [&](const std::string& line) { lines.push_back(line); },
      [&](const std::string& name) { cues.push_back(name); }, {}, {}, &rng);
  sim.placeStation("R4", 100, 100);
  sim.start();
  sim.syncMusic();
  CHECK(std::find(cues.begin(), cues.end(), "tokyo_mode_1") != cues.end());
  CHECK(std::find(cues.begin(), cues.end(), "nirvana_mode_1") == cues.end());

  const float spots[3] = {10, 40, 70};
  for (float spot : spots) {
    sim.tick(0.05);
    CHECK(sim.press(spot, 10));
    CHECK(sim.press(100, 100));
    sim.tick(1);
  }
  CHECK(sim.nirvana() == 3);
  // Occupancy advanced (seed 1 → 2,5,7) but the spa bed stayed on the Tokyo family.
  bool step7 = false;
  for (const std::string& line : lines)
    step7 = step7 || line.find("[rachel] nirvana_room step=7/7") != std::string::npos;
  CHECK(step7);
  CHECK(std::find(cues.begin(), cues.end(), "tokyo_mode_2") != cues.end());
  CHECK(std::find(cues.begin(), cues.end(), "tokyo_mode_3") != cues.end());
  CHECK(std::find(cues.begin(), cues.end(), "nirvana_mode_5") == cues.end());
  CHECK(std::find(cues.begin(), cues.end(), "nirvana_mode_7") == cues.end());

  sim.onToNirvanaRoom();
  CHECK(std::find(cues.begin(), cues.end(), "nirvana_mode_7") != cues.end());
  bool roomMusic = false;
  for (const std::string& line : lines)
    roomMusic = roomMusic || line.find("[rachel] nirvana_room music nirvana_mode_7") != std::string::npos;
  CHECK(roomMusic);

  sim.onExitFromNirvana();
  CHECK(std::find(cues.begin(), cues.end(), "tokyo_mode_3") != cues.end());
  bool restored = false;
  for (const std::string& line : lines)
    restored = restored || line.find("[rachel] music_restore tokyo_mode_3") != std::string::npos;
  CHECK(restored);
}

TEST_CASE("rachel spa: incorrect station, not_type, trauma and drinks change patience and karma") {
  const char* xml =
      "<configs><globals>"
      "<stations>"
      "<station id=\"R4\" client_time=\"10\" intake_manna=\"12\"/>"
      "<station id=\"R1\" client_time=\"10\" intake_manna=\"18\"/>"
      "<station id=\"E1\" client_time=\"10\" intake_manna=\"12\"/>"
      "</stations>"
      "<clients>"
      "<housewife wait_trauma=\"20\" wait_hard_trauma=\"13\" drink1=\"20\">"
      "<tips><negative not_station=\"-1\" not_type_station=\"-3\" small_trauma=\"-1\" big_trauma=\"-2\"/>"
      "<positive water=\"6\"/></tips></housewife>"
      "</clients>"
      "<drink_bonus bonus0=\"30\"/>"
      "</globals><locations><location id=\"location00\">"
      "<start_stations><station type=\"R4\" cell=\"5\"/><station type=\"R1\" cell=\"1\"/>"
      "<station type=\"E1\" cell=\"2\"/></start_stations>"
      "<levels><level id=\"level00\"><day_time value=\"80\"/>"
      "<clients>"
      "<client type=\"housewife\" arrive_time=\"0\" station=\"R4\">"
      "<correct_station value=\"20\"/><incorrect_station value=\"50\"/><not_type value=\"100\"/>"
      "</client>"
      "<client type=\"housewife\" arrive_time=\"0\" station=\"R4, Drink\">"
      "<easy_trauma first=\"50\" second=\"40\" third=\"30\"/>"
      "<correct_station value=\"20\"/><incorrect_station value=\"50\"/><not_type value=\"100\"/>"
      "</client>"
      "<client type=\"housewife\" arrive_time=\"0\" station=\"R4\">"
      "<hard_trauma first=\"40\" second=\"0\" third=\"0\"/>"
      "<correct_station value=\"20\"/><incorrect_station value=\"50\"/><not_type value=\"100\"/>"
      "</client>"
      "</clients>"
      "<goals><client_nirvana value=\"3\"/><karma value=\"10\"/></goals>"
      "</level></levels></location></locations></configs>";

  const games::rachel::SpaLevelPlan plan = games::rachel::readSpaLevel(xml, "location00", "level00");
  REQUIRE(plan.clients.size() == 3);
  CHECK(plan.clients[0].incorrectStation == doctest::Approx(50));
  CHECK(plan.clients[0].notType == doctest::Approx(100));
  CHECK(plan.clients[0].notStationKarma == -1);
  CHECK(plan.clients[0].notTypeKarma == -3);
  CHECK_FALSE(plan.clients[0].wantsDrink);
  CHECK(plan.clients[1].wantsDrink);
  CHECK(plan.clients[1].drinkTip == 6);
  CHECK(plan.clients[1].drinkBonusPct == 30);
  CHECK(plan.clients[1].drinkExtra == doctest::Approx(20));
  CHECK(plan.clients[1].easyTrauma[0] == 50);
  CHECK(plan.clients[1].smallTraumaKarma == -1);
  CHECK(plan.clients[1].waitTrauma == doctest::Approx(20));
  CHECK(plan.clients[2].hardTrauma[0] == 40);
  CHECK(plan.clients[2].bigTraumaKarma == -2);
  CHECK(plan.clients[2].waitHardTrauma == doctest::Approx(13));

  auto run = [&](games::rachel::SpaLevelPlan p) {
    p.waiting = {{10, 10}};
    armOneServiceLoop(p);
    auto lines = std::make_shared<std::vector<std::string>>();
    games::rachel::SpaSim sim(std::move(p), [lines](const std::string& line) { lines->push_back(line); });
    sim.placeStation("R4", 100, 100);
    sim.placeStation("R1", 200, 100);
    sim.placeStation("E1", 300, 100);
    sim.start();
    sim.tick(0.05);
    return std::pair{std::move(sim), lines};
  };

  {
    games::rachel::SpaLevelPlan one = plan;
    one.clients.resize(1);
    one.goals.clients = 1;
    auto [sim, held] = run(one);
    const std::vector<std::string>& lines = *held;
    CHECK(sim.press(10, 10));
    CHECK(sim.press(200, 100));  // R1 is Relax, not the R4 they asked for
    CHECK(sim.karma() == -1);
    bool penalty = false, assigned = false;
    for (const std::string& line : lines) {
      penalty = penalty || line.find("[rachel] incorrect_station client 0 station R1 value=50 karma -1 patience 20 -> 10") != std::string::npos;
      assigned = assigned || line.find("assign client 0 -> R1") != std::string::npos;
    }
    CHECK(penalty);
    CHECK_FALSE(assigned);
    CHECK(sim.press(100, 100));
    sim.tick(10);
    CHECK(sim.karma() == 119);
    CHECK(sim.nirvana() == 1);
  }

  {
    games::rachel::SpaLevelPlan one = plan;
    one.clients = {plan.clients[0]};
    one.goals.clients = 1;
    auto [sim, held] = run(one);
    const std::vector<std::string>& lines = *held;
    CHECK(sim.press(10, 10));
    CHECK(sim.press(300, 100));  // Energy is the wrong family
    CHECK(sim.karma() == -3);
    bool penalty = false, left = false;
    for (const std::string& line : lines) {
      penalty = penalty || line.find("[rachel] not_type client 0 station E1 value=100 karma -3 patience 20 -> 0") != std::string::npos;
      left = left || line.find("[rachel] leave client 0 unserved") != std::string::npos;
    }
    CHECK(penalty);
    CHECK(left);
    CHECK(sim.nirvana() == 0);
  }

  {
    games::rachel::SpaLevelPlan one = plan;
    one.clients = {plan.clients[1]};
    one.goals.clients = 1;
    one.goals.karma = 1;
    one.drinkCost[0] = 0;
    one.purse = 1000;
    auto [sim, held] = run(one);
    const std::vector<std::string>& lines = *held;
    bool trauma = false, drinks = false;
    for (const std::string& line : lines) {
      trauma = trauma || line.find("[rachel] trauma client 0 easy=50 hard=0 patience 20 -> 10 karma -1") != std::string::npos;
      drinks = drinks || line.find("[rachel] drinks ") != std::string::npos;
    }
    CHECK(trauma);
    CHECK(sim.karma() == -1);
    // R6: buy water, wait for build, order drink, then seat — bonuses come from the served drink.
    sim.onDrinkDown("water_device");
    sim.tick(2.5);
    CHECK(sim.press(10, 10));  // selects and calls trauma help
    sim.tick(5.1);             // time_when_trauma resolve
    CHECK(sim.press(10, 10));  // re-select after help
    sim.onClickDrinkDevice(games::rachel::DrinkKind::Water);
    CHECK(sim.press(100, 100));
    bool service = false, order = false;
    for (const std::string& line : lines) {
      order = order || line.find("[rachel] drink order client 0 water") != std::string::npos;
      drinks = drinks || line.find("[rachel] drinks client 0 water +6 bonus30 service +20s karma +42") != std::string::npos;
      service = service || line.find("[rachel] assign client 0 -> R4 service=30s") != std::string::npos;
    }
    CHECK(order);
    CHECK(drinks);
    CHECK(service);
    sim.tick(30);
    CHECK(sim.karma() == 161);  // -1 trauma, then 120 + 6 + 30% of 120
    CHECK(sim.nirvana() == 1);
  }

  {
    games::rachel::SpaLevelPlan one = plan;
    one.clients = {plan.clients[2]};
    auto [sim, held] = run(one);
    const std::vector<std::string>& lines = *held;
    bool trauma = false;
    for (const std::string& line : lines)
      trauma = trauma || line.find("[rachel] trauma client 0 easy=0 hard=40 patience 20 -> 7.8 karma -2") != std::string::npos;
    CHECK(trauma);
    CHECK(sim.karma() == -2);
  }
}

TEST_CASE("rachel spa: R6 juice tea trauma assist and timeout") {
  auto make = [](const char* clientsXml) {
    const std::string full =
        std::string("<configs><globals>"
                    "<stations><station id=\"R4\" client_time=\"10\" intake_manna=\"12\"/></stations>"
                    "<drinks><water cost=\"0\"/><juice cost=\"0\"/><tea cost=\"0\"/></drinks>"
                    "<drink_bonus bonus0=\"30\" bonus1=\"50\" bonus2=\"75\"/>"
                    "<rachel time_when_help=\"2\" time_when_trauma=\"2\"/>"
                    "<clients>"
                    "<housewife wait_trauma=\"20\" wait_hard_trauma=\"20\" wait_fail=\"5\" drink1=\"20\" drink2=\"25\" "
                    "drink3=\"35\">"
                    "<tips><negative small_trauma=\"-1\" big_trauma=\"-2\"/>"
                    "<positive water=\"6\" juice=\"9\" tea=\"18\"/></tips></housewife>"
                    "</clients>"
                    "<assistant assistant_cost=\"0\" salary=\"0\" time_salary=\"60\"/>"
                    "</globals><locations><location id=\"location00\">"
                    "<manna value=\"1000\"/>"
                    "<assistants start_count=\"0\" max_count=\"2\"/>"
                    "<start_stations><station type=\"R4\" cell=\"5\"/></start_stations>"
                    "<levels><level id=\"level00\"><day_time value=\"120\"/>"
                    "<assistant max_count=\"2\" allow_employ=\"1\"/>"
                    "<drinks max_simultaneous=\"2\" max_in_level=\"10\"/>") +
        clientsXml +
        "<goals><client_nirvana value=\"1\"/><karma value=\"1\"/></goals>"
        "</level></levels></location></locations></configs>";
    games::rachel::SpaLevelPlan plan = games::rachel::readSpaLevel(full, "location00", "level00");
    plan.waiting = {{10, 10}};
    return plan;
  };

  // Juice + tea order with distinct bonuses on seat.
  {
    games::rachel::SpaLevelPlan plan = make(
        "<clients><client type=\"housewife\" arrive_time=\"0\" station=\"R4, Drink\">"
        "<correct_station value=\"60\"/></client></clients>");
    CHECK(plan.drinkBonus[1] == 50);
    CHECK(plan.clients[0].drinkTipJuice == 9);
    CHECK(plan.clients[0].drinkTipTea == 18);
    // Keep meter below Ready so the client returns for a second drink order.
    armOneServiceLoop(plan, 4);
    plan.gongDelay = 15;
    std::vector<std::string> lines;
    games::rachel::SpaSim sim(std::move(plan), [&](const std::string& line) { lines.push_back(line); });
    sim.placeStation("R4", 100, 100);
    sim.start();
    sim.tick(0.05);
    sim.onDrinkDown("juice_device");
    sim.tick(2.5);
    sim.onClickDrinkDevice(games::rachel::DrinkKind::Juice);
    sim.tick(2.1);
    CHECK(sim.press(10, 10));
    sim.onClickDrinkDevice(games::rachel::DrinkKind::Juice);
    CHECK(sim.press(100, 100));
    bool juice = false, juiceBonus = false;
    for (const std::string& line : lines) {
      juice = juice || line.find("[rachel] drink order client 0 juice") != std::string::npos;
      juiceBonus = juiceBonus || line.find("[rachel] drinks client 0 juice +9 bonus50") != std::string::npos;
    }
    CHECK(juice);
    CHECK(juiceBonus);
    sim.tick(40);
    sim.onDrinkDown("tea_device");
    sim.tick(2.5);
    sim.onClickDrinkDevice(games::rachel::DrinkKind::Tea);
    sim.tick(3.1);
    CHECK(sim.press(10, 10));
    sim.onClickDrinkDevice(games::rachel::DrinkKind::Tea);
    bool tea = false;
    for (const std::string& line : lines)
      tea = tea || line.find("[rachel] drink order client 0 tea") != std::string::npos;
    CHECK(tea);
    const games::rachel::SpaSnapshot snap = sim.capture("location00", "level00");
    CHECK(snap.version == 3);
    CHECK(snap.drinkOwned[1] == 1);
    CHECK(snap.drinkOwned[2] == 1);
    const int karmaBefore = sim.karma();
    games::rachel::SpaLevelPlan againPlan = make(
        "<clients><client type=\"housewife\" arrive_time=\"0\" station=\"R4, Drink\">"
        "<correct_station value=\"60\"/></client></clients>");
    games::rachel::SpaSim again(std::move(againPlan), [&](const std::string& line) { lines.push_back(line); });
    again.placeStation("R4", 100, 100);
    REQUIRE(again.restore(snap));
    CHECK(again.karma() == karmaBefore);
    CHECK(again.drinkOwned(games::rachel::DrinkKind::Tea));
  }

  // Easy trauma + assistant help.
  {
    games::rachel::SpaLevelPlan plan = make(
        "<clients><client type=\"housewife\" arrive_time=\"0\" station=\"R4\">"
        "<easy_trauma first=\"50\" second=\"0\" third=\"0\"/>"
        "<correct_station value=\"40\"/></client></clients>");
    armOneServiceLoop(plan);
    std::vector<std::string> lines;
    games::rachel::SpaSim sim(std::move(plan), [&](const std::string& line) { lines.push_back(line); });
    sim.placeStation("R4", 100, 100);
    sim.start();
    sim.tick(0.05);
    sim.onHireAssistantDown();
    CHECK(sim.press(10, 10));
    bool assisted = false, easySprite = false;
    for (const std::string& line : lines) {
      assisted = assisted || line.find("[rachel] trauma assisted client 0") != std::string::npos;
      easySprite = easySprite || line.find("[rachel] sprite client 0 trauma_easy") != std::string::npos;
    }
    CHECK(easySprite);
    CHECK(assisted);
    sim.tick(2.1);
    bool resolved = false;
    for (const std::string& line : lines)
      resolved = resolved || line.find("[rachel] trauma resolved client 0") != std::string::npos;
    CHECK(resolved);
  }

  // Hard trauma timeout.
  {
    games::rachel::SpaLevelPlan plan = make(
        "<clients><client type=\"housewife\" arrive_time=\"0\" station=\"R4\">"
        "<hard_trauma first=\"40\" second=\"0\" third=\"0\"/>"
        "<correct_station value=\"40\"/></client></clients>");
    armOneServiceLoop(plan);
    std::vector<std::string> lines;
    games::rachel::SpaSim sim(std::move(plan), [&](const std::string& line) { lines.push_back(line); });
    sim.placeStation("R4", 100, 100);
    sim.start();
    sim.tick(0.05);
    bool hardSprite = false;
    for (const std::string& line : lines)
      hardSprite = hardSprite || line.find("[rachel] sprite client 0 trauma_hard") != std::string::npos;
    CHECK(hardSprite);
    sim.tick(6);
    bool timeout = false;
    for (const std::string& line : lines)
      timeout = timeout || line.find("[rachel] trauma timeout client 0") != std::string::npos;
    CHECK(timeout);
  }
}

TEST_CASE("rachel spa: nirvana room xml, step modes and loss_nirvana") {
  const char* room =
      "<pos_cations>"
      "<pos x=\"30\" y=\"35\" w=\"2\" h=\"2\" neighbors=\"1,2\"/>"
      "<pos x=\"34\" y=\"33\" w=\"2\" h=\"2\" neighbors=\"0\"/>"
      "</pos_cations>";
  const std::vector<games::rachel::NirvanaSeat> seats = games::rachel::readNirvanaRoom(room);
  REQUIRE(seats.size() == 2);
  CHECK(seats[0].x == doctest::Approx(30));
  CHECK(seats[0].y == doctest::Approx(35));
  REQUIRE(seats[0].neighbors.size() == 2);
  CHECK(seats[0].neighbors[0] == 1);
  CHECK(seats[0].neighbors[1] == 2);
  CHECK(seats[1].neighbors.size() == 1);
  CHECK(games::rachel::nirvanaRoomRel("location00", "level00") == "configs/nirvana_rooms/location00level00.xml");

  const char* xml =
      "<configs><globals>"
      "<nirvana_music client_count_medium=\"10\" client_long=\"20\"/>"
      "<stations><station id=\"R4\" client_time=\"1\" intake_manna=\"10\"/></stations>"
      "<clients><housewife><tips><negative loss_nirvana=\"-1\" not_station=\"-1\"/></tips></housewife></clients>"
      "</globals><locations><location id=\"location00\">"
      "<levels><level id=\"level00\"><day_time value=\"80\"/>"
      "<clients>"
      "<client type=\"housewife\" arrive_time=\"0\" station=\"R4\"><correct_station value=\"20\"/></client>"
      "</clients>"
      "<goals><client_nirvana value=\"3\"/><karma value=\"350\"/></goals>"
      "</level></levels></location></locations></configs>";
  const games::rachel::SpaLevelPlan parsed = games::rachel::readSpaLevel(xml, "location00", "level00");
  REQUIRE(parsed.clients.size() == 1);
  CHECK(parsed.clients[0].lossNirvana == -1);
  CHECK(parsed.nirvanaMusicMedium == 10);
  CHECK(parsed.nirvanaMusicLong == 20);

  games::rachel::SpaLevelPlan plan;
  plan.goals.clients = 3;
  plan.goals.karma = 30;
  plan.daySeconds = 100;
  plan.musicFamily = "nirvana";
  plan.musicRange1 = 25;
  plan.musicRange2 = 50;
  plan.nirvanaMusicMedium = 10;
  plan.nirvanaMusicLong = 20;
  for (int i = 0; i < 3; ++i) plan.clients.push_back({0, 20, {"R4"}, {}});
  plan.stations.push_back({"R4", 5, 1, 10});
  plan.waiting = {{10, 10}, {40, 10}, {70, 10}};
  for (int i = 0; i < 10; ++i) plan.nirvanaSeats.push_back({static_cast<float>(i), 0, 2, 2, {}});
  armOneServiceLoop(plan);

  std::vector<std::string> lines, cues;
  games::rachel::SpaSim sim(
      plan, [&](const std::string& line) { lines.push_back(line); },
      [&](const std::string& name) { cues.push_back(name); });
  sim.placeStation("R4", 100, 100);
  sim.start();
  sim.syncMusic();
  const float spots[3] = {10, 40, 70};
  for (float spot : spots) {
    sim.tick(2);
    CHECK(sim.press(spot, 10));
    CHECK(sim.press(100, 100));
    sim.tick(1);
  }
  CHECK(sim.nirvana() == 3);
  CHECK(sim.karma() == 30);
  CHECK(sim.goalsMet());
  sim.finish();
  CHECK(sim.end() == games::rachel::SpaEnd::Win);
  int steps = 0;
  bool step1 = false, step4 = false, step7 = false, lost = false;
  for (const std::string& line : lines) {
    step1 = step1 || line.find("[rachel] nirvana_room step=1/7 seats=1/10 vector=1,4,7") != std::string::npos;
    step4 = step4 || line.find("[rachel] nirvana_room step=4/7 seats=2/10 vector=1,4,7") != std::string::npos;
    step7 = step7 || line.find("[rachel] nirvana_room step=7/7 seats=3/10 vector=1,4,7") != std::string::npos;
    lost = lost || line.find("loss_nirvana") != std::string::npos;
    steps += line.find("[rachel] nirvana_room step=") == 0;
  }
  CHECK(step1);
  CHECK(step4);
  CHECK(step7);
  CHECK(steps == 3);
  CHECK_FALSE(lost);
  CHECK(std::find(cues.begin(), cues.end(), "nirvana_mode_1") != cues.end());
  CHECK(std::find(cues.begin(), cues.end(), "nirvana_mode_2") != cues.end());
  CHECK(std::find(cues.begin(), cues.end(), "nirvana_mode_3") != cues.end());
  CHECK(std::find(cues.begin(), cues.end(), "nirvana_mode_4") != cues.end());
  CHECK(std::find(cues.begin(), cues.end(), "nirvana_mode_7") != cues.end());
  const auto mode4 = std::find(cues.begin(), cues.end(), "nirvana_mode_4");
  const auto mode3 = std::find(cues.begin(), cues.end(), "nirvana_mode_3");
  REQUIRE(mode3 != cues.end());
  REQUIRE(mode4 != cues.end());
  CHECK(mode3 < mode4);

  games::rachel::SpaLevelPlan leave = parsed;
  leave.waiting = {{10, 10}};
  leave.goals.karma = 350;
  lines.clear();
  games::rachel::SpaSim unserved(leave, [&](const std::string& line) { lines.push_back(line); });
  unserved.placeStation("R4", 100, 100);
  unserved.start();
  unserved.tick(20);
  CHECK(unserved.nirvana() == 0);
  CHECK(unserved.karma() == -1);
  bool loss = false;
  for (const std::string& line : lines) loss = loss || line.find("[rachel] loss_nirvana client 0 karma -1") != std::string::npos;
  CHECK(loss);

  games::rachel::SpaLevelPlan crowded;
  crowded.goals.clients = 100;
  crowded.goals.karma = 100000;
  crowded.daySeconds = 100;
  crowded.musicFamily = "nirvana";
  crowded.musicRange1 = 25;
  crowded.musicRange2 = 50;
  crowded.nirvanaMusicMedium = 10;
  crowded.nirvanaMusicLong = 20;
  crowded.stations.push_back({"R4", 0, 1, 1});
  crowded.waiting = {{10, 10}};
  for (int i = 0; i < 11; ++i) crowded.clients.push_back({0, 30, {"R4"}, {}});
  for (int i = 0; i < 40; ++i) crowded.nirvanaSeats.push_back({});
  armOneServiceLoop(crowded);
  lines.clear();
  cues.clear();
  games::rachel::SpaSim band(
      crowded, [&](const std::string& line) { lines.push_back(line); },
      [&](const std::string& name) { cues.push_back(name); });
  band.placeStation("R4", 100, 100);
  band.start();
  band.syncMusic();
  for (int i = 0; i < 11; ++i) {
    band.tick(0.05);
    CHECK(band.press(10, 10));
    CHECK(band.press(100, 100));
    band.tick(1);
  }
  bool higher = false;
  for (const std::string& line : lines)
    higher = higher || line.find("[rachel] nirvana_room step=7/7 seats=11/40 vector=1,3,6,7") != std::string::npos;
  CHECK(higher);
  CHECK(band.nirvana() == 11);

  // Empty room and band edges 10/11 and 20/21.
  CHECK(games::rachel::nirvanaMusicBandBase(0, 10, 20) == 0);
  CHECK(games::rachel::nirvanaMusicBandBase(10, 10, 20) == 0);
  CHECK(games::rachel::nirvanaMusicBandBase(11, 10, 20) == 4);
  CHECK(games::rachel::nirvanaMusicBandBase(20, 10, 20) == 4);
  CHECK(games::rachel::nirvanaMusicBandBase(21, 10, 20) == 8);
  for (int i = 0; i < 12; ++i) {
    const auto v = games::rachel::nirvanaMusicVectorAt(i);
    CHECK(v.band == i / 4);
    CHECK(v.index == i % 4);
    CHECK(v.length >= 3);
  }
}

TEST_CASE("rachel spa: R7 room cushion moves, skip bonus, seeded vectors") {
  script::Rng rng(1);
  const auto picked = games::rachel::pickNirvanaMusicVector(1, 10, 20, &rng);
  CHECK(games::rachel::joinNirvanaModes(picked) == "2,5,7");

  std::vector<games::rachel::NirvanaSeat> seats(3);
  seats[0].neighbors = {1};
  seats[1].neighbors = {0, 2};
  seats[2].neighbors = {1};
  games::rachel::NirvanaRoomSim room(seats);
  CHECK(room.seatClient(0, "businessman", "housewife") == 0);
  CHECK(room.seatClient(1, "housewife", "businessman") == 1);
  CHECK(room.seatClient(2, "housewife", "housewife") == 2);
  room.open();
  CHECK(room.satisfiedCount() >= 1);
  CHECK(room.cushionClick(0));
  CHECK(room.cushionClick(2));  // swap 0 and 2
  CHECK(room.occupancy()[0] == 2);
  CHECK(room.occupancy()[2] == 0);
  CHECK(room.skip());
  CHECK(room.phase() == games::rachel::NirvanaRoomPhase::Skipped);
  CHECK_FALSE(room.skip());  // one-time

  games::rachel::SpaLevelPlan plan;
  plan.goals.clients = 1;
  plan.goals.karma = 10;
  plan.daySeconds = 50;
  plan.effectNirvanaBonus = 100;
  plan.clients.push_back({0, 20, {"R4"}, {}});
  plan.clients[0].archetype = "housewife";
  plan.clients[0].preferred = "housewife";
  plan.stations.push_back({"R4", 0, 1, 10});
  plan.waiting = {{10, 10}};
  for (int i = 0; i < 4; ++i) plan.nirvanaSeats.push_back({static_cast<float>(i), 0, 2, 2, {}});
  armOneServiceLoop(plan);
  std::vector<std::string> lines;
  games::rachel::SpaSim sim(plan, [&](const std::string& line) { lines.push_back(line); });
  sim.placeStation("R4", 100, 100);
  sim.start();
  sim.tick(0.05);
  CHECK(sim.press(10, 10));
  CHECK(sim.press(100, 100));
  sim.tick(2);
  sim.onToNirvanaRoom();
  CHECK(sim.roomPhase() == games::rachel::NirvanaRoomPhase::Open);
  sim.onSkipNirvana();
  CHECK(sim.roomBonusKarma() == 100);
  bool skip = false, bonus = false;
  for (const std::string& line : lines) {
    skip = skip || line.find("[rachel] OnSkipNirvana") != std::string::npos;
    bonus = bonus || line.find("[rachel] nirvana_room skip bonus=100") != std::string::npos;
  }
  CHECK(skip);
  CHECK(bonus);
}

TEST_CASE("rachel spa: mid-day snapshot restores staff, purse and payday epoch") {
  const char* xml =
      "<configs><globals>"
      "<worker worker_cost=\"450\" salary=\"6\" time_salary=\"60\"/>"
      "<assistant assistant_cost=\"450\" salary=\"6\" time_salary=\"60\"/>"
      "<effect_nirvana_bonus bonus=\"100\"/>"
      "<stations><station id=\"R4\" client_time=\"10\" intake_manna=\"12\" sooters_cost=\"240\"/></stations>"
      "<clients><housewife><tips><positive assist=\"1\" mentoting=\"1\" effect_nirvana=\"1\"/></tips></housewife></clients>"
      "</globals><locations><location id=\"location00\">"
      "<manna value=\"4000\"/>"
      "<workmans start_count=\"1\" max_count=\"4\"/>"
      "<assistants start_count=\"1\" max_count=\"4\"/>"
      "<start_stations><station type=\"R4\" cell=\"5\"/></start_stations>"
      "<levels><level id=\"level00\"><day_time value=\"200\"/>"
      "<workman max_count=\"3\" allow_employ=\"1\"/>"
      "<assistant max_count=\"3\" allow_employ=\"1\"/>"
      "<clients><client type=\"housewife\" arrive_time=\"500\" station=\"R4\">"
      "<correct_station value=\"20\"/></client></clients>"
      "<goals><client_nirvana value=\"3\"/><karma value=\"1000\"/></goals>"
      "</level></levels></location></locations></configs>";
  games::rachel::SpaLevelPlan plan = games::rachel::readSpaLevel(xml, "location00", "level00");
  CHECK(plan.effectNirvanaBonus == 100);
  CHECK(plan.workerStart == 1);
  plan.waiting = {{10, 10}};
  plan.workmen = {{400, 400}};
  armOneServiceLoop(plan);

  std::vector<std::string> lines;
  games::rachel::SpaSim sim(plan, [&](const std::string& line) { lines.push_back(line); });
  sim.placeStation("R4", 100, 100);
  sim.start();
  sim.onHireWorkmanDown();
  sim.onHireAssistantDown();
  sim.tick(30);
  CHECK(sim.workers() == 1);
  CHECK(sim.assistants() == 1);
  CHECK(sim.purse() == 3100);
  const games::rachel::SpaSnapshot taken = sim.capture("location00", "level00");
  CHECK(taken.version == 3);
  CHECK(taken.workers == 1);
  CHECK(taken.assistants == 1);
  CHECK(taken.purse == 3100);
  const std::string text = games::rachel::writeSpaSnapshot(taken);
  CHECK(text.find("rachel-spa 3\n") == 0);
  CHECK(text.find("drinks owned=") != std::string::npos);
  CHECK(text.find("workers 1\n") != std::string::npos);
  CHECK(text.find("worker_epoch ") != std::string::npos);
  const std::optional<games::rachel::SpaSnapshot> back = games::rachel::readSpaSnapshot(text);
  REQUIRE(back);
  CHECK(back->hasStaff);
  CHECK(back->workers == 1);

  games::rachel::SpaSim again(plan, [&](const std::string& line) { lines.push_back(line); });
  again.placeStation("R4", 100, 100);
  REQUIRE(again.restore(*back));
  CHECK(again.workers() == 1);
  CHECK(again.assistants() == 1);
  CHECK(again.purse() == 3100);
  again.tick(30);
  bool paid = false;
  for (const std::string& line : lines)
    paid = paid || line.find("[rachel] worker salary -6") != std::string::npos;
  CHECK(paid);
}

TEST_CASE("rachel spa: a hired worker builds soothers and an assistant adds mentoting") {
  const char* xml =
      "<configs><globals>"
      "<worker worker_cost=\"450\" salary=\"6\" time_salary=\"60\"/>"
      "<assistant assistant_cost=\"450\" salary=\"6\" time_salary=\"60\"/>"
      "<stations><station id=\"R4\" client_time=\"10\" intake_manna=\"12\" sooters_cost=\"240\"/>"
      "<station id=\"R2\" client_time=\"10\" intake_manna=\"18\" sooters_cost=\"250\"/></stations>"
      "<clients><housewife sooters_station=\"15\">"
      "<tips><positive assist=\"1\" mentoting=\"1\" effect_nirvana=\"1\" water=\"6\"/></tips>"
      "</housewife></clients>"
      "</globals><locations><location id=\"location00\">"
      "<manna value=\"4000\"/>"
      "<workmans start_count=\"1\" max_count=\"4\"/>"
      "<assistants start_count=\"1\" max_count=\"4\"/>"
      "<start_stations><station type=\"R4\" cell=\"5\"/></start_stations>"
      "<levels><level id=\"level00\"><day_time value=\"200\"/>"
      "<workman max_count=\"3\" allow_employ=\"1\"/>"
      "<assistant max_count=\"3\" allow_employ=\"1\"/>"
      "<clients><client type=\"housewife\" arrive_time=\"5\" station=\"R4\">"
      "<correct_station value=\"20\"/></client></clients>"
      "<goals><client_nirvana value=\"3\"/><karma value=\"1000\"/></goals>"
      "</level></levels></location></locations></configs>";

  games::rachel::SpaLevelPlan plan = games::rachel::readSpaLevel(xml, "location00", "level00");
  REQUIRE(plan.clients.size() == 1);
  CHECK(plan.purse == 4000);
  CHECK(plan.workerCost == 450);
  CHECK(plan.workerSalary == 6);
  CHECK(plan.workerSalaryEvery == 60);
  CHECK(plan.workerStart == 1);
  CHECK(plan.workerMax == 3);
  CHECK(plan.workerAllow);
  CHECK(plan.assistantCost == 450);
  CHECK(plan.assistantMax == 3);
  CHECK(plan.assistantAllow);
  CHECK(plan.stations[0].sootersCost == 240);
  CHECK(plan.clients[0].assistKarma == 1);
  CHECK(plan.clients[0].mentorKarma == 1);
  CHECK(plan.clients[0].effectNirvana == 1);
  CHECK(plan.clients[0].sootersStation == doctest::Approx(15));
  plan.waiting = {{10, 10}};
  plan.workmen = {{400, 400}};
  armOneServiceLoop(plan);

  {
    std::vector<std::string> lines;
    games::rachel::SpaLevelPlan quiet = plan;
    games::rachel::SpaSim sim(quiet, [&](const std::string& line) { lines.push_back(line); });
    sim.placeStation("R4", 100, 100);
    sim.start();
    sim.tick(5);
    CHECK(sim.press(10, 10));
    CHECK(sim.press(100, 100));
    sim.tick(10);
    CHECK(sim.karma() == 120);
    bool soother = false, assist = false;
    for (const std::string& line : lines) {
      soother = soother || line.find("[rachel] soother ") != std::string::npos;
      assist = assist || line.find("[rachel] worker assist ") != std::string::npos;
    }
    CHECK_FALSE(soother);
    CHECK_FALSE(assist);
  }

  {
    std::vector<std::string> lines;
    games::rachel::SpaSim sim(plan, [&](const std::string& line) { lines.push_back(line); });
    sim.placeStation("R4", 100, 100);
    sim.start();
    sim.tick(0.05);
    CHECK(sim.press(400, 400));
    CHECK(sim.press(400, 400));
    sim.tick(5);
    sim.tick(10);
    CHECK(sim.karma() == 123);
    CHECK(sim.nirvana() == 1);
    bool hireW = false, hireA = false, soother = false, assist = false, mentor = false, depart = false;
    for (const std::string& line : lines) {
      hireW = hireW || line.find("[rachel] worker hire cost=450 salary=6 time_salary=60 roster=1/3 purse=3550") != std::string::npos;
      hireA = hireA || line.find("[rachel] assistant hire cost=450 salary=6 time_salary=60 roster=1/3 purse=3100") != std::string::npos;
      // 3100 after hires + R4 intake_manna (12) − sooters_cost (240) = 2872 (R9 mid-day purse tips).
      soother = soother || line.find("[rachel] soother client 0 station R4 cost=240 purse=2872 particles=particles/client_soothers.lua effect_nirvana +1 sooters_station +15 building=task_build_soothers") != std::string::npos;
      assist = assist || line.find("[rachel] worker assist client 0 station R4 karma +1") != std::string::npos;
      mentor = mentor || line.find("[rachel] assistant mentoting client 0 station R4 karma +1") != std::string::npos;
      depart = depart || line.find("[rachel] depart client 0 station R4 karma +123 = 123 nirvana 1/3") != std::string::npos;
    }
    CHECK(hireW);
    CHECK(hireA);
    CHECK(soother);
    CHECK(assist);
    CHECK(mentor);
    CHECK(depart);
  }

  {
    std::vector<std::string> lines;
    games::rachel::SpaLevelPlan salaried = plan;
    salaried.clients[0].arrive = 500;
    games::rachel::SpaSim sim(salaried, [&](const std::string& line) { lines.push_back(line); });
    sim.placeStation("R4", 100, 100);
    sim.start();
    CHECK(sim.press(400, 400));
    CHECK(sim.press(400, 400));
    sim.tick(60);
    bool workerPay = false, assistantPay = false;
    for (const std::string& line : lines) {
      workerPay = workerPay || line.find("[rachel] worker salary -6 purse=3094") != std::string::npos;
      assistantPay = assistantPay || line.find("[rachel] assistant salary -6 purse=3088") != std::string::npos;
    }
    CHECK(workerPay);
    CHECK(assistantPay);
    CHECK(sim.karma() == 0);
  }

  {
    std::vector<std::string> lines;
    games::rachel::SpaLevelPlan poor = plan;
    poor.purse = 100;
    poor.clients[0].arrive = 0;
    games::rachel::SpaSim sim(poor, [&](const std::string& line) { lines.push_back(line); });
    sim.placeStation("R4", 100, 100);
    sim.start();
    sim.tick(0.05);
    CHECK(sim.press(400, 400));
    CHECK(sim.press(10, 10));
    CHECK(sim.press(100, 100));
    sim.tick(10);
    CHECK(sim.karma() == 120);
    bool refused = false, hired = false;
    for (const std::string& line : lines) {
      refused = refused || line.find("[rachel] worker hire refused cost=450 purse=100") != std::string::npos;
      hired = hired || line.find("[rachel] worker hire cost=") != std::string::npos;
    }
    CHECK(refused);
    CHECK_FALSE(hired);
  }
}

TEST_CASE("rachel audio: tokyo_mode_3 and tropical_mode_3 alias to mode 2") {
  choco::audio::EventDef tokyo;
  tokyo.name = "tokyo_mode_2";
  tokyo.kind = choco::audio::Kind::Music;
  tokyo.group = choco::audio::Group::Music;
  tokyo.music.present = true;
  tokyo.music.loop = true;
  tokyo.files = {"tokyo2.ogg"};
  tokyo.fileRes = {{"cadi/audio/tokyo2.ogg", {}}};
  tokyo.music.layers = {"tokyo2.ogg"};
  tokyo.fadeMs = 800;
  tokyo.srcFadeMs = 700;
  choco::audio::EventDef tropical = tokyo;
  tropical.name = "tropical_mode_2";
  tropical.files = {"tropical2.ogg"};
  tropical.fileRes = {{"cadi/audio/tropical2.ogg", {}}};
  tropical.music.layers = {"tropical2.ogg"};
  choco::audio::EventTable table({tokyo, tropical});
  CHECK(table.lookup("tokyo_mode_3") == nullptr);
  CHECK(table.lookup("tropical_mode_3") == nullptr);

  std::vector<std::string> lines;
  choco::audio::Audio audio([](const std::string&) -> std::optional<choco::audio::SoundCache::Bytes> { return std::nullopt; },
                            table, [&](const std::string& line) { lines.push_back(line); });
  audio.event("tokyo_mode_3");
  audio.event("tropical_mode_3");
  int tokyoAlias = 0, tropicalAlias = 0, unknown = 0;
  for (const std::string& line : lines) {
    tokyoAlias += line == "[audio] tokyo_mode_3 alias tokyo_mode_2 (missing from CAD)";
    tropicalAlias += line == "[audio] tropical_mode_3 alias tropical_mode_2 (missing from CAD)";
    unknown += line.find("unknown event") != std::string::npos;
  }
  CHECK(tokyoAlias == 1);
  CHECK(tropicalAlias == 1);
  CHECK(unknown == 0);
}

namespace {

std::vector<std::uint8_t> readFixtureOgg() {
  const std::filesystem::path path = std::filesystem::path(CHOCO_TEST_ASSETS) / "audio" / "sine_stereo.ogg";
  std::ifstream in(path, std::ios::binary);
  return {std::istreambuf_iterator<char>(in), std::istreambuf_iterator<char>()};
}

const audio::EventTable* writeGraphProject(const std::filesystem::path& dir, const std::string& xml,
                                            const std::vector<const char*>& oggs,
                                            std::unique_ptr<const audio::EventTable>& owned) {
  std::filesystem::remove_all(dir);
  std::filesystem::create_directories(dir / "cadi" / "audio");
  for (const char* name : oggs) std::ofstream(dir / "cadi" / "audio" / name) << "x";
  std::ofstream(dir / "cadi" / "project.xml") << xml;
  assets::AssetFS fs(dir.string(), "");
  owned = games::rachel::cadiAudioEvents(fs);
  return owned.get();
}

int countLine(const std::vector<std::string>& lines, const std::string& exact) {
  int n = 0;
  for (const std::string& line : lines)
    if (line == exact) ++n;
  return n;
}

}  // namespace

TEST_CASE("rachel cadi graph: immediate delay plays now, a held delay waits, a repeater repeats, stop drops the rest") {
  const std::vector<std::uint8_t> sine = readFixtureOgg();
  REQUIRE(!sine.empty());
  const std::filesystem::path dir = std::filesystem::path(CHOCO_TEST_OUT) / "rachel_cadi_graph";
  const char* xml = R"xml(<?xml version="1.0" ?>
<Project>
  <PropertySet>
    <Name>now</Name>
    <PlayerType>MixerChannel</PlayerType>
    <Parent>New Mixer 2</Parent>
    <ChildName>Now Delay</ChildName>
  </PropertySet>
  <PropertySet>
    <Name>Now Delay</Name>
    <PlayerType>Repeater</PlayerType>
    <Caption>Delay</Caption>
    <Immediate>true</Immediate>
    <IntervalMin>0</IntervalMin>
    <IntervalMax>1000</IntervalMax>
    <RepeatsMin>1</RepeatsMin>
    <RepeatsMax>1</RepeatsMax>
    <ChildName>Now Repeat</ChildName>
  </PropertySet>
  <PropertySet>
    <Name>Now Repeat</Name>
    <PlayerType>Repeater</PlayerType>
    <IntervalMin>0</IntervalMin>
    <IntervalMax>1000</IntervalMax>
    <RepeatsMin>1</RepeatsMin>
    <RepeatsMax>1</RepeatsMax>
    <ChildName>now clip</ChildName>
  </PropertySet>
  <PropertySet>
    <Name>now clip</Name>
    <PlayerType>LoopBox</PlayerType>
    <ResourceName>sfx\now.ogg</ResourceName>
  </PropertySet>
  <PropertySet>
    <Name>held</Name>
    <PlayerType>MixerChannel</PlayerType>
    <Parent>New Mixer 2</Parent>
    <ChildName>Held Delay</ChildName>
  </PropertySet>
  <PropertySet>
    <Name>Held Delay</Name>
    <PlayerType>Repeater</PlayerType>
    <Caption>Delay</Caption>
    <Immediate>false</Immediate>
    <IntervalMin>250</IntervalMin>
    <IntervalMax>250</IntervalMax>
    <RepeatsMin>1</RepeatsMin>
    <RepeatsMax>1</RepeatsMax>
    <ChildName>held clip</ChildName>
  </PropertySet>
  <PropertySet>
    <Name>held clip</Name>
    <PlayerType>LoopBox</PlayerType>
    <ResourceName>sfx\held.ogg</ResourceName>
  </PropertySet>
  <PropertySet>
    <Name>again</Name>
    <PlayerType>MixerChannel</PlayerType>
    <Parent>New Mixer 2</Parent>
    <ChildName>Again Repeat</ChildName>
  </PropertySet>
  <PropertySet>
    <Name>Again Repeat</Name>
    <PlayerType>Repeater</PlayerType>
    <Immediate>true</Immediate>
    <IntervalMin>100</IntervalMin>
    <IntervalMax>100</IntervalMax>
    <RepeatsMin>3</RepeatsMin>
    <RepeatsMax>3</RepeatsMax>
    <ChildName>again clip</ChildName>
  </PropertySet>
  <PropertySet>
    <Name>again clip</Name>
    <PlayerType>LoopBox</PlayerType>
    <ResourceName>sfx\again.ogg</ResourceName>
  </PropertySet>
  <PropertySet>
    <Name>pick</Name>
    <PlayerType>MixerChannel</PlayerType>
    <Parent>New Mixer 2</Parent>
    <ChildName>Sel</ChildName>
  </PropertySet>
  <PropertySet>
    <Name>Sel</Name>
    <PlayerType>RandomSelector</PlayerType>
    <ChildName>Mix</ChildName>
  </PropertySet>
  <PropertySet>
    <Name>Mix</Name>
    <PlayerType>Mixer</PlayerType>
    <SoundList><StringList><String>BranchA</String><String>BranchB</String></StringList></SoundList>
  </PropertySet>
  <PropertySet>
    <Name>BranchA</Name>
    <PlayerType>MixerChannel</PlayerType>
    <ChildName>a clip</ChildName>
  </PropertySet>
  <PropertySet>
    <Name>a clip</Name>
    <PlayerType>LoopBox</PlayerType>
    <ResourceName>sfx\a.ogg</ResourceName>
  </PropertySet>
  <PropertySet>
    <Name>BranchB</Name>
    <PlayerType>MixerChannel</PlayerType>
    <ChildName>b clip</ChildName>
  </PropertySet>
  <PropertySet>
    <Name>b clip</Name>
    <PlayerType>LoopBox</PlayerType>
    <ResourceName>sfx\b.ogg</ResourceName>
  </PropertySet>
</Project>
)xml";
  std::unique_ptr<const audio::EventTable> owned;
  const audio::EventTable* table =
      writeGraphProject(dir, xml, {"now.ogg", "held.ogg", "again.ogg", "a.ogg", "b.ogg"}, owned);
  REQUIRE(table);
  const audio::EventDef* now = table->lookup("now");
  const audio::EventDef* held = table->lookup("held");
  const audio::EventDef* again = table->lookup("again");
  const audio::EventDef* pick = table->lookup("pick");
  REQUIRE(now);
  REQUIRE(held);
  REQUIRE(again);
  REQUIRE(pick);
  CHECK(now->delayImmediate);
  CHECK(now->delayMaxMs == 1000);
  CHECK(now->repeatsMin == 1);
  CHECK_FALSE(held->delayImmediate);
  CHECK(held->delayMinMs == 250);
  CHECK(held->delayMaxMs == 250);
  CHECK(again->repeatsMin == 3);
  CHECK(again->repeatsMax == 3);
  CHECK(again->repeatGapMinMs == 100);
  REQUIRE(pick->branches.size() == 2);
  CHECK(pick->branches.at(0) == "BranchA");
  CHECK(pick->branches.at(1) == "BranchB");
  CHECK(pick->files.at(0) == "a.ogg");
  CHECK(pick->files.at(1) == "b.ogg");

  auto make = [&](std::vector<std::string>& lines) {
    return std::make_unique<audio::Audio>(
        [&](const std::string&) -> std::optional<audio::SoundCache::Bytes> { return sine; }, *table,
        [&](const std::string& line) { lines.push_back(line); }, 1);
  };

  {
    std::vector<std::string> lines;
    auto audio = make(lines);
    audio->update(0);
    audio->event("now");
    CHECK(countLine(lines, "[audio] now delay 0 ms") == 1);
    CHECK(countLine(lines, "[audio] now repeat 1/1") == 1);
    CHECK(countLine(lines, "[audio] now -> oneshot now.ogg") == 1);
    CHECK(audio->mixer().activeVoices() == 1);
    audio->update(1000);
    CHECK(countLine(lines, "[audio] now -> oneshot now.ogg") == 1);
  }
  {
    std::vector<std::string> lines;
    auto audio = make(lines);
    audio->update(0);
    audio->event("held");
    CHECK(countLine(lines, "[audio] held delay 250 ms") == 1);
    CHECK(countLine(lines, "[audio] held -> oneshot held.ogg") == 0);
    audio->update(249);
    CHECK(countLine(lines, "[audio] held -> oneshot held.ogg") == 0);
    audio->update(250);
    CHECK(countLine(lines, "[audio] held -> oneshot held.ogg") == 1);
    CHECK(audio->mixer().activeVoices() >= 1);
  }
  {
    std::vector<std::string> lines;
    auto audio = make(lines);
    audio->update(0);
    audio->event("held");
    audio->event("stop_sfx");
    audio->update(500);
    CHECK(countLine(lines, "[audio] held delay 250 ms") == 1);
    CHECK(countLine(lines, "[audio] held -> oneshot held.ogg") == 0);
    CHECK(countLine(lines, "[audio] stop_sfx -> stop sfx") == 1);
  }
  {
    std::vector<std::string> lines;
    auto audio = make(lines);
    audio->update(0);
    audio->event("again");
    CHECK(countLine(lines, "[audio] again repeat 1/3") == 1);
    CHECK(countLine(lines, "[audio] again -> oneshot again.ogg") == 1);
    audio->update(99);
    CHECK(countLine(lines, "[audio] again repeat 2/3") == 0);
    audio->update(100);
    CHECK(countLine(lines, "[audio] again repeat 2/3") == 1);
    CHECK(countLine(lines, "[audio] again -> oneshot again.ogg") == 2);
    audio->update(200);
    CHECK(countLine(lines, "[audio] again repeat 3/3") == 1);
    CHECK(countLine(lines, "[audio] again -> oneshot again.ogg") == 3);
  }
  {
    std::vector<std::string> lines;
    auto audio = make(lines);
    audio->update(0);
    audio->event("again");
    audio->event("stop_again");
    audio->update(500);
    CHECK(countLine(lines, "[audio] again -> oneshot again.ogg") == 1);
    CHECK(countLine(lines, "[audio] again repeat 2/3") == 0);
  }
  {
    std::vector<std::string> lines;
    auto audio = make(lines);
    audio->update(0);
    audio->event("pick");
    audio->event("pick");
    std::vector<std::string> branches, files;
    for (const std::string& line : lines) {
      if (line.rfind("[audio] pick random ", 0) == 0) branches.push_back(line.substr(std::string("[audio] pick random ").size()));
      if (line.rfind("[audio] pick -> oneshot ", 0) == 0) files.push_back(line.substr(std::string("[audio] pick -> oneshot ").size()));
    }
    REQUIRE(branches.size() == 2);
    REQUIRE(files.size() == 2);
    CHECK(branches[0] != branches[1]);
    CHECK((branches[0] == "BranchA" || branches[0] == "BranchB"));
    CHECK((branches[1] == "BranchA" || branches[1] == "BranchB"));
    CHECK(files[0] == (branches[0] == "BranchA" ? "a.ogg" : "b.ogg"));
    CHECK(files[1] == (branches[1] == "BranchA" ? "a.ogg" : "b.ogg"));
  }
  std::filesystem::remove_all(dir);
}

TEST_CASE("rachel cadi mix: envelope, volume/pitch vary, mutual exclusion and volume events") {
  const std::vector<std::uint8_t> sine = readFixtureOgg();
  REQUIRE(!sine.empty());
  const std::filesystem::path dir = std::filesystem::path(CHOCO_TEST_OUT) / "rachel_cadi_mix";
  const char* xml = R"xml(<?xml version="1.0" ?>
<Project>
  <PropertySet>
    <Name>New Mixer 3</Name>
    <PlayerType>Mixer</PlayerType>
    <MutualExclusionEnabled>true</MutualExclusionEnabled>
    <SoundList><StringList><String>bed_a</String><String>bed_b</String></StringList></SoundList>
  </PropertySet>
  <PropertySet>
    <Name>bed_a</Name>
    <PlayerType>MixerChannel</PlayerType>
    <Parent>New Mixer 3</Parent>
    <ChildName>BedA Delay</ChildName>
  </PropertySet>
  <PropertySet>
    <Name>BedA Delay</Name>
    <PlayerType>Repeater</PlayerType>
    <Caption>Delay</Caption>
    <Immediate>true</Immediate>
    <IntervalMin>0</IntervalMin>
    <IntervalMax>1000</IntervalMax>
    <RepeatsMin>1</RepeatsMin>
    <RepeatsMax>1</RepeatsMax>
    <ChildName>BedA Env</ChildName>
  </PropertySet>
  <PropertySet>
    <Name>BedA Env</Name>
    <PlayerType>Envelope</PlayerType>
    <Attack>1001.000000</Attack>
    <Release>1001.000000</Release>
    <Enabled>true</Enabled>
    <ChildName>BedA Repeat</ChildName>
  </PropertySet>
  <PropertySet>
    <Name>BedA Repeat</Name>
    <PlayerType>Repeater</PlayerType>
    <IntervalMin>0</IntervalMin>
    <IntervalMax>1000</IntervalMax>
    <RepeatsMin>1</RepeatsMin>
    <RepeatsMax>1</RepeatsMax>
    <ChildName>BedA Rand</ChildName>
  </PropertySet>
  <PropertySet>
    <Name>BedA Rand</Name>
    <PlayerType>Randomizer</PlayerType>
    <VolumeVaryMin>0.200000</VolumeVaryMin>
    <VolumeVaryMax>0.200000</VolumeVaryMax>
    <PitchVaryMin>0.100000</PitchVaryMin>
    <PitchVaryMax>0.100000</PitchVaryMax>
    <ChildName>a clip</ChildName>
  </PropertySet>
  <PropertySet>
    <Name>a clip</Name>
    <PlayerType>LoopBox</PlayerType>
    <ResourceName>sfx\a.ogg</ResourceName>
    <ResourceLoopEnabled>true</ResourceLoopEnabled>
  </PropertySet>
  <PropertySet>
    <Name>bed_b</Name>
    <PlayerType>MixerChannel</PlayerType>
    <Parent>New Mixer 3</Parent>
    <ChildName>BedB Delay</ChildName>
  </PropertySet>
  <PropertySet>
    <Name>BedB Delay</Name>
    <PlayerType>Repeater</PlayerType>
    <Caption>Delay</Caption>
    <Immediate>true</Immediate>
    <IntervalMin>0</IntervalMin>
    <IntervalMax>1000</IntervalMax>
    <RepeatsMin>1</RepeatsMin>
    <RepeatsMax>1</RepeatsMax>
    <ChildName>BedB Env</ChildName>
  </PropertySet>
  <PropertySet>
    <Name>BedB Env</Name>
    <PlayerType>Envelope</PlayerType>
    <Attack>500.000000</Attack>
    <Release>500.000000</Release>
    <Enabled>true</Enabled>
    <ChildName>b clip</ChildName>
  </PropertySet>
  <PropertySet>
    <Name>b clip</Name>
    <PlayerType>LoopBox</PlayerType>
    <ResourceName>sfx\b.ogg</ResourceName>
    <ResourceLoopEnabled>true</ResourceLoopEnabled>
  </PropertySet>
  <PropertySet>
    <Name>Music Volume</Name>
    <PlayerType>Arrangement</PlayerType>
    <Parent>Events</Parent>
  </PropertySet>
  <PropertySet>
    <Name>Sfx Volume</Name>
    <PlayerType>Arrangement</PlayerType>
    <Parent>Events</Parent>
  </PropertySet>
  <PropertySet>
    <Name>Environments Volume</Name>
    <PlayerType>Arrangement</PlayerType>
    <Parent>Events</Parent>
  </PropertySet>
</Project>
)xml";
  std::unique_ptr<const audio::EventTable> owned;
  const audio::EventTable* table = writeGraphProject(dir, xml, {"a.ogg", "b.ogg"}, owned);
  REQUIRE(table);
  const audio::EventDef* a = table->lookup("bed_a");
  const audio::EventDef* b = table->lookup("bed_b");
  REQUIRE(a);
  REQUIRE(b);
  CHECK(a->attackMs == 1001);
  CHECK(a->releaseMs == 1001);
  CHECK(a->volVary == doctest::Approx(0.2f));
  CHECK(a->pitchVary == doctest::Approx(0.1f));
  CHECK(a->exclusive);
  CHECK(b->attackMs == 500);
  CHECK(b->exclusive);
  CHECK(table->lookup("Music Volume")->kind == audio::Kind::Volume);

  std::vector<std::string> lines;
  audio::Audio audio([&](const std::string&) -> std::optional<audio::SoundCache::Bytes> { return sine; }, *table,
                     [&](const std::string& line) { lines.push_back(line); }, 1);
  audio.setSkipDecode(true);
  audio.update(0);
  audio.event("bed_a");
  CHECK(countLine(lines, "[audio] bed_a delay 0 ms") == 1);
  CHECK(countLine(lines, "[audio] bed_a envelope attack 1001 release 1001") == 1);
  CHECK(countLine(lines, "[audio] bed_a volume vary 0.200") == 1);
  CHECK(countLine(lines, "[audio] bed_a pitch vary 0.100 (not applied)") == 1);
  CHECK(countLine(lines, "[audio] bed_a repeat 1/1") == 1);
  REQUIRE(std::any_of(lines.begin(), lines.end(), [](const std::string& l) {
    return l.find("[audio] music file cadi/audio/a.ogg loop fade 1001/1001") != std::string::npos;
  }));
  lines.clear();
  audio.event("bed_a");
  CHECK(countLine(lines, "[audio] bed_a -> exclusive ignored (already playing)") == 1);
  lines.clear();
  audio.event("bed_b");
  CHECK(countLine(lines, "[audio] bed_b exclude bed_a") == 1);
  CHECK(countLine(lines, "[audio] bed_b envelope attack 500 release 500") == 1);
  REQUIRE(std::any_of(lines.begin(), lines.end(), [](const std::string& l) {
    return l.find("[audio] music file cadi/audio/b.ogg loop fade 500/500") != std::string::npos;
  }));
  lines.clear();
  audio.event("Music Volume");
  audio.event("Sfx Volume");
  audio.event("Environments Volume");
  CHECK(countLine(lines, "[audio] Music Volume -> volume") == 1);
  CHECK(countLine(lines, "[audio] Sfx Volume -> volume") == 1);
  CHECK(countLine(lines, "[audio] Environments Volume -> volume") == 1);
  std::filesystem::remove_all(dir);
}
