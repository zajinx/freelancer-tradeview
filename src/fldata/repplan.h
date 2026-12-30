// How a pilot can raise their standing with a faction: buy a bribe, do its jobs, or destroy ships
// of those it dislikes. Each way comes with where, at what cost, for what gain, what it does to
// everyone else's regard, and what has to come first where the way is blocked.
//
// Everything is worked out from the game's rules (reprules.h) and the pilot's save. What the game
// draws by chance is left open: a seller or a job can be missing on one visit and there on the
// next, and ships shot down on a job count against their own faction as well.
#pragma once

#include <cstddef>
#include <cstdint>
#include <string>
#include <vector>

#include "access.h"
#include "index.h"
#include "pilot.h"
#include "reprules.h"

namespace fl {

// What has to change before a place is of use.
enum class Need {
    WayThere,         // no way through from where the pilot is
    OwnerNotHostile,  // the base's owner refuses docking: `faction` has to rise above `needed`
    SellerWilling,    // the seller's own faction has to rise to `needed`
    JobStanding,      // the faction gives this pilot no jobs yet: it has to rise above `needed` (on
                      // a board) or to it (from a visitor in the bar)
    LaterInStory,     // its jobs there are too hard for this point of the story
    StoryMission,     // the story mission under way has to be over
    Credits,          // the pilot has `now` credits, and it takes `needed`
    ClosedByStory,    // the story lets nobody into the base for now; only the story opens it again
};

struct Hurdle {
    Need need = Need::WayThere;
    int faction = -1;                // whose regard; -1 where it is not about anyone's
    double now = 0.0, needed = 0.0;  // standings, or credits
};

struct RepPlace {
    int system = -1;
    int base = -1;    // -1 for ships in space
    int jumps = -1;   // from where the pilot is; -1 if there is no way, or it is not known where that is
    double cost = 0.0;          // bribes only: what is asked, about
    // Who sells the bribe or has the job. For jobs from the board, nobody.
    bool person = false;
    bool staff = false;         // always there; see RepPerson
    uint32_t idsPerson = 0;     // their name
    int personFaction = -1;
    std::string room;           // as the file has it
    std::vector<Hurdle> first;  // what has to come first; empty where the pilot can go right now
    bool Usable() const { return first.empty(); }
};

enum class WayKind { Bribe, Jobs, Fight };

enum class WayState {
    Open,       // at least one place is of use right now
    Blocked,    // there are places, and each needs something first (RepPlace::first)
    NotFound,   // it exists, but nowhere the pilot has been yet
    NotNeeded,  // the pilot stands as well already as this can make it
    None,       // the game has no such thing for this faction
};

struct RepWay {
    WayKind kind = WayKind::Bribe;
    WayState state = WayState::None;
    int with = -1;             // whom the bribe is for, whose jobs, whose ships
    // What doing it once makes of the standing asked about.
    double before = 0.0, after = 0.0;
    // What it is worth. For the faction's own bribe that is after - before. For all the others it is
    // what each one brings: where the story has set the standing past the limit, the first deed of any
    // kind also brings it back to the limit, and that leap is in `after` but not in here.
    double gain = 0.0;
    double Gain() const { return gain; }
    // How many times until the faction is no longer hostile, and until it is friendly: 0 if it is
    // so already, -1 if this way never gets there. By the numbers alone: everything else the
    // pilot does meanwhile moves the standing too. The way back to the limit is counted as one.
    int untilNeutral = 0, untilFriendly = 0;
    std::vector<StandingChange> others;  // what doing it once does to the others, biggest change first
    std::vector<RepPlace> places;        // best first: fewest hurdles, then nearest
    int morePlaces = 0;                  // further ones, past the query's limit
    int unknownPlaces = 0;               // ones the pilot has not found, never named
};

struct RepQuery {
    int faction = -1;                   // index into Factions::factions
    const Situation* pilot = nullptr;   // must be given
    const Known* known = nullptr;       // only bases landed on and connections found; null for everything
    bool gatesOnly = false;             // travel through jump gates only
    bool avoidLocked = true;            // not through connections that are closed to this pilot
    size_t places = 3;                  // how many places to list with each way
    size_t fights = 5;                  // how many factions to list whose ships could be destroyed
    size_t detours = 5;                 // how many ways through another faction's regard to list
};

struct RepPlan {
    int faction = -1;
    double standing = 0.0;
    Attitude attitude = Attitude::Neutral;
    RepWay bribe;                // for the faction itself
    RepWay jobs;                 // from the faction itself
    std::vector<RepWay> fights;  // best first: usable, then those hostile to the pilot anyway, then by gain
    int moreFights = 0;
    // Bribes for and jobs from other factions, whose regard carries over to this one. For those
    // that nobody sells a bribe for, or that are too hostile to give jobs, often the only other
    // way. Only those with a known place, best first: usable, then by gain.
    std::vector<RepWay> detours;
    int moreDetours = 0;
};

// An empty plan (faction -1) if the query names no faction or no pilot.
RepPlan PlanStanding(const Index& index, const RepRules& rules, const RepQuery& query);

// The pilot's standing with every faction of the index, in its order.
std::vector<double> StandingsOf(const Index& index, const Situation& pilot);

// A faction whose regard matters to the pilot as things are.
struct Stake {
    int faction = -1;
    double standing = 0.0;
    Attitude attitude = Attitude::Neutral;
    // Not hostile yet, but no better than kBoardStanding: the game's own mark for "nearly".
    bool nearHostile = false;
    // How many of its ships destroyed would make it hostile; 0 if it is, -1 if that never would.
    int shipsToHostile = -1;
    // The bases it owns that the pilot knows and can land at (landing.h). Of a faction that is not hostile, only
    // those the story has not closed: there its regard decides nothing for now.
    std::vector<int> bases;
    std::vector<int> markets;  // those of them that trade in something the pilot has in the hold
    std::vector<int> goods;    // what that is
};

// The owners of known bases that are near to turning hostile, or that own bases where the pilot's
// cargo is traded. Most pressing first: near hostile with cargo at stake, hostile with cargo at
// stake (it cannot be sold there), near hostile, then the rest, each by standing, lowest first.
// `known` as in RepQuery.
std::vector<Stake> FactionsAtStake(const Index& index, const RepRules& rules, const Situation& pilot, const Known* known);

}  // namespace fl
