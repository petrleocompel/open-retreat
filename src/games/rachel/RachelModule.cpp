#include "games/rachel/RachelModule.h"

#include <algorithm>
#include <filesystem>
#include <iterator>
#include <memory>
#include <system_error>
#include <vector>

#include "assets/AssetFS.h"
#include "audio/Prefs.h"
#include "games/rachel/AudioEvents.h"
#include "games/rachel/RachelWorld.h"
#include "games/rachel/ui/GameWindow.h"
#include "games/rachel/ui/MainMenuScreen.h"
#include "games/rachel/ui/MutantButton.h"
#include "platform/PathUtil.h"
#include "sdk/Users.h"
#include "script/AudioBridge.h"
#include "script/Loaders.h"
#include "script/ScriptHost.h"
#include "script/Stubs.h"
#include "ui/VolumeSliders.h"
#include "ui/widgets/InputWidgets.h"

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

void trophiesButton(ScriptContext& ctx) {
  if (auto* game = controller(ctx)) game->onTrophiesButtonDown();
}

void trophyRoomClose(ScriptContext& ctx) {
  if (auto* game = controller(ctx)) game->onTrophyRoomClose();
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

void buyRetreatButton(ScriptContext& ctx) {
  // buy_location_dialog1.lua — same map purchase path as OnBuyRetreatButtunClick.
  buyRetreat(ctx);
}

void initBuyLocation0(ScriptContext& ctx) {
  ctx.log.write("[rachel] InitBuyLocationDialog0 (insufficient-funds / continue-to-map)");
}

void initBuyLocation1(ScriptContext& ctx) {
  ctx.log.write("[rachel] InitBuyLocationDialog1 (buy-retreat offer; cost_locations)");
}

void initOpenNewRetreat(ScriptContext& ctx) {
  ctx.log.write("[rachel] InitOpenNewRetreatDialog");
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

void gongDown(ScriptContext& ctx) {
  if (auto* game = controller(ctx)) game->onGongDown();
}

void downClosedTimer(ScriptContext& ctx) {
  if (auto* game = controller(ctx)) game->onDownClosedTimer();
}

void clickBuildTab(ScriptContext& ctx) {
  if (auto* game = controller(ctx)) game->onClickBuildTab();
}

void stationButtonDown(ScriptContext& ctx, std::string type) {
  if (auto* game = controller(ctx)) game->onStationButtonDown(type);
}

void downPlatformButton(ScriptContext& ctx, std::string) {
  if (auto* game = controller(ctx)) game->onDownPlatformButton();
}

void upPlatformButton(ScriptContext& ctx, std::string) {
  if (auto* game = controller(ctx)) game->onUpPlatformButton();
}

void clickImproveTab(ScriptContext& ctx) {
  if (auto* game = controller(ctx)) game->onClickImproveTab();
}

void clickHireTab(ScriptContext& ctx) {
  if (auto* game = controller(ctx)) game->onClickHireTab();
}

void hireWorkmanDown(ScriptContext& ctx) {
  if (auto* game = controller(ctx)) game->onHireWorkmanDown();
}

void hireAssistantDown(ScriptContext& ctx) {
  if (auto* game = controller(ctx)) game->onHireAssistantDown();
}

void rushSeat(ScriptContext& ctx) {
  if (auto* game = controller(ctx)) game->onRushSeat();
}

void placeButtonDown(ScriptContext& ctx, std::string placeId, std::string) {
  if (auto* game = controller(ctx)) game->onPlaceButtonDown(placeId);
}

void fixButtonDown(ScriptContext& ctx, std::string) {
  if (auto* game = controller(ctx)) game->onFixButtonDown();
}

void cleanButtonDown(ScriptContext& ctx, std::string) {
  if (auto* game = controller(ctx)) game->onCleanButtonDown();
}

void furnitureChair(ScriptContext& ctx, std::string id, std::string tier) {
  if (auto* game = controller(ctx)) game->onFurnitureChair(id, tier);
}

void furnitureTable(ScriptContext& ctx, std::string id, std::string tier) {
  if (auto* game = controller(ctx)) game->onFurnitureTable(id, tier);
}

void drinkDown(ScriptContext& ctx, std::string deviceId) {
  if (auto* game = controller(ctx)) game->onDrinkDown(deviceId);
}

void clickWaterDevice(ScriptContext& ctx) {
  if (auto* game = controller(ctx)) game->onClickDrinkDevice(DrinkKind::Water);
}

void clickJuiceDevice(ScriptContext& ctx) {
  if (auto* game = controller(ctx)) game->onClickDrinkDevice(DrinkKind::Juice);
}

void clickTeaDevice(ScriptContext& ctx) {
  if (auto* game = controller(ctx)) game->onClickDrinkDevice(DrinkKind::Tea);
}

void endWorkJuice(ScriptContext& ctx) {
  if (auto* game = controller(ctx)) game->onEndWorkDrink(DrinkKind::Juice);
}

void endWorkTea(ScriptContext& ctx) {
  if (auto* game = controller(ctx)) game->onEndWorkDrink(DrinkKind::Tea);
}

void cushionClick(ScriptContext& ctx, std::string seatId) {
  if (auto* game = controller(ctx)) game->onCushionClick(seatId);
}

void skipRoom(ScriptContext& ctx) {
  if (auto* game = controller(ctx)) game->onSkipNirvana();
}

void toNirvanaRoom(ScriptContext& ctx) {
  if (auto* game = controller(ctx)) game->onToNirvanaRoom();
}

void exitFromNirvana(ScriptContext& ctx) {
  if (auto* game = controller(ctx)) game->onExitFromNirvana();
}

void crystalClick(ScriptContext& ctx) {
  if (auto* game = controller(ctx)) game->onCrystalClick();
}

void winLevel(ScriptContext& ctx) {
  if (auto* game = controller(ctx)) game->onWin();
}

void exitLevel(ScriptContext& ctx) {
  if (auto* game = controller(ctx)) game->onExitLevel();
}

void leaveToMap(ScriptContext& ctx) {
  if (auto* game = controller(ctx)) game->onLeaveToMap();
}

void ignore(ScriptContext&) {}

// TClient / TBody scene out_scripts (sidet sit-down, vstat stand-up, station enter). SpaSim owns
// seating math; these only clear lua-errors and log for R16 parity harnesses.
void sidetChairCompleted(ScriptContext& ctx, std::string clientId) {
  ctx.log.write("[rachel] OnSidetChairCompleted " + clientId);
}

void vstatChairCompleted(ScriptContext& ctx, std::string clientId) {
  ctx.log.write("[rachel] OnVstatChairCompleted " + clientId);
}

void enterClientToStation(ScriptContext& ctx, std::string stationId) {
  ctx.log.write("[rachel] OnEnterClientToStation " + stationId);
}

void sidetCompleted(ScriptContext& ctx, std::string id) {
  ctx.log.write("[rachel] OnSidetCompleted " + id);
}

void vstatCompleted(ScriptContext& ctx, std::string id) {
  ctx.log.write("[rachel] OnVstatCompleted " + id);
}

bool sameText(ScriptContext&, const std::string& a, const std::string& b) { return a == b; }

void queueLua(ScriptContext& ctx, const std::string& code) {
  if (ctx.host) ctx.host->runString(code);
}

void optionsButton(ScriptContext& ctx) {
  std::string sound = "750", music = "750";
  if (ctx.users) {
    sound = ctx.users->pref("soundlevel", "750");
    music = ctx.users->pref("musiclevel", "750");
  }
  ctx.log.write("[rachel] options sound=" + sound + " music=" + music);
  queueLua(ctx, "table.insert(gCommandQueue, function() DoModal('scripts/options.lua') end)");
}

void choosePlayer(ScriptContext& ctx) {
  ctx.log.write("[rachel] choose player");
  queueLua(ctx, "table.insert(gCommandQueue, function() DoModal('scripts/chooseplayer.lua') end)");
}

void exitButton(ScriptContext& ctx) {
  ctx.log.write("[rachel] quit ask");
  queueLua(ctx, "table.insert(gCommandQueue, assert(loadfile('scripts/quitverify.lua')))");
}

// chooseplayer.lua's user_list. Rows are click targets; the OK button reads the selected index.
class UserListWindow : public ui::Window {
 public:
  explicit UserListWindow(ui::WindowManager& wm) : ui::Window(wm) {}
  std::string_view typeName() const override { return "ListBox"; }
  void add(std::string text) { items_.push_back(std::move(text)); }
  void clear() {
    items_.clear();
    selected_ = 0;
  }
  void erase(int index) {
    if (index < 0 || index >= static_cast<int>(items_.size())) return;
    items_.erase(items_.begin() + index);
    if (selected_ >= static_cast<int>(items_.size())) selected_ = std::max(0, static_cast<int>(items_.size()) - 1);
  }
  int selected() const { return selected_; }
  void select(int index) {
    if (items_.empty()) {
      selected_ = 0;
      return;
    }
    selected_ = std::max(0, std::min(index, static_cast<int>(items_.size()) - 1));
  }
  bool onMouseDown(int, int y) override {
    if (items_.empty()) return true;
    const int row = y / kRow;
    if (row >= 0 && row < static_cast<int>(items_.size())) {
      selected_ = row;
      manager().log("[rachel] user list select " + std::to_string(selected_) + " " + items_[static_cast<std::size_t>(selected_)]);
    }
    return true;
  }
  std::string detail() const override {
    std::string s = " items=" + std::to_string(items_.size()) + " selected=" + std::to_string(selected_);
    if (selected_ >= 0 && selected_ < static_cast<int>(items_.size()))
      s += " \"" + items_[static_cast<std::size_t>(selected_)] + "\"";
    return s;
  }

 private:
  static constexpr int kRow = 32;
  std::vector<std::string> items_;
  int selected_ = 0;
};

UserListWindow* userList(ScriptContext& ctx, const std::string& name) {
  return dynamic_cast<UserListWindow*>(ctx.wm.findInChain(name));
}

void addItem(ScriptContext& ctx, std::string name, std::string text) {
  if (UserListWindow* list = userList(ctx, name)) list->add(std::move(text));
  else ctx.log.write("[rachel] AddItem: no list '" + name + "'");
}

void deleteItem(ScriptContext& ctx, std::string name, int index) {
  UserListWindow* list = userList(ctx, name);
  if (!list) {
    ctx.log.write("[rachel] DeleteItem: no list '" + name + "'");
    return;
  }
  if (index < 0) list->clear();
  else list->erase(index);
}

double selectedItem(ScriptContext& ctx, std::string name) {
  if (UserListWindow* list = userList(ctx, name)) return list->selected();
  ctx.log.write("[rachel] GetSelectedItem: no list '" + name + "'");
  return 0;
}

void setSelectedItem(ScriptContext& ctx, std::string name, int index) {
  if (UserListWindow* list = userList(ctx, name)) list->select(index);
  else ctx.log.write("[rachel] SetSelectedItem: no list '" + name + "'");
}

void setStateToScene(ScriptContext& ctx, std::string object, std::string state) {
  if (RachelWorld* world = worldOf(ctx)) world->setObjectState(object, state);
}

// Options OK calls SaveVolumes. The sliders already apply live through the engine volume hook; this stores them
// for the current user and marks the profile dirty so a confirmed exit flushes.
void saveVolumes(ScriptContext& ctx) {
  if (ctx.users)
    for (const ui::VolumeSlider& row : ui::kVolumeSliders)
      if (auto* slider = dynamic_cast<ui::SliderWindow*>(ctx.wm.findInChain(row.name)))
        ctx.users->setPref(row.pref, std::to_string(audio::perMilleFromLevel(slider->value())));
  applyAudioPrefs(ctx);
  ctx.gameStateTouched = true;
  std::string sound = "750", music = "750";
  if (ctx.users) {
    sound = ctx.users->pref("soundlevel", "750");
    music = ctx.users->pref("musiclevel", "750");
  }
  ctx.log.write("[rachel] volumes sound=" + sound + " music=" + music);
}

void skipComics(ScriptContext& ctx) {
  if (auto* game = controller(ctx)) game->onSkipComics();
}

void closeFinalScreen(ScriptContext& ctx, int choice) {
  if (auto* game = controller(ctx)) game->onCloseFinalScreen(choice);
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
function RachelNotQuitting()
  return false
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
        .closeGlobal = "RachelNotQuitting",
        .closeRequest = "table.insert(gCommandQueue, assert(loadfile('scripts/quitverify.lua')))",
        .quitDialog = "scripts/yesno_for_quit.lua",
        .exitSave = "DebugOut('[rachel] prefs flushed')",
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

  std::unique_ptr<const audio::EventTable> makeAudioEvents(const assets::AssetFS& fs) const override {
    return cadiAudioEvents(fs);
  }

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
    script::bind<closeFinalScreen>(L, ctx, "OnCloseFinalScreen");
    script::bind<returnToMenu>(L, ctx, "OnMainButtonDown");
    script::bind<returnToMenu>(L, ctx, "ReturnToMainMenu");
    script::bind<trophiesButton>(L, ctx, "OnTrophiesButtonDown");
    script::bind<trophyRoomClose>(L, ctx, "OnTrophyRoomClose");
    script::bind<levelDown>(L, ctx, "OnLevelDown");
    script::bind<continueLevel>(L, ctx, "OnContinueButtonDown");
    script::bind<buyRetreat>(L, ctx, "OnBuyRetreatButtunClick");
    script::bind<buyRetreatButton>(L, ctx, "OnBuyRetreatButton");
    script::bind<initBuyLocation0>(L, ctx, "InitBuyLocationDialog0");
    script::bind<initBuyLocation1>(L, ctx, "InitBuyLocationDialog1");
    script::bind<initOpenNewRetreat>(L, ctx, "InitOpenNewRetreatDialog");
    script::bind<startLevel>(L, ctx, "OnStartLevel");
    script::bind<initPreLevel>(L, ctx, "InitPreLevelWindow");
    script::bind<retryLevel>(L, ctx, "OnRetry");
    script::bind<gongDown>(L, ctx, "OnGongDown");
    script::bind<downClosedTimer>(L, ctx, "DownClosedTimer");
    script::bind<clickBuildTab>(L, ctx, "OnClickBildTab");
    script::bind<stationButtonDown>(L, ctx, "OnStationButtonDown");
    script::bind<downPlatformButton>(L, ctx, "OnDownPlatformButton");
    script::bind<upPlatformButton>(L, ctx, "OnUpPlatformButton");
    script::bind<clickImproveTab>(L, ctx, "OnClickImproveTab");
    script::bind<clickHireTab>(L, ctx, "OnClickHireTab");
    script::bind<hireWorkmanDown>(L, ctx, "OnHireWorkmanDown");
    script::bind<hireAssistantDown>(L, ctx, "OnHireAssistantDown");
    script::bind<rushSeat>(L, ctx, "OnRushSeat");
    script::bind<placeButtonDown>(L, ctx, "OnPlaceButtonDown");
    script::bind<fixButtonDown>(L, ctx, "OnFixButtonDown");
    script::bind<cleanButtonDown>(L, ctx, "OnCleanButtonDown");
    script::bind<furnitureChair>(L, ctx, "OnFurnitureChair");
    script::bind<furnitureTable>(L, ctx, "OnFurnitureTable");
    script::bind<drinkDown>(L, ctx, "OnDrinkDown");
    script::bind<clickWaterDevice>(L, ctx, "OnClickWaterDevice");
    script::bind<clickJuiceDevice>(L, ctx, "OnClickJuiceDevice");
    script::bind<clickTeaDevice>(L, ctx, "OnClickTeaDevice");
    script::bind<endWorkJuice>(L, ctx, "OnEndWorkJuice");
    script::bind<endWorkTea>(L, ctx, "OnEndWorkTea");
    script::bind<cushionClick>(L, ctx, "OnCushionClick");
    script::bind<skipRoom>(L, ctx, "SkipRoom");
    script::bind<skipRoom>(L, ctx, "OnSkipNirvana");
    script::bind<toNirvanaRoom>(L, ctx, "OnToNirvanaRoom");
    script::bind<exitFromNirvana>(L, ctx, "OnExitFromNirvana");
    script::bind<crystalClick>(L, ctx, "OnCrystalClick");
    script::bind<sidetChairCompleted>(L, ctx, "OnSidetChairCompleted");
    script::bind<vstatChairCompleted>(L, ctx, "OnVstatChairCompleted");
    script::bind<enterClientToStation>(L, ctx, "OnEnterClientToStation");
    script::bind<sidetCompleted>(L, ctx, "OnSidetCompleted");
    script::bind<vstatCompleted>(L, ctx, "OnVstatCompleted");
    script::bind<winLevel>(L, ctx, "Win");
    script::bind<exitLevel>(L, ctx, "OnExit");
    script::bind<leaveToMap>(L, ctx, "OnExitToMap");
    script::bind<exitLevel>(L, ctx, "OnToMap");
    script::bind<exitLevel>(L, ctx, "ReturnToMap");
    script::bind<sameText>(L, ctx, "isEqual");
    script::bind<optionsButton>(L, ctx, "OnOptionsButtonDown");
    script::bind<choosePlayer>(L, ctx, "OnChosePlayer");
    script::bind<exitButton>(L, ctx, "OnExitButtonDown");
    script::bind<addItem>(L, ctx, "AddItem");
    script::bind<deleteItem>(L, ctx, "DeleteItem");
    script::bind<selectedItem>(L, ctx, "GetSelectedItem");
    script::bind<setSelectedItem>(L, ctx, "SetSelectedItem");
    script::bind<setStateToScene>(L, ctx, "SetStateToScene");
    script::bind<saveVolumes>(L, ctx, "SaveVolumes");
    for (const char* name :
         {"OnLevelMouseIn",
          "OnLevelMouseOut",
          "OnInfoMouseIn",
          "OnInfoMouseOut",
          "OnInfoPlayButtonDown",
          "ShowLevelInfo",
          "LocationExpanded",
          "LocationCollapsed",
          "EndLevelAnimStageCompleted",
          "OpenStartBuildings",
          "OnBuildButtonDown",
          "OnBuyStationSoothers",
          "OnBuyPowerButton",
          "OnBuyWaterButton",
          "OnUpgrade",
          "OnUpgradeHide",
          "OnUpgradeShow",
          "OnStationWindowAppear",
          "OnStationWindowDiappear",
          "OnStationWindowShow",
          "OnStationNormal",
          "OnStationClick",
          "OnStartTabsMoveTop",
          "OnStartTabsMoveDown",
          "OnScrollLeft",
          "OnScrollRight",
          "OnGoalStarComplete",
          "OnTextEffectCompleted",
          "OnCompliteBonusEffect",
          "OnCloseFireMessage",
          "OnShowFireMessage",
          "OnInterMessageButtonDown",
          "OnPlatformBuilded",
          "OnStationCompleted",
          "OnStationPlaceCompleted",
          "OnSubTaskComplited",
          "OnTaskComplited",
          // Sit/serve / panel chrome out_scripts (SpaSim keeps click authority; hitTest stays off).
          "OnStartDrink",
          "OnEndDrink",
          "OnCompliteDeleteMask",
          "OnEndMakeMask",
          "OnCompliteEmotionSplash",
          "OnBTRachelToClient",
          "OnCompliteNirvanaEffect",
          "OnShowLotus",
          "OnStartWaitCrown",
          "OnClientClick",
          "OnCorruptClick",
          "OnWhattodoClick",
          "OnSmallClick",
          "OnBigClick",
          "OnSplashClick",
          "OnAppearTrophyAward",
          "OnDiappearTrophyAward",
          "OnTrophyViewComplete",
          "OnGuruAwardDisappeared",
          "OnCompliteMultiplyEffect",
          "OnCrystalActive",
          "OnCrystalPassive",
          "OnOut0FromPlace",
          "OnOut1FromPlace",
          "OnShowdStarEffect",
          "OnTimeTutorialTips"})
      script::bind<ignore>(L, ctx, name);
  }

  void registerWindowTypes(lua_State* L, ScriptContext& ctx) const override {
    for (const char* name : kWindowTypes) script::addWindowType(L, ctx, name);
    ctx.wm.addWindowType("GameWindow", [&ctx](ui::WindowManager& wm) { return std::make_unique<GameWindow>(wm, ctx); });
    ctx.wm.addWindowType("CMutantButton", [&ctx](ui::WindowManager& wm) { return std::make_unique<MutantButton>(wm, ctx); });
    // options.lua's volume rows are SoundSliders named sfxlevelslider / musiclevelslider. OptionsWindow and
    // SaveVolumes store them; the live level is the engine volume hook, and CADI playback uses those levels.
    ctx.wm.addWindowType("SoundSlider", [](ui::WindowManager& wm) { return std::make_unique<ui::SliderWindow>(wm); });
    ctx.wm.addWindowType("ListBox", [](ui::WindowManager& wm) { return std::make_unique<UserListWindow>(wm); });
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
