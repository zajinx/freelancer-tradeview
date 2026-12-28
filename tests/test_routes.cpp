#include "testing.h"

#include "fixture_install.h"
#include "fixture_saves.h"
#include "fldata/pilot.h"
#include "fldata/routes.h"
#include "fulldata.h"

#include <algorithm>
#include <cstdio>

// The mini install, for reference (hold of 10 unless a test says otherwise):
//
//   Aa01 ==gate== Bb01 ==gate== Cc01 --hole-- Dd01          (Aa01 --locked hole-- Cc01)
//
//   gold    (100):  Aa01 sells at 50;  Bb01 pays 150, Cc01 200, Dd01 300
//   water    (20):  Bb01 sells at 10;  Aa01 pays 40, Dd01 60
//   engines (500):  Aa01 sells at 500; Cc01 pays 700; two cargo units each
//
// (By the files Aa01 pays 40.8 for the water and Cc01 700.95 for the engines: a trader leaves off what is behind the point.)
namespace {

const fl::Index& MiniIndex()
{
    static fl::Index index;
    static bool built = false;
    if (!built) {
        std::string error;
        fl::BuildIndex(MiniExe(), &index, &error);
        built = true;
    }
    return index;
}

fl::RouteQuery Hold(int cargo)
{
    fl::RouteQuery query;
    query.cargo = cargo;
    return query;
}

std::string Describe(const fl::Index& index, const fl::Leg& leg)
{
    if (leg.good < 0 || leg.buyBase < 0 || leg.sellBase < 0)
        return "(none)";
    return index.goods.goods[static_cast<size_t>(leg.good)].nickname + " " +
           index.universe.bases[static_cast<size_t>(leg.buyBase)].nickname + " -> " +
           index.universe.bases[static_cast<size_t>(leg.sellBase)].nickname;
}

std::string Describe(const fl::Index& index, const std::vector<fl::Route>& routes, size_t i)
{
    return i < routes.size() ? Describe(index, routes[i].out) : std::string("(no such route)");
}

const fl::Route* Find(const fl::Index& index, const std::vector<fl::Route>& routes, const char* description)
{
    for (const fl::Route& route : routes)
        if (Describe(index, route.out) == description)
            return &route;
    return nullptr;
}

}  // namespace

TEST(routes_come_best_first)
{
    const fl::Index& index = MiniIndex();
    const std::vector<fl::Route> routes = fl::FindRoutes(index, Hold(10));
    CHECK_EQ(routes.size(), size_t(6));
    CHECK_EQ(Describe(index, routes, 0), std::string("commodity_gold Aa01_01_Base -> Dd01_01_Base"));
    CHECK_EQ(Describe(index, routes, 1), std::string("commodity_gold Aa01_01_Base -> Cc01_01_Base"));
    // Two routes earn 1000 over one jump: the name decides, so the order is always the same.
    CHECK_EQ(Describe(index, routes, 2), std::string("commodity_engines Aa01_01_Base -> Cc01_01_Base"));
    CHECK_EQ(Describe(index, routes, 3), std::string("commodity_gold Aa01_01_Base -> Bb01_01_Base"));
    CHECK_EQ(Describe(index, routes, 4), std::string("commodity_water Bb01_01_Base -> Dd01_01_Base"));
    CHECK_EQ(Describe(index, routes, 5), std::string("commodity_water Bb01_01_Base -> Aa01_01_Base"));
}

TEST(routes_give_prices_units_jumps_and_profit)
{
    const fl::Index& index = MiniIndex();
    const std::vector<fl::Route> routes = fl::FindRoutes(index, Hold(10));
    CHECK(!routes.empty());
    if (!routes.empty()) {
        const fl::Route& best = routes[0];
        CHECK_NEAR(best.out.buyPrice, 50.0, 1e-9);
        CHECK_NEAR(best.out.sellPrice, 300.0, 1e-9);
        CHECK_EQ(best.out.units, 10);
        CHECK_EQ(best.out.jumps, 2);
        CHECK_NEAR(best.out.profit, 2500.0, 1e-9);
        CHECK_EQ(best.jumps, 2);
        CHECK_NEAR(best.profit, 2500.0, 1e-9);
        CHECK_NEAR(best.profitPerJump, 1250.0, 1e-9);
        CHECK(!best.hasBack);
    }
}

TEST(routes_a_bulky_commodity_fills_the_hold_with_fewer_units)
{
    const fl::Index& index = MiniIndex();
    const std::vector<fl::Route> routes = fl::FindRoutes(index, Hold(11));
    const fl::Route* engines = Find(index, routes, "commodity_engines Aa01_01_Base -> Cc01_01_Base");
    CHECK(engines != nullptr);
    if (engines != nullptr) {
        CHECK_EQ(engines->out.units, 5);  // two units of hold each, and half an engine is no use
        CHECK_NEAR(engines->out.profit, 1000.0, 1e-9);
    }
}

TEST(routes_credits_limit_how_much_can_be_bought)
{
    const fl::Index& index = MiniIndex();
    fl::RouteQuery query = Hold(10);
    query.credits = 120;
    const std::vector<fl::Route> routes = fl::FindRoutes(index, query);
    const fl::Route* gold = Find(index, routes, "commodity_gold Aa01_01_Base -> Dd01_01_Base");
    CHECK(gold != nullptr);
    if (gold != nullptr) {
        CHECK_EQ(gold->out.units, 2);  // 120 buys two at 50
        CHECK_NEAR(gold->out.profit, 500.0, 1e-9);
    }
    const fl::Route* water = Find(index, routes, "commodity_water Bb01_01_Base -> Dd01_01_Base");
    CHECK(water != nullptr);
    if (water != nullptr)
        CHECK_EQ(water->out.units, 10);  // cheap enough to fill the hold
    CHECK(Find(index, routes, "commodity_engines Aa01_01_Base -> Cc01_01_Base") == nullptr);  // cannot afford one
}

TEST(routes_reckon_with_the_whole_credits_a_trader_asks)
{
    fl::Index index = MiniIndex();
    const int gold = index.goods.FindGood("commodity_gold");
    const auto line = [&](const char* base) -> fl::MarketGood& {
        std::vector<fl::MarketGood>& lines = index.markets.bases[static_cast<size_t>(index.universe.FindBase(base))].goods;
        return *std::find_if(lines.begin(), lines.end(), [gold](const fl::MarketGood& one) { return one.good == gold; });
    };
    line("Aa01_01_Base").multiplier = 0.609;  // 60.9: 60
    line("Bb01_01_Base").multiplier = 0.605;  // 60.5: 60 too, so there is nothing to earn
    line("Dd01_01_Base").multiplier = 1.3;    // 129
    fl::RouteQuery query = Hold(10);
    query.credits = 180;
    const std::vector<fl::Route> routes = fl::FindRoutes(index, query);
    CHECK(Find(index, routes, "commodity_gold Aa01_01_Base -> Bb01_01_Base") == nullptr);
    const fl::Route* route = Find(index, routes, "commodity_gold Aa01_01_Base -> Dd01_01_Base");
    CHECK(route != nullptr);
    if (route != nullptr) {
        CHECK_EQ(route->out.units, 3);  // 180 pays for three at 60, not at 60.9 or 61
        CHECK_EQ(route->out.profit, 3 * (129.0 - 60.0));
    }
}

TEST(routes_can_be_limited_to_a_number_of_jumps)
{
    const fl::Index& index = MiniIndex();
    fl::RouteQuery query = Hold(10);
    query.maxJumps = 1;
    const std::vector<fl::Route> routes = fl::FindRoutes(index, query);
    CHECK_EQ(routes.size(), size_t(4));
    CHECK(Find(index, routes, "commodity_gold Aa01_01_Base -> Dd01_01_Base") == nullptr);
    CHECK(Find(index, routes, "commodity_gold Aa01_01_Base -> Cc01_01_Base") != nullptr);
}

TEST(routes_gates_only_drops_what_needs_a_jump_hole)
{
    const fl::Index& index = MiniIndex();
    fl::RouteQuery query = Hold(10);
    query.gatesOnly = true;
    const std::vector<fl::Route> routes = fl::FindRoutes(index, query);
    CHECK_EQ(routes.size(), size_t(4));  // nothing reaches Dd01
    const fl::Route* gold = Find(index, routes, "commodity_gold Aa01_01_Base -> Cc01_01_Base");
    CHECK(gold != nullptr);
    if (gold != nullptr)
        CHECK_EQ(gold->out.jumps, 2);  // round by Bb01 instead of through the hole
}

TEST(routes_avoiding_locked_connections_counts_the_longer_way)
{
    const fl::Index& index = MiniIndex();
    fl::RouteQuery query = Hold(10);
    query.avoidLocked = true;
    const std::vector<fl::Route> routes = fl::FindRoutes(index, query);
    const fl::Route* gold = Find(index, routes, "commodity_gold Aa01_01_Base -> Dd01_01_Base");
    CHECK(gold != nullptr);
    if (gold != nullptr) {
        CHECK_EQ(gold->out.jumps, 3);
        CHECK_NEAR(gold->profitPerJump, 2500.0 / 3.0, 1e-9);
    }
}

TEST(routes_can_start_from_one_system)
{
    const fl::Index& index = MiniIndex();
    fl::RouteQuery query = Hold(10);
    query.fromSystem = index.universe.FindSystem("Bb01");
    const std::vector<fl::Route> routes = fl::FindRoutes(index, query);
    CHECK_EQ(routes.size(), size_t(2));
    CHECK_EQ(Describe(index, routes, 0), std::string("commodity_water Bb01_01_Base -> Dd01_01_Base"));
    CHECK_EQ(Describe(index, routes, 1), std::string("commodity_water Bb01_01_Base -> Aa01_01_Base"));
}

TEST(routes_sell_only_where_the_commodity_is_listed_unless_asked)
{
    const fl::Index& index = MiniIndex();
    CHECK(Find(index, fl::FindRoutes(index, Hold(10)), "commodity_water Bb01_01_Base -> Cc01_01_Base") == nullptr);

    fl::RouteQuery query = Hold(10);
    query.sellAnywhere = true;
    const std::vector<fl::Route> routes = fl::FindRoutes(index, query);
    const fl::Route* water = Find(index, routes, "commodity_water Bb01_01_Base -> Cc01_01_Base");
    CHECK(water != nullptr);
    if (water != nullptr) {
        CHECK_NEAR(water->out.sellPrice, 20.0, 1e-9);  // Cc01 does not list water: the plain price
        CHECK_NEAR(water->out.profit, 100.0, 1e-9);
    }
    CHECK_EQ(routes.size(), size_t(7));  // engines earn nothing at the plain price, so they add no route
}

TEST(routes_stop_at_the_limit)
{
    const fl::Index& index = MiniIndex();
    fl::RouteQuery query = Hold(10);
    query.limit = 2;
    const std::vector<fl::Route> routes = fl::FindRoutes(index, query);
    CHECK_EQ(routes.size(), size_t(2));
    CHECK_EQ(Describe(index, routes, 1), std::string("commodity_gold Aa01_01_Base -> Cc01_01_Base"));
}

TEST(routes_an_empty_hold_carries_nothing)
{
    CHECK(fl::FindRoutes(MiniIndex(), Hold(0)).empty());
}

TEST(round_trips_add_the_best_load_back)
{
    const fl::Index& index = MiniIndex();
    fl::RouteQuery query = Hold(10);
    query.roundTrip = true;
    const std::vector<fl::Route> routes = fl::FindRoutes(index, query);
    // One entry per pair of bases: Aa-Dd 2500, Aa-Cc 1500, Aa-Bb 1000 + 300, Bb-Dd 500.
    CHECK_EQ(routes.size(), size_t(4));
    CHECK_EQ(Describe(index, routes, 0), std::string("commodity_gold Aa01_01_Base -> Dd01_01_Base"));
    CHECK_EQ(Describe(index, routes, 1), std::string("commodity_gold Aa01_01_Base -> Cc01_01_Base"));
    CHECK_EQ(Describe(index, routes, 2), std::string("commodity_gold Aa01_01_Base -> Bb01_01_Base"));
    CHECK_EQ(Describe(index, routes, 3), std::string("commodity_water Bb01_01_Base -> Dd01_01_Base"));
    if (routes.size() == 4) {
        CHECK(!routes[0].hasBack);  // Dd01 sells nothing
        CHECK_EQ(routes[0].jumps, 4);
        CHECK_NEAR(routes[0].profitPerJump, 625.0, 1e-9);

        CHECK(routes[2].hasBack);
        CHECK_EQ(Describe(index, routes[2].back), std::string("commodity_water Bb01_01_Base -> Aa01_01_Base"));
        CHECK_NEAR(routes[2].back.profit, 300.0, 1e-9);
        CHECK_NEAR(routes[2].profit, 1300.0, 1e-9);
        CHECK_EQ(routes[2].jumps, 2);
        CHECK_NEAR(routes[2].profitPerJump, 650.0, 1e-9);
    }
}

TEST(round_trips_from_one_system_start_there)
{
    const fl::Index& index = MiniIndex();
    fl::RouteQuery query = Hold(10);
    query.roundTrip = true;
    query.fromSystem = index.universe.FindSystem("Bb01");
    const std::vector<fl::Route> routes = fl::FindRoutes(index, query);
    CHECK_EQ(routes.size(), size_t(2));
    // Out with water, back with gold: 300 + 1000.
    CHECK_EQ(Describe(index, routes, 0), std::string("commodity_water Bb01_01_Base -> Aa01_01_Base"));
    if (!routes.empty()) {
        CHECK(routes[0].hasBack);
        CHECK_NEAR(routes[0].profit, 1300.0, 1e-9);
    }
    CHECK_EQ(Describe(index, routes, 1), std::string("commodity_water Bb01_01_Base -> Dd01_01_Base"));
}

TEST(round_trips_spend_what_the_way_out_earned)
{
    const fl::Index& index = MiniIndex();
    fl::RouteQuery query = Hold(10);
    query.roundTrip = true;
    query.credits = 20;
    query.fromSystem = index.universe.FindSystem("Bb01");
    const std::vector<fl::Route> routes = fl::FindRoutes(index, query);
    // 20 credits buy two water; selling them at Aa01 leaves 80, which buys one gold for the way back.
    CHECK_EQ(Describe(index, routes, 0), std::string("commodity_water Bb01_01_Base -> Aa01_01_Base"));
    if (!routes.empty()) {
        CHECK_EQ(routes[0].out.units, 2);
        CHECK_NEAR(routes[0].out.profit, 60.0, 1e-9);
        CHECK(routes[0].hasBack);
        CHECK_EQ(routes[0].back.units, 1);
        CHECK_NEAR(routes[0].back.profit, 100.0, 1e-9);
        CHECK_NEAR(routes[0].profit, 160.0, 1e-9);
    }
}

// --- putting the table in another order -----------------------------------------------------------
namespace {

// The routes for a hold of 10 in their usual order, best first:
//   0 gold Aa->Dd 2500 (2 jumps)   1 gold Aa->Cc 1500 (1)   2 engines Aa->Cc 1000 (1)
//   3 gold Aa->Bb 1000 (1)         4 water Bb->Dd 500 (2)   5 water Bb->Aa 300 (1)
std::string Order(const fl::Index& index, fl::RouteColumn column, bool descending)
{
    std::vector<fl::Route> routes = fl::FindRoutes(index, Hold(10));
    fl::SortRoutes(index, &routes, column, descending);
    std::string out;
    for (const fl::Route& route : routes) {
        const std::string& good = index.goods.goods[static_cast<size_t>(route.out.good)].nickname;
        const std::string& from = index.universe.bases[static_cast<size_t>(route.out.buyBase)].nickname;
        const std::string& to = index.universe.bases[static_cast<size_t>(route.out.sellBase)].nickname;
        out += (out.empty() ? "" : " ") + good.substr(10, 1) + from.substr(0, 1) + to.substr(0, 1);  // "gAD" = gold, Aa01 to Dd01
    }
    return out;
}

}  // namespace

TEST(sort_routes_by_a_number)
{
    const fl::Index& index = MiniIndex();
    // Profit per jump: 1250, 1500, 1000, 1000, 250, 300.
    CHECK_EQ(Order(index, fl::RouteColumn::ProfitPerJump, true), std::string("gAC gAD eAC gAB wBA wBD"));
    CHECK_EQ(Order(index, fl::RouteColumn::Profit, false), std::string("wBA wBD eAC gAB gAC gAD"));
    CHECK_EQ(Order(index, fl::RouteColumn::BuyPrice, true), std::string("eAC gAD gAC gAB wBD wBA"));
    CHECK_EQ(Order(index, fl::RouteColumn::SellPrice, true), std::string("eAC gAD gAC gAB wBD wBA"));  // 700, 300, 200, 150, 60, 40
    CHECK_EQ(Order(index, fl::RouteColumn::Units, false), std::string("eAC gAD gAC gAB wBD wBA"));    // 5, then all the tens
}

TEST(sort_routes_keeps_ties_in_the_order_they_were_in)
{
    const fl::Index& index = MiniIndex();
    CHECK_EQ(Order(index, fl::RouteColumn::Jumps, false), std::string("gAC eAC gAB wBA gAD wBD"));
    CHECK_EQ(Order(index, fl::RouteColumn::Jumps, true), std::string("gAD wBD gAC eAC gAB wBA"));
}

TEST(sort_routes_by_a_name)
{
    const fl::Index& index = MiniIndex();
    // Engine Components, Gold, Water.
    CHECK_EQ(Order(index, fl::RouteColumn::Commodity, false), std::string("eAC gAD gAC gAB wBD wBA"));
    CHECK_EQ(Order(index, fl::RouteColumn::Commodity, true), std::string("wBD wBA gAD gAC gAB eAC"));
    // Sold at: Beta Station, Delta Base, Gamma Outpost, Planet Alpha.
    CHECK_EQ(Order(index, fl::RouteColumn::SellBase, false), std::string("gAB gAD wBD gAC eAC wBA"));
    // Bought at: Beta Station, Planet Alpha.
    CHECK_EQ(Order(index, fl::RouteColumn::BuyBase, false), std::string("wBD wBA gAD gAC eAC gAB"));
}

TEST(routes_for_a_player_run_only_between_bases_landed_on)
{
    const fl::Index& index = MiniIndex();
    const fl::Known known = KnownFrom(index.universe, "two-systems.fl");  // Planet Alpha and Beta Station
    fl::RouteQuery query = Hold(10);
    query.known = &known;
    const std::vector<fl::Route> routes = fl::FindRoutes(index, query);
    CHECK_EQ(routes.size(), size_t(2));
    CHECK_EQ(Describe(index, routes, 0), std::string("commodity_gold Aa01_01_Base -> Bb01_01_Base"));
    CHECK_EQ(Describe(index, routes, 1), std::string("commodity_water Bb01_01_Base -> Aa01_01_Base"));
}

TEST(routes_for_a_player_count_jumps_by_the_connections_found)
{
    const fl::Index& index = MiniIndex();
    const fl::Known known = KnownFrom(index.universe, "four-systems.fl");
    fl::RouteQuery query = Hold(10);
    query.known = &known;
    const std::vector<fl::Route> routes = fl::FindRoutes(index, query);
    CHECK_EQ(routes.size(), size_t(6));
    const fl::Route* gold = Find(index, routes, "commodity_gold Aa01_01_Base -> Dd01_01_Base");
    CHECK(gold != nullptr);
    if (gold != nullptr)
        CHECK_EQ(gold->out.jumps, 3);  // two for someone who knows the hole from Aa01 to Cc01
    const fl::Route* engines = Find(index, routes, "commodity_engines Aa01_01_Base -> Cc01_01_Base");
    CHECK(engines != nullptr);
    if (engines != nullptr)
        CHECK_EQ(engines->out.jumps, 2);
}

TEST(round_trips_for_a_player_run_only_between_bases_landed_on)
{
    const fl::Index& index = MiniIndex();
    const fl::Known known = KnownFrom(index.universe, "two-systems.fl");
    fl::RouteQuery query = Hold(10);
    query.roundTrip = true;
    query.known = &known;
    const std::vector<fl::Route> routes = fl::FindRoutes(index, query);
    CHECK_EQ(routes.size(), size_t(1));
    if (routes.size() == 1) {
        CHECK_EQ(Describe(index, routes[0].out), std::string("commodity_gold Aa01_01_Base -> Bb01_01_Base"));
        CHECK(routes[0].hasBack);
        CHECK_NEAR(routes[0].profit, 1300.0, 1e-9);
        CHECK_EQ(routes[0].jumps, 2);
    }
}

TEST(routes_for_a_player_who_has_been_nowhere_are_none)
{
    const fl::Index& index = MiniIndex();
    const fl::Known known = KnownFrom(index.universe, "new-game.fl");
    fl::RouteQuery query = Hold(10);
    query.known = &known;
    CHECK(fl::FindRoutes(index, query).empty());
    query.sellAnywhere = true;
    CHECK(fl::FindRoutes(index, query).empty());
}

TEST(routes_go_by_a_players_own_closed_connections)
{
    const fl::Index& index = MiniIndex();
    const char* const gold = "commodity_gold Aa01_01_Base -> Dd01_01_Base";
    fl::RouteQuery query = Hold(10);
    query.avoidLocked = true;

    // Nothing is closed any more: the short way through the hole that starts out locked.
    std::vector<char> closed(index.universe.jumps.size(), 0);
    query.closed = &closed;
    std::vector<fl::Route> routes = fl::FindRoutes(index, query);
    CHECK_EQ(routes.size(), size_t(6));
    const fl::Route* open = Find(index, routes, gold);
    CHECK(open != nullptr && open->out.jumps == 2);

    // The only way into Dd01 is closed for this player: nothing can be sold there.
    for (size_t i = 0; i < closed.size(); ++i)
        closed[i] = index.universe.jumps[i].nickname == "Cc01_to_Dd01_hole" ? 1 : 0;
    routes = fl::FindRoutes(index, query);
    CHECK_EQ(routes.size(), size_t(4));
    CHECK(Find(index, routes, gold) == nullptr);

    // A list that does not fit the connections says nothing: back to what is locked at the start.
    closed.push_back(0);
    routes = fl::FindRoutes(index, query);
    const fl::Route* start = Find(index, routes, gold);
    CHECK(start != nullptr && start->out.jumps == 3);
}

// --- where the pilot cannot, or had better not, trade ----------------------------------------------
namespace {

// The pilot of two-systems.fl: level 4; li_n_grp, who own Planet Alpha, regard them at -0.70
// (hostile) and li_p_grp, who own Beta Station, at 0.65. The index knows no owner for the others.
fl::Situation PilotOf(const fl::Index& index, const char* save)
{
    fl::Pilot pilot;
    std::string error;
    CHECK(fl::LoadPilot(FixtureSaves() / save, &pilot, &error));
    return fl::MakeSituation(index, pilot);
}

// The mini install with one market line asking for more than it does in the files.
fl::Index WithLine(const char* base, const char* good, int minLevel, double minRep)
{
    fl::Index index = MiniIndex();
    const int b = index.universe.FindBase(base), g = index.goods.FindGood(good);
    CHECK(b >= 0 && g >= 0);
    for (fl::MarketGood& line : index.markets.bases[static_cast<size_t>(b)].goods) {
        if (line.good != g)
            continue;
        line.minLevel = minLevel;
        line.minRep = minRep;
    }
    return index;
}

}  // namespace

TEST(routes_a_pilot_alone_changes_nothing_they_can_buy)
{
    const fl::Index& index = MiniIndex();
    const fl::Situation pilot = PilotOf(index, "two-systems.fl");
    fl::RouteQuery query = Hold(10);
    query.pilot = &pilot;
    const std::vector<fl::Route> routes = fl::FindRoutes(index, query);
    CHECK_EQ(routes.size(), size_t(6));  // hostile bases included: skipping those is asked for separately
    // Gamma Outpost asks for level 5 of whoever buys engines there. This pilot, level 4, sells them.
    CHECK(Find(index, routes, "commodity_engines Aa01_01_Base -> Cc01_01_Base") != nullptr);
}

TEST(routes_do_not_buy_what_the_pilots_level_is_too_low_for)
{
    const fl::Index index = WithLine("Aa01_01_Base", "commodity_gold", 5, -1.0);
    const fl::Situation pilot = PilotOf(index, "two-systems.fl");
    fl::RouteQuery query = Hold(10);
    CHECK_EQ(fl::FindRoutes(index, query).size(), size_t(6));  // without a pilot nobody is turned away
    query.pilot = &pilot;
    const std::vector<fl::Route> routes = fl::FindRoutes(index, query);
    CHECK_EQ(routes.size(), size_t(3));
    CHECK_EQ(Describe(index, routes, 0), std::string("commodity_engines Aa01_01_Base -> Cc01_01_Base"));
    CHECK_EQ(Describe(index, routes, 1), std::string("commodity_water Bb01_01_Base -> Dd01_01_Base"));
    CHECK_EQ(Describe(index, routes, 2), std::string("commodity_water Bb01_01_Base -> Aa01_01_Base"));

    const fl::Index enough = WithLine("Aa01_01_Base", "commodity_gold", 4, -1.0);
    CHECK_EQ(fl::FindRoutes(enough, query).size(), size_t(6));
}

TEST(routes_do_not_buy_what_the_pilots_standing_is_too_low_for)
{
    const fl::Index index = WithLine("Aa01_01_Base", "commodity_gold", 0, -0.5);  // the pilot has -0.70 there
    const fl::Situation pilot = PilotOf(index, "two-systems.fl");
    fl::RouteQuery query = Hold(10);
    query.pilot = &pilot;
    CHECK_EQ(fl::FindRoutes(index, query).size(), size_t(3));

    const fl::Index enough = WithLine("Aa01_01_Base", "commodity_gold", 0, -0.7);
    CHECK_EQ(fl::FindRoutes(enough, query).size(), size_t(6));

    // Nobody the index knows owns Delta Base, so there is no standing to be short of. (In the
    // files it only buys: here it sells its water, cheaply.)
    fl::Index unowned = WithLine("Dd01_01_Base", "commodity_water", 0, 0.9);
    const int water = unowned.goods.FindGood("commodity_water");
    for (fl::MarketGood& line : unowned.markets.bases[static_cast<size_t>(unowned.universe.FindBase("Dd01_01_Base"))].goods) {
        if (line.good == water) {
            line.sells = true;
            line.multiplier = 0.1;
        }
    }
    CHECK(Find(unowned, fl::FindRoutes(unowned, query), "commodity_water Dd01_01_Base -> Aa01_01_Base") != nullptr);
}

TEST(routes_can_skip_a_hostile_base_both_as_seller_and_as_buyer)
{
    const fl::Index& index = MiniIndex();
    const fl::Situation pilot = PilotOf(index, "two-systems.fl");
    fl::RouteQuery query = Hold(10);
    query.pilot = &pilot;
    query.skipHostile = true;
    std::vector<fl::Route> routes = fl::FindRoutes(index, query);
    // Planet Alpha sells the gold and the engines, and pays for Beta Station's water. The bases
    // whose owners are not known are nobody's enemy.
    CHECK_EQ(routes.size(), size_t(1));
    CHECK_EQ(Describe(index, routes, 0), std::string("commodity_water Bb01_01_Base -> Dd01_01_Base"));

    // Selling where a commodity is not listed does not bring the base back either.
    query.sellAnywhere = true;
    routes = fl::FindRoutes(index, query);
    CHECK(!routes.empty());
    for (const fl::Route& route : routes)
        CHECK(Describe(index, route.out).find("Aa01") == std::string::npos);

    // A pilot Planet Alpha's owners like has nothing to skip.
    const fl::Situation liked = PilotOf(index, "pilot-in-space.fl");
    query = Hold(10);
    query.pilot = &liked;
    query.skipHostile = true;
    CHECK_EQ(fl::FindRoutes(index, query).size(), size_t(6));
}

TEST(routes_never_go_to_a_station_the_story_has_closed)
{
    const fl::Index& index = MiniIndex();
    fl::Situation pilot = PilotOf(index, "pilot-in-space.fl");  // liked at Planet Alpha
    pilot.base = -1;
    pilot.closedBases.assign(index.universe.bases.size(), 0);
    fl::RouteQuery query = Hold(10);
    query.pilot = &pilot;
    CHECK_EQ(fl::FindRoutes(index, query).size(), size_t(6));

    // Whatever is asked for: nobody docks there. The same routes are left as without a hostile base.
    const int alpha = index.universe.FindBase("Aa01_01_Base");
    pilot.closedBases[static_cast<size_t>(alpha)] = 1;
    std::vector<fl::Route> routes = fl::FindRoutes(index, query);
    CHECK_EQ(routes.size(), size_t(1));
    CHECK_EQ(Describe(index, routes, 0), std::string("commodity_water Bb01_01_Base -> Dd01_01_Base"));

    // Docked there, the pilot can still buy and leave, and cannot come back to sell.
    pilot.base = alpha;
    routes = fl::FindRoutes(index, query);
    CHECK(routes.size() > 1);
    for (const fl::Route& route : routes)
        CHECK(route.out.sellBase != alpha);
    // A round trip comes back to where it began, with a load or without: none begins there either.
    query.roundTrip = true;
    routes = fl::FindRoutes(index, query);
    CHECK(!routes.empty());
    for (const fl::Route& route : routes)
        CHECK(route.out.buyBase != alpha && route.out.sellBase != alpha && route.back.sellBase != alpha);
}

TEST(routes_skipping_hostile_bases_needs_a_pilot)
{
    const fl::Index& index = MiniIndex();
    fl::RouteQuery query = Hold(10);
    query.skipHostile = true;
    CHECK_EQ(fl::FindRoutes(index, query).size(), size_t(6));
    query.roundTrip = true;
    CHECK_EQ(fl::FindRoutes(index, query).size(), size_t(4));
}

TEST(round_trips_load_only_what_the_pilot_can_buy)
{
    const fl::Index index = WithLine("Bb01_01_Base", "commodity_water", 5, -1.0);
    const fl::Situation pilot = PilotOf(index, "two-systems.fl");
    fl::RouteQuery query = Hold(10);
    query.roundTrip = true;
    query.pilot = &pilot;
    const std::vector<fl::Route> routes = fl::FindRoutes(index, query);
    CHECK_EQ(routes.size(), size_t(3));  // Beta to Delta had nothing but the water
    const fl::Route* gold = Find(index, routes, "commodity_gold Aa01_01_Base -> Bb01_01_Base");
    CHECK(gold != nullptr);
    if (gold != nullptr) {
        CHECK(!gold->hasBack);
        CHECK_NEAR(gold->profit, 1000.0, 1e-9);
    }
}

TEST(round_trips_can_skip_hostile_bases)
{
    const fl::Index& index = MiniIndex();
    const fl::Situation pilot = PilotOf(index, "two-systems.fl");
    fl::RouteQuery query = Hold(10);
    query.roundTrip = true;
    query.pilot = &pilot;
    CHECK_EQ(fl::FindRoutes(index, query).size(), size_t(4));
    query.skipHostile = true;
    const std::vector<fl::Route> routes = fl::FindRoutes(index, query);
    CHECK_EQ(routes.size(), size_t(1));
    CHECK_EQ(Describe(index, routes, 0), std::string("commodity_water Bb01_01_Base -> Dd01_01_Base"));
}

// --- a route that was picked -------------------------------------------------------------------------
namespace {

fl::Route Picked(const fl::Index& index, const fl::RouteQuery& query, const char* description)
{
    const std::vector<fl::Route> routes = fl::FindRoutes(index, query);
    const fl::Route* found = Find(index, routes, description);
    CHECK(found != nullptr);
    return found != nullptr ? *found : fl::Route();
}

// The mini install with one line gone from a base's market, or no longer sold there.
fl::Index Without(const char* base, const char* good, bool stillBought)
{
    fl::Index index = MiniIndex();
    std::vector<fl::MarketGood>& lines = index.markets.bases[static_cast<size_t>(index.universe.FindBase(base))].goods;
    const int g = index.goods.FindGood(good);
    const auto line = std::find_if(lines.begin(), lines.end(), [g](const fl::MarketGood& candidate) { return candidate.good == g; });
    CHECK(line != lines.end());
    if (line != lines.end() && stillBought)
        line->sells = false;
    else if (line != lines.end())
        lines.erase(line);
    return index;
}

}  // namespace

TEST(routes_a_picked_one_stands_when_its_cargo_is_paid_for_or_the_pilot_is_elsewhere)
{
    const fl::Index& index = MiniIndex();
    const fl::Known known = KnownFrom(index.universe, "four-systems.fl");
    const char* const gold = "commodity_gold Aa01_01_Base -> Cc01_01_Base";
    fl::RouteQuery query = Hold(10);
    query.known = &known;
    query.credits = 520;
    query.fromSystem = index.universe.FindSystem("Aa01");
    const fl::Route picked = Picked(index, query, gold);
    CHECK_EQ(picked.out.units, 10);

    // Ten at 50 are in the hold and 20 credits are left: the finder does not offer the route any
    // more, and nothing that starts in Alpha once the pilot has flown on.
    query.credits = 20;
    CHECK(Find(index, fl::FindRoutes(index, query), gold) == nullptr);
    query.credits = 520;
    query.fromSystem = index.universe.FindSystem("Bb01");
    CHECK(Find(index, fl::FindRoutes(index, query), gold) == nullptr);
    CHECK(fl::StillTraded(index, picked, &known));
    CHECK(fl::StillTraded(index, picked, nullptr));  // everything shown
}

TEST(routes_a_picked_one_falls_with_a_base_the_pilot_has_not_landed_on)
{
    const fl::Index& index = MiniIndex();
    const fl::Route toGamma = Picked(index, Hold(10), "commodity_gold Aa01_01_Base -> Cc01_01_Base");
    const fl::Route toBeta = Picked(index, Hold(10), "commodity_gold Aa01_01_Base -> Bb01_01_Base");
    const fl::Route fromBeta = Picked(index, Hold(10), "commodity_water Bb01_01_Base -> Dd01_01_Base");
    const fl::Known two = KnownFrom(index.universe, "two-systems.fl"), none = KnownFrom(index.universe, "new-game.fl");
    CHECK(!fl::StillTraded(index, toGamma, &two));
    CHECK(fl::StillTraded(index, toBeta, &two));
    CHECK(!fl::StillTraded(index, fromBeta, &two));
    CHECK(!fl::StillTraded(index, toBeta, &none));
}

TEST(routes_a_picked_one_falls_when_its_good_is_no_longer_traded)
{
    const fl::Index& index = MiniIndex();
    const fl::Route picked = Picked(index, Hold(10), "commodity_gold Aa01_01_Base -> Cc01_01_Base");
    CHECK(!fl::StillTraded(Without("Aa01_01_Base", "commodity_gold", true), picked, nullptr));   // only bought there now
    CHECK(!fl::StillTraded(Without("Aa01_01_Base", "commodity_gold", false), picked, nullptr));
    CHECK(!fl::StillTraded(Without("Cc01_01_Base", "commodity_gold", false), picked, nullptr));
    CHECK(fl::StillTraded(Without("Bb01_01_Base", "commodity_gold", false), picked, nullptr));   // no part of this route
    CHECK(fl::StillTraded(Without("Aa01_01_Base", "commodity_engines", false), picked, nullptr));

    // A round trip needs its load back as well.
    fl::RouteQuery query = Hold(10);
    query.roundTrip = true;
    const fl::Route trip = Picked(index, query, "commodity_gold Aa01_01_Base -> Bb01_01_Base");
    CHECK(trip.hasBack && fl::StillTraded(index, trip, nullptr));
    CHECK(!fl::StillTraded(Without("Bb01_01_Base", "commodity_water", true), trip, nullptr));

    // One that names what this index does not have, and none at all.
    fl::Route odd = picked;
    odd.out.sellBase = static_cast<int>(index.universe.bases.size());
    CHECK(!fl::StillTraded(index, odd, nullptr));
    odd = picked;
    odd.out.good = static_cast<int>(index.goods.goods.size());
    CHECK(!fl::StillTraded(index, odd, nullptr));
    CHECK(!fl::StillTraded(index, fl::Route(), nullptr));
}

TEST(routes_a_picked_one_keeps_its_load_when_its_way_changes)
{
    const fl::Index& index = MiniIndex();
    fl::Route picked = Picked(index, Hold(10), "commodity_gold Aa01_01_Base -> Dd01_01_Base");  // two jumps, 2500
    fl::SetJumps(&picked, 3, 0);
    CHECK_EQ(picked.out.jumps, 3);
    CHECK_EQ(picked.jumps, 3);
    CHECK_EQ(picked.out.units, 10);
    CHECK_NEAR(picked.profit, 2500.0, 1e-9);
    CHECK_NEAR(picked.profitPerJump, 2500.0 / 3.0, 1e-9);

    fl::RouteQuery query = Hold(10);
    query.roundTrip = true;
    fl::Route trip = Picked(index, query, "commodity_gold Aa01_01_Base -> Bb01_01_Base");  // one jump each way, 1000 + 300
    fl::SetJumps(&trip, 2, 3);
    CHECK(trip.out.jumps == 2 && trip.back.jumps == 3 && trip.jumps == 5);
    CHECK_NEAR(trip.profit, 1300.0, 1e-9);
    CHECK_NEAR(trip.profitPerJump, 260.0, 1e-9);
}

// With the player's own newest save and the real install (both only read): whatever that save says,
// each route it offers still stands once its cargo has taken all the money there was.
TEST(full_routes_a_picked_one_stands_after_its_cargo_is_paid_for)
{
    std::filesystem::path folder;
    if (!fulldata::Saves(&folder)) return;
    const fl::Index* index = fulldata::Install();
    if (index == nullptr) return;
    fl::SaveFile newest;
    fl::Pilot pilot;
    fl::Visited visited;
    std::string error;
    CHECK(fl::NewestSave(folder, &newest) && fl::LoadPilot(newest.path, &pilot, &error) && fl::LoadVisited(newest.path, &visited, &error));
    const fl::Known known = fl::MakeKnown(index->universe, visited);
    const fl::Situation who = fl::MakeSituation(*index, pilot);
    fl::RouteQuery query = Hold(who.hold > 0 ? who.hold : 100);
    query.known = &known;
    query.avoidLocked = true;
    query.closed = &who.closedJumps;
    query.pilot = &who;
    query.limit = 40;
    const std::vector<fl::Route> routes = fl::FindRoutes(*index, query);
    if (routes.empty()) {
        testing::Skip("the newest save knows no two bases with a route between them");
        return;
    }
    query.limit = 200000;
    const auto same = [](const fl::Route& a, const fl::Route& b) {
        return a.out.good == b.out.good && a.out.buyBase == b.out.buyBase && a.out.sellBase == b.out.sellBase;
    };
    for (const fl::Route& route : routes) {
        // The purse holds the price of this load and half of one unit more.
        query.credits = route.out.buyPrice * (route.out.units + 0.5);
        const std::vector<fl::Route> before = fl::FindRoutes(*index, query);
        const auto offered = std::find_if(before.begin(), before.end(), [&](const fl::Route& other) { return same(other, route); });
        CHECK(offered != before.end() && offered->out.units == route.out.units);
        query.credits = route.out.buyPrice * 0.5;
        const std::vector<fl::Route> after = fl::FindRoutes(*index, query);
        CHECK(std::none_of(after.begin(), after.end(), [&](const fl::Route& other) { return same(other, route); }));
        CHECK(fl::StillTraded(*index, route, &known));
    }
    const fl::Known nowhere = fl::MakeKnown(index->universe, fl::Visited());
    CHECK(!fl::StillTraded(*index, routes[0], &nowhere));
    std::printf("    %zu routes looked at; none is offered with what its cargo leaves in the purse, all of them stand\n", routes.size());
}
