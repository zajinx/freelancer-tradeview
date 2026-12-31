// Trade Routes: the ship's computer. What to carry from where to where, best first, starting from
// what the pilot flies and where they are; what to look out for on the way; and, for the route
// that is picked, all of it spelled out. Above the list what is in the hold already, and who takes it.
#include "ui.h"

#include <algorithm>
#include <chrono>
#include <cmath>
#include <cstdint>
#include <cstdio>
#include <string>
#include <unordered_map>
#include <utility>
#include <vector>

#include "data/memory.h"
#include "fldata/access.h"
#include "fldata/doubles.h"
#include "fldata/format.h"
#include "fldata/holdsales.h"
#include "fldata/landing.h"
#include "fldata/risk.h"
#include "fldata/routes.h"
#include "fldata/starmap.h"
#include "imgui_internal.h"  // where the table's columns are, for the log
#include "kept_route.h"
#include "log.h"
#include "render/style.h"
#include "tabs.h"
#include "ui_common.h"

namespace tv::ui {
namespace {

constexpr int kMostCargo = 1000000;
constexpr int kMostCredits = 2000000000;
constexpr float kNarrow = 640.0f;  // a table with less room than this scrolls sideways rather than cut its names
constexpr size_t kShortList = 20;  // fewer routes than this do not fill the window
constexpr size_t kHoldRows = 4;    // so many goods of the hold are in sight at once; where there are more, they scroll

// Who takes an interest in a cargo, the worst first.
enum class Interest {
    Contraband,      // lawful factions scan holds for it
    Wanted,          // unlawful ones do, and are keen on it
    Unknown,         // it may be one of those two: who patrols on the way has not been read (yet)
    Mild,            // the same, but less keen
    WantedByFriends, // unlawful ones do, but they are friendly to the pilot
    None
};

// Part of what there is to say about a route.
struct Phrase {
    std::string text;
    ImVec4 colour;
    bool goesOn;  // stands on the same line as the one before it, if there is room
};

// What there is to fill the hold with: either can be what keeps a load small.
struct Means {
    int hold = 0;
    double credits = 0.0;  // 0: money is no object
};

struct State {
    int cargo = 100;
    int credits = 0;   // 0 = no limit
    int maxJumps = 0;  // 0 = any
    bool gatesOnly = false;
    bool avoidLocked = false;
    bool skipHostile = true;  // counts only while there is a pilot
    bool roundTrip = false;
    int fromSystem = -1;
    // Set by hand: the pilot's own value no longer goes into that field.
    bool cargoByHand = false, creditsByHand = false, fromByHand = false, avoidLockedByHand = false;

    const fl::Index* builtFor = nullptr;
    int knownVersion = -1;  // which save game the routes were found for
    int askedVersion = -1;  // and at which prices
    bool stale = true;
    bool logPicture = true;  // the first row's picture has not been reported to the log since the rows last changed
    bool noCredits = false;  // the list is empty because the pilot has nothing to buy cargo with
    size_t outOfReach = 0;   // of a short list: how many routes more there would be if money were no object
    int shutIn = -1;         // of an empty one: the base the pilot is docked at and could not come back to, if that is what keeps it empty
    bool littleKnown = false;  // of an empty one: between the bases that are known no setting would bring a route up...
    bool outOfBounds = false;  // ...though there is one but for what is closed to the pilot, or not sold to them
    int settle = 0;          // frames until everything is where it will stay, and the log can be told where that is
    WaypointsNote note;      // what came of Clear, where it was to take waypoints out of the game too
    bool shownRoundTrip = false;  // what `routes` holds, and the travel rules it was found under
    fl::JumpFilter shownFilter;
    std::vector<fl::Route> routes;
    fl::RouteColumn sortColumn = fl::RouteColumn::Profit;
    bool sortDescending = true;

    // Worked out for the rows that have been on screen, and kept until the list is made again.
    std::unordered_map<uint64_t, std::vector<int>> ways;  // by both systems
    std::unordered_map<uint64_t, Interest> interests;     // by good and both systems

    // Who looks into holds, per system: those whose patrols fly there. Empty until that has been
    // read, and where it could not be.
    const fl::PatrolMap* patrols = nullptr;  // what it was made from
    bool scansKnown = false;
    std::vector<std::vector<int>> scanning;

    // What is aboard, and who takes it from where the pilot is: found with the routes, under the same settings.
    std::vector<fl::HoldSale> hold;
    int buyersOf = -1;                  // the list is of who takes this good of the hold; -1: of routes
    std::vector<fl::HoldBuyer> buyers;  // that list, in the order of its table
    fl::BuyerColumn buyerColumn = fl::BuyerColumn::Brings;
    bool buyersDescending = true;

    bool picked = false;
    fl::Route pick;              // a load that is aboard already begins at no base (Aboard)
    bool pickRoundTrip = false;  // it was picked among the round trips
    Means pickMeans;             // what its load was worked out with
    std::vector<Phrase> pickText;
    int historyVersion = -1;     // the history that was asked what was paid for it
    int pickRow = -1;  // where it stood in the list when it was clicked
    int reveal = 0;  // frames in which the picked row is still to be scrolled into view

    // How wide the widest thing in each column of the table is, worked out when the list or the letters change.
    std::vector<float> widest, widestShort;  // the second with bases and goods by their names alone
    float measuredFont = 0.0f, measuredIcon = 0.0f;  // the size of the letters and of the pictures at that time
    bool measureAgain = true;
    bool shortNames = false;  // the second is what is in the rows now

    bool pointed = false;  // the pointer is on a row of a table, in this frame
    fl::Route pointedAt;  // the route `pointedText` is about; none while its good is -1
    std::vector<Phrase> pointedText;
};

State g_state;

// --- what the pilot brings along --------------------------------------------------------------------

// Puts the ship's hold, the pilot's credits and the system they are in into every field that has
// not been set by hand.
void TakePilot(const Frame& frame)
{
    State& s = g_state;
    if (!s.avoidLockedByHand)
        s.avoidLocked = frame.pilot != nullptr;  // without a pilot only the locks of a new game are known, long opened for most
    if (frame.pilot == nullptr)
        return;
    const fl::Situation& pilot = *frame.pilot;
    if (!s.cargoByHand && pilot.hold > 0)
        s.cargo = std::min(pilot.hold, kMostCargo);
    if (!s.creditsByHand)
        s.credits = static_cast<int>(std::max(0.0, std::min(pilot.money, static_cast<double>(kMostCredits))));
    if (!s.fromByHand) {
        const bool usable = pilot.system >= 0 && static_cast<size_t>(pilot.system) < frame.index->systemNames.size() &&
                            (frame.known == nullptr || frame.known->System(pilot.system));
        s.fromSystem = usable ? pilot.system : -1;
    }
}

// The Credits field shows the pilot's own purse, and it is empty. The route finder is not to be
// asked then: to it, as to whoever types a 0 into the field, 0 means that money is no object.
bool NoCredits(const Frame& frame)
{
    return frame.pilot != nullptr && !g_state.creditsByHand && frame.pilot->money < 1.0;
}

// Why there is no round trip from where the pilot is docked, while there is something to carry out of it (`shutIn`).
// Of two reasons the one that will not pass.
std::string NoWayBack(const Frame& frame)
{
    const std::string& name = frame.index->baseNames[static_cast<size_t>(g_state.shutIn)];
    const std::string why = fl::WhyNoLanding(*frame.index, frame.pilot, g_state.shutIn, name);
    return why.empty() ? "The story has closed " + name + " for now: no round trip comes back to it." : why + " No round trip comes back to it.";
}

bool SkippingHostile(const Frame& frame)
{
    return frame.pilot != nullptr && g_state.skipHostile;
}

// --- the way, and who is on it ---------------------------------------------------------------------

int SystemIndex(const Frame& frame, int base)
{
    return frame.index->universe.bases[static_cast<size_t>(base)].system;
}

uint64_t Key(int from, int to)
{
    return static_cast<uint64_t>(static_cast<uint32_t>(from)) << 16 | static_cast<uint32_t>(to);
}

// The travel rules the routes on screen were found under: with this frame's `known` and pilot.
fl::JumpFilter ShownRules(const Frame& frame)
{
    fl::JumpFilter filter = g_state.shownFilter;
    filter.known = frame.known;
    filter.closed = frame.pilot != nullptr ? &frame.pilot->closedJumps : nullptr;
    return filter;
}

// What the pilot has aboard already is a route that begins at no base, but where they are. Its profit is what it brings:
// what was paid for it is another matter, and often not known.
bool Aboard(const fl::Route& route)
{
    return route.out.good >= 0 && route.out.buyBase < 0;
}

// The system a load is carried from; -1 for one that is aboard while it is not known where that is.
int BeginsIn(const Frame& frame, const fl::Leg& leg)
{
    return leg.buyBase >= 0 ? SystemIndex(frame, leg.buyBase) : frame.pilot != nullptr ? frame.pilot->system : -1;
}

// The systems flown through from one to another, both included. Under those rules there is
// a way for every route of the list. One picked earlier may have lost its own since: then it is the
// best of the ways there are, and none if there is none.
const std::vector<int>& WayBetween(const Frame& frame, int from, int to)
{
    static const std::vector<int> none;
    State& s = g_state;
    if (from < 0 || to < 0)
        return none;
    const auto known = s.ways.find(Key(from, to));
    if (known != s.ways.end())
        return known->second;
    const fl::JumpFilter rules = ShownRules(frame);
    std::vector<int> way = fl::ShortestPath(frame.index->universe, from, to, rules);
    if (way.empty())
        way = fl::FindMapWay(frame.index->universe, from, to, rules.known, rules.closed).systems;
    return s.ways[Key(from, to)] = std::move(way);
}

const std::vector<int>& WayOf(const Frame& frame, const fl::Leg& leg)
{
    return WayBetween(frame, BeginsIn(frame, leg), SystemIndex(frame, leg.sellBase));
}

// Whether the list, or the picked route, is of another save game than the one read last, or of other prices than are asked now.
bool OutOfDate(const Frame& frame)
{
    const State& s = g_state;
    return s.builtFor != frame.index || s.knownVersion != frame.knownVersion || s.askedVersion != frame.askedVersion;
}

// "New York > Colorado > Kepler", or with commas.
std::string SystemNames(const fl::Index& index, const std::vector<int>& systems, const char* between)
{
    std::string text;
    for (const int system : systems)
        text += (text.empty() ? "" : between) + index.systemNames[static_cast<size_t>(system)];
    return text;
}

Interest InterestOf(const Frame& frame, const fl::Scanner& scanner)
{
    if (scanner.lawful)
        return Interest::Contraband;
    const fl::Faction& faction = frame.index->factions.factions[static_cast<size_t>(scanner.faction)];
    // Of what unlawful factions list, the 0s are water, oxygen and the like, on almost every list.
    if (faction.legality != fl::Legality::Unlawful || scanner.keenness < 1)
        return Interest::None;
    if (frame.pilot != nullptr && fl::AttitudeAt(frame.pilot->Standing(faction.nickname)) == fl::Attitude::Friendly)
        return Interest::WantedByFriends;
    return scanner.keenness >= 2 ? Interest::Wanted : Interest::Mild;
}

// Who looks for the good along a way. While it is not known who patrols where, those who might:
// everyone who flies there and wants it. That is more than do so, but whom nobody of those wants to
// know about is let pass for certain.
std::vector<fl::Scanner> Scanners(const Frame& frame, int good, const std::vector<int>& way)
{
    return fl::ScannersOnWay(*frame.index, good, way, g_state.scansKnown ? g_state.scanning : frame.index->systemFactions);
}

// Whether somebody who wants the good may fly on that way unseen, for part of it could not be read. Of a good that
// nobody anywhere wants to know about there is nothing to be asked.
bool MoreMayScan(const Frame& frame, int good, const std::vector<int>& way)
{
    if (!g_state.scansKnown || fl::PatrolsKnown(*frame.patrols, way))
        return false;
    const fl::Index& index = *frame.index;
    const std::vector<fl::Index::Scan>& all = index.goodScans[static_cast<size_t>(good)];
    return std::any_of(all.begin(), all.end(), [&](const fl::Index::Scan& scan) {
        fl::Scanner scanner;
        scanner.faction = scan.faction;
        scanner.lawful = index.factions.factions[static_cast<size_t>(scan.faction)].legality == fl::Legality::Lawful;
        scanner.keenness = scan.keenness;
        return InterestOf(frame, scanner) < Interest::Unknown;
    });
}

Interest LegInterest(const Frame& frame, const fl::Leg& leg)
{
    State& s = g_state;
    const uint64_t key = Key(BeginsIn(frame, leg), SystemIndex(frame, leg.sellBase)) | static_cast<uint64_t>(static_cast<uint32_t>(leg.good)) << 40;
    const auto known = s.interests.find(key);
    if (known != s.interests.end())
        return known->second;
    Interest worst = Interest::None;
    const std::vector<int>& way = WayOf(frame, leg);
    for (const fl::Scanner& scanner : Scanners(frame, leg.good, way))
        worst = std::min(worst, InterestOf(frame, scanner));
    if (!s.scansKnown && worst < Interest::Unknown)
        worst = Interest::Unknown;
    if (worst > Interest::Unknown && MoreMayScan(frame, leg.good, way))  // the worst come first
        worst = Interest::Unknown;
    s.interests[key] = worst;
    return worst;
}

// For the mark in the list: the worst either load of the trip has to fear.
Interest RouteInterest(const Frame& frame, const fl::Route& route)
{
    const Interest out = LegInterest(frame, route.out);
    return route.hasBack ? std::min(out, LegInterest(frame, route.back)) : out;
}

const char* InterestName(Interest interest)
{
    return interest == Interest::Contraband ? "contraband" : interest == Interest::Wanted ? "wanted" : interest == Interest::Unknown ? "not known" : "none";
}

// The mark itself, in the middle of the current cell: a red triangle for contraband, a smaller
// amber dot for what pirates are keen on, a question mark while neither can be ruled out, nothing
// for anything less. False if there is none.
bool InterestMark(const Frame& frame, Interest interest, ImVec2* centre)
{
    const ImVec2 cursor = ImGui::GetCursorScreenPos();
    *centre = ImVec2(cursor.x + ImGui::GetContentRegionAvail().x * 0.5f, cursor.y + ImGui::GetTextLineHeight() * 0.5f);
    const float r = 6.0f * frame.scale;
    ImDrawList* const canvas = ImGui::GetWindowDrawList();
    if (interest == Interest::Contraband)
        canvas->AddTriangleFilled(ImVec2(centre->x, centre->y - r), ImVec2(centre->x + r, centre->y + r * 0.8f), ImVec2(centre->x - r, centre->y + r * 0.8f),
                                  ImGui::GetColorU32(style::Bad));
    else if (interest == Interest::Wanted)
        canvas->AddCircleFilled(*centre, r * 0.6f, ImGui::GetColorU32(style::Warning));
    else if (interest == Interest::Unknown)
        canvas->AddText(ImVec2(centre->x - ImGui::CalcTextSize("?").x * 0.5f, cursor.y), ImGui::GetColorU32(style::Dim), "?");
    else
        return false;
    return true;
}

// --- a route in words --------------------------------------------------------------------------------

// "A", "A and B", "A, B and C"
std::string Listed(const std::vector<std::string>& names)
{
    std::string text;
    for (size_t i = 0; i < names.size(); ++i)
        text += (i == 0 ? "" : i + 1 == names.size() ? " and " : ", ") + names[i];
    return text;
}

// Everyone whose interest in the cargo is of one kind, and where: "Alpha Police and Alpha Navy
// scan for it in New York." where all of them fly in the same systems, and else with each one's
// systems behind its name.
void InterestPhrase(const Frame& frame, const std::vector<fl::Scanner>& scanners, const std::vector<int>& way, Interest kind, std::vector<Phrase>* out)
{
    const fl::Index& index = *frame.index;
    struct Party {
        std::string name;
        std::vector<int> systems;
    };
    std::vector<Party> parties;
    for (const fl::Scanner& scanner : scanners) {
        if (InterestOf(frame, scanner) != kind)
            continue;
        const std::string name = fl::FactionInWords(index, scanner.faction);
        const auto same = std::find_if(parties.begin(), parties.end(), [&name](const Party& party) { return party.name == name; });
        if (same == parties.end()) {
            parties.push_back({name, scanner.systems});
            continue;
        }
        // The game has two factions called Liberty Navy: to a pilot they are one.
        std::vector<int> both;
        for (const int system : way)
            if (std::count(same->systems.begin(), same->systems.end(), system) + std::count(scanner.systems.begin(), scanner.systems.end(), system) > 0)
                both.push_back(system);
        same->systems = std::move(both);
    }
    if (parties.empty())
        return;

    bool together = true;
    for (const Party& party : parties)
        together = together && party.systems == parties[0].systems;
    std::vector<std::string> names;
    for (const Party& party : parties) {
        std::string name = kind == Interest::Contraband || kind == Interest::Wanted || party.name == fl::kUnknownFaction || party.name.compare(0, 4, "The ") == 0 ? party.name : "the " + party.name;
        if (!together)
            name += " (" + SystemNames(index, party.systems, ", ") + ")";
        names.push_back(std::move(name));
    }
    const std::string where = together ? " in " + SystemNames(index, parties[0].systems, ", ") : std::string();
    switch (kind) {
    case Interest::Contraband: out->push_back({"Contraband: " + Listed(names) + " scan for it" + where + ".", style::Bad, false}); break;
    case Interest::Wanted: out->push_back({"Robbers want it for themselves: " + Listed(names) + where + ".", style::Warning, false}); break;
    case Interest::Mild: out->push_back({"Scanned for by " + Listed(names) + where + ".", style::Dim, false}); break;
    default: out->push_back({"Scanned for by " + Listed(names) + where + ", but they are friendly to you.", style::Dim, false}); break;
    }
}

void OwnerPhrase(const Frame& frame, int base, std::vector<Phrase>* out)
{
    const std::string owner = OwnerLine(frame, base);
    if (owner.empty())
        return;
    fl::Attitude attitude;
    double standing = 0.0;
    const bool known = BaseAttitude(frame, base, &attitude, &standing);
    out->push_back({owner, known && attitude != fl::Attitude::Neutral ? AttitudeColour(attitude) : style::Dim, true});
}

// What each jump of the trip brings, for the table can be too narrow for that column. Nothing for a single jump.
std::string PerJump(double profit, int jumps)
{
    return jumps > 1 ? " (" + fl::FormatNumber(profit / jumps) + " a jump)" : std::string();
}

// Why no more is loaded, where the hold would take more; empty where it would not.
std::string WhyNoMore(const fl::Index& index, const fl::Leg& leg, const Means& means, bool back)
{
    const double volume = index.goodVolumes[static_cast<size_t>(leg.good)];
    const double takes = volume > 0.0 ? std::floor(means.hold / volume + 1e-9) : 0.0;  // as fl::FindRoutes counts them
    if (means.credits <= 0.0 || leg.units >= takes)
        return std::string();
    const std::string money = fl::FormatNumber(means.credits) + (means.credits == 1.0 ? " credit buys" : " credits buy");
    return (back ? "What you have by then buys" : money) + " no more: the hold takes " + fl::FormatNumber(takes) + ".";
}

// "146 each", and " (usually 150)" where the price has moved.
std::string Each(const Frame& frame, int base, int good, double price)
{
    const std::string usually = Usually(frame, base, good);
    return fl::FormatNumber(price) + " each" + (usually.empty() ? "" : " (" + usually + ")");
}

// "Profit 1,200". A route that was picked can stop paying when prices move.
std::string Gain(double profit, bool goesOn)
{
    if (profit > 0.0)
        return (goesOn ? "profit " : "Profit ") + fl::FormatNumber(profit);
    if (profit < 0.0)
        return (goesOn ? "a loss of " : "It no longer pays: a loss of ") + fl::FormatNumber(-profit);
    return goesOn ? "no profit" : "It no longer pays: no profit";
}

// Of a way that is told: that it leads where the pilot cannot go, or would not, and who is after the load on it.
void OnTheWay(const Frame& frame, int good, const std::vector<int>& way, std::vector<Phrase>* out)
{
    const fl::Index& index = *frame.index;
    if (!way.empty()) {
        const fl::JumpFilter rules = ShownRules(frame);
        if (fl::WayToDraw(index.universe, way, way.front(), way.back(), rules.known, rules.closed, rules.gatesOnly).throughClosed)
            out->push_back({"It leads through a connection that is closed to you.", style::Warning, false});
        else if (rules.gatesOnly && fl::ShortestPath(index.universe, way.front(), way.back(), rules).empty())
            out->push_back({"There is no way by jump gates alone.", style::Warning, false});
    }

    const std::vector<fl::Scanner> scanners = Scanners(frame, good, way);
    if (!g_state.scansKnown) {
        const auto matters = [&](const fl::Scanner& scanner) { return InterestOf(frame, scanner) != Interest::None; };
        if (std::any_of(scanners.begin(), scanners.end(), matters))
            out->push_back({frame.patrols == nullptr ? "Who scans for it on the way is still being read."
                                                     : "Who scans for it on the way is not known: where the patrols fly could not be read.",
                            style::Dim, false});
        return;
    }
    for (const Interest kind : {Interest::Contraband, Interest::Wanted, Interest::Mild, Interest::WantedByFriends})
        InterestPhrase(frame, scanners, way, kind, out);
    if (MoreMayScan(frame, good, way))
        out->push_back({"Who else scans for it on part of the way is not known: where the patrols fly there could not be read.", style::Dim, false});
}

// One load: what to buy where, where to sell it, what that brings, the way, and who is after it.
// `alone`: there is no other leg to it.
void LegPhrases(const Frame& frame, const char* lead, const fl::Leg& leg, bool alone, const Means& means, bool isBack, std::vector<Phrase>* out)
{
    const fl::Index& index = *frame.index;
    out->push_back({std::string(lead) + "Buy " + fl::FormatNumber(leg.units) + " x " + index.goodNames[static_cast<size_t>(leg.good)] + " at " +
                        BaseAndSystem(index, leg.buyBase) + " for " + Each(frame, leg.buyBase, leg.good, leg.buyPrice) + ", " +
                        fl::FormatNumber(leg.buyPrice * leg.units) + " in all.",
                    style::Text, false});
    if (const std::string why = WhyNoMore(index, leg, means, isBack); !why.empty())
        out->push_back({why, style::Dim, true});
    OwnerPhrase(frame, leg.buyBase, out);
    out->push_back({"Sell at " + BaseAndSystem(index, leg.sellBase) + " for " + Each(frame, leg.sellBase, leg.good, leg.sellPrice) + ", " +
                        fl::FormatNumber(leg.sellPrice * leg.units) + " in all.",
                    style::Text, false});
    OwnerPhrase(frame, leg.sellBase, out);
    if (const std::string closed = ClosedLine(frame, leg.sellBase); !closed.empty())  // since it was picked: it would not be listed
        out->push_back({closed, style::Bad, false});

    const std::vector<int>& way = WayOf(frame, leg);
    std::string profit = Gain(leg.profit, false);
    if (way.empty())
        profit += frame.known != nullptr ? ". You know no way there." : ". There is no way there.";
    else if (leg.jumps > 0)
        profit += " over " + std::to_string(leg.jumps) + (leg.jumps == 1 ? " jump" : " jumps") + (alone ? PerJump(leg.profit, leg.jumps) : "") + ": " + SystemNames(index, way, " > ") + ".";
    else
        profit += " without leaving " + SystemOfBase(index, leg.buyBase) + ".";
    out->push_back({profit, style::Bright, false});
    OnTheWay(frame, leg.good, way, out);
}

// What was paid for a load that is aboard, as far as the log's ledger knows, and what is gained by selling it for so much.
std::string PaidFor(const Frame& frame, const fl::Leg& leg, double brings)
{
    if (frame.history == nullptr)
        return "What you paid for this load is still being read.";
    double paid = 0.0;
    if (!fl::PaidForLoad(frame.history->ledger, leg.good, leg.units, &paid))
        return "What you paid for this load is not known.";
    const double gain = brings - paid;
    return "You paid about " + fl::FormatNumber(paid) + " for this load: " +
           (gain > 0.0 ? "a profit of about " + fl::FormatNumber(gain) : gain < 0.0 ? "a loss of about " + fl::FormatNumber(-gain) : std::string("no profit")) + ".";
}

// A load that is aboard: where to sell it and what that brings, and the way there from where the pilot is.
void LoadPhrases(const Frame& frame, const fl::Leg& leg, std::vector<Phrase>* out)
{
    const fl::Index& index = *frame.index;
    const double brings = fl::Times(leg.sellPrice, leg.units);
    out->push_back({"Sell " + fl::FormatNumber(leg.units) + " x " + index.goodNames[static_cast<size_t>(leg.good)] + " at " + BaseAndSystem(index, leg.sellBase) + " for " +
                        Each(frame, leg.sellBase, leg.good, leg.sellPrice) + ", " + fl::FormatNumber(brings) + " in all.",
                    style::Bright, false});
    OwnerPhrase(frame, leg.sellBase, out);
    if (const std::string closed = ClosedLine(frame, leg.sellBase); !closed.empty())
        out->push_back({closed, style::Bad, false});
    out->push_back({PaidFor(frame, leg, brings), style::Text, false});

    const std::vector<int>& way = WayOf(frame, leg);
    std::string there;
    if (BeginsIn(frame, leg) < 0)
        there = "Where you are is not known, and so the way there is not either.";
    else if (way.empty())
        there = frame.known != nullptr ? "You know no way there from where you are." : "There is no way there from where you are.";
    else if (frame.pilot->base == leg.sellBase)
        there = "You are docked there.";
    else if (leg.jumps > 0)
        there = std::to_string(leg.jumps) + (leg.jumps == 1 ? " jump" : " jumps") + " from where you are" + PerJump(brings, leg.jumps) + ": " + SystemNames(index, way, " > ") + ".";
    else
        there = "It is in the system you are in, " + SystemOfBase(index, leg.sellBase) + ".";
    out->push_back({there, style::Text, false});
    OnTheWay(frame, leg.good, way, out);
}

std::vector<Phrase> RoutePhrases(const Frame& frame, const fl::Route& route, bool roundTrip, const Means& means)
{
    std::vector<Phrase> phrases;
    if (Aboard(route)) {
        LoadPhrases(frame, route.out, &phrases);
        return phrases;
    }
    LegPhrases(frame, roundTrip ? "Out: " : "", route.out, !roundTrip, means, false, &phrases);
    if (route.hasBack) {
        const Means then = {means.hold, means.credits > 0.0 ? means.credits + route.out.profit : 0.0};
        LegPhrases(frame, "Back: ", route.back, false, then, true, &phrases);
    } else if (roundTrip) {
        phrases.push_back({"Back: nothing worth carrying.", style::Dim, false});
    }
    if (roundTrip)
        phrases.push_back({"Together: " + Gain(route.profit, true) + " over " + std::to_string(route.jumps) + " jumps" + PerJump(route.profit, route.jumps) + ".", style::Bright, false});
    return phrases;
}

// Draws the phrases where the cursor is, each wrapped to `width`, or only says how tall they are.
float Phrases(const std::vector<Phrase>& phrases, float width, bool draw)
{
    const float gap = ImGui::CalcTextSize(" ").x * 2.0f, spacing = ImGui::GetStyle().ItemSpacing.y;
    float height = 0.0f, lineEnd = 0.0f;  // lineEnd: how far the last line reaches; 0 if nothing may go on after it
    for (const Phrase& phrase : phrases) {
        const float plain = ImGui::CalcTextSize(phrase.text.c_str()).x;
        const bool goesOn = phrase.goesOn && lineEnd > 0.0f && lineEnd + gap + plain <= width;
        if (!goesOn)
            height += (height > 0.0f ? spacing : 0.0f) + ImGui::CalcTextSize(phrase.text.c_str(), nullptr, false, width).y;
        if (draw) {
            if (goesOn)
                ImGui::SameLine(0.0f, gap);
            ImGui::PushTextWrapPos(ImGui::GetCursorPosX() + (goesOn ? plain + 1.0f : width));
            ImGui::PushStyleColor(ImGuiCol_Text, phrase.colour);
            ImGui::TextUnformatted(phrase.text.c_str());
            ImGui::PopStyleColor();
            ImGui::PopTextWrapPos();
        }
        lineEnd = goesOn ? lineEnd + gap + plain : plain <= width ? plain : 0.0f;
    }
    return height;
}

bool SameLoad(const fl::Leg& a, const fl::Leg& b)
{
    return a.good == b.good && a.buyBase == b.buyBase && a.sellBase == b.sellBase;
}

bool SameRoute(const fl::Route& a, const fl::Route& b)
{
    return SameLoad(a.out, b.out) && a.hasBack == b.hasBack && (!a.hasBack || SameLoad(a.back, b.back));
}

// What the list was made with.
Means MeansNow()
{
    return {g_state.cargo, static_cast<double>(g_state.credits)};
}

void LogRow(const fl::Index& index, const fl::Route& route, const std::string& which);

// The whole of one route, for when the table's columns are too narrow to show it.
void RouteTooltip(const Frame& frame, const fl::Route& route)
{
    State& s = g_state;
    if (!SameRoute(s.pointedAt, route)) {
        s.pointedAt = route;
        s.pointedText = RoutePhrases(frame, route, s.shownRoundTrip, MeansNow());
        if (frame.diagnostics) {
            LogRow(*frame.index, route, "pointed at");
            for (const Phrase& phrase : s.pointedText)
                Log("ui: route tooltip says: %s", phrase.text.c_str());
        }
    }
    if (!ImGui::BeginTooltip())
        return;
    Phrases(s.pointedText, 520.0f * frame.scale, true);
    ImGui::EndTooltip();
}

// --- the picked route ----------------------------------------------------------------------------------

// The picked route is what the map draws from now on, whatever it drew before.
void PutOnMap(const Frame& frame)
{
    const fl::Leg& leg = g_state.pick.out;
    Shared& shared = *frame.shared;
    shared.routeOwner = kTabRoutes;
    shared.routeNote.clear();
    shared.routeJumps.clear();
    shared.routeGood = leg.good;
    shared.routeFrom = leg.buyBase;
    shared.routeFromHere = leg.buyBase < 0 ? BeginsIn(frame, leg) : -1;
    shared.routeTo = leg.sellBase;
    shared.routeWay = WayOf(frame, leg);
    shared.routeByGates = g_state.shownFilter.gatesOnly;
}

void DropPick(const Frame& frame)
{
    State& s = g_state;
    if (s.picked && frame.diagnostics)
        Log("ui: route dropped");
    s.picked = false;
    s.pickText.clear();
    s.settle = 3;  // the strip under the list is gone
    if (frame.shared->routeOwner == kTabRoutes)  // else the map draws a run from Black Market, which is still there
        TakeOffTheMap(frame.shared);
}

// The words of the strip. While the list is of the other kind they begin with which trip they tell.
void SpellOutPick(const Frame& frame)
{
    State& s = g_state;
    s.pickText = RoutePhrases(frame, s.pick, s.pickRoundTrip, s.pickMeans);
    s.historyVersion = frame.history != nullptr ? frame.history->version : -1;
    if (s.pickRoundTrip != s.shownRoundTrip && !Aboard(s.pick))
        s.pickText.insert(s.pickText.begin(), {s.pickRoundTrip ? "As picked, there and back." : "As picked, one way.", style::Dim, false});
}

void Pick(const Frame& frame, const fl::Route& route, bool roundTrip)
{
    State& s = g_state;
    s.picked = true;
    s.pick = route;
    s.pickRoundTrip = roundTrip;
    SpellOutPick(frame);
    if (frame.shared->routeOwner == kTabRoutes)
        PutOnMap(frame);
}

void LogPickText()
{
    for (const Phrase& phrase : g_state.pickText)
        Log("ui: route says: %s", phrase.text.c_str());
}

// The list may have turned from single trips to round trips, or back. Where the new one has the very load that was
// picked, that row is lit, and the pick becomes the trip it tells. A smaller load is not that one: it is what the
// purse has left once the cargo is paid for.
void FollowTheList()
{
    State& s = g_state;
    if (s.pickRoundTrip == s.shownRoundTrip || Aboard(s.pick))
        return;
    const auto same = std::find_if(s.routes.begin(), s.routes.end(), [&s](const fl::Route& route) { return SameLoad(route.out, s.pick.out) && route.out.units == s.pick.out.units; });
    if (same == s.routes.end())
        return;
    s.pick = *same;
    s.pickRoundTrip = s.shownRoundTrip;
    s.pickMeans = MeansNow();
    s.pickRow = static_cast<int>(same - s.routes.begin());
}

// Whether what is picked is still one to fly: a route as fl::StillTraded says, a load as long as there is any of it aboard.
bool StillOne(const Frame& frame)
{
    const fl::Route& pick = g_state.pick;
    if (!Aboard(pick))
        return fl::StillTraded(*frame.index, pick, frame.known, frame.pilot);
    return frame.pilot != nullptr && fl::UnitsAboard(*frame.index, *frame.pilot, pick.out.good) > 0 &&
           fl::StillBuys(*frame.index, pick.out.good, pick.out.sellBase, frame.known, frame.pilot);
}

fl::Route LoadTo(int good, int units, const fl::HoldBuyer& buyer)
{
    fl::Route load;
    load.out.good = good;
    load.out.sellBase = buyer.base;
    load.out.sellPrice = buyer.price;
    load.out.units = units;
    load.out.jumps = load.jumps = buyer.jumps;
    load.out.profit = load.profit = buyer.brings;
    load.profitPerJump = buyer.perJump;
    return load;
}

// The list has been made again, for a newer save or other settings. The picked route may not be in
// it: once its cargo is paid for the pilot can hardly pay for another, and they are on their way
// from where it starts. It is still the one they are flying, so it stays as it was picked. Only its
// way is looked for again, since connections may have closed or been found, and its prices are those the traders ask now.
// A load that is aboard is carried on from wherever the pilot has got to, and it is as large as it is now.
void KeepPick(const Frame& frame)
{
    State& s = g_state;
    const fl::Index& index = *frame.index;
    fl::Route route = s.pick;
    const auto jumps = [&](int from, int to) { return std::max(0, static_cast<int>(WayBetween(frame, from, to).size()) - 1); };
    const int begin = BeginsIn(frame, route.out), end = SystemIndex(frame, route.out.sellBase);
    if (Aboard(route)) {
        const int units = fl::UnitsAboard(index, *frame.pilot, route.out.good);
        route = LoadTo(route.out.good, units, fl::BuyerAt(index, frame.asked, route.out.good, units, route.out.sellBase, jumps(begin, end)));
    } else {
        fl::SetPrices(index, frame.asked, &route);
        fl::SetJumps(&route, jumps(begin, end), s.pickRoundTrip ? jumps(end, begin) : 0);
    }
    std::vector<Phrase> before;
    before.swap(s.pickText);
    Pick(frame, route, s.pickRoundTrip);
    if (!frame.diagnostics)
        return;
    Log("ui: route kept: %d x %s, %s to %s, profit %s", route.out.units, index.goodNames[static_cast<size_t>(route.out.good)].c_str(),
        Aboard(route) ? "aboard" : index.baseNames[static_cast<size_t>(route.out.buyBase)].c_str(), index.baseNames[static_cast<size_t>(route.out.sellBase)].c_str(),
        fl::FormatNumber(route.profit).c_str());
    const auto same = [](const Phrase& a, const Phrase& b) { return a.text == b.text; };
    if (!std::equal(before.begin(), before.end(), s.pickText.begin(), s.pickText.end(), same))
        LogPickText();
}

// Picked by hand, in a row of the list.
void PickRow(const Frame& frame, const fl::Route& route, int row)
{
    State& s = g_state;
    const fl::Index& index = *frame.index;
    s.pickMeans = MeansNow();
    Pick(frame, route, s.shownRoundTrip);
    PutOnMap(frame);  // also where the map had a run from Black Market
    s.pickRow = row;
    s.reveal = s.settle = 3;
    if (!frame.diagnostics)
        return;
    Log("ui: route picked: %s, %s to %s", index.goodNames[static_cast<size_t>(route.out.good)].c_str(),
        index.baseNames[static_cast<size_t>(route.out.buyBase)].c_str(), index.baseNames[static_cast<size_t>(route.out.sellBase)].c_str());
    LogPickText();
}

// The same for a load that is aboard, in the block above the list or in the list of its buyers.
void PickLoad(const Frame& frame, const fl::Route& load)
{
    State& s = g_state;
    const fl::Index& index = *frame.index;
    s.pickMeans = MeansNow();
    Pick(frame, load, false);
    PutOnMap(frame);
    s.pickRow = -1;
    s.reveal = s.settle = 3;
    if (!frame.diagnostics)
        return;
    Log("ui: load picked: %s, aboard to %s", index.goodNames[static_cast<size_t>(load.out.good)].c_str(), index.baseNames[static_cast<size_t>(load.out.sellBase)].c_str());
    LogPickText();
}

// For a test: where a press on which column's name sorts by it, and what a row has in its columns, those that
// are left out for want of room as well.
void LogHeaders()
{
    const ImGuiTable& table = *ImGui::GetCurrentTable();
    for (int i = 0; i < table.ColumnsCount; ++i)
        if (const ImGuiTableColumn& column = table.Columns[i]; column.IsVisibleX)
            Log("ui: routes: header '%s' centre at %.0f, %.0f", ImGui::TableGetColumnName(&table, i), (column.WorkMinX + column.WorkMaxX) * 0.5f,
                table.OuterRect.Min.y + ImGui::TableGetHeaderRowHeight() * 0.5f);
}

void LogRow(const fl::Index& index, const fl::Route& route, const std::string& which)
{
    const fl::Leg& leg = route.out;
    Log("ui: route listed %s | %s | %s | %s | %s | %s | %s | %s | %s | %s", which.c_str(), index.goodNames[static_cast<size_t>(leg.good)].c_str(),
        leg.buyBase < 0 ? "aboard" : index.baseNames[static_cast<size_t>(leg.buyBase)].c_str(), fl::FormatNumber(leg.buyPrice).c_str(), index.baseNames[static_cast<size_t>(leg.sellBase)].c_str(),
        fl::FormatNumber(leg.sellPrice).c_str(), fl::FormatNumber(leg.units).c_str(), fl::FormatNumber(route.jumps).c_str(), fl::FormatNumber(route.profit).c_str(),
        fl::FormatNumber(route.profitPerJump).c_str());
}

// --- finding the routes ---------------------------------------------------------------------------------

// For the log: what the table now starts with, so a reader (or a test) can tell its order.
void LogOrder(const Frame& frame)
{
    State& s = g_state;
    s.logPicture = true;
    s.settle = 3;
    if (frame.diagnostics)
        Log("ui: trade routes sorted by column %d %s; first row's profit %.0f", static_cast<int>(s.sortColumn),
            s.sortDescending ? "downwards" : "upwards", s.routes.empty() ? 0.0 : s.routes[0].profit);
}

// What is aboard of a good that is listed; null if there is none of it.
const fl::HoldSale* SaleOf(int good)
{
    for (const fl::HoldSale& sale : g_state.hold)
        if (sale.good == good)
            return &sale;
    return nullptr;
}

// Who takes that good, in the order of their table. Once none of it is aboard any more the routes are back.
void ListBuyers(const Frame& frame, int good)
{
    State& s = g_state;
    const fl::HoldSale* const sale = SaleOf(good);
    if ((sale != nullptr ? good : -1) != s.buyersOf)
        s.settle = 3;
    s.buyersOf = sale != nullptr ? good : -1;
    s.buyers = sale != nullptr ? sale->buyers : std::vector<fl::HoldBuyer>();
    if (s.buyerColumn != fl::BuyerColumn::Brings || !s.buyersDescending)
        fl::SortBuyers(*frame.index, &s.buyers, s.buyerColumn, s.buyersDescending);
}

// What is aboard, and who takes it from where the pilot is. What the purse buys, the size of the hold and where routes are to start have
// nothing to do with that; the other settings have.
void LookIntoTheHold(const Frame& frame)
{
    State& s = g_state;
    fl::HoldQuery query;
    query.pilot = frame.pilot;
    query.known = frame.known;
    query.asked = frame.asked;
    query.maxJumps = s.maxJumps > 0 ? s.maxJumps : -1;
    query.gatesOnly = s.gatesOnly;
    query.avoidLocked = s.avoidLocked;
    query.skipHostile = SkippingHostile(frame);
    s.hold = fl::SellTheHold(*frame.index, query);
    ListBuyers(frame, s.buyersOf);
    if (!frame.diagnostics)
        return;
    for (const fl::HoldSale& sale : s.hold) {
        const std::string load = std::to_string(sale.units) + " x " + frame.index->goodNames[static_cast<size_t>(sale.good)];
        if (sale.buyers.empty())
            Log("ui: in the hold: %s: no buyer", load.c_str());
        else
            Log("ui: in the hold: %s: %u buyers, best %s, %s each, %d jumps, %s in all", load.c_str(), static_cast<unsigned>(sale.buyers.size()),
                frame.index->baseNames[static_cast<size_t>(sale.buyers[0].base)].c_str(), fl::FormatNumber(sale.buyers[0].price).c_str(), sale.buyers[0].jumps,
                fl::FormatNumber(sale.buyers[0].brings).c_str());
    }
}

void Recompute(const Frame& frame)
{
    State& s = g_state;
    if (s.builtFor != frame.index || s.knownVersion != frame.knownVersion) {
        if (frame.known != nullptr && s.fromSystem >= 0 && !frame.known->System(s.fromSystem)) {
            s.fromSystem = -1;  // the start system is not among those visited (another save game was loaded)
            s.fromByHand = false;
        }
        TakePilot(frame);
    }
    fl::RouteQuery query;
    query.known = frame.known;
    query.cargo = s.cargo;
    query.credits = s.credits;
    query.maxJumps = s.maxJumps > 0 ? s.maxJumps : -1;
    query.gatesOnly = s.gatesOnly;
    query.avoidLocked = s.avoidLocked;
    query.closed = frame.pilot != nullptr ? &frame.pilot->closedJumps : nullptr;
    query.pilot = frame.pilot;
    query.skipHostile = SkippingHostile(frame);
    query.roundTrip = s.roundTrip;
    query.fromSystem = s.fromSystem;
    query.asked = frame.asked;
    query.limit = 200000;  // all of them: the table only draws the rows on screen
    const auto started = std::chrono::steady_clock::now();
    s.noCredits = NoCredits(frame);
    s.measureAgain = true;
    s.routes = s.noCredits ? std::vector<fl::Route>() : fl::FindRoutes(*frame.index, query);
    // Whether money is what keeps the list short takes a second search to find out.
    s.outOfReach = 0;
    if (query.credits > 0.0 && s.routes.size() < kShortList) {
        query.credits = 0.0;
        s.outOfReach = std::max(fl::FindRoutes(*frame.index, query).size(), s.routes.size()) - s.routes.size();
    }
    // Between too few bases no setting brings a route up: then it is not to be looked for in the settings.
    s.littleKnown = s.outOfBounds = false;
    if (s.routes.empty() && frame.known != nullptr) {
        fl::RouteQuery any;
        any.known = frame.known;
        any.pilot = frame.pilot;
        any.asked = frame.asked;
        any.cargo = kMostCargo;
        any.limit = 1;
        s.littleKnown = fl::FindRoutes(*frame.index, any).empty();
        any.pilot = nullptr;
        s.outOfBounds = s.littleKnown && !fl::FindRoutes(*frame.index, any).empty();
    }
    // Nor does anything come back to a station the story has closed, or no ship can land at, though the pilot is
    // docked there with something to carry out of it.
    s.shutIn = -1;
    if (s.roundTrip && !s.noCredits && s.routes.empty() && s.outOfReach == 0 && frame.pilot != nullptr && frame.pilot->base >= 0 &&
        (frame.pilot->Closed(frame.pilot->base) || !fl::CanLand(*frame.index, frame.pilot, frame.pilot->base))) {
        query.credits = 0.0;
        query.roundTrip = false;
        const std::vector<fl::Route> out = fl::FindRoutes(*frame.index, query);
        if (std::any_of(out.begin(), out.end(), [&](const fl::Route& route) { return route.out.buyBase == frame.pilot->base; }))
            s.shutIn = frame.pilot->base;
    }
    if (s.sortColumn != fl::RouteColumn::Profit || !s.sortDescending)
        fl::SortRoutes(*frame.index, &s.routes, s.sortColumn, s.sortDescending);
    s.shownRoundTrip = s.roundTrip;
    s.shownFilter.gatesOnly = s.gatesOnly;
    s.shownFilter.avoidLocked = s.avoidLocked;
    s.builtFor = frame.index;
    s.knownVersion = frame.knownVersion;
    s.askedVersion = frame.askedVersion;
    s.stale = false;
    s.ways.clear();
    s.interests.clear();
    s.pointedAt = fl::Route();
    if (frame.diagnostics) {
        Log("ui: trade routes: %u %s (hold %d, credits %d, jumps %d, gates only %d, avoid locked %d, from %d, skip hostile %d), found in %.2f ms",
            static_cast<unsigned>(s.routes.size()), s.roundTrip ? "round trips" : "routes", s.cargo, s.credits, s.maxJumps,
            s.gatesOnly ? 1 : 0, s.avoidLocked ? 1 : 0, s.fromSystem, SkippingHostile(frame) ? 1 : 0,
            std::chrono::duration<double, std::milli>(std::chrono::steady_clock::now() - started).count());
        if (s.littleKnown)
            Log("ui: no route can be found between the bases that are known, whatever the settings");
        else if (s.noCredits)
            Log("ui: the pilot has no credits to buy cargo with, so no routes are listed");
        else if (s.shutIn >= 0)
            Log("ui: %s", NoWayBack(frame).c_str());
        else if (s.routes.empty() && s.fromSystem >= 0)
            Log("ui: nothing worth carrying starts in %s", frame.index->systemNames[static_cast<size_t>(s.fromSystem)].c_str());
        if (s.outOfReach > 0)
            Log("ui: routes out of reach with these credits: %u", static_cast<unsigned>(s.outOfReach));
    }
    LogOrder(frame);
    LookIntoTheHold(frame);

    if (s.picked) {
        if (StillOne(frame)) {
            FollowTheList();
            KeepPick(frame);
        } else {
            DropPick(frame);
        }
    }
}

// Who patrols where is read after everything else. Until then the Scan column has question marks;
// once it is there, what was worked out without it is worked out again.
void TakePatrols(const Frame& frame)
{
    State& s = g_state;
    if (s.patrols == frame.patrols)
        return;
    s.patrols = frame.patrols;
    s.scansKnown = frame.patrols != nullptr && fl::PatrolsKnown(*frame.patrols);
    s.scanning = s.scansKnown ? fl::PatrolsThatScan(*frame.patrols) : std::vector<std::vector<int>>();
    s.interests.clear();
    s.pointedAt = fl::Route();
    s.settle = 3;
    if (s.picked)
        SpellOutPick(frame);
    if (frame.diagnostics)
        Log("ui: the Scan column of the routes counts %s", s.scansKnown ? "those who patrol on the way" : "nobody: where the patrols fly could not be read");
}

// What was paid for the load that is picked is in the history, which comes later than the save it is about.
void TakeHistory(const Frame& frame)
{
    State& s = g_state;
    if (!s.picked || !Aboard(s.pick) || s.historyVersion == (frame.history != nullptr ? frame.history->version : -1))
        return;
    SpellOutPick(frame);
    s.settle = 3;
}

// --- controls -----------------------------------------------------------------------------------------------

// `atZero`: what the box says in place of a 0 while nobody types into it.
bool NumberBox(const char* label, int* value, int step, int fastStep, int low, int high, float width, const char* atZero = nullptr)
{
    int edited = *value;
    ImGui::SetNextItemWidth(width);
    const ImVec2 corner = ImGui::GetCursorScreenPos();
    const bool changed = ImGui::InputInt(label, &edited, step, fastStep, atZero != nullptr ? ImGuiInputTextFlags_DisplayEmptyRefVal | ImGuiInputTextFlags_ParseEmptyRefVal : 0);
    if (atZero != nullptr && *value == 0 && !ImGui::IsItemActive())
        ImGui::RenderText(ImVec2(corner.x + ImGui::GetStyle().FramePadding.x, corner.y + ImGui::GetStyle().FramePadding.y), atZero);
    if (!changed)
        return false;
    if (edited < low) edited = low;
    if (edited > high) edited = high;
    if (edited == *value)
        return false;
    *value = edited;
    return true;
}

// Goes on on the line of the last control if the next one, this wide, still fits there.
void NextControl(const Frame& frame, float width)
{
    ImGui::SameLine(0.0f, 18.0f * frame.scale);
    if (ImGui::GetContentRegionAvail().x < width)
        ImGui::NewLine();
}

float FieldWidth(const char* label, float width)
{
    return width + ImGui::GetStyle().ItemInnerSpacing.x + ImGui::CalcTextSize(label).x;
}

float TickBoxWidth(const char* label)
{
    return FieldWidth(label, ImGui::GetFrameHeight());
}

float ButtonWidth(const char* label)
{
    return ImGui::CalcTextSize(label, nullptr, true).x + ImGui::GetStyle().FramePadding.x * 2.0f;
}

// A number box has its two step buttons and its label to the right of where it is typed into.
void LogTypingSpot(const char* what)
{
    const ImVec2 a = ImGui::GetItemRectMin(), b = ImGui::GetItemRectMax();
    Log("%s centre at %.0f, %.0f", what, a.x + (b.y - a.y), (a.y + b.y) * 0.5f);
}

// The rows of settings above the table. True if something was changed.
bool Controls(const Frame& frame)
{
    State& s = g_state;
    const float u = frame.scale;
    const bool log = frame.diagnostics && frame.tabFrames == 3;
    bool changed = false;

    if (NumberBox("Hold", &s.cargo, 10, 100, 0, kMostCargo, 116.0f * u))
        changed = s.cargoByHand = true;
    ImGui::SetItemTooltip("How many cargo units the ship carries.");
    NextControl(frame, FieldWidth("Credits", 156.0f * u));
    const ImVector<ImWchar>& typed = ImGui::GetIO().InputQueueCharacters;  // the box takes them out
    const bool zero = typed.contains('0');
    if (NumberBox("Credits", &s.credits, 1000, 10000, 0, kMostCredits, 156.0f * u))
        changed = s.creditsByHand = true;
    else if (zero && ImGui::IsItemActive() && NoCredits(frame))
        changed = s.creditsByHand = true;  // no other number than the empty purse's, but this 0 means that money is no object
    ImGui::SetItemTooltip("%s", s.noCredits ? "Money to buy the cargo with. You have none: set an amount to plan with."
                                            : "Money to buy the cargo with. 0 means no limit.");
    if (log)
        LogTypingSpot("ui: 'Credits' box");
    NextControl(frame, FieldWidth("Start in", 170.0f * u));
    if (SystemCombo("Start in", *frame.index, &s.fromSystem, "Anywhere", 170.0f * u, frame.known))
        changed = s.fromByHand = true;
    if (frame.pilot != nullptr) {
        NextControl(frame, ButtonWidth("My ship"));
        ImGui::BeginDisabled(!s.cargoByHand && !s.creditsByHand && !s.fromByHand);
        if (ImGui::Button("My ship")) {
            s.cargoByHand = s.creditsByHand = s.fromByHand = false;
            TakePilot(frame);
            changed = true;
        }
        ImGui::EndDisabled();
        ImGui::SetItemTooltip("Hold, credits and start follow your ship until you change them.\nThis puts all three back.");
        if (log)
            LogCentre("ui: 'My ship' button");
    }

    changed |= NumberBox("Max jumps", &s.maxJumps, 1, 5, 0, 60, 104.0f * u, "any");
    ImGui::SetItemTooltip("Longest trip one way, in jumps between systems. With 0 it is any length.");
    if (log)
        LogTypingSpot("ui: 'Max jumps' box");
    NextControl(frame, TickBoxWidth("Jump gates only"));
    changed |= ImGui::Checkbox("Jump gates only", &s.gatesOnly);
    ImGui::SetItemTooltip("Do not travel through jump holes.");
    NextControl(frame, TickBoxWidth("Avoid locked gates"));
    if (ImGui::Checkbox("Avoid locked gates", &s.avoidLocked))
        changed = s.avoidLockedByHand = true;
    ImGui::SetItemTooltip(frame.pilot != nullptr ? "Leave out the jump gates and jump holes that are closed to you."
                                                 : "Leave out the connections that are closed when a new game starts.");
    if (log)
        LogCentre("ui: 'Avoid locked gates' box");
    if (frame.pilot != nullptr) {
        NextControl(frame, TickBoxWidth("Skip hostile bases"));
        changed |= ImGui::Checkbox("Skip hostile bases", &s.skipHostile);
        ImGui::SetItemTooltip("Neither buy nor sell where the base's owners are hostile to you.");
        if (log)
            LogCentre("ui: 'Skip hostile bases' box");
    }
    NextControl(frame, TickBoxWidth("Round trip"));
    changed |= ImGui::Checkbox("Round trip", &s.roundTrip);
    ImGui::SetItemTooltip("Out and back between two bases, with the best load each way.");
    if (log)
        LogCentre("ui: 'Round trip' box");
    return changed;
}

// Why there can be no route, whatever the settings: too few bases to go between.
std::string WhatIsMissing(const Frame& frame)
{
    const std::vector<char>& bases = frame.known->bases;
    const auto landed = bases.size() - static_cast<size_t>(std::count(bases.begin(), bases.end(), static_cast<char>(0)));
    std::string why = NothingYet(frame, "A route needs two bases you have landed on.");
    if (!why.empty() && frame.visited == nullptr)
        return why;  // which says already how to see everything
    if (why.empty() && g_state.outOfBounds)
        why = "What could be carried between the bases you have landed on is out of your reach for now: a station is closed, or does not sell to you.";
    else if (why.empty())
        why = landed == 1 ? "You have landed on one base so far, and a route needs two."
                          : "Between the " + fl::FormatNumber(static_cast<double>(landed)) + " bases you have landed on there is nothing worth carrying.";
    return why + " To see everything instead, set show = all in TradeView.ini.";
}

// The line between the settings and the table: how many routes there are or, if there are none, why.
void CountLine(const Frame& frame, bool logPlaces)
{
    State& s = g_state;
    const std::string money = fl::FormatNumber(s.credits) + (s.credits == 1 ? " credit" : " credits");
    if (!s.routes.empty()) {
        const bool one = s.routes.size() == 1;
        ImGui::Text("%s %s", fl::FormatNumber(static_cast<double>(s.routes.size())).c_str(),
                    s.shownRoundTrip ? (one ? "round trip" : "round trips") : one ? "route" : "routes");
        ImGui::SameLine();
        const std::string outOfReach = s.outOfReach > 0 ? fl::FormatNumber(static_cast<double>(s.outOfReach)) + " more " + (s.outOfReach == 1 ? "is" : "are") + " out of reach with " + money + "." : "";
        if (!s.note.text.empty()) {
            // In the place of what else stands there: on a line of its own it would move the rows from under the pointer when it goes.
            NoteText(s.note);
            if (outOfReach.empty())
                return;
            ImGui::SameLine();
            if (ImGui::GetContentRegionAvail().x < ImGui::CalcTextSize(outOfReach.c_str()).x) {
                ImGui::NewLine();
                return;
            }
        }
        if (!outOfReach.empty()) {
            ImGui::TextColored(style::Warning, "%s", outOfReach.c_str());
            if (logPlaces)
                LogCentre("ui: 'little money' line");
            return;
        }
        ImGui::TextDisabled(frame.asked != nullptr ? "(click a column to sort, a route to pick it; point at one for the details)"
                                                   : "(list prices; click a column to sort, a route to pick it; point at one for the details)");
        return;
    }
    if (s.littleKnown) {
        ImGui::PushTextWrapPos(0.0f);
        ImGui::TextColored(style::Warning, "%s", WhatIsMissing(frame).c_str());
        ImGui::PopTextWrapPos();
        return;
    }
    if (s.cargo <= 0) {
        ImGui::TextColored(style::Warning, "Set the hold size to see what it could carry.");
        return;
    }
    if (s.noCredits) {
        ImGui::TextColored(style::Warning, "You have no credits to buy cargo with. Set an amount in Credits to plan with.");
        if (logPlaces)
            LogCentre("ui: 'no credits' line");
        return;
    }
    // Text beside a button stands a little lower, so that the two line up.
    ImGui::AlignTextToFramePadding();
    const char* const skipping = SkippingHostile(frame) ? ", hostile bases left out" : "";
    if (s.fromSystem < 0) {
        if (s.outOfReach > 0)
            ImGui::TextColored(style::Warning, "%s will not buy anything worth carrying%s.", money.c_str(), skipping);
        else if (s.shutIn >= 0)
            ImGui::TextColored(style::Warning, "%s", NoWayBack(frame).c_str());
        else
            ImGui::TextColored(style::Warning, "Nothing worth carrying with these settings%s.", skipping);
        if (logPlaces && s.outOfReach > 0)
            LogCentre("ui: 'little money' line");
        return;
    }
    const char* const start = frame.index->systemNames[static_cast<size_t>(s.fromSystem)].c_str();
    if (s.outOfReach > 0)
        ImGui::TextColored(style::Warning, "%s will not buy anything worth carrying from %s%s.", money.c_str(), start, skipping);
    else if (s.shutIn >= 0)
        ImGui::TextColored(style::Warning, "%s", NoWayBack(frame).c_str());
    else
        ImGui::TextColored(style::Warning, "Nothing worth carrying starts in %s%s.", start, skipping);
    ImGui::SameLine();
    if (ImGui::Button("Look anywhere")) {
        s.fromSystem = -1;
        s.fromByHand = s.stale = true;  // the list is made again on the next frame
    }
    ImGui::SetItemTooltip("Let routes start in any system.");
    if (logPlaces)
        LogCentre("ui: 'Look anywhere' button");
}

// A name in its cell. One that the cell is too narrow for ends in dots; the words about the route have it whole.
void DrawCut(const char* name, ImVec2 at, float room)
{
    const ImVec2 size = ImGui::CalcTextSize(name);
    ImGui::RenderTextEllipsis(ImGui::GetWindowDrawList(), at, ImVec2(at.x + room, at.y + size.y), at.x + room, at.x + room, name, nullptr, &size);
}

// For the tests: a name in the rows that its cell is too narrow for, however it is drawn. Asked right before that.
void TellIfTooLong(const char* column, const char* name)
{
    const ImVec2 at = ImGui::GetCursorScreenPos();
    const float room = ImGui::GetContentRegionAvail().x, end = at.y + ImGui::GetTextLineHeight();
    const ImRect& seen = ImGui::GetCurrentTable()->InnerClipRect;
    if (ImGui::CalcTextSize(name).x > room && at.y >= seen.Min.y && end <= seen.Max.y)
        Log("ui: routes: too long for '%s': up to %.0f, from %.0f to %.0f: %s", column, at.x + room, at.y, end, name);
}

void CellName(const char* name)
{
    const ImVec2 at = ImGui::GetCursorScreenPos();
    const float room = ImGui::GetContentRegionAvail().x;
    if (ImGui::CalcTextSize(name).x <= room) {
        ImGui::TextUnformatted(name);
        return;
    }
    ImGui::Dummy(ImVec2(room, ImGui::GetTextLineHeight()));
    DrawCut(name, at, room);
}

// The name of a good in its row, which is a target for the pointer as wide as the row: it lights
// the row up, stays lit for the picked route, and brings the details. True when it is clicked.
bool RouteRow(const char* label, bool picked)
{
    const ImGuiStyle& measures = ImGui::GetStyle();  // see RowNameLink
    ImGui::PushStyleVar(ImGuiStyleVar_ItemSpacing, ImVec2(measures.ItemSpacing.x, measures.CellPadding.y * 2.0f));
    if (picked)
        ImGui::PushStyleColor(ImGuiCol_Text, style::Accent);
    const ImVec2 at = ImGui::GetCursorScreenPos();
    const float room = ImGui::GetContentRegionAvail().x;
    const bool cut = ImGui::CalcTextSize(label).x > room;
    const bool clicked = ImGui::Selectable(cut ? "##route" : label, picked, ImGuiSelectableFlags_SpanAllColumns | ImGuiSelectableFlags_AllowOverlap);
    if (cut)
        DrawCut(label, at, room);
    if (picked)
        ImGui::PopStyleColor();
    ImGui::PopStyleVar();
    return clicked;
}

// One end of a route, in the colour of what its owners think of the pilot.
void BaseCell(const Frame& frame, int base, bool nameAlone, const char* logAs, const char* tooLongFor)
{
    const std::string name = BaseAndSystem(*frame.index, base);
    fl::Attitude attitude;
    double standing = 0.0;
    const bool known = BaseAttitude(frame, base, &attitude, &standing);
    ImGui::PushStyleColor(ImGuiCol_Text, known ? AttitudeColour(attitude) : ImGui::GetStyleColorVec4(ImGuiCol_Text));
    const char* const shown = nameAlone ? frame.index->baseNames[static_cast<size_t>(base)].c_str() : name.c_str();
    if (tooLongFor != nullptr)
        TellIfTooLong(tooLongFor, shown);
    CellName(shown);
    ImGui::PopStyleColor();
    if (logAs == nullptr)
        return;
    const ImVec2 a = ImGui::GetItemRectMin(), b = ImGui::GetItemRectMax();
    Log("ui: first route %s '%s', %s, centre at %.0f, %.0f, %.0f x %.0f", logAs, name.c_str(), known ? AttitudeWord(attitude) : "no owner known",
        (a.x + b.x) * 0.5f, (a.y + b.y) * 0.5f, b.x - a.x, b.y - a.y);
}

// --- how wide the table's columns are ------------------------------------------------------------------------

enum class Holds { Good, Mark, Buy, BuyPrice, Sell, SellPrice, Units, Jumps, Load, Profit, PerJump };

// A column of the table, in the order they stand in it.
struct Column {
    Holds holds;
    const char* name;
    ImGuiTableColumnFlags flags;
    float usual;  // see TableColumn, but in units rather than pixels
    int goes;
    fl::RouteColumn sorts;
};

constexpr ImGuiTableColumnFlags kName = ImGuiTableColumnFlags_WidthStretch, kFixed = ImGuiTableColumnFlags_WidthFixed, kUnsorted = ImGuiTableColumnFlags_NoSort,
                                kNumber = ImGuiTableColumnFlags_WidthFixed | ImGuiTableColumnFlags_PreferSortDescending;

// What goes where there is no room for the names is in the words about the route, at the pointer and under
// the table: the prices first, for the profit has them in it.
constexpr Column kColumns[] = {
    {Holds::Good, "Commodity", kName, 2.2f, 0, fl::RouteColumn::Commodity},
    {Holds::Mark, "Scan", kFixed | kUnsorted | ImGuiTableColumnFlags_NoResize, 36.0f, 0, fl::RouteColumn::Commodity},
    {Holds::Buy, "Buy at", kName, 2.2f, 0, fl::RouteColumn::BuyBase},
    {Holds::BuyPrice, "Price", kNumber, 62.0f, 1, fl::RouteColumn::BuyPrice},
    {Holds::Sell, "Sell at", kName, 2.2f, 0, fl::RouteColumn::SellBase},
    {Holds::SellPrice, "Price ", kNumber, 62.0f, 1, fl::RouteColumn::SellPrice},
    {Holds::Units, "Units", kNumber, 52.0f, 2, fl::RouteColumn::Units},
    {Holds::Jumps, "Jumps", kFixed, 52.0f, 3, fl::RouteColumn::Jumps},
    {Holds::Load, "Load back", kName | kUnsorted, 2.0f, 0, fl::RouteColumn::Commodity},  // only of round trips
    {Holds::Profit, "Profit", kNumber | ImGuiTableColumnFlags_DefaultSort, 84.0f, 0, fl::RouteColumn::Profit},
    {Holds::PerJump, "Per jump", kNumber, 76.0f, 4, fl::RouteColumn::ProfitPerJump},
};
constexpr int kGoesWithShortNames = 4;  // the bases' systems are left out before the profit per jump is

std::vector<const Column*> ColumnsOf(bool roundTrip)
{
    std::vector<const Column*> columns;
    for (const Column& column : kColumns)
        if (roundTrip || column.holds != Holds::Load)
            columns.push_back(&column);
    return columns;
}

// The load for the way back; `named`: only what it is.
std::string BackText(const fl::Index& index, const fl::Route& route, bool named)
{
    if (!route.hasBack)
        return "nothing";
    const std::string& good = index.goodNames[static_cast<size_t>(route.back.good)];
    return named ? good : std::to_string(route.back.units) + " x " + good + ", +" + fl::FormatNumber(route.back.profit);
}

// The widest thing in each column, over all the rows.
void MeasureColumns(const Frame& frame, const std::vector<const Column*>& columns)
{
    State& s = g_state;
    const fl::Index& index = *frame.index;
    const float icon = frame.iconSize > 0.0f ? frame.iconSize + std::floor(6.0f * frame.scale) : 0.0f;
    const auto wide = [](const std::string& text) { return ImGui::CalcTextSize(text.c_str()).x; };

    float good = 0.0f, buy = 0.0f, sell = 0.0f, buyShort = 0.0f, sellShort = 0.0f, load = 0.0f, loadShort = 0.0f;
    double buyPrice = 0.0, sellPrice = 0.0, units = 0.0, jumps = 0.0, profit = 0.0, perJump = 0.0;
    // Most routes are between the same few bases: each is measured once.
    std::vector<float> goods(index.goodNames.size(), -1.0f), bases(index.baseNames.size(), -1.0f), basesShort(index.baseNames.size(), 0.0f);
    const auto goodWidth = [&](int one) {
        float& width = goods[static_cast<size_t>(one)];
        return width < 0.0f ? width = wide(index.goodNames[static_cast<size_t>(one)]) : width;
    };
    const auto end = [&](int base, float* full, float* named) {
        const size_t at = static_cast<size_t>(base);
        if (bases[at] < 0.0f) {
            bases[at] = wide(BaseAndSystem(index, base));
            basesShort[at] = wide(index.baseNames[at]);
        }
        *full = std::max(*full, bases[at]);
        *named = std::max(*named, basesShort[at]);
    };
    for (const fl::Route& route : s.routes) {
        good = std::max(good, icon + goodWidth(route.out.good));
        end(route.out.buyBase, &buy, &buyShort);
        end(route.out.sellBase, &sell, &sellShort);
        if (s.shownRoundTrip) {
            load = std::max(load, (route.hasBack ? icon : 0.0f) + wide(BackText(index, route, false)));
            loadShort = std::max(loadShort, route.hasBack ? icon + goodWidth(route.back.good) : wide("nothing"));
        }
        buyPrice = std::max(buyPrice, route.out.buyPrice);
        sellPrice = std::max(sellPrice, route.out.sellPrice);
        units = std::max(units, static_cast<double>(route.out.units));
        jumps = std::max(jumps, static_cast<double>(route.jumps));
        profit = std::max(profit, route.profit);
        perJump = std::max(perJump, route.profitPerJump);
    }

    s.widest.clear();
    s.widestShort.clear();
    for (const Column* const column : columns) {
        float full = 0.0f, named = -1.0f;
        switch (column->holds) {
        case Holds::Good: full = good; break;
        case Holds::Mark: break;
        case Holds::Buy: full = buy; named = buyShort; break;
        case Holds::Sell: full = sell; named = sellShort; break;
        case Holds::Load: full = load; named = loadShort; break;
        case Holds::BuyPrice: full = FigureWidth(buyPrice); break;
        case Holds::SellPrice: full = FigureWidth(sellPrice); break;
        case Holds::Units: full = FigureWidth(units); break;
        case Holds::Jumps: full = FigureWidth(jumps); break;
        case Holds::Profit: full = FigureWidth(profit); break;
        case Holds::PerJump: full = FigureWidth(perJump); break;
        }
        s.widest.push_back(full);
        s.widestShort.push_back(named < 0.0f ? full : named);
    }
}

// Measures again where the rows, the letters or the pictures have changed.
void Measure(const Frame& frame, bool back)
{
    State& s = g_state;
    if (!s.measureAgain && s.measuredFont == ImGui::GetFontSize() && s.measuredIcon == frame.iconSize)
        return;
    s.measureAgain = false;
    s.measuredFont = ImGui::GetFontSize();
    s.measuredIcon = frame.iconSize;
    MeasureColumns(frame, ColumnsOf(back));
}

// How wide the table has to be for the names alone, and what else always stays.
float LeastWidth(const Frame& frame, bool back)
{
    const std::vector<const Column*> columns = ColumnsOf(back);
    std::vector<TableColumn> least;
    for (size_t i = 0; i < columns.size(); ++i)
        if (columns[i]->goes == 0)
            least.push_back({columns[i]->name, columns[i]->flags, columns[i]->usual * frame.scale, g_state.widestShort[i]});
    return WidthForAll(least, ImGuiTableFlags_Sortable);
}

// Between BeginTable and the rows: sets the columns up, and leaves out what there is no room for beside the
// names. In a window wide enough all are there and as wide as ever. Where some have to go, the bases stand there without
// their systems, if every column has room beside them then: no column goes that could be there. Else the prices, the units
// and the jumps go, and if that is not enough either, they stay for as long as they can beside the bases without their systems.
void SetUpColumns(const Frame& frame, bool back, bool log)
{
    State& s = g_state;
    const std::vector<const Column*> columns = ColumnsOf(back);
    const auto with = [&](const std::vector<float>& widest) {
        std::vector<TableColumn> all;
        for (size_t i = 0; i < columns.size(); ++i) {
            const Column& column = *columns[i];
            all.push_back({column.name, column.flags, (column.flags & kName) != 0 ? column.usual : column.usual * frame.scale, widest[i], column.goes, static_cast<ImGuiID>(column.sorts)});
        }
        return all;
    };
    std::vector<TableColumn> all = with(s.widest);
    ColumnFit fit = FitTable(all, kGoesWithShortNames - 1);
    const bool goes = std::count(fit.shown.begin(), fit.shown.end(), 0) > 0;
    s.shortNames = !fit.fits || (goes && FitTable(with(s.widestShort)).fits);
    if (s.shortNames) {
        all = with(s.widestShort);
        fit = FitTable(all, kGoesWithShortNames);
    }
    SetUpTable(all, fit, log ? s.shortNames ? "routes, bases without their systems" : "routes" : nullptr);
}

// What the marks in the Scan column are, with the pointer on its name.
constexpr char kMarks[] = "Red triangle: contraband on the way. Amber dot: robbers there want it for themselves. \"?\": not known.";

void HeaderTip(int which, const char* text)
{
    const ImGuiTable& table = *ImGui::GetCurrentTable();
    const ImGuiTableColumn& column = table.Columns[which];
    const float top = table.OuterRect.Min.y;
    if (ImGui::IsWindowHovered() && ImGui::IsMouseHoveringRect(ImVec2(column.MinX, top), ImVec2(column.MaxX, top + ImGui::TableGetHeaderRowHeight()), false))
        ImGui::SetTooltip("%s", text);
}

void Legend(bool back)
{
    const std::vector<const Column*> columns = ColumnsOf(back);
    for (size_t i = 0; i < columns.size(); ++i)
        if (columns[i]->holds == Holds::Mark)
            HeaderTip(static_cast<int>(i), kMarks);
}

// --- the strip under the table -------------------------------------------------------------------------------

enum class Does { Map, BuyBase, SellBase, Good, Clear };

struct StripButton {
    Does does;
    std::string label;
    const char* logAs;
    std::string tip;
    int tab;  // which it brings up; -1: none
};

std::vector<StripButton> StripButtons(const Frame& frame)
{
    const fl::Index& index = *frame.index;
    const fl::Leg& leg = g_state.pick.out;
    std::vector<StripButton> buttons = {{Does::Map, "Show on map###map", "ui: route button 'map'", LeadTip(frame, kTabMap, "See the way on the map."), kTabMap}};
    if (leg.buyBase >= 0)
        buttons.push_back({Does::BuyBase, index.baseNames[static_cast<size_t>(leg.buyBase)] + "###buy", "ui: route button 'buy base'", "See everything this base sells and buys.", kTabStations});
    buttons.push_back({Does::SellBase, index.baseNames[static_cast<size_t>(leg.sellBase)] + "###sell", "ui: route button 'sell base'", "See everything this base sells and buys.", kTabStations});
    buttons.push_back({Does::Good, index.goodNames[static_cast<size_t>(leg.good)] + "###good", "ui: route button 'commodity'", "See every base that sells or buys this.", kTabItems});
    buttons.push_back(
            {Does::Clear, "Clear###clear", "ui: route button 'clear'",
             std::string(frame.shared->routeOwner == kTabRoutes && !Locked(frame, kTabMap) ? "Let go of this route, and take it off the map." : "Let go of this route.") +
                 WaypointsGoToo(*frame.shared, kTabRoutes),
             -1});
    return buttons;
}

std::string StripTitle(const Frame& frame)
{
    const fl::Index& index = *frame.index;
    const fl::Leg& leg = g_state.pick.out;
    if (leg.buyBase < 0)
        return index.goodNames[static_cast<size_t>(leg.good)] + " in your hold: to " + index.baseNames[static_cast<size_t>(leg.sellBase)];
    return index.goodNames[static_cast<size_t>(leg.good)] + ": " + index.baseNames[static_cast<size_t>(leg.buyBase)] + " to " +
           index.baseNames[static_cast<size_t>(leg.sellBase)];
}

// How the strip is laid out in this much width; the drawing below follows it.
struct StripLayout {
    float buttonsWidth = 0.0f;
    bool buttonsBeside = false;  // the title's line has room for the buttons
    std::vector<char> newLine;   // one for each button: it begins a line, as there is no room behind the one before
    float height = 0.0f;         // of the whole strip, its frame included
};

StripLayout LayOutStrip(const std::string& title, const std::vector<StripButton>& buttons, float width)
{
    const ImGuiStyle& measures = ImGui::GetStyle();
    const float inside = width - measures.WindowPadding.x * 2.0f;
    StripLayout layout;
    for (const StripButton& button : buttons)
        layout.buttonsWidth += ButtonWidth(button.label.c_str()) + (layout.buttonsWidth > 0.0f ? measures.ItemSpacing.x : 0.0f);
    ImGui::PushFont(style::HeadingFont());
    const ImVec2 heading = ImGui::CalcTextSize(title.c_str());
    ImGui::PopFont();
    layout.buttonsBeside = heading.x + measures.ItemSpacing.x * 2.0f + layout.buttonsWidth <= inside;
    const float frameHeight = ImGui::GetFrameHeight();
    float x = 0.0f, lines = 1.0f;
    for (const StripButton& button : buttons) {
        const float wide = ButtonWidth(button.label.c_str());
        const bool next = x > 0.0f && x + measures.ItemSpacing.x + wide > inside;
        layout.newLine.push_back(next);
        lines += next ? 1.0f : 0.0f;
        x = next || x == 0.0f ? wide : x + measures.ItemSpacing.x + wide;
    }
    layout.height = measures.WindowPadding.y * 2.0f + measures.ItemSpacing.y +
                    (layout.buttonsBeside ? std::max(heading.y, frameHeight) : heading.y + (measures.ItemSpacing.y + frameHeight) * lines) +
                    Phrases(g_state.pickText, inside, false);
    return layout;
}

// The picked route, spelled out, with buttons that hand it to the other tabs.
void DrawStrip(const Frame& frame, const std::string& title, const std::vector<StripButton>& buttons, const StripLayout& layout, float height, bool logPlaces)
{
    const fl::Leg& leg = g_state.pick.out;
    Shared& shared = *frame.shared;
    bool clear = false;
    if (ImGui::BeginChild("picked route", ImVec2(0.0f, height), ImGuiChildFlags_Borders)) {
        const float inside = ImGui::GetContentRegionAvail().x;
        if (layout.buttonsBeside)
            ImGui::AlignTextToFramePadding();
        HeadingText(title.c_str());
        if (layout.buttonsBeside)
            ImGui::SameLine(ImGui::GetCursorPosX() + inside - layout.buttonsWidth);
        for (size_t i = 0; i < buttons.size(); ++i) {
            if (i > 0 && (layout.buttonsBeside || !layout.newLine[i]))
                ImGui::SameLine();
            if (ImGui::Button(buttons[i].label.c_str())) {
                if (buttons[i].tab >= 0)
                    shared.showTab = buttons[i].tab;
                switch (buttons[i].does) {
                case Does::Map:
                    if (!Locked(frame, kTabMap))
                        PutOnMap(frame);
                    break;
                case Does::BuyBase: shared.showBase = leg.buyBase; break;
                case Does::SellBase: shared.showBase = leg.sellBase; break;
                case Does::Good: shared.showGood = leg.good; break;
                case Does::Clear: clear = true; break;
                }
            }
            ImGui::SetItemTooltip("%s", buttons[i].tip.c_str());
            if (logPlaces)
                LogCentre(buttons[i].logAs);
        }
        Phrases(g_state.pickText, inside, true);
    }
    ImGui::EndChild();
    if (clear) {
        TakeWaypointsOut(frame.shared, kTabRoutes);
        DropPick(frame);
    }
}

// --- the rows of all three tables ----------------------------------------------------------------------------

// With the pointer on the row drawn last: all there is to say about it. The strip does so for the picked one.
void PointedAt(const Frame& frame, const fl::Route& route, bool picked)
{
    if (picked || !ImGui::IsItemHovered(ImGuiHoveredFlags_DelayShort))
        return;
    g_state.pointed = true;
    RouteTooltip(frame, route);
}

// The strip that opens for a route must not cover the very row it is about, which is the one drawn last.
void Reveal()
{
    if (g_state.reveal <= 0)
        return;
    const float below = ImGui::GetItemRectMax().y - ImGui::GetCurrentWindow()->InnerRect.Max.y;
    if (below > 0.0f)
        ImGui::SetScrollY(ImGui::GetScrollY() + below);
}

// For a test: where to press the row drawn last. That is on its picture: the middle of the row can be a column's edge, which is for dragging.
void LogRowSpot(const Frame& frame, const std::string& what, ImVec2 picture)
{
    const float x = picture.x + 0.5f * std::max(frame.iconSize, ImGui::GetTextLineHeight());
    const float y = (ImGui::GetItemRectMin().y + ImGui::GetItemRectMax().y) * 0.5f;
    // As LogCentre: the place that is named is in sight. Not all of the row: the one that has just moved up
    // from under the strip can lack the last of its height.
    if (InSight(y, y + 1.0f))
        Log("%s centre at %.0f, %.0f", what.c_str(), x, y);
}

float RowHeight(const Frame& frame)
{
    const float line = ImGui::GetTextLineHeight();
    return std::max(line, frame.iconSize) + ImGui::GetStyle().CellPadding.y * 2.0f;
}

// --- what is aboard --------------------------------------------------------------------------------------------

std::string LoadName(const fl::Index& index, const fl::HoldSale& sale)
{
    return fl::FormatNumber(sale.units) + " x " + index.goodNames[static_cast<size_t>(sale.good)];
}

// Why a load has no buyer, to go on with after its name.
std::string WhyNoBuyer(const Frame& frame, const fl::HoldSale& sale)
{
    if (frame.pilot->system < 0)
        return "where you are is not known, and so no way to a buyer is";
    for (int base = 0; static_cast<size_t>(base) < frame.index->universe.bases.size(); ++base)
        if (fl::StillBuys(*frame.index, sale.good, base, frame.known, frame.pilot))
            return "no buyer with these settings";
    return frame.known != nullptr ? "no base you know takes it" : "no base takes it";
}

std::string AllButton(const fl::HoldSale& sale)
{
    return "All " + std::to_string(sale.buyers.size());
}

float SmallButtonWidth(const std::string& label)
{
    return ImGui::CalcTextSize(label.c_str()).x + ImGui::GetStyle().FramePadding.x * 2.0f;
}

// Between the settings and the list, as long as something is aboard that can be sold: each good, and who gives the most for it.
void HoldTable(const Frame& frame, bool logPlaces)
{
    State& s = g_state;
    const fl::Index& index = *frame.index;
    if (s.hold.empty())
        return;
    const auto wide = [](const std::string& text) { return ImGui::CalcTextSize(text.c_str()).x; };
    float good = 0.0f, base = 0.0f, baseAlone = 0.0f, all = wide("only one");
    double price = 0.0, jumps = 0.0, brings = 0.0, perJump = 0.0;
    std::vector<std::string> none;  // why, for those that have no buyer
    for (const fl::HoldSale& sale : s.hold) {
        good = std::max(good, (frame.iconSize > 0.0f ? frame.iconSize + std::floor(6.0f * frame.scale) : 0.0f) + wide(LoadName(index, sale)));
        none.push_back(sale.buyers.empty() ? WhyNoBuyer(frame, sale) : std::string());
        if (sale.buyers.empty()) {
            none.back()[0] = static_cast<char>(none.back()[0] - 'a' + 'A');
            continue;
        }
        const fl::HoldBuyer& best = sale.buyers[0];
        base = std::max(base, wide(BaseAndSystem(index, best.base)));
        baseAlone = std::max(baseAlone, wide(index.baseNames[static_cast<size_t>(best.base)]));
        price = std::max(price, best.price);
        jumps = std::max(jumps, static_cast<double>(best.jumps));
        brings = std::max(brings, best.brings);
        perJump = std::max(perJump, best.perJump);
        all = std::max(all, SmallButtonWidth(AllButton(sale)));
    }
    const float u = frame.scale;
    std::vector<TableColumn> columns = {{"In your hold", kName, 2.2f, good},
                                        {"Scan", kFixed | ImGuiTableColumnFlags_NoResize, 36.0f * u, 0.0f},
                                        {"Sells best at", kName, 2.8f, base},
                                        {"Price", kFixed, 62.0f * u, FigureWidth(price), 1},
                                        {"Jumps", kFixed, 52.0f * u, FigureWidth(jumps), 2},
                                        {"Brings", kFixed, 84.0f * u, FigureWidth(brings)},
                                        {"Per jump", kFixed, 76.0f * u, FigureWidth(perJump), 3},
                                        {"Buyers", kFixed | ImGuiTableColumnFlags_NoResize, 60.0f * u, all}};
    const bool scrolls = s.hold.size() > kHoldRows;
    const float head = ImGui::GetTextLineHeight() + ImGui::GetStyle().CellPadding.y * 2.0f;
    if (!ImGui::BeginTable("hold", static_cast<int>(columns.size()), kTableFlags | (scrolls ? ImGuiTableFlags_ScrollY : ImGuiTableFlags_None),
                           ImVec2(0.0f, scrolls ? std::floor(head + (static_cast<float>(kHoldRows) + 0.5f) * RowHeight(frame)) : 0.0f)))
        return;
    ColumnFit fit = FitTable(columns, 3);
    const bool nameAlone = !fit.fits;
    if (nameAlone) {
        columns[2].content = baseAlone;
        fit = FitTable(columns, 3);
    }
    SetUpTable(columns, fit, logPlaces ? "hold" : nullptr);
    HeaderTip(0, "What you carry that can be sold, and who gives the most for all of it.\n"
                 "Jumps are counted from where the game last saved you. Of the settings above, Hold, Credits and Start in do not matter here.");
    HeaderTip(1, kMarks);

    PushTallRows(frame);
    for (size_t row = 0; row < s.hold.size(); ++row) {
        const fl::HoldSale& sale = s.hold[row];
        const std::string number = std::to_string(row + 1);
        ImGui::TableNextRow();
        ImGui::TableNextColumn();
        ImGui::PushID(sale.good);
        const ImVec2 spot = IconSpot(frame);
        if (sale.buyers.empty()) {
            CellName(LoadName(index, sale).c_str());
            DrawIcon(frame, sale.good, spot);
            ImGui::TableNextColumn();
            ImGui::TableNextColumn();
            ImGui::PushStyleColor(ImGuiCol_Text, style::Dim);
            CellName(none[row].c_str());
            if (ImGui::CalcTextSize(none[row].c_str()).x > ImGui::GetContentRegionAvail().x)
                ImGui::SetItemTooltip("%s", none[row].c_str());
            ImGui::PopStyleColor();
            ImGui::PopID();
            continue;
        }
        const fl::HoldBuyer& best = sale.buyers[0];
        const fl::Route load = LoadTo(sale.good, sale.units, best);
        const bool picked = s.picked && SameRoute(load, s.pick);
        ImGui::SetNextItemAllowOverlap();  // on the button in it the pointer is not on the row
        const bool clicked = RouteRow(LoadName(index, sale).c_str(), picked);
        if (logPlaces)
            LogRowSpot(frame, "ui: hold row " + number, spot);
        PointedAt(frame, load, picked);
        DrawIcon(frame, sale.good, spot);
        ImGui::TableNextColumn();
        ImVec2 markCentre;
        InterestMark(frame, LegInterest(frame, load.out), &markCentre);
        ImGui::TableNextColumn();
        BaseCell(frame, best.base, nameAlone, nullptr, nullptr);
        ImGui::TableNextColumn();
        NumberCell(best.price);
        ImGui::TableNextColumn();
        NumberCell(best.jumps);
        ImGui::TableNextColumn();
        NumberCell(best.brings);
        ImGui::TableNextColumn();
        NumberCell(best.perJump);
        ImGui::TableNextColumn();
        bool list = false;
        if (sale.buyers.size() == 1) {
            ImGui::TextDisabled("only one");
        } else {
            const bool shown = s.buyersOf == sale.good;
            if (shown)
                ImGui::PushStyleColor(ImGuiCol_Text, style::Accent);
            list = ImGui::SmallButton(AllButton(sale).c_str());
            if (shown)
                ImGui::PopStyleColor();
            ImGui::SetItemTooltip("%s", shown ? "Back to the routes." : "Every base that takes it, in place of the routes below.");
            if (logPlaces)
                LogCentre(("ui: hold 'All' button " + number).c_str());
        }
        ImGui::PopID();
        if (list) {
            ListBuyers(frame, s.buyersOf == sale.good ? -1 : sale.good);
            s.settle = 3;
        } else if (clicked) {
            PickLoad(frame, load);
        }
    }
    PopTallRows(frame);
    ImGui::EndTable();
}

// In the place of CountLine while the list is of buyers.
void BuyersLine(const Frame& frame, bool logPlaces)
{
    State& s = g_state;
    const fl::HoldSale& sale = *SaleOf(s.buyersOf);
    const std::string load = LoadName(*frame.index, sale);
    // Text beside a button stands a little lower, so that the two line up.
    ImGui::AlignTextToFramePadding();
    if (s.buyers.empty())
        ImGui::TextColored(style::Warning, "%s in your hold: %s.", load.c_str(), WhyNoBuyer(frame, sale).c_str());
    else
        ImGui::Text("%s the %s in your hold", (fl::FormatNumber(static_cast<double>(s.buyers.size())) + (s.buyers.size() == 1 ? " base takes" : " bases take")).c_str(), load.c_str());
    ImGui::SameLine();
    const bool leave = ImGui::Button("Back to the routes");
    if (logPlaces)
        LogCentre("ui: 'Back to the routes' button");
    ImGui::SameLine();
    if (!s.note.text.empty())
        NoteText(s.note);
    else if (s.buyers.empty())
        ImGui::NewLine();
    else
        ImGui::TextDisabled(frame.asked != nullptr ? "(jumps from where you are; click one to pick it)" : "(list prices; jumps from where you are; click one to pick it)");
    if (leave)
        ListBuyers(frame, -1);
}

void BuyersTable(const Frame& frame, float height, bool logPlaces)
{
    State& s = g_state;
    const fl::Index& index = *frame.index;
    if (s.buyersOf < 0 || !ImGui::BeginTable("buyers", 6, kTableFlags | ImGuiTableFlags_Sortable | ImGuiTableFlags_ScrollY, ImVec2(0.0f, height)))
        return;
    const auto id = [](fl::BuyerColumn column) { return static_cast<ImGuiID>(column); };
    float base = 0.0f, baseAlone = 0.0f;
    double price = 0.0, jumps = 0.0, brings = 0.0, perJump = 0.0;
    for (const fl::HoldBuyer& buyer : s.buyers) {
        base = std::max(base, ImGui::CalcTextSize(BaseAndSystem(index, buyer.base).c_str()).x);
        baseAlone = std::max(baseAlone, ImGui::CalcTextSize(index.baseNames[static_cast<size_t>(buyer.base)].c_str()).x);
        price = std::max(price, buyer.price);
        jumps = std::max(jumps, static_cast<double>(buyer.jumps));
        brings = std::max(brings, buyer.brings);
        perJump = std::max(perJump, buyer.perJump);
    }
    const float u = frame.scale;
    std::vector<TableColumn> columns = {{"Sell at", kName, 1.0f, base, 0, id(fl::BuyerColumn::Base)},
                                        {"Scan", kFixed | kUnsorted | ImGuiTableColumnFlags_NoResize, 36.0f * u, 0.0f},
                                        {"Price", kNumber, 84.0f * u, FigureWidth(price), 1, id(fl::BuyerColumn::Price)},
                                        {"Jumps", kFixed, 84.0f * u, FigureWidth(jumps), 2, id(fl::BuyerColumn::Jumps)},
                                        {"Brings", kNumber | ImGuiTableColumnFlags_DefaultSort, 104.0f * u, FigureWidth(brings), 0, id(fl::BuyerColumn::Brings)},
                                        {"Per jump", kNumber, 104.0f * u, FigureWidth(perJump), 3, id(fl::BuyerColumn::PerJump)}};
    ColumnFit fit = FitTable(columns, 3);
    const bool nameAlone = !fit.fits;
    if (nameAlone) {
        columns[0].content = baseAlone;
        fit = FitTable(columns, 3);
    }
    SetUpTable(columns, fit, logPlaces ? "buyers" : nullptr);
    HeaderTip(1, kMarks);
    if (logPlaces)
        LogHeaders();
    if (const ImGuiTableSortSpecs* const specs = ImGui::TableGetSortSpecs(); specs != nullptr && specs->SpecsCount > 0) {
        const fl::BuyerColumn column = static_cast<fl::BuyerColumn>(specs->Specs[0].ColumnUserID);
        const bool descending = specs->Specs[0].SortDirection == ImGuiSortDirection_Descending;
        if (column != s.buyerColumn || descending != s.buyersDescending) {
            s.buyerColumn = column;
            s.buyersDescending = descending;
            ListBuyers(frame, s.buyersOf);
            s.settle = 3;
        }
    }

    const int units = SaleOf(s.buyersOf)->units;
    for (size_t row = 0; row < s.buyers.size(); ++row) {
        const fl::HoldBuyer& buyer = s.buyers[row];
        const fl::Route load = LoadTo(s.buyersOf, units, buyer);
        const bool picked = s.picked && SameRoute(load, s.pick);
        ImGui::TableNextRow();
        ImGui::TableNextColumn();
        ImGui::PushID(buyer.base);
        const ImVec2 spot = ImGui::GetCursorScreenPos();
        const std::string name = nameAlone ? index.baseNames[static_cast<size_t>(buyer.base)] : BaseAndSystem(index, buyer.base);
        fl::Attitude attitude;
        double standing = 0.0;
        const bool known = BaseAttitude(frame, buyer.base, &attitude, &standing);
        ImGui::PushStyleColor(ImGuiCol_Text, known ? AttitudeColour(attitude) : ImGui::GetStyleColorVec4(ImGuiCol_Text));
        const bool clicked = RouteRow(name.c_str(), picked);
        ImGui::PopStyleColor();
        if (logPlaces && row < 6)
            LogRow(index, load, "buyer " + std::to_string(row + 1));
        if (logPlaces && row < 3)
            LogRowSpot(frame, "ui: buyer row " + std::to_string(row + 1), spot);
        if (picked)
            Reveal();
        PointedAt(frame, load, picked);
        ImGui::PopID();
        ImGui::TableNextColumn();
        ImVec2 markCentre;
        InterestMark(frame, LegInterest(frame, load.out), &markCentre);
        ImGui::TableNextColumn();
        NumberCell(buyer.price);
        ImGui::TableNextColumn();
        NumberCell(buyer.jumps);
        ImGui::TableNextColumn();
        NumberCell(buyer.brings);
        ImGui::TableNextColumn();
        NumberCell(buyer.perJump);
        if (clicked)
            PickLoad(frame, load);
    }
    ImGui::EndTable();
}

// `sideways`: how wide it is where it scrolls sideways; else 0.
void RoutesTable(const Frame& frame, float height, float sideways, bool logPlaces)
{
    State& s = g_state;
    const fl::Index& index = *frame.index;
    const bool back = s.shownRoundTrip;
    const int columns = static_cast<int>(ColumnsOf(back).size());
    // One table per layout: with the same name, the extra column would shift the remembered sort
    // order and widths onto the wrong columns.
    if (ImGui::BeginTable(back ? "roundtrips" : "routes", columns,
                          kTableFlags | ImGuiTableFlags_Sortable | ImGuiTableFlags_ScrollY | (sideways > 0.0f ? ImGuiTableFlags_ScrollX : ImGuiTableFlags_None),
                          ImVec2(0.0f, height), sideways)) {
        SetUpColumns(frame, back, logPlaces);
        Legend(back);
        if (logPlaces)
            LogHeaders();

        // Follow whatever the header says, every frame: the two tables keep separate sort orders, so
        // "changed since last frame" is not enough to know what the rows are sorted by.
        if (ImGuiTableSortSpecs* specs = ImGui::TableGetSortSpecs()) {
            if (specs->SpecsCount > 0) {
                const fl::RouteColumn column = static_cast<fl::RouteColumn>(specs->Specs[0].ColumnUserID);
                const bool descending = specs->Specs[0].SortDirection == ImGuiSortDirection_Descending;
                if (column != s.sortColumn || descending != s.sortDescending) {
                    s.sortColumn = column;
                    s.sortDescending = descending;
                    if (column == fl::RouteColumn::Profit && descending) {
                        Recompute(frame);  // the finder's own order, with its tie-breaks
                    } else {
                        fl::SortRoutes(index, &s.routes, column, descending);
                        LogOrder(frame);
                    }
                }
            }
            specs->SpecsDirty = false;
        }

        PushTallRows(frame);
        ImGuiListClipper clipper;
        clipper.Begin(static_cast<int>(s.routes.size()));
        if (s.picked && s.reveal > 0 && s.pickRow >= 0 && static_cast<size_t>(s.pickRow) < s.routes.size())
            clipper.IncludeItemByIndex(s.pickRow);  // drawn even when the strip has just covered it
        while (clipper.Step()) {
            for (int row = clipper.DisplayStart; row < clipper.DisplayEnd; ++row) {
                const fl::Route& route = s.routes[static_cast<size_t>(row)];
                const fl::Leg& leg = route.out;
                ImGui::TableNextRow();
                ImGui::TableNextColumn();
                ImGui::PushID(row);
                const ImVec2 spot = IconSpot(frame);
                const bool picked = s.picked && s.pickRoundTrip == back && SameRoute(route, s.pick);
                if (logPlaces)
                    TellIfTooLong("Commodity", index.goodNames[static_cast<size_t>(leg.good)].c_str());
                const bool clicked = RouteRow(index.goodNames[static_cast<size_t>(leg.good)].c_str(), picked);
                if (logPlaces && (row < 3 || picked)) {
                    if (row < 3)
                        LogRowSpot(frame, "ui: route row " + std::to_string(row + 1), spot);
                    if (picked)
                        LogRowSpot(frame, "ui: picked row", spot);
                }
                if (logPlaces && row < 6)
                    LogRow(index, route, std::to_string(row + 1));
                if (logPlaces && picked)
                    LogRow(index, route, "as picked");
                if (picked)
                    Reveal();
                PointedAt(frame, route, picked);
                ImGui::PopID();
                if (DrawIcon(frame, leg.good, spot) && row == 0 && s.logPicture) {
                    s.logPicture = false;
                    if (frame.diagnostics)
                        Log("ui: first route's picture (%s) centre at %.0f, %.0f", index.goods.goods[static_cast<size_t>(leg.good)].nickname.c_str(),
                            spot.x + frame.iconSize * 0.5f, spot.y + frame.iconSize * 0.5f);
                }
                if (clicked)
                    PickRow(frame, route, row);
                ImGui::TableNextColumn();
                ImVec2 markCentre;
                const Interest interest = RouteInterest(frame, route);
                const bool marked = InterestMark(frame, interest, &markCentre);
                if (logPlaces && row == 0) {
                    if (marked)
                        Log("ui: first route's scan mark (%s) centre at %.0f, %.0f", InterestName(interest), markCentre.x, markCentre.y);
                    else
                        Log("ui: first route's scan mark (none)");
                }
                ImGui::TableNextColumn();
                BaseCell(frame, leg.buyBase, s.shortNames, logPlaces && row == 0 ? "buys at" : nullptr, logPlaces ? "Buy at" : nullptr);
                ImGui::TableNextColumn();
                NumberCell(leg.buyPrice);
                ImGui::TableNextColumn();
                BaseCell(frame, leg.sellBase, s.shortNames, logPlaces && row == 0 ? "sells at" : nullptr, logPlaces ? "Sell at" : nullptr);
                ImGui::TableNextColumn();
                NumberCell(leg.sellPrice);
                ImGui::TableNextColumn();
                NumberCell(leg.units);
                ImGui::TableNextColumn();
                NumberCell(route.jumps);
                if (back) {
                    ImGui::TableNextColumn();
                    const std::string text = BackText(index, route, s.shortNames);
                    if (route.hasBack) {
                        DrawIcon(frame, route.back.good, IconSpot(frame));
                        if (logPlaces)
                            TellIfTooLong("Load back", text.c_str());
                        CellName(text.c_str());
                    } else {
                        ImGui::TextDisabled("%s", text.c_str());
                    }
                }
                ImGui::TableNextColumn();
                NumberCell(route.profit);
                ImGui::TableNextColumn();
                NumberCell(route.profitPerJump);
            }
        }
        PopTallRows(frame);
        ImGui::EndTable();
    }
}

}  // namespace

void LetGoOfPickedRoute(const Frame& frame)
{
    if (g_state.picked)
        DropPick(frame);
}

void ClearTheMap(const Frame& frame)
{
    LetGoOfPickedRoute(frame);
    TakeOffTheMap(frame.shared);
    if (frame.diagnostics)
        Log("ui: map: cleared");
}

void KeepPickedRouteCurrent(const Frame& frame)
{
    const State& s = g_state;
    if (s.picked && OutOfDate(frame))
        Recompute(frame);  // the tab itself, if it is the one on screen, then finds nothing left to do
}

bool RouteOnTheMap(const Frame& frame, PickNow* now)
{
    const State& s = g_state;
    if (!s.picked || frame.shared->routeOwner != kTabRoutes)
        return false;
    using Kind = data::KeptPick::Kind;
    now->kind = Aboard(s.pick) ? Kind::Hold : s.pickRoundTrip ? Kind::RoundTrip : Kind::Route;
    now->good = s.pick.out.good;
    now->from = s.pick.out.buyBase;
    now->to = s.pick.out.sellBase;
    now->gatesOnly = s.shownFilter.gatesOnly;
    if (Aboard(s.pick))
        return true;  // the rest is what it is when it is picked again
    now->units = s.pick.out.units;
    now->hold = s.pickMeans.hold;
    now->credits = s.pickMeans.credits;
    if (s.pickRoundTrip && s.pick.hasBack) {
        now->goodBack = s.pick.back.good;
        now->unitsBack = s.pick.back.units;
    }
    return true;
}

std::string PickRouteAgain(const Frame& frame, const PickNow& was)
{
    State& s = g_state;
    if (Locked(frame, kTabRoutes))
        return "its page is off";
    using Kind = data::KeptPick::Kind;
    fl::Route route;
    route.out.good = was.good;
    route.out.buyBase = was.from;
    route.out.sellBase = was.to;
    route.out.units = was.units;
    if (was.goodBack >= 0) {
        route.hasBack = true;
        route.back.good = was.goodBack;
        route.back.buyBase = was.to;
        route.back.sellBase = was.from;
        route.back.units = was.unitsBack;
    }
    s.pick = route;
    if (!StillOne(frame)) {
        s.pick = fl::Route();
        return was.kind == Kind::Hold ? "there is none of it aboard any more, or nobody this pilot can sell it to there" : "it is no route to fly for this pilot any more";
    }
    s.picked = true;
    s.pickRow = -1;
    s.pickRoundTrip = was.kind == Kind::RoundTrip;
    s.pickMeans = {was.hold, was.credits};
    // The settings it was found under, or it would turn into something else as soon as the list is made.
    s.gatesOnly = was.gatesOnly;
    if (was.kind != Kind::Hold)
        s.roundTrip = s.pickRoundTrip;
    frame.shared->routeOwner = kTabRoutes;
    Recompute(frame);
    return std::string();
}

void DrawTradeRoutes(const Frame& frame)
{
    State& s = g_state;
    TakePatrols(frame);
    if (OutOfDate(frame))
        Recompute(frame);  // before the settings are drawn: it puts the pilot's own into them
    TakeHistory(frame);
    if (const int asked = std::exchange(frame.shared->showHold, -1); asked >= 0 && SaleOf(asked) != nullptr)
        ListBuyers(frame, asked);
    // A page of its own: in a window dragged very small it is taller than its room, and scrolls.
    ImGui::BeginChild("page");
    const float sight = ImGui::GetContentRegionAvail().y;
    if (Controls(frame) || s.stale)
        Recompute(frame);

    if (FollowWaypointsNote(frame, kTabRoutes, &s.note))
        s.settle = 3;
    // Places are logged once nothing has moved for a moment: a strip that opens or a list that
    // grows takes a frame or two to settle.
    if (frame.tabFrames == 1)
        s.settle = 3;
    const bool logPlaces = s.settle > 0 && --s.settle == 0 && frame.diagnostics;
    s.pointed = false;
    HoldTable(frame, logPlaces);
    const bool routes = s.buyersOf < 0;
    if (routes)
        CountLine(frame, logPlaces);
    else
        BuyersLine(frame, logPlaces);
    if (routes && s.routes.empty() && !s.note.text.empty())
        NoteText(s.note);
    if (frame.asked != nullptr && !(routes ? s.routes.empty() : s.buyers.empty()))
        PricesHaveMoved(frame, true, logPlaces);

    // The picked route is spelled out under the table, which gives up the room for it; never more
    // than about half, with the rest of the words a scroll away.
    std::string title;
    std::vector<StripButton> buttons;
    StripLayout strip;
    float stripHeight = 0.0f;
    const ImVec2 room = ImGui::GetContentRegionAvail();
    const bool back = s.shownRoundTrip;
    Measure(frame, back);
    // A table that has too little room for its names cuts them; in a window that is dragged very small it keeps to
    // what they need, and scrolls sideways.
    const float needs = LeastWidth(frame, back), bar = ImGui::GetStyle().ScrollbarSize;
    const bool sideways = routes && room.x < kNarrow * frame.scale && needs > room.x - bar;
    float tableHeight = room.y;
    if (s.picked) {
        title = StripTitle(frame);
        buttons = StripButtons(frame);
        strip = LayOutStrip(title, buttons, room.x);
        stripHeight = std::min(strip.height, room.y * 0.55f);
        const float apart = ImGui::GetStyle().ItemSpacing.y;
        const float least = std::floor(ImGui::GetTextLineHeight() + ImGui::GetStyle().CellPadding.y * 2.0f + 2.5f * RowHeight(frame) + (sideways ? bar : 0.0f));  // its head and two rows
        tableHeight = room.y - stripHeight - apart;
        if (tableHeight < least) {
            tableHeight = least;
            stripHeight = std::min(strip.height, std::max(stripHeight, sight - least - apart));
        }
    }
    const bool showStrip = s.picked && s.reveal > 0;

    if (s.buyersOf >= 0)
        BuyersTable(frame, std::max(1.0f, tableHeight), logPlaces);
    else
        RoutesTable(frame, std::max(1.0f, tableHeight), sideways ? needs : 0.0f, logPlaces);
    if (s.reveal > 0)
        --s.reveal;
    if (!s.pointed)
        s.pointedAt = fl::Route();  // pointed at again, it is told to the log again
    if (s.picked && stripHeight > 0.0f)
        DrawStrip(frame, title, buttons, strip, stripHeight, logPlaces);
    if (showStrip && ImGui::GetScrollMaxY() > 0.0f)
        ImGui::SetScrollHereY(1.0f);
    ImGui::EndChild();
}

}  // namespace tv::ui
