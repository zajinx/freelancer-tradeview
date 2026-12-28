// The three ways past the patrols, whom to square, and the runs worth flying. On the made-up
// install under tests/fixtures/smuggle, where from Sa01 to Sd01
//   by way of Sb01 is 2 jumps and 2.23 patrols (test_exposure works those out),
//   by way of Sc01 and Sf01 is 3 jumps and 0.63,
//   by way of Se01, Sg01 and Sf01 is 4 jumps and none.
#include "testing.h"
#include "fixtures/smuggle/install.h"

#include "fldata/smuggle.h"

#include <algorithm>
#include <cmath>

using namespace smuggle_install;

namespace {

const fl::PatrolMap& Patrols()
{
    static fl::PatrolMap map;
    static bool loaded = false;
    if (!loaded) {
        fl::LoadPatrols(Made(), &map);
        loaded = true;
    }
    return map;
}

fl::SmugglingRun Plan(const fl::TradeRules& rules, const char* good = "commodity_spice", const char* from = "Sa01_01_Base",
                      const char* to = "Sd01_01_Base")
{
    const fl::Exposure exposure(Made(), Patrols(), Good(good), rules.pilot);
    return fl::WayFinder(Made(), exposure, rules).Plan(Base(from), Base(to));
}

std::string Written(const fl::Way& way)
{
    std::string text;
    for (const int system : way.Systems())
        text += (text.empty() ? "" : " ") + Made().universe.systems[static_cast<size_t>(system)].nickname;
    return text;
}

const fl::ToSquare* Find(const fl::Way& way, const char* faction)
{
    for (const fl::ToSquare& one : way.toSquare)
        if (one.faction == Faction(faction))
            return &one;
    return nullptr;
}

std::vector<char> Closed(std::initializer_list<const char*> jumps)
{
    std::vector<char> closed(Made().universe.jumps.size(), 0);
    for (const char* jump : jumps)
        closed[static_cast<size_t>(Jump(jump))] = 1;
    return closed;
}

}  // namespace

TEST(smuggle_finds_three_ways)
{
    const fl::SmugglingRun run = Plan({});
    CHECK_EQ(run.good, Good("commodity_spice"));
    const fl::Way& shortest = run.By(fl::WayChoice::Shortest);
    const fl::Way& quietest = run.By(fl::WayChoice::Quietest);
    const fl::Way& balanced = run.By(fl::WayChoice::Balanced);
    CHECK_EQ(Written(shortest), std::string("Sa01 Sb01 Sd01"));
    CHECK_EQ(shortest.jumps, 2);
    CHECK_NEAR(shortest.watch.law, 2.0 + 5000.0 / 32550.0, 1e-4);
    CHECK_NEAR(shortest.watch.robbers, 2500.0 / 32550.0, 1e-4);
    CHECK(shortest.watch.Level() == fl::WatchLevel::HeavilyWatched);
    CHECK_EQ(Written(balanced), std::string("Sa01 Sc01 Sf01 Sd01"));
    CHECK_EQ(balanced.jumps, 3);
    CHECK_NEAR(balanced.watch.Patrols(), 0.6332, 1e-3);
    CHECK(balanced.watch.Level() == fl::WatchLevel::Watched);
    CHECK_EQ(Written(quietest), std::string("Sa01 Se01 Sg01 Sf01 Sd01"));
    CHECK_EQ(quietest.jumps, 4);
    CHECK_NEAR(quietest.watch.Patrols(), 0.0, 1e-9);
    CHECK(quietest.watch.Level() == fl::WatchLevel::Quiet);
    CHECK(!fl::SameWay(shortest, balanced) && !fl::SameWay(balanced, quietest));
    CHECK(fl::SameWay(shortest, shortest));
}

TEST(smuggle_tells_each_leg_of_a_way)
{
    const fl::Situation pilot;
    fl::TradeRules rules;
    rules.pilot = &pilot;
    const fl::Way way = Plan(rules).By(fl::WayChoice::Shortest);
    CHECK_EQ(way.legs.size(), size_t(3));
    if (way.legs.size() != 3)
        return;
    CHECK_EQ(way.legs[0].arriveBy, -1);
    CHECK_EQ(way.legs[0].leaveBy, Jump("Sa01_to_Sb01"));
    CHECK_EQ(way.legs[1].arriveBy, Jump("Sa01_to_Sb01"));
    CHECK_EQ(way.legs[1].leaveBy, Jump("Sb01_to_Sd01"));
    CHECK_EQ(way.legs[2].leaveBy, -1);
    CHECK(way.legs[2].danger);  // a star between the gate and the base
    CHECK(way.legs[0].seen.empty() && way.legs[2].seen.empty());
    CHECK_NEAR(way.legs[1].laneMetres, 100000.0, 0.01);
    CHECK(!way.legs[1].straight);
    CHECK_EQ(way.legs[1].seen.size(), size_t(3));
    if (way.legs[1].seen.size() != 3)
        return;
    CHECK_EQ(way.legs[1].seen[0].who.faction, Faction("law_n_grp"));
    CHECK(way.legs[1].seen[0].meeting == fl::Meeting::Scans && way.legs[1].seen[0].announces);
    CHECK_EQ(way.legs[1].seen[2].who.faction, Faction("fc_rob_grp"));
    CHECK(!way.legs[1].seen[2].announces);
}

TEST(smuggle_obeys_closed_connections)
{
    // Only the patrolled system is left: the shortest way takes its lane, the quietest flies past
    // it, which spares a fifth of a patrol.
    const std::vector<char> closed = Closed({"Sa01_to_Sc01", "Sa01_to_Se01"});
    fl::TradeRules rules;
    rules.avoidLocked = true;
    rules.closed = &closed;
    const fl::SmugglingRun run = Plan(rules);
    CHECK_EQ(Written(run.By(fl::WayChoice::Quietest)), std::string("Sa01 Sb01 Sd01"));
    CHECK(run.By(fl::WayChoice::Quietest).legs.size() == 3 && run.By(fl::WayChoice::Quietest).legs[1].straight);
    CHECK(run.By(fl::WayChoice::Shortest).legs.size() == 3 && !run.By(fl::WayChoice::Shortest).legs[1].straight);
    CHECK_NEAR(run.By(fl::WayChoice::Quietest).watch.law, 1.0 + 27500.0 / 32550.0, 1e-4);
    CHECK(!fl::SameWay(run.By(fl::WayChoice::Quietest), run.By(fl::WayChoice::Shortest)));
    CHECK(fl::SameWay(run.By(fl::WayChoice::Balanced), run.By(fl::WayChoice::Shortest)));

    rules.avoidLocked = false;  // the list then says nothing
    CHECK_EQ(Written(Plan(rules).By(fl::WayChoice::Quietest)), std::string("Sa01 Se01 Sg01 Sf01 Sd01"));
    rules.gatesOnly = true;
    CHECK_EQ(Written(Plan(rules).By(fl::WayChoice::Quietest)), std::string("Sa01 Sb01 Sd01"));
}

TEST(smuggle_keeps_to_known_connections)
{
    fl::Known known;
    known.systems.assign(Made().universe.systems.size(), 1);
    known.bases.assign(Made().universe.bases.size(), 1);
    known.jumps.assign(Made().universe.jumps.size(), 1);
    known.jumps[static_cast<size_t>(Jump("Sa01_to_Se01"))] = 0;
    fl::TradeRules rules;
    rules.known = &known;
    CHECK_EQ(Written(Plan(rules).By(fl::WayChoice::Quietest)), std::string("Sa01 Sc01 Sf01 Sd01"));
    known.jumps.assign(Made().universe.jumps.size(), 0);
    const fl::SmugglingRun none = Plan(rules);
    for (const fl::Way& way : none.ways)
        CHECK(!way.Found() && way.jumps == 0);
}

// Si01: two bases 40 km apart, a patrol path across the straight line between them (5,000 m of it within
// reach, half a patrol), and a hole and a third base 30 km to either side.
TEST(smuggle_turns_at_another_place_of_the_system)
{
    const auto plan = [](const fl::TradeRules& rules) { return Plan(rules, "commodity_spice", "Si01_01_Base", "Si01_02_Base"); };
    const auto place = [](const fl::Way& way) -> std::string {
        if (way.legs.size() != 1 || way.legs[0].flights.size() != 2)
            return "no turn";
        const std::vector<fl::Spot>& places = Patrols().systems[static_cast<size_t>(System("Si01"))].places;
        return places[static_cast<size_t>(way.legs[0].flights[0].to)].object;
    };
    fl::SmugglingRun run = plan({});
    const fl::Way& straight = run.By(fl::WayChoice::Shortest);
    CHECK_NEAR(straight.watch.law, 5000.0 / 9510.0, 1e-3);
    CHECK(straight.legs.size() == 1 && straight.legs[0].flights.size() == 1);
    const fl::Way& round = run.By(fl::WayChoice::Quietest);
    CHECK_EQ(place(round), std::string("Si01_to_Sj01"));  // the nearer of the two
    CHECK_EQ(round.jumps, 0);
    CHECK_NEAR(round.watch.Patrols(), 0.0, 1e-9);
    CHECK(!fl::SameWay(straight, round));
    CHECK(fl::SameWay(straight, run.By(fl::WayChoice::Balanced)));  // only the quietest goes out of its way
    if (round.legs.size() == 1) {
        CHECK_NEAR(round.legs[0].openMetres, 2.0 * std::sqrt(20000.0 * 20000.0 + 29000.0 * 29000.0), 1.0);
        CHECK_NEAR(round.legs[0].openMetres, round.legs[0].flights[0].openMetres + round.legs[0].flights[1].openMetres, 0.01);
    }

    // Only at places the pilot knows of, and not under the guns of those who are hostile.
    fl::Known known;
    known.systems.assign(Made().universe.systems.size(), 1);
    known.bases.assign(Made().universe.bases.size(), 1);
    known.jumps.assign(Made().universe.jumps.size(), 1);
    known.jumps[static_cast<size_t>(Jump("Si01_to_Sj01"))] = 0;
    fl::Situation pilot;
    fl::TradeRules rules;
    rules.known = &known;
    rules.pilot = &pilot;
    CHECK_EQ(place(plan(rules).By(fl::WayChoice::Quietest)), std::string("Si01_03"));
    pilot.standing["fc_foe_grp"] = -0.7;  // theirs
    CHECK_EQ(place(plan(rules).By(fl::WayChoice::Quietest)), std::string("no turn"));
    pilot.standing.clear();
    known.bases[static_cast<size_t>(Base("Si01_03_Base"))] = 0;
    CHECK_EQ(place(plan(rules).By(fl::WayChoice::Quietest)), std::string("no turn"));
}

TEST(smuggle_turns_as_readily_where_not_all_could_be_read)
{
    // An encounter's file is missing: nobody can say who else is about, on one flight or on two. That is said
    // once for the system, and so it must not count against going round those who are known.
    fl::PatrolMap map = Patrols();
    map.systems[static_cast<size_t>(System("Si01"))].known = false;
    const fl::Exposure exposure(Made(), map, Good("commodity_spice"));
    const fl::Way way = fl::WayFinder(Made(), exposure, {}).Find(Base("Si01_01_Base"), Base("Si01_02_Base"), fl::WayChoice::Quietest);
    CHECK(way.legs.size() == 1 && way.legs[0].flights.size() == 2);
    CHECK_NEAR(way.watch.Patrols(), 0.0, 1e-9);
    CHECK_EQ(way.watch.notKnown, 1);
}

TEST(smuggle_never_jumps_out_and_straight_back)
{
    // The same two bases with ten times the patrols on the path between them. The hole to Sj01 and back
    // costs two jumps, less than the five patrols: that is what the balanced way used to do.
    fl::PatrolMap map = Patrols();
    for (fl::PatrolStretch& stretch : map.systems[static_cast<size_t>(System("Si01"))].stretches)
        stretch.metresPerPatrol /= 10.0;
    const fl::Exposure exposure(Made(), map, Good("commodity_spice"));
    const fl::SmugglingRun run = fl::WayFinder(Made(), exposure, {}).Plan(Base("Si01_01_Base"), Base("Si01_02_Base"));
    CHECK(run.By(fl::WayChoice::Balanced).watch.Patrols() > 5.0);
    for (const fl::Way& way : run.ways)
        CHECK(way.Found() && way.jumps == 0);
    CHECK_NEAR(run.By(fl::WayChoice::Quietest).watch.Patrols(), 0.0, 1e-9);  // turns at the hole, and stays

    // And where the way does lead out of the system: past the path to the hole to Sk01. Through the one to Sj01
    // and back it would be two jumps more and nobody met, and the balanced way counts a jump for a patrol.
    const fl::SmugglingRun on = fl::WayFinder(Made(), exposure, {}).Plan(Base("Si01_01_Base"), Base("Sk01_01_Base"));
    CHECK(on.By(fl::WayChoice::Balanced).watch.Patrols() > 5.0);
    for (const fl::Way& way : on.ways)
        CHECK_EQ(Written(way), std::string("Si01 Sk01"));
}

TEST(smuggle_would_rather_be_seen_than_not_know)
{
    // Se01, on the way nobody watches, could not be read: the quietest way is now the one with half a patrol.
    fl::PatrolMap map = Patrols();
    map.systems[static_cast<size_t>(System("Se01"))].known = false;
    const auto plan = [&map](const fl::TradeRules& rules) {
        const fl::Exposure exposure(Made(), map, Good("commodity_spice"));
        return fl::WayFinder(Made(), exposure, rules).Plan(Base("Sa01_01_Base"), Base("Sd01_01_Base"));
    };
    CHECK_EQ(Written(plan({}).By(fl::WayChoice::Quietest)), std::string("Sa01 Sc01 Sf01 Sd01"));

    // Where there is no other way it is taken, and called what it is.
    const std::vector<char> closed = Closed({"Sa01_to_Sc01", "Sa01_to_Sb01"});
    fl::TradeRules rules;
    rules.avoidLocked = true;
    rules.closed = &closed;
    const fl::Way way = plan(rules).By(fl::WayChoice::Quietest);
    CHECK_EQ(Written(way), std::string("Sa01 Se01 Sg01 Sf01 Sd01"));
    CHECK(way.watch.Level() == fl::WatchLevel::NotKnown);
    CHECK_EQ(way.watch.notKnown, 1);
    CHECK_NEAR(way.watch.Patrols(), 0.0, 1e-9);
    CHECK(way.legs.size() == 5 && way.legs[1].watch.Level() == fl::WatchLevel::NotKnown && way.legs[2].watch.Level() == fl::WatchLevel::Quiet);

    // What a run brings on the average counts it as if it were heavily watched.
    fl::RunQuery query;
    query.hold = 40;
    query.fromSystem = System("Sa01");
    int seen = 0;
    for (const fl::RunOffer& run : fl::BestRuns(Made(), map, rules, query))
        if (run.run.sellBase == Base("Sd01_01_Base") && run.run.good == Good("commodity_spice")) {
            ++seen;
            CHECK_NEAR(run.expected, run.profit * 0.49 - run.cost * 0.51, 1e-6);
        }
    CHECK(seen > 0);
}

TEST(smuggle_a_base_in_a_system_that_could_not_be_read_is_not_out_of_reach)
{
    // Nothing of Sd01 was read: no places, and so none for its base and its gates.
    fl::PatrolMap map = Patrols();
    map.systems[static_cast<size_t>(System("Sd01"))] = fl::SystemPatrols();
    map.systems[static_cast<size_t>(System("Sd01"))].known = false;
    map.baseAt[static_cast<size_t>(Base("Sd01_01_Base"))] = -1;
    map.arriveAt[static_cast<size_t>(Jump("Sb01_to_Sd01"))] = map.leaveAt[static_cast<size_t>(Jump("Sd01_to_Sb01"))] = -1;
    map.arriveAt[static_cast<size_t>(Jump("Sf01_to_Sd01"))] = map.leaveAt[static_cast<size_t>(Jump("Sd01_to_Sf01"))] = -1;
    const fl::Exposure exposure(Made(), map, Good("commodity_spice"));
    const fl::SmugglingRun run = fl::WayFinder(Made(), exposure, {}).Plan(Base("Sa01_01_Base"), Base("Sd01_01_Base"));
    for (const fl::Way& way : run.ways) {
        CHECK(way.Found() && way.legs.back().flights.empty());
        CHECK(way.Found() && way.legs.back().watch.Level() == fl::WatchLevel::NotKnown);
        CHECK_EQ(way.watch.notKnown, 1);
    }
}

TEST(smuggle_inside_one_system_takes_no_jump)
{
    const fl::SmugglingRun run = Plan({}, "commodity_spice", "Sa01_02_Base", "Sa01_01_Base");
    for (const fl::Way& way : run.ways) {
        CHECK_EQ(way.legs.size(), size_t(1));
        CHECK_EQ(way.jumps, 0);
        CHECK(way.Found() && way.legs[0].arriveBy == -1 && way.legs[0].leaveBy == -1);
        CHECK(way.Found() && way.legs[0].openMetres > 40000.0);
    }
    CHECK(!Plan({}, "commodity_spice", "Sa01_02_Base", "no_such_base").By(fl::WayChoice::Shortest).Found());
    CHECK(!Plan({}, "commodity_spice", "Sa01_02_Base", "Sf01_09_Base").By(fl::WayChoice::Shortest).Found());  // nowhere in space
}

TEST(smuggle_says_whom_to_square)
{
    fl::Situation pilot;
    pilot.standing["law_n_grp"] = -0.7;   // owns the base to sell at, and flies in Sb01 and Sc01
    pilot.standing["fc_rob_grp"] = 0.1;   // not enough to be left alone
    pilot.standing["fc_foe_grp"] = -0.9;  // flies in Sf01, and does not care about spice
    fl::TradeRules rules;
    rules.pilot = &pilot;
    const fl::SmugglingRun run = Plan(rules);

    const fl::Way& shortest = run.By(fl::WayChoice::Shortest);
    CHECK_EQ(shortest.toSquare.size(), size_t(3));
    if (shortest.toSquare.size() == 3) {
        CHECK_EQ(shortest.toSquare[0].faction, Faction("law_n_grp"));  // without them the run cannot be flown
        CHECK_EQ(shortest.toSquare[1].faction, Faction("fc_rob_grp"));
        CHECK_EQ(shortest.toSquare[2].faction, Faction("fc_den_grp"));  // nothing to settle
    }
    const fl::ToSquare* law = Find(shortest, "law_n_grp");
    CHECK(law != nullptr);
    if (law != nullptr) {
        CHECK(law->ownsSellBase && !law->ownsBuyBase && law->hostile && law->lawful && !law->robs);
        CHECK(law->stillScans);  // squaring them gets the pilot onto the base, not past the scan
        CHECK_NEAR(law->standing, -0.7, 1e-9);
        CHECK_NEAR(law->needed, -0.6, 1e-9);
        CHECK(law->systems == std::vector<int>({System("Sb01")}));
        CHECK(!law->Settled());
    }
    const fl::ToSquare* robbers = Find(shortest, "fc_rob_grp");
    CHECK(robbers != nullptr && robbers->robs && !robbers->hostile && !robbers->stillScans);
    CHECK(robbers != nullptr && std::fabs(robbers->needed - 0.2) < 1e-9);
    const fl::ToSquare* den = Find(shortest, "fc_den_grp");
    CHECK(den != nullptr && den->ownsBuyBase && den->Settled());
    CHECK(Find(shortest, "fc_foe_grp") == nullptr);
    CHECK(Find(shortest, "law_p_grp") == nullptr);  // they scan, and nothing is to be done about that

    const fl::ToSquare* foe = Find(run.By(fl::WayChoice::Quietest), "fc_foe_grp");
    CHECK(foe != nullptr && foe->hostile && !foe->robs && !foe->lawful);
    CHECK(foe != nullptr && foe->systems == std::vector<int>({System("Sf01")}));

    CHECK(Plan({}).By(fl::WayChoice::Shortest).toSquare.empty());  // nobody's standing to speak of
}

TEST(smuggle_says_when_better_standing_is_needed_to_buy)
{
    fl::Situation pilot;
    pilot.rank = 5;
    fl::TradeRules rules;
    rules.pilot = &pilot;
    const fl::ToSquare* den = nullptr;
    const fl::SmugglingRun run = Plan(rules, "commodity_spice", "Sa01_02_Base");
    den = Find(run.By(fl::WayChoice::Shortest), "fc_den_grp");
    CHECK(den != nullptr && den->wontSell && !den->hostile && !den->Settled());
    CHECK(den != nullptr && std::fabs(den->neededToBuy - 0.4) < 1e-9);

    // Hostile as well: one standing opens the base again, a higher one gets the pilot the goods.
    pilot.standing["fc_den_grp"] = -0.7;
    const fl::SmugglingRun hated = Plan(rules, "commodity_spice", "Sa01_02_Base");
    den = Find(hated.By(fl::WayChoice::Shortest), "fc_den_grp");
    CHECK(den != nullptr && den->wontSell && den->hostile);
    CHECK(den != nullptr && std::fabs(den->needed + 0.6) < 1e-9 && std::fabs(den->neededToBuy - 0.4) < 1e-9);
}

TEST(smuggle_robbers_who_like_the_pilot_need_no_squaring)
{
    fl::Situation pilot;
    pilot.standing["fc_rob_grp"] = 0.3;
    fl::TradeRules rules;
    rules.pilot = &pilot;
    const fl::Way way = Plan(rules).By(fl::WayChoice::Shortest);
    CHECK(Find(way, "fc_rob_grp") == nullptr);
    CHECK_NEAR(way.watch.robbers, 0.0, 1e-9);
}

TEST(smuggle_still_finds_ways_without_patrol_data)
{
    const fl::PatrolMap empty;
    const fl::Exposure exposure(Made(), empty, Good("commodity_spice"));
    const fl::Way way = fl::WayFinder(Made(), exposure, {}).Find(Base("Sa01_01_Base"), Base("Sd01_01_Base"), fl::WayChoice::Quietest);
    CHECK_EQ(Written(way), std::string("Sa01 Sb01 Sd01"));
    CHECK_NEAR(way.watch.Patrols(), 0.0, 1e-9);
}

TEST(smuggle_ranks_runs_by_what_they_bring_on_the_average)
{
    const fl::Situation pilot;  // level 0: may not buy the cheaper spice
    fl::TradeRules rules;
    rules.pilot = &pilot;
    fl::RunQuery query;
    query.hold = 40;
    query.fromSystem = System("Sa01");
    const std::vector<fl::RunOffer> runs = fl::BestRuns(Made(), Patrols(), rules, query);
    CHECK_EQ(runs.size(), size_t(3));
    if (runs.size() != 3)
        return;
    CHECK_EQ(runs[0].run.good, Good("commodity_spice"));
    CHECK_EQ(runs[0].run.sellBase, Base("Sd01_01_Base"));
    CHECK_EQ(runs[0].units, 40);
    CHECK_NEAR(runs[0].cost, 4000.0, 1e-6);
    CHECK_NEAR(runs[0].profit, 16000.0, 1e-6);
    const double passed = runs[0].run.By(fl::WayChoice::Balanced).watch.passed;
    CHECK_NEAR(passed, 0.7172, 1e-3);  // 0.35 to the power of 0.3166: as many of law_n's as of law_p's
    CHECK_NEAR(runs[0].expected, 16000.0 * passed - 4000.0 * (1.0 - passed), 1e-6);
    CHECK_NEAR(runs[0].expectedPerJump, runs[0].expected / 3.0, 1e-6);
    CHECK_EQ(runs[0].approach, 0);
    CHECK(runs[0].run.By(fl::WayChoice::Shortest).Found() && runs[0].run.By(fl::WayChoice::Quietest).Found());
    CHECK_EQ(runs[0].back.good, Good("commodity_ore"));
    CHECK_EQ(runs[0].backUnits, 40);
    CHECK_NEAR(runs[0].backProfit, 2000.0, 1e-6);

    CHECK_EQ(runs[1].run.sellBase, Base("Sf01_01_Base"));
    CHECK_EQ(runs[1].back.good, -1);  // Sf01's base has nothing for sale
    CHECK_EQ(runs[2].run.good, Good("commodity_relics"));
    CHECK_EQ(runs[2].units, 20);  // two units of space each
}

TEST(smuggle_runs_count_the_way_to_them_and_the_purse)
{
    const fl::Situation pilot;
    fl::TradeRules rules;
    rules.pilot = &pilot;
    fl::RunQuery query;
    query.hold = 40;
    query.credits = 1050.0;
    query.fromSystem = System("Sb01");
    query.limit = 1;
    const std::vector<fl::RunOffer> runs = fl::BestRuns(Made(), Patrols(), rules, query);
    CHECK_EQ(runs.size(), size_t(1));
    if (runs.size() == 1) {
        CHECK_EQ(runs[0].approach, 1);
        CHECK_EQ(runs[0].units, 10);
        CHECK_NEAR(runs[0].cost, 1000.0, 1e-6);
        CHECK_NEAR(runs[0].expectedPerJump, runs[0].expected / 4.0, 1e-6);
        CHECK_EQ(runs[0].backUnits, 40);  // paid for with what the spice brought
    }
    query.credits = 50.0;  // not enough for one
    CHECK(fl::BestRuns(Made(), Patrols(), rules, query).empty());
    query.credits = 0.0;
    query.hold = 0;
    CHECK(fl::BestRuns(Made(), Patrols(), rules, query).empty());
}

TEST(smuggle_runs_that_lose_on_the_average_come_last)
{
    // One good scanned for by everyone on the only way there is: at Sf01 spice brings 200 a unit,
    // and what is found is lost.
    const std::vector<char> closed = Closed({"Sa01_to_Sc01", "Sa01_to_Se01"});
    const fl::Situation pilot;
    fl::TradeRules rules;
    rules.pilot = &pilot;
    rules.avoidLocked = true;
    rules.closed = &closed;
    fl::RunQuery query;
    query.hold = 40;
    query.fromSystem = System("Sa01");
    // As the law scans there every time: then the spice to Sd01 and to Sf01 and the relics all lose.
    // Out of the lanes it is no better, or the quietest way would pay (smuggle_a_run_loses_only_if_none_of_the_three_ways_pays).
    fl::PatrolMap asWatched = Patrols();
    for (fl::SystemPatrols& system : asWatched.systems)
        system.straight = system.byLane;
    fl::PatrolMap map = asWatched;
    for (fl::PatrolMap::Habit& habit : map.habits)
        habit.scanChance = 1.0;
    const std::vector<fl::RunOffer> lost = fl::BestRuns(Made(), map, rules, query);
    CHECK_EQ(lost.size(), size_t(3));
    for (size_t i = 0; i < lost.size(); ++i) {
        CHECK(!lost[i].WorthIt() && lost[i].expected < -0.9 * lost[i].cost);  // hardly anything gets through
        CHECK(i == 0 || lost[i - 1].expected > lost[i].expected);  // those that lose least first, whatever the jumps
    }
    // With the law scanning as often as it does, the best pays, and those that lose come after those that pay.
    const std::vector<fl::RunOffer> runs = fl::BestRuns(Made(), asWatched, rules, query);
    CHECK_EQ(runs.size(), size_t(3));
    CHECK(!runs.empty() && !runs.back().WorthIt());
    for (size_t i = 1; i < runs.size(); ++i) {
        CHECK(runs[i - 1].WorthIt() || !runs[i].WorthIt());
        CHECK(!runs[i].WorthIt() || runs[i - 1].expectedPerJump >= runs[i].expectedPerJump);
        CHECK(runs[i - 1].WorthIt() || runs[i - 1].expected >= runs[i].expected);
    }
}

namespace {

// A run on which 1,000 are at stake for a gain of 1,000, with ways on which so much of it gets through.
fl::RunOffer Staked(double shortest, double balanced, double quietest)
{
    fl::RunOffer offer;
    offer.units = 10;
    offer.cost = offer.profit = 1000.0;
    offer.approach = 1;
    const auto way = [&offer](fl::WayChoice kind, double passed, int jumps) {
        fl::Way& one = offer.run.ways[static_cast<size_t>(kind)];
        one.legs.resize(static_cast<size_t>(jumps) + 1);
        one.jumps = jumps;
        one.watch.passed = passed;
    };
    way(fl::WayChoice::Shortest, shortest, 1);
    way(fl::WayChoice::Balanced, balanced, 3);
    way(fl::WayChoice::Quietest, quietest, 7);
    return offer;
}

}  // namespace

TEST(smuggle_a_run_loses_only_if_none_of_the_three_ways_pays)
{
    // The balanced way pays: that is the one that counts, whatever another would bring.
    fl::RunOffer offer = Staked(0.1, 0.75, 1.0);
    fl::Weigh(&offer);
    CHECK(offer.WorthIt());
    CHECK_NEAR(offer.expected, 500.0, 1e-9);
    CHECK_NEAR(offer.expectedPerJump, 125.0, 1e-9);

    // It does not, and the quietest does: then the run is worth it, by that way and over its jumps.
    offer = Staked(0.1, 0.25, 0.9);
    fl::Weigh(&offer);
    CHECK(offer.WorthIt() && offer.judgedBy == fl::WayChoice::Quietest);
    CHECK_NEAR(offer.expected, 800.0, 1e-9);
    CHECK_NEAR(offer.expectedPerJump, 100.0, 1e-9);

    // Of two that pay the one that brings more for each jump, as the list goes by that.
    offer = Staked(0.8, 0.25, 0.9);
    fl::Weigh(&offer);
    CHECK(offer.judgedBy == fl::WayChoice::Shortest);
    offer.run.ways[static_cast<size_t>(fl::WayChoice::Shortest)].watch.passed = 0.51;  // 20 for two jumps, against 800 for eight
    fl::Weigh(&offer);
    CHECK(offer.judgedBy == fl::WayChoice::Quietest);
    CHECK_NEAR(offer.expectedPerJump, 100.0, 1e-9);
    offer = Staked(0.8, 0.25, 0.9);
    fl::Weigh(&offer);
    CHECK_NEAR(offer.expected, 600.0, 1e-9);
    CHECK_NEAR(offer.expectedPerJump, 300.0, 1e-9);

    // None does: the loss is that of the balanced way.
    offer = Staked(0.1, 0.25, 0.4);
    fl::Weigh(&offer);
    CHECK(!offer.WorthIt() && offer.judgedBy == fl::WayChoice::Balanced);
    CHECK_NEAR(offer.expected, -500.0, 1e-9);

    // Nobody can say of a way that could not be read that it pays where the balanced one does not.
    offer = Staked(0.1, 0.25, 1.0);
    offer.run.ways[static_cast<size_t>(fl::WayChoice::Quietest)].watch.notKnown = 1;
    offer.profit = 5000.0;
    offer.run.ways[static_cast<size_t>(fl::WayChoice::Balanced)].watch.passed = 0.1;
    fl::Weigh(&offer);
    CHECK(!offer.WorthIt());
    CHECK_NEAR(offer.expected, -400.0, 1e-9);
}

TEST(smuggle_the_best_runs_are_judged_as_one_run_is)
{
    // Whoever comes near scans, so that ways lose which else would pay. Every run of the list is judged as Weigh
    // judges it with its three ways at hand, and stands where that puts it.
    fl::PatrolMap map = Patrols();
    for (fl::PatrolMap::Habit& habit : map.habits)
        habit.scanChance = 1.0;
    const fl::Situation pilot;
    fl::TradeRules rules;
    rules.pilot = &pilot;
    fl::RunQuery query;
    query.hold = 40;
    int others = 0, runs = 0;
    for (size_t system = 0; system < Made().universe.systems.size(); ++system) {
        query.fromSystem = static_cast<int>(system);
        for (const fl::RunOffer& run : fl::BestRuns(Made(), map, rules, query)) {
            ++runs;
            fl::RunOffer again = run;
            again.expected = again.expectedPerJump = 0.0;
            fl::Weigh(&again);
            CHECK_NEAR(again.expected, run.expected, 1e-9);
            CHECK_NEAR(again.expectedPerJump, run.expectedPerJump, 1e-9);
            const auto brings = [&run](fl::WayChoice kind) {
                const double odds = run.run.By(kind).watch.Odds();
                return run.profit * odds - run.cost * (1.0 - odds);
            };
            const bool balanced = brings(fl::WayChoice::Balanced) > 0.0;
            const bool any = balanced || brings(fl::WayChoice::Shortest) > 0.0 || brings(fl::WayChoice::Quietest) > 0.0;
            CHECK_EQ(run.WorthIt(), any);
            others += any && !balanced;
        }
    }
    std::printf("    %d runs, %d of them pay only by another way than the balanced one\n", runs, others);
    CHECK(others > 0);
}

TEST(smuggle_runs_can_leave_out_hostile_bases_and_long_ones)
{
    fl::Situation pilot;
    pilot.standing["law_n_grp"] = -0.8;
    fl::TradeRules rules;
    rules.pilot = &pilot;
    rules.skipHostile = true;
    fl::RunQuery query;
    query.hold = 40;
    query.fromSystem = System("Sa01");
    const std::vector<fl::RunOffer> runs = fl::BestRuns(Made(), Patrols(), rules, query);
    CHECK_EQ(runs.size(), size_t(1));
    if (!runs.empty())
        CHECK_EQ(runs[0].run.sellBase, Base("Sf01_01_Base"));
    query.maxJumps = 1;
    CHECK(fl::BestRuns(Made(), Patrols(), rules, query).empty());

    // It is the balanced way that is counted: with spice to Sd01 that is 3 jumps, though there is one of 2.
    pilot.standing.clear();
    const auto spiceToSd01 = [&](int maxJumps) {
        query.maxJumps = maxJumps;
        const std::vector<fl::RunOffer> found = fl::BestRuns(Made(), Patrols(), rules, query);
        return std::count_if(found.begin(), found.end(), [](const fl::RunOffer& run) {
            return run.run.good == Good("commodity_spice") && run.run.sellBase == Base("Sd01_01_Base");
        });
    };
    CHECK_EQ(spiceToSd01(2), 0);
    CHECK_EQ(spiceToSd01(3), 1);
}

TEST(smuggle_runs_that_need_a_shut_base_are_kept_apart)
{
    fl::Situation pilot;
    pilot.closedBases.assign(Made().universe.bases.size(), 0);
    pilot.standing["law_n_grp"] = -0.8;  // Sd01's owners
    fl::TradeRules rules;
    rules.pilot = &pilot;
    fl::RunQuery query;
    query.hold = 40;
    query.fromSystem = System("Sa01");
    std::vector<fl::RunOffer> shut;
    std::vector<fl::RunOffer> open = fl::BestRuns(Made(), Patrols(), rules, query, &shut);
    CHECK_EQ(open.size(), size_t(1));
    CHECK_EQ(shut.size(), size_t(2));  // spice and relics to Sd01
    for (const fl::RunOffer& run : shut) {
        CHECK_EQ(run.run.sellBase, Base("Sd01_01_Base"));
        CHECK(run.run.By(fl::WayChoice::Shortest).Found() && run.run.By(fl::WayChoice::Quietest).Found());
    }

    // The same where nobody minds the pilot and the story has closed the base.
    pilot.standing.clear();
    pilot.closedBases[static_cast<size_t>(Base("Sd01_01_Base"))] = 1;
    open = fl::BestRuns(Made(), Patrols(), rules, query, &shut);
    CHECK(open.size() == 1 && shut.size() == 2);
    rules.skipHostile = true;
    CHECK_EQ(fl::BestRuns(Made(), Patrols(), rules, query).size(), size_t(1));

    // Closed where they are docked: what is for sale there can still be bought.
    pilot.closedBases.assign(Made().universe.bases.size(), 0);
    pilot.closedBases[static_cast<size_t>(Base("Sa01_01_Base"))] = 1;
    const auto fromThere = [&]() {
        std::vector<fl::RunOffer> found = fl::BestRuns(Made(), Patrols(), rules, query);
        found.erase(std::remove_if(found.begin(), found.end(), [](const fl::RunOffer& run) { return run.run.buyBase != Base("Sa01_01_Base"); }), found.end());
        return found;
    };
    CHECK(fromThere().empty());
    pilot.base = Base("Sa01_01_Base");
    CHECK_EQ(fromThere().size(), size_t(2));  // spice to either end
    // What is for sale somewhere else has to be fetched first, whatever is in the hold already.
    pilot.base = Base("Sd01_01_Base");
    pilot.closedBases.assign(Made().universe.bases.size(), 0);
    pilot.closedBases[static_cast<size_t>(pilot.base)] = 1;
    pilot.cargo = {{Good("commodity_spice"), 1}};
    open = fl::BestRuns(Made(), Patrols(), rules, query, &shut);
    CHECK(!open.empty() && std::none_of(open.begin(), open.end(), [](const fl::RunOffer& run) { return run.run.sellBase == Base("Sd01_01_Base"); }));
    CHECK(std::any_of(shut.begin(), shut.end(), [](const fl::RunOffer& run) { return run.run.sellBase == Base("Sd01_01_Base"); }));
    pilot.cargo.clear();
    pilot.closedBases.assign(Made().universe.bases.size(), 0);
    pilot.closedBases[static_cast<size_t>(Base("Sa01_01_Base"))] = 1;
    pilot.base = Base("Sa01_01_Base");
    for (const fl::RunOffer& run : fromThere())
        CHECK_EQ(run.back.good, -1);  // not on the way back, though
    pilot.closedBases[static_cast<size_t>(Base("Sa01_01_Base"))] = 0;
    const std::vector<fl::RunOffer> welcome = fromThere();
    CHECK(std::any_of(welcome.begin(), welcome.end(), [](const fl::RunOffer& run) { return run.back.good >= 0; }));
}

TEST(smuggle_a_load_that_no_number_can_hold)
{
    CHECK_EQ(fl::UnitsOf(100.0, 0.0, 1.0, 50.0), 100);
    CHECK_EQ(fl::UnitsOf(100.0, 1050.0, 1.0, 100.0), 10);
    CHECK_EQ(fl::UnitsOf(100.0, 0.0, 0.0, 50.0), 0);        // takes no space: nothing to do with a hold
    CHECK_EQ(fl::UnitsOf(100.0, 0.0, 1e-12, 0.0), 2000000000);
    CHECK_EQ(fl::UnitsOf(-5.0, 0.0, 1.0, 1.0), 0);
}
