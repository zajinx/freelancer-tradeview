// Which save speaks for the ship's computer, and that every doubt leaves the pages open: the plugin's own reading, from the
// game's folder and the save folder to what the window is handed (src/plugin/data/game_data.cpp).
//
// That file is taken in here whole, with another name for its namespace, as the rest of the tests have stand-ins for what it
// hands out (plugin_stand_ins.h). Its thread is never started: a start of the game is Build(), and every later look at the saves
// is LookGuarded(), as the thread calls them.
#include "testing.h"

#include <malloc.h>
#include <windows.h>
#include <shlobj.h>

#include <algorithm>
#include <atomic>
#include <chrono>
#include <cstring>
#include <exception>
#include <filesystem>
#include <fstream>
#include <iterator>
#include <memory>
#include <mutex>
#include <stdexcept>
#include <string>
#include <vector>

#include "fixture_install.h"
#include "fixture_saves.h"
#include "fldata/flhash.h"
#include "fldata/format.h"
#include "fldata/image.h"
#include "fldata/index.h"
#include "fldata/lore.h"
#include "fldata/modules.h"
#include "fldata/pilot.h"
#include "fldata/savegame.h"
#include "fldata/sound.h"
#include "modules_install.h"
#include "plugin/config.h"
#include "plugin/data/economy.h"
#include "plugin/data/memory.h"
#include "plugin/data/page_data.h"
#include "plugin/data/remember.h"
#include "plugin/data/saved_at.h"
#include "plugin/log.h"
#include "plugin_stand_ins.h"

namespace fl {

enum class Trouble { None, Exception, Fault };
Trouble g_trouble = Trouble::None;  // what becomes of the next times the modules are worked out

Modules FindModulesOrFail(const Index& index, const std::vector<uint32_t>* aboard, bool all)
{
    if (g_trouble == Trouble::Exception)
        throw std::runtime_error("on purpose");
    if (g_trouble == Trouble::Fault) {
        volatile int* nowhere = nullptr;
        *nowhere = 1;
    }
    return FindModules(index, aboard, all);
}

}  // namespace fl

namespace tv {
const wchar_t* LogPath() { return L""; }  // only for the plugin's memory, which is off here
namespace data_from_saves { using namespace data; }
}  // namespace tv

#define data data_from_saves
#define FindModules FindModulesOrFail
#include "plugin/data/game_data.h"
#include "plugin/data/game_data.cpp"
#undef FindModules
#undef data

namespace {

namespace fs = std::filesystem;
namespace reading = tv::data_from_saves;

const char kAllSix[] = "1 2 3 4 5 6";

// The levels with that mark: "1 3".
std::string Names(const fl::Modules& modules, bool fl::Modules::One::*mark)
{
    std::string names;
    for (const fl::ModuleInfo& info : fl::kModules)
        if (modules.of[static_cast<int>(info.module)].*mark)
            names += (names.empty() ? "" : " ") + std::string(info.nickname).substr(std::strlen("tv_computer_mk"));
    return names;
}
std::string Above(int level)  // the levels higher than that one: what is locked when it is the highest aboard
{
    std::string names;
    while (++level <= fl::kModuleCount)
        names += (names.empty() ? "" : " ") + std::to_string(level);
    return names;
}

// The save of a pilot with those levels aboard ("2 3"): the first fitted, the others in the hold.
std::string SaveWith(const std::string& levels)
{
    std::ifstream file(FixtureSaves() / "modules" / "3-nav-sold-again.fl", std::ios::binary);
    std::string text{std::istreambuf_iterator<char>(file), std::istreambuf_iterator<char>()}, aboard;
    std::istringstream words(levels);
    for (std::string word; words >> word;) {
        const std::string id = std::to_string(fl::CreateId("tv_computer_mk" + word));
        aboard += aboard.empty() ? "equip = " + id + ", , 1\r\n" : "cargo = " + id + ", 1, , , 0\r\n";
    }
    const std::string first = "equip = 2635534791, , 1\r\n";
    const size_t at = text.find(first);
    CHECK(at != std::string::npos);
    return at == std::string::npos ? text : text.replace(at, first.size(), aboard);
}

// What can be wrong with a save.
enum class Spoiled {
    Empty,        // no byte of it was written
    CutShort,     // it ends among what is said of the pilot, before anything that is aboard
    NoSave,       // something else under that name
    Taken,        // another program keeps it from being read
    NoPilot,      // where the pilot has been can be read, and who it is cannot
    PilotCutOff,  // likewise, and what is said of the pilot breaks off before what is aboard
};
const Spoiled kEveryWay[] = {Spoiled::Empty, Spoiled::CutShort, Spoiled::NoSave, Spoiled::Taken, Spoiled::NoPilot, Spoiled::PilotCutOff};

// A game with the pack in it and a save folder of its own, for as long as it lives.
class Game {
public:
    explicit Game(const fs::path& exeDir)
    {
        wchar_t program[MAX_PATH] = L"";
        GetModuleFileNameW(nullptr, program, MAX_PATH);
        saves = fs::path(program).parent_path() / "modules-saves";
        std::error_code ignored;
        fs::remove_all(saves, ignored);
        fs::create_directories(saves);
        tv::g_cfg = tv::Config();
        tv::g_cfg.remember = false;
        wcscpy_s(tv::g_cfg.testExeDir, exeDir.c_str());
        wcscpy_s(tv::g_cfg.testSaveDir, saves.c_str());
    }
    ~Game()
    {
        fl::g_trouble = fl::Trouble::None;
        LetGo();
        tv::g_cfg = before_;
        std::error_code ignored;
        fs::remove_all(saves, ignored);
    }
    Game(const Game&) = delete;
    Game& operator=(const Game&) = delete;

    void Write(const std::string& name, const std::string& text, int minutesAgo)
    {
        std::ofstream(saves / name, std::ios::binary | std::ios::trunc) << text;
        fs::last_write_time(saves / name, now_ - std::chrono::minutes(minutesAgo));
    }
    void WriteSpoiled(const std::string& name, const std::string& levels, int minutesAgo, Spoiled how)
    {
        std::string text = SaveWith(levels);
        const size_t player = text.find("[Player]"), lists = text.find("[mPlayer]"), ship = text.find("ship_archetype");
        CHECK(player < ship && ship < lists && lists != std::string::npos);
        if (how == Spoiled::Empty)
            text.clear();
        else if (how == Spoiled::CutShort)
            text = text.substr(0, ship);
        else if (how == Spoiled::NoSave)
            text = "PK\x03\x04 something else";
        else if (how == Spoiled::NoPilot)
            text = text.substr(lists);
        else if (how == Spoiled::PilotCutOff)
            text = text.substr(lists) + "\r\n" + text.substr(player, ship - player);
        Write(name, text, minutesAgo);
        if (how == Spoiled::Taken) {
            taken_.push_back(CreateFileW((saves / name).c_str(), GENERIC_READ, 0, nullptr, OPEN_EXISTING, 0, nullptr));
            CHECK(taken_.back() != INVALID_HANDLE_VALUE);
        }
    }
    void LetGo()  // of every save that was taken
    {
        for (const HANDLE handle : taken_)
            CloseHandle(handle);
        taken_.clear();
    }

    // The game is started: nothing is known from before.
    void Start()
    {
        stand_ins::Logged().clear();
        reading::g_scope.reset();
        delete reading::g_index.exchange(nullptr);
        reading::g_state = static_cast<int>(reading::State::Loading);
        reading::g_read = fl::SaveFile();
        reading::g_readAny = false;
        reading::g_aboardOf = fl::SaveFile();
        reading::g_modulesTrouble.clear();
        reading::g_complaint.clear();
        reading::g_saveFolder.clear();
        reading::BuildCatching();
        CHECK(reading::GetState() == reading::State::Ready);
        CHECK(reading::GetScope() != nullptr);
    }
    // The window asks for a newer save.
    void Look()
    {
        CHECK(reading::GetIndex() != nullptr);
        if (reading::GetIndex() != nullptr)
            reading::LookGuarded(*reading::GetIndex(), nullptr);
    }

    static fl::Modules Now()
    {
        const std::shared_ptr<const reading::Scope> scope = reading::GetScope();
        return scope != nullptr ? scope->modules : fl::Modules();
    }
    static std::string Aboard() { return Names(Now(), &fl::Modules::One::aboard); }
    static std::string Locked() { return Names(Now(), &fl::Modules::One::locked); }
    static bool KnowsThePilot() { return reading::GetScope() != nullptr && reading::GetScope()->haveSave && reading::GetScope()->havePilot; }
    static int Version() { return reading::GetScope() != nullptr ? reading::GetScope()->version : -1; }

    fs::path saves;

private:
    const tv::Config before_ = tv::g_cfg;
    const fs::file_time_type now_ = fs::file_time_type::clock::now();
    std::vector<HANDLE> taken_;
};

bool Logged(const std::string& part)
{
    for (const std::string& line : stand_ins::Logged())
        if (line.find(part) != std::string::npos)
            return true;
    return false;
}

fs::path WholePack()
{
    modules_install::All();
    return modules_install::ExeOf("all");
}

}  // namespace

// A pilot who owns all six, and the last save was lost as it was written, one way or another. Not one page may be gone for that.
TEST(modules_saves_one_that_cannot_be_read_takes_no_page_from_who_owns_all_six)
{
    for (const Spoiled how : kEveryWay) {
        Game game(WholePack());
        game.Write("Save1a01.fl", SaveWith(kAllSix), 30);
        game.WriteSpoiled("AutoSave.fl", kAllSix, 5, how);
        game.Start();
        CHECK_EQ(game.Locked(), std::string());
        CHECK_EQ(game.Aboard(), std::string(kAllSix));
        CHECK(game.Now().older);
        game.Look();
        CHECK_EQ(game.Locked(), std::string());
        CHECK_EQ(game.Aboard(), std::string(kAllSix));
    }
}

// Three saves, each with another level aboard, and any of them spoiled in any way: the newest that can be read speaks. If there
// is none, nothing is known, and nothing is locked.
TEST(modules_saves_the_newest_that_can_be_read_speaks)
{
    const char* const files[] = {"AutoSave.fl", "Save1a02.fl", "Save1a01.fl"};
    const char* const aboard[] = {"2", "3", "1"};
    for (const Spoiled how : kEveryWay)
        for (int spoiled = 0; spoiled < 8; ++spoiled) {
            Game game(WholePack());
            int speaks = -1;
            for (int i = 0; i < 3; ++i) {
                if ((spoiled >> i & 1) != 0) {
                    game.WriteSpoiled(files[i], aboard[i], 10 * (i + 1), how);
                } else {
                    game.Write(files[i], SaveWith(aboard[i]), 10 * (i + 1));
                    speaks = speaks < 0 ? i : speaks;
                }
            }
            game.Write("Restart.fl", SaveWith("6"), 1);  // what a new game begins with: never the pilot's
            game.Start();
            const std::string has = speaks < 0 ? "" : aboard[speaks];
            for (int look = 0; look < 2; ++look) {
                CHECK_EQ(game.Aboard(), has);
                CHECK_EQ(game.Locked(), speaks < 0 ? std::string() : Above(std::stoi(has)));
                CHECK_EQ(game.Now().saveRead, speaks >= 0);
                CHECK_EQ(game.Now().older, speaks > 0);
                game.Look();
            }
        }
}

// A file dated ahead of the clock speaks after all the others, as everywhere in the plugin.
TEST(modules_saves_one_dated_ahead_speaks_last)
{
    Game game(WholePack());
    game.Write("Save1a09.fl", SaveWith("4"), -24 * 60);
    game.Write("Save1a01.fl", SaveWith("3"), 30);
    game.WriteSpoiled("AutoSave.fl", "", 5, Spoiled::CutShort);
    game.Start();
    CHECK_EQ(game.Aboard(), std::string("3"));
    game.WriteSpoiled("Save1a01.fl", "", 30, Spoiled::Empty);
    game.Start();
    CHECK_EQ(game.Aboard(), std::string("4"));
}

// While the game runs: what is known stays when a save cannot be read, the page can say that it is as of an older one, and the next good
// save puts that right. A good one that came in between counts, though a spoiled one is newer.
TEST(modules_saves_what_was_known_stays_until_a_save_says_otherwise)
{
    Game game(WholePack());
    game.Write("Save1a01.fl", SaveWith("4"), 90);  // older than what is known: it is never asked
    game.Write("AutoSave.fl", SaveWith("3"), 60);
    game.Start();
    CHECK_EQ(game.Locked(), Above(3));
    CHECK(!game.Now().older);

    game.WriteSpoiled("AutoSave.fl", "", 50, Spoiled::CutShort);  // written over: nothing on the disk says it any more
    game.Look();
    CHECK_EQ(game.Aboard(), std::string("3"));
    CHECK_EQ(game.Locked(), Above(3));
    CHECK(game.Now().older);
    CHECK(game.KnowsThePilot());
    const int version = game.Version();
    game.Look();
    CHECK_EQ(game.Version(), version);  // nothing new: the pages need not be made again

    game.Write("Save1a02.fl", SaveWith("3 4"), 40);
    game.WriteSpoiled("AutoSave.fl", "", 30, Spoiled::Empty);
    game.Look();
    CHECK_EQ(game.Aboard(), std::string("3 4"));
    CHECK_EQ(game.Locked(), Above(4));
    CHECK(game.Now().older);
    CHECK(game.Version() > version);

    game.Write("AutoSave.fl", SaveWith("1"), 20);
    game.Look();
    CHECK_EQ(game.Aboard(), std::string("1"));
    CHECK(!game.Now().older);

    game.WriteSpoiled("Save1a03.fl", "", 10, Spoiled::NoSave);
    game.Look();
    CHECK_EQ(game.Aboard(), std::string("1"));
    CHECK(game.Now().older);
    fs::remove(game.saves / "Save1a03.fl");  // and the one that was read is the newest again
    game.Look();
    CHECK_EQ(game.Aboard(), std::string("1"));
    CHECK(!game.Now().older);

    fs::remove(game.saves / "AutoSave.fl");
    fs::remove(game.saves / "Save1a02.fl");
    fs::remove(game.saves / "Save1a01.fl");  // none left, and so none that could not be read
    game.Look();
    CHECK_EQ(game.Locked(), Above(1));
    CHECK(!game.Now().older);
}

// Nothing could be read at the start; later an older one can. It need not wait for the game to save.
TEST(modules_saves_an_older_one_speaks_as_soon_as_it_can_be_read)
{
    Game game(WholePack());
    game.WriteSpoiled("Save1a01.fl", "3", 30, Spoiled::Taken);
    game.WriteSpoiled("AutoSave.fl", "", 5, Spoiled::CutShort);
    game.Start();
    CHECK_EQ(game.Locked(), std::string());
    CHECK(!game.Now().saveRead && !game.Now().older);
    game.LetGo();
    game.Look();
    CHECK_EQ(game.Aboard(), std::string("3"));
    CHECK_EQ(game.Locked(), Above(3));
    CHECK(game.Now().older);
}

// A player who has never saved, or whose saves are somewhere the plugin does not look: every page is there. The first save decides.
TEST(modules_saves_none_at_all_lock_nothing)
{
    Game game(WholePack());
    game.Write("Restart.fl", SaveWith(""), 1);
    game.Start();
    CHECK_EQ(game.Locked(), std::string());
    CHECK(!game.Now().saveRead && !game.Now().older);
    fs::remove_all(game.saves);
    game.Start();
    CHECK_EQ(game.Locked(), std::string());
    fs::create_directories(game.saves);
    game.Write("AutoSave.fl", SaveWith(""), 1);
    game.Look();
    CHECK(game.Now().saveRead);
    CHECK_EQ(game.Locked(), std::string(kAllSix));
}

// Working out what is aboard goes wrong, by an exception or an access violation: then no page is locked, whatever was before, and nothing
// else is lost with it. The next save is tried again.
TEST(modules_saves_a_fault_in_the_reckoning_locks_nothing_and_takes_nothing_with_it)
{
    for (const fl::Trouble trouble : {fl::Trouble::Exception, fl::Trouble::Fault}) {
        Game game(WholePack());
        fl::g_trouble = trouble;
        game.Start();  // no save
        CHECK_EQ(game.Locked(), std::string());

        game.WriteSpoiled("AutoSave.fl", "", 40, Spoiled::CutShort);
        game.Write("Save1a01.fl", SaveWith("3"), 50);
        game.Start();  // one that cannot be read, and an older one
        CHECK_EQ(game.Locked(), std::string());

        game.Write("AutoSave.fl", SaveWith("3"), 30);
        game.Start();
        CHECK_EQ(game.Locked(), std::string());
        CHECK(game.KnowsThePilot());
        CHECK(Logged(std::string("data: modules: could not be worked out (") + (trouble == fl::Trouble::Fault ? "a fault" : "on purpose") + ")"));

        fl::g_trouble = fl::Trouble::None;
        game.Write("AutoSave.fl", SaveWith("3"), 20);
        game.Look();
        CHECK_EQ(game.Locked(), Above(3));

        fl::g_trouble = trouble;
        game.Write("AutoSave.fl", SaveWith(""), 10);
        game.Look();
        CHECK_EQ(game.Locked(), std::string());
        CHECK(game.KnowsThePilot());
    }
}

// The pack by half, from the files to the pages: the items are there and no base sells them. And that is in the log.
TEST(modules_saves_half_a_pack_locks_nothing)
{
    Game game(modules_install::Make("all", "all-unsold", "equip goods") / "EXE");
    game.Write("AutoSave.fl", SaveWith(""), 5);
    game.Start();
    CHECK(game.Now().AnyKnown() && game.Now().saveRead);
    CHECK_EQ(game.Locked(), std::string());
    CHECK(Logged("pages off for want of: none; sold at no base, so not asked for: Mk1, Mk2, Mk3, Mk4, Mk5, Mk6"));
}

TEST(modules_saves_all_of_them_on_if_the_player_wants_it)
{
    Game game(WholePack());
    tv::g_cfg.allModules = true;
    game.Write("Save1a01.fl", SaveWith("3"), 30);
    game.WriteSpoiled("AutoSave.fl", "", 5, Spoiled::CutShort);
    game.Start();
    CHECK_EQ(game.Locked(), std::string());
    game.Write("AutoSave.fl", SaveWith(""), 2);
    game.Look();
    CHECK_EQ(game.Locked(), std::string());
}
