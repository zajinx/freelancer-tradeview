// The black market on a real install and its real saves (see fulldata.h). Both are only read.
//
// What is checked holds for any install, but for the few facts of this one that are named. Where
// a number is compared, a separate script worked it out from the same files, not this library.
#include "testing.h"
#include "fulldata.h"

#include "fldata/ini_reader.h"
#include "fldata/savegame.h"
#include "fldata/format.h"
#include "fldata/smuggle.h"
#include "ui/black_market_model.h"

#include <algorithm>
#include <chrono>
#include <cmath>
#include <cstdio>
#include <map>
#include <set>
#include <tuple>

namespace {

namespace fs = std::filesystem;

double Since(std::chrono::steady_clock::time_point started)
{
    return std::chrono::duration<double, std::milli>(std::chrono::steady_clock::now() - started).count();
}

// The install's patrols, read once. Null (after reporting the skip) when there is no install.
const fl::PatrolMap* Patrols()
{
    const fl::Index* index = fulldata::Install();
    if (index == nullptr)
        return nullptr;
    static fl::PatrolMap map;
    static bool loaded = false;
    if (!loaded) {
        fl::LoadPatrols(*index, &map);
        std::printf("    patrols read and flights measured in %.0f ms\n", map.buildMilliseconds);
        loaded = true;
    }
    return &map;
}

const char* Label(fl::WatchLevel level)
{
    static const char* const names[] = {"quiet", "watched", "heavily watched", "not known"};
    return names[static_cast<size_t>(level)];
}

double Apart(const fl::SpacePoint& a, const fl::SpacePoint& b)
{
    return std::sqrt((a.x - b.x) * (a.x - b.x) + (a.y - b.y) * (a.y - b.y) + (a.z - b.z) * (a.z - b.z));
}

const char* Name(const std::vector<std::string>& names, int i)
{
    return i >= 0 && static_cast<size_t>(i) < names.size() ? names[static_cast<size_t>(i)].c_str() : "?";
}

// The player of the newest save, and what they know of the universe.
struct Player {
    fl::Situation pilot;
    fl::Known known;
    fl::TradeRules rules;  // those of the Trade Routes tab
};

const Player* Newest(const fl::Index& index)
{
    fs::path folder;
    if (!fulldata::Saves(&folder))
        return nullptr;
    static Player player;
    static bool loaded = false;
    if (!loaded) {
        fl::SaveFile newest;
        fl::Pilot pilot;
        fl::Visited visited;
        std::string error;
        CHECK(fl::NewestSave(folder, &newest));
        CHECK(fl::LoadPilot(newest.path, &pilot, &error));
        CHECK(fl::LoadVisited(newest.path, &visited, &error));
        player.pilot = fl::MakeSituation(index, pilot);
        player.known = fl::MakeKnown(index.universe, visited);
        player.rules.avoidLocked = true;
        player.rules.known = &player.known;
        player.rules.closed = &player.pilot.closedJumps;
        player.rules.pilot = &player.pilot;
        loaded = true;
    }
    return &player;
}

std::string Written(const fl::Index& index, const fl::Way& way)
{
    std::string text;
    for (const fl::WayLeg& leg : way.legs) {
        text += std::string(text.empty() ? "" : " > ") + Name(index.systemNames, leg.system);
        if (leg.leaveBy >= 0)
            text += index.universe.jumps[static_cast<size_t>(leg.leaveBy)].kind == fl::JumpKind::Gate ? " (gate)" : " (hole)";
    }
    return text;
}

void Print(const fl::Index& index, const char* kind, const fl::Way& way)
{
    std::printf("      %s: %d jumps, %.1f patrols likely, %.0f%% chance of a scan, %s\n        %s\n", kind, way.jumps, way.watch.Patrols(),
                way.watch.ChanceOfScan() * 100.0, Label(way.watch.Level()), Written(index, way).c_str());
    for (const fl::WayLeg& leg : way.legs) {
        if (leg.seen.empty() && !leg.straight)
            continue;
        std::printf("        in %s%s, %.0f km open, %.0f km by lane:", Name(index.systemNames, leg.system), leg.straight ? " past the lanes" : "",
                    leg.openMetres / 1000.0, leg.laneMetres / 1000.0);
        for (const fl::WayLeg::Seen& seen : leg.seen)
            std::printf(" %s %.1f (%s%s%s%s);", Name(index.factionNames, seen.who.faction), seen.who.patrols,
                        seen.meeting == fl::Meeting::Attacks ? "attacks" : "scans", seen.who.whereItBegins ? ", on arrival" : "",
                        seen.who.atLaneEnds ? ", at lane ends" : "", seen.who.inTheOpen ? ", in the open" : "");
        std::printf("\n");
    }
    for (const fl::ToSquare& one : way.toSquare)
        std::printf("        square: %s (%.2f)%s%s%s%s%s%s%s\n", Name(index.factionNames, one.faction), one.standing,
                    one.ownsBuyBase ? ", owns the first base" : "", one.ownsSellBase ? ", owns the last base" : "", one.hostile ? ", hostile" : "",
                    one.robs ? ", robs" : "", one.wontSell ? ", will not sell" : "", one.stillScans ? ", scans whatever the standing" : "",
                    one.Settled() ? ", nothing to settle" : "");
}

std::vector<int> Goods(const std::vector<fl::Contraband>& list)
{
    std::vector<int> goods;
    for (const fl::Contraband& one : list)
        goods.push_back(one.good);
    return goods;
}

}  // namespace

TEST(full_smuggle_patrol_paths_lie_end_to_end)
{
    const fl::PatrolMap* map = Patrols();
    if (map == nullptr)
        return;
    const fl::Index& index = *fulldata::Install();
    for (const std::string& warning : map->warnings)
        std::printf("    warning: %s\n", warning.c_str());
    CHECK_EQ(map->systems.size(), index.universe.systems.size());

    // The zones of one path follow on from each other. If a zone were turned the wrong way, or
    // measured from the wrong end, its ends would be nowhere near the next one's.
    size_t stretches = 0, chained = 0, meeting = 0;
    for (const fl::SystemPatrols& system : map->systems) {
        stretches += system.stretches.size();
        for (size_t i = 0; i < system.stretches.size(); ++i) {
            const fl::PatrolStretch& one = system.stretches[i];
            double parts = 0.0;
            for (const fl::PatrolStretch::Share& share : one.flownBy)
                parts += share.part;
            CHECK(parts > 0.0 && parts <= 1.0 + 1e-9);
            CHECK(one.metresPerPatrol > fl::kPatrolsApartMetres);
            double nearest = 1e12;
            for (size_t j = 0; j < system.stretches.size(); ++j) {
                const fl::PatrolStretch& other = system.stretches[j];
                if (i == j || other.path != one.path)
                    continue;
                nearest = std::min({nearest, Apart(one.from, other.from), Apart(one.from, other.to), Apart(one.to, other.from), Apart(one.to, other.to)});
            }
            if (nearest < 1e12) {
                ++chained;
                meeting += nearest < 1000.0;
            }
        }
    }
    std::printf("    %zu stretches of patrol path flown by factions that scan; %zu follow another, %zu of them within 1 km\n", stretches,
                chained, meeting);
    CHECK(stretches > 0 && chained > 0);
    CHECK(meeting * 100 >= chained * 95);
}

TEST(full_smuggle_every_connection_and_market_has_its_place)
{
    const fl::PatrolMap* map = Patrols();
    if (map == nullptr)
        return;
    const fl::Index& index = *fulldata::Install();
    size_t flights = 0;
    for (const fl::SystemPatrols& system : map->systems) {
        CHECK_EQ(system.byLane.size(), system.places.size() * system.places.size());
        flights += system.places.size() * (system.places.size() - std::min<size_t>(1, system.places.size()));
        for (size_t i = 0; i < system.byLane.size(); ++i) {
            CHECK(system.byLane[i].openMetres <= system.straight[i].openMetres + 0.01);  // a lane is never taken for nothing
            CHECK_EQ(system.straight[i].laneMetres, 0.0);
        }
    }
    for (size_t i = 0; i < index.universe.jumps.size(); ++i)
        CHECK(map->leaveAt[i] >= 0 && map->arriveAt[i] >= 0);
    // A few bases have a market and no object in any system: nobody ever gets there.
    size_t nowhere = 0;
    for (size_t i = 0; i < index.universe.bases.size(); ++i) {
        // Whose it is and its card come from the same object. (Which bases to trade at is landing.h's to say.)
        CHECK_EQ(map->baseAt[i] >= 0, !index.universe.bases[i].owner.empty() || index.universe.bases[i].idsInfo != 0);
        if (map->baseAt[i] >= 0)
            continue;
        nowhere += !index.markets.bases[i].goods.empty();
    }
    std::printf("    %zu bases with a market are nowhere in space\n", nowhere);
    std::printf("    %zu flights inside systems measured, by lane and straight\n", flights);
}

TEST(full_smuggle_gates_are_watched_and_holes_mostly_are_not)
{
    const fl::PatrolMap* map = Patrols();
    if (map == nullptr)
        return;
    const fl::Index& index = *fulldata::Install();
    for (const fl::Contraband& contraband : fl::FindContraband(index, {})) {
        const fl::Exposure exposure(index, *map, contraband.good);
        // Of the connections in systems where the law looks for the good: with a patrol at the object.
        size_t all[2] = {0, 0}, watched[2] = {0, 0};
        for (size_t i = 0; i < index.universe.jumps.size(); ++i) {
            const fl::Jump& jump = index.universe.jumps[i];
            if (jump.kind == fl::JumpKind::Other)
                continue;
            const fl::SystemPatrols& system = map->systems[static_cast<size_t>(jump.from)];
            const auto lawful = [&](const fl::PatrolStretch& stretch) {
                for (const fl::PatrolStretch::Share& share : stretch.flownBy)
                    if (std::find(contraband.outlawedBy.begin(), contraband.outlawedBy.end(), share.faction) != contraband.outlawedBy.end())
                        return true;
                return false;
            };
            if (std::none_of(system.stretches.begin(), system.stretches.end(), lawful))
                continue;
            const int kind = jump.kind == fl::JumpKind::Gate ? 0 : 1;
            ++all[kind];
            for (const int s : system.places[static_cast<size_t>(map->leaveAt[i])].stretches)
                if (lawful(system.stretches[static_cast<size_t>(s)])) {
                    ++watched[kind];
                    break;
                }
        }
        std::printf("    %s: the law patrols %zu of %zu gates and %zu of %zu holes in systems it patrols\n", Name(index.goodNames, contraband.good),
                    watched[0], all[0], watched[1], all[1]);
        if (all[0] > 0 && all[1] > 0)
            CHECK(watched[0] * all[1] > watched[1] * all[0]);
    }
}

TEST(full_smuggle_systems_spread_over_the_labels)
{
    const fl::PatrolMap* map = Patrols();
    if (map == nullptr)
        return;
    const fl::Index& index = *fulldata::Install();
    // This install's, worked out by a separate script that walks every flight in steps of 200 m.
    const auto near = [&](const char* system, double law, double robbers) {
        const fl::Exposure cardamine(index, *map, index.goods.FindGood("commodity_cardamine"));
        const fl::Watch watch = cardamine.Crossing(index.universe.FindSystem(system));
        CHECK_NEAR(watch.law, law, 0.005);
        CHECK_NEAR(watch.robbers, robbers, 0.005);
    };
    near("Bw09", 1.841, 0.000);
    near("Rh05", 1.735, 0.000);
    near("Iw06", 1.313, 3.694);
    near("Bw05", 0.000, 1.000);
    near("Br05", 0.635, 0.000);
    near("Ku05", 0.639, 1.148);

    for (const fl::Contraband& contraband : fl::FindContraband(index, {})) {
        const auto started = std::chrono::steady_clock::now();
        const fl::Exposure exposure(index, *map, contraband.good);
        std::vector<std::pair<double, int>> order;
        for (size_t i = 0; i < index.universe.systems.size(); ++i)
            order.push_back({exposure.Crossing(static_cast<int>(i)).ChanceOfScan(), static_cast<int>(i)});
        const double took = Since(started);
        std::sort(order.rbegin(), order.rend());
        size_t count[4] = {0, 0, 0, 0};
        std::printf("    %s, everyone who wants it, by the average crossing (worked out in %.1f ms):\n", Name(index.goodNames, contraband.good), took);
        for (const std::pair<double, int>& one : order) {
            const fl::Watch watch = exposure.Crossing(one.second);
            CHECK(watch.passed >= 0.0 && watch.passed <= 1.0 + 1e-12);
            CHECK(exposure.AnyoneLooks(one.second) || watch.Patrols() == 0.0);
            ++count[static_cast<size_t>(watch.Level())];
            if (watch.Patrols() > 0.0)
                std::printf("      %-5s %-16s law %.2f robbers %.2f  %3.0f%%  %s\n", index.universe.systems[static_cast<size_t>(one.second)].nickname.c_str(),
                            Name(index.systemNames, one.second), watch.law, watch.robbers, watch.ChanceOfScan() * 100.0, Label(watch.Level()));
        }
        std::printf("      quiet %zu, watched %zu, heavily watched %zu, not known %zu\n", count[0], count[1], count[2], count[3]);
        CHECK_EQ(count[0] + count[1] + count[2], index.universe.systems.size());  // every file of this install is read
        for (int level = 0; level < 3; ++level)
            CHECK(count[level] > 0);
    }
}

TEST(full_smuggle_contraband_of_this_install)
{
    const fl::Index* index = fulldata::Install();
    if (index == nullptr)
        return;
    const std::vector<fl::Contraband> list = fl::FindContraband(*index, {});
    std::set<std::string> names;
    for (const fl::Contraband& one : list) {
        names.insert(fl::ToLower(index->goods.goods[static_cast<size_t>(one.good)].nickname));
        CHECK(!one.outlawedBy.empty());
        CHECK(!one.sellers.empty() && !one.buyers.empty());
        CHECK(one.sellBase >= 0 && one.offer.marginPerSpace > 0.0);
        CHECK(!fl::Outlawed(*index, one.lawful.good));
        std::printf("    %s: outlawed by %zu, robbed by %zu, sold at %zu bases, bought at %zu; best %s > %s, %g for a unit of space in %d jumps; "
                    "the best lawful good there is %s with %g\n",
                    Name(index->goodNames, one.good), one.outlawedBy.size(), one.robbedBy.size(), one.sellers.size(),
                    one.buyers.size() - one.sellers.size(), Name(index->baseNames, one.buyBase), Name(index->baseNames, one.sellBase),
                    one.offer.marginPerSpace, one.jumps, one.lawful.good >= 0 ? Name(index->goodNames, one.lawful.good) : "(none)", one.lawful.marginPerSpace);
    }
    // This install's: faction_prop.ini lets its lawful factions look for these two and no more.
    CHECK(names == std::set<std::string>({"commodity_alien_artifacts", "commodity_cardamine"}));
}

TEST(full_smuggle_most_engines_cruise_at_the_speed_reckoned_with)
{
    const fl::Index* index = fulldata::Install();
    if (index == nullptr)
        return;
    std::map<double, int> speeds;
    for (const fs::path& file : index->files.equipment) {
        fl::IniFile ini;
        std::string error;
        if (!fl::LoadIni(file, &ini, &error))
            continue;
        for (const fl::IniSection& section : ini.sections)
            if (section.Is("Engine") && section.Num("cruise_speed") > 0.0)
                ++speeds[section.Num("cruise_speed")];
    }
    const auto most = std::max_element(speeds.begin(), speeds.end(), [](const auto& a, const auto& b) { return a.second < b.second; });
    CHECK(most != speeds.end());
    if (most != speeds.end()) {
        std::printf("    %g m/s in %d engines, the most common of %zu cruise speeds\n", most->first, most->second, speeds.size());
        CHECK_NEAR(most->first, fl::kCruiseMetresPerSecond, 1e-9);
    }
}

TEST(full_smuggle_hulls_of_the_ships_a_pilot_can_fly)
{
    // What the page sets the loss in radiation against: the index must have read what the files say.
    const fl::Index* index = fulldata::Install();
    if (index == nullptr)
        return;
    std::set<std::string> ships;
    for (const fl::Good& good : index->goods.goods)
        if (good.category == fl::GoodCategory::ShipHull)
            ships.insert(fl::ToLower(good.ship));
    std::map<double, std::string> hulls;
    for (const fs::path& file : index->files.ships) {
        fl::IniFile ini;
        std::string error;
        if (!fl::LoadIni(file, &ini, &error))
            continue;
        for (const fl::IniSection& section : ini.sections)
            if (section.Is("Ship") && ships.count(fl::ToLower(std::string(section.Str("nickname")))) != 0) {
                hulls[section.Num("hit_pts")] = std::string(section.Str("nickname"));
                const int ship = index->goods.FindShip(section.Str("nickname"));
                CHECK(ship >= 0 && index->goods.ships[static_cast<size_t>(ship)].hullPoints == section.Num("hit_pts"));
            }
    }
    CHECK(!hulls.empty());
    if (hulls.empty())
        return;
    std::printf("    from %g (%s) to %g (%s)\n", hulls.begin()->first, hulls.begin()->second.c_str(), hulls.rbegin()->first, hulls.rbegin()->second.c_str());
    CHECK(fl::kHullToSpare < hulls.begin()->first);  // so by the number a way that is not marked costs none of them the ship

    namespace sm = tv::ui::smuggling;
    fl::RunOffer offer;
    offer.run.good = offer.run.buyBase = offer.run.sellBase = 0;  // whichever
    for (fl::Way& way : offer.run.ways) {
        way.legs.resize(1);  // else there is no such way
        way.legs[0].flights.resize(1);  // else part of it is not known
        way.hullDamage = 5000.0;
    }
    std::string said;
    for (const sm::Phrase& phrase : sm::RunWords(sm::MakeAsker(*index, nullptr, nullptr, nullptr), offer))
        said += phrase.text + "\n";
    CHECK(said.find("takes a lot off the ship on every way (about 5,000), by estimate.") != std::string::npos);
    said.clear();
    for (const sm::Lesson& lesson : sm::HowItWorks(index))
        for (const std::string& point : lesson.points)
            said += point + "\n";
    CHECK(said.find("The ships you can fly have hulls of " + fl::FormatNumber(hulls.begin()->first) + " to " + fl::FormatNumber(hulls.rbegin()->first) + ".") != std::string::npos);
}

TEST(full_smuggle_the_three_ways_keep_their_promises)
{
    const fl::PatrolMap* map = Patrols();
    if (map == nullptr)
        return;
    const fl::Index& index = *fulldata::Install();
    const fl::HopTable hops = fl::CountHops(index.universe, fl::JumpFilter());
    for (const fl::Contraband& contraband : fl::FindContraband(index, {})) {
        auto started = std::chrono::steady_clock::now();
        const fl::Exposure exposure(index, *map, contraband.good);
        const fl::WayFinder finder(index, exposure, {});
        const double setUp = Since(started);
        double took = 0.0, longest = 0.0;
        size_t runs = 0, different = 0, straight = 0;
        for (const fl::Dealer& seller : contraband.sellers) {
            for (const fl::Dealer& buyer : contraband.buyers) {
                started = std::chrono::steady_clock::now();
                const fl::SmugglingRun run = finder.Plan(seller.base, buyer.base);
                const double one = Since(started);
                took += one;
                longest = std::max(longest, one);
                ++runs;
                const fl::Way& shortest = run.By(fl::WayChoice::Shortest);
                const fl::Way& quietest = run.By(fl::WayChoice::Quietest);
                const fl::Way& balanced = run.By(fl::WayChoice::Balanced);
                const int jumps = hops.Count(index.universe.bases[static_cast<size_t>(seller.base)].system,
                                             index.universe.bases[static_cast<size_t>(buyer.base)].system);
                CHECK_EQ(shortest.Found(), jumps >= 0);
                if (!shortest.Found())
                    continue;
                CHECK_EQ(shortest.jumps, jumps);
                CHECK(quietest.Found() && balanced.Found());
                // 1e-3: what haste may weigh. The quietest passes up a tenth of a patrol on each leg to stay in the lane.
                CHECK(balanced.watch.Patrols() + balanced.jumps <= shortest.watch.Patrols() + shortest.jumps + 1e-3);
                CHECK(quietest.watch.Patrols() + 0.05 * quietest.jumps <= balanced.watch.Patrols() + 0.05 * balanced.jumps + 1e-3);
                CHECK(quietest.watch.Patrols() + 0.05 * quietest.jumps <= shortest.watch.Patrols() + 0.05 * shortest.jumps + 1e-3);
                // The legs hang together, and add up to the whole.
                for (const fl::Way& way : run.ways) {
                    fl::Watch sum;
                    for (size_t i = 0; i < way.legs.size(); ++i) {
                        sum.Add(way.legs[i].watch);
                        double patrols = 0.0;
                        for (const fl::WayLeg::Seen& seen : way.legs[i].seen)
                            patrols += seen.who.patrols;
                        CHECK_NEAR(patrols, way.legs[i].watch.Patrols(), 1e-6);
                        if (i + 1 < way.legs.size()) {
                            const fl::Jump& jump = index.universe.jumps[static_cast<size_t>(way.legs[i].leaveBy)];
                            CHECK(jump.from == way.legs[i].system && jump.to == way.legs[i + 1].system && way.legs[i + 1].arriveBy == way.legs[i].leaveBy);
                        }
                    }
                    CHECK_NEAR(sum.Patrols(), way.watch.Patrols(), 1e-9);
                }
                different += !fl::SameWay(shortest, quietest);
                for (const fl::WayLeg& leg : quietest.legs)
                    if (leg.straight) {
                        ++straight;
                        break;
                    }
            }
        }
        std::printf("    %s: made ready in %.1f ms; %zu runs, three ways each, %.2f ms a run (longest %.2f); the quietest differs in %zu and leaves a lane in %zu\n",
                    Name(index.goodNames, contraband.good), setUp, runs, runs > 0 ? took / static_cast<double>(runs) : 0.0, longest, different, straight);
        // With gates watched and holes mostly not, there is nearly always something to choose.
        CHECK(runs > 0 && different * 2 > runs && straight * 2 > runs);
    }
}

TEST(full_smuggle_talk_names_the_goods_and_never_runs_ahead)
{
    const fl::Index* index = fulldata::Install();
    if (index == nullptr)
        return;
    fl::Lore lore;
    fl::LoadLore(index->files.dataDir, &lore);
    const std::vector<int> goods = Goods(fl::FindContraband(*index, {}));
    const auto started = std::chrono::steady_clock::now();
    const std::vector<fl::Mention> mentions = fl::FindMentions(*index, lore, goods);
    std::printf("    %zu rumours name a contraband good, found in %.0f ms\n", mentions.size(), Since(started));
    CHECK(!mentions.empty());
    for (const int good : goods) {
        // Counted by hand, without fl::Names: every rumour of a base that is somewhere, with the good's
        // name in it as it is written in the game's list of goods.
        const std::string name = fl::ToLower(Name(index->goodNames, good));
        size_t inTheFiles = 0, found = 0;
        for (const fl::BaseLore& base : lore.bases)
            if (index->universe.FindBase(base.base) >= 0)
                for (const fl::Rumour& rumour : base.rumours)
                    inTheFiles += fl::ToLower(index->resources->Infocard(rumour.ids)).find(name) != std::string::npos;
        for (const fl::Mention& mention : mentions)
            found += mention.good == good && fl::ToLower(index->resources->Infocard(lore.bases[mention.loreBase].rumours[mention.rumour].ids)).find(name) != std::string::npos;
        CHECK_EQ(found, inTheFiles);
        for (const char* point : {"mission_01a_loaded", "mission_05_loaded", "mission_end"}) {
            const int reached = fl::StoryPoint(point);
            const std::vector<fl::Heard> heard = fl::HeardAbout(*index, lore, mentions, good, {}, reached);
            std::printf("    %s: %zu to hear at %s\n", Name(index->goodNames, good), heard.size(), point);
            CHECK(!heard.empty());
        }
        for (const fl::Mention& mention : mentions) {
            const fl::Rumour& rumour = lore.bases[mention.loreBase].rumours[mention.rumour];
            const int from = fl::StoryPoint(rumour.from);
            if (mention.good != good || from <= 0)
                continue;
            for (const fl::Heard& one : fl::HeardAbout(*index, lore, {mention}, good, {}, from - 1))
                testing::Fail(__FILE__, __LINE__, std::string("told too early at ") + Name(index->baseNames, one.base));
            ++testing::g_checks;
        }
    }
}

// Where nobody ever finds anything, many runs bring exactly as much for each jump: those keep their places
// by good, then by where it is bought and sold, so that the list looks the same each time it is made.
TEST(full_smuggle_runs_that_tie_keep_their_order)
{
    const fl::PatrolMap* map = Patrols();
    if (map == nullptr)
        return;
    fl::PatrolMap blind = *map;
    for (fl::PatrolMap::Habit& habit : blind.habits)
        habit.scanChance = 0.0;
    fl::RunQuery query;
    query.hold = 50;
    query.limit = 1000;
    const std::vector<fl::RunOffer> runs = fl::BestRuns(*fulldata::Install(), blind, fl::TradeRules(), query);
    int ties = 0;
    for (size_t i = 1; i < runs.size(); ++i) {
        const fl::RunOffer &a = runs[i - 1], &b = runs[i];
        CHECK(a.WorthIt() && b.WorthIt() && a.expectedPerJump >= b.expectedPerJump);
        if (a.expectedPerJump != b.expectedPerJump || a.expected != b.expected)
            continue;
        ++ties;
        CHECK(std::make_tuple(a.run.good, a.run.buyBase, a.run.sellBase) < std::make_tuple(b.run.good, b.run.buyBase, b.run.sellBase));
    }
    std::printf("    %zu runs, %d tie with the one before\n", runs.size(), ties);
    CHECK(ties > 0);
}

TEST(full_smuggle_runs_for_the_player_of_the_newest_save)
{
    const fl::PatrolMap* map = Patrols();
    if (map == nullptr)
        return;
    const fl::Index& index = *fulldata::Install();
    const Player* player = Newest(index);
    if (player == nullptr)
        return;
    const fl::Situation& pilot = player->pilot;
    std::printf("    in %s, hold %d, %.0f credits\n", Name(index.systemNames, pilot.system), pilot.hold, pilot.money);

    const std::vector<fl::Contraband> list = fl::FindContraband(index, player->rules);
    for (const fl::Contraband& one : list) {
        std::printf("    %s\n", Name(index.goodNames, one.good));
        for (const fl::Dealer& dealer : one.sellers)
            std::printf("      sold at %s in %s for %.0f%s%s%s\n", Name(index.baseNames, dealer.base),
                        Name(index.systemNames, index.universe.bases[static_cast<size_t>(dealer.base)].system), dealer.price,
                        dealer.canDock ? "" : ", cannot dock", dealer.refusal.level ? ", level too low" : "", dealer.refusal.standing ? ", standing too low" : "");
        for (const fl::Dealer& dealer : one.buyers)
            if (!dealer.sells)
                std::printf("      bought at %s in %s for %.0f%s%s\n", Name(index.baseNames, dealer.base),
                            Name(index.systemNames, index.universe.bases[static_cast<size_t>(dealer.base)].system), dealer.price,
                            dealer.canDock ? "" : ", cannot dock", dealer.unlawful ? ", a fence" : "");
        for (const fl::Dealer& dealer : one.buyers)
            CHECK(player->known.Base(dealer.base));
    }

    fl::RunQuery query;
    query.hold = pilot.hold;
    query.credits = pilot.money;
    query.fromSystem = pilot.system;
    struct Round {
        bool skipHostile, everything;
    };
    for (const Round round : {Round{false, false}, Round{true, false}, Round{false, true}}) {
        fl::TradeRules rules = player->rules;
        rules.skipHostile = round.skipHostile;
        if (round.everything)
            rules.known = nullptr;
        query.limit = 2;
        const auto started = std::chrono::steady_clock::now();
        const std::vector<fl::RunOffer> runs = fl::BestRuns(index, *map, rules, query);
        std::printf("    best runs, %s%s, found in %.1f ms: %zu\n", round.skipHostile ? "bases that let the pilot dock" : "any base",
                    round.everything ? ", on the whole map" : "", Since(started), runs.size());
        // What a pilot knows may hold no run; the whole map has some for anybody who can pay for a unit.
        CHECK(!round.everything || pilot.money < 1000.0 || runs.size() == 2);
        for (const fl::RunOffer& offer : runs) {
            CHECK(offer.units > 0 && offer.cost <= pilot.money + 1e-6);
            CHECK(round.everything || (player->known.Base(offer.run.buyBase) && player->known.Base(offer.run.sellBase)));
            std::printf("    %d %s: %s (%.0f) > %s (%.0f), %d jumps away; costs %.0f, brings %.0f, on the average %.0f, %.0f a jump\n", offer.units,
                        Name(index.goodNames, offer.run.good), Name(index.baseNames, offer.run.buyBase), offer.offer.buyPrice,
                        Name(index.baseNames, offer.run.sellBase), offer.offer.sellPrice, offer.approach, offer.cost, offer.profit, offer.expected,
                        offer.expectedPerJump);
            if (offer.back.good >= 0)
                std::printf("      back with %d %s for %.0f\n", offer.backUnits, Name(index.goodNames, offer.back.good), offer.backProfit);
            Print(index, "shortest", offer.run.By(fl::WayChoice::Shortest));
            Print(index, "quietest", offer.run.By(fl::WayChoice::Quietest));
            Print(index, "balanced", offer.run.By(fl::WayChoice::Balanced));
            for (const fl::Way& way : offer.run.ways)
                for (const fl::WayLeg& leg : way.legs)
                    if (leg.leaveBy >= 0) {
                        CHECK(round.everything || player->known.Jump(leg.leaveBy));
                        CHECK_EQ(static_cast<int>(pilot.closedJumps[static_cast<size_t>(leg.leaveBy)]), 0);
                    }
        }
    }

    fl::Lore lore;
    fl::LoadLore(index.files.dataDir, &lore);
    const std::vector<fl::Mention> mentions = fl::FindMentions(index, lore, Goods(list));
    const int reached = fl::StoryReached(pilot.mission, pilot.missionNum);
    for (const fl::Contraband& one : list) {
        const std::vector<fl::Heard> heard = fl::HeardAbout(index, lore, mentions, one.good, player->rules, reached);
        size_t told = 0;
        for (const fl::Heard& rumour : heard) {
            CHECK(player->known.Base(rumour.base));
            told += rumour.told;
        }
        std::printf("    %s: %zu rumours at bases the pilot knows, %zu would be told now\n", Name(index.goodNames, one.good), heard.size(), told);
        if (!heard.empty())
            std::printf("      at %s: %s\n", Name(index.baseNames, heard[0].base), index.resources->Infocard(heard[0].text).c_str());
    }
}
