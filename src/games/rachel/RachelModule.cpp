#include "games/rachel/RachelModule.h"

#include <filesystem>
#include <system_error>

#include "assets/AssetFS.h"
#include "platform/PathUtil.h"

namespace choco::games::rachel {
namespace {

// Rachel's Retreat (iWin / Next Game, Playground SDK, Lua 5.1 scripts). M0 stub: the module is registered, claims the
// game's tree and refuses a folder without its archive; it binds no game natives or window types yet, so the boot
// gets only what the engine core gives every game.
class RachelModule : public script::GameModule {
 public:
  const script::GameProfile& profile() const override {
    static const script::GameProfile p{
        .id = "rachel",
        .userDirName = "RachelsRetreat",
        .closeGlobal = "",
        .closeRequest = "",
        .quitDialog = "",
        .exitSave = "",
        .windowTitle = "Rachel's Retreat",
        .versionFromTitle = false,
        .pauseDialogOnFocusLoss = false,
        .quirks = {},
        .travelGlobal = "",
        .quitGlobal = "",
        .runViews = {},
        .volumeDefaults = {750, 750, 750},
        .typingSound = {},
        .bootCursor = "",
        .unicodeFields = {},
        .mainloop = "scripts/mainloop.lua",
        .stringsPath = "strings.xml"};
    return p;
  }
  // settings.xml in assets.pfp: <game>Rachel's Retreat</game>.
  bool claims(const assets::AssetFS&, const std::string& settingsGame, std::string& why) const override {
    if (settingsGame != "Rachel's Retreat") return false;
    why = "settings.xml game=Rachel's Retreat";
    return true;
  }
  // The game ships its whole tree in one archive; loose files alone are not an install.
  std::string refuseAssets(const assets::AssetFS& fs) const override {
    std::error_code ec;
    const std::filesystem::path pfp = platform::pathFromUtf8(fs.assetsRoot()) / "assets.pfp";
    if (!std::filesystem::is_regular_file(pfp, ec))
      return "Rachel's Retreat: no assets.pfp in '" + fs.assetsRoot() +
             "' (pass --assets <install>/assets, the folder that holds assets.pfp)";
    if (!fs.exists(profile().mainloop))
      return "Rachel's Retreat: '" + fs.assetsRoot() + "' has assets.pfp but no " + profile().mainloop;
    return {};
  }
  void attach(script::ScriptContext&) const override {}
  void registerStubs(lua_State*, script::ScriptContext&) const override {}
  void registerNatives(lua_State*, script::ScriptContext&) const override {}
  void registerWindowTypes(lua_State*, script::ScriptContext&) const override {}
};

}  // namespace

const script::GameModule& module() {
  static const RachelModule m;
  return m;
}

}  // namespace choco::games::rachel
