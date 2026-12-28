// What people at a base say, what its news screen shows, and what the missions say of the bases they bring.
//
// Two files hold the first two, both at fixed places under the data folder (freelancer.ini does not list
// them): MISSIONS\mbases.ini, the people at each base with the rumours they tell, and
// MISSIONS\news.ini, the news items with the bases that show each one. Every rumour and every
// item carries the stretch of the story it belongs to. The game keeps the player's place in the
// story as a number, and shows what has that number inside its stretch, both ends included; the
// same is done here, so that nothing from further on in the story is ever given away.
#pragma once

#include <cstdint>
#include <filesystem>
#include <string>
#include <string_view>
#include <vector>

namespace fl {

class Resources;

struct Rumour {
    uint32_t ids = 0;           // the text
    std::string faction;        // the teller's faction (affiliation), lower-cased
    // How well that faction has to regard the player before the teller says it, as the file has
    // it. The game looks the number up in a table of attitudes: 1, 2 and 3 ask for at least 0.2,
    // 0.4 and 0.6. A few hundred lines say 4, which lies past those three and reads 0.0 there.
    // Nothing here filters on it.
    int standingNeeded = 1;
    std::string from, to;       // the stretch of the story it is told in, lower-cased
};

struct NewsItem {
    uint32_t headline = 0, text = 0;
    std::string from, to;       // the stretch of the story it is shown in, lower-cased
    std::string icon;           // as written: "world", "critical", ...
};

struct BaseLore {
    std::string base;               // nickname as written
    std::string localFaction;       // local_faction, lower-cased
    // In file order. Where several people tell the same text in stretches that overlap or follow
    // on from each other, it is here once: the first of them stands, and the stretch covers all
    // of theirs. Stretches that do not meet are entries of their own, so that the text is never
    // on show in between; no two entries of one text are on show at the same point.
    std::vector<Rumour> rumours;
    std::vector<int> news;          // indices into Lore::news, in file order
};

// A base that a mission puts into space for as long as it is flown. Most of them stand in no system's file, so nothing
// in Universe says whose they are or what they are. It is kept apart from there on purpose: what has an owner or a
// description there is a place to trade at, and these are gone when their mission is over.
struct StoryBase {
    std::string base;           // nickname as written
    std::string faction;        // whose it is, lower-cased, by the first mission that has it; empty if none says
    uint32_t idsInfo = 0;       // its infocard, 0 if there is none
};

struct Lore {
    std::vector<BaseLore> bases;
    std::vector<NewsItem> news;
    std::vector<StoryBase> storyBases;
    bool missionsRead = true;           // false if a mission's file is missing from its folder or damaged
    std::vector<std::string> warnings;  // what had to be left out, and why

    const BaseLore* Find(std::string_view baseNickname) const;  // any case; null if the base has none
    const StoryBase* FindStoryBase(std::string_view baseNickname) const;  // likewise
};

// Reads <dataDir>\MISSIONS\mbases.ini and news.ini. Either may be missing or unreadable: that is
// a warning and the rest is still returned. Then the missions, MISSIONS\M01A\m01a.ini and so on, for the
// bases they bring, and UNIVERSE\missioncreatedsolars.ini for what those are. Always leaves *out usable.
void LoadLore(const std::filesystem::path& dataDir, Lore* out);

// Where a name falls in the story's order; -1 for a name that is not in it. The numbers are the
// game's own (see lore.cpp), the ones a save game holds as MissionNum. They only ever go up, but
// 6 is not used.
int StoryPoint(std::string_view name);

// The furthest point the player is sure to have reached, from a save's [StoryInfo]; -1 if unknown.
// The number is believed only as far as the mission's name bears it out:
//   a mission   its _loaded point, or its _accepted point if that is what the number says. A
//               number from before the mission is taken as it is, being the safer of the two; any
//               other number leaves the _loaded point.
//   No_Mission  the number, if it is one of the stretches between missions or the story's end;
//               otherwise unknown.
int StoryReached(std::string_view mission, int missionNum);

// Whether something told from `from` to `to` is on show for a player who has reached `reached`.
// Something that is always shown (base_0_rank to mission_end) is on show whatever `reached` is.
// Something whose stretch is over is not: it would give nothing away, but the game has stopped
// showing it, and a base's page is to read as the base does now.
bool OnShow(std::string_view from, std::string_view to, int reached);

// The words, UTF-8, plain text with one line per paragraph; empty if the game has none.
std::string RumourText(const Resources& resources, const Rumour& rumour);
std::string NewsHeadline(const Resources& resources, const NewsItem& item);
std::string NewsText(const Resources& resources, const NewsItem& item);

}  // namespace fl
