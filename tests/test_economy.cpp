// The living market's model: what moves a price, by how much, for how long, and what never happens.
//
// The mini install has one base in each system. Where bases of one system are needed, they are moved together here.
#include "testing.h"

#include <algorithm>
#include <chrono>
#include <cmath>
#include <limits>
#include <map>
#include <set>
#include <string>
#include <vector>

#include "fixture_install.h"
#include "fldata/economy.h"
#include "fldata/flhash.h"
#include "fldata/landing.h"

namespace {

namespace eco = fl::economy;
using fl::EconomyNow;
using fl::EconomyPast;
using fl::MarketEvent;
using fl::MarketTrade;
using fl::MovedMarket;

constexpr double kHour = 3600.0;

const fl::Index& WithTheShutBases()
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

// The same without a market at the three bases no ship can land at (landing.h): one base in each system trades, so that what a sale does
// to the others of its system can be told apart.
const fl::Index& Mini()
{
    static const fl::Index index = [] {
        fl::Index open = WithTheShutBases();
        for (size_t base = 0; base < open.markets.bases.size(); ++base)
            if (!fl::CanLand(open, nullptr, static_cast<int>(base)))
                open.markets.bases[base].goods.clear();
        return open;
    }();
    return index;
}

int Base(const char* nickname) { return Mini().universe.FindBase(nickname); }
int Good(const char* nickname) { return Mini().goods.FindGood(nickname); }
int Alpha() { return Base("Aa01_01_Base"); }  // sells gold (50) and engines (500), takes water (40)
int Beta() { return Base("Bb01_01_Base"); }   // takes gold (150), sells water (10)
int Gamma() { return Base("Cc01_01_Base"); }  // takes gold (200) and engines (700)
int Delta() { return Base("Dd01_01_Base"); }  // takes gold (300) and water (60)
int Gold() { return Good("commodity_gold"); }
int Water() { return Good("commodity_water"); }
int Engines() { return Good("commodity_engines"); }

fl::MarketGood* Line(fl::Index* index, int base, int good)
{
    for (fl::MarketGood& line : index->markets.bases[static_cast<size_t>(base)].goods)
        if (line.good == good)
            return &line;
    return nullptr;
}

// The mini install with all four bases in one system.
fl::Index OneSystem()
{
    fl::Index index = Mini();
    for (const int base : {Beta(), Gamma(), Delta()})
        index.universe.bases[static_cast<size_t>(base)].system = index.universe.bases[static_cast<size_t>(Alpha())].system;
    return index;
}

EconomyPast Past(double now, std::vector<MarketTrade> trades = {})
{
    EconomyPast past;
    past.seed = fl::CareerSeed("Trent", 1);
    past.now = now;
    past.trades = std::move(trades);
    return past;
}

// How far the pilot's own trades have moved a price; 0 if it is at rest.
double ByPilot(const EconomyNow& now, int base, int good)
{
    const MovedMarket* const market = now.Find(base, good);
    return market != nullptr ? market->byPilot : 0.0;
}

// A seed with which nothing happens in the world for the first so many seconds; or nothing to those goods, where the world is to be
// quiet for so long that something is bound to happen somewhere.
uint64_t QuietSeed(const fl::Index& index, double until, const std::vector<int>& goods = {})
{
    for (uint64_t next = 1; next < 200000; ++next) {
        bool quiet = true;
        for (double at = 0.0; quiet && at <= until; at += 0.25 * kHour) {
            EconomyPast past;
            past.seed = next;
            past.now = at;
            for (const MarketEvent& event : fl::WorkOutEconomy(index, past, 1.0).events)
                quiet = quiet && !(goods.empty() || (index.universe.bases[static_cast<size_t>(Alpha())].system == event.system && std::count(goods.begin(), goods.end(), event.good) != 0));
        }
        if (quiet)
            return next;
    }
    CHECK(!"a seed with a quiet world");
    return 1;
}

// Numbers that look like chance and are the same in every run.
class Chance {
public:
    explicit Chance(uint64_t seed) : state_(seed * 0x9E3779B97F4A7C15ull + 1) {}
    int Below(int count)
    {
        state_ ^= state_ << 13;
        state_ ^= state_ >> 7;
        state_ ^= state_ << 17;
        return static_cast<int>(state_ % static_cast<uint64_t>(count));
    }
    double Part() { return Below(1000001) / 1000000.0; }

private:
    uint64_t state_;
};

std::string Say(const EconomyNow& now)
{
    std::string text;
    char line[240];
    for (const MovedMarket& market : now.markets) {
        snprintf(line, sizeof(line), "%d %d %.17g %.17g %.17g %.17g %d %.17g\n", market.base, market.good, market.factor, market.price, market.byPilot, market.byEvents,
                 market.event, market.secondsToRest);
        text += line;
    }
    for (const MarketEvent& event : now.events) {
        snprintf(line, sizeof(line), "%d %d %d %.17g %.17g %.17g %.17g\n", event.shortage, event.system, event.good, event.begins, event.ends, event.most, event.now);
        text += line;
    }
    return text;
}

}  // namespace

// --- what moves a price ---------------------------------------------------------------------------------

TEST(economy_with_nothing_traded_only_events_move_anything)
{
    int moved = 0;
    for (double at = 0.0; at < 40.0 * kHour; at += kHour) {
        const EconomyNow now = fl::WorkOutEconomy(Mini(), Past(at), 1.0);
        CHECK_EQ(now.at, at);
        for (const MovedMarket& market : now.markets) {
            CHECK_EQ(market.byPilot, 0.0);
            CHECK_EQ(market.secondsToRest, 0.0);
            CHECK(market.event >= 0);
            ++moved;
        }
    }
    CHECK(moved > 0);
    EconomyPast quiet = Past(0.0);
    quiet.seed = QuietSeed(Mini(), 0.0);
    const EconomyNow rest = fl::WorkOutEconomy(Mini(), quiet, 1.0);
    CHECK(rest.markets.empty());
    CHECK_EQ(rest.FactorAt(Alpha(), Gold()), 1.0);
}

TEST(economy_selling_makes_a_good_cheaper_and_buying_moves_nothing)
{
    EconomyPast past = Past(kHour, {{kHour, Alpha(), Gold(), 200}, {kHour, Beta(), Gold(), -200}});
    past.seed = QuietSeed(Mini(), kHour);
    const EconomyNow now = fl::WorkOutEconomy(Mini(), past, 1.0);
    CHECK_EQ(now.markets.size(), size_t(1));
    const MovedMarket* const sold = now.Find(Beta(), Gold());
    CHECK(sold != nullptr);
    if (sold == nullptr)
        return;
    // 30,000 credits' worth, and 60,000 go half of the way.
    CHECK_NEAR(sold->factor, 1.0 - 0.35 * 30000.0 / 90000.0, 1e-12);
    CHECK_EQ(sold->filePrice, 150.0);
    CHECK_EQ(sold->price, 133.0);  // 132.5: it falls by the 17 whole credits that are in the move
    CHECK(sold->secondsToRest > 0.0);
    CHECK_EQ(now.FactorAt(Beta(), Gold()), sold->factor);
    CHECK_EQ(now.FactorAt(Beta(), Water()), 1.0);
    CHECK_EQ(now.FactorAt(Alpha(), Gold()), 1.0);
}

// A market line says twice whether the base has the good for sale: by its flag and by its stock. In the game's files the two agree. In a mod's
// they may not, and then the good counts as for sale: its price stays, whoever trades it and whatever happens.
TEST(economy_a_line_whose_flag_and_stock_disagree_never_moves)
{
    const fl::Index agrees = OneSystem();
    const std::vector<MarketTrade> sold = {{1000.0, Gamma(), Gold(), -400}, {1000.0, Delta(), Gold(), -400}};
    CHECK(fl::WorkOutEconomy(agrees, Past(2000.0, sold), 1.0).Find(Gamma(), Gold()) != nullptr);
    struct Said { bool sells; int least, most; };
    for (const Said said : {Said{false, 0, 1}, Said{false, 150, 0}, Said{false, 150, 500}, Said{true, 0, 0}}) {
        fl::Index index = agrees;
        fl::MarketGood* const line = Line(&index, Gamma(), Gold());
        line->sells = said.sells;
        line->stockMin = said.least;
        line->stockMax = said.most;
        CHECK(fl::HasForSale(*line));
        const EconomyNow now = fl::WorkOutEconomy(index, Past(2000.0, sold), 1.0);
        CHECK(now.Find(Gamma(), Gold()) == nullptr);
        CHECK(now.Find(Delta(), Gold()) != nullptr);  // that base only takes it
        int moved = 0, events = 0;
        for (uint64_t seed = 1; seed <= 200; ++seed) {
            EconomyPast past = Past(30.0 * kHour, sold);
            past.seed = seed;
            const EconomyNow later = fl::WorkOutEconomy(index, past, 2.0);
            for (const MarketEvent& event : later.events)
                events += event.good == Gold();
            moved += later.Find(Gamma(), Gold()) != nullptr;
        }
        CHECK_EQ(moved, 0);
        CHECK(events > 0);
    }
}

TEST(economy_goes_by_what_the_goods_are_worth_and_not_by_how_many_they_are)
{
    // At Gamma gold is 200 and engines are 700.
    const EconomyNow now = fl::WorkOutEconomy(Mini(), Past(0.0, {{0.0, Gamma(), Gold(), -70}, {0.0, Gamma(), Engines(), -20}}), 1.0);
    CHECK(ByPilot(now, Gamma(), Gold()) < -0.03);
    CHECK_NEAR(ByPilot(now, Gamma(), Gold()), ByPilot(now, Gamma(), Engines()), 1e-12);
    const EconomyNow few = fl::WorkOutEconomy(Mini(), Past(0.0, {{0.0, Gamma(), Gold(), -70}, {0.0, Gamma(), Engines(), -70}}), 1.0);
    CHECK(ByPilot(few, Gamma(), Engines()) < 2.0 * ByPilot(few, Gamma(), Gold()));
}

TEST(economy_every_load_more_moves_a_market_further_and_each_by_less)
{
    double before = 0.0, step = 1.0;
    std::vector<MarketTrade> trades;
    for (int load = 0; load < 12; ++load) {
        trades.push_back({0.0, Delta(), Gold(), -100});
        const double down = -ByPilot(fl::WorkOutEconomy(Mini(), Past(0.0, trades), 1.0), Delta(), Gold());
        CHECK(down > before);
        CHECK(down - before < step);
        step = down - before;
        before = down;
    }
    CHECK(before < eco::kLowest);
    // And in one go it is the same as in twelve.
    CHECK_NEAR(-ByPilot(fl::WorkOutEconomy(Mini(), Past(0.0, {{0.0, Delta(), Gold(), -1200}}), 1.0), Delta(), Gold()), before, 1e-12);
}

TEST(economy_other_takers_of_the_system_feel_a_part_and_everybody_else_nothing)
{
    const std::vector<MarketTrade> trades = {{0.0, Delta(), Gold(), -100}};
    const EconomyNow apart = fl::WorkOutEconomy(Mini(), Past(0.0, trades), 1.0);
    const double own = ByPilot(apart, Delta(), Gold());
    CHECK(own < -0.1);
    for (const MovedMarket& market : apart.markets)
        CHECK(market.byPilot == 0.0 || (market.base == Delta() && market.good == Gold()));

    const fl::Index together = OneSystem();
    const EconomyNow near = fl::WorkOutEconomy(together, Past(0.0, trades), 1.0);
    CHECK_NEAR(ByPilot(near, Delta(), Gold()), own, 1e-12);
    for (const int base : {Beta(), Gamma()})
        CHECK_NEAR(ByPilot(near, base, Gold()), own * eco::kNeighbours, 1e-12);
    CHECK(near.Find(Alpha(), Gold()) == nullptr);  // that one has it for sale
    for (const MovedMarket& market : near.markets)
        CHECK(market.byPilot == 0.0 || market.good == Gold());  // no other good
    // What was sold at two of them adds up.
    const EconomyNow both = fl::WorkOutEconomy(together, Past(0.0, {{0.0, Delta(), Gold(), -100}, {0.0, Beta(), Gold(), -200}}), 1.0);
    CHECK_NEAR(ByPilot(both, Delta(), Gold()), own * (1.0 + eco::kNeighbours), 1e-12);
    CHECK_NEAR(ByPilot(both, Gamma(), Gold()), 2.0 * own * eco::kNeighbours, 1e-12);
    // And what is traded where it is for sale is felt nowhere, bought or sold.
    for (const int units : {4000, -4000})
        CHECK_EQ(ByPilot(fl::WorkOutEconomy(together, Past(0.0, {{0.0, Alpha(), Gold(), units}}), 1.0), Beta(), Gold()), 0.0);
}

// (Whether there is anything to be had for nothing: test_economy_loops.cpp.)

TEST(economy_a_run_flown_again_and_again_pays_less_each_time)
{
    EconomyPast past = Past(0.0);
    past.seed = QuietSeed(Mini(), 6.0 * kHour);
    const auto price = [&past](int base) {
        const MovedMarket* const market = fl::WorkOutEconomy(Mini(), past, 1.0).Find(base, Engines());
        return market != nullptr ? market->price : Mini().PriceAt(base, Engines());
    };
    double before = 1e9, first = 0.0, last = 0.0;
    for (int trip = 0; trip < 8; ++trip) {
        const double cost = price(Alpha());
        CHECK_EQ(cost, 500.0);
        past.trades.push_back({past.now, Alpha(), Engines(), 50});
        past.now += 0.25 * kHour;
        const double each = price(Gamma()) - cost;
        past.trades.push_back({past.now, Gamma(), Engines(), -50});
        past.now += 0.25 * kHour;
        CHECK(each < before);
        before = each;
        (trip == 0 ? first : last) = each;
    }
    CHECK_EQ(first, 200.0);  // the first time at the prices of the files
    CHECK(last < 100.0 && last > 0.0);
}

// --- back to rest -------------------------------------------------------------------------------------------

TEST(economy_drifts_back_with_time_played_and_ends_at_rest)
{
    EconomyPast past = Past(0.0, {{0.0, Beta(), Gold(), -200}});
    const fl::Index together = OneSystem();  // Beta is in Alpha's system here, for QuietSeed's sake
    past.seed = QuietSeed(together, 24.0 * kHour, {Gold()});
    past.now = 0.0;
    const EconomyNow fresh = fl::WorkOutEconomy(together, past, 1.0);
    const double back = fresh.Find(Beta(), Gold()) == nullptr ? 0.0 : fresh.Find(Beta(), Gold())->secondsToRest;
    CHECK(back > 2.0 * kHour && back < 6.0 * kHour);
    double before = 1.0;
    for (past.now = 0.0; past.now < back - 600.0; past.now += 600.0) {
        const EconomyNow now = fl::WorkOutEconomy(together, past, 1.0);
        const MovedMarket* const gold = now.Find(Beta(), Gold());
        CHECK(gold != nullptr);
        if (gold == nullptr)
            return;
        const double away = std::fabs(gold->factor - 1.0);
        CHECK(away < before && away >= eco::kAtRest);
        CHECK(gold->price != 150.0);
        CHECK_NEAR(past.now + gold->secondsToRest, back, 301.0);  // it keeps to what it said at first
        before = away;
    }
    CHECK(before < 0.02);
    for (past.now = back; past.now < 24.0 * kHour; past.now += 600.0) {
        const EconomyNow now = fl::WorkOutEconomy(together, past, 1.0);
        CHECK(now.Find(Beta(), Gold()) == nullptr);
        CHECK_EQ(now.FactorAt(Beta(), Gold()), 1.0);
    }
}

TEST(economy_half_of_what_was_moved_goes_in_one_half_life)
{
    EconomyPast past = Past(0.0, {{0.0, Delta(), Gold(), -400}});  // 120,000
    const double all = -ByPilot(fl::WorkOutEconomy(Mini(), past, 1.0), Delta(), Gold());
    CHECK_NEAR(all, eco::kLowest * 120000.0 / 180000.0, 1e-12);
    past.now = eco::kHalfLife;
    CHECK_NEAR(-ByPilot(fl::WorkOutEconomy(Mini(), past, 1.0), Delta(), Gold()), eco::kLowest * 60000.0 / 120000.0, 1e-12);
    // What comes on top later counts from when it came.
    past.trades.push_back({eco::kHalfLife, Delta(), Gold(), -200});
    CHECK_NEAR(-ByPilot(fl::WorkOutEconomy(Mini(), past, 1.0), Delta(), Gold()), all, 1e-12);
}

TEST(economy_a_price_that_would_not_change_by_a_credit_is_at_rest)
{
    // Water is 40 at Alpha: 100 units take 2.2 in a hundred off it, which is no whole credit.
    EconomyPast past = Past(0.0, {{0.0, Alpha(), Water(), -100}});
    past.seed = QuietSeed(Mini(), 0.0);
    CHECK(fl::WorkOutEconomy(Mini(), past, 1.0).markets.empty());
    past.trades[0].units = -120;  // 2.6
    const EconomyNow now = fl::WorkOutEconomy(Mini(), past, 1.0);
    CHECK_EQ(now.markets.size(), size_t(1));
    CHECK(!now.markets.empty() && now.markets[0].price == 39.0);
}

// Whole credits, and what is no whole one is left off the move, whichever way it goes. (Cheap goods: test_economy_loops.cpp.)
TEST(economy_a_moved_price_is_made_whole_towards_the_one_in_the_files)
{
    CHECK_EQ(fl::MovedPrice(30.0, 1.01), 30.0);
    CHECK_EQ(fl::MovedPrice(30.0, 1.99), 59.0);
    CHECK_EQ(fl::MovedPrice(30.0, 0.99), 30.0);
    CHECK_EQ(fl::MovedPrice(30.0, 0.96), 29.0);
    CHECK_EQ(fl::MovedPrice(30.0, 1.0), 30.0);
    CHECK_EQ(fl::MovedPrice(1.0, 0.65), 1.0);
    CHECK_EQ(fl::MovedPrice(0.0, 1.5), 1.0);
    CHECK_EQ(fl::MovedPrice(std::numeric_limits<double>::quiet_NaN(), 1.5), 1.0);
    CHECK_EQ(fl::MovedPrice(9000000.0, 1.5), 9999999.0);  // no trader asks for more
    // Water at Alpha is 40.8 in the files and 40 at the trader; what moves is what the trader asks.
    const fl::Index& index = Mini();
    CHECK_NEAR(index.goods.goods[static_cast<size_t>(Water())].price * index.Offer(Alpha(), Water())->multiplier, 40.8, 1e-9);
    EconomyPast past = Past(0.0, {{0.0, Alpha(), Water(), -500}});  // 20,000 credits' worth
    past.seed = QuietSeed(index, 0.0);
    const EconomyNow now = fl::WorkOutEconomy(index, past, 1.0);
    const MovedMarket* const water = now.Find(Alpha(), Water());
    CHECK(water != nullptr);
    if (water == nullptr)
        return;
    CHECK_EQ(water->filePrice, 40.0);
    CHECK_NEAR(water->factor, 1.0 - 0.35 * 20000.0 / 80000.0, 1e-12);  // by the worth at 40, not at 40.8
    CHECK_EQ(water->price, 37.0);                                         // 36.5
}

// --- limits and odd installs ---------------------------------------------------------------------------------

TEST(economy_keeps_to_its_limits_at_every_strength)
{
    const fl::Index together = OneSystem();
    double lowest = 1.0, highest = 1.0;
    for (const double strength : {0.25, 0.5, 1.0, 1.5, 2.0, 0.0, -3.0, 50.0, std::numeric_limits<double>::quiet_NaN(), std::numeric_limits<double>::infinity()}) {
        const double used = std::isnan(strength) ? 1.0 : std::clamp(strength, 0.25, 2.0);
        for (uint64_t seed = 1; seed <= 60; ++seed) {
            Chance chance(seed);
            EconomyPast past;
            past.seed = seed;
            past.now = 100.0 * kHour * chance.Part();
            for (int i = chance.Below(40); i > 0; --i) {
                const int good = chance.Below(3) == 0 ? Gold() : chance.Below(2) == 0 ? Water() : Engines();
                const int base = chance.Below(static_cast<int>(together.universe.bases.size()));
                past.trades.push_back({past.now * chance.Part(), base, good, (chance.Below(2) == 0 ? 1 : -1) * (1 + chance.Below(chance.Below(4) == 0 ? 2000000000 : 5000))});
            }
            const EconomyNow now = fl::WorkOutEconomy(seed % 2 == 0 ? together : Mini(), past, strength);
            CHECK_EQ(now.strength, used);
            for (const MovedMarket& market : now.markets) {
                CHECK(market.factor >= 1.0 - 0.35 * used - 1e-12 && market.factor <= 1.0 + 0.35 * used + 1e-12);
                CHECK(market.byPilot <= 0.0);
                CHECK(market.factor != 1.0 && market.price >= 1.0 && market.price == std::floor(market.price));
                CHECK(market.price != market.filePrice && market.filePrice == std::floor(market.filePrice));
                const double says = std::fabs(market.filePrice * (market.factor - 1.0)), does = std::fabs(market.price - market.filePrice);
                CHECK(does <= says + 1e-5 && (does > says - 1.0 - 1e-5 || market.price == 1.0));
                const fl::MarketGood* const offer = together.Offer(market.base, market.good);
                CHECK(offer != nullptr && !offer->sells);
                lowest = std::min(lowest, market.factor);
                highest = std::max(highest, market.factor);
            }
            CHECK(std::is_sorted(now.markets.begin(), now.markets.end(),
                                 [](const MovedMarket& a, const MovedMarket& b) { return a.base != b.base ? a.base < b.base : a.good < b.good; }));
        }
    }
    CHECK_NEAR(lowest, 0.30, 0.01);  // it is reached
    CHECK(highest > 1.6);            // and a shortage gets near what is the most for one
}

TEST(economy_strength_scales_how_far_and_not_how_long)
{
    EconomyPast past = Past(0.0, {{0.0, Delta(), Gold(), -500}});
    const EconomyNow one = fl::WorkOutEconomy(Mini(), past, 1.0), half = fl::WorkOutEconomy(Mini(), past, 0.5), two = fl::WorkOutEconomy(Mini(), past, 2.0);
    CHECK_NEAR(ByPilot(half, Delta(), Gold()) * 2.0, ByPilot(one, Delta(), Gold()), 1e-12);
    CHECK_NEAR(ByPilot(two, Delta(), Gold()), ByPilot(one, Delta(), Gold()) * 2.0, 1e-12);
    CHECK_EQ(one.events.size(), two.events.size());
    for (size_t i = 0; i < one.events.size(); ++i) {
        CHECK_EQ(one.events[i].begins, two.events[i].begins);
        CHECK_EQ(one.events[i].ends, two.events[i].ends);
        CHECK_NEAR(one.events[i].most * 2.0, two.events[i].most, 1e-12);
    }
}

TEST(economy_no_price_falls_below_one_credit)
{
    fl::Index index = Mini();
    index.goods.goods[static_cast<size_t>(Gold())].price = 1.0;  // the trader asks 1 at Beta (1.5), 2 at Gamma, 3 at Delta, and nothing at Alpha (0.5)
    std::vector<MarketTrade> trades;
    for (const int base : {Alpha(), Beta(), Gamma(), Delta()})
        trades.push_back({0.0, base, Gold(), base == Alpha() ? 10000000 : -10000000});
    EconomyPast past = Past(0.0, trades);
    past.seed = QuietSeed(Mini(), 0.0);
    const EconomyNow now = fl::WorkOutEconomy(index, past, 2.0);
    CHECK_EQ(now.markets.size(), size_t(2));
    for (const MovedMarket& market : now.markets)
        CHECK_EQ(market.price, 1.0);
    CHECK(now.Find(Beta(), Gold()) == nullptr);   // it cannot fall any further
    CHECK(now.Find(Alpha(), Gold()) == nullptr);  // what costs less than a credit is left alone
}

TEST(economy_takes_an_install_as_it_is)
{
    // Trades from before a mod was taken out, or of things that have no living price: they are as if they had not been.
    const int gun = Good("test_gun_01");
    EconomyPast past = Past(0.0, {{0.0, -1, Gold(), 50}, {0.0, 9999, Gold(), 50}, {0.0, Alpha(), -1, 50}, {0.0, Alpha(), 9999, 50}, {0.0, Gamma(), Water(), -900},
                                  {0.0, Alpha(), gun, 900}, {5.0, Beta(), Gold(), -900}, {0.0, Beta(), Gold(), 0}});
    past.seed = QuietSeed(Mini(), 0.0);
    CHECK(gun >= 0);
    CHECK(fl::WorkOutEconomy(Mini(), past, 1.0).markets.empty());
    past.now = 5.0;
    CHECK_EQ(fl::WorkOutEconomy(Mini(), past, 1.0).markets.size(), size_t(1));

    fl::Index bare;
    const EconomyNow nothing = fl::WorkOutEconomy(bare, past, 1.0);
    CHECK(nothing.markets.empty() && nothing.events.empty());
    fl::Index half = Mini();
    half.markets.bases.resize(1);  // the market files could not be read to the end
    half.goods.goods[static_cast<size_t>(Engines())].price = std::numeric_limits<double>::quiet_NaN();
    half.universe.bases[static_cast<size_t>(Alpha())].system = -1;
    for (double at = 0.0; at < 100.0 * kHour; at += 3.0 * kHour) {
        past.now = at;
        for (const MovedMarket& market : fl::WorkOutEconomy(half, past, 2.0).markets)
            CHECK(half.Offer(market.base, market.good) != nullptr && market.good != Engines());
    }
    // A good that no base trades any more has no market and no event.
    fl::Index without = Mini();
    for (fl::BaseMarket& base : without.markets.bases)
        base.goods.erase(std::remove_if(base.goods.begin(), base.goods.end(), [](const fl::MarketGood& line) { return line.good == Gold(); }), base.goods.end());
    for (uint64_t seed = 1; seed < 40; ++seed) {
        past.seed = seed;
        past.now = 100.0 * kHour;
        const EconomyNow now = fl::WorkOutEconomy(without, past, 1.0);
        for (const MovedMarket& market : now.markets)
            CHECK(market.good != Gold());
        for (const MarketEvent& event : now.events)
            CHECK(event.good != Gold());
    }
}

// --- the same past, the same market ----------------------------------------------------------------------------

TEST(economy_is_the_same_for_the_same_past_and_an_older_save_has_its_own_time)
{
    std::vector<MarketTrade> trades;
    Chance chance(7);
    for (int i = 0; i < 60; ++i) {
        const int base = chance.Below(2) == 0 ? Alpha() : Delta();
        trades.push_back({i * 0.4 * kHour, base, Gold(), base == Alpha() ? chance.Below(300) : -chance.Below(300)});
    }
    std::vector<std::string> then;
    for (int i = 0; i < 60; ++i)
        then.push_back(Say(fl::WorkOutEconomy(Mini(), Past(i * 0.4 * kHour, {trades.begin(), trades.begin() + i + 1}), 1.0)));
    std::set<std::string> different(then.begin(), then.end());
    CHECK(different.size() > 50);
    for (int i = 0; i < 60; ++i)  // the whole career known, looked at from that save on: nothing from after it is in there
        CHECK_EQ(Say(fl::WorkOutEconomy(Mini(), Past(i * 0.4 * kHour, trades), 1.0)), then[static_cast<size_t>(i)]);
}

TEST(economy_two_careers_have_events_of_their_own)
{
    const uint64_t trent = fl::CareerSeed("Trent", 131000000000000000ull);
    CHECK_EQ(trent, fl::CareerSeed("Trent", 131000000000000000ull));
    CHECK(trent != fl::CareerSeed("Trent", 131000000010000000ull));  // a second later
    CHECK(trent != fl::CareerSeed("Juni", 131000000000000000ull));
    CHECK(trent != fl::CareerSeed("", 0));
    int same = 0, all = 0;
    for (double at = 0.0; at < 200.0 * kHour; at += 2.0 * kHour) {
        EconomyPast one = Past(at), other = Past(at);
        one.seed = trent;
        other.seed = fl::CareerSeed("Juni", 131000000000000000ull);
        const std::string a = Say(fl::WorkOutEconomy(Mini(), one, 1.0)), b = Say(fl::WorkOutEconomy(Mini(), other, 1.0));
        all += !a.empty() || !b.empty();
        same += a == b && !a.empty();
    }
    CHECK(all > 50);
    CHECK_EQ(same, 0);
}

// --- what happens in the world ------------------------------------------------------------------------------------

TEST(economy_events_begin_build_up_fade_and_end)
{
    struct Seen {
        double first = 1e18, last = 0.0, most = 0.0;
        MarketEvent event;
    };
    std::map<std::pair<int, double>, Seen> seen;  // by system and beginning
    const double step = 300.0, whole = 400.0 * kHour;
    std::map<int, double> busy;
    for (double at = 0.0; at < whole; at += step) {
        const EconomyNow now = fl::WorkOutEconomy(Mini(), Past(at), 1.0);
        std::set<int> systems;
        for (size_t i = 0; i < now.events.size(); ++i) {
            const MarketEvent& event = now.events[i];
            CHECK(event.begins <= at && at < event.ends + eco::kLately);
            CHECK_EQ(event.Runs(at), event.now != 0.0 || at == event.begins);
            if (i > 0) {
                const MarketEvent& before = now.events[i - 1];
                CHECK(before.Runs(at) || !event.Runs(at));
                CHECK(before.Runs(at) != event.Runs(at) || (event.Runs(at) ? before.begins >= event.begins : before.ends >= event.ends));
            }
            if (event.Runs(at))
                CHECK(systems.insert(event.system).second);  // one at a time in each system
            busy[event.system] += event.Runs(at) ? step : 0.0;
            Seen& one = seen[{event.system, event.begins}];
            one.event = event;
            one.first = std::min(one.first, at);
            one.last = std::max(one.last, at);
            one.most = std::max(one.most, std::fabs(event.now));
        }
        // Each base of the system that only takes the good follows it, by as much as the event says.
        for (const MovedMarket& market : now.markets) {
            CHECK(market.event >= 0 && market.event < static_cast<int>(now.events.size()));
            if (market.event < 0)
                continue;
            const MarketEvent& event = now.events[static_cast<size_t>(market.event)];
            CHECK_EQ(event.system, Mini().universe.bases[static_cast<size_t>(market.base)].system);
            CHECK_EQ(event.good, market.good);
            CHECK_NEAR(market.factor, 1.0 + event.now, 1e-12);
        }
    }
    int shortages = 0, gluts = 0;
    std::set<int> goods;
    for (const auto& [key, one] : seen) {
        const MarketEvent& event = one.event;
        const double length = event.ends - event.begins, most = std::fabs(event.most);
        CHECK(length >= eco::kShortest - 1e-6 && length <= eco::kLongest + 1e-6);
        CHECK_EQ(event.shortage, event.most > 0.0);
        CHECK(event.shortage ? most >= 0.12 && most <= 0.35 : most >= 0.10 && most <= 0.25);
        CHECK(one.most <= most + 1e-12);
        if (event.begins >= 0.0 && event.ends < whole)
            CHECK_NEAR(one.most, most, 1e-9);  // it gets as far as it says, and stays there for a while
        ++(event.shortage ? shortages : gluts);
        goods.insert(event.good);
        bool taken = false;
        for (size_t base = 0; base < Mini().universe.bases.size(); ++base) {
            const fl::MarketGood* const offer = Mini().Offer(static_cast<int>(base), event.good);
            taken = taken || (Mini().universe.bases[base].system == event.system && offer != nullptr && !offer->sells && fl::CanLand(Mini(), nullptr, static_cast<int>(base)));
        }
        CHECK(taken);
    }
    // Four systems for 400 hours, four chances in five every ten hours.
    CHECK(seen.size() > 100 && seen.size() < 155);
    CHECK(shortages > 35 && gluts > 35);
    CHECK_EQ(goods.size(), size_t(3));
    CHECK_EQ(busy.size(), size_t(4));
    for (const auto& [system, seconds] : busy)
        CHECK(seconds / whole > 0.12 && seconds / whole < 0.32);
}

// Beta Miner takes gold, and no ship can land there (landing.h). A shortage of what only such a base takes would be news of a price
// nobody can get. If another base of the system takes it too, there are shortages of it, and the miner feels them like any other.
TEST(economy_no_event_about_what_only_a_base_takes_where_nobody_can_land)
{
    const fl::Index& all = WithTheShutBases();
    const int miner = Base("Bb01_02_Base"), system = all.universe.bases[static_cast<size_t>(miner)].system;
    CHECK(all.Offer(miner, Gold()) != nullptr && !fl::CanLand(all, nullptr, miner));
    const auto events = [&](const fl::Index& index, bool* minerFeelsIt) {
        int about = 0;
        for (double at = 0.0; at < 400.0 * kHour; at += 0.5 * kHour) {
            const EconomyNow now = fl::WorkOutEconomy(index, Past(at), 1.0);
            for (const MarketEvent& event : now.events)
                about += event.system == system && event.good == Gold();
            const MovedMarket* const there = now.Find(miner, Gold());
            *minerFeelsIt = *minerFeelsIt || (there != nullptr && there->byEvents != 0.0);
        }
        return about;
    };
    bool feels = false;
    CHECK(events(all, &feels) > 0);
    CHECK(feels);

    fl::Index only = all;
    Line(&only, Beta(), Gold())->sells = true;  // so only the miner is left that takes it
    feels = false;
    CHECK_EQ(events(only, &feels), 0);
    CHECK(!feels);
    only.universe.bases[static_cast<size_t>(miner)].docks = fl::Dock::Berth;  // the same with a way in
    CHECK(events(only, &feels) > 0);
    CHECK(feels);
}

TEST(economy_events_stay_where_they_are_when_the_install_grows)
{
    // Another system and base, in front of the others, and another good that only they trade.
    fl::Index more = Mini();
    fl::System system = more.universe.systems[0];
    system.nickname = "Zz01";
    more.universe.systems.insert(more.universe.systems.begin(), system);
    for (fl::Base& base : more.universe.bases)
        ++base.system;
    for (double at = 0.0; at < 100.0 * kHour; at += 5.0 * kHour) {
        const EconomyNow a = fl::WorkOutEconomy(Mini(), Past(at), 1.0), b = fl::WorkOutEconomy(more, Past(at), 1.0);
        CHECK_EQ(a.events.size(), b.events.size());
        for (size_t i = 0; i < std::min(a.events.size(), b.events.size()); ++i) {
            CHECK_EQ(a.events[i].system + 1, b.events[i].system);
            CHECK_EQ(a.events[i].good, b.events[i].good);
            CHECK_EQ(a.events[i].begins, b.events[i].begins);
        }
    }
}

// --- which trades count ---------------------------------------------------------------------------------------------

TEST(economy_takes_the_trades_the_saves_show_and_no_others)
{
    static const fl::Catalog catalog(Mini());
    std::vector<fl::Snapshot> saves(3);
    saves[0].pilot.secondsPlayed = 100.0;
    saves[1].pilot.secondsPlayed = 1000.0;
    saves[2].pilot.secondsPlayed = 5000.0;
    const auto event = [](fl::EventKind kind, fl::When when, int base, int good, int count) {
        fl::Event one;
        one.kind = kind;
        one.when = when;
        one.place = catalog.At(Mini().universe.bases[static_cast<size_t>(base)].system, base);
        one.what.index = good;
        one.ware = fl::Ware::Commodity;
        one.count = count;
        one.money = fl::Money::Estimated;
        return one;
    };
    using fl::EventKind;
    using fl::When;
    std::vector<fl::Stretch> stretches(3);
    stretches[0].after = 0;
    stretches[1].before = 0;
    stretches[1].after = 1;
    stretches[1].events = {event(EventKind::Bought, When::AtStart, Alpha(), Gold(), 30), event(EventKind::Sold, When::AtEnd, Beta(), Gold(), 20),
                           event(EventKind::Bought, When::AtEnd, Beta(), Water(), 7)};
    fl::Event guess = event(EventKind::Sold, When::Flight, Gamma(), Gold(), 5);
    fl::Event known = event(EventKind::Sold, When::Flight, Gamma(), Gold(), 6);
    known.money = fl::Money::AddsUp;
    fl::Event either = known;
    either.otherPlace = true;
    either.count = 8;
    fl::Event job = event(EventKind::Sold, When::AtEnd, Delta(), Gold(), 9);
    job.forMission = true;
    fl::Event gun = event(EventKind::Bought, When::AtEnd, Delta(), Gold(), 1);
    gun.ware = fl::Ware::Equipment;
    fl::Event nowhere = event(EventKind::Bought, When::AtEnd, Delta(), Gold(), 3);
    nowhere.place = fl::Place();
    fl::Event unknown = event(EventKind::Bought, When::AtEnd, Delta(), Gold(), 4);
    unknown.what.index = -1;
    stretches[2].before = 1;
    stretches[2].after = 2;
    stretches[2].events = {guess,  known,   either, event(EventKind::PickedUp, When::Flight, Delta(), Gold(), 11), event(EventKind::Lost, When::Flight, Delta(), Gold(), 12),
                           job,    gun,     nowhere, unknown, event(EventKind::Used, When::Flight, Delta(), Gold(), 13)};
    std::string text;
    for (const MarketTrade& trade : fl::TradesOf(catalog, saves, stretches))
        text += std::to_string(trade.units) + " of " + Mini().goodNames[static_cast<size_t>(trade.good)] + " at " + Mini().baseNames[static_cast<size_t>(trade.base)] + " after " +
                std::to_string(static_cast<int>(trade.at)) + "; ";
    CHECK_EQ(text, "30 of Gold at Planet Alpha after 100; -20 of Gold at Beta Station after 1000; 7 of Water at Beta Station after 1000; -6 of Gold at Gamma Outpost after 5000; ");
    CHECK(fl::TradesOf(catalog, {}, {}).empty());
}

// --- what it costs ---------------------------------------------------------------------------------------------------

TEST(economy_of_a_long_career_is_worked_out_at_once)
{
    std::vector<MarketTrade> trades;
    Chance chance(3);
    for (int i = 0; i < 20000; ++i)
        trades.push_back({i * 600.0, chance.Below(4), chance.Below(2) == 0 ? Gold() : Water(), chance.Below(400) - 200});
    const auto started = std::chrono::steady_clock::now();
    const EconomyNow now = fl::WorkOutEconomy(Mini(), Past(20000 * 600.0, trades), 1.0);
    const double took = std::chrono::duration<double, std::milli>(std::chrono::steady_clock::now() - started).count();
    CHECK(now.markets.size() > 2);
    CHECK(took < 50.0);
}
