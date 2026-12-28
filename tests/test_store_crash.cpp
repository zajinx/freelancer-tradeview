// The plugin's memory (src/store) when things go wrong while it writes:
//   - the writer is killed: a second copy of this test program writes, and is ended from outside;
//   - the disk is full, or refuses a write: SQLite is given a file layer that fails on purpose;
//   - the power goes: the same layer keeps what a disk would have held at any moment, and those
//     files are opened afterwards.
// The rule in every case: what was committed is there, what was not has left no trace, and the
// file opens without having to be set aside.
#include "testing.h"

#include <windows.h>

#include <algorithm>
#include <chrono>
#include <cstdio>
#include <cstring>
#include <fstream>
#include <iterator>
#include <map>
#include <memory>
#include <random>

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

// Rows are written in batches, each in one transaction. A batch that is in the file with any other
// number of rows than this was kept in part.
constexpr int kBatchRows = 1000;

const char* const kTables =
    "CREATE TABLE batch(id INTEGER PRIMARY KEY, rows INTEGER NOT NULL);"
    "CREATE TABLE line(id INTEGER PRIMARY KEY, batch INTEGER NOT NULL REFERENCES batch(id), n INTEGER NOT NULL, note TEXT NOT NULL);"
    "CREATE INDEX line_by_batch ON line(batch, n);";
const char* const kLater =
    "ALTER TABLE line ADD COLUMN length INTEGER;"
    "UPDATE line SET length = length(note);"
    "CREATE INDEX line_by_length ON line(length, n);";

const std::vector<Step> kSteps = {{1, kTables}};
const std::vector<Step> kStepsLater = {{1, kTables}, {2, kLater}};

fs::path Scratch(const char* name)
{
    const fs::path folder = MiniInstall() / "scratch" / "store-crash" / name;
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

fs::path Besides(const fs::path& file, const char* suffix)
{
    fs::path path = file;
    path += suffix;
    return path;
}

void Remove(const fs::path& path)
{
    std::error_code ec;
    fs::remove(path, ec);
    CHECK(!ec);
}

void Copy(const fs::path& from, const fs::path& to)
{
    std::error_code ec;
    fs::copy_file(from, to, ec);
    CHECK(!ec);
}

uintmax_t Size(const fs::path& path)
{
    std::error_code ec;
    const uintmax_t size = fs::file_size(path, ec);
    return ec ? 0 : size;
}

int64_t One(Db& db, const char* sql)
{
    Statement query;
    query.Prepare(db, sql);
    query.Start();
    return query.Next() ? query.Int(0) : -1;
}

// Writes one batch. `halfway` is called with the transaction open and part of the rows written.
template <class Halfway>
Result WriteBatch(Db& db, int batch, int rows, Halfway halfway)
{
    Transaction all(db);
    Statement head, line;
    head.Prepare(db, "INSERT INTO batch(id, rows) VALUES(?, ?)");
    line.Prepare(db, "INSERT INTO line(batch, n, note) VALUES(?, ?, ?)");
    const std::string note(100, static_cast<char>('a' + batch % 26));
    head.Run(batch, rows);
    for (int n = 0; n < rows; ++n) {
        line.Run(batch, n, note);
        if (n == rows * 6 / 10)
            halfway();
    }
    return all.Commit();
}

Result WriteBatch(Db& db, int batch, int rows)
{
    return WriteBatch(db, batch, rows, [] {});
}

// What is wrong with a file that was left behind; empty if nothing is. `committed`: the batches
// whose Commit() had returned. One more may be there: its Commit() was on its way.
std::string WhatIsWrong(const fs::path& file, int committed, const std::vector<Step>& steps, int64_t* found = nullptr)
{
    Db db;
    const Result opened = db.Open(file, steps);  // this reads the whole file for damage
    if (!opened.ok() || !opened.text.empty())
        return "opening: " + std::string(store::StatusName(opened.status)) + ": " + opened.text;
    const int64_t batches = One(db, "SELECT count(*) FROM batch");
    if (found != nullptr)
        *found = batches;
    if (batches < committed || batches > committed + 1)
        return std::to_string(committed) + " batches were committed, " + std::to_string(batches) + " are there";
    if (batches > 0 && One(db, "SELECT max(id) FROM batch") != batches)
        return "a batch is missing in the middle";
    if (One(db, "SELECT count(*) FROM batch WHERE rows <> (SELECT count(*) FROM line WHERE line.batch = batch.id)") != 0)
        return "a batch is there in part";
    if (One(db, "SELECT count(*) FROM line WHERE batch NOT IN (SELECT id FROM batch)") != 0)
        return "rows of a batch that is not there";
    if (steps.size() == 2 && One(db, "SELECT count(*) FROM line WHERE length IS NOT 100") != 0)
        return "the second step was done in part";
    return std::string();
}

// ------------------------------------------------------------------------------------------------
// A second copy of this program as the writer
// ------------------------------------------------------------------------------------------------

const wchar_t kModeVariable[] = L"TV_STORE_CHILD_MODE";
const wchar_t kFileVariable[] = L"TV_STORE_CHILD_FILE";

std::wstring Variable(const wchar_t* name)
{
    wchar_t text[1024] = L"";
    const DWORD length = GetEnvironmentVariableW(name, text, 1024);
    return length < 1024 ? std::wstring(text, length) : std::wstring();
}

// What the second copy says, one line at a time, at once.
void Say(const char* what, long long number)
{
    std::printf("child: %s %lld\n", what, number);
    std::fflush(stdout);
}

// What the second copy does until it is killed. Should nobody kill it, it ends by itself.
void Child(const std::wstring& mode, const fs::path& file)
{
    const ULONGLONG end = GetTickCount64() + 60 * 1000;
    Db db;
    const Result opened = db.Open(file, kSteps);
    db.Run("PRAGMA cache_size = 20");  // little memory: rows not committed yet go to the disk early
    if (!opened.ok())
        Say("failed", static_cast<long long>(opened.status));
    const fs::path wal = Besides(file, "-wal");
    int batch = static_cast<int>(One(db, "SELECT count(*) FROM batch"));
    if (mode == L"migrate") {
        // Step 2 by hand, up to just before its end.
        Transaction step(db);
        const Result ran = db.Run(kLater);
        Say(ran.ok() ? "halfway" : "failed", static_cast<long long>(Size(wal)));
        while (GetTickCount64() < end)
            Sleep(20);
        return;
    }
    while (GetTickCount64() < end) {
        ++batch;
        const Result result = WriteBatch(db, batch, kBatchRows, [&] {
            if (mode != L"stop halfway" || batch < 4)
                return;
            Say("halfway", static_cast<long long>(Size(wal)));
            while (GetTickCount64() < end)
                Sleep(20);
        });
        if (!result.ok())
            Say("failed", batch);
        Say("committed", batch);
        if (mode == L"stop halfway")
            Say("wal", static_cast<long long>(Size(wal)));
    }
}

class Process {
public:
    Process(const wchar_t* mode, const fs::path& file)
    {
        SECURITY_ATTRIBUTES inherit = {sizeof(inherit), nullptr, TRUE};
        HANDLE write = nullptr;
        CHECK(CreatePipe(&read_, &write, &inherit, 1 << 20));
        SetHandleInformation(read_, HANDLE_FLAG_INHERIT, 0);
        wchar_t program[MAX_PATH] = L"";
        GetModuleFileNameW(nullptr, program, MAX_PATH);
        std::wstring command = L"\"" + std::wstring(program) + L"\" store_second_copy_writes_until_it_is_killed";
        SetEnvironmentVariableW(kModeVariable, mode);
        SetEnvironmentVariableW(kFileVariable, file.c_str());
        STARTUPINFOW startup = {sizeof(startup)};
        startup.dwFlags = STARTF_USESTDHANDLES;
        startup.hStdOutput = write;
        startup.hStdError = write;
        PROCESS_INFORMATION info = {};
        const BOOL started = CreateProcessW(program, &command[0], nullptr, nullptr, TRUE, CREATE_NO_WINDOW, nullptr, nullptr, &startup, &info);
        SetEnvironmentVariableW(kModeVariable, nullptr);
        SetEnvironmentVariableW(kFileVariable, nullptr);
        CHECK(started);
        CloseHandle(write);
        process_ = info.hProcess;
        if (info.hThread != nullptr)
            CloseHandle(info.hThread);
    }
    ~Process()
    {
        Kill();
        CloseHandle(read_);
    }

    // Ends it from outside, the way the task manager does: no code of its own runs any more.
    void Kill()
    {
        if (process_ == nullptr)
            return;
        TerminateProcess(process_, 1);
        WaitForSingleObject(process_, 10000);
        CloseHandle(process_);
        process_ = nullptr;
        while (Read()) {}  // what it had said before it died
    }

    // Waits until it has said `what`. False if it ends, or takes too long, before that.
    bool WaitFor(const std::string& what)
    {
        const ULONGLONG end = GetTickCount64() + 30 * 1000;
        while (said_.count(what) == 0) {
            DWORD ready = 0;
            if (!PeekNamedPipe(read_, nullptr, 0, nullptr, &ready, nullptr))
                return false;
            if (ready != 0)
                Read();
            else if (GetTickCount64() > end)
                return false;
            else
                Sleep(1);
        }
        return true;
    }

    // The last number it said with a word; -1 if it never said it.
    long long Last(const std::string& what) const
    {
        const auto it = said_.find(what);
        return it == said_.end() ? -1 : it->second;
    }

private:
    bool Read()
    {
        char chunk[4096];
        DWORD got = 0;
        if (!ReadFile(read_, chunk, sizeof(chunk), &got, nullptr) || got == 0)
            return false;
        text_.append(chunk, got);
        for (size_t line; (line = text_.find('\n')) != std::string::npos; text_.erase(0, line + 1)) {
            const size_t space = text_.rfind(' ', line);
            if (text_.compare(0, 7, "child: ") == 0 && space > 7 && space != std::string::npos)
                said_[text_.substr(7, space - 7)] = std::atoll(text_.c_str() + space);
        }
        return true;
    }

    HANDLE process_ = nullptr;
    HANDLE read_ = nullptr;
    std::string text_;
    std::map<std::string, long long> said_;
};

// ------------------------------------------------------------------------------------------------
// A file layer between SQLite and Windows that fails on purpose, and remembers what a disk would
// hold if the power went
// ------------------------------------------------------------------------------------------------

struct Layer {
    // Failing: after this many more writes, every one of them fails with `failWith`. -1: never.
    int writesLeft = -1;
    int failWith = SQLITE_FULL;
    int failed = 0;

    // Remembering. A write only counts once Windows was asked to put the file on the disk (a
    // sync); until then any part of it may be lost. A file that was deleted may come back, but no
    // longer than until the next sync of any file: NTFS writes its log of what was made and
    // deleted in order. (That is how NTFS is described; it was not measured. It matters once in
    // a file's life: a new one has its first page written by way of computer.db-journal, and if
    // that came back later it would undo everything.)
    bool remember = false;
    struct Change {
        bool cut = false;  // cut the file to `at`, instead of writing `bytes` there
        sqlite3_int64 at = 0;
        std::string bytes;
    };
    struct Disk {
        std::string safe;             // what was synced
        std::vector<Change> pending;  // what was not
        bool deleted = false;
    };
    std::map<std::string, Disk> disks;  // by the file's name without its folder
    std::vector<std::map<std::string, std::string>> images;  // the files as a power cut would leave them ...
    std::vector<int> imageCommitted;                         // ... and how many batches were committed by then
    int committed = 0;
    int changes = 0;
    std::mt19937 random{20261227};  // the same every run

    bool Fails()
    {
        if (writesLeft < 0)
            return false;
        if (writesLeft > 0) {
            --writesLeft;
            return false;
        }
        ++failed;
        return true;
    }

    static void Apply(const Change& change, size_t length, std::string* content)
    {
        const size_t at = static_cast<size_t>(change.at);
        if (change.cut) {
            content->resize(at);
            return;
        }
        if (content->size() < at + length)
            content->resize(at + length);
        content->replace(at, length, change.bytes, 0, length);
    }

    // Before each change of the disk: what if the power went now? Three ways it could end: nothing
    // that was not synced arrived; all of it did; or some of it, in any order, and one write only
    // halfway.
    void Snapshot()
    {
        if (!remember)
            return;
        const int kind = changes++ % 3;
        std::map<std::string, std::string> image;
        for (const auto& [name, disk] : disks) {
            if (disk.deleted && (kind == 1 || (kind == 2 && random() % 2 == 0)))
                continue;
            std::string content = disk.safe;
            for (const Change& change : disk.pending) {
                if (kind == 0 || (kind == 2 && random() % 2 == 0))
                    continue;
                const bool torn = kind == 2 && random() % 4 == 0;
                Apply(change, torn ? change.bytes.size() / 2 : change.bytes.size(), &content);
            }
            image[name] = content;
        }
        images.push_back(std::move(image));
        imageCommitted.push_back(committed);
    }
};

Layer* g_layer = nullptr;
sqlite3_vfs* g_windows = nullptr;

struct LayerFile {
    sqlite3_file base;
    sqlite3_file* real;  // Windows' own, right behind this
    std::string* name;
};

sqlite3_file* Real(sqlite3_file* file) { return reinterpret_cast<LayerFile*>(file)->real; }

std::string NameOf(const char* path)
{
    const std::string whole = path == nullptr ? "" : path;
    const size_t slash = whole.find_last_of("\\/");
    return slash == std::string::npos ? whole : whole.substr(slash + 1);
}

int LayerClose(sqlite3_file* file)
{
    LayerFile* self = reinterpret_cast<LayerFile*>(file);
    const int code = self->real->pMethods->xClose(self->real);
    delete self->name;
    self->name = nullptr;
    return code;
}
int LayerRead(sqlite3_file* f, void* to, int n, sqlite3_int64 at) { return Real(f)->pMethods->xRead(Real(f), to, n, at); }
int LayerWrite(sqlite3_file* f, const void* from, int n, sqlite3_int64 at)
{
    if (g_layer->Fails())
        return g_layer->failWith == SQLITE_FULL ? SQLITE_FULL : SQLITE_IOERR_WRITE;
    g_layer->Snapshot();
    const int code = Real(f)->pMethods->xWrite(Real(f), from, n, at);
    if (code == SQLITE_OK && g_layer->remember) {
        Layer::Change change;
        change.at = at;
        change.bytes.assign(static_cast<const char*>(from), static_cast<size_t>(n));
        g_layer->disks[*reinterpret_cast<LayerFile*>(f)->name].pending.push_back(std::move(change));
    }
    return code;
}
int LayerTruncate(sqlite3_file* f, sqlite3_int64 size)
{
    if (g_layer->failWith != SQLITE_FULL && g_layer->Fails())
        return SQLITE_IOERR_TRUNCATE;
    g_layer->Snapshot();
    const int code = Real(f)->pMethods->xTruncate(Real(f), size);
    if (code == SQLITE_OK && g_layer->remember) {
        Layer::Change change;
        change.cut = true;
        change.at = size;
        g_layer->disks[*reinterpret_cast<LayerFile*>(f)->name].pending.push_back(std::move(change));
    }
    return code;
}
int LayerSync(sqlite3_file* f, int flags)
{
    if (g_layer->failWith != SQLITE_FULL && g_layer->Fails())
        return SQLITE_IOERR_FSYNC;
    g_layer->Snapshot();
    const int code = Real(f)->pMethods->xSync(Real(f), flags);
    if (code == SQLITE_OK && g_layer->remember) {
        Layer::Disk& disk = g_layer->disks[*reinterpret_cast<LayerFile*>(f)->name];
        for (const Layer::Change& change : disk.pending)
            Layer::Apply(change, change.bytes.size(), &disk.safe);
        disk.pending.clear();
        for (auto it = g_layer->disks.begin(); it != g_layer->disks.end();)
            it = it->second.deleted ? g_layer->disks.erase(it) : std::next(it);
    }
    return code;
}
int LayerFileSize(sqlite3_file* f, sqlite3_int64* size) { return Real(f)->pMethods->xFileSize(Real(f), size); }
int LayerLock(sqlite3_file* f, int level) { return Real(f)->pMethods->xLock(Real(f), level); }
int LayerUnlock(sqlite3_file* f, int level) { return Real(f)->pMethods->xUnlock(Real(f), level); }
int LayerCheckReserved(sqlite3_file* f, int* out) { return Real(f)->pMethods->xCheckReservedLock(Real(f), out); }
int LayerControl(sqlite3_file* f, int what, void* arg) { return Real(f)->pMethods->xFileControl(Real(f), what, arg); }
int LayerSectorSize(sqlite3_file* f) { return Real(f)->pMethods->xSectorSize(Real(f)); }
int LayerCharacteristics(sqlite3_file* f) { return Real(f)->pMethods->xDeviceCharacteristics(Real(f)); }
int LayerShmMap(sqlite3_file* f, int page, int size, int extend, void volatile** out)
{
    return Real(f)->pMethods->xShmMap(Real(f), page, size, extend, out);
}
int LayerShmLock(sqlite3_file* f, int offset, int n, int flags) { return Real(f)->pMethods->xShmLock(Real(f), offset, n, flags); }
void LayerShmBarrier(sqlite3_file* f) { Real(f)->pMethods->xShmBarrier(Real(f)); }
int LayerShmUnmap(sqlite3_file* f, int remove) { return Real(f)->pMethods->xShmUnmap(Real(f), remove); }

const sqlite3_io_methods kLayerMethods = {
    2, LayerClose, LayerRead, LayerWrite, LayerTruncate, LayerSync, LayerFileSize, LayerLock, LayerUnlock, LayerCheckReserved,
    LayerControl, LayerSectorSize, LayerCharacteristics, LayerShmMap, LayerShmLock, LayerShmBarrier, LayerShmUnmap, nullptr, nullptr,
};

int LayerOpen(sqlite3_vfs*, const char* path, sqlite3_file* file, int flags, int* outFlags)
{
    LayerFile* self = reinterpret_cast<LayerFile*>(file);
    self->base.pMethods = nullptr;
    self->real = reinterpret_cast<sqlite3_file*>(self + 1);
    const int code = g_windows->xOpen(g_windows, path, self->real, flags, outFlags);
    if (code != SQLITE_OK)
        return code;
    self->name = new std::string(NameOf(path));
    self->base.pMethods = &kLayerMethods;
    if (g_layer->remember) {
        const auto old = g_layer->disks.find(*self->name);
        if (old == g_layer->disks.end() || old->second.deleted)
            g_layer->disks[*self->name] = Layer::Disk();
    }
    return code;
}
int LayerDelete(sqlite3_vfs*, const char* path, int sync)
{
    g_layer->Snapshot();
    const int code = g_windows->xDelete(g_windows, path, sync);
    if (code == SQLITE_OK && g_layer->remember)
        g_layer->disks[NameOf(path)].deleted = true;
    return code;
}

// While one of these is there, every database that is opened goes through the layer.
class UseLayer {
public:
    UseLayer()
    {
        g_windows = sqlite3_vfs_find(nullptr);
        vfs_ = *g_windows;
        vfs_.zName = "failing";
        vfs_.szOsFile = static_cast<int>(sizeof(LayerFile)) + g_windows->szOsFile;
        vfs_.pNext = nullptr;
        vfs_.xOpen = LayerOpen;
        vfs_.xDelete = LayerDelete;
        g_layer = &layer;
        CHECK(sqlite3_vfs_register(&vfs_, 1) == SQLITE_OK);
    }
    ~UseLayer()
    {
        sqlite3_vfs_register(g_windows, 1);
        sqlite3_vfs_unregister(&vfs_);
        g_layer = nullptr;
    }
    Layer layer;

private:
    sqlite3_vfs vfs_ = {};
};

}  // namespace

// ------------------------------------------------------------------------------------------------
// The writer is killed
// ------------------------------------------------------------------------------------------------

// The other copy runs only this test, told by two variables what to do. Without them it checks
// what it is that the copy writes.
TEST(store_second_copy_writes_until_it_is_killed)
{
    const std::wstring mode = Variable(kModeVariable);
    if (!mode.empty()) {
        Child(mode, Variable(kFileVariable));
        return;
    }
    const fs::path file = Scratch("one-copy") / "computer.db";
    {
        Db db;
        CHECK(db.Open(file, kSteps).ok());
        for (int batch = 1; batch <= 3; ++batch)
            CHECK(WriteBatch(db, batch, kBatchRows).ok());
    }
    CHECK_EQ(WhatIsWrong(file, 3, kSteps), std::string());
    CHECK(!WhatIsWrong(file, 4, kSteps).empty());  // and the check can fail
    Db db;
    CHECK(db.Open(file, kSteps).ok() && db.Run("DELETE FROM line WHERE id = 1500").ok());
    db.Close();
    CHECK(!WhatIsWrong(file, 3, kSteps).empty());
}

TEST(store_writer_killed_in_the_middle_of_a_transaction_leaves_no_trace_of_it)
{
    const fs::path file = Scratch("killed-halfway") / "computer.db";
    Process writer(L"stop halfway", file);
    CHECK(writer.WaitFor("halfway"));  // the fourth batch, 600 of its 1,000 rows written
    writer.Kill();
    CHECK_EQ(writer.Last("failed"), -1ll);
    CHECK_EQ(writer.Last("committed"), 3ll);
    // The test is worth nothing unless rows of the fourth batch had reached the file.
    const long long atCommit = writer.Last("wal"), atHalfway = writer.Last("halfway");
    CHECK(atHalfway > atCommit + 20 * 1024);
    CHECK_EQ(static_cast<long long>(Size(Besides(file, "-wal"))), atHalfway);
    CHECK(Bytes(Besides(file, "-wal")).find(std::string(100, 'e')) != std::string::npos);  // batch 4's note
    std::printf("    killed with %lld KB of an unfinished transaction in the file\n", (atHalfway - atCommit) / 1024);

    int64_t found = 0;
    CHECK_EQ(WhatIsWrong(file, 3, kSteps, &found), std::string());
    CHECK_EQ(found, int64_t(3));
    CHECK(!fs::exists(Besides(file, "-wal")));  // tidied up
    Db db;
    CHECK(db.Open(file, kSteps).ok());
    CHECK(WriteBatch(db, 4, kBatchRows).ok());  // and it goes on from there
    db.Close();
    CHECK_EQ(WhatIsWrong(file, 4, kSteps), std::string());
}

TEST(store_writer_killed_at_any_moment_keeps_what_was_committed)
{
    const fs::path file = Scratch("killed-anywhere") / "computer.db";
    std::mt19937 random(7);
    int64_t batches = 0;
    int torn = 0;
    for (int round = 0; round < 12; ++round) {  // the same file every time: it has to survive all of them
        Process writer(L"write", file);
        CHECK(writer.WaitFor("committed"));
        const ULONGLONG until = GetTickCount64() + random() % 120;
        while (GetTickCount64() < until)
            Sleep(1);
        writer.Kill();
        CHECK_EQ(writer.Last("failed"), -1ll);
        const long long committed = writer.Last("committed");
        CHECK(committed > batches);
        torn += Size(Besides(file, "-wal")) != 0;
        CHECK_EQ(WhatIsWrong(file, static_cast<int>(committed), kSteps, &batches), std::string());
    }
    CHECK(torn > 0);
    std::printf("    killed 12 times, %lld batches kept\n", static_cast<long long>(batches));
}

TEST(store_killed_in_the_middle_of_a_step_is_at_the_step_before)
{
    const fs::path file = Scratch("killed-step") / "computer.db";
    {
        Db db;
        CHECK(db.Open(file, kSteps).ok());
        for (int batch = 1; batch <= 5; ++batch)
            CHECK(WriteBatch(db, batch, kBatchRows).ok());
    }
    {
        Process writer(L"migrate", file);
        CHECK(writer.WaitFor("halfway"));
        writer.Kill();
        CHECK(writer.Last("halfway") > 100 * 1024);  // much of the step was in the file
    }
    CHECK_EQ(WhatIsWrong(file, 5, kSteps), std::string());       // still the older layout, all of it there
    CHECK_EQ(WhatIsWrong(file, 5, kStepsLater), std::string());  // and the step runs from its beginning
}

TEST(store_second_copy_of_the_game_that_is_writing_is_waited_for_then_reported)
{
    const fs::path file = Scratch("second-copy") / "computer.db";
    Process other(L"stop halfway", file);
    CHECK(other.WaitFor("halfway"));
    store::Options soon;
    soon.waitMs = 100;
    Db db;
    CHECK(db.Open(file, kSteps, soon).ok());  // reading is possible all the while
    CHECK_EQ(One(db, "SELECT count(*) FROM batch"), int64_t(3));
    Result result = WriteBatch(db, 4, 10);
    CHECK_EQ(std::string(store::StatusName(result.status)), std::string("locked"));
    CHECK(!result.text.empty());
    result = db.Open(file, kStepsLater, soon);
    CHECK_EQ(std::string(store::StatusName(result.status)), std::string("locked"));
    other.Kill();
    CHECK(db.Open(file, kStepsLater, soon).ok());  // it is gone: free again
    CHECK(WriteBatch(db, 4, 10).ok());
}

// ------------------------------------------------------------------------------------------------
// The disk is full, or refuses to write
// ------------------------------------------------------------------------------------------------

TEST(store_write_that_fails_undoes_the_whole_transaction)
{
    const fs::path folder = Scratch("failing");
    const fs::path master = folder / "master.db";
    {
        Db db;
        CHECK(db.Open(master, kSteps).ok());
        CHECK(WriteBatch(db, 1, 300).ok());
    }
    const struct {
        int code;
        Status status;
    } kinds[] = {{SQLITE_FULL, Status::DiskFull}, {SQLITE_IOERR, Status::DiskError}};
    for (const auto& kind : kinds) {
        int failures = 0;
        bool finished = false;
        // The first write fails, then the second, and so on, until a batch gets through whole.
        for (int after = 0; after < 400 && !finished; after = after < 12 ? after + 1 : after + 7) {
            const fs::path file = folder / "computer.db";
            Remove(file);
            Copy(master, file);
            {
                UseLayer use;
                use.layer.failWith = kind.code;
                Db db;
                CHECK(db.Open(file, kSteps).ok());
                db.Run("PRAGMA cache_size = 10");  // writes in the middle of the transaction, not only at its end
                use.layer.writesLeft = after;
                Result result = WriteBatch(db, 2, 300);
                finished = result.ok();
                if (!finished) {
                    ++failures;
                    CHECK_EQ(std::string(store::StatusName(result.status)), std::string(store::StatusName(kind.status)));
                    CHECK(!result.text.empty() && result.text.find('\n') == std::string::npos);
                    CHECK_EQ(One(db, "SELECT count(*) FROM batch"), int64_t(1));  // it can still be read
                    CHECK_EQ(One(db, "SELECT count(*) FROM line"), int64_t(300));
                    use.layer.writesLeft = -1;  // room again
                    result = WriteBatch(db, 2, 300);
                    CHECK(result.ok());
                }
                use.layer.writesLeft = -1;
            }
            CHECK_EQ(WhatIsWrong(file, 2, kSteps), std::string());
        }
        CHECK(finished && failures > 10);
        std::printf("    %s: failed at %d places, nothing kept in part\n", store::StatusName(kind.status), failures);
    }
}

TEST(store_that_cannot_be_made_or_brought_up_to_date_for_want_of_room_can_be_later)
{
    const fs::path folder = Scratch("no-room");
    const fs::path master = folder / "master.db";
    {
        Db db;
        CHECK(db.Open(master, kSteps).ok());
        CHECK(WriteBatch(db, 1, 300).ok());
    }
    for (const bool isNew : {true, false}) {
        int failures = 0;
        bool finished = false;
        for (int after = 0; after < 400 && !finished; after = after < 12 ? after + 1 : after + 5) {
            const fs::path file = folder / "computer.db";
            Remove(file);
            if (!isNew)
                Copy(master, file);
            {
                UseLayer use;
                use.layer.writesLeft = after;
                Db db;
                const Result result = db.Open(file, kStepsLater);
                finished = result.ok();
                if (!finished) {
                    ++failures;
                    CHECK_EQ(std::string(store::StatusName(result.status)), std::string("disk full"));
                    CHECK(!db.IsOpen());
                }
                use.layer.writesLeft = -1;
            }
            CHECK_EQ(WhatIsWrong(file, isNew ? 0 : 1, kStepsLater), std::string());
        }
        CHECK(finished && failures > 5);
        std::printf("    %s: failed at %d places, each time put right afterwards\n", isNew ? "a new file" : "a step to run", failures);
    }
}

// ------------------------------------------------------------------------------------------------
// The power goes
// ------------------------------------------------------------------------------------------------

namespace {

// Writes a few batches, and opens what the disk would have held at each moment on the way.
// Gives back how many of those had something wrong with them.
int PowerCuts(const char* name, const char* setting, std::string* firstWrong, size_t* moments)
{
    const fs::path folder = Scratch(name);
    std::unique_ptr<UseLayer> use = std::make_unique<UseLayer>();
    use->layer.remember = true;
    {
        Db db;
        CHECK(db.Open(folder / "computer.db", kSteps).ok());
        CHECK(db.Run(setting).ok());
        for (int batch = 1; batch <= 8; ++batch) {
            CHECK(WriteBatch(db, batch, 40).ok());
            use->layer.committed = batch;
        }
    }
    const std::vector<std::map<std::string, std::string>> images = std::move(use->layer.images);
    const std::vector<int> committed = std::move(use->layer.imageCommitted);
    use.reset();

    int wrong = 0;
    *moments = 0;
    const fs::path cut = folder / "cut";
    for (size_t i = 0; i < images.size(); ++i) {
        ++*moments;
        std::error_code ec;
        fs::remove_all(cut, ec);
        fs::create_directory(cut, ec);
        for (const auto& [file, content] : images[i]) {
            std::ofstream out(cut / file, std::ios::binary);
            out << content;
        }
        const std::string what = WhatIsWrong(cut / "computer.db", committed[i], kSteps);
        if (!what.empty() && wrong++ == 0)
            *firstWrong = "moment " + std::to_string(i) + ": " + what;
    }
    return wrong;
}

}  // namespace

TEST(store_power_cut_loses_nothing_that_was_committed)
{
    // Moving the changes into the file after every few pages puts that work among the moments too.
    std::string first;
    size_t moments = 0;
    const int wrong = PowerCuts("power", "PRAGMA wal_autocheckpoint = 12", &first, &moments);
    CHECK_EQ(first, std::string());
    CHECK_EQ(wrong, 0);
    CHECK(moments > 100);

    // The usual advice for this journal is synchronous = NORMAL. It is not enough here: a commit
    // that has returned can still be lost, though never in part. This also shows that the check
    // above can fail.
    size_t others = 0;
    const int lost = PowerCuts("power-normal", "PRAGMA wal_autocheckpoint = 12; PRAGMA synchronous = NORMAL", &first, &others);
    CHECK(lost > 0);
    CHECK(first.find("were committed") != std::string::npos);
    std::printf("    %zu moments with FULL, %d wrong; %zu with NORMAL, %d lost a commit\n", moments, wrong, others, lost);
}
