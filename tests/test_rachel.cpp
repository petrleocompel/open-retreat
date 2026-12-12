// The Rachel's Retreat module stub (port/DECISIONS.md M0): registration, detection, the assets.pfp requirement.
#include <doctest/doctest.h>

#include <filesystem>
#include <fstream>
#include <string>

#include "assets/AssetFS.h"
#include "games/Registry.h"
#include "games/rachel/LevelGoals.h"
#include "games/rachel/SpaLevel.h"
#include "games/rachel/scene/SceneDoc.h"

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
      "<guru><client_nirvana value=\"4\"/><manna value=\"500\"/></guru></level></levels></location>"
      "<location id=\"location01\" type=\"Other\"><levels><level id=\"level00\">"
      "<goals><client_nirvana value=\"9\"/><karma value=\"1\"/></goals></level></levels></location></game>",
      "location00", "level00");
  CHECK(bamboo.found);
  CHECK(bamboo.place == "Bamboo Island");
  CHECK(bamboo.clients == 3);
  CHECK(bamboo.karma == 350);
  CHECK(bamboo.guruClients == 4);
  CHECK(bamboo.guruKarma == 500);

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

  games::rachel::SpaLevelPlan plan;
  plan.goals.clients = 2;
  plan.goals.karma = 200;
  plan.daySeconds = 30;
  plan.clients.push_back({0, 20, {"R4"}});
  plan.clients.push_back({0, 20, {"R4"}});
  plan.stations.push_back({"R4", 5, 2, 50});
  plan.stations.push_back({"R1", 1, 2, 10});
  plan.waiting = {{10, 10}, {40, 10}};

  std::vector<std::string> lines;
  games::rachel::SpaSim sim(plan, [&](const std::string& line) { lines.push_back(line); });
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
  CHECK(sim.end() == games::rachel::SpaEnd::Win);
  CHECK(sim.takeEnd() == games::rachel::SpaEnd::Win);
  CHECK(sim.takeEnd() == games::rachel::SpaEnd::None);
  sim.tick(10);  // paused: the win is not repeated and the clock does not move
  CHECK(sim.time() == doctest::Approx(4.05));
  CHECK(sim.end() == games::rachel::SpaEnd::Win);

  int wins = 0, busy = 0, mismatch = 0;
  for (const std::string& line : lines) {
    wins += line.find("[rachel] win ") == 0;
    busy += line.find("[rachel] busy R4 rejected client 1") != std::string::npos;
    mismatch += line.find("[rachel] mismatch R1 rejected client 0") != std::string::npos;
  }
  CHECK(wins == 1);
  CHECK(busy == 1);
  CHECK(mismatch == 1);

  games::rachel::SpaLevelPlan failPlan;
  failPlan.goals.clients = 3;
  failPlan.goals.karma = 350;
  failPlan.daySeconds = 5;
  failPlan.clients.push_back({1, 10, {"R4"}});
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
