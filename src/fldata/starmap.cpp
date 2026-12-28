#include "starmap.h"

#include <algorithm>
#include <cmath>
#include <map>
#include <tuple>
#include <utility>

#include "doubles.h"

namespace fl {
namespace {

// Map places come out of a file, which can hold anything where a number should be.
double Place(double value)
{
    return std::isfinite(value) ? std::clamp(value, -1e9, 1e9) : 0.0;
}

DrawPoint Middle(const DrawBox& box)
{
    return {(box.left + box.right) * 0.5f, (box.top + box.bottom) * 0.5f};
}

// `value`, moved in so far that `margin` on both sides of it fits between the two ends.
float Within(float value, float low, float high, float margin)
{
    return high - low > margin * 2.0f ? std::clamp(value, low + margin, high - margin) : (low + high) * 0.5f;
}

bool Overlap(const DrawBox& a, const DrawBox& b)
{
    return a.left < b.right && b.left < a.right && a.top < b.bottom && b.top < a.bottom;
}

}  // namespace

// What is left of the stroke after cutting it at each side of the box.
bool Crosses(const MapStroke& stroke, const DrawBox& box)
{
    const float dx = stroke.to.x - stroke.from.x, dy = stroke.to.y - stroke.from.y;
    float start = 0.0f, end = 1.0f;
    const auto cut = [&start, &end](float step, float room) {
        if (step == 0.0f)
            return room >= 0.0f;
        const float at = room / step;
        if (step > 0.0f)
            end = std::min(end, at);
        else
            start = std::max(start, at);
        return start < end;
    };
    return cut(-dx, stroke.from.x - box.left) && cut(dx, box.right - stroke.from.x) && cut(-dy, stroke.from.y - box.top) &&
           cut(dy, box.bottom - stroke.from.y);
}

namespace {

float FromStroke(const DrawPoint& point, const MapStroke& stroke)
{
    const float dx = stroke.to.x - stroke.from.x, dy = stroke.to.y - stroke.from.y, square = dx * dx + dy * dy;
    const float part = square > 0.0f ? std::clamp(((point.x - stroke.from.x) * dx + (point.y - stroke.from.y) * dy) / square, 0.0f, 1.0f) : 0.0f;
    return std::hypot(point.x - stroke.from.x - dx * part, point.y - stroke.from.y - dy * part);
}

// Points that are in the same place are put on a circle around it, just large enough for them to be
// `apart`, and moved in where it would cross an edge.
void PullApart(std::vector<DrawPoint>* points, const DrawBox& area, float apart)
{
    std::map<std::pair<float, float>, std::vector<size_t>> sharing;  // who is at each place
    for (size_t i = 0; i < points->size(); ++i)
        sharing[{(*points)[i].x, (*points)[i].y}].push_back(i);
    for (const auto& [place, members] : sharing) {
        if (members.size() == 1)
            continue;
        constexpr double kPi = 3.14159265358979323846;
        const double count = static_cast<double>(members.size());
        const float width = std::max(0.0f, area.Width()), height = std::max(0.0f, area.Height());
        const float radius = std::min({static_cast<float>(apart * 0.5 / std::sin(kPi / count)), width * 0.5f, height * 0.5f});
        const float x = Within(place.first, area.left, area.right, radius), y = Within(place.second, area.top, area.bottom, radius);
        for (size_t i = 0; i < members.size(); ++i) {
            const double angle = 2.0 * kPi * static_cast<double>(i) / count - kPi * 0.5;  // the first one at the top
            (*points)[members[i]] = {x + radius * static_cast<float>(std::cos(angle)), y + radius * static_cast<float>(std::sin(angle))};
        }
    }
}

// The smallest handy number that is not below `least`: 1, 2, 2.5 or 5 with zeros after it.
double HandyStep(double least)
{
    if (!(least > 1.0))
        return 1.0;
    const double power = std::pow(10.0, std::floor(std::log10(least)));
    for (const double part : {1.0, 2.0, 2.5, 5.0, 10.0})
        if (part * power >= least * (1.0 - 1e-9) && (part != 2.5 || power >= 10.0))  // no half credits or hours
            return Times(part, power);
    return Times(power, 10.0);
}

// The same for a stretch of time in seconds: handy parts of an hour, or whole hours.
double HandyTime(double least)
{
    for (const double minutes : {1.0, 2.0, 5.0, 10.0, 15.0, 30.0})
        if (minutes * 60.0 >= least * (1.0 - 1e-9))
            return minutes * 60.0;
    return HandyStep(least / 3600.0) * 3600.0;
}

double Sensible(double value)
{
    return std::isfinite(value) && value > 0.0 ? value : 0.0;
}

}  // namespace

std::vector<DrawPoint> PlaceSystems(const Universe& universe, const DrawBox& area, float apart)
{
    constexpr double kMostStretch = 2.0;
    const std::vector<System>& systems = universe.systems;
    std::vector<DrawPoint> points(systems.size());
    if (systems.empty())
        return points;

    double left = Place(systems[0].mapX), right = left, top = Place(systems[0].mapY), bottom = top;
    for (const System& system : systems) {
        left = std::min(left, Place(system.mapX));
        right = std::max(right, Place(system.mapX));
        top = std::min(top, Place(system.mapY));
        bottom = std::max(bottom, Place(system.mapY));
    }

    // How long one unit of the map is, each way. A map with no width (or no height) asks for none.
    const double width = std::max(0.0f, area.Width()), height = std::max(0.0f, area.Height());
    double unitX = right > left ? width / (right - left) : 0.0, unitY = bottom > top ? height / (bottom - top) : 0.0;
    if (unitX > 0.0 && unitY > 0.0) {
        unitX = std::min(unitX, unitY * kMostStretch);
        unitY = std::min(unitY, unitX * kMostStretch);
    }
    const DrawPoint middle = Middle(area);
    for (size_t i = 0; i < systems.size(); ++i)
        points[i] = {static_cast<float>(middle.x + (Place(systems[i].mapX) - (left + right) * 0.5) * unitX),
                     static_cast<float>(middle.y + (Place(systems[i].mapY) - (top + bottom) * 0.5) * unitY)};
    PullApart(&points, area, apart);
    return points;
}

MapPlan PlanMap(float width, float height, bool square, float under, float gap, float least)
{
    width = std::max(0.0f, width);
    height = std::max(0.0f, height);
    MapPlan plan;
    if (square && width - height - gap >= least) {
        plan.map = {0.0f, 0.0f, height, height};
        plan.column = {height + gap, 0.0f, width, height};
        plan.beside = true;
        return plan;
    }
    const float left = std::max(0.0f, height - under);
    if (!square) {
        plan.map = {0.0f, 0.0f, width, left};
        return plan;
    }
    const float side = std::min(width, left), margin = std::floor((width - side) * 0.5f);
    plan.map = {margin, 0.0f, margin + side, side};
    return plan;
}

std::vector<DrawPoint> PlaceOnGrid(const Universe& universe, const DrawBox& area, float apart)
{
    std::vector<DrawPoint> points;
    const double width = std::max(0.0f, area.Width()) / static_cast<double>(kMapCells), height = std::max(0.0f, area.Height()) / static_cast<double>(kMapCells);
    for (const System& system : universe.systems)
        points.push_back({static_cast<float>(area.left + (std::clamp(Place(system.mapX), 0.0, kMapCells - 1.0) + 0.5) * width),
                          static_cast<float>(area.top + (std::clamp(Place(system.mapY), 0.0, kMapCells - 1.0) + 0.5) * height)});
    PullApart(&points, area, apart);
    return points;
}

std::vector<MapLine> MapLines(const Universe& universe, const Known* known, const std::vector<char>* closed)
{
    const int systems = static_cast<int>(universe.systems.size());
    const bool haveClosed = closed != nullptr && closed->size() == universe.jumps.size();

    // How many objects lead each way, and how many of those are closed.
    struct Tally {
        int fromA = 0, fromB = 0, closedFromA = 0, closedFromB = 0;
    };
    std::map<std::tuple<int, int, int>, Tally> tallies;  // by the two systems and the kind, which is also the order wanted
    std::map<std::pair<int, int>, int> lanes;
    for (size_t i = 0; i < universe.jumps.size(); ++i) {
        const Jump& jump = universe.jumps[i];
        if (jump.from < 0 || jump.to < 0 || jump.from >= systems || jump.to >= systems || jump.from == jump.to)
            continue;
        if (known != nullptr && !known->Jump(static_cast<int>(i)))
            continue;
        const int a = std::min(jump.from, jump.to), b = std::max(jump.from, jump.to);
        const auto [entry, added] = tallies.try_emplace({a, b, static_cast<int>(jump.kind)});
        if (added)
            ++lanes[{a, b}];
        const bool isClosed = haveClosed && (*closed)[i] != 0;
        Tally& tally = entry->second;
        ++(jump.from == a ? tally.fromA : tally.fromB);
        (jump.from == a ? tally.closedFromA : tally.closedFromB) += isClosed ? 1 : 0;
    }

    std::vector<MapLine> lines;
    lines.reserve(tallies.size());
    for (const auto& [key, tally] : tallies) {
        MapLine line;
        line.a = std::get<0>(key);
        line.b = std::get<1>(key);
        line.kind = static_cast<JumpKind>(std::get<2>(key));
        line.closedFromA = tally.fromA > 0 && tally.closedFromA == tally.fromA;
        line.closedFromB = tally.fromB > 0 && tally.closedFromB == tally.fromB;
        line.lanes = lanes[{line.a, line.b}];
        if (!lines.empty() && lines.back().a == line.a && lines.back().b == line.b)
            line.lane = lines.back().lane + 1;
        lines.push_back(line);
    }
    return lines;
}

std::vector<float> BowLines(const std::vector<DrawPoint>& points, const std::vector<MapLine>& lines, float clear, float step)
{
    std::vector<float> bows(lines.size(), 0.0f);
    const auto there = [&points](int system) { return system >= 0 && static_cast<size_t>(system) < points.size(); };
    for (size_t i = 0; i < lines.size(); ++i) {
        const int a = lines[i].a, b = lines[i].b;
        if (!there(a) || !there(b))
            continue;
        float farthest = -1.0f;
        for (const float bow : {0.0f, step, -step, step * 2.0f, -step * 2.0f}) {
            const std::vector<DrawPoint> path = LinePath(points[static_cast<size_t>(a)], points[static_cast<size_t>(b)], 0.0f, 0.0f, bow);
            float nearest = clear;  // more than that is no better
            for (size_t k = 0; k < points.size(); ++k)
                for (size_t part = 1; part < path.size() && static_cast<int>(k) != a && static_cast<int>(k) != b; ++part)
                    nearest = std::min(nearest, FromStroke(points[k], {path[part - 1], path[part]}));
            if (nearest > farthest) {
                farthest = nearest;
                bows[i] = bow;
            }
            if (nearest >= clear)
                break;
        }
    }
    return bows;
}

std::vector<DrawPoint> LinePath(DrawPoint a, DrawPoint b, float shorter, float aside, float bow)
{
    const float dx = b.x - a.x, dy = b.y - a.y, length = std::hypot(dx, dy);
    if (!(length > 0.0f) || length <= shorter * 2.0f)
        return {a, b};
    const float ux = dx / length, uy = dy / length;
    constexpr int kParts = 12;  // an even number, so that one of the points is the middle
    const int parts = bow == 0.0f ? 1 : kParts;
    std::vector<DrawPoint> path;
    for (int i = 0; i <= parts; ++i) {
        const float part = static_cast<float>(i) / static_cast<float>(parts);
        const float along = shorter + (length - shorter * 2.0f) * part, out = aside + bow * 4.0f * part * (1.0f - part);
        path.push_back({a.x + ux * along - uy * out, a.y + uy * along + ux * out});
    }
    return path;
}

MapWay FindMapWay(const Universe& universe, int from, int to, const Known* known, const std::vector<char>* closed)
{
    MapWay way;
    const int systems = static_cast<int>(universe.systems.size());
    if (from < 0 || to < 0 || from >= systems || to >= systems)
        return way;
    JumpFilter filter;
    filter.known = known;
    const bool avoiding = closed != nullptr && closed->size() == universe.jumps.size();
    if (avoiding) {
        filter.avoidLocked = true;
        filter.closed = closed;
        way.systems = ShortestPath(universe, from, to, filter);
        if (!way.systems.empty())
            return way;
        filter.avoidLocked = false;
    }
    way.systems = ShortestPath(universe, from, to, filter);
    way.throughClosed = avoiding && !way.systems.empty();
    return way;
}

MapWay WayToDraw(const Universe& universe, const std::vector<int>& given, int from, int to, const Known* known, const std::vector<char>* closed, bool byGates)
{
    const int systems = static_cast<int>(universe.systems.size());
    const bool fits = !given.empty() && given.front() == from && given.back() == to &&
                      std::all_of(given.begin(), given.end(), [systems](int system) { return system >= 0 && system < systems; });
    if (!fits)
        return FindMapWay(universe, from, to, known, closed);
    MapWay way;
    way.systems = given;
    if (closed == nullptr || closed->size() != universe.jumps.size())
        return way;
    for (size_t leg = 1; leg < given.size(); ++leg) {
        bool open = false, shut = false;          // some connection of this leg is, and some is not
        bool openGate = false, shutGate = false;  // the same for its gates
        for (size_t i = 0; i < universe.jumps.size(); ++i) {
            const Jump& jump = universe.jumps[i];
            if (jump.from != given[leg - 1] || jump.to != given[leg] || (known != nullptr && !known->Jump(static_cast<int>(i))))
                continue;
            ((*closed)[i] != 0 ? shut : open) = true;
            if (jump.kind == JumpKind::Gate)
                ((*closed)[i] != 0 ? shutGate : openGate) = true;
        }
        way.throughClosed |= byGates && (openGate || shutGate) ? !openGate : shut && !open;
    }
    return way;
}

std::vector<LabelSpot> PlaceLabels(const std::vector<DrawPoint>& points, const std::vector<float>& room, const std::vector<LabelSize>& sizes,
                                   const std::vector<int>& order, const std::vector<MapStroke>& strokes, const DrawBox& area)
{
    constexpr float kRounding = 0.05f;  // boxes that touch do not overlap, whatever the arithmetic leaves
    constexpr int kCrossing = 16;       // as many as there are spots to try: any spot no line crosses beats one that is crossed
    std::vector<LabelSpot> spots(points.size());
    std::vector<DrawBox> taken;
    for (size_t i = 0; i < points.size() && i < room.size(); ++i)
        taken.push_back({points[i].x - room[i], points[i].y - room[i], points[i].x + room[i], points[i].y + room[i]});
    std::vector<char> done(points.size(), 0);
    for (const int next : order) {
        const size_t i = static_cast<size_t>(next);
        if (next < 0 || i >= points.size() || i >= sizes.size() || done[i] != 0)
            continue;
        done[i] = 1;
        const float width = sizes[i].width, height = sizes[i].height;
        if (!(width > 0.0f) || !(height > 0.0f))
            continue;

        // The four sides first, then the same moved to one end, and last the four corners, which are
        // clear of lines that leave the point level or upright.
        const DrawPoint& p = points[i];
        const float dot = i < room.size() ? room[i] : 0.0f;
        const float right = p.x + dot, leftOf = p.x - dot - width, below = p.y + dot, above = p.y - dot - height;
        // Close to an edge, the ones above and below slide in as far as they have to.
        const float midX = width <= area.Width() ? std::clamp(p.x - width * 0.5f, area.left, area.right - width) : p.x - width * 0.5f, midY = p.y - height * 0.5f;
        const DrawPoint candidates[] = {{right, midY},  {leftOf, midY},      {midX, below},   {midX, above},
                                        {right, p.y},   {right, p.y - height}, {leftOf, p.y},   {leftOf, p.y - height},
                                        {p.x, below},   {p.x - width, below},  {p.x, above},    {p.x - width, above},
                                        {right, below}, {right, above},        {leftOf, below}, {leftOf, above}};
        int best = -1, bestCost = 0, place = 0;
        for (const DrawPoint& at : candidates) {
            const int cost = place++;
            const DrawBox box{at.x + kRounding, at.y + kRounding, at.x + width - kRounding, at.y + height - kRounding};
            if (box.left < area.left || box.right > area.right || box.top < area.top || box.bottom > area.bottom)
                continue;
            if (std::any_of(taken.begin(), taken.end(), [&box](const DrawBox& other) { return Overlap(box, other); }))
                continue;
            // A line that runs right along the letters is as bad as one through them.
            const float clear = height * 0.15f;
            const DrawBox around{box.left - clear, box.top - clear, box.right + clear, box.bottom + clear};
            int crossings = 0;
            for (const MapStroke& stroke : strokes)
                crossings += Crosses(stroke, around) ? stroke.weight : 0;
            if (best < 0 || cost + crossings * kCrossing < bestCost) {
                best = cost;
                bestCost = cost + crossings * kCrossing;
            }
        }
        if (best < 0)
            continue;
        spots[i].shown = true;
        spots[i].at = candidates[best];
        taken.push_back({spots[i].at.x, spots[i].at.y, spots[i].at.x + width, spots[i].at.y + height});
    }
    return spots;
}

CreditsChart MakeCreditsChart(const std::vector<ChartSave>& saves, const DrawBox& area, int timeMarks, int creditMarks)
{
    CreditsChart chart;
    double longest = 0.0, richest = 0.0;
    for (const ChartSave& save : saves) {
        longest = std::max(longest, Sensible(save.seconds));
        richest = std::max(richest, Sensible(save.credits));
    }
    chart.seconds = longest > 0.0 ? longest : 3600.0;
    chart.secondsStep = HandyTime(chart.seconds / std::max(1, timeMarks));
    if (!(richest > 0.0))
        richest = 100.0;  // not a credit in any of them: the axis still says what it counts
    chart.creditsStep = HandyStep(richest / std::max(1, creditMarks));
    chart.credits = std::max(richest, Times(std::ceil(richest / chart.creditsStep * (1.0 - 1e-9)), chart.creditsStep));

    const float width = std::max(0.0f, area.Width()), height = std::max(0.0f, area.Height());
    int highest = saves.empty() ? 0 : saves[0].level;
    for (size_t i = 0; i < saves.size(); ++i) {
        chart.points.push_back({area.left + width * static_cast<float>(Sensible(saves[i].seconds) / chart.seconds),
                                area.top + height * static_cast<float>(1.0 - Sensible(saves[i].credits) / chart.credits)});
        if (saves[i].level > highest) {
            highest = saves[i].level;
            chart.levelUps.push_back({static_cast<int>(i), highest});
        }
    }
    return chart;
}

}  // namespace fl
