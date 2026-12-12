#include "games/rachel/RachelModule.h"

#include <filesystem>
#include <iterator>
#include <memory>
#include <system_error>

#include "assets/AssetFS.h"
#include "games/rachel/RachelWorld.h"
#include "games/rachel/ui/GameWindow.h"
#include "games/rachel/ui/MainMenuScreen.h"
#include "games/rachel/ui/MutantButton.h"
#include "platform/PathUtil.h"
#include "script/Loaders.h"
#include "script/ScriptHost.h"
#include "script/Stubs.h"

namespace choco::games::rachel {
namespace {

using script::Ret;
using script::ScriptContext;

constexpr script::StubRow kStubs[] = {
#define STUB(name, ret, args) {name, ret, args},
#define WINDOW_TYPE(name)
#define API_NAME(name)
#include "games/rachel/generated/Stubs_rachel.inc"
#undef STUB
#undef WINDOW_TYPE
#undef API_NAME
};

constexpr const char* kWindowTypes[] = {
#define STUB(name, ret, args)
#define WINDOW_TYPE(name) name,
#define API_NAME(name)
#include "games/rachel/generated/Stubs_rachel.inc"
#undef STUB
#undef WINDOW_TYPE
#undef API_NAME
};

// Textures load on demand. The shipped splash has no movie, so DisplaySplash uses the still image.
void noOp(ScriptContext&) {}
bool noMovie(ScriptContext&) { return false; }

bool windowExists(ScriptContext& ctx, const std::string& name) { return ctx.wm.findInChain(name) != nullptr; }
bool disabled(ScriptContext& ctx, const std::string& name) {
  const ui::Window* window = ctx.wm.findInChain(name);
  return window && !window->shown();
}

GameController* controller(ScriptContext& ctx) {
  RachelWorld* world = worldOf(ctx);
  GameWindow* window = world ? world->gameWindow() : nullptr;
  return window ? &window->controller() : nullptr;
}

void startLoading(ScriptContext& ctx) {
  if (auto* game = controller(ctx)) game->onTexturesLoadingStart();
}

void showPlayer(ScriptContext& ctx) {
  if (auto* game = controller(ctx); game && game->mainMenu()) game->mainMenu()->showPlayer();
}

void play(ScriptContext& ctx) {
  if (auto* game = controller(ctx)) game->postEvent(2);
}

void returnToMenu(ScriptContext& ctx) {
  if (auto* game = controller(ctx)) game->postEvent(0xa);
}

void levelDown(ScriptContext& ctx, std::string id) {
  if (auto* game = controller(ctx)) game->onLevelDown(id);
}

void continueLevel(ScriptContext& ctx) {
  if (auto* game = controller(ctx)) game->onContinue();
}

void buyRetreat(ScriptContext& ctx) {
  if (auto* game = controller(ctx)) game->onBuyRetreat();
}

void startLevel(ScriptContext& ctx) {
  if (auto* game = controller(ctx)) game->onStartLevel();
}

void initPreLevel(ScriptContext& ctx) {
  if (auto* game = controller(ctx)) game->initPreLevelWindow();
}

void retryLevel(ScriptContext& ctx) {
  if (auto* game = controller(ctx)) game->onRetry();
}

void winLevel(ScriptContext& ctx) {
  if (auto* game = controller(ctx)) game->onWin();
}

void exitLevel(ScriptContext& ctx) {
  if (auto* game = controller(ctx)) game->onExitLevel();
}

void ignore(ScriptContext&) {}

bool sameText(ScriptContext&, const std::string& a, const std::string& b) { return a == b; }

void skipComics(ScriptContext& ctx) {
  if (auto* game = controller(ctx)) game->onSkipComics();
}

// SDK 5 names for the existing edit control and the SDK's shared visible/enabled bit.
// Queue the name dialog on Main so DoModal can yield without crossing a C call.
constexpr char kRachelGlobals[] = R"lua(
function CustomTextEdit(t)
  t.enablewindow = t.SetWindowVisible or t.enablewindow
  return TextEdit(t)
end
SetWindowVisible = EnableWindow
function DisabledButton(name, disabled)
  EnableWindow(name, not disabled)
end
function OnCheckPlayer()
  table.insert(gCommandQueue, function()
    if GetNumUsers() == 0 then
      gEnterNameValue = ""
      isStartUpUser = true
      local name = DoModal("scripts/entername.lua")
      isStartUpUser = false
      if name then
        CreateNewUser(name)
        MMPlayerChoices()
      end
    end
  end)
end
)lua";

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
        .bootCursor = "cursor/cursor",
        .unicodeFields = {{"nameedit", "kIllegalNameChars"}},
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
  void attach(ScriptContext& ctx) const override { ctx.gameState = std::make_unique<RachelWorld>(ctx); }

  void registerStubs(lua_State* L, ScriptContext& ctx) const override {
    script::registerStubRows(L, ctx, kStubs, std::size(kStubs));
  }

  void registerNatives(lua_State* L, ScriptContext& ctx) const override {
    script::bind<noOp>(L, ctx, "LoaderReset");
    script::bind<noOp>(L, ctx, "StopMovie");
    for (const char* name : {"StartMovie", "_StartMovie", "IsMoviePlaying", "_IsMoviePlaying"})
      script::bind<noMovie>(L, ctx, name);
    script::bind<windowExists>(L, ctx, "IsWindowExists");
    script::bind<disabled>(L, ctx, "isDisabled");
    script::bind<startLoading>(L, ctx, "OnTexturesLoadingStart");
    script::bind<showPlayer>(L, ctx, "MMPlayerChoices");
    script::bind<showPlayer>(L, ctx, "SetWelcomeName");
    script::bind<play>(L, ctx, "OnPlay");
    script::bind<skipComics>(L, ctx, "OnSkipComics");
    script::bind<returnToMenu>(L, ctx, "OnMainButtonDown");
    script::bind<returnToMenu>(L, ctx, "ReturnToMainMenu");
    script::bind<levelDown>(L, ctx, "OnLevelDown");
    script::bind<continueLevel>(L, ctx, "OnContinueButtonDown");
    script::bind<buyRetreat>(L, ctx, "OnBuyRetreatButtunClick");
    script::bind<startLevel>(L, ctx, "OnStartLevel");
    script::bind<initPreLevel>(L, ctx, "InitPreLevelWindow");
    script::bind<retryLevel>(L, ctx, "OnRetry");
    script::bind<winLevel>(L, ctx, "Win");
    script::bind<exitLevel>(L, ctx, "OnExit");
    script::bind<exitLevel>(L, ctx, "OnToMap");
    script::bind<exitLevel>(L, ctx, "ReturnToMap");
    script::bind<sameText>(L, ctx, "isEqual");
    for (const char* name : {"OnLevelMouseIn", "OnLevelMouseOut", "OnInfoMouseIn", "OnInfoMouseOut", "OnInfoPlayButtonDown",
                             "ShowLevelInfo", "LocationExpanded", "LocationCollapsed", "EndLevelAnimStageCompleted",
                             "OpenStartBuildings"})
      script::bind<ignore>(L, ctx, name);
  }

  void registerWindowTypes(lua_State* L, ScriptContext& ctx) const override {
    for (const char* name : kWindowTypes) script::addWindowType(L, ctx, name);
    ctx.wm.addWindowType("GameWindow", [&ctx](ui::WindowManager& wm) { return std::make_unique<GameWindow>(wm, ctx); });
    ctx.wm.addWindowType("CMutantButton", [&ctx](ui::WindowManager& wm) { return std::make_unique<MutantButton>(wm, ctx); });
  }

  void registerGlobals(lua_State* L, ScriptContext& ctx) const override {
    if (script::loadBuffer(L, kRachelGlobals, "rachel.lua") != 0 || lua_pcall(L, 0, 0, 0) != 0) {
      ctx.log.write(std::string("[engine-error] rachel.lua: ") + lua_tostring(L, -1));
      lua_pop(L, 1);
    }
  }
};

}  // namespace

const script::GameModule& module() {
  static const RachelModule m;
  return m;
}

}  // namespace choco::games::rachel
