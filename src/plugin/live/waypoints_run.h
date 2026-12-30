// The waypoints' button of the Map, and the running game behind it. The page says what the player wants, and in the next frame
// it is done on the thread the game draws on (waypoints.h), and the page is told. With waypoints = off in the ini nothing here does
// anything, and as long as the button is not on the screen and nothing of ours is in the game, the game is asked nothing.
#pragma once

#include <cstdint>

#include "fldata/waypoints.h"

namespace tv::live {

// How it stands with the running game.
enum class WaypointsState {
    NotAsked,
    Ready,
    NotOffered,    // server.dll lacks one of the functions: this is another version of the game. For good
    Off,           // something failed. For good
    OtherPlayers,  // not a single-player game
    Nobody,        // no pilot is in the game: the main menu, or a game that is being loaded
    Mission,       // one is accepted: the game's own buttons for this are off as well, and its navigation shows the objectives
};

struct GameWaypoints {
    // By the page.
    bool shown = false;  // in this frame: the button is there, with a way behind it
    enum class Wish { Nothing, Set, Empty };
    Wish wish = Wish::Nothing;
    fl::WaypointList list;  // to set

    // For the page.
    WaypointsState state = WaypointsState::NotAsked;
    bool ours = false;      // what is in the game was set by this button
    uint32_t dockedAt = 0;  // CreateId of the base the pilot is docked at; 0: in space, or not known
    uint32_t system = 0;    // CreateId of the system the pilot is in; 0: not known
    enum class Answer { None, Set, NotSet, Emptied, NotEmptied };
    Answer answer = Answer::None;  // to the last wish; the page takes it and puts None there
    int count = 0;                 // how many were set
};

// Once per frame, before the window is drawn.
void WaypointsFrame(GameWaypoints* page);

// For the tests: as if the game had just been started.
void WaypointsAsAtTheStart();

}  // namespace tv::live
