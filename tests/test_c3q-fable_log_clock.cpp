// c3q-fable: the Log page over a history that is made from save files, not put together by hand, in which a save
// stands against the computer's clock (tests/test_pages_log.cpp has the page with a hand-made history). The six
// fixture saves of one career are copied into a folder of their own, one of them with the stamp inside it put back.
#include "testing.h"

#include <cstdio>
#include <filesystem>
#include <fstream>
#include <iterator>
#include <string>
#include <vector>

#include "fixture_install.h"
#include "fixture_saves.h"
#include "fldata/snapshot.h"
#include "page_window.h"
#include "plugin/data/memory.h"
#include "plugin/ui/ui_common.h"

namespace {

namespace fs = std::filesystem;
using namespace pages;
using tv::data::History;

std::string Bytes(const fs::path& path)
{
    std::ifstream in(path, std::ios::binary);
    return std::string(std::istreambuf_iterator<char>(in), std::istreambuf_iterator<char>());
}

// The career in a folder of its own; in the fixture `file` the stamp inside it, `was`, is replaced by `stamp`.
History CareerStamped(const char* name, const char* file, const char* was, const char* stamp)
{
    const fs::path folder = MiniInstall() / "scratch" / "c3q-fable" / name;
    std::error_code ec;
    fs::remove_all(folder, ec);
    fs::create_directories(folder, ec);
    // log-1: in space, 15 min played. log-2: on Planet Alpha, 1 h 30. log-3: on Beta Station, 3 h 30, gone back on.
    // log-now: on Beta Station, 4 h 05. log-later: in space in Delta, 4 h 33. log-last: on Planet Alpha, 5 h 10.
    const char* const files[][2] = {{"log-1.fl", "Save1a01.fl"},   {"log-2.fl", "Save1a02.fl"},     {"log-3.fl", "Save1a03.fl"},
                                    {"log-now.fl", "Save1a04.fl"}, {"log-later.fl", "Save1a05.fl"}, {"log-last.fl", "AutoSave.fl"}};
    for (const auto& one : files) {
        std::string text = Bytes(FixtureSaves() / one[0]);
        CHECK(!text.empty());
        if (std::string(one[0]) == file) {
            const size_t at = text.find(was);
            CHECK(at != std::string::npos);
            if (at != std::string::npos)
                text.replace(at, std::string(was).size(), stamp);
        }
        std::ofstream(folder / one[1], std::ios::binary) << text;
    }
    std::vector<std::string> problems;
    std::vector<fl::Snapshot> saves = fl::ReadSnapshots(folder, &problems);
    CHECK(problems.empty());
    CHECK_EQ(saves.size(), static_cast<size_t>(6));
    for (fl::Snapshot& save : saves)
        save.written = 0;  // the files were written a moment ago: only the stamps inside them say when
    History history = tv::data::MakeHistory(fl::Catalog(Mini()), saves);
    static int versions = 77000;
    history.version = ++versions;
    fs::remove_all(folder, ec);
    return history;
}

struct Page {
    std::string row[3];    // what the list says of the three newest flights
    std::string first[3];  // the first line of each, opened
    std::string tip;       // at the pointer on the newest
    int flights = 0;
};

Page Drawn(const History& history)
{
    Page page;
    Window window(ui::DrawLog, 800.0f, 900.0f);
    window.frame.history = &history;
    window.Draw();
    for (int i = 0; i < 3; ++i)
        page.row[i] = Said("ui: log: flight " + std::to_string(i + 1) + ": ");
    std::sscanf(Said("ui: log: flights: ").c_str(), "%d on the line", &page.flights);
    if (window.PointAt("ui: log: flight 1")) {
        window.Draw(60);
        page.tip = Said("ui: log: tooltip of flight 1: ");
    }
    for (int i = 2; i >= 0; --i) {  // from below, so that the others stay where they are
        const std::string row = "ui: log: flight " + std::to_string(i + 1), says = row + " says: ";
        const size_t before = stand_ins::Logged().size();
        if (!window.Click(row))
            continue;
        window.Draw();
        page.first[i] = "(nothing)";
        for (size_t line = before; line < stand_ins::Logged().size() && page.first[i] == "(nothing)"; ++line)
            if (stand_ins::Logged()[line].compare(0, says.size(), says) == 0)
                page.first[i] = stand_ins::Logged()[line].substr(says.size());
        window.Click(row);  // and shut again
    }
    return page;
}

}  // namespace

// With the stamps as the fixtures have them nothing is in doubt. With one save's stamp put back, the history still
// has it follow the save with the most played before it, marks the link, and the page says so on the flight that the
// link is in: a dim "?" after its date, the sentence at the pointer and, opened, before anything else.
TEST(c3q_fable_log_a_save_file_against_the_clock_reads_as_a_doubt)
{
    const std::string either = " Either the clock was wrong, or this was flown first and given up.";
    const std::string below = "The computer's clock has this before the flight below." + either;
    const std::string within = "The computer's clock has a save of this flight before the one it follows." + either;

    const History straight = CareerStamped("straight", "none", "", "");
    CHECK_EQ(straight.flights.size(), static_cast<size_t>(3));
    for (const fl::Flight& flight : straight.flights)
        CHECK(!flight.againstClock);
    const Page plain = Drawn(straight);
    CHECK_EQ(plain.flights, 3);
    for (int i = 0; i < 3; ++i) {
        CHECK(!Has(plain.row[i], " ? |"));
        CHECK(!Has(plain.first[i], "clock"));
    }
    CHECK_EQ(plain.tip, std::string("(no such line)"));

    // The newest save, the third of its flight, stamped seven minutes after the first of that flight, which has 65
    // minutes less played: the save in the middle is then later by the clock than the one that follows it.
    const History last = CareerStamped("last", "log-last.fl", "tstamp = 31298749,1639287296", "tstamp = 31298741,1293992960");
    // The same flights along the same saves: the clock was overruled, nothing was "gone back on" for it.
    CHECK_EQ(last.flights.size(), straight.flights.size());
    CHECK_EQ(last.flightsOffLine, straight.flightsOffLine);
    CHECK_EQ(last.line.size(), straight.line.size());
    if (last.flights.size() == 3) {
        CHECK(last.flights[2].againstClock);
        CHECK(!last.flights[1].againstClock && !last.flights[0].againstClock);
        CHECK(last.moments[static_cast<size_t>(last.flights[2].last)].againstClock);
        const Page page = Drawn(last);
        CHECK_EQ(page.flights, 3);
        CHECK(Has(page.row[0], " ? |"));
        CHECK(!Has(page.row[1], " ? |") && !Has(page.row[2], " ? |"));
        CHECK_EQ(page.tip, within);
        CHECK_EQ(page.first[0], within);
        CHECK(!Has(page.first[1], "clock") && !Has(page.first[2], "clock"));
        std::printf("    the newest save stamped before the one it follows: %s\n    as the fixtures have it: %s\n", page.row[0].c_str(), plain.row[0].c_str());
    }

    // The save a flight ends with, the next after the one it begins with, stamped seven minutes before that one,
    // which has 2 h 35 less played: the whole flight is then earlier by the clock than the flight before it.
    const History whole = CareerStamped("whole", "log-now.fl", "tstamp = 31298740,1293992960", "tstamp = 31298700,1293992960");
    CHECK_EQ(whole.flights.size(), straight.flights.size());
    CHECK_EQ(whole.flightsOffLine, straight.flightsOffLine);
    CHECK_EQ(whole.line.size(), straight.line.size());
    if (whole.flights.size() == 3) {
        CHECK(whole.flights[1].againstClock);
        CHECK(!whole.flights[0].againstClock);
        CHECK_EQ(whole.flights[1].first, whole.flights[0].last);  // "the flight below" in the list is the one it follows
        const Page page = Drawn(whole);
        CHECK_EQ(page.flights, 3);
        CHECK(Has(page.row[1], " ? |"));
        CHECK(!Has(page.row[2], " ? |"));
        CHECK_EQ(page.first[1], below);
        CHECK(!Has(page.first[2], "clock"));
        std::printf("    a whole flight stamped before the one it follows: %s\n    the flight after it: %s | says first: %s\n", page.row[1].c_str(), page.row[0].c_str(),
                    page.first[0].c_str());
    }
}
