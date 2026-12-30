// What Black Market, Trade Routes and Reputation (src/plugin/ui/*_tab.cpp) show of what the models know: which bases
// a good's page names and what stands in the way there, what the runs are in the order of, what a way takes off the ship,
// what the parts of a run's page are for, scans on a way of which part could not be read, round trips from a station the
// story has closed, and whom a pilot has left to lose. See page_window.h for how a page is drawn here.
#include "testing.h"

#include <cmath>
#include <cstdio>
#include <cstring>
#include <string>
#include <vector>

#include "fixtures/smuggle/install.h"
#include "fldata/ini_reader.h"
#include "fldata/reprules.h"
#include "page_window.h"

namespace {

using namespace pages;
using smuggle_install::Made;

const fl::PatrolMap& MadePatrols()
{
    static fl::PatrolMap map;
    static bool loaded = false;
    if (!loaded)
        fl::LoadPatrols(Made(), &map);
    loaded = true;
    return map;
}

// Somebody in the made-up install of the smuggling tests whom nobody minds, with money for a load.
fl::Situation Somebody()
{
    fl::Situation pilot;
    pilot.hold = 10;
    pilot.money = 10000.0;
    pilot.rank = 1;
    pilot.closedJumps.assign(Made().universe.jumps.size(), 0);
    pilot.closedBases.assign(Made().universe.bases.size(), 0);
    return pilot;
}

void Close(fl::Situation* pilot, const char* base) { pilot->closedBases[static_cast<size_t>(smuggle_install::Base(base))] = 1; }
std::string Name(const char* base) { return Made().baseNames[static_cast<size_t>(smuggle_install::Base(base))]; }

// The page about spice, as text without line breaks. Names that lead somewhere are drawn by hand: which there are is
// in the log.
std::string SpicePage(const fl::Situation& pilot)
{
    Window window(ui::DrawBlackMarket, 800.0f, 1400.0f);
    window.frame.index = &Made();
    window.frame.patrols = &MadePatrols();
    window.frame.pilot = &pilot;
    window.Draw();
    CHECK(window.Click("ui: black market: row '" + Made().goodNames[static_cast<size_t>(smuggle_install::Good("commodity_spice"))] + "'"));
    stand_ins::Logged().clear();
    window.frame.tabFrames = 0;  // the places are logged again
    return Flat(window.Draw());
}
// Whether what the page named last has a link to that base above its list of fences.
bool Names(const char* base) { return Said("ui: black market: link to base '" + Name(base) + "' centre at ") != "(no such line)"; }

}  // namespace

// The page of a good names the bases a run can use, and says what stands in the way at one of them.
TEST(page_black_market_where_it_pays_names_no_shut_base_without_a_word)
{
    fl::Situation pilot = Somebody();
    std::string text = SpicePage(pilot);
    CHECK(Names("Sa01_01_Base") && Names("Sd01_01_Base"));
    CHECK(!Has(text, "turns you away") && !Has(text, "closed"));

    pilot.standing["law_n_grp"] = -0.8;  // the owners of the one that pays best
    text = SpicePage(pilot);
    CHECK(Names("Sd01_01_Base"));
    CHECK(Has(text, Name("Sd01_01_Base") + " turns you away: its owners, "));
    pilot.standing.clear();

    Close(&pilot, "Sd01_01_Base");
    text = SpicePage(pilot);
    CHECK(Names("Sf01_01_Base") && !Names("Sd01_01_Base"));
    CHECK(Has(text, Name("Sd01_01_Base") + " would pay 500, but the story has closed it for now."));

    // No run is left: the bases that are named then are not the closed ones either.
    Close(&pilot, "Sf01_01_Base");
    text = SpicePage(pilot);
    CHECK(!Names("Sd01_01_Base") && !Names("Sf01_01_Base"));
    CHECK(Has(text, "would pay 500, but the story has closed it for now."));
    for (char& closed : pilot.closedBases)
        closed = 1;
    text = SpicePage(pilot);
    CHECK(Has(text, Name("Sd01_01_Base") + " is closed by the story for now: you cannot dock there."));
}

// Of the bases outside the law that buy it, what the model says: also that those that would are closed.
TEST(page_black_market_what_it_says_of_fences)
{
    fl::Situation pilot = Somebody();
    pilot.rank = 5;  // let have it where it is cheapest: at the others it brings more than that
    pilot.standing["fc_den_grp"] = 0.5;
    std::string text = SpicePage(pilot);
    CHECK(Has(text, "Bases outside the law that pay more than it costs:"));
    CHECK(!Has(text, "closed by the story"));
    Close(&pilot, "Sf01_01_Base");
    text = SpicePage(pilot);
    CHECK(Has(text, "Bases outside the law that pay more than it costs:") && Has(text, "1 is closed by the story for now."));
    Close(&pilot, "Sa01_01_Base");
    text = SpicePage(pilot);
    CHECK(Has(text, "No base outside the law pays for it now: the story has closed the 2 that would."));
    CHECK(!Has(text, "No base outside the law pays for it."));
}

// The runs stand in the order of what is not in their rows: that is said above them, and the number at the pointer.
TEST(page_black_market_says_what_the_runs_are_in_the_order_of)
{
    std::string text;
    {
        const Player player = Now("log-last.fl");
        Window window(ui::DrawBlackMarket, 800.0f, 600.0f);
        window.frame.known = window.frame.visited = &player.known;
        window.frame.pilot = &player.pilot;
        window.frame.patrols = &MiniPatrols();
        text = Flat(window.Draw());
        CHECK(Has(text, "Best first, by estimate: point at one. ") && !Has(text, "for each jump on the average") && !Has(text, "On the average it brings"));
        CHECK(window.PointAt("ui: black market: order of the runs"));
        CHECK(Has(Flat(window.Draw(40)), "By what they bring for each jump on the average; those that lose come last, the smallest loss first. That is an estimate: point at a run for its own."));
        CHECK(window.PointAt("ui: black market: row 'Planet Alpha > Gamma Outpost'"));
        text = Flat(window.Draw(40));
        CHECK(Has(text, "On the average it brings about ") && Has(text, " by the balanced way, the loads you would lose counted in: an estimate. That is about ") && Has(text, " for each of 2 jumps."));
    }

    // With none that can be flown there is no order to speak of.
    const Player shut = Now("log-now.fl");
    Window other(ui::DrawBlackMarket, 800.0f, 600.0f);
    other.frame.pilot = &shut.pilot;
    other.frame.patrols = &MiniPatrols();
    text = Flat(other.Draw());
    CHECK(Has(text, "Cannot dock now") && !Has(text, "Best first"));
}

namespace {

// The page of the run from Planet Alpha to Beta Station where the trade lanes of Alpha lead through a cloud that
// takes this much off the ship and the way past them does not.
struct Wear {
    std::string above, rows;            // the words above the table, and its rows
    std::string shortest, quietest;     // at the pointer
    std::string markShortest, markQuietest;  // the colours of the marks at the ways' names
    float scans = 0.0f;                 // how wide the column with the systems is
};
Wear WearOf(double byLane, bool placed = true)
{
    Wear wear;
    fl::PatrolMap patrols = MiniPatrols();
    for (fl::Passage& passage : In(patrols, "Aa01").byLane)
        passage.hullDamage = byLane;
    if (!placed)  // the files do not say where in Beta the jumps come out: nothing can be said of the flight there
        for (size_t i = 0; i < patrols.arriveAt.size(); ++i)
            if (Mini().universe.jumps[i].to == Mini().universe.FindSystem("Bb01"))
                patrols.arriveAt[i] = -1;
    const Player player = Now("log-last.fl");
    Window window(ui::DrawBlackMarket, 800.0f, 600.0f);
    window.frame.known = window.frame.visited = &player.known;
    window.frame.pilot = &player.pilot;
    window.frame.patrols = &patrols;
    window.Draw();
    CHECK(window.Click("ui: black market: row 'Planet Alpha > Beta Station'"));
    const std::string text = Flat(window.Draw());
    const size_t from = text.find("Scanned in"), to = text.find("The way");
    wear.above = text.substr(0, from);
    wear.rows = from == std::string::npos || to == std::string::npos ? "(no table)" : text.substr(from, to - from);
    const auto mark = [](const char* way) {
        float x = 0.0f, y = 0.0f;
        return Window::PlaceOf(std::string("ui: black market: mark of way ") + way, &x, &y) ? ColoursIn(x - 15.0f, y - 5.0f, x + 15.0f, y + 5.0f) : std::string();
    };
    ImGuiContext& g = *ImGui::GetCurrentContext();
    for (int i = 0; i < g.Tables.GetMapSize(); ++i)
        if (const ImGuiTable* const table = g.Tables.TryGetMapData(i); table != nullptr && table->LastFrameActive == g.FrameCount && table->ColumnsCount == 5)
            wear.scans = table->Columns[4].WorkMaxX - table->Columns[4].WorkMinX;
    wear.markShortest = mark("Shortest");
    wear.markQuietest = mark("Quietest");
    CHECK_EQ(Cut("Patrols"), std::string());
    CHECK(window.PointAt("ui: black market: way Shortest"));
    window.Draw(40);
    wear.shortest = Said("ui: black market: tooltip of way Shortest: ");
    CHECK(window.PointAt("ui: black market: way Quietest"));
    window.Draw(40);
    wear.quietest = Said("ui: black market: tooltip of way Quietest: ");
    std::printf("    %s\n    shortest: %s\n    quietest: %s\n", wear.rows.c_str(), wear.shortest.c_str(), wear.quietest.c_str());
    return wear;
}

}  // namespace

// What a way takes off the ship is said at the pointer, and nowhere called the hull's alone: what is mounted shares it.
// One that takes as much as the weakest ship has is marked in the table as well, for all to see.
TEST(page_black_market_what_a_way_takes_off_the_ship)
{
    Wear wear = WearOf(0.0);
    CHECK(!wear.shortest.empty() && !Has(wear.shortest, "Off the ship") && !Has(wear.quietest, "Off the ship"));  // nothing there to say
    CHECK(!Has(wear.rows, "damage"));
    const float unmarked = wear.scans;

    CHECK(Has(WearOf(20.0).shortest, ";Off the ship: little, by estimate."));

    wear = WearOf(430.0);  // worth knowing, and no ship is lost by it
    CHECK(Has(wear.shortest, ";Off the ship: about 430, by estimate; hull and equipment share it."));
    CHECK(!Has(wear.rows, "damage"));

    wear = WearOf(5420.0);
    CHECK(Has(wear.shortest, ";Off the ship: about 5,400, by estimate; hull and equipment share it."));
    CHECK(!Has(wear.quietest, "Off the ship"));
    CHECK(Has(wear.rows, "Shortest damage ") && !Has(wear.rows, "Quietest damage"));
    CHECK(!Has(wear.rows, "hull") && Has(wear.above, " off the ship on ") && !Has(wear.above, " off the hull"));
    CHECK_EQ(wear.markShortest, std::string("warning"));
    CHECK(wear.scans > 0.0f && wear.scans == unmarked);  // the mark takes no room from the systems' names
    CHECK_EQ(wear.markQuietest, std::string());

    wear = WearOf(0.0, false);
    CHECK(Has(wear.shortest, ";Off the ship: not known."));
    CHECK(Has(WearOf(5420.0, false).shortest, ";Off the ship: about 5,400 or more, by estimate; hull and equipment share it."));
}

namespace {

// The Scan column's mark of the route with that good from Planet Alpha or Beta Station, and what is said of it.
struct Scan {
    std::string mark, words;
};
Scan ScanOf(const fl::PatrolMap& patrols, const char* good)
{
    Scan scan;
    fl::Index index = Mini();
    const int only = index.goods.FindGood(good);
    for (fl::BaseMarket& market : index.markets.bases)  // a list of one kind of route: its mark is in the log
        for (size_t i = market.goods.size(); i-- > 0;)
            if (market.goods[i].good != only)
                market.goods.erase(market.goods.begin() + static_cast<ptrdiff_t>(i));
    const Player player = Now("four-systems.fl");
    Window window(ui::DrawTradeRoutes, 1000.0f, 600.0f);
    window.frame.index = &index;
    window.frame.known = window.frame.visited = &player.known;
    window.Draw();  // without them first: the page tells one map from another by where it is
    window.frame.patrols = &patrols;
    window.Draw();
    scan.mark = Said("ui: first route's scan mark (");
    scan.mark = scan.mark.substr(0, scan.mark.find(')'));
    CHECK(window.PointAt("ui: route row 1"));
    scan.words = Flat(window.Draw(40));
    std::printf("    %s: %s\n", good, scan.mark.c_str());
    return scan;
}

}  // namespace

// Where part of a way could not be read, that nobody scans on it is not known: a question mark, if there is anybody
// who would. What is known to be worse than that stays what it is.
TEST(page_trade_routes_scans_on_a_way_that_could_not_all_be_read)
{
    const std::string words = "Who else scans for it on part of the way is not known: where the patrols fly there could not be read.";
    fl::PatrolMap nobody = QuietAlpha();
    for (fl::SystemPatrols& system : nobody.systems)
        for (fl::PatrolStretch& stretch : system.stretches)
            stretch.flownBy.clear();
    Scan scan = ScanOf(nobody, "commodity_gold");
    CHECK_EQ(scan.mark, std::string("none"));
    CHECK(Has(scan.words, "Buy ") && !Has(scan.words, "not known"));

    scan = ScanOf(Unread(nobody, "Bb01"), "commodity_gold");
    CHECK_EQ(scan.mark, std::string("not known"));
    CHECK(Has(scan.words, words));

    scan = ScanOf(Unread(MiniPatrols(), "Bb01"), "commodity_gold");  // the law was found in Alpha
    CHECK_EQ(scan.mark, std::string("contraband"));
    CHECK(Has(scan.words, "Contraband: ") && Has(scan.words, words));

    scan = ScanOf(Unread(nobody, "Bb01"), "commodity_engines");  // nobody ever looks for these
    CHECK_EQ(scan.mark, std::string("none"));
    CHECK(Has(scan.words, "Buy ") && !Has(scan.words, "not known"));
}

// Docked at a station the story has closed there is a way out and none back. An empty list of round trips says so,
// and not that nothing there is worth carrying.
TEST(page_trade_routes_no_round_trip_from_a_closed_station)
{
    Player player = Now("log-last.fl");  // docked at Planet Alpha
    for (const fl::Faction& faction : Mini().factions.factions)
        player.pilot.standing[faction.nickname] = 0.1;
    const std::string closed = "The story has closed Planet Alpha for now: no round trip comes back to it.";
    fl::Index index = Mini();
    const auto list = [&](bool roundTrip) {
        Window window(ui::DrawTradeRoutes, 1000.0f, 600.0f);
        window.frame.index = &index;
        window.frame.known = window.frame.visited = &player.known;
        window.frame.pilot = &player.pilot;
        std::string text = window.Draw();
        CHECK(window.Click("ui: 'Round trip' box"));
        text = roundTrip ? Flat(window.Draw()) : text;
        window.frame.tabFrames = 0;
        window.Draw();
        CHECK(!roundTrip || window.Click("ui: 'Round trip' box"));  // as it was: the page keeps it
        CHECK(roundTrip || window.Click("ui: 'Round trip' box"));
        return text;
    };
    CHECK(!Has(list(true), "The story has closed"));
    player.pilot.closedBases.assign(Mini().universe.bases.size(), 0);
    player.pilot.closedBases[static_cast<size_t>(Mini().universe.FindBase("Aa01_01_Base"))] = 1;
    CHECK(!Has(list(false), "The story has closed") && !Has(list(false), "Nothing worth carrying"));  // the way out is listed
    std::string text = list(true);
    CHECK(Has(text, closed));
    CHECK(!Has(text, "Nothing worth carrying"));

    // Without anything to carry out of it, that is what is said: the story is not what keeps the list empty.
    index.markets.bases[static_cast<size_t>(Mini().universe.FindBase("Aa01_01_Base"))].goods.clear();
    text = list(true);
    CHECK(Has(text, "Nothing worth carrying") && !Has(text, "The story has closed"));
}

// Where the marks on the bars come from is said alike at the column's name and further down the page, where that is
// folded away.
TEST(page_reputation_what_the_standing_is_made_of)
{
    const Player player = Now("log-last.fl");
    static fl::RepRules rules;
    fl::LoadRepRules(Mini().files.dataDir, Mini().factions, Mini().universe, &rules);
    Window window(ui::DrawReputation, 800.0f, 1400.0f);
    window.frame.known = window.frame.visited = &player.known;
    window.frame.pilot = &player.pilot;
    window.frame.repRules = &rules;
    std::string text = Flat(window.Draw());
    CHECK(!Has(text, "in the game's own code") && !Has(text, "taken from the game's own code"));
    CHECK(window.PointAt("ui: reputation: column 'Standing'"));
    text = Flat(window.Draw(40));
    CHECK(Has(text, "From -1 to 1. Hostile from -0.60 down, friendly from 0.60 up: the marks on the bars, taken from the game's own code. They have not been tried out in flight."));
    CHECK(!Has(text, "the game's files do not say"));

    CHECK(window.Click("ui: reputation: ground rules"));
    ImGui::GetIO().AddMousePosEvent(790.0f, 1390.0f);
    text = Flat(window.Draw(10));
    CHECK(!Has(text, "From -1 to 1."));  // the tooltip is gone
    CHECK(Has(text, "Hostile from -0.60 down, friendly from 0.60 up: these two marks are in the game's own code. They have not been tried out in flight."));
    CHECK(!Has(text, "the game's files do not say"));
    window.frame.tabFrames = 0;
    window.Draw();
    CHECK(window.Click("ui: reputation: ground rules"));  // as it was
}

namespace {

// The list's row of the run from Planet Alpha to Beta Station, where the way by the trade lanes of Alpha takes this much
// off the ship and the way past them that much.
struct Row {
    std::string colours;  // of the lines under the bases' names
    std::string text;     // of the window with the pointer on it
    int letters = 0;      // of the mark that are in the list, not beyond its edge
};
Row RowOf(fl::PatrolMap patrols, double byLane, double past, float width = 800.0f)
{
    Row row;
    for (fl::Passage& passage : In(patrols, "Aa01").byLane)
        passage.hullDamage = byLane;
    for (fl::Passage& passage : In(patrols, "Aa01").straight)
        passage.hullDamage = past;
    Player player = Now("log-last.fl");
    for (const fl::Faction& faction : Mini().factions.factions)
        player.pilot.standing[fl::ToLower(faction.nickname)] = 0.3;  // or "quiet" is not green
    Window window(ui::DrawBlackMarket, width, 600.0f);
    window.frame.known = window.frame.visited = &player.known;
    window.frame.pilot = &player.pilot;
    window.frame.patrols = &patrols;
    window.Draw();
    float x = 0.0f, y = 0.0f;
    CHECK(Window::PlaceOf("ui: black market: row 'Planet Alpha > Beta Station'", &x, &y));
    row.colours = ColoursIn(0.0f, y + 2.0f, 300.0f, y + ImGui::GetFontSize());
    float markX = 0.0f, markY = 0.0f;
    if (Window::PlaceOf("ui: black market: damage mark of row 'Planet Alpha > Beta Station'", &markX, &markY))
        row.letters = CornersOf(tv::style::Warning, markX - 24.0f, markY - 9.0f, markX + 24.0f, markY + 9.0f) / 4;
    CHECK(window.PointAt("ui: black market: row 'Planet Alpha > Beta Station'"));
    row.text = Flat(window.Draw(40));
    const size_t tip = row.text.rfind("On the average it ");
    std::printf("    %s | %s\n", row.colours.c_str(), tip == std::string::npos ? "" : row.text.substr(tip).c_str());
    return row;
}

}  // namespace

// A run that takes a lot off the ship whichever way it is flown is marked in the list as its ways are in the table, or
// it would stand there in green with nothing said; and the pointer says it. With a way that does not, there is no mark.
TEST(page_black_market_a_run_that_wears_the_ship_down_on_every_way)
{
    const std::string words = "Every way takes a lot off the ship, the balanced one ";
    Row row = RowOf(QuietAlpha(), 5420.0, 5420.0);
    CHECK_EQ(row.colours, std::string("good dim good dim warning"));  // "+7,500 · 1 jump · quiet · damage"
    CHECK_EQ(row.letters, 6);
    CHECK(Has(row.text, "On the average it brings ") && Has(row.text, words + "about 5,400, by estimate; hull and equipment share it."));

    row = RowOf(MiniPatrols(), 5420.0, 5420.0);
    CHECK_EQ(row.colours, std::string("good dim warning dim warning"));  // "watched" is amber as well
    row = RowOf(MiniPatrols(), 5420.0, 0.0);  // the quietest way keeps off the lanes
    CHECK_EQ(row.colours, std::string("good dim warning"));
    CHECK(row.letters == 0 && Has(row.text, "On the average it brings ") && !Has(row.text, words));
    row = RowOf(QuietAlpha(), 999.0, 999.0);  // no ship is lost by it, and no way is marked
    CHECK_EQ(row.colours, std::string("good dim good"));
    CHECK(row.letters == 0 && !Has(row.text, words));

    // Where the row has no room left for it, it has a line of its own.
    fl::PatrolMap many = MiniPatrols();
    for (fl::PatrolStretch& stretch : In(many, "Aa01").stretches)
        stretch.metresPerPatrol /= 20.0;
    row = RowOf(many, 5420.0, 5420.0);  // "heavily watched"
    CHECK_EQ(row.letters, 6);
    CHECK_EQ(RowOf(many, 5420.0, 5420.0, 548.0f).letters, 6);
}

// A run stands in the list by the way it is judged by: its jumps and how watched it is are that way's, as the colour of
// what it brings is, and so is what the pointer says it takes off the ship.
TEST(page_black_market_a_row_goes_by_the_way_the_run_is_judged_by)
{
    fl::PatrolMap many = MiniPatrols();
    for (fl::PatrolStretch& stretch : In(many, "Aa01").stretches)
        stretch.metresPerPatrol /= 50.0;  // too many by the lanes for any load, and nobody past them
    for (fl::Passage& passage : In(many, "Aa01").straight) {
        passage.stops.clear();
        passage.open.clear();
    }
    Row row = RowOf(many, 0.0, 0.0);
    CHECK(Has(Said("ui: black market: way Balanced: "), "heavily watched") && Has(Said("ui: black market: way Quietest: "), "quiet"));
    CHECK_EQ(row.colours, std::string("good dim good"));  // "+3,500 · 1 jump · quiet"
    CHECK(Has(row.text, " by the quietest way, the loads you would lose counted in: an estimate."));

    // A cloud in Beta, which every way crosses, and a thinner one by the lanes of Alpha.
    for (std::vector<fl::Passage>* const passages : {&In(many, "Bb01").byLane, &In(many, "Bb01").straight})
        for (fl::Passage& passage : *passages)
            passage.hullDamage = 1210.0;
    row = RowOf(many, 800.0, 0.0);
    CHECK(Has(row.text, "takes a lot off the ship on the shortest way (about 2,000), the balanced way (about 2,000) and the quietest way (about 1,200), by estimate."));
    CHECK_EQ(row.colours, std::string("good dim good dim warning"));
    CHECK(Has(row.text, "Every way takes a lot off the ship, the quietest one about 1,200, by estimate; hull and equipment share it."));
}

// A run opens on the way it is judged by, or its page would speak of another than the row that was pressed. The way
// picked there stays while the run is up; and one that is on the map opens on the way drawn there, which stays drawn.
TEST(page_black_market_a_run_opens_on_the_way_it_is_judged_by)
{
    fl::PatrolMap many = MiniPatrols();
    for (fl::PatrolStretch& stretch : In(many, "Aa01").stretches)
        stretch.metresPerPatrol /= 50.0;
    for (fl::Passage& passage : In(many, "Aa01").straight) {
        passage.stops.clear();
        passage.open.clear();
    }
    const Player player = Now("log-last.fl");
    Window window(ui::DrawBlackMarket, 800.0f, 600.0f);
    window.frame.known = window.frame.visited = &player.known;
    window.frame.pilot = &player.pilot;
    window.frame.patrols = &many;
    window.Draw();
    const auto way = [] {
        const std::string chosen = Said("ui: black market: way chosen: ");
        return chosen.substr(0, chosen.find(','));
    };
    const auto open = [&](const std::string& row) {
        CHECK(window.Click("ui: black market: row '" + row + "'"));
        window.Draw();
        CHECK(Has(Said("ui: black market: shows "), "'" + row + "'"));
    };
    const std::string beta = "Planet Alpha > Beta Station", gamma = "Planet Alpha > Gamma Outpost";
    open("Gold");
    open(beta);
    CHECK_EQ(way(), std::string("Quietest"));  // the lanes are watched too closely for it
    CHECK(window.Click("ui: black market: way Shortest"));
    window.Draw();
    CHECK_EQ(way(), std::string("Shortest"));
    ++window.frame.knownVersion;  // the game has saved
    window.Draw();
    CHECK_EQ(way(), std::string("Shortest"));
    open(gamma);
    open(beta);
    CHECK_EQ(way(), std::string("Quietest"));

    CHECK(window.Click("ui: black market: way Shortest"));
    window.Draw();
    CHECK(window.Click("ui: black market: button 'Show on map'"));
    CHECK_EQ(window.frame.shared->routeNote, std::string("the shortest way"));
    open(gamma);
    CHECK_EQ(way(), std::string("Balanced"));
    CHECK(window.PointAt("ui: black market: row '" + gamma + "'"));
    CHECK(Has(Flat(window.Draw(40)), " by the balanced way, "));
    open(beta);
    CHECK_EQ(way(), std::string("Shortest"));
    CHECK_EQ(window.frame.shared->routeNote, std::string("the shortest way"));

    window.frame.patrols = &MiniPatrols();  // watched, and worth it by the balanced way
    open(gamma);
    CHECK_EQ(way(), std::string("Balanced"));
}

// What the page says of how sure it all is names the hulls of the ships there are, also when that is another install's.
TEST(page_black_market_how_sure_it_is_goes_by_the_ships_there_are)
{
    const Player player = Now("log-last.fl");
    fl::Index index = Mini();
    const auto lessons = [&](const fl::Index& of) {
        Window window(ui::DrawBlackMarket, 800.0f, 600.0f);
        window.frame.index = &of;
        window.frame.known = window.frame.visited = &player.known;
        window.frame.pilot = &player.pilot;
        window.frame.patrols = &MiniPatrols();
        window.Draw();
        CHECK(window.Click("ui: black market: row 'How smuggling works'"));
        return Flat(window.Draw());
    };
    CHECK(Has(lessons(Mini()), "How sure this is") && !Has(lessons(Mini()), "The ships you can fly have hulls of "));  // its files do not say
    CHECK(!index.goods.ships.empty());
    for (fl::Ship& ship : index.goods.ships)
        ship.hullPoints = 1300.0;
    CHECK(Has(lessons(index), " is not counted. The ships you can fly have hulls of 1,300."));
}

// What the log says of where something is, is where it can be seen and pressed: a list or a page longer than its room is
// cut, and what is past its edge is not there. In a low window that is so of one thing after the other. A run is told of
// with all of its row, for the mark is in the lower half of it.
TEST(page_black_market_tells_only_of_what_is_in_sight)
{
    const auto clip = [](const char* child) {
        for (const ImGuiWindow* const window : ImGui::GetCurrentContext()->Windows)
            if (window->WasActive && std::strstr(window->Name, child) != nullptr)
                return window->InnerClipRect;
        return ImRect(0.0f, 0.0f, 0.0f, 0.0f);
    };
    fl::PatrolMap cloudy = MiniPatrols();
    for (std::vector<fl::Passage>* const passages : {&In(cloudy, "Aa01").byLane, &In(cloudy, "Aa01").straight})
        for (fl::Passage& passage : *passages)
            passage.hullDamage = 5420.0;  // both runs have the mark
    const Player player = Now("log-last.fl");
    int withTwo = 0, withOne = 0, hidden = 0, places = 0;
    for (float height = 150.0f; height <= 600.0f; height += 3.0f) {  // lower than the window gets: its made-up list is short
        Window window(ui::DrawBlackMarket, 800.0f, height);
        window.frame.known = window.frame.visited = &player.known;
        window.frame.pilot = &player.pilot;
        window.frame.patrols = &cloudy;
        window.Draw();
        const ImRect list = clip("/rows_"), page = clip("/page_");
        CHECK(list.GetHeight() > 0.0f && page.GetHeight() > 0.0f);
        std::vector<std::string> runs, marks;
        const std::vector<std::string> logged = stand_ins::Logged();
        for (const std::string& line : logged) {
            const std::string start = "ui: black market: ";
            const size_t at = line.find(" centre at ");
            float x = 0.0f, y = 0.0f;
            if (line.find(start) != 0 || at == std::string::npos || std::sscanf(line.c_str() + at, " centre at %f, %f", &x, &y) != 2)
                continue;
            const std::string what = line.substr(start.size(), at - start.size());
            if (what == "row 'How smuggling works'" || what == "button 'Show on map'")
                continue;  // they stand below what scrolls
            const bool mark = what.find("damage mark of ") == 0, run = what.find("row '") == 0 && Has(what, " > ");
            const bool inList = mark || what.find("row '") == 0 || what == "order of the runs";
            const float half = mark ? ImGui::GetFontSize() * 0.5f : 0.0f;
            const ImRect& room = inList ? list : page;
            ++places;
            if (y - half < room.Min.y - 0.5f || y + half > room.Max.y + 0.5f) {  // the log has whole pixels
                ++hidden;
                std::printf("    %.0f high: %s is at %.0f, and what is in sight ends at %.0f\n", height, what.c_str(), y, room.Max.y);
            }
            if (run)
                runs.push_back(what);
            if (mark)
                marks.push_back(what.substr(std::strlen("damage mark of ")));
        }
        std::sort(runs.begin(), runs.end());
        std::sort(marks.begin(), marks.end());
        CHECK(runs == marks);
        withTwo += runs.size() == 2;
        withOne += runs.size() == 1;
        for (const std::string& run : runs) {
            CHECK(window.Click("ui: black market: " + run));
            CHECK(Has(Said("ui: black market: shows run "), run.substr(std::strlen("row "))));
        }
    }
    std::printf("    %d places; two runs told of at %d heights, one at %d\n", places, withTwo, withOne);
    CHECK_EQ(hidden, 0);
    CHECK(withTwo > 0 && withOne > 0);
}

// A press picks the run that is drawn under the pointer, wherever the list has been scrolled to and also where only a
// part of its row is in sight. Where each is drawn comes from a window high enough for all of them.
TEST(page_black_market_a_press_picks_the_run_under_the_pointer)
{
    const std::string runs[] = {"Planet Alpha > Beta Station", "Planet Alpha > Delta Base", "Planet Alpha > Gamma Outpost"};  // in the list's order
    const Player player = Now("log-last.fl");
    const auto list = []() -> const ImGuiWindow* {
        for (const ImGuiWindow* const window : ImGui::GetCurrentContext()->Windows)
            if (window->WasActive && std::strstr(window->Name, "/rows_") != nullptr)
                return window;
        return nullptr;
    };
    float middle[3] = {}, half = 0.0f;
    int pressed = 0, cut = 0, wrong = 0;
    for (const float height : {600.0f, 150.0f, 165.0f, 180.0f}) {
        Window window(ui::DrawBlackMarket, 800.0f, height);
        window.frame.known = window.frame.visited = &player.known;
        window.frame.pilot = &player.pilot;
        window.frame.patrols = &MiniPatrols();
        window.Draw();
        CHECK(list() != nullptr);
        if (list() == nullptr)
            return;
        if (height == 600.0f) {
            float x = 0.0f;
            for (int i = 0; i < 3; ++i)
                CHECK(Window::PlaceOf("ui: black market: row '" + runs[i] + "'", &x, &middle[i]));
            half = std::fabs(middle[1] - middle[0]) * 0.5f;
            CHECK(half > 5.0f && list()->ScrollMax.y == 0.0f);
            continue;
        }
        CHECK(list()->ScrollMax.y > 0.0f);
        for (float last = -1.0f; list()->Scroll.y > last;) {
            last = list()->Scroll.y;
            const ImRect room = list()->InnerClipRect;
            for (float y = room.Min.y + 1.0f; y < room.Max.y - 1.0f; y += 3.0f)
                for (int i = 0; i < 3; ++i) {
                    const float at = middle[i] - last;  // of that row, now
                    if (std::fabs(y - at) > half - 2.0f)
                        continue;
                    CHECK(window.Click("ui: black market: row 'How smuggling works'"));  // another page before each
                    window.ClickAt(100.0f, y);
                    ++pressed;
                    cut += at - half < room.Min.y || at + half > room.Max.y;
                    if (!Has(Said("ui: black market: shows "), "run '" + runs[i] + "'")) {
                        ++wrong;
                        std::printf("    %.0f high, scrolled by %.0f: at %.0f is %s, and it %s\n", height, last, y, runs[i].c_str(), Said("ui: black market: shows ").c_str());
                    }
                }
            CHECK_EQ(list()->Scroll.y, last);
            ImGui::GetIO().AddMousePosEvent(100.0f, room.Min.y + 5.0f);
            window.Draw(1);
            ImGui::GetIO().AddMouseWheelEvent(0.0f, -0.25f);
            window.Draw(3);
        }
    }
    std::printf("    pressed %d times, %d of them on a row that is cut\n", pressed, cut);
    CHECK(pressed > 50 && cut > 20);
    CHECK_EQ(wrong, 0);
}

// The order of the runs is something to speak of where there are two of them.
TEST(page_black_market_one_run_has_no_order)
{
    const Player player = Now("log-last.fl");
    const auto list = [&player](const char* known) {
        const fl::Known bases = KnownFrom(Mini().universe, known);
        Window window(ui::DrawBlackMarket, 800.0f, 600.0f);
        window.frame.known = window.frame.visited = &bases;
        window.frame.pilot = &player.pilot;
        window.frame.patrols = &MiniPatrols();
        const std::string text = Flat(window.Draw());
        std::printf("    %s\n", Said("ui: black market: 1 goods, ").c_str());
        return text;
    };
    CHECK(Has(list("log-last.fl"), "Best first, "));
    CHECK(Has(Said("ui: black market: 1 goods, "), "3 runs open"));
    CHECK(!Has(list("two-systems.fl"), "Best first, "));
    CHECK(Has(Said("ui: black market: 1 goods, "), "1 runs open"));
}

// What each part of a run's page is for is said where the pointer rests on its name, and what the number in the name of
// the second one counts: also what the "+" and the "?" there mean.
TEST(page_black_market_the_parts_say_what_they_are_for)
{
    Player player = Now("log-last.fl");
    const fl::PatrolMap unread = Unread(MiniPatrols(), "Bb01"), nobody = Unread(QuietAlpha(), "Bb01");
    fl::Index index = Mini();
    index.baseOwner.assign(index.baseOwner.size(), -1);
    const auto at = [&](const std::string& part, const fl::PatrolMap& patrols, bool pilot = true) {
        Window window(ui::DrawBlackMarket, 800.0f, 600.0f);
        window.frame.index = &index;
        window.frame.known = window.frame.visited = &player.known;
        window.frame.pilot = pilot ? &player.pilot : nullptr;
        window.frame.patrols = &patrols;
        window.Draw();
        CHECK(window.Click("ui: black market: row 'Planet Alpha > Beta Station'"));
        const std::string before = Flat(window.Draw());
        CHECK(window.PointAt("ui: black market: part '" + part + "'"));
        const std::string after = Flat(window.Draw(40));  // the tooltip is drawn last
        size_t same = 0;
        while (same < before.size() && same < after.size() && before[same] == after[same])
            ++same;
        std::printf("    %s: %s\n", part.c_str(), after.substr(same).c_str());
        return after.substr(same);
    };
    CHECK(Has(at("The way", MiniPatrols()), "The way picked in the table, system by system: how to fly it, and who may be near."));
    CHECK(Has(at("Fences and talk", MiniPatrols()), "Which bases outside the law buy this, and what people say about it."));

    const std::string square = "Who on this way is hostile to you, robs you or owns a base you need, and what would settle it.";
    std::string text = at("Whom to square", MiniPatrols());
    CHECK(Has(text, square) && Has(text, "The number counts those not settled yet.") && !Has(text, "could not be read"));
    text = at("Whom to square", unread);  // "(1+)"
    CHECK(Has(text, square) && Has(text, "The number counts those not settled yet; \"+\": part of the way could not be read, so there may be more."));
    for (const fl::Faction& faction : Mini().factions.factions)
        player.pilot.standing[fl::ToLower(faction.nickname)] = 0.3;
    text = at("Whom to square", nobody);  // "(?)"
    CHECK(Has(text, square) && Has(text, "\"?\": part of the way could not be read, so there may be some.") && !Has(text, "The number counts"));
    text = at("Whom to square", MiniPatrols(), false);  // nobody's name has a number
    CHECK(Has(text, square) && !Has(text, "The number counts") && !Has(text, "could not be read"));
}

// "quiet" is said of scans. In green it reads as safe, so it is green only where nobody who shoots at the pilot flies:
// beside a system, as the sentence under it is, and for a whole way likewise.
TEST(page_black_market_a_quiet_system_full_of_enemies_is_not_green)
{
    const std::string foes = Made().systemNames[static_cast<size_t>(smuggle_install::System("Sf01"))];  // these never look for spice
    const std::string calm = Made().systemNames[static_cast<size_t>(smuggle_install::System("Sg01"))];
    const auto colours = [&](double standing) {
        fl::Situation pilot = Somebody();
        pilot.standing["fc_foe_grp"] = standing;
        Window window(ui::DrawBlackMarket, 900.0f, 1400.0f);
        window.frame.index = &Made();
        window.frame.patrols = &MadePatrols();
        window.frame.pilot = &pilot;
        window.Draw();
        CHECK(window.Click("ui: black market: row '" + Name("Sa01_01_Base") + " > " + Name("Sd01_01_Base") + "'"));
        CHECK(window.Click("ui: black market: way Quietest"));
        window.frame.tabFrames = 0;  // the places are logged again
        window.Draw();
        std::string all;
        for (const std::string& system : {foes, calm}) {
            float x = 0.0f, y = 0.0f;
            CHECK(Window::PlaceOf("ui: black market: link to system '" + system + "'", &x, &y));
            const float right = x + ImGui::CalcTextSize(system.c_str()).x * 0.5f + 4.0f;
            all += (all.empty() ? "" : ", ") + ColoursIn(right, y - 6.0f, right + 100.0f, y + 6.0f);
        }
        float x = 0.0f, y = 0.0f;
        CHECK(Window::PlaceOf("ui: black market: way Quietest", &x, &y));
        all += "; way: " + Said("ui: black market: way Quietest: ");
        const ImGuiTable* const ways = TableWith("How watched");
        CHECK(ways != nullptr);
        if (ways != nullptr)
            all += "; " + ColoursIn(ways->Columns[3].WorkMinX, y - 6.0f, ways->Columns[3].WorkMaxX, y + 6.0f);
        window.Click("ui: black market: way Balanced");  // the page keeps it
        std::printf("    %s\n", all.c_str());
        return all;
    };
    std::string all = colours(0.0);
    CHECK(Has(all, "; way: ") && Has(all, "quiet"));
    CHECK_EQ(all.substr(0, all.find(';')), std::string("good, good"));
    CHECK_EQ(all.substr(all.rfind(';')), std::string("; good"));
    all = colours(-0.7);
    CHECK_EQ(all.substr(0, all.find(';')), std::string("text, good"));
    CHECK_EQ(all.substr(all.rfind(';')), std::string("; text"));
}

// What a good brings for each and for a unit of hold space is one number for a good that takes one unit: it is said once.
TEST(page_black_market_what_it_brings_is_said_once)
{
    const fl::Situation pilot = Somebody();
    const auto page = [&pilot](const char* good) {
        Window window(ui::DrawBlackMarket, 800.0f, 1400.0f);
        window.frame.index = &Made();
        window.frame.patrols = &MadePatrols();
        window.frame.pilot = &pilot;
        window.Draw();
        CHECK(window.Click("ui: black market: row '" + Made().goodNames[static_cast<size_t>(smuggle_install::Good(good))] + "'"));
        const std::string text = Flat(window.Draw());
        const size_t at = text.find(" more for each");
        std::printf("    %s: %s\n", good, at == std::string::npos ? "(not there)" : text.substr(at - 6, 90).c_str());
        return at == std::string::npos ? std::string() : text.substr(at, text.find(" away.", at) - at);
    };
    const std::string spice = page("commodity_spice"), relics = page("commodity_relics");  // those take two
    CHECK(Has(spice, " more for each, ") && !Has(spice, "for a unit of hold space"));
    CHECK(Has(relics, " more for each, ") && Has(relics, " for a unit of hold space, "));
}

// That nobody is close to turning hostile is good news only for a pilot who has somebody left to lose.
TEST(page_reputation_nobody_left_to_lose)
{
    static fl::RepRules rules;
    fl::LoadRepRules(Mini().files.dataDir, Mini().factions, Mini().universe, &rules);
    Player player = Now("log-last.fl");
    player.pilot.cargo.clear();
    const auto top = [&player](double standing, const char* butOne = nullptr) {
        for (const fl::Faction& faction : Mini().factions.factions)
            player.pilot.standing[fl::ToLower(faction.nickname)] = standing;
        if (butOne != nullptr)
            player.pilot.standing[butOne] = 0.3;
        Window window(ui::DrawReputation, 800.0f, 600.0f);
        window.frame.known = window.frame.visited = &player.known;
        window.frame.pilot = &player.pilot;
        window.frame.repRules = &rules;
        return Flat(window.Draw());
    };
    const std::string calm = "No faction whose bases you know is close to turning hostile.", lost = "Every faction whose bases you know is hostile to you already.";
    std::string text = top(0.3);
    CHECK(Has(text, calm) && !Has(text, lost));
    text = top(-0.8);
    CHECK(!Has(text, calm) && Has(text, lost));
    text = top(-0.8, "li_n_grp");  // Planet Alpha is theirs
    CHECK(Has(text, calm) && !Has(text, lost));
}

// --- what is on the map, and how it is taken off again ----------------------------------------------------

namespace {

void (*g_page)(const ui::Frame&) = nullptr;
// As the window does before each frame of any page.
void AnyPage(const ui::Frame& frame)
{
    ui::KeepRunOnMapCurrent(frame);
    ui::KeepPickedRouteCurrent(frame);
    g_page(frame);
}

// The three pages in one window, handing each other what they hand each other in the real one.
struct Pages {
    explicit Pages(const Player& player, float width = 1140.0f, float height = 700.0f) : window(AnyPage, width, height)
    {
        g_page = ui::DrawTradeRoutes;
        window.frame.known = window.frame.visited = &player.known;
        window.frame.pilot = &player.pilot;
        window.frame.patrols = &MiniPatrols();
        window.Draw();
        ui::ClearTheMap(window.frame);  // the pages keep what another test has picked
        window.frame.shared->routeOwner = ui::kTabRoutes;
        window.Draw();
    }
    // What the page then says, in one line.
    std::string Show(void (*page)(const ui::Frame&))
    {
        g_page = page;
        window.frame.tabFrames = 0;
        window.frame.shared->showTab = -1;  // the window has brought it up
        if (page == ui::DrawMap)  // it tells of what it draws when it lays that out anew
            ImGui::GetIO().DisplaySize.x += (m_wider = !m_wider) ? 1.0f : -1.0f;
        stand_ins::Logged().clear();
        return Flat(window.Draw());
    }
    void NewerSave() { window.frame.knownVersion += 100000; window.Draw(); }
    bool Empty() const
    {
        const ui::Shared& on = *window.frame.shared;
        return on.routeGood == -1 && on.routeFrom == -1 && on.routeTo == -1 && on.routeWay.empty() && on.routeJumps.empty() && on.routeNote.empty();
    }
    bool PickRoute()
    {
        Show(ui::DrawTradeRoutes);
        return window.Click("ui: route row 1") && !Empty() && window.frame.shared->routeOwner == ui::kTabRoutes;
    }
    bool PutRun()
    {
        Show(ui::DrawBlackMarket);
        const bool picked = window.Click("ui: black market: row 'Planet Alpha > Gamma Outpost'");
        return picked && window.Click("ui: black market: button 'Show on map'") && !Empty() && window.frame.shared->routeOwner == ui::kTabBlackMarket;
    }
    static bool Told(const std::string& what)
    {
        float x = 0.0f, y = 0.0f;
        return Window::PlaceOf(what, &x, &y);
    }
    bool RouteIsLit()
    {
        const std::string text = Show(ui::DrawTradeRoutes);
        const bool strip = Has(text, "Show on map");
        CHECK_EQ(Told("ui: picked row"), strip);
        CHECK_EQ(Told("ui: route button 'clear'"), strip);
        CHECK_EQ(Has(text, "Clear"), strip);
        return strip;
    }
    // The Map with nothing on it: no button, and the line that says how to get something there.
    bool MapIsEmpty()
    {
        const std::string text = Show(ui::DrawMap);
        const bool none = Said("ui: map: no route picked") == "";
        CHECK_EQ(Empty(), none);
        CHECK_EQ(Told("ui: map: button 'Clear'"), !none);
        CHECK_EQ(Has(text, "Clear"), !none);
        return none;
    }

    Window window;

private:
    bool m_wider = false;
};

Player ATrader()
{
    Player player = Now("log-last.fl");
    for (const fl::Faction& faction : Mini().factions.factions)
        player.pilot.standing[faction.nickname] = 0.1;
    player.pilot.money = 100000.0;
    return player;
}

}  // namespace

// The Map's own button: there while a route or a run is drawn, beside the map or, in a narrow window, under it. It empties
// the map for good: nothing comes up from underneath, and no newer save brings anything back.
TEST(page_map_clear_empties_the_map)
{
    const Player player = ATrader();
    for (const float width : {1140.0f, 420.0f})
        for (const char* const what : {"a route", "a run", "a run over a route"}) {
            Pages pages(player, width, width > 500.0f ? 700.0f : 420.0f);
            CHECK(pages.MapIsEmpty() && !pages.RouteIsLit());
            if (std::string(what) != "a run")
                CHECK(pages.PickRoute() && pages.RouteIsLit());
            if (std::string(what) != "a route")
                CHECK(pages.PutRun());
            CHECK(!pages.MapIsEmpty());
            pages.NewerSave();
            CHECK(!pages.MapIsEmpty());  // it stays for as long as it is not cleared

            CHECK(pages.window.Click("ui: map: button 'Clear'"));
            CHECK(pages.Empty());
            CHECK_EQ(Said("ui: map: no route picked"), std::string());  // the page has followed
            CHECK(pages.MapIsEmpty() && !pages.RouteIsLit());
            for (int saves = 0; saves < 2; ++saves) {
                pages.NewerSave();
                CHECK(pages.MapIsEmpty() && !pages.RouteIsLit());
            }
            CHECK(pages.window.Click("ui: 'Round trip' box") && pages.window.Click("ui: 'Round trip' box"));  // the list made again
            CHECK(pages.MapIsEmpty() && !pages.RouteIsLit());
            pages.Show(ui::DrawBlackMarket);
            CHECK(pages.window.Click("ui: black market: row 'Planet Alpha > Beta Station'") && pages.window.Click("ui: black market: way Shortest"));
            CHECK(pages.MapIsEmpty());  // looking at runs and ways puts none there

            CHECK(pages.PickRoute() && !pages.MapIsEmpty() && pages.RouteIsLit());  // until the player picks again
        }
}

// The one in the strip of Trade Routes lets go of the route, and takes it off the map if it is what is drawn there.
TEST(page_trade_routes_clear_lets_go_of_the_route)
{
    const Player player = ATrader();
    for (const bool run : {false, true}) {
        Pages pages(player);
        CHECK(pages.PickRoute());
        if (run)
            CHECK(pages.PutRun());
        CHECK(pages.RouteIsLit());
        CHECK(pages.window.PointAt("ui: route button 'clear'"));
        CHECK(Has(Flat(pages.window.Draw(60)), run ? "Let go of this route." : "Let go of this route, and take it off the map."));
        CHECK(pages.window.Click("ui: route button 'clear'"));
        CHECK(!pages.RouteIsLit());
        CHECK_EQ(pages.Empty(), !run);
        CHECK_EQ(pages.window.frame.shared->showTab, -1);  // it stays on this page
        pages.NewerSave();
        CHECK(!pages.RouteIsLit());
        CHECK_EQ(pages.MapIsEmpty(), !run);
        CHECK_EQ(pages.window.frame.shared->routeOwner == ui::kTabBlackMarket, run);
        CHECK(pages.PickRoute() && pages.RouteIsLit());
    }
}

// A click on the row that is lit takes it anew, with the figures as of now: it does not let go of it, nor do two.
TEST(page_trade_routes_a_click_on_the_lit_row_keeps_it)
{
    const Player player = ATrader();
    Pages pages(player);
    CHECK(pages.PickRoute() && pages.PutRun() && pages.RouteIsLit());
    CHECK(pages.window.Click("ui: picked row"));
    CHECK(pages.window.frame.shared->routeOwner == ui::kTabRoutes && !pages.Empty());  // and brings it back to the map
    CHECK(pages.RouteIsLit());
    CHECK(pages.window.Click("ui: picked row") && pages.window.Click("ui: picked row"));
    CHECK(pages.RouteIsLit() && !pages.Empty());
}

// The button under a run: while the map draws that run by that way it takes it off. A route picked in Trade Routes is still
// picked then, and is not on the map until it is asked for.
TEST(page_black_market_remove_from_map)
{
    const Player player = ATrader();
    for (const bool route : {false, true}) {
        Pages pages(player);
        const std::string show = "ui: black market: button 'Show on map'", remove = "ui: black market: button 'Remove from map'";
        if (route)
            CHECK(pages.PickRoute());
        CHECK(pages.PutRun());
        CHECK(Has(pages.Show(ui::DrawBlackMarket), "Remove from map") && pages.Told(remove) && !pages.Told(show));
        CHECK(pages.window.Click("ui: black market: way Shortest"));  // the map follows
        CHECK(Has(pages.Show(ui::DrawBlackMarket), "Remove from map"));
        CHECK(pages.window.Click("ui: black market: row 'Planet Alpha > Beta Station'"));
        CHECK(Has(pages.Show(ui::DrawBlackMarket), "Show on map"));  // another run than the one that is drawn
        CHECK(pages.window.Click("ui: black market: row 'Planet Alpha > Gamma Outpost'"));
        CHECK(Has(pages.Show(ui::DrawBlackMarket), "Remove from map") && pages.window.PointAt(remove));
        CHECK(Has(Flat(pages.window.Draw(60)), "Takes this run off the map."));

        CHECK(pages.window.Click(remove));
        CHECK(pages.Empty());
        CHECK_EQ(pages.window.frame.shared->showTab, -1);  // it stays on this page
        CHECK(pages.Told(show));  // told of again without the page coming up anew
        CHECK(pages.MapIsEmpty());
        pages.NewerSave();
        CHECK(pages.MapIsEmpty());
        CHECK_EQ(pages.RouteIsLit(), route);
        CHECK(Has(pages.Show(ui::DrawBlackMarket), "Show on map"));
        CHECK(pages.window.Click("ui: black market: way Quietest") && pages.Empty());
        if (route) {
            pages.Show(ui::DrawTradeRoutes);
            CHECK(pages.window.Click("ui: route button 'map'") && !pages.MapIsEmpty() && pages.window.frame.shared->routeOwner == ui::kTabRoutes);
        }
        CHECK(pages.PutRun() && !pages.MapIsEmpty());
    }
}

// Without the money for any run the page opens on a good by itself. A press on the row of that very good is a pick like any other:
// from then on the good stays when a newer save would have the page open on something else. Nothing on the page moves for it.
TEST(page_black_market_a_press_on_what_is_up_already_picks_it)
{
    Player poor = Now("log-last.fl"), rich = ATrader();
    poor.pilot.money = 5.0;
    const std::string row = "ui: black market: row 'Gold'", shows = "ui: black market: shows ";
    for (const bool press : {false, true}) {
        Window window(ui::DrawBlackMarket, ui::kWindowWidth, ui::kWindowHeight);
        window.frame.known = window.frame.visited = &poor.known;
        window.frame.pilot = &poor.pilot;
        window.frame.patrols = &MiniPatrols();
        window.Draw();
        CHECK(window.Click("ui: black market: row 'How smuggling works'"));  // from here on nothing is left of an older pick
        static fl::Index other;
        other = Mini();
        window.frame.index = &other;
        window.Draw();
        window.frame.index = &Mini();
        window.frame.knownVersion += 100000;
        const std::string before = Flat(window.Draw());
        CHECK_EQ(Said(shows).substr(0, 23), std::string("good 'Gold', by itself;"));
        CHECK(Has(before, "do not buy any of it"));
        if (press) {
            stand_ins::Logged().push_back("(pressed)");
            CHECK(window.Click(row));
            CHECK_EQ(Flat(window.Draw()), before);
        }
        window.frame.pilot = &rich.pilot;  // the next save: now there are runs to fly
        window.frame.knownVersion += 100000;
        window.Draw();
        CHECK_EQ(Said(shows).substr(0, press ? 20 : 3), std::string(press ? "good 'Gold', picked;" : "run"));
        other = Mini();
    }
}
