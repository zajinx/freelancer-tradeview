// The Map, Trade Routes and Reputation (src/plugin/ui/map_tab.cpp, trade_routes_tab.cpp, reputation_tab.cpp), and
// what every page says of a base's owners (ui_common.cpp). See page_window.h for how a page is drawn here.
#include "testing.h"

#include <algorithm>
#include <cmath>
#include <cstdio>
#include <string>
#include <vector>

#include "fldata/routes.h"
#include "page_window.h"
#include "plugin/data/memory.h"
#include "plugin/ui/ui_common.h"

namespace {

using namespace pages;
using tv::data::History;

int Base(const char* nickname) { return Mini().universe.FindBase(nickname); }

int Letters(const std::string& text)
{
    int letters = 0;
    for (const char c : text)
        letters += c != ' ';
    return letters;
}

// What stands under the map, in a window with no room beside it. `corners` is how many the letters in the colour of
// a warning have: four for each that got into the window.
std::string UnderTheMap(float width, bool smuggled, bool closed, int* corners)
{
    Player player = Now("four-systems.fl");
    if (closed)
        player.pilot.closedJumps.assign(Mini().universe.jumps.size(), 1);
    Window window(ui::DrawMap, width, 420.0f);
    window.frame.known = window.frame.visited = &player.known;
    window.frame.pilot = &player.pilot;
    ui::Shared& shared = *window.frame.shared;
    shared.routeGood = Mini().goods.FindGood("commodity_gold");
    shared.routeFrom = Base("Aa01_01_Base");
    shared.routeTo = Base("Dd01_01_Base");
    shared.routeOwner = smuggled ? ui::kTabBlackMarket : ui::kTabRoutes;
    shared.routeNote = smuggled ? "the quietest way" : "";
    const std::string text = window.Draw();
    float wide = 0.0f, high = 0.0f, x = 0.0f, y = 0.0f;
    CHECK_EQ(std::sscanf(Said("ui: map: laid out ").c_str(), "%fx%f at %f, %f", &wide, &high, &x, &y), 4);
    CHECK(wide > width * 0.9f);  // nothing beside it
    int all = 0;
    ColoursIn(0.0f, y + high + 1.0f, width, 420.0f, &all);
    *corners = 0;
    for (const ImDrawList* const list : ImGui::GetDrawData()->CmdLists)
        for (const ImDrawVert& corner : list->VtxBuffer)
            *corners += corner.pos.y > y + high + 1.0f && corner.pos.x >= 0.0f && corner.pos.x <= width && corner.col == ImGui::ColorConvertFloat4ToU32(tv::style::Warning);
    CHECK(all > *corners);  // the route's own line is there too
    return text;
}

}  // namespace

// The warnings about a route are in the window whole, however narrow it is and however long the route's line.
TEST(page_map_the_warnings_stay_in_a_narrow_window)
{
    const std::string run = "smuggling run", shut = "through a connection that is closed to you";
    int corners = 0;
    std::string text = UnderTheMap(1000.0f, true, true, &corners);  // room for all of it
    CHECK(Has(text, run) && Has(text, shut));
    CHECK_EQ(corners, 4 * Letters(run + shut));
    text = UnderTheMap(430.0f, true, true, &corners);
    CHECK_EQ(corners, 4 * Letters(run + shut));
    CHECK(Has(text, "Gold, Planet Alpha (Alpha) to Delta Base (Delta)"));
    // Too narrow even for a line of their own: what does not fit ends in dots, and the pointer has it whole.
    text = UnderTheMap(300.0f, true, true, &corners);
    CHECK(corners > 4 * Letters(run + "through a conn") && corners < 4 * Letters(run + shut));
    CHECK(Has(text, shut));
    UnderTheMap(560.0f, true, false, &corners);
    CHECK_EQ(corners, 4 * Letters(run));
    UnderTheMap(430.0f, false, false, &corners);
    CHECK_EQ(corners, 0);
}

// A faction's name leads to Reputation only where that has something to show: without a save game it has not.
TEST(page_reputation_leads_nowhere_without_a_pilot)
{
    const Player player = Now("log-last.fl");
    Window window(ui::DrawReputation, 800.0f, 600.0f);
    CHECK(!ui::LeadsSomewhere(window.frame, ui::Leads::Faction, 0));
    window.frame.pilot = &player.pilot;
    CHECK(ui::LeadsSomewhere(window.frame, ui::Leads::Faction, 0));
    CHECK(!ui::LeadsSomewhere(window.frame, ui::Leads::Faction, static_cast<int>(Mini().factionNames.size())));

    // Nor is anything left to happen by itself when a save is read later.
    window.frame.pilot = nullptr;
    window.frame.shared->showFaction = 1;
    CHECK(Has(Flat(window.Draw()), "No save game was found, so how the factions regard you is not known. This page fills once the game has saved."));
    CHECK_EQ(window.frame.shared->showFaction, -1);
}

// However many saves there are, the chart of a standing draws no more dots than can be told apart.
TEST(page_reputation_chart_of_thousands_of_saves)
{
    const auto corners = [](int saves) {
        const Player player = Now("log-last.fl");
        History history;
        static int versions = 9000;
        history.version = ++versions;
        history.career = 0;
        history.careers = 1;
        history.standing.assign(Mini().factions.factions.size(), std::vector<double>());
        for (int i = 0; i < saves; ++i) {
            History::Moment moment;
            moment.file = "AutoSave.fl";
            moment.savedAt = 1000u + static_cast<uint64_t>(i);
            moment.secondsPlayed = 60.0 * i;
            moment.career = 0;
            moment.onLine = true;
            history.moments.push_back(moment);
            history.line.push_back(i);
            for (std::vector<double>& standing : history.standing)
                standing.push_back(0.8 * std::sin(i * 0.004) + 0.05 * std::sin(i * 0.3));
        }
        Window window(ui::DrawReputation, 800.0f, 600.0f);
        window.frame.known = window.frame.visited = &player.known;
        window.frame.pilot = &player.pilot;
        window.frame.history = &history;
        window.Draw();
        CHECK(Has(Said("ui: reputation: chart: "), ", " + std::to_string(saves) + " saves over "));
        float x = 0.0f, y = 0.0f;
        CHECK(Window::PlaceOf("ui: reputation: chart's newest point", &x, &y));
        CHECK(Has(ColoursIn(x - 5.0f, y - 5.0f, x + 6.0f, y + 6.0f), "accent"));
        return ImGui::GetDrawData()->TotalVtxCount;
    };
    const int few = corners(10), many = corners(5000);
    std::printf("    the page has %d corners with 10 saves and %d with 5,000\n", few, many);
    CHECK(many - few < 5000 * 12);  // the line takes 4 for each save, a dot 50
}

// A standing a hair above the mark is not written as the mark beside "neutral", nor one that is too low for a
// purchase as what is asked for.
TEST(page_words_about_a_base_s_owners_a_hair_from_a_mark)
{
    Player player = Now("log-last.fl");
    Window window(ui::DrawTradeRoutes, 800.0f, 600.0f);
    window.frame.pilot = &player.pilot;
    const int alpha = Base("Aa01_01_Base");
    const auto owner = [&](double standing) {
        player.pilot.standing["li_n_grp"] = standing;
        return ui::OwnerLine(window.frame, alpha);
    };
    CHECK_EQ(owner(-0.5999), std::string("Owned by Alpha Navy, neutral to you (-0.599)."));
    CHECK_EQ(owner(-0.6), std::string("Owned by Alpha Navy, hostile to you (-0.60)."));
    CHECK_EQ(owner(0.5999), std::string("Owned by Alpha Navy, neutral to you (0.599)."));
    CHECK_EQ(owner(0.25), std::string("Owned by Alpha Navy, neutral to you (0.25)."));

    fl::MarketGood line;
    line.good = Mini().goods.FindGood("commodity_gold");
    line.minRep = 0.4;
    const auto refusal = [&](double standing) {
        player.pilot.standing["li_n_grp"] = standing;
        return ui::RefusalText(window.frame, alpha, line);
    };
    CHECK_EQ(refusal(0.25), std::string("Needs standing 0.40 with Alpha Navy; yours is 0.25."));
    CHECK_EQ(refusal(0.3975), std::string("Needs standing 0.40 with Alpha Navy; yours is 0.397."));
    CHECK_EQ(refusal(0.39996), std::string("Needs standing 0.40 with Alpha Navy; yours is 0.399."));
    CHECK_EQ(refusal(0.41), std::string());
}

namespace {

// The header of a column of the table that is up: a press on it sorts by it.
bool PressHeader(Window& window, const std::string& column)
{
    ImGuiContext& g = *ImGui::GetCurrentContext();
    for (int i = 0; i < g.Tables.GetMapSize(); ++i) {
        const ImGuiTable* const table = g.Tables.TryGetMapData(i);
        if (table == nullptr || table->LastFrameActive != g.FrameCount)
            continue;
        for (int c = 0; c < table->ColumnsCount; ++c)
            if (table->Columns[c].IsVisibleX && column == ImGui::TableGetColumnName(table, c)) {
                window.ClickAt(table->Columns[c].WorkMinX + 4.0f, table->OuterRect.Min.y + 6.0f);
                return true;
            }
    }
    return false;
}

}  // namespace

// The column the list is sorted by never gives way, however narrow the window: neither the order of the rows nor
// the arrow in the header would tell what they are sorted by.
TEST(page_trade_routes_what_it_is_sorted_by_stays)
{
    const Player player = Now("four-systems.fl");
    Window window(ui::DrawTradeRoutes, 1000.0f, 600.0f);
    window.frame.known = window.frame.visited = &player.known;
    window.Draw();
    const auto gone = [&window](float width) {
        ImGui::GetIO().DisplaySize.x = width;
        window.frame.tabFrames = 0;
        const std::string order = "ui: trade routes sorted by column ", sorted = Said(order);
        stand_ins::Logged().clear();
        stand_ins::Logged().push_back(order + sorted);
        window.Draw();
        std::string line;
        for (const std::string& one : stand_ins::Logged())
            if (Has(one, "ui: routes") && Has(one, "left out: "))
                line = one;
        return Has(line, "left out: ") ? line.substr(line.find("left out: ") + 10) : "(no such line)";
    };
    const auto order = [](fl::RouteColumn column) { return Has(Said("ui: trade routes sorted by column "), std::to_string(static_cast<int>(column)) + " downwards"); };
    CHECK_EQ(gone(1000.0f), std::string("none"));
    // As narrow as it takes for the prices and the units to give way to the names.
    float narrow = 640.0f;
    while (narrow > 200.0f && !Has(gone(narrow), "Units"))
        narrow -= 10.0f;
    std::printf("    in a window of %.0f pixels there is no room for: %s\n", narrow, gone(narrow).c_str());
    CHECK_EQ(gone(narrow).substr(0, 20), std::string("Price, Price , Units"));

    gone(1000.0f);
    CHECK(PressHeader(window, "Units") && order(fl::RouteColumn::Units));
    CHECK(Has(gone(narrow), "Price, Price ") && !Has(gone(narrow), "Units"));
    CHECK(order(fl::RouteColumn::Units));  // still
    gone(1000.0f);
    CHECK(PressHeader(window, "Price") && order(fl::RouteColumn::BuyPrice));
    const std::string left = gone(narrow);
    CHECK(!Has(left, "Price,") && Has(left, "Price "));  // what the buyer pays is gone, what the seller asks is there
    CHECK(order(fl::RouteColumn::BuyPrice));
}

namespace {

// How the table of Trade Routes shares its room out, as the page tells it.
struct Sharing {
    int there = 0, all = 0, cut = -1;
    bool shortNames = false;  // the bases stand without their systems
    std::string gone;
};
Sharing SharingOf(Window& window)
{
    window.frame.tabFrames = 0;
    stand_ins::Logged().clear();
    window.Draw();
    Sharing sharing;
    for (const std::string& line : stand_ins::Logged()) {
        const size_t at = line.find(" columns in "), counted = line.rfind(": ", at);
        if (line.find("ui: routes") != 0 || at == std::string::npos)
            continue;
        CHECK_EQ(std::sscanf(line.c_str() + counted, ": %d of %d columns in %*f pixels, %d of them cut", &sharing.there, &sharing.all, &sharing.cut), 3);
        sharing.shortNames = Has(line, "bases without their systems");
        sharing.gone = line.substr(line.find("left out: ") + 10);
    }
    return sharing;
}

// A pilot who can go anywhere between the made-up bases and pay for what they carry.
Player SomebodyWithMoney()
{
    Player player = Now("log-last.fl");
    for (const fl::Faction& faction : Mini().factions.factions)
        player.pilot.standing[faction.nickname] = 0.1;
    player.pilot.money = 100000.0;
    return player;
}

}  // namespace

// No column of Trade Routes goes while there would be room for all of them if the bases stood without their systems, which
// the pointer has. So the first thing to give way in a window made narrower are the systems, and once a column has gone too,
// no window narrower than that has them all again.
TEST(page_trade_routes_the_systems_give_way_before_any_column)
{
    const Player player = SomebodyWithMoney();
    Window window(ui::DrawTradeRoutes, 1400.0f, 600.0f);
    window.frame.known = window.frame.visited = &player.known;
    window.frame.pilot = &player.pilot;
    window.Draw();
    for (const bool both : {false, true}) {
        CHECK_EQ(SharingOf(window).all, both ? 11 : 10);
        int whole = 0, named = 0, fewer = 0;
        for (float width = 1400.0f; width >= 660.0f; width -= 4.0f) {
            ImGui::GetIO().DisplaySize.x = width;
            const Sharing sharing = SharingOf(window);
            const bool all = sharing.there == sharing.all;
            if (all && fewer > 0)
                testing::Fail(__FILE__, __LINE__, "a window of " + std::to_string(static_cast<int>(width)) + " has every column, and " + std::to_string(fewer) + " wider ones had not");
            CHECK(!all || sharing.shortNames || named == 0);  // nor do the systems come back
            CHECK_EQ(sharing.cut, 0);
            ++(!all ? fewer : sharing.shortNames ? named : whole);
        }
        std::printf("    %s: every column with the systems in %d windows, every column without them in %d, fewer columns in %d\n", both ? "round trips" : "routes", whole, named, fewer);
        CHECK(whole > 0 && named > 0 && (fewer > 0 || !both));
        ImGui::GetIO().DisplaySize.x = 1400.0f;
        SharingOf(window);  // where the box is now
        CHECK(window.Click("ui: 'Round trip' box"));  // on, and off again: the page keeps the tick
    }
}

// The same in the window as it opens on a screen of 1920 by 1080, with bases whose names are longer and longer: whoever has been to
// such bases has as many columns there as anybody.
TEST(page_trade_routes_long_names_take_no_column_away)
{
    const Player player = SomebodyWithMoney();
    static fl::Index index;  // the page keeps hold of it
    int whole = 0, named = 0;
    for (size_t letters = 12; letters <= 28; ++letters) {
        index = Mini();
        for (std::string& name : index.baseNames)
            name = (name + " Freeport and Mining Station").substr(0, letters);
        Window window(ui::DrawTradeRoutes, ui::kWindowWidth, ui::kWindowHeight);
        window.frame.index = &index;
        window.frame.known = window.frame.visited = &player.known;
        window.frame.pilot = &player.pilot;
        window.Draw();
        for (const bool both : {false, true}) {
            const Sharing sharing = SharingOf(window);
            if (both && sharing.there < sharing.all)
                testing::Fail(__FILE__, __LINE__, "with names of " + std::to_string(letters) + " letters these are gone: " + sharing.gone);
            CHECK_EQ(sharing.there, both ? 11 : 10);
            CHECK_EQ(sharing.cut, 0);
            ++(sharing.shortNames ? named : whole);
            CHECK(window.Click("ui: 'Round trip' box"));
        }
    }
    std::printf("    with the systems %d times, without them %d times\n", whole, named);
    CHECK(whole > 0 && named > 0);
    index = Mini();
}

// The top of a base's page: whose it is, by its mission where no system's file has it; nothing where the game names
// nobody; and that it is not known only where a file could not be read.
TEST(page_stations_whose_a_base_is)
{
    const Player player = Now("log-last.fl");
    const int beta = Base("Bb01_01_Base"), gamma = Base("Cc01_01_Base");
    static fl::Index index;  // the page keeps hold of it
    static fl::Lore lore;
    index = Mini();
    const auto top = [&](int base, const fl::Lore* from) {
        Window window(ui::DrawStations, 1000.0f, 600.0f);
        window.frame.index = &index;
        window.frame.pilot = &player.pilot;
        window.frame.lore = from;
        window.Draw();
        window.frame.shared->showBase = base;
        const std::string text = Flat(window.Draw());
        const size_t at = text.find("Market");
        CHECK(at != std::string::npos);
        return text.substr(0, at);
    };
    const auto linked = [] {
        float x = 0.0f, y = 0.0f;
        return Window::PlaceOf("ui: station header: owner 'Alpha Navy'", &x, &y);
    };
    CHECK(Has(top(beta, nullptr), "Owned by ") && Has(top(beta, nullptr), " to you ("));
    CHECK(Has(top(gamma, nullptr), "Owner unknown."));  // a faction that is not in the game's list

    fl::Base& base = index.universe.bases[static_cast<size_t>(beta)];
    base.owner.clear();
    base.idsInfo = 0;
    base.doors.clear();
    index.baseOwner[static_cast<size_t>(beta)] = -1;
    const std::string nobody = top(beta, &lore);
    CHECK(Has(nobody, "Beta Station") && !Has(nobody, "Owne"));
    CHECK_EQ(Said("ui: station 'Beta Station' header: "), std::string("(no owner named)"));

    fl::StoryBase story;
    story.base = "bb01_01_base";
    story.faction = "li_n_grp";
    lore.storyBases.push_back(story);
    // A name that leads somewhere is drawn by hand: it is in the page's line in the log, not in the record of the text.
    const std::string byMission = "Owned by Alpha Navy. (by its mission)", header = "ui: station 'Beta Station' header: ";
    CHECK(Has(top(beta, &lore), "Owned by "));
    CHECK_EQ(Said(header), byMission);  // and no standing: the mission decides how they take the pilot
    CHECK(linked());
    fl::Faction& navy = index.factions.factions[static_cast<size_t>(index.factions.Find("li_n_grp"))];
    navy.story = true;
    CHECK(Has(top(beta, &lore), "Owned by Alpha Navy") && !linked());
    CHECK_EQ(Said(header), byMission);
    navy.story = false;

    lore.storyBases.clear();
    lore.missionsRead = false;
    CHECK(Has(top(beta, &lore), "Owner unknown."));
    lore.missionsRead = true;
    index.universe.systems[static_cast<size_t>(base.system)].read = false;
    CHECK(Has(top(beta, &lore), "Owner unknown."));
    index = Mini();
}

// The log says where a row is only if a press there is on it. In a low window the lists are cut at one row after another.
TEST(page_lists_tell_only_of_what_can_be_pressed)
{
    Player player = Now("log-last.fl");  // with money for a few routes, and nobody at odds with them
    for (const fl::Faction& faction : Mini().factions.factions)
        player.pilot.standing[faction.nickname] = 0.1;
    player.pilot.money = 100000.0;
    const auto look = [&](void (*page)(const ui::Frame&), const std::vector<std::string>& kinds, int good, int base) {
        int places = 0, hidden = 0;
        size_t most = 0, least = 1000;
        for (float height = 90.0f; height <= 500.0f; height += 3.0f) {  // lower than the window gets: the made-up lists are short
            Window window(page, 800.0f, height);
            window.frame.pilot = &player.pilot;
            window.Draw();
            window.frame.shared->showGood = good;
            window.frame.shared->showBase = base;
            stand_ins::Logged().clear();
            window.frame.tabFrames = 0;
            window.Draw();
            const std::vector<std::string> logged = stand_ins::Logged();
            size_t here = 0;
            for (const std::string& line : logged)
                for (const std::string& kind : kinds) {
                    const size_t at = line.find(" centre at ");
                    float x = 0.0f, y = 0.0f;
                    if (line.find(kind) != 0 || at == std::string::npos || std::sscanf(line.c_str() + at, " centre at %f, %f", &x, &y) != 2)
                        continue;
                    ++places;
                    ++here;
                    ImGui::GetIO().AddMousePosEvent(x, y);
                    window.Draw(2);
                    const ImGuiContext& g = *ImGui::GetCurrentContext();
                    const ImGuiWindow* const under = g.HoveredWindow;
                    if (under == nullptr || g.HoveredIdPreviousFrame == 0 || y < under->InnerClipRect.Min.y - 0.5f || y > under->InnerClipRect.Max.y + 0.5f) {
                        ++hidden;
                        std::printf("    %.0f high: nothing is at the place of %s\n", height, line.c_str());
                    }
                }
            most = std::max(most, here);
            least = std::min(least, here);
        }
        std::printf("    %s...: %d places, %zu to %zu at a height, %d of them out of sight\n", kinds[0].c_str(), places, least, most, hidden);
        CHECK_EQ(hidden, 0);
        CHECK(places > 100 && least < most);
    };
    look(ui::DrawStations, {"ui: station row '", "ui: market row '"}, -1, Base("Aa01_01_Base"));
    look(ui::DrawItems, {"ui: seller '", "ui: buyer '"}, Mini().goods.FindGood("commodity_gold"), -1);
    look(ui::DrawTradeRoutes, {"ui: route row ", "ui: picked row"}, -1, -1);
}

// The boxes to type a name into: while there is something in one, a cross at its end empties it and leaves the keyboard there.
TEST(page_the_boxes_for_a_name_can_be_emptied)
{
    const Player player = Now("log-last.fl");
    const struct { void (*page)(const ui::Frame&); const char* box; const char* list; } pages[] = {
        {ui::DrawItems, "ui: item search box", "ui: items: "},
        {ui::DrawStations, "ui: station filter box", "ui: stations: "},
        {ui::DrawReputation, "ui: reputation: filter box", "ui: reputation: list: "},
    };
    for (const auto& one : pages) {
        Window window(one.page, 1000.0f, 600.0f);
        window.frame.pilot = &player.pilot;
        window.Draw();
        const std::string all = Said(one.list);
        CHECK_EQ(Said("ui: cross that empties the box"), std::string("(no such line)"));
        CHECK(window.Click(one.box));
        ImGui::GetIO().AddInputCharactersUTF8("gol");
        window.Draw();
        const std::string some = Said(one.list);
        CHECK(some != all && Has(some, "'gol'"));
        CHECK(ImGui::GetIO().WantTextInput);
        CHECK(window.Click("ui: cross that empties the box"));
        CHECK_EQ(Said(one.list), all);
        CHECK(ImGui::GetIO().WantTextInput);
        ImGui::GetIO().AddInputCharactersUTF8("a");
        window.Draw();
        CHECK(Has(Said(one.list), "'a'"));
        CHECK(window.Click("ui: cross that empties the box"));  // what is in a box outlives the test
        CHECK_EQ(Said(one.list), all);
    }
}
