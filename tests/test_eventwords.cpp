#include "testing.h"

#include <algorithm>
#include <cmath>
#include <ctime>
#include <fstream>
#include <set>

#include "fixture_install.h"
#include "fixture_saves.h"
#include "fldata/eventwords.h"
#include "fldata/flhash.h"
#include "fldata/format.h"
#include "fldata/lineage.h"
#include "fulldata.h"

// Flights in words: of the career under tests/fixtures/saves/past, of events made here, and (read
// only) of the player's own saves. Set FLHDE_WORDS to a file's name to have the player's career
// written there the way the log's page tells it.
namespace {

using fl::Event;
using fl::EventKind;
using fl::Money;
using fl::Topic;
using fl::Ware;
using fl::When;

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

const fl::Catalog& MiniCatalog()
{
    static const fl::Catalog catalog(Mini());
    return catalog;
}

const fl::Narrator& Teller()
{
    static const fl::Narrator narrator(MiniCatalog());
    return narrator;
}

// --- as text --------------------------------------------------------------------------------------

// The chapters and their lines, the small print two steps further in.
std::string Say(const std::vector<fl::Chapter>& chapters)
{
    std::string text;
    for (const fl::Chapter& chapter : chapters) {
        text += "\n" + fl::TextOf(chapter.title);
        for (const fl::EventLine& line : chapter.lines) {
            text += "\n  " + fl::TextOf(line);
            for (const fl::Words& folded : line.folded)
                text += "\n    " + fl::TextOf(folded);
        }
    }
    return text;
}

std::string Head(const fl::FlightWords& words)
{
    return words.route + " | " + words.time + " | " + words.credits + (words.onward.empty() ? "" : ", for the way on " + words.onward) + (words.jumps.empty() ? "" : " | " + words.jumps);
}

// --- flights made here ----------------------------------------------------------------------------

int Base(const char* nickname) { return Mini().universe.FindBase(nickname); }
fl::Place Alpha() { return MiniCatalog().At(-1, Base("Aa01_01_Base")); }
fl::Place Beta() { return MiniCatalog().At(-1, Base("Bb01_01_Base")); }
fl::Place Gamma() { return MiniCatalog().At(-1, Base("Cc01_01_Base")); }

fl::Thing Named(const char* name, int index = -1)
{
    fl::Thing thing;
    thing.name = name;
    thing.index = index;
    return thing;
}

Event Make(EventKind kind, When when, const char* name = nullptr, int count = 0)
{
    Event event;
    event.kind = kind;
    event.when = when;
    event.count = count;
    if (name != nullptr)
        event.what = Named(name);
    return event;
}

Event Trade(EventKind kind, When when, const char* name, int count, double credits, Money money, const fl::Place& place, Ware ware = Ware::Commodity)
{
    Event event = Make(kind, when, name, count);
    event.credits = credits;
    event.money = money;
    event.place = place;
    event.ware = ware;
    return event;
}

Event Standing(const char* faction, double before, double after, fl::Crossing crossing = fl::Crossing::None)
{
    Event event = Make(EventKind::StandingChanged, When::Overall, faction);
    event.before = before;
    event.after = after;
    event.crossing = crossing;
    return event;
}

// From Planet Alpha to Beta Station, with nothing seen on the way.
fl::Flight Flown(std::vector<Event> events)
{
    fl::Flight flight;
    flight.from = Alpha();
    flight.to = Beta();
    flight.events = std::move(events);
    return flight;
}

// The lines of the only chapter there is.
std::string Told(std::vector<Event> events)
{
    const fl::FlightWords words = Teller().Tell(Flown(std::move(events)));
    CHECK_EQ(words.chapters.size(), static_cast<size_t>(1));
    if (words.chapters.size() != 1)
        return Say(words.chapters);
    std::string text;
    for (const fl::EventLine& line : words.chapters[0].lines)
        text += (text.empty() ? "" : "\n") + fl::TextOf(line);
    return text;
}

fl::Hop Hop(const char* from, const char* to, fl::JumpKind kind)
{
    fl::Hop hop;
    hop.fromName = from;
    hop.toName = to;
    hop.kind = kind;
    return hop;
}

std::vector<fl::Flight> PastCareer(std::vector<const char*> files)
{
    std::vector<fl::Snapshot> saves;
    std::vector<int> line;
    for (const char* file : files) {
        fl::Snapshot save;
        std::string error;
        CHECK(fl::LoadSnapshot(FixtureSaves() / "past" / file, &save, &error));
        line.push_back(static_cast<int>(saves.size()));
        saves.push_back(std::move(save));
    }
    return fl::FlightsOf(MiniCatalog(), saves, fl::StretchesOf(MiniCatalog(), saves, line));
}

}  // namespace

// A flight at whose end the next load was bought is told with both figures and not with what is left of them.
TEST(eventwords_what_was_bought_for_the_way_on_is_a_figure_of_its_own)
{
    fl::Flight flight = Flown({Trade(EventKind::Sold, When::AtEnd, "Gold", 10, 24079, Money::AddsUp, Beta()), Trade(EventKind::Bought, When::AtEnd, "Water", 20, -38599, Money::AddsUp, Beta())});
    flight.credits = -14520;
    flight.boughtToGoOn = -38599;
    fl::FlightWords words = Teller().Tell(flight);
    CHECK_EQ(words.credits, std::string("+24,079"));
    CHECK_EQ(words.onward, std::string("-38,599"));
    CHECK_EQ(words.onwardNote, std::string("Not in it: what was bought at Beta Station for the way on, -38,599. With that the flight comes to -14,520."));
    CHECK_EQ(TextOf(words.chapters[0].lines[0]) + " / " + TextOf(words.chapters[0].lines[1]), std::string("Sold 10 Gold [exactly +24,079] / Bought 20 Water [exactly -38,599]"));

    // Where the one is an estimate, the other is: together they are what the saves have.
    flight.onwardIsKnown = false;
    words = Teller().Tell(flight);
    CHECK_EQ(words.credits, std::string("about +24,079"));
    CHECK_EQ(words.onward, std::string("about -38,599"));
    CHECK_EQ(words.onwardNote, std::string("Not in it: what was probably bought at Beta Station for the way on, about -38,599. With that the flight comes to -14,520."));
    flight.onwardIsKnown = flight.onwardTradedIn = true;
    CHECK_EQ(Teller().Tell(flight).onwardNote,
             std::string("Not in it: what was bought at Beta Station for the way on, less what was traded in there, -38,599. With that the flight comes to -14,520."));

    flight.boughtToGoOn = 0;  // nothing to tell apart
    flight.onwardIsKnown = false;
    words = Teller().Tell(flight);
    CHECK_EQ(words.credits, std::string("-14,520"));
    CHECK(words.onward.empty() && words.onwardNote.empty());
}

// --- whole flights ----------------------------------------------------------------------------------

TEST(eventwords_a_career_as_the_log_tells_it)
{
    const std::vector<fl::Flight> flights = PastCareer({"a1-start.fl", "a2-loaded.fl", "a3-ambush.fl", "a4-beta.fl", "a5-gamma.fl"});
    CHECK_EQ(flights.size(), static_cast<size_t>(2));
    const fl::FlightWords first = Teller().Tell(flights[0]);
    CHECK_EQ(Head(first), std::string("Planet Alpha > Beta Station | 15 min | +500 | 1 jump"));
    CHECK_EQ(Say(first.chapters), std::string("\nAt Planet Alpha"
                                              "\n  The log begins here, with 5,000 credits"
                                              "\n  Bought 30 Gold [exactly -1,500]"
                                              "\n  Took a mission of the story"
                                              "\nTook off from Planet Alpha"
                                              "\n  Made 1 jump, probably by way of the gate to Beta"
                                              "\n  First time in Beta"
                                              "\n  First landing on Beta Station in Beta"
                                              "\n  Destroyed 2 Test Fighter"
                                              "\n  The ship was damaged: one part, down to 90%"
                                              "\n  Picked up 1 TEST LASER"
                                              "\n  Finished a mission of the story, pay not in the saves"
                                              "\n  The story went on"
                                              "\n  2 new pages in the diary"
                                              "\nLanded on Beta Station"
                                              "\n  The ship was repaired: one part had been down to 90%. What it cost is not in the saves"
                                              "\nAll in all"
                                              "\n  Reached level 2, up from 1"
                                              "\n  Income the saves cannot break down: usually loot sold along the way, and mission pay the saves do not name [+2,000]"
                                              "\n  In the hold at the end: 30 Gold"));
    const fl::FlightWords second = Teller().Tell(flights[1]);
    CHECK_EQ(Head(second), std::string("Beta Station > Gamma Outpost | 15 min | +5,300 | 1 jump"));
    CHECK_EQ(Say(second.chapters), std::string("\nAt Beta Station"
                                               "\n  Sold 30 Gold [exactly +4,500]"
                                               "\n  Fitted TEST LASER"
                                               "\n  Bought 20 Water [exactly -200]"
                                               "\nTook off from Beta Station"
                                               "\n  Made 1 jump, probably by way of the gate to Gamma"
                                               "\n  First time in Gamma"
                                               "\n  First landing on Gamma Outpost in Gamma"
                                               "\n  Found a jump hole: Gamma to Delta"
                                               "\n  Destroyed 3 Test Fighter"
                                               "\n  Finished a mission for Alpha Police against Bandits [+1,000]"
                                               "\nLanded on Gamma Outpost"
                                               "\nAll in all"
                                               "\n  Now hostile: Bandits (-0.50 to -0.62)"
                                               "\n  Changed most: Alpha Police (0.10 to 0.22)"
                                               "\n  In the hold at the end: 20 Water"));
}

TEST(eventwords_what_was_only_done_at_a_base_is_no_flight)
{
    const std::vector<fl::Flight> flights = PastCareer({"a1-start.fl", "a2-loaded.fl"});
    CHECK_EQ(flights.size(), static_cast<size_t>(1));
    const fl::FlightWords words = Teller().Tell(flights[0]);
    CHECK_EQ(Head(words), std::string("Planet Alpha, still there | 1 min | -1,500"));
    CHECK_EQ(Say(words.chapters), std::string("\nAt Planet Alpha"
                                              "\n  The log begins here, with 5,000 credits"
                                              "\n  Bought 30 Gold [exactly -1,500]"
                                              "\nAll in all"
                                              "\n  In the hold at the end: 30 Gold"));
}

TEST(eventwords_a_flight_still_under_way)
{
    const std::vector<fl::Flight> flights = PastCareer({"a2-loaded.fl", "a3-ambush.fl"});
    const fl::FlightWords words = Teller().Tell(flights[0]);
    CHECK_EQ(Head(words), std::string("Planet Alpha > in space, Beta | 8 min | 0 | 1 jump"));
    CHECK_EQ(fl::TextOf(words.chapters.back().title), std::string("All in all"));
}

TEST(eventwords_routes)
{
    fl::Flight flight = Flown({});
    flight.to = flight.from;
    CHECK_EQ(Teller().Tell(flight).route, std::string("Planet Alpha and back"));
    flight.from = MiniCatalog().At(flight.from.system, -1);
    CHECK_EQ(Teller().Tell(flight).route, std::string("In space, Alpha > Planet Alpha"));
    flight.from = fl::Place();
    CHECK_EQ(Teller().Tell(flight).route, std::string("An unknown place > Planet Alpha"));
    // Nothing to tell: no chapters, and nothing that fails.
    CHECK(Teller().Tell(flight).chapters.empty());
}

TEST(eventwords_times_and_changes)
{
    CHECK_EQ(fl::PlayedText(0.0), std::string("0 min"));
    CHECK_EQ(fl::PlayedText(899.0), std::string("14 min"));
    CHECK_EQ(fl::PlayedText(3900.0), std::string("1 h 05 min"));
    CHECK_EQ(fl::PlayedText(-5.0), std::string("0 min"));
    CHECK_EQ(fl::PlayedText(std::nan("")), std::string("0 min"));
    CHECK_EQ(fl::ChangeText(2000.0), std::string("+2,000"));
    CHECK_EQ(fl::ChangeText(-950.4), std::string("-950"));
    CHECK_EQ(fl::ChangeText(0.2), std::string("0"));
    CHECK_EQ(fl::ChangeText(-0.2), std::string("0"));
}

// --- the kinds of events ----------------------------------------------------------------------------

TEST(eventwords_things_done_at_one_place_are_told_together)
{
    // Three sales told at the base before leaving, one on the way: where it was, and how sure that is. The first three
    // are guesses as the fourth is: their credits do not come out, so they may as well have been made elsewhere. (They
    // were told as if the base were known, for no better reason than that the flight began there.)
    fl::Flight flight = Flown({Trade(EventKind::Sold, When::AtStart, "Gold", 30, 4500, Money::Estimated, Alpha()),
                               Trade(EventKind::Sold, When::AtStart, "Water", 1200, 40, Money::Estimated, Alpha()),
                               Trade(EventKind::Sold, When::AtStart, "H-Fuel", 2, 8, Money::Estimated, Alpha()),
                               Trade(EventKind::Sold, When::Flight, "Silver", 3, 30, Money::Estimated, Gamma()),
                               Trade(EventKind::Sold, When::AtEnd, "Copper", 1, 5, Money::AddsUp, Beta())});
    flight.stops = {Gamma()};
    const fl::FlightWords words = Teller().Tell(flight);
    CHECK_EQ(Say(words.chapters), std::string("\nAt Planet Alpha"
                                              "\n  Sold 30 Gold, 1,200 Water and 2 H-Fuel, probably here [about +4,548]"
                                              "\nIn flight"
                                              "\n  Sold 3 Silver, probably at Gamma Outpost [about +30]"
                                              "\nAt Beta Station"
                                              "\n  Sold 1 Copper [exactly +5]"));
    const std::vector<std::string> shares = {"30 Gold: about +4,500", "1,200 Water: about +40", "2 H-Fuel: about +8"};
    CHECK(words.chapters[0].lines[0].shares == shares);
    CHECK(words.chapters[1].lines[0].shares.empty());  // one thing: the line says it all
    CHECK_EQ(words.chapters[0].lines[0].credits, 4548.0);

    // Where the credits come out to the last one, that is where it was.
    flight.events = {Trade(EventKind::Bought, When::Flight, "Silver", 3, -30, Money::AddsUp, Gamma())};
    CHECK_EQ(Say(Teller().Tell(flight).chapters), std::string("\nIn flight\n  Bought 3 Silver at Gamma Outpost [exactly -30]"));
    // Unless they come out as well for another base of the flight.
    flight.events[0].otherPlace = true;
    CHECK_EQ(Say(Teller().Tell(flight).chapters), std::string("\nIn flight\n  Bought 3 Silver, probably at Gamma Outpost [exactly -30]"));
    // Known and guessed places are not told in one line.
    flight.events[0].otherPlace = false;
    flight.events.push_back(Trade(EventKind::Bought, When::AtStart, "Gold", 1, -50, Money::AddsUp, Alpha()));
    flight.events.push_back(Trade(EventKind::Bought, When::AtStart, "Water", 1, -10, Money::Estimated, Alpha()));
    CHECK_EQ(Say(Teller().Tell(flight).chapters), std::string("\nAt Planet Alpha\n  Bought 1 Gold [exactly -50]\n  Bought 1 Water, probably here [about -10]"
                                                              "\nIn flight\n  Bought 3 Silver at Gamma Outpost [exactly -30]"));
    // And a sum is no better known than the least known of its parts.
    flight.events[1].otherPlace = true;
    CHECK_EQ(Say(Teller().Tell(flight).chapters), std::string("\nAt Planet Alpha\n  Bought 1 Gold and 1 Water, probably here [about -60]"
                                                              "\nIn flight\n  Bought 3 Silver at Gamma Outpost [exactly -30]"));
}

TEST(eventwords_a_trade_elsewhere_than_the_base_it_is_told_under_says_where)
{
    CHECK_EQ(Told({Trade(EventKind::Sold, When::AtStart, "Gold", 1, 5, Money::AddsUp, Gamma())}), std::string("Sold 1 Gold at Gamma Outpost [exactly +5]"));
}

TEST(eventwords_equipment)
{
    Event drail = Trade(EventKind::Removed, When::AtStart, "Drail", 3, 1485, Money::Estimated, Alpha(), Ware::Equipment);
    drail.traded = 3;
    Event dropper = Trade(EventKind::Removed, When::AtStart, "Dropper", 1, 175, Money::Estimated, Alpha(), Ware::Equipment);
    dropper.traded = 1;
    Event kept = Make(EventKind::Removed, When::AtStart, "Old Shield", 1);
    Event bought = Trade(EventKind::Fitted, When::AtStart, "Skyrail", 1, -3420, Money::Estimated, Alpha(), Ware::Equipment);
    bought.traded = 1;
    Event some = Trade(EventKind::Fitted, When::AtStart, "Justice", 3, -1950, Money::Estimated, Alpha(), Ware::Equipment);
    some.traded = 1;
    Event found = Make(EventKind::Fitted, When::AtStart, "Avenger", 2);
    CHECK_EQ(Told({drail, dropper, kept, bought, some, found}), std::string("Removed and sold 3 Drail and Dropper, probably here [about +1,660]\n"
                                                                             "Removed Old Shield\n"
                                                                             "Bought and fitted Skyrail and 3 Justice (1 of them bought), probably here [about -5,370]\n"
                                                                             "Fitted 2 Avenger"));
}

TEST(eventwords_a_new_ship)
{
    Event ship = Trade(EventKind::ShipChanged, When::AtStart, "Patriot", 0, -1540, Money::AddsUp, Alpha(), Ware::None);
    ship.old = Named("Starflier");
    CHECK_EQ(Told({ship}), std::string("New ship: Patriot, in place of the Starflier [exactly -1,540]"));
    ship.when = When::Flight;
    ship.place = Gamma();
    ship.money = Money::Estimated;
    CHECK_EQ(Told({ship}), std::string("New ship: Patriot, in place of the Starflier, probably at Gamma Outpost [about -1,540]"));
    // Given by the story: no place and no price. And ships the install does not know.
    CHECK_EQ(Told({Make(EventKind::ShipChanged, When::Flight, "Defender")}), std::string("New ship: Defender"));
    CHECK_EQ(Told({Make(EventKind::ShipChanged, When::Flight)}), std::string("New ship, of a type this install does not know"));
}

TEST(eventwords_two_sorts_of_things_with_one_name_are_told_apart)
{
    static fl::Index index = Mini();
    for (const char* nickname : {"mine", "mine_ammo"}) {
        fl::Good good;
        good.nickname = good.equipment = nickname;
        good.category = fl::GoodCategory::Equipment;
        index.goods.goodIndex[nickname] = static_cast<int>(index.goods.goods.size());
        index.goods.goods.push_back(good);
        index.goodNames.push_back("Drone Mine");
        fl::Equipment item;
        item.nickname = nickname;
        item.kind = std::string(nickname) == "mine" ? "MineDropper" : "Mine";
        index.goods.equipmentIndex[nickname] = static_cast<int>(index.goods.equipment.size());
        index.goods.equipment.push_back(item);
    }
    const fl::Catalog catalog(index);
    CHECK(catalog.WareOf(fl::CreateId("mine")) == Ware::Equipment);
    CHECK(catalog.WareOf(fl::CreateId("mine_ammo")) == Ware::Supplies);
    const fl::Narrator narrator(catalog);
    CHECK_EQ(narrator.GoodName(Named("Drone Mine"), Ware::Equipment), std::string("Drone Mine (launcher)"));
    CHECK_EQ(narrator.GoodName(Named("Drone Mine"), Ware::Supplies), std::string("Drone Mine (ammunition)"));
    CHECK_EQ(narrator.GoodName(Named("Gold"), Ware::Commodity), std::string("Gold"));
    fl::Flight flight = Flown({Trade(EventKind::PickedUp, When::Flight, "Drone Mine", 5, 0, Money::None, {}, Ware::Supplies),
                               Trade(EventKind::PickedUp, When::Flight, "Drone Mine", 1, 0, Money::None, {}, Ware::Equipment)});
    CHECK_EQ(Say(narrator.Tell(flight).chapters), std::string("\nIn flight\n  Picked up 5 Drone Mine (ammunition) and 1 Drone Mine (launcher)"));
}

TEST(eventwords_the_way_names_every_gate_and_hole)
{
    Event event = Make(EventKind::Travelled, When::Flight, nullptr, 7);
    const fl::JumpKind gate = fl::JumpKind::Gate, hole = fl::JumpKind::Hole;
    event.way = {Hop("New York", "Texas", gate), Hop("Texas", "New York", hole), Hop("New York", "Colorado", hole), Hop("Colorado", "Galileo", gate),
                 Hop("Galileo", "Colorado", hole), Hop("Colorado", "California", gate), Hop("California", "Cortez", gate)};
    CHECK_EQ(Told({event}), std::string("Made 7 jumps, probably by way of the gate to Texas, the jump holes to New York and Colorado, the gate to Galileo, "
                                        "the jump hole to Colorado, and the gates to California and Cortez"));
    // A hole can lead from a system back into it.
    event.way = {Hop("New York", "New York", hole)};
    event.count = 1;
    CHECK_EQ(Told({event}), std::string("Made 1 jump, probably by way of the jump hole back into New York"));
    event.way = {Hop("New York", "Texas", gate), Hop("Texas", "Texas", fl::JumpKind::Other)};
    event.count = 2;
    event.supported = false;
    CHECK_EQ(Told({event}), std::string("Made 2 jumps, perhaps by way of the gate to Texas, and the passage back into Texas; the map in the save does not have all of it"));
}

TEST(eventwords_places_found)
{
    Event a = Make(EventKind::FoundBase, When::Flight), b = a, c = a;
    a.place = Alpha();
    b.place = Beta();
    c.place = Alpha();
    c.place.baseName = "Second Base";
    Event used = Make(EventKind::UsedHole, When::Flight), back = used, seen = Make(EventKind::FoundHole, When::Flight);
    used.way = {Hop("Omega-7", "Stuttgart", fl::JumpKind::Hole)};
    back.way = {Hop("New York", "New York", fl::JumpKind::Hole)};
    seen.way = {Hop("Colorado", "Kepler", fl::JumpKind::Hole)};
    Event charted = Make(EventKind::Charted, When::Flight, nullptr, 1268), one = Make(EventKind::Charted, When::AtEnd, nullptr, 1);
    CHECK_EQ(Told({a, b, c, used, back, seen, charted}), std::string("First landing on Planet Alpha and Second Base in Alpha, and on Beta Station in Beta\n"
                                                                      "First flight through 2 jump holes: Omega-7 to Stuttgart, and New York back to New York\n"
                                                                      "Found a jump hole: Colorado to Kepler\n"
                                                                      "1,268 more things came onto the map"));
    CHECK_EQ(Told({one}), std::string("1 more thing came onto the map"));
    CHECK_EQ(Told({used}), std::string("First flight through a jump hole: Omega-7 to Stuttgart"));
}

TEST(eventwords_combat)
{
    Event damaged = Make(EventKind::Damaged, When::Flight, nullptr, 2);
    damaged.after = 0.834;
    CHECK_EQ(Told({Make(EventKind::Destroyed, When::Flight, "Bloodhound", 14), Make(EventKind::Destroyed, When::Flight, "CSV", 2), Make(EventKind::Destroyed, When::Flight, "", 1),
                   damaged, Trade(EventKind::Used, When::Flight, "Flare", 12, 0, Money::None, {}, Ware::Supplies)}),
             std::string("Destroyed 17 ships: 14 Bloodhound, 2 CSV and 1 of an unknown type\n"
                         "The ship was damaged: 2 parts, the worst down to 83%\n"
                         "Used 12 Flare"));
    damaged.count = 0;
    damaged.after = 0.999;
    CHECK_EQ(Told({Make(EventKind::Destroyed, When::Flight, "Bloodhound", 1), damaged}), std::string("Destroyed 1 Bloodhound\nThe ship was damaged: down to 99%"));
}

TEST(eventwords_repairs_have_no_price)
{
    Event event = Make(EventKind::Repaired, When::AtStart, nullptr, 3);
    event.before = 0.5;
    CHECK_EQ(Told({event}), std::string("The ship was repaired: the worst of 3 parts had been down to 50%. What it cost is not in the saves"));
}

TEST(eventwords_goods_of_a_mission_and_goods_gone)
{
    Event pod = Trade(EventKind::PickedUp, When::Flight, "Life Pod", 1, 0, Money::None, {}, Ware::Commodity), gone = pod;
    pod.forMission = gone.forMission = true;
    gone.kind = EventKind::Lost;
    CHECK_EQ(Told({pod, Trade(EventKind::PickedUp, When::Flight, "Scrap Metal", 2, 0, Money::None, {}), gone,
                   Trade(EventKind::Lost, When::Flight, "", 2, 0, Money::None, {})}),
             std::string("Picked up 1 Life Pod (for a mission) and 2 Scrap Metal\nLost or handed over: 1 Life Pod (for a mission) and 2 of something unknown"));
}

TEST(eventwords_missions)
{
    Event taken = Make(EventKind::MissionTaken, When::AtStart, "Navy");
    taken.against = Named("Rogues");
    taken.amount = 6300;
    taken.place = Alpha();
    Event story = Make(EventKind::MissionTaken, When::AtStart);
    story.story = true;
    CHECK_EQ(Told({taken, story}), std::string("Took a mission for Navy against Rogues, which pays 6,300\nTook a mission of the story"));
    taken.place = Gamma();
    taken.amount = 0;
    taken.against = {};
    CHECK_EQ(Told({taken}), std::string("Took a mission for Navy at Gamma Outpost"));

    Event paid = Make(EventKind::MissionDone, When::Flight, "Navy", 2), unpaid = Make(EventKind::MissionDone, When::Flight, nullptr, 9);
    paid.against = Named("Rogues");
    paid.credits = 7150;
    paid.money = Money::Exact;
    Event failed = Make(EventKind::MissionFailed, When::Flight, nullptr, 1), dropped = Make(EventKind::MissionGivenUp, When::Flight, "Navy", 1);
    CHECK_EQ(Told({paid, unpaid, failed, dropped}), std::string("Finished 2 missions for Navy against Rogues [+7,150]\n"
                                                                 "Finished 9 more missions from the job board, pay not in the saves\n"
                                                                 "Failed a mission from the job board\n"
                                                                 "Gave up a mission for Navy"));
    CHECK_EQ(Told({unpaid}), std::string("Finished 9 missions from the job board, pay not in the saves"));
}

TEST(eventwords_the_story)
{
    const auto point = [](const char* text) {
        Event event = Make(EventKind::StoryReached, When::Flight);
        event.number = 3;
        event.text = text;
        return event;
    };
    // Titles of one mission say its name once.
    CHECK_EQ(Told({point("Mission 05: Route to Sprague"), point(""), point("Mission 05: Cal. Minor, California"), point("Mission 06: Texas")}),
             std::string("The story: Mission 05: Route to Sprague; Cal. Minor, California; Mission 06: Texas"));
    CHECK_EQ(Told({point("")}), std::string("The story went on"));

    Event page = Make(EventKind::StoryNote, When::Flight), other = page, empty = page;
    page.text = "*PERSONAL ENTRY:\n\nFirst line.\r\nSecond  line.";
    other.text = "No heading here.";
    const fl::FlightWords words = Teller().Tell(Flown({page, other, empty}));
    CHECK_EQ(Say(words.chapters), std::string("\nIn flight\n  3 new pages in the diary\n    First line. Second line.\n    No heading here."));
    CHECK_EQ(Told({page}), std::string("A new page in the diary"));
}

TEST(eventwords_small_changes_in_standing_are_folded_away)
{
    using fl::Crossing;
    std::vector<Event> events = {Standing("Navy", 0.9, -0.6, Crossing::BecameHostile),       Standing("Police", 0.901, -0.602, Crossing::BecameHostile),
                                 Standing("Company", 0.44, 0.71, Crossing::BecameFriendly),  Standing("Xenos", -0.6012, -0.5971, Crossing::NoLongerHostile),
                                 Standing("Farmers", 0.7, 0.2, Crossing::NoLongerFriendly),  Standing("Hunters", -0.11, 0.16),
                                 Standing("Miners", 0.1, 0.25),                              Standing("Pirates", 0.3, 0.18),
                                 Standing("Kishiro", 0.2, 0.31),                             Standing("Samura", 0.2, 0.21)};
    fl::FlightWords words = Teller().Tell(Flown(events));
    CHECK_EQ(Say(words.chapters), std::string("\nAll in all"
                                              "\n  Now hostile: Navy (0.90 to -0.60) and Police (0.90 to -0.60)"
                                              "\n  Now friendly: Company (0.44 to 0.71)"
                                              "\n  No longer hostile: Xenos (only just, at -0.60)"
                                              "\n  No longer friendly: Farmers (0.70 to 0.20)"
                                              "\n  Changed most: Hunters (-0.11 to 0.16), Miners (0.10 to 0.25) and Pirates (0.30 to 0.18)"
                                              "\n  2 smaller changes in standing"
                                              "\n    Kishiro (0.20 to 0.31)"
                                              "\n    Samura (0.20 to 0.21)"));
    // Nothing that stands out: the one line.
    CHECK_EQ(Told({Standing("Navy", 0.5, 0.52), Standing("Police", 0.5, 0.49)}), std::string("2 small changes in standing"));
    CHECK_EQ(Told({Standing("Navy", 0.5, 0.52)}), std::string("1 small change in standing"));
}

TEST(eventwords_level_and_money_left_over)
{
    Event level = Make(EventKind::LevelChanged, When::Overall);
    level.numberBefore = 14;
    level.number = 16;
    Event other = Make(EventKind::OtherMoney, When::Overall);
    other.credits = 48390;
    CHECK_EQ(Told({level, other}), std::string("Reached level 16, up from 14\n"
                                               "Income the saves cannot break down: usually loot sold along the way, and mission pay the saves do not name [+48,390]"));
    other.credits = -2315;
    level.number = 13;
    CHECK_EQ(Told({level, other}), std::string("Level 13, down from 14\n"
                                               "Costs the saves cannot break down: usually repairs, and supplies bought and used up on the way [-2,315]"));
    // What is left over from a guess is one as well.
    const fl::FlightWords words = Teller().Tell(Flown({Trade(EventKind::Sold, When::AtStart, "Gold", 1, 5, Money::Estimated, Alpha()), other}));
    CHECK_EQ(words.chapters.back().lines[0].amount, std::string("about -2,315"));
}

// --- what leads where, and what can be left out -----------------------------------------------------

TEST(eventwords_names_know_where_they_lead)
{
    const std::vector<fl::Flight> flights = PastCareer({"a4-beta.fl", "a5-gamma.fl"});
    std::set<std::string> found;
    for (const fl::Chapter& chapter : Teller().Tell(flights[0]).chapters) {
        const auto take = [&found](const fl::Words& words) {
            for (const fl::Piece& piece : words) {
                CHECK((piece.leads == fl::Piece::Leads::Nowhere) == (piece.index < 0));
                if (piece.leads == fl::Piece::Leads::Base) {
                    CHECK_EQ(piece.text, Mini().baseNames[static_cast<size_t>(piece.index)]);
                    found.insert("base " + piece.text);
                }
                if (piece.leads == fl::Piece::Leads::System) {
                    CHECK_EQ(piece.text, Mini().systemNames[static_cast<size_t>(piece.index)]);
                    found.insert("system " + piece.text);
                }
                if (piece.leads == fl::Piece::Leads::Good)
                    found.insert("good " + Mini().goodNames[static_cast<size_t>(piece.index)]);
                if (piece.leads == fl::Piece::Leads::Faction) {
                    CHECK_EQ(piece.text, Mini().factionNames[static_cast<size_t>(piece.index)]);
                    found.insert("faction " + piece.text);
                }
            }
        };
        take(chapter.title);
        for (const fl::EventLine& line : chapter.lines)
            take(line.words);
    }
    for (const char* expected : {"base Beta Station", "base Gamma Outpost", "system Gamma", "system Delta", "good Gold", "good Water", "good TEST LASER",
                                 "faction Bandits", "faction Alpha Police"})
        CHECK(found.count(expected) == 1);
}

TEST(eventwords_topics_can_be_left_out)
{
    const std::vector<fl::Flight> flights = PastCareer({"a4-beta.fl", "a5-gamma.fl"});
    const std::vector<fl::Chapter> chapters = Teller().Tell(flights[0]).chapters;
    const bool all[fl::kTopics] = {true, true, true, true, true, true};
    CHECK_EQ(Say(fl::Only(chapters, all)), Say(chapters));
    const bool none[fl::kTopics] = {};
    CHECK(fl::Only(chapters, none).empty());
    // Without the travel, taking off and landing are no longer told, and what is left still says where it was.
    const bool noTravel[fl::kTopics] = {false, true, true, true, true, true};
    CHECK_EQ(Say(fl::Only(chapters, noTravel)), std::string("\nAt Beta Station"
                                                            "\n  Sold 30 Gold [exactly +4,500]"
                                                            "\n  Fitted TEST LASER"
                                                            "\n  Bought 20 Water [exactly -200]"
                                                            "\nIn flight"
                                                            "\n  Destroyed 3 Test Fighter"
                                                            "\n  Finished a mission for Alpha Police against Bandits [+1,000]"
                                                            "\nAll in all"
                                                            "\n  Now hostile: Bandits (-0.50 to -0.62)"
                                                            "\n  Changed most: Alpha Police (0.10 to 0.22)"
                                                            "\n  In the hold at the end: 20 Water"));
    const bool travel[fl::kTopics] = {true};
    CHECK_EQ(Say(fl::Only(chapters, travel)), std::string("\nAt Beta Station"
                                                          "\n  The log begins here, with 5,500 credits"
                                                          "\nTook off from Beta Station"
                                                          "\n  Made 1 jump, probably by way of the gate to Gamma"
                                                          "\n  First time in Gamma"
                                                          "\n  First landing on Gamma Outpost in Gamma"
                                                          "\n  Found a jump hole: Gamma to Delta"
                                                          "\nLanded on Gamma Outpost"));
    const Topic each[] = {Topic::Trade, Topic::Ship, Topic::Missions, Topic::Combat, Topic::Standing};
    const char* const one[] = {"Sold 30 Gold", "Fitted", "Finished a mission", "Destroyed 3", "Now hostile"};
    for (int i = 0; i < 5; ++i) {
        bool shown[fl::kTopics] = {};
        shown[static_cast<int>(each[i])] = true;
        const std::string text = Say(fl::Only(chapters, shown));
        for (int k = 0; k < 5; ++k)
            CHECK_EQ(text.find(one[k]) != std::string::npos, k == i);
    }
    for (int i = 0; i < fl::kTopics; ++i)
        CHECK(fl::TopicName(static_cast<Topic>(i))[0] != 0 && fl::TopicNote(static_cast<Topic>(i))[0] != 0);
}

// --- the ledger ---------------------------------------------------------------------------------------

TEST(eventwords_where_the_credits_came_from_and_went)
{
    fl::Ledger ledger;
    ledger.first = 500;
    ledger.goodsEarned = 12480;
    ledger.goodsSpent = -845;
    ledger.equipment = -118625;
    ledger.ships = -31940;
    ledger.missions = 18700;
    ledger.otherIncome = 142365;
    ledger.otherCosts = -1275;
    ledger.last = 500 + 12480 - 845 - 118625 - 31940 + 18700 + 142365 - 1275;
    std::string text;
    double sum = ledger.first;
    for (const fl::Purpose& purpose : fl::PurposesOf(ledger)) {
        text += (text.empty() ? "" : "; ") + std::string(purpose.name) + " " + fl::ChangeText(purpose.credits);
        sum += purpose.credits;
        CHECK(std::string(purpose.note).back() == '.');
    }
    // Nothing was spent on supplies: no line for them.
    CHECK_EQ(text, std::string("Other income +142,365; Mission pay +18,700; Goods sold +12,480; Equipment -118,625; Ships -31,940; Other costs -1,275; Goods bought -845"));
    CHECK_EQ(sum, ledger.last);
    CHECK(fl::PurposesOf(fl::Ledger()).empty());
}

// --- the player's own career --------------------------------------------------------------------------

TEST(fulldata_the_players_career_in_words)
{
    std::filesystem::path folder;
    const fl::Index* index = fulldata::Install();
    if (index == nullptr || !fulldata::Saves(&folder))
        return;
    std::vector<std::string> problems;
    const std::vector<fl::Snapshot> saves = fl::ReadSnapshots(folder, &problems);
    const fl::Catalog catalog(*index);
    const fl::Narrator narrator(catalog);
    const fl::Lineage lineage = fl::TraceLineage(saves);
    std::printf("    %d of %zu saves follow one that was made later by the clock\n", static_cast<int>(std::count(lineage.againstClock.begin(), lineage.againstClock.end(), 1)),
                saves.size());

    const std::string file = fulldata::Variable("FLHDE_WORDS");
    std::ofstream out;
    if (!file.empty())
        out.open(std::filesystem::u8path(file), std::ios::binary);

    size_t events = 0, lines = 0, longest = 0, most = 0;
    for (const fl::Lineage::Career& career : lineage.careers) {
        int number = 0;
        for (const fl::Flight& flight : fl::FlightsOf(catalog, saves, fl::StretchesOf(catalog, saves, career.line))) {
            const fl::FlightWords words = narrator.Tell(flight);
            CHECK(!words.route.empty());
            events += flight.events.size();
            double credits = 0.0;
            size_t inFlight = 0;
            const auto check = [&](const std::string& text) {
                longest = std::max(longest, text.size());
                CHECK(text.find("  ") == std::string::npos && text.find('\n') == std::string::npos);
                // Only characters the window's font has.
                for (size_t i = 0; i < text.size();) {
                    const unsigned char c = static_cast<unsigned char>(text[i]);
                    const int more = c < 0x80 ? 0 : c < 0xE0 ? 1 : c < 0xF0 ? 2 : 3;
                    char32_t letter = c < 0x80 ? c : c < 0xE0 ? c & 0x1Fu : c < 0xF0 ? c & 0x0Fu : c & 0x07u;
                    for (int k = 1; k <= more && i + k < text.size(); ++k)
                        letter = (letter << 6) | (static_cast<unsigned char>(text[i + k]) & 0x3Fu);
                    if (!fl::InTextRanges(letter))
                        std::printf("    not in the font: %X in '%s'\n", static_cast<unsigned>(letter), text.c_str());
                    CHECK(fl::InTextRanges(letter));
                    i += 1u + static_cast<size_t>(more);
                }
            };
            for (const fl::Chapter& chapter : words.chapters) {
                check(fl::TextOf(chapter.title));
                CHECK(chapter.titleIsEvent || !chapter.lines.empty());
                for (const fl::EventLine& line : chapter.lines) {
                    ++lines;
                    ++inFlight;
                    credits += line.credits;
                    check(fl::TextOf(line));
                    CHECK(!line.words.empty());
                    CHECK_EQ(line.amount.empty(), line.credits == 0.0);
                    for (const fl::Words& folded : line.folded)
                        check(fl::TextOf(folded));
                }
            }
            // The amounts beside the lines come to what the flight did to the credits.
            CHECK_NEAR(credits, flight.credits, 0.001);
            most = std::max(most, inFlight);

            const time_t seconds = static_cast<time_t>(flight.ended / 10000000u - 11644473600u);
            std::tm when = {};
            gmtime_s(&when, &seconds);
            char written[40];
            std::strftime(written, sizeof(written), "%Y-%m-%d %H:%M", &when);
            out << "\n" << ++number << ". " << Head(words) << " | " << written << "\n";
            for (const fl::Chapter& chapter : words.chapters) {
                out << "   " << fl::TextOf(chapter.title) << "\n";
                for (const fl::EventLine& line : chapter.lines) {
                    out << "      " << fl::TextOf(line) << "\n";
                    if (line.topic == Topic::Standing && line.folded.size() > 3)
                        continue;
                    for (const fl::Words& folded : line.folded)
                        out << "         " << fl::TextOf(folded).substr(0, 100) << "\n";
                }
            }
        }
    }
    for (const fl::Lineage::Career& career : lineage.careers) {
        const fl::Ledger ledger = fl::MakeLedger(catalog, saves, fl::StretchesOf(catalog, saves, career.line));
        double sum = ledger.first;
        for (const fl::Purpose& purpose : fl::PurposesOf(ledger)) {
            sum += purpose.credits;
            out << "\n" << purpose.name << ": " << fl::ChangeText(purpose.credits);
        }
        CHECK_NEAR(sum, ledger.last, 0.001);
        for (const fl::Ledger::Run& run : ledger.runs)
            out << "\nrun: " << run.units << " " << run.good.name << ", " << (run.from.Known() ? run.from.baseName : std::string("-")) << " > " << run.to.baseName << ": "
                << fl::ChangeText(run.Profit()) << ", " << run.trips << " trip(s), " << fl::PlayedText(run.seconds) << (run.addsUp ? "" : ", a guess");
        for (const fl::Ledger::GoodRecord& good : ledger.goods)
            out << "\ngood: " << good.good.name << ": bought " << good.bought << ", picked up " << good.pickedUp << ", sold " << good.sold << ", lost " << good.lost << ", held "
                << good.held << ", " << fl::ChangeText(good.Profit());
        out << "\n";
    }
    std::printf("    %zu events in %zu lines, %zu in the longest flight; the longest line has %zu letters\n", events, lines, most, longest);
    CHECK(lines < events);
}
