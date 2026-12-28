// Check of the fixes to part 2 (standing and smuggling), by the Fable checker (c2-fable): the edges
// of the Black Market's model, tried on the real install with made-up pilots, each in another way than
// the fixer's own tests (other bases, other owners, the boundary values, the hold not empty).
//
//   c2_docked_where_the_owners_turned_hostile        every base that buys contraband, at -0.60 and beside it
//   c2_a_new_load_is_not_offered_to_where_the_pilot_will_be_turned_away   the same with one unit aboard
//   c2_docked_at_a_station_the_story_has_closed      runs, loads for the way back, Trade Routes
//   c2_no_load_home_where_the_way_home_is_shut       the jumps out of the last system closed
//   c2_what_could_not_be_read_is_never_called_quiet  a system blanked, only marked, one end of a jump gone
//   c2_where_it_pays_names_a_base_that_is_shut       the good's own page, real saves
#include "testing.h"
#include "fulldata.h"

#include "fldata/ini_reader.h"
#include "fldata/routes.h"
#include "fldata/savegame.h"
#include "fldata/smuggle.h"
#include "ui/black_market_model.h"

#include <algorithm>
#include <cstdio>
#include <set>
#include <string>
#include <vector>

namespace {

namespace sm = tv::ui::smuggling;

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

// Somebody nobody minds, with money and a hold, docked at `base` (or in space in `system`).
fl::Situation Somebody(const fl::Index& index, int base, int system = -1)
{
    fl::Situation pilot;
    pilot.closedJumps.assign(index.universe.jumps.size(), 0);
    pilot.closedBases.assign(index.universe.bases.size(), 0);
    pilot.base = base;
    pilot.system = base >= 0 ? index.universe.bases[static_cast<size_t>(base)].system : system;
    pilot.money = 400000.0;
    pilot.hold = 80;
    pilot.rank = 38;
    return pilot;
}

std::string OwnerNick(const fl::Index& index, int base)
{
    const int owner = index.baseOwner[static_cast<size_t>(base)];
    return owner < 0 ? std::string() : fl::ToLower(index.factions.factions[static_cast<size_t>(owner)].nickname);
}

std::string Said(const std::vector<sm::Phrase>& words)
{
    std::string text;
    for (const sm::Phrase& phrase : words)
        text += (text.empty() ? "" : " | ") + phrase.text;
    return text;
}
bool Has(const std::string& text, const char* part) { return text.find(part) != std::string::npos; }

std::string RunName(const fl::Index& index, int good, int from, int to)
{
    return index.goodNames[static_cast<size_t>(good)] + ", " + index.baseNames[static_cast<size_t>(from)] + " > " + index.baseNames[static_cast<size_t>(to)];
}

// The bases that take a contraband good, with the good.
std::vector<std::pair<int, int>> Buyers(const fl::Index& index)
{
    std::vector<std::pair<int, int>> list;
    for (const fl::Contraband& good : fl::FindContraband(index, fl::TradeRules()))
        for (const fl::Dealer& buyer : good.buyers)
            if (index.baseOwner[static_cast<size_t>(buyer.base)] >= 0)
                list.push_back({buyer.base, good.good});
    return list;
}

}  // namespace

// The fixer's test docks at Planet Manhattan. Here: every base that takes contraband, whoever owns it,
// at the boundary itself (-0.60 is hostile), a hair on either side of it, and at the story's -1.00.
TEST(c2_docked_where_the_owners_turned_hostile)
{
    const fl::Index* index = fulldata::Install();
    if (index == nullptr)
        return;
    const fl::PatrolMap& map = Patrols(*index);
    int bases = 0, openToIt = 0, picked = 0, unwarned = 0, wronglyShut = 0, wronglyOpen = 0, cannotBuyInside = 0;
    std::set<std::string> owners;
    std::string first;
    std::set<int> seen;
    for (const std::pair<int, int>& buyer : Buyers(*index)) {
        const int base = buyer.first;
        if (!seen.insert(base).second)
            continue;
        ++bases;
        owners.insert(OwnerNick(*index, base));
        for (const double standing : {-0.6, -0.6000001, -1.0, -0.5999999}) {
            fl::Situation pilot = Somebody(*index, base);
            pilot.standing[OwnerNick(*index, base)] = standing;
            const sm::Asker asker = sm::MakeAsker(*index, &map, nullptr, &pilot);
            const bool hostile = standing <= -0.6;
            if (!sm::TakesIn(asker, base))
                ++cannotBuyInside;  // inside, the pilot can always buy
            if (sm::TakesLoad(asker, base) == hostile)
                ++(hostile ? wronglyOpen : wronglyShut);
            if (standing != -0.6)
                continue;
            const sm::Offers offers = sm::FindOffers(asker);
            for (const fl::RunOffer& run : offers.open)
                if (run.run.sellBase == base) {
                    ++openToIt;
                    if (first.empty())
                        first = RunName(*index, run.run.good, run.run.buyBase, base);
                }
            // Picked by hand, from the three cheapest places that take the pilot in.
            for (const fl::Contraband& good : offers.goods) {
                int tried = 0;
                for (const fl::Dealer& seller : good.sellers) {
                    fl::RunOffer run;
                    if (tried >= 3 || seller.base == base || seller.refusal.Any() || !sm::TakesIn(asker, seller.base) || !sm::FindRun(asker, good.good, seller.base, base, &run) ||
                        run.offer.sellPrice <= run.offer.buyPrice)
                        continue;
                    ++tried;
                    ++picked;
                    const std::string said = Said(sm::RunWords(asker, run));
                    if (!Has(said, "turns you away once you have left")) {
                        ++unwarned;
                        if (first.empty())
                            first = RunName(*index, good.good, seller.base, base) + ": " + said;
                    }
                    if (run.backUnits > 0 && run.run.buyBase == base)
                        ++unwarned;  // never reached: the run ends at the base, it does not begin there
                }
            }
        }
    }
    std::printf("    docked at each of %d bases of %zu owners, the owners hostile: %d runs to the base listed as open; %d picked by hand, %d of them without the warning; "
                "the boundary: %d wrongly open, %d wrongly shut, %d times no buying inside%s%s\n",
                bases, owners.size(), openToIt, picked, unwarned, wronglyOpen, wronglyShut, cannotBuyInside, first.empty() ? "" : "; first: ", first.c_str());
    CHECK(bases >= 20);
    CHECK(picked >= 20);
    CHECK_EQ(openToIt, 0);
    CHECK_EQ(unwarned, 0);
    CHECK_EQ(wronglyOpen, 0);
    CHECK_EQ(wronglyShut, 0);
    CHECK_EQ(cannotBuyInside, 0);
}

// The exception of the fix: docked at the base with the good aboard, the run counts as open, because what
// is aboard can be sold. But the page then offers a whole new load for the same run ("A load of 80
// costs ...") and says nowhere in the run's words that the base will not take the pilot back.
TEST(c2_a_new_load_is_not_offered_to_where_the_pilot_will_be_turned_away)
{
    const fl::Index* index = fulldata::Install();
    if (index == nullptr)
        return;
    const fl::PatrolMap& map = Patrols(*index);
    int cases = 0, listedOpen = 0, newLoads = 0, unwarned = 0, closedCases = 0, closedUnwarned = 0;
    std::string first;
    for (const std::pair<int, int>& buyer : Buyers(*index)) {
        const int base = buyer.first, good = buyer.second;
        for (const bool byStory : {false, true}) {
            fl::Situation pilot = Somebody(*index, base);
            if (byStory)
                pilot.closedBases[static_cast<size_t>(base)] = 1;
            else
                pilot.standing[OwnerNick(*index, base)] = -0.75;
            pilot.cargo.push_back({good, 1});
            pilot.cargoUnits = index->goodVolumes[static_cast<size_t>(good)];
            const sm::Asker asker = sm::MakeAsker(*index, &map, nullptr, &pilot);
            const sm::Offers offers = sm::FindOffers(asker);
            for (const fl::RunOffer& run : offers.open)
                listedOpen += run.run.sellBase == base && run.run.good == good ? 1 : 0;
            const auto found = std::find_if(offers.goods.begin(), offers.goods.end(), [good](const fl::Contraband& one) { return one.good == good; });
            if (found == offers.goods.end())
                continue;
            int tried = 0;
            for (const fl::Dealer& seller : found->sellers) {
                fl::RunOffer run;
                if (tried >= 2 || seller.base == base || seller.refusal.Any() || !sm::TakesIn(asker, seller.base) || !sm::FindRun(asker, good, seller.base, base, &run) ||
                    run.offer.sellPrice <= run.offer.buyPrice)
                    continue;
                ++tried;
                ++(byStory ? closedCases : cases);
                if (run.units <= 0)
                    continue;
                ++newLoads;
                const std::string said = Said(sm::RunWords(asker, run));
                const bool warned = Has(said, "once you have left") || Has(said, "turns you away") || Has(said, "cannot dock");
                if (!warned) {
                    ++(byStory ? closedUnwarned : unwarned);
                    if (first.empty())
                        first = std::string(byStory ? "closed by the story, " : "owners at -0.75, ") + RunName(*index, good, seller.base, base) + ": " + said;
                }
            }
        }
    }
    std::printf("    docked with one unit aboard at a base that will not take the pilot back: %d runs to it are listed as open; of %d runs picked by hand (%d hostile, %d closed by "
                "the story) that offer a new load, %d and %d say nothing of it%s%s\n",
                listedOpen, newLoads, cases, closedCases, unwarned, closedUnwarned, first.empty() ? "" : "\n      first: ", first.c_str());
    CHECK(newLoads > 0);
    CHECK_EQ(unwarned, 0);
    CHECK_EQ(closedUnwarned, 0);
}

// A station the story has closed, with the pilot inside it and outside it.
TEST(c2_docked_at_a_station_the_story_has_closed)
{
    const fl::Index* index = fulldata::Install();
    if (index == nullptr)
        return;
    const fl::PatrolMap& map = Patrols(*index);
    const fl::Universe& universe = index->universe;
    std::set<int> stations;
    for (const fl::Contraband& good : fl::FindContraband(*index, fl::TradeRules())) {
        for (const fl::Dealer& seller : good.sellers)
            stations.insert(seller.base);
        for (const fl::Dealer& buyer : good.buyers)
            if (stations.size() < 40)
                stations.insert(buyer.base);
    }
    int tried = 0, openFrom = 0, openTo = 0, backTo = 0, shutUnworded = 0, outsideFrom = 0, outsideTo = 0, outsideBack = 0;
    int routesTo = 0, routesFrom = 0, roundTrips = 0, routesOutside = 0, legsBackTo = 0;
    std::string first, firstRound;
    for (const int base : stations) {
        ++tried;
        for (const bool inside : {true, false}) {
            fl::Situation pilot = Somebody(*index, inside ? base : -1, universe.bases[static_cast<size_t>(base)].system);
            pilot.closedBases[static_cast<size_t>(base)] = 1;
            const sm::Asker asker = sm::MakeAsker(*index, &map, nullptr, &pilot);
            const sm::Offers offers = sm::FindOffers(asker);
            for (const fl::RunOffer& run : offers.open) {
                if (run.run.buyBase == base)
                    ++(inside ? openFrom : outsideFrom);
                if (run.run.sellBase == base) {
                    ++(inside ? openTo : outsideTo);
                    if (first.empty())
                        first = RunName(*index, run.run.good, run.run.buyBase, base);
                }
                if (run.backUnits > 0 && run.run.buyBase == base)
                    ++(inside ? backTo : outsideBack);
            }
            for (const fl::RunOffer& run : offers.closed) {
                if (run.run.buyBase != base && run.run.sellBase != base)
                    continue;
                const std::string said = Said(sm::RunWords(asker, run));
                const bool ends = run.run.sellBase == base;
                const char* const want = inside && ends ? "is closed by the story for now: once you have left, you cannot dock again" : "is closed by the story for now: you cannot dock there";
                if (!Has(said, want)) {
                    ++shutUnworded;
                    if (first.empty())
                        first = RunName(*index, run.run.good, run.run.buyBase, run.run.sellBase) + ": " + said;
                }
                if (run.backUnits > 0 && run.run.buyBase == base)
                    ++(inside ? backTo : outsideBack);
            }
            // Trade Routes, by the same pilot.
            for (const bool round : {false, true}) {
                fl::RouteQuery query;
                query.cargo = pilot.hold;
                query.credits = pilot.money;
                query.avoidLocked = true;
                query.closed = &pilot.closedJumps;
                query.pilot = &pilot;
                query.skipHostile = true;
                query.roundTrip = round;
                query.limit = 100000;
                for (const fl::Route& route : fl::FindRoutes(*index, query)) {
                    const bool from = route.out.buyBase == base, to = route.out.sellBase == base;
                    if (to || (route.hasBack && route.back.buyBase == base))
                        ++(inside ? routesTo : routesOutside);
                    if (from && !inside)
                        ++routesOutside;
                    if (route.hasBack && route.back.sellBase == base)
                        ++legsBackTo;
                    if (from && inside && !round)
                        ++routesFrom;
                    if (from && inside && round) {
                        ++roundTrips;
                        if (firstRound.empty())
                            firstRound = index->baseNames[static_cast<size_t>(base)] + " > " + index->baseNames[static_cast<size_t>(route.out.sellBase)] + ", " +
                                         std::to_string(route.out.jumps) + " jumps out, counted as " + std::to_string(route.jumps) + " with the way back";
                    }
                }
            }
        }
    }
    std::printf("    %d stations, each closed by the story in turn. Docked inside: %d open runs begin there, %d end there, %d loads for the way back to it; closed runs "
                "without the right words %d. Outside: %d open runs begin there, %d end there, %d loads back%s%s\n",
                tried, openFrom, openTo, backTo, shutUnworded, outsideFrom, outsideTo, outsideBack, first.empty() ? "" : "; first: ", first.c_str());
    std::printf("    Trade Routes: docked inside, %d one-way routes begin there, %d routes sell there or load there for the way back, %d loads are carried back to it; "
                "%d round trips begin there%s%s; from outside %d routes use it\n",
                routesFrom, routesTo, legsBackTo, roundTrips, firstRound.empty() ? "" : " (", firstRound.empty() ? "" : (firstRound + ")").c_str(), routesOutside);
    CHECK(tried >= 20);
    CHECK(openFrom > 0);  // inside, the pilot can buy and go
    CHECK_EQ(openTo, 0);
    CHECK_EQ(backTo, 0);
    CHECK_EQ(shutUnworded, 0);
    CHECK_EQ(outsideFrom, 0);
    CHECK_EQ(outsideTo, 0);
    CHECK_EQ(outsideBack, 0);
    CHECK(routesFrom > 0);
    CHECK_EQ(routesTo, 0);
    CHECK_EQ(legsBackTo, 0);
    CHECK_EQ(routesOutside, 0);
    // A round trip that begins at the closed station ends at a door that stays shut.
    CHECK_EQ(roundTrips, 0);
}

// The fixer's test closes a way on the made-up install. Here: the real map, and every jump out of the
// system a run ends in closed for the pilot (the way in stays open: each direction has its own lock).
TEST(c2_no_load_home_where_the_way_home_is_shut)
{
    const fl::Index* index = fulldata::Install();
    if (index == nullptr)
        return;
    const fl::PatrolMap& map = Patrols(*index);
    const fl::Universe& universe = index->universe;
    fl::Situation free = Somebody(*index, -1, universe.FindSystem("Li01"));
    const sm::Offers before = sm::FindOffers(sm::MakeAsker(*index, &map, nullptr, &free));
    int tried = 0, hadLoad = 0, stillLoad = 0, noWayThere = 0, picked = 0, pickedLoad = 0;
    std::set<int> systems;
    for (const fl::RunOffer& run : before.open) {
        const int from = universe.bases[static_cast<size_t>(run.run.buyBase)].system, to = universe.bases[static_cast<size_t>(run.run.sellBase)].system;
        if (run.backUnits <= 0 || from == to || !systems.insert(to).second)
            continue;
        ++hadLoad;
        fl::Situation pilot = free;
        for (size_t j = 0; j < universe.jumps.size(); ++j)
            if (universe.jumps[j].from == to)
                pilot.closedJumps[j] = 1;
        const sm::Asker asker = sm::MakeAsker(*index, &map, nullptr, &pilot);
        const sm::Offers offers = sm::FindOffers(asker);
        for (const std::vector<fl::RunOffer>* list : {&offers.open, &offers.closed})
            for (const fl::RunOffer& now : *list) {
                if (universe.bases[static_cast<size_t>(now.run.sellBase)].system != to || universe.bases[static_cast<size_t>(now.run.buyBase)].system == to)
                    continue;
                ++tried;
                stillLoad += now.backUnits > 0 ? 1 : 0;
            }
        fl::RunOffer again;
        if (sm::FindRun(asker, run.run.good, run.run.buyBase, run.run.sellBase, &again)) {
            ++picked;
            pickedLoad += again.backUnits > 0 ? 1 : 0;
            noWayThere += again.run.By(fl::WayChoice::Shortest).Found() ? 0 : 1;
        }
    }
    std::printf("    %d runs with a load for the way back, each into another system; with every jump out of that system closed: %d runs listed into it, %d still with a load "
                "back; picked by hand %d, %d with a load back, %d without a way there\n",
                hadLoad, tried, stillLoad, picked, pickedLoad, noWayThere);
    CHECK(hadLoad >= 2);
    CHECK(picked >= 2);
    CHECK_EQ(stillLoad, 0);
    CHECK_EQ(pickedLoad, 0);
    CHECK_EQ(noWayThere, 0);
}

namespace {

enum class Gap { NoFile, OnlyMarked, NoArrival, NoDeparture };

// The real map with something missing, as the reader leaves it when a file cannot be read.
fl::PatrolMap Without(const fl::Index& index, const fl::PatrolMap& map, Gap gap, int which)
{
    fl::PatrolMap less = map;
    const fl::Universe& universe = index.universe;
    switch (gap) {
    case Gap::NoFile:
        less.systems[static_cast<size_t>(which)] = fl::SystemPatrols();
        less.systems[static_cast<size_t>(which)].known = false;
        for (size_t j = 0; j < universe.jumps.size(); ++j) {
            if (universe.jumps[j].from == which)
                less.leaveAt[j] = -1;
            if (universe.jumps[j].to == which)
                less.arriveAt[j] = -1;
        }
        for (size_t b = 0; b < universe.bases.size(); ++b)
            if (universe.bases[b].system == which)
                less.baseAt[b] = -1;
        break;
    case Gap::OnlyMarked:
        less.systems[static_cast<size_t>(which)].known = false;
        break;
    case Gap::NoArrival:
        less.arriveAt[static_cast<size_t>(which)] = -1;
        break;
    case Gap::NoDeparture:
        less.leaveAt[static_cast<size_t>(which)] = -1;
        break;
    }
    less.warnings.push_back("made up for the test");
    return less;
}

struct Unread {
    int ways = 0, touched = 0, heavy = 0, called = 0, counted = 0, worded = 0, quietWords = 0, runWords = 0, runsTouched = 0, worthIt = 0;
    int quietThrough = 0, quietThroughBefore = 0, lost = 0;
    std::string first;
};

// Every run of the whole map on the map with a gap. `touches`: whether a leg of a way is one of which
// something is not known.
template <typename Touches>
Unread LookAt(const fl::Index& index, const fl::PatrolMap& whole, const fl::PatrolMap& less, const Touches& touches)
{
    Unread out;
    const fl::TradeRules rules;
    const sm::Asker asker = sm::MakeAsker(index, &less, nullptr, nullptr);
    for (const fl::Contraband& contraband : fl::FindContraband(index, rules)) {
        const fl::Exposure full(index, whole, contraband.good, nullptr), gapped(index, less, contraband.good, nullptr);
        const fl::WayFinder before(index, full, rules), finder(index, gapped, rules);
        for (const fl::Dealer& seller : contraband.sellers)
            for (const fl::Dealer& buyer : contraband.buyers) {
                if (buyer.base == seller.base || buyer.price <= seller.price)
                    continue;
                const fl::SmugglingRun was = before.Plan(seller.base, buyer.base), run = finder.Plan(seller.base, buyer.base);
                bool runTouched = false;
                for (const fl::WayChoice kind : {fl::WayChoice::Shortest, fl::WayChoice::Quietest, fl::WayChoice::Balanced}) {
                    const fl::Way& way = run.By(kind);
                    const fl::Way& old = was.By(kind);
                    if (old.Found() && !way.Found())
                        ++out.lost;
                    if (!way.Found())
                        continue;
                    ++out.ways;
                    bool any = false, anyBefore = false;
                    for (size_t l = 0; l < way.legs.size(); ++l) {
                        if (!touches(way.legs[l]))
                            continue;
                        any = true;
                        const std::string said = Said(sm::LegWords(asker, run, kind, l));
                        if (way.legs[l].watch.notKnown == 0 || !(Has(said, "could not be read") || Has(said, "is not known"))) {
                            ++out.worded;
                            if (out.first.empty())
                                out.first = RunName(index, contraband.good, seller.base, buyer.base) + ", " + sm::WayName(kind) + ", in " + index.systemNames[static_cast<size_t>(way.legs[l].system)] + ": " + said;
                        }
                        if (Has(said, "No patrol that looks for it comes near"))
                            ++out.quietWords;
                    }
                    for (const fl::WayLeg& leg : old.legs)
                        anyBefore = anyBefore || touches(leg);
                    if (kind == fl::WayChoice::Quietest) {
                        out.quietThrough += any ? 1 : 0;
                        out.quietThroughBefore += anyBefore ? 1 : 0;
                    }
                    if (!any)
                        continue;
                    ++out.touched;
                    runTouched = runTouched || kind == fl::WayChoice::Balanced;
                    const std::string count = sm::AboutPatrols(way.watch);
                    // Not known, unless what is known of it is enough to call it heavily watched as it is.
                    const fl::WatchLevel level = way.watch.Level();
                    out.heavy += level == fl::WatchLevel::HeavilyWatched ? 1 : 0;
                    if (way.watch.notKnown == 0 || level == fl::WatchLevel::Quiet || level == fl::WatchLevel::Watched || sm::LevelTone(level) == sm::Tone::Good ||
                        (level == fl::WatchLevel::NotKnown && std::string(sm::LevelName(level)) != "not known") ||
                        (level == fl::WatchLevel::HeavilyWatched && fl::LevelAt(way.watch.ChanceOfScan()) != fl::WatchLevel::HeavilyWatched)) {
                        ++out.called;
                        if (out.first.empty())
                            out.first = RunName(index, contraband.good, seller.base, buyer.base) + ", " + sm::WayName(kind) + ": called " + sm::LevelName(way.watch.Level());
                    }
                    if (!(count == "not known" || Has(count, " or more")))
                        ++out.counted;
                }
                if (runTouched && out.runsTouched < 40) {
                    ++out.runsTouched;
                    fl::RunOffer offer;
                    if (!sm::FindRun(asker, contraband.good, seller.base, buyer.base, &offer) || !Has(Said(sm::RunWords(asker, offer)), "could not be read"))
                        ++out.runWords;
                    out.worthIt += offer.WorthIt() ? 1 : 0;
                }
            }
    }
    return out;
}

void Tell(const char* what, const Unread& u)
{
    std::printf("    %s: %d ways, %d of them through it (quietest: %d, with everything read %d), %d ways lost; called heavily watched on what is known alone %d, called quiet or watched %d, a plain count %d, "
                "legs without the words %d, legs called unwatched %d; %d runs, without the run's warning %d, still said to pay %d%s%s\n",
                what, u.ways, u.touched, u.quietThrough, u.quietThroughBefore, u.lost, u.heavy, u.called, u.counted, u.worded, u.quietWords, u.runsTouched, u.runWords, u.worthIt,
                u.first.empty() ? "" : "\n      first: ", u.first.c_str());
}

}  // namespace

// The fixer's tests use the made-up install with a file taken away. Here the real map, with one system
// after another blanked as an unreadable file leaves it, then only marked as not known (an encounter
// file missing), then with one end of a much used jump gone.
TEST(c2_what_could_not_be_read_is_never_called_quiet)
{
    const fl::Index* index = fulldata::Install();
    if (index == nullptr)
        return;
    const fl::PatrolMap& map = Patrols(*index);
    const fl::Universe& universe = index->universe;
    CHECK(sm::MakeAsker(*index, &map, nullptr, nullptr).WaysKnown());

    // The systems and the jumps most ways go through.
    std::vector<int> through(universe.systems.size(), 0), by(universe.jumps.size(), 0);
    const fl::TradeRules rules;
    for (const fl::Contraband& contraband : fl::FindContraband(*index, rules)) {
        const fl::Exposure exposure(*index, map, contraband.good, nullptr);
        const fl::WayFinder finder(*index, exposure, rules);
        for (const fl::Dealer& seller : contraband.sellers)
            for (const fl::Dealer& buyer : contraband.buyers)
                if (buyer.base != seller.base && buyer.price > seller.price)
                    for (const fl::WayLeg& leg : finder.Find(seller.base, buyer.base, fl::WayChoice::Quietest).legs) {
                        ++through[static_cast<size_t>(leg.system)];
                        if (leg.leaveBy >= 0)
                            ++by[static_cast<size_t>(leg.leaveBy)];
                    }
    }
    std::vector<int> systems(universe.systems.size()), jumps(universe.jumps.size());
    for (size_t i = 0; i < systems.size(); ++i)
        systems[i] = static_cast<int>(i);
    for (size_t i = 0; i < jumps.size(); ++i)
        jumps[i] = static_cast<int>(i);
    std::stable_sort(systems.begin(), systems.end(), [&](int a, int b) { return through[static_cast<size_t>(a)] > through[static_cast<size_t>(b)]; });
    std::stable_sort(jumps.begin(), jumps.end(), [&](int a, int b) { return by[static_cast<size_t>(a)] > by[static_cast<size_t>(b)]; });

    int called = 0, counted = 0, worded = 0, quietWords = 0, runWords = 0, preferred = 0, touched = 0, lost = 0;
    for (size_t i = 0; i < 3 && i < systems.size(); ++i) {
        const int system = systems[i];
        const auto inIt = [system](const fl::WayLeg& leg) { return leg.system == system; };
        for (const Gap gap : {Gap::NoFile, Gap::OnlyMarked}) {
            const fl::PatrolMap less = Without(*index, map, gap, system);
            CHECK(sm::MakeAsker(*index, &less, nullptr, nullptr).WaysKnown());
            const Unread u = LookAt(*index, map, less, inIt);
            Tell((index->systemNames[static_cast<size_t>(system)] + (gap == Gap::NoFile ? ", its file unread" : ", only marked as not known")).c_str(), u);
            called += u.called, counted += u.counted, worded += u.worded, quietWords += u.quietWords, runWords += u.runWords, touched += u.touched, lost += u.lost;
            preferred += u.quietThrough > u.quietThroughBefore ? 1 : 0;
        }
    }
    for (size_t i = 0; i < 2 && i < jumps.size(); ++i) {
        const int jump = jumps[i];
        const fl::PatrolMap noArrival = Without(*index, map, Gap::NoArrival, jump), noDeparture = Without(*index, map, Gap::NoDeparture, jump);
        const Unread a = LookAt(*index, map, noArrival, [jump](const fl::WayLeg& leg) { return leg.arriveBy == jump; });
        const Unread d = LookAt(*index, map, noDeparture, [jump](const fl::WayLeg& leg) { return leg.leaveBy == jump; });
        Tell((universe.jumps[static_cast<size_t>(jump)].nickname + ", where it lets the ship out not in the files").c_str(), a);
        Tell((universe.jumps[static_cast<size_t>(jump)].nickname + ", its own object not in the files").c_str(), d);
        for (const Unread* u : {&a, &d}) {
            called += u->called, counted += u->counted, worded += u->worded, quietWords += u->quietWords, runWords += u->runWords, touched += u->touched, lost += u->lost;
            preferred += u->quietThrough > u->quietThroughBefore ? 1 : 0;
        }
    }
    CHECK(touched > 100);
    CHECK_EQ(called, 0);
    CHECK_EQ(counted, 0);
    CHECK_EQ(worded, 0);
    CHECK_EQ(quietWords, 0);
    CHECK_EQ(runWords, 0);
    CHECK_EQ(preferred, 0);  // what is not known is never what the quietest way would rather take
    CHECK_EQ(lost, 0);
}

// The good's own page says "Where it pays: buy at ..., sell at ..." from Contraband::buyBase and
// sellBase. With the page's rules these are picked without asking whether the bases let the pilot in.
TEST(c2_where_it_pays_names_a_base_that_is_shut)
{
    const fl::Index* index = fulldata::Install();
    if (index == nullptr)
        return;
    std::filesystem::path folder;
    if (!fulldata::Saves(&folder))
        return;
    const fl::PatrolMap& map = Patrols(*index);
    int saves = 0, goods = 0, closed = 0, hostile = 0, unsaid = 0;
    std::string first;
    std::error_code ec;
    for (const std::filesystem::directory_entry& entry : std::filesystem::directory_iterator(folder, ec)) {
        if (!entry.is_regular_file(ec) || fl::ToLower(entry.path().extension().string()) != ".fl" || fl::ToLower(entry.path().filename().string()) == "restart.fl")
            continue;
        fl::Pilot raw;
        std::string error;
        if (!fl::LoadPilot(entry.path(), &raw, &error))
            continue;
        ++saves;
        const fl::Situation pilot = fl::MakeSituation(*index, raw);
        const sm::Asker asker = sm::MakeAsker(*index, &map, nullptr, &pilot);  // everything shown
        for (const fl::Contraband& good : fl::FindContraband(*index, asker.rules)) {
            if (good.sellBase < 0)
                continue;
            ++goods;
            const bool shut = pilot.Closed(good.buyBase) || pilot.Closed(good.sellBase);
            const bool turned = !shut && (!sm::TakesIn(asker, good.buyBase) || !sm::TakesLoad(asker, good.sellBase));
            closed += shut ? 1 : 0;
            hostile += turned ? 1 : 0;
            const sm::Ends ends = sm::WhereItPays(asker, good);
            const bool said = std::any_of(ends.words.begin(), ends.words.end(), [](const sm::Phrase& phrase) { return phrase.tone == sm::Tone::Bad || phrase.tone == sm::Tone::Warning; });
            unsaid += (ends.buyBase != good.buyBase || ends.sellBase != good.sellBase || said != turned) ? 1 : 0;
            if ((shut || turned) && first.empty())
                first = entry.path().filename().string() + ": " + RunName(*index, good.good, good.buyBase, good.sellBase) + (shut ? " (closed by the story)" : " (owners hostile)");
        }
    }
    std::printf("    %d saves, everything shown: of %d goods' best runs, %d name a station the story has closed and %d one whose owners turn the pilot away%s%s\n", saves, goods,
                closed, hostile, first.empty() ? "" : "; first: ", first.c_str());
    CHECK(goods > 0);
    CHECK_EQ(closed, 0);
    CHECK_EQ(unsaid, 0);
}
