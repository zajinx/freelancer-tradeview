// What the pilot has aboard, on the pages: the block above the routes, the list of who takes a good, the load that is picked from
// either, the way of that load on the Map, and the link on the good's page in Items. See page_window.h for how a page is drawn here,
// and test_holdsales.cpp for who takes what at which price.
#include "testing.h"

#include <memory>
#include <string>
#include <vector>

#include "fldata/flhash.h"
#include "page_window.h"
#include "plugin/config.h"
#include "plugin/data/memory.h"
#include "plugin/ui/kept_route.h"

namespace {

using namespace pages;

int Good(const char* nickname) { return Mini().goods.FindGood(nickname); }
int Base(const char* nickname) { return Mini().universe.FindBase(nickname); }
int System(const char* nickname) { return Mini().universe.FindSystem(nickname); }
std::string Name(const char* good) { return Mini().goodNames[static_cast<size_t>(Good(good))]; }

// Somebody who knows all four systems, in space in one of them, with that aboard, and with little money.
Player Carrying(const char* system, std::vector<fl::Situation::Load> cargo)
{
    Player player = Now("four-systems.fl");
    player.pilot.system = System(system);
    player.pilot.base = -1;
    player.pilot.money = 319.0;
    player.pilot.standing.clear();
    player.pilot.closedJumps.assign(Mini().universe.jumps.size(), 0);
    player.pilot.cargo = std::move(cargo);
    return player;
}

struct Page {
    explicit Page(const Player& player, void (*page)(const ui::Frame&) = ui::DrawTradeRoutes, float width = 1140.0f, float height = 660.0f) : window(page, width, height)
    {
        tv::g_cfg = tv::Config();
        Is(player);
        window.frame.patrols = &MiniPatrols();
        ui::ClearTheMap(window.frame);  // of what a test before this one has picked
        window.frame.shared->routeOwner = ui::kTabRoutes;
        stand_ins::Logged().clear();
    }
    ~Page()
    {
        ui::ClearTheMap(window.frame);  // the pages keep what they show from one window to the next
        tv::g_cfg = tv::Config();
    }
    void Is(const Player& player)
    {
        window.frame.known = window.frame.visited = &player.known;
        window.frame.pilot = &player.pilot;
        ++window.frame.knownVersion;
        window.frame.tabFrames = 0;
    }
    std::string Draw() { return Flat(window.Draw()); }
    const ui::Shared& On() const { return *window.frame.shared; }

    Window window;
};

// The strip's words, as they were last told to the log.
std::string Strip()
{
    const std::vector<std::string>& lines = stand_ins::Logged();
    std::string text;
    size_t at = lines.size();
    const std::string says = "ui: route says: ";
    while (at > 0 && lines[at - 1].compare(0, says.size(), says) != 0)
        --at;
    for (; at > 0 && lines[at - 1].compare(0, says.size(), says) == 0; --at)
        text = lines[at - 1].substr(says.size()) + (text.empty() ? "" : " ") + text;
    return text;
}

}  // namespace

TEST(page_hold_says_who_gives_the_most_for_what_is_aboard)
{
    const Player player = Carrying("Bb01", {{Good("commodity_water"), 12}, {Good("test_gun_01"), 1}, {Good("commodity_gold"), 10}});
    Page page(player);
    const std::string text = page.Draw();
    CHECK(Has(text, "In your hold"));
    CHECK(Has(text, "10 x " + Name("commodity_gold")));
    CHECK(Has(text, "12 x " + Name("commodity_water")));
    CHECK(text.find("10 x " + Name("commodity_gold")) < text.find("12 x " + Name("commodity_water")));  // the most worth first
    CHECK(!Has(text, "x " + Name("test_gun_01")));                                                       // is for the ship
    CHECK(Has(text, "Delta Base (Delta) | 300 | 2 | 3,000 | 1,500 | [ All 4 ] |"));
    // It stands over the list, and nothing in it is cut.
    CHECK(text.find("In your hold") < text.find("Commodity"));
    CHECK_EQ(Cut("In your hold"), std::string());
    CHECK_EQ(Said("ui: in the hold: 10 x " + Name("commodity_gold") + ": "), std::string("4 buyers, best Delta Base, 300 each, 2 jumps, 3,000 in all"));
}

TEST(page_hold_is_not_there_with_nothing_to_sell)
{
    for (const std::vector<fl::Situation::Load>& cargo : {std::vector<fl::Situation::Load>(), std::vector<fl::Situation::Load>{{Good("test_gun_01"), 1}}}) {
        const Player player = Carrying("Bb01", cargo);
        Page page(player);
        const std::string text = page.Draw();
        CHECK(!Has(text, "In your hold"));
        CHECK(Has(text, "Commodity"));
    }
    const Player player = Carrying("Bb01", {{Good("commodity_gold"), 10}});
    Page page(player);
    page.window.frame.pilot = nullptr;
    page.window.frame.known = nullptr;
    ++page.window.frame.knownVersion;
    CHECK(!Has(page.Draw(), "In your hold"));
}

TEST(page_hold_a_press_picks_the_load_and_the_strip_tells_it)
{
    const Player player = Carrying("Bb01", {{Good("commodity_gold"), 10}});
    Page page(player);
    page.Draw();
    CHECK(page.window.Click("ui: hold row 1"));
    const std::string text = page.Draw();
    CHECK(Has(text, Name("commodity_gold") + " in your hold: to Delta Base"));
    const std::string says = Strip();
    CHECK(Has(says, "Sell 10 x " + Name("commodity_gold") + " at Delta Base (Delta) for 300 each, 3,000 in all."));
    CHECK(Has(says, "What you paid for this load is still being read."));
    CHECK(Has(says, "2 jumps from where you are (1,500 a jump): Beta > Gamma > Delta."));
    // It is what the map draws from now on, and it begins at no base.
    CHECK_EQ(page.On().routeGood, Good("commodity_gold"));
    CHECK_EQ(page.On().routeFrom, -1);
    CHECK_EQ(page.On().routeFromHere, System("Bb01"));
    CHECK_EQ(page.On().routeTo, Base("Dd01_01_Base"));
    CHECK_EQ(page.On().routeWay.size(), size_t(3));
    CHECK_EQ(page.On().routeOwner, static_cast<int>(ui::kTabRoutes));
    // The buttons are about the load too: there is no base it is bought at.
    CHECK_EQ(Said("ui: route button 'buy base' centre at "), std::string("(no such line)"));
    CHECK(page.window.Click("ui: route button 'sell base'"));
    CHECK_EQ(page.On().showBase, Base("Dd01_01_Base"));
    CHECK(page.window.Click("ui: route button 'commodity'"));
    CHECK_EQ(page.On().showGood, Good("commodity_gold"));
    CHECK(page.window.Click("ui: route button 'clear'"));
    CHECK_EQ(page.On().routeGood, -1);
    CHECK_EQ(page.On().routeFromHere, -1);
    CHECK(!Has(page.Draw(), "in your hold: to"));
}

TEST(page_hold_what_was_paid_is_said_where_the_log_knows_it)
{
    const Player player = Carrying("Bb01", {{Good("commodity_gold"), 10}});
    Page page(player);
    page.Draw();
    CHECK(page.window.Click("ui: hold row 1"));
    tv::data::History history;
    history.version = 1;
    page.window.frame.history = &history;
    page.Draw();
    CHECK(Has(Flat(page.window.Draw()), "What you paid for this load is not known."));
    fl::Ledger::GoodRecord record;
    record.good.index = Good("commodity_gold");
    record.held = 10;
    record.heldCost = 500.0;
    history.ledger.goods.push_back(record);
    history.version = 2;
    CHECK(Has(page.Draw(), "You paid about 500 for this load: a profit of about 2,500."));
    history.ledger.goods[0].heldCost = 3200.0;
    history.version = 3;
    CHECK(Has(page.Draw(), "You paid about 3,200 for this load: a loss of about 200."));
}

TEST(page_hold_all_who_take_it_in_place_of_the_routes)
{
    const Player player = Carrying("Bb01", {{Good("commodity_gold"), 10}});
    Page page(player);
    page.Draw();
    // On the button the pointer is told about the button, and not about the row under it as well.
    CHECK(page.window.PointAt("ui: hold 'All' button 1"));
    std::string text = Flat(page.window.Draw(60));
    CHECK(Has(text, "Every base that takes it"));
    CHECK(!Has(text, "Sell 10 x"));
    CHECK(page.window.PointAt("ui: hold row 1"));
    text = Flat(page.window.Draw(60));
    CHECK(Has(text, "Sell 10 x " + Name("commodity_gold") + " at Delta Base (Delta) for 300 each"));
    CHECK(page.window.Click("ui: hold 'All' button 1"));
    text = page.Draw();
    CHECK(Has(text, "4 bases take the 10 x " + Name("commodity_gold") + " in your hold"));
    CHECK(TableWith("Commodity") == nullptr);
    CHECK_EQ(Cut("Sell at"), std::string());
    size_t before = 0;
    for (const char* const base : {"Delta Base (Delta)", "Gamma Outpost (Gamma)", "Beta Station (Beta)", "Planet Alpha (Alpha)"}) {
        const size_t at = text.rfind(base);
        CHECK(at != std::string::npos && at > before);
        before = at;
    }
    // By jumps the one that is nearest comes first, and a press picks it.
    CHECK(page.window.Click("ui: routes: header 'Jumps'"));
    page.Draw();
    CHECK(Has(Said("ui: route listed buyer 1 | "), "Beta Station"));
    CHECK(page.window.Click("ui: buyer row 1"));
    CHECK_EQ(page.On().routeTo, Base("Bb01_01_Base"));
    CHECK(Has(Strip(), "It is in the system you are in, Beta."));
    CHECK(page.window.Click("ui: routes: header 'Brings'"));
    CHECK(page.window.Click("ui: 'Back to the routes' button"));
    text = page.Draw();
    CHECK(TableWith("Commodity") != nullptr);
    CHECK(!Has(text, "bases take the"));
    CHECK(Has(text, "in your hold: to Beta Station"));  // is still picked
}

TEST(page_hold_the_load_is_carried_on_with_every_save_and_let_go_of_once_it_is_sold)
{
    const Player begin = Carrying("Aa01", {{Good("commodity_gold"), 10}});
    Page page(begin);
    page.Draw();
    CHECK(page.window.Click("ui: hold row 1"));
    CHECK_EQ(page.On().routeTo, Base("Dd01_01_Base"));
    const size_t before = page.On().routeWay.size();
    // Another tab is up, as on the way.
    Player next = Carrying("Cc01", {{Good("commodity_gold"), 7}});
    page.Is(next);
    ui::KeepPickedRouteCurrent(page.window.frame);
    CHECK_EQ(page.On().routeFromHere, System("Cc01"));
    CHECK(page.On().routeWay.size() == 2 && before > 2);
    CHECK(Has(Strip(), "Sell 7 x " + Name("commodity_gold") + " at Delta Base (Delta) for 300 each, 2,100 in all."));
    CHECK(Has(Strip(), "1 jump from where you are: Gamma > Delta."));
    next = Carrying("Dd01", {{Good("commodity_gold"), 7}});
    next.pilot.base = Base("Dd01_01_Base");
    page.Is(next);
    ui::KeepPickedRouteCurrent(page.window.frame);
    CHECK(Has(Strip(), "You are docked there."));
    next = Carrying("Dd01", {});
    page.Is(next);
    ui::KeepPickedRouteCurrent(page.window.frame);
    CHECK_EQ(page.On().routeGood, -1);
    CHECK_EQ(page.On().routeTo, -1);
}

TEST(page_hold_says_why_nobody_takes_it)
{
    Player player = Carrying("Dd01", {{Good("commodity_engines"), 2}});
    player.known.bases[static_cast<size_t>(Base("Aa01_01_Base"))] = 0;
    {
        Page page(player);
        CHECK(Has(page.Draw(), "2 x " + Name("commodity_engines") + " | | Gamma Outpost (Gamma) | 700 | 1 | 1,400 | 1,400 | only one |"));
    }
    player.known.bases.assign(player.known.bases.size(), 0);
    player.known.bases[static_cast<size_t>(Base("Bb01_01_Base"))] = 1;
    {
        Page page(player);
        CHECK(Has(page.Draw(), "No base you know takes it"));
        // Asked for from elsewhere it is said in full, and there is a way back.
        page.window.frame.shared->showHold = Good("commodity_engines");
        CHECK(Has(page.Draw(), "2 x " + Name("commodity_engines") + " in your hold: no base you know takes it."));
        CHECK(page.window.Click("ui: 'Back to the routes' button"));
        CHECK(!Has(page.Draw(), "Back to the routes"));
    }
    player = Carrying("Dd01", {{Good("commodity_engines"), 2}});
    player.known.jumps.assign(player.known.jumps.size(), 0);
    Page page(player);
    CHECK(Has(page.Draw(), "No buyer with these settings"));
}

TEST(page_hold_items_leads_to_who_takes_it)
{
    const Player player = Carrying("Bb01", {{Good("commodity_gold"), 10}, {Good("test_gun_01"), 1}});
    {
        Page page(player, ui::DrawItems);
        page.window.frame.shared->showGood = Good("test_gun_01");
        page.Draw();
        CHECK_EQ(Said("ui: item 'Where to sell it' link centre at "), std::string("(no such line)"));
        page.window.frame.shared->showGood = Good("commodity_gold");
        CHECK(Has(page.Draw(), "In your hold: 10"));
        CHECK(page.window.Click("ui: item 'Where to sell it' link"));
        CHECK_EQ(page.On().showTab, static_cast<int>(ui::kTabRoutes));
        CHECK_EQ(page.On().showHold, Good("commodity_gold"));
    }
    Page page(player);
    page.window.frame.shared->showHold = Good("commodity_gold");
    CHECK(Has(page.Draw(), "4 bases take the 10 x"));
    CHECK_EQ(page.On().showHold, -1);
    page.window.frame.shared->showHold = Good("commodity_water");  // sold in the meantime
    page.Draw();
    CHECK_EQ(page.On().showHold, -1);
    // With the load gone there is nobody to list.
    const Player sold = Carrying("Bb01", {});
    page.Is(sold);
    CHECK(TableWith("Sell at") != nullptr);
    page.Draw();
    CHECK(TableWith("Commodity") != nullptr);
}

TEST(page_hold_the_map_draws_its_way_from_where_the_pilot_is)
{
    const Player player = Carrying("Bb01", {{Good("commodity_gold"), 10}});
    ui::PickNow was;
    was.kind = tv::data::KeptPick::Kind::Hold;
    was.good = Good("commodity_gold");
    was.to = Base("Dd01_01_Base");
    Page page(player, ui::DrawMap);
    page.window.frame.mapPicture = 1;
    page.window.frame.shared->waypoints.state = tv::live::WaypointsState::Ready;
    page.window.frame.shared->waypoints.system = fl::CreateId("Bb01");
    CHECK_EQ(ui::PickRouteAgain(page.window.frame, was), std::string());
    page.Draw();
    CHECK_EQ(Said("ui: map: route: "), Name("commodity_gold") + " aboard, Beta to Delta Base (Delta), 2 jumps: Beta > Gamma > Delta");
    page.window.frame.shared->waypoints.wish = tv::live::GameWaypoints::Wish::Nothing;
    CHECK(page.window.Click("ui: map: button 'Set waypoints'"));
    const tv::live::GameWaypoints& game = page.On().waypoints;
    CHECK(game.wish == tv::live::GameWaypoints::Wish::Set);
    std::string handed;
    for (const std::string& name : game.list.names)
        handed += (handed.empty() ? "" : " ") + name;
    CHECK_EQ(handed, std::string("Bb01_to_Cc01 Cc01_to_Dd01_hole Dd01_docking_ring"));
    CHECK(page.On().waypointsFirst.empty());
    // Flown off it since that save was made: there is nothing to begin with.
    page.window.frame.shared->waypoints.system = fl::CreateId("Aa01");
    page.Draw();
    CHECK_EQ(Said("ui: map: the waypoints' button is grey: "), std::string("This way begins where the game last saved, and does not go through the system you are in."));
}
