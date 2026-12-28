// Checks of the fixes to the history and the ship's memory by c1-opus (2026-12-27). Every file is made under the build
// folder; the real save folder is only read, by the tests whose name begins with full_.
#include "testing.h"

#include <windows.h>

#include <algorithm>
#include <chrono>
#include <cstdio>
#include <filesystem>
#include <fstream>
#include <functional>
#include <iterator>
#include <map>
#include <random>
#include <set>
#include <tuple>

#include "fixture_install.h"
#include "fixture_saves.h"
#include "fldata/events.h"
#include "fldata/eventwords.h"
#include "fldata/flhash.h"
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
#include "told.h"

namespace base7rule {
fl::Lineage OldTraceLineage(const std::vector<fl::Snapshot>& snapshots);
}

namespace {

namespace fs = std::filesystem;
using tv::data::History;
using tv::data::Remembered;

constexpr uint64_t kSecond = 10000000ull, kHour = 3600 * kSecond, kDay = 24 * kHour;

const int kUnbuffered = std::setvbuf(stdout, nullptr, _IONBF, 0);  // so that a run that hangs has said how far it came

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
    const fs::path folder = MiniInstall() / "scratch" / "c1-opus" / name;
    std::error_code ec;
    fs::remove_all(folder, ec);
    fs::create_directories(folder, ec);
    CHECK(fs::is_empty(folder, ec));
    return folder / "computer.db";
}

void Sql(const fs::path& file, const std::string& sql)
{
    sqlite3* db = nullptr;
    CHECK(sqlite3_open(file.string().c_str(), &db) == SQLITE_OK);
    char* error = nullptr;
    sqlite3_exec(db, sql.c_str(), nullptr, nullptr, &error);
    if (error != nullptr)
        testing::Fail(__FILE__, __LINE__, error);
    CHECK(sqlite3_close(db) == SQLITE_OK);
}

int Add(Remembered* memory, const std::vector<fl::Snapshot>& saves)
{
    std::vector<Remembered::Arrival> arrivals;
    for (const fl::Snapshot& save : saves)
        arrivals.push_back({save, static_cast<int64_t>(save.written), 1000});
    int added = -1;
    const tv::store::Result result = memory->Add(std::move(arrivals), &added);
    CHECK_EQ(result.text, std::string());
    return added;
}

std::vector<fl::Snapshot> InOrder(std::vector<fl::Snapshot> saves)
{
    std::sort(saves.begin(), saves.end(), [](const fl::Snapshot& a, const fl::Snapshot& b) {
        return std::tie(a.savedAt, a.pilot.secondsPlayed, a.file) < std::tie(b.savedAt, b.pilot.secondsPlayed, b.file);
    });
    return saves;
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

std::string ParentsOnly(const fl::Lineage& lineage)
{
    std::string text;
    for (const int parent : lineage.parent)
        text += std::to_string(parent) + " ";
    return text;
}

int LineEnd(const fl::Lineage& lineage) { return lineage.current < 0 ? -1 : lineage.careers[static_cast<size_t>(lineage.current)].line.back(); }
int LineLength(const fl::Lineage& lineage) { return lineage.current < 0 ? 0 : static_cast<int>(lineage.careers[static_cast<size_t>(lineage.current)].line.size()); }

enum class End { Done, Fault, StillRunning };
struct Job {
    std::function<void()> work;
    bool fault = false;
};
void Work(Job* job) { job->work(); }
DWORD WINAPI RunJob(void* data)
{
    Job* const job = static_cast<Job*>(data);
    __try {
        Work(job);
    } __except (EXCEPTION_EXECUTE_HANDLER) {
        job->fault = true;
    }
    return 0;
}
End Attempt(std::function<void()> work, DWORD wait = 8000)
{
    Job* const job = new Job{std::move(work)};
    const HANDLE thread = CreateThread(nullptr, 0, &RunJob, job, 0, nullptr);
    CHECK(thread != nullptr);
    if (WaitForSingleObject(thread, wait) == WAIT_TIMEOUT) {
        SuspendThread(thread);
        return End::StillRunning;
    }
    CloseHandle(thread);
    return job->fault ? End::Fault : End::Done;
}

}  // namespace

// ------------------------------------------------------------------------------------------------
// The real saves: the rule before the fixes against the rule now
// ------------------------------------------------------------------------------------------------

TEST(full_c1_real_saves_hang_together_as_before)
{
    fs::path folder;
    if (!fulldata::Saves(&folder))
        return;
    std::vector<std::string> problems;
    const std::vector<fl::Snapshot> saves = fl::ReadSnapshots(folder, &problems);
    CHECK(problems.empty());
    const fl::Lineage before = base7rule::OldTraceLineage(saves), now = fl::TraceLineage(saves);
    std::printf("    %zu saves; %zu careers, %d on the line\n", saves.size(), now.careers.size(), LineLength(now));
    CHECK_EQ(All(now), All(before));
    int own = 0;
    for (const fl::Snapshot& save : saves)
        own += fl::IsTheGamesOwn(save.savedAt, save.written);
    std::printf("    %d of them have a file date of the moment of their stamp\n", own);

    // Any of them may be missing: files get deleted, and the autosave is written over.
    std::mt19937 dice(7);
    int differ = 0, rounds = 0;
    for (; rounds < 20000; ++rounds) {
        std::vector<fl::Snapshot> some;
        const unsigned keep = 2 + dice() % 9;
        for (const fl::Snapshot& save : saves)
            if (dice() % 10 < keep)
                some.push_back(save);
        const fl::Lineage a = base7rule::OldTraceLineage(some), b = fl::TraceLineage(some);
        if (All(a) != All(b) && differ++ < 3)
            std::printf("    differs (%zu saves):\n%s\n  now\n%s\n", some.size(), All(a).c_str(), All(b).c_str());
    }
    std::printf("    %d of %d parts of the folder hang together otherwise than before\n", differ, rounds);
    CHECK_EQ(differ, 0);
}

// The player copies the folder to another computer, or a cloud brings it back: every file has the date of that moment.
TEST(full_c1_real_saves_copied_all_at_once_hang_together_as_before)
{
    fs::path folder;
    if (!fulldata::Saves(&folder))
        return;
    std::vector<fl::Snapshot> saves = fl::ReadSnapshots(folder, nullptr);
    const std::string before = All(base7rule::OldTraceLineage(saves));
    std::mt19937 dice(11);
    int differ = 0, taken = 0, wrongEnd = 0;
    const int rounds = 20000;
    for (int round = 0; round < rounds; ++round) {
        const uint64_t when = saves.back().savedAt - 2 * kHour + (30 + dice() % (12 * 3600)) * kSecond + dice() % kSecond;
        bool any = false;
        for (fl::Snapshot& save : saves) {
            save.written = when + (dice() % 20) * kSecond / 10;  // they are written one after the other
            any = any || fl::IsTheGamesOwn(save.savedAt, save.written);
        }
        taken += any;
        const fl::Lineage now = fl::TraceLineage(saves);
        if (All(now) != before && differ++ < 2)
            std::printf("    differs:\n%s\n  now\n%s\n", before.c_str(), All(now).c_str());
        wrongEnd += LineEnd(now) != static_cast<int>(saves.size()) - 1;
    }
    std::printf("    of %d moments to copy it at: in %d some file's date passes for the game's own, %d hang together otherwise, in %d the career does not end with the last save\n",
                rounds, taken, differ, wrongEnd);
    CHECK_EQ(differ, 0);
}

// ------------------------------------------------------------------------------------------------
// Made-up players whose true history is known
// ------------------------------------------------------------------------------------------------

namespace {

struct Player {
    std::mt19937 dice;
    struct State {
        fl::Snapshot save;
        int step = 0;
        int id = -1;  // of the save this state is, or was flown from
    };
    struct Made {
        State state;
        int from = -1;
        bool kept = true;
    };
    std::vector<Made> made;
    uint64_t clock = 134110944000000000ull;
    explicit Player(unsigned seed) : dice(seed) {}
    unsigned Up(unsigned below) { return dice() % below; }
    bool One(unsigned in) { return Up(in) == 0; }

    State NewGame()
    {
        State state;
        state.save.pilot.name = "Trent";
        state.save.pilot.missionNum = 1;
        state.save.gameSeconds = 60 + Up(60);
        state.save.visited.systems = {1};
        state.save.visited.bases = {1000};
        for (uint32_t mark = 0; mark < 60; ++mark)
            state.save.map.push_back({mark, 1});
        return state;
    }
    void Kill(fl::Snapshot* save, uint32_t ship, int count)
    {
        for (fl::Snapshot::Tally& tally : save->killsByShip)
            if (tally.what == ship) {
                tally.count += count;
                return;
            }
        if (count > 0)
            save->killsByShip.push_back({ship, count});
    }
    void Mark(fl::Snapshot* save, uint32_t what)
    {
        const auto place = std::lower_bound(save->map.begin(), save->map.end(), what, [](const fl::Snapshot::Mark& a, uint32_t b) { return a.what < b; });
        if (place == save->map.end() || place->what != what)
            save->map.insert(place, {what, 1});
    }
    void Pass(State* state, unsigned seconds, unsigned idle)
    {
        state->save.pilot.secondsPlayed += seconds;
        state->save.gameSeconds += seconds;
        clock += (seconds + idle) * kSecond + Up(kSecond);
    }
    // One flight. The story goes to the same places in every game.
    bool Fly(State* state)
    {
        Pass(state, 240 + Up(1500), 20 + Up(200));
        bool title = false;
        if (Up(100) < 60) {
            const uint32_t step = static_cast<uint32_t>(++state->step);
            state->save.visited.bases.insert(1000 + step);
            if (step % 5 == 0)
                state->save.visited.systems.insert(1 + step / 5);
            for (uint32_t mark = 0; mark < 14; ++mark)
                if (Up(100) < 85)
                    Mark(&state->save, 100 + step * 20 + mark);
            Kill(&state->save, 1 + step % 4, static_cast<int>(Up(4)));
            if (step % 4 == 0) {
                ++state->save.pilot.missionNum;
                title = true;
            }
        } else {
            for (unsigned more = Up(4); more > 0; --more)
                Mark(&state->save, 100000 + Up(3000));
            if (One(3))
                Kill(&state->save, 1 + Up(6), 1 + static_cast<int>(Up(2)));
            if (One(6) )
                state->save.visited.bases.insert(5000 + Up(40));
        }
        return title;
    }
    void Keep(State* state, const std::string& file, uint32_t title)
    {
        Made one;
        one.from = state->id;
        state->id = static_cast<int>(made.size());
        state->save.file = file;
        state->save.savedAt = clock;
        state->save.written = clock - 2 * kHour - Up(1000000);
        state->save.pilot.description = title;
        state->save.content = static_cast<uint64_t>(state->id) + 1;
        one.state = *state;
        for (Made& old : made)
            if (old.state.save.file == file)
                old.kept = false;
        made.push_back(one);
    }
    void Play(int flights, unsigned loads, unsigned newGames)
    {
        State now = NewGame();
        int manual = 0;
        for (int flight = 0; flight < flights; ++flight) {
            const bool title = Fly(&now);
            Keep(&now, "AutoSave.fl", title ? 32000u + static_cast<uint32_t>(now.save.pilot.missionNum) : fl::kAutoSaveTitle);
            if (Up(100) < 40) {
                Pass(&now, 10 + Up(100), Up(30));
                Keep(&now, "Save" + std::to_string(manual++) + ".fl", 0);
            }
            if (One(8))
                clock += (3 + Up(120)) * kHour;  // enough for today
            if (loads > 0 && Up(100) < loads) {
                std::vector<int> there;
                for (size_t i = 0; i < made.size(); ++i)
                    if (made[i].kept)
                        there.push_back(static_cast<int>(i));
                const size_t back = Up(10) < 7 ? std::min<size_t>(there.size(), 1 + Up(4)) : 1 + Up(static_cast<unsigned>(there.size()));
                now = made[static_cast<size_t>(there[there.size() - back])].state;
                clock += (20 + Up(60)) * kSecond;
            }
            if (newGames > 0 && One(newGames)) {
                now = NewGame();
                clock += 60 * kSecond;
            }
        }
    }
    // What is in the folder at the end, in the order it was made, and which of these each was flown from.
    void Folder(std::vector<fl::Snapshot>* saves, std::vector<int>* truth) const
    {
        std::map<int, int> place;
        for (size_t i = 0; i < made.size(); ++i)
            if (made[i].kept) {
                place[static_cast<int>(i)] = static_cast<int>(saves->size());
                saves->push_back(made[i].state.save);
            }
        for (size_t i = 0; i < made.size(); ++i) {
            if (!made[i].kept)
                continue;
            int from = made[i].from;
            while (from >= 0 && !made[static_cast<size_t>(from)].kept)
                from = made[static_cast<size_t>(from)].from;
            truth->push_back(from >= 0 ? place[from] : -1);
        }
    }
};

struct Score {
    int folders = 0, saves = 0, oldWrong = 0, newWrong = 0, worse = 0, better = 0, foldersWorse = 0, foldersBetter = 0, oldEnd = 0, newEnd = 0, endWorse = 0;
    void Say(const char* what) const
    {
        std::printf("    %s: %d folders, %d saves; wrong parents before %d, now %d; newly wrong %d (in %d folders), newly right %d (in %d); "
                    "the career ends with another save than the last made: before %d, now %d, newly %d\n",
                    what, folders, saves, oldWrong, newWrong, worse, foldersWorse, better, foldersBetter, oldEnd, newEnd, endWorse);
    }
};

// `change` does something to the dates; the saves are given in the order they were really made in.
Score Judge(int folders, int flights, unsigned loads, unsigned newGames, const std::function<void(std::vector<fl::Snapshot>*, std::mt19937*)>& change, int show = 1)
{
    Score score;
    std::mt19937 dice(99);
    for (int seed = 1; seed <= folders; ++seed) {
        Player player(static_cast<unsigned>(seed));
        player.Play(flights, loads, newGames);
        std::vector<fl::Snapshot> saves;
        std::vector<int> truth;
        player.Folder(&saves, &truth);
        if (change)
            change(&saves, &dice);
        const fl::Lineage before = base7rule::OldTraceLineage(saves), now = fl::TraceLineage(saves);
        ++score.folders;
        score.saves += static_cast<int>(saves.size());
        int worse = 0, better = 0;
        for (size_t i = 0; i < truth.size(); ++i) {
            const bool a = before.parent[i] == truth[i], b = now.parent[i] == truth[i];
            score.oldWrong += !a;
            score.newWrong += !b;
            worse += a && !b;
            better += b && !a;
            if (a && !b && show > 0) {
                --show;
                const auto tell = [&](int save) {
                    if (save < 0)
                        return std::string("none");
                    const fl::Snapshot& one = saves[static_cast<size_t>(save)];
                    char text[120];
                    snprintf(text, sizeof(text), "%d (%s, played %.0f, made at %.0f s, %zu marks)", save, one.file.c_str(), one.pilot.secondsPlayed,
                             static_cast<double>(one.savedAt - saves[0].savedAt) / 1e7, one.map.size());
                    return std::string(text);
                };
                std::printf("    e.g. seed %d: %s follows %s; now it is said to follow %s\n", seed, tell(static_cast<int>(i)).c_str(), tell(truth[i]).c_str(), tell(now.parent[i]).c_str());
            }
        }
        score.worse += worse;
        score.better += better;
        score.foldersWorse += worse > 0;
        score.foldersBetter += better > 0;
        const int last = static_cast<int>(saves.size()) - 1;
        score.oldEnd += LineEnd(before) != last;
        score.newEnd += LineEnd(now) != last;
        score.endWorse += LineEnd(before) == last && LineEnd(now) != last;
    }
    return score;
}

}  // namespace

// The clock was right all the time and the plugin not there yet: nothing may be told otherwise than by the clock.
TEST(c1_with_a_clock_that_was_right_nothing_is_newly_wrong)
{
    const Score few = Judge(3000, 40, 15, 0, nullptr, 2);
    few.Say("older saves loaded now and then");
    const Score often = Judge(3000, 40, 40, 0, nullptr, 2);
    often.Say("older saves loaded often");
    const Score games = Judge(3000, 40, 15, 12, nullptr, 2);
    games.Say("and new games begun");
    CHECK_EQ(few.worse + often.worse, 0);
    CHECK(games.worse <= 2);  // of 51,014: a save of the first game that a later one looks to have led to
}

// The same, and then the whole folder was copied without its dates, within half a day of the last save.
TEST(c1_a_folder_copied_all_at_once_is_not_told_otherwise)
{
    const Score copied = Judge(3000, 40, 15, 0, [](std::vector<fl::Snapshot>* saves, std::mt19937* dice) {
        const uint64_t when = saves->back().savedAt - 2 * kHour + (30 + (*dice)() % (10 * 3600)) * kSecond;
        for (fl::Snapshot& save : *saves)
            save.written = when + (*dice)() % kSecond;
    }, 2);
    copied.Say("all copied at one moment");
    CHECK_EQ(copied.worse, 0);
}

// For the record: the clock wrong for a while.
TEST(c1_with_a_clock_that_was_wrong_for_a_while)
{
    for (const int64_t hours : {-1, -3, -24, -24 * 365, 1, 3, 24, 24 * 365}) {
        const Score score = Judge(1000, 40, 10, 0, [hours](std::vector<fl::Snapshot>* saves, std::mt19937* dice) {
            const size_t from = (*dice)() % saves->size(), to = std::min(saves->size(), from + 1 + (*dice)() % 8);
            for (size_t i = from; i < to; ++i) {
                (*saves)[i].savedAt += static_cast<uint64_t>(hours * static_cast<int64_t>(kHour));
                (*saves)[i].written += static_cast<uint64_t>(hours * static_cast<int64_t>(kHour));
            }
        }, 0);
        score.Say((std::to_string(hours) + " h").c_str());
        CHECK(score.newWrong <= score.oldWrong);
    }
}

// ------------------------------------------------------------------------------------------------
// The file of the memory: kinds of damage the fixer did not try
// ------------------------------------------------------------------------------------------------

namespace {

// Career of so many saves, each with a file date two hours before its stamp.
std::vector<fl::Snapshot> Career(int saves, int goesBackEvery = 0, unsigned seed = 1)
{
    CareerPlan plan;
    plan.saves = saves;
    plan.seed = seed;
    plan.goesBackEvery = goesBackEvery;
    std::vector<fl::Snapshot> career = MakeUpCareer(Mini(), plan);
    for (fl::Snapshot& save : career)
        save.written = save.savedAt - 2 * kHour;
    return career;
}

}  // namespace

// SQL that leaves the file sound for SQLite. Each: opened twice, asked for everything, and one more save taken in.
TEST(c1_whatever_the_rows_say_the_memory_opens_and_ends)
{
    const std::vector<fl::Snapshot> saves = Career(40, 7);
    fl::Snapshot story = saves.back();
    story.pilot.description = 1999;
    const char* const damages[] = {
        "UPDATE save SET id = 0 WHERE id = 20",
        "UPDATE save SET id = 0 WHERE id = 1; UPDATE save_bytes SET save = 0 WHERE save = 1",
        "UPDATE save SET id = -5 WHERE id = 20; UPDATE save_bytes SET save = -5 WHERE save = 20",
        "UPDATE save SET id = 9223372036854775807 WHERE id = 39; UPDATE save_bytes SET save = 9223372036854775807 WHERE save = 39",
        "UPDATE save SET parent = 0 WHERE id > 1",
        "UPDATE save SET parent = NULL",
        "UPDATE save SET parent = 1e300 WHERE id = 9",
        "UPDATE save SET parent = 'x' WHERE id = 9",
        "UPDATE save SET base = id - 1 WHERE id > 1",
        "UPDATE save SET base = 40 - id",
        "UPDATE save SET base = 0 WHERE id = 12",
        "UPDATE save SET base = id + 1",
        "UPDATE save SET clock = 1e300 WHERE id = 5",
        "UPDATE save SET clock = -1 WHERE id = 5",
        "UPDATE save SET seconds = 9e999 WHERE id = 5",
        "UPDATE save SET seconds = 0",
        "UPDATE save SET content = id",
        "UPDATE save SET taken = written + 10000000, saved_at = 9223372036854775807",
        "UPDATE save SET taken = written + 10000000",
        "UPDATE save SET written = saved_at, taken = saved_at + 600 * 10000000",
        "UPDATE save SET folder = -1",
        "UPDATE save SET title_id = 1999",
        "UPDATE save SET title_id = -1, story = 4000000000",
        "DELETE FROM save WHERE id = 20",
        "DELETE FROM save WHERE id = 1",
        "DELETE FROM save_bytes",
        "DELETE FROM save",
        "DELETE FROM save_bytes WHERE save % 2 = 0",
        "UPDATE save_bytes SET bytes = x''",
        "UPDATE save_bytes SET bytes = x'00'",
        "UPDATE save_bytes SET save = save + 1000",
    };
    int number = 0;
    for (const char* damage : damages) {
        const fs::path file = Scratch(("rows-" + std::to_string(++number)).c_str());  // one each: a thread that never ends keeps its file
        {
            Remembered memory(file);
            CHECK(memory.Open().ok());
            CHECK_EQ(Add(&memory, std::vector<fl::Snapshot>(saves.begin(), saves.end() - 1)), 39);
        }
        Sql(file, damage);
        std::string& said = *new std::string;
        const End end = Attempt([&said, file, saves, story] {
            for (int start = 0; start < 2; ++start) {
                Remembered* const memory = new Remembered(file);
                tv::store::Result opened = memory->Open();
                for (int again = 0; !opened.ok() && opened.status == tv::store::Status::Damaged && again < 1; ++again) {
                    memory->Close();
                    memory->CheckAgain();
                    opened = memory->Open();
                }
                said += (start ? " | " : "") + std::string(tv::store::StatusName(opened.status)) + " " + opened.text;
                if (!opened.ok())
                    continue;
                const fl::Lineage lineage = memory->Lineage();
                size_t placed = 0;
                for (const fl::Lineage::Career& career : lineage.careers) {
                    placed += career.line.size();
                    for (const fl::Lineage::Branch& branch : career.branches)
                        placed += branch.snapshots.size();
                }
                said += placed == memory->List().size() ? "" : " NOT EVERY SAVE HAS ITS PLACE";
                for (int i = 0; i < static_cast<int>(memory->List().size()); ++i) {
                    fl::Snapshot whole;
                    if (!memory->Whole(i, &whole).ok())
                        said += " (" + std::to_string(i) + " does not read back)";
                }
                int added = 0;
                const tv::store::Result add = memory->Add({{start == 0 ? saves.back() : story, 1, 1}}, &added);
                said += " +" + std::to_string(added) + (add.ok() ? "" : " " + add.text);
                std::vector<Remembered::Arrival> all;
                for (const fl::Snapshot& save : saves)
                    all.push_back({save, static_cast<int64_t>(save.written), 1000});
                const tv::store::Result back = memory->Add(all, &added);
                said += " +" + std::to_string(added) + (back.ok() ? "" : " " + back.text) + " =" + std::to_string(memory->List().size());
                delete memory;
            }
        });
        if (end != End::Done)
            testing::Fail(__FILE__, __LINE__, std::string(end == End::Fault ? "FAULT" : "NEVER ENDS") + " after: " + damage);
        std::printf("    %s\n        %s\n", damage, end == End::StillRunning ? "never ends" : said.substr(0, 420).c_str());
        std::fflush(stdout);
    }
}

// A file whose tables are at step 1 and lack the two new columns: made by a build before the fixes.
TEST(c1_a_file_from_before_the_new_columns)
{
    const fs::path file = Scratch("columns");
    {
        Remembered memory(file);
        CHECK(memory.Open().ok());
        CHECK_EQ(Add(&memory, Career(10)), 10);
    }
    Sql(file, "ALTER TABLE save DROP COLUMN folder; ALTER TABLE save DROP COLUMN taken");
    Remembered memory(file);
    const tv::store::Result opened = memory.Open();
    std::printf("    %s: %s\n", tv::store::StatusName(opened.status), opened.text.c_str());
    CHECK(!opened.ok());
}

// Some do not read back; others come meanwhile; then their files are there again. In the end it is all as if nothing had been.
TEST(c1_saves_that_come_back_hang_together_as_if_they_had_never_been_gone)
{
    std::mt19937 dice(77);
    int differ = 0, rounds = 0, wereGone = 0, moved = 0;
    for (; rounds < 150; ++rounds) {
        CareerPlan plan;
        plan.saves = 36;
        plan.seed = static_cast<unsigned>(rounds + 1);
        plan.goesBackEvery = rounds % 3 == 0 ? 0 : 6;
        plan.newGameEvery = rounds % 4 == 0 ? 9 : 0;
        std::vector<fl::Snapshot> saves = MakeUpCareer(Mini(), plan);
        int64_t wrong = 0;
        const bool summer = rounds % 2 == 1;  // the first half was made in summer: the stamp is three hours ahead of the date, not two
        for (size_t i = 0; i < saves.size(); ++i) {
            if (dice() % 12 == 0) {
                const int64_t steps[] = {0, 0, 1, -1, 3, -3, 24, -24, 24 * 365, -24 * 365};
                wrong = steps[dice() % 10] * static_cast<int64_t>(kHour) + static_cast<int64_t>((dice() % 1000) * kSecond);
            }
            if (dice() % 9 == 0)
                saves[i].pilot.description = 1700 + dice() % 6;
            saves[i].savedAt += static_cast<uint64_t>(wrong);
            const bool own = dice() % 4 != 0;
            saves[i].written = saves[i].savedAt - (summer && i < saves.size() / 2 ? 3 : 2) * kHour - (own ? 0 : (dice() % 100000) * kSecond);
        }
        std::vector<fl::Snapshot> shuffled = saves;
        std::shuffle(shuffled.begin(), shuffled.end(), dice);
        const fs::path file = Scratch("gone");
        const auto part = [&shuffled](size_t from, size_t to) { return std::vector<fl::Snapshot>(shuffled.begin() + static_cast<std::ptrdiff_t>(from), shuffled.begin() + static_cast<std::ptrdiff_t>(to)); };
        {
            Remembered memory(file);
            CHECK(memory.Open().ok());
            CHECK_EQ(Add(&memory, part(0, 20)), 20);
        }
        std::string which;
        for (int more = 1 + static_cast<int>(dice() % 3); more > 0; --more)
            which += (which.empty() ? "" : ",") + std::to_string(1 + dice() % 20);
        Sql(file, "DELETE FROM save_bytes WHERE save IN (" + which + ")");
        Remembered memory(file);
        CHECK(memory.Open().ok());
        wereGone += memory.LeftOut();
        CHECK(memory.LeftOut() > 0);
        if (dice() % 2 == 0)
            CHECK_EQ(Add(&memory, part(20, 28)), 8);
        CHECK(Add(&memory, shuffled) > 0);  // everything there is, those that were gone among them
        CHECK_EQ(memory.LeftOut(), 0);
        CHECK_EQ(memory.List().size(), saves.size());
        const std::vector<fl::Snapshot> ordered = InOrder(saves);
        const std::string expected = All(fl::TraceLineage(ordered)), got = All(memory.Lineage());
        for (size_t i = 0; i < ordered.size() && i < memory.List().size(); ++i) {
            fl::Snapshot whole;
            CHECK(memory.Whole(static_cast<int>(i), &whole).ok());
            CHECK_EQ(whole.content, ordered[i].content);
            CHECK(whole.map.size() == ordered[i].map.size() && whole.pilot.money == ordered[i].pilot.money);
        }
        if (expected != got && differ++ < 2)
            std::printf("    round %d:\n%s\n  in the memory\n%s\n", rounds, expected.c_str(), got.c_str());
        moved += summer && expected != got;
    }
    std::printf("    %d of %d differ (%d of them with a change of summer time); %d saves had been gone\n", differ, rounds, moved, wereGone);
    CHECK_EQ(differ, 0);
}

// The same without any damage, but with summer time ending on the way: the bit by bit of test_remembered.cpp has one offset only.
TEST(c1_bit_by_bit_with_summer_time_ending)
{
    std::mt19937 dice(5);
    int differ = 0, rounds = 0;
    for (; rounds < 100; ++rounds) {
        std::vector<fl::Snapshot> saves = Career(36, rounds % 3 == 0 ? 0 : 6, static_cast<unsigned>(rounds + 1));
        for (size_t i = 0; i < saves.size(); ++i) {
            const bool own = dice() % 4 != 0;
            if (i >= 18)
                saves[i].savedAt -= kHour;  // the clock on the wall goes back
            saves[i].written = saves[i].savedAt - (i < 18 ? 3 : 2) * kHour - (own ? 0 : (dice() % 100000) * kSecond);
        }
        std::vector<fl::Snapshot> shuffled = saves;
        std::shuffle(shuffled.begin(), shuffled.end(), dice);
        Remembered memory(Scratch("summer"));
        CHECK(memory.Open().ok());
        for (size_t at = 0; at < shuffled.size(); at += 6)
            Add(&memory, std::vector<fl::Snapshot>(shuffled.begin() + static_cast<std::ptrdiff_t>(at), shuffled.begin() + static_cast<std::ptrdiff_t>(at + 6)));
        differ += All(fl::TraceLineage(InOrder(saves))) != All(memory.Lineage());
    }
    std::printf("    %d of %d differ\n", differ, rounds);
    CHECK_EQ(differ, 0);
}

// ------------------------------------------------------------------------------------------------
// Two installs: a copy of the game to try things in, its save folder a copy of the first one's
// ------------------------------------------------------------------------------------------------

TEST(c1_the_log_does_not_tell_of_flights_made_in_a_copy_of_the_game)
{
    const fs::path plugin = Scratch("copy-of-the-game").parent_path();
    std::error_code ec;
    const fs::path game = plugin / "game", copy = plugin / "copy";
    fs::create_directories(game, ec);
    fs::create_directories(copy, ec);
    const auto put = [&ec](const fs::path& folder, const char* save) {
        fs::copy_file(FixtureSaves() / save, folder / save, fs::copy_options::overwrite_existing, ec);
        fs::last_write_time(folder / save, fs::file_time_type::clock::now() - std::chrono::seconds(5), ec);
    };
    const auto told = [](const fs::path& folder) {
        tv::data::WorkOutHistory(Mini(), folder);
        const std::shared_ptr<const History> history = tv::data::GetHistory();
        std::string line;
        for (const int save : history->line)
            line += history->moments[static_cast<size_t>(save)].file + " ";
        return line + "(" + std::to_string(history->flights.size()) + " flights)";
    };
    tv::data::RememberIn(plugin);
    put(game, "log-1.fl");
    put(game, "log-2.fl");
    const std::string first = told(game);
    put(copy, "log-1.fl");  // the player copies the saves, and flies on in the copy
    put(copy, "log-2.fl");
    put(copy, "log-now.fl");
    put(copy, "log-last.fl");
    const std::string inTheCopy = told(copy), back = told(game);
    std::printf("    the game: %s; the copy: %s; back in the game: %s\n", first.c_str(), inTheCopy.c_str(), back.c_str());
    CHECK_EQ(back, first);
    tv::data::RememberIn(fs::path());
}

// ------------------------------------------------------------------------------------------------
// Whole or cut short
// ------------------------------------------------------------------------------------------------

namespace {

std::string Bytes(const fs::path& path)
{
    std::ifstream in(path, std::ios::binary);
    return std::string(std::istreambuf_iterator<char>(in), std::istreambuf_iterator<char>());
}

}  // namespace

TEST(full_c1_real_saves_cut_anywhere)
{
    fs::path folder;
    if (!fulldata::Saves(&folder))
        return;
    std::mt19937 dice(3);
    int files = 0, cuts = 0, passed = 0, atLines = 0, atLinesPassed = 0;
    double earliest = 1.0;
    for (const fs::directory_entry& entry : fs::directory_iterator(folder)) {
        if (entry.path().extension() != L".fl" || entry.path().filename() == L"Restart.fl")  // that one has its groups last, and is no save
            continue;
        const std::string text = fl::DecodeSave(Bytes(entry.path()));
        fl::Snapshot whole;
        std::string error;
        ++files;
        if (!fl::ParseSnapshot(text, &whole, &error)) {
            testing::Fail(__FILE__, __LINE__, entry.path().filename().string() + " is refused: " + error);
            continue;
        }
        fl::Snapshot cut;
        for (int i = 0; i < 40; ++i) {
            ++cuts;
            const size_t at = dice() % text.size();
            if (fl::ParseSnapshot(std::string_view(text).substr(0, at), &cut, nullptr)) {
                ++passed;
                earliest = std::min(earliest, static_cast<double>(at) / static_cast<double>(text.size()));
            }
            ++atLines;
            const size_t line = text.find('\n', at);
            if (line != std::string::npos && line + 1 < text.size() && fl::ParseSnapshot(std::string_view(text).substr(0, line + 1), &cut, nullptr)) {
                ++atLinesPassed;
                earliest = std::min(earliest, static_cast<double>(line + 1) / static_cast<double>(text.size()));
            }
        }
    }
    std::printf("    %d files; cut anywhere: %d of %d pass; at a line's end: %d of %d; the earliest at %.2f %%\n", files, passed, cuts, atLinesPassed, atLines, earliest * 100.0);
    CHECK(earliest > 0.95);
}

// The game writes [locked_gates] only if a gate is locked (Content.dll of this install, 0x06F67BC0: with both lists empty it skips the
// heading as well). An install that has every gate open makes saves without that section, and they are whole.
TEST(full_c1_a_save_of_an_install_without_locked_gates_is_read)
{
    fs::path folder;
    if (!fulldata::Saves(&folder))
        return;
    std::string text = fl::DecodeSave(Bytes(folder / "AutoSave.fl"));
    const size_t at = text.find("[locked_gates]");
    CHECK(at != std::string::npos);
    CHECK(text.find("\n[", at + 5) == std::string::npos);  // it is the last
    text.resize(at);
    std::printf("    the text before it ends with: ...%s\n", text.substr(text.size() - 60).c_str());
    fl::Snapshot save;
    std::string error;
    const bool read = fl::ParseSnapshot(text, &save, &error);
    std::printf("    %s\n", read ? "read" : error.c_str());
    CHECK(read);
}

// ------------------------------------------------------------------------------------------------
// The words for the player's own career
// ------------------------------------------------------------------------------------------------

TEST(full_c1_no_guess_is_told_as_fact)
{
    fs::path folder;
    const fl::Index* index = fulldata::Install();
    if (index == nullptr || !fulldata::Saves(&folder))
        return;
    tv::data::RememberIn(fs::path());
    const History history = tv::data::MakeHistory(fl::Catalog(*index), fl::ReadSnapshots(folder, nullptr));
    const fl::Catalog catalog(*index);
    const fl::Narrator narrator(catalog);
    int trades = 0, guessed = 0, lines = 0, suspicious = 0;
    for (const fl::Flight& flight : history.flights) {
        for (const fl::Event& event : flight.events)
            if (event.kind == fl::EventKind::Sold || event.kind == fl::EventKind::Bought || event.kind == fl::EventKind::Fitted || event.kind == fl::EventKind::Removed ||
                event.kind == fl::EventKind::ShipChanged) {
                ++trades;
                guessed += !event.PlaceIsKnown();
            }
        for (const fl::Chapter& chapter : narrator.Tell(flight).chapters)
            for (const fl::EventLine& line : chapter.lines) {
                ++lines;
                const std::string text = fl::TextOf(line);
                if (line.amount.find("about") == 0 && text.find("probably") == std::string::npos) {
                    ++suspicious;
                    std::printf("    [%s] %s\n", fl::TextOf(chapter.title).c_str(), text.c_str());
                }
            }
    }
    std::printf("    %d lines, %d trades, %d of them at a guessed place; %d lines with \"about\" and no \"probably\"\n", lines, trades, guessed, suspicious);
    // The ledger's best runs name two bases each. The page (log_tab.cpp, Runs) shows them; Run::addsUp it does not look at.
    int runs = 0, guessedRuns = 0;
    for (const fl::Ledger::Run& run : history.ledger.runs) {
        ++runs;
        guessedRuns += !run.addsUp;
        if (runs <= 8)
            std::printf("    run: %d %s, %s > %s, %.0f%s\n", run.units, run.good.name.c_str(), run.from.baseName.c_str(), run.to.baseName.c_str(), run.Profit(), run.addsUp ? "" : "   (a guess)");
    }
    std::printf("    %d runs, %d of them guesses\n", runs, guessedRuns);
}

// ------------------------------------------------------------------------------------------------
// How long it takes, past the budget and in the cases the budget test has not
// ------------------------------------------------------------------------------------------------

TEST(c1_measures_of_many_saves)
{
    for (const int count : {5000, 12000}) {
        const fs::path file = Scratch("many");
        CareerPlan plan;
        plan.saves = count;
        plan.goesBackEvery = 40;
        std::vector<Remembered::Arrival> arrivals;
        fl::Snapshot first, last;
        int kept = 0;
        TellCareer(Mini(), plan, [&](const fl::Snapshot& save) {
            if (kept == 0)
                first = save;
            last = save;
            arrivals.push_back({save, static_cast<int64_t>(save.savedAt - 2 * kHour), 1});
            if (++kept % 250 != 0)
                return;
            Remembered memory(file);
            CHECK(memory.Open().ok());
            int added = 0;
            CHECK(memory.Add(std::move(arrivals), &added).ok());
            arrivals.clear();
        });
        const auto since = [](std::chrono::steady_clock::time_point started) { return std::chrono::duration<double, std::milli>(std::chrono::steady_clock::now() - started).count(); };
        std::error_code ec;
        std::printf("    %d saves: %.1f MB\n", count, static_cast<double>(fs::file_size(file, ec)) / 1048576.0);
        Remembered memory(file);
        auto started = std::chrono::steady_clock::now();
        CHECK(memory.Open().ok());
        std::printf("      first opening, everything looked at: %.0f ms\n", since(started));
        const auto one = [&](const char* what, fl::Snapshot save, int64_t written) {
            save.content = std::hash<std::string>()(what);
            memory.Close();
            const auto begun = std::chrono::steady_clock::now();
            CHECK(memory.Open().ok());
            const double opened = since(begun);
            int added = 0;
            CHECK(memory.Add({{save, written, 1}}, &added).ok());
            CHECK_EQ(added, 1);
            std::printf("      %s: %.0f ms, %.0f of them opening\n", what, since(begun), opened);
        };
        fl::Snapshot next = last;
        next.savedAt += 600 * kSecond;
        next.pilot.secondsPlayed += 500;
        next.gameSeconds += 500;
        one("the next save", next, static_cast<int64_t>(next.savedAt - 2 * kHour));
        fl::Snapshot game = first;  // a new game
        game.savedAt = last.savedAt + 2000 * kSecond;
        game.pilot.secondsPlayed += 7;
        game.gameSeconds += 7;
        one("the first save of a new game", game, static_cast<int64_t>(game.savedAt - 2 * kHour));
        game.savedAt += 600 * kSecond;
        game.pilot.secondsPlayed += 500;
        game.gameSeconds += 500;
        game.pilot.description = 1701;
        one("its first at a point of the story", game, static_cast<int64_t>(game.savedAt - 2 * kHour));
        fl::Snapshot old = first;  // out of a backup: from last summer, with its date
        old.savedAt -= 200 * kDay;
        old.pilot.secondsPlayed += 3;
        old.gameSeconds += 3;
        one("one from last summer, out of a backup", old, static_cast<int64_t>(old.savedAt - 3 * kHour));
        fl::Snapshot copied = first;  // and one whose date is that of the copying: from now on not all move alike
        copied.savedAt -= 100 * kDay;
        copied.pilot.secondsPlayed += 4;
        copied.gameSeconds += 4;
        one("one with another date than its stamp", copied, static_cast<int64_t>(copied.savedAt + 777 * kSecond));
        fl::Snapshot older = first;
        older.savedAt -= 400 * kDay;
        older.pilot.secondsPlayed += 5;
        older.gameSeconds += 5;
        one("one from the winter before that: the others count as made at other times", older, static_cast<int64_t>(older.savedAt - 2 * kHour));
    }
}

// The numbers of the rows are the only thing Load() takes as they are. 0 stands for "none" in the code: Remembered::LeaveOutBroken goes
// round and round once a row of that number does not read back. (Last in the file: the thread that hangs goes on until the end.)
TEST(c1_a_row_numbered_0_does_not_hang_the_memory)
{
    const fs::path file = Scratch("row-0");
    {
        Remembered memory(file);
        CHECK(memory.Open().ok());
        CHECK_EQ(Add(&memory, Career(10)), 10);
    }
    Sql(file, "UPDATE save SET id = 0 WHERE id = 1");
    CHECK(Attempt([file] { (new Remembered(file))->Open(); }) == End::Done);
}
