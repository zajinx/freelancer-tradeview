#include "testing.h"

#include "fixture_install.h"
#include "fldata/universe.h"

#include <algorithm>

namespace {

namespace fs = std::filesystem;

bool SameFile(const fs::path& a, const fs::path& b)
{
    std::error_code ec;
    return fs::exists(a, ec) && fs::exists(b, ec) && fs::equivalent(a, b, ec);
}

fl::GameFiles Files()
{
    fl::GameFiles files;
    std::string error;
    fl::LocateGameFiles(MiniExe(), &files, &error);
    return files;
}

fl::Universe Loaded()
{
    fl::Universe universe;
    std::string error;
    fl::LoadUniverse(Files(), &universe, &error);
    return universe;
}

const fl::Jump* FindJump(const fl::Universe& universe, const char* nickname)
{
    for (const fl::Jump& jump : universe.jumps)
        if (jump.nickname == nickname)
            return &jump;
    return nullptr;
}

bool Warned(const fl::Universe& universe, const char* text)
{
    return std::any_of(universe.warnings.begin(), universe.warnings.end(),
                       [text](const std::string& w) { return w.find(text) != std::string::npos; });
}

}  // namespace

// --- finding the files ------------------------------------------------------------------------
TEST(gamefiles_follow_freelancer_ini)
{
    fl::GameFiles files;
    std::string error;
    CHECK(fl::LocateGameFiles(MiniExe(), &files, &error));
    CHECK_EQ(error, std::string());
    CHECK(SameFile(files.dataDir, MiniInstall() / "DATA"));
    CHECK(SameFile(files.initialWorld, MiniInstall() / "DATA" / "InitialWorld.ini"));
    CHECK_EQ(files.universe.size(), size_t(1));
    CHECK_EQ(files.solar.size(), size_t(1));
    CHECK_EQ(files.equipment.size(), size_t(2));
    CHECK_EQ(files.ships.size(), size_t(1));
    CHECK_EQ(files.goods.size(), size_t(1));
    CHECK_EQ(files.markets.size(), size_t(3));
    if (files.universe.size() == 1)
        CHECK(SameFile(files.universe[0], MiniInstall() / "DATA" / "universe" / "universe.ini"));
    if (files.markets.size() == 3) {
        // In the order freelancer.ini lists them.
        CHECK_EQ(files.markets[0].filename().string(), std::string("market_misc.ini"));
        CHECK_EQ(files.markets[2].filename().string(), std::string("market_commodities.ini"));
    }
}

TEST(gamefiles_resource_dlls_start_with_resources_dll)
{
    const fl::GameFiles files = Files();
    CHECK_EQ(files.resourceDlls.size(), size_t(4));
    if (files.resourceDlls.size() == 4) {
        CHECK_EQ(files.resourceDlls[0].filename().string(), std::string("resources.dll"));
        CHECK_EQ(files.resourceDlls[1].filename().string(), std::string("Names.dll"));
        CHECK_EQ(files.resourceDlls[2].filename().string(), std::string("Cards.dll"));
        CHECK_EQ(files.resourceDlls[3].filename().string(), std::string("Missing.dll"));
        CHECK(SameFile(files.resourceDlls[1], MiniExe() / "Names.dll"));
    }
}

TEST(gamefiles_a_folder_without_freelancer_ini_is_refused)
{
    fl::GameFiles files;
    std::string error;
    CHECK(!fl::LocateGameFiles(MiniInstall() / "DATA", &files, &error));
    CHECK(error.find("freelancer.ini") != std::string::npos);
}

// --- systems, bases, jumps ----------------------------------------------------------------------
TEST(universe_lists_systems_and_bases)
{
    fl::Universe universe;
    std::string error;
    CHECK(fl::LoadUniverse(Files(), &universe, &error));
    CHECK_EQ(error, std::string());
    CHECK_EQ(universe.systems.size(), size_t(5));
    CHECK_EQ(universe.bases.size(), size_t(7));
    if (universe.systems.size() == 5) {
        CHECK_EQ(universe.systems[0].nickname, std::string("Aa01"));
        CHECK_EQ(universe.systems[0].idsName, 65546u);
        CHECK_EQ(universe.systems[0].idsInfo, 131073u);
        CHECK_NEAR(universe.systems[0].mapX, 1.0, 0.0);
        CHECK_NEAR(universe.systems[0].mapY, 2.0, 0.0);
        CHECK_EQ(universe.systems[4].nickname, std::string("Ee01"));
        // How the game's own map treats them: as the file says, and 0 where it says nothing.
        CHECK_EQ(universe.systems[0].visit, 1);
        CHECK_EQ(universe.systems[1].visit, 0);
        CHECK_EQ(universe.systems[4].visit, 128);
    }
    if (universe.bases.size() == 7) {
        CHECK_EQ(universe.bases[1].nickname, std::string("Bb01_01_Base"));
        CHECK_EQ(universe.bases[1].idsName, 65538u);
        CHECK_EQ(universe.bases[1].system, 1);
        CHECK_EQ(universe.bases[2].system, 2);  // "CC01" in the file, "Cc01" in the system list
    }
}

TEST(universe_lookups_ignore_case)
{
    const fl::Universe universe = Loaded();
    CHECK_EQ(universe.FindSystem("aa01"), 0);
    CHECK_EQ(universe.FindSystem("DD01"), 3);
    CHECK_EQ(universe.FindSystem("Zz99"), -1);
    CHECK_EQ(universe.FindBase("dd01_01_base"), 3);
    CHECK_EQ(universe.FindBase("nowhere"), -1);
}

TEST(universe_a_base_in_an_unknown_system_is_left_out_with_a_warning)
{
    const fl::Universe universe = Loaded();
    CHECK_EQ(universe.FindBase("Lost_Base"), -1);
    CHECK(Warned(universe, "Lost_Base"));
}

TEST(universe_every_object_with_a_destination_is_a_jump)
{
    const fl::Universe universe = Loaded();
    CHECK_EQ(universe.jumps.size(), size_t(10));
    const fl::Jump* gate = FindJump(universe, "Aa01_to_Bb01");
    CHECK(gate != nullptr);
    if (gate != nullptr) {
        CHECK_EQ(gate->from, 0);
        CHECK_EQ(gate->to, 1);
        CHECK_EQ(gate->idsName, 65586u);
    }
    CHECK(FindJump(universe, "Aa01_01") == nullptr);                 // a planet
    CHECK(FindJump(universe, "Aa01_Trade_Lane_Ring_1") == nullptr);  // a trade lane ring
}

TEST(universe_jump_kind_comes_from_the_archetype)
{
    const fl::Universe universe = Loaded();
    const fl::Jump* gate = FindJump(universe, "Bb01_to_Cc01");
    const fl::Jump* hole = FindJump(universe, "Cc01_to_Dd01_hole");
    const fl::Jump* orange = FindJump(universe, "Aa01_to_Cc01_hole");  // lower-case key, another hole archetype
    const fl::Jump* airlock = FindJump(universe, "Dd01_airlock");
    CHECK(gate != nullptr && gate->kind == fl::JumpKind::Gate);
    CHECK(hole != nullptr && hole->kind == fl::JumpKind::Hole);
    CHECK(orange != nullptr && orange->kind == fl::JumpKind::Hole);
    CHECK(airlock != nullptr && airlock->kind == fl::JumpKind::Gate);
}

TEST(universe_locked_gates_are_found_by_their_hashed_name)
{
    const fl::Universe universe = Loaded();
    const fl::Jump* there = FindJump(universe, "Aa01_to_Cc01_hole");
    const fl::Jump* back = FindJump(universe, "Cc01_to_Aa01_hole");
    const fl::Jump* open = FindJump(universe, "Cc01_to_Dd01_hole");
    CHECK(there != nullptr && there->locked);
    CHECK(back != nullptr && back->locked);
    CHECK(open != nullptr && !open->locked);
    int locked = 0;
    for (const fl::Jump& jump : universe.jumps)
        locked += jump.locked ? 1 : 0;
    CHECK_EQ(locked, 2);
}

TEST(universe_a_jump_to_an_unknown_system_is_left_out_with_a_warning)
{
    const fl::Universe universe = Loaded();
    CHECK(FindJump(universe, "Cc01_to_nowhere") == nullptr);
    CHECK(Warned(universe, "Cc01_to_nowhere"));
}

TEST(universe_a_base_takes_its_owner_and_infocard_from_its_object)
{
    const fl::Universe universe = Loaded();
    CHECK_EQ(universe.bases.size(), size_t(7));
    if (universe.bases.size() != 7)
        return;
    // Two objects are this base, a planet and its docking ring: the first one counts.
    CHECK_EQ(universe.bases[0].owner, std::string("li_n_grp"));
    CHECK_EQ(universe.bases[0].idsInfo, 131083u);
    // An object in another system names this base too, and is read first: its own system's counts.
    CHECK_EQ(universe.bases[1].owner, std::string("LI_P_GRP"));  // as written
    CHECK_EQ(universe.bases[1].idsInfo, 131085u);
    CHECK_EQ(universe.bases[2].owner, std::string("nobody_grp"));  // whether there is such a faction is not known here
    CHECK_EQ(universe.bases[2].idsInfo, 131091u);
    for (const size_t nobodys : {size_t(3), size_t(6)}) {  // a ring that docks with it, and no object at all: none is the base
        CHECK_EQ(universe.bases[nobodys].owner, std::string());
        CHECK_EQ(universe.bases[nobodys].idsInfo, 0u);
    }
    CHECK_EQ(universe.bases[4].owner, std::string("li_p_grp"));
}

TEST(universe_a_system_lists_the_factions_of_its_zones)
{
    const fl::Universe universe = Loaded();
    CHECK_EQ(universe.systems.size(), size_t(5));
    if (universe.systems.size() != 5)
        return;
    // Lower case, sorted, each once; gd_z_grp mans an object there but flies in no zone.
    CHECK(universe.systems[0].factions == (std::vector<std::string>{"fc_b_grp", "fc_uk_grp", "li_n_grp", "li_p_grp"}));
    CHECK(universe.systems[1].factions == (std::vector<std::string>{"fc_a_grp", "fc_b_grp", "nobody_grp"}));
    CHECK(universe.systems[2].factions == (std::vector<std::string>{"fc_b_grp"}));
    CHECK(universe.systems[3].factions.empty());
}

// --- distances ---------------------------------------------------------------------------------
//   Aa01 ==gate== Bb01 ==gate== Cc01 --hole-- Dd01 ==airlock== Ee01
//     \________locked hole________/
TEST(hops_count_jumps_between_every_pair)
{
    const fl::Universe universe = Loaded();
    const fl::HopTable hops = fl::CountHops(universe, fl::JumpFilter{});
    CHECK_EQ(hops.Systems(), 5);
    CHECK_EQ(hops.Count(0, 0), 0);
    CHECK_EQ(hops.Count(0, 1), 1);
    CHECK_EQ(hops.Count(0, 2), 1);  // through the hole
    CHECK_EQ(hops.Count(0, 3), 2);
    CHECK_EQ(hops.Count(0, 4), 3);
    CHECK_EQ(hops.Count(4, 0), 3);
    CHECK_EQ(hops.Count(1, 3), 2);
}

TEST(hops_gates_only_leaves_out_jump_holes)
{
    const fl::Universe universe = Loaded();
    fl::JumpFilter filter;
    filter.gatesOnly = true;
    const fl::HopTable hops = fl::CountHops(universe, filter);
    CHECK_EQ(hops.Count(0, 2), 2);   // round by Bb01
    CHECK_EQ(hops.Count(0, 3), -1);  // Dd01 is reached only through a hole
    CHECK_EQ(hops.Count(3, 4), 1);   // the airlock counts as a gate
}

TEST(hops_avoiding_locked_connections_takes_the_long_way)
{
    const fl::Universe universe = Loaded();
    fl::JumpFilter filter;
    filter.avoidLocked = true;
    const fl::HopTable hops = fl::CountHops(universe, filter);
    CHECK_EQ(hops.Count(0, 2), 2);
    CHECK_EQ(hops.Count(0, 3), 3);
    CHECK_EQ(hops.Count(2, 3), 1);
}

TEST(hops_out_of_range_systems_are_unreachable)
{
    const fl::HopTable hops = fl::CountHops(Loaded(), fl::JumpFilter{});
    CHECK_EQ(hops.Count(-1, 0), -1);
    CHECK_EQ(hops.Count(0, 5), -1);
}

TEST(path_lists_the_systems_passed_through)
{
    const fl::Universe universe = Loaded();
    CHECK(fl::ShortestPath(universe, 0, 3, fl::JumpFilter{}) == (std::vector<int>{0, 2, 3}));
    fl::JumpFilter noLocked;
    noLocked.avoidLocked = true;
    CHECK(fl::ShortestPath(universe, 0, 3, noLocked) == (std::vector<int>{0, 1, 2, 3}));
    CHECK(fl::ShortestPath(universe, 2, 2, fl::JumpFilter{}) == (std::vector<int>{2}));
    fl::JumpFilter gates;
    gates.gatesOnly = true;
    CHECK(fl::ShortestPath(universe, 0, 3, gates).empty());
}

// --- a player's own list of what is closed ---------------------------------------------------------
namespace {

// One flag for each connection, set for the ones named.
std::vector<char> Closed(const fl::Universe& universe, const std::vector<std::string>& nicknames)
{
    std::vector<char> closed(universe.jumps.size(), 0);
    for (size_t i = 0; i < closed.size(); ++i)
        closed[i] = std::find(nicknames.begin(), nicknames.end(), universe.jumps[i].nickname) != nicknames.end() ? 1 : 0;
    return closed;
}

}  // namespace

TEST(hops_a_players_list_replaces_what_is_locked_at_the_start)
{
    const fl::Universe universe = Loaded();
    fl::JumpFilter filter;
    filter.avoidLocked = true;

    // The hole locked at the start of a game has opened for this player, both ways.
    const std::vector<char> nothing = Closed(universe, {});
    filter.closed = &nothing;
    CHECK_EQ(fl::CountHops(universe, filter).Count(0, 2), 1);
    CHECK(fl::ShortestPath(universe, 0, 3, filter) == (std::vector<int>{0, 2, 3}));

    // For another it has opened, and the hole to Dd01 has closed on the near side.
    const std::vector<char> hole = Closed(universe, {"Cc01_to_Dd01_hole"});
    filter.closed = &hole;
    CHECK_EQ(fl::CountHops(universe, filter).Count(0, 3), -1);
    CHECK_EQ(fl::CountHops(universe, filter).Count(3, 0), 2);  // the way back is not closed
    CHECK(fl::ShortestPath(universe, 0, 3, filter).empty());
}

TEST(hops_a_players_list_counts_only_when_avoiding_what_is_closed)
{
    const fl::Universe universe = Loaded();
    const std::vector<char> hole = Closed(universe, {"Cc01_to_Dd01_hole"});
    fl::JumpFilter filter;
    filter.closed = &hole;
    CHECK_EQ(fl::CountHops(universe, filter).Count(0, 3), 2);
}

TEST(hops_a_list_of_the_wrong_length_is_ignored)
{
    const fl::Universe universe = Loaded();
    fl::JumpFilter filter;
    filter.avoidLocked = true;
    for (const size_t length : {size_t(0), universe.jumps.size() - 1, universe.jumps.size() + 1}) {
        const std::vector<char> wrong(length, 1);
        filter.closed = &wrong;
        CHECK_EQ(fl::CountHops(universe, filter).Count(0, 3), 3);  // round by Bb01, as at the start of a game
    }
}
