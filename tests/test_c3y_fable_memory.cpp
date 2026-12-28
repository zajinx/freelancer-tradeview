// c3y-fable: the ship's memory after the second round of fixes, by the way the plugin itself goes (RememberIn, WorkOutHistory,
// RememberNewSaves), with kinds of damage to computer.db that the fixer's 600 files did not have; a good file that must
// stay where it is; setting aside that cannot be done; and the mark for a save that follows another against the clock.
// Every file here is made under the build folder.
#include "testing.h"

#include <windows.h>

#include <algorithm>
#include <chrono>
#include <cstdio>
#include <filesystem>
#include <fstream>
#include <iterator>
#include <map>
#include <memory>
#include <random>
#include <string>
#include <tuple>
#include <utility>
#include <vector>

#include "fixture_install.h"
#include "fixture_saves.h"
#include "fldata/index.h"
#include "fldata/lineage.h"
#include "fldata/snapshot.h"
#include "made_up_career.h"
#include "plugin/data/memory.h"
#include "plugin/data/remember.h"
#include "plugin/data/remembered.h"
#include "plugin_stand_ins.h"
#include "sqlite3.h"

namespace {

namespace fs = std::filesystem;
using tv::data::History;
using tv::data::Remembered;

constexpr uint64_t kSecond = 10000000ull, kHour = 3600 * kSecond;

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

std::string Bytes(const fs::path& path)
{
    std::ifstream in(path, std::ios::binary);
    return std::string(std::istreambuf_iterator<char>(in), std::istreambuf_iterator<char>());
}

bool Sql(const fs::path& file, const std::string& sql, std::string* error = nullptr)
{
    sqlite3* db = nullptr;
    bool done = sqlite3_open(file.string().c_str(), &db) == SQLITE_OK;
    sqlite3_exec(db, "PRAGMA foreign_keys = OFF", nullptr, nullptr, nullptr);
    char* message = nullptr;
    done = done && sqlite3_exec(db, sql.c_str(), nullptr, nullptr, &message) == SQLITE_OK;
    if (message != nullptr && error != nullptr)
        *error = message;
    sqlite3_free(message);
    sqlite3_close(db);
    return done;
}

int LoggedWith(const std::string& what)
{
    int count = 0;
    for (const std::string& line : stand_ins::Logged())
        count += line.find(what) != std::string::npos;
    return count;
}

// A save folder and a folder for the plugin's memory, both empty and of one trial alone.
struct Desk {
    explicit Desk(const std::string& name)
    {
        const fs::path root = MiniInstall() / "scratch" / "c3y-fable" / name;
        std::error_code ec;
        for (fs::recursive_directory_iterator it(root, ec), end; !ec && it != end; it.increment(ec))
            SetFileAttributesW(it->path().c_str(), FILE_ATTRIBUTE_NORMAL);  // what an earlier run left read-only
        fs::remove_all(root, ec);
        saves = root / "saves";
        plugin = root / "plugin";
        fs::create_directories(saves, ec);
        fs::create_directories(plugin, ec);
        CHECK(fs::is_empty(saves, ec) && fs::is_empty(plugin, ec));
        stand_ins::Logged().clear();
        tv::data::RememberIn(plugin);
        tv::data::RetryMemoryAfter(std::chrono::milliseconds(0));
    }
    ~Desk()
    {
        tv::data::RememberIn(fs::path());
        tv::data::RetryMemoryAfter(tv::data::kRetryMemoryAfter);
    }
    void GameSaves(const char* fixture, const char* as, int ago = 5000) const
    {
        std::error_code ec;
        fs::copy_file(FixtureSaves() / fixture, saves / as, fs::copy_options::overwrite_existing, ec);
        CHECK(!ec);
        fs::last_write_time(saves / as, fs::file_time_type::clock::now() - std::chrono::milliseconds(ago), ec);
        CHECK(!ec);
    }
    // Three saves that stay, and an autosave written over twice: six saves, four files.
    void Evening() const
    {
        GameSaves("log-1.fl", "Save1a01.fl");
        GameSaves("log-2.fl", "Save1a02.fl");
        GameSaves("log-3.fl", "Save1a03.fl");
        for (const char* autosave : {"log-now.fl", "log-later.fl", "log-last.fl"}) {
            GameSaves(autosave, "AutoSave.fl");
            tv::data::RememberNewSaves(saves);
        }
    }
    void StartAgain() const { tv::data::RememberIn(plugin); }
    fs::path File() const { return plugin / "computer.db"; }
    std::vector<std::string> Files() const
    {
        std::vector<std::string> names;
        std::error_code ec;
        for (fs::directory_iterator it(plugin, ec), end; !ec && it != end; it.increment(ec))
            names.push_back(it->path().filename().string());
        std::sort(names.begin(), names.end());
        return names;
    }
    int SetAside() const
    {
        int count = 0;
        for (const std::string& name : Files())
            count += name.find("computer.db.damaged-") == 0 && name.find("-wal") == std::string::npos && name.find("-journal") == std::string::npos;
        return count;
    }
    fs::path saves, plugin;
};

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
End Attempt(void (*work)(void*), void* data, DWORD milliseconds = 30000)
{
    Job* const job = new Job{work, data};
    const HANDLE thread = CreateThread(nullptr, 0, &RunJob, job, 0, nullptr);
    if (thread == nullptr)
        return End::Fault;
    if (WaitForSingleObject(thread, milliseconds) == WAIT_TIMEOUT) {
        SuspendThread(thread);
        return End::StillRunning;
    }
    CloseHandle(thread);
    return job->fault ? End::Fault : End::Done;
}

struct Use {
    const fs::path* saves = nullptr;
    bool taken = false;
};
void MakeTheHistory(void* data) { tv::data::WorkOutHistory(Mini(), *static_cast<Use*>(data)->saves); }
void LookForNewSaves(void* data)
{
    Use* const use = static_cast<Use*>(data);
    use->taken = tv::data::RememberNewSaves(*use->saves);
}

// One kind of damage: SQL run on the closed file, or something done to the file itself.
struct Kind {
    const char* name;
    const char* sql;                    // null: `change` is run
    void (*change)(const Desk& desk);
    bool harmless;                      // nothing is lost by it: all six saves must still be there, and the file where it was
};

void GarbageWal(const Desk& desk) { std::ofstream(desk.File().string() + "-wal", std::ios::binary) << std::string(40000, '\x5a'); }
void GarbageShm(const Desk& desk) { std::ofstream(desk.File().string() + "-shm", std::ios::binary) << std::string(32768, '\x5a'); }
void GarbageJournal(const Desk& desk) { std::ofstream(desk.File().string() + "-journal", std::ios::binary) << std::string(5000, '\x5a'); }
void NoBytesAtAll(const Desk& desk) { std::ofstream(desk.File(), std::ios::binary | std::ios::trunc); }
void OnePage(const Desk& desk)
{
    const std::string bytes = Bytes(desk.File());
    std::ofstream(desk.File(), std::ios::binary | std::ios::trunc) << bytes.substr(0, 4096);
}
void LastPageGone(const Desk& desk)
{
    const std::string bytes = Bytes(desk.File());
    std::ofstream(desk.File(), std::ios::binary | std::ios::trunc) << bytes.substr(0, bytes.size() - 4096);
}
void AnotherProgramsFile(const Desk& desk)
{
    std::error_code ec;
    fs::remove(desk.File(), ec);
    CHECK(Sql(desk.File(), "CREATE TABLE save(id INTEGER PRIMARY KEY, name TEXT); INSERT INTO save VALUES(1, 'x'); PRAGMA user_version = 1"));
}
void NoTables(const Desk& desk)
{
    std::error_code ec;
    fs::remove(desk.File(), ec);
    CHECK(Sql(desk.File(), "PRAGMA user_version = 1; CREATE TABLE other(x); DROP TABLE other"));
}

const Kind kKinds[] = {
    {"nothing", "SELECT 1", nullptr, true},
    {"an index more", "CREATE INDEX more ON save(saved_at)", nullptr, true},
    {"a table more", "CREATE TABLE notes(x); INSERT INTO notes VALUES('mine')", nullptr, true},
    {"a column more", "ALTER TABLE save ADD COLUMN more TEXT", nullptr, true},
    {"tidied with VACUUM", "VACUUM", nullptr, true},
    {"not kept in WAL mode", "PRAGMA journal_mode = DELETE", nullptr, true},
    {"a -wal file of something else", nullptr, &GarbageWal, true},
    {"a -shm file of something else", nullptr, &GarbageShm, true},
    {"a -journal file of something else", nullptr, &GarbageJournal, true},
    {"a row numbered below zero", "UPDATE save SET id = -5 WHERE id = 3; UPDATE save_bytes SET save = -5 WHERE save = 3; UPDATE save SET parent = -5 WHERE parent = 3; "
                                  "UPDATE save SET base = -5 WHERE base = 3",
     nullptr, false},
    {"a row numbered below zero, its bytes left", "UPDATE save SET id = -5 WHERE id = 3", nullptr, false},
    {"every row numbered below zero", "UPDATE save SET id = -id - 100; UPDATE save_bytes SET save = -save - 100; UPDATE save SET parent = -parent - 100 WHERE parent IS NOT NULL; "
                                      "UPDATE save SET base = -base - 100 WHERE base IS NOT NULL",
     nullptr, false},
    {"the rows numbered -6 to -1", "UPDATE save SET id = id - 7; UPDATE save_bytes SET save = save - 7; UPDATE save SET parent = parent - 7 WHERE parent IS NOT NULL; "
                                   "UPDATE save SET base = base - 7 WHERE base IS NOT NULL",
     nullptr, false},
    {"a row with the least number there is", "UPDATE save SET id = -9223372036854775808 WHERE id = 1; UPDATE save_bytes SET save = -9223372036854775808 WHERE save = 1; "
                                             "UPDATE save SET parent = -9223372036854775808 WHERE parent = 1; UPDATE save SET base = -9223372036854775808 WHERE base = 1",
     nullptr, false},
    {"a save's content another number", "UPDATE save SET content = content + 1 WHERE id = 2", nullptr, false},
    {"every save's content another number", "UPDATE save SET content = content + 1000", nullptr, false},
    {"the bytes of two saves changed over", "UPDATE save_bytes SET save = 1000 WHERE save = 2; UPDATE save_bytes SET save = 2 WHERE save = 3; UPDATE save_bytes SET save = 3 WHERE save = 1000",
     nullptr, false},
    {"bytes of saves that are not there", "INSERT INTO save_bytes(save, bytes) VALUES(7, x'00'); INSERT INTO save_bytes(save, bytes) VALUES(8, zeroblob(100)); "
                                          "INSERT INTO save_bytes(save, bytes) VALUES(9, x'')",
     nullptr, false},
    {"all bytes gone", "DELETE FROM save_bytes", nullptr, false},
    {"the table of the bytes gone", "DROP TABLE save_bytes", nullptr, false},
    {"the list a view", "ALTER TABLE save RENAME TO kept; CREATE VIEW save AS SELECT * FROM kept", nullptr, false},
    {"the version put back to 0", "PRAGMA user_version = 0", nullptr, false},
    {"a rule that lets in one new AutoSave only", "CREATE UNIQUE INDEX once ON save(file) WHERE file = 'AutoSave.fl' AND id > 6", nullptr, false},
    {"a rule that lets in no new save", "CREATE TRIGGER none BEFORE INSERT ON save BEGIN SELECT RAISE(ABORT, 'no more'); END", nullptr, false},
    {"names that are no text", "UPDATE save SET file = x'ff00fe', pilot = x'c328', system = x'00', docked_at = 7, title = 1.5", nullptr, false},
    {"times at the end of all time", "UPDATE save SET taken = 9223372036854775807, written = 9223372036854775807, saved_at = 9223372036854775807", nullptr, false},
    {"times before all time", "UPDATE save SET taken = -9223372036854775808, written = -9223372036854775808, saved_at = -9223372036854775808", nullptr, false},
    {"two rows of one file", "UPDATE save SET file = 'AutoSave.fl', written = (SELECT written FROM save WHERE id = 6), size = (SELECT size FROM save WHERE id = 6) WHERE id = 5",
     nullptr, false},
    {"no bytes at all", nullptr, &NoBytesAtAll, false},
    {"only its first page", nullptr, &OnePage, false},
    {"its last page gone", nullptr, &LastPageGone, false},
    {"another program's file of that name", nullptr, &AnotherProgramsFile, false},
    {"a file without tables", nullptr, &NoTables, false},
};

// Kinds after which, as the product is, nothing is remembered any more.
const Kind kKindsThatStopIt[] = {
    // The four bytes of the version in the file's head, damaged: any number but 0 and 1 is taken for a newer version's.
    {"a version below zero", "PRAGMA user_version = -3", nullptr, false},
    {"a version that is no version", "PRAGMA user_version = 1073741825", nullptr, false},
    // Made up, and no damage anybody will meet: what is written is gone again at once.
    {"new bytes thrown away as they come", "CREATE TRIGGER gone AFTER INSERT ON save_bytes BEGIN DELETE FROM save_bytes WHERE save = NEW.save; END", nullptr, false},
};

bool Has(const History& history, const char* fixture)
{
    fl::Snapshot save;
    std::string error;
    if (!fl::LoadSnapshot(FixtureSaves() / fixture, &save, &error))
        return false;
    for (const History::Moment& moment : history.moments)
        if (moment.savedAt == save.savedAt && moment.secondsPlayed == save.pilot.secondsPlayed)
            return true;
    return false;
}

std::string Today()
{
    SYSTEMTIME now;
    GetLocalTime(&now);
    char day[40];
    std::snprintf(day, sizeof(day), "%04u-%02u-%02u", now.wYear, now.wMonth, now.wDay);
    return day;
}

// One kind: an evening of saves is remembered, the file is changed, the game is started again, saves twice more, and is started
// once more. The rule: whatever the file holds, the memory either reads it right or sets it aside and starts afresh; it never
// hangs, and never stops remembering without a word. And a file that is good stays where it is.
void Try(const Kind& kind, const std::string& folder)
{
    const Desk desk(folder);
    desk.Evening();
    Use use{&desk.saves};
    CHECK(Attempt(&MakeTheHistory, &use) == End::Done);
    CHECK_EQ(tv::data::GetHistory()->moments.size(), size_t(6));
    CHECK_EQ(desk.SetAside(), 0);
    std::string error;
    if (kind.sql != nullptr) {
        const bool done = Sql(desk.File(), kind.sql, &error);
        CHECK(done);
        if (!done) {
            std::printf("    %-42s could not be done to the file: %s\n", kind.name, error.c_str());
            return;
        }
    } else {
        kind.change(desk);
    }
    const std::string damaged = Bytes(desk.File());

    // The game is started again.
    desk.StartAgain();
    stand_ins::Logged().clear();
    End end = Attempt(&MakeTheHistory, &use);
    CHECK(end == End::Done);
    if (end != End::Done) {
        std::printf("    %-42s %s\n", kind.name, end == End::Fault ? "FAULT" : "DOES NOT END");
        return;
    }
    std::shared_ptr<const History> history = tv::data::GetHistory();
    const size_t first = history->moments.size();
    const bool usedAtFirst = history->source == History::Source::Database;
    const int aside = desk.SetAside();

    // The game goes on saving: the autosave is written over twice.
    bool allTaken = true;
    for (const char* autosave : {"past/a3-ambush.fl", "past/a5-gamma.fl"}) {
        desk.GameSaves(autosave, "AutoSave.fl");
        end = Attempt(&LookForNewSaves, &use);
        CHECK(end == End::Done);
        allTaken = allTaken && end == End::Done && use.taken;
    }
    // And is started once more.
    desk.StartAgain();
    end = Attempt(&MakeTheHistory, &use);
    CHECK(end == End::Done);
    if (end != End::Done)
        return;
    history = tv::data::GetHistory();
    const size_t later = history->moments.size();
    const bool used = history->source == History::Source::Database;
    const int asideInTheEnd = desk.SetAside();
    const bool hasNewest = Has(*history, "past/a5-gamma.fl"), hasOverwritten = Has(*history, "past/a3-ambush.fl");
    std::printf("    %-42s %zu saves, then %zu%s%s%s%s%s%s\n", kind.name, first, later, usedAtFirst ? "" : "; NOT USED at first", used ? "" : "; NOT USED in the end",
                aside > 0 ? "; set aside" : asideInTheEnd > 0 ? "; set aside at the first new save" : "", allTaken ? "" : "; a new save NOT TAKEN IN",
                hasNewest ? "" : "; the save in the folder is NOT IN THE HISTORY", hasOverwritten ? "" : "; the save written over is NOT REMEMBERED");
    const std::string path = desk.plugin.string() + "\\";
    int lines = 0;
    for (std::string line : stand_ins::Logged()) {
        if (line.find("data: memory: ") == std::string::npos || line.find(" remembered") != std::string::npos || lines >= 3)
            continue;
        for (size_t at = line.find(path); at != std::string::npos; at = line.find(path))
            line.erase(at, path.size());
        std::printf("        %s\n", line.substr(0, 260).c_str());
        ++lines;
    }

    // It is in use, or it has said why not.
    CHECK(usedAtFirst || LoggedWith("data: memory: ") > 0);
    CHECK(used);
    // What the folder holds is there, and what the game wrote over since is remembered.
    CHECK(first >= 4);
    CHECK(allTaken);
    CHECK(hasNewest);
    // Unless the file was set aside while the game ran: what was remembered until then is in the file that was moved, and only there.
    CHECK(hasOverwritten || asideInTheEnd > aside);
    // Nothing is deleted: the file is where it was, or beside it under its new name, once.
    CHECK(asideInTheEnd <= 1);
    if (asideInTheEnd == 1)
        for (const std::string& name : desk.Files())
            if (name.find("computer.db.damaged-") == 0 && name.find("-wal") == std::string::npos && name.find("-journal") == std::string::npos && name.find("-shm") == std::string::npos)
                CHECK(Bytes(desk.plugin / name).size() >= damaged.size());
    if (kind.harmless) {
        CHECK_EQ(asideInTheEnd, 0);
        CHECK_EQ(first, size_t(6));
        CHECK_EQ(later, size_t(8));
    }
}

}  // namespace

TEST(c3y_memory_whatever_the_file_holds)
{
    int number = 0;
    for (const Kind& kind : kKinds)
        Try(kind, "kind-" + std::to_string(++number));
}

// FAILS, on purpose: these are the kinds I found after which the memory is not used again and the file stays where it is.
TEST(c3y_memory_kinds_after_which_nothing_is_remembered)
{
    int number = 0;
    for (const Kind& kind : kKindsThatStopIt)
        Try(kind, "stops-" + std::to_string(++number));
}

// Setting aside that cannot be done: the names are taken, all of them; somebody holds the file. Nothing is written over, nothing
// deleted, it does not hang, and it says so.
TEST(c3y_memory_setting_aside_that_cannot_be_done)
{
    const std::string name = "computer.db.damaged-" + Today();
    // Some names are taken, by files and by a folder: the next free one is used, and those stay as they are.
    {
        const Desk desk("aside-some-taken");
        desk.Evening();
        std::ofstream(desk.plugin / name, std::ios::binary) << "mine";
        std::ofstream(desk.plugin / (name + "-2"), std::ios::binary) << "mine too";
        std::error_code ec;
        fs::create_directories(desk.plugin / (name + "-3"), ec);
        std::ofstream(desk.plugin / (name + "-4-wal"), std::ios::binary) << "a wal";
        std::ofstream(desk.File(), std::ios::binary | std::ios::trunc) << "this is no database, and never was one";
        desk.StartAgain();
        stand_ins::Logged().clear();
        Use use{&desk.saves};
        CHECK(Attempt(&MakeTheHistory, &use) == End::Done);
        CHECK(tv::data::GetHistory()->source == History::Source::Database);
        CHECK_EQ(tv::data::GetHistory()->moments.size(), size_t(4));
        CHECK_EQ(Bytes(desk.plugin / name), std::string("mine"));
        CHECK_EQ(Bytes(desk.plugin / (name + "-2")), std::string("mine too"));
        CHECK(fs::is_directory(desk.plugin / (name + "-3"), ec));
        CHECK_EQ(Bytes(desk.plugin / (name + "-4-wal")), std::string("a wal"));
        CHECK_EQ(Bytes(desk.plugin / (name + "-5")), std::string("this is no database, and never was one"));
    }
    // All of them are taken.
    {
        const Desk desk("aside-all-taken");
        desk.Evening();
        std::ofstream(desk.plugin / name, std::ios::binary) << "1";
        for (int i = 2; i < 1000; ++i)
            std::ofstream(desk.plugin / (name + "-" + std::to_string(i)), std::ios::binary) << i;
        const std::string broken = "this is no database, and never was one";
        std::ofstream(desk.File(), std::ios::binary | std::ios::trunc) << broken;
        desk.StartAgain();
        stand_ins::Logged().clear();
        Use use{&desk.saves};
        const auto started = std::chrono::steady_clock::now();
        CHECK(Attempt(&MakeTheHistory, &use) == End::Done);
        const double took = std::chrono::duration<double, std::milli>(std::chrono::steady_clock::now() - started).count();
        std::shared_ptr<const History> history = tv::data::GetHistory();
        std::printf("    every name taken: the history has %zu saves, made %s the memory, in %.0f ms\n", history->moments.size(),
                    history->source == History::Source::Database ? "with" : "without", took);
        for (const std::string& line : stand_ins::Logged())
            if (line.find("data: memory: ") != std::string::npos)
                std::printf("        %s\n", line.substr(0, 230).c_str());
        CHECK(history->source == History::Source::Saves);
        CHECK_EQ(history->moments.size(), size_t(4));
        CHECK_EQ(LoggedWith("it stays where it is"), 1);
        CHECK_EQ(LoggedWith("the history is made of the save folder alone"), 1);
        CHECK_EQ(Bytes(desk.File()), broken);
        CHECK_EQ(Bytes(desk.plugin / name), std::string("1"));
        CHECK_EQ(Bytes(desk.plugin / (name + "-999")), std::string("999"));
        CHECK_EQ(desk.Files().size(), size_t(1000));
        // Again and again, as the watch does: it is said once, and nothing is moved or made.
        for (int i = 0; i < 5; ++i) {
            desk.GameSaves(i % 2 == 0 ? "past/a3-ambush.fl" : "past/a5-gamma.fl", "AutoSave.fl");
            CHECK(Attempt(&LookForNewSaves, &use) == End::Done);
            CHECK(Attempt(&MakeTheHistory, &use) == End::Done);
        }
        CHECK_EQ(LoggedWith("it stays where it is"), 1);
        CHECK_EQ(desk.Files().size(), size_t(1000));
        CHECK_EQ(Bytes(desk.File()), broken);
    }
    // Another program holds the broken file and lets nobody rename it. Once it lets go, the file is set aside.
    {
        const Desk desk("aside-held");
        desk.Evening();
        const std::string broken = "this is no database, and never was one";
        std::ofstream(desk.File(), std::ios::binary | std::ios::trunc) << broken;
        const HANDLE holder = CreateFileW(desk.File().c_str(), GENERIC_READ, FILE_SHARE_READ | FILE_SHARE_WRITE, nullptr, OPEN_EXISTING, 0, nullptr);
        CHECK(holder != INVALID_HANDLE_VALUE);
        desk.StartAgain();
        stand_ins::Logged().clear();
        Use use{&desk.saves};
        const auto started = std::chrono::steady_clock::now();
        CHECK(Attempt(&MakeTheHistory, &use) == End::Done);
        const double took = std::chrono::duration<double, std::milli>(std::chrono::steady_clock::now() - started).count();
        std::shared_ptr<const History> history = tv::data::GetHistory();
        std::printf("    held by another program: the history has %zu saves, made %s the memory, in %.0f ms\n", history->moments.size(),
                    history->source == History::Source::Database ? "with" : "without", took);
        const std::string path = desk.plugin.string() + "\\";
        for (std::string line : stand_ins::Logged()) {
            if (line.find("data: memory: ") == std::string::npos)
                continue;
            for (size_t at = line.find(path); at != std::string::npos; at = line.find(path))
                line.erase(at, path.size());
            std::printf("        %s\n", line.substr(0, 300).c_str());
        }
        CHECK(history->source == History::Source::Saves);
        CHECK_EQ(history->moments.size(), size_t(4));
        CHECK_EQ(LoggedWith("the history is made of the save folder alone"), 1);
        for (int i = 0; i < 3; ++i) {
            desk.GameSaves(i % 2 == 0 ? "past/a3-ambush.fl" : "past/a5-gamma.fl", "AutoSave.fl");
            CHECK(Attempt(&LookForNewSaves, &use) == End::Done);
            CHECK(Attempt(&MakeTheHistory, &use) == End::Done);
        }
        CHECK_EQ(LoggedWith("the history is made of the save folder alone"), 1);
        CHECK_EQ(Bytes(desk.File()), broken);
        CHECK_EQ(desk.Files().size(), size_t(1));
        CloseHandle(holder);
        desk.GameSaves("past/a2-loaded.fl", "AutoSave.fl");
        CHECK(Attempt(&LookForNewSaves, &use) == End::Done);
        CHECK(Attempt(&MakeTheHistory, &use) == End::Done);
        history = tv::data::GetHistory();
        CHECK(history->source == History::Source::Database);
        CHECK_EQ(desk.SetAside(), 1);
        bool kept = false;
        for (const std::string& other : desk.Files())
            kept = kept || (other != "computer.db" && Bytes(desk.plugin / other) == broken);
        CHECK(kept);
    }
    // A file that SQLite reads and the plugin cannot use, read-only: it can be moved all the same, and the new one is used.
    {
        const Desk desk("aside-read-only");
        desk.Evening();
        CHECK(Sql(desk.File(), "DROP TABLE save_bytes"));
        const std::string before = Bytes(desk.File());
        SetFileAttributesW(desk.File().c_str(), FILE_ATTRIBUTE_READONLY);
        desk.StartAgain();
        stand_ins::Logged().clear();
        Use use{&desk.saves};
        CHECK(Attempt(&MakeTheHistory, &use) == End::Done);
        const std::shared_ptr<const History> history = tv::data::GetHistory();
        std::printf("    read-only and not usable: the history has %zu saves, made %s the memory; set aside: %d\n", history->moments.size(),
                    history->source == History::Source::Database ? "with" : "without", desk.SetAside());
        for (const std::string& line : stand_ins::Logged())
            if (line.find("data: memory: ") != std::string::npos)
                std::printf("        %s\n", line.substr(0, 230).c_str());
        CHECK_EQ(history->moments.size(), size_t(4));
        // Either way nothing of it is lost.
        bool kept = Bytes(desk.File()) == before;
        for (const std::string& file : desk.Files())
            kept = kept || Bytes(desk.plugin / file) == before;
        CHECK(kept);
        CHECK(history->source == History::Source::Database || LoggedWith("the history is made of the save folder alone") == 1);
        for (const std::string& file : desk.Files())
            SetFileAttributesW((desk.plugin / file).c_str(), FILE_ATTRIBUTE_NORMAL);
    }
}

// ------------------------------------------------------------------------------------------------
// The mark for a save that follows another against the clock
// ------------------------------------------------------------------------------------------------

namespace {

// Which saves are marked, by content, and whom each follows.
struct Links {
    std::map<uint64_t, uint64_t> parent;  // 0: none
    std::map<uint64_t, bool> against;
    int marked = 0;
};
Links LinksOf(const std::vector<fl::Snapshot>& list, const fl::Lineage& lineage)
{
    Links links;
    for (size_t i = 0; i < list.size(); ++i) {
        links.parent[list[i].content] = lineage.parent[i] >= 0 ? list[static_cast<size_t>(lineage.parent[i])].content : 0;
        links.against[list[i].content] = !lineage.againstClock.empty() && lineage.againstClock[i] != 0;
        links.marked += links.against[list[i].content];
    }
    return links;
}

std::vector<fl::Snapshot> InOrder(std::vector<fl::Snapshot> saves)
{
    std::sort(saves.begin(), saves.end(), [](const fl::Snapshot& a, const fl::Snapshot& b) {
        return std::tie(a.savedAt, a.pilot.secondsPlayed, a.file) < std::tie(b.savedAt, b.pilot.secondsPlayed, b.file);
    });
    return saves;
}

fs::path ScratchFile(const char* name)
{
    const fs::path folder = MiniInstall() / "scratch" / "c3y-fable" / name;
    std::error_code ec;
    fs::remove_all(folder, ec);
    fs::create_directories(folder, ec);
    return folder / "computer.db";
}

// As the game's own file, two hours east of Greenwich; seen being made, or found long after.
Remembered::Arrival Arriving(const fl::Snapshot& save, bool seen)
{
    Remembered::Arrival arrival;
    arrival.save = save;
    arrival.written = static_cast<int64_t>(save.savedAt - 2 * kHour);
    arrival.save.written = static_cast<uint64_t>(arrival.written);
    arrival.size = 1000;
    arrival.taken = arrival.written + static_cast<int64_t>(seen ? 3 * kSecond : 3 * 24 * kHour);
    return arrival;
}

}  // namespace

// The mark is there to say "the clock was taken to be wrong here". So: none where the memory saw the saves being made (it knows the
// order), whatever the clock did; none where the clock was right and nothing was loaded; and what there is of it is the same
// after the file is closed and opened, at the next start, and by the library that has only the saves.
TEST(c3y_against_the_clock_is_said_where_the_clock_is_overruled_and_stays)
{
    std::mt19937 dice(77);
    int seenMarked = 0, rightMarked = 0, rightWrongLinks = 0, rightMarkedAndWrong = 0, loadedMarked = 0, loadedWrong = 0, loadedMarkedAndWrong = 0, loadedSaves = 0;
    int wildMarked = 0, wildWrong = 0, wildMarkedAndWrong = 0, wildSaves = 0;
    for (int round = 0; round < 60; ++round) {
        CareerPlan plan;
        plan.saves = 45;
        plan.seed = 300u + static_cast<unsigned>(round);
        plan.goesBackEvery = round % 3 == 0 ? 0 : 6;
        const std::vector<fl::Snapshot> saves = MakeUpCareer(Mini(), plan);

        // As it was flown: a memory that was there for each of them.
        Links truth;
        {
            Remembered memory(ScratchFile("clock-truth"));
            CHECK(memory.Open().ok());
            for (const fl::Snapshot& save : saves) {
                int added = 0;
                CHECK(memory.Add({Arriving(save, true)}, &added).ok());
            }
            truth = LinksOf(memory.List(), memory.Lineage());
            seenMarked += truth.marked;
        }
        // The same with a clock that is set now and then, by up to a year either way; still seen being made.
        {
            Remembered memory(ScratchFile("clock-wild-seen"));
            CHECK(memory.Open().ok());
            int64_t wrong = 0;
            for (const fl::Snapshot& save : saves) {
                if (dice() % 6 == 0)
                    wrong = (static_cast<int64_t>(dice() % 730) - 365) * 24 * static_cast<int64_t>(kHour);
                fl::Snapshot moved = save;
                moved.savedAt += static_cast<uint64_t>(wrong);
                int added = 0;
                CHECK(memory.Add({Arriving(moved, true)}, &added).ok());
            }
            const Links links = LinksOf(memory.List(), memory.Lineage());
            seenMarked += links.marked;
            CHECK(links.parent == truth.parent);
            memory.Close();
            CHECK(memory.Open().ok());
            CHECK_EQ(LinksOf(memory.List(), memory.Lineage()).marked, 0);
        }
        // Found long after they were made, the clock right all along.
        const auto unseen = [&](const std::vector<fl::Snapshot>& given, const char* name, int* marked, int* wrongLinks, int* markedAndWrong) {
            const fs::path file = ScratchFile(name);
            Links links;
            {
                Remembered memory(file);
                CHECK(memory.Open().ok());
                std::vector<Remembered::Arrival> arrivals;
                for (const fl::Snapshot& save : InOrder(given))
                    arrivals.push_back(Arriving(save, false));
                int added = 0;
                CHECK(memory.Add(arrivals, &added).ok());
                links = LinksOf(memory.List(), memory.Lineage());
                // The mark is of a link that the clock speaks against, and of every such link.
                const fl::Lineage lineage = memory.Lineage();
                memory.Close();
                CHECK(memory.Open().ok());
                const Links again = LinksOf(memory.List(), memory.Lineage());
                CHECK(again.parent == links.parent);
                CHECK(again.against == links.against);
            }
            {
                Remembered memory(file);  // the next start
                CHECK(memory.Open().ok());
                const Links again = LinksOf(memory.List(), memory.Lineage());
                CHECK(again.parent == links.parent);
                CHECK(again.against == links.against);
            }
            // The library, which has nothing but the saves. (Its `written` is as the arrivals have it.)
            std::vector<fl::Snapshot> ordered = InOrder(given);
            for (fl::Snapshot& save : ordered)
                save.written = save.savedAt - 2 * kHour;
            const Links library = LinksOf(ordered, fl::TraceLineage(ordered));
            CHECK(library.parent == links.parent);
            CHECK(library.against == links.against);
            for (const auto& [content, parent] : links.parent) {
                const bool isWrong = truth.parent.at(content) != parent;
                *marked += links.against.at(content);
                *wrongLinks += isWrong;
                *markedAndWrong += isWrong && links.against.at(content);
            }
        };
        if (plan.goesBackEvery == 0) {
            unseen(saves, "clock-right", &rightMarked, &rightWrongLinks, &rightMarkedAndWrong);
        } else {
            unseen(saves, "clock-right-loaded", &loadedMarked, &loadedWrong, &loadedMarkedAndWrong);
            loadedSaves += static_cast<int>(saves.size());
        }
        // Found long after, and the clock was wrong for a while: an hour to two days, either way.
        std::vector<fl::Snapshot> wild = saves;
        const size_t from = 5 + dice() % 20, to = from + 3 + dice() % 12;
        const int64_t off = (dice() % 2 == 0 ? 1 : -1) * static_cast<int64_t>(1 + dice() % 48) * static_cast<int64_t>(kHour);
        for (size_t i = from; i < to && i < wild.size(); ++i)
            wild[i].savedAt += static_cast<uint64_t>(off);
        unseen(wild, "clock-wrong-for-a-while", &wildMarked, &wildWrong, &wildMarkedAndWrong);
        wildSaves += static_cast<int>(saves.size());
    }
    std::printf("    seen being made, the clock right or set at will: %d marked\n", seenMarked);
    std::printf("    found later, the clock right, nothing loaded: %d marked, %d links wrong\n", rightMarked, rightWrongLinks);
    std::printf("    found later, the clock right, older saves loaded: of %d saves %d marked, %d links wrong, %d of those marked\n", loadedSaves, loadedMarked, loadedWrong,
                loadedMarkedAndWrong);
    std::printf("    found later, the clock wrong for a while: of %d saves %d marked, %d links wrong, %d of those marked\n", wildSaves, wildMarked, wildWrong,
                wildMarkedAndWrong);
    CHECK_EQ(seenMarked, 0);
    CHECK_EQ(rightMarked, 0);
    CHECK_EQ(rightWrongLinks, 0);
}

// The same mark as the page gets it, by the way the plugin goes, and after the game is started again.
TEST(c3y_against_the_clock_reaches_the_history_and_stays_after_a_start)
{
    CareerPlan plan;
    plan.saves = 45;
    plan.seed = 311;
    plan.goesBackEvery = 6;
    std::vector<fl::Snapshot> saves = MakeUpCareer(Mini(), plan);
    for (size_t i = 12; i < 20; ++i)
        saves[i].savedAt -= 30 * kHour;  // the clock was a day behind for a while
    const Desk desk("clock-history");
    const uint32_t folder = tv::data::FolderMark(desk.saves);
    Links links;
    {
        Remembered memory(desk.File());
        CHECK(memory.Open().ok());
        std::vector<Remembered::Arrival> arrivals;
        for (const fl::Snapshot& save : InOrder(saves)) {
            arrivals.push_back(Arriving(save, false));
            arrivals.back().folder = folder;
        }
        int added = 0;
        CHECK(memory.Add(arrivals, &added).ok());
        CHECK_EQ(added, 45);
        links = LinksOf(memory.List(), memory.Lineage(folder));
    }
    std::printf("    %d of 45 saves follow another against the clock\n", links.marked);
    CHECK(links.marked > 0);  // else this shows nothing
    std::string told[2];
    for (std::string& text : told) {
        desk.StartAgain();
        tv::data::WorkOutHistory(Mini(), desk.saves);
        const std::shared_ptr<const History> history = tv::data::GetHistory();
        CHECK(history->source == History::Source::Database);
        CHECK_EQ(history->moments.size(), size_t(45));
        int marked = 0, flightsMarked = 0;
        for (const History::Moment& moment : history->moments) {
            marked += moment.againstClock;
            text += moment.againstClock ? "!" : ".";
        }
        // A flight is marked if one of its saves but the first is.
        const auto check = [&](const std::vector<fl::Flight>& flights, const std::vector<int>& line) {
            for (const fl::Flight& flight : flights) {
                bool any = false;
                const auto first = std::find(line.begin(), line.end(), flight.first), last = std::find(line.begin(), line.end(), flight.last);
                CHECK(first != line.end() && last != line.end() && first <= last);
                if (first == line.end() || last == line.end())
                    continue;
                for (auto at = first + 1; at <= last; ++at)
                    any = any || history->moments[static_cast<size_t>(*at)].againstClock;
                CHECK_EQ(flight.againstClock, any);
                flightsMarked += flight.againstClock;
                text += flight.againstClock ? "F" : "f";
            }
        };
        check(history->flights, history->line);
        for (const History::OffLine& off : history->offLine) {
            std::vector<int> line = {off.from};
            line.insert(line.end(), off.moments.begin(), off.moments.end());
            check(off.flights, line);
        }
        CHECK_EQ(marked, links.marked);
        std::printf("    in the history: %d saves marked, %d flights\n", marked, flightsMarked);
    }
    CHECK_EQ(told[0], told[1]);
}

// The saves of a pilot whose clock is not one clock: summer time begins or ends, they travel, the clock is set wrong for a while;
// some files are the game's own and some are copies. None was seen being made. Taken in all at once, or a few at a time in any
// order, with the game started again in between and remembered saves spoiled in the file and brought back by their save files:
// who follows whom, and which of them against the clock, has to come out the same.
TEST(c3y_memory_in_any_order_with_damage_between_is_as_all_at_once)
{
    std::mt19937 dice(101);
    int rounds = 0, differ = 0, marksDiffer = 0, marked = 0, spoiled = 0, notBack = 0;
    std::string first;
    for (int round = 0; round < 60; ++round) {
        CareerPlan plan;
        plan.saves = 40;
        plan.seed = 500u + static_cast<unsigned>(round);
        plan.goesBackEvery = round % 3 == 0 ? 0 : 6;
        const std::vector<fl::Snapshot> saves = MakeUpCareer(Mini(), plan);
        std::vector<Remembered::Arrival> arrivals;
        int64_t zone = 2 * static_cast<int64_t>(kHour), wrong = 0;
        const size_t turn = 5 + dice() % 30;
        for (size_t i = 0; i < saves.size(); ++i) {
            if (i == turn)
                zone += (dice() % 2 == 0 ? 1 : -1) * static_cast<int64_t>(kHour);  // summer time begins or ends
            if (dice() % 15 == 0)
                zone = static_cast<int64_t>(dice() % 5) * static_cast<int64_t>(kHour);  // a journey
            if (dice() % 14 == 0) {
                const int64_t hours[] = {0, 0, 1, -1, 30, -30};
                wrong = hours[dice() % 6] * static_cast<int64_t>(kHour);
            }
            Remembered::Arrival arrival;
            arrival.save = saves[i];
            arrival.save.savedAt = static_cast<uint64_t>(static_cast<int64_t>(saves[i].savedAt) + wrong);
            const bool own = dice() % 3 != 0;  // else a copy, whose date is of when it was copied
            arrival.written = static_cast<int64_t>(arrival.save.savedAt) - zone + (own ? 0 : static_cast<int64_t>(((dice() % 1000) * 900 + 7 * 60) * kSecond));
            arrival.save.written = static_cast<uint64_t>(arrival.written);
            arrival.size = 1000;
            arrival.taken = arrival.written + static_cast<int64_t>(3 * 24 * kHour);
            arrivals.push_back(std::move(arrival));
        }
        Links atOnce;
        {
            Remembered memory(ScratchFile("order-at-once"));
            CHECK(memory.Open().ok());
            int added = 0;
            CHECK(memory.Add(arrivals, &added).ok());
            CHECK_EQ(added, static_cast<int>(arrivals.size()));
            atOnce = LinksOf(memory.List(), memory.Lineage());
        }
        const fs::path file = ScratchFile("order-bits");
        std::vector<Remembered::Arrival> order = arrivals;
        std::shuffle(order.begin(), order.end(), dice);
        auto memory = std::make_unique<Remembered>(file);
        CHECK(memory->Open().ok());
        std::vector<uint64_t> lost;
        for (size_t at = 0; at < order.size();) {
            const size_t count = std::min<size_t>(1 + dice() % 6, order.size() - at);
            std::vector<Remembered::Arrival> some(order.begin() + static_cast<std::ptrdiff_t>(at), order.begin() + static_cast<std::ptrdiff_t>(at + count));
            for (const uint64_t content : lost)  // their save files are still there
                for (size_t i = 0; i < at; ++i)
                    if (order[i].save.content == content)
                        some.push_back(order[i]);
            lost.clear();
            int added = 0;
            CHECK(memory->Add(some, &added).ok());
            at += count;
            const unsigned what = dice() % 6;
            if (what == 0) {
                memory->Close();
                CHECK(memory->Open().ok());
            } else if (what == 1 && at > 4 && at < order.size()) {
                memory.reset();
                for (int i = 0; i < 2; ++i) {
                    const uint64_t content = order[dice() % at].save.content;
                    if (std::find(lost.begin(), lost.end(), content) != lost.end())
                        continue;
                    lost.push_back(content);
                    CHECK(Sql(file, "UPDATE save_bytes SET bytes = x'0102030405' WHERE save = (SELECT id FROM save WHERE content = " +
                                        std::to_string(static_cast<int64_t>(content)) + ")"));
                    ++spoiled;
                }
                memory = std::make_unique<Remembered>(file);
                CHECK(memory->Open().ok());
            }
        }
        memory->Close();
        CHECK(memory->Open().ok());
        ++rounds;
        if (memory->List().size() != arrivals.size()) {
            ++notBack;
            continue;
        }
        const Links bits = LinksOf(memory->List(), memory->Lineage());
        marked += bits.marked;
        if (bits.parent != atOnce.parent) {
            ++differ;
            if (first.empty())
                for (size_t i = 0; i < arrivals.size() && first.empty(); ++i) {
                    const uint64_t content = arrivals[i].save.content;
                    if (bits.parent.at(content) != atOnce.parent.at(content))
                        first = "round " + std::to_string(round) + ", save " + std::to_string(i) + " (" + arrivals[i].save.file + ")";
                }
        } else if (bits.against != atOnce.against) {
            ++marksDiffer;
        }
    }
    std::printf("    %d careers of 40 saves, %d remembered saves spoiled and brought back: in %d the saves follow others than when taken in at once%s%s, in %d more only the "
                "mark differs, in %d a spoiled save did not come back; %d links marked in all\n",
                rounds, spoiled, differ, first.empty() ? "" : "; the first: ", first.c_str(), marksDiffer, notBack, marked);
    CHECK_EQ(differ, 0);
    CHECK_EQ(marksDiffer, 0);
    CHECK_EQ(notBack, 0);
}

// A save whose file another program held at the plugin's look is read a look or two later, after saves that were made after it.
// The clock is right all along and every file is the game's own: so who follows whom is as if each had been read in its turn,
// and nothing is against the clock.
TEST(c3y_saves_read_a_look_or_two_late_follow_as_they_were_made)
{
    std::mt19937 dice(211);
    int late = 0, wrong = 0, marked = 0;
    std::string first;
    for (int round = 0; round < 60; ++round) {
        CareerPlan plan;
        plan.saves = 45;
        plan.seed = 700u + static_cast<unsigned>(round);
        plan.goesBackEvery = round % 3 == 0 ? 0 : 6;
        std::vector<fl::Snapshot> saves = MakeUpCareer(Mini(), plan);
        uint64_t at = saves.front().savedAt;
        std::vector<Remembered::Arrival> arrivals;
        for (fl::Snapshot& save : saves) {
            at += (60 + dice() % 300) * kSecond;  // one to six minutes apart
            save.savedAt = at;
            arrivals.push_back(Arriving(save, true));
        }
        Links truth;
        {
            Remembered memory(ScratchFile("late-truth"));
            CHECK(memory.Open().ok());
            for (const Remembered::Arrival& arrival : arrivals) {
                int added = 0;
                CHECK(memory.Add({arrival}, &added).ok());
            }
            truth = LinksOf(memory.List(), memory.Lineage());
            marked += truth.marked;
        }
        Remembered memory(ScratchFile("late"));
        CHECK(memory.Open().ok());
        std::vector<std::pair<size_t, Remembered::Arrival>> waiting;  // the look at which it can be read, and what
        for (size_t i = 0; i < arrivals.size(); ++i) {
            std::vector<Remembered::Arrival> some;
            for (auto it = waiting.begin(); it != waiting.end();) {
                if (it->first > i) {
                    ++it;
                    continue;
                }
                some.push_back(it->second);
                some.back().taken = arrivals[i].taken;
                it = waiting.erase(it);
            }
            if (i > 0 && i + 4 < arrivals.size() && dice() % 6 == 0) {
                waiting.emplace_back(i + 1 + dice() % 3, arrivals[i]);
                ++late;
            } else {
                some.push_back(arrivals[i]);
            }
            int added = 0;
            if (!some.empty())
                CHECK(memory.Add(some, &added).ok());
            if (dice() % 7 == 0) {
                memory.Close();
                CHECK(memory.Open().ok());
            }
        }
        CHECK(waiting.empty());
        const Links links = LinksOf(memory.List(), memory.Lineage());
        marked += links.marked;
        for (size_t i = 0; i < arrivals.size(); ++i) {
            const uint64_t content = arrivals[i].save.content;
            if (links.parent.count(content) != 0 && links.parent.at(content) == truth.parent.at(content))
                continue;
            ++wrong;
            if (first.empty())
                first = "round " + std::to_string(round) + ", save " + std::to_string(i);
        }
    }
    std::printf("    %d saves read late: %d saves follow another than the one they were flown from%s%s; %d marked as against the clock\n", late, wrong,
                first.empty() ? "" : "; the first: ", first.c_str(), marked);
    CHECK(late > 100);
    CHECK_EQ(wrong, 0);
    CHECK_EQ(marked, 0);
}
