// Where what the pilot has aboard can be sold. FindRoutes (routes.h) says what to buy where, with what is in the purse; this
// is for a load that is in the hold already, from wherever the pilot is.
#pragma once

#include <vector>

#include "index.h"
#include "ledger.h"
#include "pilot.h"

namespace fl {

struct HoldQuery {
    const Situation* pilot = nullptr;  // whose hold it is, and where the way begins; without one there is nothing to sell
    const Known* known = nullptr;      // only bases landed on and connections found; null for everything
    const AskedPrices* asked = nullptr;  // what the traders give now (PriceNow); null for the prices of the files
    // As in RouteQuery. What is closed is what is closed to the pilot.
    int maxJumps = -1;
    bool gatesOnly = false;
    bool avoidLocked = false;
    bool skipHostile = false;
};

// One base that takes the load.
struct HoldBuyer {
    int base = -1;
    double price = 0.0;    // for one unit
    int jumps = 0;         // from the system the pilot is in; 0 also for the base they are docked at
    double brings = 0.0;   // for all that is aboard
    double perJump = 0.0;  // that by the jumps (a trip inside one system counts as one, as in Route)
};

struct HoldSale {
    int good = -1;
    int units = 0;
    // Best first: what brings the most, then the fewest jumps, then by name. Empty: under these rules there is none.
    std::vector<HoldBuyer> buyers;
};

// Every commodity aboard, once. What brings the most first; what nobody takes last. Ammunition, equipment, ships' computers and
// whatever else takes no room in a hold are none of them: that is for the ship.
std::vector<HoldSale> SellTheHold(const Index& index, const HoldQuery& query);

// How many units of a good are aboard, if it is a commodity; else 0.
int UnitsAboard(const Index& index, const Situation& pilot, int good);

// What that base gives for so many units, that many jumps away: the numbers of a HoldBuyer.
HoldBuyer BuyerAt(const Index& index, const AskedPrices* asked, int good, int units, int base, int jumps);

// Whether a base that was picked for it still takes it from this pilot: they know it, it lists the good, a ship of theirs can
// land there. Whether it would be found again under the rules of the list is another question, as with StillTraded.
bool StillBuys(const Index& index, int good, int base, const Known* known, const Situation* pilot);

enum class BuyerColumn { Base, Price, Jumps, Brings, PerJump };
// Those that tie stay in the order they were in.
void SortBuyers(const Index& index, std::vector<HoldBuyer>* buyers, BuyerColumn column, bool descending);

// What the pilot paid for that many units of a good, by the ledger: listed prices, so near enough and no more. False where it
// is not known, for all of them: some were picked up, or were aboard when the record begins; or the record has another number
// aboard than the save, as it has for a moment after the game has saved.
bool PaidForLoad(const Ledger& ledger, int good, int units, double* paid);

}  // namespace fl
