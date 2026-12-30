// The living market as the plugin hands it out (src/plugin/data/economy.h): made of the history that is there, by what the settings
// say; and the place where something that sets prices in the game takes them from.
#include "testing.h"

#include <windows.h>

#include <cstdio>
#include <filesystem>
#include <fstream>
#include <memory>
#include <string>

#include "fixture_install.h"
#include "fixture_saves.h"
#include "fldata/flhash.h"
#include "plugin/config.h"
#include "plugin/data/economy.h"
#include "plugin/data/memory.h"
#include "plugin/data/remember.h"
#include "plugin_stand_ins.h"

namespace {

namespace fs = std::filesystem;
using tv::EconomyMode;
using tv::data::Economy;

const fl::Index& Mini()
{
    static fl::Index index;
    static bool built = false;
    if (!built) {
        std::string error;
        CHECK(fl::BuildIndex(MiniExe(), &index, &error));
        built = true;
    }
    return index;
}

// Folders of these tests' own, beside this program.
fs::path Own(const char* name)
{
    wchar_t program[MAX_PATH] = L"";
    GetModuleFileNameW(nullptr, program, MAX_PATH);
    return fs::path(program).parent_path() / name;
}
fs::path Saves() { return Own("economy-saves"); }
fs::path Memory() { return Own("economy-memory"); }

// The plugin remembers saves from here on, and none so far; or, without `on`, does not (remember = off).
void RememberAnew(bool on)
{
    std::error_code ec;
    tv::data::RememberIn(fs::path());
    fs::remove_all(Memory(), ec);
    if (on)
        fs::create_directories(Memory(), ec);
    tv::data::RememberIn(on ? Memory() : fs::path());
}

// Settings of a test's own, for as long as it lives.
struct Settings {
    explicit Settings(EconomyMode mode, bool remember = true)
    {
        tv::g_cfg.remember = remember;
        tv::g_cfg.economy = mode;
        tv::g_cfg.economyStrength = 1.0f;
    }
    ~Settings()
    {
        RememberAnew(false);
        tv::g_cfg = before;
    }
    const tv::Config before = tv::g_cfg;
};

// The game writes that save, under a name of the test's.
void GameSaves(const char* fixture, const char* as)
{
    std::error_code ec;
    fs::create_directories(Saves(), ec);
    CHECK(fs::copy_file(FixtureSaves() / fixture, Saves() / as, fs::copy_options::overwrite_existing, ec));
}

// The evening's saves up to one of them, read as the plugin reads a save folder the first time.
void ReadTheEvening(std::initializer_list<const char*> files)
{
    std::error_code ec;
    RememberAnew(tv::g_cfg.remember);
    fs::remove_all(Saves(), ec);
    for (const char* const file : files)
        GameSaves(file, file);
    tv::data::WorkOutHistory(Mini(), files.size() == 0 ? fs::path() : Saves());
    fs::remove_all(Saves(), ec);
}

int CountLogged(const std::string& part)
{
    int count = 0;
    for (const std::string& line : stand_ins::Logged())
        count += line.find(part) != std::string::npos;
    return count;
}

int Beta() { return Mini().universe.FindBase("Bb01_01_Base"); }
int Gold() { return Mini().goods.FindGood("commodity_gold"); }

}  // namespace

// The evening: 30 gold bought at Planet Alpha and sold at Beta Station, 4,500 credits' worth.
TEST(economy_data_follows_the_history)
{
    const Settings settings(EconomyMode::Preview);
    ReadTheEvening({"log-1.fl", "log-2.fl", "log-now.fl"});
    stand_ins::Logged().clear();
    tv::data::WorkOutEconomy(Mini());
    const std::shared_ptr<const Economy> then = tv::data::GetEconomy();
    CHECK(then != nullptr);
    if (then == nullptr)
        return;
    CHECK(then->mode == EconomyMode::Preview && then->haveSave && !then->failed);
    CHECK_EQ(then->market.at, 14700.0);
    CHECK_EQ(CountLogged("data: economy: preview, strength 1.00, after 4 h 05 min played: "), 1);

    // The same history again: nothing is worked out a second time.
    tv::data::WorkOutEconomy(Mini());
    CHECK(tv::data::GetEconomy() == then);
    CHECK_EQ(CountLogged("data: economy: preview, "), 1);

    ReadTheEvening({"log-1.fl", "log-2.fl", "log-now.fl", "log-later.fl"});
    tv::data::WorkOutEconomy(Mini());
    const std::shared_ptr<const Economy> later = tv::data::GetEconomy();
    CHECK(later != then && later->version > then->version);
    CHECK_EQ(later->market.at, 16380.0);
    CHECK_EQ(then->market.at, 14700.0);  // whoever holds the old one still has it as it was

    // It is what the model makes of that history, by the strength in the settings.
    const auto history = tv::data::GetHistory();
    const fl::EconomyNow own = fl::WorkOutEconomy(Mini(), history->past, 1.0);
    CHECK_EQ(later->market.markets.size(), own.markets.size());
    CHECK_EQ(later->market.FactorAt(Beta(), Gold()), own.FactorAt(Beta(), Gold()));
}

// The save the stand-in shows the page with (tests/host/check_market.h), in the folder as it is then: something the pilot moved, and
// something that goes on where they have been. If a number of the model changes and this fails, that save needs another time played:
// the check says when something goes on.
TEST(economy_data_the_save_for_the_stand_in_has_both_kinds)
{
    const Settings settings(EconomyMode::Preview);
    ReadTheEvening({"log-1.fl", "log-2.fl", "log-3.fl", "log-market.fl"});
    tv::data::WorkOutEconomy(Mini());
    const std::shared_ptr<const Economy> now = tv::data::GetEconomy();
    CHECK_EQ(now->market.at, 36000.0);
    const fl::MovedMarket* const gold = now->market.Find(Beta(), Gold());
    CHECK(gold != nullptr && gold->byPilot < 0.0 && gold->byEvents == 0.0);
    const int alpha = Mini().universe.FindSystem("Aa01"), water = Mini().goods.FindGood("commodity_water");
    bool runs = false;
    for (const fl::MarketEvent& event : now->market.events)
        runs = runs || (event.Runs(now->market.at) && event.system == alpha && event.good == water && event.shortage);
    CHECK(runs);
    if (!runs)
        for (double at = 5.5 * 3600.0; at < 24.0 * 3600.0; at += 1800.0) {
            fl::EconomyPast then = tv::data::GetHistory()->past;
            then.now = at;
            for (const fl::MarketEvent& event : fl::WorkOutEconomy(Mini(), then, 1.0).events)
                if (event.Runs(at))
                    std::printf("    at %.1f h: %s in %s\n", at / 3600.0, Mini().goods.goods[static_cast<size_t>(event.good)].nickname.c_str(),
                                Mini().universe.systems[static_cast<size_t>(event.system)].nickname.c_str());
        }
}

// The history hands the model what it needs: the same trades as its own flights tell of.
TEST(economy_data_the_history_has_the_trades_in_it)
{
    const Settings settings(EconomyMode::Preview);
    ReadTheEvening({"log-1.fl", "log-2.fl", "log-3.fl", "log-now.fl"});
    const auto history = tv::data::GetHistory();
    CHECK_EQ(history->past.now, 14700.0);
    CHECK_EQ(history->past.seed, fl::CareerSeed("Trent", history->moments.front().savedAt));
    int bought = 0, sold = 0;
    for (const fl::MarketTrade& trade : history->past.trades) {
        CHECK_EQ(trade.good, Gold());
        (trade.units > 0 ? bought : sold) += trade.units;
        if (trade.units < 0)
            CHECK_EQ(trade.base, Beta());
    }
    CHECK_EQ(sold, -30);
    CHECK(bought == 30 || bought == 0);  // whether the saves say where it was bought is the history's to know
}

namespace {

// What goes on over the first two days of the career in the history that is there now.
std::string World()
{
    std::string text;
    fl::EconomyPast then = tv::data::GetHistory()->past;
    for (then.now = 0.0; then.now < 48.0 * 3600.0; then.now += 3600.0)
        for (const fl::MarketEvent& event : fl::WorkOutEconomy(Mini(), then, 1.0).events)
            text += std::to_string(event.system) + ":" + std::to_string(event.good) + "@" + std::to_string(static_cast<int>(event.begins)) + " ";
    return text;
}

std::string Trades()
{
    std::string text;
    for (const fl::MarketTrade& trade : tv::data::GetHistory()->past.trades)
        text += std::to_string(trade.units) + " of " + std::to_string(trade.good) + " at " + std::to_string(trade.base) + " after " + std::to_string(static_cast<int>(trade.at)) + "; ";
    return text;
}

}  // namespace

// The game writes over its saves, the oldest too: what goes on in the career's world stays what it was, and no trade is lost.
TEST(economy_data_a_save_that_is_written_over_changes_nothing_that_happened)
{
    const Settings settings(EconomyMode::On);
    ReadTheEvening({"log-1.fl", "log-2.fl", "log-3.fl", "log-now.fl", "log-loaded.fl", "log-market.fl"});
    const std::string world = World(), trades = Trades();
    const uint64_t seed = tv::data::GetHistory()->past.seed;
    CHECK(world.size() > 100);
    CHECK(trades.find("-30 of ") != trades.rfind("-30 of "));  // two loads of gold were sold

    // The oldest slot is taken for the newest save.
    RememberAnew(true);
    GameSaves("log-1.fl", "SP_00001.fl");
    GameSaves("log-2.fl", "SP_00002.fl");
    GameSaves("log-3.fl", "SP_00003.fl");
    GameSaves("log-now.fl", "SP_00004.fl");
    GameSaves("log-loaded.fl", "SP_00005.fl");
    tv::data::WorkOutHistory(Mini(), Saves());
    CHECK_EQ(tv::data::GetHistory()->past.seed, seed);
    CHECK_EQ(World(), world);
    GameSaves("log-market.fl", "SP_00001.fl");
    tv::data::WorkOutHistory(Mini(), Saves());
    CHECK_EQ(tv::data::GetHistory()->past.now, 36000.0);
    CHECK_EQ(tv::data::GetHistory()->past.seed, seed);
    CHECK_EQ(World(), world);
    CHECK_EQ(Trades(), trades);

    // Or there is never more than the one the game makes by itself.
    std::error_code ec;
    fs::remove_all(Saves(), ec);
    RememberAnew(true);
    for (const char* const save : {"log-1.fl", "log-2.fl", "log-3.fl", "log-now.fl", "log-loaded.fl", "log-market.fl"}) {
        GameSaves(save, "AutoSave.fl");
        tv::data::WorkOutHistory(Mini(), Saves());
        tv::data::WorkOutEconomy(Mini());
        CHECK_EQ(World(), world);
        CHECK(tv::data::PricesToSet() != nullptr);
    }
    CHECK_EQ(Trades(), trades);
    CHECK(tv::data::GetEconomy()->market.Find(Beta(), Gold()) != nullptr);  // what was sold between two of them
    fs::remove_all(Saves(), ec);
}

// With remember = off, or while the memory cannot be used, most of a career would be missing: then there is no living market. Nothing is
// made up, and nothing is set.
TEST(economy_data_without_the_memory_there_is_no_living_market)
{
    const auto nothing = [] {
        const auto economy = tv::data::GetEconomy();
        CHECK(economy != nullptr && economy->noMemory && !economy->haveSave && !economy->failed);
        CHECK(economy->market.markets.empty() && economy->market.events.empty());
        CHECK(tv::data::PricesToSet() == nullptr);
        return economy->whyNoMemory;
    };
    {
        const Settings off(EconomyMode::On, false);
        stand_ins::Logged().clear();
        ReadTheEvening({"log-1.fl", "log-2.fl", "log-3.fl", "log-market.fl"});
        tv::data::WorkOutEconomy(Mini());
        CHECK_EQ(nothing(), std::string());
        CHECK_EQ(CountLogged("data: economy: on, but there is no living market without the memory of the saves, and that is switched off (remember = off)"), 1);
        ReadTheEvening({});  // nor is a save looked for first
        tv::data::WorkOutEconomy(Mini());
        CHECK_EQ(nothing(), std::string());
    }
    // It is there, then another program has its file, and then it can be used again. What was to be set is taken back, and is there again.
    const Settings settings(EconomyMode::On);
    std::error_code ec;
    RememberAnew(true);
    for (const char* const save : {"log-1.fl", "log-2.fl", "log-3.fl", "log-market.fl"})
        GameSaves(save, save);
    const auto look = [] {
        tv::data::WorkOutHistory(Mini(), Saves());
        tv::data::WorkOutEconomy(Mini());
    };
    look();
    CHECK(tv::data::PricesToSet() != nullptr && !tv::data::GetEconomy()->noMemory);
    const size_t prices = tv::data::PricesToSet() != nullptr ? tv::data::PricesToSet()->prices.size() : 0;
    CHECK(prices >= 2);
    tv::data::RememberIn(Memory());  // the next start of the game
    const HANDLE holder = CreateFileW((Memory() / "computer.db").c_str(), GENERIC_READ, 0, nullptr, OPEN_EXISTING, 0, nullptr);
    CHECK(holder != INVALID_HANDLE_VALUE);
    look();
    CHECK(nothing().find("The ship's memory (computer.db) cannot be used just now.") == 0);
    CHECK_EQ(CountLogged("data: economy: on, but there is no living market without the memory of the saves, and that cannot be used"), 1);
    CloseHandle(holder);
    look();
    CHECK(tv::data::PricesToSet() != nullptr && tv::data::PricesToSet()->prices.size() == prices);
    fs::remove_all(Saves(), ec);
}

TEST(economy_data_off_works_nothing_out_and_says_so_once)
{
    ReadTheEvening({"log-1.fl", "log-2.fl", "log-now.fl"});
    const Settings settings(EconomyMode::Off);
    ReadTheEvening({"log-1.fl", "log-2.fl", "log-now.fl"});
    tv::data::WorkOutEconomy(Mini());
    ReadTheEvening({"log-1.fl", "log-2.fl", "log-now.fl", "log-later.fl"});
    tv::data::WorkOutEconomy(Mini());
    const auto economy = tv::data::GetEconomy();
    CHECK(economy != nullptr);
    CHECK(economy->mode == EconomyMode::Off && !economy->failed && !economy->haveSave);
    CHECK(economy->market.markets.empty() && economy->market.events.empty());
    CHECK(tv::data::PricesToSet() == nullptr);
}

TEST(economy_data_without_a_save_says_there_is_none)
{
    const Settings settings(EconomyMode::On);
    ReadTheEvening({});
    tv::data::WorkOutEconomy(Mini());
    const auto economy = tv::data::GetEconomy();
    CHECK(economy != nullptr && economy->mode == EconomyMode::On && !economy->haveSave && !economy->failed);
    CHECK(economy->market.markets.empty() && economy->market.events.empty());
    CHECK(tv::data::PricesToSet() == nullptr);
}

// What would set prices in the game finds them only with economy = on, by the numbers the game knows bases and goods by.
TEST(economy_data_prices_are_there_to_be_set_only_with_on)
{
    {
        const Settings settings(EconomyMode::Preview);
        ReadTheEvening({"log-1.fl", "log-2.fl", "log-now.fl"});
        tv::data::WorkOutEconomy(Mini());
        CHECK(!tv::data::GetEconomy()->market.markets.empty());
        CHECK(tv::data::PricesToSet() == nullptr);
    }
    const Settings settings(EconomyMode::On);
    ReadTheEvening({"log-1.fl", "log-2.fl", "log-3.fl", "log-now.fl"});
    tv::data::WorkOutEconomy(Mini());
    const auto economy = tv::data::GetEconomy();
    const auto prices = tv::data::PricesToSet();
    CHECK(prices != nullptr);
    if (prices == nullptr)
        return;
    CHECK_EQ(prices->version, economy->version);
    CHECK_EQ(prices->prices.size(), economy->market.markets.size());
    bool gold = false;
    for (const tv::data::PricesForTheGame::Price& price : prices->prices) {
        const fl::Base& base = Mini().universe.bases[static_cast<size_t>(price.base)];
        const fl::Good& good = Mini().goods.goods[static_cast<size_t>(price.good)];
        CHECK_EQ(price.baseId, fl::CreateId(base.nickname));
        CHECK_EQ(price.goodId, fl::CreateId(good.nickname));
        CHECK(price.price >= 1.0 && price.price == static_cast<double>(static_cast<long long>(price.price)));
        CHECK_EQ(price.filePrice, Mini().PriceAt(price.base, price.good));
        gold = gold || (price.base == Beta() && price.good == Gold());
    }
    CHECK(gold);  // the 30 sold there

    // Back to preview: there is nothing to set any more.
    tv::g_cfg.economy = EconomyMode::Preview;
    ReadTheEvening({"log-1.fl", "log-2.fl", "log-now.fl"});
    tv::data::WorkOutEconomy(Mini());
    CHECK(tv::data::PricesToSet() == nullptr);
}

TEST(economy_data_what_came_of_setting_them_is_handed_on)
{
    tv::data::PricesSet came;
    came.state = tv::data::PricesSet::State::Done;
    came.version = 12;
    came.set = 34;
    tv::data::TellPricesSet(came);
    const auto told = tv::data::GetPricesSet();
    CHECK(told != nullptr && told->state == tv::data::PricesSet::State::Done && told->version == 12 && told->set == 34 && told->stuck == 0);
    came.state = tv::data::PricesSet::State::Failed;
    came.stuck = 3;
    tv::data::TellPricesSet(came);
    CHECK(tv::data::GetPricesSet()->state == tv::data::PricesSet::State::Failed && tv::data::GetPricesSet()->stuck == 3);
    CHECK(told->state == tv::data::PricesSet::State::Done);  // whoever holds the old one still has it as it was
}

// After a fault in working it out the last one stays.
TEST(economy_data_one_that_is_there_stays_after_a_fault)
{
    const Settings settings(EconomyMode::Preview);
    ReadTheEvening({"log-1.fl", "log-2.fl", "log-now.fl"});
    tv::data::WorkOutEconomy(Mini());
    const auto before = tv::data::GetEconomy();
    tv::data::StandInForEconomy();
    CHECK(tv::data::GetEconomy() == before);
}

// --- the settings -------------------------------------------------------------------------------------------

namespace {

// The settings as they are after reading a TradeView.ini with those lines in it, beside this program as it is beside the DLL.
tv::Config Read(const std::string& lines)
{
    wchar_t file[MAX_PATH] = L"";
    GetModuleFileNameW(nullptr, file, MAX_PATH);
    wchar_t* const dot = wcsrchr(file, L'.');
    CHECK(dot != nullptr && wcslen(dot) == 4);
    wcscpy_s(dot, 5, L".ini");
    std::ofstream(file) << "[TradeView]\n" << lines;
    const tv::Config before = tv::g_cfg;
    tv::g_cfg = tv::Config();
    tv::LoadConfig(nullptr);
    DeleteFileW(file);
    const tv::Config read = tv::g_cfg;
    tv::g_cfg = before;
    return read;
}

}  // namespace

TEST(economy_settings_are_read_and_a_wrong_one_leaves_the_usual)
{
    const tv::Config usual = Read("");
    CHECK(usual.economy == EconomyMode::Preview);
    CHECK_EQ(usual.economyStrength, 1.0f);
    CHECK(Read("economy = off").economy == EconomyMode::Off);
    CHECK(Read("economy = On ; when it is ready").economy == EconomyMode::On);
    CHECK(Read("economy = preview").economy == EconomyMode::Preview);
    CHECK(Read("economy = maybe").economy == EconomyMode::Preview);
    CHECK_EQ(Read("economy_strength = 0.25").economyStrength, 0.25f);
    CHECK_EQ(Read("economy_strength = 2").economyStrength, 2.0f);
    for (const char* const text : {"0", "0.2", "2.1", "-1", "nan", "strong", ""})
        CHECK_EQ(Read(std::string("economy_strength = ") + text).economyStrength, 1.0f);
}
