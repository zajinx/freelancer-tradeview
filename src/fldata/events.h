// What happened between two snapshots of a career, and the flights that makes.
//
// A save says where things stand, not how they came to be so. Some of what happened in between is
// there to read: ships destroyed, places first seen, the level, standings, missions finished. The
// rest is worked out by the rules below, and every event says which of the two it is. No event
// has a wording of its own; each carries what it takes to word it, names included.
//
// The rules for what is worked out:
//   - Where a trade was made: a base the pilot is known to have been at in between, which are the one
//     they were docked at before, the ones landed on for the first time, and the one they are
//     docked at now. (A base landed on again in between leaves no trace.) Of those that sell a thing the
//     cheapest, of those that take it the best payer. The first and the last of these bases only come into it if no
//     other will do where by the save nothing was to be done there any more, or yet: the game saves by itself as the pilot
//     leaves a base, with all that was done there, and at some points of the story as they land (MadeOnLeaving and
//     MadeOnLanding; one of neither kind is taken for the second, but then every place is a guess). The same goes for what
//     else is done at a base. Should another choice
//     make the credits come out to the last one, that one is taken: any one or two things traded
//     elsewhere, picked up or lost instead, or everything sold at one and the same base. (Not where a
//     mission was finished whose pay is not known: that would be chance.)
//   - What it was worth: the base's listed price. Used equipment fetches 0.3 of it, times its
//     condition, also what is built into a ship that is traded in; that ship's hull 0.8 (see kUsedEquipmentRate). Repairs and
//     mission pay of the story are not known, so they end up in what is left over (OtherMoney).
//   - Bought or picked up: picked up if no base in between sells it, or if ships were destroyed and it is no
//     more than wrecks give: under a quarter of the hold of a commodity; of what is used up in flight
//     no more than ten, and no more than one repair kit or battery for every two ships, two rounds a ship.
//   - What is new on a new ship came with it if the base sells the ship so; if not, it was bought
//     there, or at another base in between that sells it. A scanner, say, that the old ship had the same of was
//     sold and paid anew: the game carries over nothing that is built in. A shield generator can be carried over:
//     where both ships have the same one, that is said only if the credits then come out. What is left of the old
//     ship stays with whoever sells the new one, who pays for it: nothing built into it is ever just gone.
//   - What is used up in flight and is fewer after a flight was used, not sold.
//   - The way flown: the fewest jumps that take in every system and jump hole new to the later save and
//     the system of every base first landed on, by connections that save has on its map (a jump hole:
//     has as used) and that were not closed to the pilot all along.
//   - A change in standing counts from 0.005, which is what shows with two decimals, or if it
//     crosses into or out of hostile or friendly.
#pragma once

#include <cstdint>
#include <string>
#include <unordered_map>
#include <vector>

#include "index.h"
#include "snapshot.h"

namespace fl {

// What the game pays for used things, as a part of the list price. In no file: both were read in the game's own
// code, and docs/references.md (Prices) says where. The 0.8 is for the hull alone; an engine, a power plant, a scanner and a
// tractor beam that go with it fetch what other used equipment does. The 0.8 has been seen in the saves, to the credit; the
// 0.3 has not yet. No line is worded by that: whatever it was, "exactly" needs credits that come out (Money::AddsUp).
// What is used up in flight, and commodities, go at the full price.
constexpr double kUsedEquipmentRate = 0.3;
constexpr double kUsedShipRate = 0.8;
constexpr double kSmallestStandingChange = 0.005;

enum class Ware {
    None,
    Commodity,
    Supplies,   // used up in flight: ammunition, repair kits, shield batteries, countermeasures
    Equipment,  // guns, shields, engines, ...
};

// Something with a name. What the index points into depends on the event (see EventKind).
struct Thing {
    int index = -1;        // -1: there is none, or the install does not know it
    uint32_t id = 0;       // the hash the save has for it, where it has one
    std::string nickname;
    std::string name;      // UTF-8; the nickname where the game has no name; empty if unknown
};

struct Place {
    int system = -1;  // Universe::systems
    int base = -1;    // Universe::bases; -1 in space
    std::string systemName;
    std::string baseName;
    bool Known() const { return system >= 0 || base >= 0; }
};

// One jump of a way.
struct Hop {
    int jump = -1;  // Universe::jumps
    int from = -1, to = -1;  // Universe::systems
    JumpKind kind = JumpKind::Other;
    std::string name;  // of the gate or hole
    std::string fromName, toName;
    bool fresh = false;  // one of its ends came onto the map, or it was first used, in this very stretch
};

enum class EventKind {
    Began,           // the first snapshot there is: place, credits (all the pilot had)
    // At a base
    Repaired,        // damage that is gone: count parts, before the worst of them
    Sold,            // what (a good), ware, count, unitPrice
    ShipChanged,     // what (a ship), old (a ship); credits: the hulls only, what is fitted has its own events
    Removed,         // equipment no longer fitted: what (a good), count; traded: how many of them are gone, so sold
    Fitted,          // equipment fitted: what (a good), count; traded: how many are new, the others were in the hold
    Bought,          // as Sold
    MissionTaken,    // what (the faction that offered it), against, place, amount (the pay); story: name and text
    // In flight
    Left,            // place: the base
    Travelled,       // way, count (jumps), supported
    FoundSystem,     // place: a system entered for the first time
    FoundBase,       // place: a base landed on for the first time
    UsedHole,        // way (one hop): a jump hole flown through for the first time
    FoundHole,       // way (one hop): a jump hole that came onto the map, not flown through
    Charted,         // count: other things new on the map, gates and the bases landed on left out
    Destroyed,       // what (a ship), count
    Damaged,         // count parts, after the worst of them
    PickedUp,        // as Sold, without a price
    Used,            // Supplies that are fewer now: what, count
    Lost,            // what no base in between takes: jettisoned, destroyed, or handed over for a mission
    MissionDone,     // count; what (the faction), against, credits where the pay is known; story
    MissionFailed,   // as MissionDone, no credits
    MissionGivenUp,  // as MissionFailed
    StoryReached,    // number, numberBefore; name: the save's title where the game saved at this point by itself
    StoryNote,       // textId, text: a page of the diary the game keeps
    Landed,          // place: the base
    // All in all
    LevelChanged,    // number, numberBefore
    StandingChanged, // what (a faction), before, after, crossing
    OtherMoney,      // what the events above do not account for
};

enum class When {
    AtStart,  // at the base the pilot was docked at before
    Flight,   // on the way, bases landed on in between included
    AtEnd,    // at the base the pilot is docked at now
    Overall,  // not to be placed
};

// How well the credits of an event are known.
enum class Money {
    None,       // it moved none, or it is not known to
    Estimated,  // listed prices
    AddsUp,     // listed prices, and with them the credits of the stretch come out to the last one (see Event::otherPlace)
    Exact,      // read from the saves
};

enum class Crossing { None, BecameHostile, NoLongerHostile, BecameFriendly, NoLongerFriendly };

struct Event {
    EventKind kind = EventKind::OtherMoney;
    When when = When::Overall;
    bool exact = false;      // read from the saves; false: worked out, by the rules above
    double credits = 0.0;    // what it did to the pilot's credits, whole credits
    Money money = Money::None;
    Place place;
    // Sold, Bought, Removed, Fitted and ShipChanged, with Money::AddsUp: the credits come out as well, within one, with
    // this done at another of the bases of the stretch. Dealers pay the same for used equipment nearly everywhere.
    // Or `place` is one at which by the saves nothing can have been traded any more, or yet: the pilot was back there and
    // left no trace, or it is chance. Or one of the two saves is of no known kind (MadeNobodyKnowsWhen).
    bool otherPlace = false;
    // Whether `place` is known, and not only the likeliest: the credits come out with it and with no other. If they
    // do not come out it is not known even when there is one base only, as a base landed on again leaves no trace.
    bool PlaceIsKnown() const { return money != Money::Estimated && !otherPlace; }
    Thing what;
    Thing old;               // ShipChanged: the ship before
    Thing against;           // missions: the faction they are flown against
    Ware ware = Ware::None;
    int count = 0;
    int traded = 0;
    double unitPrice = 0.0;  // the listed price of one, before kUsedEquipmentRate
    double amount = 0.0;     // MissionTaken: what it pays
    double before = 0.0, after = 0.0;
    int number = 0, numberBefore = 0;
    Crossing crossing = Crossing::None;
    bool withShip = false;   // Fitted, Removed: the ship was changed as well, and this may have come with it
    bool story = false;      // missions: one of the story's own
    bool forMission = false; // goods that belong to a mission
    bool supported = true;   // Travelled: the later save bears out every connection of the way
    std::vector<Hop> way;
    uint32_t textId = 0;     // a text of the resource DLLs
    std::string text;        // that text, UTF-8
};

// An index's things by the hashes a save names them with. Keep the index alive while this is used.
class Catalog {
public:
    explicit Catalog(const Index& index);

    const Index& index;

    Thing Good(uint32_t id) const;     // a good, by its own nickname or its equipment's; Thing::index into GoodsData::goods
    Ware WareOf(uint32_t id) const;
    Thing Ship(uint32_t id) const;     // GoodsData::ships
    Thing Faction(std::string_view nickname) const;  // Factions::factions
    Thing FactionById(uint32_t id) const;            // by FactionId
    Thing FactionByName(uint32_t textId) const;      // by the text id of its name, long or short
    Place At(int system, int base) const;
    Place Of(const Snapshot& save) const;            // where the pilot is
    int BaseIndex(uint32_t id) const;
    int SystemIndex(uint32_t id) const;
    std::string Text(uint32_t textId) const;
    Hop MakeHop(int jump) const;
    uint32_t JumpId(int jump) const { return jumpIds_[static_cast<size_t>(jump)]; }
    int HullOf(int ship) const;                      // the good that is the ship's hull; -1 if there is none
    bool SellsShip(int base, int ship) const;
    int ComesWithShip(int base, int ship, int good) const;  // how many of this the ship as sold there has fitted
    bool HasEquipmentDealer(int base) const;

private:
    std::unordered_map<uint32_t, int> goods_, equipment_, ships_, bases_, systems_, factions_, factionNames_;
    std::vector<uint32_t> jumpIds_;
    std::vector<int> hulls_;
    struct ForSale {
        int ship = -1;
        int package = -1;  // GoodsData::goods
    };
    std::vector<std::vector<ForSale>> shipsSold_;  // per base: the ships it has for sale
    std::vector<char> dealers_;
};

// The way between two snapshots by the rule above, ends included; empty if the pilot never left
// the system, or a place is not in the index. *supported (may be null): see Event::supported.
std::vector<Hop> WayFlown(const Catalog& catalog, const Snapshot& before, const Snapshot& after, bool* supported);

// Everything that happened from one snapshot to one that follows it, in the order it may have
// happened. The credits of the events add up to the change in the pilot's credits.
std::vector<Event> EventsBetween(const Catalog& catalog, const Snapshot& before, const Snapshot& after);

// From one snapshot of a line to the next. The first has none before it, and one event (Began).
struct Stretch {
    int before = -1, after = -1;  // into the snapshots
    std::vector<Event> events;
};
// `line` lists snapshots, each following the one before it: a career's line, or a branch with the snapshot
// it left from in front (which then counts as the beginning).
std::vector<Stretch> StretchesOf(const Catalog& catalog, const std::vector<Snapshot>& snapshots, const std::vector<int>& line);

// The stretches put together from one base to the next. What was done at a base before leaving
// belongs to the flight that leaves it, if there is a save from before it was done; if the first save at that base is the one
// the game made as they left, it belongs to the flight that ended there. Where no save was made at a base, a flight
// takes it in and is only known to have stopped there.
struct Flight {
    enum class State {
        Landed,   // it ended at `to`
        InSpace,  // the last snapshot was made on the way
        OnBase,   // nothing flown yet: the pilot is still at `from`
    };
    State state = State::Landed;
    int first = -1, last = -1;         // the snapshots it begins and ends with
    Place from, to;                    // from is in space for a career whose first save was made there
    std::vector<Place> stops;          // bases first landed on along the way, in no known order
    double seconds = 0.0;              // time played, time on the bases included
    uint64_t began = 0, ended = 0;     // Snapshot::savedAt of the two
    double credits = 0.0;              // change over the flight
    // What of it was spent at `to`, after the landing: goods, equipment, a ship. It is no cost of this flight but for what comes
    // next, and it is in this one because the first save the game makes by itself after a landing is made on leaving again.
    // What was taken off the ship and sold there, and the old ship, go against the price of the new things; if they fetched more,
    // nothing is left out. A gun sold out of the hold is income like any other. Never above 0.
    // Left in `credits` and not counted here, as the saves do not tell or tell otherwise:
    //   - what can as well have been bought before the flight or on the way: another base that comes into question sells it too;
    //   - what stands at a base where by the save nothing had been bought yet (MadeOnLanding), or nobody knows (MadeNobodyKnowsWhen);
    //   - what was sold again there before leaving, by a later save.
    // Where a save was made between landing and buying, what was bought is in the next flight to begin with.
    double boughtToGoOn = 0.0;
    bool onwardIsKnown = true;         // the sum above: false if it is an estimate, and then credits - boughtToGoOn is one as well
    bool onwardTradedIn = false;       // something old went against it
    int jumps = 0;
    int destroyed = 0;
    int missions = 0;                  // done, the story's included
    struct Load {
        Thing good;
        int count = 0;
    };
    std::vector<Load> cargo;           // commodities aboard in its last save: on arrival, or when leaving again
    // By the computer's clock one of its saves was made before the one it follows (Lineage::againstClock): that they belong
    // together is what is likely, and not known. For who has the lineage to fill in; FlightsOf does not know it.
    bool againstClock = false;
    // The events of all its stretches. The same thing done twice (the same good bought at the same base,
    // a standing that moved again) is one event.
    std::vector<Event> events;
};
std::vector<Flight> FlightsOf(const Catalog& catalog, const std::vector<Snapshot>& snapshots, const std::vector<Stretch>& stretches);

// Flight::boughtToGoOn, onwardIsKnown and onwardTradedIn of a flight that landed in `landing`, between the saves `before` and `after`.
// FlightsOf does this. It is for who puts flights together one at a time: what was sold again before leaving is only known from what
// follows, which is `stretches` from `next` on, up to where the ship leaves. Their saves are places in `snapshots`.
void FindBoughtToGoOn(const Catalog& catalog, const Snapshot& before, const Snapshot& after, const Stretch& landing, const std::vector<Snapshot>& snapshots,
                      const std::vector<Stretch>& stretches, size_t next, Flight* flight);

}  // namespace fl
