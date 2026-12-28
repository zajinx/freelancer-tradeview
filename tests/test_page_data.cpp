// What the Reputation and the Black Market page read once (src/plugin/data/page_data.h), and that the
// mini install and the evening's saves give both pages something of everything to show.
#include "testing.h"

#include <algorithm>
#include <chrono>
#include <cstdio>
#include <cstring>
#include <filesystem>

#include "fixture_install.h"
#include "fixture_saves.h"
#include "fldata/index.h"
#include "fldata/repplan.h"
#include "fldata/smuggle.h"
#include "fulldata.h"
#include "plugin/data/page_data.h"
#include "plugin_stand_ins.h"

namespace {

const fl::Index& Mini()
{
    static fl::Index index;
    static bool built = false;
    if (!built) {
        std::string error;
        CHECK(fl::BuildIndex(MiniExe(), &index, &error));
        built = true;
    }
    return index;
}

int BaseNamed(const char* nickname)
{
    const std::vector<fl::Base>& bases = Mini().universe.bases;
    for (size_t i = 0; i < bases.size(); ++i)
        if (_stricmp(bases[i].nickname.c_str(), nickname) == 0)
            return static_cast<int>(i);
    return -1;
}

int GoodNamed(const fl::Index& index, const char* nickname)
{
    for (size_t i = 0; i < index.goods.goods.size(); ++i)
        if (_stricmp(index.goods.goods[i].nickname.c_str(), nickname) == 0)
            return static_cast<int>(i);
    return -1;
}

int Faction(const char* nickname) { return Mini().factions.Find(nickname); }

// The pilot of the save the overlay test begins with, and what they know.
struct Player {
    fl::Situation pilot;
    fl::Known known;
};
Player Now(const char* save = "log-now.fl")
{
    Player player;
    fl::Pilot raw;
    std::string error;
    CHECK(fl::LoadPilot(FixtureSaves() / save, &raw, &error));
    player.pilot = fl::MakeSituation(Mini(), raw);
    player.known = KnownFrom(Mini().universe, save);
    return player;
}

fl::RepPlan PlanFor(const Player& player, const char* faction)
{
    static fl::RepRules rules;
    static bool read = false;
    if (!read)
        fl::LoadRepRules(Mini().files.dataDir, Mini().factions, Mini().universe, &rules);
    read = true;
    fl::RepQuery query;
    query.faction = Faction(faction);
    query.pilot = &player.pilot;
    query.known = &player.known;
    return fl::PlanStanding(Mini(), rules, query);
}

// Runs everything but the first piece of work for the mentions, which fails.
void RunAllButTheMentions(void (*work)(), const char* what)
{
    static bool failed = false;
    if (!failed && std::strcmp(what, "mentions") == 0) {
        failed = true;
        return;
    }
    work();
}
void BreakIt(void (*)(), const char*) {}  // as if every reader had failed

double Since(std::chrono::steady_clock::time_point started)
{
    return std::chrono::duration<double, std::milli>(std::chrono::steady_clock::now() - started).count();
}

}  // namespace

TEST(page_data_is_read_once_and_kept)
{
    static fl::Lore lore;
    fl::LoadLore(Mini().files.dataDir, &lore);
    stand_ins::SetData(&Mini(), &lore);
    stand_ins::Logged().clear();
    CHECK(tv::data::GetRepRules() == nullptr && tv::data::GetPatrols() == nullptr && tv::data::GetMentions() == nullptr);
    tv::data::ReadPageData(&RunAllButTheMentions);
    const fl::RepRules* rules = tv::data::GetRepRules();
    const fl::PatrolMap* patrols = tv::data::GetPatrols();
    CHECK(rules != nullptr && patrols != nullptr && tv::data::GetMentions() != nullptr);
    if (rules == nullptr || patrols == nullptr)
        return;
    CHECK_EQ(rules->effects.size(), Mini().factions.factions.size());
    CHECK_EQ(rules->warnings.size(), size_t(3));  // two factions nothing is known about, and a person at no base
    CHECK_EQ(patrols->warnings.size(), size_t(0));
    CHECK_EQ(patrols->systems.size(), Mini().universe.systems.size());
    CHECK(stand_ins::LoggedLine("data: reputation: rules for 4 of 6 factions, 4 bribes and 3 offers of jobs at 3 bases, read in "));
    CHECK(stand_ins::LoggedLine("data: patrols: 3 stretches flown by patrols that scan, in 3 systems, read in "));
    // What went wrong with the mentions is about them alone, and they are there as "none" so that nothing waits.
    CHECK(tv::data::GetMentions() != nullptr && tv::data::GetMentions()->empty());
    CHECK(!stand_ins::LoggedLine("data: mentions: "));

    // A second reading that fails leaves what is there alone.
    tv::data::ReadPageData(&BreakIt);
    CHECK(tv::data::GetRepRules() == rules && tv::data::GetPatrols() == patrols);
}

// What stands in for files that could not be read has to be as good to ask as the real thing.
TEST(page_data_stand_ins_can_be_asked)
{
    const fl::RepRules rules = tv::data::NoRepRules(Mini());
    const fl::PatrolMap patrols = tv::data::NoPatrols(Mini());
    CHECK(!rules.warnings.empty() && !patrols.warnings.empty());
    const Player player = Now();
    fl::RepQuery query;
    query.pilot = &player.pilot;
    for (size_t faction = 0; faction < Mini().factions.factions.size(); ++faction) {
        query.faction = static_cast<int>(faction);
        const fl::RepPlan plan = fl::PlanStanding(Mini(), rules, query);
        CHECK_EQ(plan.faction, query.faction);
        CHECK(plan.bribe.places.empty() && plan.jobs.places.empty() && plan.fights.empty());
    }
    fl::FactionsAtStake(Mini(), rules, player.pilot, nullptr);

    const int gold = GoodNamed(Mini(), "commodity_gold");
    fl::TradeRules trade;
    trade.pilot = &player.pilot;
    const fl::Exposure exposure(Mini(), patrols, gold, &player.pilot);
    const fl::SmugglingRun run = fl::WayFinder(Mini(), exposure, trade).Plan(BaseNamed("Aa01_01_Base"), BaseNamed("Cc01_01_Base"));
    for (const fl::Way& way : run.ways)
        CHECK(!way.Found());  // no way rather than one that is called quiet because nothing is known of it
    fl::RunQuery runs;
    runs.hold = 35;
    CHECK(fl::BestRuns(Mini(), patrols, trade, runs).empty());
    CHECK(!fl::FindContraband(Mini(), trade).empty());  // what does not depend on the patrols is there
}

// --- what the pages have to show in the overlay test ------------------------------------------------------

TEST(mini_install_has_a_way_of_every_kind_to_better_standing)
{
    const Player player = Now();
    // The Bandits: a bribe the pilot can pay, at Beta Station, from the bartender.
    fl::RepPlan plan = PlanFor(player, "fc_b_grp");
    CHECK(plan.bribe.state == fl::WayState::Open);
    CHECK_EQ(plan.bribe.places.size(), size_t(1));
    if (!plan.bribe.places.empty()) {
        CHECK_EQ(plan.bribe.places[0].base, BaseNamed("Bb01_01_Base"));
        CHECK_EQ(plan.bribe.places[0].idsPerson, 65638u);
        CHECK(plan.bribe.places[0].staff);
        CHECK(plan.bribe.places[0].cost > 0.0 && plan.bribe.places[0].cost <= player.pilot.money);
    }
    CHECK_EQ(plan.bribe.after, fl::kBribedStanding);

    // The Anglers: one that costs more than the pilot has.
    plan = PlanFor(player, "fc_a_grp");
    CHECK(plan.bribe.state == fl::WayState::Blocked);
    CHECK(!plan.bribe.places.empty() && plan.bribe.places[0].first.size() == 1 && plan.bribe.places[0].first[0].need == fl::Need::Credits);

    // The Drifters: one that is for sale only where the pilot has never been.
    plan = PlanFor(player, "gd_z_grp");
    CHECK(plan.bribe.state == fl::WayState::NotFound);
    CHECK_EQ(plan.bribe.unknownPlaces, 1);
    CHECK(plan.jobs.state == fl::WayState::None);

    // The Police: jobs on the board of Beta Station, open. No bribe: the pilot stands too well for one.
    plan = PlanFor(player, "li_p_grp");
    CHECK(plan.jobs.state == fl::WayState::Open);
    CHECK(!plan.jobs.places.empty() && plan.jobs.places[0].base == BaseNamed("Bb01_01_Base"));
    CHECK(plan.bribe.state == fl::WayState::NotNeeded);

    // The Navy: jobs, but hostile to the pilot. The way round goes by the Police.
    plan = PlanFor(player, "li_n_grp");
    CHECK(plan.jobs.state == fl::WayState::Blocked);
    CHECK(plan.bribe.state == fl::WayState::None);
    CHECK(!plan.detours.empty());
    CHECK(!plan.fights.empty());
}

TEST(mini_install_has_a_watched_way_a_quiet_one_and_one_between)
{
    fl::PatrolMap patrols;
    fl::LoadPatrols(Mini(), &patrols);
    CHECK(patrols.warnings.empty());
    const int gold = GoodNamed(Mini(), "commodity_gold");
    const int alpha = BaseNamed("Aa01_01_Base"), beta = BaseNamed("Bb01_01_Base"), gamma = BaseNamed("Cc01_01_Base");
    CHECK(fl::Outlawed(Mini(), gold));

    // The pilot of the overlay test, by what they know: from Planet Alpha to Beta Station.
    const Player player = Now();
    fl::TradeRules rules;
    rules.known = &player.known;
    rules.pilot = &player.pilot;
    rules.closed = &player.pilot.closedJumps;
    const fl::Exposure exposure(Mini(), patrols, gold, &player.pilot);
    fl::SmugglingRun run = fl::WayFinder(Mini(), exposure, rules).Plan(alpha, beta);
    const fl::Way& shortest = run.By(fl::WayChoice::Shortest);
    const fl::Way& quietest = run.By(fl::WayChoice::Quietest);
    CHECK(shortest.Found() && quietest.Found());
    CHECK_EQ(shortest.jumps, 1);
    CHECK(shortest.watch.Level() != fl::WatchLevel::Quiet);
    CHECK(quietest.watch.Level() == fl::WatchLevel::Quiet);
    CHECK(!fl::SameWay(shortest, quietest));
    CHECK(!shortest.toSquare.empty());  // the Navy: owns Planet Alpha, and is hostile

    // With everything known and open: the hole to Gamma is short and watched, the gates are longer.
    const fl::Exposure anyone(Mini(), patrols, gold);
    run = fl::WayFinder(Mini(), anyone, fl::TradeRules()).Plan(alpha, gamma);
    CHECK_EQ(run.By(fl::WayChoice::Shortest).jumps, 1);
    CHECK_EQ(run.By(fl::WayChoice::Balanced).jumps, 2);
    CHECK(run.By(fl::WayChoice::Shortest).watch.Level() == fl::WatchLevel::HeavilyWatched);
    CHECK(!fl::SameWay(run.By(fl::WayChoice::Balanced), run.By(fl::WayChoice::Quietest)));

    const std::vector<fl::Contraband> list = fl::FindContraband(Mini(), rules);
    CHECK_EQ(list.size(), size_t(1));
    if (!list.empty()) {
        CHECK_EQ(list[0].good, gold);
        CHECK_EQ(list[0].buyBase, alpha);
        CHECK_EQ(list[0].sellBase, beta);
    }
    fl::RunQuery query;
    query.hold = player.pilot.hold;
    query.credits = player.pilot.money;
    query.fromSystem = player.pilot.system;
    CHECK_EQ(fl::BestRuns(Mini(), patrols, rules, query).size(), size_t(1));
}

// --- what it costs with a real install -------------------------------------------------------------------

TEST(full_page_data_and_what_a_page_may_work_out_by_itself)
{
    const fl::Index* index = fulldata::Install();
    if (index == nullptr)
        return;
    fl::RepRules rules;
    auto started = std::chrono::steady_clock::now();
    fl::LoadRepRules(index->files.dataDir, index->factions, index->universe, &rules);
    std::printf("    reputation rules read in %.0f ms\n", Since(started));
    fl::PatrolMap patrols;
    started = std::chrono::steady_clock::now();
    fl::LoadPatrols(*index, &patrols);
    std::printf("    patrols read in %.0f ms\n", Since(started));

    // Every faction asked about once, everything known, by a pilot nobody has an opinion of.
    fl::Situation pilot;
    pilot.money = 50000.0;
    pilot.hold = 100;
    pilot.system = 0;
    pilot.closedJumps.assign(index->universe.jumps.size(), 0);
    double total = 0.0, longest = 0.0;
    for (size_t faction = 0; faction < index->factions.factions.size(); ++faction) {
        fl::RepQuery query;
        query.faction = static_cast<int>(faction);
        query.pilot = &pilot;
        started = std::chrono::steady_clock::now();
        const fl::RepPlan plan = fl::PlanStanding(*index, rules, query);
        const double one = Since(started);
        CHECK_EQ(plan.faction, query.faction);
        total += one;
        longest = std::max(longest, one);
    }
    std::printf("    a reputation plan: %.2f ms on the average of %zu, the longest %.2f\n", total / static_cast<double>(index->factions.factions.size()),
                index->factions.factions.size(), longest);
    started = std::chrono::steady_clock::now();
    fl::FactionsAtStake(*index, rules, pilot, nullptr);
    std::printf("    the factions at stake: %.2f ms\n", Since(started));

    fl::TradeRules trade;
    trade.pilot = &pilot;
    started = std::chrono::steady_clock::now();
    const std::vector<fl::Contraband> list = fl::FindContraband(*index, trade);
    std::printf("    the list of contraband: %.2f ms for %zu goods\n", Since(started), list.size());
    double ready = 0.0, mostReady = 0.0, ways = 0.0, mostWays = 0.0;
    size_t runs = 0;
    for (const fl::Contraband& one : list) {
        started = std::chrono::steady_clock::now();
        const fl::Exposure exposure(*index, patrols, one.good, &pilot);
        const fl::WayFinder finder(*index, exposure, trade);
        const double setUp = Since(started);
        ready += setUp;
        mostReady = std::max(mostReady, setUp);
        for (size_t s = 0; s < one.sellers.size() && s < 3; ++s) {
            for (const fl::Dealer& buyer : one.buyers) {
                started = std::chrono::steady_clock::now();
                finder.Plan(one.sellers[s].base, buyer.base);
                const double took = Since(started);
                ways += took;
                mostWays = std::max(mostWays, took);
                ++runs;
            }
        }
    }
    CHECK(runs > 0);
    std::printf("    for one good, making the finder: %.2f ms on the average, the longest %.2f; then the three ways of a run: %.2f ms, the longest %.2f (%zu runs)\n",
                ready / static_cast<double>(list.size()), mostReady, ways / static_cast<double>(runs), mostWays, runs);
    fl::RunQuery query;
    query.hold = pilot.hold;
    query.credits = pilot.money;
    query.fromSystem = pilot.system;
    started = std::chrono::steady_clock::now();
    const std::vector<fl::RunOffer> best = fl::BestRuns(*index, patrols, trade, query);
    std::printf("    the best runs from one place: %.1f ms for %zu\n", Since(started), best.size());
}
