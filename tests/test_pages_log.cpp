// The Log page (src/plugin/ui/log_tab.cpp): what it counts and what it says of what it does not know. See
// page_window.h for how a page is drawn here.
#include "testing.h"

#include <algorithm>
#include <cmath>
#include <cstdint>
#include <cstdio>
#include <memory>
#include <string>
#include <vector>

#include "fldata/eventwords.h"
#include "fldata/flhash.h"
#include "page_window.h"
#include "plugin/data/game_data.h"
#include "plugin/data/memory.h"
#include "plugin/ui/ui_common.h"

namespace {

using namespace pages;
using tv::data::History;

int NextVersion()
{
    static int versions = 5000;
    return ++versions;
}

// A history of that many saves, a minute apart, without a word about what happened between them.
History Saves(int count)
{
    History history;
    history.version = NextVersion();
    history.career = 0;
    history.careers = 1;
    double credits = 20000.0;
    for (int i = 0; i < count; ++i) {
        History::Moment moment;
        moment.file = "AutoSave.fl";
        moment.savedAt = 1000u + static_cast<uint64_t>(i);
        moment.written = "2026-12-26 19:04";
        moment.secondsPlayed = 60.0 * i;
        credits += 900.0 * std::sin(i * 0.013) + 700.0 * std::sin(i * 0.11);
        moment.credits = credits;
        moment.level = 1 + i * 20 / count;
        moment.career = 0;
        moment.onLine = true;
        history.moments.push_back(moment);
        history.line.push_back(i);
    }
    history.standing.assign(Mini().factions.factions.size(), std::vector<double>());
    for (std::vector<double>& standing : history.standing)
        for (int i = 0; i < count; ++i)
            standing.push_back(0.8 * std::sin(i * 0.004));
    history.ledger.first = history.moments.front().credits;
    history.ledger.last = history.moments.back().credits;
    history.ledger.seconds = history.moments.back().secondsPlayed;
    return history;
}

// The totals beside the views, as they are written to the log: "visited 2 of 4 systems, 2 of 4 bases".
std::string Visited(const char* save, bool everything, const fl::Index* index = nullptr, const char* alsoAt = nullptr)
{
    const Player player = Now("log-last.fl");
    fl::Known known = KnownFrom(Mini().universe, save);
    if (alsoAt != nullptr)
        known.bases[static_cast<size_t>(Mini().universe.FindBase(alsoAt))] = 1;
    tv::data::Career career;
    career.version = NextVersion();
    career.saves.push_back({"AutoSave.fl", "2026-12-26 19:04", "", player.pilot});
    Window window(ui::DrawLog, 800.0f, 600.0f);
    if (index != nullptr)
        window.frame.index = index;
    window.frame.known = everything ? nullptr : &known;
    window.frame.visited = &known;
    window.frame.pilot = &player.pilot;
    window.frame.career = &career;
    window.Draw();
    const std::string said = Said("ui: log: totals: ");
    const size_t at = said.find("visited ");
    return at == std::string::npos ? said : said.substr(at);
}

}  // namespace

// What there is to visit is what the Map has, and the bases that something in space leads into. The made-up install
// has 5 systems, one of which the game's own map never shows, and 7 bases, three of which no ship can land at.
TEST(page_log_counts_the_places_a_pilot_can_get_to)
{
    CHECK_EQ(Visited("two-systems.fl", false), std::string("visited 2 of 4 systems, 2 of 4 bases"));
    CHECK_EQ(Visited("four-systems.fl", false), std::string("visited 4 of 4 systems, 4 of 4 bases"));
    CHECK_EQ(Visited("log-epsilon.fl", false), std::string("visited 5 of 5 systems, 4 of 4 bases"));  // no secret any more, and landed on
    CHECK_EQ(Visited("four-systems.fl", false, nullptr, "Dd01_02_Base"), std::string("visited 4 of 4 systems, 5 of 5 bases"));  // the story brought them there

    fl::Index index = Mini();
    for (fl::Base& base : index.universe.bases)
        if (base.nickname != "Bb01_01_Base")
            base.docks = 0;
    CHECK_EQ(Visited("two-systems.fl", false, &index), std::string("visited 2 of 4 systems, 2 of 2 bases"));
}

// With everything shown the pilot has still been where they have been.
TEST(page_log_counts_the_places_also_with_everything_shown)
{
    CHECK_EQ(Visited("two-systems.fl", true), std::string("visited 2 of 4 systems, 2 of 4 bases"));
}

// Where the window has no room for all of them the last ones are left out, and the pointer has them all.
TEST(page_log_totals_in_a_narrow_window)
{
    const Player player = Now("log-last.fl");
    const fl::Known known = KnownFrom(Mini().universe, "two-systems.fl");
    tv::data::Career career;
    career.version = NextVersion();
    career.saves.push_back({"AutoSave.fl", "2026-12-26 19:04", "", player.pilot});
    Window window(ui::DrawLog, 420.0f, 400.0f);
    window.frame.known = window.frame.visited = &known;
    window.frame.pilot = &player.pilot;
    window.frame.career = &career;
    window.Draw();
    int shown = 0, all = 0;
    float from = 0.0f, to = 0.0f, y = 0.0f, views = 0.0f;
    CHECK_EQ(std::sscanf(Said("ui: log: line of totals: ").c_str(), "%d of %d shown, from %f to %f at %f, the views end at %f", &shown, &all, &from, &to, &y, &views), 6);
    std::printf("    %d of %d fit\n", shown, all);
    CHECK(shown > 0 && shown < all && from > views && to <= 420.0f);
    CHECK_EQ(all, 5);
    ImGui::GetIO().AddMousePosEvent((from + to) * 0.5f, y);
    const std::string text = Flat(window.Draw(30));
    CHECK(Has(text, "As of the newest save:") && Has(text, "Time flown: 5 h 10 min") && Has(text, "Kills: 15") && Has(text, "Missions flown: 4"));
    CHECK(Has(text, "Systems visited: 2 of 4") && Has(text, "Bases visited: 2 of 4"));
}

// The ledger's best runs: a base that is a guess is said to be one, and what hangs on it is "about" that much.
TEST(page_log_a_run_between_guessed_bases_says_so)
{
    const fl::Catalog catalog(Mini());
    const auto place = [&](const char* base) {
        const int at = Mini().universe.FindBase(base);
        return catalog.At(Mini().universe.bases[static_cast<size_t>(at)].system, at);
    };
    History history = Saves(3);
    fl::Ledger::Run run;
    run.good = catalog.Good(fl::CreateId("commodity_gold"));
    run.from = place("Aa01_01_Base");
    run.to = place("Dd01_01_Base");
    run.units = 30;
    run.spent = 3000.0;
    run.earned = 10500.0;
    run.trips = 1;
    run.seconds = 3600.0;
    run.addsUp = false;
    fl::Ledger::Run sure = run;
    sure.addsUp = true;
    fl::Ledger::Run found = run;
    found.origin = fl::Ledger::Run::Origin::PickedUp;
    found.from = fl::Place();
    found.spent = 0.0;
    history.ledger.runs = {run, sure, found};
    history.ledger.otherIncome = 100.0;
    std::string cut;  // columns that cut what is in them
    const auto ledger = [&history, &cut](float width) {
        history.version = NextVersion();
        Window window(ui::DrawLog, width, 700.0f);
        window.frame.history = &history;
        window.Draw();
        CHECK(window.Click("ui: log: view 'Ledger'"));
        const std::string text = Flat(window.Draw());
        cut = Cut("Goods");
        return text;
    };
    std::string text = ledger(800.0f);
    CHECK_EQ(Said("ui: log: run 1: "), std::string("30 Gold, Planet Alpha > Delta Base, about +7,500, 7,500 an hour"));
    CHECK_EQ(Said("ui: log: run 2: "), std::string("30 Gold, Planet Alpha > Delta Base, +7,500, 7,500 an hour"));
    CHECK_EQ(Said("ui: log: run 3: "), std::string("30 Gold, picked up > Delta Base, about +10,500, 10,500 an hour"));
    CHECK(Has(text, "| 30 | | | about +7,500 | 7,500 |"));  // (names that lead somewhere are not in this record)
    CHECK(Has(text, "| 30 | | | +7,500 | 7,500 |"));
    CHECK(Has(text, "| 30 | picked up | | about +10,500 | 10,500 |"));
    CHECK(Has(text, "Where it says \"about\", the saves do not show for certain where it was traded, or for how much."));  // and why
    CHECK_EQ(cut, std::string());
    // In a narrow window the names stay whole.
    ledger(532.0f);
    CHECK_EQ(cut, std::string());

    history.ledger.runs = {sure};
    text = ledger(800.0f);
    CHECK(!Has(text, "about"));

    // Mission pay has a line of its own: what is in "Other income" is only the pay the saves do not name. The bar's
    // tooltip explains it with the same words.
    const std::string usually = "the saves cannot break down: usually loot sold along the way, and mission pay the saves do not name.";
    CHECK(Has(text, "Other income is what " + usually));
    const std::vector<fl::Purpose> purposes = fl::PurposesOf(history.ledger);
    CHECK(!purposes.empty() && std::string(purposes.front().name) == "Other income" && Has(purposes.front().note, usually));
}

// Where a save follows one that by the computer's clock was made later, that is a reading: the flight has a dim "?"
// beside its date, and says why at the pointer and, opened, before anything else. (The list has the newest flight at
// the top, so the one before it is the one below.)
TEST(page_log_a_flight_against_the_clock_is_a_reading)
{
    const fl::Catalog catalog(Mini());
    const auto place = [&](const char* base) {
        const int at = Mini().universe.FindBase(base);
        return catalog.At(Mini().universe.bases[static_cast<size_t>(at)].system, at);
    };
    // Saves 0 to 4 are on the line, 5 and 6 were flown from save 1 and gone back on.
    History history = Saves(7);
    const auto flown = [&](int first, int last, const char* from, const char* to) {
        fl::Flight flight;
        flight.first = first;
        flight.last = last;
        flight.from = place(from);
        flight.to = place(to);
        flight.seconds = 60.0;
        return flight;
    };
    history.line = {0, 1, 2, 3, 4};
    history.flights = {flown(0, 1, "Aa01_01_Base", "Bb01_01_Base"), flown(1, 2, "Bb01_01_Base", "Aa01_01_Base"), flown(2, 4, "Aa01_01_Base", "Bb01_01_Base")};
    History::OffLine off;
    off.from = 1;
    off.moments = {5, 6};
    off.flights = {flown(1, 5, "Bb01_01_Base", "Dd01_01_Base"), flown(5, 6, "Dd01_01_Base", "Bb01_01_Base")};
    history.offLine = {off};
    history.flightsOffLine = 2;

    const char* const rows[] = {"flight 1", "flight 2", "flight 3", "back flight 1", "back flight 2"};  // the newest first
    std::string said[5], first[5], marks[5], tip;
    const auto draw = [&] {
        history.version = NextVersion();
        Window window(ui::DrawLog, 800.0f, 900.0f);
        window.frame.history = &history;
        window.Draw();
        if (Said("ui: log: back flight 1: ") == "(no such line)")  // it stays open from one window to the next
            CHECK(window.Click("ui: log: gone back on"));
        window.Draw();
        for (int i = 0; i < 5; ++i) {
            const std::string row = std::string("ui: log: ") + rows[i];
            said[i] = Said(row + ": ");
            float x = 0.0f, y = 0.0f;
            marks[i] = Window::PlaceOf(row + " doubt", &x, &y) ? ColoursIn(x - 5.0f, y - 7.0f, x + 5.0f, y + 7.0f) : "none";
        }
        CHECK(window.PointAt("ui: log: flight 2"));
        window.Draw(60);
        tip = Said("ui: log: tooltip of flight 2: ");
        for (int i = 4; i >= 0; --i) {  // from below, so that the others stay where they are
            const size_t before = stand_ins::Logged().size();
            CHECK(window.Click(std::string("ui: log: ") + rows[i]));
            window.Draw();
            first[i] = "(nothing)";
            const std::string says = std::string("ui: log: ") + rows[i] + " says: ";
            for (size_t line = before; line < stand_ins::Logged().size() && first[i] == "(nothing)"; ++line)
                if (stand_ins::Logged()[line].compare(0, says.size(), says) == 0)
                    first[i] = stand_ins::Logged()[line].substr(says.size());
            CHECK(window.Click(std::string("ui: log: ") + rows[i]));  // and shut again
        }
    };
    draw();
    for (int i = 0; i < 5; ++i) {
        CHECK(Has(said[i], "| 2026-12-26 19:04 |"));
        CHECK_EQ(marks[i], std::string("none"));
        CHECK_EQ(first[i], std::string("Nothing that the saves would tell."));
    }
    CHECK_EQ(tip, std::string("(no such line)"));

    for (const int save : {2, 4, 5, 6})
        history.moments[static_cast<size_t>(save)].againstClock = true;
    history.flights[1].againstClock = history.flights[2].againstClock = true;
    history.offLine[0].flights[0].againstClock = history.offLine[0].flights[1].againstClock = true;
    draw();
    const std::string either = " Either the clock was wrong, or this was flown first and given up.";
    CHECK_EQ(first[0], "The computer's clock has a save of this flight before the one it follows." + either);  // save 3, on the way, is as it should be
    CHECK_EQ(first[1], "The computer's clock has this before the flight below." + either);
    CHECK_EQ(first[2], std::string("Nothing that the saves would tell."));
    CHECK_EQ(first[3], "The computer's clock has this before the flight below." + either);
    CHECK_EQ(first[4], "The computer's clock has this before the flight it left from." + either);
    CHECK_EQ(tip, "The computer's clock has this before the flight below." + either);
    for (int i = 0; i < 5; ++i) {
        CHECK(Has(said[i], i == 2 ? "| 2026-12-26 19:04 |" : "| 2026-12-26 19:04 ? |"));
        CHECK_EQ(marks[i], std::string(i == 2 ? "none" : "dim"));  // a doubt, and no error
    }
}

// However many saves there are, the chart draws no more dots than can be told apart. The newest has its own always.
TEST(page_log_chart_of_thousands_of_saves)
{
    const auto corners = [](int saves) {
        const History history = Saves(saves);
        Window window(ui::DrawLog, 800.0f, 600.0f);
        window.frame.history = &history;
        window.Draw();
        CHECK(window.Click("ui: log: view 'Ledger'"));
        window.Draw();
        CHECK(Has(Said("ui: log: chart: "), std::to_string(saves) + " points"));
        float x = 0.0f, y = 0.0f;
        CHECK(Window::PlaceOf("ui: log: chart's newest point", &x, &y));
        CHECK(Has(ColoursIn(x - 5.0f, y - 5.0f, x + 6.0f, y + 6.0f), "accent"));
        return ImGui::GetDrawData()->TotalVtxCount;
    };
    const int few = corners(10), many = corners(5000);
    std::printf("    the page has %d corners with 10 saves and %d with 5,000\n", few, many);
    CHECK(many - few < 5000 * 20);  // the line and the ground under it take 12 for each save, a dot 50
}

// Those that are left out are the ones that would lie on another, and of any number of saves the last one is there.
TEST(page_dots_that_can_be_told_apart)
{
    using Points = std::vector<fl::DrawPoint>;
    const auto drawn = [](const Points& points) { return ui::DotsToDraw(points, 3.0f); };
    CHECK(drawn({}).empty());
    CHECK(drawn({{5.0f, 5.0f}}) == std::vector<size_t>{0});
    CHECK((drawn({{0.0f, 0.0f}, {10.0f, 0.0f}, {20.0f, 0.0f}}) == std::vector<size_t>{0, 1, 2}));
    CHECK((drawn({{10.0f, 10.0f}, {10.4f, 10.0f}, {10.0f, 40.0f}, {10.4f, 10.2f}}) == std::vector<size_t>{0, 2, 3}));  // the newest, though it lies on the first
    CHECK((drawn({{30.0f, 7.0f}, {90.0f, 7.0f}, {30.0f, 7.0f}, {60.0f, 7.0f}}) == std::vector<size_t>{0, 1, 3}));      // not only on the one before
    Points many;
    for (int i = 0; i < 100000; ++i)
        many.push_back({static_cast<float>(i % 300), static_cast<float>(i / 300 % 90)});
    const std::vector<size_t> some = drawn(many);
    CHECK(some.size() <= 101 * 31 + 1);
    CHECK_EQ(some.back(), many.size() - 1);
    CHECK(std::is_sorted(some.begin(), some.end()));
}

// "Credits in and out": a sum that hangs on the listed prices of today says "about", one that the saves have does not.
TEST(page_log_the_ledgers_sums_say_what_is_worked_out)
{
    History history = Saves(3);
    history.ledger.first = 1000.0;
    history.ledger.last = 2700.0;
    history.ledger.missions = 5000.0;
    history.ledger.ships = -2000.0;
    history.ledger.otherCosts = -1300.0;
    history.ledger.guessed.ships = true;
    history.version = NextVersion();
    Window window(ui::DrawLog, 800.0f, 700.0f);
    window.frame.history = &history;
    window.Draw();
    CHECK(window.Click("ui: log: view 'Ledger'"));
    const std::string text = Flat(window.Draw());
    CHECK_EQ(Said("ui: log: purpose: Mission pay "), std::string("+5,000"));
    CHECK_EQ(Said("ui: log: purpose: Ships "), std::string("about -2,000"));
    CHECK_EQ(Said("ui: log: purpose: Other costs "), std::string("-1,300"));
    CHECK(Has(text, "| Mission pay | +5,000 |"));
    CHECK(Has(text, "| Ships | about -2,000 |"));
    CHECK(Has(text, "| Other costs | -1,300 |"));
}
