#pragma once

// The pre-level numbers of one level in configs/config.xml: how many clients reach Nirvana, how much karma, and the
// guru awards. The place name is the location's type ("Bamboo Island").

#include <string>
#include <string_view>

namespace choco::games::rachel {

struct LevelGoals {
  std::string place;
  int clients = 0;
  int karma = 0;
  int guruClients = 0;
  int guruKarma = 0;
  bool found = false;
};

// `locationId` and `levelId` are the config ids ("location00", "level00"). A level that is not in the document comes
// back with found false and zeros.
LevelGoals readLevelGoals(std::string_view xml, std::string_view locationId, std::string_view levelId);

}  // namespace choco::games::rachel
