// The window's clicks and chirps: the game's own interface sounds, played through Windows.
#pragma once

#include "data/game_data.h"

namespace tv::sound {

// Plays one of the game's interface sounds. Returns at once: the playing is done on a thread of
// its own, so that a slow sound device never holds up a frame. Does nothing while the sounds have
// not been read yet, when they are turned off, and after Windows has once refused to play one.
// A pointer passing over something does not cut short a sound that is still playing.
void Play(data::Cue cue);

}  // namespace tv::sound
