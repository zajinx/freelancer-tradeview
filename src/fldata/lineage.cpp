#include "lineage.h"

#include <windows.h>

#include <algorithm>
#include <cmath>
#include <tuple>

namespace fl {
namespace {

constexpr int64_t kSecond = 10000000, kQuarter = 900 * kSecond, kHour = 3600 * kSecond;  // in the steps the times are kept in: 100 ns
constexpr uint64_t kLatest = uint64_t(1) << 62;                // no stamp counts as later than this one, some 14,000 years on

template <class List>
auto& Nth(List& list, int i)
{
    return list[static_cast<size_t>(i)];
}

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

}  // namespace

bool CanFollow(const Snapshot& earlier, const Snapshot& later)
{
    // The quick ones first: this is asked of many pairs.
    if (later.pilot.secondsPlayed < earlier.pilot.secondsPlayed)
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

Milestone MilestoneOf(const Snapshot& save)
{
    Milestone one;
    one.played = save.pilot.secondsPlayed;
    one.savedAt = save.savedAt;
    one.written = save.written;
    one.seen = static_cast<long long>(save.visited.systems.size() + save.visited.bases.size() + save.visited.holes.size()) + Total(save.killsByShip) +
               Total(save.missionsDone) + Total(save.missionsFailed) + Total(save.missionsGivenUp);
    one.marks = static_cast<int>(save.map.size());
    one.story = save.pilot.missionNum;
    if (save.pilot.description > 1 && save.pilot.description != kAutoSaveTitle)  // 0 and 1 are no titles
        one.title = save.pilot.description;
    return one;
}

// ------------------------------------------------------------------------------------------------
// When a save was made
// ------------------------------------------------------------------------------------------------

bool IsTheGamesOwn(uint64_t savedAt, uint64_t written)
{
    if (savedAt == 0 || written == 0 || savedAt > kLatest || written > kLatest)
        return false;
    const int64_t apart = static_cast<int64_t>(savedAt) - static_cast<int64_t>(written);
    const int64_t rest = ((apart % kQuarter) + kQuarter) % kQuarter;
    return apart >= -14 * kHour - 2 * kSecond && apart <= 14 * kHour + 2 * kSecond && (rest <= 2 * kSecond || rest >= kQuarter - 2 * kSecond);
}

// Only of a save whose file's date can be believed.
static int64_t QuartersAhead(const Milestone& one)
{
    return std::llround(static_cast<double>(static_cast<int64_t>(one.savedAt) - static_cast<int64_t>(one.written)) / static_cast<double>(kQuarter));
}

// What local time was ahead of the files' dates when that stamp was made: what it was at the nearest that is known.
int64_t Clock::QuartersAt(uint64_t savedAt) const
{
    const auto after = std::lower_bound(zones_.begin(), zones_.end(), Zone{savedAt, 0});
    if (after == zones_.begin())
        return zones_.empty() ? quarters_ : after->quarters;
    const auto before = after - 1;
    return after == zones_.end() || savedAt - before->savedAt <= after->savedAt - savedAt ? before->quarters : after->quarters;
}

void Clock::Set(Milestone* one)
{
    const bool own = IsTheGamesOwn(one->savedAt, one->written);
    if (own)
        one->made = static_cast<int64_t>(one->written) + offset_;
    else if (one->savedAt != 0)
        one->made = std::max<int64_t>(static_cast<int64_t>(std::min(one->savedAt, kLatest)) + (quarters_ - QuartersAt(one->savedAt)) * kQuarter, 1);
    else
        one->made = 0;
    // A stamp alone may be from a place where it is later than here.
    one->ahead = own ? one->written > now_ + 5 * 60 * kSecond : one->savedAt > now_ + 26 * kHour;
    if (one->witnessed) {
        one->made = one->ahead ? last_ + 1 : std::max(one->made, last_ + 1);
        last_ = one->made;
    } else if (!one->ahead) {
        last_ = std::max(last_, one->made);
    }
}

void Clock::SetAll(std::vector<Milestone>* all)
{
    FILETIME now;
    GetSystemTimeAsFileTime(&now);
    now_ = (static_cast<uint64_t>(now.dwHighDateTime) << 32) + now.dwLowDateTime;
    known_ = false;
    first_ = 0;
    offset_ = quarters_ = last_ = 0;
    zones_.clear();
    for (const Milestone& one : *all) {
        if (!IsTheGamesOwn(one.savedAt, one.written))
            continue;
        zones_.push_back({one.savedAt, QuartersAhead(one)});
        if (known_ && one.written >= first_)
            continue;
        known_ = true;
        first_ = one.written;
        offset_ = static_cast<int64_t>(one.savedAt) - static_cast<int64_t>(one.written);
        quarters_ = zones_.back().quarters;
    }
    std::stable_sort(zones_.begin(), zones_.end());
    std::vector<int> order(all->size());
    for (size_t i = 0; i < order.size(); ++i)
        order[i] = static_cast<int>(i);
    std::stable_sort(order.begin(), order.end(), [all](int a, int b) { return Nth(*all, a).order < Nth(*all, b).order; });
    for (const int i : order)
        Set(&Nth(*all, i));
}

bool Clock::Take(Milestone* next)
{
    if (IsTheGamesOwn(next->savedAt, next->written)) {
        const Zone here{next->savedAt, QuartersAhead(*next)};
        const auto after = std::upper_bound(zones_.begin(), zones_.end(), here);
        // Those beside it that have only a stamp may go by this one now. That changes nothing if it says what they went by.
        if (!known_ || next->written < first_ || (after != zones_.end() && after->quarters != here.quarters) ||
            (after != zones_.begin() && (after - 1)->quarters != here.quarters))
            return false;
        zones_.insert(after, here);
    }
    Set(next);
    return true;
}

// ------------------------------------------------------------------------------------------------
// Which save follows which
// ------------------------------------------------------------------------------------------------

namespace {

using Milestones = std::vector<Milestone>;

// How much was seen and done between two saves of which one can follow the other; none of it ever goes away.
long long Growth(const Milestone& earlier, const Milestone& later)
{
    return later.seen - earlier.seen + (earlier.marks != 0 && later.marks != 0 ? later.marks - earlier.marks : 0) + std::max(later.story, 0) -
           std::max(earlier.story, 0);
}

bool CertainlyAfter(const Milestone& a, const Milestone& b) { return a.witnessed && a.order > b.order; }
// By what there is to go by, `a` was made after `b`.
bool MadeAfter(const Milestone& a, const Milestone& b)
{
    return CertainlyAfter(a, b) || (!CertainlyAfter(b, a) && a.made > b.made);
}

// The best parent is the first in this order.
struct Candidate {
    long long growth = 0;
    double played = 0.0;
    int save = -1;
    bool operator<(const Candidate& better) const
    {
        return std::tie(better.growth, played, save) < std::tie(growth, better.played, better.save);
    }
};
Candidate AsCandidate(const Milestones& all, int save, int of) { return {Growth(Nth(all, save), Nth(all, of)), Nth(all, save).played, save}; }

double Seconds(int64_t from, int64_t to) { return static_cast<double>(to - from) / static_cast<double>(kSecond); }

// `other` is what `save` would follow if the clock did not say that it was made later; `from` is the best of those
// it can follow without that, or -1. Whether the clock is wrong about it (see FindParent in the header).
bool IsTheClockWrong(const Milestones& all, int save, int other, int from, const std::function<int(int)>& parentOf)
{
    constexpr double kSlack = 120.0;         // time played is kept in whole seconds, and a game takes a moment to load
    constexpr double kFlownOnce = 3600.0;
    constexpr long long kSeenOnce = 20;
    constexpr int64_t kLongAfter = 30 * 24 * kHour;

    const Milestone &here = Nth(all, save), &there = Nth(all, other);
    const double again = there.played - (from >= 0 ? Nth(all, from).played : 0.0);
    if (here.made > 0 && there.made > 0) {
        if (from >= 0 && Nth(all, from).made > 0 && Seconds(Nth(all, from).made, here.made) < here.played - Nth(all, from).played - kSlack)
            return true;
        if (Seconds(here.made, there.made) < again - kSlack)
            return true;
    }

    const long long left = Growth(there, here);
    if (from < 0) {
        // A new game may have been to the same places, and all of them. But then this one has seen much that it has not.
        const long long both = there.seen + (here.marks != 0 ? there.marks : 0) + std::max(there.story, 0);
        return again >= kFlownOnce && both >= kSeenOnce && left <= both / 2;
    }

    std::vector<char> led(all.size(), 0);  // from `from` to `other`
    int first = other;
    Nth(led, first) = 1;
    for (int at = parentOf(first); at != from; at = parentOf(at)) {
        if (at < 0 || Nth(led, at) != 0 || !MadeAfter(Nth(all, at), here))
            return false;  // it was not flown from there: another career, a new game most likely
        Nth(led, at) = 1;
        first = at;
    }
    if (Nth(all, first).ahead || (again >= kFlownOnce && Growth(Nth(all, from), here) - left >= kSeenOnce))
        return true;
    int64_t before = 0;
    for (size_t i = 0; i < all.size(); ++i) {
        if (led[i] != 0 || all[i].ahead)
            continue;
        if (all[i].made >= Nth(all, first).made)
            return false;
        before = std::max(before, all[i].made);
    }
    return Nth(all, first).made - before >= kLongAfter;
}

}  // namespace

bool PlayedBefore(const Milestones& all, int a, int b)
{
    const double x = Nth(all, a).played, y = Nth(all, b).played;
    return x != y ? x < y : a < b;
}

// A sum cannot have become less if none of its parts has.
bool MayFollow(const Milestones& all, int earlier, int later)
{
    const Milestone &a = Nth(all, earlier), &b = Nth(all, later);
    return PlayedBefore(all, earlier, later) && b.seen >= a.seen && (a.marks == 0 || b.marks == 0 || b.marks >= a.marks) &&
           (a.story < 0 || b.story < 0 || b.story >= a.story);
}

int FindParent(const Milestones& all, int save, const std::function<int(int)>& parentOf, const std::function<bool(int)>& follows)
{
    const Milestone& here = Nth(all, save);
    std::vector<Candidate> candidates;
    for (int i = 0; i < static_cast<int>(all.size()); ++i)
        if (i != save && MayFollow(all, i, save) && !CertainlyAfter(Nth(all, i), here))
            candidates.push_back(AsCandidate(all, i, save));
    std::make_heap(candidates.begin(), candidates.end());

    // Whether the line that ends in `end` already has the point of the story that this one was saved at. The
    // same moment under another name is a copy, not a second time.
    const auto hasTitle = [&](int end) {
        size_t steps = 0;
        for (int at = end; at >= 0 && steps <= all.size(); at = parentOf(at), ++steps)
            if (Nth(all, at).title == here.title && (Nth(all, at).savedAt != here.savedAt || Nth(all, at).played != here.played))
                return true;
        return false;
    };

    int madeAfter = -1;  // the best there is, if that is one the clock has after this one
    while (!candidates.empty()) {
        std::pop_heap(candidates.begin(), candidates.end());
        const int candidate = candidates.back().save;
        candidates.pop_back();
        const bool after = MadeAfter(Nth(all, candidate), here);
        if ((after && madeAfter >= 0) || (here.title != 0 && hasTitle(candidate)) || !follows(candidate))
            continue;
        if (!after)
            return madeAfter >= 0 && IsTheClockWrong(all, save, madeAfter, candidate, parentOf) ? madeAfter : candidate;
        madeAfter = candidate;
    }
    return madeAfter >= 0 && IsTheClockWrong(all, save, madeAfter, -1, parentOf) ? madeAfter : -1;
}

bool MayChangeParent(const Milestones& all, int save, int parent, int newcomer)
{
    if (parent >= 0 && MadeAfter(Nth(all, parent), Nth(all, save)))
        return true;  // the clock was found to be wrong there; what is new may say that it was not
    return MayFollow(all, newcomer, save) && (parent < 0 || AsCandidate(all, parent, save) < AsCandidate(all, newcomer, save));
}

bool WentByTheClock(const Milestones& all, int save, int parent, const std::vector<int>& moved)
{
    return std::any_of(moved.begin(), moved.end(), [&](int i) {
        return i != save && MayFollow(all, i, save) && MadeAfter(Nth(all, i), Nth(all, save)) &&
               (parent < 0 || i == parent || AsCandidate(all, parent, save) < AsCandidate(all, i, save));
    });
}

std::vector<char> AgainstTheClock(const Milestones& all, const std::vector<int>& parents)
{
    std::vector<char> against(parents.size(), 0);
    for (int i = 0; i < static_cast<int>(parents.size()); ++i) {
        const int parent = Nth(parents, i);
        Nth(against, i) = parent >= 0 && Nth(all, i).made > 0 && MadeAfter(Nth(all, parent), Nth(all, i));
    }
    return against;
}

// ------------------------------------------------------------------------------------------------
// What that comes to
// ------------------------------------------------------------------------------------------------

std::vector<int> OrderMade(const Milestones& all, const std::vector<char>& preferred)
{
    std::vector<int> order(all.size());
    for (size_t i = 0; i < order.size(); ++i)
        order[i] = static_cast<int>(i);
    // A date later than now says nothing about when it was.
    const auto known = [&all](int i) { return !Nth(all, i).ahead || Nth(all, i).witnessed; };
    const auto wanted = [&preferred](int i) { return !preferred.empty() && Nth(preferred, i) != 0; };
    std::sort(order.begin(), order.end(), [&](int a, int b) {
        return std::make_tuple(wanted(a), known(a), Nth(all, a).made, a) < std::make_tuple(wanted(b), known(b), Nth(all, b).made, b);
    });
    std::vector<int> place(all.size());
    for (size_t i = 0; i < order.size(); ++i)
        Nth(place, order[i]) = static_cast<int>(i);
    return place;
}

Lineage LineageOf(const std::vector<int>& parents, const std::vector<int>& made, const std::vector<char>& preferred)
{
    Lineage lineage;
    const int count = static_cast<int>(parents.size());
    lineage.parent = parents;
    lineage.career.assign(parents.size(), -1);
    lineage.onLine.assign(parents.size(), 0);
    lineage.againstClock.assign(parents.size(), 0);
    const auto place = [&made](int i) { return made.empty() ? i : Nth(made, i); };

    // How many come before each, itself counted. Going back from each for that also finds the parents that cannot be.
    constexpr int kOnTheWay = -1;
    std::vector<int> depth(parents.size(), 0);
    std::vector<int> way;
    for (int i = 0; i < count; ++i) {
        way.clear();
        int at = i;
        while (at >= 0 && Nth(depth, at) == 0) {
            Nth(depth, at) = kOnTheWay;
            way.push_back(at);
            int& parent = Nth(lineage.parent, at);
            if (parent < 0 || parent >= count)
                parent = -1;
            at = parent;
        }
        if (at >= 0 && Nth(depth, at) == kOnTheWay) {  // round to one of these again
            Nth(lineage.parent, way.back()) = -1;
            at = -1;
        }
        int before = at >= 0 ? Nth(depth, at) : 0;
        for (auto it = way.rbegin(); it != way.rend(); ++it)
            Nth(depth, *it) = ++before;
    }
    std::vector<int> order(parents.size());  // each after the one it follows
    for (int i = 0; i < count; ++i)
        Nth(order, i) = i;
    std::stable_sort(order.begin(), order.end(), [&depth](int a, int b) { return Nth(depth, a) < Nth(depth, b); });

    for (int i = 0; i < count; ++i) {
        if (Nth(lineage.parent, i) >= 0)
            continue;
        Nth(lineage.career, i) = static_cast<int>(lineage.careers.size());
        lineage.careers.emplace_back();
    }
    for (const int i : order)
        if (Nth(lineage.parent, i) >= 0)
            Nth(lineage.career, i) = Nth(lineage.career, Nth(lineage.parent, i));

    // From every snapshot, on to whichever of its children leads to the one made last. Where there is a child it
    // always goes on, even if the clock has every one of them before it; but not from a preferred one to what is not.
    std::vector<int> next(parents.size(), -1);
    std::vector<int> last(parents.size(), -1);  // of those that come from it: the place of the one made last
    std::vector<char> leads = preferred;        // preferred, or one that comes from it is
    leads.resize(parents.size(), 0);
    for (auto it = order.rbegin(); it != order.rend(); ++it) {
        const int parent = Nth(lineage.parent, *it);
        if (parent < 0)
            continue;
        if (Nth(leads, *it) != 0)
            Nth(leads, parent) = 1;
        else if (!preferred.empty() && Nth(preferred, parent) != 0)
            continue;
        const int reach = std::max(place(*it), Nth(last, *it));
        if (reach > Nth(last, parent)) {
            Nth(last, parent) = reach;
            Nth(next, parent) = *it;
        }
    }

    // A career's line starts where it begins; every other child of a snapshot starts a branch.
    for (int i = 0; i < count; ++i) {
        const int parent = Nth(lineage.parent, i);
        if (parent >= 0 && Nth(next, parent) == i)
            continue;  // it is on the line, or the branch, of its parent
        std::vector<int> line;
        for (int at = i; at >= 0; at = Nth(next, at))
            line.push_back(at);
        Lineage::Career& career = Nth(lineage.careers, Nth(lineage.career, i));
        if (parent < 0) {
            for (const int at : line)
                Nth(lineage.onLine, at) = 1;
            career.line = std::move(line);
        } else {
            Lineage::Branch branch;
            branch.from = parent;
            branch.snapshots = std::move(line);
            career.branches.push_back(std::move(branch));
        }
    }
    for (int i = 0, latest = -1; i < count; ++i) {
        if (place(i) <= latest)
            continue;
        latest = place(i);
        lineage.current = Nth(lineage.career, i);
    }
    return lineage;
}

Lineage TraceLineage(const std::vector<Snapshot>& snapshots)
{
    // In the order of their stamps, whatever order they came in. Names and places in the list only settle ties.
    std::vector<int> given(snapshots.size());
    for (size_t i = 0; i < given.size(); ++i)
        given[i] = static_cast<int>(i);
    std::sort(given.begin(), given.end(), [&snapshots](int a, int b) {
        const Snapshot &x = Nth(snapshots, a), &y = Nth(snapshots, b);
        return std::tie(x.savedAt, x.pilot.secondsPlayed, x.file, a) < std::tie(y.savedAt, y.pilot.secondsPlayed, y.file, b);
    });
    Milestones all;
    all.reserve(snapshots.size());
    for (const int i : given)
        all.push_back(MilestoneOf(Nth(snapshots, i)));
    Clock().SetAll(&all);

    // A parent has less time played than its child, so by the time a child's turn comes the lines it could
    // join are known.
    std::vector<int> played(snapshots.size());
    for (size_t i = 0; i < played.size(); ++i)
        played[i] = static_cast<int>(i);
    std::sort(played.begin(), played.end(), [&all](int a, int b) { return PlayedBefore(all, a, b); });
    std::vector<int> parents(snapshots.size(), -1);
    for (const int i : played)
        Nth(parents, i) = FindParent(
            all, i, [&parents](int save) { return Nth(parents, save); },
            [&](int candidate) { return CanFollow(Nth(snapshots, Nth(given, candidate)), Nth(snapshots, Nth(given, i))); });

    // Back to the order they were given in.
    const Lineage sorted = LineageOf(parents, OrderMade(all));
    const std::vector<char> against = AgainstTheClock(all, sorted.parent);
    Lineage lineage = sorted;
    const auto back = [&given](int i) { return i >= 0 ? Nth(given, i) : -1; };
    for (int i = 0; i < static_cast<int>(given.size()); ++i) {
        Nth(lineage.parent, back(i)) = back(Nth(sorted.parent, i));
        Nth(lineage.career, back(i)) = Nth(sorted.career, i);
        Nth(lineage.onLine, back(i)) = Nth(sorted.onLine, i);
        Nth(lineage.againstClock, back(i)) = Nth(against, i);
    }
    for (Lineage::Career& career : lineage.careers) {
        for (int& save : career.line)
            save = back(save);
        for (Lineage::Branch& branch : career.branches) {
            branch.from = back(branch.from);
            for (int& save : branch.snapshots)
                save = back(save);
        }
    }
    return lineage;
}

}  // namespace fl
