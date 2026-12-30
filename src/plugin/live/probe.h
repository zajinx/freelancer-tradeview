// The live probe: with live = probe in the ini, the pilot's live state is read once a second
// through functions the game's server.dll exports, and written to the plugin's log, so that it can
// be compared with the save game. It only reads. Without that line nothing here does anything.
#pragma once

#include <cstdint>
#include <string>

namespace tv::live {

// The nickname the game made this number from: a system, base, good or ship. Empty while the plugin's data
// is not there, and for anything else.
std::string NameOfId(uint32_t id);

// Once per frame, on the thread the game draws on, after the overlay has started.
void OnFrame();

}  // namespace tv::live
