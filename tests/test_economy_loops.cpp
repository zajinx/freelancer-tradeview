// Nothing for nothing: no way to trade that the living market opens and the game does not have, with one exception it is
// there for, a shortage. Whatever happens in the world meanwhile, however long one waits, and whichever save is loaded.
//
// The searches here go over many made-up careers with their events, at several strengths. What the game does is modelled as it was read in
// its code: a trader copies the prices as the ship docks and keeps them for the visit, and the game saves as the ship leaves. And what the
// plugin does: the prices in force are those of the save made last, whichever game is being flown. A game loaded at a base has the
// prices of the files there or those in force, by what the plugin has done in the meantime: here it is now the one and now the other.
#include "testing.h"

#include <algorithm>
#include <cmath>
#include <cstdio>
#include <iterator>
#include <map>
#include <string>
#include <vector>

#include "fixture_install.h"
#include "fldata/economy.h"
#include "fulldata.h"

namespace {

namespace eco = fl::economy;
using fl::EconomyNow;
using fl::EconomyPast;
using fl::MarketEvent;
using fl::MarketTrade;
using fl::MovedMarket;

constexpr double kHour = 3600.0;
const double kStrengths[] = {0.25, 1.0, 2.0};
const double kShortage = 0.35;  // the most a shortage adds to what is paid, at strength 1.0: what players are told, and not taken from the model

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
int Alpha() { return Base("Aa01_01_Base"); }  // sells gold (50) and engines (500), takes water (40)
int Beta() { return Base("Bb01_01_Base"); }   // takes gold (150), sells water (10)
int Gamma() { return Base("Cc01_01_Base"); }  // takes gold (200) and engines (700)
int Delta() { return Base("Dd01_01_Base"); }  // takes gold (300) and water (60)
int Gold() { return Mini().goods.FindGood("commodity_gold"); }

// The mini install with all four bases in one system.
const fl::Index& OneSystem()
{
    static const fl::Index index = [] {
        fl::Index made = Mini();
        for (const int base : {Beta(), Gamma(), Delta()})
            made.universe.bases[static_cast<size_t>(base)].system = made.universe.bases[static_cast<size_t>(Alpha())].system;
        return made;
    }();
    return index;
}

struct Offered {
    int base = -1, good = -1;
    bool sells = false;
    double file = 0.0;  // the price in the files, as the trader asks it
};

// Everything the model can touch in an install: every commodity at every base.
std::vector<Offered> All(const fl::Index& index)
{
    std::vector<Offered> all;
    for (size_t base = 0; base < index.markets.bases.size(); ++base)
        for (const fl::MarketGood& line : index.markets.bases[base].goods)
            if (index.goods.goods[static_cast<size_t>(line.good)].category == fl::GoodCategory::Commodity)
                all.push_back({static_cast<int>(base), line.good, line.sells, index.PriceAt(static_cast<int>(base), line.good)});
    return all;
}

double Price(const EconomyNow& now, const Offered& one)
{
    const MovedMarket* const market = now.Find(one.base, one.good);
    return market != nullptr ? market->price : one.file;
}

// How far a shortage of that good lifts what is paid in that system at that moment, as a part of the price; 0 without one.
double Shortage(const fl::Index& index, const EconomyNow& now, const Offered& one)
{
    for (const MarketEvent& event : now.events)
        if (event.shortage && event.Runs(now.at) && event.good == one.good && event.system == index.universe.bases[static_cast<size_t>(one.base)].system)
            return event.now;
    return 0.0;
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
        return static_cast<int>((state_ >> 8) % static_cast<uint64_t>(count));
    }
    double Part() { return Below(1000001) / 1000000.0; }

private:
    uint64_t state_;
};

// A game as it is flown, the saves it has, and the prices in it.
class Game {
public:
    struct Moment {
        double now = 0.0, credits = 0.0;
        std::map<int, int> aboard;
        std::vector<MarketTrade> trades;
        int base = -1;            // docked there; -1 in space
        // The same deals in the game without the economy; and what they may have brought more than there: kShortage of what the goods are worth
        // that were sold into one. The least by which the first has been behind the second, on the way to this moment.
        double inFiles = 0.0, allowed = 0.0, behind = 0.0;
    };

    Game(const fl::Index& index, uint64_t seed, double strength, Moment begins) : index_(index), seed_(seed), strength_(strength), at(std::move(begins)) { Save(); }

    void Dock(int base)
    {
        at.base = base;
        trader_ = inForce_;
        fromFiles_ = false;
    }
    void Leave()
    {
        at.base = -1;
        Save();
    }
    void Wait(double seconds) { at.now += seconds; }  // docked or in space: the game's time played counts the time at bases too
    void Save()
    {
        saves.push_back(at);
        EconomyPast past;
        past.seed = seed_;
        past.now = at.now;
        past.trades = at.trades;
        inForce_ = fl::WorkOutEconomy(index_, past, strength_);
    }
    // The game goes on from that save; the prices in force stay those of the save made last.
    void Load(size_t save, bool fromFiles)
    {
        at = Moment(saves[save]);
        trader_ = inForce_;
        fromFiles_ = fromFiles;
    }
    double Asks(const Offered& one) const { return fromFiles_ ? one.file : Price(trader_, one); }
    void Trade(const Offered& one, int units)
    {
        if (units == 0)
            return;
        at.credits -= units * Asks(one);
        at.inFiles -= units * one.file;
        if (units < 0 && !one.sells && !fromFiles_ && Shortage(index_, trader_, one) > 0.0)
            at.allowed += -units * one.file * kShortage * strength_;
        at.aboard[one.good] += units;
        at.trades.push_back({at.now, one.base, one.good, units});
    }
    // How much more the way here has brought, from any moment on it, than the same deals bring in the game without the economy and with what
    // was allowed. A load takes it all back with the credits and the hold, so this is what a pilot keeps, whatever they have loaded in between.
    double TooMuch()
    {
        const double ahead = at.credits - at.inFiles - at.allowed, more = ahead - at.behind;
        at.behind = std::min(at.behind, ahead);
        return more;
    }
    const EconomyNow& Trader() const { return trader_; }
    bool FromFiles() const { return fromFiles_; }

    std::vector<Moment> saves;

private:
    const fl::Index& index_;
    uint64_t seed_;
    double strength_;

public:
    Moment at;

private:
    EconomyNow inForce_, trader_;
    bool fromFiles_ = false;
};

// What a pilot who trades only at one base, and only one good that is for sale there, has made of it once they have aboard what they had at the beginning. They
// come and go, wait in space or docked, save, load the newest save or an older one.
double AtOneBase(const fl::Index& index, const Offered& here, uint64_t seed, double strength)
{
    Chance chance(seed * 31 + static_cast<uint64_t>(here.base * 7 + here.good));
    Game::Moment begins;
    begins.now = 40.0 * kHour * chance.Part();
    const int first = chance.Below(2) * chance.Below(500);
    begins.aboard[here.good] = first;
    const std::vector<Offered> all = All(index);
    for (int i = chance.Below(6); i > 0; --i) {  // what was traded before, anywhere
        const Offered& one = all[static_cast<size_t>(chance.Below(static_cast<int>(all.size())))];
        const int units = 1 + chance.Below(3000);
        begins.trades.push_back({begins.now * chance.Part(), one.base, one.good, one.sells ? units : -units});
    }
    std::stable_sort(begins.trades.begin(), begins.trades.end(), [](const MarketTrade& a, const MarketTrade& b) { return a.at < b.at; });

    Game game(index, seed, strength, begins);
    game.Dock(here.base);
    double best = -1e18;
    for (int step = 0; step < 24; ++step) {
        const int does = chance.Below(8);
        if (game.at.base >= 0 && does < 4) {
            const int aboard = game.at.aboard[here.good];
            game.Trade(here, chance.Below(2) == 0 ? 1 + chance.Below(chance.Below(2) == 0 ? 60 : 3000) : -chance.Below(aboard + 1));
        } else if (does == 4) {
            game.Wait(3.0 * kHour * chance.Part());
        } else if (does == 5 && game.at.base >= 0) {
            game.Save();
        } else if (does == 6) {
            game.Load(chance.Below(2) == 0 ? game.saves.size() - 1 : static_cast<size_t>(chance.Below(static_cast<int>(game.saves.size()))), chance.Below(2) == 0);
        } else if (game.at.base >= 0) {
            game.Leave();
            game.Wait(1.5 * kHour * chance.Part());
            if (chance.Below(3) == 0)
                game.Save();  // the game makes one after each jump
            game.Dock(here.base);
        } else {
            game.Dock(here.base);
        }
        // What it comes to if they even it out here and now: buy back what is missing, or sell what is over.
        const int over = game.at.aboard[here.good] - first;
        if (game.at.base >= 0)
            best = std::max(best, game.at.credits + over * game.Asks(here));
    }
    return best;
}

}  // namespace

// One price for buying and selling: if that of a base that sells the good is ever higher than it was before, or other than the one a
// loaded game has, somebody buys, waits and sells. So all there is to look for is the lowest and the highest it ever is.
TEST(economy_no_round_at_one_base_pays_whatever_happens_meanwhile)
{
    double most = 0.0;
    int looked = 0, events = 0;
    std::string where;
    for (const fl::Index* const index : {&Mini(), &OneSystem()}) {
        const std::vector<Offered> all = All(*index);
        for (uint64_t seed = 1; seed <= 60; ++seed)
            for (const double strength : kStrengths) {
                std::vector<double> lowest, highest;
                for (const Offered& one : all) {
                    lowest.push_back(one.file);  // what it costs where the game has been loaded
                    highest.push_back(one.file);
                }
                EconomyPast past;
                past.seed = seed;
                // A large sale and a large purchase at some moment, for what the neighbours feel of it.
                Chance chance(seed);
                for (const Offered& one : all)
                    if (chance.Below(3) == 0)
                        past.trades.push_back({30.0 * kHour * chance.Part(), one.base, one.good, one.sells ? 4000 : -4000});
                for (past.now = 0.0; past.now < 30.0 * kHour; past.now += kHour / 3.0) {
                    const EconomyNow now = fl::WorkOutEconomy(*index, past, strength);
                    events += static_cast<int>(now.events.size());
                    for (size_t i = 0; i < all.size(); ++i) {
                        lowest[i] = std::min(lowest[i], Price(now, all[i]));
                        highest[i] = std::max(highest[i], Price(now, all[i]));
                        ++looked;
                    }
                }
                for (size_t i = 0; i < all.size(); ++i)
                    if (all[i].sells && highest[i] / lowest[i] - 1.0 > most) {
                        most = highest[i] / lowest[i] - 1.0;
                        char text[200];
                        std::snprintf(text, sizeof(text), "%s at %s is %.0f and %.0f, strength %.2f, career %d%s", index->goodNames[static_cast<size_t>(all[i].good)].c_str(),
                                      index->baseNames[static_cast<size_t>(all[i].base)].c_str(), lowest[i], highest[i], strength, static_cast<int>(seed), index == &Mini() ? "" : ", one system");
                        where = text;
                    }
            }
    }
    CHECK(looked > 200000 && events > 20000);
    CHECK_EQ(most, 0.0);
    CHECK_EQ(where, std::string());  // the best round there is
}

TEST(economy_a_pilot_who_stays_at_one_base_never_gains)
{
    double most = -1e18;
    int tried = 0;
    for (const fl::Index* const index : {&Mini(), &OneSystem()})
        for (const Offered& here : All(*index)) {
            if (!here.sells)
                continue;  // nothing can be bought there, so there is no way back to what was aboard
            for (uint64_t seed = 1; seed <= 200; ++seed)
                for (const double strength : kStrengths) {
                    most = std::max(most, AtOneBase(*index, here, seed, strength));
                    ++tried;
                }
        }
    CHECK(tried > 3000);
    CHECK(most <= 0.0);
    if (most > 0.0)
        std::printf("    the best of %d made %.0f credits\n", tried, most);
}

// A run from one base to another, bought at any moment and sold at any later one, after loading a game or not: it costs what it costs in
// the game, and brings no more than in the game, unless the buyer's system is short of it. Then it brings as much more as the page says.
TEST(economy_no_run_between_two_bases_pays_more_than_in_the_game_but_in_a_shortage)
{
    int runs = 0, better = 0;
    double most = 0.0, cheapest = 0.0;
    for (const fl::Index* const index : {&Mini(), &OneSystem()}) {
        const std::vector<Offered> all = All(*index);
        for (uint64_t seed = 1; seed <= 40; ++seed)
            for (const double strength : kStrengths) {
                EconomyPast past;
                past.seed = seed;
                Chance chance(seed);
                for (const Offered& one : all)
                    if (chance.Below(3) == 0)
                        past.trades.push_back({30.0 * kHour * chance.Part(), one.base, one.good, one.sells ? 4000 : -4000});
                std::vector<double> cost;  // the least it has cost so far, or costs after loading
                for (const Offered& one : all)
                    cost.push_back(one.file);
                for (past.now = 0.0; past.now < 30.0 * kHour; past.now += kHour / 2.0) {
                    const EconomyNow now = fl::WorkOutEconomy(*index, past, strength);
                    for (size_t from = 0; from < all.size(); ++from) {
                        if (!all[from].sells)
                            continue;
                        cost[from] = std::min(cost[from], Price(now, all[from]));
                        for (const Offered& to : all) {
                            if (to.good != all[from].good)
                                continue;
                            const double inTheGame = to.file - all[from].file, here = std::max(to.file, Price(now, to)) - cost[from];
                            const double shortage = to.sells ? 0.0 : to.file * Shortage(*index, now, to);
                            most = std::max(most, here - inTheGame - shortage);
                            ++runs;
                            better += here > inTheGame;
                        }
                        cheapest = std::max(cheapest, all[from].file - cost[from]);
                    }
                }
            }
    }
    CHECK(runs > 100000);
    CHECK(better > 1000);  // a shortage is worth flying to
    CHECK(most <= 1e-6);
    CHECK_EQ(cheapest, 0.0);
}

// The same for whole careers: a pilot flies about at random, trades, waits, saves, and loads what they like. Every purchase costs what it does
// in the game without the economy, and every sale brings no more than there but for a shortage, that of the prices in force. And so does the sum:
// from any moment of a career to any later one, whatever was loaded on the way, all deals together bring no more than they would there and 35 %
// (times the strength) of the goods sold into a shortage. (Where a load leaves the prices of the newest save in force, an older game can sell
// into a shortage that is not on yet. That is one load's worth each time, goods that had to be bought and flown there; what this must never
// become is something out of nothing. That loading spares a lower price is no gain over the game either, and not looked at here.)
TEST(economy_saving_and_loading_never_pays_more_than_the_game_does)
{
    int sales = 0, purchases = 0, loaded = 0, shortages = 0;
    double most = 0.0, mostInAll = 0.0, highest = 0.0;
    for (const fl::Index* const index : {&Mini(), &OneSystem()}) {
        const std::vector<Offered> all = All(*index);
        for (uint64_t seed = 1; seed <= 1000; ++seed) {
            const double strength = kStrengths[seed % 3];
            Chance chance(seed + 5000);
            Game::Moment begins;
            begins.now = 20.0 * kHour * chance.Part();
            Game game(*index, seed, strength, begins);
            for (int step = 0; step < 60; ++step) {
                const int does = chance.Below(8);
                if (does == 0) {
                    if (game.at.base >= 0)
                        game.Save();  // by its code the game does, when it is left at a base
                    game.Load(chance.Below(2) == 0 ? game.saves.size() - 1 : static_cast<size_t>(chance.Below(static_cast<int>(game.saves.size()))), chance.Below(2) == 0);
                } else if (does == 1) {
                    game.Save();
                } else if (game.at.base < 0) {
                    game.Wait(kHour * chance.Part());
                    game.Dock(all[static_cast<size_t>(chance.Below(static_cast<int>(all.size())))].base);
                } else if (does == 2) {
                    game.Leave();
                } else {
                    std::vector<Offered> here;
                    std::copy_if(all.begin(), all.end(), std::back_inserter(here), [&game](const Offered& one) { return one.base == game.at.base; });
                    const Offered& one = here[static_cast<size_t>(chance.Below(static_cast<int>(here.size())))];
                    const bool buys = one.sells && chance.Below(2) == 0;
                    const int units = buys ? 1 + chance.Below(400) : -game.at.aboard[one.good];
                    if (units == 0)
                        continue;
                    const double asks = game.Asks(one);
                    game.Trade(one, units);
                    ++(buys ? purchases : sales);
                    loaded += game.FromFiles();
                    if (buys)
                        CHECK_EQ(asks, one.file);
                    const double shortage = game.FromFiles() || one.sells ? 0.0 : one.file * Shortage(*index, game.Trader(), one);
                    shortages += !buys && asks > one.file;
                    most = std::max(most, asks - one.file - shortage);
                    mostInAll = std::max(mostInAll, game.TooMuch());
                    if (!buys)
                        highest = std::max(highest, (asks / one.file - 1.0) / strength);
                }
            }
        }
    }
    CHECK(sales > 2000 && purchases > 2000 && loaded > 500 && shortages > 50);
    if (!(sales > 2000 && purchases > 2000 && loaded > 500 && shortages > 50))
        std::printf("    %d sales, %d purchases, %d of both at the files' price after loading, %d sales in a shortage\n", sales, purchases, loaded, shortages);
    CHECK(most <= 1e-6);
    CHECK(mostInAll <= 1e-3);  // of sums in the hundred millions
    CHECK(highest > 0.3 && highest <= kShortage);  // so what is allowed is hardly more than what is paid
}

// Which is so because of one rule: nothing the pilot does and nothing that happens moves a price where the good is for sale.
TEST(economy_the_price_of_a_good_never_moves_where_it_is_for_sale)
{
    int moved = 0, forSale = 0;
    for (const fl::Index* const index : {&Mini(), &OneSystem()}) {
        const std::vector<Offered> all = All(*index);
        for (uint64_t seed = 1; seed <= 1500; ++seed) {
            Chance chance(seed);
            EconomyPast past;
            past.seed = seed;
            past.now = 200.0 * kHour * chance.Part();
            for (int i = chance.Below(30); i > 0; --i) {
                const Offered& one = all[static_cast<size_t>(chance.Below(static_cast<int>(all.size())))];
                past.trades.push_back({past.now - 6.0 * kHour * chance.Part(), one.base, one.good, (chance.Below(2) == 0 ? 1 : -1) * (1 + chance.Below(chance.Below(4) == 0 ? 1000000000 : 5000))});
            }
            const EconomyNow now = fl::WorkOutEconomy(*index, past, kStrengths[seed % 3]);
            for (const MovedMarket& market : now.markets) {
                ++moved;
                forSale += index->Offer(market.base, market.good)->sells;
            }
            // And nothing is said to go on that moves no price: somebody there only buys the good.
            for (const MarketEvent& event : now.events)
                CHECK(std::any_of(all.begin(), all.end(), [&](const Offered& one) {
                    return one.good == event.good && !one.sells && index->universe.bases[static_cast<size_t>(one.base)].system == event.system;
                }));
        }
    }
    CHECK(moved > 3000);
    CHECK_EQ(forSale, 0);
}

// The same on the install: 800 moments of 40 careers, in which a system with a shortage or a glut mostly has bases that sell the good as well.
TEST(fulldata_economy_no_price_moves_where_the_good_is_for_sale)
{
    const fl::Index* const index = fulldata::Install();
    if (index == nullptr)
        return;
    int moved = 0, forSale = 0, besideASeller = 0;
    for (uint64_t career = 1; career <= 40; ++career)
        for (double at = 0.0; at < 20.0 * kHour; at += kHour) {
            EconomyPast past;
            past.seed = fl::CareerSeed("Trent", career);
            past.now = at;
            const EconomyNow now = fl::WorkOutEconomy(*index, past, 1.0);
            for (const MovedMarket& market : now.markets) {
                ++moved;
                forSale += index->Offer(market.base, market.good)->sells;
            }
            for (const MarketEvent& event : now.events)
                for (size_t base = 0; base < index->universe.bases.size(); ++base)
                    if (const fl::MarketGood* const offer = index->Offer(static_cast<int>(base), event.good); offer != nullptr && offer->sells && index->universe.bases[base].system == event.system)
                        ++besideASeller;
        }
    CHECK(moved > 5000 && besideASeller > 100);
    CHECK_EQ(forSale, 0);
}

// --- cheap goods -------------------------------------------------------------------------------------------------

// Prices are whole credits. Making them so may take something off a move, down to nothing, and never adds to it.
TEST(economy_a_whole_price_never_moves_further_than_the_model_says)
{
    for (int price = 1; price <= 10; ++price)
        for (int thousandth = 300; thousandth <= 1700; ++thousandth) {
            const double factor = thousandth / 1000.0, moved = fl::MovedPrice(price, factor);
            CHECK_EQ(moved, std::floor(moved));
            CHECK(moved >= 1.0);
            const double says = std::fabs(price * (factor - 1.0)), does = std::fabs(moved - price);
            CHECK(does <= says + 1e-9);
            CHECK(does > says - 1.0 || moved == 1.0);  // and less than a credit is lost of it
            CHECK(factor < 1.0 ? moved <= price : moved >= price);
        }
    CHECK_EQ(fl::MovedPrice(3.0, 0.995), 3.0);
    CHECK_EQ(fl::MovedPrice(3.0, 0.67), 3.0);
    CHECK_EQ(fl::MovedPrice(3.0, 0.66), 2.0);
    CHECK_EQ(fl::MovedPrice(3.0, 1.33), 3.0);
    CHECK_EQ(fl::MovedPrice(3.0, 1.34), 4.0);
    CHECK_EQ(fl::MovedPrice(10.0, 0.9), 9.0);
    CHECK_EQ(fl::MovedPrice(10.0, 1.1), 11.0);
    CHECK_EQ(fl::MovedPrice(100.0, 0.55), 55.0);   // 55.00000000000001 to a computer
    CHECK_EQ(fl::MovedPrice(100.0, 1.15), 115.0);  // and 114.99999999999999
}
