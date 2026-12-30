// What there is to read about a base, on the mini install and on a real one (see fulldata.h).
#include "testing.h"
#include "fixture_install.h"
#include "fulldata.h"

#include "fldata/basepage.h"
#include "fldata/pilot.h"
#include "fldata/savegame.h"

#include <algorithm>
#include <chrono>
#include <cstdio>

namespace {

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

const fl::Lore& MiniLore()
{
    static fl::Lore lore;
    static bool loaded = false;
    if (!loaded) {
        fl::LoadLore(MiniInstall() / "DATA", &lore);
        loaded = true;
    }
    return lore;
}

fl::BasePage PageOf(const char* base, int storyReached)
{
    return fl::MakeBasePage(Mini(), &MiniLore(), Mini().universe.FindBase(base), storyReached);
}

}  // namespace

TEST(base_page_has_the_data_sheet_and_the_story_apart)
{
    const fl::BasePage page = PageOf("Aa01_01_Base", 40);
    CHECK_EQ(page.description.size(), size_t(2));
    if (page.description.size() != 2) return;
    CHECK_EQ(page.description[0], std::string("DIAMETER: 12 km\nTERRAIN: Test"));
    CHECK_EQ(page.description[1], std::string("Alpha was settled first."));
}

TEST(base_page_a_description_can_be_one_part_or_none)
{
    const fl::BasePage beta = PageOf("Bb01_01_Base", 40);
    CHECK_EQ(beta.description.size(), size_t(1));
    if (!beta.description.empty())
        CHECK_EQ(beta.description[0], std::string("CLASS: Beta"));
    CHECK(PageOf("Cc01_01_Base", 40).description.empty());  // its card does not exist
}

// Three rumours at Planet Alpha: always, points 1 to 2, and from point 7 to the end. Two news
// items: always, and points 7 to 8.
TEST(base_page_lists_what_is_on_show_at_the_pilots_point_in_the_story)
{
    const fl::BasePage page = PageOf("Aa01_01_Base", 40);
    CHECK_EQ(page.rumours.size(), size_t(2));
    CHECK_EQ(page.rumoursHeldBack, 1);
    CHECK_EQ(page.news.size(), size_t(1));
    CHECK_EQ(page.newsHeldBack, 1);
    if (page.rumours.size() != 2 || page.news.size() != 1) return;
    CHECK_EQ(page.rumours[0].text, fl::RumourText(*Mini().resources, MiniLore().Find("Aa01_01_Base")->rumours[0]));
    CHECK_EQ(page.rumours[1].text, fl::RumourText(*Mini().resources, MiniLore().Find("Aa01_01_Base")->rumours[2]));
    CHECK(!page.rumours[0].text.empty());
    CHECK_EQ(page.news[0].headline, std::string("Gold holds steady"));
    CHECK_EQ(page.news[0].text, std::string("Traders at Caf\xC3\xA9 Gate report no change in the price of gold."));
    CHECK_EQ(page.latestStart, 7);
}

TEST(base_page_follows_the_story)
{
    const fl::BasePage early = PageOf("Aa01_01_Base", 1);
    CHECK_EQ(early.rumours.size(), size_t(2));
    CHECK_EQ(early.news.size(), size_t(1));
    CHECK_EQ(early.latestStart, 1);
    const fl::BasePage second = PageOf("Aa01_01_Base", 8);
    CHECK_EQ(second.rumours.size(), size_t(2));
    CHECK_EQ(second.news.size(), size_t(2));
    CHECK_EQ(second.newsHeldBack, 0);
    CHECK_EQ(second.latestStart, 7);
}

TEST(base_page_shows_only_what_is_always_there_when_the_story_point_is_not_known)
{
    const fl::BasePage page = PageOf("Aa01_01_Base", -1);
    CHECK_EQ(page.rumours.size(), size_t(1));
    CHECK_EQ(page.rumoursHeldBack, 2);
    CHECK_EQ(page.news.size(), size_t(1));
    CHECK_EQ(page.latestStart, 0);
}

TEST(base_page_says_who_tells_a_rumour)
{
    const fl::Index& index = Mini();
    fl::Lore lore;
    fl::BaseLore base;
    base.base = "AA01_01_base";  // any case
    fl::Rumour rumour;
    rumour.ids = 131092;
    rumour.from = "base_0_rank";
    rumour.to = "mission_end";
    rumour.faction = "li_p_grp";
    base.rumours.push_back(rumour);
    rumour.ids = 131094;
    rumour.faction = "nobody_grp";  // not a faction of the index
    base.rumours.push_back(rumour);
    rumour.ids = 9;  // no such text: nothing to show, and nothing held back either
    base.rumours.push_back(rumour);
    base.news.push_back(5);  // no such item
    base.news.push_back(-1);
    lore.bases.push_back(base);
    const fl::BasePage page = fl::MakeBasePage(index, &lore, index.universe.FindBase("Aa01_01_Base"), 40);
    CHECK_EQ(page.rumours.size(), size_t(2));
    if (page.rumours.size() != 2) return;
    CHECK_EQ(page.rumours[0].teller, index.factions.Find("li_p_grp"));
    CHECK_EQ(page.rumours[1].teller, -1);
    CHECK_EQ(page.rumoursHeldBack, 0);
    CHECK(page.news.empty());
}

// Whose a base is where no system's file says so: by its mission, by nobody, or not known because a file could not be read.
TEST(base_page_of_a_base_that_only_a_mission_brings)
{
    fl::Index index = Mini();
    const int beta = index.universe.FindBase("Bb01_01_Base"), alpha = index.universe.FindBase("Aa01_01_Base");
    fl::Base& base = index.universe.bases[static_cast<size_t>(beta)];
    const uint32_t card = index.universe.bases[static_cast<size_t>(alpha)].idsInfo;
    fl::Lore lore;
    fl::StoryBase story;
    story.base = "BB01_01_base";
    story.faction = "li_n_grp";
    story.idsInfo = card;
    lore.storyBases.push_back(story);

    const auto page = [&](const fl::Lore* from) { return fl::MakeBasePage(index, from, beta, 40); };
    CHECK(page(&lore).storyOwner == -1 && !page(&lore).ownerUnread);  // it has an owner: the mission is not asked
    CHECK_EQ(page(&lore).description.size(), size_t(1));

    base.owner.clear();
    base.idsInfo = 0;
    index.baseOwner[static_cast<size_t>(beta)] = -1;
    CHECK(!base.doors.empty());
    CHECK(page(&lore).storyOwner == -1 && !page(&lore).ownerUnread);  // it stands in space, and is nobody's
    CHECK(page(&lore).description.empty());

    base.doors.clear();
    CHECK_EQ(page(&lore).storyOwner, index.factions.Find("li_n_grp"));
    CHECK(!page(&lore).ownerUnread);
    CHECK_EQ(page(&lore).description.size(), size_t(2));
    CHECK(base.owner.empty() && base.idsInfo == 0);  // the page has written nothing into the index
    CHECK(page(nullptr).storyOwner == -1 && !page(nullptr).ownerUnread && page(nullptr).description.empty());  // not read yet

    lore.storyBases[0].faction = "no_such_grp";
    CHECK(page(&lore).storyOwner == -1 && page(&lore).ownerUnread);
    lore.storyBases[0].faction.clear();
    CHECK(page(&lore).storyOwner == -1 && !page(&lore).ownerUnread);
    lore.missionsRead = false;
    CHECK(page(&lore).ownerUnread);
    lore.storyBases.clear();
    CHECK(page(&lore).ownerUnread);
    lore.missionsRead = true;
    CHECK(!page(&lore).ownerUnread);
    index.universe.systems[static_cast<size_t>(base.system)].read = false;
    CHECK(page(&lore).ownerUnread);
    CHECK(PageOf("Cc01_01_Base", 40).ownerUnread);  // its file names a faction there is not
}

TEST(base_page_about_nothing_is_empty)
{
    const fl::Index& index = Mini();
    for (const int base : {-1, 9999}) {
        const fl::BasePage page = fl::MakeBasePage(index, &MiniLore(), base, 40);
        CHECK(page.description.empty() && page.news.empty() && page.rumours.empty());
        CHECK_EQ(page.latestStart, -1);
    }
    const fl::BasePage unread = fl::MakeBasePage(index, nullptr, index.universe.FindBase("Aa01_01_Base"), 40);
    CHECK_EQ(unread.description.size(), size_t(2));
    CHECK(unread.news.empty() && unread.rumours.empty());
    const fl::BasePage quiet = PageOf("Cc01_01_Base", 40);  // in mbases.ini, with nothing to say
    CHECK(quiet.news.empty() && quiet.rumours.empty());
    CHECK_EQ(quiet.newsHeldBack + quiet.rumoursHeldBack, 0);
    CHECK_EQ(quiet.latestStart, -1);
}

// --- a real install -------------------------------------------------------------------------------

namespace {

// Whether a page has everything the base has at that point of the story, and nothing else, word for
// word and in order. What belongs there is worked out here from each item's own stretch of the
// story and not with the library's filter, so that a filter that lets too much or too little
// through shows.
bool HasWhatTheStoryAllows(const fl::Index& index, const fl::Lore& lore, int base, int reached, const fl::BasePage& page)
{
    const fl::BaseLore* here = lore.Find(index.universe.bases[static_cast<size_t>(base)].nickname);
    if (here == nullptr)
        return page.news.empty() && page.rumours.empty();
    const auto due = [reached](const std::string& from, const std::string& to) {
        return (from == "base_0_rank" && to == "mission_end") || (fl::StoryPoint(from) <= reached && reached <= fl::StoryPoint(to));
    };
    std::vector<std::string> expected, shown;
    for (const int item : here->news) {
        const fl::NewsItem& news = lore.news[static_cast<size_t>(item)];
        if (due(news.from, news.to))
            expected.push_back(fl::NewsHeadline(*index.resources, news) + "\n" + fl::NewsText(*index.resources, news));
    }
    for (const fl::Rumour& rumour : here->rumours)
        if (due(rumour.from, rumour.to))
            expected.push_back(fl::RumourText(*index.resources, rumour));
    for (const fl::BasePage::News& item : page.news)
        shown.push_back(item.headline + "\n" + item.text);
    for (const fl::BasePage::Rumour& rumour : page.rumours)
        shown.push_back(rumour.text);
    const size_t all = here->news.size() + here->rumours.size();
    return shown == expected && shown.size() + static_cast<size_t>(page.newsHeldBack + page.rumoursHeldBack) == all;
}

}  // namespace

TEST(full_base_page_every_base_at_every_point_of_the_story)
{
    const fl::Index* index = fulldata::Install();
    if (index == nullptr) return;
    fl::Lore lore;
    fl::LoadLore(index->files.dataDir, &lore);
    size_t mostNews = 0, mostRumours = 0, longest = 0, pages = 0;
    double slowest = 0.0, total = 0.0;
    for (int base = 0; base < static_cast<int>(index->universe.bases.size()); ++base) {
        for (const int reached : {-1, 0, 10, 19, 30, 40, 42}) {
            const auto started = std::chrono::steady_clock::now();
            const fl::BasePage page = fl::MakeBasePage(*index, &lore, base, reached);
            const double took = std::chrono::duration<double, std::milli>(std::chrono::steady_clock::now() - started).count();
            slowest = std::max(slowest, took);
            total += took;
            ++pages;
            mostNews = std::max(mostNews, page.news.size());
            mostRumours = std::max(mostRumours, page.rumours.size());
            size_t length = 0;
            for (const std::string& part : page.description) {
                CHECK(!part.empty());
                length += part.size();
            }
            longest = std::max(longest, length);
            CHECK(HasWhatTheStoryAllows(*index, lore, base, reached, page));
            for (const fl::BasePage::News& item : page.news)
                CHECK(!item.headline.empty() && !item.text.empty());
            for (const fl::BasePage::Rumour& rumour : page.rumours)
                CHECK(!rumour.text.empty() && rumour.teller >= 0);
        }
    }
    std::printf("    %zu pages, %.2f ms each, the slowest %.2f; at most %zu news items, %zu rumours, %zu bytes of description\n",
                pages, total / static_cast<double>(pages), slowest, mostNews, mostRumours, longest);
    CHECK(mostNews > 0 && mostRumours > 0 && longest > 0);
}

// Where the player is, as far as the newest save goes. The player goes on playing, so no numbers.
TEST(full_base_page_where_the_newest_save_was_made)
{
    std::filesystem::path folder;
    if (!fulldata::Saves(&folder)) return;
    const fl::Index* index = fulldata::Install();
    if (index == nullptr) return;
    fl::SaveFile newest;
    fl::Pilot pilot;
    std::string error;
    CHECK(fl::NewestSave(folder, &newest) && fl::LoadPilot(newest.path, &pilot, &error));
    const fl::Situation where = fl::MakeSituation(*index, pilot);
    if (where.base < 0) {
        testing::Skip("the newest save was made in space");
        return;
    }
    fl::Lore lore;
    fl::LoadLore(index->files.dataDir, &lore);
    const int reached = fl::StoryReached(pilot.mission, pilot.missionNum);
    const fl::BasePage page = fl::MakeBasePage(*index, &lore, where.base, reached);
    CHECK(!page.description.empty());
    CHECK(HasWhatTheStoryAllows(*index, lore, where.base, reached, page));
    std::printf("    %s, story point %d: %zu parts of description, %zu news items (%d held back), %zu rumours (%d held back), latest from %d\n",
                index->baseNames[static_cast<size_t>(where.base)].c_str(), reached, page.description.size(), page.news.size(), page.newsHeldBack,
                page.rumours.size(), page.rumoursHeldBack, page.latestStart);
}
