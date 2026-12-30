// Checks of the pilot against a real install and its real save games (see fulldata.h). Both are
// only ever read. The player keeps playing: nothing here depends on where they are, what they
// carry or how rich they are, only on the saves and the install agreeing with each other.
#include "testing.h"
#include "fulldata.h"

#include "fldata/flhash.h"
#include "fldata/ini_reader.h"
#include "fldata/pilot.h"
#include "fldata/savegame.h"

#include <chrono>
#include <cstdio>
#include <set>

namespace {

namespace fs = std::filesystem;

std::string NicknameOf(const fl::Index& index, uint32_t item)
{
    for (const fl::Good& good : index.goods.goods)
        if (fl::CreateId(good.nickname) == item)
            return good.nickname;
    return std::string();
}

// Every faction the install knows: the groups of initialworld.ini.
std::set<std::string> Factions(const fl::Index& index)
{
    std::set<std::string> factions;
    fl::IniFile ini;
    std::string error;
    CHECK(fl::LoadIni(index.files.initialWorld, &ini, &error));
    for (const fl::IniSection& section : ini.sections)
        if (section.Is("Group"))
            factions.insert(fl::ToLower(section.Str("nickname")));
    return factions;
}

// What has to hold for any save of the install.
void CheckAgainst(const fl::Index& index, const std::set<std::string>& factions, const std::string& file, const fl::Pilot& pilot)
{
    const auto must = [&file](bool holds, const char* what) {
        ++testing::g_checks;
        if (!holds)
            testing::Fail(__FILE__, __LINE__, file + ": " + what);
    };
    const fl::Situation now = fl::MakeSituation(index, pilot);
    must(!now.name.empty(), "the pilot has a name");
    must(now.system >= 0, "the system is known");
    must(pilot.base.empty() ? now.base == -1 : now.base >= 0, "the base is known, unless in space");
    if (now.base >= 0)
        must(index.universe.bases[static_cast<size_t>(now.base)].system == now.system, "the base is in the system");
    must(now.ship >= 0 && !now.shipName.empty(), "the ship is known");
    must(now.hold > 0, "the ship has a hold");

    std::unordered_set<uint32_t> items;
    long long carried = 0, loaded = 0;
    for (const fl::Pilot::Cargo& line : pilot.cargo) {
        items.insert(line.item);
        carried += line.count;
        must(!NicknameOf(index, line.item).empty(), "everything in the hold is a good");
    }
    for (const fl::Situation::Load& load : now.cargo)
        loaded += load.count;
    must(now.cargo.size() == items.size() && loaded == carried, "everything in the hold is looked up");
    must(now.cargoUnits <= now.hold, "the cargo fits the hold");

    std::set<std::string> judged;
    for (const fl::Pilot::Standing& standing : pilot.standing) {
        must(standing.value >= -1.0 && standing.value <= 1.0, "a standing lies between -1 and 1");
        judged.insert(fl::ToLower(standing.faction));
    }
    must(judged == factions && pilot.standing.size() == factions.size(), "there is one standing for each faction");
}

}  // namespace

TEST(full_data_pilot_of_the_newest_save)
{
    fs::path folder;
    if (!fulldata::Saves(&folder))
        return;
    const fl::Index* index = fulldata::Install();
    if (index == nullptr)
        return;

    fl::SaveFile newest;
    CHECK(fl::NewestSave(folder, &newest));
    fl::Pilot pilot;
    std::string error;
    CHECK(fl::LoadPilot(newest.path, &pilot, &error));
    CheckAgainst(*index, Factions(*index), newest.path.filename().u8string(), pilot);
    CHECK_EQ(pilot.standing.size(), index->factions.factions.size());

    // Every locked gate is a connection of the index, or an object that is closed to the player
    // for a mission; each connection is flagged when its own object is in the list, and only then.
    const fl::Situation now = fl::MakeSituation(*index, pilot);
    CHECK_EQ(now.closedJumps.size(), index->universe.jumps.size());
    std::unordered_set<uint32_t> found;
    size_t closed = 0;
    for (size_t i = 0; i < now.closedJumps.size(); ++i) {
        const uint32_t id = fl::CreateId(index->universe.jumps[i].nickname);
        CHECK_EQ(now.closedJumps[i] != 0, pilot.lockedGates.count(id) != 0);
        if (now.closedJumps[i] != 0) {
            ++closed;
            found.insert(id);
        }
    }

    const auto name = [&index](const std::vector<std::string>& names, int i) {
        return i >= 0 ? names[static_cast<size_t>(i)] : std::string("(none)");
    };
    std::printf("    %s: level %d in %s, docked at %s, %s with a hold of %d; %.0f s played, %d kills, %d missions, %s (%d)\n",
                newest.path.filename().u8string().c_str(), now.rank, name(index->systemNames, now.system).c_str(),
                name(index->baseNames, now.base).c_str(), now.shipName.c_str(), now.hold, now.secondsPlayed, now.kills,
                now.missionsDone, now.mission.c_str(), now.missionNum);
    for (const fl::Situation::Load& load : now.cargo) {
        const size_t good = static_cast<size_t>(load.good);
        std::printf("    cargo: %d x %s (%s, %g units each, %s)\n", load.count, index->goodNames[good].c_str(),
                    index->goods.goods[good].nickname.c_str(), index->goodVolumes[good],
                    index->goodTraded[good] ? "traded" : "not traded");
    }
    std::printf("    %zu locked gates, %zu of them connections of the index (%zu connections closed); title %u is \"%s\"\n",
                pilot.lockedGates.size(), found.size(), closed, pilot.description,
                index->resources->Name(pilot.description).c_str());
}

TEST(full_data_career_reads_every_save)
{
    fs::path folder;
    if (!fulldata::Saves(&folder))
        return;
    const fl::Index* index = fulldata::Install();
    if (index == nullptr)
        return;

    size_t saves = 0;
    std::error_code ec;
    for (const fs::directory_entry& entry : fs::directory_iterator(folder, ec))
        saves += fl::EqualsNoCase(entry.path().extension().u8string(), ".fl") &&
                 !fl::EqualsNoCase(entry.path().filename().u8string(), "Restart.fl");

    std::vector<std::string> problems;
    const auto started = std::chrono::steady_clock::now();
    const std::vector<fl::CareerEntry> career = fl::ReadCareer(folder, &problems);
    const double took = std::chrono::duration<double, std::milli>(std::chrono::steady_clock::now() - started).count();
    for (const std::string& problem : problems)
        std::printf("    %s\n", problem.c_str());
    CHECK(problems.empty());
    CHECK(saves > 0);
    CHECK_EQ(career.size(), saves);

    const std::set<std::string> factions = Factions(*index);
    for (size_t i = 0; i < career.size(); ++i) {
        if (i > 0)
            CHECK(career[i - 1].pilot.secondsPlayed <= career[i].pilot.secondsPlayed);
        CheckAgainst(*index, factions, career[i].fileName, career[i].pilot);
    }
    std::printf("    %zu saves read in %.1f ms\n", career.size(), took);
}

// Restart.fl is what a new game starts from. It comes with the game and is written with
// nicknames where the game itself writes hashes.
TEST(full_data_restart_fl_reads_as_a_pilot)
{
    fs::path folder;
    if (!fulldata::Saves(&folder))
        return;
    const fl::Index* index = fulldata::Install();
    if (index == nullptr)
        return;
    std::error_code ec;
    if (!fs::exists(folder / "Restart.fl", ec)) {
        testing::Skip("the folder has no Restart.fl");
        return;
    }
    fl::Pilot pilot;
    std::string error;
    CHECK(fl::LoadPilot(folder / "Restart.fl", &pilot, &error));
    const fl::Situation now = fl::MakeSituation(*index, pilot);
    CHECK(!now.name.empty());
    CHECK(now.ship >= 0 && now.hold > 0);
    CHECK(!now.cargo.empty());
    CHECK_EQ(now.cargo.size(), pilot.cargo.size());
    CHECK_EQ(pilot.secondsPlayed, 0.0);
}
