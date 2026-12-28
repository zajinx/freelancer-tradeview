#include "testing.h"

#include <windows.h>

#include <fstream>
#include <iterator>

#include "fixture_saves.h"
#include "fldata/flhash.h"
#include "fldata/snapshot.h"

// The saves under tests/fixtures/saves/past; what happens in them is told in make_saves.py.
namespace {

namespace fs = std::filesystem;

fl::Snapshot Past(const char* name)
{
    fl::Snapshot snapshot;
    std::string error;
    CHECK(fl::LoadSnapshot(FixtureSaves() / "past" / name, &snapshot, &error));
    CHECK_EQ(error, std::string());
    return snapshot;
}

fl::Snapshot Parse(const std::string& text)
{
    fl::Snapshot snapshot;
    std::string error;
    CHECK(fl::ParseSnapshot(text, &snapshot, &error));
    return snapshot;
}

// A whole save as short as it can be: these lines in [Player], those in [mPlayer].
std::string Save(const std::string& player, const std::string& progress = std::string())
{
    return "[Player]\r\nname = Trent\r\n" + player + "\r\n[mPlayer]\r\n" + progress +
           "\r\n[StoryInfo]\r\nMissionNum = 1\r\n[Time]\r\nseconds = 5\r\n[locked_gates]\r\n";
}

int Count(const std::vector<fl::Snapshot::Tally>& tallies, uint32_t what)
{
    for (const fl::Snapshot::Tally& tally : tallies)
        if (tally.what == what)
            return tally.count;
    return 0;
}

// The moment a save was made, back as a date.
SYSTEMTIME Moment(const fl::Snapshot& snapshot)
{
    FILETIME time;
    time.dwHighDateTime = static_cast<DWORD>(snapshot.savedAt >> 32);
    time.dwLowDateTime = static_cast<DWORD>(snapshot.savedAt & 0xFFFFFFFFu);
    SYSTEMTIME moment = {};
    FileTimeToSystemTime(&time, &moment);
    return moment;
}

}  // namespace

TEST(snapshot_faction_id_is_the_number_the_game_writes)
{
    // What a save says for who offers a mission and whom it is against.
    CHECK_EQ(fl::FactionId("li_n_grp"), 8778u);
    CHECK_EQ(fl::FactionId("fc_lr_grp"), 28402u);
    CHECK_EQ(fl::FactionId("BR_P_GRP"), 3612u);
    CHECK_EQ(fl::FactionId("li_lsf_grp"), 65354u);
}

TEST(snapshot_holds_the_pilot_and_what_was_visited)
{
    const fl::Snapshot save = Past("a5-gamma.fl");
    CHECK_EQ(save.file, std::string("a5-gamma.fl"));
    CHECK_EQ(save.pilot.money, 10800.0);
    CHECK_EQ(save.pilot.base, std::string("Cc01_01_Base"));
    CHECK_EQ(save.pilot.title, std::string("Gamma"));
    CHECK_EQ(save.pilot.secondsPlayed, 2400.0);
    CHECK_EQ(save.visited.systems.size(), size_t(3));
    CHECK_EQ(save.visited.bases.count(fl::CreateId("Cc01_01_Base")), size_t(1));
    CHECK(save.visited.holes.empty());
}

TEST(snapshot_when_it_was_made_and_the_other_clock)
{
    const fl::Snapshot save = Past("a5-gamma.fl");
    const SYSTEMTIME moment = Moment(save);
    CHECK_EQ(moment.wYear, 2026);
    CHECK_EQ(moment.wMonth, 12);
    CHECK_EQ(moment.wDay, 1);
    CHECK_EQ(moment.wHour, 18);
    CHECK_EQ(moment.wMinute, 33);
    CHECK_EQ(save.gameSeconds, 2550.0);
    CHECK_EQ(Past("b3-idle.fl").gameSeconds, 3160.4);
}

TEST(snapshot_without_a_stamp_goes_by_the_files_date)
{
    CHECK_EQ(Parse(Save("money = 1")).savedAt, uint64_t(0));  // text only: there is no file to ask

    fl::Snapshot save;
    std::string error;
    CHECK(fl::LoadSnapshot(FixtureSaves() / "new-game.fl", &save, &error));
    CHECK_EQ(save.savedAt, (uint64_t(31154297) << 32) + 2974221568u);

    const fs::path file = fs::temp_directory_path() / ("tradeview-snapshot-" + std::to_string(GetCurrentProcessId()) + ".fl");
    std::ofstream(file, std::ios::binary) << Save("money = 1");
    CHECK(fl::LoadSnapshot(file, &save, &error));
    SYSTEMTIME now = {};
    GetLocalTime(&now);
    CHECK_EQ(Moment(save).wYear, now.wYear);
    FILETIME local;
    SystemTimeToFileTime(&now, &local);
    const uint64_t nowTicks = (uint64_t(local.dwHighDateTime) << 32) + local.dwLowDateTime;
    CHECK(save.savedAt <= nowTicks + 20000000u && save.savedAt + 600000000u > nowTicks);  // within the last minute
    std::error_code ec;
    fs::remove(file, ec);
}

TEST(snapshot_equipment_and_the_condition_of_loot)
{
    const fl::Snapshot save = Past("a3-ambush.fl");
    CHECK_EQ(save.fitted.size(), size_t(1));
    if (save.fitted.size() == 1) {
        CHECK_EQ(save.fitted[0].item, fl::CreateId("test_engine_01"));
        CHECK_EQ(save.fitted[0].hardpoint, std::string("HpEngine01"));
        CHECK_EQ(save.fitted[0].condition, 1.0);
    }
    CHECK_EQ(save.hold.size(), size_t(2));
    if (save.hold.size() == 2) {
        CHECK_EQ(save.hold[0].item, fl::CreateId("commodity_gold"));
        CHECK_EQ(save.hold[0].count, 30);
        CHECK_EQ(save.hold[0].condition, 1.0);
        CHECK(!save.hold[0].mission);
        CHECK_EQ(save.hold[1].item, fl::CreateId("test_gun_01"));
        CHECK_EQ(save.hold[1].condition, 0.75);
    }
    // The scanner has no hardpoint; a life pod is a mission's.
    const fl::Snapshot other = Parse(Save("equip = 2978, , 1\r\ncargo = 7, 1, , , 1\r\ncargo = 8, 0, , , 0"));
    CHECK_EQ(other.fitted.size(), size_t(1));
    CHECK_EQ(other.hold.size(), size_t(1));
    if (other.fitted.size() == 1 && other.hold.size() == 1) {
        CHECK_EQ(other.fitted[0].hardpoint, std::string());
        CHECK(other.hold[0].mission);
    }
}

TEST(snapshot_damage)
{
    const fl::Snapshot save = Past("a3-ambush.fl");
    CHECK_EQ(save.parts.size(), size_t(1));
    if (save.parts.size() == 1) {
        CHECK_EQ(save.parts[0].name, std::string("port_wing_lod1"));
        CHECK_EQ(save.parts[0].condition, 0.9);
    }
    CHECK_EQ(save.hull, -1.0);  // the save does not say
    CHECK_EQ(Parse(Save("hull_status = 0.4")).hull, 0.4);
    CHECK(Past("a4-beta.fl").parts.empty());
}

TEST(snapshot_missions_by_outcome_and_kills_by_ship)
{
    const fl::Snapshot save = Past("a5-gamma.fl");
    CHECK_EQ(Count(save.killsByShip, fl::CreateId("test_fighter")), 5);
    CHECK_EQ(Count(save.missionsDone, fl::kStoryMissionKind), 1);
    CHECK_EQ(Count(save.missionsDone, 0), 1);
    CHECK(save.missionsFailed.empty());
    CHECK_EQ(Count(Past("b1-back-home.fl").missionsFailed, 4), 1);
    const fl::Snapshot other = Parse(Save("", "rm_aborted = 2, 3\r\nrm_aborted = 2, 1\r\nship_type_killed = 5, -4"));
    CHECK_EQ(Count(other.missionsGivenUp, 2), 4);  // one line per kind, should a file have two
    CHECK(other.killsByShip.empty());
}

TEST(snapshot_the_mission_being_flown)
{
    const fl::Snapshot save = Past("b2-new-job.fl");
    CHECK(save.job.Any());
    CHECK_EQ(save.job.type, std::string("DestroyMission"));
    CHECK_EQ(save.job.offeredBy, fl::FactionId("li_p_grp"));
    CHECK_EQ(save.job.against, fl::FactionId("fc_b_grp"));
    CHECK_EQ(save.job.offeredAt, fl::CreateId("Bb01_01_Base"));
    CHECK_EQ(save.job.system, fl::CreateId("Aa01"));
    CHECK_EQ(save.job.reward, 1500.0);
    CHECK_EQ(save.job.difficulty, 0.25);
    CHECK(!save.storyMission);
    CHECK(!Past("a5-gamma.fl").job.Any());
    CHECK(Past("a3-ambush.fl").storyMission);
}

TEST(snapshot_the_games_own_log)
{
    const fl::Snapshot save = Past("a5-gamma.fl");
    CHECK_EQ(save.log.size(), size_t(6));
    if (save.log.size() != 6)
        return;
    CHECK_EQ(save.log[0].id, 1231u);
    CHECK_EQ(save.log[1].id, 327731u);
    CHECK_EQ(save.log[1].values.size(), size_t(1));
    if (save.log[1].values.size() == 1) {
        CHECK_EQ(save.log[1].values[0].kind, 'F');
        CHECK_EQ(save.log[1].values[0].value, 65598u);
    }
    // The mission: a text of three texts, the first of them difficulty and reward.
    const fl::LogText& mission = save.log[2];
    CHECK_EQ(mission.id, 327681u);
    CHECK(mission.values.empty());  // only memory addresses, which say nothing
    CHECK_EQ(mission.parts.size(), size_t(3));
    if (mission.parts.size() == 3) {
        CHECK_EQ(mission.parts[0].id, 327682u);
        CHECK_EQ(mission.parts[0].values.size(), size_t(2));
        if (mission.parts[0].values.size() == 2)
            CHECK_EQ(mission.parts[0].values[1].value, 1000u);
        CHECK_EQ(mission.parts[1].id, 328132u);
        CHECK_EQ(mission.parts[2].id, 327983u);
    }
    CHECK_EQ(save.log[5].id, 30000u);
}

TEST(snapshot_the_same_log_line_is_the_same_after_the_game_was_started_again)
{
    // Between these two only the memory addresses in the mission's line differ.
    const fl::Snapshot before = Past("b2-new-job.fl");
    const fl::Snapshot after = Past("b3-idle.fl");
    CHECK(!before.log.empty());
    CHECK(before.log == after.log);
    CHECK(before.content != after.content);
}

TEST(snapshot_a_log_line_that_makes_no_sense_keeps_its_text)
{
    const fl::Snapshot save = Parse(Save("log = 5, 9, 1, 33\r\nlog = 6, 1, 7, 33, 0, 8, 1, 9, 33, 0, 10, 1, 11, 33, 0, 12, 1, 13, 33, 0, 14, 1, 15, 33, 0, "
                                         "16, 1, 17, 33, 0, 18, 0\r\nlog = x\r\nlog = 7, 4000000000\r\nlog = 8, 1, 2, 70, 0"));
    CHECK_EQ(save.log.size(), size_t(4));
    if (save.log.size() == 4) {
        CHECK_EQ(save.log[0].id, 5u);
        CHECK_EQ(save.log[1].id, 6u);
        CHECK_EQ(save.log[2].id, 7u);
        CHECK_EQ(save.log[3].values.size(), size_t(1));
    }
}

TEST(snapshot_map_story_and_place)
{
    const fl::Snapshot save = Past("a5-gamma.fl");
    CHECK_EQ(save.map.size(), size_t(9));
    for (size_t i = 1; i < save.map.size(); ++i)
        CHECK(save.map[i - 1].what < save.map[i].what);
    CHECK(save.OnMap(fl::CreateId("Cc01_to_Dd01_hole")));
    CHECK(!save.OnMap(fl::CreateId("Dd01_to_Cc01_hole")));
    CHECK(save.OnMap(fl::FactionId("li_n_grp")));
    CHECK(save.room != 0);
    CHECK_EQ(save.worthGoal, -1.0);

    const fl::Snapshot space = Past("a3-ambush.fl");
    CHECK_EQ(space.x, 100.5);
    CHECK_EQ(space.y, -20.0);
    CHECK_EQ(space.z, 3000.0);
    CHECK_EQ(space.room, 0u);
    CHECK_EQ(Parse(Save("rep_group = li_n_grp")).affiliation, std::string("li_n_grp"));
}

TEST(snapshot_scrambled_reads_the_same)
{
    fl::Snapshot plain, scrambled;
    std::string error;
    CHECK(fl::LoadSnapshot(FixtureSaves() / "pilot-docked.fl", &plain, &error));
    CHECK(fl::LoadSnapshot(FixtureSaves() / "pilot-docked-scrambled.fl", &scrambled, &error));
    CHECK(plain.content != 0);
    CHECK_EQ(plain.content, scrambled.content);
    CHECK_EQ(plain.hold.size(), size_t(4));
    CHECK_EQ(plain.pilot.money, 8462.0);
    // Sections about something else have keys of the same names.
    CHECK_EQ(Count(plain.killsByShip, 1), 0);
    CHECK_EQ(plain.gameSeconds, 38127.6);
}

TEST(snapshot_damaged_saves_are_refused)
{
    const auto refused = [](const char* name, const char* reason) {
        fl::Snapshot save;
        save.file = "left over";
        std::string error;
        CHECK(!fl::LoadSnapshot(FixtureSaves() / "damaged" / name, &save, &error));
        CHECK(error.find(name) != std::string::npos);
        CHECK(error.find(reason) != std::string::npos);
        CHECK_EQ(save.file, std::string());
        CHECK(save.visited.systems.empty());
    };
    refused("empty.fl", "not a save game");
    refused("cut-before-the-lists.fl", "cut short");
    refused("cut-in-the-lists.fl", "cut short");
    refused("no-such-file.fl", "cannot open");

    fl::Snapshot save;
    std::string error;
    CHECK(fl::LoadSnapshot(FixtureSaves() / "damaged" / "whole.fl", &save, &error));
    CHECK(!fl::ParseSnapshot("[Something]\r\nelse = 1\r\n", &save, nullptr));
}

TEST(snapshot_of_a_save_cut_anywhere_is_whole_or_refused)
{
    // As it would be read while the game is still writing it.
    std::ifstream in(FixtureSaves() / "past" / "b2-new-job.fl", std::ios::binary);
    const std::string text((std::istreambuf_iterator<char>(in)), std::istreambuf_iterator<char>());
    CHECK(text.size() > 1000);
    const fl::Snapshot whole = Parse(text);
    size_t taken = 0;
    for (size_t length = 0; length < text.size(); ++length) {
        fl::Snapshot part;
        if (!fl::ParseSnapshot(std::string_view(text).substr(0, length), &part, nullptr))
            continue;
        ++taken;
        CHECK_EQ(part.visited.bases.size(), whole.visited.bases.size());
        CHECK_EQ(part.pilot.missionNum, whole.pilot.missionNum);
        CHECK_EQ(part.gameSeconds, whole.gameSeconds);
        CHECK_EQ(part.job.reward, whole.job.reward);
    }
    CHECK(taken < text.size() / 5);  // only what comes after the clock may be missing
}

// The game writes [locked_gates] only where a gate is locked, for the player or for its own ships. In an install that has
// every gate open the [Group] sections come last, one for each faction the player has a standing with. (c1-opus S1.)
TEST(snapshot_of_an_install_that_locks_no_gate)
{
    std::ifstream in(FixtureSaves() / "past" / "b2-new-job.fl", std::ios::binary);
    std::string text((std::istreambuf_iterator<char>(in)), std::istreambuf_iterator<char>());
    const size_t group = text.find("[Group]");
    CHECK(group != std::string::npos);
    const std::string front = text.substr(0, group);
    const char* const factions[] = {"li_n_grp", "li_p_grp", "fc_b_grp"};  // the three the fixture has a standing with
    const auto groups = [&factions](int count, int reps) {
        std::string made;
        for (int i = 0; i < count; ++i) {
            made += std::string("[Group]\r\nnickname = ") + factions[i] + "\r\n";
            for (int k = 0; k < (i + 1 == count ? reps : 3); ++k)
                made += std::string("rep = 0.65, ") + factions[k] + "\r\n";
            made += i + 1 == count ? "" : "\r\n";
        }
        return made;
    };
    const auto read = [](const std::string& save) {
        fl::Snapshot snapshot;
        std::string error;
        return fl::ParseSnapshot(save, &snapshot, &error) ? std::string("read, ") + std::to_string(snapshot.pilot.lockedGates.size()) + " locked" : error;
    };
    const std::string cut = "the save is cut short (it ends before its last sections)";
    CHECK_EQ(read(front + groups(3, 3)), std::string("read, 0 locked"));
    CHECK_EQ(read(front + groups(3, 3) + "\r\n"), std::string("read, 0 locked"));
    // Broken off: before the groups, between two of them, in the last one, in the middle of a line.
    CHECK_EQ(read(front), cut);
    CHECK_EQ(read(front + groups(1, 3)), cut);
    CHECK_EQ(read(front + groups(2, 3)), cut);
    CHECK_EQ(read(front + groups(3, 2)), cut);
    CHECK_EQ(read(front + groups(3, 0)), cut);
    const std::string whole = front + groups(3, 3);
    CHECK_EQ(read(whole.substr(0, whole.size() - 3)), cut);
    // At any place at all: all has to be there but the last line's end.
    for (size_t length = 0; length < whole.size(); ++length)
        CHECK_EQ(read(whole.substr(0, length)) == "read, 0 locked", length + 2 >= whole.size());
    // With a gate locked it is that section that comes last, and then it does not matter what the groups are like.
    CHECK_EQ(read(front + groups(2, 1) + "\r\n[locked_gates]\r\nlocked_gate = 77\r\n"), std::string("read, 1 locked"));
    // Where it comes before the groups, as in the game's own Restart.fl, it says nothing of the end: it is the groups that have to be all
    // there, and the last line is one of theirs. (c3y-fable M3.)
    const std::string gatesFirst = front + "[locked_gates]\r\nlocked_gate = 2395864064\r\n\r\n", all = gatesFirst + groups(3, 3);
    for (size_t length = gatesFirst.size() + 1; length <= all.size(); ++length)
        CHECK_EQ(read(all.substr(0, length)) == "read, 1 locked", length + 2 >= all.size());
}

// As another program may leave a save it has written anew: the last line has no end. All of it is there. (c1-fable S2.)
TEST(snapshot_of_a_save_without_its_last_line_end)
{
    std::ifstream in(FixtureSaves() / "past" / "b2-new-job.fl", std::ios::binary);
    std::string text((std::istreambuf_iterator<char>(in)), std::istreambuf_iterator<char>());
    const size_t gates = text.find("[locked_gates]");
    CHECK(gates != std::string::npos);
    text = text.substr(0, gates) + "[locked_gates]\r\nnpc_locked_gate = 2720267148\r\nlocked_gate = 2395864064";
    const auto isRead = [](const std::string& save) {
        fl::Snapshot snapshot;
        return fl::ParseSnapshot(save, &snapshot, nullptr);
    };
    CHECK(isRead(text));
    CHECK(isRead(text + "\r"));
    CHECK(isRead(text + "\r\n"));
    // Any other end is one in the middle of a line: of the number, of the word, of the line before, of a heading.
    for (size_t less = 1; text[text.size() - less - 1] != '\n'; ++less)
        CHECK(!isRead(text.substr(0, text.size() - less)));
    CHECK(!isRead(text.substr(0, gates) + "[locked_gates]"));
    CHECK(!isRead(text.substr(0, gates) + "[locked_ga"));
    CHECK(!isRead(text.substr(0, gates) + "[locked_gates]\r\nlocked_gate = "));
}

TEST(snapshots_of_a_folder_in_the_order_they_were_made)
{
    std::vector<std::string> problems;
    const std::vector<fl::Snapshot> saves = fl::ReadSnapshots(FixtureSaves() / "past", &problems);
    CHECK(problems.empty());
    std::string names;
    for (const fl::Snapshot& save : saves)
        names += (names.empty() ? "" : " ") + save.file;
    CHECK_EQ(names, std::string("a1-start.fl a2-loaded.fl a3-ambush.fl a4-beta.fl a5-gamma.fl z1-new-game.fl z2-ambush-again.fl "
                                "b1-back-home.fl b2-new-job.fl b3-idle.fl"));

    const std::vector<fl::Snapshot> damaged = fl::ReadSnapshots(FixtureSaves() / "damaged", &problems);
    CHECK_EQ(damaged.size(), size_t(1));
    CHECK_EQ(problems.size(), size_t(3));
    CHECK(fl::ReadSnapshots(FixtureSaves() / "no-such-folder", &problems).empty());
    CHECK(fl::ReadSnapshots(FixtureSaves() / "past", nullptr).size() == 10);
}
