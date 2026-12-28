// Checks of the factions against a real install; see tests/fulldata.h for how one is named.
// The numbers were counted by a separate script over the same files, not by this library.
#include "testing.h"
#include "fulldata.h"
#include "fldata/basepage.h"

#include "fldata/exposure.h"
#include "fldata/risk.h"
#include "fldata/routes.h"

#include <algorithm>
#include <chrono>
#include <cstdio>

namespace {

const fl::Faction& FactionAt(const fl::Index& index, int faction)
{
    return index.factions.factions[static_cast<size_t>(faction)];
}

std::string OwnerOf(const fl::Index& index, const char* nickname)
{
    const int base = index.universe.FindBase(nickname);
    const int owner = base >= 0 ? index.baseOwner[static_cast<size_t>(base)] : -1;
    return owner >= 0 ? FactionAt(index, owner).nickname : std::string("(nobody)");
}

std::string Beginning(const std::string& text, const char* start)
{
    return text.substr(0, std::string(start).size());
}

}  // namespace

TEST(full_factions_are_all_there_with_a_name)
{
    const fl::Index* index = fulldata::Install();
    if (index == nullptr) return;
    CHECK_EQ(index->factions.factions.size(), size_t(55));
    CHECK_EQ(index->factionNames.size(), size_t(55));
    int withoutName = 0;
    for (size_t i = 0; i < index->factionNames.size(); ++i) {
        CHECK(index->factions.factions[i].idsShortName != 0);
        CHECK(index->factionNames[i] != index->factions.factions[i].nickname);
        if (index->factionNames[i].empty()) {
            std::printf("    faction without a name: %s\n", index->factions.factions[i].nickname.c_str());
            CHECK_EQ(index->factions.factions[i].nickname, std::string("fc_uk_grp"));  // the game's name for it is a single space
            ++withoutName;
        }
    }
    CHECK_EQ(withoutName, 1);
    const int navy = index->factions.Find("li_n_grp");
    CHECK(navy >= 0 && index->factionNames[static_cast<size_t>(navy)] == "Liberty Navy");
}

// The two planets whose owner has no name, and that nothing else in the game is called by blanks: there a missing name
// is still made up for by the nickname.
TEST(full_names_that_show_nothing_are_one_factions)
{
    const fl::Index* index = fulldata::Install();
    if (index == nullptr) return;
    const int nameless = index->factions.Find("fc_uk_grp");
    std::string owned;
    for (size_t i = 0; i < index->baseOwner.size(); ++i)
        if (index->baseOwner[i] == nameless) {
            owned += index->baseNames[i] + ";";
            CHECK(fl::MakeBasePage(*index, nullptr, static_cast<int>(i), 40).ownerUnread);
        }
    std::printf("    theirs: %s\n", owned.c_str());
    CHECK(owned == "Planet Primus;Planet Gammu;" || owned == "Planet Gammu;Planet Primus;");
    for (const std::vector<std::string>* const names : {&index->baseNames, &index->systemNames, &index->goodNames})
        for (const std::string& name : *names)
            CHECK(name.find_first_not_of(" \t\r\n\xC2\xA0") != std::string::npos);
}

TEST(full_factions_are_lawful_or_unlawful)
{
    const fl::Index* index = fulldata::Install();
    if (index == nullptr) return;
    int count[3] = {}, scanning = 0, lines = 0;
    for (const fl::Faction& faction : index->factions.factions) {
        ++count[static_cast<size_t>(faction.legality)];
        scanning += faction.scansFor.empty() ? 0 : 1;
        lines += static_cast<int>(faction.scansFor.size());
        for (const fl::Faction::Wanted& wanted : faction.scansFor)
            CHECK(wanted.keenness >= 0 && wanted.keenness <= 2);
    }
    CHECK_EQ(count[static_cast<size_t>(fl::Legality::Unknown)], 0);
    CHECK_EQ(count[static_cast<size_t>(fl::Legality::Lawful)], 30);
    CHECK_EQ(count[static_cast<size_t>(fl::Legality::Unlawful)], 25);
    CHECK_EQ(scanning, 25);
    CHECK_EQ(lines, 222);
}

TEST(full_every_scanned_cargo_is_a_good)
{
    const fl::Index* index = fulldata::Install();
    if (index == nullptr) return;
    int unknown = 0, scans = 0, goods = 0;
    for (const fl::Faction& faction : index->factions.factions)
        for (const fl::Faction::Wanted& wanted : faction.scansFor) {
            // The name is the good's and its equipment entry's at once: every commodity has the two the same.
            const int good = index->goods.FindGood(wanted.commodity);
            unknown += good < 0 || index->goods.FindEquipment(wanted.commodity) < 0 ? 1 : 0;
        }
    for (const std::vector<fl::Index::Scan>& who : index->goodScans) {
        scans += static_cast<int>(who.size());
        goods += who.empty() ? 0 : 1;
    }
    CHECK_EQ(unknown, 0);
    CHECK_EQ(scans, 222);  // no line lost on the way to the index
    CHECK_EQ(goods, 33);
}

TEST(full_bases_belong_to_someone)
{
    const fl::Index* index = fulldata::Install();
    if (index == nullptr) return;
    CHECK_EQ(index->baseOwner.size(), size_t(198));
    int owned = 0, trading = 0;
    for (size_t i = 0; i < index->baseOwner.size(); ++i) {
        if (index->baseOwner[i] >= 0) {
            ++owned;
            continue;
        }
        const size_t lines = index->markets.bases[i].goods.size();
        trading += lines != 0 ? 1 : 0;
        std::printf("    no owner: %s (%s), %zu market lines\n", index->universe.bases[i].nickname.c_str(), index->baseNames[i].c_str(), lines);
        CHECK_EQ(index->universe.bases[i].owner, std::string());  // it has no object; none names an unknown faction
    }
    std::printf("    %d bases have an owner; %d of the others have a market\n", owned, trading);
    CHECK_EQ(owned, 183);
    CHECK_EQ(trading, 10);
    CHECK_EQ(OwnerOf(*index, "Li01_01_Base"), std::string("li_p_grp"));
    CHECK_EQ(OwnerOf(*index, "Li01_03_Base"), std::string("li_n_grp"));
    CHECK_EQ(OwnerOf(*index, "Ew02_01_Base"), std::string("fc_ou_grp"));  // not the Nomads, whose city in St03b names this base too
}

TEST(full_factions_fly_in_most_systems)
{
    const fl::Index* index = fulldata::Install();
    if (index == nullptr) return;
    std::vector<size_t> counts;
    for (size_t i = 0; i < index->systemFactions.size(); ++i) {
        CHECK_EQ(index->systemFactions[i].size(), index->universe.systems[i].factions.size());  // every name is a faction
        CHECK(std::is_sorted(index->systemFactions[i].begin(), index->systemFactions[i].end()));
        if (!index->systemFactions[i].empty())
            counts.push_back(index->systemFactions[i].size());
    }
    CHECK_EQ(counts.size(), size_t(47));
    std::sort(counts.begin(), counts.end());
    if (!counts.empty())
        std::printf("    %zu systems have factions: %zu to %zu each, %zu in the middle\n", counts.size(), counts.front(), counts.back(),
                    counts[counts.size() / 2]);
}

TEST(full_base_descriptions_have_the_facts_and_the_story)
{
    const fl::Index* index = fulldata::Install();
    if (index == nullptr) return;
    int described = 0, joined = 0, ring = 0;
    for (size_t i = 0; i < index->universe.bases.size(); ++i) {
        const std::string text = index->BaseDescription(static_cast<int>(i));
        described += text.empty() ? 0 : 1;
        joined += text.find("\n\n") != std::string::npos ? 1 : 0;
        ring += index->universe.bases[i].idsInfo == 66489 ? 1 : 0;
    }
    std::printf("    %d bases have a description, %d of them in two parts\n", described, joined);
    CHECK(described > 150);
    CHECK_EQ(ring, 0);  // 66489 is the card of a planet's docking ring: the planet's own is the one wanted

    const std::string manhattan = index->BaseDescription(index->universe.FindBase("Li01_01_Base"));
    CHECK_EQ(Beginning(manhattan, "DIAMETER: 12,753 km\n"), std::string("DIAMETER: 12,753 km\n"));
    CHECK(manhattan.find("\n\nFounded in the year 1 AS, Manhattan was the first human colony") != std::string::npos);
}

TEST(full_cardamine_through_new_york_is_scanned_for_by_the_law)
{
    const fl::Index* index = fulldata::Install();
    if (index == nullptr) return;
    fl::PatrolMap patrols;
    fl::LoadPatrols(*index, &patrols);
    CHECK(fl::PatrolsKnown(patrols));
    const std::vector<std::vector<int>> patrolling = fl::PatrolsThatScan(patrols);
    const int newYork = index->universe.FindSystem("Li01");
    const std::vector<fl::Scanner> scanners = fl::ScannersOnWay(*index, index->goods.FindGood("commodity_cardamine"), {newYork}, patrolling);
    std::string who;
    for (const fl::Scanner& scanner : scanners) {
        who += (who.empty() ? "" : " ") + FactionAt(*index, scanner.faction).nickname + (scanner.lawful ? "+" : "-");
        CHECK(scanner.systems == (std::vector<int>{newYork}));
    }
    std::printf("    in New York patrols of these look for Cardamine: %s\n", who.c_str());
    // Liberty Navy and Liberty Police by law.
    CHECK_EQ(who.substr(0, 19), std::string("li_n_grp+ li_p_grp+"));
    // Water is nothing to the law anywhere.
    for (size_t i = 0; i < index->universe.systems.size(); ++i)
        for (const fl::Scanner& scanner : fl::ScannersOnWay(*index, index->goods.FindGood("commodity_water"), {static_cast<int>(i)}, patrolling))
            CHECK(!scanner.lawful);

    // Whoever patrols a system flies there; many who fly there do not patrol it.
    size_t fly = 0, patrol = 0;
    for (size_t i = 0; i < patrolling.size(); ++i) {
        const std::vector<int>& there = index->systemFactions[i];
        CHECK(std::includes(there.begin(), there.end(), patrolling[i].begin(), patrolling[i].end()));
        for (const int faction : there)
            fly += !index->factions.factions[static_cast<size_t>(faction)].scansFor.empty();
        patrol += patrolling[i].size();
    }
    std::printf("    of %zu times that a faction with something to scan for flies in a system, it patrols there %zu times\n", fly, patrol);
    CHECK(patrol > 0 && patrol < fly);
}

// What the Scan column of Trade Routes makes of it, over all the routes there are.
TEST(full_routes_marked_as_contraband)
{
    const fl::Index* index = fulldata::Install();
    if (index == nullptr) return;
    fl::PatrolMap patrols;
    fl::LoadPatrols(*index, &patrols);
    const std::vector<std::vector<int>> patrolling = fl::PatrolsThatScan(patrols);
    fl::RouteQuery query;
    query.cargo = 100;
    query.limit = 200000;
    const std::vector<fl::Route> routes = fl::FindRoutes(*index, query);
    const auto lawful = [](const std::vector<fl::Scanner>& scanners) { return !scanners.empty() && scanners[0].lawful; };
    // The amber mark: robbers who are keen on it, where the law is not after it.
    const auto wanted = [&](const std::vector<fl::Scanner>& scanners) {
        return !lawful(scanners) && std::any_of(scanners.begin(), scanners.end(), [&](const fl::Scanner& scanner) {
            return FactionAt(*index, scanner.faction).legality == fl::Legality::Unlawful && scanner.keenness >= 2;
        });
    };
    size_t before = 0, now = 0, wantedBefore = 0, wantedNow = 0, fewer = 0;
    for (const fl::Route& route : routes) {
        const auto system = [&](int base) { return index->universe.bases[static_cast<size_t>(base)].system; };
        if (index->goodScans[static_cast<size_t>(route.out.good)].empty())
            continue;
        const std::vector<int> way = fl::ShortestPath(index->universe, system(route.out.buyBase), system(route.out.sellBase), fl::JumpFilter());
        const std::vector<fl::Scanner> might = fl::ScannersOnWay(*index, route.out.good, way, index->systemFactions);
        const std::vector<fl::Scanner> would = fl::ScannersOnWay(*index, route.out.good, way, patrolling);
        const bool flying = lawful(might), scanning = lawful(would);
        const auto places = [](const std::vector<fl::Scanner>& scanners) {
            size_t count = 0;
            for (const fl::Scanner& scanner : scanners)
                count += scanner.systems.size();
            return count;
        };
        fewer += places(would) < places(might);
        wantedBefore += wanted(might);
        wantedNow += wanted(would);
        CHECK(flying || !scanning);
        before += flying;
        now += scanning;
    }
    std::printf("    of %zu routes %zu are marked as contraband; counting everyone who flies there it was %zu\n", routes.size(), now, before);
    std::printf("    %zu are marked as wanted, before it was %zu; for %zu routes fewer factions or systems are named\n", wantedNow, wantedBefore, fewer);
    CHECK(now > 0);
}

TEST(full_factions_load_quickly)
{
    const fl::Index* index = fulldata::Install();
    if (index == nullptr) return;
    const auto started = std::chrono::steady_clock::now();
    fl::Factions factions;
    std::string error;
    CHECK(fl::LoadFactions(index->files, &factions, &error));
    const double took = std::chrono::duration<double, std::milli>(std::chrono::steady_clock::now() - started).count();
    std::printf("    the factions alone take %.1f ms\n", took);
    CHECK(took < 500.0);
}
