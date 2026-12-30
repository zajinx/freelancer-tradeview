// Whether a ship of the player can land at a base (landing.h), and that nothing to fly ends where none can: routes,
// round trips, runs with contraband, bribes and jobs. The mini install has three bases to be left out, and they pay
// best and sell cheapest there: a miner with moorings only, a wreck that docks with nothing, and one that is nowhere.
#include "testing.h"

#include "fixture_install.h"
#include "fldata/contraband.h"
#include "fldata/exposure.h"
#include "fldata/landing.h"
#include "fldata/pilot.h"
#include "fldata/repplan.h"
#include "fldata/routes.h"
#include "fldata/search.h"
#include "fldata/smuggle.h"

#include <algorithm>
#include <cstdio>
#include <filesystem>
#include <fstream>
#include <string>
#include <vector>

namespace {

using fl::Dock;
using fl::Landing;

const fl::Index& Mini()
{
    static fl::Index index;
    static bool built = false;
    if (!built) {
        std::string error;
        built = fl::BuildIndex(MiniExe(), &index, &error);
        CHECK(built);
    }
    return index;
}

int Base(const char* nickname) { return Mini().universe.FindBase(nickname); }
size_t At(int i) { return static_cast<size_t>(i); }

const char* const kOpen[] = {"Aa01_01_Base", "Bb01_01_Base", "Cc01_01_Base", "Dd01_01_Base"};
const char* const kShut[] = {"Bb01_02_Base", "Cc01_02_Base", "Dd01_02_Base"};

bool IsShut(int base)
{
    return std::any_of(std::begin(kShut), std::end(kShut), [base](const char* one) { return Base(one) == base; });
}

const char* Word(Landing landing) { return landing == Landing::Open ? "open" : landing == Landing::WrongDock ? "wrong dock" : "no way in"; }
std::string At(const fl::Index& index, const fl::Situation* pilot, const char* base)
{
    return Word(fl::LandingAt(index, pilot, index.universe.FindBase(base)));
}

// The mini install with a ship like that in it, and a pilot who flies it.
struct Flown {
    fl::Index index = Mini();
    fl::Situation pilot;
    explicit Flown(unsigned docks)
    {
        pilot.ship = index.goods.FindShip("test_fighter");
        CHECK(pilot.ship >= 0);
        index.goods.ships[At(pilot.ship)].docks = docks;
        pilot.closedBases.assign(index.universe.bases.size(), 0);
        pilot.closedJumps.assign(index.universe.jumps.size(), 0);
        pilot.hold = 35;
        pilot.money = 1.0e6;
    }
};

// A universe of one or two systems, written for one test. `solar` is the archetype file; empty: there is none.
class Universe {
public:
    explicit Universe(const char* name) : folder_(std::filesystem::temp_directory_path() / "tradeview-landing" / name)
    {
        std::filesystem::remove_all(folder_);
        std::filesystem::create_directories(folder_);
        Write("InitialWorld.ini", "[locked_gates]\n");
        Write("universe.ini", "[Base]\nnickname = Xa_Base\nsystem = Xa\n[Base]\nnickname = Xb_Base\nsystem = Xb\n"
                              "[system]\nnickname = Xa\nfile = Xa.ini\n[system]\nnickname = Xb\nfile = Xb.ini\n");
        Write("Xb.ini", "[SystemInfo]\n");
    }
    ~Universe()
    {
        std::error_code ec;
        std::filesystem::remove_all(folder_, ec);
    }
    void Write(const char* file, const std::string& text) { std::ofstream(folder_ / file, std::ios::binary) << text; }

    // What there is to dock with at Xa_Base.
    std::string Docks(const char* base = "Xa_Base")
    {
        fl::GameFiles files;
        files.initialWorld = folder_ / "InitialWorld.ini";
        files.solar = {folder_ / "solar.ini"};
        files.universe = {folder_ / "universe.ini"};
        fl::Index index;
        std::string error;
        CHECK(fl::LoadUniverse(files, &index.universe, &error));
        const int at = index.universe.FindBase(base);
        CHECK(at >= 0);
        return std::to_string(at < 0 ? 0u : index.universe.bases[At(at)].docks) + ", " + Word(fl::LandingAt(index, nullptr, at));
    }

private:
    std::filesystem::path folder_;
};

std::string Object(const char* archetype, const char* rest) { return std::string("[Object]\nnickname = Xa_1\narchetype = ") + archetype + "\n" + rest + "\n"; }
constexpr char kStation[] = "[Solar]\nnickname = station\ndocking_sphere = berth, HpA, 6\n[Solar]\nnickname = rock\n";

}  // namespace

// --- the rule -------------------------------------------------------------------------------------------
TEST(landing_the_words_of_the_files)
{
    const struct { const char* word; unsigned dock; } spheres[] = {
        {"berth", Dock::Berth}, {"BERTH", Dock::Berth}, {"ring", Dock::Berth}, {"pad", Dock::Berth}, {"moor_small", Dock::MoorSmall},
        {"moor_medium", Dock::MoorMedium}, {"Moor_Large", Dock::MoorLarge}, {"jump", Dock::AnyShip}, {"airlock", Dock::AnyShip},
        {"moor", Dock::NotKnown}, {"", Dock::NotKnown}};
    for (const auto& one : spheres)
        CHECK_EQ(fl::DockOf(one.word), one.dock);
    CHECK_EQ(fl::DocksFor("can_use_berths"), static_cast<unsigned>(Dock::Berth));
    CHECK_EQ(fl::DocksFor("Can_Use_Med_Moors"), static_cast<unsigned>(Dock::MoorMedium));
    CHECK_EQ(fl::DocksFor("can_use_large_moors"), static_cast<unsigned>(Dock::MoorLarge));
    CHECK_EQ(fl::DocksFor("can_use_anything"), 0u);
}

TEST(landing_what_the_mini_install_s_bases_have)
{
    const auto docks = [](const char* base) { return Mini().universe.bases[At(Base(base))].docks; };
    CHECK_EQ(docks("Aa01_01_Base"), Dock::Berth | Dock::MoorLarge);   // the planet has nothing, its ring has
    CHECK_EQ(docks("Bb01_01_Base"), Dock::Berth | Dock::MoorMedium);  // and the miner in Alpha only names it as its base
    CHECK_EQ(docks("Cc01_01_Base"), Dock::Berth | Dock::MoorMedium);
    CHECK_EQ(docks("Dd01_01_Base"), Dock::Berth | Dock::MoorLarge);
    CHECK_EQ(docks("Bb01_02_Base"), Dock::MoorMedium | Dock::MoorLarge);
    CHECK_EQ(docks("Cc01_02_Base"), 0u);  // its object could take a ship in, and leads nowhere
    CHECK_EQ(docks("Dd01_02_Base"), 0u);
    const int ship = Mini().goods.FindShip("test_fighter");
    CHECK_EQ(Mini().goods.ships[At(ship)].docks, static_cast<unsigned>(Dock::Berth));
}

TEST(landing_where_a_player_s_ship_can_land)
{
    for (const char* const base : kOpen) {
        CHECK_EQ(At(Mini(), nullptr, base), std::string("open"));
        CHECK_EQ(fl::WhyNoLanding(Mini(), nullptr, Base(base)), std::string());
    }
    CHECK_EQ(At(Mini(), nullptr, "Bb01_02_Base"), std::string("wrong dock"));
    CHECK_EQ(At(Mini(), nullptr, "Cc01_02_Base"), std::string("no way in"));
    CHECK_EQ(At(Mini(), nullptr, "Dd01_02_Base"), std::string("no way in"));
    CHECK_EQ(fl::WhyNoLanding(Mini(), nullptr, Base("Bb01_02_Base")),
             std::string("Player ships cannot land here: there are only moorings, for transports and other big ships."));
    for (const char* const base : {"Cc01_02_Base", "Dd01_02_Base"})
        CHECK_EQ(fl::WhyNoLanding(Mini(), nullptr, Base(base)), std::string("Nothing in space leads here."));
    // The same with the bases named, for where it is not said on their own page.
    CHECK_EQ(fl::WhyNoLanding(Mini(), nullptr, Base("Bb01_02_Base"), "A and B"),
             std::string("Player ships cannot land at A and B: there are only moorings, for transports and other big ships."));
    CHECK_EQ(fl::WhyNoLanding(Mini(), nullptr, Base("Dd01_02_Base"), "A"), std::string("Nothing in space leads to A."));
    CHECK_EQ(fl::WhyNoLanding(Mini(), nullptr, Base("Aa01_01_Base"), "A"), std::string());
    CHECK(fl::CanLand(Mini(), nullptr, -1) && fl::CanLand(Mini(), nullptr, 1000));  // no base: nothing is known against it
    CHECK_EQ(fl::WhyNoLanding(Mini(), nullptr, -1), std::string());
}

TEST(landing_goes_by_the_pilot_s_own_ship)
{
    const Flown fighter(Dock::Berth), hauler(Dock::MoorMedium), liner(Dock::MoorLarge), both(Dock::Berth | Dock::MoorMedium), silent(0);
    const auto all = [](const Flown& one) {
        std::string text;
        for (const char* const base : {"Aa01_01_Base", "Bb01_01_Base", "Bb01_02_Base", "Cc01_02_Base"})
            text += (text.empty() ? "" : ", ") + At(one.index, &one.pilot, base);
        return text;
    };
    CHECK_EQ(all(fighter), std::string("open, open, wrong dock, no way in"));
    CHECK_EQ(all(hauler), std::string("wrong dock, open, open, no way in"));
    CHECK_EQ(all(liner), std::string("open, wrong dock, open, no way in"));
    CHECK_EQ(all(both), std::string("open, open, open, no way in"));
    CHECK_EQ(all(silent), all(fighter));  // the file does not say what it may use
    Flown nameless(Dock::MoorMedium);
    nameless.pilot.ship = -1;  // nor is it known what the pilot flies
    CHECK_EQ(all(nameless), all(fighter));

    // A pilot who could use other docks is told of the ship, not of player ships.
    CHECK_EQ(fl::WhyNoLanding(hauler.index, &hauler.pilot, Base("Aa01_01_Base")), std::string("Your ship cannot land here: there is no dock for a ship of its kind."));
    CHECK_EQ(fl::WhyNoLanding(fighter.index, &fighter.pilot, Base("Bb01_02_Base")), fl::WhyNoLanding(Mini(), nullptr, Base("Bb01_02_Base")));
}

// A base is shut out only where everything about its docks was read.
TEST(landing_what_is_not_known_shuts_nobody_out)
{
    Universe made("unknown");
    made.Write("solar.ini", kStation);
    made.Write("Xa.ini", Object("station", "dock_with = Xa_Base"));
    CHECK_EQ(made.Docks(), std::string("1, open"));
    CHECK_EQ(made.Docks("Xb_Base"), std::string("0, no way in"));

    made.Write("Xa.ini", Object("hdd_station", "dock_with = Xa_Base"));  // no such archetype
    CHECK_EQ(made.Docks(), std::string("32, open"));
    made.Write("Xa.ini", "[Object]\nnickname = Xa_1\ndock_with = Xa_Base\n");  // none named
    CHECK_EQ(made.Docks(), std::string("32, open"));

    made.Write("Xa.ini", Object("station", "dock_with = Xa_Base"));
    made.Write("solar.ini", "[Solar]\nnickname = station\ndocking_sphere = hangar, HpA, 6\n");  // no word of the game's
    CHECK_EQ(made.Docks(), std::string("32, open"));
    made.Write("solar.ini", "[Solar]\nnickname = station\n[Solar]\nnickname = rock\n");  // no dock in the whole file: it is not what is looked for
    CHECK_EQ(made.Docks(), std::string("32, open"));
    std::filesystem::remove(std::filesystem::temp_directory_path() / "tradeview-landing" / "unknown" / "solar.ini");
    CHECK_EQ(made.Docks(), std::string("32, open"));
    CHECK_EQ(made.Docks("Xb_Base"), std::string("0, no way in"));  // that nothing leads into this one is known all the same

    // The file of the base's own system cannot be read: what is in it is not known. Nor what it leads to elsewhere: what
    // ships dock with can lie in another system than the base.
    made.Write("solar.ini", kStation);
    std::filesystem::remove(std::filesystem::temp_directory_path() / "tradeview-landing" / "unknown" / "Xa.ini");
    CHECK_EQ(made.Docks(), std::string("32, open"));
    CHECK_EQ(made.Docks("Xb_Base"), std::string("32, open"));
}

TEST(landing_what_an_object_has_to_have)
{
    Universe made("objects");
    made.Write("solar.ini", std::string(kStation) + "[Solar]\nnickname = lock\ndocking_sphere = airlock, HpA, 6\n"
                                                    "[Solar]\nnickname = miner\ndocking_sphere = moor_large, HpA, 6\ndocking_sphere = moor_small, HpB, 6\n");
    made.Write("Xa.ini", Object("station", "base = Xa_Base"));
    CHECK_EQ(made.Docks(), std::string("0, no way in"));  // it is the base, and docks with nothing
    made.Write("Xa.ini", Object("rock", "base = Xa_Base\ndock_with = Xa_Base"));
    CHECK_EQ(made.Docks(), std::string("32, open"));      // known, and without a dock: what the game does there was not read, so open
    made.Write("Xa.ini", Object("lock", "dock_with = xa_base"));
    CHECK_EQ(made.Docks(), std::string("16, open"));      // the game asks nothing of the ship there
    made.Write("Xa.ini", Object("MINER", "dock_with = Xa_Base"));
    CHECK_EQ(made.Docks(), std::string("10, wrong dock"));
    made.Write("Xa.ini", Object("miner", "dock_with = Xa_Base") + Object("station", "dock_with = Xa_Base"));
    CHECK_EQ(made.Docks(), std::string("11, open"));      // one door is enough
    made.Write("Xb.ini", Object("station", "dock_with = Xa_Base"));
    made.Write("Xa.ini", Object("miner", "dock_with = Xa_Base"));
    CHECK_EQ(made.Docks(), std::string("11, open"));      // also in another system
}

// --- what follows from it --------------------------------------------------------------------------------
// One may begin where the pilot is docked: the story has brought them in. It is no end for one all the same, nor for a round
// trip, which comes back: once they have left they are as shut out as anybody.
TEST(landing_no_route_ends_where_no_ship_can_land)
{
    fl::Situation docked;
    docked.hold = 10;
    for (const char* const start : {"", "Bb01_02_Base", "Cc01_02_Base"}) {  // these two sell water, cheaper than anybody
        docked.base = *start != '\0' ? Base(start) : -1;
        for (const bool roundTrip : {false, true})
            for (const bool anywhere : {false, true}) {
                fl::RouteQuery query;
                query.cargo = 10;
                query.limit = 1000;
                query.roundTrip = roundTrip;
                query.sellAnywhere = anywhere;
                query.pilot = *start != '\0' ? &docked : nullptr;
                const std::vector<fl::Route> routes = fl::FindRoutes(Mini(), query);
                CHECK(!routes.empty());
                bool fromHere = false;
                for (const fl::Route& route : routes) {
                    const bool here = query.pilot != nullptr && route.out.buyBase == docked.base;
                    fromHere = fromHere || here;
                    CHECK((here || !IsShut(route.out.buyBase)) && !IsShut(route.out.sellBase) &&
                          (!route.hasBack || (!IsShut(route.back.buyBase) && !IsShut(route.back.sellBase))));
                }
                CHECK_EQ(fromHere, query.pilot != nullptr && !roundTrip);
            }
    }
}

// The living market may have such a base pay more than ever, and one that sells ask next to nothing: the lists by the prices the game charges
// now are the same as without these prices, to the credit.
TEST(landing_no_living_price_makes_a_trade_end_where_no_ship_can_land)
{
    const int gold = Mini().goods.FindGood("commodity_gold"), water = Mini().goods.FindGood("commodity_water");
    const fl::AskedPrices living({{Base("Bb01_02_Base"), gold, 9000.0}, {Base("Cc01_02_Base"), gold, 8000.0}, {Base("Dd01_02_Base"), gold, 7000.0}, {Base("Bb01_02_Base"), water, 1.0}});
    for (const bool roundTrip : {false, true})
        for (const bool anywhere : {false, true}) {
            fl::RouteQuery query;
            query.cargo = 10;
            query.limit = 1000;
            query.roundTrip = roundTrip;
            query.sellAnywhere = anywhere;
            const std::vector<fl::Route> before = fl::FindRoutes(Mini(), query);
            query.asked = &living;
            const std::vector<fl::Route> now = fl::FindRoutes(Mini(), query);
            CHECK(!now.empty());
            CHECK_EQ(now.size(), before.size());
            for (size_t i = 0; i < now.size() && i < before.size(); ++i)
                CHECK(now[i].out.buyBase == before[i].out.buyBase && now[i].out.sellBase == before[i].out.sellBase && now[i].profit == before[i].profit);
        }
    fl::TradeRules rules;
    rules.asked = &living;
    const std::vector<fl::Contraband> goods = fl::FindContraband(Mini(), rules);
    CHECK(!goods.empty());
    for (const fl::Contraband& one : goods) {
        CHECK(!IsShut(one.buyBase) && !IsShut(one.sellBase));
        for (const fl::Dealer& dealer : one.buyers)
            CHECK(!IsShut(dealer.base));
    }
}

TEST(landing_a_route_a_ship_can_no_longer_land_for_is_dropped)
{
    fl::RouteQuery query;
    query.cargo = 10;
    const std::vector<fl::Route> routes = fl::FindRoutes(Mini(), query);
    CHECK(!routes.empty());
    if (routes.empty())
        return;
    fl::Route route = routes[0];
    CHECK(fl::StillTraded(Mini(), route, nullptr));
    route.out.sellBase = Base("Bb01_02_Base");
    CHECK(!fl::StillTraded(Mini(), route, nullptr));
    // From one planet's ring to another's, where ships of the middle size have no mooring.
    const Flown fighter(Dock::Berth), hauler(Dock::MoorMedium);
    CHECK(fl::StillTraded(fighter.index, routes[0], nullptr, &fighter.pilot));
    CHECK(!fl::StillTraded(hauler.index, routes[0], nullptr, &hauler.pilot));

    // Begun where the story had brought the pilot, who has left since with the load: where it began is behind them.
    fl::Situation pilot;
    pilot.base = Base("Cc01_02_Base");
    query.pilot = &pilot;
    const std::vector<fl::Route> found = fl::FindRoutes(Mini(), query);
    const auto out = std::find_if(found.begin(), found.end(), [&](const fl::Route& one) { return one.out.buyBase == pilot.base && one.out.sellBase == Base("Aa01_01_Base"); });
    CHECK(out != found.end());
    if (out == found.end())
        return;
    route = *out;
    pilot.base = -1;
    CHECK(fl::StillTraded(Mini(), route, nullptr, &pilot));
    route.hasBack = true;  // with a load back to it as well, it would end there
    route.back = routes[0].out;
    route.back.good = Mini().goods.FindGood("commodity_gold");
    route.back.buyBase = route.out.sellBase;
    route.back.sellBase = route.out.buyBase;
    CHECK(!fl::StillTraded(Mini(), route, nullptr, &pilot));
}

TEST(landing_no_contraband_goes_where_no_ship_can_land)
{
    fl::Index index = Mini();
    for (fl::MarketGood& line : index.markets.bases[At(Base("Cc01_02_Base"))].goods) {  // water it sells anyway
        if (line.good != index.goods.FindGood("commodity_gold"))
            continue;
        line.sells = true;
        line.multiplier = 0.1;  // nowhere for less
    }
    const fl::Situation nobody;
    fl::Situation hideout, wreck;
    hideout.base = Base("Dd01_02_Base");  // which has nothing for sale
    wreck.base = Base("Cc01_02_Base");
    for (const fl::Situation* const pilot : {static_cast<const fl::Situation*>(nullptr), &nobody, static_cast<const fl::Situation*>(&hideout), static_cast<const fl::Situation*>(&wreck)}) {
        // Where the pilot is docked is a place to begin at, and no end.
        const int here = pilot != nullptr ? pilot->base : -1;
        const bool buysHere = pilot == &wreck;
        fl::TradeRules rules;
        rules.pilot = pilot;
        const std::vector<fl::Contraband> goods = fl::FindContraband(index, rules);
        CHECK_EQ(goods.size(), size_t(1));  // gold
        for (const fl::Contraband& one : goods) {
            CHECK(!one.buyers.empty() && !IsShut(one.sellBase));
            CHECK(buysHere ? one.buyBase == here && one.cheapest == here : !IsShut(one.buyBase) && !IsShut(one.cheapest));
            for (const std::vector<fl::Dealer>& dealers : {one.buyers, fl::Fences(one)})
                for (const fl::Dealer& dealer : dealers)
                    CHECK(!IsShut(dealer.base));
            CHECK_EQ(std::count_if(one.sellers.begin(), one.sellers.end(), [](const fl::Dealer& dealer) { return IsShut(dealer.base); }), buysHere ? 1 : 0);
        }
        for (const char* const base : kShut) {
            CHECK(!fl::LetsIn(index, pilot, Base(base)));
            CHECK_EQ(fl::CanBuyAt(index, pilot, Base(base)), Base(base) == here);
            for (const char* const other : kOpen) {
                CHECK(fl::LawfulCargo(index, rules, Base(other), Base(base)).empty());
                CHECK(Base(base) == here || fl::LawfulCargo(index, rules, Base(base), Base(other)).empty());
            }
        }
        CHECK_EQ(fl::LawfulCargo(index, rules, Base("Cc01_02_Base"), Base("Aa01_01_Base")).size(), size_t(buysHere ? 1 : 0));
        for (const char* const base : kOpen)
            CHECK(fl::LetsIn(index, pilot, Base(base)) && fl::CanBuyAt(index, pilot, Base(base)));

        fl::PatrolMap map;
        fl::LoadPatrols(index, &map);
        fl::RunQuery query;
        query.hold = 10;
        query.limit = 100;
        std::vector<fl::RunOffer> closed;
        const std::vector<fl::RunOffer> open = fl::BestRuns(index, map, rules, query, &closed);
        CHECK(!open.empty());
        CHECK_EQ(std::any_of(open.begin(), open.end(), [here](const fl::RunOffer& run) { return run.run.buyBase == here; }), buysHere);
        for (const std::vector<fl::RunOffer>& runs : {open, closed})
            for (const fl::RunOffer& run : runs)
                CHECK((!IsShut(run.run.buyBase) || (run.run.buyBase == here && run.back.good < 0)) && !IsShut(run.run.sellBase));
    }
}

TEST(landing_no_way_to_a_faction_s_regard_leads_where_no_ship_can_land)
{
    const fl::Index& index = Mini();
    fl::RepRules rules;
    fl::LoadRepRules(std::filesystem::path(TV_FIXTURE_DIR) / "rep", index.factions, index.universe, &rules);
    const auto offers = [&](int faction, int docked = -1) {
        fl::Situation pilot;
        pilot.base = docked;
        pilot.system = docked >= 0 ? index.universe.bases[At(docked)].system : index.universe.FindSystem("Aa01");
        pilot.money = 1.0e6;
        pilot.closedJumps.assign(index.universe.jumps.size(), 0);
        fl::RepQuery query;
        query.faction = faction;
        query.pilot = &pilot;
        const fl::RepPlan plan = fl::PlanStanding(index, rules, query);
        std::vector<int> bases;
        for (const fl::RepWay* const way : {&plan.bribe, &plan.jobs})
            for (const fl::RepPlace& place : way->places)
                bases.push_back(place.base);
        return bases;
    };
    const int faction = index.factions.Find("li_p_grp");
    const size_t before = offers(faction).size();
    CHECK(before > 0);
    // What is offered at Beta Station and on Planet Alpha is offered at the other three as well.
    std::vector<fl::RepBase> more;
    for (const fl::RepBase& base : rules.bases)
        if (base.base == Base("Aa01_01_Base") || base.base == Base("Bb01_01_Base"))
            for (const char* const shut : kShut) {
                more.push_back(base);
                more.back().base = Base(shut);
            }
    CHECK_EQ(more.size(), size_t(6));
    rules.bases.insert(rules.bases.end(), more.begin(), more.end());
    const std::vector<int> after = offers(faction);
    CHECK_EQ(after.size(), before);
    CHECK(std::none_of(after.begin(), after.end(), IsShut));
    // But for one the pilot is docked in: whoever is there to talk to is across the room.
    for (const char* const shut : kShut) {
        const std::vector<int> there = offers(faction, Base(shut));
        CHECK(std::count(there.begin(), there.end(), Base(shut)) > 0);
        CHECK(std::all_of(there.begin(), there.end(), [shut](int base) { return base == Base(shut) || !IsShut(base); }));
    }

    // Nor is any of them among the bases that a faction's regard decides about.
    fl::Situation pilot;
    pilot.standing = {{"li_p_grp", -0.5}, {"fc_b_grp", -0.5}};
    pilot.cargo = {{index.goods.FindGood("commodity_gold"), 1}};
    const std::vector<fl::Stake> stakes = fl::FactionsAtStake(index, rules, pilot, nullptr);
    CHECK(std::any_of(stakes.begin(), stakes.end(), [&](const fl::Stake& stake) { return stake.faction == faction; }));
    for (const fl::Stake& stake : stakes)
        CHECK(std::none_of(stake.bases.begin(), stake.bases.end(), IsShut) && std::none_of(stake.markets.begin(), stake.markets.end(), IsShut));
}

// Who trades a thing is still told of all of them: Items marks the ones no ship can land at.
TEST(landing_who_trades_a_thing_is_not_kept_back)
{
    const fl::GoodListings gold = fl::WhoTrades(Mini(), Mini().goods.FindGood("commodity_gold"));
    CHECK_EQ(gold.buyers.size(), size_t(6));
    CHECK_EQ(std::count_if(gold.buyers.begin(), gold.buyers.end(), [](const fl::Listing& one) { return IsShut(one.base); }), 3);
}
