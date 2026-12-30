// What the pages say of the bases no ship of a player can land at (fldata/landing.h): Items and Stations have them
// with the reason, the Map leaves out what nothing leads to, and Trade Routes, Black Market and Reputation send nobody
// there. See page_window.h for how a page is drawn here, and test_landing.cpp for the rule and the three bases.
#include "testing.h"

#include <algorithm>
#include <cstdio>
#include <string>
#include <vector>

#include "fldata/landing.h"
#include "fldata/repplan.h"
#include "page_window.h"
#include "plugin/ui/black_market_model.h"
#include "plugin/ui/ui_common.h"

namespace {

using namespace pages;

const std::string kMoorings = "Player ships cannot land here: there are only moorings, for transports and other big ships.";
const std::string kNoWayIn = "Nothing in space leads here.";

// A pilot nobody minds and who may be anywhere. (Trade Routes keeps where it looks from one window to the next: so it
// is left looking everywhere.)
Player Anybody()
{
    Player player = Now("four-systems.fl");
    player.pilot.standing.clear();
    player.pilot.system = player.pilot.base = -1;
    return player;
}

int Base(const char* nickname) { return Mini().universe.FindBase(nickname); }

// A pilot the story has brought to one of them, Delta Hideout: docked there, and it is among the places they have been to.
Player InTheHideout()
{
    Player player = Now("four-systems.fl");
    player.pilot.standing.clear();
    player.pilot.base = Base("Dd01_02_Base");
    player.pilot.system = Mini().universe.bases[static_cast<size_t>(player.pilot.base)].system;
    player.known.bases[static_cast<size_t>(player.pilot.base)] = 1;
    return player;
}

// How far down the list of an item's page a base stands; below zero if it is not in it by that name.
float Down(const char* kind, const char* name)
{
    float x = 0.0f, y = -1.0f;
    return Window::PlaceOf(std::string("ui: ") + kind + " '" + name, &x, &y) ? y : -1.0f;
}

// All the log has said since it was last emptied, one after the other.
std::string All()
{
    std::string all;
    for (const std::string& line : stand_ins::Logged())
        all += line + "\n";
    return all;
}

bool NamesOneOfThem(const std::string& text)
{
    for (const char* const name : {"Beta Miner", "Gamma Wreck", "Delta Hideout"})
        if (const size_t at = text.find(name); at != std::string::npos) {
            std::printf("    names %s: ...%s\n", name, text.substr(at < 90 ? 0 : at - 90, 180).c_str());
            return true;
        }
    return false;
}

// What the Map says when that system is pointed at.
std::string MapSays(const char* system, const fl::Situation* pilot, const fl::Known* known, const fl::Known* visited)
{
    Window window(ui::DrawMap, 900.0f, 700.0f);
    window.frame.known = known;
    window.frame.visited = visited;
    window.frame.pilot = pilot;
    window.Draw();
    float x = 0.0f, y = 0.0f;
    CHECK_EQ(std::sscanf(Said(std::string("ui: map: '") + system + "' centre at ").c_str(), "%f, %f", &x, &y), 2);
    ImGui::GetIO().AddMousePosEvent(x, y);
    window.Draw();
    CHECK(Said(std::string("ui: map: pointing at '") + system + "': ") != "(no such line)");
    return Said("ui: map: says of it: ");
}

}  // namespace

TEST(page_landing_items_have_the_reason)
{
    const Player player = Now("four-systems.fl");
    for (const bool save : {false, true}) {
        Window window(ui::DrawItems, 1000.0f, 600.0f);
        window.frame.visited = &player.known;
        window.frame.pilot = save ? &player.pilot : nullptr;
        window.Draw();
        window.frame.shared->showGood = Mini().goods.FindGood("commodity_gold");
        CHECK(Has(Flat(window.Draw()), "Bought, but not sold, at 6 bases (3 where you cannot land)"));  // all are listed, and counted
        const auto tip = [&](const std::string& row) {
            CHECK(window.PointAt(row));
            const std::string text = Flat(window.Draw(60));
            ImGui::GetIO().AddMousePosEvent(-1.0f, -1.0f);
            window.Draw(2);
            return text;
        };
        CHECK(Has(tip("ui: buyer 'Beta Miner' (out of reach)"), kMoorings));
        CHECK(Has(tip("ui: buyer 'Gamma Wreck' (out of reach)"), kNoWayIn));
        CHECK(Has(tip("ui: buyer 'Delta Hideout' (out of reach)"), kNoWayIn));
        const std::string open = tip("ui: buyer 'Gamma Outpost'");
        CHECK(!Has(open, "land here") && !Has(open, "leads here"));
        window.frame.shared->showGood = Mini().goods.FindGood("commodity_water");
        CHECK(Has(Flat(window.Draw()), "Sold at 3 bases (2 where you cannot land)"));
        CHECK(Has(tip("ui: seller 'Beta Miner' (out of reach)"), kMoorings));
    }
}

// The cheapest and the best payer are of no use where nobody can land: such bases stand after the others, each part of the
// list by its price.
TEST(page_landing_items_list_them_last)
{
    const Player player = Anybody();
    Window window(ui::DrawItems, 1000.0f, 600.0f);
    window.frame.visited = &player.known;
    window.frame.pilot = &player.pilot;
    window.Draw();
    const auto order = [&](const char* good, const char* kind, const std::vector<std::string>& names) {
        window.frame.shared->showGood = Mini().goods.FindGood(good);
        window.Draw();
        float above = 0.0f;
        for (const std::string& name : names) {
            const float y = Down(kind, name.c_str());
            if (y <= above)
                std::printf("    %s of %s: '%s is at %.0f, the one before at %.0f\n", kind, good, name.c_str(), y, above);
            CHECK(y > above);
            above = y;
        }
    };
    order("commodity_gold", "buyer",
          {"Delta Base'", "Gamma Outpost'", "Beta Station'", "Beta Miner' (out of reach)", "Gamma Wreck' (out of reach)", "Delta Hideout' (out of reach)"});
    order("commodity_water", "seller", {"Beta Station'", "Beta Miner' (out of reach)", "Gamma Wreck' (out of reach)"});
    // Nor does a price of the living market bring one of them to the front.
    const int gold = Mini().goods.FindGood("commodity_gold");
    const fl::AskedPrices living({{Base("Dd01_02_Base"), gold, 9000.0}, {Base("Bb01_01_Base"), gold, 202.0}});
    window.frame.asked = &living;
    ++window.frame.askedVersion;
    order("commodity_gold", "buyer",
          {"Delta Base'", "Beta Station'", "Gamma Outpost'", "Delta Hideout' (out of reach)", "Beta Miner' (out of reach)", "Gamma Wreck' (out of reach)"});
}

// The base the pilot is docked in is within reach whatever leads there: neither grey nor with a reason why they could not land.
TEST(page_landing_items_the_base_the_pilot_is_docked_in)
{
    const Player player = InTheHideout();
    for (const bool everything : {false, true}) {
        Window window(ui::DrawItems, 1000.0f, 600.0f);
        window.frame.known = everything ? nullptr : &player.known;
        window.frame.visited = &player.known;
        window.frame.pilot = &player.pilot;
        window.Draw();
        window.frame.shared->showGood = Mini().goods.FindGood("commodity_gold");
        window.Draw();
        CHECK(Down("buyer", "Delta Hideout' (out of reach)") < 0.0f);
        CHECK(Down("buyer", "Delta Hideout'") > 0.0f && Down("buyer", "Delta Hideout'") < Down("buyer", "Delta Base'"));  // it pays best
        if (everything)
            CHECK(Down("buyer", "Gamma Wreck' (out of reach)") > Down("buyer", "Beta Station'"));  // the others as ever
        CHECK(window.PointAt("ui: buyer 'Delta Hideout'"));
        const std::string text = Flat(window.Draw(60));
        CHECK(Has(text, everything ? " (2 where you cannot land)" : " bases") && Has(text, "where you cannot land") == everything);
        CHECK(Has(text, "Delta Hideout (Delta)") && !Has(text, "leads here") && !Has(text, "land here"));
    }
}

// Every other page with the pilot docked at such a base. (The Map is below: it has the base then. The Log counts it: test_pages_log.cpp.)
TEST(page_landing_other_pages_with_the_pilot_docked_at_one)
{
    const Player player = InTheHideout();
    {   // Stations: a fact about the place beside another, in grey as on the Map, and no warning
        Window window(ui::DrawStations, 1000.0f, 600.0f);
        window.frame.known = window.frame.visited = &player.known;
        window.frame.pilot = &player.pilot;
        window.Draw();
        window.frame.shared->showBase = player.pilot.base;
        const std::string text = Flat(window.Draw());
        CHECK(Has(text, "You are docked here.") && Has(text, kNoWayIn));
        CHECK_EQ(CornersOf(tv::style::Bad, 0.0f, 0.0f, 1000.0f, 600.0f), 0);
    }
    {
        Player anywhere = InTheHideout();
        anywhere.pilot.system = -1;  // so that it looks everywhere, and goes on doing so: see Anybody
        Window window(ui::DrawTradeRoutes, 1000.0f, 900.0f);
        window.frame.visited = &anywhere.known;
        window.frame.pilot = &anywhere.pilot;
        const std::string text = Flat(window.Draw());
        CHECK(Has(text, "Gold") && !NamesOneOfThem(text) && !NamesOneOfThem(All()));
    }
    {
        Window window(ui::DrawBlackMarket, 1000.0f, 900.0f);
        window.frame.visited = &player.known;
        window.frame.pilot = &player.pilot;
        window.frame.patrols = &MiniPatrols();
        std::string text = Flat(window.Draw());
        CHECK(window.Click("ui: black market: row 'Gold'"));
        text += Flat(window.Draw());
        CHECK(Has(All(), "row 'Planet Alpha > Gamma Outpost'"));
        CHECK(!NamesOneOfThem(text) && !NamesOneOfThem(All()));
    }
    {
        static fl::RepRules rules;
        fl::LoadRepRules(Mini().files.dataDir, Mini().factions, Mini().universe, &rules);
        Window window(ui::DrawReputation, 1000.0f, 900.0f);
        window.frame.visited = &player.known;
        window.frame.pilot = &player.pilot;
        window.frame.repRules = &rules;
        window.Draw();
        window.frame.shared->showFaction = Mini().factions.Find("li_p_grp");
        const std::string text = Flat(window.Draw());
        CHECK(Has(All(), "ui: reputation: way "));  // there are ways on it
        CHECK(!NamesOneOfThem(text) && !NamesOneOfThem(All()));
    }
}

// What is for sale where the pilot is docked can be carried out of it, though nothing leads back there.
TEST(page_landing_a_route_begins_where_the_pilot_is_docked)
{
    Player player = InTheHideout();
    player.pilot.base = Base("Cc01_02_Base");  // Gamma Wreck, which sells water
    player.pilot.system = Mini().universe.bases[static_cast<size_t>(player.pilot.base)].system;
    player.known.bases[static_cast<size_t>(player.pilot.base)] = 1;
    {
        Window window(ui::DrawTradeRoutes, 1000.0f, 900.0f);
        window.frame.known = window.frame.visited = &player.known;
        window.frame.pilot = &player.pilot;
        std::string text = Flat(window.Draw());
        CHECK(Has(text, "Gamma Wreck") && !Has(text, "Nothing worth carrying"));
        // There and back is another matter, and the page says why it has nothing.
        CHECK(window.Click("ui: 'Round trip' box"));
        text = Flat(window.Draw());
        CHECK(Has(text, "Nothing in space leads to Gamma Wreck. No round trip comes back to it.") && !Has(text, "Nothing worth carrying"));
        window.frame.tabFrames = 0;
        window.Draw();
        CHECK(window.Click("ui: 'Round trip' box"));  // as it was: the page keeps it
        // They pick the way out, and it stays picked when they have left with the load.
        window.Draw();
        CHECK(window.Click("ui: route row 1"));
        CHECK(window.frame.shared->routeGood >= 0);
        player.pilot.base = -1;
        ++window.frame.knownVersion;
        window.Draw();
        CHECK(window.frame.shared->routeGood >= 0);
        // Not once they do not know the place. And the page looks everywhere again: see Anybody.
        player.pilot.system = -1;
        player.known.bases[static_cast<size_t>(Base("Cc01_02_Base"))] = 0;
        ++window.frame.knownVersion;
        window.Draw();
        CHECK_EQ(window.frame.shared->routeGood, -1);
    }

    // The same with contraband: gold, for next to nothing there.
    fl::Index index = Mini();
    for (fl::MarketGood& line : index.markets.bases[static_cast<size_t>(Base("Cc01_02_Base"))].goods) {
        line.sells = true;
        line.multiplier = 0.1;
    }
    const auto says = [&] {
        const sm::Asker asker = sm::MakeAsker(index, &MiniPatrols(), &player.known, &player.pilot);
        const int gold = index.goods.FindGood("commodity_gold");
        fl::RunOffer run, none;
        CHECK(sm::FindRun(asker, gold, Base("Cc01_02_Base"), Base("Aa01_01_Base"), &run));
        CHECK(!sm::FindRun(asker, gold, Base("Aa01_01_Base"), Base("Cc01_02_Base"), &none));
        std::string words;
        for (const sm::Phrase& phrase : sm::RunWords(asker, run))
            words += phrase.text + "\n";
        return words;
    };
    player.known.bases[static_cast<size_t>(Base("Cc01_02_Base"))] = 1;
    player.pilot.base = Base("Cc01_02_Base");
    CHECK(!Has(says(), "Nothing in space leads"));
    player.pilot.base = -1;  // they have left, and cannot fetch another load
    CHECK(Has(says(), "Nothing in space leads to Gamma Wreck."));
}

TEST(page_landing_stations_say_it_under_the_name)
{
    const Player player = Now("four-systems.fl");
    const auto page = [&](const char* base) {
        Window window(ui::DrawStations, 1000.0f, 600.0f);
        window.frame.visited = &player.known;
        window.frame.pilot = &player.pilot;
        window.Draw();
        CHECK(Has(Said("ui: stations: "), "7 bases listed"));
        window.frame.shared->showBase = Base(base);
        const std::string text = Flat(window.Draw());
        const size_t at = text.find("Market");
        CHECK(at != std::string::npos);
        return text.substr(0, at) + Said("ui: station '" + Mini().baseNames[static_cast<size_t>(Base(base))] + "' header: ");
    };
    const auto twice = [](const std::string& text, const std::string& what) { return Has(text, what) && text.find(what) != text.rfind(what); };  // drawn, and in the log
    CHECK(twice(page("Bb01_02_Base"), kMoorings));
    CHECK(twice(page("Cc01_02_Base"), kNoWayIn));
    CHECK(twice(page("Dd01_02_Base"), kNoWayIn));
    for (const char* const base : {"Aa01_01_Base", "Bb01_01_Base", "Cc01_01_Base", "Dd01_01_Base"}) {
        const std::string text = page(base);
        CHECK(!Has(text, "land here") && !Has(text, "leads here"));
    }
}

TEST(page_landing_map_leaves_out_what_nothing_leads_to)
{
    Player player = Now("four-systems.fl");
    std::string beta = MapSays("Beta", &player.pilot, nullptr, &player.known);
    CHECK(Has(beta, "Beta Station") && Has(beta, "Beta Miner"));
    CHECK(Has(beta, "Player ships cannot land at Beta Miner: there are only moorings, for transports and other big ships."));
    CHECK(!Has(MapSays("Gamma", &player.pilot, nullptr, &player.known), "Gamma Wreck"));
    std::string delta = MapSays("Delta", &player.pilot, nullptr, &player.known);
    CHECK(Has(delta, "Delta Base") && !Has(delta, "Delta Hideout"));
    CHECK(!Has(MapSays("Delta", nullptr, nullptr, nullptr), "Delta Hideout"));  // nor without a save

    // One the pilot has been to, or is at now, is no secret and is always there.
    player.known.bases[static_cast<size_t>(Base("Dd01_02_Base"))] = 1;
    for (const fl::Known* const known : {static_cast<const fl::Known*>(nullptr), static_cast<const fl::Known*>(&player.known)}) {
        delta = MapSays("Delta", &player.pilot, known, &player.known);
        CHECK(Has(delta, "Delta Hideout"));
        CHECK(Has(delta, "Nothing in space leads to Delta Hideout."));
    }
    player.known.bases[static_cast<size_t>(Base("Dd01_02_Base"))] = 0;
    player.pilot.base = Base("Dd01_02_Base");
    CHECK(Has(MapSays("Delta", &player.pilot, nullptr, &player.known), "Delta Hideout"));
}

// Where all there is was left out, the page does not say that there is nothing.
TEST(page_landing_map_of_a_system_with_nothing_to_land_on)
{
    static fl::Index index;  // the page keeps hold of it
    index = Mini();
    const auto says = [&] {
        static int versions = 5000;
        Window window(ui::DrawMap, 900.0f, 700.0f);
        window.frame.index = &index;
        window.frame.knownVersion = ++versions;
        window.Draw();
        float x = 0.0f, y = 0.0f;
        CHECK_EQ(std::sscanf(Said("ui: map: 'Delta' centre at ").c_str(), "%f, %f", &x, &y), 2);
        ImGui::GetIO().AddMousePosEvent(x, y);
        window.Draw();
        return Said("ui: map: says of it: ");
    };
    index.universe.bases[static_cast<size_t>(Base("Dd01_01_Base"))].system = index.universe.FindSystem("Aa01");
    CHECK(Has(says(), "There is no base to land on here."));
    index.universe.bases[static_cast<size_t>(Base("Dd01_02_Base"))].system = index.universe.FindSystem("Aa01");
    CHECK(Has(says(), "There is no base here."));
}

// Two bases of one name in a system are named once.
TEST(page_landing_map_names_each_once)
{
    static fl::Index index;  // the page keeps hold of it
    index = Mini();
    const size_t wreck = static_cast<size_t>(Base("Cc01_02_Base"));
    index.universe.bases[wreck].system = index.universe.FindSystem("Bb01");
    index.universe.bases[wreck].docks = index.universe.bases[static_cast<size_t>(Base("Bb01_02_Base"))].docks;
    index.baseNames[wreck] = "Beta Miner";
    Window window(ui::DrawMap, 900.0f, 700.0f);
    window.frame.index = &index;
    window.Draw();
    float x = 0.0f, y = 0.0f;
    CHECK_EQ(std::sscanf(Said("ui: map: 'Beta' centre at ").c_str(), "%f, %f", &x, &y), 2);
    ImGui::GetIO().AddMousePosEvent(x, y);
    window.Draw();
    CHECK(Has(Said("ui: map: pointing at 'Beta': "), "3 bases"));
    CHECK(Has(Said("ui: map: says of it: "), "cannot land at Beta Miner: "));
}

TEST(page_landing_nothing_to_fly_ends_there)
{
    const Player player = Anybody();
    for (const bool save : {false, true}) {
        const fl::Situation* const pilot = save ? &player.pilot : nullptr;
        {
            Window window(ui::DrawTradeRoutes, 1000.0f, 900.0f);
            window.frame.visited = &player.known;
            window.frame.pilot = pilot;
            const std::string text = Flat(window.Draw());
            CHECK(Has(text, "Gold") && !NamesOneOfThem(text) && !NamesOneOfThem(All()));
        }
        {
            Window window(ui::DrawBlackMarket, 1000.0f, 900.0f);
            window.frame.visited = &player.known;
            window.frame.pilot = pilot;
            window.frame.patrols = &MiniPatrols();
            std::string text = Flat(window.Draw());
            CHECK(window.Click("ui: black market: row 'Gold'"));
            text += Flat(window.Draw());
            CHECK(Has(Said("ui: black market: shows "), "good 'Gold'"));
            CHECK(Has(All(), "row 'Planet Alpha > Gamma Outpost'"));  // the names in the list are in the log, not in the text
            CHECK(!NamesOneOfThem(text) && !NamesOneOfThem(All()));
        }
    }
}

// A route picked while another ship was flown: the page lets go of it once the pilot's ship cannot land for it.
TEST(page_landing_a_picked_route_goes_with_the_ship)
{
    static fl::Index index;
    index = Mini();
    const Player player = Anybody();
    CHECK(player.pilot.ship >= 0);
    Window window(ui::DrawTradeRoutes, 1000.0f, 900.0f);
    window.frame.index = &index;
    window.frame.visited = &player.known;
    window.frame.pilot = &player.pilot;
    window.Draw();
    CHECK(window.Click("ui: route row 1"));
    CHECK(window.frame.shared->routeGood >= 0);
    index.goods.ships[static_cast<size_t>(player.pilot.ship)].docks = fl::Dock::MoorMedium;
    ++window.frame.knownVersion;
    window.Draw();
    CHECK_EQ(window.frame.shared->routeGood, -1);
}
