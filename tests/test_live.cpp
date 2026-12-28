// The live probe (src/plugin/live) against stand-ins for the game's server.dll and common.dll
// (tests/host/fake_game). What it does inside the plugin, once a second and into the log, is
// checked by the overlay test's -Live runs.
#include "testing.h"

#include <windows.h>

#include <cstdint>
#include <cstdio>
#include <string>
#include <vector>

#include "host/fake_game/fake_game.h"
#include "plugin/live/game_api.h"
#include "plugin/live/watch.h"

namespace {

using tv::live::Outside;
using tv::live::Watch;

const uint32_t kSystem = 3013559881u, kBase = 3122894595u, kShip = 3158711104u, kGold = 2911012559u, kWater = 2210962945u;

std::vector<std::string> g_lines;

std::string NameOf(uint32_t id)
{
    if (id == kSystem) return "Ku05";
    if (id == kBase) return "Ku05_01_Base";
    if (id == kGold) return "commodity_gold";
    return std::string();
}

const char* Place(const void*, char* buffer, size_t size)
{
    std::snprintf(buffer, size, "somewhere");
    return buffer;
}

const Outside kOutside = {[](const char* text) { g_lines.push_back(text); }, &NameOf, &Place};

// The stand-ins, loaded for one test and gone after it.
class Game {
public:
    explicit Game(const char* folder = TV_FAKE_GAME)
    {
        const std::string server = std::string(folder) + "/server.dll", common = std::string(TV_FAKE_GAME) + "/common.dll";
        common_ = LoadLibraryA(common.c_str());
        server_ = LoadLibraryA(server.c_str());
        CHECK(common_ != nullptr && server_ != nullptr);
        if (server_ == nullptr)
            return;
        state = reinterpret_cast<FakeGameState_t>(GetProcAddress(server_, "FakeGameState"))();
        FakeGame& g = *state;
        g.pilotThere = true;
        g.system = kSystem;
        g.base = kBase;
        g.shipArchetype = kShip;
        g.credits = 8462;
        g.level = 16;
        g.hull = 1.0f;
        g.kills = 7;
        g.missionsDone = 5;
        g.missionsFailed = 2;
        g.mission = 14;
        g.standing = 77;
        g.feelings[0] = {"li_n_grp", 48812, -0.87294f};
        g.feelings[1] = {"li_p_grp", 48813, 0.65f};
        g.feelingCount = 2;
        g.offers[0] = {kBase, kGold, 129.5f};
        g.offers[1] = {kBase, kWater, 20.0f};
        g.offers[2] = {kSystem, kWater, 1.0f};  // not this base's
        g.offerCount = 3;
        g.hold[0] = {kGold, 20, 34};
        g.hold[1] = {kWater, 7, 35};
        g.hold[2] = {kGold, 5, 36};             // a second stack of the first
        g.stacks = 3;
        g_lines.clear();
    }
    ~Game() { Unload(); }
    Game(const Game&) = delete;
    Game& operator=(const Game&) = delete;

    void Unload()
    {
        if (server_ != nullptr) FreeLibrary(server_);
        if (common_ != nullptr) FreeLibrary(common_);
        server_ = common_ = nullptr;
        state = nullptr;
    }
    void SetMultiPlayer(bool on) const
    {
        const auto set = reinterpret_cast<void(__cdecl*)(bool)>(GetProcAddress(common_, "?SetMultiPlayer@@YAX_N@Z"));
        CHECK(set != nullptr);
        if (set != nullptr)
            set(on);
    }
    HMODULE Server() const { return server_; }

    FakeGame* state = nullptr;

private:
    HMODULE server_ = nullptr;
    HMODULE common_ = nullptr;
};

int Count(const std::string& line)
{
    int count = 0;
    for (const std::string& said : g_lines)
        count += said == line ? 1 : 0;
    return count;
}

bool Has(const char* part)
{
    for (const std::string& said : g_lines) {
        if (said.find(part) != std::string::npos)
            return true;
    }
    return false;
}

}  // namespace

// Each name of the table is taken apart by Windows itself and must give the signature written
// beside it, which is what a reader checks the declarations against.
TEST(live_the_names_say_what_the_table_says)
{
    using UnDecorate_t = DWORD(WINAPI*)(PCSTR, PSTR, DWORD, DWORD);
    const HMODULE dbghelp = LoadLibraryA("dbghelp.dll");
    const auto undecorate = reinterpret_cast<UnDecorate_t>(GetProcAddress(dbghelp, "UnDecorateSymbolName"));
    CHECK(undecorate != nullptr);
    CHECK(tv::live::kFunctionCount >= 18);
    for (int i = 0; undecorate != nullptr && i < tv::live::kFunctionCount; ++i) {
        char text[512] = "";
        undecorate(tv::live::kFunctions[i].exportName, text, sizeof(text), 0);
        CHECK_EQ(std::string(text), std::string(tv::live::kFunctions[i].signature));
    }
}

TEST(live_every_function_is_found_by_its_name)
{
    const Game game;
    tv::live::Api api;
    const char* const missing = tv::live::FindFunctions(game.Server(), &api);
    CHECK_EQ(std::string(missing != nullptr ? missing : ""), std::string());
    // No slot was left out: the struct is nothing but these pointers.
    CHECK_EQ(static_cast<size_t>(tv::live::kFunctionCount), sizeof(api) / sizeof(void*));
    void* const* const slots = reinterpret_cast<void* const*>(&api);
    for (size_t i = 0; i < sizeof(api) / sizeof(void*); ++i) {
        CHECK(slots[i] != nullptr);
        for (size_t j = 0; j < i; ++j)
            CHECK(slots[i] != slots[j]);
    }
}

TEST(live_a_docked_pilot_is_read_back)
{
    const Game game;
    Watch watch(kOutside);
    watch.Read();
    const char* const expected[] = {
        "live: system = 3013559881 ; Ku05",
        "live: base = 3122894595 ; Ku05_01_Base",
        "live: ship = 0 ; not in space",
        "live: ship_archetype = 3158711104",
        "live: money = 8462",
        "live: rank = 16",
        "live: hull_status = 1",
        "live: num_kills = 7",
        "live: num_misn_successes = 5",
        "live: num_misn_failures = 2",
        "live: mission = 14",
        "live: house = -0.87294, li_n_grp ; 48812",
        "live: house = 0.65, li_p_grp ; 48813",
        "live: house = ?, fc_x_grp ; GetReputationGroup gave -2",
        "live: commodities_for_sale = 3122894595, 2 ; Ku05_01_Base",
        "live: price = 3122894595, 2911012559, 129.5 ; commodity_gold",
        "live: price = 3122894595, 2210962945, 20",
        "live: cargo_stacks = 3",
        "live: cargo = 2911012559, 25 ; commodity_gold",  // both stacks
        "live: cargo = 2210962945, 7",
    };
    for (const char* line : expected) {
        if (Count(line) != 1)
            testing::Fail(__FILE__, __LINE__, std::string("not said exactly once: ") + line);
        CHECK(Count(line) == 1);
    }
    CHECK_EQ(game.state->badCalls, 0);
    CHECK_EQ(std::string(game.state->firstBadCall), std::string());
    CHECK(!watch.IsOff());
}

TEST(live_a_value_is_said_again_only_when_it_changes)
{
    const Game game;
    Watch watch(kOutside);
    watch.Read();
    g_lines.clear();
    watch.Read();
    watch.Read();
    CHECK_EQ(g_lines.size(), size_t{0});

    // The water is sold, half the gold too.
    game.state->credits = 12000;
    game.state->stacks = 1;
    game.state->hold[0].count = 10;
    watch.Read();
    CHECK_EQ(g_lines.size(), size_t{4});
    CHECK_EQ(Count("live: money = 12000"), 1);
    CHECK_EQ(Count("live: cargo_stacks = 1"), 1);
    CHECK_EQ(Count("live: cargo = 2911012559, 10 ; commodity_gold"), 1);
    CHECK_EQ(Count("live: cargo = 2210962945, 0"), 1);
    watch.Read();
    CHECK_EQ(g_lines.size(), size_t{4});

    // Bought again: news, although the log had the number before.
    game.state->hold[1] = {kWater, 7, 35};
    game.state->stacks = 2;
    g_lines.clear();
    watch.Read();
    CHECK_EQ(Count("live: cargo = 2210962945, 7"), 1);
    CHECK_EQ(g_lines.size(), size_t{2});
}

TEST(live_in_space_no_market_is_asked)
{
    const Game game;
    game.state->base = 0;
    game.state->objectInSpace = 4711;
    game.state->hull = 0.4375f;
    Watch watch(kOutside);
    watch.Read();
    CHECK_EQ(Count("live: base = 0 ; not docked"), 1);
    CHECK_EQ(Count("live: ship = 4711"), 1);
    CHECK_EQ(Count("live: hull_status = 0.4375"), 1);
    CHECK(!Has("price"));
    CHECK(!Has("commodities_for_sale"));
    CHECK_EQ(game.state->badCalls, 0);
}

TEST(live_only_a_few_goods_of_a_base_are_priced)
{
    const Game game;
    for (unsigned i = 0; i < 20; ++i)
        game.state->offers[i] = {kBase, 1000 + i, 10.0f + static_cast<float>(i)};
    game.state->offerCount = 20;
    Watch watch(kOutside);
    watch.Read();
    CHECK_EQ(Count("live: commodities_for_sale = 3122894595, 20 ; Ku05_01_Base"), 1);
    CHECK_EQ(Count("live: price = 3122894595, 1007, 17"), 1);
    CHECK(!Has("1008"));
    CHECK_EQ(game.state->badCalls, 0);
}

TEST(live_nothing_is_asked_in_multiplayer)
{
    const Game game;
    game.SetMultiPlayer(true);
    Watch watch(kOutside);
    for (int i = 0; i < 5; ++i)
        watch.Read();
    CHECK_EQ(g_lines.size(), size_t{1});
    CHECK_EQ(Count("live: nothing to read: this is not a single-player game"), 1);
    CHECK_EQ(game.state->calls, 5);  // SinglePlayer, and nothing else
    CHECK_EQ(game.state->singlePlayerCalls, 5);
}

TEST(live_without_a_pilot_one_line_and_then_silence)
{
    const Game game;
    game.state->pilotThere = false;  // the main menu
    Watch watch(kOutside);
    for (int i = 0; i < 5; ++i)
        watch.Read();
    CHECK_EQ(g_lines.size(), size_t{1});
    CHECK_EQ(Count("live: nothing to read: no pilot is in the game (GetSystem gave -2, system 0)"), 1);
    CHECK_EQ(game.state->calls, 10);  // SinglePlayer and GetSystem

    // A slot that is taken but has no place yet is not a pilot either.
    game.state->pilotThere = true;
    game.state->system = 0;
    watch.Read();
    CHECK_EQ(Count("live: nothing to read: no pilot is in the game (GetSystem gave 0, system 0)"), 1);
    CHECK_EQ(game.state->calls, 12);
}

TEST(live_after_the_menu_everything_is_said_again)
{
    const Game game;
    Watch watch(kOutside);
    watch.Read();
    game.state->pilotThere = false;
    watch.Read();
    CHECK(Has("live: the pilot is gone after 1 reading"));
    g_lines.clear();
    game.state->pilotThere = true;
    watch.Read();
    CHECK_EQ(Count("live: money = 8462"), 1);
    CHECK_EQ(Count("live: cargo = 2911012559, 25 ; commodity_gold"), 1);
}

TEST(live_no_server_dll_is_waited_out)
{
    g_lines.clear();
    Watch watch(kOutside);
    watch.Read();
    watch.Read();
    CHECK_EQ(g_lines.size(), size_t{1});
    CHECK_EQ(Count("live: nothing to read: server.dll is not loaded"), 1);
    CHECK(!watch.IsOff());
    {
        const Game game;
        watch.Read();
        CHECK_EQ(Count("live: money = 8462"), 1);
    }
    g_lines.clear();
    watch.Read();  // the DLL is gone again: whatever was found in it must not be called
    CHECK_EQ(Count("live: nothing to read: server.dll is not loaded"), 1);
    const Game again;
    watch.Read();
    CHECK_EQ(Count("live: money = 8462"), 1);
    CHECK(!watch.IsOff());
}

TEST(live_a_missing_function_switches_it_off_before_any_call)
{
    const Game game(TV_FAKE_GAME_SHORT);
    Watch watch(kOutside);
    watch.Read();
    watch.Read();
    CHECK(watch.IsOff());
    CHECK_EQ(g_lines.size(), size_t{1});
    CHECK_EQ(Count("live: switched off for this session: server.dll does not export ?InspectCash@Player@pub@@YAHABIAAH@Z"), 1);
    CHECK_EQ(game.state->calls, 0);
}

TEST(live_a_fault_in_any_function_switches_it_off)
{
    const char* const functions[] = {"SinglePlayer", "GetSystem", "GetBase", "GetShip", "GetShipID", "InspectCash", "GetRank",
        "GetRelativeHealth", "GetNumKills", "GetNumMissionSuccesses", "GetNumMissionFailures", "GetMsnID", "GetRep",
        "GetReputationGroup", "GetGroupFeelingsTowards", "GetCommoditiesForSale", "GetPrice", "EnumerateCargo"};
    CHECK_EQ(static_cast<int>(sizeof(functions) / sizeof(functions[0])), tv::live::kFunctionCount);
    for (const char* function : functions) {
        const Game game;
        strcpy_s(game.state->faultIn, function);
        Watch watch(kOutside);
        watch.Read();
        CHECK(watch.IsOff());
        const std::string last = g_lines.empty() ? std::string() : g_lines.back();
        const std::string start = "live: switched off for this session: fault 0xC0000005 at somewhere in pub::";
        const std::string end = std::string(std::string(function) == "SinglePlayer" ? "pub::" : "::") + function;
        CHECK_EQ(last.substr(0, start.size()), start);
        CHECK_EQ(last.size() > end.size() ? last.substr(last.size() - end.size()) : last, end);
        const int calls = game.state->calls;
        const size_t lines = g_lines.size();
        watch.Read();
        CHECK_EQ(game.state->calls, calls);
        CHECK_EQ(g_lines.size(), lines);
    }
}

TEST(live_a_hold_without_an_end_is_given_up)
{
    const Game game;
    game.state->endlessHold = true;
    Watch watch(kOutside);
    watch.Read();
    CHECK(watch.IsOff());
    CHECK(!g_lines.empty() &&
          g_lines.back() == "live: switched off for this session: pub::Player::EnumerateCargo named more than 512 stacks");
    CHECK(!Has("live: cargo"));
}

namespace {
#pragma warning(push)
#pragma warning(disable : 4717)  // recursive on all paths: that is the point
int UseUpTheStack(volatile int* sink)
{
    volatile char room[4096];
    room[0] = static_cast<char>(*sink);
    return UseUpTheStack(sink) + room[0];
}
#pragma warning(pop)
}  // namespace

// Running out of stack uses up the page that reports it. Unless that page is put back, the second
// time kills the process without a word.
TEST(live_running_out_of_stack_is_caught_every_time)
{
    volatile int sink = 0;
    int result = 0;
    for (int i = 0; i < 2; ++i) {
        tv::live::Fault fault;
        CHECK(!tv::live::Guarded([&] { result = UseUpTheStack(&sink); }, &fault));
        CHECK_EQ(fault.code, static_cast<DWORD>(EXCEPTION_STACK_OVERFLOW));
    }
}

TEST(live_a_thrown_exception_is_caught_as_well)
{
    tv::live::Fault fault;
    volatile bool really = true;
    CHECK(!tv::live::Guarded([&] { if (really) throw 1; }, &fault));
    CHECK_EQ(fault.code, 0xE06D7363ul);
}
