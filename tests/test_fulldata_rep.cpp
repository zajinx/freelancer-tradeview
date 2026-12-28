// Checks of the reputation rules and the planner against a real install and its saves; see
// tests/fulldata.h for how those are named. The numbers were counted by a separate script over the
// same files, not by this library.
#include "testing.h"
#include "fulldata.h"

#include "fldata/repplan.h"
#include "fldata/savegame.h"

#include <algorithm>
#include <chrono>
#include <cmath>
#include <cstdio>
#include <set>

namespace {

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

const char* Name(const fl::Index& index, int faction)
{
    return faction >= 0 ? index.factionNames[static_cast<size_t>(faction)].c_str() : "(nobody)";
}

const char* BaseName(const fl::Index& index, int base)
{
    return base >= 0 ? index.baseNames[static_cast<size_t>(base)].c_str() : "(space)";
}

// The pilot of the newest save, and what they know. False (after saying why) without saves.
bool Newest(const fl::Index& index, fl::Situation* pilot, fl::Known* known)
{
    std::filesystem::path folder;
    if (!fulldata::Saves(&folder)) return false;
    fl::SaveFile save;
    if (!fl::NewestSave(folder, &save)) {
        testing::Skip("there is no save in the folder");
        return false;
    }
    fl::Pilot raw;
    fl::Visited visited;
    std::string error;
    CHECK(fl::LoadPilot(save.path, &raw, &error));
    CHECK(fl::LoadVisited(save.path, &visited, &error));
    *pilot = fl::MakeSituation(index, raw);
    *known = fl::MakeKnown(index.universe, visited);
    std::printf("    %s: %s, %.0f credits\n", save.path.filename().string().c_str(), BaseName(index, pilot->base), pilot->money);
    return true;
}

}  // namespace

// --- the files ---------------------------------------------------------------------------------
TEST(full_rep_every_faction_has_its_effects)
{
    const fl::Index* index = fulldata::Install();
    if (index == nullptr) return;
    const fl::RepRules& rules = Rules(*index);
    CHECK_EQ(rules.warnings.size(), size_t(0));
    for (const std::string& warning : rules.warnings)
        std::printf("    %s\n", warning.c_str());
    CHECK_EQ(rules.effects.size(), index->factions.factions.size());
    for (const fl::RepEffects& effects : rules.effects) {
        CHECK(effects.known);
        CHECK_EQ(effects.shares.size(), index->factions.factions.size() - 1);  // every other faction
        // True of any install: ships shot down never please, work never displeases.
        CHECK(effects.shipDestroyed <= 0.0 && effects.missionDone >= 0.0);
        CHECK(effects.missionFailed <= 0.0 && effects.missionAbandoned <= effects.missionFailed);
        for (const fl::RepEffects::Share& share : effects.shares)
            CHECK(std::fabs(share.share) <= 1.0);
    }
}

TEST(full_rep_bribes_and_jobs_are_all_there)
{
    const fl::Index* index = fulldata::Install();
    if (index == nullptr) return;
    const fl::RepRules& rules = Rules(*index);
    int bribes = 0, sellers = 0, staff = 0, board = 0, workers = 0, otherPrice = 0, silent = 0;
    std::set<int> forWhom;
    for (const fl::RepBase& base : rules.bases) {
        board += static_cast<int>(base.board.size());
        silent += !base.board.empty() && base.boardMost == 0 ? 1 : 0;
        for (const fl::RepPerson& person : base.people) {
            CHECK(person.faction >= 0);
            CHECK(!person.room.empty());
            CHECK(!person.bribes.empty() || !person.jobs.empty());
            sellers += person.bribes.empty() ? 0 : 1;
            staff += !person.bribes.empty() && person.staff ? 1 : 0;
            workers += person.jobs.empty() ? 0 : 1;
            for (const fl::RepPerson::Bribe& bribe : person.bribes) {
                ++bribes;
                otherPrice += bribe.price != 10000.0 ? 1 : 0;
                forWhom.insert(bribe.faction);
            }
        }
    }
    CHECK_EQ(rules.bases.size(), size_t(194));
    CHECK_EQ(bribes, 2386);
    CHECK_EQ(sellers, 610);
    CHECK_EQ(staff, 142);
    CHECK_EQ(otherPrice, 0);  // every bribe of this install has the same price in the file
    CHECK_EQ(forWhom.size(), size_t(41));
    CHECK_EQ(board, 241);
    CHECK_EQ(silent, 3);
    CHECK_EQ(workers, 643);
    CHECK_EQ(rules.stages.size(), size_t(9));
    for (const char* navy : {"li_n_grp", "li_lsf_grp", "br_n_grp", "ku_n_grp", "rh_n_grp"})
        CHECK_EQ(forWhom.count(index->factions.Find(navy)), size_t(0));  // no navy can be bribed
}

// --- the standings in real saves ---------------------------------------------------------------
// Flying never takes a standing past the limit; the story sets some beyond it, and to these values only.
TEST(full_rep_only_the_story_goes_past_the_limit)
{
    const fl::Index* index = fulldata::Install();
    if (index == nullptr) return;
    std::filesystem::path folder;
    if (!fulldata::Saves(&folder)) return;
    int beyond = 0, saves = 0;
    for (const fl::CareerEntry& entry : fl::ReadCareer(folder, nullptr)) {
        ++saves;
        for (const fl::Pilot::Standing& standing : entry.pilot.standing) {
            const double size = std::fabs(standing.value);
            if (size <= fl::kStandingLimit + 1e-6)
                continue;
            ++beyond;
            CHECK(std::fabs(size - 0.91) < 1e-6 || std::fabs(size - 1.0) < 1e-6);
        }
    }
    std::printf("    %d saves; %d standings beyond %.1f\n", saves, beyond, fl::kStandingLimit);
    CHECK(saves > 0);
}

// --- the planner -------------------------------------------------------------------------------
TEST(full_plan_holds_together_for_every_faction)
{
    const fl::Index* index = fulldata::Install();
    if (index == nullptr) return;
    fl::Situation pilot;
    fl::Known known;
    if (!Newest(*index, &pilot, &known)) return;
    const fl::RepRules& rules = Rules(*index);

    const auto start = std::chrono::steady_clock::now();
    int plans = 0, open = 0, places = 0;
    for (const fl::Known* only : {static_cast<const fl::Known*>(&known), static_cast<const fl::Known*>(nullptr)}) {
        open = places = 0;
        for (size_t i = 0; i < index->factions.factions.size(); ++i) {
            fl::RepQuery query;
            query.faction = static_cast<int>(i);
            query.pilot = &pilot;
            query.known = only;
            const fl::RepPlan plan = fl::PlanStanding(*index, rules, query);
            ++plans;
            CHECK_EQ(plan.faction, static_cast<int>(i));
            CHECK(plan.fights.size() <= query.fights && plan.detours.size() <= query.detours);

            std::vector<const fl::RepWay*> ways = {&plan.bribe, &plan.jobs};
            for (const fl::RepWay& way : plan.fights) ways.push_back(&way);
            for (const fl::RepWay& way : plan.detours) ways.push_back(&way);
            for (const fl::RepWay* way : ways) {
                CHECK(way->after <= fl::kStandingLimit + 1e-9 || way->after <= way->before);
                CHECK(way->places.size() <= query.places);
                const bool usable = std::any_of(way->places.begin(), way->places.end(), [](const fl::RepPlace& p) { return p.Usable(); });
                CHECK_EQ(usable, way->state == fl::WayState::Open);
                open += usable ? 1 : 0;
                if (usable) CHECK(way->places.front().Usable() && way->Gain() > 0.0);
                for (const fl::StandingChange& change : way->others)
                    CHECK(change.faction != static_cast<int>(i) && change.before != change.after);
                for (const fl::RepPlace& place : way->places) {
                    ++places;
                    CHECK(place.system >= 0);
                    if (only != nullptr) CHECK(place.base >= 0 ? only->Base(place.base) : only->System(place.system));
                    if (place.Usable() && pilot.system >= 0) CHECK(place.jumps >= 0);
                    if (place.Usable() && way->kind == fl::WayKind::Bribe) CHECK(place.cost <= pilot.money);
                    double owner = 0.0;
                    if (place.Usable() && place.base != pilot.base && fl::StandingAt(*index, pilot, place.base, &owner))
                        CHECK(fl::AttitudeAt(owner) != fl::Attitude::Hostile);
                }
            }
        }
    }
    const double ms = std::chrono::duration<double, std::milli>(std::chrono::steady_clock::now() - start).count();
    std::printf("    %d plans, %.2f ms each; with everything shown %d ways open, %d places\n", plans, ms / plans, open, places);
    // On the whole map there is something to be done for nearly everybody.
    CHECK(open > static_cast<int>(index->factions.factions.size()) && places > open);
}

TEST(full_stakes_of_every_save)
{
    const fl::Index* index = fulldata::Install();
    if (index == nullptr) return;
    std::filesystem::path folder;
    if (!fulldata::Saves(&folder)) return;
    int saves = 0, all = 0, withCargo = 0;
    for (const fl::CareerEntry& entry : fl::ReadCareer(folder, nullptr)) {
        fl::Visited visited;
        std::string error;
        CHECK(fl::LoadVisited(folder / entry.fileName, &visited, &error));
        const fl::Known known = fl::MakeKnown(index->universe, visited);
        const fl::Situation pilot = fl::MakeSituation(*index, entry.pilot);
        // By hand: every owner of a base the pilot has been to who is not hostile yet and takes no jobs from
        // them any more, or who trades in something that is in the hold.
        std::set<int> near, trading;
        for (size_t base = 0; base < index->baseOwner.size(); ++base) {
            const int owner = index->baseOwner[base];
            if (owner < 0 || !known.Base(static_cast<int>(base)))
                continue;
            const double standing = pilot.Standing(index->factions.factions[static_cast<size_t>(owner)].nickname);
            if (standing > -0.6 && pilot.closedBases[base] != 0 && static_cast<int>(base) != pilot.base)
                continue;
            if (standing > -0.6 && standing <= -0.2)
                near.insert(owner);
            for (const fl::Situation::Load& load : pilot.cargo)
                for (const fl::MarketGood& line : index->markets.bases[base].goods)
                    if (line.good == load.good && index->goodVolumes[static_cast<size_t>(load.good)] > 0.0)
                        trading.insert(owner);
        }
        std::set<int> expected = near;
        expected.insert(trading.begin(), trading.end());
        ++saves;
        std::set<int> found;
        for (const fl::Stake& stake : fl::FactionsAtStake(*index, Rules(*index), pilot, &known)) {
            CHECK(found.insert(stake.faction).second);
            ++all;
            withCargo += stake.markets.empty() ? 0 : 1;
            CHECK_EQ(stake.nearHostile, near.count(stake.faction) != 0);
            CHECK_EQ(!stake.markets.empty(), trading.count(stake.faction) != 0);
            CHECK_EQ(stake.markets.empty(), stake.goods.empty());
            for (const int base : stake.bases)
                CHECK(known.Base(base) && index->baseOwner[static_cast<size_t>(base)] == stake.faction);
        }
        CHECK(found == expected);
    }
    std::printf("    %d saves; %d factions at stake in all, %d of them with cargo they trade in\n", saves, all, withCargo);
    CHECK(saves > 0 && all > 0 && withCargo > 0);
}
