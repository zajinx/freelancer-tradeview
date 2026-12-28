// What the Reputation page says (src/plugin/ui/reputation_view.h), on the mini install with the saves of
// one evening, and on a real install with a player's own.
#include "testing.h"

#include <algorithm>
#include <cstdio>
#include <filesystem>
#include <fstream>
#include <set>

#include "fixture_install.h"
#include "fixture_saves.h"
#include "fldata/index.h"
#include "fldata/ini_reader.h"
#include "fldata/lore.h"
#include "fulldata.h"
#include "plugin/ui/reputation_view.h"

namespace {

namespace rep = tv::ui::rep;
using State = rep::Way::State;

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

const fl::RepRules& MiniRules()
{
    static fl::RepRules rules;
    static bool read = false;
    if (!read)
        fl::LoadRepRules(Mini().files.dataDir, Mini().factions, Mini().universe, &rules);
    read = true;
    return rules;
}

const std::vector<std::string>& Names()
{
    static const std::vector<std::string> names = rep::NamesApart(Mini());
    return names;
}

int Faction(const char* nickname) { return Mini().factions.Find(nickname); }

struct Player {
    fl::Situation pilot;
    fl::Known known;
};
Player In(const char* save)
{
    Player player;
    fl::Pilot raw;
    std::string error;
    CHECK(fl::LoadPilot(FixtureSaves() / save, &raw, &error));
    player.pilot = fl::MakeSituation(Mini(), raw);
    player.known = KnownFrom(Mini().universe, save);
    return player;
}

rep::Page PageOf(const Player& player, const char* faction)
{
    return rep::MakePage(Mini(), MiniRules(), Names(), player.pilot, &player.known, Faction(faction));
}

tv::data::History Evening(const std::vector<const char*>& files)
{
    std::vector<fl::Snapshot> saves;
    for (const char* file : files) {
        fl::Snapshot save;
        std::string error;
        CHECK(fl::LoadSnapshot(FixtureSaves() / file, &save, &error));
        saves.push_back(save);
    }
    return tv::data::MakeHistory(fl::Catalog(Mini()), saves);
}

std::vector<std::string> Stakes(const Player& player)
{
    std::vector<std::string> texts;
    for (const fl::Stake& stake : fl::FactionsAtStake(Mini(), MiniRules(), player.pilot, &player.known))
        texts.push_back(rep::StakeText(Mini(), Names(), stake, player.pilot));
    return texts;
}

const rep::Way& First(const std::vector<rep::Way>& ways)
{
    static const rep::Way none;
    CHECK(!ways.empty());
    return ways.empty() ? none : ways[0];
}
const rep::Place& First(const rep::Way& way)
{
    static const rep::Place none;
    CHECK(!way.places.empty());
    return way.places.empty() ? none : way.places[0];
}
std::string FirstHurdle(const rep::Way& way)
{
    const rep::Place& place = First(way);
    CHECK(!place.first.empty());
    return place.first.empty() ? std::string() : place.first[0].text;
}

}  // namespace

// --- numbers in words -----------------------------------------------------------------------------------
TEST(rep_numbers_in_words)
{
    CHECK_EQ(rep::Points(-0.7), std::string("-0.70"));
    CHECK_EQ(rep::Points(-0.0004), std::string("0.00"));  // not "-0.00"
    // Not "-0.60", which would be hostile, and not "0.60", which would be friendly.
    CHECK_EQ(rep::Points(-0.5982), std::string("-0.598"));
    CHECK_EQ(rep::Points(0.5968), std::string("0.597"));
    CHECK_EQ(rep::Points(-0.6), std::string("-0.60"));
    CHECK_EQ(rep::Points(0.6), std::string("0.60"));
    CHECK_EQ(rep::Points(-0.6041), std::string("-0.60"));
    // A hair off, where a third figure rounds to the mark too: what is written stays on its side.
    CHECK_EQ(rep::Points(-0.59996), std::string("-0.599"));
    CHECK_EQ(rep::Points(0.59996), std::string("0.599"));
    CHECK_EQ(rep::Points(-0.60001), std::string("-0.60"));
    CHECK_EQ(rep::Points(0.60001), std::string("0.60"));
    CHECK_EQ(rep::Signed(0.1381), std::string("+0.14"));
    CHECK_EQ(rep::Signed(1.5), std::string("+1.50"));
    CHECK_EQ(rep::Signed(0.0120), std::string("+0.012"));
    CHECK_EQ(rep::Signed(-0.0037), std::string("-0.0037"));
    CHECK_EQ(rep::Signed(0.0999), std::string("+0.10"));
    CHECK_EQ(rep::SignedShort(0.0), std::string());
    CHECK_EQ(rep::SignedShort(-0.12), std::string("-0.12"));
    CHECK_EQ(rep::SignedShort(0.0135), std::string("+0.01"));
    CHECK_EQ(rep::SignedShort(0.0042), std::string("+0.004"));
    CHECK_EQ(rep::SignedShort(0.0003), std::string("+0.0003"));
    CHECK_EQ(rep::TimeText(18600.0), std::string("5 h 10 min"));
    CHECK_EQ(rep::TimeText(900.0), std::string("15 min"));
}

// --- the list ------------------------------------------------------------------------------------------
TEST(rep_list_has_every_faction_the_save_lists)
{
    const Player player = In("log-last.fl");
    const tv::data::History history = Evening({"log-1.fl", "log-2.fl", "log-3.fl", "log-last.fl"});
    std::vector<rep::Row> rows = rep::MakeRows(Mini(), Names(), player.pilot, &history, -1, "", rep::SortBy::Standing, false);
    CHECK_EQ(rows.size(), size_t(2));
    if (rows.size() != 2)
        return;
    CHECK_EQ(rows[0].name, std::string("Alpha Navy"));
    CHECK_NEAR(rows[0].standing, -0.7, 1e-9);
    CHECK(rows[0].attitude == fl::Attitude::Hostile && rows[0].listed);
    // The save before is log-2: the one after it was gone back on.
    CHECK(rows[0].since.known);
    CHECK_NEAR(rows[0].since.change, -0.18, 1e-9);
    CHECK_EQ(rows[0].since.before, 1);
    CHECK_EQ(rows[1].name, std::string("Alpha Police"));
    CHECK_NEAR(rows[1].since.change, 0.1, 1e-9);

    rows = rep::MakeRows(Mini(), Names(), player.pilot, &history, -1, "", rep::SortBy::Change, true);
    CHECK_EQ(rows[0].name, std::string("Alpha Police"));
    rows = rep::MakeRows(Mini(), Names(), player.pilot, &history, -1, "", rep::SortBy::Name, true);
    CHECK_EQ(rows[0].name, std::string("Alpha Police"));
    rows = rep::MakeRows(Mini(), Names(), player.pilot, &history, -1, "NAV", rep::SortBy::Name, false);
    CHECK_EQ(rows.size(), size_t(1));
    CHECK(rep::MakeRows(Mini(), Names(), player.pilot, &history, -1, "nobody", rep::SortBy::Name, false).empty());
}

TEST(rep_list_shows_the_picked_one_even_if_the_save_leaves_it_out)
{
    const Player player = In("log-last.fl");
    std::vector<rep::Row> rows = rep::MakeRows(Mini(), Names(), player.pilot, nullptr, Faction("fc_b_grp"), "", rep::SortBy::Standing, false);
    CHECK_EQ(rows.size(), size_t(3));
    if (rows.size() != 3)
        return;
    CHECK_EQ(rows[1].name, std::string("Bandits"));
    CHECK(!rows[1].listed && rows[1].standing == 0.0 && !rows[1].since.known);
    CHECK(!rows[0].since.known);  // no history: nothing to compare with
    rows = rep::MakeRows(Mini(), Names(), player.pilot, nullptr, Faction("fc_b_grp"), "alpha", rep::SortBy::Standing, false);
    CHECK_EQ(rows.size(), size_t(2));  // what is typed counts for it too
}

// The campaign's copies of factions, which the game leaves out of its own list of them: DATA\storyfactions.ini.
TEST(rep_list_leaves_out_the_storys_factions_as_the_game_does)
{
    namespace fs = std::filesystem;
    const fs::path folder = MiniInstall() / "scratch" / "story-factions";
    std::error_code ec;
    fs::remove_all(folder, ec);
    fs::create_directories(folder, ec);
    fs::copy(MiniInstall() / "DATA", folder / "DATA", fs::copy_options::recursive, ec);
    fs::copy(MiniExe(), folder / "EXE", fs::copy_options::recursive, ec);
    std::ofstream(folder / "DATA" / "storyfactions.ini", std::ios::binary) << "[StoryFactions]\r\nLI_P_grp ; the police\r\nfc_b_grp\r\n";
    fl::Index index;
    std::string error;
    CHECK(fl::BuildIndex(folder / "EXE", &index, &error));
    const Player player = In("log-last.fl");
    const int police = Faction("li_p_grp");
    const auto rows = [&](const fl::Index& of, int picked) {
        std::string all;
        for (const rep::Row& row : rep::MakeRows(of, rep::NamesApart(of), player.pilot, nullptr, picked, "", rep::SortBy::Name, false))
            all += row.name + ";";
        return all;
    };
    CHECK_EQ(rows(index, -1), std::string("Alpha Navy;"));
    CHECK_EQ(rows(index, police), std::string("Alpha Navy;Alpha Police;"));  // who picks it elsewhere finds it here
    CHECK_EQ(rows(Mini(), -1), std::string("Alpha Navy;Alpha Police;"));     // without the file nobody is left out
    // Its page and everything that reasons about it stay as they are.
    CHECK_EQ(rep::MakePage(index, MiniRules(), rep::NamesApart(index), player.pilot, &player.known, police).name, std::string("Alpha Police"));
    CHECK_EQ(index.factions.factions.size(), Mini().factions.factions.size());
    CHECK(index.factions.factions[static_cast<size_t>(police)].story && !index.factions.factions[static_cast<size_t>(Faction("li_n_grp"))].story);
    CHECK(!Mini().factions.factions[static_cast<size_t>(police)].story);
    CHECK_EQ(index.factions.warnings.size(), Mini().factions.warnings.size());
}

TEST(rep_a_save_of_the_same_moment_is_not_the_save_before)
{
    // One more at the end of the line, in which nothing has changed. Put there by hand: what becomes of two
    // saves so close together when the line is made is not this page's affair.
    tv::data::History history = Evening({"log-1.fl", "log-2.fl", "log-last.fl"});
    CHECK_EQ(history.line.size(), size_t(3));
    if (history.line.size() != 3)
        return;
    history.moments.push_back(history.moments[static_cast<size_t>(history.line.back())]);
    history.line.push_back(static_cast<int>(history.moments.size()) - 1);
    for (std::vector<double>& standing : history.standing)
        if (!standing.empty())
            standing.push_back(standing.back());

    history.moments.back().secondsPlayed += 20.0;  // saved by hand, right after the game saved by itself
    rep::Since since = rep::SinceTheSaveBefore(&history, Faction("li_n_grp"));
    CHECK(since.known);
    CHECK_NEAR(since.change, -0.18, 1e-9);

    history.moments.back().secondsPlayed += 3600.0;  // an hour later it is another moment
    since = rep::SinceTheSaveBefore(&history, Faction("li_n_grp"));
    CHECK(since.known);
    CHECK_NEAR(since.change, 0.0, 1e-9);
}

TEST(rep_one_save_has_none_before_it)
{
    const tv::data::History history = Evening({"log-1.fl"});
    CHECK(!rep::SinceTheSaveBefore(&history, Faction("li_n_grp")).known);
    CHECK(!rep::SinceTheSaveBefore(nullptr, Faction("li_n_grp")).known);
    CHECK(!rep::SinceTheSaveBefore(&history, -1).known);
}

// --- what matters now ------------------------------------------------------------------------------------
TEST(rep_stakes_in_a_sentence_each)
{
    // Planet Alpha, 30 gold aboard, the Navy at -0.52: near hostile, and it trades in gold.
    std::vector<std::string> texts = Stakes(In("log-2.fl"));
    CHECK_EQ(texts.size(), size_t(1));
    if (!texts.empty())
        CHECK_EQ(texts[0], std::string("Alpha Navy (-0.52): destroy 3 more of their ships, by estimate, and they shut you out of Planet Alpha, where your Gold is traded."));

    texts = Stakes(In("log-3.fl"));  // Beta Station, still with the gold
    CHECK_EQ(texts.size(), size_t(2));
    if (texts.size() == 2) {
        CHECK_EQ(texts[0], std::string("Alpha Navy (-0.58): destroy one more of their ships, by estimate, and they shut you out of Planet Alpha, where your Gold is traded."));
        CHECK_EQ(texts[1], std::string("Alpha Police (0.50): neutral, and they trade in your Gold at Beta Station."));
    }

    CHECK(Stakes(In("log-last.fl")).empty());  // nothing in the hold, nobody near the edge
}

TEST(rep_stakes_of_every_kind)
{
    const Player player = In("log-3.fl");
    const int alpha = Mini().universe.FindBase("Aa01_01_Base"), beta = Mini().universe.FindBase("Bb01_01_Base"), gold = Mini().goods.FindGood("commodity_gold");
    const int water = Mini().goods.FindGood("commodity_water");
    fl::Stake stake;
    stake.faction = Faction("li_n_grp");
    stake.standing = -0.7;
    stake.attitude = fl::Attitude::Hostile;
    stake.shipsToHostile = 0;
    stake.bases = stake.markets = {alpha};
    stake.goods = {gold, water};
    CHECK_EQ(rep::StakeText(Mini(), Names(), stake, player.pilot), std::string("Alpha Navy (-0.70): hostile, so you cannot dock at Planet Alpha to trade your Gold and Water."));
    fl::Situation there = player.pilot;
    there.base = alpha;
    CHECK_EQ(rep::StakeText(Mini(), Names(), stake, there), std::string("Alpha Navy (-0.70): hostile, and they trade in your Gold and Water at Planet Alpha, where you are docked."));

    stake.standing = -0.3;
    stake.attitude = fl::Attitude::Neutral;
    stake.nearHostile = true;
    stake.shipsToHostile = -1;
    stake.bases = {alpha, beta};
    stake.markets.clear();
    stake.goods.clear();
    CHECK_EQ(rep::StakeText(Mini(), Names(), stake, player.pilot), std::string("Alpha Navy (-0.30): close to hostile, and then they shut you out of Planet Alpha and Beta Station."));
    stake.bases = {alpha, beta, alpha, beta};
    stake.shipsToHostile = 10;
    CHECK_EQ(rep::StakeText(Mini(), Names(), stake, player.pilot),
             std::string("Alpha Navy (-0.30): destroy 10 more of their ships, by estimate, and they shut you out of Planet Alpha and 3 other bases you know."));
}

// --- the ways ---------------------------------------------------------------------------------------------
TEST(rep_a_bribe_the_pilot_can_pay)
{
    const rep::Page page = PageOf(In("log-now.fl"), "fc_b_grp");
    CHECK_EQ(page.name, std::string("Bandits"));
    CHECK(!page.listed && page.attitude == fl::Attitude::Neutral);
    CHECK_EQ(page.verdict, std::string());
    CHECK(page.bribe.state == State::Open);
    CHECK_EQ(page.bribe.title, std::string("Bribe"));
    CHECK_EQ(page.bribe.gain, std::string("+0.60"));
    CHECK_EQ(page.bribe.text, std::string("About 9,000 credits. Makes them friendly (0.60)."));
    const rep::Place& place = First(page.bribe);
    CHECK_EQ(place.name, std::string("Beta Station"));
    CHECK_EQ(place.where, std::string("Beta"));
    CHECK_EQ(place.distance, std::string("you are here"));
    CHECK_EQ(place.who, std::string("Ask Old Ferrin in the bar, who is always there."));
    CHECK(place.first.empty());
    CHECK(page.jobs.state == State::Closed);
    CHECK_EQ(page.jobs.text, std::string("They have no jobs to give."));
}

TEST(rep_a_bribe_that_costs_too_much)
{
    const rep::Page page = PageOf(In("log-now.fl"), "fc_a_grp");
    CHECK(page.bribe.state == State::Blocked);
    CHECK_EQ(page.bribe.text, std::string("About 120,000 credits. Makes them friendly (0.60)."));
    CHECK_EQ(FirstHurdle(page.bribe), std::string("First: 107,655 more credits (you have 12,345)."));
}

TEST(rep_a_bribe_never_stops_the_law_from_scanning)
{
    const std::string scans = "The law still scans your hold.";
    const auto tells = [&scans](const rep::Way& way) { return way.text.find(scans) != std::string::npos; };
    Player player = In("log-now.fl");
    player.pilot.standing["li_p_grp"] = 0.0;
    rep::Page page = PageOf(player, "li_p_grp");
    CHECK(page.bribe.state != State::Closed && tells(page.bribe));  // in the line that is in sight while the way is folded
    for (const std::string& note : page.bribe.notes)
        CHECK(note.find("scan") == std::string::npos);  // and not a second time
    // Whoever is paid: the standing it is for may be a lawful faction's too.
    int round = 0;
    page = PageOf(player, "li_n_grp");
    for (const rep::Way& way : page.detours)
        if (way.kind == fl::WayKind::Bribe && way.state != State::Closed) {
            ++round;
            CHECK(tells(way));
        }
    std::printf("    ways round to the Navy by a bribe: %d\n", round);
    // Those outside the law are another matter: above 0.20 they leave a pilot alone.
    CHECK(!tells(PageOf(player, "fc_b_grp").bribe));
}

TEST(rep_a_bribe_nobody_has_found_yet)
{
    const rep::Page page = PageOf(In("log-now.fl"), "gd_z_grp");
    CHECK(page.bribe.state == State::Closed && page.bribe.places.empty() && page.bribe.gain.empty());
    CHECK_EQ(page.bribe.text, std::string("Sold at one base, which you have not found yet."));
    CHECK(page.fights.size() == 1 && First(page.fights).state == State::Closed);
    CHECK_EQ(First(page.fights).text, std::string("There is nobody whose ships they would thank you for destroying."));
    CHECK(First(page.detours).state == State::Blocked);  // the Navy's jobs, which the Navy does not give to an enemy
    CHECK_EQ(First(page.detours).title, std::string("Jobs from Alpha Navy"));
    CHECK_EQ(page.verdict, std::string("Nothing you can do right now; below is what has to come first."));
}

TEST(rep_no_way_at_all)
{
    Player player = In("log-now.fl");
    rep::Page page = PageOf(player, "fc_uk_grp");  // in no file but the list of factions
    CHECK(page.bribe.state == State::Closed && page.jobs.state == State::Closed && page.detours.empty());
    CHECK_EQ(page.verdict, std::string("By the game's files there is no way to raise it."));

    // A pilot who has been nowhere: there are ways, and none is known.
    player.known = fl::Known();
    player.known.systems.assign(Mini().universe.systems.size(), 0);
    player.known.bases.assign(Mini().universe.bases.size(), 0);
    player.pilot.base = player.pilot.system = -1;
    page = PageOf(player, "fc_b_grp");
    CHECK(page.bribe.places.empty());
    CHECK_EQ(page.bribe.text, std::string("Sold at one base, which you have not found yet."));
    CHECK_EQ(page.verdict, std::string("You know of no way to raise it yet."));
}

TEST(rep_a_visitor_may_not_be_there)
{
    const rep::Page page = PageOf(In("log-last.fl"), "gd_z_grp");  // now they have been to Gamma Outpost
    CHECK_EQ(First(page.bribe).who, std::string("Ask Nell Roe (Bandits) in the bar."));
    CHECK(page.bribe.state == State::Blocked);
    CHECK_EQ(FirstHurdle(page.bribe), std::string("First: 4,200 more credits (you have 25,800)."));
    const std::string comesAndGoes = "Visitors come and go: they may not be in the bar every time.";
    CHECK_EQ(std::count(page.bribe.notes.begin(), page.bribe.notes.end(), comesAndGoes), 1);
    const rep::Page bandits = PageOf(In("log-last.fl"), "fc_b_grp");  // from Old Ferrin, who does not
    CHECK_EQ(std::count(bandits.bribe.notes.begin(), bandits.bribe.notes.end(), comesAndGoes), 0);
}

TEST(rep_jobs_and_the_way_round)
{
    const rep::Page page = PageOf(In("log-now.fl"), "li_n_grp");  // docked at Beta Station; the Navy at -0.70
    CHECK(page.bribe.state == State::Closed);
    CHECK_EQ(page.bribe.text, std::string("Nobody sells a bribe for them."));
    CHECK(page.jobs.state == State::Blocked);
    CHECK_EQ(page.jobs.title, std::string("Jobs from them"));
    CHECK_EQ(page.jobs.gain, std::string("+0.10 each"));
    CHECK_EQ(page.jobs.text, std::string("About 2 jobs until no longer hostile, 13 until friendly."));
    CHECK_EQ(First(page.jobs).distance, std::string("1 jump"));
    // Docking takes -0.60 and a job -0.20, both from the Navy: the higher one says it all.
    CHECK_EQ(First(page.jobs).first.size(), size_t(1));
    CHECK_EQ(FirstHurdle(page.jobs), std::string("First: better than -0.20 with them (now -0.70)."));
    CHECK_EQ(First(page.jobs).first[0].faction, -1);  // it is the page's own faction: nowhere to send the pilot

    const rep::Way& round = First(page.detours);
    CHECK(round.state == State::Open);
    CHECK_EQ(round.title, std::string("Jobs from Alpha Police"));
    CHECK_EQ(round.gain, std::string("+0.040 each"));
    CHECK_EQ(round.text, std::string("About 3 jobs until no longer hostile, 33 until friendly."));
    CHECK_EQ(First(round).who, std::string("On the job board, when any of theirs are up."));

    const rep::Way& fight = First(page.fights);
    CHECK_EQ(fight.title, std::string("Fight Bandits"));
    CHECK_EQ(fight.gain, std::string("+0.0040 each"));
    CHECK_EQ(fight.text, std::string("About 26 ships until no longer hostile, 325 until friendly."));
    CHECK_EQ(fight.caution, std::string("Each ship costs you 0.010 with them."));
    // Those who shoot at the pilot anyway: said to whoever unfolds it.
    const rep::Page bandits = PageOf(In("log-now.fl"), "fc_b_grp");
    CHECK_EQ(First(bandits.fights).title, std::string("Fight Alpha Navy"));
    CHECK(First(bandits.fights).caution.empty());
    CHECK(First(bandits.fights).notes == std::vector<std::string>({"They are hostile to you already."}));
}

// One is as much of an estimate as twelve.
TEST(rep_one_job_is_about_one_job)
{
    Player player = In("log-now.fl");
    player.pilot.standing["li_n_grp"] = 0.55;
    CHECK_EQ(PageOf(player, "li_n_grp").jobs.text, std::string("About one job until friendly."));
    player.pilot.standing["li_n_grp"] = -0.63;
    CHECK_EQ(PageOf(player, "li_n_grp").jobs.text, std::string("About one job until no longer hostile, 13 until friendly."));
}

TEST(rep_what_is_not_needed_says_so)
{
    const rep::Page page = PageOf(In("log-now.fl"), "li_p_grp");  // at 0.65
    CHECK(page.bribe.state == State::Closed && page.bribe.gain.empty());
    CHECK_EQ(page.bribe.text, std::string("Not needed: a bribe lifts a standing to 0.60, and you are past that."));
    CHECK_EQ(page.jobs.text, std::string("They are friendly already; every job adds a little."));
}

TEST(rep_past_the_limit_says_what_each_is_worth)
{
    // The story has set the Navy to -1. One job for the Police brings that to -0.90, the limit of what deeds
    // can do, and only the ones after it add 0.04 each. (From -0.70 it is 3 jobs: see the test before.)
    Player player = In("log-now.fl");
    player.pilot.standing["li_n_grp"] = -1.0;
    const rep::Page page = PageOf(player, "li_n_grp");
    CHECK_EQ(page.jobs.gain, std::string("+0.10 each"));
    CHECK_EQ(page.jobs.text, std::string("About 5 jobs until no longer hostile, 16 until friendly."));
    const rep::Way& round = First(page.detours);
    CHECK_EQ(round.gain, std::string("+0.040 each"));
    CHECK_EQ(round.text, std::string("About 9 jobs until no longer hostile, 39 until friendly."));
    const rep::Way& fight = First(page.fights);
    CHECK_EQ(fight.gain, std::string("+0.0040 each"));
    CHECK_EQ(fight.text, std::string("About 77 ships until no longer hostile, 376 until friendly."));
    CHECK_EQ(fight.caution, std::string("Each ship costs you 0.010 with them."));
}

TEST(rep_a_bribe_round_for_one_past_the_limit_says_what_it_is_worth)
{
    int seen = 0;
    for (const fl::Faction& asked : Mini().factions.factions) {
        Player player = In("log-now.fl");
        player.pilot.money = 1e9;
        for (const fl::Faction& faction : Mini().factions.factions)
            player.pilot.standing[fl::ToLower(faction.nickname)] = &faction == &asked ? -1.0 : 0.5;
        for (const rep::Way& way : PageOf(player, asked.nickname.c_str()).detours) {
            if (way.kind != fl::WayKind::Bribe || way.text.find(" to -0.90, still hostile.") == std::string::npos)
                continue;
            ++seen;
            CHECK(way.text.find("Any first deed does that; after one, this bribe is worth " + way.gain + ".") != std::string::npos);
        }
    }
    CHECK(seen > 0);
}

TEST(rep_as_good_as_it_gets)
{
    Player player = In("log-now.fl");
    player.pilot.standing["li_p_grp"] = 0.9;
    const rep::Page page = PageOf(player, "li_p_grp");
    CHECK_EQ(page.verdict, std::string("As good as it gets: nothing you do lifts a standing past 0.90."));
    player.pilot.standing["li_p_grp"] = 1.0;  // the story can
    CHECK_EQ(PageOf(player, "li_p_grp").verdict, std::string("As good as it gets: nothing you do lifts a standing past 0.90. The next thing you do that moves it brings it back down to that."));
    CHECK(page.jobs.state == State::Closed);
    CHECK_EQ(page.jobs.text, std::string("Not needed: their jobs cannot lift it any further."));
    CHECK(page.detours.empty());
}

TEST(rep_every_hurdle_in_words)
{
    // With somebody else, the hurdle leads to that faction's own page.
    Player player = In("log-now.fl");
    player.pilot.base = -1;                       // in space, so that docking counts
    player.pilot.standing["li_p_grp"] = -0.603;   // Beta Station refuses, by a hair
    rep::Page page = PageOf(player, "fc_b_grp");
    CHECK_EQ(FirstHurdle(page.bribe), std::string("First: better than -0.60 with Alpha Police to dock there (now -0.603)."));
    CHECK_EQ(First(page.bribe).first[0].faction, Faction("li_p_grp"));

    player = In("log-last.fl");
    player.pilot.standing["fc_b_grp"] = -0.3;     // the visitor at Gamma Outpost is one of the Bandits
    page = PageOf(player, "gd_z_grp");
    bool seller = false;
    for (const rep::Hurdle& hurdle : First(page.bribe).first)
        seller = seller || (hurdle.text.find("0.00 or better with Bandits, whose visitor sells it (now -0.30).") != std::string::npos && hurdle.faction == Faction("fc_b_grp"));
    CHECK(seller);

    // A mission of the story under way: no jobs, and ships do not count.
    player = In("log-now.fl");
    player.pilot.mission = "Mission_02";
    player.pilot.missionNum = fl::StoryPoint("Mission_02_accepted");
    page = PageOf(player, "li_p_grp");
    CHECK_EQ(FirstHurdle(page.jobs), std::string("First: finish the story mission you have accepted; until then nobody gives you a job."));
    CHECK_EQ(FirstHurdle(First(page.fights)), std::string("First: finish the story mission you have accepted; until then no ship you destroy counts."));
    CHECK_EQ(page.verdict, std::string("Nothing you can do right now; below is what has to come first."));

    // A station the story has closed.
    player = In("log-now.fl");
    player.pilot.base = -1;
    player.pilot.closedBases.assign(Mini().universe.bases.size(), 0);
    CHECK(PageOf(player, "fc_b_grp").bribe.state == State::Open);
    player.pilot.closedBases[static_cast<size_t>(Mini().universe.FindBase("Bb01_01_Base"))] = 1;
    page = PageOf(player, "fc_b_grp");
    CHECK(page.bribe.state == State::Blocked);
    CHECK_EQ(FirstHurdle(page.bribe), std::string("First: wait; it is closed by the story for now."));
}

TEST(rep_side_effects_say_where_they_lead)
{
    Player player = In("log-now.fl");
    player.pilot.money = 1e6;
    player.pilot.standing["fc_a_grp"] = 0.0;
    player.pilot.standing["li_p_grp"] = -0.55;
    // A bribe for the Bandits: +0.6, half of it against the Police, who turn hostile.
    const rep::Page page = PageOf(player, "fc_b_grp");
    CHECK(!page.bribe.effects.empty());
    if (page.bribe.effects.empty())
        return;
    const rep::Effect& police = page.bribe.effects[0];
    CHECK_EQ(police.name, std::string("Alpha Police"));
    CHECK_EQ(police.change, std::string("-0.30"));
    CHECK_EQ(police.after, std::string("-0.85 hostile"));
    CHECK(police.attitude == fl::Attitude::Hostile);
    CHECK_EQ(page.bribe.caution, std::string("Makes Alpha Police hostile."));
}

TEST(rep_rules_that_could_not_be_read)
{
    CHECK(rep::Usable(MiniRules()));
    fl::RepRules none;
    none.effects.resize(Mini().factions.factions.size());
    CHECK(!rep::Usable(none));
}

// --- the chart ------------------------------------------------------------------------------------------------
TEST(rep_chart_runs_from_minus_one_to_one)
{
    const tv::data::History history = Evening({"log-1.fl", "log-2.fl", "log-3.fl", "log-last.fl"});
    const fl::DrawBox area{10.0f, 0.0f, 110.0f, 200.0f};
    const rep::Chart chart = rep::MakeChart(history, Faction("li_n_grp"), area, 5);
    CHECK_EQ(chart.points.size(), size_t(3));  // log-3 was gone back on
    if (chart.points.size() != 3)
        return;
    CHECK_NEAR(chart.friendly, 40.0, 0.01);
    CHECK_NEAR(chart.zero, 100.0, 0.01);
    CHECK_NEAR(chart.hostile, 160.0, 0.01);
    CHECK_NEAR(chart.points[0].y, 140.0, 0.01);  // -0.40
    CHECK_NEAR(chart.points[2].y, 170.0, 0.01);  // -0.70
    CHECK_NEAR(chart.points[2].x, 110.0, 0.01);
    CHECK_NEAR(chart.points[0].x, 10.0 + 100.0 * 900.0 / 18600.0, 0.01);
    CHECK_EQ(chart.seconds, 18600.0);
    CHECK(chart.secondsStep > 0.0);
    CHECK(rep::MakeChart(tv::data::History(), Faction("li_n_grp"), area, 5).points.empty());
    CHECK(rep::MakeChart(history, -1, area, 5).points.empty());
}

TEST(rep_chart_names_stand_where_the_line_is_not)
{
    const fl::DrawBox plot{0.0f, 0.0f, 300.0f, 100.0f};
    rep::Chart chart;
    CHECK_NEAR(rep::RoomForName(chart, plot, 50.0f, 0.0f, 20.0f, 5.0f), 5.0, 0.01);  // nothing in the way: at the left
    chart.points = {{0.0f, 10.0f}, {100.0f, 10.0f}, {150.0f, 90.0f}, {300.0f, 90.0f}};
    CHECK_NEAR(rep::RoomForName(chart, plot, 50.0f, 0.0f, 20.0f, 5.0f), 245.0, 0.01);  // at the right
    CHECK_NEAR(rep::RoomForName(chart, plot, 50.0f, 80.0f, 100.0f, 5.0f), 5.0, 0.01);
    chart.points = {{0.0f, 10.0f}, {60.0f, 10.0f}, {90.0f, 90.0f}, {210.0f, 90.0f}, {240.0f, 10.0f}, {300.0f, 10.0f}};
    CHECK_NEAR(rep::RoomForName(chart, plot, 50.0f, 0.0f, 20.0f, 5.0f), 125.0, 0.01);  // in the middle
    chart.points = {{0.0f, 10.0f}, {300.0f, 12.0f}};
    CHECK(rep::RoomForName(chart, plot, 50.0f, 0.0f, 20.0f, 5.0f) < 0.0f);  // nowhere: the line runs through all of it
    chart.points = {{20.0f, 10.0f}};  // one save alone
    CHECK_NEAR(rep::RoomForName(chart, plot, 50.0f, 0.0f, 20.0f, 5.0f), 245.0, 0.01);
}

// --- a real install ----------------------------------------------------------------------------------------------
TEST(full_reputation_page_for_every_faction)
{
    const fl::Index* index = fulldata::Install();
    if (index == nullptr) return;
    std::filesystem::path folder;
    if (!fulldata::Saves(&folder)) return;
    std::vector<fl::CareerEntry> career = fl::ReadCareer(folder, nullptr);
    CHECK(!career.empty());
    if (career.empty()) return;
    const auto newest = std::max_element(career.begin(), career.end(), [](const fl::CareerEntry& a, const fl::CareerEntry& b) { return a.written < b.written; });
    const fl::Situation pilot = fl::MakeSituation(*index, newest->pilot);
    fl::Visited visited;
    std::string error;
    CHECK(fl::LoadVisited(folder / newest->fileName, &visited, &error));
    const fl::Known known = fl::MakeKnown(index->universe, visited);
    fl::RepRules rules;
    fl::LoadRepRules(index->files.dataDir, index->factions, index->universe, &rules);

    const std::vector<std::string> names = rep::NamesApart(*index);
    std::vector<std::string> sorted = names;
    std::sort(sorted.begin(), sorted.end());
    CHECK(std::unique(sorted.begin(), sorted.end()) == sorted.end());  // no two alike

    const std::vector<rep::Row> rows = rep::MakeRows(*index, names, pilot, nullptr, -1, "", rep::SortBy::Standing, false);
    CHECK(rows.size() > 40);
    // Whom the install's own list keeps off the game's screen is not among them, everyone else with a name is.
    fl::IniFile story;
    std::set<std::string> hidden;
    if (fl::LoadIni(index->files.dataDir / "storyfactions.ini", &story, &error) && !story.sections.empty())
        for (const fl::IniEntry& entry : story.sections[0].entries)
            hidden.insert(fl::ToLower(entry.key));
    std::string left;
    size_t expected = 0;
    for (size_t f = 0; f < names.size(); ++f) {
        const std::string nickname = fl::ToLower(index->factions.factions[f].nickname);
        const bool named = pilot.standing.count(nickname) != 0 && !index->factionNames[f].empty();
        expected += named && hidden.count(nickname) == 0;
        if (named && hidden.count(nickname) != 0)
            left += (left.empty() ? "" : ", ") + names[f] + " (" + nickname + ")";
    }
    std::printf("    %zu factions in the list; left out as the game does: %s\n", rows.size(), left.empty() ? "nobody" : left.c_str());
    CHECK_EQ(rows.size(), expected);
    for (const rep::Row& row : rows)
        CHECK(hidden.count(fl::ToLower(index->factions.factions[static_cast<size_t>(row.faction)].nickname)) == 0);
    for (const fl::Stake& stake : fl::FactionsAtStake(*index, rules, pilot, &known))
        std::printf("    at stake: %s\n", rep::StakeText(*index, names, stake, pilot).c_str());
    const char* const states[] = {"open", "blocked", "-"};
    for (const rep::Row& row : rows) {
        for (const fl::Known* only : {&known, static_cast<const fl::Known*>(nullptr)}) {
            const rep::Page page = rep::MakePage(*index, rules, names, pilot, only, row.faction);
            CHECK_EQ(page.faction, row.faction);
            std::vector<const rep::Way*> ways = {&page.bribe, &page.jobs};
            for (const rep::Way& way : page.fights) ways.push_back(&way);
            for (const rep::Way& way : page.detours) ways.push_back(&way);
            for (const rep::Way* way : ways) {
                CHECK(!way->title.empty() && !way->text.empty());
                CHECK_EQ(way->state == State::Closed, way->places.empty());
                for (const rep::Place& place : way->places) {
                    CHECK(!place.name.empty());
                    CHECK(place.who.find('\n') == std::string::npos);  // some people's names are on two lines, their faction first
                    if (way->state == State::Open && &place == &way->places[0]) CHECK(place.first.empty());
                    if (way->state == State::Blocked) CHECK(!place.first.empty());
                }
            }
            if (only != nullptr)
                std::printf("    %-34s %s  bribe %s, jobs %s, fights %zu+%d (first %s), round %zu+%d; %s\n", row.name.c_str(), rep::Points(row.standing).c_str(),
                            states[static_cast<int>(page.bribe.state)], states[static_cast<int>(page.jobs.state)], page.fights.size(), page.moreFights,
                            states[static_cast<int>(First(page.fights).state)], page.detours.size(), page.moreDetours, page.verdict.c_str());
        }
    }
}
