#pragma once

// CanlLevelScreen once Start has closed the pre-level dialog (M4). It loads the location scene, the location GUI and
// the zone waiting points, then runs SpaSim. The simulation clock starts here, not while the pre-level dialog is up.

#include <memory>
#include <string>
#include <vector>

#include "games/rachel/ParticleRuntime.h"
#include "games/rachel/SpaLevel.h"
#include "games/rachel/ui/SceneScreen.h"

namespace choco::games::rachel {

class LevelScreen : public SceneScreen {
 public:
  explicit LevelScreen(script::ScriptContext& ctx);
  ~LevelScreen() override;

  // Reads the level out of config.xml, loads its scene and GUI, places the start stations and starts the clock.
  // `resume` reloads profiles/<user>/spa_level.txt (OnBeginLevelFromPrefs) instead of a fresh day. False leaves the
  // screen empty; the handoff log has already been written.
  bool open(const std::string& configXml, const std::string& location, const std::string& level, double nowMs, bool resume);
  void retry();
  void stop();
  // A resolved day (win or fail) must not remain a mid-day Continue. A day still on the clock is left on disk.
  void discardSnapshot();
  void deactivate() override;
  std::string summary() const;
  int karma() const;
  // The crown fillDialog scored for the open result dialog. None until that dialog is filled, and none again after retry.
  const GuruAward& guruAward() const { return award_; }

  void update(double nowMs) override;
  void draw(gfx::Renderer& r, gfx::PointF origin, float alpha) const override;
  bool mouseMove(float x, float y) override;
  bool mouseDown(float x, float y) override;
  bool mouseUp(float x, float y) override;
  // Scene natives forward here while the spa is open.
  void onGongDown();
  void onDownClosedTimer();
  void onClickBuildTab();
  void onStationButtonDown(const std::string& type);
  void onDownPlatformButton();
  void onUpPlatformButton();
  void onClickImproveTab();
  void onClickHireTab();
  void onHireWorkmanDown();
  void onHireAssistantDown();
  void rushSeat();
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
  void onCrystalClickCenter();
  // Commit live retreat equipment/purse after a win (same location, next day).
  void commitRetreat();

 private:
  void revealDrink(DrinkKind kind);
  void loadNirvanaScene(double nowMs);
  void syncNirvanaSeats();
  void setNirvanaVisible(bool on);
  std::string retreatRel() const;
  void loadOrSeedRetreat();
  void saveRetreat(const RetreatState& state);
  void showStations();
  void revealStation(const SpaStation& s);
  void revealPlatform(int cell);
  void registerPlatforms();
  void drawClients(gfx::Renderer& r, gfx::PointF origin, float alpha) const;
  void syncClients();
  void syncClientChrome(SceneObject& client, int index, const std::string& kind, bool sittingSidet);
  void syncClientTimers(SceneObject& client, int index, const SpaSim::SpaWalker& w);
  void noteSprite();
  void refreshHud();
  void syncGongAndFinish();
  void openDialog(SpaEnd end);
  void fillDialog();
  void setNumber(const char* name, int value) const;
  void setLiteral(const char* name, const std::string& text) const;
  void hideInDialog(const char* name) const;
  void setCrown(const char* image) const;
  std::string awardLabel(GuruTier tier) const;
  void persist(bool force);
  void clearSnapshot();
  void forgetSnapshotForNewDay();
  bool eraseSnapshotFile();
  bool tryRestore();
  std::string snapshotRel() const;
  void armSnapshot(double nowMs);

  void syncParticles();
  void clearParticles();

  std::unique_ptr<SpaSim> sim_;
  SpaLevelPlan plan_;
  std::string location_, level_;
  bool snapshotCleared_ = false;
  std::string savedKey_;
  double savedAtMs_ = -1;
  std::unique_ptr<Scene> gui_;
  int guiId_ = 0;
  std::unique_ptr<Scene> nir_;
  int nirId_ = 0;
  bool nirVisible_ = false;
  double last_ = -1;
  bool wantDialog_ = false;
  bool dialogFilled_ = false;
  bool spriteNoted_ = false;
  bool clientsArmed_ = false;
  std::vector<std::string> clientArchetypes_;  // body pack applied per clientN
  std::vector<std::string> clientChromeKinds_;  // last wish/trauma chrome kind per clientN
  std::vector<std::string> clientTimerModes_;   // last timer mode per clientN (wait/serve/ready/"")
  std::vector<int> clientTimerFrames_;          // last timer frame index per clientN (-1 = off)
  int goalClientsLeft_ = -1;  // last painted goal_cliet_text (remaining client-nirvana goal)
  std::string dialogScript_;
  GuruAward award_;
  std::unique_ptr<ParticleRuntime> particles_;
};

}  // namespace choco::games::rachel
