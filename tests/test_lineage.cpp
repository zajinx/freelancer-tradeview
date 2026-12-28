#include "testing.h"

#include <windows.h>

#include <algorithm>

#include "fixture_saves.h"
#include "fldata/flhash.h"
#include "fldata/lineage.h"

// Two kinds of test: on the saves under tests/fixtures/saves/past (told in make_saves.py), and on
// snapshots made here.
namespace {

constexpr uint64_t kSecond = 10000000, kHour = 3600 * kSecond, kDay = 24 * kHour;

// `made` counts thousands of seconds, so that there is time between two saves for what was played between them: the clock is
// believed only as far as it can be right.
fl::Snapshot At(double played, uint64_t made, const char* name = "")
{
    fl::Snapshot save;
    save.file = name;
    save.savedAt = made * 1000 * kSecond;
    save.pilot.secondsPlayed = played;
    save.pilot.missionNum = 1;
    save.visited.systems = {1};
    save.visited.bases = {10};
    return save;
}

std::string Name(const std::vector<fl::Snapshot>& saves, int i)
{
    return i >= 0 && static_cast<size_t>(i) < saves.size() ? saves[static_cast<size_t>(i)].file : std::string("-");
}

std::string Names(const std::vector<fl::Snapshot>& saves, const std::vector<int>& which)
{
    std::string names;
    for (const int i : which)
        names += (names.empty() ? "" : " ") + Name(saves, i);
    return names;
}

// Who follows whom, as "b<a c<b", in the order of the snapshots' names.
std::string Parents(const std::vector<fl::Snapshot>& saves, const fl::Lineage& lineage)
{
    std::vector<std::string> pairs;
    for (size_t i = 0; i < lineage.parent.size(); ++i)
        pairs.push_back(saves[i].file + "<" + Name(saves, lineage.parent[i]));
    std::sort(pairs.begin(), pairs.end());
    std::string text;
    for (const std::string& pair : pairs)
        text += (text.empty() ? "" : " ") + pair;
    return text;
}

std::string Describe(const std::vector<fl::Snapshot>& saves, const fl::Lineage& lineage)
{
    std::string text;
    for (const fl::Lineage::Career& career : lineage.careers) {
        text += (text.empty() ? "[" : " [") + Names(saves, career.line);
        for (const fl::Lineage::Branch& branch : career.branches)
            text += " | " + Name(saves, branch.from) + ": " + Names(saves, branch.snapshots);
        text += "]";
    }
    return text;
}

std::string Describe(const std::vector<fl::Snapshot>& saves) { return Describe(saves, fl::TraceLineage(saves)); }

}  // namespace

// --- CanFollow ----------------------------------------------------------------------------------

TEST(lineage_nothing_that_only_grows_may_have_shrunk)
{
    fl::Snapshot before = At(100, 1000);
    before.gameSeconds = 120;
    before.killsByShip = {{5, 2}, {6, 1}};
    before.missionsDone = {{0, 1}, {7, 2}};
    before.missionsFailed = {{4, 1}};
    before.missionsGivenUp = {{2, 1}};
    before.visited.holes = {77};
    before.map = {{3, 1}, {9, 41}};
    before.pilot.missionNum = 8;
    before.pilot.name = "Trent";
    CHECK(fl::CanFollow(before, before));

    const auto after = [&before](void (*change)(fl::Snapshot&)) {
        fl::Snapshot later = before;
        later.savedAt = before.savedAt + 1000 * kSecond;
        later.pilot.secondsPlayed = 200;
        later.gameSeconds = 230;
        change(later);
        return fl::CanFollow(before, later);
    };
    CHECK(after([](fl::Snapshot&) {}));
    CHECK(after([](fl::Snapshot& s) { s.killsByShip = {{6, 4}, {5, 2}, {8, 1}}; }));
    CHECK(after([](fl::Snapshot& s) { s.map = {{3, 31}, {4, 1}, {9, 41}}; }));
    CHECK(!after([](fl::Snapshot& s) { s.pilot.secondsPlayed = 99; }));
    CHECK(after([](fl::Snapshot& s) { s.savedAt = 999; }));  // the clock was put back: that is for FindParent to weigh
    CHECK(!after([](fl::Snapshot& s) { s.gameSeconds = 110; }));
    CHECK(!after([](fl::Snapshot& s) { s.killsByShip = {{5, 9}}; }));  // more in all, fewer of one kind
    CHECK(!after([](fl::Snapshot& s) { s.missionsDone = {{0, 4}, {7, 1}}; }));
    CHECK(!after([](fl::Snapshot& s) { s.missionsFailed.clear(); }));
    CHECK(!after([](fl::Snapshot& s) { s.missionsGivenUp.clear(); }));
    CHECK(!after([](fl::Snapshot& s) { s.visited.systems = {2, 3}; }));
    CHECK(!after([](fl::Snapshot& s) { s.visited.bases = {11}; }));
    CHECK(!after([](fl::Snapshot& s) { s.visited.holes.clear(); }));
    CHECK(!after([](fl::Snapshot& s) { s.map = {{3, 1}, {8, 1}, {10, 1}}; }));
    CHECK(!after([](fl::Snapshot& s) { s.pilot.missionNum = 7; }));
    CHECK(!after([](fl::Snapshot& s) { s.pilot.name = "Juni"; }));
}

TEST(lineage_the_games_clock_does_not_fall_behind_time_played)
{
    fl::Snapshot before = At(100, 1000), after = At(200, 2000);
    before.gameSeconds = 150;
    after.gameSeconds = 251;
    CHECK(fl::CanFollow(before, after));
    after.gameSeconds = 249;  // time played is kept in whole seconds: one or two either way is nothing
    CHECK(fl::CanFollow(before, after));
    after.gameSeconds = 240;
    CHECK(!fl::CanFollow(before, after));
}

TEST(lineage_what_a_save_does_not_say_is_not_held_against_it)
{
    fl::Snapshot before = At(100, 1000), after = At(200, 2000);
    before.gameSeconds = 150;
    before.map = {{3, 1}};
    before.pilot.name = "Trent";
    after.pilot.missionNum = -1;
    CHECK(fl::CanFollow(before, after));
}

// --- TraceLineage -------------------------------------------------------------------------------

TEST(lineage_of_nothing)
{
    const fl::Lineage lineage = fl::TraceLineage({});
    CHECK(lineage.parent.empty());
    CHECK(lineage.careers.empty());
    CHECK_EQ(lineage.current, -1);
}

TEST(lineage_of_the_made_up_careers)
{
    const std::vector<fl::Snapshot> saves = fl::ReadSnapshots(FixtureSaves() / "past", nullptr);
    CHECK_EQ(saves.size(), size_t(10));
    const fl::Lineage lineage = fl::TraceLineage(saves);
    CHECK_EQ(Parents(saves, lineage),
             std::string("a1-start.fl<- a2-loaded.fl<a1-start.fl a3-ambush.fl<a2-loaded.fl a4-beta.fl<a3-ambush.fl a5-gamma.fl<a4-beta.fl "
                         "b1-back-home.fl<a4-beta.fl b2-new-job.fl<b1-back-home.fl b3-idle.fl<b2-new-job.fl z1-new-game.fl<- "
                         "z2-ambush-again.fl<z1-new-game.fl"));
    CHECK_EQ(Describe(saves, lineage), std::string("[a1-start.fl a2-loaded.fl a3-ambush.fl a4-beta.fl b1-back-home.fl b2-new-job.fl b3-idle.fl"
                                                   " | a4-beta.fl: a5-gamma.fl] [z1-new-game.fl z2-ambush-again.fl]"));
    CHECK_EQ(lineage.current, 0);
    CHECK_EQ(lineage.career.size(), saves.size());
    CHECK_EQ(lineage.onLine.size(), saves.size());
    for (size_t i = 0; i < lineage.career.size() && i < lineage.onLine.size(); ++i) {
        CHECK_EQ(lineage.career[i], saves[i].file[0] == 'z' ? 1 : 0);
        CHECK_EQ(lineage.onLine[i] != 0, saves[i].file != "a5-gamma.fl");
    }
}

TEST(lineage_does_not_depend_on_the_order_the_saves_are_given_in)
{
    std::vector<fl::Snapshot> saves = fl::ReadSnapshots(FixtureSaves() / "past", nullptr);
    const std::string parents = Parents(saves, fl::TraceLineage(saves));
    const std::string careers = Describe(saves);
    std::reverse(saves.begin(), saves.end());
    CHECK_EQ(Parents(saves, fl::TraceLineage(saves)), parents);
    CHECK_EQ(Describe(saves), careers);
    std::rotate(saves.begin(), saves.begin() + 3, saves.end());
    CHECK_EQ(Parents(saves, fl::TraceLineage(saves)), parents);
    CHECK_EQ(Describe(saves), careers);
}

TEST(lineage_most_time_played_wins_then_the_one_made_last)
{
    CHECK_EQ(Describe({At(100, 10, "a"), At(300, 20, "b"), At(200, 30, "c"), At(400, 40, "d")}), std::string("[a b d | a: c]"));
    CHECK_EQ(Describe({At(100, 10, "a"), At(100, 20, "b"), At(200, 30, "c")}), std::string("[a b c]"));
}

TEST(lineage_two_careers_played_in_turn_stay_apart)
{
    // An old career, far on; a new game beside it; then the old one again. By time played alone the
    // old one's next save could follow the new game's: that has been to nowhere the old one has not.
    std::vector<fl::Snapshot> saves = {At(1000, 10, "old1"), At(1100, 40, "old2"), At(1050, 20, "new1"), At(1080, 30, "new2")};
    for (uint32_t mark = 100; mark < 400; ++mark) {
        saves[0].map.push_back({mark, 1});
        saves[1].map.push_back({mark, 1});
        if (mark < 120)
            saves[2].map.push_back({mark, 1});
        if (mark < 130)
            saves[3].map.push_back({mark, 1});
    }
    saves[1].map.push_back({500, 1});
    CHECK_EQ(Describe(saves), std::string("[old1 old2] [new1 new2]"));
}

TEST(lineage_a_save_does_not_follow_one_made_after_it)
{
    // Played to 300, then loaded the save at 100 again and saved at 200.
    CHECK_EQ(Describe({At(100, 10, "a"), At(300, 20, "b"), At(200, 30, "c")}), std::string("[a c | a: b]"));
}

TEST(lineage_the_same_save_twice)
{
    // A save kept under a second name. It says the same, so it comes right after the first.
    fl::Snapshot first = At(200, 20, "b"), copy = At(200, 20, "b-copy");
    first.pilot.description = copy.pilot.description = 32005;
    CHECK_EQ(Describe({copy, At(100, 10, "a"), first, At(300, 30, "c")}), std::string("[a b b-copy c]"));
}

TEST(lineage_a_story_save_comes_round_once_in_a_career)
{
    fl::Snapshot first = At(100, 10, "a"), again = At(150, 20, "b"), next = At(160, 30, "c");
    first.pilot.description = again.pilot.description = 32000;
    next.pilot.description = 32005;
    CHECK_EQ(Describe({first, again, next}), std::string("[a] [b c]"));
    CHECK_EQ(fl::TraceLineage({first, again, next}).current, 1);

    // The title of AutoSave.fl is no point of the story, nor is having none.
    first.pilot.description = again.pilot.description = fl::kAutoSaveTitle;
    CHECK_EQ(Describe({first, again}), std::string("[a b]"));
    first.pilot.description = again.pilot.description = 1;  // the game writes 1 at points it has no title for
    CHECK_EQ(Describe({first, again}), std::string("[a b]"));
}

TEST(lineage_branches_of_branches)
{
    //  a - b - c - d            (d is the last on that branch)
    //   \   \- e
    //    \- f - g               (g was made last)
    fl::Snapshot a = At(100, 10, "a"), b = At(200, 20, "b"), c = At(300, 30, "c"), d = At(400, 60, "d"), e = At(300, 50, "e");
    fl::Snapshot f = At(150, 70, "f"), g = At(500, 80, "g");
    b.visited.bases.insert(20);
    c.visited.bases = {10, 20, 30};
    d.visited.bases = {10, 20, 30, 40};
    e.visited.bases = {10, 20, 50};
    g.visited.bases = {10, 60};
    const std::vector<fl::Snapshot> saves = {a, b, c, d, e, f, g};
    CHECK_EQ(Describe(saves), std::string("[a f g | a: b c d | b: e]"));
}

TEST(lineage_every_save_has_one_place)
{
    const std::vector<fl::Snapshot> saves = fl::ReadSnapshots(FixtureSaves() / "past", nullptr);
    const fl::Lineage lineage = fl::TraceLineage(saves);
    std::vector<int> places(saves.size(), 0);
    for (const fl::Lineage::Career& career : lineage.careers) {
        for (const int i : career.line)
            ++places[static_cast<size_t>(i)];
        for (const fl::Lineage::Branch& branch : career.branches)
            for (const int i : branch.snapshots)
                ++places[static_cast<size_t>(i)];
    }
    for (const int count : places)
        CHECK_EQ(count, 1);
}

// --- the computer's clock -------------------------------------------------------------------------

namespace {

// A career flown in one go from a day in 2026 on: a save every half an hour of play, each with something new in it.
// `day` is that of the first save; they are called a01, a02, ...
std::vector<fl::Snapshot> Flown(int saves, uint64_t day, char name, uint32_t places)
{
    std::vector<fl::Snapshot> flown;
    fl::Snapshot save = At(0, 0);
    save.savedAt = (13411094400ull + day * 86400) * kSecond;  // 2025-12-25
    for (int i = 1; i <= saves; ++i) {
        save.file = std::string(1, name) + (i < 10 ? "0" : "") + std::to_string(i);
        save.pilot.secondsPlayed += 1800;
        save.savedAt += 1900 * kSecond;
        save.visited.bases.insert(places + static_cast<uint32_t>(i));
        for (uint32_t mark = 0; mark < 15; ++mark)
            save.map.push_back({places + static_cast<uint32_t>(i) * 100 + mark, 1});
        flown.push_back(save);
    }
    return flown;
}

fl::Snapshot& Of(std::vector<fl::Snapshot>* saves, const char* name)
{
    return *std::find_if(saves->begin(), saves->end(), [name](const fl::Snapshot& save) { return save.file == name; });
}

}  // namespace

// Whatever the clock did, what was flown one after the other hangs together: there was no time to go back.
TEST(lineage_a_clock_that_was_wrong_does_not_change_what_was_flown)
{
    const std::string asFlown = "[a01 a02 a03 a04 a05 a06 a07 a08]";
    CHECK_EQ(Describe(Flown(8, 0, 'a', 1000)), asFlown);
    const struct {
        int from, to;     // the saves that were made with the clock wrong
        int64_t by;       // and by how much, in minutes
    } cases[] = {{5, 5, 365 * 24 * 60}, {5, 5, -365 * 24 * 60}, {5, 8, -365 * 24 * 60}, {5, 8, 365 * 24 * 60}, {8, 8, -40}, {8, 8, -24 * 60},
                 {5, 8, -61},           {5, 8, -120},          {5, 8, -180},           {3, 6, -90},          {1, 4, 365 * 24 * 60}, {5, 8, 20000 * 24 * 60},
                 {5, 5, 20000 * 24 * 60}};
    for (const auto& one : cases) {
        std::vector<fl::Snapshot> saves = Flown(8, 0, 'a', 1000);
        for (int i = one.from; i <= one.to; ++i)
            saves[static_cast<size_t>(i - 1)].savedAt += static_cast<uint64_t>(one.by * 60 * static_cast<int64_t>(kSecond));
        CHECK_EQ(std::to_string(one.by) + ": " + Describe(saves), std::to_string(one.by) + ": " + asFlown);
    }
}

// The other way round: an older save was loaded, and it shows in nothing but the order they were made in.
TEST(lineage_an_older_save_loaded_and_flown_on_from_is_told_by_the_clock)
{
    // a03 was loaded again after a05, and half an hour flown the same way as before: by all there is in b04 it can
    // have come before a05. It did not.
    std::vector<fl::Snapshot> saves = Flown(5, 0, 'a', 1000);
    fl::Snapshot again = Of(&saves, "a04");
    saves.erase(saves.begin() + 3);
    again.file = "b04";
    again.savedAt = Of(&saves, "a05").savedAt + 2000 * kSecond;
    saves.push_back(again);
    CHECK_EQ(Describe(saves), std::string("[a01 a02 a03 b04 | a03: a05]"));
    // And flown on from there.
    fl::Snapshot next = again;
    next.file = "b05";
    next.pilot.secondsPlayed += 600;
    next.savedAt += 700 * kSecond;
    next.visited.bases.insert(5000);
    saves.push_back(next);
    CHECK_EQ(Describe(saves), std::string("[a01 a02 a03 b04 b05 | a03: a05]"));
}

// A new game goes through the same places as the old one did, and has seen nothing yet that the old one has not. The
// old one's saves do not follow it for that, though they could by all that is in them.
TEST(lineage_a_new_game_that_repeats_the_old_one_is_a_career_of_its_own)
{
    std::vector<fl::Snapshot> old = Flown(12, 0, 'a', 1000);
    std::vector<fl::Snapshot> fresh = Flown(6, 9, 'n', 1000);
    old.front().pilot.description = fresh.front().pilot.description = 32000;  // the title both begin with
    for (fl::Snapshot& save : fresh) {
        save.pilot.secondsPlayed -= 60;                  // a little quicker this time
        save.map.erase(save.map.begin(), save.map.begin() + 3);
    }
    const auto both = [&fresh](std::vector<fl::Snapshot> saves) {
        saves.insert(saves.end(), fresh.begin(), fresh.end());
        CHECK_EQ(fl::TraceLineage(saves).current, 1);
        return Describe(saves);
    };
    CHECK_EQ(both(old), std::string("[a01 a02 a03 a04 a05 a06 a07 a08 a09 a10 a11 a12] [n01 n02 n03 n04 n05 n06]"));
    // The player kept few saves of the old one, or only the last.
    CHECK_EQ(both({old[0], old[11]}), std::string("[a01 a12] [n01 n02 n03 n04 n05 n06]"));
    CHECK_EQ(both({old[11]}), std::string("[a12] [n01 n02 n03 n04 n05 n06]"));
}

// The file's own date is in UTC: it does not come twice when summer time ends. (The stamp in the save is local time.)
TEST(lineage_the_hour_that_comes_twice_in_autumn)
{
    std::vector<fl::Snapshot> saves = Flown(6, 0, 'a', 1000);
    for (fl::Snapshot& save : saves)
        save.written = save.savedAt - 3 * kHour;
    for (size_t i = 3; i < saves.size(); ++i)
        saves[i].savedAt -= kHour;
    // Loaded again after the change: the order by the stamps would be another one.
    fl::Snapshot again = saves[2];
    again.file = "b04";
    again.pilot.secondsPlayed += 60;
    again.written = saves[5].written + 70 * kSecond;
    again.savedAt = saves[5].savedAt + 70 * kSecond;
    saves.push_back(again);
    CHECK_EQ(Describe(saves), std::string("[a01 a02 a03 b04 | a03: a04 a05 a06]"));
    CHECK(fl::IsTheGamesOwn(saves[0].savedAt, saves[0].written));
    CHECK(!fl::IsTheGamesOwn(saves[0].savedAt, saves[0].written + 100 * kSecond));  // a copy, or one from a backup
    CHECK(!fl::IsTheGamesOwn(saves[0].savedAt, saves[0].written - kDay));
    CHECK(!fl::IsTheGamesOwn(0, 0));
}

// A run of saves dated years ahead says nothing about when it was. Is something from before it gone back on, the line ends there
// until the next save is made; then it is right. (c1-fable M6.)
TEST(lineage_a_run_dated_later_than_today_until_the_next_save)
{
    FILETIME now;
    GetSystemTimeAsFileTime(&now);
    const uint64_t hour = 36000000000ull, today = (static_cast<uint64_t>(now.dwHighDateTime) << 32) + now.dwLowDateTime;
    const auto at = [&](const char* file, uint64_t made, double played, std::vector<uint32_t> bases) {
        fl::Snapshot save = At(played, 1, file);
        save.savedAt = made;
        for (const uint32_t base : bases)
            save.visited.bases.insert(base);
        return save;
    };
    std::vector<fl::Snapshot> saves = {at("p", today - 90 * hour, 1000, {1}), at("given-up", today - 80 * hour, 3000, {1, 2, 3}),
                                       at("ahead", today + 17520 * hour, 4000, {1, 4, 5})};
    CHECK_EQ(Describe(saves, fl::TraceLineage(saves)), std::string("[p given-up | p: ahead]"));  // not so; nothing says which was given up
    saves.push_back(at("next", today - hour, 5000, {1, 4, 5, 6}));
    CHECK_EQ(Describe(saves, fl::TraceLineage(saves)), std::string("[p ahead next | p: given-up]"));
}

// Two copies of the game whose save folders began as one, a and b. Seen from one of them, what was flown on in the
// other is gone back on, however new it is. (c1-opus M1.)
TEST(lineage_seen_from_one_of_two_save_folders)
{
    const auto told = [](const std::vector<int>& parents, const std::vector<char>& preferred) {
        std::vector<fl::Snapshot> saves;
        std::vector<fl::Milestone> stones(parents.size());
        for (size_t i = 0; i < parents.size(); ++i) {
            saves.push_back(At(0, 0, std::string(1, static_cast<char>('a' + i)).c_str()));
            stones[i].made = static_cast<int64_t>(i) + 1;
        }
        const fl::Lineage lineage = fl::LineageOf(parents, fl::OrderMade(stones, preferred), preferred);
        return Describe(saves, lineage) + " " + std::to_string(lineage.current);
    };
    const std::vector<int> parents = {-1, 0, 1, 2, 1, 4};  // a b, then c d in the other folder, e f in this one
    CHECK_EQ(told({-1, 0, 1, 2}, {1, 1, 0, 0}), std::string("[a b | b: c d] 0"));
    CHECK_EQ(told({-1, 0, 1, 2}, {}), std::string("[a b c d] 0"));
    CHECK_EQ(told({-1, 0, 1, 2}, {0, 0, 0, 0}), std::string("[a b c d] 0"));
    CHECK_EQ(told(parents, {1, 1, 0, 0, 1, 1}), std::string("[a b e f | b: c d] 0"));
    CHECK_EQ(told(parents, {1, 1, 1, 1, 0, 0}), std::string("[a b c d | b: e f] 0"));
    // One from the other folder that lies between two of this one stays on the line.
    CHECK_EQ(told({-1, 0, 1, 2}, {1, 0, 1, 0}), std::string("[a b c | c: d] 0"));
    // A career of the other folder's is told to its end.
    CHECK_EQ(told({-1, -1, 1, 0}, {1, 0, 0, 0}), std::string("[a | a: d] [b c] 0"));
}

// LineageOf goes by whatever parents it is given: those out of the plugin's memory may be anything.
TEST(lineage_of_parents_that_cannot_be)
{
    const auto told = [](const std::vector<int>& parents) {
        std::vector<fl::Snapshot> saves;
        for (size_t i = 0; i < parents.size(); ++i)
            saves.push_back(At(0, 0, std::string(1, static_cast<char>('a' + i)).c_str()));
        const fl::Lineage lineage = fl::LineageOf(parents);
        for (const fl::Lineage::Career& career : lineage.careers)
            CHECK(!career.line.empty());
        return Describe(saves, lineage);
    };
    CHECK_EQ(told({-1, 0, 1, 1}), std::string("[a b d | b: c]"));
    CHECK_EQ(told({0}), std::string("[a]"));                      // follows itself
    CHECK_EQ(told({7, -5, 1}), std::string("[a] [b c]"));         // none of these
    CHECK_EQ(told({1, -1}), std::string("[b a]"));                // one that stands later in the list is one all the same
    CHECK_EQ(told({3, 0, 1, 2}), std::string("[b c d a]"));       // a ring is opened somewhere, and nothing is lost
    CHECK_EQ(told({1, 0, 1}), std::string("[b c | b: a]"));
}
