// The Black Market tab: what the law scans for and where it is traded, the best runs with it from
// where the pilot is, and for the one picked the ways past the patrols, whom to be on better terms
// with, and who buys it and talks about it.
//
// What there is to say is worked out and put into words in black_market_model.h, when something has
// changed; here it is only drawn.
#include "ui.h"

#include <algorithm>
#include <cctype>
#include <chrono>
#include <cmath>
#include <cstdio>
#include <string>
#include <vector>

#include "fldata/format.h"
#include "log.h"
#include "render/icons.h"
#include "render/style.h"
#include "ui/black_market_model.h"
#include "ui/reputation_view.h"
#include "kept_route.h"
#include "tabs.h"
#include "ui_common.h"

namespace tv::ui {
namespace {

namespace sm = smuggling;

// What the page beside the list is about.
enum class About { Lessons, Good, Run };
// The parts of a run's page, in the order of their tabs.
enum Part { kWay, kSquare, kTalk, kParts };

const char* const kPartNames[kParts] = {"The way", "Whom to square", "Fences and talk"};

// The three ways in the order they are listed.
constexpr fl::WayChoice kWays[] = {fl::WayChoice::Shortest, fl::WayChoice::Balanced, fl::WayChoice::Quietest};

constexpr size_t kMostFences = 8;  // listed; the others pay less

struct WayRow {
    fl::WayChoice way = fl::WayChoice::Shortest;
    bool found = false;
    std::string jumps, patrols, scans, who, wear;
    fl::WatchLevel level = fl::WatchLevel::Quiet;
    bool deadly = false;   // see Deadly
    bool enemies = false;  // see EnemiesOn; of a leg likewise
};

struct Leg {
    int system = -1;
    fl::WatchLevel level = fl::WatchLevel::Quiet;
    bool enemies = false;
    std::vector<sm::Phrase> words;
};

struct Party {
    fl::ToSquare who;
    std::vector<sm::Phrase> words;
    sm::Phrase bribe;
};

struct Pick {
    About about = About::Lessons;
    int good = -1, buyBase = -1, sellBase = -1;  // the bases of a run
    bool byHand = false;  // chosen by the player: kept when a newer save brings better ones
    bool Same(const Pick& other) const
    {
        return about == other.about && good == other.good && buyBase == other.buyBase && sellBase == other.sellBase;
    }
};

// The run the map draws (Shared::routeGood and the rest), and what its way was worked out from.
struct OnMap {
    int good = -1, buyBase = -1, sellBase = -1;
    fl::WayChoice way = fl::WayChoice::Balanced;
    const fl::Index* index = nullptr;
    int knownVersion = -1;
    const fl::PatrolMap* patrols = nullptr;
};

struct State {
    // --- what everything was made from; another of any of these, and it is made again
    const fl::Index* index = nullptr;
    int knownVersion = -1;
    int askedVersion = -1;
    const fl::PatrolMap* patrols = nullptr;
    const fl::Situation* pilot = nullptr;
    const fl::Known* known = nullptr;
    bool multiplayer = false;

    // --- the list
    sm::Asker asker;
    sm::Offers offers;
    sm::Phrase why;       // why there are no runs, or none that pays
    int listFrames = 0;   // frames it has been drawn since it was made
    Pick pick;
    bool reveal = false;  // the page picked something: bring its row into view

    // --- the page
    bool pageStale = true;
    int pageFrames = 0;                   // frames it has been drawn since it was made
    WaypointsNote note;                   // what came of "Remove from map", where it was to take waypoints out of the game too
    fl::WayChoice way = fl::WayChoice::Balanced;
    bool wayByHand = false;               // picked on the page of this run
    int part = kWay;
    bool wayStale = true;                 // another way was chosen: what depends on it is to be made
    const fl::Lore* lore = nullptr;       // these come later than the rest, and the page is made without them till then
    const std::vector<fl::Mention>* mentions = nullptr;
    const fl::RepRules* repRules = nullptr;
    fl::RunOffer run;
    sm::Phrase start, back;               // how far it is to where the run starts; what to carry back
    std::vector<sm::Phrase> words;        // under the name of the run or the good
    fl::Contraband contraband;            // the good of the page
    WayRow ways[3];
    std::vector<Leg> legs;                // of the way chosen
    std::vector<Party> parties;
    size_t unsettled = 0;
    sm::Ends ends;                        // where the good pays
    std::vector<fl::Dealer> fences;
    std::string fencesHeading, fencesFoot;
    std::vector<sm::Talk> talk;
    size_t told = 0;
    std::vector<float> talkHeights;       // each rumour's height as it was last drawn, 0 until then
    float heightsWidth = 0.0f, heightsFont = 0.0f;
    std::vector<sm::Lesson> lessons;
    bool toTop = false;
    bool toPart = false;                  // another part was brought up: as much of it into view as there is room for
    bool diagnostics = false;             // Frame::diagnostics, for the pieces that are not handed the frame
    bool partLogged[kParts] = {};
    int tooltipFor = -1;                  // the way whose tooltip the log has had
    Pick tipFor;                          // likewise the run of the list

    OnMap onMap;                          // only while Shared::routeOwner is this tab
};

State g_state;

const std::string& SystemName(const fl::Index& index, int system) { return index.systemNames[static_cast<size_t>(system)]; }
const std::string& BaseName(const fl::Index& index, int base) { return index.baseNames[static_cast<size_t>(base)]; }
const std::string& GoodName(const fl::Index& index, int good) { return index.goodNames[static_cast<size_t>(good)]; }

ImVec4 Colour(sm::Tone tone)
{
    switch (tone) {
    case sm::Tone::Dim: return style::Dim;
    case sm::Tone::Bright: return style::Bright;
    case sm::Tone::Good: return style::Good;
    case sm::Tone::Warning: return style::Warning;
    case sm::Tone::Bad: return style::Bad;
    default: return style::Text;
    }
}

// Words in the colour of what they mean.
struct Toned {
    std::string text;
    ImVec4 colour;
};

// Whether ships of anybody hostile to the pilot fly in that system of a way; without one, in any of them.
bool EnemiesOn(const fl::Way& way, int system = -1)
{
    return std::any_of(way.toSquare.begin(), way.toSquare.end(), [system](const fl::ToSquare& one) {
        return one.hostile && (system < 0 ? !one.systems.empty() : std::find(one.systems.begin(), one.systems.end(), system) != one.systems.end());
    });
}

// How watched a way or a system is: the same word in the same colour wherever it stands. It speaks of scans alone, and
// green reads as safe: "quiet" is green only where nobody flies who shoots at this pilot.
Toned LevelWord(fl::WatchLevel level, bool enemies)
{
    return {sm::LevelName(level), level == fl::WatchLevel::Quiet && enemies ? style::Text : Colour(sm::LevelTone(level))};
}

// A way that takes as much off the ship as the weakest ships have is marked with that word, in amber; so is a run
// none of whose ways is any better.
constexpr char kDeadly[] = "damage";
bool Deadly(const fl::Way& way) { return way.hullDamage >= fl::kHullToSpare; }
bool DeadlyOnEveryWay(const fl::SmugglingRun& run)
{
    int found = 0, deadly = 0;
    for (const fl::WayChoice kind : kWays) {
        const fl::Way& way = run.By(kind);
        found += way.Found();
        deadly += way.Found() && Deadly(way);
    }
    return found > 0 && deadly == found;
}

// Of a way whose patrols were not all read nobody can say that there is no one else.
constexpr char kNobodyHostile[] = "Nobody on this way is hostile to you.";
constexpr char kNobodyKnownHostile[] = "Nobody known on this way is hostile to you, but part of it could not be read.";
constexpr char kOthersNotKnown[] = "Part of this way could not be read: there may be others.";

// A base is in the colour of how its owners regard the pilot, as on every page.
ImVec4 BaseColour(const Frame& frame, int base)
{
    fl::Attitude attitude = fl::Attitude::Neutral;
    double standing = 0.0;
    BaseAttitude(frame, base, &attitude, &standing);
    return AttitudeColour(attitude);
}

void LogPlace(const std::string& what)
{
    LogCentre(("ui: black market: " + what).c_str());
}

// --- working it out ------------------------------------------------------------------------------------

std::string NameOf(const fl::Index& index, const Pick& pick)
{
    if (pick.about == About::Lessons)
        return "how smuggling works";
    if (pick.about == About::Good)
        return "good '" + GoodName(index, pick.good) + "'";
    return "run '" + BaseName(index, pick.buyBase) + " > " + BaseName(index, pick.sellBase) + "' with '" + GoodName(index, pick.good) + "'";
}

Pick PickOf(const fl::RunOffer& run)
{
    Pick pick;
    pick.about = About::Run;
    pick.good = run.run.good;
    pick.buyBase = run.run.buyBase;
    pick.sellBase = run.run.sellBase;
    return pick;
}

// What a pilot most likely wants to see: the best run they can fly, else the best there is, else a good.
Pick FirstPick()
{
    const State& s = g_state;
    if (!s.offers.open.empty())
        return PickOf(s.offers.open.front());
    if (!s.offers.closed.empty())
        return PickOf(s.offers.closed.front());
    Pick pick;
    if (!s.offers.goods.empty()) {
        pick.about = About::Good;
        pick.good = s.offers.goods.front().good;
    }
    return pick;
}

const fl::Contraband* FindGood(int good)
{
    for (const fl::Contraband& one : g_state.offers.goods)
        if (one.good == good)
            return &one;
    return nullptr;
}

void Choose(const Pick& pick, bool byHand)
{
    State& s = g_state;
    if (!s.pick.Same(pick)) {
        s.pageStale = true;
        s.toTop = true;
        s.reveal = !byHand;
        s.wayByHand = false;
    }
    if (byHand) {
        s.toTop = true;       // also of the page that is up
        s.pageFrames = 0;
    }
    s.pick = pick;
    s.pick.byHand = byHand;
}

void MakeList(const Frame& frame)
{
    State& s = g_state;
    const fl::Index& index = *frame.index;
    const auto started = std::chrono::steady_clock::now();
    if (s.index != &index) {
        s.pick = Pick();
        s.lessons.clear();  // the hulls in them are of the ships there are
    }
    s.index = &index;
    s.knownVersion = frame.knownVersion;
    s.askedVersion = frame.askedVersion;
    s.patrols = frame.patrols;
    s.pilot = frame.pilot;
    s.known = frame.known;
    s.asker = sm::MakeAsker(index, frame.patrols, frame.known, frame.pilot, frame.asked);
    s.offers = sm::FindOffers(s.asker);
    s.why = sm::WhyNoRuns(s.asker, s.offers);
    if (s.multiplayer = frame.multiplayer; s.offers.goods.empty() && frame.known != nullptr && frame.visited == nullptr)
        s.why.text = NothingYet(frame, "");  // as on every other page
    s.listFrames = 0;
    s.pageStale = true;

    // What the player chose stays, also when it is no longer among the best: they may be on their way
    // with it. So does what the page chose itself, once the load has been paid for.
    bool keep = false;
    if (s.pick.about == About::Run) {
        fl::RunOffer run;
        keep = (s.pick.byHand || sm::Carried(s.asker, s.pick.good) > 0) && sm::FindRun(s.asker, s.pick.good, s.pick.buyBase, s.pick.sellBase, &run);
    } else {
        keep = s.pick.byHand && (s.pick.about == About::Lessons || FindGood(s.pick.good) != nullptr);
    }
    if (!keep)
        Choose(FirstPick(), false);

    if (!frame.diagnostics)
        return;
    Log("ui: black market: %u goods, %u runs open, %u runs closed; hold %d%s, %s, from '%s'; made in %.1f ms", static_cast<unsigned>(s.offers.goods.size()),
        static_cast<unsigned>(s.offers.open.size()), static_cast<unsigned>(s.offers.closed.size()), s.asker.hold, s.asker.holdKnown ? "" : " (not known)",
        s.asker.broke ? "no credits" : s.asker.credits > 0.0 ? (fl::FormatNumber(s.asker.credits) + " credits").c_str() : "any amount of credits",
        s.asker.from >= 0 ? SystemName(index, s.asker.from).c_str() : "anywhere",
        std::chrono::duration<double, std::milli>(std::chrono::steady_clock::now() - started).count());
    if (!s.why.text.empty())
        Log("ui: black market: list says: %s", s.why.text.c_str());
}

// Who scans along a way and in which systems, a line for each: for the tooltip.
std::string WhoAndWhere(const fl::Index& index, const fl::Way& way)
{
    struct Watching {
        std::string name;
        bool lawful = false;
        std::vector<int> systems;
    };
    std::vector<Watching> all;
    for (const fl::WayLeg& leg : way.legs)
        for (const fl::WayLeg::Seen& seen : leg.seen) {
            const std::string name = fl::FactionInWords(index, seen.who.faction, true);
            auto one = std::find_if(all.begin(), all.end(), [&](const Watching& w) { return w.name == name && w.lawful == seen.who.lawful; });
            if (one == all.end())
                one = all.insert(all.end(), {name, seen.who.lawful, {}});
            if (one->systems.empty() || one->systems.back() != leg.system)
                one->systems.push_back(leg.system);
        }
    std::stable_partition(all.begin(), all.end(), [](const Watching& w) { return w.lawful; });
    std::string text;
    for (const Watching& w : all) {
        std::vector<std::string> names;
        for (const int system : w.systems)
            names.push_back(SystemName(index, system));
        text += (text.empty() ? "" : "\n") + w.name + (w.lawful ? "" : " (robbers)") + " in " + sm::Listed(names);
    }
    if (text.empty())
        return sm::NobodyNear(way.watch);
    return way.watch.notKnown > 0 ? text + "\nWho else patrols could not be read." : text;
}

void MakeWays()
{
    State& s = g_state;
    const fl::Index& index = *s.index;
    for (size_t i = 0; i < 3; ++i) {
        const fl::Way& way = s.run.run.By(kWays[i]);
        WayRow row;
        row.way = kWays[i];
        row.found = way.Found();
        if (row.found) {
            row.jumps = fl::FormatNumber(way.jumps);
            row.patrols = sm::AboutPatrols(way.watch);
            row.level = way.watch.Level();
            row.who = WhoAndWhere(index, way);
            row.wear = sm::WearLine(way);
            row.deadly = Deadly(way);
            row.enemies = EnemiesOn(way);
            std::vector<std::string> systems;
            for (const int system : sm::ScannedIn(way))
                systems.push_back(SystemName(index, system));
            row.scans = !systems.empty() ? sm::Listed(systems, 3) : way.watch.notKnown > 0 ? "not known" : "nowhere";
            for (size_t before = 0; before < i; ++before)
                if (fl::SameWay(way, s.run.run.By(kWays[before]))) {
                    row.scans = std::string("as ") + (kWays[before] == fl::WayChoice::Shortest ? "shortest" : "balanced");
                    break;
                }
        }
        s.ways[i] = std::move(row);
    }
}

// The map draws that run from now on, by that way of the three.
void PutOnMap(const Frame& frame, const fl::SmugglingRun& run, fl::WayChoice choice)
{
    Shared& shared = *frame.shared;
    const fl::Way& way = run.By(choice);
    shared.routeOwner = kTabBlackMarket;
    shared.routeGood = run.good;
    shared.routeFrom = run.buyBase;
    shared.routeFromHere = -1;
    shared.routeTo = run.sellBase;
    shared.routeWay = way.Systems();
    shared.routeByGates = false;
    shared.routeJumps.clear();
    for (size_t i = 0; i + 1 < way.legs.size(); ++i)
        shared.routeJumps.push_back(way.legs[i].leaveBy);
    shared.routeNote.clear();
    if (way.Found()) {  // otherwise the map looks for one, and says what is wrong with it
        shared.routeNote = std::string("the ") + sm::WayName(choice) + " way";
        shared.routeNote[4] = static_cast<char>(std::tolower(static_cast<unsigned char>(shared.routeNote[4])));
    }
    g_state.onMap = {run.good, run.buyBase, run.sellBase, choice, frame.index, frame.knownVersion, frame.patrols};
    if (frame.diagnostics)
        Log("ui: black market: on the map: '%s > %s' with '%s'%s%s", BaseName(*frame.index, run.buyBase).c_str(), BaseName(*frame.index, run.sellBase).c_str(),
            GoodName(*frame.index, run.good).c_str(), shared.routeNote.empty() ? ", no way found" : ", ", shared.routeNote.c_str());
}

// Whether the map draws the run whose page is up.
bool ItIsOnTheMap(const Frame& frame)
{
    const Pick& pick = g_state.pick;
    const OnMap& there = g_state.onMap;
    return frame.shared->routeOwner == kTabBlackMarket && pick.about == About::Run && pick.good == there.good && pick.buyBase == there.buyBase && pick.sellBase == there.sellBase;
}

void MakeWay(const Frame& frame)
{
    State& s = g_state;
    const fl::Index& index = *s.index;
    s.wayStale = false;
    s.repRules = frame.repRules;
    s.legs.clear();
    s.parties.clear();
    s.unsettled = 0;
    s.partLogged[kWay] = s.partLogged[kSquare] = false;
    const fl::Way& way = s.run.run.By(s.way);
    for (size_t i = 0; i < way.legs.size(); ++i)
        s.legs.push_back({way.legs[i].system, way.legs[i].watch.Level(), EnemiesOn(way, way.legs[i].system), sm::LegWords(s.asker, s.run.run, s.way, i)});
    for (const fl::ToSquare& who : way.toSquare) {
        Party party;
        party.who = who;
        party.words = sm::SquareWords(s.asker, s.run, who);
        s.unsettled += !who.Settled();
        if (frame.repRules == nullptr) {
            party.bribe = {"Who sells bribes is still being read.", sm::Tone::Dim};
        } else if (frame.repRules->bases.empty()) {
            party.bribe = {"Who sells bribes could not be read.", sm::Tone::Dim};
        } else if (!who.Settled()) {
            fl::RepQuery query;
            query.faction = who.faction;
            query.pilot = frame.pilot;
            query.known = frame.known;
            party.bribe = sm::BribeWords(index, fl::PlanStanding(index, *frame.repRules, query));
        }
        s.parties.push_back(std::move(party));
    }
    if (frame.diagnostics && s.pick.about == About::Run)
        Log("ui: black market: way chosen: %s, %u legs, %u to square, %u settled", sm::WayName(s.way), static_cast<unsigned>(s.legs.size()),
            static_cast<unsigned>(s.unsettled), static_cast<unsigned>(s.parties.size() - s.unsettled));
    // The run the map draws goes by the way chosen here.
    if (ItIsOnTheMap(frame) && s.way != s.onMap.way)
        PutOnMap(frame, s.run.run, s.way);
}

void MakeTalk(const Frame& frame)
{
    State& s = g_state;
    s.lore = frame.lore;
    s.mentions = frame.mentions;
    s.talk.clear();
    if (frame.lore != nullptr && frame.mentions != nullptr && s.pick.about != About::Lessons)
        s.talk = sm::TalkAbout(s.asker, *frame.lore, *frame.mentions, s.pick.good, frame.storyReached);
    s.told = static_cast<size_t>(std::count_if(s.talk.begin(), s.talk.end(), [](const sm::Talk& talk) { return talk.told; }));
    s.talkHeights.assign(s.talk.size(), 0.0f);
    s.partLogged[kTalk] = false;
}

void MakePage(const Frame& frame)
{
    State& s = g_state;
    const fl::Index& index = *s.index;
    const auto started = std::chrono::steady_clock::now();
    s.pageStale = false;
    s.pageFrames = 0;
    s.tooltipFor = -1;
    s.run = fl::RunOffer();
    s.words.clear();
    s.contraband = fl::Contraband();
    s.ends = sm::Ends();
    s.fences.clear();
    s.fencesHeading.clear();
    s.fencesFoot.clear();
    if (s.pick.about == About::Lessons && s.lessons.empty())
        s.lessons = sm::HowItWorks(&index);
    if (s.pick.about != About::Lessons) {
        if (const fl::Contraband* const found = FindGood(s.pick.good))
            s.contraband = *found;
        s.ends = sm::WhereItPays(s.asker, s.contraband);
        s.fences = sm::Fences(s.contraband);
        s.fencesHeading = sm::FencesHeading(s.asker, s.contraband);
        s.fencesFoot = sm::FencesFoot(s.contraband, std::min(s.fences.size(), kMostFences));
    }
    if (s.pick.about == About::Good)
        s.words = sm::WhoLooks(index, s.contraband);
    if (s.pick.about == About::Run) {
        // One of the list is taken from there; one that has dropped out of it is made for itself.
        const fl::RunOffer* listed = nullptr;
        for (const std::vector<fl::RunOffer>* runs : {&s.offers.open, &s.offers.closed})
            for (const fl::RunOffer& run : *runs)
                if (s.pick.Same(PickOf(run)))
                    listed = &run;
        if (listed != nullptr)
            s.run = *listed;
        else
            sm::FindRun(s.asker, s.pick.good, s.pick.buyBase, s.pick.sellBase, &s.run);
        // It opens on the way it is judged by, which its row in the list is about. But on the map stays what is drawn there.
        if (!s.wayByHand)
            s.way = ItIsOnTheMap(frame) ? s.onMap.way : s.run.judgedBy;
        s.words = sm::RunWords(s.asker, s.run);
        s.start = sm::StartWords(s.asker, s.run);
        s.back = sm::BackWords(s.asker, s.run);
    }
    MakeWays();
    MakeWay(frame);
    MakeTalk(frame);

    if (!frame.diagnostics)
        return;
    Log("ui: black market: shows %s, %s; made in %.1f ms", NameOf(index, s.pick).c_str(), s.pick.byHand ? "picked" : "by itself",
        std::chrono::duration<double, std::milli>(std::chrono::steady_clock::now() - started).count());
    for (const sm::Phrase& phrase : s.words)
        Log("ui: black market: %s says: %s", s.pick.about == About::Run ? "run" : "good", phrase.text.c_str());
    if (s.pick.about == About::Good) {
        Log("ui: black market: it pays from '%s' to '%s'", s.ends.buyBase >= 0 ? BaseName(index, s.ends.buyBase).c_str() : "", s.ends.sellBase >= 0 ? BaseName(index, s.ends.sellBase).c_str() : "");
        for (const sm::Phrase& phrase : s.ends.words)
            Log("ui: black market: where it pays says: %s", phrase.text.c_str());
    }
    if (s.pick.about == About::Run)
        Log("ui: black market: run starts: %s; %s", s.start.text.c_str(), s.back.text.c_str());
    if (s.pick.about == About::Run)
        for (const WayRow& row : s.ways)
            Log("ui: black market: way %s: %s", sm::WayName(row.way),
                row.found ? (row.jumps + " jumps, patrols " + row.patrols + ", " + sm::LevelName(row.level) + ", law scans: " + row.scans).c_str() : "none");
}

// --- pieces of a page -----------------------------------------------------------------------------------

// The text broken into lines that fit, at spaces only. Dear ImGui's own way of doing that also breaks
// after commas and full stops: "5,460" is then a 5 at the end of one line and a 460 at the start of the
// next, and "Liberty Police, Inc.," leaves its last comma to the line below.
std::string Broken(const std::string& text, float width)
{
    std::string lines;
    size_t line = 0;  // where the last one begins
    for (size_t at = 0; at < text.size();) {
        size_t end = text.find_first_of(" \n", at);
        end = end == std::string::npos ? text.size() : end;
        const std::string word = text.substr(at, end - at);
        if (lines.size() > line) {
            if (ImGui::CalcTextSize((lines.substr(line) + " " + word).c_str()).x <= width) {
                lines += " ";
            } else {
                lines += "\n";
                line = lines.size();
            }
        }
        lines += word;
        if (end < text.size() && text[end] == '\n') {
            lines += "\n";
            line = lines.size();
        }
        at = end + 1;
    }
    return lines;
}

void Say(const std::string& text, const ImVec4& colour)
{
    ImGui::PushStyleColor(ImGuiCol_Text, colour);
    ImGui::PushTextWrapPos(0.0f);  // also for a word that is too long for any line
    ImGui::TextUnformatted(Broken(text, ImGui::GetContentRegionAvail().x).c_str());
    ImGui::PopTextWrapPos();
    ImGui::PopStyleColor();
}

// Phrases one after the other, those that are meant the same way as one paragraph.
void Paragraphs(const std::vector<sm::Phrase>& phrases)
{
    for (size_t i = 0; i < phrases.size();) {
        std::string text = phrases[i].text;
        const sm::Tone tone = phrases[i].tone;
        for (++i; i < phrases.size() && phrases[i].tone == tone; ++i)
            text += " " + phrases[i].text;
        Say(text, Colour(tone));
    }
}

// At the pointer.
void Tip(const Frame& frame, const std::string& text)
{
    if (!ImGui::BeginTooltip())
        return;
    ImGui::TextUnformatted(Broken(text, 360.0f * frame.scale).c_str());
    ImGui::EndTooltip();
}

// A name that leads to its page, with its place in the log.
void Link(const Frame& frame, Leads leads, int id, const std::string& name, const ImVec4& colour)
{
    NameLink(frame, leads, id, name.c_str(), colour);
    const char* const what = leads == Leads::Base ? "base" : leads == Leads::System ? "system" : leads == Leads::Good ? "good" : "faction";
    if (g_state.diagnostics && g_state.pageFrames == 3 && ImGui::IsItemVisible())
        LogPlace(std::string("link to ") + what + " '" + name + "'");
}

// The next item goes on the same line if it fits there, and else on a line of its own.
void SameLineIfRoom(const char* text)
{
    const float right = ImGui::GetCursorScreenPos().x + ImGui::GetContentRegionAvail().x;
    if (ImGui::GetItemRectMax().x + ImGui::GetStyle().ItemSpacing.x + ImGui::CalcTextSize(text).x <= right)
        ImGui::SameLine();
}

void BaseLink(const Frame& frame, int base)
{
    Link(frame, Leads::Base, base, BaseName(*frame.index, base), BaseColour(frame, base));
    if (ImGui::IsItemHovered(ImGuiHoveredFlags_ForTooltip)) {
        const std::string owner = OwnerLine(frame, base);
        if (!owner.empty())
            ImGui::SetTooltip("%s", owner.c_str());
    }
}

void SystemLink(const Frame& frame, int system, const ImVec4& colour)
{
    Link(frame, Leads::System, system, SystemName(*frame.index, system), colour);
}

// "Sold at Mactan Base  Magellan"
void PlaceLine(const Frame& frame, const char* lead, int base)
{
    ImGui::TextDisabled("%s", lead);
    ImGui::SameLine();
    ImGui::PushID(lead);
    BaseLink(frame, base);
    const int system = frame.index->universe.bases[static_cast<size_t>(base)].system;
    SameLineIfRoom(SystemName(*frame.index, system).c_str());
    SystemLink(frame, system, style::Dim);
    ImGui::PopID();
}

// The good's picture and its name, which leads to its own page. What follows goes beside the picture
// until EndPictured.
bool BeginPictured(const Frame& frame, int good)
{
    icons::Picture picture;
    const bool pictured = frame.largeIconSize > 0.0f && icons::Find(good, true, &picture);
    if (pictured) {
        ImGui::Image(picture.texture, ImVec2(frame.largeIconSize, frame.largeIconSize), picture.uv0, picture.uv1);
        ImGui::SameLine();
        ImGui::BeginGroup();
    }
    ImGui::PushFont(style::HeadingFont());
    Link(frame, Leads::Good, good, GoodName(*frame.index, good), style::Bright);
    ImGui::PopFont();
    return pictured;
}

void EndPictured(bool pictured)
{
    if (pictured)
        ImGui::EndGroup();
}

// --- a run: its three ways ---------------------------------------------------------------------------------

void WaysTable(const Frame& frame)
{
    State& s = g_state;
    const float pad = ImGui::GetStyle().CellPadding.x * 2.0f;
    const auto wide = [pad](const char* text) { return ImGui::CalcTextSize(text).x + pad; };
    float patrols = wide("about 10 ");
    float word = 0.0f;  // the longest in the names of the systems: they are broken between words, and nowhere else
    for (const WayRow& row : s.ways) {  // "about 3 or more", where part of the way could not be read
        patrols = std::max(patrols, wide((row.patrols + " ").c_str()));
        word = std::max(word, WidestWord(row.scans));
    }
    constexpr ImGuiTableColumnFlags fixed = ImGuiTableColumnFlags_WidthFixed;
    const std::vector<TableColumn> columns = {{"Way", fixed, wide("Balanced "), wide("Balanced ")},
                                              {"Jumps", fixed, wide("Jumps "), wide("Jumps ")},
                                              {"Patrols", fixed, patrols, patrols},
                                              {"How watched", fixed, wide("heavily watched "), wide("heavily watched ")},
                                              {"Scanned in", ImGuiTableColumnFlags_WidthStretch, 1.0f, word}};
    const Sideways around("around the ways", LeastWidth(columns));
    if (!ImGui::BeginTable("ways", static_cast<int>(columns.size()), kTableFlags & ~ImGuiTableFlags_Resizable, ImVec2(around.Width(), 0.0f)))
        return;
    for (const TableColumn& column : columns)
        ImGui::TableSetupColumn(column.name, column.flags, column.usual);
    HeadersRow();
    for (size_t i = 0; i < 3; ++i) {
        const WayRow& row = s.ways[i];
        ImGui::TableNextRow();
        ImGui::TableNextColumn();
        const bool chosen = row.way == s.way;
        if (chosen)
            ImGui::PushStyleColor(ImGuiCol_Text, style::Accent);
        const ImVec2 at = ImGui::GetCursorScreenPos();
        const float high = ImGui::GetTextLineHeight(), second = high + std::floor(2.0f * frame.scale);  // the mark's line
        if (ImGui::Selectable(sm::WayName(row.way), chosen, ImGuiSelectableFlags_SpanAllColumns, ImVec2(0.0f, row.deadly ? second + high : 0.0f)) && !chosen) {
            s.way = row.way;
            s.wayByHand = true;
            s.wayStale = true;
        }
        if (chosen)
            ImGui::PopStyleColor();
        if (frame.diagnostics && s.pageFrames == 3)
            LogPlace(std::string("way ") + sm::WayName(row.way));
        if (row.found && ImGui::IsItemHovered(ImGuiHoveredFlags_ForTooltip)) {
            const std::string tip = row.who + (row.wear.empty() ? "" : "\n" + row.wear);
            ImGui::SetTooltip("%s", tip.c_str());
            if (frame.diagnostics && s.tooltipFor != static_cast<int>(i)) {
                s.tooltipFor = static_cast<int>(i);
                std::string line = tip;
                std::replace(line.begin(), line.end(), '\n', ';');
                Log("ui: black market: tooltip of way %s: %s", sm::WayName(row.way), line.c_str());
            }
        }
        // To be seen without pointing: how much it is stands above the table. On a line of its own, or in a small window
        // the names of the systems have no room.
        if (row.deadly) {
            ImGui::SetCursorScreenPos(ImVec2(at.x, at.y + second));
            ImGui::TextColored(style::Warning, "%s", kDeadly);
            if (frame.diagnostics && s.pageFrames == 3)
                LogPlace(std::string("mark of way ") + sm::WayName(row.way));
        }
        ImGui::TableNextColumn();
        FigureRight(row.jumps.c_str());
        ImGui::TableNextColumn();
        ImGui::TextUnformatted(row.patrols.c_str());
        ImGui::TableNextColumn();
        const Toned level = LevelWord(row.level, row.enemies);
        ImGui::TextColored(level.colour, "%s", level.text.c_str());
        ImGui::TableNextColumn();
        ImGui::TextUnformatted(Broken(row.scans, ImGui::GetContentRegionAvail().x).c_str());
    }
    ImGui::EndTable();
}

void DrawWay(const Frame& frame)
{
    const State& s = g_state;
    for (size_t i = 0; i < s.legs.size(); ++i) {
        const Leg& leg = s.legs[i];
        ImGui::PushID(static_cast<int>(i));
        if (i > 0)
            ImGui::Spacing();
        SystemLink(frame, leg.system, style::Bright);
        ImGui::SameLine();
        const Toned level = LevelWord(leg.level, leg.enemies);
        ImGui::TextColored(level.colour, "%s", level.text.c_str());
        ImGui::Indent(ImGui::GetStyle().IndentSpacing * 0.5f);
        Paragraphs(leg.words);
        ImGui::Unindent(ImGui::GetStyle().IndentSpacing * 0.5f);
        ImGui::PopID();
    }
    if (!s.back.text.empty()) {
        ImGui::Spacing();
        Say(s.back.text, Colour(s.back.tone));
    }
}

void DrawSquare(const Frame& frame)
{
    const State& s = g_state;
    Say(sm::kBribesDoNotStopScans, style::Bright);
    if (frame.pilot == nullptr) {
        Say(frame.multiplayer ? "How anyone regards you is not known: the server keeps your pilot." : "How anyone regards you is not known: no save game was found.", style::Dim);
        return;
    }
    const bool allRead = s.run.run.By(s.way).watch.notKnown == 0;
    if (s.parties.empty())
        Say(allRead ? kNobodyHostile : kNobodyKnownHostile, allRead ? style::Good : style::Warning);
    for (const Party& party : s.parties) {
        ImGui::Spacing();
        ImGui::PushID(party.who.faction);
        const std::string name = fl::FactionInWords(*frame.index, party.who.faction, true);
        Link(frame, Leads::Faction, party.who.faction, name, AttitudeColour(fl::AttitudeAt(party.who.standing)));
        const std::string standing = std::string(AttitudeWord(fl::AttitudeAt(party.who.standing))) + " (" + rep::Points(party.who.standing) + ")";
        SameLineIfRoom(standing.c_str());
        ImGui::TextDisabled("%s", standing.c_str());
        ImGui::Indent(ImGui::GetStyle().IndentSpacing * 0.5f);
        Paragraphs(party.words);
        if (!party.bribe.text.empty())
            Say(party.bribe.text, Colour(party.bribe.tone));
        ImGui::Unindent(ImGui::GetStyle().IndentSpacing * 0.5f);
        ImGui::PopID();
    }
    if (!allRead && !s.parties.empty()) {
        ImGui::Spacing();
        Say(kOthersNotKnown, style::Warning);
    }
}

// --- who buys it, and who talks about it --------------------------------------------------------------------

// Beside a base whose owners are hostile to the pilot, in the words the page has for that elsewhere; "" beside others.
// Those who are inside already can do business there once.
const char* TurnsAway(const Frame& frame, int base)
{
    fl::Attitude attitude = fl::Attitude::Neutral;
    double standing = 0.0;
    if (!BaseAttitude(frame, base, &attitude, &standing) || attitude != fl::Attitude::Hostile)
        return "";
    return frame.pilot->base == base ? "turns you away once you have left" : "turns you away";
}

void DrawFences(const Frame& frame)
{
    const State& s = g_state;
    SectionText("Fences");
    Say(s.fencesHeading, style::Dim);
    if (s.fences.empty())
        return;
    const fl::Index& index = *frame.index;
    const size_t shown = std::min(s.fences.size(), kMostFences);
    float bases = 0.0f, systems = 0.0f;
    double dearest = 0.0;
    bool moved = false;
    for (size_t row = 0; row < shown; ++row) {
        const int base = s.fences[row].base;
        bases = std::max(bases, ImGui::CalcTextSize(BaseName(index, base).c_str()).x);
        if (*TurnsAway(frame, base) != '\0')
            bases = std::max(bases, ImGui::CalcTextSize("turns you away").x);
        systems = std::max(systems, ImGui::CalcTextSize(SystemOfBase(index, base).c_str()).x);
        dearest = std::max(dearest, s.fences[row].price);
        moved = moved || !Usually(frame, base, s.contraband.good).empty();
    }
    const std::vector<TableColumn> columns = {{"Base", ImGuiTableColumnFlags_WidthStretch, 3.0f, bases},
                                              {"System", ImGuiTableColumnFlags_WidthStretch, 2.0f, systems},
                                              {"Pays", ImGuiTableColumnFlags_WidthFixed, 84.0f * frame.scale, PriceWidth(dearest, moved)}};
    {
        const Sideways around("around the fences", LeastWidth(columns));
        if (!ImGui::BeginTable("fences", static_cast<int>(columns.size()), kTableFlags & ~ImGuiTableFlags_Resizable, ImVec2(around.Width(), 0.0f)))
            return;
        SetUpTable(columns, FitTable(columns));
        for (size_t row = 0; row < shown; ++row) {
            const fl::Dealer& fence = s.fences[row];
            const std::string& name = BaseName(index, fence.base);
            ImGui::PushID(fence.base);
            ImGui::TableNextRow();
            ImGui::TableNextColumn();
            // The words go beside the name where there is room for them, and else under it.
            const ImVec2 at = ImGui::GetCursorScreenPos();
            const float room = ImGui::GetContentRegionAvail().x, after = ImGui::CalcTextSize(name.c_str()).x + ImGui::GetStyle().ItemSpacing.x, line = ImGui::GetTextLineHeight();
            const std::string turned = TurnsAway(frame, fence.base);
            const bool beside = after + ImGui::CalcTextSize(turned.c_str()).x <= room;
            const std::string words = beside ? turned : Broken(turned, room);
            ImGui::PushStyleColor(ImGuiCol_Text, BaseColour(frame, fence.base));
            if (RowNameLink(name.c_str(), beside ? 0.0f : line + ImGui::CalcTextSize(words.c_str()).y))
                LeadTo(frame, Leads::Base, fence.base);
            ImGui::PopStyleColor();
            if (ImGui::IsItemHovered(ImGuiHoveredFlags_ForTooltip)) {
                const std::string owner = OwnerLine(frame, fence.base), usually = UsuallyLine(frame, fence.base, s.contraband.good);
                if (!owner.empty() || !usually.empty())
                    ImGui::SetTooltip("%s%s%s", owner.c_str(), owner.empty() || usually.empty() ? "" : "\n", usually.c_str());
            }
            if (!words.empty()) {
                ImGui::SetCursorScreenPos(beside ? ImVec2(at.x + after, at.y) : ImVec2(at.x, at.y + line));
                ImGui::TextColored(style::Bad, "%s", words.c_str());
            }
            ImGui::TableNextColumn();
            ImGui::TextDisabled("%s", SystemOfBase(index, fence.base).c_str());
            ImGui::TableNextColumn();
            PriceCell(frame, fence.base, s.contraband.good, fence.price);
            ImGui::PopID();
        }
        ImGui::EndTable();
    }
    if (!s.fencesFoot.empty())
        Say(s.fencesFoot, style::Dim);
}

// One rumour with where it is told. Most of a long list is out of sight, and finding out where the
// lines of a text break is the slow part of drawing it: so its height is kept from when it was last
// drawn, and while it is out of sight only its room is taken.
void Rumour(const Frame& frame, size_t i)
{
    State& s = g_state;
    float& height = s.talkHeights[i];
    if (height > 0.0f && !ImGui::IsRectVisible(ImVec2(1.0f, height))) {
        ImGui::Dummy(ImVec2(0.0f, height));
        return;
    }
    const sm::Talk& talk = s.talk[i];
    ImGui::BeginGroup();
    ImGui::PushID(static_cast<int>(i));
    fl::Words where = {{"At "}}, bases;
    for (const int base : talk.bases)
        bases.push_back({BaseName(*frame.index, base), Leads::Base, base});
    for (const fl::Piece& piece : ListedNames(bases, 3))
        where.push_back(piece);
    if (!talk.told) {
        char needs[96];
        _snprintf_s(needs, sizeof(needs), _TRUNCATE, ", at standing %.2f with ", talk.needed);
        where.push_back({needs});
        where.push_back({fl::FactionInWords(*frame.index, talk.faction), Leads::Faction, talk.faction});
    }
    where.push_back({":"});
    TextWithNames(frame, where, style::Dim, s.diagnostics && s.pageFrames == 3 ? "ui: black market: told at" : nullptr);
    ImGui::PopID();
    Say(talk.text, style::Text);
    ImGui::Spacing();
    ImGui::EndGroup();
    height = ImGui::GetItemRectSize().y;
}

void DrawTalk(const Frame& frame)
{
    State& s = g_state;
    SectionText("What people say");
    if (frame.lore == nullptr || frame.mentions == nullptr) {
        Say("The rumours are still being read.", style::Dim);
        return;
    }
    if (s.talk.empty()) {
        Say(frame.known != nullptr ? "Nobody at the bases you have been to talks about it." : "Nobody talks about it.", style::Dim);
        return;
    }
    const float width = ImGui::GetContentRegionAvail().x, font = ImGui::GetFontSize();
    if (width != s.heightsWidth || font != s.heightsFont) {
        s.heightsWidth = width;
        s.heightsFont = font;
        s.talkHeights.assign(s.talk.size(), 0.0f);
    }
    if (s.told == 0)
        Say("Nobody who would tell you now talks about it.", style::Dim);
    for (size_t i = 0; i < s.told; ++i)
        Rumour(frame, i);
    if (s.told < s.talk.size()) {
        char title[96];
        _snprintf_s(title, sizeof(title), _TRUNCATE, "%u more from people who want to know you better first###later", static_cast<unsigned>(s.talk.size() - s.told));
        const bool open = ImGui::CollapsingHeader(title);
        if (frame.diagnostics && s.pageFrames == 3)
            LogPlace("rumours for later");
        if (open)
            for (size_t i = s.told; i < s.talk.size(); ++i)
                Rumour(frame, i);
    }
}

// --- the page ------------------------------------------------------------------------------------------------

void LogPart(int part)
{
    State& s = g_state;
    if (s.partLogged[part])
        return;
    s.partLogged[part] = true;
    const fl::Index& index = *s.index;
    if (part == kWay) {
        for (const Leg& leg : s.legs)
            for (const sm::Phrase& phrase : leg.words)
                Log("ui: black market: way says: %s: %s", SystemName(index, leg.system).c_str(), phrase.text.c_str());
    } else if (part == kSquare) {
        Log("ui: black market: square says: %s", sm::kBribesDoNotStopScans);
        for (const Party& party : s.parties) {
            std::string text;
            for (const sm::Phrase& phrase : party.words)
                text += " " + phrase.text;
            Log("ui: black market: square says: %s:%s %s", fl::FactionInWords(index, party.who.faction, true).c_str(), text.c_str(), party.bribe.text.c_str());
        }
        const bool allRead = s.run.run.By(s.way).watch.notKnown == 0;
        if (s.parties.empty() || !allRead)
            Log("ui: black market: square says: %s", !s.parties.empty() ? kOthersNotKnown : allRead ? kNobodyHostile : kNobodyKnownHostile);
    } else {
        Log("ui: black market: fences and talk: %u fences%s%s; %u rumours, %u told now", static_cast<unsigned>(s.fences.size()), s.fences.empty() ? "" : ", first ",
            s.fences.empty() ? "" : BaseName(index, s.fences.front().base).c_str(), static_cast<unsigned>(s.talk.size()), static_cast<unsigned>(s.told));
    }
}

void DrawRun(const Frame& frame)
{
    State& s = g_state;
    const bool pictured = BeginPictured(frame, s.pick.good);
    PlaceLine(frame, "from", s.pick.buyBase);
    if (!s.start.text.empty()) {
        SameLineIfRoom(s.start.text.c_str());
        ImGui::TextColored(Colour(s.start.tone), "%s", s.start.text.c_str());
    }
    PlaceLine(frame, "to", s.pick.sellBase);
    EndPictured(pictured);
    Paragraphs(s.words);
    ImGui::Spacing();

    if (!s.ways[0].found) {
        const sm::Phrase why = s.asker.WaysKnown() ? sm::Phrase{"You know no open way from the one to the other.", sm::Tone::Warning} : s.why;
        Say(why.text, Colour(why.tone));
        return;
    }
    WaysTable(frame);
    ImGui::Spacing();

    char labels[kParts][48] = {"The way###way", "Whom to square###square", "Fences and talk###talk"};
    // At the pointer: what each is for, and what the number in a name counts.
    std::string says[kParts] = {"The way picked in the table, system by system: how to fly it, and who may be near.",
                                "Who on this way is hostile to you, robs you or owns a base you need, and what would settle it.",
                                "Which bases outside the law buy this, and what people say about it."};
    if (frame.pilot != nullptr) {
        const bool allRead = s.run.run.By(s.way).watch.notKnown == 0;  // else there are at least so many, and of none nobody knows
        _snprintf_s(labels[kSquare], sizeof(labels[kSquare]), _TRUNCATE, allRead ? "Whom to square (%u)###square" : s.unsettled > 0 ? "Whom to square (%u+)###square" : "Whom to square (?)###square",
                    static_cast<unsigned>(s.unsettled));
        says[kSquare] += allRead ? " The number counts those not settled yet."
                         : s.unsettled > 0 ? " The number counts those not settled yet; \"+\": part of the way could not be read, so there may be more."
                                           : " \"?\": part of the way could not be read, so there may be some.";
    }
    int part = -1;
    if (s.toPart) {
        s.toPart = false;
        ImGui::SetScrollHereY(0.0f);  // as far as it goes: nowhere where all of it is in sight
    }
    if (ImGui::BeginTabBar("parts")) {
        for (int i = 0; i < kParts; ++i) {
            const bool lit = i == s.part;
            if (lit)
                ImGui::PushStyleColor(ImGuiCol_Text, style::Accent);
            const bool up = ImGui::BeginTabItem(labels[i]);
            if (lit)
                ImGui::PopStyleColor();
            if (frame.diagnostics && s.pageFrames == 3)
                LogPlace(std::string("part '") + kPartNames[i] + "'");
            if (ImGui::IsItemHovered(ImGuiHoveredFlags_ForTooltip))
                Tip(frame, says[i]);
            if (up) {
                part = i;
                ImGui::EndTabItem();
            }
        }
        ImGui::EndTabBar();
    }
    if (part < 0)
        return;
    if (part != s.part) {
        s.pageFrames = 0;  // other controls: their places are logged again
        s.toPart = true;
    }
    s.part = part;
    if (part == kWay) {
        DrawWay(frame);
    } else if (part == kSquare) {
        DrawSquare(frame);
    } else {
        DrawFences(frame);
        DrawTalk(frame);
    }
    if (frame.diagnostics)
        LogPart(part);
}

// Under the page of a run, and in sight however far that is scrolled: the button that puts the way on the map.
void RunFoot(const Frame& frame)
{
    State& s = g_state;
    // While the map draws this very way the button takes it off again. A route picked in Trade Routes stays picked then,
    // but does not come up in its place.
    const bool there = ItIsOnTheMap(frame) && s.way == s.onMap.way;
    const bool pressed = ImGui::Button(there ? "Remove from map###map" : "Show on map###map");
    if (there)
        ImGui::SetItemTooltip("Takes this run off the map.%s", WaypointsGoToo(*frame.shared, kTabBlackMarket));
    else if (Locked(frame, kTabMap))
        ImGui::SetItemTooltip("%s", LeadTip(frame, kTabMap, "").c_str());
    else
        ImGui::SetItemTooltip("Draws the %s way on the map.", s.way == fl::WayChoice::Shortest ? "shortest" : s.way == fl::WayChoice::Quietest ? "quietest" : "balanced");
    if (frame.diagnostics && s.pageFrames == 3)
        LogPlace(there ? "button 'Remove from map'" : "button 'Show on map'");
    if (pressed && there) {
        TakeWaypointsOut(frame.shared, kTabBlackMarket);
        TakeOffTheMap(frame.shared);
        s.pageFrames = 0;  // another button: its place is logged again
        if (frame.diagnostics)
            Log("ui: black market: taken off the map");
    } else if (pressed) {
        if (!Locked(frame, kTabMap))
            PutOnMap(frame, s.run.run, s.way);
        frame.shared->showTab = kTabMap;
    }
    ImGui::SameLine();
    ImGui::AlignTextToFramePadding();
    if (!s.note.text.empty()) {
        NoteText(s.note);
        ImGui::SameLine();
    }
    // One line, and as much of it as there is room for.
    static const char* const kHints[] = {"Estimates. Point at a way for who is on it and the damage.", "Estimates. Point at a way to see who is on it.",
                                         "Estimates. Point at a way.", "Estimates."};
    std::vector<float> widths;
    for (const char* const hint : kHints)
        widths.push_back(ImGui::CalcTextSize(hint).x);
    if (const int fits = StepThatFits(widths, ImGui::GetContentRegionAvail().x); fits >= 0)
        ImGui::TextDisabled("%s", kHints[fits]);
}

void DrawGood(const Frame& frame)
{
    State& s = g_state;
    const fl::Index& index = *frame.index;
    const fl::Contraband& one = s.contraband;
    const bool pictured = BeginPictured(frame, one.good);
    ImGui::TextDisabled("Contraband, list price %s", fl::FormatNumber(index.goodPrices[static_cast<size_t>(one.good)]).c_str());
    if (const int carried = sm::Carried(s.asker, one.good))
        ImGui::TextColored(style::Accent, "In your hold: %s", fl::FormatNumber(carried).c_str());
    EndPictured(pictured);
    Paragraphs(s.words);

    SectionText("Where it pays");
    const bool hasRun = one.sellBase >= 0;
    const auto priced = [&](const char* lead, int base) {
        PlaceLine(frame, lead, base);
        const std::string price = fl::FormatNumber(fl::PriceNow(index, frame.asked, base, one.good)), usually = Usually(frame, base, one.good);
        SameLineIfRoom(price.c_str());
        ImGui::TextUnformatted(price.c_str());
        if (!usually.empty()) {
            SameLineIfRoom(("(" + usually + ")").c_str());
            ImGui::TextDisabled("(%s)", usually.c_str());
        }
    };
    if (s.ends.buyBase >= 0)
        priced("buy at", s.ends.buyBase);
    if (s.ends.sellBase >= 0)
        priced("sell at", s.ends.sellBase);
    Paragraphs(s.ends.words);
    if (!hasRun) {
        Say(sm::WhyNotThis(s.asker, one), style::Warning);
    } else {
        // A good that takes one unit of hold space brings the same for each and for a unit: once is enough.
        const std::string each = fl::FormatNumber(one.offer.sellPrice - one.offer.buyPrice), unit = fl::FormatNumber(one.offer.marginPerSpace);
        std::string text = each + " more for each, " + (unit == each ? "" : unit + " for a unit of hold space, ") + (one.jumps == 1 ? "1 jump" : fl::FormatNumber(one.jumps) + " jumps") +
                           " away.";
        text += one.lawful.good >= 0 ? " The best lawful cargo on the same run, " + GoodName(index, one.lawful.good) + ", brings " +
                                           fl::FormatNumber(one.lawful.marginPerSpace) + " for a unit of hold space."
                                     : " Nothing lawful is worth carrying on the same run.";
        Say(text, style::Text);
        if (ImGui::Button("Show the ways")) {
            Pick pick;
            pick.about = About::Run;
            pick.good = one.good;
            pick.buyBase = one.buyBase;
            pick.sellBase = one.sellBase;
            Choose(pick, true);
            s.reveal = true;  // by hand, but not in the list: its row can be out of sight there
        }
        if (frame.diagnostics && s.pageFrames == 3)
            LogPlace("button 'Show the ways'");
    }
    DrawFences(frame);
    DrawTalk(frame);
    if (frame.diagnostics)
        LogPart(kTalk);
}

void DrawLessons()
{
    HeadingText("How smuggling works");
    for (const sm::Lesson& lesson : g_state.lessons) {
        SectionText(lesson.title);
        for (const std::string& point : lesson.points) {
            ImGui::Bullet();
            ImGui::SameLine();
            Say(point, style::Text);
        }
    }
}

// --- the list -------------------------------------------------------------------------------------------------

// "+7,500", "2 jumps", "watched", of the way the run is judged by: what it brings in the colour of whether that is worth
// it, and the level in its own. A run that takes a lot off the ship whichever way it is flown says so as its ways do in
// the table, or it would stand there in green with nothing said.
std::vector<Toned> RunNumbers(const fl::RunOffer& run)
{
    const fl::Way& way = run.run.By(run.judgedBy);
    std::vector<Toned> numbers = {{"+" + fl::FormatNumber(run.profit), run.WorthIt() ? style::Good : style::Warning},
                                  {way.jumps == 1 ? "1 jump" : fl::FormatNumber(way.jumps) + " jumps", style::Dim},
                                  LevelWord(way.watch.Level(), EnemiesOn(way))};
    if (DeadlyOnEveryWay(run.run))
        numbers.push_back({kDeadly, style::Warning});
    return numbers;
}

// A row with the good's picture and the lines beside it: names, broken before the ">" and between words where they do
// not fit on one line, and numbers with dots between them, on another line where the first is full. True when it is
// pressed. `last`: gets the middle of the last of the numbers, if any of the row is in sight.
bool PicturedRow(const Frame& frame, int good, const std::vector<std::string>& names, const ImVec4& nameColour, const std::vector<Toned>& numbers, bool selected, ImVec2* last = nullptr)
{
    constexpr char kDot[] = " \xC2\xB7 ";
    const float gap = std::floor(6.0f * frame.scale), line = ImGui::GetTextLineHeight(), dot = ImGui::CalcTextSize(kDot).x;
    const float left = frame.iconSize > 0.0f ? frame.iconSize + gap : 0.0f;
    const float room = ImGui::GetContentRegionAvail().x - left;
    std::string words;
    for (const std::string& name : names)
        words += (words.empty() ? "" : " > ") + name;
    if (names.size() == 2 && ImGui::CalcTextSize(words.c_str()).x > room)
        words = Broken(names[0], room) + "\n" + Broken("> " + names[1], room);
    else
        words = Broken(words, room);
    struct Place {
        float x, line;
    };
    std::vector<Place> places;
    float x = 0.0f, below = 0.0f;
    for (const Toned& piece : numbers) {
        const float wide = ImGui::CalcTextSize(piece.text.c_str()).x;
        if (!places.empty() && x + dot + wide > room) {
            x = 0.0f;
            ++below;
        } else if (!places.empty()) {
            x += dot;
        }
        places.push_back({x, below});
        x += wide;
    }
    const float named = ImGui::CalcTextSize(words.c_str()).y, text = named + line * (below + 1.0f);
    const float height = std::max(text, frame.iconSize);
    const ImVec2 corner = ImGui::GetCursorScreenPos();
    const ImVec2 spot(std::floor(corner.x), std::floor(corner.y));
    const bool pressed = ImGui::Selectable("##row", selected, 0, ImVec2(0.0f, height));
    if (!ImGui::IsItemVisible())
        return pressed;
    DrawIcon(frame, good, ImVec2(spot.x, spot.y + std::floor((height - frame.iconSize) * 0.5f)));
    ImDrawList* const canvas = ImGui::GetWindowDrawList();
    const ImVec2 from(spot.x + left, spot.y + std::floor((height - text) * 0.5f));
    canvas->AddText(from, ImGui::GetColorU32(selected ? style::Accent : nameColour), words.c_str());
    for (size_t i = 0; i < numbers.size(); ++i) {
        const ImVec2 at(from.x + places[i].x, from.y + named + line * places[i].line);
        if (i > 0 && places[i].line == places[i - 1].line)
            canvas->AddText(ImVec2(at.x - dot, at.y), ImGui::GetColorU32(style::Dim), kDot);
        canvas->AddText(at, ImGui::GetColorU32(numbers[i].colour), numbers[i].text.c_str());
        if (last != nullptr)
            *last = ImVec2(at.x + ImGui::CalcTextSize(numbers[i].text.c_str()).x * 0.5f, at.y + line * 0.5f);
    }
    return pressed;
}

// `damage`: where the row has that mark, if it has.
void AfterRow(const Frame& frame, bool selected, const std::string& what, const ImVec2* damage = nullptr)
{
    State& s = g_state;
    if (selected && s.reveal) {
        s.reveal = false;
        const float top = ImGui::GetWindowPos().y;
        if (ImGui::GetItemRectMin().y < top || ImGui::GetItemRectMax().y > top + ImGui::GetWindowHeight())  // not all of it is in sight
            ImGui::SetScrollHereY(0.5f);
    }
    if (!frame.diagnostics || s.listFrames != 3)
        return;
    // Only of a row that is in sight with all it says: the mark is on the last of its lines. (What can be pressed reaches
    // half-way to the rows beside it.)
    const float between = std::ceil(ImGui::GetStyle().ItemSpacing.y * 0.5f);
    if (!InSight(ImGui::GetItemRectMin().y + between, ImGui::GetItemRectMax().y - between))
        return;
    LogPlace(what);
    if (damage != nullptr)
        Log("ui: black market: damage mark of %s centre at %.0f, %.0f", what.c_str(), damage->x, damage->y);
}

void RunRows(const Frame& frame, const char* id, const std::vector<fl::RunOffer>& runs)
{
    State& s = g_state;
    const fl::Index& index = *frame.index;
    ImGui::PushID(id);
    for (size_t i = 0; i < runs.size(); ++i) {
        const fl::RunOffer& run = runs[i];
        const Pick pick = PickOf(run);
        const bool selected = s.pick.Same(pick);
        const std::string &from = BaseName(index, run.run.buyBase), &to = BaseName(index, run.run.sellBase);
        const std::string row = "row '" + from + " > " + to + "'";
        const bool deadly = DeadlyOnEveryWay(run.run);
        ImVec2 last;
        ImGui::PushID(static_cast<int>(i));
        if (PicturedRow(frame, run.run.good, {from, to}, style::Text, RunNumbers(run), selected, &last))
            Choose(pick, true);
        if (ImGui::IsItemHovered(ImGuiHoveredFlags_ForTooltip)) {
            std::string tip = sm::RunTip(s.asker, run);
            if (deadly) {  // the number is that of the way whose jumps and level the row has
                const char* const which = run.judgedBy == fl::WayChoice::Shortest ? "shortest" : run.judgedBy == fl::WayChoice::Quietest ? "quietest" : "balanced";
                tip += (tip.empty() ? "" : "\n") + ("Every way takes a lot off the ship, the " + std::string(which)) + " one " + sm::AboutHull(run.run.By(run.judgedBy)) +
                       ", by estimate; hull and equipment share it.";
            }
            if (!tip.empty())
                Tip(frame, tip);
            if (frame.diagnostics && !s.tipFor.Same(pick)) {
                s.tipFor = pick;
                std::replace(tip.begin(), tip.end(), '\n', ';');
                Log("ui: black market: tooltip of run '%s > %s': %s", from.c_str(), to.c_str(), tip.c_str());
            }
        }
        ImGui::PopID();
        AfterRow(frame, selected, row, deadly ? &last : nullptr);
    }
    ImGui::PopID();
}

void DrawList(const Frame& frame)
{
    State& s = g_state;
    const fl::Index& index = *frame.index;
    const float below = ImGui::GetTextLineHeightWithSpacing() + ImGui::GetStyle().ItemSpacing.y * 2.0f + ImGui::GetStyle().SeparatorTextBorderSize;
    ImGui::BeginChild("rows", ImVec2(0.0f, -below));
    if (frame.asked != nullptr && !s.offers.goods.empty())
        PricesHaveMoved(frame, false, frame.diagnostics && s.listFrames == 3);
    if (!s.offers.goods.empty()) {
        SectionText("Contraband");
        for (const fl::Contraband& one : s.offers.goods) {
            Pick pick;
            pick.about = About::Good;
            pick.good = one.good;
            const bool selected = s.pick.Same(pick);
            const bool hasRun = one.sellBase >= 0;
            std::vector<Toned> numbers = {{one.sellers.empty() ? "not seen for sale" : "no run with it", style::Dim}};
            if (hasRun)
                numbers = {{"buy " + fl::FormatNumber(one.offer.buyPrice), style::Dim}, {"sell " + fl::FormatNumber(one.offer.sellPrice), style::Dim}};
            ImGui::PushID(one.good);
            if (PicturedRow(frame, one.good, {GoodName(index, one.good)}, style::Text, numbers, selected))
                Choose(pick, true);
            ImGui::PopID();
            AfterRow(frame, selected, "row '" + GoodName(index, one.good) + "'");
        }
        SectionText("Best runs");
    }
    if (!s.why.text.empty())
        Say(s.why.text, Colour(s.why.tone));
    if (s.offers.open.size() > 1) {  // one alone is in no order
        Say(sm::kRunsOrder, style::Dim);
        if (ImGui::IsItemHovered(ImGuiHoveredFlags_ForTooltip))
            Tip(frame, sm::kRunsOrderTip);
        if (frame.diagnostics && s.listFrames == 3)
            LogPlace("order of the runs");
    }
    RunRows(frame, "open", s.offers.open);
    if (!s.offers.closed.empty()) {
        SectionText("Cannot dock now");  // turned away, or closed by the story
        RunRows(frame, "closed", s.offers.closed);
    }
    ImGui::EndChild();

    ImGui::Separator();
    Pick lessons;
    if (ListSelectable("How smuggling works", s.pick.about == About::Lessons))
        Choose(lessons, true);
    if (frame.diagnostics && s.listFrames == 3)
        LogPlace("row 'How smuggling works'");
}

}  // namespace

void KeepRunOnMapCurrent(const Frame& frame)
{
    const OnMap there = g_state.onMap;
    Shared& shared = *frame.shared;
    if (shared.routeOwner != kTabBlackMarket || (there.index == frame.index && there.knownVersion == frame.knownVersion && there.patrols == frame.patrols))
        return;
    fl::RunOffer run;
    if (there.index == frame.index && sm::FindRun(sm::MakeAsker(*frame.index, frame.patrols, frame.known, frame.pilot, frame.asked), there.good, there.buyBase, there.sellBase, &run)) {
        PutOnMap(frame, run.run, there.way);
        return;
    }
    // The player of that save does not know one of its bases, or the good is not traded there.
    TakeOffTheMap(&shared);
    shared.routeOwner = kTabRoutes;  // not at the player's word: a route that is picked there comes up in its place
    if (frame.diagnostics)
        Log("ui: black market: the run on the map is let go of");
}

bool RunOnTheMap(const Frame& frame, PickNow* now)
{
    const OnMap& there = g_state.onMap;
    if (frame.shared->routeOwner != kTabBlackMarket || there.good < 0)
        return false;
    now->kind = data::KeptPick::Kind::Run;
    now->good = there.good;
    now->from = there.buyBase;
    now->to = there.sellBase;
    now->way = there.way;
    return true;
}

std::string PickRunAgain(const Frame& frame, const PickNow& was)
{
    if (Locked(frame, kTabBlackMarket) || Locked(frame, kTabMap))
        return "its page is off";
    fl::RunOffer run;
    if (!sm::FindRun(sm::MakeAsker(*frame.index, frame.patrols, frame.known, frame.pilot, frame.asked), was.good, was.from, was.to, &run))
        return "it is no run to fly for this pilot";
    PutOnMap(frame, run.run, was.way);
    // The page opens on it, as it was left.
    MakeList(frame);
    Choose(PickOf(run), true);
    return std::string();
}

void DrawBlackMarket(const Frame& frame)
{
    State& s = g_state;
    if (s.index != frame.index || s.knownVersion != frame.knownVersion || s.askedVersion != frame.askedVersion || s.patrols != frame.patrols || s.pilot != frame.pilot || s.known != frame.known ||
        s.multiplayer != frame.multiplayer)
        MakeList(frame);
    if (frame.tabFrames == 1)
        s.listFrames = s.pageFrames = 0;  // everything may be somewhere else since the page was last up
    ++s.listFrames;
    s.diagnostics = frame.diagnostics;
    FollowWaypointsNote(frame, kTabBlackMarket, &s.note);

    // --- left: what to look at ------------------------------------------------------------------
    // In a narrow window it gives way to the page, as far as a run's numbers then still find room on two lines.
    const float u = frame.scale, list = std::floor(std::clamp(ImGui::GetContentRegionAvail().x - 396.0f * u, 210.0f * u, 300.0f * u));
    ImGui::BeginChild("which", ImVec2(list, 0.0f), ImGuiChildFlags_Borders);
    DrawList(frame);
    ImGui::EndChild();

    if (s.pageStale)
        MakePage(frame);
    if (s.wayStale || (s.pick.about == About::Run && s.repRules != frame.repRules))
        MakeWay(frame);
    if (s.lore != frame.lore || s.mentions != frame.mentions)
        MakeTalk(frame);
    ++s.pageFrames;

    // --- right: the page about it ------------------------------------------------------------------
    ImGui::SameLine();
    ImGui::BeginGroup();
    if (s.toTop) {
        s.toTop = false;
        ImGui::SetNextWindowScroll(ImVec2(0.0f, 0.0f));
    }
    const bool foot = s.pick.about == About::Run && s.ways[0].found;
    ImGui::BeginChild("page", ImVec2(0.0f, foot ? -ImGui::GetFrameHeightWithSpacing() : 0.0f));
    if (s.pick.about == About::Run)
        DrawRun(frame);
    else if (s.pick.about == About::Good)
        DrawGood(frame);
    else
        DrawLessons();
    ImGui::EndChild();
    if (foot)
        RunFoot(frame);
    ImGui::EndGroup();
}

}  // namespace tv::ui
