#include "testing.h"

#include "fixture_install.h"
#include "fldata/factions.h"
#include "fldata/exposure.h"
#include "fldata/risk.h"

#include <algorithm>

// The factions of the mini install, for reference:
//
//                         lawful?   scans for                          flies in
//   li_n_grp  Alpha Navy    yes     gold 1                             Aa01
//   li_p_grp  Alpha Police  yes     gold 2                             Aa01
//   fc_b_grp  Bandits       no      gold 2 (and once more, 1), water 0  Aa01, Bb01, Cc01
//   fc_a_grp  Anglers       no      gold 2, nameless_good 1            Bb01
//   gd_z_grp  Drifters      ?       nothing                            nowhere
//   fc_uk_grp (one space)   ?       gold 3                             Aa01
namespace {

namespace fs = std::filesystem;

fl::GameFiles Files()
{
    fl::GameFiles files;
    std::string error;
    fl::LocateGameFiles(MiniExe(), &files, &error);
    return files;
}

fl::Factions Loaded()
{
    fl::Factions factions;
    std::string error;
    fl::LoadFactions(Files(), &factions, &error);
    return factions;
}

const fl::Index& MiniIndex()
{
    static fl::Index index;
    static bool built = false;
    if (!built) {
        std::string error;
        fl::BuildIndex(MiniExe(), &index, &error);
        built = true;
    }
    return index;
}

int Warnings(const std::vector<std::string>& warnings, const char* text)
{
    return static_cast<int>(std::count_if(warnings.begin(), warnings.end(),
                                          [text](const std::string& w) { return w.find(text) != std::string::npos; }));
}

// A copy of the mini install without one of its data files, to see what is made of the rest.
fs::path InstallWithout(const char* name, const fs::path& dataFile)
{
    const fs::path folder = MiniInstall() / "scratch" / name;
    std::error_code ec;
    fs::remove_all(folder, ec);
    fs::create_directories(folder, ec);
    fs::copy(MiniInstall() / "DATA", folder / "DATA", fs::copy_options::recursive, ec);
    fs::copy(MiniExe(), folder / "EXE", fs::copy_options::recursive, ec);
    CHECK(fs::remove(folder / "DATA" / dataFile, ec));
    return folder / "EXE";
}

std::string BaseText(const char* nickname)
{
    return MiniIndex().BaseDescription(MiniIndex().universe.FindBase(nickname));
}

// "li_p_grp 2, li_n_grp 1": who scans, in order, and how keenly.
std::string Describe(const fl::Index& index, const std::vector<fl::Scanner>& scanners)
{
    std::string out;
    for (const fl::Scanner& scanner : scanners)
        out += (out.empty() ? "" : ", ") + index.factions.factions[static_cast<size_t>(scanner.faction)].nickname + " " +
               std::to_string(scanner.keenness);
    return out;
}

}  // namespace

// --- the factions ------------------------------------------------------------------------------
TEST(factions_are_the_groups_of_initialworld)
{
    fl::Factions factions;
    std::string error = "left over";
    CHECK(fl::LoadFactions(Files(), &factions, &error));
    CHECK_EQ(error, std::string());
    CHECK_EQ(factions.factions.size(), size_t(6));
    if (factions.factions.size() == 6) {
        const fl::Faction& navy = factions.factions[0];
        CHECK_EQ(navy.nickname, std::string("li_n_grp"));
        CHECK_EQ(navy.idsName, 65596u);
        CHECK_EQ(navy.idsShortName, 65597u);
        CHECK_EQ(navy.idsInfo, 131082u);
        CHECK_EQ(factions.factions[1].nickname, std::string("li_p_grp"));
        CHECK_EQ(factions.factions[1].idsInfo, 0u);
        CHECK_EQ(factions.factions[2].nickname, std::string("FC_B_grp"));  // as written
        CHECK_EQ(factions.factions[5].nickname, std::string("fc_uk_grp"));
    }
}

TEST(factions_are_found_in_any_case)
{
    const fl::Factions factions = Loaded();
    CHECK_EQ(factions.Find("li_n_grp"), 0);
    CHECK_EQ(factions.Find("LI_P_GRP"), 1);
    CHECK_EQ(factions.Find("fc_b_grp"), 2);
    CHECK_EQ(factions.Find("nobody_grp"), -1);
    CHECK_EQ(factions.Find(""), -1);  // the section without a nickname is not in the list
}

TEST(factions_a_second_definition_is_left_out_with_a_warning)
{
    const fl::Factions factions = Loaded();
    CHECK_EQ(Warnings(factions.warnings, "LI_N_GRP"), 1);
    const int navy = factions.Find("li_n_grp");
    CHECK(navy >= 0 && factions.factions[static_cast<size_t>(navy)].idsName == 65596u);
}

TEST(factions_know_the_law_or_not)
{
    const fl::Factions factions = Loaded();
    const auto legality = [&](const char* nickname) {
        const int faction = factions.Find(nickname);
        CHECK(faction >= 0);
        return faction >= 0 ? static_cast<int>(factions.factions[static_cast<size_t>(faction)].legality) : -1;
    };
    CHECK_EQ(legality("li_n_grp"), static_cast<int>(fl::Legality::Lawful));
    CHECK_EQ(legality("li_p_grp"), static_cast<int>(fl::Legality::Lawful));  // "LI_P_grp", "Lawful" in the file
    CHECK_EQ(legality("fc_b_grp"), static_cast<int>(fl::Legality::Unlawful));
    CHECK_EQ(legality("gd_z_grp"), static_cast<int>(fl::Legality::Unknown));   // no section
    CHECK_EQ(legality("fc_uk_grp"), static_cast<int>(fl::Legality::Unknown));  // a section that does not say
}

TEST(factions_list_the_cargo_they_scan_for)
{
    const fl::Factions factions = Loaded();
    CHECK_EQ(factions.factions.size(), size_t(6));
    if (factions.factions.size() != 6)
        return;
    const std::vector<fl::Faction::Wanted>& bandits = factions.factions[2].scansFor;
    CHECK_EQ(bandits.size(), size_t(4));  // every line, as written and in order
    if (bandits.size() == 4) {
        CHECK_EQ(bandits[0].commodity, std::string("commodity_water"));
        CHECK_EQ(bandits[0].keenness, 0);
        CHECK_EQ(bandits[1].commodity, std::string("COMMODITY_GOLD"));
        CHECK_EQ(bandits[1].keenness, 2);
        CHECK_EQ(bandits[2].commodity, std::string("commodity_unknown_cargo"));
    }
    CHECK_EQ(factions.factions[3].scansFor.size(), size_t(2));  // a line that names nothing is skipped
    CHECK(factions.factions[4].scansFor.empty());
}

TEST(factions_properties_for_an_unknown_faction_are_a_warning)
{
    CHECK_EQ(Warnings(Loaded().warnings, "nobody_grp"), 1);
}

TEST(factions_without_faction_prop_have_no_legality_and_scan_for_nothing)
{
    fl::GameFiles files = Files();
    files.dataDir = MiniExe();  // a folder with no missions\faction_prop.ini in it
    fl::Factions factions;
    std::string error;
    CHECK(fl::LoadFactions(files, &factions, &error));
    CHECK_EQ(error, std::string());
    CHECK_EQ(factions.factions.size(), size_t(6));
    CHECK_EQ(Warnings(factions.warnings, "faction_prop.ini"), 1);
    for (const fl::Faction& faction : factions.factions) {
        CHECK(faction.legality == fl::Legality::Unknown);
        CHECK(faction.scansFor.empty());
    }
}

TEST(factions_need_initialworld)
{
    fl::GameFiles files = Files();
    files.initialWorld = MiniInstall() / "DATA" / "no_such_file.ini";
    fl::Factions factions;
    std::string error;
    CHECK(!fl::LoadFactions(files, &factions, &error));
    CHECK(error.find("no_such_file.ini") != std::string::npos);
    CHECK(factions.factions.empty());
}

// --- in the index --------------------------------------------------------------------------------
TEST(index_names_the_factions)
{
    const fl::Index& index = MiniIndex();
    CHECK_EQ(index.factions.factions.size(), size_t(6));
    CHECK_EQ(index.factionNames.size(), size_t(6));
    if (index.factionNames.size() == 6) {
        CHECK_EQ(index.factionNames[0], std::string("Alpha Navy"));
        CHECK_EQ(index.factionNames[2], std::string("Bandits"));
        CHECK_EQ(index.factionNames[5], std::string());  // a name of nothing but a space is no name
    }
}

TEST(index_knows_who_owns_each_base)
{
    const fl::Index& index = MiniIndex();
    CHECK_EQ(index.baseOwner.size(), size_t(4));
    if (index.baseOwner.size() == 4) {
        CHECK_EQ(index.baseOwner[0], 0);   // the navy
        CHECK_EQ(index.baseOwner[1], 1);   // the police, "LI_P_GRP" in the file
        CHECK_EQ(index.baseOwner[2], -1);  // names a faction that does not exist
        CHECK_EQ(index.baseOwner[3], -1);  // no object in the system is this base
    }
    CHECK_EQ(Warnings(index.warnings, "base Cc01_01_Base belongs to unknown faction 'nobody_grp'"), 1);
}

TEST(index_knows_who_flies_in_each_system)
{
    const fl::Index& index = MiniIndex();
    CHECK_EQ(index.systemFactions.size(), size_t(5));
    if (index.systemFactions.size() == 5) {
        CHECK(index.systemFactions[0] == (std::vector<int>{0, 1, 2, 5}));
        CHECK(index.systemFactions[1] == (std::vector<int>{2, 3}));  // and the unknown one left out
        CHECK(index.systemFactions[2] == (std::vector<int>{2}));
        CHECK(index.systemFactions[3].empty());
        CHECK(index.systemFactions[4].empty());
    }
    CHECK_EQ(Warnings(index.warnings, "unknown faction 'nobody_grp' flies in Bb01"), 1);
}

TEST(index_knows_who_scans_for_each_good)
{
    const fl::Index& index = MiniIndex();
    CHECK_EQ(index.goodScans.size(), index.goods.goods.size());
    const auto scans = [&](const char* nickname) {
        std::string out;
        const int good = index.goods.FindGood(nickname);
        if (good < 0 || static_cast<size_t>(good) >= index.goodScans.size())
            return std::string("(not there)");
        for (const fl::Index::Scan& scan : index.goodScans[static_cast<size_t>(good)])
            out += (out.empty() ? "" : " ") + std::to_string(scan.faction) + ":" + std::to_string(scan.keenness);
        return out;
    };
    CHECK_EQ(scans("commodity_gold"), std::string("0:1 1:2 2:2 3:2 5:3"));  // the bandits once, at their keenest
    CHECK_EQ(scans("commodity_water"), std::string("2:0"));
    CHECK_EQ(scans("commodity_engines"), std::string());
    CHECK_EQ(scans("nameless_good"), std::string("3:1"));  // named by its equipment entry
    CHECK_EQ(Warnings(index.warnings, "commodity_unknown_cargo"), 1);
}

TEST(index_gathers_what_was_left_out_of_the_factions)
{
    CHECK_EQ(Warnings(MiniIndex().warnings, "faction LI_N_GRP is defined more than once"), 1);
}

TEST(index_builds_without_any_faction_data)
{
    fl::Index index;
    std::string error;
    CHECK(fl::BuildIndex(InstallWithout("no-initialworld", "InitialWorld.ini"), &index, &error));
    CHECK_EQ(index.universe.bases.size(), size_t(4));
    CHECK(index.factions.factions.empty());
    CHECK(index.factionNames.empty());
    // The lists that go with bases, systems and goods still have an entry for each.
    CHECK(index.baseOwner == (std::vector<int>{-1, -1, -1, -1}));
    CHECK_EQ(index.systemFactions.size(), size_t(5));
    CHECK_EQ(index.goodScans.size(), index.goods.goods.size());
    CHECK(Warnings(index.warnings, "InitialWorld.ini") >= 1);
    // One missing file is one piece of news, not one for each base and system that names a faction.
    CHECK_EQ(Warnings(index.warnings, "unknown faction"), 0);
    CHECK(fl::ScannersOnWay(index, index.goods.FindGood("commodity_gold"), {0, 1, 2}, index.systemFactions).empty());
}

// --- what a base's infocard says -------------------------------------------------------------------
TEST(description_joins_the_facts_and_the_story)
{
    CHECK_EQ(BaseText("Aa01_01_Base"), std::string("DIAMETER: 12 km\nTERRAIN: Test\n\nAlpha was settled first."));
}

TEST(description_of_a_base_with_one_part)
{
    CHECK_EQ(BaseText("Bb01_01_Base"), std::string("CLASS: Beta"));  // the card it is joined to does not exist
}

TEST(description_of_a_base_without_text_is_empty)
{
    CHECK_EQ(BaseText("Cc01_01_Base"), std::string());  // names a card that does not exist
    CHECK_EQ(BaseText("Dd01_01_Base"), std::string());  // names none
    CHECK_EQ(MiniIndex().BaseDescription(-1), std::string());
    CHECK_EQ(MiniIndex().BaseDescription(4), std::string());
    CHECK_EQ(fl::Index().BaseDescription(0), std::string());  // nothing loaded at all
}

TEST(description_without_infocardmap_is_the_first_part)
{
    fl::Index index;
    std::string error;
    CHECK(fl::BuildIndex(InstallWithout("no-infocardmap", "interface/infocardmap.ini"), &index, &error));
    CHECK_EQ(index.BaseDescription(0), std::string("DIAMETER: 12 km\nTERRAIN: Test"));
    CHECK_EQ(Warnings(index.warnings, "infocardmap.ini"), 1);
}

// --- who wants the cargo --------------------------------------------------------------------------
TEST(scanners_come_lawful_first_then_keenest_then_by_name)
{
    const fl::Index& index = MiniIndex();
    const int gold = index.goods.FindGood("commodity_gold");
    const std::vector<fl::Scanner> scanners = fl::ScannersOnWay(index, gold, {0, 1, 2}, index.systemFactions);
    // Anglers before Bandits: as keen, and the name decides, not the order in the file.
    CHECK_EQ(Describe(index, scanners), std::string("li_p_grp 2, li_n_grp 1, fc_uk_grp 3, fc_a_grp 2, FC_B_grp 2"));
    if (scanners.size() == 5) {
        CHECK(scanners[0].lawful);
        CHECK(scanners[1].lawful);
        CHECK(!scanners[2].lawful);  // nothing says whether it is: counted as not
        CHECK(!scanners[3].lawful);
        CHECK(scanners[0].systems == (std::vector<int>{0}));
        CHECK(scanners[3].systems == (std::vector<int>{1}));
        CHECK(scanners[4].systems == (std::vector<int>{0, 1, 2}));
    }
}

TEST(scanners_list_their_systems_in_the_order_of_the_way)
{
    const fl::Index& index = MiniIndex();
    const int gold = index.goods.FindGood("commodity_gold");
    const std::vector<fl::Scanner> back = fl::ScannersOnWay(index, gold, {3, 2, 1}, index.systemFactions);
    CHECK_EQ(Describe(index, back), std::string("fc_a_grp 2, FC_B_grp 2"));  // the ones in Aa01 are not met
    if (back.size() == 2)
        CHECK(back[1].systems == (std::vector<int>{2, 1}));
    // There and back again: a system passed twice is still one system.
    const std::vector<fl::Scanner> round = fl::ScannersOnWay(index, gold, {2, 1, 2}, index.systemFactions);
    CHECK(round.size() == 2 && round[1].systems == (std::vector<int>{2, 1}));
}

TEST(scanners_want_only_what_they_list)
{
    const fl::Index& index = MiniIndex();
    CHECK_EQ(Describe(index, fl::ScannersOnWay(index, index.goods.FindGood("commodity_water"), {0, 1, 2}, index.systemFactions)), std::string("FC_B_grp 0"));
    CHECK(fl::ScannersOnWay(index, index.goods.FindGood("commodity_engines"), {0, 1, 2}, index.systemFactions).empty());
}

TEST(scanners_need_a_way_and_a_good)
{
    const fl::Index& index = MiniIndex();
    const int gold = index.goods.FindGood("commodity_gold");
    CHECK(fl::ScannersOnWay(index, gold, {}, index.systemFactions).empty());
    CHECK(fl::ScannersOnWay(index, gold, {3, 4}, index.systemFactions).empty());   // nobody flies there
    CHECK(fl::ScannersOnWay(index, gold, {-1, 99}, index.systemFactions).empty());  // no such systems
    CHECK(fl::ScannersOnWay(index, -1, {0}, index.systemFactions).empty());
    CHECK(fl::ScannersOnWay(index, 999, {0}, index.systemFactions).empty());
}

// --- who of them flies patrols: only those look into holds ------------------------------------------
namespace {

const fl::PatrolMap& MiniPatrols()
{
    static fl::PatrolMap map;
    static bool loaded = false;
    if (!loaded) {
        fl::LoadPatrols(MiniIndex(), &map);
        loaded = true;
    }
    return map;
}

}  // namespace

TEST(scanners_are_those_who_fly_patrols)
{
    // The Navy and the Police patrol in Alpha, the Anglers in Beta, the Bandits in Gamma. The Bandits
    // fly in Alpha and Beta too, and the faction without a name in Alpha, but no patrols.
    const fl::Index& index = MiniIndex();
    CHECK(fl::PatrolsKnown(MiniPatrols()));
    const std::vector<std::vector<int>> patrolling = fl::PatrolsThatScan(MiniPatrols());
    CHECK_EQ(patrolling.size(), index.universe.systems.size());
    const int gold = index.goods.FindGood("commodity_gold");
    const std::vector<fl::Scanner> scanners = fl::ScannersOnWay(index, gold, {0, 1, 2}, patrolling);
    CHECK_EQ(Describe(index, scanners), std::string("li_p_grp 2, li_n_grp 1, fc_a_grp 2, FC_B_grp 2"));
    if (scanners.size() == 4) {
        CHECK(scanners[0].systems == (std::vector<int>{0}));
        CHECK(scanners[1].systems == (std::vector<int>{0}));
        CHECK(scanners[2].systems == (std::vector<int>{1}));
        CHECK(scanners[3].systems == (std::vector<int>{2}));
    }
    CHECK_EQ(Describe(index, fl::ScannersOnWay(index, gold, {1}, patrolling)), std::string("fc_a_grp 2"));
    CHECK(fl::ScannersOnWay(index, gold, {3, 4}, patrolling).empty());
    CHECK(fl::ScannersOnWay(index, gold, {0, 1}, {}).empty());  // nobody is known to patrol anywhere
}

TEST(scanners_need_a_chance_to_scan)
{
    fl::PatrolMap map = MiniPatrols();
    const int navy = MiniIndex().factions.Find("li_n_grp");
    map.habits[static_cast<size_t>(navy)].scanChance = 0.0;  // flies there and never looks
    const std::vector<std::vector<int>> patrolling = fl::PatrolsThatScan(map);
    CHECK(!patrolling.empty() && patrolling[0] == (std::vector<int>{MiniIndex().factions.Find("li_p_grp")}));
}

TEST(patrols_that_could_not_be_read_are_not_known)
{
    fl::PatrolMap map;
    map.systems.resize(3);
    CHECK(fl::PatrolsKnown(map));  // read, and there are none
    map.warnings.push_back("where the patrols fly could not be read");
    CHECK(!fl::PatrolsKnown(map));
    map.systems[1].stretches.emplace_back();  // something is missing, but not all of it
    CHECK(fl::PatrolsKnown(map));

    // Along a way: known if every system of it is.
    map.systems[2].known = false;
    CHECK(fl::PatrolsKnown(map, {0, 1}) && fl::PatrolsKnown(map, {}));
    CHECK(!fl::PatrolsKnown(map, {0, 2, 1}) && !fl::PatrolsKnown(map, {2}));
    CHECK(!fl::PatrolsKnown(map, {0, 7}) && !fl::PatrolsKnown(map, {-1}));  // no such system
    map.systems[1].stretches.clear();
    CHECK(!fl::PatrolsKnown(map, {0, 1}));  // nothing was read at all
}
