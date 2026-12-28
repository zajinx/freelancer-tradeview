// What is left out where there is not room for everything, and in which order. Numbers alone: nothing here
// draws or measures.
#pragma once

#include <vector>

namespace tv::ui {

// The same thing said in several lengths, the longest first: the first of them that is no wider than `room`.
// -1 if none is.
int StepThatFits(const std::vector<float>& widths, float room);

// How many of these stand side by side in `room`, taken from the front, with `between` from one to the next.
int PiecesThatFit(const std::vector<float>& widths, float between, float room);

// A column of a table, for FitColumns. Widths are of what is in it, without the table's own padding.
struct FitColumn {
    float usual = 0.0f;   // as wide as it is where there is room: pixels or, if it `shares`, its share of what those leave
    float needs = 0.0f;   // the widest thing in it, its header included
    bool shares = false;  // a name: it is not to be cut
    int goes = 0;         // left out for the sake of the names: those with 1 first, then those with 2...; 0: never
};

struct ColumnFit {
    bool usual = true;           // every column is there, as wide as it is anywhere
    std::vector<char> shown;     // one for each column
    std::vector<float> widths;   // likewise: pixels, or the share
    bool fits = true;            // no name is cut
    bool operator==(const ColumnFit& other) const { return usual == other.usual && shown == other.shown && widths == other.widths && fits == other.fits; }
};

// Shares `room` out among the columns of a table; every column that is there takes `padding` besides. As
// long as that cuts no name, all are as wide as usual. Then the names get what they need, at the cost of each other's
// spare room; then the other columns get no more than they need; then columns are left out, those that go first first,
// up to and including `mostGoes`. Where the names are cut even so (`fits` is false), nothing is left that could go,
// and they are cut alike.
ColumnFit FitColumns(const std::vector<FitColumn>& columns, float room, float padding, int mostGoes);

}  // namespace tv::ui
