// The geometry of the star map and of the credits chart.
#include "testing.h"

#include "fixture_install.h"
#include "fixture_saves.h"
#include "fldata/starmap.h"
#include "fulldata.h"

#include <algorithm>
#include <cmath>
#include <limits>
#include <string>

namespace {

const fl::DrawBox kArea{10.0f, 20.0f, 410.0f, 220.0f};  // 400 x 200

fl::Universe Mini()
{
    fl::GameFiles files;
    fl::Universe universe;
    std::string error;
    fl::LocateGameFiles(MiniExe(), &files, &error);
    fl::LoadUniverse(files, &universe, &error);
    return universe;
}

// Systems at these places, and nothing else.
fl::Universe At(const std::vector<std::pair<double, double>>& places)
{
    fl::Universe universe;
    for (const auto& place : places) {
        fl::System system;
        system.nickname = "S" + std::to_string(universe.systems.size());
        system.mapX = place.first;
        system.mapY = place.second;
        universe.systems.push_back(system);
    }
    return universe;
}

void Join(fl::Universe* universe, int from, int to, fl::JumpKind kind)
{
    fl::Jump jump;
    jump.nickname = std::to_string(from) + "_to_" + std::to_string(to);
    jump.from = from;
    jump.to = to;
    jump.kind = kind;
    universe->jumps.push_back(jump);
}

double Distance(const fl::DrawPoint& a, const fl::DrawPoint& b)
{
    return std::hypot(static_cast<double>(a.x) - b.x, static_cast<double>(a.y) - b.y);
}

double FromStroke(const fl::DrawPoint& point, const fl::DrawPoint& a, const fl::DrawPoint& b)
{
    const double dx = static_cast<double>(b.x) - a.x, dy = static_cast<double>(b.y) - a.y, square = dx * dx + dy * dy;
    const double part = square > 0.0 ? std::clamp(((point.x - a.x) * dx + (point.y - a.y) * dy) / square, 0.0, 1.0) : 0.0;
    return std::hypot(point.x - (a.x + dx * part), point.y - (a.y + dy * part));
}

bool Inside(const fl::DrawPoint& point, const fl::DrawBox& box)
{
    return point.x >= box.left - 0.01f && point.x <= box.right + 0.01f && point.y >= box.top - 0.01f && point.y <= box.bottom + 0.01f;
}

// "0-1 gate, 0-2 hole x>": x> for closed from the first, <x for closed from the second.
std::string Text(const std::vector<fl::MapLine>& lines)
{
    std::string text;
    for (const fl::MapLine& line : lines) {
        text += (text.empty() ? "" : ", ") + std::to_string(line.a) + "-" + std::to_string(line.b);
        text += line.kind == fl::JumpKind::Gate ? " gate" : line.kind == fl::JumpKind::Hole ? " hole" : " other";
        text += line.closedFromA ? " x>" : "";
        text += line.closedFromB ? " <x" : "";
        if (line.lanes != 1)
            text += " " + std::to_string(line.lane + 1) + "/" + std::to_string(line.lanes);
    }
    return text;
}

std::string Text(const std::vector<int>& numbers)
{
    std::string text;
    for (const int number : numbers)
        text += (text.empty() ? "" : " ") + std::to_string(number);
    return text;
}

fl::DrawBox BoxOf(const fl::LabelSpot& spot, const fl::LabelSize& size)
{
    return {spot.at.x, spot.at.y, spot.at.x + size.width, spot.at.y + size.height};
}

// Five to each side of every point is kept free.
std::vector<float> Fives(size_t count)
{
    return std::vector<float>(count, 5.0f);
}

bool Overlap(const fl::DrawBox& a, const fl::DrawBox& b)
{
    return a.left < b.right && b.left < a.right && a.top < b.bottom && b.top < a.bottom;
}

}  // namespace

// --- where the systems go -----------------------------------------------------------------------
TEST(starmap_the_corners_of_the_map_reach_the_edges_of_the_area)
{
    const std::vector<fl::DrawPoint> points = fl::PlaceSystems(At({{0, 0}, {8, 8}, {4, 2}}), kArea, 10.0f);
    CHECK_EQ(points.size(), size_t(3));
    if (points.size() != 3)
        return;
    CHECK_NEAR(points[0].x, 10.0, 0.01);  // twice as wide as high is as far as it may be stretched, and this area is just that
    CHECK_NEAR(points[0].y, 20.0, 0.01);
    CHECK_NEAR(points[1].x, 410.0, 0.01);
    CHECK_NEAR(points[1].y, 220.0, 0.01);
    CHECK_NEAR(points[2].x, 210.0, 0.01);
    CHECK_NEAR(points[2].y, 70.0, 0.01);
}

TEST(starmap_a_very_wide_area_leaves_room_at_the_sides)
{
    const fl::DrawBox wide{0.0f, 0.0f, 1000.0f, 100.0f};
    const std::vector<fl::DrawPoint> points = fl::PlaceSystems(At({{0, 0}, {10, 10}}), wide, 10.0f);
    CHECK_EQ(points.size(), size_t(2));
    if (points.size() != 2)
        return;
    CHECK_NEAR(points[0].x, 400.0, 0.01);  // 10 units are 100 high, so at most 200 wide, in the middle
    CHECK_NEAR(points[1].x, 600.0, 0.01);
    CHECK_NEAR(points[1].y, 100.0, 0.01);
}

TEST(starmap_systems_in_one_row_lie_in_the_middle)
{
    // The hand-made install: five systems side by side.
    const std::vector<fl::DrawPoint> points = fl::PlaceSystems(Mini(), kArea, 10.0f);
    CHECK_EQ(points.size(), size_t(5));
    for (size_t i = 0; i < points.size(); ++i) {
        CHECK_NEAR(points[i].x, 10.0 + 100.0 * static_cast<double>(i), 0.01);
        CHECK_NEAR(points[i].y, 120.0, 0.01);
    }
}

TEST(starmap_one_system_lies_in_the_middle_and_none_is_no_trouble)
{
    CHECK(fl::PlaceSystems(fl::Universe(), kArea, 10.0f).empty());
    const std::vector<fl::DrawPoint> points = fl::PlaceSystems(At({{7, 3}}), kArea, 10.0f);
    CHECK_EQ(points.size(), size_t(1));
    if (points.empty())
        return;
    CHECK_NEAR(points[0].x, 210.0, 0.01);
    CHECK_NEAR(points[0].y, 120.0, 0.01);
}

TEST(starmap_systems_that_share_a_place_are_pulled_apart)
{
    // Three without a place of their own (all at 0, 0, in the corner of the map), two more elsewhere.
    const std::vector<fl::DrawPoint> points = fl::PlaceSystems(At({{0, 0}, {5, 5}, {0, 0}, {5, 5}, {0, 0}, {9, 9}}), kArea, 12.0f);
    CHECK_EQ(points.size(), size_t(6));
    for (size_t i = 0; i < points.size(); ++i) {
        CHECK(Inside(points[i], kArea));
        for (size_t k = i + 1; k < points.size(); ++k)
            CHECK(Distance(points[i], points[k]) >= 11.99);
    }
    if (points.size() == 6) {
        CHECK_NEAR(Distance(points[1], points[3]), 12.0, 0.01);  // no further than needed
        CHECK_NEAR((points[1].x + points[3].x) / 2.0, 10.0 + 400.0 * 5.0 / 9.0, 0.01);  // around the place they share
    }
}

TEST(starmap_odd_places_and_areas_are_survived)
{
    const double inf = std::numeric_limits<double>::infinity(), nan = std::numeric_limits<double>::quiet_NaN();
    const fl::Universe odd = At({{nan, 1}, {inf, -inf}, {1e300, -1e300}, {3, 4}, {-5, 2}});
    for (const fl::DrawBox& area : {kArea, fl::DrawBox{}, fl::DrawBox{50.0f, 50.0f, 10.0f, 10.0f}, fl::DrawBox{0.0f, 0.0f, 3.0f, 3.0f}}) {
        const std::vector<fl::DrawPoint> points = fl::PlaceSystems(odd, area, 10.0f);
        CHECK_EQ(points.size(), size_t(5));
        for (const fl::DrawPoint& point : points)
            CHECK(std::isfinite(point.x) && std::isfinite(point.y));
    }
    for (const fl::DrawPoint& point : fl::PlaceSystems(odd, kArea, 10.0f))
        CHECK(Inside(point, kArea));
}

// --- on the game's own picture --------------------------------------------------------------------
TEST(starmap_with_the_picture_the_map_is_a_square_with_a_column_beside_it)
{
    const fl::MapPlan plan = fl::PlanMap(700.0f, 420.0f, true, 48.0f, 12.0f, 200.0f);
    CHECK(plan.beside);
    CHECK_NEAR(plan.map.Width(), 420.0, 0.01);  // as high as the tab
    CHECK_NEAR(plan.map.Height(), 420.0, 0.01);
    CHECK(plan.map.left == 0.0f && plan.map.top == 0.0f);
    CHECK_NEAR(plan.column.left, 432.0, 0.01);
    CHECK_NEAR(plan.column.right, 700.0, 0.01);
    CHECK_NEAR(plan.column.Height(), 420.0, 0.01);
}

TEST(starmap_a_narrow_tab_has_no_column_but_room_under_the_map)
{
    // 600 - 420 leaves less than a column is worth: the square gets smaller, and lies in the middle.
    fl::MapPlan plan = fl::PlanMap(600.0f, 420.0f, true, 48.0f, 12.0f, 200.0f);
    CHECK(!plan.beside && plan.column.Width() == 0.0f);
    CHECK_NEAR(plan.map.Width(), 372.0, 0.01);
    CHECK_NEAR(plan.map.Height(), 372.0, 0.01);
    CHECK_NEAR(plan.map.left, 114.0, 0.01);
    // A tab that is higher than wide: the width decides.
    plan = fl::PlanMap(300.0f, 800.0f, true, 48.0f, 12.0f, 200.0f);
    CHECK(!plan.beside && plan.map.left == 0.0f && plan.map.top == 0.0f);
    CHECK_NEAR(plan.map.Width(), 300.0, 0.01);
    CHECK_NEAR(plan.map.Height(), 300.0, 0.01);
}

TEST(starmap_without_the_picture_the_map_takes_all_there_is)
{
    const fl::MapPlan plan = fl::PlanMap(700.0f, 420.0f, false, 48.0f, 12.0f, 200.0f);
    CHECK(!plan.beside && plan.map.left == 0.0f && plan.map.top == 0.0f);
    CHECK_NEAR(plan.map.Width(), 700.0, 0.01);
    CHECK_NEAR(plan.map.Height(), 372.0, 0.01);
    // And the systems are fitted to it, whatever part of the grid they are in.
    const std::vector<fl::DrawPoint> points = fl::PlaceSystems(Mini(), plan.map, 10.0f);
    CHECK(points.size() == 5 && points[0].x == 0.0f && points[4].x == 700.0f);
}

TEST(starmap_a_tab_without_room_has_a_map_without_size)
{
    for (const bool square : {true, false})
        for (const float side : {-5.0f, 0.0f, 20.0f}) {
            const fl::MapPlan plan = fl::PlanMap(side, side, square, 48.0f, 12.0f, 200.0f);
            CHECK(!plan.beside && plan.map.Width() >= 0.0f && plan.map.Height() >= 0.0f);
            CHECK(std::isfinite(plan.map.left) && std::isfinite(plan.map.right));
        }
}

TEST(starmap_on_the_picture_a_system_stands_in_the_middle_of_its_cell)
{
    const fl::DrawBox square{100.0f, 50.0f, 420.0f, 370.0f};  // cells of 20
    const std::vector<fl::DrawPoint> points = fl::PlaceOnGrid(At({{0, 0}, {15, 14}, {7, 8}, {15, 15}}), square, 6.0f);
    CHECK_EQ(points.size(), size_t(4));
    if (points.size() != 4)
        return;
    CHECK_NEAR(points[0].x, 110.0, 0.01);
    CHECK_NEAR(points[0].y, 60.0, 0.01);
    CHECK_NEAR(points[1].x, 410.0, 0.01);
    CHECK_NEAR(points[1].y, 340.0, 0.01);
    CHECK_NEAR(points[2].x, 250.0, 0.01);
    CHECK_NEAR(points[2].y, 220.0, 0.01);
    CHECK_NEAR(points[3].y, 360.0, 0.01);
    // One system alone stands there too: nothing is fitted to what there is.
    const std::vector<fl::DrawPoint> alone = fl::PlaceOnGrid(At({{7, 8}}), square, 6.0f);
    CHECK(alone.size() == 1 && std::fabs(alone[0].x - 250.0f) < 0.01f && std::fabs(alone[0].y - 220.0f) < 0.01f);
}

TEST(starmap_odd_places_on_the_picture_are_survived)
{
    const double inf = std::numeric_limits<double>::infinity(), nan = std::numeric_limits<double>::quiet_NaN();
    const fl::Universe odd = At({{nan, 1}, {inf, -inf}, {1e300, -1e300}, {40, 4}, {-5, 2}, {3, 3}, {3, 3}, {3, 3}});
    const fl::DrawBox square{0.0f, 0.0f, 320.0f, 320.0f};
    const std::vector<fl::DrawPoint> points = fl::PlaceOnGrid(odd, square, 12.0f);
    CHECK_EQ(points.size(), size_t(8));
    for (size_t i = 0; i < points.size(); ++i) {
        CHECK(Inside(points[i], square));
        for (size_t k = i + 1; k < points.size() && i >= 5; ++k)
            CHECK(Distance(points[i], points[k]) >= 11.99);  // those that share a cell can be told apart
    }
    CHECK(fl::PlaceOnGrid(fl::Universe(), square, 12.0f).empty());
    for (const fl::DrawPoint& point : fl::PlaceOnGrid(odd, fl::DrawBox{5.0f, 5.0f, 5.0f, 5.0f}, 12.0f))
        CHECK(std::isfinite(point.x) && std::isfinite(point.y));
}

// --- the connections ---------------------------------------------------------------------------
TEST(starmap_the_two_directions_of_a_connection_are_one_line)
{
    // Gates Alpha-Beta and Beta-Gamma, holes Alpha-Gamma and Gamma-Delta, an airlock Delta-Epsilon.
    CHECK_EQ(Text(fl::MapLines(Mini(), nullptr, nullptr)), std::string("0-1 gate, 0-2 hole, 1-2 gate, 2-3 hole, 3-4 gate"));
}

TEST(starmap_only_known_connections_have_a_line)
{
    const fl::Universe universe = Mini();
    const fl::Known two = KnownFrom(universe, "two-systems.fl"), four = KnownFrom(universe, "four-systems.fl");
    CHECK_EQ(Text(fl::MapLines(universe, &two, nullptr)), std::string("0-1 gate"));
    CHECK_EQ(Text(fl::MapLines(universe, &four, nullptr)), std::string("0-1 gate, 1-2 gate, 2-3 hole"));
    const fl::Known none;  // lists of the wrong length: nothing is known
    CHECK_EQ(Text(fl::MapLines(universe, &none, nullptr)), std::string());
}

TEST(starmap_a_closed_connection_says_from_which_side)
{
    const fl::Universe universe = Mini();
    std::vector<char> closed(universe.jumps.size(), 0);
    for (size_t i = 0; i < universe.jumps.size(); ++i)
        closed[i] = universe.jumps[i].nickname == "Aa01_to_Cc01_hole";
    CHECK_EQ(Text(fl::MapLines(universe, nullptr, &closed)), std::string("0-1 gate, 0-2 hole x>, 1-2 gate, 2-3 hole, 3-4 gate"));
    for (size_t i = 0; i < universe.jumps.size(); ++i)
        closed[i] = universe.jumps[i].locked;
    CHECK_EQ(Text(fl::MapLines(universe, nullptr, &closed)), std::string("0-1 gate, 0-2 hole x> <x, 1-2 gate, 2-3 hole, 3-4 gate"));
    closed.pop_back();  // the wrong length: ignored
    CHECK_EQ(Text(fl::MapLines(universe, nullptr, &closed)), std::string("0-1 gate, 0-2 hole, 1-2 gate, 2-3 hole, 3-4 gate"));
}

TEST(starmap_a_gate_and_a_hole_between_the_same_systems_lie_side_by_side)
{
    fl::Universe universe = At({{0, 0}, {1, 1}, {2, 2}});
    Join(&universe, 1, 0, fl::JumpKind::Hole);
    Join(&universe, 0, 1, fl::JumpKind::Gate);
    Join(&universe, 0, 1, fl::JumpKind::Hole);
    Join(&universe, 1, 0, fl::JumpKind::Gate);
    Join(&universe, 2, 1, fl::JumpKind::Other);  // there is no way back
    Join(&universe, 1, 1, fl::JumpKind::Gate);   // leads nowhere: no line
    Join(&universe, 1, 7, fl::JumpKind::Gate);   // no such system
    Join(&universe, -1, 1, fl::JumpKind::Gate);
    CHECK_EQ(Text(fl::MapLines(universe, nullptr, nullptr)), std::string("0-1 gate 1/2, 0-1 hole 2/2, 1-2 other"));

    // Two holes the same way, one of them closed: there is still a way through.
    Join(&universe, 0, 1, fl::JumpKind::Hole);
    std::vector<char> closed(universe.jumps.size(), 0);
    closed[2] = 1;
    CHECK_EQ(Text(fl::MapLines(universe, nullptr, &closed)), std::string("0-1 gate 1/2, 0-1 hole 2/2, 1-2 other"));
    closed.back() = 1;
    CHECK_EQ(Text(fl::MapLines(universe, nullptr, &closed)), std::string("0-1 gate 1/2, 0-1 hole x> 2/2, 1-2 other"));
}

// --- the way of a route ------------------------------------------------------------------------
TEST(starmap_a_line_ends_short_of_its_systems_and_can_be_moved_aside_and_bent)
{
    const fl::DrawPoint a{100.0f, 100.0f}, b{200.0f, 100.0f};
    std::vector<fl::DrawPoint> path = fl::LinePath(a, b, 7.0f, 0.0f, 0.0f);
    CHECK_EQ(path.size(), size_t(2));
    if (path.size() == 2) {
        CHECK_NEAR(path[0].x, 107.0, 0.01);
        CHECK_NEAR(path[1].x, 193.0, 0.01);
        CHECK_NEAR(path[1].y, 100.0, 0.01);
    }
    path = fl::LinePath(a, b, 7.0f, 3.0f, 0.0f);
    CHECK(path.size() == 2 && std::fabs(path[0].y - path[1].y) < 0.01f && std::fabs(std::fabs(path[0].y - 100.0f) - 3.0f) < 0.01f);

    // Bent: the ends stay, the middle moves, to the side that `aside` goes to.
    path = fl::LinePath(a, b, 7.0f, 0.0f, 20.0f);
    CHECK(path.size() >= 9 && path.size() % 2 == 1);
    if (path.size() >= 9) {
        CHECK_NEAR(path.front().x, 107.0, 0.01);
        CHECK_NEAR(path.front().y, 100.0, 0.01);
        CHECK_NEAR(path.back().x, 193.0, 0.01);
        CHECK_NEAR(path[path.size() / 2].x, 150.0, 0.01);
        CHECK_NEAR(std::fabs(path[path.size() / 2].y - 100.0f), 20.0, 0.01);
        CHECK((path[path.size() / 2].y > 100.0f) == (fl::LinePath(a, b, 7.0f, 3.0f, 0.0f)[0].y > 100.0f));
    }

    // Two systems too close to end short of either, and two in the same place.
    path = fl::LinePath(a, {105.0f, 100.0f}, 7.0f, 0.0f, 0.0f);
    CHECK(path.size() == 2 && path[0].x == 100.0f && path[1].x == 105.0f);
    for (const fl::DrawPoint& point : fl::LinePath(a, a, 7.0f, 3.0f, 20.0f))
        CHECK(std::isfinite(point.x) && std::isfinite(point.y));
}

TEST(starmap_a_line_bows_around_a_system_it_does_not_lead_to)
{
    const auto line = [](int a, int b) { fl::MapLine made; made.a = a; made.b = b; return made; };
    const auto keeps = [](const std::vector<fl::DrawPoint>& points, const fl::MapLine& of, float bow, int from) {
        const std::vector<fl::DrawPoint> path = fl::LinePath(points[static_cast<size_t>(of.a)], points[static_cast<size_t>(of.b)], 0.0f, 0.0f, bow);
        double nearest = 1e9;
        for (size_t i = 1; i < path.size(); ++i)
            for (int part = 0; part <= 10; ++part)
                nearest = std::min(nearest, Distance({path[i - 1].x + (path[i].x - path[i - 1].x) * static_cast<float>(part) * 0.1f,
                                                      path[i - 1].y + (path[i].y - path[i - 1].y) * static_cast<float>(part) * 0.1f}, points[static_cast<size_t>(from)]));
        return nearest;
    };
    // Three in a row: only the line between the outer two has to bend.
    std::vector<fl::DrawPoint> points{{100.0f, 100.0f}, {200.0f, 100.0f}, {300.0f, 100.0f}};
    std::vector<fl::MapLine> lines{line(0, 1), line(0, 2), line(1, 2)};
    std::vector<float> bows = fl::BowLines(points, lines, 8.0f, 14.0f);
    CHECK(bows.size() == 3 && bows[0] == 0.0f && bows[1] != 0.0f && bows[2] == 0.0f);
    if (bows.size() == 3)
        CHECK(keeps(points, lines[1], bows[1], 1) >= 8.0);

    // Another one lies where the line would bend to: it bends to the other side.
    points.push_back({200.0f, 100.0f + bows[1]});
    points.push_back({200.0f, 100.0f + bows[1] * 2.0f});
    std::vector<float> other = fl::BowLines(points, lines, 8.0f, 14.0f);
    CHECK_EQ(other.size(), size_t(3));
    if (other.size() == 3)
        for (int system : {1, 3, 4})
            CHECK(keeps(points, lines[1], other[1], system) >= 8.0);

    // Nothing in the way; a system beyond the end is not in the way either.
    points = {{100.0f, 100.0f}, {200.0f, 100.0f}, {230.0f, 100.0f}, {150.0f, 120.0f}};
    bows = fl::BowLines(points, {line(0, 1)}, 8.0f, 14.0f);
    CHECK(bows.size() == 1 && bows[0] == 0.0f);

    // Lines that name systems there are not, and a line of no length.
    bows = fl::BowLines({{1.0f, 1.0f}, {1.0f, 1.0f}, {1.0f, 1.0f}}, {line(0, 7), line(-1, 1), line(0, 1)}, 8.0f, 14.0f);
    CHECK_EQ(bows.size(), size_t(3));
    for (const float bow : bows)
        CHECK(std::isfinite(bow));
}

TEST(starmap_who_takes_gates_alone_goes_through_a_closed_one_whatever_is_beside_it)
{
    fl::Universe universe = At({{0, 0}, {1, 0}, {2, 0}});
    Join(&universe, 0, 1, fl::JumpKind::Gate);  // closed
    Join(&universe, 1, 0, fl::JumpKind::Gate);
    Join(&universe, 0, 1, fl::JumpKind::Hole);  // open
    Join(&universe, 1, 0, fl::JumpKind::Hole);
    Join(&universe, 1, 2, fl::JumpKind::Hole);  // open, and there is no gate
    std::vector<char> closed(universe.jumps.size(), 0);
    closed[0] = 1;
    CHECK(!fl::WayToDraw(universe, {0, 1}, 0, 1, nullptr, &closed).throughClosed);  // there is the hole
    CHECK(fl::WayToDraw(universe, {0, 1}, 0, 1, nullptr, &closed, true).throughClosed);
    CHECK(!fl::WayToDraw(universe, {1, 0}, 1, 0, nullptr, &closed, true).throughClosed);
    CHECK(!fl::WayToDraw(universe, {1, 2}, 1, 2, nullptr, &closed, true).throughClosed);
    closed.back() = 1;
    CHECK(fl::WayToDraw(universe, {1, 2}, 1, 2, nullptr, &closed, true).throughClosed);
}

TEST(starmap_the_way_avoids_what_is_closed_as_long_as_it_can)
{
    const fl::Universe universe = Mini();
    std::vector<char> closed(universe.jumps.size(), 0);
    CHECK_EQ(Text(fl::FindMapWay(universe, 0, 3, nullptr, nullptr).systems), std::string("0 2 3"));
    CHECK_EQ(Text(fl::FindMapWay(universe, 0, 3, nullptr, &closed).systems), std::string("0 2 3"));
    for (size_t i = 0; i < universe.jumps.size(); ++i)
        closed[i] = universe.jumps[i].nickname == "Aa01_to_Cc01_hole";
    fl::MapWay way = fl::FindMapWay(universe, 0, 3, nullptr, &closed);
    CHECK_EQ(Text(way.systems), std::string("0 1 2 3"));
    CHECK(!way.throughClosed);

    for (size_t i = 0; i < universe.jumps.size(); ++i)
        closed[i] = closed[i] || universe.jumps[i].nickname == "Aa01_to_Bb01";
    way = fl::FindMapWay(universe, 0, 3, nullptr, &closed);
    CHECK_EQ(Text(way.systems), std::string("0 2 3"));
    CHECK(way.throughClosed);
}

TEST(starmap_the_way_keeps_to_what_is_known)
{
    const fl::Universe universe = Mini();
    const fl::Known two = KnownFrom(universe, "two-systems.fl"), four = KnownFrom(universe, "four-systems.fl");
    CHECK_EQ(Text(fl::FindMapWay(universe, 0, 3, &four, nullptr).systems), std::string("0 1 2 3"));  // the hole Alpha-Gamma was never found
    CHECK(fl::FindMapWay(universe, 0, 3, &two, nullptr).systems.empty());
    CHECK(!fl::FindMapWay(universe, 0, 3, &two, nullptr).throughClosed);
    CHECK_EQ(Text(fl::FindMapWay(universe, 1, 1, &two, nullptr).systems), std::string("1"));
    CHECK(fl::FindMapWay(universe, -1, 3, nullptr, nullptr).systems.empty());
    CHECK(fl::FindMapWay(universe, 0, 99, nullptr, nullptr).systems.empty());
}

TEST(starmap_the_way_that_was_handed_over_is_the_one_drawn)
{
    const fl::Universe universe = Mini();
    // Alpha to Gamma: the map would take the hole; Trade Routes, told to use gates only, goes by Beta.
    fl::MapWay way = fl::WayToDraw(universe, {0, 1, 2}, 0, 2, nullptr, nullptr);
    CHECK(way.systems == std::vector<int>({0, 1, 2}) && !way.throughClosed);
    CHECK(fl::WayToDraw(universe, {}, 0, 2, nullptr, nullptr).systems == std::vector<int>({0, 2}));  // none given: found
    CHECK(fl::WayToDraw(universe, {1}, 1, 1, nullptr, nullptr).systems == std::vector<int>({1}));     // both bases in one system

    // One that belongs to another pair of systems, or names systems there are not, is not drawn.
    CHECK(fl::WayToDraw(universe, {1, 2}, 0, 2, nullptr, nullptr).systems == std::vector<int>({0, 2}));
    CHECK(fl::WayToDraw(universe, {0, 1}, 0, 2, nullptr, nullptr).systems == std::vector<int>({0, 2}));
    CHECK(fl::WayToDraw(universe, {0, 77, 2}, 0, 2, nullptr, nullptr).systems == std::vector<int>({0, 2}));
    CHECK(fl::WayToDraw(universe, {0, -1, 2}, 0, 2, nullptr, nullptr).systems == std::vector<int>({0, 2}));

    // Trade Routes may be told not to avoid what is closed: the way stays, and it says so.
    std::vector<char> closed(universe.jumps.size(), 0);
    for (size_t i = 0; i < universe.jumps.size(); ++i)
        closed[i] = universe.jumps[i].nickname == "Aa01_to_Cc01_hole";
    way = fl::WayToDraw(universe, {0, 2, 3}, 0, 3, nullptr, &closed);
    CHECK(way.systems == std::vector<int>({0, 2, 3}) && way.throughClosed);
    way = fl::WayToDraw(universe, {3, 2, 0}, 3, 0, nullptr, &closed);  // the way back is open
    CHECK(way.systems == std::vector<int>({3, 2, 0}) && !way.throughClosed);
}

// --- the names beside the systems ----------------------------------------------------------------
TEST(starmap_a_label_goes_to_the_right_if_it_can)
{
    const std::vector<fl::LabelSpot> spots = fl::PlaceLabels({{100.0f, 100.0f}}, {5.0f}, {{40.0f, 10.0f}}, {0}, {}, kArea);
    CHECK_EQ(spots.size(), size_t(1));
    if (spots.empty())
        return;
    CHECK(spots[0].shown);
    CHECK_NEAR(spots[0].at.x, 105.0, 0.01);
    CHECK_NEAR(spots[0].at.y, 95.0, 0.01);  // level with the point
}

TEST(starmap_a_label_stays_inside_the_area)
{
    // Close to each corner, and one that is wider than the area.
    const std::vector<fl::DrawPoint> points{{12.0f, 22.0f}, {408.0f, 22.0f}, {12.0f, 218.0f}, {408.0f, 218.0f}, {200.0f, 120.0f}};
    const std::vector<fl::LabelSize> sizes{{40.0f, 10.0f}, {40.0f, 10.0f}, {40.0f, 10.0f}, {40.0f, 10.0f}, {500.0f, 10.0f}};
    const std::vector<fl::LabelSpot> spots = fl::PlaceLabels(points, Fives(5), sizes, {0, 1, 2, 3, 4}, {}, kArea);
    CHECK_EQ(spots.size(), size_t(5));
    for (size_t i = 0; i < 4 && i < spots.size(); ++i) {
        const fl::DrawBox box = BoxOf(spots[i], sizes[i]);
        CHECK(spots[i].shown);
        CHECK(box.left >= kArea.left && box.right <= kArea.right && box.top >= kArea.top && box.bottom <= kArea.bottom);
    }
    CHECK(spots.size() == 5 && !spots[4].shown);
}

TEST(starmap_labels_cover_neither_each_other_nor_a_system)
{
    // A tight grid: not every name fits, but those that are shown can be read.
    std::vector<fl::DrawPoint> points;
    std::vector<fl::LabelSize> sizes;
    std::vector<int> order;
    for (int row = 0; row < 6; ++row)
        for (int column = 0; column < 8; ++column) {
            order.push_back(static_cast<int>(points.size()));
            points.push_back({30.0f + 50.0f * static_cast<float>(column), 40.0f + 30.0f * static_cast<float>(row)});
            sizes.push_back({static_cast<float>(30 + (row * 8 + column) * 7 % 40), 12.0f});
        }
    const std::vector<fl::LabelSpot> spots = fl::PlaceLabels(points, Fives(points.size()), sizes, order, {}, kArea);
    CHECK_EQ(spots.size(), points.size());
    size_t shown = 0;
    for (size_t i = 0; i < spots.size(); ++i) {
        if (!spots[i].shown)
            continue;
        ++shown;
        const fl::DrawBox box = BoxOf(spots[i], sizes[i]);
        for (size_t k = 0; k < spots.size(); ++k) {
            CHECK(k == i || !spots[k].shown || !Overlap(box, BoxOf(spots[k], sizes[k])));
            CHECK(!Overlap(box, {points[k].x - 4.9f, points[k].y - 4.9f, points[k].x + 4.9f, points[k].y + 4.9f}));
        }
    }
    CHECK(shown >= 24);
}

TEST(starmap_a_label_avoids_the_lines_if_it_can)
{
    // A line leaves to the right, so the name goes to another side.
    const std::vector<fl::DrawPoint> points{{100.0f, 100.0f}};
    const std::vector<fl::LabelSize> sizes{{40.0f, 10.0f}};
    std::vector<fl::LabelSpot> spots = fl::PlaceLabels(points, {5.0f}, sizes, {0}, {{{100.0f, 100.0f}, {300.0f, 100.0f}}}, kArea);
    CHECK(spots.size() == 1 && spots[0].shown);
    if (spots.size() == 1)
        CHECK(spots[0].at.y >= 100.0f || spots[0].at.y + 10.0f <= 100.0f || spots[0].at.x + 40.0f <= 100.0f);

    // At the left edge only the spots to the right are inside; the one below the line is the free one.
    spots = fl::PlaceLabels({{12.0f, 100.0f}}, {5.0f}, sizes, {0}, {{{12.0f, 100.0f}, {300.0f, 100.0f}}}, kArea);
    CHECK(spots.size() == 1 && spots[0].shown);
    if (spots.size() == 1)
        CHECK_NEAR(spots[0].at.y, 105.0, 0.01);

    // Lines everywhere: it is shown all the same.
    std::vector<fl::MapStroke> strokes;
    for (int i = 0; i < 40; ++i)
        strokes.push_back({{10.0f, 60.0f + 2.0f * static_cast<float>(i)}, {400.0f, 60.0f + 2.0f * static_cast<float>(i)}});
    spots = fl::PlaceLabels(points, {5.0f}, sizes, {0}, strokes, kArea);
    CHECK(spots.size() == 1 && spots[0].shown);
}

TEST(starmap_a_label_fits_between_the_lines_of_a_crossroads)
{
    // On the grid of the game's map most lines leave level or upright, a gate and a hole side by
    // side: what is free is the four corners between them, clear of both.
    const fl::DrawPoint p{200.0f, 120.0f};
    std::vector<fl::MapStroke> strokes;
    for (const float aside : {-2.5f, 2.5f}) {
        strokes.push_back({{20.0f, p.y + aside}, {400.0f, p.y + aside}});
        strokes.push_back({{p.x + aside, 30.0f}, {p.x + aside, 210.0f}});
    }
    const std::vector<fl::LabelSize> sizes{{40.0f, 16.0f}};
    const std::vector<fl::LabelSpot> spots = fl::PlaceLabels({p}, {7.0f}, sizes, {0}, strokes, kArea);
    CHECK(spots.size() == 1 && spots[0].shown);
    if (spots.size() != 1)
        return;
    const fl::DrawBox box = BoxOf(spots[0], sizes[0]);
    CHECK(box.top >= p.y + 4.5f || box.bottom <= p.y - 4.5f);
    CHECK(box.left >= p.x + 4.5f || box.right <= p.x - 4.5f);
    CHECK(box.left <= p.x + 15.0f && box.right >= p.x - 15.0f);  // and still beside its system
}

TEST(starmap_a_label_near_the_edge_slides_along_it)
{
    // A system at the left edge with the route close to its right: centred below it the name would
    // reach out of the map, and to its right it would lie on the route. Moved in it does neither.
    const fl::DrawPoint p{16.0f, 100.0f};
    const std::vector<fl::MapStroke> strokes{{{56.0f, 30.0f}, {56.0f, 210.0f}, 5}};
    const std::vector<fl::LabelSize> sizes{{40.0f, 10.0f}};
    const std::vector<fl::LabelSpot> spots = fl::PlaceLabels({p}, {5.0f}, sizes, {0}, strokes, kArea);
    CHECK(spots.size() == 1 && spots[0].shown);
    if (spots.size() != 1)
        return;
    const fl::DrawBox box = BoxOf(spots[0], sizes[0]);
    CHECK(box.right < 55.0f && box.left >= kArea.left);
    CHECK(box.left <= p.x && box.right >= p.x);  // still below or above its system
}

TEST(starmap_a_label_would_rather_cover_two_lines_than_the_route)
{
    // At the left edge, in a strip just high enough for the name: only its right side has room, on
    // the line, or it goes above or below the system, on the route.
    const fl::DrawBox strip{0.0f, 80.0f, 60.0f, 120.0f};
    const fl::DrawPoint p{6.0f, 100.0f};
    std::vector<fl::MapStroke> strokes{{{6.0f, 100.0f}, {200.0f, 98.0f}}, {{6.0f, 100.0f}, {200.0f, 102.0f}}};
    for (const float y : {86.0f, 114.0f})
        strokes.push_back({{0.0f, y}, {200.0f, y}, 1});
    const std::vector<fl::LabelSize> sizes{{40.0f, 10.0f}};
    std::vector<fl::LabelSpot> spots = fl::PlaceLabels({p}, {5.0f}, sizes, {0}, strokes, strip);
    CHECK(spots.size() == 1 && spots[0].shown && std::fabs(spots[0].at.y - 95.0f) > 5.0f);  // one line is better than two
    strokes[2].weight = strokes[3].weight = 4;
    spots = fl::PlaceLabels({p}, {5.0f}, sizes, {0}, strokes, strip);
    CHECK(spots.size() == 1 && spots[0].shown && std::fabs(spots[0].at.y - 95.0f) < 0.01f);  // but two are better than the route
}

TEST(starmap_the_first_in_the_order_gets_its_label_and_odd_input_is_passed_over)
{
    // Two systems next to each other in an area with room for one name.
    const fl::DrawBox small{0.0f, 0.0f, 60.0f, 14.0f};
    const std::vector<fl::DrawPoint> points{{6.0f, 7.0f}, {54.0f, 7.0f}};
    const std::vector<fl::LabelSize> sizes{{30.0f, 10.0f}, {30.0f, 10.0f}};
    std::vector<fl::LabelSpot> spots = fl::PlaceLabels(points, Fives(2), sizes, {1, 0}, {}, small);
    CHECK(spots.size() == 2 && spots[1].shown && !spots[0].shown);
    spots = fl::PlaceLabels(points, Fives(2), sizes, {0, 1}, {}, small);
    CHECK(spots.size() == 2 && spots[0].shown && !spots[1].shown);

    spots = fl::PlaceLabels(points, Fives(1), {{30.0f, 10.0f}}, {7, -1, 1, 0, 0}, {}, small);  // fewer sizes and rooms than points
    CHECK(spots.size() == 2 && spots[0].shown && !spots[1].shown);
    spots = fl::PlaceLabels(points, Fives(2), {{0.0f, 10.0f}, {30.0f, 10.0f}}, {0, 1}, {}, small);  // the first has no label
    CHECK(spots.size() == 2 && !spots[0].shown && spots[1].shown);
    CHECK(fl::PlaceLabels({}, {}, {}, {0}, {}, small).empty());
}

TEST(starmap_a_wider_mark_pushes_its_label_out)
{
    const std::vector<fl::LabelSpot> spots = fl::PlaceLabels({{100.0f, 100.0f}, {150.0f, 100.0f}}, {12.0f, 3.0f}, {{30.0f, 10.0f}, {30.0f, 10.0f}},
                                                             {0, 1}, {}, kArea);
    CHECK(spots.size() == 2 && spots[0].shown && spots[1].shown);
    if (spots.size() != 2)
        return;
    CHECK_NEAR(spots[0].at.x, 112.0, 0.01);
    CHECK_NEAR(spots[1].at.x, 153.0, 0.01);
}

// --- the credits chart ---------------------------------------------------------------------------
TEST(chart_runs_from_nothing_to_the_longest_time_played)
{
    const fl::CreditsChart chart = fl::MakeCreditsChart({{0.0, 500.0, 0}, {3600.0, 7000.0, 1}, {4 * 3600.0, 14000.0, 2}}, kArea, 5, 4);
    CHECK_EQ(chart.points.size(), size_t(3));
    CHECK_EQ(chart.seconds, 4 * 3600.0);
    CHECK_EQ(chart.secondsStep, 3600.0);
    CHECK_EQ(chart.credits, 15000.0);  // a round number above the highest
    CHECK_EQ(chart.creditsStep, 5000.0);
    if (chart.points.size() != 3)
        return;
    CHECK_NEAR(chart.points[0].x, 10.0, 0.01);
    CHECK_NEAR(chart.points[0].y, 220.0 - 200.0 * 500.0 / 15000.0, 0.01);
    CHECK_NEAR(chart.points[1].x, 110.0, 0.01);
    CHECK_NEAR(chart.points[2].x, 410.0, 0.01);
    CHECK_NEAR(chart.points[2].y, 220.0 - 200.0 * 14000.0 / 15000.0, 0.01);
}

TEST(chart_makes_sense_with_one_save_or_none)
{
    const fl::CreditsChart one = fl::MakeCreditsChart({{900.0, 500.0, 3}}, kArea, 5, 4);
    CHECK_EQ(one.points.size(), size_t(1));
    CHECK_EQ(one.seconds, 900.0);
    CHECK_EQ(one.secondsStep, 300.0);  // every five minutes
    CHECK_EQ(one.credits, 600.0);
    CHECK(one.levelUps.empty());  // where a career starts is no step up
    if (!one.points.empty()) {
        CHECK_NEAR(one.points[0].x, 410.0, 0.01);
        CHECK_NEAR(one.points[0].y, 220.0 - 200.0 * 500.0 / 600.0, 0.01);
    }
    const fl::CreditsChart none = fl::MakeCreditsChart({}, kArea, 5, 4);
    CHECK(none.points.empty() && none.levelUps.empty());
    CHECK(none.seconds > 0.0 && none.secondsStep > 0.0 && none.credits > 0.0 && none.creditsStep > 0.0);
}

TEST(chart_of_saves_with_the_same_time_played)
{
    // A save made by hand right after the game's own: the same time, more or less money.
    const fl::CreditsChart chart = fl::MakeCreditsChart({{1000.0, 100.0, 1}, {1000.0, 900.0, 1}, {2000.0, 900.0, 1}}, kArea, 5, 4);
    CHECK_EQ(chart.points.size(), size_t(3));
    if (chart.points.size() == 3) {
        CHECK_EQ(chart.points[0].x, chart.points[1].x);
        CHECK(chart.points[0].y > chart.points[1].y);
    }
    // Every one of them at no time at all, and without a credit.
    const fl::CreditsChart still = fl::MakeCreditsChart({{0.0, 0.0, 0}, {0.0, 0.0, 0}}, kArea, 5, 4);
    CHECK(still.seconds > 0.0 && still.credits > 0.0);
    for (const fl::DrawPoint& point : still.points) {
        CHECK_NEAR(point.x, 10.0, 0.01);
        CHECK_NEAR(point.y, 220.0, 0.01);
    }
}

TEST(chart_marks_where_the_level_went_up)
{
    // Down again after an older save was loaded: that is no step up until the old best is passed.
    const fl::CreditsChart chart =
        fl::MakeCreditsChart({{10.0, 0.0, 1}, {20.0, 0.0, 1}, {30.0, 0.0, 3}, {40.0, 0.0, 2}, {50.0, 0.0, 3}, {60.0, 0.0, 4}}, kArea, 5, 4);
    CHECK_EQ(chart.levelUps.size(), size_t(2));
    if (chart.levelUps.size() == 2) {
        CHECK_EQ(chart.levelUps[0].save, 2);
        CHECK_EQ(chart.levelUps[0].level, 3);
        CHECK_EQ(chart.levelUps[1].save, 5);
        CHECK_EQ(chart.levelUps[1].level, 4);
    }
}

TEST(chart_has_no_more_marks_than_there_is_room_for)
{
    for (const double seconds : {1.0, 59.0, 437.0, 1810.0, 5230.0, 30816.0, 86400.0 * 3.0, 3600.0 * 1500.0, 1e12})
        for (const double credits : {1.0, 9.0, 500.0, 14820.0, 999999.0, 1e9, 1e300})
            for (const int marks : {1, 4, 8}) {
                const fl::CreditsChart chart = fl::MakeCreditsChart({{seconds, credits, 0}}, kArea, marks, marks);
                CHECK(chart.secondsStep > 0.0 && chart.seconds / chart.secondsStep < marks + 1.0);
                CHECK(chart.creditsStep > 0.0 && chart.credits / chart.creditsStep < marks + 1.0);
                CHECK(chart.credits >= credits && chart.points.size() == 1 && Inside(chart.points[0], kArea));
            }
    // Whole hours or handy parts of one.
    CHECK_EQ(fl::MakeCreditsChart({{30816.0, 1.0, 0}}, kArea, 9, 4).secondsStep, 3600.0);
    CHECK_EQ(fl::MakeCreditsChart({{30816.0, 1.0, 0}}, kArea, 5, 4).secondsStep, 7200.0);
    CHECK_EQ(fl::MakeCreditsChart({{5400.0, 1.0, 0}}, kArea, 6, 4).secondsStep, 900.0);
    CHECK_EQ(fl::MakeCreditsChart({{1.0, 0.0, 0}}, kArea, 6, 4).creditsStep, 25.0);  // credits come whole: 0 to 100
}

TEST(chart_survives_odd_numbers)
{
    const double inf = std::numeric_limits<double>::infinity(), nan = std::numeric_limits<double>::quiet_NaN();
    const fl::CreditsChart chart = fl::MakeCreditsChart({{nan, inf, 0}, {-5.0, -100.0, -3}, {100.0, nan, 2147483647}}, kArea, 0, -1);
    CHECK_EQ(chart.points.size(), size_t(3));
    for (const fl::DrawPoint& point : chart.points)
        CHECK(Inside(point, kArea));
    for (const fl::DrawPoint& point : fl::MakeCreditsChart({{1.0, 1.0, 0}}, fl::DrawBox{}, 5, 4).points)
        CHECK(std::isfinite(point.x) && std::isfinite(point.y));
}

// --- a real install ------------------------------------------------------------------------------
TEST(full_data_starmap_places_every_system)
{
    const fl::Index* index = fulldata::Install();
    if (index == nullptr)
        return;
    const fl::DrawBox area{0.0f, 0.0f, 1400.0f, 700.0f};
    const std::vector<fl::DrawPoint> points = fl::PlaceSystems(index->universe, area, 20.0f);
    CHECK_EQ(points.size(), index->universe.systems.size());
    double nearest = 1e9;
    for (size_t i = 0; i < points.size(); ++i) {
        CHECK(Inside(points[i], area));
        for (size_t k = i + 1; k < points.size(); ++k)
            nearest = std::min(nearest, Distance(points[i], points[k]));
    }
    CHECK(nearest >= 20.0);

    // On the game's own picture every system of the install has a cell of the grid to itself.
    const fl::DrawBox square{0.0f, 0.0f, 800.0f, 800.0f};
    const std::vector<fl::DrawPoint> cells = fl::PlaceOnGrid(index->universe, square, 20.0f);
    CHECK_EQ(cells.size(), points.size());
    for (size_t i = 0; i < cells.size(); ++i) {
        CHECK_NEAR(cells[i].x, (index->universe.systems[i].mapX + 0.5) * 50.0, 0.01);
        CHECK_NEAR(cells[i].y, (index->universe.systems[i].mapY + 0.5) * 50.0, 0.01);
        for (size_t k = i + 1; k < cells.size(); ++k)
            CHECK(Distance(cells[i], cells[k]) >= 49.9);
    }

    // Every connection of the index is on a line, but for two jump holes of New York that lead to
    // each other (Li01a_to_Li01b_hole and back): from a system to itself there is nothing to draw.
    const std::vector<fl::MapLine> lines = fl::MapLines(index->universe, nullptr, nullptr);
    size_t gates = 0, holes = 0, sideBySide = 0;
    for (const fl::MapLine& line : lines) {
        gates += line.kind == fl::JumpKind::Gate;
        holes += line.kind == fl::JumpKind::Hole;
        sideBySide += line.lanes > 1;
    }
    for (const fl::Jump& jump : index->universe.jumps)
        CHECK(jump.from == jump.to || std::any_of(lines.begin(), lines.end(), [&jump](const fl::MapLine& line) {
            return line.kind == jump.kind && line.a == std::min(jump.from, jump.to) && line.b == std::max(jump.from, jump.to);
        }));
    // On the game's own picture there is always a way around the systems a line does not lead to:
    // with the window's own measures (map_tab.cpp), and the sizes the map has on a small screen, on
    // ordinary ones and on a large one. Every piece of a line counts, not only the points it bends at.
    size_t bent = 0;
    const struct { float side, unit; } maps[] = {{422.0f, 1.0f}, {437.0f, 1.0f}, {600.0f, 1.0f}, {809.0f, 1600.0f / 1080.0f}, {1000.0f, 1.0f}};
    for (const auto& map : maps) {
        const float u = map.unit;
        std::vector<fl::DrawPoint> spots = fl::PlaceOnGrid(index->universe, {0.0f, 0.0f, map.side, map.side}, 14.0f * u);
        for (fl::DrawPoint& spot : spots)
            spot = {std::floor(spot.x) + 0.5f, std::floor(spot.y) + 0.5f};
        const std::vector<float> bends = fl::BowLines(spots, lines, 8.0f * u, 14.0f * u);
        CHECK_EQ(bends.size(), lines.size());
        double closest = 1e9;
        size_t tooNear = 0;
        for (size_t i = 0; i < lines.size() && i < bends.size(); ++i) {
            const float aside = (static_cast<float>(lines[i].lane) - static_cast<float>(lines[i].lanes - 1) * 0.5f) * 5.0f * u;
            const std::vector<fl::DrawPoint> path =
                fl::LinePath(spots[static_cast<size_t>(lines[i].a)], spots[static_cast<size_t>(lines[i].b)], 7.0f * u, aside, bends[i]);
            double passes = 1e9;
            for (size_t k = 0; k < spots.size(); ++k)
                for (size_t part = 1; part < path.size() && static_cast<int>(k) != lines[i].a && static_cast<int>(k) != lines[i].b; ++part)
                    passes = std::min(passes, FromStroke(spots[k], path[part - 1], path[part]));
            tooNear += passes < 8.0 * u;  // what is asked for: a system's dot, and as much again around it
            closest = std::min(closest, passes);
            bent += bends[i] != 0.0f;
        }
        std::printf("    on the grid, %.0f wide: %zu of %zu lines come too near a system they do not lead to; the nearest passes at %.1f of %.1f asked for\n", map.side,
                    tooNear, lines.size(), closest, 8.0 * u);
        CHECK_EQ(tooNear, size_t(0));
    }
    CHECK(bent > 0);
    std::printf("    %zu systems, the nearest two %.0f apart on 1400 x 700; %zu lines (%zu gates, %zu holes), %zu of them side by side\n",
                points.size(), nearest, lines.size(), gates, holes, sideBySide);
}
