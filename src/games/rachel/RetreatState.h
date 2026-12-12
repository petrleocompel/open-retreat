#pragma once

// Persistent retreat equipment and location purse (port/ROADMAP-1TO1.md R4). Day karma stays in SpaSim;
// this file is profiles/<user>/retreat_<location>.txt and survives into the next day in the same retreat.
// Retry restores the in-memory day-start copy, not mid-day ruin.

#include <optional>
#include <string>
#include <string_view>
#include <vector>

namespace choco::games::rachel {

struct RetreatStation {
  std::string type;
  int cell = -1;
  int seats = 1;     // purchased seats (clamped to max_seats)
  int wear = 0;      // completed services toward life.clean / life.fix
  bool dirty = false;
  bool broken = false;
  bool soothers = false;
  bool ready = true;
  float x = 0;
  float y = 0;
  bool placed = false;
};

struct RetreatState {
  std::string location;
  int purse = 0;
  std::vector<int> readyPlatforms;  // cells with a finished platform (start + built)
  std::vector<RetreatStation> stations;
  int chairTier = -1;  // fu0/1/2 → 0/1/2, or -1
  int tableTier = -1;  // fu3/4/5 → 0/1/2, or -1
  std::vector<std::string> upgrades;
  bool extension = false;
};

// "profiles/<folder>/retreat_<location>.txt", or empty when folder/location is unsafe.
std::string retreatStateRel(std::string_view folder, std::string_view location);
std::string writeRetreatState(const RetreatState& state);
std::optional<RetreatState> readRetreatState(std::string_view text);

}  // namespace choco::games::rachel
