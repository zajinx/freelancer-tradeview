// Check of the fixes to standing in 0.5.0, the Reputation side, by the Fable checker (c2-fable).
//
// Each test either plays through what the page says with the game's own rule (fl::ApplyChange), or
// compares what the library made of the install with a second reading of the same files that shares
// nothing with it but the ini reader. They need the install (FLHDE_DIR), most also the saves (FLHDE_SAVES).
//   c2_fable_rep_counts_come_true_at_and_past_the_limit   jobs and ships: counts, "each", the first leap
//   c2_fable_rep_ships_until_hostile_from_every_standing  "destroy N more of their ships"
//   c2_fable_rep_a_bribe_from_past_the_limit              the bribe's leap, own and through another faction
//   c2_fable_rep_points_on_a_fine_grid                    no figure contradicts the word beside it
//   c2_fable_rep_people_are_of_the_faction_that_lists_them   mbases.ini read a second time
//   c2_fable_rep_closed_stations                          what the story has closed, everywhere a place is named
//   c2_fable_rep_order_of_ways                            the order is one a key gives, and the same every time
#include "testing.h"
#include "fulldata.h"

#include "fldata/doubles.h"
#include "fldata/format.h"
#include "fldata/flhash.h"
#include "fldata/ini_reader.h"
#include "fldata/repplan.h"
#include "fldata/reprules.h"
#include "fldata/savegame.h"
#include "ui/reputation_view.h"

#include <algorithm>
#include <cfloat>
#include <climits>
#include <cmath>
#include <cstdio>
#include <cstdlib>
#include <map>
#include <random>
#include <set>
#include <string>
#include <tuple>
#include <unordered_map>
#include <vector>

namespace {

namespace rep = tv::ui::rep;

size_t At(int i) { return static_cast<size_t>(i); }

struct Save {
    std::string file;
    fl::Pilot raw;
    fl::Situation pilot;
    fl::Known known;
};

const std::vector<Save>& Career(const fl::Index& index)
{
    static std::vector<Save> saves;
    static bool read = false;
    std::filesystem::path folder;
    if (read || !fulldata::Saves(&folder))
        return saves;
    read = true;
    for (const fl::CareerEntry& entry : fl::ReadCareer(folder, nullptr)) {
        Save save;
        save.file = entry.fileName;
        save.raw = entry.pilot;
        save.pilot = fl::MakeSituation(index, entry.pilot);
        fl::Visited visited;
        std::string error;
        if (fl::LoadVisited(folder / entry.fileName, &visited, &error))
            save.known = fl::MakeKnown(index.universe, visited);
        saves.push_back(std::move(save));
    }
    return saves;
}

const fl::RepRules& Rules(const fl::Index& index)
{
    static fl::RepRules rules;
    static bool loaded = false;
    if (!loaded)
        fl::LoadRepRules(index.files.dataDir, index.factions, index.universe, &rules);
    loaded = true;
    return rules;
}

// A pilot in New York whom nobody minds, with money, and with nothing closed.
fl::Situation Nobody(const fl::Index& index)
{
    fl::Situation pilot;
    pilot.closedJumps.assign(index.universe.jumps.size(), 0);
    pilot.closedBases.assign(index.universe.bases.size(), 0);
    pilot.system = index.universe.FindSystem("Li01");
    pilot.money = 1e7;
    return pilot;
}

void Stand(const fl::Index& index, fl::Situation* pilot, int faction, double standing)
{
    pilot->standing[fl::ToLower(index.factions.factions[At(faction)].nickname)] = standing;
}

// The old unit as Direct3D 8 leaves it, for as long as this lives.
class GamesThread {
public:
    GamesThread()
    {
        _controlfp_s(&before_, 0, 0);
        unsigned now = 0;
        _controlfp_s(&now, _PC_24, _MCW_PC);
    }
    ~GamesThread()
    {
        unsigned now = 0;
        _controlfp_s(&now, before_, _MCW_PC);
    }

private:
    unsigned before_ = 0;
};

// The standing of `asked` after each time the deed is done, [0] being where it starts. Stops once it is
// where `done` says, or after `most` times.
template <class Done>
std::vector<double> Play(const fl::RepRules& rules, const std::vector<double>& start, int asked, int with, double change, int most, Done done)
{
    std::vector<double> now = start, path{start[At(asked)]};
    for (int times = 0; times < most && !done(path.back()); ++times) {
        for (const fl::StandingChange& one : fl::ApplyChange(rules, with, change, now))
            now[At(one.faction)] = one.after;
        path.push_back(now[At(asked)]);
    }
    return path;
}

// How often until `is` holds: -1 if it never did.
template <class Is>
int First(const std::vector<double>& path, Is is)
{
    for (size_t i = 0; i < path.size(); ++i)
        if (is(path[i]))
            return static_cast<int>(i);
    return -1;
}

// Whether a written change ("+0.0024", "0.018") is `value` rounded to the figures it shows.
bool Says(const std::string& figure, double value)
{
    const size_t point = figure.find('.');
    const size_t digits = point == std::string::npos ? 0 : figure.size() - point - 1;
    return std::fabs(std::atof(figure.c_str()) - value) <= 0.5 * std::pow(10.0, -static_cast<double>(digits)) + 1e-9;
}

struct Tally {
    int ways = 0, capped = 0;
    int neutralOff = 0, neutralHair = 0, friendlyOff = 0, friendlyHair = 0, eachOff = 0, leapOff = 0;
    int most = 0;
    double farthest = 0.0;  // of those one apart: how far from the mark the standing is at the smaller count
    std::set<std::string> lines;
    void Say(const std::string& line)
    {
        if (lines.size() < 30)
            lines.insert(line);
    }
};

// 0 exact; 1 one apart with the standing within two hairs of the mark at the smaller count; 2 wrong.
int Compare(int said, int takes, const std::vector<double>& path, double mark)
{
    if (said == takes)
        return 0;
    if (said < 0 || takes < 0 || std::abs(said - takes) != 1)
        return 2;
    const size_t at = static_cast<size_t>(std::min(said, takes));
    return at < path.size() && std::fabs(path[at] - mark) <= 2e-6 ? 1 : 2;
}

const int kMost = 20000;

void PlayWay(const fl::Index& index, const fl::RepRules& rules, const std::vector<double>& start, int asked, const fl::RepWay& way, const char* who, Tally* tally)
{
    if (way.state == fl::WayState::None || way.state == fl::WayState::NotNeeded)
        return;
    const fl::RepEffects& effects = rules.effects[At(way.with)];
    const double change = way.kind == fl::WayKind::Fight ? effects.shipDestroyed : effects.missionDone;
    const std::vector<double> path =
        Play(rules, start, asked, way.with, change, kMost, [](double s) { return fl::AttitudeAt(s) == fl::Attitude::Friendly; });
    ++tally->ways;
    const int toNeutral = First(path, [](double s) { return fl::AttitudeAt(s) != fl::Attitude::Hostile; });
    const int toFriendly = First(path, [](double s) { return fl::AttitudeAt(s) == fl::Attitude::Friendly; });
    char line[320];
    const auto describe = [&](const char* what, int said, int takes) {
        std::snprintf(line, sizeof(line), "      %s: %s at %.7f, %s %s (%+.6f each): %s says %d, takes %d", who, index.factionNames[At(asked)].c_str(), start[At(asked)],
                      way.kind == fl::WayKind::Fight ? "ships of" : "jobs of", index.factionNames[At(way.with)].c_str(), way.Gain(), what, said, takes);
        tally->Say(line);
    };
    if (toFriendly < 0) {
        ++tally->capped;  // too many to play through: the counts are left unchecked
    } else {
        tally->most = std::max(tally->most, toFriendly);
        const int neutral = Compare(way.untilNeutral, toNeutral, path, fl::kHostileStanding);
        const int friendly = Compare(way.untilFriendly, toFriendly, path, fl::kBribedStanding);
        tally->neutralHair += neutral == 1;
        tally->friendlyHair += friendly == 1;
        if (neutral == 1)
            tally->farthest = std::max(tally->farthest, std::fabs(path[static_cast<size_t>(std::min(way.untilNeutral, toNeutral))] - fl::kHostileStanding));
        if (friendly == 1)
            tally->farthest = std::max(tally->farthest, std::fabs(path[static_cast<size_t>(std::min(way.untilFriendly, toFriendly))] - fl::kBribedStanding));
        if (neutral == 2) {
            ++tally->neutralOff;
            describe("until no longer hostile", way.untilNeutral, toNeutral);
        }
        if (friendly == 2) {
            ++tally->friendlyOff;
            describe("until friendly", way.untilFriendly, toFriendly);
        }
    }
    // What the first one does is in `after`; what each further one does is `gain`.
    if (path.size() > 1 && std::fabs((path[1] - path[0]) - (way.after - way.before)) > 1e-12) {
        ++tally->leapOff;
        std::snprintf(line, sizeof(line), "      %s: %s at %.7f, %s: the first brings %+.7f, the plan's before and after say %+.7f", who, index.factionNames[At(asked)].c_str(),
                      start[At(asked)], index.factionNames[At(way.with)].c_str(), path[1] - path[0], way.after - way.before);
        tally->Say(line);
    }
    if (path.size() > 2 && path[2] < fl::kStandingLimit - 1e-9 && std::fabs((path[2] - path[1]) - way.Gain()) > 1e-9) {
        ++tally->eachOff;
        std::snprintf(line, sizeof(line), "      %s: %s at %.7f, %s: the second brings %+.7f, \"each\" says %+.7f", who, index.factionNames[At(asked)].c_str(), start[At(asked)],
                      index.factionNames[At(way.with)].c_str(), path[2] - path[1], way.Gain());
        tally->Say(line);
    }
}

void PlayPlan(const fl::Index& index, const fl::RepRules& rules, const fl::Situation& pilot, int asked, const char* who, Tally* tally)
{
    fl::RepQuery query;
    query.faction = asked;
    query.pilot = &pilot;
    query.fights = query.detours = 100000;
    query.places = 1;
    const fl::RepPlan plan = fl::PlanStanding(index, rules, query);
    const std::vector<double> start = fl::StandingsOf(index, pilot);
    for (const fl::RepWay& way : plan.fights)
        PlayWay(index, rules, start, asked, way, who, tally);
    PlayWay(index, rules, start, asked, plan.jobs, who, tally);
    for (const fl::RepWay& way : plan.detours)
        if (way.kind == fl::WayKind::Jobs)
            PlayWay(index, rules, start, asked, way, who, tally);
}

void Report(const char* what, const Tally& tally)
{
    for (const std::string& line : tally.lines)
        std::printf("%s\n", line.c_str());
    std::printf("    %s: %d ways played through (%d more need over %d deeds and were left); the longest took %d\n", what, tally.ways - tally.capped, tally.capped, kMost,
                tally.most);
    std::printf("      until no longer hostile: %d wrong, %d one apart at the mark; until friendly: %d wrong, %d one apart at the mark (the standing is then within %.1e of it)\n",
                tally.neutralOff, tally.neutralHair, tally.friendlyOff, tally.friendlyHair, tally.farthest);
    std::printf("      the first deed's leap differs from before and after: %d; \"each\" differs from what the second brings: %d\n", tally.leapOff, tally.eachOff);
}

}  // namespace

// --- 1. counts, "each" and the first leap, at and past the limit ----------------------------------------------------

// Every way that is done again and again, played through with the game's rule: it must take as often as the
// plan says, the first must do what `before` and `after` say, and every further one what `gain` says.
TEST(c2_fable_rep_counts_come_true_at_and_past_the_limit)
{
    const fl::Index* const index = fulldata::Install();
    if (index == nullptr)
        return;
    const fl::RepRules& rules = Rules(*index);
    const int factions = static_cast<int>(index->factions.factions.size());

    // A pilot whom nobody else minds, at every standing that matters.
    Tally made;
    const double standings[] = {-1.0, -0.95, -0.9000001, -0.9, -0.8999999, -0.6000001, -0.6, -0.5999999, 0.0, 0.5999999};
    for (const double standing : standings)
        for (int faction = 0; faction < factions; ++faction) {
            fl::Situation pilot = Nobody(*index);
            Stand(*index, &pilot, faction, standing);
            char who[48];
            std::snprintf(who, sizeof(who), "made up");
            PlayPlan(*index, rules, pilot, faction, who, &made);
        }
    Report("a made-up pilot at -1, -0.95, +-0.9000001, -0.9, -0.8999999, around -0.6, 0 and 0.5999999", made);
    CHECK(made.ways > 1000);
    CHECK_EQ(made.neutralOff, 0);
    CHECK_EQ(made.friendlyOff, 0);
    CHECK_EQ(made.leapOff, 0);
    CHECK_EQ(made.eachOff, 0);

    // Every faction of every real save, as it stands there.
    Tally real;
    int beyond = 0;
    std::set<std::string> past;
    for (const Save& save : Career(*index)) {
        const std::vector<double> start = fl::StandingsOf(*index, save.pilot);
        for (int faction = 0; faction < factions; ++faction) {
            if (std::fabs(start[At(faction)]) > fl::kStandingLimit + 1e-9) {
                ++beyond;
                char text[160];
                std::snprintf(text, sizeof(text), "%s: %s %.4f", save.file.c_str(), index->factionNames[At(faction)].c_str(), start[At(faction)]);
                past.insert(text);
            }
            PlayPlan(*index, rules, save.pilot, faction, save.file.c_str(), &real);
        }
    }
    for (const std::string& text : past)
        std::printf("      past the limit: %s\n", text.c_str());
    Report("every faction of every real save", real);
    std::printf("      %d standings past the limit in the saves\n", beyond);
    CHECK_EQ(real.neutralOff, 0);
    CHECK_EQ(real.friendlyOff, 0);
    CHECK_EQ(real.leapOff, 0);
    CHECK_EQ(real.eachOff, 0);
}

// At or past +0.90 there is nothing to gain: no way may promise anything, and the page says so.
TEST(c2_fable_rep_nothing_is_promised_at_the_upper_limit)
{
    const fl::Index* const index = fulldata::Install();
    if (index == nullptr)
        return;
    const fl::RepRules& rules = Rules(*index);
    const std::vector<std::string> names = rep::NamesApart(*index);
    const int factions = static_cast<int>(index->factions.factions.size());
    int promised = 0, noVerdict = 0, hair = 0;
    std::string first;
    for (const double standing : {0.8999999, 0.9, 0.9000001, 0.91, 1.0})
        for (int faction = 0; faction < factions; ++faction) {
            fl::Situation pilot = Nobody(*index);
            Stand(*index, &pilot, faction, standing);
            fl::RepQuery query;
            query.faction = faction;
            query.pilot = &pilot;
            query.fights = query.detours = 100000;
            const fl::RepPlan plan = fl::PlanStanding(*index, rules, query);
            const auto promises = [](const fl::RepWay& way) { return way.state == fl::WayState::Open || way.state == fl::WayState::Blocked || way.state == fl::WayState::NotFound; };
            const size_t ways = promises(plan.bribe) + promises(plan.jobs) + plan.fights.size() + plan.detours.size();
            if (ways != 0) {
                if (standing < fl::kStandingLimit)
                    ++hair;  // a hair inside the limit there is still that hair to gain
                else
                    ++promised;
                if (first.empty()) {
                    const rep::Page page = rep::MakePage(*index, rules, names, pilot, nullptr, faction);
                    first = index->factionNames[At(faction)] + " at " + std::to_string(standing) + ": " + std::to_string(ways) + " ways; the first fight reads \"" +
                            (page.fights.empty() ? std::string() : page.fights[0].title + "\", \"" + page.fights[0].gain + "\", \"" + page.fights[0].text) + "\"; jobs \"" +
                            page.jobs.gain + "\", \"" + page.jobs.text + "\"; verdict \"" + page.verdict + "\"";
                }
            }
            const rep::Page page = rep::MakePage(*index, rules, names, pilot, nullptr, faction);
            noVerdict += page.verdict.find("As good as it gets") == std::string::npos;
        }
    std::printf("    at 0.9, 0.9000001, 0.91 and 1: %d plans promise something; at 0.8999999: %d plans still list ways; %d pages without the verdict\n", promised, hair, noVerdict);
    if (!first.empty())
        std::printf("      %s\n", first.c_str());
    CHECK_EQ(promised, 0);
    CHECK_EQ(hair, 0);
    CHECK_EQ(noVerdict, 0);
}

// --- 2. ships until hostile ---------------------------------------------------------------------------------------

TEST(c2_fable_rep_ships_until_hostile_from_every_standing)
{
    const fl::Index* const index = fulldata::Install();
    if (index == nullptr)
        return;
    const fl::RepRules& rules = Rules(*index);
    const std::vector<std::string> names = rep::NamesApart(*index);
    fl::Situation pilot = Nobody(*index);
    for (size_t good = 0; good < index->goodTraded.size(); ++good)
        if (index->goodTraded[good] != 0 && index->goodVolumes[good] > 0.0)
            pilot.cargo.push_back({static_cast<int>(good), 1});  // so that every owner of a market is at stake
    int counts = 0, off = 0, hair = 0, never = 0, wordsOff = 0;
    for (const double standing : {1.0, 0.91, 0.9000001, 0.9, 0.8999999, 0.6, 0.3, 0.0, -0.2, -0.2000001, -0.5999999, -0.6, -1.0}) {
        for (size_t f = 0; f < index->factions.factions.size(); ++f)
            Stand(*index, &pilot, static_cast<int>(f), standing);
        const std::vector<double> start = fl::StandingsOf(*index, pilot);
        for (const fl::Stake& stake : fl::FactionsAtStake(*index, rules, pilot, nullptr)) {
            const double perShip = rules.effects[At(stake.faction)].shipDestroyed;
            const std::vector<double> path =
                Play(rules, start, stake.faction, stake.faction, perShip, kMost, [](double s) { return fl::AttitudeAt(s) == fl::Attitude::Hostile; });
            const int takes = First(path, [](double s) { return fl::AttitudeAt(s) == fl::Attitude::Hostile; });
            ++counts;
            never += takes < 0;
            const int verdict = Compare(stake.shipsToHostile, takes, path, fl::kHostileStanding);
            hair += verdict == 1;
            if (verdict == 2 && ++off <= 12)
                std::printf("      %s at %.7f, %+.4f a ship: says %d, takes %d\n", index->factionNames[At(stake.faction)].c_str(), standing, perShip, stake.shipsToHostile, takes);
            // The sentence must carry the same number.
            const std::string text = rep::StakeText(*index, names, stake, pilot);
            if (stake.nearHostile && stake.shipsToHostile > 1 && text.find("destroy " + fl::FormatNumber(stake.shipsToHostile) + " more") == std::string::npos && ++wordsOff <= 3)
                std::printf("      the sentence does not have the count %d: %s\n", stake.shipsToHostile, text.c_str());
        }
    }
    std::printf("    %d counts of ships until hostile (%d never), %d wrong, %d one apart at the mark; %d sentences without their count\n", counts, never, off, hair, wordsOff);
    CHECK(counts > 300);
    CHECK_EQ(off, 0);
    CHECK_EQ(wordsOff, 0);
}

// --- 3. a bribe from past the limit ----------------------------------------------------------------------------------

// The bribe for the faction itself lifts it to 0.60 from wherever the story left it. A bribe for another faction
// is done once, so its leap is what the page shows: where the faction asked about stands past the limit, that leap
// is the way back to the limit, which any deed at all would bring, plus what the bribe itself is worth.
TEST(c2_fable_rep_a_bribe_from_past_the_limit)
{
    const fl::Index* const index = fulldata::Install();
    if (index == nullptr)
        return;
    const fl::RepRules& rules = Rules(*index);
    const std::vector<std::string> names = rep::NamesApart(*index);
    const int factions = static_cast<int>(index->factions.factions.size());
    int own = 0, ownOff = 0, detours = 0, withTheWayBack = 0, aheadByIt = 0;
    std::set<std::string> lines;
    const auto look = [&](const fl::Situation& pilot, int asked, const char* who) {
        const std::vector<double> start = fl::StandingsOf(*index, pilot);
        if (start[At(asked)] >= -fl::kStandingLimit - 1e-9)
            return;
        fl::RepQuery query;
        query.faction = asked;
        query.pilot = &pilot;
        query.fights = query.detours = 100000;
        query.places = 1;
        const fl::RepPlan plan = fl::PlanStanding(*index, rules, query);
        if (plan.bribe.state == fl::WayState::Open || plan.bribe.state == fl::WayState::Blocked || plan.bribe.state == fl::WayState::NotFound) {
            ++own;
            double played = start[At(asked)];
            for (const fl::StandingChange& one : fl::ApplyChange(rules, asked, fl::kBribedStanding - start[At(asked)], start))
                if (one.faction == asked)
                    played = one.after;
            if (std::fabs(played - fl::kBribedStanding) > 1e-9 || plan.bribe.after != fl::kBribedStanding ||
                std::fabs(plan.bribe.Gain() - (fl::kBribedStanding - start[At(asked)])) > 1e-12 || plan.bribe.untilFriendly != 1)
                ++ownOff;
        }
        const double theWayBack = -fl::kStandingLimit - start[At(asked)];
        for (size_t i = 0; i < plan.detours.size(); ++i) {
            const fl::RepWay& way = plan.detours[i];
            if (way.kind != fl::WayKind::Bribe)
                continue;
            ++detours;
            // Played through: the leap the plan names is the one the rule gives.
            double played = start[At(asked)];
            for (const fl::StandingChange& one : fl::ApplyChange(rules, way.with, std::max(0.0, fl::kBribedStanding - start[At(way.with)]), start))
                if (one.faction == asked)
                    played = one.after;
            CHECK_NEAR(way.after, played, 1e-12);
            const double itself = fl::Times(std::max(0.0, fl::kBribedStanding - start[At(way.with)]), rules.effects[At(way.with)].ShareOf(asked));
            CHECK_NEAR(way.Gain(), itself, 1e-12);
            if (way.Gain() <= itself + 1e-9)
                continue;
            ++withTheWayBack;
            // Is it listed ahead of jobs that bring more each time than the bribe itself does?
            for (size_t j = i + 1; j < plan.detours.size(); ++j)
                if (plan.detours[j].kind == fl::WayKind::Jobs && plan.detours[j].state == way.state && plan.detours[j].Gain() > itself + 1e-9) {
                    ++aheadByIt;
                    char line[400];
                    std::snprintf(line, sizeof(line),
                                  "      %s, %s at %.2f: the bribe for %s is shown as %+.4f (the way back to the limit %+.4f, itself %+.4f) and stands before the jobs of %s at %+.4f each",
                                  who, index->factionNames[At(asked)].c_str(), start[At(asked)], index->factionNames[At(way.with)].c_str(), way.Gain(), theWayBack, itself,
                                  index->factionNames[At(plan.detours[j].with)].c_str(), plan.detours[j].Gain());
                    if (lines.size() < 8)
                        lines.insert(line);
                    break;
                }
        }
    };
    const Save* shown = nullptr;
    for (const Save& save : Career(*index))
        for (int faction = 0; faction < factions; ++faction) {
            look(save.pilot, faction, save.file.c_str());
            if (shown == nullptr && save.pilot.Standing("li_n_grp") < -0.95)
                shown = &save;
        }
    std::printf("    in the real saves: %d bribes through another faction for one past the lower limit, %d shown with the way back to the limit in the leap, %d of those ahead of "
                "jobs that bring more than the bribe itself\n",
                detours, withTheWayBack, aheadByIt);
    for (int faction = 0; faction < factions; ++faction) {
        fl::Situation pilot = Nobody(*index);
        Stand(*index, &pilot, faction, -1.0);
        look(pilot, faction, "made up");
    }
    for (const std::string& line : lines)
        std::printf("%s\n", line.c_str());
    std::printf("    %d bribes for a faction past the lower limit, %d not to 0.60 by the whole way; %d bribes through another faction, %d of them shown with the way back to the limit in the leap, "
                "%d of those ahead of jobs that bring more than the bribe itself\n",
                own, ownOff, detours, withTheWayBack, aheadByIt);
    CHECK(own > 0);
    CHECK_EQ(ownOff, 0);
    // What the page says, for the save in which the story has set the Liberty Navy to -1.
    const int navy = index->factions.Find("li_n_grp");
    if (shown != nullptr && navy >= 0) {
        const rep::Page page = rep::MakePage(*index, rules, names, shown->pilot, nullptr, navy);
        std::printf("    %s, %s at %s: bribe \"%s\" \"%s\"; jobs \"%s\" \"%s\"\n", shown->file.c_str(), page.name.c_str(), rep::Points(page.standing).c_str(), page.bribe.gain.c_str(),
                    page.bribe.text.c_str(), page.jobs.gain.c_str(), page.jobs.text.c_str());
        for (const rep::Way& way : page.fights)
            std::printf("      \"%s\" \"%s\" \"%s\" %s\n", way.title.c_str(), way.gain.c_str(), way.text.c_str(), way.caution.c_str());
        for (const rep::Way& way : page.detours) {
            std::printf("      \"%s\" \"%s\" \"%s\"\n", way.title.c_str(), way.gain.c_str(), way.text.c_str());
            for (size_t i = 0; i < way.effects.size() && i < 3; ++i)
                std::printf("          also changes: %s %s to %s\n", way.effects[i].name.c_str(), way.effects[i].change.c_str(), way.effects[i].after.c_str());
        }
    }
    // The leap of a bribe through another faction should not be told as the bribe's worth where most of it is the way
    // back to the limit: it then stands ahead of ways that bring more.
    CHECK_EQ(aheadByIt, 0);
}

// What the page writes beside "each" is what each further one brings, for every way it lists, in every real save
// and for a pilot at -1 with each faction: the figure is the second deed's, never the first's leap.
TEST(c2_fable_rep_the_page_calls_each_what_each_brings)
{
    const fl::Index* const index = fulldata::Install();
    if (index == nullptr)
        return;
    const fl::RepRules& rules = Rules(*index);
    const std::vector<std::string> names = rep::NamesApart(*index);
    const int factions = static_cast<int>(index->factions.factions.size());
    int ways = 0, wrong = 0, cautions = 0, cautionsWrong = 0;
    const auto look = [&](const fl::Situation& pilot, int asked, const char* who) {
        const std::vector<double> start = fl::StandingsOf(*index, pilot);
        const rep::Page page = rep::MakePage(*index, rules, names, pilot, nullptr, asked);
        std::vector<const rep::Way*> list{&page.jobs};
        for (const rep::Way& way : page.fights)
            list.push_back(&way);
        for (const rep::Way& way : page.detours)
            list.push_back(&way);
        for (const rep::Way* way : list) {
            if (way->with < 0 || way->gain.size() < 5 || way->gain.compare(way->gain.size() - 5, 5, " each") != 0)
                continue;
            const fl::RepEffects& effects = rules.effects[At(way->with)];
            const double change = way->kind == fl::WayKind::Fight ? effects.shipDestroyed : effects.missionDone;
            std::vector<double> now = start;
            double second = 0.0, secondOfTheirs = 0.0;
            for (int times = 0; times < 2; ++times) {
                const double before = now[At(asked)], theirs = now[At(way->with)];
                for (const fl::StandingChange& one : fl::ApplyChange(rules, way->with, change, now))
                    now[At(one.faction)] = one.after;
                second = now[At(asked)] - before;
                secondOfTheirs = now[At(way->with)] - theirs;
            }
            if (now[At(asked)] >= fl::kStandingLimit - 1e-9)
                continue;  // cut at the top
            ++ways;
            if (!Says(way->gain.substr(0, way->gain.size() - 5), second) && ++wrong <= 5)
                std::printf("      %s, %s at %.4f, \"%s\": the page says \"%s\", the second one brings %s\n", who, index->factionNames[At(asked)].c_str(), start[At(asked)],
                            way->title.c_str(), way->gain.c_str(), rep::Signed(second).c_str());
            // "Each ship costs you 0.05 with them."
            const size_t costs = way->caution.find("Each ship costs you ");
            if (costs != std::string::npos && now[At(way->with)] > -fl::kStandingLimit + 1e-9) {
                ++cautions;
                const std::string said = way->caution.substr(costs + 20, way->caution.find(" with them", costs) - costs - 20);
                if (!Says(said, -secondOfTheirs) && ++cautionsWrong <= 5)
                    std::printf("      %s, \"%s\": \"%s\", the second ship costs %s\n", who, way->title.c_str(), way->caution.c_str(), rep::Signed(secondOfTheirs).c_str());
            }
        }
    };
    for (int faction = 0; faction < factions; ++faction)
        for (const double standing : {-1.0, -0.9000001, 0.0}) {
            fl::Situation pilot = Nobody(*index);
            for (int other = 0; other < factions; ++other)
                Stand(*index, &pilot, other, other % 3 == 0 ? 1.0 : other % 3 == 1 ? -1.0 : 0.3);  // the others past the limit too
            Stand(*index, &pilot, faction, standing);
            look(pilot, faction, "made up");
        }
    for (const Save& save : Career(*index))
        for (int faction = 0; faction < factions; ++faction)
            look(save.pilot, faction, save.file.c_str());
    std::printf("    %d ways with \"each\" on the pages, %d with a figure that is not what the second one brings; %d cautions about what a ship costs, %d wrong\n", ways, wrong,
                cautions, cautionsWrong);
    std::filesystem::path folder;
    CHECK(ways > (fulldata::Saves(&folder) ? 1000 : 100));  // the made-up pilots alone have fewer
    CHECK_EQ(wrong, 0);
    CHECK_EQ(cautionsWrong, 0);
}

// --- 4. the figure and the word --------------------------------------------------------------------------------------

namespace {

struct Written {
    int tried = 0, wrongSide = 0, minusZero = 0, pastTheLimit = 0, wrongSign = 0, far = 0;
    std::string first;
};

void Write(double standing, Written* written)
{
    const std::string text = rep::Points(standing);
    const double read = std::atof(text.c_str());
    ++written->tried;
    bool bad = false;
    if (fl::AttitudeAt(read) != fl::AttitudeAt(standing))
        bad = true, ++written->wrongSide;
    if (text == "-0.00" || text == "-0.000")
        bad = true, ++written->minusZero;
    if (std::fabs(standing) <= fl::kStandingLimit && std::fabs(read) > fl::kStandingLimit)
        bad = true, ++written->pastTheLimit;
    if ((standing >= 0.005 && text[0] == '-') || (standing <= -0.005 && text[0] != '-'))
        bad = true, ++written->wrongSign;
    if (std::fabs(read - standing) > 0.005 + 1e-9)
        bad = true, ++written->far;
    if (bad && written->first.empty()) {
        char said[96];
        std::snprintf(said, sizeof(said), "%.17g is written '%s'", standing, text.c_str());
        written->first = said;
    }
}

Written WriteThemAll()
{
    Written written;
    for (const double mark : {-1.0, -fl::kStandingLimit, fl::kHostileStanding, fl::kBoardStanding, fl::kTalkStanding, fl::kBribedStanding, fl::kStandingLimit, 1.0}) {
        for (int i = -10000; i <= 10000; ++i)
            Write(mark + i * 1e-7, &written);
        double below = mark, above = mark;
        for (int i = 0; i < 64; ++i) {  // the doubles next to the mark
            below = std::nextafter(below, -2.0);
            above = std::nextafter(above, 2.0);
            Write(below, &written);
            Write(above, &written);
        }
    }
    for (const double standing : {-0.5999999, 0.5999999, -0.0000001, 0.0000001, -0.0, 0.0, -0.005, -0.0049999, -0.0050001, 0.005, -0.5950001, -0.595, -0.5949999, 0.5949999,
                                  0.595, 0.5950001, -0.5995, -0.59949999, 0.5995, 0.59949999, -0.8950001, 0.8950001, 0.9049999, -0.9049999})
        Write(standing, &written);
    return written;
}

}  // namespace

// Around every mark in steps of a ten-millionth, and the doubles right beside each: the figure is on the side of
// the mark that the word says, never "-0.00", never past the limit for a standing within it, never the other sign.
TEST(c2_fable_rep_points_on_a_fine_grid)
{
    const Written usual = WriteThemAll();
    const Written games = [] {
        const GamesThread here;
        return WriteThemAll();
    }();
    for (const Written* written : {&usual, &games}) {
        std::printf("    %s: of %d standings, %d read as the other side of hostile or friendly, %d are a minus zero, %d read past the limit, %d have the wrong sign, "
                    "%d are further than 0.005 from the standing%s%s\n",
                    written == &usual ? "as usual" : "with the unit as the game sets it", written->tried, written->wrongSide, written->minusZero, written->pastTheLimit,
                    written->wrongSign, written->far, written->first.empty() ? "" : "; the first: ", written->first.c_str());
        CHECK_EQ(written->wrongSide, 0);
        CHECK_EQ(written->minusZero, 0);
        CHECK_EQ(written->pastTheLimit, 0);
        CHECK_EQ(written->wrongSign, 0);
        CHECK_EQ(written->far, 0);
    }
    std::printf("    examples: %s %s %s %s %s %s %s %s\n", rep::Points(-0.5999999).c_str(), rep::Points(-0.6000001).c_str(), rep::Points(0.5999999).c_str(),
                rep::Points(0.6).c_str(), rep::Points(-0.0000001).c_str(), rep::Points(0.8999999).c_str(), rep::Points(0.9000001).c_str(), rep::Points(-1.0).c_str());
}

// What has to come first is said with where the pilot stands now: that figure must be short of the one asked for,
// for every hurdle about a standing, a hair short of each mark and well short of it.
TEST(c2_fable_rep_a_hurdle_never_reads_as_met)
{
    const fl::Index* const index = fulldata::Install();
    if (index == nullptr)
        return;
    const fl::RepRules& rules = Rules(*index);
    const std::vector<std::string> names = rep::NamesApart(*index);
    const int factions = static_cast<int>(index->factions.factions.size());
    int hurdles = 0, met = 0, minusZero = 0;
    std::set<std::string> examples;
    for (const double standing : {-0.2, -0.2000001, -0.2001, -0.204, -0.0000001, -0.0004, -0.004, -0.6, -0.6000001, -0.6004, -1.0})
        for (int faction = 0; faction < factions; ++faction) {
            fl::Situation pilot = Nobody(*index);
            for (int other = 0; other < factions; ++other)
                Stand(*index, &pilot, other, standing);
            fl::RepQuery query;
            const rep::Page page = rep::MakePage(*index, rules, names, pilot, nullptr, faction);
            std::vector<const rep::Way*> list{&page.bribe, &page.jobs};
            for (const rep::Way& way : page.detours)
                list.push_back(&way);
            for (const rep::Way* way : list)
                for (const rep::Place& place : way->places)
                    for (const rep::Hurdle& hurdle : place.first) {
                        const size_t now = hurdle.text.find("(now ");
                        if (now == std::string::npos)
                            continue;
                        ++hurdles;
                        // "First: better than -0.20 with them (now -0.201)." / "First: 0.00 or better with X, whose ... (now -0.001)."
                        const bool orBetter = hurdle.text.find(" or better with ") != std::string::npos;
                        const size_t than = hurdle.text.find("better than ");
                        const double needed = orBetter ? std::atof(hurdle.text.c_str() + hurdle.text.find(": ") + 2) : std::atof(hurdle.text.c_str() + than + 12);
                        const std::string figure = hurdle.text.substr(now + 5, hurdle.text.find(')', now) - now - 5);
                        const double shown = std::atof(figure.c_str());
                        const bool reads = orBetter ? shown >= needed : shown > needed;
                        minusZero += figure == "-0.00" || figure == "-0.000";
                        if (reads || figure == "-0.00" || figure == "-0.000") {
                            ++met;
                            if (examples.size() < 6)
                                examples.insert(hurdle.text);
                        } else if (examples.size() < 4 && (standing == -0.2000001 || standing == -0.0000001 || standing == -0.6000001)) {
                            examples.insert(hurdle.text);
                        }
                    }
        }
    for (const std::string& text : examples)
        std::printf("      %s\n", text.c_str());
    std::printf("    %d hurdles about a standing; %d whose figures read as met already, %d with a minus zero\n", hurdles, met, minusZero);
    CHECK(hurdles > 500);
    CHECK_EQ(met, 0);
}

// --- 5. whose man a visitor is ----------------------------------------------------------------------------------------

// mbases.ini read a second time, by its sections alone: the people with a bribe or a job, each with the faction of
// the [BaseFaction] that lists them (the first that the game can draw), the staff by the rooms' fixtures.
TEST(c2_fable_rep_people_are_of_the_faction_that_lists_them)
{
    const fl::Index* const index = fulldata::Install();
    if (index == nullptr)
        return;
    const fl::RepRules& rules = Rules(*index);
    fl::IniFile ini;
    std::string error;
    CHECK(fl::LoadIni(index->files.dataDir / "MISSIONS" / "mbases.ini", &ini, &error));

    struct Person {
        std::string faction, own;
        bool staff = false, listed = false, drawn = true, room = true;
        size_t bribes = 0, jobs = 0;
        int line = 0;
    };
    std::map<std::pair<std::string, std::string>, Person> expected;
    int sections = 0, noWeight = 0, zeroWeight = 0, twice = 0, staffAndListed = 0, neither = 0, differ = 0, noRoom = 0;
    for (size_t i = 0; i < ini.sections.size();) {
        if (!ini.sections[i].Is("MBase")) {
            ++i;
            continue;
        }
        const std::string base = fl::ToLower(ini.sections[i].Str("nickname"));
        size_t end = i + 1;
        while (end < ini.sections.size() && !ini.sections[end].Is("MBase"))
            ++end;
        std::map<std::string, std::vector<std::pair<std::string, bool>>> lists;  // visitor: the factions that list them, and whether each is drawn
        std::set<std::string> fixtures, rooms;
        for (size_t s = i + 1; s < end; ++s) {
            const fl::IniSection& section = ini.sections[s];
            if (section.Is("BaseFaction")) {
                ++sections;
                const bool weight = section.Find("weight") != nullptr;
                noWeight += !weight;
                zeroWeight += weight && section.Num("weight") <= 0.0;
                for (const fl::IniEntry* npc : section.All("npc"))
                    lists[fl::ToLower(npc->Str())].push_back({fl::ToLower(section.Str("faction")), !weight || section.Num("weight") > 0.0});
            } else if (section.Is("MRoom")) {
                rooms.insert(fl::ToLower(section.Str("nickname")));
                for (const fl::IniEntry* fixture : section.All("fixture"))
                    fixtures.insert(fl::ToLower(fixture->Str()));
            }
        }
        for (size_t s = i + 1; s < end; ++s) {
            const fl::IniSection& section = ini.sections[s];
            if (!section.Is("GF_NPC") || (section.All("bribe").empty() && section.All("misn").empty()))
                continue;
            const std::string nickname = fl::ToLower(section.Str("nickname"));
            Person person;
            person.own = person.faction = fl::ToLower(section.Str("affiliation"));
            person.staff = fixtures.count(nickname) != 0;
            person.bribes = section.All("bribe").size();
            person.jobs = section.All("misn").size();
            person.line = section.line;
            const auto listed = lists.find(nickname);
            if (listed != lists.end()) {
                person.listed = true;
                twice += listed->second.size() > 1;
                const auto drawn = std::find_if(listed->second.begin(), listed->second.end(), [](const std::pair<std::string, bool>& one) { return one.second; });
                person.drawn = drawn != listed->second.end();
                person.faction = person.drawn ? drawn->first : listed->second.front().first;
            }
            const std::vector<const fl::IniEntry*> where = section.All("room");
            person.room = where.empty() || rooms.empty() ||
                          std::any_of(where.begin(), where.end(), [&rooms](const fl::IniEntry* room) { return rooms.count(fl::ToLower(room->Str())) != 0; });
            staffAndListed += person.staff && person.listed;
            neither += !person.staff && !person.listed;
            noRoom += !person.staff && !person.room;
            if (person.faction != person.own) {
                ++differ;
                std::printf("      %s at %s (mbases.ini l. %d): its own section says %s, listed by %s\n", nickname.c_str(), base.c_str(), person.line, person.own.c_str(),
                            person.faction.c_str());
            }
            expected[{base, nickname}] = person;
        }
        i = end;
    }

    std::map<std::pair<std::string, std::string>, const fl::RepPerson*> kept;
    for (const fl::RepBase& at : rules.bases)
        for (const fl::RepPerson& person : at.people)
            kept[{fl::ToLower(index->universe.bases[At(at.base)].nickname), fl::ToLower(person.nickname)}] = &person;

    int missing = 0, explained = 0, wrongFaction = 0, wrongStaff = 0, wrongCount = 0, extra = 0;
    for (const auto& [key, person] : expected) {
        const auto found = kept.find(key);
        if (found == kept.end()) {
            // Left out with reason: nobody ever meets them, or the index does not know the base or the faction.
            const bool never = (!person.staff && !person.listed) || (!person.staff && (!person.drawn || !person.room));
            const bool unknown = index->universe.FindBase(key.first) < 0 || index->factions.Find(person.faction) < 0;
            if (never || unknown) {
                ++explained;
            } else if (++missing <= 5) {
                std::printf("      not kept: %s at %s (l. %d)\n", key.second.c_str(), key.first.c_str(), person.line);
            }
            continue;
        }
        const fl::RepPerson& has = *found->second;
        const std::string faction = has.faction >= 0 ? fl::ToLower(index->factions.factions[At(has.faction)].nickname) : std::string("?");
        if (faction != person.faction && ++wrongFaction <= 5)
            std::printf("      %s at %s: kept as %s, the file's lists say %s\n", key.second.c_str(), key.first.c_str(), faction.c_str(), person.faction.c_str());
        wrongStaff += has.staff != person.staff;
        wrongCount += has.bribes.size() > person.bribes || has.jobs.size() > person.jobs || (has.bribes.empty() && has.jobs.empty());
    }
    for (const auto& [key, person] : kept)
        if (expected.count(key) == 0 && ++extra <= 5)
            std::printf("      kept, but not in the file with a bribe or a job: %s at %s\n", key.second.c_str(), key.first.c_str());
    std::printf("    mbases.ini: %zu people with a bribe or a job, %zu kept; %d left out for a reason, %d missing, %d kept that the file has not\n", expected.size(), kept.size(),
                explained, missing, extra);
    std::printf("      faction other than the lists say: %d; staff or visitor wrong: %d; more bribes or jobs than the file has, or none: %d\n", wrongFaction, wrongStaff, wrongCount);
    std::printf("      in the file: %d [BaseFaction], %d without a weight, %d with weight 0 or less; people listed by two: %d, staff who are also listed: %d, neither staff "
                "nor listed: %d, visitors without a room of the base: %d; own section differs from the list: %d\n",
                sections, noWeight, zeroWeight, twice, staffAndListed, neither, noRoom, differ);
    CHECK(expected.size() > 500);
    CHECK_EQ(missing, 0);
    CHECK_EQ(extra, 0);
    CHECK_EQ(wrongFaction, 0);
    CHECK_EQ(wrongStaff, 0);
    CHECK_EQ(wrongCount, 0);
}

// --- 6. stations the story has closed ----------------------------------------------------------------------------------

namespace {

// Read anew from the systems' files: for each base the objects in space that lead into it.
struct Doors {
    std::vector<std::set<int>> ofObject;                     // by object, the bases it leads into
    std::unordered_map<uint32_t, std::vector<int>> byId;     // the same by the object's id
    std::unordered_map<uint32_t, std::string> names;         // every object's name by its id
    std::set<uint32_t> jumps;
    int both = 0, differ = 0;                                // objects with `base` and `dock_with`, and those where the two differ
};

const Doors& AllDoors(const fl::Index& index)
{
    static Doors doors;
    static bool read = false;
    if (read)
        return doors;
    read = true;
    for (const fl::System& system : index.universe.systems) {
        fl::IniFile ini;
        std::string error;
        if (system.file.empty() || !fl::LoadIni(system.file, &ini, &error))
            continue;
        for (const fl::IniSection& section : ini.sections) {
            if (!section.Is("Object"))
                continue;
            const uint32_t id = fl::CreateId(section.Str("nickname"));
            doors.names[id] = std::string(section.Str("nickname"));
            if (!section.Str("goto").empty())
                doors.jumps.insert(id);
            const std::string base(section.Str("base")), dock(section.Str("dock_with"));
            doors.both += !base.empty() && !dock.empty();
            doors.differ += !base.empty() && !dock.empty() && !fl::EqualsNoCase(base, dock);
            for (const std::string& name : {base, dock}) {
                const int found = name.empty() ? -1 : index.universe.FindBase(name);
                if (found >= 0 && std::find(doors.byId[id].begin(), doors.byId[id].end(), found) == doors.byId[id].end())
                    doors.byId[id].push_back(found);
            }
        }
    }
    return doors;
}

}  // namespace

// What a save's list of locked objects closes, worked out a second time from the systems' files, against
// Situation::closedBases; and then every place the planner and the page name.
TEST(c2_fable_rep_closed_stations)
{
    const fl::Index* const index = fulldata::Install();
    if (index == nullptr)
        return;
    const fl::RepRules& rules = Rules(*index);
    const std::vector<std::string> names = rep::NamesApart(*index);
    const Doors& doors = AllDoors(*index);
    const int factions = static_cast<int>(index->factions.factions.size());
    std::printf("    objects that name a base twice (base and dock_with): %d, with two different bases: %d\n", doors.both, doors.differ);

    int withClosed = 0, wrongSet = 0, unexplained = 0;
    int placesAtClosed = 0, usable = 0, withoutTheWord = 0, openOnClosed = 0, stakesAtClosed = 0, firstIsClosed = 0, firstCouldBeOther = 0;
    std::set<std::string> said;
    for (const Save& save : Career(*index)) {
        // 1. The set itself.
        std::set<int> closed;
        int other = 0;
        std::string otherNames;
        for (const uint32_t id : save.raw.lockedGates) {
            const auto leads = doors.byId.find(id);
            if (leads != doors.byId.end() && !leads->second.empty()) {
                closed.insert(leads->second.begin(), leads->second.end());
            } else if (doors.jumps.count(id) == 0) {
                ++other;
                const auto name = doors.names.find(id);
                otherNames += (otherNames.empty() ? "" : ", ") + (name != doors.names.end() ? name->second : "id " + std::to_string(id));
            }
        }
        std::set<int> has;
        for (size_t base = 0; base < save.pilot.closedBases.size(); ++base)
            if (save.pilot.closedBases[base] != 0)
                has.insert(static_cast<int>(base));
        if (has != closed) {
            ++wrongSet;
            std::printf("      %s: closedBases has %zu, the files give %zu\n", save.file.c_str(), has.size(), closed.size());
        }
        if (other > 0) {
            unexplained += other;
            std::printf("      %s: %d locked objects that are neither a jump nor lead into a base: %s\n", save.file.c_str(), other, otherNames.c_str());
        }
        if (closed.empty())
            continue;
        ++withClosed;
        std::string list;
        for (const int base : closed)
            list += (list.empty() ? "" : ", ") + index->baseNames[At(base)];
        std::printf("      %s (%s %d): closed: %s; docked at %s%s\n", save.file.c_str(), save.pilot.mission.c_str(), save.pilot.missionNum, list.c_str(),
                    save.pilot.base >= 0 ? index->baseNames[At(save.pilot.base)].c_str() : "nothing", closed.count(save.pilot.base) != 0 ? ", which is closed" : "");

        // 2. Every place named, for the pilot as saved and for one whom nobody minds, with all bases known and
        // with those the pilot knows.
        fl::Situation nobody = save.pilot;
        nobody.standing.clear();
        nobody.money = 1e7;
        for (const fl::Situation* pilot : {&save.pilot, static_cast<const fl::Situation*>(&nobody)})
            for (const fl::Known* known : {&save.known, static_cast<const fl::Known*>(nullptr)}) {
                for (int faction = 0; faction < factions; ++faction) {
                    for (const size_t places : {size_t(3), size_t(100000)}) {
                        fl::RepQuery query;
                        query.faction = faction;
                        query.pilot = pilot;
                        query.known = known;
                        query.places = places;
                        query.detours = 100000;
                        const fl::RepPlan plan = fl::PlanStanding(*index, rules, query);
                        std::vector<const fl::RepWay*> ways{&plan.bribe, &plan.jobs};
                        for (const fl::RepWay& way : plan.detours)
                            ways.push_back(&way);
                        for (const fl::RepWay* way : ways) {
                            for (const fl::RepPlace& place : way->places) {
                                if (closed.count(place.base) == 0 || place.base == pilot->base)
                                    continue;
                                ++placesAtClosed;
                                const bool word = std::any_of(place.first.begin(), place.first.end(), [](const fl::Hurdle& h) { return h.need == fl::Need::ClosedByStory; });
                                withoutTheWord += !word;
                                if (place.Usable()) {
                                    ++usable;
                                    said.insert(save.file + ": " + index->factionNames[At(faction)] + " at " + index->baseNames[At(place.base)]);
                                }
                            }
                            if (way->state == fl::WayState::Open && !way->places.empty() && closed.count(way->places[0].base) != 0 && way->places[0].base != pilot->base)
                                ++openOnClosed;
                            // A way that is blocked: is the first place one that only the story opens, while another needs
                            // something the pilot can do?
                            if (places > 3 && way->state == fl::WayState::Blocked && closed.count(way->places[0].base) != 0 && way->places[0].base != pilot->base) {
                                ++firstIsClosed;
                                const bool another = std::any_of(way->places.begin(), way->places.end(), [&](const fl::RepPlace& place) {
                                    return std::none_of(place.first.begin(), place.first.end(), [](const fl::Hurdle& h) {
                                        return h.need == fl::Need::ClosedByStory || h.need == fl::Need::WayThere || h.need == fl::Need::LaterInStory;
                                    });
                                });
                                firstCouldBeOther += another;
                            }
                        }
                    }
                }
                // 3. What is at stake: of a faction that is not hostile, no base the story has closed.
                fl::Situation loaded = *pilot;
                for (size_t good = 0; good < index->goodTraded.size(); ++good)
                    if (index->goodTraded[good] != 0 && index->goodVolumes[good] > 0.0)
                        loaded.cargo.push_back({static_cast<int>(good), 1});
                for (const fl::Stake& stake : fl::FactionsAtStake(*index, rules, loaded, known)) {
                    if (stake.attitude == fl::Attitude::Hostile)
                        continue;
                    for (const std::vector<int>* owned : {&stake.bases, &stake.markets})
                        for (const int base : *owned)
                            if (closed.count(base) != 0 && base != pilot->base) {
                                ++stakesAtClosed;
                                said.insert(save.file + ": at stake: " + index->factionNames[At(stake.faction)] + " at " + index->baseNames[At(base)]);
                            }
                }
            }
    }
    for (const std::string& text : said)
        std::printf("      %s\n", text.c_str());
    std::printf("    %d saves with something closed; the set differs from the files in %d saves; %d locked objects unexplained\n", withClosed, wrongSet, unexplained);
    std::printf("    %d bribes and jobs named at closed stations: %d of use now, %d without the hurdle; %d ways open with a closed station first; %d times at stake\n",
                placesAtClosed, usable, withoutTheWord, openOnClosed, stakesAtClosed);
    std::printf("    %d blocked ways name a closed station first; %d of them also have a place where only the pilot's own doing is wanted\n", firstIsClosed, firstCouldBeOther);
    CHECK_EQ(wrongSet, 0);
    CHECK(placesAtClosed > 0 || withClosed == 0);
    CHECK_EQ(usable, 0);
    CHECK_EQ(withoutTheWord, 0);
    CHECK_EQ(openOnClosed, 0);
    CHECK_EQ(stakesAtClosed, 0);
}

// Docked at a station the story has closed (as on Planet Manhattan when Liberty turns on the pilot): what the page says
// about the bribes and jobs there.
TEST(c2_fable_rep_docked_at_a_closed_station)
{
    const fl::Index* const index = fulldata::Install();
    if (index == nullptr)
        return;
    const fl::RepRules& rules = Rules(*index);
    const std::vector<std::string> names = rep::NamesApart(*index);
    const int factions = static_cast<int>(index->factions.factions.size());
    int here = 0, usableHere = 0, hurdleHere = 0;
    std::set<std::string> lines;
    const auto look = [&](const fl::Situation& pilot, const char* who) {
        for (int faction = 0; faction < factions; ++faction) {
            const rep::Page page = rep::MakePage(*index, rules, names, pilot, nullptr, faction);
            for (const rep::Way* way : {&page.bribe, &page.jobs})
                for (const rep::Place& place : way->places) {
                    if (place.base != pilot.base)
                        continue;
                    ++here;
                    usableHere += place.first.empty();
                    bool word = false;
                    std::string first;
                    for (const rep::Hurdle& hurdle : place.first) {
                        word = word || hurdle.text.find("closed by the story") != std::string::npos;
                        first += " " + hurdle.text;
                    }
                    hurdleHere += word;
                    if (lines.size() < 6)
                        lines.insert(std::string(who) + ": " + page.name + ", \"" + way->title + "\" " + way->gain + ": " + place.name + ", " + place.distance + ". " + place.who + first);
                }
        }
    };
    int docked = 0;
    for (const Save& save : Career(*index)) {
        if (!save.pilot.Closed(save.pilot.base))
            continue;
        ++docked;
        look(save.pilot, save.file.c_str());
    }
    // A made-up one: whom nobody minds, on Planet Manhattan with its ring closed.
    fl::Situation pilot = Nobody(*index);
    pilot.base = index->universe.FindBase("Li01_01_Base");
    if (pilot.base >= 0) {
        pilot.closedBases[At(pilot.base)] = 1;
        look(pilot, "made up");
    }
    for (const std::string& line : lines)
        std::printf("      %s\n", line.c_str());
    std::printf("    %d real saves are docked at a closed station; %d bribes and jobs named at the station one is docked at: %d of use now, %d with the story's hurdle\n", docked,
                here, usableHere, hurdleHere);
    CHECK(here > 0);
}

// --- 7. the order of the ways --------------------------------------------------------------------------------------------

namespace {

long long Hair(double value) { return std::llround(value / 1e-6); }

// The order as a key: what repplan.cpp's Better and the fights' own rule compare, one after the other.
struct Key {
    int state = 0;
    bool notHostile = false;  // fights only: those hostile already come first
    long long gain = 0;       // larger first
    int jumps = 0;
    std::string name;
    int with = 0, kind = 0;
};

Key KeyOf(const fl::Index& index, const std::vector<double>& standings, const fl::RepWay& way, bool fight)
{
    Key key;
    key.state = static_cast<int>(way.state);
    key.notHostile = fight && fl::AttitudeAt(standings[At(way.with)]) != fl::Attitude::Hostile;
    key.gain = -Hair(way.Gain());
    key.jumps = way.places.empty() || way.places[0].jumps < 0 ? INT_MAX : way.places[0].jumps;
    key.name = index.factionNames[At(way.with)];
    key.with = way.with;
    key.kind = static_cast<int>(way.kind);
    return key;
}

bool Before(const Key& a, const Key& b)
{
    if (a.state != b.state)
        return a.state < b.state;
    if (a.notHostile != b.notHostile)
        return b.notHostile;
    if (a.gain != b.gain)
        return a.gain < b.gain;
    if (a.jumps != b.jumps)
        return a.jumps < b.jumps;
    if (fl::LessNoCase(a.name, b.name) || fl::LessNoCase(b.name, a.name))
        return fl::LessNoCase(a.name, b.name);
    return std::tie(a.with, a.kind) < std::tie(b.with, b.kind);
}

std::string Order(const fl::RepPlan& plan)
{
    std::string text;
    for (const fl::RepWay& way : plan.fights)
        text += "f" + std::to_string(way.with) + ",";
    for (const fl::RepWay& way : plan.detours)
        text += (way.kind == fl::WayKind::Bribe ? "b" : "j") + std::to_string(way.with) + ",";
    return text;
}

}  // namespace

// The lists of fights and of ways through others are in the order of one key (so any three have one order, and no two
// are left to chance), the same when made twice and with the unit as the game sets it; and the key itself is tried on
// random threes, with gains a fraction of a hair apart among them.
TEST(c2_fable_rep_order_of_ways)
{
    const fl::Index* const index = fulldata::Install();
    if (index == nullptr)
        return;
    const fl::RepRules& rules = Rules(*index);
    const int factions = static_cast<int>(index->factions.factions.size());
    int lists = 0, outOfOrder = 0, ties = 0, unlike = 0, unlikeOnGamesThread = 0;
    std::vector<Key> keys;
    const auto look = [&](const fl::Situation& pilot, const fl::Known* known, int faction) {
        fl::RepQuery query;
        query.faction = faction;
        query.pilot = &pilot;
        query.known = known;
        query.fights = query.detours = 100000;
        query.places = 1;
        const fl::RepPlan plan = fl::PlanStanding(*index, rules, query);
        const std::vector<double> standings = fl::StandingsOf(*index, pilot);
        for (const bool fight : {true, false}) {
            const std::vector<fl::RepWay>& list = fight ? plan.fights : plan.detours;
            ++lists;
            std::vector<Key> made;
            for (const fl::RepWay& way : list)
                made.push_back(KeyOf(*index, standings, way, fight));
            for (size_t i = 0; i + 1 < made.size(); ++i) {
                outOfOrder += Before(made[i + 1], made[i]);
                ties += !Before(made[i], made[i + 1]) && !Before(made[i + 1], made[i]);
            }
            if (keys.size() < 60000)
                keys.insert(keys.end(), made.begin(), made.end());
        }
        const std::string order = Order(plan);
        unlike += Order(fl::PlanStanding(*index, rules, query)) != order;
        const std::string games = [&] {
            const GamesThread here;
            return Order(fl::PlanStanding(*index, rules, query));
        }();
        unlikeOnGamesThread += games != order;
    };
    for (const Save& save : Career(*index))
        for (int faction = 0; faction < factions; ++faction) {
            look(save.pilot, nullptr, faction);
            look(save.pilot, &save.known, faction);
        }
    for (const double standing : {-1.0, -0.7, 0.0})
        for (int faction = 0; faction < factions; ++faction) {
            fl::Situation pilot = Nobody(*index);
            for (int other = 0; other < factions; ++other)
                Stand(*index, &pilot, other, other % 2 == 0 ? standing : -0.65);
            look(pilot, nullptr, faction);
        }
    std::printf("    %d lists of ways: %d neighbours out of the key's order, %d neighbours the key cannot tell apart; made twice %d differ, with the unit as the game sets it %d differ\n",
                lists, outOfOrder, ties, unlike, unlikeOnGamesThread);
    std::filesystem::path folder;
    CHECK(lists > (fulldata::Saves(&folder) ? 1000 : 100));  // the made-up pilots alone have fewer
    CHECK_EQ(outOfOrder, 0);
    CHECK_EQ(ties, 0);
    CHECK_EQ(unlike, 0);
    CHECK_EQ(unlikeOnGamesThread, 0);

    // The key on random threes: real ways, and copies of them with gains moved by parts of a hair and names and
    // distances made equal, where the old rule (a difference of more than a hair) had no single order.
    std::mt19937 random(20261227);
    const size_t real = keys.size();
    for (size_t i = 0; i < real && i < 20000; ++i) {
        Key copy = keys[random() % real];
        copy.gain += static_cast<long long>(random() % 3) - 1;
        if (random() % 2 == 0)
            copy.jumps = static_cast<int>(random() % 3);
        if (random() % 2 == 0)
            copy.name = keys[random() % real].name;
        if (random() % 4 == 0)
            copy.with = keys[random() % real].with;
        keys.push_back(copy);
    }
    int threes = 0, notOnce = 0, bothWays = 0, notCarried = 0, equalNotCarried = 0;
    for (int i = 0; i < 2000000 && !keys.empty(); ++i) {
        const Key &a = keys[random() % keys.size()], &b = keys[random() % keys.size()], &c = keys[random() % keys.size()];
        ++threes;
        notOnce += Before(a, a);
        bothWays += Before(a, b) && Before(b, a);
        notCarried += Before(a, b) && Before(b, c) && !Before(a, c);
        const bool ab = !Before(a, b) && !Before(b, a), bc = !Before(b, c) && !Before(c, b), ac = !Before(a, c) && !Before(c, a);
        equalNotCarried += ab && bc && !ac;
    }
    std::printf("    the key on %d random threes of %zu ways: before itself %d, both ways %d, not carried over %d, equal not carried over %d\n", threes, keys.size(), notOnce,
                bothWays, notCarried, equalNotCarried);
    CHECK_EQ(notOnce + bothWays + notCarried + equalNotCarried, 0);

    // Gains a fraction of a hair apart, as sums leave them: by whole hairs, three have one order.
    int hairThrees = 0, hairBroken = 0;
    for (int i = 0; i < 200000; ++i) {
        const double base = (static_cast<int>(random() % 2000) - 1000) * 1e-3;
        const double x = base + (random() % 4001) * 1e-9, y = base + (random() % 4001) * 1e-9, z = base + (random() % 4001) * 1e-9;
        const auto before = [](double p, double q) { return Hair(p) > Hair(q); };
        const auto same = [](double p, double q) { return Hair(p) == Hair(q); };
        ++hairThrees;
        hairBroken += (before(x, y) && before(y, z) && !before(x, z)) || (same(x, y) && same(y, z) && !same(x, z));
    }
    std::printf("    %d threes of gains within four hairs of each other: %d without one order\n", hairThrees, hairBroken);
    CHECK_EQ(hairBroken, 0);
}
