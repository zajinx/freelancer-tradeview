#include "fit.h"

#include <algorithm>
#include <climits>

namespace tv::ui {

int StepThatFits(const std::vector<float>& widths, float room)
{
    for (size_t i = 0; i < widths.size(); ++i)
        if (widths[i] <= room)
            return static_cast<int>(i);
    return -1;
}

int PiecesThatFit(const std::vector<float>& widths, float between, float room)
{
    float taken = 0.0f;
    for (size_t i = 0; i < widths.size(); ++i) {
        taken += (i > 0 ? between : 0.0f) + widths[i];
        if (taken > room)
            return static_cast<int>(i);
    }
    return static_cast<int>(widths.size());
}

namespace {

constexpr float kHair = 0.01f;  // what adding up may be off by

// Tries it with the columns that are there now; `tight`: those that are no names get no more than they need.
bool Try(const std::vector<FitColumn>& columns, float room, float padding, bool tight, ColumnFit* fit)
{
    float left = room, shares = 0.0f, needed = 0.0f;
    int names = 0;
    for (size_t i = 0; i < columns.size(); ++i) {
        const FitColumn& column = columns[i];
        if (!column.shares)
            fit->widths[i] = tight ? column.needs : std::max(column.usual, column.needs);
        if (!fit->shown[i])
            continue;
        left -= padding;
        if (column.shares) {
            shares += column.usual;
            needed += column.needs;
            ++names;
        } else {
            left -= fit->widths[i];
        }
    }
    // In their usual shares, if that is enough for each of them; else each what it needs, and the rest alike.
    bool enough = true;
    for (size_t i = 0; i < columns.size(); ++i)
        enough = enough && (!fit->shown[i] || !columns[i].shares || left * columns[i].usual / shares + kHair >= columns[i].needs);
    const float spare = names > 0 ? std::max(0.0f, left - needed) / static_cast<float>(names) : 0.0f;
    for (size_t i = 0; i < columns.size(); ++i)
        if (columns[i].shares)
            fit->widths[i] = enough ? columns[i].usual : std::max(1.0f, columns[i].needs + spare);
    return needed <= left + kHair;
}

}  // namespace

ColumnFit FitColumns(const std::vector<FitColumn>& columns, float room, float padding, int mostGoes)
{
    ColumnFit fit;
    fit.shown.assign(columns.size(), 1);
    fit.widths.assign(columns.size(), 0.0f);
    for (int gone = 0;;) {
        fit.fits = Try(columns, room, padding, false, &fit) || Try(columns, room, padding, true, &fit);
        int next = INT_MAX;
        for (const FitColumn& column : columns)
            if (column.goes > gone && column.goes <= mostGoes)
                next = std::min(next, column.goes);
        if (fit.fits || next == INT_MAX)
            break;
        gone = next;
        for (size_t i = 0; i < columns.size(); ++i)
            if (columns[i].goes == gone)
                fit.shown[i] = 0;
    }
    fit.usual = fit.fits;
    for (size_t i = 0; i < columns.size(); ++i)
        fit.usual = fit.usual && fit.shown[i] && fit.widths[i] == columns[i].usual;
    return fit;
}

}  // namespace tv::ui
