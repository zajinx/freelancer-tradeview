// Check of the fixes of part 2 by c2-opus: a search for ways of its own.
//
// Unlike the search in test_review_r2.cpp it does not work out each system first and join the systems
// after: it is one search over single flights (Dijkstra with a queue), whose state is where the ship is,
// through which connection it came into the system and whether it has turned there already. Nothing of
// WayFinder is used, only the measured flights (PatrolMap) and Exposure::Along, which is the measure itself.
#include "testing.h"
#include "fulldata.h"

#include "fldata/contraband.h"
#include "fldata/exposure.h"
#include "fldata/ini_reader.h"
#include "fldata/pilot.h"
#include "fldata/savegame.h"
#include "fldata/smuggle.h"
#include "ui/black_market_model.h"

#include <algorithm>
#include <cmath>
#include <cstdio>
#include <limits>
#include <map>
#include <queue>
#include <set>
#include <string>
#include <tuple>
#include <vector>

namespace {

namespace sm = tv::ui::smuggling;
constexpr double kInf = std::numeric_limits<double>::infinity();

struct Rules {
    double perJump, turn;
    bool leaves;  // the lanes, and turns
};
Rules Of(fl::WayChoice kind)
{
    if (kind == fl::WayChoice::Shortest) return {1000.0, 0.0, false};
    if (kind == fl::WayChoice::Quietest) return {0.05, 0.1, true};
    return {1.0, 0.0, false};
}

struct Flight {
    double cost = kInf, patrols = 0.0;
    bool safe = false, there = false;
};

class Search {
public:
    Search(const fl::Index& index, const fl::PatrolMap& map, const fl::Exposure& exposure, const fl::TradeRules& rules) : index_(index), map_(map), rules_(rules)
    {
        const size_t systems = map.systems.size();
        flights_[0].resize(systems);
        flights_[1].resize(systems);
        corner_.resize(systems);
        for (size_t s = 0; s < systems; ++s) {
            const fl::SystemPatrols& here = map.systems[s];
            const size_t n = here.places.size();
            corner_[s].assign(n, 0);
            for (int which = 0; which < 2; ++which)
                flights_[which][s].resize(n * n);
            for (size_t a = 0; a < n; ++a)
                for (size_t b = 0; b < n; ++b) {
                    const fl::Passage &lane = here.byLane[a * n + b], &across = here.straight[a * n + b];
                    const auto make = [&](const fl::Passage& p) {
                        Flight f;
                        f.there = true;
                        f.patrols = exposure.Along(static_cast<int>(s), p).Patrols();
                        f.cost = f.patrols + (p.openMetres / 320.0 + p.laneMetres / 2500.0) * 1e-7;
                        f.safe = !p.danger && p.hullDamage < 1000.0;
                        return f;
                    };
                    const Flight l = make(lane), x = make(across);
                    flights_[0][s][a * n + b] = l;
                    flights_[1][s][a * n + b] = lane.laneMetres > 0.0 && x.safe && x.patrols + 0.1 <= l.patrols ? x : l;
                }
        }
        for (size_t j = 0; j < index.universe.jumps.size(); ++j)
            if (map.leaveAt[j] >= 0 && (rules.known == nullptr || rules.known->jumps[j] != 0))
                corner_[static_cast<size_t>(index.universe.jumps[j].from)][static_cast<size_t>(map.leaveAt[j])] = 1;
        for (size_t b = 0; b < index.universe.bases.size(); ++b)
            if (map.baseAt[b] >= 0 && index.universe.bases[b].system >= 0 && (rules.known == nullptr || rules.known->bases[b] != 0) && !Hostile(static_cast<int>(b)))
                corner_[static_cast<size_t>(index.universe.bases[b].system)][static_cast<size_t>(map.baseAt[b])] = 1;
    }

    bool Hostile(int base) const
    {
        const int owner = index_.baseOwner[static_cast<size_t>(base)];
        if (rules_.pilot == nullptr || owner < 0)
            return false;
        const auto found = rules_.pilot->standing.find(fl::ToLower(index_.factions.factions[static_cast<size_t>(owner)].nickname));
        return found != rules_.pilot->standing.end() && found->second <= -0.6;
    }
    bool Corner(int system, int place) const { return corner_[static_cast<size_t>(system)][static_cast<size_t>(place)] != 0; }
    bool Takes(int j) const
    {
        const fl::Jump& jump = index_.universe.jumps[static_cast<size_t>(j)];
        if (rules_.gatesOnly && jump.kind != fl::JumpKind::Gate) return false;
        if (rules_.avoidLocked && (rules_.closed != nullptr ? (*rules_.closed)[static_cast<size_t>(j)] != 0 : jump.locked)) return false;
        return rules_.known == nullptr || rules_.known->jumps[static_cast<size_t>(j)] != 0;
    }
    // By where things are in space, not by what they are called: the ship goes back to within 2 km of where
    // it came out, and comes out within 2 km of where it went in.
    bool StraightBack(int came, int next) const
    {
        const fl::Jump &a = index_.universe.jumps[static_cast<size_t>(came)], &b = index_.universe.jumps[static_cast<size_t>(next)];
        if (a.from != b.to || a.to != b.from) return false;
        const auto near = [&](int system, int p, int q) {
            if (p < 0 || q < 0) return false;
            const fl::SpacePoint &u = map_.systems[static_cast<size_t>(system)].places[static_cast<size_t>(p)].at, &v = map_.systems[static_cast<size_t>(system)].places[static_cast<size_t>(q)].at;
            return std::sqrt((u.x - v.x) * (u.x - v.x) + (u.y - v.y) * (u.y - v.y) + (u.z - v.z) * (u.z - v.z)) < 2000.0;
        };
        return near(a.to, map_.arriveAt[static_cast<size_t>(came)], map_.leaveAt[static_cast<size_t>(next)]) ||
               near(a.from, map_.leaveAt[static_cast<size_t>(came)], map_.arriveAt[static_cast<size_t>(next)]);
    }
    const Flight& Fly(bool leaves, int system, int a, int b) const
    {
        const size_t n = map_.systems[static_cast<size_t>(system)].places.size();
        return flights_[leaves ? 1 : 0][static_cast<size_t>(system)][static_cast<size_t>(a) * n + static_cast<size_t>(b)];
    }

    // What the cheapest way costs to each base asked about, and in how many equally good ways (within 1e-9)
    // the last choice on it could have gone.
    struct Best {
        double cost = kInf;
        int ties = 0;
    };
    std::vector<Best> From(int base, const std::vector<int>& to, fl::WayChoice kind) const
    {
        const Rules rules = Of(kind);
        const fl::Universe& universe = index_.universe;
        std::vector<Best> best(to.size());
        const int start = universe.bases[static_cast<size_t>(base)].system;
        const int first = map_.baseAt[static_cast<size_t>(base)];
        if (start < 0 || first < 0) return best;
        using State = std::tuple<int, int, int, int>;  // system, place, came by (-1 at the start), turned
        std::map<State, double> cost;
        std::priority_queue<std::pair<double, State>, std::vector<std::pair<double, State>>, std::greater<>> queue;
        const auto put = [&](const State& state, double c) {
            const auto found = cost.find(state);
            if (found == cost.end() || c < found->second) {
                cost[state] = c;
                queue.push({c, state});
            }
        };
        put({start, first, -1, 0}, 0.0);
        while (!queue.empty()) {
            const auto [c, state] = queue.top();
            queue.pop();
            if (c > cost[state]) continue;
            const auto [system, place, came, turned] = state;
            // Down to a base. (A run inside one system is flown inside it.)
            for (size_t i = 0; i < to.size(); ++i) {
                const int target = map_.baseAt[static_cast<size_t>(to[i])];
                if (universe.bases[static_cast<size_t>(to[i])].system != system || target < 0 || (system == start && came != -1)) continue;
                const Flight& f = Fly(rules.leaves, system, place, target);
                if (turned && (!f.safe || place == target)) continue;
                const double all = c + f.cost;
                if (all < best[i].cost - 1e-9) best[i] = {all, 1};
                else if (all < best[i].cost + 1e-9) ++best[i].ties;
            }
            for (int j = 0; j < static_cast<int>(universe.jumps.size()); ++j) {
                if (universe.jumps[static_cast<size_t>(j)].from != system || !Takes(j) || (came >= 0 && StraightBack(came, j))) continue;
                const int leave = map_.leaveAt[static_cast<size_t>(j)], arrive = map_.arriveAt[static_cast<size_t>(j)];
                if (leave < 0 || arrive < 0) continue;  // does not occur here; checked in the test
                const Flight& f = Fly(rules.leaves, system, place, leave);
                if (turned && (!f.safe || place == leave)) continue;
                put({universe.jumps[static_cast<size_t>(j)].to, arrive, j, 0}, c + f.cost + rules.perJump);
            }
            if (rules.leaves)
                for (int t = 0; t < static_cast<int>(corner_[static_cast<size_t>(system)].size()); ++t) {
                    const Flight& f = Fly(true, system, place, t);
                    if (t != place && Corner(system, t) && f.safe)
                        put({system, t, came, 1}, c + f.cost + rules.turn);
                }
        }
        return best;
    }

private:
    const fl::Index& index_;
    const fl::PatrolMap& map_;
    const fl::TradeRules& rules_;
    std::vector<std::vector<Flight>> flights_[2];
    std::vector<std::vector<char>> corner_;
};

struct Tally {
    int runs = 0, ways = 0, none = 0;
    int noneWrong = 0, dear = 0, cheap = 0, shut = 0, back = 0, broken = 0, badTurn = 0, sumOff = 0, louder = 0, unstable = 0, tied = 0, turns = 0, dangerous = 0, atClosed = 0, few = 0;
    double most = 0.0;
    std::string first;
    void Say(const std::string& text)
    {
        if (first.empty()) first = text;
    }
};

void Check(const fl::Index& index, const fl::PatrolMap& map, const fl::TradeRules& rules, Tally* t)
{
    const fl::Universe& universe = index.universe;
    const fl::HopTable hops = fl::CountHops(universe, rules.Travel());
    for (const fl::Contraband& one : fl::FindContraband(index, rules)) {
        const fl::Exposure exposure(index, map, one.good, rules.pilot), second(index, map, one.good, rules.pilot);
        const fl::WayFinder finder(index, exposure, rules), again(index, second, rules);
        const Search mine(index, map, exposure, rules);
        for (const fl::Dealer& seller : one.sellers) {
            std::vector<int> to;
            for (const fl::Dealer& buyer : one.buyers)
                if (buyer.base != seller.base && buyer.price > seller.price) to.push_back(buyer.base);
            std::vector<Search::Best> best[3];
            std::vector<fl::WayFinder::From> all;
            for (int k = 0; k < 3; ++k) {
                best[k] = mine.From(seller.base, to, static_cast<fl::WayChoice>(k));
                all.push_back(again.AllFrom(seller.base, static_cast<fl::WayChoice>(k)));
            }
            for (size_t i = 0; i < to.size(); ++i) {
                const fl::SmugglingRun run = finder.Plan(seller.base, to[i]);
                ++t->runs;
                const std::string name = index.baseNames[static_cast<size_t>(seller.base)] + " > " + index.baseNames[static_cast<size_t>(to[i])];
                for (int k = 0; k < 3; ++k) {
                    const fl::WayChoice kind = static_cast<fl::WayChoice>(k);
                    const Rules measure = Of(kind);
                    const fl::Way& way = run.By(kind);
                    const std::string what = name + ", " + sm::WayName(kind);
                    ++t->ways;
                    if (!way.Found()) {
                        ++t->none;
                        if (best[k][i].cost < kInf) ++t->noneWrong, t->Say(what + ": none, and there is one");
                        continue;
                    }
                    // Flown by hand from its own words: every flight, every connection.
                    int system = universe.bases[static_cast<size_t>(seller.base)].system, place = map.baseAt[static_cast<size_t>(seller.base)], came = -1, turns = 0;
                    double cost = 0.0, patrols = 0.0;
                    bool whole = true;
                    for (size_t l = 0; l < way.legs.size(); ++l) {
                        const fl::WayLeg& leg = way.legs[l];
                        const bool last = l + 1 == way.legs.size();
                        const int target = last ? map.baseAt[static_cast<size_t>(to[i])] : map.leaveAt[static_cast<size_t>(leg.leaveBy)];
                        whole = whole && leg.system == system && leg.arriveBy == came && !leg.flights.empty() && leg.flights.back().to == target;
                        for (size_t f = 0; whole && f < leg.flights.size(); ++f) {
                            const Flight& flown = mine.Fly(measure.leaves, system, place, leg.flights[f].to);
                            cost += flown.cost;
                            patrols += flown.patrols;
                            place = leg.flights[f].to;
                            t->dangerous += leg.flights[f].danger;
                            if (f + 1 < leg.flights.size()) {
                                ++turns;
                                cost += measure.turn;
                                if (!mine.Corner(system, place)) ++t->badTurn, t->Say(what + ": turns where it may not");
                                for (size_t b = 0; b < universe.bases.size(); ++b)
                                    t->atClosed += map.baseAt[b] == place && universe.bases[b].system == system && rules.pilot != nullptr && rules.pilot->Closed(static_cast<int>(b));
                            }
                            if (leg.flights.size() > 1 && !flown.safe) ++t->badTurn, t->Say(what + ": a turn by a deadly flight");
                        }
                        if (last) {
                            whole = whole && leg.leaveBy == -1 && universe.bases[static_cast<size_t>(to[i])].system == system;
                            break;
                        }
                        whole = whole && universe.jumps[static_cast<size_t>(leg.leaveBy)].from == system;
                        if (!mine.Takes(leg.leaveBy)) ++t->shut, t->Say(what + ": through a connection the rules shut");
                        if (came >= 0 && mine.StraightBack(came, leg.leaveBy)) ++t->back, t->Say(what + ": straight back");
                        cost += measure.perJump;
                        came = leg.leaveBy;
                        system = universe.jumps[static_cast<size_t>(came)].to;
                        place = map.arriveAt[static_cast<size_t>(came)];
                    }
                    t->turns += turns > 0;
                    if (!whole) {
                        ++t->broken, t->Say(what + ": does not join up");
                        continue;
                    }
                    if (std::fabs(patrols - way.watch.Patrols()) > 1e-6) ++t->sumOff, t->Say(what + ": its patrols are not the sum of its flights");
                    const double off = cost - best[k][i].cost;
                    t->most = std::max(t->most, std::fabs(off));
                    if (off > 1e-6) ++t->dear, t->Say(what + ": costs " + std::to_string(cost) + ", least " + std::to_string(best[k][i].cost));
                    if (off < -1e-6) ++t->cheap, t->Say(what + ": costs " + std::to_string(cost) + ", mine only " + std::to_string(best[k][i].cost));
                    if (kind == fl::WayChoice::Shortest && way.jumps != hops.Count(universe.bases[static_cast<size_t>(seller.base)].system, universe.bases[static_cast<size_t>(to[i])].system)) ++t->few;
                    t->tied += best[k][i].ties > 1;
                    if (!fl::SameWay(way, all[static_cast<size_t>(k)].To(to[i])) || !fl::SameWay(way, again.Find(seller.base, to[i], kind))) ++t->unstable, t->Say(what + ": another finder answers differently");
                }
                const fl::Way &s = run.By(fl::WayChoice::Shortest), &q = run.By(fl::WayChoice::Quietest), &b = run.By(fl::WayChoice::Balanced);
                if (s.Found() && q.Found() && b.Found())
                    for (const fl::Way* other : {&s, &b})
                        if (q.watch.Patrols() > other->watch.Patrols() + 0.05 * std::max(0, other->jumps - q.jumps) + 1e-6) ++t->louder, t->Say(name + ": the quietest is not");
            }
        }
    }
}

void Report(const char* who, const Tally& t)
{
    std::printf("    %s: %d runs, %d ways, %d none (%d of them wrongly); dearer than mine %d, cheaper %d (most apart %.2g); shut %d, straight back %d, broken %d, bad turns %d, sum off %d, "
                "quietest louder %d, shortest not fewest %d, unstable %d; ties on the last flight %d; with turns %d, flights through a sun or planet %d, turns at a closed base %d\n",
                who, t.runs, t.ways, t.none, t.noneWrong, t.dear, t.cheap, t.most, t.shut, t.back, t.broken, t.badTurn, t.sumOff, t.louder, t.few, t.unstable, t.tied, t.turns, t.dangerous, t.atClosed);
    if (!t.first.empty()) std::printf("      the first: %s\n", t.first.c_str());
    CHECK_EQ(t.noneWrong + t.dear + t.cheap + t.shut + t.back + t.broken + t.badTurn + t.sumOff + t.louder + t.few + t.unstable, 0);
}

}  // namespace

TEST(c2opus_ways_against_one_search_over_flights)
{
    const fl::Index* const index = fulldata::Install();
    if (index == nullptr) return;
    fl::PatrolMap map;
    fl::LoadPatrols(*index, &map);
    for (size_t j = 0; j < index->universe.jumps.size(); ++j)
        CHECK(map.leaveAt[j] >= 0 && map.arriveAt[j] >= 0);

    Tally whole, gates, open;
    fl::TradeRules rules;
    Check(*index, map, rules, &whole);
    CHECK(whole.runs > 250);
    Report("the whole map", whole);
    rules.gatesOnly = true;
    Check(*index, map, rules, &gates);
    Report("gates only", gates);
    rules.gatesOnly = false;
    rules.avoidLocked = true;
    Check(*index, map, rules, &open);
    Report("without what is locked at the start", open);

    // Made-up pilots: every third faction hostile, in three ways; and every second station closed.
    Tally made;
    for (int which = 0; which < 3; ++which) {
        fl::Situation pilot;
        pilot.closedJumps.assign(index->universe.jumps.size(), 0);
        pilot.closedBases.assign(index->universe.bases.size(), 0);
        for (size_t b = 0; b < pilot.closedBases.size(); ++b) pilot.closedBases[b] = b % 2 == static_cast<size_t>(which % 2);
        for (size_t f = 0; f < index->factions.factions.size(); ++f)
            pilot.standing[fl::ToLower(index->factions.factions[f].nickname)] = f % 3 == static_cast<size_t>(which) ? -0.65 : 0.3;
        fl::TradeRules own;
        own.pilot = &pilot;
        own.closed = &pilot.closedJumps;
        own.avoidLocked = true;
        Check(*index, map, own, &made);
    }
    Report("three made-up pilots with enemies", made);

    std::filesystem::path folder;
    if (!fulldata::Saves(&folder)) return;
    Tally visited, all;
    for (const fl::CareerEntry& entry : fl::ReadCareer(folder, nullptr)) {
        const fl::Situation pilot = fl::MakeSituation(*index, entry.pilot);
        fl::Visited been;
        std::string error;
        CHECK(fl::LoadVisited(folder / entry.fileName, &been, &error));
        const fl::Known known = fl::MakeKnown(index->universe, been);
        fl::TradeRules own;
        own.pilot = &pilot;
        own.closed = &pilot.closedJumps;
        own.avoidLocked = true;
        Check(*index, map, own, &all);
        own.known = &known;
        Check(*index, map, own, &visited);
    }
    Report("every real save, the whole map", all);
    Report("every real save, what it has found", visited);
}
