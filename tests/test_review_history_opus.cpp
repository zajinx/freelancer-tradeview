// Written by a reviewer (Opus) of 0.5.0: each of these showed something wrong in the history or the ship's memory and
// failed until that was put right, except where it says that it held. They stay as they were written, except for two that
// test_review_history_fable.cpp has as well, and for the half minute one of them waited. Every database here is made
// under the build folder.
#include "testing.h"

#include <windows.h>

#include <crtdbg.h>

#include <algorithm>
#include <chrono>
#include <cstdio>
#include <filesystem>
#include <fstream>
#include <iterator>
#include <random>
#include <tuple>

#include "fixture_install.h"
#include "fixture_saves.h"
#include "fldata/eventwords.h"
#include "fldata/flhash.h"
#include "fldata/index.h"
#include "fldata/lineage.h"
#include "made_up_career.h"
#include "plugin/data/memory.h"
#include "plugin/data/remember.h"
#include "plugin/data/remembered.h"
#include "plugin/data/snapshot_code.h"
#include "plugin_stand_ins.h"
#include "sqlite3.h"
#include "told.h"

namespace {

namespace fs = std::filesystem;
using tv::data::History;
using tv::data::Remembered;

constexpr uint64_t kSecond = 10000000ull;
constexpr uint64_t kDay = 24ull * 3600ull * kSecond;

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

fs::path Scratch(const char* name)
{
    const fs::path folder = MiniInstall() / "scratch" / "review" / name;
    std::error_code ec;
    fs::remove_all(folder, ec);
    fs::create_directories(folder, ec);
    CHECK(fs::is_empty(folder, ec));
    return folder / "computer.db";
}

int Add(Remembered* memory, const std::vector<fl::Snapshot>& saves)
{
    std::vector<Remembered::Arrival> arrivals;
    for (const fl::Snapshot& save : saves)
        arrivals.push_back({save, static_cast<int64_t>(save.savedAt), 1000});
    int added = -1;
    const tv::store::Result result = memory->Add(std::move(arrivals), &added);
    CHECK_EQ(result.text, std::string());
    CHECK(result.ok());
    return added;
}

void Sql(const fs::path& file, const std::string& sql)
{
    sqlite3* db = nullptr;
    CHECK(sqlite3_open(file.string().c_str(), &db) == SQLITE_OK);
    char* error = nullptr;
    CHECK(sqlite3_exec(db, sql.c_str(), nullptr, nullptr, &error) == SQLITE_OK);
    if (error != nullptr)
        testing::Fail(__FILE__, __LINE__, error);
    CHECK(sqlite3_close(db) == SQLITE_OK);
}

std::vector<fl::Snapshot> Career(int saves)
{
    CareerPlan plan;
    plan.saves = saves;
    plan.goesBackEvery = 0;
    return MakeUpCareer(Mini(), plan);
}

// How many of the saves stand on the line of the career that is being played.
size_t OnTheLine(const fl::Lineage& lineage)
{
    return lineage.current < 0 ? 0 : lineage.careers[static_cast<size_t>(lineage.current)].line.size();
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
// Does it on a thread of its own, and gives up after five seconds. What it uses has to be left lying about then.
End Attempt(void (*work)(void*), void* data)
{
    Job* const job = new Job{work, data};
    const HANDLE thread = CreateThread(nullptr, 0, &RunJob, job, 0, nullptr);
    CHECK(thread != nullptr);
    if (WaitForSingleObject(thread, 5000) == WAIT_TIMEOUT) {
        SuspendThread(thread);  // so that it takes no processor time from the tests after it
        return End::StillRunning;
    }
    CloseHandle(thread);
    return job->fault ? End::Fault : End::Done;
}

void AskForLineage(void* memory) { static_cast<Remembered*>(memory)->Lineage(); }

}  // namespace

// ------------------------------------------------------------------------------------------------
// A save made while the computer's clock was ahead
// ------------------------------------------------------------------------------------------------

// Forty saves of one career, flown one after the other. The clock was a year ahead for the tenth of them.
// Everything flown afterwards is told as "flown and then gone back on", and the ledger and the chart end there.
TEST(review_a_save_dated_ahead_does_not_end_the_history)
{
    std::vector<fl::Snapshot> saves = Career(40);
    CHECK_EQ(OnTheLine(fl::TraceLineage(saves)), size_t(40));
    saves[9].savedAt += 365 * kDay;

    // As fl::ReadSnapshots and the memory have them: in the order they were made.
    std::sort(saves.begin(), saves.end(), [](const fl::Snapshot& a, const fl::Snapshot& b) { return a.savedAt < b.savedAt; });
    const History history = tv::data::MakeHistory(fl::Catalog(Mini()), saves);
    std::printf("    the folder: %zu of 40 saves on the line, %zu flights, %d flights gone back on\n", history.line.size(), history.flights.size(),
                history.flightsOffLine);
    CHECK(history.line.size() >= 39);

    Remembered memory(Scratch("ahead"));
    CHECK(memory.Open().ok());
    CHECK_EQ(Add(&memory, saves), 40);
    std::printf("    the memory: %zu of 40 saves on the line\n", OnTheLine(memory.Lineage()));
    CHECK(OnTheLine(memory.Lineage()) >= 39);
}

// The clock is three hours behind for one evening (Windows and another system on one computer, or a journey west).
TEST(review_an_evening_with_the_clock_behind)
{
    std::vector<fl::Snapshot> saves = Career(40);
    uint64_t behind = 0;
    for (size_t i = 20; i < saves.size(); ++i) {
        if (behind == 0)
            behind = saves[i].savedAt - saves[19].savedAt + 3 * 3600 * kSecond;
        saves[i].savedAt -= behind;
    }
    std::sort(saves.begin(), saves.end(), [](const fl::Snapshot& a, const fl::Snapshot& b) { return a.savedAt < b.savedAt; });
    const History history = tv::data::MakeHistory(fl::Catalog(Mini()), saves);
    std::printf("    %zu of 40 saves on the line, %d flights gone back on\n", history.line.size(), history.flightsOffLine);
    CHECK_EQ(history.line.size(), size_t(40));
}

// ------------------------------------------------------------------------------------------------
// Rows that SQLite finds nothing wrong with, and that cannot be
// ------------------------------------------------------------------------------------------------

struct Arriving {
    Remembered* memory;
    std::vector<Remembered::Arrival> arrivals;
};
void TakeIn(void* data)
{
    Arriving* const work = static_cast<Arriving*>(data);
    int added = 0;
    work->memory->Add(std::move(work->arrivals), &added);
}

// One number of one row is another one: the first save follows the last. And then the game makes a save at a point of the story.
TEST(review_parents_in_a_ring_do_not_hold_the_thread_for_good)
{
    const fs::path file = Scratch("ring");
    std::vector<fl::Snapshot> saves = Career(12);
    fl::Snapshot story = saves.back();
    saves.pop_back();
    story.pilot.description = 1999;  // a title of the story's own that no other save has
    {
        Remembered memory(file);
        CHECK(memory.Open().ok());
        CHECK_EQ(Add(&memory, saves), 11);
    }
    Sql(file, "UPDATE save SET parent = (SELECT max(id) FROM save) WHERE id = 1");
    Remembered* const memory = new Remembered(file);
    CHECK(memory->Open().ok());
    const End end = Attempt(&TakeIn, new Arriving{memory, {{story, static_cast<int64_t>(story.savedAt), 1000}}});
    CHECK(end != End::StillRunning);
    CHECK(end != End::Fault);
}

// No damage at all: a save whose stamp has its highest bit set (tstamp = 4294967295,...) is in the folder once.
TEST(review_a_stamp_beyond_all_dates_does_not_break_the_memory)
{
    const fs::path file = Scratch("stamp");
    std::vector<fl::Snapshot> saves = Career(12);
    saves.back().savedAt = 0xFFFFFFFF00000000ull;
    {
        Remembered memory(file);
        CHECK(memory.Open().ok());
        CHECK_EQ(Add(&memory, saves), 12);
        CHECK(Attempt(&AskForLineage, &memory) == End::Done);  // still in order while it is open
    }
    Remembered* const memory = new Remembered(file);  // the next time it is opened
    CHECK(memory->Open().ok());
    const End end = Attempt(&AskForLineage, memory);
    CHECK(end != End::Fault);
    CHECK(end != End::StillRunning);
}

// ------------------------------------------------------------------------------------------------
// How much one damaged save takes with it
// ------------------------------------------------------------------------------------------------

TEST(review_one_damaged_save_does_not_take_thirty_others_along)
{
    const fs::path file = Scratch("chain");
    {
        Remembered memory(file);
        CHECK(memory.Open().ok());
        CHECK_EQ(Add(&memory, Career(66)), 66);
    }
    Sql(file, "UPDATE save_bytes SET bytes = CAST(substr(bytes, 1, length(bytes) - 1) || x'FF' AS BLOB) WHERE save = 1");
    Remembered memory(file);
    const tv::store::Result opened = memory.Open();
    CHECK(opened.ok());
    std::printf("    %d of 66 saves are left out: %s\n", memory.LeftOut(), opened.text.c_str());
    CHECK(memory.LeftOut() <= 8);
}

// ------------------------------------------------------------------------------------------------
// The memory cannot be had when the game starts, and can be half a minute later
// ------------------------------------------------------------------------------------------------

TEST(review_history_comes_back_once_the_memory_can_be_used_again)
{
    const fs::path file = Scratch("again");
    const fs::path plugin = file.parent_path(), folder = plugin / "saves";
    std::error_code ec;
    fs::create_directories(folder, ec);
    const auto write = [&](const char* fixture) {
        fs::copy_file(FixtureSaves() / fixture, folder / "AutoSave.fl", fs::copy_options::overwrite_existing, ec);
        CHECK(!ec);
        fs::last_write_time(folder / "AutoSave.fl", fs::file_time_type::clock::now() - std::chrono::seconds(5), ec);
    };
    stand_ins::Logged().clear();
    tv::data::RememberIn(plugin);
    for (const char* save : {"log-1.fl", "log-2.fl", "log-now.fl", "log-last.fl"}) {
        write(save);
        CHECK(tv::data::RememberNewSaves(folder));
    }
    // The next start: a backup program, say, has the file for itself for some seconds.
    tv::data::RememberIn(plugin);
    const HANDLE holder = CreateFileW(file.c_str(), GENERIC_READ, 0, nullptr, OPEN_EXISTING, 0, nullptr);
    CHECK(holder != INVALID_HANDLE_VALUE);
    tv::data::WorkOutHistory(Mini(), folder);
    CHECK_EQ(tv::data::GetHistory()->moments.size(), size_t(1));  // the folder alone: right so far
    CloseHandle(holder);
    CHECK(!tv::data::RememberNewSaves(folder));  // not at once: whoever has it may be busy with it for a while
    tv::data::RetryMemoryAfter(std::chrono::milliseconds(50));              // half a minute, as it is shipped
    Sleep(100);
    // What the data thread does every two seconds from here on (game_data.cpp, WatchTheSaves): only when this
    // says true is the history worked out again.
    bool again = false;
    for (int look = 0; look < 3; ++look)
        again = tv::data::RememberNewSaves(folder) || again;
    CHECK(stand_ins::LoggedLine("data: memory: computer.db can be used again"));
    CHECK(again);
    tv::data::RetryMemoryAfter(tv::data::kRetryMemoryAfter);
    tv::data::WorkOutHistory(Mini(), folder);
    CHECK_EQ(tv::data::GetHistory()->moments.size(), size_t(4));
    CHECK(!tv::data::RememberNewSaves(folder));  // and once only
    tv::data::RememberIn(fs::path());
}

// ------------------------------------------------------------------------------------------------
// Two installs on one computer, each with a save folder of its own
// ------------------------------------------------------------------------------------------------

// The first is played, then the other, then the first is started again: whose log does it show?
TEST(review_the_log_is_of_the_save_folder_the_game_uses)
{
    const fs::path plugin = Scratch("two-installs").parent_path();
    tv::data::RememberIn(plugin);
    const auto of = [&](const fs::path& folder) {
        tv::data::WorkOutHistory(Mini(), folder);
        const std::shared_ptr<const History> history = tv::data::GetHistory();
        return history->line.empty() ? std::string() : history->moments[static_cast<size_t>(history->line.back())].file;
    };
    std::error_code ec;
    const fs::path one = plugin / "one", other = plugin / "other";
    fs::create_directories(one, ec);
    fs::create_directories(other, ec);
    fs::copy_file(FixtureSaves() / "past" / "z1-new-game.fl", one / "one.fl", ec);
    fs::copy_file(FixtureSaves() / "log-1.fl", other / "other.fl", ec);
    for (const fs::path& file : {one / "one.fl", other / "other.fl"})
        fs::last_write_time(file, fs::file_time_type::clock::now() - std::chrono::seconds(5), ec);
    CHECK_EQ(of(one), std::string("one.fl"));
    const std::string second = of(other), first = of(one);
    std::printf("    in the other: %s; back in the first: %s\n", second.c_str(), first.c_str());
    CHECK_EQ(second, std::string("other.fl"));
    CHECK_EQ(first, std::string("one.fl"));
    tv::data::RememberIn(fs::path());
}

// ------------------------------------------------------------------------------------------------
// A guess is worded as a guess
// ------------------------------------------------------------------------------------------------

// Ten gold on board at Planet Alpha, none at Beta Station; both buy gold, and the credits fit neither. The
// events mark the place as a guess (Money::Estimated); the words put the sale under "Landed on Beta Station".
TEST(review_a_guessed_place_is_called_probable_at_the_ends_of_a_flight_too)
{
    const fl::Catalog catalog(Mini());
    const fl::Narrator narrator(catalog);
    std::vector<fl::Snapshot> saves(2);
    for (fl::Snapshot& save : saves) {
        save.pilot.system = "Aa01";
        save.pilot.base = "Aa01_01_Base";
        save.room = 1;
        save.pilot.money = 10000;
        save.pilot.ship = fl::CreateId("test_fighter");
        save.pilot.missionNum = 1;
        for (const char* system : {"Aa01", "Bb01"}) {
            save.visited.systems.insert(fl::CreateId(system));
            save.visited.bases.insert(fl::CreateId(std::string(system) + "_01_Base"));
        }
    }
    saves[0].hold.push_back({fl::CreateId("commodity_gold"), 10, 1.0, false});
    saves[0].pilot.cargo.push_back({fl::CreateId("commodity_gold"), 10});
    saves[0].savedAt = 1000;
    saves[1].savedAt = 2000;
    saves[1].pilot.system = "Bb01";
    saves[1].pilot.base = "Bb01_01_Base";
    saves[1].pilot.secondsPlayed = 600;
    saves[1].pilot.money = 10777;
    const std::vector<fl::Flight> flights = fl::FlightsOf(catalog, saves, fl::StretchesOf(catalog, saves, {0, 1}));
    CHECK_EQ(flights.size(), size_t(1));
    std::string sale;
    for (const fl::Flight& flight : flights) {
        std::printf("    %s\n", narrator.Tell(flight).route.c_str());
        for (const fl::Chapter& chapter : narrator.Tell(flight).chapters) {
            std::printf("    %s\n", fl::TextOf(chapter.title).c_str());
            for (const fl::EventLine& line : chapter.lines) {
                std::printf("      %s\n", fl::TextOf(line).c_str());
                if (fl::TextOf(line).find("Sold") == 0)
                    sale = fl::TextOf(line);
            }
        }
        for (const fl::Event& event : flight.events)
            if (event.kind == fl::EventKind::Sold)
                CHECK(event.money == fl::Money::Estimated);
    }
    CHECK(!sale.empty());
    CHECK(sale.find("probably") != std::string::npos);
}

// ------------------------------------------------------------------------------------------------
// The memory's own rule of what follows what, against the library's (this one holds)
// ------------------------------------------------------------------------------------------------

namespace {

// A dozen saves made of a few small numbers, so that every tie and every contradiction turns up.
std::vector<fl::Snapshot> Muddle(std::mt19937* dice, bool gaps)
{
    const auto up = [dice](unsigned below) { return (*dice)() % below; };
    std::vector<fl::Snapshot> saves;
    for (int i = 0; i < 12; ++i) {
        fl::Snapshot save;
        if (!saves.empty() && up(4) != 0)
            save = saves[up(static_cast<unsigned>(saves.size()))];  // flown on from an older one
        save.content = 1000 + static_cast<uint64_t>(i);
        save.file = "s" + std::to_string(up(3)) + ".fl";
        save.savedAt = save.savedAt == 0 || up(6) == 0 ? 100 + up(20) : save.savedAt + up(4);
        save.pilot.secondsPlayed += up(3);
        if (gaps && up(5) == 0)
            save.gameSeconds = 0.0;
        else
            save.gameSeconds = save.pilot.secondsPlayed + up(3);
        save.pilot.name = up(8) == 0 ? "" : "Trent";
        save.pilot.missionNum = gaps && up(6) == 0 ? -1 : std::max(save.pilot.missionNum, 0) + (up(4) == 0 ? 1 : 0);
        save.pilot.description = up(3) == 0 ? 1700 + up(3) : up(2) == 0 ? fl::kAutoSaveTitle : 0;
        if (up(2) == 0)
            save.visited.systems.insert(1 + up(3));
        if (up(2) == 0)
            save.visited.bases.insert(10 + up(3));
        if (up(3) == 0) {
            const uint32_t ship = 5 + up(2);
            const auto known = std::find_if(save.killsByShip.begin(), save.killsByShip.end(), [&](const auto& one) { return one.what == ship; });
            if (known != save.killsByShip.end())
                ++known->count;
            else
                save.killsByShip.push_back({ship, 1});
        }
        if (gaps && up(5) == 0) {
            save.map.clear();
        } else {
            const uint32_t what = 3 + up(4);
            if (std::none_of(save.map.begin(), save.map.end(), [&](const auto& mark) { return mark.what == what; }))
                save.map.push_back({what, 1});
            std::sort(save.map.begin(), save.map.end(), [](const auto& a, const auto& b) { return a.what < b.what; });
        }
        saves.push_back(std::move(save));
    }
    return saves;
}

// How many of so many muddles hang together otherwise in the memory than fl::TraceLineage has it.
int Differ(bool gaps, int rounds)
{
    std::mt19937 dice(gaps ? 5u : 3u);
    int differ = 0;
    for (int round = 0; round < rounds; ++round) {
        std::vector<fl::Snapshot> saves = Muddle(&dice, gaps);
        Remembered memory(Scratch(gaps ? "muddle-gaps" : "muddle"));
        CHECK(memory.Open().ok());
        for (size_t at = 0; at < saves.size();) {
            const size_t next = std::min(saves.size(), at + 1 + dice() % 5);
            Add(&memory, std::vector<fl::Snapshot>(saves.begin() + static_cast<std::ptrdiff_t>(at), saves.begin() + static_cast<std::ptrdiff_t>(next)));
            at = next;
        }
        std::vector<fl::Snapshot> inOrder;
        for (const fl::Snapshot& listed : memory.List())
            inOrder.push_back(*std::find_if(saves.begin(), saves.end(), [&](const fl::Snapshot& one) { return one.content == listed.content; }));
        const std::string traced = All(fl::TraceLineage(inOrder)), told = All(memory.Lineage());
        if (traced != told && differ++ == 0)
            std::printf("    the first that differs:\n%s\n  and in the memory\n%s\n", traced.c_str(), told.c_str());
    }
    return differ;
}

}  // namespace

TEST(review_memory_and_library_agree_on_any_muddle_of_saves)
{
    CHECK_EQ(Differ(false, 400), 0);
}

TEST(review_memory_and_library_agree_where_saves_leave_things_out)
{
    const int differ = Differ(true, 400);
    std::printf("    %d of 400 differ\n", differ);
    CHECK_EQ(differ, 0);
}

// ------------------------------------------------------------------------------------------------
// Saves with nonsense in them, all the way to the words (this one holds; in a Debug build every index is checked)
// ------------------------------------------------------------------------------------------------

namespace {

std::vector<std::string> Lines(const fs::path& file)
{
    std::ifstream in(file, std::ios::binary);
    std::vector<std::string> lines;
    for (std::string line; std::getline(in, line);)
        lines.push_back(line);
    return lines;
}

// One to eight lines of the save say something else, twice, or nothing any more.
std::string Spoilt(std::vector<std::string> lines, std::mt19937* dice)
{
    static const char* const kNonsense[] = {"-1", "0", "4294967295", "4294967296", "2147483647", "2147483648", "-2147483649", "1e300", "-1e300", "nan", "inf", "99999999999999999999",
                                            "", "abc", "0.5", "-0.0", "1628", "7", "999999999", "Aa01", "Bb01_01_Base", "li_n_grp"};
    for (unsigned change = 1 + (*dice)() % 8; change > 0 && lines.size() > 8; --change) {
        const size_t at = (*dice)() % lines.size();
        switch ((*dice)() % 6) {
        case 0: lines.insert(lines.begin() + static_cast<std::ptrdiff_t>(at), std::string(lines[(*dice)() % lines.size()])); break;
        case 1:
            if (lines[at].find('[') == std::string::npos)
                lines.erase(lines.begin() + static_cast<std::ptrdiff_t>(at));
            break;
        default: {
            const size_t equals = lines[at].find('=');
            if (equals == std::string::npos)
                break;
            std::vector<std::string> values(1);
            for (const char letter : lines[at].substr(equals + 1)) {
                if (letter == ',')
                    values.emplace_back();
                else if (letter != '\r')
                    values.back() += letter;
            }
            values[(*dice)() % values.size()] = kNonsense[(*dice)() % std::size(kNonsense)];
            std::string line = lines[at].substr(0, equals + 1);
            for (size_t i = 0; i < values.size(); ++i)
                line += (i == 0 ? " " : ",") + values[i];
            lines[at] = line + "\r";
        }
        }
    }
    std::string text;
    for (const std::string& line : lines)
        text += line + "\n";
    return text;
}

bool Finite(double value) { return value - value == 0.0; }

struct Nonsense {
    int careers = 0, read = 0, refused = 0, flights = 0, lines = 0;
    std::string problem;
};
void TellNonsense(void* data)
{
    Nonsense& told = *static_cast<Nonsense*>(data);
    static const fl::Catalog catalog(Mini());
    static const fl::Narrator narrator(catalog);
    std::vector<std::vector<std::string>> files;
    for (const fs::directory_entry& entry : fs::directory_iterator(FixtureSaves() / "past"))
        files.push_back(Lines(entry.path()));
    for (const char* file : {"log-1.fl", "log-2.fl", "log-now.fl", "log-later.fl", "log-last.fl"})
        files.push_back(Lines(FixtureSaves() / file));
    std::mt19937 dice(17);
    for (; told.careers < 3000 && told.problem.empty(); ++told.careers) {
        std::vector<fl::Snapshot> saves;
        for (const std::vector<std::string>& lines : files) {
            fl::Snapshot save;
            if (!fl::ParseSnapshot(Spoilt(lines, &dice), &save, nullptr)) {
                ++told.refused;
                continue;
            }
            ++told.read;
            save.file = "s" + std::to_string(saves.size()) + ".fl";
            fl::Snapshot back = save;
            if (!tv::data::Unpack(tv::data::Pack(save), &back))
                told.problem = "what was packed does not unpack";
            else if (Told(back) != Told(save))
                told.problem = "what was packed comes out otherwise: " + FirstDifference(Told(save), Told(back));
            saves.push_back(std::move(save));
        }
        std::sort(saves.begin(), saves.end(), [](const fl::Snapshot& a, const fl::Snapshot& b) {
            return std::tie(a.savedAt, a.pilot.secondsPlayed, a.file) < std::tie(b.savedAt, b.pilot.secondsPlayed, b.file);
        });
        const History history = tv::data::MakeHistory(catalog, saves);
        double sum = history.ledger.first;
        for (const fl::Purpose& purpose : fl::PurposesOf(history.ledger))
            sum += purpose.credits;
        if (!Finite(sum) || !Finite(history.ledger.PerHour()))
            told.problem = "the ledger is no number";
        for (const fl::Flight& flight : history.flights) {
            ++told.flights;
            for (const fl::Chapter& chapter : narrator.Tell(flight).chapters)
                told.lines += static_cast<int>(chapter.lines.size());
        }
    }
}

}  // namespace

TEST(review_nonsense_in_saves_is_told_without_a_fault)
{
    _CrtSetReportMode(_CRT_ASSERT, _CRTDBG_MODE_FILE);
    _CrtSetReportFile(_CRT_ASSERT, _CRTDBG_FILE_STDERR);
    _CrtSetReportMode(_CRT_ERROR, _CRTDBG_MODE_FILE);
    _CrtSetReportFile(_CRT_ERROR, _CRTDBG_FILE_STDERR);
    Nonsense told;
    Job job{&TellNonsense, &told};
    RunJob(&job);
    std::printf("    %d careers of %d saves (%d more were refused), %d flights, %d lines\n", told.careers, told.read, told.refused, told.flights, told.lines);
    CHECK(!job.fault);
    CHECK_EQ(told.problem, std::string());
}
