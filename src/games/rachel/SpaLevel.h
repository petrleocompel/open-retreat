#pragma once

// Bamboo Island's playable loop (port/ROADMAP-M3-M7.md M4, port/ROADMAP-1TO1.md R2–R7). The numbers come from
// configs/config.xml and the door, waiting spots and exit from the location's zone file. A matching station builds
// intake_manna * client_time into a pending award and adds nirvana_points.good to the client's personal meter
// (start_nirvana from the client XML, else the archetype). Meter 10 is purple / Ready: the client waits for the gong
// (OnGongDown) or remainder_gong delay, then enters Nirvana as a group. Karma and the client count land on that send;
// group size can add nirvana_for_pairs and (on a manual gong) time_bonus. Meeting the level minimums does not end the
// day — Finish / DownClosedTimer or the day clock does, so SILVER/GOLD stay reachable. correct_station is the wait
  // before an unseated client leaves (each Waiting period gets a fresh correct_station window; multi-wish
  // returns do not keep the arrive-time deadline); a station refuses when every purchased seat is full. A wrong station spends patience
// and karma (incorrect_station / not_type and the archetype tips). Energy / Relax / Beauty match a family. Trauma and
// Drink wishes keep the D1 numbers; R6 makes the drink bar and trauma help interactive. Start stations are always
// placed. Locations with build_station_quote all zero (Bamboo) still auto-place asked-for stations for campaign
// breadth; Tokyo and later retreats require BUILD-tab construction from the location purse. R4 adds multiseat
// (max_seats / seat_cost), wear/repair/clean, IMPROVEMENTS furniture, and RetreatState persistence across days. R5
// hires via the HIRE tab (and the zone spot), runs staff as tasks (idle workers seat; busy workers finish builds
// first), pays salary on time_salary, and mid-day Continue restores staff/purse/builds/payday clocks/client patience.
// R6 buys water/juice/tea devices (OnDrinkDown), preps and serves them (OnClick*Device), and resolves trauma by
// calling Rachel or an assistant (timeout returns the client to waiting). spa_level v3 carries in-progress drinks
// and trauma so Continue does not double-count. R7 adds chain/pair/crystal/optional-goal/Rachel bonuses, the Nirvana
// Room cushion puzzle (skip or solve awards effect_nirvana_bonus once), and seeded random music-vector picks.
// Most other CPP_* scene verbs stay stubs.

#include <functional>
#include <optional>
#include <string>
#include <string_view>
#include <vector>

#include "games/rachel/LevelGoals.h"
#include "games/rachel/NirvanaRoom.h"
#include "games/rachel/RetreatState.h"
#include "gfx/Types.h"

namespace choco::script {
class Rng;
}

namespace choco::games::rachel {

struct SpaStation {
  std::string type;
  int cell = 0;
  int clientTime = 10;   // globals station client_time, seconds
  int intakeManna = 0;   // globals station intake_manna
  int sootersCost = 0;   // sooters_cost, paid from the location purse when a worker builds soothers
  int buildCost = 0;     // globals station build_cost
  int buildTime = 0;     // globals station build_time, seconds
  int maxSeats = 1;      // globals max_seats
  int seats = 1;         // purchased seats (start_seats, then OnPlaceButtonDown)
  int seatCost = 0;      // seat_cost for the next place
  int seatBuildTime = 5; // time_build_place
  int rachelAssist = 0;  // globals rachel_assist: Rachel speed/bonus when this station fires Nirvana Effect
  int fixCost = 0;
  int fixTime = 0;
  int cleanCost = 0;
  int cleanTime = 0;
  int lifeClean = 0;     // services until dirty; 0 disables
  int lifeFix = 0;       // services until broken; 0 disables
  int lifeDemolish = 0;
  int wear = 0;
  bool dirty = false;
  bool broken = false;
  float x = 0;
  float y = 0;
  bool placed = false;  // a scene platform supplied a click point
  bool ready = true;    // false while task_build_station is running
};

// Catalog row from globals <stations><station id=.../>.
struct SpaStationKind {
  std::string id;
  int clientTime = 10;
  int intakeManna = 0;
  int sootersCost = 0;
  int buildCost = 0;
  int buildTime = 0;
  int maxSeats = 1;
  int seatCost = 0;
  int seatBuildTime = 5;
  int fixCost = 0;
  int fixTime = 0;
  int cleanCost = 0;
  int cleanTime = 0;
  int lifeClean = 0;
  int lifeFix = 0;
  int lifeDemolish = 0;
};

struct SpaFurniture {
  std::string id;
  std::string name;
  int cost = 0;
};

struct SpaClient {
  double arrive = 0;      // arrive_time, seconds from the start of play
  double patience = 20;   // correct_station, seconds the client will wait
  std::vector<std::string> accepts;      // station ids (R4, E1, ...)
  std::vector<std::string> categories;   // Energy, Relax, Beauty: any station of that family
  // Percent of remaining patience lost when a seat is refused. 0 keeps the old refuse-only path.
  double incorrectStation = 0;  // same family, wrong station
  double notType = 0;           // a different family
  int easyTrauma[3] = {0, 0, 0};  // first, second, third wish; the max is the percent cut
  int hardTrauma[3] = {0, 0, 0};
  int notStationKarma = 0;    // archetype tips/negative not_station
  int notTypeKarma = 0;       // not_type_station
  int lossNirvana = 0;        // loss_nirvana, karma when the client leaves unserved
  int smallTraumaKarma = 0;   // small_trauma
  int bigTraumaKarma = 0;     // big_trauma
  double waitTrauma = 0;      // archetype wait_trauma, a cap on the easy-trauma wait
  double waitHardTrauma = 0;  // wait_hard_trauma
  bool wantsDrink = false;    // station list contains Drink
  int drinkTip = 0;           // archetype positive water tip (legacy D1 / water device)
  int drinkTipJuice = 0;      // positive juice
  int drinkTipTea = 0;        // positive tea
  int drinkBonusPct = 0;      // globals drink_bonus bonus0 (water), percent of the station award
  int drinkBonusPctJuice = 0; // drink_bonus bonus1
  int drinkBonusPctTea = 0;   // drink_bonus bonus2
  double drinkExtra = 0;      // archetype drink1, extra service seconds (water)
  double drinkExtraJuice = 0; // drink2
  double drinkExtraTea = 0;   // drink3
  int assistKarma = 0;        // positive assist, added when a hired worker helps
  int mentorKarma = 0;        // positive mentoting (the config spells it that way)
  int effectNirvana = 0;      // positive effect_nirvana, added when soothers land on this client
  double sootersStation = 0;  // archetype sooters_station, extra patience seconds
  int startNirvana = 4;       // personal meter at arrival (client attr, else archetype)
  double waitNextWish1 = 2;   // delay before the next seat after the first incomplete service
  double waitNextWish2 = 4;   // delay after later incomplete services
  double waitFail = 0;        // wait_fail: trauma help window before timeout
  int what = 0;               // <what value>: question sprite when non-zero
  int chairTip[3] = {0, 0, 0};  // positive chair0/1/2 karma
  int tableTip[3] = {0, 0, 0};  // positive table0/1/2 karma
  double waitInChair[3] = {0, 0, 0};  // wait_in_chair1/2/3 patience extras (index 0 = chair1)
  std::string archetype{};  // client type= (housewife, businessman, ...)
  std::string preferred{};  // preferred neighbour type in the Nirvana Room
};

// Water / juice / tea device row (globals <drinks> costs + level max_*).
enum class DrinkKind { Water = 0, Juice = 1, Tea = 2 };

// Trauma help FSM after D1 numbers land on arrive.
enum class TraumaHelp { None, Needs, Helping, Resolved, Timeout };

struct SpaLevelPlan {
  LevelGoals goals;
  double daySeconds = 0;
  std::string zoneFile;
  std::string scenePath;
  std::string guiPath;
  std::vector<SpaStation> stations;  // start_stations, then built / (Bamboo) auto-placed stations
  std::vector<SpaStationKind> catalog;  // globals station table for BUILD
  std::vector<int> startPlatforms;      // location start_platforms cells
  int platformBuildCost = 500;          // globals <platform build_cost>
  int platformBuildTime = 8;            // globals <platform build_time>
  int platformBuildBudget = 0;          // level blocks_interface/platforms count
  int quoteEnergy = 0;                  // location build_station_quote
  int quoteRelax = 0;
  int quoteBeauty = 0;
  // True when every quote is 0: keep F4-style auto stations (Bamboo). Tokyo+ builds instead.
  bool autoPlaceStations = false;
  std::vector<SpaClient> clients;
  std::vector<gfx::PointF> waiting;  // zone <waiting> points, client i uses point i
  gfx::PointF door{};                // zone <door>, where a client appears
  gfx::PointF exitPoint{};           // zone <exit>, where a client leaves
  bool hasDoor = false;
  bool hasExit = false;
  bool found = false;
  // <music music_range_1 music_range_2> in globals. Percent of the client goal: below range 1 is mode 1,
  // from range 1 until range 2 is mode 2, and range 2 and above is mode 3. Retail config is 25 and 50.
  int musicRange1 = 25;
  int musicRange2 = 50;
  // Cue family for those three modes (`nirvana` → nirvana_mode_1). Empty skips the range cues.
  std::string musicFamily;
  // <nirvana_music client_count_medium client_long>. Seat counts above these pick a higher mode vector.
  int nirvanaMusicMedium = 10;
  int nirvanaMusicLong = 20;
  // Seats from configs/nirvana_rooms/<location><level>.xml. Empty means the room path is off.
  std::vector<NirvanaSeat> nirvanaSeats;
  // <manna> on the location. Hire, soother, build, seat, fix, clean and furniture costs come out of this purse.
  // Level karma is separate, so a hire does not change a 420 award. 0 means the config did not name a purse.
  int purse = 0;
  // IMPROVEMENTS catalog from the location. Chair tiers fu0..fu2; tables fu3..fu5 (Bamboo naming).
  std::vector<SpaFurniture> furnitures;
  // globals <chair_bonus bonus0 bonus1 bonus2>, percent of the station award when that chair tier is owned.
  int chairBonus[3] = {0, 0, 0};
  // Archetype positive chair0/1/2 and table0/1/2 tips, keyed by client later; plan keeps the globals chair %.
  // Per-client chair/table tips are filled on SpaClient below.
  int workerCost = 0;
  int workerSalary = 0;
  int workerSalaryEvery = 0;  // time_salary, seconds between salary deductions
  // location <workmans start_count>. Applied at day start only when workman allow_employ=0 (locked days).
  // Hireable days start at 0 so Bamboo L1 keeps the 420/3 acceptance path.
  int workerStart = 0;
  int workerMax = 0;          // level workman max_count when the level sets it, else the location max
  bool workerAllow = false;   // level workman allow_employ
  int assistantCost = 0;
  int assistantSalary = 0;
  int assistantSalaryEvery = 0;
  int assistantStart = 0;     // location <assistants start_count>; same rule as workerStart
  int assistantMax = 0;
  bool assistantAllow = false;
  // globals <effect_nirvana_bonus bonus>. Awarded once when the Nirvana Room is solved or skipped (R7).
  int effectNirvanaBonus = 0;
  // globals <optional_goal_bonus value>. Karma for completing an is_bonus=1 optional goal.
  int optionalGoalBonus = 20;
  // globals <crystal ...> timings + level <crystals enable>.
  CrystalConfig crystal;
  // level <pairs><pair ...> timed client-pair windows.
  std::vector<ClientPairGoal> clientPairs;
  // level <optional_goals> with is_present=1.
  std::vector<OptionalGoal> optionalGoals;
  // Chain bonus window: reuse time_bonus.time (help5: correct stations in a short period).
  // globals <drinks><water/juice/tea cost>. IMPROVEMENTS OnDrinkDown buys these once per day.
  int drinkCost[3] = {250, 450, 780};
  // globals drink_bonus bonus0/1/2 — also copied onto SpaClient for the serve path.
  int drinkBonus[3] = {30, 50, 75};
  int drinkMaxSimultaneous = 100;  // level <drinks max_simultaneous>
  int drinkMaxInLevel = 100;       // level <drinks max_in_level>
  // globals <rachel time_when_help time_when_trauma>. Help arrival delay after a trauma call.
  double timeWhenHelp = 5;
  double timeWhenTrauma = 5;
  // Zone <workman pos="x,y, ...">. A click here hires. Empty means the hire path is off.
  std::vector<gfx::PointF> workmen;
  // <remainder_gong delay>, <nirvana_points>, <nirvana_for_pairs>, <time_bonus> from globals.
  double gongDelay = 15;      // Ready clients auto-send after this many seconds
  int nirvanaGood = 1;        // points added for a correct service
  int nirvanaNeutral = 0;
  int nirvanaBad = -2;
  int pairsManna = 40;        // group bonus base when sending 2+ Ready clients
  int pairsDelta = 50;        // extra per client beyond the first pair
  double timeBonusWindow = 6; // manual gong within this many seconds of the oldest Ready
  int timeBonusManna = 15;
  int timeBonusDelta = 10;
  int timeBonusMinClients = 2;
  int meterFull = 10;         // purple / Ready threshold
  // globals <bonuses><rachal_speed speed_factor time>. Full multiseat Nirvana Effect arms this.
  double rachelSpeedFactor = 2.0;
  double rachelSpeedTime = 60;
  // Meter bump per client when a multiseat station fills (tutorial "Nirvana effect" aura boost).
  // Retail help: three clients socialize and auras jump; +3 lets a late L10 arrival Ready in one
  // staffed multiseat service (soother + effect + good).
  int nirvanaEffectBoost = 3;
  float gongX = 86;           // scene TMainGong default (Bamboo); LevelScreen may overwrite
  float gongY = 130;
  bool hasGong = true;
};

// Door, exit and waiting points from a zone file. A missing tag leaves that point unset.
struct ZoneLayout {
  std::vector<gfx::PointF> waiting;
  std::vector<gfx::PointF> workmen;  // <workman pos="x,y, ...">
  gfx::PointF door{};
  gfx::PointF exitPoint{};
  bool hasDoor = false;
  bool hasExit = false;
};

ZoneLayout readZoneLayout(std::string_view zoneXml);

// locationId / levelId are "location00" / "level00". Waiting points stay empty; the zone file is named only.
SpaLevelPlan readSpaLevel(std::string_view xml, std::string_view locationId, std::string_view levelId);

// "configs/nirvana_rooms/location00level00.xml"
std::string nirvanaRoomRel(std::string_view locationId, std::string_view levelId);

// <pos_cations><pos x y w h neighbors="i,j">. An unreadable file is an empty room.
std::vector<NirvanaSeat> readNirvanaRoom(std::string_view xml);

// <waiting pos="x,y, x,y, ..."> pairs. Unreadable numbers are skipped.
std::vector<gfx::PointF> readWaitingPoints(std::string_view zoneXml);

enum class SpaEnd { None, Win, FailClients, FailKarma };

// One mid-day spa, written under the current user's profile as profiles/<folder>/spa_level.txt (rachel-spa 3).
// Continue reads it back (OnBeginLevelFromFile / OnBeginLevelFromPrefs). A resolved day deletes the file.
// Version 1 files still restore clients/score/clock; v2 adds staff, purse, builds, payday epochs and patience;
// v3 adds drink devices and trauma-help state so Continue does not re-award drinks or trauma.
struct SpaSnapshot {
  int version = 3;
  std::string location;
  std::string level;
  double time = 0;
  int karma = 0;
  int nirvana = 0;
  int selected = -1;
  int purse = 0;
  int workers = 0;
  int assistants = 0;
  int workerEpoch = 0;
  int assistantEpoch = 0;
  int chairTier = -1;
  int tableTier = -1;
  int platformsBuilt = 0;
  int focusedStation = -1;
  bool pendingPlatform = false;
  std::string pendingStation;
  bool hasStaff = false;  // true when v2 staff/purse lines were present
  bool hasEquipment = false;
  bool hasDrinks = false;  // true when v3 drink lines were present
  int drinkOwned[3] = {0, 0, 0};
  int drinkReady[3] = {0, 0, 0};
  int drinkCups[3] = {0, 0, 0};
  int drinksServed = 0;
  int drinkPrep = -1;  // DrinkKind index while prepping, or -1
  double drinkPrepLeft = 0;
  struct Client {
    std::string phase;  // scheduled, waiting, serving, ready, departed, left
    int station = -1;
    double serveLeft = 0;
    int award = 0;
    float x = 0, y = 0;
    float dirX = 0, dirY = 1;
    float fromX = 0, fromY = 0, goalX = 0, goalY = 0;
    bool shown = false;
    bool walking = false;
    double walkLeft = 0, walkDur = 0;
    int meter = 0;
    double readyLeft = 0;
    int services = 0;
    double patience = 0;
    double wishGate = 0;
    bool soothed = false;
    bool traumaApplied = false;
    double readyAt = 0;
    bool hasWish = false;  // v2 patience / wish fields present
    int drinkKind = -1;    // served drink pending station apply, or -1
    int traumaHelp = 0;    // TraumaHelp as int
    double helpLeft = 0;
    double incidentLeft = 0;
    bool hasIncidents = false;  // v3 drink/trauma fields present
  };
  struct Build {
    std::string kind;  // station, platform, seat, fix, clean, chair, table, soothers
    std::string type;
    int cell = -1;
    int station = -1;
    double left = 0;
    float x = 0, y = 0;
    int cost = 0;
    int seatsAfter = 0;
  };
  struct Station {
    std::string type;
    int cell = -1;
    int seats = 1;
    int wear = 0;
    bool dirty = false;
    bool broken = false;
    bool soothers = false;
    bool ready = true;
    bool placed = false;
    float x = 0, y = 0;
  };
  std::vector<Client> clients;
  std::vector<Build> builds;
  std::vector<Station> stations;
  std::vector<int> readyPlatforms;
};

// "profiles/<folder>/spa_level.txt", or empty when `folder` is not a single safe path segment.
std::string spaSnapshotRel(std::string_view folder);
std::string writeSpaSnapshot(const SpaSnapshot& snap);
std::optional<SpaSnapshot> readSpaSnapshot(std::string_view text);

// The clock, the queue and the stations. It does not draw. `log` receives the trace lines, each already prefixed
// with "[rachel] ".
class SpaSim {
 public:
  // `cue` receives a SoundEvent name when a client is seated (`client_place`) or finishes (`client_finish`),
  // and a `*_mode_N` name when the nirvana count enters a higher music_range band (family from the location).
  // Nirvana Room occupancy posts `nirvana_mode_N` when the step is above the range mode: during spa play only
  // if the location already uses the Nirvana arrangement (Bamboo); otherwise only while the room overlay is open.
  SpaSim(SpaLevelPlan plan, std::function<void(const std::string&)> log,
         std::function<void(const std::string&)> cue = {},
         std::function<void(const SpaStation&)> onStationReady = {},
         std::function<void(int cell, float x, float y)> onPlatformReady = {},
         script::Rng* rng = nullptr);

  void placeStation(const std::string& type, float x, float y);
  // Scene platformN positions. Ready cells start from start_platforms ∪ start-station cells.
  void registerPlatformCell(int cell, float x, float y);
  // BUILD tab: OnStationButtonDown / OnDownPlatformButton / OnUpPlatformButton.
  void selectBuildStation(const std::string& type);
  void selectBuildPlatform();
  void cancelBuildSelection();
  int purse() const { return purse_; }
  int chairTier() const { return chairTier_; }
  int tableTier() const { return tableTier_; }
  int focusedStation() const { return focusedStation_; }
  // Seed or restore equipment/purse from a prior day (or a scripted broken station). Call before start().
  void applyRetreatState(const RetreatState& state);
  RetreatState captureRetreatState(const std::string& location) const;
  // Snapshot equipment at day open so retry can undo same-day spends.
  void markDayStart();
  // IMPROVEMENTS / StationWindow natives.
  void onClickImproveTab();
  void onClickHireTab();
  void onHireWorkmanDown();
  // Seat every waiting client that fits a free accepted station (fast-player harness / R8).
  int rushSeat();
  void onHireAssistantDown();
  // IMPROVEMENTS drink devices: OnDrinkDown('water_device'|'juice_device'|'tea_device').
  void onDrinkDown(const std::string& deviceId);
  // Scene TDrink clicks: prep (juice/tea) or serve the selected thirsty client.
  void onClickDrinkDevice(DrinkKind kind);
  void onEndWorkDrink(DrinkKind kind);
  void buySeat(const std::string& placeId);
  void fixFocusedStation();
  void cleanFocusedStation();
  void buyFurnitureChair(const std::string& id, const std::string& tier);
  void buyFurnitureTable(const std::string& id, const std::string& tier);
  int workers() const { return workers_; }
  int assistants() const { return assistants_; }
  // Play has begun: time starts at 0. A second start without retry is ignored.
  void start();
  // Posts the mode for the nirvana count now, if that band is higher than the one already posted.
  // The level calls this after the environment bed, which shares the music channel. Retry does not
  // call it: the mode already reached keeps playing.
  void syncMusic();
  void retry();
  // The map: no further arrivals, service or score changes.
  void stop();
  void tick(double dtSeconds);

  bool playing() const { return playing_; }
  bool stopped() const { return stopped_; }
  // A day that is still on the clock: Continue can resume it. A win or a fail cannot.
  bool resumable() const { return playing_ && !stopped_ && end_ == SpaEnd::None; }
  SpaEnd end() const { return end_; }
  // The end that has not been shown yet, or None. One dialog per resolution.
  SpaEnd takeEnd();

  int karma() const { return karma_; }
  int nirvana() const { return nirvana_; }
  double time() const { return time_; }
  int unserved() const;
  int readyCount() const;
  // Minimum goals reached; Finish / day end still needed to resolve a win.
  bool goalsMet() const;
  const SpaLevelPlan& plan() const { return plan_; }

  // OnGongDown: send every Ready client as one group. `manual` keeps the time_bonus path; timeout does not.
  void gong(bool manual = true);
  // DownClosedTimer / Finish: end the day as a win when goalsMet.
  void finish();
  // R7 Nirvana Room natives.
  void onToNirvanaRoom();
  void onSkipNirvana();
  void onExitFromNirvana();
  bool onCushionClick(const std::string& seatId);
  bool onCrystalClick(float x, float y);
  NirvanaRoomPhase roomPhase() const;
  const NirvanaRoomSim* room() const { return room_ ? &*room_ : nullptr; }
  int crystalChain() const { return crystal_.chain; }
  bool crystalVisible() const { return crystal_.visible; }
  float crystalX() const { return crystal_.x; }
  float crystalY() const { return crystal_.y; }
  int roomBonusKarma() const { return roomBonusKarma_; }

  // A click in scene pixels. True when it lands on a waiting client, a placed ready station, a build target,
  // the gong, or Finish. Selecting a client, then a free matching station, assigns; a busy station stays busy.
  // A wrong station is not seated: same family spends incorrect_station and not_station, a different family
  // spends not_type and not_type_station. A waiting client is hit at the waiting spot, including while still walking there.
  bool press(float x, float y);
  bool hotspot(float x, float y) const;

  // One drawn client. Empty until that client has arrived; gone once the exit walk finishes (or immediately, when
  // the zone has no exit).
  struct SpaWalker {
    int index = 0;
    float x = 0;
    float y = 0;
    float dirX = 0;
    float dirY = 1;
    bool walking = false;
    std::string archetype;  // config type= (housewife, businessman, …)
    std::string phase;      // waiting / serving / ready / departed
    std::string station;    // seated station type while serving/ready, else empty
    bool trauma = false;    // easy/hard trauma sprite active
    bool soothed = false;   // worker built soothers on this visit (R13 particle spawn)
    // Read-only progress chrome (R18). SpaSim keeps timing authority; LevelScreen drives scene timers.
    // mode: "" | "wait" | "serve" | "ready". progress is remaining fraction in [0,1].
    std::string timerMode;
    float timerProgress = 0;
  };
  std::vector<SpaWalker> walkers() const;

  // Overlay sprite for a shown client (wish / trauma / question / sleep / personal nirvana). Empty when none.
  struct ClientSprite {
    int index = 0;
    float x = 0;
    float y = 0;
    std::string kind;  // wish, trauma_easy, trauma_hard, question, sleep, personal_nirvana
  };
  std::vector<ClientSprite> sprites() const;
  bool drinkOwned(DrinkKind kind) const;
  bool drinkReady(DrinkKind kind) const;
  int drinksServed() const { return drinksServed_; }

  // Karma, nirvana, selection and each client's phase. Time and the walk position are not part of it, so a snapshot
  // can be rewritten on a timer without treating every tick as a new day.
  std::string resumeKey() const;
  SpaSnapshot capture(const std::string& location, const std::string& level) const;
  // False (and unchanged) when this sim has already started, or the snapshot's client list does not match the plan.
  bool restore(const SpaSnapshot& snap);

 private:
  enum class Phase { Scheduled, Waiting, Serving, Ready, Departed, Left };

  struct ClientRun {
    Phase phase = Phase::Scheduled;
    int station = -1;
    double serveLeft = 0;
    double serveTotal = 0;  // runtime-only duration for serve progress (not in spa_level.txt)
    int award = 0;  // pending karma for services not yet sent to Nirvana
    gfx::PointF pos{};
    gfx::PointF from{};
    gfx::PointF goal{};
    float dirX = 0;
    float dirY = 1;
    bool walking = false;
    bool shown = false;
    double walkLeft = 0;
    double walkDur = 0;
    double patience = 20;  // current wait budget (correct_station, trauma/refuse cuts, soother adds)
    double waitBudget = 20;  // budget restored at each next_wish (trauma base + lasting bonuses)
    double waitUntil = 0;  // absolute clock deadline while Waiting; refreshed each wait period
    bool traumaApplied = false;
    bool soothed = false;  // this visit already took the station's soother
    int meter = 0;         // personal Nirvana meter
    double readyLeft = 0;  // remainder_gong countdown while Ready
    double wishGate = 0;   // earliest time a Waiting client may be seated again
    int services = 0;      // completed services this visit
    double readyAt = 0;    // clock time when this client became Ready
    int drinkKind = -1;    // DrinkKind served and pending station apply, or -1
    TraumaHelp traumaHelp = TraumaHelp::None;
    double helpLeft = 0;       // time_when_trauma countdown while Helping
    double incidentLeft = 0;   // wait_fail / wait_trauma window while Needs
    bool sleep = false;        // sleep sprite after a long station (logged only)
    int logX = 0;
    int logY = 0;
    bool hasLog = false;
  };

  struct BuildJob {
    enum class Kind { Station, Platform, Seat, Fix, Clean, Chair, Table, Soothers, Drink } kind = Kind::Station;
    std::string type;
    int cell = -1;
    int station = -1;
    double left = 0;
    float x = 0;
    float y = 0;
    int cost = 0;
    int seatsAfter = 0;
    int drinkKind = -1;  // DrinkKind when kind == Drink
  };

  void note(const std::string& line);
  void cue(const std::string& name);
  void hud();
  void resolve(SpaEnd end);
  void arriveAndWait();
  void serve(double dt);
  void advanceWalks(double dt);
  void beginWalk(std::size_t client, gfx::PointF to);
  void departWalk(std::size_t client);
  void logWalkAt(std::size_t client);
  gfx::PointF waitPoint(std::size_t client) const;
  gfx::PointF arrivalPoint(std::size_t client) const;
  bool nearestClient(float x, float y, int& index) const;
  bool nearestStation(float x, float y, int& index) const;
  bool nearGong(float x, float y) const;
  bool nearFinish(float x, float y) const;
  void tryAssign(int client, int station);
  void applyStaffBonuses(std::size_t client, int station);
  void applyFurnitureBonuses(std::size_t client, int station);
  void offerSoother(std::size_t client, int station);
  void workerHelp();
  int seatWaitingClients(int maxAssign);
  int idleWorkers() const;
  int buildSlots() const;
  void paySalaries();
  bool hireWorker();
  bool hireAssistant();
  bool nearStaff(float x, float y) const;
  bool pressStaff(float x, float y);
  static const char* buildKindName(BuildJob::Kind kind);
  static bool parseBuildKind(std::string_view name, BuildJob::Kind& kind);
  void applyTrauma(std::size_t client);
  void callTraumaHelp(std::size_t client);
  void tickIncidents(double dt);
  void tickDrinkPrep(double dt);
  void serveDrinkToSelected(DrinkKind kind);
  void applyDrinkBonuses(std::size_t client, int station, int& extra, double& extraTime);
  static int drinkIndex(DrinkKind kind);
  static std::optional<DrinkKind> parseDrinkDevice(std::string_view id);
  static const char* drinkName(DrinkKind kind);
  static const char* traumaHelpName(TraumaHelp help);
  void applyLossNirvana(std::size_t client);
  void enterNirvanaRoom(std::size_t client);
  int currentRangeMode() const;
  bool roomMusicSharesSpa() const;
  bool roomMusicActive() const;
  void postRoomMode(int rangeMode, bool force = false);
  void restoreSpaMusic();
  void rebuildNirvanaRoom();
  void ensureRoomSim();
  void awardRoomBonus(const char* how);
  void noteChainBonus();
  void checkClientPairs();
  void tickCrystals(double dt);
  void spawnCrystal();
  void completeOptionalGoal(const std::string& type);
  void noteRachelBonus(const std::string& where);
  void applyNirvanaEffect(int station);
  void armPatience();
  void armMeters();
  void beginWait(std::size_t client);  // start/refresh waitUntil from patience
  void sendReady(bool manual);
  void noteGoals();
  void scoreDayEnd();
  void tickBuilds(double dt);
  bool pressBuild(float x, float y);
  bool nearPlatformCell(float x, float y, int& cell) const;
  int familyQuote(char family) const;
  int familyBuilt(char family) const;
  const SpaStationKind* findKind(const std::string& type) const;
  bool cellHasStation(int cell) const;
  void resetConstruction();
  void resizeSeats(std::size_t station);
  void clearOccupants();
  int occupiedSeats(std::size_t station) const;
  int freeSeatIndex(std::size_t station) const;
  void freeClientSeat(std::size_t client);
  void noteWear(std::size_t station);
  const SpaFurniture* findFurniture(const std::string& id) const;
  void applyStationTune(SpaStation& s, const SpaStationKind* kind) const;
  static const char* phaseName(Phase phase);
  static char familyOf(const std::string& type);

  SpaLevelPlan plan_;
  std::function<void(const std::string&)> log_;
  std::function<void(const std::string&)> cue_;
  std::function<void(const SpaStation&)> onStationReady_;
  std::function<void(int, float, float)> onPlatformReady_;
  std::vector<ClientRun> runs_;
  // Per station: one slot per purchased seat; -1 = empty, else client index.
  std::vector<std::vector<int>> seats_;
  int selected_ = -1;
  int focusedStation_ = -1;
  int chairTier_ = -1;
  int tableTier_ = -1;
  RetreatState dayStart_;
  bool hasDayStart_ = false;
  int karma_ = 0;
  int nirvana_ = 0;
  double time_ = 0;
  bool playing_ = false;
  bool stopped_ = false;
  bool startedOnce_ = false;
  SpaEnd end_ = SpaEnd::None;
  bool endFresh_ = false;
  int hudKarma_ = -1;
  int hudNirvana_ = -1;
  int musicBand_ = -1;  // last posted music_range band, or -1 before the first
  int roomSeated_ = 0;      // finished clients sitting in the nirvana room
  int roomMode_ = 0;        // mode the current occupancy maps to, or 0 when the room is empty
  int roomPostedMode_ = 0;  // highest nirvana_mode_N the room has posted; retry does not play a lower one
  bool roomMusicLive_ = false;  // Nirvana Room overlay open: non-Bamboo spa may post nirvana_mode
  NirvanaMusicVector roomVector_{};
  bool roomVectorPicked_ = false;
  std::optional<NirvanaRoomSim> room_;
  int roomBonusKarma_ = 0;
  script::Rng* rng_ = nullptr;
  double lastCorrectSeatAt_ = -1;
  int chainLength_ = 0;
  CrystalState crystal_;
  bool crystalArmed_ = false;
  double rachelSpeedUntil_ = 0;  // clock time while Rachel bonus speed is active
  int purse_ = 0;
  int workers_ = 0;
  int assistants_ = 0;
  int workerEpoch_ = 0;     // salary periods already crossed
  int assistantEpoch_ = 0;
  bool goalsNoted_ = false;  // logged Finish-available once
  std::vector<char> soothers_;  // station index has had task_build_soothers
  std::size_t startStationCount_ = 0;
  std::vector<char> platformReady_;
  std::vector<char> platformStartReady_;
  std::vector<gfx::PointF> platformPos_;
  std::vector<char> platformKnown_;
  int platformsBuilt_ = 0;
  std::string pendingStation_;
  bool pendingPlatform_ = false;
  std::vector<BuildJob> builds_;
  int drinkOwned_[3] = {0, 0, 0};
  int drinkReady_[3] = {0, 0, 0};  // build complete
  int drinkCups_[3] = {0, 0, 0};   // prepped servings ready to hand over
  int drinksServed_ = 0;
  int drinkPrep_ = -1;
  double drinkPrepLeft_ = 0;
  float drinkX_[3] = {306.f, 306.f, 306.f};
  float drinkY_[3] = {280.f, 280.f, 280.f};
};

}  // namespace choco::games::rachel
