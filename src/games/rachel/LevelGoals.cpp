#include "games/rachel/LevelGoals.h"

#include <cstring>

#include "assets/Xml.h"

namespace choco::games::rachel {

namespace {

int valueOf(const pugi::xml_node& parent, const char* child) {
  return parent.child(child).attribute("value").as_int(0);
}

}  // namespace

LevelGoals readLevelGoals(std::string_view xml, std::string_view locationId, std::string_view levelId) {
  LevelGoals out;
  assets::Xml doc;
  if (!doc.parse(xml)) return out;
  const auto consider = [&](const pugi::xml_node& loc) {
    if (std::strcmp(loc.name(), "location") != 0) return false;
    if (loc.attribute("id").value() != locationId) return false;
    out.place = loc.attribute("type").value();
    for (pugi::xml_node level = loc.child("levels").child("level"); level; level = level.next_sibling("level")) {
      if (level.attribute("id").value() != levelId) continue;
      const pugi::xml_node goals = level.child("goals");
      const pugi::xml_node guru = level.child("guru");
      out.clients = valueOf(goals, "client_nirvana");
      out.karma = valueOf(goals, "karma");
      out.guruClients = valueOf(guru, "client_nirvana");
      out.guruKarma = valueOf(guru, "manna");
      out.guruSilver = valueOf(guru, "silver");
      out.guruGold = valueOf(guru, "gold");
      out.found = true;
      return true;
    }
    return false;
  };
  const auto walk = [&](auto& self, const pugi::xml_node& n) -> bool {
    if (std::strcmp(n.name(), "location") == 0) return consider(n);
    for (pugi::xml_node c = n.first_child(); c; c = c.next_sibling())
      if (self(self, c)) return true;
    return false;
  };
  walk(walk, doc.root());
  return out;
}

GuruAward scoreGuruAward(int nirvana, int karma, const LevelGoals& goals) {
  GuruAward out;
  const bool clients = goals.guruClients > 0 && nirvana >= goals.guruClients;
  const bool manna = goals.guruKarma > 0 && karma >= goals.guruKarma;
  if (clients && manna) {
    out.tier = GuruTier::Gold;
    out.count = goals.guruGold;
  } else if (clients) {
    out.tier = GuruTier::Silver;
    out.count = goals.guruSilver;
  }
  return out;
}

GuruTier parseGuruTier(std::string_view text) {
  if (text.find("GOLD") != std::string_view::npos) return GuruTier::Gold;
  if (text.find("SILVER") != std::string_view::npos) return GuruTier::Silver;
  return GuruTier::None;
}

int guruTierRank(GuruTier tier) {
  switch (tier) {
    case GuruTier::Gold:
      return 2;
    case GuruTier::Silver:
      return 1;
    case GuruTier::None:
      return 0;
  }
  return 0;
}

bool guruTierBetter(GuruTier earned, GuruTier stored) { return guruTierRank(earned) > guruTierRank(stored); }

}  // namespace choco::games::rachel
