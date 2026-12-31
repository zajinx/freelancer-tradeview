// Whether the running game is one with others. There the server keeps the pilot, and no save on this computer tells of them: what
// the window knows of a pilot is another one's then, that of the newest single-player save, or nothing. The words that say so are in
// ui/head_line.h.
//
// It is one question to the game, through a function common.dll exports (SinglePlayer), found by its name. It changes nothing.
#pragma once

namespace tv::live {

// As the game said at the last look, and false while it has not been asked or cannot be. So false is no promise that this is a
// single-player game, and the words that go with it have to hold in both. Call it once a frame while the window is open, on the thread
// the game draws on, with GetTickCount64(): the game is asked four times a second, and not at all while the window is closed.
bool InMultiplayer(unsigned long long now);

// For the tests: as if the game had just been started.
void MultiplayerAsAtTheStart();

}  // namespace tv::live
