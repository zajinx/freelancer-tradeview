#include "db.h"

#include <windows.h>

#include <algorithm>
#include <exception>
#include <new>
#include <set>
#include <system_error>
#include <utility>

#include "sqlite3.h"

namespace tv::store {

// What a Db shares with its Statements and its Transaction, so that none of them minds which one
// goes first. Closing the Db ends SQLite's statements too; a Statement must look at `handle`
// before it touches its own.
struct Connection {
    sqlite3* handle = nullptr;   // null once the Db is closed
    std::string label;           // what its messages begin with: "computer.db: "; empty while Open() is at work
    int calls = 0;               // how many calls into SQLite are under way (see InSqlite)
    bool inTransaction = false;  // a Transaction is there ...
    Result spoiled;              // ... and this is the first thing that went wrong in it

    Connection() = default;
    Connection(const Connection&) = delete;
    Connection& operator=(const Connection&) = delete;
    ~Connection() { sqlite3_close_v2(handle); }
};

namespace {

namespace fs = std::filesystem;

// Everything that may allocate runs inside this, so that nothing is thrown at the caller.
template <class Work>
Result Guarded(Work work) noexcept
{
    try {
        return work();
    } catch (const std::bad_alloc&) {
        return Result{Status::Failed, "out of memory"};  // short enough to need no memory itself
    } catch (...) {
        return Result{Status::Failed, "store: error"};
    }
}

// Everything that calls SQLite on an open connection does it in here. A fault that is caught further out goes past the
// line after the work, and no destructor could make up for that (they do not run then, which is why this is none):
// the count stays up, and says that SQLite was broken off in the middle of something. A C++ exception does not get
// this far; nothing SQLite calls throws, and the rest is inside Guarded.
template <class Work>
auto InSqlite(std::shared_ptr<Connection> connection, Work work) noexcept
{
    if (connection == nullptr)
        return work();
    ++connection->calls;
    auto result = work();
    --connection->calls;
    return result;
}

// UTF-8 for a path or a name. With `strict`, false for what is no valid text; without, such parts
// come out as the replacement mark, which is good enough for a message.
bool Utf8(const std::wstring& wide, bool strict, std::string* out)
{
    out->clear();
    if (wide.empty())
        return true;
    const DWORD flags = strict ? WC_ERR_INVALID_CHARS : 0;
    const int length = static_cast<int>(wide.size());
    const int size = WideCharToMultiByte(CP_UTF8, flags, wide.data(), length, nullptr, 0, nullptr, nullptr);
    if (size <= 0)
        return false;
    out->resize(static_cast<size_t>(size));
    return WideCharToMultiByte(CP_UTF8, flags, wide.data(), length, &(*out)[0], size, nullptr, nullptr) == size;
}

std::string PathText(const fs::path& path)
{
    std::string text;
    Utf8(path.native(), false, &text);
    return text;
}

// On one line: SQL and SQLite's own messages may have several.
std::string OneLine(std::string_view text, size_t longest)
{
    std::string line;
    for (const char c : text) {
        const bool space = static_cast<unsigned char>(c) <= ' ';
        if (!space)
            line += c;
        else if (!line.empty() && line.back() != ' ')
            line += ' ';
    }
    while (!line.empty() && line.back() == ' ')
        line.pop_back();
    if (line.size() > longest) {
        while (longest > 0 && (static_cast<unsigned char>(line[longest]) & 0xC0) == 0x80)
            --longest;  // not in the middle of a letter
        line.resize(longest);
        line += "...";
    }
    return line;
}

bool IsFull(int windowsError) { return windowsError == ERROR_DISK_FULL || windowsError == ERROR_HANDLE_DISK_FULL; }
bool IsInUse(int windowsError) { return windowsError == ERROR_SHARING_VIOLATION || windowsError == ERROR_LOCK_VIOLATION; }

Status StatusOf(int code, int windowsError)
{
    switch (code & 0xFF) {  // the rest of the number says which kind of read, write or lock it was
    case SQLITE_OK:
    case SQLITE_ROW:
    case SQLITE_DONE:
        return Status::Ok;
    case SQLITE_BUSY:
    case SQLITE_PROTOCOL:  // two processes were starting up at once, again and again
        return Status::Locked;
    case SQLITE_CORRUPT:
    case SQLITE_NOTADB:
        return Status::Damaged;
    case SQLITE_FULL:
        return Status::DiskFull;
    case SQLITE_PERM:
    case SQLITE_READONLY:
        return Status::NoAccess;
    case SQLITE_CANTOPEN:
    case SQLITE_IOERR:
        if (code == SQLITE_IOERR_NOMEM)
            return Status::Failed;
        if (IsFull(windowsError))
            return Status::DiskFull;
        if (IsInUse(windowsError))
            return Status::Locked;
        return (code & 0xFF) == SQLITE_CANTOPEN ? Status::NoAccess : Status::DiskError;
    default:
        return Status::Failed;
    }
}

// What Windows said when a part of the file, or of the changes waiting beside it, could last not be read or written on this
// connection; 0 if there was nothing of the kind.
int WindowsErrorOf(const Connection& connection)
{
    for (const int which : {SQLITE_FCNTL_FILE_POINTER, SQLITE_FCNTL_JOURNAL_POINTER}) {
        sqlite3_file* file = nullptr;
        int error = 0;
        if (sqlite3_file_control(connection.handle, "main", which, &file) == SQLITE_OK && file != nullptr && file->pMethods != nullptr &&
            file->pMethods->xFileControl(file, SQLITE_FCNTL_LAST_ERRNO, &error) == SQLITE_OK && error != 0)
            return error;
    }
    return 0;
}

// SQLite finds fault with what it read. That is damage if it could read everything. If it could not (its check of the whole file
// counts a page it cannot get among the faults), nobody knows what the file holds: then it is for another time.
Result Damage(const Connection& connection, const std::string& text)
{
    const int windowsError = WindowsErrorOf(connection);
    if (windowsError == 0)
        return Result{Status::Damaged, text};
    Result result{StatusOf(SQLITE_IOERR_READ, windowsError), text + "; but a part of it cannot be read just now (Windows error " + std::to_string(windowsError) + ")"};
    if (result.status == Status::Locked)
        result.text += "; another program is using it, perhaps a second copy of the game";
    return result;
}

// The failure of the call that was just made on the connection: "computer.db: disk I/O error
// (SQLite 778, Windows error 1117)". With the statement too when it may be the statement's fault.
Result Failure(const Connection& connection, int code, std::string_view sql = std::string_view())
{
    const int kind = code & 0xFF;
    const int windowsError = kind == SQLITE_CANTOPEN || kind == SQLITE_IOERR ? sqlite3_system_errno(connection.handle) : 0;
    Result result;
    result.status = StatusOf(code, windowsError);
    result.misfit = kind == SQLITE_ERROR || kind == SQLITE_CONSTRAINT || kind == SQLITE_MISMATCH;
    result.text = connection.label + OneLine(sqlite3_errmsg(connection.handle), 300) + " (SQLite " + std::to_string(code);
    if (windowsError != 0)
        result.text += ", Windows error " + std::to_string(windowsError);
    result.text += ")";
    if (result.status == Status::Locked)
        result.text += "; another program is using it, perhaps a second copy of the game";
    if (result.status == Status::Failed && !sql.empty())
        result.text += " in: " + OneLine(sql, 160);
    return result.status == Status::Damaged ? Damage(connection, result.text) : result;
}

Result Mistake(const std::string& text) { return Result{Status::Failed, text}; }

// Remembers the first failure inside a transaction. Gives back what it was given.
Result Noted(Connection& connection, Result result)
{
    if (!result.ok() && connection.inTransaction && connection.spoiled.ok())
        connection.spoiled = result;
    return result;
}

// Whether a statement may run now.
Result Usable(Connection* connection)
{
    if (connection == nullptr || connection->handle == nullptr)
        return Mistake("no database is open");
    if (!connection->inTransaction)
        return Result();
    // SQLite itself undoes a transaction after some failures (a full disk is one). Whatever ran
    // after that would be kept on its own, so nothing may.
    if (connection->spoiled.ok() && sqlite3_get_autocommit(connection->handle) != 0)
        connection->spoiled = Mistake(connection->label + "the transaction was ended by something else");
    return connection->spoiled;
}

Result Execute(Connection& connection, const char* sql)
{
    const int code = sqlite3_exec(connection.handle, sql, nullptr, nullptr, nullptr);
    return code == SQLITE_OK ? Result() : Failure(connection, code, sql);
}

// Runs a statement for its first row: the first column as a number and as text. `found` says
// whether there was a row.
Result Ask(Connection& connection, const char* sql, bool* found, int64_t* number, std::string* text)
{
    *found = false;
    *number = 0;
    text->clear();
    sqlite3_stmt* statement = nullptr;
    int code = sqlite3_prepare_v2(connection.handle, sql, -1, &statement, nullptr);
    if (code == SQLITE_OK)
        code = sqlite3_step(statement);
    Result result;
    if (code == SQLITE_ROW) {
        *found = true;
        *number = sqlite3_column_int64(statement, 0);
        const unsigned char* bytes = sqlite3_column_text(statement, 0);
        if (bytes != nullptr)
            *text = OneLine(reinterpret_cast<const char*>(bytes), 300);
    } else if (code != SQLITE_DONE) {
        result = Failure(connection, code, sql);
    }
    sqlite3_finalize(statement);
    return result;
}

Result ReadVersion(Connection& connection, int* version)
{
    bool found = false;
    int64_t number = 0;
    std::string text;
    const Result result = Ask(connection, "PRAGMA user_version", &found, &number, &text);
    *version = static_cast<int>(number);
    return result;
}

Result TooNew(int version, size_t known)
{
    return Result{Status::TooNew, "its tables are at step " + std::to_string(version) + ", and this version knows " +
                                      std::to_string(known) + "; it was made by a newer version and is left as it is"};
}

// One step, inside a transaction that the caller undoes if this fails.
Result RunStep(Connection& connection, const Step& step)
{
    // A COMMIT inside the step would leave half of it kept if the rest failed. The savepoint is how
    // that shows: it goes when the transaction does, even if the step begins another one.
    Result result = Execute(connection, "SAVEPOINT step");
    if (result.ok())
        result = Execute(connection, step.sql);
    if (!result.ok())
        return result;
    const int released = sqlite3_exec(connection.handle, "RELEASE step", nullptr, nullptr, nullptr);
    if (released != SQLITE_OK || sqlite3_get_autocommit(connection.handle) != 0)
        return Mistake("it ends the transaction it runs in");
    bool found = false;
    int64_t number = 0;
    std::string table;
    result = Ask(connection, "PRAGMA foreign_key_check", &found, &number, &table);
    if (result.ok() && found)
        result = Mistake("it leaves rows of " + table + " that refer to nothing");
    if (result.ok())
        result = Execute(connection, ("PRAGMA user_version = " + std::to_string(step.number)).c_str());
    return result;
}

// Brings the tables from `*version` up to the last step, one transaction to each.
Result RunSteps(Connection& connection, const std::vector<Step>& steps, int* version)
{
    Result result;
    while (result.ok() && *version < static_cast<int>(steps.size())) {
        result = Execute(connection, "BEGIN IMMEDIATE");
        if (!result.ok())
            break;
        int now = 0;
        result = ReadVersion(connection, &now);  // a second copy of the game may just have done it
        if (result.ok() && now == *version) {
            const Step& step = steps[static_cast<size_t>(now)];
            result = RunStep(connection, step);
            if (result.ok())
                result = Execute(connection, "COMMIT");
            if (result.ok())
                now = step.number;
            else
                result.text += " (step " + std::to_string(step.number) + " of its tables; it stays at " + std::to_string(*version) + ")";
        }
        if (sqlite3_get_autocommit(connection.handle) == 0)
            sqlite3_exec(connection.handle, "ROLLBACK", nullptr, nullptr, nullptr);
        if (result.ok())
            *version = now;
    }
    if (result.ok() && *version > static_cast<int>(steps.size()))
        result = TooNew(*version, steps.size());
    // Only now: a connection starts with this off, and with it on, a step that drops a table to
    // rebuild it would take the rows that refer to it along.
    if (result.ok())
        result = Execute(connection, "PRAGMA foreign_keys = ON");
    return result;
}

fs::path Besides(const fs::path& file, const wchar_t* suffix)
{
    fs::path path = file;
    path += suffix;
    return path;
}

bool Exists(const fs::path& path) { return GetFileAttributesW(path.c_str()) != INVALID_FILE_ATTRIBUTES; }

// How many steps more than this version knows a later one may have. A file that says it has had more than that says something no
// version has written.
constexpr int kMostNewSteps = 1000;

// Connects to the file; `flags` say whether it is made if it is not there.
Result Connect(const fs::path& file, const std::string& name, int flags, int waitMs, Connection* connection)
{
    std::error_code ec;
    const uintmax_t waiting = fs::file_size(Besides(file, L"-wal"), ec);
    const bool hasWaiting = !ec && waiting != 0;  // changes that are not in the file itself yet

    const int code = sqlite3_open_v2(name.c_str(), &connection->handle, flags | SQLITE_OPEN_NOMUTEX | SQLITE_OPEN_EXRESCODE, nullptr);
    if (connection->handle == nullptr)
        return Mistake("out of memory");
    if (code != SQLITE_OK)
        return Failure(*connection, code);
    sqlite3_busy_timeout(connection->handle, waitMs);
    // Until it is known to be sound and ours, closing it must not work the waiting changes into it.
    sqlite3_db_config(connection->handle, SQLITE_DBCONFIG_NO_CKPT_ON_CLOSE, hasWaiting ? 1 : 0, nullptr);
    sqlite3_db_config(connection->handle, SQLITE_DBCONFIG_DEFENSIVE, 1, nullptr);  // no SQL can break the file itself
    return Result();
}

// Whether the file is sound, and which step it has had last. What is asked here can be asked of every database, so if
// SQLite says that it cannot (Result::misfit), that is the file as well: a header that asks for another kind of SQLite, for one.
Result LookAt(Connection& connection, size_t known, bool check, int* version)
{
    if (sqlite3_db_readonly(connection.handle, "main") == 1)  // SQLite makes do with reading; there is no use in that here
        return Result{Status::NoAccess, "it may be read but not written"};
    Result result = ReadVersion(connection, version);
    // Now that the header is read: it can ask for a later SQLite to write to the file (byte 18). None of the plugin's asks for that.
    if (result.ok() && sqlite3_db_readonly(connection.handle, "main") == 1)
        result = Damage(connection, "its header lets nothing be written to it");
    if (result.ok() && (*version < 0 || *version > static_cast<int>(known) + kMostNewSteps))
        result = Damage(connection, "it says its tables are at step " + std::to_string(*version) + ", which no version has");
    if (result.ok() && *version > static_cast<int>(known))
        result = TooNew(*version, known);
    if (result.ok() && check) {
        bool found = false;
        int64_t number = 0;
        std::string text;
        result = Ask(connection, "PRAGMA main.integrity_check(1)", &found, &number, &text);
        if (result.ok() && text != "ok")
            result = Damage(connection, text);
    }
    return result.misfit ? Damage(connection, result.text) : result;
}

// The tables of a database, and all that hangs on them (indexes, triggers, views in their place): how each was made. SQLite's own are
// left out, and tables that are nobody's business here.
Result TablesOf(Connection& connection, const std::set<std::string>* only, std::set<std::string>* out, std::set<std::string>* names)
{
    sqlite3_stmt* list = nullptr;
    int code = sqlite3_prepare_v2(connection.handle, "SELECT type, name, tbl_name, sql FROM main.sqlite_schema WHERE name NOT LIKE 'sqlite\\_%' ESCAPE '\\'", -1, &list, nullptr);
    while (code == SQLITE_OK || code == SQLITE_ROW) {
        code = sqlite3_step(list);
        if (code != SQLITE_ROW)
            break;
        std::string column[4];
        for (int i = 0; i < 4; ++i) {
            const unsigned char* const text = sqlite3_column_text(list, i);
            column[i] = text != nullptr ? reinterpret_cast<const char*>(text) : "";
        }
        if (names != nullptr)
            names->insert(column[2]);
        if (only == nullptr || only->count(column[2]) != 0)
            out->insert(column[0] + '\n' + column[1] + '\n' + column[2] + '\n' + column[3]);
    }
    const Result result = code == SQLITE_DONE ? Result() : Failure(connection, code);
    sqlite3_finalize(list);
    return result;
}

// What the file cannot be used for although SQLite finds no fault with it: its tables are not those the steps make, or rows refer to nothing.
Result CompareTables(Connection& connection, const std::vector<Step>& steps, int version)
{
    Connection made;
    if (sqlite3_open_v2(":memory:", &made.handle, SQLITE_OPEN_READWRITE | SQLITE_OPEN_CREATE | SQLITE_OPEN_NOMUTEX | SQLITE_OPEN_EXRESCODE, nullptr) != SQLITE_OK)
        return Mistake("out of memory");
    Result result;
    std::set<std::string> names, wanted, all, has;
    if (version == 0)
        result = TablesOf(made, nullptr, &wanted, &names);
    for (const Step& step : steps) {
        if (result.ok())
            result = Execute(made, step.sql);
        // What the steps to come make is not there yet, or they could not make it.
        if (result.ok())
            result = TablesOf(made, nullptr, step.number == version ? &wanted : &all, &names);
    }
    result.misfit = false;  // so far it was not about the file
    if (result.ok())
        result = TablesOf(connection, &names, &has, nullptr);
    if (result.ok() && wanted != has)
        return Damage(connection, "its tables are not those of this version");
    bool found = false;
    int64_t number = 0;
    std::string table;
    if (result.ok())
        result = Ask(connection, "PRAGMA main.foreign_key_check", &found, &number, &table);
    if (result.ok() && found)
        return Damage(connection, "rows of " + table + " refer to nothing");
    return result.misfit ? Damage(connection, result.text) : result;
}

// Opens the file and gets it ready. On failure everything is closed again.
Result OpenFile(const fs::path& file, const std::string& name, const std::vector<Step>& steps, const Options& options,
                std::shared_ptr<Connection>* out, bool* isNew, int* version)
{
    auto connection = std::make_shared<Connection>();
    Result result = Connect(file, name, SQLITE_OPEN_READWRITE | SQLITE_OPEN_CREATE, options.waitMs, connection.get());
    if (!result.ok())
        return result;
    sqlite3* const handle = connection->handle;
    result = LookAt(*connection, steps.size(), options.check, version);
    if (!result.ok())
        return result;
    *isNew = *version == 0;
    bool found = false;
    int64_t number = 0;
    std::string text;

    // Changes are written to a second file (computer.db-wal) and worked into the first now and
    // then, so a writer that dies at any point leaves the first one whole. FULL: Commit() returns
    // once the changes are on the disk, not merely with Windows. Nothing else holds what is stored
    // here (the game writes over its autosave again and again), and one wait for the disk per
    // save game is nothing to a background thread.
    result = Ask(*connection, "PRAGMA journal_mode = WAL", &found, &number, &text);
    if (result.ok())
        result = Execute(*connection, "PRAGMA synchronous = FULL");
    if (result.ok()) {
        sqlite3_db_config(handle, SQLITE_DBCONFIG_NO_CKPT_ON_CLOSE, 0, nullptr);
        result = RunSteps(*connection, steps, version);
        if (result.misfit) {  // the step is wrong, or the file is not at the step it says
            const Result tables = CompareTables(*connection, steps, *version);
            if (tables.status == Status::Damaged)
                result = tables;
        }
    }
    if (result.ok()) {
        connection->label = PathText(file.filename()) + ": ";
        *out = std::move(connection);
    }
    return result;
}

// The whole path as SQLite wants it, so that a name that means something else to it (":memory:", or none at all) can only be a file.
Result FullName(const fs::path& file, fs::path* full, std::string* name)
{
    std::error_code ec;
    *full = file.empty() ? fs::path() : fs::absolute(file, ec);
    if (full->empty() || ec || !Utf8(full->native(), true, name) || name->find('\0') != std::string::npos)
        return Result{Status::NoAccess, "cannot open " + PathText(file) + ": this is no usable file name"};
    return Result();
}

// Moves one file; waits a moment for a virus scanner that is just looking at it. 0 or Windows' error.
DWORD Move(const fs::path& from, const fs::path& to)
{
    for (int attempt = 0;; ++attempt) {
        if (MoveFileExW(from.c_str(), to.c_str(), 0))  // 0: never over another file
            return 0;
        const DWORD error = GetLastError();
        if (attempt == 5 || !(IsInUse(static_cast<int>(error)) || error == ERROR_ACCESS_DENIED))
            return error;
        Sleep(100);
    }
}

}  // namespace

const char* StatusName(Status status) noexcept
{
    switch (status) {
    case Status::Ok: return "ok";
    case Status::NoAccess: return "no access";
    case Status::Locked: return "locked";
    case Status::TooNew: return "too new";
    case Status::Damaged: return "damaged";
    case Status::DiskFull: return "disk full";
    case Status::DiskError: return "disk error";
    case Status::Failed: return "failed";
    }
    return "?";
}

Result SetAside(const fs::path& file, fs::path* movedTo) noexcept
{
    return Guarded([&] {
        movedTo->clear();
        SYSTEMTIME now;
        GetLocalTime(&now);
        wchar_t day[40];
        swprintf_s(day, L".damaged-%04u-%02u-%02u", now.wYear, now.wMonth, now.wDay);

        // What belongs to a database is found by its name, so all of it gets the same new one.
        const wchar_t* const suffixes[] = {L"-wal", L"-journal"};
        fs::path target;
        for (int number = 1; number < 1000; ++number) {
            target = Besides(file, day);
            if (number > 1)
                target += L"-" + std::to_wstring(number);
            if (!Exists(target) && !Exists(Besides(target, suffixes[0])) && !Exists(Besides(target, suffixes[1])))
                break;
        }

        // The file itself last: SQLite deletes what it finds waiting next to an empty database, so
        // that must be gone before a new one can be started, however this ends.
        std::vector<std::pair<fs::path, fs::path>> moved;
        DWORD error = 0;
        for (const wchar_t* suffix : suffixes) {
            const fs::path from = Besides(file, suffix);
            if (error != 0 || !Exists(from))
                continue;
            error = Move(from, Besides(target, suffix));
            if (error == 0)
                moved.emplace_back(from, Besides(target, suffix));
        }
        if (error == 0)
            error = Move(file, target);
        if (error == 0) {
            *movedTo = target;
            return Result();
        }
        for (const auto& [from, to] : moved)
            Move(to, from);  // it stays, so it stays complete
        Result result;
        if (IsInUse(static_cast<int>(error)))
            result.status = Status::Locked;
        else if (error == ERROR_FILE_NOT_FOUND || error == ERROR_PATH_NOT_FOUND || error == ERROR_ACCESS_DENIED)
            result.status = Status::NoAccess;
        else
            result.status = Status::DiskError;
        result.text = PathText(file.filename()) + ": cannot be moved to " + PathText(target.filename()) +
                      " (error " + std::to_string(error) + ")";
        return result;
    });
}

Result Examine(const fs::path& file, const std::vector<Step>& steps) noexcept
{
    return Guarded([&] {
        fs::path full;
        std::string name;
        Result result = FullName(file, &full, &name);
        Connection connection;
        if (result.ok())
            result = Connect(full, name, SQLITE_OPEN_READWRITE, Options().waitMs, &connection);
        int version = 0;
        if (result.ok())
            result = LookAt(connection, steps.size(), true, &version);
        return result.ok() ? CompareTables(connection, steps, version) : result;
    });
}

// ------------------------------------------------------------------------------------------------
// Db
// ------------------------------------------------------------------------------------------------

Db::Db() noexcept = default;

Db::~Db() { Close(); }

Result Db::Open(const fs::path& file, const std::vector<Step>& steps, const Options& options) noexcept
{
    Close();
    opening_ = true;
    const Result opened = Guarded([&] {
        if (steps.empty())
            return Mistake("no steps to build the tables with");
        for (size_t i = 0; i < steps.size(); ++i) {
            if (steps[i].number != static_cast<int>(i) + 1 || steps[i].sql == nullptr)
                return Mistake("the steps are not numbered 1, 2, 3: number " + std::to_string(i + 1) + " is wrong or empty");
        }

        fs::path full;
        std::string name;
        Result result = FullName(file, &full, &name);
        if (!result.ok())
            return result;
        result = OpenFile(full, name, steps, options, &connection_, &isNew_, &version_);
        if (result.status == Status::Damaged) {
            const std::string damage = "cannot use " + name + ", it is damaged: " + result.text;
            fs::path movedTo;
            const Result moved = SetAside(full, &movedTo);
            if (!moved.ok())
                return Result{Status::Damaged, damage + "; it stays where it is: " + moved.text};
            setAside_ = movedTo;
            result = OpenFile(full, name, steps, options, &connection_, &isNew_, &version_);
            result.text = damage + "; it is now " + PathText(movedTo.filename()) +
                          (result.ok() ? ", and a new one was started" : ", and no new one could be started: " + result.text);
        } else if (!result.ok()) {
            result.text = "cannot open " + name + ": " + result.text;
        }
        return result;
    });
    opening_ = false;
    if (!opened.ok())
        Close();
    return opened;
}

void Db::Close() noexcept
{
    if (connection_ != nullptr && connection_->handle != nullptr) {
        // One statement left would keep the file open, and what was written waiting beside it.
        InSqlite(connection_, [this] {
            sqlite3* const handle = connection_->handle;
            while (sqlite3_stmt* const left = sqlite3_next_stmt(handle, nullptr))
                sqlite3_finalize(left);
            connection_->handle = nullptr;
            return sqlite3_close_v2(handle);  // undoes a transaction that is still open
        });
    }
    connection_.reset();
    setAside_.clear();
    isNew_ = false;
    version_ = 0;
}

bool Db::CloseAfterFault() noexcept
{
    if (opening_)
        return false;  // the connection it was making is lost, and with it the way to close it
    if (connection_ == nullptr || connection_->handle == nullptr)
        return true;
    if (connection_->calls != 0) {
        connection_->handle = nullptr;  // nobody calls SQLite with it any more
        return false;
    }
    InSqlite(connection_, [this] { return sqlite3_db_config(connection_->handle, SQLITE_DBCONFIG_NO_CKPT_ON_CLOSE, 1, nullptr); });
    Close();
    return true;
}

bool Db::IsOpen() const noexcept { return connection_ != nullptr; }
bool Db::IsNew() const noexcept { return isNew_; }
int Db::Version() const noexcept { return version_; }
const fs::path& Db::SetAsideAs() const noexcept { return setAside_; }

Result Db::Run(const char* sql) noexcept
{
    return InSqlite(connection_, [&] {
        return Guarded([&] {
            Result result = Usable(connection_.get());
            if (!result.ok())
                return result;
            return Noted(*connection_, sql != nullptr ? Execute(*connection_, sql) : Mistake("no statement to run"));
        });
    });
}

int64_t Db::LastRowId() const noexcept { return connection_ != nullptr ? sqlite3_last_insert_rowid(connection_->handle) : 0; }
int64_t Db::Changes() const noexcept { return connection_ != nullptr ? sqlite3_changes64(connection_->handle) : 0; }

// ------------------------------------------------------------------------------------------------
// Statement
// ------------------------------------------------------------------------------------------------

Statement::Statement() noexcept = default;

Statement::~Statement() { Drop(); }

// Null when the Db was closed: that has ended it already.
sqlite3_stmt* Statement::Live() const noexcept
{
    return connection_ != nullptr && connection_->handle != nullptr ? statement_ : nullptr;
}

void Statement::Drop() noexcept
{
    InSqlite(connection_, [this] { return sqlite3_finalize(Live()); });
    statement_ = nullptr;
    running_ = false;
}

Statement::Statement(Statement&& other) noexcept { *this = std::move(other); }

Statement& Statement::operator=(Statement&& other) noexcept
{
    std::swap(connection_, other.connection_);
    std::swap(statement_, other.statement_);
    std::swap(running_, other.running_);
    std::swap(outcome_, other.outcome_);
    return *this;
}

Result Statement::Prepare(Db& db, std::string_view sql) noexcept
{
    Drop();
    const Result prepared = InSqlite(db.connection_, [&] { return Guarded([&] {
        connection_ = db.connection_;
        Result result = Usable(connection_.get());
        if (!result.ok())
            return result;
        const char* rest = nullptr;
        const int code = sqlite3_prepare_v2(connection_->handle, sql.data(), static_cast<int>(sql.size()), &statement_, &rest);
        if (code != SQLITE_OK) {
            result = Failure(*connection_, code, sql);
        } else if (statement_ == nullptr) {
            result = Mistake("no statement to prepare");
        } else if (std::any_of(rest, sql.data() + sql.size(), [](char c) { return static_cast<unsigned char>(c) > ' ' && c != ';'; })) {
            result = Mistake("more than one statement in: " + OneLine(sql, 160));
        }
        return Noted(*connection_, std::move(result));
    }); });
    Guarded([&] {
        outcome_ = prepared.ok() ? Mistake("the statement was not started") : prepared;
        return Result();
    });
    if (!prepared.ok())
        Drop();
    return prepared;
}

void Statement::Begin(int values) noexcept
{
    running_ = false;
    if (statement_ == nullptr) {
        if (outcome_.ok())
            outcome_ = Guarded([] { return Mistake("no statement was prepared"); });
        return;  // what Prepare() said still stands
    }
    outcome_ = InSqlite(connection_, [&] { return Guarded([&] {
        sqlite3_reset(Live());
        Result result = Usable(connection_.get());
        if (!result.ok())
            return result;
        sqlite3_clear_bindings(statement_);
        const int places = sqlite3_bind_parameter_count(statement_);
        if (values != places)
            result = Mistake("wrong number of values (" + std::to_string(values) + " for " + std::to_string(places) +
                             " places) in: " + OneLine(sqlite3_sql(statement_), 160));
        return Noted(*connection_, std::move(result));
    }); });
    running_ = outcome_.ok();
}

bool Statement::Next() noexcept
{
    if (!running_)
        return false;
    bool row = false;
    outcome_ = InSqlite(connection_, [&] { return Guarded([&] {
        Result result = Usable(connection_.get());
        if (!result.ok())
            return result;
        const int code = sqlite3_step(statement_);
        row = code == SQLITE_ROW;
        if (!row && code != SQLITE_DONE)
            result = Noted(*connection_, Failure(*connection_, code, sqlite3_sql(statement_)));
        return result;
    }); });
    if (!row)
        Stop();
    return row;
}

void Statement::Stop() noexcept
{
    running_ = false;
    InSqlite(connection_, [this] { return sqlite3_reset(Live()); });
}

Result Statement::Finish() noexcept
{
    while (Next()) {}
    return Guarded([&] { return outcome_; });
}

void Statement::Bound(int code) noexcept
{
    if (code == SQLITE_OK)
        return;
    running_ = false;
    outcome_ = Guarded([&] { return Noted(*connection_, Failure(*connection_, code, sqlite3_sql(statement_))); });
}

void Statement::BindNull(int place) noexcept
{
    if (running_)
        Bound(InSqlite(connection_, [&] { return sqlite3_bind_null(statement_, place); }));
}

void Statement::BindInt(int place, int64_t value) noexcept
{
    if (running_)
        Bound(InSqlite(connection_, [&] { return sqlite3_bind_int64(statement_, place, value); }));
}

void Statement::BindReal(int place, double value) noexcept
{
    if (running_)
        Bound(InSqlite(connection_, [&] { return sqlite3_bind_double(statement_, place, value); }));
}

// A null pointer would be stored as NULL, which an empty text is not.
void Statement::BindText(int place, std::string_view value) noexcept
{
    if (running_)
        Bound(InSqlite(connection_, [&] {
            return sqlite3_bind_text64(statement_, place, value.empty() ? "" : value.data(), value.size(), SQLITE_TRANSIENT, SQLITE_UTF8);
        }));
}

void Statement::BindBlob(int place, Blob value) noexcept
{
    if (running_)
        Bound(InSqlite(connection_, [&] {
            return sqlite3_bind_blob64(statement_, place, value.size == 0 ? "" : value.data, value.size, SQLITE_TRANSIENT);
        }));
}

// SQLite takes a null statement, a column that is not there, or no row at all for a NULL.
int64_t Statement::Int(int column) const noexcept
{
    return InSqlite(connection_, [&] { return sqlite3_column_int64(Live(), column); });
}
double Statement::Real(int column) const noexcept
{
    return InSqlite(connection_, [&] { return sqlite3_column_double(Live(), column); });
}
bool Statement::IsNull(int column) const noexcept
{
    return InSqlite(connection_, [&] { return sqlite3_column_type(Live(), column); }) == SQLITE_NULL;
}

std::string_view Statement::Text(int column) const noexcept
{
    return InSqlite(connection_, [&] {
        const unsigned char* text = sqlite3_column_text(Live(), column);
        return text == nullptr ? std::string_view()
                               : std::string_view(reinterpret_cast<const char*>(text), static_cast<size_t>(sqlite3_column_bytes(statement_, column)));
    });
}

std::string_view Statement::Bytes(int column) const noexcept
{
    return InSqlite(connection_, [&] {
        const void* bytes = sqlite3_column_blob(Live(), column);
        return bytes == nullptr ? std::string_view()
                                : std::string_view(static_cast<const char*>(bytes), static_cast<size_t>(sqlite3_column_bytes(statement_, column)));
    });
}

// ------------------------------------------------------------------------------------------------
// Transaction
// ------------------------------------------------------------------------------------------------

Transaction::Transaction(Db& db) noexcept
{
    refused_ = InSqlite(db.connection_, [&] { return Guarded([&] {
        Connection* const connection = db.connection_.get();
        if (connection == nullptr || connection->handle == nullptr)
            return Mistake("no database is open");
        if (connection->inTransaction)
            return Noted(*connection, Mistake(connection->label + "a transaction inside a transaction"));
        connection_ = db.connection_;
        connection->inTransaction = true;
        connection->spoiled = Result();
        // IMMEDIATE: becomes the writer now, or says it cannot, instead of somewhere in the middle.
        connection->spoiled = Execute(*connection, "BEGIN IMMEDIATE");
        return Result();
    }); });
}

Transaction::~Transaction() { End(); }

void Transaction::End() noexcept
{
    if (connection_ == nullptr)
        return;
    InSqlite(connection_, [this] {
        return connection_->handle != nullptr && sqlite3_get_autocommit(connection_->handle) == 0
                   ? sqlite3_exec(connection_->handle, "ROLLBACK", nullptr, nullptr, nullptr)
                   : SQLITE_OK;
    });
    connection_->inTransaction = false;
    connection_->spoiled = Result();
    connection_.reset();
}

Result Transaction::Commit() noexcept
{
    const Result committed = InSqlite(connection_, [&] { return Guarded([&] {
        if (!refused_.ok())
            return refused_;
        if (connection_ == nullptr)
            return Mistake("the transaction is over");
        const Result usable = Usable(connection_.get());
        return usable.ok() ? Execute(*connection_, "COMMIT") : usable;
    }); });
    End();
    return committed;
}

}  // namespace tv::store
