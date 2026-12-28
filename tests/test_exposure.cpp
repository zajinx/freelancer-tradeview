// Where the patrols fly and how watched that makes a flight, on the made-up install under
// tests/fixtures/smuggle. Its system files say in words where each path lies; the distances
// below are worked out from those by hand.
#include "testing.h"
#include "fixtures/smuggle/install.h"

#include "fldata/exposure.h"

#include <cmath>

using namespace smuggle_install;

namespace {

const fl::PatrolMap& Patrols()
{
    static fl::PatrolMap map;
    static bool loaded = false;
    if (!loaded) {
        fl::LoadPatrols(Made(), &map);
        loaded = true;
    }
    return map;
}

const fl::SystemPatrols& In(const char* system)
{
    static const fl::SystemPatrols none;
    const size_t i = static_cast<size_t>(System(system));
    CHECK(i < Patrols().systems.size());
    return i < Patrols().systems.size() ? Patrols().systems[i] : none;
}

const fl::PatrolStretch& Stretch(const char* system, const char* path)
{
    static const fl::PatrolStretch none;
    for (const fl::PatrolStretch& stretch : In(system).stretches)
        if (stretch.path == path)
            return stretch;
    testing::Fail(__FILE__, __LINE__, std::string("no path ") + path + " in " + system);
    return none;
}

int Spot(const std::vector<int>& list, int i)
{
    return i >= 0 && static_cast<size_t>(i) < list.size() ? list[static_cast<size_t>(i)] : -1;
}

// From where one jump lets a ship out to where the next one takes it.
const fl::Passage& Between(const char* arriveBy, const char* leaveBy, bool straight = false)
{
    static const fl::Passage none;
    const int in = Jump(arriveBy), out = Jump(leaveBy);
    CHECK(in >= 0 && out >= 0);
    if (in < 0 || out < 0)
        return none;
    const size_t system = static_cast<size_t>(Made().universe.jumps[static_cast<size_t>(out)].from);
    const fl::Passage* flight = system < Patrols().systems.size()
        ? Patrols().systems[system].Find(Spot(Patrols().arriveAt, in), Spot(Patrols().leaveAt, out), straight) : nullptr;
    CHECK(flight != nullptr);
    return flight != nullptr ? *flight : none;
}

const fl::Watcher* Find(const std::vector<fl::Watcher>& watchers, const char* faction)
{
    for (const fl::Watcher& watcher : watchers)
        if (watcher.faction == Faction(faction))
            return &watcher;
    return nullptr;
}

fl::Situation Regarded(const char* faction, double standing)
{
    fl::Situation pilot;
    pilot.standing[faction] = standing;
    return pilot;
}

}  // namespace

// --- what a patrol does -------------------------------------------------------------------------

TEST(exposure_standing_never_keeps_the_law_from_scanning)
{
    CHECK(fl::WhenMet(true, 1.0) == fl::Meeting::Scans);
    CHECK(fl::WhenMet(true, 0.0) == fl::Meeting::Scans);
    CHECK(fl::WhenMet(true, -0.59) == fl::Meeting::Scans);
    CHECK(fl::WhenMet(true, -0.6) == fl::Meeting::Attacks);
}

TEST(exposure_robbers_spare_those_they_like)
{
    CHECK(fl::WhenMet(false, 0.21) == fl::Meeting::LeavesAlone);
    CHECK(fl::WhenMet(false, 0.2) == fl::Meeting::Scans);
    CHECK(fl::WhenMet(false, -0.59) == fl::Meeting::Scans);
    CHECK(fl::WhenMet(false, -0.7) == fl::Meeting::Attacks);
}

TEST(exposure_labels_follow_the_chance_of_a_scan)
{
    CHECK(fl::LevelAt(0.0) == fl::WatchLevel::Quiet);
    CHECK(fl::LevelAt(0.19) == fl::WatchLevel::Quiet);
    CHECK(fl::LevelAt(0.2) == fl::WatchLevel::Watched);
    CHECK(fl::LevelAt(0.49) == fl::WatchLevel::Watched);
    CHECK(fl::LevelAt(0.5) == fl::WatchLevel::HeavilyWatched);
    CHECK(fl::LevelAt(1.0) == fl::WatchLevel::HeavilyWatched);
}

TEST(exposure_what_is_not_known_is_not_quiet)
{
    fl::Watch watch;
    CHECK(watch.Level() == fl::WatchLevel::Quiet && watch.Weight() == 0.0 && watch.Odds() == 1.0);
    watch.notKnown = 1;
    CHECK(watch.Level() == fl::WatchLevel::NotKnown);
    // It weighs as much as what would be called heavily watched, and nothing of it is told as a number.
    CHECK_NEAR(watch.Weight(), 2.0, 1e-9);
    CHECK_NEAR(watch.Odds(), 0.49, 1e-9);
    CHECK(fl::LevelAt(1.0 - watch.Odds()) == fl::WatchLevel::HeavilyWatched);
    CHECK_NEAR(watch.Patrols(), 0.0, 1e-9);
    CHECK_NEAR(watch.ChanceOfScan(), 0.0, 1e-9);
    fl::Watch both;
    both.Add(watch);
    both.Add(watch);
    CHECK_EQ(both.notKnown, 2);
    CHECK_NEAR(both.Weight(), 4.0, 1e-9);
    // What is known to be watched as much as that is so, whatever the rest is like.
    both.passed = 0.4;
    CHECK(both.Level() == fl::WatchLevel::HeavilyWatched);
    both.passed = 0.7;
    CHECK(both.Level() == fl::WatchLevel::NotKnown);
}

TEST(exposure_adds_up_flights)
{
    fl::Watch one;
    one.law = 1.0;
    one.passed = 0.7;
    fl::Watch two;
    two.law = 0.5;
    two.robbers = 1.0;
    two.passed = 0.5;
    one.Add(two);
    CHECK_NEAR(one.law, 1.5, 1e-9);
    CHECK_NEAR(one.robbers, 1.0, 1e-9);
    CHECK_NEAR(one.Patrols(), 2.5, 1e-9);
    CHECK_NEAR(one.ChanceOfScan(), 0.65, 1e-9);
}

// --- reading the paths ----------------------------------------------------------------------------

TEST(exposure_reads_only_paths_on_which_somebody_scans)
{
    // Not "trade" (freighters of people who look for nothing), not "roam" (the navy's, whose encounter
    // does not fly the path: behavior = wander), not "lost" (whoever flies it looks for nothing), not the star.
    CHECK_EQ(In("Sb01").stretches.size(), size_t(4));
    for (const fl::PatrolStretch& stretch : In("Sb01").stretches)
        CHECK(stretch.path == "navy" || stretch.path == "police" || stretch.path == "middle" || stretch.path == "robbers");
    CHECK_EQ(In("Sa01").stretches.size(), size_t(0));  // law_p's zone there is open space
    CHECK_EQ(In("Sc01").stretches.size(), size_t(1));
}

TEST(exposure_counts_freighters_on_a_path_when_their_people_look)
{
    // In the real game's files a convoy flies its trade path by behavior = patrol_path, like any patrol,
    // and nothing else that decides about scanning asks what the ships are.
    const fl::PatrolStretch& convoy = Stretch("Sh01", "convoy");
    CHECK(convoy.flownBy.size() == 1 && convoy.flownBy[0].faction == Faction("law_n_grp"));
    // The number after the encounter (0.29) is a weight, and this one is weighed against nothing.
    CHECK(convoy.flownBy.size() == 1 && std::fabs(convoy.flownBy[0].part - 1.0) < 1e-9);
    CHECK_NEAR(convoy.metresPerPatrol, 32550.0, 0.01);
}

TEST(exposure_says_what_it_could_not_read)
{
    // Sh01 has a path of the navy's whose encounter has no file. In Sb01 the same file is missing for
    // people who look for nothing: that hides nobody.
    CHECK(!In("Sh01").known);
    CHECK(In("Sb01").known && In("Sa01").known);
    int told = 0;
    for (const std::string& warning : Patrols().warnings) {
        told += warning.find("lost_test") != std::string::npos;
        CHECK(warning.find('\\') == std::string::npos && warning.find('/') == std::string::npos);  // the file's name, not where it lies
    }
    CHECK_EQ(told, 1);

    const fl::Exposure spice(Made(), Patrols(), Good("commodity_spice"));
    CHECK(spice.Crossing(System("Sh01")).Level() == fl::WatchLevel::NotKnown);
    CHECK(spice.Crossing(System("Sa01")).Level() == fl::WatchLevel::Quiet);
    CHECK(spice.Crossing(-1).Level() == fl::WatchLevel::NotKnown);
    CHECK(spice.Through(-1).Level() == fl::WatchLevel::NotKnown);

    // A connection of which one end is nowhere, or lies in a system that could not be read.
    fl::PatrolMap holed = Patrols();
    holed.arriveAt[static_cast<size_t>(Jump("Sa01_to_Se01"))] = -1;
    holed.systems[static_cast<size_t>(System("Sg01"))].known = false;
    const fl::Exposure other(Made(), holed, Good("commodity_spice"));
    CHECK_EQ(other.Through(Jump("Sa01_to_Se01")).notKnown, 1);
    CHECK_EQ(other.Through(Jump("Se01_to_Sg01")).notKnown, 1);
    CHECK_EQ(other.Through(Jump("Sa01_to_Sc01")).notKnown, 0);
    CHECK_EQ(other.Along(System("Sg01"), fl::Passage()).notKnown, 1);
}

TEST(exposure_tells_a_star_from_what_only_wears_the_hull)
{
    const auto across = [](const char* arriveBy, const char* leaveBy) -> const fl::Passage& { return Between(arriveBy, leaveBy); };
    // 5 km of radiation at 320 m/s and 100 a second: more than the weakest hull can take.
    const fl::Passage& radiation = across("Sa01_to_Se01", "Se01_to_Sg01");
    CHECK(!radiation.danger && !radiation.Safe());
    CHECK_NEAR(radiation.hullDamage, 1562.5, 0.1);
    CHECK_EQ(radiation.hullAtEnds, 0.0);  // it can be flown round
    // 10 km of a thin cloud, at 10 a second.
    const fl::Passage& cloud = across("Se01_to_Sg01", "Sg01_to_Sf01");
    CHECK(!cloud.danger && cloud.Safe());
    CHECK_NEAR(cloud.hullDamage, 312.5, 0.1);
    const fl::Passage& clear = across("Sa01_to_Sc01", "Sc01_to_Sf01");
    CHECK(clear.Safe() && clear.hullDamage == 0.0);
}

TEST(exposure_counts_what_wears_the_hull_where_a_flight_begins_or_ends_in_it)
{
    const fl::SystemPatrols& system = In("Sk01");
    const auto flight = [&system](const char* from, const char* to) -> const fl::Passage& {
        static const fl::Passage none;
        const fl::Passage* const found = system.Find(Spot(Patrols().baseAt, Base(from)), Spot(Patrols().baseAt, Base(to)), false);
        CHECK(found != nullptr);
        return found != nullptr ? *found : none;
    };
    // Of the zones a ship is in the game asks the smallest one that does anything to it, and no other. So the cloud
    // counts once though it is there twice, next to nothing is lost in the 500 m round the base, and nothing where
    // the scanners are blind: from the first base north 15.5 km at 50 a second, from it south 11.5 km.
    const double shelter = 500.0 / 320.0 * 0.1;
    const fl::Passage& out = flight("Sk01_01_Base", "Sk01_02_Base");
    CHECK_NEAR(out.hullDamage, 15500.0 / 320.0 * 50.0 + shelter, 0.1);
    CHECK(!out.danger && !out.Safe());
    CHECK_NEAR(out.hullAtEnds, out.hullDamage, 0.1);  // and this cannot
    CHECK_NEAR(flight("Sk01_02_Base", "Sk01_01_Base").hullDamage, out.hullDamage, 0.1);  // the other way round the same
    CHECK_NEAR(flight("Sk01_01_Base", "Sk01_03_Base").hullDamage, 11500.0 / 320.0 * 50.0 + shelter, 0.1);  // never out of it
    CHECK_NEAR(flight("Sk01_02_Base", "Sk01_03_Base").hullDamage, 27000.0 / 320.0 * 50.0 + 2.0 * shelter, 0.1);
    // Whoever goes to a planet cannot stay clear of it: that is no danger to speak of.
    const fl::Passage& planet = flight("Sk01_02_Base", "Sk01_04_Base");
    CHECK(planet.Safe() && planet.hullDamage == 0.0);

    // A zone that only changes the drag is no shelter from the cloud: to count, its drag would have to be below 1, and
    // the game makes 1 of any such when it reads the file.
    CHECK_NEAR(flight("Sk01_01_Base", "Sk01_05_Base").hullDamage, (std::sqrt(2.0) * 12000.0 - 500.0) / 320.0 * 50.0 + shelter, 0.1);
}

TEST(exposure_counts_the_cloud_for_whoever_flies_round_the_star_in_it)
{
    // 12 km from base to base, 4 of them through the middle of a star. Nobody flies those: round it is half a
    // circle, and in the cloud all the time. To say less than that would be to say too little.
    const fl::SystemPatrols& system = In("Sk01");
    const int a = Spot(Patrols().baseAt, Base("Sk01_03_Base")), b = Spot(Patrols().baseAt, Base("Sk01_05_Base"));
    const fl::Passage *there = system.Find(a, b, false), *back = system.Find(b, a, false);
    CHECK(there != nullptr && back != nullptr);
    if (there == nullptr || back == nullptr)
        return;
    const double pi = 3.14159265358979;
    const double round = (8000.0 + 4000.0 * pi / 2.0) / 320.0 * 50.0;
    CHECK(there->danger && !there->Safe());
    CHECK(there->hullDamage >= round - 0.01);
    CHECK_NEAR(there->hullDamage, round, 1.0);
    CHECK_NEAR(there->hullAtEnds, there->hullDamage, 0.01);
    CHECK_NEAR(back->hullDamage, there->hullDamage, 0.01);
    CHECK_NEAR(there->openMetres, 12000.0, 0.01);  // as the crow flies, as everywhere
}

TEST(exposure_puts_a_path_where_its_zone_lies)
{
    const fl::PatrolStretch& navy = Stretch("Sb01", "navy");  // turned to lie along z
    CHECK_NEAR(navy.from.x, -50000.0, 0.01);
    CHECK_NEAR(navy.to.x, -50000.0, 0.01);
    CHECK_NEAR(std::fabs(navy.from.z - navy.to.z), 4000.0, 0.01);
    CHECK_NEAR(navy.from.z + navy.to.z, 0.0, 0.01);

    const fl::PatrolStretch& middle = Stretch("Sb01", "middle");  // turned to lie along x
    CHECK_NEAR(std::fabs(middle.from.x - middle.to.x), 20000.0, 0.01);
    CHECK_NEAR(middle.from.z, 0.0, 0.01);

    // Turned twice: down, then a quarter of the half circle to the side. It runs from (-293, 0,
    // -707) to (-1707, 0, 707).
    const fl::PatrolStretch& mixed = Stretch("Sc01", "mixed");
    const fl::SpacePoint& east = mixed.from.x > mixed.to.x ? mixed.from : mixed.to;
    const fl::SpacePoint& west = mixed.from.x > mixed.to.x ? mixed.to : mixed.from;
    CHECK_NEAR(east.x, -292.9, 0.1);
    CHECK_NEAR(east.z, -707.1, 0.1);
    CHECK_NEAR(west.x, -1707.1, 0.1);
    CHECK_NEAR(west.z, 707.1, 0.1);
}

TEST(exposure_knows_whose_patrols_a_path_has)
{
    const fl::PatrolStretch& navy = Stretch("Sb01", "navy");
    CHECK_EQ(navy.flownBy.size(), size_t(1));
    if (navy.flownBy.size() == 1) {
        CHECK_EQ(navy.flownBy[0].faction, Faction("law_n_grp"));
        CHECK_NEAR(navy.flownBy[0].part, 1.0, 1e-9);
    }
    CHECK_NEAR(navy.metresPerPatrol, 32550.0, 0.01);  // 3 ships wanted, 90 seconds: 90 s at 320 m/s, and 3,750 m

    // The numbers after the encounters, 0.1 for the freighters and 0.3 for the patrols, are weights
    // against each other: three in four groups are patrols. (As chances they would leave six times in
    // ten nobody at all, and 0.1 here.) A third of those each fly for law_n, law_p and the corporation,
    // which looks for nothing and so is not listed.
    const fl::PatrolStretch& mixed = Stretch("Sc01", "mixed");
    CHECK_EQ(mixed.flownBy.size(), size_t(2));
    for (const fl::PatrolStretch::Share& share : mixed.flownBy)
        CHECK_NEAR(share.part, 0.25, 1e-9);
    CHECK_NEAR(mixed.metresPerPatrol, 9510.0, 0.01);  // 5 ships, 30 seconds
}

TEST(exposure_reads_how_factions_scan)
{
    CHECK_EQ(Patrols().habits.size(), Made().factions.factions.size());
    if (Patrols().habits.size() != Made().factions.factions.size())
        return;
    const auto habit = [](const char* faction) { return Patrols().habits[static_cast<size_t>(Faction(faction))]; };
    CHECK_NEAR(habit("law_n_grp").scanChance, 0.3, 1e-9);
    CHECK(habit("law_n_grp").announces);
    CHECK_NEAR(habit("law_p_grp").scanChance, 0.5, 1e-9);
    CHECK(habit("law_p_grp").announces);  // not said: the game's own default
    CHECK(!habit("fc_rob_grp").announces);
    CHECK_NEAR(habit("fc_foe_grp").scanChance, 1.0, 1e-9);  // not said: the game's own default
}

TEST(exposure_docks_at_the_ring_of_a_planet)
{
    const auto at = [](const char* base) {
        const int place = Spot(Patrols().baseAt, Base(base));
        const std::vector<fl::Spot>& places = In("Sa01").places;
        return place >= 0 && static_cast<size_t>(place) < places.size() ? places[static_cast<size_t>(place)].object : std::string();
    };
    CHECK_EQ(at("Sa01_02_Base"), std::string("Sa01_02_ring"));
    CHECK_EQ(at("Sa01_01_Base"), std::string("Sa01_01"));
}

TEST(exposure_places_every_connection)
{
    CHECK_EQ(Patrols().leaveAt.size(), Made().universe.jumps.size());
    CHECK_EQ(Patrols().arriveAt.size(), Made().universe.jumps.size());
    for (size_t i = 0; i < Patrols().leaveAt.size(); ++i)
        CHECK(Patrols().leaveAt[i] >= 0 && Patrols().arriveAt[i] >= 0);
    CHECK(In("Sb01").Find(-1, 0, false) == nullptr);
    CHECK(In("Sb01").Find(0, 99, false) == nullptr);
}

// --- flights ----------------------------------------------------------------------------------------

TEST(exposure_takes_the_trade_lane_where_it_is_faster)
{
    const fl::Passage& lane = Between("Sa01_to_Sb01", "Sb01_to_Sd01");
    CHECK_NEAR(lane.openMetres, 10000.0, 0.01);  // 5 km up to the lane, 5 km back from it
    CHECK_NEAR(lane.laneMetres, 100000.0, 0.01);
    const fl::Passage& straight = Between("Sa01_to_Sb01", "Sb01_to_Sd01", true);
    CHECK_NEAR(straight.openMetres, 100000.0, 0.01);
    CHECK_NEAR(straight.laneMetres, 0.0, 0.01);
    CHECK(!straight.danger);
}

TEST(exposure_warns_of_a_star_in_the_way)
{
    const fl::SystemPatrols& system = In("Sd01");
    const int base = Spot(Patrols().baseAt, Base("Sd01_01_Base"));
    const fl::Passage* past = system.Find(Spot(Patrols().arriveAt, Jump("Sb01_to_Sd01")), base, true);
    const fl::Passage* clear = system.Find(Spot(Patrols().arriveAt, Jump("Sf01_to_Sd01")), base, true);
    CHECK(past != nullptr && past->danger);
    CHECK(clear != nullptr && !clear->danger);
}

TEST(exposure_counts_patrols_where_a_ship_turns_up_and_in_open_flight)
{
    const fl::Exposure spice(Made(), Patrols(), Good("commodity_spice"));
    std::vector<fl::Watcher> watchers;
    const fl::Watch lane = spice.Along(System("Sb01"), Between("Sa01_to_Sb01", "Sb01_to_Sd01"), &watchers);
    // The law: one at the gate, one where the lane ends, and open flight beside the first for
    // 4,500 m and beside the second for 500 m. The path across the middle is passed in the lane.
    CHECK_NEAR(lane.law, 2.0 + 5000.0 / 32550.0, 1e-4);
    CHECK_NEAR(lane.robbers, 2500.0 / 32550.0, 1e-4);  // nobody turns up there: the ship only comes near
    const double navy = 1.0 + 4500.0 / 32550.0, police = 1.0 + 500.0 / 32550.0;
    CHECK_NEAR(lane.passed, std::pow(0.7, navy + lane.robbers) * std::pow(0.5, police), 1e-4);
    CHECK(lane.Level() == fl::WatchLevel::HeavilyWatched);

    CHECK_EQ(watchers.size(), size_t(3));
    const fl::Watcher* first = Find(watchers, "law_n_grp");
    const fl::Watcher* second = Find(watchers, "law_p_grp");
    const fl::Watcher* robbers = Find(watchers, "fc_rob_grp");
    CHECK(first != nullptr && second != nullptr && robbers != nullptr);
    if (first == nullptr || second == nullptr || robbers == nullptr)
        return;
    CHECK_NEAR(first->patrols, navy, 1e-4);
    CHECK_NEAR(second->patrols, police, 1e-4);
    CHECK(first->whereItBegins && !first->atLaneEnds && first->inTheOpen);
    CHECK(!second->whereItBegins && second->atLaneEnds && second->inTheOpen);
    CHECK(!robbers->whereItBegins && !robbers->atLaneEnds && robbers->inTheOpen);
    CHECK(first->lawful && !robbers->lawful);
    CHECK_EQ(first->keenness, 2);
    CHECK_EQ(second->keenness, 1);
    CHECK(watchers[2].faction == Faction("fc_rob_grp"));  // the law comes first
}

TEST(exposure_straight_across_meets_what_the_lane_passes)
{
    const fl::Exposure spice(Made(), Patrols(), Good("commodity_spice"));
    const fl::Watch across = spice.Along(System("Sb01"), Between("Sa01_to_Sb01", "Sb01_to_Sd01", true));
    CHECK_NEAR(across.law, 1.0 + (2500.0 + 25000.0) / 32550.0, 1e-4);
    CHECK_NEAR(across.robbers, 2500.0 / 32550.0, 1e-4);
}

TEST(exposure_counts_only_the_scanning_part_of_a_mixed_path)
{
    const fl::Exposure spice(Made(), Patrols(), Good("commodity_spice"));
    const fl::Watch watch = spice.Along(System("Sc01"), Between("Sa01_to_Sc01", "Sc01_to_Sf01"));
    // Half a patrol where the ship comes out, and half of one for every 9,510 m of the 2,533.7 m
    // it takes to get out of reach.
    CHECK_NEAR(watch.law, 0.5 + 0.5 * 2533.7 / 9510.0, 1e-3);
    CHECK_NEAR(watch.robbers, 0.0, 1e-9);
}

TEST(exposure_depends_on_the_good)
{
    // Only law_p minds relics, and only robbers want ore. Nobody looks for grain.
    const fl::Passage& flight = Between("Sa01_to_Sb01", "Sb01_to_Sd01");
    const int system = System("Sb01");
    const fl::Watch relics = fl::Exposure(Made(), Patrols(), Good("commodity_relics")).Along(system, flight);
    CHECK_NEAR(relics.law, 1.0 + 500.0 / 32550.0, 1e-4);
    CHECK_NEAR(relics.robbers, 0.0, 1e-9);
    const fl::Watch ore = fl::Exposure(Made(), Patrols(), Good("commodity_ore")).Along(system, flight);
    CHECK_NEAR(ore.law, 0.0, 1e-9);
    CHECK_NEAR(ore.robbers, 2500.0 / 32550.0, 1e-4);
    const fl::Exposure grain(Made(), Patrols(), Good("commodity_grain"));
    CHECK_NEAR(grain.Along(system, flight).ChanceOfScan(), 0.0, 1e-9);
    CHECK(!grain.AnyoneLooks(system));
    CHECK(fl::Exposure(Made(), Patrols(), Good("commodity_ore")).AnyoneLooks(system));
    CHECK_NEAR(fl::Exposure(Made(), Patrols(), -1).Along(system, flight).Patrols(), 0.0, 1e-9);
}

TEST(exposure_leaves_out_robbers_who_like_the_pilot)
{
    const fl::Passage& flight = Between("Sa01_to_Sb01", "Sb01_to_Sd01");
    const int spice = Good("commodity_spice"), system = System("Sb01");
    const fl::Situation friendly = Regarded("fc_rob_grp", 0.5), hostile = Regarded("fc_rob_grp", -0.9);
    CHECK_NEAR(fl::Exposure(Made(), Patrols(), spice, &friendly).Along(system, flight).robbers, 0.0, 1e-9);
    CHECK_NEAR(fl::Exposure(Made(), Patrols(), spice, &hostile).Along(system, flight).robbers, 2500.0 / 32550.0, 1e-4);
    // The law does not care how much it likes someone.
    const fl::Situation upright = Regarded("law_n_grp", 1.0);
    CHECK_NEAR(fl::Exposure(Made(), Patrols(), spice, &upright).Along(system, flight).law, 2.0 + 5000.0 / 32550.0, 1e-4);
}

TEST(exposure_of_a_system_is_what_crossing_it_is_like)
{
    const fl::Exposure spice(Made(), Patrols(), Good("commodity_spice"));
    CHECK(spice.Crossing(System("Sa01")).Level() == fl::WatchLevel::Quiet);
    CHECK_NEAR(spice.Crossing(System("Sa01")).Patrols(), 0.0, 1e-9);
    // Two gates, so two ways across: from the navy's (2.15 and 0.08) and to it, which begins at
    // the robbers' gate, comes near the police on the way to the lane and leaves it in empty
    // space 5 km from the navy's.
    const fl::Watch out = spice.Along(System("Sb01"), Between("Sa01_to_Sb01", "Sb01_to_Sd01"));
    const fl::Watch back = spice.Along(System("Sb01"), Between("Sd01_to_Sb01", "Sb01_to_Sa01"));
    CHECK_NEAR(back.robbers, 1.0 + 2500.0 / 32550.0, 1e-4);
    CHECK_NEAR(back.law, 5000.0 / 32550.0, 1e-4);
    const fl::Watch both = spice.Crossing(System("Sb01"));
    CHECK_NEAR(both.law, (out.law + back.law) / 2.0, 1e-9);
    CHECK_NEAR(both.robbers, (out.robbers + back.robbers) / 2.0, 1e-9);
    CHECK_NEAR(both.passed, (out.passed + back.passed) / 2.0, 1e-9);
    CHECK_NEAR(spice.Crossing(-1).Patrols(), 0.0, 1e-9);
}

TEST(exposure_of_a_connection_is_what_waits_at_its_two_ends)
{
    const fl::Exposure spice(Made(), Patrols(), Good("commodity_spice"));
    std::vector<fl::Watcher> watchers;
    const fl::Watch gate = spice.Through(Jump("Sa01_to_Sb01"), &watchers);
    CHECK_NEAR(gate.law, 1.0, 1e-9);
    CHECK_NEAR(gate.ChanceOfScan(), 0.3, 1e-9);
    CHECK(gate.Level() == fl::WatchLevel::Watched);
    CHECK(watchers.size() == 1 && watchers[0].faction == Faction("law_n_grp"));
    CHECK_NEAR(spice.Through(Jump("Sb01_to_Sa01")).law, 1.0, 1e-9);  // the same two ends
    CHECK_NEAR(spice.Through(Jump("Sa01_to_Se01")).Patrols(), 0.0, 1e-9);
    CHECK_NEAR(spice.Through(-1).Patrols(), 0.0, 1e-9);
}

TEST(exposure_without_patrol_data_is_not_known)
{
    const fl::PatrolMap empty;
    const fl::Exposure spice(Made(), empty, Good("commodity_spice"));
    CHECK_NEAR(spice.Crossing(System("Sb01")).Patrols(), 0.0, 1e-9);
    CHECK_NEAR(spice.Through(Jump("Sa01_to_Sb01")).Patrols(), 0.0, 1e-9);
    CHECK(!spice.AnyoneLooks(System("Sb01")));
    CHECK(spice.Crossing(System("Sb01")).Level() == fl::WatchLevel::NotKnown);
    CHECK(spice.Through(Jump("Sa01_to_Sb01")).Level() == fl::WatchLevel::NotKnown);
}
