// The Rachel's Retreat module stub (port/DECISIONS.md M0): registration, detection, the assets.pfp requirement.
#include <doctest/doctest.h>

#include <filesystem>
#include <fstream>
#include <string>

#include "assets/AssetFS.h"
#include "games/Registry.h"
#include "games/rachel/LevelGoals.h"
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
