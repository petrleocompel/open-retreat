#include "games/rachel/NirvanaRoom.h"

#include <algorithm>
#include <cstdio>

#include "script/ScriptContext.h"

namespace choco::games::rachel {

namespace {

constexpr int kVec[12][7] = {
    {1, 4, 7},       {2, 5, 7},       {3, 6, 7},       {2, 6, 7},
    {1, 3, 6, 7},    {2, 4, 5, 7},    {3, 4, 6, 7},    {1, 3, 5, 7},
    {1, 3, 4, 5, 7}, {1, 2, 5, 6, 7}, {2, 4, 5, 6, 7}, {2, 3, 5, 6, 7},
};
constexpr int kLen[12] = {3, 3, 3, 3, 4, 4, 4, 4, 5, 5, 5, 5};

}  // namespace

NirvanaMusicVector nirvanaMusicVectorAt(int absoluteIndex) {
  NirvanaMusicVector out;
  const int i = std::clamp(absoluteIndex, 0, 11);
  out.length = kLen[i];
  out.band = i / 4;
  out.index = i % 4;
  for (int m = 0; m < out.length; ++m) out.modes[m] = kVec[i][m];
  return out;
}

int nirvanaMusicBandBase(int seated, int medium, int longCount) {
  if (seated > longCount) return 8;
  if (seated > medium) return 4;
  return 0;
}

NirvanaMusicVector pickNirvanaMusicVector(int seated, int medium, int longCount, script::Rng* rng) {
  const int base = nirvanaMusicBandBase(seated, medium, longCount);
  int pick = 0;
  if (rng) pick = rng->range(0, 3);
  return nirvanaMusicVectorAt(base + pick);
}

int nirvanaMusicModeAt(const NirvanaMusicVector& vec, int seated) {
  if (vec.length <= 0 || seated <= 0) return 0;
  const int index = std::min(seated, vec.length) - 1;
  return vec.modes[index];
}

std::string joinNirvanaModes(const NirvanaMusicVector& vec) {
  std::string out;
  for (int i = 0; i < vec.length; ++i) {
    if (!out.empty()) out += ",";
    out += std::to_string(vec.modes[i]);
  }
  return out;
}

std::string nirvanaSceneRel(std::string_view locationId) {
  return "scenes/locations/" + std::string(locationId) + "/" + std::string(locationId) + "nir.sxm";
}

NirvanaRoomSim::NirvanaRoomSim(std::vector<NirvanaSeat> seats) : seats_(std::move(seats)), occ_(seats_.size(), -1) {}

int NirvanaRoomSim::seated() const {
  int n = 0;
  for (int c : occ_)
    if (c >= 0) ++n;
  return n;
}

void NirvanaRoomSim::ensureClient(int client) {
  if (client < 0) return;
  const std::size_t need = static_cast<std::size_t>(client) + 1;
  if (preferred_.size() < need) preferred_.resize(need);
  if (archetype_.size() < need) archetype_.resize(need);
}

void NirvanaRoomSim::setPreferred(int client, const std::string& preferred) {
  ensureClient(client);
  preferred_[static_cast<std::size_t>(client)] = preferred;
}

void NirvanaRoomSim::setArchetype(int client, const std::string& archetype) {
  ensureClient(client);
  archetype_[static_cast<std::size_t>(client)] = archetype;
}

std::string NirvanaRoomSim::preferredOf(int client) const {
  if (client < 0 || static_cast<std::size_t>(client) >= preferred_.size()) return {};
  return preferred_[static_cast<std::size_t>(client)];
}

std::string NirvanaRoomSim::archetypeOf(int client) const {
  if (client < 0 || static_cast<std::size_t>(client) >= archetype_.size()) return {};
  return archetype_[static_cast<std::size_t>(client)];
}

int NirvanaRoomSim::seatClient(int client, const std::string& preferred, const std::string& archetype) {
  setPreferred(client, preferred);
  setArchetype(client, archetype);
  for (std::size_t i = 0; i < occ_.size(); ++i) {
    if (occ_[i] >= 0) continue;
    occ_[i] = client;
    return static_cast<int>(i);
  }
  return -1;
}

void NirvanaRoomSim::open() {
  if (phase_ == NirvanaRoomPhase::Closed) phase_ = NirvanaRoomPhase::Open;
  selected_ = -1;
}

bool NirvanaRoomSim::areNeighbors(int a, int b) const {
  if (a < 0 || b < 0 || static_cast<std::size_t>(a) >= seats_.size() || static_cast<std::size_t>(b) >= seats_.size())
    return false;
  for (int n : seats_[static_cast<std::size_t>(a)].neighbors)
    if (n == b) return true;
  for (int n : seats_[static_cast<std::size_t>(b)].neighbors)
    if (n == a) return true;
  return false;
}

int NirvanaRoomSim::satisfiedCount() const {
  int ok = 0;
  for (std::size_t i = 0; i < occ_.size(); ++i) {
    const int client = occ_[i];
    if (client < 0) continue;
    const std::string want = preferredOf(client);
    if (want.empty()) {
      ++ok;
      continue;
    }
    bool found = false;
    for (int n : seats_[i].neighbors) {
      if (n < 0 || static_cast<std::size_t>(n) >= occ_.size()) continue;
      const int other = occ_[static_cast<std::size_t>(n)];
      if (other < 0) continue;
      const std::string arch = archetypeOf(other);
      if (arch == want || preferredOf(other) == want) {
        found = true;
        break;
      }
    }
    if (found) ++ok;
  }
  return ok;
}

bool NirvanaRoomSim::allSatisfied() const {
  const int n = seated();
  return n > 0 && satisfiedCount() >= n;
}

bool NirvanaRoomSim::cushionClick(int seat) {
  if (phase_ != NirvanaRoomPhase::Open) return false;
  if (seat < 0 || static_cast<std::size_t>(seat) >= occ_.size()) return false;
  if (selected_ < 0) {
    if (occ_[static_cast<std::size_t>(seat)] < 0) return false;
    selected_ = seat;
    return true;
  }
  if (selected_ == seat) {
    selected_ = -1;
    return true;
  }
  const int from = selected_;
  selected_ = -1;
  std::swap(occ_[static_cast<std::size_t>(from)], occ_[static_cast<std::size_t>(seat)]);
  return true;
}

bool NirvanaRoomSim::skip() {
  if (phase_ != NirvanaRoomPhase::Open && phase_ != NirvanaRoomPhase::Closed) return false;
  phase_ = NirvanaRoomPhase::Skipped;
  if (bonusAwarded_) return false;
  bonusAwarded_ = true;
  return true;
}

bool NirvanaRoomSim::solve() {
  if (phase_ != NirvanaRoomPhase::Open) return false;
  phase_ = NirvanaRoomPhase::Solved;
  if (bonusAwarded_) return false;
  bonusAwarded_ = true;
  return true;
}

}  // namespace choco::games::rachel
