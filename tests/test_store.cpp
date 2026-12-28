// The plugin's memory (src/store): what the wrapper promises, and what it does with a file it
// cannot use. Every database here is made under the build folder. What happens when the writer
// is killed, the disk fills up or the power goes is in test_store_crash.cpp.
#include "testing.h"

#include <windows.h>

#include <aclapi.h>

#include <algorithm>
#include <chrono>
#include <cstdio>
#include <fstream>
#include <iterator>
#include <limits>
#include <thread>

#include "bad_read.h"
#include "fixture_install.h"
#include "sqlite3.h"
#include "store/db.h"

namespace {

namespace fs = std::filesystem;
namespace store = tv::store;
using store::Db;
using store::Result;
using store::Statement;
using store::Status;
using store::Step;
using store::Transaction;

// An empty folder of its own for a test, under the build's mini install.
fs::path Scratch(const wchar_t* name)
{
    const fs::path folder = MiniInstall() / "scratch" / "store" / name;
    std::error_code ec;
    fs::remove_all(folder, ec);
    fs::create_directories(folder, ec);
    CHECK(fs::is_directory(folder, ec) && fs::is_empty(folder, ec));
    return folder;
}

std::string Bytes(const fs::path& path)
{
    std::ifstream in(path, std::ios::binary);
    return std::string(std::istreambuf_iterator<char>(in), std::istreambuf_iterator<char>());
}

void Write(const fs::path& path, const std::string& bytes)
{
    std::ofstream out(path, std::ios::binary);
    out << bytes;
}

void Copy(const fs::path& from, const fs::path& to)
{
    std::error_code ec;
    fs::copy_file(from, to, fs::copy_options::overwrite_existing, ec);
    CHECK(!ec);
}

void Remove(const fs::path& path)
{
    std::error_code ec;
    fs::remove(path, ec);
    CHECK(!ec);
}

uintmax_t Size(const fs::path& path)
{
    std::error_code ec;
    const uintmax_t size = fs::file_size(path, ec);
    return ec ? 0 : size;
}

// The names of what is in a folder, in order, with a space between.
std::string Names(const fs::path& folder)
{
    std::vector<std::string> names;
    std::error_code ec;
    for (const fs::directory_entry& entry : fs::directory_iterator(folder, ec))
        names.push_back(entry.path().filename().string());
    std::sort(names.begin(), names.end());
    std::string all;
    for (const std::string& name : names)
        all += (all.empty() ? "" : " ") + name;
    return all;
}

std::string Today()
{
    SYSTEMTIME now;
    GetLocalTime(&now);
    char text[32];
    std::snprintf(text, sizeof(text), "%04u-%02u-%02u", now.wYear, now.wMonth, now.wDay);
    return text;
}

bool OneLine(const Result& result)
{
    return !result.text.empty() && result.text.size() < 1000 && result.text.find_first_of("\r\n\t") == std::string::npos;
}

// A failure of the kind expected, with a line for the log.
#define CHECK_FAILS(result, expected)                                    \
    do {                                                                 \
        const Result failed_ = (result);                                 \
        CHECK_EQ(std::string(store::StatusName(failed_.status)), std::string(store::StatusName(expected))); \
        CHECK(OneLine(failed_));                                         \
    } while (0)

#define CHECK_OK(result)                                                 \
    do {                                                                 \
        const Result ok_ = (result);                                     \
        CHECK_EQ(ok_.text, std::string());                               \
        CHECK(ok_.ok());                                                 \
    } while (0)

// The one number a query gives.
int64_t One(Db& db, const char* sql)
{
    Statement query;
    CHECK_OK(query.Prepare(db, sql));
    query.Start();
    const bool row = query.Next();
    CHECK(row);
    const int64_t value = query.Int(0);
    CHECK(!query.Next());
    CHECK_OK(query.Outcome());
    return row ? value : -1;
}

// Tables of the kind the plugin will want: careers, snapshots of them, every faction's standing
// in each, and what happened in between.
const char* const kFirst =
    "CREATE TABLE career(id INTEGER PRIMARY KEY, name TEXT NOT NULL, begun INTEGER NOT NULL);"
    "CREATE TABLE snapshot("
    "  id INTEGER PRIMARY KEY,"
    "  career INTEGER NOT NULL REFERENCES career(id) ON DELETE CASCADE,"
    "  parent INTEGER REFERENCES snapshot(id),"
    "  taken INTEGER NOT NULL, played REAL NOT NULL, credits INTEGER NOT NULL, base INTEGER,"
    "  UNIQUE(career, taken));"
    "CREATE TABLE standing("
    "  snapshot INTEGER NOT NULL REFERENCES snapshot(id) ON DELETE CASCADE,"
    "  faction INTEGER NOT NULL, value REAL NOT NULL,"
    "  PRIMARY KEY(snapshot, faction)) WITHOUT ROWID;";
const char* const kSecond =
    "CREATE TABLE event("
    "  id INTEGER PRIMARY KEY,"
    "  snapshot INTEGER NOT NULL REFERENCES snapshot(id) ON DELETE CASCADE,"
    "  kind INTEGER NOT NULL, amount INTEGER, note TEXT);"
    "CREATE INDEX event_by_snapshot ON event(snapshot);";
const char* const kThird =
    "ALTER TABLE snapshot ADD COLUMN worth INTEGER;\n"
    "UPDATE snapshot SET worth = credits + (SELECT count(*) FROM event WHERE event.snapshot = snapshot.id);\n"
    "CREATE INDEX snapshot_by_time ON snapshot(career, played);";

std::vector<Step> Steps(int count)
{
    std::vector<Step> steps = {{1, kFirst}, {2, kSecond}, {3, kThird}};
    steps.resize(static_cast<size_t>(count), Step{0, nullptr});
    return steps;
}

// One career with some snapshots, 40 standings and 4 events to each.
void Fill(Db& db, int snapshots)
{
    Transaction all(db);
    Statement snapshot, standing, event;
    CHECK_OK(db.Run("INSERT INTO career(id, name, begun) VALUES(1, 'Trent', 1000)"));
    CHECK_OK(snapshot.Prepare(db, "INSERT INTO snapshot(id, career, parent, taken, played, credits, base) VALUES(?, 1, ?, ?, ?, ?, ?)"));
    CHECK_OK(standing.Prepare(db, "INSERT INTO standing(snapshot, faction, value) VALUES(?, ?, ?)"));
    CHECK_OK(event.Prepare(db, "INSERT INTO event(snapshot, kind, amount, note) VALUES(?, ?, ?, ?)"));
    for (int i = 1; i <= snapshots; ++i) {
        std::optional<int> parent;
        if (i > 1)
            parent = i - 1;
        snapshot.Run(i, parent, 1000 + i, i * 61.5, i * 250, 0x80000000u + static_cast<unsigned>(i));
        for (int faction = 0; faction < 40; ++faction)
            standing.Run(i, 0x90000000u + static_cast<unsigned>(faction), (faction - 20) / 25.0);
        for (int kind = 0; kind < 4; ++kind)
            event.Run(i, kind, i * kind, "Sold 35 H-Fuel at Mactan Base");
    }
    CHECK_OK(all.Commit());
}

double Milliseconds(std::chrono::steady_clock::time_point since)
{
    return std::chrono::duration<double, std::milli>(std::chrono::steady_clock::now() - since).count();
}

// A database that is still open somewhere, as another program would find it on the disk: the
// file, and next to it the -wal file with what has not been moved into it yet.
void CopyWhileOpen(const fs::path& from, const fs::path& to)
{
    Write(to, Bytes(from));
    fs::path wal = to;
    wal += "-wal";
    fs::path fromWal = from;
    fromWal += "-wal";
    Write(wal, Bytes(fromWal));
    CHECK(!Bytes(wal).empty());
}

// Overwrites a stretch in the middle of a file.
void Spoil(const fs::path& path, size_t from, size_t length)
{
    std::string bytes = Bytes(path);
    CHECK(from + length <= bytes.size());
    for (size_t i = from; i < from + length && i < bytes.size(); ++i)
        bytes[i] = static_cast<char>(0xA5);
    Write(path, bytes);
}

}  // namespace

// ------------------------------------------------------------------------------------------------
// Opening, and what is put in comes out again
// ------------------------------------------------------------------------------------------------

TEST(store_makes_a_file_with_its_tables_and_finds_them_again)
{
    const fs::path file = Scratch(L"new") / "computer.db";
    {
        Db db;
        CHECK(!db.IsOpen());
        CHECK_OK(db.Open(file, Steps(3)));
        CHECK(db.IsOpen() && db.IsNew());
        CHECK_EQ(db.Version(), 3);
        CHECK(db.SetAsideAs().empty());
        CHECK_OK(db.Run("INSERT INTO career(name, begun) VALUES('Trent', 5)"));
        CHECK_EQ(db.LastRowId(), int64_t(1));
        CHECK_EQ(db.Changes(), int64_t(1));
    }
    CHECK_EQ(Names(file.parent_path()), std::string("computer.db"));  // closed cleanly: one file, nothing beside it
    CHECK_EQ(Bytes(file).substr(0, 15), std::string("SQLite format 3"));

    Db again;
    CHECK_OK(again.Open(file, Steps(3)));
    CHECK(again.IsOpen() && !again.IsNew());
    CHECK_EQ(again.Version(), 3);
    CHECK_EQ(One(again, "SELECT count(*) FROM career WHERE name = 'Trent' AND begun = 5"), int64_t(1));
    again.Close();
    CHECK(!again.IsOpen());
    again.Close();  // once more does no harm
}

TEST(store_gives_values_back_as_they_were)
{
    enum class Kind : uint32_t { Sold = 7 };
    Db db;
    CHECK_OK(db.Open(Scratch(L"values") / "computer.db", {{1, "CREATE TABLE v(id INTEGER PRIMARY KEY, a, b, c, d, e)"}}));
    const std::string withNull("a\0b", 3);
    const std::string name = "O'Neill; DROP TABLE v; -- \xC8\x98tefan \xF0\x9F\x9A\x80";
    const unsigned char raw[] = {0, 1, 0xFF, 0};
    Statement add;
    CHECK_OK(add.Prepare(db, "INSERT INTO v(a, b, c, d, e) VALUES(?, ?, ?, ?, ?)"));
    CHECK_OK(add.Run(std::numeric_limits<int64_t>::min(), std::numeric_limits<int64_t>::max(), 0xFFFFFFFFu, -1, true));
    CHECK_OK(add.Run(0.1, -0.71f, name, withNull, ""));
    CHECK_OK(add.Run(nullptr, std::optional<int>(), std::optional<int>(0), std::optional<std::string>("x"), store::Blob{raw, sizeof(raw)}));
    CHECK_OK(add.Run(Kind::Sold, std::string_view("part of this", 4), static_cast<const char*>(nullptr), store::Blob{}, size_t(3)));
    CHECK_OK(add.Run(std::string_view(), std::string(), std::wstring().size(), 'c', nullptr));

    Statement get;
    CHECK_OK(get.Prepare(db, "SELECT a, b, c, d, e FROM v ORDER BY id"));
    get.Start();
    CHECK(get.Next());
    CHECK(get.Int(0) == std::numeric_limits<int64_t>::min() && get.Int(1) == std::numeric_limits<int64_t>::max());
    CHECK(get.Int(2) == 0xFFFFFFFFll && get.Int(3) == -1 && get.Int(4) == 1);
    CHECK(get.Next());
    CHECK(get.Real(0) == 0.1 && get.Real(1) == static_cast<double>(-0.71f));
    CHECK(get.Text(2) == name);
    CHECK(get.Text(3) == withNull);
    CHECK(get.Text(4).empty() && !get.IsNull(4));  // no text is not the same as no value
    CHECK(get.Next());
    CHECK(get.IsNull(0) && get.IsNull(1) && !get.IsNull(2) && get.Int(2) == 0 && get.Text(3) == "x");
    CHECK(get.Bytes(4) == std::string_view(reinterpret_cast<const char*>(raw), sizeof(raw)));
    CHECK(get.Int(0) == 0 && get.Text(0).empty());  // NULL reads as nothing
    CHECK(get.Int(99) == 0 && get.Text(-1).empty() && get.IsNull(99));  // so does a column that is not there
    CHECK(get.Next());
    CHECK(get.Int(0) == 7 && get.Text(1) == "part" && get.IsNull(2) && !get.IsNull(3) && get.Bytes(3).empty() && get.Int(4) == 3);
    CHECK(get.Next());
    CHECK(!get.IsNull(0) && get.Text(0).empty() && !get.IsNull(1) && get.Int(3) == 'c' && get.IsNull(4));
    CHECK(!get.Next());
    CHECK_OK(get.Outcome());
    CHECK(!get.Next());  // and it stays at the end
    CHECK_OK(get.Outcome());
}

TEST(store_statement_runs_again_with_other_values)
{
    Db db;
    CHECK_OK(db.Open(Scratch(L"again") / "computer.db", Steps(3)));
    Fill(db, 5);
    Statement get;
    CHECK_OK(get.Prepare(db, "SELECT id FROM snapshot WHERE credits > ? ORDER BY id"));
    get.Start(500);
    CHECK(get.Next() && get.Int(0) == 3);
    get.Start(1000);  // left early, begun again
    CHECK(get.Next() && get.Int(0) == 5);
    get.Stop();
    CHECK(!get.Next());
    CHECK_OK(get.Outcome());

    Statement moved = std::move(get);
    moved.Start(0);
    int rows = 0;
    while (moved.Next())
        ++rows;
    CHECK_EQ(rows, 5);
    CHECK_OK(moved.Outcome());
}

TEST(store_says_what_is_wrong_with_a_statement)
{
    Db db;
    CHECK_OK(db.Open(Scratch(L"mistakes") / "computer.db", Steps(3)));
    Fill(db, 2);
    Statement s;
    CHECK_FAILS(s.Prepare(db, "SELECT nothing\n FROM nowhere"), Status::Failed);
    CHECK_FAILS(s.Run(), Status::Failed);                                   // it was never prepared
    CHECK_FAILS(s.Prepare(db, "DELETE FROM event; DELETE FROM snapshot"), Status::Failed);  // the second would be dropped without a word
    CHECK_FAILS(s.Prepare(db, "  "), Status::Failed);
    CHECK_OK(s.Prepare(db, "DELETE FROM event WHERE id = 1;  \n"));
    CHECK_FAILS(s.Prepare(db, "SELECT id FROM career WHERE name = \"Trent\""), Status::Failed);  // text takes 'these'
    CHECK_OK(s.Prepare(db, "INSERT INTO career(name, begun) VALUES(?, ?)"));
    CHECK(s.Run("Trent").text.find("(1 for 2 places)") != std::string::npos);
    CHECK_FAILS(s.Run("Trent"), Status::Failed);
    CHECK_FAILS(s.Run("Trent", 1, 2), Status::Failed);
    const Result broken = s.Run(nullptr, 1);                                // name may not be NULL
    CHECK_FAILS(broken, Status::Failed);
    CHECK(broken.text.find("career.name") != std::string::npos);
    CHECK(broken.text.find("INSERT INTO career") != std::string::npos);     // and which statement it was
    CHECK_OK(s.Run("Trent", 1));                                            // it works again afterwards
    CHECK_FAILS(db.Run("INSERT INTO standing VALUES(77, 1, 0.5)"), Status::Failed);  // no such snapshot
    CHECK_EQ(One(db, "SELECT count(*) FROM career"), int64_t(2));
    CHECK_EQ(One(db, "SELECT count(*) FROM event"), int64_t(8));

    // A read that breaks off is not the same as the end of the rows.
    CHECK_OK(s.Prepare(db, "SELECT abs(id - 9223372036854775807 - 2) FROM career ORDER BY id"));
    s.Start();
    while (s.Next()) {}
    CHECK_FAILS(s.Outcome(), Status::Failed);
}

TEST(store_that_is_closed_refuses_and_does_not_fall_over)
{
    Statement orphan;
    Db never;
    CHECK_FAILS(never.Run("SELECT 1"), Status::Failed);
    CHECK_FAILS(orphan.Prepare(never, "SELECT 1"), Status::Failed);
    {
        Transaction nothing(never);
        CHECK_FAILS(nothing.Commit(), Status::Failed);
    }
    const fs::path file = Scratch(L"closed") / "computer.db";
    {
        Db db;
        CHECK_OK(db.Open(file, Steps(3)));
        Fill(db, 3);
        CHECK_OK(orphan.Prepare(db, "SELECT id FROM snapshot"));
        orphan.Start();
        CHECK(orphan.Next());
        Transaction open(db);
        CHECK_OK(db.Run("DELETE FROM career"));
        db.Close();
        CHECK_EQ(Names(file.parent_path()), std::string("computer.db"));  // closed for good, whoever is still there
        CHECK_FAILS(open.Commit(), Status::Failed);
        CHECK_FAILS(db.Run("SELECT 1"), Status::Failed);
    }
    CHECK(!orphan.Next());  // it outlived its database
    CHECK_FAILS(orphan.Outcome(), Status::Failed);
    CHECK_FAILS(orphan.Run(), Status::Failed);
    CHECK(orphan.Text(0).empty() && orphan.Bytes(0).empty() && orphan.Int(0) == 0 && orphan.Real(0) == 0 && orphan.IsNull(0));
    orphan.Stop();
    Db db;
    CHECK_OK(db.Open(file, Steps(3)));
    CHECK_EQ(One(db, "SELECT count(*) FROM career"), int64_t(1));  // the DELETE was never committed
    CHECK(!orphan.Next());  // it does not come back with the file
    CHECK_OK(orphan.Prepare(db, "SELECT count(*) FROM snapshot"));
    orphan.Start();
    CHECK(orphan.Next() && orphan.Int(0) == 3);
}

namespace {

// Half a transaction, and then a fault: `inside`: in a call into SQLite (it is handed a text that is not there), else after it.
void WriteAndFault(Db* db, bool inside)
{
    Transaction all(*db);
    Statement add;
    add.Prepare(*db, "INSERT INTO career(name, begun) VALUES(?, 1)");
    add.Run("Juni");
    Statement reading;
    reading.Prepare(*db, "SELECT id FROM snapshot");
    reading.Start();
    reading.Next();
    if (inside)
        add.Run(std::string_view(reinterpret_cast<const char*>(16), 100));
    RaiseException(EXCEPTION_ACCESS_VIOLATION, 0, 0, nullptr);
}
bool Faults(Db* db, bool inside)
{
    __try {
        WriteAndFault(db, inside);
    } __except (EXCEPTION_EXECUTE_HANDLER) {
        return true;
    }
    return false;
}

}  // namespace

TEST(store_can_be_closed_after_a_fault_that_was_not_in_it)
{
    const fs::path file = Scratch(L"fault") / "computer.db";
    const auto alone = [&file] {  // whether it can be had for oneself
        const HANDLE handle = CreateFileW(file.c_str(), GENERIC_READ, 0, nullptr, OPEN_EXISTING, 0, nullptr);
        if (handle != INVALID_HANDLE_VALUE)
            CloseHandle(handle);
        return handle != INVALID_HANDLE_VALUE;
    };
    Db db;
    CHECK(db.CloseAfterFault());  // never opened
    CHECK_OK(db.Open(file, Steps(3)));
    Fill(db, 3);
    const int64_t careers = One(db, "SELECT count(*) FROM career");
    CHECK(Faults(&db, false));
    CHECK(!alone());
    const std::string before = Bytes(file);
    CHECK(db.CloseAfterFault());
    CHECK(!db.IsOpen() && alone());
    CHECK(Bytes(file) == before);  // nothing was worked into it on the way
    CHECK_FAILS(db.Run("SELECT 1"), Status::Failed);
    CHECK_OK(db.Open(file, Steps(3)));
    CHECK_EQ(One(db, "SELECT count(*) FROM career"), careers);  // the half transaction is gone
    CHECK_EQ(One(db, "SELECT count(*) FROM snapshot"), int64_t(3));

    CHECK(Faults(&db, true));
    CHECK(!db.CloseAfterFault());
    CHECK(!alone());
    db.Close();  // which does not touch what may be half done either
    CHECK(!db.IsOpen() && !alone());
}

// ------------------------------------------------------------------------------------------------
// Transactions
// ------------------------------------------------------------------------------------------------

TEST(store_transaction_is_kept_whole_or_not_at_all)
{
    const fs::path file = Scratch(L"transaction") / "computer.db";
    Db db;
    CHECK_OK(db.Open(file, Steps(3)));
    {
        Transaction left(db);
        CHECK_OK(db.Run("INSERT INTO career(name, begun) VALUES('Juni', 1)"));
        CHECK_EQ(One(db, "SELECT count(*) FROM career"), int64_t(1));  // the writer sees it itself
    }
    CHECK_EQ(One(db, "SELECT count(*) FROM career"), int64_t(0));
    {
        Transaction kept(db);
        CHECK_OK(db.Run("INSERT INTO career(name, begun) VALUES('Juni', 1)"));
        CHECK_OK(kept.Commit());
        CHECK_FAILS(kept.Commit(), Status::Failed);  // it is over
        CHECK_OK(db.Run("INSERT INTO career(name, begun) VALUES('King', 1)"));  // by itself again
    }
    CHECK_EQ(One(db, "SELECT count(*) FROM career"), int64_t(2));
}

TEST(store_transaction_with_a_failure_in_it_cannot_be_kept)
{
    Db db;
    CHECK_OK(db.Open(Scratch(L"spoiled") / "computer.db", Steps(3)));
    Statement add;
    CHECK_OK(add.Prepare(db, "INSERT INTO career(id, name, begun) VALUES(?, ?, 0)"));
    {
        Transaction all(db);
        CHECK_OK(add.Run(1, "Juni"));
        const Result failure = add.Run(1, "King");  // the number is taken
        CHECK_FAILS(failure, Status::Failed);
        CHECK_EQ(add.Run(2, "Walker").text, failure.text);  // nothing more goes in
        CHECK_EQ(db.Run("INSERT INTO career(name, begun) VALUES('Orillion', 0)").text, failure.text);
        CHECK_EQ(all.Commit().text, failure.text);
    }
    CHECK_EQ(One(db, "SELECT count(*) FROM career"), int64_t(0));
    CHECK_OK(add.Run(3, "Walker"));  // the next thing is not held back by it
    {
        Transaction outer(db);
        CHECK_OK(add.Run(4, "Sinclair"));
        {
            Transaction inner(db);  // one at a time: a mistake that has to show
            CHECK_FAILS(inner.Commit(), Status::Failed);
        }
        CHECK_FAILS(outer.Commit(), Status::Failed);
    }
    {
        Transaction ended(db);
        CHECK_OK(add.Run(5, "Sinclair"));
        db.Run("ROLLBACK");  // behind its back
        CHECK_FAILS(ended.Commit(), Status::Failed);
    }
    CHECK_EQ(One(db, "SELECT count(*) FROM career"), int64_t(1));
}

TEST(store_reader_on_another_thread_has_its_own_view)
{
    const fs::path file = Scratch(L"threads") / "computer.db";
    Db writer;
    CHECK_OK(writer.Open(file, Steps(3)));
    Fill(writer, 20);

    // Each thread counts its checks for itself: the harness's counters belong to this one.
    std::vector<std::string> wrong;
    std::thread reader([&] {
        const auto expect = [&](bool good, const char* what, const Result& result) {
            if (!good || !result.ok())
                wrong.push_back(std::string(what) + ": " + result.text);
        };
        Db db;
        expect(true, "open", db.Open(file, Steps(3)));
        Statement count;
        expect(true, "prepare", count.Prepare(db, "SELECT count(*) FROM snapshot"));
        int64_t last = 0;
        for (int i = 0; i < 400 && last < 420; ++i) {
            count.Start();
            const bool row = count.Next();
            const int64_t now = count.Int(0);
            expect(row && now >= last && now % 20 == 0, "a whole number of batches, never fewer", count.Outcome());
            last = now;
            count.Stop();
            Sleep(1);
        }
        expect(last == 420, "all of them in the end", Result());
    });
    Statement add;
    CHECK_OK(add.Prepare(writer, "INSERT INTO snapshot(career, taken, played, credits) VALUES(1, ?, 0, 0)"));
    for (int batch = 0; batch < 20; ++batch) {
        Transaction all(writer);
        for (int i = 0; i < 20; ++i)
            add.Run(100000 + batch * 20 + i);
        CHECK_OK(all.Commit());
    }
    reader.join();
    for (const std::string& what : wrong)
        testing::Fail(__FILE__, __LINE__, "reader: " + what);
    CHECK(wrong.empty());
}

// ------------------------------------------------------------------------------------------------
// The steps that build the tables
// ------------------------------------------------------------------------------------------------

TEST(store_runs_only_the_steps_a_file_has_not_had)
{
    const fs::path file = Scratch(L"steps") / "computer.db";
    {
        Db db;
        CHECK_OK(db.Open(file, Steps(1)));
        CHECK_EQ(db.Version(), 1);
        CHECK_OK(db.Run("INSERT INTO career VALUES(1, 'Trent', 0); INSERT INTO snapshot(career, taken, played, credits) VALUES(1, 9, 1, 700)"));
    }
    {
        Db db;
        CHECK_OK(db.Open(file, Steps(3)));
        CHECK_EQ(db.Version(), 3);
        CHECK(!db.IsNew());
        CHECK_EQ(One(db, "SELECT worth FROM snapshot"), int64_t(700));  // step 3 worked on what was there
        CHECK_OK(db.Run("UPDATE snapshot SET worth = 1"));
    }
    Db db;
    CHECK_OK(db.Open(file, Steps(3)));
    CHECK_EQ(One(db, "SELECT worth FROM snapshot"), int64_t(1));  // and was not run again
    CHECK_EQ(One(db, "PRAGMA user_version"), int64_t(3));
}

TEST(store_step_that_fails_leaves_the_file_at_the_step_before)
{
    const fs::path file = Scratch(L"failing-step") / "computer.db";
    std::vector<Step> steps = Steps(2);
    steps.push_back({3, "ALTER TABLE snapshot ADD COLUMN worth INTEGER; UPDATE snapshot SET wrth = 1"});
    {
        Db db;
        const Result result = db.Open(file, steps);
        CHECK_FAILS(result, Status::Failed);
        CHECK(result.text.find("step 3") != std::string::npos && result.text.find("wrth") != std::string::npos);
        CHECK(!db.IsOpen());
        CHECK_FAILS(db.Run("SELECT 1"), Status::Failed);
    }
    CHECK_EQ(Names(file.parent_path()), std::string("computer.db"));
    Db db;
    CHECK_OK(db.Open(file, Steps(2)));  // steps 1 and 2 stand, and nothing of 3
    CHECK_EQ(One(db, "SELECT count(*) FROM pragma_table_info('snapshot') WHERE name = 'worth'"), int64_t(0));
    CHECK_OK(db.Open(file, Steps(3)));  // opening again closes it first
    CHECK_EQ(db.Version(), 3);
}

TEST(store_step_may_not_end_its_own_transaction)
{
    const fs::path folder = Scratch(L"ending-step");
    Db db;
    const char* const endings[] = {"CREATE TABLE a(x); COMMIT; CREATE TABLE b(x)", "CREATE TABLE a(x); COMMIT; BEGIN; CREATE TABLE b(x)"};
    for (const char* sql : endings) {
        const Result result = db.Open(folder / "computer.db", {{1, sql}});
        CHECK_FAILS(result, Status::Failed);
        CHECK(result.text.find("ends the transaction") != std::string::npos);
        Remove(folder / "computer.db");
    }
}

TEST(store_steps_have_to_be_numbered_without_a_gap)
{
    const fs::path folder = Scratch(L"numbers");
    Db db;
    const Result gap = db.Open(folder / "computer.db", {{1, kFirst}, {3, kThird}});
    CHECK_FAILS(gap, Status::Failed);
    CHECK(gap.text.find("not numbered") != std::string::npos);
    CHECK_FAILS(db.Open(folder / "computer.db", {{0, kFirst}}), Status::Failed);
    CHECK_FAILS(db.Open(folder / "computer.db", {{1, nullptr}}), Status::Failed);
    CHECK_FAILS(db.Open(folder / "computer.db", {}), Status::Failed);
    CHECK_EQ(Names(folder), std::string());  // found out before anything was made
}

TEST(store_step_can_rebuild_a_table_without_losing_what_refers_to_it)
{
    const fs::path folder = Scratch(L"rebuild");
    {
        Db db;
        CHECK_OK(db.Open(folder / "computer.db", Steps(2)));
        Fill(db, 10);
    }
    Copy(folder / "computer.db", folder / "other.db");

    // Dropping `career` with references enforced would take every snapshot with it.
    std::vector<Step> steps = Steps(2);
    steps.push_back({3, "CREATE TABLE career2(id INTEGER PRIMARY KEY, name TEXT NOT NULL, begun INTEGER NOT NULL, ended INTEGER);"
                        "INSERT INTO career2 SELECT id, name, begun, NULL FROM career;"
                        "DROP TABLE career; ALTER TABLE career2 RENAME TO career;"});
    Db db;
    CHECK_OK(db.Open(folder / "computer.db", steps));
    CHECK_EQ(One(db, "SELECT count(*) FROM snapshot"), int64_t(10));
    CHECK_EQ(One(db, "SELECT count(*) FROM standing"), int64_t(400));
    CHECK_FAILS(db.Run("INSERT INTO snapshot(career, taken, played, credits) VALUES(2, 1, 1, 1)"), Status::Failed);  // enforced again
    CHECK_OK(db.Run("DELETE FROM career"));
    CHECK_EQ(One(db, "SELECT count(*) FROM event"), int64_t(0));

    // A step that leaves rows pointing at nothing is not kept.
    steps.back().sql = "DELETE FROM snapshot WHERE id = 4";
    const Result result = db.Open(folder / "other.db", steps);
    CHECK_FAILS(result, Status::Failed);
    CHECK(result.text.find("step 3") != std::string::npos);
    CHECK_OK(db.Open(folder / "other.db", Steps(2)));
    CHECK_EQ(One(db, "SELECT count(*) FROM snapshot"), int64_t(10));
}

// ------------------------------------------------------------------------------------------------
// Files that cannot be used
// ------------------------------------------------------------------------------------------------

TEST(store_that_cannot_be_opened_says_so)
{
    const fs::path folder = Scratch(L"no-access");
    Db db;
    const Result missing = db.Open(folder / "missing" / "computer.db", Steps(3));
    CHECK_FAILS(missing, Status::NoAccess);
    CHECK(missing.text.find("missing") != std::string::npos && missing.text.find("computer.db") != std::string::npos);
    CHECK(!db.IsOpen());

    fs::create_directory(folder / "computer.db");  // a folder of that name
    CHECK_FAILS(db.Open(folder / "computer.db", Steps(3)), Status::NoAccess);
    CHECK_FAILS(db.Open(fs::path(), Steps(3)), Status::NoAccess);         // SQLite would take this for "keep it in a temporary file",
    CHECK_FAILS(db.Open(L":memory:", Steps(3)), Status::NoAccess);        // and this for "keep it in memory"
    CHECK_FAILS(db.Open(folder / std::wstring(300, L'x') / "computer.db", Steps(3)), Status::NoAccess);
    CHECK_EQ(Names(folder), std::string("computer.db"));
}

TEST(store_that_may_not_be_written_says_so)
{
    const fs::path folder = Scratch(L"read-only");
    const fs::path file = folder / "computer.db";
    Db db;
    CHECK_OK(db.Open(file, Steps(2)));
    db.Close();
    const std::string before = Bytes(file);
    CHECK(SetFileAttributesW(file.c_str(), FILE_ATTRIBUTE_READONLY));
    CHECK_FAILS(db.Open(file, Steps(2)), Status::NoAccess);  // also with no step to run: nothing could be remembered
    CHECK_FAILS(db.Open(file, Steps(3)), Status::NoAccess);
    CHECK(SetFileAttributesW(file.c_str(), FILE_ATTRIBUTE_NORMAL));
    CHECK(Bytes(file) == before);
    CHECK_EQ(Names(folder), std::string("computer.db"));

    // A folder in which nobody may make a file (it can still be deleted, so nothing is left behind).
    const fs::path closed = folder / "closed";
    fs::create_directory(closed);
    Copy(file, closed / "old.db");
    SID_IDENTIFIER_AUTHORITY world = SECURITY_WORLD_SID_AUTHORITY;  // by number: "Everyone" has another name in other languages
    PSID everyone = nullptr;
    CHECK(AllocateAndInitializeSid(&world, 1, SECURITY_WORLD_RID, 0, 0, 0, 0, 0, 0, 0, &everyone));
    EXPLICIT_ACCESSW deny = {};
    deny.grfAccessPermissions = FILE_ADD_FILE;
    deny.grfAccessMode = DENY_ACCESS;
    deny.grfInheritance = NO_INHERITANCE;
    BuildTrusteeWithSidW(&deny.Trustee, everyone);
    PACL old = nullptr, denied = nullptr;
    PSECURITY_DESCRIPTOR descriptor = nullptr;
    std::wstring name = closed.wstring();
    CHECK(GetNamedSecurityInfoW(name.c_str(), SE_FILE_OBJECT, DACL_SECURITY_INFORMATION, nullptr, nullptr, &old, nullptr, &descriptor) == ERROR_SUCCESS);
    CHECK(SetEntriesInAclW(1, &deny, old, &denied) == ERROR_SUCCESS);
    CHECK(SetNamedSecurityInfoW(&name[0], SE_FILE_OBJECT, DACL_SECURITY_INFORMATION, nullptr, nullptr, denied, nullptr) == ERROR_SUCCESS);
    LocalFree(denied);
    LocalFree(descriptor);
    FreeSid(everyone);
    CHECK_FAILS(db.Open(closed / "computer.db", Steps(3)), Status::NoAccess);
    CHECK_FAILS(db.Open(closed / "old.db", Steps(3)), Status::NoAccess);  // the file is there, but nothing can be put next to it
    CHECK_EQ(Names(closed), std::string("old.db"));
    CHECK(Bytes(closed / "old.db") == before);
    std::error_code ec;
    fs::remove_all(closed, ec);
    CHECK(!ec);
}

TEST(store_takes_any_name_a_folder_can_have)
{
    const fs::path folder = Scratch(L"names");
    const wchar_t* const names[] = {
        L"\u0218tefan \u021A\u00EEru", L"\u042E\u0440\u0438\u0439", L"\u6F22\u5B57 \U0001F680", L"100% #1 & 'co'; x=1+2", L"%41%00", L"file;mode=ro",
    };
    for (const wchar_t* name : names) {
        fs::create_directory(folder / name);
        const fs::path file = folder / name / "computer.db";
        Db db;
        CHECK_OK(db.Open(file, Steps(3)));
        CHECK_OK(db.Run("INSERT INTO career(name, begun) VALUES('Trent', 0)"));
        CHECK(Size(file) > 0);
        db.Close();
        CHECK_EQ(Names(folder / name), std::string("computer.db"));
        Write(file, "no database any more");  // the messages and the moving take the name as well
        const Result result = db.Open(file, Steps(3));
        CHECK(result.ok() && OneLine(result));
        CHECK(fs::exists(db.SetAsideAs()) && Bytes(db.SetAsideAs()) == "no database any more");
    }

    // Windows allows names that are no valid text. SQLite only takes text, so there is no way to
    // name such a file to it; what must not happen is a throw, or a file under some other name.
    const std::wstring broken = std::wstring(L"half ") + static_cast<wchar_t>(0xD83D) + L" pair";
    const fs::path inside = folder / "inside";
    fs::create_directory(inside);
    CHECK(CreateDirectoryW((inside / broken).c_str(), nullptr));
    Db db;
    CHECK_FAILS(db.Open(inside / broken / "computer.db", Steps(3)), Status::NoAccess);
    CHECK_FAILS(db.Open(inside / (broken + L".db"), Steps(3)), Status::NoAccess);
    CHECK(fs::is_empty(inside / broken));
    CHECK_EQ(std::distance(fs::directory_iterator(inside), fs::directory_iterator()), ptrdiff_t(1));
    CHECK(RemoveDirectoryW((inside / broken).c_str()));  // other programs may stumble over the name
}

TEST(store_that_is_no_database_is_set_aside_and_a_new_one_started)
{
    const fs::path folder = Scratch(L"not-a-database");
    const fs::path file = folder / "computer.db";
    const std::string contents[] = {
        "x",
        "[TradeView]\r\nshow = visited\r\n",
        std::string(12288, '\0'),  // what is left of a file that was being written when the power went
        std::string(5000, 'x'),
    };
    std::string expected = "computer.db";
    int count = 0;
    for (const std::string& content : contents) {
        Write(file, content);
        Db db;
        const Result result = db.Open(file, Steps(3));
        CHECK(result.ok() && OneLine(result));
        CHECK(db.IsOpen() && db.IsNew());
        const std::string aside = "computer.db.damaged-" + Today() + (count == 0 ? "" : "-" + std::to_string(count + 1));
        ++count;
        CHECK_EQ(db.SetAsideAs().filename().string(), aside);
        CHECK(result.text.find(aside) != std::string::npos);
        CHECK(Bytes(folder / aside) == content);
        CHECK_OK(db.Run("INSERT INTO career(name, begun) VALUES('Trent', 0)"));
        db.Close();
        expected += " " + aside;
        CHECK_EQ(Names(folder), expected);  // four of them on one day, and none in the place of another

        CHECK_OK(db.Open(file, Steps(3)));  // the new one is a good one
        CHECK(!db.IsNew() && db.SetAsideAs().empty());
        CHECK_EQ(One(db, "SELECT count(*) FROM career"), int64_t(1));
    }

    Write(file, "");  // an empty file is not a damaged one: it is what a disk that was full leaves
    Db db;
    CHECK_OK(db.Open(file, Steps(3)));
    CHECK(db.IsNew());
}

TEST(store_that_is_broken_inside_is_set_aside_with_all_that_belongs_to_it)
{
    const fs::path folder = Scratch(L"broken-inside");
    const fs::path good = folder / "good.db";
    Db db;
    CHECK_OK(db.Open(good, Steps(3)));
    Fill(db, 60);
    db.Close();
    const std::string whole = Bytes(good);
    CHECK(whole.size() > 100 * 1024);

    // A page in the middle: the start of the file is as it should be, so opening it is not enough
    // to find out.
    const fs::path file = folder / "computer.db";
    Write(file, whole);
    Spoil(file, 10 * 4096, 4096);
    const std::string spoiled = Bytes(file);
    Result result = db.Open(file, Steps(3));
    CHECK(result.ok() && OneLine(result));
    CHECK(db.IsNew());
    CHECK(Bytes(db.SetAsideAs()) == spoiled);
    CHECK_EQ(One(db, "SELECT count(*) FROM career"), int64_t(0));
    db.Close();

    // Cut short.
    Write(file, whole.substr(0, whole.size() / 2));
    result = db.Open(file, Steps(3));
    CHECK(result.ok() && OneLine(result));
    CHECK(db.IsNew() && Bytes(db.SetAsideAs()) == whole.substr(0, whole.size() / 2));
    db.Close();
    Remove(file);

    // An entry of an index gone, the tables sound: found as well.
    {
        CHECK_OK(db.Open(good, Steps(3)));
        CHECK_OK(db.Run("CREATE TABLE plain(x); INSERT INTO plain VALUES(1), (2), (3); CREATE INDEX plain_x ON plain(x) WHERE x > 0"));
        db.Close();
        std::string text = Bytes(good);
        const size_t at = text.rfind("CREATE INDEX plain_x ON plain(x) WHERE x > 0");
        CHECK(at != std::string::npos);
        if (at != std::string::npos)
            text[at + 43] = '1';  // WHERE x > 1: the index now holds a row it should not
        Write(file, text);
        result = db.Open(file, Steps(3));
        CHECK(result.ok() && OneLine(result));
        CHECK(Bytes(db.SetAsideAs()) == text);
        db.Close();
        Remove(file);
    }

    // With changes next to it that were not in the file yet: they may be what a rescue needs, so
    // they go along under the matching name, and both are as they were.
    CHECK_OK(db.Open(good, Steps(3)));
    CHECK_OK(db.Run("INSERT INTO career(id, name, begun) VALUES(2, 'Juni', 0)"));
    CopyWhileOpen(good, file);
    db.Close();
    Spoil(file, 12 * 4096, 4096);
    const std::string main = Bytes(file);
    const std::string wal = Bytes(folder / "computer.db-wal");
    result = db.Open(file, Steps(3));
    CHECK(result.ok() && OneLine(result));
    CHECK(db.IsNew());
    CHECK(Bytes(db.SetAsideAs()) == main);
    fs::path besides = db.SetAsideAs();
    besides += "-wal";
    CHECK(Bytes(besides) == wal);
    CHECK_EQ(One(db, "SELECT count(*) FROM career"), int64_t(0));
}

// The first hundred bytes of the file are SQLite's own notes, and the number of the last step is one of them. Whatever stands there: the
// file is used, or set aside and a new one started. Only what a later version of the plugin may have written is left alone.
TEST(store_whatever_the_header_says_it_can_be_written_to_again)
{
    const fs::path folder = Scratch(L"header");
    const fs::path file = folder / "computer.db";
    Db db;
    CHECK_OK(db.Open(file, Steps(3)));
    CHECK_OK(db.Run("INSERT INTO career(name, begun) VALUES('Trent', 0)"));
    db.Close();
    const std::string good = Bytes(file);
    int used = 0, aside = 0, later = 0;
    const auto look = [&](const std::string& bytes, const std::string& what) {
        Write(file, bytes);
        const uint32_t version = static_cast<unsigned char>(bytes[60]) << 24 | static_cast<unsigned char>(bytes[61]) << 16 | static_cast<unsigned char>(bytes[62]) << 8 |
                                 static_cast<unsigned char>(bytes[63]);
        const bool isLater = version > 3 && version <= 1003;
        Result result = db.Open(file, Steps(3));
        ++(result.status == Status::TooNew ? later : db.SetAsideAs().empty() ? used : aside);
        if (!db.SetAsideAs().empty()) {
            CHECK(Bytes(db.SetAsideAs()) == bytes);
            Remove(db.SetAsideAs());
        }
        if (isLater != (result.status == Status::TooNew))
            testing::Fail(__FILE__, __LINE__, what + ": " + store::StatusName(result.status) + ", " + result.text);
        if (result.ok())
            result = db.Run("INSERT INTO career(name, begun) VALUES('Juni', 0)");
        ++testing::g_checks;
        if (!result.ok() && !isLater)
            testing::Fail(__FILE__, __LINE__, what + ": " + store::StatusName(result.status) + ", " + result.text);
        db.Close();
        Remove(file);
    };
    for (size_t at = 0; at < 100; ++at)
        for (const int change : {1, 3, 0x80, 0xFF}) {
            std::string bytes = good;
            bytes[at] = static_cast<char>(bytes[at] ^ change);
            look(bytes, "byte " + std::to_string(at) + " ^ " + std::to_string(change));
        }
    const auto version = [&](int64_t number) {
        std::string bytes = good;
        for (int i = 0; i < 4; ++i)
            bytes[static_cast<size_t>(60 + i)] = static_cast<char>(number >> (24 - 8 * i) & 0xFF);
        look(bytes, "version " + std::to_string(number));
    };
    for (const int64_t number : {int64_t(0), int64_t(4), int64_t(1003), int64_t(1004), int64_t(99999), int64_t(0x7FFFFFFF), int64_t(0x80000000), int64_t(0xFFFFFFFF)})
        version(number);
    std::printf("    %d used, %d set aside, %d left to a later version\n", used, aside, later);
    CHECK_EQ(Names(folder), std::string());
}

// A part of the file cannot be read just now, whichever it is: that says nothing about what is in it. It stays, and can be used the next time.
TEST(store_a_part_that_cannot_be_read_just_now_is_no_damage)
{
    const fs::path folder = Scratch(L"bad-read");
    const fs::path source = Scratch(L"bad-read-source") / "good.db";
    const fs::path file = folder / "computer.db";
    fs::path wal = file;
    wal += "-wal";
    Db db;
    CHECK_OK(db.Open(source, Steps(3)));
    Fill(db, 60);
    db.Close();
    const std::string closed = Bytes(source);
    CHECK_OK(db.Open(source, Steps(3)));
    CHECK_OK(db.Run("INSERT INTO career(id, name, begun) VALUES(2, 'Juni', 0); UPDATE standing SET value = value + 1"));
    CopyWhileOpen(source, file);
    const std::string open = Bytes(file), waiting = Bytes(wal);  // as it is when the game was ended in the middle
    db.Close();

    const BadRead layer;
    int failures = 0, went = 0;
    for (const bool withWaiting : {false, true})
        for (const int error : {23, 33})  // a disk that has trouble, and a part another program has locked
            for (int good = 0;; ++good) {
                Write(file, withWaiting ? open : closed);
                Write(wal, withWaiting ? waiting : std::string());
                BadRead::error = error;
                BadRead::failed = 0;
                BadRead::left = good;
                const Result result = db.Open(file, Steps(3));
                BadRead::left = -1;
                const bool failed = BadRead::failed != 0;
                const bool isNew = db.IsNew();
                db.Close();
                ++testing::g_checks;
                if (isNew || Names(folder).find("damaged") != std::string::npos || !(result.ok() ? result.text.empty() : failed && result.status == (error == 33 ? Status::Locked : Status::DiskError)))
                    testing::Fail(__FILE__, __LINE__, "read " + std::to_string(good) + " fails: " + store::StatusName(result.status) + ", " + result.text + "; there is " + Names(folder));
                CHECK_OK(db.Open(file, Steps(3)));
                CHECK(!db.IsNew());
                CHECK_EQ(One(db, "SELECT count(*) FROM standing"), int64_t(2400));
                CHECK_EQ(One(db, "SELECT count(*) FROM career"), int64_t(withWaiting ? 2 : 1));
                db.Close();
                failures += failed;
                went += failed && result.ok();
                if (!failed)
                    break;
            }
    CHECK(failures > 100);
    std::printf("    %d reads failed; %d times it could be opened all the same\n", failures, went);
}

// The same with a part that is really locked. (Windows lets others read and write the rest.)
TEST(store_a_part_another_program_has_locked_is_no_damage)
{
    const ShortWaits quick;
    const fs::path folder = Scratch(L"part-locked");
    const fs::path file = folder / "computer.db";
    Db db;
    CHECK_OK(db.Open(file, Steps(3)));
    Fill(db, 20);
    db.Close();
    const std::string before = Bytes(file);
    const int pages = static_cast<int>(before.size() / 4096);
    CHECK(pages > 10);
    for (int page = 0; page < pages; ++page) {
        const HANDLE other = CreateFileW(file.c_str(), GENERIC_READ, FILE_SHARE_READ | FILE_SHARE_WRITE | FILE_SHARE_DELETE, nullptr, OPEN_EXISTING, 0, nullptr);
        CHECK(LockFile(other, static_cast<DWORD>(page) * 4096, 0, 4096, 0) != 0);
        CHECK_FAILS(db.Open(file, Steps(3)), Status::Locked);
        CHECK(!db.IsOpen());
        CloseHandle(other);
        CHECK_EQ(Names(folder), std::string("computer.db"));
        CHECK(Bytes(file) == before);
        CHECK_OK(db.Open(file, Steps(3)));
        CHECK_EQ(One(db, "SELECT count(*) FROM standing"), int64_t(800));
        db.Close();
    }

    // Damaged as well: once the lock is gone, that is found.
    Spoil(file, 10 * 4096, 4096);
    const HANDLE other = CreateFileW(file.c_str(), GENERIC_READ, FILE_SHARE_READ | FILE_SHARE_WRITE | FILE_SHARE_DELETE, nullptr, OPEN_EXISTING, 0, nullptr);
    CHECK(LockFile(other, 0, 0, 4096, 0) != 0);
    CHECK_FAILS(db.Open(file, Steps(3)), Status::Locked);
    CloseHandle(other);
    const Result result = db.Open(file, Steps(3));
    CHECK(result.ok() && db.IsNew() && !db.SetAsideAs().empty());
}

// Whose fault it is that statements fail on a file that opens.
TEST(store_says_whether_the_file_is_to_blame)
{
    const fs::path folder = Scratch(L"to-blame");
    const fs::path file = folder / "computer.db", good = folder / "good.db";
    Db db;
    CHECK_OK(db.Open(good, Steps(3)));
    Fill(db, 20);
    db.Close();
    const auto changed = [&](const char* sql) {
        Copy(good, file);
        sqlite3* raw = nullptr;
        CHECK_EQ(sqlite3_open(file.string().c_str(), &raw), SQLITE_OK);
        CHECK_EQ(sqlite3_exec(raw, sql, nullptr, nullptr, nullptr), SQLITE_OK);
        sqlite3_close(raw);
        const std::string before = Bytes(file);
        const Result found = store::Examine(file, Steps(3));
        CHECK(Bytes(file) == before);  // it was only looked at
        CHECK_EQ(Names(folder), std::string("computer.db good.db"));
        return found;
    };
    // Not to blame: as it was made; with a table and a view of somebody else's; with what SQLite keeps for itself; at an earlier step.
    CHECK_OK(changed("SELECT 1"));
    CHECK_OK(changed("CREATE TABLE mine(x); CREATE INDEX mine_x ON mine(x); CREATE VIEW all_of_it AS SELECT * FROM mine"));
    CHECK_OK(changed("ANALYZE"));
    CHECK_OK(changed("DELETE FROM career; DELETE FROM snapshot; DELETE FROM standing; DELETE FROM event"));
    Remove(file);
    CHECK_OK(db.Open(file, Steps(2)));
    db.Close();
    CHECK_OK(store::Examine(file, Steps(3)));
    CHECK(Bytes(file).size() < Bytes(good).size());
    // To blame.
    for (const char* sql : {"ALTER TABLE event RENAME TO events", "ALTER TABLE event RENAME COLUMN note TO text", "ALTER TABLE event ADD COLUMN more", "DROP TABLE event",
                            "CREATE TRIGGER no BEFORE INSERT ON event BEGIN SELECT RAISE(ABORT, 'no'); END", "CREATE UNIQUE INDEX once ON event(note, id)", "DROP INDEX event_by_snapshot",
                            "PRAGMA foreign_keys = OFF; DELETE FROM snapshot WHERE id = 7", "PRAGMA foreign_keys = OFF; ALTER TABLE event RENAME TO kept; CREATE VIEW event AS SELECT * FROM kept",
                            "PRAGMA user_version = -1", "PRAGMA user_version = 0", "PRAGMA user_version = 2"})
        CHECK_FAILS(changed(sql), Status::Damaged);
    CHECK_FAILS(changed("PRAGMA user_version = 4"), Status::TooNew);
    Copy(good, file);
    Spoil(file, 10 * 4096, 4096);
    CHECK_FAILS(store::Examine(file, Steps(3)), Status::Damaged);
    Write(file, "no database");
    CHECK_FAILS(store::Examine(file, Steps(3)), Status::Damaged);
    // Nobody can say.
    const HANDLE holder = CreateFileW(file.c_str(), GENERIC_READ, 0, nullptr, OPEN_EXISTING, 0, nullptr);
    CHECK_FAILS(store::Examine(file, Steps(3)), Status::Locked);
    CloseHandle(holder);
    Remove(file);
    CHECK_FAILS(store::Examine(file, Steps(3)), Status::NoAccess);
    CHECK_EQ(Names(folder), std::string("good.db"));  // and none was made
}

TEST(store_that_is_damaged_and_in_use_stays_where_it_is)
{
    const fs::path folder = Scratch(L"damaged-in-use");
    const fs::path file = folder / "computer.db";
    Write(file, "no database");
    HANDLE holder = CreateFileW(file.c_str(), GENERIC_READ, FILE_SHARE_READ | FILE_SHARE_WRITE, nullptr, OPEN_EXISTING, 0, nullptr);
    CHECK(holder != INVALID_HANDLE_VALUE);
    Db db;
    const Result result = db.Open(file, Steps(3));
    CloseHandle(holder);
    CHECK_FAILS(result, Status::Damaged);
    CHECK(result.text.find("stays where it is") != std::string::npos);
    CHECK(!db.IsOpen());
    CHECK_EQ(Names(folder), std::string("computer.db"));
    CHECK_EQ(Bytes(file), std::string("no database"));

    // With changes waiting next to it: if the one cannot go, the other does not go either.
    const fs::path good = folder / "good.db";
    CHECK_OK(db.Open(good, Steps(3)));
    Fill(db, 60);
    db.Close();
    CHECK_OK(db.Open(good, Steps(3)));
    CHECK_OK(db.Run("INSERT INTO career(id, name, begun) VALUES(2, 'Juni', 0)"));
    CopyWhileOpen(good, file);
    db.Close();
    Remove(good);
    Spoil(file, 12 * 4096, 4096);
    const std::string main = Bytes(file);
    const std::string wal = Bytes(folder / "computer.db-wal");
    holder = CreateFileW(file.c_str(), GENERIC_READ, FILE_SHARE_READ | FILE_SHARE_WRITE, nullptr, OPEN_EXISTING, 0, nullptr);
    CHECK_FAILS(db.Open(file, Steps(3)), Status::Damaged);
    CloseHandle(holder);
    CHECK(Bytes(file) == main && Bytes(folder / "computer.db-wal") == wal);
    CHECK_EQ(Names(folder).find("damaged"), std::string::npos);
}

TEST(store_damaged_while_in_use_is_reported_and_can_be_set_aside)
{
    const fs::path folder = Scratch(L"damaged-later");
    const fs::path file = folder / "computer.db";
    Db db;
    CHECK_OK(db.Open(file, Steps(3)));
    Fill(db, 200);
    db.Close();
    Spoil(file, 20 * 4096, 30 * 4096);
    store::Options unchecked;
    unchecked.check = false;
    CHECK_OK(db.Open(file, Steps(3), unchecked));  // nobody looked
    Statement all;
    Result result = all.Prepare(db, "SELECT sum(value) FROM standing");
    all.Start();
    while (all.Next()) {}
    CHECK_FAILS(all.Outcome(), Status::Damaged);
    CHECK(all.Outcome().text.find("computer.db") != std::string::npos);

    db.Close();
    fs::path movedTo;
    CHECK_OK(store::SetAside(file, &movedTo));
    CHECK_EQ(movedTo.filename().string(), "computer.db.damaged-" + Today());
    CHECK_EQ(Names(folder), movedTo.filename().string());
    CHECK_FAILS(store::SetAside(file, &movedTo), Status::NoAccess);  // there is nothing there now
    CHECK_OK(db.Open(file, Steps(3)));
    CHECK(db.IsNew());
}

TEST(store_from_a_newer_version_is_refused_and_left_as_it_is)
{
    const fs::path folder = Scratch(L"newer");
    const fs::path file = folder / "computer.db";
    std::vector<Step> later = Steps(3);
    later.push_back({4, "CREATE TABLE later(x)"});
    Db db;
    CHECK_OK(db.Open(file, later));
    Fill(db, 3);
    db.Close();
    const std::string before = Bytes(file);
    std::error_code ec;
    const fs::file_time_type written = fs::last_write_time(file, ec);
    Result result = db.Open(file, Steps(3));
    CHECK_FAILS(result, Status::TooNew);
    CHECK(result.text.find("4") != std::string::npos && result.text.find("3") != std::string::npos);
    CHECK(!db.IsOpen());
    CHECK(Bytes(file) == before);
    CHECK(fs::last_write_time(file, ec) == written && !ec);
    CHECK_EQ(Names(folder), std::string("computer.db"));

    // The newer version's last act may still be waiting next to the file: here step 5, while the
    // file itself says 4. What counts is the two together, and neither may change.
    later.push_back({5, "CREATE TABLE last(x)"});
    CHECK_OK(db.Open(file, later));
    const fs::path other = folder / "other.db";
    CopyWhileOpen(file, other);
    db.Close();
    const std::string main = Bytes(other), wal = Bytes(folder / "other.db-wal");
    CHECK_FAILS(db.Open(other, std::vector<Step>(later.begin(), later.begin() + 4)), Status::TooNew);
    CHECK(Bytes(other) == main);
    CHECK(Bytes(folder / "other.db-wal") == wal);
    CHECK_OK(db.Open(other, later));  // the version it belongs to still finds everything
    CHECK_EQ(One(db, "SELECT count(*) FROM last"), int64_t(0));
    CHECK_EQ(One(db, "SELECT count(*) FROM snapshot"), int64_t(3));
}

TEST(store_that_somebody_else_is_writing_is_locked_not_broken)
{
    const fs::path folder = Scratch(L"locked");
    const fs::path file = folder / "computer.db";
    store::Options soon;
    soon.waitMs = 100;
    Db first, second;
    CHECK_OK(first.Open(file, Steps(2)));
    {
        Transaction writing(first);
        CHECK_OK(first.Run("INSERT INTO career(name, begun) VALUES('Trent', 0)"));
        const auto start = std::chrono::steady_clock::now();
        CHECK_FAILS(second.Open(file, Steps(3), soon), Status::Locked);  // it has a step to run
        CHECK(Milliseconds(start) > 90 && Milliseconds(start) < 2000);   // it waited, and not for ever
        CHECK_OK(second.Open(file, Steps(2), soon));                     // it has none: it can read
        CHECK_EQ(One(second, "SELECT count(*) FROM career"), int64_t(0));
        {
            Transaction also(second);
            Statement add;
            add.Prepare(second, "INSERT INTO career(name, begun) VALUES('King', 0)");
            CHECK_FAILS(add.Run(), Status::Locked);  // not begun, so nothing in it may run on its own
            CHECK_FAILS(also.Commit(), Status::Locked);
        }
        {
            Transaction nothing(second);  // refused when it begins, not at its first write
            CHECK_FAILS(nothing.Commit(), Status::Locked);
        }
        const Result alone = second.Run("INSERT INTO career(name, begun) VALUES('King', 0)");
        CHECK_FAILS(alone, Status::Locked);
        CHECK(alone.text.find("second copy of the game") != std::string::npos);
        CHECK_OK(writing.Commit());
    }
    CHECK_OK(second.Run("INSERT INTO career(name, begun) VALUES('King', 0)"));  // tried again: now it works
    CHECK_EQ(One(first, "SELECT count(*) FROM career"), int64_t(2));
    first.Close();
    second.Close();

    // Held shut by a program that shares it with nobody (a backup, a virus scanner).
    const HANDLE holder = CreateFileW(file.c_str(), GENERIC_READ, 0, nullptr, OPEN_EXISTING, 0, nullptr);
    CHECK(holder != INVALID_HANDLE_VALUE);
    CHECK_FAILS(first.Open(file, Steps(3), soon), Status::Locked);
    CloseHandle(holder);
    CHECK_OK(first.Open(file, Steps(3), soon));
    CHECK_EQ(One(first, "SELECT count(*) FROM career"), int64_t(2));
    CHECK_EQ(Names(folder).find("damaged"), std::string::npos);
}

// ------------------------------------------------------------------------------------------------
// How SQLite was built, and how long things take
// ------------------------------------------------------------------------------------------------

TEST(store_sqlite_is_the_build_the_readme_describes)
{
    CHECK_EQ(std::string(sqlite3_libversion()), std::string("3.55.0"));
    CHECK_EQ(std::string(SQLITE_VERSION), std::string(sqlite3_libversion()));
    CHECK_EQ(sqlite3_threadsafe(), 2);
    const char* const options[] = {"THREADSAFE=2", "DQS=0", "TEMP_STORE=3", "MAX_MMAP_SIZE=0", "OMIT_LOAD_EXTENSION", "OMIT_SHARED_CACHE"};
    for (const char* option : options)
        CHECK(sqlite3_compileoption_used(option) == 1);

    Db db;
    CHECK_OK(db.Open(Scratch(L"settings") / "computer.db", Steps(3)));
    CHECK_EQ(One(db, "PRAGMA synchronous"), int64_t(2));  // 2 is FULL
    CHECK_EQ(One(db, "PRAGMA foreign_keys"), int64_t(1));
    CHECK_EQ(One(db, "PRAGMA trusted_schema"), int64_t(0));
    Statement mode;
    CHECK_OK(mode.Prepare(db, "PRAGMA journal_mode"));
    mode.Start();
    CHECK(mode.Next() && mode.Text(0) == "wal");
}

TEST(store_is_quick_enough_for_a_background_thread)
{
    using Clock = std::chrono::steady_clock;
    const fs::path file = Scratch(L"speed") / "computer.db";
    Db db;
    auto start = Clock::now();
    CHECK_OK(db.Open(file, Steps(2)));
    const double created = Milliseconds(start);

    start = Clock::now();
    Fill(db, 1000);  // 1,000 snapshots, 40,000 standings, 4,000 events
    const double filled = Milliseconds(start);

    Statement event;
    CHECK_OK(event.Prepare(db, "INSERT INTO event(snapshot, kind, amount, note) VALUES(?, ?, ?, ?)"));
    std::vector<double> thousand, single;
    for (int round = 0; round < 9; ++round) {
        start = Clock::now();
        Transaction all(db);
        for (int i = 0; i < 1000; ++i)
            event.Run(1 + i, 5, i, "Bought 35 H-Fuel at Battleship Essex, about 1,640");
        CHECK_OK(all.Commit());
        thousand.push_back(Milliseconds(start));
        start = Clock::now();
        CHECK_OK(event.Run(1, 6, round, "Docked at Mactan Base"));
        single.push_back(Milliseconds(start));
    }
    std::sort(thousand.begin(), thousand.end());
    std::sort(single.begin(), single.end());

    start = Clock::now();
    db.Close();
    const double closed = Milliseconds(start);
    const double megabytes = static_cast<double>(Size(file)) / (1024 * 1024);

    store::Options unchecked;
    unchecked.check = false;
    start = Clock::now();
    CHECK_OK(db.Open(file, Steps(2), unchecked));
    const double openedUnchecked = Milliseconds(start);
    db.Close();
    start = Clock::now();
    CHECK_OK(db.Open(file, Steps(2)));
    const double opened = Milliseconds(start);
    db.Close();
    start = Clock::now();
    CHECK_OK(db.Open(file, Steps(3)));  // fills a new column of 1,000 rows from 13,000 others and makes an index
    const double migrated = Milliseconds(start);

    CHECK_EQ(One(db, "SELECT count(*) FROM event"), int64_t(4000 + 9 * 1001));
    CHECK_EQ(One(db, "SELECT count(*) FROM standing"), int64_t(40000));
    std::printf("    %.1f MB: new file %.1f ms, filled %.0f ms, 1,000 rows in one transaction %.1f ms (slowest %.1f), one row %.1f ms\n",
                megabytes, created, filled, thousand[4], thousand[8], single[4]);
    std::printf("    closing %.1f ms, opening %.1f ms (of which the damage check %.1f), opening with a step to run %.1f ms\n",
                closed, opened, opened - openedUnchecked, migrated);
    CHECK(opened < 2000 && migrated < 5000 && thousand[4] < 1000);  // far off what it takes: only a disaster fails here
}
