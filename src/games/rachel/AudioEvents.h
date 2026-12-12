#pragma once

#include <memory>

#include "assets/AssetFS.h"
#include "audio/EventTable.h"

namespace choco::games::rachel {

// SoundEvent table for the CAD bank beside assets/ (docs/re/rachel-audio.md). Null when the bank has no project;
// the app then keeps every CADI name silent.
std::unique_ptr<const audio::EventTable> cadiAudioEvents(const assets::AssetFS& fs);

}  // namespace choco::games::rachel
