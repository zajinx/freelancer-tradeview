// Where a ship can land on a real install, and that nothing the program offers to fly ends anywhere else. See fulldata.h.
#include "fixture_saves.h"
#include "fulldata.h"

#include "fldata/contraband.h"
#include "fldata/exposure.h"
#include "fldata/landing.h"
#include "fldata/pilot.h"
#include "fldata/repplan.h"
#include "fldata/reprules.h"
#include "fldata/routes.h"
#include "fldata/savegame.h"
#include "fldata/smuggle.h"

#include <algorithm>
#include <cstdio>
#include <string>
#include <vector>

namespace {

using fl::Landing;

std::vector<int> Bases(const fl::Index& index, Landing landing)
{
    std::vector<int> bases;
    for (size_t i = 0; i < index.universe.bases.size(); ++i)
        if (fl::LandingAt(index, nullptr, static_cast<int>(i)) == landing)
            bases.push_back(static_cast<int>(i));
    return bases;
}

fl::RouteQuery Everything()
{
    fl::RouteQuery query;
    query.cargo = 100;
    query.credits = 12345.0;
    query.limit = 10000000;
    return query;
}

// The install as it was reckoned with before anything was known of docks.
fl::Index WithoutTheRule(const fl::Index& index)
{
    fl::Index copy = index;
    for (fl::Base& base : copy.universe.bases)
        base.docks |= fl::Dock::NotKnown;
    return copy;
}

}  // namespace

TEST(full_landing_which_bases_are_shut)
{
    const fl::Index* index = fulldata::Install();
    if (index == nullptr)
        return;
    const std::vector<int> moorings = Bases(*index, Landing::WrongDock), nowhere = Bases(*index, Landing::NoWayIn);
    for (const std::vector<int>* const list : {&moorings, &nowhere})
        for (const int base : *list) {
            const fl::Base& one = index->universe.bases[static_cast<size_t>(base)];
            std::printf("    %s: %s, %s (%s)\n", list == &moorings ? "moorings only" : "nothing leads to it", one.nickname.c_str(),
                        index->baseNames[static_cast<size_t>(base)].c_str(), index->systemNames[static_cast<size_t>(one.system)].c_str());
        }
    std::printf("    %zu bases: %zu open, %zu with moorings only, %zu nothing leads to\n", index->universe.bases.size(),
                Bases(*index, Landing::Open).size(), moorings.size(), nowhere.size());
    CHECK_EQ(moorings.size(), size_t(15));
    CHECK_EQ(nowhere.size(), size_t(16));
    for (const int base : moorings)
        CHECK_EQ(index->baseNames[static_cast<size_t>(base)], std::string("Asteroid Miner"));
    for (const char* const one : {"Li01_04_Base", "Li01_05_Base", "Li01_15_Base", "Li04_06_Base", "Rh02_07_Base", "Iw02_03_Base", "St01_02_Base", "St02_01_Base",
                                  "St03b_01_Base", "Br05_02_Base", "Bw01_01_Base", "Bw01_05_Base", "Intro1_Base", "Intro2_Base", "Intro3_Base", "Intro4_Base"}) {
        const int base = index->universe.FindBase(one);
        CHECK(base >= 0 && fl::LandingAt(*index, nullptr, base) == Landing::NoWayIn);
    }
    // Nothing had to be taken as open for want of knowing.
    CHECK(std::none_of(index->universe.bases.begin(), index->universe.bases.end(), [](const fl::Base& base) { return (base.docks & fl::Dock::NotKnown) != 0; }));

    // Two stations that are called miners and are not: they have berths.
    for (const char* const name : {"Gas Miner Naha", "Gas Miner Ogashawa"}) {
        const auto at = std::find(index->baseNames.begin(), index->baseNames.end(), name);
        CHECK(at != index->baseNames.end());
        if (at != index->baseNames.end())
            CHECK(fl::CanLand(*index, nullptr, static_cast<int>(at - index->baseNames.begin())));
    }
}

TEST(full_landing_every_ship_for_sale_uses_berths_and_nothing_else)
{
    const fl::Index* index = fulldata::Install();
    if (index == nullptr)
        return;
    size_t sold = 0;
    for (const fl::Good& good : index->goods.goods) {
        if (good.category != fl::GoodCategory::ShipHull)
            continue;
        const int ship = index->goods.FindShip(good.ship);
        CHECK(ship >= 0);
        if (ship < 0)
            continue;
        ++sold;
        CHECK_EQ(index->goods.ships[static_cast<size_t>(ship)].docks, static_cast<unsigned>(fl::Dock::Berth));
    }
    std::printf("    %zu ships for sale\n", sold);
    CHECK(sold > 0);
}

TEST(full_landing_no_route_ends_where_no_ship_can_land)
{
    const fl::Index* index = fulldata::Install();
    if (index == nullptr)
        return;
    const fl::Index before = WithoutTheRule(*index);
    for (const bool roundTrip : {false, true}) {
        fl::RouteQuery query = Everything();
        query.roundTrip = roundTrip;
        const std::vector<fl::Route> then = fl::FindRoutes(before, query), now = fl::FindRoutes(*index, query);
        const auto shut = [index](const fl::Route& route) { return !fl::CanLand(*index, nullptr, route.out.buyBase) || !fl::CanLand(*index, nullptr, route.out.sellBase); };
        const auto of = [index](const std::vector<fl::Route>& routes, size_t i) {
            const fl::Leg& leg = routes[i].out;
            return index->goodNames[static_cast<size_t>(leg.good)] + ", " + index->baseNames[static_cast<size_t>(leg.buyBase)] + " to " +
                   index->baseNames[static_cast<size_t>(leg.sellBase)] + ", " + std::to_string(static_cast<long long>(routes[i].profit));
        };
        const auto ended = std::count_if(then.begin(), then.end(), shut);
        std::printf("    %s, hold 100, 12,345 credits: %zu before, %zu now; %td ended at one of the 31 bases\n", roundTrip ? "round trips" : "routes", then.size(), now.size(), ended);
        CHECK(!then.empty() && !now.empty());
        if (then.empty() || now.empty())
            continue;
        std::printf("    the best before: %s\n    the best now: %s\n", of(then, 0).c_str(), of(now, 0).c_str());
        CHECK(ended > 0);
        CHECK(std::none_of(now.begin(), now.end(), shut));
        if (!roundTrip)
            CHECK_EQ(now.size(), then.size() - static_cast<size_t>(ended));  // no other route is gone, and none is new
        for (const char* const name : {"Gas Miner Naha", "Gas Miner Ogashawa"})
            CHECK(std::any_of(now.begin(), now.end(), [&](const fl::Route& route) {
                return index->baseNames[static_cast<size_t>(route.out.buyBase)] == name || index->baseNames[static_cast<size_t>(route.out.sellBase)] == name;
            }));
    }
}

// The same for the made-up pilot of the window runs, with the settings the page has for a pilot.
TEST(full_landing_the_routes_of_a_pilot)
{
    const fl::Index* index = fulldata::Install();
    if (index == nullptr)
        return;
    const fl::Index before = WithoutTheRule(*index);
    fl::Pilot raw;
    std::string error;
    CHECK(fl::LoadPilot(FixtureSaves() / "log-now.fl", &raw, &error));
    const fl::Situation pilot = fl::MakeSituation(*index, raw);
    for (const bool skipHostile : {false, true}) {
        fl::RouteQuery query = Everything();
        query.pilot = &pilot;
        query.closed = &pilot.closedJumps;
        query.avoidLocked = true;
        query.skipHostile = skipHostile;
        const std::vector<fl::Route> then = fl::FindRoutes(before, query), now = fl::FindRoutes(*index, query);
        std::printf("    hold 100, 12,345 credits, locked gates avoided%s: %zu routes before, %zu now\n", skipHostile ? ", hostile bases skipped" : "", then.size(), now.size());
        CHECK(now.size() < then.size() && !now.empty());
        CHECK(std::none_of(now.begin(), now.end(), [&](const fl::Route& route) {
            return !fl::CanLand(*index, &pilot, route.out.buyBase) || !fl::CanLand(*index, &pilot, route.out.sellBase);
        }));
    }
}

TEST(full_landing_no_run_ends_where_no_ship_can_land)
{
    const fl::Index* index = fulldata::Install();
    if (index == nullptr)
        return;
    fl::PatrolMap map;
    fl::LoadPatrols(*index, &map);
    const fl::Index before = WithoutTheRule(*index);
    fl::RunQuery query;
    query.hold = 100;
    query.credits = 12345.0;
    query.limit = 100000;
    const auto count = [&](const fl::Index& one, size_t* dealers) {
        *dealers = 0;
        for (const fl::Contraband& good : fl::FindContraband(one, {}))
            for (const fl::Dealer& dealer : good.buyers)
                *dealers += !fl::CanLand(*index, nullptr, dealer.base);
    };
    size_t then = 0, now = 0;
    count(before, &then);
    count(*index, &now);
    const std::vector<fl::RunOffer> runs = fl::BestRuns(*index, map, {}, query, nullptr);
    std::printf("    contraband: %zu dealers no ship can get to before, %zu now; %zu runs\n", then, now, runs.size());
    CHECK_EQ(now, size_t(0));
    CHECK(!runs.empty());
    for (const fl::RunOffer& run : runs)
        CHECK(fl::CanLand(*index, nullptr, run.run.buyBase) && fl::CanLand(*index, nullptr, run.run.sellBase));
}

TEST(full_landing_no_way_leads_where_no_ship_can_land)
{
    const fl::Index* index = fulldata::Install();
    if (index == nullptr)
        return;
    fl::RepRules rules;
    fl::LoadRepRules(index->files.dataDir, index->factions, index->universe, &rules);
    fl::Situation pilot;
    pilot.system = index->universe.FindSystem("Li01");
    pilot.money = 1.0e6;
    pilot.closedJumps.assign(index->universe.jumps.size(), 0);
    size_t places = 0, shut = 0;
    for (size_t faction = 0; faction < index->factions.factions.size(); ++faction) {
        fl::RepQuery query;
        query.faction = static_cast<int>(faction);
        query.pilot = &pilot;
        const fl::RepPlan plan = fl::PlanStanding(*index, rules, query);
        for (const fl::RepWay* const way : {&plan.bribe, &plan.jobs})
            for (const fl::RepPlace& place : way->places) {
                ++places;
                shut += !fl::CanLand(*index, nullptr, place.base);
            }
    }
    size_t people = 0;
    for (const fl::RepBase& base : rules.bases)
        people += !fl::CanLand(*index, nullptr, base.base);
    std::printf("    %zu bribes and jobs offered over all factions, %zu of them where no ship can land; the files have people at %zu such bases\n", places, shut, people);
    CHECK(places > 0);
    CHECK_EQ(shut, size_t(0));
}

// The pilot of every save has landed everywhere they have been: the rule must not shut out a base a save says was landed on
// but for what the story does.
TEST(full_landing_every_base_a_save_names_is_open_or_the_story_s)
{
    const fl::Index* index = fulldata::Install();
    std::filesystem::path saves;
    if (index == nullptr || !fulldata::Saves(&saves))
        return;
    size_t landed = 0;
    std::vector<int> odd;
    for (const auto& entry : std::filesystem::directory_iterator(saves)) {
        if (entry.path().extension() != ".fl")
            continue;
        fl::Visited visited;
        std::string error;
        if (!fl::LoadVisited(entry.path(), &visited, &error))
            continue;
        const fl::Known known = fl::MakeKnown(index->universe, visited);
        for (size_t i = 0; i < index->universe.bases.size(); ++i)
            if (known.Base(static_cast<int>(i))) {
                ++landed;
                if (!fl::CanLand(*index, nullptr, static_cast<int>(i)) && std::find(odd.begin(), odd.end(), static_cast<int>(i)) == odd.end())
                    odd.push_back(static_cast<int>(i));
            }
    }
    std::printf("    %zu landings remembered in the saves; at bases the rule shuts out:%s", landed, odd.empty() ? " none\n" : "\n");
    for (const int base : odd) {
        std::printf("      %s, %s\n", index->universe.bases[static_cast<size_t>(base)].nickname.c_str(), index->baseNames[static_cast<size_t>(base)].c_str());
        CHECK(fl::LandingAt(*index, nullptr, base) == Landing::NoWayIn);  // never one with moorings only
    }
    CHECK(landed > 0);
}
