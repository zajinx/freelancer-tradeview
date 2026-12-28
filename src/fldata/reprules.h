// The game's rules of reputation: what an act does to every faction's regard for the pilot, who
// sells a bribe, who has jobs, and for whom.
//
// Three files hold what differs between factions and bases, all at fixed places under the data
// folder (freelancer.ini does not list them):
//   MISSIONS\empathy.ini   what one act does to a faction's regard, and how much of that every
//                          other faction takes over
//   MISSIONS\mbases.ini    the people at each base with the bribes they sell and the jobs they
//                          have, and which factions put jobs on the base's board
//   MISSIONS\rankdiff.ini  how hard the jobs are at each point of the story
// The rest is in no file, only in the game's own code: the limits and thresholds below, the price
// of a bribe and what it does. Those come from the documents of the Freelancer Decomp project
// (github.com/chaosgrid/Freelancer-Decomp); the numbers were then found again in the Content.dll
// of the install this was written against. What the user's save games could confirm is noted.
#pragma once

#include <cstdint>
#include <filesystem>
#include <string>
#include <string_view>
#include <vector>

#include "factions.h"
#include "universe.h"

namespace fl {

// As far as anything the pilot does can move a standing, either way. The story can set one beyond
// it; the next change of any kind brings that back to the limit. (Confirmed by save games, as is
// what empathy.ini's numbers mean.)
constexpr double kStandingLimit = 0.9;
double WithinLimits(double standing);
// What a bribe makes of a standing, wherever it was before. Nobody offers one to a pilot who
// stands that well already.
constexpr double kBribedStanding = 0.6;
// At this standing or below a faction is hostile and its bases refuse docking: the same mark as
// AttitudeAt has (access.h).
constexpr double kHostileStanding = -0.6;
// A faction's jobs are on a base's board only for a pilot who stands better with it than this.
constexpr double kBoardStanding = -0.2;
// A visitor in a bar deals only with a pilot who stands at least this well with the visitor's own
// faction, whatever the one the bribe is for thinks. The staff (bartender, dealers) deal with
// anyone. (Players say the same: the-starport.com/forums/post/5372.)
constexpr double kTalkStanding = 0.0;

// What acts towards one faction do to regard. The numbers are added to a standing (-1 to 1) as
// they are: the first four to the faction's own, and that change times `share` to each other's.
struct RepEffects {
    bool known = false;             // empathy.ini has a section for it; otherwise all of this is 0
    double shipDestroyed = 0.0;     // object_destruction: the pilot destroys one of its ships
    double missionDone = 0.0;       // random_mission_success, for a job it gave
    double missionFailed = 0.0;     // random_mission_failure
    double missionAbandoned = 0.0;  // random_mission_abortion

    struct Share {
        int faction = -1;
        double share = 0.0;  // empathy_rate; below 0: what pleases the one annoys the other
    };
    std::vector<Share> shares;  // in file order, each faction once, never the faction itself
    double ShareOf(int faction) const;  // 0 if it is not listed
};

// How hard the jobs of one source are, on the scale of rankdiff.ini.
struct JobRange {
    double least = 0.0, most = 0.0;
};

// Someone at a base who sells bribes or has jobs. People who do neither are not kept.
struct RepPerson {
    std::string nickname;
    uint32_t idsName = 0;  // individual_name; 0 if the file gives none
    int faction = -1;      // whose man or woman it is: for a visitor, that of the [BaseFaction] that
                           // lists them, whatever their own section says
    // One of the staff (bartender, dealer): always there. Otherwise a visitor: the game draws
    // some of those afresh each time the pilot lands, so any one of them can be missing.
    bool staff = false;
    std::string room;      // as written: "bar", "Trader", ...

    struct Bribe {
        int faction = -1;    // with whom it helps
        double price = 0.0;  // as the file has it; see BribePrice for what is asked
    };
    std::vector<Bribe> bribes;
    std::vector<JobRange> jobs;  // for the person's own faction
};

struct RepBase {
    int base = -1;                     // index into Universe::bases
    int boardLeast = 0, boardMost = 0; // how many jobs the board shows; 0 and 0: it stays empty
    struct Offer {
        int faction = -1;
        JobRange range;
    };
    std::vector<Offer> board;          // whose jobs can be on it
    std::vector<RepPerson> people;
};

struct RepRules {
    std::vector<RepEffects> effects;  // one per Factions::factions, same order
    std::vector<RepBase> bases;       // in file order, each base once
    struct Stage {
        int point = 0;  // see StoryPoint in lore.h
        double difficulty = 0.0;
    };
    std::vector<Stage> stages;           // by point, ascending
    std::vector<std::string> warnings;   // what had to be left out, and why

    const RepBase* FindBase(int base) const;  // null if the files say nothing about it
};

// Reads the three files under <dataDir>\MISSIONS. Any of them may be missing or unreadable: that
// is a warning and the rest is still returned. Always leaves *out usable.
void LoadRepRules(const std::filesystem::path& dataDir, const Factions& factions, const Universe& universe, RepRules* out);

// One faction's regard before and after something.
struct StandingChange {
    int faction = -1;
    double before = 0.0, after = 0.0;
    double Change() const { return after - before; }
    // What each further one of the same would bring. It is Change() unless the story had set the
    // standing past the limit: Change() then has the way back to the limit in it.
    double each = 0.0;
};

// What `change` in the regard of `faction` does to all of them. `standings` has one entry per
// faction. Listed are the faction itself, first, and every other it moves; those it leaves where
// they are, not. A standing the story has set beyond the limit moves back to it even where the
// share is 0, as in the game.
std::vector<StandingChange> ApplyChange(const RepRules& rules, int faction, double change, const std::vector<double>& standings);

// What is asked for a bribe that the file prices at `filePrice`, from a pilot who stands at
// `standing` with the faction it is for. The file's number is the price of a tenth of a point of
// standing, so what is asked goes by the way up to kBribedStanding, rounded as the game rounds
// the pay for jobs. 0 where no bribe is offered any more.
double BribePrice(double filePrice, double standing);

// How the game rounds sums of money: up to 100 as they are; above that the first two digits stay,
// and a third that is 0 or 5 where the first is below 5. Never up.
uint32_t RoundedMoney(uint32_t credits);

// How hard the jobs are for a pilot who has reached that point of the story. Below 0 where
// nothing can be said (the point is not known, or rankdiff.ini has nothing).
double StageDifficulty(const RepRules& rules, int reached);

// Whether jobs of that range are offered at that point: they start no further than three of the
// game's steps above the difficulty of the point. True where that difficulty is not known.
bool OfferedAt(double stageDifficulty, const JobRange& range);

// Whether the save was made with a mission of the story accepted and not yet finished. Until it
// is over nobody gives the pilot another job, and destroying ships leaves every standing alone.
bool StoryMissionUnderWay(std::string_view mission, int missionNum);

}  // namespace fl
