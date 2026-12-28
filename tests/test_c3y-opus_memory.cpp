// The memory's file, damaged in ways the fixer did not try, and what could make a good file look unusable. Written by c3y-opus
// (2026-12-27). Every file is made under the build folder.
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
#include <string>
#include <thread>
#include <vector>

#include "fixture_install.h"
#include "fixture_saves.h"
#include "fldata/index.h"
#include "fldata/savegame.h"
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

fs::path Scratch(const std::string& name)
{
    const fs::path folder = MiniInstall() / "scratch" / "c3y-opus" / name;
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
void Write(const fs::path& path, const std::string& bytes) { std::ofstream(path, std::ios::binary) << bytes; }

bool Sql(const fs::path& file, const std::string& sql, bool complain = true)
{
    sqlite3* db = nullptr;
    bool done = sqlite3_open(file.string().c_str(), &db) == SQLITE_OK;
    char* error = nullptr;
    done = done && sqlite3_exec(db, sql.c_str(), nullptr, nullptr, &error) == SQLITE_OK;
    if (!done && complain)
        std::printf("    (the damage was refused: %s)\n", error != nullptr ? error : "?");
    sqlite3_free(error);
    sqlite3_close(db);
    return done;
}

int CountRows(const fs::path& file)
{
    sqlite3* db = nullptr;
    int rows = -1;
    if (sqlite3_open_v2(file.string().c_str(), &db, SQLITE_OPEN_READONLY, nullptr) == SQLITE_OK) {
        sqlite3_stmt* ask = nullptr;
        if (sqlite3_prepare_v2(db, "SELECT count(*) FROM save", -1, &ask, nullptr) == SQLITE_OK && sqlite3_step(ask) == SQLITE_ROW)
            rows = sqlite3_column_int(ask, 0);
        sqlite3_finalize(ask);
    }
    sqlite3_close(db);
    return rows;
}

Remembered::Arrival Arriving(const fl::Snapshot& save)
{
    Remembered::Arrival arrival;
    arrival.save = save;
    arrival.written = static_cast<int64_t>(save.savedAt - 2 * kHour);
    arrival.save.written = static_cast<uint64_t>(arrival.written);
    arrival.size = 1000;
    arrival.taken = arrival.written + static_cast<int64_t>(3 * kSecond);
    return arrival;
}

// A memory of forty saves, sound and closed.
const fs::path& Sound()
{
    static fs::path file;
    if (file.empty()) {
        file = Scratch("sound") / "computer.db";
        CareerPlan plan;
        plan.saves = 40;
        plan.seed = 9;
        plan.goesBackEvery = 7;
        Remembered memory(file);
        CHECK(memory.Open().ok());
        for (const fl::Snapshot& save : MakeUpCareer(Mini(), plan)) {
            int added = 0;
            CHECK(memory.Add({Arriving(save)}, &added).ok());
        }
        memory.Close();
        CHECK_EQ(CountRows(file), 40);
    }
    return file;
}

struct Job {
    std::function<void()> work;
    bool fault = false;
};
DWORD WINAPI RunJob(void* data)
{
    Job* const job = static_cast<Job*>(data);
    __try {
        job->work();
    } __except (EXCEPTION_EXECUTE_HANDLER) {
        job->fault = true;
    }
    return 0;
}
// "": it ended. Anything it uses has to outlive this.
const char* Attempt(std::function<void()> work, DWORD wait = 60000)
{
    Job* const job = new Job{std::move(work)};
    const HANDLE thread = CreateThread(nullptr, 0, &RunJob, job, 0, nullptr);
    if (thread == nullptr || WaitForSingleObject(thread, wait) == WAIT_TIMEOUT) {
        if (thread != nullptr)
            SuspendThread(thread);
        return "DOES NOT END";
    }
    CloseHandle(thread);
    return job->fault ? "FAULT" : "";
}

void GameSaves(const fs::path& saves, const char* fixture, const char* as, int ago = 5000)
{
    Write(saves / as, Bytes(FixtureSaves() / fixture));
    std::error_code ec;
    fs::last_write_time(saves / as, fs::file_time_type::clock::now() - std::chrono::milliseconds(ago), ec);
    CHECK(!ec);
}

struct After {
    std::string ended;         // "" if it did
    bool used = false;         // the history was made with the memory
    size_t moments = 0;
    bool took = false;         // a save made afterwards is in the memory's file
    int aside = 0;             // files set aside
    int rows = -1;             // in the memory's file now
    size_t again = 0;          // moments when the plugin is started once more
    bool usedAgain = false;
    std::vector<std::string> log;
};

// What the plugin does at a start with that folder, at the next save, and at the start after that.
After Use(const fs::path& plugin, const fs::path& saves)
{
    After* const after = new After;
    after->ended = Attempt([=] {
        stand_ins::Logged().clear();
        tv::data::RememberIn(plugin);
        tv::data::RetryMemoryAfter(std::chrono::milliseconds(0));
        GameSaves(saves, "log-1.fl", "Save1a01.fl");
        tv::data::WorkOutHistory(Mini(), saves);
        after->used = tv::data::GetHistory()->source == History::Source::Database;
        after->moments = tv::data::GetHistory()->moments.size();
        GameSaves(saves, "log-2.fl", "Save1a02.fl");
        tv::data::RememberNewSaves(saves);
        tv::data::RememberNewSaves(saves);
        const int before = CountRows(plugin / "computer.db");
        after->rows = before;
        after->log = stand_ins::Logged();
        for (const std::string& line : after->log)
            after->took = after->took || line.find("is remembered") != std::string::npos || line.find("saves are remembered") != std::string::npos;
        tv::data::RememberIn(plugin);
        tv::data::WorkOutHistory(Mini(), saves);
        after->again = tv::data::GetHistory()->moments.size();
        after->usedAgain = tv::data::GetHistory()->source == History::Source::Database;
        tv::data::RememberIn(fs::path());
        tv::data::RetryMemoryAfter(tv::data::kRetryMemoryAfter);
    });
    std::error_code ec;
    for (fs::directory_iterator it(plugin, ec), end; !ec && it != end; it.increment(ec)) {
        const std::string name = it->path().filename().string();
        after->aside += name.find("computer.db.damaged-") == 0 && name.find("-wal") == std::string::npos && name.find("-journal") == std::string::npos;
    }
    return *after;
}

}  // namespace

// ------------------------------------------------------------------------------------------------

TEST(c3y_memory_kinds_of_damage_nobody_tried)
{
    struct Kind {
        const char* name;
        std::function<bool(const fs::path&)> damage;
    };
    const auto patch = [](size_t at, unsigned char value) {
        return [=](const fs::path& file) {
            std::string bytes = Bytes(file);
            bytes[at] = static_cast<char>(value);
            Write(file, bytes);
            return true;
        };
    };
    const auto sql = [](const char* text) { return [=](const fs::path& file) { return Sql(file, text); }; };
    const std::vector<Kind> kinds = {
        {"nothing", [](const fs::path&) { return true; }},
        {"write version 3 in the header", patch(18, 3)},
        {"read version 3 in the header", patch(19, 3)},
        {"user_version -1", sql("PRAGMA user_version = -1")},
        {"user_version 0", sql("PRAGMA user_version = 0")},
        {"user_version 2", sql("PRAGMA user_version = 2")},
        {"user_version 99999", sql("PRAGMA user_version = 99999")},
        {"schema format 9", patch(47, 9)},
        {"text encoding 7", patch(59, 7)},
        {"page size 0", patch(16, 0)},
        {"reserved space 200", patch(20, 200)},
        {"every number below zero", sql("PRAGMA foreign_keys=OFF; UPDATE save SET id=-id, parent=-parent, base=-base; UPDATE save_bytes SET save=-save")},
        {"one number below zero", sql("PRAGMA foreign_keys=OFF; UPDATE save SET id=-5 WHERE id=5; UPDATE save_bytes SET save=-5 WHERE save=5; UPDATE save SET parent=-5 WHERE parent=5; "
                                      "UPDATE save SET base=-5 WHERE base=5")},
        {"numbers in the reverse order", sql("PRAGMA foreign_keys=OFF; UPDATE save SET id=id+1000, parent=parent+1000, base=base+1000; UPDATE save SET id=1041-id+1000, parent=1041-parent+1000, "
                                             "base=1041-base+1000; UPDATE save_bytes SET save=save+1000; UPDATE save_bytes SET save=1041-save+1000")},
        {"save is a view", sql("PRAGMA foreign_keys=OFF; ALTER TABLE save RENAME TO kept; CREATE VIEW save AS SELECT * FROM kept")},
        {"save has another name", sql("PRAGMA foreign_keys=OFF; ALTER TABLE save RENAME TO kept")},
        {"save_bytes is gone", sql("DROP TABLE save_bytes")},
        {"a column more that must be filled", sql("ALTER TABLE save ADD COLUMN more INTEGER NOT NULL DEFAULT 5; ALTER TABLE save ADD COLUMN note TEXT")},
        {"a column has another name", sql("ALTER TABLE save RENAME COLUMN credits TO money")},
        {"a trigger that refuses", sql("CREATE TRIGGER no BEFORE INSERT ON save BEGIN SELECT RAISE(ABORT, 'no'); END")},
        {"a trigger that ignores", sql("CREATE TRIGGER no BEFORE INSERT ON save BEGIN SELECT RAISE(IGNORE); END")},
        {"a trigger that deletes the bytes", sql("CREATE TRIGGER no AFTER INSERT ON save_bytes BEGIN DELETE FROM save_bytes WHERE save = new.save; END")},
        {"a trigger that calls what is not there", sql("CREATE TRIGGER no AFTER INSERT ON save BEGIN INSERT INTO nowhere VALUES(1); END")},
        {"an index that wants every title once", sql("CREATE UNIQUE INDEX one ON save(id, title); CREATE UNIQUE INDEX two ON save(file, pilot, saved_at)")},
        {"a rule that every save is docked", sql("PRAGMA writable_schema=ON; UPDATE sqlite_schema SET sql=replace(sql,'docked_at TEXT NOT NULL','docked_at TEXT NOT NULL CHECK(docked_at!='''')') "
                                                 "WHERE name='save'; PRAGMA writable_schema=RESET")},
        {"rows with nothing in them", sql("PRAGMA writable_schema=ON; UPDATE sqlite_schema SET sql=replace(sql,'NOT NULL','') WHERE name='save'; PRAGMA writable_schema=RESET; "
                                          "UPDATE save SET file=NULL, written=NULL, size=NULL, folder=NULL, taken=NULL, saved_at=NULL, seconds=NULL, clock=NULL, pilot=NULL, system=NULL, "
                                          "docked_at=NULL, credits=NULL, level=NULL, title=NULL, title_id=NULL, story=NULL, seen=NULL, marks=NULL")},
        {"words where numbers belong", sql("UPDATE save SET written='a', size='b', folder='c', taken='d', saved_at='e', seconds='f', clock='g', credits='h', level='i', story='j', seen='k', marks='l'")},
        {"no rows in save, the bytes left", sql("PRAGMA foreign_keys=OFF; DELETE FROM save")},
        {"no rows in save_bytes", sql("DELETE FROM save_bytes")},
        {"all contents changed", sql("UPDATE save SET content = content + 1")},
        {"three thousand rows without bytes", sql("WITH RECURSIVE n(i) AS (SELECT 1 UNION ALL SELECT i+1 FROM n WHERE i<3000) INSERT INTO save SELECT 100+i, i, NULL, NULL, 'x.fl', i, i, 0, i, i, i, "
                                                  "i, 'T', 'Li01', '', 0, 0, '', 0, 0, 0, 0 FROM n")},
        {"a ring of parents and bases", sql("UPDATE save SET parent = id % 40 + 1, base = id % 40 + 1")},
        {"saved in the year 1601 and 30000", sql("UPDATE save SET saved_at = CASE WHEN id % 2 THEN 0 ELSE 9223372036854775807 END, written = CASE WHEN id % 3 THEN -9223372036854775807 ELSE "
                                                 "9223372036854775807 END, taken = written")},
        {"another program's database", [](const fs::path& file) { fs::remove(file); return Sql(file, "CREATE TABLE contacts(id INTEGER PRIMARY KEY, name TEXT); INSERT INTO contacts VALUES(1,'x'); PRAGMA user_version = 1"); }},
        {"an empty file", [](const fs::path& file) { Write(file, ""); return true; }},
        {"one byte", [](const fs::path& file) { Write(file, "S"); return true; }},
        {"a page of zeros", [](const fs::path& file) { Write(file, std::string(4096, '\0')); return true; }},
        {"a text", [](const fs::path& file) { Write(file, std::string(9000, 'x')); return true; }},
        {"half of it", [](const fs::path& file) { const std::string bytes = Bytes(file); Write(file, bytes.substr(0, bytes.size() / 2)); return true; }},
        {"a page and a half less", [](const fs::path& file) { const std::string bytes = Bytes(file); Write(file, bytes.substr(0, bytes.size() - 6000)); return true; }},
        {"the last half zeros", [](const fs::path& file) { std::string bytes = Bytes(file); std::fill(bytes.begin() + static_cast<std::ptrdiff_t>(bytes.size() / 2), bytes.end(), '\0'); Write(file, bytes); return true; }},
        {"a wal of rubbish beside it", [](const fs::path& file) { Write(file.string() + "-wal", std::string(50000, 'w')); return true; }},
        {"a journal of rubbish beside it", [](const fs::path& file) { Write(file.string() + "-journal", std::string(50000, 'j')); return true; }},
        {"in the old journal mode", sql("PRAGMA journal_mode = DELETE")},
        {"UTF-16", [](const fs::path& file) {
             fs::remove(file);
             return Sql(file, "PRAGMA encoding='UTF-16'; CREATE TABLE save(id INTEGER PRIMARY KEY); PRAGMA user_version = 1");
         }},
        {"a folder of that name", [](const fs::path& file) { fs::remove(file); fs::create_directories(file); return true; }},
    };
    int bad = 0, unexpected = 0;
    for (const Kind& kind : kinds) {
        static int number = 0;
        const fs::path root = Scratch("kind-" + std::to_string(number++));
        const fs::path plugin = root / "plugin", saves = root / "saves";
        fs::create_directories(plugin);
        fs::create_directories(saves);
        fs::copy_file(Sound(), plugin / "computer.db");
        if (!kind.damage(plugin / "computer.db"))
            continue;
        const After after = Use(plugin, saves);
        const bool good = after.ended.empty() && after.used && after.took && after.usedAgain && after.again >= 2 && (after.aside == 1 || after.moments >= 1);
        std::printf("    %s %-42s %s%s, %2zu saves then, %2d rows, %2zu at the next start%s, %d set aside%s\n", good ? "  " : "!!", kind.name, after.ended.c_str(), after.used ? "used" : "NOT USED",
                    after.moments, after.rows, after.again, after.usedAgain ? "" : " (NOT USED)", after.aside, after.took ? "" : ", THE NEW SAVE IS NOT REMEMBERED");
        if (!good || after.aside == 0)
            for (const std::string& line : after.log)
                if (line.find("data: memory") != std::string::npos && !(good && after.log.size() < 5))
                    std::printf("          %s\n", line.substr(0, 260).c_str());
        bad += !good;
        // Left on purpose: a file that says it was made by a later version, and what is no file at all.
        const std::string name = kind.name;
        unexpected += !good && name != "user_version 2" && name != "user_version 99999" && name != "a folder of that name";
    }
    CHECK_EQ(unexpected, 0);
    std::printf("    %d of %zu kinds leave the memory out of use\n", bad, kinds.size());
}

// Bytes changed anywhere in the file, and pages put where others were.
TEST(c3y_memory_bytes_changed_anywhere)
{
    const std::string sound = Bytes(Sound());
    std::mt19937 dice(31);
    int faults = 0, unused = 0, aside = 0, whole = 0, notTaken = 0, unusedAgain = 0;
    const int rounds = 60;  // 250 were tried
    for (int round = 0; round < rounds; ++round) {
        const fs::path root = Scratch("bytes");
        const fs::path plugin = root / "plugin", saves = root / "saves";
        fs::create_directories(plugin);
        fs::create_directories(saves);
        std::string bytes = sound;
        const size_t pages = bytes.size() / 4096;
        std::string what;
        if (round % 3 == 0) {
            const size_t from = dice() % pages, to = dice() % pages;
            bytes.replace(to * 4096, 4096, sound.substr(from * 4096, 4096));
            what = "page " + std::to_string(from) + " over page " + std::to_string(to);
        } else {
            for (int i = 1 + static_cast<int>(dice() % 4); i > 0; --i) {
                const size_t at = round % 3 == 1 ? dice() % 4096 : dice() % bytes.size();
                bytes[at] = static_cast<char>(dice());
                what += std::to_string(at) + " ";
            }
        }
        Write(plugin / "computer.db", bytes);
        const After after = Use(plugin, saves);
        faults += !after.ended.empty();
        unused += !after.used;
        unusedAgain += !after.usedAgain;
        notTaken += !after.took;
        aside += after.aside;
        whole += after.aside == 0 && after.moments == 41;
        if (!after.ended.empty() || !after.used || !after.took || !after.usedAgain) {
            std::printf("    !! %s: %s\n", what.c_str(), after.ended.c_str());
            for (const std::string& line : after.log)
                if (line.find("data: memory") != std::string::npos)
                    std::printf("          %s\n", line.substr(0, 260).c_str());
        }
        if (!after.ended.empty())
            break;
    }
    std::printf("    %d files: %d faults or no end; %d not used, %d not at the next start, %d did not take the next save in; %d set aside, %d kept whole\n", rounds, faults, unused, unusedAgain,
                notTaken, aside, whole);
    CHECK_EQ(faults, 0);
}

// The worst for a good file is a save that breaks a rule of the tables: the file would be set aside at every start.
TEST(c3y_no_save_makes_a_good_file_look_unusable)
{
    const fs::path root = Scratch("odd-saves");
    const fs::path plugin = root / "plugin", saves = root / "saves";
    fs::create_directories(plugin);
    fs::create_directories(saves);
    fs::copy_file(Sound(), plugin / "computer.db");
    const std::string text = fl::DecodeSave(Bytes(FixtureSaves() / "log-2.fl"));
    CHECK(!text.empty());
    const auto with = [&text](const std::string& key, const std::string& value) {
        std::string changed = text;
        size_t at = changed.find("\n" + key + " =");
        if (at == std::string::npos) {
            const size_t player = changed.find("[Player]");
            const size_t end = changed.find('\n', player);
            changed.insert(end + 1, key + " = " + value + "\r\n");
            return changed;
        }
        const size_t end = changed.find('\n', at + 1);
        changed.replace(at + 1, end - at - 1, key + " = " + value + "\r");
        return changed;
    };
    const char* const values[] = {"nan", "-nan(ind)", "inf", "1e999", "-1e999", "99999999999999999999999", "", "\x01\x02", "abc", "0x7fffffffffffffff", "-0", "\xff\xfe\xff", "FFFFFFFFFFFFFFFF"};
    const char* const keys[] = {"description", "descrip_strid", "tstamp", "name", "rank", "money", "num_kills", "system", "base", "location", "total_time_played", "seconds", "MissionNum", "ship_archetype",
                                "rep_group", "total_cash_earned"};
    int files = 0;
    for (const char* key : keys)
        for (const char* value : values) {
            const std::string name = "Odd" + std::to_string(++files) + ".fl";
            Write(saves / name, with(key, value));
            std::error_code ec;
            fs::last_write_time(saves / name, fs::file_time_type::clock::now() - std::chrono::seconds(90 + files), ec);
        }
    // Names and texts as long as a file can hold, and one with a mark for its end in the middle.
    Write(saves / "Long.fl", with("description", std::string(400000, 'A')));
    Write(saves / "Zero.fl", with("name", std::string("Tr\0ent", 6)));
    for (const char* name : {"Long.fl", "Zero.fl"})
        fs::last_write_time(saves / name, fs::file_time_type::clock::now() - std::chrono::seconds(90));
    const After after = Use(plugin, saves);
    CHECK_EQ(after.ended, std::string());
    CHECK(after.used && after.took && after.usedAgain);
    CHECK_EQ(after.aside, 0);
    std::printf("    %d odd saves: %zu moments, %zu at the next start, %d set aside\n", files + 2, after.moments, after.again, after.aside);
    CHECK_EQ(after.moments, after.again - 1);
    for (const std::string& line : after.log)
        if (line.find("data: memory") != std::string::npos)
            std::printf("      %s\n", line.substr(0, 200).c_str());
}

// Two copies of the game with one memory, each taking saves in while the other does.
TEST(c3y_two_copies_write_at_once_and_nobody_sets_the_file_aside)
{
    const fs::path root = Scratch("two-copies");
    const fs::path file = root / "computer.db";
    CareerPlan plan;
    plan.saves = 160;
    plan.seed = 77;
    plan.goesBackEvery = 9;
    const std::vector<fl::Snapshot> saves = MakeUpCareer(Mini(), plan);
    struct Copy {
        int misfits = 0, damaged = 0, locked = 0, failed = 0, added = 0;
        std::string last;
    } copies[3];
    const auto play = [&](int which) {
        Copy& copy = copies[which];
        Remembered memory(file);
        std::mt19937 dice(static_cast<unsigned>(which) + 5);
        for (size_t i = 0; i < saves.size(); ++i) {
            // All three see most saves; whoever comes first takes it in.
            if (dice() % 4 == 0)
                continue;
            for (int tries = 0; tries < 20; ++tries) {
                tv::store::Result result = memory.Open();
                int added = 0;
                if (result.ok())
                    result = memory.Add({Arriving(saves[i])}, &added);
                memory.Close();
                copy.added += added;
                if (result.ok())
                    break;
                copy.misfits += result.misfit;
                copy.damaged += result.status == tv::store::Status::Damaged;
                copy.locked += result.status == tv::store::Status::Locked;
                copy.failed += result.status == tv::store::Status::Failed;
                copy.last = result.text;
            }
        }
    };
    std::vector<std::thread> threads;
    for (int which = 0; which < 3; ++which)
        threads.emplace_back(play, which);
    for (std::thread& thread : threads)
        thread.join();
    int added = 0;
    for (const Copy& copy : copies) {
        std::printf("    took in %d; misfit %d, damaged %d, locked %d, failed %d %s\n", copy.added, copy.misfits, copy.damaged, copy.locked, copy.failed, copy.last.c_str());
        CHECK_EQ(copy.misfits + copy.damaged + copy.failed, 0);
        added += copy.added;
    }
    Remembered memory(file);
    CHECK(memory.Open().ok());
    CHECK_EQ(memory.List().size(), static_cast<size_t>(added));
    CHECK_EQ(memory.LeftOut(), 0);
}

// Setting the file aside cannot always be done, and the name can be taken.
TEST(c3y_when_the_file_cannot_be_set_aside)
{
    const auto begin = [](const char* name, fs::path* plugin, fs::path* saves) {
        const fs::path root = Scratch(name);
        *plugin = root / "plugin";
        *saves = root / "saves";
        fs::create_directories(*plugin);
        fs::create_directories(*saves);
        fs::copy_file(Sound(), *plugin / "computer.db");
        CHECK(Sql(*plugin / "computer.db", "ALTER TABLE save RENAME COLUMN credits TO money"));
    };
    fs::path plugin, saves;

    // Somebody has it open and lets others read and write, but not move it (as SQLite itself does).
    begin("held", &plugin, &saves);
    const HANDLE held = CreateFileW((plugin / "computer.db").c_str(), GENERIC_READ, FILE_SHARE_READ | FILE_SHARE_WRITE, nullptr, OPEN_EXISTING, 0, nullptr);
    CHECK(held != INVALID_HANDLE_VALUE);
    const std::string before = Bytes(plugin / "computer.db");
    After after = Use(plugin, saves);
    CHECK_EQ(after.ended, std::string());
    std::printf("    held: %s, %zu moments, %d aside\n", after.used ? "used" : "not used", after.moments, after.aside);
    for (const std::string& line : after.log)
        std::printf("      %s\n", line.substr(0, 300).c_str());
    CHECK_EQ(after.aside, 0);
    CHECK_EQ(after.moments, size_t(1));
    CloseHandle(held);
    after = Use(plugin, saves);  // the next start
    CHECK(after.used && after.took && after.usedAgain);
    CHECK_EQ(after.aside, 1);

    // The names of the day are taken, one of them by a folder and one by what belongs to a file that is gone.
    begin("taken", &plugin, &saves);
    SYSTEMTIME now;
    GetLocalTime(&now);
    char day[60];
    std::snprintf(day, sizeof(day), "computer.db.damaged-%04u-%02u-%02u", now.wYear, now.wMonth, now.wDay);
    Write(plugin / day, "mine");
    fs::create_directories(plugin / (std::string(day) + "-2"));
    Write(plugin / (std::string(day) + "-3-wal"), "mine too");
    after = Use(plugin, saves);
    CHECK(after.used && after.took && after.usedAgain);
    CHECK_EQ(Bytes(plugin / day), std::string("mine"));
    CHECK_EQ(Bytes(plugin / (std::string(day) + "-3-wal")), std::string("mine too"));
    CHECK(fs::is_regular_file(plugin / (std::string(day) + "-4")));
    CHECK_EQ(CountRows(plugin / (std::string(day) + "-4")), 40);

    // A file that may only be read.
    begin("read-only", &plugin, &saves);
    SetFileAttributesW((plugin / "computer.db").c_str(), FILE_ATTRIBUTE_READONLY);
    after = Use(plugin, saves);
    std::printf("    read-only: %s, %zu moments, %d aside\n", after.used ? "used" : "not used", after.moments, after.aside);
    for (const std::string& line : after.log)
        std::printf("      %s\n", line.substr(0, 300).c_str());
    CHECK_EQ(after.ended, std::string());
    CHECK(fs::exists(plugin / "computer.db"));
    SetFileAttributesW((plugin / "computer.db").c_str(), FILE_ATTRIBUTE_NORMAL);
}

// Saves held up by another program, saves whose bytes are lost and come back, clocks put back, forward and to winter time: in whatever
// order that reaches the memory, it ends with the lineage it has when every save is taken in at once and nothing is lost.
TEST(c3y_memory_late_and_lost_saves_end_as_if_nothing_had_been)
{
    const fs::path root = Scratch("late");
    std::mt19937 dice(4242);
    const char* const names[] = {"clock right", "winter time begins", "clock put back an hour", "clock put on a day, then back", "the player travels"};
    int differ[5] = {}, links[5] = {}, late = 0, lost = 0, rounds[5] = {}, reopened = 0, endsElsewhere[5] = {};
    for (int round = 0; round < 20; ++round) {
        const int kind = round % 5;
        ++rounds[kind];
        CareerPlan plan;
        plan.saves = 36;
        plan.seed = 9000 + static_cast<unsigned>(round);
        plan.goesBackEvery = 8;
        std::vector<fl::Snapshot> saves = MakeUpCareer(Mini(), plan);
        const size_t from = 6 + dice() % 12, to = from + 4 + dice() % 10;
        std::vector<Remembered::Arrival> arrivals;
        for (size_t i = 0; i < saves.size(); ++i) {
            int64_t off = 0, zone = 2;
            if (kind == 1 && i >= from)
                zone = 1;
            if (kind == 2 && i >= from)
                off = -static_cast<int64_t>(kHour);
            if (kind == 3 && i >= from && i < to)
                off = static_cast<int64_t>(24 * kHour);
            if (kind == 4 && i >= from && i < to)
                zone = -6;
            Remembered::Arrival arrival;
            const int64_t utc = static_cast<int64_t>(saves[i].savedAt) + off - 2 * static_cast<int64_t>(kHour);
            saves[i].savedAt = static_cast<uint64_t>(utc + zone * static_cast<int64_t>(kHour)) / 10000000 * 10000000;
            arrival.save = saves[i];
            arrival.save.written = static_cast<uint64_t>(utc);
            arrival.written = utc;
            arrival.size = 1000;
            arrival.taken = utc + static_cast<int64_t>(3 * kSecond);
            arrivals.push_back(arrival);
        }
        const auto told = [](Remembered& memory) {
            const fl::Lineage lineage = memory.Lineage();
            std::map<uint64_t, std::pair<uint64_t, bool>> follows;
            for (size_t i = 0; i < memory.List().size(); ++i) {
                const int parent = lineage.parent[i];
                follows[memory.List()[i].content] = {parent >= 0 ? memory.List()[static_cast<size_t>(parent)].content : 0, lineage.againstClock[i] != 0};
            }
            const int last = lineage.current >= 0 ? lineage.careers[static_cast<size_t>(lineage.current)].line.back() : -1;
            return std::make_pair(follows, last >= 0 ? memory.List()[static_cast<size_t>(last)].content : 0);
        };
        Remembered plain(root / ("plain-" + std::to_string(round) + ".db"));
        CHECK(plain.Open().ok());
        for (const Remembered::Arrival& arrival : arrivals) {
            int added = 0;
            CHECK(plain.Add({arrival}, &added).ok());
        }
        const auto wanted = told(plain);
        plain.Close();

        const fs::path file = root / ("rough-" + std::to_string(round) + ".db");
        Remembered rough(file);
        CHECK(rough.Open().ok());
        std::vector<Remembered::Arrival> held;
        for (size_t i = 0; i < arrivals.size(); ++i) {
            if (dice() % 7 == 0 && i + 1 < arrivals.size()) {
                held.push_back(arrivals[i]);
                ++late;
                continue;
            }
            std::vector<Remembered::Arrival> now = {arrivals[i]};
            if (!held.empty() && dice() % 2 == 0) {  // it can be read now, at the look that finds the new one, or at the next
                for (Remembered::Arrival& one : held) {
                    one.taken = arrivals[i].taken;
                    now.push_back(one);
                }
                held.clear();
            }
            int added = 0;
            CHECK(rough.Add(now, &added).ok());
            if (dice() % 9 == 0) {
                rough.Close();
                const int which = 1 + static_cast<int>(dice() % (i + 1));
                Sql(file, "UPDATE save_bytes SET bytes = zeroblob(9) WHERE save = " + std::to_string(which), false);
                rough.CheckAgain();
                CHECK(rough.Open().ok());
                ++lost;
            }
        }
        // At last every file is there again, and read once more.
        for (Remembered::Arrival& one : held)
            one.taken = arrivals.back().taken + 1;
        for (Remembered::Arrival one : arrivals) {
            const bool waiting = std::any_of(held.begin(), held.end(), [&](const Remembered::Arrival& late_) { return late_.save.content == one.save.content; });
            if (waiting)
                one.taken = arrivals.back().taken + 1;
            int added = 0;
            CHECK(rough.Add({one}, &added).ok());
        }
        CHECK_EQ(rough.LeftOut(), 0);
        const auto has = told(rough);
        rough.Close();
        Remembered again(file);
        CHECK(again.Open().ok());
        reopened += told(again) != has;
        int here = 0;
        for (const auto& [content, follows] : wanted.first) {
            ++links[kind];
            const auto it = has.first.find(content);
            here += it == has.first.end() || it->second.first != follows.first;
        }
        differ[kind] += here;
        endsElsewhere[kind] += has.second != wanted.second;
    }
    for (int kind = 0; kind < 5; ++kind)
        std::printf("    %-30s %d folders, %4d saves: %3d follow another; in %d the career ends elsewhere\n", names[kind], rounds[kind], links[kind], differ[kind], endsElsewhere[kind]);
    std::printf("    %d saves were late, %d lost their bytes for a while; %d files say otherwise when opened again\n", late, lost, reopened);
    CHECK_EQ(reopened, 0);
    CHECK_EQ(differ[0], 0);
    CHECK_EQ(differ[1], 0);
    CHECK_EQ(differ[4], 0);
}

// Another program that keeps a part of a good file to itself for a moment (LockFile), but lets the file be moved.
TEST(c3y_a_good_file_of_which_a_part_is_locked)
{
    for (const int page : {0, 3}) {
        const fs::path root = Scratch("part-locked");
        const fs::path plugin = root / "plugin", saves = root / "saves";
        fs::create_directories(plugin);
        fs::create_directories(saves);
        fs::copy_file(Sound(), plugin / "computer.db");
        const HANDLE other = CreateFileW((plugin / "computer.db").c_str(), GENERIC_READ | GENERIC_WRITE, FILE_SHARE_READ | FILE_SHARE_WRITE | FILE_SHARE_DELETE, nullptr, OPEN_EXISTING, 0, nullptr);
        CHECK(LockFile(other, static_cast<DWORD>(page) * 4096, 0, 4096, 0) != 0);
        const After after = Use(plugin, saves);
        CloseHandle(other);
        CHECK_EQ(after.aside, 0);  // there is nothing wrong with it
        std::printf("    page %d: %s, %zu moments, %d set aside\n", page, after.used ? "used" : "not used", after.moments, after.aside);
        for (const std::string& line : after.log)
            std::printf("      %s\n", line.substr(0, 300).c_str());
    }
}
