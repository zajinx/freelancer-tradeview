#include "game_data.h"

#include <malloc.h>  // _resetstkoflw
#include <windows.h>
#include <shlobj.h>

#include <algorithm>
#include <atomic>
#include <chrono>
#include <cstring>
#include <exception>
#include <filesystem>
#include <memory>
#include <mutex>
#include <stdexcept>
#include <string>

#include "config.h"
#include "economy.h"
#include "fldata/format.h"
#include "fldata/index.h"
#include "fldata/modules.h"
#include "fldata/savegame.h"
#include "fldata/sound.h"
#include "fldata/waypoints.h"
#include "kept_pick.h"
#include "log.h"
#include "memory.h"
#include "remember.h"
#include "page_data.h"
#include "saved_at.h"

namespace tv::data {
namespace {

std::atomic<int> g_state{static_cast<int>(State::NotStarted)};
std::atomic<const fl::Index*> g_index{nullptr};
std::atomic<const IconSet*> g_icons{nullptr};
std::atomic<const fl::Lore*> g_lore{nullptr};
std::atomic<const SoundSet*> g_sounds{nullptr};
const IconSet g_noIcons;  // stands in when the pictures could not be read: "none", as opposed to "not yet"
std::atomic<const fl::Image*> g_mapPicture{nullptr};
const fl::Image g_noMapPicture;  // likewise for the picture behind the map
const fl::Lore g_noLore;  // likewise for the rumours and the news
char g_failure[400] = "";

namespace fs = std::filesystem;

// What the player has visited. Written by the background thread, read by the drawing thread.
std::mutex g_scopeLock;
std::shared_ptr<const Scope> g_scope;
std::shared_ptr<const Career> g_career;  // under the same lock
HANDLE g_wake = nullptr;  // set to have the background thread look at the save games again

// The rest belongs to the background thread alone.
fs::path g_saveFolder;
fl::SaveFile g_read;        // the save game the scope came from
bool g_readAny = false;
fl::SaveFile g_aboardOf;    // the one that said which modules are aboard: that one, unless it does not tell
std::string g_modulesTrouble;  // the last thing that went wrong with working them out, so that each is logged once
int g_version = 0;
bool g_careerStale = true;  // the saves have changed since the career was last read
bool g_historyStale = true; // likewise since the history was last worked out (memory.h)
int g_careerVersion = 0;
std::string g_complaint;    // the last problem logged, so that each is logged once

bool g_stackLost = false;      // the stack ran out and could not be put in order: this thread reads nothing any more
bool g_testStackLost = false;  // self-test only: a stack that ran out counts as such a one

// Of the background thread's stack so much is kept for the time after it has run out. Whoever looks at a fault before the plugin's
// own handler does (Windows, another mod, a debugger) needs some to do it on; with the little there is without this, that
// would end the game, and no handler would ever be asked.
void KeepStackForFaults()
{
    ULONG room = 64 * 1024;
    if (!SetThreadStackGuarantee(&room))
        Log("data: no stack could be kept for faults (error %lu); should the reading thread run out of it, the game may end", GetLastError());
}

// After every fault that was caught, before anything else. The page at the end of the stack that reports the stack running out works
// once; without this the next time would end the game, whoever would have caught it.
void TidyStack(DWORD fault)
{
    if (fault == EXCEPTION_STACK_OVERFLOW && (_resetstkoflw() == 0 || g_testStackLost))
        g_stackLost = true;  // for Worker() to end with: what called this has something to put right first
}

// Under the lock only the two pointers change places. Whatever takes longer, or could fail, happens
// outside it: the drawing thread waits for this lock in every frame, and a fault that left it locked
// would stop the game. The one that was there before is freed on the way out, after the lock.
void Publish(std::shared_ptr<const Scope> scope)
{
    {
        const std::lock_guard<std::mutex> lock(g_scopeLock);
        g_scope.swap(scope);
    }
}

void Publish(std::shared_ptr<const Career> career)
{
    {
        const std::lock_guard<std::mutex> lock(g_scopeLock);
        g_career.swap(career);
    }
}

void Complain(const std::string& what)
{
    if (what == g_complaint)
        return;
    g_complaint = what;
    Log("data: %s", what.c_str());
}

// When a file was last written, in local time: to the second for the log, else as the window says it.
std::string WrittenAt(const fs::path& file, bool seconds)
{
    WIN32_FILE_ATTRIBUTE_DATA info;
    FILETIME local;
    SYSTEMTIME time;
    if (!GetFileAttributesExW(file.c_str(), GetFileExInfoStandard, &info) || !FileTimeToLocalFileTime(&info.ftLastWriteTime, &local) ||
        !FileTimeToSystemTime(&local, &time))
        return "?";
    if (!seconds) {
        SYSTEMTIME now;
        GetLocalTime(&now);
        return SavedAtText(time, now);
    }
    char text[16];
    _snprintf_s(text, sizeof(text), _TRUNCATE, "%02u:%02u:%02u", time.wHour, time.wMinute, time.wSecond);
    return text;
}

unsigned CountSet(const std::vector<char>& flags)
{
    unsigned count = 0;
    for (const char flag : flags)
        count += flag != 0;
    return count;
}

// "docked at Planet Manhattan in New York", "in space in New York"
std::string WhereAbouts(const fl::Index& index, const fl::Situation& pilot)
{
    if (pilot.system < 0)
        return "somewhere this install does not have";
    const std::string& system = index.systemNames[static_cast<size_t>(pilot.system)];
    if (pilot.base < 0)
        return "in space in " + system;
    return "docked at " + index.baseNames[static_cast<size_t>(pilot.base)] + " in " + system;
}

// Which levels of the ship's computer are aboard, for the log. Not a word where the install knows none.
void LogModules(const fl::Modules& modules)
{
    if (!modules.AnyKnown())
        return;
    std::string known, aboard, locked, unsold;
    for (const fl::ModuleInfo& info : fl::kModules) {
        const fl::Modules::One& one = modules.of[static_cast<int>(info.module)];
        for (const auto& list : {std::make_pair(one.known, &known), std::make_pair(one.aboard, &aboard), std::make_pair(one.locked, &locked), std::make_pair(one.known && !one.sold, &unsold)})
            if (list.first)
                *list.second += (list.second->empty() ? "" : ", ") + fl::LevelName(info.module);
    }
    Log("data: modules (%s): this install has: %s; aboard: %s; pages off for want of: %s%s%s%s", g_cfg.allModules ? "all" : "auto", known.c_str(),
        !modules.saveRead ? "no save read" : aboard.empty() ? "none" : aboard.c_str(), locked.empty() ? "none" : locked.c_str(),
        unsold.empty() ? "" : "; sold at no base, so not asked for: ", unsold.c_str(), modules.older ? "; as of an older save, as the newest cannot be read" : "");
}

// --- which save speaks for the modules ---------------------------------------------------------------
// The newest one, as for everything else. If it does not tell what is aboard, the newest that does; but none that is older than
// the one that spoke last, so that what is known stays until a later save says otherwise. If none tells, nothing is known, and
// then no page is locked (fldata/modules.h). Neither is one when working this out goes wrong, whatever does.

bool Same(const fl::SaveFile& a, const fl::SaveFile& b)
{
    return a.path == b.path && a.written == b.written && a.size == b.size;
}

struct Reckoning {
    const fl::Index& index;
    const std::string* text;     // of the newest save; null if it could not be read
    const fl::SaveFile& newest;  // its path is empty if there is none
    fl::Modules modules;
};

void Reckon(Reckoning* r)
{
    std::vector<uint32_t> aboard;
    fl::SaveFile of;
    if (r->text != nullptr && fl::ReadAboard(*r->text, &aboard)) {
        r->modules = fl::FindModules(r->index, &aboard, g_cfg.allModules);
        of = r->newest;
    } else {
        r->modules = fl::FindModules(r->index, nullptr, g_cfg.allModules);
        if (!r->modules.AnyKnown())
            return;  // no page needs one: no save is asked
        const std::shared_ptr<const Scope> before = GetScope();
        const bool knew = before != nullptr && before->modules.saveRead;
        if (fl::NewestAboard(g_saveFolder, knew ? &g_aboardOf : nullptr, &aboard, &of)) {
            r->modules = fl::FindModules(r->index, &aboard, g_cfg.allModules);
            Log("data: modules: what is aboard is read from %s", fl::PathText(of.path.filename()).c_str());
        } else if (knew) {
            r->modules = before->modules;
            of = g_aboardOf;
        }
        r->modules.older = r->modules.saveRead && !r->newest.path.empty() && !Same(of, r->newest);
    }
    g_aboardOf = of;
    g_modulesTrouble.clear();
}

void NoneLocked(Reckoning* r, const char* why)
{
    r->modules = fl::Modules();
    if (g_modulesTrouble == why)
        return;
    g_modulesTrouble = why;
    Log("data: modules: could not be worked out (%s); no page is off for want of one", why);
}

void ReckonCatching(Reckoning* r)
{
    try {
        Reckon(r);
    } catch (const std::exception& e) {
        NoneLocked(r, e.what());
    } catch (...) {
        NoneLocked(r, "an exception");
    }
}

void ReckonGuarded(Reckoning* r)
{
    __try {
        ReckonCatching(r);
    } __except (EXCEPTION_EXECUTE_HANDLER) {
        TidyStack(GetExceptionCode());
        NoneLocked(r, "a fault");
    }
}

fl::Modules WorkOutModules(const fl::Index& index, const std::string* text, const fl::SaveFile& newest)
{
    Reckoning reckoning{index, text, newest, {}};
    if (!g_stackLost)
        ReckonGuarded(&reckoning);
    return reckoning.modules;
}

// Who is flying, out of the same save. Left empty (with the reason logged) if it cannot be read.
void ReadPilot(const fl::Index& index, const fl::SaveFile& save, Scope* scope)
{
    fl::Pilot pilot;
    std::string problem, text;
    const bool read = fl::LoadPilot(save.path, &pilot, &problem, &text);
    scope->modules = WorkOutModules(index, read ? &text : nullptr, save);
    LogModules(scope->modules);
    if (!read) {
        Log("data: pilot: could not be read (%s); the tabs carry on without knowing who is flying", problem.c_str());
        return;
    }
    scope->pilot = fl::MakeSituation(index, pilot);
    scope->havePilot = true;
    scope->storyReached = fl::StoryReached(pilot.mission, pilot.missionNum);
    scope->storyPath = fl::StoryPathWaiting(text);
    const fl::Situation& now = scope->pilot;
    Log("data: pilot: %s, level %d, %s credits, %s (hold %d, %.0f taken), %s; standing with %u factions, %u closed connections, "
        "story point %d",
        now.name.empty() ? "(no name)" : now.name.c_str(), now.rank, fl::FormatNumber(now.money).c_str(),
        now.shipName.empty() ? "no known ship" : now.shipName.c_str(), now.hold, now.cargoUnits, WhereAbouts(index, now).c_str(),
        static_cast<unsigned>(now.standing.size()), CountSet(now.closedJumps), scope->storyReached);
}
fs::file_time_type::duration Age(fs::file_time_type written)
{
    return fs::file_time_type::clock::now() - written;
}

// Self-test only: goes deeper until there is no more stack.
int UseUpTheStack(const volatile int* forEver)
{
    volatile char some[1000];
    some[0] = static_cast<char>(*forEver);
    return *forEver != 0 ? UseUpTheStack(forEver) + some[0] : 0;
}

// Self-test only (test_save_faults in the ini): the first look at the saves ends in an access
// violation, every other one in an exception, for as long as the test keeps a certain file beside them. With a second
// file there the thread runs out of stack instead, twice; with a third one once more, and then for good (g_testStackLost).
void FailOnPurpose()
{
    static bool faulted = false;
    static int ranOut = 0;
    const auto isThere = [](const char* file) { return GetFileAttributesW((g_saveFolder / file).c_str()) != INVALID_FILE_ATTRIBUTES; };
    if (!g_cfg.testSaveFaults || !isThere("fault.txt"))
        return;
    g_testStackLost = isThere("lost.txt");
    if (ranOut < (g_testStackLost ? 3 : 2) && isThere("stack.txt")) {
        ULONG kept = 0;
        SetThreadStackGuarantee(&kept);  // with 0 it only says how much there is
        Log("data: self-test: running out of stack, time %d, with %lu KB of it kept for faults", ++ranOut, kept / 1024);
        static const volatile int forEver = 1;
        UseUpTheStack(&forEver);
    }
    if (faulted)
        throw std::runtime_error("self-test");
    faulted = true;
    volatile int* nowhere = nullptr;
    *nowhere = 1;
}

// Without a save that could be read, nothing counts as visited.
void PublishNothing(const fl::Index& index, const fl::SaveFile& newest)
{
    auto scope = std::make_shared<Scope>();
    scope->known.systems.assign(index.universe.systems.size(), 0);
    scope->known.bases.assign(index.universe.bases.size(), 0);
    scope->known.jumps.assign(index.universe.jumps.size(), 0);
    scope->version = ++g_version;
    scope->modules = WorkOutModules(index, nullptr, newest);
    LogModules(scope->modules);
    Publish(std::move(scope));
}

// The newest save is no other than before, or cannot be read. An older one may have become readable all the same, or be the newest again.
void RenewModules(const fl::Index& index, const fl::SaveFile& newest)
{
    const std::shared_ptr<const Scope> before = GetScope();
    if (!before->modules.AnyKnown())
        return;  // there are none in this install, or working them out went wrong: that is tried again with the next save
    const fl::Modules modules = WorkOutModules(index, nullptr, newest);
    if (modules == before->modules)
        return;
    auto scope = std::make_shared<Scope>(*before);
    scope->modules = modules;
    scope->version = ++g_version;
    LogModules(modules);
    Publish(std::move(scope));
}

// Reads the newest save game if it is not the one already read. `settled` asks for a file that
// has been left alone for a second: the game may be in the middle of writing it.
void ReadNewestSave(const fl::Index& index, bool settled)
{
    FailOnPurpose();
    fl::SaveFile newest;
    std::string problem;
    bool have = false;
    if (g_saveFolder.empty()) {
        problem = "the save game folder could not be found";
    } else if (!fl::NewestSave(g_saveFolder, &newest)) {
        problem = "no save game in " + fl::PathText(g_saveFolder);
    } else if (g_readAny && Same(newest, g_read)) {
        const std::shared_ptr<const Scope> now = GetScope();
        if (now->modules.older || !now->modules.saveRead)
            RenewModules(index, newest);
        return;  // nothing new
    } else if (settled && Age(newest.written) >= std::chrono::milliseconds(0) && Age(newest.written) < std::chrono::milliseconds(1000)) {
        return;  // too fresh; the next look will find it. (Dated ahead of the clock, it never would be anything else.)
    } else {
        fl::Visited visited;
        have = fl::LoadVisited(newest.path, &visited, &problem);
        if (have) {
            auto scope = std::make_shared<Scope>();
            scope->known = fl::MakeKnown(index.universe, visited);
            scope->version = ++g_version;
            scope->haveSave = true;
            scope->saveName = fl::PathText(newest.path.filename());
            scope->savedAt = WrittenAt(newest.path, false);
            scope->systems = CountSet(scope->known.systems);
            scope->bases = CountSet(scope->known.bases);
            if (g_cfg.showAll)
                Log("data: the newest save game is %s, written %s", scope->saveName.c_str(), WrittenAt(newest.path, true).c_str());
            else
                Log("data: visited: %u systems, %u bases, %u jump holes (%s, written %s); the tabs show %u bases in %u systems",
                    static_cast<unsigned>(visited.systems.size()), static_cast<unsigned>(visited.bases.size()),
                    static_cast<unsigned>(visited.holes.size()), scope->saveName.c_str(), WrittenAt(newest.path, true).c_str(),
                    scope->bases, scope->systems);
            ReadPilot(index, newest, scope.get());
            Publish(std::move(scope));
            g_read = newest;
            g_readAny = true;
            g_careerStale = true;
            g_historyStale = true;
            g_complaint.clear();
            return;
        }
    }

    // Nothing could be read. What was known before stays; if nothing was, nothing counts as visited.
    Complain(problem + (g_readAny        ? "; what was known is kept"
                        : g_cfg.showAll ? "; the tabs carry on without knowing who is flying"
                                        : "; nothing counts as visited (show = all in TradeView.ini shows everything)"));
    if (GetScope() == nullptr)
        PublishNothing(index, newest);
    else
        RenewModules(index, newest);
}

void FindSaveFolder(const fs::path& exeDir)
{
    if (g_cfg.testSaveDir[0] != L'\0') {
        g_saveFolder = g_cfg.testSaveDir;  // self-test only
    } else {
        wchar_t documents[MAX_PATH] = L"";
        if (SHGetFolderPathW(nullptr, CSIDL_PERSONAL, nullptr, SHGFP_TYPE_CURRENT, documents) != S_OK || documents[0] == L'\0')
            return;
        g_saveFolder = fl::SaveFolder(exeDir, documents);
    }
    Log("data: save games are looked for in %s", fl::PathText(g_saveFolder).c_str());
}

// A look at the save games, the first of which has to find their folder. What goes wrong with it is
// about the saves alone: the game's own data has been read, and what was known before stays.
void Look(const fl::Index& index, const fs::path* exeDir)
{
    try {
        if (exeDir != nullptr)
            FindSaveFolder(*exeDir);
        ReadNewestSave(index, exeDir == nullptr);
    } catch (const std::exception& e) {
        Complain(std::string("could not look at the save games (") + e.what() + ")");
    } catch (...) {
        Complain("could not look at the save games");
    }
}

void ComplainOfFault()
{
    Complain("fault while looking at the save games; what was known is kept");
}

void LookGuarded(const fl::Index& index, const fs::path* exeDir)
{
    if (g_stackLost)
        return;
    __try {
        Look(index, exeDir);
    } __except (EXCEPTION_EXECUTE_HANDLER) {
        TidyStack(GetExceptionCode());
        ComplainOfFault();
    }
}

void Fail(const char* why)
{
    strncpy_s(g_failure, why, _TRUNCATE);
    Log("data: could not read the game's data files (%s); the trade tabs stay empty", g_failure);
    g_state.store(static_cast<int>(State::Failed));
}

void Build()
{
    if (g_cfg.testDataDelayMs > 0) {  // self-test only
        Log("data: holding the data back for %d ms (test_data_delay_ms)", g_cfg.testDataDelayMs);
        Sleep(static_cast<DWORD>(g_cfg.testDataDelayMs));
    }

    const fs::path exeDir = GameExeFolder();
    if (exeDir.empty()) {
        Fail("the game's folder could not be found");
        return;
    }

    auto index = std::make_unique<fl::Index>();
    std::string error;
    if (!fl::BuildIndex(exeDir, index.get(), &error)) {
        Fail(error.c_str());
        return;
    }

    size_t lines = 0;
    for (const fl::BaseMarket& market : index->markets.bases)
        lines += market.goods.size();
    Log("data: index ready in %.0f ms from %s: %u systems, %u bases, %u connections, %u goods, %u market lines, %u notes",
        index->buildMilliseconds, fl::PathText(exeDir).c_str(), static_cast<unsigned>(index->universe.systems.size()),
        static_cast<unsigned>(index->universe.bases.size()), static_cast<unsigned>(index->universe.jumps.size()),
        static_cast<unsigned>(index->goods.goods.size()), static_cast<unsigned>(lines), static_cast<unsigned>(index->warnings.size()));
    for (size_t i = 0; i < index->warnings.size() && i < 12; ++i)
        Log("data: note: %s", index->warnings[i].c_str());

    // What the player has visited is settled before the index is handed over, so that the tabs
    // never show everything for a moment first.
    if (g_cfg.showAll)
        Log("data: showing everything (show = all); the newest save game is read for the pilot only");
    LookGuarded(*index, &exeDir);
    if (GetScope() == nullptr)
        PublishNothing(*index, fl::SaveFile());
    g_index.store(index.release());  // kept for the rest of the session
    g_state.store(static_cast<int>(State::Ready));
}

// More than this many different icon files would not fit the textures they are drawn from.
constexpr size_t kMaxPictures = 900;

// Reads the picture of every icon file the goods name. Whatever cannot be read is left out: the
// good is then listed without a picture.
void ReadIcons()
{
    const fl::Index* index = g_index.load();
    if (index == nullptr)
        return;
    const auto started = std::chrono::steady_clock::now();
    auto set = std::make_unique<IconSet>();
    std::vector<int> pictureOf(index->iconFiles.size(), -1);
    unsigned unreadable = 0;
    std::string firstProblem;
    for (size_t i = 0; i < index->iconFiles.size() && set->pictures.size() < kMaxPictures; ++i) {
        fl::Image picture;
        std::string problem;
        if (fl::LoadItemIcon(index->iconFiles[i], &picture, &problem)) {
            pictureOf[i] = static_cast<int>(set->pictures.size());
            set->pictures.push_back(std::move(picture));
        } else if (unreadable++ == 0) {
            firstProblem = problem;
        }
    }
    unsigned shown = 0;
    set->ofGood.assign(index->goodIcon.size(), -1);
    for (size_t good = 0; good < index->goodIcon.size(); ++good) {
        const int icon = index->goodIcon[good];
        if (icon >= 0)
            set->ofGood[good] = pictureOf[static_cast<size_t>(icon)];
        shown += set->ofGood[good] >= 0;
    }
    Log("data: icons: %u pictures for %u of %u goods, read in %.0f ms", static_cast<unsigned>(set->pictures.size()), shown,
        static_cast<unsigned>(index->goodIcon.size()),
        std::chrono::duration<double, std::milli>(std::chrono::steady_clock::now() - started).count());
    if (unreadable != 0)
        Log("data: icons: %u icon file%s could not be read and %s left out; the first: %s", unreadable, unreadable == 1 ? "" : "s",
            unreadable == 1 ? "is" : "are", firstProblem.c_str());
    if (index->iconFiles.size() > kMaxPictures)
        Log("data: icons: the goods name %u icon files; only the first %u are shown", static_cast<unsigned>(index->iconFiles.size()),
            static_cast<unsigned>(kMaxPictures));
    g_icons.store(set.release());  // kept for the rest of the session
}

void ReadIconsCatching()
{
    try {
        ReadIcons();
    } catch (const std::exception& e) {
        Log("data: icons: could not be read (%s); the lists stay without pictures", e.what());
        g_icons.store(&g_noIcons);
    } catch (...) {
        Log("data: icons: could not be read; the lists stay without pictures");
        g_icons.store(&g_noIcons);
    }
}

void ReadIconsGuarded()
{
    if (g_stackLost)
        return;
    __try {
        ReadIconsCatching();
    } __except (EXCEPTION_EXECUTE_HANDLER) {
        TidyStack(GetExceptionCode());
        Log("data: icons: fault while reading them; the lists stay without pictures");
        g_icons.store(&g_noIcons);
    }
}

// Runs one of the later readers. Whatever is in the files, a fault there must not reach the game.
void Catching(void (*work)(), const char* what)
{
    try {
        work();
    } catch (const std::exception& e) {
        Log("data: %s: could not be read (%s)", what, e.what());
    } catch (...) {
        Log("data: %s: could not be read", what);
    }
}

void GuardedAnyway(void (*work)(), const char* what)
{
    __try {
        Catching(work, what);
    } __except (EXCEPTION_EXECUTE_HANDLER) {
        TidyStack(GetExceptionCode());
        Log("data: %s: fault while reading; left out", what);
    }
}

void Guarded(void (*work)(), const char* what)
{
    if (!g_stackLost)
        GuardedAnyway(work, what);
}

double MillisecondsSince(std::chrono::steady_clock::time_point started)
{
    return std::chrono::duration<double, std::milli>(std::chrono::steady_clock::now() - started).count();
}

// The picture the game draws its universe map on. The game has it at a fixed place under its data
// folder; a larger one than the window can use is made smaller here, off the drawing thread.
constexpr int kMapPictureSide = 1024;

void ReadMapPicture()
{
    const fl::Index* index = g_index.load();
    if (index == nullptr)
        return;
    const auto started = std::chrono::steady_clock::now();
    const fs::path file = index->files.dataDir / "INTERFACE" / "NEURONET" / "NAVMAP" / "NEWNAVMAP" / "nav_prettymap.3db";
    auto picture = std::make_unique<fl::Image>();
    std::string problem;
    if (!fl::LoadTexture(file, picture.get(), &problem)) {
        Log("data: map: the game's universe map picture could not be read (%s); the map is drawn without it", problem.c_str());
        return;
    }
    const int width = picture->width, height = picture->height;
    if (width > kMapPictureSide || height > kMapPictureSide)
        *picture = fl::Resized(*picture, std::min(width, kMapPictureSide), std::min(height, kMapPictureSide));
    for (size_t i = 3; i < picture->rgba.size(); i += 4)
        picture->rgba[i] = 255;  // the game draws it without transparency
    Log("data: map: the game's universe map picture, %d x %d, read in %.0f ms", width, height, MillisecondsSince(started));
    g_mapPicture.store(picture.release());  // kept for the rest of the session
}

void ReadLore()
{
    const fl::Index* index = g_index.load();
    if (index == nullptr)
        return;
    const auto started = std::chrono::steady_clock::now();
    auto lore = std::make_unique<fl::Lore>();
    fl::LoadLore(index->files.dataDir, lore.get());
    size_t rumours = 0;
    for (const fl::BaseLore& base : lore->bases)
        rumours += base.rumours.size();
    Log("data: lore: %u rumours at %u bases and %u news items, read in %.0f ms, %u notes", static_cast<unsigned>(rumours),
        static_cast<unsigned>(lore->bases.size()), static_cast<unsigned>(lore->news.size()), MillisecondsSince(started),
        static_cast<unsigned>(lore->warnings.size()));
    for (size_t i = 0; i < lore->warnings.size() && i < 4; ++i)
        Log("data: lore: note: %s", lore->warnings[i].c_str());
    g_lore.store(lore.release());  // kept for the rest of the session
}

// When a save was written, as local date and time.
std::string WrittenOn(fs::file_time_type written)
{
    // The library keeps file times the way Windows does: 100 ns steps since 1601.
    ULARGE_INTEGER ticks;
    ticks.QuadPart = static_cast<ULONGLONG>(written.time_since_epoch().count());
    FILETIME utc, local;
    utc.dwLowDateTime = ticks.LowPart;
    utc.dwHighDateTime = ticks.HighPart;
    SYSTEMTIME time;
    if (!FileTimeToLocalFileTime(&utc, &local) || !FileTimeToSystemTime(&local, &time))
        return "?";
    char text[32];
    _snprintf_s(text, sizeof(text), _TRUNCATE, "%04u-%02u-%02u %02u:%02u", time.wYear, time.wMonth, time.wDay, time.wHour, time.wMinute);
    return text;
}

// Every save in the folder, for the pilot's log. Read again whenever the newest save changes.
void ReadCareer()
{
    const fl::Index* index = g_index.load();
    if (index == nullptr)
        return;
    g_careerStale = false;
    FailOnPurpose();
    const auto started = std::chrono::steady_clock::now();
    std::vector<std::string> problems;
    // Without a save folder there is nothing to read, which is a log with nothing in it.
    std::vector<fl::CareerEntry> entries;
    if (!g_saveFolder.empty())
        entries = fl::ReadCareer(g_saveFolder, &problems);
    auto career = std::make_shared<Career>();
    career->version = ++g_careerVersion;
    career->saves.reserve(entries.size());
    for (const fl::CareerEntry& entry : entries) {
        CareerSave save;
        save.fileName = entry.fileName;
        save.written = WrittenOn(entry.written);
        save.title = entry.pilot.title;
        if (save.title.empty() && entry.pilot.description != 0 && index->resources != nullptr)
            save.title = index->resources->Name(entry.pilot.description);
        save.pilot = fl::MakeSituation(*index, entry.pilot);
        career->saves.push_back(std::move(save));
    }
    Log("data: career: %u save games read in %.0f ms, %u could not be read", static_cast<unsigned>(career->saves.size()),
        MillisecondsSince(started), static_cast<unsigned>(problems.size()));
    if (!problems.empty())
        Log("data: career: the first that could not be read: %s", problems.front().c_str());
    Publish(std::move(career));
}

// After a reading that failed there may still be no log at all: then an empty one stands in for it,
// "none", so that nothing waits for it. One that was read before stays.
void StandInForCareer()
{
    if (GetCareer() != nullptr)
        return;
    auto career = std::make_shared<Career>();
    career->version = ++g_careerVersion;
    Publish(std::move(career));
    Log("data: career: the pilot's log stays empty until the saves can be read");
}

void ReadCareerGuarded()
{
    Guarded(ReadCareer, "career");
    Guarded(StandInForCareer, "career");
}

// The history made of the same saves (memory.h), at the same moments as the pilot's log.
void ReadHistory()
{
    g_historyStale = false;  // first of all: what fails is not tried again until a newer save is there
    FailOnPurpose();
    if (const fl::Index* index = g_index.load())
        WorkOutHistory(*index, g_saveFolder);
}

// The living market of the history that is there now (economy.h).
void ReadEconomy()
{
    if (const fl::Index* index = g_index.load())
        WorkOutEconomy(*index);
}

void ReadHistoryGuarded()
{
    Guarded(ReadHistory, "history");
    Guarded(LetGoOfMemory, "memory");  // only if that ended in a fault
    Guarded(StandInForHistory, "history");
    Guarded(ReadEconomy, "economy");  // of the trades in it
    Guarded(StandInForEconomy, "economy");
}

// The plugin's own memory of the saves (remember.h) is beside its log.
void BeginToRemember()
{
    if (!g_cfg.remember)
        Log("data: memory: switched off (remember = off); the history is made of the save folder alone");
    RememberIn(g_cfg.remember ? fs::path(LogPath()).parent_path() : fs::path());
}

// How often the save folder is looked at, in ms; the window may be closed all the while: for saves to remember, and with
// economy = on for the newest one, as the prices in the running game are to be those of that save.
constexpr DWORD kWatchEvery = 2000;

void WatchTheSaves()
{
    static bool underWay = false;
    if (underWay)
        return;  // the last look ended in a fault: that was the last one. The history goes on taking saves in
    underWay = true;
    if (RememberNewSaves(g_saveFolder)) {
        g_careerStale = true;  // both, for the next time the window asks
        g_historyStale = true;
    }
    underWay = false;
}

// How loud the player has set the game's own interface sounds (0 to 1), from the options file the
// game keeps two folders above its saves. 0.5, the game's own starting value, if that cannot be read.
double InterfaceVolume()
{
    if (g_saveFolder.empty())
        return 0.5;
    const fs::path options = g_saveFolder.parent_path().parent_path() / "PerfOptions.ini";
    wchar_t text[32] = L"";
    GetPrivateProfileStringW(L"PerfOptions", L"audio_interface", L"", text, 32, options.c_str());
    wchar_t* end = nullptr;
    const double value = wcstod(text, &end);
    if (end == text || !(value >= 0.0))
        return 0.5;
    return value > 1.0 ? 1.0 : value;
}

// The game's sound for each cue, by the name its own lists give it.
const char* const kCueSounds[kCueCount] = {"ui_open_infocard", "ui_close_infocard", "ui_filter_select", "ui_item_select", "ui_rollover"};

void ReadSounds()
{
    const fl::Index* index = g_index.load();
    if (index == nullptr || !g_cfg.sounds)
        return;
    const auto started = std::chrono::steady_clock::now();
    fl::SoundNames names;
    fl::LoadSoundNames(index->files, &names);
    const double interfaceVolume = InterfaceVolume();
    const double master = g_cfg.testSoundSilent ? 0.0 : interfaceVolume * static_cast<double>(g_cfg.soundVolume);
    auto set = std::make_unique<SoundSet>();
    unsigned read = 0;
    std::string firstProblem;
    for (int cue = 0; cue < kCueCount; ++cue) {
        const fs::path file = names.Find(kCueSounds[cue]);
        fl::Sound sound;
        std::string problem;
        if (file.empty())
            problem = std::string("the game's sound lists do not name ") + kCueSounds[cue];
        else if (fl::LoadWav(file, &sound, &problem, 2.0))
            set->wav[cue] = fl::MakeWav(sound, master * fl::VolumeFor(names.Attenuation(kCueSounds[cue])));
        if (!set->wav[cue].empty()) {
            set->milliseconds[cue] = static_cast<unsigned>(sound.Seconds() * 1000.0);
            ++read;
        } else if (firstProblem.empty()) {
            firstProblem = problem.empty() ? std::string(kCueSounds[cue]) + " holds no sound" : problem;
        }
    }
    Log("data: sounds: %u of %d read in %.0f ms; the game's interface volume is %.2f%s", read, kCueCount, MillisecondsSince(started),
        interfaceVolume, g_cfg.testSoundSilent ? " (played silent: test_sound_silent)" : "");
    if (read != kCueCount)
        Log("data: sounds: the first that could not be read: %s", firstProblem.c_str());
    g_sounds.store(set.release());  // kept for the rest of the session
}

// --- what is picked (kept_pick.h) ----------------------------------------------------------------------
std::shared_ptr<const KeptPick> g_keptPick;    // what was, when the game was left; under g_scopeLock, as is the next one
std::shared_ptr<const KeptPick> g_pickToKeep;  // handed over by the window, and not written yet

fs::path KeptPickFile()
{
    return fs::path(LogPath()).parent_path() / "picked-route.txt";
}

void ReadKeptPick()
{
    auto pick = std::make_shared<KeptPick>();
    std::string problem;
    if (LogPath()[0] != L'\0' && !LoadKeptPick(KeptPickFile(), pick.get(), &problem))
        Log("data: picked-route.txt is of no use: %s; nothing is picked", problem.c_str());
    std::shared_ptr<const KeptPick> read = std::move(pick);
    const std::lock_guard<std::mutex> lock(g_scopeLock);
    g_keptPick.swap(read);
}

void WriteKeptPick()
{
    std::shared_ptr<const KeptPick> pick;
    {
        const std::lock_guard<std::mutex> lock(g_scopeLock);
        pick.swap(g_pickToKeep);
    }
    std::string problem;
    if (pick != nullptr && LogPath()[0] != L'\0' && !SaveKeptPick(KeptPickFile(), *pick, &problem))
        Log("data: picked-route.txt: %s; what is picked now is not picked again when the game is next started", problem.c_str());
}

void BuildCatching()
{
    try {
        Build();
    } catch (const std::exception& e) {
        Fail(e.what());
    } catch (...) {
        Fail("unexpected error");
    }
}

// What was not read is there as "none", so that nothing waits for it.
void StandInForPicturesAndLore()
{
    if (g_icons.load() == nullptr)
        g_icons.store(&g_noIcons);
    if (g_mapPicture.load() == nullptr)
        g_mapPicture.store(&g_noMapPicture);
    if (g_lore.load() == nullptr)
        g_lore.store(&g_noLore);
}

// The end of the thread, when its stack could not be put in order: running out of it once more would end the game, whoever would
// have caught that. All that is left to do is short: to close the memory's file, if that was in use, and to see to it that no page
// waits for what does not come. What is known already stays.
DWORD EndForGood()
{
    Log("data: the reading thread ends: its stack could not be put in order after it ran out; nothing more is read or remembered until the game is started again");
    GuardedAnyway(LetGoOfMemory, "memory");
    if (GetState() != State::Ready)
        return 0;  // no page has anything then
    StandInForPicturesAndLore();
    GuardedAnyway(StandInForCareer, "career");
    GuardedAnyway(StandInForHistory, "history");
    GuardedAnyway(StandInForEconomy, "economy");
    StandInForPageData(&GuardedAnyway);
    return 0;
}

// The data is somebody else's files: whatever is in them, a fault here must not reach the game.
DWORD WINAPI Worker(void*)
{
    KeepStackForFaults();
    Guarded(ReadKeptPick, "what was picked");  // before the index is there, and the window with it
    __try {
        BuildCatching();
    } __except (EXCEPTION_EXECUTE_HANDLER) {
        TidyStack(GetExceptionCode());
        Fail("fault while reading");
    }
    if (GetState() != State::Ready)
        return g_stackLost ? EndForGood() : 0;
    ReadIconsGuarded();  // after the index is out, so that the tabs do not wait for the pictures
    Guarded(ReadSounds, "sounds");
    Guarded(ReadMapPicture, "map");
    Guarded(ReadLore, "lore");
    StandInForPicturesAndLore();
    Guarded(BeginToRemember, "memory");
    ReadCareerGuarded();
    ReadHistoryGuarded();
    ReadPageData(&Guarded);  // for the Reputation and the Black Market page
    if (g_stackLost)
        return EndForGood();
    if (g_wake == nullptr)
        return 0;
    // From here on the thread sleeps until it is asked to look at the save games again; in between, and also while
    // it is asked all the time, it sees to it that every save the game makes is remembered, and that the prices the game is to
    // charge are those of the newest.
    const bool setsPrices = g_cfg.economy == EconomyMode::On;
    ULONGLONG watched = GetTickCount64();
    for (;;) {
        const DWORD woken = WaitForSingleObject(g_wake, g_cfg.remember || setsPrices ? UntilNextLook(watched, GetTickCount64(), kWatchEvery) : INFINITE);
        if (woken != WAIT_OBJECT_0 && woken != WAIT_TIMEOUT)
            Sleep(kWatchEvery);  // it cannot wait for that: no reason to run round and round
        const bool asked = woken == WAIT_OBJECT_0;
        bool look = asked;
        Guarded(WriteKeptPick, "what is picked");
        if ((g_cfg.remember || setsPrices) && UntilNextLook(watched, GetTickCount64(), kWatchEvery) == 0) {
            if (g_cfg.remember) {
                Guarded(WatchTheSaves, "memory");
                Guarded(LetGoOfMemory, "memory");  // only if that ended in a fault
            }
            look = look || setsPrices;
            watched = GetTickCount64();
        }
        if (look) {
            LookGuarded(*g_index.load(), nullptr);
            if (asked && g_careerStale)  // for the window alone: every save in the folder is read for it
                ReadCareerGuarded();
            if (g_historyStale)
                ReadHistoryGuarded();
        }
        if (g_stackLost)
            return EndForGood();
    }
}

}  // namespace

fs::path GameExeFolder()
{
    if (g_cfg.testExeDir[0] != L'\0')
        return g_cfg.testExeDir;  // self-test only
    wchar_t exe[MAX_PATH] = L"";
    const DWORD length = GetModuleFileNameW(nullptr, exe, MAX_PATH);
    if (length == 0 || length >= MAX_PATH)
        return fs::path();
    return fs::path(exe).parent_path();
}

void Start()
{
    int expected = static_cast<int>(State::NotStarted);
    if (!g_state.compare_exchange_strong(expected, static_cast<int>(State::Loading)))
        return;
    g_wake = CreateEventW(nullptr, FALSE, FALSE, nullptr);
    const HANDLE thread = CreateThread(nullptr, 0, &Worker, nullptr, 0, nullptr);
    if (thread == nullptr) {
        Fail("the reading thread could not be started");
        return;
    }
    SetThreadPriority(thread, THREAD_PRIORITY_BELOW_NORMAL);  // the game's frames come first
    CloseHandle(thread);
}

State GetState()
{
    return static_cast<State>(g_state.load());
}

const fl::Index* GetIndex()
{
    return g_index.load();
}

const char* FailureText()
{
    return g_failure;
}

const IconSet* GetIcons()
{
    return g_icons.load();
}

std::shared_ptr<const Scope> GetScope()
{
    const std::lock_guard<std::mutex> lock(g_scopeLock);
    return g_scope;
}

std::shared_ptr<const KeptPick> GetKeptPick()
{
    const std::lock_guard<std::mutex> lock(g_scopeLock);
    return g_keptPick;
}

void StoreKeptPick(const KeptPick& pick)
{
    std::shared_ptr<const KeptPick> next = std::make_shared<KeptPick>(pick);
    {
        const std::lock_guard<std::mutex> lock(g_scopeLock);
        g_pickToKeep.swap(next);
    }
    if (g_wake != nullptr)
        SetEvent(g_wake);
}

void LookForNewerSave()
{
    if (g_wake != nullptr)
        SetEvent(g_wake);
}

const fl::Image* GetMapPicture()
{
    return g_mapPicture.load();
}

const fl::Lore* GetLore()
{
    return g_lore.load();
}

std::shared_ptr<const Career> GetCareer()
{
    const std::lock_guard<std::mutex> lock(g_scopeLock);
    return g_career;
}

const SoundSet* GetSounds()
{
    return g_sounds.load();
}
}  // namespace tv::data
