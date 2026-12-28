// The history the plugin makes of the save games (src/plugin/data/memory.h): an evening's flying on
// the mini install, the weeks under saves\past, and a player's own saves. And the saves it remembers by
// itself (remember.h), so that all of it stays when the game has written over the files: what may go
// wrong with that, and what it takes with 5,000 of them. (The database itself: test_remembered.cpp.)
// Every folder a test writes to is made under the build folder.
#include "testing.h"

#include <windows.h>
#include <psapi.h>

#include <algorithm>
#include <chrono>
#include <cstdio>
#include <filesystem>
#include <fstream>
#include <iterator>

#include "bad_read.h"
#include "fixture_install.h"
#include "fixture_saves.h"
#include "fldata/index.h"
#include "fulldata.h"
#include "made_up_career.h"
#include "plugin/data/memory.h"
#include "plugin/data/remember.h"
#include "plugin/data/remembered.h"
#include "plugin/data/saved_at.h"
#include "plugin/data/snapshot_code.h"
#include "plugin_stand_ins.h"
#include "sqlite3.h"
#include "told.h"

namespace {

using tv::data::History;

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

// The evening's saves of that name, as they lie in the folder after it.
std::vector<fl::Snapshot> Evening(const std::vector<const char*>& files)
{
    std::vector<fl::Snapshot> saves;
    for (const char* file : files) {
        fl::Snapshot save;
        std::string error;
        CHECK(fl::LoadSnapshot(FixtureSaves() / file, &save, &error));
        saves.push_back(save);
    }
    return saves;
}

History Of(const std::vector<const char*>& files) { return tv::data::MakeHistory(fl::Catalog(Mini()), Evening(files)); }

const std::vector<double>& StandingWith(const History& history, const char* faction)
{
    return history.standing[static_cast<size_t>(Mini().factions.Find(faction))];
}

std::string List(const std::vector<double>& values)
{
    std::string text;
    for (const double value : values) {
        char one[40];
        std::snprintf(one, sizeof(one), "%s%g", text.empty() ? "" : " ", value);
        text += one;
    }
    return text;
}

}  // namespace

TEST(memory_the_evening_as_a_history)
{
    const History history = Of({"log-1.fl", "log-2.fl", "log-3.fl", "log-now.fl", "log-later.fl", "log-last.fl"});
    CHECK_EQ(history.moments.size(), size_t(6));
    CHECK_EQ(history.careers, 1);
    CHECK_EQ(history.career, 0);
    CHECK_EQ(history.pilot, std::string("Trent"));
    CHECK(history.line == std::vector<int>({0, 1, 3, 4, 5}));
    if (history.moments.size() != 6)
        return;

    const History::Moment& first = history.moments[0];
    CHECK_EQ(first.file, std::string("log-1.fl"));
    CHECK_EQ(first.title, std::string("First flight"));
    CHECK_EQ(first.written, std::string("2026-12-25 15:15"));
    CHECK(first.savedAt != 0 && first.savedAt < history.moments[1].savedAt);
    CHECK_EQ(first.secondsPlayed, 900.0);
    CHECK_EQ(first.credits, 500.0);
    CHECK_EQ(first.level, 0);
    CHECK_EQ(first.place.systemName, std::string("Alpha"));
    CHECK_EQ(first.place.base, -1);
    CHECK_EQ(first.career, 0);
    CHECK(first.onLine);
    CHECK_EQ(history.moments[5].level, 5);
    CHECK_EQ(history.moments[5].place.baseName, std::string("Planet Alpha"));
    CHECK(!history.moments[2].onLine);
    CHECK_EQ(history.moments[2].title, std::string("Before the long haul"));
    // What the pilot flew and had done by then; also in the save that was gone back on.
    const int kills[] = {0, 3, 9, 12, 14, 15}, missions[] = {0, 1, 2, 3, 3, 4};
    for (size_t i = 0; i < 6; ++i) {
        CHECK_EQ(history.moments[i].shipName, std::string("Test Fighter"));
        CHECK_EQ(history.moments[i].kills, kills[i]);
        CHECK_EQ(history.moments[i].missionsDone, missions[i]);
    }

    // To Planet Alpha; with the gold to Beta Station; by Delta back to Planet Alpha.
    CHECK_EQ(history.flights.size(), size_t(3));
    if (history.flights.size() != 3)
        return;
    CHECK_EQ(history.flights[0].to.baseName, std::string("Planet Alpha"));
    CHECK_EQ(history.flights[1].from.baseName, std::string("Planet Alpha"));
    CHECK_EQ(history.flights[1].to.baseName, std::string("Beta Station"));
    CHECK_EQ(history.flights[1].first, 1);
    CHECK_EQ(history.flights[1].last, 3);
    CHECK_EQ(history.flights[2].to.baseName, std::string("Planet Alpha"));
    int hostile = 0, friendly = 0;
    for (const fl::Event& event : history.flights[1].events) {
        hostile += event.crossing == fl::Crossing::BecameHostile && event.what.nickname == "li_n_grp";
        friendly += event.crossing == fl::Crossing::BecameFriendly && event.what.nickname == "li_p_grp";
    }
    CHECK_EQ(hostile, 1);
    CHECK_EQ(friendly, 1);

    // 30 gold for 50 each, sold for 150 each.
    CHECK_EQ(history.ledger.runs.size(), size_t(1));
    if (!history.ledger.runs.empty()) {
        const fl::Ledger::Run& run = history.ledger.runs[0];
        CHECK_EQ(run.good.nickname, std::string("commodity_gold"));
        CHECK_EQ(run.from.baseName + " > " + run.to.baseName, std::string("Planet Alpha > Beta Station"));
        CHECK_EQ(run.units, 30);
        CHECK_EQ(run.Profit(), 3000.0);
    }
    CHECK_EQ(history.ledger.first, 500.0);
    CHECK_EQ(history.ledger.last, 25800.0);

    // Every faction of the index has its line, with a value for each save on it.
    CHECK_EQ(history.standing.size(), Mini().factions.factions.size());
    CHECK_EQ(List(StandingWith(history, "li_n_grp")), std::string("-0.4 -0.52 -0.7 -0.7 -0.7"));
    CHECK_EQ(List(StandingWith(history, "li_p_grp")), std::string("0.5 0.55 0.65 0.65 0.65"));
    CHECK_EQ(List(StandingWith(history, "fc_b_grp")), std::string("0 0 0 0 0"));
}

TEST(memory_what_was_gone_back_on)
{
    const History history = Of({"log-1.fl", "log-2.fl", "log-3.fl", "log-now.fl"});
    CHECK(history.line == std::vector<int>({0, 1, 3}));
    CHECK_EQ(history.offLine.size(), size_t(1));
    CHECK_EQ(history.flightsOffLine, 1);
    if (history.offLine.size() != 1)
        return;
    const History::OffLine& off = history.offLine[0];
    CHECK_EQ(off.from, 1);
    CHECK(off.moments == std::vector<int>({2}));
    CHECK_EQ(off.flights.size(), size_t(1));
    if (off.flights.size() != 1)
        return;
    CHECK_EQ(off.flights[0].from.baseName + " > " + off.flights[0].to.baseName, std::string("Planet Alpha > Beta Station"));
    CHECK_EQ(off.flights[0].first, 1);
    CHECK_EQ(off.flights[0].last, 2);
    CHECK_EQ(off.flights[0].cargo.size(), size_t(1));
    int failed = 0;
    for (const fl::Event& event : off.flights[0].events) {
        failed += event.kind == fl::EventKind::MissionFailed ? event.count : 0;
        CHECK(event.kind != fl::EventKind::Began);  // the save it left from is no beginning
    }
    CHECK_EQ(failed, 1);
}

// While the overlay test runs, AutoSave.fl is each of the last three in turn. Even with what lay between
// written over, the folder tells of two flights, a trade and one flight gone back on.
TEST(memory_the_evening_with_its_autosave_written_over)
{
    const History history = Of({"log-1.fl", "log-2.fl", "log-3.fl", "log-last.fl"});
    CHECK(history.line == std::vector<int>({0, 1, 3}));
    CHECK_EQ(history.flights.size(), size_t(2));
    CHECK_EQ(history.flightsOffLine, 1);
    CHECK_EQ(history.ledger.runs.size(), size_t(1));
    CHECK_EQ(List(StandingWith(history, "li_n_grp")), std::string("-0.4 -0.52 -0.7"));
}

TEST(memory_without_a_save_there_is_no_career)
{
    const History history = tv::data::MakeHistory(fl::Catalog(Mini()), {});
    CHECK(history.moments.empty() && history.line.empty() && history.flights.empty() && history.offLine.empty());
    CHECK_EQ(history.careers, 0);
    CHECK_EQ(history.career, -1);
    CHECK_EQ(history.standing.size(), Mini().factions.factions.size());
    for (const std::vector<double>& one : history.standing)
        CHECK(one.empty());
}

// Two careers in one folder: the one played last counts, the other's saves are told apart from it.
TEST(memory_two_careers_and_the_one_being_played)
{
    const History history = tv::data::MakeHistory(fl::Catalog(Mini()), fl::ReadSnapshots(FixtureSaves() / "past", nullptr));
    CHECK_EQ(history.careers, 2);
    CHECK_EQ(history.moments.size(), size_t(10));
    CHECK_EQ(history.line.size(), size_t(7));
    CHECK_EQ(history.flights.size(), size_t(4));
    CHECK_EQ(history.offLine.size(), size_t(1));
    CHECK_EQ(history.flightsOffLine, 1);
    int others = 0;
    for (const History::Moment& moment : history.moments)
        others += moment.career != history.career;
    CHECK_EQ(others, 2);
    for (const History::Moment& moment : history.moments) {  // nobody looks into the saves of a career that is not played
        CHECK_EQ(moment.kills >= 0 && moment.missionsDone >= 0 && !moment.shipName.empty(), moment.career == history.career);
        CHECK_EQ(moment.kills == -1 && moment.missionsDone == -1 && moment.shipName.empty(), moment.career != history.career);
    }
}

TEST(memory_is_published_with_a_version_and_stands_in_when_there_is_none)
{
    stand_ins::Logged().clear();
    CHECK(tv::data::GetHistory() == nullptr);
    tv::data::StandInForHistory();
    const std::shared_ptr<const History> none = tv::data::GetHistory();
    CHECK(none != nullptr && none->moments.empty() && none->version > 0);

    tv::data::WorkOutHistory(Mini(), FixtureSaves() / "past");
    const std::shared_ptr<const History> history = tv::data::GetHistory();
    CHECK(history != nullptr && history->version > none->version);
    CHECK_EQ(history->flights.size(), size_t(4));
    CHECK(history->source == History::Source::Saves);
    CHECK(history->problems.empty());
    CHECK(stand_ins::LoggedLine("data: history: 4 flights along 7 of 10 saves, 1 gone back on; 2 careers; made of the save games in "));

    // One that is there stays, whatever goes wrong after it.
    tv::data::StandInForHistory();
    CHECK(tv::data::GetHistory() == history);

    // What cannot be read is told of, and the rest is there.
    stand_ins::Logged().clear();
    tv::data::WorkOutHistory(Mini(), FixtureSaves() / "damaged");
    CHECK_EQ(tv::data::GetHistory()->moments.size(), size_t(1));
    CHECK_EQ(tv::data::GetHistory()->problems.size(), size_t(3));
    CHECK(stand_ins::LoggedLine("data: history: 3 save games could not be read; the first: "));

    // No folder: no saves, and no complaint.
    stand_ins::Logged().clear();
    tv::data::WorkOutHistory(Mini(), std::filesystem::path());
    CHECK(tv::data::GetHistory()->moments.empty());
    CHECK(tv::data::GetHistory()->problems.empty());
    CHECK(history->flights.size() == 4);  // whoever still holds an older one can go on using it
}

// ------------------------------------------------------------------------------------------------
// The saves the plugin remembers by itself
// ------------------------------------------------------------------------------------------------

namespace {

namespace fs = std::filesystem;

// A save folder and a folder for the plugin's memory, both empty and of this test alone. Nothing is
// remembered any more once it is over.
struct Desk {
    explicit Desk(const char* name)
    {
        const fs::path root = MiniInstall() / "scratch" / "memory" / name;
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

    // The game writes that fixture as `as`, `ago` ms before now.
    void GameSaves(const char* fixture, const char* as, int ago = 5000) const
    {
        std::error_code ec;
        fs::copy_file(FixtureSaves() / fixture, saves / as, fs::copy_options::overwrite_existing, ec);
        CHECK(!ec);
        fs::last_write_time(saves / as, fs::file_time_type::clock::now() - std::chrono::milliseconds(ago), ec);
        CHECK(!ec);
    }
    // As the game does while the overlay test runs: three saves that stay, and an autosave written over twice.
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
    void DeleteSaves() const
    {
        std::error_code ec;
        for (const fs::directory_entry& entry : fs::directory_iterator(saves))
            fs::remove(entry.path(), ec);
        CHECK(fs::is_empty(saves, ec));
    }

    std::shared_ptr<const History> History() const
    {
        tv::data::WorkOutHistory(Mini(), saves);
        return tv::data::GetHistory();
    }
    // The next time the game is started.
    void StartAgain() const { tv::data::RememberIn(plugin); }
    fs::path File() const { return plugin / "computer.db"; }

    // What is in the plugin's folder, in order, with a space between.
    std::string Files() const
    {
        std::vector<std::string> names;
        for (const fs::directory_entry& entry : fs::directory_iterator(plugin))
            names.push_back(entry.path().filename().string());
        std::sort(names.begin(), names.end());
        std::string text;
        for (const std::string& name : names)
            text += (text.empty() ? "" : " ") + name;
        return text;
    }

    fs::path saves, plugin;
};

// The whole evening as the memory has it: three of its saves were in the autosave, one after the other.
const std::string& ToldEvening()
{
    static std::string told;
    if (told.empty()) {
        std::vector<fl::Snapshot> saves = Evening({"log-1.fl", "log-2.fl", "log-3.fl", "log-now.fl", "log-later.fl", "log-last.fl"});
        const char* const files[] = {"Save1a01.fl", "Save1a02.fl", "Save1a03.fl", "AutoSave.fl", "AutoSave.fl", "AutoSave.fl"};
        for (size_t i = 0; i < saves.size(); ++i)
            saves[i].file = files[i];
        told = Told(tv::data::MakeHistory(fl::Catalog(Mini()), saves));
    }
    return told;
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

// Whether nobody has the file open: it can be had for oneself.
bool IsClosed(const fs::path& file)
{
    const HANDLE handle = CreateFileW(file.c_str(), GENERIC_READ, 0, nullptr, OPEN_EXISTING, 0, nullptr);
    if (handle == INVALID_HANDLE_VALUE)
        return false;
    CloseHandle(handle);
    return true;
}

double Since(std::chrono::steady_clock::time_point started)
{
    return std::chrono::duration<double, std::milli>(std::chrono::steady_clock::now() - started).count();
}

// A file layer between SQLite and Windows that does as Windows does, until it is told to fail.
struct Trouble {
    static inline int writesLeft = -1;            // after so many more writes each one fails; -1: none does
    static inline bool faults = false;            // the next reading ends in an access violation
    static inline sqlite3_vfs* windows = nullptr;
    static inline sqlite3_io_methods plain, failing;

    static int Write(sqlite3_file* file, const void* bytes, int length, sqlite3_int64 at)
    {
        if (writesLeft == 0)
            return SQLITE_FULL;
        if (writesLeft > 0)
            --writesLeft;
        return plain.xWrite(file, bytes, length, at);
    }
    static int Read(sqlite3_file* file, void* bytes, int length, sqlite3_int64 at)
    {
        if (faults) {
            faults = false;
            RaiseException(EXCEPTION_ACCESS_VIOLATION, 0, 0, nullptr);
        }
        return plain.xRead(file, bytes, length, at);
    }
    static int Open(sqlite3_vfs*, sqlite3_filename name, sqlite3_file* file, int flags, int* result)
    {
        const int code = windows->xOpen(windows, name, file, flags, result);
        if (file->pMethods != nullptr) {
            plain = failing = *file->pMethods;
            failing.xWrite = &Write;
            failing.xRead = &Read;
            file->pMethods = &failing;
        }
        return code;
    }

    Trouble()
    {
        windows = sqlite3_vfs_find(nullptr);
        layer_ = *windows;
        layer_.zName = "tv_trouble";
        layer_.xOpen = &Open;
        sqlite3_vfs_register(&layer_, 1);
    }
    ~Trouble()
    {
        writesLeft = -1;
        faults = false;
        sqlite3_vfs_unregister(&layer_);
        sqlite3_vfs_register(windows, 1);
    }

private:
    static inline sqlite3_vfs layer_;
};

bool FaultsWhileWorkingOut(const fl::Index* index, const fs::path* saves)
{
    __try {
        tv::data::WorkOutHistory(*index, *saves);
    } __except (EXCEPTION_EXECUTE_HANDLER) {
        return true;
    }
    return false;
}

}  // namespace

TEST(memory_what_the_game_wrote_over_stays)
{
    const Desk desk("written-over");
    desk.GameSaves("log-1.fl", "Save1a01.fl");
    desk.GameSaves("log-2.fl", "Save1a02.fl");
    desk.GameSaves("log-3.fl", "Save1a03.fl");
    desk.GameSaves("log-now.fl", "AutoSave.fl");
    std::shared_ptr<const History> history = desk.History();
    CHECK(history->source == History::Source::Database);
    CHECK_EQ(history->moments.size(), size_t(4));
    CHECK_EQ(desk.Files(), std::string("computer.db"));
    CHECK(IsClosed(desk.File()));
    CHECK_EQ(LoggedWith("data: memory: "), 1);
    CHECK_EQ(LoggedWith("data: memory: 4 saves are remembered in computer.db, 4 of them new; "), 1);
    CHECK(stand_ins::LoggedLine("data: history: 2 flights along 3 of 4 saves, 1 gone back on; 1 career; made of the save games in "));
    CHECK_EQ(LoggedWith(", those remembered among them"), 1);

    // It is worked out again without there being anything new.
    history = desk.History();
    CHECK_EQ(history->moments.size(), size_t(4));
    CHECK_EQ(LoggedWith("data: memory: "), 1);

    // The game saves, twice. The first of the two nobody has looked at when it is written over; the watch has seen it.
    desk.GameSaves("log-later.fl", "AutoSave.fl");
    CHECK(tv::data::RememberNewSaves(desk.saves));
    CHECK_EQ(LoggedWith("data: memory: AutoSave.fl of 2026-12-25 "), 1);
    CHECK_EQ(LoggedWith(" is remembered; 5 saves in all, "), 1);
    desk.GameSaves("log-last.fl", "AutoSave.fl");
    history = desk.History();
    CHECK_EQ(FirstDifference(ToldEvening(), Told(*history)), std::string());
    CHECK_EQ(history->flights.size(), size_t(3));
    CHECK(history->problems.empty());
    // Three of them were AutoSave.fl. Each tells of the ship and of what had been done by then.
    std::string autosaves;
    for (const History::Moment& moment : history->moments)
        if (moment.file == "AutoSave.fl")
            autosaves += moment.written + ": " + moment.shipName + ", " + std::to_string(moment.kills) + " and " + std::to_string(moment.missionsDone) + "; ";
    CHECK_EQ(autosaves, std::string("2026-12-25 21:10: Test Fighter, 12 and 3; 2026-12-25 21:38: Test Fighter, 14 and 3; 2026-12-25 22:15: Test Fighter, 15 and 4; "));

    // All the files gone, and the game started again.
    desk.DeleteSaves();
    desk.StartAgain();
    history = desk.History();
    CHECK(history->source == History::Source::Database);
    CHECK_EQ(FirstDifference(ToldEvening(), Told(*history)), std::string());
}

TEST(memory_each_save_is_there_once)
{
    const Desk desk("once");
    desk.Evening();
    desk.GameSaves("log-2.fl", "Copy of it.fl");        // the player copied a file
    desk.GameSaves("log-now.fl", "AutoSave.fl", 4000);  // and put an older autosave back
    desk.GameSaves("new-game.fl", "Restart.fl");        // which is not a save of theirs
    CHECK(!tv::data::RememberNewSaves(desk.saves));
    CHECK_EQ(FirstDifference(ToldEvening(), Told(*desk.History())), std::string());
    desk.StartAgain();
    CHECK_EQ(FirstDifference(ToldEvening(), Told(*desk.History())), std::string());
}

TEST(memory_two_careers_are_told_apart_there_too)
{
    const Desk desk("careers");
    for (const fs::directory_entry& entry : fs::directory_iterator(FixtureSaves() / "past"))
        desk.GameSaves(("past/" + entry.path().filename().string()).c_str(), entry.path().filename().string().c_str());
    const std::string told = Told(tv::data::MakeHistory(fl::Catalog(Mini()), fl::ReadSnapshots(desk.saves, nullptr)));
    CHECK_EQ(FirstDifference(told, Told(*desk.History())), std::string());
    desk.DeleteSaves();
    CHECK_EQ(FirstDifference(told, Told(*desk.History())), std::string());
    CHECK_EQ(tv::data::GetHistory()->careers, 2);
}

// The same history by the library's own functions, with all the saves in memory at once. The plugin goes
// from save to save instead, and what it hands those functions has been thinned out (memory.cpp).
std::string ToldAllAtOnce(const fl::Index& index, const std::vector<fl::Snapshot>& saves)
{
    const fl::Catalog catalog(index);
    History history = tv::data::MakeHistory(catalog, saves);  // for the moments, which are not in question here
    const fl::Lineage lineage = fl::TraceLineage(saves);
    history.flights.clear();
    history.offLine.clear();
    history.standing.clear();
    history.flightsOffLine = 0;
    history.ledger = fl::Ledger();
    if (lineage.current < 0)
        return Told(history);
    const fl::Lineage::Career& career = lineage.careers[static_cast<size_t>(lineage.current)];
    const std::vector<fl::Stretch> stretches = fl::StretchesOf(catalog, saves, career.line);
    history.flights = fl::FlightsOf(catalog, saves, stretches);
    history.ledger = fl::MakeLedger(catalog, saves, stretches);
    for (const fl::Lineage::Branch& branch : career.branches) {
        History::OffLine off;
        off.from = branch.from;
        off.moments = branch.snapshots;
        std::vector<int> line = branch.snapshots;
        line.insert(line.begin(), branch.from);
        std::vector<fl::Stretch> there = fl::StretchesOf(catalog, saves, line);
        there.front().events.clear();  // it says that a career begins there, and none does
        off.flights = fl::FlightsOf(catalog, saves, there);
        for (const fl::Flight& flight : off.flights)
            history.flightsOffLine += flight.state != fl::Flight::State::OnBase;
        history.offLine.push_back(std::move(off));
    }
    history.standing.assign(index.factions.factions.size(), std::vector<double>(career.line.size(), 0.0));
    for (size_t i = 0; i < career.line.size(); ++i)
        for (const fl::Pilot::Standing& one : saves[static_cast<size_t>(career.line[i])].pilot.standing) {
            const int faction = index.factions.Find(one.faction);
            if (faction >= 0)
                history.standing[static_cast<size_t>(faction)][i] = one.value;
        }
    return Told(history);
}

TEST(memory_goes_from_save_to_save_and_says_what_the_library_says)
{
    for (const unsigned seed : {1u, 2u, 3u}) {
        CareerPlan plan;
        plan.saves = 250;
        plan.seed = seed;
        plan.goesBackEvery = 15;
        std::vector<fl::Snapshot> saves = MakeUpCareer(Mini(), plan);
        if (seed == 3)  // a career of before the map was kept, and one without any
            for (size_t i = 0; i < saves.size(); i += 1 + i % 3)
                saves[i].map.clear();
        if (seed == 2)  // maps with nothing on them that anybody asks for
            for (size_t i = 0; i < saves.size(); i += 5)
                saves[i].map.resize(std::min<size_t>(saves[i].map.size(), 1));
        CHECK_EQ(FirstDifference(ToldAllAtOnce(Mini(), saves), Told(tv::data::MakeHistory(fl::Catalog(Mini()), saves))), std::string());
    }
    const std::vector<fl::Snapshot> past = fl::ReadSnapshots(FixtureSaves() / "past", nullptr);
    CHECK_EQ(FirstDifference(ToldAllAtOnce(Mini(), past), Told(tv::data::MakeHistory(fl::Catalog(Mini()), past))), std::string());
}

TEST(memory_makes_the_same_history_of_years_of_flying)
{
    CareerPlan plan;
    plan.saves = 500;
    plan.goesBackEvery = 15;
    plan.newGameEvery = 60;
    const std::vector<fl::Snapshot> saves = MakeUpCareer(Mini(), plan);
    const History whole = tv::data::MakeHistory(fl::Catalog(Mini()), saves);
    CHECK(whole.flights.size() > 100 && whole.offLine.size() > 5 && whole.ledger.runs.size() > 1);
    CHECK_EQ(whole.careers, 2);

    const Desk desk("years");
    {
        tv::data::Remembered memory(desk.File());
        CHECK(memory.Open().ok());
        std::vector<tv::data::Remembered::Arrival> arrivals;
        for (const fl::Snapshot& save : saves)
            arrivals.push_back({save, 1, 1});
        int added = 0;
        CHECK(memory.Add(std::move(arrivals), &added).ok() && added == 500);
    }
    CHECK_EQ(FirstDifference(Told(whole), Told(*desk.History())), std::string());
}

TEST(memory_watch_waits_for_a_save_to_be_finished)
{
    const Desk desk("watch");
    CHECK(!tv::data::RememberNewSaves(desk.saves));  // nothing there
    CHECK_EQ(desk.Files(), std::string());           // and nothing made for it
    CHECK(!tv::data::RememberNewSaves(desk.saves / "no such folder"));
    CHECK(!tv::data::RememberNewSaves(fs::path()));

    desk.GameSaves("log-1.fl", "AutoSave.fl", 200);  // younger than a second
    CHECK(!tv::data::RememberNewSaves(desk.saves));
    CHECK_EQ(desk.Files(), std::string());
    desk.GameSaves("log-1.fl", "AutoSave.fl", 1100);
    CHECK(tv::data::RememberNewSaves(desk.saves));
    CHECK_EQ(desk.Files(), std::string("computer.db"));
    CHECK(IsClosed(desk.File()));
    CHECK(!tv::data::RememberNewSaves(desk.saves));

    // Half of it is there, and the game takes its time with the rest.
    const std::string whole = Bytes(FixtureSaves() / "log-2.fl");
    std::ofstream(desk.saves / "Save1a02.fl", std::ios::binary) << whole.substr(0, whole.size() / 2);
    std::error_code ec;
    fs::last_write_time(desk.saves / "Save1a02.fl", fs::file_time_type::clock::now() - std::chrono::seconds(3), ec);
    CHECK(!tv::data::RememberNewSaves(desk.saves));
    CHECK(!tv::data::RememberNewSaves(desk.saves));
    // The game has it for itself for a moment.
    desk.GameSaves("log-2.fl", "Save1a02.fl", 2000);
    const HANDLE game = CreateFileW((desk.saves / "Save1a02.fl").c_str(), GENERIC_WRITE, 0, nullptr, OPEN_EXISTING, 0, nullptr);
    CHECK(game != INVALID_HANDLE_VALUE);
    CHECK(!tv::data::RememberNewSaves(desk.saves));
    CloseHandle(game);
    CHECK(tv::data::RememberNewSaves(desk.saves));
    CHECK_EQ(LoggedWith(" is remembered; 2 saves in all, "), 1);

    // A file that is no save, and an old one that is cut short: they are given up, and said once.
    desk.GameSaves("not-a-save.fl", "Save1a03.fl", 120000);
    stand_ins::Logged().clear();
    for (int i = 0; i < 3; ++i)
        CHECK(!tv::data::RememberNewSaves(desk.saves));
    CHECK_EQ(LoggedWith("data: memory: "), 1);
    CHECK_EQ(LoggedWith("it is not remembered"), 1);
    const std::shared_ptr<const History> history = desk.History();
    CHECK_EQ(history->moments.size(), size_t(2));
    CHECK_EQ(history->problems.size(), size_t(1));  // the history goes on telling of it
}

namespace {

struct Overwriting {
    fs::path file;
    std::string bytes;
    size_t half = 0;
    double wait = 0.0;  // ms before it begins
};
// The game writes its save over the old one, in two goes.
DWORD WINAPI Overwrite(void* data)
{
    const Overwriting& work = *static_cast<const Overwriting*>(data);
    const auto started = std::chrono::steady_clock::now();
    while (Since(started) < work.wait) {
    }
    std::ofstream out(work.file, std::ios::binary);
    out.write(work.bytes.data(), static_cast<std::streamsize>(work.half));
    out.flush();
    Sleep(2);
    out.write(work.bytes.data() + work.half, static_cast<std::streamsize>(work.bytes.size() - work.half));
    return 0;
}

}  // namespace

// The game begins to write over a save while it is being read. All but its last line reads as a save with a
// locked gate less: the one place where the reader cannot see that something is missing.
TEST(memory_never_keeps_half_a_save)
{
    const Desk desk("half");
    fl::Snapshot whole;
    CHECK(fl::LoadSnapshot(FixtureSaves() / "log-last.fl", &whole, nullptr));
    Overwriting work;
    work.file = desk.saves / "AutoSave.fl";
    work.bytes = Bytes(FixtureSaves() / "log-last.fl");
    // All but the last line. Cut off anywhere before that section, the reader sees that it is not all there.
    work.half = work.bytes.rfind("locked_gate = ");
    CHECK(work.half != std::string::npos);
    if (work.half == std::string::npos)
        return;
    std::ofstream(desk.saves / "half.fl", std::ios::binary) << work.bytes.substr(0, work.half);
    fl::Snapshot half;
    CHECK(fl::LoadSnapshot(desk.saves / "half.fl", &half, nullptr) && half.content != whole.content);  // else this test shows nothing
    std::error_code ec;
    fs::remove(desk.saves / "half.fl", ec);

    // It begins a little later each time, so that some time or other it is just while the plugin reads.
    double look = 1.0;
    for (int round = 0; round < 300; ++round) {
        desk.GameSaves(round % 2 == 0 ? "log-1.fl" : "log-3.fl", "AutoSave.fl", 5000 + round);
        work.wait = look * (round % 100) / 100.0;
        const HANDLE game = CreateThread(nullptr, 0, &Overwrite, &work, 0, nullptr);
        CHECK(game != nullptr);
        if (game == nullptr)
            return;
        const auto started = std::chrono::steady_clock::now();
        tv::data::RememberNewSaves(desk.saves);
        look = std::min(Since(started), 10.0);
        WaitForSingleObject(game, INFINITE);
        CloseHandle(game);
    }
    tv::data::Remembered memory(desk.File());
    CHECK(memory.Open().ok());
    for (const fl::Snapshot& save : memory.List())
        CHECK(save.content != half.content);
}

// A save that was written this moment, when the history is worked out: waited for, not left out.
TEST(memory_history_waits_a_moment_for_a_fresh_save)
{
    const Desk desk("fresh");
    desk.GameSaves("log-1.fl", "Save1a01.fl");
    desk.GameSaves("log-2.fl", "AutoSave.fl", 400);
    const auto started = std::chrono::steady_clock::now();
    CHECK_EQ(desk.History()->moments.size(), size_t(2));
    CHECK(Since(started) > 300.0 && Since(started) < 3000.0);
}

// The line above the tabs says when the newest save was made: with its day, unless that is today.
TEST(memory_the_time_of_a_save_has_its_day_unless_that_is_today)
{
    const auto at = [](int year, int month, int day, int hour, int minute) {
        SYSTEMTIME time = {};
        time.wYear = static_cast<WORD>(year), time.wMonth = static_cast<WORD>(month), time.wDay = static_cast<WORD>(day);
        time.wHour = static_cast<WORD>(hour), time.wMinute = static_cast<WORD>(minute);
        return time;
    };
    const SYSTEMTIME now = at(2026, 12, 27, 0, 10);
    CHECK_EQ(tv::data::SavedAtText(at(2026, 12, 27, 0, 4), now), std::string("00:04"));
    CHECK_EQ(tv::data::SavedAtText(at(2026, 12, 27, 20, 4), now), std::string("20:04"));  // later than now: a clock that was set
    CHECK_EQ(tv::data::SavedAtText(at(2026, 12, 26, 23, 50), now), std::string("26 Dec 23:50"));
    CHECK_EQ(tv::data::SavedAtText(at(2026, 12, 2, 9, 5), now), std::string("2 Dec 09:05"));
    CHECK_EQ(tv::data::SavedAtText(at(2026, 11, 27, 20, 4), now), std::string("27 Nov 20:04"));  // the same day of another month
    CHECK_EQ(tv::data::SavedAtText(at(2025, 12, 27, 20, 4), now), std::string("27 Dec 20:04"));  // and of another year
    std::string months;
    for (int month = 1; month <= 12; ++month)
        months += tv::data::SavedAtText(at(2025, month, 1, 0, 0), now) + ";";
    CHECK_EQ(months, std::string("1 Jan 00:00;1 Feb 00:00;1 Mar 00:00;1 Apr 00:00;1 May 00:00;1 Jun 00:00;1 Jul 00:00;1 Aug 00:00;1 Sep 00:00;1 Oct 00:00;1 Nov 00:00;1 Dec 00:00;"));
    CHECK_EQ(tv::data::SavedAtText(at(2025, 0, 1, 0, 0), now), std::string("?"));  // no month at all
}

// A broken file that somebody holds cannot be moved out of the way. The log says so, and once. (c3y-fable M5.)
TEST(memory_a_file_that_cannot_be_set_aside_is_told_of_once)
{
    const Desk desk("held-and-broken");
    desk.Evening();
    const std::string broken = "this is no database, and never was one";
    std::ofstream(desk.File(), std::ios::binary | std::ios::trunc) << broken;
    desk.StartAgain();
    stand_ins::Logged().clear();
    const HANDLE holder = CreateFileW(desk.File().c_str(), GENERIC_READ, FILE_SHARE_READ | FILE_SHARE_WRITE, nullptr, OPEN_EXISTING, 0, nullptr);
    CHECK(holder != INVALID_HANDLE_VALUE);
    CHECK(desk.History()->source == History::Source::Saves);
    CloseHandle(holder);
    int lines = 0;
    for (const std::string& line : stand_ins::Logged()) {
        const size_t first = line.find("stays where it is");
        if (first == std::string::npos)
            continue;
        ++lines;
        std::printf("    %s\n", line.c_str());
        CHECK_EQ(line.find("stays where it is", first + 1), std::string::npos);
    }
    CHECK_EQ(lines, 1);
    CHECK_EQ(Bytes(desk.File()), broken);
    CHECK(desk.History()->source == History::Source::Database);  // nobody holds it any more: it is moved, and a new one begun
}

TEST(memory_can_be_switched_off)
{
    const Desk desk("off");
    desk.Evening();
    const std::string before = Bytes(desk.File());
    tv::data::RememberIn(fs::path());
    CHECK(!tv::data::RememberNewSaves(desk.saves));
    const std::shared_ptr<const History> history = desk.History();
    CHECK(history->source == History::Source::Saves);
    CHECK_EQ(history->moments.size(), size_t(4));  // what is in the folder, and no more
    CHECK_EQ(LoggedWith(", those remembered among them"), 0);
    CHECK_EQ(history->withoutMemory, std::string());  // the player's own choice is no trouble to tell of
    CHECK(!before.empty() && Bytes(desk.File()) == before);
    tv::data::RememberIn(desk.plugin);  // and on again
    CHECK_EQ(FirstDifference(ToldEvening(), Told(*desk.History())), std::string());
}

// ------------------------------------------------------------------------------------------------
// What may go wrong: the tabs go on from the folder alone, and the log says why, once
// ------------------------------------------------------------------------------------------------

namespace {

// The folder alone, with the reason said in one line of the log however often it is tried.
void CheckGoesOnWithout(const Desk& desk, const char* reason, int line)
{
    testing::g_checks += 3;
    for (int i = 0; i < 3; ++i) {
        const std::shared_ptr<const History> history = desk.History();
        if (history->source != History::Source::Saves || history->moments.size() != 4 || history->flights.size() != 2)
            testing::Fail(__FILE__, line, "the history is not that of the folder");
        tv::data::RememberNewSaves(desk.saves);
    }
    if (LoggedWith("data: memory: ") != 1 || LoggedWith(reason) != 1 || LoggedWith("; the history is made of the save folder alone") != 1) {
        std::string lines;
        for (const std::string& one : stand_ins::Logged())
            lines += "\n      " + one;
        testing::Fail(__FILE__, line, std::string("the log does not say once: ") + reason + lines);
    }
}
#define CHECK_GOES_ON_WITHOUT(desk, reason) CheckGoesOnWithout((desk), (reason), __LINE__)

}  // namespace

TEST(memory_folder_that_cannot_be_written)
{
    Desk desk("no-folder");
    desk.Evening();
    stand_ins::Logged().clear();
    tv::data::RememberIn(desk.saves / "AutoSave.fl");  // a file stands where the folder should be
    CHECK_GOES_ON_WITHOUT(desk, "data: memory: cannot open ");

    // The file itself is there, and may only be read.
    stand_ins::Logged().clear();
    SetFileAttributesW(desk.File().c_str(), FILE_ATTRIBUTE_READONLY);
    const std::string before = Bytes(desk.File());
    desk.StartAgain();
    CHECK_GOES_ON_WITHOUT(desk, "it may be read but not written");
    CHECK(Bytes(desk.File()) == before);
    SetFileAttributesW(desk.File().c_str(), FILE_ATTRIBUTE_NORMAL);

    // As soon as it can be used again, it is.
    CHECK_EQ(FirstDifference(ToldEvening(), Told(*desk.History())), std::string());
    CHECK_EQ(LoggedWith("data: memory: computer.db can be used again"), 1);
}

TEST(memory_damaged_file_is_set_aside_and_begun_anew)
{
    const Desk desk("damaged");
    desk.Evening();
    std::string bytes = Bytes(desk.File());
    CHECK(bytes.size() > 8192);
    for (size_t i = 4096; i < bytes.size(); i += 7)
        bytes[i] = static_cast<char>(i * 31);
    std::ofstream(desk.File(), std::ios::binary) << bytes;
    desk.StartAgain();
    stand_ins::Logged().clear();
    const std::shared_ptr<const History> history = desk.History();
    CHECK(history->source == History::Source::Database);  // a new one, filled from the folder
    CHECK_EQ(history->moments.size(), size_t(4));
    CHECK_EQ(LoggedWith("it is damaged"), 1);
    CHECK_EQ(LoggedWith(", and a new one was started"), 1);
    CHECK(desk.Files().find("computer.db computer.db.damaged-") == 0);
    for (const fs::directory_entry& entry : fs::directory_iterator(desk.plugin))
        CHECK(entry.path() == desk.File() || Bytes(entry.path()) == bytes);  // what there was is kept
    desk.History();
    CHECK_EQ(LoggedWith("it is damaged"), 1);
}

// A file that SQLite has nothing against and the plugin cannot use: it lets nothing be added. (Tables from before there was a
// column are the same: c1_a_memory_written_before_the_folder_column_can_be_used_or_is_set_aside.)
TEST(memory_that_cannot_be_used_is_set_aside_once)
{
    const Desk desk("misfit");
    desk.Evening();
    CHECK_EQ(desk.History()->moments.size(), size_t(6));
    const auto spoil = [&desk] {
        sqlite3* handle = nullptr;
        CHECK_EQ(sqlite3_open(desk.File().string().c_str(), &handle), SQLITE_OK);
        CHECK_EQ(sqlite3_exec(handle, "CREATE TRIGGER no BEFORE INSERT ON save BEGIN SELECT RAISE(ABORT, 'nothing more'); END", nullptr, nullptr, nullptr), SQLITE_OK);
        CHECK_EQ(sqlite3_close(handle), SQLITE_OK);
    };
    spoil();
    desk.StartAgain();
    stand_ins::Logged().clear();
    CHECK_EQ(desk.History()->moments.size(), size_t(6));  // nothing is new, so nothing has to be added
    CHECK_EQ(desk.Files(), std::string("computer.db"));
    desk.GameSaves("log-1.fl", "Save1a07.fl");
    desk.GameSaves("past/a3-ambush.fl", "Save1a08.fl");
    CHECK(tv::data::RememberNewSaves(desk.saves));
    CHECK_EQ(LoggedWith("that file is now computer.db.damaged-"), 1);
    CHECK(LoggedWith("nothing more") > 0);  // and why
    CHECK_EQ(LoggedWith("the history is made of the save folder alone"), 0);
    CHECK(desk.Files().find("computer.db computer.db.damaged-") == 0);
    std::shared_ptr<const History> history = desk.History();
    CHECK(history->source == History::Source::Database);
    CHECK_EQ(history->moments.size(), size_t(5));  // all that is in the folder; the rest is in the file that was moved

    // Should that go on it is not done again and again: the files would fill the folder.
    spoil();
    desk.GameSaves("past/a4-beta.fl", "Save1a09.fl");
    tv::data::RememberNewSaves(desk.saves);
    history = desk.History();
    CHECK(history->source == History::Source::Saves);
    CHECK_EQ(history->moments.size(), size_t(7));  // every file in the folder, the one that is there twice as well
    CHECK_EQ(LoggedWith("that file is now computer.db.damaged-"), 1);
    CHECK(LoggedWith("the history is made of the save folder alone") > 0);  // it says so
    // At the next start there may be another try. Not while somebody has the file open, a second copy of the game or a tool: it says so
    // once, and goes on without.
    desk.StartAgain();
    stand_ins::Logged().clear();
    {
        const HANDLE held = CreateFileW(desk.File().c_str(), GENERIC_READ, FILE_SHARE_READ | FILE_SHARE_WRITE, nullptr, OPEN_EXISTING, 0, nullptr);
        CHECK(held != INVALID_HANDLE_VALUE);
        for (int i = 0; i < 3; ++i)
            CHECK(desk.History()->source == History::Source::Saves);
        CHECK_EQ(LoggedWith("it stays where it is"), 1);
        CloseHandle(held);
    }
    CHECK_EQ(LoggedWith("that file is now computer.db.damaged-"), 0);
    CHECK(desk.History()->source == History::Source::Database);
    CHECK_EQ(LoggedWith("that file is now computer.db.damaged-"), 1);
    CHECK_EQ(LoggedWith("computer.db can be used again"), 1);
}

TEST(memory_damaged_while_the_game_runs)
{
    const Desk desk("damaged-later");
    desk.Evening();
    CHECK_EQ(desk.History()->moments.size(), size_t(6));
    std::string bytes = Bytes(desk.File());
    for (size_t i = 4096; i < bytes.size(); ++i)
        bytes[i] = 'x';
    std::ofstream(desk.File(), std::ios::binary) << bytes;
    stand_ins::Logged().clear();
    const std::shared_ptr<const History> history = desk.History();
    CHECK(history->source == History::Source::Database);
    CHECK_EQ(history->moments.size(), size_t(4));
    CHECK_EQ(LoggedWith("it is damaged"), 1);
    CHECK(desk.Files().find("computer.db computer.db.damaged-") == 0);
}

TEST(memory_from_a_newer_version_is_left_as_it_is)
{
    const Desk desk("newer");
    desk.Evening();
    sqlite3* db = nullptr;
    CHECK(sqlite3_open(desk.File().string().c_str(), &db) == SQLITE_OK);
    CHECK(sqlite3_exec(db, "PRAGMA user_version = 7", nullptr, nullptr, nullptr) == SQLITE_OK);
    CHECK(sqlite3_close(db) == SQLITE_OK);
    const std::string before = Bytes(desk.File());
    desk.StartAgain();
    stand_ins::Logged().clear();
    CHECK_GOES_ON_WITHOUT(desk, "it was made by a newer version and is left as it is");
    CHECK_EQ(desk.History()->withoutMemory, std::string("The ship's memory (computer.db) was made by a newer version of TradeView. This version leaves it alone and remembers nothing."));
    CHECK(Bytes(desk.File()) == before);
    CHECK_EQ(desk.Files(), std::string("computer.db"));
}

TEST(memory_that_somebody_else_holds_is_waited_for_and_then_gone_without)
{
    const Desk desk("locked");
    desk.Evening();
    desk.StartAgain();
    stand_ins::Logged().clear();
    const HANDLE holder = CreateFileW(desk.File().c_str(), GENERIC_READ, 0, nullptr, OPEN_EXISTING, 0, nullptr);
    CHECK(holder != INVALID_HANDLE_VALUE);
    CHECK_GOES_ON_WITHOUT(desk, "another program is using it");
    CHECK_EQ(desk.History()->withoutMemory, std::string("The ship's memory (computer.db) cannot be used just now. It is tried again from time to time; the log file says why."));
    CloseHandle(holder);
    CHECK_EQ(desk.History()->withoutMemory, std::string());
    CHECK_EQ(FirstDifference(ToldEvening(), Told(*desk.History())), std::string());
    CHECK_EQ(LoggedWith("data: memory: computer.db can be used again"), 1);
}

// A part of the file that cannot be read just now, whichever it is and whenever that happens: it stays where it is, nothing is remembered
// wrongly in between, and as soon as it can be read all is there.
TEST(memory_a_part_that_cannot_be_read_just_now_leaves_the_file_where_it_is)
{
    const Desk desk("bad-read");
    desk.Evening();
    CHECK_EQ(FirstDifference(ToldEvening(), Told(*desk.History())), std::string());
    const BadRead layer;
    int failures = 0, without = 0;
    for (const bool firstLook : {true, false})
        for (const bool watching : {false, true})
            for (int good = 0;; ++good) {
                desk.GameSaves("log-last.fl", "AutoSave.fl");
                if (firstLook)
                    desk.StartAgain();
                else
                    CHECK(desk.History()->source == History::Source::Database);
                stand_ins::Logged().clear();
                BadRead::failed = 0;
                BadRead::left = good;
                if (watching)
                    tv::data::RememberNewSaves(desk.saves);
                else
                    without += desk.History()->source != History::Source::Database;
                BadRead::left = -1;
                const bool failed = BadRead::failed != 0;
                ++testing::g_checks;
                if (desk.Files() != "computer.db" || LoggedWith("a new one") + LoggedWith("left out") + LoggedWith("anew") != 0)
                    testing::Fail(__FILE__, __LINE__, "read " + std::to_string(good) + " fails: there is " + desk.Files() + "; " + (stand_ins::Logged().empty() ? "" : stand_ins::Logged()[0]));
                CHECK_EQ(FirstDifference(ToldEvening(), Told(*desk.History())), std::string());
                failures += failed;
                if (!failed)
                    break;
            }
    CHECK(failures >= 16 && without > 8);  // four or five reads each time
    std::printf("    %d reads failed; %d histories were made without the memory meanwhile\n", failures, without);
}

// What the plugin itself asks for wrongly is no fault of the file's. (Here every connection gets a table or a rule of its own beside the
// file, so that the plugin's statements fail as they would if they were wrong.)
int WithRefusal(sqlite3* db, const char**, const sqlite3_api_routines*)
{
    sqlite3_exec(db, "CREATE TEMP TRIGGER refuse BEFORE INSERT ON main.save BEGIN SELECT RAISE(ABORT, 'a mistake of the plugin'); END", nullptr, nullptr, nullptr);
    return SQLITE_OK;
}
int WithOtherTable(sqlite3* db, const char**, const sqlite3_api_routines*)
{
    sqlite3_exec(db, "CREATE TEMP VIEW save AS SELECT 1 AS id", nullptr, nullptr, nullptr);
    return SQLITE_OK;
}
TEST(memory_a_mistake_in_the_plugins_own_statements_leaves_the_file_where_it_is)
{
    using Entry = int (*)(sqlite3*, const char**, const sqlite3_api_routines*);
    for (const Entry mistake : {&WithRefusal, &WithOtherTable}) {
        const Desk desk(mistake == &WithRefusal ? "mistake-in-writing" : "mistake-in-reading");
        desk.Evening();
        CHECK_EQ(desk.History()->moments.size(), size_t(6));
        const std::string before = Bytes(desk.File());
        sqlite3_auto_extension(reinterpret_cast<void (*)(void)>(mistake));
        for (const bool again : {false, true}) {  // in this session, and at the next start
            if (again)
                desk.StartAgain();
            stand_ins::Logged().clear();
            desk.GameSaves("log-epsilon.fl", "AutoSave.fl");
            CHECK_GOES_ON_WITHOUT(desk, "stays where it is");
            CHECK_EQ(desk.Files(), std::string("computer.db"));
            CHECK(Bytes(desk.File()) == before);
        }
        sqlite3_cancel_auto_extension(reinterpret_cast<void (*)(void)>(mistake));
        CHECK_EQ(desk.History()->moments.size(), size_t(7));  // with the mistake mended all is there, and the new one too
        CHECK_EQ(LoggedWith("data: memory: computer.db can be used again"), 1);
    }
}

TEST(memory_full_disk_keeps_what_there_was)
{
    const Trouble trouble;
    const Desk desk("full");
    desk.Evening();
    CHECK_EQ(desk.History()->moments.size(), size_t(6));

    // The next save cannot be kept, whichever of its writes is the one that fails.
    for (int writes = 0; writes < 4; ++writes) {
        desk.GameSaves("log-epsilon.fl", "AutoSave.fl");
        stand_ins::Logged().clear();
        desk.StartAgain();
        Trouble::writesLeft = writes;
        CHECK_GOES_ON_WITHOUT(desk, "database or disk is full");
        Trouble::writesLeft = -1;
        desk.GameSaves("log-last.fl", "AutoSave.fl");
        CHECK_EQ(FirstDifference(ToldEvening(), Told(*desk.History())), std::string());  // nothing lost, nothing half there
    }
    desk.GameSaves("log-epsilon.fl", "AutoSave.fl");
    CHECK_EQ(desk.History()->moments.size(), size_t(7));  // there is room again

    // Not even room for a first one.
    const Desk other("full-at-first");
    other.GameSaves("log-1.fl", "Save1a01.fl");
    other.GameSaves("log-2.fl", "Save1a02.fl");
    other.GameSaves("log-3.fl", "Save1a03.fl");
    other.GameSaves("log-now.fl", "AutoSave.fl");
    Trouble::writesLeft = 0;
    CHECK_GOES_ON_WITHOUT(other, "database or disk is full");
    Trouble::writesLeft = -1;
    CHECK(other.History()->source == History::Source::Database);
}

TEST(memory_is_left_alone_after_a_fault_in_it)
{
    const Trouble trouble;
    const Desk desk("fault");
    desk.Evening();
    CHECK_EQ(desk.History()->moments.size(), size_t(6));
    Trouble::faults = true;
    CHECK(FaultsWhileWorkingOut(&Mini(), &desk.saves));  // the plugin's thread catches that (game_data.cpp)
    CHECK(!Trouble::faults);
    stand_ins::Logged().clear();
    CHECK_GOES_ON_WITHOUT(desk, "it is left alone until the game is started again");
    CHECK_EQ(desk.History()->withoutMemory, std::string("The ship's memory (computer.db) failed and is left alone until the game is started again; the log file says why."));
    desk.StartAgain();
    CHECK_EQ(FirstDifference(ToldEvening(), Told(*desk.History())), std::string());
}

namespace {

// The mini install's index in memory of its own that can be taken away: whoever looks into it then faults, as with
// any mistake in the code that makes the history. It stays allocated: the catalogue of the last history points into it.
struct Vanishing {
    fl::Index* index = nullptr;
    Vanishing()
    {
        index = new (VirtualAlloc(nullptr, sizeof(fl::Index), MEM_RESERVE | MEM_COMMIT, PAGE_READWRITE)) fl::Index();
        std::string error;
        CHECK(fl::BuildIndex(MiniExe(), index, &error));
    }
    void Set(DWORD access) const
    {
        DWORD before = 0;
        CHECK(VirtualProtect(index, sizeof(fl::Index), access, &before));
    }
};

bool FaultsWhileLettingGo()
{
    __try {
        tv::data::LetGoOfMemory();
    } __except (EXCEPTION_EXECUTE_HANDLER) {
        return true;
    }
    return false;
}

}  // namespace

// The fault was in the plugin's own code, with the memory open: the file is closed all the same, so that a
// backup or a second copy of the game can have it. (r1-opus O8.)
TEST(memory_is_let_go_of_after_a_fault)
{
    const Vanishing data;
    const Desk desk("let-go");
    desk.Evening();
    tv::data::WorkOutHistory(*data.index, desk.saves);
    CHECK_EQ(tv::data::GetHistory()->moments.size(), size_t(6));
    CHECK(!FaultsWhileLettingGo());  // there was no fault: nothing to do, and nothing done
    CHECK_EQ(LoggedWith("there was a fault"), 0);
    data.Set(PAGE_NOACCESS);
    CHECK(FaultsWhileWorkingOut(data.index, &desk.saves));
    data.Set(PAGE_READWRITE);
    CHECK(!IsClosed(desk.File()));
    stand_ins::Logged().clear();
    CHECK(!FaultsWhileLettingGo());
    CHECK(IsClosed(desk.File()));
    CHECK_EQ(LoggedWith("data: memory: there was a fault while computer.db was in use; it has been closed"), 1);
    CHECK(!FaultsWhileLettingGo());
    CHECK_EQ(LoggedWith("data: memory: "), 1);  // once
    {
        tv::data::Remembered other(desk.File());  // a second copy of the game
        CHECK(other.Open().ok());
        CHECK_EQ(other.List().size(), size_t(6));
        CHECK_EQ(other.LeftOut(), 0);
    }
    stand_ins::Logged().clear();
    CHECK_GOES_ON_WITHOUT(desk, "it is left alone until the game is started again");
    desk.StartAgain();
    CHECK_EQ(FirstDifference(ToldEvening(), Told(*desk.History())), std::string());

    // In the middle of a call into SQLite nobody knows what is half done there: it is left as it is, and that is said.
    const Trouble trouble;
    const Desk inside("let-go-inside");
    inside.Evening();
    Trouble::faults = true;
    CHECK(FaultsWhileWorkingOut(&Mini(), &inside.saves));
    CHECK(!Trouble::faults);
    stand_ins::Logged().clear();
    CHECK(!FaultsWhileLettingGo());
    CHECK_EQ(LoggedWith("data: memory: there was a fault inside SQLite; computer.db stays open until the game ends"), 1);
}

// A remembered save that cannot be read back costs itself, and the page is told of it. (r1-fable M2 and M3.)
TEST(memory_says_what_it_leaves_out)
{
    const Desk desk("left-out");
    desk.Evening();
    CHECK(desk.History()->problems.empty());
    desk.DeleteSaves();
    const auto change = [&desk](const std::string& stored, int save) {
        sqlite3* db = nullptr;
        CHECK(sqlite3_open(desk.File().string().c_str(), &db) == SQLITE_OK);
        sqlite3_stmt* statement = nullptr;
        CHECK(sqlite3_prepare_v2(db, "UPDATE save_bytes SET bytes = ? WHERE save = ?", -1, &statement, nullptr) == SQLITE_OK);
        sqlite3_bind_blob(statement, 1, stored.data(), static_cast<int>(stored.size()), SQLITE_TRANSIENT);
        sqlite3_bind_int(statement, 2, save);
        CHECK(sqlite3_step(statement) == SQLITE_DONE);
        sqlite3_finalize(statement);
        CHECK(sqlite3_exec(db, ("UPDATE save SET base = NULL WHERE id = " + std::to_string(save)).c_str(), nullptr, nullptr, nullptr) == SQLITE_OK);
        CHECK(sqlite3_close(db) == SQLITE_OK);
    };
    // Its bytes are what was written, going by their sum, and are no save: as if a later version had packed it.
    const std::string bytes(40, '\x09');
    const uint32_t sum = tv::data::Checksum(bytes);
    change(std::string(reinterpret_cast<const char*>(&sum), sizeof(sum)) + tv::data::Difference(std::string_view(), bytes), 6);
    for (int start = 0; start < 2; ++start) {
        desk.StartAgain();
        stand_ins::Logged().clear();
        for (int look = 0; look < 2; ++look) {
            const std::shared_ptr<const History> history = desk.History();
            CHECK(history->source == History::Source::Database);
            CHECK_EQ(history->moments.size(), size_t(5));
            CHECK_EQ(history->leftOut, 1);
            CHECK_EQ(history->problems.size(), size_t(1));
            CHECK_EQ(history->problems.empty() ? std::string() : history->problems[0],
                     std::string("1 remembered save (computer.db) cannot be read back and is left out."));
        }
        CHECK_EQ(LoggedWith("computer.db: 1 of the remembered saves cannot be read back and are left out"), 1);
        CHECK_EQ(LoggedWith("could not be read; the first"), 0);  // that is for files
        CHECK_EQ(LoggedWith("the history is made of the save folder alone"), 0);
    }
    // One damaged besides, and a file in the folder that is no save.
    change("nothing of the sort", 1);
    desk.GameSaves("not-a-save.fl", "Save1a07.fl");
    desk.StartAgain();
    const std::shared_ptr<const History> history = desk.History();
    CHECK(history->leftOut >= 2 && history->moments.size() == static_cast<size_t>(6 - history->leftOut));
    CHECK_EQ(history->problems.size(), size_t(2));
    CHECK_EQ(LoggedWith("data: history: 1 save game could not be read; the first: "), 1);
}

// The watch goes by the time since its last look, not by how long the thread has been left alone: with the window open it
// is woken every second. (r1-opus O7; the loop itself is in game_data.cpp, and the overlay's runs with -Remember go through it.)
TEST(memory_watch_is_due_by_the_time_since_the_last_look)
{
    using tv::data::UntilNextLook;
    CHECK_EQ(UntilNextLook(1000, 1000, 2000), 2000u);
    CHECK_EQ(UntilNextLook(1000, 2999, 2000), 1u);
    CHECK_EQ(UntilNextLook(1000, 3000, 2000), 0u);
    CHECK_EQ(UntilNextLook(1000, 5000000000ull, 2000), 0u);
    int looks = 0;
    uint64_t last = 0;
    for (uint64_t now = 0; now <= 60000; now += 700)  // woken every 0.7 s for a minute
        if (UntilNextLook(last, now, 2000) == 0) {
            ++looks;
            last = now;
        }
    CHECK(looks >= 28);
}

// Deleting the file is how the player starts over: what is in the folder is remembered anew.
TEST(memory_starts_over_when_the_file_is_deleted)
{
    const Desk desk("deleted");
    desk.Evening();
    CHECK_EQ(desk.History()->moments.size(), size_t(6));
    std::error_code ec;
    CHECK(fs::remove(desk.File(), ec));  // even while the game runs: nobody has it open
    std::shared_ptr<const History> history = desk.History();
    CHECK(history->source == History::Source::Database);
    CHECK_EQ(history->moments.size(), size_t(4));
    desk.StartAgain();
    CHECK_EQ(desk.History()->moments.size(), size_t(4));
}

// ------------------------------------------------------------------------------------------------
// Years of it: 5,000 saves
// ------------------------------------------------------------------------------------------------

namespace {

const wchar_t kPluginVariable[] = L"TV_MEMORY_CHILD_FOLDER";
constexpr int kHistories = 6;  // the memory is as full after this many as it gets

// What this process has of the computer's memory for itself alone.
double Megabytes()
{
    PROCESS_MEMORY_COUNTERS_EX counters = {};
    counters.cb = sizeof(counters);
    K32GetProcessMemoryInfo(GetCurrentProcess(), reinterpret_cast<PROCESS_MEMORY_COUNTERS*>(&counters), sizeof(counters));
    return static_cast<double>(counters.PrivateUsage) / (1024.0 * 1024.0);
}

// What of it is in use: all that somebody has asked for and not given back. The rest of what the process has is held by the
// heap, for whoever asks next.
double MegabytesInUse()
{
    double bytes = 0.0;
    const HANDLE heap = GetProcessHeap();  // which is the one new and delete go to
    PROCESS_HEAP_ENTRY entry = {};
    HeapLock(heap);
    while (HeapWalk(heap, &entry))
        if ((entry.wFlags & PROCESS_HEAP_ENTRY_BUSY) != 0)
            bytes += static_cast<double>(entry.cbData) + entry.cbOverhead;
    HeapUnlock(heap);
    return bytes / (1024.0 * 1024.0);
}

// The install the years are flown in: the real one where there is one.
const fl::Index* Anywhere()
{
    if (fulldata::Variable("FLHDE_DIR").empty())
        return &Mini();
    return fulldata::Install();
}

DWORD WINAPI WatchThePeak(void* data)
{
    double* const peak = static_cast<double*>(data);
    while (*peak >= 0.0) {
        *peak = std::max(*peak, Megabytes());
        Sleep(1);
    }
    return 0;
}

}  // namespace

// What a second copy of this program does for the test below, which has too much in memory itself to tell what
// the history takes. Run by itself it does nothing.
TEST(memory_second_copy_measures_what_the_history_takes)
{
    wchar_t folder[1024] = L"";
    if (GetEnvironmentVariableW(kPluginVariable, folder, 1024) == 0)
        return;
    const fl::Index* index = Anywhere();
    const fs::path saves = MiniInstall() / "scratch" / "memory" / "no such folder";
    tv::data::WorkOutHistory(*index, saves);  // so that all that is there anyway is there
    const double before = Megabytes(), inUse = MegabytesInUse();
    double peak = before;
    const HANDLE watcher = CreateThread(nullptr, 0, &WatchThePeak, &peak, 0, nullptr);
    tv::data::RememberIn(folder);
    std::string said;  // of each history: how long it took, what the process has then, what of that is in use, the most it had
    for (int i = 0; i < kHistories; ++i) {
        peak = Megabytes();
        const auto started = std::chrono::steady_clock::now();
        tv::data::WorkOutHistory(*index, saves);
        char text[100];
        std::snprintf(text, sizeof(text), "child: %.0f %.1f %.1f %.1f\n", Since(started), Megabytes() - before, MegabytesInUse() - inUse, peak - before);
        said += text;
    }
    peak = -1.0;
    if (watcher != nullptr) {
        WaitForSingleObject(watcher, 1000);
        CloseHandle(watcher);
    }
    for (const std::string& line : stand_ins::Logged())
        std::printf("    %s\n", line.c_str());
    std::printf("%s", said.c_str());
}

TEST(memory_of_5000_saves_keeps_to_its_budgets)
{
    const fl::Index* index = Anywhere();
    if (index == nullptr)
        return;
    const Desk desk("5000");
    CareerPlan plan;
    plan.saves = 5012;
    plan.goesBackEvery = 40;
    std::vector<tv::data::Remembered::Arrival> arrivals;
    std::vector<double> single;
    int kept = 0;
    double filling = 0.0;
    TellCareer(*index, plan, [&](const fl::Snapshot& save) {
        arrivals.push_back({save, 1, 1});
        ++kept;
        if (kept <= 5000 && kept % 250 != 0)
            return;  // so many at a time while it is being filled; the last ones one by one, as while playing
        const auto started = std::chrono::steady_clock::now();
        tv::data::Remembered memory(desk.File());
        memory.CheckAgain();
        CHECK(memory.Open().ok());
        int added = 0;
        const auto open = std::chrono::steady_clock::now();
        CHECK(memory.Add(std::move(arrivals), &added).ok());
        memory.Close();
        if (kept <= 5000)
            filling += Since(started);
        else
            single.push_back(Since(open));
        arrivals.clear();
    });
    std::error_code ec;
    const double size = static_cast<double>(fs::file_size(desk.File(), ec)) / (1024.0 * 1024.0);
    std::sort(single.begin(), single.end());

    // The history, in a process that has nothing else to do.
    wchar_t program[MAX_PATH] = L"";
    GetModuleFileNameW(nullptr, program, MAX_PATH);
    std::string said;
    SetEnvironmentVariableW(kPluginVariable, desk.plugin.c_str());
    if (FILE* pipe = _wpopen((L"\"\"" + std::wstring(program) + L"\" memory_second_copy_measures\"").c_str(), L"r")) {
        char line[1000];
        while (std::fgets(line, sizeof(line), pipe) != nullptr)
            said += line;
        _pclose(pipe);
    }
    SetEnvironmentVariableW(kPluginVariable, nullptr);
    // One new save by the way the plugin goes (after the history was measured: these saves are newer, and
    // the career they belong to would be the one it is made of): the folder is listed, the file read, the memory opened, and closed again.
    desk.History();
    std::vector<double> taken;
    fs::path real;
    const bool haveReal = !fulldata::Variable("FLHDE_SAVES").empty() && fulldata::Saves(&real);
    std::vector<fs::path> files;
    for (const fs::directory_entry& entry : fs::directory_iterator(haveReal ? real : FixtureSaves() / "past"))
        if (entry.path().extension() == L".fl" && entry.path().filename() != L"Restart.fl")
            files.push_back(entry.path());
    for (const fs::path& file : files) {
        fs::copy_file(file, desk.saves / "AutoSave.fl", fs::copy_options::overwrite_existing, ec);
        fs::last_write_time(desk.saves / "AutoSave.fl", fs::file_time_type::clock::now() - std::chrono::seconds(2 + taken.size()), ec);
        const auto started = std::chrono::steady_clock::now();
        CHECK(tv::data::RememberNewSaves(desk.saves));
        taken.push_back(Since(started));
    }
    std::sort(taken.begin(), taken.end());

    struct Measured {
        double took = 0, has = 0, inUse = 0, peak = 0;
    };
    std::vector<Measured> histories;
    for (size_t at = said.find("child: "); at != std::string::npos; at = said.find("child: ", at + 1)) {
        Measured one;
        CHECK_EQ(std::sscanf(said.c_str() + at, "child: %lf %lf %lf %lf", &one.took, &one.has, &one.inUse, &one.peak), 4);
        histories.push_back(one);
    }
    CHECK_EQ(histories.size(), static_cast<size_t>(kHistories));
    if (histories.size() != static_cast<size_t>(kHistories))
        return;
    CHECK(said.find(" of 5012 saves, ") != std::string::npos && said.find("; 1 career; ") != std::string::npos);  // all of them one career
    std::printf("%s", said.substr(0, said.find("child: ")).c_str());
    std::printf("    the file: %.1f MB; filled in %.0f ms\n", size, filling);
    std::printf("    one more save: %.0f ms in the middle, %.0f at the most; by way of the folder %.0f and %.0f\n", single[single.size() / 2], single.back(),
                taken[taken.size() / 2], taken.back());
    double most = 0, mostInUse = 0, leastInUse = histories[0].inUse, peak = 0;
    std::printf("    the history, one after the other: ms / MB the process has for it / MB of that in use / MB at the most meanwhile\n");
    for (const Measured& one : histories) {
        std::printf("      %5.0f  %5.1f  %5.1f  %5.1f\n", one.took, one.has, one.inUse, one.peak);
        most = std::max(most, one.has);
        mostInUse = std::max(mostInUse, one.inUse);
        leastInUse = std::min(leastInUse, one.inUse);
        peak = std::max(peak, one.peak);
        CHECK(one.took < 3 * 2000.0);  // by the clock three times the budget: this computer may have other things to do
    }
    CHECK(size < 25.0);
    // What the history takes, however often it was made: nothing of one that was replaced is kept.
    CHECK(mostInUse < 40.0);
    CHECK(mostInUse - leastInUse < 1.0);
    // What the process has for it. The new one is made while the old one is still there to be drawn from, so once it is
    // there it lies scattered over the place of two, and the heap gives back only what is free in one piece. That grows
    // over the first few and not beyond: it is less than two of them take.
    CHECK(histories[0].has < 40.0);
    CHECK(most < 2 * 40.0);
    CHECK(peak < 3 * 40.0);
    CHECK(taken[taken.size() / 2] < 3 * 100.0);
}

TEST(full_memory_of_the_real_saves)
{
    tv::data::RememberIn(fs::path());
    std::filesystem::path folder;
    const fl::Index* index = fulldata::Install();
    if (index == nullptr || !fulldata::Saves(&folder))
        return;
    const auto started = std::chrono::steady_clock::now();
    tv::data::WorkOutHistory(*index, folder);
    const double took = std::chrono::duration<double, std::milli>(std::chrono::steady_clock::now() - started).count();
    const std::shared_ptr<const History> history = tv::data::GetHistory();
    CHECK(!history->line.empty());
    CHECK_EQ(history->line.back(), static_cast<int>(history->moments.size()) - 1);
    CHECK(!history->flights.empty());
    CHECK_EQ(history->standing.size(), index->factions.factions.size());
    for (const std::vector<double>& one : history->standing)
        CHECK_EQ(one.size(), history->line.size());
    size_t placed = history->line.size();
    for (const History::OffLine& off : history->offLine) {
        placed += off.moments.size();
        CHECK(off.from >= 0 && !off.flights.empty());
        CHECK(!history->moments[static_cast<size_t>(off.moments[0])].onLine);
    }
    for (const History::Moment& moment : history->moments) {
        placed += moment.career != history->career;
        CHECK(!moment.title.empty() && !moment.written.empty());  // the game's own title where the player typed none
    }
    CHECK_EQ(placed, history->moments.size());
    std::printf("    %zu saves, %zu flights, %d gone back on, in %.0f ms\n", history->moments.size(), history->flights.size(), history->flightsOffLine, took);

    CHECK_EQ(FirstDifference(ToldAllAtOnce(*index, fl::ReadSnapshots(folder, nullptr)), Told(*history)), std::string());

    // The same by way of a memory of its own under the build folder; and then with the memory alone.
    const Desk desk("real");
    auto again = std::chrono::steady_clock::now();
    tv::data::WorkOutHistory(*index, folder);
    std::shared_ptr<const History> remembered = tv::data::GetHistory();
    CHECK(remembered->source == History::Source::Database);
    CHECK_EQ(FirstDifference(Told(*history), Told(*remembered)), std::string());
    std::printf("    taken into the memory and made of that: %.0f ms", Since(again));
    desk.StartAgain();
    again = std::chrono::steady_clock::now();
    tv::data::WorkOutHistory(*index, desk.saves);  // an empty folder
    remembered = tv::data::GetHistory();
    CHECK_EQ(FirstDifference(Told(*history), Told(*remembered)), std::string());
    std::error_code ec;
    std::printf("; the next time, of the memory alone: %.0f ms; the file: %ju KB\n", Since(again), fs::file_size(desk.File(), ec) / 1024);
}
