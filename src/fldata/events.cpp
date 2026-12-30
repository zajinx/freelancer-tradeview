#include "events.h"

#include <algorithm>
#include <cmath>
#include <functional>
#include <map>
#include <queue>
#include <set>
#include <tuple>
#include <utility>

#include "access.h"
#include "flhash.h"
#include "ini_reader.h"

namespace fl {
namespace {

// The lines of the game's log that say what a mission from the job board was, and how it ended.
// They are texts of the game's own DLLs, so they are the same whatever a mod adds.
constexpr uint32_t kMissionText = 327681;   // made of parts, one of them the next
constexpr uint32_t kMissionPay = 327682;    // difficulty, reward
constexpr uint32_t kThanksText = 327731;    // from the faction it was flown for
constexpr uint32_t kRegretText = 327730;

// The pages of the diary the game keeps: these numbers, and the one before the story starts.
bool IsDiary(uint32_t text) { return text == 1553 || (text >= 30000 && text < 31000); }

// Where nobody knows, the likelier is taken: that nothing had been done there yet.
bool MayBeAsTheyLand(const Snapshot& save) { return MadeOnLanding(save) || MadeNobodyKnowsWhen(save); }

bool IsStoryTitle(const Snapshot& save) { return save.pilot.description > 1 && save.pilot.description != kAutoSaveTitle; }

template <class T>
const T& Nth(const std::vector<T>& list, int i)
{
    return list[static_cast<size_t>(i)];
}

int Find(const std::unordered_map<uint32_t, int>& map, uint32_t id)
{
    const auto found = map.find(id);
    return found != map.end() ? found->second : -1;
}

int Whole(double value) { return static_cast<int>(std::clamp(value, -2147483000.0, 2147483000.0)); }

}  // namespace

// --- the catalog --------------------------------------------------------------------------------

Catalog::Catalog(const Index& from) : index(from)
{
    const auto fill = [](std::unordered_map<uint32_t, int>* map, const auto& list) {
        for (size_t i = 0; i < list.size(); ++i)
            map->emplace(CreateId(list[i].nickname), static_cast<int>(i));
    };
    fill(&goods_, index.goods.goods);
    // Should a mod give a good another nickname than its equipment, a save has the equipment's.
    for (size_t i = 0; i < index.goods.goods.size(); ++i)
        if (!index.goods.goods[i].equipment.empty())
            goods_.emplace(CreateId(index.goods.goods[i].equipment), static_cast<int>(i));
    fill(&equipment_, index.goods.equipment);
    fill(&ships_, index.goods.ships);
    fill(&bases_, index.universe.bases);
    fill(&systems_, index.universe.systems);
    for (size_t i = 0; i < index.factions.factions.size(); ++i) {
        const fl::Faction& faction = index.factions.factions[i];
        factions_.emplace(FactionId(faction.nickname), static_cast<int>(i));
        if (faction.idsName != 0)
            factionNames_.emplace(faction.idsName, static_cast<int>(i));
        if (faction.idsShortName != 0)
            factionNames_.emplace(faction.idsShortName, static_cast<int>(i));
    }
    for (const Jump& jump : index.universe.jumps)
        jumpIds_.push_back(CreateId(jump.nickname));

    hulls_.assign(index.goods.ships.size(), -1);
    for (size_t i = 0; i < index.goods.goods.size(); ++i) {
        const fl::Good& good = index.goods.goods[i];
        const int ship = good.category == GoodCategory::ShipHull ? index.goods.FindShip(good.ship) : -1;
        if (ship >= 0 && Nth(hulls_, ship) < 0)
            hulls_[static_cast<size_t>(ship)] = static_cast<int>(i);
    }
    shipsSold_.resize(index.universe.bases.size());
    dealers_.assign(index.universe.bases.size(), 0);
    for (size_t base = 0; base < index.markets.bases.size() && base < shipsSold_.size(); ++base) {
        for (const MarketGood& line : index.markets.bases[base].goods) {
            const fl::Good& good = Nth(index.goods.goods, line.good);
            if (good.category == GoodCategory::Equipment)
                dealers_[base] = 1;
            if (good.category != GoodCategory::Ship)
                continue;
            const int hull = index.goods.FindGood(good.hull);
            const int ship = hull >= 0 ? index.goods.FindShip(Nth(index.goods.goods, hull).ship) : -1;
            if (ship >= 0)
                shipsSold_[base].push_back({ship, line.good});
        }
    }
}

Thing Catalog::Good(uint32_t id) const
{
    Thing thing;
    thing.id = id;
    thing.index = Find(goods_, id);
    if (thing.index >= 0) {
        thing.nickname = Nth(index.goods.goods, thing.index).nickname;
        thing.name = Nth(index.goodNames, thing.index);
        return thing;
    }
    const int item = Find(equipment_, id);  // some equipment is not for sale
    if (item >= 0) {
        const Equipment& equipment = Nth(index.goods.equipment, item);
        thing.nickname = equipment.nickname;
        thing.name = Text(equipment.idsName);
        if (thing.name.empty())
            thing.name = equipment.nickname;
    }
    return thing;
}

Ware Catalog::WareOf(uint32_t id) const
{
    const int item = Find(equipment_, id);
    const int good = Find(goods_, id);
    if (good >= 0 && Nth(index.goods.goods, good).category == GoodCategory::Commodity)
        return Ware::Commodity;
    if (item < 0)
        return good >= 0 ? Ware::Equipment : Ware::None;
    const std::string& kind = Nth(index.goods.equipment, item).kind;
    if (EqualsNoCase(kind, "Commodity"))
        return Ware::Commodity;
    for (const char* usedUp : {"RepairKit", "ShieldBattery", "Munition", "Mine", "CounterMeasure"})
        if (EqualsNoCase(kind, usedUp))
            return Ware::Supplies;
    return Ware::Equipment;
}

Thing Catalog::Ship(uint32_t id) const
{
    Thing thing;
    thing.id = id;
    thing.index = Find(ships_, id);
    if (thing.index >= 0) {
        const fl::Ship& ship = Nth(index.goods.ships, thing.index);
        thing.nickname = ship.nickname;
        thing.name = Text(ship.idsName);
        if (thing.name.empty())
            thing.name = ship.nickname;
    }
    return thing;
}

Thing Catalog::Faction(std::string_view nickname) const
{
    Thing thing;
    thing.index = index.factions.Find(nickname);
    thing.nickname = thing.index >= 0 ? Nth(index.factions.factions, thing.index).nickname : std::string(nickname);
    thing.name = thing.index >= 0 ? Nth(index.factionNames, thing.index) : thing.nickname;
    thing.id = FactionId(nickname);
    return thing;
}

Thing Catalog::FactionById(uint32_t id) const
{
    const int faction = Find(factions_, id);
    if (faction >= 0)
        return Faction(Nth(index.factions.factions, faction).nickname);
    Thing thing;
    thing.id = id;
    return thing;
}

Thing Catalog::FactionByName(uint32_t textId) const
{
    const int faction = Find(factionNames_, textId);
    return faction >= 0 ? Faction(Nth(index.factions.factions, faction).nickname) : Thing();
}

Place Catalog::At(int system, int base) const
{
    Place place;
    place.base = base;
    place.system = base >= 0 ? Nth(index.universe.bases, base).system : system;
    if (place.system >= 0)
        place.systemName = Nth(index.systemNames, place.system);
    if (base >= 0)
        place.baseName = Nth(index.baseNames, base);
    return place;
}

Place Catalog::Of(const Snapshot& save) const
{
    return At(index.universe.FindSystem(save.pilot.system), save.pilot.base.empty() ? -1 : index.universe.FindBase(save.pilot.base));
}

int Catalog::BaseIndex(uint32_t id) const { return Find(bases_, id); }
int Catalog::SystemIndex(uint32_t id) const { return Find(systems_, id); }

std::string Catalog::Text(uint32_t textId) const
{
    return textId != 0 && index.resources != nullptr ? index.resources->Name(textId) : std::string();
}

Hop Catalog::MakeHop(int jump) const
{
    const Jump& from = Nth(index.universe.jumps, jump);
    Hop hop;
    hop.jump = jump;
    hop.from = from.from;
    hop.to = from.to;
    hop.kind = from.kind;
    hop.name = Text(from.idsName);
    if (hop.name.empty())
        hop.name = from.nickname;
    hop.fromName = Nth(index.systemNames, from.from);
    hop.toName = Nth(index.systemNames, from.to);
    return hop;
}

int Catalog::HullOf(int ship) const { return ship >= 0 ? Nth(hulls_, ship) : -1; }

bool Catalog::SellsShip(int base, int ship) const
{
    if (base < 0 || ship < 0)
        return false;
    const std::vector<ForSale>& sold = Nth(shipsSold_, base);
    return std::any_of(sold.begin(), sold.end(), [ship](const ForSale& sale) { return sale.ship == ship; });
}

int Catalog::ComesWithShip(int base, int ship, int good) const
{
    if (base < 0 || ship < 0 || good < 0)
        return 0;
    const fl::Good& wanted = Nth(index.goods.goods, good);
    int count = 0;
    for (const ForSale& sale : Nth(shipsSold_, base))
        if (sale.ship == ship)
            for (const fl::Good::Addon& addon : Nth(index.goods.goods, sale.package).addons)
                if (EqualsNoCase(addon.good, wanted.nickname) || EqualsNoCase(addon.good, wanted.equipment))
                    count += addon.count;
    return count;
}

bool Catalog::HasEquipmentDealer(int base) const { return base >= 0 && Nth(dealers_, base) != 0; }

namespace {

// --- what is new --------------------------------------------------------------------------------

// A connection has an object at either end, and which of the two a save names says nothing.
using Pair = std::pair<int, int>;
Pair PairOf(const Jump& jump) { return {std::min(jump.from, jump.to), std::max(jump.from, jump.to)}; }

// What the later save has that the earlier one had not, in terms of the index.
struct News {
    std::set<int> systems;
    std::set<int> bases;
    std::set<Pair> holes;           // flown through
    std::set<int> seenHoles;        // jumps: came onto the map only
    int charted = 0;
};

News WhatIsNew(const Catalog& catalog, const Snapshot& before, const Snapshot& after)
{
    News news;
    for (const uint32_t id : after.visited.systems)
        if (before.visited.systems.count(id) == 0 && catalog.SystemIndex(id) >= 0)
            news.systems.insert(catalog.SystemIndex(id));
    for (const uint32_t id : after.visited.bases)
        if (before.visited.bases.count(id) == 0 && catalog.BaseIndex(id) >= 0)
            news.bases.insert(catalog.BaseIndex(id));

    const std::vector<Jump>& jumps = catalog.index.universe.jumps;
    std::unordered_map<uint32_t, int> jumpOf;
    std::set<Pair> usedBefore, usedNow;
    for (size_t i = 0; i < jumps.size(); ++i) {
        const uint32_t id = catalog.JumpId(static_cast<int>(i));
        jumpOf.emplace(id, static_cast<int>(i));
        if (before.visited.holes.count(id) != 0)
            usedBefore.insert(PairOf(jumps[i]));
        if (after.visited.holes.count(id) != 0)
            usedNow.insert(PairOf(jumps[i]));
    }
    for (const Pair& hole : usedNow)
        if (usedBefore.count(hole) == 0)
            news.holes.insert(hole);

    if (before.map.empty() || after.map.empty())
        return news;
    for (const Snapshot::Mark& mark : after.map) {
        if (mark.what < 65536 || before.OnMap(mark.what))
            continue;
        const auto jump = jumpOf.find(mark.what);
        if (jump == jumpOf.end())
            news.charted += mark.flags != 31 ? 1 : 0;  // 31: a base's own object, and the base has an event
        else if (Nth(jumps, jump->second).kind == JumpKind::Hole && usedNow.count(PairOf(Nth(jumps, jump->second))) == 0)
            news.seenHoles.insert(jump->second);
    }
    return news;
}

int KillsBetween(const Snapshot& before, const Snapshot& after, std::vector<Snapshot::Tally>* byShip)
{
    int total = 0;
    for (const Snapshot::Tally& tally : after.killsByShip) {
        int count = tally.count;
        for (const Snapshot::Tally& old : before.killsByShip)
            if (old.what == tally.what)
                count -= old.count;
        if (count <= 0)
            continue;
        total += count;
        if (byShip != nullptr)
            byShip->push_back({tally.what, count});
    }
    return total;
}

// How many more there are of the story's kind, and of all others.
void MissionsBetween(const std::vector<Snapshot::Tally>& before, const std::vector<Snapshot::Tally>& after, int* story, int* others)
{
    *story = *others = 0;
    for (const Snapshot::Tally& tally : after) {
        int count = tally.count;
        for (const Snapshot::Tally& old : before)
            if (old.what == tally.what)
                count -= old.count;
        if (count > 0)
            *(tally.what == kStoryMissionKind ? story : others) += count;
    }
}

// --- the way ------------------------------------------------------------------------------------

std::vector<Hop> FindWay(const Catalog& catalog, const Snapshot& before, const Snapshot& after, const News& news, bool* supported)
{
    *supported = true;
    const Universe& universe = catalog.index.universe;
    const int from = catalog.Of(before).system, to = catalog.Of(after).system;
    if (from < 0 || to < 0) {
        *supported = false;
        return {};
    }

    // What the way has to take in: systems by number, holes by pair. More than ten at once would
    // take too long, and no two saves of one flight have been seen to have more than a few.
    std::set<int> places = news.systems;
    for (const int base : news.bases)
        places.insert(Nth(universe.bases, base).system);
    places.erase(from);
    places.erase(-1);
    std::vector<int> systems(places.begin(), places.end());
    std::vector<Pair> holes(news.holes.begin(), news.holes.end());
    const bool all = systems.size() + holes.size() <= 10;
    systems.resize(std::min<size_t>(systems.size(), 10));
    holes.resize(std::min<size_t>(holes.size(), 10 - systems.size()));
    if (from == to && systems.empty() && holes.empty())
        return {};

    const auto known = [&](int system) {
        return system == from || system == to || places.count(system) != 0 ||
               after.visited.systems.count(CreateId(Nth(universe.systems, system).nickname)) != 0;
    };
    const bool haveMap = !after.map.empty();
    struct Edge {
        int to, jump, cost;
        unsigned takesIn;
    };
    const auto takesIn = [&](const Jump& jump) {
        unsigned bits = 0;
        for (size_t i = 0; i < systems.size(); ++i)
            if (systems[i] == jump.to)
                bits |= 1u << i;
        for (size_t i = 0; i < holes.size(); ++i)
            if (holes[i] == PairOf(jump) && jump.kind != JumpKind::Gate)
                bits |= 1u << (systems.size() + i);
        return bits;
    };
    const unsigned everything = (1u << (systems.size() + holes.size())) - 1u;

    // First only by what the save bears out; then also by holes that are just on the map; then by
    // anything between systems the pilot knows; then by anything there is.
    for (int trust = 0; trust < 4; ++trust) {
        std::vector<std::vector<Edge>> edges(universe.systems.size());
        std::set<Pair> usedNow, seenNow, seenNew;  // new: at either end
        for (size_t i = 0; i < universe.jumps.size(); ++i) {
            const uint32_t id = catalog.JumpId(static_cast<int>(i));
            const Pair pair = PairOf(universe.jumps[i]);
            if (after.visited.holes.count(id) != 0)
                usedNow.insert(pair);
            if (after.OnMap(id))
                seenNow.insert(pair);
            if (after.OnMap(id) && !before.map.empty() && !before.OnMap(id))
                seenNew.insert(pair);
        }
        for (size_t i = 0; i < universe.jumps.size(); ++i) {
            const Jump& jump = universe.jumps[i];
            if (jump.from < 0 || jump.to < 0)
                continue;
            const uint32_t id = catalog.JumpId(static_cast<int>(i));
            const Pair pair = PairOf(jump);
            const bool hole = jump.kind == JumpKind::Hole;
            const bool closed = before.pilot.lockedGates.count(id) != 0 && after.pilot.lockedGates.count(id) != 0;
            const bool seen = seenNow.count(pair) != 0, used = usedNow.count(pair) != 0;
            if (trust < 3 && (closed || !known(jump.from) || !known(jump.to)))
                continue;
            if (trust == 0 && (hole ? !used : haveMap && !seen))
                continue;
            if (trust == 1 && haveMap && !seen && !used)
                continue;
            // Of ways with as many jumps: what is new to this save, then what is on its map, then gates.
            const bool fresh = news.holes.count(pair) != 0 || seenNew.count(pair) != 0;
            const int cost = 1000 + (fresh ? 0 : 2) + (seen || used ? 0 : 4) + (hole ? 1 : 0) + (closed ? 5000 : 0);
            edges[static_cast<size_t>(jump.from)].push_back({jump.to, static_cast<int>(i), cost, takesIn(jump)});
        }

        const size_t states = universe.systems.size() * (static_cast<size_t>(everything) + 1);
        std::vector<int> best(states, -1), by(states, -1);
        std::vector<size_t> came(states, 0);
        const auto state = [&](int system, unsigned taken) { return static_cast<size_t>(system) * (static_cast<size_t>(everything) + 1) + taken; };
        using Step = std::pair<int, size_t>;
        std::priority_queue<Step, std::vector<Step>, std::greater<Step>> open;
        const size_t start = state(from, 0), goal = state(to, everything);
        best[start] = 0;
        open.push({0, start});
        while (!open.empty()) {
            const auto [cost, at] = open.top();
            open.pop();
            if (cost > best[at])
                continue;
            if (at == goal)
                break;
            const int system = static_cast<int>(at / (static_cast<size_t>(everything) + 1));
            const unsigned taken = static_cast<unsigned>(at % (static_cast<size_t>(everything) + 1));
            for (const Edge& edge : edges[static_cast<size_t>(system)]) {
                const size_t next = state(edge.to, taken | edge.takesIn);
                const int sum = cost + edge.cost;
                if (best[next] >= 0 && best[next] <= sum)
                    continue;
                best[next] = sum;
                by[next] = edge.jump;
                came[next] = at;
                open.push({sum, next});
            }
        }
        if (best[goal] < 0)
            continue;
        std::vector<Hop> way;
        for (size_t at = goal; at != start; at = came[at]) {
            Hop hop = catalog.MakeHop(by[at]);
            const Pair pair = PairOf(Nth(universe.jumps, by[at]));
            hop.fresh = news.holes.count(pair) != 0 || seenNew.count(pair) != 0;
            way.push_back(std::move(hop));
        }
        std::reverse(way.begin(), way.end());
        *supported = trust == 0 && all;
        return way;
    }
    *supported = false;
    return {};
}

// --- missions -----------------------------------------------------------------------------------

// What the game's log still says of the last mission from the job board.
struct MissionRecord {
    Thing faction, against;
    double reward = 0.0;
    bool success = false, failure = false;
};
void LookInto(const Catalog& catalog, const LogText& text, MissionRecord* record)
{
    if (text.id == kMissionPay) {
        int numbers = 0;
        for (const LogText::Value& value : text.values)
            if (value.kind == 'd' && ++numbers == 2)
                record->reward = value.value;
    } else if (record->against.index < 0) {
        for (const LogText::Value& value : text.values)
            if (value.kind == 'F')
                record->against = catalog.FactionByName(value.value);
    }
    for (const LogText& part : text.parts)
        LookInto(catalog, part, record);
}
MissionRecord LastMission(const Catalog& catalog, const Snapshot& save)
{
    MissionRecord record;
    bool mission = false;
    for (const LogText& line : save.log) {  // newest first
        if (line.id == kMissionText && !mission) {
            LookInto(catalog, line, &record);
            mission = true;
        }
        if ((line.id == kThanksText || line.id == kRegretText) && !record.success && !record.failure && !mission) {
            for (const LogText::Value& value : line.values)
                if (value.kind == 'F')
                    record.faction = catalog.FactionByName(value.value);
            (line.id == kThanksText ? record.success : record.failure) = true;
        }
    }
    if (!mission)
        record = MissionRecord();
    return record;
}

bool SameJob(const Snapshot::Job& a, const Snapshot::Job& b)
{
    return a.type == b.type && a.offeredBy == b.offeredBy && a.against == b.against && a.offeredAt == b.offeredAt && a.system == b.system &&
           a.reward == b.reward && a.difficulty == b.difficulty;
}

struct Pay {
    double known = 0.0;
    bool all = true;  // false if a mission was finished whose pay no save tells
};
Pay AddMissions(const Catalog& catalog, const Snapshot& before, const Snapshot& after, bool flown, std::vector<Event>* events)
{
    const When inFlight = flown ? When::Flight : When::AtStart;
    // The bases something was still to be done at after the first save, and had been done at by the second.
    const int left = MadeOnLeaving(before) ? -1 : catalog.Of(before).base, now = MayBeAsTheyLand(after) ? -1 : catalog.Of(after).base;
    int story[3] = {}, others[3] = {};
    MissionsBetween(before.missionsDone, after.missionsDone, &story[0], &others[0]);
    MissionsBetween(before.missionsFailed, after.missionsFailed, &story[1], &others[1]);
    MissionsBetween(before.missionsGivenUp, after.missionsGivenUp, &story[2], &others[2]);
    const EventKind kinds[] = {EventKind::MissionDone, EventKind::MissionFailed, EventKind::MissionGivenUp};
    Pay pay;

    for (int i = 0; i < 3; ++i) {
        Event event;
        event.kind = kinds[i];
        event.when = inFlight;
        event.exact = true;
        event.count = story[i];
        event.story = true;
        if (story[i] > 0)
            events->push_back(event);
        event.story = false;

        // Which mission it was: the one that was open before; the last one the log has. With several
        // outcomes at once it cannot be told which was which, unless they were all the same.
        int unnamed = others[i];
        if (unnamed > 0 && unnamed == others[0] + others[1] + others[2]) {
            const auto name = [&](const Thing& faction, const Thing& against, double reward) {
                Event known = event;
                known.count = 1;
                known.what = faction;
                known.against = against;
                if (i == 0 && reward > 0.0) {
                    known.credits = std::round(reward);
                    known.money = Money::Exact;
                    pay.known += known.credits;
                }
                pay.all = pay.all && (i != 0 || reward > 0.0);
                events->push_back(std::move(known));
                --unnamed;
            };
            if (before.job.Any())
                name(catalog.FactionById(before.job.offeredBy), catalog.FactionById(before.job.against), before.job.reward);
            const MissionRecord record = LastMission(catalog, after);
            if (unnamed > 0 && !after.job.Any() && (i == 0 ? record.success : record.failure))
                name(record.faction, record.against, record.reward);
        }
        event.count = unnamed;
        if (unnamed > 0)
            events->push_back(event);
        pay.all = pay.all && (i != 0 || (unnamed == 0 && story[0] == 0));
    }

    const bool ended = others[0] + others[1] + others[2] > 0;
    if (after.job.Any() && (ended || !SameJob(before.job, after.job))) {
        Event event;
        event.kind = EventKind::MissionTaken;
        event.exact = true;
        event.what = catalog.FactionById(after.job.offeredBy);
        event.against = catalog.FactionById(after.job.against);
        event.amount = after.job.reward;
        const int base = catalog.BaseIndex(after.job.offeredAt);
        event.place = catalog.At(-1, base);
        if (!flown || (base >= 0 && base == left && !(ended && base == now)))
            event.when = When::AtStart;
        else
            event.when = base >= 0 && base == now ? When::AtEnd : When::Flight;
        events->push_back(std::move(event));
    }
    if (after.storyMission && (!before.storyMission || story[0] + story[1] > 0)) {
        Event event;
        event.kind = EventKind::MissionTaken;
        event.exact = true;
        event.story = true;
        event.when = !flown || (left >= 0 && story[0] + story[1] == 0) ? When::AtStart : now >= 0 ? When::AtEnd : When::Flight;
        events->push_back(std::move(event));
    }
    return pay;
}

// --- trade --------------------------------------------------------------------------------------

// A base the pilot is known to have been at between the two saves.
struct Stop {
    int base = -1;
    When when = When::Flight;
    bool lastResort = false;  // see the rules in the header
};

// One way a thing can have come or gone.
struct Option {
    enum How { Traded, Found, Gone } how = Traded;
    int base = -1;
    When when = When::Flight;
    double unitPrice = 0.0;
    double credits = 0.0;
};

// One thing that came or went, and what can explain it.
struct Deal {
    enum Kind { Sale, Purchase } kind = Sale;
    Thing what;
    Ware ware = Ware::None;
    int count = 0;
    int fitted = 0;          // how many were fitted, or taken off, by it: then it is one event with that
    bool withShip = false;
    bool certain = false;    // that it was found or handed over is in the save
    bool forMission = false;
    bool otherPlace = false; // see Event::otherPlace
    std::vector<Option> options;
    int pick = 0;
    double Credits() const { return options[static_cast<size_t>(pick)].credits; }
};

// The place a thing goes by the rule: where it pays best (or costs least), first at the bases
// that count, then at the last resort. -1 if it can be traded at none.
int BestTrade(const std::vector<Option>& options, const std::vector<Stop>& stops)
{
    for (const bool lastResort : {false, true}) {
        int best = -1;
        for (size_t i = 0; i < options.size(); ++i) {
            if (options[i].how != Option::Traded)
                continue;
            const Option& option = options[i];
            const auto stop = std::find_if(stops.begin(), stops.end(),
                                           [&option](const Stop& s) { return s.base == option.base && s.when == option.when; });
            if (stop == stops.end() || stop->lastResort != lastResort)
                continue;
            if (best < 0 || options[i].credits > options[static_cast<size_t>(best)].credits)  // what is paid is below zero
                best = static_cast<int>(i);
        }
        if (best >= 0)
            return best;
    }
    return -1;
}

// Looks for a choice of options that makes the deals come to `wanted`, one credit up or down:
// what the rules chose, that with one or two of them changed, or everything sold at one base.
bool MakeItAddUp(std::vector<Deal>* deals, double wanted, const std::vector<Stop>& stops)
{
    const auto sum = [&](const std::vector<int>& picks) {
        double total = 0.0;
        for (size_t i = 0; i < deals->size(); ++i)
            total += (*deals)[i].options[static_cast<size_t>(picks[i])].credits;
        return total;
    };
    const auto fits = [&](double total) { return std::fabs(total - wanted) <= 1.0; };
    const auto take = [&](const std::vector<int>& picks) {
        for (size_t i = 0; i < deals->size(); ++i)
            (*deals)[i].pick = picks[i];
        return true;
    };
    std::vector<int> rule;
    for (const Deal& deal : *deals)
        rule.push_back(deal.pick);
    if (fits(sum(rule)))
        return true;

    const auto oneChanged = [&](std::vector<int> picks) {
        for (size_t i = 0; i < picks.size(); ++i) {
            const int kept = picks[i];
            for (picks[i] = 0; static_cast<size_t>(picks[i]) < (*deals)[i].options.size(); ++picks[i])
                if (fits(sum(picks)))
                    return take(picks);
            picks[i] = kept;
        }
        return false;
    };
    if (oneChanged(rule))
        return true;
    for (const Stop& stop : stops) {  // all sold at one base, and at most one thing otherwise
        std::vector<int> picks = rule;
        for (size_t i = 0; i < picks.size(); ++i)
            for (size_t k = 0; k < (*deals)[i].options.size(); ++k)
                if ((*deals)[i].kind == Deal::Sale && (*deals)[i].options[k].how == Option::Traded && (*deals)[i].options[k].base == stop.base)
                    picks[i] = static_cast<int>(k);
        if (picks != rule && (fits(sum(picks)) ? take(picks) : oneChanged(picks)))
            return true;
    }
    for (size_t i = 0; i < rule.size(); ++i) {  // two changed
        std::vector<int> picks = rule;
        for (picks[i] = 0; static_cast<size_t>(picks[i]) < (*deals)[i].options.size(); ++picks[i])
            if (picks[i] != rule[i] && oneChanged(picks))
                return true;
    }
    return false;
}

// How many of each item a snapshot has, fitted and in the hold.
struct Stock {
    int fitted = 0;
    int loose = 0;
    double condition = 1.0;  // of what is loose, on average
    bool looted = false;     // some of what is loose is not new
};
std::map<uint32_t, Stock> StockOf(const Snapshot& save, bool forMission)
{
    std::map<uint32_t, Stock> stock;
    for (const Snapshot::Carried& load : save.hold) {
        if (load.mission != forMission)
            continue;
        Stock& entry = stock[load.item];
        const double loose = static_cast<double>(entry.loose) + load.count;
        entry.condition = (entry.condition * entry.loose + load.condition * load.count) / loose;
        entry.looted = entry.looted || load.condition < 1.0;
        entry.loose = Whole(loose);
    }
    if (!forMission)
        for (const Snapshot::Fitted& fitted : save.fitted)
            ++stock[fitted.item].fitted;
    return stock;
}

// Everything between two snapshots that has to do with goods, equipment, ships and money.
class Trade {
public:
    Trade(const Catalog& catalog, const Snapshot& before, const Snapshot& after, const News& news, bool flown)
        : catalog_(catalog), before_(before), after_(after), flown_(flown), destroyed_(KillsBetween(before, after, nullptr))
    {
        const int left = catalog.Of(before).base, now = catalog.Of(after).base;
        const bool allDone = flown && MadeOnLeaving(before), noneYet = MayBeAsTheyLand(after);
        anyBase_ = MadeNobodyKnowsWhen(before) || MadeNobodyKnowsWhen(after);
        if (left >= 0 && !(allDone && left == now))
            stops_.push_back({left, When::AtStart, allDone});
        for (const int base : news.bases)
            if (base != left && base != now)
                stops_.push_back({base, When::Flight, false});
        if (now >= 0 && flown)
            stops_.push_back({now, When::AtEnd, noneYet});
        // Of several that fit it is the first that is taken.
        std::stable_sort(stops_.begin(), stops_.end(), [](const Stop& a, const Stop& b) { return !a.lastResort && b.lastResort; });
        const Thing ship = catalog.Ship(after.pilot.ship);
        if (ship.index >= 0)
            hold_ = Nth(catalog.index.goods.ships, ship.index).holdSize;
    }

    void AddEvents(const Pay& pay, std::vector<Event>* events)
    {
        double known = pay.known;
        ShipEvents(events, &known);
        GoodsDeals(false);
        GoodsDeals(true);
        const double wanted = after_.pilot.money - before_.pilot.money - known;
        // Where a mission paid nobody knows how much, credits that came out would be chance.
        bool addsUp = !deals_.empty() && pay.all && MakeItAddUp(&deals_, wanted, stops_);
        if (!addsUp && !swapped_.empty() && pay.all) {
            std::vector<Deal> withSwapped = deals_;
            withSwapped.insert(withSwapped.end(), swapped_.begin(), swapped_.end());
            addsUp = MakeItAddUp(&withSwapped, wanted, stops_);
            if (addsUp)
                deals_ = std::move(withSwapped);
        }
        double left = wanted;
        for (const Deal& deal : deals_)
            left -= deal.Credits();
        const bool shipElsewhere = addsUp && (ShipFitsElsewhere(left) || IsLastResort(shipBase_, shipWhen_) || IsAnyonesGuess(shipBase_));
        if (addsUp)
            for (Deal& deal : deals_)
                deal.otherPlace = FitsElsewhere(deal, left, shipElsewhere);
        if (addsUp && left != 0.0) {  // a credit lost in rounding goes to the biggest of them
            const auto biggest = std::max_element(deals_.begin(), deals_.end(),
                                                  [](const Deal& a, const Deal& b) { return std::fabs(a.Credits()) < std::fabs(b.Credits()); });
            if (biggest->Credits() != 0.0) {
                biggest->options[static_cast<size_t>(biggest->pick)].credits += left;
                left = 0.0;
            }
        }
        if (addsUp)
            for (Event& event : *events)
                if (event.kind == EventKind::ShipChanged && event.money == Money::Estimated) {
                    event.money = Money::AddsUp;
                    event.otherPlace = shipElsewhere;
                }
        for (const Deal& deal : deals_)
            DealEvents(deal, addsUp ? Money::AddsUp : Money::Estimated, events);
        for (const Event& event : moved_)
            events->push_back(event);
        if (left != 0.0) {
            Event event;
            event.kind = EventKind::OtherMoney;
            event.exact = true;
            event.credits = left;
            events->push_back(event);
        }
    }

private:
    When InFlight() const { return flown_ ? When::Flight : When::AtStart; }
    // Where something was fitted or taken off that needed no dealer.
    When AtBase(bool afterFlight) const
    {
        if (!flown_ || (!afterFlight && catalog_.Of(before_).base >= 0 && !MadeOnLeaving(before_)))
            return When::AtStart;
        return catalog_.Of(after_).base >= 0 && !MayBeAsTheyLand(after_) ? When::AtEnd : When::Flight;
    }
    // Beside a save of which nobody knows when it was made, credits that come out prove nothing: which of the bases was still to come,
    // or done with, is not known.
    bool IsAnyonesGuess(int base) const
    {
        return anyBase_ && base >= 0 && std::any_of(stops_.begin(), stops_.end(), [base](const Stop& stop) { return stop.base != base; });
    }
    bool IsLastResort(int base, When when) const
    {
        return std::any_of(stops_.begin(), stops_.end(), [&](const Stop& stop) { return stop.base == base && stop.when == when && stop.lastResort; });
    }

    void ShipEvents(std::vector<Event>* events, double* known)
    {
        shipChanged_ = before_.pilot.ship != after_.pilot.ship && before_.pilot.ship != 0 && after_.pilot.ship != 0;
        if (!shipChanged_)
            return;
        Event event;
        event.kind = EventKind::ShipChanged;
        event.when = InFlight();
        event.exact = true;
        event.what = catalog_.Ship(after_.pilot.ship);
        event.old = catalog_.Ship(before_.pilot.ship);
        for (const bool lastResort : {false, true})
            for (const Stop& stop : stops_)
                if (shipBase_ < 0 && stop.lastResort == lastResort && catalog_.SellsShip(stop.base, event.what.index)) {
                    shipBase_ = stop.base;
                    event.when = stop.when;
                }
        if (shipBase_ >= 0) {
            event.place = catalog_.At(-1, shipBase_);
            event.unitPrice = catalog_.index.PriceAt(shipBase_, catalog_.HullOf(event.what.index));
            event.credits = std::floor(kUsedShipRate * catalog_.index.PriceAt(-1, catalog_.HullOf(event.old.index))) - event.unitPrice;
            event.money = Money::Estimated;
            *known += event.credits;
        }
        shipWhen_ = event.when;
        events->push_back(std::move(event));
    }

    // With `left` credits not accounted for (one at the most): whether that is still so with the ship bought at another base.
    bool ShipFitsElsewhere(double left) const
    {
        if (shipBase_ < 0)
            return false;
        const Thing ship = catalog_.Ship(after_.pilot.ship);
        const double price = catalog_.index.PriceAt(shipBase_, catalog_.HullOf(ship.index));
        return std::any_of(stops_.begin(), stops_.end(), [&](const Stop& stop) {
            return stop.base != shipBase_ && catalog_.SellsShip(stop.base, ship.index) &&
                   std::fabs(left - price + catalog_.index.PriceAt(stop.base, catalog_.HullOf(ship.index))) <= 1.0;
        });
    }
    // The same for a deal. What went with the ship, or came with it, was wherever the ship was.
    bool FitsElsewhere(const Deal& deal, double left, bool shipElsewhere) const
    {
        const Option& taken = deal.options[static_cast<size_t>(deal.pick)];
        if (taken.how != Option::Traded)
            return false;
        if ((deal.withShip && shipElsewhere && taken.base == shipBase_) || IsLastResort(taken.base, taken.when) || IsAnyonesGuess(taken.base))
            return true;
        return std::any_of(deal.options.begin(), deal.options.end(), [&](const Option& other) {
            return other.how == Option::Traded && other.base != taken.base && std::fabs(left + taken.credits - other.credits) <= 1.0;
        });
    }

    void AddTrades(Deal* deal, double condition)
    {
        const int good = deal->what.index;
        if (good < 0)
            return;
        for (const Stop& stop : stops_) {
            const MarketGood* line = catalog_.index.Offer(stop.base, good);
            const bool gear = deal->ware == Ware::Equipment;
            const bool withShip = deal->withShip && stop.base == shipBase_ && stop.when == shipWhen_;
            if (deal->kind == Deal::Purchase && !(line != nullptr && line->sells) &&
                !(withShip && catalog_.ComesWithShip(shipBase_, catalog_.Ship(after_.pilot.ship).index, good) > 0))
                continue;
            // Whoever sells the ship takes all that is left on the old one; what is built into it went nowhere else.
            // Equipment dealers take any other equipment; of commodities a base takes what it lists.
            const bool dealer = deal->ware != Ware::Commodity && catalog_.HasEquipmentDealer(stop.base);
            const bool shipOnly = deal->withShip && BuiltIn(*deal);
            if (deal->kind == Deal::Sale && !withShip && (shipOnly || (line == nullptr && !dealer)))
                continue;
            Option option;
            option.base = stop.base;
            option.when = stop.when;
            option.unitPrice = catalog_.index.PriceAt(stop.base, good);
            // Prices are whole. Used equipment goes piece by piece, and there the game rounds.
            option.credits = deal->kind == Deal::Purchase ? -option.unitPrice : gear ? std::round(option.unitPrice * kUsedEquipmentRate * condition) : option.unitPrice;
            option.credits *= deal->count;
            deal->options.push_back(option);
        }
    }

    // What is built into a ship goes with it.
    bool BuiltIn(const Deal& deal) const
    {
        const int item = catalog_.index.goods.FindEquipment(deal.what.nickname);
        if (item >= 0)
            for (const char* kind : {"Engine", "Power", "Scanner", "Tractor", "CargoPod"})
                if (EqualsNoCase(Nth(catalog_.index.goods.equipment, item).kind, kind))
                    return true;
        return false;
    }

    // Where a thing was traded by the rule: with the ship, if it can have been.
    int ByRule(const Deal& deal) const
    {
        for (size_t i = 0; deal.withShip && i < deal.options.size(); ++i)
            if (deal.options[i].base == shipBase_ && deal.options[i].when == shipWhen_)
                return static_cast<int>(i);
        return BestTrade(deal.options, stops_);
    }

    void AddOther(Deal* deal, Option::How how) const
    {
        Option option;
        option.how = how;
        option.when = InFlight();
        deal->options.push_back(option);
    }

    // Whether wrecks can have given this many.
    bool WrecksGive(const Deal& deal) const
    {
        if (destroyed_ <= 0)
            return false;
        if (deal.ware == Ware::Supplies) {
            const int item = catalog_.index.goods.FindEquipment(deal.what.nickname);
            const std::string kind = item >= 0 ? Nth(catalog_.index.goods.equipment, item).kind : std::string();
            const bool kit = EqualsNoCase(kind, "RepairKit") || EqualsNoCase(kind, "ShieldBattery");
            return deal.count <= std::min(10LL, kit ? (destroyed_ + 1LL) / 2 : destroyed_ * 2LL);
        }
        const double volume = deal.what.index >= 0 ? Nth(catalog_.index.goodVolumes, deal.what.index) : 0.0;
        return deal.count * volume < hold_ / 4.0;
    }

    void Came(Deal deal, bool looted)
    {
        deal.kind = Deal::Purchase;
        if (!deal.forMission)
            AddTrades(&deal, 1.0);
        const int best = ByRule(deal);
        if (best >= 0 && !looted && (destroyed_ <= 0 || deal.withShip)) {
            deal.pick = best;  // nothing else can explain it
        } else {
            const bool found = best < 0 || looted || (deal.ware != Ware::Equipment && WrecksGive(deal));
            deal.pick = found ? static_cast<int>(deal.options.size()) : best;
            AddOther(&deal, Option::Found);
        }
        deal.certain = looted || deal.forMission;
        deals_.push_back(std::move(deal));
    }

    void Went(Deal deal, double condition)
    {
        deal.kind = Deal::Sale;
        if (!deal.forMission)
            AddTrades(&deal, condition);
        const bool usedUp = deal.ware == Ware::Supplies && flown_;
        const int best = usedUp ? -1 : ByRule(deal);
        deal.pick = best >= 0 ? best : static_cast<int>(deal.options.size());
        // What is built into a ship stays with whoever took it in, and they pay for it: it is not just gone.
        if (best < 0 || !deal.withShip || !BuiltIn(deal))
            AddOther(&deal, Option::Gone);
        deal.certain = deal.forMission;
        deals_.push_back(std::move(deal));
    }

    // The new ship has the same of it as the old one had, and it is none that stays with a ship: either the old one was
    // sold and the new one paid, or the old one was taken across and there was nothing to pay. Only the credits tell.
    void Swapped(Deal deal)
    {
        for (const Deal::Kind kind : {Deal::Purchase, Deal::Sale}) {
            deal.kind = kind;
            deal.options.clear();
            AddTrades(&deal, 1.0);
            const int best = ByRule(deal);
            if (best < 0)
                return;
            deal.options = {deal.options[static_cast<size_t>(best)]};
            swapped_.push_back(deal);
        }
    }

    void GoodsDeals(bool forMission)
    {
        const std::map<uint32_t, Stock> had = StockOf(before_, forMission), has = StockOf(after_, forMission);
        std::set<uint32_t> items;
        for (const auto& [item, stock] : had)
            items.insert(item);
        for (const auto& [item, stock] : has)
            items.insert(item);
        for (const uint32_t item : items) {
            const auto old = had.find(item), now = has.find(item);
            const Stock a = old != had.end() ? old->second : Stock();
            Stock b = now != has.end() ? now->second : Stock();
            Deal deal;
            deal.what = catalog_.Good(item);
            deal.ware = catalog_.WareOf(item);
            deal.forMission = forMission;
            // A new ship comes with its own scanner, tractor beam and shield generator, paid in full if the pilot keeps
            // them, also where the old one had the same.
            const int own = shipChanged_ ? catalog_.ComesWithShip(shipBase_, catalog_.Ship(after_.pilot.ship).index, deal.what.index) : 0;
            if (const int same = std::min({a.fitted, b.fitted, own}); same > 0) {
                const int kept = std::clamp(b.loose - a.loose, 0, same);  // of the old ones, or the new
                const bool builtIn = BuiltIn(deal);
                Deal part = deal;
                part.withShip = true;
                part.count = part.fitted = builtIn ? same : kept;
                if (part.count > 0)
                    Came(part, false);
                part.count = part.fitted = same - kept;
                if (part.count > 0 && builtIn)
                    Went(part, 1.0);
                else if (part.count > 0)
                    Swapped(part);
                b.loose -= kept;
            }
            const int fitted = b.fitted - a.fitted;
            int change = fitted + b.loose - a.loose;
            // Lights and engine trails change with the ship and are not for sale: no news.
            if (fitted != 0 && deal.what.index >= 0) {
                const int traded = fitted > 0 ? std::clamp(change, 0, fitted) : -std::clamp(-change, 0, -fitted);
                const int moved = fitted - traded;
                Deal part = deal;
                part.count = part.fitted = std::abs(traded);
                part.withShip = shipChanged_;
                if (traded > 0)
                    Came(part, false);
                if (traded < 0)
                    Went(part, 1.0);
                if (moved != 0) {
                    Event event;
                    event.kind = moved > 0 ? EventKind::Fitted : EventKind::Removed;
                    event.when = shipChanged_ && shipBase_ >= 0 ? shipWhen_ : AtBase(false);
                    event.exact = true;
                    event.what = deal.what;
                    event.ware = deal.ware;
                    event.count = std::abs(moved);
                    event.withShip = shipChanged_;
                    moved_.push_back(std::move(event));
                }
                change -= traded;
            } else if (fitted != 0) {
                change -= fitted;
            }
            deal.count = std::abs(change);
            if (change > 0)
                Came(deal, b.looted && !a.looted);
            if (change < 0)
                Went(deal, a.condition);
        }
    }

    void DealEvents(const Deal& deal, Money money, std::vector<Event>* events)
    {
        const Option& option = deal.options[static_cast<size_t>(deal.pick)];
        const bool traded = option.how == Option::Traded;
        Event event;
        event.when = option.when;
        event.exact = deal.certain;
        event.what = deal.what;
        event.ware = deal.ware;
        event.count = deal.count;
        event.forMission = deal.forMission;
        event.unitPrice = option.unitPrice;
        event.credits = option.credits;
        event.money = traded ? money : Money::None;
        event.otherPlace = deal.otherPlace;
        if (option.base >= 0)
            event.place = catalog_.At(-1, option.base);
        if (option.how == Option::Found)
            event.kind = EventKind::PickedUp;
        else if (option.how == Option::Gone)
            event.kind = deal.ware == Ware::Supplies ? EventKind::Used : EventKind::Lost;
        else
            event.kind = deal.kind == Deal::Sale ? EventKind::Sold : EventKind::Bought;
        if (deal.fitted == 0) {
            events->push_back(std::move(event));
            return;
        }
        // Fitted or taken off as well: one event if it was traded, two if it was found or lost.
        Event fitted = event;
        fitted.kind = deal.kind == Deal::Sale ? EventKind::Removed : EventKind::Fitted;
        fitted.exact = true;
        fitted.withShip = deal.withShip;
        fitted.traded = traded ? deal.count : 0;
        if (!traded) {
            fitted.when = deal.withShip && shipBase_ >= 0 ? shipWhen_ : AtBase(deal.kind == Deal::Purchase);
            if (!deal.withShip || shipBase_ >= 0)  // else the story gave the ship, and what is on it
                events->push_back(std::move(event));
        }
        events->push_back(std::move(fitted));
    }

    const Catalog& catalog_;
    const Snapshot& before_;
    const Snapshot& after_;
    const bool flown_;
    const int destroyed_;
    int hold_ = 0;
    std::vector<Stop> stops_;
    std::vector<Deal> deals_;
    std::vector<Deal> swapped_;  // what may have happened besides: see Swapped
    std::vector<Event> moved_;  // fitted from the hold, or taken off and kept
    bool shipChanged_ = false;
    bool anyBase_ = false;  // one of the saves is of no known kind (see IsAnyonesGuess)
    int shipBase_ = -1;
    When shipWhen_ = When::Flight;
};

// --- the rest -----------------------------------------------------------------------------------

Crossing Crossed(double before, double after)
{
    const Attitude old = AttitudeAt(before), now = AttitudeAt(after);
    if (old == now)
        return Crossing::None;
    if (now == Attitude::Hostile)
        return Crossing::BecameHostile;
    if (now == Attitude::Friendly)
        return Crossing::BecameFriendly;
    return old == Attitude::Hostile ? Crossing::NoLongerHostile : Crossing::NoLongerFriendly;
}

void AddStandings(const Catalog& catalog, const Snapshot& before, const Snapshot& after, std::vector<Event>* events)
{
    std::unordered_map<std::string, double> old;
    for (const Pilot::Standing& standing : before.pilot.standing)
        old[ToLower(standing.faction)] = standing.value;
    std::vector<Event> found;
    std::set<std::string> done;
    for (const Pilot::Standing& standing : after.pilot.standing) {
        const std::string key = ToLower(standing.faction);
        const auto was = old.find(key);
        const double first = was != old.end() ? was->second : 0.0;
        const Crossing crossing = Crossed(first, standing.value);
        // The numbers are kept with few places, so the least change that counts is not hit exactly.
        if (!done.insert(key).second || (crossing == Crossing::None && std::fabs(standing.value - first) < kSmallestStandingChange - 1e-7))
            continue;
        Event event;
        event.kind = EventKind::StandingChanged;
        event.exact = true;
        event.what = catalog.Faction(standing.faction);
        event.before = first;
        event.after = standing.value;
        event.crossing = crossing;
        found.push_back(std::move(event));
    }
    std::sort(found.begin(), found.end(), [](const Event& a, const Event& b) {
        const auto key = [](const Event& e) { return std::make_tuple(e.crossing == Crossing::None, -std::fabs(e.after - e.before)); };
        return key(a) != key(b) ? key(a) < key(b) : LessNoCase(a.what.name, b.what.name);
    });
    events->insert(events->end(), found.begin(), found.end());
}

void AddLevel(const Snapshot& before, const Snapshot& after, std::vector<Event>* events)
{
    if (before.pilot.rank == after.pilot.rank)
        return;
    Event event;
    event.kind = EventKind::LevelChanged;
    event.exact = true;
    event.numberBefore = before.pilot.rank;
    event.number = after.pilot.rank;
    events->push_back(std::move(event));
}

// How whole the worst part of the ship is. What a save does not list is whole.
double WorstPart(const Snapshot& save)
{
    double worst = save.hull >= 0.0 ? save.hull : 1.0;
    for (const Snapshot::Part& part : save.parts)
        worst = std::min(worst, part.condition);
    return worst;
}

// Where an event stands among those of its time: what is done before leaving comes before the
// leaving, and what is done after landing comes after the landing.
int Rank(const Event& event)
{
    const int natural = static_cast<int>(event.kind) + 10;
    if (event.kind == EventKind::Left)
        return 1000;
    if (event.kind == EventKind::Landed)
        return event.when == When::AtEnd ? 0 : 1000;
    if (event.when != When::Flight)
        return natural;
    switch (event.kind) {
    case EventKind::Travelled: return 1;
    case EventKind::FoundSystem: return 2;
    case EventKind::FoundBase: return 3;
    case EventKind::UsedHole: return 4;
    case EventKind::FoundHole: return 5;
    case EventKind::Charted: return 6;
    default: return natural;
    }
}

void PutInOrder(std::vector<Event>* events)
{
    std::stable_sort(events->begin(), events->end(), [](const Event& a, const Event& b) {
        const auto key = [](const Event& e) { return std::make_tuple(static_cast<int>(e.when), Rank(e)); };
        if (key(a) != key(b))
            return key(a) < key(b);
        // Of the same sort: what moved the most credits, then most of it, then by name.
        const bool goods = a.kind == EventKind::Sold || a.kind == EventKind::Bought || a.kind == EventKind::PickedUp || a.kind == EventKind::Used ||
                           a.kind == EventKind::Lost || a.kind == EventKind::Fitted || a.kind == EventKind::Removed || a.kind == EventKind::Destroyed;
        if (a.kind != b.kind || !goods)
            return false;
        if (std::fabs(a.credits) != std::fabs(b.credits))
            return std::fabs(a.credits) > std::fabs(b.credits);
        if (a.kind == EventKind::Destroyed && a.count != b.count)
            return a.count > b.count;
        return LessNoCase(a.what.name, b.what.name);
    });
}

}  // namespace

std::vector<Hop> WayFlown(const Catalog& catalog, const Snapshot& before, const Snapshot& after, bool* supported)
{
    bool ignored = false;
    return FindWay(catalog, before, after, WhatIsNew(catalog, before, after), supported != nullptr ? supported : &ignored);
}

std::vector<Event> EventsBetween(const Catalog& catalog, const Snapshot& before, const Snapshot& after)
{
    std::vector<Event> events;
    const News news = WhatIsNew(catalog, before, after);
    std::vector<Snapshot::Tally> destroyed;
    const int kills = KillsBetween(before, after, &destroyed);
    const Place from = catalog.Of(before), to = catalog.Of(after);
    const bool docked = !before.pilot.base.empty(), landed = !after.pilot.base.empty();
    int finished[4] = {};
    MissionsBetween(before.missionsDone, after.missionsDone, &finished[0], &finished[1]);
    MissionsBetween(before.missionsFailed, after.missionsFailed, &finished[2], &finished[3]);
    // Whether the pilot was in space in between. Leaving and coming back to the same base with
    // nothing seen, fought or finished leaves no trace and reads as having stayed.
    const bool flown = !docked || !landed || !EqualsNoCase(before.pilot.base, after.pilot.base) || kills > 0 || !news.systems.empty() ||
                       !news.bases.empty() || !news.holes.empty() || !news.seenHoles.empty() || news.charted > 0 ||
                       finished[0] + finished[1] + finished[2] + finished[3] > 0;
    const When inFlight = flown ? When::Flight : When::AtStart;
    const auto add = [&events](EventKind kind, When when) -> Event& {
        events.emplace_back();
        events.back().kind = kind;
        events.back().when = when;
        events.back().exact = true;
        return events.back();
    };

    const Pay pay = AddMissions(catalog, before, after, flown, &events);
    Trade(catalog, before, after, news, flown).AddEvents(pay, &events);

    if (flown && docked)
        add(EventKind::Left, When::AtStart).place = from;
    if (flown && landed)
        add(EventKind::Landed, When::AtEnd).place = to;

    bool supported = true;
    std::vector<Hop> way = FindWay(catalog, before, after, news, &supported);
    std::vector<int> passed;  // systems, in the order they were come to
    for (const Hop& hop : way)
        passed.push_back(hop.to);
    std::vector<int> found(news.systems.begin(), news.systems.end());
    std::stable_sort(found.begin(), found.end(), [&passed](int a, int b) {
        return std::find(passed.begin(), passed.end(), a) < std::find(passed.begin(), passed.end(), b);
    });
    for (const int system : found)
        add(EventKind::FoundSystem, inFlight).place = catalog.At(system, -1);
    for (const int base : news.bases)
        add(EventKind::FoundBase, inFlight).place = catalog.At(-1, base);
    const std::vector<Jump>& jumps = catalog.index.universe.jumps;
    for (const Pair& hole : news.holes) {
        // As it was flown, if that is known; else from the side the save names.
        const auto flownBy = std::find_if(way.begin(), way.end(), [&](const Hop& hop) {
            return PairOf(Nth(jumps, hop.jump)) == hole && hop.kind != JumpKind::Gate;
        });
        int jump = flownBy != way.end() ? flownBy->jump : -1;
        for (size_t i = 0; i < jumps.size() && jump < 0; ++i)
            if (PairOf(jumps[i]) == hole && after.visited.holes.count(catalog.JumpId(static_cast<int>(i))) != 0)
                jump = static_cast<int>(i);
        Hop hop = catalog.MakeHop(jump);
        hop.fresh = true;
        Event& event = add(EventKind::UsedHole, inFlight);
        event.place = catalog.At(hop.from, -1);
        event.way.push_back(std::move(hop));
    }
    for (const int jump : news.seenHoles) {
        Hop hop = catalog.MakeHop(jump);
        hop.fresh = true;
        Event& event = add(EventKind::FoundHole, inFlight);
        event.place = catalog.At(hop.from, -1);
        event.way.push_back(std::move(hop));
    }
    if (news.charted > 0)
        add(EventKind::Charted, inFlight).count = news.charted;
    if (!way.empty()) {
        Event& event = add(EventKind::Travelled, inFlight);
        event.exact = false;
        event.count = static_cast<int>(way.size());
        event.supported = supported;
        event.way = std::move(way);
    }

    for (const Snapshot::Tally& tally : destroyed) {
        Event& event = add(EventKind::Destroyed, inFlight);
        event.what = catalog.Ship(tally.what);
        event.count = tally.count;
    }
    const bool sameShip = before.pilot.ship == after.pilot.ship;
    const double worstBefore = sameShip ? WorstPart(before) : 1.0, worstNow = WorstPart(after);
    if (worstBefore != worstNow) {
        const bool worse = worstNow < worstBefore;
        Event& event = add(worse ? EventKind::Damaged : EventKind::Repaired,
                           worse || !flown                     ? inFlight
                           : docked && !MadeOnLeaving(before)  ? When::AtStart
                           : landed && !MayBeAsTheyLand(after) ? When::AtEnd
                                                               : When::Flight);
        event.count = static_cast<int>(worse ? after.parts.size() : before.parts.size());
        event.before = worstBefore;
        event.after = worstNow;
    }

    const bool title = IsStoryTitle(after) && after.pilot.description != before.pilot.description;
    if (title || (after.pilot.missionNum >= 0 && before.pilot.missionNum >= 0 && after.pilot.missionNum != before.pilot.missionNum)) {
        Event& event = add(EventKind::StoryReached, inFlight);
        event.numberBefore = before.pilot.missionNum;
        event.number = after.pilot.missionNum;
        event.textId = title ? after.pilot.description : 0;
        event.text = catalog.Text(event.textId);
    }
    std::set<uint32_t> pages;
    for (const LogText& line : after.log)
        if (IsDiary(line.id))
            pages.insert(line.id);
    for (const LogText& line : before.log)
        pages.erase(line.id);
    for (const uint32_t page : pages) {
        Event& event = add(EventKind::StoryNote, inFlight);
        event.textId = page;
        event.text = catalog.Text(page);
    }

    AddLevel(before, after, &events);
    AddStandings(catalog, before, after, &events);
    PutInOrder(&events);
    return events;
}

std::vector<Stretch> StretchesOf(const Catalog& catalog, const std::vector<Snapshot>& snapshots, const std::vector<int>& line)
{
    std::vector<Stretch> stretches;
    for (size_t i = 0; i < line.size(); ++i) {
        Stretch stretch;
        stretch.after = line[i];
        const Snapshot& now = Nth(snapshots, line[i]);
        if (i == 0) {
            Event event;
            event.kind = EventKind::Began;
            event.when = When::AtStart;
            event.exact = true;
            event.credits = now.pilot.money;
            event.money = Money::Exact;
            event.place = catalog.Of(now);
            stretch.events.push_back(std::move(event));
        } else {
            stretch.before = line[i - 1];
            stretch.events = EventsBetween(catalog, Nth(snapshots, stretch.before), now);
        }
        stretches.push_back(std::move(stretch));
    }
    return stretches;
}

namespace {

// Whether the two are the same thing done again, and can be told as one.
bool SameThing(const Event& a, const Event& b)
{
    if (a.kind != b.kind)
        return false;
    switch (a.kind) {
    case EventKind::Travelled:
    case EventKind::Charted:
    case EventKind::OtherMoney:
        return true;
    case EventKind::Repaired:
    case EventKind::Sold:
    case EventKind::Removed:
    case EventKind::Fitted:
    case EventKind::Bought:
    case EventKind::Destroyed:
    case EventKind::Damaged:
    case EventKind::PickedUp:
    case EventKind::Used:
    case EventKind::Lost:
    case EventKind::MissionDone:
    case EventKind::MissionFailed:
    case EventKind::MissionGivenUp:
        return a.when == b.when && a.what.id == b.what.id && a.against.id == b.against.id && a.place.base == b.place.base && a.story == b.story &&
               a.withShip == b.withShip && a.forMission == b.forMission && a.PlaceIsKnown() == b.PlaceIsKnown();
    default:
        return false;
    }
}

void PutTogether(Event* sum, const Event& more)
{
    sum->count += more.count;
    sum->traded += more.traded;
    sum->credits += more.credits;
    sum->after = more.after;
    sum->exact = sum->exact && more.exact;
    sum->supported = sum->supported && more.supported;
    sum->way.insert(sum->way.end(), more.way.begin(), more.way.end());
    if (sum->money == Money::None || (more.money != Money::None && more.money < sum->money))
        sum->money = more.money;  // as well as the least well known part of it
    sum->otherPlace = sum->otherPlace || more.otherPlace;
    if (sum->unitPrice == 0.0)
        sum->unitPrice = more.unitPrice;
    if (sum->kind == EventKind::Damaged || sum->kind == EventKind::Repaired)
        sum->count = std::max(sum->count - more.count, more.count);  // parts, not times
}

// The events of a flight's stretches as one list.
std::vector<Event> Gather(const Catalog& catalog, const Snapshot& first, const Snapshot& last, const std::vector<const Stretch*>& stretches)
{
    std::vector<Event> events;
    for (const Stretch* stretch : stretches) {
        for (const Event& event : stretch->events) {
            if (event.kind == EventKind::StandingChanged || event.kind == EventKind::LevelChanged)
                continue;  // these are taken over the whole flight
            const auto same = std::find_if(events.begin(), events.end(), [&event](const Event& other) { return SameThing(other, event); });
            if (same != events.end())
                PutTogether(&*same, event);
            else
                events.push_back(event);
        }
    }
    // A hole that was first seen and then flown through has the one event.
    const std::vector<Jump>& jumps = catalog.index.universe.jumps;
    const auto isUsedLater = [&](const Event& seen) {
        return seen.kind == EventKind::FoundHole && std::any_of(events.begin(), events.end(), [&](const Event& other) {
                   return other.kind == EventKind::UsedHole && PairOf(Nth(jumps, other.way[0].jump)) == PairOf(Nth(jumps, seen.way[0].jump));
               });
    };
    std::vector<Event> kept;
    for (const Event& event : events)
        if (!isUsedLater(event) && !(event.kind == EventKind::OtherMoney && event.credits == 0.0))
            kept.push_back(event);
    if (&first != &last) {
        AddLevel(first, last, &kept);
        AddStandings(catalog, first, last, &kept);
    }
    PutInOrder(&kept);
    return kept;
}

// How many of the thing the pilot sold again at that base before leaving it, by the stretches that follow the one it was bought in.
int SoldBack(const Event& bought, int base, const std::vector<Snapshot>& snapshots, const std::vector<Stretch>& stretches, size_t next)
{
    int count = 0;
    for (bool left = false; next < stretches.size() && !left; ++next) {
        const Stretch& stretch = stretches[next];
        // To land they have to have left, also where nothing else shows it.
        left = MadeOnLanding(Nth(snapshots, stretch.after)) ||
               std::any_of(stretch.events.begin(), stretch.events.end(), [](const Event& event) { return event.kind == EventKind::Left || event.kind == EventKind::Landed; });
        if (left && MadeOnLeaving(Nth(snapshots, stretch.before)))
            break;  // nothing was sold there any more: if a sale is told there, it is because the credits come out with it as well
        for (const Event& event : stretch.events) {
            if (event.when != When::AtStart || event.place.base != base)
                continue;
            if ((event.kind == EventKind::Sold || event.kind == EventKind::Removed) && event.what.id == bought.what.id && event.credits > 0.0)
                count += event.kind == EventKind::Sold ? event.count : event.traded;
            if (event.kind == EventKind::ShipChanged && bought.kind == EventKind::ShipChanged && event.old.id == bought.what.id)
                ++count;
        }
    }
    return count;
}

}  // namespace

void FindBoughtToGoOn(const Catalog& catalog, const Snapshot& before, const Snapshot& after, const Stretch& stretch, const std::vector<Snapshot>& snapshots,
                      const std::vector<Stretch>& stretches, size_t next, Flight* flight)
{
    flight->boughtToGoOn = 0.0;
    flight->onwardIsKnown = true;
    flight->onwardTradedIn = false;
    const int base = flight->to.base;
    if (base < 0 || MayBeAsTheyLand(after))
        return;  // by the save nothing was bought there yet
    // Where else it can have been bought, and then for this very flight: before leaving (the same base counts too), or on the way.
    std::vector<int> others;
    if (const int left = catalog.Of(before).base; left >= 0 && !MadeOnLeaving(before))
        others.push_back(left);
    for (const Event& event : stretch.events)
        if (event.kind == EventKind::FoundBase && event.place.base != base)
            others.push_back(event.place.base);
    const int ship = catalog.Ship(after.pilot.ship).index;
    const auto mayBeElsewhere = [&](const Event& event) {
        return !event.PlaceIsKnown() && std::any_of(others.begin(), others.end(), [&](int other) {
            if (event.kind == EventKind::ShipChanged || event.withShip)
                return catalog.SellsShip(other, ship);
            const MarketGood* const line = catalog.index.Offer(other, event.what.index);
            return line != nullptr && line->sells;
        });
    };
    // What went into the hold, and what was done to the ship: there the old things go against the price of the new.
    struct Part {
        double credits = 0.0;
        bool known = true, tradedIn = false;
    } load, refit;
    for (const Event& event : stretch.events) {
        if (event.when != When::AtEnd || event.place.base != base || event.credits == 0.0)
            continue;
        const bool changed = event.kind == EventKind::ShipChanged, removed = event.kind == EventKind::Removed;
        if (!changed && !removed && event.kind != EventKind::Bought && event.kind != EventKind::Fitted)
            continue;
        if (removed ? event.withShip && mayBeElsewhere(event) : mayBeElsewhere(event))
            continue;
        const int count = std::max(event.count, 1), kept = removed ? count : count - std::min(count, SoldBack(event, base, snapshots, stretches, next));
        if (kept == 0)
            continue;
        Part& part = event.kind == EventKind::Bought && event.ware != Ware::Equipment ? load : refit;
        part.credits += std::round(event.credits * kept / count);
        part.known = part.known && event.PlaceIsKnown();
        part.tradedIn = part.tradedIn || changed || removed;
    }
    for (const Part& part : {load, refit}) {
        if (part.credits >= 0.0)
            continue;  // nothing, or the old things fetched more than the new ones cost
        flight->boughtToGoOn += part.credits;
        flight->onwardIsKnown = flight->onwardIsKnown && part.known;
        flight->onwardTradedIn = flight->onwardTradedIn || part.tradedIn;
    }
}

std::vector<Flight> FlightsOf(const Catalog& catalog, const std::vector<Snapshot>& snapshots, const std::vector<Stretch>& stretches)
{
    std::vector<Flight> flights;
    std::vector<const Stretch*> open;
    const auto close = [&](Flight::State state) {
        Flight flight;
        flight.state = state;
        flight.first = open.front()->before >= 0 ? open.front()->before : open.front()->after;
        flight.last = open.back()->after;
        const Snapshot& first = Nth(snapshots, flight.first);
        const Snapshot& last = Nth(snapshots, flight.last);
        flight.from = catalog.Of(first);
        flight.to = catalog.Of(last);
        flight.seconds = last.pilot.secondsPlayed - first.pilot.secondsPlayed;
        flight.began = first.savedAt;
        flight.ended = last.savedAt;
        flight.credits = last.pilot.money - first.pilot.money;
        flight.events = Gather(catalog, first, last, open);
        for (const Event& event : flight.events) {
            if (event.kind == EventKind::Travelled)
                flight.jumps += event.count;
            if (event.kind == EventKind::Destroyed)
                flight.destroyed += event.count;
            if (event.kind == EventKind::MissionDone)
                flight.missions += event.count;
            if (event.kind == EventKind::FoundBase && !(state == Flight::State::Landed && event.place.base == flight.to.base))
                flight.stops.push_back(event.place);
        }
        for (const auto& [item, stock] : StockOf(last, false)) {
            if (catalog.WareOf(item) != Ware::Commodity || stock.loose <= 0)
                continue;
            Flight::Load load;
            load.good = catalog.Good(item);
            load.count = stock.loose;
            flight.cargo.push_back(std::move(load));
        }
        std::sort(flight.cargo.begin(), flight.cargo.end(), [](const Flight::Load& a, const Flight::Load& b) {
            return a.count != b.count ? a.count > b.count : LessNoCase(a.good.name, b.good.name);
        });
        flights.push_back(std::move(flight));
        open.clear();
    };
    bool away = false;  // the open flight has left its base
    for (size_t i = 0; i < stretches.size(); ++i) {
        const Stretch& stretch = stretches[i];
        if (open.empty())
            away = false;
        open.push_back(&stretch);
        bool landed = false;
        for (const Event& event : stretch.events) {
            landed = landed || event.kind == EventKind::Landed;
            away = away || event.kind == EventKind::Left;
        }
        away = away || Nth(snapshots, stretch.after).pilot.base.empty();
        if (landed) {
            close(Flight::State::Landed);
            if (stretch.before >= 0)
                FindBoughtToGoOn(catalog, Nth(snapshots, stretch.before), Nth(snapshots, stretch.after), stretch, snapshots, stretches, i + 1, &flights.back());
        }
    }
    if (!open.empty())
        close(away ? Flight::State::InSpace : Flight::State::OnBase);
    return flights;
}

}  // namespace fl
