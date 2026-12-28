// The game draws on a thread whose floating point unit Direct3D 8 has set to single precision (it does
// that when a device is made without D3DCREATE_FPU_PRESERVE), and the window's pages call the library
// on that very thread. What is worked out there has to come out as it does anywhere else.
//
// This program is built for SSE2, which that setting does not touch, but for one thing: a double that
// a function hands back sits in the old unit, and the compiler likes to multiply it right there. So a
// standing that takes 26 ships in one thread took 25 in the other. See fldata/doubles.h.
#include "testing.h"
#include "fixture_install.h"
#include "fulldata.h"

#include "fldata/repplan.h"
#include "fldata/routes.h"
#include "fldata/smuggle.h"
#include "fldata/starmap.h"

#include <cfloat>
#include <cmath>
#include <cstdio>

namespace {

// The old unit as Direct3D 8 leaves it, for as long as this lives.
class GamesThread {
public:
    GamesThread()
    {
        _controlfp_s(&before_, 0, 0);
        unsigned now = 0;
        _controlfp_s(&now, _PC_24, _MCW_PC);
    }
    ~GamesThread()
    {
        unsigned now = 0;
        _controlfp_s(&now, before_, _MCW_PC);
    }

private:
    unsigned before_ = 0;
};

template <class F>
auto OnGamesThread(F work)
{
    const GamesThread here;
    return work();
}

const fl::Index& Mini()
{
    static fl::Index index;
    static bool loaded = false;
    if (!loaded) {
        std::string error;
        loaded = fl::BuildIndex(MiniExe(), &index, &error);
        CHECK(loaded);
    }
    return index;
}

bool SameWay(const fl::RepWay& a, const fl::RepWay& b)
{
    bool same = a.with == b.with && a.state == b.state && a.untilNeutral == b.untilNeutral && a.untilFriendly == b.untilFriendly && a.before == b.before && a.after == b.after &&
                a.others.size() == b.others.size() && a.places.size() == b.places.size();
    for (size_t i = 0; same && i < a.others.size(); ++i)
        same = a.others[i].faction == b.others[i].faction && a.others[i].before == b.others[i].before && a.others[i].after == b.others[i].after;
    for (size_t i = 0; same && i < a.places.size(); ++i)
        same = a.places[i].base == b.places[i].base && a.places[i].cost == b.places[i].cost && a.places[i].first.size() == b.places[i].first.size();
    return same;
}

bool SamePlan(const fl::RepPlan& a, const fl::RepPlan& b)
{
    bool same = SameWay(a.bribe, b.bribe) && SameWay(a.jobs, b.jobs) && a.fights.size() == b.fights.size() && a.detours.size() == b.detours.size();
    for (size_t i = 0; same && i < a.fights.size(); ++i)
        same = SameWay(a.fights[i], b.fights[i]);
    for (size_t i = 0; same && i < a.detours.size(); ++i)
        same = SameWay(a.detours[i], b.detours[i]);
    return same;
}

// The prices of an index, each asked for on both threads: how many come out differently.
int PricesThatDiffer(const fl::Index& index, int* asked)
{
    int differ = 0;
    for (size_t base = 0; base < index.baseNames.size(); ++base)
        for (size_t good = 0; good < index.goods.goods.size(); ++good) {
            if (index.Offer(static_cast<int>(base), static_cast<int>(good)) == nullptr)
                continue;
            const auto price = [&]() { return index.PriceAt(static_cast<int>(base), static_cast<int>(good)); };
            const double usual = price(), there = OnGamesThread(price);
            ++*asked;
            differ += usual != there;
        }
    return differ;
}

// The routes for one hold and purse: how many come out differently, in their load, their price or
// their place in the list.
int RoutesThatDiffer(const fl::Index& index, int cargo, double credits, int* asked)
{
    fl::RouteQuery query;
    query.cargo = cargo;
    query.credits = credits;
    query.limit = 200000;
    const std::vector<fl::Route> usual = fl::FindRoutes(index, query), there = OnGamesThread([&]() { return fl::FindRoutes(index, query); });
    CHECK_EQ(there.size(), usual.size());
    int differ = 0;
    for (size_t i = 0; i < std::min(usual.size(), there.size()); ++i) {
        const fl::Leg &a = usual[i].out, &b = there[i].out;
        differ += a.good != b.good || a.buyBase != b.buyBase || a.sellBase != b.sellBase || a.units != b.units || a.profit != b.profit;
    }
    *asked += static_cast<int>(usual.size());
    return differ;
}

// The runs with contraband for one hold and purse.
int RunsThatDiffer(const fl::Index& index, const fl::PatrolMap& map, double credits, int* asked)
{
    fl::RunQuery query;
    query.hold = 275;
    query.credits = credits;
    query.limit = 200;
    const auto best = [&]() { return fl::BestRuns(index, map, fl::TradeRules(), query); };
    const std::vector<fl::RunOffer> usual = best(), there = OnGamesThread(best);
    CHECK_EQ(there.size(), usual.size());
    int differ = 0;
    for (size_t i = 0; i < std::min(usual.size(), there.size()); ++i) {
        const fl::RunOffer &a = usual[i], &b = there[i];
        differ += a.run.good != b.run.good || a.run.buyBase != b.run.buyBase || a.run.sellBase != b.run.sellBase || a.units != b.units || a.cost != b.cost ||
                  a.profit != b.profit || a.expected != b.expected || a.backUnits != b.backUnits || a.backProfit != b.backProfit;
    }
    *asked += static_cast<int>(usual.size());
    return differ;
}

}  // namespace

TEST(precision_counts_of_the_planner)
{
    const fl::Index& index = Mini();
    fl::RepRules rules;
    fl::LoadRepRules(std::filesystem::path(TV_FIXTURE_DIR) / "rep", index.factions, index.universe, &rules);
    fl::Situation pilot;
    pilot.closedJumps.assign(index.universe.jumps.size(), 0);
    fl::RepQuery query;
    query.pilot = &pilot;
    const auto plan = [&]() { return fl::PlanStanding(index, rules, query); };

    // 0.1 below the mark, at 0.004 a ship: the 25th brings it to the mark, where it is still hostile.
    pilot.standing = {{"li_n_grp", -0.7}};
    query.faction = index.factions.Find("li_n_grp");
    const fl::RepPlan there = OnGamesThread(plan);
    int found = 0;
    for (const fl::RepWay& way : there.fights)
        if (way.with == index.factions.Find("fc_b_grp")) {
            ++found;
            CHECK_EQ(way.untilNeutral, 26);
            CHECK_EQ(way.untilFriendly, 325);
        }
    CHECK_EQ(found, 1);

    // Every faction at every hundredth.
    int differ = 0;
    for (const char* const faction : {"li_n_grp", "li_p_grp", "fc_b_grp", "fc_a_grp"})
        for (int hundredths = -90; hundredths <= 90; ++hundredths) {
            pilot.standing = {{faction, hundredths / 100.0}};
            query.faction = index.factions.Find(faction);
            differ += !SamePlan(plan(), OnGamesThread(plan));
        }
    CHECK_EQ(differ, 0);
}

TEST(precision_prices_and_loads)
{
    int prices = 0, routes = 0;
    CHECK_EQ(PricesThatDiffer(Mini(), &prices), 0);
    CHECK(prices > 10);
    for (int credits = 0; credits <= 20000; credits += 250)
        CHECK_EQ(RoutesThatDiffer(Mini(), 100, credits, &routes), 0);
    CHECK(routes > 100);

    fl::PatrolMap map;
    fl::LoadPatrols(Mini(), &map);
    int runs = 0;
    for (int credits = 0; credits <= 5000; credits += 100)
        CHECK_EQ(RunsThatDiffer(Mini(), map, credits, &runs), 0);
    CHECK(runs > 50);
}

// It is a difference, and it is handed back: both can happen in the old unit.
TEST(precision_what_a_run_brings)
{
    fl::RunOffer offer;
    offer.units = 35;
    offer.cost = 6615.0;
    offer.profit = 33548.0;
    int differ = 0;
    for (int passed = 1; passed < 100; ++passed) {
        offer.run.ways[static_cast<size_t>(fl::WayChoice::Balanced)].watch.passed = passed / 100.0;
        const auto brings = [&]() { return fl::ExpectedBy(offer, fl::WayChoice::Balanced); };
        const double usual = brings(), there = OnGamesThread(brings);
        differ += usual != there;
    }
    CHECK_EQ(differ, 0);
}

TEST(precision_marks_of_the_chart)
{
    // A fortune that has more digits than single precision holds.
    const std::vector<fl::ChartSave> saves = {{0.0, 500.0, 1}, {36000.0, 987654321.0, 30}};
    for (int marks = 1; marks < 40; ++marks) {
        const auto made = [&]() { return fl::MakeCreditsChart(saves, fl::DrawBox{0.0f, 0.0f, 600.0f, 100.0f}, marks, marks); };
        const fl::CreditsChart usual = made(), there = OnGamesThread(made);
        CHECK_EQ(there.credits, usual.credits);
        CHECK_EQ(there.creditsStep, usual.creditsStep);
        CHECK_EQ(there.secondsStep, usual.secondsStep);
    }
}

TEST(precision_real_install)
{
    const fl::Index* index = fulldata::Install();
    if (index == nullptr)
        return;
    int prices = 0, routes = 0, differ = 0;
    const int pricesDiffer = PricesThatDiffer(*index, &prices);
    CHECK_EQ(pricesDiffer, 0);
    for (const double credits : {1000.0, 12345.0, 50000.0, 250000.0})
        differ += RoutesThatDiffer(*index, 275, credits, &routes);
    CHECK_EQ(differ, 0);
    fl::PatrolMap map;
    fl::LoadPatrols(*index, &map);
    int runs = 0, runsDiffer = 0;
    for (const double credits : {1000.0, 12345.0, 250000.0})
        runsDiffer += RunsThatDiffer(*index, map, credits, &runs);
    CHECK_EQ(runsDiffer, 0);
    std::printf("    on the game's thread %d of %d prices, %d of %d routes and %d of %d runs with contraband come out differently\n", pricesDiffer, prices, differ, routes,
                runsDiffer, runs);
}
