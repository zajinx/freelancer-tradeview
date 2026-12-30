// With the living market's prices in the game (economy = on), every page shows and reckons with what the trader asks: the library's
// searches with prices that are not the files', the one place that decides which are in force (plugin/data/prices_in_force), and each page with
// both, also when they change while it is up. That the prices are really those of the game, from the saves to the page, is
// test_economy_joined.cpp's.
#include "testing.h"

#include <algorithm>
#include <memory>
#include <string>
#include <vector>

#include <windows.h>

#include "fldata/contraband.h"
#include "fldata/flhash.h"
#include "fldata/routes.h"
#include "fldata/search.h"
#include "fixtures/smuggle/install.h"
#include "host/fake_game/fake_game.h"
#include "modules_install.h"
#include "page_window.h"
#include "plugin/data/prices_in_force.h"
#include "plugin/live/economy_run.h"
#include "plugin/ui/tabs.h"

namespace {

using namespace pages;
using fl::AskedPrices;
using tv::data::PricesSet;

int Base(const char* nickname) { return Mini().universe.FindBase(nickname); }
int Gold() { return Mini().goods.FindGood("commodity_gold"); }
int Water() { return Mini().goods.FindGood("commodity_water"); }
std::string NameOf(const char* base) { return Mini().baseNames[static_cast<size_t>(Base(base))]; }

const char kA[] = "Aa01_01_Base", kB[] = "Bb01_01_Base", kC[] = "Cc01_01_Base", kD[] = "Dd01_01_Base";

// Gold is sold at A for 50. By the files D pays best for it, 300, and C 200. Now D has had too much of it and C too little.
AskedPrices Now210At195() { return AskedPrices({{Base(kD), Gold(), 195.0}, {Base(kC), Gold(), 210.0}}); }

std::string Best(const std::vector<fl::Route>& routes)
{
    if (routes.empty())
        return "(none)";
    const fl::Leg& leg = routes[0].out;
    return Mini().goods.goods[static_cast<size_t>(leg.good)].nickname + " to " + Mini().universe.bases[static_cast<size_t>(leg.sellBase)].nickname + " for " +
           std::to_string(static_cast<int>(leg.sellPrice)) + ", " + std::to_string(static_cast<int>(routes[0].profit));
}

// Somebody who has been everywhere in the mini install, is at A with money for any load, and has nobody against them.
Player Trader()
{
    Player player = Now("four-systems.fl");
    player.pilot.hold = 10;
    player.pilot.money = 100000.0;
    player.pilot.rank = 20;
    player.pilot.standing.clear();
    player.pilot.base = -1;
    player.pilot.system = Mini().universe.FindSystem("Aa01");
    std::fill(player.known.bases.begin(), player.known.bases.end(), static_cast<char>(1));
    std::fill(player.known.systems.begin(), player.known.systems.end(), static_cast<char>(1));
    std::fill(player.known.jumps.begin(), player.known.jumps.end(), static_cast<char>(1));
    player.pilot.closedJumps.assign(Mini().universe.jumps.size(), 0);
    player.pilot.closedBases.assign(Mini().universe.bases.size(), 0);
    return player;
}

// A page for that pilot, which can be given other prices while it is up.
struct Page {
    explicit Page(void (*draw)(const ui::Frame&), float width = 1140.0f, float height = 660.0f) : player(Trader()), window(draw, width, height)
    {
        window.frame.known = window.frame.visited = &player.known;
        window.frame.pilot = &player.pilot;
    }
    // Other prices are in force from now on; null: those of the files.
    void Ask(const AskedPrices* asked)
    {
        window.frame.asked = asked;
        ++window.frame.askedVersion;
        stand_ins::Logged().clear();
    }
    std::string Draw(int frames = 8) { return Flat(window.Draw(frames)); }

    const Player player;
    Window window;
};

constexpr char kMoved[] = "Some prices have moved:";

}  // namespace

// --- the library -----------------------------------------------------------------------------------------

TEST(prices_in_force_what_is_not_asked_otherwise_costs_what_the_files_say)
{
    const AskedPrices none, asked = Now210At195();
    CHECK(none.Empty() && !asked.Empty() && asked.Count() == 2);
    for (const AskedPrices* const given : {static_cast<const AskedPrices*>(nullptr), &none})
        CHECK_EQ(fl::PriceNow(Mini(), given, Base(kD), Gold()), 300.0);
    CHECK_EQ(fl::PriceNow(Mini(), &asked, Base(kD), Gold()), 195.0);
    CHECK_EQ(fl::PriceNow(Mini(), &asked, Base(kC), Gold()), 210.0);
    CHECK_EQ(fl::PriceNow(Mini(), &asked, Base(kB), Gold()), 150.0);
    CHECK_EQ(fl::PriceNow(Mini(), &asked, Base(kD), Water()), 60.0);
    CHECK_EQ(Mini().PriceAt(Base(kD), Gold()), 300.0);  // which the living market starts from, whatever is in the game
    CHECK(asked == Now210At195() && !(asked == none));
    CHECK(AskedPrices({{Base(kC), Gold(), 210.0}, {Base(kD), Gold(), 195.0}}) == asked);  // in any order
}

TEST(prices_in_force_routes_are_found_by_what_is_asked)
{
    fl::RouteQuery query;
    query.cargo = 10;
    CHECK_EQ(Best(fl::FindRoutes(Mini(), query)), std::string("commodity_gold to Dd01_01_Base for 300, 2500"));
    const AskedPrices asked = Now210At195();
    query.asked = &asked;
    CHECK_EQ(Best(fl::FindRoutes(Mini(), query)), std::string("commodity_gold to Cc01_01_Base for 210, 1600"));
    // What it costs where it is bought counts as well, for what a purse pays for too.
    const AskedPrices dearer({{Base(kA), Gold(), 100.0}});
    query.asked = &dearer;
    query.credits = 500.0;
    CHECK_EQ(Best(fl::FindRoutes(Mini(), query)), std::string("commodity_gold to Dd01_01_Base for 300, 1000"));  // five at 100
    query.roundTrip = true;
    const std::vector<fl::Route> trips = fl::FindRoutes(Mini(), query);
    CHECK(!trips.empty() && trips[0].out.buyPrice == 100.0);
}

TEST(prices_in_force_a_picked_route_takes_the_new_prices_and_keeps_its_load)
{
    fl::RouteQuery query;
    query.cargo = 10;
    query.roundTrip = true;
    const std::vector<fl::Route> trips = fl::FindRoutes(Mini(), query);
    const auto back = std::find_if(trips.begin(), trips.end(), [](const fl::Route& trip) { return trip.hasBack; });
    CHECK(back != trips.end());
    if (back == trips.end())
        return;
    fl::Route route = *back;
    fl::SetPrices(Mini(), nullptr, &route);
    CHECK(route.profit == back->profit && route.profitPerJump == back->profitPerJump && route.jumps == back->jumps);
    const AskedPrices asked({{route.out.sellBase, route.out.good, route.out.buyPrice - 3.0}, {route.back.sellBase, route.back.good, route.back.sellPrice + 5.0}});
    fl::SetPrices(Mini(), &asked, &route);
    CHECK(route.out.units == back->out.units && route.back.units == back->back.units && route.jumps == back->jumps);
    CHECK_EQ(route.out.profit, -3.0 * route.out.units);
    CHECK_EQ(route.back.profit, back->back.profit + 5.0 * route.back.units);
    CHECK_EQ(route.profit, route.out.profit + route.back.profit);
    CHECK_EQ(route.profitPerJump, route.profit / std::max(route.jumps, 1));
}

TEST(prices_in_force_who_trades_puts_the_best_of_what_is_asked_first)
{
    const AskedPrices asked = Now210At195();
    const fl::GoodListings gold = fl::WhoTrades(Mini(), Gold(), nullptr, &asked);
    CHECK(gold.sellers.size() == 1 && gold.buyers.size() == 6);
    if (gold.buyers.size() == 6) {  // the first three pay more yet, and no ship can land there: it is for the pages to say so (landing.h)
        CHECK(gold.buyers[0].price == 900.0 && gold.buyers[1].price == 800.0 && gold.buyers[2].price == 700.0);
        CHECK(gold.buyers[3].base == Base(kC) && gold.buyers[3].price == 210.0);
        CHECK(gold.buyers[4].base == Base(kD) && gold.buyers[4].price == 195.0);
        CHECK(gold.buyers[5].base == Base(kB) && gold.buyers[5].price == 150.0);
    }
}

// Spice (100) is sold at Sa01_01 for 100; Sd01 pays 500 and Sf01 300. The lawful load beside it is grain, 10 there and 40 here.
TEST(prices_in_force_a_smuggling_run_is_worth_what_is_asked)
{
    using namespace smuggle_install;
    const fl::Situation pilot = [] { fl::Situation one; one.rank = 1; return one; }();
    fl::TradeRules rules;
    rules.pilot = &pilot;
    const auto spice = [&rules] {
        const std::vector<fl::Contraband> all = fl::FindContraband(Made(), rules);
        const auto one = std::find_if(all.begin(), all.end(), [](const fl::Contraband& c) { return c.good == Good("commodity_spice"); });
        CHECK(one != all.end());
        return one != all.end() ? *one : fl::Contraband();
    };
    CHECK(spice().sellBase == smuggle_install::Base("Sd01_01_Base") && spice().offer.marginPerSpace == 400.0 && spice().lawful.marginPerSpace == 30.0);

    const AskedPrices asked({{smuggle_install::Base("Sa01_01_Base"), Good("commodity_spice"), 120.0}, {smuggle_install::Base("Sd01_01_Base"), Good("commodity_spice"), 325.0},
                             {smuggle_install::Base("Sa01_01_Base"), Good("commodity_grain"), 12.0}, {smuggle_install::Base("Sd01_01_Base"), Good("commodity_grain"), 47.0}});
    rules.asked = &asked;
    const fl::Contraband now = spice();
    CHECK(now.sellBase == smuggle_install::Base("Sd01_01_Base") && now.offer.buyPrice == 120.0 && now.offer.sellPrice == 325.0 && now.offer.marginPerSpace == 205.0);
    CHECK_EQ(now.lawful.marginPerSpace, 35.0);
    const AskedPrices less({{smuggle_install::Base("Sd01_01_Base"), Good("commodity_spice"), 290.0}});
    rules.asked = &less;
    CHECK(spice().sellBase == smuggle_install::Base("Sf01_01_Base") && spice().offer.sellPrice == 300.0);
}

// --- the one place that decides ------------------------------------------------------------------------------

// The plugin's own index while a test runs: what the deciding place goes through when it asks the writer.
struct TheIndex {
    explicit TheIndex(const fl::Index& index) { stand_ins::SetData(&index, nullptr); }
    ~TheIndex()
    {
        tv::data::DecidePricesInForce(PricesSet(), nullptr);
        stand_ins::SetData(nullptr, nullptr);
    }
};
uint32_t IdOf(const fl::Index& index, int base) { return fl::CreateId(index.universe.bases[static_cast<size_t>(base)].nickname); }
uint32_t IdOfGood(const fl::Index& index, int good) { return fl::CreateId(index.goods.goods[static_cast<size_t>(good)].nickname); }
AskedPrices InForce()
{
    const auto now = tv::data::GetPricesInForce();
    return now != nullptr ? now->asked : AskedPrices();
}
int Version() { return tv::data::GetPricesInForce() != nullptr ? tv::data::GetPricesInForce()->version : 0; }

TEST(prices_in_force_only_what_was_read_back_in_the_game_counts)
{
    using State = PricesSet::State;
    const TheIndex index(Mini());
    const std::vector<AskedPrices::One> first = {{Base(kD), Gold(), 195.0}}, second = {{Base(kD), Gold(), 210.0}, {Base(kC), Gold(), 170.0}};
    int asks = 0;
    PricesSet came;
    // A step of the writer, which then says `state` and has these prices in the game.
    const auto tell = [&](State state, const std::vector<AskedPrices::One>& inGame, bool test = false) {
        came.state = state;
        came.test = test;
        came.set = static_cast<int>(inGame.size());
        tv::data::DecidePricesInForce(came, [&](uint32_t base, uint32_t good) {
            ++asks;
            for (const AskedPrices::One& one : inGame)
                if (IdOf(Mini(), one.base) == base && IdOfGood(Mini(), one.good) == good)
                    return static_cast<int>(one.price);
            return 0;
        });
        return InForce();
    };
    const AskedPrices files, one(first), other(second);

    CHECK(tell(State::NoPilot, {}) == files);
    int before = Version();
    CHECK(tell(State::Working, {}) == files);        // the first list is on its way: the traders ask the files' prices or, for a moment, some of both
    CHECK(tell(State::Working, first) == files);
    CHECK_EQ(Version(), before);
    CHECK_EQ(asks, 0);
    CHECK(tell(State::Done, first) == one);
    CHECK_EQ(Version(), before + 1);
    came.version = 2;
    CHECK(tell(State::Working, second) == one);      // a newer list: what is known to be there whole stays until the next is
    CHECK(tell(State::Working, {}) == one);
    CHECK_EQ(Version(), before + 1);
    CHECK(tell(State::Done, second) == other);
    CHECK(tell(State::Docked, second) == other);     // a trader keeps the prices of the moment of docking
    CHECK_EQ(Version(), before + 2);                 // the same prices once more are no news: nothing is reckoned anew
    asks = 0;
    for (int i = 0; i < 5; ++i)
        CHECK(tell(State::Docked, second) == other);
    CHECK_EQ(asks, 0);                               // and while nothing changes the writer is not asked again
    came.version = 3;
    CHECK(tell(State::Docked, first) == one);        // a newer list, all of it but for this base

    // Out of the game, or in one where nothing is set: what the files say, whatever is in the game.
    for (const State state : {State::NoPilot, State::Multiplayer, State::NotSaved}) {
        CHECK(tell(State::Done, first) == one);
        before = Version();
        CHECK(tell(state, first) == files);
        CHECK_EQ(Version(), before + 1);
        CHECK(tell(State::Docked, {}) == files);     // a game that is loaded at a base: usual prices until the pilot has left
        CHECK_EQ(Version(), before + 1);
    }
    // Something has gone wrong, or there is no list any more. All goes back but what the docked pilot's trader has, and that with the pilot.
    for (const State state : {State::Failed, State::Waiting}) {
        CHECK(tell(State::Done, second) == other);
        before = Version();
        CHECK(tell(state, first) == other);          // on their way: no half of it
        CHECK(tell(state, first) == one);            // this is what stays
        asks = 0;
        CHECK(tell(state, first) == one);
        CHECK_EQ(asks, 0);
        CHECK_EQ(Version(), before + 1);
        CHECK(tell(state, {}) == files);             // gone, or stuck, and then nobody knows what is there
        CHECK_EQ(Version(), before + 2);
        CHECK(tell(State::Done, first) == one);
        CHECK(tell(state, first) == one);            // all there was is at that base
        CHECK_EQ(Version(), before + 3);
    }
    // The prices of a test are not the economy's, and no page takes them for that.
    CHECK(tell(State::Done, first) == one);
    for (const State state : {State::Working, State::Done, State::Docked})
        CHECK(tell(state, first, true) == files);

    const auto held = tv::data::GetPricesInForce();
    CHECK(tell(State::Done, first) == one);
    CHECK(held->asked == files);                     // whoever holds the old one still has it as it was
}

// The same with the writer itself and a stand-in for the game, and with more prices than it sets in one frame.
TEST(prices_in_force_with_the_writer_the_pages_never_see_half_a_list)
{
    static fl::Index many = Mini();
    const int base = Base(kD), first = static_cast<int>(many.goods.goods.size()), count = 400;
    if (first == static_cast<int>(Mini().goods.goods.size()))
        for (int i = 0; i < count; ++i) {
            fl::Good good;
            good.nickname = "commodity_many_" + std::to_string(i);
            good.category = fl::GoodCategory::Commodity;
            good.price = 100.0;
            many.goods.goods.push_back(good);
            fl::MarketGood line;
            line.good = first + i;
            many.markets.bases[static_cast<size_t>(base)].goods.push_back(line);
        }
    const TheIndex index(many);
    const HMODULE common = LoadLibraryA(TV_FAKE_GAME "/common.dll"), server = LoadLibraryA(TV_FAKE_GAME "/server.dll");
    CHECK(common != nullptr && server != nullptr);
    if (common == nullptr || server == nullptr)
        return;
    FakeGame* const game = reinterpret_cast<FakeGameState_t>(GetProcAddress(server, "FakeGameState"))();
    const auto add = reinterpret_cast<FakeMarketAdd_t>(GetProcAddress(common, "FakeMarketAdd"));
    const auto find = reinterpret_cast<FakeMarketFind_t>(GetProcAddress(common, "FakeMarketFind"));
    game->pilotThere = true;
    game->system = 11;
    const auto list = [&](int price, int version) {
        auto made = std::make_shared<tv::live::EconomyPrices>();
        made->version = version;
        for (int i = 0; i < count; ++i)
            made->prices.push_back({IdOf(many, base), IdOfGood(many, first + i), price});
        return std::shared_ptr<const tv::live::EconomyPrices>(made);
    };
    for (int i = 0; i < count; ++i)
        add(IdOf(many, base), IdOfGood(many, first + i * 7919 % count), 100.0f, 100.0f, 0, 0, 1, 0.0f, -1.0f);  // not in order, or it would be no tree but a chain

    {
        tv::live::EconomyWriter writer({[](const char*) {}, [](uint32_t) { return std::string(); }, [](const void*, char* buffer, size_t) -> const char* { *buffer = 0; return buffer; }});
        uint64_t now = 100000;
        // A frame. How many prices of each kind the pages then go by, "400 x 150"; "-" where they go by the files'.
        const auto frame = [&](const std::shared_ptr<const tv::live::EconomyPrices>& prices, int ms = 10) {
            writer.Step(prices, now += static_cast<uint64_t>(ms));
            tv::data::DecidePricesInForce(tv::live::ForThePage(writer.Status(), false), [&](uint32_t at, uint32_t good) { return writer.PriceInForce(at, good); });
            const AskedPrices asked = InForce();
            std::string text;
            for (const int price : {150, 170}) {
                int with = 0;
                for (int i = 0; i < count; ++i)
                    with += asked.Find(base, first + i) != nullptr && asked.Find(base, first + i)->price == price;
                if (with > 0)
                    text += (text.empty() ? "" : " and ") + std::to_string(with) + " x " + std::to_string(price);
            }
            return text.empty() ? std::string("-") : text;
        };
        const auto asTheGame = [&] {
            const AskedPrices asked = InForce();
            for (int i = 0; i < count; ++i) {
                const AskedPrices::One* const one = asked.Find(base, first + i);
                if ((one != nullptr ? static_cast<float>(one->price) : 100.0f) != find(IdOf(many, base), IdOfGood(many, first + i))->price)
                    return false;
            }
            return true;
        };
        // All that the pages go by one after the other until `last`, each once.
        const auto until = [&](const std::shared_ptr<const tv::live::EconomyPrices>& prices, const std::string& last, int ms = 10) {
            std::string said;
            for (int i = 0; i < 1000; ++i) {
                const std::string one = frame(prices, ms);
                if (said.size() < one.size() || said.compare(said.size() - one.size(), one.size(), one) != 0)
                    said += (said.empty() ? "" : ", ") + one;
                if (one == last)
                    break;
            }
            return said;
        };
        const auto loaded = list(150, 1), dearer = list(150, 2), dearest = list(170, 3), again = list(150, 4), last = list(170, 5);
        for (int i = 0; i < 10; ++i)
            CHECK_EQ(frame(loaded), std::string("-"));  // that game has not saved
        CHECK(asTheGame());
        CHECK_EQ(until(dearer, "400 x 150"), std::string("-, 400 x 150"));
        CHECK_EQ(until(dearest, "400 x 170"), std::string("400 x 150, 400 x 170"));
        CHECK(asTheGame());

        // The pilot docks there in the middle of the next list: nothing more comes, and some of both is what this trader does ask.
        CHECK_EQ(frame(again), std::string("400 x 170"));
        game->base = IdOf(many, base);
        std::string both = frame(again);
        for (int i = 0; i < 10 && both == "400 x 170"; ++i)  // the writer still goes through the rest of the list, all of it of this base
            both = frame(again);
        CHECK(Has(both, " x 150 and ") && Has(both, " x 170"));
        CHECK(asTheGame());
        for (int i = 0; i < 20; ++i)
            CHECK_EQ(frame(again, 1000), both);
        game->base = 0;
        CHECK_EQ(until(again, "400 x 150"), both + ", 400 x 150");
        CHECK(asTheGame());

        // The pilot is gone for a single frame. In that one all of it goes back, and the pages with it: there is no moment to be back in
        // before it is through. And then that game has to save.
        game->pilotThere = false;
        CHECK_EQ(frame(again), std::string("-"));
        CHECK(asTheGame());
        game->pilotThere = true;
        for (int i = 0; i < 50; ++i)
            CHECK_EQ(frame(again, 1000), std::string("-"));
        CHECK(asTheGame());
        CHECK_EQ(until(last, "400 x 170"), std::string("-, 400 x 170"));

        // No list any more, with the pilot docked there: it all stays until the pilot leaves. Then it goes, and no page sees a part of it.
        game->base = IdOf(many, base);
        for (int i = 0; i < 20; ++i)
            CHECK_EQ(frame(nullptr), std::string("400 x 170"));
        CHECK(asTheGame());
        game->base = 0;
        CHECK_EQ(until(nullptr, "-"), std::string("400 x 170, -"));
        CHECK(asTheGame());
    }
    FreeLibrary(server);
    FreeLibrary(common);
}

// --- the pages ---------------------------------------------------------------------------------------------

TEST(prices_in_force_trade_routes_goes_by_them_and_finds_its_routes_anew)
{
    Page page(ui::DrawTradeRoutes);
    page.window.Draw();
    std::string text = page.Draw();
    CHECK(Has(text, "(list prices; click a column to sort"));
    CHECK(!Has(text, kMoved) && !Has(text, "usually"));
    CHECK_EQ(Said("ui: route listed 1 | ").substr(0, 60), ("Gold | " + NameOf(kA) + " | 50 | " + NameOf(kD) + " | 300 | 10 | 2 | 2,500 | 1,250").substr(0, 60));

    // The pilot picks it, and then the prices move under the page: no newer save, no press.
    CHECK(page.window.Click("ui: route row 1"));
    CHECK(Has(page.Draw(), " for 300 each, 3,000 in all."));
    const AskedPrices asked = Now210At195();
    page.Ask(&asked);
    text = page.Draw();
    CHECK(Has(text, kMoved) && !Has(text, "(list prices;"));
    CHECK(Has(Said("ui: route listed 1 | "), "Gold | " + NameOf(kA) + " | 50 | " + NameOf(kC) + " | 210 | 10 | "));
    CHECK(Has(text, "Sell at " + NameOf(kD)) && Has(text, " for 195 each (usually 300), 1,950 in all."));  // the picked one, at what is asked now
    CHECK(Has(text, "Profit 1,450 over 2 jumps"));
    CHECK(Has(text, " for 50 each, 500 in all."));  // where the price is the usual one nothing is said
    CHECK(!Has(text, "300 each"));

    // It can stop paying, and stays: the pilot may have the load aboard.
    const AskedPrices bad({{Base(kD), Gold(), 20.0}});
    page.Ask(&bad);
    text = page.Draw();
    CHECK(Has(text, "It no longer pays: a loss of 300 over 2 jumps"));
    CHECK(!Has(text, "Profit -"));

    page.Ask(nullptr);  // put back
    text = page.Draw();
    CHECK(Has(text, "(list prices; click a column to sort") && !Has(text, kMoved) && !Has(text, "usually"));
    CHECK(Has(text, "Profit 2,500 over 2 jumps"));
    CHECK(Has(Said("ui: route listed 1 | "), NameOf(kD) + " | 300 | 10 | "));
    CHECK(page.window.Click("ui: route button 'clear'"));  // the pages keep what is picked
}

TEST(prices_in_force_a_station_shows_what_its_trader_asks)
{
    Page page(ui::DrawStations);
    page.window.Draw();
    page.window.frame.shared->showBase = Base(kD);
    std::string text = page.Draw();
    CHECK(Has(text, " 300") && !Has(text, kMoved));
    const AskedPrices asked = Now210At195();
    page.Ask(&asked);
    text = page.Draw();
    CHECK(Has(text, kMoved) && Has(text, " 195") && !Has(text, " 300"));
    CHECK_EQ(Cut("The base"), std::string());
    CHECK(page.window.PointAt("ui: market row 'Gold'"));
    CHECK(Has(page.Draw(40), "Its price here is usually 300."));

    // At a base where none has moved there is nothing to say.
    page.window.frame.shared->showBase = Base(kB);
    text = page.Draw();
    CHECK(Has(text, " 150") && !Has(text, kMoved) && !Has(text, "usually"));
    page.window.frame.shared->showBase = Base(kD);
    page.Ask(nullptr);
    text = page.Draw();
    CHECK(Has(text, " 300") && !Has(text, kMoved));
}

TEST(prices_in_force_an_items_best_places_are_those_of_now)
{
    Page page(ui::DrawItems);
    page.window.Draw();
    page.window.frame.shared->showGood = Gold();
    std::string text = page.Draw();
    const auto first = [&text] { return text.find(NameOf(kC)) < text.find(NameOf(kD)) ? kC : kD; };
    CHECK(Has(text, " 300") && !Has(text, kMoved) && first() == kD);
    const AskedPrices asked = Now210At195();
    page.Ask(&asked);
    text = page.Draw();
    CHECK(Has(text, kMoved) && Has(text, " 210") && Has(text, " 195") && !Has(text, " 300") && first() == kC);
    CHECK_EQ(Cut("System"), std::string());
    CHECK(page.window.PointAt("ui: buyer '" + NameOf(kD) + "'"));
    CHECK(Has(page.Draw(40), "Its price here is usually 300."));
    page.window.frame.shared->showGood = Water();  // which has not moved anywhere
    CHECK(!Has(page.Draw(), kMoved));
    page.window.frame.shared->showGood = Gold();
    page.Ask(nullptr);
    text = page.Draw();
    CHECK(Has(text, " 300") && !Has(text, kMoved) && first() == kD);
}

TEST(prices_in_force_black_market_reckons_with_them)
{
    using namespace smuggle_install;
    static fl::PatrolMap patrols;
    fl::LoadPatrols(Made(), &patrols);
    fl::Situation pilot;
    pilot.hold = 10;
    pilot.money = 10000.0;
    pilot.rank = 1;
    pilot.closedJumps.assign(Made().universe.jumps.size(), 0);
    pilot.closedBases.assign(Made().universe.bases.size(), 0);
    Window window(ui::DrawBlackMarket, 900.0f, 1400.0f);
    window.frame.index = &Made();
    window.frame.patrols = &patrols;
    window.frame.pilot = &pilot;
    window.Draw();
    const int spice = Good("commodity_spice");
    CHECK(window.Click("ui: black market: row '" + Made().goodNames[static_cast<size_t>(spice)] + "'"));
    std::string text = Flat(window.Draw());
    CHECK(Has(text, "400 more for each") && !Has(text, kMoved) && !Has(text, "usually"));

    const AskedPrices asked({{smuggle_install::Base("Sd01_01_Base"), spice, 325.0}, {smuggle_install::Base("Sf01_01_Base"), spice, 310.0}});
    window.frame.asked = &asked;
    ++window.frame.askedVersion;
    text = Flat(window.Draw());
    CHECK(Has(text, kMoved));
    CHECK(Has(text, "225 more for each"));
    CHECK(Has(text, "325 (usually 500)") && Has(text, "310"));  // the second is a fence's
    CHECK(!Has(text, "400 more for each"));

    // A run, its load and what it brings: ten at 100, sold at 325.
    CHECK(window.Click("ui: black market: row '" + Made().baseNames[static_cast<size_t>(smuggle_install::Base("Sa01_01_Base"))] + " > " +
                       Made().baseNames[static_cast<size_t>(smuggle_install::Base("Sd01_01_Base"))] + "'"));
    CHECK(Has(Flat(window.Draw()), "brings 2,250 profit"));
    window.frame.asked = nullptr;
    ++window.frame.askedVersion;
    text = Flat(window.Draw());
    CHECK(Has(text, "brings 4,000 profit") && !Has(text, kMoved));
}

// The line leads to Market. While that page is off it still does, and what comes up there says what is missing.
TEST(prices_in_force_the_line_leads_to_market)
{
    const AskedPrices asked = Now210At195();
    for (const auto page_ : {ui::DrawTradeRoutes, ui::DrawItems, ui::DrawStations}) {
        Page page(page_);
        page.Ask(&asked);
        page.window.Draw();
        page.window.frame.shared->showGood = Gold();
        page.window.frame.shared->showBase = Base(kD);
        page.window.Draw();
        page.window.frame.tabFrames = 0;
        page.window.Draw();
        CHECK(page.window.PointAt("ui: 'see Market' link"));
        CHECK(Has(page.Draw(40), "What the traders ask now is not what they usually ask."));
        page.window.frame.shared->showTab = -1;
        CHECK(page.window.Click("ui: 'see Market' link"));
        CHECK_EQ(page.window.frame.shared->showTab, static_cast<int>(ui::kTabMarket));
    }

    const fl::Index& index = modules_install::All();
    fl::Pilot raw;
    std::string error, save;
    CHECK(fl::LoadPilot(FixtureSaves() / "modules/1-recorder-fitted.fl", &raw, &error, &save));
    const std::vector<uint32_t> aboard = fl::ItemsAboard(save);
    const fl::Modules modules = fl::FindModules(index, &aboard, false);
    CHECK(modules.Locked(fl::Module::Market));
    const AskedPrices here({{index.universe.FindBase(kD), index.goods.FindGood("commodity_gold"), 195.0}});
    Page page(ui::DrawItems);
    page.window.frame.index = &index;
    page.window.frame.modules = &modules;
    page.Ask(&here);
    page.window.Draw();
    page.window.frame.shared->showGood = index.goods.FindGood("commodity_gold");
    CHECK(Has(page.Draw(), kMoved));
    CHECK(page.window.PointAt("ui: 'see Market' link"));
    const std::string tip = page.Draw(40);
    CHECK(Has(tip, "The Market page needs the ") && Has(tip, " aboard. Press to see where it is sold."));
    page.window.frame.shared->showTab = -1;
    CHECK(page.window.Click("ui: 'see Market' link"));
    CHECK_EQ(page.window.frame.shared->showTab, static_cast<int>(ui::kTabMarket));
}

// The mark beside a moved price takes its room from no name and no number, however narrow the window.
TEST(prices_in_force_the_mark_cuts_nothing)
{
    const AskedPrices asked({{Base(kA), Gold(), 9999999.0}, {Base(kC), Gold(), 1.0}, {Base(kD), Gold(), 8888888.0}});
    for (const float width : {1140.0f, 720.0f, 548.0f}) {
        Page items(ui::DrawItems, width, 500.0f);
        items.Ask(&asked);
        items.window.Draw();
        items.window.frame.shared->showGood = Gold();
        CHECK(Has(items.Draw(), "9,999,999"));
        CHECK_EQ(Cut("Level"), std::string());
    }
}
