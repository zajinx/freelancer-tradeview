#include "lore.h"

#include <algorithm>
#include <unordered_map>

#include "ini_reader.h"
#include "resources.h"

namespace fl {
namespace {

namespace fs = std::filesystem;

const char kFirstPoint[] = "base_0_rank";
const char kLastPoint[] = "mission_end";

// The points of the story and the game's numbers for them, as its Content.dll has them in one
// table (names and numbers side by side; the one with 6 is missing there too). It turns the names
// in mbases.ini and news.ini into these numbers, keeps the player's own number next to them, and
// writes that into a save game as MissionNum.
struct Point {
    const char* name;
    int number;
};
const Point kStory[] = {
    {kFirstPoint, 0},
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
    {kLastPoint, 42},
};

// The point with that number, or null.
const Point* PointAt(int number)
{
    for (const Point& point : kStory)
        if (point.number == number)
            return &point;
    return nullptr;
}

// A text id: a whole number from 1 up that fits 32 bits. 0 for anything else.
uint32_t TextId(const IniEntry* entry, size_t index = 0)
{
    const long long value = entry != nullptr ? entry->Int(index) : 0;
    return value > 0 && value <= 0xFFFFFFFFLL ? static_cast<uint32_t>(value) : 0;
}

// The two names a stretch of the story is given by. False (with the reason) if either is missing
// or is not a point of the story: nobody could then say when the thing is shown.
bool ReadStretch(const IniEntry* entry, std::string* from, std::string* to, std::string* reason)
{
    if (entry == nullptr || entry->values.size() < 2) {
        *reason = "does not say when";
        return false;
    }
    *from = ToLower(entry->Str(0));
    *to = ToLower(entry->Str(1));
    for (const std::string* name : {from, to}) {
        if (StoryPoint(*name) < 0) {
            *reason = "names '" + *name + "', which is not a point of the story";
            return false;
        }
    }
    return true;
}

// The bases as they are being gathered, with a way to find one by name: news.ini names bases
// thousands of times.
class Bases {
public:
    explicit Bases(std::vector<BaseLore>* bases) : bases_(bases) {}

    // The base's index, added if it is new.
    int Get(std::string_view nickname, bool* added)
    {
        const auto placed = byName_.emplace(ToLower(nickname), static_cast<int>(bases_->size()));
        *added = placed.second;
        if (placed.second) {
            bases_->emplace_back();
            bases_->back().base = std::string(nickname);
        }
        return placed.first->second;
    }

private:
    std::vector<BaseLore>* bases_;
    std::unordered_map<std::string, int> byName_;  // by lower-cased nickname
};

// Whether two stretches of the story overlap or follow straight on from each other.
bool Meet(const Rumour& a, const Rumour& b)
{
    return StoryPoint(a.from) <= StoryPoint(b.to) + 1 && StoryPoint(b.from) <= StoryPoint(a.to) + 1;
}

// Makes a stretch cover another as well.
void Widen(Rumour* told, const Rumour& more)
{
    if (StoryPoint(more.from) < StoryPoint(told->from))
        told->from = more.from;
    if (StoryPoint(more.to) > StoryPoint(told->to))
        told->to = more.to;
}

// Adds what one person tells to what is told at the base already.
void AddRumours(const IniSection& person, const std::string& file, BaseLore* base, std::vector<std::string>* warnings)
{
    const std::string faction = ToLower(person.Str("affiliation"));
    for (const IniEntry& entry : person.entries) {
        // The game treats both kinds alike, whatever the names suggest. "know" lines are left
        // alone: that is what the person sells.
        if (!EqualsNoCase(entry.key, "rumor") && !EqualsNoCase(entry.key, "rumor_type2"))
            continue;
        Rumour rumour;
        rumour.ids = TextId(&entry, 3);
        std::string reason;
        if (rumour.ids == 0)
            reason = "has no text";
        if (rumour.ids == 0 || !ReadStretch(&entry, &rumour.from, &rumour.to, &reason)) {
            warnings->push_back(file + ": a rumour told by '" + std::string(person.Str("nickname")) + "' " + reason + "; left out");
            continue;
        }
        // Told here already, in a stretch this one meets? Then the two are one stretch, heard
        // from the first teller. Stretches that do not meet stay apart, so that the text is not
        // on show in between, when nobody at the base tells it.
        std::vector<Rumour>& rumours = base->rumours;
        size_t told = rumours.size();
        for (size_t i = 0; i < rumours.size() && told == rumours.size(); ++i) {
            if (rumours[i].ids == rumour.ids && Meet(rumours[i], rumour))
                told = i;
        }
        if (told == rumours.size()) {
            rumour.faction = faction;
            rumour.standingNeeded = static_cast<int>(entry.Int(2, 1));
            rumours.push_back(std::move(rumour));
            continue;
        }
        Widen(&rumours[told], rumour);
        // The longer stretch may now reach a later one of the same text: that becomes part of it.
        for (size_t i = rumours.size(); i-- > told + 1;) {
            if (rumours[i].ids == rumours[told].ids && Meet(rumours[i], rumours[told])) {
                Widen(&rumours[told], rumours[i]);
                rumours.erase(rumours.begin() + static_cast<std::ptrdiff_t>(i));
            }
        }
    }
}

void AddPeople(const IniFile& ini, const std::string& file, Bases* bases, Lore* out)
{
    int current = -1;  // the base whose sections these are; -1 while there is none
    for (const IniSection& section : ini.sections) {
        if (section.Is("MBase")) {
            const std::string_view nickname = section.Str("nickname");
            current = -1;
            if (nickname.empty()) {
                out->warnings.push_back(file + ": an [MBase] without a nickname; left out, with its people");
                continue;
            }
            bool added = false;
            current = bases->Get(nickname, &added);
            BaseLore& base = out->bases[static_cast<size_t>(current)];
            if (base.localFaction.empty())
                base.localFaction = ToLower(section.Str("local_faction"));
        } else if (section.Is("GF_NPC")) {
            if (current < 0) {
                out->warnings.push_back(file + ": '" + std::string(section.Str("nickname")) + "' belongs to no base; left out");
                continue;
            }
            AddRumours(section, file, &out->bases[static_cast<size_t>(current)], &out->warnings);
        }
    }
}

// basesKnown: mbases.ini was read, so that a base it does not have is worth a word.
void AddNews(const IniFile& ini, const std::string& file, bool basesKnown, Bases* bases, Lore* out)
{
    for (const IniSection& section : ini.sections) {
        if (!section.Is("NewsItem"))
            continue;
        NewsItem item;
        item.headline = TextId(section.Find("headline"));
        item.text = TextId(section.Find("text"));
        std::string reason;
        if (item.headline == 0 && item.text == 0)
            reason = "has nothing to read";
        if (!reason.empty() || !ReadStretch(section.Find("rank"), &item.from, &item.to, &reason)) {
            out->warnings.push_back(file + ": the item with headline " + std::to_string(item.headline) + " (line " +
                                    std::to_string(section.line) + ") " + reason + "; left out");
            continue;
        }
        item.icon = std::string(section.Str("icon"));

        const int index = static_cast<int>(out->news.size());
        out->news.push_back(std::move(item));
        for (const IniEntry* entry : section.All("base")) {
            const std::string_view nickname = entry->Str();
            if (nickname.empty())
                continue;
            bool added = false;
            std::vector<int>& shown = out->bases[static_cast<size_t>(bases->Get(nickname, &added))].news;
            if (added && basesKnown)
                out->warnings.push_back(file + ": base '" + std::string(nickname) + "' is not in mbases.ini; only its news is known");
            if (shown.empty() || shown.back() != index)  // an item can name a base twice
                shown.push_back(index);
        }
    }
}

StoryBase* StoryBaseOf(std::string_view nickname, Lore* out)
{
    for (StoryBase& known : out->storyBases)
        if (EqualsNoCase(known.base, nickname))
            return &known;
    StoryBase added;
    added.base = std::string(nickname);
    out->storyBases.push_back(std::move(added));
    return &out->storyBases.back();
}

// The missions' folders, M01A to M13, in that order. Each holds a file of the same name.
std::vector<std::string> MissionFolders(const fs::path& missions)
{
    std::vector<std::string> names;
    std::error_code ec;
    for (fs::directory_iterator at(missions, ec), end; !ec && at != end; at.increment(ec)) {
        std::error_code kind;
        const std::string name = at->path().filename().u8string();
        if (at->is_directory(kind) && name.size() > 1 && (name[0] == 'M' || name[0] == 'm') && name[1] >= '0' && name[1] <= '9')
            names.push_back(name);
    }
    std::sort(names.begin(), names.end(), LessNoCase);
    return names;
}

void AddStoryBases(const fs::path& dataDir, Lore* out)
{
    IniFile ini;
    std::string reason;
    const fs::path missions = dataDir / "MISSIONS";
    for (const std::string& name : MissionFolders(missions)) {
        if (!LoadIni(missions / fs::u8path(name) / fs::u8path(name + ".ini"), &ini, &reason)) {
            out->missionsRead = false;
            out->warnings.push_back(reason);
            continue;
        }
        for (const IniSection& section : ini.sections) {
            if (!section.Is("MsnSolar") || section.Str("base").empty())
                continue;
            StoryBase* const base = StoryBaseOf(section.Str("base"), out);
            if (base->faction.empty())
                base->faction = ToLower(section.Str("faction"));
        }
    }

    const fs::path described = dataDir / "UNIVERSE" / "missioncreatedsolars.ini";
    std::error_code ec;
    if (!fs::exists(described, ec))
        return;
    if (!LoadIni(described, &ini, &reason)) {
        out->warnings.push_back(reason);
        return;
    }
    for (const IniSection& section : ini.sections)
        if (section.Is("MissionCreatedSolar") && !section.Str("base").empty())
            StoryBaseOf(section.Str("base"), out)->idsInfo = TextId(section.Find("ids_info"));
}

}  // namespace

// --- reading the files ------------------------------------------------------------------------
const BaseLore* Lore::Find(std::string_view baseNickname) const
{
    for (const BaseLore& entry : bases)
        if (EqualsNoCase(entry.base, baseNickname))
            return &entry;
    return nullptr;
}

const StoryBase* Lore::FindStoryBase(std::string_view baseNickname) const
{
    for (const StoryBase& entry : storyBases)
        if (EqualsNoCase(entry.base, baseNickname))
            return &entry;
    return nullptr;
}

void LoadLore(const fs::path& dataDir, Lore* out)
{
    *out = Lore();
    Bases bases(&out->bases);
    const fs::path folder = dataDir / "MISSIONS";
    std::string reason;

    IniFile ini;
    const bool people = LoadIni(folder / "mbases.ini", &ini, &reason);
    if (people)
        AddPeople(ini, "mbases.ini", &bases, out);
    else
        out->warnings.push_back(reason);

    if (LoadIni(folder / "news.ini", &ini, &reason))
        AddNews(ini, "news.ini", people, &bases, out);
    else
        out->warnings.push_back(reason);

    AddStoryBases(dataDir, out);
}

// --- the story --------------------------------------------------------------------------------
int StoryPoint(std::string_view name)
{
    for (const Point& point : kStory)
        if (EqualsNoCase(name, point.name))
            return point.number;
    return -1;
}

int StoryReached(std::string_view mission, int missionNum)
{
    const Point* point = PointAt(missionNum);
    if (EqualsNoCase(mission, "No_Mission")) {
        // The game writes this name with the number of a stretch between two missions, and with
        // the last number once the story is over. Any other number contradicts the name.
        const std::string_view name = point != nullptr ? std::string_view(point->name) : std::string_view();
        const bool between = name.substr(0, 9) == "freetime_" || name == kLastPoint;
        return between ? missionNum : -1;
    }

    const int loaded = StoryPoint(std::string(mission) + "_loaded");
    if (loaded < 0)
        return -1;
    const int accepted = StoryPoint(std::string(mission) + "_accepted");
    // 0 is what a save without the number reads as, so it says nothing.
    if (point == nullptr || missionNum == 0 || missionNum > accepted)
        return loaded;
    return missionNum;
}

bool OnShow(std::string_view from, std::string_view to, int reached)
{
    if (EqualsNoCase(from, kFirstPoint) && EqualsNoCase(to, kLastPoint))
        return true;
    const int first = StoryPoint(from), last = StoryPoint(to);
    return first >= 0 && last >= 0 && first <= reached && reached <= last;
}

// --- the words --------------------------------------------------------------------------------
// Rumours are infocards; headlines and news texts are plain strings.
std::string RumourText(const Resources& resources, const Rumour& rumour)
{
    return resources.Infocard(rumour.ids);
}

std::string NewsHeadline(const Resources& resources, const NewsItem& item)
{
    return resources.Name(item.headline);
}

std::string NewsText(const Resources& resources, const NewsItem& item)
{
    return resources.Name(item.text);
}

}  // namespace fl
