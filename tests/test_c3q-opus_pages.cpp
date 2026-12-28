// c3q-opus: what the last fixes to the pages left to be said wrongly. Each of these is expected to fail until that
// is put right. See page_window.h for how a page is drawn here.
#include "testing.h"

#include <algorithm>
#include <cstdio>
#include <string>
#include <vector>

#include "fldata/flhash.h"
#include "page_window.h"
#include "plugin/data/game_data.h"
#include "plugin/data/memory.h"
#include "plugin/ui/tab_icons.h"
#include "plugin/ui/ui_common.h"

namespace {

using namespace pages;
using tv::data::History;

int Version()
{
    static int versions = 70000;
    return ++versions;
}

History Saves(int count)
{
    History history;
    history.version = Version();
    history.career = 0;
    history.careers = 1;
    for (int i = 0; i < count; ++i) {
        History::Moment moment;
        moment.file = "AutoSave.fl";
        moment.savedAt = 1000u + static_cast<uint64_t>(i);
        moment.written = "2026-12-26 19:0" + std::to_string(i % 10);
        moment.secondsPlayed = 600.0 * i;
        moment.credits = 1000.0 * i;
        moment.career = 0;
        moment.onLine = true;
        history.moments.push_back(moment);
        history.line.push_back(i);
    }
    history.standing.assign(Mini().factions.factions.size(), std::vector<double>(static_cast<size_t>(count), 0.0));
    history.ledger.last = history.moments.back().credits;
    history.ledger.seconds = history.moments.back().secondsPlayed;
    return history;
}

fl::Place At(const fl::Catalog& catalog, const char* base)
{
    const int at = Mini().universe.FindBase(base);
    return catalog.At(Mini().universe.bases[static_cast<size_t>(at)].system, at);
}

}  // namespace

// What was picked up cost nothing, and that is no estimate.
TEST(c3q_opus_log_what_was_picked_up_was_not_paid_for)
{
    const fl::Catalog catalog(Mini());
    History history = Saves(3);
    fl::Ledger::Run run;
    run.good = catalog.Good(fl::CreateId("commodity_gold"));
    run.to = At(catalog, "Dd01_01_Base");
    run.origin = fl::Ledger::Run::Origin::PickedUp;
    run.units = 30;
    run.earned = 10500.0;
    run.trips = 1;
    run.seconds = 3600.0;
    run.addsUp = false;
    history.ledger.runs = {run};
    Window window(ui::DrawLog, 800.0f, 700.0f);
    window.frame.history = &history;
    window.Draw();
    CHECK(window.Click("ui: log: view 'Ledger'"));
    window.Draw();
    std::string tip;
    ImGuiContext& g = *ImGui::GetCurrentContext();
    for (int i = 0; i < g.Tables.GetMapSize(); ++i) {
        const ImGuiTable* const table = g.Tables.TryGetMapData(i);
        if (table == nullptr || table->LastFrameActive != g.FrameCount || std::string(ImGui::TableGetColumnName(table, 0)) != "Goods")
            continue;
        ImGui::GetIO().AddMousePosEvent(table->Columns[3].WorkMaxX - 4.0f, table->OuterRect.Max.y - 8.0f);
        const std::string text = Flat(window.Draw(30));
        const size_t at = text.find("Paid ");
        tip = at == std::string::npos ? text : text.substr(at, 70);
        break;
    }
    std::printf("    %s\n", tip.c_str());
    CHECK(Has(tip, "sold for about 10,500"));
    CHECK(!Has(tip, "Paid about 0"));
}

// Items: only the bases the pilot has been to are looked at. That none of THEM sells a good is not that none does.
TEST(c3q_opus_items_no_base_is_only_no_base_you_know)
{
    fl::Known known = KnownFrom(Mini().universe, "four-systems.fl");
    known.bases[static_cast<size_t>(Mini().universe.FindBase("Aa01_01_Base"))] = 0;  // the one that sells the gold
    Window window(ui::DrawItems, 800.0f, 600.0f);
    window.frame.known = window.frame.visited = &known;
    window.Draw();
    window.frame.shared->showGood = Mini().goods.FindGood("commodity_gold");
    const std::string text = Flat(window.Draw());
    const size_t at = text.find("Sold at");
    std::printf("    %s\n", at == std::string::npos ? "(not there)" : text.substr(at, 160).c_str());
    CHECK(Has(text, "Sold at 0 bases"));
    CHECK(!Has(text, "No base has it for sale."));  // Planet Alpha has
}

// Log, gone back on: what was only done at a base is left out of that list when there is nothing to tell of it. Then
// "the flight below" is another flight than the one the clock was asked about.
TEST(c3q_opus_log_the_flight_below_is_the_one_that_is_meant)
{
    const fl::Catalog catalog(Mini());
    History history = Saves(6);
    history.line = {0, 1};
    const auto flown = [&](int first, int last, const char* from, const char* to) {
        fl::Flight flight;
        flight.first = first;
        flight.last = last;
        flight.from = At(catalog, from);
        flight.to = At(catalog, to);
        flight.seconds = 600.0;
        return flight;
    };
    history.flights = {flown(0, 1, "Aa01_01_Base", "Bb01_01_Base")};
    History::OffLine off;
    off.from = 0;
    off.moments = {2, 3, 4, 5};
    fl::Flight idle = flown(2, 3, "Bb01_01_Base", "Bb01_01_Base");
    idle.state = fl::Flight::State::OnBase;
    off.flights = {flown(0, 2, "Aa01_01_Base", "Bb01_01_Base"), idle, flown(3, 5, "Bb01_01_Base", "Aa01_01_Base")};
    off.flights[2].againstClock = true;
    history.offLine = {off};
    history.flightsOffLine = 2;
    // By the clock save 4 is after save 2 (19:02, where the flight below ended) and before save 3.
    history.moments[2].written = "2026-12-26 19:02";
    history.moments[3].written = "2026-12-26 23:03";
    history.moments[4].written = "2026-12-26 20:10";
    history.moments[5].written = "2026-12-26 20:35";
    history.moments[4].againstClock = true;
    Window window(ui::DrawLog, 800.0f, 700.0f);
    window.frame.history = &history;
    window.Draw();
    if (Said("ui: log: back flight 1: ") == "(no such line)")
        CHECK(window.Click("ui: log: gone back on"));
    window.Draw();
    const std::string newest = Said("ui: log: back flight 1: "), below = Said("ui: log: back flight 2: ");
    CHECK(window.PointAt("ui: log: back flight 1"));
    window.Draw(60);
    const std::string tip = Said("ui: log: tooltip of back flight 1: ");
    std::printf("    %s\n    %s\n    %s\n", newest.c_str(), below.c_str(), tip.c_str());
    CHECK(!(Has(tip, "before the flight below") && Has(below, "2026-12-26 19:02")));  // 20:35 is not before 19:02
}

// A station the story has closed: Black Market, Reputation and Trade Routes say so. Stations and Items, where one
// looks a station or a seller up, list it like any other.
TEST(c3q_opus_a_station_the_story_has_closed_is_said_to_be_on_its_own_page)
{
    Player player = Now("log-last.fl");
    const int beta = Mini().universe.FindBase("Bb01_01_Base");
    player.pilot.closedBases.assign(Mini().universe.bases.size(), 0);
    player.pilot.closedBases[static_cast<size_t>(beta)] = 1;
    std::string station, item;
    {
        Window window(ui::DrawStations, 800.0f, 600.0f);
        window.frame.known = window.frame.visited = &player.known;
        window.frame.pilot = &player.pilot;
        window.Draw();
        window.frame.shared->showBase = beta;
        station = Flat(window.Draw());
    }
    {
        Window window(ui::DrawItems, 800.0f, 600.0f);
        window.frame.known = window.frame.visited = &player.known;
        window.frame.pilot = &player.pilot;
        window.Draw();
        window.frame.shared->showGood = Mini().goods.FindGood("commodity_water");
        item = Flat(window.Draw());
    }
    std::printf("    Stations: %s\n    Items: %s\n", station.substr(0, 400).c_str(), item.substr(0, 400).c_str());
    CHECK(Has(station, "closed"));
    CHECK(Has(item, "closed"));
}

// A pilot who has landed on one base: no setting brings a route up, because a route needs two. The page every new
// player sees first has to say that, and not send them to the settings.
TEST(c3q_opus_routes_with_one_base_known_say_what_is_missing)
{
    Player player = Now("log-last.fl");
    const int alpha = Mini().universe.FindBase("Aa01_01_Base");
    std::fill(player.known.bases.begin(), player.known.bases.end(), static_cast<char>(0));
    player.known.bases[static_cast<size_t>(alpha)] = 1;
    std::string one;
    {
        Window window(ui::DrawTradeRoutes, 1000.0f, 600.0f);
        window.frame.known = window.frame.visited = &player.known;
        window.frame.pilot = &player.pilot;
        one = Flat(window.Draw());
    }
    std::printf("    %s\n", one.substr(0, 500).c_str());
    CHECK(!Has(one, "Nothing worth carrying"));

    // And without any save at all.
    fl::Known nothing;
    nothing.bases.assign(player.known.bases.size(), 0);
    nothing.systems.assign(player.known.systems.size(), 0);
    Window empty(ui::DrawTradeRoutes, 1000.0f, 600.0f);
    empty.frame.known = &nothing;
    const std::string none = Flat(empty.Draw());
    std::printf("    %s\n", none.substr(0, 500).c_str());
    CHECK(!Has(none, "with these settings"));
}
