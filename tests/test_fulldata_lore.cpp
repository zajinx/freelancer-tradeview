// What people say and what the news shows, read from a real install (see fulldata.h for how one
// is named). Install and saves are only read.
//
// The numbers were counted by a separate script over the same two files and the same resource
// DLLs, not by this library.
#include "testing.h"
#include "fulldata.h"

#include "fldata/basepage.h"
#include "fldata/format.h"
#include "fldata/ini_reader.h"
#include "fldata/lore.h"
#include "fldata/savegame.h"

#include <algorithm>
#include <chrono>
#include <cstdio>
#include <fstream>
#include <iterator>
#include <set>

namespace {

namespace fs = std::filesystem;

// The install's lore, read once. Null (after reporting the skip) when there is no install.
const fl::Lore* Full()
{
    const fl::Index* index = fulldata::Install();
    if (index == nullptr)
        return nullptr;
    static fl::Lore lore;
    static bool loaded = false;
    if (!loaded) {
        const auto started = std::chrono::steady_clock::now();
        fl::LoadLore(index->files.dataDir, &lore);
        std::printf("    lore read in %.1f ms\n",
                    std::chrono::duration<double, std::milli>(std::chrono::steady_clock::now() - started).count());
        loaded = true;
    }
    return &lore;
}

bool Always(const std::string& from, const std::string& to)
{
    return from == "base_0_rank" && to == "mission_end";
}

struct Spread {
    size_t bases = 0, total = 0, smallest = 0, typical = 0, largest = 0;  // typical: the one in the middle
};

// Over the bases that have any.
Spread Measure(std::vector<size_t> counts)
{
    Spread spread;
    counts.erase(std::remove(counts.begin(), counts.end(), size_t(0)), counts.end());
    if (counts.empty())
        return spread;
    std::sort(counts.begin(), counts.end());
    spread.bases = counts.size();
    for (const size_t count : counts)
        spread.total += count;
    spread.smallest = counts.front();
    spread.typical = counts[counts.size() / 2];
    spread.largest = counts.back();
    return spread;
}

// Plain text: no tags left, nothing blank at either end.
bool Readable(const std::string& text)
{
    return !text.empty() && text.find('<') == std::string::npos && text.front() != '\n' && text.back() != '\n';
}

}  // namespace

TEST(full_lore_loads_without_leaving_anything_out)
{
    const fl::Lore* lore = Full();
    if (lore == nullptr) return;
    CHECK(lore->warnings.empty());
    if (!lore->warnings.empty())
        std::printf("    %zu warnings, the first: %s\n", lore->warnings.size(), lore->warnings[0].c_str());
    CHECK_EQ(lore->bases.size(), size_t(194));
    CHECK_EQ(lore->news.size(), size_t(384));
    CHECK_EQ(std::count_if(lore->news.begin(), lore->news.end(), [](const fl::NewsItem& n) { return Always(n.from, n.to); }), 215);
}

// The lines themselves, before each text is taken once per base.
TEST(full_lore_the_people_have_the_known_number_of_lines)
{
    const fl::Lore* lore = Full();
    if (lore == nullptr) return;
    fl::IniFile ini;
    std::string error;
    CHECK(fl::LoadIni(fulldata::Install()->files.dataDir / "MISSIONS" / "mbases.ini", &ini, &error));
    size_t people = 0, rumours = 0, storyRumours = 0;
    std::set<std::pair<std::string, uint32_t>> texts;  // one per base and text
    std::string base;
    for (const fl::IniSection& section : ini.sections) {
        if (section.Is("MBase"))
            base = section.Str("nickname");
        if (!section.Is("GF_NPC"))
            continue;
        ++people;
        for (const fl::IniEntry& entry : section.entries) {
            const bool plain = fl::EqualsNoCase(entry.key, "rumor"), story = fl::EqualsNoCase(entry.key, "rumor_type2");
            rumours += plain;
            storyRumours += story;
            if (plain || story)
                texts.insert({base, static_cast<uint32_t>(entry.Int(3))});
        }
    }
    CHECK_EQ(people, size_t(1642));
    CHECK_EQ(rumours, size_t(7937));
    CHECK_EQ(storyRumours, size_t(7305));
    size_t listed = 0;
    for (const fl::BaseLore& entry : lore->bases)
        listed += entry.rumours.size();
    CHECK_EQ(texts.size(), size_t(4466));
    CHECK_EQ(listed, texts.size());
}

TEST(full_lore_every_base_a_player_can_land_on_has_its_people)
{
    const fl::Lore* lore = Full();
    if (lore == nullptr) return;
    const fl::Index* index = fulldata::Install();
    std::vector<std::string> without;
    for (const fl::Base& base : index->universe.bases)
        if (lore->Find(base.nickname) == nullptr)
            without.push_back(base.nickname);
    CHECK(without == (std::vector<std::string>{"Intro1_Base", "Intro2_Base", "Intro3_Base", "Intro4_Base"}));  // the intro's sets
    for (const fl::BaseLore& base : lore->bases) {
        CHECK(index->universe.FindBase(base.base) >= 0);
        CHECK(!base.localFaction.empty());
    }
}

TEST(full_lore_rumours_and_news_per_base)
{
    const fl::Lore* lore = Full();
    if (lore == nullptr) return;
    std::vector<size_t> rumours, news;
    for (const fl::BaseLore& base : lore->bases) {
        rumours.push_back(base.rumours.size());
        news.push_back(base.news.size());
    }
    const Spread r = Measure(rumours), n = Measure(news);
    std::printf("    rumours: %zu at %zu bases, %zu to %zu each, typically %zu\n", r.total, r.bases, r.smallest, r.largest, r.typical);
    std::printf("    news: %zu at %zu bases, %zu to %zu each, typically %zu\n", n.total, n.bases, n.smallest, n.largest, n.typical);
    CHECK_EQ(r.bases, size_t(166));
    CHECK_EQ(r.smallest, size_t(3));
    CHECK_EQ(r.largest, size_t(139));
    CHECK_EQ(n.bases, size_t(165));
    CHECK_EQ(n.total, size_t(5027));
    CHECK_EQ(n.smallest, size_t(1));
    CHECK_EQ(n.largest, size_t(57));
}

TEST(full_lore_everything_said_or_shown_has_words)
{
    const fl::Lore* lore = Full();
    if (lore == nullptr) return;
    const fl::Resources& resources = *fulldata::Install()->resources;
    size_t always = 0, unreadable = 0, noStretch = 0;
    std::set<uint32_t> texts;
    for (const fl::BaseLore& base : lore->bases) {
        for (const fl::Rumour& rumour : base.rumours) {
            always += Always(rumour.from, rumour.to);
            texts.insert(rumour.ids);
            unreadable += !Readable(fl::RumourText(resources, rumour));
            noStretch += fl::StoryPoint(rumour.from) < 0 || fl::StoryPoint(rumour.to) < fl::StoryPoint(rumour.from);
        }
    }
    for (const fl::NewsItem& item : lore->news) {
        unreadable += !Readable(fl::NewsHeadline(resources, item));
        unreadable += !Readable(fl::NewsText(resources, item));
        noStretch += fl::StoryPoint(item.from) < 0 || fl::StoryPoint(item.to) < fl::StoryPoint(item.from);
    }
    std::printf("    %zu different rumours; %zu of the per-base ones are always told\n", texts.size(), always);
    CHECK_EQ(unreadable, size_t(0));
    CHECK_EQ(noStretch, size_t(0));
    CHECK_EQ(texts.size(), size_t(3078 + 308));
    CHECK(always > 0);
}

// With the player's place in the story, what is on show at a base is everything that is always
// there, and nothing that starts further on than the player has got.
TEST(full_lore_the_newest_save_sees_no_further_than_its_player)
{
    fs::path folder;
    if (!fulldata::Saves(&folder)) return;
    const fl::Lore* lore = Full();
    if (lore == nullptr) return;

    fl::SaveFile newest;
    CHECK(fl::NewestSave(folder, &newest));
    std::ifstream in(newest.path, std::ios::binary);
    fl::IniFile save;
    fl::ParseIniText(fl::DecodeSave(std::string(std::istreambuf_iterator<char>(in), std::istreambuf_iterator<char>())), &save);
    std::string mission, docked;
    int number = 0;
    for (const fl::IniSection& section : save.sections) {
        if (section.Is("StoryInfo")) {
            mission = section.Str("Mission");
            number = static_cast<int>(section.Int("MissionNum"));
        }
        if (section.Is("Player"))
            docked = section.Str("base");  // not there when the player is in space
    }
    const int reached = fl::StoryReached(mission, number);
    CHECK(reached >= 0);
    CHECK_EQ(reached, number);  // a real save's name and number agree

    const fl::BaseLore* here = lore->Find(docked);
    CHECK(docked.empty() || here != nullptr);
    for (const fl::BaseLore& base : lore->bases) {
        size_t rumours = 0, news = 0, always = 0, hidden = 0;
        const auto look = [&](const std::string& from, const std::string& to) {
            const bool shown = fl::OnShow(from, to, reached);
            if (Always(from, to)) {
                CHECK(shown);
                ++always;
            }
            if (shown)
                CHECK(fl::StoryPoint(from) <= reached && fl::StoryPoint(to) >= reached);
            else
                ++hidden;
            return shown;
        };
        for (const fl::Rumour& rumour : base.rumours)
            rumours += look(rumour.from, rumour.to);
        for (const int item : base.news)
            news += look(lore->news[static_cast<size_t>(item)].from, lore->news[static_cast<size_t>(item)].to);
        CHECK(rumours + news >= always);
        if (&base == here)
            std::printf("    %s: %s, number %d; at %s: %zu rumours and %zu news items on show (%zu of them always), %zu not\n",
                        newest.path.filename().u8string().c_str(), mission.c_str(), number, base.base.c_str(), rumours, news, always, hidden);
    }
}

namespace {

// The characters of a UTF-8 text that the window's font would not hold, added to *strange.
void CollectStrange(const std::string& text, std::set<unsigned>* strange)
{
    for (size_t i = 0; i < text.size();) {
        const unsigned char lead = static_cast<unsigned char>(text[i]);
        const size_t length = lead < 0x80 ? 1 : lead < 0xE0 ? 2 : lead < 0xF0 ? 3 : 4;
        char32_t character = length == 1 ? lead : lead & (0xFF >> (length + 1));
        for (size_t k = 1; k < length && i + k < text.size(); ++k)
            character = character << 6 | (static_cast<unsigned char>(text[i + k]) & 0x3F);
        i += length;
        if (character != U'\n' && !fl::InTextRanges(character))
            strange->insert(static_cast<unsigned>(character));
    }
}

}  // namespace

TEST(full_lore_every_character_shown_is_one_the_font_is_asked_for)
{
    const fl::Index* index = fulldata::Install();
    const fl::Lore* lore = Full();
    if (index == nullptr || lore == nullptr)
        return;
    std::set<unsigned> strange;
    for (const std::vector<std::string>* names : {&index->baseNames, &index->systemNames, &index->goodNames, &index->factionNames})
        for (const std::string& name : *names)
            CollectStrange(name, &strange);
    // Every base's page as a pilot at the end of the story sees it, and at the start.
    for (size_t base = 0; base < index->baseNames.size(); ++base) {
        for (const int reached : {0, fl::StoryPoint("mission_end")}) {
            const fl::BasePage page = fl::MakeBasePage(*index, lore, static_cast<int>(base), reached);
            for (const std::string& part : page.description)
                CollectStrange(part, &strange);
            for (const fl::BasePage::News& item : page.news) {
                CollectStrange(item.headline, &strange);
                CollectStrange(item.text, &strange);
            }
            for (const fl::BasePage::Rumour& rumour : page.rumours)
                CollectStrange(rumour.text, &strange);
        }
    }
    for (const unsigned character : strange)
        std::printf("    not in the font's ranges: U+%04X\n", character);
    CHECK(strange.empty());
}

// Whose the bases are that no system's file has: 15 of the 198. (Counted by a script of its own.)
TEST(full_lore_whose_the_bases_of_the_story_are)
{
    const fl::Lore* const lore = Full();
    if (lore == nullptr)
        return;
    const fl::Index& index = *fulldata::Install();
    CHECK(lore->missionsRead);
    std::set<std::string> named, nobody, described;
    for (size_t i = 0; i < index.universe.bases.size(); ++i) {
        const fl::Base& base = index.universe.bases[i];
        const fl::BasePage page = fl::MakeBasePage(index, lore, static_cast<int>(i), 0);
        CHECK_EQ(page.ownerUnread, index.baseOwner[i] >= 0 && index.factionNames[static_cast<size_t>(index.baseOwner[i])].empty());  // whose owner has no name
        CHECK_EQ(index.baseOwner[i] < 0, base.doors.empty());
        if (index.baseOwner[i] >= 0) {
            CHECK_EQ(page.storyOwner, -1);
            continue;
        }
        CHECK(base.owner.empty() && base.idsInfo == 0);  // no place to trade at
        const std::string name = fl::ToLower(base.nickname);
        if (page.storyOwner >= 0)
            named.insert(name + " " + index.factions.factions[static_cast<size_t>(page.storyOwner)].nickname);
        else
            nobody.insert(name);
        if (!page.description.empty())
            described.insert(name);
        std::printf("    %s, %s: %s, %zu parts of description\n", base.nickname.c_str(), index.baseNames[i].c_str(),
                    page.storyOwner >= 0 ? index.factionNames[static_cast<size_t>(page.storyOwner)].c_str() : "nobody is named", page.description.size());
    }
    CHECK(named == (std::set<std::string>{"br05_02_base fc_q_grp", "bw01_05_base br_p_grp", "li01_04_base co_vr_grp", "li01_15_base fc_or_grp", "li04_06_base fc_or_grp",
                                          "rh02_07_base fc_or_grp", "st01_02_base fc_or_grp", "st02_01_base fc_or_grp"}));
    CHECK(nobody == (std::set<std::string>{"intro1_base", "intro2_base", "intro3_base", "intro4_base", "iw02_03_base", "li01_05_base", "st03b_01_base"}));
    CHECK(described == (std::set<std::string>{"br05_02_base", "bw01_05_base", "iw02_03_base", "li01_04_base", "li04_06_base", "rh02_07_base", "st01_02_base", "st02_01_base"}));
}
