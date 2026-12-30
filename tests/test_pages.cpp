// What the Black Market page puts on the screen (src/plugin/ui/black_market_tab.cpp), above all where something
// could not be read; and what the Log page says of saves that could not be. See page_window.h for how a page is
// drawn here.
#include "testing.h"

#include <cstdio>
#include <memory>
#include <string>
#include <vector>

#include "fldata/eventwords.h"
#include "page_window.h"
#include "plugin/data/game_data.h"
#include "plugin/data/memory.h"
#include "plugin/render/icons.h"

// What the pages use of the rest of the plugin: one font for everything, no pictures, no save folder.
namespace tv {
ImFont *g_testHeadingFont = nullptr, *g_testFigureFont = nullptr;  // null: the one font for everything
ImFont* style::HeadingFont() { return g_testHeadingFont; }
ImFont* style::FigureFont() { return g_testFigureFont; }
bool icons::Find(int, bool, Picture*) { return false; }
std::shared_ptr<const data::Scope> data::GetScope() { return nullptr; }
}  // namespace tv

namespace {

using namespace pages;
using tv::data::History;

// The page of a run with gold from Planet Alpha, and what it says of its ways.
struct Ways {
    std::string shortest, quietest;        // "1 jumps, patrols none, quiet, law scans: nowhere"
    std::string whoShortest, whoQuietest;  // at the pointer, above what the way takes off the ship
    std::string cut;                       // columns of the table that cut what is in them
};
std::string Above(const std::string& tooltip) { return tooltip.substr(0, tooltip.rfind(";Off the ship: ")); }
Ways WaysOf(const fl::PatrolMap& patrols, const char* to)
{
    Ways ways;
    const Player player = Now("log-last.fl");  // docked at Planet Alpha
    Window window(ui::DrawBlackMarket, 800.0f, 600.0f);
    window.frame.known = window.frame.visited = &player.known;
    window.frame.pilot = &player.pilot;
    window.frame.patrols = &patrols;
    window.Draw();
    CHECK(window.Click("ui: black market: row 'Planet Alpha > " + std::string(to) + "'"));
    CHECK(Has(Said("ui: black market: shows "), "run 'Planet Alpha > " + std::string(to) + "' with 'Gold'"));
    ways.shortest = Said("ui: black market: way Shortest: ");
    ways.quietest = Said("ui: black market: way Quietest: ");
    ways.cut = Cut("Patrols");
    CHECK(window.PointAt("ui: black market: way Shortest"));
    window.Draw(40);
    ways.whoShortest = Above(Said("ui: black market: tooltip of way Shortest: "));
    CHECK(window.PointAt("ui: black market: way Quietest"));
    window.Draw(40);
    ways.whoQuietest = Above(Said("ui: black market: tooltip of way Quietest: "));
    std::printf("    shortest: %s (%s)\n    quietest: %s (%s)\n", ways.shortest.c_str(), ways.whoShortest.c_str(), ways.quietest.c_str(), ways.whoQuietest.c_str());
    return ways;
}

}  // namespace

// Where everything could be read, that nobody comes near is known, and said.
TEST(page_black_market_a_way_nobody_watches)
{
    const Ways ways = WaysOf(QuietAlpha(), "Beta Station");
    CHECK_EQ(ways.shortest, std::string("1 jumps, patrols none, quiet, law scans: nowhere"));
    CHECK_EQ(ways.whoShortest, std::string("No patrol that looks for it comes near."));
    CHECK_EQ(ways.cut, std::string());
}

// Beta could not be read, and the run ends there. In Alpha nobody comes near, but that is not to say that nobody
// does further on.
TEST(page_black_market_a_way_that_could_not_be_read_is_not_a_quiet_one)
{
    const Ways ways = WaysOf(Unread(QuietAlpha(), "Bb01"), "Beta Station");
    CHECK_EQ(ways.shortest, std::string("1 jumps, patrols not known, not known, law scans: not known"));
    CHECK_EQ(ways.whoShortest, std::string("Who patrols here could not be read."));
    CHECK_EQ(ways.cut, std::string());
}

// With the law at the gate in Alpha, that is the least there is.
TEST(page_black_market_what_was_found_is_not_all_there_may_be)
{
    const Ways read = WaysOf(MiniPatrols(), "Beta Station");
    CHECK_EQ(read.shortest, std::string("1 jumps, patrols about 1, watched, law scans: Alpha"));
    CHECK_EQ(read.whoShortest, std::string("Alpha Navy in Alpha;Alpha Police in Alpha"));

    const Ways ways = WaysOf(Unread(MiniPatrols(), "Bb01"), "Beta Station");
    CHECK_EQ(ways.shortest, std::string("1 jumps, patrols about 1 or more, not known, law scans: Alpha"));
    CHECK_EQ(ways.whoShortest, std::string("Alpha Navy in Alpha;Alpha Police in Alpha;Who else patrols could not be read."));
    CHECK_EQ(ways.quietest, std::string("1 jumps, patrols not known, not known, law scans: Alpha"));  // less than one was found
    CHECK_EQ(ways.whoQuietest, ways.whoShortest);
    CHECK_EQ(ways.cut, std::string());  // "about 1 or more" is all there to read
}

// Only robbers were found, in Beta: where the law scans is not known, and nobody says "nowhere".
TEST(page_black_market_where_the_law_scans_is_not_known)
{
    const Ways read = WaysOf(QuietAlpha(), "Gamma Outpost");
    CHECK(Has(read.shortest, ", law scans: nowhere"));
    const Ways ways = WaysOf(Unread(QuietAlpha(), "Cc01"), "Gamma Outpost");
    CHECK(Has(ways.shortest, ", not known, law scans: not known"));
    CHECK_EQ(ways.whoShortest, std::string("Anglers (robbers) in Beta;Who else patrols could not be read."));
    CHECK_EQ(ways.cut, std::string());
}

// The second list has the runs to a base that turns the pilot away and those to one the story has closed.
TEST(page_black_market_the_list_of_what_cannot_be_flown)
{
    Player player = Now("log-now.fl");  // docked at Beta Station; the gold is sold at Planet Alpha, whose owners are hostile
    const auto list = [&player]() {
        Window window(ui::DrawBlackMarket, 1000.0f, 900.0f);
        window.frame.pilot = &player.pilot;
        window.frame.patrols = &MiniPatrols();
        const std::string text = window.Draw();
        CHECK(Has(Said("ui: black market: 1 goods, "), "0 runs open, 3 runs closed"));
        return text;
    };
    std::string text = list();
    CHECK(Has(text, "Cannot dock now"));
    CHECK(!Has(text, "Turned away now"));

    // Nobody minds the pilot, and the story has closed the station: nobody is turned away then.
    player.pilot.standing["li_n_grp"] = player.pilot.standing["li_p_grp"] = 0.1;
    player.pilot.closedBases.assign(Mini().universe.bases.size(), 0);
    player.pilot.closedBases[static_cast<size_t>(Mini().universe.FindBase("Aa01_01_Base"))] = 1;
    text = list();
    CHECK(Has(text, "Cannot dock now"));
    CHECK(!Has(text, "Turned away now"));
    CHECK(Has(text, "Planet Alpha is closed by the story for now"));
}

namespace {

// The same page with the best run up, by that patrol map.
struct Up {
    explicit Up(const fl::PatrolMap& map, const char* save = "log-last.fl", float width = 800.0f, float height = 600.0f)
        : player(Now(save)), patrols(map), window(ui::DrawBlackMarket, width, height)
    {
        window.frame.known = window.frame.visited = &player.known;
        window.frame.pilot = &player.pilot;
        window.frame.patrols = &patrols;
    }
    Player player;
    fl::PatrolMap patrols;
    Window window;
};

// Nobody minds the pilot, and nobody is glad of them either.
void NobodyMinds(fl::Situation* pilot)
{
    for (const fl::Faction& faction : Mini().factions.factions)
        pilot->standing[faction.nickname] = 0.3;
}

}  // namespace

// In the list the profit is in the colour of what it is worth and the level in that of the level, as in the table
// beside it; what stands between them is in neither.
TEST(page_black_market_a_run_s_numbers_have_a_colour_each)
{
    const auto numbers = [](const fl::PatrolMap& patrols) {
        Up up(patrols);
        NobodyMinds(&up.player.pilot);  // where somebody does, "quiet" is not green
        up.window.Draw();
        float x = 0.0f, y = 0.0f;
        CHECK(Window::PlaceOf("ui: black market: row 'Planet Alpha > Beta Station'", &x, &y));
        const std::string way = Said("ui: black market: way Balanced: ");
        std::printf("    %s\n", way.c_str());
        return ColoursIn(0.0f, y + 2.0f, 300.0f, y + ImGui::GetFontSize());  // under the bases' names and the tail of a "p"
    };
    CHECK_EQ(numbers(QuietAlpha()), std::string("good dim good"));     // "+7,500 · 1 jump · quiet"
    CHECK_EQ(numbers(MiniPatrols()), std::string("good dim warning"));  // watched
    fl::PatrolMap many = MiniPatrols();
    for (fl::PatrolStretch& stretch : In(many, "Aa01").stretches)
        stretch.metresPerPatrol /= 20.0;
    CHECK(Has(numbers(many), " dim bad"));                              // heavily watched
    CHECK(Has(numbers(Unread(QuietAlpha(), "Bb01")), " dim warning"));  // not known
}

// "Nobody on this way is hostile to you." is good news only where all of the way could be read.
TEST(page_black_market_whom_to_square_on_a_way_that_could_not_all_be_read)
{
    fl::Index index = Mini();
    index.baseOwner.assign(index.baseOwner.size(), -1);  // owners are listed also when there is nothing to square
    std::string colours;
    const auto square = [&](const fl::PatrolMap& patrols, bool owned) {
        Up up(patrols);
        NobodyMinds(&up.player.pilot);
        if (!owned)
            up.window.frame.index = &index;
        up.window.Draw();
        CHECK(up.window.Click("ui: black market: part 'Whom to square'"));
        const std::string text = Flat(up.window.Draw());
        float x = 0.0f, y = 0.0f;
        CHECK(Window::PlaceOf("ui: black market: part 'Whom to square'", &x, &y));
        colours = ColoursIn(310.0f, y + ImGui::GetFontSize(), 800.0f, 600.0f);
        return text;
    };
    CHECK(Has(square(QuietAlpha(), false), "Nobody on this way is hostile to you."));
    CHECK(Has(colours, "good"));

    std::string text = square(Unread(QuietAlpha(), "Bb01"), false);
    CHECK(!Has(text, "Nobody on this way is hostile to you."));
    CHECK(Has(text, "part of it could not be read"));
    CHECK(!Has(colours, "good") && Has(colours, "warning"));
    CHECK(Has(text, "Whom to square (?)"));  // not "(0)"

    // The same after those that are listed.
    text = square(QuietAlpha(), true);
    CHECK(!Has(text, "could not be read") && Has(text, "Whom to square (0)"));
    CHECK(Has(square(Unread(QuietAlpha(), "Bb01"), true), "Part of this way could not be read"));
}

// A standing a hair above the mark is not written as the mark beside the word "neutral".
TEST(page_black_market_a_hair_from_hostile)
{
    Up up(MiniPatrols());
    NobodyMinds(&up.player.pilot);
    up.player.pilot.standing["li_n_grp"] = -0.5999;  // Planet Alpha is theirs
    up.window.Draw();
    CHECK(up.window.Click("ui: black market: part 'Whom to square'"));
    const std::string text = up.window.Draw();
    CHECK(Has(text, "neutral (-0.599)"));
    CHECK(!Has(text, "neutral (-0.60)"));
}

// A press on "Show the ways" on a good's page brings the run's row into sight in the list, however far down it is.
TEST(page_black_market_show_the_ways_shows_the_row_as_well)
{
    Up up(MiniPatrols(), "log-last.fl", 800.0f, 330.0f);
    up.window.frame.iconSize = 240.0f;  // so tall that no two rows are in sight together
    up.window.Draw();
    CHECK(up.window.Click("ui: black market: row 'Gold'"));
    CHECK(Has(Said("ui: black market: shows "), "good 'Gold'"));
    const auto picked = [] {
        int corners = 0;
        const std::string colours = ColoursIn(0.0f, 0.0f, 300.0f, 330.0f, &corners);
        return Has(colours, "accent") ? corners : 0;  // the names of the row that is picked
    };
    CHECK(picked() > 0);
    CHECK(up.window.Click("ui: black market: button 'Show the ways'"));
    CHECK(Has(Said("ui: black market: shows "), "run 'Planet Alpha > "));
    up.window.Draw(4);
    CHECK(picked() > 0);
}

// The foot of the Log page counts the saves that could not be read. What the memory could not read back is one
// sentence for all of them (History::problems and leftOut, as WorkOutHistory in data/memory.cpp makes them).
TEST(page_log_counts_the_saves_that_could_not_be_read)
{
    std::vector<std::string> none;
    History history = tv::data::MakeHistory(fl::Catalog(Mini()), fl::ReadSnapshots(FixtureSaves() / "past", &none));
    CHECK(none.empty() && !history.line.empty());
    const auto foot = [&history](std::vector<std::string> files, int leftOut) {
        static int versions = 1000;
        history.version = ++versions;
        history.source = History::Source::Database;
        history.problems = std::move(files);
        history.leftOut = leftOut;
        if (leftOut > 0)
            history.problems.push_back(std::to_string(leftOut) + (leftOut == 1 ? " remembered save (computer.db) cannot be read back and is left out."
                                                                               : " remembered saves (computer.db) cannot be read back and are left out."));
        Window window(ui::DrawLog, 800.0f, 600.0f);
        window.frame.history = &history;
        const std::string text = window.Draw(), said = Said("ui: log: foot: ");
        const size_t end = said.rfind("; this is the one being played.");
        const std::string unread = end == std::string::npos ? "(no such foot: " + said + ")" : said.substr(end + std::string("; this is the one being played.").size());
        CHECK(unread.empty() ? !Has(text, "could not be read") : Has(text, unread.substr(1)));  // it is on the page as well
        return unread;
    };
    const std::string a = "a.fl: not a save game", b = "b.fl: cannot be opened";
    CHECK_EQ(foot({}, 0), std::string());
    CHECK_EQ(foot({a}, 0), std::string(" 1 save could not be read."));
    CHECK_EQ(foot({a, b}, 0), std::string(" 2 saves could not be read."));
    CHECK_EQ(foot({}, 1), std::string(" 1 save could not be read."));
    CHECK_EQ(foot({}, 4), std::string(" 4 saves could not be read."));
    CHECK_EQ(foot({a, b}, 4), std::string(" 6 saves could not be read."));
}

// With no save left that can be read, the page says so in place of the flights, and counts them the same way.
TEST(page_log_without_a_save_counts_them_too)
{
    History history;
    history.version = 2000;
    history.source = History::Source::Database;
    history.problems = {"a.fl: not a save game", "3 remembered saves (computer.db) cannot be read back and are left out."};
    history.leftOut = 3;
    Window window(ui::DrawLog, 800.0f, 600.0f);
    window.frame.history = &history;
    const std::string text = window.Draw();
    CHECK(Has(text, "No save game could be read. The log starts when the game next saves."));
    CHECK(Has(text, "4 saves could not be read."));
    CHECK(Has(text, "a.fl: not a save game") && Has(text, "3 remembered saves (computer.db) cannot be read back"));
}
