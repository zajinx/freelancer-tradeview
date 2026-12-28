#include "smuggle.h"

#include <algorithm>
#include <array>
#include <cmath>
#include <limits>
#include <memory>
#include <optional>

#include "doubles.h"
#include "ini_reader.h"
#include "reprules.h"

namespace fl {
namespace {

constexpr double kNoWay = std::numeric_limits<double>::infinity();
// Flying past the trade lanes has to spare this much of a patrol to be worth the time, and so has each
// turn at another place of the system.
constexpr double kWorthLeavingTheLane = 0.1;
constexpr double kWorthATurn = 0.1;

// Settles which of two flights is taken when they are watched alike: the faster one. Too small
// to weigh against a patrol.
double Hurry(double openMetres, double laneMetres)
{
    return (openMetres / kCruiseMetresPerSecond + laneMetres / kLaneMetresPerSecond) * 1e-7;
}

// The same connections the route finder uses (Neighbours in universe.cpp).
bool Usable(const Universe& universe, const JumpFilter& filter, size_t i)
{
    const Jump& jump = universe.jumps[i];
    if (filter.gatesOnly && jump.kind != JumpKind::Gate)
        return false;
    const bool ownList = filter.closed != nullptr && filter.closed->size() == universe.jumps.size();
    if (filter.avoidLocked && (ownList ? (*filter.closed)[i] != 0 : jump.locked))
        return false;
    return filter.known == nullptr || filter.known->Jump(static_cast<int>(i));
}

int At(const std::vector<int>& list, int i)
{
    return i >= 0 && static_cast<size_t>(i) < list.size() ? list[static_cast<size_t>(i)] : -1;
}

int SystemOf(const Universe& universe, int base)
{
    return base >= 0 && static_cast<size_t>(base) < universe.bases.size() ? universe.bases[static_cast<size_t>(base)].system : -1;
}

}  // namespace

int UnitsOf(double hold, double credits, double space, double price)
{
    if (!(space > 0.0))
        return 0;
    double units = std::floor(hold / space + 1e-9);
    if (credits > 0.0 && price > 0.0)
        units = std::min(units, std::floor(credits / price + 1e-9));
    return units > 0.0 ? static_cast<int>(std::min(units, 2.0e9)) : 0;
}

std::vector<int> Way::Systems() const
{
    std::vector<int> systems;
    for (const WayLeg& leg : legs)
        systems.push_back(leg.system);
    return systems;
}

bool SameWay(const Way& a, const Way& b)
{
    const auto sameFlight = [](const WayLeg::Flight& x, const WayLeg::Flight& y) { return x.to == y.to && x.straight == y.straight; };
    return std::equal(a.legs.begin(), a.legs.end(), b.legs.begin(), b.legs.end(), [&](const WayLeg& x, const WayLeg& y) {
        return x.system == y.system && x.leaveBy == y.leaveBy &&
               std::equal(x.flights.begin(), x.flights.end(), y.flights.begin(), y.flights.end(), sameFlight);
    });
}

// --- looking for ways -------------------------------------------------------------------------------------

WayFinder::WayFinder(const Index& index, const Exposure& exposure, const TradeRules& rules)
    : index_(index), exposure_(exposure), rules_(rules)
{
    const JumpFilter filter = rules.Travel();
    out_.resize(index.universe.systems.size());
    for (size_t i = 0; i < index.universe.jumps.size(); ++i)
        if (Usable(index.universe, filter, i))
            out_[static_cast<size_t>(index.universe.jumps[i].from)].push_back(static_cast<int>(i));

    const std::vector<SystemPatrols>& systems = exposure.Map().systems;
    byLane_.resize(systems.size());
    straight_.resize(systems.size());
    turning_.resize(systems.size());
    for (size_t s = 0; s < systems.size(); ++s) {
        const int system = static_cast<int>(s);
        if (!exposure.AnyoneLooks(system))
            continue;  // left empty: nothing to add up
        for (const Passage& flight : systems[s].byLane)
            byLane_[s].push_back(exposure.Along(system, flight));
        for (const Passage& flight : systems[s].straight)
            straight_[s].push_back(exposure.Along(system, flight));
        LookForTurns(s);
    }
}

// The way through a system with the fewest patrols can lead by another of its places: across open space
// to a jump hole nobody watches, say, and only from there to the gate.
void WayFinder::LookForTurns(size_t system)
{
    const PatrolMap& map = exposure_.Map();
    const Universe& universe = index_.universe;
    const int s = static_cast<int>(system);
    const size_t count = map.systems[system].places.size();

    // Places the pilot knows of and can fly up to.
    std::vector<char> turns(count, 0);
    for (size_t j = 0; j < universe.jumps.size(); ++j)
        if (universe.jumps[j].from == s && (rules_.known == nullptr || rules_.known->Jump(static_cast<int>(j))))
            if (const int place = At(map.leaveAt, static_cast<int>(j)); place >= 0)
                turns[static_cast<size_t>(place)] = 1;
    for (size_t b = 0; b < universe.bases.size(); ++b) {
        const int base = static_cast<int>(b), place = universe.bases[b].system == s ? At(map.baseAt, base) : -1;
        double standing = 0.0;
        if (place >= 0 && (rules_.known == nullptr || rules_.known->Base(base)) &&
            (rules_.pilot == nullptr || !StandingAt(index_, *rules_.pilot, base, &standing) || AttitudeAt(standing) != Attitude::Hostile))
            turns[static_cast<size_t>(place)] = 1;
    }

    // From every place to every other: first in one go, where that is safe, then by one more place at a
    // time (Floyd and Warshall's way).
    std::vector<Turning> direct(count * count), best;
    for (size_t a = 0; a < count; ++a) {
        for (size_t b = 0; b < count; ++b) {
            const Choice one = Direct(s, static_cast<int>(a), static_cast<int>(b), WayChoice::Quietest);
            direct[a * count + b] = {a != b && one.flown != nullptr && one.flown->Safe() ? one.cost : kNoWay, static_cast<int>(b)};
        }
    }
    best = direct;
    // Of a system that could not be read that is said once, by however many flights (MakeLeg): each of the two
    // parts of a way has it in its cost already.
    const double twice = map.systems[system].known ? 0.0 : kNotKnownPatrols;
    for (size_t by = 0; by < count; ++by) {
        if (!turns[by])
            continue;
        for (size_t a = 0; a < count; ++a) {
            const Turning first = best[a * count + by];
            if (a == by || first.cost == kNoWay)
                continue;
            for (size_t b = 0; b < count; ++b) {
                const double cost = first.cost + kWorthATurn + best[by * count + b].cost - twice;
                if (b != a && b != by && cost < best[a * count + b].cost)
                    best[a * count + b] = {cost, first.first};
            }
        }
    }
    turning_[system] = std::move(best);
}

bool WayFinder::Back(int came, int next) const
{
    const PatrolMap& map = exposure_.Map();
    const std::vector<Jump>& jumps = index_.universe.jumps;
    if (came < 0 || jumps[static_cast<size_t>(next)].to != jumps[static_cast<size_t>(came)].from)
        return false;
    // Each direction is an object of its own, and comes out at the other.
    const int out = At(map.arriveAt, came), in = At(map.leaveAt, came);
    return (out >= 0 && At(map.leaveAt, next) == out) || (in >= 0 && At(map.arriveAt, next) == in);
}

double WayFinder::PerJump(WayChoice kind) const
{
    switch (kind) {
    case WayChoice::Shortest: return 1000.0;  // no way meets that many patrols
    case WayChoice::Quietest: return 0.05;    // of two ways as quiet as each other, not the endless one
    case WayChoice::Balanced: break;
    }
    return 1.0;
}

WayFinder::Choice WayFinder::Direct(int system, int from, int to, WayChoice kind) const
{
    Choice choice;
    const std::vector<SystemPatrols>& systems = exposure_.Map().systems;
    const bool there = system >= 0 && static_cast<size_t>(system) < systems.size();
    const size_t s = static_cast<size_t>(system);
    const Passage* const lane = there ? systems[s].Find(from, to, false) : nullptr;
    const Passage* const straight = there ? systems[s].Find(from, to, true) : nullptr;
    if (lane == nullptr || straight == nullptr) {
        choice.watch.notKnown = 1;  // the files put one end nowhere: nothing can be said about the flight
        choice.cost = choice.watch.Weight();
        return choice;
    }
    const size_t i = static_cast<size_t>(from) * systems[s].places.size() + static_cast<size_t>(to);
    if (i < byLane_[s].size())
        choice.watch = byLane_[s][i];
    if (kind == WayChoice::Quietest && lane->laneMetres > 0.0 && straight->Safe() && i < straight_[s].size() &&
        straight_[s][i].Patrols() + kWorthLeavingTheLane <= choice.watch.Patrols()) {
        choice.watch = straight_[s][i];
        choice.straight = true;
    }
    choice.watch.notKnown = systems[s].known ? 0 : 1;
    choice.flown = choice.straight ? straight : lane;
    choice.cost = Plus(choice.watch.Weight(), Hurry(choice.flown->openMetres, choice.flown->laneMetres));
    return choice;
}

double WayFinder::Cost(int system, int from, int to, WayChoice kind) const
{
    const Choice direct = Direct(system, from, to, kind);
    if (kind != WayChoice::Quietest || direct.flown == nullptr || turning_[static_cast<size_t>(system)].empty())
        return direct.cost;
    const size_t s = static_cast<size_t>(system);
    const double turning = turning_[s][static_cast<size_t>(from) * exposure_.Map().systems[s].places.size() + static_cast<size_t>(to)].cost;
    return std::min(direct.cost, turning);
}

WayFinder::From WayFinder::AllFrom(int buyBase, WayChoice kind) const
{
    const Universe& universe = index_.universe;
    const PatrolMap& map = exposure_.Map();
    From from;
    from.finder_ = this;
    from.base_ = buyBase;
    from.kind_ = kind;
    from.cost_.assign(universe.jumps.size(), kNoWay);
    from.before_.assign(universe.jumps.size(), -1);
    const int start = SystemOf(universe, buyBase);
    if (start < 0)
        return from;

    // From jump to jump, always going on from the one that has cost least so far.
    std::vector<char> done(universe.jumps.size(), 0);
    const double perJump = PerJump(kind);
    const auto reach = [&](int system, int place, double soFar, int before) {
        for (const int next : out_[static_cast<size_t>(system)]) {
            const size_t n = static_cast<size_t>(next);
            if (done[n] || Back(before, next))
                continue;
            const double cost = Plus(soFar + perJump, Cost(system, place, At(map.leaveAt, next), kind));
            if (cost < from.cost_[n]) {
                from.cost_[n] = cost;
                from.before_[n] = before;
            }
        }
    };
    reach(start, At(map.baseAt, buyBase), 0.0, -1);
    for (;;) {
        size_t here = done.size();
        for (size_t i = 0; i < done.size(); ++i)
            if (!done[i] && from.cost_[i] < kNoWay && (here == done.size() || from.cost_[i] < from.cost_[here]))
                here = i;
        if (here == done.size())
            break;
        done[here] = 1;
        reach(universe.jumps[here].to, At(map.arriveAt, static_cast<int>(here)), from.cost_[here], static_cast<int>(here));
    }
    return from;
}

WayLeg WayFinder::MakeLeg(int system, int from, int to, int arriveBy, int leaveBy, WayChoice kind) const
{
    WayLeg leg;
    leg.system = system;
    leg.arriveBy = arriveBy;
    leg.leaveBy = leaveBy;
    const auto fly = [&](int to, const Choice& choice) {
        WayLeg::Flight flight;
        flight.to = to;
        flight.straight = choice.straight;
        flight.danger = choice.flown->danger;
        flight.hullDamage = choice.flown->hullDamage;
        flight.hullAtEnds = choice.flown->hullAtEnds;
        flight.openMetres = choice.flown->openMetres;
        flight.laneMetres = choice.flown->laneMetres;
        leg.straight = leg.straight || flight.straight;
        leg.danger = leg.danger || flight.danger;
        leg.hullDamage += flight.hullDamage;
        leg.hullAtEnds += flight.hullAtEnds;
        leg.openMetres += flight.openMetres;
        leg.laneMetres += flight.laneMetres;
        leg.watch.Add(choice.watch);
        leg.flights.push_back(flight);
    };
    const Choice direct = Direct(system, from, to, kind);
    if (direct.flown == nullptr) {
        leg.watch = direct.watch;
    } else if (Cost(system, from, to, kind) < direct.cost) {
        const std::vector<Turning>& turning = turning_[static_cast<size_t>(system)];
        const size_t count = exposure_.Map().systems[static_cast<size_t>(system)].places.size();
        for (int at = from; at != to && leg.flights.size() < count;) {
            const int next = turning[static_cast<size_t>(at) * count + static_cast<size_t>(to)].first;
            fly(next, Direct(system, at, next, kind));
            at = next;
        }
        leg.watch.notKnown = direct.watch.notKnown;  // the system is one, by however many flights
    } else {
        fly(to, direct);
    }
    return leg;
}

Way WayFinder::From::To(int sellBase) const
{
    Way way;
    if (finder_ == nullptr)
        return way;
    const Universe& universe = finder_->index_.universe;
    const PatrolMap& map = finder_->exposure_.Map();
    const int start = SystemOf(universe, base_), end = SystemOf(universe, sellBase);
    if (start < 0 || end < 0)
        return way;
    const int first = At(map.baseAt, base_), last = At(map.baseAt, sellBase);
    const auto nowhere = [&map](int system, int place) {
        return place < 0 && static_cast<size_t>(system) < map.systems.size() && map.systems[static_cast<size_t>(system)].known;
    };
    if (nowhere(start, first) || nowhere(end, last))
        return way;  // the base is nowhere in space (of a system that could not be read nobody can say)
    std::vector<int> jumps;
    if (start != end) {
        int best = -1;
        double least = kNoWay;
        for (size_t i = 0; i < cost_.size(); ++i) {
            if (universe.jumps[i].to != end || cost_[i] == kNoWay)
                continue;
            const double cost = Plus(cost_[i], finder_->Cost(end, At(map.arriveAt, static_cast<int>(i)), last, kind_));
            if (cost < least) {
                least = cost;
                best = static_cast<int>(i);
            }
        }
        if (best < 0)
            return way;
        for (int jump = best; jump >= 0; jump = before_[static_cast<size_t>(jump)])
            jumps.push_back(jump);
        std::reverse(jumps.begin(), jumps.end());
    }
    int system = start, place = first, arriveBy = -1;
    for (const int jump : jumps) {
        way.legs.push_back(finder_->MakeLeg(system, place, At(map.leaveAt, jump), arriveBy, jump, kind_));
        system = universe.jumps[static_cast<size_t>(jump)].to;
        place = At(map.arriveAt, jump);
        arriveBy = jump;
    }
    way.legs.push_back(finder_->MakeLeg(system, place, last, arriveBy, -1, kind_));
    way.jumps = static_cast<int>(jumps.size());
    for (const WayLeg& leg : way.legs) {
        way.watch.Add(leg.watch);
        way.hullDamage += leg.hullDamage;
    }
    return way;
}

// --- who is on a way ----------------------------------------------------------------------------------------

void WayFinder::Describe(int buyBase, int sellBase, Way* way) const
{
    if (!way->Found())
        return;
    const PatrolMap& map = exposure_.Map();
    const std::vector<Faction>& factions = index_.factions.factions;
    const auto standingWith = [&](int faction) {
        return rules_.pilot != nullptr ? rules_.pilot->Standing(factions[static_cast<size_t>(faction)].nickname) : 0.0;
    };

    std::vector<char> scanning(factions.size(), 0);  // whose patrols come near on this way
    std::vector<Watcher> watchers;
    std::vector<const Passage*> flights;
    for (WayLeg& leg : way->legs) {
        int at = leg.arriveBy >= 0 ? At(map.arriveAt, leg.arriveBy) : At(map.baseAt, buyBase);
        flights.clear();
        for (const WayLeg::Flight& flight : leg.flights) {
            flights.push_back(map.systems[static_cast<size_t>(leg.system)].Find(at, flight.to, flight.straight));
            at = flight.to;
        }
        if (flights.empty())
            continue;
        exposure_.Along(leg.system, flights, &watchers);
        for (const Watcher& watcher : watchers) {
            WayLeg::Seen seen;
            seen.who = watcher;
            seen.standing = standingWith(watcher.faction);
            seen.meeting = rules_.pilot != nullptr ? WhenMet(watcher.lawful, seen.standing) : Meeting::Scans;
            const size_t f = static_cast<size_t>(watcher.faction);
            seen.announces = f < map.habits.size() ? map.habits[f].announces : PatrolMap::Habit().announces;
            leg.seen.push_back(seen);
            scanning[f] = 1;
        }
    }
    if (rules_.pilot == nullptr)
        return;

    const int buyOwner = At(index_.baseOwner, buyBase), sellOwner = At(index_.baseOwner, sellBase);
    for (size_t f = 0; f < factions.size(); ++f) {
        const int faction = static_cast<int>(f);
        ToSquare one;
        one.faction = faction;
        one.lawful = factions[f].legality == Legality::Lawful;
        one.standing = standingWith(faction);
        one.ownsBuyBase = faction == buyOwner;
        one.ownsSellBase = faction == sellOwner;
        for (const WayLeg& leg : way->legs) {
            const size_t s = static_cast<size_t>(leg.system);
            if (s < index_.systemFactions.size() && std::binary_search(index_.systemFactions[s].begin(), index_.systemFactions[s].end(), faction) &&
                std::find(one.systems.begin(), one.systems.end(), leg.system) == one.systems.end())
                one.systems.push_back(leg.system);
        }
        const bool owns = one.ownsBuyBase || one.ownsSellBase;
        if (!owns && one.systems.empty())
            continue;
        one.hostile = AttitudeAt(one.standing) == Attitude::Hostile;
        one.robs = !one.lawful && scanning[f] != 0 && one.standing <= kRobbersSpareAbove;
        one.stillScans = one.lawful && scanning[f] != 0;
        one.needed = one.robs ? kRobbersSpareAbove : one.hostile ? kHostileStanding : 0.0;
        if (one.ownsBuyBase) {
            const MarketGood* line = index_.Offer(buyBase, exposure_.Good());
            if (line != nullptr && CannotBuy(index_, *rules_.pilot, buyBase, *line).standing) {
                one.wontSell = true;
                one.neededToBuy = line->minRep;
            }
        }
        if (owns || !one.Settled())
            way->toSquare.push_back(std::move(one));
    }
    const auto place = [](const ToSquare& one) {
        const bool owns = one.ownsBuyBase || one.ownsSellBase;
        if (owns && (one.hostile || one.wontSell)) return 0;  // the run cannot be flown without them
        if (one.hostile) return 1;
        return one.robs ? 2 : 3;
    };
    std::sort(way->toSquare.begin(), way->toSquare.end(), [&](const ToSquare& a, const ToSquare& b) {
        if (place(a) != place(b)) return place(a) < place(b);
        if (a.systems.size() != b.systems.size()) return a.systems.size() > b.systems.size();
        const std::string& nameA = index_.factionNames[static_cast<size_t>(a.faction)];
        const std::string& nameB = index_.factionNames[static_cast<size_t>(b.faction)];
        return nameA != nameB ? LessNoCase(nameA, nameB) : a.faction < b.faction;
    });
}

Way WayFinder::Find(int buyBase, int sellBase, WayChoice kind) const
{
    Way way = AllFrom(buyBase, kind).To(sellBase);
    Describe(buyBase, sellBase, &way);
    return way;
}

SmugglingRun WayFinder::Plan(int buyBase, int sellBase) const
{
    SmugglingRun run;
    run.good = exposure_.Good();
    run.buyBase = buyBase;
    run.sellBase = sellBase;
    for (const WayChoice kind : {WayChoice::Shortest, WayChoice::Quietest, WayChoice::Balanced})
        run.ways[static_cast<size_t>(kind)] = Find(buyBase, sellBase, kind);
    return run;
}

// --- what is worth doing now ----------------------------------------------------------------------------------

double ExpectedBy(const RunOffer& run, WayChoice kind)
{
    const double odds = run.run.By(kind).watch.Odds();
    return Plus(Times(run.profit, odds), -Times(run.cost, 1.0 - odds));
}

bool PaysBy(const RunOffer& run, WayChoice kind)
{
    const Way& way = run.run.By(kind);
    return way.Found() && way.watch.notKnown == 0 && ExpectedBy(run, kind) > 0.0;
}

void Weigh(RunOffer* run)
{
    if (!run->run.By(WayChoice::Balanced).Found())
        return;
    const auto judge = [run](WayChoice kind) {
        run->judgedBy = kind;
        run->expected = ExpectedBy(*run, kind);
        run->expectedPerJump = run->expected / std::max(1, std::max(0, run->approach) + run->run.By(kind).jumps);
    };
    judge(WayChoice::Balanced);
    if (run->WorthIt())
        return;
    // Too closely watched for the load. Another way may still be worth it: more often the quietest, for all its jumps.
    const bool quietest = PaysBy(*run, WayChoice::Quietest), shortest = PaysBy(*run, WayChoice::Shortest);
    if (quietest)
        judge(WayChoice::Quietest);
    if (shortest) {
        const double soFar = run->expectedPerJump;
        judge(WayChoice::Shortest);
        if (quietest && soFar >= run->expectedPerJump)
            judge(WayChoice::Quietest);
    }
}

void FindBackLoad(const Index& index, const TradeRules& rules, const HopTable& hops, int hold, double credits, RunOffer* run)
{
    const int from = run->run.sellBase, to = run->run.buyBase;
    if (hops.Count(SystemOf(index.universe, from), SystemOf(index.universe, to)) < 0 || !LetsIn(index, rules.pilot, to))
        return;
    for (const CargoOffer& back : LawfulCargo(index, rules, from, to)) {
        const int units = UnitsOf(hold, credits, index.goodVolumes[static_cast<size_t>(back.good)], back.buyPrice);
        const double profit = units * (back.sellPrice - back.buyPrice);
        if (units > 0 && profit > run->backProfit) {
            run->back = back;
            run->backUnits = units;
            run->backProfit = profit;
        }
    }
}

std::vector<RunOffer> BestRuns(const Index& index, const PatrolMap& map, const TradeRules& rules, const RunQuery& query, std::vector<RunOffer>* shut)
{
    std::vector<RunOffer> runs;
    if (shut != nullptr)
        shut->clear();
    if (query.hold <= 0 || query.limit == 0)
        return runs;
    const bool openOnly = rules.skipHostile && shut == nullptr;
    const HopTable hops = CountHops(index.universe, rules.Travel());

    // One of each for every good: a WayFinder looks at the whole map once.
    std::vector<std::unique_ptr<Exposure>> exposures;
    std::vector<std::unique_ptr<WayFinder>> finders;
    std::vector<const WayFinder*> finderFor(index.goods.goods.size(), nullptr);

    for (const Contraband& contraband : FindContraband(index, rules)) {
        exposures.push_back(std::make_unique<Exposure>(index, map, contraband.good, rules.pilot));
        finders.push_back(std::make_unique<WayFinder>(index, *exposures.back(), rules));
        const WayFinder& finder = *finders.back();
        finderFor[static_cast<size_t>(contraband.good)] = &finder;
        const double space = index.goodVolumes[static_cast<size_t>(contraband.good)];
        for (const Dealer& seller : contraband.sellers) {
            const bool canBuy = seller.canDock || CanBuyAt(index, rules.pilot, seller.base);
            if (seller.refusal.Any() || (openOnly && !canBuy))
                continue;
            const int approach = query.fromSystem < 0 ? 0 : hops.Count(query.fromSystem, SystemOf(index.universe, seller.base));
            const int units = UnitsOf(query.hold, query.credits, space, seller.price);
            if (approach < 0 || units <= 0)
                continue;
            const WayFinder::From from = finder.AllFrom(seller.base, WayChoice::Balanced);
            std::array<std::optional<WayFinder::From>, 3> others;  // of the other two kinds, once a run needs them
            for (const Dealer& buyer : contraband.buyers) {
                if (buyer.base == seller.base || buyer.price <= seller.price)
                    continue;
                const bool open = canBuy && buyer.canDock;
                if (openOnly && !open)
                    continue;
                RunOffer offer;
                Way& way = offer.run.ways[static_cast<size_t>(WayChoice::Balanced)];
                way = from.To(buyer.base);
                if (!way.Found() || (query.maxJumps >= 0 && way.jumps > query.maxJumps))
                    continue;
                offer.run.good = contraband.good;
                offer.run.buyBase = seller.base;
                offer.run.sellBase = buyer.base;
                offer.offer = {contraband.good, seller.price, buyer.price, (buyer.price - seller.price) / space};
                offer.units = units;
                offer.cost = units * seller.price;
                offer.profit = units * (buyer.price - seller.price);
                offer.approach = approach;
                Weigh(&offer);
                if (!offer.WorthIt()) {
                    for (const WayChoice kind : {WayChoice::Shortest, WayChoice::Quietest}) {
                        std::optional<WayFinder::From>& other = others[static_cast<size_t>(kind)];
                        if (!other)
                            other = finder.AllFrom(seller.base, kind);
                        offer.run.ways[static_cast<size_t>(kind)] = other->To(buyer.base);
                    }
                    Weigh(&offer);
                }
                (open || shut == nullptr ? runs : *shut).push_back(std::move(offer));
            }
        }
    }

    const auto better = [](const RunOffer& a, const RunOffer& b) {
        if (a.WorthIt() != b.WorthIt()) return a.WorthIt();
        // A loss does not get better by taking longer: those go by the whole of it.
        if (a.WorthIt() && a.expectedPerJump != b.expectedPerJump) return a.expectedPerJump > b.expectedPerJump;
        if (a.expected != b.expected) return a.expected > b.expected;
        if (a.run.good != b.run.good) return a.run.good < b.run.good;
        if (a.run.buyBase != b.run.buyBase) return a.run.buyBase < b.run.buyBase;
        return a.run.sellBase < b.run.sellBase;
    };
    const auto finish = [&](std::vector<RunOffer>* list) {
        std::sort(list->begin(), list->end(), better);
        if (list->size() > query.limit)
            list->resize(query.limit);
        for (RunOffer& offer : *list) {
            offer.run = finderFor[static_cast<size_t>(offer.run.good)]->Plan(offer.run.buyBase, offer.run.sellBase);
            // Bought with what the run has brought.
            FindBackLoad(index, rules, hops, query.hold, query.credits > 0.0 ? query.credits + offer.profit : 0.0, &offer);
        }
    };
    finish(&runs);
    if (shut != nullptr)
        finish(shut);
    return runs;
}

}  // namespace fl
