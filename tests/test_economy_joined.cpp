// The living market with all its parts together: saves -> history -> model (src/plugin/data) -> writer (src/plugin/live)
// -> stand-ins for the game's common.dll and server.dll (tests/host/fake_game) -> what the writer tells -> the Market page
// (src/plugin/ui), with the levels of the ship's computer beside it. What each part does alone has tests of its own; here is only what
// no part can show by itself. That the prices follow the saves while the window is closed is the overlay test's
// (-Live economy), as the thread that reads the saves is not in this program.
#include "testing.h"

#include <windows.h>

#include <cmath>
#include <cstdio>
#include <filesystem>
#include <fstream>
#include <iterator>
#include <new>
#include <string>
#include <string_view>
#include <vector>

#include "fldata/flhash.h"
#include "fldata/format.h"
#include "fldata/modules.h"
#include "host/fake_game/fake_game.h"
#include "modules_install.h"
#include "page_window.h"
#include "plugin/config.h"
#include "plugin/data/economy.h"
#include "plugin/data/memory.h"
#include "plugin/data/prices_in_force.h"
#include "plugin/data/remember.h"
#include "plugin/live/economy_run.h"
#include "plugin/ui/tabs.h"

namespace {

namespace fs = std::filesystem;
using namespace pages;
using tv::EconomyMode;
using tv::data::PricesSet;

// The game as it runs, with every commodity of an install in its markets at the prices of the files; and the plugin beside it, as
// far as it is in this program, with a save folder and a memory of the saves of the test's own.
class Evening {
public:
    explicit Evening(const fl::Index& install, EconomyMode mode) : index(install), before_(tv::g_cfg)
    {
        std::error_code ignored;
        fs::remove_all(Memory(), ignored);
        fs::create_directories(Memory(), ignored);
        tv::data::RememberIn(Memory());
        tv::g_cfg.remember = true;
        tv::g_cfg.economy = mode;
        tv::g_cfg.economyStrength = 1.0f;
        tv::g_cfg.testEconomyFactor = 0.0f;
        stand_ins::SetData(&index, nullptr);
        stand_ins::Logged().clear();

        common_ = LoadLibraryA(TV_FAKE_GAME "/common.dll");
        server_ = LoadLibraryA(TV_FAKE_GAME "/server.dll");
        CHECK(common_ != nullptr && server_ != nullptr);
        market = reinterpret_cast<FakeMarketState_t>(GetProcAddress(common_, "FakeMarketState"))();
        find_ = reinterpret_cast<FakeMarketFind_t>(GetProcAddress(common_, "FakeMarketFind"));
        const auto add = reinterpret_cast<FakeMarketAdd_t>(GetProcAddress(common_, "FakeMarketAdd"));
        for (size_t base = 0; base < index.markets.bases.size(); ++base)
            for (const fl::MarketGood& line : index.markets.bases[base].goods)
                if (index.goods.goods[static_cast<size_t>(line.good)].category == fl::GoodCategory::Commodity)
                    add(BaseId(static_cast<int>(base)), GoodId(line.good), static_cast<float>(index.goods.goods[static_cast<size_t>(line.good)].price),
                        Own(static_cast<int>(base), line.good), line.stockMin, line.stockMax, line.sells ? 0 : 1, 0.0f, -1.0f);
        game = reinterpret_cast<FakeGameState_t>(GetProcAddress(server_, "FakeGameState"))();
        game->pilotThere = true;
        game->system = 11;
    }
    ~Evening()
    {
        FreeLibrary(server_);
        FreeLibrary(common_);
        tv::g_cfg.economy = EconomyMode::On;
        Frames([] { return false; }, 400);  // the writer sees that the game is gone, and forgets it
        tv::live::EconomyAsAtTheStart();
        tv::g_cfg = before_;
        stand_ins::SetData(nullptr, nullptr);
        tv::data::RememberIn(fs::path());
        std::error_code ignored;
        fs::remove_all(Folder(), ignored);
        fs::remove_all(Memory(), ignored);
    }
    Evening(const Evening&) = delete;
    Evening& operator=(const Evening&) = delete;

    // The save folder holds those, and the plugin has read it. "log-3.fl+600" is that save made so many minutes later. The first of an
    // evening is what the pilot has loaded, and then the game being played has saved once itself.
    void Save(const std::vector<std::string>& files)
    {
        Folders(files);
        if (!played_ && tv::g_cfg.economy == EconomyMode::On)
            CHECK(Until(PricesSet::State::NotSaved));
        if (!played_)
            Folders(files);
        played_ = true;
    }
    // Only that: whoever plays has not saved it.
    void Folders(const std::vector<std::string>& files)
    {
        std::error_code ignored;
        fs::remove_all(Folder(), ignored);
        fs::create_directories(Folder(), ignored);
        for (const std::string& file : files) {
            const size_t plus = file.find('+');
            const std::string name = file.substr(0, plus);
            if (plus == std::string::npos)
                CHECK(fs::copy_file(FixtureSaves() / name, Folder() / fs::path(name).filename(), fs::copy_options::overwrite_existing, ignored));
            else
                MadeLater(FixtureSaves() / name, Folder() / "AutoSave.fl", std::stoi(file.substr(plus + 1)));
        }
        tv::data::WorkOutHistory(index, Folder());
        tv::data::WorkOutEconomy(index);
    }

    // Frames of the game, until that is so or the time is up.
    template <class Condition>
    static bool Frames(const Condition& done, int ms)
    {
        const ULONGLONG started = GetTickCount64();
        while (!done()) {
            if (GetTickCount64() - started > static_cast<ULONGLONG>(ms))
                return false;
            tv::live::EconomyFrame(false);
            Sleep(1);
        }
        return true;
    }
    bool UntilSet() const
    {
        return Frames([] {
            const auto came = tv::data::GetPricesSet();
            return came != nullptr && came->state == PricesSet::State::Done && came->version == tv::data::GetEconomy()->version;
        }, 5000);
    }
    static bool Until(PricesSet::State state)
    {
        return Frames([state] { return tv::data::GetPricesSet() != nullptr && tv::data::GetPricesSet()->state == state; }, 5000);
    }

    // Whether the game charges what the model says, everywhere: its price where one has moved, and the files' where none has. How many
    // prices are not the files'.
    int ChargesTheModelsPrices() const
    {
        int moved = 0;
        const fl::EconomyNow& model = tv::data::GetEconomy()->market;
        for (size_t base = 0; base < index.markets.bases.size(); ++base)
            for (const fl::MarketGood& line : index.markets.bases[base].goods) {
                if (index.goods.goods[static_cast<size_t>(line.good)].category != fl::GoodCategory::Commodity)
                    continue;
                const fl::MovedMarket* const one = model.Find(static_cast<int>(base), line.good);
                const float own = Own(static_cast<int>(base), line.good), price = Price(static_cast<int>(base), line.good);
                CHECK_EQ(price, one != nullptr ? static_cast<float>(one->price) : own);
                moved += price != own;
            }
        return moved;
    }
    float Price(int base, int good) const { return find_(BaseId(base), GoodId(good))->price; }
    float Price(const char* base, const char* good) const { return Price(index.universe.FindBase(base), index.goods.FindGood(good)); }
    // What the game makes of its files, worked out here once more: the product of two floats, less what is behind the point.
    float Own(int base, int good) const
    {
        const double price = static_cast<float>(index.goods.goods[static_cast<size_t>(good)].price), times = static_cast<float>(index.Offer(base, good)->multiplier);
        return static_cast<float>(std::floor(price * times));
    }

    // The Market tab as the window shows it now: the page, or what stands in its place while no computer aboard has it.
    std::string Tab(const fl::Modules* modules = nullptr)
    {
        const std::shared_ptr<const tv::data::Economy> economy = tv::data::GetEconomy();
        const std::shared_ptr<const PricesSet> came = tv::data::GetPricesSet();
        const auto page = [](const ui::Frame& frame) {
            if (ui::Locked(frame, ui::kTabMarket))
                ui::DrawLockedPage(frame, ui::kTabMarket);
            else
                ui::EntryOf(ui::kTabMarket)->draw(frame);
        };
        Window window(page, 1140.0f, 660.0f);
        window.frame.index = &index;
        window.frame.economy = economy.get();
        window.frame.pricesSet = came.get();
        window.frame.modules = modules;
        return Flat(window.Draw());
    }

    void SetMultiPlayer(bool on) const { reinterpret_cast<void(__cdecl*)(bool)>(GetProcAddress(common_, "?SetMultiPlayer@@YAX_N@Z"))(on); }

    // The writer takes the prices of a test, and finds nothing where the game's data should be.
    void FaultInOurOwnCode()
    {
        tv::g_cfg.testEconomyFactor = 1.25f;
        stand_ins::SetData(reinterpret_cast<const fl::Index*>(16), nullptr);
        tv::live::EconomyFrame(false);
        stand_ins::SetData(&index, nullptr);
        tv::g_cfg.testEconomyFactor = 0.0f;
    }

    // Another page, with what the window hands it now: as overlay.cpp fills the frame, for a pilot who has been everywhere.
    std::string Page(ui::Tab tab, const char* base = nullptr, const char* good = nullptr)
    {
        const std::shared_ptr<const tv::data::PricesInForce> now = tv::data::GetPricesInForce();
        Window window(ui::EntryOf(tab)->draw, 1140.0f, 660.0f);
        window.frame.index = &index;
        window.frame.patrols = &MiniPatrols();
        window.frame.asked = now != nullptr && !now->asked.Empty() ? &now->asked : nullptr;
        window.frame.askedVersion = now != nullptr ? now->version : 0;
        window.Draw();
        window.frame.shared->showBase = base != nullptr ? index.universe.FindBase(base) : -1;
        window.frame.shared->showGood = good != nullptr ? index.goods.FindGood(good) : -1;
        return Flat(window.Draw());
    }
    // Whether every price the pages name is the one the game charges: those of all routes there are, of a base and of a good.
    void PagesSayWhatTheGameCharges()
    {
        const auto priced = [this](const std::string& base, const std::string& good) {
            for (size_t b = 0; b < index.baseNames.size(); ++b)
                for (size_t g = 0; g < index.goodNames.size(); ++g)
                    if (index.baseNames[b] == base && index.goodNames[g] == good && index.Offer(static_cast<int>(b), static_cast<int>(g)) != nullptr)
                        return fl::FormatNumber(Price(static_cast<int>(b), static_cast<int>(g)));
            return std::string("(not traded)");
        };
        Page(ui::kTabRoutes);
        int listed = 0;
        for (int row = 1; row <= 6; ++row) {
            std::vector<std::string> cells;
            std::string line = Said("ui: route listed " + std::to_string(row) + " | ") + " | ";
            for (size_t at = line.find(" | "); at != std::string::npos; at = line.find(" | ")) {
                cells.push_back(line.substr(0, at));
                line.erase(0, at + 3);
            }
            if (cells.size() < 5)
                continue;
            ++listed;
            CHECK_EQ(cells[2], priced(cells[1], cells[0]));
            CHECK_EQ(cells[4], priced(cells[3], cells[0]));
        }
        CHECK(listed >= 4);
        const std::string gold = fl::FormatNumber(Price(kBetaStation, kItsGold));
        const std::string station = Page(ui::kTabStations, kBetaStation), item = Page(ui::kTabItems, nullptr, kItsGold);
        CHECK(Has(station, " " + gold + " ") || Has(station, " " + gold));
        CHECK(Has(item, " " + gold));
        if (gold != "150")
            CHECK(!Has(station, " 150") && !Has(item, " 150"));
    }
    static constexpr char kBetaStation[] = "Bb01_01_Base", kItsGold[] = "commodity_gold";

    const fl::Index& index;
    FakeMarket* market = nullptr;
    FakeGame* game = nullptr;

private:
    unsigned BaseId(int base) const { return fl::CreateId(index.universe.bases[static_cast<size_t>(base)].nickname); }
    unsigned GoodId(int good) const { return fl::CreateId(index.goods.goods[static_cast<size_t>(good)].nickname); }
    static fs::path Own(const char* name)
    {
        wchar_t program[MAX_PATH] = L"";
        GetModuleFileNameW(nullptr, program, MAX_PATH);
        return fs::path(program).parent_path() / name;
    }
    static fs::path Folder() { return Own("economy-joined-saves"); }
    static fs::path Memory() { return Own("economy-joined-memory"); }
    static void MadeLater(const fs::path& from, const fs::path& to, int minutes)
    {
        std::ifstream in(from, std::ios::binary);
        std::string text((std::istreambuf_iterator<char>(in)), std::istreambuf_iterator<char>());
        const size_t at = text.find("tstamp = ");
        unsigned long high = 0, low = 0;
        CHECK(at != std::string::npos && std::sscanf(text.c_str() + at, "tstamp = %lu,%lu", &high, &low) == 2);
        const unsigned long long stamp = (static_cast<unsigned long long>(high) << 32 | low) + minutes * 600000000ull;
        text.replace(at, text.find('\r', at) - at, "tstamp = " + std::to_string(stamp >> 32) + "," + std::to_string(stamp & 0xFFFFFFFFull));
        std::ofstream(to, std::ios::binary) << text;
    }

    tv::Config before_;
    bool played_ = false;
    HMODULE common_ = nullptr, server_ = nullptr;
    FakeMarketFind_t find_ = nullptr;
};

const char kBeta[] = "Bb01_01_Base", kAlpha[] = "Aa01_01_Base", kGold[] = "commodity_gold", kWater[] = "commodity_water";
const std::vector<std::string> kSoldAMomentAgo = {"log-1.fl", "log-2.fl", "log-3.fl", "log-market.fl"};  // see check_market.h

// What the pilot of a save has aboard, in that install, with modules = auto or all.
fl::Modules Aboard(const fl::Index& index, const char* save, bool all)
{
    fl::Pilot raw;
    std::string error, text;
    CHECK(fl::LoadPilot(FixtureSaves() / save, &raw, &error, &text));
    const std::vector<uint32_t> aboard = fl::ItemsAboard(text);
    return fl::FindModules(index, &aboard, all);
}

}  // namespace

TEST(economy_joined_the_prices_made_of_the_saves_are_in_the_game_and_the_page_says_so)
{
    Evening evening(Mini(), EconomyMode::On);
    evening.Save(kSoldAMomentAgo);
    CHECK(evening.UntilSet());
    const int moved = evening.ChargesTheModelsPrices();
    CHECK(moved >= 2);  // gold at Beta Station, and water where it is short
    CHECK(evening.Price(kBeta, kGold) < 150.0f && evening.Price(kAlpha, kWater) > 40.0f);
    CHECK_EQ(evening.market->goodsAdded, 0);
    CHECK_EQ(tv::data::GetPricesSet()->set, moved);
    CHECK_EQ(tv::data::GetPricesSet()->leftAlone, 0);

    const std::string page = evening.Tab();
    CHECK(Has(page, "The game charges these prices: " + std::to_string(moved) + " prices set. They are worked out by TradeView."));
    char gold[64];
    std::snprintf(gold, sizeof(gold), "%%, %.0f instead of 150, ", evening.Price(kBeta, kGold));
    CHECK(Has(Said("ui: market: moved: Gold at Beta Station, Beta: "), gold));  // the page and the trader say the same number
}

// Water at Planet Alpha is 40.8 in the files, so the trader asks 40. Once it is moved, one number goes all the way: what the model
// makes, what the writer is handed, what the game says when it is asked, and what the page shows. No two may be a credit apart. At
// several strengths, so that the price also ends in more than a half, where cutting and rounding part.
TEST(economy_joined_one_whole_number_from_the_model_to_the_trader)
{
    const int base = Mini().universe.FindBase(kAlpha), good = Mini().goods.FindGood(kWater);
    CHECK_NEAR(Mini().goods.goods[static_cast<size_t>(good)].price * Mini().Offer(base, good)->multiplier, 40.8, 1e-9);
    int aboveAHalf = 0;
    for (const float strength : {0.55f, 0.75f, 0.85f, 0.95f, 1.0f}) {
        Evening evening(Mini(), EconomyMode::On);
        tv::g_cfg.economyStrength = strength;  // put back with the rest of the settings
        CHECK_EQ(evening.Price(base, good), 40.0f);
        evening.Save(kSoldAMomentAgo);
        const fl::MovedMarket* const moved = tv::data::GetEconomy()->market.Find(base, good);
        CHECK(moved != nullptr);
        if (moved == nullptr)
            return;
        const double exact = 40.0 * moved->factor;
        aboveAHalf += exact - std::floor(exact) > 0.5;
        CHECK_EQ(moved->filePrice, 40.0);
        CHECK_EQ(moved->price, std::floor(exact));
        CHECK(moved->price > 40.0);

        const std::shared_ptr<const tv::data::PricesForTheGame> list = tv::data::PricesToSet();
        const auto handed = std::find_if(list->prices.begin(), list->prices.end(), [&](const auto& one) { return one.base == base && one.good == good; });
        CHECK(handed != list->prices.end() && handed->price == moved->price && handed->filePrice == 40.0);
        CHECK(evening.UntilSet());
        CHECK_EQ(static_cast<double>(evening.Price(base, good)), moved->price);

        evening.Tab();
        CHECK(Has(Said("ui: market: runs: Shortage of Water in Alpha"), "Planet Alpha pays " + std::to_string(static_cast<int>(moved->price)) + " instead of 40"));
    }
    CHECK(aboveAHalf >= 2);
}

// The pilot loads the save from before the sale and flies on: the save the game then makes is the newest, and goes on from there.
TEST(economy_joined_a_save_from_an_earlier_moment_has_the_prices_of_that_moment)
{
    Evening evening(Mini(), EconomyMode::On);
    evening.Save(kSoldAMomentAgo);
    CHECK(evening.UntilSet());
    const float cheaper = evening.Price(kBeta, kGold);
    CHECK(cheaper < 150.0f);

    // Docked meanwhile: this trader has the old prices, so nothing is changed there, and the page says why. Everybody else has the new ones.
    evening.game->base = fl::CreateId(kBeta);
    std::vector<std::string> gone = kSoldAMomentAgo;
    gone.push_back("log-3.fl+600");
    evening.Save(gone);
    CHECK_EQ(tv::data::GetHistory()->past.now, 12600.0);
    CHECK_EQ(tv::data::GetHistory()->offLine.size(), size_t(1));
    CHECK(evening.Until(PricesSet::State::Docked));
    CHECK_EQ(evening.Price(kBeta, kGold), cheaper);
    CHECK_EQ(evening.Price(kAlpha, kWater), 40.0f);
    CHECK_EQ(tv::data::GetPricesSet()->later, 1);
    CHECK(Has(evening.Tab(), "You are docked, and a trader keeps the prices of the moment you arrived. Here 1 price is set once you have taken off; everywhere else the "
                             "game charges these prices already."));

    evening.game->base = 0;
    CHECK(evening.UntilSet());
    CHECK_EQ(evening.Price(kBeta, kGold), 150.0f);
    CHECK_EQ(tv::data::GetPricesSet()->set, evening.ChargesTheModelsPrices());

    // And forward again: the later save is loaded after all, and the game saves as the ship leaves.
    evening.Save({"log-market.fl+700"});
    CHECK(evening.UntilSet());
    CHECK_EQ(evening.Price(kBeta, kGold), cheaper);
    evening.ChargesTheModelsPrices();
}

// What the other pages reckon with is what the traders of the running game ask at that moment, whatever the model has worked out:
// from a game that is loaded at a base to one that is left.
TEST(economy_joined_every_page_goes_by_what_the_game_charges)
{
    Evening evening(Mini(), EconomyMode::On);
    evening.game->base = fl::CreateId(kBeta);
    evening.Folders(kSoldAMomentAgo);
    CHECK(evening.Until(PricesSet::State::NotSaved));
    CHECK(tv::data::PricesToSet() != nullptr && !tv::data::PricesToSet()->prices.empty());  // there is a list, and none of it is in the game
    CHECK_EQ(evening.Price(kBeta, kGold), 150.0f);
    evening.PagesSayWhatTheGameCharges();
    CHECK(!Has(evening.Page(ui::kTabRoutes), "Some prices have moved"));

    // Saved there, by the pilot's own hand: this trader goes on with what he has, and Planet Alpha pays more for water from now on.
    evening.Save(kSoldAMomentAgo);
    CHECK(evening.Until(PricesSet::State::Docked));
    CHECK_EQ(evening.Price(kBeta, kGold), 150.0f);
    CHECK(evening.Price(kAlpha, kWater) > 40.0f);
    evening.PagesSayWhatTheGameCharges();
    CHECK(Has(evening.Page(ui::kTabStations, kAlpha), " " + fl::FormatNumber(evening.Price(kAlpha, kWater))));

    evening.game->base = 0;
    CHECK(evening.UntilSet());
    const float cheaper = evening.Price(kBeta, kGold);
    CHECK(cheaper < 150.0f);
    evening.PagesSayWhatTheGameCharges();
    for (const ui::Tab tab : {ui::kTabRoutes, ui::kTabBlackMarket})
        CHECK(Has(evening.Page(tab), "Some prices have moved"));

    // Docked, with a newer save that has the gold at its usual price again: the trader does not ask that yet, and no page says so.
    evening.game->base = fl::CreateId(kBeta);
    std::vector<std::string> gone = kSoldAMomentAgo;
    gone.push_back("log-3.fl+600");
    evening.Save(gone);
    CHECK(evening.Until(PricesSet::State::Docked));
    CHECK(tv::data::GetEconomy()->market.Find(Mini().universe.FindBase(kBeta), Mini().goods.FindGood(kGold)) == nullptr);
    CHECK_EQ(evening.Price(kBeta, kGold), cheaper);
    CHECK_EQ(evening.Price(kAlpha, kWater), 40.0f);
    evening.PagesSayWhatTheGameCharges();
    evening.game->base = 0;
    CHECK(evening.UntilSet());
    CHECK_EQ(evening.Price(kBeta, kGold), 150.0f);
    evening.PagesSayWhatTheGameCharges();

    evening.Save({"log-market.fl+700"});
    CHECK(evening.UntilSet());
    CHECK(tv::data::GetPricesInForce() != nullptr && !tv::data::GetPricesInForce()->asked.Empty());
    evening.game->pilotThere = false;
    CHECK(evening.Until(PricesSet::State::NoPilot));
    CHECK(tv::data::GetPricesInForce()->asked.Empty());
    evening.PagesSayWhatTheGameCharges();
}

// The living market ends while the pilot is docked, by a fault of our own or because the memory is gone. That trader keeps what he has
// until the pilot leaves, and so do the pages. Everywhere else they are back at the files with the game.
TEST(economy_joined_when_it_ends_the_pages_keep_to_the_docked_pilots_trader)
{
    for (const bool fault : {true, false}) {
        Evening evening(Mini(), EconomyMode::On);
        evening.Save(kSoldAMomentAgo);
        CHECK(evening.UntilSet());
        const float cheaper = evening.Price(kBeta, kGold);
        CHECK(cheaper < 150.0f && evening.Price(kAlpha, kWater) > 40.0f);
        evening.game->base = fl::CreateId(kBeta);
        evening.Frames([] { return false; }, 100);
        if (fault) {
            evening.FaultInOurOwnCode();
        } else {
            tv::data::RememberIn(fs::path());
            tv::g_cfg.remember = false;
            evening.Save(kSoldAMomentAgo);
        }
        evening.Frames([] { return false; }, 100);
        CHECK(tv::data::GetPricesSet()->state == (fault ? PricesSet::State::Failed : PricesSet::State::Waiting));
        CHECK_EQ(evening.Price(kBeta, kGold), cheaper);
        CHECK_EQ(evening.Price(kAlpha, kWater), 40.0f);
        CHECK_EQ(tv::data::GetPricesInForce()->asked.Count(), size_t(1));
        evening.PagesSayWhatTheGameCharges();
        evening.game->base = 0;
        evening.Frames([] { return false; }, 100);
        CHECK_EQ(evening.Price(kBeta, kGold), 150.0f);
        CHECK(tv::data::GetPricesInForce()->asked.Empty());
        evening.PagesSayWhatTheGameCharges();
    }
}

// Where the look-up for the pages is itself what goes wrong, that keeps no price from its way home, and the pages go by the files.
TEST(economy_joined_a_fault_while_the_pages_are_told_holds_no_price_back)
{
    Evening evening(Mini(), EconomyMode::On);
    evening.Save(kSoldAMomentAgo);
    CHECK(evening.UntilSet());
    evening.game->base = fl::CreateId(kBeta);
    evening.Frames([] { return false; }, 100);
    evening.FaultInOurOwnCode();
    stand_ins::SetData(reinterpret_cast<const fl::Index*>(16), nullptr);
    evening.Frames([] { return false; }, 200);
    CHECK_EQ(evening.Price(kAlpha, kWater), 40.0f);
    CHECK_EQ(tv::data::GetPricesSet()->set, 1);
    evening.game->base = 0;
    evening.Frames([] { return false; }, 100);
    stand_ins::SetData(&evening.index, nullptr);
    CHECK_EQ(evening.Price(kBeta, kGold), 150.0f);
    CHECK_EQ(tv::data::GetPricesSet()->set + tv::data::GetPricesSet()->stuck, 0);
    CHECK(tv::data::GetPricesInForce() == nullptr);
    int said = 0;
    for (const std::string& line : stand_ins::Logged())
        said += Has(line, "while looking up the prices for the pages");
    CHECK_EQ(said, 1);
}

// With `preview` the page Market shows the living prices, and every other page what the game charges: its own.
TEST(economy_joined_with_preview_the_other_pages_keep_to_the_files)
{
    Evening evening(Mini(), EconomyMode::Preview);
    evening.Save(kSoldAMomentAgo);
    evening.Frames([] { return false; }, 300);
    CHECK(!tv::data::GetEconomy()->market.markets.empty());
    CHECK(tv::data::GetPricesInForce() == nullptr || tv::data::GetPricesInForce()->asked.Empty());
    evening.PagesSayWhatTheGameCharges();
    CHECK(!Has(evening.Page(ui::kTabRoutes), "Some prices have moved"));
}

// The writer waits for another version to know that the game has saved. So every save gives the list one, also when nothing in it is different.
TEST(economy_joined_every_save_gives_the_list_a_new_version)
{
    Evening evening(Mini(), EconomyMode::On);
    evening.Save(kSoldAMomentAgo);
    std::shared_ptr<const tv::data::PricesForTheGame> before = tv::data::PricesToSet();
    CHECK(before != nullptr && !before->prices.empty());
    tv::data::WorkOutEconomy(Mini());  // no other save: the list that is there stays
    CHECK(tv::data::PricesToSet() == before);
    for (const char* const save : {"log-market.fl+1", "log-market.fl+2", "log-market.fl+60"}) {
        evening.Save({save});
        const std::shared_ptr<const tv::data::PricesForTheGame> now = tv::data::PricesToSet();
        CHECK(now != nullptr && now->version > before->version && now->version == tv::data::GetEconomy()->version);
        CHECK(now->prices.size() == before->prices.size() &&
              std::equal(now->prices.begin(), now->prices.end(), before->prices.begin(), [](const auto& a, const auto& b) { return a.baseId == b.baseId && a.goodId == b.goodId && a.price == b.price; }));
        CHECK(evening.UntilSet());  // and the writer says so of that very version
        before = now;
    }
}

// What the saves cannot tell, the game is not told: without the memory its prices are its own again, and the page says why.
TEST(economy_joined_without_the_memory_every_price_is_the_games_own)
{
    Evening evening(Mini(), EconomyMode::On);
    evening.Save(kSoldAMomentAgo);
    CHECK(evening.UntilSet());
    CHECK(evening.ChargesTheModelsPrices() >= 2);
    tv::data::RememberIn(fs::path());  // as with remember = off
    tv::g_cfg.remember = false;
    evening.Save(kSoldAMomentAgo);
    const std::string page = evening.Tab();
    CHECK(Has(page, "The living market needs the ship's memory, and that is switched off (remember = off in TradeView.ini). The prices that were set in the game are put back, "
                    "those of a base you are docked at once you have taken off."));
    CHECK(!Has(page, "Gold"));
    CHECK(evening.Until(PricesSet::State::Waiting));
    CHECK_EQ(evening.ChargesTheModelsPrices(), 0);
    CHECK_EQ(evening.Price(kBeta, kGold), 150.0f);
    CHECK(Has(evening.Tab(), "The game charges its own prices."));
}

TEST(economy_joined_preview_and_off_set_nothing)
{
    for (const EconomyMode mode : {EconomyMode::Preview, EconomyMode::Off}) {
        Evening evening(Mini(), mode);
        evening.Save(kSoldAMomentAgo);
        evening.Frames([] { return false; }, 600);
        CHECK_EQ(evening.market->calls + evening.market->singlePlayerCalls + evening.market->setCalls + evening.game->calls, 0);
        CHECK_EQ(evening.Price(kBeta, kGold), 150.0f);
        CHECK(Has(evening.Tab(), mode == EconomyMode::Off ? "switched off (economy = off in TradeView.ini)" : "The game still charges its own prices."));
    }
}

// The pack is in the game and the level that has Market is not aboard: the page is off, and the economy goes on all the same.
// What a trader asks must not hang on whether the pilot's computer can show it.
TEST(economy_joined_a_locked_page_stops_no_price)
{
    const fl::Index& index = modules_install::All();
    const fl::Modules modules = Aboard(index, "modules/1-recorder-fitted.fl", false), all = Aboard(index, "modules/1-recorder-fitted.fl", true);
    CHECK(modules.Locked(fl::Module::Market) && !all.Locked(fl::Module::Market));

    Evening evening(index, EconomyMode::On);
    evening.Save(kSoldAMomentAgo);
    CHECK(evening.UntilSet());
    CHECK(evening.ChargesTheModelsPrices() >= 2);
    const std::string locked = evening.Tab(&modules);
    CHECK(Has(locked, "You have Mk1; the Market page needs Mk6, fitted or in the hold."));
    CHECK(!Has(locked, "The game charges these prices"));
    CHECK(Has(evening.Tab(&all), "The game charges these prices: "));  // modules = all, or bought
}

// The two settings are apart: every page is there without a computer aboard, and this one says that there is no living market.
TEST(economy_joined_all_modules_and_no_economy)
{
    const fl::Index& index = modules_install::All();
    const fl::Modules all = Aboard(index, "modules/1-recorder-fitted.fl", true);
    Evening evening(index, EconomyMode::Off);
    evening.Save(kSoldAMomentAgo);
    evening.Frames([] { return false; }, 300);
    const std::string page = evening.Tab(&all);
    CHECK(Has(page, "switched off (economy = off in TradeView.ini)"));
    CHECK(!Has(page, "module") && !Has(page, "Mk"));
    CHECK_EQ(evening.market->setCalls, 0);
    CHECK_EQ(evening.Price(kBeta, kGold), 150.0f);
}

// The pack adds goods to the bases, and the pilot buys one and sells it again. The living market is of commodities: no computer's price
// moves, by trading or by what goes on, and what the others cost is what it is without the pack.
TEST(economy_joined_the_packs_modules_have_a_fixed_price)
{
    const fl::Index& index = modules_install::All();
    const std::vector<std::string> trade = {"modules/1-recorder-fitted.fl", "modules/2-nav-in-the-hold.fl", "modules/3-nav-sold-again.fl"};
    std::vector<std::pair<std::string, double>> with, without;
    {
        Evening evening(index, EconomyMode::On);
        evening.Save(trade);
        CHECK_EQ(tv::data::GetHistory()->line.size(), size_t(3));
        CHECK(evening.UntilSet());
        CHECK_EQ(tv::data::GetPricesSet()->leftAlone, 0);  // nothing was asked for that the game's market does not know
        evening.ChargesTheModelsPrices();
        for (const fl::MovedMarket& one : tv::data::GetEconomy()->market.markets) {
            const fl::Good& good = index.goods.goods[static_cast<size_t>(one.good)];
            CHECK(good.category == fl::GoodCategory::Commodity);
            CHECK(!Has(good.nickname, "tv_computer"));
            with.push_back({index.universe.bases[static_cast<size_t>(one.base)].nickname + " " + good.nickname, one.price});
        }
    }
    Evening evening(Mini(), EconomyMode::Preview);
    evening.Save(trade);
    for (const fl::MovedMarket& one : tv::data::GetEconomy()->market.markets)
        without.push_back({Mini().universe.bases[static_cast<size_t>(one.base)].nickname + " " + Mini().goods.goods[static_cast<size_t>(one.good)].nickname, one.price});
    std::sort(with.begin(), with.end());
    std::sort(without.begin(), without.end());
    CHECK(!with.empty());
    CHECK(with == without);
}

// Out of the game, and in the next one: everything is put back, and the page says that none of it is set.
TEST(economy_joined_the_page_follows_the_game)
{
    Evening evening(Mini(), EconomyMode::On);
    evening.Save(kSoldAMomentAgo);
    CHECK(evening.UntilSet());
    evening.game->pilotThere = false;
    CHECK(evening.Until(PricesSet::State::NoPilot));
    CHECK_EQ(evening.Price(kBeta, kGold), 150.0f);
    CHECK_EQ(tv::data::GetPricesSet()->set, 0);
    CHECK(Has(evening.Tab(), "No game is being played. One that you load charges its own prices until it has saved again; then these are set in it."));

    // Loaded again, at the base where the gold was sold: what is in the files, until the game has saved.
    evening.game->base = fl::CreateId(kBeta);
    evening.game->pilotThere = true;
    CHECK(evening.Until(PricesSet::State::NotSaved));
    CHECK_EQ(evening.Price(kBeta, kGold), 150.0f);
    CHECK_EQ(tv::data::GetPricesSet()->set, 0);
    const std::string loaded = evening.Tab();
    const char* const notSaved = "The game you loaded charges its own prices until TradeView has seen it save. It saves by itself when you leave a base and when you "
                                 "arrive in another system, and a few seconds later these prices are set. A save in the first ten seconds may not count; then the next one does.";
    CHECK(Has(loaded, notSaved));
    CHECK(!Has(loaded, "The game charges these prices"));
    // That it saved as it was left does not count: the list of that save is here only now.
    evening.Save(kSoldAMomentAgo);
    evening.Frames([] { return false; }, 600);
    CHECK(Has(evening.Tab(), notSaved));  // nor would one the loaded game has made by now: the page says what holds for both
    CHECK_EQ(evening.Price(kBeta, kGold), 150.0f);
    CHECK_EQ(evening.Price(kAlpha, kWater), 40.0f);
    CHECK(tv::data::GetPricesSet()->state == PricesSet::State::NotSaved);
}

TEST(economy_joined_the_page_in_a_game_with_other_players)
{
    Evening evening(Mini(), EconomyMode::On);
    evening.Save(kSoldAMomentAgo);
    CHECK(evening.UntilSet());
    CHECK(evening.Price(kBeta, kGold) < 150.0f);
    evening.SetMultiPlayer(true);
    CHECK(evening.Until(PricesSet::State::Multiplayer));
    CHECK_EQ(evening.Price(kBeta, kGold), 150.0f);
    CHECK(Has(evening.Tab(), "This is not a single-player game, and nothing is set in it. The game still charges its own prices."));
}

// A fault in the plugin's own code: none of it is run again, and all the same the game gets its prices back. `test_economy_factor` with
// nothing behind the pointer to the game's data is such a fault.
TEST(economy_joined_after_a_fault_of_its_own_the_games_prices_come_back)
{
    Evening evening(Mini(), EconomyMode::On);
    evening.Save(kSoldAMomentAgo);
    CHECK(evening.UntilSet());
    CHECK(evening.Price(kBeta, kGold) < 150.0f && evening.Price(kAlpha, kWater) > 40.0f);
    evening.FaultInOurOwnCode();
    CHECK(Has(Said("economy: switched off for this session: "), "fault 0xC0000005 in the plugin's own code"));
    evening.Frames([] { return false; }, 200);
    CHECK_EQ(evening.Price(kBeta, kGold), 150.0f);
    CHECK_EQ(evening.Price(kAlpha, kWater), 40.0f);
    CHECK(tv::data::GetPricesSet()->state == PricesSet::State::Failed);
    CHECK_EQ(tv::data::GetPricesSet()->set, 0);
    CHECK_EQ(tv::data::GetPricesSet()->stuck, 0);
}

// The same with the pilot docked: that trader's prices come last, and the page says so. In a game with other players, and when the pilot
// leaves, nothing waits.
TEST(economy_joined_after_a_fault_of_its_own_the_docked_pilots_trader_comes_last)
{
    enum { TakesOff, LeavesTheGame, PlaysWithOthers };
    for (const int then : {TakesOff, LeavesTheGame, PlaysWithOthers}) {
        Evening evening(Mini(), EconomyMode::On);
        evening.Save(kSoldAMomentAgo);
        CHECK(evening.UntilSet());
        const float cheaper = evening.Price(kBeta, kGold);
        evening.game->base = fl::CreateId(kBeta);
        evening.Frames([] { return false; }, 100);
        evening.FaultInOurOwnCode();
        evening.Frames([] { return false; }, 100);
        CHECK_EQ(evening.Price(kAlpha, kWater), 40.0f);
        CHECK_EQ(evening.Price(kBeta, kGold), cheaper);
        CHECK_EQ(tv::data::GetPricesSet()->set, 1);
        const std::string docked = evening.Tab();
        CHECK(Has(docked, "1 price is still to be put back: those of a base you are docked at once you have taken off"));
        CHECK(!Has(docked, "The game still charges its own prices."));

        if (then == TakesOff)
            evening.game->base = 0;
        else if (then == LeavesTheGame)
            evening.game->pilotThere = false;
        else
            evening.SetMultiPlayer(true);
        tv::live::EconomyFrame(false);
        CHECK_EQ(evening.Price(kBeta, kGold), 150.0f);
        CHECK_EQ(tv::data::GetPricesSet()->set, 0);
        CHECK(Has(evening.Tab(), "The game still charges its own prices."));
    }
}

// Where even that does not get through, the page says how many are left, and there is one more try before anybody else is in the game.
TEST(economy_joined_what_the_way_back_cannot_put_back_is_said_and_tried_again)
{
    Evening evening(Mini(), EconomyMode::On);
    evening.Save(kSoldAMomentAgo);
    CHECK(evening.UntilSet());
    const int moved = evening.ChargesTheModelsPrices();
    strcpy_s(evening.market->faultIn, "set_market_good");
    evening.FaultInOurOwnCode();
    evening.Frames([] { return false; }, 100);
    CHECK_EQ(tv::data::GetPricesSet()->stuck, moved);
    CHECK_EQ(tv::data::GetPricesSet()->set, 0);
    CHECK(Has(evening.Tab(), std::to_string(moved) + " prices could not be put back"));
    CHECK(Has(evening.Tab(), "Close the game before you play online"));
    evening.market->faultIn[0] = '\0';
    evening.SetMultiPlayer(true);
    tv::live::EconomyFrame(false);
    CHECK_EQ(evening.Price(kBeta, kGold), 150.0f);
    CHECK_EQ(tv::data::GetPricesSet()->stuck, 0);
}

// Whatever the writer is at, the page is told of it, with the numbers.
TEST(economy_joined_every_state_of_the_writer_is_handed_on)
{
    using tv::live::EconomyStatus;
    using From = EconomyStatus::State;
    using For = EconomyStatus::For;
    using To = PricesSet::State;
    const struct { From state; For waitsFor; To to; } all[] = {
        {From::Working, For::Nothing, To::Working},      {From::Done, For::Nothing, To::Done},      {From::Off, For::Nothing, To::Failed},
        {From::Waiting, For::TakeOff, To::Docked},       {From::Waiting, For::Pilot, To::NoPilot},  {From::Waiting, For::SinglePlayer, To::Multiplayer},
        {From::Waiting, For::OwnSave, To::NotSaved},     {From::Waiting, For::Prices, To::Waiting}, {From::Waiting, For::Other, To::Waiting}};
    for (const auto& one : all) {
        EconomyStatus status;
        status.state = one.state;
        status.waitsFor = one.waitsFor;
        status.version = 5;
        status.changed = 6;
        status.leftAlone = 7;
        status.stuck = 8;
        status.later = 9;
        const PricesSet told = tv::live::ForThePage(status, true);
        CHECK(told.state == one.to);
        CHECK(told.version == 5 && told.set == 6 && told.leftAlone == 7 && told.stuck == 8 && told.later == 9 && told.test);
        CHECK(!tv::live::ForThePage(status, false).test);
    }
}

// --- when there is no memory left ------------------------------------------------------------------------------------------
//
// The one thing that must never be: a price of ours in the game's table when the pilot is at the menu or in a game with other players. The way
// back has to get there without a single `new`, for as many prices as the book holds, and nothing it is asked to say on the way may stop it.

namespace {

// The mini install, whose four bases only buy so many goods more: 150 each in the files.
fl::Index ManyPrices(int more)
{
    fl::Index index = Mini();
    for (int i = 0; i < more; ++i) {
        fl::Good good = index.goods.goods[static_cast<size_t>(index.goods.FindGood(kGold))];
        good.nickname = "commodity_more_" + std::to_string(i);
        const int number = static_cast<int>(index.goods.goods.size());
        index.goods.goods.push_back(good);
        index.goodPrices.push_back(100.0);
        for (const char* const base : {kAlpha, kBeta, "Cc01_01_Base", "Dd01_01_Base"}) {
            fl::MarketGood line;
            line.good = number;
            line.multiplier = 1.5;
            index.markets.bases[static_cast<size_t>(index.universe.FindBase(base))].goods.push_back(line);
        }
    }
    return index;
}

// How many commodities do not cost what the files say, at one base or at all of them.
int NotTheFiles(const Evening& evening, const char* at = nullptr)
{
    int count = 0;
    for (size_t base = 0; base < evening.index.markets.bases.size(); ++base)
        for (const fl::MarketGood& line : evening.index.markets.bases[base].goods)
            if (evening.index.goods.goods[static_cast<size_t>(line.good)].category == fl::GoodCategory::Commodity &&
                (at == nullptr || static_cast<int>(base) == evening.index.universe.FindBase(at)))
                count += evening.Price(static_cast<int>(base), line.good) != evening.Own(static_cast<int>(base), line.good);
    return count;
}

void AllAQuarterDearer(const Evening& evening, int atLeast)
{
    tv::g_cfg.testEconomyFactor = 1.25f;
    CHECK(Evening::Frames([&] { return NotTheFiles(evening) >= atLeast; }, 20000));
    CHECK(Evening::Until(PricesSet::State::Done));
}

// Frames in which no memory is left. How many of them something got out of: that switches the overlay off.
int WithoutMemory(int frames)
{
    const stand_ins::NoMemory none;
    int out = 0;
    for (int i = 0; i < frames; ++i) {
        try {
            tv::live::EconomyFrame(false);
        } catch (const std::bad_alloc&) {
            ++out;
        }
    }
    return out;
}

enum class Then { FliesOn, TakesOff, LeavesTheGame, PlaysWithOthers };

// Every price that can be set is, a quarter dearer. Then the memory is gone, and with it the list.
void AllComeBackWithoutMemory(int more, int atLeast, Then then)
{
    const fl::Index install = ManyPrices(more);
    Evening evening(install, EconomyMode::On);
    AllAQuarterDearer(evening, atLeast);
    const int set = NotTheFiles(evening), atBeta = NotTheFiles(evening, kBeta);
    CHECK(set >= atLeast && atBeta > more / 2);
    if (then == Then::TakesOff) {
        evening.game->base = fl::CreateId(kBeta);
        Evening::Frames([] { return false; }, 50);
    }
    tv::g_cfg.testEconomyFactor = 0.0f;
    int out = WithoutMemory(5);  // the fault, and the way back begun
    CHECK(Has(Said("economy: switched off for this session: "), "in the plugin's own code"));
    if (more > 100)
        CHECK(NotTheFiles(evening) > 1000);
    if (then == Then::FliesOn || then == Then::TakesOff) {
        for (int i = 0; i < 200 && NotTheFiles(evening) > (then == Then::TakesOff ? atBeta : 0); ++i)
            out += WithoutMemory(50);  // 64 in a frame at the most, and fewer on a slow computer
        CHECK_EQ(NotTheFiles(evening), then == Then::TakesOff ? atBeta : 0);  // the trader the pilot is with keeps his
        CHECK_EQ(NotTheFiles(evening, kBeta), then == Then::TakesOff ? atBeta : 0);
        evening.game->base = 0;
        for (int i = 0; i < 200 && NotTheFiles(evening) > 0; ++i)
            out += WithoutMemory(50);
    } else {
        if (then == Then::LeavesTheGame)
            evening.game->pilotThere = false;
        else
            evening.SetMultiPlayer(true);
        out += WithoutMemory(1);  // in that very frame
    }
    CHECK_EQ(NotTheFiles(evening), 0);
    CHECK_EQ(out, 0);
    int said = 0;
    for (const std::string& line : stand_ins::Logged())
        said += Has(line, "on the way back");
    CHECK_EQ(said, 0);

    // There is memory again, and the page is told how it stands.
    tv::live::EconomyFrame(false);
    const std::shared_ptr<const PricesSet> came = tv::data::GetPricesSet();
    CHECK(came->state == PricesSet::State::Failed && came->set == 0 && came->stuck == 0);
}

const Then kAllThen[] = {Then::FliesOn, Then::TakesOff, Then::LeavesTheGame, Then::PlaysWithOthers};

}  // namespace

TEST(economy_joined_with_no_memory_left_a_living_list_comes_back)
{
    for (const Then then : kAllThen)
        AllComeBackWithoutMemory(8, 25, then);
}

TEST(economy_joined_with_no_memory_left_as_many_as_the_book_holds_come_back)
{
    for (const Then then : kAllThen)
        AllComeBackWithoutMemory(1100, tv::live::PriceBook::kMost, then);
}

// The memory is gone while the pilot is still in the game and nothing has gone wrong yet: whatever they do next, no price stays.
TEST(economy_joined_with_no_memory_left_the_pilot_leaves_nothing_behind)
{
    const fl::Index install = ManyPrices(1100);
    for (const Then then : {Then::LeavesTheGame, Then::PlaysWithOthers}) {
        Evening evening(install, EconomyMode::On);
        AllAQuarterDearer(evening, tv::live::PriceBook::kMost);
        int out = WithoutMemory(20);
        CHECK_EQ(NotTheFiles(evening), tv::live::PriceBook::kMost);
        if (then == Then::LeavesTheGame)
            evening.game->pilotThere = false;
        else
            evening.SetMultiPlayer(true);
        out += WithoutMemory(1);
        CHECK_EQ(NotTheFiles(evening), 0);
        out += WithoutMemory(20);
        CHECK_EQ(out, 0);
    }
}

// The other pages reckon with the files' prices again as soon as those are what the game charges, and that needs no memory either.
TEST(economy_joined_with_no_memory_left_the_pages_go_by_the_files)
{
    Evening evening(Mini(), EconomyMode::On);
    evening.Save(kSoldAMomentAgo);
    CHECK(evening.UntilSet());
    CHECK(!tv::data::GetPricesInForce()->asked.Empty());
    evening.FaultInOurOwnCode();
    CHECK_EQ(WithoutMemory(20), 0);
    CHECK_EQ(NotTheFiles(evening), 0);
    CHECK(tv::data::GetPricesInForce() == nullptr || tv::data::GetPricesInForce()->asked.Empty());
    evening.PagesSayWhatTheGameCharges();
}

// --- when the way back itself fails ----------------------------------------------------------------------------------------

// The place in this program's own table of imports through which it calls GetProcAddress. Every step of the way back does, outside of all guards.
extern "C" FARPROC(WINAPI* tv_get_proc_address)(HMODULE, LPCSTR);
#pragma comment(linker, "/alternatename:_tv_get_proc_address=__imp__GetProcAddress@8")

namespace {

// As long as it is there, looking for the first of the economy's functions is a fault.
class NoFunctionIsFound {
public:
    NoFunctionIsFound() { Found() = tv_get_proc_address; Set(&Faults); }
    ~NoFunctionIsFound() { Set(Found()); }

private:
    using Function = FARPROC(WINAPI*)(HMODULE, LPCSTR);
    static Function& Found()
    {
        static Function function = nullptr;
        return function;
    }
    static FARPROC WINAPI Faults(HMODULE module, LPCSTR name)
    {
        if (reinterpret_cast<uintptr_t>(name) > 0xFFFF && std::string_view(name) == tv::live::kEconomyFunctions[0].exportName)
            RaiseException(static_cast<DWORD>(EXCEPTION_ACCESS_VIOLATION), 0, 0, nullptr);
        return Found()(module, name);
    }
    static void Set(Function function)
    {
        DWORD was = 0;
        CHECK(VirtualProtect(&tv_get_proc_address, sizeof(tv_get_proc_address), PAGE_READWRITE, &was));
        tv_get_proc_address = function;
        VirtualProtect(&tv_get_proc_address, sizeof(tv_get_proc_address), was, &was);
    }
};

}  // namespace

// A way back that fails again and again is said three times and then tried once a second, for as long as anything is in the game: what is wrong
// in flight need not be wrong at the menu. The page says meanwhile that the prices are stuck.
TEST(economy_joined_a_way_back_that_fails_is_tried_until_it_is_through)
{
    Evening evening(Mini(), EconomyMode::On);
    evening.Save(kSoldAMomentAgo);
    CHECK(evening.UntilSet());
    const int moved = NotTheFiles(evening);
    CHECK(moved >= 2);
    {
        const NoFunctionIsFound none;
        Evening::Frames([] { return false; }, 1500);
    }
    CHECK_EQ(NotTheFiles(evening), moved);
    CHECK(tv::data::GetPricesSet()->state == PricesSet::State::Failed);
    CHECK_EQ(tv::data::GetPricesSet()->stuck, moved);
    int said = 0;
    for (const std::string& line : stand_ins::Logged())
        said += Has(line, "on the way back");
    CHECK_EQ(said, 3);
    CHECK(Has(evening.Tab(), "Close the game before you play online"));

    evening.game->pilotThere = false;
    CHECK(Evening::Frames([&] { return NotTheFiles(evening) == 0; }, 1500));
    CHECK_EQ(NotTheFiles(evening), 0);
    CHECK_EQ(tv::data::GetPricesSet()->set + tv::data::GetPricesSet()->stuck, 0);
}
