// Which snapshot follows which: careers, the line being played, and what was flown and gone back on.
//
// The game keeps every save by itself and says nothing of how they hang together. Players load
// older saves and begin new games, so the order the files were made in is not the order things
// happened in. What helps is that much in a save only ever grows: a snapshot can come after another
// only if none of that has shrunk.
//
// The computer's clock is a second witness, and a weaker one: it is set, put forward and put back, and
// it runs flat. What only grows says which saves a snapshot CAN follow; the clock helps to choose among
// those, and is not believed where what it says cannot be (FindParent below).
#pragma once

#include <cstdint>
#include <functional>
#include <vector>

#include "snapshot.h"

namespace fl {

// Whether `later` can be the same career as `earlier`, further on. That takes the same pilot's
// name, and that none of these is less than it was: time played, the
// game's own clock and how far it is ahead of time played, ships destroyed (each kind), missions
// done, failed and given up (each kind), systems entered, bases landed on, jump holes used, what is
// on the map, and the point reached in the story. What either save does not say is not held
// against it. Nor is it asked when the two were made: that is the computer's clock again.
bool CanFollow(const Snapshot& earlier, const Snapshot& later);

struct Lineage {
    // One for each snapshot, in the order they were given.
    std::vector<int> parent;  // the snapshot it follows; -1 where a career begins
    std::vector<int> career;  // which of `careers` it belongs to
    std::vector<char> onLine; // 1 if it is on its career's line
    // 1 if by the clock it was made before the one it follows: the clock was taken to be wrong there (FindParent below), which is
    // a reading and no fact. It may also be that the flight was flown again, and the one it follows was gone back on.
    std::vector<char> againstClock;

    // Snapshots that were flown and then gone back on: an older save was loaded.
    struct Branch {
        int from = -1;               // the snapshot it left from, on the line or on another branch
        std::vector<int> snapshots;  // in the order they were played
    };
    struct Career {
        // From the career's first snapshot by way of the one made last to where that leads. This is what
        // charts and totals go by.
        std::vector<int> line;
        std::vector<Branch> branches;  // everything else, in the order the branches began
    };
    std::vector<Career> careers;  // in the order they began
    int current = -1;             // the career of the snapshot made last; -1 if there are no snapshots
};

// A snapshot's parent is, of those it can follow, the one with the least seen and done in between
// (new marks on the map, new places, ships destroyed, missions, the story moving on); of those with
// the same, the one with the most time played; then the one made last. Along one line that is always
// the last snapshot before it. Between lines it is what keeps two careers played in turn apart: the
// young one's saves have nothing the old one's lack, and more time played proves nothing.
//
// Two more things count. Each point of the story saves the game once, under a title of its
// own, so a snapshot does not follow a line that already has its title. (That tells a new game from
// the old one, which had its first saves in the same places.) And a snapshot is not taken to follow one that
// the clock says was made after it, as long as the clock can be right about that (see FindParent).
//
// Every snapshot gets exactly one place, whatever order they are given in.
Lineage TraceLineage(const std::vector<Snapshot>& snapshots);

// ------------------------------------------------------------------------------------------------
// The same rule in its parts, for who keeps many saves and does not want to read them all whole: the
// plugin's memory (remembered.cpp). TraceLineage is made of nothing else.
// ------------------------------------------------------------------------------------------------

// What the rule goes by of a snapshot before it looks at the whole of it.
struct Milestone {
    double played = 0.0;     // Pilot::secondsPlayed
    uint64_t savedAt = 0;    // Snapshot::savedAt
    uint64_t written = 0;    // Snapshot::written
    long long seen = 0;      // systems, bases and jump holes, ships destroyed, missions: all of it added up
    int marks = 0;           // how much is on the map; 0: the save has none, and says nothing about it
    int story = -1;          // Pilot::missionNum
    uint32_t title = 0;      // that of a point of the story, which the game saves at once and by itself; 0: none
    // Whether somebody was there when the game made it. Then whatever has a smaller `order` was made before
    // it, and what has a greater one after it, clock or no clock.
    bool witnessed = false;
    int64_t order = 0;

    // Worked out by a Clock:
    int64_t made = 0;        // when it was made, as near as that is known: 100 ns since 1601, the same clock for all
    bool ahead = false;      // that is later than now: whatever clock it is from, it was wrong
};
Milestone MilestoneOf(const Snapshot& save);

// Whether a file's own date (UTC) and the stamp in it (local time) are of the same moment, as they are when nobody
// but the game has written it: a whole number of quarters of an hour lies between them, and no more than
// there is between two places on Earth. Then the file's date is the better one: it does not
// jump when summer time ends or the player travels.
bool IsTheGamesOwn(uint64_t savedAt, uint64_t written);

// Works out when each was made (Milestone::made and ahead). Where there is only the stamp to go by, which is local time, it counts as
// being from where, and from the time of the year that, the save nearest to it is whose file's date is known as well.
class Clock {
public:
    void SetAll(std::vector<Milestone>* all);
    // One more, whose `order` is greater than any before. False if all have to be set again.
    bool Take(Milestone* next);

private:
    // Of a file whose own date could be believed: the stamp in it, and how many quarters of an hour that was ahead of the date.
    struct Zone {
        uint64_t savedAt = 0;
        int64_t quarters = 0;
        bool operator<(const Zone& other) const { return savedAt < other.savedAt; }
    };

    void Set(Milestone* one);
    int64_t QuartersAt(uint64_t savedAt) const;
    bool known_ = false;       // there is such a file; the first of those is what the
    uint64_t first_ = 0;       //   others are measured by: its date,
    int64_t offset_ = 0;       //   what the stamp in it was ahead of that,
    int64_t quarters_ = 0;     //   and the same in quarters of an hour
    std::vector<Zone> zones_;  // all of those, in the order of their stamps: summer time comes and goes
    int64_t last_ = 0;         // when the last one was made, of those that count for the next that was witnessed
    uint64_t now_ = 0;
};

// In all of these the milestones are in the order of the stamps (Snapshot::savedAt, then time played, then the
// file's name), and a save goes by its place in that list.

// The order in which each comes after whatever it can follow: time played, then the place in the list.
bool PlayedBefore(const std::vector<Milestone>& all, int a, int b);

// The one that `save` follows, by the rule above; -1 if it begins a career. `parentOf` has to know those
// of all that come before it in the order played. `follows` is asked of few, the likeliest first: whether
// `save` can follow that one (CanFollow).
//
// Say everything speaks for the save Y, and the clock says that Y was made after this one. Then either
// an older save, P, was loaded in between and Y was flown from there; that is what is taken to have happened,
// and P is the parent. Or the clock was wrong when one of the two was made. That is so if
//   - there was no time for it: from P to here, or from here to Y (once more from P), more was played than the clock
//     says went by;
//   - it would have to be flown twice: more than an hour of flying lies between P and Y, and all that was seen and
//     done in it, no little, is in this save as well;
//   - or Y and what led there from P are dated weeks after everything else there is, or later than now.
// Without a P the save begins a career, and Y's is another: a new game, which may have been to the same places. The first
// two are asked of the whole of it then, and this save must not have seen much more than Y.
//
// Where all of that fails and the clock was wrong nevertheless (it was put back by more than what lies between two
// saves, for less than an hour of flying), the older of the two readings stands: Y counts as gone back on.
int FindParent(const std::vector<Milestone>& all, int save, const std::function<int(int)>& parentOf, const std::function<bool(int)>& follows);

// `parent` was found for `save` when `newcomer` was not there yet. Whether it has to be looked for again. (Points
// of the story always have to be, if the newcomer comes before them in the order played: for them it counts who
// is on the line.)
bool MayChangeParent(const std::vector<Milestone>& all, int save, int parent, int newcomer);

// Whether the clock was asked about one of `moved` when `parent` was found for `save`: whether one of them is what
// everything else speaks for. What was made of that hangs on how that one's line runs. `moved` are those whose line runs
// differently now.
bool WentByTheClock(const std::vector<Milestone>& all, int save, int parent, const std::vector<int>& moved);

// Lineage::againstClock of these parents (Lineage::parent, or -1 where there is none).
std::vector<char> AgainstTheClock(const std::vector<Milestone>& all, const std::vector<int>& parents);

// Whether, by the milestones alone, `later` may follow `earlier`; a quick no for most.
bool MayFollow(const std::vector<Milestone>& all, int earlier, int later);

// Each one's place in the order they were made, by the best there is to go by (not by the stamps alone).
// If `preferred` is given, those marked in it come after all others.
std::vector<int> OrderMade(const std::vector<Milestone>& all, const std::vector<char>& preferred = {});

// The lineage that belongs to those parents, one for each snapshot in the order of the list. `made`:
// OrderMade; empty: the list's own order. A parent that cannot be (none of these, the save itself, or
// one of a ring of them) counts as none. Lineage::againstClock is not known from these, and says of none that it is so.
// `preferred`: as for OrderMade. From one of those a line goes on only to another, or to what leads to one; else it ends
// there, and what was flown on from it is a branch.
Lineage LineageOf(const std::vector<int>& parents, const std::vector<int>& made = {}, const std::vector<char>& preferred = {});

}  // namespace fl
