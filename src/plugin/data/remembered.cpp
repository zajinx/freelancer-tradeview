#include "remembered.h"

#include <windows.h>

#include <algorithm>
#include <cstring>
#include <optional>
#include <system_error>
#include <tuple>
#include <utility>

#include "fldata/savegame.h"
#include "snapshot_code.h"

namespace tv::data {
namespace {

using store::Result;
using store::Status;

// How the tables came to be what they are, one step after another. A step that was in a released version
// is never changed: whatever is new is a new step at the end.
const std::vector<store::Step> kSteps = {
    {1,
     "CREATE TABLE save(\n"
     "  id INTEGER PRIMARY KEY,\n"
     "  content INTEGER NOT NULL UNIQUE,        -- fl::Snapshot::content: the same save is here once\n"
     "  parent INTEGER REFERENCES save(id),     -- the save it follows; none where a career begins\n"
     "  base INTEGER REFERENCES save(id),       -- the save its bytes are the difference to; none: they are whole\n"
     "  file TEXT NOT NULL,                     -- the file it was read from,\n"
     "  written INTEGER NOT NULL,               --   when that was last written then (100 ns since 1601, UTC)\n"
     "  size INTEGER NOT NULL,                  --   and its length\n"
     "  folder INTEGER NOT NULL,                -- which save folder that was in: a fingerprint of its path; 0: not known\n"
     "  taken INTEGER NOT NULL,                 -- when it was read (100 ns since 1601, UTC)\n"
     "  saved_at INTEGER NOT NULL,              -- when the game made it (100 ns since 1601, local time)\n"
     "  seconds REAL NOT NULL,                  -- time played\n"
     "  clock REAL NOT NULL,                    -- the game's own clock, seconds\n"
     "  pilot TEXT NOT NULL,\n"
     "  system TEXT NOT NULL,\n"
     "  docked_at TEXT NOT NULL,                -- the base; empty in space\n"
     "  credits REAL NOT NULL,\n"
     "  level INTEGER NOT NULL,\n"
     "  title TEXT NOT NULL,                    -- what the player called it,\n"
     "  title_id INTEGER NOT NULL,              --   or the number of the game's own title\n"
     "  story INTEGER NOT NULL,                 -- the point of the story (MissionNum); -1: not said\n"
     "  seen INTEGER NOT NULL,                  -- places visited, ships destroyed and missions, added up\n"
     "  marks INTEGER NOT NULL                  -- things on the map\n"
     ");\n"
     "CREATE TABLE save_bytes(\n"
     "  save INTEGER PRIMARY KEY REFERENCES save(id),\n"
     "  bytes BLOB NOT NULL                     -- a checksum, and the rest of the snapshot (snapshot_code.h)\n"
     ");\n"},
};

const char kList[] =
    "SELECT id, content, parent, base, file, written, size, folder, taken, saved_at, seconds, clock, pilot, system, docked_at, credits, level, title, "
    "title_id, story, seen, marks FROM save";  // in any order: Load() puts them in the one the code goes by
const char kAddSave[] =
    "INSERT INTO save(content, parent, base, file, written, size, folder, taken, saved_at, seconds, clock, pilot, system, docked_at, credits, level, "
    "title, title_id, story, seen, marks) VALUES(?, ?, ?, ?, ?, ?, ?, ?, ?, ?, ?, ?, ?, ?, ?, ?, ?, ?, ?, ?, ?)";

// One save that is whole and then so many less one that are differences, each to the one before: to read a save, all
// that lead up to it have to be read, and when one is damaged those that follow go with it.
constexpr int kMostOnEnd = 8;
constexpr size_t kLongestWay = 64;  // whatever the file says, no save takes the reading of more than so many
constexpr size_t kKept = 8;
constexpr int kNone = -1;

std::optional<int64_t> OrNull(int64_t id) { return id != 0 ? std::optional<int64_t>(id) : std::nullopt; }

template <class List>
auto& Nth(List& list, int i)
{
    return list[static_cast<size_t>(i)];
}

bool MadeBefore(const fl::Snapshot& a, const fl::Snapshot& b)
{
    return std::tie(a.savedAt, a.pilot.secondsPlayed, a.file) < std::tie(b.savedAt, b.pilot.secondsPlayed, b.file);
}

int64_t Now()
{
    FILETIME now;
    GetSystemTimeAsFileTime(&now);
    return static_cast<int64_t>((static_cast<uint64_t>(now.dwHighDateTime) << 32) + now.dwLowDateTime);
}

// Whether the plugin was there when the game made the save: it was read within minutes, from the file the game had
// written. All that had been taken in by then had been made by then too.
bool WasThere(uint64_t savedAt, int64_t written, int64_t taken)
{
    constexpr int64_t kSecond = 10000000;
    return written > 0 && fl::IsTheGamesOwn(savedAt, static_cast<uint64_t>(written)) && taken >= written - 5 * kSecond &&
           taken - written <= 600 * kSecond;
}

// What the columns hold.
fl::Snapshot Listed(const fl::Snapshot& save)
{
    fl::Snapshot listed;
    listed.file = save.file;
    listed.content = save.content;
    listed.savedAt = save.savedAt;
    listed.written = save.written;
    listed.gameSeconds = save.gameSeconds;
    listed.pilot.name = save.pilot.name;
    listed.pilot.system = save.pilot.system;
    listed.pilot.base = save.pilot.base;
    listed.pilot.money = save.pilot.money;
    listed.pilot.rank = save.pilot.rank;
    listed.pilot.title = save.pilot.title;
    listed.pilot.description = save.pilot.description;
    listed.pilot.missionNum = save.pilot.missionNum;
    listed.pilot.secondsPlayed = save.pilot.secondsPlayed;
    return listed;
}

Result Ask(store::Db& db, const char* sql, int64_t* answer)
{
    store::Statement ask;
    ask.Prepare(db, sql);
    ask.Start();
    *answer = ask.Next() ? ask.Int(0) : 0;
    return ask.Outcome();
}

}  // namespace

// ------------------------------------------------------------------------------------------------
// Opening, and the list
// ------------------------------------------------------------------------------------------------

std::string Remembered::Name() const { return fl::PathText(file_.filename()); }

Result Remembered::Examine() const { return store::Examine(file_, kSteps); }

Result Remembered::Open()
{
    Close();
    store::Options options;
    options.check = !checked_;
    const Result opened = db_.Open(file_, kSteps, options);
    if (!opened.ok())
        return opened;
    if (db_.IsNew()) {  // or a new one in the place of a damaged one
        broken_.clear();
        checked_ = false;
    }
    const size_t leftOut = broken_.size();
    Result result = GiveNumbers();
    if (result.ok())
        result = Load();
    if (result.ok() && !checked_)
        result = FindBroken();
    if (result.ok())
        result = Settle();
    if (!result.ok()) {
        Close();
        return result;
    }
    checked_ = true;
    result.text = opened.text;
    const auto say = [&](size_t count, const char* what) {
        result.text += (result.text.empty() ? "" : "; ") + Name() + ": " + std::to_string(count) + " of the remembered saves " + what;
    };
    if (broken_.size() > leftOut)
        say(broken_.size(), "cannot be read back and are left out");
    if (!replaced_.empty())
        say(replaced_.size(), "followed one they cannot follow, and were given their place anew");
    return result;
}

void Remembered::Close()
{
    bytesOf_ = store::Statement();
    prepared_ = false;
    db_.Close();
    list_ = std::vector<fl::Snapshot>();
    rows_ = std::vector<Row>();
    stones_ = std::vector<fl::Milestone>();
    replaced_.clear();
    clockMoved_ = false;
    at_ = std::unordered_map<int64_t, int>();
    known_ = std::unordered_map<uint64_t, int64_t>();
    kept_ = std::vector<Kept>();
    nextKept_ = 0;
}

// The numbers of the rows are SQLite's own, from 1 up: the later a save was taken in, the greater its number. 0 stands for "none", in
// the file and here, and it is what SQLite gives out after a greatest number of -1; and once there is a row of the greatest number there
// can be, it gives out others at random. Should there be such rows nevertheless (the file was changed by hand), they are given other
// numbers: 0 and those below it, in the order they were taken in, the lowest that are free, which are the ones they had unless
// others are gone; those that are far too great, however many, the next ones after the others.
Result Remembered::GiveNumbers()
{
    const std::string sane = std::to_string(int64_t(1) << 53);
    int64_t odd = 0;
    Result result = Ask(db_, ("SELECT count(*) FROM save WHERE id <= 0 OR id > " + sane).c_str(), &odd);
    if (!result.ok() || odd == 0)
        return result;
    std::vector<int64_t> good, low, tooGreat;
    const auto list = [this](const std::string& sql, std::vector<int64_t>* ids) {
        store::Statement rows;
        const Result prepared = rows.Prepare(db_, sql);
        if (!prepared.ok())
            return prepared;
        rows.Start();
        while (rows.Next())
            ids->push_back(rows.Int(0));
        return rows.Outcome();
    };
    result = list("SELECT id FROM save WHERE id BETWEEN 1 AND " + sane + " ORDER BY id", &good);
    if (result.ok())
        result = list("SELECT id FROM save WHERE id <= 0 ORDER BY taken, written, id", &low);
    if (result.ok())
        result = list("SELECT id FROM save WHERE id > " + sane + " ORDER BY id", &tooGreat);
    if (!result.ok())
        return result;
    std::vector<std::pair<int64_t, int64_t>> moves;  // from, to; none of the numbers they go to is in use
    int64_t number = 0;
    auto inUse = good.begin();
    for (const int64_t id : low) {
        for (++number; inUse != good.end() && *inUse == number; ++number)
            ++inUse;
        moves.emplace_back(id, number);
    }
    number = std::max(number, good.empty() ? int64_t(0) : good.back());
    for (const int64_t id : tooGreat)
        moves.emplace_back(id, ++number);

    // References are not looked at meanwhile: they may name the number it had, or one that is not there at all.
    result = db_.Run("PRAGMA foreign_keys = OFF");
    if (!result.ok())
        return result;
    result = [&] {
        store::Transaction all(db_);
        Result step = db_.Run("CREATE TEMP TABLE moved(was INTEGER PRIMARY KEY, now INTEGER NOT NULL)");
        store::Statement put;
        if (step.ok())
            step = put.Prepare(db_, "INSERT INTO temp.moved(was, now) VALUES(?, ?)");
        for (const auto& [was, now] : moves)
            if (step.ok())
                step = put.Run(was, now);
        for (const char* sql : {"UPDATE save SET id = (SELECT now FROM temp.moved WHERE was = save.id) WHERE id IN (SELECT was FROM temp.moved)",
                                "UPDATE OR REPLACE save_bytes SET save = (SELECT now FROM temp.moved WHERE was = save_bytes.save) WHERE save IN (SELECT was FROM temp.moved)",
                                "UPDATE save SET parent = (SELECT now FROM temp.moved WHERE was = save.parent) WHERE parent IN (SELECT was FROM temp.moved)",
                                "UPDATE save SET base = (SELECT now FROM temp.moved WHERE was = save.base) WHERE base IN (SELECT was FROM temp.moved)",
                                "DROP TABLE temp.moved"})
            if (step.ok())
                step = db_.Run(sql);
        return step.ok() ? all.Commit() : step;
    }();
    const Result on = db_.Run("PRAGMA foreign_keys = ON");
    return result.ok() ? on : result;
}

// Saves are taken in soon after they are made, one look at the folder after the other, and the numbers say in which order.
// But a file that was held by another program at one look is read at a later one: `row` was, if `other`, which was made after it by
// its file's date, was taken in before it. (A clock put back in between shows: the taking in is earlier then, too.)
bool Remembered::WasHeldUp(const Row& row, const Row& other, const fl::Milestone& others)
{
    constexpr int64_t kFewLooks = 64;
    return other.id < row.id && other.id + kFewLooks >= row.id && others.witnessed && other.written > row.written && other.taken <= row.taken;
}

Result Remembered::Load()
{
    list_.clear();
    rows_.clear();
    stones_.clear();
    at_.clear();
    known_.clear();
    replaced_.clear();
    clockMoved_ = false;
    newest_ = 0;
    Result result = Ask(db_, "PRAGMA data_version", &version_);  // before the rows: what is written meanwhile then shows
    if (!result.ok())
        return result;
    struct Entry {
        fl::Snapshot save;
        Row row;
        fl::Milestone stone;
    };
    std::vector<Entry> entries;  // they are long, so it is the pointers to them that are put in order
    store::Statement rows;
    rows.Prepare(db_, kList);
    rows.Start();
    while (rows.Next()) {
        Entry entry;
        fl::Snapshot& save = entry.save;
        Row& row = entry.row;
        row.id = rows.Int(0);
        if (row.id <= 0)
            continue;  // it came after Open(), which gives such a one another number: a way through the parents would not end at 0
        save.content = static_cast<uint64_t>(rows.Int(1));
        row.parent = rows.Int(2);
        row.base = rows.Int(3);
        save.file = rows.Text(4);
        row.written = rows.Int(5);
        row.size = rows.Int(6);
        row.folder = static_cast<uint32_t>(rows.Int(7));
        row.taken = rows.Int(8);
        save.savedAt = static_cast<uint64_t>(rows.Int(9));
        save.written = static_cast<uint64_t>(row.written);
        save.pilot.secondsPlayed = rows.Real(10);
        save.gameSeconds = rows.Real(11);
        save.pilot.name = rows.Text(12);
        save.pilot.system = rows.Text(13);
        save.pilot.base = rows.Text(14);
        save.pilot.money = rows.Real(15);
        save.pilot.rank = static_cast<int>(rows.Int(16));
        save.pilot.title = rows.Text(17);
        save.pilot.description = static_cast<uint32_t>(rows.Int(18));
        save.pilot.missionNum = static_cast<int>(rows.Int(19));
        entry.stone = fl::MilestoneOf(save);
        entry.stone.seen = std::clamp<int64_t>(rows.Int(20), 0, int64_t(1) << 40);  // so that no sum of these can run over
        entry.stone.marks = static_cast<int>(std::clamp<int64_t>(rows.Int(21), 0, 1 << 30));
        entry.stone.order = row.id;
        entry.stone.witnessed = WasThere(save.savedAt, row.written, row.taken);
        newest_ = std::max(newest_, row.id);
        entries.push_back(std::move(entry));
    }
    if (!rows.Outcome().ok())
        return rows.Outcome();
    std::vector<Entry*> order;
    for (Entry& entry : entries)
        order.push_back(&entry);
    std::sort(order.begin(), order.end(), [](const Entry* a, const Entry* b) {
        return MadeBefore(a->save, b->save) || (!MadeBefore(b->save, a->save) && a->row.id < b->row.id);
    });
    list_.reserve(entries.size());
    for (Entry* const entry : order) {
        at_[entry->row.id] = static_cast<int>(rows_.size());
        known_[entry->save.content] = entry->row.id;
        rows_.push_back(entry->row);
        stones_.push_back(entry->stone);
        list_.push_back(std::move(entry->save));
    }
    std::vector<int> seen;  // those somebody was there for, in the order they were taken in
    for (int i = 0; i < static_cast<int>(rows_.size()); ++i)
        if (Nth(stones_, i).witnessed)
            seen.push_back(i);
    std::sort(seen.begin(), seen.end(), [this](int a, int b) { return Nth(rows_, a).id < Nth(rows_, b).id; });
    for (size_t i = 1; i < seen.size(); ++i) {
        const auto heldUp = [&](int other) { return WasHeldUp(Nth(rows_, seen[i]), Nth(rows_, other), Nth(stones_, other)); };
        const size_t few = std::min<size_t>(i, 64);  // as many as that looks back over
        const auto end = seen.begin() + static_cast<std::ptrdiff_t>(i);
        if (std::any_of(end - static_cast<std::ptrdiff_t>(few), end, heldUp))
            Nth(stones_, seen[i]).witnessed = false;
    }
    clock_.SetAll(&stones_);

    // A parent has less time played than its child, so none that passes here can be part of a ring.
    for (int i = 0; i < static_cast<int>(rows_.size()); ++i) {
        Row& row = Nth(rows_, i);
        const int parent = At(row.parent);
        if (row.parent == 0 || (parent != kNone && fl::MayFollow(stones_, parent, i)))
            continue;
        row.parent = 0;
        replaced_.push_back(row.id);
    }
    return Result();
}

int Remembered::At(int64_t id) const
{
    const auto it = at_.find(id);
    return it != at_.end() ? it->second : kNone;
}

bool Remembered::Knows(const std::string& file, int64_t written, int64_t size, uint64_t* content) const
{
    for (size_t i = 0; i < rows_.size(); ++i) {
        if (rows_[i].written != written || rows_[i].size != size || list_[i].file != file)
            continue;
        if (content != nullptr)
            *content = list_[i].content;
        return true;
    }
    return false;
}

fl::Lineage Remembered::Lineage(uint32_t folder, const std::unordered_set<uint64_t>& here) const
{
    std::vector<int> parents;
    std::vector<char> wanted;
    parents.reserve(rows_.size());
    for (size_t i = 0; i < rows_.size(); ++i) {
        parents.push_back(At(rows_[i].parent));
        wanted.push_back((folder != 0 && rows_[i].folder == folder) || here.count(list_[i].content) != 0);
    }
    fl::Lineage lineage = fl::LineageOf(parents, fl::OrderMade(stones_, wanted), wanted);
    lineage.againstClock = fl::AgainstTheClock(stones_, lineage.parent);
    return lineage;
}

// ------------------------------------------------------------------------------------------------
// The bytes of a save
// ------------------------------------------------------------------------------------------------

// *out is null if they do not read back; the result only tells of the database.
Result Remembered::Bytes(int save, const std::string** out)
{
    *out = nullptr;
    const auto kept = [this](int64_t id) -> const std::string* {
        for (const Kept& one : kept_)
            if (one.id == id)
                return &one.bytes;
        return nullptr;
    };
    // From this save back to one that is whole, or still at hand.
    static const std::string kNothing;
    const std::string* from = nullptr;
    std::vector<int> way;
    for (int at = save; from == nullptr;) {
        from = kept(Nth(rows_, at).id);
        if (from != nullptr)
            break;
        way.push_back(at);
        const int64_t base = Nth(rows_, at).base;
        if (base == 0)
            from = &kNothing;
        else if ((at = At(base)) == kNone || way.size() >= kLongestWay)
            return Result();
    }
    kept_.resize(kKept);
    for (auto it = way.rbegin(); it != way.rend(); ++it) {
        const int64_t id = Nth(rows_, *it).id;
        if (!prepared_) {
            const Result ready = bytesOf_.Prepare(db_, "SELECT bytes FROM save_bytes WHERE save = ?");
            if (!ready.ok())
                return ready;
            prepared_ = true;
        }
        bytesOf_.Start(id);
        const bool there = bytesOf_.Next();
        if (!there && !bytesOf_.Outcome().ok())
            return bytesOf_.Outcome();
        const std::string_view stored = there ? bytesOf_.Bytes(0) : std::string_view();
        uint32_t sum = 0;
        Kept& next = kept_[nextKept_];  // never the one `from` is: that was filled just before, or is not of these
        next.id = 0;
        bool good = stored.size() > sizeof(sum);
        if (good) {
            std::memcpy(&sum, stored.data(), sizeof(sum));
            std::string bytes;
            good = Rebuild(*from, stored.substr(sizeof(sum)), &bytes) && Checksum(bytes) == sum;
            next.bytes = std::move(bytes);
        }
        bytesOf_.Stop();
        if (!good)
            return Result();
        next.id = id;
        from = &next.bytes;
        nextKept_ = (nextKept_ + 1) % kKept;
    }
    *out = from;
    return Result();
}

Result Remembered::Whole(int save, fl::Snapshot* out)
{
    if (!IsOpen() || save < 0 || static_cast<size_t>(save) >= list_.size())
        return Result{Status::Failed, Name() + ": there is no such save"};
    const std::string* bytes = nullptr;
    const Result result = Bytes(save, &bytes);
    if (!result.ok())
        return result;
    *out = Nth(list_, save);
    if (bytes == nullptr || !Unpack(*bytes, out)) {
        checked_ = false;  // it was sound when it was looked at; the next Open() looks again
        thorough_ = thorough_ || bytes != nullptr;
        return Result{Status::Damaged, Name() + ": a remembered save (" + out->file + ") cannot be read back"};
    }
    return result;
}

Result Remembered::FindBroken()
{
    broken_.clear();
    std::vector<int> order(rows_.size());
    for (size_t i = 0; i < order.size(); ++i)
        order[i] = static_cast<int>(i);
    // In the order they were taken in, which is mostly the one that lies nearest in the file.
    std::sort(order.begin(), order.end(), [this](int a, int b) { return Nth(rows_, a).id < Nth(rows_, b).id; });
    for (const int save : order) {
        const std::string* bytes = nullptr;
        const Result result = Bytes(save, &bytes);
        if (!result.ok())
            return result;
        fl::Snapshot scratch;
        if (bytes == nullptr || (thorough_ && !Unpack(*bytes, &scratch)))
            broken_.insert(Nth(rows_, save).id);
    }
    return Result();
}

// What there is to do after Load(), before the list is one to go by.
Result Remembered::Settle()
{
    LeaveOutBroken();
    replaced_.erase(std::remove_if(replaced_.begin(), replaced_.end(), [this](int64_t id) { return At(id) == kNone; }), replaced_.end());
    std::vector<int> saves;
    for (const int64_t id : replaced_)
        saves.push_back(At(id));
    std::sort(saves.begin(), saves.end(), [this](int a, int b) { return fl::PlayedBefore(stones_, a, b); });
    for (const int save : saves) {
        fl::Snapshot whole;
        Result result = Whole(save, &whole);
        if (result.ok())
            result = FindParent(save, whole, &Nth(rows_, save).parent);
        if (!result.ok())
            return result;
    }
    return Result();
}

// Takes them out of the list. What followed one of them follows what that one followed; if that is not known either (its
// row is gone, or it cannot be right), it is looked for anew.
void Remembered::LeaveOutBroken()
{
    if (broken_.empty())
        return;
    std::unordered_set<int64_t> unknown(replaced_.begin(), replaced_.end());
    for (Row& row : rows_) {
        bool lost = false;
        // Load() has seen to it that this ends; the count is for what it may ever have missed.
        for (size_t steps = 0; steps < rows_.size() && broken_.count(row.parent) != 0 && At(row.parent) != kNone; ++steps) {
            lost = lost || unknown.count(row.parent) != 0;
            row.parent = Nth(rows_, At(row.parent)).parent;
        }
        if (lost && unknown.insert(row.id).second && broken_.count(row.id) == 0)
            replaced_.push_back(row.id);
    }
    size_t good = 0;
    for (size_t i = 0; i < rows_.size(); ++i) {
        if (broken_.count(rows_[i].id) != 0)
            continue;
        if (good != i) {
            rows_[good] = rows_[i];
            stones_[good] = stones_[i];
            list_[good] = std::move(list_[i]);
        }
        ++good;
    }
    rows_.resize(good);
    stones_.resize(good);
    list_.resize(good);
    at_.clear();
    for (size_t i = 0; i < rows_.size(); ++i)
        at_[rows_[i].id] = static_cast<int>(i);
}

// ------------------------------------------------------------------------------------------------
// Which save follows which: the rule of fl::TraceLineage, for one save at a time
// ------------------------------------------------------------------------------------------------

// The likeliest is asked first, so that seldom more than one has to be read whole.
Result Remembered::FindParent(int save, const fl::Snapshot& whole, int64_t* parent)
{
    Result result;
    const int found = fl::FindParent(
        stones_, save, [this](int of) { return At(Nth(rows_, of).parent); },
        [&](int candidate) {
            fl::Snapshot earlier;
            if (result.ok())
                result = Whole(candidate, &earlier);
            return result.ok() && fl::CanFollow(earlier, whole);
        });
    if (result.ok())
        *parent = found != kNone ? Nth(rows_, found).id : 0;
    return result;
}

// The base as well: what is there may name a row that is not (0, say, for "none"), and then SQLite lets nothing of the row be changed.
Result Remembered::WriteParent(int save)
{
    const Row& row = Nth(rows_, save);
    store::Statement change;
    const Result ready = change.Prepare(db_, "UPDATE save SET parent = ?, base = ? WHERE id = ?");
    return ready.ok() ? change.Run(OrNull(row.parent), OrNull(row.base), row.id) : ready;
}

// What could not be right is not left in the file.
Result Remembered::WriteReplaced()
{
    Result result;
    for (const int64_t id : replaced_)
        if (result.ok())
            result = WriteParent(At(id));
    replaced_.clear();
    return result;
}

// Finds the parents of these once more.
Result Remembered::ParentsOf(std::vector<int> saves)
{
    std::sort(saves.begin(), saves.end(), [this](int a, int b) { return fl::PlayedBefore(stones_, a, b); });
    Result result;
    bool changed = false;
    for (size_t i = 0; i < saves.size() && result.ok(); ++i)
        result = ParentOf(saves[i], &changed);
    return result;
}

Result Remembered::ParentOf(int save, bool* changed)
{
    fl::Snapshot whole;
    int64_t parent = 0;
    Result result = Whole(save, &whole);
    if (result.ok())
        result = FindParent(save, whole, &parent);
    if (result.ok() && parent != Nth(rows_, save).parent) {
        Nth(rows_, save).parent = parent;
        *changed = true;
        result = WriteParent(save);
    }
    return result;
}

// A save was taken in that comes before some that are here already: those may follow it now. And where one follows another
// than it did, the lines run differently for those that come after it.
Result Remembered::ParentsAfter(int save)
{
    std::vector<int> others;
    std::vector<char> toLookAt(rows_.size(), 0);
    for (int other = 0; other < static_cast<int>(rows_.size()); ++other) {
        others.push_back(other);
        if (other != save)
            Nth(toLookAt, other) = (Nth(stones_, other).title != 0 && fl::PlayedBefore(stones_, save, other)) ||
                                   fl::MayChangeParent(stones_, other, At(Nth(rows_, other).parent), save);
    }
    if (std::find(toLookAt.begin(), toLookAt.end(), 1) == toLookAt.end())
        return Result();  // as while playing: it comes after all that it has to do with
    std::sort(others.begin(), others.end(), [this](int a, int b) { return fl::PlayedBefore(stones_, a, b); });
    std::vector<int> moved;  // those that follow another than they did, and all that come after them
    std::vector<char> isMoved(rows_.size(), 0);
    for (const int other : others) {
        const int parent = At(Nth(rows_, other).parent);
        bool changed = false;
        if (Nth(toLookAt, other) != 0 ||
            (!moved.empty() && other != save && (Nth(stones_, other).title != 0 || fl::WentByTheClock(stones_, other, parent, moved)))) {
            const Result result = ParentOf(other, &changed);
            if (!result.ok())
                return result;
        }
        const int now = At(Nth(rows_, other).parent);
        if (!changed && (now == kNone || Nth(isMoved, now) == 0))
            continue;
        moved.push_back(other);
        Nth(isMoved, other) = 1;
    }
    return Result();
}

// ------------------------------------------------------------------------------------------------
// Taking saves in
// ------------------------------------------------------------------------------------------------

Result Remembered::Insert(const Arrival& arrival)
{
    const fl::Snapshot& save = arrival.save;
    const int place = static_cast<int>(std::upper_bound(list_.begin(), list_.end(), save, MadeBefore) - list_.begin());
    Row row;
    row.written = arrival.written;
    row.size = arrival.size;
    row.folder = arrival.folder;
    row.taken = arrival.taken != 0 ? arrival.taken : Now();
    fl::Milestone stone = fl::MilestoneOf(save);
    stone.written = static_cast<uint64_t>(arrival.written);
    stone.order = newest_ < INT64_MAX ? newest_ + 1 : newest_;  // which is the id it will have
    row.id = stone.order;
    stone.witnessed = WasThere(save.savedAt, arrival.written, row.taken);
    for (size_t i = 0; i < rows_.size(); ++i)
        stone.witnessed = stone.witnessed && !WasHeldUp(row, rows_[i], stones_[i]);
    const bool sameClock = clock_.Take(&stone);
    list_.insert(list_.begin() + place, Listed(save));
    Nth(list_, place).written = stone.written;
    rows_.insert(rows_.begin() + place, row);
    stones_.insert(stones_.begin() + place, stone);
    for (int i = place + 1; i < static_cast<int>(rows_.size()); ++i)
        at_[Nth(rows_, i).id] = i;
    if (!sameClock) {
        const std::vector<fl::Milestone> before = stones_;
        clock_.SetAll(&stones_);
        const int other = place == 0 ? 1 : 0;  // if all have moved by as much as this one, nothing has changed
        for (int i = other; i < static_cast<int>(stones_.size()); ++i)
            clockMoved_ = clockMoved_ || (i != place && Nth(stones_, i).made - Nth(before, i).made != Nth(stones_, other).made - Nth(before, other).made);
    }

    Result result = FindParent(place, save, &row.parent);
    if (!result.ok())
        return result;
    int onEnd = 1;
    for (int at = At(row.parent); at != kNone && onEnd <= kMostOnEnd; at = At(Nth(rows_, at).base))
        ++onEnd;
    row.base = onEnd <= kMostOnEnd ? row.parent : 0;

    const std::string bytes = Pack(save);
    const std::string* from = nullptr;
    if (row.base != 0) {
        result = Bytes(At(row.base), &from);
        if (!result.ok())
            return result;
        if (from == nullptr)
            row.base = 0;
    }
    const uint32_t sum = Checksum(bytes);
    std::string stored(reinterpret_cast<const char*>(&sum), sizeof(sum));
    stored += Difference(from != nullptr ? std::string_view(*from) : std::string_view(), bytes);

    store::Statement add;
    result = add.Prepare(db_, kAddSave);
    if (result.ok())
        result = add.Run(static_cast<int64_t>(save.content), OrNull(row.parent), OrNull(row.base), save.file, row.written, row.size,
                         static_cast<int64_t>(row.folder), row.taken, static_cast<int64_t>(save.savedAt), save.pilot.secondsPlayed, save.gameSeconds, save.pilot.name, save.pilot.system,
                         save.pilot.base, save.pilot.money, save.pilot.rank, save.pilot.title, save.pilot.description, save.pilot.missionNum,
                         static_cast<int64_t>(stone.seen), stone.marks);
    if (!result.ok())
        return result;
    row.id = db_.LastRowId();
    newest_ = std::max(newest_, row.id);
    Nth(stones_, place).order = row.id;
    result = add.Prepare(db_, "INSERT OR REPLACE INTO save_bytes(save, bytes) VALUES(?, ?)");  // there may be some whose own row is gone
    if (result.ok())
        result = add.Run(row.id, store::Blob{stored.data(), stored.size()});
    if (!result.ok())
        return result;
    Nth(rows_, place) = row;
    at_[row.id] = place;
    known_[save.content] = row.id;
    kept_.resize(kKept);
    kept_[nextKept_] = Kept{row.id, bytes};  // the next one is most likely the difference to this
    nextKept_ = (nextKept_ + 1) % kKept;
    return ParentsAfter(place);
}

// One that could not be read back is here again: its bytes are written anew, whole. They are the same
// ones, so those that are kept as the difference to them read back again as well.
Result Remembered::Mend(const std::vector<const Arrival*>& arrivals)
{
    store::Statement change;
    Result result;
    for (const Arrival* arrival : arrivals) {
        const std::string bytes = Pack(arrival->save);
        const uint32_t sum = Checksum(bytes);
        std::string stored(reinterpret_cast<const char*>(&sum), sizeof(sum));
        stored += Difference(std::string_view(), bytes);
        const int64_t id = known_[arrival->save.content];
        if (result.ok())
            result = change.Prepare(db_, "INSERT OR REPLACE INTO save_bytes(save, bytes) VALUES(?, ?)");  // the row may be gone
        if (result.ok())
            result = change.Run(id, store::Blob{stored.data(), stored.size()});
        // The parent is found anew below. If its row is gone from the file, this one could not be changed while it names it.
        if (result.ok())
            result = change.Prepare(db_, "UPDATE save SET base = NULL, parent = NULL WHERE id = ?");
        if (result.ok())
            result = change.Run(id);
    }
    const std::unordered_set<int64_t> before = broken_;
    const bool moved = clockMoved_;  // by one that was taken in just now; Load() begins anew
    if (result.ok())
        result = Load();
    clockMoved_ = moved;
    if (result.ok())
        result = FindBroken();
    if (result.ok())
        result = Settle();
    if (result.ok())
        result = WriteReplaced();
    if (!result.ok())
        return result;
    std::vector<int> back;
    for (const int64_t id : before)
        if (At(id) != kNone)
            back.push_back(At(id));
    result = ParentsOf(back);  // while they were gone others came, which they may follow themselves
    if (!result.ok())
        return result;
    std::sort(back.begin(), back.end(), [this](int a, int b) { return fl::PlayedBefore(stones_, a, b); });
    for (const int save : back) {  // what was taken in without them may follow them now
        result = ParentsAfter(save);
        if (!result.ok())
            return result;
    }
    return result;
}

Result Remembered::Add(std::vector<Arrival> arrivals, int* added)
{
    *added = 0;
    if (!IsOpen())
        return Result{Status::Failed, Name() + ": it is not open"};
    std::stable_sort(arrivals.begin(), arrivals.end(), [](const Arrival& a, const Arrival& b) { return MadeBefore(a.save, b.save); });
    const Result result = [&] {
        store::Transaction all(db_);
        int64_t version = 0;
        Result step = Ask(db_, "PRAGMA data_version", &version);
        if (step.ok() && version != version_) {  // a second copy of the game has been writing
            step = Load();
            if (step.ok())
                step = Settle();
        }
        if (step.ok())
            step = WriteReplaced();
        const int64_t last = newest_;
        std::vector<const Arrival*> mended;
        for (const Arrival& arrival : arrivals) {
            const auto known = known_.find(arrival.save.content);
            if (!step.ok())
                return step;
            if (known == known_.end())
                step = Insert(arrival);
            else if (broken_.count(known->second) != 0)
                mended.push_back(&arrival);
            else
                continue;
            ++*added;
        }
        if (step.ok() && !mended.empty())
            step = Mend(mended);
        if (step.ok() && clockMoved_) {
            std::vector<int> everyone(rows_.size());
            for (size_t i = 0; i < everyone.size(); ++i)
                everyone[i] = static_cast<int>(i);
            step = ParentsOf(std::move(everyone));
        }
        clockMoved_ = false;
        // A rule in the file could have thrown away what was written, without an error: then these saves would be lost and nobody told.
        int64_t gone = 0;
        store::Statement look;
        if (step.ok())
            step = look.Prepare(db_, "SELECT count(*) FROM save WHERE id > ? AND id NOT IN (SELECT save FROM save_bytes)");
        if (step.ok()) {
            look.Start(last);
            gone = look.Next() ? look.Int(0) : 0;
            look.Stop();
            step = look.Outcome();
        }
        if (step.ok() && gone != 0)
            step = Result{Status::Failed, Name() + ": what was written of " + std::to_string(gone) + " of the new saves is not there", true};
        return step.ok() ? all.Commit() : step;
    }();
    if (!result.ok()) {
        *added = 0;
        Close();  // the list may be ahead of the file
    }
    return result;
}

// ------------------------------------------------------------------------------------------------

fl::Lineage LineageOf(const std::vector<int>& parents)
{
    return fl::LineageOf(parents);
}

uint32_t FolderMark(const std::filesystem::path& folder)
{
    std::error_code ec;
    std::filesystem::path full = std::filesystem::weakly_canonical(folder, ec);  // whichever way it was come by
    if (ec || full.empty())
        full = std::filesystem::absolute(folder, ec);
    if (ec || full.empty())
        full = folder;
    std::wstring name = full.make_preferred().native();
    while (!name.empty() && name.back() == L'\\')
        name.pop_back();
    CharLowerBuffW(name.data(), static_cast<DWORD>(name.size()));
    uint32_t mark = 2166136261u;  // FNV-1a
    for (const wchar_t letter : name)
        for (const unsigned part : {static_cast<unsigned>(letter) & 0xFFu, static_cast<unsigned>(letter) >> 8})
            mark = (mark ^ part) * 16777619u;
    return mark != 0 ? mark : 1;
}

}  // namespace tv::data
