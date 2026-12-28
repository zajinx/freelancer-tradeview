// Review of the history and the ship's memory by a second reviewer (Fable, 2026-12-27): what was pressed on, as tests.
//
// Six of these failed on the code as it was reviewed, and pass since:
//   review_lineage_of_parents_that_are_not_earlier_saves
//   review_a_save_stamped_far_ahead_does_not_cost_the_memory
//   review_a_damaged_parent_does_not_cost_the_memory
//   review_a_place_is_not_told_as_known_when_another_fits_as_well
//   full_review_half_of_a_real_save_is_not_taken_for_a_whole_one
//   review_a_clock_put_back_does_not_change_what_was_flown
// (A seventh, of a save that follows itself, is test_review_history_opus.cpp's of parents in a ring.)
// The others passed then as well. Every file a test writes is made under the build folder; the real save folder is only
// ever read, and only by the tests whose name begins with full_.
#include "testing.h"

#include <windows.h>

#include <algorithm>
#include <chrono>
#include <cstdio>
#include <filesystem>
#include <fstream>
#include <functional>
#include <iterator>
#include <random>
#include <set>
#include <tuple>

#include "fixture_install.h"
#include "fixture_saves.h"
#include "fldata/events.h"
#include "fldata/eventwords.h"
#include "fldata/flhash.h"
#include "fldata/index.h"
#include "fldata/ledger.h"
#include "fldata/lineage.h"
#include "fldata/savegame.h"
#include "fldata/snapshot.h"
#include "fulldata.h"
#include "made_up_career.h"
#include "plugin/data/memory.h"
#include "plugin/data/remember.h"
#include "plugin/data/remembered.h"
#include "plugin_stand_ins.h"
#include "sqlite3.h"
#include "told.h"

namespace {

namespace fs = std::filesystem;
using tv::data::History;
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

std::string Bytes(const fs::path& path)
{
    std::ifstream in(path, std::ios::binary);
    return std::string(std::istreambuf_iterator<char>(in), std::istreambuf_iterator<char>());
}

int LoggedWith(const std::string& what)
{
    int count = 0;
    for (const std::string& line : stand_ins::Logged())
        count += line.find(what) != std::string::npos;
    return count;
}

double Since(std::chrono::steady_clock::time_point started)
{
    return std::chrono::duration<double, std::milli>(std::chrono::steady_clock::now() - started).count();
}

// A save folder and a folder for the plugin's memory, both empty and of one test alone (as in test_memory.cpp).
struct Desk {
    explicit Desk(const char* name)
    {
        const fs::path root = MiniInstall() / "scratch" / "review" / name;
        std::error_code ec;
        fs::remove_all(root, ec);
        saves = root / "saves";
        plugin = root / "plugin";
        fs::create_directories(saves, ec);
        fs::create_directories(plugin, ec);
        CHECK(fs::is_empty(saves, ec) && fs::is_empty(plugin, ec));
        stand_ins::Logged().clear();
        tv::data::RememberIn(plugin);
    }
    ~Desk() { tv::data::RememberIn(fs::path()); }

    void Written(const std::string& bytes, const char* as, int ago = 5000) const
    {
        std::ofstream(saves / as, std::ios::binary) << bytes;
        std::error_code ec;
        fs::last_write_time(saves / as, fs::file_time_type::clock::now() - std::chrono::milliseconds(ago), ec);
        CHECK(!ec);
    }
    void GameSaves(const char* fixture, const char* as, int ago = 5000) const { Written(Bytes(FixtureSaves() / fixture), as, ago); }
    void StartAgain() const { tv::data::RememberIn(plugin); }
    fs::path File() const { return plugin / "computer.db"; }

    fs::path saves, plugin;
};

// What the plugin's thread does with a fault (game_data.cpp, Guarded): it is caught, and said here.
bool Faults(void (*work)(void*), void* with)
{
    __try {
        work(with);
    } __except (EXCEPTION_EXECUTE_HANDLER) {
        return true;
    }
    return false;
}

struct WorkingOut {
    const fl::Index* index;
    const fs::path* saves;
    static void Run(void* with)
    {
        const WorkingOut& work = *static_cast<const WorkingOut*>(with);
        tv::data::WorkOutHistory(*work.index, *work.saves);
    }
};

void LineageOfThose(void* parents) { tv::data::LineageOf(*static_cast<const std::vector<int>*>(parents)); }

// The history is asked for as the plugin asks for it; true if that ended in a fault.
bool HistoryFaults(const Desk& desk)
{
    WorkingOut work{&Mini(), &desk.saves};
    return Faults(&WorkingOut::Run, &work);
}

bool Run(const fs::path& file, const char* sql)
{
    sqlite3* db = nullptr;
    bool done = sqlite3_open(file.string().c_str(), &db) == SQLITE_OK;
    done = done && sqlite3_exec(db, sql, nullptr, nullptr, nullptr) == SQLITE_OK;
    sqlite3_close(db);
    return done;
}

std::string All(const fl::Lineage& lineage)
{
    std::string text;
    for (const int parent : lineage.parent)
        text += std::to_string(parent) + " ";
    text += "\n" + std::to_string(lineage.current) + "\n";
    for (size_t i = 0; i < lineage.career.size(); ++i)
        text += std::to_string(lineage.career[i]) + (lineage.onLine[i] != 0 ? "+ " : "- ");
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

}  // namespace

// ------------------------------------------------------------------------------------------------
// Finding 1: the list's order and the `parent` column are trusted
// ------------------------------------------------------------------------------------------------

// LineageOf says "a parent comes before its child" and does not look. What it is given comes out of
// computer.db (Remembered::Lineage), where nothing sees to that: only save_bytes.bytes has a checksum.
// With a parent that is not earlier it indexes careers[-1].
TEST(review_lineage_of_parents_that_are_not_earlier_saves)
{
    std::vector<int> itself = {0};          // a save that follows itself
    std::vector<int> later = {1, -1};       // one that follows a save made after it
    std::vector<int> round = {1, 0, 1};     // two that follow each other
    CHECK(!Faults(&LineageOfThose, &itself));
    CHECK(!Faults(&LineageOfThose, &later));
    CHECK(!Faults(&LineageOfThose, &round));
}

// A save whose stamp has its highest bit set: fl::LoadSnapshot takes any 32 bits for the high half of
// `tstamp`. In memory the list is in order of an unsigned number (MadeBefore), so the save is last and
// follows an earlier one. In the file `saved_at` is a signed number and "ORDER BY saved_at" puts it first.
// From the next Open() on its parent comes after it.
TEST(review_a_save_stamped_far_ahead_does_not_cost_the_memory)
{
    const Desk desk("far-ahead");
    desk.GameSaves("log-1.fl", "Save1a01.fl");
    desk.GameSaves("log-2.fl", "Save1a02.fl");
    desk.GameSaves("log-3.fl", "Save1a03.fl");
    std::string odd = Bytes(FixtureSaves() / "log-now.fl");
    const std::string stamp = "tstamp = 31298740,1293992960";
    const size_t at = odd.find(stamp);
    CHECK(at != std::string::npos);
    if (at == std::string::npos)
        return;
    odd.replace(at, stamp.size(), "tstamp = 4000000000,0");
    desk.Written(odd, "AutoSave.fl");

    // It is taken in, and the history is made with it: all is well as long as the list is the one in memory.
    CHECK(!HistoryFaults(desk));
    std::shared_ptr<const History> history = tv::data::GetHistory();
    CHECK(history->source == History::Source::Database);
    CHECK_EQ(history->moments.size(), size_t(4));
    const int version = history->version;

    // The next time the history is wanted (the window is opened again, or the game has saved).
    CHECK(!HistoryFaults(desk));
    history = tv::data::GetHistory();
    CHECK(history->version > version);  // a new one was made
    CHECK(history->source == History::Source::Database);
    CHECK_EQ(LoggedWith("it is left alone until the game is started again"), 0);

    // And every time the game is started from then on, with the odd file long gone.
    std::error_code ec;
    fs::remove(desk.saves / "AutoSave.fl", ec);
    desk.StartAgain();
    stand_ins::Logged().clear();
    CHECK(!HistoryFaults(desk));
    CHECK(!HistoryFaults(desk));
    CHECK(tv::data::GetHistory()->source == History::Source::Database);
    CHECK_EQ(tv::data::GetHistory()->moments.size(), size_t(4));
    CHECK_EQ(LoggedWith("it is left alone until the game is started again"), 0);
    // Nor are saves remembered any more.
    desk.GameSaves("log-later.fl", "AutoSave.fl");
    CHECK(tv::data::RememberNewSaves(desk.saves));
}

// One value of the `parent` column is not what was written (a bit that flipped on the disk, a tool, a
// hand): SQLite's own check does not see it, and it has no checksum.
TEST(review_a_damaged_parent_does_not_cost_the_memory)
{
    const Desk desk("damaged-parent");
    desk.GameSaves("log-1.fl", "Save1a01.fl");
    desk.GameSaves("log-2.fl", "Save1a02.fl");
    desk.GameSaves("log-3.fl", "Save1a03.fl");
    desk.GameSaves("log-now.fl", "AutoSave.fl");
    CHECK(!HistoryFaults(desk));
    CHECK_EQ(tv::data::GetHistory()->moments.size(), size_t(4));
    CHECK(tv::data::GetHistory()->source == History::Source::Database);

    CHECK(Run(desk.File(), "UPDATE save SET parent = id WHERE id = (SELECT id FROM save ORDER BY saved_at LIMIT 1)"));
    desk.StartAgain();
    stand_ins::Logged().clear();
    CHECK(!HistoryFaults(desk));
    CHECK(!HistoryFaults(desk));
    const std::shared_ptr<const History> history = tv::data::GetHistory();
    CHECK_EQ(history->moments.size(), size_t(4));
    CHECK(history->source == History::Source::Database);
    CHECK_EQ(LoggedWith("it is left alone until the game is started again"), 0);
}

// ------------------------------------------------------------------------------------------------
// Pressed on, and found to hold
// ------------------------------------------------------------------------------------------------

// The player's own saves, taken in one at a time in any order (as when files are copied back into the folder,
// or a second copy of the game has some of them first), with the file closed and opened in between: they
// hang together as the saves themselves tell it, and each comes back whole.
TEST(full_review_real_saves_taken_in_any_order_hang_together_the_same)
{
    fs::path folder;
    if (!fulldata::Saves(&folder))
        return;
    std::vector<fl::Snapshot> saves;
    std::set<uint64_t> contents;
    for (fl::Snapshot& save : fl::ReadSnapshots(folder, nullptr))
        if (contents.insert(save.content).second)
            saves.push_back(std::move(save));
    CHECK(saves.size() > 5);
    const std::string expected = All(fl::TraceLineage(saves));

    const fs::path scratch = MiniInstall() / "scratch" / "review" / "any-order";
    std::error_code ec;
    fs::remove_all(scratch, ec);
    fs::create_directories(scratch, ec);
    for (unsigned seed = 1; seed <= 6; ++seed) {
        const fs::path file = scratch / ("computer-" + std::to_string(seed) + ".db");
        std::vector<size_t> order(saves.size());
        for (size_t i = 0; i < order.size(); ++i)
            order[i] = i;
        std::mt19937 dice(seed);
        std::shuffle(order.begin(), order.end(), dice);
        // Two copies of the game, each with the file open in its own way, take turns.
        Remembered one(file), other(file);
        CHECK(one.Open().ok());
        CHECK(other.Open().ok());
        for (size_t i = 0; i < order.size(); ++i) {
            Remembered& memory = i % 2 == 0 ? one : other;
            if (dice() % 4 == 0) {
                memory.Close();
                CHECK(memory.Open().ok());
            }
            int added = 0;
            std::vector<Remembered::Arrival> arrival;
            arrival.push_back({saves[order[i]], 1, 1});
            CHECK(memory.Add(std::move(arrival), &added).ok());
            CHECK_EQ(added, 1);
        }
        one.Close();
        other.Close();
        Remembered memory(file);
        memory.CheckAgain();
        const tv::store::Result opened = memory.Open();
        CHECK(opened.ok() && opened.text.empty());
        CHECK_EQ(memory.LeftOut(), 0);
        CHECK_EQ(memory.List().size(), saves.size());
        if (memory.List().size() != saves.size())
            continue;
        CHECK_EQ(FirstDifference(expected, All(memory.Lineage())), std::string());
        for (size_t i = 0; i < saves.size(); ++i) {
            fl::Snapshot back;
            CHECK(memory.Whole(static_cast<int>(i), &back).ok());
            CHECK_EQ(FirstDifference(Told(saves[i]), Told(back)), std::string());
        }
    }
}

// What the watch costs while the player flies and nothing is saved: the folder is listed every two seconds.
// A save folder may lie in a synced folder, where every file is a reparse point and std::filesystem opens each
// one to learn its time and length. Nothing stays open after it.
TEST(full_review_watching_the_real_folder_costs_little_and_leaves_nothing_open)
{
    fs::path folder;
    if (!fulldata::Saves(&folder))
        return;
    const Desk desk("watch-real");
    auto started = std::chrono::steady_clock::now();
    CHECK(tv::data::RememberNewSaves(folder));  // reads them; writes only the desk's computer.db
    const double first = Since(started);
    CHECK(!tv::data::RememberNewSaves(folder));

    DWORD before = 0, after = 0;
    GetProcessHandleCount(GetCurrentProcess(), &before);
    FILETIME made, gone, kernel0, user0, kernel1, user1;
    GetThreadTimes(GetCurrentThread(), &made, &gone, &kernel0, &user0);
    started = std::chrono::steady_clock::now();
    const int looks = 300;
    for (int i = 0; i < looks; ++i)
        CHECK(!tv::data::RememberNewSaves(folder));
    const double each = Since(started) / looks;
    GetThreadTimes(GetCurrentThread(), &made, &gone, &kernel1, &user1);
    GetProcessHandleCount(GetCurrentProcess(), &after);
    const auto ms = [](const FILETIME& a, const FILETIME& b) {
        return static_cast<double>((static_cast<uint64_t>(b.dwHighDateTime) << 32 | b.dwLowDateTime) -
                                   (static_cast<uint64_t>(a.dwHighDateTime) << 32 | a.dwLowDateTime)) / 10000.0;
    };
    std::printf("    the first look (every save taken in): %.0f ms; a look with nothing new: %.2f ms (%.2f of them on the processor); handles %lu before, %lu after\n",
                first, each, (ms(kernel0, kernel1) + ms(user0, user1)) / looks, before, after);
    CHECK(after <= before + 2);
    CHECK(each < 3 * 10.0);  // of every 2000
    // Nobody has the memory open between two looks, and none of the saves.
    const HANDLE memory = CreateFileW(desk.File().c_str(), GENERIC_READ, 0, nullptr, OPEN_EXISTING, 0, nullptr);
    CHECK(memory != INVALID_HANDLE_VALUE);
    if (memory != INVALID_HANDLE_VALUE)
        CloseHandle(memory);
}

// The same save under two names (the player copied a file): it is there once, and the copy is not
// read again by every look of the watch.
TEST(review_a_copy_of_a_save_is_looked_at_once_by_the_watch)
{
    const Desk desk("copy");
    desk.GameSaves("log-1.fl", "Save1a01.fl");
    desk.GameSaves("log-2.fl", "Save1a02.fl");
    desk.GameSaves("log-2.fl", "Copy of it.fl", 4000);
    CHECK(tv::data::RememberNewSaves(desk.saves));
    for (int i = 0; i < 3; ++i)
        CHECK(!tv::data::RememberNewSaves(desk.saves));
    Remembered memory(desk.File());
    CHECK(memory.Open().ok());
    CHECK_EQ(memory.List().size(), size_t(2));
}

// Credits at the game's limit, beyond it, at nothing and below: every stretch's events still add up to the
// change to the last credit, and so does the ledger. (The evening's saves with other sums in them.)
TEST(review_credits_at_the_limit_and_below_nothing_still_add_up)
{
    const double sums[][6] = {
        {999999999.0, 0.0, 999999999.0, 1.0, 999999998.0, 999999999.0},
        {0.0, 999999999.0, 0.0, 0.0, 0.0, 0.0},
        {-5000.0, 2000000000.0, -2000000000.0, 4000000000.0, 0.5, 4294967296.0},  // what a hand-edited save may hold
        {500.0, 499.0, 500.0, 501.0, 500.0, 499.0},
    };
    const fl::Catalog catalog(Mini());
    for (const auto& money : sums) {
        std::vector<fl::Snapshot> saves;
        for (const char* file : {"log-1.fl", "log-2.fl", "log-3.fl", "log-now.fl", "log-later.fl", "log-last.fl"}) {
            fl::Snapshot save;
            CHECK(fl::LoadSnapshot(FixtureSaves() / file, &save, nullptr));
            save.pilot.money = money[saves.size()];
            saves.push_back(save);
        }
        const fl::Lineage lineage = fl::TraceLineage(saves);
        CHECK_EQ(lineage.careers.size(), size_t(1));
        if (lineage.careers.size() != 1)
            continue;
        const std::vector<int>& line = lineage.careers[0].line;
        const std::vector<fl::Stretch> stretches = fl::StretchesOf(catalog, saves, line);
        for (const fl::Stretch& stretch : stretches) {
            if (stretch.before < 0)
                continue;
            double sum = 0.0;
            for (const fl::Event& event : stretch.events)
                sum += event.credits;
            CHECK_EQ(sum, saves[static_cast<size_t>(stretch.after)].pilot.money - saves[static_cast<size_t>(stretch.before)].pilot.money);
        }
        const fl::Ledger ledger = fl::MakeLedger(catalog, saves, stretches);
        CHECK_EQ(ledger.first, saves[static_cast<size_t>(line.front())].pilot.money);
        CHECK_EQ(ledger.last, saves[static_cast<size_t>(line.back())].pilot.money);
        CHECK_EQ(ledger.first + ledger.goodsSpent + ledger.goodsEarned + ledger.ships + ledger.equipment + ledger.supplies + ledger.missions + ledger.otherIncome +
                     ledger.otherCosts,
                 ledger.last);
        CHECK(ledger.goodsSpent <= 0.0 && ledger.otherCosts <= 0.0 && ledger.goodsEarned >= 0.0 && ledger.otherIncome >= 0.0);
        // And the history the plugin makes of them says the same as the library, and comes back from it.
        const tv::data::History history = tv::data::MakeHistory(catalog, saves);
        CHECK_EQ(history.ledger.last - history.ledger.first, ledger.last - ledger.first);
        double flown = 0.0;
        for (const fl::Flight& flight : history.flights)
            flown += flight.credits;
        CHECK_EQ(flown, ledger.last - ledger.first);
    }
}

// ------------------------------------------------------------------------------------------------
// Finding 2: where a trade was made is told as known as soon as the credits come out
// ------------------------------------------------------------------------------------------------

namespace {

// A pilot with 10,000 credits in a test fighter, docked and walking about there (as in test_events.cpp).
fl::Snapshot DockedAt(const char* system)
{
    fl::Snapshot save;
    save.pilot.system = system;
    save.pilot.base = std::string(system) + "_01_Base";
    save.room = 1;
    save.pilot.money = 10000;
    save.pilot.ship = fl::CreateId("test_fighter");
    save.pilot.missionNum = 1;
    for (const char* name : {"Aa01", "Bb01", "Cc01"}) {
        save.visited.systems.insert(fl::CreateId(name));
        save.visited.bases.insert(fl::CreateId(std::string(name) + "_01_Base"));
    }
    for (const char* name : {"Aa01_to_Bb01", "Bb01_to_Aa01", "Bb01_to_Cc01", "Cc01_to_Bb01"})
        save.map.push_back({fl::CreateId(name), 1});
    std::sort(save.map.begin(), save.map.end(), [](const auto& a, const auto& b) { return a.what < b.what; });
    return save;
}

// What the log says of the gun that was sold on a flight from Beta Station to Planet Alpha: the heading it
// stands under, and its line.
std::string SaleOfTheGun(const fl::Index& index, double paid)
{
    const fl::Catalog catalog(index);
    fl::Snapshot before = DockedAt("Bb01"), after = DockedAt("Aa01");
    fl::Snapshot::Carried gun;
    gun.item = fl::CreateId("test_gun_01");
    gun.count = 1;
    before.hold.push_back(gun);
    before.savedAt = 1000;
    after.savedAt = 2000;
    after.pilot.secondsPlayed = 600;
    after.pilot.money = before.pilot.money + paid;
    const std::vector<fl::Snapshot> saves = {before, after};
    const std::vector<fl::Flight> flights = fl::FlightsOf(catalog, saves, fl::StretchesOf(catalog, saves, {0, 1}));
    const fl::Narrator narrator(catalog);
    std::string said;
    for (const fl::Flight& flight : flights)
        for (const fl::Chapter& chapter : narrator.Tell(flight).chapters)
            for (const fl::EventLine& line : chapter.lines)
                if (fl::TextOf(line).find("TEST LASER") != std::string::npos)
                    said += fl::TextOf(chapter.title) + ": " + fl::TextOf(line);
    return said;
}

}  // namespace

// In the game a dealer pays the same for used equipment wherever it is (0.3 of a list price that few bases
// change), so the credits come out whichever of the bases on a flight it was sold at. The rule then takes
// the first of them, and the words say it as known: "exactly", and no "probably".
TEST(review_a_place_is_not_told_as_known_when_another_fits_as_well)
{
    // The mini install as it is: Planet Alpha lists the gun at 1.1 of its price, Beta Station at 1.
    // 600 is what Beta Station pays and 660 what Planet Alpha does, so the credits say where it was.
    CHECK_EQ(SaleOfTheGun(Mini(), 600.0), std::string("At Beta Station: Sold 1 TEST LASER [exactly +600]"));
    const std::string atAlpha = SaleOfTheGun(Mini(), 660.0);
    CHECK(atAlpha.find("Planet Alpha") != std::string::npos && atAlpha.find("[exactly +660]") != std::string::npos);

    // Both pay the same, as nearly all dealers do: sold before leaving Beta Station, or after landing on
    // Planet Alpha (the save was made walking about there). Nothing in the saves says which.
    fl::Index same = Mini();
    const int alpha = same.universe.FindBase("Aa01_01_Base"), gun = same.goods.FindGood("test_gun_01");
    CHECK(alpha >= 0 && gun >= 0);
    if (alpha < 0 || gun < 0)
        return;
    for (fl::MarketGood& line : same.markets.bases[static_cast<size_t>(alpha)].goods)
        if (line.good == gun)
            line.multiplier = 1.0;
    const std::string said = SaleOfTheGun(same, 600.0);
    std::printf("    with the same price at both: %s\n", said.c_str());
    CHECK(!said.empty());
    CHECK(said.find("probably") != std::string::npos);  // it is a guess, and has to be worded as one
}

// ------------------------------------------------------------------------------------------------
// Measured: who lets go of the old history
// ------------------------------------------------------------------------------------------------

// overlay.cpp keeps the history it draws from (`g_history = data::GetHistory()` in every frame with the window
// open). When the data thread has published a new one, that line lets go of the last hold on the old one,
// so the old history is taken apart on the thread the game draws on, not on the data thread as Publish() in
// memory.cpp means it to be. This says how long that takes.
TEST(review_letting_go_of_a_history_of_2000_saves)
{
    CareerPlan plan;
    plan.saves = 2000;
    plan.goesBackEvery = 15;
    const std::vector<fl::Snapshot> saves = MakeUpCareer(Mini(), plan);
    auto history = std::make_shared<const History>(tv::data::MakeHistory(fl::Catalog(Mini()), saves));
    size_t events = 0;
    for (const fl::Flight& flight : history->flights)
        events += flight.events.size();
    const auto started = std::chrono::steady_clock::now();
    history.reset();
    const double took = Since(started);
    std::printf("    a history of %zu saves (%zu events along its line) is taken apart in %.1f ms\n", saves.size(), events, took);
    CHECK(took < 100.0);
}

// ------------------------------------------------------------------------------------------------
// Finding 4: how much of a save may be missing before the reader notices
// ------------------------------------------------------------------------------------------------

// fl::ParseSnapshot takes a save for whole once a section begins after [Time] ("the clock is near the end").
// In the player's own saves [Time] is in the middle: half the file comes after it. So the reader itself
// refuses a save that is being written only during the first half of the writing; a cut copy has another
// fingerprint and would be kept as a save of its own. What stands between that and the memory is only the
// rule in memory.cpp (left alone for a second, the same before and after).
TEST(full_review_half_of_a_real_save_is_not_taken_for_a_whole_one)
{
    fs::path folder;
    if (!fulldata::Saves(&folder))
        return;
    fl::SaveFile newest;
    CHECK(fl::NewestSave(folder, &newest));
    const std::string text = fl::DecodeSave(Bytes(newest.path));
    fl::Snapshot whole;
    CHECK(fl::ParseSnapshot(text, &whole, nullptr));
    size_t least = text.size();
    for (size_t length = text.size(); length > 0; length -= std::min<size_t>(length, 997)) {
        fl::Snapshot part;
        if (fl::ParseSnapshot(std::string_view(text).substr(0, length), &part, nullptr) && part.content != whole.content)
            least = length;
    }
    std::printf("    %s: %zu bytes; the first %zu of them (%.0f %%) already read as a whole save\n", fl::PathText(newest.path.filename()).c_str(), text.size(), least,
                100.0 * static_cast<double>(least) / static_cast<double>(text.size()));
    CHECK(least > text.size() - text.size() / 20);  // all but the very end
}

// ------------------------------------------------------------------------------------------------
// Finding 5: the computer's clock put back
// ------------------------------------------------------------------------------------------------

namespace {

History EveningWith(const std::function<void(std::vector<fl::Snapshot>*)>& change)
{
    std::vector<fl::Snapshot> saves;
    for (const char* file : {"log-1.fl", "log-2.fl", "log-3.fl", "log-now.fl", "log-later.fl", "log-last.fl"}) {
        fl::Snapshot save;
        CHECK(fl::LoadSnapshot(FixtureSaves() / file, &save, nullptr));
        saves.push_back(save);
    }
    change(&saves);
    std::sort(saves.begin(), saves.end(), [](const fl::Snapshot& a, const fl::Snapshot& b) {
        return std::tie(a.savedAt, a.pilot.secondsPlayed, a.file) < std::tie(b.savedAt, b.pilot.secondsPlayed, b.file);
    });
    return tv::data::MakeHistory(fl::Catalog(Mini()), saves);
}

std::string InShort(const History& history)
{
    return std::to_string(history.flights.size()) + " flights along " + std::to_string(history.line.size()) + " of " + std::to_string(history.moments.size()) +
           " saves, " + std::to_string(history.flightsOffLine) + " gone back on; " + std::to_string(history.careers) + " career(s)";
}

}  // namespace

// A save's stamp is the computer's own time of day, and "a save cannot follow one made after it" goes by it
// (fl::CanFollow, Remembered::MayFollow). w1-history's report has the hour that comes twice in autumn. It is
// more than that: whenever the clock is put back by more than the time since an earlier save (a flat battery,
// a second system on the computer that keeps the clock in another way, a journey west), what was flown in
// between is told as flown "and then gone back on", or the career is told as two. With the memory the link is
// kept for good.
TEST(review_a_clock_put_back_does_not_change_what_was_flown)
{
    const uint64_t hour = 36000000000ull;
    const History asFlown = EveningWith([](std::vector<fl::Snapshot>*) {});
    CHECK_EQ(InShort(asFlown), std::string("3 flights along 5 of 6 saves, 1 gone back on; 1 career(s)"));

    // Before the evening's last two saves the clock was put back by an hour.
    const History anHour = EveningWith([hour](std::vector<fl::Snapshot>* saves) {
        (*saves)[4].savedAt -= hour;
        (*saves)[5].savedAt -= hour;
    });
    std::printf("    put back an hour before the last two saves: %s\n", InShort(anHour).c_str());
    CHECK_EQ(InShort(anHour), InShort(asFlown));

    // Before the last save it was put back by a year.
    const History aYear = EveningWith([hour](std::vector<fl::Snapshot>* saves) { saves->back().savedAt -= 365 * 24 * hour; });
    std::printf("    put back a year before the last save: %s\n", InShort(aYear).c_str());
    CHECK_EQ(InShort(aYear), InShort(asFlown));
}
