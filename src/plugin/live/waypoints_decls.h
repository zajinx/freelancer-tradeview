// The one function of the game that takes waypoints; see game_decls.h for how such a declaration comes about. The game
// answers its own "Best Path" button through it. That it takes a player, bytes and their number is in its name; what the bytes
// are was read in the game's code (fldata/waypoints.h has them).
#pragma once

#include "game_decls.h"

namespace pub {
namespace Player {
TV_GAME_API int __cdecl ReturnBestPath(unsigned int player, unsigned char* data, int size);
}  // namespace Player
}  // namespace pub
