#pragma once

#include <cstddef>
#include <vector>

#include "index.h"

namespace fl {

struct Situation;  // pilot.h

struct RouteQuery {
    int cargo = 0;              // hold size, in cargo units
    double credits = 0.0;       // money available to buy with; 0 means no limit
    int maxJumps = -1;          // longest one-way trip, in jumps; -1 means any
    bool gatesOnly = false;     // travel through jump gates only
    bool avoidLocked = false;   // do not use connections that are closed at the start of a game
    bool roundTrip = false;     // also carry something back
    bool sellAnywhere = false;  // also sell where the base does not list the commodity (it then pays the plain price)
    int fromSystem = -1;        // only trips that start in this system; -1 means anywhere
    size_t limit = 50;          // how many routes to return
    const Known* known = nullptr;  // only bases landed on and connections found; null for everything
    const std::vector<char>* closed = nullptr;  // with avoidLocked: which connections are closed (see JumpFilter)
    const Situation* pilot = nullptr;  // buy only what this pilot's level and standing allow, and use no base
                                       // the story has closed; null for anyone's
    bool skipHostile = false;   // with a pilot: neither buy nor sell where the base's owners are hostile to them
};

// One load carried from one base to another.
struct Leg {
    int good = -1;
    int buyBase = -1;
    int sellBase = -1;
    double buyPrice = 0.0;   // per unit
    double sellPrice = 0.0;  // per unit
    int units = 0;
    int jumps = 0;
    double profit = 0.0;     // units x (sellPrice - buyPrice)
};

struct Route {
    Leg out;
    bool hasBack = false;  // round trips only: false when nothing is worth carrying back
    Leg back;
    int jumps = 0;               // all jumps flown, both ways for a round trip
    double profit = 0.0;         // out, plus back if there is one
    double profitPerJump = 0.0;  // profit / jumps (a trip inside one system counts as one)
};

// Best first: highest profit, then fewest jumps, then by name so that the order never wobbles.
std::vector<Route> FindRoutes(const Index& index, const RouteQuery& query);

// Whether a route found earlier is still one to fly for a player who knows this much (null: all of
// it): they have landed on its bases, what it carries is still sold where it is bought, and the base it
// goes to still lists it. Whether it would be found again today is another question: that also
// depends on the purse, the hold and where the pilot is, all of which change while it is being flown.
bool StillTraded(const Index& index, const Route& route, const Known* known);

// The same load by another way: so many jumps out and, for a round trip, so many back (else 0).
void SetJumps(Route* route, int out, int back);

enum class RouteColumn { Commodity, BuyBase, BuyPrice, SellBase, SellPrice, Units, Jumps, Profit, ProfitPerJump };

// Reorders routes by one column of the way out (names in alphabetical order, numbers by size).
// Routes that tie stay in the order they were in.
void SortRoutes(const Index& index, std::vector<Route>* routes, RouteColumn column, bool descending);

}  // namespace fl
