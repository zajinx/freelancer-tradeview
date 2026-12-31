// The Map tab: the systems on the picture behind the game's own universe map, where that map has
// them, with the way of the route picked in Trade Routes drawn over it. Beside the picture stands
// what there is to say: the route, the system the pointer is on, and what the signs mean.
#include "ui.h"

#include <windows.h>

#include <algorithm>
#include <cmath>
#include <cstdio>
#include <string>
#include <utility>
#include <vector>

#include "config.h"
#include "fldata/exposure.h"
#include "fldata/flhash.h"
#include "fldata/ini_reader.h"
#include "fldata/landing.h"
#include "fldata/starmap.h"
#include "fldata/waypoints.h"
#include "imgui_internal.h"  // RenderTextEllipsis
#include "linger.h"
#include "log.h"
#include "render/style.h"
#include "tabs.h"
#include "ui_common.h"

namespace tv::ui {
namespace {

// Sizes at scale 1.
constexpr float kDot = 4.0f;         // a system that is known
constexpr float kFaintDot = 2.0f;    // one that is not
constexpr float kEnd = 6.0f;         // a system the picked route starts or ends in
constexpr float kRing = 11.0f;       // around the pilot's system
constexpr float kRouteGlow = 8.0f;   // how wide the picked route is drawn, its glow included
constexpr float kLane = 5.0f;        // between a gate and a hole that join the same two systems
constexpr float kBeside = 9.0f;      // between the picked route and the dashed way to its beginning, where both take one line: clear of its arrow heads
constexpr float kMargin = 18.0f;     // between the outermost systems and the edge of a map without the picture
constexpr float kColumnGap = 14.0f;  // between the map and the column beside it
constexpr float kLeastColumn = 200.0f;  // narrower than this a column is not worth having

// How much of its own light the picture is drawn with: its clouds are bright enough to drown names.
constexpr float kPictureLight = 0.62f;

// Said of a route that is a run with contraband: its way was chosen for who watches it.
constexpr char kSmuggled[] = "smuggling run";
constexpr char kThroughClosed[] = "through a connection that is closed to you";

// What stands where the picked route would.
const char* NoRoute(const Frame& frame)
{
    const bool routes = !Locked(frame, kTabRoutes), runs = !Locked(frame, kTabBlackMarket);
    return routes && runs ? "Pick a route in Trade Routes, or a run in Black Market, to see its way here."
           : routes       ? "Pick a route in Trade Routes to see its way here."
           : runs         ? "Pick a run in Black Market to see its way here."
                          : "The way of a route is drawn here once Trade Routes or Black Market is switched on.";
}

// The button beside what is drawn.
constexpr char kClear[] = "Clear";
std::string ClearTip(const Frame& frame)
{
    std::string tip = Locked(frame, kTabRoutes) ? "Empty the map." : "Empty the map. A route picked in Trade Routes is let go of too.";
    return tip + WaypointsGoToo(*frame.shared, kTabMap);
}

// And the one that hands the way to the game's own navigation.
constexpr char kSetWaypoints[] = "Set waypoints";

// A name on the picked route would hide it. For how many ordinary lines the route counts when the
// names are given their places.
constexpr int kRouteWeight = 5;

// A piece of text in one colour, which stays on one line if it can, and a paragraph of them. In the column a
// name can be pressed (see NameLink).
struct Piece {
    std::string text;
    ImVec4 colour;
    bool heading = false;
    Leads leads = Leads::Nowhere;
    int index = -1;
    const char* after = "";  // a comma right behind the name
};
struct Paragraph {
    std::vector<Piece> pieces;
    float above = 0.0f;  // room over it, in lines
};
using Page = std::vector<Paragraph>;

// Everything here is worked out when one of its inputs changes, not every frame. Places are
// counted from the map's top left corner, so that moving the window changes nothing.
struct State {
    // The inputs.
    const fl::Index* builtFor = nullptr;
    int knownVersion = -1;
    ImVec2 room = ImVec2(0.0f, 0.0f);      // the whole tab
    bool onPicture = false;
    int routeGood = -1, routeFrom = -1, routeTo = -1;
    int routeFromHere = -1;                // the load is aboard: the system the way begins in, and no base
    std::vector<int> routeWay;
    bool routeByGates = false;
    std::string routeNote;
    std::vector<int> routeJumps;
    bool smuggled = false;                 // the route is a run with contraband, from Black Market

    fl::MapPlan plan;                      // where in the tab the map is, and the column beside it
    ImVec2 size = ImVec2(0.0f, 0.0f);      // the map alone

    // One entry per system.
    std::vector<fl::DrawPoint> points;
    std::vector<char> leftOut;             // not on the map at all
    std::vector<char> lit;                 // known: it has a name and can be pressed
    std::vector<char> onRoute;
    std::vector<float> reach;              // how far from its middle a system can be pressed
    std::vector<std::string> names;        // as written on the map; empty if it is not lit
    std::vector<fl::LabelSize> nameSizes;
    std::vector<fl::LabelSpot> nameSpots;
    std::vector<char> nameOnRoute;         // the picked route runs behind it
    std::vector<std::vector<int>> bases;   // those that are listed, by name

    std::vector<fl::MapLine> lines;
    std::vector<std::vector<fl::DrawPoint>> paths;  // what each of them is drawn through
    int gates = 0, holes = 0, others = 0, closed = 0, faint = 0, missing = 0;
    int pilotSystem = -1;
    int fromSystem = -1, toSystem = -1;    // the picked route's ends; -1 with none picked
    fl::MapWay way;
    std::string routeLine, wayLine;        // what is said about it under the map...
    Page routePage;                        // ...or beside it

    // The same way as the game's own navigation would have it.
    fl::WaypointList list;
    bool beginsAtFrom = false;             // the pilot has yet to go to the base the cargo is bought at
    std::vector<int> wayThere;             // from another system: the jumps that take them to that base's (Universe::jumps)
    std::string noWayThere;                // why there are none; empty if they are not needed
    struct Dashed {
        int line = -1;                     // in `lines`
        bool back = false;                 // it goes from the line's end to its beginning
        bool beside = false;               // the route takes it as well
        std::vector<fl::DrawPoint> path;   // what it is drawn through
    };
    std::vector<Dashed> dashed;            // how that way is drawn
    bool dashesPlaced = false;             // those paths are worked out
    bool listed = false;                   // the list is that of what follows
    const fl::PatrolMap* listedBy = nullptr;
    uint32_t listedDockedAt = 0, listedIn = 0;
    WaypointsNote note;                    // what came of the last press
    std::string saidWhyNot = "?";          // in the log already

    int pointedAt = -1;                    // the system the column is about: the one under the pointer, or that was
    Linger linger;                         // until a moment ago
    int asked = -1;                        // the system another page wants shown (Shared::markSystem)
    Page systemPage;                       // what is said about that one
    bool showRoute = true, showLegend = true;  // the column has room for them besides
    bool logDrawing = false;               // the drawing has not been reported to the log since it changed
    bool reporting = false;                // it is reported in this frame
    bool logNames = false;                 // so are the places of the names in the column
};

State g_state;

size_t At(int i) { return static_cast<size_t>(i); }

ImVec4 Faded(ImVec4 colour, float alpha)
{
    colour.w *= alpha;
    return colour;
}

ImU32 Ink(const ImVec4& colour, float alpha = 1.0f) { return ImGui::GetColorU32(Faded(colour, alpha)); }

// --- working it out -------------------------------------------------------------------------------

int SystemOf(const fl::Index& index, int base)
{
    return base >= 0 && At(base) < index.universe.bases.size() ? index.universe.bases[At(base)].system : -1;
}

// Where one is after going `part` (0 to 1) of a path, all of whose pieces are as long as each other.
fl::DrawPoint PointOn(const std::vector<fl::DrawPoint>& path, float part)
{
    const float at = std::clamp(part, 0.0f, 1.0f) * static_cast<float>(path.size() - 1);
    const size_t piece = std::min(static_cast<size_t>(at), path.size() - 2);
    const float rest = at - static_cast<float>(piece);
    const fl::DrawPoint &a = path[piece], &b = path[piece + 1];
    return {a.x + (b.x - a.x) * rest, a.y + (b.y - a.y) * rest};
}

// The line a ship takes from one system of the way to the next, `leg` being the later one's place in it: the
// one the route goes by, where it says so; else one that is open that way, a gate if there is one,
// and the gate in any case if the pilot takes nothing else. Its place in State::lines; -1 if there is none.
int LineOfLeg(const State& s, size_t leg)
{
    const int from = s.way.systems[leg - 1], to = s.way.systems[leg];
    if (s.way.systems == s.routeWay && s.routeJumps.size() + 1 == s.routeWay.size()) {
        const int by = s.routeJumps[leg - 1];
        for (size_t i = 0; i < s.lines.size(); ++i)
            if (by >= 0 && At(by) < s.builtFor->universe.jumps.size() && s.lines[i].kind == s.builtFor->universe.jumps[At(by)].kind && s.lines[i].a == std::min(from, to) &&
                s.lines[i].b == std::max(from, to))
                return static_cast<int>(i);
    }
    const auto isClosed = [from](const fl::MapLine& line) { return from == line.a ? line.closedFromA : line.closedFromB; };
    const auto isBetter = [&](const fl::MapLine& line, const fl::MapLine& than) {
        return isClosed(than) && !isClosed(line) && !(s.routeByGates && than.kind == fl::JumpKind::Gate);
    };
    int best = -1;
    for (size_t i = 0; i < s.lines.size(); ++i)
        if (s.lines[i].a == std::min(from, to) && s.lines[i].b == std::max(from, to) && (best < 0 || isBetter(s.lines[i], s.lines[At(best)])))
            best = static_cast<int>(i);  // they are in the order gate, hole, anything else
    return best;
}

// The route on the map is a run with contraband.
bool IsRun(const Frame& frame)
{
    return frame.shared->routeGood >= 0 && frame.shared->routeOwner == kTabBlackMarket;
}

// The jumps the way takes, one for each line that is drawn for it; -1 for one there is none for.
std::vector<int> JumpsOnTheWay(const Frame& frame)
{
    const State& s = g_state;
    const fl::Universe& universe = frame.index->universe;
    const bool given = s.way.systems == s.routeWay && s.routeJumps.size() + 1 == s.routeWay.size();
    std::vector<int> jumps;
    for (size_t leg = 1; leg < s.way.systems.size(); ++leg) {
        const int by = given ? s.routeJumps[leg - 1] : -1, line = LineOfLeg(s, leg);
        jumps.push_back(by >= 0 && At(by) < universe.jumps.size() ? by
                        : line < 0                                ? -1
                                                                  : fl::JumpBetween(universe, s.way.systems[leg - 1], s.way.systems[leg], s.lines[At(line)].kind, frame.known,
                                                                                    frame.pilot != nullptr ? &frame.pilot->closedJumps : nullptr));
    }
    return jumps;
}

// For a pilot who has yet to fetch the cargo, from the system `in` (CreateId) to the one it is bought in: the shortest way they know by
// connections that are open to them, and by gates alone where the route was found for who takes nothing else.
void FindWayThere(const Frame& frame, uint32_t in)
{
    State& s = g_state;
    const fl::Universe& universe = frame.index->universe;
    const auto here = std::find_if(universe.systems.begin(), universe.systems.end(), [in](const fl::System& system) { return fl::CreateId(system.nickname) == in; });
    const int from = here != universe.systems.end() ? static_cast<int>(here - universe.systems.begin()) : -1;
    if (in == 0 || from == s.fromSystem)
        return;
    fl::JumpFilter rules;
    rules.known = frame.known;
    rules.gatesOnly = s.routeByGates;
    rules.avoidLocked = frame.pilot != nullptr;  // without a pilot only the locks of a new game are known, long opened for most
    rules.closed = frame.pilot != nullptr ? &frame.pilot->closedJumps : nullptr;
    s.wayThere = fl::JumpsThere(universe, from, s.fromSystem, rules);
    if (!s.wayThere.empty())
        return;
    s.noWayThere = std::string("The cargo is bought in another system") + (frame.pilot != nullptr ? ", and your newest save has none of it aboard. " : ". ");
    const std::string none = frame.known != nullptr ? "You know no " : "There is no ";
    if (rules.gatesOnly) {
        rules.gatesOnly = false;
        if (!fl::JumpsThere(universe, from, s.fromSystem, rules).empty()) {
            s.noWayThere += none + "open way there by jump gates alone.";
            return;
        }
    }
    rules.avoidLocked = false;
    s.noWayThere += fl::JumpsThere(universe, from, s.fromSystem, rules).empty() ? none + "way there from here." : "The way there leads through a connection that is closed to you.";
}

// Which lines that way is drawn by. None for a jump there is no line for: one of the systems is not on the map.
void DashTheWayThere(const Frame& frame)
{
    State& s = g_state;
    std::string by;
    for (const int which : s.wayThere) {
        const fl::Jump& jump = frame.index->universe.jumps[At(which)];
        for (size_t i = 0; i < s.lines.size(); ++i) {
            if (s.lines[i].kind != jump.kind || s.lines[i].a != std::min(jump.from, jump.to) || s.lines[i].b != std::max(jump.from, jump.to))
                continue;
            State::Dashed one;
            one.line = static_cast<int>(i);
            one.back = jump.from == s.lines[i].b;
            for (size_t leg = 1; leg < s.way.systems.size(); ++leg)
                one.beside |= LineOfLeg(s, leg) == one.line;
            s.dashed.push_back(one);
            by += std::string(by.empty() ? "" : ", ") + (jump.kind == fl::JumpKind::Gate ? "gate" : jump.kind == fl::JumpKind::Hole ? "hole" : "other");
        }
    }
    if (frame.diagnostics && !by.empty())
        Log("ui: map: the dashed way to %s is drawn by: %s", BaseAndSystem(*frame.index, s.routeFrom).c_str(), by.c_str());
}

// The waypoints for what is drawn. The base the cargo is bought at is the first, unless the pilot is docked there or has some of
// that cargo already: the way drawn begins there, and the game would lead them past it. From another system the way there comes before
// it. What is behind the pilot is left out.
void ListWaypoints(const Frame& frame)
{
    State& s = g_state;
    if (!g_cfg.waypoints)
        return;
    const uint32_t dockedAt = frame.shared->waypoints.dockedAt, in = frame.shared->waypoints.system;
    if (s.listed && s.listedBy == frame.patrols && s.listedDockedAt == dockedAt && s.listedIn == in)
        return;
    s.listed = true;
    s.listedBy = frame.patrols;
    s.listedDockedAt = dockedAt;
    s.listedIn = in;
    s.list = fl::WaypointList();
    s.beginsAtFrom = false;
    s.wayThere.clear();
    s.noWayThere.clear();
    s.dashed.clear();
    s.dashesPlaced = false;
    if (s.routeLine.empty() || s.way.systems.empty() || frame.patrols == nullptr)
        return;
    const bool aboard = s.routeFromHere >= 0;  // the way begins where the pilot is, at no base
    const bool there = aboard || (dockedAt != 0 && dockedAt == fl::CreateId(frame.index->universe.bases[At(s.routeFrom)].nickname));
    const bool loaded = frame.pilot != nullptr && std::any_of(frame.pilot->cargo.begin(), frame.pilot->cargo.end(), [&s](const auto& stack) { return stack.good == s.routeGood && stack.count > 0; });
    s.beginsAtFrom = !there && !loaded;
    if (s.beginsAtFrom)
        FindWayThere(frame, in);
    s.list = fl::FindWaypoints(frame.index->universe, *frame.patrols, {s.routeFrom, s.routeTo, s.beginsAtFrom, JumpsOnTheWay(frame), in, s.wayThere, s.routeFromHere});
    if (s.list.state == fl::WaypointList::State::Ready)
        DashTheWayThere(frame);
}

void WorkOutRoute(const Frame& frame)
{
    State& s = g_state;
    const fl::Index& index = *frame.index;
    s.fromSystem = s.toSystem = -1;
    s.way = fl::MapWay();
    s.routeLine.clear();
    s.wayLine.clear();
    s.routePage = {{{{NoRoute(frame), style::Dim}}}};
    s.onRoute.assign(index.universe.systems.size(), 0);
    const bool aboard = s.routeFromHere >= 0 && At(s.routeFromHere) < index.systemNames.size();
    const int from = aboard ? s.routeFromHere : SystemOf(index, s.routeFrom), to = SystemOf(index, s.routeTo);
    if (from < 0 || to < 0 || s.routeGood < 0 || At(s.routeGood) >= index.goodNames.size())
        return;
    s.fromSystem = from;
    s.toSystem = to;
    s.way = fl::WayToDraw(index.universe, s.routeWay, from, to, frame.known, frame.pilot != nullptr ? &frame.pilot->closedJumps : nullptr, s.routeByGates);
    s.routeLine = index.goodNames[At(s.routeGood)] + (aboard ? " aboard, " + index.systemNames[At(from)] : ", " + BaseAndSystem(index, s.routeFrom)) + " to " + BaseAndSystem(index, s.routeTo);
    const auto end = [&index](const char* lead, int base) {
        return Paragraph{{{lead, style::Dim}, {index.baseNames[At(base)], style::Text, false, Leads::Base, base}, {"(" + SystemOfBase(index, base) + ")", style::Text}}};
    };
    s.routePage = {{{{index.goodNames[At(s.routeGood)], style::Accent, true, Leads::Good, s.routeGood}}},
                   aboard ? Paragraph{{{"aboard, from where you are", style::Dim}, {"(" + index.systemNames[At(from)] + ")", style::Text}}} : end("from", s.routeFrom),
                   end("to", s.routeTo)};
    if (s.smuggled)
        s.routePage[0].pieces.push_back({kSmuggled, style::Warning});
    const int jumps = static_cast<int>(s.way.systems.size()) - 1;
    if (jumps < 0) {
        s.routeLine += frame.known != nullptr ? ": you know no way there" : ": there is no way there";
        s.routePage.push_back({{{frame.known != nullptr ? "You know no way there." : "There is no way there.", style::Warning}}});
        return;
    }
    const std::string count = jumps == 0 ? "no jumps" : jumps == 1 ? "1 jump" : std::to_string(jumps) + " jumps";
    s.routeLine += ", " + count + (s.routeNote.empty() ? "" : ", " + s.routeNote);
    Paragraph way;
    const char* const colon = jumps > 0 ? ":" : "";
    way.pieces.push_back({count + (s.routeNote.empty() ? colon : ","), style::Text});
    if (!s.routeNote.empty())
        way.pieces.push_back({s.routeNote + colon, style::Text});
    for (size_t i = 0; i < s.way.systems.size(); ++i) {
        const std::string& name = index.systemNames[At(s.way.systems[i])];
        s.onRoute[At(s.way.systems[i])] = 1;
        s.wayLine += (i == 0 ? "" : " > ") + name;
        if (jumps > 0)
            way.pieces.push_back({name + (i + 1 < s.way.systems.size() ? " >" : ""), style::Dim});
    }
    s.routePage.push_back(std::move(way));
    if (s.way.throughClosed)
        s.routePage.push_back({{{"It leads through a connection that is closed to you.", style::Warning}}});
}

// Writes the systems' names and finds each a place; `tagged`: the route's ends say which is which.
// `first`, one entry per system if there are any: whose names get their place before all others.
// Returns how many systems are left without their name.
int PlaceNames(const Frame& frame, bool tagged, const std::vector<char>& first = std::vector<char>())
{
    State& s = g_state;
    const fl::Index& index = *frame.index;
    const float u = frame.scale;
    const size_t count = s.points.size();
    s.names.assign(count, std::string());
    s.nameSizes.assign(count, fl::LabelSize());
    std::vector<float> room(count, (kFaintDot + 1.0f) * u);
    std::vector<int> order;
    for (size_t i = 0; i < count; ++i) {
        const int system = static_cast<int>(i);
        if (!s.lit[i])
            continue;
        s.names[i] = index.systemNames[i];
        const bool from = system == s.fromSystem, to = system == s.toSystem;
        if (tagged && (from || to))
            s.names[i] += s.routeFromHere >= 0 ? (to ? " (sell)" : "") : from && to ? " (buy, sell)" : from ? " (buy)" : " (sell)";
        const ImVec2 size = ImGui::CalcTextSize(s.names[i].c_str());
        s.nameSizes[i] = {std::ceil(size.x) + 2.0f, std::ceil(size.y)};
        room[i] = (kDot + 3.0f) * u;
        order.push_back(system);
    }
    if (s.pilotSystem >= 0)
        room[At(s.pilotSystem)] = (kRing + 3.0f) * u;

    // Where not every name fits, those that matter most to the pilot come first.
    const auto rank = [&s, &first](int system) {
        return !first.empty() && first[At(system)] ? -1 : system == s.pilotSystem ? 0 : system == s.fromSystem || system == s.toSystem ? 1 : s.onRoute[At(system)] ? 2 : s.bases[At(system)].empty() ? 4 : 3;
    };
    std::stable_sort(order.begin(), order.end(), [&rank](int a, int b) { return rank(a) < rank(b); });
    std::vector<int> weights(s.paths.size(), 1);
    for (size_t i = 1; i < s.way.systems.size(); ++i)
        if (const int leg = LineOfLeg(s, i); leg >= 0)
            weights[At(leg)] = kRouteWeight;
    std::vector<fl::MapStroke> strokes;
    for (size_t line = 0; line < s.paths.size(); ++line)
        for (size_t i = 1; i < s.paths[line].size(); ++i)
            strokes.push_back({s.paths[line][i - 1], s.paths[line][i], weights[line]});
    s.nameSpots = fl::PlaceLabels(s.points, room, s.nameSizes, order, strokes, {2.0f, 2.0f, s.size.x - 2.0f, s.size.y - 2.0f});
    for (fl::LabelSpot& spot : s.nameSpots)
        spot.at = {std::floor(spot.at.x), std::floor(spot.at.y)};
    s.nameOnRoute.assign(count, 0);
    const float half = std::ceil(kRouteGlow * 0.5f * u);
    for (size_t i = 0; i < count; ++i) {
        const fl::DrawPoint& at = s.nameSpots[i].at;
        const fl::DrawBox around{at.x - half, at.y - half, at.x + s.nameSizes[i].width + half, at.y + s.nameSizes[i].height + half};
        s.nameOnRoute[i] = s.nameSpots[i].shown && std::any_of(strokes.begin(), strokes.end(), [&around](const fl::MapStroke& stroke) { return stroke.weight == kRouteWeight && fl::Crosses(stroke, around); });
    }
    return static_cast<int>(std::count_if(order.begin(), order.end(), [&s](int system) { return !s.nameSpots[At(system)].shown; }));
}

// The same, but a name takes the best place that is left, which can be the only one that would do for a
// later one. So those that went without get a first pick, a few times over; that is kept if it finds
// every name a place, and otherwise the names stand as they did.
int PlaceAllNames(const Frame& frame, bool tagged)
{
    State& s = g_state;
    const int missing = PlaceNames(frame, tagged);
    std::vector<char> first(s.points.size(), 0);
    int without = missing;
    for (int again = 0; without > 0 && again < 3; ++again) {
        for (size_t i = 0; i < first.size(); ++i)
            if (s.lit[i] && !s.nameSpots[i].shown)
                first[i] = 1;
        without = PlaceNames(frame, tagged, first);
    }
    return without == 0 ? 0 : PlaceNames(frame, tagged);
}

float DrawLegend(const Frame& frame, ImVec2 corner, float width, bool column, ImDrawList* canvas);
bool WarningsHaveALine(float width);

void LayOut(const Frame& frame, ImVec2 room)
{
    State& s = g_state;
    const fl::Index& index = *frame.index;
    const float u = frame.scale;
    const size_t count = index.universe.systems.size();
    s.builtFor = &index;
    s.knownVersion = frame.knownVersion;
    s.room = room;
    s.onPicture = frame.mapPicture != 0;
    s.routeGood = frame.shared->routeGood;
    s.routeFrom = frame.shared->routeFrom;
    s.routeFromHere = frame.shared->routeFrom < 0 ? frame.shared->routeFromHere : -1;
    s.routeTo = frame.shared->routeTo;
    s.routeWay = frame.shared->routeWay;
    s.routeByGates = frame.shared->routeByGates;
    s.routeNote = frame.shared->routeNote;
    s.routeJumps = frame.shared->routeJumps;
    s.smuggled = IsRun(frame);
    s.pilotSystem = frame.pilot != nullptr && frame.pilot->system >= 0 && At(frame.pilot->system) < count ? frame.pilot->system : -1;
    s.pointedAt = -1;
    s.linger.Forget();

    WorkOutRoute(frame);
    s.leftOut.assign(count, 0);
    s.lit.assign(count, 0);
    s.faint = s.missing = 0;
    for (size_t i = 0; i < count; ++i) {
        // What the game never shows is no secret any more once the pilot has been there, or a route leads there.
        const int system = static_cast<int>(i);
        s.leftOut[i] = !OnTheGamesMap(frame, system) && system != s.fromSystem && system != s.toSystem && !s.onRoute[i];
        s.lit[i] = !s.leftOut[i] && (frame.known == nullptr || frame.known->System(system));
        s.missing += s.leftOut[i] ? 1 : 0;
        s.faint += s.lit[i] || s.leftOut[i] ? 0 : 1;
    }
    s.lines = fl::MapLines(index.universe, frame.known, frame.pilot != nullptr ? &frame.pilot->closedJumps : nullptr);
    s.lines.erase(std::remove_if(s.lines.begin(), s.lines.end(), [&s](const fl::MapLine& line) { return s.leftOut[At(line.a)] || s.leftOut[At(line.b)]; }), s.lines.end());
    s.gates = s.holes = s.others = s.closed = 0;
    for (const fl::MapLine& line : s.lines) {
        ++(line.kind == fl::JumpKind::Gate ? s.gates : line.kind == fl::JumpKind::Hole ? s.holes : s.others);
        s.closed += line.closedFromA || line.closedFromB;
    }
    s.dashed.clear();
    s.listed = false;
    ListWaypoints(frame);  // the legend has a word for the dashed way

    // Under the map, where there is no column: the route's line and the legend.
    const float under = ImGui::GetTextLineHeightWithSpacing() * (WarningsHaveALine(room.x) ? 2.0f : 1.0f) + DrawLegend(frame, ImVec2(), room.x, false, nullptr) + ImGui::GetStyle().ItemSpacing.y;
    s.plan = fl::PlanMap(room.x, room.y, s.onPicture, under, std::floor(kColumnGap * u), kLeastColumn * u);
    s.size = ImVec2(s.plan.map.Width(), s.plan.map.Height());
    const ImVec2 size = s.size;
    if (s.onPicture) {
        s.points = fl::PlaceOnGrid(index.universe, {0.0f, 0.0f, size.x, size.y}, 14.0f * u);
    } else {
        const float margin = std::min(kMargin * u, std::min(size.x, size.y) * 0.25f);
        s.points = fl::PlaceSystems(index.universe, {margin, margin, size.x - margin, size.y - margin}, 26.0f * u);
    }
    for (fl::DrawPoint& point : s.points)  // the middle of a pixel, which keeps the dots round
        point = {std::floor(point.x) + 0.5f, std::floor(point.y) + 0.5f};
    for (size_t i = 0; i < count; ++i)
        if (s.leftOut[i])
            s.points[i] = {-1.0e6f, -1.0e6f};  // where no line has to bend around it and no name has to make room

    const std::vector<float> bows = fl::BowLines(s.points, s.lines, (kDot + 4.0f) * u, 14.0f * u);
    s.paths.clear();
    for (size_t i = 0; i < s.lines.size(); ++i) {
        const fl::MapLine& line = s.lines[i];
        const float aside = (static_cast<float>(line.lane) - static_cast<float>(line.lanes - 1) * 0.5f) * kLane * u;
        s.paths.push_back(fl::LinePath(s.points[At(line.a)], s.points[At(line.b)], (kDot + 3.0f) * u, aside, bows[i]));
    }

    s.bases.assign(count, std::vector<int>());
    for (size_t i = 0; i < index.universe.bases.size(); ++i) {
        const int base = static_cast<int>(i), system = index.universe.bases[i].system;
        if (system < 0 || At(system) >= count || (frame.known != nullptr && !frame.known->Base(base)))
            continue;
        // What nothing in space leads to is not on this map, unless the pilot has been there all the same.
        const bool been = (frame.visited != nullptr && frame.visited->Base(base)) || (frame.pilot != nullptr && frame.pilot->base == base);
        if (been || fl::LandingAt(index, frame.pilot, base) != fl::Landing::NoWayIn)
            s.bases[At(system)].push_back(base);
    }
    for (std::vector<int>& bases : s.bases)
        std::sort(bases.begin(), bases.end(), [&index](int a, int b) {
            return index.baseNames[At(a)] != index.baseNames[At(b)] ? fl::LessNoCase(index.baseNames[At(a)], index.baseNames[At(b)]) : a < b;
        });

    // A system can be pressed well outside its dot, but not nearer to its neighbour than to it.
    s.reach.assign(count, 14.0f * u);
    for (size_t i = 0; i < count; ++i)
        for (size_t k = 0; k < count; ++k)
            if (k != i && s.lit[k])
                s.reach[i] = std::min(s.reach[i], std::max(kDot * u, std::hypot(s.points[i].x - s.points[k].x, s.points[i].y - s.points[k].y) * 0.5f));

    // Where the map is small, "(buy)" and "(sell)" must not cost another system its name.
    const int missing = PlaceAllNames(frame, true);
    if (missing > 0 && s.fromSystem >= 0 && PlaceAllNames(frame, false) >= missing)
        PlaceNames(frame, true);
    s.logDrawing = frame.diagnostics;
}

// --- drawing it ------------------------------------------------------------------------------------

ImVec2 On(ImVec2 corner, fl::DrawPoint point) { return ImVec2(corner.x + point.x, corner.y + point.y); }

// A path as ImGui takes it, on the screen instead of on the map.
constexpr int kMostPoints = 32;
int OnScreen(const std::vector<fl::DrawPoint>& path, ImVec2 corner, ImVec2 (&points)[kMostPoints])
{
    const int count = std::min(static_cast<int>(path.size()), kMostPoints);
    for (int i = 0; i < count; ++i)
        points[i] = On(corner, path[At(i)]);
    return count;
}

void Dashes(ImDrawList* canvas, const ImVec2* points, int count, ImU32 colour, float thickness, float dash, float gap)
{
    float along = 0.0f;  // how far into a dash and the gap after it the path has come
    for (int i = 1; i < count; ++i) {
        const ImVec2 a = points[i - 1], b = points[i];
        const float length = std::hypot(b.x - a.x, b.y - a.y);
        if (!(length > 0.0f))
            continue;
        const float ux = (b.x - a.x) / length, uy = (b.y - a.y) / length;
        for (float at = 0.0f; at < length;) {
            const float end = std::min(length, at + (along < dash ? dash : dash + gap) - along);
            if (along < dash)
                canvas->AddLine(ImVec2(a.x + ux * at, a.y + uy * at), ImVec2(a.x + ux * end, a.y + uy * end), colour, thickness);
            along += end - at;
            if (along >= dash + gap - 0.01f)
                along = 0.0f;
            else if (along < dash && along >= dash - 0.01f)
                along = dash;
            at = std::max(end, at + 0.01f);  // whatever rounding does, it gets on
        }
    }
}

// How each kind of connection looks; the legend draws its samples with this too.
void DrawConnection(ImDrawList* canvas, const ImVec2* points, int count, fl::JumpKind kind, bool closed, float strength, float u)
{
    const ImVec4& colour = closed ? style::Bad : style::Dim;
    if (kind == fl::JumpKind::Gate)
        canvas->AddPolyline(points, count, Ink(colour, strength), 0, 1.6f * u);
    else if (kind == fl::JumpKind::Hole)
        Dashes(canvas, points, count, Ink(colour, strength), 1.4f * u, 5.0f * u, 4.0f * u);
    else
        canvas->AddPolyline(points, count, Ink(colour, strength * 0.7f), 0, 1.0f);
}

void ClosedMark(ImDrawList* canvas, ImVec2 at, float u)
{
    const float arm = 4.5f * u;
    canvas->AddLine(ImVec2(at.x - arm, at.y - arm), ImVec2(at.x + arm, at.y + arm), Ink(style::Bad), 2.4f * u);
    canvas->AddLine(ImVec2(at.x - arm, at.y + arm), ImVec2(at.x + arm, at.y - arm), Ink(style::Bad), 2.4f * u);
}

void PilotRing(ImDrawList* canvas, ImVec2 at, float u)
{
    const float radius = std::floor(kRing * u);
    canvas->AddCircle(at, radius, Ink(style::Accent), 0, 2.6f * u);
    // A second ring runs outwards every two seconds, as on a radar screen.
    const float part = static_cast<float>(std::fmod(ImGui::GetTime(), 2.0)) * 0.5f;
    canvas->AddCircle(at, radius + 12.0f * u * part, Ink(style::Accent, 0.55f * (1.0f - part)), 0, 1.4f * u);
}

void DashedWay(ImDrawList* canvas, const ImVec2* points, int count, float u) { Dashes(canvas, points, count, Ink(style::Accent), 2.2f * u, 7.0f * u, 5.0f * u); }

// Where the way to the cargo goes. Where the route takes the same line it is beside that, as on it, it could not be seen: all the way on
// the same hand of who flies it, and of the two on the one where less of it is behind names.
void PlaceDashes(const Frame& frame)
{
    State& s = g_state;
    s.dashesPlaced = true;
    const auto place = [&](bool left) {
        int hidden = 0;  // points of it that are
        for (State::Dashed& one : s.dashed) {
            one.path = s.paths[At(one.line)];
            const float x = one.path.back().x - one.path.front().x, y = one.path.back().y - one.path.front().y, length = std::hypot(x, y);
            if (!one.beside || !(length > 0.0f))
                continue;
            const float aside = (one.back == left ? 1.0f : -1.0f) * kBeside * frame.scale / length;
            for (fl::DrawPoint& point : one.path)
                point = {point.x - y * aside, point.y + x * aside};
            for (int part = 0; part <= 16; ++part) {
                const fl::DrawPoint at = PointOn(one.path, static_cast<float>(part) / 16.0f);
                for (size_t i = 0; i < s.nameSpots.size(); ++i)
                    hidden += s.nameSpots[i].shown && at.x >= s.nameSpots[i].at.x && at.x <= s.nameSpots[i].at.x + s.nameSizes[i].width && at.y >= s.nameSpots[i].at.y &&
                              at.y <= s.nameSpots[i].at.y + s.nameSizes[i].height;
            }
        }
        return hidden;
    };
    const int onLeft = place(true), onRight = place(false);
    if (onLeft < onRight)
        place(true);
    for (const State::Dashed& one : s.dashed) {
        if (!frame.diagnostics || !one.beside)
            continue;
        const fl::DrawPoint at = PointOn(one.path, 0.5f), route = PointOn(s.paths[At(one.line)], 0.5f);
        Log("ui: map: dashed on the %s of who flies there: middle %.1f, %.1f from the route's; behind names: %d on the left, %d on the right", onLeft < onRight ? "left" : "right", at.x - route.x,
            at.y - route.y, onLeft, onRight);
    }
}

void DrawWayThere(const Frame& frame, ImDrawList* canvas, ImVec2 corner)
{
    State& s = g_state;
    if (!s.dashesPlaced)
        PlaceDashes(frame);
    ImVec2 points[kMostPoints];
    for (const State::Dashed& one : s.dashed)
        DashedWay(canvas, points, OnScreen(one.path, corner, points), frame.scale);
}

void DrawLines(const Frame& frame, ImDrawList* canvas, ImVec2 corner)
{
    const State& s = g_state;
    const float u = frame.scale;
    ImVec2 points[kMostPoints];
    if (s.onPicture)  // a dark bed under every line sets it off from the clouds and from the picture's own grid
        for (const std::vector<fl::DrawPoint>& path : s.paths)
            canvas->AddPolyline(points, OnScreen(path, corner, points), ImGui::GetColorU32(ImGuiCol_WindowBg, 0.6f), 0, 4.5f * u);
    for (size_t i = 0; i < s.lines.size(); ++i) {
        const fl::MapLine& line = s.lines[i];
        const bool pointed = s.pointedAt >= 0 && (line.a == s.pointedAt || line.b == s.pointedAt);
        DrawConnection(canvas, points, OnScreen(s.paths[i], corner, points), line.kind, line.closedFromA || line.closedFromB, pointed ? 1.0f : s.onPicture ? 0.85f : 0.6f, u);
    }
}

// On top of the route as well: where that leads through a closed connection, it has to show.
void DrawClosedMarks(const Frame& frame, ImDrawList* canvas, ImVec2 corner)
{
    const State& s = g_state;
    for (size_t i = 0; i < s.lines.size(); ++i) {
        const fl::MapLine& line = s.lines[i];
        if (!line.closedFromA && !line.closedFromB)
            continue;
        // The mark is in the middle, or, where it is closed from one side only, nearer to that side.
        const ImVec2 at = On(corner, PointOn(s.paths[i], line.closedFromA && line.closedFromB ? 0.5f : line.closedFromA ? 0.3f : 0.7f));
        const ImVec2 mark(std::floor(at.x) + 0.5f, std::floor(at.y) + 0.5f);
        ClosedMark(canvas, mark, frame.scale);
        if (s.reporting)
            Log("ui: map: closed: '%s' to '%s', mark centre at %.0f, %.0f", frame.index->systemNames[At(line.closedFromA ? line.a : line.b)].c_str(),
                frame.index->systemNames[At(line.closedFromA ? line.b : line.a)].c_str(), std::floor(mark.x), std::floor(mark.y));
    }
}

// A patch of the window's own colour behind every name keeps the lines and the picture out of the
// letters. All of them come before the route, which would otherwise end where a name had to be put on it. A name that
// it does run behind gets another one on top (`onRoute`): the route can still be followed through that, only dimmer.
void DrawPlates(ImDrawList* canvas, ImVec2 corner, bool onRoute)
{
    const State& s = g_state;
    for (size_t i = 0; i < s.nameSpots.size(); ++i) {
        const ImVec2 at = On(corner, s.nameSpots[i].at);
        if (s.nameSpots[i].shown && (!onRoute || s.nameOnRoute[i] != 0))
            canvas->AddRectFilled(ImVec2(at.x - 1.0f, at.y), ImVec2(at.x + s.nameSizes[i].width, at.y + s.nameSizes[i].height), ImGui::GetColorU32(ImGuiCol_WindowBg, 0.8f));
    }
}

void DrawWay(const Frame& frame, ImDrawList* canvas, ImVec2 corner)
{
    const State& s = g_state;
    const float u = frame.scale;
    ImVec2 points[kMostPoints];
    for (size_t i = 1; i < s.way.systems.size(); ++i) {
        const int from = s.way.systems[i - 1], leg = LineOfLeg(s, i);
        if (leg < 0)
            continue;  // a way from Trade Routes that is older than what is drawn
        const int count = OnScreen(s.paths[At(leg)], corner, points);
        canvas->AddPolyline(points, count, Ink(style::Accent, 0.22f), 0, kRouteGlow * u);  // a glow
        canvas->AddPolyline(points, count, Ink(style::Accent), 0, 2.6f * u);
        // An arrow head in the middle says which way it goes. (A path has two points, or an odd number of them.)
        const ImVec2 before = points[count / 2 - 1], after = points[count > 2 ? count / 2 + 1 : 1];
        const ImVec2 at = count > 2 ? points[count / 2] : ImVec2((before.x + after.x) * 0.5f, (before.y + after.y) * 0.5f);
        const ImVec2 middle(std::floor(at.x) + 0.5f, std::floor(at.y) + 0.5f);
        const float length = std::hypot(after.x - before.x, after.y - before.y), way = from == s.lines[At(leg)].a ? 1.0f : -1.0f;
        if (std::hypot(points[count - 1].x - points[0].x, points[count - 1].y - points[0].y) > 16.0f * u && length > 0.0f) {
            const float ux = way * (after.x - before.x) / length * 6.0f * u, uy = way * (after.y - before.y) / length * 6.0f * u;
            canvas->AddTriangleFilled(ImVec2(middle.x + ux, middle.y + uy), ImVec2(middle.x - ux - uy, middle.y - uy + ux),
                                      ImVec2(middle.x - ux + uy, middle.y - uy - ux), Ink(style::Accent));
        }
        if (s.reporting && i == 1)
            Log("ui: map: route's first leg centre at %.0f, %.0f", std::floor(middle.x), std::floor(middle.y));
    }
}

void DrawSystems(const Frame& frame, ImDrawList* canvas, ImVec2 corner)
{
    const State& s = g_state;
    const fl::Index& index = *frame.index;
    const float u = frame.scale;
    for (size_t i = 0; i < s.points.size(); ++i) {
        if (s.leftOut[i])
            continue;
        const int system = static_cast<int>(i);
        const ImVec2 at = On(corner, s.points[i]);
        const bool end = system == s.fromSystem || system == s.toSystem;
        const ImVec4& colour = s.onRoute[i] || end ? style::Accent : style::Text;
        if (s.onPicture)
            canvas->AddCircleFilled(at, ((!s.lit[i] ? kFaintDot : end ? kEnd : kDot) + 1.8f) * u, ImGui::GetColorU32(ImGuiCol_WindowBg, 0.75f));
        if (!s.lit[i]) {
            canvas->AddCircleFilled(at, kFaintDot * u, Ink(style::Dim, s.onPicture ? 0.7f : 0.45f));
        } else {
            canvas->AddCircleFilled(at, (end ? kEnd : kDot) * u, Ink(colour));
            if (system == s.pointedAt)
                canvas->AddCircle(at, (kDot + 4.0f) * u, Ink(style::Bright), 0, 1.4f * u);
        }
        if (system == s.pilotSystem)
            PilotRing(canvas, at, u);
    }
    for (size_t i = 0; i < s.points.size(); ++i) {
        if (!s.nameSpots[i].shown)
            continue;
        const int system = static_cast<int>(i);
        const ImVec2 at = On(corner, s.nameSpots[i].at);
        const bool marked = system == s.pilotSystem || system == s.fromSystem || system == s.toSystem;
        canvas->AddText(ImVec2(at.x + 1.0f, at.y), Ink(marked ? style::Accent : system == s.pointedAt || s.onRoute[i] ? style::Bright : style::Text),
                        s.names[i].c_str());
    }
    if (!s.reporting)
        return;
    for (size_t i = 0; i < s.points.size(); ++i) {
        if (!s.lit[i])
            continue;
        const ImVec2 at = On(corner, s.points[i]), name = On(corner, s.nameSpots[i].at);
        const double column = index.universe.systems[i].mapX, row = index.universe.systems[i].mapY;  // where the game's data puts it
        if (s.nameSpots[i].shown)
            Log("ui: map: '%s' centre at %.0f, %.0f; name at %.0f, %.0f to %.0f, %.0f; in cell %g, %g", index.systemNames[i].c_str(), std::floor(at.x), std::floor(at.y),
                name.x, name.y, name.x + s.nameSizes[i].width, name.y + s.nameSizes[i].height, column, row);
        else
            Log("ui: map: '%s' centre at %.0f, %.0f; no room for its name; in cell %g, %g", index.systemNames[i].c_str(), std::floor(at.x), std::floor(at.y), column, row);
    }
    if (s.pilotSystem >= 0) {
        const ImVec2 at = On(corner, s.points[At(s.pilotSystem)]);
        Log("ui: map: the pilot is in '%s', ring centre at %.0f, %.0f, radius %.0f", index.systemNames[At(s.pilotSystem)].c_str(), std::floor(at.x),
            std::floor(at.y), std::floor(kRing * u));
    } else {
        Log("ui: map: the pilot is somewhere else");
    }
}

// --- pointing at a system ----------------------------------------------------------------------------

// Draws a page of text, no wider than `width`, and returns how much room it takes; without a
// canvas it only measures. It ends before the first line that would reach below `height`. Drawn by
// hand because the column has to know what fits before it draws anything. With `press` the names in it can be
// pressed; in a tooltip they cannot, and do not look as if they could.
ImVec2 DrawPage(const Page& page, ImVec2 corner, float width, ImDrawList* canvas, float height = FLT_MAX, const Frame* press = nullptr)
{
    int number = 0;
    ImFont* const plain = ImGui::GetFont();
    ImFont* const heading = style::HeadingFont() != nullptr ? style::HeadingFont() : plain;
    const float line = ImGui::GetTextLineHeight(), between = std::floor(ImGui::GetStyle().ItemSpacing.y * 0.5f), space = ImGui::CalcTextSize(" ").x * 1.4f;
    ImVec2 taken(0.0f, 0.0f);
    float y = 0.0f;
    for (const Paragraph& paragraph : page) {
        y += std::floor(paragraph.above * line);
        float x = 0.0f, tall = 0.0f;
        for (const Piece& piece : paragraph.pieces) {
            ImFont* const font = piece.heading ? heading : plain;
            const float letters = piece.heading ? font->FontSize : ImGui::GetFontSize();
            ImVec2 size = font->CalcTextSizeA(letters, FLT_MAX, 0.0f, piece.text.c_str());
            const float name = size.x;
            size.x += piece.after[0] != '\0' ? font->CalcTextSizeA(letters, FLT_MAX, 0.0f, piece.after).x : 0.0f;
            if (x > 0.0f && x + space + size.x > width) {
                y += tall + between;
                x = tall = 0.0f;
            }
            if (x > 0.0f)
                x += space;
            const float wrap = size.x > width ? width : 0.0f;  // too long for any line
            if (wrap > 0.0f)
                size = font->CalcTextSizeA(letters, FLT_MAX, wrap, piece.text.c_str());
            if (y + size.y > height)
                return taken;
            const ImVec2 at(std::floor(corner.x + x), std::floor(corner.y + y));
            if (canvas != nullptr) {
                canvas->AddText(font, letters, at, Ink(piece.colour), piece.text.c_str(), nullptr, wrap);
                canvas->AddText(font, letters, ImVec2(at.x + name, at.y), Ink(piece.colour), piece.after);
            }
            ++number;
            if (canvas != nullptr && press != nullptr && wrap == 0.0f && LeadsSomewhere(*press, piece.leads, piece.index)) {
                ImGui::PushID(number);
                ImGui::SetCursorScreenPos(at);
                if (ImGui::InvisibleButton("name", ImVec2(std::max(1.0f, name), size.y)))
                    LeadTo(*press, piece.leads, piece.index);
                const bool pointed = ImGui::IsItemHovered();
                if (pointed)
                    ImGui::SetMouseCursor(ImGuiMouseCursor_Hand);
                ImGui::PushFont(font);
                NameLine(at, name, piece.colour, pointed);
                ImGui::PopFont();
                if (g_state.logNames)
                    LogCentre(("ui: map: link '" + piece.text + "'").c_str());
                ImGui::PopID();
            }
            x += size.x;
            tall = std::max(tall, size.y);
            taken = ImVec2(std::max(taken.x, x), y + tall);
        }
        y += tall + between;
    }
    return taken;
}

void AddFactions(const Frame& frame, const char* heading, const std::vector<int>& factions, Page* page)
{
    if (factions.empty())
        return;
    page->push_back({{{heading, style::Dim}}, 0.3f});
    Paragraph names;
    for (size_t i = 0; i < factions.size(); ++i) {
        ImVec4 colour = style::Text;
        if (frame.pilot != nullptr)
            colour = AttitudeColour(fl::AttitudeAt(frame.pilot->Standing(frame.index->factions.factions[At(factions[i])].nickname)));
        names.pieces.push_back({FactionName(*frame.index, factions[i]), colour, false, Leads::Faction, factions[i], i + 1 < factions.size() ? "," : ""});
    }
    page->push_back(std::move(names));
}

ImVec4 BaseColour(const Frame& frame, int base)
{
    if (!fl::CanLand(*frame.index, frame.pilot, base))
        return style::Dim;  // whatever its owners think of the pilot
    fl::Attitude attitude;
    double standing;
    return BaseAttitude(frame, base, &attitude, &standing) ? AttitudeColour(attitude) : style::Text;
}

// "A, B and C", each name once: a system can have several bases of one name.
std::string NamesOf(const fl::Index& index, const std::vector<int>& bases)
{
    std::vector<std::string> names;
    for (const int base : bases)
        if (std::find(names.begin(), names.end(), index.baseNames[At(base)]) == names.end())
            names.push_back(index.baseNames[At(base)]);
    std::string text;
    for (size_t i = 0; i < names.size(); ++i)
        text += (i == 0 ? "" : i + 1 == names.size() ? " and " : ", ") + names[i];
    return text;
}

struct Fliers {
    std::vector<int> lawful, unlawful, others;
};
Fliers WhoFlies(const fl::Index& index, int system)
{
    Fliers fliers;
    if (At(system) >= index.systemFactions.size())
        return fliers;
    for (const int faction : index.systemFactions[At(system)]) {
        if (faction < 0 || At(faction) >= index.factions.factions.size() || FactionName(index, faction).empty())
            continue;  // one the game has no name for
        const fl::Legality legality = index.factions.factions[At(faction)].legality;
        (legality == fl::Legality::Lawful ? fliers.lawful : legality == fl::Legality::Unlawful ? fliers.unlawful : fliers.others).push_back(faction);
    }
    return fliers;
}

// A system's bases and who flies there. `brief`: the bases one after the other instead of one to
// a line with its owners, for when there is little room.
Page SystemPage(const Frame& frame, int system, bool brief)
{
    const State& s = g_state;
    const fl::Index& index = *frame.index;
    Page page;
    page.push_back({{{index.systemNames[At(system)], style::Bright, true, Leads::System, system}}});
    if (system == s.pilotSystem)
        page.back().pieces.push_back({"you are here", style::Accent});
    const std::vector<int>& bases = s.bases[At(system)];
    if (bases.empty()) {
        const bool leftOut = std::any_of(index.universe.bases.begin(), index.universe.bases.end(), [system](const fl::Base& base) { return base.system == system; });
        page.push_back({{{frame.known != nullptr ? "You have not landed on a base here." : leftOut ? "There is no base to land on here." : "There is no base here.", style::Dim}}});
    }
    Paragraph all;
    for (size_t i = 0; i < bases.size(); ++i) {
        const int owner = At(bases[i]) < index.baseOwner.size() ? index.baseOwner[At(bases[i])] : -1;
        if (brief) {
            all.pieces.push_back({index.baseNames[At(bases[i])], BaseColour(frame, bases[i]), false, Leads::Base, bases[i], i + 1 < bases.size() ? "," : ""});
            continue;
        }
        page.push_back({{{index.baseNames[At(bases[i])], BaseColour(frame, bases[i]), false, Leads::Base, bases[i]}}});
        if (!FactionName(index, owner).empty())
            page.back().pieces.push_back({FactionName(index, owner), style::Dim, false, Leads::Faction, owner});
    }
    if (!all.pieces.empty())
        page.push_back(std::move(all));
    const Fliers fliers = WhoFlies(index, system);
    AddFactions(frame, "Lawful, flying here", fliers.lawful, &page);
    AddFactions(frame, "Unlawful, flying here", fliers.unlawful, &page);
    AddFactions(frame, "Also flying here", fliers.others, &page);
    for (const fl::MapLine& line : s.lines)
        if ((line.a == system && line.closedFromA) || (line.b == system && line.closedFromB))
            page.push_back({{{std::string("The ") + (line.kind == fl::JumpKind::Gate ? "jump gate" : line.kind == fl::JumpKind::Hole ? "jump hole" : "way") + " to " +
                                  index.systemNames[At(line.a == system ? line.b : line.a)] + " is closed to you.",
                              style::Bad}}});
    // Nobody lands on these for now, whoever they belong to.
    std::vector<int> closed;
    for (const int base : bases)
        if (frame.pilot != nullptr && frame.pilot->Closed(base))
            closed.push_back(base);
    if (!closed.empty())
        page.push_back({{{"The story has closed " + NamesOf(index, closed) + " for now.", style::Bad}}});
    // And on these no ship ever does.
    for (const fl::Landing landing : {fl::Landing::WrongDock, fl::Landing::NoWayIn}) {
        std::vector<int> shut;
        for (const int base : bases)
            if (fl::LandingAt(index, frame.pilot, base) == landing)
                shut.push_back(base);
        if (!shut.empty())
            page.push_back({{{fl::WhyNoLanding(index, frame.pilot, shut[0], NamesOf(index, shut)), style::Dim}}});
    }
    if (!bases.empty())
        page.push_back({{{"Click to see its bases in Stations.", style::Dim}}, 0.3f});
    return page;
}

float LegendHeight(const Frame& frame, float width);
float ButtonsHeight(float width);

float SectionGap() { return ImGui::GetTextLineHeight(); }  // between the parts of the column
float ClearAbove() { return std::floor(ImGui::GetTextLineHeight() * 0.3f); }  // over the button under the route

// The pointer has come to another system, or to none: what is said about it, and what of the rest
// the column still has room for. The bases' owners give way to the route, and the legend to both;
// where there is no room for the route even so, it goes too.
void PointAt(const Frame& frame, int system)
{
    State& s = g_state;
    s.pointedAt = system;
    s.showRoute = s.showLegend = true;
    if (system >= 0)
        s.systemPage = SystemPage(frame, system, false);
    else if (const std::string yet = NothingYet(frame, "The systems you have been to light up here."); frame.visited == nullptr && !yet.empty())
        s.systemPage = {{{{yet, style::Dim}}}};
    else
        s.systemPage = {{{{"Point at a system to see what is there.", style::Dim}}}};
    if (s.plan.beside) {
        const float width = s.plan.column.Width(), apart = SectionGap(), route = DrawPage(s.routePage, ImVec2(), width, nullptr).y + ButtonsHeight(width) + apart;
        const auto fits = [&](float more) { return DrawPage(s.systemPage, ImVec2(), width, nullptr).y + more <= s.plan.column.Height(); };
        if (system >= 0 && !fits(route))
            s.systemPage = SystemPage(frame, system, true);
        s.showRoute = system < 0 || fits(route);
        s.showLegend = fits((s.showRoute ? route : 0.0f) + apart + LegendHeight(frame, width));
    }
    if (!frame.diagnostics)
        return;
    std::string all;
    for (const Paragraph& paragraph : s.systemPage)
        for (const Piece& piece : paragraph.pieces)
            all += (all.empty() ? "" : " ") + piece.text + piece.after;
    Log("ui: map: says of %s: %s", system >= 0 ? "it" : "no system", all.c_str());
    if (system < 0)
        return;
    const Fliers fliers = WhoFlies(*frame.index, system);
    Log("ui: map: pointing at '%s': %u bases; flying there: %u lawful, %u unlawful, %u others", frame.index->systemNames[At(system)].c_str(),
        static_cast<unsigned>(s.bases[At(system)].size()), static_cast<unsigned>(fliers.lawful.size()), static_cast<unsigned>(fliers.unlawful.size()),
        static_cast<unsigned>(fliers.others.size()));
    Log("ui: map: the last thing said of it: %s", s.systemPage.back().pieces.back().text.c_str());
}

// The systems that are lit, and their names, as things to point at and press. Sets which one the
// pointer is on. A system can be pressed well outside its dot, where the name of another may stand:
// there it is the name that counts, so all names come first, and of what lies on top of each other the
// first one has the pointer (which is also how ImGui decides whose the press is).
void Pressables(const Frame& frame, ImVec2 corner)
{
    State& s = g_state;
    int pointed = -1, pressed = -1;
    const auto place = [&](const char* what, size_t system, ImVec2 at, ImVec2 size) {
        ImGui::PushID(static_cast<int>(system));
        ImGui::SetCursorScreenPos(at);
        if (ImGui::InvisibleButton(what, size) && pressed < 0)
            pressed = static_cast<int>(system);
        if (ImGui::IsItemHovered() && pointed < 0)
            pointed = static_cast<int>(system);
        ImGui::PopID();
    };
    for (size_t i = 0; i < s.points.size(); ++i)
        if (s.lit[i] && s.nameSpots[i].shown)
            place("name", i, On(corner, s.nameSpots[i].at), ImVec2(s.nameSizes[i].width, s.nameSizes[i].height));
    for (size_t i = 0; i < s.points.size(); ++i) {
        if (!s.lit[i])
            continue;
        const ImVec2 at = On(corner, s.points[i]);
        const float reach = std::max(1.0f, s.reach[i]);
        place("system", i, ImVec2(at.x - reach, at.y - reach), ImVec2(reach * 2.0f, reach * 2.0f));
    }
    int about = pointed;
    if (s.plan.beside) {
        const ImVec2 tab(corner.x - s.plan.map.left, corner.y - s.plan.map.top), mouse = ImGui::GetIO().MousePos;
        const fl::DrawBox& words = s.plan.column;
        const bool onWords = ImGui::IsWindowHovered() && mouse.x >= tab.x + words.left - std::floor(kColumnGap * frame.scale) && mouse.x < tab.x + words.right &&
                             mouse.y >= tab.y + words.top && mouse.y < tab.y + words.bottom;
        about = s.linger.Now(pointed, onWords, ImGui::GetTime());
    }
    if (about < 0 && s.asked >= 0 && At(s.asked) < s.lit.size() && s.lit[At(s.asked)])
        about = s.asked;  // as long as the pointer is on no other
    if (about != s.pointedAt)
        PointAt(frame, about);
    if (pointed >= 0 && !s.plan.beside && ImGui::BeginTooltip()) {
        const float width = 330.0f * frame.scale;
        const ImVec2 at = ImGui::GetCursorScreenPos();
        ImGui::Dummy(DrawPage(s.systemPage, at, width, nullptr));
        DrawPage(s.systemPage, at, width, ImGui::GetWindowDrawList());
        ImGui::EndTooltip();
    }
    if (pressed >= 0) {
        frame.shared->showSystem = pressed;
        frame.shared->showTab = kTabStations;
        if (frame.diagnostics)
            Log("ui: map: '%s' pressed: its bases are asked for in Stations", frame.index->systemNames[At(pressed)].c_str());
    }
}

// --- under the map, or beside it ----------------------------------------------------------------------

// Takes what is drawn off the map. As tall as a line of text.
float ButtonWidth(const char* label) { return ImGui::CalcTextSize(label).x + ImGui::GetStyle().FramePadding.x * 2.0f; }
void ClearButton(const Frame& frame, bool log)
{
    const bool pressed = ImGui::SmallButton(kClear);
    ImGui::SetItemTooltip("%s", ClearTip(frame).c_str());
    if (log)
        LogCentre("ui: map: button 'Clear'");
    if (!pressed)
        return;
    TakeWaypointsOut(frame.shared, kTabMap);
    ClearTheMap(frame);  // the page follows in the next frame
}

// Why the way that is drawn cannot be handed to the game just now. Null if it can.
const char* WhyNoWaypoints(const Frame& frame)
{
    using List = fl::WaypointList::State;
    const State& s = g_state;
    if (s.routeLine.empty())
        return "Nothing is on the map yet.";
    if (s.way.systems.empty())
        return "The way there is not known.";
    if (frame.patrols == nullptr)
        return "The places on the way are still being read.";
    if (s.list.state == List::NoWay || s.list.state == List::NotKnown)
        return "The game's files do not say where every gate and base on this way is.";
    if (s.list.state == List::TooMany)
        return "This way has more points than the game's navigation takes.";
    if (const char* const no = GameSaysNo(frame))
        return no;
    if (s.list.state == List::Elsewhere)
        return s.beginsAtFrom           ? s.noWayThere.c_str()
               : s.routeFromHere >= 0 ? "This way begins where the game last saved, and does not go through the system you are in."
                                      : "This way does not go through the system you are in.";
    return frame.storyPath ? "The story is showing you the way to the next meeting, and your own waypoints would hide it." : nullptr;
}

void WaypointsButton(const Frame& frame, bool log)
{
    State& s = g_state;
    live::GameWaypoints& game = frame.shared->waypoints;
    game.shown = !s.routeLine.empty();
    const char* const whyNot = WhyNoWaypoints(frame);
    ImGui::BeginDisabled(whyNot != nullptr);
    const bool pressed = ImGui::SmallButton(kSetWaypoints);
    ImGui::EndDisabled();
    if (ImGui::IsItemHovered(ImGuiHoveredFlags_ForTooltip | ImGuiHoveredFlags_AllowWhenDisabled)) {
        std::string tip = "Put this way into the game's own navigation. It takes the place of waypoints you have set there.";
        if (whyNot != nullptr)
            tip = std::string("Puts the way on this map into the game's own navigation.\n") + whyNot;
        else if (!s.wayThere.empty())
            tip += "\nIt begins where you are and leads to " + BaseAndSystem(*frame.index, s.routeFrom) + " first." +
                   (frame.pilot != nullptr ? " Your newest save has none of the cargo aboard." : "") + (s.dashed.empty() ? "" : "\nThe dashed line is the way there.");
        else if (s.beginsAtFrom)
            tip += "\nIt begins at " + BaseAndSystem(*frame.index, s.routeFrom) + ", where you buy.";
        else if (s.list.behind > 0)
            tip += "\nIt begins in the system where you are now.";
        ImGui::SetTooltip("%s", tip.c_str());
    }
    if (log)
        LogCentre("ui: map: button 'Set waypoints'");
    if (const std::string why = whyNot != nullptr ? whyNot : ""; frame.diagnostics && s.saidWhyNot != why) {
        s.saidWhyNot = why;
        Log("ui: map: the waypoints' button is %s%s", why.empty() ? "ready" : "grey: ", why.c_str());
    }
    if (pressed)
        PutWaypointsIn(frame.shared, s.list, s.wayThere.empty() ? std::string() : frame.index->baseNames[At(s.routeFrom)]);
}

// The note, as a page of its own beside the map.
Page NotePage() { return {{{{g_state.note.text, g_state.note.warns ? style::Warning : style::Text}}}}; }

// The buttons under the route's text beside the map, and the note under them. With nothing on the map there is only the one that says so.
bool HasButtons() { return !g_state.routeLine.empty() || g_cfg.waypoints; }
float NoteHeight(float width) { return g_state.note.text.empty() ? 0.0f : ClearAbove() + DrawPage(NotePage(), ImVec2(), width, nullptr).y; }
float ButtonsHeight(float width) { return (HasButtons() ? ClearAbove() + ImGui::GetTextLineHeight() : 0.0f) + NoteHeight(width); }

// What the player has to know about the picked route besides where it leads.
std::vector<const char*> RouteWarnings()
{
    std::vector<const char*> warnings;
    if (g_state.smuggled && !g_state.routeLine.empty())
        warnings.push_back(kSmuggled);
    if (g_state.way.throughClosed)
        warnings.push_back(kThroughClosed);
    return warnings;
}

// They stand behind the route's line. Where that is too long for it they have a line of their own above it, so
// that they are never what the window's edge cuts off.
bool WarningsHaveALine(float width)
{
    const std::vector<const char*> warnings = RouteWarnings();
    const float apart = ImGui::GetStyle().ItemSpacing.x;
    float wide = ButtonWidth(kClear) + apart + ImGui::CalcTextSize(g_state.routeLine.c_str()).x;
    if (g_cfg.waypoints)
        wide += ButtonWidth(kSetWaypoints) + apart;
    if (!g_state.note.text.empty())
        wide += ImGui::CalcTextSize(g_state.note.text.c_str()).x + apart;
    for (const char* const warning : warnings)
        wide += apart + ImGui::CalcTextSize(warning).x;
    return !warnings.empty() && wide > width;
}

void RouteLine(const Frame& frame)
{
    const State& s = g_state;
    const auto note = [&s] {
        if (s.note.text.empty())
            return;
        NoteText(s.note);
        ImGui::SameLine();
    };
    if (s.routeLine.empty()) {
        note();
        ImGui::PushStyleColor(ImGuiCol_Text, style::Dim);
        if (CutText(NoRoute(frame)))
            ImGui::SetItemTooltip("%s", NoRoute(frame));
        ImGui::PopStyleColor();
        return;
    }
    const float left = ImGui::GetCursorScreenPos().x, width = ImGui::GetContentRegionAvail().x, edge = left + width;
    const std::vector<const char*> warnings = RouteWarnings();
    const bool above = WarningsHaveALine(width);
    const auto warn = [&warnings](bool first) {
        for (const char* const warning : warnings) {
            if (!first)
                ImGui::SameLine();
            first = false;
            ImGui::PushStyleColor(ImGuiCol_Text, style::Warning);
            const bool cut = CutText(warning);
            ImGui::PopStyleColor();
            if (cut)
                ImGui::SetItemTooltip("%s", warning);
        }
    };
    if (above)
        warn(true);
    const float warned = ImGui::GetItemRectMax().x;
    ClearButton(frame, s.reporting);  // before the line that may end in dots, not before the warnings, which may not
    ImGui::SameLine();
    if (g_cfg.waypoints) {
        WaypointsButton(frame, s.reporting);
        ImGui::SameLine();
    }
    note();
    const bool cut = CutText(s.routeLine.c_str());
    if (!s.wayLine.empty() || cut)
        ImGui::SetItemTooltip("%s%s%s", cut ? s.routeLine.c_str() : "", cut && !s.wayLine.empty() ? "\n" : "", s.wayLine.c_str());
    if (!above)
        warn(false);
    if (s.reporting && !warnings.empty())
        Log("ui: map: %u warnings %s the route's line, up to %.0f of %.0f", static_cast<unsigned>(warnings.size()), above ? "above" : "behind",
            (above ? warned : ImGui::GetItemRectMax().x) - left, width);
    // The systems on the way, if there is room for all of them; the map shows them in any case.
    const float space = 14.0f * frame.scale;
    if (s.way.systems.size() > 1 && ImGui::GetItemRectMax().x + space + ImGui::CalcTextSize(s.wayLine.c_str()).x < edge) {
        ImGui::SameLine(0.0f, space);
        ImGui::TextDisabled("%s", s.wayLine.c_str());
    }
}

// What the signs on the map mean: only those that are on it now, one after the other or, in the
// column, below each other as far as that goes. Returns its height; without a canvas it only measures.
float DrawLegend(const Frame& frame, ImVec2 corner, float width, bool column, ImDrawList* canvas)
{
    const State& s = g_state;
    const float u = frame.scale, line = ImGui::GetTextLineHeight(), sign = 26.0f * u, apart = 18.0f * u;
    enum Sign { kHere, kGate, kHole, kOther, kThere, kClosed, kUnknown };
    const struct { bool there; Sign sign; const char* text; } entries[] = {
        {s.pilotSystem >= 0, kHere, "you are here"}, {s.gates > 0, kGate, "jump gate"},       {s.holes > 0, kHole, "jump hole"},
        {s.others > 0, kOther, "another way"},       {!s.dashed.empty(), kThere, "first, to buy"},
        {s.closed > 0, kClosed, "closed to you"},    {s.faint > 0, kUnknown, "not visited"}};
    float widest = 0.0f;
    for (const auto& entry : entries)
        if (entry.there)
            widest = std::max(widest, sign + 6.0f * u + ImGui::CalcTextSize(entry.text).x + apart);
    float x = 0.0f, y = 0.0f;
    for (const auto& entry : entries) {
        if (!entry.there)
            continue;
        const float wide = column ? widest : sign + 6.0f * u + ImGui::CalcTextSize(entry.text).x + apart;
        if (x > 0.0f && x + wide - apart > width) {
            x = 0.0f;
            y += line + 3.0f * u;
        }
        if (canvas != nullptr) {
            const ImVec2 a(corner.x + x, std::floor(corner.y + y + line * 0.5f) + 0.5f), b(a.x + sign, a.y), middle(std::floor((a.x + b.x) * 0.5f) + 0.5f, a.y);
            const ImVec2 ends[2] = {a, b};
            switch (entry.sign) {
            case kHere:
                canvas->AddCircle(middle, 7.0f * u, Ink(style::Accent), 0, 2.0f * u);
                canvas->AddCircleFilled(middle, 2.5f * u, Ink(style::Text));
                break;
            case kGate: DrawConnection(canvas, ends, 2, fl::JumpKind::Gate, false, 1.0f, u); break;
            case kHole: DrawConnection(canvas, ends, 2, fl::JumpKind::Hole, false, 1.0f, u); break;
            case kOther: DrawConnection(canvas, ends, 2, fl::JumpKind::Other, false, 1.0f, u); break;
            case kThere: DashedWay(canvas, ends, 2, u); break;
            case kClosed: ClosedMark(canvas, middle, u); break;
            case kUnknown: canvas->AddCircleFilled(middle, kFaintDot * u, Ink(style::Dim, 0.7f)); break;
            }
            canvas->AddText(ImVec2(std::floor(b.x + 6.0f * u), std::floor(corner.y + y)), Ink(style::Dim), entry.text);
        }
        x += wide;
    }
    return x > 0.0f ? y + line : y;
}

float LegendHeight(const Frame& frame, float width) { return DrawLegend(frame, ImVec2(), width, true, nullptr); }

// Beside the map: the route at the top, below it the system the pointer is on, the legend at the bottom.
void Column(const Frame& frame, ImVec2 tab, ImDrawList* canvas)
{
    State& s = g_state;
    static int said = -1;  // the system that is in the log already
    s.logNames = frame.diagnostics && (s.reporting || s.pointedAt != said);
    const ImVec2 corner = On(tab, {s.plan.column.left, s.plan.column.top}), end = On(tab, {s.plan.column.right, s.plan.column.bottom});
    const float width = s.plan.column.Width(), apart = SectionGap();
    const auto rule = [&](float y) {
        canvas->AddLine(ImVec2(corner.x, std::floor(y) + 0.5f), ImVec2(end.x, std::floor(y) + 0.5f), ImGui::GetColorU32(ImGuiCol_Border, 0.6f));
    };
    canvas->PushClipRect(corner, end, true);
    float y = corner.y;
    if (s.showRoute) {
        ImGui::PushID("route");
        y += DrawPage(s.routePage, corner, width, canvas, end.y - corner.y, &frame).y;
        ImGui::PopID();
        if (HasButtons()) {
            ImGui::SetCursorScreenPos(ImVec2(corner.x, std::floor(y + ClearAbove())));
            if (!s.routeLine.empty())
                ClearButton(frame, s.logNames);
            if (!s.routeLine.empty() && g_cfg.waypoints)
                ImGui::SameLine();
            if (g_cfg.waypoints)
                WaypointsButton(frame, s.logNames);
        }
        y += ButtonsHeight(width);
        if (!s.note.text.empty())
            DrawPage(NotePage(), ImVec2(corner.x, std::floor(y - NoteHeight(width) + ClearAbove())), width, canvas);
        y += apart;
        rule(y - apart * 0.5f);
    }
    DrawPage(s.systemPage, ImVec2(corner.x, y), width, canvas, end.y - y, &frame);
    if (s.showLegend) {
        const float legend = LegendHeight(frame, width);
        rule(end.y - legend - apart * 0.5f);
        DrawLegend(frame, ImVec2(corner.x, end.y - legend), width, true, canvas);
    }
    canvas->PopClipRect();
    // Said once for each system, for the test: where its name now stands.
    if (frame.diagnostics && s.pointedAt >= 0 && s.pointedAt != said) {
        const ImVec2 name = DrawPage({{{s.systemPage[0].pieces[0]}}}, ImVec2(), width, nullptr);
        Log("ui: map: beside the map: '%s' at %.0f, %.0f to %.0f, %.0f", frame.index->systemNames[At(s.pointedAt)].c_str(), corner.x, y, corner.x + name.x, y + name.y);
    }
    said = s.pointedAt;
}

// --- self-test ---------------------------------------------------------------------------------------

// Self-test only: test_map_route = <base bought at>, <base sold at>, <good> in the ini stands in
// for a route picked in Trade Routes. It takes the place of whatever is picked when F9 is pressed
// here; without that line in the ini, or with diagnostics off, the key does nothing.
void TakeTestRoute(const Frame& frame)
{
    if (!frame.diagnostics || !ImGui::IsKeyPressed(ImGuiKey_F9, false))
        return;
    wchar_t text[200] = L"";
    GetPrivateProfileStringW(L"TradeView", L"test_map_route", L"", text, 200, g_cfg.iniPath);
    std::string part[3];
    int at = 0;
    for (const wchar_t* c = text; *c != L'\0' && at < 3; ++c) {
        if (*c == L',')
            ++at;
        else if (*c != L' ' && *c < 0x80)
            part[at] += static_cast<char>(*c);
    }
    if (part[2].empty())
        return;
    const fl::Index& index = *frame.index;
    frame.shared->routeFrom = index.universe.FindBase(part[0]);
    frame.shared->routeTo = index.universe.FindBase(part[1]);
    frame.shared->routeWay.clear();  // the map finds one
    frame.shared->routeByGates = false;
    frame.shared->routeOwner = kTabRoutes;
    frame.shared->routeNote.clear();
    frame.shared->routeJumps.clear();
    frame.shared->routeGood = -1;
    for (size_t i = 0; i < index.goods.goods.size(); ++i)
        if (fl::EqualsNoCase(index.goods.goods[i].nickname, part[2]))
            frame.shared->routeGood = static_cast<int>(i);
    Log("self-test: a route for the map: base %d to base %d with good %d", frame.shared->routeFrom, frame.shared->routeTo, frame.shared->routeGood);
}

}  // namespace

void DrawMap(const Frame& frame)
{
    State& s = g_state;
    TakeTestRoute(frame);
    if (frame.shared->markSystem >= 0 || frame.tabFrames == 1)
        s.asked = std::exchange(frame.shared->markSystem, -1);

    const bool news = FollowWaypointsNote(frame, kTabMap, &s.note);
    const ImVec2 avail = ImGui::GetContentRegionAvail(), room(std::floor(avail.x), std::floor(avail.y));
    const fl::Index* const index = frame.index;
    if (s.builtFor != index || s.knownVersion != frame.knownVersion || s.room.x != room.x || s.room.y != room.y || s.onPicture != (frame.mapPicture != 0) ||
        s.routeGood != frame.shared->routeGood || s.routeFrom != frame.shared->routeFrom || (s.routeFrom < 0 && s.routeFromHere != frame.shared->routeFromHere) || s.routeTo != frame.shared->routeTo || s.routeWay != frame.shared->routeWay ||
        s.routeByGates != frame.shared->routeByGates || s.routeNote != frame.shared->routeNote ||
        s.routeJumps != frame.shared->routeJumps || s.smuggled != IsRun(frame) || (news && !s.plan.beside)) {
        LayOut(frame, room);
        PointAt(frame, -1);
    } else {
        const bool dashed = !s.dashed.empty();
        ListWaypoints(frame);  // the pilot may have come to another system
        const bool changes = dashed == s.dashed.empty();  // the legend
        if (changes && !s.plan.beside) {
            LayOut(frame, room);
            PointAt(frame, -1);
        } else if (changes || news) {
            PointAt(frame, s.pointedAt);  // the legend and the note take room from what stands between them
        }
    }
    const ImVec2 size = s.size;
    if (size.x < 60.0f || size.y < 60.0f)
        return;  // a window this small has no room for a map

    const ImVec2 cursor = ImGui::GetCursorScreenPos(), tab(std::floor(cursor.x), std::floor(cursor.y));
    const ImVec2 corner = On(tab, {s.plan.map.left, s.plan.map.top}), end(corner.x + size.x, corner.y + size.y);
    ImDrawList* const canvas = ImGui::GetWindowDrawList();
    const int verticesBefore = canvas->VtxBuffer.Size, callsBefore = canvas->CmdBuffer.Size;
    // Not while a button is held: the map is laid out anew in every frame while the window is pulled larger.
    s.reporting = s.logDrawing && !ImGui::IsMouseDown(ImGuiMouseButton_Left);
    if (s.reporting) {
        Log("ui: map: laid out %.0fx%.0f at %.0f, %.0f", size.x, size.y, corner.x, corner.y);
        Log("ui: map: %d systems lit, %d faint; %d connections: %d gates, %d holes, %d others; %d closed", static_cast<int>(s.points.size()) - s.faint - s.missing, s.faint,
            static_cast<int>(s.lines.size()), s.gates, s.holes, s.others, s.closed);
        if (s.missing > 0)
            Log("ui: map: %d systems left out, as on the game's own map", s.missing);
        if (s.onPicture)
            Log("ui: map: the game's picture at %.0f, %.0f to %.0f, %.0f, dimmed to %.2f", corner.x, corner.y, end.x, end.y, kPictureLight);
        else
            Log("ui: map: without the game's picture");
    }

    Pressables(frame, corner);
    canvas->PushClipRect(corner, end, true);
    if (s.onPicture)
        canvas->AddImage(frame.mapPicture, corner, end, ImVec2(0.0f, 0.0f), ImVec2(1.0f, 1.0f),
                         Ink(ImVec4(kPictureLight, kPictureLight, kPictureLight, 1.0f)));
    DrawLines(frame, canvas, corner);
    DrawWayThere(frame, canvas, corner);
    DrawPlates(canvas, corner, false);
    DrawWay(frame, canvas, corner);
    DrawPlates(canvas, corner, true);
    DrawClosedMarks(frame, canvas, corner);
    DrawSystems(frame, canvas, corner);
    canvas->PopClipRect();
    canvas->AddRect(corner, end, ImGui::GetColorU32(ImGuiCol_Border));
    if (s.plan.beside)
        Column(frame, tab, canvas);
    if (s.reporting) {
        if (s.routeLine.empty())
            Log("ui: map: no route picked");
        else
            Log("ui: map: route: %s%s%s%s", s.routeLine.c_str(), s.wayLine.empty() ? "" : ": ", s.wayLine.c_str(),
                s.way.throughClosed ? " (through a closed connection)" : "");
        if (s.smuggled)
            Log("ui: map: it is said to be a %s", kSmuggled);
        std::string by;
        int beside = 0;  // holes on it that have a gate beside them
        for (size_t i = 1; i < s.way.systems.size(); ++i)
            if (const int leg = LineOfLeg(s, i); leg >= 0) {
                const fl::MapLine& line = s.lines[At(leg)];
                by += std::string(by.empty() ? "" : ", ") + (line.kind == fl::JumpKind::Gate ? "gate" : line.kind == fl::JumpKind::Hole ? "hole" : "other");
                for (const fl::MapLine& other : s.lines)
                    beside += line.kind == fl::JumpKind::Hole && other.kind == fl::JumpKind::Gate && other.a == line.a && other.b == line.b;
            }
        if (!by.empty()) {
            Log("ui: map: holes on the way beside a gate: %d", beside);
            Log("ui: map: the way is drawn by: %s", by.c_str());
        }
        Log("ui: map: drawn with %d vertices in %d draw calls", canvas->VtxBuffer.Size - verticesBefore, canvas->CmdBuffer.Size - callsBefore);
        s.logDrawing = false;
    }

    ImGui::SetCursorScreenPos(cursor);
    if (s.plan.beside) {
        ImGui::Dummy(room);
        return;
    }
    ImGui::Dummy(ImVec2(room.x, size.y));
    RouteLine(frame);
    const ImVec2 legend = ImGui::GetCursorScreenPos();
    ImGui::Dummy(ImVec2(room.x, DrawLegend(frame, legend, room.x, false, canvas)));
}

}  // namespace tv::ui
