// c3q-opus: what the pages Trade Routes, Stations, Items, Map and Log say, and what they still show in the smallest
// window, once the findings of c3q-opus and c3q-fable are put right. See page_window.h for how a page is drawn here.
#include "testing.h"

#include <algorithm>
#include <cstdio>
#include <string>
#include <vector>

#include <filesystem>
#include <utility>

#include "fldata/flhash.h"
#include "fulldata.h"
#include "page_window.h"
#include "plugin/data/memory.h"
#include "plugin/ui/fit.h"
#include "plugin/ui/head_line.h"
#include "plugin/ui/ui_common.h"

namespace {

using namespace pages;
using tv::data::History;

const std::string kNoSave = "No save game was found, so nothing counts as visited yet.";
const std::string kEverything = " To see everything instead, set show = all in TradeView.ini.";
const std::string kOnAServer = " In multiplayer the server keeps your pilot and no save comes: ";  // test_multiplayer.cpp has the rest

int Base(const char* nickname) { return Mini().universe.FindBase(nickname); }

// What a player knows who has no save, or a save and no landing.
fl::Known Nothing()
{
    fl::Known known = KnownFrom(Mini().universe, "four-systems.fl");
    std::fill(known.bases.begin(), known.bases.end(), static_cast<char>(0));
    std::fill(known.systems.begin(), known.systems.end(), static_cast<char>(0));
    return known;
}

// All lines of the log that begin like that, one after the other.
std::string AllSaid(const std::string& beginning)
{
    std::string all;
    for (const std::string& line : stand_ins::Logged())
        if (line.compare(0, beginning.size(), beginning) == 0)
            all += line.substr(beginning.size()) + "\n";
    return all;
}

// Has the list be of round trips, or of single ones: the page keeps what was ticked last.
void ListRoundTrips(Window* window, bool both)
{
    window->frame.tabFrames = 0;
    window->Draw();
    if (Has(Said("ui: trade routes: "), " round trips ") != both) {
        CHECK(window->Click("ui: 'Round trip' box"));
        window->Draw();
    }
    CHECK_EQ(Has(Said("ui: trade routes: "), " round trips "), both);
}

// A pilot with this much money, with whom nobody is at odds, docked at Planet Alpha.
Player Trader(double money)
{
    Player player = Now("log-last.fl");
    for (const fl::Faction& faction : Mini().factions.factions)
        player.pilot.standing[faction.nickname] = 0.1;
    player.pilot.money = money;
    return player;
}

const ImGuiTable* TableBeginningWith(const char* firstColumn)
{
    ImGuiContext& g = *ImGui::GetCurrentContext();
    for (int i = 0; i < g.Tables.GetMapSize(); ++i) {
        ImGuiTable* const table = g.Tables.TryGetMapData(i);
        if (table != nullptr && table->LastFrameActive == g.FrameCount && std::string(ImGui::TableGetColumnName(table, 0)) == firstColumn)
            return table;
    }
    return nullptr;
}

History SomeSaves(int count)
{
    static int versions = 71000;
    History history;
    history.version = ++versions;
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

fl::Place PlaceAt(const fl::Catalog& catalog, const char* base)
{
    return catalog.At(Mini().universe.bases[static_cast<size_t>(Base(base))].system, Base(base));
}

}  // namespace

// Without a save each page begins with the same sentence, the one above the tabs, and goes on with what comes of it there.
TEST(c3q_opus_without_a_save_every_page_says_the_same)
{
    const fl::Known nothing = Nothing();
    const auto page = [&](void (*draw)(const ui::Frame&)) {
        Window window(draw, 1000.0f, 600.0f);
        const History none;
        window.frame.known = &nothing;
        if (draw == ui::DrawLog)
            window.frame.history = &none;
        return Flat(window.Draw());
    };
    CHECK(Has(page(ui::DrawTradeRoutes), kNoSave + " A route needs two bases you have landed on." + kOnAServer));
    CHECK(Has(page(ui::DrawStations), kNoSave + " The bases you land on are listed here once the game has saved."));
    CHECK(Has(page(ui::DrawItems), kNoSave + " What the bases you land on trade is listed here once the game has saved."));
    page(ui::DrawMap);
    CHECK(Has(Said("ui: map: says of no system: "), kNoSave + " The systems you have been to light up here."));
    CHECK(Has(page(ui::DrawLog), kNoSave + " The log starts when the game first saves."));
    CHECK(!Has(page(ui::DrawItems), "Nothing matches."));
}

// With a save it is not the save that is missing: what can be done about it is said, and no setting is blamed.
TEST(c3q_opus_an_empty_list_has_its_true_reason)
{
    Player player = Trader(5000.0);
    const auto routes = [&] {
        Window window(ui::DrawTradeRoutes, 1000.0f, 600.0f);
        window.frame.known = window.frame.visited = &player.known;
        window.frame.pilot = &player.pilot;
        const std::string text = Flat(window.Draw());
        CHECK(!Has(text, "Nothing worth carrying") && !Has(text, "Look anywhere"));
        return text;
    };
    std::fill(player.known.bases.begin(), player.known.bases.end(), static_cast<char>(0));
    CHECK(Has(routes(), "You have not landed anywhere yet. A route needs two bases you have landed on." + kEverything));
    player.known.bases[static_cast<size_t>(Base("Aa01_01_Base"))] = 1;
    CHECK(Has(routes(), "You have landed on one base so far, and a route needs two." + kEverything));
    // The same for a pilot who has no credits either: two bases are needed first.
    player.pilot.money = 0.0;
    CHECK(Has(routes(), "You have landed on one base so far, and a route needs two."));
    player.pilot.money = 5000.0;

    // Two bases that have nothing for each other are not a matter of the settings either.
    fl::Index index = Mini();
    index.markets.bases[static_cast<size_t>(Base("Bb01_01_Base"))].goods.clear();
    player.known.bases[static_cast<size_t>(Base("Bb01_01_Base"))] = 1;
    {
        Window window(ui::DrawTradeRoutes, 1000.0f, 600.0f);
        window.frame.index = &index;
        window.frame.known = window.frame.visited = &player.known;
        window.frame.pilot = &player.pilot;
        CHECK(Has(Flat(window.Draw()), "Between the 2 bases you have landed on there is nothing worth carrying." + kEverything));
    }

    // Items and Stations: nowhere landed, and a name that nothing listed has.
    const auto of = [&](void (*draw)(const ui::Frame&), const fl::Known* known, const char* typed, const char* box) {
        Window window(draw, 1000.0f, 600.0f);
        window.frame.known = known;
        window.frame.visited = &player.known;
        window.frame.pilot = &player.pilot;
        window.Draw();
        if (*typed != '\0') {
            CHECK(window.Click(box));
            ImGui::GetIO().AddInputCharactersUTF8(typed);
        }
        const std::string text = Flat(window.Draw());
        for (const char* letter = typed; *letter != '\0'; ++letter) {  // the page keeps what was typed
            ImGui::GetIO().AddKeyEvent(ImGuiKey_Backspace, true);
            window.Draw(2);
            ImGui::GetIO().AddKeyEvent(ImGuiKey_Backspace, false);
            window.Draw(2);
        }
        return text;
    };
    const fl::Known nothing = Nothing(), some = KnownFrom(Mini().universe, "four-systems.fl");
    CHECK(Has(of(ui::DrawItems, &nothing, "", ""), "You have not landed anywhere yet. What the bases you land on trade is listed here once the game has saved."));
    CHECK(Has(of(ui::DrawStations, &nothing, "", ""), "You have not landed anywhere yet. The bases you land on are listed here once the game has saved."));
    CHECK(Has(of(ui::DrawItems, &some, "zzz", "ui: item search box"), "Nothing that the bases you have been to trade has that in its name."));
    CHECK(Has(of(ui::DrawItems, nullptr, "zzz", "ui: item search box"), "Nothing has that in its name."));
    CHECK(Has(of(ui::DrawStations, &some, "zzz", "ui: station filter box"), "No base you have been to has that in its name."));
    CHECK(Has(of(ui::DrawStations, nullptr, "zzz", "ui: station filter box"), "No base has that in its name."));
}

// Items: whose bases are meant is said; with everything shown it is all of them.
TEST(c3q_opus_items_says_which_bases_do_not_sell_it)
{
    fl::Known known = KnownFrom(Mini().universe, "four-systems.fl");
    known.bases[static_cast<size_t>(Base("Aa01_01_Base"))] = 0;  // the one that sells the gold
    fl::Index index = Mini();
    for (fl::MarketGood& line : index.markets.bases[static_cast<size_t>(Base("Aa01_01_Base"))].goods)
        if (line.good == Mini().goods.FindGood("commodity_gold"))
            line.sells = false;
    const auto gold = [&](const fl::Index& of, const fl::Known* listed) {
        Window window(ui::DrawItems, 800.0f, 600.0f);
        window.frame.index = &of;
        window.frame.known = listed;
        window.frame.visited = &known;
        window.Draw();
        window.frame.shared->showGood = Mini().goods.FindGood("commodity_gold");
        return Flat(window.Draw());
    };
    CHECK(Has(gold(Mini(), &known), "No base you have been to has it for sale."));
    const std::string all = gold(index, nullptr);
    CHECK(Has(all, "No base has it for sale.") && !Has(all, "you have been to"));
}

// Those who want a cargo and are no buyers: said with the words of the Black Market page.
TEST(c3q_opus_robbers_are_not_called_buyers)
{
    const Player player = Trader(100000.0);
    std::string item, routes;
    {
        Window window(ui::DrawItems, 1000.0f, 700.0f);
        window.frame.known = window.frame.visited = &player.known;
        window.frame.pilot = &player.pilot;
        window.Draw();
        window.frame.shared->showGood = Mini().goods.FindGood("commodity_gold");
        window.Draw();
        item = Said("ui: item 'Gold' scans: ");
    }
    CHECK(Has(item, "Robbers want it for themselves: ") && Has(item, "Bandits") && Has(item, "Anglers"));
    CHECK(!Has(item, "Sought by"));
    {
        Window window(ui::DrawTradeRoutes, 1000.0f, 600.0f);
        window.frame.known = window.frame.visited = &player.known;
        window.frame.pilot = &player.pilot;
        window.frame.patrols = &MiniPatrols();
        ListRoundTrips(&window, false);
        for (int row = 1; row <= 3; ++row)
            window.Click("ui: route row " + std::to_string(row));
        routes = AllSaid("ui: route says: ");
    }
    CHECK(Has(routes, "Robbers want it for themselves: Anglers in Beta."));
    CHECK(!Has(routes, "Wanted by"));
}

// A station the story has closed: the words of the other pages, on its own page, in the rows of Items, and on the Map.
TEST(c3q_opus_what_the_story_has_closed_is_said_where_it_is_looked_up)
{
    Player player = Trader(5000.0);
    const int alpha = Base("Aa01_01_Base"), beta = Base("Bb01_01_Base");
    const std::string there = "It is closed by the story for now: you cannot dock there.", inside = "It is closed by the story for now: once you have left, you cannot dock again.";
    const auto station = [&](int base) {
        Window window(ui::DrawStations, 1000.0f, 600.0f);
        window.frame.known = window.frame.visited = &player.known;
        window.frame.pilot = &player.pilot;
        window.Draw();
        window.frame.shared->showBase = base;
        return Flat(window.Draw());
    };
    const auto map = [&] {
        Window window(ui::DrawMap, 800.0f, 600.0f);
        window.frame.known = window.frame.visited = &player.known;
        window.frame.pilot = &player.pilot;
        window.Draw();
        for (float y = 20.0f; y < 580.0f; y += 7.0f)
            for (float x = 10.0f; x < 560.0f; x += 7.0f) {
                ImGui::GetIO().AddMousePosEvent(x, y);
                window.Draw(1);
                if (Said("ui: map: pointing at 'Beta': ") != "(no such line)")
                    return Said("ui: map: says of it: ");
            }
        return std::string("(Beta was not found)");
    };
    CHECK(!Has(station(beta), "closed"));
    const std::string open = map();
    CHECK(Has(open, "Click to see its bases in Stations.") && !Has(open, "Press ") && !Has(open, "closed"));

    player.pilot.closedBases.assign(Mini().universe.bases.size(), 0);
    player.pilot.closedBases[static_cast<size_t>(alpha)] = player.pilot.closedBases[static_cast<size_t>(beta)] = 1;
    CHECK(Has(station(beta), there));
    CHECK(Has(station(alpha), inside));  // the pilot is docked there
    CHECK(Has(map(), "The story has closed Beta Station for now."));
    Window window(ui::DrawItems, 1000.0f, 600.0f);
    window.frame.known = window.frame.visited = &player.known;
    window.frame.pilot = &player.pilot;
    window.Draw();
    window.frame.shared->showGood = Mini().goods.FindGood("commodity_water");
    const std::string item = Flat(window.Draw());
    CHECK(Has(item, "closed for now"));
    CHECK(window.PointAt("ui: seller 'Beta Station' (out of reach)"));
    CHECK(Has(Flat(window.Draw(60)), there));
}

// The ledger: what "about" means is said before the first row that has it, each row has it once, and "Goods traded",
// which adds up the same figures, has it too. What is sure has none.
TEST(c3q_opus_log_a_guess_is_marked_once_and_explained_before_it)
{
    const fl::Catalog catalog(Mini());
    History history = SomeSaves(3);
    fl::Ledger::Run run;
    run.good = catalog.Good(fl::CreateId("commodity_gold"));
    run.from = PlaceAt(catalog, "Aa01_01_Base");
    run.to = PlaceAt(catalog, "Dd01_01_Base");
    run.units = 30;
    run.spent = 3000.0;
    run.earned = 10500.0;
    run.trips = 1;
    run.seconds = 3600.0;
    run.addsUp = false;
    fl::Ledger::GoodRecord gold;
    gold.good = run.good;
    gold.bought = gold.sold = 30;
    gold.spent = 3000.0;
    gold.earned = 10500.0;
    const auto ledger = [&] {
        history.version = SomeSaves(1).version;
        Window window(ui::DrawLog, 800.0f, 900.0f);
        window.frame.history = &history;
        window.Draw();
        CHECK(window.Click("ui: log: view 'Ledger'"));
        const std::string text = Flat(window.Draw());
        const size_t at = text.find("Best runs");
        return at == std::string::npos ? text : text.substr(at);
    };
    const std::string means = "Where it says \"about\", the saves do not show for certain where it was traded, or for how much.";
    history.ledger.runs = {run};
    history.ledger.goods = {gold};
    const std::string guess = ledger();
    std::printf("    %s\n", guess.c_str());
    CHECK(guess.find(means) < guess.find("| Goods"));
    CHECK(Has(guess, "| about +7,500 | 7,500 |"));
    CHECK(!Has(guess, "probably"));
    const size_t traded = guess.find("Goods traded");
    CHECK(traded != std::string::npos && Has(guess.substr(traded == std::string::npos ? 0 : traded), "about +7,500"));
    CHECK(traded != std::string::npos && Has(guess.substr(traded == std::string::npos ? 0 : traded), "Where it says \"about\", the profit is an estimate."));

    history.ledger.runs[0].addsUp = true;
    CHECK(!Has(ledger(), "about"));
}

// The Log: a flight's amount is its own result, without what was bought where it ended for the way on. Its colour goes
// by the same, and the pointer has the part that is left out.
TEST(c3q_opus_log_a_flights_amount_is_its_own_result)
{
    const fl::Catalog catalog(Mini());
    History history = SomeSaves(3);
    const auto flown = [&](int first, const char* from, const char* to, double credits, double onward) {
        fl::Flight flight;
        flight.first = first;
        flight.last = first + 1;
        flight.from = PlaceAt(catalog, from);
        flight.to = PlaceAt(catalog, to);
        flight.seconds = 600.0;
        flight.credits = credits;
        flight.boughtToGoOn = onward;
        return flight;
    };
    // The newer one has sold for 24,079 and bought for 38,599; the older one has lost 500 and spent nothing.
    history.flights = {flown(0, "Bb01_01_Base", "Aa01_01_Base", -500.0, 0.0), flown(1, "Aa01_01_Base", "Bb01_01_Base", -14520.0, -38599.0)};
    Window window(ui::DrawLog, 704.0f, 431.0f);
    window.frame.history = &history;
    window.Draw();
    if (Said("ui: log: flight 1: ") == "(no such line)")
        CHECK(window.Click("ui: log: view 'Flights'"));
    window.Draw();
    const std::string newest = Said("ui: log: flight 1: "), older = Said("ui: log: flight 2: ");
    std::printf("    %s\n    %s\n", newest.c_str(), older.c_str());
    CHECK(Has(newest, "+24,079, for the way on -38,599"));
    CHECK(Has(older, "-500") && !Has(older, "for the way on"));
    const auto colour = [](const char* what) {
        float x = 0.0f, y = 0.0f;
        return Window::PlaceOf(what, &x, &y) ? ColoursIn(x - 15.0f, y - 7.0f, x + 15.0f, y + 7.0f) : std::string("(no such place)");
    };
    CHECK_EQ(colour("ui: log: flight 1 credits"), std::string("good"));
    CHECK_EQ(colour("ui: log: flight 2 credits"), std::string("text"));
    CHECK(window.PointAt("ui: log: flight 1"));
    const std::string tip = "Not in it: what was bought at Beta Station for the way on, -38,599. With that the flight comes to -14,520.";
    CHECK(Has(Flat(window.Draw(60)), tip));
    CHECK_EQ(Said("ui: log: tooltip of flight 1: "), tip);
    // Opened, the flight says it in a line of its own.
    CHECK(window.Click("ui: log: flight 1"));
    CHECK(!Has(Flat(window.Draw(60)), tip));
    CHECK(window.Click("ui: log: flight 1"));
}

// An estimate says so in the list too. The word is drawn by itself, dim: the font of the figures has no letters, and a word in it
// is not seen. (It was so once: the line in the log file was right, and the column had the bare figure.)
TEST(c3q_opus_log_an_amount_that_is_an_estimate_says_about)
{
    const fl::Catalog catalog(Mini());
    History history = SomeSaves(3);
    fl::Flight flight;
    flight.first = 0;
    flight.last = 1;
    flight.from = PlaceAt(catalog, "Aa01_01_Base");
    flight.to = PlaceAt(catalog, "Bb01_01_Base");
    flight.seconds = 600.0;
    flight.credits = -200.0;
    flight.boughtToGoOn = -2000.0;
    for (const bool known : {true, false}) {
        flight.onwardIsKnown = known;
        history.flights = {flight};
        Window window(ui::DrawLog, 704.0f, 431.0f);
        window.frame.history = &history;
        window.Draw();
        if (Said("ui: log: flight 1: ") == "(no such line)")
            CHECK(window.Click("ui: log: view 'Flights'"));
        window.Draw();
        CHECK(Has(Said("ui: log: flight 1: "), known ? "| +1,800, for the way on -2,000" : "| about +1,800, for the way on about -2,000"));
        float x = 0.0f, y = 0.0f;
        CHECK(Window::PlaceOf("ui: log: flight 1 credits", &x, &y));
        CHECK_EQ(ColoursIn(x - 66.0f, y - 7.0f, x + 30.0f, y + 7.0f), std::string(known ? "good" : "dim good"));
    }
}

// A flight at whose end goods were sold, old guns went and new ones came: -3,900 in all, and 3,400 of that for the way on.
// With `onward` false the new guns were bought before it left, and nothing is left out.
fl::Flight FlightWithNewGuns(bool onward)
{
    const fl::Catalog catalog(Mini());
    fl::Flight flight;
    flight.first = 0;
    flight.last = 1;
    flight.from = PlaceAt(catalog, "Aa01_01_Base");
    flight.to = PlaceAt(catalog, "Bb01_01_Base");
    flight.seconds = 600.0;
    const auto happened = [&](fl::EventKind kind, bool atEnd, const char* what, int count, double credits, fl::Ware ware) {
        fl::Event event;
        event.kind = kind;
        event.when = atEnd ? fl::When::AtEnd : fl::When::AtStart;
        event.place = atEnd ? flight.to : flight.from;
        event.what.name = what;
        event.count = event.traded = count;
        event.credits = credits;
        event.money = fl::Money::Estimated;
        event.ware = ware;
        flight.events.push_back(event);
        flight.credits += credits;
    };
    happened(fl::EventKind::Bought, false, "Flare", 10, -1500.0, fl::Ware::Supplies);
    happened(fl::EventKind::Removed, onward, "Old Gun", 2, 600.0, fl::Ware::Equipment);
    happened(fl::EventKind::Fitted, onward, "New Gun", 2, -4000.0, fl::Ware::Equipment);
    happened(fl::EventKind::Sold, true, "Water", 10, 1000.0, fl::Ware::Commodity);
    if (onward) {
        flight.boughtToGoOn = -3400.0;
        flight.onwardIsKnown = false;
        flight.onwardTradedIn = true;
    }
    return flight;
}

// The newest flight of a history: what it says at the pointer while it is folded, and then unfolded.
struct Unfolded {
    std::string line, pointed;
    std::vector<std::string> says;
    int widest = 0, room = 0;  // how far its lines reach, of how far they may
    int dim = 0;               // the letters drawn dim between its own line and the first heading under it
};

Unfolded UnfoldTheNewest(History* history, float width)
{
    const std::string row = "ui: log: flight 1";
    Unfolded flight;
    Window window(ui::DrawLog, width, 600.0f);
    window.frame.history = history;
    window.Draw();
    if (Said(row + ": ") == "(no such line)")
        CHECK(window.Click("ui: log: view 'Flights'"));
    window.Draw();
    flight.line = Said(row + ": ");
    CHECK(window.PointAt(row));
    window.Draw(60);
    flight.pointed = Said("ui: log: tooltip of flight 1: ");
    CHECK(window.Click(row));
    window.Draw();
    const std::vector<std::string>& lines = stand_ins::Logged();
    const std::string opened = row + " opened: ", says = row + " says: ";
    size_t at = lines.size();
    while (at > 0 && lines[at - 1].compare(0, opened.size(), opened) != 0)
        --at;
    CHECK(at > 0);
    CHECK(at > 0 && std::sscanf(lines[at - 1].c_str() + opened.size(), "%*d lines, the widest %d of %d", &flight.widest, &flight.room) == 2);
    for (; at < lines.size() && lines[at].compare(0, says.size(), says) == 0; ++at)
        flight.says.push_back(lines[at].substr(says.size()));
    float x = 0.0f, y = 0.0f;
    CHECK(Window::PlaceOf(row, &x, &y));
    const float under = y + 11.0f;
    float heading = 600.0f;
    for (const ImDrawList* const list : ImGui::GetDrawData()->CmdLists)
        for (const ImDrawVert& corner : list->VtxBuffer)
            if (corner.pos.y > under && corner.col == ImGui::ColorConvertFloat4ToU32(tv::style::Bright))
                heading = std::min(heading, corner.pos.y);
    flight.dim = CornersOf(tv::style::Dim, 0.0f, under, width, heading) / 4;
    CHECK(window.Click(row));  // it would stay open from one window to the next
    return flight;
}

int Letters(const std::string& text)
{
    return static_cast<int>(std::count_if(text.begin(), text.end(), [](char c) { return c != ' ' && c != '\n'; }));
}

// Folded, a flight has at the pointer what its amount leaves out. Unfolded there is nothing at the pointer, and its lines come to another
// sum than its amount: so the same words stand right under it then, before anything else, dim, and whole in whatever room there is.
TEST(c3q_opus_log_an_unfolded_flight_says_what_its_amount_leaves_out)
{
    const std::string note =
        "Not in it: what was probably bought at Beta Station for the way on, less what was traded in there, about -3,400. With that the flight comes to -3,900.";
    for (const float width : {1108.0f, 704.0f, 532.0f}) {  // the page at 1920 by 1080, at 800 by 600 and at 640 by 480
        for (const bool doubted : {false, true}) {         // with the other thing there can be to say about a flight's own line, and without
            History history = SomeSaves(3);
            history.flights = {FlightWithNewGuns(true)};
            history.flights[0].againstClock = history.moments[1].againstClock = doubted;
            const Unfolded flight = UnfoldTheNewest(&history, width);
            CHECK(Has(flight.line, "| about -500, for the way on about -3,400"));
            CHECK(Has(flight.pointed, note));
            CHECK_EQ(Has(flight.pointed, "clock"), doubted);
            // All that is at the pointer, in the same words, and then what happened.
            std::string head;
            size_t next = 0;
            for (; next < flight.says.size() && flight.says[next] != "At Planet Alpha"; ++next)
                head += (head.empty() ? "" : "\n") + flight.says[next];
            std::printf("    %.0f wide: \"%s\", then \"%s\"; %d letters, to %d of %d\n", width, head.c_str(), next < flight.says.size() ? flight.says[next].c_str() : "nothing", flight.dim,
                        flight.widest, flight.room);
            CHECK_EQ(head, flight.pointed);
            CHECK(next < flight.says.size());
            CHECK_EQ(flight.dim, Letters(flight.pointed));
            CHECK(flight.widest > 0 && flight.widest <= flight.room && flight.room <= static_cast<int>(width));
        }
    }
}

// The same trades, but the guns were bought before it left: nothing is left out, and nothing is said about it.
TEST(c3q_opus_log_an_unfolded_flight_that_leaves_nothing_out_says_nothing_of_it)
{
    History history = SomeSaves(3);
    history.flights = {FlightWithNewGuns(false)};
    const Unfolded flight = UnfoldTheNewest(&history, 1108.0f);
    CHECK(Has(flight.line, "| -3,900") && !Has(flight.line, "for the way on"));
    CHECK_EQ(flight.pointed, std::string("(no such line)"));
    CHECK(!flight.says.empty() && flight.says[0] == "At Planet Alpha");
    for (const std::string& line : flight.says)
        CHECK(!Has(line, "Not in it") && !Has(line, "way on"));
    CHECK_EQ(flight.dim, 0);
}

// The Log's foot says when the ship's memory is not in use though it is meant to be: a notice, and no save that could
// not be read. The pointer has why.
TEST(c3q_opus_log_the_foot_says_when_the_memory_is_not_in_use)
{
    const std::string why = "The ship's memory (computer.db) was made by a newer version of TradeView. This version leaves it alone and remembers nothing.";
    const std::string notice = "The ship's memory is not in use.";
    for (const float width : {532.0f, 704.0f}) {
        History history = SomeSaves(3);
        const auto draw = [&](Window* window) {
            window->frame.history = &history;
            return Flat(window->Draw());
        };
        {
            Window window(ui::DrawLog, width, 431.0f);
            CHECK(!Has(draw(&window), "memory is not in use"));
        }
        history.version = SomeSaves(1).version;
        history.withoutMemory = why;
        history.problems = {"a.fl: not a save game"};
        Window window(ui::DrawLog, width, 431.0f);
        const std::string text = draw(&window);
        CHECK(Has(text, notice) && Has(text, "1 save could not be read."));
        CHECK(!Has(text, why));
        float x = 0.0f, y = 0.0f;
        CHECK(Window::PlaceOf("ui: log: foot's note '" + notice + "'", &x, &y));
        CHECK_EQ(ColoursIn(x - 40.0f, y - 7.0f, x + 40.0f, y + 7.0f), std::string("text"));
        CHECK(y > 380.0f && y < 431.0f);  // whole, at the bottom of the page
        CHECK(window.PointAt("ui: log: foot's note '" + notice + "'"));
        CHECK(Has(Flat(window.Draw(60)), why));
        CHECK(Window::PlaceOf("ui: log: foot's note '1 save could not be read.'", &x, &y));
        CHECK_EQ(ColoursIn(x - 40.0f, y - 7.0f, x + 40.0f, y + 7.0f), std::string("warning"));
        CHECK(y < 431.0f);
    }
    // Without any save there is no foot: then it is said in full.
    History none;
    none.version = SomeSaves(1).version;
    none.withoutMemory = why;
    Window window(ui::DrawLog, 704.0f, 431.0f);
    window.frame.history = &none;
    CHECK(Has(Flat(window.Draw()), why));
}

// The line at the top of the window, in the game's own letters: the time of a save that is not of today is longer, and
// has to fit beside the pilot. 704 pixels is the window at 800 by 600; 1808 that at 1920 by 1080 with everything twice as large.
TEST(c3q_opus_the_head_line_has_room_for_the_day_of_a_save)
{
    const std::string install = fulldata::Variable("FLHDE_DIR");
    if (install.empty()) {
        testing::Skip("FLHDE_DIR is not set: the game's letters are wanted");
        return;
    }
    const std::filesystem::path letters = std::filesystem::path(install) / "DATA" / "FONTS" / "AGENCYR.TTF";
    const char* const pilots[] = {"Trent  \xC2\xB7  level 16  \xC2\xB7  8,462 credits  \xC2\xB7  Centurion, hold 35  \xC2\xB7  docked at Planet Curacao, Cortez",
                                  "Trent  \xC2\xB7  level 38  \xC2\xB7  12,345,678 credits  \xC2\xB7  Anubis, hold 70  \xC2\xB7  docked at Rochester Base, New York",
                                  "Trent  \xC2\xB7  level 38  \xC2\xB7  12,345,678 credits  \xC2\xB7  Anubis, hold 70  \xC2\xB7  in space, New York"};
    for (const auto& [pixels, room] : {std::pair<float, float>{19.0f, 704.0f}, {38.0f, 1808.0f}}) {
        ImFontAtlas atlas;
        ImFont* const font = atlas.AddFontFromFileTTF(letters.u8string().c_str(), pixels, nullptr, atlas.GetGlyphRangesDefault());
        CHECK(font != nullptr && atlas.Build());
        if (font == nullptr)
            return;
        const auto wide = [&](const std::string& text) { return font->CalcTextSizeA(pixels, FLT_MAX, 0.0f, text.c_str()).x; };
        for (const char* const pilot : pilots)
            for (const char* const savedAt : {"17:26", "14 Dec 17:26"}) {
                ui::HeadState state;
                state.read = state.haveSave = true;
                state.pilot = pilot;
                state.saveName = "AutoSave.fl";
                state.savedAt = savedAt;
                state.bases = 42;
                state.systems = 12;
                const ui::HeadLine line = ui::MakeHeadLine(state);
                std::vector<float> widths;
                for (const std::string& one : line.right)
                    widths.push_back(wide(one));
                const float left = wide(line.left);
                const int step = ui::StepThatFits(widths, room - left - pixels * 1.5f);  // as DrawHeadLine asks for it
                std::printf("    %.0f px, %.0f wide: %.0f for the pilot, then '%s'\n", pixels, room, left, step >= 0 ? line.right[static_cast<size_t>(step)].c_str() : "");
                CHECK(step >= 0 && Has(line.right[static_cast<size_t>(step)], savedAt));
                CHECK(pixels < 38.0f || step == 0);
            }
    }
}

// Trade Routes: the strip under the table tells all of the picked route, so there is no tooltip to lie on its buttons.
TEST(c3q_opus_routes_the_picked_row_brings_no_tooltip)
{
    const Player player = Trader(100000.0);
    Window window(ui::DrawTradeRoutes, 1000.0f, 600.0f);
    window.frame.known = window.frame.visited = &player.known;
    window.frame.pilot = &player.pilot;
    window.frame.patrols = &MiniPatrols();
    ListRoundTrips(&window, false);
    CHECK(window.Click("ui: route row 1"));
    stand_ins::Logged().clear();
    window.frame.tabFrames = 0;
    window.Draw();
    // Another row first: what a tooltip says is told to the log when it is about another route than the last one.
    const auto sells = [&window] {
        const std::string text = Flat(window.Draw(60));
        int count = 0;
        for (size_t at = text.find("Sell at "); at != std::string::npos; at = text.find("Sell at ", at + 1))
            count += text.compare(at + 8, 1, "|") != 0;  // the column has that name too
        return count;
    };
    CHECK(window.PointAt("ui: route row 2"));
    CHECK_EQ(sells(), 2);  // the strip and the tooltip
    CHECK(Said("ui: route tooltip says: ") != "(no such line)");
    stand_ins::Logged().clear();
    window.frame.tabFrames = 0;
    window.Draw();
    CHECK(window.PointAt("ui: picked row"));
    CHECK_EQ(sells(), 1);  // the strip
    CHECK_EQ(Said("ui: route tooltip says: "), std::string("(no such line)"));
}

// The strip, when the list is of the other kind and no longer has the route: then it says which trip it tells, and no
// row is lit for it.
TEST(c3q_opus_routes_a_pick_of_the_other_kind_says_so)
{
    Player player = Trader(100000.0);
    Window window(ui::DrawTradeRoutes, 1000.0f, 600.0f);
    window.frame.known = window.frame.visited = &player.known;
    window.frame.pilot = &player.pilot;
    ListRoundTrips(&window, false);
    CHECK(window.Click("ui: route row 1"));
    CHECK(!Has(Flat(window.Draw()), "As picked"));
    // The load is bought, and the purse has next to nothing left: no round trip has that load any more.
    player.pilot.money = 1.0;
    ++window.frame.knownVersion;
    window.Draw();
    ListRoundTrips(&window, true);
    const size_t before = stand_ins::Logged().size();
    window.frame.tabFrames = 0;
    CHECK(Has(Flat(window.Draw()), "As picked, one way."));
    for (size_t line = before; line < stand_ins::Logged().size(); ++line)
        CHECK(!Has(stand_ins::Logged()[line], "ui: route listed as picked | "));
    ListRoundTrips(&window, false);
    CHECK(!Has(Flat(window.Draw()), "As picked"));
}

// A route that is flown stays picked when the story closes the station it goes to: the strip says that it has.
TEST(c3q_opus_routes_a_pick_whose_station_was_closed_since_says_so)
{
    Player player = Trader(100000.0);
    Window window(ui::DrawTradeRoutes, 1000.0f, 600.0f);
    window.frame.known = window.frame.visited = &player.known;
    window.frame.pilot = &player.pilot;
    window.frame.knownVersion = 73001;
    ListRoundTrips(&window, false);
    CHECK(window.Click("ui: route row 1"));
    CHECK(!Has(Flat(window.Draw()), "closed by the story"));
    player.pilot.closedBases.assign(Mini().universe.bases.size(), 1);
    ++window.frame.knownVersion;
    CHECK(Has(Flat(window.Draw()), "It is closed by the story for now: you cannot dock there."));
}

// The strip says why a load is smaller than the hold.
TEST(c3q_opus_routes_the_strip_says_when_the_credits_limit_the_load)
{
    Player player = Trader(1000.0);
    const auto strip = [&] {
        Window window(ui::DrawTradeRoutes, 1000.0f, 600.0f);
        window.frame.known = window.frame.visited = &player.known;
        window.frame.pilot = &player.pilot;
        static int version = 72000;
        window.frame.knownVersion = ++version;  // as with a newer save: the pilot's own credits go into the box
        ListRoundTrips(&window, false);
        stand_ins::Logged().clear();
        window.frame.tabFrames = 0;
        window.Draw();
        std::string row;
        for (const char* const one : {"1", "2", "3"})
            if (row.empty() && Said(std::string("ui: route listed ") + one + " | ").rfind("Gold | ", 0) == 0)
                row = one;
        CHECK(!row.empty() && window.Click("ui: route row " + row));
        const std::string text = Flat(window.Draw());
        const size_t buy = text.rfind("Buy ");
        std::printf("    %s\n", buy == std::string::npos ? "(nothing picked)" : text.substr(buy, 160).c_str());
        return text;
    };
    CHECK(Has(strip(), "Buy 20 x Gold at Planet Alpha (Alpha) for 50 each, 1,000 in all. 1,000 credits buy no more: the hold takes " +
                           std::to_string(player.pilot.hold) + "."));
    player.pilot.money = 1000000.0;
    CHECK(!Has(strip(), "buy no more"));
}

// "Max jumps" at 0 is any length: the box itself says so.
TEST(c3q_opus_routes_no_limit_reads_any)
{
    const Player player = Trader(5000.0);
    Window window(ui::DrawTradeRoutes, 1000.0f, 600.0f);
    window.frame.known = window.frame.visited = &player.known;
    window.frame.pilot = &player.pilot;
    CHECK(Has(Flat(window.Draw()), "Max jumps any"));  // (what is drawn into a box is recorded after its name)
    CHECK(window.Click("ui: 'Max jumps' box"));
    ImGui::GetIO().AddInputCharacter('2');
    CHECK(!Has(Flat(window.Draw()), "Max jumps any"));
    CHECK(Has(Said("ui: trade routes: "), "jumps 2,"));
    ImGui::GetIO().AddKeyEvent(ImGuiKey_Backspace, true);
    window.Draw(2);
    ImGui::GetIO().AddKeyEvent(ImGuiKey_Backspace, false);
    window.Draw();
    CHECK(Has(Said("ui: trade routes: "), "jumps 0,"));  // an empty box is no limit
    CHECK(window.Click("ui: 'Round trip' box") && window.Click("ui: 'Round trip' box"));  // out of the box
    CHECK(Has(Flat(window.Draw()), "Max jumps any"));
}

// What the marks in the Scan column are is said at its name.
TEST(c3q_opus_routes_the_marks_have_a_legend)
{
    const Player player = Trader(5000.0);
    Window window(ui::DrawTradeRoutes, 1000.0f, 600.0f);
    window.frame.known = window.frame.visited = &player.known;
    window.frame.pilot = &player.pilot;
    window.frame.tabFrames = 0;
    CHECK(!Has(window.Draw(), "Red triangle"));
    CHECK(window.PointAt("ui: routes: header 'Scan'"));
    CHECK(Has(Flat(window.Draw(30)), "Red triangle: contraband on the way. Amber dot: robbers there want it for themselves. \"?\": not known."));
}

// A window that is dragged as small as it gets (548 x 300; that leaves a page about 532 x 215).
TEST(c3q_opus_the_smallest_window_still_shows_rows_and_names)
{
    const Player player = Trader(100000.0);
    fl::Index index = Mini();
    for (std::string& name : index.goodNames)
        name += " by a name as long as some in the game have";
    {
        Window window(ui::DrawTradeRoutes, 548.0f, 231.0f);
        window.frame.known = window.frame.visited = &player.known;
        window.frame.pilot = &player.pilot;
        ListRoundTrips(&window, false);
        window.Draw();
        CHECK(window.Click("ui: route row 1"));
        window.frame.tabFrames = 0;
        window.Draw();
        float x = 0.0f, y = 0.0f, buttonX = 0.0f, buttonY = 0.0f;
        CHECK(Window::PlaceOf("ui: picked row", &x, &y) && Window::PlaceOf("ui: route button 'map'", &buttonX, &buttonY));
        std::printf("    the picked row at %.0f, its button at %.0f, of 231\n", y, buttonY);
        CHECK(y > 0.0f && y < buttonY && buttonY < 231.0f);
        CHECK(Has(ColoursIn(x, y - 8.0f, x + 200.0f, y + 8.0f), "accent"));  // its letters are in the window
    }
    {
        Window window(ui::DrawStations, 548.0f, 231.0f);
        window.frame.index = &index;
        window.frame.known = window.frame.visited = &player.known;
        window.frame.pilot = &player.pilot;
        window.Draw();
        window.frame.shared->showBase = Base("Bb01_01_Base");
        window.Draw();
        CHECK_EQ(Cut("Commodity"), std::string());
        const ImGuiTable* const table = TableBeginningWith("Commodity");
        CHECK(table != nullptr && table->OuterWindow->ScrollMax.x > 0.0f);  // it can be moved to what does not fit
    }
    {
        Window window(ui::DrawItems, 548.0f, 231.0f);
        window.frame.known = window.frame.visited = &player.known;
        window.frame.pilot = &player.pilot;
        window.Draw();
        window.frame.shared->showGood = Mini().goods.FindGood("commodity_water");
        window.Draw();
        CHECK_EQ(Cut("System"), std::string());
        const ImGuiTable* const table = TableBeginningWith("Base");
        CHECK(table != nullptr && table->OuterWindow->ScrollMax.x > 0.0f);
    }
}

// In a window of a usual size the page itself has nothing to scroll, with a route picked or not.
TEST(c3q_opus_routes_the_page_fills_its_room_and_no_more)
{
    const Player player = Trader(100000.0);
    const fl::Known nothing = Nothing();
    int version = 74000;
    for (const ImVec2 size : {ImVec2(704.0f, 431.0f), ImVec2(1000.0f, 600.0f), ImVec2(1711.0f, 1203.0f)}) {
        Window window(ui::DrawTradeRoutes, size.x, size.y);
        window.frame.visited = &player.known;
        window.frame.pilot = &player.pilot;
        window.frame.known = &nothing;  // lets go of what another test has picked: the page keeps it
        window.frame.knownVersion = ++version;
        window.Draw();
        window.frame.known = &player.known;
        window.frame.knownVersion = ++version;
        ListRoundTrips(&window, false);
        float x = 0.0f, y = 0.0f;
        stand_ins::Logged().clear();
        window.frame.tabFrames = 0;
        window.Draw();
        CHECK(!Window::PlaceOf("ui: picked row", &x, &y));
        for (const bool picked : {false, true}) {
            if (picked)
                CHECK(window.Click("ui: route row 1"));
            window.Draw();
            const ImGuiTable* const table = TableBeginningWith("Commodity");
            CHECK(table != nullptr);
            if (table == nullptr)
                continue;
            const ImGuiWindow* const page = table->OuterWindow;
            CHECK_EQ(page->ScrollMax.x, 0.0f);
            CHECK_EQ(page->ScrollMax.y, 0.0f);
            CHECK(!page->ScrollbarY && (table->Flags & ImGuiTableFlags_ScrollX) == 0);
        }
    }
}

// Where the names of round trips must be cut, each ends in dots inside its own cell; nothing is cut off at the edge.
TEST(c3q_opus_routes_a_cut_name_ends_in_dots)
{
    fl::Index index = Mini();
    for (std::string& name : index.goodNames)
        name += " in a name that is far too long for any column";
    for (std::string& name : index.baseNames)
        name += " in a name that is far too long for any column";
    const Player player = Trader(100000.0);
    Window window(ui::DrawTradeRoutes, 720.0f, 600.0f);
    window.frame.index = &index;
    window.frame.known = window.frame.visited = &player.known;
    window.frame.pilot = &player.pilot;
    ListRoundTrips(&window, true);
    window.Draw();
    CHECK(Has(AllSaid("ui: routes"), ": cut"));  // they are narrower than what is in them...
    CHECK_EQ(Cut("Commodity"), std::string());   // ...and nothing goes past their edge
    ListRoundTrips(&window, false);
}
