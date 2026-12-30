// Whether a ship of the player can land at a base, and why not. The one place that says so: whatever offers a base as
// the end of a flight, or tells of one, asks here.
//
// A ship docks with an object in space that names the base in `dock_with`; `base` alone only says that the object is
// the base. What it can dock with there are the docking_sphere lines of the object's archetype, and which of those a
// ship may use is its own mission_property. The game's Content.dll goes by the same two lists when a ship asks to dock.
#pragma once

#include <string>
#include <string_view>

namespace fl {

struct Index;      // index.h
struct Situation;  // pilot.h

// Kinds of dock, as bits: what a base has (Base::docks), and what a ship may use (Ship::docks).
struct Dock {
    enum : unsigned {
        Berth = 1,       // a hangar, a landing pad or a planet's docking ring
        MoorSmall = 2,
        MoorMedium = 4,  // transports
        MoorLarge = 8,   // liners and warships
        AnyShip = 16,    // what jump gates and airlocks have: the game asks nothing of the ship there
        NotKnown = 32,   // there may be a dock: something about it could not be read, or is not a word the game has
    };
};
unsigned DockOf(std::string_view sphere);      // the first word of a docking_sphere line; NotKnown for any other word
unsigned DocksFor(std::string_view property);  // a mission_property line; 0 for any other word

enum class Landing {
    Open,       // also where it is not known: a base is shut out only where everything about its docks was read
    WrongDock,  // ships dock there, but not one like this
    NoWayIn,    // nothing in space leads into it
};

// For the pilot's own ship, or without a pilot for the ships the game sells. Those use berths, and so does a ship
// that is not known or says nothing about it. What the story has closed for now is another question: Situation::Closed.
Landing LandingAt(const Index& index, const Situation* pilot, int base);
inline bool CanLand(const Index& index, const Situation* pilot, int base) { return LandingAt(index, pilot, base) == Landing::Open; }

// Why not, as a sentence; empty where it is open. It says "here", or with `names` which bases it is about, all of them
// shut for the same reason.
std::string WhyNoLanding(const Index& index, const Situation* pilot, int base, std::string_view names = {});

}  // namespace fl
