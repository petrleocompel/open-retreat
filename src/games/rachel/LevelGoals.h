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
  int guruSilver = 0;  // <guru><silver value>, the client-crown payout
  int guruGold = 0;    // <guru><gold value>, the both-thresholds payout
  bool found = false;
};

// The result dialog's one crown. The string table (help5_text_4) says the higher client count is the silver crown
// and both the higher client count and the higher karma are the gold crown. A karma-only result is no crown.
enum class GuruTier { None, Silver, Gold };

struct GuruAward {
  GuruTier tier = GuruTier::None;
  int count = 0;       // guruSilver or guruGold, shown as "+N"
  std::string name;    // the resolved string-table label ("SILVER!" / "GOLD!"), empty until the dialog fills it
};

// `locationId` and `levelId` are the config ids ("location00", "level00"). A level that is not in the document comes
// back with found false and zeros.
LevelGoals readLevelGoals(std::string_view xml, std::string_view locationId, std::string_view levelId);

// A threshold of 0 is not a goal. Silver needs the client threshold only; gold needs both.
GuruAward scoreGuruAward(int nirvana, int karma, const LevelGoals& goals);

}  // namespace choco::games::rachel
