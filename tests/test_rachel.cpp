// The Rachel's Retreat module stub (port/DECISIONS.md M0): registration, detection, the assets.pfp requirement.
#include <doctest/doctest.h>

#include <filesystem>
#include <fstream>
#include <string>

#include "assets/AssetFS.h"
#include "games/Registry.h"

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

  const std::filesystem::path empty = std::filesystem::path(CHOCO_TEST_OUT) / "rachel_empty";
  std::filesystem::remove_all(empty);
  std::filesystem::create_directories(empty);
  assets::AssetFS none(empty.string(), "");
  REQUIRE(none.ok());
  CHECK_FALSE(m->refuseAssets(none).empty());
}
