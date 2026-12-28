// c1-fable, for comparison only: fl::TraceLineage and fl::CanFollow as they were in build\work\base7 (0.5.0 before the
// review fixes), copied word for word from base7\src\fldata\lineage.cpp into a namespace of their own. Not product code.
#pragma once

#include <algorithm>
#include <tuple>

#include "fldata/lineage.h"

namespace base7 {
using namespace fl;
namespace {

bool HasAll(const std::unordered_set<uint32_t>& later, const std::unordered_set<uint32_t>& earlier)
{
    return later.size() >= earlier.size() &&
           std::all_of(earlier.begin(), earlier.end(), [&later](uint32_t what) { return later.count(what) != 0; });
}

// Each kind at least as many as before.
bool NoFewer(const std::vector<Snapshot::Tally>& later, const std::vector<Snapshot::Tally>& earlier)
{
    return std::all_of(earlier.begin(), earlier.end(), [&later](const Snapshot::Tally& before) {
        return std::any_of(later.begin(), later.end(),
                           [&before](const Snapshot::Tally& now) { return now.what == before.what && now.count >= before.count; });
    });
}

// Both lists are in ascending order.
bool MapHasAll(const std::vector<Snapshot::Mark>& later, const std::vector<Snapshot::Mark>& earlier)
{
    if (later.empty() || earlier.empty())
        return true;  // a save without a map says nothing about it
    return later.size() >= earlier.size() && std::includes(later.begin(), later.end(), earlier.begin(), earlier.end(),
                         [](const Snapshot::Mark& a, const Snapshot::Mark& b) { return a.what < b.what; });
}

long long Total(const std::vector<Snapshot::Tally>& tallies)
{
    long long total = 0;
    for (const Snapshot::Tally& tally : tallies)
        total += tally.count;
    return total;
}

// How much a pilot has seen and done. Between two snapshots of which one can follow the other,
// the difference is what happened in between, since none of it ever goes away.
long long SeenAndDone(const Snapshot& save, bool withMap)
{
    return static_cast<long long>(save.visited.systems.size() + save.visited.bases.size() + save.visited.holes.size() +
                                  (withMap ? save.map.size() : 0)) +
           Total(save.killsByShip) + Total(save.missionsDone) + Total(save.missionsFailed) + Total(save.missionsGivenUp) +
           std::max(save.pilot.missionNum, 0);
}

long long Growth(const Snapshot& earlier, const Snapshot& later)
{
    const bool maps = !earlier.map.empty() && !later.map.empty();
    return SeenAndDone(later, maps) - SeenAndDone(earlier, maps);
}

// Whether the save carries the title of a point of the story, which the game saves at once and by
// itself. 0 and 1 are no titles.
bool IsStorySave(const Snapshot& save) { return save.pilot.description > 1 && save.pilot.description != kAutoSaveTitle; }

bool SameMoment(const Snapshot& a, const Snapshot& b)
{
    return a.savedAt == b.savedAt && a.pilot.secondsPlayed == b.pilot.secondsPlayed;
}

}  // namespace

inline bool CanFollow7(const Snapshot& earlier, const Snapshot& later)
{
    // The quick ones first: this is asked of many pairs.
    if (later.pilot.secondsPlayed < earlier.pilot.secondsPlayed || later.savedAt < earlier.savedAt)
        return false;
    if (earlier.pilot.missionNum >= 0 && later.pilot.missionNum >= 0 && later.pilot.missionNum < earlier.pilot.missionNum)
        return false;
    if (!earlier.pilot.name.empty() && !later.pilot.name.empty() && earlier.pilot.name != later.pilot.name)
        return false;
    if (earlier.gameSeconds > 0.0 && later.gameSeconds > 0.0) {
        // Time played is kept in whole seconds, so the difference between the clocks wobbles by one.
        const double before = earlier.gameSeconds - earlier.pilot.secondsPlayed;
        const double now = later.gameSeconds - later.pilot.secondsPlayed;
        if (later.gameSeconds < earlier.gameSeconds || now < before - 2.0)
            return false;
    }
    return HasAll(later.visited.systems, earlier.visited.systems) && HasAll(later.visited.bases, earlier.visited.bases) &&
           HasAll(later.visited.holes, earlier.visited.holes) && NoFewer(later.killsByShip, earlier.killsByShip) &&
           NoFewer(later.missionsDone, earlier.missionsDone) && NoFewer(later.missionsFailed, earlier.missionsFailed) &&
           NoFewer(later.missionsGivenUp, earlier.missionsGivenUp) && MapHasAll(later.map, earlier.map);
}

inline Lineage TraceLineage(const std::vector<Snapshot>& snapshots)
{
    Lineage lineage;
    const int count = static_cast<int>(snapshots.size());
    lineage.parent.assign(snapshots.size(), -1);
    lineage.career.assign(snapshots.size(), -1);
    lineage.onLine.assign(snapshots.size(), 0);
    const auto save = [&snapshots](int i) -> const Snapshot& { return snapshots[static_cast<size_t>(i)]; };

    // Two orders, each with exactly one place for every snapshot: as they were made, and by time
    // played. Names and places in the list only settle ties.
    std::vector<int> made(snapshots.size());
    for (int i = 0; i < count; ++i)
        made[static_cast<size_t>(i)] = i;
    std::vector<int> played = made;
    const auto madeBefore = [&save](int a, int b) {
        const Snapshot &x = save(a), &y = save(b);
        return std::tie(x.savedAt, x.pilot.secondsPlayed, x.file, a) < std::tie(y.savedAt, y.pilot.secondsPlayed, y.file, b);
    };
    std::sort(made.begin(), made.end(), madeBefore);
    std::sort(played.begin(), played.end(), [&](int a, int b) {
        const double x = save(a).pilot.secondsPlayed, y = save(b).pilot.secondsPlayed;
        return x != y ? x < y : madeBefore(a, b);
    });
    std::vector<int> place(snapshots.size());
    for (int i = 0; i < count; ++i)
        place[static_cast<size_t>(played[static_cast<size_t>(i)])] = i;

    // Whether the line that ends in `end` already has the point of the story that `next` was saved at.
    const auto hasStorySave = [&](int end, const Snapshot& next) {
        for (int i = end; i >= 0; i = lineage.parent[static_cast<size_t>(i)])
            if (save(i).pilot.description == next.pilot.description && !SameMoment(save(i), next))
                return true;  // the same moment under another name is a copy, not a second time
        return false;
    };

    // A parent was made before its child, so by the time a child's turn comes the lines it could
    // join are known. The nearest in time played comes first; what leads up to a snapshot that can
    // be followed is no nearer than that one, so it need not be looked at.
    std::vector<int> passed(snapshots.size(), -1);  // for whom a snapshot was last passed over
    for (const int i : made) {
        long long least = 0;
        for (int at = place[static_cast<size_t>(i)] - 1; at >= 0; --at) {
            const int candidate = played[static_cast<size_t>(at)];
            if (passed[static_cast<size_t>(candidate)] == i || !CanFollow7(save(candidate), save(i)) ||
                (IsStorySave(save(i)) && hasStorySave(candidate, save(i))))
                continue;
            const long long growth = Growth(save(candidate), save(i));
            int& parent = lineage.parent[static_cast<size_t>(i)];
            if (parent < 0 || growth < least) {
                parent = candidate;
                least = growth;
            }
            for (int before = candidate; before >= 0; before = lineage.parent[static_cast<size_t>(before)])
                passed[static_cast<size_t>(before)] = i;
        }
        const int parent = lineage.parent[static_cast<size_t>(i)];
        if (parent >= 0) {
            lineage.career[static_cast<size_t>(i)] = lineage.career[static_cast<size_t>(parent)];
        } else {
            lineage.career[static_cast<size_t>(i)] = static_cast<int>(lineage.careers.size());
            lineage.careers.emplace_back();
        }
    }
    if (made.empty())
        return lineage;
    lineage.current = lineage.career[static_cast<size_t>(made.back())];

    // From every snapshot, on to whichever of its children leads to the one made last. Going
    // through them from the last made to the first, the first child met is that one.
    std::vector<int> next(snapshots.size(), -1);
    std::vector<int> last(snapshots.size(), -1);  // the one made last among those that come from it, itself included
    std::vector<int> rank(snapshots.size());
    for (int i = 0; i < count; ++i)
        rank[static_cast<size_t>(made[static_cast<size_t>(i)])] = i;
    for (auto it = made.rbegin(); it != made.rend(); ++it) {
        const size_t i = static_cast<size_t>(*it);
        if (last[i] < 0)
            last[i] = *it;
        const int parent = lineage.parent[i];
        if (parent < 0)
            continue;
        int& best = last[static_cast<size_t>(parent)];
        if (best < 0 || rank[static_cast<size_t>(last[i])] > rank[static_cast<size_t>(best)]) {
            best = last[i];
            next[static_cast<size_t>(parent)] = *it;
        }
    }

    // A career's line starts where it begins; every other child of a snapshot starts a branch.
    for (const int i : made) {
        const int parent = lineage.parent[static_cast<size_t>(i)];
        if (parent >= 0 && next[static_cast<size_t>(parent)] == i)
            continue;  // it is on the line, or the branch, of its parent
        std::vector<int> line;
        for (int at = i; at >= 0; at = next[static_cast<size_t>(at)])
            line.push_back(at);
        Lineage::Career& career = lineage.careers[static_cast<size_t>(lineage.career[static_cast<size_t>(i)])];
        if (parent < 0) {
            for (const int at : line)
                lineage.onLine[static_cast<size_t>(at)] = 1;
            career.line = std::move(line);
        } else {
            Lineage::Branch branch;
            branch.from = parent;
            branch.snapshots = std::move(line);
            career.branches.push_back(std::move(branch));
        }
    }
    return lineage;
}

}  // namespace base7
