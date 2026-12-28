// The geometry of what the window draws by hand: the star map, and the credits chart of the
// pilot's log. No graphics in here: a rectangle and the data go in, points come out. Units are
// whatever the rectangle is in (pixels, in the window), with y growing downwards.
#pragma once

#include <vector>

#include "universe.h"

namespace fl {

struct DrawPoint {
    float x = 0.0f, y = 0.0f;
};

struct DrawBox {
    float left = 0.0f, top = 0.0f, right = 0.0f, bottom = 0.0f;
    float Width() const { return right - left; }
    float Height() const { return bottom - top; }
};

// --- the star map -------------------------------------------------------------------------------

// How a tab is shared out between the map and what is said about it. Both boxes are counted from
// the tab's top left corner.
struct MapPlan {
    DrawBox map;
    DrawBox column;       // beside the map, for what is said about it...
    bool beside = false;  // ...or, if this is false, there is none and that goes under the map
};

// `square`: the map is drawn on the game's own picture, which is one, so it is as large a square as
// fits and leaves a column free at its right. If that would be narrower than `least`, or the map
// is not a square, there is no column, and `under` is kept free below the map instead. `gap` goes
// between the map and the column.
MapPlan PlanMap(float width, float height, bool square, float under, float gap, float least);

// Where each system goes on the game's own picture of the sector, which fills `area`: that is a
// grid of 16 by 16 cells, and a system stands in the middle of its cell. This never depends on
// what has been visited. A place off the grid is moved to its edge; systems that share one are
// moved `apart` as in PlaceSystems.
constexpr int kMapCells = 16;
std::vector<DrawPoint> PlaceOnGrid(const Universe& universe, const DrawBox& area, float apart);

// Where each system goes, one point per Universe::systems, all inside `area`: their places on the
// game's navigation map, made as large as fits and centred. The two directions may be stretched
// differently, since the window is wider than the map, but one at most twice as much as the
// other. Systems that share a place are moved `apart` from each other, around it.
std::vector<DrawPoint> PlaceSystems(const Universe& universe, const DrawBox& area, float apart);

// A connection as the map draws it. The object that leads there and the one that leads back are
// one line; a jump gate and a jump hole between the same two systems are two, side by side.
struct MapLine {
    int a = -1, b = -1;        // the two systems; a < b
    JumpKind kind = JumpKind::Other;
    bool closedFromA = false;  // no way through from a to b: every object of this kind there is closed
    bool closedFromB = false;
    int lane = 0, lanes = 1;   // which of how many lines between these two systems this is
};

// By system, then gates before holes before anything else. `known` limits it to the connections
// the player knows (null for all). `closed` has one flag per Universe::jumps, as in JumpFilter;
// null, or a list of the wrong length: nothing is closed.
std::vector<MapLine> MapLines(const Universe& universe, const Known* known, const std::vector<char>* closed);

// Which lines have to be bent, so that none runs through a system it does not lead to: for each of
// `lines` how far its middle bows out to one side, 0 for a straight one. `clear` is how far a line
// keeps from such a system, `step` by how much more it is bent at every try, twice at most to
// either side; if that is not enough, the way that keeps farthest wins.
std::vector<float> BowLines(const std::vector<DrawPoint>& points, const std::vector<MapLine>& lines, float clear, float step);

// What a line is drawn through: from `a` to `b`, ending `shorter` short of both (not if they are
// too close for that), all of it `aside` to one side, and its middle `bow` further.
std::vector<DrawPoint> LinePath(DrawPoint a, DrawPoint b, float shorter, float aside, float bow);

// The systems passed through on the shortest way that uses no closed connection; if there is
// none, on the shortest way of all. Empty if there is no way through.
struct MapWay {
    std::vector<int> systems;    // both ends included
    bool throughClosed = false;  // it uses a closed connection, for want of any other way
};
MapWay FindMapWay(const Universe& universe, int from, int to, const Known* known, const std::vector<char>* closed);

// The way to draw for a picked route: `given` as it is, if it leads from the one system to the
// other (it was found under travel rules the map knows nothing of), else one found as above.
// `byGates`: it was found for somebody who takes jump gates alone, so where there is a gate it is
// the gate that has to be open, whatever else joins the two systems.
MapWay WayToDraw(const Universe& universe, const std::vector<int>& given, int from, int to, const Known* known, const std::vector<char>* closed,
                 bool byGates = false);

struct LabelSize {
    float width = 0.0f, height = 0.0f;  // width 0: this one has no label
};
struct LabelSpot {
    bool shown = false;  // false: there was no room for it (or it has no label)
    DrawPoint at;        // its top left corner
};
struct MapStroke {
    DrawPoint from, to;
    int weight = 1;  // for how many ordinary lines it counts where a label would lie on it
};

// Whether any of a stroke lies inside a box.
bool Crosses(const MapStroke& stroke, const DrawBox& box);

// Finds a spot beside its point for every label: right of it if possible, else on another side,
// inside `area`, on no other label and on no point (`room` has one entry per point: how far around
// it is kept free). Of several such spots the one crossed by the fewest strokes wins, each counted
// with its weight. Labels are placed in the order given, so the ones that matter most go first; an
// index that is out of range or comes up again is passed over, and what `order` leaves out gets no
// spot.
std::vector<LabelSpot> PlaceLabels(const std::vector<DrawPoint>& points, const std::vector<float>& room, const std::vector<LabelSize>& sizes,
                                   const std::vector<int>& order, const std::vector<MapStroke>& strokes, const DrawBox& area);

// --- the credits chart --------------------------------------------------------------------------

struct ChartSave {
    double seconds = 0.0;  // time played
    double credits = 0.0;
    int level = 0;
};

struct CreditsChart {
    std::vector<DrawPoint> points;  // one per save, in the order given
    // The axes: time from 0 at the left to the longest time played at the right, credits from 0
    // at the bottom to a round number at the top, with a mark every so many of each.
    double seconds = 0.0, secondsStep = 0.0;
    double credits = 0.0, creditsStep = 0.0;
    // Where a save has a higher level than every one before it.
    struct LevelUp {
        int save = -1;
        int level = 0;
    };
    std::vector<LevelUp> levelUps;
};

// The saves in the order they were played. At most `timeMarks` and `creditMarks` marks on the
// axes, the one at 0 not counted. Numbers that make no sense (negative, not a number) count as 0.
CreditsChart MakeCreditsChart(const std::vector<ChartSave>& saves, const DrawBox& area, int timeMarks, int creditMarks);

}  // namespace fl
