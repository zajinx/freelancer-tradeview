// Written by the first of the two who reviewed standing and smuggling, before what they found was put
// right. Each test states what should hold. (Where the second reviewer's tests in test_review_r2.cpp ask
// for the same and more, only theirs are kept.)
#include "testing.h"

#include <algorithm>
#include <cmath>
#include <cstdio>
#include <set>
#include <string>
#include <vector>

#include "fixtures/smuggle/install.h"
#include "fldata/flhash.h"
#include "fldata/ini_reader.h"
#include "fldata/reprules.h"
#include "fldata/savegame.h"
#include "fulldata.h"
#include "plugin/ui/black_market_model.h"

namespace {

namespace sm = tv::ui::smuggling;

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
        CHECK(fl::LoadVisited(folder / entry.fileName, &visited, &error));
        save.known = fl::MakeKnown(index.universe, visited);
        saves.push_back(std::move(save));
    }
    return saves;
}

const fl::PatrolMap& FullPatrols(const fl::Index& index)
{
    static fl::PatrolMap map;
    static bool loaded = false;
    if (!loaded)
        fl::LoadPatrols(index, &map);
    loaded = true;
    return map;
}

const fl::RepRules& FullRules(const fl::Index& index)
{
    static fl::RepRules rules;
    static bool loaded = false;
    if (!loaded)
        fl::LoadRepRules(index.files.dataDir, index.factions, index.universe, &rules);
    loaded = true;
    return rules;
}

const char* BaseName(const fl::Index& index, int base) { return index.baseNames[static_cast<size_t>(base)].c_str(); }

// The stations of this install that the real saves name among what is closed, and the base each leads to.
struct Station {
    const char* object;
    const char* base;
};
constexpr Station kStations[] = {{"Li01_03", "Li01_03_base"}, {"Li01_08", "Li01_08_base"}, {"Li01_09", "Li01_09_base"}, {"Dock_Ring_Li01_01", "Li01_01_Base"}};

std::set<int> ClosedBases(const fl::Index& index, const fl::Pilot& pilot)
{
    std::set<int> closed;
    for (const Station& station : kStations)
        if (pilot.lockedGates.count(fl::CreateId(station.object)) != 0)
            closed.insert(index.universe.FindBase(station.base));
    return closed;
}

}  // namespace

// "On the way back" needs a way back.
TEST(review_cargo_for_the_way_back_has_a_way_back)
{
    const fl::Index* index = fulldata::Install();
    if (index == nullptr) return;
    const fl::PatrolMap& patrols = FullPatrols(*index);
    int without = 0, offered = 0;
    size_t oneWay = 0;
    for (const Save& save : Career(*index))
        for (const fl::Known* known : {&save.known, static_cast<const fl::Known*>(nullptr)}) {
            const sm::Asker asker = sm::MakeAsker(*index, &patrols, known, &save.pilot);
            const fl::HopTable hops = fl::CountHops(index->universe, asker.rules.Travel());
            const int systems = static_cast<int>(index->universe.systems.size());
            size_t here = 0;
            for (int a = 0; a < systems; ++a)
                for (int b = 0; b < systems; ++b)
                    here += hops.Count(a, b) >= 0 && hops.Count(b, a) < 0;
            oneWay = std::max(oneWay, here);
            const sm::Offers offers = sm::FindOffers(asker);
            for (const std::vector<fl::RunOffer>* list : {&offers.open, &offers.closed})
                for (const fl::RunOffer& run : *list) {
                    if (run.back.good < 0)
                        continue;
                    ++offered;
                    const auto system = [&](int base) { return index->universe.bases[static_cast<size_t>(base)].system; };
                    if (hops.Count(system(run.run.sellBase), system(run.run.buyBase)) < 0) {
                        ++without;
                        std::printf("    %s%s: %s > %s: no way back\n", save.file.c_str(), known != nullptr ? "" : " (everything)", BaseName(*index, run.run.buyBase), BaseName(*index, run.run.sellBase));
                    }
                }
        }
    std::printf("    %d loads for the way back, %d without one; at most %zu pairs of systems with a way in one direction only\n", offered, without, oneWay);
    CHECK_EQ(without, 0);
}

// Doing it that often, one after the other by the game's own rule, must take as often as the page says.
TEST(review_counts_until_neutral_come_true)
{
    const fl::Index* index = fulldata::Install();
    if (index == nullptr) return;
    const fl::RepRules& rules = FullRules(*index);
    int counts = 0, off = 0, beyond = 0;
    std::set<std::string> lines;
    for (const Save& save : Career(*index)) {
        const std::vector<double> start = fl::StandingsOf(*index, save.pilot);
        for (size_t f = 0; f < start.size(); ++f) {
            const bool past = std::fabs(start[f]) > fl::kStandingLimit + 1e-6;
            beyond += past;
            fl::RepQuery query;
            query.faction = static_cast<int>(f);
            query.pilot = &save.pilot;
            query.known = nullptr;
            query.fights = query.detours = 1000;
            const fl::RepPlan plan = fl::PlanStanding(*index, rules, query);
            std::vector<fl::RepWay> ways = plan.fights;
            ways.push_back(plan.jobs);
            for (const fl::RepWay& way : plan.detours)
                if (way.kind == fl::WayKind::Jobs)
                    ways.push_back(way);
            for (const fl::RepWay& way : ways) {
                if (way.state == fl::WayState::None || way.state == fl::WayState::NotNeeded || way.untilNeutral <= 0)
                    continue;
                const fl::RepEffects& effects = rules.effects[static_cast<size_t>(way.with)];
                const double change = way.kind == fl::WayKind::Fight ? effects.shipDestroyed : effects.missionDone;
                std::vector<double> now = start;
                int times = 0;
                while (times < 3000 && fl::AttitudeAt(now[f]) == fl::Attitude::Hostile) {
                    for (const fl::StandingChange& one : fl::ApplyChange(rules, way.with, change, now))
                        now[static_cast<size_t>(one.faction)] = one.after;
                    ++times;
                }
                ++counts;
                if (std::abs(times - way.untilNeutral) > 1) {
                    ++off;
                    char line[256];
                    std::snprintf(line, sizeof(line), "      %s at %.3f, %s %s: gain %.4f a time, says %d, takes %d", index->factionNames[f].c_str(), start[f],
                                  way.kind == fl::WayKind::Fight ? "fight" : "jobs of", index->factionNames[static_cast<size_t>(way.with)].c_str(), way.Gain(), way.untilNeutral, times);
                    lines.insert(line);
                }
            }
        }
    }
    int shown = 0;
    for (const std::string& line : lines)
        if (++shown <= 25)
            std::printf("%s\n", line.c_str());
    std::printf("    %d counts, %d off by more than one; %d standings beyond the limit in all saves\n", counts, off, beyond);
    CHECK_EQ(off, 0);
}

// The same with a pilot whom Liberty does not mind: everything else as in the save.
TEST(review_a_closed_station_is_not_said_to_be_of_use_now)
{
    const fl::Index* index = fulldata::Install();
    if (index == nullptr) return;
    const fl::RepRules& rules = FullRules(*index);
    int usable = 0, atClosed = 0;
    bool anyClosed = false;
    for (const Save& save : Career(*index)) {
        const std::set<int> closed = ClosedBases(*index, save.raw);
        if (closed.empty())
            continue;
        anyClosed = true;
        fl::Situation pilot = save.pilot;
        pilot.standing.clear();  // neutral to everyone
        pilot.money = 1e6;
        std::set<std::string> said;
        for (const fl::Known* known : {&save.known, static_cast<const fl::Known*>(nullptr)})
            for (size_t f = 0; f < index->factions.factions.size(); ++f) {
                fl::RepQuery query;
                query.faction = static_cast<int>(f);
                query.pilot = &pilot;
                query.known = known;
                query.places = 1000;
                const fl::RepPlan plan = fl::PlanStanding(*index, rules, query);
                for (const fl::RepWay* way : {&plan.bribe, &plan.jobs})
                    for (const fl::RepPlace& place : way->places) {
                        if (closed.count(place.base) == 0 || place.base == pilot.base)
                            continue;
                        ++atClosed;
                        if (place.Usable()) {
                            ++usable;
                            said.insert(index->factionNames[f] + " at " + BaseName(*index, place.base));
                        }
                    }
            }
        for (const std::string& text : said)
            std::printf("    %s: usable now: %s\n", save.file.c_str(), text.c_str());
    }
    std::printf("    %d bribes and jobs at stations that are closed, %d of them said to be of use now\n", atClosed, usable);
    CHECK(atClosed > 0 || !anyClosed);
    CHECK_EQ(usable, 0);
}

// The gates back are closed to the pilot: there is a way there and none home.
TEST(review_no_cargo_home_where_there_is_no_way_home)
{
    using namespace smuggle_install;
    static fl::PatrolMap patrols;
    fl::LoadPatrols(Made(), &patrols);
    fl::Situation pilot;
    pilot.hold = 40;
    pilot.money = 10000.0;
    pilot.system = System("Sa01");
    pilot.closedJumps.assign(Made().universe.jumps.size(), 0);
    for (size_t i = 0; i < Made().universe.jumps.size(); ++i)
        if (Made().universe.jumps[i].from == System("Sd01"))
            pilot.closedJumps[i] = 1;
    const sm::Asker asker = sm::MakeAsker(Made(), &patrols, nullptr, &pilot);
    const fl::HopTable hops = fl::CountHops(Made().universe, asker.rules.Travel());
    CHECK(hops.Count(System("Sa01"), System("Sd01")) > 0 && hops.Count(System("Sd01"), System("Sa01")) < 0);
    for (const fl::RunOffer& run : sm::FindOffers(asker).open)
        if (run.run.sellBase == Base("Sd01_01_Base")) {
            std::printf("    %s > %s: %s\n", BaseName(Made(), run.run.buyBase), BaseName(Made(), run.run.sellBase), sm::BackWords(asker, run).text.c_str());
            CHECK(sm::BackWords(asker, run).text.empty());
        }
}

// "Every run you know of needs a base that turns you away" has to be true of every run, not of the first 200.
TEST(review_inside_a_hostile_base_no_run_is_overlooked)
{
    const fl::Index* index = fulldata::Install();
    if (index == nullptr) return;
    const fl::PatrolMap& patrols = FullPatrols(*index);
    int tried = 0, wrong = 0, falseNone = 0;
    // The pilots of all saves, as if docked at the first base of each faction hostile to them.
    for (const Save& save : Career(*index)) {
        std::set<int> owners;
        for (size_t b = 0; b < index->baseOwner.size(); ++b) {
            double owner = 0.0;
            if (index->baseOwner[b] < 0 || !fl::StandingAt(*index, save.pilot, static_cast<int>(b), &owner) || fl::AttitudeAt(owner) != fl::Attitude::Hostile)
                continue;
            const bool really = save.pilot.base == static_cast<int>(b);
            if (!really && !owners.insert(index->baseOwner[b]).second)
                continue;
            fl::Situation pilot = save.pilot;
            pilot.base = static_cast<int>(b);
            pilot.system = index->universe.bases[b].system;
            const sm::Asker asker = sm::MakeAsker(*index, &patrols, nullptr, &pilot);
            const sm::Offers offers = sm::FindOffers(asker);
            fl::RunQuery query;
            query.hold = asker.hold;
            query.credits = asker.credits;
            query.fromSystem = asker.from;
            query.limit = 100000;
            size_t open = 0, all = 0, first = 0;
            for (const fl::RunOffer& run : fl::BestRuns(*index, patrols, asker.rules, query)) {
                ++all;
                if (sm::TakesIn(asker, run.run.buyBase) && sm::TakesLoad(asker, run.run.sellBase) && ++open == 1)
                    first = all;
            }
            ++tried;
            if (offers.open.size() == std::min(open, sm::kMostRuns))
                continue;
            ++wrong;
            falseNone += offers.open.empty();
            if (wrong <= 12 || really)
                std::printf("    %s%s at %s: %zu of %zu runs can be flown (the first is number %zu), %zu listed; %s\n", save.file.c_str(), really ? " (as saved)" : "", BaseName(*index, static_cast<int>(b)),
                            open, all, first, offers.open.size(), sm::WhyNoRuns(asker, offers).text.c_str());
        }
    }
    std::printf("    %d tried, %d shown too few, %d told there is none\n", tried, wrong, falseNone);
    CHECK_EQ(wrong, 0);
}

// Runs to and from stations the save says are closed, for a pilot nobody minds, with everything shown.
TEST(review_no_run_to_a_station_the_story_has_closed)
{
    const fl::Index* index = fulldata::Install();
    if (index == nullptr) return;
    const fl::PatrolMap& patrols = FullPatrols(*index);
    int open = 0;
    for (const Save& save : Career(*index)) {
        const std::set<int> closed = ClosedBases(*index, save.raw);
        if (closed.empty())
            continue;
        fl::Situation pilot = save.pilot;
        pilot.standing.clear();
        pilot.money = 1e6;
        const sm::Asker asker = sm::MakeAsker(*index, &patrols, nullptr, &pilot);
        for (const fl::RunOffer& run : sm::FindOffers(asker).open)
            if (closed.count(run.run.buyBase) != 0 || closed.count(run.run.sellBase) != 0) {
                ++open;
                std::printf("    %s: can be flown: %s > %s\n", save.file.c_str(), BaseName(*index, run.run.buyBase), BaseName(*index, run.run.sellBase));
            }
        for (const fl::Contraband& good : sm::FindOffers(asker).goods)
            for (const fl::Dealer& buyer : good.buyers)
                if (closed.count(buyer.base) != 0)
                    std::printf("    %s: buys %s: %s\n", save.file.c_str(), index->goodNames[static_cast<size_t>(good.good)].c_str(), BaseName(*index, buyer.base));
    }
    CHECK_EQ(open, 0);
}

// "Destroy N more of their ships and they shut you out."
TEST(review_ships_until_hostile_come_true)
{
    const fl::Index* index = fulldata::Install();
    std::filesystem::path folder;
    if (index == nullptr || !fulldata::Saves(&folder)) return;
    const fl::RepRules& rules = FullRules(*index);
    int counts = 0, off = 0;
    for (const Save& save : Career(*index)) {
        const std::vector<double> start = fl::StandingsOf(*index, save.pilot);
        for (const fl::Stake& stake : fl::FactionsAtStake(*index, rules, save.pilot, nullptr)) {
            const size_t f = static_cast<size_t>(stake.faction);
            if (stake.shipsToHostile <= 0)
                continue;
            std::vector<double> now = start;
            int times = 0;
            while (times < 3000 && fl::AttitudeAt(now[f]) != fl::Attitude::Hostile) {
                for (const fl::StandingChange& one : fl::ApplyChange(rules, stake.faction, rules.effects[f].shipDestroyed, now))
                    now[static_cast<size_t>(one.faction)] = one.after;
                ++times;
            }
            ++counts;
            if (times != stake.shipsToHostile && ++off <= 10)
                std::printf("    %s: %s at %.4f says %d, takes %d\n", save.file.c_str(), index->factionNames[f].c_str(), start[f], stake.shipsToHostile, times);
        }
    }
    std::printf("    %d counts, %d off\n", counts, off);
    CHECK(counts > 0);
    CHECK_EQ(off, 0);
}

