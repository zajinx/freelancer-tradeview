// Everything a save game says that can change over a career, as one snapshot of it.
//
// pilot.h and savegame.h read the parts the trade tools need. This adds the rest: what is fitted,
// what condition things are in, missions of every outcome, the mission being flown, the game's own
// log, what is on the map, and the two clocks. Snapshots that follow each other are what the
// history is made of (lineage.h, events.h). Nothing is ever written to a save.
//
// What each key means was read off 30 saves of one career; where that leaves doubt it says so.
#pragma once

#include <cstdint>
#include <filesystem>
#include <string>
#include <string_view>
#include <vector>

#include "pilot.h"
#include "savegame.h"

namespace fl {

// The 16-bit number the game writes for a faction where a save has no room for its nickname
// (offer_group, enemy_group, and the factions met in the map's list). Case does not matter.
uint32_t FactionId(std::string_view nickname);

// One line of the game's own log: a text of the resource DLLs and what goes into it. The kind is
// the letter the text has at that place: 'F' a faction's name and 'B' a base's (both text ids),
// 'M' and 's' texts, 'd' a number, 'R' and 'Z' an object and a zone, 'S' a system.
struct LogText {
    uint32_t id = 0;
    struct Value {
        char kind = 0;
        uint32_t value = 0;
        bool operator==(const Value& other) const { return kind == other.kind && value == other.value; }
    };
    std::vector<Value> values;
    std::vector<LogText> parts;  // texts put together from other texts, as a mission's is

    bool operator==(const LogText& other) const { return id == other.id && values == other.values && parts == other.parts; }
};

struct Snapshot {
    std::string file;      // the file's name, UTF-8; empty if it came from no file
    uint64_t content = 0;  // a number made from the whole text: two files that hold the same save have the same
    // When the game wrote it: local time in steps of 100 ns since 1601 (tstamp). That stays with the
    // save when the file is copied, which the file's own date does not. Where a save has none, the
    // file's date stands in; 0 if there is neither.
    uint64_t savedAt = 0;
    // When the file was last written: the same count, but of the time in Greenwich (UTC), which goes on when summer
    // time ends or the player travels. A copy, or a file out of a backup, may have any date here. 0 if there is no file.
    uint64_t written = 0;

    Pilot pilot;      // place, credits, level, ship, cargo, standings, story point, title, time played, ...
    Visited visited;  // systems entered, bases landed on, jump holes flown through (see events.h)

    struct Fitted {
        uint32_t item = 0;
        std::string hardpoint;   // empty for what sits inside, like the scanner
        double condition = 1.0;
    };
    std::vector<Fitted> fitted;  // in file order

    // The cargo lines again, with what Pilot::cargo leaves out.
    struct Carried {
        uint32_t item = 0;
        int count = 0;
        double condition = 1.0;  // below 1 only for equipment taken from a wreck
        bool mission = false;    // belongs to a mission (a life pod, for one)
    };
    std::vector<Carried> hold;

    // What is damaged on the ship. A part that is whole is not in the save. The game also knows a
    // key for the hull as a whole (hull_status), but none of the 30 saves has it: -1 where it is absent.
    struct Part {
        std::string name;
        double condition = 1.0;
    };
    std::vector<Part> parts;
    double hull = -1.0;

    struct Tally {
        uint32_t what = 0;
        int count = 0;
    };
    std::vector<Tally> killsByShip;     // by the hash of the ship destroyed
    // Missions by kind. Kind 7 goes up with each finished chapter of the story, the others with
    // missions from the job board; which is which among those is not known.
    std::vector<Tally> missionsDone;
    std::vector<Tally> missionsFailed;
    std::vector<Tally> missionsGivenUp;

    bool storyMission = false;  // a mission of the story is being flown (mission_accepted)
    double worthGoal = -1.0;    // delta_worth: set between two chapters of the story, else -1. Read off the
                                // data: the worth to reach before the story goes on; not established

    // A mission from the job board that is taken and not finished yet.
    struct Job {
        std::string type;           // "DestroyMission"; empty if there is none
        uint32_t offeredBy = 0;     // FactionId
        uint32_t against = 0;       // FactionId
        uint32_t offeredAt = 0;     // hash of the base
        uint32_t system = 0;        // hash of the system it is flown in
        double reward = 0.0;
        double difficulty = 0.0;
        bool Any() const { return !type.empty(); }
    };
    Job job;

    // The game's own log, newest line first. The diary of the story stays in it for good; what
    // belongs to a mission goes when the next one starts.
    std::vector<LogText> log;

    // What is on the pilot's map, by hash and ascending, factions met included (those are below
    // 65536). It only ever grows, and holds gates and holes that were seen, used or not. Read off the data:
    // 1 seen, 31 a base's own object once landed there, 41 and 45 a zone that was entered, 65 a faction.
    struct Mark {
        uint32_t what = 0;
        int flags = 0;
    };
    std::vector<Mark> map;
    bool OnMap(uint32_t what) const;

    // [Time] seconds: the game's own clock. It also runs where time played does not, and has been
    // seen to jump ahead by an hour and a half between two chapters of the story.
    double gameSeconds = 0.0;

    double x = 0.0, y = 0.0, z = 0.0;  // where in the system; only for a save made in space
    uint32_t room = 0;                 // which room of the base (location); 0 in space, and in a save the game made by itself at a base (below)
    std::string affiliation;           // rep_group: a faction's nickname, or empty
};

// What it takes for a kind of mission to be the story's own (see Snapshot::missionsDone).
constexpr uint32_t kStoryMissionKind = 7;
// descrip_strid of AutoSave.fl.
constexpr uint32_t kAutoSaveTitle = 1628;
// And of the saves the story makes: a hundred numbers for each of its parts. (The scripts in DATA\MISSIONS use 32005 to 33305.)
constexpr uint32_t kFirstStoryTitle = 32000, kLastStoryTitle = 33399;

// A save that has the pilot docked but in no room of the base was made by the game itself, at one of two moments (read in the
// game's Server.dll and in the scripts of its story; the player's saves bear it out):
//   - As they left the base: with kAutoSaveTitle. The room is cleared, the save made, and only then the base cleared
//     (IServerImpl::BaseExit). All that was done at the base is in it. The same way is gone when a game is ended while the pilot is
//     docked, back to the main menu or out of the program: IServerImpl::DisConnect has the pilot leave the base first. (What comes
//     after that, PlayerDB::logout, saves in multiplayer only; and in space there is no base to leave, so no save is made. This is
//     what the code says; nobody has watched it.)
//   - As they landed, where the story asks for it, before they are in a room: with a title of the story. Nothing was done at
//     the base yet. (By itself the game does not save on landing.)
bool MadeOnLeaving(const Snapshot& save);
bool MadeOnLanding(const Snapshot& save);
// With another title it is no save the game is known to make: a changed game, or a file changed by hand. Then nobody knows
// what had been done at the base by then.
bool MadeNobodyKnowsWhen(const Snapshot& save);

// False if the text is not a save game, or is only the front part of one: read while the game was
// still writing it, half of a list would tell of a pilot who has been to fewer places. A save ends with the end of a
// line, or at least with a line that has all that belongs to it, and with one of two things:
//   - [locked_gates], with the gates closed to the pilot and those closed to ships of the game's own. All of the player's 30
//     saves have it, but the game leaves it out where an install locks no gate at all. It counts only as the last section: the
//     game's Restart.fl has it before the groups.
//   - Before that the [Group] sections, one for each faction the pilot has a standing with (`house` in [Player]), and each with
//     what that faction thinks of every other. Without [locked_gates] there have to be as many as there are standings, and
//     the last must not have fewer lines than all the others have.
// A text that has come to neither, or breaks off in the middle of a line, is refused. What is not noticed is a text that
// breaks off between two lines of [locked_gates], one or two hundredths of the whole, or just before it: what is
// missing then is closed gates.
bool ParseSnapshot(std::string_view saveText, Snapshot* out, std::string* error);
// Reads the file the way LoadVisited does (shared read, never keeps the game from writing it).
bool LoadSnapshot(const std::filesystem::path& file, Snapshot* out, std::string* error);

// Every save in the folder that can be read, Restart.fl left out, in the order they were made.
// A file that cannot be read is named in *problems (which may be null, and is added to) and
// skipped. An unreadable or missing folder gives an empty list.
std::vector<Snapshot> ReadSnapshots(const std::filesystem::path& folder, std::vector<std::string>* problems);

}  // namespace fl
