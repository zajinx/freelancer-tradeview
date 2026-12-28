// The plugin's own memory: one database in one file, by way of SQLite (third_party/sqlite).
//
// Only the mechanism is here. Which tables there are is the caller's business: Open() is handed
// a list of numbered steps that build the tables, and runs the ones a file has not had yet.
//
//   const std::vector<tv::store::Step> steps = {{1, "CREATE TABLE trip(id INTEGER PRIMARY KEY, place TEXT, credits INTEGER)"}};
//   tv::store::Db db;
//   tv::store::Result r = db.Open(folder / "computer.db", steps);
//   if (!r.text.empty()) Log("%s", r.text.c_str());   // also after a success: a damaged file was replaced
//   if (!r.ok()) return;                              // carry on without memory
//
//   tv::store::Transaction all(db);                   // everything from here to Commit, or nothing
//   tv::store::Statement add;
//   add.Prepare(db, "INSERT INTO trip(place, credits) VALUES(?, ?)");
//   for (const Trip& trip : trips) add.Run(trip.place, trip.credits);
//   r = all.Commit();                                 // says so if anything since `all` went wrong
//
//   tv::store::Statement list;
//   list.Prepare(db, "SELECT place, credits FROM trip WHERE credits > ?");
//   list.Start(1000);
//   while (list.Next()) Show(list.Text(0), list.Int(1));
//   if (!list.Outcome().ok()) ...                     // the rows broke off: not all of them were read
//
// THREADS. Nothing here starts a thread or guards against two. The caller has to keep to this:
//   - A Db, with every Statement and Transaction made from it, is used by one thread at a time,
//     also for reading. It may be handed to another thread once the first is done with it.
//   - A second thread that wants to read opens a Db of its own on the same file. Readers and the
//     writer do not hold each other up; a reader sees what was committed when its rows began.
//   - One writer at a time: a second one, in this process or another, waits Options::waitMs and
//     then gets Status::Locked.
//   - Every call may read or write the disk, and may wait. Never call any of this from the thread
//     the game draws on, and never from DllMain.
//   - The process may end at any moment, with a Db open or in the middle of a transaction: what
//     was committed is kept, the rest is gone, and the next Open() puts the file in order.
//
// Nothing here throws. Every failure is a Result with one line of text for the log.
#pragma once

#include <cstddef>
#include <cstdint>
#include <filesystem>
#include <memory>
#include <optional>
#include <string>
#include <string_view>
#include <type_traits>
#include <vector>

struct sqlite3_stmt;

namespace tv::store {

enum class Status {
    Ok,
    NoAccess,   // no such folder, or the file or folder may not be written
    Locked,     // somebody else has the file: a second copy of the game, most likely. Can be tried again
    TooNew,     // written by a newer version than this one; left exactly as it is
    Damaged,    // not a database, or a broken one: SQLite could read all it wanted of it, and what it read is wrong
    DiskFull,
    DiskError,  // Windows could not read or write the file, or a part of it: what is in it nobody knows. Can be tried again
    Failed,     // anything else: a mistake in the SQL, a rule of the tables broken, out of memory
};

const char* StatusName(Status status) noexcept;

struct Result {
    Status status = Status::Ok;
    std::string text;  // one line for the log, UTF-8; empty when there is nothing to say
    // With Status::Failed: the statement and the tables of this file do not go together (no such column), or its rows break
    // a rule of the tables. It is no use trying that again with this file.
    bool misfit = false;

    bool ok() const noexcept { return status == Status::Ok; }
};

// One change to the tables. Steps are numbered 1, 2, 3 and so on without a gap, and the file
// remembers the number of the last one it had (PRAGMA user_version). A step that has been in a
// released version is never edited again: what comes later is a new step.
//
// Each step runs in a transaction of its own, so it is done whole or not at all, and must not
// begin or end one itself. References between tables are not enforced while it runs, so that a
// table can be rebuilt (new table, copy, drop, rename) without its children being touched; they
// are checked before the step is kept, and a step that leaves a row pointing at nothing fails.
struct Step {
    int number;
    const char* sql;  // any number of statements
};

struct Options {
    int waitMs = 2000;  // how long to wait for somebody else's write before giving up with Locked
    bool check = true;  // read the whole file for damage when opening it
};

struct Connection;  // db.cpp

class Db {
public:
    Db() noexcept;
    ~Db();
    Db(const Db&) = delete;
    Db& operator=(const Db&) = delete;

    // Opens the file, or makes it if it is not there (its folder has to be), and brings its
    // tables up to the last of `steps`. After a failure the Db is closed and:
    //   NoAccess, Locked, DiskFull, DiskError, Failed   the file is as it was, or at an earlier
    //                                                   step, whole
    //   TooNew                                          the file was not written to
    //   Damaged                                         the file is damaged and could not be
    //                                                   moved out of the way; it is where it was
    // A damaged file that can be moved is not a failure: it is set aside (see SetAside), a new
    // one is started, and Open() succeeds with a text that says so.
    Result Open(const std::filesystem::path& file, const std::vector<Step>& steps, const Options& options = Options()) noexcept;

    // Undoes a transaction still open and ends every Statement; those can only be prepared again.
    void Close() noexcept;

    // The same for a caller that has just caught a fault (a structured exception, which runs no destructors) while this
    // was in use. If the fault was in the caller's own code, SQLite was between two calls and is as sound as ever: the
    // file is closed, and an unfinished transaction is undone. Nothing is worked into the file on the way; the next
    // Open() sees to that. If it was in the middle of a call, nobody knows what state SQLite is in: then this does nothing
    // and says false, the file stays open until the process ends, and Close() leaves it alone too. True if there is
    // nothing open. The caller guards the call against another fault.
    bool CloseAfterFault() noexcept;

    bool IsOpen() const noexcept;
    bool IsNew() const noexcept;     // the file had no tables before this Open(): there is everything to fill in
    int Version() const noexcept;    // the number of the last step the file has had
    const std::filesystem::path& SetAsideAs() const noexcept;  // where Open() moved a damaged file; empty if it did not

    // Runs one or more statements that take no values and whose rows, if any, do not matter.
    Result Run(const char* sql) noexcept;

    int64_t LastRowId() const noexcept;  // the row the last INSERT made
    int64_t Changes() const noexcept;    // how many rows the last INSERT, UPDATE or DELETE touched

private:
    friend class Statement;
    friend class Transaction;
    std::shared_ptr<Connection> connection_;
    std::filesystem::path setAside_;
    bool opening_ = false;  // Open() is at work, or was when a fault broke it off
    bool isNew_ = false;
    int version_ = 0;
};

// Moves a database file out of the way, with what belongs to it: computer.db becomes
// computer.db.damaged-2026-12-27, or -2, -3 and so on behind that when the name is taken. Nothing
// is deleted or replaced. Open() does this by itself; it is here for a caller that is told
// Status::Damaged later on, by a statement: close the Db, set the file aside, open again.
// Fails when somebody has the file open; it is then where it was.
Result SetAside(const std::filesystem::path& file, std::filesystem::path* movedTo) noexcept;

// Whose fault it is that a file cannot be used: for a caller whose statements fail again and again on a file that can be opened.
// Damaged: the file's. It is broken; or its tables, and what hangs on them, are not those the steps make (others beside them do not count);
// or its rows refer to nothing. Ok: nothing is wrong with it, so it is the statement's. Anything else: it cannot be said just now.
// Nothing is written.
Result Examine(const std::filesystem::path& file, const std::vector<Step>& steps) noexcept;

// Bytes to store as they are. Text goes in as any kind of string.
struct Blob {
    const void* data = nullptr;
    size_t size = 0;
};

// One SQL statement with a ? for each value. Prepare it once and run it as often as needed.
// Values: whole numbers up to 64 bits signed, bool, enums, float and double, strings (UTF-8;
// copied), Blob, nullptr, and std::optional of any of these (NULL when empty).
class Statement {
public:
    Statement() noexcept;
    ~Statement();
    Statement(Statement&&) noexcept;
    Statement& operator=(Statement&&) noexcept;

    Result Prepare(Db& db, std::string_view sql) noexcept;

    // Runs the statement to its end with these values, one for each ?.
    template <class... Values>
    Result Run(const Values&... values) noexcept
    {
        Start(values...);
        return Finish();
    }

    // For a statement that gives rows: Start with the values, then Next() until it says false.
    // Then look at Outcome(): it says whether the rows ended or broke off.
    template <class... Values>
    void Start(const Values&... values) noexcept
    {
        Begin(static_cast<int>(sizeof...(values)));
        [[maybe_unused]] int place = 0;
        (Bind(++place, values), ...);
    }
    bool Next() noexcept;
    const Result& Outcome() const noexcept { return outcome_; }

    // Ends the reading before the last row. Rows that are being read keep the file from being
    // tidied, so a loop that is left early should be followed by this (or by the Statement's end).
    void Stop() noexcept;

    // The columns of the row Next() went to, counted from 0. NULL reads as 0 or as nothing.
    // What Text() and Bytes() point at is good until the next call on this Statement.
    int64_t Int(int column) const noexcept;
    double Real(int column) const noexcept;
    std::string_view Text(int column) const noexcept;
    std::string_view Bytes(int column) const noexcept;
    bool IsNull(int column) const noexcept;

private:
    sqlite3_stmt* Live() const noexcept;
    void Drop() noexcept;
    void Begin(int values) noexcept;
    Result Finish() noexcept;
    void BindNull(int place) noexcept;
    void BindInt(int place, int64_t value) noexcept;
    void BindReal(int place, double value) noexcept;
    void BindText(int place, std::string_view value) noexcept;
    void BindBlob(int place, Blob value) noexcept;
    void Bound(int code) noexcept;

    template <class T> struct IsOptional : std::false_type {};
    template <class T> struct IsOptional<std::optional<T>> : std::true_type {};

    template <class T>
    void Bind(int place, const T& value) noexcept
    {
        if constexpr (std::is_same_v<T, std::nullptr_t> || std::is_same_v<T, std::nullopt_t>) {
            BindNull(place);
        } else if constexpr (IsOptional<T>::value) {
            if (value)
                Bind(place, *value);
            else
                BindNull(place);
        } else if constexpr (std::is_enum_v<T>) {
            Bind(place, static_cast<std::underlying_type_t<T>>(value));
        } else if constexpr (std::is_integral_v<T>) {
            static_assert(sizeof(T) < 8 || std::is_signed_v<T>, "SQLite's whole numbers are signed 64-bit");
            BindInt(place, static_cast<int64_t>(value));
        } else if constexpr (std::is_floating_point_v<T>) {
            BindReal(place, static_cast<double>(value));
        } else if constexpr (std::is_same_v<T, Blob>) {
            BindBlob(place, value);
        } else if constexpr (std::is_pointer_v<T>) {  // const char*
            if (value != nullptr)
                BindText(place, std::string_view(value));
            else
                BindNull(place);
        } else {
            BindText(place, std::string_view(value));
        }
    }

    std::shared_ptr<Connection> connection_;
    sqlite3_stmt* statement_ = nullptr;
    bool running_ = false;  // started, and not at its end
    Result outcome_;
};

// All or nothing: what is written between the start of a Transaction and its Commit() is kept
// together, or undone when the Transaction ends without one. Also much faster than one by one.
//
// The first failure inside it, of any statement, spoils it: whatever runs after that fails with
// the same Result and so does Commit(), so it is enough to look at what Commit() says. One that
// could not begin (Locked) is spoiled from the start. One at a time per Db.
class Transaction {
public:
    explicit Transaction(Db& db) noexcept;
    ~Transaction();
    Transaction(const Transaction&) = delete;
    Transaction& operator=(const Transaction&) = delete;

    Result Commit() noexcept;

private:
    void End() noexcept;

    std::shared_ptr<Connection> connection_;  // empty once it is over
    Result refused_;                          // why this one never began, if it did not
};

}  // namespace tv::store
