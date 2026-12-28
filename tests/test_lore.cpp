#include "testing.h"

#include "fixture_install.h"
#include "fldata/lore.h"
#include "fldata/resources.h"
#include "fldata/universe.h"

#include <algorithm>
#include <fstream>

namespace {

namespace fs = std::filesystem;

// Every point of the story, in order, with the number the game gives it.
struct Point {
    const char* name;
    int number;
};
const Point kPoints[] = {
    {"base_0_rank", 0},
    {"mission_01a_loaded", 1},  {"mission_01a_accepted", 2},
    {"mission_01b_loaded", 3},  {"mission_01b_accepted", 4},  {"freetime_01_02", 5},
    {"mission_02_loaded", 7},   {"mission_02_accepted", 8},   {"freetime_02_03", 9},
    {"mission_03_loaded", 10},  {"mission_03_accepted", 11},  {"freetime_03_04", 12},
    {"mission_04_loaded", 13},  {"mission_04_accepted", 14},  {"freetime_04_05", 15},
    {"mission_05_loaded", 16},  {"mission_05_accepted", 17},  {"freetime_05_06", 18},
    {"mission_06_loaded", 19},  {"mission_06_accepted", 20},  {"freetime_06_07", 21},
    {"mission_07_loaded", 22},  {"mission_07_accepted", 23},  {"freetime_07_08", 24},
    {"mission_08_loaded", 25},  {"mission_08_accepted", 26},  {"freetime_08_09", 27},
    {"mission_09_loaded", 28},  {"mission_09_accepted", 29},  {"freetime_09_10", 30},
    {"mission_10_loaded", 31},  {"mission_10_accepted", 32},  {"freetime_10_11", 33},
    {"mission_11_loaded", 34},  {"mission_11_accepted", 35},  {"freetime_11_12", 36},
    {"mission_12_loaded", 37},  {"mission_12_accepted", 38},  {"freetime_12_13", 39},
    {"mission_13_loaded", 40},  {"mission_13_accepted", 41},
    {"mission_end", 42},
};

fl::Lore Loaded()
{
    fl::Lore lore;
    fl::LoadLore(MiniInstall() / "DATA", &lore);
    return lore;
}

int Warnings(const fl::Lore& lore, const char* text)
{
    return static_cast<int>(std::count_if(lore.warnings.begin(), lore.warnings.end(),
                                          [text](const std::string& w) { return w.find(text) != std::string::npos; }));
}

// A data folder of its own for a test, under the build's mini install. Null leaves a file out.
fs::path DataWith(const char* name, const char* mbases, const char* news)
{
    const fs::path data = MiniInstall() / "scratch" / name;
    std::error_code ec;
    fs::remove_all(data, ec);
    fs::create_directories(data / "MISSIONS", ec);
    if (mbases != nullptr)
        std::ofstream(data / "MISSIONS" / "mbases.ini", std::ios::binary) << mbases;
    if (news != nullptr)
        std::ofstream(data / "MISSIONS" / "news.ini", std::ios::binary) << news;
    return data;
}

void LoadTexts(fl::Resources* resources)
{
    fl::GameFiles files;
    std::string error;
    CHECK(fl::LocateGameFiles(MiniExe(), &files, &error));
    resources->Load(files.resourceDlls, nullptr);
}

}  // namespace

// --- the people at a base ----------------------------------------------------------------------
TEST(lore_lists_the_bases_with_their_owners)
{
    const fl::Lore lore = Loaded();
    CHECK_EQ(lore.bases.size(), size_t(4));  // three with an [MBase], one that only news.ini names
    const fl::BaseLore* alpha = lore.Find("Aa01_01_Base");
    CHECK(alpha != nullptr);
    if (alpha != nullptr) {
        CHECK_EQ(alpha->base, std::string("Aa01_01_Base"));
        CHECK_EQ(alpha->localFaction, std::string("co_alpha_grp"));
    }
    const fl::BaseLore* gamma = lore.Find("Cc01_01_Base");
    CHECK(gamma != nullptr);
    if (gamma != nullptr) {
        CHECK(gamma->rumours.empty());
        CHECK(gamma->news.empty());
    }
}

TEST(lore_a_base_is_found_in_any_case)
{
    const fl::Lore lore = Loaded();
    CHECK(lore.Find("AA01_01_BASE") != nullptr);
    CHECK(lore.Find("Bb01_01_Base") != nullptr);  // "bb01_01_base" in the file
    CHECK(lore.Find("AA01_01_BASE") == lore.Find("aa01_01_base"));
    CHECK(lore.Find("Dd01_01_Base") == nullptr);  // in the universe, but in neither file
    CHECK(lore.Find("") == nullptr);
}

TEST(lore_rumours_carry_who_tells_them_and_when)
{
    const fl::Lore lore = Loaded();
    const fl::BaseLore* alpha = lore.Find("Aa01_01_Base");
    CHECK(alpha != nullptr);
    if (alpha == nullptr) return;
    CHECK_EQ(alpha->rumours.size(), size_t(3));
    if (alpha->rumours.size() != 3) return;

    const fl::Rumour& always = alpha->rumours[0];
    CHECK_EQ(always.ids, 131092u);
    CHECK_EQ(always.faction, std::string("co_alpha_grp"));
    CHECK_EQ(always.standingNeeded, 2);
    CHECK_EQ(always.from, std::string("base_0_rank"));
    CHECK_EQ(always.to, std::string("mission_end"));

    const fl::Rumour& early = alpha->rumours[1];
    CHECK_EQ(early.ids, 131093u);
    CHECK_EQ(early.standingNeeded, 1);
    CHECK_EQ(early.from, std::string("mission_01a_loaded"));  // "Mission_01a_Loaded" in the file
    CHECK_EQ(early.to, std::string("mission_01a_accepted"));

    CHECK_EQ(alpha->rumours[2].ids, 131094u);
    CHECK_EQ(alpha->rumours[2].faction, std::string("co_beta_grp"));
}

TEST(lore_a_rumour_two_people_tell_is_listed_once)
{
    const fl::Lore lore = Loaded();
    const fl::BaseLore* alpha = lore.Find("Aa01_01_Base");
    CHECK(alpha != nullptr);
    if (alpha == nullptr) return;
    const auto told = std::count_if(alpha->rumours.begin(), alpha->rumours.end(), [](const fl::Rumour& r) { return r.ids == 131092u; });
    CHECK_EQ(told, 1);
}

// One of them tells it from freetime_01_02 to mission_02_accepted, the other from
// mission_02_loaded to freetime_02_03: at this base it is heard from the first to the last.
TEST(lore_a_rumour_told_at_different_times_covers_them_all)
{
    const fl::Lore lore = Loaded();
    const fl::BaseLore* beta = lore.Find("Bb01_01_Base");
    CHECK(beta != nullptr);
    if (beta == nullptr) return;
    CHECK_EQ(beta->rumours.size(), size_t(1));
    if (beta->rumours.size() != 1) return;
    CHECK_EQ(beta->rumours[0].from, std::string("freetime_01_02"));
    CHECK_EQ(beta->rumours[0].to, std::string("freetime_02_03"));
    CHECK_EQ(beta->rumours[0].faction, std::string("co_beta_grp"));  // the first teller's
    CHECK_EQ(beta->rumours[0].standingNeeded, 1);
}

TEST(lore_what_people_sell_is_not_a_rumour)
{
    const fl::Lore lore = Loaded();
    CHECK(!lore.bases.empty());
    for (const fl::BaseLore& base : lore.bases)
        for (const fl::Rumour& rumour : base.rumours)
            CHECK(rumour.ids != 131095u && rumour.ids != 65616u);
}

TEST(lore_lines_that_make_no_sense_are_left_out_with_a_warning)
{
    const fl::Lore lore = Loaded();
    CHECK_EQ(Warnings(lore, "stray_person"), 1);        // before any [MBase]
    CHECK_EQ(Warnings(lore, "aa0101_two"), 3);          // too few fields, no id, no such point
    CHECK_EQ(Warnings(lore, "mission_99_loaded"), 1);
    CHECK_EQ(Warnings(lore, "Nowhere_Base"), 1);
    CHECK_EQ(lore.warnings.size(), size_t(7));          // and the two news items below
}

TEST(lore_a_base_listed_twice_adds_up)
{
    fl::Lore lore;
    fl::LoadLore(DataWith("lore-twice",
                          "[MBase]\nnickname = one\nlocal_faction = a_grp\n"
                          "[GF_NPC]\nnickname = p1\naffiliation = a_grp\nrumor = base_0_rank, mission_end, 1, 7\n"
                          "[MBase]\nnickname = ONE\nlocal_faction = b_grp\n"
                          "[GF_NPC]\nnickname = p2\naffiliation = b_grp\nrumor = base_0_rank, mission_end, 1, 8\n",
                          ""), &lore);
    CHECK_EQ(lore.bases.size(), size_t(1));
    if (lore.bases.size() == 1) {
        CHECK_EQ(lore.bases[0].rumours.size(), size_t(2));
        CHECK_EQ(lore.bases[0].localFaction, std::string("a_grp"));
    }
}

// How many of a base's rumours are on show at a point of the story.
int OnShowAt(const fl::BaseLore& base, const char* point)
{
    int count = 0;
    for (const fl::Rumour& rumour : base.rumours)
        count += fl::OnShow(rumour.from, rumour.to, fl::StoryPoint(point));
    return count;
}

TEST(lore_a_rumour_is_not_on_show_between_two_tellers_stretches)
{
    // Two people tell the same text, one early in the story and one late. In between nobody at
    // the base tells it, so the base's page must not either.
    fl::Lore lore;
    fl::LoadLore(DataWith("lore-gap",
                          "[MBase]\nnickname = one\n"
                          "[GF_NPC]\nnickname = p1\naffiliation = a_grp\nrumor = mission_02_loaded, mission_02_accepted, 1, 7\n"
                          "[GF_NPC]\nnickname = p2\naffiliation = b_grp\nrumor = mission_10_loaded, mission_10_accepted, 1, 7\n",
                          ""), &lore);
    const fl::BaseLore* one = lore.Find("one");
    CHECK(one != nullptr);
    if (one == nullptr)
        return;
    CHECK_EQ(OnShowAt(*one, "mission_02_loaded"), 1);
    CHECK_EQ(OnShowAt(*one, "freetime_05_06"), 0);
    CHECK_EQ(OnShowAt(*one, "mission_10_accepted"), 1);
    CHECK_EQ(OnShowAt(*one, "freetime_10_11"), 0);
    // Each stretch keeps its own teller.
    for (const fl::Rumour& rumour : one->rumours)
        CHECK_EQ(rumour.faction, std::string(fl::StoryPoint(rumour.from) < 20 ? "a_grp" : "b_grp"));
}

TEST(lore_stretches_of_one_rumour_that_meet_are_one)
{
    // Told by three people whose stretches follow on from each other, the third filling the gap
    // between the first two: one entry, never two on show at once.
    fl::Lore lore;
    fl::LoadLore(DataWith("lore-meet",
                          "[MBase]\nnickname = one\n"
                          "[GF_NPC]\nnickname = p1\naffiliation = a_grp\nrumor = mission_02_loaded, mission_02_accepted, 1, 7\n"
                          "[GF_NPC]\nnickname = p2\naffiliation = b_grp\nrumor = mission_03_accepted, freetime_03_04, 1, 7\n"
                          "[GF_NPC]\nnickname = p3\naffiliation = c_grp\nrumor = freetime_02_03, mission_03_loaded, 1, 7\n",
                          ""), &lore);
    const fl::BaseLore* one = lore.Find("one");
    CHECK(one != nullptr);
    if (one == nullptr)
        return;
    CHECK_EQ(one->rumours.size(), size_t(1));
    for (const char* point : {"mission_02_loaded", "mission_02_accepted", "freetime_02_03", "mission_03_loaded", "mission_03_accepted", "freetime_03_04"})
        CHECK_EQ(OnShowAt(*one, point), 1);
    CHECK_EQ(OnShowAt(*one, "mission_04_loaded"), 0);
    if (!one->rumours.empty())
        CHECK_EQ(one->rumours[0].faction, std::string("a_grp"));  // the first teller stands
}

TEST(lore_people_after_an_mbase_without_a_name_belong_to_nobody)
{
    fl::Lore lore;
    fl::LoadLore(DataWith("lore-nameless",
                          "[MBase]\nnickname = one\n"
                          "[MBase]\nlocal_faction = a_grp\n"
                          "[GF_NPC]\nnickname = p1\nrumor = base_0_rank, mission_end, 1, 7\n",
                          ""), &lore);
    const fl::BaseLore* one = lore.Find("one");
    CHECK(one != nullptr && one->rumours.empty());  // not handed to the base before it
    CHECK_EQ(Warnings(lore, "p1"), 1);
}

TEST(lore_ids_have_to_be_whole_positive_numbers_that_fit)
{
    fl::Lore lore;
    fl::LoadLore(DataWith("lore-ids",
                          "[MBase]\nnickname = one\n"
                          "[GF_NPC]\nnickname = p1\n"
                          "rumor = base_0_rank, mission_end, 1, 0\n"
                          "rumor = base_0_rank, mission_end, 1, -5\n"
                          "rumor = base_0_rank, mission_end, 1, 4294967296\n"
                          "rumor = base_0_rank, mission_end, 1,\n"
                          "rumor\n"
                          "rumor = base_0_rank, mission_end, 1, 4294967295\n",
                          ""), &lore);
    const fl::BaseLore* one = lore.Find("one");
    CHECK(one != nullptr && one->rumours.size() == 1);
    if (one != nullptr && one->rumours.size() == 1)
        CHECK_EQ(one->rumours[0].ids, 4294967295u);
    CHECK_EQ(Warnings(lore, "p1"), 5);
}

// --- the news screen ---------------------------------------------------------------------------
TEST(lore_news_items_are_listed_in_file_order)
{
    const fl::Lore lore = Loaded();
    CHECK_EQ(lore.news.size(), size_t(4));
    if (lore.news.size() != 4) return;
    CHECK_EQ(lore.news[0].headline, 65616u);
    CHECK_EQ(lore.news[0].text, 65617u);
    CHECK_EQ(lore.news[0].from, std::string("base_0_rank"));
    CHECK_EQ(lore.news[0].to, std::string("mission_end"));
    CHECK_EQ(lore.news[0].icon, std::string("world"));
    CHECK_EQ(lore.news[1].from, std::string("mission_02_loaded"));
    CHECK_EQ(lore.news[1].to, std::string("mission_02_accepted"));  // "Mission_02_Accepted" in the file
    CHECK_EQ(lore.news[1].icon, std::string("critical"));
    CHECK_EQ(lore.news[2].headline, 65620u);
    CHECK_EQ(lore.news[3].headline, 65626u);
}

TEST(lore_a_base_shows_every_item_that_names_it)
{
    const fl::Lore lore = Loaded();
    const fl::BaseLore* alpha = lore.Find("Aa01_01_Base");
    const fl::BaseLore* beta = lore.Find("Bb01_01_Base");
    CHECK(alpha != nullptr && alpha->news == (std::vector<int>{0, 1}));
    CHECK(beta != nullptr && beta->news == (std::vector<int>{0, 3}));  // named in other letters, and named twice
}

TEST(lore_an_item_for_a_base_nobody_knows_harms_nothing)
{
    const fl::Lore lore = Loaded();
    const fl::BaseLore* nowhere = lore.Find("Nowhere_Base");
    CHECK(nowhere != nullptr);
    if (nowhere == nullptr) return;
    CHECK(nowhere->news == (std::vector<int>{2}));
    CHECK(nowhere->rumours.empty());
    CHECK_EQ(nowhere->localFaction, std::string());
}

TEST(lore_an_item_that_does_not_say_when_it_is_shown_is_left_out)
{
    const fl::Lore lore = Loaded();
    CHECK(!lore.news.empty());
    for (const fl::NewsItem& item : lore.news)
        CHECK(item.headline != 65622u && item.headline != 65624u);
    CHECK_EQ(Warnings(lore, "65622"), 1);
    CHECK_EQ(Warnings(lore, "65624"), 1);
}

TEST(lore_an_item_with_nothing_to_read_is_left_out)
{
    fl::Lore lore;
    fl::LoadLore(DataWith("lore-empty-news", "[MBase]\nnickname = one\n",
                          "[NewsItem]\nrank = base_0_rank, mission_end\nbase = one\n"
                          "[NewsItem]\nrank = base_0_rank, mission_end\nheadline = 9\nbase = one\n"), &lore);
    CHECK_EQ(lore.news.size(), size_t(1));  // a headline alone is still news
    CHECK_EQ(lore.warnings.size(), size_t(1));
}

// --- missing files -----------------------------------------------------------------------------
TEST(lore_without_mbases_the_news_is_still_there)
{
    fl::Lore lore;
    fl::LoadLore(DataWith("lore-no-mbases", nullptr,
                          "[NewsItem]\nrank = base_0_rank, mission_end\nheadline = 9\ntext = 10\nbase = one\nbase = two\n"), &lore);
    CHECK_EQ(lore.warnings.size(), size_t(1));  // the file, and not every base as well
    CHECK_EQ(Warnings(lore, "mbases.ini"), 1);
    const fl::BaseLore* two = lore.Find("two");
    CHECK(two != nullptr && two->news.size() == 1);
}

TEST(lore_without_news_the_rumours_are_still_there)
{
    fl::Lore lore;
    fl::LoadLore(DataWith("lore-no-news",
                          "[MBase]\nnickname = one\n[GF_NPC]\nnickname = p1\nrumor = base_0_rank, mission_end, 1, 7\n", nullptr), &lore);
    CHECK_EQ(lore.warnings.size(), size_t(1));
    CHECK_EQ(Warnings(lore, "news.ini"), 1);
    const fl::BaseLore* one = lore.Find("one");
    CHECK(one != nullptr && one->rumours.size() == 1);
}

TEST(lore_without_either_file_there_is_nothing_and_two_warnings)
{
    fl::Lore lore = Loaded();  // what was in it before goes
    fl::LoadLore(DataWith("lore-neither", nullptr, nullptr), &lore);
    CHECK_EQ(lore.warnings.size(), size_t(2));
    CHECK(lore.bases.empty());
    CHECK(lore.news.empty());
    CHECK(lore.Find("Aa01_01_Base") == nullptr);
}

TEST(lore_a_file_of_nonsense_does_no_harm)
{
    fl::Lore lore;
    fl::LoadLore(DataWith("lore-nonsense", "rumor = 1\n[[[\n=\n[GF_NPC]\n[MBase]\nnickname\n[GF_NPC]\nrumor = ,,,\n",
                          "\x01\x02\xFF[NewsItem\nrank\nbase\nheadline = x\n[NewsItem]\nrank = ,\nbase = \n"), &lore);
    CHECK(lore.bases.empty());
    CHECK(lore.news.empty());
    CHECK(!lore.warnings.empty());
}

// --- the bases that only a mission puts into space ----------------------------------------------
TEST(lore_whose_a_base_is_that_a_mission_brings)
{
    const fs::path data = DataWith("lore-missions", "", "");
    std::error_code ec;
    const auto mission = [&](const char* folder, const char* file, const char* text) {
        fs::create_directories(data / "MISSIONS" / folder, ec);
        std::ofstream(data / "MISSIONS" / folder / file, std::ios::binary) << text;
    };
    mission("M06", "m06.ini", "[MsnSolar]\nnickname = Br05_02\nfaction = FC_q_grp\nbase = Br05_02_Base\n[MsnSolar]\nnickname = rock\nfaction = fc_x_grp\n");
    mission("M10", "m10.ini", "[MsnSolar]\nbase = br05_02_base\nfaction = fc_other_grp\n[MsnSolar]\nbase = Rh02_07_Base\n");
    mission("Mine", "mine.ini", "[MsnSolar]\nbase = Nowhere_Base\nfaction = fc_x_grp\n");  // no mission's folder
    fs::create_directories(data / "UNIVERSE", ec);
    std::ofstream(data / "UNIVERSE" / "missioncreatedsolars.ini", std::ios::binary)
        << "[MissionCreatedSolar]\nbase = BR05_02_base\nids_info = 458954\n[MissionCreatedSolar]\nbase = St01_02_base\nids_info = 66227\n";
    fl::Lore lore;
    fl::LoadLore(data, &lore);
    CHECK_EQ(lore.warnings.size(), size_t(0));
    CHECK(lore.missionsRead);
    CHECK_EQ(lore.storyBases.size(), size_t(3));
    const fl::StoryBase* const glorious = lore.FindStoryBase("br05_02_BASE");
    CHECK(glorious != nullptr && glorious->faction == "fc_q_grp" && glorious->idsInfo == 458954u);  // the first mission's word
    const fl::StoryBase* const unnamed = lore.FindStoryBase("Rh02_07_Base");
    CHECK(unnamed != nullptr && unnamed->faction.empty() && unnamed->idsInfo == 0u);
    const fl::StoryBase* const described = lore.FindStoryBase("St01_02_Base");
    CHECK(described != nullptr && described->faction.empty() && described->idsInfo == 66227u);
    CHECK(lore.FindStoryBase("Nowhere_Base") == nullptr && lore.FindStoryBase("") == nullptr);
    CHECK(lore.bases.empty());  // they are no base with something to say because of that
}

TEST(lore_a_mission_that_cannot_be_read_is_told_of)
{
    const fs::path data = DataWith("lore-missions-missing", "", "");
    std::error_code ec;
    fs::create_directories(data / "MISSIONS" / "M01A", ec);
    fs::create_directories(data / "MISSIONS" / "M02", ec);
    std::ofstream(data / "MISSIONS" / "M02" / "m02.ini", std::ios::binary) << "[MsnSolar]\nbase = A_Base\nfaction = a_grp\n";
    fl::Lore lore;
    fl::LoadLore(data, &lore);
    CHECK(!lore.missionsRead);
    CHECK_EQ(Warnings(lore, "M01A.ini"), 1);
    CHECK(lore.FindStoryBase("A_Base") != nullptr);  // the others are read all the same

    std::ofstream(data / "MISSIONS" / "M01A" / "m01a.ini", std::ios::binary) << std::string("BINI\x01\0\0\0\xFF\xFF\xFF\x7F", 12) << "damaged";
    fl::LoadLore(data, &lore);
    CHECK(!lore.missionsRead);
    CHECK_EQ(lore.warnings.size(), size_t(1));
    CHECK(Loaded().missionsRead && Loaded().storyBases.empty());  // no missions at all: nothing is amiss
}

// --- the story ---------------------------------------------------------------------------------
TEST(story_every_point_has_its_place)
{
    int before = -1;
    for (const Point& point : kPoints) {
        CHECK_EQ(fl::StoryPoint(point.name), point.number);
        CHECK(fl::StoryPoint(point.name) > before);
        before = fl::StoryPoint(point.name);
    }
}

TEST(story_names_are_known_in_any_case_and_others_are_not)
{
    CHECK_EQ(fl::StoryPoint("Mission_06_Loaded"), 19);
    CHECK_EQ(fl::StoryPoint("MISSION_END"), 42);
    CHECK_EQ(fl::StoryPoint(""), -1);
    CHECK_EQ(fl::StoryPoint("mission_14_loaded"), -1);
    CHECK_EQ(fl::StoryPoint("mission_06"), -1);
    CHECK_EQ(fl::StoryPoint("No_Mission"), -1);
    CHECK_EQ(fl::StoryPoint("mission_06_loaded "), -1);
}

// Every pair of [StoryInfo] Mission and MissionNum found in real saves.
TEST(story_reached_for_the_pairs_seen_in_real_saves)
{
    CHECK_EQ(fl::StoryReached("Mission_01a", 1), fl::StoryPoint("mission_01a_loaded"));
    CHECK_EQ(fl::StoryReached("Mission_01a", 2), fl::StoryPoint("mission_01a_accepted"));
    CHECK_EQ(fl::StoryReached("Mission_01b", 4), fl::StoryPoint("mission_01b_accepted"));
    CHECK_EQ(fl::StoryReached("No_Mission", 5), fl::StoryPoint("freetime_01_02"));
    CHECK_EQ(fl::StoryReached("Mission_02", 8), fl::StoryPoint("mission_02_accepted"));
    CHECK_EQ(fl::StoryReached("No_Mission", 9), fl::StoryPoint("freetime_02_03"));
    CHECK_EQ(fl::StoryReached("Mission_03", 10), fl::StoryPoint("mission_03_loaded"));
    CHECK_EQ(fl::StoryReached("Mission_03", 11), fl::StoryPoint("mission_03_accepted"));
    CHECK_EQ(fl::StoryReached("Mission_04", 13), fl::StoryPoint("mission_04_loaded"));
    CHECK_EQ(fl::StoryReached("Mission_04", 14), fl::StoryPoint("mission_04_accepted"));
    CHECK_EQ(fl::StoryReached("No_Mission", 15), fl::StoryPoint("freetime_04_05"));
    CHECK_EQ(fl::StoryReached("Mission_05", 17), fl::StoryPoint("mission_05_accepted"));
    CHECK_EQ(fl::StoryReached("Mission_06", 19), fl::StoryPoint("mission_06_loaded"));
    CHECK(fl::StoryPoint("mission_06_loaded") > 0);
}

TEST(story_reached_between_missions_needs_a_number_that_lies_between_missions)
{
    CHECK_EQ(fl::StoryReached("No_Mission", 12), fl::StoryPoint("freetime_03_04"));
    CHECK_EQ(fl::StoryReached("no_mission", 39), fl::StoryPoint("freetime_12_13"));
    CHECK_EQ(fl::StoryReached("No_Mission", 42), fl::StoryPoint("mission_end"));
    CHECK(fl::StoryPoint("mission_end") == 42);
    CHECK_EQ(fl::StoryReached("No_Mission", 0), -1);   // also what a save without the number gives
    CHECK_EQ(fl::StoryReached("No_Mission", 6), -1);   // no point has it
    CHECK_EQ(fl::StoryReached("No_Mission", 17), -1);  // in the middle of a mission, says the number
    CHECK_EQ(fl::StoryReached("No_Mission", 43), -1);
    CHECK_EQ(fl::StoryReached("No_Mission", -1), -1);
}

TEST(story_reached_in_a_mission_is_never_more_than_its_name_and_number_bear_out)
{
    const int loaded = fl::StoryPoint("mission_06_loaded");
    CHECK_EQ(loaded, 19);
    CHECK_EQ(fl::StoryReached("mission_06", 20), fl::StoryPoint("mission_06_accepted"));  // any case
    CHECK_EQ(fl::StoryReached("Mission_06", 0), loaded);    // no number
    CHECK_EQ(fl::StoryReached("Mission_06", -3), loaded);
    CHECK_EQ(fl::StoryReached("Mission_06", 21), loaded);   // the number says further than the name does
    CHECK_EQ(fl::StoryReached("Mission_06", 42), loaded);
    CHECK_EQ(fl::StoryReached("Mission_06", 999), loaded);
    CHECK_EQ(fl::StoryReached("Mission_06", 15), fl::StoryPoint("freetime_04_05"));  // the safer of the two
    CHECK_EQ(fl::StoryReached("Mission_06", 6), loaded);    // not a point at all
}

TEST(story_reached_with_a_mission_nobody_knows_is_unknown)
{
    CHECK_EQ(fl::StoryReached("Mission_99", 19), -1);
    CHECK_EQ(fl::StoryReached("", 19), -1);
    CHECK_EQ(fl::StoryReached("", 0), -1);
    CHECK_EQ(fl::StoryReached("base_0_rank", 19), -1);
    CHECK_EQ(fl::StoryReached(std::string(5000, 'x'), 19), -1);
}

TEST(on_show_from_the_first_point_to_the_last_both_included)
{
    const int before = fl::StoryPoint("freetime_01_02"), first = fl::StoryPoint("mission_02_loaded");
    const int last = fl::StoryPoint("freetime_02_03"), after = fl::StoryPoint("mission_03_loaded");
    CHECK(!fl::OnShow("mission_02_loaded", "freetime_02_03", before));
    CHECK(fl::OnShow("mission_02_loaded", "freetime_02_03", first));
    CHECK(fl::OnShow("mission_02_loaded", "freetime_02_03", fl::StoryPoint("mission_02_accepted")));
    CHECK(fl::OnShow("mission_02_loaded", "freetime_02_03", last));
    CHECK(!fl::OnShow("mission_02_loaded", "freetime_02_03", after));  // over: the game no longer shows it
    CHECK(fl::OnShow("mission_02_loaded", "mission_02_loaded", first));  // a stretch of one point
    CHECK(!fl::OnShow("mission_02_loaded", "mission_02_loaded", first + 1));
    CHECK(fl::OnShow("Mission_02_Loaded", "MISSION_END", after));
}

TEST(on_show_what_is_always_shown_needs_no_position)
{
    CHECK(fl::OnShow("base_0_rank", "mission_end", -1));
    CHECK(fl::OnShow("Base_0_Rank", "Mission_End", -1));
    CHECK(fl::OnShow("base_0_rank", "mission_end", 0));
    CHECK(fl::OnShow("base_0_rank", "mission_end", 42));
    CHECK(fl::OnShow("base_0_rank", "mission_end", 1000));
}

TEST(on_show_nothing_else_shows_when_the_position_is_unknown)
{
    CHECK(fl::StoryPoint("base_0_rank") == 0);
    CHECK(!fl::OnShow("base_0_rank", "mission_04_loaded", -1));
    CHECK(!fl::OnShow("mission_01a_loaded", "mission_end", -1));
}

TEST(on_show_a_stretch_that_makes_no_sense_never_shows)
{
    CHECK(fl::OnShow("base_0_rank", "mission_04_loaded", 5));
    for (int reached = -1; reached <= 42; ++reached) {
        CHECK(!fl::OnShow("", "", reached));
        CHECK(!fl::OnShow("base_0_rank", "", reached));
        CHECK(!fl::OnShow("", "mission_end", reached));
        CHECK(!fl::OnShow("mission_99_loaded", "mission_end", reached));
        CHECK(!fl::OnShow("mission_03_loaded", "mission_02_loaded", reached));  // ends before it starts
    }
}

// What a player sees at the two bases as the story goes on.
TEST(on_show_a_base_changes_with_the_story)
{
    const fl::Lore lore = Loaded();
    const auto rumours = [&lore](const char* base, int reached) {
        std::vector<uint32_t> ids;
        const fl::BaseLore* found = lore.Find(base);
        if (found != nullptr)
            for (const fl::Rumour& rumour : found->rumours)
                if (fl::OnShow(rumour.from, rumour.to, reached))
                    ids.push_back(rumour.ids);
        return ids;
    };
    CHECK(rumours("Aa01_01_Base", -1) == (std::vector<uint32_t>{131092}));
    CHECK(rumours("Aa01_01_Base", 1) == (std::vector<uint32_t>{131092, 131093}));
    CHECK(rumours("Aa01_01_Base", 5) == (std::vector<uint32_t>{131092}));
    CHECK(rumours("Aa01_01_Base", 42) == (std::vector<uint32_t>{131092, 131094}));
    CHECK(rumours("Bb01_01_Base", 4).empty());
    CHECK(rumours("Bb01_01_Base", 5) == (std::vector<uint32_t>{131093}));
    CHECK(rumours("Bb01_01_Base", 9) == (std::vector<uint32_t>{131093}));
}

// --- the words ---------------------------------------------------------------------------------
TEST(lore_texts_are_looked_up_where_the_game_keeps_them)
{
    fl::Resources resources;
    LoadTexts(&resources);
    const fl::Lore lore = Loaded();
    const fl::BaseLore* alpha = lore.Find("Aa01_01_Base");
    CHECK(alpha != nullptr && alpha->rumours.size() == 3);
    if (alpha != nullptr && alpha->rumours.size() == 3) {
        CHECK_EQ(fl::RumourText(resources, alpha->rumours[0]),
                 std::string("Gold is cheap at Beta.\nYou didn\xE2\x80\x99t hear it from me."));
        CHECK_EQ(fl::RumourText(resources, alpha->rumours[2]), std::string("After Beta, nothing was the same."));
    }
    CHECK_EQ(lore.news.size(), size_t(4));
    if (lore.news.size() == 4) {
        CHECK_EQ(fl::NewsHeadline(resources, lore.news[0]), std::string("Gold holds steady"));
        CHECK_EQ(fl::NewsText(resources, lore.news[0]),
                 std::string("Traders at Caf\xC3\xA9 Gate report no change in the price of gold."));
        CHECK_EQ(fl::NewsHeadline(resources, lore.news[1]), std::string("Convoy leaves Alpha"));
    }
}

TEST(lore_a_text_the_game_does_not_have_is_empty)
{
    fl::Resources resources;
    LoadTexts(&resources);
    fl::Rumour rumour;
    CHECK_EQ(fl::RumourText(resources, rumour), std::string());
    rumour.ids = 131111;
    CHECK_EQ(fl::RumourText(resources, rumour), std::string());
    fl::NewsItem item;
    item.headline = 65635;
    CHECK_EQ(fl::NewsHeadline(resources, item), std::string());
    CHECK_EQ(fl::NewsText(resources, item), std::string());
    rumour.ids = 131092;
    CHECK(!fl::RumourText(resources, rumour).empty());
    CHECK_EQ(fl::RumourText(fl::Resources(), rumour), std::string());  // no DLL could be opened
}
