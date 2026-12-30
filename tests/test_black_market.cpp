// What the Black Market page works out and says (src/plugin/ui/black_market_model.h), on the mini
// install with the overlay test's saves, on the made-up install of the smuggling tests, and on a
// real install with real saves.
#include "testing.h"

#include <algorithm>
#include <cstdio>
#include <string>
#include <vector>

#include "fixture_install.h"
#include "fixture_saves.h"
#include "fixtures/smuggle/install.h"
#include "fldata/ini_reader.h"
#include "fldata/lore.h"
#include "fldata/savegame.h"
#include "fulldata.h"
#include "plugin/data/page_data.h"
#include "plugin/ui/black_market_model.h"

namespace {

namespace sm = tv::ui::smuggling;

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

const fl::PatrolMap& MiniPatrols()
{
    static fl::PatrolMap map;
    static bool loaded = false;
    if (!loaded)
        fl::LoadPatrols(Mini(), &map);
    loaded = true;
    return map;
}

struct Player {
    fl::Situation pilot;
    fl::Known known;
};
Player Now(const char* save)
{
    Player player;
    fl::Pilot raw;
    std::string error;
    CHECK(fl::LoadPilot(FixtureSaves() / save, &raw, &error));
    player.pilot = fl::MakeSituation(Mini(), raw);
    player.known = KnownFrom(Mini().universe, save);
    return player;
}

int MiniBase(const char* nickname) { return Mini().universe.FindBase(nickname); }
int MiniSystem(const char* nickname) { return Mini().universe.FindSystem(nickname); }

const fl::PatrolMap& MadePatrols()
{
    static fl::PatrolMap map;
    static bool loaded = false;
    if (!loaded)
        fl::LoadPatrols(smuggle_install::Made(), &map);
    loaded = true;
    return map;
}

std::string All(const std::vector<sm::Phrase>& phrases)
{
    std::string text;
    for (const sm::Phrase& phrase : phrases)
        text += (text.empty() ? "" : " | ") + phrase.text;
    return text;
}

bool Says(const std::vector<sm::Phrase>& phrases, const std::string& what) { return All(phrases).find(what) != std::string::npos; }

std::string Runs(const fl::Index& index, const std::vector<fl::RunOffer>& runs)
{
    std::string text;
    for (const fl::RunOffer& run : runs)
        text += (text.empty() ? "" : ", ") + index.baseNames[static_cast<size_t>(run.run.buyBase)] + " > " + index.baseNames[static_cast<size_t>(run.run.sellBase)];
    return text;
}

}  // namespace

TEST(black_market_starts_from_the_pilot)
{
    const Player player = Now("log-last.fl");
    const sm::Asker asker = sm::MakeAsker(Mini(), &MiniPatrols(), &player.known, &player.pilot);
    CHECK_EQ(asker.hold, 35);
    CHECK(asker.holdKnown && !asker.broke && asker.WaysKnown());
    CHECK_EQ(asker.credits, 25800.0);
    CHECK_EQ(asker.from, 0);
    CHECK(asker.rules.avoidLocked && !asker.rules.gatesOnly && !asker.rules.skipHostile);
    CHECK(asker.rules.closed == &player.pilot.closedJumps && asker.rules.known == &player.known && asker.rules.pilot == &player.pilot);

    // Nobody's: like Trade Routes, any amount of money and a hold of 100, and no list of closed gates.
    const sm::Asker nobody = sm::MakeAsker(Mini(), nullptr, nullptr, nullptr);
    CHECK_EQ(nobody.hold, sm::kUsualHold);
    CHECK(!nobody.holdKnown && !nobody.broke && nobody.credits == 0.0 && nobody.from == -1 && !nobody.rules.avoidLocked && !nobody.WaysKnown());

    // A system the pilot is in but that does not count as visited is nowhere to start from.
    fl::Known elsewhere = player.known;
    elsewhere.systems[0] = 0;
    CHECK_EQ(sm::MakeAsker(Mini(), &MiniPatrols(), &elsewhere, &player.pilot).from, -1);
}

TEST(black_market_runs_that_can_be_flown_and_those_that_cannot)
{
    // Docked at Planet Alpha, whose owners are hostile: here now all the same, so the gold can be had.
    Player player = Now("log-last.fl");
    sm::Asker asker = sm::MakeAsker(Mini(), &MiniPatrols(), &player.known, &player.pilot);
    CHECK(sm::TakesIn(asker, MiniBase("Aa01_01_Base")));
    sm::Offers offers = sm::FindOffers(asker);
    CHECK_EQ(offers.goods.size(), size_t(1));
    CHECK_EQ(offers.open.size(), size_t(3));
    CHECK_EQ(offers.closed.size(), size_t(0));
    std::printf("    %s\n", Runs(Mini(), offers.open).c_str());
    CHECK(std::is_sorted(offers.open.begin(), offers.open.end(), [](const fl::RunOffer& a, const fl::RunOffer& b) {
        return a.WorthIt() != b.WorthIt() ? a.WorthIt() : a.WorthIt() ? a.expectedPerJump > b.expectedPerJump : a.expected > b.expected;
    }));

    // Docked somewhere else, the same three need a base that turns the pilot away.
    player = Now("log-now.fl");
    asker = sm::MakeAsker(Mini(), &MiniPatrols(), nullptr, &player.pilot);
    CHECK(!sm::TakesIn(asker, MiniBase("Aa01_01_Base")) && sm::TakesIn(asker, MiniBase("Bb01_01_Base")) && sm::TakesIn(asker, MiniBase("Cc01_01_Base")));
    offers = sm::FindOffers(asker);
    CHECK_EQ(offers.open.size(), size_t(0));
    CHECK_EQ(offers.closed.size(), size_t(3));
    const sm::Phrase why = sm::WhyNoRuns(asker, offers);
    CHECK_EQ(why.text, std::string("None: every run you know of needs a base that turns you away."));

    // Without a pilot nobody turns anyone away.
    asker = sm::MakeAsker(Mini(), &MiniPatrols(), nullptr, nullptr);
    offers = sm::FindOffers(asker);
    CHECK_EQ(offers.open.size(), size_t(3));
    CHECK_EQ(offers.closed.size(), size_t(0));
    for (const fl::RunOffer& run : offers.open)
        CHECK_EQ(run.units, sm::kUsualHold);
}

// Docked at Beta Station with nobody minding the pilot: what the story has closed is then all there is.
TEST(black_market_tells_of_a_station_the_story_has_closed)
{
    Player player = Now("log-now.fl");
    fl::Situation& pilot = player.pilot;
    const int gold = Mini().goods.FindGood("commodity_gold"), alpha = MiniBase("Aa01_01_Base"), beta = MiniBase("Bb01_01_Base");
    CHECK_EQ(pilot.base, beta);
    pilot.cargo.clear();
    pilot.standing["li_n_grp"] = pilot.standing["li_p_grp"] = 0.1;
    pilot.closedBases.assign(Mini().universe.bases.size(), 0);
    const sm::Asker asker = sm::MakeAsker(Mini(), &MiniPatrols(), nullptr, &pilot);
    CHECK_EQ(sm::FindOffers(asker).open.size(), size_t(3));

    pilot.closedBases[static_cast<size_t>(alpha)] = 1;  // where the gold is sold
    CHECK(!sm::TakesIn(asker, alpha) && !sm::TakesLoad(asker, alpha));
    const sm::Offers offers = sm::FindOffers(asker);
    CHECK(offers.open.empty() && offers.closed.size() == 3);
    CHECK_EQ(sm::WhyNoRuns(asker, offers).text, std::string("None: every run you know of needs a base that turns you away or that the story has closed for now."));
    fl::RunOffer run;
    CHECK(sm::FindRun(asker, gold, alpha, beta, &run));
    CHECK(Says(sm::RunWords(asker, run), "Planet Alpha is closed by the story for now: you cannot dock there."));
    CHECK(!Says(sm::RunWords(asker, run), "turns you away"));
    CHECK_EQ(sm::BackWords(asker, run).text, std::string());  // nobody can bring anything there
    bool navy = false;
    for (const fl::ToSquare& one : run.run.By(fl::WayChoice::Shortest).toSquare)
        if (one.faction == Mini().factions.Find("li_n_grp")) {
            navy = true;
            CHECK(Says(sm::SquareWords(asker, run, one), "Planet Alpha is theirs. The story has closed it for now."));
        }
    CHECK(navy);

    // Closed where they are now: they can leave, and not come back with a load. What is aboard they can sell, and
    // of the run, which fetches another load, the page says the same as before.
    pilot.closedBases[static_cast<size_t>(alpha)] = 0;
    pilot.closedBases[static_cast<size_t>(beta)] = 1;
    CHECK(sm::TakesIn(asker, beta) && !sm::TakesLoad(asker, beta));
    CHECK(Says(sm::RunWords(asker, run), "Beta Station is closed by the story for now: once you have left, you cannot dock again."));
    pilot.cargo = {{gold, 5}};
    CHECK(!sm::TakesLoad(asker, beta));
    CHECK(Says(sm::RunWords(asker, run), "In your hold: 5. At Beta Station they bring "));
    CHECK(Says(sm::RunWords(asker, run), "Beta Station is closed by the story for now: once you have left, you cannot dock again."));
}

TEST(black_market_tells_of_a_base_that_will_not_take_the_pilot_back)
{
    Player player = Now("log-now.fl");
    fl::Situation& pilot = player.pilot;
    const int gold = Mini().goods.FindGood("commodity_gold"), alpha = MiniBase("Aa01_01_Base"), beta = MiniBase("Bb01_01_Base");
    pilot.cargo.clear();
    pilot.standing["li_n_grp"] = 0.1;
    pilot.standing["li_p_grp"] = -0.7;  // they own Beta Station, where the pilot is docked
    const sm::Asker asker = sm::MakeAsker(Mini(), &MiniPatrols(), nullptr, &pilot);
    const sm::Offers offers = sm::FindOffers(asker);
    CHECK(offers.open.size() == 2 && offers.closed.size() == 1);
    CHECK(std::none_of(offers.open.begin(), offers.open.end(), [beta](const fl::RunOffer& run) { return run.run.sellBase == beta; }));
    CHECK(!offers.closed.empty() && offers.closed[0].run.sellBase == beta);
    fl::RunOffer run;
    CHECK(sm::FindRun(asker, gold, alpha, beta, &run));
    CHECK(Says(sm::RunWords(asker, run), "Beta Station turns you away once you have left: its owners, the Alpha Police, are hostile to you (-0.70)."));
    pilot.cargo = {{gold, 5}};  // those can be sold where they are; the run would come back with more
    CHECK(!sm::TakesLoad(asker, beta));
    CHECK(Says(sm::RunWords(asker, run), "In your hold: 5. At Beta Station they bring "));
    CHECK(Says(sm::RunWords(asker, run), "turns you away once you have left"));
    CHECK_EQ(sm::FindOffers(asker).open.size(), size_t(2));
}

// No list has such a run. Asked about one all the same, without a pilot, the words are found without one.
TEST(black_market_a_run_to_where_no_ship_can_land_needs_no_pilot)
{
    const sm::Asker asker = sm::MakeAsker(Mini(), &MiniPatrols(), nullptr, nullptr);
    fl::RunOffer run;
    CHECK(sm::FindRun(asker, Mini().goods.FindGood("commodity_gold"), MiniBase("Aa01_01_Base"), MiniBase("Bb01_01_Base"), &run));
    for (const char* const base : {"Bb01_02_Base", "Cc01_02_Base", "Dd01_02_Base"}) {
        fl::RunOffer none;
        CHECK(!sm::FindRun(asker, run.run.good, run.run.buyBase, MiniBase(base), &none));
        run.run.sellBase = MiniBase(base);
        CHECK(!Says(sm::RunWords(asker, run), "turns you away"));
    }
}

TEST(black_market_says_what_could_not_be_read)
{
    const Player player = Now("log-last.fl");
    fl::PatrolMap map = MiniPatrols();
    map.systems[static_cast<size_t>(MiniSystem("Bb01"))].known = false;
    sm::Asker asker = sm::MakeAsker(Mini(), &map, &player.known, &player.pilot);
    fl::RunOffer run;
    CHECK(sm::FindRun(asker, Mini().goods.FindGood("commodity_gold"), MiniBase("Aa01_01_Base"), MiniBase("Bb01_01_Base"), &run));
    CHECK(Says(sm::RunWords(asker, run), "Who patrols part of the way could not be read: nobody can say how likely it is to get through."));
    const std::vector<sm::Phrase> last = sm::LegWords(asker, run.run, fl::WayChoice::Shortest, 1);
    CHECK(Says(last, "Who patrols here could not be read.") && !Says(last, "comes near"));
    CHECK(!last.empty() && last.back().tone == sm::Tone::Warning);
    CHECK(!Says(sm::LegWords(asker, run.run, fl::WayChoice::Shortest, 0), "could not be read"));  // Alpha was read

    // In a system where somebody was found, that is not all there may be.
    map = MiniPatrols();
    map.systems[static_cast<size_t>(MiniSystem("Aa01"))].known = false;
    CHECK(sm::FindRun(asker, run.run.good, MiniBase("Aa01_01_Base"), MiniBase("Bb01_01_Base"), &run));
    CHECK(Says(sm::LegWords(asker, run.run, fl::WayChoice::Shortest, 0), "Who else patrols here could not be read."));

    // A way with an end the files do not place: how to fly it is not known either.
    map = MiniPatrols();
    for (size_t i = 0; i < map.arriveAt.size(); ++i)
        if (Mini().universe.jumps[i].to == MiniSystem("Bb01"))
            map.arriveAt[i] = -1;
    CHECK(sm::FindRun(asker, run.run.good, MiniBase("Aa01_01_Base"), MiniBase("Bb01_01_Base"), &run));
    CHECK_EQ(All(sm::LegWords(asker, run.run, fl::WayChoice::Shortest, 1)),
             std::string("On down to Beta Station. How far, and past whom, is not known: the game's files do not say where one end of it is."));
}

TEST(black_market_says_why_no_run_is_worth_it)
{
    using namespace smuggle_install;
    fl::Situation pilot;
    pilot.hold = 40;
    pilot.money = 10000.0;
    pilot.rank = 1;
    pilot.system = System("Sa01");
    pilot.closedJumps.assign(Made().universe.jumps.size(), 0);
    for (const char* jump : {"Sa01_to_Sc01", "Sa01_to_Se01"})  // only the way past everybody is left
        pilot.closedJumps[static_cast<size_t>(Jump(jump))] = 1;
    // Whoever comes near scans, and out of the lanes it is no better.
    fl::PatrolMap map = MadePatrols();
    for (fl::PatrolMap::Habit& habit : map.habits)
        habit.scanChance = 1.0;
    for (fl::SystemPatrols& system : map.systems)
        system.straight = system.byLane;
    const sm::Asker asker = sm::MakeAsker(Made(), &map, nullptr, &pilot);
    sm::Offers offers = sm::FindOffers(asker);
    CHECK(!offers.open.empty());
    CHECK_EQ(sm::WhyNoRuns(asker, offers).text, std::string("None of these is likely to pay, by any of the three ways: they are watched too closely for what the load costs."));
    CHECK(!offers.open.empty() && Says(sm::RunWords(asker, offers.open[0]), "Likely to cost more than it brings by any of the three ways: too closely watched for what the load costs."));

    // Not one of the systems could be read: then it is that, and not the patrols.
    map = MadePatrols();
    for (fl::SystemPatrols& system : map.systems)
        system.known = false;
    offers = sm::FindOffers(asker);
    CHECK(!offers.open.empty());
    CHECK_EQ(sm::WhyNoRuns(asker, offers).text, std::string("None of these is known to pay: who patrols some of the ways could not be read."));

    // As the files have it, one of them is worth it.
    const sm::Asker other = sm::MakeAsker(Made(), &MadePatrols(), nullptr, &pilot);
    CHECK_EQ(sm::WhyNoRuns(other, sm::FindOffers(other)).text, std::string());
}

// A loss is one by the way it was worked out for, and where another of the three pays it says which.
TEST(black_market_says_by_which_way_a_run_loses)
{
    using namespace smuggle_install;
    const sm::Asker asker = sm::MakeAsker(Made(), &MadePatrols(), nullptr, nullptr);
    const fl::Exposure exposure(Made(), MadePatrols(), Good("commodity_spice"));
    fl::RunOffer offer;
    offer.run = fl::WayFinder(Made(), exposure, asker.rules).Plan(Base("Sa01_01_Base"), Base("Sd01_01_Base"));
    offer.units = 10;
    offer.cost = offer.profit = 1000.0;
    fl::Way* const shortest = &offer.run.ways[static_cast<size_t>(fl::WayChoice::Shortest)];
    fl::Way* const balanced = &offer.run.ways[static_cast<size_t>(fl::WayChoice::Balanced)];
    fl::Way* const quietest = &offer.run.ways[static_cast<size_t>(fl::WayChoice::Quietest)];
    struct Told {
        std::string words, tip, over;
    };
    // So much gets through on each of the three; less than none: nobody knows.
    const auto told = [&](double first, double second, double third) {
        const auto put = [](fl::Way* way, double passed) {
            way->watch.passed = std::max(passed, 0.0);
            way->watch.notKnown = passed < 0.0 ? 1 : 0;
        };
        put(shortest, first);
        put(balanced, second);
        put(quietest, third);
        fl::Weigh(&offer);
        sm::Offers offers;
        offers.goods.resize(1);
        offers.open = {offer};
        return Told{All(sm::RunWords(asker, offer)), sm::RunTip(asker, offer), sm::WhyNoRuns(asker, offers).text};
    };
    const auto has = [](const std::string& text, const char* part) { return text.find(part) != std::string::npos; };
    const std::string jumps = std::to_string(quietest->jumps);

    Told all = told(0.1, 0.2, 0.3);
    CHECK(has(all.words, "Likely to cost more than it brings by any of the three ways: too closely watched for what the load costs."));
    CHECK_EQ(all.tip, std::string("On the average it loses about 600 credits by the balanced way, by estimate, and it pays by neither of the others: too many loads would be found."));
    CHECK(has(all.over, "None of these is likely to pay, by any of the three ways: "));

    all = told(0.1, 0.2, 0.9);
    CHECK(has(all.words, "Likely to cost more than it brings by the shortest and the balanced way; by the quietest way it pays on the average, by estimate."));
    CHECK(has(all.tip, "On the average it brings about 800 credits by the quietest way, the loads you would lose counted in: an estimate."));
    CHECK(has(all.tip, (" for each of " + jumps + " jumps").c_str()));
    CHECK_EQ(all.over, std::string());

    all = told(0.9, 0.2, 0.8);
    CHECK(has(all.words, "Likely to cost more than it brings by the balanced way; by the shortest and the quietest way it pays on the average, by estimate."));
    CHECK(has(all.tip, " credits by the shortest way, "));

    // The balanced way pays: nothing about losses, though the shortest would make one. The tip names the way.
    all = told(0.1, 0.9, 0.9);
    CHECK(!has(all.words, "Likely") && !has(all.words, "likely"));
    CHECK(has(all.tip, "On the average it brings about 800 credits by the balanced way, the loads you would lose counted in: an estimate."));

    // What could not be read is no loss, and no gain either.
    all = told(0.1, 0.2, -1.0);
    CHECK(has(all.words, "Likely to cost more than it brings by the shortest and the balanced way: too closely watched for what the load costs. "
                         "Who patrols part of the quietest way could not be read."));
    CHECK(!has(all.words, "it pays"));
    CHECK_EQ(all.tip, std::string("On the average it loses about 600 credits by the balanced way, by estimate: too many loads would be found. Who patrols part of the quietest way could not be read."));
    CHECK_EQ(all.over, std::string("None of these is known to pay: who patrols some of the ways could not be read."));
    all = told(0.1, -1.0, 0.9);
    CHECK(has(all.words, "Who patrols part of the balanced way could not be read: nobody can say how likely it is to get through. By the quietest way it pays on the average, by estimate."));
    CHECK(has(all.tip, " credits by the quietest way, "));
    CHECK_EQ(all.over, std::string());
    all = told(-1.0, 0.2, 0.9);
    CHECK(has(all.words, "Likely to cost more than it brings by the balanced way; by the quietest way it pays on the average, by estimate. Who patrols part of the shortest way could not be read."));
    all = told(-1.0, -1.0, -1.0);
    CHECK(has(all.words, "Who patrols part of the way could not be read: nobody can say how likely it is to get through."));
    CHECK(has(all.tip, "is not known"));
}

TEST(black_market_says_why_there_is_no_run)
{
    const Player player = Now("log-last.fl");
    // Not read yet: goods, and no runs.
    sm::Asker asker = sm::MakeAsker(Mini(), nullptr, &player.known, &player.pilot);
    sm::Offers offers = sm::FindOffers(asker);
    CHECK(offers.goods.size() == 1 && offers.open.empty() && offers.closed.empty());
    CHECK_EQ(sm::WhyNoRuns(asker, offers).text, std::string("Where the patrols fly is still being read."));

    // Could not be read: the reason is theirs.
    const fl::PatrolMap none = tv::data::NoPatrols(Mini());
    asker = sm::MakeAsker(Mini(), &none, &player.known, &player.pilot);
    offers = sm::FindOffers(asker);
    CHECK(offers.open.empty() && offers.closed.empty() && !asker.WaysKnown());
    CHECK_EQ(sm::WhyNoRuns(asker, offers).text, std::string("No way can be judged: where the patrols fly could not be read."));

    // Nothing to buy with.
    const Player poor = Now("log-no-money.fl");
    asker = sm::MakeAsker(Mini(), &MiniPatrols(), &poor.known, &poor.pilot);
    offers = sm::FindOffers(asker);
    CHECK(asker.broke && offers.goods.size() == 1 && offers.open.empty() && offers.closed.empty());
    CHECK_EQ(sm::WhyNoRuns(asker, offers).text, std::string("You have no credits to buy a load with."));

    // Too little to buy one.
    fl::Situation nearly = player.pilot;
    nearly.money = 40.0;
    asker = sm::MakeAsker(Mini(), &MiniPatrols(), &player.known, &nearly);
    offers = sm::FindOffers(asker);
    CHECK(offers.open.empty() && offers.goods.size() == 1);
    CHECK_EQ(sm::WhyNoRuns(asker, offers).text, std::string("Your 40 credits do not buy any of it."));

    // Been nowhere that trades it, and nowhere at all.
    fl::Known known = player.known;
    known.bases.assign(known.bases.size(), 0);
    asker = sm::MakeAsker(Mini(), &MiniPatrols(), &known, &player.pilot);
    offers = sm::FindOffers(asker);
    CHECK(offers.goods.empty());
    CHECK_EQ(sm::WhyNoRuns(asker, offers).text, std::string("No base you have been to trades in anything the law scans for."));
    asker = sm::MakeAsker(Mini(), &MiniPatrols(), &known, nullptr);
    CHECK_EQ(sm::WhyNoRuns(asker, sm::FindOffers(asker)).text, std::string("No save game was found, so nothing counts as visited yet."));

    // Been where it is sold, or where it is bought, but not both.
    known.bases[static_cast<size_t>(MiniBase("Aa01_01_Base"))] = 1;
    asker = sm::MakeAsker(Mini(), &MiniPatrols(), &known, &player.pilot);
    offers = sm::FindOffers(asker);
    CHECK(offers.goods.size() == 1 && offers.open.empty());
    CHECK_EQ(sm::WhyNotThis(asker, offers.goods[0]), std::string("No base you have been to pays more for it than it costs."));
    known.bases.assign(known.bases.size(), 0);
    known.bases[static_cast<size_t>(MiniBase("Bb01_01_Base"))] = 1;
    asker = sm::MakeAsker(Mini(), &MiniPatrols(), &known, &player.pilot);
    offers = sm::FindOffers(asker);
    CHECK(offers.goods.size() == 1 && offers.open.empty());
    CHECK_EQ(sm::WhyNotThis(asker, offers.goods[0]), std::string("No base you have been to has it for sale."));
    CHECK_EQ(sm::WhyNoRuns(asker, offers).text, std::string("Gold: no base you have been to has it for sale."));

    // Been to both, but not found a way from one to the other.
    known = player.known;
    known.jumps.assign(known.jumps.size(), 0);
    asker = sm::MakeAsker(Mini(), &MiniPatrols(), &known, &player.pilot);
    offers = sm::FindOffers(asker);
    CHECK(offers.goods.size() == 1 && offers.open.empty());
    CHECK_EQ(sm::WhyNotThis(asker, offers.goods[0]), std::string("You know no open way from where it is sold to where it brings more."));

    // A way from the one to the other, and none from where the pilot is to where it starts.
    Player away = Now("log-now.fl");
    away.pilot.standing["li_n_grp"] = 0.1;
    known = away.known;
    known.jumps.assign(known.jumps.size(), 0);
    for (size_t i = 0; i < known.jumps.size(); ++i)
        known.jumps[i] = Mini().universe.jumps[i].from == MiniSystem("Aa01") && Mini().universe.jumps[i].to == MiniSystem("Bb01");
    asker = sm::MakeAsker(Mini(), &MiniPatrols(), &known, &away.pilot);
    offers = sm::FindOffers(asker);
    CHECK(offers.goods.size() == 1 && offers.open.empty() && offers.closed.empty());
    CHECK_EQ(sm::WhyNoRuns(asker, offers).text, std::string("You know no open way from where you are to where one starts."));

    // An install that trades in nothing of the kind.
    asker = sm::MakeAsker(Mini(), &MiniPatrols(), nullptr, nullptr);
    CHECK_EQ(sm::WhyNoRuns(asker, sm::Offers()).text, std::string("No base trades in anything the law scans for."));
}

TEST(black_market_refused_buyers_are_told_what_they_lack)
{
    // Only one base sells the relics, and only to the well regarded; the other sells the spice to anyone.
    using namespace smuggle_install;
    fl::Known known;
    known.systems.assign(Made().universe.systems.size(), 1);
    known.bases.assign(Made().universe.bases.size(), 1);
    known.jumps.assign(Made().universe.jumps.size(), 1);
    known.bases[static_cast<size_t>(Base("Sa01_01_Base"))] = 0;
    fl::Situation pilot;
    pilot.hold = 10;
    pilot.money = 10000.0;
    pilot.rank = 1;
    pilot.closedJumps.assign(Made().universe.jumps.size(), 0);
    const sm::Asker asker = sm::MakeAsker(Made(), &MadePatrols(), &known, &pilot);
    const std::vector<fl::Contraband> goods = sm::FindOffers(asker).goods;
    const auto spice = std::find_if(goods.begin(), goods.end(), [](const fl::Contraband& one) { return one.good == Good("commodity_spice"); });
    CHECK(spice != goods.end());
    if (spice != goods.end())
        CHECK_EQ(sm::WhyNotThis(asker, *spice), std::string("Nobody sells it to you yet: your level or your standing is too low."));
}

TEST(black_market_finds_a_run_by_its_ends)
{
    const Player player = Now("log-last.fl");
    const sm::Asker asker = sm::MakeAsker(Mini(), &MiniPatrols(), &player.known, &player.pilot);
    const sm::Offers offers = sm::FindOffers(asker);
    for (const fl::RunOffer& listed : offers.open) {
        // The same as the library has it.
        fl::RunOffer run;
        CHECK(sm::FindRun(asker, listed.run.good, listed.run.buyBase, listed.run.sellBase, &run));
        CHECK_EQ(run.units, listed.units);
        CHECK_EQ(run.cost, listed.cost);
        CHECK_EQ(run.profit, listed.profit);
        CHECK_NEAR(run.expected, listed.expected, 1e-6);
        CHECK_NEAR(run.expectedPerJump, listed.expectedPerJump, 1e-6);
        CHECK_EQ(run.approach, listed.approach);
        CHECK_EQ(run.back.good, listed.back.good);
        CHECK_EQ(run.backUnits, listed.backUnits);
        CHECK_EQ(run.backProfit, listed.backProfit);
        for (size_t way = 0; way < run.run.ways.size(); ++way)
            CHECK(fl::SameWay(run.run.ways[way], listed.run.ways[way]));
    }
    fl::RunOffer run;
    const int gold = Mini().goods.FindGood("commodity_gold"), alpha = MiniBase("Aa01_01_Base"), beta = MiniBase("Bb01_01_Base");
    CHECK(!sm::FindRun(asker, gold, beta, alpha, &run));  // Beta Station does not sell it
    CHECK(!sm::FindRun(asker, -1, alpha, beta, &run) && !sm::FindRun(asker, gold, -1, beta, &run) && !sm::FindRun(asker, gold, alpha, 99, &run));
    fl::Known known = player.known;
    known.bases[static_cast<size_t>(beta)] = 0;
    CHECK(!sm::FindRun(sm::MakeAsker(Mini(), &MiniPatrols(), &known, &player.pilot), gold, alpha, beta, &run));
    // Without the patrols the bases and prices are there, and no way.
    CHECK(sm::FindRun(sm::MakeAsker(Mini(), nullptr, &player.known, &player.pilot), gold, alpha, beta, &run));
    CHECK(run.units == 35 && run.profit == 3500.0 && !run.run.By(fl::WayChoice::Shortest).Found());
}

// --- words ---------------------------------------------------------------------------------------------

TEST(black_market_lists_names)
{
    CHECK_EQ(sm::Listed({}), std::string());
    CHECK_EQ(sm::Listed({"A"}), std::string("A"));
    CHECK_EQ(sm::Listed({"A", "B"}), std::string("A and B"));
    CHECK_EQ(sm::Listed({"A", "B", "C"}), std::string("A, B and C"));
    CHECK_EQ(sm::Listed({"A", "B", "C", "D"}, 3), std::string("A, B, C and 1 more"));
    CHECK_EQ(sm::Listed({"A", "B", "C"}, 3), std::string("A, B and C"));
}

TEST(black_market_never_gives_a_percentage)
{
    CHECK_EQ(sm::AboutPatrols(0.0), std::string("none"));
    CHECK_EQ(sm::AboutPatrols(0.04), std::string("none"));
    CHECK_EQ(sm::AboutPatrols(0.3), std::string("under 1"));
    CHECK_EQ(sm::AboutPatrols(0.99), std::string("under 1"));
    CHECK_EQ(sm::AboutPatrols(1.0), std::string("about 1"));
    CHECK_EQ(sm::AboutPatrols(4.6), std::string("about 5"));
    CHECK_EQ(std::string(sm::LevelName(fl::WatchLevel::Quiet)), std::string("quiet"));
    CHECK_EQ(std::string(sm::LevelName(fl::WatchLevel::Watched)), std::string("watched"));
    CHECK_EQ(std::string(sm::LevelName(fl::WatchLevel::HeavilyWatched)), std::string("heavily watched"));
}

TEST(black_market_what_is_not_known_is_not_none)
{
    fl::Watch watch;
    CHECK_EQ(sm::AboutPatrols(watch), std::string("none"));
    CHECK_EQ(sm::NobodyNear(watch), std::string("No patrol that looks for it comes near."));
    watch.notKnown = 1;
    CHECK_EQ(sm::AboutPatrols(watch), std::string("not known"));
    CHECK_EQ(sm::NobodyNear(watch), std::string("Who patrols here could not be read."));
    watch.law = 4.6;
    CHECK_EQ(sm::AboutPatrols(watch), std::string("about 5 or more"));
    CHECK_EQ(std::string(sm::LevelName(fl::WatchLevel::NotKnown)), std::string("not known"));
    CHECK(sm::LevelTone(fl::WatchLevel::NotKnown) == sm::Tone::Warning);
}

TEST(black_market_tells_a_run)
{
    const Player player = Now("log-last.fl");
    const sm::Asker asker = sm::MakeAsker(Mini(), &MiniPatrols(), &player.known, &player.pilot);
    const int gold = Mini().goods.FindGood("commodity_gold"), alpha = MiniBase("Aa01_01_Base"), beta = MiniBase("Bb01_01_Base");
    fl::RunOffer run;
    CHECK(sm::FindRun(asker, gold, alpha, beta, &run));
    std::vector<sm::Phrase> words = sm::RunWords(asker, run);
    CHECK(Says(words, "A load of 35 costs 1,750. If it gets through, it brings 3,500 profit."));
    CHECK_EQ(sm::StartWords(asker, run).text, std::string("you are docked here"));
    CHECK_EQ(sm::BackWords(asker, run).text, std::string());  // the Navy let nobody they hate bring anything back
    fl::Situation liked = player.pilot;
    liked.standing["li_n_grp"] = 0.1;
    const sm::Asker welcome = sm::MakeAsker(Mini(), &MiniPatrols(), &player.known, &liked);
    fl::RunOffer andBack;
    CHECK(sm::FindRun(welcome, gold, alpha, beta, &andBack));
    CHECK_EQ(sm::BackWords(welcome, andBack).text, std::string("On the way back, within the law: 35 Water, 1,050 profit."));
    CHECK(!Says(words, "turns you away"));
    CHECK(!Says(words, "%"));

    // From Beta Station: the same run, and the base it starts from does not let the pilot in.
    const Player before = Now("log-now.fl");
    const sm::Asker there = sm::MakeAsker(Mini(), &MiniPatrols(), &before.known, &before.pilot);
    CHECK(sm::FindRun(there, gold, alpha, beta, &run));
    words = sm::RunWords(there, run);
    CHECK(Says(words, "Planet Alpha turns you away: its owners, the Alpha Navy, are hostile to you (-0.70)."));
    CHECK_EQ(sm::StartWords(there, run).text, std::string("1 jump from you"));

    // No money for even one.
    fl::Situation nearly = player.pilot;
    nearly.money = 40.0;
    const sm::Asker poor = sm::MakeAsker(Mini(), &MiniPatrols(), &player.known, &nearly);
    CHECK(sm::FindRun(poor, gold, alpha, beta, &run));
    CHECK_EQ(run.units, 0);
    CHECK(Says(sm::RunWords(poor, run), "One costs 50, and you have 40 credits."));
}

TEST(black_market_counts_a_load_that_is_paid_for)
{
    const Player player = Now("log-last.fl");
    fl::Situation loaded = player.pilot;
    const int gold = Mini().goods.FindGood("commodity_gold");
    loaded.money = 10.0;
    fl::Situation::Load load;
    load.good = gold;
    load.count = 20;
    loaded.cargo.push_back(load);
    loaded.standing["li_n_grp"] = 0.1;  // Planet Alpha takes them back
    const sm::Asker asker = sm::MakeAsker(Mini(), &MiniPatrols(), &player.known, &loaded);
    CHECK_EQ(sm::Carried(asker, gold), 20);
    CHECK_EQ(sm::Carried(sm::MakeAsker(Mini(), nullptr, nullptr, nullptr), gold), 0);
    fl::RunOffer run;
    CHECK(sm::FindRun(asker, gold, MiniBase("Aa01_01_Base"), MiniBase("Bb01_01_Base"), &run));
    const std::vector<sm::Phrase> words = sm::RunWords(asker, run);
    CHECK(Says(words, "In your hold: 20. At Beta Station they bring 3,000."));
    CHECK_EQ(sm::BackWords(asker, run).text, std::string("On the way back, within the law: 35 Water, 1,050 profit."));  // paid for with what they bring
    CHECK(!Says(words, "One costs") && !Says(words, "A load of"));
}

TEST(black_market_tells_the_legs_of_a_way)
{
    const Player player = Now("log-last.fl");
    const sm::Asker asker = sm::MakeAsker(Mini(), &MiniPatrols(), &player.known, &player.pilot);
    fl::RunOffer run;
    CHECK(sm::FindRun(asker, Mini().goods.FindGood("commodity_gold"), MiniBase("Aa01_01_Base"), MiniBase("Bb01_01_Base"), &run));
    const fl::Way& shortest = run.run.By(fl::WayChoice::Shortest);
    const fl::Way& quietest = run.run.By(fl::WayChoice::Quietest);
    CHECK_EQ(shortest.legs.size(), size_t(2));
    if (shortest.legs.size() != 2 || quietest.legs.size() != 2)
        return;
    std::printf("    %s\n    %s\n", All(sm::LegWords(asker, run.run, fl::WayChoice::Shortest, 0)).c_str(), All(sm::LegWords(asker, run.run, fl::WayChoice::Quietest, 0)).c_str());
    const std::vector<sm::Phrase> first = sm::LegWords(asker, run.run, fl::WayChoice::Shortest, 0);
    CHECK(!first.empty() && first[0].text == "By trade lane, with about 7 km of open space, to the jump gate to Beta.");
    // The Navy is hostile to this pilot and the Police are friendly: the one shoots, the other scans.
    CHECK(Says(first, "The Alpha Navy are hostile and attack at the ends of trade lanes and in open space."));
    CHECK(Says(first, "The Alpha Police scan holds at the ends of trade lanes and in open space."));
    const std::vector<sm::Phrase> last = sm::LegWords(asker, run.run, fl::WayChoice::Shortest, 1);
    CHECK(!last.empty() && last[0].text.find("of open space, down to Beta Station.") != std::string::npos);
    CHECK(Says(last, "No patrol that looks for it comes near."));
    CHECK(Says(sm::LegWords(asker, run.run, fl::WayChoice::Quietest, 0), "Past the trade lanes, about 94 km across open space, to the jump gate to Beta."));
    CHECK(sm::LegWords(asker, run.run, fl::WayChoice::Shortest, 9).empty());
    CHECK(sm::ScannedIn(shortest) == (std::vector<int>{0}));
}

TEST(black_market_tells_where_to_turn)
{
    using namespace smuggle_install;
    const auto told = [](const fl::Known* known) {
        sm::Asker asker = sm::MakeAsker(Made(), &MadePatrols(), known, nullptr);
        const fl::Exposure exposure(Made(), MadePatrols(), Good("commodity_spice"));
        const fl::SmugglingRun run = fl::WayFinder(Made(), exposure, asker.rules).Plan(Base("Si01_01_Base"), Base("Si01_02_Base"));
        return sm::LegWords(asker, run, fl::WayChoice::Quietest, 0);
    };
    const std::string end = Made().baseNames[static_cast<size_t>(Base("Si01_02_Base"))], third = Made().baseNames[static_cast<size_t>(Base("Si01_03_Base"))];
    std::vector<sm::Phrase> words = told(nullptr);
    CHECK_EQ(words.size(), size_t(3));
    CHECK_EQ(All(words), "No trade lane: about 35 km of open space, to the jump hole to " + Made().systemNames[static_cast<size_t>(System("Sj01"))] +
                             ", and turn there. | Then no trade lane: about 35 km of open space, down to " + end + ". | No patrol that looks for it comes near.");

    fl::Known known;
    known.systems.assign(Made().universe.systems.size(), 1);
    known.bases.assign(Made().universe.bases.size(), 1);
    known.jumps.assign(Made().universe.jumps.size(), 0);
    words = told(&known);
    CHECK(words.size() == 3 && words[0].text == "No trade lane: about 36 km of open space, to " + third + ", and turn there.");
}

TEST(black_market_warns_of_what_wears_the_hull)
{
    using namespace smuggle_install;
    const sm::Asker asker = sm::MakeAsker(Made(), &MadePatrols(), nullptr, nullptr);
    fl::SmugglingRun run;
    run.good = Good("commodity_spice");
    run.sellBase = Base("Sd01_01_Base");
    const auto says = [&](bool danger, double hullDamage) {
        fl::WayLeg leg;
        leg.system = System("Sd01");
        leg.danger = danger;
        leg.hullDamage = hullDamage;
        fl::WayLeg::Flight flight;
        flight.openMetres = 5000.0;
        leg.flights = {flight};
        run.ways[static_cast<size_t>(fl::WayChoice::Shortest)].legs = {leg};
        return All(sm::LegWords(asker, run, fl::WayChoice::Shortest, 0));
    };
    CHECK(says(true, 0.0).find("The straight line runs through a star or a planet: fly round it.") != std::string::npos);
    CHECK(says(false, 1562.5).find("The straight line runs a long way through radiation, a minefield or the like: fly round it.") != std::string::npos);
    CHECK(says(true, 1562.5).find("fly round it. | It runs a long way through radiation, a minefield or the like as well: keep clear of that too. "
                                  "Straight through, and close round the star or planet, that takes about 1,600 off the ship at cruise speed, by estimate.") != std::string::npos);
    CHECK(says(false, 312.5).find("Radiation, a minefield or the like on the way takes something off the ship.") != std::string::npos);
    for (const double little : {0.0, 60.0}) {
        const std::string words = says(false, little);
        CHECK(words.find("star") == std::string::npos && words.find("adiation") == std::string::npos);
    }
}

TEST(black_market_warns_of_a_cloud_there_is_no_way_round)
{
    using namespace smuggle_install;
    const sm::Asker asker = sm::MakeAsker(Made(), &MadePatrols(), nullptr, nullptr);
    const fl::Exposure exposure(Made(), MadePatrols(), Good("commodity_spice"));
    fl::RunOffer offer;
    offer.run = fl::WayFinder(Made(), exposure, asker.rules).Plan(Base("Sk01_01_Base"), Base("Sk01_02_Base"));
    const fl::Way& way = offer.run.By(fl::WayChoice::Quietest);
    CHECK(way.legs.size() == 1 && way.jumps == 0);
    CHECK_NEAR(way.hullDamage, 2422.03, 0.1);
    CHECK_EQ(sm::AboutHull(way), std::string("about 2,400"));
    const std::vector<sm::Phrase> words = sm::LegWords(asker, offer.run, fl::WayChoice::Quietest, 0);
    CHECK(Says(words, "Radiation, a minefield or the like lies around where the open flight begins or ends. Straight through it, that takes about 2,400 off the ship at cruise "
                      "speed, by estimate."));
    CHECK(!Says(words, "fly round it"));  // nobody can
    CHECK(std::any_of(words.begin(), words.end(), [](const sm::Phrase& phrase) { return phrase.tone == sm::Tone::Warning && phrase.text.find("adiation") != std::string::npos; }));
    CHECK(Says(sm::RunWords(asker, offer), "Radiation, a minefield or the like takes a lot off the ship on every way (about 2,400), by estimate."));

    // With a star in the way the number is for going close round it, and the words say so.
    fl::RunOffer starry;
    starry.run = fl::WayFinder(Made(), exposure, asker.rules).Plan(Base("Sk01_03_Base"), Base("Sk01_05_Base"));
    const std::vector<sm::Phrase> round = sm::LegWords(asker, starry.run, fl::WayChoice::Quietest, 0);
    CHECK(Says(round, "The straight line runs through a star or a planet: fly round it."));
    CHECK(Says(round, "Radiation, a minefield or the like lies around where the open flight begins or ends. Straight through it, and close round the star or planet, "
                      "that takes about 2,200 off the ship at cruise speed, by estimate."));
    CHECK(Says(sm::RunWords(asker, starry), "off the ship on every way (about 2,200), by estimate."));

    // Only on some of the ways, and some of it to be flown round.
    for (fl::Way& one : offer.run.ways) {
        one.hullDamage = one.legs[0].hullDamage = one.legs[0].hullAtEnds = 0.0;
    }
    CHECK(!Says(sm::RunWords(asker, offer), "adiation") && !Says(sm::LegWords(asker, offer.run, fl::WayChoice::Quietest, 0), "adiation"));
    offer.run.ways[static_cast<size_t>(fl::WayChoice::Balanced)].hullDamage = 1949.0;
    offer.run.ways[static_cast<size_t>(fl::WayChoice::Quietest)].hullDamage = 5420.0;
    CHECK(Says(sm::RunWords(asker, offer), "takes a lot off the ship on the balanced way (about 1,900) and the quietest way (about 5,400), by estimate."));
    // Every one of them by its own number, as many figures as there are on the real map: above the table there is
    // room for three lines, of 73 to 79 of these letters each in the smallest window.
    fl::RunOffer heavy = offer;
    double taken = 42907.0;
    for (const fl::WayChoice kind : {fl::WayChoice::Shortest, fl::WayChoice::Balanced, fl::WayChoice::Quietest})
        heavy.run.ways[static_cast<size_t>(kind)].hullDamage = taken += 1000.0;
    size_t longest = 0;
    for (const sm::Phrase& phrase : sm::RunWords(asker, heavy))
        if (phrase.text.find("adiation") != std::string::npos)
            longest = phrase.text.size();
    CHECK(longest > 0 && longest <= 210);
    fl::WayLeg& leg = offer.run.ways[static_cast<size_t>(fl::WayChoice::Quietest)].legs[0];
    leg.hullDamage = 1700.0;
    leg.hullAtEnds = 550.0;
    const std::vector<sm::Phrase> both = sm::LegWords(asker, offer.run, fl::WayChoice::Quietest, 0);
    CHECK(Says(both, "that takes about 550 off the ship") && Says(both, "The straight line runs a long way through radiation, a minefield or the like: fly round it. Straight through, that takes about 1,200 off the ship"));

    // What is not known is not little.
    fl::Way part;
    part.legs.resize(2);
    part.legs[0].flights.resize(1);
    CHECK_EQ(sm::AboutHull(part), std::string("not known"));
    CHECK_EQ(sm::WearLine(part), std::string("Off the ship: not known."));
    part.hullDamage = 5420.0;
    CHECK_EQ(sm::AboutHull(part), std::string("about 5,400 or more"));
    CHECK_EQ(sm::WearLine(part), std::string("Off the ship: about 5,400 or more, by estimate; hull and equipment share it."));
    part.legs[1].flights.resize(1);
    CHECK_EQ(sm::WearLine(part), std::string("Off the ship: about 5,400, by estimate; hull and equipment share it."));
    part.hullDamage = 99.0;
    CHECK_EQ(sm::AboutHull(part), std::string("little"));
    CHECK_EQ(sm::WearLine(part), std::string("Off the ship: little, by estimate."));
    part.hullDamage = 0.0;  // through nothing that takes anything: nothing to say
    CHECK_EQ(sm::WearLine(part), std::string());
    CHECK_EQ(sm::WearLine(fl::Way()), std::string());
}

TEST(black_market_names_the_hostile_on_the_way_and_whom_to_square_alike)
{
    // Sf01 is full of people who never look for spice: no patrol to count, and shots from them all the same.
    using namespace smuggle_install;
    fl::Situation pilot;
    pilot.hold = 40;
    pilot.money = 100000.0;
    pilot.closedJumps.assign(Made().universe.jumps.size(), 0);
    const sm::Asker asker = sm::MakeAsker(Made(), &MadePatrols(), nullptr, &pilot);
    const auto told = [&](const char* where, std::string* square) {
        fl::RunOffer run;
        CHECK(sm::FindRun(asker, Good("commodity_spice"), Base("Sa01_01_Base"), Base("Sd01_01_Base"), &run));
        const fl::Way& way = run.run.By(fl::WayChoice::Quietest);
        for (const fl::ToSquare& one : way.toSquare)
            if (one.faction == Faction("fc_foe_grp"))
                *square = All(sm::SquareWords(asker, run, one));
        for (size_t leg = 0; leg < way.legs.size(); ++leg)
            if (way.legs[leg].system == System(where))
                return sm::LegWords(asker, run.run, fl::WayChoice::Quietest, leg);
        return std::vector<sm::Phrase>();
    };
    const auto allClear = [](const std::vector<sm::Phrase>& words) {
        return std::any_of(words.begin(), words.end(), [](const sm::Phrase& phrase) { return phrase.tone == sm::Tone::Good; });
    };
    std::string square;
    CHECK(allClear(told("Sf01", &square)) && square.empty());  // nobody minds the pilot
    pilot.standing["fc_foe_grp"] = -0.7;
    const std::string system = Made().systemNames[static_cast<size_t>(System("Sf01"))];
    const std::vector<sm::Phrase> words = told("Sf01", &square);
    CHECK(square.find("Their ships attack you in " + system + ".") != std::string::npos);
    CHECK(Says(words, "An unknown faction are hostile and fly in this system: they attack you where they meet you."));  // that install names nobody
    CHECK(Says(words, "No patrol that looks for it comes near."));
    CHECK(!allClear(words));
    CHECK(allClear(told("Sg01", &square)));  // where they do not fly
}

TEST(black_market_tells_whom_to_square)
{
    CHECK(std::string(sm::kBribesDoNotStopScans).find("never stops the law's scans") != std::string::npos);
    const Player player = Now("log-now.fl");
    const sm::Asker asker = sm::MakeAsker(Mini(), &MiniPatrols(), &player.known, &player.pilot);
    fl::RunOffer run;
    CHECK(sm::FindRun(asker, Mini().goods.FindGood("commodity_gold"), MiniBase("Aa01_01_Base"), MiniBase("Bb01_01_Base"), &run));
    std::vector<std::string> asked;
    for (const fl::ToSquare& one : run.run.By(fl::WayChoice::Shortest).toSquare) {
        const std::vector<sm::Phrase> words = sm::SquareWords(asker, run, one);
        CHECK(!words.empty());
        const std::string& who = Mini().factionNames[static_cast<size_t>(one.faction)];
        asked.push_back(who);
        if (who == "Alpha Navy") {
            CHECK(Says(words, "Planet Alpha is theirs, and they turn you away. Their ships attack you in Alpha. Both stop above -0.60."));
            CHECK(Says(words, "On better terms they still scan for it."));
        } else if (who == "Alpha Police") {
            CHECK(Says(words, "Beta Station is theirs, and they let you dock."));
            CHECK(Says(words, "They scan for it, however well they regard you."));
        }
    }
    CHECK_EQ(std::count(asked.begin(), asked.end(), "Alpha Navy"), 1);
    CHECK_EQ(std::count(asked.begin(), asked.end(), "Alpha Police"), 1);

    // Owners who are hostile and refuse to sell it as well: one standing for each.
    fl::ToSquare both;
    both.faction = Mini().factions.Find("li_n_grp");
    both.standing = -0.7;
    both.ownsBuyBase = both.hostile = both.wontSell = true;
    both.needed = -0.6;
    both.neededToBuy = 0.4;
    CHECK_EQ(All(sm::SquareWords(asker, run, both)),
             std::string("Planet Alpha is theirs, and they turn you away. That stops above -0.60. They sell it to those they regard at least 0.40."));
    // Better terms do not open what the story has closed.
    Player barred = player;
    barred.pilot.closedBases.assign(Mini().universe.bases.size(), 0);
    barred.pilot.closedBases[static_cast<size_t>(MiniBase("Aa01_01_Base"))] = 1;
    const sm::Asker waiting = sm::MakeAsker(Mini(), &MiniPatrols(), &barred.known, &barred.pilot);
    CHECK_EQ(All(sm::SquareWords(waiting, run, both)),
             std::string("Planet Alpha is theirs, and they turn you away. That stops above -0.60. They sell it to those they regard at least 0.40. "
                         "But the story has closed Planet Alpha for now, whatever they think of you."));
    // The same people own both ends.
    fl::ToSquare ends;
    ends.faction = Mini().factions.Find("li_n_grp");
    ends.standing = 0.1;
    ends.ownsBuyBase = ends.ownsSellBase = true;
    CHECK_EQ(All(sm::SquareWords(asker, run, ends)), std::string("Planet Alpha and Beta Station are theirs, and they let you dock."));
    Player shut = player;
    shut.pilot.closedBases.assign(Mini().universe.bases.size(), 0);
    const sm::Asker outside = sm::MakeAsker(Mini(), &MiniPatrols(), &shut.known, &shut.pilot);
    shut.pilot.closedBases[static_cast<size_t>(MiniBase("Bb01_01_Base"))] = 1;
    CHECK_EQ(All(sm::SquareWords(outside, run, ends)), std::string("Planet Alpha and Beta Station are theirs. The story has closed Beta Station for now."));
    shut.pilot.closedBases[static_cast<size_t>(MiniBase("Aa01_01_Base"))] = 1;
    CHECK_EQ(All(sm::SquareWords(outside, run, ends)), std::string("Planet Alpha and Beta Station are theirs. The story has closed both for now."));
    // Robbers, who leave alone whom they like.
    fl::ToSquare robbers;
    robbers.faction = Mini().factions.Find("fc_a_grp");
    robbers.standing = 0.1;
    robbers.robs = true;
    robbers.needed = 0.2;
    robbers.systems = {1};
    CHECK_EQ(All(sm::SquareWords(asker, run, robbers)), std::string("Outside the law, and after this cargo in Beta. Above 0.20 they leave you alone."));
    robbers.hostile = true;
    CHECK_EQ(All(sm::SquareWords(asker, run, robbers)), std::string("Hostile, outside the law, and after this cargo in Beta. Above 0.20 they leave you alone."));
}

TEST(black_market_tells_what_a_bribe_takes)
{
    const fl::Index& index = Mini();
    fl::RepRules rules;
    fl::LoadRepRules(index.files.dataDir, index.factions, index.universe, &rules);
    const Player player = Now("log-now.fl");
    const auto about = [&](const char* faction) {
        fl::RepQuery query;
        query.faction = index.factions.Find(faction);
        query.pilot = &player.pilot;
        query.known = &player.known;
        return sm::BribeWords(index, fl::PlanStanding(index, rules, query)).text;
    };
    CHECK(about("fc_b_grp").find("A bribe for them is sold at Beta Station (Beta), for about ") == 0);
    CHECK(about("fc_a_grp").find("A bribe for them is sold at Beta Station (Beta), for about ") == 0);
    CHECK(about("fc_a_grp").find("more than you have") != std::string::npos);
    CHECK_EQ(about("gd_z_grp"), std::string("Nobody you have met sells a bribe for them."));
    CHECK_EQ(about("li_n_grp"), std::string("Nobody sells a bribe for them."));
    CHECK_EQ(about("li_p_grp"), std::string());  // they like the pilot as well as money could make them
    CHECK_EQ(sm::BribeWords(index, fl::RepPlan()).text, std::string());
}

TEST(black_market_teaches_from_the_library)
{
    std::string all;
    for (const sm::Lesson& lesson : sm::HowItWorks())
        for (const std::string& point : lesson.points)
            all += point + "\n";
    CHECK(all.find("2.5 km") != std::string::npos && all.find("500 m") != std::string::npos && all.find("20 seconds") != std::string::npos);
    CHECK(all.find("bribe never stops") != std::string::npos);
    CHECK(all.find("not been tried out in flight") != std::string::npos);
    CHECK(all.find('%') == std::string::npos);
    // What is counted, and how: convoys are, and the numbers after the encounters are weights.
    CHECK(all.find("Convoys of freighters on the trade paths do so too.") != std::string::npos);
    CHECK(all.find("each by its weight against the others") != std::string::npos);
    CHECK(all.find("Where the files could not be read it says so, and such a way is taken for a heavily watched one.") != std::string::npos);
    CHECK(all.find("The number of patrols is more likely too high than too low") != std::string::npos);
    // What the number for radiation is, that it can be wrong either way, and what nobody knows.
    CHECK(all.find("Where a star or a planet is in the way, the way close round it is counted.") != std::string::npos);
    // The hulls of the ships there are, to set those numbers against: the install's own. Where it does not say, nothing is said.
    const auto lessons = [](const fl::Index* index) {
        std::string text;
        for (const sm::Lesson& lesson : sm::HowItWorks(index))
            for (const std::string& point : lesson.points)
                text += point + "\n";
        return text;
    };
    fl::Index other = smuggle_install::Made();
    CHECK(lessons(&other).find("is not counted. The ships you can fly have hulls of 1,300 to 9,200.\n") != std::string::npos);
    for (fl::Ship& ship : other.goods.ships)
        ship.hullPoints = ship.hullPoints > 1300.0 ? 0.0 : ship.hullPoints;
    CHECK(lessons(&other).find("is not counted. The ships you can fly have hulls of 1,300.\n") != std::string::npos);
    for (fl::Ship& ship : other.goods.ships)
        ship.hullPoints = 0.0;
    CHECK(lessons(&other).find("have hulls of") == std::string::npos && lessons(nullptr) == lessons(&other));
    CHECK(all.find("take off the ship is an estimate too") != std::string::npos && all.find("the hull") != std::string::npos && all.find("off the hull") == std::string::npos);
    CHECK(all.find("For the hull alone the number is too high: mounted equipment takes its share, and wears as well.") != std::string::npos);
    CHECK(all.find("For the whole ship it can be too low: the time it takes to reach cruise speed, to dock and to jump is not counted.") != std::string::npos);
    CHECK(all.find("A circle wide enough to stay out of the cloud as well costs less.") != std::string::npos);
    CHECK(all.find("Nothing was found in the game's code by which a shield keeps any of it off; whether armour or a trade lane does is not known.") != std::string::npos);
}

TEST(black_market_talk_is_said_once)
{
    const fl::Index& index = Mini();
    fl::Lore lore;
    fl::LoadLore(index.files.dataDir, &lore);
    const int gold = index.goods.FindGood("commodity_gold");
    const std::vector<fl::Mention> mentions = fl::FindMentions(index, lore, {gold});
    const Player player = Now("log-last.fl");
    const sm::Asker asker = sm::MakeAsker(index, &MiniPatrols(), &player.known, &player.pilot);
    std::vector<sm::Talk> talk = sm::TalkAbout(asker, lore, mentions, gold, 40);
    CHECK_EQ(talk.size(), size_t(1));
    if (talk.size() == 1) {
        CHECK_EQ(talk[0].text, std::string("Gold is cheap at Beta.\nYou didn\xE2\x80\x99t hear it from me."));
        CHECK(talk[0].bases == (std::vector<int>{MiniBase("Aa01_01_Base")}));
    }
    // The same mention at a second base is the same rumour.
    std::vector<fl::Mention> twice = mentions;
    if (!twice.empty()) {
        twice.push_back(twice[0]);
        twice.back().base = MiniBase("Bb01_01_Base");
        talk = sm::TalkAbout(asker, lore, twice, gold, 40);
        CHECK(talk.size() == 1 && talk[0].bases.size() == 2);
    }
    CHECK(sm::TalkAbout(asker, lore, {}, gold, 40).empty());
}

TEST(black_market_fences_are_worth_going_to)
{
    using namespace smuggle_install;
    const auto fences = [](const char* good) {
        std::string text;
        for (const fl::Contraband& one : fl::FindContraband(Made(), fl::TradeRules()))
            if (one.good == Good(good))
                for (const fl::Dealer& fence : sm::Fences(one)) {
                    text += (text.empty() ? "" : " ") + Made().universe.bases[static_cast<size_t>(fence.base)].nickname;
                    CHECK(fence.unlawful && fence.price > one.sellers.front().price);
                }
        return text;
    };
    std::printf("    spice: %s; relics: %s\n", fences("commodity_spice").c_str(), fences("commodity_relics").c_str());
    CHECK(!fences("commodity_spice").empty());
}

TEST(black_market_says_of_fences_what_is_true_of_them)
{
    fl::Known known;
    sm::Asker asker = sm::MakeAsker(Mini(), &MiniPatrols(), nullptr, nullptr);
    fl::Contraband good;
    const auto dealer = [](double price, bool unlawful, bool closed = false) {
        fl::Dealer one;
        one.base = 0;
        one.price = price;
        one.unlawful = unlawful;
        one.closed = closed;
        return one;
    };
    good.sellers = {dealer(100.0, false)};
    good.buyers = {dealer(300.0, true), dealer(200.0, true), dealer(150.0, false), dealer(120.0, true), dealer(100.0, true), dealer(80.0, true)};
    CHECK_EQ(sm::Fences(good).size(), size_t(3));
    CHECK_EQ(sm::FencesHeading(asker, good), std::string("Bases outside the law that pay more than it costs:"));
    CHECK_EQ(sm::FencesFoot(good, 3), std::string());
    CHECK_EQ(sm::FencesFoot(good, 2), std::string("1 more pays no more than these."));
    CHECK_EQ(sm::FencesFoot(good, 1), std::string("2 more pay no more than these."));
    good.buyers[1].closed = true;
    CHECK_EQ(sm::Fences(good).size(), size_t(2));
    CHECK_EQ(sm::FencesFoot(good, 2), std::string("1 is closed by the story for now."));
    CHECK_EQ(sm::FencesFoot(good, 1), std::string("1 more pays no more than these. 1 is closed by the story for now."));

    // They buy it, and it brings nothing.
    good.buyers = {dealer(100.0, true), dealer(80.0, true)};
    CHECK(sm::Fences(good).empty());
    CHECK_EQ(sm::FencesHeading(asker, good), std::string("No base outside the law pays more for it than it costs."));
    CHECK_EQ(sm::FencesFoot(good, 0), std::string());
    // Nobody known sells it: what it costs is not known either.
    good.sellers.clear();
    CHECK_EQ(sm::FencesHeading(asker, good), std::string("Bases outside the law that buy it:"));
    // The only ones that would are closed.
    good.buyers = {dealer(100.0, true, true)};
    CHECK_EQ(sm::FencesHeading(asker, good), std::string("No base outside the law pays for it now: the story has closed the one that would."));
    asker.rules.known = &known;
    good.buyers.push_back(dealer(90.0, true, true));
    CHECK_EQ(sm::FencesHeading(asker, good), std::string("No base outside the law that you know pays for it now: the story has closed the 2 that would."));
    good.buyers = {dealer(100.0, false)};
    CHECK_EQ(sm::FencesHeading(asker, good), std::string("No base outside the law that you know pays for it."));
}

// "Bases outside the law that pay more than it costs" and "buy at" stand on one page: what it costs is what the base
// asks that is named there.
TEST(black_market_fences_go_by_the_price_the_page_names)
{
    using namespace smuggle_install;
    // 80 at Sa01_02, which does not sell it to this pilot; 100 at Sa01_01, which does. The den at Sa01_02 pays 80 as well.
    fl::Situation pilot;
    pilot.hold = 10;
    pilot.money = 10000.0;
    pilot.rank = 1;
    pilot.closedJumps.assign(Made().universe.jumps.size(), 0);
    pilot.closedBases.assign(Made().universe.bases.size(), 0);
    fl::Index index = Made();
    const sm::Asker asker = sm::MakeAsker(index, &MadePatrols(), nullptr, &pilot);
    const int dear = Base("Sa01_01_Base"), cheap = Base("Sa01_02_Base");
    int looked = 0, named = 0;
    // Every base that deals in it outside the law at every price round the two, with runs and without any.
    for (const bool shut : {false, true}) {
        std::fill(pilot.closedJumps.begin(), pilot.closedJumps.end(), static_cast<char>(shut));
        for (const double price : {70.0, 80.0, 90.0, 100.0, 110.0})
            for (fl::Contraband one : sm::FindOffers(asker).goods) {
                if (one.good != Good("commodity_spice"))
                    continue;
                CHECK(!one.sellers.empty() && one.sellers.front().base == cheap && one.sellers.front().refusal.Any());
                const sm::Ends ends = sm::WhereItPays(asker, one);
                CHECK_EQ(ends.buyBase, dear);
                const double costs = index.PriceAt(ends.buyBase, one.good);
                for (fl::Dealer& buyer : one.buyers)
                    if (buyer.base != dear && buyer.base != ends.sellBase) {
                        buyer.unlawful = true;
                        buyer.price = price;
                    }
                bool more = false;
                for (const fl::Dealer& fence : sm::Fences(one)) {
                    CHECK(fence.price > costs);
                    ++named;
                }
                for (const fl::Dealer& buyer : one.buyers)
                    more = more || (buyer.unlawful && buyer.price > costs);
                CHECK_EQ(sm::FencesHeading(asker, one) == "Bases outside the law that pay more than it costs:", more);
                ++looked;
            }
    }
    CHECK_EQ(looked, 10);
    CHECK(named > 0);
}

TEST(black_market_says_where_it_pays_and_what_stands_in_the_way)
{
    using namespace smuggle_install;
    const int cheapest = Base("Sa01_01_Base"), dearest = Base("Sd01_01_Base"), other = Base("Sf01_01_Base");
    fl::Situation pilot;
    pilot.hold = 10;
    pilot.money = 10000.0;
    pilot.rank = 1;
    pilot.closedJumps.assign(Made().universe.jumps.size(), 0);
    pilot.closedBases.assign(Made().universe.bases.size(), 0);
    const sm::Asker asker = sm::MakeAsker(Made(), &MadePatrols(), nullptr, &pilot);
    const auto spice = [&]() {
        for (const fl::Contraband& one : sm::FindOffers(asker).goods)
            if (one.good == Good("commodity_spice"))
                return one;
        CHECK(false);
        return fl::Contraband();
    };
    const auto name = [](int base) { return Made().baseNames[static_cast<size_t>(base)]; };
    sm::Ends ends = sm::WhereItPays(asker, spice());
    CHECK(ends.buyBase == cheapest && ends.sellBase == dearest && ends.words.empty());

    // Hostile owners can be squared: still named, with what stands in the way.
    pilot.standing["law_n_grp"] = -0.8;
    ends = sm::WhereItPays(asker, spice());
    CHECK_EQ(ends.sellBase, dearest);
    CHECK(Says(ends.words, name(dearest) + " turns you away: its owners, "));
    pilot.standing.clear();

    // Closed by the story: another one is named, and that this one would pay more is said.
    pilot.closedBases[static_cast<size_t>(dearest)] = 1;
    ends = sm::WhereItPays(asker, spice());
    CHECK(ends.buyBase == cheapest && ends.sellBase == other);
    CHECK_EQ(All(ends.words), name(dearest) + " would pay 500, but the story has closed it for now.");

    // Every base that pays more is closed: no run, and the reason is that.
    pilot.closedBases[static_cast<size_t>(other)] = 1;
    const fl::Contraband none = spice();
    CHECK_EQ(none.sellBase, -1);
    CHECK_EQ(sm::WhyNotThis(asker, none), std::string("No run with it can be flown for now: the story has closed a base that each of them needs."));
    ends = sm::WhereItPays(asker, none);
    CHECK(ends.sellBase >= 0 && !pilot.Closed(ends.sellBase));  // where they are who sell it themselves
    CHECK_EQ(ends.buyBase, cheapest);                           // not the cheaper one that does not sell it to this pilot
    CHECK(Says(ends.words, " would pay 500, but the story has closed it for now."));
    // And with nobody left who buys it, the one that is named is said to be closed.
    for (char& closed : pilot.closedBases)
        closed = 1;
    ends = sm::WhereItPays(asker, spice());
    CHECK(ends.buyBase == Base("Sa01_02_Base") && ends.sellBase == dearest);
    CHECK(Says(ends.words, name(ends.buyBase) + " is closed by the story for now: you cannot dock there.") &&
          Says(ends.words, name(dearest) + " is closed by the story for now: you cannot dock there."));
    // One that is closed and cheaper than where it can be had now.
    pilot.closedBases.assign(Made().universe.bases.size(), 0);
    pilot.closedBases[static_cast<size_t>(Base("Sa01_02_Base"))] = 1;
    pilot.standing["fc_den_grp"] = 0.5;  // they sell it to those they regard this well,
    pilot.rank = 5;                      // and who have come this far
    ends = sm::WhereItPays(asker, spice());
    CHECK(ends.buyBase == cheapest && ends.sellBase == dearest);
    CHECK(All(ends.words) == name(Base("Sa01_02_Base")) + " asks only 80, but the story has closed it for now.");
    fl::Contraband unknown;
    unknown.good = Good("commodity_spice");
    ends = sm::WhereItPays(asker, unknown);
    CHECK(ends.buyBase == -1 && ends.sellBase == -1 && ends.words.empty());
}

TEST(black_market_says_what_the_order_of_the_runs_goes_by)
{
    const Player player = Now("log-last.fl");
    sm::Asker asker = sm::MakeAsker(Mini(), &MiniPatrols(), &player.known, &player.pilot);
    CHECK_EQ(std::string(sm::kRunsOrder), std::string("Best first, by estimate: point at one."));  // no wider than the list
    CHECK(std::string(sm::kRunsOrderTip).find("for each jump on the average") != std::string::npos && std::string(sm::kRunsOrderTip).find("estimate") != std::string::npos);
    // Those that lose go by the whole loss, not by the jump (smuggle_runs_that_lose_on_the_average_come_last).
    CHECK(std::string(sm::kRunsOrderTip).find("those that lose come last, the smallest loss first") != std::string::npos);
    fl::RunOffer run;
    CHECK_EQ(sm::RunTip(asker, run), std::string());  // no way: nothing to say
    fl::Way& way = run.run.ways[static_cast<size_t>(fl::WayChoice::Balanced)];
    way.legs.resize(4);
    way.jumps = 3;
    run.units = 10;
    run.approach = 2;
    run.expected = 12345.0;
    run.expectedPerJump = 2469.0;
    CHECK_EQ(sm::RunTip(asker, run), std::string("On the average it brings about 12,000 credits by the balanced way, the loads you would lose counted in: an estimate. "
                                                 "That is about 2,500 for each of 5 jumps, 2 of them to where it starts."));
    run.approach = 0;
    CHECK(sm::RunTip(asker, run).find("for each of 3 jumps.") != std::string::npos);
    asker.from = -1;
    CHECK(sm::RunTip(asker, run).find("The way to where it starts is not in it") != std::string::npos);
    run.expected = -840.0;
    CHECK_EQ(sm::RunTip(asker, run), std::string("On the average it loses about 840 credits by the balanced way, by estimate, and it pays by neither of the others: too many loads would be found."));
    way.watch.notKnown = 1;
    CHECK(sm::RunTip(asker, run).find("is not known") != std::string::npos && sm::RunTip(asker, run).find("840") == std::string::npos);
}

TEST(black_market_names_who_looks_for_a_good)
{
    // The faction the files say nothing about wants it too, and is neither the law nor a robber.
    const sm::Asker asker = sm::MakeAsker(Mini(), &MiniPatrols(), nullptr, nullptr);
    const sm::Offers offers = sm::FindOffers(asker);
    CHECK(offers.goods.size() == 1);
    if (offers.goods.size() == 1)
        CHECK_EQ(All(sm::WhoLooks(Mini(), offers.goods[0])), std::string("Scanned for by Alpha Police and Alpha Navy. | Robbers want it for themselves: Anglers and Bandits."));
}

// --- a real install and the newest real save ----------------------------------------------------------

TEST(full_black_market_page)
{
    const fl::Index* index = fulldata::Install();
    if (index == nullptr) return;
    static fl::PatrolMap patrols;
    fl::LoadPatrols(*index, &patrols);
    static fl::Lore lore;
    fl::LoadLore(index->files.dataDir, &lore);
    static fl::RepRules rules;
    fl::LoadRepRules(index->files.dataDir, index->factions, index->universe, &rules);

    static fl::Situation pilot;
    static fl::Known known;
    bool player = false;
    int reached = -1;
    std::filesystem::path folder;
    if (fulldata::Saves(&folder)) {
        fl::SaveFile newest;
        fl::Pilot raw;
        fl::Visited visited;
        std::string error;
        player = fl::NewestSave(folder, &newest) && fl::LoadPilot(newest.path, &raw, &error) && fl::LoadVisited(newest.path, &visited, &error);
        pilot = fl::MakeSituation(*index, raw);
        known = fl::MakeKnown(index->universe, visited);
        reached = fl::StoryReached(raw.mission, raw.missionNum);
    }
    std::vector<int> goods;
    for (const fl::Contraband& one : fl::FindContraband(*index, fl::TradeRules()))
        goods.push_back(one.good);
    const std::vector<fl::Mention> mentions = fl::FindMentions(*index, lore, goods);
    for (int round = 0; round < 2; ++round) {
        if (round == 1 && !player)
            break;
        const sm::Asker asker = round == 0 ? sm::MakeAsker(*index, &patrols, nullptr, nullptr) : sm::MakeAsker(*index, &patrols, &known, &pilot);
        const sm::Offers offers = sm::FindOffers(asker);
        std::printf("    %s: %zu goods; open: %s; closed: %s\n", round == 0 ? "everything, nobody" : "the newest save", offers.goods.size(),
                    Runs(*index, offers.open).c_str(), Runs(*index, offers.closed).c_str());
        std::printf("      %s\n", sm::WhyNoRuns(asker, offers).text.c_str());
        for (const fl::Contraband& one : offers.goods)
            std::printf("      %s: %s\n", index->goodNames[static_cast<size_t>(one.good)].c_str(), one.sellBase < 0 ? sm::WhyNotThis(asker, one).c_str() : "has a run");
        CHECK(round == 1 || (offers.goods.size() == 2 && offers.open.size() == sm::kMostRuns && offers.closed.empty()));
        for (const std::vector<fl::RunOffer>* runs : {&offers.open, &offers.closed})
            for (const fl::RunOffer& run : *runs) {
                const std::vector<sm::Phrase> words = sm::RunWords(asker, run);
                CHECK(!words.empty() && !Says(words, "%"));
                CHECK(run.units > 0);
                // Worked out here from the save alone: whose base it is, what they think of the pilot,
                // and what the story has closed. Whoever is docked somewhere is in, and can leave.
                const auto shut = [&](int base) {
                    const int owner = index->baseOwner[static_cast<size_t>(base)];
                    const auto standing = owner < 0 ? pilot.standing.end() : pilot.standing.find(fl::ToLower(index->factions.factions[static_cast<size_t>(owner)].nickname));
                    return (standing != pilot.standing.end() && standing->second <= -0.6) || pilot.closedBases[static_cast<size_t>(base)] != 0;
                };
                const bool can = round == 0 || ((pilot.base == run.run.buyBase || !shut(run.run.buyBase)) && !shut(run.run.sellBase));
                CHECK_EQ(runs == &offers.open, can);
                for (const fl::WayChoice choice : {fl::WayChoice::Shortest, fl::WayChoice::Balanced, fl::WayChoice::Quietest}) {
                    const fl::Way& way = run.run.By(choice);
                    CHECK(way.Found());
                    for (size_t leg = 0; leg < way.legs.size(); ++leg)
                        CHECK(sm::LegWords(asker, run.run, choice, leg).size() >= 2);
                    for (const fl::ToSquare& one : way.toSquare)
                        CHECK(!sm::SquareWords(asker, run, one).empty());
                }
                if (runs == &offers.closed || (round == 0 && &run == &offers.open.front())) {
                    std::printf("      %s\n", All(words).c_str());
                    const fl::Way& way = run.run.By(fl::WayChoice::Quietest);
                    for (size_t leg = 0; leg < way.legs.size(); ++leg)
                        std::printf("        %s: %s\n", index->systemNames[static_cast<size_t>(way.legs[leg].system)].c_str(), All(sm::LegWords(asker, run.run, fl::WayChoice::Quietest, leg)).c_str());
                    for (const fl::ToSquare& one : way.toSquare) {
                        fl::RepQuery query;
                        query.faction = one.faction;
                        query.pilot = &pilot;
                        query.known = asker.rules.known;
                        std::printf("        %s: %s | %s\n", index->factionNames[static_cast<size_t>(one.faction)].c_str(), All(sm::SquareWords(asker, run, one)).c_str(),
                                    sm::BribeWords(*index, fl::PlanStanding(*index, rules, query)).text.c_str());
                    }
                }
            }
        for (const fl::Contraband& one : offers.goods) {
            const std::vector<sm::Talk> talk = sm::TalkAbout(asker, lore, mentions, one.good, round == 0 ? 42 : reached);
            const auto told = static_cast<size_t>(std::count_if(talk.begin(), talk.end(), [](const sm::Talk& t) { return t.told; }));
            std::printf("      %s: %zu rumours, %zu told now\n", index->goodNames[static_cast<size_t>(one.good)].c_str(), talk.size(), told);
            for (const sm::Talk& t : talk)
                CHECK(!t.text.empty() && !t.bases.empty());
        }
    }
}
