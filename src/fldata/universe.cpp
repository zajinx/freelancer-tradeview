#include "universe.h"

#include <algorithm>
#include <deque>
#include <unordered_map>
#include <unordered_set>

#include "flhash.h"
#include "ini_reader.h"
#include "landing.h"

namespace fl {
namespace {

namespace fs = std::filesystem;

// Paths in the ini files are Latin-1 bytes with backslashes.
fs::path PathFromIni(std::string_view text)
{
    std::wstring wide;
    wide.reserve(text.size());
    for (const char c : text)
        wide.push_back(static_cast<wchar_t>(static_cast<unsigned char>(c)));
    return fs::path(wide);
}

fs::path Join(const fs::path& folder, std::string_view relative)
{
    return (folder / PathFromIni(relative)).lexically_normal();
}

std::vector<int> Neighbours(const Universe& universe, const JumpFilter& filter, int system)
{
    std::vector<int> out;
    for (size_t i = 0; i < universe.jumps.size(); ++i)
        if (universe.jumps[i].from == system && LetsThrough(universe, filter, static_cast<int>(i)))
            out.push_back(universe.jumps[i].to);
    return out;
}

// Breadth-first search from one system. distance[i] is -1 where there is no way through;
// previous[i] is the system the search came from.
void Search(const std::vector<std::vector<int>>& neighbours, int from, std::vector<int>* distance, std::vector<int>* previous)
{
    const size_t count = neighbours.size();
    distance->assign(count, -1);
    if (previous != nullptr)
        previous->assign(count, -1);
    std::deque<int> queue;
    (*distance)[static_cast<size_t>(from)] = 0;
    queue.push_back(from);
    while (!queue.empty()) {
        const int here = queue.front();
        queue.pop_front();
        for (const int next : neighbours[static_cast<size_t>(here)]) {
            if ((*distance)[static_cast<size_t>(next)] != -1)
                continue;
            (*distance)[static_cast<size_t>(next)] = (*distance)[static_cast<size_t>(here)] + 1;
            if (previous != nullptr)
                (*previous)[static_cast<size_t>(next)] = here;
            queue.push_back(next);
        }
    }
}

std::vector<std::vector<int>> AllNeighbours(const Universe& universe, const JumpFilter& filter)
{
    std::vector<std::vector<int>> neighbours(universe.systems.size());
    for (size_t i = 0; i < neighbours.size(); ++i)
        neighbours[i] = Neighbours(universe, filter, static_cast<int>(i));
    return neighbours;
}

}  // namespace

// --- finding the files ------------------------------------------------------------------------
bool LocateGameFiles(const std::filesystem::path& exeDir, GameFiles* out, std::string* error)
{
    *out = GameFiles();
    IniFile ini;
    if (!LoadIni(exeDir / "freelancer.ini", &ini, error))
        return false;

    std::string dataPath = "..\\data";
    std::string initialWorld = "InitialWorld.ini";
    for (const IniSection& section : ini.sections) {
        if (!section.Is("Freelancer"))
            continue;
        dataPath = std::string(section.Str("data path", dataPath));
        initialWorld = std::string(section.Str("initial_world", initialWorld));
    }

    out->exeDir = exeDir;
    out->dataDir = Join(exeDir, dataPath);
    out->initialWorld = Join(out->dataDir, initialWorld);
    out->resourceDlls.push_back(exeDir / "resources.dll");

    for (const IniSection& section : ini.sections) {
        if (section.Is("Resources")) {
            for (const IniEntry* entry : section.All("DLL"))
                if (!entry->Str().empty())
                    out->resourceDlls.push_back(Join(exeDir, entry->Str()));
        } else if (section.Is("Data")) {
            for (const IniEntry& entry : section.entries) {
                if (entry.Str().empty())
                    continue;
                std::vector<fs::path>* list =
                    EqualsNoCase(entry.key, "solar") ? &out->solar :
                    EqualsNoCase(entry.key, "universe") ? &out->universe :
                    EqualsNoCase(entry.key, "equipment") ? &out->equipment :
                    EqualsNoCase(entry.key, "ships") ? &out->ships :
                    EqualsNoCase(entry.key, "goods") ? &out->goods :
                    EqualsNoCase(entry.key, "markets") ? &out->markets : nullptr;
                if (list != nullptr)
                    list->push_back(Join(out->dataDir, entry.Str()));
            }
        }
    }
    return true;
}

// --- systems, bases, jumps ----------------------------------------------------------------------
int Universe::FindSystem(std::string_view nickname) const
{
    for (size_t i = 0; i < systems.size(); ++i)
        if (EqualsNoCase(systems[i].nickname, nickname))
            return static_cast<int>(i);
    return -1;
}

int Universe::FindBase(std::string_view nickname) const
{
    for (size_t i = 0; i < bases.size(); ++i)
        if (EqualsNoCase(bases[i].nickname, nickname))
            return static_cast<int>(i);
    return -1;
}

bool LoadUniverse(const GameFiles& files, Universe* out, std::string* error)
{
    *out = Universe();
    if (error != nullptr)
        error->clear();
    std::string reason;

    // Which archetypes are gates and which are holes, and what a ship can dock with at each.
    std::unordered_map<std::string, JumpKind> kinds;
    std::unordered_map<std::string, unsigned> docks;
    for (const fs::path& path : files.solar) {
        IniFile ini;
        if (!LoadIni(path, &ini, &reason)) {
            out->warnings.push_back(reason);
            continue;
        }
        for (const IniSection& section : ini.sections) {
            if (!section.Is("Solar"))
                continue;
            const std::string_view type = section.Str("type");
            if (EqualsNoCase(type, "JUMP_GATE") || EqualsNoCase(type, "AIRLOCK_GATE"))
                kinds[ToLower(section.Str("nickname"))] = JumpKind::Gate;
            else if (EqualsNoCase(type, "JUMP_HOLE"))
                kinds[ToLower(section.Str("nickname"))] = JumpKind::Hole;
            unsigned& has = docks[ToLower(section.Str("nickname"))];
            for (const IniEntry* entry : section.All("docking_sphere"))
                has |= DockOf(entry->Str());
        }
    }

    // Connections that are closed when a new game starts, by the hash of the object's nickname.
    std::unordered_set<uint32_t> locked;
    {
        IniFile ini;
        if (!LoadIni(files.initialWorld, &ini, &reason)) {
            out->warnings.push_back(reason);
        } else {
            for (const IniSection& section : ini.sections)
                if (section.Is("locked_gates"))
                    for (const IniEntry* entry : section.All("locked_gate"))
                        locked.insert(static_cast<uint32_t>(entry->Int(0, 0)));
        }
    }

    // Systems first: a base names its system, and the file lists bases before systems.
    std::vector<IniFile> universeFiles;
    for (const fs::path& path : files.universe) {
        IniFile ini;
        if (!LoadIni(path, &ini, &reason)) {
            if (error != nullptr)
                *error = reason;
            return false;
        }
        for (const IniSection& section : ini.sections) {
            if (!section.Is("system") || section.Str("nickname").empty())
                continue;
            System system;
            system.nickname = std::string(section.Str("nickname"));
            system.idsName = static_cast<uint32_t>(section.Int("strid_name", 0));
            system.idsInfo = static_cast<uint32_t>(section.Int("ids_info", 0));
            if (const IniEntry* pos = section.Find("pos")) {
                system.mapX = pos->Num(0, 0.0);
                system.mapY = pos->Num(1, 0.0);
            }
            system.visit = static_cast<int>(section.Int("visit", 0));
            if (!section.Str("file").empty())
                system.file = Join(path.parent_path(), section.Str("file"));
            out->systems.push_back(std::move(system));
        }
        universeFiles.push_back(std::move(ini));
    }
    if (out->systems.empty()) {
        if (error != nullptr)
            *error = files.universe.empty() ? "freelancer.ini names no universe file" : "the universe file lists no systems";
        return false;
    }

    for (const IniFile& ini : universeFiles) {
        for (const IniSection& section : ini.sections) {
            if (!section.Is("Base") || section.Str("nickname").empty())
                continue;
            Base base;
            base.nickname = std::string(section.Str("nickname"));
            base.system = out->FindSystem(section.Str("system"));
            base.idsName = static_cast<uint32_t>(section.Int("strid_name", 0));
            if (base.system < 0) {
                out->warnings.push_back("base " + base.nickname + " is in unknown system '" + std::string(section.Str("system")) + "'; left out");
                continue;
            }
            out->bases.push_back(std::move(base));
        }
    }

    // Each system's own file holds its objects and its zones. The objects with a destination are
    // the jumps, the ones that name a base are where a ship docks with it, and the zones say who
    // flies there.
    enum class Described { No, FromElsewhere, FromItsOwnSystem };
    std::vector<Described> described(out->bases.size(), Described::No);
    std::vector<char> ledInto(out->bases.size(), 0);  // whether some object says that ships dock with the base there
    for (size_t index = 0; index < out->systems.size(); ++index) {
        System& system = out->systems[index];
        if (system.file.empty()) {
            out->warnings.push_back("system " + system.nickname + " has no file");
            continue;
        }
        IniFile ini;
        if (!LoadIni(system.file, &ini, &reason)) {
            out->warnings.push_back("system " + system.nickname + ": " + reason);
            continue;
        }
        system.read = true;
        for (const IniSection& section : ini.sections) {
            if (section.Is("zone")) {
                for (const IniEntry* entry : section.All("faction"))
                    if (!entry->Str().empty())
                        system.factions.push_back(ToLower(entry->Str()));
                continue;
            }
            if (!section.Is("Object"))
                continue;

            // Several objects can be the same base: a planet and, after it, its docking ring, or
            // mining machines in two systems. The first one in the base's own system speaks for it.
            const int baseIndex = section.Str("base").empty() ? -1 : out->FindBase(section.Str("base"));
            if (baseIndex >= 0) {
                Base& base = out->bases[static_cast<size_t>(baseIndex)];
                const Described source = base.system == static_cast<int>(index) ? Described::FromItsOwnSystem : Described::FromElsewhere;
                Described& known = described[static_cast<size_t>(baseIndex)];
                if (source > known) {
                    known = source;
                    base.owner = std::string(section.Str("reputation"));
                    base.idsInfo = static_cast<uint32_t>(section.Int("ids_info", 0));
                }
            }
            // A docking ring names its base with "dock_with" and no "base"; most stations have both.
            const int leadsTo = baseIndex >= 0 || section.Str("dock_with").empty() ? baseIndex : out->FindBase(section.Str("dock_with"));
            if (leadsTo >= 0)
                out->bases[static_cast<size_t>(leadsTo)].doors.emplace_back(section.Str("nickname"));
            // Ships dock with it only by that line: an object that has "base" alone lets nobody in.
            const int docksWith = section.Str("dock_with").empty() ? -1 : out->FindBase(section.Str("dock_with"));
            if (docksWith >= 0) {
                const auto has = docks.find(ToLower(section.Str("archetype")));
                out->bases[static_cast<size_t>(docksWith)].docks |= has != docks.end() ? has->second : static_cast<unsigned>(Dock::NotKnown);
                ledInto[static_cast<size_t>(docksWith)] = 1;
            }

            const IniEntry* destination = section.Find("goto");
            if (destination == nullptr || destination->Str().empty())
                continue;
            Jump jump;
            jump.nickname = std::string(section.Str("nickname"));
            jump.from = static_cast<int>(index);
            jump.to = out->FindSystem(destination->Str());
            if (jump.to < 0) {
                out->warnings.push_back("jump " + jump.nickname + " in " + system.nickname + " goes to unknown system '" +
                                        std::string(destination->Str()) + "'; left out");
                continue;
            }
            const auto kind = kinds.find(ToLower(section.Str("archetype")));
            jump.kind = kind != kinds.end() ? kind->second : JumpKind::Other;
            jump.locked = locked.count(CreateId(jump.nickname)) != 0;
            jump.idsName = static_cast<uint32_t>(section.Int("ids_name", 0));
            out->jumps.push_back(std::move(jump));
        }
        std::sort(system.factions.begin(), system.factions.end());
        system.factions.erase(std::unique(system.factions.begin(), system.factions.end()), system.factions.end());
    }
    // What leads into a base can lie in any system: with one that could not be read, any base may have a dock there.
    // And where ships dock with a base and nothing there has a dock (beside one that has, it is decoration), what the
    // game does with a ship was not read: its check has an answer of its own for such an object. Not known, so open.
    const bool allRead = std::all_of(out->systems.begin(), out->systems.end(), [](const System& system) { return system.read; });
    for (size_t i = 0; i < out->bases.size(); ++i)
        if (!allRead || (ledInto[i] != 0 && out->bases[i].docks == 0))
            out->bases[i].docks |= Dock::NotKnown;
    return true;
}

std::string WithoutFolder(std::string reason, const fs::path& file)
{
    const std::string whole = file.u8string();
    const size_t at = whole.empty() ? std::string::npos : reason.find(whole);
    return at == std::string::npos ? reason : reason.replace(at, whole.size(), file.filename().u8string());
}

// --- distances ---------------------------------------------------------------------------------
HopTable CountHops(const Universe& universe, const JumpFilter& filter)
{
    const size_t count = universe.systems.size();
    const std::vector<std::vector<int>> neighbours = AllNeighbours(universe, filter);
    std::vector<int> hops(count * count, -1);
    std::vector<int> distance;
    for (size_t from = 0; from < count; ++from) {
        Search(neighbours, static_cast<int>(from), &distance, nullptr);
        for (size_t to = 0; to < count; ++to)
            hops[from * count + to] = distance[to];
    }
    return HopTable(static_cast<int>(count), std::move(hops));
}

bool LetsThrough(const Universe& universe, const JumpFilter& filter, int jump)
{
    if (jump < 0 || static_cast<size_t>(jump) >= universe.jumps.size())
        return false;
    const Jump& by = universe.jumps[static_cast<size_t>(jump)];
    if (filter.gatesOnly && by.kind != JumpKind::Gate)
        return false;
    const bool ownList = filter.closed != nullptr && filter.closed->size() == universe.jumps.size();
    if (filter.avoidLocked && (ownList ? (*filter.closed)[static_cast<size_t>(jump)] != 0 : by.locked))
        return false;
    return filter.known == nullptr || filter.known->Jump(jump);
}

std::vector<int> ShortestPath(const Universe& universe, int from, int to, const JumpFilter& filter)
{
    const int count = static_cast<int>(universe.systems.size());
    if (from < 0 || to < 0 || from >= count || to >= count)
        return {};
    std::vector<int> distance, previous;
    Search(AllNeighbours(universe, filter), from, &distance, &previous);
    if (distance[static_cast<size_t>(to)] < 0)
        return {};
    std::vector<int> path;
    for (int at = to; at != -1; at = previous[static_cast<size_t>(at)])
        path.push_back(at);
    return std::vector<int>(path.rbegin(), path.rend());
}

}  // namespace fl
