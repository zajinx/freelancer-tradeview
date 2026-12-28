// Review of 0.5.0, part 2 (standing and smuggling), by the Fable reviewer.
//
// These tests either show a finding, or check the product against something worked out without it:
//   review_whole_pages_on_the_games_thread   everything the two pages work out, for every real save, with the
//                                            x87 unit as Direct3D 8 leaves it, against the usual setting
//   review_ways_against_brute_force          the three ways of every run against a search that shares no code
//                                            with WayFinder, and against the travel rules
//   review_cost_on_the_drawing_thread        how long the drawing thread is held
//   review_patrol_map_gaps                   what LoadPatrols could not place on the real install
//   review_points_*                          the wording of a standing next to a threshold
//   review_edge_*                            inputs that must not crash
#include "testing.h"
#include "fixture_install.h"
#include "fixtures/smuggle/install.h"
#include "fulldata.h"

#include "fldata/doubles.h"
#include "fldata/ini_reader.h"
#include "fldata/repplan.h"
#include "fldata/risk.h"
#include "fldata/savegame.h"
#include "fldata/smuggle.h"
#include "fldata/snapshot.h"
#include "fldata/events.h"
#include "data/memory.h"
#include "ui/black_market_model.h"
#include "ui/reputation_view.h"

#include <algorithm>
#include <cfloat>
#include <chrono>
#include <cmath>
#include <cstdio>
#include <cstdlib>
#include <limits>
#include <string>
#include <unordered_map>
#include <vector>

namespace {

namespace sm = tv::ui::smuggling;
namespace rep = tv::ui::rep;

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

template <class F>
auto OnGamesThread(F work)
{
    const GamesThread here;
    return work();
}

// --- everything as text, every digit ---------------------------------------------------------------------

struct Text {
    std::string s;
    Text& N(double v)
    {
        char t[48];
        std::snprintf(t, sizeof(t), "%.17g|", v);
        s += t;
        return *this;
    }
    Text& I(long long v)
    {
        s += std::to_string(v) + "|";
        return *this;
    }
    Text& S(const std::string& v)
    {
        s += v + "|";
        return *this;
    }
    Text& Mark(const char* what)
    {
        s += std::string("\n[") + what + "]";
        return *this;
    }
};

void Put(Text& t, const fl::RepWay& way)
{
    t.Mark("way").I(static_cast<int>(way.kind)).I(static_cast<int>(way.state)).I(way.with).N(way.before).N(way.after).I(way.untilNeutral).I(way.untilFriendly);
    for (const fl::StandingChange& c : way.others)
        t.Mark("other").I(c.faction).N(c.before).N(c.after);
    for (const fl::RepPlace& p : way.places) {
        t.Mark("place").I(p.system).I(p.base).I(p.jumps).N(p.cost).I(p.person).I(p.staff).I(p.idsPerson).I(p.personFaction).S(p.room);
        for (const fl::Hurdle& h : p.first)
            t.Mark("hurdle").I(static_cast<int>(h.need)).I(h.faction).N(h.now).N(h.needed);
    }
    t.I(way.morePlaces).I(way.unknownPlaces);
}

std::string Flat(const fl::RepPlan& plan)
{
    Text t;
    t.Mark("plan").I(plan.faction).N(plan.standing).I(static_cast<int>(plan.attitude));
    Put(t, plan.bribe);
    Put(t, plan.jobs);
    for (const fl::RepWay& way : plan.fights)
        Put(t, way);
    t.I(plan.moreFights);
    for (const fl::RepWay& way : plan.detours)
        Put(t, way);
    t.I(plan.moreDetours);
    return t.s;
}

void Put(Text& t, const rep::Way& way)
{
    t.Mark("words").I(static_cast<int>(way.kind)).I(way.with).I(static_cast<int>(way.state)).S(way.title).S(way.gain).S(way.text).S(way.caution).S(way.more);
    for (const rep::Place& p : way.places) {
        t.Mark("at").S(p.name).S(p.where).S(p.distance).S(p.who).N(p.cost);
        for (const rep::Hurdle& h : p.first)
            t.S(h.text).I(h.faction);
    }
    for (const rep::Effect& e : way.effects)
        t.Mark("effect").S(e.name).S(e.change).S(e.after).I(static_cast<int>(e.attitude));
    for (const std::string& note : way.notes)
        t.S(note);
}

std::string Flat(const rep::Page& page)
{
    Text t;
    t.Mark("page").I(page.faction).S(page.name).N(page.standing).I(static_cast<int>(page.attitude)).S(page.verdict);
    Put(t, page.bribe);
    Put(t, page.jobs);
    for (const rep::Way& way : page.fights)
        Put(t, way);
    for (const rep::Way& way : page.detours)
        Put(t, way);
    t.I(page.moreFights).I(page.moreDetours);
    return t.s;
}

std::string Flat(const std::vector<fl::Stake>& stakes)
{
    Text t;
    for (const fl::Stake& stake : stakes) {
        t.Mark("stake").I(stake.faction).N(stake.standing).I(stake.nearHostile).I(stake.shipsToHostile);
        for (const int base : stake.bases) t.I(base);
        t.S("m");
        for (const int base : stake.markets) t.I(base);
        t.S("g");
        for (const int good : stake.goods) t.I(good);
    }
    return t.s;
}

void Put(Text& t, const fl::Watch& watch) { t.N(watch.law).N(watch.robbers).N(watch.passed); }

void Put(Text& t, const fl::Way& way)
{
    t.Mark("way").I(way.jumps);
    Put(t, way.watch);
    for (const fl::WayLeg& leg : way.legs) {
        t.Mark("leg").I(leg.system).I(leg.arriveBy).I(leg.leaveBy).I(leg.straight).I(leg.danger).N(leg.openMetres).N(leg.laneMetres);
        Put(t, leg.watch);
        for (const fl::WayLeg::Seen& seen : leg.seen)
            t.Mark("seen").I(seen.who.faction).I(seen.who.lawful).I(seen.who.keenness).N(seen.who.patrols).I(seen.who.whereItBegins).I(seen.who.atLaneEnds).I(seen.who.inTheOpen)
                .N(seen.standing).I(static_cast<int>(seen.meeting)).I(seen.announces);
    }
    for (const fl::ToSquare& one : way.toSquare) {
        t.Mark("square").I(one.faction).I(one.lawful).N(one.standing).I(one.ownsBuyBase).I(one.ownsSellBase).I(one.hostile).I(one.wontSell).I(one.robs).I(one.stillScans).N(one.needed);
        for (const int system : one.systems) t.I(system);
    }
}

void Put(Text& t, const fl::CargoOffer& offer) { t.I(offer.good).N(offer.buyPrice).N(offer.sellPrice).N(offer.marginPerSpace); }

void Put(Text& t, const fl::RunOffer& run)
{
    t.Mark("run").I(run.run.good).I(run.run.buyBase).I(run.run.sellBase);
    for (const fl::Way& way : run.run.ways)
        Put(t, way);
    Put(t, run.offer);
    t.I(run.units).N(run.cost).N(run.profit).N(run.expected).N(run.expectedPerJump).I(run.approach);
    Put(t, run.back);
    t.I(run.backUnits).N(run.backProfit);
}

void Put(Text& t, const fl::Dealer& d)
{
    t.Mark("dealer").I(d.base).N(d.price).I(d.sells).I(d.owner).I(d.unlawful).N(d.standing).I(d.canDock).I(d.refusal.level).I(d.refusal.standing);
}

// The lists of the Black Market page, and every sentence it makes of them.
std::string Flat(const sm::Asker& asker, const sm::Offers& offers)
{
    Text t;
    for (const fl::Contraband& c : offers.goods) {
        t.Mark("good").I(c.good).I(c.buyBase).I(c.sellBase).I(c.jumps);
        for (const int f : c.outlawedBy) t.I(f);
        t.S("r");
        for (const int f : c.robbedBy) t.I(f);
        for (const fl::Dealer& d : c.sellers) Put(t, d);
        t.S("b");
        for (const fl::Dealer& d : c.buyers) Put(t, d);
        Put(t, c.offer);
        Put(t, c.lawful);
    }
    for (const std::vector<fl::RunOffer>* list : {&offers.open, &offers.closed}) {
        t.Mark("list");
        for (const fl::RunOffer& run : *list) {
            Put(t, run);
            for (const sm::Phrase& phrase : sm::RunWords(asker, run)) t.S(phrase.text);
            t.S(sm::StartWords(asker, run).text).S(sm::BackWords(asker, run).text);
            for (const fl::WayChoice kind : {fl::WayChoice::Shortest, fl::WayChoice::Quietest, fl::WayChoice::Balanced}) {
                const fl::Way& way = run.run.By(kind);
                t.S(sm::AboutPatrols(way.watch.Patrols())).S(sm::LevelName(way.watch.Level()));
                for (size_t leg = 0; leg < way.legs.size(); ++leg)
                    for (const sm::Phrase& phrase : sm::LegWords(asker, run.run, kind, leg)) t.S(phrase.text);
                for (const fl::ToSquare& one : way.toSquare)
                    for (const sm::Phrase& phrase : sm::SquareWords(asker, run, one)) t.S(phrase.text);
            }
        }
    }
    t.S(sm::WhyNoRuns(asker, offers).text);
    return t.s;
}

// Where two texts part, with a little before and after.
std::string Parting(const std::string& a, const std::string& b)
{
    size_t i = 0;
    while (i < a.size() && i < b.size() && a[i] == b[i])
        ++i;
    const size_t from = i > 110 ? i - 110 : 0;
    return "usual: ..." + a.substr(from, 220) + "\n      there: ..." + b.substr(from, 220);
}

struct Flyer {
    std::string file;
    fl::Situation pilot;
    fl::Known known;
};

// Every save in the folder that can be read, by name.
std::vector<Flyer> Flyers(const fl::Index& index)
{
    std::vector<Flyer> flyers;
    std::filesystem::path folder;
    if (!fulldata::Saves(&folder))
        return flyers;
    std::error_code ec;
    for (const std::filesystem::directory_entry& entry : std::filesystem::directory_iterator(folder, ec)) {
        if (!entry.is_regular_file(ec) || fl::ToLower(entry.path().extension().string()) != ".fl" || fl::ToLower(entry.path().filename().string()) == "restart.fl")
            continue;
        fl::Pilot raw;
        fl::Visited visited;
        std::string error;
        if (!fl::LoadPilot(entry.path(), &raw, &error) || !fl::LoadVisited(entry.path(), &visited, &error))
            continue;
        Flyer flyer;
        flyer.file = entry.path().filename().string();
        flyer.pilot = fl::MakeSituation(index, raw);
        flyer.known = fl::MakeKnown(index.universe, visited);
        flyers.push_back(std::move(flyer));
    }
    std::sort(flyers.begin(), flyers.end(), [](const Flyer& a, const Flyer& b) { return a.file < b.file; });
    return flyers;
}

const fl::RepRules& Rules(const fl::Index& index)
{
    static fl::RepRules rules;
    static bool loaded = false;
    if (!loaded) {
        fl::LoadRepRules(index.files.dataDir, index.factions, index.universe, &rules);
        loaded = true;
    }
    return rules;
}

const fl::PatrolMap& Patrols(const fl::Index& index)
{
    static fl::PatrolMap map;
    static bool loaded = false;
    if (!loaded) {
        fl::LoadPatrols(index, &map);
        loaded = true;
    }
    return map;
}

double Milliseconds(std::chrono::steady_clock::time_point started)
{
    return std::chrono::duration<double, std::milli>(std::chrono::steady_clock::now() - started).count();
}

}  // namespace

// --- 1. the precision fix, over everything the two pages work out -------------------------------------------

namespace {

// A product worked out in the old unit, as the compiler does it where it finds a double there already
// (one a function has just handed back). Written out, so that it does not hang on the compiler's mood.
__declspec(noinline) double InTheOldUnit(double a, double b)
{
    double product = 0.0;
    __asm {
        fld qword ptr [a]
        fmul qword ptr [b]
        fstp qword ptr [product]
    }
    return product;
}
__declspec(noinline) double HandedBack(double a, double b) { return a / b; }
__declspec(noinline) double CuredProduct(double a, double b, double c) { return fl::Times(HandedBack(a, b), c); }

}  // namespace

// Without this the comparisons below prove nothing: the setting must bite in this very program.
TEST(review_the_games_thread_setting_bites)
{
    volatile double a = 1.0, b = 3.0, c = 2.7;
    int raw = 0, cured = 0;
    for (int i = 1; i <= 1000; ++i) {
        const double x = a + i, y = b + 2.0 * i, z = c;
        const double usualRaw = InTheOldUnit(HandedBack(x, y), z), usualCured = CuredProduct(x, y, z);
        const double thereRaw = OnGamesThread([&]() { return InTheOldUnit(HandedBack(x, y), z); });
        const double thereCured = OnGamesThread([&]() { return CuredProduct(x, y, z); });
        raw += usualRaw != thereRaw;
        cured += usualCured != thereCured;
    }
    std::printf("    of 1000 products, %d differ on the game's thread when multiplied in the old unit, %d through fl::Times\n", raw, cured);
    CHECK(raw > 900);  // if this fails, the setting does not reach this thread and the comparisons below show nothing
    CHECK_EQ(cured, 0);
}

TEST(review_whole_pages_on_the_games_thread)
{
    const fl::Index* const index = fulldata::Install();
    if (index == nullptr)
        return;
    const std::vector<Flyer> flyers = Flyers(*index);
    if (flyers.empty())
        return;
    const fl::RepRules& rules = Rules(*index);
    const fl::PatrolMap& patrols = Patrols(*index);
    const std::vector<std::string> names = rep::NamesApart(*index);
    const int factions = static_cast<int>(index->factions.factions.size());

    int plans = 0, plansDiffer = 0, pages = 0, pagesDiffer = 0, stakes = 0, stakesDiffer = 0, lists = 0, listsDiffer = 0, said = 0;
    const auto differ = [&said](const char* what, const std::string& who, const std::string& usual, const std::string& there) {
        if (usual == there)
            return 0;
        if (said++ < 6)
            std::printf("    DIFFERS %s, %s:\n      %s\n", what, who.c_str(), Parting(usual, there).c_str());
        return 1;
    };
    for (const Flyer& flyer : flyers) {
        for (const fl::Known* known : {&flyer.known, static_cast<const fl::Known*>(nullptr)}) {
            const std::string who = flyer.file + (known != nullptr ? " (visited)" : " (all)");
            for (int faction = 0; faction < factions; ++faction) {
                fl::RepQuery query;
                query.faction = faction;
                query.pilot = &flyer.pilot;
                query.known = known;
                const auto plan = [&]() { return Flat(fl::PlanStanding(*index, rules, query)); };
                ++plans;
                plansDiffer += differ("plan", who + " " + names[static_cast<size_t>(faction)], plan(), OnGamesThread(plan));
                const auto page = [&]() { return Flat(rep::MakePage(*index, rules, names, flyer.pilot, known, faction)); };
                ++pages;
                pagesDiffer += differ("page", who + " " + names[static_cast<size_t>(faction)], page(), OnGamesThread(page));
            }
            const auto stake = [&]() {
                Text t;
                t.S(Flat(fl::FactionsAtStake(*index, rules, flyer.pilot, known)));
                for (const fl::Stake& one : fl::FactionsAtStake(*index, rules, flyer.pilot, known))
                    t.S(rep::StakeText(*index, names, one, flyer.pilot));
                return t.s;
            };
            ++stakes;
            stakesDiffer += differ("stakes", who, stake(), OnGamesThread(stake));
            const auto list = [&]() {
                const sm::Asker asker = sm::MakeAsker(*index, &patrols, known, &flyer.pilot);
                return Flat(asker, sm::FindOffers(asker));
            };
            ++lists;
            listsDiffer += differ("black market", who, list(), OnGamesThread(list));
        }
    }
    // The list of the Reputation page and its chart, from the history of the same saves.
    int charts = 0, chartsDiffer = 0;
    {
        std::filesystem::path folder;
        fulldata::Saves(&folder);
        std::vector<std::string> problems;
        const std::vector<fl::Snapshot> snapshots = fl::ReadSnapshots(folder, &problems);
        const tv::data::History history = tv::data::MakeHistory(fl::Catalog(*index), snapshots);
        const Flyer& flyer = flyers.back();
        for (int faction = 0; faction < factions; ++faction) {
            const auto chart = [&]() {
                Text t;
                for (const fl::DrawBox& area : {fl::DrawBox{0.0f, 0.0f, 640.0f, 180.0f}, fl::DrawBox{13.0f, 7.0f, 1777.0f, 911.0f}}) {
                    const rep::Chart made = rep::MakeChart(history, faction, area, 6);
                    t.N(made.seconds).N(made.secondsStep).N(made.friendly).N(made.zero).N(made.hostile);
                    for (const fl::DrawPoint& point : made.points)
                        t.N(point.x).N(point.y);
                    t.N(rep::RoomForName(made, area, 80.0f, made.friendly, made.zero, 6.0f));
                }
                const rep::Since since = rep::SinceTheSaveBefore(&history, faction);
                t.I(since.known).N(since.change).I(since.before);
                for (const rep::SortBy by : {rep::SortBy::Name, rep::SortBy::Standing, rep::SortBy::Change})
                    for (const rep::Row& row : rep::MakeRows(*index, names, flyer.pilot, &history, faction, "", by, by != rep::SortBy::Name))
                        t.I(row.faction).S(row.name).N(row.standing).I(static_cast<int>(row.attitude)).I(row.listed).N(row.since.change).S(rep::Points(row.standing)).S(
                            rep::SignedShort(row.since.change));
                return t.s;
            };
            ++charts;
            chartsDiffer += differ("chart and list", names[static_cast<size_t>(faction)], chart(), OnGamesThread(chart));
        }
        std::printf("    the history behind the chart: %u saves, %u on the line being played\n", static_cast<unsigned>(history.moments.size()), static_cast<unsigned>(history.line.size()));
    }
    CHECK_EQ(chartsDiffer, 0);
    std::printf("    %d of %d charts and lists differ\n", chartsDiffer, charts);

    // And with nobody flying: the whole map, any amount of money.
    const auto anybody = [&]() {
        const sm::Asker asker = sm::MakeAsker(*index, &patrols, nullptr, nullptr);
        return Flat(asker, sm::FindOffers(asker));
    };
    ++lists;
    listsDiffer += differ("black market", "nobody", anybody(), OnGamesThread(anybody));

    std::printf("    on the game's thread %d of %d plans, %d of %d Reputation pages, %d of %d lists at stake and %d of %d Black Market lists come out differently (%u saves)\n",
                plansDiffer, plans, pagesDiffer, pages, stakesDiffer, stakes, listsDiffer, lists, static_cast<unsigned>(flyers.size()));
    CHECK_EQ(plansDiffer, 0);
    CHECK_EQ(pagesDiffer, 0);
    CHECK_EQ(stakesDiffer, 0);
    CHECK_EQ(listsDiffer, 0);
}

// Whether a job is on offer at a point of the story hangs on a product of a double that std::pow hands back
// (reprules.cpp, OfferedAt), and the saves at hand reach only the first third of the story. So: every point
// of the story the game's file has, against every range of jobs any base or visitor has.
TEST(review_jobs_on_offer_at_every_story_point_on_the_games_thread)
{
    const fl::Index* const index = fulldata::Install();
    if (index == nullptr)
        return;
    const fl::RepRules& rules = Rules(*index);
    std::vector<fl::JobRange> ranges;
    for (const fl::RepBase& base : rules.bases) {
        for (const fl::RepBase::Offer& offer : base.board)
            ranges.push_back(offer.range);
        for (const fl::RepPerson& person : base.people)
            ranges.insert(ranges.end(), person.jobs.begin(), person.jobs.end());
    }
    int asked = 0, differ = 0, onTheEdge = 0;
    double nearest = 1.0;
    for (const fl::RepRules::Stage& stage : rules.stages)
        for (const fl::JobRange& range : ranges) {
            const auto offered = [&]() { return fl::OfferedAt(stage.difficulty, range); };
            const bool usual = offered(), there = OnGamesThread(offered);
            ++asked;
            differ += usual != there;
            // How near the two sides of the comparison are: within what single precision can tell apart?
            const double reached = std::min(stage.difficulty * 1.3689 * 1.3689 * 1.3689, 100.0);
            const double apart = range.least > 0.0 ? std::fabs(reached - range.least) / range.least : 1.0;
            nearest = std::min(nearest, apart);
            onTheEdge += apart < 2e-7;
        }
    std::printf("    %u points of the story against %u ranges of jobs: %d of %d answers differ on the game's thread; %d comparisons are within 2 parts in ten million of "
                "each other (the nearest by %.2g of the value)\n",
                static_cast<unsigned>(rules.stages.size()), static_cast<unsigned>(ranges.size()), differ, asked, onTheEdge, nearest);
    CHECK(asked > 1000);
    CHECK_EQ(differ, 0);
}

// The same on made-up pilots that sit on the marks: every faction at every hundredth, on the real rules.
TEST(review_plans_at_every_hundredth_on_the_games_thread)
{
    const fl::Index* const index = fulldata::Install();
    if (index == nullptr)
        return;
    const fl::RepRules& rules = Rules(*index);
    const std::vector<std::string> names = rep::NamesApart(*index);
    const int factions = static_cast<int>(index->factions.factions.size());
    fl::Situation pilot;
    pilot.closedJumps.assign(index->universe.jumps.size(), 0);
    pilot.system = index->universe.FindSystem("Li01");
    pilot.money = 1e9;
    int plans = 0, differ = 0, said = 0;
    for (int hundredths = -90; hundredths <= 90; hundredths += 1) {
        pilot.standing.clear();
        for (const fl::Faction& faction : index->factions.factions)
            pilot.standing[fl::ToLower(faction.nickname)] = hundredths / 100.0;
        for (int faction = 0; faction < factions; ++faction) {
            const auto page = [&]() {
                fl::RepQuery query;
                query.faction = faction;
                query.pilot = &pilot;
                return Flat(fl::PlanStanding(*index, rules, query)) + Flat(rep::MakePage(*index, rules, names, pilot, nullptr, faction));
            };
            const std::string usual = page(), there = OnGamesThread(page);
            ++plans;
            if (usual != there && said++ < 6)
                std::printf("    DIFFERS at %.2f, %s:\n      %s\n", hundredths / 100.0, names[static_cast<size_t>(faction)].c_str(), Parting(usual, there).c_str());
            differ += usual != there;
        }
    }
    std::printf("    with every faction at the same hundredth: %d of %d plans and pages differ on the game's thread\n", differ, plans);
    CHECK_EQ(differ, 0);
}

// --- 2. the ways, against a search of my own -----------------------------------------------------------------

namespace {

struct Searched {
    int ways = 0, none = 0;            // looked at; with no way at all
    int broken = 0;                    // legs that do not join up, or a jump the rules do not allow
    int notShortest = 0;               // "Shortest" has more jumps than the fewest there are
    int worse[3] = {0, 0, 0};          // by the kind's own measure, a cheaper way exists
    int better[3] = {0, 0, 0};         // cheaper than my search can find: my reading of the rule is off
    int same[4] = {0, 0, 0, 0};        // all three the same; S=B; B=Q; S=Q
    int twice[3] = {0, 0, 0};          // ways that enter a system they have been in already
    int turns[3] = {0, 0, 0};          // ways that turn at another place of a system
    std::vector<std::string> twiceSaid;
    double worst[3] = {0.0, 0.0, 0.0};
    std::string first;
};

int PlaceAt(const std::vector<int>& list, int i) { return i >= 0 && static_cast<size_t>(i) < list.size() ? list[static_cast<size_t>(i)] : -1; }

// The places of each system where a way may turn, by the words of smuggle.h: the jumps the pilot knows
// of, and the bases they know of whose owners would not shoot at them.
using Corners = std::vector<std::vector<int>>;
Corners CornersOf(const fl::Index& index, const fl::PatrolMap& map, const fl::TradeRules& rules)
{
    Corners corners(map.systems.size());
    const auto add = [&corners](int system, int place) {
        std::vector<int>& there = corners[static_cast<size_t>(system)];
        if (place >= 0 && std::find(there.begin(), there.end(), place) == there.end())
            there.push_back(place);
    };
    for (size_t j = 0; j < index.universe.jumps.size(); ++j)
        if (rules.known == nullptr || rules.known->Jump(static_cast<int>(j)))
            add(index.universe.jumps[j].from, map.leaveAt[j]);
    for (size_t b = 0; b < index.universe.bases.size(); ++b) {
        const int owner = index.baseOwner[b];
        const bool hostile = rules.pilot != nullptr && owner >= 0 && rules.pilot->Standing(index.factions.factions[static_cast<size_t>(owner)].nickname) <= -0.6;
        if (!hostile && index.universe.bases[b].system >= 0 && (rules.known == nullptr || rules.known->Base(static_cast<int>(b))))
            add(index.universe.bases[b].system, map.baseAt[b]);
    }
    return corners;
}

// What a flight inside a system costs in patrols, by the words of smuggle.h: by trade lane; for the quietest
// way across open space where that spares a tenth of a patrol or more and runs through nothing deadly, and by
// way of other places, a tenth of a patrol for each turn, where no part runs through anything deadly.
// The same flight is asked about thousands of times by the search below.
class Legs {
public:
    Legs(const fl::Exposure& exposure, const Corners& corners) : exposure_(exposure), corners_(corners) {}

    double Cost(int system, int from, int to, fl::WayChoice kind)
    {
        const auto added = cost_.emplace(Key(system, from, to, kind), 0.0);
        if (added.second)
            added.first->second = Find(system, from, to, kind);
        return added.first->second;
    }

private:
    struct Once {
        double patrols = 0.0;
        bool safe = false, there = false;
    };

    static long long Key(int system, int from, int to, fl::WayChoice kind)
    {
        return ((static_cast<long long>(kind) * 4096 + (system + 1)) * 4096 + (from + 1)) * 4096 + (to + 1);
    }

    const Once& InOneGo(int system, int from, int to, fl::WayChoice kind)
    {
        const auto added = once_.emplace(Key(system, from, to, kind), Once());
        Once& once = added.first->second;
        const std::vector<fl::SystemPatrols>& systems = exposure_.Map().systems;
        if (!added.second || system < 0 || static_cast<size_t>(system) >= systems.size())
            return once;
        const fl::Passage* const lane = systems[static_cast<size_t>(system)].Find(from, to, false);
        const fl::Passage* const straight = systems[static_cast<size_t>(system)].Find(from, to, true);
        if (lane == nullptr || straight == nullptr)
            return once;
        once.there = true;
        once.patrols = exposure_.Along(system, *lane).Patrols();
        once.safe = !lane->danger && lane->hullDamage < 1000.0;
        if (kind == fl::WayChoice::Quietest && lane->laneMetres > 0.0 && !straight->danger && straight->hullDamage < 1000.0) {
            const double across = exposure_.Along(system, *straight).Patrols();
            if (across + 0.1 <= once.patrols) {
                once.patrols = across;
                once.safe = true;
            }
        }
        return once;
    }

    double Find(int system, int from, int to, fl::WayChoice kind)
    {
        const Once direct = InOneGo(system, from, to, kind);
        if (!direct.there || kind != fl::WayChoice::Quietest || from == to)
            return direct.patrols;
        // Corner by corner until nothing gets cheaper.
        std::unordered_map<int, double> at;  // with the turn there paid for
        at[from] = 0.0;
        double least = direct.patrols;
        for (bool changed = true; changed;) {
            changed = false;
            for (const auto& [here, soFar] : std::unordered_map<int, double>(at)) {
                for (const int corner : corners_[static_cast<size_t>(system)]) {
                    if (corner == here || corner == from || corner == to)
                        continue;
                    const Once leg = InOneGo(system, here, corner, kind);
                    const auto known = at.find(corner);
                    const double cost = soFar + leg.patrols + 0.1;
                    if (leg.there && leg.safe && (known == at.end() || cost < known->second - 1e-12)) {
                        at[corner] = cost;
                        changed = true;
                    }
                }
            }
        }
        for (const auto& [here, soFar] : at) {
            const Once leg = InOneGo(system, here, to, kind);
            if (here != from && leg.there && leg.safe)
                least = std::min(least, soFar + leg.patrols);
        }
        return least;
    }

    const fl::Exposure& exposure_;
    const Corners& corners_;
    std::unordered_map<long long, double> cost_;
    std::unordered_map<long long, Once> once_;
};

// Whether the second jump goes straight back through what the first came out of.
bool StraightBack(const fl::Universe& universe, const fl::PatrolMap& map, int first, int second)
{
    return universe.jumps[static_cast<size_t>(second)].to == universe.jumps[static_cast<size_t>(first)].from &&
           PlaceAt(map.leaveAt, second) == PlaceAt(map.arriveAt, first) && PlaceAt(map.arriveAt, second) == PlaceAt(map.leaveAt, first);
}

bool MayTake(const fl::Universe& universe, const fl::TradeRules& rules, int jump)
{
    const fl::Jump& one = universe.jumps[static_cast<size_t>(jump)];
    if (rules.gatesOnly && one.kind != fl::JumpKind::Gate)
        return false;
    if (rules.avoidLocked) {
        const bool own = rules.closed != nullptr && rules.closed->size() == universe.jumps.size();
        if (own ? (*rules.closed)[static_cast<size_t>(jump)] != 0 : one.locked)
            return false;
    }
    return rules.known == nullptr || rules.known->Jump(jump);
}

void SearchAll(const fl::Index& index, const fl::PatrolMap& map, const fl::TradeRules& rules, Searched* out)
{
    const fl::Universe& universe = index.universe;
    const int jumps = static_cast<int>(universe.jumps.size());
    const double perJump[3] = {1000.0, 0.05, 1.0};  // Shortest, Quietest, Balanced: as smuggle.h words them
    const double inf = std::numeric_limits<double>::infinity();
    const fl::HopTable hops = fl::CountHops(universe, rules.Travel());
    const Corners corners = CornersOf(index, map, rules);

    for (const fl::Contraband& contraband : fl::FindContraband(index, rules)) {
        const fl::Exposure exposure(index, map, contraband.good, rules.pilot);
        const fl::WayFinder finder(index, exposure, rules);
        Legs legs(exposure, corners);
        for (const fl::Dealer& seller : contraband.sellers) {
            const int start = universe.bases[static_cast<size_t>(seller.base)].system;
            // Mine: costs from jump to jump until nothing gets cheaper (no queue, no "done").
            std::vector<double> cost[3];
            for (int k = 0; k < 3; ++k) {
                const fl::WayChoice kind = static_cast<fl::WayChoice>(k);
                cost[k].assign(static_cast<size_t>(jumps), inf);
                for (int j = 0; j < jumps; ++j)
                    if (universe.jumps[static_cast<size_t>(j)].from == start && MayTake(universe, rules, j))
                        cost[k][static_cast<size_t>(j)] = perJump[k] + legs.Cost(start, PlaceAt(map.baseAt, seller.base), PlaceAt(map.leaveAt, j), kind);
                for (bool changed = true; changed;) {
                    changed = false;
                    for (int a = 0; a < jumps; ++a) {
                        if (cost[k][static_cast<size_t>(a)] == inf)
                            continue;
                        const int system = universe.jumps[static_cast<size_t>(a)].to;
                        for (int b = 0; b < jumps; ++b) {
                            if (universe.jumps[static_cast<size_t>(b)].from != system || !MayTake(universe, rules, b) || StraightBack(universe, map, a, b))
                                continue;
                            const double via = cost[k][static_cast<size_t>(a)] + perJump[k] + legs.Cost(system, PlaceAt(map.arriveAt, a), PlaceAt(map.leaveAt, b), kind);
                            if (via < cost[k][static_cast<size_t>(b)] - 1e-12) {
                                cost[k][static_cast<size_t>(b)] = via;
                                changed = true;
                            }
                        }
                    }
                }
            }
            for (const fl::Dealer& buyer : contraband.buyers) {
                if (buyer.base == seller.base || buyer.price <= seller.price)
                    continue;
                const int end = universe.bases[static_cast<size_t>(buyer.base)].system;
                const fl::SmugglingRun run = finder.Plan(seller.base, buyer.base);
                ++out->ways;
                const std::string name = index.goodNames[static_cast<size_t>(contraband.good)] + ", " + index.baseNames[static_cast<size_t>(seller.base)] + " > " +
                                         index.baseNames[static_cast<size_t>(buyer.base)];
                const int fewest = hops.Count(start, end);
                if (!run.By(fl::WayChoice::Shortest).Found()) {
                    ++out->none;
                    // No way: then there must be none by the rules either (or a base that is nowhere in space).
                    if (fewest >= 0 && PlaceAt(map.baseAt, seller.base) >= 0 && PlaceAt(map.baseAt, buyer.base) >= 0) {
                        ++out->broken;
                        if (out->first.empty()) out->first = name + ": no way found, though the systems are " + std::to_string(fewest) + " jumps apart";
                    }
                    continue;
                }
                for (int k = 0; k < 3; ++k) {
                    const fl::WayChoice kind = static_cast<fl::WayChoice>(k);
                    const fl::Way& way = run.By(kind);
                    // It joins up, and takes only what may be taken.
                    bool whole = way.Found() && way.legs.front().system == start && way.legs.back().system == end && way.legs.front().arriveBy == -1 &&
                                 way.legs.back().leaveBy == -1 && way.jumps + 1 == static_cast<int>(way.legs.size());
                    std::vector<int> seen;
                    bool again = false;
                    for (size_t i = 0; whole && i < way.legs.size(); ++i) {
                        const fl::WayLeg& leg = way.legs[i];
                        again = again || std::find(seen.begin(), seen.end(), leg.system) != seen.end();
                        seen.push_back(leg.system);
                        if (i + 1 == way.legs.size())
                            break;
                        const fl::WayLeg& next = way.legs[i + 1];
                        whole = leg.leaveBy >= 0 && leg.leaveBy < jumps && next.arriveBy == leg.leaveBy && universe.jumps[static_cast<size_t>(leg.leaveBy)].from == leg.system &&
                                universe.jumps[static_cast<size_t>(leg.leaveBy)].to == next.system && MayTake(universe, rules, leg.leaveBy);
                    }
                    if (!whole) {
                        ++out->broken;
                        if (out->first.empty()) out->first = name + ": the " + sm::WayName(kind) + " way does not join up or takes a jump the rules shut";
                        continue;
                    }
                    if (again) {
                        ++out->twice[k];
                        if (out->twiceSaid.size() < 4 || (kind == fl::WayChoice::Balanced && out->twiceSaid.size() < 7)) {
                            std::string said = name + ", " + sm::WayName(kind) + " (" + std::to_string(way.jumps) + " jumps against " + std::to_string(fewest) + ", " +
                                               sm::AboutPatrols(way.watch.Patrols()) + " against " + sm::AboutPatrols(run.By(fl::WayChoice::Shortest).watch.Patrols()) + "):";
                            for (const fl::WayLeg& leg : way.legs)
                                said += " " + index.systemNames[static_cast<size_t>(leg.system)] + (leg.straight ? "*" : "") + (leg.leaveBy >= 0 ? " >" : "");
                            out->twiceSaid.push_back(said);
                        }
                    }
                    if (kind == fl::WayChoice::Shortest && way.jumps != fewest)
                        ++out->notShortest;
                    // By the kind's own measure, against the cheapest my search finds.
                    double least = inf;
                    if (start == end) {
                        least = legs.Cost(start, PlaceAt(map.baseAt, seller.base), PlaceAt(map.baseAt, buyer.base), kind);
                    } else {
                        for (int j = 0; j < jumps; ++j)
                            if (universe.jumps[static_cast<size_t>(j)].to == end && cost[k][static_cast<size_t>(j)] < inf)
                                least = std::min(least, cost[k][static_cast<size_t>(j)] + legs.Cost(end, PlaceAt(map.arriveAt, j), PlaceAt(map.baseAt, buyer.base), kind));
                    }
                    size_t turns = 0;
                    for (const fl::WayLeg& leg : way.legs)
                        turns += leg.flights.empty() ? 0 : leg.flights.size() - 1;
                    out->turns[k] += turns > 0;
                    const double theirs = perJump[k] * way.jumps + way.watch.Patrols() + 0.1 * static_cast<double>(turns);
                    const double off = theirs - least;
                    if (off > 0.02) {
                        ++out->worse[k];
                        if (off > out->worst[k]) out->worst[k] = off;
                        if (out->first.empty())
                            out->first = name + ": the " + sm::WayName(kind) + " way costs " + std::to_string(theirs) + " by its own measure, and there is one for " + std::to_string(least);
                    } else if (off < -0.02) {
                        ++out->better[k];
                        if (out->first.empty())
                            out->first = name + ": the " + sm::WayName(kind) + " way costs " + std::to_string(theirs) + ", less than my search's " + std::to_string(least);
                    }
                }
                const fl::Way &s = run.By(fl::WayChoice::Shortest), &q = run.By(fl::WayChoice::Quietest), &b = run.By(fl::WayChoice::Balanced);
                const bool sb = fl::SameWay(s, b), bq = fl::SameWay(b, q), sq = fl::SameWay(s, q);
                out->same[0] += sb && bq;
                out->same[1] += sb;
                out->same[2] += bq;
                out->same[3] += sq;
            }
        }
    }
}

void Report(const char* who, const Searched& found)
{
    std::printf("    %s: %d ways looked at, %d without any; %d broken; shortest not the fewest jumps %d; worse than my search S %d Q %d B %d (by up to %.3f, %.3f, %.3f); "
                "better than it S %d Q %d B %d; all three the same %d, S=B %d, B=Q %d, S=Q %d; ways that come back into a system S %d Q %d B %d; that turn inside one S %d Q %d B %d\n",
                who, found.ways, found.none, found.broken, found.notShortest, found.worse[0], found.worse[1], found.worse[2], found.worst[0], found.worst[1], found.worst[2],
                found.better[0], found.better[1], found.better[2], found.same[0], found.same[1], found.same[2], found.same[3], found.twice[0], found.twice[1], found.twice[2],
                found.turns[0], found.turns[1], found.turns[2]);
    if (!found.first.empty())
        std::printf("      the first: %s\n", found.first.c_str());
    for (const std::string& said : found.twiceSaid)
        std::printf("      back into a system (* = across open space): %s\n", said.c_str());
}

}  // namespace

TEST(review_ways_against_brute_force)
{
    const fl::Index* const index = fulldata::Install();
    if (index == nullptr)
        return;
    const fl::PatrolMap& map = Patrols(*index);

    Searched all;
    SearchAll(*index, map, fl::TradeRules(), &all);
    Report("the whole map, nobody flying", all);
    CHECK(all.ways > 100);
    CHECK_EQ(all.broken, 0);
    CHECK_EQ(all.notShortest, 0);
    for (int k = 0; k < 3; ++k) {
        CHECK_EQ(all.worse[k], 0);
        CHECK_EQ(all.better[k], 0);
    }

    int flown = 0, flownNone = 0, flownBack[3] = {0, 0, 0};
    for (const Flyer& flyer : Flyers(*index)) {
        fl::TradeRules rules;
        rules.known = &flyer.known;
        rules.pilot = &flyer.pilot;
        rules.avoidLocked = true;
        rules.closed = &flyer.pilot.closedJumps;
        Searched one;
        SearchAll(*index, map, rules, &one);
        if (one.broken + one.notShortest + one.worse[0] + one.worse[1] + one.worse[2] + one.better[0] + one.better[1] + one.better[2] != 0)
            Report(flyer.file.c_str(), one);
        CHECK_EQ(one.broken, 0);
        CHECK_EQ(one.notShortest, 0);
        for (int k = 0; k < 3; ++k) {
            CHECK_EQ(one.worse[k], 0);
            CHECK_EQ(one.better[k], 0);
        }
        // The same pilot with everything shown: the locks are theirs, the map is whole.
        rules.known = nullptr;
        Searched open;
        SearchAll(*index, map, rules, &open);
        if (open.broken + open.notShortest + open.worse[0] + open.worse[1] + open.worse[2] + open.better[0] + open.better[1] + open.better[2] != 0)
            Report((flyer.file + " (all)").c_str(), open);
        CHECK_EQ(open.broken, 0);
        CHECK_EQ(open.notShortest, 0);
        for (int k = 0; k < 3; ++k) {
            CHECK_EQ(open.worse[k], 0);
            CHECK_EQ(open.better[k], 0);
            flownBack[k] += one.twice[k] + open.twice[k];
        }
        flown += one.ways + open.ways;
        flownNone += one.none + open.none;
    }
    std::printf("    every real save, with what it has found and with the whole map under its own locks: %d ways looked at, %d of them with no way through; "
                "ways that come back into a system S %d Q %d B %d\n",
                flown, flownNone, flownBack[0], flownBack[1], flownBack[2]);
}

// What the page offers as "can be flown as things are" must be so by the game's own rules, worked out here
// from the index alone: the base sells it to this pilot, both bases take the pilot in, and there is a way.
TEST(review_open_runs_can_be_flown)
{
    const fl::Index* const index = fulldata::Install();
    std::filesystem::path folder;
    if (index == nullptr || !fulldata::Saves(&folder))
        return;
    const fl::PatrolMap& map = Patrols(*index);
    int runs = 0, wrong = 0, closedRuns = 0, closedWrong = 0, shutSince = 0, stillOpen = 0;
    std::string first;
    for (const Flyer& flyer : Flyers(*index)) {
        for (const fl::Known* known : {&flyer.known, static_cast<const fl::Known*>(nullptr)}) {
            const sm::Asker asker = sm::MakeAsker(*index, &map, known, &flyer.pilot);
            const sm::Offers offers = sm::FindOffers(asker);
            const auto shutTo = [&](int base) {  // whoever comes to it
                const int owner = index->baseOwner[static_cast<size_t>(base)];
                return (owner >= 0 && flyer.pilot.Standing(index->factions.factions[static_cast<size_t>(owner)].nickname) <= -0.6) ||
                       flyer.pilot.closedBases[static_cast<size_t>(base)] != 0;
            };
            // The base the pilot is docked at has let them in: they can buy there. To the end of a run they come as
            // anyone does, with a load they had to fetch first.
            const auto noStart = [&](const fl::RunOffer& run) { return shutTo(run.run.buyBase) && run.run.buyBase != flyer.pilot.base; };
            const auto noEnd = [&](const fl::RunOffer& run) { return shutTo(run.run.sellBase); };
            for (const fl::RunOffer& run : offers.open) {
                ++runs;
                const fl::MarketGood* const line = index->Offer(run.run.buyBase, run.run.good);
                const int owner = index->baseOwner[static_cast<size_t>(run.run.buyBase)];
                const double standing = owner >= 0 ? flyer.pilot.Standing(index->factions.factions[static_cast<size_t>(owner)].nickname) : 0.0;
                std::string why;
                if (line == nullptr || !line->sells) why = "not sold there";
                else if (flyer.pilot.rank < line->minLevel) why = "level too low";
                else if (owner >= 0 && standing < line->minRep) why = "standing too low to buy";
                else if (index->Offer(run.run.sellBase, run.run.good) == nullptr) why = "not bought there";
                else if (noStart(run) || noEnd(run)) why = "a base turns the pilot away";
                else if (known != nullptr && (!known->Base(run.run.buyBase) || !known->Base(run.run.sellBase))) why = "a base the pilot has not found";
                else if (run.units <= 0 || run.cost > flyer.pilot.money + 0.5) why = "cannot be paid for";
                else if (!run.run.By(fl::WayChoice::Balanced).Found()) why = "no way";
                else if (run.approach < 0) why = "no way to its start";
                for (const fl::Way& way : run.run.ways)
                    for (const fl::WayLeg& leg : way.legs) {
                        if (leg.leaveBy < 0 || !why.empty())
                            continue;
                        const size_t jump = static_cast<size_t>(leg.leaveBy);
                        if (known != nullptr && !known->Jump(leg.leaveBy)) why = "a jump the pilot has not found";
                        else if (jump < flyer.pilot.closedJumps.size() && flyer.pilot.closedJumps[jump] != 0) why = "a jump that is locked for this pilot";
                    }
                if (!why.empty()) {
                    ++wrong;
                    if (first.empty())
                        first = flyer.file + ": " + index->baseNames[static_cast<size_t>(run.run.buyBase)] + " > " + index->baseNames[static_cast<size_t>(run.run.sellBase)] + ": " + why;
                }
            }
            for (const fl::RunOffer& run : offers.closed) {
                ++closedRuns;
                closedWrong += !(noStart(run) || noEnd(run));
            }
            // In these saves the owners' regard shuts every base that is shut. So, for the end of the best run
            // there is: the story closes it; and its owners turn hostile while the pilot is in it, with the good
            // aboard. Either way it is no end for a run any more.
            if (offers.open.empty())
                continue;
            const fl::RunOffer best = offers.open.front();
            const int end = best.run.sellBase, owner = index->baseOwner[static_cast<size_t>(end)];
            for (const bool byStory : {true, false}) {
                fl::Situation pilot = flyer.pilot;
                if (byStory) {
                    pilot.closedBases[static_cast<size_t>(end)] = 1;
                } else if (owner >= 0) {
                    pilot.standing[fl::ToLower(index->factions.factions[static_cast<size_t>(owner)].nickname)] = -0.7;
                    pilot.base = end;
                    pilot.system = index->universe.bases[static_cast<size_t>(end)].system;
                    pilot.cargo = {{best.run.good, 1}};
                } else {
                    continue;
                }
                ++shutSince;
                for (const fl::RunOffer& run : sm::FindOffers(sm::MakeAsker(*index, &map, known, &pilot)).open)
                    stillOpen += run.run.sellBase == end;
            }
        }
    }
    std::printf("    the end of the best run shut %d times: %d runs to it still offered as open\n", shutSince, stillOpen);
    CHECK(shutSince > 0);
    CHECK_EQ(stillOpen, 0);
    std::printf("    %d runs offered as open, %d of them cannot be flown; %d listed as turned away, %d of them wrongly\n", runs, wrong, closedRuns, closedWrong);
    if (!first.empty())
        std::printf("      the first: %s\n", first.c_str());
    CHECK_EQ(wrong, 0);
    CHECK_EQ(closedWrong, 0);
}

// A way that leaves a system through a connection and comes straight back through the same one has made
// two jumps to be where it was. The finder takes them because inside a system it knows only the fastest
// flight by trade lane and the straight line, and the place at the far side serves it as a corner to turn at.
TEST(review_no_way_jumps_out_and_straight_back)
{
    const fl::Index* const index = fulldata::Install();
    if (index == nullptr)
        return;
    const fl::PatrolMap& map = Patrols(*index);
    const fl::Universe& universe = index->universe;
    const fl::TradeRules rules;
    int ways = 0, there[3] = {0, 0, 0};
    std::string first;
    for (const fl::Contraband& contraband : fl::FindContraband(*index, rules)) {
        const fl::Exposure exposure(*index, map, contraband.good, rules.pilot);
        const fl::WayFinder finder(*index, exposure, rules);
        for (const fl::Dealer& seller : contraband.sellers)
            for (const fl::Dealer& buyer : contraband.buyers) {
                if (buyer.base == seller.base || buyer.price <= seller.price)
                    continue;
                const fl::SmugglingRun run = finder.Plan(seller.base, buyer.base);
                ++ways;
                for (int k = 0; k < 3; ++k) {
                    const fl::Way& way = run.By(static_cast<fl::WayChoice>(k));
                    bool back = false;
                    for (size_t i = 0; i + 2 < way.legs.size() && !back; ++i) {
                        const int out = way.legs[i].leaveBy, in = way.legs[i + 1].leaveBy;
                        back = out >= 0 && in >= 0 && universe.jumps[static_cast<size_t>(in)].to == way.legs[i].system &&
                               PlaceAt(map.leaveAt, in) == PlaceAt(map.arriveAt, out) && PlaceAt(map.arriveAt, in) == PlaceAt(map.leaveAt, out);
                        if (back && first.empty())
                            first = index->goodNames[static_cast<size_t>(contraband.good)] + ", " + index->baseNames[static_cast<size_t>(seller.base)] + " > " +
                                    index->baseNames[static_cast<size_t>(buyer.base)] + ", " + sm::WayName(static_cast<fl::WayChoice>(k)) + ": from " +
                                    index->systemNames[static_cast<size_t>(way.legs[i].system)] + " into " + index->systemNames[static_cast<size_t>(way.legs[i + 1].system)] +
                                    " and straight back (" + std::to_string(way.jumps) + " jumps; the shortest way has " +
                                    std::to_string(run.By(fl::WayChoice::Shortest).jumps) + ")";
                    }
                    there[k] += back;
                }
            }
    }
    std::printf("    of %d runs on the whole map, the way jumps out of a system and straight back through the same connection in: Shortest %d, Quietest %d, Balanced %d\n", ways,
                there[0], there[1], there[2]);
    if (!first.empty())
        std::printf("      the first: %s\n", first.c_str());
    CHECK_EQ(there[0], 0);
    CHECK_EQ(there[1], 0);
    CHECK_EQ(there[2], 0);
}

// The story puts standings beyond the limit the pilot's own deeds are held to (14 of the 30 saves this was
// tried on have one: 0.91, 1 or -1). The first deed then brings the standing to the limit, and only the ones
// after it are worth the file's number. The page calls the first one's leap what "each" brings, and counts
// the deeds as if there were no leap.
TEST(review_standing_beyond_the_limit)
{
    const fl::Index* const index = fulldata::Install();
    if (index == nullptr)
        return;
    const fl::RepRules& rules = Rules(*index);
    const std::vector<std::string> names = rep::NamesApart(*index);
    const int navy = index->factions.Find("li_n_grp");
    if (navy < 0)
        return;
    fl::Situation pilot;
    pilot.closedJumps.assign(index->universe.jumps.size(), 0);
    pilot.system = index->universe.FindSystem("Li01");
    pilot.money = 1e6;
    pilot.standing["li_n_grp"] = -1.0;  // as in the save of story mission 4

    // 1. What one ship is worth, against what the count of ships says.
    fl::RepQuery query;
    query.faction = navy;
    query.pilot = &pilot;
    query.fights = 1000;
    const fl::RepPlan plan = fl::PlanStanding(*index, rules, query);
    int fights = 0, notTheFiles = 0;
    for (const fl::RepWay& way : plan.fights) {
        const double perShip = rules.effects[static_cast<size_t>(way.with)].shipDestroyed * rules.effects[static_cast<size_t>(way.with)].ShareOf(navy);
        ++fights;
        notTheFiles += std::fabs(way.Gain() - perShip) > 1e-9;
    }
    const rep::Page page = rep::MakePage(*index, rules, names, pilot, nullptr, navy);
    if (!page.fights.empty())
        std::printf("    Liberty Navy at -1: \"%s\", \"%s\", \"%s\"\n", page.fights[0].title.c_str(), page.fights[0].gain.c_str(), page.fights[0].text.c_str());
    std::printf("    Liberty Navy at -1: \"%s\", \"%s\", \"%s\"\n", page.jobs.title.c_str(), page.jobs.gain.c_str(), page.jobs.text.c_str());
    std::printf("    of %d fights for a pilot at -1, %d are said to bring something other than the file's number for each ship\n", fights, notTheFiles);
    CHECK(fights > 0);
    CHECK_EQ(notTheFiles, 0);

    // (That a faction above the limit is shown falling to it by a deed that pleases it is the game's own doing:
    // between two of the saves this was tried on, four Liberty Rogues destroyed took the Liberty Navy from 0.91
    // to 0.90 while the Liberty Police rose by 0.036.)
}

// Docked with people who have turned hostile (the story does that on Planet Manhattan; the save of mission 4
// this was tried on is such a one): the pilot can buy there and leave, and will not be let in again. A run
// that ends at that base is one the pilot cannot fly.
TEST(review_run_back_to_the_hostile_base_one_is_docked_at)
{
    const fl::Index* const index = fulldata::Install();
    if (index == nullptr)
        return;
    const fl::PatrolMap& map = Patrols(*index);
    const int manhattan = index->universe.FindBase("Li01_01_Base");
    if (manhattan < 0 || index->baseOwner[static_cast<size_t>(manhattan)] < 0)
        return;
    fl::Situation pilot;
    pilot.closedJumps.assign(index->universe.jumps.size(), 0);
    pilot.system = index->universe.bases[static_cast<size_t>(manhattan)].system;
    pilot.base = manhattan;
    pilot.money = 50000.0;
    pilot.hold = 30;
    pilot.rank = 20;
    pilot.standing[fl::ToLower(index->factions.factions[static_cast<size_t>(index->baseOwner[static_cast<size_t>(manhattan)])].nickname)] = -0.6;
    const sm::Asker asker = sm::MakeAsker(*index, &map, nullptr, &pilot);
    CHECK(sm::TakesIn(asker, manhattan));  // as the place to buy: the pilot is inside
    const sm::Offers offers = sm::FindOffers(asker);
    int open = 0, backToIt = 0;
    std::string first;
    for (const fl::RunOffer& run : offers.open) {
        ++open;
        if (run.run.sellBase == manhattan && run.run.buyBase != manhattan) {
            ++backToIt;
            if (first.empty()) {
                first = index->goodNames[static_cast<size_t>(run.run.good)] + ", " + index->baseNames[static_cast<size_t>(run.run.buyBase)] + " > " +
                        index->baseNames[static_cast<size_t>(run.run.sellBase)] + ":";
                for (const sm::Phrase& phrase : sm::RunWords(asker, run))
                    first += " " + phrase.text;
            }
        }
    }
    std::printf("    docked at Planet Manhattan with its owners at -0.60: %d runs listed as open, %d of them end at Planet Manhattan, which will not let the pilot in again\n", open,
                backToIt);
    if (!first.empty())
        std::printf("      the first: %s\n", first.c_str());
    CHECK_EQ(backToIt, 0);
    // Those are ten of many. All there are, then: the ones back to it are on the other list, every one.
    fl::RunQuery query;
    query.hold = pilot.hold;
    query.credits = pilot.money;
    query.fromSystem = pilot.system;
    query.limit = 100000;
    std::vector<fl::RunOffer> shut;
    const auto endingThere = [manhattan](const std::vector<fl::RunOffer>& runs) {
        return std::count_if(runs.begin(), runs.end(), [manhattan](const fl::RunOffer& run) { return run.run.sellBase == manhattan; });
    };
    const auto openToIt = endingThere(fl::BestRuns(*index, map, asker.rules, query, &shut)), shutToIt = endingThere(shut);
    std::printf("    of all runs there are, %d open ones end there and %d shut ones\n", static_cast<int>(openToIt), static_cast<int>(shutToIt));
    CHECK_EQ(static_cast<int>(openToIt), 0);
    CHECK(shutToIt > 0);

    // Picked by hand from the list of those who buy it: what the page then says of the run.
    int picked = 0, unwarned = 0;
    for (const fl::Contraband& good : offers.goods)
        for (const fl::Dealer& seller : good.sellers) {
            fl::RunOffer run;
            if (seller.base == manhattan || seller.refusal.Any() || !sm::TakesIn(asker, seller.base) || !sm::FindRun(asker, good.good, seller.base, manhattan, &run) ||
                run.offer.sellPrice <= run.offer.buyPrice)
                continue;
            ++picked;
            bool warned = false;
            std::string said;
            for (const sm::Phrase& phrase : sm::RunWords(asker, run)) {
                warned = warned || phrase.text.find("turns you away") != std::string::npos;
                said += " " + phrase.text;
            }
            unwarned += !warned;
            if (!warned && picked == unwarned && unwarned == 1)
                std::printf("      %s, %s > Planet Manhattan, picked by hand:%s\n", index->goodNames[static_cast<size_t>(good.good)].c_str(),
                            index->baseNames[static_cast<size_t>(seller.base)].c_str(), said.c_str());
        }
    std::printf("    of %d runs to Planet Manhattan from bases that take the pilot in, %d are worded without a word that Manhattan will not\n", picked, unwarned);
    CHECK_EQ(unwarned, 0);
}

// --- 3. cost -------------------------------------------------------------------------------------------------

TEST(review_cost_on_the_drawing_thread)
{
    const fl::Index* const index = fulldata::Install();
    if (index == nullptr)
        return;
    const fl::RepRules& rules = Rules(*index);
    const fl::PatrolMap& map = Patrols(*index);
    const std::vector<std::string> names = rep::NamesApart(*index);
    const std::vector<Flyer> flyers = Flyers(*index);

    const auto timed = [](const char* what, int times, const auto& work) {
        double least = 1e9, most = 0.0;
        for (int i = 0; i < times; ++i) {
            const auto started = std::chrono::steady_clock::now();
            work();
            const double ms = Milliseconds(started);
            least = std::min(least, ms);
            most = std::max(most, ms);
        }
        std::printf("    %-78s %7.2f to %7.2f ms\n", what, least, most);
        return most;
    };

    timed("Black Market list, nobody flying, whole map (FindOffers)", 5, [&]() {
        const sm::Asker asker = sm::MakeAsker(*index, &map, nullptr, nullptr);
        (void)sm::FindOffers(asker);
    });
    double worstList = 0.0, worstPage = 0.0;
    std::string worstListOf, worstPageOf;
    for (const Flyer& flyer : flyers) {
        for (const fl::Known* known : {&flyer.known, static_cast<const fl::Known*>(nullptr)}) {
            const auto started = std::chrono::steady_clock::now();
            const sm::Asker asker = sm::MakeAsker(*index, &map, known, &flyer.pilot);
            const sm::Offers offers = sm::FindOffers(asker);
            double ms = Milliseconds(started);
            if (ms > worstList) {
                worstList = ms;
                worstListOf = flyer.file + (known != nullptr ? " (visited)" : " (all)");
            }
            // What picking a run then costs: the page looks every party to square up in the planner.
            for (const std::vector<fl::RunOffer>* list : {&offers.open, &offers.closed})
                for (const fl::RunOffer& run : *list) {
                    const auto begun = std::chrono::steady_clock::now();
                    for (const fl::ToSquare& who : run.run.By(fl::WayChoice::Balanced).toSquare) {
                        if (who.Settled())
                            continue;
                        fl::RepQuery query;
                        query.faction = who.faction;
                        query.pilot = &flyer.pilot;
                        query.known = known;
                        (void)sm::BribeWords(*index, fl::PlanStanding(*index, rules, query));
                    }
                    ms = Milliseconds(begun);
                    if (ms > worstPage) {
                        worstPage = ms;
                        worstPageOf = flyer.file + (known != nullptr ? " (visited)" : " (all)");
                    }
                }
        }
    }
    std::printf("    %-78s %7.2f ms (%s)\n", "Black Market list, slowest of every real save, visited and all", worstList, worstListOf.c_str());
    std::printf("    %-78s %7.2f ms (%s)\n", "Whom to square for one run (a plan for each), slowest", worstPage, worstPageOf.c_str());
    // Far above what any of it takes on the PC this was written on: a tenth of a second is where a click
    // begins to feel slow, and the drawing stands still for as long.
    CHECK(worstList < 100.0 && worstPage < 100.0);
    if (!flyers.empty()) {
        const Flyer& flyer = flyers.back();
        const double pages = timed("Reputation page for one faction, slowest of all factions (MakePage)", 3, [&]() {
            for (int faction = 0; faction < static_cast<int>(names.size()); ++faction)
                (void)rep::MakePage(*index, rules, names, flyer.pilot, &flyer.known, faction);
        });
        CHECK(pages < 5.0 * static_cast<double>(names.size()));  // ten times what it takes: the PC may be busy
        std::printf("      (the line above is all %u factions together)\n", static_cast<unsigned>(names.size()));
        const double found = timed("One particular run made for itself (FindRun), as when a picked run left the list", 5, [&]() {
            const sm::Asker asker = sm::MakeAsker(*index, &map, nullptr, &flyer.pilot);
            const std::vector<fl::Contraband> goods = fl::FindContraband(*index, asker.rules);
            fl::RunOffer run;
            if (!goods.empty() && goods[0].buyBase >= 0)
                (void)sm::FindRun(asker, goods[0].good, goods[0].buyBase, goods[0].sellBase, &run);
        });
        CHECK(found < 100.0);
    }
    // What one more outlawed good costs: a mod that outlaws twenty pays this twenty times, twice over.
    const std::vector<fl::Contraband> goods = fl::FindContraband(*index, fl::TradeRules());
    if (!goods.empty()) {
        timed("One Exposure and one WayFinder (made once for each outlawed good, per BestRuns)", 5, [&]() {
            const fl::Exposure exposure(*index, map, goods[0].good, nullptr);
            const fl::WayFinder finder(*index, exposure, fl::TradeRules());
        });
    }
    std::printf("    %u outlawed goods in this install\n", static_cast<unsigned>(goods.size()));
}

// --- 4. what the patrol map could not place --------------------------------------------------------------------

TEST(review_patrol_map_gaps)
{
    const fl::Index* const index = fulldata::Install();
    if (index == nullptr)
        return;
    const fl::PatrolMap& map = Patrols(*index);
    int noLeave = 0, noArrive = 0, noDoor = 0, noDoorWithMarket = 0;
    std::string first;
    for (size_t i = 0; i < index->universe.jumps.size(); ++i) {
        noLeave += map.leaveAt[i] < 0;
        noArrive += map.arriveAt[i] < 0;
        if (map.arriveAt[i] < 0 && first.empty())
            first = index->universe.jumps[i].nickname;
    }
    for (size_t b = 0; b < index->universe.bases.size(); ++b) {
        if (map.baseAt[b] >= 0)
            continue;
        ++noDoor;
        const fl::Base& base = index->universe.bases[b];
        if (!base.owner.empty() || base.idsInfo != 0) {  // contraband.cpp's own test for "a base to trade at"
            ++noDoorWithMarket;
            std::printf("      a base to trade at with no place in space: %s\n", base.nickname.c_str());
        }
    }
    std::printf("    %u jumps: %d leave from nowhere, %d come out nowhere (%s); %u bases: %d have no place, %d of them count as bases to trade at; %u warnings\n",
                static_cast<unsigned>(index->universe.jumps.size()), noLeave, noArrive, first.c_str(), static_cast<unsigned>(index->universe.bases.size()), noDoor, noDoorWithMarket,
                static_cast<unsigned>(map.warnings.size()));
    for (size_t i = 0; i < map.warnings.size() && i < 5; ++i)
        std::printf("      warning: %s\n", map.warnings[i].c_str());
    CHECK_EQ(noLeave, 0);
    CHECK_EQ(noArrive, 0);
    CHECK_EQ(noDoorWithMarket, 0);
}

// --- 5. a standing next to a threshold ---------------------------------------------------------------------------

// The page writes a standing and its word side by side. Read back, the number must not say the opposite.
TEST(review_points_never_contradict_the_word)
{
    int wrong = 0;
    std::string first;
    for (int i = -100000; i <= 100000; ++i) {
        const double standing = i / 100000.0;
        const std::string text = rep::Points(standing);
        if (fl::AttitudeAt(std::atof(text.c_str())) != fl::AttitudeAt(standing)) {
            ++wrong;
            if (first.empty()) {
                char said[96];
                std::snprintf(said, sizeof(said), "%.5f is written '%s'", standing, text.c_str());
                first = said;
            }
        }
    }
    std::printf("    of 200,001 standings, %d are written as a number that reads as the other side of a threshold; the first: %s\n", wrong, first.c_str());
    CHECK_EQ(wrong, 0);
}

// --- 6. inputs that must not crash ---------------------------------------------------------------------------------

namespace {

const fl::Index& Mini()
{
    static fl::Index index;
    static bool loaded = false;
    if (!loaded) {
        std::string error;
        loaded = fl::BuildIndex(MiniExe(), &index, &error);
        CHECK(loaded);
    }
    return index;
}

}  // namespace

TEST(review_edge_plans_from_nothing)
{
    const fl::Index& index = Mini();
    const std::vector<std::string> names = rep::NamesApart(index);
    fl::RepRules rules;
    fl::LoadRepRules(std::filesystem::path(TV_FIXTURE_DIR) / "rep", index.factions, index.universe, &rules);
    const fl::RepRules none;  // not even as many effects as there are factions
    fl::RepRules standIn;
    standIn.effects.resize(index.factions.factions.size());

    std::vector<fl::Situation> pilots(4);
    // 0: a save that says nothing. 1: in a system and at a base the index does not have.
    pilots[1].system = -1;
    pilots[1].base = -1;
    // 2: everything out of range the other way round would be a bug of MakeSituation's; a hold full of what is not there.
    pilots[2].cargo = {{-1, 5}, {static_cast<int>(index.goods.goods.size()) + 7, 5}};
    pilots[2].closedJumps.assign(3, 1);  // a list of the wrong length
    // 3: every faction far beyond the limit, and no money.
    for (const fl::Faction& faction : index.factions.factions)
        pilots[3].standing[fl::ToLower(faction.nickname)] = -5.0;
    pilots[3].system = 0;
    pilots[3].base = 0;

    const fl::Known nothing;  // knows no base, no system, no jump
    int made = 0;
    for (const fl::Situation& pilot : pilots)
        for (const fl::RepRules* which : {static_cast<const fl::RepRules*>(&rules), &none, static_cast<const fl::RepRules*>(&standIn)})
            for (const fl::Known* known : {static_cast<const fl::Known*>(nullptr), &nothing})
                for (int faction = -2; faction <= static_cast<int>(index.factions.factions.size()) + 1; ++faction) {
                    fl::RepQuery query;
                    query.faction = faction;
                    query.pilot = &pilot;
                    query.known = known;
                    for (const size_t limit : {size_t{0}, size_t{3}}) {
                        query.places = query.fights = query.detours = limit;
                        const fl::RepPlan plan = fl::PlanStanding(index, *which, query);
                        made += plan.faction >= 0;
                    }
                    const rep::Page page = rep::MakePage(index, *which, names, pilot, known, faction);
                    made += page.faction >= 0;
                    (void)fl::FactionsAtStake(index, *which, pilot, known);
                }
    CHECK(made > 0);
}

// An install of which nothing could be read: no system, no base, no faction, no good.
TEST(review_edge_empty_universe)
{
    const fl::Index empty;
    fl::RepRules rules;
    fl::LoadRepRules(std::filesystem::path(TV_FIXTURE_DIR) / "no-such-folder", empty.factions, empty.universe, &rules);
    CHECK(!rules.warnings.empty());
    fl::PatrolMap map;
    fl::LoadPatrols(empty, &map);
    const std::vector<std::string> names = rep::NamesApart(empty);
    fl::Situation pilot;
    pilot.system = 3;
    pilot.base = 7;
    pilot.money = 1000.0;
    pilot.hold = 20;
    pilot.cargo = {{0, 5}};
    pilot.standing["li_n_grp"] = -0.7;
    const fl::Known nothing;
    for (const fl::Known* known : {static_cast<const fl::Known*>(nullptr), &nothing}) {
        for (int faction = -1; faction <= 1; ++faction) {
            fl::RepQuery query;
            query.faction = faction;
            query.pilot = &pilot;
            query.known = known;
            CHECK_EQ(fl::PlanStanding(empty, rules, query).faction, -1);
            (void)rep::MakePage(empty, rules, names, pilot, known, faction);
        }
        CHECK(fl::FactionsAtStake(empty, rules, pilot, known).empty());
        for (const fl::Situation* who : {static_cast<const fl::Situation*>(nullptr), static_cast<const fl::Situation*>(&pilot)}) {
            const sm::Asker asker = sm::MakeAsker(empty, &map, known, who);
            const sm::Offers offers = sm::FindOffers(asker);
            CHECK(offers.open.empty() && offers.closed.empty() && offers.goods.empty());
            (void)sm::WhyNoRuns(asker, offers);
            fl::RunOffer run;
            CHECK(!sm::FindRun(asker, 0, 0, 1, &run));
        }
    }
    (void)fl::PatrolsThatScan(map);
    (void)fl::PatrolsKnown(map);
}

// The real index, and the files the two pages read gone from under it (a mod that leaves them out).
TEST(review_edge_files_gone)
{
    const fl::Index& mini = Mini();
    fl::Index moved = mini;
    moved.files.dataDir = std::filesystem::path(TV_FIXTURE_DIR) / "no-such-folder";
    fl::RepRules rules;
    fl::LoadRepRules(moved.files.dataDir, moved.factions, moved.universe, &rules);
    fl::PatrolMap map;
    fl::LoadPatrols(moved, &map);
    std::printf("    with the data folder gone: %u warnings about standing, %u about patrols; patrols known: %s\n", static_cast<unsigned>(rules.warnings.size()),
                static_cast<unsigned>(map.warnings.size()), fl::PatrolsKnown(map) ? "yes" : "no");
    CHECK(!rep::Usable(rules));
    const std::vector<std::string> names = rep::NamesApart(moved);
    fl::Situation pilot;
    pilot.system = 0;
    pilot.base = 0;
    pilot.money = 1e6;
    pilot.hold = 50;
    pilot.closedJumps.assign(moved.universe.jumps.size(), 0);
    for (int faction = 0; faction < static_cast<int>(names.size()); ++faction)
        (void)rep::MakePage(moved, rules, names, pilot, nullptr, faction);
    const sm::Asker asker = sm::MakeAsker(moved, &map, nullptr, &pilot);
    const sm::Offers offers = sm::FindOffers(asker);
    std::printf("    the Black Market then says: %s\n", sm::WhyNoRuns(asker, offers).text.c_str());
    CHECK(offers.open.empty());
}

// A system whose file cannot be read (a mod's broken file): nothing is known about who patrols there. The
// page must not say that nobody does.
TEST(review_unread_system_is_not_called_quiet)
{
    using namespace smuggle_install;
    const fl::Index& made = Made();
    fl::PatrolMap whole;
    fl::LoadPatrols(made, &whole);
    const sm::Asker asker = sm::MakeAsker(made, &whole, nullptr, nullptr);
    // The run of the made-up install that meets most patrols on the way everyone would take.
    fl::RunQuery query;
    query.hold = 40;
    query.limit = 1000;
    fl::RunOffer worst;
    for (const fl::RunOffer& run : fl::BestRuns(made, whole, asker.rules, query))
        if (run.run.By(fl::WayChoice::Shortest).watch.Patrols() > worst.run.By(fl::WayChoice::Shortest).watch.Patrols())
            worst = run;
    const fl::Way& before = worst.run.By(fl::WayChoice::Shortest);
    CHECK(before.Found() && before.watch.Patrols() > 0.5);
    if (!before.Found())
        return;
    // Its most watched system, gone.
    size_t busiest = 0;
    for (size_t i = 0; i < before.legs.size(); ++i)
        if (before.legs[i].watch.Patrols() > before.legs[busiest].watch.Patrols())
            busiest = i;
    const int system = before.legs[busiest].system;
    fl::Index broken = made;
    broken.universe.systems[static_cast<size_t>(system)].file = std::filesystem::path(TV_FIXTURE_DIR) / "no-such-folder" / "gone.ini";
    fl::PatrolMap holed;
    fl::LoadPatrols(broken, &holed);
    CHECK(!holed.warnings.empty());
    CHECK(fl::PatrolsKnown(holed));  // the rest was read, so the page goes on judging ways
    const sm::Asker after = sm::MakeAsker(broken, &holed, nullptr, nullptr);
    fl::RunOffer run;
    CHECK(sm::FindRun(after, worst.run.good, worst.run.buyBase, worst.run.sellBase, &run));
    const fl::Way& way = run.run.By(fl::WayChoice::Shortest);
    std::string said;
    for (size_t i = 0; i < way.legs.size(); ++i)
        if (way.legs[i].system == system)
            for (const sm::Phrase& phrase : sm::LegWords(after, run.run, fl::WayChoice::Shortest, i))
                said += phrase.text + " ";
    std::printf("    %s > %s, shortest way: %s (%s) with every file read; with %s's file gone: %s (%s), and of that system the page says: %s\n",
                made.baseNames[static_cast<size_t>(worst.run.buyBase)].c_str(), made.baseNames[static_cast<size_t>(worst.run.sellBase)].c_str(),
                sm::AboutPatrols(before.watch.Patrols()).c_str(), sm::LevelName(before.watch.Level()), made.systemNames[static_cast<size_t>(system)].c_str(),
                sm::AboutPatrols(way.watch.Patrols()).c_str(), sm::LevelName(way.watch.Level()), said.c_str());
    std::printf("    the first warning: %s\n", holed.warnings.front().c_str());
    CHECK(said.find("No patrol that looks for it comes near") == std::string::npos);
    CHECK(way.watch.Patrols() >= before.watch.Patrols() - 1e-9 || way.watch.Level() != fl::WatchLevel::Quiet);
}

TEST(review_edge_runs_from_nothing)
{
    const fl::Index& index = Mini();
    fl::PatrolMap read;
    fl::LoadPatrols(index, &read);
    const fl::PatrolMap empty;  // nothing in it at all
    fl::PatrolMap standIn;       // as page_data.cpp's NoPatrols makes it
    standIn.systems.resize(index.universe.systems.size());
    standIn.leaveAt.assign(index.universe.jumps.size(), -1);
    standIn.arriveAt.assign(index.universe.jumps.size(), -1);
    standIn.baseAt.assign(index.universe.bases.size(), -1);
    standIn.habits.resize(index.factions.factions.size());

    std::vector<fl::Situation> pilots(3);
    pilots[1].system = 0;
    pilots[1].base = 0;
    pilots[1].hold = 50;
    pilots[1].money = 1e7;
    pilots[1].closedJumps.assign(index.universe.jumps.size(), 1);  // every way shut
    pilots[2] = pilots[1];
    pilots[2].closedJumps.assign(2, 0);
    for (const fl::Faction& faction : index.factions.factions)
        pilots[2].standing[fl::ToLower(faction.nickname)] = -0.9;

    const fl::Known nothing;
    int asked = 0;
    for (const fl::PatrolMap* map : {static_cast<const fl::PatrolMap*>(&read), &empty, static_cast<const fl::PatrolMap*>(&standIn), static_cast<const fl::PatrolMap*>(nullptr)})
        for (const fl::Situation* pilot : {static_cast<const fl::Situation*>(nullptr), static_cast<const fl::Situation*>(&pilots[0]), static_cast<const fl::Situation*>(&pilots[1]), static_cast<const fl::Situation*>(&pilots[2])})
            for (const fl::Known* known : {static_cast<const fl::Known*>(nullptr), &nothing}) {
                const sm::Asker asker = sm::MakeAsker(index, map, known, pilot);
                const sm::Offers offers = sm::FindOffers(asker);
                (void)sm::WhyNoRuns(asker, offers);
                for (const fl::Contraband& one : offers.goods)
                    (void)sm::WhyNotThis(asker, one);
                // Every pair of bases, sensible or not, for every good and for goods that are none.
                const int bases = static_cast<int>(index.universe.bases.size());
                for (int good = -1; good <= static_cast<int>(index.goods.goods.size()); ++good)
                    for (int from = -1; from <= bases; ++from)
                        for (int to = -1; to <= bases; ++to) {
                            fl::RunOffer run;
                            if (!sm::FindRun(asker, good, from, to, &run))
                                continue;
                            ++asked;
                            (void)sm::RunWords(asker, run);
                            (void)sm::StartWords(asker, run);
                            (void)sm::BackWords(asker, run);
                            for (const fl::WayChoice kind : {fl::WayChoice::Shortest, fl::WayChoice::Quietest, fl::WayChoice::Balanced}) {
                                for (size_t leg = 0; leg <= run.run.By(kind).legs.size(); ++leg)
                                    (void)sm::LegWords(asker, run.run, kind, leg);
                                for (const fl::ToSquare& one : run.run.By(kind).toSquare)
                                    (void)sm::SquareWords(asker, run, one);
                            }
                        }
            }
    std::printf("    %d runs made for themselves on the made-up install without a fault\n", asked);
}

// --- 7. for comparison with the game's own files, by a script that shares nothing with the product ---------------
//
// Only when TV_REVIEW_DUMP names a folder: writes there what the two pages advise for every real save, one
// record a line, tab separated. The scripts that read it are named in the review's report.

namespace {

struct Dump {
    FILE* file = nullptr;
    void Line(const std::vector<std::string>& fields)
    {
        for (size_t i = 0; i < fields.size(); ++i)
            std::fprintf(file, "%s%s", i == 0 ? "" : "\t", fields[i].c_str());
        std::fputc('\n', file);
    }
};

std::string Num(double v)
{
    char t[40];
    std::snprintf(t, sizeof(t), "%.9g", v);
    return t;
}
std::string Int(long long v) { return std::to_string(v); }

std::string FactionNick(const fl::Index& index, int faction)
{
    return faction >= 0 && static_cast<size_t>(faction) < index.factions.factions.size() ? fl::ToLower(index.factions.factions[static_cast<size_t>(faction)].nickname) : "-";
}
std::string BaseNick(const fl::Index& index, int base)
{
    return base >= 0 && static_cast<size_t>(base) < index.universe.bases.size() ? fl::ToLower(index.universe.bases[static_cast<size_t>(base)].nickname) : "-";
}
std::string SystemNick(const fl::Index& index, int system)
{
    return system >= 0 && static_cast<size_t>(system) < index.universe.systems.size() ? fl::ToLower(index.universe.systems[static_cast<size_t>(system)].nickname) : "-";
}
std::string JumpNick(const fl::Index& index, int jump)
{
    return jump >= 0 && static_cast<size_t>(jump) < index.universe.jumps.size() ? fl::ToLower(index.universe.jumps[static_cast<size_t>(jump)].nickname) : "-";
}
std::string GoodNick(const fl::Index& index, int good)
{
    return good >= 0 && static_cast<size_t>(good) < index.goods.goods.size() ? fl::ToLower(index.goods.goods[static_cast<size_t>(good)].nickname) : "-";
}

void DumpWay(Dump& out, const fl::Index& index, const std::string& who, const std::string& mode, int faction, const char* kind, const fl::RepWay& way)
{
    static const char* const states[] = {"open", "blocked", "notfound", "notneeded", "none"};
    static const char* const needs[] = {"waythere", "ownernothostile", "sellerwilling", "jobstanding", "laterinstory", "storymission", "credits", "closedbystory"};
    const std::string f = FactionNick(index, faction), with = FactionNick(index, way.with);
    out.Line({"WAY", who, mode, f, kind, with, states[static_cast<int>(way.state)], Num(way.before), Num(way.after), Int(way.untilNeutral), Int(way.untilFriendly),
              Int(way.morePlaces), Int(way.unknownPlaces)});
    for (const fl::RepPlace& place : way.places) {
        std::string hurdles;
        for (const fl::Hurdle& hurdle : place.first)
            hurdles += std::string(needs[static_cast<int>(hurdle.need)]) + ":" + FactionNick(index, hurdle.faction) + ":" + Num(hurdle.now) + ":" + Num(hurdle.needed) + ";";
        out.Line({"PLACE", who, mode, f, kind, with, BaseNick(index, place.base), SystemNick(index, place.system), Int(place.jumps), Num(place.cost), Int(place.person),
                  Int(place.staff), FactionNick(index, place.personFaction), place.room.empty() ? "-" : place.room, hurdles.empty() ? "-" : hurdles});
    }
    for (const fl::StandingChange& other : way.others)
        out.Line({"OTHER", who, mode, f, kind, with, FactionNick(index, other.faction), Num(other.before), Num(other.after)});
}

void DumpRuns(Dump& out, const fl::Index& index, const std::string& who, const std::string& mode, const sm::Offers& offers)
{
    static const char* const kinds[] = {"shortest", "quietest", "balanced"};
    static const char* const meetings[] = {"0", "1", "2", "3"};
    for (const fl::Contraband& good : offers.goods) {
        std::string outlawed, robbed;
        for (const int f : good.outlawedBy) outlawed += FactionNick(index, f) + ";";
        for (const int f : good.robbedBy) robbed += FactionNick(index, f) + ";";
        out.Line({"GOOD", who, mode, GoodNick(index, good.good), outlawed.empty() ? "-" : outlawed, robbed.empty() ? "-" : robbed});
        for (const std::vector<fl::Dealer>* list : {&good.sellers, &good.buyers})
            for (const fl::Dealer& dealer : *list)
                out.Line({"DEALER", who, mode, GoodNick(index, good.good), list == &good.sellers ? "sells" : "buys", BaseNick(index, dealer.base), Num(dealer.price),
                          Int(dealer.sells), FactionNick(index, dealer.owner), Int(dealer.unlawful), Num(dealer.standing), Int(dealer.canDock), Int(dealer.refusal.level),
                          Int(dealer.refusal.standing)});
    }
    for (const std::vector<fl::RunOffer>* list : {&offers.open, &offers.closed})
        for (const fl::RunOffer& run : *list) {
            const std::string good = GoodNick(index, run.run.good), from = BaseNick(index, run.run.buyBase), to = BaseNick(index, run.run.sellBase);
            out.Line({"RUN", who, mode, list == &offers.open ? "open" : "closed", good, from, to, Int(run.units), Num(run.cost), Num(run.profit), Num(run.expected),
                      Num(run.expectedPerJump), Int(run.approach), Num(run.offer.buyPrice), Num(run.offer.sellPrice)});
            for (int k = 0; k < 3; ++k) {
                const fl::Way& way = run.run.By(static_cast<fl::WayChoice>(k));
                for (size_t i = 0; i < way.legs.size(); ++i) {
                    const fl::WayLeg& leg = way.legs[i];
                    out.Line({"LEG", who, mode, good, from, to, kinds[k], Int(static_cast<long long>(i)), SystemNick(index, leg.system), JumpNick(index, leg.leaveBy),
                              Int(leg.straight), Int(leg.danger), Num(leg.openMetres), Num(leg.laneMetres), Num(leg.watch.law), Num(leg.watch.robbers), Num(leg.watch.passed)});
                    for (const fl::WayLeg::Seen& seen : leg.seen)
                        out.Line({"SEEN", who, mode, good, from, to, kinds[k], Int(static_cast<long long>(i)), SystemNick(index, leg.system), FactionNick(index, seen.who.faction),
                                  Int(seen.who.lawful), Num(seen.who.patrols), meetings[static_cast<int>(seen.meeting)], Int(seen.announces), Num(seen.standing),
                                  Int(seen.who.whereItBegins), Int(seen.who.atLaneEnds), Int(seen.who.inTheOpen)});
                }
                for (const fl::ToSquare& one : way.toSquare)
                    out.Line({"SQUARE", who, mode, good, from, to, kinds[k], FactionNick(index, one.faction), Int(one.lawful), Num(one.standing), Int(one.hostile), Int(one.wontSell),
                              Int(one.robs), Int(one.stillScans), Num(one.needed), Int(one.ownsBuyBase), Int(one.ownsSellBase)});
            }
        }
}

}  // namespace

TEST(review_dump_for_comparison)
{
    const char* const folder = std::getenv("TV_REVIEW_DUMP");
    if (folder == nullptr || *folder == 0)
        return;
    const fl::Index* const index = fulldata::Install();
    if (index == nullptr)
        return;
    const fl::RepRules& rules = Rules(*index);
    const fl::PatrolMap& patrols = Patrols(*index);
    Dump out;
    if (fopen_s(&out.file, (std::string(folder) + "\\review-dump.tsv").c_str(), "wb") != 0 || out.file == nullptr) {
        std::printf("    cannot write into %s\n", folder);
        CHECK(false);
        return;
    }
    for (const std::string& warning : rules.warnings)
        out.Line({"REPWARNING", warning});
    for (const std::string& warning : patrols.warnings)
        out.Line({"PATROLWARNING", warning});
    for (size_t b = 0; b < index->universe.bases.size(); ++b)
        out.Line({"BASE", BaseNick(*index, static_cast<int>(b)), SystemNick(*index, index->universe.bases[b].system), FactionNick(*index, index->baseOwner[b]),
                  Int(patrols.baseAt[b])});
    {
        const sm::Asker asker = sm::MakeAsker(*index, &patrols, nullptr, nullptr);
        DumpRuns(out, *index, "nobody", "A", sm::FindOffers(asker));
        // And every run there is, not only the ten best: 200 of them.
        fl::RunQuery query;
        query.hold = asker.hold;
        query.limit = 2000;
        sm::Offers every;
        every.open = fl::BestRuns(*index, patrols, asker.rules, query);
        DumpRuns(out, *index, "everyrun", "A", every);
    }
    int flyers = 0;
    for (const Flyer& flyer : Flyers(*index)) {
        ++flyers;
        out.Line({"PILOT", flyer.file, SystemNick(*index, flyer.pilot.system), BaseNick(*index, flyer.pilot.base), Num(flyer.pilot.money), Int(flyer.pilot.rank),
                  Int(flyer.pilot.hold), flyer.pilot.mission.empty() ? "-" : flyer.pilot.mission});
        for (size_t f = 0; f < index->factions.factions.size(); ++f)
            out.Line({"STAND", flyer.file, FactionNick(*index, static_cast<int>(f)), Num(flyer.pilot.Standing(index->factions.factions[f].nickname))});
        for (size_t b = 0; b < index->universe.bases.size(); ++b)
            if (flyer.known.Base(static_cast<int>(b)))
                out.Line({"KNOWNBASE", flyer.file, BaseNick(*index, static_cast<int>(b))});
        for (size_t j = 0; j < index->universe.jumps.size(); ++j)
            if (j < flyer.pilot.closedJumps.size() && flyer.pilot.closedJumps[j] != 0)
                out.Line({"CLOSED", flyer.file, JumpNick(*index, static_cast<int>(j))});
        for (const fl::Known* known : {&flyer.known, static_cast<const fl::Known*>(nullptr)}) {
            const std::string mode = known != nullptr ? "V" : "A";
            for (int faction = 0; faction < static_cast<int>(index->factions.factions.size()); ++faction) {
                fl::RepQuery query;
                query.faction = faction;
                query.pilot = &flyer.pilot;
                query.known = known;
                query.places = 1000;  // every place, not the three the page shows
                query.fights = 1000;
                query.detours = 1000;
                const fl::RepPlan plan = fl::PlanStanding(*index, rules, query);
                static const char* const attitudes[] = {"hostile", "neutral", "friendly"};
                out.Line({"PLAN", flyer.file, mode, FactionNick(*index, faction), Num(plan.standing), attitudes[static_cast<int>(plan.attitude)], Int(plan.moreFights),
                          Int(plan.moreDetours)});
                DumpWay(out, *index, flyer.file, mode, faction, "bribe", plan.bribe);
                DumpWay(out, *index, flyer.file, mode, faction, "jobs", plan.jobs);
                for (const fl::RepWay& way : plan.fights)
                    DumpWay(out, *index, flyer.file, mode, faction, "fight", way);
                for (const fl::RepWay& way : plan.detours)
                    DumpWay(out, *index, flyer.file, mode, faction, way.kind == fl::WayKind::Bribe ? "detour-bribe" : "detour-jobs", way);
            }
            const sm::Asker asker = sm::MakeAsker(*index, &patrols, known, &flyer.pilot);
            DumpRuns(out, *index, flyer.file, mode, sm::FindOffers(asker));
        }
    }
    std::fclose(out.file);
    std::printf("    wrote what the pages advise for %d saves to %s\\review-dump.tsv\n", flyers, folder);

    // The newest save's pages as the window words them, to be read by a person.
    fl::SaveFile newest;
    std::filesystem::path saves;
    if (!fulldata::Saves(&saves) || !fl::NewestSave(saves, &newest))
        return;
    FILE* text = nullptr;
    if (fopen_s(&text, (std::string(folder) + "\\review-pages.txt").c_str(), "wb") != 0 || text == nullptr)
        return;
    const std::vector<std::string> names = rep::NamesApart(*index);
    for (const Flyer& flyer : Flyers(*index)) {
        if (flyer.file != newest.path.filename().string())
            continue;
        std::fprintf(text, "SAVE %s\n", flyer.file.c_str());
        for (const fl::Stake& stake : fl::FactionsAtStake(*index, rules, flyer.pilot, &flyer.known))
            std::fprintf(text, "AT STAKE: %s\n", rep::StakeText(*index, names, stake, flyer.pilot).c_str());
        const auto way = [&](const rep::Way& w) {
            std::fprintf(text, "  [%s] %s  %s\n      %s\n", w.state == rep::Way::State::Open ? "open" : w.state == rep::Way::State::Blocked ? "blocked" : "closed", w.title.c_str(),
                         w.gain.c_str(), w.text.c_str());
            if (!w.caution.empty()) std::fprintf(text, "      CAUTION %s\n", w.caution.c_str());
            for (const rep::Place& place : w.places) {
                std::fprintf(text, "      at %s, %s (%s) %s, %.0f\n", place.name.c_str(), place.where.c_str(), place.distance.c_str(), place.who.c_str(), place.cost);
                for (const rep::Hurdle& hurdle : place.first) std::fprintf(text, "          %s\n", hurdle.text.c_str());
            }
            if (!w.more.empty()) std::fprintf(text, "      %s\n", w.more.c_str());
            for (size_t i = 0; i < w.effects.size() && i < 6; ++i)
                std::fprintf(text, "      -> %s %s, then %s\n", w.effects[i].name.c_str(), w.effects[i].change.c_str(), w.effects[i].after.c_str());
            for (const std::string& note : w.notes) std::fprintf(text, "      note: %s\n", note.c_str());
        };
        for (int faction = 0; faction < static_cast<int>(names.size()); ++faction) {
            const rep::Page page = rep::MakePage(*index, rules, names, flyer.pilot, &flyer.known, faction);
            std::fprintf(text, "\n== %s (%s)  %s  %s\n", page.name.c_str(), FactionNick(*index, faction).c_str(), rep::Points(page.standing).c_str(), page.verdict.c_str());
            way(page.bribe);
            way(page.jobs);
            for (size_t i = 0; i < page.fights.size() && i < 2; ++i) way(page.fights[i]);
            for (size_t i = 0; i < page.detours.size() && i < 2; ++i) way(page.detours[i]);
        }
        for (const fl::Known* known : {&flyer.known, static_cast<const fl::Known*>(nullptr)}) {
            const sm::Asker asker = sm::MakeAsker(*index, &patrols, known, &flyer.pilot);
            const sm::Offers offers = sm::FindOffers(asker);
            std::fprintf(text, "\n\n#### BLACK MARKET (%s): %s\n", known != nullptr ? "visited" : "all", sm::WhyNoRuns(asker, offers).text.c_str());
            for (const fl::Contraband& good : offers.goods)
                std::fprintf(text, "good %s: %s\n", index->goodNames[static_cast<size_t>(good.good)].c_str(), sm::WhyNotThis(asker, good).c_str());
            for (const std::vector<fl::RunOffer>* list : {&offers.open, &offers.closed})
                for (size_t r = 0; r < list->size() && r < 4; ++r) {
                    const fl::RunOffer& run = (*list)[r];
                    std::fprintf(text, "\n%s RUN %s: %s > %s (%s; back: %s)\n", list == &offers.open ? "OPEN" : "CLOSED", index->goodNames[static_cast<size_t>(run.run.good)].c_str(),
                                 index->baseNames[static_cast<size_t>(run.run.buyBase)].c_str(), index->baseNames[static_cast<size_t>(run.run.sellBase)].c_str(),
                                 sm::StartWords(asker, run).text.c_str(), sm::BackWords(asker, run).text.c_str());
                    for (const sm::Phrase& phrase : sm::RunWords(asker, run)) std::fprintf(text, "   %s\n", phrase.text.c_str());
                    for (const fl::WayChoice kind : {fl::WayChoice::Shortest, fl::WayChoice::Quietest, fl::WayChoice::Balanced}) {
                        const fl::Way& w = run.run.By(kind);
                        std::fprintf(text, "   -- %s: %d jumps, %s, %s\n", sm::WayName(kind), w.jumps, sm::AboutPatrols(w.watch.Patrols()).c_str(), sm::LevelName(w.watch.Level()));
                        for (size_t leg = 0; leg < w.legs.size(); ++leg) {
                            std::fprintf(text, "      %s:", index->systemNames[static_cast<size_t>(w.legs[leg].system)].c_str());
                            for (const sm::Phrase& phrase : sm::LegWords(asker, run.run, kind, leg)) std::fprintf(text, " %s", phrase.text.c_str());
                            std::fprintf(text, "\n");
                        }
                        for (const fl::ToSquare& one : w.toSquare)
                            for (const sm::Phrase& phrase : sm::SquareWords(asker, run, one)) std::fprintf(text, "      SQUARE %s\n", phrase.text.c_str());
                    }
                }
        }
    }
    std::fclose(text);
}
