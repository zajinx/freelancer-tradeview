// How a pilot can raise their standing, on the mini install with the rules of tests\fixtures\rep.
//
//   Aa01 ==gate== Bb01 ==gate== Cc01 --hole-- Dd01          (Aa01 --locked hole-- Cc01)
//
//   Aa01_01_Base (li_n_grp)  bartender: bribe for li_p_grp;  fc_a_grp's visitor: bribe for FC_B_grp
//                            jobs from li_n_grp, on the board and from its visitor
//   Bb01_01_Base (li_p_grp)  bartender: bribes for FC_B_grp and (at twice the price) fc_a_grp
//                            jobs from li_p_grp on the board, from FC_B_grp's visitor in the bar
//   Cc01_01_Base (FC_B_grp)  its visitor: bribe for li_p_grp at half the price; an empty board
//   Dd01_01_Base (fc_a_grp)  dealer: bribe for FC_B_grp; jobs from FC_B_grp on the board
//
// In the mini install itself nobody known owns the last two, so the tests give them owners.
#include "testing.h"
#include "fixture_install.h"

#include "fldata/repplan.h"

#include <algorithm>

namespace {

struct Made {
    fl::Index index;
    fl::RepRules rules;
};

const Made& World()
{
    static Made made;
    static bool loaded = false;
    if (!loaded) {
        std::string error;
        loaded = fl::BuildIndex(MiniExe(), &made.index, &error);
        CHECK(loaded);
        const auto give = [&](const char* base, const char* owner) {
            const size_t i = static_cast<size_t>(made.index.universe.FindBase(base));
            made.index.universe.bases[i].owner = owner;
            made.index.baseOwner[i] = made.index.factions.Find(owner);
        };
        give("Cc01_01_Base", "FC_B_grp");
        give("Dd01_01_Base", "fc_a_grp");
        fl::LoadRepRules(std::filesystem::path(TV_FIXTURE_DIR) / "rep", made.index.factions, made.index.universe, &made.rules);
    }
    return made;
}

int FactionOf(const char* nickname)
{
    return World().index.factions.Find(nickname);
}

int BaseOf(const char* nickname)
{
    return World().index.universe.FindBase(nickname);
}

int SystemOf(const char* nickname)
{
    return World().index.universe.FindSystem(nickname);
}

// Docked at Bb01_01_Base with 200,000 credits, between two missions of the story. The navy is
// hostile, its police nearly, the other two do not care much.
fl::Situation Pilot()
{
    const fl::Index& index = World().index;
    fl::Situation pilot;
    pilot.money = 200000.0;
    pilot.system = SystemOf("Bb01");
    pilot.base = BaseOf("Bb01_01_Base");
    pilot.closedJumps.assign(index.universe.jumps.size(), 0);
    for (size_t i = 0; i < index.universe.jumps.size(); ++i)
        pilot.closedJumps[i] = index.universe.jumps[i].locked ? 1 : 0;
    pilot.standing = {{"li_n_grp", -0.7}, {"li_p_grp", -0.3}, {"fc_b_grp", 0.1}, {"fc_a_grp", 0.2}};
    pilot.mission = "No_Mission";
    pilot.missionNum = 9;  // freetime_02_03
    return pilot;
}

fl::RepPlan PlanFor(const char* faction, const fl::Situation& pilot, const fl::Known* known = nullptr)
{
    fl::RepQuery query;
    query.faction = FactionOf(faction);
    query.pilot = &pilot;
    query.known = known;
    return fl::PlanStanding(World().index, World().rules, query);
}

// The place at that spot of the list; an empty one (after a failed check) if there is none.
const fl::RepPlace& PlaceAt(const fl::RepWay& way, size_t i)
{
    static const fl::RepPlace none;
    CHECK(i < way.places.size());
    return i < way.places.size() ? way.places[i] : none;
}

const fl::Hurdle* Find(const fl::RepPlace& place, fl::Need need)
{
    for (const fl::Hurdle& hurdle : place.first)
        if (hurdle.need == need)
            return &hurdle;
    return nullptr;
}

// What a way does to another faction; 0 if it is not among the side effects.
double Effect(const fl::RepWay& way, const char* faction)
{
    for (const fl::StandingChange& change : way.others)
        if (change.faction == FactionOf(faction))
            return change.Change();
    return 0.0;
}

fl::Known Everything()
{
    const fl::Universe& universe = World().index.universe;
    fl::Known known;
    known.systems.assign(universe.systems.size(), 1);
    known.bases.assign(universe.bases.size(), 1);
    known.jumps.assign(universe.jumps.size(), 1);
    return known;
}

}  // namespace

// --- bribes ------------------------------------------------------------------------------------
TEST(plan_a_bribe_makes_the_faction_friendly)
{
    const fl::RepPlan plan = PlanFor("li_p_grp", Pilot());
    CHECK_EQ(plan.faction, FactionOf("li_p_grp"));
    CHECK_EQ(plan.standing, -0.3);
    CHECK(plan.attitude == fl::Attitude::Neutral);
    CHECK(plan.bribe.kind == fl::WayKind::Bribe && plan.bribe.state == fl::WayState::Open);
    CHECK_EQ(plan.bribe.with, FactionOf("li_p_grp"));
    CHECK_NEAR(plan.bribe.after, 0.6, 1e-9);
    CHECK_NEAR(plan.bribe.Gain(), 0.9, 1e-9);
    CHECK_EQ(plan.bribe.untilNeutral, 0);  // not hostile as it is
    CHECK_EQ(plan.bribe.untilFriendly, 1);
}

TEST(plan_a_bribe_names_the_place_to_go_first)
{
    const fl::RepPlan plan = PlanFor("li_p_grp", Pilot());
    CHECK_EQ(plan.bribe.places.size(), size_t(2));
    const fl::RepPlace& best = PlaceAt(plan.bribe, 0);
    CHECK_EQ(best.base, BaseOf("Cc01_01_Base"));
    CHECK_EQ(best.system, SystemOf("Cc01"));
    CHECK_EQ(best.jumps, 1);
    CHECK(best.Usable());
    CHECK_EQ(best.cost, 45000.0);  // half the usual price
    CHECK(best.person && !best.staff);
    CHECK_EQ(best.idsPerson, 65620u);
    CHECK_EQ(best.personFaction, FactionOf("FC_B_grp"));
    CHECK_EQ(best.room, "bar");
}

TEST(plan_a_hostile_owner_has_to_be_won_over_first)
{
    const fl::RepPlan plan = PlanFor("li_p_grp", Pilot());
    const fl::RepPlace& other = PlaceAt(plan.bribe, 1);
    CHECK_EQ(other.base, BaseOf("Aa01_01_Base"));
    CHECK(other.staff);
    CHECK_EQ(other.cost, 90000.0);
    CHECK_EQ(other.first.size(), size_t(1));
    const fl::Hurdle* hurdle = Find(other, fl::Need::OwnerNotHostile);
    CHECK(hurdle != nullptr && hurdle->faction == FactionOf("li_n_grp") && hurdle->now == -0.7 && hurdle->needed == -0.6);
}

TEST(plan_whoever_is_docked_already_need_not_dock)
{
    fl::Situation pilot = Pilot();
    pilot.system = SystemOf("Aa01");
    pilot.base = BaseOf("Aa01_01_Base");  // the story takes pilots to bases of people who hate them
    const fl::RepPlan plan = PlanFor("li_p_grp", pilot);
    CHECK_EQ(PlaceAt(plan.bribe, 0).base, BaseOf("Aa01_01_Base"));
    CHECK(PlaceAt(plan.bribe, 0).Usable());
}

TEST(plan_a_station_the_story_has_closed_is_of_no_use_now)
{
    fl::Situation pilot = Pilot();
    pilot.closedBases.assign(World().index.universe.bases.size(), 0);
    pilot.closedBases[static_cast<size_t>(BaseOf("Cc01_01_Base"))] = 1;  // where the cheapest bribe is
    const fl::RepPlan plan = PlanFor("li_p_grp", pilot);
    CHECK_EQ(plan.bribe.places.size(), size_t(2));
    const fl::RepPlace* closed = nullptr;
    for (const fl::RepPlace& place : plan.bribe.places)
        if (place.base == BaseOf("Cc01_01_Base"))
            closed = &place;
    CHECK(closed != nullptr && !closed->Usable() && closed->first.size() == 1);
    CHECK(closed != nullptr && Find(*closed, fl::Need::ClosedByStory) != nullptr);
    CHECK(plan.bribe.state == fl::WayState::Blocked);  // the other one is the navy's, who are hostile

    pilot.standing["li_n_grp"] = 0.0;
    const fl::RepPlan next = PlanFor("li_p_grp", pilot);
    CHECK(next.bribe.state == fl::WayState::Open);
    CHECK_EQ(PlaceAt(next.bribe, 0).base, BaseOf("Aa01_01_Base"));  // dearer, and it can be had

    // The one they are docked at has let them in.
    pilot.system = SystemOf("Cc01");
    pilot.base = BaseOf("Cc01_01_Base");
    CHECK_EQ(PlaceAt(PlanFor("li_p_grp", pilot).bribe, 0).base, BaseOf("Cc01_01_Base"));
    CHECK(PlaceAt(PlanFor("li_p_grp", pilot).bribe, 0).Usable());
}

TEST(plan_a_visitor_sells_only_to_friends_of_their_own)
{
    fl::Situation pilot = Pilot();
    pilot.standing["li_n_grp"] = 0.0;
    pilot.standing["fc_a_grp"] = -0.01;  // the visitor at Aa01_01_Base
    const fl::RepPlan plan = PlanFor("FC_B_grp", pilot);
    // The bartender here serves anyone; the dealer in Dd01 too; the visitor in Aa01 does not.
    CHECK_EQ(plan.bribe.places.size(), size_t(3));
    CHECK_EQ(PlaceAt(plan.bribe, 0).base, BaseOf("Bb01_01_Base"));
    CHECK_EQ(PlaceAt(plan.bribe, 0).jumps, 0);
    CHECK_EQ(PlaceAt(plan.bribe, 0).cost, 50000.0);
    CHECK_EQ(PlaceAt(plan.bribe, 1).base, BaseOf("Dd01_01_Base"));
    CHECK(PlaceAt(plan.bribe, 1).Usable());
    const fl::Hurdle* hurdle = Find(PlaceAt(plan.bribe, 2), fl::Need::SellerWilling);
    CHECK(hurdle != nullptr && hurdle->faction == FactionOf("fc_a_grp") && hurdle->now == -0.01 && hurdle->needed == 0.0);
}

TEST(plan_a_bribe_takes_the_money)
{
    fl::Situation pilot = Pilot();
    pilot.money = 44999.0;
    const fl::RepPlan plan = PlanFor("li_p_grp", pilot);
    CHECK(plan.bribe.state == fl::WayState::Blocked);
    CHECK_EQ(PlaceAt(plan.bribe, 0).base, BaseOf("Cc01_01_Base"));  // still the one to go to
    const fl::Hurdle* hurdle = Find(PlaceAt(plan.bribe, 0), fl::Need::Credits);
    CHECK(hurdle != nullptr && hurdle->faction == -1 && hurdle->now == 44999.0 && hurdle->needed == 45000.0);
    pilot.money = 45000.0;
    CHECK(PlanFor("li_p_grp", pilot).bribe.state == fl::WayState::Open);
}

TEST(plan_a_bribed_faction_reads_as_friendly_to_the_last_digit)
{
    fl::Situation pilot = Pilot();
    for (int i = -900; i < 600; i += 7) {
        pilot.standing["li_p_grp"] = i / 1000.0;
        CHECK(fl::AttitudeAt(PlanFor("li_p_grp", pilot).bribe.after) == fl::Attitude::Friendly);
    }
}

TEST(plan_nobody_bribes_a_friend)
{
    fl::Situation pilot = Pilot();
    pilot.standing["li_p_grp"] = 0.6;
    const fl::RepPlan plan = PlanFor("li_p_grp", pilot);
    CHECK(plan.bribe.state == fl::WayState::NotNeeded);
    CHECK(plan.bribe.places.empty());
    CHECK_EQ(plan.bribe.untilFriendly, 0);
}

TEST(plan_some_factions_cannot_be_bribed)
{
    const fl::RepPlan plan = PlanFor("li_n_grp", Pilot());
    CHECK(plan.bribe.state == fl::WayState::None);
    CHECK(plan.bribe.places.empty() && plan.bribe.unknownPlaces == 0);
    CHECK(PlanFor("gd_z_grp", Pilot()).bribe.state == fl::WayState::None);
    CHECK(PlanFor("gd_z_grp", Pilot()).jobs.state == fl::WayState::None);
}

TEST(plan_a_bribe_moves_the_others_too)
{
    const fl::RepPlan plan = PlanFor("li_p_grp", Pilot());
    CHECK_EQ(plan.bribe.others.size(), size_t(3));
    CHECK_NEAR(Effect(plan.bribe, "li_n_grp"), 0.45, 1e-9);
    CHECK_NEAR(Effect(plan.bribe, "FC_B_grp"), -0.27, 1e-9);
    CHECK_NEAR(Effect(plan.bribe, "fc_a_grp"), -0.18, 1e-9);
    CHECK_EQ(plan.bribe.others[0].faction, FactionOf("li_n_grp"));  // the biggest change first
    CHECK_EQ(plan.bribe.others[2].faction, FactionOf("fc_a_grp"));
}

// --- jobs --------------------------------------------------------------------------------------
TEST(plan_jobs_need_some_standing_first)
{
    const fl::RepPlan plan = PlanFor("li_p_grp", Pilot());
    CHECK(plan.jobs.kind == fl::WayKind::Jobs && plan.jobs.state == fl::WayState::Blocked);
    CHECK_NEAR(plan.jobs.Gain(), 0.08, 1e-9);
    CHECK_EQ(plan.jobs.places.size(), size_t(1));
    const fl::RepPlace& board = PlaceAt(plan.jobs, 0);
    CHECK_EQ(board.base, BaseOf("Bb01_01_Base"));
    CHECK(!board.person);
    CHECK_EQ(board.cost, 0.0);
    CHECK_EQ(board.first.size(), size_t(1));
    const fl::Hurdle* hurdle = Find(board, fl::Need::JobStanding);
    CHECK(hurdle != nullptr && hurdle->faction == FactionOf("li_p_grp") && hurdle->now == -0.3 && hurdle->needed == -0.2);

    fl::Situation pilot = Pilot();
    pilot.standing["li_p_grp"] = -0.2;  // it has to be better than that
    CHECK(PlanFor("li_p_grp", pilot).jobs.state == fl::WayState::Blocked);
    pilot.standing["li_p_grp"] = -0.19;
    CHECK(PlanFor("li_p_grp", pilot).jobs.state == fl::WayState::Open);
}

TEST(plan_jobs_come_from_the_board_or_from_a_visitor)
{
    const fl::RepPlan plan = PlanFor("FC_B_grp", Pilot());
    CHECK(plan.jobs.state == fl::WayState::Open);
    CHECK_EQ(plan.jobs.places.size(), size_t(2));  // not Cc01_01_Base, whose board stays empty
    CHECK_EQ(PlaceAt(plan.jobs, 0).base, BaseOf("Bb01_01_Base"));
    CHECK(PlaceAt(plan.jobs, 0).person && !PlaceAt(plan.jobs, 0).staff);
    CHECK_EQ(PlaceAt(plan.jobs, 1).base, BaseOf("Dd01_01_Base"));
    CHECK(!PlaceAt(plan.jobs, 1).person);

    fl::Situation pilot = Pilot();
    pilot.standing["fc_b_grp"] = -0.1;  // enough for the board, not for the visitor
    const fl::RepPlan cooler = PlanFor("FC_B_grp", pilot);
    CHECK_EQ(PlaceAt(cooler.jobs, 0).base, BaseOf("Dd01_01_Base"));
    CHECK(PlaceAt(cooler.jobs, 0).Usable());
    const fl::Hurdle* hurdle = Find(PlaceAt(cooler.jobs, 1), fl::Need::JobStanding);
    CHECK(hurdle != nullptr && hurdle->needed == 0.0);
}

TEST(plan_some_jobs_come_later_in_the_story)
{
    fl::Situation pilot = Pilot();
    pilot.standing["li_p_grp"] = 0.0;
    pilot.missionNum = 5;  // freetime_01_02
    const fl::RepPlan early = PlanFor("li_p_grp", pilot);
    CHECK(early.jobs.state == fl::WayState::Blocked);
    CHECK(Find(PlaceAt(early.jobs, 0), fl::Need::LaterInStory) != nullptr);
    pilot.missionNum = 9;
    CHECK(PlanFor("li_p_grp", pilot).jobs.state == fl::WayState::Open);
    pilot.mission.clear();
    pilot.missionNum = -1;  // nobody can say: nothing is held against the job
    CHECK(PlanFor("li_p_grp", pilot).jobs.state == fl::WayState::Open);
}

TEST(plan_a_story_mission_comes_before_jobs_and_fights_but_not_bribes)
{
    fl::Situation pilot = Pilot();
    pilot.mission = "Mission_02";
    pilot.missionNum = 8;
    const fl::RepPlan plan = PlanFor("FC_B_grp", pilot);
    CHECK(plan.bribe.state == fl::WayState::Open);
    CHECK(plan.jobs.state == fl::WayState::Blocked);
    CHECK(Find(PlaceAt(plan.jobs, 0), fl::Need::StoryMission) != nullptr);
    CHECK(!plan.fights.empty() && plan.fights[0].state == fl::WayState::Blocked);
    CHECK(!plan.fights.empty() && Find(PlaceAt(plan.fights[0], 0), fl::Need::StoryMission) != nullptr);
}

TEST(plan_counts_how_many_jobs_it_takes)
{
    fl::Situation pilot = Pilot();
    pilot.standing["fc_b_grp"] = 0.31;
    const fl::RepPlan plan = PlanFor("FC_B_grp", pilot);
    CHECK_EQ(plan.jobs.untilNeutral, 0);
    CHECK_EQ(plan.jobs.untilFriendly, 6);  // 0.05 each, from 0.31 to 0.6
    pilot.standing["fc_b_grp"] = -0.7;
    CHECK_EQ(PlanFor("FC_B_grp", pilot).jobs.untilNeutral, 3);  // -0.55; at -0.6 it is still hostile
    pilot.standing["fc_b_grp"] = 0.9;
    const fl::RepPlan full = PlanFor("FC_B_grp", pilot);
    CHECK(full.jobs.state == fl::WayState::NotNeeded);
    CHECK_EQ(full.jobs.Gain(), 0.0);
}

// As the standings of a save have it.
static std::string NameOf(int faction)
{
    std::string name = World().index.factions.factions[static_cast<size_t>(faction)].nickname;
    for (char& c : name)
        c = static_cast<char>(std::tolower(static_cast<unsigned char>(c)));
    return name;
}

TEST(plan_names_first_whose_regard_it_changes_most)
{
    // With half of them past the limit, any deed at all brings those back to it. The page shows only the first few
    // of the list, and they are to be the ones this way is about.
    const int factions = static_cast<int>(World().rules.effects.size());
    fl::Situation pilot = Pilot();
    for (int faction = 0; faction < factions; ++faction)
        pilot.standing[NameOf(faction)] = faction % 2 == 0 ? -1.0 : 0.0;
    int lists = 0, leaps = 0;
    for (int asked = 0; asked < factions; ++asked) {
        fl::RepQuery query;
        query.faction = asked;
        query.pilot = &pilot;
        query.fights = query.detours = 1000;
        const fl::RepPlan plan = fl::PlanStanding(World().index, World().rules, query);
        std::vector<fl::RepWay> ways = plan.fights;
        ways.insert(ways.end(), plan.detours.begin(), plan.detours.end());
        ways.push_back(plan.jobs);
        for (const fl::RepWay& way : ways) {
            lists += way.others.size() > 1;
            for (size_t i = 0; i < way.others.size(); ++i) {
                leaps += std::fabs(way.others[i].Change()) > std::fabs(way.others[i].each) + 1e-9;
                CHECK(i == 0 || std::fabs(way.others[i].each) <= std::fabs(way.others[i - 1].each) + 1e-6);
            }
        }
    }
    CHECK(lists > 0 && leaps > 0);
}

TEST(plan_past_the_limit_a_bribe_round_is_worth_what_it_adds)
{
    // Bought for another faction, for whom the pilot stands well: it carries over a little. As the first deed it
    // brings the one asked about back to the limit, as any other would, and that is not to its credit.
    int seen = 0, belowTheLimit = 0;
    const int factions = static_cast<int>(World().rules.effects.size());
    for (int asked = 0; asked < factions; ++asked) {
        fl::Situation pilot = Pilot();
        pilot.money = 1e9;
        for (int faction = 0; faction < factions; ++faction)
            pilot.standing[NameOf(faction)] = faction == asked ? -1.0 : 0.5;
        fl::RepQuery query;
        query.faction = asked;
        query.pilot = &pilot;
        query.fights = query.detours = 1000;
        for (const fl::RepWay& way : fl::PlanStanding(World().index, World().rules, query).detours) {
            if (way.kind != fl::WayKind::Bribe)
                continue;
            ++seen;
            belowTheLimit += way.after == -fl::kStandingLimit;
            CHECK_NEAR(way.Gain(), 0.1 * World().rules.effects[static_cast<size_t>(way.with)].ShareOf(asked), 1e-9);
        }
    }
    CHECK(seen > 0 && belowTheLimit > 0);
}

TEST(plan_a_hair_below_the_limit_there_is_nothing_to_gain)
{
    fl::Situation pilot = Pilot();
    pilot.standing["fc_b_grp"] = 0.8999999;
    const fl::RepPlan plan = PlanFor("FC_B_grp", pilot);
    CHECK(plan.jobs.state == fl::WayState::NotNeeded);
    CHECK(plan.fights.empty() && plan.detours.empty());
}

// The story sets standings to 1 and -1. The first deed of any kind brings such a one to the limit of what
// deeds can do, and only then do they count for what they are worth.
TEST(plan_past_the_limit_counts_the_way_back_and_then_the_deeds)
{
    fl::Situation pilot = Pilot();
    pilot.standing["fc_b_grp"] = -1.0;
    const auto played = [&pilot](int with, double change, int faction, const auto& done) {
        std::vector<double> now = fl::StandingsOf(World().index, pilot);
        int times = 0;
        for (; times < 1000 && !done(now[static_cast<size_t>(faction)]); ++times)
            for (const fl::StandingChange& one : fl::ApplyChange(World().rules, with, change, now))
                now[static_cast<size_t>(one.faction)] = one.after;
        return times;
    };
    const auto notHostile = [](double standing) { return fl::AttitudeAt(standing) != fl::Attitude::Hostile; };
    const auto friendly = [](double standing) { return fl::AttitudeAt(standing) == fl::Attitude::Friendly; };
    const int bandits = FactionOf("FC_B_grp"), police = FactionOf("li_p_grp");

    // From the limit up to the mark is a whole number of steps here, and whether the last one ends on it or
    // a hair past it is for the rounding to say. The page counts the one more that makes it sure.
    const auto sure = [](int said, int really) { return said == really || said == really + 1; };
    const fl::RepPlan plan = PlanFor("FC_B_grp", pilot);
    CHECK_NEAR(plan.jobs.Gain(), 0.05, 1e-9);  // not the 0.1 that the first one lifts it by
    const double job = World().rules.effects[static_cast<size_t>(bandits)].missionDone;
    CHECK(sure(plan.jobs.untilNeutral, played(bandits, job, bandits, notHostile)));
    CHECK(sure(plan.jobs.untilFriendly, played(bandits, job, bandits, friendly)));
    CHECK(!plan.fights.empty());
    for (const fl::RepWay& fight : plan.fights) {
        const fl::RepEffects& effects = World().rules.effects[static_cast<size_t>(fight.with)];
        CHECK_NEAR(fight.Gain(), effects.shipDestroyed * effects.ShareOf(bandits), 1e-9);
        CHECK(sure(fight.untilNeutral, played(fight.with, effects.shipDestroyed, bandits, notHostile)));
        CHECK(fight.untilNeutral < 0.4 / fight.Gain());  // what it would be if each of them had to be flown from -1
    }

    // From the other end: how many of theirs until they are hostile.
    pilot.standing["li_p_grp"] = 1.0;
    pilot.cargo = {{World().index.goods.FindGood("commodity_gold"), 3}};
    const double ship = World().rules.effects[static_cast<size_t>(police)].shipDestroyed;
    for (const fl::Stake& stake : fl::FactionsAtStake(World().index, World().rules, pilot, nullptr))
        if (stake.faction == police)
            CHECK_EQ(stake.shipsToHostile, played(police, ship, police, [](double standing) { return fl::AttitudeAt(standing) == fl::Attitude::Hostile; }));
}

TEST(plan_a_place_with_no_way_to_it_comes_after_those_with_one)
{
    fl::Situation pilot = Pilot();
    pilot.standing = {{"li_n_grp", 0.1}, {"li_p_grp", 0.0}, {"fc_b_grp", 0.1}, {"fc_a_grp", 0.2}};
    fl::Known known = Everything();
    for (size_t i = 0; i < World().index.universe.jumps.size(); ++i)
        if (World().index.universe.jumps[i].to == SystemOf("Cc01"))
            known.jumps[i] = 0;
    const fl::RepPlan plan = PlanFor("li_p_grp", pilot, &known);
    CHECK_EQ(plan.bribe.places.size(), size_t(2));
    CHECK_EQ(PlaceAt(plan.bribe, 0).base, BaseOf("Aa01_01_Base"));  // though dearer
    CHECK_EQ(PlaceAt(plan.bribe, 0).jumps, 1);
    CHECK_EQ(PlaceAt(plan.bribe, 1).jumps, -1);
}

// --- fights ------------------------------------------------------------------------------------
TEST(plan_fights_are_with_those_it_dislikes)
{
    const fl::RepPlan plan = PlanFor("li_p_grp", Pilot());
    CHECK_EQ(plan.fights.size(), size_t(2));
    CHECK_EQ(plan.moreFights, 0);
    if (plan.fights.size() != 2) return;
    const fl::RepWay& best = plan.fights[0];
    CHECK(best.kind == fl::WayKind::Fight && best.state == fl::WayState::Open);
    CHECK_EQ(best.with, FactionOf("FC_B_grp"));
    CHECK_NEAR(best.Gain(), 0.005, 1e-9);   // half of what it costs with those shot at
    CHECK_NEAR(Effect(best, "FC_B_grp"), -0.01, 1e-9);
    CHECK_NEAR(Effect(best, "li_n_grp"), 0.004, 1e-9);
    CHECK_NEAR(Effect(best, "fc_a_grp"), -0.0025, 1e-9);
    CHECK_EQ(best.untilFriendly, 180);      // 0.9 away
    CHECK_EQ(plan.fights[1].with, FactionOf("fc_a_grp"));
}

TEST(plan_fights_say_where_the_ships_fly)
{
    const fl::RepPlan plan = PlanFor("li_p_grp", Pilot());
    CHECK(!plan.fights.empty());
    if (plan.fights.empty()) return;
    CHECK_EQ(plan.fights[0].places.size(), size_t(3));
    const fl::RepPlace& here = PlaceAt(plan.fights[0], 0);
    CHECK_EQ(here.system, SystemOf("Bb01"));
    CHECK_EQ(here.base, -1);
    CHECK_EQ(here.jumps, 0);
    CHECK_EQ(PlaceAt(plan.fights[0], 1).jumps, 1);
}

TEST(plan_fights_first_with_those_who_are_hostile_anyway)
{
    fl::Situation pilot = Pilot();
    pilot.standing["fc_a_grp"] = -0.65;
    const fl::RepPlan plan = PlanFor("li_p_grp", pilot);
    CHECK(plan.fights.size() == 2 && plan.fights[0].with == FactionOf("fc_a_grp"));
}

TEST(plan_lists_no_more_than_was_asked_for)
{
    const fl::Situation pilot = Pilot();
    fl::RepQuery query;
    query.faction = FactionOf("li_p_grp");
    query.pilot = &pilot;
    query.places = 1;
    query.fights = 1;
    query.detours = 0;
    const fl::RepPlan plan = fl::PlanStanding(World().index, World().rules, query);
    CHECK_EQ(plan.bribe.places.size(), size_t(1));
    CHECK_EQ(plan.bribe.morePlaces, 1);
    CHECK_EQ(plan.fights.size(), size_t(1));
    CHECK_EQ(plan.moreFights, 1);
    CHECK(plan.detours.empty());
    CHECK_EQ(plan.moreDetours, 1);
}

// --- ways through another faction --------------------------------------------------------------
TEST(plan_a_bribe_for_a_friend_of_theirs_helps_as_well)
{
    const fl::RepPlan plan = PlanFor("li_n_grp", Pilot());
    CHECK(plan.jobs.state == fl::WayState::Blocked);  // hostile: neither jobs nor docking
    CHECK_EQ(PlaceAt(plan.jobs, 0).first.size(), size_t(2));
    CHECK_EQ(plan.detours.size(), size_t(2));
    if (plan.detours.size() != 2) return;
    const fl::RepWay& bribe = plan.detours[0];
    CHECK(bribe.kind == fl::WayKind::Bribe && bribe.state == fl::WayState::Open);
    CHECK_EQ(bribe.with, FactionOf("li_p_grp"));
    CHECK_NEAR(bribe.before, -0.7, 1e-9);
    CHECK_NEAR(bribe.after, -0.25, 1e-9);  // half of the 0.9 the police rise by
    CHECK_EQ(bribe.untilNeutral, 1);
    CHECK_EQ(bribe.untilFriendly, -1);     // nobody bribes a friend, so it works once
    CHECK_NEAR(Effect(bribe, "li_p_grp"), 0.9, 1e-9);
    CHECK_EQ(Effect(bribe, "li_n_grp"), 0.0);  // the one asked about is not a side effect
    CHECK(plan.detours[1].kind == fl::WayKind::Jobs && plan.detours[1].state == fl::WayState::Blocked);
}

// --- what the pilot knows ----------------------------------------------------------------------
TEST(plan_never_names_a_place_the_pilot_has_not_found)
{
    fl::Known known = Everything();
    known.bases[static_cast<size_t>(BaseOf("Cc01_01_Base"))] = 0;
    const fl::RepPlan plan = PlanFor("li_p_grp", Pilot(), &known);
    CHECK_EQ(plan.bribe.places.size(), size_t(1));
    CHECK_EQ(PlaceAt(plan.bribe, 0).base, BaseOf("Aa01_01_Base"));
    CHECK_EQ(plan.bribe.unknownPlaces, 1);
    CHECK(plan.bribe.state == fl::WayState::Blocked);

    known.bases.assign(known.bases.size(), 0);
    const fl::RepPlan blind = PlanFor("li_p_grp", Pilot(), &known);
    CHECK(blind.bribe.state == fl::WayState::NotFound);
    CHECK_EQ(blind.bribe.unknownPlaces, 2);
    CHECK_NEAR(blind.bribe.after, 0.6, 1e-9);  // what it would do is no secret
    CHECK(blind.detours.empty());

    known.systems.assign(known.systems.size(), 0);
    const fl::RepPlan lost = PlanFor("li_p_grp", Pilot(), &known);
    CHECK(!lost.fights.empty() && lost.fights[0].state == fl::WayState::NotFound && lost.fights[0].places.empty());
}

TEST(plan_travels_only_where_the_pilot_can)
{
    fl::Situation pilot = Pilot();
    pilot.system = SystemOf("Aa01");
    pilot.base = -1;
    // The locked hole would be one jump; the open way round is two.
    CHECK_EQ(PlaceAt(PlanFor("li_p_grp", pilot).bribe, 0).jumps, 2);
    fl::RepQuery query;
    query.faction = FactionOf("li_p_grp");
    query.pilot = &pilot;
    query.avoidLocked = false;
    CHECK_EQ(PlaceAt(fl::PlanStanding(World().index, World().rules, query).bribe, 0).jumps, 1);

    pilot.system = SystemOf("Bb01");
    query.gatesOnly = true;  // Dd01 can only be reached by the hole
    query.faction = FactionOf("fc_b_grp");
    const fl::RepPlan plan = fl::PlanStanding(World().index, World().rules, query);
    const fl::RepPlace& last = PlaceAt(plan.bribe, plan.bribe.places.size() - 1);
    CHECK_EQ(last.base, BaseOf("Dd01_01_Base"));
    CHECK_EQ(last.jumps, -1);
    CHECK(Find(last, fl::Need::WayThere) != nullptr);
}

TEST(plan_does_without_knowing_where_the_pilot_is)
{
    fl::Situation pilot = Pilot();
    pilot.system = -1;
    pilot.base = -1;
    const fl::RepPlan plan = PlanFor("li_p_grp", pilot);
    CHECK(plan.bribe.state == fl::WayState::Open);  // how far it is cannot be said, that is all
    CHECK_EQ(PlaceAt(plan.bribe, 0).jumps, -1);
}

TEST(plan_a_base_with_nowhere_to_dock_is_no_place)
{
    Made made = World();
    const size_t base = static_cast<size_t>(BaseOf("Cc01_01_Base"));
    made.index.universe.bases[base].owner.clear();  // no object in space belongs to it
    made.index.baseOwner[base] = -1;
    const fl::Situation pilot = Pilot();
    fl::RepQuery query;
    query.faction = FactionOf("li_p_grp");
    query.pilot = &pilot;
    const fl::RepPlan plan = fl::PlanStanding(made.index, made.rules, query);
    CHECK_EQ(plan.bribe.places.size(), size_t(1));
    CHECK_EQ(plan.bribe.unknownPlaces, 0);
}

TEST(plan_nothing_asked_nothing_planned)
{
    const fl::Situation pilot = Pilot();
    fl::RepQuery query;
    query.pilot = &pilot;
    CHECK_EQ(fl::PlanStanding(World().index, World().rules, query).faction, -1);
    query.faction = 99;
    CHECK_EQ(fl::PlanStanding(World().index, World().rules, query).faction, -1);
    query.faction = 0;
    query.pilot = nullptr;
    CHECK_EQ(fl::PlanStanding(World().index, World().rules, query).faction, -1);
}

TEST(plan_does_without_any_rules)
{
    const fl::Situation pilot = Pilot();
    fl::RepQuery query;
    query.pilot = &pilot;
    query.faction = FactionOf("li_p_grp");
    const fl::RepPlan plan = fl::PlanStanding(World().index, fl::RepRules(), query);
    CHECK_EQ(plan.standing, -0.3);
    CHECK(plan.bribe.state == fl::WayState::None && plan.jobs.state == fl::WayState::None);
    CHECK(plan.fights.empty() && plan.detours.empty());
}

// --- who matters now ---------------------------------------------------------------------------
TEST(stakes_are_the_owners_near_hostile_or_buying_the_cargo)
{
    fl::Situation pilot = Pilot();
    pilot.cargo = {{World().index.goods.FindGood("commodity_engines"), 3}};  // Aa01 and Cc01 trade in them
    const std::vector<fl::Stake> stakes = fl::FactionsAtStake(World().index, World().rules, pilot, nullptr);
    CHECK_EQ(stakes.size(), size_t(3));
    if (stakes.size() != 3) return;

    CHECK_EQ(stakes[0].faction, FactionOf("li_n_grp"));  // hostile, and cargo at stake
    CHECK(stakes[0].attitude == fl::Attitude::Hostile && !stakes[0].nearHostile);
    CHECK_EQ(stakes[0].shipsToHostile, 0);
    CHECK_EQ(stakes[0].markets.size(), size_t(1));
    CHECK(stakes[0].goods.size() == 1 && stakes[0].goods[0] == pilot.cargo[0].good);

    CHECK_EQ(stakes[1].faction, FactionOf("li_p_grp"));  // near hostile
    CHECK(stakes[1].nearHostile);
    CHECK_EQ(stakes[1].standing, -0.3);
    CHECK_EQ(stakes[1].shipsToHostile, 15);  // 0.02 each, and -0.6 is hostile
    CHECK(stakes[1].bases.size() == 1 && stakes[1].bases[0] == BaseOf("Bb01_01_Base"));
    CHECK(stakes[1].markets.empty() && stakes[1].goods.empty());

    CHECK_EQ(stakes[2].faction, FactionOf("FC_B_grp"));  // no trouble, but buys the cargo
    CHECK(!stakes[2].nearHostile);
}

TEST(stakes_not_where_the_story_has_closed_the_base)
{
    fl::Situation pilot = Pilot();
    pilot.closedBases.assign(World().index.universe.bases.size(), 0);
    pilot.cargo = {{World().index.goods.FindGood("commodity_engines"), 3}};  // Aa01 and Cc01 trade in them
    pilot.closedBases[static_cast<size_t>(BaseOf("Cc01_01_Base"))] = 1;
    for (const fl::Stake& stake : fl::FactionsAtStake(World().index, World().rules, pilot, nullptr))
        CHECK(stake.faction != FactionOf("FC_B_grp"));  // their only base: nothing can be sold there anyway
}

TEST(stakes_near_hostile_with_cargo_come_first)
{
    fl::Situation pilot = Pilot();
    pilot.cargo = {{World().index.goods.FindGood("commodity_gold"), 3}};  // all four trade in it
    const std::vector<fl::Stake> stakes = fl::FactionsAtStake(World().index, World().rules, pilot, nullptr);
    CHECK_EQ(stakes.size(), size_t(4));
    CHECK(stakes.size() == 4 && stakes[0].faction == FactionOf("li_p_grp") && stakes[1].faction == FactionOf("li_n_grp"));
    CHECK(stakes.size() == 4 && stakes[2].faction == FactionOf("FC_B_grp") && stakes[3].faction == FactionOf("fc_a_grp"));
}

TEST(stakes_count_only_known_bases_and_real_cargo)
{
    fl::Situation pilot = Pilot();
    pilot.cargo = {{World().index.goods.FindGood("commodity_gold"), 3}, {-1, 5}};
    fl::Known known = Everything();
    known.bases.assign(known.bases.size(), 0);
    CHECK(fl::FactionsAtStake(World().index, World().rules, pilot, &known).empty());
    known.bases[static_cast<size_t>(BaseOf("Cc01_01_Base"))] = 1;
    CHECK_EQ(fl::FactionsAtStake(World().index, World().rules, pilot, &known).size(), size_t(1));
    pilot.cargo.clear();
    CHECK(fl::FactionsAtStake(World().index, World().rules, pilot, &known).empty());
}
