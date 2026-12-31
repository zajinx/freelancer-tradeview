// What is left out where there is not room for everything (src/plugin/ui/fit.h), and what the line at the top
// of the window says (src/plugin/ui/head_line.h). Also what the words beside the map are about while the pointer
// is on its way to them (src/plugin/ui/linger.h).
#include "testing.h"

#include <algorithm>
#include <cmath>
#include <string>
#include <vector>

#include "plugin/ui/fit.h"
#include "plugin/ui/head_line.h"
#include "plugin/ui/linger.h"

namespace {

namespace ui = tv::ui;

TEST(Fit_the_longest_of_several_that_there_is_room_for)
{
    const std::vector<float> widths = {200, 120, 60};
    CHECK_EQ(ui::StepThatFits(widths, 500), 0);
    CHECK_EQ(ui::StepThatFits(widths, 200), 0);
    CHECK_EQ(ui::StepThatFits(widths, 199), 1);
    CHECK_EQ(ui::StepThatFits(widths, 60), 2);
    CHECK_EQ(ui::StepThatFits(widths, 59), -1);
    CHECK_EQ(ui::StepThatFits({}, 500), -1);
}

TEST(Fit_pieces_go_from_the_end)
{
    const std::vector<float> widths = {50, 30, 40};
    CHECK_EQ(ui::PiecesThatFit(widths, 10, 140), 3);
    CHECK_EQ(ui::PiecesThatFit(widths, 10, 139), 2);
    CHECK_EQ(ui::PiecesThatFit(widths, 10, 90), 2);
    CHECK_EQ(ui::PiecesThatFit(widths, 10, 89), 1);
    CHECK_EQ(ui::PiecesThatFit(widths, 10, 49), 0);
    CHECK_EQ(ui::PiecesThatFit({}, 10, 49), 0);
}

// The routes' table, more or less: a good, a mark, a base, its price, a base, its price, units, jumps, profit.
std::vector<ui::FitColumn> Table(float good, float buy, float sell)
{
    return {{2.0f, good, true, 0}, {30, 28, false, 0}, {2.0f, buy, true, 0}, {60, 45, false, 1}, {2.0f, sell, true, 0},
            {60, 45, false, 1},    {50, 40, false, 2}, {50, 42, false, 3},   {80, 60, false, 0}};
}
constexpr float kPad = 8.0f;

// What a table laid out like that comes to: the room each column gets, 0 for one that is left out.
std::vector<float> Laid(const std::vector<ui::FitColumn>& columns, const ui::ColumnFit& fit, float room)
{
    float left = room, shares = 0.0f;
    for (size_t i = 0; i < columns.size(); ++i) {
        if (!fit.shown[i])
            continue;
        left -= kPad + (columns[i].shares ? 0.0f : fit.widths[i]);
        shares += columns[i].shares ? fit.widths[i] : 0.0f;
    }
    std::vector<float> widths;
    for (size_t i = 0; i < columns.size(); ++i)
        widths.push_back(!fit.shown[i] ? 0.0f : columns[i].shares ? left * fit.widths[i] / shares : fit.widths[i]);
    return widths;
}

std::string Shown(const ui::ColumnFit& fit)
{
    std::string shown;
    for (const char one : fit.shown)
        shown += one ? '1' : '0';
    return shown;
}

TEST(Fit_a_wide_table_stays_as_it_is)
{
    const std::vector<ui::FitColumn> table = Table(100, 200, 180);
    const float room = 330 + 9 * kPad + 3 * 200;
    const ui::ColumnFit fit = ui::FitColumns(table, room, kPad, 9);
    CHECK(fit.usual && fit.fits);
    CHECK_EQ(Shown(fit), std::string("111111111"));
    for (size_t i = 0; i < table.size(); ++i)
        CHECK_EQ(fit.widths[i], table[i].usual);
}

// One pixel less: the second name no longer has room in an equal share, but the first has some to spare.
TEST(Fit_names_take_from_each_other_before_anything_goes)
{
    const std::vector<ui::FitColumn> table = Table(100, 200, 180);
    const float room = 330 + 9 * kPad + 3 * 200 - 1;
    const ui::ColumnFit fit = ui::FitColumns(table, room, kPad, 9);
    CHECK(!fit.usual && fit.fits);
    CHECK_EQ(Shown(fit), std::string("111111111"));
    CHECK_EQ(fit.widths[8], 80.0f);
    const std::vector<float> laid = Laid(table, fit, room);
    CHECK(laid[0] >= 100 && laid[2] >= 200 && laid[4] >= 180);
    // What is left over goes to them alike.
    CHECK(std::fabs((laid[0] - 100) - (laid[2] - 200)) < 0.01f && std::fabs((laid[4] - 180) - (laid[2] - 200)) < 0.01f);
}

TEST(Fit_then_the_other_columns_get_what_they_need)
{
    const std::vector<ui::FitColumn> table = Table(100, 200, 180);
    const ui::ColumnFit fit = ui::FitColumns(table, 330 + 9 * kPad + 480 - 1, kPad, 9);
    CHECK(!fit.usual && fit.fits);
    CHECK_EQ(Shown(fit), std::string("111111111"));
    CHECK_EQ(fit.widths[3], 45.0f);
    CHECK_EQ(fit.widths[8], 60.0f);
}

TEST(Fit_then_columns_go_in_their_order)
{
    const std::vector<ui::FitColumn> table = Table(100, 200, 180);
    const float least = 28 + 45 + 45 + 40 + 42 + 60 + 9 * kPad + 480;  // with every column no wider than it has to be
    CHECK_EQ(Shown(ui::FitColumns(table, least, kPad, 9)), std::string("111111111"));
    CHECK_EQ(Shown(ui::FitColumns(table, least - 1, kPad, 9)), std::string("111010111"));  // both prices at once
    const float noPrices = least - 90 - 2 * kPad;
    CHECK_EQ(Shown(ui::FitColumns(table, noPrices, kPad, 9)), std::string("111010111"));
    CHECK_EQ(Shown(ui::FitColumns(table, noPrices - 1, kPad, 9)), std::string("111010011"));
    const float noUnits = noPrices - 40 - kPad;
    CHECK_EQ(Shown(ui::FitColumns(table, noUnits - 1, kPad, 9)), std::string("111010001"));
    const float noJumps = noUnits - 42 - kPad;
    const ui::ColumnFit last = ui::FitColumns(table, noJumps, kPad, 9);
    CHECK(last.fits);
    const ui::ColumnFit tooNarrow = ui::FitColumns(table, noJumps - 1, kPad, 9);
    CHECK(!tooNarrow.fits && !tooNarrow.usual);
    CHECK_EQ(Shown(tooNarrow), std::string("111010001"));
}

// A column that is left out gives its room to the rest, which may then be as wide as usual again.
TEST(Fit_what_stays_gets_its_usual_width_back)
{
    const std::vector<ui::FitColumn> table = Table(100, 200, 180);
    const ui::ColumnFit fit = ui::FitColumns(table, 28 + 45 + 45 + 40 + 42 + 60 + 9 * kPad + 480 - 1, kPad, 9);
    CHECK_EQ(fit.widths[8], 80.0f);
    CHECK_EQ(fit.widths[6], 50.0f);
}

TEST(Fit_goes_no_further_than_it_is_allowed_to)
{
    const std::vector<ui::FitColumn> table = Table(100, 200, 180);
    const ui::ColumnFit fit = ui::FitColumns(table, 500, kPad, 1);
    CHECK(!fit.fits);
    CHECK_EQ(Shown(fit), std::string("111010111"));
}

// From far too narrow to far too wide: nothing is cut that need not be, and a wider table has no fewer columns.
TEST(Fit_holds_for_every_width)
{
    for (const std::vector<ui::FitColumn>& table : {Table(100, 200, 180), Table(60, 60, 60), Table(300, 20, 90)}) {
        size_t before = 0;
        bool fitted = false;
        for (int room = 100; room < 1600; ++room) {
            const ui::ColumnFit fit = ui::FitColumns(table, static_cast<float>(room), kPad, 9);
            const std::vector<float> laid = Laid(table, fit, static_cast<float>(room));
            const size_t shown = static_cast<size_t>(std::count(fit.shown.begin(), fit.shown.end(), 1));
            CHECK(shown >= before);
            CHECK(fit.fits || !fitted);
            before = shown;
            fitted = fit.fits;
            for (size_t i = 0; i < table.size(); ++i) {
                CHECK(fit.shown[i] || table[i].goes > 0);
                CHECK(fit.widths[i] > 0.0f);  // also of one that is left out: it may come back
                if (fit.fits && fit.shown[i])
                    CHECK(laid[i] >= table[i].needs - 0.01f || (fit.usual && !table[i].shares));
            }
        }
        CHECK(fitted);
    }
}

// --- the line at the top of the window --------------------------------------------------------------

ui::HeadState Flying()
{
    ui::HeadState state;
    state.read = true;
    state.haveSave = true;
    state.pilot = "Trent \xC2\xB7 level 19";
    state.saveName = "AutoSave.fl";
    state.savedAt = "17:26";
    state.bases = 42;
    state.systems = 12;
    return state;
}

bool Has(const std::string& text, const char* part) { return text.find(part) != std::string::npos; }

TEST(HeadLine_who_flies_and_how_far_the_pages_reach)
{
    const ui::HeadLine line = ui::MakeHeadLine(Flying());
    CHECK_EQ(line.left, std::string("Trent \xC2\xB7 level 19"));
    CHECK(line.tone == ui::HeadLine::Tone::Plain);
    CHECK_EQ(line.right.size(), size_t(3));
    if (line.right.size() == 3) {
        CHECK_EQ(line.right[0], std::string("42 bases in 12 systems  \xC2\xB7  save 17:26"));
        CHECK_EQ(line.right[1], std::string("42 bases  \xC2\xB7  save 17:26"));
        CHECK_EQ(line.right[2], std::string("save 17:26"));
    }
    // Everything the two lines said, in full.
    CHECK(Has(line.more, "Only where you have been: 42 bases in 12 systems, as of that save."));
    CHECK(Has(line.more, "AutoSave.fl, 17:26"));
    CHECK(Has(line.more, "changes when the game writes one"));
    CHECK(Has(line.more, "show = all"));
    CHECK(!Has(line.more, "on landing"));  // when the game saves is not known
}

TEST(HeadLine_one_base_in_one_system)
{
    ui::HeadState state = Flying();
    state.bases = state.systems = 1;
    const ui::HeadLine line = ui::MakeHeadLine(state);
    CHECK_EQ(line.right.empty() ? std::string() : line.right[0], std::string("1 base in 1 system  \xC2\xB7  save 17:26"));
    CHECK(Has(line.more, "1 base in 1 system,"));
}

TEST(HeadLine_everything_shown)
{
    ui::HeadState state = Flying();
    state.showAll = true;
    const ui::HeadLine line = ui::MakeHeadLine(state);
    CHECK_EQ(line.right.empty() ? std::string() : line.right[0], std::string("every base and system"));
    CHECK(Has(line.more, "Showing every base and system, visited or not."));
    CHECK(Has(line.more, "AutoSave.fl, 17:26"));
    CHECK(!Has(line.more, "Only where you have been:"));
}

TEST(HeadLine_no_save_is_a_warning_that_is_always_in_sight)
{
    ui::HeadState state;
    state.read = true;
    ui::HeadLine line = ui::MakeHeadLine(state);
    CHECK(line.tone == ui::HeadLine::Tone::Warning);
    CHECK_EQ(line.left, std::string("No save game was found, so nothing counts as visited yet."));
    CHECK_EQ(line.left, std::string(ui::kNoSave));  // what the pages begin with
    CHECK(Has(line.more, "who is flying is not known"));
    CHECK(Has(line.more, "until a new game is first saved, and in multiplayer, where the server keeps your pilot"));  // both reasons there can be
    CHECK(Has(line.more, "set  show = all  in EXE\\TradeView.ini and start the game again"));
    CHECK(Has(line.more, "prices are those of your own game's files; a server can have others"));
    // With everything shown there is nothing to warn of: only the pilot is missing.
    state.showAll = true;
    line = ui::MakeHeadLine(state);
    CHECK(line.tone == ui::HeadLine::Tone::Dim);
    CHECK_EQ(line.left, std::string("No save game could be read, so who is flying is not known."));
    CHECK_EQ(line.right.empty() ? std::string() : line.right[0], std::string("every base and system"));
    CHECK(Has(line.more, "multiplayer, where the server keeps your pilot") && Has(line.more, "Showing every base and system"));
    CHECK(!Has(line.more, "show = all"));  // it is
}

TEST(HeadLine_on_a_server_without_a_save)
{
    ui::HeadState state;
    state.read = state.multiplayer = true;
    ui::HeadLine line = ui::MakeHeadLine(state);
    CHECK(line.tone == ui::HeadLine::Tone::Warning);
    CHECK_EQ(line.left, std::string("Multiplayer game: the server keeps your pilot, so nothing counts as visited."));
    CHECK_EQ(line.left, std::string(ui::kServerKeepsPilot));
    CHECK(line.right.empty());
    CHECK(Has(line.more, "set  show = all  in EXE\\TradeView.ini and start the game again"));
    CHECK(Has(line.more, "prices are those of your own game's files; a server can have others"));
    CHECK(!Has(line.more, "first saved"));
    state.showAll = true;
    line = ui::MakeHeadLine(state);
    CHECK(line.tone == ui::HeadLine::Tone::Dim);
    CHECK_EQ(line.left, std::string("Multiplayer game: the server keeps your pilot, so who is flying is not known."));
    CHECK_EQ(line.right.empty() ? std::string() : line.right[0], std::string("every base and system"));
    CHECK(Has(line.more, "Showing every base and system") && Has(line.more, "a server can have others") && !Has(line.more, "show = all"));
    // Nothing is said of it before the saves have been looked at.
    state.read = false;
    CHECK_EQ(ui::MakeHeadLine(state).left, std::string("Reading the game's last save..."));
}

// The most misleading case: all of it is about somebody the player is not flying now.
TEST(HeadLine_on_a_server_the_pilot_of_the_save_is_another)
{
    ui::HeadState state = Flying();
    const std::string pilot = state.pilot;
    state.multiplayer = true;
    for (const bool everything : {false, true}) {
        state.showAll = everything;
        const ui::HeadLine line = ui::MakeHeadLine(state);
        CHECK(line.tone == ui::HeadLine::Tone::Warning);
        CHECK_EQ(line.left, "Multiplayer game, but this is your single-player pilot: " + pilot);
        CHECK_EQ(line.right.size(), size_t(everything ? 2 : 3));
        CHECK(Has(line.more, "The pilot, credits, hold, standings, visited places and log in this window are those of your newest single-player save"));
        CHECK(Has(line.more, "AutoSave.fl, 17:26"));
        CHECK(Has(line.more, "a server can have others"));
        CHECK_EQ(Has(line.more, "show = all"), !everything);
    }
    state.pilot.clear();
    CHECK_EQ(ui::MakeHeadLine(state).left, std::string("Multiplayer game, and the single-player save does not say who is flying."));
}

TEST(HeadLine_a_save_without_its_pilot)
{
    ui::HeadState state = Flying();
    state.pilot.clear();
    const ui::HeadLine line = ui::MakeHeadLine(state);
    CHECK(line.tone == ui::HeadLine::Tone::Dim);
    CHECK_EQ(line.left, std::string("The save does not say who is flying."));
    CHECK_EQ(line.right.size(), size_t(3));
}

TEST(HeadLine_while_it_is_read_and_if_that_fails)
{
    ui::HeadState state;
    ui::HeadLine line = ui::MakeHeadLine(state);
    CHECK(line.tone == ui::HeadLine::Tone::Dim);
    CHECK_EQ(line.left, std::string("Reading the game's last save..."));
    CHECK_EQ(line.right.empty() ? std::string() : line.right[0], std::string("only where you have been"));
    state.showAll = true;
    line = ui::MakeHeadLine(state);
    CHECK_EQ(line.left, std::string("Reading the game's last save..."));
    CHECK_EQ(line.right.empty() ? std::string() : line.right[0], std::string("every base and system"));
    state.failed = true;  // the page below says what went wrong
    line = ui::MakeHeadLine(state);
    CHECK(line.left.empty());
    CHECK_EQ(line.right.size(), size_t(2));
    state.showAll = false;
    line = ui::MakeHeadLine(state);
    CHECK(line.left.empty() && line.right.empty() && line.more.empty());
}

// Of several lengths each is shorter than the one before it.
TEST(HeadLine_gives_way_in_steps)
{
    for (int i = 0; i < 32; ++i) {
        ui::HeadState state = Flying();
        state.multiplayer = (i & 16) != 0;
        state.read = (i & 1) != 0;
        state.showAll = (i & 2) != 0;
        state.haveSave = (i & 4) != 0;
        if ((i & 8) != 0)
            state.pilot.clear();
        const ui::HeadLine line = ui::MakeHeadLine(state);
        CHECK(!line.left.empty());
        for (size_t k = 1; k < line.right.size(); ++k)
            CHECK(line.right[k].size() < line.right[k - 1].size());
        CHECK(!line.more.empty());
    }
}

// --- the words beside the map -----------------------------------------------------------------------

TEST(Linger_the_first_one_at_once_and_another_after_a_moment)
{
    ui::Linger linger;
    CHECK_EQ(linger.Now(-1, false, 1.0), -1);
    CHECK_EQ(linger.Now(7, false, 1.1), 7);
    CHECK_EQ(linger.Now(8, false, 1.2), 7);
    CHECK_EQ(linger.Now(8, false, 1.3), 7);
    CHECK_EQ(linger.Now(8, false, 1.36), 8);
}

TEST(Linger_the_pointer_can_cross_others_on_its_way_to_the_words)
{
    ui::Linger linger;
    linger.Now(7, false, 0.0);
    double time = 0.0;
    for (const int crossed : {-1, 8, -1, 9, 8, -1}) {  // each for a tenth of a second
        CHECK_EQ(linger.Now(crossed, false, time += 0.05), 7);
        CHECK_EQ(linger.Now(crossed, false, time += 0.05), 7);
    }
    CHECK_EQ(linger.Now(-1, true, time += 0.05), 7);
    CHECK_EQ(linger.Now(-1, true, time += 60.0), 7);  // and they stay for as long as they are read
    CHECK_EQ(linger.Now(-1, false, time += 0.05), 7);
    CHECK_EQ(linger.Now(-1, false, time += 0.7), -1);
}

TEST(Linger_over_none_they_go_after_a_while)
{
    ui::Linger linger;
    linger.Now(7, false, 0.0);
    CHECK_EQ(linger.Now(-1, false, 0.1), 7);
    CHECK_EQ(linger.Now(-1, false, 0.6), 7);
    CHECK_EQ(linger.Now(-1, false, 0.71), -1);
    CHECK_EQ(linger.Now(-1, true, 0.8), -1);  // nothing to keep
    linger.Now(7, false, 0.9);
    linger.Forget();
    CHECK_EQ(linger.Now(-1, false, 1.0), -1);
}

}  // namespace
