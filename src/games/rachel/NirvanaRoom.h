#pragma once

// Nirvana Room seating puzzle (R7) and the twelve occupancy music vectors from the EXE at 0x77fe44.
// D2 already seats finished clients and advances mode steps; R7 draws cushions, neighbour prefs,
// OnCushionClick moves, skip/solve with a one-time bonus, and rolls one vector inside each occupancy band.

#include <cstdint>
#include <string>
#include <vector>

namespace choco::script {
class Rng;
}

namespace choco::games::rachel {

// One cushion in the nirvana room. `neighbors` are indexes into the same list.
struct NirvanaSeat {
  float x = 0;
  float y = 0;
  float w = 0;
  float h = 0;
  std::vector<int> neighbors;
};

// One of the twelve EXE vectors. `band` is 0 (≤ medium), 1 (≤ long), or 2 (above long).
struct NirvanaMusicVector {
  int modes[7] = {};
  int length = 0;
  int band = 0;   // 0..2
  int index = 0;  // 0..3 inside the band (absolute 0..11 = band*4+index)
};

// Absolute vector 0..11. Band 0 = seats ≤ medium, 1 = medium < seats ≤ long, 2 = seats > long.
NirvanaMusicVector nirvanaMusicVectorAt(int absoluteIndex);
// Band base (0, 4 or 8) for the current seat count.
int nirvanaMusicBandBase(int seated, int medium, int longCount);
// Rolls one of the four vectors in the band. `rng` null keeps the first (D2-style).
NirvanaMusicVector pickNirvanaMusicVector(int seated, int medium, int longCount, script::Rng* rng);
// Mode at occupancy step: min(seated, length)-1 into the vector (D2 advance-per-client path).
int nirvanaMusicModeAt(const NirvanaMusicVector& vec, int seated);
std::string joinNirvanaModes(const NirvanaMusicVector& vec);

// Timed client-pair window from level <pairs><pair client1 client2 when_appear time>.
struct ClientPairGoal {
  std::string client1;
  std::string client2;
  double whenAppear = 0;
  double time = 0;
  bool awarded = false;
};

struct OptionalGoal {
  std::string type;
  bool present = false;
  bool bonus = false;
  int priority = 0;
  bool done = false;
};

struct CrystalConfig {
  double minVisible = 5;
  double maxVisible = 10;
  double minInvisible = 1;
  double maxInvisible = 5;
  int manna = 20;
  double clickTime = 1000;  // config is ms-scale; treated as seconds when > 100
  bool enable = false;
};

// Crystal growth stages 1..5; click awards manna * stage; burst (visible expired) awards nothing.
struct CrystalState {
  bool visible = false;
  int stage = 1;
  double left = 0;
  float x = 400;
  float y = 200;
  int chain = 0;  // consecutive pops before a burst
};

enum class NirvanaRoomPhase { Closed, Open, Solved, Skipped };

// Seat occupancy + cushion moves for the optional minigame.
class NirvanaRoomSim {
 public:
  explicit NirvanaRoomSim(std::vector<NirvanaSeat> seats);

  const std::vector<NirvanaSeat>& seats() const { return seats_; }
  int seated() const;
  // seat index -> client index, or -1.
  const std::vector<int>& occupancy() const { return occ_; }
  NirvanaRoomPhase phase() const { return phase_; }
  bool bonusAwarded() const { return bonusAwarded_; }
  int selectedSeat() const { return selected_; }

  // Place the next finished client on the first free seat. Returns seat index or -1.
  int seatClient(int client, const std::string& preferred, const std::string& archetype);
  void setPreferred(int client, const std::string& preferred);
  void setArchetype(int client, const std::string& archetype);
  std::string preferredOf(int client) const;
  std::string archetypeOf(int client) const;

  void open();
  // OnCushionClick('seatN'): select an occupied seat, then an empty (or swap) neighbour/any empty.
  bool cushionClick(int seat);
  // Count of occupied seats whose preferred neighbour type sits next door.
  int satisfiedCount() const;
  bool allSatisfied() const;
  // Skip or solve. Returns true the first time a bonus may be awarded.
  bool skip();
  bool solve();

 private:
  std::vector<NirvanaSeat> seats_;
  std::vector<int> occ_;
  std::vector<std::string> preferred_;  // by client index (sparse growth)
  std::vector<std::string> archetype_;
  NirvanaRoomPhase phase_ = NirvanaRoomPhase::Closed;
  bool bonusAwarded_ = false;
  int selected_ = -1;

  void ensureClient(int client);
  bool areNeighbors(int a, int b) const;
};

std::string nirvanaSceneRel(std::string_view locationId);

}  // namespace choco::games::rachel
