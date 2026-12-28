// How closely space is watched for someone who carries what the patrols look for.
//
// What the game does, and how it is known (C: the numbers were read in this install's own
// Content.dll; D: the public reconstruction github.com/chaosgrid/Freelancer-Decomp describes it;
// F: the game's data files):
//   - A ship looks into holds where three things come together: its formation flies a patrol path
//     ("behavior = patrol_path" in the encounter's file, F), its faction looks for the good
//     (scan_for_cargo in faction_prop.ini, F), and its scanner reaches farther than 500 m
//     (cargo_scan_range in misc_equip.ini, F; those of all these factions' ships do). What its pilot
//     is by trade is not asked (C, D): a convoy of freighters that flies a trade path looks like any
//     patrol. Ships under way in trade lanes and ships that wander about never do.
//     A patrol path is a row of long, thin zones in the system's file that share a path_label (F).
//   - A zone names its encounters with a number each. It is a weight: whenever the zone puts out
//     ships, one encounter is drawn by these numbers, taken against the sum of them all (C, D). One
//     that is alone in its zone is drawn every time, whatever its number.
//   - A patrol picks a ship within 2,500 m, once: scan_chance (0.3 for every faction, F) decides
//     whether it scans that ship or never bothers with it again (C, D).
//   - Nobody is scanned inside a trade lane, and none of these patrols appear around a ship that
//     is in one. Arriving somewhere fills the patrol paths at that spot at once (D).
//   - Every patrol path puts out a patrol only while there is no other within 3,750 m (F:
//     density_restriction = 1, patroller; the distance from D). A spot has one patrol, then,
//     however many paths run through it, and in open flight the last one has to fall that far
//     behind before there can be a next.
//   - In open flight a path rolls every 3 seconds, with a chance of density / repop_time (C, D).
//
// The estimate made from that, and it is no more than one: how many patrols a flight is likely to
// meet. A flight through a system is counted like this:
//   - one patrol for each spot where the ship turns up (coming out of a jump or off a base, and
//     leaving a trade lane) with a scanning faction's patrol path within 2,500 m;
//   - in open flight within 2,500 m of such a path, one more for every stretch of the length in
//     which the path is likely to put out another: 3,750 m to be clear of the last one, and then,
//     for most paths, 90 seconds at a cruise speed of 320 m/s, which makes 32.6 km;
//   - nothing inside trade lanes;
//   - where a path is flown by several factions, only the scanning factions' part of it.
// The law's patrols and those of robbers are counted apart and then added up. The chance of being
// scanned is what is left after every one of those patrols has let the ship pass.
//
// What could not be read is never taken for quiet: a system without its file, a connection with an
// end that is nowhere, a path flown by an encounter whose file is missing. It is counted on its own
// (Watch::notKnown).
//
// Not in it: ships that fly no path, patrols that wander off theirs, fights, and what the pilot
// does to get away. A patrol has to come within 500 m, and a ship that is through a gate or in a
// lane before it does is not scanned. The chance is therefore on the high side: good for telling
// one way from another, not for a promise in per cent. A patrol that is hostile to the pilot
// attacks where it would have scanned (WhenMet); it is counted all the same.
#pragma once

#include <string>
#include <vector>

#include "index.h"
#include "pilot.h"

namespace fl {

// --- what a scan is like ---------------------------------------------------------------------------

constexpr double kScanSearchMetres = 2500.0;  // how far a patrol looks for ships to scan
constexpr double kScanMetres = 500.0;         // how close it comes to scan one
constexpr double kDropSeconds = 20.0;         // how long the pilot has to drop what was found
constexpr double kPatrolsApartMetres = 3750.0;  // no path puts out a patrol closer than this to another
constexpr double kRobbersSpareAbove = 0.2;    // unlawful patrols leave a pilot alone whom they regard better than this
constexpr double kCruiseMetresPerSecond = 320.0;  // what most engines in the game's files give
constexpr double kLaneMetresPerSecond = 2500.0;   // in a trade lane (D)

// --- zones that do damage ----------------------------------------------------------------------------
// "damage" in a zone's section is what a ship loses there each second (D), less near the edge. The
// install has everything from 0.001 to 2,000,000 (F): suns from 1,000, planets 2,000,000, and below
// 1,000 radiation, clouds, minefields and the like, 300 at the most.
// The ship loses it as a whole: hull, parts and what is mounted all lose the same share of what each can take, the
// damage divided by the hit points of them all (Server.dll 0x06D01150 and 0x06D012E0, Common.dll 0x062AB570). What is
// worked out here is that damage. The hull alone loses as much only on a bare ship.
// Zones do not add up. Of those a ship is in that do anything to it (damage, or interference with its
// scanners) the game asks the smallest and no other (D, and so in this install's own Common.dll 0x0633B4B0
// and Server.dll): a cloud that is there twice, as a nebula and as the rocks in it, counts once, and a small
// zone of next to no damage in it is a shelter.
// What a flight costs is worked out from that for its open part, at cruise speed: an estimate, and one that can be
// too low as well, for no time is counted for reaching that speed, for docking or for a jump. What armour or
// a trade lane keep off a ship is not in it: nobody has tried it in flight.
constexpr double kStarDamage = 1000.0;     // from here on it is a star or a planet: no ship lives through it
constexpr double kHullToSpare = 1000.0;    // about the hull of the weakest ship a pilot can fly (F: 1,100)

enum class Meeting {
    Scans,        // looks into the hold and has what it finds dropped
    Attacks,      // hostile: shoots, and does not ask
    LeavesAlone,  // robbers only: they spare those they get on with
};
// What a patrol that wants something in the hold does with a pilot its faction regards this much.
// Good standing keeps robbers away. It does not keep the law from scanning, however good it is.
Meeting WhenMet(bool lawful, double standing);

// --- where the patrols fly ---------------------------------------------------------------------------

struct SpacePoint {
    double x = 0.0, y = 0.0, z = 0.0;  // metres
};

// One zone of a patrol path.
struct PatrolStretch {
    std::string path;             // its path_label, lower-cased; the stretches of one path share it
    SpacePoint from, to;               // its two ends
    struct Share {
        int faction = -1;         // index into Factions::factions
        double part = 0.0;        // of all the groups the zone puts out, the part that patrols for this faction
    };
    std::vector<Share> flownBy;   // only factions that scan holds for something; by faction, each once
    double metresPerPatrol = 0.0; // open flight beside it in which it is likely to put out one more patrol
};

// Somewhere a ship turns up or leaves from: a jump's object or a base.
struct Spot {
    std::string object;           // its nickname
    SpacePoint at;
    std::vector<int> stretches;   // SystemPatrols::stretches within reach of it
};

// The way from one place to another in the same system, and which patrol stretches are near it.
struct Passage {
    double openMetres = 0.0;
    double laneMetres = 0.0;
    bool danger = false;      // it runs through a star or a planet: not to be flown as the crow flies
    double hullDamage = 0.0;  // what milder zones on the way take off the ship, by estimate; close round a star in the way
    double hullAtEnds = 0.0;  // the part of it lost in zones an open stretch begins or ends in: no way round those
    bool Safe() const { return !danger && hullDamage < kHullToSpare; }
    struct Stop {
        bool laneEnd = false;           // off a trade lane; otherwise where the flight begins
        std::vector<int> stretches;     // SystemPatrols::stretches within reach
    };
    std::vector<Stop> stops;            // those with any
    struct Open {
        double metres = 0.0;
        std::vector<int> stretches;     // within reach all along this piece
    };
    std::vector<Open> open;             // pieces with any
};

struct SystemPatrols {
    bool known = true;              // false: its file, or one about its patrols, could not be read
    std::vector<PatrolStretch> stretches;
    std::vector<Spot> places;
    std::vector<Passage> byLane;    // from place a to place b: [a * places.size() + b]
    std::vector<Passage> straight;  // the same, never using a trade lane

    const Passage* Find(int from, int to, bool straightAcross) const;  // null for a place that is not there
};

// Where every patrol that scans holds flies, and every flight worth asking about, measured once.
struct PatrolMap {
    std::vector<SystemPatrols> systems;  // per Universe::systems
    // Places, as indices into the system's list; -1 where the files put it nowhere.
    std::vector<int> leaveAt;   // per Universe::jumps: the jump's own object, in Jump::from
    std::vector<int> arriveAt;  // per Universe::jumps: where it lets the ship out, in Jump::to
    std::vector<int> baseAt;    // per Universe::bases: the object a ship docks with
    // Per Factions::factions, from faction_prop.ini. A faction it does not describe never scans.
    struct Habit {
        double scanChance = 1.0;  // that a patrol scans a ship it has picked
        bool announces = true;    // it says so first
    };
    std::vector<Habit> habits;
    std::vector<std::string> warnings;  // what had to be left out, and why
    double buildMilliseconds = 0.0;
};

// Reads the systems' files, the encounter files they name and faction_prop.ini. A file that cannot
// be read is a warning, and the systems it is about are not `known`. Always leaves *out usable.
void LoadPatrols(const Index& index, PatrolMap* out);

// --- how watched it is --------------------------------------------------------------------------------

enum class WatchLevel {
    Quiet,
    Watched,
    HeavilyWatched,
    NotKnown,  // nobody can say: part of it could not be read
};
// Heavily watched: a scan is as likely as not, or likelier. Quiet: less than one chance in five.
WatchLevel LevelAt(double chanceOfScan);

// For choosing between ways, a flight nobody can say anything about weighs as much as the least
// watched one that would be called heavily watched.
constexpr double kNotKnownPatrols = 2.0;
constexpr double kNotKnownPassed = 0.49;  // two patrols that each let 7 in 10 pass

// All of it is an estimate; see above.
struct Watch {
    double law = 0.0;      // patrols of lawful factions likely to be met
    double robbers = 0.0;  // the same for those who want the cargo for themselves
    double passed = 1.0;   // the chance that none of them scans
    int notKnown = 0;      // flights whose patrols could not be read; what they add is not in the above

    double Patrols() const { return law + robbers; }
    double ChanceOfScan() const { return 1.0 - passed; }
    // What is known to be heavily watched is that, whatever the rest is like.
    WatchLevel Level() const;
    void Add(const Watch& more);

    // Only for weighing one way against another, never to be shown: what is not known counted in.
    double Weight() const { return law + robbers + kNotKnownPatrols * notKnown; }
    double Odds() const;  // of getting past everyone
};

// One faction whose patrols come within reach on a flight.
struct Watcher {
    int faction = -1;
    bool lawful = false;       // see Scanner
    int keenness = 0;          // see Faction::Wanted
    double patrols = 0.0;      // its share of the patrols likely to be met
    bool whereItBegins = false, atLaneEnds = false, inTheOpen = false;  // where on the flight
    bool whereItTurns = false;  // of several flights one after the other: where the next one begins
};

// How watched everything is for one good, and for one pilot: robbers who would leave them alone
// are not counted. Without a pilot everyone who wants the good counts.
//
// Keeps references to the index and the map: both have to outlive it.
class Exposure {
public:
    Exposure(const Index& index, const PatrolMap& map, int good, const Situation* pilot = nullptr);

    int Good() const { return good_; }
    const PatrolMap& Map() const { return map_; }

    // A flight inside a system, or several one after the other. The watchers come lawful first, then
    // by patrols, most first.
    Watch Along(int system, const Passage& flight, std::vector<Watcher>* watchers = nullptr) const;
    Watch Along(int system, const std::vector<const Passage*>& flights, std::vector<Watcher>* watchers) const;
    // Crossing a system: the average over the flights between all its connections and bases, by
    // trade lane where there is one.
    Watch Crossing(int system) const;
    // Going through a connection: coming up to it on one side, and turning up on the other.
    Watch Through(int jump, std::vector<Watcher>* watchers = nullptr) const;
    // Whether any patrol in this system is known to look for the good at all.
    bool AnyoneLooks(int system) const;

private:
    struct Weight {
        double law = 0.0, robbers = 0.0;        // the parts flown by either
        double lawLog = 0.0, robbersLog = 0.0;  // how each brings Watch::passed down, as logarithms
    };
    struct Interest {
        bool counts = false, lawful = false;
        int keenness = 0;
        double log = 0.0;
    };
    class Sum;

    const Index& index_;
    const PatrolMap& map_;
    int good_ = -1;
    std::vector<Interest> interests_;           // per faction
    std::vector<std::vector<Weight>> weights_;  // per system, per stretch
};

}  // namespace fl
