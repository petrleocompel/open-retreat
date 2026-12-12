#include "games/rachel/RetreatState.h"

#include <cctype>
#include <cstdio>
#include <sstream>

namespace choco::games::rachel {
namespace {

bool safeSegment(std::string_view s) {
  if (s.empty() || s.size() > 64) return false;
  for (char c : s) {
    if (!(std::isalnum(static_cast<unsigned char>(c)) || c == '_' || c == '-')) return false;
  }
  return true;
}

std::string trim(std::string_view s) {
  while (!s.empty() && (s.front() == ' ' || s.front() == '\t' || s.front() == '\r')) s.remove_prefix(1);
  while (!s.empty() && (s.back() == ' ' || s.back() == '\t' || s.back() == '\r')) s.remove_suffix(1);
  return std::string(s);
}

std::vector<std::string> splitWs(std::string_view line) {
  std::vector<std::string> out;
  std::string cur;
  for (char c : line) {
    if (c == ' ' || c == '\t') {
      if (!cur.empty()) {
        out.push_back(cur);
        cur.clear();
      }
    } else {
      cur += c;
    }
  }
  if (!cur.empty()) out.push_back(cur);
  return out;
}

int kvInt(const std::vector<std::string>& toks, const char* key, int def) {
  const std::string prefix = std::string(key) + "=";
  for (const std::string& t : toks) {
    if (t.rfind(prefix, 0) == 0) return std::atoi(t.c_str() + prefix.size());
  }
  return def;
}

std::string kvStr(const std::vector<std::string>& toks, const char* key, const std::string& def = {}) {
  const std::string prefix = std::string(key) + "=";
  for (const std::string& t : toks) {
    if (t.rfind(prefix, 0) == 0) return t.substr(prefix.size());
  }
  return def;
}

}  // namespace

std::string retreatStateRel(std::string_view folder, std::string_view location) {
  if (!safeSegment(folder) || !safeSegment(location)) return {};
  return "profiles/" + std::string(folder) + "/retreat_" + std::string(location) + ".txt";
}

std::string writeRetreatState(const RetreatState& state) {
  std::ostringstream out;
  out << "rachel-retreat 1\n";
  out << "location " << state.location << "\n";
  out << "purse " << state.purse << "\n";
  out << "chair " << state.chairTier << "\n";
  out << "table " << state.tableTier << "\n";
  out << "extension " << (state.extension ? 1 : 0) << "\n";
  for (const std::string& up : state.upgrades) out << "upgrade " << up << "\n";
  for (int cell : state.readyPlatforms) out << "platform cell=" << cell << " ready=1\n";
  for (const RetreatStation& s : state.stations) {
    char buf[256];
    std::snprintf(buf, sizeof buf,
                  "station type=%s cell=%d seats=%d wear=%d dirty=%d broken=%d soothers=%d ready=%d placed=%d x=%.1f y=%.1f\n",
                  s.type.c_str(), s.cell, s.seats, s.wear, s.dirty ? 1 : 0, s.broken ? 1 : 0, s.soothers ? 1 : 0,
                  s.ready ? 1 : 0, s.placed ? 1 : 0, s.x, s.y);
    out << buf;
  }
  return out.str();
}

std::optional<RetreatState> readRetreatState(std::string_view text) {
  RetreatState state;
  bool header = false;
  auto handle = [&](std::string_view rawIn) {
    const std::string raw = trim(rawIn);
    if (raw.empty()) return true;
    const std::vector<std::string> toks = splitWs(raw);
    if (toks.empty()) return true;
    if (!header) {
      if (toks.size() < 2 || toks[0] != "rachel-retreat" || toks[1] != "1") return false;
      header = true;
      return true;
    }
    if (toks[0] == "location" && toks.size() >= 2) state.location = toks[1];
    else if (toks[0] == "purse" && toks.size() >= 2) state.purse = std::atoi(toks[1].c_str());
    else if (toks[0] == "chair" && toks.size() >= 2) state.chairTier = std::atoi(toks[1].c_str());
    else if (toks[0] == "table" && toks.size() >= 2) state.tableTier = std::atoi(toks[1].c_str());
    else if (toks[0] == "extension" && toks.size() >= 2) state.extension = std::atoi(toks[1].c_str()) != 0;
    else if (toks[0] == "upgrade" && toks.size() >= 2) state.upgrades.push_back(toks[1]);
    else if (toks[0] == "platform") {
      const int cell = kvInt(toks, "cell", -1);
      if (cell >= 0) state.readyPlatforms.push_back(cell);
    } else if (toks[0] == "station") {
      RetreatStation s;
      s.type = kvStr(toks, "type");
      s.cell = kvInt(toks, "cell", -1);
      s.seats = kvInt(toks, "seats", 1);
      s.wear = kvInt(toks, "wear", 0);
      s.dirty = kvInt(toks, "dirty", 0) != 0;
      s.broken = kvInt(toks, "broken", 0) != 0;
      s.soothers = kvInt(toks, "soothers", 0) != 0;
      s.ready = kvInt(toks, "ready", 1) != 0;
      s.placed = kvInt(toks, "placed", 0) != 0;
      s.x = static_cast<float>(std::atof(kvStr(toks, "x", "0").c_str()));
      s.y = static_cast<float>(std::atof(kvStr(toks, "y", "0").c_str()));
      if (!s.type.empty()) state.stations.push_back(std::move(s));
    }
    return true;
  };
  std::string line;
  for (char c : text) {
    if (c == '\n') {
      if (!handle(line)) return std::nullopt;
      line.clear();
    } else {
      line += c;
    }
  }
  if (!line.empty() && !handle(line)) return std::nullopt;
  if (!header) return std::nullopt;
  return state;
}

}  // namespace choco::games::rachel
