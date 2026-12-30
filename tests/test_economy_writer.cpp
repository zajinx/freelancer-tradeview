// The economy's writer (src/plugin/live/economy_writer) against stand-ins for the game's common.dll and
// server.dll (tests/host/fake_game). What it does inside the plugin is checked by the overlay test's
// -Live prices and -Live preview, and by test_economy_joined.cpp.
#include "testing.h"

#include <windows.h>

#include <cstdio>
#include <cstdlib>
#include <fstream>
#include <iterator>
#include <string>
#include <vector>

#include "host/fake_game/fake_game.h"
#include "plugin/config.h"
#include "plugin/live/economy_writer.h"

namespace {

using tv::live::EconomyPrice;
using tv::live::EconomyPrices;
using tv::live::EconomyStatus;
using tv::live::EconomyWriter;
using Prices = std::shared_ptr<const EconomyPrices>;

const unsigned kHere = 3000000001u, kThere = 7u, kNowhere = 99u;
const unsigned kGold = 2911012559u, kWater = 2210962945u, kEngines = 50u, kOdd = 60u, kUnknown = 70u;

std::vector<std::string> g_said;

std::string NameOf(uint32_t id)
{
    switch (id) {
    case kHere: return "Here";
    case kThere: return "There";
    case kGold: return "gold";
    case kWater: return "water";
    default: return std::string();
    }
}

const char* Place(const void*, char* buffer, size_t size)
{
    std::snprintf(buffer, size, "somewhere");
    return buffer;
}

const tv::live::Outside kOutside = {[](const char* text) { g_said.push_back(text); }, &NameOf, &Place};

int Said(const std::string& part)
{
    int count = 0;
    for (const std::string& line : g_said)
        count += line.find(part) != std::string::npos ? 1 : 0;
    return count;
}

// Without a version it is of no save, and set in whatever game is played. Most of what these tests set a price for is for sale at that base,
// which only the list of a test may do.
Prices List(std::vector<EconomyPrice> prices, int version = 0)
{
    auto made = std::make_shared<EconomyPrices>();
    made->prices = std::move(prices);
    made->version = version;
    made->alsoWhereForSale = true;
    return made;
}
// As the economy's own list comes.
Prices EconomysList(std::vector<EconomyPrice> prices)
{
    auto made = std::make_shared<EconomyPrices>(*List(std::move(prices)));
    made->alsoWhereForSale = false;
    return made;
}

// The stand-ins, loaded for one test: a pilot in flight, and two bases with what they trade.
class Market {
public:
    explicit Market(const char* commonFolder = TV_FAKE_GAME)
    {
        common_ = LoadLibraryA((std::string(commonFolder) + "/common.dll").c_str());
        CHECK(common_ != nullptr);
        LoadServer();
        if (common_ == nullptr || server_ == nullptr)
            return;
        state = reinterpret_cast<FakeMarketState_t>(GetProcAddress(common_, "FakeMarketState"))();
        add = reinterpret_cast<FakeMarketAdd_t>(GetProcAddress(common_, "FakeMarketAdd"));
        find = reinterpret_cast<FakeMarketFind_t>(GetProcAddress(common_, "FakeMarketFind"));
        traderCopies = reinterpret_cast<FakeTraderCopies_t>(GetProcAddress(common_, "FakeTraderCopies"));
        asks = reinterpret_cast<FakeTraderAsks_t>(GetProcAddress(common_, "FakeTraderAsks"));
        add(kHere, kGold, 300.0f, 129.0f, 150, 500, 0, 0.0f, -1.0f);
        add(kHere, kWater, 20.0f, 17.0f, 0, 0, 1, 0.0f, -1.0f);
        add(kHere, kEngines, 1000.0f, 1400.0f, 10, 40, 2, 5.0f, 0.3f);
        add(kThere, kGold, 300.0f, 600.0f, 0, 0, 1, 0.0f, -1.0f);
        add(kThere, kWater, 20.0f, 1.0f, 150, 500, 0, 3.0f, -0.2f);
        g_said.clear();
    }
    ~Market()
    {
        UnloadServer();
        if (common_ != nullptr) FreeLibrary(common_);
    }
    Market(const Market&) = delete;
    Market& operator=(const Market&) = delete;

    void LoadServer()
    {
        server_ = LoadLibraryA(TV_FAKE_GAME "/server.dll");
        CHECK(server_ != nullptr);
        if (server_ == nullptr)
            return;
        game = reinterpret_cast<FakeGameState_t>(GetProcAddress(server_, "FakeGameState"))();
        game->pilotThere = true;
        game->system = 11;
    }
    void UnloadServer()
    {
        if (server_ != nullptr) FreeLibrary(server_);
        server_ = nullptr;
        game = nullptr;
    }
    void SetMultiPlayer(bool on) const
    {
        reinterpret_cast<void(__cdecl*)(bool)>(GetProcAddress(common_, "?SetMultiPlayer@@YAX_N@Z"))(on);
    }
    float Price(unsigned base, unsigned good) const { return find(base, good)->price; }
    HMODULE Common() const { return common_; }
    HMODULE Server() const { return server_; }
    int Calls() const { return state->calls + (game != nullptr ? game->calls : 0); }

    FakeMarket* state = nullptr;
    FakeGame* game = nullptr;
    FakeMarketAdd_t add = nullptr;
    FakeMarketFind_t find = nullptr;
    FakeTraderCopies_t traderCopies = nullptr;
    FakeTraderAsks_t asks = nullptr;

private:
    HMODULE common_ = nullptr, server_ = nullptr;
};

// Time as the writer sees it. A second a step by default, so that no waiting time hides anything.
uint64_t g_now = 1000000;
void Steps(EconomyWriter& writer, const Prices& prices, int count = 4, uint64_t between = 1000)
{
    for (int i = 0; i < count; ++i)
        writer.Step(prices, g_now += between);
}

bool SameButPrice(const FakeMarketGood& a, const FakeMarketGood& b)
{
    return a.good == b.good && a.least == b.least && a.stock == b.stock && a.type == b.type && a.level == b.level && a.standing == b.standing;
}

}  // namespace

TEST(economy_writer_the_names_say_what_the_table_says)
{
    using UnDecorate_t = DWORD(WINAPI*)(PCSTR, PSTR, DWORD, DWORD);
    const auto undecorate = reinterpret_cast<UnDecorate_t>(GetProcAddress(LoadLibraryA("dbghelp.dll"), "UnDecorateSymbolName"));
    CHECK(undecorate != nullptr);
    for (int i = 0; undecorate != nullptr && i < tv::live::kEconomyFunctionCount; ++i) {
        char text[512] = "";
        undecorate(tv::live::kEconomyFunctions[i].exportName, text, sizeof(text), 0);
        CHECK_EQ(std::string(text), std::string(tv::live::kEconomyFunctions[i].signature));
    }
}

// Whatever the list asks for, no price is set at a base where the good can be bought. The game's table says that twice, by the kind of the line
// and by its stock, and one of the two is enough.
TEST(economy_writer_never_sets_a_price_where_the_good_is_for_sale)
{
    const Market market;
    const unsigned kKindOnly = 81u, kStockOnly = 82u, kLeastOnly = 83u, kOnlySold = 84u, kTaken = 85u;
    market.add(kThere, kKindOnly, 100.0f, 100.0f, 0, 0, 0, 0.0f, -1.0f);
    market.add(kThere, kStockOnly, 100.0f, 100.0f, 0, 500, 1, 0.0f, -1.0f);
    market.add(kThere, kLeastOnly, 100.0f, 100.0f, 150, 0, 1, 0.0f, -1.0f);
    market.add(kThere, kOnlySold, 100.0f, 100.0f, 0, 0, 2, 0.0f, -1.0f);
    market.add(kThere, kTaken, 100.0f, 100.0f, 0, 0, 1, 0.0f, -1.0f);
    const std::vector<EconomyPrice> all = {{kThere, kKindOnly, 130}, {kThere, kStockOnly, 130}, {kThere, kLeastOnly, 130}, {kThere, kOnlySold, 130},
                                           {kThere, kTaken, 130}, {kHere, kGold, 97}, {kThere, kGold, 750}};
    EconomyWriter writer(kOutside);
    const auto onlyWhereTaken = [&] {
        for (const unsigned good : {kKindOnly, kStockOnly, kLeastOnly, kOnlySold})
            CHECK_EQ(market.Price(kThere, good), 100.0f);
        CHECK_EQ(market.Price(kHere, kGold), 129.0f);
        CHECK_EQ(market.Price(kThere, kTaken), 130.0f);
        CHECK_EQ(market.Price(kThere, kGold), 750.0f);
        CHECK(writer.Status().state == EconomyStatus::State::Done);
        CHECK_EQ(writer.Status().changed, 2);
        CHECK_EQ(writer.Status().leftAlone, 5);
    };
    Steps(writer, EconomysList(all));
    onlyWhereTaken();
    CHECK_EQ(Said("5 left alone (the first is 81 at There: the base has it for sale)"), 1);

    // The list of a test sets them all. What it leaves behind goes home when the economy's takes its place.
    Steps(writer, List(all));
    CHECK_EQ(writer.Status().changed, 7);
    CHECK_EQ(market.Price(kThere, kStockOnly), 130.0f);
    Steps(writer, EconomysList(all));
    onlyWhereTaken();
    CHECK(!writer.IsOff());
}

TEST(economy_writer_every_function_is_found_by_its_name)
{
    const Market market;
    tv::live::EconomyApi api;
    const char* const missing = tv::live::FindEconomyFunctions(market.Common(), market.Server(), &api);
    CHECK_EQ(std::string(missing != nullptr ? missing : ""), std::string());
    CHECK_EQ(static_cast<size_t>(tv::live::kEconomyFunctionCount), sizeof(api) / sizeof(void*));
    void* const* const slots = reinterpret_cast<void* const*>(&api);
    for (size_t i = 0; i < sizeof(api) / sizeof(void*); ++i) {
        CHECK(slots[i] != nullptr);
        for (size_t j = 0; j < i; ++j)
            CHECK(slots[i] != slots[j]);
    }
}

// The same names in the real files, which are only read as files: no code of the game runs.
TEST(economy_writer_the_games_own_files_hold_every_name)
{
    const char* const install = std::getenv("FLHDE_DIR");
    if (install == nullptr) {
        testing::Skip("FLHDE_DIR is not set");
        return;
    }
    std::string files[2];
    for (int i = 0; i < 2; ++i) {
        std::ifstream in(std::string(install) + (i == 0 ? "\\EXE\\common.dll" : "\\EXE\\server.dll"), std::ios::binary);
        files[i].assign(std::istreambuf_iterator<char>(in), std::istreambuf_iterator<char>());
        CHECK(files[i].size() > 100000);
    }
    for (int i = 0; i < tv::live::kEconomyFunctionCount; ++i) {
        const auto& function = tv::live::kEconomyFunctions[i];
        const std::string name = std::string(1, '\0') + function.exportName + std::string(1, '\0');
        const bool found = files[function.inServer ? 1 : 0].find(name) != std::string::npos;
        if (!found)
            testing::Fail(__FILE__, __LINE__, std::string("not there: ") + function.exportName);
        CHECK(found);
    }
}
TEST(economy_writer_sets_a_price_and_nothing_else)
{
    const Market market;
    const FakeMarketGood gold = *market.find(kHere, kGold), engines = *market.find(kHere, kEngines), water = *market.find(kThere, kWater);
    EconomyWriter writer(kOutside);
    Steps(writer, List({{kHere, kGold, 97}, {kHere, kEngines, 2100}, {kThere, kWater, 1}}));
    CHECK_EQ(market.Price(kHere, kGold), 97.0f);
    CHECK_EQ(market.Price(kHere, kEngines), 2100.0f);
    CHECK_EQ(market.Price(kThere, kWater), 1.0f);      // which it is already
    CHECK_EQ(market.Price(kHere, kWater), 17.0f);      // not in the list
    CHECK_EQ(market.Price(kThere, kGold), 600.0f);
    CHECK(SameButPrice(*market.find(kHere, kGold), gold));
    CHECK(SameButPrice(*market.find(kHere, kEngines), engines));
    CHECK(SameButPrice(*market.find(kThere, kWater), water));
    CHECK_EQ(market.state->setCalls, 2);
    CHECK_EQ(market.state->goodsAdded, 0);
    CHECK_EQ(Said("economy: 2 prices set and read back, 0 put back, 1 as they should be already;"), 1);
    CHECK_EQ(writer.PriceInForce(kHere, kGold), 97);
    CHECK_EQ(writer.PriceInForce(kHere, kWater), 0);
    CHECK(writer.Status().state == EconomyStatus::State::Done);
    CHECK_EQ(writer.Status().changed, 2);
    CHECK_EQ(market.state->lastThread, GetCurrentThreadId());
    CHECK_EQ(market.game->badCalls, 0);
}

// The game multiplies the good's own price and cuts the product to whole credits. Whatever that price is, the
// one asked for must come out, and afterwards the one that was there before.
TEST(economy_writer_every_price_comes_out_to_the_credit)
{
    const Market market;
    const float own[] = {0.7f, 1.0f, 3.0f, 19.99f, 100.5f, 125.0f, 333.0f, 7777.0f, 65000.0f, 599983.0f};
    std::vector<unsigned> goods;
    for (const float price : own) {
        for (const float times : {0.4f, 1.0f, 1.6f}) {
            const float there = static_cast<float>(static_cast<int>(price * times));
            if (there < 1.0f)
                continue;
            goods.push_back(1000 + static_cast<unsigned>(goods.size()));
            market.add(kThere, goods.back(), price, there, 0, 0, 0, 0.0f, -1.0f);  // the values with which a factor of 1 does nothing
        }
    }
    CHECK(goods.size() > 20);
    for (const double factor : {0.3, 0.65, 0.81, 0.999, 1.001, 1.13, 1.5, 2.0}) {
        std::vector<EconomyPrice> list;
        std::vector<float> rest;
        for (const unsigned good : goods) {
            rest.push_back(market.Price(kThere, good));
            const int price = static_cast<int>(static_cast<double>(rest.back()) * factor + 0.5);
            list.push_back({kThere, good, price < 1 ? 1 : price > 1000000 ? 1000000 : price});
        }
        EconomyWriter writer(kOutside);
        Steps(writer, List(list));
        CHECK(!writer.IsOff());
        CHECK_EQ(writer.Status().leftAlone, 0);
        for (size_t i = 0; i < goods.size(); ++i)
            CHECK_EQ(static_cast<double>(market.Price(kThere, goods[i])), static_cast<double>(list[i].price));
        Steps(writer, List({}));
        for (size_t i = 0; i < goods.size(); ++i)
            CHECK_EQ(market.Price(kThere, goods[i]), rest[i]);
    }
}
TEST(economy_writer_the_multiplier_that_does_nothing_is_not_used)
{
    const Market market;
    market.add(kThere, kOdd, 100.5f, 90.0f, 0, 0, 0, 0.0f, -1.0f);  // to 100: half a credit above is the own price itself
    EconomyWriter writer(kOutside);
    Steps(writer, List({{kThere, kOdd, 100}}));
    CHECK_EQ(market.Price(kThere, kOdd), 100.0f);
    CHECK(!writer.IsOff());
}

TEST(economy_writer_a_new_list_replaces_the_old_one)
{
    const Market market;
    EconomyWriter writer(kOutside);
    Steps(writer, List({{kHere, kGold, 97}, {kHere, kWater, 34}, {kThere, kGold, 750}}));
    CHECK_EQ(market.Price(kThere, kGold), 750.0f);
    // The gold here moved on, from what the files say and not from what it was just now; the water is at
    // rest again and says so; the gold there is not spoken of any more.
    const int before = market.state->setCalls;
    Steps(writer, List({{kHere, kGold, 103}, {kHere, kWater, 17}}));
    CHECK_EQ(market.Price(kHere, kGold), 103.0f);
    CHECK_EQ(market.Price(kHere, kWater), 17.0f);
    CHECK_EQ(market.Price(kThere, kGold), 600.0f);
    CHECK_EQ(market.state->setCalls - before, 3);
    CHECK_EQ(Said("economy: 1 price set and read back, 2 put back, 0 as they should be already;"), 1);
    CHECK_EQ(writer.Status().changed, 1);
}

TEST(economy_writer_a_price_that_is_right_is_not_set_again)
{
    const Market market;
    EconomyWriter writer(kOutside);
    const Prices first = List({{kHere, kGold, 97}});
    Steps(writer, first);
    const int calls = market.Calls();
    CHECK_EQ(market.state->setCalls, 1);
    Steps(writer, first, 20);  // the same list: only whether the pilot is still there and in flight
    CHECK_EQ(market.state->setCalls, 1);
    CHECK_EQ(market.Calls() - calls, 40);
    Steps(writer, List({{kHere, kGold, 97}}));  // another list with the same price
    CHECK_EQ(market.state->setCalls, 1);
    CHECK_EQ(market.Price(kHere, kGold), 97.0f);
    CHECK_EQ(Said("economy: 0 prices set and read back, 0 put back, 1 as they should be already;"), 1);
}

TEST(economy_writer_leaves_alone_what_the_game_does_not_trade)
{
    const Market market;
    market.add(kThere, 80u, 0.5f, 0.0f, 0, 0, 1, 0.0f, -1.0f);  // costs nothing
    market.add(kThere, 81u, 0.0f, 5.0f, 0, 0, 1, 0.0f, -1.0f);  // has no price of its own to multiply
    EconomyWriter writer(kOutside);
    Steps(writer, List({{kThere, kEngines, 1500}, {kNowhere, kGold, 150}, {kHere, kUnknown, 15}, {kThere, 80u, 1}, {kThere, 81u, 7},
                        {kHere, kWater, 0}, {kHere, kWater, -20}, {kHere, kWater, 2000}, {kHere, kEngines, 3}, {kHere, kGold, 97}}));
    CHECK_EQ(market.Price(kHere, kGold), 97.0f);
    CHECK_EQ(market.Price(kHere, kWater), 17.0f);
    CHECK(market.find(kThere, kEngines) == nullptr);
    CHECK_EQ(market.state->setCalls, 1);
    CHECK_EQ(market.state->goodsAdded, 0);
    CHECK_EQ(Said(", 9 left alone (the first is 50 at There: the base does not trade it);"), 1);
    CHECK_EQ(writer.Status().leftAlone, 9);
    CHECK(!writer.IsOff());
}

TEST(economy_writer_waits_for_a_docked_pilot_to_take_off)
{
    const Market market;
    market.game->base = kHere;
    EconomyWriter writer(kOutside);
    const Prices prices = List({{kHere, kGold, 97}, {kThere, kWater, 9}});
    Steps(writer, prices, 10);
    CHECK_EQ(market.state->setCalls, 1);  // at the other base
    CHECK_EQ(market.Price(kHere, kGold), 129.0f);
    CHECK_EQ(Said("economy: at Here every price is the game's own"), 1);
    CHECK_EQ(Said("economy: 1 price set and read back, 0 put back, 0 as they should be already, 1 to be set when the pilot has left Here;"), 1);
    CHECK(writer.Status().state == EconomyStatus::State::Waiting);
    CHECK_EQ(writer.Status().why, std::string("the pilot is docked, and the trader there keeps his prices"));
    CHECK(writer.Status().waitsFor == EconomyStatus::For::TakeOff);
    CHECK_EQ(writer.Status().later, 1);

    market.game->base = 0;
    Steps(writer, prices);
    CHECK_EQ(market.state->setCalls, 2);
    CHECK_EQ(writer.Status().later, 0);
    market.game->base = kThere;
    Steps(writer, prices);
    CHECK_EQ(Said("economy: at There the trader asks 9 for water (1 in the game's files)"), 1);
    CHECK_EQ(Said("gold"), 0);  // of the other base
    CHECK(writer.Status().state == EconomyStatus::State::Done);

    // A newer list meanwhile: what it wants there has to wait for the take-off.
    const Prices newer = List({{kHere, kGold, 65}});
    Steps(writer, newer, 10);
    CHECK_EQ(market.state->setCalls, 3);
    CHECK_EQ(market.Price(kThere, kWater), 9.0f);
    CHECK(writer.Status().state == EconomyStatus::State::Waiting);
    market.game->base = 0;
    Steps(writer, newer);
    CHECK_EQ(market.Price(kHere, kGold), 65.0f);
    CHECK_EQ(market.Price(kThere, kWater), 1.0f);
    market.game->base = kThere;
    Steps(writer, newer);
    CHECK_EQ(Said("economy: at There every price is the game's own"), 1);
}

TEST(economy_writer_does_nothing_in_multiplayer)
{
    const Market market;
    market.SetMultiPlayer(true);
    EconomyWriter writer(kOutside);
    Steps(writer, List({{kHere, kGold, 97}}), 10);
    CHECK_EQ(market.Calls(), 0);  // SinglePlayer, and nothing else
    CHECK_EQ(market.state->singlePlayerCalls, 10);
    CHECK_EQ(g_said.size(), size_t{1});
    CHECK_EQ(Said("economy: no prices to set: this is not a single-player game"), 1);
}

// The flag alone is not believed: a multiplayer game has no server in this program that knows a pilot.
TEST(economy_writer_does_nothing_without_a_pilot)
{
    Market market;
    market.game->pilotThere = false;
    EconomyWriter writer(kOutside);
    const Prices prices = List({{kHere, kGold, 97}});
    Steps(writer, prices, 10);
    CHECK_EQ(market.state->calls, 0);
    CHECK_EQ(market.game->calls, 10);
    market.UnloadServer();
    Steps(writer, prices, 10);
    CHECK_EQ(market.state->calls, 0);
    CHECK_EQ(g_said.size(), size_t{1});
    CHECK_EQ(Said("economy: no prices to set: no pilot is in the game"), 1);
}

TEST(economy_writer_without_a_list_asks_nothing)
{
    const Market market;
    EconomyWriter writer(kOutside);
    Steps(writer, nullptr, 10);
    CHECK_EQ(market.Calls() + market.state->singlePlayerCalls, 0);
    CHECK_EQ(g_said.size(), size_t{0});
}

TEST(economy_writer_puts_everything_back_when_the_pilot_leaves)
{
    Market market;
    const FakeMarketGood gold = *market.find(kHere, kGold), engines = *market.find(kHere, kEngines);
    EconomyWriter writer(kOutside);
    const Prices prices = List({{kHere, kGold, 97}, {kHere, kEngines, 2100}});
    Steps(writer, prices);

    // The main menu, and server.dll goes too: one frame, and nothing of it is left.
    market.UnloadServer();
    Steps(writer, prices, 1, 16);
    CHECK(SameButPrice(*market.find(kHere, kGold), gold) && market.Price(kHere, kGold) == gold.price);
    CHECK(SameButPrice(*market.find(kHere, kEngines), engines) && market.Price(kHere, kEngines) == engines.price);
    CHECK_EQ(Said("economy: 2 prices put back as the game had them"), 1);
    CHECK_EQ(writer.Status().changed, 0);
    CHECK_EQ(market.state->setCalls, 4);

    // The next game gets them again, as this list is of no save.
    market.LoadServer();
    Steps(writer, prices);
    CHECK_EQ(market.Price(kHere, kGold), 97.0f);
    CHECK_EQ(market.state->setCalls, 6);
}

// What common.dll holds is there for as long as the program runs: prices of ours must not go online.
TEST(economy_writer_puts_everything_back_at_once_when_a_multiplayer_game_begins)
{
    const Market market;
    EconomyWriter writer(kOutside);
    const Prices prices = List({{kHere, kGold, 97}});
    Steps(writer, prices);
    market.SetMultiPlayer(true);
    Steps(writer, prices, 1);
    CHECK_EQ(market.Price(kHere, kGold), 129.0f);
    CHECK_EQ(market.state->setCalls, 2);
    Steps(writer, prices, 10);
    CHECK_EQ(market.state->setCalls, 2);
}

TEST(economy_writer_puts_everything_back_when_the_list_goes)
{
    const Market market;
    EconomyWriter writer(kOutside);
    Steps(writer, List({{kHere, kGold, 97}, {kThere, kGold, 720}}));
    Steps(writer, nullptr);
    CHECK_EQ(market.Price(kHere, kGold), 129.0f);
    CHECK_EQ(market.Price(kThere, kGold), 600.0f);
    CHECK_EQ(writer.Status().changed, 0);
}

TEST(economy_writer_a_price_somebody_else_changed_is_theirs)
{
    const Market market;
    EconomyWriter writer(kOutside);
    Steps(writer, List({{kHere, kGold, 97}, {kHere, kWater, 34}}));
    market.find(kHere, kGold)->price = 200.0f;
    Steps(writer, List({{kHere, kGold, 103}, {kHere, kWater, 34}}));
    CHECK_EQ(market.Price(kHere, kGold), 200.0f);
    CHECK_EQ(Said("1 left alone (the first is gold at Here: something else changed its price)"), 1);
    market.find(kHere, kWater)->price = 5.0f;
    Steps(writer, nullptr);
    CHECK_EQ(market.Price(kHere, kGold), 200.0f);
    CHECK_EQ(market.Price(kHere, kWater), 5.0f);
    CHECK(!writer.IsOff());
}

TEST(economy_writer_a_missing_function_switches_it_off_before_any_call)
{
    const Market market(TV_FAKE_GAME_SHORT);
    EconomyWriter writer(kOutside);
    Steps(writer, List({{kHere, kGold, 97}}), 5);
    CHECK(writer.IsOff());
    CHECK_EQ(market.Calls() + market.state->singlePlayerCalls, 0);
    CHECK_EQ(g_said.size(), size_t{1});
    CHECK_EQ(Said("economy: switched off for this session: the game does not export ?set_market_good@BaseData@@QAEXIHHW4TransactionType@@MMM@Z"), 1);
    CHECK_EQ(market.Price(kHere, kGold), 129.0f);
    CHECK(writer.Status().state == EconomyStatus::State::Off);
}

// Each function in turn, at the very first call: one line, nothing changed, and nothing called again.
TEST(economy_writer_a_fault_in_any_function_switches_it_off)
{
    const char* const functions[] = {"SinglePlayer", "BaseDataList_get", "get_base_data", "get_market", "set_market_good",
                                     "GetSystem", "GetBase", "GetPrice", "GetNominalPrice", "GetMinInventory"};
    CHECK_EQ(static_cast<int>(sizeof(functions) / sizeof(functions[0])), tv::live::kEconomyFunctionCount);
    for (const char* function : functions) {
        const Market market;
        strcpy_s(market.state->faultIn, function);
        strcpy_s(market.game->faultIn, function);
        EconomyWriter writer(kOutside);
        const Prices prices = List({{kHere, kGold, 97}, {kHere, kEngines, 2100}});
        Steps(writer, prices);
        CHECK(writer.IsOff());
        CHECK_EQ(Said("economy: switched off for this session: fault 0xC0000005 at somewhere in "), 1);
        CHECK(!g_said.empty() && g_said[0].find(function) != std::string::npos);
        CHECK_EQ(market.Price(kHere, kGold), 129.0f);
        CHECK_EQ(market.Price(kHere, kEngines), 1400.0f);
        const int calls = market.Calls();
        Steps(writer, prices);
        CHECK_EQ(market.Calls(), calls);
    }
}

// Half-way through: what was set before is put back, since the function that sets it worked until then.
TEST(economy_writer_after_a_failure_the_earlier_prices_are_put_back)
{
    const Market market;
    strcpy_s(market.game->faultIn, "GetNominalPrice");
    market.game->faultIn[0] = '\0';
    EconomyWriter writer(kOutside);
    Steps(writer, List({{kHere, kGold, 97}, {kHere, kWater, 34}}));
    CHECK_EQ(market.state->setCalls, 2);
    strcpy_s(market.game->faultIn, "GetNominalPrice");
    Steps(writer, List({{kHere, kGold, 97}, {kHere, kWater, 34}, {kHere, kEngines, 2100}}));
    CHECK(writer.IsOff());
    CHECK_EQ(Said("in pub::Market::GetNominalPrice; 2 changed prices to put back"), 1);
    CHECK_EQ(Said("economy: 2 prices put back as the game had them"), 1);
    CHECK_EQ(market.Price(kHere, kGold), 129.0f);
    CHECK_EQ(market.Price(kHere, kWater), 17.0f);
    CHECK_EQ(market.Price(kHere, kEngines), 1400.0f);
    CHECK_EQ(writer.Status().changed, 0);
}

// The function that sets prices itself fails from the third time on: nothing can be put back, and it says so.
TEST(economy_writer_what_cannot_be_put_back_is_said)
{
    const Market market;
    strcpy_s(market.state->faultIn, "set_market_good");
    market.state->faultAfter = 2;
    EconomyWriter writer(kOutside);
    Steps(writer, List({{kHere, kGold, 97}, {kHere, kWater, 34}, {kHere, kEngines, 2100}}));
    CHECK(writer.IsOff());
    CHECK_EQ(Said("economy: switched off for this session: fault 0xC0000005 at somewhere in BaseData::set_market_good; 3 changed prices to put back"), 1);
    CHECK_EQ(Said("economy: 2 prices could not be put back; close the game before you play online"), 1);
    CHECK_EQ(writer.Status().stuck, 2);  // the page says so too: the third was never set, and these two still are
    CHECK(market.Price(kHere, kGold) == 97.0f && market.Price(kHere, kWater) == 34.0f && market.Price(kHere, kEngines) == 1400.0f);
    const int calls = market.state->setCalls;
    Steps(writer, List({{kHere, kGold, 97}}));
    CHECK_EQ(market.state->setCalls, calls);
}

TEST(economy_writer_a_price_that_does_not_take_switches_it_off)
{
    for (const bool FakeMarket::* const wrong : {&FakeMarket::setsNothing, &FakeMarket::setsOneMore, &FakeMarket::setsStockToo}) {
        const Market market;
        EconomyWriter writer(kOutside);
        Steps(writer, List({{kHere, kWater, 34}}));
        CHECK_EQ(market.Price(kHere, kWater), 34.0f);
        const_cast<bool&>(market.state->*wrong) = true;
        const Prices prices = List({{kHere, kWater, 34}, {kHere, kGold, 97}, {kHere, kEngines, 2100}});
        const int before = market.state->setCalls;
        Steps(writer, prices, 1);
        CHECK_EQ(market.state->setCalls - before, 1);  // the gold, and nothing after it
        Steps(writer, prices);
        CHECK_EQ(market.Price(kHere, kEngines), 1400.0f);
        CHECK(writer.IsOff());
        const char* const said = wrong == &FakeMarket::setsNothing   ? "gold at Here was set to 97, and 129 is there"
                                 : wrong == &FakeMarket::setsOneMore ? "gold at Here was set to 97, and 98 is there"
                                                                     : "setting the price of gold at Here changed more than its price";
        CHECK_EQ(Said(said), 1);
    }
}

// The one assumption about the game's insides is checked before anything is written.
TEST(economy_writer_a_table_laid_out_otherwise_is_noticed_before_anything_is_set)
{
    const Market market;
    market.state->otherLayout = true;
    EconomyWriter writer(kOutside);
    Steps(writer, List({{kHere, kGold, 97}}));
    CHECK(writer.IsOff());
    CHECK_EQ(market.state->setCalls, 0);
    CHECK_EQ(Said("the table of Here reads otherwise than the game says (gold: price 500 and 129, stock 150 and 150)"), 1);
}

TEST(economy_writer_a_game_whose_data_is_not_loaded_is_left_alone)
{
    const Market market;
    market.state->notLoaded = true;
    EconomyWriter writer(kOutside);
    Steps(writer, List({{kHere, kGold, 97}}));
    CHECK_EQ(market.state->setCalls, 0);
    CHECK_EQ(Said("1 left alone (the first is gold at Here: the game has no such base)"), 1);
}

// A long list is spread over frames, and a pilot who docks in the middle of it finds what is set by then until they leave.
TEST(economy_writer_a_long_list_takes_a_few_prices_a_frame)
{
    const Market market;
    std::vector<EconomyPrice> list;
    for (unsigned i = 0; i < 400; ++i) {
        market.add(kThere, 5000 + i * 7919 % 400, 100.0f, 100.0f, 0, 0, 1, 0.0f, -1.0f);
        list.push_back({kThere, 5000 + i, 150});
    }
    EconomyWriter writer(kOutside);
    const Prices prices = List(list);
    int before = 0, most = 0, steps = 0;
    for (; steps < 1000 && !Said("economy: 400 prices set"); ++steps) {
        writer.Step(prices, ++g_now);  // the next frame, not a second later
        const int now = market.state->setCalls;
        most = now - before > most ? now - before : most;
        before = now;
        if (steps == 1) {
            CHECK(writer.Status().state == EconomyStatus::State::Working);
            market.game->base = kThere;
            writer.Step(prices, ++g_now);
            CHECK_EQ(market.state->setCalls, now);
            CHECK_EQ(Said("more there"), 1);
            market.game->base = 0;
            g_now += 1000;
        }
    }
    CHECK_EQ(before, 400);
    CHECK(most > 0 && most <= EconomyWriter::kPricesPerStep);
    CHECK(steps >= 400 / EconomyWriter::kPricesPerStep);
    for (unsigned i = 0; i < 400; ++i)
        CHECK_EQ(market.Price(kThere, 5000 + i), 150.0f);
    before = market.state->setCalls;
    most = steps = 0;
    for (; steps < 1000 && !Said("economy: 0 prices set and read back, 400 put back"); ++steps) {  // none of them is asked for any more
        writer.Step(List({}), ++g_now);
        const int now = market.state->setCalls;
        most = now - before > most ? now - before : most;
        before = now;
    }
    CHECK(most > 0 && most <= EconomyWriter::kPricesPerStep);
    for (unsigned i = 0; i < 400; ++i)
        CHECK_EQ(market.Price(kThere, 5000 + i), 100.0f);
}

// ---------------------------------------------------------------------------------------------
// The trader. He copies the prices of his base when the pilot comes into it, so what is changed there while the pilot
// is docked he does not ask, and the writer has to know that at every moment.
// ---------------------------------------------------------------------------------------------

// The pilot comes into a base: the server knows it first, and some frames later the trader copies his prices.
void ComeInto(EconomyWriter& writer, const Prices& prices, const Market& market, unsigned base, int framesBefore)
{
    market.game->base = base;
    Steps(writer, prices, framesBefore, 16);
    market.traderCopies(base);
    Steps(writer, prices, 40, 16);
}
void TakeOff(EconomyWriter& writer, const Prices& prices, const Market& market)
{
    market.traderCopies(0);
    market.game->base = 0;
    Steps(writer, prices, 40, 16);
}
// Out of the game for so long, and into a save that was made at a base.
void LoadAt(EconomyWriter& writer, const Prices& prices, const Market& market, unsigned base, int outMs, int framesBefore)
{
    market.game->pilotThere = false;
    market.traderCopies(0);
    Steps(writer, prices, outMs / 16, 16);
    market.game->pilotThere = true;
    ComeInto(writer, prices, market, base, framesBefore);
}
// What the writer says is in force there, which the pages go by: its own price, or what the game's files say.
float InForce(const EconomyWriter& writer, unsigned base, unsigned good, float inFiles)
{
    const int price = writer.PriceInForce(base, good);
    return price != 0 ? static_cast<float>(price) : inFiles;
}

// 400 prices at one base: more than a frame looks at while a pilot is in the game.
Prices Many(const Market& market, int version = 0)
{
    std::vector<EconomyPrice> list;
    for (unsigned i = 0; i < 400; ++i) {
        market.add(kThere, 5000 + i * 7919 % 400, 100.0f, 100.0f, 0, 0, 1, 0.0f, -1.0f);
        list.push_back({kThere, 5000 + i, 150});
    }
    return List(list, version);
}
int NotTheFiles(const Market& market)
{
    int count = 0;
    for (unsigned i = 0; i < 400; ++i)
        count += market.Price(kThere, 5000 + i) != 100.0f;
    return count;
}

// The list is that of the newest save, and the game that is loaded may be an older one: what was short in the one is not in the other.
// So each time a pilot comes into the game nothing is set until the game has saved again, which another version of the list tells.
TEST(economy_writer_a_game_that_was_loaded_has_to_save_first)
{
    for (const unsigned base : {0u, kHere}) {
        for (const bool listCameFirst : {true, false}) {
            const Market market;
            market.game->pilotThere = false;
            EconomyWriter writer(kOutside);
            const Prices there = List({{kHere, kGold, 97}, {kThere, kGold, 750}}, 5);
            Steps(writer, listCameFirst ? there : nullptr, 20, 100);
            market.game->pilotThere = true;
            ComeInto(writer, listCameFirst ? there : nullptr, market, base, 3);
            Steps(writer, there, 600, 100);  // a minute, at the prices of the files
            CHECK_EQ(market.state->setCalls, 0);
            CHECK(writer.Status().state == EconomyStatus::State::Waiting && writer.Status().waitsFor == EconomyStatus::For::OwnSave);
            CHECK_EQ(writer.Status().changed, 0);
            CHECK_EQ(writer.PriceInForce(kThere, kGold), 0);
            CHECK_EQ(Said("economy: no prices to set: no save of the game that was loaded has counted yet"), 1);

            // Saved: at the base only by the player's own hand, so its trader goes on with what he has.
            const Prices own = List({{kHere, kGold, 97}, {kThere, kGold, 750}}, 6);
            Steps(writer, own, 40, 16);
            CHECK_EQ(market.Price(kThere, kGold), 750.0f);
            CHECK_EQ(market.Price(kHere, kGold), base == kHere ? 129.0f : 97.0f);
            CHECK(writer.Status().state == (base == kHere ? EconomyStatus::State::Waiting : EconomyStatus::State::Done));
            if (base == kHere) {
                CHECK(writer.Status().waitsFor == EconomyStatus::For::TakeOff);
                CHECK_EQ(InForce(writer, kHere, kGold, 129.0f), market.asks(kGold));
                CHECK_EQ(InForce(writer, kThere, kGold, 600.0f), 750.0f);  // where the pilot may be taking the gold
                TakeOff(writer, own, market);
            }
            CHECK_EQ(market.Price(kHere, kGold), 97.0f);
            CHECK(writer.Status().state == EconomyStatus::State::Done);
            ComeInto(writer, own, market, kHere, 1);
            CHECK_EQ(market.asks(kGold), 97.0f);
        }
    }
}

// Saved at a base, left for the menu and loaded again, however fast that goes: the trader asks what is in the files, the pages know it, and
// so it stays until the pilot has taken off, for which the game saves.
TEST(economy_writer_a_game_loaded_at_a_base_trades_at_the_files_prices)
{
    for (const int outMs : {16, 200, 1900, 5000, 60000}) {
        for (const int framesBefore : {0, 1, 30}) {
            const Market market;
            EconomyWriter writer(kOutside);
            Steps(writer, List({}, 5), 4, 16);
            const Prices prices = List({{kHere, kGold, 97}, {kThere, kGold, 750}}, 6);
            Steps(writer, prices, 40, 16);
            ComeInto(writer, prices, market, kHere, framesBefore);
            CHECK_EQ(market.asks(kGold), 97.0f);
            for (const unsigned base : {kHere, kThere}) {
                const float inFiles = base == kHere ? 129.0f : 600.0f;
                LoadAt(writer, prices, market, base, outMs, framesBefore);
                CHECK_EQ(market.asks(kGold), inFiles);
                CHECK_EQ(InForce(writer, base, kGold, inFiles), market.asks(kGold));
                CHECK_EQ(market.Price(base, kGold), inFiles);
                CHECK(writer.Status().waitsFor == EconomyStatus::For::OwnSave);
            }
            g_now += 60000;
            TakeOff(writer, prices, market);
            CHECK_EQ(market.Price(kHere, kGold), 129.0f);
            const Prices saved = List({{kHere, kGold, 97}, {kThere, kGold, 750}}, 7);
            Steps(writer, saved, 40, 16);
            ComeInto(writer, saved, market, kHere, framesBefore);
            CHECK_EQ(market.asks(kGold), 97.0f);
            CHECK(!writer.IsOff());
        }
    }
}

// Which of the lists that come is the loaded game's own, and which is still of the one before.
TEST(economy_writer_the_save_of_the_game_before_does_not_count)
{
    const std::vector<EconomyPrice> what = {{kHere, kGold, 97}, {kThere, kGold, 750}};
    for (const unsigned leftAt : {0u, kHere}) {
        const Market market;
        EconomyWriter writer(kOutside);
        Steps(writer, List({}, 1), 4, 16);
        Steps(writer, List(what, 2), 40, 16);
        if (leftAt != 0)
            ComeInto(writer, List(what, 2), market, leftAt, 1);
        CHECK_EQ(market.Price(kThere, kGold), 750.0f);

        // A list that comes while nobody plays, for longer than the save made on leaving takes.
        market.game->pilotThere = false;
        Steps(writer, List(what, 2), 100, 16);
        Steps(writer, List(what, 3), 1000, 16);
        market.game->base = 0;
        market.game->pilotThere = true;
        Steps(writer, List(what, 3), 2000, 16);
        CHECK_EQ(writer.Status().changed, 0);
        CHECK(writer.Status().waitsFor == EconomyStatus::For::OwnSave);
        Steps(writer, List(what, 4), 40, 16);
        CHECK_EQ(writer.Status().changed, 2);

        // Left at a base, for which the game saves, or a moment after a save; and the next one is there before the list of that save.
        market.game->base = leftAt;
        Steps(writer, List(what, 4), 40, 16);
        market.game->pilotThere = false;
        Steps(writer, List(what, 4), 60, 16);
        market.game->base = kHere;
        market.game->pilotThere = true;
        Steps(writer, List(what, 4), 60, 16);
        CHECK_EQ(writer.Status().changed, 0);
        Steps(writer, List(what, 5), 2000, 16);  // it does not count later on either
        CHECK_EQ(writer.Status().changed, 0);
        CHECK_EQ(market.Price(kThere, kGold), 600.0f);
        CHECK(writer.Status().waitsFor == EconomyStatus::For::OwnSave);
        market.game->base = 0;
        Steps(writer, List(what, 6), 40, 16);
        CHECK_EQ(writer.Status().changed, 2);
    }
}

// In a jump the server has the pilot in one system and then in the next, and the game saves on arriving: nothing of ours leaves the
// game, and the list of that save is set at once. Were the pilot nowhere in between, it would be taken for a game that was left: the game's
// own prices, until a save that comes ten seconds later or more.
TEST(economy_writer_a_jump_changes_nothing_and_its_save_brings_the_new_prices)
{
    for (const int framesNowhere : {0, 1, 200}) {
        const Market market;
        EconomyWriter writer(kOutside);
        Steps(writer, List({}, 1), 4, 16);
        const Prices prices = List({{kHere, kGold, 97}, {kThere, kGold, 750}}, 2);
        Steps(writer, prices, 40, 16);
        const int before = market.state->setCalls;
        market.game->system = 0;
        for (int frame = 0; frame < framesNowhere; ++frame)
            Steps(writer, prices, 1, 16);
        market.game->system = 12;
        Steps(writer, prices, 120, 16);
        CHECK_EQ(market.state->setCalls - before, framesNowhere == 0 ? 0 : 2);
        CHECK_EQ(market.Price(kHere, kGold), framesNowhere == 0 ? 97.0f : 129.0f);
        Steps(writer, List({{kHere, kGold, 100}, {kThere, kGold, 740}}, 3), 40, 16);
        CHECK_EQ(market.Price(kHere, kGold), framesNowhere == 0 ? 100.0f : 129.0f);
        g_now += 10000;
        Steps(writer, List({{kHere, kGold, 100}, {kThere, kGold, 740}}, 4), 40, 16);
        CHECK_EQ(market.Price(kHere, kGold), 100.0f);
        CHECK_EQ(market.Price(kThere, kGold), 740.0f);
        CHECK(writer.Status().state == EconomyStatus::State::Done);
    }
}

// Out of the game for however long, and there again: whenever the writer says that the list is in the game, all of it is.
TEST(economy_writer_a_pilot_who_is_soon_back_finds_every_price)
{
    for (int framesOut = 1; framesOut < 160; framesOut += framesOut < 10 ? 1 : 3) {
        const Market market;
        EconomyWriter writer(kOutside);
        const Prices prices = Many(market);
        Steps(writer, prices, 60, 16);
        market.game->pilotThere = false;
        Steps(writer, prices, framesOut, 16);
        CHECK_EQ(NotTheFiles(market), 0);
        market.game->pilotThere = true;
        int wrong = 0;
        for (int frame = 0; frame < 60; ++frame) {
            Steps(writer, prices, 1, 16);
            if (writer.Status().state == EconomyStatus::State::Done)
                wrong += 400 - NotTheFiles(market);
        }
        CHECK_EQ(wrong, 0);
        CHECK(writer.Status().state == EconomyStatus::State::Done);
        CHECK_EQ(writer.Status().changed, 400);
    }
}

// There may be no list any more in the middle of a game: the plugin's memory cannot be used, or the overlay was switched off. What was set
// goes back by the rule for that, and whatever list comes after may be of any game.
TEST(economy_writer_a_list_that_goes_while_docked)
{
    for (const bool leavesTheGame : {false, true}) {
        const Market market;
        EconomyWriter writer(kOutside);
        Steps(writer, List({}, 1), 4, 16);
        const Prices prices = List({{kHere, kGold, 97}, {kHere, kWater, 34}, {kThere, kGold, 750}}, 2);
        Steps(writer, prices, 40, 16);
        ComeInto(writer, prices, market, kHere, 1);
        Steps(writer, nullptr, 40, 16);
        CHECK_EQ(market.Price(kThere, kGold), 600.0f);
        CHECK_EQ(market.Price(kHere, kGold), market.asks(kGold));
        CHECK_EQ(InForce(writer, kHere, kGold, 129.0f), market.asks(kGold));
        CHECK(writer.Status().state == EconomyStatus::State::Waiting && writer.Status().waitsFor == EconomyStatus::For::Prices);
        CHECK_EQ(writer.Status().changed, 2);
        if (leavesTheGame) {
            market.game->pilotThere = false;
            Steps(writer, nullptr, 1, 16);
        } else {
            TakeOff(writer, nullptr, market);
        }
        CHECK_EQ(market.Price(kHere, kGold), 129.0f);
        CHECK_EQ(market.Price(kHere, kWater), 17.0f);
        CHECK_EQ(writer.Status().changed, 0);
        const int calls = market.Calls();
        Steps(writer, nullptr, 40, 16);
        CHECK_EQ(market.Calls(), calls);

        market.game->pilotThere = true;
        market.game->base = 0;
        Steps(writer, prices, 40, 300);  // longer than a save that was made on leaving may take to get here
        CHECK_EQ(writer.Status().changed, 0);
        CHECK(writer.Status().waitsFor == EconomyStatus::For::OwnSave);
        Steps(writer, List({{kHere, kGold, 97}}, 3), 40, 16);
        CHECK_EQ(market.Price(kHere, kGold), 97.0f);
    }
}
// A save made while docked brings a new list.
TEST(economy_writer_a_new_list_reaches_the_docked_pilots_trader_last)
{
    const Market market;
    EconomyWriter writer(kOutside);
    const Prices first = List({{kHere, kGold, 97}, {kHere, kWater, 34}, {kThere, kGold, 750}});
    Steps(writer, first, 40, 16);
    ComeInto(writer, first, market, kHere, 1);
    const Prices second = List({{kHere, kGold, 110}, {kThere, kGold, 700}, {kThere, kWater, 9}});
    Steps(writer, second, 40, 16);
    CHECK_EQ(market.Price(kThere, kGold), 700.0f);
    CHECK_EQ(market.Price(kThere, kWater), 9.0f);
    for (const unsigned good : {kGold, kWater}) {
        CHECK_EQ(market.Price(kHere, good), market.asks(good));
        CHECK_EQ(static_cast<float>(writer.PriceInForce(kHere, good)), market.asks(good));
    }
    CHECK(writer.Status().waitsFor == EconomyStatus::For::TakeOff);
    TakeOff(writer, second, market);
    CHECK_EQ(market.Price(kHere, kGold), 110.0f);
    CHECK_EQ(market.Price(kHere, kWater), 17.0f);
    CHECK(writer.Status().state == EconomyStatus::State::Done);
}

// Once something has gone wrong, too: what the trader of the docked pilot copied stays in the game until the pilot has left him.
TEST(economy_writer_after_a_failure_the_docked_pilots_trader_comes_last)
{
    const Market market;
    EconomyWriter writer(kOutside);
    const Prices prices = List({{kHere, kGold, 97}, {kHere, kWater, 34}, {kThere, kGold, 750}});
    Steps(writer, prices, 40, 16);
    ComeInto(writer, prices, market, kHere, 1);
    strcpy_s(market.game->faultIn, "GetBase");
    Steps(writer, prices, 40, 16);
    CHECK_EQ(Said("economy: switched off for this session: fault 0xC0000005 at somewhere in pub::Player::GetBase"), 1);
    CHECK_EQ(market.Price(kThere, kGold), 600.0f);
    CHECK_EQ(market.Price(kHere, kGold), market.asks(kGold));
    CHECK_EQ(market.Price(kHere, kWater), market.asks(kWater));
    CHECK_EQ(InForce(writer, kHere, kGold, 129.0f), market.asks(kGold));
    market.game->faultIn[0] = '\0';
    TakeOff(writer, prices, market);
    CHECK_EQ(market.Price(kHere, kGold), 129.0f);
    CHECK_EQ(market.Price(kHere, kWater), 17.0f);
    CHECK_EQ(writer.Status().changed, 0);
    CHECK(writer.IsOff());
}

// Where the rules for the way back meet: the pilot is docked, so his trader's prices would have to wait; but there is no pilot any more, or
// the game is one with other players, or it cannot be asked. Then none waits, and what could not be put back before is tried once more
// before anybody else is in the game.
TEST(economy_writer_the_docked_pilots_trader_does_not_hold_up_a_game_with_others)
{
    enum { TheMenu, Others, NotToBeAsked };
    for (const int what : {TheMenu, Others, NotToBeAsked}) {
        const Market market;
        EconomyWriter writer(kOutside);
        const Prices prices = List({{kHere, kGold, 97}, {kHere, kWater, 34}, {kThere, kGold, 750}});
        Steps(writer, prices, 40, 16);
        ComeInto(writer, prices, market, kHere, 1);
        strcpy_s(market.game->faultIn, "GetSystem");
        Steps(writer, prices, 40, 16);
        CHECK_EQ(market.Price(kThere, kGold), 600.0f);
        CHECK_EQ(writer.Status().changed, 2);
        market.game->faultIn[0] = '\0';
        if (what == TheMenu)
            market.game->pilotThere = false;
        else if (what == Others)
            market.SetMultiPlayer(true);
        else
            strcpy_s(market.state->faultIn, "SinglePlayer");
        Steps(writer, prices, 1, 16);
        CHECK_EQ(market.Price(kHere, kGold), 129.0f);
        CHECK_EQ(market.Price(kHere, kWater), 17.0f);
        CHECK_EQ(writer.Status().changed, 0);
    }
    const Market market;
    strcpy_s(market.state->faultIn, "set_market_good");
    market.state->faultAfter = 2;
    EconomyWriter writer(kOutside);
    Steps(writer, List({{kHere, kGold, 97}, {kHere, kWater, 34}, {kHere, kEngines, 2100}}));
    CHECK_EQ(writer.Status().stuck, 2);
    market.state->faultIn[0] = '\0';
    Steps(writer, nullptr, 10);
    CHECK_EQ(market.Price(kHere, kGold), 97.0f);
    market.SetMultiPlayer(true);
    Steps(writer, nullptr, 1, 16);
    CHECK_EQ(market.Price(kHere, kGold), 129.0f);
    CHECK_EQ(market.Price(kHere, kWater), 17.0f);
    CHECK_EQ(writer.Status().stuck, 0);
}

// What common.dll holds is there for as long as the program runs. The game says that it is no longer a single-player one as soon as the player
// has chosen Multiplayer in the main menu, before there is a server to choose: the next frame leaves nothing of ours. At the menu there
// has been nothing since the pilot was gone.
TEST(economy_writer_nothing_is_left_one_frame_after_single_player_ends)
{
    for (const bool byTheMenu : {false, true}) {
        const Market market;
        EconomyWriter writer(kOutside);
        const Prices prices = Many(market);
        Steps(writer, prices, 60, 16);
        CHECK_EQ(writer.Status().changed, 400);
        CHECK_EQ(NotTheFiles(market), 400);
        if (byTheMenu)
            market.game->pilotThere = false;
        else
            market.SetMultiPlayer(true);
        Steps(writer, prices, 1, 1);
        CHECK_EQ(NotTheFiles(market), 0);
        CHECK_EQ(writer.Status().changed, 0);
        CHECK_EQ(Said("economy: 400 prices put back as the game had them"), 1);
        const int calls = market.state->setCalls;
        market.SetMultiPlayer(true);
        Steps(writer, prices, 100, 16);
        CHECK_EQ(market.state->setCalls, calls);
    }
}
// What is set is written down first, in a place for so many and no more. A price that finds none is not set, so that all of them find back.
TEST(economy_writer_no_more_is_set_than_can_be_put_back)
{
    const Market market;
    const int asked = tv::live::PriceBook::kMost + 100;
    std::vector<EconomyPrice> list;
    for (int i = 0; i < asked; ++i) {
        const unsigned base = 500u + static_cast<unsigned>(i) / 400u, good = 5000u + static_cast<unsigned>(i) * 7919u % 400u;
        list.push_back({base, good, 150});
        market.add(base, good, 100.0f, 100.0f, 0, 0, 1, 0.0f, -1.0f);
    }
    const auto changed = [&] {
        int count = 0;
        for (const EconomyPrice& one : list)
            count += market.Price(one.base, one.good) != 100.0f;
        return count;
    };
    EconomyWriter writer(kOutside);
    const Prices prices = List(list);
    Steps(writer, prices, 400, 16);
    CHECK_EQ(changed(), tv::live::PriceBook::kMost);
    CHECK_EQ(writer.Status().leftAlone, 100);
    CHECK(!writer.IsOff());
    market.game->pilotThere = false;
    Steps(writer, prices, 1, 16);
    CHECK_EQ(changed(), 0);
}

// A base the game's server has no object for: GetPrice and GetMinInventory then say so with a number of their own, before they look at
// any table. That says nothing about how a table is laid out, and nothing about the other bases.
TEST(economy_writer_a_base_the_server_does_not_answer_for_is_left_alone)
{
    const Market market;
    market.game->silentBase = kThere;
    EconomyWriter writer(kOutside);
    Steps(writer, List({{kThere, kGold, 750}, {kHere, kGold, 97}, {kThere, kWater, 9}}));
    CHECK(!writer.IsOff());
    CHECK_EQ(market.Price(kHere, kGold), 97.0f);
    CHECK_EQ(market.Price(kThere, kGold), 600.0f);
    CHECK_EQ(writer.Status().leftAlone, 2);
    CHECK_EQ(Said("economy: 1 price set and read back, 0 put back, 0 as they should be already, 2 left alone (the first is gold at There: the game's server does not answer for the base);"), 1);

    // One that had answered before: what was set there is put back, for which the server is not needed.
    market.game->silentBase = kHere;
    Steps(writer, List({{kHere, kGold, 110}, {kThere, kGold, 750}}));
    CHECK(!writer.IsOff());
    CHECK_EQ(market.Price(kHere, kGold), 129.0f);
    CHECK_EQ(market.Price(kThere, kGold), 750.0f);
    CHECK_EQ(writer.Status().leftAlone, 1);
}

TEST(economy_writer_is_switched_on_by_the_word_on_alone)
{
    wchar_t file[MAX_PATH] = L"";
    GetModuleFileNameW(nullptr, file, MAX_PATH);
    wcscpy_s(wcsrchr(file, L'.'), 5, L".ini");
    const struct { const char* line; bool sets; } cases[] = {{"economy = on", true}, {"economy = ON ; a note", true}, {"economy = preview", false},
        {"economy = off", false}, {"economy = yes", false}, {"economy = 1", false}, {"economy =", false}, {"", false}};
    for (const auto& one : cases) {
        FILE* out = nullptr;
        _wfopen_s(&out, file, L"wb");
        CHECK(out != nullptr);
        if (out == nullptr)
            return;
        std::fprintf(out, "[TradeView]\n%s\n", one.line);
        std::fclose(out);
        tv::g_cfg = tv::Config();
        tv::LoadConfig(nullptr);
        CHECK_EQ(tv::g_cfg.economy == tv::EconomyMode::On, one.sets);
        CHECK_EQ(tv::g_cfg.testEconomyFactor, 0.0f);
    }
    DeleteFileW(file);
    tv::g_cfg = tv::Config();
}