// How the bases' owners regard a pilot, and what that keeps the pilot from buying.
#pragma once

#include "index.h"
#include "pilot.h"

namespace fl {

enum class Attitude { Hostile, Neutral, Friendly };

// How a faction treats a pilot it regards this much (-1 to 1). The game's own list of standings
// turns red at -0.6 and green at 0.6; the files this library reads do not hold those two numbers,
// they are what players and mod makers have long reported.
Attitude AttitudeAt(double standing);

// The pilot's standing with whoever owns a base. False, with *standing 0, where the base has no
// owner in the index (or is not one of its bases).
bool StandingAt(const Index& index, const Situation& pilot, int base, double* standing);

// What a pilot is short of to buy one line of a base's market.
struct Refusal {
    bool level = false;     // the line asks for a higher level
    bool standing = false;  // the line asks for better standing with the base's owners
    bool Any() const { return level || standing; }
};
Refusal CannotBuy(const Index& index, const Situation& pilot, int base, const MarketGood& line);

}  // namespace fl
