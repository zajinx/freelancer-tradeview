// The saves the plugin remembers (src/plugin/data/remembered.h): what goes into computer.db comes out
// again, each save once, hanging together the way the saves themselves would tell it; and what is there
// after the writer was killed. Every database here is made under the build folder.
#include "testing.h"

#include <windows.h>
#include <psapi.h>

#include <algorithm>
#include <chrono>
#include <cstdio>
#include <filesystem>
#include <memory>
#include <random>

#include "fixture_install.h"
#include "fixture_saves.h"
#include "fldata/index.h"
#include "fulldata.h"
#include "made_up_career.h"
#include "plugin/data/remembered.h"
#include "plugin/data/snapshot_code.h"
#include "sqlite3.h"
#include "told.h"

namespace {

namespace fs = std::filesystem;
namespace store = tv::store;
using tv::data::LineageOf;
using tv::data::Remembered;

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

// The database file of a test, in an empty folder of its own.
fs::path Scratch(const char* name)
{
    const fs::path folder = MiniInstall() / "scratch" / "remembered" / name;
    std::error_code ec;
    fs::remove_all(folder, ec);
    fs::create_directories(folder, ec);
    CHECK(fs::is_directory(folder, ec) && fs::is_empty(folder, ec));
    return folder / "computer.db";
}

void CheckOk(const store::Result& result, int line)
{
    ++testing::g_checks;
    if (!result.ok() || !result.text.empty())
        testing::Fail(__FILE__, line, std::string(store::StatusName(result.status)) + ": " + result.text);
}
#define CHECK_OK(result) CheckOk((result), __LINE__)

std::vector<Remembered::Arrival> Arrivals(const std::vector<fl::Snapshot>& saves)
{
    std::vector<Remembered::Arrival> arrivals;
    for (const fl::Snapshot& save : saves)
        arrivals.push_back({save, static_cast<int64_t>(save.savedAt), 1000});
    return arrivals;
}

int Add(Remembered* memory, const std::vector<fl::Snapshot>& saves)
{
    int added = -1;
    CHECK_OK(memory->Add(Arrivals(saves), &added));
    return added;
}

std::string Parents(const fl::Lineage& lineage)
{
    std::string text;
    for (const int parent : lineage.parent)
        text += std::to_string(parent) + " ";
    return text;
}

std::string All(const fl::Lineage& lineage)
{
    std::string text = Parents(lineage) + "\n" + std::to_string(lineage.current) + "\n";
    for (size_t i = 0; i < lineage.career.size(); ++i)
        text += std::to_string(lineage.career[i]) + (lineage.onLine[i] != 0 ? "+" : "-") + (lineage.againstClock[i] != 0 ? "! " : " ");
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

// In the order they were made, which is how both the list and fl::ReadSnapshots have them.
std::vector<fl::Snapshot> InOrder(std::vector<fl::Snapshot> saves)
{
    std::sort(saves.begin(), saves.end(), [](const fl::Snapshot& a, const fl::Snapshot& b) {
        return std::tie(a.savedAt, a.pilot.secondsPlayed, a.file) < std::tie(b.savedAt, b.pilot.secondsPlayed, b.file);
    });
    return saves;
}

// Whether the memory holds just these saves, whole, and has them hang together as they themselves tell it.
void CheckHolds(Remembered* memory, const std::vector<fl::Snapshot>& given, int line)
{
    const std::vector<fl::Snapshot> saves = InOrder(given);
    ++testing::g_checks;
    if (memory->List().size() != saves.size()) {
        testing::Fail(__FILE__, line, std::to_string(memory->List().size()) + " saves are remembered, not " + std::to_string(saves.size()));
        return;
    }
    for (size_t i = 0; i < saves.size(); ++i) {
        fl::Snapshot back;
        CheckOk(memory->Whole(static_cast<int>(i), &back), line);
        ++testing::g_checks;
        const std::string difference = FirstDifference(Told(saves[i]), Told(back));
        if (!difference.empty()) {
            testing::Fail(__FILE__, line, "save " + std::to_string(i) + " has changed:" + difference);
            return;
        }
        ++testing::g_checks;
        if (memory->List()[i].pilot.money != saves[i].pilot.money || !memory->List()[i].map.empty())
            testing::Fail(__FILE__, line, "the list is not what the columns say");
    }
    ++testing::g_checks;
    const std::string difference = FirstDifference(All(fl::TraceLineage(saves)), All(memory->Lineage()));
    if (!difference.empty())
        testing::Fail(__FILE__, line, "they hang together otherwise:" + difference);
}
#define CHECK_HOLDS(memory, saves) CheckHolds((memory), (saves), __LINE__)

std::vector<fl::Snapshot> Evening()
{
    std::vector<fl::Snapshot> saves;
    for (const char* file : {"log-1.fl", "log-2.fl", "log-3.fl", "log-now.fl", "log-later.fl", "log-last.fl"}) {
        fl::Snapshot save;
        std::string error;
        CHECK(fl::LoadSnapshot(FixtureSaves() / file, &save, &error));
        saves.push_back(std::move(save));
    }
    return saves;
}

// A look into the file past the class: the first column of the first row; -1 if there is none.
int64_t Ask(const fs::path& file, const std::string& sql)
{
    sqlite3* db = nullptr;
    int64_t answer = -1;
    CHECK(sqlite3_open(file.string().c_str(), &db) == SQLITE_OK);
    sqlite3_stmt* statement = nullptr;
    CHECK(sqlite3_prepare_v2(db, sql.c_str(), -1, &statement, nullptr) == SQLITE_OK);
    if (sqlite3_step(statement) == SQLITE_ROW)
        answer = sqlite3_column_int64(statement, 0);
    sqlite3_finalize(statement);
    CHECK(sqlite3_close(db) == SQLITE_OK);
    return answer;
}

double Since(std::chrono::steady_clock::time_point started)
{
    return std::chrono::duration<double, std::milli>(std::chrono::steady_clock::now() - started).count();
}

}  // namespace

// ------------------------------------------------------------------------------------------------
// What goes in comes out
// ------------------------------------------------------------------------------------------------

TEST(remembered_saves_come_back_whole)
{
    const fs::path file = Scratch("whole");
    const std::vector<fl::Snapshot> evening = Evening();
    {
        Remembered memory(file);
        CHECK(!memory.IsOpen());
        CHECK_OK(memory.Open());
        CHECK(memory.IsOpen() && memory.List().empty());
        CHECK_EQ(memory.Lineage().current, -1);
        CHECK_EQ(Add(&memory, evening), 6);
        CHECK_HOLDS(&memory, evening);
        CHECK_EQ(memory.Name(), std::string("computer.db"));
    }
    Remembered memory(file);  // the next time the game is started
    CHECK_OK(memory.Open());
    CHECK_HOLDS(&memory, evening);
    CHECK_EQ(memory.LeftOut(), 0);
    memory.Close();
    CHECK(!memory.IsOpen() && memory.List().empty());
    CHECK_OK(memory.Open());
    CHECK_HOLDS(&memory, evening);
    memory.Close();
    std::error_code ec;
    CHECK(!fs::exists(file.string() + "-wal", ec));  // closed for good: one file, nothing beside it

    // Anybody can look into it and find their way about.
    CHECK_EQ(Ask(file, "PRAGMA user_version"), int64_t(1));
    CHECK_EQ(Ask(file, "SELECT count(*) FROM save WHERE pilot = 'Trent' AND title = 'First flight' AND credits = 500 AND level = 0"), int64_t(1));
}

TEST(remembered_only_once)
{
    const fs::path file = Scratch("once");
    const std::vector<fl::Snapshot> evening = Evening();
    Remembered memory(file);
    CHECK_OK(memory.Open());
    CHECK_EQ(Add(&memory, {evening[0], evening[1], evening[0]}), 2);
    CHECK_EQ(Add(&memory, {evening[1]}), 0);
    fl::Snapshot copy = evening[1];  // the player copied the file
    copy.file = "Copy of it.fl";
    CHECK_EQ(Add(&memory, {copy, evening[3]}), 1);
    CHECK_HOLDS(&memory, std::vector<fl::Snapshot>({evening[0], evening[1], evening[3]}));

    // Which files it knows without reading them.
    CHECK(memory.Knows("log-1.fl", static_cast<int64_t>(evening[0].savedAt), 1000));
    CHECK(!memory.Knows("log-1.fl", static_cast<int64_t>(evening[0].savedAt) + 1, 1000));
    CHECK(!memory.Knows("log-1.fl", static_cast<int64_t>(evening[0].savedAt), 1001));
    CHECK(!memory.Knows("Copy of it.fl", static_cast<int64_t>(evening[1].savedAt), 1000));

    // A second copy of the game with the same saves: neither had them when they looked.
    Remembered first(Scratch("once-together")), second(first.File());
    CHECK_OK(first.Open());
    CHECK_OK(second.Open());
    CHECK_EQ(Add(&first, {evening[0], evening[1]}), 2);
    CHECK_EQ(Add(&second, {evening[0], evening[1], evening[2]}), 1);
    CHECK_HOLDS(&second, std::vector<fl::Snapshot>({evening[0], evening[1], evening[2]}));
    CHECK_EQ(Add(&first, {evening[2], evening[3]}), 1);
    CHECK_HOLDS(&first, std::vector<fl::Snapshot>({evening[0], evening[1], evening[2], evening[3]}));
    first.Close();
    second.Close();
    CHECK_EQ(Ask(first.File(), "SELECT count(*) FROM save"), int64_t(4));
    CHECK_EQ(Ask(first.File(), "SELECT count(DISTINCT content) FROM save"), int64_t(4));
}

TEST(remembered_branches_and_careers_hang_together)
{
    const std::vector<fl::Snapshot> past = fl::ReadSnapshots(FixtureSaves() / "past", nullptr);
    Remembered memory(Scratch("past"));
    CHECK_OK(memory.Open());
    CHECK_EQ(Add(&memory, past), 10);
    CHECK_HOLDS(&memory, past);
    CHECK_EQ(memory.Lineage().careers.size(), size_t(2));

    // In whatever order they turn up: an old save copied back into the folder finds its place, and those
    // made after it theirs.
    std::vector<fl::Snapshot> mixed = past;
    std::mt19937 dice(7);
    for (int round = 0; round < 12; ++round) {
        std::shuffle(mixed.begin(), mixed.end(), dice);
        Remembered other(Scratch("past-mixed"));
        CHECK_OK(other.Open());
        for (size_t i = 0; i < mixed.size(); ++i) {
            CHECK_EQ(Add(&other, {mixed[i]}), 1);
            CHECK_HOLDS(&other, std::vector<fl::Snapshot>(mixed.begin(), mixed.begin() + static_cast<std::ptrdiff_t>(i) + 1));
        }
        other.Close();
        CHECK_OK(other.Open());
        CHECK_HOLDS(&other, past);
    }
}

TEST(remembered_years_of_flying_hang_together)
{
    for (unsigned seed = 1; seed <= 3; ++seed) {
        CareerPlan plan;
        plan.saves = 240;
        plan.seed = seed;
        plan.goesBackEvery = seed == 1 ? 0 : 9;
        plan.newGameEvery = seed == 3 ? 14 : 0;
        const std::vector<fl::Snapshot> saves = MakeUpCareer(Mini(), plan);
        const fl::Lineage traced = fl::TraceLineage(saves);
        size_t branches = 0;
        for (const fl::Lineage::Career& career : traced.careers)
            branches += career.branches.size();
        CHECK(seed == 1 ? branches == 0 : branches > 5);
        CHECK_EQ(traced.careers.size(), size_t(seed == 3 ? 2 : 1));
        Remembered memory(Scratch("years"));
        CHECK_OK(memory.Open());
        // As they come while playing, and a handful late.
        std::vector<fl::Snapshot> first, late;
        for (size_t i = 0; i < saves.size(); ++i)
            (i % 17 == 5 ? late : first).push_back(saves[i]);
        CHECK_EQ(Add(&memory, first), static_cast<int>(first.size()));
        CHECK_HOLDS(&memory, first);
        for (const fl::Snapshot& one : late)
            CHECK_EQ(Add(&memory, {one}), 1);
        CHECK_HOLDS(&memory, saves);
        memory.Close();
        CHECK_OK(memory.Open());
        CHECK_HOLDS(&memory, saves);
    }
}

TEST(remembered_lineage_of_parents)
{
    const auto same = [](const std::vector<fl::Snapshot>& saves) {
        const fl::Lineage traced = fl::TraceLineage(saves);
        return FirstDifference(All(traced), All(LineageOf(traced.parent)));
    };
    CHECK_EQ(same({}), std::string());
    CHECK_EQ(same(Evening()), std::string());
    CHECK_EQ(same(fl::ReadSnapshots(FixtureSaves() / "past", nullptr)), std::string());
}

// ------------------------------------------------------------------------------------------------
// Damage that SQLite does not see
// ------------------------------------------------------------------------------------------------

TEST(remembered_save_that_does_not_read_back_is_left_out)
{
    const fs::path file = Scratch("broken");
    CareerPlan plan;
    plan.saves = 80;
    plan.goesBackEvery = 0;
    const std::vector<fl::Snapshot> saves = MakeUpCareer(Mini(), plan);
    {
        Remembered memory(file);
        CHECK_OK(memory.Open());
        CHECK_EQ(Add(&memory, saves), 80);
    }
    // One byte of the tenth from the end is another one. Those that are kept as the difference to it go with it.
    Ask(file, "UPDATE save_bytes SET bytes = CAST(substr(bytes, 1, length(bytes) - 3) || x'FF' || substr(bytes, -2) AS BLOB) WHERE save = 71");
    Remembered memory(file);
    const store::Result opened = memory.Open();
    CHECK(opened.ok());
    CHECK(opened.text.find("cannot be read") != std::string::npos);
    const int left = memory.LeftOut();
    CHECK(left >= 1 && left <= 10);
    std::vector<fl::Snapshot> rest(saves.begin(), saves.begin() + 70);
    rest.insert(rest.end(), saves.end() - (10 - left), saves.end());
    CHECK_HOLDS(&memory, rest);
    memory.Close();
    CHECK_OK(memory.Open());  // said once
    CHECK_HOLDS(&memory, rest);

    // The file of the save is still in the folder: it is read again and mended with that.
    CHECK_EQ(Add(&memory, {saves[70]}), 1);
    CHECK_EQ(memory.LeftOut(), 0);
    CHECK_HOLDS(&memory, saves);
    memory.Close();
    Remembered again(file);
    CHECK_OK(again.Open());
    CHECK_HOLDS(&again, saves);
    CHECK_EQ(Ask(file, "SELECT count(*) FROM save"), int64_t(80));
}

// What the file says of the order and of who follows whom has no checksum, and is not believed. (r1-opus O1, r1-fable S1.)
TEST(remembered_parents_that_cannot_be_are_found_anew)
{
    CareerPlan plan;
    plan.saves = 60;
    plan.goesBackEvery = 9;
    std::vector<fl::Snapshot> saves = MakeUpCareer(Mini(), plan);
    saves[59].pilot.description = saves[20].pilot.description = 1999;  // points of the story: for these the whole line is gone back along
    const struct {
        const char* sql;
        int wrong;  // how many of the parents cannot be
    } damages[] = {
        {"UPDATE save SET parent = id WHERE id = 1", 1},
        {"UPDATE save SET parent = (SELECT max(id) FROM save) WHERE id = 1", 1},
        {"UPDATE save SET parent = 31 WHERE id = 30; UPDATE save SET parent = 30 WHERE id = 31", 1},
        {"UPDATE save SET parent = 123456789 WHERE id IN (5, 50)", 2},
        {"UPDATE save SET parent = -9223372036854775808 WHERE id = 7", 1},
        {"UPDATE save SET parent = 61 - id", 0},  // every one of them; about half are wrong for sure
        {"UPDATE save SET parent = id", 60},
    };
    for (const auto& damage : damages) {
        const fs::path file = Scratch("parents");
        {
            Remembered memory(file);
            CHECK_OK(memory.Open());
            CHECK_EQ(Add(&memory, saves), 60);
        }
        Ask(file, "SELECT 1");
        sqlite3* db = nullptr;
        CHECK(sqlite3_open(file.string().c_str(), &db) == SQLITE_OK);
        CHECK(sqlite3_exec(db, damage.sql, nullptr, nullptr, nullptr) == SQLITE_OK);
        CHECK(sqlite3_close(db) == SQLITE_OK);
        Remembered memory(file);
        const store::Result opened = memory.Open();
        CHECK(opened.ok());
        CHECK_EQ(memory.LeftOut(), 0);
        CHECK(opened.text.find(" of the remembered saves followed one they cannot follow, and were given their place anew") != std::string::npos);
        if (damage.wrong > 0) {
            CHECK_EQ(opened.text.find("computer.db: " + std::to_string(damage.wrong) + " of"), size_t(0));
            CHECK_HOLDS(&memory, saves);
        }
        memory.Lineage();
        // The next time anything is taken in, the file is put right as well.
        CHECK_EQ(Add(&memory, {}), 0);
        memory.Close();
        CHECK_OK(memory.Open());
        if (damage.wrong > 0)
            CHECK_HOLDS(&memory, saves);
    }
}

TEST(remembered_order_is_that_of_the_code_whatever_the_file_has)
{
    CareerPlan plan;
    plan.saves = 40;
    const std::vector<fl::Snapshot> saves = MakeUpCareer(Mini(), plan);
    // A stamp with its highest bit set is the last of all by the code, and the first by SQL.
    for (const char* damage : {"UPDATE save SET saved_at = -1 WHERE id = 12", "UPDATE save SET saved_at = -9223372036854775808 WHERE id = 40",
                               "UPDATE save SET saved_at = -id", "UPDATE save SET saved_at = 0", "UPDATE save SET saved_at = 9223372036854775807",
                               "UPDATE save SET seconds = -seconds", "UPDATE save SET seconds = 1e300 WHERE id = 3", "UPDATE save SET seconds = 'x' WHERE id = 9",
                               "UPDATE save SET seen = 9223372036854775807 WHERE id = 3", "UPDATE save SET seen = -9223372036854775808, marks = -9223372036854775808",
                               "UPDATE save SET story = -2147483648 WHERE id = 8", "UPDATE save SET written = 9223372036854775807, taken = -9223372036854775808",
                               "UPDATE save SET written = -9223372036854775808, taken = 9223372036854775807"}) {
        const fs::path file = Scratch("order");
        {
            Remembered memory(file);
            CHECK_OK(memory.Open());
            CHECK_EQ(Add(&memory, std::vector<fl::Snapshot>(saves.begin(), saves.end() - 1)), 39);
        }
        Ask(file, damage);
        for (int start = 0; start < 2; ++start) {
            Remembered memory(file);
            CHECK(memory.Open().ok());
            CHECK_EQ(memory.LeftOut(), 0);
            const std::vector<fl::Snapshot>& list = memory.List();
            for (size_t i = 1; i < list.size(); ++i)
                CHECK(std::tie(list[i - 1].savedAt, list[i - 1].pilot.secondsPlayed, list[i - 1].file) <= std::tie(list[i].savedAt, list[i].pilot.secondsPlayed, list[i].file));
            size_t placed = 0;
            for (const fl::Lineage::Career& career : memory.Lineage().careers) {
                placed += career.line.size();
                for (const fl::Lineage::Branch& branch : career.branches)
                    placed += branch.snapshots.size();
            }
            CHECK_EQ(placed, list.size());  // every save in one place, and only one
            CHECK_EQ(Add(&memory, {saves.back()}), start == 0 ? 1 : 0);
        }
    }
}

// The way along `base` has an end whatever the file says, and what goes with a damaged save is little.
TEST(remembered_base_that_cannot_be_costs_only_what_hangs_on_it)
{
    CareerPlan plan;
    plan.saves = 60;
    plan.goesBackEvery = 0;
    const std::vector<fl::Snapshot> saves = MakeUpCareer(Mini(), plan);
    for (const char* damage : {"UPDATE save SET base = id WHERE id = 20", "UPDATE save SET base = 24 WHERE id = 17", "UPDATE save SET base = 777 WHERE id = 20",
                               "UPDATE save SET base = 3 WHERE id = 20", "UPDATE save SET base = NULL WHERE id = 20", "DELETE FROM save_bytes WHERE save = 20"}) {
        const fs::path file = Scratch("base");
        {
            Remembered memory(file);
            CHECK_OK(memory.Open());
            CHECK_EQ(Add(&memory, saves), 60);
        }
        CHECK_EQ(Ask(file, "SELECT count(*) FROM save WHERE base IS NULL"), int64_t(8));  // the first, the ninth, ...
        Ask(file, damage);
        Remembered memory(file);
        const store::Result opened = memory.Open();
        CHECK(opened.ok() && opened.text.find("of the remembered saves cannot be read back and are left out") != std::string::npos);
        CHECK(memory.LeftOut() >= 1 && memory.LeftOut() <= 8);
        std::vector<fl::Snapshot> rest;
        for (const fl::Snapshot& save : saves)
            if (std::any_of(memory.List().begin(), memory.List().end(), [&save](const fl::Snapshot& listed) { return listed.content == save.content; }))
                rest.push_back(save);
        CHECK_EQ(rest.size(), size_t(60 - memory.LeftOut()));
        CHECK_HOLDS(&memory, rest);
        CHECK(Add(&memory, saves) >= 1);  // the files are there still
        CHECK_EQ(memory.LeftOut(), 0);
        CHECK_HOLDS(&memory, saves);
    }
}

// A row that is gone altogether, or one with the number that stands for "none" here. What is lost with it is left out, and once
// the files of the saves are there again all is as if nothing had been, at the next start too. (c1-opus M2 and M3.)
TEST(remembered_rows_that_are_gone_or_numbered_0_do_not_cost_the_memory)
{
    CareerPlan plan;
    plan.saves = 40;
    plan.goesBackEvery = 7;
    const std::vector<fl::Snapshot> saves = MakeUpCareer(Mini(), plan);
    int number = 0;
    for (const char* damage : {"DELETE FROM save WHERE id = 20", "DELETE FROM save WHERE id = 1", "DELETE FROM save WHERE id IN (9, 10, 11, 30)", "DELETE FROM save",
                               "DELETE FROM save WHERE id = 20; DELETE FROM save_bytes WHERE save = 20", "UPDATE save SET id = 0 WHERE id = 1",
                               "UPDATE save SET id = 0 WHERE id = 20", "UPDATE save SET id = 0 WHERE id = 1; UPDATE save_bytes SET save = 0 WHERE save = 1",
                               "UPDATE save SET id = 0 WHERE id = 20; UPDATE save_bytes SET save = 0 WHERE save = 20",
                               "UPDATE save SET id = 0 WHERE id = 20; UPDATE save_bytes SET save = 0 WHERE save = 20; UPDATE save SET parent = 0 WHERE parent = 20; "
                               "UPDATE save SET base = 0 WHERE base = 20",
                               "UPDATE save SET id = 9223372036854775807 WHERE id = 40; UPDATE save_bytes SET save = 9223372036854775807 WHERE save = 40"}) {
        std::printf("    %s\n", damage);
        std::fflush(stdout);  // should one of them never end
        const fs::path file = Scratch(("rows-" + std::to_string(++number)).c_str());  // one each: a thread that never ends keeps its file
        {
            Remembered memory(file);
            CHECK_OK(memory.Open());
            CHECK_EQ(Add(&memory, saves), 40);
        }
        sqlite3* db = nullptr;
        CHECK(sqlite3_open(file.string().c_str(), &db) == SQLITE_OK);
        CHECK(sqlite3_exec(db, damage, nullptr, nullptr, nullptr) == SQLITE_OK);
        CHECK(sqlite3_close(db) == SQLITE_OK);
        // First with a thread of its own, which is put to sleep if it never ends: else the tests after this one never came.
        const HANDLE thread = CreateThread(nullptr, 0, [](void* of) -> DWORD {
            const std::unique_ptr<const fs::path> path(static_cast<const fs::path*>(of));
            Remembered(*path).Open();
            return 0;
        }, new fs::path(file), 0, nullptr);
        CHECK(thread != nullptr);
        const bool ends = WaitForSingleObject(thread, 20000) == WAIT_OBJECT_0;
        CHECK(ends);
        if (!ends)
            SuspendThread(thread);
        CloseHandle(thread);
        if (!ends)
            continue;
        {
            Remembered memory(file);
            CHECK(memory.Open().ok());
            std::vector<fl::Snapshot> rest;
            for (const fl::Snapshot& save : saves)
                if (std::any_of(memory.List().begin(), memory.List().end(), [&save](const fl::Snapshot& listed) { return listed.content == save.content; }))
                    rest.push_back(save);
            CHECK_HOLDS(&memory, rest);
            int added = 0;
            CHECK_OK(memory.Add(Arrivals(saves), &added));
            CHECK_HOLDS(&memory, saves);
            CHECK_EQ(memory.LeftOut(), 0);
        }
        Remembered memory(file);
        CHECK_OK(memory.Open());
        CHECK_HOLDS(&memory, saves);
        CHECK_EQ(memory.LeftOut(), 0);
    }
}

// Bytes that are what was written, by their checksum, and that this version cannot make a save of. (r1-fable M2.)
TEST(remembered_save_that_does_not_unpack_is_left_out_as_well)
{
    const fs::path file = Scratch("unpack");
    CareerPlan plan;
    plan.saves = 30;
    plan.goesBackEvery = 0;
    const std::vector<fl::Snapshot> saves = MakeUpCareer(Mini(), plan);
    {
        Remembered memory(file);
        CHECK_OK(memory.Open());
        CHECK_EQ(Add(&memory, saves), 30);
    }
    // The last save, and the one the file has first, as a later version might pack them.
    sqlite3* db = nullptr;
    CHECK(sqlite3_open(file.string().c_str(), &db) == SQLITE_OK);
    for (const int id : {30}) {
        std::string bytes = tv::data::Pack(saves[static_cast<size_t>(id - 1)]);
        bytes[0] = 9;
        const uint32_t sum = tv::data::Checksum(bytes);
        const std::string stored = std::string(reinterpret_cast<const char*>(&sum), sizeof(sum)) + tv::data::Difference(std::string_view(), bytes);
        sqlite3_stmt* change = nullptr;
        CHECK(sqlite3_prepare_v2(db, "UPDATE save_bytes SET bytes = ? WHERE save = ?", -1, &change, nullptr) == SQLITE_OK);
        sqlite3_bind_blob(change, 1, stored.data(), static_cast<int>(stored.size()), SQLITE_TRANSIENT);
        sqlite3_bind_int(change, 2, id);
        CHECK(sqlite3_step(change) == SQLITE_DONE);
        sqlite3_finalize(change);
        CHECK(sqlite3_exec(db, ("UPDATE save SET base = NULL WHERE id = " + std::to_string(id)).c_str(), nullptr, nullptr, nullptr) == SQLITE_OK);
    }
    CHECK(sqlite3_close(db) == SQLITE_OK);
    Remembered memory(file);
    CHECK_OK(memory.Open());  // the first look goes by the checksums: unpacking everything at every start takes too long
    CHECK_EQ(memory.List().size(), size_t(30));
    fl::Snapshot back;
    const store::Result read = memory.Whole(29, &back);
    CHECK(read.status == store::Status::Damaged);
    memory.CheckAgain();
    const store::Result again = memory.Open();
    CHECK(again.ok() && again.text.find("1 of the remembered saves cannot be read back") != std::string::npos);
    CHECK_EQ(memory.LeftOut(), 1);
    CHECK_HOLDS(&memory, std::vector<fl::Snapshot>(saves.begin(), saves.end() - 1));
    CHECK_EQ(Add(&memory, {saves.back()}), 1);
    CHECK_HOLDS(&memory, saves);
}

// ------------------------------------------------------------------------------------------------
// The clock, and what the memory knows better
// ------------------------------------------------------------------------------------------------

namespace {

constexpr uint64_t kSecond = 10000000, kHour = 3600 * kSecond;

// What fl::FindParent makes of all of them at once, with what the memory knows of who was made when.
std::string FoundAnew(const std::vector<Remembered::Arrival>& taken)
{
    struct Known {
        const Remembered::Arrival* arrival;
        fl::Milestone stone;
    };
    std::vector<Known> all;
    for (size_t i = 0; i < taken.size(); ++i) {
        Known one{&taken[i], fl::MilestoneOf(taken[i].save)};
        one.stone.written = static_cast<uint64_t>(taken[i].written);
        one.stone.order = static_cast<int64_t>(i) + 1;
        one.stone.witnessed = fl::IsTheGamesOwn(taken[i].save.savedAt, one.stone.written) && taken[i].taken - taken[i].written < static_cast<int64_t>(600 * kSecond);
        all.push_back(one);
    }
    std::sort(all.begin(), all.end(), [](const Known& a, const Known& b) {
        const auto key = [](const Known& one) { return std::tie(one.arrival->save.savedAt, one.arrival->save.pilot.secondsPlayed, one.arrival->save.file, one.stone.order); };
        return key(a) < key(b);
    });
    std::vector<fl::Milestone> stones;
    std::vector<int> order, parents(all.size(), -1);
    for (size_t i = 0; i < all.size(); ++i) {
        stones.push_back(all[i].stone);
        order.push_back(static_cast<int>(i));
    }
    fl::Clock().SetAll(&stones);
    std::sort(order.begin(), order.end(), [&stones](int a, int b) { return fl::PlayedBefore(stones, a, b); });
    for (const int i : order)
        parents[static_cast<size_t>(i)] = fl::FindParent(
            stones, i, [&parents](int of) { return parents[static_cast<size_t>(of)]; },
            [&](int of) { return fl::CanFollow(all[static_cast<size_t>(of)].arrival->save, all[static_cast<size_t>(i)].arrival->save); });
    fl::Lineage lineage = fl::LineageOf(parents, fl::OrderMade(stones));
    lineage.againstClock = fl::AgainstTheClock(stones, lineage.parent);
    return All(lineage);
}

}  // namespace

// While the plugin is there, the order it takes saves in is the order they were made in, however the clock is set.
TEST(remembered_order_beats_the_clock)
{
    CareerPlan plan;
    plan.saves = 40;
    plan.goesBackEvery = 7;
    const std::vector<fl::Snapshot> saves = MakeUpCareer(Mini(), plan);
    std::string asFlown;
    {
        Remembered memory(Scratch("live"));
        CHECK_OK(memory.Open());
        CHECK_EQ(Add(&memory, saves), 40);
        std::string parents;
        for (const int parent : memory.Lineage().parent)  // the list is in the order they were made
            parents += (parent >= 0 ? std::to_string(memory.List()[static_cast<size_t>(parent)].content) : "-") + " ";
        asFlown = parents;
        CHECK(memory.Lineage().careers[0].branches.size() > 1);
    }
    std::mt19937 dice(23);
    for (int round = 0; round < 8; ++round) {
        Remembered memory(Scratch("live"));
        CHECK_OK(memory.Open());
        int64_t wrong = 0;
        for (size_t i = 0; i < saves.size(); ++i) {
            if (dice() % 6 == 0)  // somebody sets it, by up to a year either way
                wrong = (static_cast<int64_t>(dice() % 730) - 365) * 24 * static_cast<int64_t>(kHour);
            Remembered::Arrival arrival;
            arrival.save = saves[i];
            arrival.save.savedAt += static_cast<uint64_t>(wrong);
            arrival.written = static_cast<int64_t>(arrival.save.savedAt - 2 * kHour);
            arrival.taken = arrival.written + static_cast<int64_t>(3 * kSecond);
            arrival.size = 1000;
            int added = 0;
            CHECK_OK(memory.Add({arrival}, &added));
            CHECK_EQ(added, 1);
            CHECK_EQ(memory.List()[static_cast<size_t>(memory.Lineage().careers[static_cast<size_t>(memory.Lineage().current)].line.back())].content, saves[i].content);
            if (dice() % 5 == 0) {
                memory.Close();
                CHECK_OK(memory.Open());
            }
        }
        std::string parents;
        for (const fl::Snapshot& save : saves)
            for (size_t i = 0; i < memory.List().size(); ++i)
                if (memory.List()[i].content == save.content) {
                    const int parent = memory.Lineage().parent[i];
                    parents += (parent >= 0 ? std::to_string(memory.List()[static_cast<size_t>(parent)].content) : "-") + " ";
                }
        CHECK_EQ(FirstDifference(asFlown, parents), std::string());
    }
}

// Whatever the clock did and in whatever order they come, some of them while the plugin was there: what was found bit
// by bit is what is found with all of them at hand.
TEST(remembered_bit_by_bit_is_as_all_at_once)
{
    std::mt19937 dice(31);
    int contradicted = 0;
    for (int round = 0; round < 80; ++round) {
        CareerPlan plan;
        plan.saves = 45;
        plan.seed = static_cast<unsigned>(round + 1);
        plan.goesBackEvery = round % 3 == 0 ? 0 : 6;
        plan.newGameEvery = round % 4 == 0 ? 9 : 0;
        std::vector<fl::Snapshot> saves = MakeUpCareer(Mini(), plan);
        const bool there = round % 2 == 1;
        std::vector<Remembered::Arrival> arrivals;
        int64_t wrong = 0;
        for (fl::Snapshot& save : saves) {
            if (dice() % 12 == 0) {
                const int64_t steps[] = {0, 1, -1, 3, -3, 24, -24, 24 * 365, -24 * 365, 24 * 20000};
                wrong = steps[dice() % 10] * static_cast<int64_t>(kHour) + static_cast<int64_t>((dice() % 1000) * kSecond);
            }
            if (dice() % 9 == 0)
                save.pilot.description = 1700 + dice() % 6;
            if (dice() % 9 == 0)
                save.map.clear();
            save.savedAt += static_cast<uint64_t>(wrong);
            const bool own = dice() % 4 != 0;
            save.written = save.savedAt - 2 * kHour - (own ? 0 : (dice() % 100000) * kSecond);
            Remembered::Arrival arrival{save, static_cast<int64_t>(save.written), 1000};
            arrival.taken = arrival.written + static_cast<int64_t>((there && dice() % 3 != 0 ? 3 : 5000) * kSecond);
            arrivals.push_back(std::move(arrival));
        }
        if (!there)
            std::shuffle(arrivals.begin(), arrivals.end(), dice);
        Remembered memory(Scratch("bits"));
        CHECK_OK(memory.Open());
        std::vector<Remembered::Arrival> taken;
        while (taken.size() < arrivals.size()) {  // some at a time, which it takes one after the other, by their stamps
            const auto from = arrivals.begin() + static_cast<std::ptrdiff_t>(taken.size());
            std::vector<Remembered::Arrival> some(from, from + std::min<std::ptrdiff_t>(1 + dice() % 6, arrivals.end() - from));
            std::stable_sort(some.begin(), some.end(), [](const Remembered::Arrival& a, const Remembered::Arrival& b) {
                return std::tie(a.save.savedAt, a.save.pilot.secondsPlayed, a.save.file) < std::tie(b.save.savedAt, b.save.pilot.secondsPlayed, b.save.file);
            });
            taken.insert(taken.end(), some.begin(), some.end());
            int added = 0;
            CHECK_OK(memory.Add(some, &added));
            CHECK_EQ(added, static_cast<int>(some.size()));
            const std::string difference = FirstDifference(FoundAnew(taken), All(memory.Lineage()));
            CHECK_EQ(difference, std::string());
            if (!difference.empty())
                break;
        }
        if (!there)  // and the library, which has nothing but the saves, says the same
            CHECK_EQ(FirstDifference(All(fl::TraceLineage(InOrder(saves))), All(memory.Lineage())), std::string());
        const fl::Lineage lineage = memory.Lineage();
        for (size_t i = 0; i < lineage.parent.size(); ++i)
            contradicted += lineage.parent[i] > static_cast<int>(i);
        memory.Close();
        CHECK_OK(memory.Open());
        CHECK_EQ(FirstDifference(All(lineage), All(memory.Lineage())), std::string());
    }
    std::printf("    %d of the saves follow one with a later stamp\n", contradicted);
    CHECK(contradicted > 20);  // else this has shown nothing
}

// Of a file that was copied there is only the stamp to go by, which is local time: where the player was then is told by the save nearest
// to it whose file's own date is known. One taken in later is nearer, and from a place an hour further west: so the
// copy was made an hour later than was thought, and follows another save now. So it has to be too if a damaged save comes back with
// the one that says so. (c1-opus M4.)
TEST(remembered_a_clock_that_moves_while_a_damaged_save_comes_back)
{
    const uint64_t day = 134110944000000000ull;
    int number = 0;
    const auto made = [&](const char* pilot, double hour, double played, uint32_t seen, uint64_t apart) {
        fl::Snapshot save;
        save.file = "s" + std::to_string(++number) + ".fl";
        save.content = 7000u + static_cast<uint64_t>(number);
        save.savedAt = day + static_cast<uint64_t>(hour * static_cast<double>(kHour));
        save.written = save.savedAt - apart;
        save.pilot.name = pilot;
        save.pilot.secondsPlayed = played;
        save.pilot.missionNum = 1;
        for (uint32_t system = 1; system <= seen; ++system)
            save.visited.systems.insert(system);
        return save;
    };
    const uint64_t home = 3 * kHour, away = 2 * kHour, copied = 3 * kHour + 7 * 60 * kSecond;  // that one's date is of when it was copied
    const fl::Snapshot first = made("Trent", 10.0, 1000, 1, home), flown = made("Trent", 12.5, 1600, 3, home), copy = made("Trent", 12.0, 2200, 4, copied);
    const fl::Snapshot other = made("Juni", 11.0, 9000, 9, home), nearer = made("King", 12.1, 100, 1, away);
    const auto arrivals = [](const std::vector<fl::Snapshot>& saves) {
        std::vector<Remembered::Arrival> all;
        for (const fl::Snapshot& save : saves)
            all.push_back({save, static_cast<int64_t>(save.written), 1000});
        return all;
    };
    const auto parentOf = [](const Remembered& memory, const fl::Snapshot& save) {
        const fl::Lineage lineage = memory.Lineage();
        for (size_t i = 0; i < memory.List().size(); ++i)
            if (memory.List()[i].content == save.content)
                return lineage.parent[i] >= 0 ? memory.List()[static_cast<size_t>(lineage.parent[i])].file : std::string("-");
        return std::string("not there");
    };
    for (const bool damaged : {false, true}) {
        const fs::path file = Scratch("clock-and-damage");
        int added = 0;
        {
            Remembered memory(file);
            CHECK_OK(memory.Open());
            CHECK_OK(memory.Add(arrivals({first, flown, copy, other}), &added));
            CHECK_EQ(parentOf(memory, copy), first.file);
        }
        if (damaged)
            Ask(file, "DELETE FROM save_bytes WHERE save = (SELECT id FROM save WHERE pilot = 'Juni')");
        Remembered memory(file);
        CHECK(memory.Open().ok());
        CHECK_EQ(memory.LeftOut(), damaged ? 1 : 0);
        CHECK_OK(memory.Add(arrivals({nearer, other}), &added));
        CHECK_EQ(added, damaged ? 2 : 1);
        CHECK_EQ(parentOf(memory, copy), flown.file);
        CHECK_HOLDS(&memory, std::vector<fl::Snapshot>({first, flown, copy, other, nearer}));
    }
}

// Rows with numbers that are far too great, the greatest there can be among them: once SQLite has one of that it gives out others at
// random, and the numbers are what says in which order the saves were taken in. They come after the others, in their order.
TEST(remembered_rows_with_numbers_far_too_great_get_others)
{
    CareerPlan plan;
    plan.saves = 12;
    plan.seed = 9;
    const std::vector<fl::Snapshot> saves = MakeUpCareer(Mini(), plan);
    const fs::path file = Scratch("far-numbers");
    const auto take = [](Remembered* memory, const fl::Snapshot& save) {
        int added = 0;
        CHECK_OK(memory->Add({{save, static_cast<int64_t>(save.written), 1000}}, &added));
        CHECK_EQ(added, 1);
    };
    {
        Remembered memory(file);
        CHECK_OK(memory.Open());
        for (size_t i = 0; i < 9; ++i)
            take(&memory, saves[i]);
    }
    for (const char* change : {"UPDATE save SET id = 9007199254740999 WHERE id = 7", "UPDATE save_bytes SET save = 9007199254740999 WHERE save = 7",
                               "UPDATE save SET parent = 9007199254740999 WHERE parent = 7", "UPDATE save SET base = 9007199254740999 WHERE base = 7",
                               "UPDATE save SET id = 9223372036854775807 WHERE id = 9", "UPDATE save_bytes SET save = 9223372036854775807 WHERE save = 9",
                               "UPDATE save SET parent = 9223372036854775807 WHERE parent = 9", "UPDATE save SET base = 9223372036854775807 WHERE base = 9"})
        Ask(file, change);
    Remembered memory(file);
    CHECK_OK(memory.Open());
    CHECK_EQ(memory.LeftOut(), 0);
    CHECK_EQ(memory.List().size(), size_t(9));
    CHECK_EQ(Ask(file, "SELECT count(*) FROM save WHERE id IN (1, 2, 3, 4, 5, 6, 8, 9, 10)"), int64_t(9));
    CHECK_EQ(Ask(file, "SELECT count(*) FROM save WHERE parent NOT IN (SELECT id FROM save) OR base NOT IN (SELECT id FROM save)"), int64_t(0));
    for (size_t i = 9; i < saves.size(); ++i)
        take(&memory, saves[i]);
    CHECK_HOLDS(&memory, saves);
    memory.Close();
    CHECK_OK(memory.Open());
    CHECK_HOLDS(&memory, saves);
    CHECK_EQ(Ask(file, "SELECT max(id) FROM save"), int64_t(13));
}

// Below zero there is no number SQLite gives out, and after a greatest number of -1 it gives the next save 0, which stands for "none". (c3y-fable M6.)
TEST(remembered_rows_numbered_below_zero_get_numbers_again)
{
    CareerPlan plan;
    plan.saves = 14;
    plan.seed = 21;
    plan.goesBackEvery = 5;
    const std::vector<fl::Snapshot> saves = MakeUpCareer(Mini(), plan);
    const auto moved = [](const std::string& number, const std::string& where) {  // what `where` says of n, in every column that names a row
        std::string sql = "PRAGMA foreign_keys = OFF; ";
        const auto change = [&](const char* table, const char* column) {
            const auto with = [column](std::string text) {
                for (size_t at; (at = text.find('n')) != std::string::npos;)
                    text.replace(at, 1, "@");
                for (size_t at; (at = text.find('@')) != std::string::npos;)
                    text.replace(at, 1, column);
                return text;
            };
            sql += std::string("UPDATE ") + table + " SET " + column + " = " + with(number) + " WHERE " + with(where) + "; ";
        };
        change("save", "id"), change("save", "parent"), change("save", "base"), change("save_bytes", "save");
        return sql;
    };
    struct Kind {
        std::string sql;
        const char* numbers;  // the ones they have afterwards
    };
    const Kind kinds[] = {
        {moved("-n", "n > 0"), "1 2 3 4 5 6 7 8 9"},                                    // all of them
        {moved("-n", "n = 5"), "1 2 3 4 5 6 7 8 9"},                                    // one
        {moved("-1", "n = 9"), "1 2 3 4 5 6 7 8 9"},                                    // the one the next number goes by
        {moved("n - 10", "n > 0"), "1 2 3 4 5 6 7 8 9"},                                // -9 to -1: the next would get 0
        {moved("-9223372036854775807 - 1", "n = 4"), "1 2 3 4 5 6 7 8 9"},              // the least there is
        {moved("-9223372036854775807 + n", "n > 6"), "1 2 3 4 5 6 7 8 9"},
        {moved("n * 1000000000000000000", "n > 5 AND n < 10") + moved("-n", "n = 2") + moved("0", "n = 4"), "1 2 3 4 5 6 7 8 9"},  // of every kind at once
    };
    int number = 0;
    for (const Kind& kind : kinds) {
        const fs::path file = Scratch(("below-zero-" + std::to_string(++number)).c_str());
        {
            Remembered memory(file);
            CHECK_OK(memory.Open());
            for (size_t i = 0; i < 9; ++i)
                CHECK_EQ(Add(&memory, {saves[i]}), 1);
        }
        sqlite3* db = nullptr;
        CHECK(sqlite3_open(file.string().c_str(), &db) == SQLITE_OK);
        char* error = nullptr;
        CHECK_EQ(sqlite3_exec(db, kind.sql.c_str(), nullptr, nullptr, &error), SQLITE_OK);
        if (error != nullptr)
            std::printf("    %d: %s\n", number, error);
        CHECK(sqlite3_close(db) == SQLITE_OK);

        Remembered memory(file);
        CHECK_OK(memory.Open());
        CHECK_EQ(memory.LeftOut(), 0);
        CHECK_EQ(memory.List().size(), size_t(9));
        std::string numbers;
        for (int id = 1; id < 30; ++id)
            if (Ask(file, ("SELECT count(*) FROM save WHERE id = " + std::to_string(id)).c_str()) != 0)
                numbers += (numbers.empty() ? "" : " ") + std::to_string(id);
        CHECK_EQ(numbers, std::string(kind.numbers));
        for (size_t i = 9; i < saves.size(); ++i)
            CHECK_EQ(Add(&memory, {saves[i]}), 1);
        CHECK_HOLDS(&memory, saves);
        memory.Close();
        CHECK_OK(memory.Open());
        CHECK_HOLDS(&memory, saves);
        CHECK_EQ(Ask(file, "SELECT count(*) FROM save WHERE id <= 0"), int64_t(0));
        CHECK_EQ(Ask(file, "SELECT count(*) FROM save_bytes"), int64_t(14));
    }
}

// Two saves of one flight, in summer, half an hour apart: the file of the first is a copy with a date of its own, so there is
// only its stamp to go by; the second is as the game wrote it. The oldest of all is from winter. By either clock
// the first was made first. (c1-fable M7, second item.)
TEST(remembered_a_copied_file_and_one_of_the_games_own_across_summer_time)
{
    const uint64_t summerDay = 134110944000000000ull, winterDay = summerDay - 200 * 24 * kHour;
    int number = 0;
    const auto made = [&](uint64_t at, double played, uint32_t seen, uint64_t apart) {
        fl::Snapshot save;
        save.file = "t" + std::to_string(++number) + ".fl";
        save.content = 7100u + static_cast<uint64_t>(number);
        save.savedAt = at;
        save.written = at - apart;
        save.pilot.name = "Trent";
        save.pilot.secondsPlayed = played;
        save.pilot.missionNum = 1;
        for (uint32_t system = 1; system <= seen; ++system)
            save.visited.systems.insert(system);
        return save;
    };
    const uint64_t copied = 77 * 24 * kHour + 7 * 60 * kSecond;
    const std::vector<fl::Snapshot> saves = {made(winterDay, 100, 1, 2 * kHour), made(summerDay + 10 * kHour, 1000, 2, 3 * kHour),
                                             made(summerDay + 12 * kHour, 1600, 3, copied), made(summerDay + 12 * kHour + 30 * 60 * kSecond, 2200, 4, 3 * kHour)};
    const fl::Lineage lineage = fl::TraceLineage(saves);
    CHECK_EQ(lineage.parent[3], 2);
    CHECK(lineage.careers.size() == 1 && lineage.careers[0].branches.empty());
    const fs::path file = Scratch("summer-time");
    Remembered memory(file);
    CHECK_OK(memory.Open());
    for (const fl::Snapshot& save : saves) {
        int added = 0;
        CHECK_OK(memory.Add({{save, static_cast<int64_t>(save.written), 1000, 0, 1}}, &added));
    }
    CHECK_HOLDS(&memory, saves);
}

// Two saves within a minute. The first one's file was held by another program at the look that took the second in, and
// was read at the next: it is taken in after it and was made before it. (c1-fable M7, third item.)
TEST(remembered_a_save_that_could_not_be_read_at_once_was_not_made_later)
{
    const uint64_t noon = 134110944000000000ull + 12 * kHour, minute = 60 * kSecond;
    int number = 0;
    const auto made = [&](uint64_t at, double played, uint32_t seen) {
        fl::Snapshot save;
        save.file = "u" + std::to_string(++number) + ".fl";
        save.content = 7200u + static_cast<uint64_t>(number);
        save.savedAt = at;
        save.written = at - 3 * kHour;
        save.pilot.name = "Trent";
        save.pilot.secondsPlayed = played;
        save.pilot.missionNum = 1;
        for (uint32_t system = 1; system <= seen; ++system)
            save.visited.systems.insert(system);
        return save;
    };
    const fl::Snapshot before = made(noon - 20 * minute, 1000, 1), held = made(noon, 2000, 3), next = made(noon + minute, 2060, 4);
    const auto take = [](Remembered* memory, const fl::Snapshot& save, uint64_t after) {
        int added = 0;
        CHECK_OK(memory->Add({{save, static_cast<int64_t>(save.written), 1000, 0, static_cast<int64_t>(save.written + after)}}, &added));
        CHECK_EQ(added, 1);
    };
    const auto parentOf = [](const Remembered& memory, const fl::Snapshot& save) {
        const fl::Lineage lineage = memory.Lineage();
        for (size_t i = 0; i < memory.List().size(); ++i)
            if (memory.List()[i].content == save.content)
                return lineage.parent[i] >= 0 ? memory.List()[static_cast<size_t>(lineage.parent[i])].file : std::string("-");
        return std::string("not there");
    };
    for (const bool wasHeld : {false, true}) {
        const fs::path file = Scratch("held");
        Remembered memory(file);
        CHECK_OK(memory.Open());
        take(&memory, before, 2 * kSecond);
        if (!wasHeld)
            take(&memory, held, 2 * kSecond);
        take(&memory, next, 2 * kSecond);
        if (wasHeld)
            take(&memory, held, minute + 5 * kSecond);
        CHECK_EQ(parentOf(memory, held), before.file);
        CHECK_EQ(parentOf(memory, next), held.file);
        memory.Close();
        CHECK_OK(memory.Open());
        CHECK_EQ(parentOf(memory, next), held.file);
        CHECK_EQ(parentOf(memory, held), before.file);
    }
    // The clock was put back in between: what is taken in later was made later, whatever its date.
    const fs::path file = Scratch("held-and-put-back");
    Remembered memory(file);
    CHECK_OK(memory.Open());
    take(&memory, before, 2 * kSecond);
    fl::Snapshot ahead = next, right = made(noon - 5 * minute, 2500, 5);  // an hour later in truth
    take(&memory, ahead, 2 * kSecond);
    take(&memory, right, 2 * kSecond);
    CHECK_EQ(parentOf(memory, right), ahead.file);
}

// ------------------------------------------------------------------------------------------------
// More than one save folder
// ------------------------------------------------------------------------------------------------

TEST(remembered_saves_know_their_folder)
{
    const uint32_t one = tv::data::FolderMark(MiniInstall() / "scratch"), other = tv::data::FolderMark(FixtureSaves());
    CHECK(one != 0 && other != 0 && one != other);
    // However it is written.
    std::wstring shouted = (MiniInstall() / "scratch").wstring();
    CharUpperBuffW(shouted.data(), static_cast<DWORD>(shouted.size()));
    std::replace(shouted.begin(), shouted.end(), L'\\', L'/');
    CHECK_EQ(tv::data::FolderMark(shouted + L"/"), one);
    CHECK_EQ(tv::data::FolderMark(MiniInstall() / "scratch" / "remembered" / ".."), one);
    CHECK(tv::data::FolderMark(fs::path()) != 0 && tv::data::FolderMark("Z:\\no\\such\\folder") != 0);

    const std::vector<fl::Snapshot> past = fl::ReadSnapshots(FixtureSaves() / "past", nullptr), evening = Evening();
    std::vector<Remembered::Arrival> arrivals = Arrivals(past);
    for (Remembered::Arrival& arrival : arrivals)
        arrival.folder = one;
    for (const Remembered::Arrival& arrival : Arrivals(evening)) {
        arrivals.push_back(arrival);
        arrivals.back().folder = other;
    }
    const fs::path file = Scratch("folders");
    Remembered memory(file);
    CHECK_OK(memory.Open());
    int added = 0;
    CHECK_OK(memory.Add(arrivals, &added));
    CHECK_EQ(added, 16);
    memory.Close();
    CHECK_OK(memory.Open());
    CHECK_EQ(Ask(file, "SELECT count(*) FROM save WHERE folder = " + std::to_string(one)), int64_t(10));
    // The save that the career being played ends with.
    const auto played = [&memory](uint32_t folder, const std::unordered_set<uint64_t>& here = {}) {
        const fl::Lineage lineage = memory.Lineage(folder, here);
        return memory.List()[static_cast<size_t>(lineage.careers[static_cast<size_t>(lineage.current)].line.back())].content;
    };
    const uint64_t endOfPast = InOrder(past).back().content, endOfEvening = InOrder(evening).back().content;
    CHECK(endOfPast != endOfEvening);
    CHECK_EQ(played(one), endOfPast);
    CHECK_EQ(played(other), endOfEvening);
    CHECK_EQ(played(0), std::max(InOrder(past).back().savedAt, InOrder(evening).back().savedAt) == InOrder(past).back().savedAt ? endOfPast : endOfEvening);
    CHECK_EQ(played(12345), played(0));  // a folder of which nothing is known
    // Somebody copied the saves of the one into a third: each is there once, and goes by its content. Of a career that has only its
    // beginning there, what was flown on from it in the other folder is not on the line (c1-opus M1).
    CHECK_EQ(played(12345, {past.back().content}), endOfPast);
    CHECK_EQ(played(12345, {evening.front().content}), evening.front().content);
    std::unordered_set<uint64_t> wholeEvening;
    for (const fl::Snapshot& save : evening)
        wholeEvening.insert(save.content);
    CHECK_EQ(played(12345, wholeEvening), endOfEvening);
}

// ------------------------------------------------------------------------------------------------
// The writer is killed
// ------------------------------------------------------------------------------------------------

namespace {
const wchar_t kFileVariable[] = L"TV_REMEMBERED_CHILD_FILE";

CareerPlan ForTheChild()
{
    CareerPlan plan;
    plan.saves = 4000;
    plan.goesBackEvery = 25;
    return plan;
}
}  // namespace

// What the second copy of this program does, until it is ended from outside. Run by itself it does nothing.
TEST(remembered_second_copy_takes_in_saves_until_it_is_killed)
{
    wchar_t file[1024] = L"";
    if (GetEnvironmentVariableW(kFileVariable, file, 1024) == 0)
        return;
    const std::vector<fl::Snapshot> saves = MakeUpCareer(Mini(), ForTheChild());
    Remembered memory{fs::path(file)};
    memory.Open();
    for (size_t i = memory.List().size(); i < saves.size(); ++i) {
        int added = 0;
        if (!memory.Add(Arrivals({saves[i]}), &added).ok() || added != 1)
            break;
        std::printf("child: %zu\n", i + 1);
        std::fflush(stdout);
    }
    Sleep(20000);
}

// It is killed eight times, or as many times as TV_KILL_ROUNDS says; with TV_KILL_AS, the name of a folder of its own, several copies of this
// program can do it at once.
TEST(remembered_writer_killed_at_any_moment_keeps_what_it_had_taken_in)
{
    char as[64] = "killed", rounds[16] = "8";
    const bool often = GetEnvironmentVariableA("TV_KILL_AS", as, sizeof(as)) != 0;
    GetEnvironmentVariableA("TV_KILL_ROUNDS", rounds, sizeof(rounds));
    const fs::path file = Scratch(as);
    const std::vector<fl::Snapshot> saves = MakeUpCareer(Mini(), ForTheChild());
    std::mt19937 dice(often ? GetCurrentProcessId() : 11);
    size_t said = 0;
    int unfinished = 0, killed = 0, ahead = 0;
    for (; killed < std::atoi(rounds) && said + 200 < saves.size(); ++killed) {
        SECURITY_ATTRIBUTES inherit = {sizeof(inherit), nullptr, TRUE};
        HANDLE read = nullptr, write = nullptr;
        CHECK(CreatePipe(&read, &write, &inherit, 1 << 20));
        SetHandleInformation(read, HANDLE_FLAG_INHERIT, 0);
        wchar_t program[MAX_PATH] = L"";
        GetModuleFileNameW(nullptr, program, MAX_PATH);
        std::wstring command = L"\"" + std::wstring(program) + L"\" remembered_second_copy_takes_in_saves_until_it_is_killed";
        STARTUPINFOW startup = {sizeof(startup)};
        startup.dwFlags = STARTF_USESTDHANDLES;
        startup.hStdOutput = startup.hStdError = write;
        PROCESS_INFORMATION info = {};
        SetEnvironmentVariableW(kFileVariable, file.c_str());
        const BOOL started = CreateProcessW(program, &command[0], nullptr, nullptr, TRUE, CREATE_NO_WINDOW, nullptr, nullptr, &startup, &info);
        SetEnvironmentVariableW(kFileVariable, nullptr);
        CHECK(started);
        CloseHandle(write);
        if (!started) {
            CloseHandle(read);
            return;
        }
        // Until it has taken in some more, and then at any moment.
        std::string text;
        const ULONGLONG end = GetTickCount64() + 30000;
        const size_t before = said;
        const auto listen = [&] {
            char chunk[4096];
            DWORD got = 0;
            if (!ReadFile(read, chunk, sizeof(chunk), &got, nullptr) || got == 0)
                return false;
            text.append(chunk, got);
            // The last whole line: where it is killed in the middle of one, those before it count all the same.
            const size_t end = text.rfind('\n'), last = end != std::string::npos ? text.rfind("child: ", end) : end;
            if (last != std::string::npos)
                said = static_cast<size_t>(std::atoi(text.c_str() + last + 7));
            return true;
        };
        while (said < before + 5 && GetTickCount64() < end)
            if (!listen())
                break;
        Sleep(dice() % 40);
        TerminateProcess(info.hProcess, 1);
        WaitForSingleObject(info.hProcess, 10000);
        CloseHandle(info.hProcess);
        CloseHandle(info.hThread);
        while (listen()) {}
        CloseHandle(read);
        CHECK(said >= before + 5);

        std::error_code ec;
        unfinished += fs::exists(file.string() + "-wal", ec);
        Remembered memory(file);
        CHECK_OK(memory.Open());  // whole: nothing had to be set aside or left out
        const size_t there = memory.List().size();
        ++testing::g_checks;
        if (there != said && there != said + 1)  // of the last one the word may not have been out yet
            testing::Fail(__FILE__, __LINE__, "after kill " + std::to_string(killed + 1) + " the file has " + std::to_string(there) + " saves, and it had said " + std::to_string(said) +
                                                  "; the last of what it said: " + text.substr(text.size() > 60 ? text.size() - 60 : 0) + "|");
        ahead += there == said + 1;
        CHECK_HOLDS(&memory, std::vector<fl::Snapshot>(saves.begin(), saves.begin() + static_cast<std::ptrdiff_t>(there)));
        said = there;
    }
    CHECK(unfinished > 0);  // it was killed with the file open
    std::printf("    killed %d times, with %zu saves taken in; %d times the last one was in the file and not said yet\n", killed, said, ahead);
}
