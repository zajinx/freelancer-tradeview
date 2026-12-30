// The way on the map as waypoints: the list and its bytes (src/fldata/waypoints), and handing it to the game
// (src/plugin/live/waypoints) against the stand-in server.dll of tests/host/fake_game. The button itself: test_pages_waypoints.cpp,
// and the overlay test's -Live waypoints.
#include "testing.h"

#include <windows.h>

#include <cstdio>
#include <cstdlib>
#include <cstring>
#include <fstream>
#include <iterator>
#include <string>
#include <vector>

#include "fldata/exposure.h"
#include "fldata/flhash.h"
#include "fldata/waypoints.h"
#include "host/fake_game/fake_game.h"
#include "page_window.h"
#include "plugin/config.h"
#include "plugin/live/waypoints.h"
#include "plugin/live/waypoints_run.h"

namespace {

using pages::Mini;
using pages::MiniPatrols;
using State = fl::WaypointList::State;
using tv::live::Waypoints;
using Game = tv::live::WaypointsState;

int Jump(const char* nickname)
{
    const std::vector<fl::Jump>& jumps = Mini().universe.jumps;
    for (size_t i = 0; i < jumps.size(); ++i)
        if (jumps[i].nickname == nickname)
            return static_cast<int>(i);
    CHECK(!"there is such a jump");
    return -1;
}
int Base(const char* nickname) { return Mini().universe.FindBase(nickname); }
int System(const char* nickname) { return Mini().universe.FindSystem(nickname); }

fl::WaypointList Find(fl::WayToFly way) { return fl::FindWaypoints(Mini().universe, MiniPatrols(), way); }

std::string Names(const fl::WaypointList& list)
{
    std::string names;
    for (const std::string& name : list.names)
        names += (names.empty() ? "" : " ") + name;
    return names;
}

template <class T>
T At(const std::vector<unsigned char>& bytes, size_t where)
{
    T value{};
    CHECK(where + sizeof(T) <= bytes.size());
    if (where + sizeof(T) <= bytes.size())
        std::memcpy(&value, bytes.data() + where, sizeof(T));
    return value;
}

}  // namespace

TEST(waypoints_are_each_jumps_own_object_and_the_dock_at_the_end)
{
    const fl::WaypointList list = Find({Base("Aa01_01_Base"), Base("Dd01_01_Base"), false, {Jump("Aa01_to_Bb01"), Jump("Bb01_to_Cc01"), Jump("Cc01_to_Dd01_hole")}});
    CHECK(list.state == State::Ready);
    CHECK_EQ(Names(list), std::string("Aa01_to_Bb01 Bb01_to_Cc01 Cc01_to_Dd01_hole Dd01_docking_ring"));
    CHECK_EQ(list.points.size(), 4u);
    if (list.points.size() != 4)
        return;
    CHECK_EQ(list.points[0].x, -83176.0f);  // as in the system's file
    CHECK_EQ(list.points[0].y, 0.0f);
    CHECK_EQ(list.points[0].z, 44831.0f);
    CHECK_EQ(list.points[0].object, fl::CreateId("aa01_to_bb01"));
    CHECK_EQ(list.points[0].system, fl::CreateId("Aa01"));
    CHECK_EQ(list.points[1].system, fl::CreateId("Bb01"));
    CHECK_EQ(list.points[2].z, -40000.0f);
    CHECK_EQ(list.points[2].system, fl::CreateId("Cc01"));
    CHECK_EQ(list.points[3].object, fl::CreateId("Dd01_docking_ring"));
    CHECK_EQ(list.points[3].system, fl::CreateId("Dd01"));
}

TEST(waypoints_go_by_the_jump_the_way_takes)
{
    // From Alpha to Gamma there is only a hole; a planet is docked with at its ring, and it is the first point where the pilot has yet to go there.
    const fl::WaypointList list = Find({Base("Aa01_01_Base"), Base("Cc01_01_Base"), true, {Jump("Aa01_to_Cc01_hole")}});
    CHECK_EQ(Names(list), std::string("Aa01_docking_ring Aa01_to_Cc01_hole Cc01_01"));
    CHECK(list.state == State::Ready && list.points[1].x == 100.0f && list.points[1].z == 200.0f);
    // Within one system there is no jump.
    CHECK_EQ(Names(Find({Base("Bb01_01_Base"), Base("Bb01_01_Base"), false, {}})), std::string("Bb01_01"));
}

// A point that is not known is neither guessed nor left out.
TEST(waypoints_there_are_none_for_a_way_that_is_not_whole)
{
    const int from = Base("Aa01_01_Base"), to = Base("Cc01_01_Base");
    const auto none = [](const fl::WaypointList& list, State state) { return list.state == state && list.points.empty() && list.names.empty(); };
    CHECK(none(Find({from, to, false, {}}), State::NoWay));                                             // it ends in another system
    CHECK(none(Find({from, to, false, {Jump("Bb01_to_Cc01")}}), State::NoWay));                         // begins in another
    CHECK(none(Find({from, to, false, {Jump("Aa01_to_Bb01"), Jump("Aa01_to_Cc01_hole")}}), State::NoWay));  // has a gap
    CHECK(none(Find({from, to, false, {-1}}), State::NoWay));
    CHECK(none(Find({from, to, false, {100000}}), State::NoWay));
    CHECK(none(Find({-1, to, false, {}}), State::NoWay));
    CHECK(none(Find({from, 100000, false, {}}), State::NoWay));
    CHECK(none(Find({from, Base("Dd01_02_Base"), false, {}}), State::NoWay));

    const std::vector<int> jumps = {Jump("Aa01_to_Bb01"), Jump("Bb01_to_Cc01")};
    fl::PatrolMap places = MiniPatrols();
    places.leaveAt[static_cast<size_t>(jumps[1])] = -1;
    CHECK(none(fl::FindWaypoints(Mini().universe, places, {from, to, false, jumps}), State::NotKnown));
    places = MiniPatrols();
    places.baseAt[static_cast<size_t>(to)] = -1;
    CHECK(none(fl::FindWaypoints(Mini().universe, places, {from, to, false, jumps}), State::NotKnown));
    places = MiniPatrols();
    places.baseAt[static_cast<size_t>(from)] = -1;
    CHECK(fl::FindWaypoints(Mini().universe, places, {from, to, false, jumps}).state == State::Ready);
    CHECK(none(fl::FindWaypoints(Mini().universe, places, {from, to, true, jumps}), State::NotKnown));
    CHECK(none(fl::FindWaypoints(Mini().universe, fl::PatrolMap(), {from, to, false, jumps}), State::NotKnown));
}

// The game marks the first point only, and only in its own system: behind the pilot it would mark nothing at all.
TEST(waypoints_begin_in_the_system_the_pilot_is_in)
{
    const std::vector<int> jumps = {Jump("Aa01_to_Bb01"), Jump("Bb01_to_Cc01"), Jump("Cc01_to_Dd01_hole")};
    const auto from = [&jumps](const char* system, bool beginAtFrom) {
        return Find({Base("Aa01_01_Base"), Base("Dd01_01_Base"), beginAtFrom, jumps, fl::CreateId(system)});
    };
    const struct { const char *system, *names; size_t behind; } kExpected[] = {
        {"Aa01", "Aa01_to_Bb01 Bb01_to_Cc01 Cc01_to_Dd01_hole Dd01_docking_ring", 0},
        {"bb01", "Bb01_to_Cc01 Cc01_to_Dd01_hole Dd01_docking_ring", 1},
        {"Cc01", "Cc01_to_Dd01_hole Dd01_docking_ring", 2},
        {"Dd01", "Dd01_docking_ring", 3}};
    for (const auto& expected : kExpected) {
        const fl::WaypointList list = from(expected.system, false);
        CHECK(list.state == State::Ready);
        CHECK_EQ(Names(list), std::string(expected.names));
        CHECK_EQ(list.behind, expected.behind);
        CHECK(!list.points.empty() && list.points[0].system == fl::CreateId(expected.system));
    }
    const auto nowhere = [](const fl::WaypointList& list) { return list.state == State::Elsewhere && list.points.empty() && list.names.empty(); };
    CHECK(nowhere(from("Ee01", false)));
    CHECK(nowhere(from("a system of another mod", false)));
    // The cargo has yet to be fetched: from any other system there is nothing to begin with, also from one on the way, unless the way there is given.
    CHECK_EQ(Names(from("Aa01", true)), std::string("Aa01_docking_ring Aa01_to_Bb01 Bb01_to_Cc01 Cc01_to_Dd01_hole Dd01_docking_ring"));
    CHECK(nowhere(from("Bb01", true)));
    CHECK(nowhere(from("Ee01", true)));

    // A quiet way can come through a system twice, to go round a patrol there. That is not cut off.
    const std::vector<int> round = {Jump("Aa01_to_Bb01"), Jump("Bb01_to_Aa01"), Jump("Aa01_to_Bb01")};
    CHECK_EQ(Names(Find({Base("Aa01_01_Base"), Base("Bb01_01_Base"), false, round, fl::CreateId("Aa01")})).find("Aa01_to_Bb01 Bb01_to_Aa01 Aa01_to_Bb01 "), size_t{0});
    CHECK_EQ(Names(Find({Base("Aa01_01_Base"), Base("Bb01_01_Base"), false, round, fl::CreateId("Bb01")})).find("Bb01_to_Aa01 Aa01_to_Bb01 "), size_t{0});

    // Where a point behind the pilot is does not matter any more; one ahead does.
    fl::PatrolMap places = MiniPatrols();
    places.leaveAt[static_cast<size_t>(jumps[1])] = -1;
    const auto with = [&](const char* system) { return fl::FindWaypoints(Mini().universe, places, {Base("Aa01_01_Base"), Base("Dd01_01_Base"), false, jumps, fl::CreateId(system)}); };
    CHECK(with("Cc01").state == State::Ready);
    CHECK(with("Bb01").state == State::NotKnown);
}

// The cargo has yet to be fetched from another system: the way there comes first.
TEST(waypoints_lead_to_where_the_way_begins_first)
{
    const std::vector<int> jumps = {Jump("Aa01_to_Bb01"), Jump("Bb01_to_Cc01")};
    const auto from = [&jumps](const char* system, std::vector<int> before, bool beginAtFrom = true) {
        return Find({Base("Aa01_01_Base"), Base("Cc01_01_Base"), beginAtFrom, jumps, fl::CreateId(system), std::move(before)});
    };
    const std::string way = "Aa01_docking_ring Aa01_to_Bb01 Bb01_to_Cc01 Cc01_01";
    fl::WaypointList list = from("bb01", {Jump("Bb01_to_Aa01")});  // which the way comes through later
    CHECK(list.state == State::Ready);
    CHECK_EQ(Names(list), "Bb01_to_Aa01 " + way);
    CHECK_EQ(list.points.size(), 5u);
    CHECK(!list.points.empty() && list.points[0].system == fl::CreateId("Bb01") && list.points[0].object == fl::CreateId("Bb01_to_Aa01"));
    CHECK_EQ(list.behind, size_t{0});
    CHECK_EQ(Names(from("Dd01", {Jump("Dd01_to_Cc01_hole"), Jump("Cc01_to_Aa01_hole")})), "Dd01_to_Cc01_hole Cc01_to_Aa01_hole " + way);

    // It is as whole as the rest, or there is none.
    const auto none = [](const fl::WaypointList& of, State state) { return of.state == state && of.points.empty() && of.names.empty(); };
    CHECK(none(from("Dd01", {Jump("Bb01_to_Aa01")}), State::NoWay));                               // it begins in another system than the pilot's
    CHECK(none(from("Dd01", {Jump("Dd01_to_Cc01_hole")}), State::NoWay));                          // ends short of the base's
    CHECK(none(from("Dd01", {Jump("Dd01_to_Cc01_hole"), Jump("Bb01_to_Aa01")}), State::NoWay));    // has a gap
    CHECK(none(from("Dd01", {-1}), State::NoWay));
    CHECK(none(from("Dd01", {100000}), State::NoWay));
    fl::PatrolMap places = MiniPatrols();
    places.leaveAt[static_cast<size_t>(Jump("Bb01_to_Aa01"))] = -1;
    CHECK(none(fl::FindWaypoints(Mini().universe, places, {Base("Aa01_01_Base"), Base("Cc01_01_Base"), true, jumps, fl::CreateId("Bb01"), {Jump("Bb01_to_Aa01")}}), State::NotKnown));

    // Where it is not needed it is not in it.
    CHECK_EQ(Names(from("Aa01", {Jump("Bb01_to_Aa01")})), way);
    CHECK_EQ(Names(from("Bb01", {Jump("Bb01_to_Aa01")}, false)), std::string("Bb01_to_Cc01 Cc01_01"));
    CHECK(none(from("Dd01", {Jump("Dd01_to_Cc01_hole"), Jump("Cc01_to_Aa01_hole")}, false), State::Elsewhere));

    // It counts towards what the game takes.
    std::vector<int> before;
    for (size_t i = 0; i < fl::kMostWaypoints - 5; ++i)
        before.push_back(Jump(i % 2 == 0 ? "Bb01_to_Aa01" : "Aa01_to_Bb01"));
    CHECK_EQ(before.size() % 2, size_t{1});
    CHECK_EQ(from("Bb01", before).points.size(), size_t{97});
    before.insert(before.end(), {Jump("Aa01_to_Bb01"), Jump("Bb01_to_Aa01")});
    CHECK(none(from("Bb01", before), State::TooMany));
}

TEST(waypoints_the_way_there_is_the_shortest_one_under_the_rules)
{
    const auto there = [](const char* from, const char* to, const fl::JumpFilter& filter) {
        std::string names;
        for (const int jump : fl::JumpsThere(Mini().universe, System(from), System(to), filter))
            names += (names.empty() ? "" : " ") + Mini().universe.jumps[static_cast<size_t>(jump)].nickname;
        return names;
    };
    const size_t count = Mini().universe.jumps.size();
    fl::JumpFilter filter;
    CHECK_EQ(there("Bb01", "Aa01", filter), std::string("Bb01_to_Aa01"));
    CHECK_EQ(there("Dd01", "Aa01", filter), std::string("Dd01_to_Cc01_hole Cc01_to_Aa01_hole"));
    CHECK_EQ(there("Aa01", "Aa01", filter), std::string());
    CHECK_EQ(there("no such system", "Aa01", filter), std::string());
    filter.gatesOnly = true;
    CHECK_EQ(there("Cc01", "Aa01", filter), std::string("Cc01_to_Bb01 Bb01_to_Aa01"));
    CHECK_EQ(there("Dd01", "Aa01", filter), std::string());
    filter.gatesOnly = false;
    std::vector<char> closed(count, 0);
    closed[static_cast<size_t>(Jump("Cc01_to_Aa01_hole"))] = 1;
    filter.closed = &closed;
    filter.avoidLocked = true;
    CHECK_EQ(there("Cc01", "Aa01", filter), std::string("Cc01_to_Bb01 Bb01_to_Aa01"));
    fl::Known known;
    known.jumps.assign(count, 1);
    known.jumps[static_cast<size_t>(Jump("Bb01_to_Aa01"))] = 0;
    filter.known = &known;
    CHECK_EQ(there("Cc01", "Aa01", filter), std::string());
    filter.avoidLocked = false;
    CHECK_EQ(there("Cc01", "Aa01", filter), std::string("Cc01_to_Aa01_hole"));

    // A gate and a hole side by side: the gate, wherever in the files it is, unless it is closed.
    fl::Universe two;
    two.systems.resize(2);
    for (const fl::JumpKind kind : {fl::JumpKind::Other, fl::JumpKind::Hole, fl::JumpKind::Gate, fl::JumpKind::Gate}) {
        fl::Jump jump;
        jump.from = 0;
        jump.to = 1;
        jump.kind = kind;
        two.jumps.push_back(jump);
    }
    closed = {0, 0, 1, 0};
    filter = fl::JumpFilter();
    CHECK(fl::JumpsThere(two, 0, 1, filter) == std::vector<int>{2});
    filter.avoidLocked = true;
    filter.closed = &closed;
    CHECK(fl::JumpsThere(two, 0, 1, filter) == std::vector<int>{3});
    closed[3] = 1;
    CHECK(fl::JumpsThere(two, 0, 1, filter) == std::vector<int>{1});
    CHECK(fl::JumpsThere(two, 1, 0, filter).empty());
}

TEST(waypoints_98_fit_and_no_more)
{
    std::vector<int> jumps;
    for (int i = 0; i < 48; ++i) {
        jumps.push_back(Jump("Aa01_to_Bb01"));
        jumps.push_back(Jump("Bb01_to_Aa01"));
    }
    jumps.push_back(Jump("Aa01_to_Bb01"));
    const int from = Base("Aa01_01_Base"), to = Base("Bb01_01_Base");
    const fl::WaypointList most = Find({from, to, false, jumps});
    CHECK(most.state == State::Ready);
    CHECK_EQ(most.points.size(), 98u);
    CHECK_EQ(fl::WaypointsPacket(most.points).size(), 12u + 20u * 99u);
    const fl::WaypointList more = Find({from, to, true, jumps});
    CHECK(more.state == State::TooMany && more.points.empty());
    CHECK(fl::WaypointsPacket(std::vector<fl::Waypoint>(99)).empty());
}

TEST(waypoints_as_the_game_reads_them)
{
    const std::vector<fl::Waypoint> points = {{1.5f, -2.0f, 3.0f, 111u, 222u}, {4.0f, 5.0f, -6.25f, 333u, 444u}};
    const std::vector<unsigned char> bytes = fl::WaypointsPacket(points);
    CHECK_EQ(bytes.size(), 12u + 3u * 20u);
    CHECK_EQ(At<int>(bytes, 0), 0);
    CHECK_EQ(At<int>(bytes, 4), 3);
    CHECK_EQ(At<int>(bytes, 8), 0);  // a way was found
    CHECK_EQ(At<float>(bytes, 12), 1.5f);
    CHECK_EQ(At<float>(bytes, 16), -2.0f);
    CHECK_EQ(At<float>(bytes, 20), 3.0f);
    CHECK_EQ(At<unsigned>(bytes, 24), 111u);
    CHECK_EQ(At<unsigned>(bytes, 28), 222u);
    CHECK_EQ(At<unsigned>(bytes, 44), 333u);
    // The last one again, as a bare point.
    CHECK_EQ(At<float>(bytes, 52), 4.0f);
    CHECK_EQ(At<float>(bytes, 60), -6.25f);
    CHECK_EQ(At<unsigned>(bytes, 64), 0u);
    CHECK_EQ(At<unsigned>(bytes, 68), 444u);
    CHECK(fl::WaypointsPacket({}) == std::vector<unsigned char>(12, 0));
}

TEST(waypoints_jump_between_is_the_kind_that_is_drawn_and_one_that_is_open)
{
    fl::Universe universe;
    universe.systems.resize(2);
    universe.jumps = {{"hole", 0, 1, fl::JumpKind::Hole}, {"first", 0, 1, fl::JumpKind::Gate}, {"second", 0, 1, fl::JumpKind::Gate}, {"back", 1, 0, fl::JumpKind::Gate}};
    CHECK_EQ(fl::JumpBetween(universe, 0, 1, fl::JumpKind::Gate, nullptr, nullptr), 1);
    CHECK_EQ(fl::JumpBetween(universe, 0, 1, fl::JumpKind::Hole, nullptr, nullptr), 0);
    CHECK_EQ(fl::JumpBetween(universe, 1, 0, fl::JumpKind::Hole, nullptr, nullptr), -1);
    const std::vector<char> closed = {0, 1, 0, 0}, all = {1, 1, 1, 1}, another = {1};
    CHECK_EQ(fl::JumpBetween(universe, 0, 1, fl::JumpKind::Gate, nullptr, &closed), 2);
    CHECK_EQ(fl::JumpBetween(universe, 0, 1, fl::JumpKind::Gate, nullptr, &all), 1);
    CHECK_EQ(fl::JumpBetween(universe, 0, 1, fl::JumpKind::Gate, nullptr, &another), 1);
    fl::Known known;
    known.jumps = {1, 0, 1, 1};
    CHECK_EQ(fl::JumpBetween(universe, 0, 1, fl::JumpKind::Gate, &known, nullptr), 2);
}

TEST(waypoints_the_storys_own_way_is_read_from_a_save)
{
    CHECK(fl::StoryPathWaiting("[Player]\nrank = 3\n[mPlayer]\n[MissionState]\nmission_accepted = 0\nnnpath = 7, 7, -1.0, 0.0, 2.0, Dock_Ring_Aa01, 12\n"));
    CHECK(!fl::StoryPathWaiting("[Player]\nnnpath = 7\n[MissionState]\nmission_accepted = 0\n"));
    CHECK(!fl::StoryPathWaiting(""));
}

// --- the game ------------------------------------------------------------------------------------------

namespace {

std::vector<std::string> g_said;
int Said(const std::string& part)
{
    int count = 0;
    for (const std::string& line : g_said)
        count += line.find(part) != std::string::npos ? 1 : 0;
    return count;
}
const char* Place(const void*, char* buffer, size_t size)
{
    std::snprintf(buffer, size, "somewhere");
    return buffer;
}
const tv::live::Outside kOutside = {[](const char* text) { g_said.push_back(text); }, [](uint32_t) { return std::string(); }, &Place};

// The stand-in game with a pilot docked at a base and no mission.
class Playing {
public:
    explicit Playing(const char* folder = TV_FAKE_GAME) : folder_(folder)
    {
        common_ = LoadLibraryA((folder_ + "/common.dll").c_str());
        CHECK(common_ != nullptr);
        Start();
        g_said.clear();
    }
    ~Playing()
    {
        SetMultiPlayer(false);
        Stop();
        if (common_ != nullptr) FreeLibrary(common_);
    }
    Playing(const Playing&) = delete;
    Playing& operator=(const Playing&) = delete;
    void Start()
    {
        server_ = LoadLibraryA((folder_ + "/server.dll").c_str());
        CHECK(server_ != nullptr);
        game = reinterpret_cast<FakeGameState_t>(GetProcAddress(server_, "FakeGameState"))();
        *game = FakeGame{};
        game->pilotThere = true;
        game->system = 11;
        game->base = 22;
    }
    void Stop()
    {
        if (server_ != nullptr) FreeLibrary(server_);
        server_ = nullptr;
        game = nullptr;
    }
    void SetMultiPlayer(bool on) const { reinterpret_cast<void(__cdecl*)(bool)>(GetProcAddress(common_, "?SetMultiPlayer@@YAX_N@Z"))(on); }
    HMODULE Server() const { return server_; }
    FakeGame* game = nullptr;

private:
    std::string folder_;
    HMODULE common_ = nullptr, server_ = nullptr;
};

const std::vector<fl::Waypoint> kPoints = {{1.0f, 2.0f, 3.0f, 101u, 201u}, {4.0f, 5.0f, 6.0f, 102u, 202u}};
const std::vector<std::string> kNames = {"gate", "base"};

}  // namespace

// The names in the table are what they are said to be, and the stand-in, built from the same declarations, exports them.
TEST(waypoints_functions_are_found_by_their_names)
{
    const Playing playing;
    tv::live::WaypointsApi api;
    const char* const missing = tv::live::FindWaypointsFunctions(playing.Server(), &api);
    CHECK_EQ(std::string(missing != nullptr ? missing : ""), std::string());
    CHECK(api.singlePlayer != nullptr && api.getSystem != nullptr && api.getBase != nullptr && api.getMsnId != nullptr && api.returnBestPath != nullptr);
    using UnDecorate_t = DWORD(WINAPI*)(PCSTR, PSTR, DWORD, DWORD);
    const auto undecorate = reinterpret_cast<UnDecorate_t>(GetProcAddress(LoadLibraryA("dbghelp.dll"), "UnDecorateSymbolName"));
    CHECK(undecorate != nullptr);
    for (int i = 0; undecorate != nullptr && i < tv::live::kWaypointsFunctionCount; ++i) {
        const tv::live::WaypointsFunction& function = tv::live::kWaypointsFunctions[i];
        char plain[512] = "";
        CHECK(undecorate(function.exportName, plain, sizeof(plain), 0) != 0);
        CHECK_EQ(std::string(plain), std::string(function.signature));
    }
}

TEST(waypoints_are_handed_over_and_taken_out_again)
{
    const Playing playing;
    FakeGame& game = *playing.game;
    game.lastAskedFor = 999;
    Waypoints waypoints(kOutside);
    waypoints.Look(1000);
    CHECK(waypoints.GetState() == Game::Ready && !waypoints.Ours());
    CHECK_EQ(waypoints.DockedAt(), 22u);
    CHECK_EQ(game.pathCalls, 0);  // looking changes nothing
    // What is not its own is left alone.
    CHECK(waypoints.Empty() == Waypoints::Answer::NothingOfOurs);
    CHECK_EQ(game.pathCalls, 0);

    CHECK(waypoints.Set(kPoints, kNames) == Waypoints::Answer::Set);
    CHECK(waypoints.Ours());
    CHECK_EQ(game.pathCalls, 1);
    CHECK_EQ(game.waypointCount, 3);
    CHECK_EQ(game.waypoints[0].object, 101u);
    CHECK_EQ(game.waypoints[1].object, 102u);  // the end keeps its object, whatever the game makes of the spare one
    CHECK_EQ(game.waypoints[1].system, 202u);
    CHECK_EQ(game.waypoints[2].object, 999u);
    CHECK_EQ(game.waypoints[2].x, 4.0f);
    CHECK_EQ(Said("waypoints: 2 handed to the game: gate, base"), 1);

    CHECK(waypoints.Empty() == Waypoints::Answer::Emptied);
    CHECK(!waypoints.Ours());
    CHECK_EQ(game.pathCalls, 2);
    CHECK_EQ(game.waypointCount, 0);
    CHECK_EQ(game.badCalls, 0);
    CHECK_EQ(g_said.size(), 2u);
}

TEST(waypoints_are_not_handed_over_where_the_game_would_not_take_them)
{
    Playing playing;
    Waypoints waypoints(kOutside);
    const auto stands = [&waypoints](Game state) {
        static uint64_t now = 100000;
        waypoints.Look(now += 1000);
        return waypoints.GetState() == state && waypoints.Set(kPoints, kNames) == Waypoints::Answer::NotSet && waypoints.GetState() == state && !waypoints.Ours();
    };
    playing.game->mission = 6;
    CHECK(stands(Game::Mission));
    CHECK_EQ(Said("waypoints: not set: mission 6 is active"), 1);
    playing.game->mission = 0;
    playing.SetMultiPlayer(true);
    CHECK(stands(Game::OtherPlayers));
    playing.SetMultiPlayer(false);
    playing.game->pilotThere = false;
    CHECK(stands(Game::Nobody));
    CHECK_EQ(playing.game->pathCalls, 0);
    playing.Stop();
    CHECK(stands(Game::Nobody));
    playing.Start();
    // Every one of these passes.
    CHECK(waypoints.Set(kPoints, kNames) == Waypoints::Answer::Set);
    CHECK(waypoints.Set({}, {}) == Waypoints::Answer::NotSet);
    CHECK(waypoints.Set(std::vector<fl::Waypoint>(99), {}) == Waypoints::Answer::NotSet);
    CHECK_EQ(playing.game->pathCalls, 1);
    CHECK_EQ(playing.game->badCalls, 0);
}

// The game has let go of the list by then, and the player may have made one of their own: that is not emptied.
TEST(waypoints_are_forgotten_when_a_game_is_loaded_or_a_mission_begins)
{
    Playing playing;
    Waypoints waypoints(kOutside);
    uint64_t now = 1000;
    for (const char* const what : {"a mission", "no pilot", "server.dll unloaded", "other players"}) {
        CHECK(waypoints.Set(kPoints, kNames) == Waypoints::Answer::Set);
        if (what[0] == 'a') playing.game->mission = 14;
        if (what[0] == 'n') playing.game->pilotThere = false;
        if (what[0] == 's') playing.Stop();
        if (what[0] == 'o') playing.SetMultiPlayer(true);
        waypoints.Look(++now);  // in the very next frame, not a quarter of a second later
        CHECK(!waypoints.Ours());
        if (what[0] == 's') playing.Start();
        playing.SetMultiPlayer(false);
        playing.game->mission = 0;
        playing.game->pilotThere = true;
        const int calls = playing.game->pathCalls;
        CHECK(waypoints.Empty() == Waypoints::Answer::NothingOfOurs);
        CHECK_EQ(playing.game->pathCalls, calls);
    }
    // Nobody has looked in between.
    CHECK(waypoints.Set(kPoints, kNames) == Waypoints::Answer::Set);
    playing.game->mission = 14;
    CHECK(waypoints.Empty() == Waypoints::Answer::NothingOfOurs);
    CHECK_EQ(playing.game->badCalls, 0);
}

// Loaded so fast that no frame was without a pilot: they are where nobody flies to in one frame, and the list is not ours any more.
TEST(waypoints_are_forgotten_when_the_pilot_is_where_they_cannot_have_flown)
{
    Playing playing;
    FakeGame& game = *playing.game;
    struct Place { unsigned system, base; };
    const struct { Place before, after; bool ours; } kExpected[] = {
        {{11, 22}, {11, 22}, true},   // nothing has happened
        {{11, 22}, {11, 0}, true},    // taken off
        {{11, 0}, {12, 0}, true},     // jumped
        {{12, 0}, {12, 44}, true},    // docked
        {{11, 22}, {11, 33}, false},  // from one base to the next, and not through space
        {{11, 22}, {12, 33}, false},
        {{11, 22}, {12, 0}, false},   // a base is left into its own system
        {{11, 0}, {12, 33}, false},   // and reached from it
    };
    for (const bool looked : {true, false})
        for (const auto& expected : kExpected) {
            Waypoints waypoints(kOutside);
            g_said.clear();
            game.system = expected.before.system;
            game.base = expected.before.base;
            CHECK(waypoints.Set(kPoints, kNames) == Waypoints::Answer::Set);
            game.system = expected.after.system;
            game.base = expected.after.base;
            const int calls = game.pathCalls;
            if (looked) {
                waypoints.Look(1);
                CHECK_EQ(waypoints.Ours(), expected.ours);
                CHECK_EQ(waypoints.System(), expected.after.system);
                CHECK_EQ(waypoints.DockedAt(), expected.after.base);
            }
            CHECK(waypoints.Empty() == (expected.ours ? Waypoints::Answer::Emptied : Waypoints::Answer::NothingOfOurs));
            CHECK_EQ(game.pathCalls, calls + (expected.ours ? 1 : 0));
            CHECK_EQ(Said("not counted as ours any more: another game has been loaded"), expected.ours ? 0 : 1);
        }
    CHECK_EQ(game.badCalls, 0);
}

// One line in the log says why, so that it can be read there afterwards whether a load was seen.
TEST(waypoints_the_log_says_why_they_are_not_ours_any_more)
{
    Playing playing;
    Waypoints waypoints(kOutside);
    CHECK(waypoints.Set(kPoints, kNames) == Waypoints::Answer::Set);
    playing.game->pilotThere = false;
    waypoints.Look(1);
    waypoints.Look(1000);
    CHECK_EQ(Said("waypoints: those in the game are not counted as ours any more: no pilot is in the game"), 1);
    playing.game->pilotThere = true;
    CHECK(waypoints.Set(kPoints, kNames) == Waypoints::Answer::Set);
    playing.game->mission = 14;
    waypoints.Look(2000);
    CHECK_EQ(Said("waypoints: those in the game are not counted as ours any more: mission 14 is active"), 1);
    playing.game->mission = 0;
    CHECK(waypoints.Set(kPoints, kNames) == Waypoints::Answer::Set && waypoints.Empty() == Waypoints::Answer::Emptied);
    waypoints.Look(3000);
    CHECK_EQ(Said("not counted as ours"), 2);  // taken out by the player: nothing to say
}

TEST(waypoints_are_off_for_good_after_a_fault_or_a_refusal)
{
    for (const char* const function : {"SinglePlayer", "GetSystem", "GetBase", "GetMsnID", "ReturnBestPath", ""}) {
        const Playing playing;
        FakeGame& game = *playing.game;
        Waypoints waypoints(kOutside);
        strcpy_s(game.faultIn, function);
        game.pathResult = function[0] == '\0' ? -4 : 0;
        CHECK(waypoints.Set(kPoints, kNames) == Waypoints::Answer::NotSet);
        CHECK(waypoints.GetState() == Game::Off && !waypoints.Ours());
        CHECK_EQ(Said("waypoints: off for this session: "), 1);
        CHECK_EQ(Said(function[0] == '\0' ? "ReturnBestPath gave -4" : std::string("fault 0xC0000005 at somewhere in pub::") + (function[0] == 'S' ? "" : "Player::") + function), 1);
        strcpy_s(game.faultIn, "");
        game.pathResult = 0;
        const int calls = game.calls;
        waypoints.Look(1000000);
        CHECK(waypoints.Set(kPoints, kNames) == Waypoints::Answer::NotSet && waypoints.Empty() == Waypoints::Answer::NothingOfOurs);
        CHECK(waypoints.GetState() == Game::Off);
        CHECK_EQ(game.calls, calls);  // it is not touched again
    }
}

TEST(waypoints_a_game_without_the_function_is_not_called_at_all)
{
    const Playing playing(TV_FAKE_GAME_SHORT);
    Waypoints waypoints(kOutside);
    waypoints.Look(1000);
    waypoints.Look(2000);
    CHECK(waypoints.GetState() == Game::NotOffered);
    CHECK(waypoints.Set(kPoints, kNames) == Waypoints::Answer::NotSet);
    CHECK_EQ(Said("waypoints: not set: this version of the game does not offer them"), 1);
    CHECK_EQ(playing.game->calls, 0);
    CHECK_EQ(Said("does not offer them: server.dll has no '?ReturnBestPath@Player@pub@@YAHIPAEH@Z'"), 1);
}

TEST(waypoints_the_game_is_asked_four_times_a_second_at_most_while_nothing_of_ours_is_in_it)
{
    const Playing playing;
    Waypoints waypoints(kOutside);
    for (uint64_t now = 1000; now < 2000; now += 10)
        waypoints.Look(now);
    CHECK_EQ(playing.game->singlePlayerCalls, 4);
}

// What the plugin does with it in each frame.
TEST(waypoints_the_game_is_left_alone_until_the_button_is_there_and_if_it_is_switched_off)
{
    const Playing playing;
    FakeGame& game = *playing.game;
    tv::live::GameWaypoints page;
    tv::live::WaypointsAsAtTheStart();
    tv::live::WaypointsFrame(&page);
    CHECK_EQ(game.calls, 0);
    page.list.points = kPoints;
    page.list.names = kNames;
    page.shown = true;
    tv::g_cfg.waypoints = false;
    page.wish = tv::live::GameWaypoints::Wish::Set;
    tv::live::WaypointsFrame(&page);
    CHECK_EQ(game.calls, 0);

    tv::g_cfg = tv::Config();
    page.wish = tv::live::GameWaypoints::Wish::Nothing;
    tv::live::WaypointsFrame(&page);
    CHECK(page.state == Game::Ready && !page.ours && !page.shown);
    CHECK_EQ(page.dockedAt, 22u);
    CHECK_EQ(page.system, 11u);
    page.wish = tv::live::GameWaypoints::Wish::Set;
    tv::live::WaypointsFrame(&page);
    CHECK(page.answer == tv::live::GameWaypoints::Answer::Set && page.count == 2 && page.ours);
    CHECK_EQ(game.waypointCount, 3);
    tv::live::WaypointsFrame(&page);  // the window is closed: it is still seen when the game lets go of them
    CHECK(page.ours);
    game.mission = 3;
    tv::live::WaypointsFrame(&page);
    CHECK(!page.ours);
    game.mission = 0;
    const int calls = game.calls;
    tv::live::WaypointsFrame(&page);
    CHECK_EQ(game.calls, calls);

    page.wish = tv::live::GameWaypoints::Wish::Set;
    tv::live::WaypointsFrame(&page);
    page.wish = tv::live::GameWaypoints::Wish::Empty;
    tv::live::WaypointsFrame(&page);
    CHECK(page.answer == tv::live::GameWaypoints::Answer::Emptied && !page.ours);
    CHECK_EQ(game.waypointCount, 0);
    CHECK_EQ(game.pathCalls, 3);
    CHECK_EQ(game.badCalls, 0);
    tv::live::WaypointsAsAtTheStart();
}

// The same names in the real file, which is only read as a file: no code of the game runs.
TEST(waypoints_the_games_own_file_holds_every_name)
{
    const char* const install = std::getenv("FLHDE_DIR");
    if (install == nullptr) {
        testing::Skip("FLHDE_DIR is not set");
        return;
    }
    std::ifstream in(std::string(install) + "\\EXE\\server.dll", std::ios::binary);
    const std::string file{std::istreambuf_iterator<char>(in), std::istreambuf_iterator<char>()};
    CHECK(file.size() > 100000);
    for (int i = 0; i < tv::live::kWaypointsFunctionCount; ++i)
        CHECK(file.find(std::string(1, '\0') + tv::live::kWaypointsFunctions[i].exportName + std::string(1, '\0')) != std::string::npos);
}
