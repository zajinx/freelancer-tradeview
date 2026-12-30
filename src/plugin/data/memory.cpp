#include "memory.h"

#include <windows.h>

#include <algorithm>
#include <chrono>
#include <cstdio>
#include <exception>
#include <functional>
#include <map>
#include <mutex>
#include <optional>
#include <stdexcept>
#include <system_error>
#include <unordered_set>
#include <utility>

#include "fldata/lineage.h"
#include "log.h"
#include "remember.h"
#include "remembered.h"

namespace tv::data {
namespace {

namespace fs = std::filesystem;
using Clock = std::chrono::steady_clock;

std::mutex g_lock;                         // held only while the pointer below is read or changed
std::shared_ptr<const History> g_history;

// The rest belongs to the background thread alone.
int g_version = 0;
std::unique_ptr<const fl::Catalog> g_catalog;

// Only the pointer changes hands under the lock. The old history is let go of after it, and by whoever holds it last: mostly
// this thread, but while the window is open the page that draws from it, and then it is taken apart between two of
// the game's frames. That takes 1 to 3 ms for a history of 2,000 saves, once per save the game makes.
void Publish(std::shared_ptr<const History> history)
{
    {
        const std::lock_guard<std::mutex> lock(g_lock);
        g_history.swap(history);
    }
}

double MillisecondsSince(Clock::time_point started)
{
    return std::chrono::duration<double, std::milli>(Clock::now() - started).count();
}

std::string Count(size_t count, const char* what)
{
    return std::to_string(count) + " " + what + (count == 1 ? "" : "s");
}

// "2026-12-26 19:04" of a time as a save has it, which is local time already.
std::string Written(uint64_t savedAt)
{
    if (savedAt == 0)
        return std::string();
    FILETIME ticks;
    ticks.dwLowDateTime = static_cast<DWORD>(savedAt & 0xFFFFFFFFu);
    ticks.dwHighDateTime = static_cast<DWORD>(savedAt >> 32);
    SYSTEMTIME time;
    if (!FileTimeToSystemTime(&ticks, &time))
        return std::string();
    char text[32];
    _snprintf_s(text, sizeof(text), _TRUNCATE, "%04u-%02u-%02u %02u:%02u", time.wYear, time.wMonth, time.wDay, time.wHour, time.wMinute);
    return text;
}

// ------------------------------------------------------------------------------------------------
// The plugin's own memory: when it is opened, and what becomes of it when it cannot be used
// ------------------------------------------------------------------------------------------------

// Null: nothing is remembered. Left as it is when the game ends: the thread that uses it is stopped wherever it
// happens to be then, and whatever it had half done is for the next Open() to clear up, not for a destructor.
Remembered* g_memory = nullptr;
bool g_inUse = false;                  // it is open. Still so when it is to be opened: a fault broke off the last use
std::string g_complaint;               // why it cannot be used; empty when it can. Said once
Clock::time_point g_failedAt;          // when it last could not be used; the start of all time if it could
std::chrono::milliseconds g_retryAfter = kRetryMemoryAfter;  // it is not tried again sooner, unless the history is wanted
bool g_madeWithout = false;            // the history that is out was made without it, though there is one
bool g_letGo = false;                  // after a fault: its file has been closed since, or cannot be
bool g_greeted = false;                // what is in it has been said, once in a session
bool g_movedAside = false;             // a file that could not be used was, in this session: not a second time
bool g_tooNew = false;                 // why it cannot be used: a newer version of the plugin made the file

// The files that were dealt with, by name, as they were then: what the watch need not look at again.
struct Dealt {
    int64_t written = 0;
    int64_t size = 0;
};
std::map<std::string, Dealt> g_dealt;

// A remembered save that did not read back, thrown out of the middle of making the history.
struct Unreadable : std::runtime_error {
    explicit Unreadable(const store::Result& read) : std::runtime_error(read.text), result(read) {}
    store::Result result;
};

// The file opens, and what the plugin wants of it fails again and again. If it is the file (it is broken in a way that showed only
// now, or its tables are not the ones this version knows, or what is in them is against their rules), it would be so at every start: then it is
// moved out of the way, as store::Db::Open does with a broken one; nothing of it is deleted. If nothing is wrong with the file, the
// mistake is the plugin's own, and no reason to take the player's history from them. True if it was moved; if not, *why says so.
bool MoveAside(store::Result* why)
{
    if (g_movedAside || why->text.find("it stays where it is") != std::string::npos)  // the second: opening it has tried that just now
        return false;
    const store::Result found = g_memory->Examine();
    if (found.status != store::Status::Damaged) {
        why->text += "; the file stays where it is: " + (found.ok() ? "nothing is wrong with it" : found.text);
        return false;
    }
    why->text += "; " + found.text;
    fs::path movedTo;
    const store::Result moved = store::SetAside(g_memory->File(), &movedTo);
    if (!moved.ok()) {
        why->text += "; it stays where it is: " + moved.text;
        return false;
    }
    g_movedAside = true;
    Log("data: memory: %s; that file is now %s, and a new one is begun", why->text.c_str(), fl::PathText(movedTo.filename()).c_str());
    return true;
}

// Opens it, has something done with it, and lets go of it again: between two uses nobody has the file
// open, so that the game may end at any time and the player may copy or delete it. False, with the reason
// in the log, if it cannot be used; that is no reason not to try again later.
// Whatever the file holds: either it is read right, or it is moved aside and a new one begun.
bool WithMemory(const std::function<store::Result(Remembered&)>& work)
{
    if (g_memory == nullptr)
        return false;
    store::Result result;
    if (g_inUse) {
        // Nobody knows what the fault has left half done in memory. The file is no worse for it than
        // if the game had ended there.
        result = store::Result{store::Status::Failed, g_memory->Name() + ": there was a fault while it was in use; it is left alone until the game is started again"};
    } else {
        g_inUse = true;
        for (int attempt = 0; attempt < 3; ++attempt) {
            try {
                result = g_memory->Open();
                if (result.ok()) {
                    if (!result.text.empty())
                        Log("data: memory: %s", result.text.c_str());
                    result = work(*g_memory);
                }
            } catch (const Unreadable& e) {
                result = e.result;
            } catch (const std::exception& e) {
                result = store::Result{store::Status::Failed, g_memory->Name() + ": " + e.what()};
            } catch (...) {
                result = store::Result{store::Status::Failed, g_memory->Name() + ": unexpected error"};
            }
            g_memory->Close();
            if (result.status != store::Status::Damaged && !result.misfit)
                break;
            // Which finds the damage as well. If it is the file that is broken, that is moved aside and a new one begun; if
            // it is one save, that is left out.
            g_memory->CheckAgain();
            if (attempt == 1 && !MoveAside(&result))
                break;
        }
        g_inUse = false;
    }
    if (result.ok()) {
        if (!g_complaint.empty())
            Log("data: memory: %s can be used again", g_memory->Name().c_str());
        g_complaint.clear();
        return true;
    }
    if (result.text != g_complaint)
        Log("data: memory: %s; the history is made of the save folder alone", result.text.c_str());
    g_complaint = result.text;
    g_tooNew = result.status == store::Status::TooNew;
    g_failedAt = Clock::now();
    return false;
}

// Why it cannot be used, in words for the player. For when WithMemory() has just said so. Which of the reasons there are for the second
// it is, the log says: another program has the file, the disk is full, a part of it cannot be read.
std::string ForThePlayer()
{
    const std::string memory = "The ship's memory (" + g_memory->Name() + ") ";
    if (g_inUse)
        return memory + "failed and is left alone until the game is started again; the log file says why.";
    if (g_tooNew)
        return memory + "was made by a newer version of TradeView. This version leaves it alone and remembers nothing.";
    return memory + "cannot be used just now. It is tried again from time to time; the log file says why.";
}

// ------------------------------------------------------------------------------------------------
// The files in the save folder
// ------------------------------------------------------------------------------------------------

struct FileNow {
    fs::path path;
    std::string name;
    int64_t written = 0;  // fs::file_time_type's count: 100 ns
    int64_t size = 0;
    bool Is(const Dealt& dealt) const { return dealt.written == written && dealt.size == size; }
};

// How long ago it was written. A file dated ahead of the clock counts as old: it would never be anything else.
std::chrono::milliseconds Age(const FileNow& file)
{
    const fs::file_time_type::duration written(file.written);
    const auto age = std::chrono::duration_cast<std::chrono::milliseconds>(fs::file_time_type::clock::now().time_since_epoch() - written);
    return age.count() >= 0 ? age : std::chrono::hours(24);
}
// The game may be in the middle of writing it.
bool IsFresh(const FileNow& file) { return Age(file) < std::chrono::milliseconds(1000); }

// The same files as fl::ReadSnapshots reads.
std::vector<FileNow> SavesIn(const fs::path& folder)
{
    std::vector<FileNow> files;
    std::error_code ec;
    for (fs::directory_iterator it(folder, ec), end; !ec && it != end; it.increment(ec)) {
        std::error_code error;
        FileNow file;
        file.path = it->path();
        if (_wcsicmp(file.path.extension().c_str(), L".fl") != 0 || _wcsicmp(file.path.filename().c_str(), L"Restart.fl") == 0 ||
            !it->is_regular_file(error) || error)
            continue;
        file.written = it->last_write_time(error).time_since_epoch().count();
        if (!error)
            file.size = static_cast<int64_t>(it->file_size(error));
        if (error)
            continue;
        file.name = fl::PathText(file.path.filename());
        files.push_back(std::move(file));
    }
    return files;
}

// Looks at the file itself once more; the folder may tell of it a little late. False if it is gone.
bool LookAgainAt(FileNow* file)
{
    std::error_code error;
    file->written = fs::last_write_time(file->path, error).time_since_epoch().count();
    if (!error)
        file->size = static_cast<int64_t>(fs::file_size(file->path, error));
    return !error;
}

enum class Read {
    Done,
    NotYet,  // the game is writing it: come back
    Failed,  // it is no save, or not all of one
};
// Half a save must never be remembered. The reader refuses one that breaks off, but for the last hundredth or two of
// the text (snapshot.h), and one that is written over from the front can be of two saves. So the file has to have been
// left alone for a second, and has to be the same after the reading as it was before.
Read ReadSave(FileNow* file, Remembered::Arrival* arrival, std::string* problem)
{
    if (!LookAgainAt(file) || IsFresh(*file))
        return Read::NotYet;
    const bool read = fl::LoadSnapshot(file->path, &arrival->save, problem);
    FileNow after = *file;
    if (!LookAgainAt(&after) || after.written != file->written || after.size != file->size)
        return Read::NotYet;
    arrival->written = file->written;
    arrival->size = file->size;
    return read ? Read::Done : Read::Failed;
}

// ------------------------------------------------------------------------------------------------
// The history of the saves
// ------------------------------------------------------------------------------------------------

History::Moment MakeMoment(const fl::Catalog& catalog, const fl::Snapshot& save)
{
    History::Moment moment;
    moment.file = save.file;
    moment.title = save.pilot.title;
    if (moment.title.empty() && save.pilot.description != 0)
        moment.title = catalog.Text(save.pilot.description);
    moment.savedAt = save.savedAt;
    moment.written = Written(save.savedAt);
    moment.secondsPlayed = save.pilot.secondsPlayed;
    moment.credits = save.pilot.money;
    moment.level = save.pilot.rank;
    moment.place = catalog.Of(save);
    return moment;
}

// Gives one save of the list whole. Thousands of them whole at once would take a hundred megabytes, so
// they are read one after the other, and none is kept longer than it is needed.
using WholeSave = std::function<void(int save, fl::Snapshot* out)>;

// What a line of saves adds up to, beside its flights.
struct Accounts {
    std::vector<fl::Snapshot> saves;     // what the ledger needs of each: credits, time played, what was aboard at first
    std::vector<fl::Stretch> stretches;  // between those; of the events only what moves money or goods
    std::vector<std::vector<double>> standing;
};

// Whether the ledger has any use for the event. (memory_goes_from_save_to_save_and_says_what_the_library_says
// is there to notice if fl::MakeLedger begins to look at others.)
bool IsForTheLedger(const fl::Event& event)
{
    return event.ware != fl::Ware::None || event.credits != 0.0;
}
bool TellsOfFlying(const fl::Event& event)
{
    return event.when == fl::When::Flight || event.when == fl::When::AtEnd || event.kind == fl::EventKind::Left;
}

void PutDown(const fl::Catalog& catalog, const fl::Snapshot& save, Accounts* accounts)
{
    fl::Snapshot entry;
    entry.pilot.money = save.pilot.money;
    entry.pilot.secondsPlayed = save.pilot.secondsPlayed;
    if (accounts->saves.empty())
        entry.hold = save.hold;
    const size_t place = accounts->saves.size();
    accounts->saves.push_back(std::move(entry));
    for (const fl::Pilot::Standing& one : save.pilot.standing) {
        const int faction = catalog.index.factions.Find(one.faction);
        if (faction >= 0)
            accounts->standing[static_cast<size_t>(faction)][place] = one.value;
    }
}

// What fl::EventsBetween looks at of the two maps: what is new on the later one, and the ends of jumps on
// either. It asks for every mark by itself, and years of flying put 8,000 of them on a map: with the
// whole maps that is most of the time it takes. (memory_goes_from_save_to_save_and_says_what_the_library_says
// is there to notice if it begins to look at more.)
class MapsBetween {
public:
    using Map = std::vector<fl::Snapshot::Mark>;

    explicit MapsBetween(const fl::Catalog& catalog)
    {
        for (size_t i = 0; i < catalog.index.universe.jumps.size(); ++i)
            jumps_.push_back(catalog.JumpId(static_cast<int>(i)));
        std::sort(jumps_.begin(), jumps_.end());
    }

    // Both are ascending, and stay so.
    void Thin(const Map& before, const Map& after, Map* thinBefore, Map* thinAfter) const
    {
        thinBefore->clear();
        thinAfter->clear();
        for (const uint32_t jump : jumps_) {
            const auto mark = std::lower_bound(before.begin(), before.end(), jump, [](const fl::Snapshot::Mark& a, uint32_t what) { return a.what < what; });
            if (mark != before.end() && mark->what == jump)
                thinBefore->push_back(*mark);
        }
        auto old = before.begin();
        auto jump = jumps_.begin();
        for (const fl::Snapshot::Mark& mark : after) {
            while (old != before.end() && old->what < mark.what)
                ++old;
            while (jump != jumps_.end() && *jump < mark.what)
                ++jump;
            if (old == before.end() || old->what != mark.what || (jump != jumps_.end() && *jump == mark.what))
                thinAfter->push_back(mark);
        }
        // A map with nothing on it means that the save has none, which is another thing.
        if (thinBefore->empty() && !before.empty())
            thinBefore->push_back(before.front());
        if (thinAfter->empty() && !after.empty()) {  // nothing is new, so the earlier one has it too
            thinAfter->push_back(after.front());
            if (thinBefore->front().what != after.front().what)
                thinBefore->insert(std::upper_bound(thinBefore->begin(), thinBefore->end(), after.front(),
                                                    [](const fl::Snapshot::Mark& a, const fl::Snapshot::Mark& b) { return a.what < b.what; }),
                                   after.front());
        }
    }

private:
    std::vector<uint32_t> jumps_;
};

// The flights along a line of saves: what fl::StretchesOf and fl::FlightsOf make of it, one flight at a time.
// `begins`: a career begins with the first of the line; otherwise that is the save another way was
// flown from. `againstClock`: that of the lineage. *accounts may be null.
std::vector<fl::Flight> Follow(const fl::Catalog& catalog, const WholeSave& whole, const std::vector<int>& line, const std::vector<char>& againstClock,
                               bool begins, Accounts* accounts)
{
    std::vector<fl::Flight> flights;
    // The flight that is under way: its saves, their places in the list, and what happened between them.
    std::vector<fl::Snapshot> leg;
    std::vector<int> places;
    std::vector<fl::Stretch> stretches;
    // How the flight before it landed, if something was bought there to go on with: what follows says whether that was sold again.
    struct Landing {
        size_t flight = 0;
        fl::Snapshot before, after;
        fl::Stretch stretch;
    };
    std::optional<Landing> landing;
    const auto land = [&] {
        if (landing)
            fl::FindBoughtToGoOn(catalog, landing->before, landing->after, landing->stretch, leg, stretches, 0, &flights[landing->flight]);
        landing.reset();
        for (fl::Flight& flight : fl::FlightsOf(catalog, leg, stretches)) {  // it is one
            flight.first = places[static_cast<size_t>(flight.first)];
            flight.last = places[static_cast<size_t>(flight.last)];
            // The save it begins with was the end of the flight before.
            flight.againstClock = std::any_of(places.begin() + 1, places.end(), [&](int save) { return againstClock[static_cast<size_t>(save)] != 0; });
            flight.events.shrink_to_fit();
            flights.push_back(std::move(flight));
        }
        if (!flights.empty() && flights.back().boughtToGoOn != 0.0)
            landing = Landing{flights.size() - 1, leg[leg.size() - 2], leg.back(), std::move(stretches.back())};
        leg.erase(leg.begin(), leg.end() - 1);  // the next one begins with the save this one ended with
        places.erase(places.begin(), places.end() - 1);
        stretches.clear();
    };
    // Of the two saves at hand the maps are kept apart from the rest. A flight of many saves is put
    // together from what they say of the ship and the pilot, and a map is nearly all there is to a save.
    const MapsBetween maps(catalog);
    fl::Snapshot before;
    MapsBetween::Map mapBefore;
    for (size_t i = 0; i < line.size(); ++i) {
        fl::Snapshot now;
        whole(line[i], &now);
        MapsBetween::Map map = std::move(now.map);
        now.map = MapsBetween::Map();
        fl::Stretch stretch;
        if (i == 0) {
            if (begins)
                stretch = fl::StretchesOf(catalog, {now}, {0}).front();
            stretch.after = 0;
        } else {
            stretch.before = static_cast<int>(leg.size()) - 1;
            stretch.after = stretch.before + 1;
            maps.Thin(mapBefore, map, &before.map, &now.map);
            stretch.events = fl::EventsBetween(catalog, before, now);
            now.map.clear();
        }
        leg.push_back(now);
        places.push_back(line[i]);
        if (accounts != nullptr) {
            PutDown(catalog, now, accounts);
            fl::Stretch entry;
            entry.before = static_cast<int>(i) - 1;
            entry.after = static_cast<int>(i);
            bool flown = false;
            for (const fl::Event& event : stretch.events) {
                const bool first = !flown && TellsOfFlying(event);
                flown = flown || first;
                if (!first && !IsForTheLedger(event))
                    continue;
                entry.events.push_back(event);
                entry.events.back().way = std::vector<fl::Hop>();
                entry.events.back().text = std::string();
            }
            entry.events.shrink_to_fit();
            accounts->stretches.push_back(std::move(entry));
        }
        bool landed = false;
        for (const fl::Event& event : stretch.events)
            landed = landed || event.kind == fl::EventKind::Landed;
        stretches.push_back(std::move(stretch));
        if (landed)
            land();
        before = std::move(now);
        mapBefore = std::move(map);
    }
    if (!stretches.empty())
        land();
    return flights;
}

// `list` needs of each save only what a moment has of it.
History MakeHistory(const fl::Catalog& catalog, const std::vector<fl::Snapshot>& list, const fl::Lineage& lineage, const WholeSave& whole)
{
    History history;
    history.careers = static_cast<int>(lineage.careers.size());
    history.career = lineage.current;
    history.moments.reserve(list.size());
    for (size_t i = 0; i < list.size(); ++i) {
        history.moments.push_back(MakeMoment(catalog, list[i]));
        history.moments.back().career = lineage.career[i];
        history.moments.back().onLine = lineage.onLine[i] != 0;
        history.moments.back().againstClock = lineage.againstClock[i] != 0;
    }
    Accounts accounts;
    if (lineage.current >= 0) {
        const fl::Lineage::Career& career = lineage.careers[static_cast<size_t>(lineage.current)];
        history.line = career.line;
        history.pilot = list[static_cast<size_t>(career.line.back())].pilot.name;
        accounts.standing.assign(catalog.index.factions.factions.size(), std::vector<double>(career.line.size(), 0.0));
        // The list does not say what the pilot flew and had done; every save of this career is read whole here.
        const WholeSave look = [&](int save, fl::Snapshot* out) {
            whole(save, out);
            History::Moment& moment = history.moments[static_cast<size_t>(save)];
            moment.shipName = catalog.Ship(out->pilot.ship).name;
            moment.kills = out->pilot.kills;
            moment.missionsDone = out->pilot.missionsDone;
        };
        history.flights = Follow(catalog, look, career.line, lineage.againstClock, true, &accounts);
        history.ledger = fl::MakeLedger(catalog, accounts.saves, accounts.stretches);
        history.past.seed = fl::CareerSeed(history.pilot, list[static_cast<size_t>(career.line.front())].savedAt);
        history.past.now = accounts.saves.back().pilot.secondsPlayed;
        history.past.trades = fl::TradesOf(catalog, accounts.saves, accounts.stretches);
        for (const fl::Lineage::Branch& branch : career.branches) {
            History::OffLine off;
            off.from = branch.from;
            off.moments = branch.snapshots;
            std::vector<int> line;
            line.push_back(branch.from);
            line.insert(line.end(), branch.snapshots.begin(), branch.snapshots.end());
            off.flights = Follow(catalog, look, line, lineage.againstClock, false, nullptr);
            for (const fl::Flight& flight : off.flights)
                history.flightsOffLine += flight.state != fl::Flight::State::OnBase;
            history.offLine.push_back(std::move(off));
        }
    } else {
        accounts.standing.resize(catalog.index.factions.factions.size());
    }
    history.standing = std::move(accounts.standing);
    return history;
}

// ------------------------------------------------------------------------------------------------
// Where the saves come from
// ------------------------------------------------------------------------------------------------

struct Gathered {
    std::vector<fl::Snapshot> own;                    // the saves whole, where they come from the folder alone
    const std::vector<fl::Snapshot>* list = nullptr;  // in the order they were made: those, or what the memory lists
    fl::Lineage lineage;
    WholeSave whole;
    std::vector<std::string> problems;
    int leftOut = 0;
    History::Source source = History::Source::Saves;
};

// The folder alone, as it is now.
void GatherSnapshots(const fs::path& saveFolder, Gathered* gathered)
{
    if (!saveFolder.empty())  // without a folder there is nothing to read, which is no problem worth telling of
        gathered->own = fl::ReadSnapshots(saveFolder, &gathered->problems);
    gathered->list = &gathered->own;
    gathered->lineage = fl::TraceLineage(gathered->own);
    gathered->whole = [gathered](int save, fl::Snapshot* out) { *out = gathered->own[static_cast<size_t>(save)]; };
}

// What is remembered together with what the folder holds, each save once: whatever the memory does not have
// yet is taken in first, and then it has them all. It has to stay open for as long as the result is used.
store::Result GatherSnapshots(const fs::path& saveFolder, Remembered& memory, Gathered* gathered)
{
    const auto started = Clock::now();
    std::vector<Remembered::Arrival> arrivals;
    std::map<std::string, Dealt> dealt;
    const uint32_t folder = saveFolder.empty() ? 0 : FolderMark(saveFolder);
    std::unordered_set<uint64_t> here;  // the contents of the files there are; the memory may have them from another folder
    for (FileNow& file : saveFolder.empty() ? std::vector<FileNow>() : SavesIn(saveFolder)) {
        uint64_t content = 0;
        if (!memory.Knows(file.name, file.written, file.size, &content)) {
            Remembered::Arrival arrival;
            std::string problem;
            Read read = ReadSave(&file, &arrival, &problem);
            for (int tries = 0; read == Read::NotYet && tries < 20; ++tries) {
                Sleep(100);
                read = ReadSave(&file, &arrival, &problem);
            }
            if (read == Read::NotYet)
                continue;  // the watch comes back for it
            if (read == Read::Failed) {
                gathered->problems.push_back(std::move(problem));
                continue;
            }
            content = arrival.save.content;
            arrival.folder = folder;
            arrivals.push_back(std::move(arrival));
        }
        here.insert(content);
        dealt[file.name] = Dealt{file.written, file.size};
    }
    int added = 0;
    const store::Result result = memory.Add(std::move(arrivals), &added);
    if (!result.ok())
        return result;
    for (const auto& [name, file] : dealt)
        g_dealt[name] = file;
    if (added > 0 || !g_greeted) {
        std::error_code error;
        const uintmax_t size = fs::file_size(memory.File(), error);
        Log("data: memory: %s remembered in %s, %d of them new; %.1f MB, %.0f ms",
            (Count(memory.List().size(), "save") + (memory.List().size() == 1 ? " is" : " are")).c_str(), memory.Name().c_str(), added,
            error ? 0.0 : static_cast<double>(size) / (1024.0 * 1024.0), MillisecondsSince(started));
    }
    g_greeted = true;
    gathered->list = &memory.List();
    gathered->lineage = memory.Lineage(folder, here);
    gathered->whole = [&memory](int save, fl::Snapshot* out) {
        const store::Result read = memory.Whole(save, out);
        if (!read.ok())
            throw Unreadable(read);
    };
    gathered->leftOut = memory.LeftOut();
    if (gathered->leftOut > 0)
        gathered->problems.push_back(Count(static_cast<size_t>(gathered->leftOut), "remembered save") + " (" + memory.Name() +
                                     ") cannot be read back and " + (gathered->leftOut == 1 ? "is" : "are") + " left out.");
    gathered->source = History::Source::Database;
    return result;
}

}  // namespace

std::shared_ptr<const History> GetHistory()
{
    const std::lock_guard<std::mutex> lock(g_lock);
    return g_history;
}

History MakeHistory(const fl::Catalog& catalog, const std::vector<fl::Snapshot>& snapshots)
{
    return MakeHistory(catalog, snapshots, fl::TraceLineage(snapshots),
                       [&snapshots](int save, fl::Snapshot* out) { *out = snapshots[static_cast<size_t>(save)]; });
}

void WorkOutHistory(const fl::Index& index, const std::filesystem::path& saveFolder)
{
    const auto started = Clock::now();
    if (g_catalog == nullptr || &g_catalog->index != &index)
        g_catalog = std::make_unique<const fl::Catalog>(index);
    std::shared_ptr<History> history;
    double reading = 0.0;
    const auto make = [&](Gathered& gathered) {
        reading = MillisecondsSince(started);
        history = std::make_shared<History>(MakeHistory(*g_catalog, *gathered.list, gathered.lineage, gathered.whole));
        history->source = gathered.source;
        history->problems = std::move(gathered.problems);
        history->leftOut = gathered.leftOut;
    };
    const bool remembered = WithMemory([&](Remembered& memory) {
        Gathered gathered;
        const store::Result result = GatherSnapshots(saveFolder, memory, &gathered);
        if (result.ok())
            make(gathered);
        return result;
    });
    if (!remembered) {
        Gathered gathered;
        GatherSnapshots(saveFolder, &gathered);
        make(gathered);
    }
    g_madeWithout = !remembered && g_memory != nullptr;
    if (g_madeWithout)
        history->withoutMemory = ForThePlayer();
    history->version = ++g_version;
    Log("data: history: %s along %u of %s, %d gone back on; %s; made of the save games in %.0f ms (%.0f of them reading)%s",
        Count(history->flights.size(), "flight").c_str(), static_cast<unsigned>(history->line.size()), Count(history->moments.size(), "save").c_str(),
        history->flightsOffLine, Count(static_cast<size_t>(history->careers), "career").c_str(), MillisecondsSince(started), reading,
        remembered ? ", those remembered among them" : "");
    // What the memory has left out it has said itself, when it was found.
    if (const size_t files = history->problems.size() - (history->leftOut > 0 ? 1 : 0); files > 0)
        Log("data: history: %s could not be read; the first: %s", Count(files, "save game").c_str(), history->problems.front().c_str());
    Publish(std::move(history));
}

void RememberIn(const std::filesystem::path& folder)
{
    delete g_memory;
    g_memory = folder.empty() ? nullptr : new Remembered(folder / "computer.db");
    g_inUse = false;
    g_complaint.clear();
    g_failedAt = Clock::time_point();
    g_madeWithout = g_letGo = false;
    g_greeted = g_movedAside = g_tooNew = false;
    g_dealt.clear();
}

bool RememberNewSaves(const std::filesystem::path& saveFolder)
{
    if (g_memory == nullptr || saveFolder.empty() || (g_failedAt != Clock::time_point() && Clock::now() - g_failedAt < g_retryAfter))
        return false;
    std::vector<FileNow> files;
    for (FileNow& file : SavesIn(saveFolder)) {
        const auto dealt = g_dealt.find(file.name);
        if ((dealt == g_dealt.end() || !file.Is(dealt->second)) && !IsFresh(file))
            files.push_back(std::move(file));
    }
    const bool wanted = g_madeWithout && !g_inUse;  // after a fault it stays without
    if (files.empty() && !wanted)
        return false;

    const auto started = Clock::now();
    int added = 0;
    const bool used = WithMemory([&](Remembered& memory) {
        if (files.empty())
            return store::Result();  // that it can be opened is all there is to find out
        const uint32_t folder = FolderMark(saveFolder);
        std::vector<Remembered::Arrival> arrivals;
        std::vector<const FileNow*> read;
        for (FileNow& file : files) {
            Remembered::Arrival arrival;
            std::string problem;
            if (memory.Knows(file.name, file.written, file.size)) {
                read.push_back(&file);
                continue;
            }
            const Read result = ReadSave(&file, &arrival, &problem);
            if (result == Read::Done) {
                arrival.folder = folder;
                arrivals.push_back(std::move(arrival));
                read.push_back(&file);
            } else if (result == Read::Failed && Age(file) > std::chrono::minutes(1)) {
                Log("data: memory: %s; it is not remembered", problem.c_str());
                read.push_back(&file);  // the game is not writing that one any more
            }
        }
        if (arrivals.empty()) {
            for (const FileNow* file : read)
                g_dealt[file->name] = Dealt{file->written, file->size};
            return store::Result();
        }
        const std::string last = arrivals.back().save.file + " of " + Written(arrivals.back().save.savedAt);
        const store::Result result = memory.Add(std::move(arrivals), &added);
        if (!result.ok())
            return result;
        for (const FileNow* file : read)
            g_dealt[file->name] = Dealt{file->written, file->size};
        if (added == 1)
            Log("data: memory: %s is remembered; %s in all, %.0f ms", last.c_str(), Count(memory.List().size(), "save").c_str(), MillisecondsSince(started));
        else if (added > 1)
            Log("data: memory: %d more saves are remembered; %s in all, %.0f ms", added, Count(memory.List().size(), "save").c_str(), MillisecondsSince(started));
        return result;
    });
    if (used)
        g_madeWithout = false;  // said once: whoever asked makes the history anew
    return added > 0 || (used && wanted);
}

void LetGoOfMemory()
{
    if (g_memory == nullptr || !g_inUse || g_letGo)
        return;
    g_letGo = true;  // first of all: if this ends in a fault as well, that was the only try
    if (g_memory->CloseAfterFault())
        Log("data: memory: there was a fault while %s was in use; it has been closed, and what was half done is not kept", g_memory->Name().c_str());
    else
        Log("data: memory: there was a fault inside SQLite; %s stays open until the game ends", g_memory->Name().c_str());
}

void RetryMemoryAfter(std::chrono::milliseconds wait) { g_retryAfter = wait; }

void StandInForHistory()
{
    if (GetHistory() != nullptr)
        return;
    auto history = std::make_shared<History>();
    history->version = ++g_version;
    Log("data: history: stays empty until the saves can be read");
    Publish(std::move(history));
}

}  // namespace tv::data
