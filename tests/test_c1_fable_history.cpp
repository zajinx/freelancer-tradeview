// Written by a checker (c1-fable) of the fixes made to the history and the ship's memory of 0.5.0. Each test tries one of
// the cured findings again in a way the fixer did not, or presses on something the fixes added. Where a test fails, that
// is the finding (REPORT.md of this copy says which do, and why). Every database here is made under the build folder; the
// tests whose names begin with full_ read the real install's saves and only read them.
#include "testing.h"

#include <windows.h>

#include <algorithm>
#include <chrono>
#include <cstdio>
#include <cstring>
#include <cwchar>
#include <filesystem>
#include <fstream>
#include <iterator>
#include <map>
#include <random>
#include <set>
#include <string>
#include <tuple>
#include <vector>

#include "c1_base7_lineage.h"
#include "fixture_install.h"
#include "fixture_saves.h"
#include "fldata/index.h"
#include "fldata/lineage.h"
#include "fldata/savegame.h"
#include "fldata/snapshot.h"
#include "fulldata.h"
#include "made_up_career.h"
#include "plugin/data/memory.h"
#include "plugin/data/remember.h"
#include "plugin/data/remembered.h"
#include "plugin/data/snapshot_code.h"
#include "plugin_stand_ins.h"
#include "sqlite3.h"
#include "store/db.h"

namespace {

namespace fs = std::filesystem;
using tv::data::History;
using tv::data::Remembered;

constexpr uint64_t kSecond = 10000000ull, kMinute = 60 * kSecond, kHour = 3600 * kSecond, kDay = 24 * kHour;

uint64_t Today()
{
    FILETIME now;
    GetSystemTimeAsFileTime(&now);
    return (static_cast<uint64_t>(now.dwHighDateTime) << 32) + now.dwLowDateTime;
}

const fl::Index& Mini()
{
    static fl::Index index;
    static bool built = false;
    if (!built) {
        std::string error;
        CHECK(fl::BuildIndex(MiniExe(), &index, &error));
        built = true;
    }
    return index;
}

fs::path ScratchFolder(const char* name)
{
    const fs::path folder = MiniInstall() / "scratch" / "c1-fable" / name;
    std::error_code ec;
    fs::remove_all(folder, ec);
    fs::create_directories(folder, ec);
    CHECK(fs::is_empty(folder, ec));
    return folder;
}

std::string Bytes(const fs::path& path)
{
    std::ifstream in(path, std::ios::binary);
    return std::string(std::istreambuf_iterator<char>(in), std::istreambuf_iterator<char>());
}

bool Sql(const fs::path& file, const std::string& sql)
{
    sqlite3* db = nullptr;
    bool done = sqlite3_open(file.string().c_str(), &db) == SQLITE_OK;
    done = done && sqlite3_exec(db, sql.c_str(), nullptr, nullptr, nullptr) == SQLITE_OK;
    sqlite3_close(db);
    return done;
}

// ---- saves made by hand: only what the rule of lineage.h goes by -------------------------------------------------------

uint64_t g_content = 0x00C1FAB1E0000000ull;

// A pilot who has played so long and has landed on the bases 1 to `bases` (and on `more`), saved at `made`.
fl::Snapshot Flown(const char* file, double secondsPlayed, uint64_t made, int bases, const std::vector<uint32_t>& more = {})
{
    fl::Snapshot save;
    save.file = file;
    save.content = ++g_content;
    save.savedAt = made;
    save.pilot.name = "Trent";
    save.pilot.secondsPlayed = secondsPlayed;
    save.pilot.missionNum = 3;
    save.gameSeconds = secondsPlayed + 500.0;
    for (int i = 0; i < bases; ++i)
        save.visited.bases.insert(5000u + static_cast<uint32_t>(i));
    for (const uint32_t one : more)
        save.visited.bases.insert(one);
    return save;
}

// "P<- H<P Y<P | P Y": whom each follows, and the line of the career being played. "H<Y!": it follows Y against the clock.
std::string Told(const std::vector<fl::Snapshot>& saves, const fl::Lineage& lineage)
{
    std::string text;
    for (size_t i = 0; i < saves.size(); ++i) {
        const int parent = lineage.parent[i];
        text += saves[i].file + "<" + (parent >= 0 ? saves[static_cast<size_t>(parent)].file : std::string("-"));
        text += !lineage.againstClock.empty() && lineage.againstClock[i] != 0 ? "! " : " ";
    }
    text += "|";
    if (lineage.current >= 0)
        for (const int at : lineage.careers[static_cast<size_t>(lineage.current)].line)
            text += " " + saves[static_cast<size_t>(at)].file;
    return text;
}

// The same of a memory, in the order of the files' names so that it can be compared.
std::string Told(const Remembered& memory, uint32_t folder = 0)
{
    const std::vector<fl::Snapshot>& list = memory.List();
    const fl::Lineage lineage = memory.Lineage(folder);
    std::map<std::string, std::string> follows;
    for (size_t i = 0; i < list.size(); ++i)
        follows[list[i].file] = (lineage.parent[i] >= 0 ? list[static_cast<size_t>(lineage.parent[i])].file : std::string("-")) + (lineage.againstClock[i] != 0 ? "!" : "");
    std::string text;
    for (const auto& [file, parent] : follows)
        text += file + "<" + parent + " ";
    text += "|";
    if (lineage.current >= 0)
        for (const int at : lineage.careers[static_cast<size_t>(lineage.current)].line)
            text += " " + list[static_cast<size_t>(at)].file;
    return text;
}

// As the game's own file: its date is the stamp, two hours east of Greenwich. Seen being made, or found long after.
Remembered::Arrival Arriving(const fl::Snapshot& save, bool seenBeingMade)
{
    Remembered::Arrival arrival;
    arrival.save = save;
    arrival.written = static_cast<int64_t>(save.savedAt - 2 * kHour);
    arrival.save.written = static_cast<uint64_t>(arrival.written);
    arrival.size = 1000;
    arrival.taken = arrival.written + static_cast<int64_t>(seenBeingMade ? 3 * kSecond : 3 * kDay);
    return arrival;
}

std::string All(const fl::Lineage& lineage)
{
    std::string text = "parents";
    for (const int parent : lineage.parent)
        text += " " + std::to_string(parent);
    text += "\ncurrent " + std::to_string(lineage.current);
    for (const fl::Lineage::Career& career : lineage.careers) {
        text += "\nline";
        for (const int save : career.line)
            text += " " + std::to_string(save);
        for (const fl::Lineage::Branch& branch : career.branches) {
            text += "\n  from " + std::to_string(branch.from) + ":";
            for (const int save : branch.snapshots)
                text += " " + std::to_string(save);
        }
    }
    return text;
}

// Empty if it is one: every save once, every parent one of them and not round in a ring.
std::string WrongWith(const fl::Lineage& lineage, size_t count)
{
    if (lineage.parent.size() != count || lineage.career.size() != count || lineage.onLine.size() != count)
        return "not one for each save";
    const int n = static_cast<int>(count);
    for (int i = 0; i < n; ++i) {
        int steps = 0;
        for (int at = i; at >= 0; at = lineage.parent[static_cast<size_t>(at)]) {
            if (at >= n || ++steps > n + 1)
                return "a parent that is none of them, or a ring";
        }
        const int career = lineage.career[static_cast<size_t>(i)];
        if (career < 0 || career >= static_cast<int>(lineage.careers.size()))
            return "a career that is none of them";
    }
    std::vector<int> times(count, 0);
    for (const fl::Lineage::Career& career : lineage.careers) {
        for (const int save : career.line) {
            if (save < 0 || save >= n)
                return "a line with a save that is none of them";
            ++times[static_cast<size_t>(save)];
        }
        for (const fl::Lineage::Branch& branch : career.branches) {
            if (branch.from < 0 || branch.from >= n)
                return "a branch from nowhere";
            for (const int save : branch.snapshots) {
                if (save < 0 || save >= n)
                    return "a branch with a save that is none of them";
                ++times[static_cast<size_t>(save)];
            }
        }
    }
    for (const int one : times)
        if (one != 1)
            return "a save that is on no line or branch, or on two";
    if (count != 0 && (lineage.current < 0 || lineage.current >= static_cast<int>(lineage.careers.size())))
        return "no career being played";
    return std::string();
}

// ---- work that may fault or never end ---------------------------------------------------------------------------------

enum class End { Done, Fault, StillRunning };
struct Job {
    void (*work)(void*);
    void* data;
    bool fault = false;
};
DWORD WINAPI RunJob(void* data)
{
    Job* const job = static_cast<Job*>(data);
    __try {
        job->work(job->data);
    } __except (EXCEPTION_EXECUTE_HANDLER) {
        job->fault = true;
    }
    return 0;
}
// On a thread of its own, given up after so long. What it uses has to be left lying about then.
End Attempt(void (*work)(void*), void* data, DWORD milliseconds = 20000)
{
    Job* const job = new Job{work, data};
    const HANDLE thread = CreateThread(nullptr, 0, &RunJob, job, 0, nullptr);
    CHECK(thread != nullptr);
    if (thread == nullptr)
        return End::Fault;
    if (WaitForSingleObject(thread, milliseconds) == WAIT_TIMEOUT) {
        SuspendThread(thread);
        return End::StillRunning;
    }
    CloseHandle(thread);
    return job->fault ? End::Fault : End::Done;
}

// A save folder and a folder for the plugin's memory, both empty and of one test alone (as in test_memory.cpp).
struct Desk {
    explicit Desk(const char* name)
    {
        const fs::path root = ScratchFolder(name);
        saves = root / "saves";
        plugin = root / "plugin";
        std::error_code ec;
        fs::create_directories(saves, ec);
        fs::create_directories(plugin, ec);
        stand_ins::Logged().clear();
    }
    ~Desk() { tv::data::RememberIn(fs::path()); }
    void Start() const { tv::data::RememberIn(plugin); }

    void Written(const std::string& bytes, const char* as, int ago = 5000) const
    {
        std::ofstream(saves / as, std::ios::binary) << bytes;
        std::error_code ec;
        fs::last_write_time(saves / as, fs::file_time_type::clock::now() - std::chrono::milliseconds(ago), ec);
        CHECK(!ec);
    }
    void GameSaves(const char* fixture, const char* as, int ago = 5000) const { Written(Bytes(FixtureSaves() / fixture), as, ago); }
    fs::path File() const { return plugin / "computer.db"; }

    fs::path saves, plugin;
};

struct WorkingOut {
    const fl::Index* index;
    const fs::path* saves;
    static void Run(void* with)
    {
        const WorkingOut& work = *static_cast<const WorkingOut*>(with);
        tv::data::WorkOutHistory(*work.index, *work.saves);
    }
};

int LoggedWith(const std::string& what)
{
    int count = 0;
    for (const std::string& line : stand_ins::Logged())
        count += line.find(what) != std::string::npos;
    return count;
}

}  // namespace

// ------------------------------------------------------------------------------------------------
// Which save follows which: an older save loaded, and the same flown again
// ------------------------------------------------------------------------------------------------

// The clock is right all along. P is saved; two hours are flown and H is saved; then the player loads P and flies the same
// way again, for an hour and a half, and saves as Y. Y has been nowhere that H has not. (The plugin was not there: these
// are saves from before it was installed, or made while its memory could not be used.)
// What happened: Y follows P, H was gone back on, and the career stands at Y.
// The saves alone cannot tell it from a clock that was put back between H and Y, or was ahead when H was made; and that reading is
// the one that gets every wrong clock right (c1_the_clock_wrong_for_a_while), so the rule stays. But it is a reading: the link
// says that it was made against the clock, and the page can say so. (Decided by who had both reports; the checker had the
// two lines marked "now" as they were flown.)
TEST(c1_an_hour_flown_again_from_an_older_save_is_not_a_clock_gone_wrong)
{
    const uint64_t t0 = Today() - 100 * kDay;
    const std::vector<fl::Snapshot> saves = {
        Flown("P", 10.0 * 3600, t0, 100),
        Flown("H", 12.0 * 3600, t0 + 2 * kHour + 5 * kMinute, 160),
        Flown("Y", 11.5 * 3600, t0 + 3 * kHour + 50 * kMinute, 150),
    };
    const std::string asFlown = "P<- H<P Y<P | P Y";
    const std::string before = Told(saves, base7::TraceLineage(saves)), now = Told(saves, fl::TraceLineage(saves));
    std::printf("    before the fixes: %s\n    now:              %s\n", before.c_str(), now.c_str());
    CHECK_EQ(before, asFlown);
    CHECK_EQ(now, std::string("P<- H<Y! Y<P | P Y H"));

    // The memory, when it was not there to see them made, says what the library says.
    {
        Remembered memory(ScratchFolder("again-unseen") / "computer.db");
        CHECK(memory.Open().ok());
        int added = 0;
        CHECK(memory.Add({Arriving(saves[0], false), Arriving(saves[1], false), Arriving(saves[2], false)}, &added).ok());
        std::printf("    the memory, not there when they were made: %s\n", Told(memory).c_str());
        CHECK_EQ(Told(memory), std::string("H<Y! P<- Y<P | P Y H"));
        memory.Close();
        CHECK(memory.Open().ok());
        CHECK_EQ(Told(memory), std::string("H<Y! P<- Y<P | P Y H"));
    }
    // And when it was there, it knows.
    {
        Remembered memory(ScratchFolder("again-seen") / "computer.db");
        CHECK(memory.Open().ok());
        for (const fl::Snapshot& save : saves) {
            int added = 0;
            CHECK(memory.Add({Arriving(save, true)}, &added).ok());
        }
        std::printf("    the memory, there when they were made:     %s\n", Told(memory).c_str());
        CHECK_EQ(Told(memory), std::string("H<P P<- Y<P | P Y"));
        memory.Close();
        CHECK(memory.Open().ok());
        CHECK_EQ(Told(memory), std::string("H<P P<- Y<P | P Y"));
    }
}

// The same with less than an hour flown again: that is told by the clock, as the fixer's own test has it.
TEST(c1_less_than_an_hour_flown_again_goes_by_the_clock)
{
    const uint64_t t0 = Today() - 100 * kDay;
    const std::vector<fl::Snapshot> saves = {
        Flown("P", 10.0 * 3600, t0, 100),
        Flown("H", 12.0 * 3600, t0 + 2 * kHour + 5 * kMinute, 160),
        Flown("Y", 10.9 * 3600, t0 + 3 * kHour + 50 * kMinute, 150),
    };
    CHECK_EQ(Told(saves, fl::TraceLineage(saves)), std::string("P<- H<P Y<P | P Y"));
    CHECK_EQ(Told(saves, base7::TraceLineage(saves)), std::string("P<- H<P Y<P | P Y"));
}

// And what the next save does to the first case: Z is flown on from Y, to places H never saw.
TEST(c1_an_hour_flown_again_and_then_flown_on)
{
    const uint64_t t0 = Today() - 100 * kDay;
    std::vector<uint32_t> elsewhere;
    for (uint32_t i = 0; i < 30; ++i)
        elsewhere.push_back(9000 + i);
    const std::vector<fl::Snapshot> saves = {
        Flown("P", 10.0 * 3600, t0, 100),
        Flown("H", 12.0 * 3600, t0 + 2 * kHour + 5 * kMinute, 160),
        Flown("Y", 11.5 * 3600, t0 + 3 * kHour + 50 * kMinute, 150),
        Flown("Z", 12.5 * 3600, t0 + 5 * kHour, 150, elsewhere),
    };
    const std::string before = Told(saves, base7::TraceLineage(saves)), now = Told(saves, fl::TraceLineage(saves));
    std::printf("    before the fixes: %s\n    now:              %s\n", before.c_str(), now.c_str());
    CHECK_EQ(before, std::string("P<- H<P Y<P Z<Y | P Y Z"));
    // The line is right again; where H left from is not (it is told as flown from Y and gone back on), and says that it may not be.
    CHECK(now.find("| P Y Z") != std::string::npos);
    CHECK_EQ(now, std::string("P<- H<Y! Y<P Z<Y | P Y Z"));
}

// And what the pages are handed of it: the save, and the flight it was made on.
TEST(history_says_which_flights_follow_against_the_clock)
{
    const uint64_t t0 = Today() - 100 * kDay;
    std::vector<fl::Snapshot> saves = {
        Flown("P", 10.0 * 3600, t0, 100),
        Flown("H", 12.0 * 3600, t0 + 2 * kHour + 5 * kMinute, 160),
        Flown("Y", 11.5 * 3600, t0 + 3 * kHour + 50 * kMinute, 150),
    };
    const char* const bases[] = {"Aa01_01_Base", "Cc01_01_Base", "Bb01_01_Base"};
    for (size_t i = 0; i < saves.size(); ++i) {
        saves[i].pilot.system = std::string(bases[i]).substr(0, 4);
        saves[i].pilot.base = bases[i];
        saves[i].room = 7;
    }
    const auto told = [](const History& history) {
        std::string text;
        for (const History::Moment& moment : history.moments)
            text += moment.file + (moment.againstClock ? "! " : " ");
        text += "|";
        for (const fl::Flight& flight : history.flights)
            text += " " + history.moments[static_cast<size_t>(flight.first)].file + ">" + history.moments[static_cast<size_t>(flight.last)].file + (flight.againstClock ? "!" : "");
        for (const History::OffLine& off : history.offLine)
            for (const fl::Flight& flight : off.flights)
                text += " (" + history.moments[static_cast<size_t>(flight.first)].file + ">" + history.moments[static_cast<size_t>(flight.last)].file + (flight.againstClock ? "!)" : ")");
        return text;
    };
    const fl::Catalog catalog(Mini());
    CHECK_EQ(told(tv::data::MakeHistory(catalog, saves)), std::string("P H! Y | P>Y Y>H!"));
    saves.push_back(Flown("Z", 12.5 * 3600, t0 + 5 * kHour, 150, {9001, 9002}));
    saves.back().pilot.system = "Aa01";
    saves.back().pilot.base = "Aa01_01_Base";
    saves.back().room = 7;
    CHECK_EQ(told(tv::data::MakeHistory(catalog, saves)), std::string("P H! Y Z | P>Y Y>Z (Y>H!)"));
}

// What the fixer names as weak, in the form a player meets it: back after six weeks, a new game is begun and saved once,
// and only then is the plugin installed. The new game's first save has been where the old career's first had been, and the
// old career's second has been where that one has. Printed, and checked only for what the next save makes of it.
TEST(c1_a_new_game_begun_after_weeks_away)
{
    const uint64_t t0 = Today() - 100 * kDay;
    std::vector<fl::Snapshot> saves = {
        Flown("A0", 100, t0, 5),
        Flown("A1", 1200, t0 + 20 * kMinute, 12),
        Flown("A2", 5000, t0 + 2 * kHour, 40),
        Flown("A3", 9000, t0 + 4 * kHour, 80),
        Flown("B1", 300, t0 + 40 * kDay, 8),
    };
    const std::string before = Told(saves, base7::TraceLineage(saves)), now = Told(saves, fl::TraceLineage(saves));
    std::printf("    before the fixes: %s\n    now:              %s\n", before.c_str(), now.c_str());
    saves.push_back(Flown("B2", 900, t0 + 40 * kDay + 15 * kMinute, 8, {7001, 7002}));
    const std::string then = Told(saves, fl::TraceLineage(saves));
    std::printf("    with the next save: %s\n", then.c_str());
    CHECK(then.size() > 2 && then.substr(then.size() - 2) == "B2");  // the career stands where the player is
    CHECK(then.find("A1<A0") != std::string::npos);
}

// Two installs on one computer, each with its own save folder, one memory between them (it is beside the plugin's log, and
// that is in the same place for both). Each has a game of its own; both began the same way, as the story has it. The plugin
// was there for every save. In the second install the career being played is that install's own.
TEST(c1_two_installs_whose_games_began_alike)
{
    const uint64_t t0 = Today() - 100 * kDay;
    Remembered memory(ScratchFolder("two-installs") / "computer.db");
    CHECK(memory.Open().ok());
    const auto take = [&memory](const fl::Snapshot& save, uint32_t folder) {
        Remembered::Arrival arrival = Arriving(save, true);
        arrival.folder = folder;
        int added = 0;
        CHECK(memory.Add({arrival}, &added).ok());
        CHECK_EQ(added, 1);
    };
    take(Flown("A0", 100, t0, 5), 11);
    take(Flown("A1", 1200, t0 + 20 * kMinute, 12), 11);
    take(Flown("A2", 5000, t0 + 2 * kHour, 40), 11);
    take(Flown("B1", 300, t0 + 3 * kDay, 8), 22);
    take(Flown("B2", 900, t0 + 3 * kDay + 15 * kMinute, 8, {7001, 7002}), 22);
    take(Flown("B3", 4000, t0 + 3 * kDay + kHour, 8, {7001, 7002, 7003, 7004}), 22);
    const std::string first = Told(memory, 11), second = Told(memory, 22);
    std::printf("    in the first install:  %s\n    in the second install: %s\n", first.c_str(), second.c_str());
    CHECK(first.find("| A0 A1 A2") != std::string::npos);
    // Known, and left: B1 has all that A0 has, so its career is told as begun with the other install's save. It could only be told apart
    // by which files lay in which folder when it was made; the memory keeps of each save the one folder it was read from first, and
    // a player who moves the folder flies on from saves that were read from another. What holds is that none of what was
    // flown in the other install is in the line, and that it ends where this one's player is.
    CHECK_EQ(second.substr(second.find('|')), std::string("| A0 B1 B2 B3"));
}

// With the clock right, and saves that are never the same flight twice, the rule says what it said before the fixes:
// many made-up careers, with older saves loaded and new games begun.
TEST(c1_with_the_clock_right_the_lineage_is_what_it_was)
{
    int differ = 0, careers = 0, saves = 0;
    for (unsigned seed = 1; seed <= 150; ++seed) {
        CareerPlan plan;
        plan.saves = 30 + static_cast<int>(seed % 40);
        plan.seed = seed;
        plan.goesBackEvery = seed % 3 == 0 ? 0 : 3 + static_cast<int>(seed % 7);
        plan.newGameEvery = seed % 4 == 0 ? 7 + static_cast<int>(seed % 5) : 0;
        const std::vector<fl::Snapshot> career = MakeUpCareer(Mini(), plan);
        const std::string before = All(base7::TraceLineage(career)), now = All(fl::TraceLineage(career));
        ++careers;
        saves += static_cast<int>(career.size());
        if (before == now)
            continue;
        if (++differ <= 3)
            std::printf("    seed %u (%d saves, back every %d, new game every %d):\n--- before\n%s\n--- now\n%s\n", seed, plan.saves, plan.goesBackEvery, plan.newGameEvery,
                        before.c_str(), now.c_str());
    }
    std::printf("    %d careers of %d saves in all: %d come out otherwise than before the fixes\n", careers, saves, differ);
    CHECK_EQ(differ, 0);
}

// The clock wrong for a while, and nobody there when the saves were made (they are from before the plugin, or the
// memory could not be used): careers flown in sittings with hours or days between them, a run of one to six saves
// stamped so much too late or too early. Counted: how often the saves hang together as with the clock right.
// "Much flown" means that the clock's mistake covers an hour or more of flying with twenty or more new things in it,
// which is where the fixer's report says the rule knows better than the clock; this is only looked at in careers
// without older saves loaded, where it can be said simply. (The stamps are of 2025-12 and 2026-01: "2 years ahead" is
// ahead of today, "60 days ahead" is not.)
TEST(c1_the_clock_wrong_for_a_while)
{
    struct Tally {
        const char* what;
        int64_t by;
        int tried = 0, right = 0, parentsRight = 0, lineRight = 0;
        int muchTried = 0, muchRight = 0, littleTried = 0, littleRight = 0, sameOrder = 0, sameOrderRight = 0;
    };
    Tally tallies[] = {{"3 hours ahead", 3 * static_cast<int64_t>(kHour)},     {"3 hours behind", -3 * static_cast<int64_t>(kHour)},
                       {"2 days ahead", 2 * static_cast<int64_t>(kDay)},       {"2 days behind", -2 * static_cast<int64_t>(kDay)},
                       {"60 days ahead", 60 * static_cast<int64_t>(kDay)},     {"60 days behind", -60 * static_cast<int64_t>(kDay)},
                       {"2 years ahead", 730 * static_cast<int64_t>(kDay)},    {"20 years behind", -7300 * static_cast<int64_t>(kDay)}};
    std::mt19937 dice(4711);
    int careers = 0, shown = 0, clockRightDiffers = 0;
    for (unsigned seed = 1; seed <= 80; ++seed) {
        CareerPlan plan;
        plan.saves = 30 + static_cast<int>(seed % 30);
        plan.seed = 1000 + seed;
        const bool straight = seed % 2 == 0;
        plan.goesBackEvery = straight ? 0 : 5 + static_cast<int>(seed % 6);
        std::vector<fl::Snapshot> career = MakeUpCareer(Mini(), plan);
        uint64_t away = 0;
        for (fl::Snapshot& save : career) {
            if (dice() % 4 == 0)
                away += (2 + dice() % 60) * kHour;
            save.savedAt += away;
        }
        const fl::Lineage rightClock = fl::TraceLineage(career);
        const std::string truth = All(rightClock);
        clockRightDiffers += All(base7::TraceLineage(career)) != truth;
        ++careers;
        for (Tally& tally : tallies) {
            for (int n = 0; n < 8; ++n) {
                std::vector<fl::Snapshot> wrong = career;
                const size_t from = 1 + dice() % (career.size() - 2), to = std::min(career.size(), from + 1 + dice() % 6);
                for (size_t i = from; i < to; ++i)
                    wrong[i].savedAt = static_cast<uint64_t>(static_cast<int64_t>(wrong[i].savedAt) + tally.by);
                const fl::Lineage told = fl::TraceLineage(wrong);
                CHECK_EQ(WrongWith(told, wrong.size()), std::string());
                const bool right = All(told) == truth;
                ++tally.tried;
                tally.right += right;
                tally.parentsRight += told.parent == rightClock.parent;
                tally.lineRight += told.current >= 0 && rightClock.current >= 0 &&
                                   told.careers[static_cast<size_t>(told.current)].line == rightClock.careers[static_cast<size_t>(rightClock.current)].line;
                if (!straight)
                    continue;
                // What the mistake covers, which is what would have been flown twice if the clock were right. Put behind:
                // from the last save dated before the run's first, to the save before the run. Put ahead: from the last
                // save dated before the first save after the run, to the run's last. Nothing, if the order is as it was.
                size_t since = 0, until = 0;
                bool beforeAll = false;  // the run is dated before every save there was: all of them would have been flown twice
                if (tally.by < 0) {
                    until = since = from - 1;
                    while (since > 0 && career[since].savedAt > wrong[from].savedAt)
                        --since;
                    beforeAll = career[since].savedAt > wrong[from].savedAt;
                } else if (to < career.size()) {
                    until = since = to - 1;
                    while (since >= from && wrong[since].savedAt > career[to].savedAt)
                        --since;
                }
                if (since == until && !beforeAll) {
                    ++tally.sameOrder;
                    tally.sameOrderRight += right;
                    continue;
                }
                const fl::Milestone a = beforeAll ? fl::Milestone() : fl::MilestoneOf(career[since]), b = fl::MilestoneOf(career[until]);
                const bool much = b.played - a.played >= 3600.0 && (b.seen - a.seen) + (b.marks - a.marks) >= 20;
                (much ? tally.muchTried : tally.littleTried) += 1;
                (much ? tally.muchRight : tally.littleRight) += right;
                if (much && !right && ++shown <= 3)
                    std::printf("    much flown and yet told otherwise: seed %u, saves %zu to %zu of %zu stamped %s\n", plan.seed, from, to - 1, career.size(), tally.what);
            }
        }
    }
    std::printf("    %d careers; with the clock right %d of them differ from before the fixes\n", careers, clockRightDiffers);
    for (const Tally& tally : tallies)
        std::printf("    %-16s told as with the clock right in %3d of %3d (which follows which: %3d, the line being played: %3d); in careers flown straight on: "
                    "where much was covered %3d of %3d, where little %3d of %3d, where the order stayed %3d of %3d\n",
                    tally.what, tally.right, tally.tried, tally.parentsRight, tally.lineRight, tally.muchRight, tally.muchTried, tally.littleRight, tally.littleTried,
                    tally.sameOrderRight, tally.sameOrder);
    CHECK_EQ(clockRightDiffers, 0);
}

// ------------------------------------------------------------------------------------------------
// The real saves
// ------------------------------------------------------------------------------------------------

TEST(full_c1_the_real_saves_hang_together_as_before_the_fixes)
{
    fs::path folder;
    if (!fulldata::Saves(&folder))
        return;
    std::vector<std::string> problems;
    const std::vector<fl::Snapshot> saves = fl::ReadSnapshots(folder, &problems);
    CHECK(problems.empty());
    for (const std::string& problem : problems)
        std::printf("    not read: %s\n", problem.c_str());
    const fl::Lineage before = base7::TraceLineage(saves), now = fl::TraceLineage(saves);
    CHECK_EQ(All(now), All(before));
    CHECK_EQ(WrongWith(now, saves.size()), std::string());
    int own = 0;
    for (size_t i = 0; i < saves.size(); ++i) {
        const fl::Snapshot& save = saves[i];
        const bool gamesOwn = fl::IsTheGamesOwn(save.savedAt, save.written);
        own += gamesOwn;
        std::printf("    %-12s played %7.0f s  stamp - file date %+9.2f h  %s  follows %s%s\n", save.file.c_str(), save.pilot.secondsPlayed,
                    (static_cast<double>(save.savedAt) - static_cast<double>(save.written)) / static_cast<double>(kHour), gamesOwn ? "the game's own date" : "another date       ",
                    now.parent[i] >= 0 ? saves[static_cast<size_t>(now.parent[i])].file.c_str() : "-", now.onLine[i] != 0 ? "" : "  (off the line)");
    }
    std::printf("    %zu saves, %d with the date the game gave the file; %zu careers, the same lineage before and after the fixes: %s\n", saves.size(), own, now.careers.size(),
                All(now) == All(before) ? "yes" : "NO");
}

// How the real saves end, and what the reader makes of one that is not all there.
TEST(full_c1_how_the_real_saves_end)
{
    fs::path folder;
    if (!fulldata::Saves(&folder))
        return;
    std::error_code ec;
    int files = 0, whole = 0, lineEnd = 0, gatesLast = 0;
    std::string newestText;
    fs::file_time_type newest{};
    for (fs::directory_iterator it(folder, ec), end; !ec && it != end; it.increment(ec)) {
        if (_wcsicmp(it->path().extension().c_str(), L".fl") != 0)
            continue;
        const std::string text = fl::DecodeSave(Bytes(it->path()));
        ++files;
        fl::Snapshot save;
        std::string error;
        const bool read = fl::ParseSnapshot(text, &save, &error);
        whole += read;
        lineEnd += !text.empty() && text.back() == '\n';
        // The sections, in the order they come.
        std::vector<std::string> sections;
        size_t gates = std::string::npos;
        for (size_t at = 0; at < text.size();) {
            const size_t stop = text.find('\n', at);
            const std::string line = text.substr(at, stop == std::string::npos ? std::string::npos : stop - at);
            if (!line.empty() && line[0] == '[') {
                sections.push_back(line.substr(0, line.find(']') + 1));
                if (_stricmp(sections.back().c_str(), "[locked_gates]") == 0)
                    gates = at;
            }
            if (stop == std::string::npos)
                break;
            at = stop + 1;
        }
        const bool restart = _wcsicmp(it->path().filename().c_str(), L"Restart.fl") == 0;  // which the history leaves out
        const bool last = !sections.empty() && _stricmp(sections.back().c_str(), "[locked_gates]") == 0;
        gatesLast += last || restart;
        if (!read || !last || text.empty() || text.back() != '\n') {
            std::string order;
            for (size_t i = 0; i < sections.size(); ++i)
                if (i == 0 || sections[i] != sections[i - 1])
                    order += sections[i] + " ";
            std::printf("    %s: read %d (%s), ends with a line end %d, [locked_gates] at %.1f %%; sections: %s\n", fl::PathText(it->path().filename()).c_str(), read,
                        error.c_str(), !text.empty() && text.back() == '\n', gates == std::string::npos ? -1.0 : 100.0 * static_cast<double>(gates) / static_cast<double>(text.size()),
                        order.c_str());
        }
        const fs::file_time_type written = it->last_write_time(ec);
        if (_wcsicmp(it->path().filename().c_str(), L"Restart.fl") != 0 && written > newest && gates != std::string::npos) {
            newest = written;
            newestText = text;
            std::string order;
            for (size_t i = 0; i < sections.size(); ++i)
                if (i == 0 || sections[i] != sections[i - 1])
                    order += sections[i] + " ";
            std::printf("    %s: %zu bytes, [locked_gates] begins at %.1f %% of them; sections: %s\n", fl::PathText(it->path().filename()).c_str(), text.size(),
                        100.0 * static_cast<double>(gates) / static_cast<double>(text.size()), order.c_str());
        }
    }
    std::printf("    %d files: %d read as whole, %d end with a line end, %d have [locked_gates] as their last section (or are Restart.fl)\n", files, whole, lineEnd, gatesLast);
    CHECK_EQ(whole, files);  // no false alarm
    CHECK_EQ(lineEnd, files);
    CHECK_EQ(gatesLast, files);
    if (newestText.empty())
        return;

    // Cut at every byte: how many of the cuts are taken for a whole save, and how much is missing in the worst of them.
    fl::Snapshot all;
    CHECK(fl::ParseSnapshot(newestText, &all, nullptr));
    size_t taken = 0, shortest = newestText.size();
    for (size_t length = newestText.size() - 1; length > 0; --length) {
        if (newestText.size() - length > 2500)
            length -= std::min<size_t>(length - 1, 211);  // further from the end in strides
        fl::Snapshot part;
        if (fl::ParseSnapshot(std::string_view(newestText).substr(0, length), &part, nullptr)) {
            ++taken;
            shortest = std::min(shortest, length);
        }
    }
    std::printf("    cut short: %zu of the cuts tried read as a whole save; the shortest lacks %zu bytes (%.2f %% of the text)\n", taken, newestText.size() - shortest,
                100.0 * static_cast<double>(newestText.size() - shortest) / static_cast<double>(newestText.size()));
    CHECK(newestText.size() - shortest < newestText.size() / 20);
}

// ------------------------------------------------------------------------------------------------
// A save that is all there, and is refused as cut short
// ------------------------------------------------------------------------------------------------

// The rule for "whole" is: [locked_gates] has begun, and the text ends with a line end. Both were read off one install's
// saves. A save that some tool has written without the last line end, and a save of an install whose saves have no such
// section (it is the install's DATA\initialworld.ini that fills it), are refused whole, where they were read before.
TEST(c1_a_save_that_is_all_there_is_not_refused)
{
    const std::string text = fl::DecodeSave(Bytes(FixtureSaves() / "log-now.fl"));
    fl::Snapshot whole, other;
    std::string error;
    CHECK(fl::ParseSnapshot(text, &whole, &error));

    std::string noLineEnd = text;
    while (!noLineEnd.empty() && (noLineEnd.back() == '\n' || noLineEnd.back() == '\r'))
        noLineEnd.pop_back();
    CHECK(noLineEnd.size() < text.size());
    const bool first = fl::ParseSnapshot(noLineEnd, &other, &error);
    std::printf("    the same save without its last line end: %s\n", first ? "read" : error.c_str());
    CHECK(first);

    const size_t gates = text.find("[locked_gates]");
    CHECK(gates != std::string::npos);
    if (gates == std::string::npos)
        return;
    const size_t next = text.find("\n[", gates);
    // The fixture lacks what comes before it in every save the game makes, one [Group] for each standing (55 of 55 in all of the player's):
    // they are put in here. Without them it could not be told from a text that breaks off after [Time], with half of it missing.
    const std::string groups = "[Group]\r\nnickname = li_n_grp\r\nrep = 0.91, li_n_grp\r\nrep = -0.65, li_p_grp\r\n\r\n"
                               "[Group]\r\nnickname = li_p_grp\r\nrep = -0.65, li_n_grp\r\nrep = 0.91, li_p_grp\r\n";
    const std::string noGates = text.substr(0, gates) + groups + (next == std::string::npos ? std::string() : text.substr(next + 1));
    const bool second = fl::ParseSnapshot(noGates, &other, &error);
    std::printf("    the same save without [locked_gates] (%zu of %zu bytes): %s\n", noGates.size(), text.size(), second ? "read" : error.c_str());
    CHECK(second);
}

// ------------------------------------------------------------------------------------------------
// A memory from before the save folder had a column
// ------------------------------------------------------------------------------------------------

// The tables as build\work\base7 made them (user_version 1, as now): no `folder`, no `taken`.
const char kTablesBefore[] =
    "CREATE TABLE save(\n"
    "  id INTEGER PRIMARY KEY,\n"
    "  content INTEGER NOT NULL UNIQUE,\n"
    "  parent INTEGER REFERENCES save(id),\n"
    "  base INTEGER REFERENCES save(id),\n"
    "  file TEXT NOT NULL,\n"
    "  written INTEGER NOT NULL,\n"
    "  size INTEGER NOT NULL,\n"
    "  saved_at INTEGER NOT NULL,\n"
    "  seconds REAL NOT NULL,\n"
    "  clock REAL NOT NULL,\n"
    "  pilot TEXT NOT NULL,\n"
    "  system TEXT NOT NULL,\n"
    "  docked_at TEXT NOT NULL,\n"
    "  credits REAL NOT NULL,\n"
    "  level INTEGER NOT NULL,\n"
    "  title TEXT NOT NULL,\n"
    "  title_id INTEGER NOT NULL,\n"
    "  story INTEGER NOT NULL,\n"
    "  seen INTEGER NOT NULL,\n"
    "  marks INTEGER NOT NULL\n"
    ");\n"
    "CREATE TABLE save_bytes(\n"
    "  save INTEGER PRIMARY KEY REFERENCES save(id),\n"
    "  bytes BLOB NOT NULL\n"
    ");\n";

TEST(c1_a_memory_written_before_the_folder_column_can_be_used_or_is_set_aside)
{
    const Desk desk("before-the-column");
    {
        tv::store::Db db;
        CHECK(db.Open(desk.File(), {{1, kTablesBefore}}).ok());
    }
    desk.GameSaves("log-1.fl", "Save1a01.fl");
    desk.GameSaves("log-2.fl", "Save1a02.fl");
    desk.GameSaves("log-now.fl", "AutoSave.fl");
    desk.Start();
    WorkingOut work{&Mini(), &desk.saves};
    CHECK(Attempt(&WorkingOut::Run, &work) == End::Done);
    for (const std::string& line : stand_ins::Logged())
        std::printf("    log: %s\n", line.c_str());
    const std::shared_ptr<const History> history = tv::data::GetHistory();
    CHECK_EQ(history->moments.size(), size_t(3));  // the history is there all the same
    tv::data::RetryMemoryAfter(std::chrono::milliseconds(0));
    const bool taken = tv::data::RememberNewSaves(desk.saves);
    tv::data::RetryMemoryAfter(tv::data::kRetryMemoryAfter);
    std::error_code ec;
    int beside = 0;
    for (fs::directory_iterator it(desk.plugin, ec), end; !ec && it != end; it.increment(ec)) {
        std::printf("    in the plugin's folder: %s\n", fl::PathText(it->path().filename()).c_str());
        beside += fl::PathText(it->path().filename()).find("computer.db.damaged-") == 0;
    }
    // Either it is brought up to date, or it is set aside and a new one begun: but saves are remembered.
    CHECK_EQ(beside, 1);  // it is still there
    CHECK(history->source == History::Source::Database);
    CHECK(taken || history->source == History::Source::Database);
    CHECK(LoggedWith("is remembered") + LoggedWith("are remembered") + LoggedWith("remembered in") > 0);
}

// ------------------------------------------------------------------------------------------------
// The memory's own file, damaged in any way SQLite does not notice
// ------------------------------------------------------------------------------------------------

namespace {

struct Trial {
    fs::path file;
    fl::Snapshot next;       // taken in afterwards
    std::string said;        // what did not hold; empty if all did
    size_t saves = 0;        // how many are left to go by
    bool unusable = false;   // it could not be opened at all
};

void Add(std::string* said, const std::string& more) { *said += (said->empty() ? "" : "; ") + more; }

// What the plugin does with its memory, one use after the other.
void RunTrial(void* data)
{
    Trial* const trial = static_cast<Trial*>(data);
    Remembered* const memory = new Remembered(trial->file);  // not let go of here: if this never ends, nothing is
    tv::store::Result opened = memory->Open();
    if (opened.status == tv::store::Status::Damaged) {
        memory->CheckAgain();
        opened = memory->Open();
    }
    if (!opened.ok()) {
        trial->unusable = true;
        Add(&trial->said, "cannot be opened: " + opened.text);
        return;
    }
    std::string wrong = WrongWith(memory->Lineage(), memory->List().size());
    if (!wrong.empty())
        Add(&trial->said, "lineage: " + wrong);
    bool again = false;
    for (int i = 0; i < static_cast<int>(memory->List().size()); ++i) {
        fl::Snapshot whole;
        if (!memory->Whole(i, &whole).ok())
            again = true;
    }
    if (again) {  // as WithMemory does after Status::Damaged
        memory->Close();
        memory->CheckAgain();
        opened = memory->Open();
        if (!opened.ok()) {
            trial->unusable = true;
            Add(&trial->said, "cannot be opened the second time: " + opened.text);
            return;
        }
        for (int i = 0; i < static_cast<int>(memory->List().size()); ++i) {
            fl::Snapshot whole;
            if (!memory->Whole(i, &whole).ok()) {
                Add(&trial->said, "a save does not read back after it was looked at again");
                break;
            }
        }
    }
    int added = 0;
    tv::store::Result taken = memory->Add({Arriving(trial->next, true)}, &added);
    if (!taken.ok()) {  // the next look tries again
        const std::string first = taken.text;
        if (taken.status == tv::store::Status::Damaged)
            memory->CheckAgain();
        opened = memory->Open();
        taken = opened.ok() ? memory->Add({Arriving(trial->next, true)}, &added) : opened;
        if (!taken.ok()) {
            Add(&trial->said, "a new save cannot be taken in: " + first + " / " + taken.text);
            trial->unusable = true;
            return;
        }
    }
    trial->saves = memory->List().size();
    wrong = WrongWith(memory->Lineage(), memory->List().size());
    if (!wrong.empty())
        Add(&trial->said, "lineage after a new save: " + wrong);
    const std::string before = All(memory->Lineage());
    const size_t count = memory->List().size();
    memory->Close();
    opened = memory->Open();
    if (!opened.ok()) {
        Add(&trial->said, "cannot be opened after a new save: " + opened.text);
        trial->unusable = true;
        return;
    }
    if (memory->List().size() != count)
        Add(&trial->said, "opened again it has " + std::to_string(memory->List().size()) + " saves where it had " + std::to_string(count));
    else if (All(memory->Lineage()) != before) {
        const std::string after = All(memory->Lineage());
        size_t at = 0;
        while (at < before.size() && at < after.size() && before[at] == after[at])
            ++at;
        Add(&trial->said, "opened again the saves hang together otherwise, from: " + before.substr(at > 30 ? at - 30 : 0, 70) + " / " + after.substr(at > 30 ? at - 30 : 0, 70));
    }
    memory->Close();
    delete memory;
}

std::string Damage(std::mt19937& dice, int rows, bool loose)
{
    const auto id = [&] { return std::to_string(1 + dice() % static_cast<unsigned>(rows)); };
    static const char* const numbers[] = {"0", "-1", "1", "9223372036854775807", "-9223372036854775808", "4294967296", "2147483648", "-2147483649",
                                          "1e300", "-1e300", "'x'", "x'00ff'", "''", "0.5", "1e19", "NULL"};
    static const char* const columns[] = {"parent", "base", "written", "size", "folder", "taken", "saved_at", "seconds", "clock", "credits",
                                          "level", "title_id", "story", "seen", "marks", "pilot", "system", "docked_at", "title", "file"};
    const auto number = [&] { return std::string(numbers[dice() % (loose ? std::size(numbers) : std::size(numbers) - 1)]); };
    const auto column = [&] { return std::string(columns[dice() % std::size(columns)]); };
    switch (dice() % 16) {
    case 0: return "UPDATE save SET parent = " + id() + " WHERE id = " + id();
    case 1: return "UPDATE save SET base = " + id() + " WHERE id = " + id();
    case 2: return "UPDATE save SET parent = id WHERE id = " + id();
    case 3: return "UPDATE save SET base = id WHERE id = " + id();
    case 4:
    case 5:
    case 6: return "UPDATE save SET " + column() + " = " + number() + " WHERE id = " + id();
    case 7: return "UPDATE save SET " + column() + " = " + number();
    case 8: return "DELETE FROM save_bytes WHERE save = " + id();
    case 9: return "UPDATE save_bytes SET bytes = (SELECT bytes FROM save_bytes WHERE save = " + id() + ") WHERE save = " + id();
    case 10: return "UPDATE save_bytes SET bytes = substr(bytes, 1, " + std::to_string(dice() % 40) + ") WHERE save = " + id();
    case 11: return "UPDATE save SET parent = NULL, base = NULL WHERE id = " + id();
    case 12: return "UPDATE save SET parent = (SELECT max(id) FROM save) + 1 - id, base = (SELECT max(id) FROM save) + 1 - id";  // every way turned round
    case 13: return "DELETE FROM save WHERE id = " + id();
    case 14: {
        const std::string one = id();
        return "UPDATE save SET id = 9223372036854775807 WHERE id = " + one + "; UPDATE save_bytes SET save = 9223372036854775807 WHERE save = " + one;
    }
    default: return "UPDATE save SET saved_at = (SELECT saved_at FROM save WHERE id = " + id() + "), seconds = (SELECT seconds FROM save WHERE id = " + id() + ") WHERE id = " + id();
    }
}

}  // namespace

// A memory of forty saves, half of them seen being made. Before each use something in the file is made another value,
// in ways that SQLite's own check has nothing against: the plugin must come through each (no fault, no walk without
// an end), must still be able to use the file, and must take in the next save.
TEST(c1_the_memory_comes_through_any_damage_to_its_rows)
{
    CareerPlan plan;
    plan.saves = 41;
    plan.seed = 5;
    plan.goesBackEvery = 6;
    std::vector<fl::Snapshot> saves = MakeUpCareer(Mini(), plan);
    fl::Snapshot next = saves.back();
    saves.pop_back();
    next.pilot.description = 1999;  // a point of the story: for that one the lines are walked
    const fs::path folder = ScratchFolder("damage");
    const fs::path sound = folder / "sound.db";
    {
        Remembered memory(sound);
        CHECK(memory.Open().ok());
        for (size_t i = 0; i < saves.size(); ++i) {
            if (i == 3 || i == 17)
                saves[i].pilot.description = 1700 + static_cast<uint32_t>(i);
            int added = 0;
            CHECK(memory.Add({Arriving(saves[i], i >= 20)}, &added).ok());
            CHECK_EQ(added, 1);
        }
    }
    std::error_code ec;
    CHECK(!fs::exists(sound.string() + "-wal", ec));

    std::mt19937 dice(20261227);
    int faults = 0, endless = 0, unusable = 0, other = 0, least = 41, applied = 0;
    int looseUnusable = 0, looseOther = 0;
    int greatest = 0, greatestBad = 0;  // a row given the greatest number a row can have: told apart, see below
    const int rounds = 600;
    for (int round = 0; round < rounds; ++round) {
        const bool loose = round < 0;  // a file with the rules of its tables gone was tried too: SQLite refuses to write to it
        Trial* const trial = new Trial;
        trial->file = folder / ("round-" + std::to_string(round) + ".db");
        trial->next = next;
        fs::copy_file(sound, trial->file, fs::copy_options::overwrite_existing, ec);
        CHECK(!ec);
        std::string done;
        const int many = 1 + static_cast<int>(dice() % 3);
        for (int i = 0; i < many; ++i) {
            const std::string sql = Damage(dice, 40, loose);
            if (Sql(trial->file, sql)) {
                done += (done.empty() ? "" : "; ") + sql;
                ++applied;
            }
        }
        const End end = Attempt(&RunTrial, trial, 30000);
        const bool bad = end != End::Done || !trial->said.empty();
        const bool atTheEnd = done.find("id = 9223372036854775807") != std::string::npos;
        greatest += atTheEnd;
        if (end == End::Fault)
            ++faults;
        else if (end == End::StillRunning)
            ++endless;
        else if (atTheEnd && bad)
            ++greatestBad;
        else if (trial->unusable)
            ++(loose ? looseUnusable : unusable);
        else if (!trial->said.empty())
            ++(loose ? looseOther : other);
        else
            least = std::min(least, static_cast<int>(trial->saves));
        if (bad && (!atTheEnd || greatestBad <= 2) && faults + endless + unusable + other <= 30)
            std::printf("    round %d%s: %s\n      after: %s\n", round, loose ? " (tables without their rules)" : "",
                        end == End::Fault ? "FAULT" : end == End::StillRunning ? "DOES NOT END" : trial->said.c_str(), done.c_str());
        if (end == End::StillRunning)
            continue;  // its file stays open, and the trial is still in use
        for (const char* suffix : {"", "-wal", "-shm"})
            fs::remove(trial->file.string() + suffix, ec);
        delete trial;
    }
    std::printf("    %d uses after %d changes: %d faults, %d without an end, %d left the memory unusable, %d other; the fewest saves left where it held: %d of 41\n", rounds,
                applied, faults, endless, unusable, other, least);
    // SQLite then gives the next row a number at random, and the memory goes by the numbers for the order it took saves in: so such a
    // row is given another number first (Remembered::GiveNumbers).
    std::printf("    of them %d with a row numbered 9223372036854775807: in %d the saves hang together otherwise once the file is opened again\n", greatest, greatestBad);
    CHECK_EQ(looseUnusable + looseOther, 0);
    CHECK_EQ(faults, 0);
    CHECK_EQ(endless, 0);
    CHECK_EQ(unusable, 0);
    CHECK_EQ(other, 0);
    CHECK_EQ(greatestBad, 0);
}

// The two uses above that left the memory unusable, by themselves: the row of the save taken in last is gone from `save`
// (somebody tidied the file with a tool), and its bytes are still in `save_bytes`. SQLite's check finds nothing wrong
// with that. The next save is given the number that is free again, its bytes cannot be stored under it, and so it is
// with every save from then on: nothing is remembered any more, and the history is made of the folder alone.
TEST(c1_a_row_gone_from_the_list_does_not_cost_the_memory)
{
    const Desk desk("row-gone");
    desk.GameSaves("log-1.fl", "Save1a01.fl");
    desk.GameSaves("log-2.fl", "Save1a02.fl");
    desk.GameSaves("log-3.fl", "Save1a03.fl");
    desk.GameSaves("log-now.fl", "AutoSave.fl");
    desk.Start();
    WorkingOut work{&Mini(), &desk.saves};
    CHECK(Attempt(&WorkingOut::Run, &work) == End::Done);
    CHECK(tv::data::GetHistory()->source == History::Source::Database);
    CHECK_EQ(tv::data::GetHistory()->moments.size(), size_t(4));

    CHECK(Sql(desk.File(), "DELETE FROM save WHERE id = (SELECT max(id) FROM save)"));
    desk.Start();  // the game is started again
    stand_ins::Logged().clear();
    desk.GameSaves("log-later.fl", "AutoSave.fl");
    for (int look = 0; look < 2; ++look) {
        CHECK(Attempt(&WorkingOut::Run, &work) == End::Done);
        const std::shared_ptr<const History> history = tv::data::GetHistory();
        std::printf("    look %d: %zu saves in the history, made of %s\n", look + 1, history->moments.size(),
                    history->source == History::Source::Database ? "the memory" : "the save folder alone");
        CHECK(history->source == History::Source::Database);
    }
    for (const std::string& line : stand_ins::Logged())
        if (line.find("data: memory:") != std::string::npos)
            std::printf("    log: %s\n", line.substr(0, 230).c_str());
}

// ------------------------------------------------------------------------------------------------
// A remembered save whose bytes were gone, and the file that brings it back
// ------------------------------------------------------------------------------------------------

// Whatever comes back has to be the save that was remembered. First the right file; then one that claims the same
// content and holds another save (a reader of another version, or two texts with one number).
TEST(c1_what_comes_back_is_what_was_remembered)
{
    CareerPlan plan;
    plan.saves = 24;
    plan.seed = 9;
    plan.goesBackEvery = 0;
    const std::vector<fl::Snapshot> saves = MakeUpCareer(Mini(), plan);
    std::map<uint64_t, std::string> packed;
    for (const fl::Snapshot& save : saves)
        packed[save.content] = tv::data::Pack(Arriving(save, false).save);
    const auto wrongOnes = [&](Remembered& memory, uint64_t but = 0) {
        int wrong = 0;
        for (int i = 0; i < static_cast<int>(memory.List().size()); ++i) {
            fl::Snapshot whole;
            if (!memory.Whole(i, &whole).ok() || (whole.content != but && tv::data::Pack(whole) != packed[whole.content]))
                ++wrong;
        }
        return wrong;
    };
    for (const bool right : {true, false}) {
        const fs::path file = ScratchFolder(right ? "back-right" : "back-wrong") / "computer.db";
        {
            Remembered memory(file);
            CHECK(memory.Open().ok());
            int added = 0;
            std::vector<Remembered::Arrival> arrivals;
            for (const fl::Snapshot& save : saves)
                arrivals.push_back(Arriving(save, false));
            CHECK(memory.Add(arrivals, &added).ok());
            CHECK_EQ(added, 24);
        }
        // The tenth save taken in is a whole one or a difference; either way some hang on it.
        CHECK(Sql(file, "UPDATE save_bytes SET bytes = x'0102030405060708' WHERE save = 10"));
        Remembered memory(file);
        CHECK(memory.Open().ok());
        const int left = static_cast<int>(memory.List().size());
        std::printf("    %s: with the tenth save's bytes gone, %d of 24 are left (%d left out)\n", right ? "the right file" : "another save under the same number", left,
                    memory.LeftOut());
        CHECK(left < 24 && left >= 16);
        CHECK_EQ(wrongOnes(memory), 0);
        // Which one was it? The one that is missing and whose file turns up again.
        uint64_t gone = 0;
        for (const fl::Snapshot& save : saves) {
            bool there = false;
            for (const fl::Snapshot& listed : memory.List())
                there = there || listed.content == save.content;
            if (!there && gone == 0)
                gone = save.content;
        }
        CHECK(gone != 0);
        fl::Snapshot back;
        for (const fl::Snapshot& save : saves)
            if (save.content == gone)
                back = save;
        if (!right) {
            back.pilot.money += 123456.0;  // another save, the same number
            back.visited.bases.insert(4242);
        }
        int added = 0;
        CHECK(memory.Add({Arriving(back, false)}, &added).ok());
        const int now = static_cast<int>(memory.List().size());
        const int wrong = wrongOnes(memory, right ? 0 : gone);
        std::printf("      its file turns up again: %d taken in, %d of 24 are there, %d of them are not what was remembered\n", added, now, wrong);
        CHECK_EQ(wrong, 0);
        if (right)
            CHECK_EQ(now, 24);
        memory.Close();
        CHECK(memory.Open().ok());
        CHECK_EQ(static_cast<int>(memory.List().size()), now);
        CHECK_EQ(wrongOnes(memory, right ? 0 : gone), 0);
        CHECK_EQ(WrongWith(memory.Lineage(), memory.List().size()), std::string());
    }
}
