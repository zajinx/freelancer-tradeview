// Check of the fixes to part 2 (standing and smuggling), by the Fable checker (c2-fable).
//
// The three ways of a run, on the real install, against a search that shares no code with WayFinder:
// label-correcting over the jumps instead of Dijkstra's order, the flights inside a system found from
// each place by its own search instead of Floyd and Warshall's table, "the same connection" told by the
// objects' names instead of by places. What a single flight is worth (who patrols beside it) is taken
// from Exposure::Along: that is the measure, and the measure is not what is checked here.
//
//   c2_ways_of_the_whole_map_are_the_least       every run of the whole map, nobody flying
//   c2_ways_of_real_pilots_are_the_least         every pair of dealers of every real save, visited and all
//   c2_ways_come_out_the_same_every_time         twice over, and with the x87 unit as Direct3D 8 leaves it
//   c2_open_runs_keep_to_bases_that_let_in       the page's open list against the save, by hand
//   c2_dump                                      writes what build\c2\scripts compare with the game's files
//                                                (only when C2_DUMP names a folder)
#include "testing.h"
#include "fulldata.h"

#include "fldata/flhash.h"
#include "fldata/ini_reader.h"
#include "fldata/savegame.h"
#include "fldata/smuggle.h"
#include "ui/black_market_model.h"

#include <algorithm>
#include <cfloat>
#include <cmath>
#include <cstdio>
#include <deque>
#include <fstream>
#include <limits>
#include <map>
#include <set>
#include <string>
#include <vector>

namespace {

namespace sm = tv::ui::smuggling;

constexpr double kNone = std::numeric_limits<double>::infinity();
constexpr double kSame = 1e-9;  // two costs this close are one

// The x87 unit as Direct3D 8 leaves it, for as long as this lives.
class GamesUnit {
public:
    GamesUnit()
    {
        _controlfp_s(&before_, 0, 0);
        unsigned now = 0;
        _controlfp_s(&now, _PC_24, _MCW_PC);
    }
    ~GamesUnit()
    {
        unsigned now = 0;
        _controlfp_s(&now, before_, _MCW_PC);
    }

private:
    unsigned before_ = 0;
};

struct Flyer {
    std::string file;
    fl::Pilot raw;
    fl::Situation pilot;
    fl::Known known;
};

const std::vector<Flyer>& Flyers(const fl::Index& index)
{
    static std::vector<Flyer> flyers;
    static bool read = false;
    if (read)
        return flyers;
    read = true;
    std::filesystem::path folder;
    if (!fulldata::Saves(&folder))
        return flyers;
    std::error_code ec;
    for (const std::filesystem::directory_entry& entry : std::filesystem::directory_iterator(folder, ec)) {
        if (!entry.is_regular_file(ec) || fl::ToLower(entry.path().extension().string()) != ".fl" || fl::ToLower(entry.path().filename().string()) == "restart.fl")
            continue;
        Flyer flyer;
        fl::Visited visited;
        std::string error;
        if (!fl::LoadPilot(entry.path(), &flyer.raw, &error) || !fl::LoadVisited(entry.path(), &visited, &error))
            continue;
        flyer.file = entry.path().filename().string();
        flyer.pilot = fl::MakeSituation(index, flyer.raw);
        flyer.known = fl::MakeKnown(index.universe, visited);
        flyers.push_back(std::move(flyer));
    }
    std::sort(flyers.begin(), flyers.end(), [](const Flyer& a, const Flyer& b) { return a.file < b.file; });
    return flyers;
}

const fl::PatrolMap& Patrols(const fl::Index& index)
{
    static fl::PatrolMap map;
    static bool loaded = false;
    if (!loaded) {
        fl::LoadPatrols(index, &map);
        loaded = true;
    }
    return map;
}

int At(const std::vector<int>& list, int i) { return i >= 0 && static_cast<size_t>(i) < list.size() ? list[static_cast<size_t>(i)] : -1; }

// --- the search of my own ------------------------------------------------------------------------------------

struct Flight {
    bool there = false;     // both ends are places of the system
    bool straight = false;  // flown past the trade lanes
    bool safe = false;
    double patrols = 0.0, seconds = 0.0;
    int notKnown = 0;
    double Cost() const { return patrols + fl::kNotKnownPatrols * notKnown + seconds * 1e-7; }
};

class Mine {
public:
    Mine(const fl::Index& index, const fl::PatrolMap& map, const fl::Exposure& exposure, const fl::TradeRules& rules)
        : index_(index), map_(map), exposure_(exposure), rules_(rules)
    {
        const fl::Universe& universe = index.universe;
        usable_.assign(universe.jumps.size(), 0);
        const bool ownList = rules.closed != nullptr && rules.closed->size() == universe.jumps.size();
        for (size_t j = 0; j < universe.jumps.size(); ++j) {
            const fl::Jump& jump = universe.jumps[j];
            bool open = true;
            if (rules.gatesOnly && jump.kind != fl::JumpKind::Gate)
                open = false;
            if (rules.avoidLocked && (ownList ? (*rules.closed)[j] != 0 : jump.locked))
                open = false;
            if (rules.known != nullptr && !rules.known->Jump(static_cast<int>(j)))
                open = false;
            usable_[j] = open ? 1 : 0;
        }
        lane_.resize(map.systems.size());
        quiet_.resize(map.systems.size());
        free_.resize(map.systems.size());
        for (size_t s = 0; s < map.systems.size(); ++s)
            Measure(s);
    }

    bool Usable(int jump) const { return jump >= 0 && static_cast<size_t>(jump) < usable_.size() && usable_[static_cast<size_t>(jump)] != 0; }

    // The same connection, the other way: `next` leaves by the object `came` let the ship out at, or lets
    // it out at the object `came` was.
    bool StraightBack(int came, int next) const
    {
        const fl::Universe& universe = index_.universe;
        const fl::Jump& a = universe.jumps[static_cast<size_t>(came)];
        const fl::Jump& b = universe.jumps[static_cast<size_t>(next)];
        if (b.from != a.to || b.to != a.from)
            return false;
        const std::string outA = ObjectAt(a.to, At(map_.arriveAt, came)), outB = ObjectAt(b.to, At(map_.arriveAt, next));
        return (!outA.empty() && fl::EqualsNoCase(outA, b.nickname)) || (!outB.empty() && fl::EqualsNoCase(outB, a.nickname));
    }

    // Where a way may turn: a connection of the system the pilot has found, or a base they have been to
    // whose owners are not hostile to them.
    bool MayTurnAt(int system, int place) const
    {
        const fl::Universe& universe = index_.universe;
        for (size_t j = 0; j < universe.jumps.size(); ++j)
            if (universe.jumps[j].from == system && At(map_.leaveAt, static_cast<int>(j)) == place && (rules_.known == nullptr || rules_.known->Jump(static_cast<int>(j))))
                return true;
        for (size_t b = 0; b < universe.bases.size(); ++b) {
            if (universe.bases[b].system != system || At(map_.baseAt, static_cast<int>(b)) != place)
                continue;
            if (rules_.known != nullptr && !rules_.known->Base(static_cast<int>(b)))
                continue;
            const int owner = index_.baseOwner[b];
            if (rules_.pilot != nullptr && owner >= 0 && rules_.pilot->Standing(index_.factions.factions[static_cast<size_t>(owner)].nickname) <= -0.6)
                continue;
            return true;
        }
        return false;
    }

    // One flight in one go, as the words of smuggle.h have it for this kind of way.
    Flight InOneGo(int system, int from, int to, fl::WayChoice kind) const
    {
        const size_t s = static_cast<size_t>(system);
        const size_t count = map_.systems[s].places.size();
        if (from < 0 || to < 0 || static_cast<size_t>(from) >= count || static_cast<size_t>(to) >= count) {
            Flight nowhere;
            nowhere.notKnown = 1;
            return nowhere;
        }
        const size_t i = static_cast<size_t>(from) * count + static_cast<size_t>(to);
        return kind == fl::WayChoice::Quietest ? quiet_[s][i] : lane_[s][i];
    }
    Flight Flown(int system, int from, int to, bool straight) const
    {
        const fl::SystemPatrols& patrols = map_.systems[static_cast<size_t>(system)];
        const fl::Passage* passage = patrols.Find(from, to, straight);
        Flight flight;
        if (passage == nullptr) {
            flight.notKnown = 1;
            return flight;
        }
        flight.there = true;
        flight.straight = straight;
        flight.safe = !passage->danger && passage->hullDamage < 1000.0;
        flight.patrols = from == to ? 0.0 : exposure_.Along(system, *passage).Patrols();
        flight.seconds = passage->openMetres / 320.0 + passage->laneMetres / 2500.0;
        flight.notKnown = patrols.known ? 0 : 1;
        return flight;
    }

    // From one place of a system to another by this kind of way: in one go, or (the quietest only) by way of
    // places where it may turn, each turn weighing a tenth of a patrol, every flight of it a safe one.
    double Inside(int system, int from, int to, fl::WayChoice kind, std::vector<int>* by = nullptr) const
    {
        if (by != nullptr)
            by->clear();
        const Flight direct = InOneGo(system, from, to, kind);
        if (kind != fl::WayChoice::Quietest || !direct.there || from == to)
            return direct.Cost();
        const size_t s = static_cast<size_t>(system);
        const size_t count = map_.systems[s].places.size();
        std::vector<double> least(count, kNone);
        std::vector<int> before(count, -1);
        std::vector<char> done(count, 0);
        least[static_cast<size_t>(from)] = 0.0;
        for (;;) {
            size_t here = count;
            for (size_t i = 0; i < count; ++i)
                if (!done[i] && least[i] < kNone && (here == count || least[i] < least[here]))
                    here = i;
            if (here == count)
                break;
            done[here] = 1;
            const bool first = static_cast<int>(here) == from;
            if (!first && (static_cast<int>(here) == to || !turns_[s][here]))
                continue;  // no going on from where it ends, or from where it may not turn
            for (size_t next = 0; next < count; ++next) {
                if (next == here || done[next])
                    continue;
                const Flight& flight = quiet_[s][here * count + next];
                if (!flight.there || !flight.safe)
                    continue;
                const double cost = least[here] + flight.Cost() + (first ? 0.0 : 0.1);
                if (cost < least[next]) {
                    least[next] = cost;
                    before[next] = static_cast<int>(here);
                }
            }
        }
        const double turning = least[static_cast<size_t>(to)];
        if (turning + kSame < direct.Cost()) {
            if (by != nullptr) {
                for (int at = before[static_cast<size_t>(to)]; at >= 0 && at != from; at = before[static_cast<size_t>(at)])
                    by->push_back(at);
                std::reverse(by->begin(), by->end());
            }
            return turning;
        }
        return direct.Cost();
    }

    // The fewest patrols there can be between two places, whatever it takes and at no price for a jump, a
    // turn or the time: what "quietest" would be if nothing but patrols counted.
    double FewestInside(int system, int from, int to) const
    {
        const size_t s = static_cast<size_t>(system);
        const size_t count = map_.systems[s].places.size();
        if (from < 0 || to < 0 || static_cast<size_t>(from) >= count || static_cast<size_t>(to) >= count)
            return 0.0;
        if (from == to)
            return 0.0;
        std::vector<double> least(count, kNone);
        std::vector<char> done(count, 0);
        least[static_cast<size_t>(from)] = 0.0;
        for (;;) {
            size_t here = count;
            for (size_t i = 0; i < count; ++i)
                if (!done[i] && least[i] < kNone && (here == count || least[i] < least[here]))
                    here = i;
            if (here == count)
                break;
            done[here] = 1;
            const bool first = static_cast<int>(here) == from;
            if (!first && !turns_[s][here])
                continue;
            for (size_t next = 0; next < count; ++next) {
                if (next == here || done[next])
                    continue;
                const double cost = least[here] + free_[s][here * count + next];
                if (cost < least[next])
                    least[next] = cost;
            }
        }
        return least[static_cast<size_t>(to)];
    }

    double PerJump(fl::WayChoice kind) const { return kind == fl::WayChoice::Shortest ? 1000.0 : kind == fl::WayChoice::Quietest ? 0.05 : 1.0; }

    struct Found {
        bool any = false;
        double cost = kNone;
        std::vector<int> low, high;  // the jumps, where several chains cost the same: the lowest and the highest
        double round = kNone;        // of a run inside one system: by going out and coming back in another way
        bool Tied() const { return low != high; }
    };

    // kind: one of the three; `fewest`: the patrols alone (see FewestInside).
    Found Search(int buyBase, int sellBase, fl::WayChoice kind, bool fewest = false) const
    {
        const fl::Universe& universe = index_.universe;
        Found found;
        const int start = universe.bases[static_cast<size_t>(buyBase)].system, end = universe.bases[static_cast<size_t>(sellBase)].system;
        const int first = At(map_.baseAt, buyBase), last = At(map_.baseAt, sellBase);
        const double perJump = fewest ? 0.0 : PerJump(kind);
        const auto inside = [&](int system, int from, int to) { return fewest ? FewestInside(system, from, to) : Inside(system, from, to, kind); };

        const size_t count = universe.jumps.size();
        std::vector<double> least(count, kNone);
        std::deque<int> waiting;
        std::vector<char> queued(count, 0);
        for (size_t j = 0; j < count; ++j) {
            if (!usable_[j] || universe.jumps[j].from != start)
                continue;
            least[j] = perJump + inside(start, first, At(map_.leaveAt, static_cast<int>(j)));
            waiting.push_back(static_cast<int>(j));
            queued[j] = 1;
        }
        const auto step = [&](int came, int next) {
            return perJump + inside(universe.jumps[static_cast<size_t>(came)].to, At(map_.arriveAt, came), At(map_.leaveAt, next));
        };
        while (!waiting.empty()) {
            const int came = waiting.front();
            waiting.pop_front();
            queued[static_cast<size_t>(came)] = 0;
            for (size_t next = 0; next < count; ++next) {
                if (!usable_[next] || universe.jumps[next].from != universe.jumps[static_cast<size_t>(came)].to || StraightBack(came, static_cast<int>(next)))
                    continue;
                const double cost = least[static_cast<size_t>(came)] + step(came, static_cast<int>(next));
                if (cost + 1e-13 < least[next]) {
                    least[next] = cost;
                    if (!queued[next]) {
                        waiting.push_back(static_cast<int>(next));
                        queued[next] = 1;
                    }
                }
            }
        }
        const auto arrive = [&](int jump) { return least[static_cast<size_t>(jump)] + inside(end, At(map_.arriveAt, jump), last); };
        double target = kNone;
        for (size_t j = 0; j < count; ++j)
            if (least[j] < kNone && universe.jumps[j].to == end)
                target = std::min(target, arrive(static_cast<int>(j)));
        if (start == end) {
            // Whether going out and coming back another way would be less is told apart from this.
            found.any = true;
            found.cost = inside(start, first, last);
            roundLess_ = target + kSame < found.cost;
            found.round = target;
            if (target == kNone)
                return found;
        } else {
            found.cost = target;
            if (found.cost == kNone)
                return found;
            found.any = true;
        }
        for (const bool highest : {false, true}) {
            std::vector<int>& chain = highest ? found.high : found.low;
            int at = -1;
            for (size_t j = 0; j < count; ++j)
                if (least[j] < kNone && universe.jumps[j].to == end && std::fabs(arrive(static_cast<int>(j)) - target) <= kSame && (at < 0 || highest))
                    at = static_cast<int>(j);
            while (at >= 0 && chain.size() <= count) {
                chain.push_back(at);
                int before = -1;
                bool fromBase = universe.jumps[static_cast<size_t>(at)].from == start &&
                                std::fabs(perJump + inside(start, first, At(map_.leaveAt, at)) - least[static_cast<size_t>(at)]) <= kSame;
                for (size_t j = 0; j < count; ++j) {
                    if (least[j] == kNone || universe.jumps[j].to != universe.jumps[static_cast<size_t>(at)].from || StraightBack(static_cast<int>(j), at))
                        continue;
                    if (std::fabs(least[j] + step(static_cast<int>(j), at) - least[static_cast<size_t>(at)]) <= kSame && (before < 0 || highest))
                        before = static_cast<int>(j);
                }
                // Straight off the base where that costs the same: the shorter chain is the lower one.
                at = fromBase && !highest ? -1 : before >= 0 ? before : -1;
                if (fromBase && highest && before < 0)
                    at = -1;
            }
            std::reverse(chain.begin(), chain.end());
        }
        return found;
    }
    bool RoundWasLess() const { return roundLess_; }

    // The flights between two places of a system, in words: in one go, and by the fewest patrols.
    std::string Explain(int system, int from, int to) const
    {
        const size_t s = static_cast<size_t>(system);
        const fl::SystemPatrols& patrols = map_.systems[s];
        const size_t count = patrols.places.size();
        if (from < 0 || to < 0 || static_cast<size_t>(from) >= count || static_cast<size_t>(to) >= count)
            return "(an end is no place)";
        const auto one = [&](int a, int b) {
            std::string text = patrols.places[static_cast<size_t>(a)].object + " > " + patrols.places[static_cast<size_t>(b)].object + ":";
            for (const bool straight : {false, true}) {
                const fl::Passage* passage = patrols.Find(a, b, straight);
                char line[200];
                if (passage == nullptr)
                    std::snprintf(line, sizeof(line), " %s none;", straight ? "straight" : "lane");
                else
                    std::snprintf(line, sizeof(line), " %s %.3f patrols, open %.0f m, lane %.0f m, %s, hull %.0f;", straight ? "straight" : "lane",
                                  exposure_.Along(system, *passage).Patrols(), passage->openMetres, passage->laneMetres, passage->danger ? "DANGER" : "no danger", passage->hullDamage);
                text += line;
            }
            return text;
        };
        std::string text = "in one go: " + one(from, to) + "\n";
        std::vector<double> least(count, kNone);
        std::vector<int> before(count, -1);
        std::vector<char> done(count, 0);
        least[static_cast<size_t>(from)] = 0.0;
        for (;;) {
            size_t here = count;
            for (size_t i = 0; i < count; ++i)
                if (!done[i] && least[i] < kNone && (here == count || least[i] < least[here]))
                    here = i;
            if (here == count)
                break;
            done[here] = 1;
            if (static_cast<int>(here) != from && !turns_[s][here])
                continue;
            for (size_t next = 0; next < count; ++next) {
                if (next == here || done[next])
                    continue;
                const double cost = least[here] + free_[s][here * count + next];
                if (cost < least[next]) {
                    least[next] = cost;
                    before[next] = static_cast<int>(here);
                }
            }
        }
        std::vector<int> places;
        for (int at = to; at >= 0; at = before[static_cast<size_t>(at)])
            places.push_back(at);
        std::reverse(places.begin(), places.end());
        for (size_t i = 0; i + 1 < places.size(); ++i)
            text += "          fewest: " + one(places[i], places[i + 1]) + "\n";
        return text;
    }

    // What a way of the product costs by the measure of its kind, worked out from its jumps and flights
    // alone. *wrong: what is not in order about it, empty if nothing is.
    double CostOf(const fl::Way& way, int buyBase, int sellBase, fl::WayChoice kind, std::string* wrong, double* patrols = nullptr) const
    {
        const fl::Universe& universe = index_.universe;
        const auto say = [&](const std::string& what) {
            if (wrong->empty())
                *wrong = what;
        };
        double cost = 0.0, seen = 0.0;
        int system = universe.bases[static_cast<size_t>(buyBase)].system, place = At(map_.baseAt, buyBase), came = -1;
        for (size_t l = 0; l < way.legs.size(); ++l) {
            const fl::WayLeg& leg = way.legs[l];
            if (leg.system != system) say("a leg is in another system than the jump before it leads to");
            if (leg.arriveBy != came) say("a leg does not arrive by the jump the one before it left by");
            const bool last = l + 1 == way.legs.size();
            if (last != (leg.leaveBy < 0)) say("only the last leg ends at the base");
            if (!last) {
                if (leg.leaveBy < 0 || static_cast<size_t>(leg.leaveBy) >= universe.jumps.size() || universe.jumps[static_cast<size_t>(leg.leaveBy)].from != system) {
                    say("a leg leaves by a jump that is not in its system");
                    return kNone;
                }
                if (!Usable(leg.leaveBy)) say("a jump is taken that is closed or not known: " + universe.jumps[static_cast<size_t>(leg.leaveBy)].nickname);
                if (came >= 0 && StraightBack(came, leg.leaveBy)) say("out and straight back by " + universe.jumps[static_cast<size_t>(leg.leaveBy)].nickname);
            }
            const int to = last ? At(map_.baseAt, sellBase) : At(map_.leaveAt, leg.leaveBy);
            double legPatrols = 0.0;
            if (leg.flights.empty()) {
                if (place >= 0 && to >= 0 && place != to) say("a leg has no flight though both its ends are places");
                cost += InOneGo(system, place, to, kind).Cost();
            } else {
                if (leg.flights.back().to != to) say("the flights of a leg do not end where the leg ends");
                int at = place;
                for (size_t f = 0; f < leg.flights.size(); ++f) {
                    const fl::WayLeg::Flight& flown = leg.flights[f];
                    const Flight flight = Flown(system, at, flown.to, flown.straight);
                    const Flight rule = InOneGo(system, at, flown.to, kind);
                    if (!flight.there) say("a flight between places that are not there");
                    if (flight.straight != rule.straight) say(kind == fl::WayChoice::Quietest ? "a flight is flown the other way than the rule of the quietest has it" : "a flight past the trade lanes on a way that goes by trade lane");
                    if (leg.flights.size() > 1 && !flight.safe) say("a way by turns has a flight that is not safe");
                    if (f + 1 < leg.flights.size() && !MayTurnAt(system, flown.to)) say("a turn at a place the pilot does not know or is not let near");
                    cost += flight.Cost() + (f > 0 ? 0.1 : 0.0);
                    legPatrols += flight.patrols;
                    at = flown.to;
                }
                if (std::fabs(legPatrols - leg.watch.Patrols()) > 1e-9) say("a leg's patrols are not those of its flights");
            }
            seen += legPatrols;
            if (!last) {
                cost += PerJump(kind);
                came = leg.leaveBy;
                system = universe.jumps[static_cast<size_t>(came)].to;
                place = At(map_.arriveAt, came);
            }
        }
        if (system != universe.bases[static_cast<size_t>(sellBase)].system) say("the way does not end in the system of the base");
        if (way.jumps + 1 != static_cast<int>(way.legs.size())) say("the number of jumps is not that of the legs");
        if (std::fabs(seen - way.watch.Patrols()) > 1e-9) say("the way's patrols are not those of its legs");
        if (patrols != nullptr)
            *patrols = seen;
        return cost;
    }

private:
    std::string ObjectAt(int system, int place) const
    {
        if (system < 0 || place < 0 || static_cast<size_t>(system) >= map_.systems.size() || static_cast<size_t>(place) >= map_.systems[static_cast<size_t>(system)].places.size())
            return std::string();
        return map_.systems[static_cast<size_t>(system)].places[static_cast<size_t>(place)].object;
    }

    void Measure(size_t s)
    {
        const int system = static_cast<int>(s);
        const size_t count = map_.systems[s].places.size();
        lane_[s].assign(count * count, Flight());
        quiet_[s].assign(count * count, Flight());
        free_[s].assign(count * count, 0.0);
        std::vector<char> turns(count, 0);
        for (size_t p = 0; p < count; ++p)
            turns[p] = MayTurnAt(system, static_cast<int>(p)) ? 1 : 0;
        turns_.push_back(std::move(turns));
        for (size_t a = 0; a < count; ++a) {
            for (size_t b = 0; b < count; ++b) {
                const Flight byLane = Flown(system, static_cast<int>(a), static_cast<int>(b), false);
                const Flight across = Flown(system, static_cast<int>(a), static_cast<int>(b), true);
                const fl::Passage* lane = map_.systems[s].Find(static_cast<int>(a), static_cast<int>(b), false);
                lane_[s][a * count + b] = byLane;
                // Past the trade lanes where there is one to pass, where that is safe, and where it spares a
                // tenth of a patrol or more.
                const bool leave = a != b && lane != nullptr && lane->laneMetres > 0.0 && across.safe && across.patrols + 0.1 <= byLane.patrols;
                quiet_[s][a * count + b] = leave ? across : byLane;
                free_[s][a * count + b] = a == b ? 0.0 : across.safe ? std::min(across.patrols, byLane.patrols) : byLane.patrols;
            }
        }
    }

    const fl::Index& index_;
    const fl::PatrolMap& map_;
    const fl::Exposure& exposure_;
    fl::TradeRules rules_;
    std::vector<char> usable_;
    std::vector<std::vector<Flight>> lane_, quiet_;
    std::vector<std::vector<double>> free_;
    std::vector<std::vector<char>> turns_;
    mutable bool roundLess_ = false;
};

struct Tally {
    int runs = 0, ways = 0, none = 0, noneWrongly = 0, least = 0, worse = 0, better = 0, broken = 0, tied = 0, tiedOther = 0;
    int roundLess = 0, sameSystem = 0, longerThanShortest = 0;
    double worstBy = 0.0, quietOver = 0.0, quietOverMost = 0.0;
    int quietWays = 0, quietOverTenth = 0, turns = 0;
    std::vector<std::string> said;
    std::vector<std::pair<double, std::string>> notes;  // what is worth a look, the weightiest first
    void Note(double weight, const std::string& what) { notes.push_back({weight, what}); }
    void Say(const std::string& what)
    {
        if (said.size() < 12)
            said.push_back(what);
    }
};

std::string Chain(const fl::Index& index, const std::vector<int>& jumps)
{
    std::string text;
    for (const int jump : jumps)
        text += (text.empty() ? "" : " > ") + index.universe.jumps[static_cast<size_t>(jump)].nickname;
    return text.empty() ? "(no jump)" : text;
}

std::vector<int> JumpsOf(const fl::Way& way)
{
    std::vector<int> jumps;
    for (const fl::WayLeg& leg : way.legs)
        if (leg.leaveBy >= 0)
            jumps.push_back(leg.leaveBy);
    return jumps;
}

// Every pair of dealers that makes a run, for all three kinds of way.
void CheckAll(const fl::Index& index, const fl::PatrolMap& map, const fl::TradeRules& rules, const std::string& who, Tally* tally)
{
    const fl::HopTable hops = fl::CountHops(index.universe, rules.Travel());
    for (const fl::Contraband& contraband : fl::FindContraband(index, rules)) {
        const fl::Exposure exposure(index, map, contraband.good, rules.pilot);
        const fl::WayFinder finder(index, exposure, rules);
        const Mine mine(index, map, exposure, rules);
        for (const fl::Dealer& seller : contraband.sellers) {
            const fl::WayFinder::From from[3] = {finder.AllFrom(seller.base, fl::WayChoice::Shortest), finder.AllFrom(seller.base, fl::WayChoice::Quietest),
                                                 finder.AllFrom(seller.base, fl::WayChoice::Balanced)};
            for (const fl::Dealer& buyer : contraband.buyers) {
                if (buyer.base == seller.base || buyer.price <= seller.price)
                    continue;
                ++tally->runs;
                const std::string run = who + " " + index.goodNames[static_cast<size_t>(contraband.good)] + " " + index.baseNames[static_cast<size_t>(seller.base)] + " to " +
                                        index.baseNames[static_cast<size_t>(buyer.base)];
                int shortest = -1;
                for (const fl::WayChoice kind : {fl::WayChoice::Shortest, fl::WayChoice::Quietest, fl::WayChoice::Balanced}) {
                    const fl::Way way = from[static_cast<size_t>(kind)].To(buyer.base);
                    const Mine::Found found = mine.Search(seller.base, buyer.base, kind);
                    const std::string name = run + ", " + sm::WayName(kind);
                    if (!way.Found()) {
                        ++tally->none;
                        if (found.any) {
                            ++tally->noneWrongly;
                            tally->Say(name + ": no way given, but there is one by " + Chain(index, found.low));
                        }
                        continue;
                    }
                    ++tally->ways;
                    std::string wrong;
                    double patrols = 0.0;
                    const double cost = mine.CostOf(way, seller.base, buyer.base, kind, &wrong, &patrols);
                    if (!wrong.empty()) {
                        ++tally->broken;
                        tally->Say(name + ": " + wrong);
                    }
                    if (!found.any) {
                        ++tally->better;
                        tally->Say(name + ": a way is given where my search finds none: " + Chain(index, JumpsOf(way)));
                        continue;
                    }
                    const bool same = index.universe.bases[static_cast<size_t>(seller.base)].system == index.universe.bases[static_cast<size_t>(buyer.base)].system;
                    if (same) {
                        ++tally->sameSystem;
                        if (mine.RoundWasLess()) {
                            ++tally->roundLess;
                            char by[96];
                            std::snprintf(by, sizeof(by), ": weighs %.3f staying in the system, %.3f by going out and back by ", found.cost, found.round);
                            tally->Note(found.cost - found.round, name + by + Chain(index, found.low) + "\n          " +
                                                                       mine.Explain(index.universe.bases[static_cast<size_t>(seller.base)].system, At(map.baseAt, seller.base), At(map.baseAt, buyer.base)));
                        }
                    }
                    if (cost > found.cost + kSame) {
                        ++tally->worse;
                        tally->worstBy = std::max(tally->worstBy, cost - found.cost);
                        char by[64];
                        std::snprintf(by, sizeof(by), "%.6f against %.6f", cost, found.cost);
                        tally->Say(name + ": costs " + by + "; given " + Chain(index, JumpsOf(way)) + "; least " + Chain(index, found.low));
                    } else if (cost < found.cost - kSame) {
                        ++tally->better;
                        char by[64];
                        std::snprintf(by, sizeof(by), "%.6f against %.6f", cost, found.cost);
                        tally->Say(name + ": costs less than the least I find, " + by + "; given " + Chain(index, JumpsOf(way)));
                    } else {
                        ++tally->least;
                    }
                    if (found.Tied()) {
                        ++tally->tied;
                        const std::vector<int> given = JumpsOf(way);
                        if (given != found.low && given != found.high)
                            ++tally->tiedOther;
                    }
                    if (kind == fl::WayChoice::Shortest) {
                        shortest = way.jumps;
                        const int fewest = hops.Count(index.universe.bases[static_cast<size_t>(seller.base)].system, index.universe.bases[static_cast<size_t>(buyer.base)].system);
                        if (way.jumps != fewest) {
                            ++tally->longerThanShortest;
                            tally->Say(name + ": " + std::to_string(way.jumps) + " jumps where " + std::to_string(fewest) + " would do");
                        }
                    }
                    if (kind == fl::WayChoice::Quietest) {
                        const Mine::Found fewest = mine.Search(seller.base, buyer.base, kind, true);
                        const double over = patrols - fewest.cost;
                        ++tally->quietWays;
                        tally->quietOver += over;
                        tally->quietOverMost = std::max(tally->quietOverMost, over);
                        if (over > 0.1) {
                            ++tally->quietOverTenth;
                            char by[96];
                            std::snprintf(by, sizeof(by), ": %.3f patrols, %d jumps; the fewest at any price %.3f", patrols, way.jumps, fewest.cost);
                            tally->Note(over, name + by + "; given " + Chain(index, JumpsOf(way)));
                        }
                        for (const fl::WayLeg& leg : way.legs)
                            tally->turns += leg.flights.empty() ? 0 : static_cast<int>(leg.flights.size()) - 1;
                        if (over < -kSame) {
                            ++tally->better;
                            tally->Say(name + ": fewer patrols than the fewest I find");
                        }
                    }
                    (void)shortest;
                }
            }
        }
    }
}

void Report(const char* who, const Tally& tally)
{
    std::printf("    %s: %d runs, %d ways (%d runs without a way, %d of them wrongly); least %d, worse %d (by up to %.6f), better than mine %d, not in order %d\n", who,
                tally.runs, tally.ways, tally.none, tally.noneWrongly, tally.least, tally.worse, tally.worstBy, tally.better, tally.broken);
    std::printf("      several chains of jumps cost the same in %d ways (the product took neither my lowest nor my highest in %d); shortest with more jumps than needed %d\n",
                tally.tied, tally.tiedOther, tally.longerThanShortest);
    std::printf("      quietest: %d ways, %d turns inside systems; patrols over the fewest there could be at any price: mean %.3f, most %.3f, over a tenth in %d\n",
                tally.quietWays, tally.turns, tally.quietWays > 0 ? tally.quietOver / tally.quietWays : 0.0, tally.quietOverMost, tally.quietOverTenth);
    std::printf("      runs inside one system: %d ways; going out and back in another way would weigh less in %d\n", tally.sameSystem, tally.roundLess);
    for (const std::string& line : tally.said)
        std::printf("      ! %s\n", line.c_str());
    std::vector<std::pair<double, std::string>> notes = tally.notes;
    std::stable_sort(notes.begin(), notes.end(), [](const std::pair<double, std::string>& a, const std::pair<double, std::string>& b) { return a.first > b.first; });
    for (size_t i = 0; i < notes.size() && i < 6; ++i)
        std::printf("      . %s\n", notes[i].second.substr(0, notes[i].second.find('\n')).c_str());
    const std::string folder = fulldata::Variable("C2_DUMP");
    if (!folder.empty()) {
        std::string name = who;
        for (char& c : name)
            if (c == ' ' || c == ',' || c == '\'')
                c = '-';
        std::ofstream out(std::filesystem::path(folder) / ("notes-" + name + ".txt"), std::ios::binary);
        for (const std::pair<double, std::string>& note : notes)
            out << note.second << '\n';
    }
}

fl::TradeRules RulesOf(const Flyer& flyer, bool visitedOnly)
{
    fl::TradeRules rules;
    rules.pilot = &flyer.pilot;
    rules.avoidLocked = true;
    rules.closed = &flyer.pilot.closedJumps;
    rules.known = visitedOnly ? &flyer.known : nullptr;
    return rules;
}

}  // namespace

TEST(c2_ways_of_the_whole_map_are_the_least)
{
    const fl::Index* index = fulldata::Install();
    if (index == nullptr)
        return;
    const fl::PatrolMap& map = Patrols(*index);
    Tally tally;
    CheckAll(*index, map, fl::TradeRules(), "nobody", &tally);
    Report("whole map, nobody flying", tally);
    CHECK(tally.runs >= 250);
    CHECK_EQ(tally.worse, 0);
    CHECK_EQ(tally.better, 0);
    CHECK_EQ(tally.broken, 0);
    CHECK_EQ(tally.noneWrongly, 0);
    CHECK_EQ(tally.longerThanShortest, 0);
}

TEST(c2_ways_of_real_pilots_are_the_least)
{
    const fl::Index* index = fulldata::Install();
    if (index == nullptr)
        return;
    const std::vector<Flyer>& flyers = Flyers(*index);
    if (flyers.empty())
        return;
    const fl::PatrolMap& map = Patrols(*index);
    Tally visited, all;
    for (const Flyer& flyer : flyers) {
        CheckAll(*index, map, RulesOf(flyer, true), flyer.file, &visited);
        CheckAll(*index, map, RulesOf(flyer, false), flyer.file + " (all)", &all);
    }
    std::printf("    %zu saves\n", flyers.size());
    Report("what each pilot has visited", visited);
    Report("everything shown, each pilot's locks and standings", all);
    for (const Tally* tally : {&visited, &all}) {
        CHECK_EQ(tally->worse, 0);
        CHECK_EQ(tally->better, 0);
        CHECK_EQ(tally->broken, 0);
        CHECK_EQ(tally->noneWrongly, 0);
        CHECK_EQ(tally->longerThanShortest, 0);
    }
    CHECK(all.ways > 1000);
}

TEST(c2_ways_come_out_the_same_every_time)
{
    const fl::Index* index = fulldata::Install();
    if (index == nullptr)
        return;
    const fl::PatrolMap& map = Patrols(*index);
    std::vector<fl::TradeRules> rules = {fl::TradeRules()};
    const std::vector<Flyer>& flyers = Flyers(*index);
    for (const Flyer& flyer : flyers)
        rules.push_back(RulesOf(flyer, false));
    int runs = 0, differ = 0, differOnGamesThread = 0, numbersDiffer = 0;
    std::string first;
    for (const fl::TradeRules& rule : rules) {
        for (const fl::Contraband& contraband : fl::FindContraband(*index, rule)) {
            const fl::Exposure exposure(*index, map, contraband.good, rule.pilot);
            const fl::WayFinder one(*index, exposure, rule);
            const fl::WayFinder other(*index, exposure, rule);
            std::vector<std::pair<int, int>> pairs;
            for (const fl::Dealer& seller : contraband.sellers)
                for (const fl::Dealer& buyer : contraband.buyers)
                    if (buyer.base != seller.base && buyer.price > seller.price)
                        pairs.push_back({seller.base, buyer.base});
            std::vector<fl::SmugglingRun> usual;
            for (const std::pair<int, int>& pair : pairs)
                usual.push_back(one.Plan(pair.first, pair.second));
            for (size_t i = 0; i < pairs.size(); ++i) {
                ++runs;
                const fl::SmugglingRun again = other.Plan(pairs[i].first, pairs[i].second);
                for (size_t kind = 0; kind < 3; ++kind)
                    if (!fl::SameWay(usual[i].ways[kind], again.ways[kind]))
                        ++differ;
            }
            {
                const GamesUnit unit;
                const fl::Exposure there(*index, map, contraband.good, rule.pilot);
                const fl::WayFinder finder(*index, there, rule);
                for (size_t i = 0; i < pairs.size(); ++i) {
                    const fl::SmugglingRun run = finder.Plan(pairs[i].first, pairs[i].second);
                    for (size_t kind = 0; kind < 3; ++kind) {
                        if (!fl::SameWay(usual[i].ways[kind], run.ways[kind])) {
                            ++differOnGamesThread;
                            if (first.empty())
                                first = index->baseNames[static_cast<size_t>(pairs[i].first)] + " to " + index->baseNames[static_cast<size_t>(pairs[i].second)] + ", " +
                                        sm::WayName(static_cast<fl::WayChoice>(kind));
                        } else if (usual[i].ways[kind].watch.law != run.ways[kind].watch.law || usual[i].ways[kind].watch.robbers != run.ways[kind].watch.robbers ||
                                   usual[i].ways[kind].watch.passed != run.ways[kind].watch.passed) {
                            ++numbersDiffer;
                        }
                    }
                }
            }
        }
    }
    std::printf("    %d runs of %zu pilots and nobody: made twice %d ways differ; on the game's thread setting %d ways differ, %d more differ in a number%s%s\n", runs,
                flyers.size(), differ, differOnGamesThread, numbersDiffer, first.empty() ? "" : "; first: ", first.c_str());
    CHECK(runs >= 250);
    CHECK_EQ(differ, 0);
    CHECK_EQ(differOnGamesThread, 0);
    CHECK_EQ(numbersDiffer, 0);
}

// The page's two lists against the save itself: a run is open only if both its bases would let this
// pilot in, worked out here from the standings and the save's list of what is locked.
TEST(c2_open_runs_keep_to_bases_that_let_in)
{
    const fl::Index* index = fulldata::Install();
    if (index == nullptr)
        return;
    const std::vector<Flyer>& flyers = Flyers(*index);
    if (flyers.empty())
        return;
    const fl::PatrolMap& map = Patrols(*index);
    const fl::Universe& universe = index->universe;
    int open = 0, shut = 0, openWrongly = 0, shutWrongly = 0, backWrongly = 0, backs = 0, closedStations = 0, savesWithClosed = 0;
    std::string first;
    for (const Flyer& flyer : flyers) {
        // Closed by the story: the save lists the object one docks with, by the number of its name.
        std::vector<char> closed(universe.bases.size(), 0);
        bool any = false;
        for (size_t b = 0; b < universe.bases.size(); ++b)
            for (const std::string& door : universe.bases[b].doors)
                if (flyer.raw.lockedGates.count(fl::CreateId(door)) != 0)
                    closed[b] = 1, any = true;
        savesWithClosed += any ? 1 : 0;
        for (const char c : closed)
            closedStations += c;
        const auto letsIn = [&](int base) {
            const int owner = index->baseOwner[static_cast<size_t>(base)];
            const double standing = owner < 0 ? 0.0 : flyer.pilot.Standing(index->factions.factions[static_cast<size_t>(owner)].nickname);
            return closed[static_cast<size_t>(base)] == 0 && standing > -0.6;
        };
        const auto aboard = [&](int good) {
            for (const fl::Situation::Load& load : flyer.pilot.cargo)
                if (load.good == good && load.count > 0)
                    return true;
            return false;
        };
        for (const bool visitedOnly : {true, false}) {
            const sm::Asker asker = sm::MakeAsker(*index, &map, visitedOnly ? &flyer.known : nullptr, &flyer.pilot);
            const sm::Offers offers = sm::FindOffers(asker);
            for (const bool isOpen : {true, false}) {
                for (const fl::RunOffer& run : isOpen ? offers.open : offers.closed) {
                    const int buy = run.run.buyBase, sell = run.run.sellBase;
                    const bool can = (letsIn(buy) || flyer.pilot.base == buy) && (letsIn(sell) || (flyer.pilot.base == sell && aboard(run.run.good)));
                    (isOpen ? open : shut)++;
                    if (isOpen && !can) {
                        ++openWrongly;
                        if (first.empty())
                            first = flyer.file + ": " + index->baseNames[static_cast<size_t>(buy)] + " to " + index->baseNames[static_cast<size_t>(sell)];
                    }
                    if (!isOpen && can)
                        ++shutWrongly;
                    if (run.backUnits > 0) {
                        ++backs;
                        // Back to where it began: that base has to let the pilot in again, and there has to be a way.
                        fl::TradeRules rules = asker.rules;
                        const int hopsBack = fl::CountHops(universe, rules.Travel()).Count(universe.bases[static_cast<size_t>(sell)].system, universe.bases[static_cast<size_t>(buy)].system);
                        if (!letsIn(buy) || hopsBack < 0)
                            ++backWrongly;
                    }
                }
            }
        }
    }
    std::printf("    %zu saves, %d of them with stations the story has closed (%d stations in all): %d open runs (%d wrongly), %d shut (%d wrongly), %d loads for the way back (%d wrongly)%s%s\n",
                flyers.size(), savesWithClosed, closedStations, open, openWrongly, shut, shutWrongly, backs, backWrongly, first.empty() ? "" : "; first: ", first.c_str());
    CHECK(open + shut > 0);
    CHECK_EQ(openWrongly, 0);
    CHECK_EQ(shutWrongly, 0);
    CHECK_EQ(backWrongly, 0);
}

TEST(c2_dump)
{
    const std::string folder = fulldata::Variable("C2_DUMP");
    if (folder.empty()) {
        testing::Skip("C2_DUMP is not set");
        return;
    }
    const fl::Index* index = fulldata::Install();
    if (index == nullptr)
        return;
    const fl::PatrolMap& map = Patrols(*index);
    const fl::Universe& universe = index->universe;
    const auto nick = [&](int faction) { return fl::ToLower(index->factions.factions[static_cast<size_t>(faction)].nickname); };
    {
        std::ofstream out(std::filesystem::path(folder) / "stretches.tsv", std::ios::binary);
        for (size_t s = 0; s < map.systems.size(); ++s) {
            for (const fl::PatrolStretch& stretch : map.systems[s].stretches) {
                out << fl::ToLower(universe.systems[s].nickname) << '\t' << stretch.path << '\t' << stretch.metresPerPatrol << '\t';
                for (size_t i = 0; i < stretch.flownBy.size(); ++i)
                    out << (i ? ";" : "") << nick(stretch.flownBy[i].faction) << ':' << stretch.flownBy[i].part;
                out << '\n';
            }
        }
    }
    {
        std::ofstream out(std::filesystem::path(folder) / "doors.tsv", std::ios::binary);
        for (const fl::Base& base : universe.bases) {
            out << fl::ToLower(base.nickname) << '\t';
            for (size_t i = 0; i < base.doors.size(); ++i)
                out << (i ? ";" : "") << fl::ToLower(base.doors[i]);
            out << '\n';
        }
    }
    {
        std::ofstream out(std::filesystem::path(folder) / "saves.tsv", std::ios::binary);
        for (const Flyer& flyer : Flyers(*index)) {
            out << flyer.file << '\t' << flyer.raw.mission << '\t' << (flyer.pilot.base >= 0 ? fl::ToLower(universe.bases[static_cast<size_t>(flyer.pilot.base)].nickname) : std::string("-")) << '\t';
            bool first = true;
            for (size_t b = 0; b < universe.bases.size(); ++b)
                if (flyer.pilot.Closed(static_cast<int>(b))) {
                    out << (first ? "" : ";") << fl::ToLower(universe.bases[b].nickname);
                    first = false;
                }
            out << '\t';
            first = true;
            for (const uint32_t id : flyer.raw.lockedGates) {
                out << (first ? "" : ";") << id;
                first = false;
            }
            out << '\n';
        }
    }
    {
        // Every straight flight between two places: what build\c2\scripts\zones.py works out again.
        std::ofstream out(std::filesystem::path(folder) / "straight.tsv", std::ios::binary);
        out.precision(10);
        for (size_t s = 0; s < map.systems.size(); ++s) {
            const fl::SystemPatrols& system = map.systems[s];
            for (size_t a = 0; a < system.places.size(); ++a)
                for (size_t b = 0; b < system.places.size(); ++b) {
                    const fl::Passage* passage = system.Find(static_cast<int>(a), static_cast<int>(b), true);
                    if (a == b || passage == nullptr)
                        continue;
                    out << fl::ToLower(universe.systems[s].nickname) << '\t' << fl::ToLower(system.places[a].object) << '\t' << fl::ToLower(system.places[b].object) << '\t'
                        << system.places[a].at.x << '\t' << system.places[a].at.y << '\t' << system.places[a].at.z << '\t' << system.places[b].at.x << '\t'
                        << system.places[b].at.y << '\t' << system.places[b].at.z << '\t' << (passage->danger ? 1 : 0) << '\t' << passage->hullDamage << '\t'
                        << passage->openMetres << '\n';
                }
        }
    }
    {
        std::ofstream out(std::filesystem::path(folder) / "warnings.txt", std::ios::binary);
        for (const std::string& warning : map.warnings)
            out << warning << '\n';
        int unknown = 0;
        for (const fl::SystemPatrols& system : map.systems)
            unknown += system.known ? 0 : 1;
        out << "systems not known: " << unknown << '\n';
    }
    CHECK(!map.systems.empty());
}
