#pragma once

// The game controller (docs/re/rachel-menu.md section 3): the singleton at 0x7fb658 that owns every screen and moves
// between them through a table of {from, to, event, handler} transitions. Natives post events to it (OnPlay posts 2); an
// event with no row for the current state is dropped. The GameWindow owns it and ticks it once per frame.

#include <memory>
#include <string>
#include <vector>

#include "games/rachel/LevelGoals.h"
#include "games/rachel/SpaLevel.h"
#include "gfx/Renderer.h"

namespace choco::script {
struct ScriptContext;
}

namespace choco::games::rachel {

class LevelScreen;
class MainMenuScreen;
class SceneScreen;

class GameController {
 public:
  explicit GameController(script::ScriptContext& ctx);
  ~GameController();
  GameController(const GameController&) = delete;
  GameController& operator=(const GameController&) = delete;

  int state() const { return state_; }
  // PostEvent (0x476600): the first row whose `from` is the current state and whose event matches moves to `to` and runs
  // its handler, which may post the next event at once. Logs `[rachel] fsm <from> -(<event>)-> <to>`.
  void postEvent(int event);
  // The controller update (0x478050): in state 0 it waits 200 ms and builds the menu (state 1); then it finishes a texture
  // load the menu asked for and ticks the active screen.
  void update(double nowMs);

  SceneScreen* active() const { return active_; }
  MainMenuScreen* mainMenu() const { return menu_.get(); }
  SceneScreen* mapScreen() const { return map_.get(); }
  // The level OnLevelDown selected. Empty until a level starts. M4 reads this after the pre-level Start button.
  const std::string& location() const { return location_; }
  const std::string& level() const { return level_; }

  // ---- the Lua callbacks the controller and its screens bind ----
  void onTexturesLoadingStart();
  void onSkipComics();
  // OnCloseFinalScreen(0|1): continue → map (event 4) or main menu (event 0xa). endornot was written on the
  // final win before scene_08 (FUN_00478e40).
  void onCloseFinalScreen(int choice);
  void onTrophyRoomClose() { postEvent(0x11); }
  // OnTrophiesButtonDown: menu posts 0xf, map posts 0x10, level posts 0xe (FSM rows in rachel-menu.md §3.3).
  void onTrophiesButtonDown();
  // OnLevelDown(id): id is location0Nlevel0M. A locked level is logged and does not post 0xb.
  void onLevelDown(const std::string& id);
  // OnContinueButtonDown: the map's play button, at the saved last_location / last_level.
  // A mid-day snapshot skips the pre-level dialog and resumes the day (OnBeginLevelFromPrefs).
  void onContinue();
  // The level GUI's Menu button. A day still on the clock is snapshotted; a resolved day is not.
  void onLeaveToMap();
  // OnBuyRetreatButtunClick: buying a retreat, not starting a level.
  void onBuyRetreat();
  // OnStartLevel: the pre-level dialog's start button. Hands the selection off once and starts the spa.
  void onStartLevel();
  // The result dialogs: retry resets the spa; Win and OnExit return to the map, which stops the clock.
  // Win writes the level flag, the offline hiscore (first clear only) and leaves Continue on this level. A better
  // guru crown upgrades prefs (`guru_<location><level>` / `guru_awards`) on replay without re-paying the hiscore.
  void onRetry();
  void onWin();
  void onExitLevel();
  // Scene natives: OnGongDown sends Ready clients; DownClosedTimer finishes after minimum goals.
  void onGongDown();
  void onDownClosedTimer();
  // BUILD tab: select a station type or platform, then click a scene cell.
  void onClickBuildTab();
  void onStationButtonDown(const std::string& type);
  void onDownPlatformButton();
  void onUpPlatformButton();
  void onClickImproveTab();
  void onClickHireTab();
  void onHireWorkmanDown();
  void onHireAssistantDown();
  void onRushSeat();
  void onPlaceButtonDown(const std::string& placeId);
  void onFixButtonDown();
  void onCleanButtonDown();
  void onFurnitureChair(const std::string& id, const std::string& tier);
  void onFurnitureTable(const std::string& id, const std::string& tier);
  void onDrinkDown(const std::string& deviceId);
  void onClickDrinkDevice(DrinkKind kind);
  void onEndWorkDrink(DrinkKind kind);
  void onCushionClick(const std::string& seatId);
  void onSkipNirvana();
  void onToNirvanaRoom();
  void onExitFromNirvana();
  void onCrystalClick();
  std::string levelSummary() const;
  // InitPreLevelWindow: fills the open pre-level dialog from the selected level.
  void initPreLevelWindow();

  void draw(gfx::Renderer& r, gfx::PointF origin, float alpha) const;

 private:
  struct Row {
    int from, to, event;
    void (GameController::*handler)(int from, int to);
    unsigned address;  // the original handler, for the log
  };
  void buildMenu();
  void createMapAndLoading();
  void swapTo(SceneScreen* s);
  // Swaps `next` in and puts it in `slot`; the screen it replaces lives until the next update, as a script of its scene
  // may still be on the stack.
  void replace(std::unique_ptr<SceneScreen>& slot, std::unique_ptr<SceneScreen> next);
  SceneScreen* sceneScreen(std::unique_ptr<SceneScreen>& slot, const char* className, const std::string& path);
  // The handlers, by original address.
  void play(int from, int to);          // 0x477770
  void introComic(int from, int to);    // 0x477670
  void toMap(int from, int to);         // 0x476690 and 0x4767a0
  void toMenu(int from, int to);        // 0x4766f0
  void endingComic(int from, int to);   // 0x4778f0
  void trophyRoom(int from, int to);    // 0x477a60
  void closeTrophies(int from, int to); // 0x477af0
  void finalScreen(int from, int to);   // 0x477b60
  void startLevel(int from, int to);    // 0x476800: CanlLevelScreen, then the pre-level dialog
  void notYet(int from, int to);        // the level-result rows (M4)
  void refreshMap();
  // Trophy Room: grant prefs we can verify, show earned shelf icons (`_bridge` …).
  void refreshTrophies();
  void openPreLevel();
  void beginSpa(bool resume);
  // First visit to location 1–4 level 0: location intro comic (FUN_00476c30), then OnSkipComics → level.
  void showLocationComic(int location);
  void continueAfterLocationComic();
  // True when prefs mark the campaign ended (endornot=2). Skips ending re-fire on Roman L10 replay.
  bool campaignEnded() const;
  // True when profiles/<user>/spa_level.txt is a mid-day snapshot of this location and level.
  bool hasMidDaySnapshot(int location, int level) const;
  // Bamboo Island level 1 is always open. A later level opens when the previous one is won. The next retreat
  // opens when the previous retreat's last level (index 9) is won. That last step is not reached by winning level 1.
  bool levelOpen(int location, int level) const;
  bool levelDone(int location, int level) const;
  // last_location / last_level / endornot / <location>_is_played, under the current user's prefs.
  void saveContinue();
  bool putPref(const std::string& key, const std::string& value);
  // `text` is the dialog label plus the payout ("GOLD! +75"). Logged again the next time the menu is built.
  void saveGuru(const std::string& flag, const std::string& text);
  void noteSavedGuru();
  // configs/config.xml, read once. Goals of location0N / level0M.
  LevelGoals goalsOf(int location, int level);

  script::ScriptContext& ctx_;
  std::vector<Row> table_;
  const Row* running_ = nullptr;  // the row whose handler runs (for notYet's log)
  int state_ = 0;
  double now_ = 0, last_ = -1, bootWait_ = 0;
  std::string location_, level_;  // +0x1010, +0x1014: empty until a level is chosen
  bool handedOff_ = false;        // OnStartLevel runs its handoff once per start
  bool resumeSnapshot_ = false;   // Continue found a mid-day file; startLevel resumes it instead of the pre-level dialog
  std::string configXml_;
  bool configRead_ = false;
  std::unique_ptr<MainMenuScreen> menu_;
  std::unique_ptr<SceneScreen> map_, loading_, comics_, trophies_, final_, levelScreen_;
  LevelScreen* spa_ = nullptr;  // the level screen while it is the one in levelScreen_, else null
  std::vector<std::unique_ptr<SceneScreen>> retired_;
  SceneScreen* active_ = nullptr;
};

}  // namespace choco::games::rachel
