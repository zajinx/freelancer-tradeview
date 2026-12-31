#include "waypoints.h"

#include <cstring>

#include "exposure.h"
#include "flhash.h"
#include "ini_reader.h"

namespace fl {
namespace {

// As the game reads what comes back when its own "Best Path" was asked for.
struct PacketHead {
    uint32_t request;     // the game does not look at it
    int32_t count;
    unsigned char noWay;  // 1: "no path found", which the player is told. Never sent
    unsigned char unused[3];
};
struct PacketPoint {
    float x, y, z;
    uint32_t object, system;
};
static_assert(sizeof(PacketHead) == 12 && sizeof(PacketPoint) == 20);

bool Within(int i, size_t count) { return i >= 0 && static_cast<size_t>(i) < count; }

// `place` is one of PatrolMap's own indices. False if the files put it nowhere.
bool Add(const Universe& universe, const PatrolMap& places, int system, const std::vector<int>& list, int which, WaypointList* out)
{
    if (!Within(system, universe.systems.size()) || !Within(system, places.systems.size()) || !Within(which, list.size()))
        return false;
    const std::vector<Spot>& spots = places.systems[static_cast<size_t>(system)].places;
    const int place = list[static_cast<size_t>(which)];
    if (!Within(place, spots.size()) || spots[static_cast<size_t>(place)].object.empty())
        return false;
    const Spot& spot = spots[static_cast<size_t>(place)];
    out->points.push_back({static_cast<float>(spot.at.x), static_cast<float>(spot.at.y), static_cast<float>(spot.at.z), CreateId(spot.object),
                           CreateId(universe.systems[static_cast<size_t>(system)].nickname)});
    out->names.push_back(spot.object);
    return true;
}

WaypointList Only(WaypointList::State state)
{
    WaypointList none;
    none.state = state;
    return none;
}

}  // namespace

WaypointList FindWaypoints(const Universe& universe, const PatrolMap& places, const WayToFly& way)
{
    using State = WaypointList::State;
    const bool atBase = Within(way.from, universe.bases.size());
    if ((!atBase && (way.beginAtFrom || !Within(way.fromSystem, universe.systems.size()))) || !Within(way.to, universe.bases.size()))
        return Only(State::NoWay);
    const int begin = atBase ? universe.bases[static_cast<size_t>(way.from)].system : way.fromSystem;
    const auto pilotIsIn = [&](int system) { return Within(system, universe.systems.size()) && CreateId(universe.systems[static_cast<size_t>(system)].nickname) == way.in; };
    int at = begin;
    int first = way.in == 0 || pilotIsIn(at) ? 0 : -1;  // of the jumps; a way that comes through the pilot's system twice is not cut short
    for (size_t i = 0; i < way.jumps.size(); ++i) {
        const int jump = way.jumps[i];
        if (!Within(jump, universe.jumps.size()) || universe.jumps[static_cast<size_t>(jump)].from != at)
            return Only(State::NoWay);
        at = universe.jumps[static_cast<size_t>(jump)].to;
        if (first < 0 && !way.beginAtFrom && pilotIsIn(at))
            first = static_cast<int>(i) + 1;
    }
    if (at < 0 || at != universe.bases[static_cast<size_t>(way.to)].system)
        return Only(State::NoWay);

    std::vector<int> before;  // from where the pilot is to where it begins
    if (first < 0) {
        if (!way.beginAtFrom || way.before.empty())
            return Only(State::Elsewhere);
        before = way.before;
        first = 0;
        int comesTo = -1;
        for (size_t i = 0; i < before.size(); ++i) {
            if (!Within(before[i], universe.jumps.size()))
                return Only(State::NoWay);
            const Jump& jump = universe.jumps[static_cast<size_t>(before[i])];
            if (i == 0 ? !pilotIsIn(jump.from) : jump.from != comesTo)
                return Only(State::NoWay);
            comesTo = jump.to;
        }
        if (comesTo != begin)
            return Only(State::NoWay);
    }

    WaypointList list;
    list.state = State::Ready;
    list.behind = static_cast<size_t>(first);
    bool all = true;
    const auto goBy = [&](int jump) { all = all && Add(universe, places, universe.jumps[static_cast<size_t>(jump)].from, places.leaveAt, jump, &list); };
    for (const int jump : before)
        goBy(jump);
    all = all && (!way.beginAtFrom || Add(universe, places, begin, places.baseAt, way.from, &list));
    for (size_t i = list.behind; i < way.jumps.size(); ++i)
        goBy(way.jumps[i]);
    all = all && Add(universe, places, at, places.baseAt, way.to, &list);
    return !all ? Only(State::NotKnown) : list.points.size() > kMostWaypoints ? Only(State::TooMany) : list;
}

std::vector<int> JumpsThere(const Universe& universe, int from, int to, const JumpFilter& filter)
{
    const std::vector<int> systems = ShortestPath(universe, from, to, filter);
    std::vector<int> jumps;
    for (size_t leg = 1; leg < systems.size(); ++leg) {
        int best = -1;
        for (size_t i = 0; i < universe.jumps.size(); ++i) {
            const Jump& jump = universe.jumps[i];
            if (jump.from == systems[leg - 1] && jump.to == systems[leg] && LetsThrough(universe, filter, static_cast<int>(i)) &&
                (best < 0 || jump.kind < universe.jumps[static_cast<size_t>(best)].kind))  // they are in the order gate, hole, anything else
                best = static_cast<int>(i);
        }
        jumps.push_back(best);
    }
    return jumps;
}

int JumpBetween(const Universe& universe, int from, int to, JumpKind kind, const Known* known, const std::vector<char>* closed)
{
    int best = -1, bestWorth = -1;
    for (size_t i = 0; i < universe.jumps.size(); ++i) {
        const Jump& jump = universe.jumps[i];
        if (jump.from != from || jump.to != to || jump.kind != kind)
            continue;
        const bool isKnown = known == nullptr || known->Jump(static_cast<int>(i));
        const bool isOpen = closed == nullptr || closed->size() != universe.jumps.size() || (*closed)[i] == 0;
        const int worth = (isKnown ? 2 : 0) + (isOpen ? 1 : 0);
        if (worth > bestWorth) {
            best = static_cast<int>(i);
            bestWorth = worth;
        }
    }
    return best;
}

std::vector<unsigned char> WaypointsPacket(const std::vector<Waypoint>& points)
{
    if (points.size() > kMostWaypoints)
        return {};
    const size_t count = points.empty() ? 0 : points.size() + 1;
    std::vector<unsigned char> packet(sizeof(PacketHead) + count * sizeof(PacketPoint), 0);
    const PacketHead head{0, static_cast<int32_t>(count), 0, {0, 0, 0}};
    std::memcpy(packet.data(), &head, sizeof(head));
    for (size_t i = 0; i < count; ++i) {
        const bool spare = i == points.size();
        const Waypoint& point = spare ? points.back() : points[i];
        const PacketPoint one{point.x, point.y, point.z, spare ? 0 : point.object, point.system};
        std::memcpy(packet.data() + sizeof(PacketHead) + i * sizeof(PacketPoint), &one, sizeof(one));
    }
    return packet;
}

bool StoryPathWaiting(std::string_view saveText)
{
    IniFile save;
    ParseIniText(saveText, &save);
    for (const IniSection& section : save.sections)
        if (section.Is("MissionState") && section.Find("nnpath") != nullptr)
            return true;
    return false;
}

}  // namespace fl
