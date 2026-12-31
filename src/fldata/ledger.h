// The trading record of a line of snapshots: what was bought where and sold where, and what came of it.
//
// It is made from the events (events.h), so what they work out by rule is worked out here too: the
// prices are listed prices, and where a trade was made can be a guess. Only commodities make runs.
// Ships, equipment, supplies, mission pay and the rest are added up beside them, so that everything
// together is the change in the pilot's credits.
#pragma once

#include <vector>

#include "events.h"

namespace fl {

struct Ledger {
    // One good carried from one base to another, all the times it was. What is sold is taken from
    // what was loaded first.
    struct Run {
        enum class Origin {
            Bought,
            PickedUp,  // from wrecks: it cost nothing, and `from` is not known
            Unknown,   // it was aboard when the record begins; what it cost is not known and counts as nothing
        };
        Thing good;
        Origin origin = Origin::Bought;
        Place from, to;
        int units = 0;
        double spent = 0.0;    // on the units sold here
        double earned = 0.0;
        double Profit() const { return earned - spent; }
        int trips = 0;
        // Time played between loading and selling, as near as the snapshots tell, over all trips.
        // Several goods in the hold at once each have the whole time.
        double seconds = 0.0;
        double PerHour() const { return seconds > 0.0 ? Profit() / seconds * 3600.0 : 0.0; }
        bool addsUp = true;    // Money::AddsUp for every trade in it, and no other base fits (Event::PlaceIsKnown)
    };
    std::vector<Run> runs;     // the most profit first

    struct GoodRecord {
        Thing good;
        int bought = 0, pickedUp = 0, sold = 0, lost = 0;
        int held = 0;            // still aboard
        double spent = 0.0;      // on all that was bought
        double earned = 0.0;
        double heldCost = 0.0;   // what is still aboard cost this
        int heldFree = 0;        // of what is still aboard, what counts as nothing there: picked up, or of unknown origin
        double Profit() const { return earned - spent + heldCost; }  // what was lost is a loss
    };
    std::vector<GoodRecord> goods;  // the most money moved first

    double seconds = 0.0;      // time played over the whole line
    double first = 0.0;        // credits in its first snapshot
    double last = 0.0;         // and in its last: first + all of these
    double goodsSpent = 0.0;   // below zero, as everything that was paid
    double goodsEarned = 0.0;
    double ships = 0.0;
    double equipment = 0.0;
    double supplies = 0.0;     // ammunition, repair kits, shield batteries
    double missions = 0.0;     // pay that is known
    double otherIncome = 0.0;  // not accounted for: mission pay that is not known, for the most part
    double otherCosts = 0.0;   // below zero

    // Which of these have an amount in them that was worked out from the listed prices without the credits coming out
    // (Money::Estimated), or that is left over beside such a one. The files are today's: where a mod has changed the prices since,
    // these sums change with it.
    struct Guessed {
        bool goodsSpent = false, goodsEarned = false, ships = false, equipment = false, supplies = false, otherIncome = false, otherCosts = false;
    };
    Guessed guessed;

    double TradeProfit() const { return goodsEarned + goodsSpent; }
    double PerHour() const { return seconds > 0.0 ? (last - first) / seconds * 3600.0 : 0.0; }
};

// `stretches` as StretchesOf gives them for one line of these snapshots.
Ledger MakeLedger(const Catalog& catalog, const std::vector<Snapshot>& snapshots, const std::vector<Stretch>& stretches);

}  // namespace fl
