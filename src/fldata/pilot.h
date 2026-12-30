// What a save game says about the player: who they are, where they are, what they fly and carry,
// how every faction regards them, which gates are closed to them, and how far they have come.
//
// The files and the ways they are written are described in savegame.h, which reads the other half
// of them (where the player has been). Nothing is ever written.
#pragma once

#include <cstdint>
#include <filesystem>
#include <string>
#include <string_view>
#include <unordered_map>
#include <unordered_set>
#include <vector>

#include "index.h"

namespace fl {

// The player as the save has them. A number that cannot be read counts as 0, and a line that
// says nothing usable (cargo without a count, a standing without a number) is left out.
struct Pilot {
    std::string name;                 // UTF-8
    std::string system;               // nickname as written
    std::string base;                 // nickname; empty when the save was made in space
    double money = 0.0;
    int rank = 0;                     // the player's level
    uint32_t ship = 0;                // hash of the ship's nickname; 0 if the save names none
    struct Cargo { uint32_t item = 0; int count = 0; };
    std::vector<Cargo> cargo;         // in file order; the same item can have several lines
    struct Standing { std::string faction; double value = 0.0; };
    std::vector<Standing> standing;   // in file order
    // [locked_gates] locked_gate and [mPlayer] locked_gate together. During story missions the
    // second list is much the longer one, and names stations closed to the player as well.
    std::unordered_set<uint32_t> lockedGates;
    double secondsPlayed = 0.0;
    int kills = 0;                    // ship_type_killed counts added up
    int missionsDone = 0;             // rm_completed counts added up
    std::string mission;              // "Mission_06", "No_Mission"; empty if absent
    int missionNum = -1;
    std::string title;                // description: what the player called the save, if they typed a name for it
    uint32_t description = 0;         // descrip_strid: the game's own title for the save; 0 where the player typed one
};

// False if the text is not a save game (it has no [Player] section).
bool ParsePilot(std::string_view saveText, Pilot* out, std::string* error);
// Reads the file the way LoadVisited does (shared read, never keeps the game from writing it).
// `text`, if not null, gets all the save says, for whoever has more to read in it (modules.h).
bool LoadPilot(const std::filesystem::path& file, Pilot* out, std::string* error, std::string* text = nullptr);

// The pilot in terms of an index: everything looked up, nothing left as a hash.
struct Situation {
    std::string name;
    int rank = 0;
    double money = 0.0;
    int system = -1;                  // index into Universe::systems; -1 if the save's system is not in the index
    int base = -1;                    // index into Universe::bases; -1 in space or unknown
    int ship = -1;                    // index into GoodsData::ships; -1 if unknown
    std::string shipName;             // the game's name for it; the nickname where it has none; empty if unknown
    int hold = 0;                     // the ship's hold size; 0 if unknown
    struct Load { int good = -1; int count = 0; };
    // What in the hold is a good of the index, each good once. That includes ammunition, repair
    // kits and the like, which take no hold space, and goods no base lists (Index::goodTraded).
    std::vector<Load> cargo;
    double cargoUnits = 0.0;          // hold space those take
    std::vector<char> closedJumps;    // one per Universe::jumps: 1 = locked for this pilot
    // One per Universe::bases: 1 = the story lets nobody in for now. The save lists the stations and
    // docking rings a mission has closed among its locked gates.
    std::vector<char> closedBases;
    bool Closed(int which) const { return which >= 0 && static_cast<size_t>(which) < closedBases.size() && closedBases[static_cast<size_t>(which)] != 0; }
    double Standing(std::string_view faction) const;  // by nickname, any case; 0 for a faction the save does not list
    std::unordered_map<std::string, double> standing; // lower-cased nickname to value
    double secondsPlayed = 0.0;
    int kills = 0;
    int missionsDone = 0;
    std::string mission;
    int missionNum = -1;
};
Situation MakeSituation(const Index& index, const Pilot& pilot);

// One save of the career log.
struct CareerEntry {
    std::string fileName;                       // "AutoSave.fl"
    std::filesystem::file_time_type written;
    Pilot pilot;
};
// Every save in the folder that can be read, Restart.fl left out (see NewestSave), in the order
// they were played: by time played, then by when they were written. A file that cannot be read
// is named in *problems (which may be null, and is added to) and skipped. An unreadable or
// missing folder gives an empty list.
std::vector<CareerEntry> ReadCareer(const std::filesystem::path& folder, std::vector<std::string>* problems);

}  // namespace fl
