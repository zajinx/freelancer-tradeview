// The live probe: with live = probe in the ini, the pilot's live state is read once a second
// through functions the game's server.dll exports, and written to the plugin's log, so that it can
// be compared with the save game. It only reads. Without that line nothing here does anything.
#pragma once

namespace tv::live {

// Once per frame, on the thread the game draws on, after the overlay has started.
void OnFrame();

}  // namespace tv::live
