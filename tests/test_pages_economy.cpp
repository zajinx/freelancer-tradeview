// The Market page (src/plugin/ui/market_tab.cpp): what it says of the living market it is handed, what it keeps back, and where its
// links go. See page_window.h for how a page is drawn here. (test_pages_market.cpp is about Black Market.)
#include "testing.h"

#include <algorithm>
#include <memory>
#include <string>
#include <utility>
#include <vector>

#include "fldata/economy.h"
#include "fulldata.h"
#include "page_window.h"
#include "plugin/config.h"
#include "plugin/data/economy.h"
#include "plugin/ui/tabs.h"

namespace {

using namespace pages;
using tv::EconomyMode;
using tv::data::Economy;

constexpr double kHour = 3600.0;
constexpr float kWide = 1140.0f, kHigh = 660.0f;  // as the window opens at Full HD

int System(const char* nickname) { return Mini().universe.FindSystem(nickname); }
int Base(const char* nickname) { return Mini().universe.FindBase(nickname); }
int Gold() { return Mini().goods.FindGood("commodity_gold"); }
int Water() { return Mini().goods.FindGood("commodity_water"); }
int Engines() { return Mini().goods.FindGood("commodity_engines"); }

fl::MarketEvent Event(bool shortage, const char* system, int good, double begins, double ends, double most, double now)
{
    fl::MarketEvent event;
    event.shortage = shortage;
    event.system = System(system);
    event.good = good;
    event.begins = begins;
    event.ends = ends;
    event.most = most;
    event.now = now;
    return event;
}

fl::MovedMarket Moved(const char* base, int good, double byPilot, double byEvents, double secondsToRest)
{
    fl::MovedMarket one;
    one.base = Base(base);
    one.good = good;
    CHECK(!Mini().Offer(one.base, good)->sells);
    one.filePrice = Mini().PriceAt(one.base, good);
    one.factor = 1.0 + byPilot + byEvents;
    one.price = fl::MovedPrice(one.filePrice, one.factor);
    one.byPilot = byPilot;
    one.byEvents = byEvents;
    one.secondsToRest = secondsToRest;
    return one;
}

// Ten hours into a career: gold is short in Beta, where the pilot has sold some; a glut of water in Alpha is over; and something goes
// on in Delta, where the pilot has not been.
Economy Living()
{
    static int versions = 7000;
    Economy economy;
    economy.version = ++versions;
    economy.mode = EconomyMode::Preview;
    economy.haveSave = true;
    fl::EconomyNow& now = economy.market;
    now.at = 10.0 * kHour;
    now.events = {Event(true, "Bb01", Gold(), 9.0 * kHour, 11.5 * kHour, 0.22, 0.22), Event(false, "Dd01", Water(), 8.0 * kHour, 10.5 * kHour, -0.2, -0.15),
                  Event(false, "Aa01", Water(), 7.0 * kHour, 9.5 * kHour, -0.18, 0.0)};
    now.markets = {Moved("Aa01_01_Base", Water(), -0.31, 0.0, 4.2 * kHour), Moved("Bb01_01_Base", Gold(), -0.05, 0.22, 1.6 * kHour),
                   Moved("Dd01_01_Base", Water(), -0.08, -0.15, 0.9 * kHour)};
    std::sort(now.markets.begin(), now.markets.end(), [](const auto& a, const auto& b) { return std::make_pair(a.base, a.good) < std::make_pair(b.base, b.good); });
    return economy;
}

// The page as it is drawn for a pilot who knows Alpha and Beta.
struct Page {
    explicit Page(const Economy& economy, float width = kWide, float height = kHigh, const fl::Index* index = nullptr) : known(KnownFrom(Mini().universe, "two-systems.fl")), window(ui::DrawMarket, width, height)
    {
        window.frame.known = window.frame.visited = &known;
        window.frame.economy = &economy;
        if (index != nullptr)
            window.frame.index = index;
        text = Flat(window.Draw());
    }
    bool Says(const char* what) const { return Has(text, what); }

    const fl::Known known;
    Window window;
    std::string text;
};

}  // namespace

TEST(page_economy_tells_of_events_and_moved_prices)
{
    const Economy economy = Living();
    Page page(economy);
    CHECK(page.Says("The game still charges its own prices."));
    // (The names in a sentence can be pressed, and what can be pressed is not in Dear ImGui's record of the text: the log has it all.)
    CHECK_EQ(Said("ui: market: runs: "), std::string("Shortage of Gold in Beta: bases that only buy it pay about 22% more. It began about 1 h 00 min ago and is over in about 1 h 30 min. "
                                                     "Beta Station pays 175 instead of 150."));  // 0.22 less the pilot's own 0.05
    CHECK(page.Says("bases that only buy it pay about 22% more. It began about 1 h 00 min ago"));
    CHECK_EQ(Said("ui: market: over: "), std::string("Glut of Water in Alpha: it ended about 30 min ago. Bases that only buy it paid about 18% less. "));
    // The one moved furthest first, each with the game's price and the living one.
    CHECK_EQ(Said("ui: market: moved: Water "), std::string("at Planet Alpha, Alpha: -31%, 28 instead of 40, back in about 4 h 10 min"));
    CHECK_EQ(Said("ui: market: moved: Gold "), std::string("at Beta Station, Beta: +17%, 175 instead of 150, back in about 1 h 40 min"));
    CHECK(page.text.find("-31%") < page.text.find("+17%"));
    CHECK(page.Says("not the game's"));
    CHECK(page.Says("Where a base has a good for sale, it always costs what it costs in the game."));
    CHECK(page.Says("30,000 credits' worth brings the price down by about 12%."));
    CHECK(page.Says("in a shortage a base pays up to 35% more than in the game, in a glut up to 25% less. No price goes below 65% of the game's."));
    CHECK_EQ(Cut("Living price"), std::string());
}

// What a pilot has not found is not given away: not its name, and not its prices.
TEST(page_economy_names_no_place_the_pilot_has_not_been_to)
{
    const Economy economy = Living();
    {
        const Page page(economy);
        CHECK(!page.Says("Delta"));
        for (const std::string& line : stand_ins::Logged())
            CHECK(!Has(line, "Delta"));
        CHECK(page.Says("One more goes on in a system you have not been to."));
        CHECK_EQ(Said("ui: market: 2 events in sight, "), std::string("1 elsewhere; 2 prices moved by the pilot, 2 of them listed"));
    }

    Window everything(ui::DrawMarket, kWide, kHigh);  // show = all
    everything.frame.economy = &economy;
    const std::string all = Flat(everything.Draw());
    CHECK(Has(Said("ui: market: moved: Water at "), ", Delta: -23%"));
    CHECK_EQ(Said("ui: market: 3 events in sight, "), std::string("0 elsewhere; 3 prices moved by the pilot, 3 of them listed"));
    CHECK(!Has(all, "you have not been to."));
}

// Beta Miner pays best for gold, and no ship can land there (fldata/landing.h). The page names it neither under the shortage nor among the
// prices the pilot has moved, not even with show = all, unless they are docked in it.
TEST(page_economy_names_no_base_nobody_can_land_at)
{
    const int miner = Base("Bb01_02_Base");
    Economy economy = Living();
    economy.market.markets.push_back(Moved("Bb01_02_Base", Gold(), -0.30, 0.22, 4.0 * kHour));
    std::sort(economy.market.markets.begin(), economy.market.markets.end(), [](const auto& a, const auto& b) { return std::make_pair(a.base, a.good) < std::make_pair(b.base, b.good); });
    const auto draw = [&](const fl::Index& index, const fl::Situation* pilot) {
        ++economy.version;
        stand_ins::Logged().clear();
        Window window(ui::DrawMarket, kWide, kHigh);  // show = all
        window.frame.index = &index;
        window.frame.economy = &economy;
        window.frame.pilot = pilot;
        std::string text = Flat(window.Draw());
        for (const std::string& line : stand_ins::Logged())
            text += line + "\n";
        return text;
    };
    std::string text = draw(Mini(), nullptr);
    CHECK(Has(text, "Beta Station pays 175 instead of 150.") && !Has(text, "Beta Miner"));
    CHECK(Has(text, "3 prices moved by the pilot, 3 of them listed"));

    fl::Situation docked;
    docked.base = miner;
    docked.system = System("Bb01");
    text = draw(Mini(), &docked);
    CHECK(Has(text, "Beta Station pays 175 instead of 150, Beta Miner pays "));
    CHECK(Has(text, "moved: Gold at Beta Miner, Beta: -8.0%, 828 instead of 900") && Has(text, "4 prices moved by the pilot, 4 of them listed"));

    // Beta Station has its docks closed as well: now there is nowhere in Beta to take gold to.
    fl::Index shut = Mini();
    shut.universe.bases[static_cast<size_t>(Base("Bb01_01_Base"))].docks = 0;
    text = draw(shut, nullptr);
    CHECK(Has(text, "Your ship cannot land at the bases you know there that only buy it.") && !Has(text, "You have not been to a base there"));
    CHECK(!Has(text, "Beta Miner") && !Has(text, "Beta Station"));
}

TEST(page_economy_links_lead_to_the_other_pages)
{
    const Economy economy = Living();
    Page page(economy);
    ui::Shared& shared = *page.window.frame.shared;
    CHECK(page.window.Click("ui: market: 'Show on map' of Beta"));
    CHECK_EQ(shared.showTab, static_cast<int>(ui::kTabMap));
    CHECK_EQ(shared.markSystem, System("Bb01"));
    CHECK(page.window.Click("ui: market: event link 'Beta Station'"));
    CHECK_EQ(shared.showTab, static_cast<int>(ui::kTabStations));
    CHECK_EQ(shared.showBase, Base("Bb01_01_Base"));
    CHECK(page.window.Click("ui: market: link 'Water'"));
    CHECK_EQ(shared.showTab, static_cast<int>(ui::kTabItems));
    CHECK_EQ(shared.showGood, Water());
    CHECK(page.window.Click("ui: market: link 'Planet Alpha'"));
    CHECK_EQ(shared.showBase, Base("Aa01_01_Base"));
}

// The pointer has the reason: whose doing it is.
TEST(page_economy_the_pointer_on_a_change_tells_why)
{
    const Economy economy = Living();
    Page page(economy);
    CHECK(page.window.PointAt("ui: market: change of 'Gold' at 'Beta Station'"));
    page.window.Draw(60);  // it takes a moment to come up
    const std::string text = Flat(page.window.Draw());
    CHECK(Has(text, "Beta Station buys it and has none for sale."));
    CHECK(Has(text, "What you have sold: -5.0%"));
    CHECK(Has(text, "What goes on in the system: +22%"));
}

// Green where the base pays more than in the game, red where it pays less.
TEST(page_economy_the_colour_goes_by_what_can_be_done_there)
{
    const Economy economy = Living();
    Page page(economy);
    const auto colours = [](const std::string& what) {
        float x = 0.0f, y = 0.0f;
        CHECK(Window::PlaceOf(what, &x, &y));
        return ColoursIn(x - 25.0f, y - 6.0f, x + 25.0f, y + 6.0f);
    };
    CHECK_EQ(colours("ui: market: change of 'Gold' at 'Beta Station'"), std::string("good"));
    CHECK_EQ(colours("ui: market: change of 'Water' at 'Planet Alpha'"), std::string("bad"));
}

TEST(page_economy_an_event_as_it_comes_and_goes)
{
    const auto says = [](double begins, double ends, double now) {
        Economy economy = Living();
        economy.market.markets.clear();
        economy.market.events = {Event(true, "Bb01", Gold(), begins, ends, 0.3, now)};
        return Page(economy).text;
    };
    const std::string rising = says(9.9 * kHour, 12.0 * kHour, 0.09), falling = says(7.0 * kHour, 10.3 * kHour, 0.13);
    CHECK(Has(rising, "what bases that only buy it pay is going up, by about 30% in about 10 min."));
    CHECK(Has(rising, "It began about 10 min ago and is over in about 2 h 00 min."));
    CHECK(Has(rising, "No price there has moved by a whole credit yet."));
    CHECK(Has(falling, "bases that only buy it still pay about 13% more, on the way back to the usual."));
    CHECK(Has(falling, "None at the moment: nothing you have sold lately still shows."));

    // A place that is known, and nothing there that trades it: Beta has no engines. Nor does a base count that has the good for sale.
    Economy economy = Living();
    economy.market.events = {Event(true, "Bb01", Engines(), 9.0 * kHour, 12.0 * kHour, 0.3, 0.3)};
    CHECK(Page(economy).Says("You have not been to a base there that only buys it."));
    economy.version += 1000;
    economy.market.events = {Event(true, "Aa01", Gold(), 9.0 * kHour, 12.0 * kHour, 0.3, 0.3)};
    CHECK(Page(economy).Says("You have not been to a base there that only buys it."));

    // Nor does one whose line says so by its stock alone.
    fl::Index index = Mini();
    for (fl::MarketGood& line : index.markets.bases[static_cast<size_t>(Base("Bb01_01_Base"))].goods)
        line.stockMax = line.good == Gold() ? 500 : line.stockMax;
    economy.version += 1000;
    economy.market.markets.clear();
    economy.market.events = {Event(true, "Bb01", Gold(), 9.0 * kHour, 12.0 * kHour, 0.3, 0.3)};
    CHECK(Page(economy).Says("No price there has moved by a whole credit yet."));
    economy.version += 1000;
    CHECK(Page(economy, kWide, kHigh, &index).Says("You have not been to a base there that only buys it."));
}

TEST(page_economy_says_where_nothing_goes_on)
{
    Economy economy = Living();
    economy.market.markets.clear();
    economy.market.events.clear();
    const Page page(economy);
    CHECK(page.Says("None in the systems you have been to."));
    CHECK(page.Says("None at the moment: nothing you have sold lately still shows."));
    CHECK(!page.Says("Lately over"));
}

TEST(page_economy_without_a_living_market)
{
    Economy economy;
    economy.version = 1;
    economy.mode = EconomyMode::Off;
    {
        const Page page(economy);
        CHECK(page.Says("switched off (economy = off in TradeView.ini)"));
        CHECK(page.Says("write economy = preview in TradeView.ini"));
        CHECK(!page.Says("Prices you have moved"));
    }
    economy.version = 2;
    economy.mode = EconomyMode::Preview;
    CHECK(Page(economy).Says("No save game was found"));
    economy.version = 3;
    economy.failed = true;
    CHECK(Page(economy).Says("could not be worked out"));
    economy.failed = false;

    // Without the ship's memory, switched off or not to be used: the page says so, and shows nothing.
    economy.version = 4;
    economy.noMemory = true;
    {
        const Page page(economy);
        CHECK(page.Says("The living market needs the ship's memory, and that is switched off (remember = off in TradeView.ini). The game charges its own prices."));
        CHECK(!page.Says("How prices move") && !page.Says("Prices you have moved") && !page.Says("No save game was found"));
    }
    economy.version = 5;
    economy.whyNoMemory = "The ship's memory (computer.db) cannot be used just now. It is tried again from time to time; the log file says why.";
    CHECK(Page(economy).Says("as it needs the ship's memory. The ship's memory (computer.db) cannot be used just now. It is tried again from time to time; the log file says why. "
                             "The game charges its own prices."));
    economy.mode = EconomyMode::On;
    tv::data::PricesSet set;
    set.state = tv::data::PricesSet::State::Failed;
    set.set = set.stuck = 2;
    {
        Window stuck(ui::DrawMarket, kWide, kHigh);
        stuck.frame.economy = &economy;
        stuck.frame.pricesSet = &set;
        const std::string text = Flat(stuck.Draw());
        CHECK(Has(text, "Some prices that were set in the game could not be put back.") && !Has(text, "The game charges its own prices."));
    }

    Window window(ui::DrawMarket, kWide, kHigh);
    CHECK(Has(window.Draw(), "Working out the markets..."));
}

// With economy = on the page says what the game charges by what it has been told, and never more than that.
TEST(page_economy_says_whose_prices_the_game_charges)
{
    Economy economy = Living();
    economy.mode = EconomyMode::On;
    tv::data::PricesSet set;
    const auto says = [&](const tv::data::PricesSet* came) {
        Window window(ui::DrawMarket, kWide, kHigh);
        window.frame.economy = &economy;
        window.frame.pricesSet = came;
        return Flat(window.Draw());
    };
    using State = tv::data::PricesSet::State;
    CHECK(Has(says(nullptr), "These prices have not been set in the game yet."));

    set.state = State::Done;
    set.version = economy.version;
    set.set = 1234;
    const std::string done = says(&set);
    CHECK(Has(done, "The game charges these prices: 1,234 prices set. They are worked out by TradeView."));
    CHECK(!Has(done, "still charges its own"));
    set.set = 1;
    CHECK(Has(says(&set), "The game charges these prices: 1 price set."));
    set.leftAlone = 2;
    CHECK(Has(says(&set), "The game charges these prices: 1 price set, and 2 prices left as the game has them, as they could not be set."));
    set.set = set.leftAlone = 0;
    CHECK(Has(says(&set), "The game charges its own prices: none of them has moved by a whole credit."));

    set.version = economy.version - 1;  // those of the save before are all set
    CHECK(Has(says(&set), "The game is being given these prices."));
    set.state = State::Working;
    set.version = economy.version;
    CHECK(Has(says(&set), "The game is being given these prices."));
    set.state = State::Waiting;
    CHECK(Has(says(&set), "These prices have not been set in the game yet."));
    set.set = 3;  // there is no list any more, and the pilot is docked
    CHECK(Has(says(&set), "3 prices that were set in the game are still to be put back: those of a base you are docked at once you have taken off."));

    set.state = State::Docked;
    set.later = 2;
    const std::string docked = says(&set);
    CHECK(Has(docked, "You are docked, and a trader keeps the prices of the moment you arrived. Here 2 prices are set once you have taken off; everywhere else the game "
                      "charges these prices already. They are worked out by TradeView."));
    set.leftAlone = 4;
    CHECK(Has(says(&set), "everywhere else the game charges these prices already, but for 4 that could not be set."));
    set.set = set.later = set.leftAlone = 0;

    // Before the game being played has saved, and with none at all, nothing on the page may sound as if these were charged.
    set.state = State::NotSaved;
    const std::string loaded = says(&set);
    CHECK(Has(loaded, "The game you loaded charges its own prices until TradeView has seen it save."));
    CHECK(Has(loaded, "A save in the first ten seconds may not count; then the next one does."));
    CHECK(!Has(loaded, "has not saved since"));  // it may have, in those seconds
    set.state = State::NoPilot;
    CHECK(Has(says(&set), "No game is being played. One that you load charges its own prices until it has saved again; then these are set in it."));

    set.state = State::Failed;
    const std::string failed = says(&set);
    CHECK(Has(failed, "Setting prices in the game went wrong and is switched off until you start the game again; TradeView.log says why."));
    CHECK(Has(failed, "The game still charges its own prices."));
    set.set = 5;
    const std::string goingBack = says(&set);
    CHECK(Has(goingBack, "5 prices are still to be put back: those of a base you are docked at once you have taken off, as its trader keeps his prices until then."));
    CHECK(!Has(goingBack, "The game still charges its own prices."));
    set.set = 0;
    set.stuck = 2;
    const std::string stuck = says(&set);
    CHECK(Has(stuck, "2 prices could not be put back: there the traders ask something else than the other pages show. Close the game before you play online: that puts them right."));
    CHECK(!Has(stuck, "The game still charges its own prices."));  // not all of them

    set = tv::data::PricesSet();
    set.state = State::Done;
    set.version = economy.version;
    set.set = 1234;
    set.test = true;  // test_economy_factor
    const std::string test = says(&set);
    CHECK(Has(test, "the prices set in the game are the test's and not these."));
    CHECK(!Has(test, "The game charges these prices"));

    // Preview says nothing of the writer, whatever it told last.
    economy.mode = EconomyMode::Preview;
    set.test = false;
    CHECK(!Has(says(&set), "The game charges these prices") && Has(says(&set), "The game still charges its own prices."));
}

// "Show on map" while the computer aboard has no map: it stays, says at the pointer what is missing, brings up the page that says where that is
// sold, and leaves nothing behind for the map to show once it is there.
TEST(page_economy_show_on_map_without_the_map)
{
    const Economy economy = Living();
    fl::Modules modules;
    modules.of[static_cast<int>(fl::Module::Nav)].known = modules.of[static_cast<int>(fl::Module::Nav)].locked = true;
    Page page(economy);
    ui::Shared& shared = *page.window.frame.shared;
    page.window.frame.modules = &modules;
    page.window.Draw();
    const std::string button = "ui: market: 'Show on map' of Beta";
    CHECK(page.window.PointAt(button));
    CHECK(Has(Flat(page.window.Draw(60)), "The Map page needs the Ship's Computer Mk3 or higher aboard. Press to see where it is sold."));
    CHECK(page.window.Click(button));
    CHECK_EQ(shared.showTab, static_cast<int>(ui::kTabMap));
    CHECK_EQ(shared.markSystem, -1);
    // The other names lead to pages that need no computer.
    CHECK(page.window.Click("ui: market: event link 'Beta Station'"));
    CHECK_EQ(shared.showTab, static_cast<int>(ui::kTabStations));
}

// More prices than there is room to look at: the ones moved furthest, and how many are left.
TEST(page_economy_lists_the_ones_moved_furthest)
{
    Economy economy = Living();
    economy.market.markets.clear();
    for (int i = 0; i < 15; ++i)
        economy.market.markets.push_back(Moved("Bb01_01_Base", Gold(), -0.01 * (i + 1), 0.0, kHour));
    const Page page(economy);
    CHECK(page.Says("3 more have moved less."));
    CHECK(page.Says("-15%") && page.Says("-4.0%") && !page.Says("-3.0%"));
}

// The Map tells of the system it is asked about, for as long as the pointer is on no other and the page stays up.
TEST(page_economy_the_map_points_out_the_system_it_is_asked_for)
{
    const Player player = Now("log-last.fl");
    Window window(ui::DrawMap, kWide, kHigh);
    window.frame.known = window.frame.visited = &player.known;
    window.frame.pilot = &player.pilot;
    window.frame.shared->markSystem = System("Bb01");
    window.Draw();
    CHECK_EQ(window.frame.shared->markSystem, -1);
    CHECK(Has(Said("ui: map: pointing at 'Beta'"), "1 bases"));
    CHECK(window.PointAt("ui: map: 'Alpha'"));
    window.Draw(60);
    CHECK(Has(Said("ui: map: pointing at '"), "Alpha'"));
    ImGui::GetIO().AddMousePosEvent(-1.0f, -1.0f);
    window.Draw(120);
    CHECK(Has(Said("ui: map: pointing at '"), "Beta'"));

    window.frame.tabFrames = 0;  // the player has been on another page
    window.Draw();
    CHECK(Has(Said("ui: map: says of "), "no system: Point at a system"));
}

// The longest names there are, at the sizes the window opens with: nothing in the table is cut, and no text is as wide as to be.
TEST(fulldata_page_economy_cuts_no_name)
{
    const fl::Index* const index = fulldata::Install();
    if (index == nullptr)
        return;
    // A long career that has traded everywhere, by the model itself.
    fl::EconomyPast past;
    past.seed = fl::CareerSeed("Trent", 1);
    past.now = 100.0 * kHour;
    for (size_t base = 0; base < index->markets.bases.size(); ++base)
        for (const fl::MarketGood& line : index->markets.bases[base].goods)
            past.trades.push_back({past.now - 600.0, static_cast<int>(base), line.good, line.sells ? 300 : -300});
    Economy economy = Living();
    economy.market = fl::WorkOutEconomy(*index, past, 1.0);
    CHECK(economy.market.markets.size() > 500);
    // Those with the longest names count: the table lists the ones moved furthest.
    const auto length = [index](const fl::MovedMarket& one) {
        return std::max(index->baseNames[static_cast<size_t>(one.base)].size(), index->goodNames[static_cast<size_t>(one.good)].size());
    };
    std::vector<fl::MovedMarket> longest = economy.market.markets;
    std::stable_sort(longest.begin(), longest.end(), [&](const auto& a, const auto& b) { return length(a) > length(b); });
    longest.resize(12);
    economy.market.markets = longest;
    for (const float scale : {1.0f, 1.48f}) {
        Window window(ui::DrawMarket, kWide * scale, kHigh * scale);
        window.frame.index = index;
        window.frame.scale = scale;
        window.frame.economy = &economy;
        window.Draw();
        CHECK_EQ(Cut("Living price"), std::string());
        CHECK(!Has(Said("ui: market: moved: "), "(no such line)"));
    }
}
