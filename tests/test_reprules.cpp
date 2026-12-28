// The game's rules of reputation, read from the made-up files under tests\fixtures\rep, which go
// with the mini install.
#include "testing.h"
#include "fixture_install.h"

#include "fldata/lore.h"
#include "fldata/reprules.h"

#include <algorithm>
#include <fstream>

namespace {

namespace fs = std::filesystem;

struct Mini {
    fl::Universe universe;
    fl::Factions factions;
};

const Mini& Install()
{
    static Mini mini;
    static bool loaded = false;
    if (!loaded) {
        fl::GameFiles files;
        std::string error;
        loaded = fl::LocateGameFiles(MiniExe(), &files, &error) && fl::LoadUniverse(files, &mini.universe, &error) &&
                 fl::LoadFactions(files, &mini.factions, &error);
        CHECK(loaded);
    }
    return mini;
}

fl::RepRules LoadedFrom(const fs::path& data)
{
    fl::RepRules rules;
    fl::LoadRepRules(data, Install().factions, Install().universe, &rules);
    return rules;
}

fl::RepRules Loaded()
{
    return LoadedFrom(fs::path(TV_FIXTURE_DIR) / "rep");
}

int FactionOf(const char* nickname)
{
    return Install().factions.Find(nickname);
}

// What is known about a faction; an empty entry (after a failed check) if there is none.
const fl::RepEffects& EffectsOf(const fl::RepRules& rules, const char* nickname)
{
    static const fl::RepEffects none;
    const size_t faction = static_cast<size_t>(FactionOf(nickname));
    CHECK(faction < rules.effects.size());
    return faction < rules.effects.size() ? rules.effects[faction] : none;
}

const fl::RepBase& BaseOf(const fl::RepRules& rules, const char* nickname)
{
    static const fl::RepBase none;
    const fl::RepBase* base = rules.FindBase(Install().universe.FindBase(nickname));
    CHECK(base != nullptr);
    return base != nullptr ? *base : none;
}

const fl::RepPerson& PersonAt(const fl::RepBase& base, const char* nickname)
{
    static const fl::RepPerson none;
    for (const fl::RepPerson& person : base.people)
        if (person.nickname == nickname)
            return person;
    testing::Fail(__FILE__, __LINE__, std::string("nobody called ") + nickname);
    return none;
}

int Warnings(const fl::RepRules& rules, const char* text)
{
    return static_cast<int>(std::count_if(rules.warnings.begin(), rules.warnings.end(),
                                          [text](const std::string& w) { return w.find(text) != std::string::npos; }));
}

// A data folder of its own for a test, under the build's mini install. Null leaves a file out.
fs::path DataWith(const char* name, const char* empathy, const char* mbases, const char* rankdiff)
{
    const fs::path data = MiniInstall() / "scratch" / name;
    std::error_code ec;
    fs::remove_all(data, ec);
    fs::create_directories(data / "MISSIONS", ec);
    if (empathy != nullptr)
        std::ofstream(data / "MISSIONS" / "empathy.ini", std::ios::binary) << empathy;
    if (mbases != nullptr)
        std::ofstream(data / "MISSIONS" / "mbases.ini", std::ios::binary) << mbases;
    if (rankdiff != nullptr)
        std::ofstream(data / "MISSIONS" / "rankdiff.ini", std::ios::binary) << rankdiff;
    return data;
}

// The standing `faction` ends up with; 99 if it is not among the changes.
double After(const std::vector<fl::StandingChange>& changes, const char* faction)
{
    for (const fl::StandingChange& change : changes)
        if (change.faction == FactionOf(faction))
            return change.after;
    return 99.0;
}

}  // namespace

// --- empathy.ini -------------------------------------------------------------------------------
TEST(rep_reads_what_an_act_does_to_a_faction)
{
    const fl::RepRules rules = Loaded();
    CHECK_EQ(rules.effects.size(), Install().factions.factions.size());
    const fl::RepEffects& navy = EffectsOf(rules, "li_n_grp");
    CHECK(navy.known);
    CHECK_EQ(navy.shipDestroyed, -0.03);
    CHECK_EQ(navy.missionDone, 0.1);
    CHECK_EQ(navy.missionFailed, -0.045);
    CHECK_EQ(navy.missionAbandoned, -0.0675);
}

TEST(rep_reads_how_much_of_it_the_others_take_over)
{
    const fl::RepRules rules = Loaded();
    const fl::RepEffects& navy = EffectsOf(rules, "li_n_grp");
    CHECK_EQ(navy.shares.size(), size_t(4));  // a share of 0 is a line like any other
    CHECK_EQ(navy.ShareOf(FactionOf("li_p_grp")), 0.5);
    CHECK_EQ(navy.ShareOf(FactionOf("FC_B_grp")), -0.4);
    CHECK_EQ(navy.ShareOf(FactionOf("fc_a_grp")), 0.0);
    CHECK_EQ(navy.ShareOf(FactionOf("fc_uk_grp")), 0.0);  // not listed
    CHECK_EQ(navy.ShareOf(-1), 0.0);
}

TEST(rep_a_faction_without_a_section_is_not_known)
{
    const fl::RepRules rules = Loaded();
    CHECK(!EffectsOf(rules, "gd_z_grp").known);
    CHECK(EffectsOf(rules, "gd_z_grp").shares.empty());
    CHECK_EQ(Warnings(rules, "gd_z_grp"), 2);  // it has no section, and one line's share is not a number
    CHECK_EQ(Warnings(rules, "fc_uk_grp"), 1);
}

TEST(rep_leaves_out_what_makes_no_sense_and_says_so)
{
    const fl::RepRules rules = Loaded();
    const fl::RepEffects& police = EffectsOf(rules, "li_p_grp");
    CHECK_EQ(police.shares.size(), size_t(3));  // not the unknown faction, the word, or itself
    CHECK_EQ(police.missionDone, 0.08);
    CHECK_EQ(Warnings(rules, "random_mission_draw"), 1);
    CHECK_EQ(Warnings(rules, "empathy.ini: unknown faction 'nobody_grp'"), 2);  // as a group, and in a rate
    CHECK_EQ(Warnings(rules, "names itself"), 1);
    CHECK_EQ(Warnings(rules, "more than once"), 1);  // the second section for li_n_grp ...
    CHECK_EQ(EffectsOf(rules, "li_n_grp").shipDestroyed, -0.03);  // ... which does not count
}

// --- mbases.ini --------------------------------------------------------------------------------
TEST(rep_lists_who_sells_bribes_and_for_whom)
{
    const fl::RepRules rules = Loaded();
    CHECK_EQ(rules.bases.size(), size_t(4));
    const fl::RepPerson& bartender = PersonAt(BaseOf(rules, "Aa01_01_Base"), "aa_bartender");
    CHECK(bartender.staff);
    CHECK_EQ(bartender.idsName, 65618u);
    CHECK_EQ(bartender.faction, FactionOf("li_n_grp"));
    CHECK_EQ(bartender.room, "bar");
    CHECK_EQ(bartender.bribes.size(), size_t(1));
    CHECK(!bartender.bribes.empty() && bartender.bribes[0].faction == FactionOf("li_p_grp") && bartender.bribes[0].price == 10000.0);
    CHECK(bartender.jobs.empty());

    const fl::RepPerson& visitor = PersonAt(BaseOf(rules, "Aa01_01_Base"), "aa_visitor_a");
    CHECK(!visitor.staff);
    CHECK_EQ(visitor.bribes.size(), size_t(1));  // the other two lines are left out
    CHECK(PersonAt(BaseOf(rules, "Dd01_01_Base"), "dd_dealer").staff);
    CHECK_EQ(PersonAt(BaseOf(rules, "Dd01_01_Base"), "dd_dealer").room, "Trader");  // from the room, which names its staff
    CHECK_EQ(PersonAt(BaseOf(rules, "bb01_01_base"), "bb_bartender").bribes.size(), size_t(2));
}

TEST(rep_lists_whose_jobs_are_at_a_base)
{
    const fl::RepRules rules = Loaded();
    const fl::RepBase& home = BaseOf(rules, "Aa01_01_Base");
    CHECK_EQ(home.boardLeast, 2);
    CHECK_EQ(home.boardMost, 4);
    CHECK_EQ(home.board.size(), size_t(1));  // one of the two factions there has none
    CHECK(!home.board.empty() && home.board[0].faction == FactionOf("li_n_grp") && home.board[0].range.most == 0.3);
    const fl::RepPerson& visitor = PersonAt(home, "aa_visitor_n");
    CHECK_EQ(visitor.jobs.size(), size_t(1));
    CHECK(visitor.bribes.empty());

    const fl::RepBase& empty = BaseOf(rules, "Cc01_01_Base");
    CHECK_EQ(empty.boardMost, 0);
    CHECK_EQ(empty.board.size(), size_t(1));  // as the file has it; the board stays empty all the same
}

TEST(rep_keeps_only_the_people_who_matter)
{
    const fl::RepRules rules = Loaded();
    size_t people = 0;
    for (const fl::RepBase& base : rules.bases)
        people += base.people.size();
    CHECK_EQ(people, size_t(7));  // not the talker, the ghost, or the one at the base that does not exist
    CHECK_EQ(Warnings(rules, "aa_ghost"), 1);
    CHECK_EQ(Warnings(rules, "aa_talker"), 0);
}

TEST(rep_says_what_it_left_out_of_the_bases)
{
    const fl::RepRules rules = Loaded();
    CHECK_EQ(Warnings(rules, "aa_visitor_a"), 2);  // a bribe for nobody known, and one without a price
    CHECK_EQ(Warnings(rules, "Nowhere_Base"), 1);
    CHECK_EQ(Warnings(rules, "nn_visitor"), 0);  // goes with its base, one warning for all of it
    CHECK_EQ(Warnings(rules, "Dd01_01_Base"), 2);  // jobs that start at "easy", and jobs of an unknown faction
    CHECK_EQ(BaseOf(rules, "Dd01_01_Base").board.size(), size_t(1));
    CHECK(rules.FindBase(-1) == nullptr);
}

// --- rankdiff.ini and the story ----------------------------------------------------------------
TEST(rep_difficulty_follows_the_story)
{
    const fl::RepRules rules = Loaded();
    CHECK_EQ(rules.stages.size(), size_t(4));
    CHECK_EQ(Warnings(rules, "rankdiff.ini"), 2);
    CHECK_EQ(fl::StageDifficulty(rules, 0), 0.0821);
    CHECK_EQ(fl::StageDifficulty(rules, 4), 0.0821);
    CHECK_EQ(fl::StageDifficulty(rules, fl::StoryPoint("freetime_01_02")), 0.112387);
    CHECK_EQ(fl::StageDifficulty(rules, fl::StoryPoint("mission_02_accepted")), 0.112387);
    CHECK_EQ(fl::StageDifficulty(rules, 42), 38.9839);
    CHECK(fl::StageDifficulty(rules, -1) < 0.0);  // nobody knows how far the pilot is
}

TEST(rep_jobs_start_no_further_than_three_steps_up)
{
    // 0.0821 x 1.3689 x 1.3689 x 1.3689 = 0.2106
    CHECK(fl::OfferedAt(0.0821, {0.0, 0.3}));
    CHECK(fl::OfferedAt(0.0821, {0.21, 0.3}));
    CHECK(!fl::OfferedAt(0.0821, {0.211, 0.3}));
    CHECK(fl::OfferedAt(38.9839, {99.0, 100.0}));  // 100 is the most there is
    CHECK(!fl::OfferedAt(38.9839, {100.0, 100.0}));
    CHECK(fl::OfferedAt(-1.0, {5.0, 6.0}));  // not known: nothing is ruled out
}

TEST(rep_knows_when_a_story_mission_is_under_way)
{
    CHECK(fl::StoryMissionUnderWay("Mission_02", 8));
    CHECK(fl::StoryMissionUnderWay("Mission_01a", 2));
    CHECK(!fl::StoryMissionUnderWay("Mission_02", 7));   // offered, not accepted
    CHECK(!fl::StoryMissionUnderWay("Mission_02", 11));  // the number of another mission
    CHECK(!fl::StoryMissionUnderWay("No_Mission", 9));
    CHECK(!fl::StoryMissionUnderWay("", -1));
}

// --- what an act does --------------------------------------------------------------------------
TEST(rep_a_change_carries_over_to_the_others)
{
    const fl::RepRules rules = Loaded();
    //                                    li_n  li_p  fc_b  fc_a  gd_z  fc_uk
    const std::vector<double> standings = {0.1, -0.2, 0.0, 0.3, 0.0, 0.0};
    const std::vector<fl::StandingChange> changes = fl::ApplyChange(rules, FactionOf("li_n_grp"), 0.1, standings);
    CHECK_EQ(changes.size(), size_t(4));  // fc_a_grp's share is 0
    CHECK(!changes.empty() && changes[0].faction == FactionOf("li_n_grp") && changes[0].before == 0.1);
    CHECK_NEAR(After(changes, "li_n_grp"), 0.2, 1e-9);
    CHECK_NEAR(After(changes, "li_p_grp"), -0.15, 1e-9);
    CHECK_NEAR(After(changes, "FC_B_grp"), -0.04, 1e-9);
    CHECK_NEAR(After(changes, "gd_z_grp"), 0.01, 1e-9);
}

TEST(rep_nothing_moves_past_the_limit)
{
    const fl::RepRules rules = Loaded();
    std::vector<double> standings = {0.85, 0.9, -0.9, 1.0, -0.95, 0.0};
    std::vector<fl::StandingChange> changes = fl::ApplyChange(rules, FactionOf("li_n_grp"), 0.1, standings);
    CHECK_NEAR(After(changes, "li_n_grp"), 0.9, 1e-9);
    CHECK_EQ(After(changes, "li_p_grp"), 99.0);  // at the limit already: nothing to say
    CHECK_EQ(After(changes, "FC_B_grp"), 99.0);
    CHECK_NEAR(After(changes, "fc_a_grp"), 0.9, 1e-9);   // set beyond it by the story: comes back, share 0 or not
    CHECK_NEAR(After(changes, "gd_z_grp"), -0.9, 1e-9);

    // The change that carries over is the whole one, even where the faction itself cannot take it.
    standings = {0.9, 0.0, 0.0, 0.0, 0.0, 0.0};
    changes = fl::ApplyChange(rules, FactionOf("li_n_grp"), 0.1, standings);
    CHECK_EQ(After(changes, "li_n_grp"), 99.0);
    CHECK_NEAR(After(changes, "li_p_grp"), 0.05, 1e-9);
}

TEST(rep_what_each_further_one_brings_leaves_out_the_way_back_to_the_limit)
{
    const fl::RepRules rules = Loaded();
    const std::vector<double> standings = {-1.0, 1.0, -0.4, 1.0, 0.0, 0.0};
    const std::vector<fl::StandingChange> changes = fl::ApplyChange(rules, FactionOf("li_n_grp"), 0.04, standings);
    const auto of = [&changes](const char* faction) {
        for (const fl::StandingChange& change : changes)
            if (change.faction == FactionOf(faction))
                return change;
        return fl::StandingChange();
    };
    CHECK_NEAR(of("li_n_grp").Change(), 0.1, 1e-9);   // -1.0 to the limit, however little pleases them
    CHECK_NEAR(of("li_n_grp").each, 0.04, 1e-9);
    CHECK_NEAR(of("li_p_grp").Change(), -0.1, 1e-9);  // pleased, and down to the limit all the same
    CHECK_NEAR(of("li_p_grp").each, 0.0, 1e-9);
    CHECK_NEAR(of("FC_B_grp").Change(), of("FC_B_grp").each, 1e-9);
}

TEST(rep_no_change_changes_nothing)
{
    const fl::RepRules rules = Loaded();
    const std::vector<double> standings(6, 1.0);
    CHECK(fl::ApplyChange(rules, FactionOf("li_n_grp"), 0.0, standings).empty());
    CHECK(fl::ApplyChange(rules, -1, 0.1, standings).empty());
    CHECK(fl::ApplyChange(rules, FactionOf("li_n_grp"), 0.1, {}).empty());  // no standings to change
}

// --- what a bribe costs ------------------------------------------------------------------------
TEST(rep_money_is_rounded_as_the_game_does)
{
    CHECK_EQ(fl::RoundedMoney(0), 0u);
    CHECK_EQ(fl::RoundedMoney(100), 100u);
    CHECK_EQ(fl::RoundedMoney(101), 100u);
    CHECK_EQ(fl::RoundedMoney(149), 145u);
    CHECK_EQ(fl::RoundedMoney(154), 150u);
    CHECK_EQ(fl::RoundedMoney(999), 990u);
    CHECK_EQ(fl::RoundedMoney(147294), 145000u);
    CHECK_EQ(fl::RoundedMoney(144999), 140000u);
    CHECK_EQ(fl::RoundedMoney(56789), 56000u);
    CHECK_EQ(fl::RoundedMoney(4294967295u), 4250000000u);
}

TEST(rep_a_bribe_is_priced_by_the_way_up_to_friendly)
{
    CHECK_EQ(fl::BribePrice(10000.0, -0.9), 150000.0);
    CHECK_EQ(fl::BribePrice(10000.0, -0.87294), 145000.0);
    CHECK_EQ(fl::BribePrice(10000.0, 0.1), 50000.0);
    CHECK_EQ(fl::BribePrice(5000.0, -0.3), 45000.0);
    CHECK_EQ(fl::BribePrice(10000.0, 0.6), 0.0);  // not offered
    CHECK_EQ(fl::BribePrice(10000.0, 0.9), 0.0);
    CHECK_EQ(fl::BribePrice(0.0, -0.9), 0.0);
}

// --- missing files -----------------------------------------------------------------------------
TEST(rep_missing_files_are_warnings)
{
    const fl::RepRules rules = LoadedFrom(DataWith("rep-nothing", nullptr, nullptr, nullptr));
    CHECK_EQ(rules.warnings.size(), size_t(3));
    CHECK_EQ(rules.effects.size(), Install().factions.factions.size());  // all there, none known
    CHECK(rules.bases.empty());
    CHECK(fl::StageDifficulty(rules, 5) < 0.0);
}

TEST(rep_one_file_does_without_the_others)
{
    const fl::RepRules rules = LoadedFrom(DataWith("rep-one", nullptr,
        "[GF_NPC]\nnickname = lost\naffiliation = li_n_grp\nbribe = li_p_grp, 1\n"  // before any base: at none
        "[MBase]\nnickname = Aa01_01_Base\n"
        "[BaseFaction]\nfaction = li_n_grp\nnpc = guest\n"
        "[GF_NPC]\nnickname = guest\naffiliation = fc_a_grp\nbribe = li_p_grp, 10\n"
        "[GF_NPC]\nnickname = someone\naffiliation = nobody_grp\nbribe = li_p_grp, 10\n"
        "[MBase]\nnickname = aa01_01_BASE\n"  // the same base again: goes on where the first one stopped
        "[MVendor]\nnum_offers = 1, 1\n",
        nullptr));
    CHECK_EQ(rules.warnings.size(), size_t(4));  // two files, someone at no base, and a seller of an unknown faction
    CHECK_EQ(Warnings(rules, "someone"), 1);
    for (const std::string& warning : rules.warnings)
        CHECK(warning.find('\\') == std::string::npos && warning.find('/') == std::string::npos);
    CHECK_EQ(rules.bases.size(), size_t(1));
    CHECK(!rules.bases.empty() && rules.bases[0].people.size() == 1 && rules.bases[0].boardMost == 1);
    // A visitor belongs to the people who list them at this base, whatever their own entry says.
    if (!rules.bases.empty() && rules.bases[0].people.size() == 1)
        CHECK_EQ(rules.bases[0].people[0].faction, FactionOf("li_n_grp"));
}

TEST(rep_visitors_who_never_come_are_left_out)
{
    const auto people = [](const char* rooms) {
        const std::string text = std::string("[MBase]\nnickname = Aa01_01_Base\n"
            "[BaseFaction]\nfaction = li_n_grp\nweight = 0\nmission_type = DestroyMission, 0, 5, 30\nnpc = never\nnpc = still\n"
            "[BaseFaction]\nfaction = li_p_grp\nweight = 5\nmission_type = DestroyMission, 0, 5, 30\nnpc = still\nnpc = elsewhere\nnpc = anywhere\nnpc = second\n"
            "[GF_NPC]\nnickname = never\nroom = bar\nbribe = fc_b_grp, 10\n"
            "[GF_NPC]\nnickname = still\nroom = bar\nbribe = fc_b_grp, 10\n"
            "[GF_NPC]\nnickname = elsewhere\nroom = attic\nbribe = fc_b_grp, 10\n"
            "[GF_NPC]\nnickname = anywhere\nbribe = fc_b_grp, 10\n"
            "[GF_NPC]\nnickname = second\nroom = attic\nroom = BAR\nbribe = fc_b_grp, 10\n") + rooms;
        return LoadedFrom(DataWith("rep-never", nullptr, text.c_str(), nullptr));
    };
    fl::RepRules rules = people("[MRoom]\nnickname = Bar\n");
    CHECK_EQ(rules.bases.size(), size_t(1));
    if (rules.bases.size() != 1)
        return;
    CHECK_EQ(rules.bases[0].people.size(), size_t(3));  // still, anywhere and second
    for (const fl::RepPerson& person : rules.bases[0].people) {
        CHECK(person.nickname != "never" && person.nickname != "elsewhere");
        CHECK_EQ(person.faction, FactionOf("li_p_grp"));
        CHECK(person.nickname == "anywhere" || person.room == "Bar");
    }
    CHECK_EQ(Warnings(rules, "'never' never comes to Aa01_01_Base: those who list them have no weight there"), 1);
    CHECK_EQ(Warnings(rules, "'elsewhere' never comes to Aa01_01_Base, which has no such room"), 1);
    CHECK_EQ(rules.bases[0].board.size(), size_t(1));  // the Navy's jobs do not come up either
    CHECK(!rules.bases[0].board.empty() && rules.bases[0].board[0].faction == FactionOf("li_p_grp"));

    // Where nothing is said about the rooms, nobody is left out for theirs.
    rules = people("");
    CHECK(rules.bases.size() == 1 && rules.bases[0].people.size() == 4);
}
