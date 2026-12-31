// A way through space as the game's own navigation takes it: the points it marks, one after the other. From a way the
// Map draws to the bytes the game is handed; the handing over is in the plugin (live/waypoints.h).
#pragma once

#include <cstddef>
#include <cstdint>
#include <string>
#include <string_view>
#include <vector>

#include "universe.h"

namespace fl {

struct PatrolMap;  // exposure.h: where the objects are

// One point. The game takes the object there for the target, so that its own "Go To" and "Dock" work on it.
struct Waypoint {
    float x = 0.0f, y = 0.0f, z = 0.0f;  // in its system, as in that system's file
    uint32_t object = 0;                 // CreateId of the object's nickname; 0: a bare point
    uint32_t system = 0;                 // CreateId of the system's nickname
};

// The game keeps 99, and one of them goes to what WaypointsPacket says of the last one.
constexpr size_t kMostWaypoints = 98;

struct WaypointList {
    enum class State {
        NoWay,     // nothing was asked for, or the jumps do not lead from the one base to the other
        NotKnown,  // the files do not say where one of the points is, or have not been read. None is guessed, and none left out
        TooMany,
        Elsewhere, // the pilot is in none of the systems it goes through, or has yet to go to the base it begins at, with no jumps given that lead there
        Ready,
    };
    State state = State::NoWay;
    std::vector<Waypoint> points;     // only when it is Ready
    std::vector<std::string> names;   // of the objects, one for each point: for the log
    size_t behind = 0;                // points at the beginning of the way that are not among them, as the pilot is past them
};

struct WayToFly {
    int from = -1, to = -1;      // bases (Universe::bases)
    bool beginAtFrom = false;    // the pilot has yet to go to the first one, so it is a point as well
    std::vector<int> jumps;      // one for each step from system to system (Universe::jumps), in order
    uint32_t in = 0;             // CreateId of the system the pilot is in; 0: not known, and it is the whole way
    std::vector<int> before = {};  // with beginAtFrom, from another system than the first base's: the jumps that take the pilot to that one
    int fromSystem = -1;         // with `from` -1: the way begins in this system and at no base (Universe::systems), for what is aboard already
};

// The object of each jump, in the system it is left by, and where a ship docks at the base at the end. The game marks nothing but the
// first point of its list, and only in the system that is in. So the list begins in the pilot's, wherever on the way that is, or
// with the jumps that lead from there to where the way begins.
WaypointList FindWaypoints(const Universe& universe, const PatrolMap& places, const WayToFly& way);

// The jumps of the shortest way from one system to another under those rules; where a gate and a hole would both do, it is the gate.
// Empty: there is none, or it is one and the same system.
std::vector<int> JumpsThere(const Universe& universe, int from, int to, const JumpFilter& filter);

// The jump that takes a ship from one system to another by a connection of that kind, as the map draws it: between two
// systems there can be more than one object of a kind. One that is known and not closed comes before others. -1 if there is none.
int JumpBetween(const Universe& universe, int from, int to, JumpKind kind, const Known* known, const std::vector<char>* closed);

// What pub::Player::ReturnBestPath of the game's server.dll takes. Without any point it is the one that empties the game's
// list. Empty itself if there are more than kMostWaypoints.
//
// For the last point the game does not go by the object it is given, but by the one the player last asked its own "Best Path"
// for. So the last one is there twice, the second time as a bare point, and the first of the two keeps its object.
std::vector<unsigned char> WaypointsPacket(const std::vector<Waypoint>& points);

// Whether the story is showing the pilot of that save the way to its next meeting: that way goes to the same place as the
// player's own waypoints, and is not shown while there are any.
bool StoryPathWaiting(std::string_view saveText);

}  // namespace fl
