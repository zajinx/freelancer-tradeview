#pragma once

#include <windows.h>

namespace tv::d3d {

// Called from DllMain. Redirects rp8.dll's import of d3d8.dll!Direct3DCreate8 through TradeView.
//
// From there on the game is handed TradeView's own pass-through objects in place of IDirect3D8 and
// IDirect3DDevice8: every call is forwarded unchanged to the real object, and CreateDevice, Reset,
// Present and Release are where the overlay gets its turn.
//
// Nothing that belongs to anyone else is modified: not d3d8.dll, not dxwrapper.dll, not d3d9.dll or
// ReShade, not even the real objects' method tables. That is deliberate. Other software hooks those
// objects by patching their method tables in place and finding its way back by the table's address
// (Windows' own compatibility layer does exactly this the first time a program runs from a new
// folder), and any scheme that swaps or copies a table breaks them.
//
// Returns false (after logging one line) if the import is not there.
bool InstallCreateHook();

// Scene statistics for the step 1 measurements.
struct SceneStats {
    unsigned beginScenePerFrame = 0;  // BeginScene calls the game made in the last complete frame
    unsigned endScenePerFrame = 0;
    unsigned maxScenesPerFrame = 0;
    unsigned resets = 0;
    unsigned devicesCreated = 0;
};
const SceneStats& GetSceneStats();

}  // namespace tv::d3d
