// Ways to carry something past those who look for it, and whom to be on better terms with first.
//
// Every number that depends on how watched the way is (Watch, and what is worked out from it) is
// an estimate: exposure.h says how it is made.
#pragma once

#include <array>
#include <cstddef>
#include <vector>

#include "contraband.h"
#include "exposure.h"

namespace fl {

// One system of a way.
struct WayLeg {
    int system = -1;
    int arriveBy = -1;    // the jump that leads in (Universe::jumps); -1 for the first: off the base
    int leaveBy = -1;     // the jump that leads out; -1 for the last: down to the base
    bool straight = false;  // past the trade lanes, across open space: longer, and less watched
    bool danger = false;    // the straight line runs through a star or a planet: fly round it
    double hullDamage = 0.0, hullAtEnds = 0.0;  // what milder zones on the way take off the ship (Passage)
    double openMetres = 0.0, laneMetres = 0.0;
    // How it is flown. One flight, from end to end; more where the quietest way goes by another of the
    // system's places to stay clear of the patrols. The above is of all of them together. None where the
    // files put one end of it nowhere.
    struct Flight {
        int to = -1;  // SystemPatrols::places
        bool straight = false, danger = false;
        double hullDamage = 0.0, hullAtEnds = 0.0, openMetres = 0.0, laneMetres = 0.0;
    };
    std::vector<Flight> flights;
    Watch watch;
    struct Seen {
        Watcher who;
        double standing = 0.0;            // the pilot's with them; 0 without a pilot
        Meeting meeting = Meeting::Scans; // what they do when they meet the pilot
        bool announces = true;            // whether they say that they are about to scan
    };
    std::vector<Seen> seen;               // the law first, then by how many patrols
};

// A faction the pilot has something to settle with, or would do well to.
struct ToSquare {
    int faction = -1;
    bool lawful = false;
    double standing = 0.0;
    bool ownsBuyBase = false, ownsSellBase = false;
    bool hostile = false;     // attacks on sight, and lets the pilot dock nowhere
    bool wontSell = false;    // owns the base to buy at, and wants to regard the pilot better first
    bool robs = false;        // outside the law and after this cargo: leaves alone whom it likes
    bool stillScans = false;  // lawful and after this cargo: better standing stops the shooting, never the scan
    double needed = 0.0;       // with hostile or robs: that ends above this standing
    double neededToBuy = 0.0;  // with wontSell: they sell from this standing on
    std::vector<int> systems; // where on the way its ships fly, in the order of the way
    bool Settled() const { return !hostile && !wontSell && !robs; }
};

struct Way {
    std::vector<WayLeg> legs;  // empty: there is no way
    int jumps = 0;
    Watch watch;               // all the legs together
    double hullDamage = 0.0;   // the same; an estimate
    // With a pilot: the owners of both bases, and everyone along the way who is hostile or a
    // robber. Those who keep the pilot off a base come first; what is settled comes last.
    std::vector<ToSquare> toSquare;

    bool Found() const { return !legs.empty(); }
    std::vector<int> Systems() const;
};
bool SameWay(const Way& a, const Way& b);  // through the same jumps, flown the same way

enum class WayChoice {
    Shortest,  // fewest jumps; of those the least watched. By trade lane.
    Quietest,  // fewest patrols, whatever it takes: also past the trade lanes, and by way of another
               // place of the same system, where each of these spares a tenth of a patrol or more
    Balanced,  // one jump more for every patrol spared. By trade lane.
};

struct SmugglingRun {
    int good = -1, buyBase = -1, sellBase = -1;
    std::array<Way, 3> ways;
    const Way& By(WayChoice kind) const { return ways[static_cast<size_t>(kind)]; }
};

// Finds ways for one good and one pilot. Making one looks at every flight of the map once;
// after that a run takes a fraction of a millisecond. The rules' pilot should be the Exposure's.
//
// No way leaves a system and comes straight back through the same connection. A flight nobody can say
// anything about (Watch::notKnown) weighs like a heavily watched one.
//
// Keeps a reference to the index and the exposure, and what the rules point at: all have to
// outlive it.
class WayFinder {
public:
    WayFinder(const Index& index, const Exposure& exposure, const TradeRules& rules);

    SmugglingRun Plan(int buyBase, int sellBase) const;
    Way Find(int buyBase, int sellBase, WayChoice kind) const;

    // Every way of one kind out of one base, for looking at many places to sell.
    class From {
    public:
        // The way without who is on it: `legs` holds no `seen`, and `toSquare` is empty.
        Way To(int sellBase) const;
    private:
        friend class WayFinder;
        const WayFinder* finder_ = nullptr;
        int base_ = -1;
        WayChoice kind_ = WayChoice::Shortest;
        std::vector<double> cost_;  // per jump, once it is flown through
        std::vector<int> before_;   // the jump before it; -1: straight from the base
    };
    From AllFrom(int buyBase, WayChoice kind) const;

private:
    // One flight inside a system, in one go.
    struct Choice {
        Watch watch;
        double cost = 0.0;
        bool straight = false;
        const Passage* flown = nullptr;  // null: one end is nowhere
    };
    Choice Direct(int system, int from, int to, WayChoice kind) const;
    double Cost(int system, int from, int to, WayChoice kind) const;  // in one go or by turns, whichever is less
    void LookForTurns(size_t system);
    bool Back(int came, int next) const;  // the same connection, the other way
    double PerJump(WayChoice kind) const;
    WayLeg MakeLeg(int system, int from, int to, int arriveBy, int leaveBy, WayChoice kind) const;
    void Describe(int buyBase, int sellBase, Way* way) const;

    const Index& index_;
    const Exposure& exposure_;
    TradeRules rules_;
    std::vector<std::vector<int>> out_;          // per system: the jumps that may be used
    std::vector<std::vector<Watch>> byLane_;     // per system: like SystemPatrols::byLane
    std::vector<std::vector<Watch>> straight_;
    // For the quietest way, the same: the best that can be had with at least one turn on the way, and
    // where to fly first. Empty where nobody looks for the good.
    struct Turning {
        double cost;
        int first;
    };
    std::vector<std::vector<Turning>> turning_;
};

// --- what is worth doing now ----------------------------------------------------------------------------

struct RunQuery {
    int hold = 0;
    double credits = 0.0;   // to buy with; 0 means no limit, as in RouteQuery
    int fromSystem = -1;    // where the pilot is; -1: the way to the first base does not count
    int maxJumps = -1;      // longest run by its balanced way, not counting the way to it; -1 means any
    size_t limit = 10;
};

// How many units fit the hold and can be paid for; credits as in RunQuery.
int UnitsOf(double hold, double credits, double space, double price);

struct RunOffer {
    SmugglingRun run;
    CargoOffer offer;
    int units = 0;
    double cost = 0.0;       // what the load costs, and what is lost if it has to be dropped
    double profit = 0.0;     // if it gets through
    // The way the run is judged by: the balanced one where that pays. Where it does not, the one of the other two
    // that brings most for each jump, if one is known to pay; the balanced one again if none is.
    WayChoice judgedBy = WayChoice::Balanced;
    // What the run brings on the average by that way (ExpectedBy).
    double expected = 0.0;
    double expectedPerJump = 0.0;  // over approach and run, at least one
    bool WorthIt() const { return expected > 0.0; }  // false: by none of the three ways it is known to pay
    int approach = 0;        // jumps to the base where it starts
    CargoOffer back;         // the best lawful cargo from the last base to the first
    int backUnits = 0;
    double backProfit = 0.0;
};

// What a run brings on the average by one of its ways: the profit where no patrol scans, less the cost of the
// load where one does (it finds it, and the pilot drops it). What is not known of the way counts against it
// (Watch::Odds).
double ExpectedBy(const RunOffer& run, WayChoice kind);
// Whether that is more than nothing, and nothing of the way is unknown.
bool PaysBy(const RunOffer& run, WayChoice kind);
// Works out `judgedBy`, `expected` and `expectedPerJump` from the ways and the rest of the offer.
void Weigh(RunOffer* run);

// Finds the lawful load that earns most from where the run ends to where it began, bought with so many
// credits (0: no limit). None where no way leads there, or where the first base would not let the pilot
// in again. `hops` by the same rules.
void FindBackLoad(const Index& index, const TradeRules& rules, const HopTable& hops, int hold, double credits, RunOffer* run);

// The best contraband runs from where the pilot is: those that bring most for each jump on the
// average (each by the way it is judged by), best first, and after them those that lose by all three
// ways, by how little the balanced one loses. Only what the pilot may buy
// and can pay for. With `shut`, the runs that need a base that does not let the pilot in are put
// there, as many again and in the same order, and only the others are returned.
std::vector<RunOffer> BestRuns(const Index& index, const PatrolMap& map, const TradeRules& rules, const RunQuery& query,
                               std::vector<RunOffer>* shut = nullptr);

}  // namespace fl
