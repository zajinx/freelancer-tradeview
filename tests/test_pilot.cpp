#include "testing.h"

#include <windows.h>

#include <chrono>
#include <climits>
#include <fstream>
#include <iterator>

#include "fixture_install.h"
#include "fixture_saves.h"
#include "fldata/flhash.h"
#include "fldata/ini_reader.h"
#include "fldata/pilot.h"

namespace {

namespace fs = std::filesystem;

fl::Pilot Load(const char* name)
{
    fl::Pilot pilot;
    std::string error;
    CHECK(fl::LoadPilot(FixtureSaves() / name, &pilot, &error));
    CHECK_EQ(error, std::string());
    return pilot;
}

fl::Pilot Parse(const std::string& text)
{
    fl::Pilot pilot;
    std::string error;
    CHECK(fl::ParsePilot(text, &pilot, &error));
    return pilot;
}

std::string NameFrom(const std::string& written)
{
    return Parse("[Player]\r\nname = " + written + "\r\n").name;
}

const fl::Index& Mini()
{
    static fl::Index index;
    static bool loaded = false;
    if (!loaded) {
        std::string error;
        loaded = fl::BuildIndex(MiniExe(), &index, &error);
        CHECK(loaded);
    }
    return index;
}

// Whether the connection of that nickname is closed; false (and a failed check) if there is none.
bool Closed(const fl::Situation& situation, const char* jump)
{
    const std::vector<fl::Jump>& jumps = Mini().universe.jumps;
    for (size_t i = 0; i < jumps.size(); ++i)
        if (jumps[i].nickname == jump && i < situation.closedJumps.size())
            return situation.closedJumps[i] != 0;
    testing::Fail(__FILE__, __LINE__, std::string("no flag for the connection ") + jump);
    return false;
}

std::string GoodAt(const fl::Situation& situation, size_t line)
{
    const int good = line < situation.cargo.size() ? situation.cargo[line].good : -1;
    return good >= 0 ? Mini().goods.goods[static_cast<size_t>(good)].nickname : std::string("(none)");
}

// A folder of its own under the system's temporary folder, gone again when the test ends.
class TempFolder {
public:
    TempFolder()
    {
        static int count = 0;
        path_ = fs::temp_directory_path() /
                ("tradeview-pilot-" + std::to_string(GetCurrentProcessId()) + "-" + std::to_string(++count));
        std::error_code ec;
        fs::remove_all(path_, ec);
        fs::create_directories(path_, ec);
    }
    ~TempFolder()
    {
        std::error_code ec;
        fs::remove_all(path_, ec);
    }
    TempFolder(const TempFolder&) = delete;
    TempFolder& operator=(const TempFolder&) = delete;

    const fs::path& Path() const { return path_; }

    void Write(const fs::path& name, const std::string& bytes, std::chrono::minutes age) const
    {
        {
            std::ofstream out(path_ / name, std::ios::binary);
            out << bytes;
        }
        fs::last_write_time(path_ / name, fs::file_time_type::clock::now() - age);
    }

private:
    fs::path path_;
};

std::string PlayedFor(const char* seconds)
{
    return std::string("[Player]\r\nname = Trent\r\n[mPlayer]\r\ntotal_time_played = ") + seconds + "\r\n";
}

std::string FileNames(const std::vector<fl::CareerEntry>& career)
{
    std::string names;
    for (const fl::CareerEntry& entry : career)
        names += (names.empty() ? "" : " ") + entry.fileName;
    return names;
}

}  // namespace

// --- ParsePilot, LoadPilot ----------------------------------------------------------------------

TEST(pilot_docked_every_field)
{
    const fl::Pilot pilot = Load("pilot-docked.fl");
    CHECK_EQ(pilot.name, std::string("Zo\xC3\xAB"));  // written as the hex digits of UTF-16
    CHECK_EQ(pilot.rank, 16);
    CHECK_EQ(pilot.money, 8462.0);
    CHECK_EQ(pilot.system, std::string("Bb01"));
    CHECK_EQ(pilot.base, std::string("Bb01_01_Base"));
    CHECK_EQ(pilot.ship, fl::CreateId("test_fighter"));
    CHECK_EQ(pilot.description, 1628u);
    CHECK_EQ(pilot.secondsPlayed, 30816.0);
    CHECK_EQ(pilot.kills, 141);
    CHECK_EQ(pilot.missionsDone, 23);  // rm_failed is not counted
    CHECK_EQ(pilot.mission, std::string("Mission_04"));
    CHECK_EQ(pilot.missionNum, 14);
}

TEST(pilot_cargo_lines_in_file_order)
{
    const fl::Pilot pilot = Load("pilot-docked.fl");
    CHECK_EQ(pilot.cargo.size(), size_t(4));
    if (pilot.cargo.size() != 4)
        return;
    CHECK(pilot.cargo[0].item == fl::CreateId("commodity_gold") && pilot.cargo[0].count == 20);
    CHECK(pilot.cargo[1].item == fl::CreateId("commodity_engines") && pilot.cargo[1].count == 5);
    CHECK(pilot.cargo[2].item == fl::CreateId("test_gun_01") && pilot.cargo[2].count == 1);
    CHECK(pilot.cargo[3].item == fl::CreateId("no_such_thing") && pilot.cargo[3].count == 3);
}

TEST(pilot_standing_lines_in_file_order)
{
    const fl::Pilot pilot = Load("pilot-docked.fl");
    CHECK_EQ(pilot.standing.size(), size_t(4));
    if (pilot.standing.size() != 4)
        return;
    CHECK_EQ(pilot.standing[0].faction, std::string("li_n_grp"));
    CHECK_NEAR(pilot.standing[0].value, -0.87294, 1e-9);
    CHECK_EQ(pilot.standing[1].faction, std::string("co_be_grp"));
    CHECK_NEAR(pilot.standing[1].value, 0.9, 1e-9);
    CHECK_EQ(pilot.standing[2].faction, std::string("gd_im_grp"));
    CHECK_NEAR(pilot.standing[2].value, 0.0000431206, 1e-12);
    CHECK_EQ(pilot.standing[3].faction, std::string("fc_uk_grp"));
    CHECK_EQ(pilot.standing[3].value, 0.0);
}

TEST(pilot_locked_gates_of_both_lists_but_not_those_closed_to_npcs_only)
{
    const fl::Pilot pilot = Load("pilot-docked.fl");
    CHECK_EQ(pilot.lockedGates.size(), size_t(4));
    CHECK(pilot.lockedGates.count(fl::CreateId("Aa01_to_Cc01_hole")) == 1);  // in both
    CHECK(pilot.lockedGates.count(fl::CreateId("Bb01_to_Cc01")) == 1);       // [mPlayer] only
    CHECK(pilot.lockedGates.count(fl::CreateId("Dd01_01")) == 1);            // [mPlayer] only, a station
    CHECK(pilot.lockedGates.count(fl::CreateId("Cc01_to_Aa01_hole")) == 1);  // [locked_gates] only
    CHECK(pilot.lockedGates.count(fl::CreateId("Cc01_to_Dd01_hole")) == 0);  // npc_locked_gate
    CHECK(pilot.lockedGates.count(fl::CreateId("Aa01_to_Bb01")) == 0);       // the key in another section
}

TEST(pilot_in_space_written_with_nicknames)
{
    const fl::Pilot pilot = Load("pilot-in-space.fl");
    CHECK_EQ(pilot.name, std::string("Trent"));
    CHECK_EQ(pilot.rank, 0);
    CHECK_EQ(pilot.money, 500.0);
    CHECK_EQ(pilot.system, std::string("Aa01"));
    CHECK_EQ(pilot.base, std::string());
    CHECK_EQ(pilot.ship, fl::CreateId("test_fighter"));
    CHECK_EQ(pilot.cargo.size(), size_t(1));
    CHECK(!pilot.cargo.empty() && pilot.cargo[0].item == fl::CreateId("commodity_water") && pilot.cargo[0].count == 12);
    CHECK(pilot.lockedGates == std::unordered_set<uint32_t>{fl::CreateId("Aa01_to_Bb01")});
    CHECK_EQ(pilot.secondsPlayed, 0.0);
    CHECK_EQ(pilot.kills, 0);
    CHECK_EQ(pilot.missionsDone, 0);
    CHECK_EQ(pilot.mission, std::string("Mission_01a"));
    CHECK_EQ(pilot.missionNum, 1);
    CHECK_EQ(pilot.description, 0u);
}

TEST(pilot_scrambled_save_reads_the_same)
{
    const fl::Pilot plain = Load("pilot-docked.fl"), scrambled = Load("pilot-docked-scrambled.fl");
    CHECK_EQ(scrambled.name, std::string("Zo\xC3\xAB"));
    CHECK_EQ(scrambled.money, plain.money);
    CHECK_EQ(scrambled.ship, plain.ship);
    CHECK_EQ(scrambled.cargo.size(), size_t(4));
    CHECK_EQ(scrambled.standing.size(), size_t(4));
    CHECK(scrambled.lockedGates == plain.lockedGates);
    CHECK_EQ(scrambled.secondsPlayed, 30816.0);
    CHECK_EQ(scrambled.mission, plain.mission);
}

TEST(pilot_with_nothing_but_a_player_section)
{
    const fl::Pilot pilot = Parse("[player]\r\n");
    CHECK(pilot.name.empty() && pilot.system.empty() && pilot.base.empty() && pilot.mission.empty());
    CHECK(pilot.cargo.empty() && pilot.standing.empty() && pilot.lockedGates.empty());
    CHECK_EQ(pilot.ship, 0u);
    CHECK_EQ(pilot.missionNum, -1);
    CHECK_EQ(pilot.money, 0.0);
}

TEST(pilot_keys_count_only_in_their_own_section)
{
    // Everything here sits in a section it does not belong to.
    const fl::Pilot pilot = Parse(
        "[mPlayer]\r\nname = Nobody\r\nrank = 3\r\nmoney = 7\r\nsystem = Aa01\r\nbase = Aa01_01_Base\r\nship_archetype = 5\r\n"
        "house = 0.5, li_n_grp\r\ncargo = 5, 5\r\nMission = Mission_09\r\ndescrip_strid = 4\r\n"
        "[Player]\r\nlocked_gate = 5\r\nship_type_killed = 5, 5\r\nrm_completed = 5, 5\r\ntotal_time_played = 5\r\nMissionNum = 5\r\n"
        "[locked_gates]\r\nship_type_killed = 5, 5\r\n"
        "[Group]\r\nname = Nobody\r\nbase = Aa01_01_Base\r\nlocked_gate = 6\r\n"
        "[StoryInfo]\r\nname = Nobody\r\ntotal_time_played = 5\r\n");
    CHECK(pilot.name.empty() && pilot.system.empty() && pilot.base.empty() && pilot.mission.empty());
    CHECK(pilot.cargo.empty() && pilot.standing.empty() && pilot.lockedGates.empty());
    CHECK_EQ(pilot.rank, 0);
    CHECK_EQ(pilot.money, 0.0);
    CHECK_EQ(pilot.ship, 0u);
    CHECK_EQ(pilot.secondsPlayed, 0.0);
    CHECK_EQ(pilot.kills, 0);
    CHECK_EQ(pilot.missionsDone, 0);
    CHECK_EQ(pilot.missionNum, -1);
    CHECK_EQ(pilot.description, 0u);
}

TEST(pilot_garbage_numbers_count_as_nothing)
{
    const fl::Pilot pilot = Parse(
        "[Player]\r\nrank = eleven\r\nmoney = 1e999\r\nship_archetype = 99999999999999999999\r\ndescrip_strid = -4\r\n"
        "house = nan, li_n_grp\r\nhouse = , li_p_grp\r\nhouse = lots, li_lsf_grp\r\nhouse = 0.5\r\nhouse\r\nhouse = 0.25, br_n_grp\r\n"
        "cargo = 5\r\ncargo = , 3\r\ncargo = 6, -2\r\ncargo = 7, many\r\ncargo\r\ncargo = 8, 99999999999\r\n"
        "[mPlayer]\r\nlocked_gate = 99999999999999999999\r\nlocked_gate = 0\r\nlocked_gate\r\ntotal_time_played = inf\r\n"
        "ship_type_killed = 1, 2147483647\r\nship_type_killed = 2, 2147483647\r\nship_type_killed = 3, -50\r\nship_type_killed = 4\r\n"
        "rm_completed = 0, x\r\nrm_completed = 1, 4\r\n"
        "[StoryInfo]\r\nMission\r\nMissionNum = none\r\n");
    CHECK_EQ(pilot.rank, 0);
    CHECK_EQ(pilot.money, 0.0);
    CHECK_EQ(pilot.ship, 0u);
    CHECK_EQ(pilot.description, 0u);
    CHECK_EQ(pilot.standing.size(), size_t(1));
    CHECK(!pilot.standing.empty() && pilot.standing[0].faction == "br_n_grp" && pilot.standing[0].value == 0.25);
    CHECK_EQ(pilot.cargo.size(), size_t(1));
    CHECK(!pilot.cargo.empty() && pilot.cargo[0].item == 8 && pilot.cargo[0].count == INT_MAX);
    CHECK(pilot.lockedGates.empty());
    CHECK_EQ(pilot.secondsPlayed, 0.0);
    CHECK_EQ(pilot.kills, INT_MAX);
    CHECK_EQ(pilot.missionsDone, 4);
    CHECK_EQ(pilot.mission, std::string());
    CHECK_EQ(pilot.missionNum, -1);
}

TEST(pilot_name_spelled_out_or_as_hex_digits)
{
    CHECK_EQ(NameFrom("005400720065006e0074"), std::string("Trent"));
    CHECK_EQ(NameFrom("005400720065006E0074"), std::string("Trent"));
    CHECK_EQ(NameFrom("0031"), std::string("1"));
    CHECK_EQ(NameFrom("042e044004380439"), std::string("\xD0\xAE\xD1\x80\xD0\xB8\xD0\xB9"));  // Cyrillic
    CHECK_EQ(NameFrom("d83dde80"), std::string("\xF0\x9F\x9A\x80"));                          // a pair of units, one character
    CHECK_EQ(NameFrom("005400720065006e00740000"), std::string("Trent"));                      // a zero at the end
    CHECK_EQ(NameFrom("Trent"), std::string("Trent"));
    CHECK_EQ(NameFrom("Juni 2"), std::string("Juni 2"));
    CHECK_EQ(NameFrom("007"), std::string("007"));  // digits, but no whole unit
    CHECK_EQ(NameFrom(""), std::string());
}

TEST(pilot_plain_names_that_look_like_hex_digits)
{
    CHECK_EQ(NameFrom("Cafe"), std::string("Cafe"));  // the game writes its digits in lower case
    CHECK_EQ(NameFrom("FACE"), std::string("FACE"));
    CHECK_EQ(NameFrom("dead"), std::string("dead"));  // half of a pair: no text
    CHECK_EQ(NameFrom("d83d0041"), std::string("d83d0041"));
}

TEST(pilot_plain_names_come_out_as_utf8)
{
    CHECK_EQ(NameFrom("Ren\xE9"), std::string("Ren\xC3\xA9"));      // one byte per letter
    CHECK_EQ(NameFrom("Ren\xC3\xA9"), std::string("Ren\xC3\xA9"));  // UTF-8 already
}

TEST(pilot_title_the_player_typed_for_the_save)
{
    fl::Pilot pilot;
    std::string error;
    CHECK(fl::ParsePilot("[Player]\r\ndescription = 00720075006e00200033\r\n", &pilot, &error));
    CHECK_EQ(pilot.title, std::string("run 3"));
    CHECK_EQ(pilot.description, 0u);
    // A save the game named itself has a string id instead, and no title.
    CHECK(fl::ParsePilot("[Player]\r\ndescrip_strid = 1628\r\n[Other]\r\ndescription = 00730061\r\n", &pilot, &error));
    CHECK_EQ(pilot.title, std::string());
}

TEST(pilot_text_that_is_not_a_save_is_refused)
{
    fl::Pilot pilot;
    pilot.name = "left over";
    std::string error;
    CHECK(!fl::ParsePilot("[mPlayer]\r\ntotal_time_played = 5\r\n", &pilot, &error));
    CHECK_EQ(error, std::string("not a save game (it has no [Player] section)"));
    CHECK(pilot.name.empty());  // whatever was there before is gone
    CHECK_EQ(pilot.secondsPlayed, 0.0);
    CHECK(!fl::ParsePilot("", &pilot, &error));
    CHECK(!fl::ParsePilot("name = Trent\r\n", &pilot, nullptr));
    CHECK(!fl::ParsePilot(std::string("\0\x01[\xFF=;\n,,=", 10), &pilot, nullptr));
}

TEST(pilot_file_that_is_not_a_save_is_refused_and_named)
{
    fl::Pilot pilot;
    std::string error;
    CHECK(!fl::LoadPilot(FixtureSaves() / "not-a-save.fl", &pilot, &error));
    CHECK(error.find("not-a-save.fl") != std::string::npos && error.find("[Player]") != std::string::npos);
    error.clear();
    CHECK(!fl::LoadPilot(FixtureSaves() / "no-such-file.fl", &pilot, &error));
    CHECK(error.find("no-such-file.fl") != std::string::npos);
    CHECK(!fl::LoadPilot(FixtureSaves() / "no-such-file.fl", &pilot, nullptr));
}

TEST(pilot_file_can_be_read_while_the_game_has_it_open)
{
    const TempFolder folder;
    folder.Write("AutoSave.fl", PlayedFor("60"), std::chrono::minutes(1));
    const HANDLE game = CreateFileW((folder.Path() / "AutoSave.fl").c_str(), GENERIC_WRITE,
                                    FILE_SHARE_READ | FILE_SHARE_WRITE | FILE_SHARE_DELETE, nullptr, OPEN_EXISTING, 0, nullptr);
    CHECK(game != INVALID_HANDLE_VALUE);
    fl::Pilot pilot;
    std::string error;
    CHECK(fl::LoadPilot(folder.Path() / "AutoSave.fl", &pilot, &error));
    CHECK_EQ(pilot.secondsPlayed, 60.0);
    if (game != INVALID_HANDLE_VALUE)
        CloseHandle(game);
}

// --- MakeSituation ------------------------------------------------------------------------------

TEST(situation_of_a_docked_pilot)
{
    const fl::Index& index = Mini();
    const fl::Situation now = fl::MakeSituation(index, Load("pilot-docked.fl"));
    CHECK_EQ(now.name, std::string("Zo\xC3\xAB"));
    CHECK_EQ(now.rank, 16);
    CHECK_EQ(now.money, 8462.0);
    CHECK(now.system >= 0);
    CHECK_EQ(now.system, index.universe.FindSystem("Bb01"));
    CHECK(now.base >= 0);
    CHECK_EQ(now.base, index.universe.FindBase("Bb01_01_Base"));
    CHECK(now.ship >= 0);
    CHECK_EQ(now.ship, index.goods.FindShip("test_fighter"));
    CHECK_EQ(now.shipName, std::string("Test Fighter"));
    CHECK_EQ(now.hold, 35);
    CHECK_EQ(now.secondsPlayed, 30816.0);
    CHECK_EQ(now.kills, 141);
    CHECK_EQ(now.missionsDone, 23);
    CHECK_EQ(now.mission, std::string("Mission_04"));
    CHECK_EQ(now.missionNum, 14);
}

TEST(situation_cargo_is_looked_up_and_strangers_are_left_out)
{
    const fl::Situation now = fl::MakeSituation(Mini(), Load("pilot-docked.fl"));
    CHECK_EQ(now.cargo.size(), size_t(3));  // no_such_thing is no good of the index
    CHECK_EQ(GoodAt(now, 0), std::string("commodity_gold"));
    CHECK_EQ(GoodAt(now, 1), std::string("commodity_engines"));
    CHECK_EQ(GoodAt(now, 2), std::string("test_gun_01"));
    if (now.cargo.size() == 3)
        CHECK(now.cargo[0].count == 20 && now.cargo[1].count == 5 && now.cargo[2].count == 1);
    CHECK_EQ(now.cargoUnits, 30.0);  // 20 at one unit, 5 at two, and a gun that takes no space
}

TEST(situation_cargo_of_one_good_on_several_lines_is_added_up)
{
    fl::Pilot pilot;
    pilot.cargo = {{fl::CreateId("commodity_gold"), 3}, {fl::CreateId("commodity_water"), 1}, {fl::CreateId("commodity_gold"), 4}};
    fl::Situation now = fl::MakeSituation(Mini(), pilot);
    CHECK_EQ(now.cargo.size(), size_t(2));
    CHECK_EQ(GoodAt(now, 0), std::string("commodity_gold"));
    CHECK(!now.cargo.empty() && now.cargo[0].count == 7);
    CHECK_EQ(now.cargoUnits, 8.0);

    pilot.cargo = {{fl::CreateId("commodity_gold"), INT_MAX}, {fl::CreateId("commodity_gold"), INT_MAX}};
    now = fl::MakeSituation(Mini(), pilot);
    CHECK(now.cargo.size() == 1 && now.cargo[0].count == INT_MAX);
}

TEST(situation_cargo_named_by_the_equipment_a_good_points_at)
{
    // In the mini install only this good is called something else than its equipment.
    fl::Pilot pilot;
    pilot.cargo = {{fl::CreateId("nameless_item"), 2}};
    const fl::Situation now = fl::MakeSituation(Mini(), pilot);
    CHECK_EQ(now.cargo.size(), size_t(1));
    CHECK_EQ(GoodAt(now, 0), std::string("nameless_good"));
}

TEST(situation_closed_connections_one_flag_for_each)
{
    const fl::Index& index = Mini();
    const fl::Situation docked = fl::MakeSituation(index, Load("pilot-docked.fl"));
    CHECK_EQ(docked.closedJumps.size(), index.universe.jumps.size());
    CHECK(Closed(docked, "Aa01_to_Cc01_hole"));
    CHECK(Closed(docked, "Cc01_to_Aa01_hole"));
    CHECK(Closed(docked, "Bb01_to_Cc01"));
    CHECK(!Closed(docked, "Cc01_to_Bb01"));       // each direction is an object of its own
    CHECK(!Closed(docked, "Cc01_to_Dd01_hole"));  // closed to computer-flown ships only
    CHECK(!Closed(docked, "Aa01_to_Bb01"));

    const fl::Situation space = fl::MakeSituation(index, Load("pilot-in-space.fl"));
    CHECK(Closed(space, "Aa01_to_Bb01"));
    CHECK(!Closed(space, "Aa01_to_Cc01_hole"));  // closed when a game starts, but not in this save
}

TEST(situation_a_base_is_closed_with_any_of_its_doors)
{
    const fl::Index& index = Mini();
    const auto closed = [&index](const char* object) {
        fl::Pilot pilot;
        pilot.lockedGates = {fl::CreateId(object)};
        const fl::Situation now = fl::MakeSituation(index, pilot);
        CHECK_EQ(now.closedBases.size(), index.universe.bases.size());
        std::string bases;
        for (size_t i = 0; i < now.closedBases.size(); ++i)
            if (now.Closed(static_cast<int>(i)))
                bases += (bases.empty() ? "" : " ") + fl::ToLower(index.universe.bases[i].nickname);
        return bases;
    };
    CHECK_EQ(closed("Aa01_docking_ring"), std::string("aa01_01_base"));  // of a planet the story's scripts lock the ring
    CHECK_EQ(closed("Aa01_01"), std::string("aa01_01_base"));
    CHECK_EQ(closed("Bb01_01"), std::string("bb01_01_base"));
    CHECK_EQ(closed("Bb01_to_Cc01"), std::string());                     // a connection is no base
    CHECK_EQ(closed("no_such_thing"), std::string());
    CHECK(!fl::Situation().Closed(0) && !fl::Situation().Closed(-1));
}

TEST(situation_standing_by_nickname_in_any_case)
{
    const fl::Situation now = fl::MakeSituation(Mini(), Load("pilot-docked.fl"));
    CHECK_EQ(now.standing.size(), size_t(4));
    CHECK_NEAR(now.Standing("li_n_grp"), -0.87294, 1e-9);
    CHECK_NEAR(now.Standing("LI_N_Grp"), -0.87294, 1e-9);
    CHECK_NEAR(now.Standing("co_be_grp"), 0.9, 1e-9);
    CHECK_EQ(now.Standing("no_such_grp"), 0.0);
    CHECK_EQ(now.Standing(""), 0.0);

    fl::Pilot pilot;
    pilot.standing = {{"Li_N_Grp", 0.5}};
    CHECK_EQ(fl::MakeSituation(Mini(), pilot).Standing("li_n_grp"), 0.5);
}

TEST(situation_in_space_has_no_base)
{
    const fl::Index& index = Mini();
    const fl::Situation now = fl::MakeSituation(index, Load("pilot-in-space.fl"));
    CHECK_EQ(now.system, index.universe.FindSystem("Aa01"));
    CHECK_EQ(now.base, -1);
    CHECK_EQ(now.shipName, std::string("Test Fighter"));
    CHECK_EQ(now.cargo.size(), size_t(1));
    CHECK_EQ(now.cargoUnits, 12.0);
}

TEST(situation_of_a_save_from_somewhere_else)
{
    fl::Pilot pilot;
    pilot.name = "Trent";
    pilot.system = "FP7_system";
    pilot.base = "FP7_01_Base";
    pilot.ship = fl::CreateId("some_other_ship");
    pilot.lockedGates = {1, 2, 3};
    const fl::Situation now = fl::MakeSituation(Mini(), pilot);
    CHECK_EQ(now.name, std::string("Trent"));
    CHECK_EQ(now.system, -1);
    CHECK_EQ(now.base, -1);
    CHECK_EQ(now.ship, -1);
    CHECK_EQ(now.shipName, std::string());
    CHECK_EQ(now.hold, 0);
    CHECK_EQ(now.closedJumps.size(), Mini().universe.jumps.size());
    for (const char closed : now.closedJumps)
        CHECK_EQ(static_cast<int>(closed), 0);
}

TEST(situation_ship_without_a_name_is_called_by_its_nickname)
{
    fl::Index index;  // built by hand: no resource DLLs either
    fl::Ship ship;
    ship.nickname = "odd_ship";
    ship.idsName = 65576;
    ship.holdSize = 10;
    index.goods.ships.push_back(ship);
    fl::Pilot pilot;
    pilot.ship = fl::CreateId("odd_ship");
    const fl::Situation now = fl::MakeSituation(index, pilot);
    CHECK_EQ(now.ship, 0);
    CHECK_EQ(now.shipName, std::string("odd_ship"));
    CHECK_EQ(now.hold, 10);
}

// --- ReadCareer ---------------------------------------------------------------------------------

TEST(career_is_in_the_order_it_was_played)
{
    const TempFolder folder;
    folder.Write("Save1.fl", PlayedFor("500"), std::chrono::minutes(1));
    folder.Write("Save2.fl", PlayedFor("20"), std::chrono::minutes(2));
    folder.Write("Save3.fl", PlayedFor("100"), std::chrono::minutes(3));
    folder.Write("Save4.fl", PlayedFor("100"), std::chrono::minutes(4));  // as long as Save3, written before it
    std::vector<std::string> problems;
    const std::vector<fl::CareerEntry> career = fl::ReadCareer(folder.Path(), &problems);
    CHECK_EQ(FileNames(career), std::string("Save2.fl Save4.fl Save3.fl Save1.fl"));
    CHECK(problems.empty());
    if (career.size() != 4)
        return;
    CHECK_EQ(career[0].pilot.secondsPlayed, 20.0);
    CHECK_EQ(career[3].pilot.name, std::string("Trent"));
    CHECK(career[3].written == fs::last_write_time(folder.Path() / "Save1.fl"));
}

TEST(career_leaves_out_restart_fl_and_what_is_not_a_save)
{
    const TempFolder folder;
    folder.Write("AutoSave.FL", PlayedFor("5"), std::chrono::minutes(1));
    folder.Write("restart.FL", PlayedFor("1"), std::chrono::minutes(1));
    folder.Write("notes.txt", PlayedFor("2"), std::chrono::minutes(1));
    fs::create_directories(folder.Path() / "Folder.fl");
    std::vector<std::string> problems;
    CHECK_EQ(FileNames(fl::ReadCareer(folder.Path(), &problems)), std::string("AutoSave.FL"));
    CHECK(problems.empty());
}

TEST(career_skips_and_names_files_that_cannot_be_read)
{
    const TempFolder folder;
    folder.Write("Broken.fl", "[Something]\r\nelse = 1\r\n", std::chrono::minutes(1));
    folder.Write("Empty.fl", "", std::chrono::minutes(1));
    folder.Write("Held.fl", PlayedFor("3"), std::chrono::minutes(1));
    folder.Write("Good.fl", PlayedFor("4"), std::chrono::minutes(1));
    const HANDLE held = CreateFileW((folder.Path() / "Held.fl").c_str(), GENERIC_READ, 0, nullptr, OPEN_EXISTING, 0, nullptr);
    CHECK(held != INVALID_HANDLE_VALUE);

    std::vector<std::string> problems{"from before"};
    CHECK_EQ(FileNames(fl::ReadCareer(folder.Path(), &problems)), std::string("Good.fl"));
    CHECK_EQ(problems.size(), size_t(4));
    const auto named = [&problems](const char* file) {
        size_t count = 0;
        for (const std::string& problem : problems)
            count += problem.find(file) != std::string::npos;
        return count;
    };
    CHECK_EQ(problems[0], std::string("from before"));
    CHECK_EQ(named("Broken.fl"), size_t(1));
    CHECK_EQ(named("Empty.fl"), size_t(1));
    CHECK_EQ(named("Held.fl"), size_t(1));
    CHECK_EQ(FileNames(fl::ReadCareer(folder.Path(), nullptr)), std::string("Good.fl"));  // nobody asks why
    if (held != INVALID_HANDLE_VALUE)
        CloseHandle(held);
}

TEST(career_file_names_come_out_as_utf8)
{
    const TempFolder folder;
    folder.Write(fs::path(L"Caf\u00e9.fl"), PlayedFor("5"), std::chrono::minutes(1));
    folder.Write(fs::path(L"Half\xD83D.fl"), PlayedFor("6"), std::chrono::minutes(1));  // Windows lets a name be no valid text
    const std::vector<fl::CareerEntry> career = fl::ReadCareer(folder.Path(), nullptr);
    CHECK_EQ(career.size(), size_t(2));
    CHECK(!career.empty() && career[0].fileName == "Caf\xC3\xA9.fl");
}

TEST(career_of_an_empty_or_missing_folder_is_empty)
{
    const TempFolder folder;
    std::vector<std::string> problems;
    CHECK(fl::ReadCareer(folder.Path(), &problems).empty());
    CHECK(fl::ReadCareer(folder.Path() / "no-such-folder", &problems).empty());
    CHECK(fl::ReadCareer(fs::path(), &problems).empty());
    CHECK(problems.empty());
}
