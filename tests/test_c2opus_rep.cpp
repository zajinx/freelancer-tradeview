// Check of the fixes of part 2 by c2-opus: standing, closed stations, the ends of the scale, what cannot be
// read. Each asks in another way than the reviewers' tests and the fixer's do.
#include "testing.h"
#include "fixtures/smuggle/install.h"
#include "fulldata.h"

#include "fldata/contraband.h"
#include "fldata/exposure.h"
#include "fldata/ini_reader.h"
#include "fldata/pilot.h"
#include "fldata/repplan.h"
#include "fldata/reprules.h"
#include "fldata/routes.h"
#include "fldata/savegame.h"
#include "fldata/smuggle.h"
#include "ui/black_market_model.h"
#include "ui/reputation_view.h"

#include <algorithm>
#include <chrono>
#include <cmath>
#include <cstdio>
#include <map>
#include <set>
#include <string>
#include <vector>

namespace {

namespace sm = tv::ui::smuggling;
namespace rep = tv::ui::rep;

const fl::PatrolMap& Patrols(const fl::Index& index)
{
    static fl::PatrolMap map;
    static bool read = false;
    if (!read) fl::LoadPatrols(index, &map);
    read = true;
    return map;
}
const fl::RepRules& Rules(const fl::Index& index)
{
    static fl::RepRules rules;
    static bool read = false;
    if (!read) fl::LoadRepRules(index.files.dataDir, index.factions, index.universe, &rules);
    read = true;
    return rules;
}
fl::Situation Pilot(const fl::Index& index, double everyone)
{
    fl::Situation pilot;
    pilot.closedJumps.assign(index.universe.jumps.size(), 0);
    pilot.closedBases.assign(index.universe.bases.size(), 0);
    for (const fl::Faction& f : index.factions.factions) pilot.standing[fl::ToLower(f.nickname)] = everyone;
    pilot.hold = 100;
    pilot.money = 1e8;
    pilot.rank = 40;
    pilot.system = 0;
    return pilot;
}
void DockAt(const fl::Index& index, int base, fl::Situation* pilot)
{
    pilot->base = base;
    pilot->system = index.universe.bases[static_cast<size_t>(base)].system;
}
std::string All(const std::vector<sm::Phrase>& words)
{
    std::string s;
    for (const sm::Phrase& p : words) s += p.text + " ";
    return s;
}
std::set<int> MarketsOf(const fl::Index& index)
{
    std::set<int> bases;
    for (const fl::Contraband& one : fl::FindContraband(index, fl::TradeRules()))
        for (const fl::Dealer& d : one.buyers) bases.insert(d.base);
    return bases;
}

}  // namespace

// A run that begins elsewhere comes to its last base from outside, whatever is in the hold now: so docked
// at a base that will not let the pilot in again, no such run is open, with one unit aboard no more than
// with none.
TEST(c2opus_one_unit_aboard_does_not_open_a_base_for_the_next_load)
{
    const fl::Index* const index = fulldata::Install();
    if (index == nullptr) return;
    int docked = 0, without = 0, with = 0, silent = 0, best = 0;
    std::string first;
    for (const bool story : {false, true})
        for (const int base : MarketsOf(*index)) {
            fl::Situation pilot = Pilot(*index, 0.3);
            const int owner = index->baseOwner[static_cast<size_t>(base)];
            if (owner < 0) continue;
            if (story) pilot.closedBases[static_cast<size_t>(base)] = 1;
            else pilot.standing[fl::ToLower(index->factions.factions[static_cast<size_t>(owner)].nickname)] = -0.7;
            DockAt(*index, base, &pilot);
            ++docked;
            for (const bool aboard : {false, true}) {
                pilot.cargo.clear();
                if (aboard)
                    for (const fl::Contraband& one : fl::FindContraband(*index, fl::TradeRules())) pilot.cargo.push_back({one.good, 1});
                const sm::Asker asker = sm::MakeAsker(*index, &Patrols(*index), nullptr, &pilot);
                const sm::Offers offers = sm::FindOffers(asker);
                for (size_t i = 0; i < offers.open.size(); ++i) {
                    const fl::RunOffer& run = offers.open[i];
                    if (run.run.sellBase != base) continue;
                    ++(aboard ? with : without);
                    best += i == 0;
                    const std::string words = All(sm::RunWords(asker, run));
                    if (words.find("once you have left") == std::string::npos) ++silent;
                    if (first.empty())
                        first = std::string(story ? "closed by the story: " : "hostile: ") + index->baseNames[static_cast<size_t>(run.run.buyBase)] + " > " + index->baseNames[static_cast<size_t>(base)] + ", place " +
                                std::to_string(i + 1) + " of the open runs: " + words;
                }
            }
        }
    std::printf("    docked at %d bases that will not let the pilot in again: runs that end there listed as open: %d with an empty hold, %d with one unit aboard (%d of them the best run, %d without a word)\n      %s\n",
                docked, without, with, best, silent, first.c_str());
    CHECK_EQ(without, 0);
    CHECK_EQ(with, 0);
}

// The counts "until no longer hostile" and "until friendly", and the ships until hostile, against doing it one by
// one by the rule itself: add, then hold to the limits; hostile at the mark, friendly at the mark.
TEST(c2opus_counts_at_the_ends_of_the_scale_done_one_by_one)
{
    const fl::Index* const index = fulldata::Install();
    if (index == nullptr) return;
    const fl::RepRules& rules = Rules(*index);
    const int factions = static_cast<int>(index->factions.factions.size());
    const double starts[] = {-1.0, -0.95, -0.91, -0.905, -0.9, -0.899, -0.65, -0.6, -0.599999, -0.59, 0.0, 0.59, 0.599999, 0.6, 0.9, 0.901, 0.91, 1.0};
    int asked = 0, off = 0, gains = 0, ships = 0, shipsOff = 0;
    std::string first;
    const auto clamp = [](double v) { return v < -0.9 ? -0.9 : v > 0.9 ? 0.9 : v; };
    const auto count = [&](double from, double step, bool friendly) {
        double s = from;
        for (int n = 0; n < 100000; ++n) {
            if (friendly ? s >= 0.6 - 1e-9 : s > -0.6 + 1e-9) return n;
            const double next = clamp(s + step);
            if (step <= 0.0 || (n > 0 && next == s)) return -1;
            s = next;
        }
        return -1;
    };
    for (const double start : starts) {
        fl::Situation pilot = Pilot(*index, start);
        for (int faction = 0; faction < factions; ++faction) {
            fl::RepQuery query;
            query.faction = faction;
            query.pilot = &pilot;
            query.fights = 99;
            query.detours = 99;
            const fl::RepPlan plan = fl::PlanStanding(*index, rules, query);
            std::vector<fl::RepWay> ways = plan.fights;
            ways.insert(ways.end(), plan.detours.begin(), plan.detours.end());
            ways.push_back(plan.jobs);
            for (const fl::RepWay& way : ways) {
                if (way.kind == fl::WayKind::Bribe || way.state == fl::WayState::None || way.state == fl::WayState::NotNeeded) continue;
                const fl::RepEffects& effects = rules.effects[static_cast<size_t>(way.with)];
                const double act = way.kind == fl::WayKind::Fight ? effects.shipDestroyed : effects.missionDone;
                const double step = way.with == faction ? act : act * effects.ShareOf(faction);
                ++asked;
                // One either way where a sum of small steps ends on the mark itself.
                const int neutral = count(start, step, false), friendly = count(start, step, true);
                if (std::abs(neutral - way.untilNeutral) > 1 || std::abs(friendly - way.untilFriendly) > 1 || (neutral == 0) != (way.untilNeutral == 0) || (neutral < 0) != (way.untilNeutral < 0)) {
                    ++off;
                    if (first.empty())
                        first = "at " + std::to_string(start) + ": " + index->factionNames[static_cast<size_t>(faction)] + " by " + index->factionNames[static_cast<size_t>(way.with)] + ": says " + std::to_string(way.untilNeutral) +
                                "/" + std::to_string(way.untilFriendly) + ", one by one " + std::to_string(neutral) + "/" + std::to_string(friendly);
                }
                // What each brings is what it brings to one who is inside the limits (or what is left up to the limit).
                const double inside = clamp(start), brings = clamp(inside + step) - inside;
                if (std::fabs(way.Gain() - brings) > 1e-9 || std::fabs(way.after - clamp(start + step)) > 1e-9) ++gains;
            }
        }
        for (const fl::Stake& stake : fl::FactionsAtStake(*index, rules, pilot, nullptr)) {
            const double per = rules.effects[static_cast<size_t>(stake.faction)].shipDestroyed;
            double s = start;
            int n = 0;
            while (s > -0.6 + 1e-9 && n < 100000 && per < 0.0) s = clamp(s + per), ++n;
            ++ships;
            shipsOff += std::abs(n - stake.shipsToHostile) > 1;
        }
    }
    std::printf("    %d ways at %u standings: %d counts off, %d gains off; %d counts of ships until hostile, %d off\n      %s\n", asked, static_cast<unsigned>(std::size(starts)), off, gains, ships, shipsOff, first.c_str());
    CHECK(asked > 5000);
    CHECK_EQ(off, 0);
    CHECK_EQ(gains, 0);
    CHECK_EQ(shipsOff, 0);
}

// Every number the Reputation page prints beside a word, and next to a mark it is measured against.
TEST(c2opus_a_standing_and_its_word_agree_within_a_hair_of_every_mark)
{
    int wrong = 0, asked = 0;
    for (const double mark : {-0.6, 0.6, -0.4, 0.2, 0.0, -0.9, 0.9})
        for (const double by : {0.0, 1e-9, 1e-7, 1e-6, 1e-5, 1e-4, 4.9e-4, 5e-4, 1e-3, 4.9e-3, 5e-3})
            for (const double sign : {-1.0, 1.0}) {
                const double standing = mark + sign * by;
                const std::string text = rep::Points(standing);
                ++asked;
                if (fl::AttitudeAt(std::atof(text.c_str())) != fl::AttitudeAt(standing) || text == "-0.00" || std::fabs(std::atof(text.c_str()) - standing) > 0.0051) {
                    ++wrong;
                    std::printf("    %.10f is written %s\n", standing, text.c_str());
                }
            }
    std::printf("    %d standings, %d written wrongly\n", asked, wrong);
    CHECK_EQ(wrong, 0);
}

// Docked at a base the story has closed: it can buy there and take what is on offer there now; nothing that needs
// coming back is offered. Every base with people or a market, one after the other.
TEST(c2opus_docked_at_a_base_the_story_has_closed)
{
    const fl::Index* const index = fulldata::Install();
    if (index == nullptr) return;
    const fl::RepRules& rules = Rules(*index);
    int bases = 0, usableHere = 0, hurdleHere = 0, usableElsewhere = 0, backHere = 0, runsTo = 0, runsFrom = 0, homes = 0, loads = 0;
    std::string home;
    for (const fl::RepBase& at : rules.bases) {
        if (at.people.empty()) continue;
        ++bases;
        fl::Situation pilot = Pilot(*index, 0.3);
        // Closed: here, and every other base but five in a row after it.
        for (size_t b = 0; b < pilot.closedBases.size(); ++b) pilot.closedBases[b] = 1;
        for (int k = 1; k < 40; ++k) pilot.closedBases[static_cast<size_t>((at.base + k) % static_cast<int>(pilot.closedBases.size()))] = 0;
        DockAt(*index, at.base, &pilot);
        if (bases % 4 == 0)
            for (int faction = 0; faction < static_cast<int>(index->factions.factions.size()); ++faction) {
                fl::RepQuery query;
                query.faction = faction;
                query.pilot = &pilot;
                query.places = 999;
                query.detours = 99;
                const fl::RepPlan plan = fl::PlanStanding(*index, rules, query);
                std::vector<fl::RepWay> ways = plan.detours;
                ways.push_back(plan.bribe);
                ways.push_back(plan.jobs);
                for (const fl::RepWay& way : ways)
                    for (const fl::RepPlace& place : way.places) {
                        if (place.base < 0) continue;
                        const bool closed = std::any_of(place.first.begin(), place.first.end(), [](const fl::Hurdle& h) { return h.need == fl::Need::ClosedByStory; });
                        if (place.base == at.base) ++(closed ? hurdleHere : usableHere);
                        else if (pilot.Closed(place.base) != closed) ++usableElsewhere;
                    }
            }
        const sm::Asker asker = sm::MakeAsker(*index, &Patrols(*index), nullptr, &pilot);
        if (bases % 4 == 0) {
            const sm::Offers offers = sm::FindOffers(asker);
            for (const fl::RunOffer& run : offers.open) {
                runsTo += pilot.Closed(run.run.sellBase);
                runsFrom += pilot.Closed(run.run.buyBase) && run.run.buyBase != at.base;
                backHere += run.backUnits > 0 && pilot.Closed(run.run.buyBase);
            }
        }
        for (const bool round : {false, true}) {
            fl::RouteQuery query;
            query.cargo = 100;
            query.credits = 1e8;
            query.pilot = &pilot;
            query.closed = &pilot.closedJumps;
            query.avoidLocked = true;
            query.roundTrip = round;
            query.limit = 100000;
            for (const fl::Route& route : fl::FindRoutes(*index, query)) {
                loads += pilot.Closed(route.out.sellBase) || (pilot.Closed(route.out.buyBase) && route.out.buyBase != at.base) || (route.hasBack && (pilot.Closed(route.back.buyBase) || pilot.Closed(route.back.sellBase)));
                if (round && pilot.Closed(route.out.buyBase)) {
                    ++homes;
                    if (home.empty())
                        home = index->baseNames[static_cast<size_t>(route.out.buyBase)] + " > " + index->baseNames[static_cast<size_t>(route.out.sellBase)] + ": " + std::to_string(route.out.jumps) + " jumps out, " + std::to_string(route.jumps) +
                               " in all, " + (route.hasBack ? "a load back" : "nothing back");
                }
            }
        }
    }
    std::printf("    docked at each of %d closed bases: people there without a hurdle %d, with one %d; elsewhere the hurdle is wrong %d; open runs to a closed base %d, from one elsewhere %d, with a load back to one %d; "
                "Trade Routes: loads bought or sold at a closed base %d; round trips whose way home ends at the closed base %d\n      %s\n",
                bases, usableHere, hurdleHere, usableElsewhere, runsTo, runsFrom, backHere, loads, homes, home.c_str());
    CHECK(usableHere > 0);
    CHECK_EQ(hurdleHere + usableElsewhere + runsTo + runsFrom + backHere + loads, 0);
    CHECK_EQ(homes, 0);  // nobody gets home to a base that lets nobody in
}

// Whose visitor somebody is: by a reading of mbases.ini of its own.
TEST(c2opus_visitors_belong_to_those_who_list_them)
{
    const fl::Index* const index = fulldata::Install();
    if (index == nullptr) return;
    const fl::RepRules& rules = Rules(*index);
    fl::IniFile ini;
    std::string reason;
    CHECK(fl::LoadIni(index->files.dataDir / "missions" / "mbases.ini", &ini, &reason));
    std::string base;
    std::map<std::string, std::string> lists;                          // base/npc to the faction that lists it
    std::map<std::string, std::string> says;                           // base/npc to its own affiliation
    for (const fl::IniSection& s : ini.sections) {
        if (s.Is("MBase")) base = fl::ToLower(s.Str("nickname"));
        else if (s.Is("BaseFaction"))
            for (const fl::IniEntry* npc : s.All("npc")) lists.emplace(base + "/" + fl::ToLower(npc->Str()), fl::ToLower(s.Str("faction")));
        else if (s.Is("GF_NPC")) says[base + "/" + fl::ToLower(s.Str("nickname"))] = fl::ToLower(s.Str("affiliation"));
    }
    int people = 0, differ = 0, wrong = 0, kept = 0;
    for (const fl::RepBase& at : rules.bases)
        for (const fl::RepPerson& person : at.people) {
            const std::string key = fl::ToLower(index->universe.bases[static_cast<size_t>(at.base)].nickname) + "/" + fl::ToLower(person.nickname);
            const std::string mine = fl::ToLower(index->factions.factions[static_cast<size_t>(person.faction)].nickname);
            ++people;
            const auto listed = lists.find(key);
            const std::string expected = listed != lists.end() ? listed->second : says[key];
            wrong += mine != expected;
            if (listed != lists.end() && listed->second != says[key]) {
                ++differ;
                kept += mine == listed->second;
                std::printf("    %s: listed by %s, says %s, read as %s\n", key.c_str(), listed->second.c_str(), says[key].c_str(), mine.c_str());
            }
        }
    std::printf("    %d people with bribes or jobs, %d whose own line differs from who lists them, %d read by the list; %d wrong\n", people, differ, kept, wrong);
    CHECK(people > 100);
    CHECK_EQ(wrong, 0);
}

// One system after another cannot be read: a way that leads through it is never quiet for that, and its words say so.
TEST(c2opus_no_system_that_cannot_be_read_is_quiet)
{
    using namespace smuggle_install;
    const fl::Index& made = Made();
    int ways = 0, quiet = 0, silent = 0, counted = 0, noWay = 0;
    std::string first;
    for (size_t gone = 0; gone < made.universe.systems.size(); ++gone) {
        fl::Index broken = made;
        broken.universe.systems[gone].file = std::filesystem::path(TV_FIXTURE_DIR) / "no-such-folder" / "gone.ini";
        fl::PatrolMap map;
        fl::LoadPatrols(broken, &map);
        const sm::Asker asker = sm::MakeAsker(broken, &map, nullptr, nullptr);
        for (const fl::Contraband& one : fl::FindContraband(broken, asker.rules))
            for (const fl::Dealer& seller : one.sellers)
                for (const fl::Dealer& buyer : one.buyers) {
                    fl::RunOffer run;
                    if (!sm::FindRun(asker, one.good, seller.base, buyer.base, &run)) continue;
                    for (const fl::WayChoice kind : {fl::WayChoice::Shortest, fl::WayChoice::Quietest, fl::WayChoice::Balanced}) {
                        const fl::Way& way = run.run.By(kind);
                        if (!way.Found()) { ++noWay; continue; }
                        for (size_t l = 0; l < way.legs.size(); ++l) {
                            if (way.legs[l].system != static_cast<int>(gone)) continue;
                            ++ways;
                            counted += way.legs[l].watch.notKnown == 1 && way.watch.notKnown >= 1;
                            const bool calm = way.watch.Level() == fl::WatchLevel::Quiet || way.legs[l].watch.Level() == fl::WatchLevel::Quiet || way.legs[l].watch.Level() == fl::WatchLevel::Watched;
                            quiet += calm;
                            const std::string words = All(sm::LegWords(asker, run.run, kind, l));
                            const bool says = words.find("not known") != std::string::npos || words.find("could not be read") != std::string::npos;
                            silent += !says || words.find("No patrol that looks for it") != std::string::npos;
                            if ((calm || !says) && first.empty()) first = words;
                        }
                    }
                }
    }
    std::printf("    %d legs through a system that could not be read: %d counted as not known, %d called quiet or watched, %d without a word; ways not found %d\n      %s\n", ways, counted, quiet, silent, noWay, first.c_str());
    CHECK(ways > 10);
    CHECK_EQ(counted, ways);
    CHECK_EQ(quiet + silent, 0);
}

// A base that the story has closed, on the page of a good: "sell at" and the fences name it. The library knows
// (Dealer::closed); something the page draws from has to say so.
TEST(c2opus_the_page_of_a_good_with_its_best_buyer_closed)
{
    const fl::Index* const index = fulldata::Install();
    if (index == nullptr) return;
    int goods = 0, named = 0, fences = 0;
    for (const fl::Contraband& usual : fl::FindContraband(*index, fl::TradeRules())) {
        ++goods;
        fl::Situation pilot = Pilot(*index, 0.3);
        DockAt(*index, usual.buyBase, &pilot);
        pilot.closedBases[static_cast<size_t>(usual.sellBase)] = 1;
        const sm::Asker asker = sm::MakeAsker(*index, &Patrols(*index), nullptr, &pilot);
        for (const fl::Contraband& one : sm::FindOffers(asker).goods) {
            if (one.good != usual.good) continue;
            const bool closed = pilot.Closed(one.sellBase);
            named += closed;
            if (closed)
                std::printf("    %s: 'where it pays' says sell at %s, which is closed; %s\n", index->goodNames[static_cast<size_t>(one.good)].c_str(), index->baseNames[static_cast<size_t>(one.sellBase)].c_str(),
                            sm::WhyNotThis(asker, one).empty() ? "and no reason against it" : sm::WhyNotThis(asker, one).c_str());
            for (const fl::Dealer& d : sm::Fences(one)) fences += d.closed;
        }
    }
    std::printf("    %d goods, %d name a closed base to sell at, %d closed fences\n", goods, named, fences);
    CHECK_EQ(named, 0);
}

// Loads for the way back, with every other connection shut at random: a way back over open connections by a
// search of its own, and a first base that takes the pilot in.
TEST(c2opus_loads_back_only_over_open_connections)
{
    const fl::Index* const index = fulldata::Install();
    if (index == nullptr) return;
    const fl::Universe& universe = index->universe;
    unsigned seed = 12345;
    const auto random = [&seed]() { return (seed = seed * 1103515245u + 12345u) >> 16; };
    int backs = 0, wrong = 0, missed = 0, runs = 0;
    for (int round = 0; round < 60; ++round) {
        fl::Situation pilot = Pilot(*index, 0.3);
        for (char& closed : pilot.closedJumps) closed = random() % 100 < 25;
        for (char& closed : pilot.closedBases) closed = random() % 100 < 20;
        for (auto& standing : pilot.standing) if (random() % 100 < 20) standing.second = -0.7;
        DockAt(*index, static_cast<int>(random() % universe.bases.size()), &pilot);
        const sm::Asker asker = sm::MakeAsker(*index, &Patrols(*index), nullptr, &pilot);
        const sm::Offers offers = sm::FindOffers(asker);
        for (const std::vector<fl::RunOffer>* list : {&offers.open, &offers.closed})
            for (const fl::RunOffer& run : *list) {
                ++runs;
                const int from = universe.bases[static_cast<size_t>(run.run.sellBase)].system, to = universe.bases[static_cast<size_t>(run.run.buyBase)].system;
                std::vector<char> seen(universe.systems.size(), 0);
                std::vector<int> next = {from};
                seen[static_cast<size_t>(from)] = 1;
                while (!next.empty()) {
                    const int here = next.back();
                    next.pop_back();
                    for (size_t j = 0; j < universe.jumps.size(); ++j)
                        if (universe.jumps[j].from == here && !pilot.closedJumps[j] && !seen[static_cast<size_t>(universe.jumps[j].to)])
                            seen[static_cast<size_t>(universe.jumps[j].to)] = 1, next.push_back(universe.jumps[j].to);
                }
                const int owner = index->baseOwner[static_cast<size_t>(run.run.buyBase)];
                const bool in = !pilot.closedBases[static_cast<size_t>(run.run.buyBase)] && (owner < 0 || pilot.standing[fl::ToLower(index->factions.factions[static_cast<size_t>(owner)].nickname)] > -0.6);
                const bool can = seen[static_cast<size_t>(to)] && in;
                backs += run.backUnits > 0;
                wrong += run.backUnits > 0 && !can;
                missed += run.backUnits == 0 && can && !fl::LawfulCargo(*index, asker.rules, run.run.sellBase, run.run.buyBase).empty();
            }
    }
    std::printf("    %d runs, %d with a load back, %d of them wrongly, %d kept back wrongly\n", runs, backs, wrong, missed);
    CHECK(backs > 50);
    CHECK_EQ(wrong + missed, 0);
}

// Each connection in turn comes out nowhere: a way that takes it says that something is not known, and none
// goes straight back through it.
TEST(c2opus_a_connection_that_comes_out_nowhere)
{
    const fl::Index* const index = fulldata::Install();
    if (index == nullptr) return;
    const std::vector<fl::Contraband> goods = fl::FindContraband(*index, fl::TradeRules());
    fl::PatrolMap map = Patrols(*index);
    int used = 0, silent = 0, back = 0, ways = 0;
    for (size_t j = 0; j < index->universe.jumps.size(); ++j) {
        const int before = map.arriveAt[j];
        map.arriveAt[j] = -1;
        const fl::Contraband& one = goods[j % goods.size()];
        const fl::Exposure exposure(*index, map, one.good);
        const fl::WayFinder finder(*index, exposure, fl::TradeRules());
        const fl::Dealer& seller = one.sellers[j % one.sellers.size()];
        for (const fl::WayChoice kind : {fl::WayChoice::Shortest, fl::WayChoice::Quietest, fl::WayChoice::Balanced}) {
            const fl::WayFinder::From from = finder.AllFrom(seller.base, kind);
            for (const fl::Dealer& buyer : one.buyers) {
                const fl::Way way = from.To(buyer.base);
                ways += way.Found();
                for (size_t l = 0; l < way.legs.size(); ++l) {
                    if (l + 1 < way.legs.size() && way.legs[l].arriveBy >= 0) {
                        const fl::Jump &a = index->universe.jumps[static_cast<size_t>(way.legs[l].arriveBy)], &b = index->universe.jumps[static_cast<size_t>(way.legs[l].leaveBy)];
                        // By their names: "Li01_to_Li02" and "Li02_to_Li01", with the same ending.
                        const std::string x = fl::ToLower(a.nickname), y = fl::ToLower(b.nickname);
                        back += a.from == b.to && x.size() == y.size() && x.size() >= 12 && x.substr(0, 4) == y.substr(8, 4) && x.substr(8, 4) == y.substr(0, 4) && x.substr(12) == y.substr(12);
                    }
                    if (way.legs[l].arriveBy != static_cast<int>(j)) continue;
                    ++used;
                    silent += way.legs[l].watch.notKnown == 0 || way.watch.notKnown == 0 || !way.legs[l].flights.empty() || way.watch.Level() == fl::WatchLevel::Quiet;
                }
            }
        }
        map.arriveAt[j] = before;
    }
    std::printf("    %d ways, %d through a connection that comes out nowhere, %d of them without a word; %d straight back\n", ways, used, silent, back);
    CHECK(used > 0);
    CHECK_EQ(silent + back, 0);
}

// The hull lost on a flight that begins or ends inside a zone that wears it: the product counts none of it. By
// the product's own measure (seconds inside at 320 m/s, times the zone's damage), on the ways it gives. Only balls
// that do not have to be turned are looked at, and only flights without a trade lane: so this is the least there is.
TEST(c2opus_hull_lost_where_a_flight_begins_or_ends_in_the_cloud)
{
    const fl::Index* const index = fulldata::Install();
    if (index == nullptr) return;
    struct Cloud {
        std::string name;
        fl::SpacePoint at, size;
        double damage;
    };
    std::vector<std::vector<Cloud>> clouds(index->universe.systems.size());
    for (size_t s = 0; s < clouds.size(); ++s) {
        fl::IniFile ini;
        std::string reason;
        if (!fl::LoadIni(index->universe.systems[s].file, &ini, &reason)) continue;
        for (const fl::IniSection& zone : ini.sections) {
            const fl::IniEntry *size = zone.Find("size"), *at = zone.Find("pos"), *turn = zone.Find("rotate");
            const double damage = zone.Num("damage");
            if (!zone.Is("Zone") || size == nullptr || at == nullptr || !(damage > 0.0) || damage >= 1000.0) continue;
            if (turn != nullptr && (turn->Num(0) != 0.0 || turn->Num(1) != 0.0 || turn->Num(2) != 0.0)) continue;
            Cloud cloud{std::string(zone.Str("nickname")), {at->Num(0), at->Num(1), at->Num(2)}, {size->Num(0), size->Num(0), size->Num(0)}, damage};
            if (fl::EqualsNoCase(zone.Str("shape"), "ELLIPSOID")) cloud.size = {size->Num(0), size->Num(1), size->Num(2)};
            else if (!fl::EqualsNoCase(zone.Str("shape"), "SPHERE")) continue;
            clouds[s].push_back(cloud);
        }
    }
    const auto inside = [](const Cloud& c, const fl::SpacePoint& p) {
        const double x = (p.x - c.at.x) / c.size.x, y = (p.y - c.at.y) / c.size.y, z = (p.z - c.at.z) / c.size.z;
        return x * x + y * y + z * z < 1.0;
    };
    const fl::PatrolMap& map = Patrols(*index);
    const sm::Asker asker = sm::MakeAsker(*index, &map, nullptr, nullptr);
    int ways[3] = {}, heavy[3] = {}, some[3] = {}, chosen[3] = {}, silent = 0;
    double most = 0.0;
    std::string worst;
    std::map<std::string, int> where;
    for (const fl::Contraband& one : fl::FindContraband(*index, asker.rules)) {
        const fl::Exposure exposure(*index, map, one.good);
        const fl::WayFinder finder(*index, exposure, asker.rules);
        for (const fl::Dealer& seller : one.sellers)
            for (const fl::Dealer& buyer : one.buyers) {
                if (buyer.base == seller.base || buyer.price <= seller.price) continue;
                const fl::SmugglingRun run = finder.Plan(seller.base, buyer.base);
                for (int k = 0; k < 3; ++k) {
                    const fl::Way& way = run.ways[static_cast<size_t>(k)];
                    ++ways[k];
                    double lost = 0.0;
                    for (size_t l = 0; l < way.legs.size(); ++l) {
                        const fl::WayLeg& leg = way.legs[l];
                        int at = leg.arriveBy >= 0 ? map.arriveAt[static_cast<size_t>(leg.arriveBy)] : map.baseAt[static_cast<size_t>(seller.base)];
                        double here = 0.0;
                        for (const fl::WayLeg::Flight& flight : leg.flights) {
                            const auto& places = map.systems[static_cast<size_t>(leg.system)].places;
                            const fl::SpacePoint a = places[static_cast<size_t>(at)].at, b = places[static_cast<size_t>(flight.to)].at;
                            at = flight.to;
                            if (flight.laneMetres > 0.0) continue;
                            for (const Cloud& cloud : clouds[static_cast<size_t>(leg.system)]) {
                                if (!inside(cloud, a) && !inside(cloud, b)) continue;  // crossed from outside to outside: that one is counted
                                int in = 0;
                                for (int i = 0; i < 1000; ++i) {
                                    const double t = (i + 0.5) / 1000.0;
                                    in += inside(cloud, {a.x + (b.x - a.x) * t, a.y + (b.y - a.y) * t, a.z + (b.z - a.z) * t});
                                }
                                const double loss = in / 1000.0 * flight.openMetres / 320.0 * cloud.damage;
                                here += loss;
                                if (loss >= 1000.0) ++where[cloud.name];
                                chosen[k] += loss >= 1000.0 && (flight.straight || leg.flights.size() > 1);
                            }
                        }
                        lost += here;
                        if (here >= 1000.0) {
                            const std::string words = All(sm::LegWords(asker, run, static_cast<fl::WayChoice>(k), l));
                            const bool says = words.find("adiation") != std::string::npos;
                            silent += !says;
                            if (!says && here > most) {
                                most = here;
                                worst = index->systemNames[static_cast<size_t>(leg.system)] + ", " + std::to_string(static_cast<int>(here)) + " hull points, the product has " + std::to_string(static_cast<int>(leg.hullDamage)) + ": " + words;
                            }
                        }
                    }
                    heavy[k] += lost >= 1000.0;
                    some[k] += lost >= 100.0;
                }
            }
    }
    for (int k = 0; k < 3; ++k)
        std::printf("    %s: %d ways, %d lose 100 hull points or more where a flight begins or ends in a cloud, %d of them 1,000 or more; %d such flights were chosen over the trade lane or as one of several with a turn\n", sm::WayName(static_cast<fl::WayChoice>(k)), ways[k], some[k], heavy[k], chosen[k]);
    for (const auto& [name, times] : where) std::printf("      %s: %d flights\n", name.c_str(), times);
    std::printf("    systems flown through at 1,000 or more without a word about it: %d; the worst: %s\n", silent, worst.c_str());
    CHECK_EQ(silent, 0);
}
