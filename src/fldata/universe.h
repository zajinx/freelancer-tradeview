#pragma once

#include <cstdint>
#include <filesystem>
#include <string>
#include <string_view>
#include <vector>

namespace fl {

// Where an install keeps the files this library reads. Everything comes from EXE\freelancer.ini,
// so files a mod has added to the lists there are picked up without knowing about the mod.
struct GameFiles {
    std::filesystem::path exeDir;
    std::filesystem::path dataDir;                       // [Freelancer] data path
    std::filesystem::path initialWorld;                  // [Freelancer] initial_world
    std::vector<std::filesystem::path> resourceDlls;     // [0] is resources.dll, then [Resources] DLL in order
    std::vector<std::filesystem::path> solar;            // [Data] solar
    std::vector<std::filesystem::path> universe;         // [Data] universe
    std::vector<std::filesystem::path> equipment;        // [Data] equipment
    std::vector<std::filesystem::path> ships;            // [Data] ships
    std::vector<std::filesystem::path> goods;            // [Data] goods
    std::vector<std::filesystem::path> markets;          // [Data] markets
};

// exeDir is the folder that holds Freelancer.exe and freelancer.ini.
bool LocateGameFiles(const std::filesystem::path& exeDir, GameFiles* out, std::string* error);

enum class JumpKind {
    Gate,   // jump gates, and the airlocks that join the two halves of a Dyson sphere system
    Hole,   // jump holes
    Other,  // an object with a destination whose archetype is neither
};

struct System {
    std::string nickname;
    uint32_t idsName = 0;
    uint32_t idsInfo = 0;
    double mapX = 0.0, mapY = 0.0;  // position on the navigation map
    int visit = 0;                  // what the game's own map makes of it, as written; 128: it is never shown there
    std::filesystem::path file;
    bool read = false;              // that file could be read: a base with no object in it has none
    std::vector<std::string> factions;  // lower-cased nicknames of those with ships in its zones, each once, sorted
};

struct Base {
    std::string nickname;
    int system = -1;  // index into Universe::systems
    uint32_t idsName = 0;

    // From the object a ship docks with, in the system's own file; empty and 0 if there is none.
    std::string owner;     // the faction whose standing decides who may dock, as written
    uint32_t idsInfo = 0;  // its infocard (Index::BaseDescription has the whole text)

    // The objects in space that lead into it, by nickname: the station or planet itself, its docking
    // ring, its moorings. A save game names the closed ones (Situation::closedBases).
    std::vector<std::string> doors;

    // What a ship can dock with there, in all of its objects together: bits of Dock (landing.h, which has the answer
    // to whether a ship can land). 0: no object in space leads into it, or none of them has a dock.
    unsigned docks = 0;
};

// One direction of a connection: the object in `from` that takes a ship to `to`.
struct Jump {
    std::string nickname;
    int from = -1;
    int to = -1;
    JumpKind kind = JumpKind::Other;
    bool locked = false;  // listed in initialworld.ini [locked_gates]: closed when a new game starts
    uint32_t idsName = 0;
};

struct Universe {
    std::vector<System> systems;
    std::vector<Base> bases;
    std::vector<Jump> jumps;
    std::vector<std::string> warnings;  // data that had to be left out, and why

    int FindSystem(std::string_view nickname) const;  // -1 if there is none; case-insensitive
    int FindBase(std::string_view nickname) const;
};

bool LoadUniverse(const GameFiles& files, Universe* out, std::string* error);

// A reason for not reading `file`, with the file called by its name alone. Pages print such reasons,
// and a whole path can have the name of whoever uses the computer in it.
std::string WithoutFolder(std::string reason, const std::filesystem::path& file);

// Which parts of a universe count as known to a player: one flag for each entry of
// Universe::systems, ::bases and ::jumps. Made from a save game (savegame.h).
struct Known {
    std::vector<char> systems;
    std::vector<char> bases;
    std::vector<char> jumps;

    bool System(int i) const { return i >= 0 && static_cast<size_t>(i) < systems.size() && systems[static_cast<size_t>(i)] != 0; }
    bool Base(int i) const { return i >= 0 && static_cast<size_t>(i) < bases.size() && bases[static_cast<size_t>(i)] != 0; }
    bool Jump(int i) const { return i >= 0 && static_cast<size_t>(i) < jumps.size() && jumps[static_cast<size_t>(i)] != 0; }
};

struct JumpFilter {
    bool gatesOnly = false;        // leave out jump holes (and anything that is not a gate)
    bool avoidLocked = false;      // leave out connections that are closed at the start of a game
    const Known* known = nullptr;  // travel only by connections that are known; null for all of them

    // With avoidLocked: one flag for each entry of Universe::jumps saying which are closed, used
    // instead of Jump::locked (a player's own locked gates, from their save). Null, or a list of
    // the wrong length: Jump::locked decides.
    const std::vector<char>* closed = nullptr;
};

// Whether a ship goes by that jump (Universe::jumps) under those rules.
bool LetsThrough(const Universe& universe, const JumpFilter& filter, int jump);

// The number of jumps between every pair of systems.
class HopTable {
public:
    HopTable() = default;
    HopTable(int systems, std::vector<int> hops) : systems_(systems), hops_(std::move(hops)) {}

    int Systems() const { return systems_; }
    // 0 for a system and itself, -1 if there is no way through (or an index is out of range).
    int Count(int from, int to) const
    {
        if (from < 0 || to < 0 || from >= systems_ || to >= systems_)
            return -1;
        return hops_[static_cast<size_t>(from) * static_cast<size_t>(systems_) + static_cast<size_t>(to)];
    }

private:
    int systems_ = 0;
    std::vector<int> hops_;
};

HopTable CountHops(const Universe& universe, const JumpFilter& filter);

// The systems passed through, both ends included; empty if there is no way through.
std::vector<int> ShortestPath(const Universe& universe, int from, int to, const JumpFilter& filter);

}  // namespace fl
