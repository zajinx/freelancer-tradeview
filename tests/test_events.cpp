#include "testing.h"

#include <algorithm>
#include <cmath>
#include <random>

#include "fixture_install.h"
#include "fixture_saves.h"
#include "fldata/events.h"
#include "fldata/flhash.h"
#include "fldata/lineage.h"
#include "fulldata.h"

// On the hand-made install (tests/fixtures/mini), with the saves under tests/fixtures/saves/past
// (told in make_saves.py) and with snapshots made here.
namespace {

using fl::CreateId;
using fl::EventKind;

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

// The mini install with what it lacks: things that are used up in flight, and a second ship. Beta
// Station sells the repair kits at 300, and the freighter, whose hull is 20,000. Planet Alpha sells
// a turret at 100.
const fl::Catalog& RichCatalog()
{
    static fl::Index index;
    static const fl::Catalog* catalog = nullptr;
    if (catalog != nullptr)
        return *catalog;
    index = Mini();
    const auto good = [](const char* nickname, fl::GoodCategory category, double price, const char* kind, double volume) {
        fl::Good made;
        made.nickname = nickname;
        made.category = category;
        made.price = price;
        if (kind != nullptr) {
            made.equipment = nickname;
            fl::Equipment item;
            item.nickname = nickname;
            item.kind = kind;
            item.volume = volume;
            index.goods.equipmentIndex[nickname] = static_cast<int>(index.goods.equipment.size());
            index.goods.equipment.push_back(item);
        }
        index.goods.goodIndex[nickname] = static_cast<int>(index.goods.goods.size());
        index.goods.goods.push_back(made);
        index.goodNames.push_back(nickname);
        index.goodPrices.push_back(price);
        index.goodVolumes.push_back(volume);
        return static_cast<int>(index.goods.goods.size()) - 1;
    };
    const int kit = good("kit", fl::GoodCategory::Equipment, 300, "RepairKit", 0);
    good("missile", fl::GoodCategory::Equipment, 10, "Munition", 0);
    const int turret = good("turret", fl::GoodCategory::Equipment, 100, "Gun", 0);
    const int hull = good("freighter_hull", fl::GoodCategory::ShipHull, 20000, nullptr, 0);
    index.goods.goods[static_cast<size_t>(hull)].ship = "freighter";
    const int package = good("freighter_package", fl::GoodCategory::Ship, 20000, nullptr, 0);
    index.goods.goods[static_cast<size_t>(package)].hull = "freighter_hull";
    fl::Ship ship;
    ship.nickname = "freighter";
    ship.holdSize = 80;
    index.goods.shipIndex["freighter"] = static_cast<int>(index.goods.ships.size());
    index.goods.ships.push_back(ship);
    const int beta = index.universe.FindBase("Bb01_01_Base");
    for (const int sold : {kit, package}) {
        fl::MarketGood line;
        line.good = sold;
        line.sells = true;
        index.markets.bases[static_cast<size_t>(beta)].goods.push_back(line);
    }
    fl::MarketGood line;
    line.good = turret;
    line.sells = true;
    index.markets.bases[static_cast<size_t>(index.universe.FindBase("Aa01_01_Base"))].goods.push_back(line);
    catalog = new fl::Catalog(index);
    return *catalog;
}

fl::Snapshot Past(const char* name)
{
    fl::Snapshot save;
    std::string error;
    CHECK(fl::LoadSnapshot(FixtureSaves() / "past" / name, &save, &error));
    return save;
}

// --- snapshots made here ------------------------------------------------------------------------

// A pilot with 10,000 credits in a test fighter who has been to these systems. Every gate and
// every way through a hole on the map is one of `seen`.
fl::Snapshot Pilot(const char* system, const char* base, std::vector<const char*> systems, std::vector<const char*> seen = {})
{
    fl::Snapshot save;
    save.pilot.system = system;
    save.pilot.base = base;
    save.room = base[0] != 0 ? 1 : 0;
    save.pilot.money = 10000;
    save.pilot.ship = CreateId("test_fighter");
    save.pilot.missionNum = 1;
    for (const char* name : systems) {
        save.visited.systems.insert(CreateId(name));
        save.visited.bases.insert(CreateId(std::string(name) + "_01_Base"));
    }
    for (const char* name : seen) {
        fl::Snapshot::Mark mark;
        mark.what = CreateId(name);
        mark.flags = 1;
        save.map.push_back(mark);
    }
    std::sort(save.map.begin(), save.map.end(), [](const auto& a, const auto& b) { return a.what < b.what; });
    return save;
}

const std::vector<const char*> kGates = {"Aa01_to_Bb01", "Bb01_to_Aa01", "Bb01_to_Cc01", "Cc01_to_Bb01"};

fl::Snapshot AtAlpha() { return Pilot("Aa01", "Aa01_01_Base", {"Aa01", "Bb01", "Cc01"}, kGates); }
fl::Snapshot AtBeta() { return Pilot("Bb01", "Bb01_01_Base", {"Aa01", "Bb01", "Cc01"}, kGates); }

// The same as the game saves it by itself: as the pilot leaves the base, still docked by the save but in none of
// its rooms any more; and, where the story asks for it, as they land, before they are in one.
fl::Snapshot Leaving(fl::Snapshot save)
{
    save.room = 0;
    save.pilot.description = fl::kAutoSaveTitle;
    return save;
}
fl::Snapshot Landing(fl::Snapshot save)
{
    save.room = 0;
    save.pilot.description = 32100;
    return save;
}

void Load(fl::Snapshot* save, const char* item, int count, double condition = 1.0, bool mission = false)
{
    fl::Snapshot::Carried carried;
    carried.item = CreateId(item);
    carried.count = count;
    carried.condition = condition;
    carried.mission = mission;
    save->hold.push_back(carried);
}

void Fit(fl::Snapshot* save, const char* item, const char* where)
{
    fl::Snapshot::Fitted fitted;
    fitted.item = CreateId(item);
    fitted.hardpoint = where;
    save->fitted.push_back(fitted);
}

void Destroy(fl::Snapshot* save, int count) { save->killsByShip.push_back({CreateId("test_fighter"), count}); }

// --- events as text -----------------------------------------------------------------------------

const char* Name(EventKind kind)
{
    switch (kind) {
    case EventKind::Began: return "Began";
    case EventKind::Repaired: return "Repaired";
    case EventKind::Sold: return "Sold";
    case EventKind::ShipChanged: return "ShipChanged";
    case EventKind::Removed: return "Removed";
    case EventKind::Fitted: return "Fitted";
    case EventKind::Bought: return "Bought";
    case EventKind::MissionTaken: return "MissionTaken";
    case EventKind::Left: return "Left";
    case EventKind::Travelled: return "Travelled";
    case EventKind::FoundSystem: return "FoundSystem";
    case EventKind::FoundBase: return "FoundBase";
    case EventKind::UsedHole: return "UsedHole";
    case EventKind::FoundHole: return "FoundHole";
    case EventKind::Charted: return "Charted";
    case EventKind::Destroyed: return "Destroyed";
    case EventKind::Damaged: return "Damaged";
    case EventKind::PickedUp: return "PickedUp";
    case EventKind::Used: return "Used";
    case EventKind::Lost: return "Lost";
    case EventKind::MissionDone: return "MissionDone";
    case EventKind::MissionFailed: return "MissionFailed";
    case EventKind::MissionGivenUp: return "MissionGivenUp";
    case EventKind::StoryReached: return "StoryReached";
    case EventKind::StoryNote: return "StoryNote";
    case EventKind::Landed: return "Landed";
    case EventKind::LevelChanged: return "LevelChanged";
    case EventKind::StandingChanged: return "StandingChanged";
    case EventKind::OtherMoney: return "OtherMoney";
    }
    return "?";
}

std::string Number(double value)
{
    char text[40];
    std::snprintf(text, sizeof(text), "%.15g", value);
    return text;
}

// "Sold 30 Gold @Beta Station +4500=": after credits, '=' where they add up to the last one, '~' for a
// listed price, '!' where they were read from a save.
std::string Say(const fl::Event& event)
{
    std::string text = Name(event.kind);
    if (event.count != 0)
        text += " " + std::to_string(event.count);
    if (!event.what.name.empty())
        text += " " + event.what.name;
    if (!event.old.name.empty())
        text += " for " + event.old.name;
    if (!event.against.name.empty())
        text += " against " + event.against.name;
    if (event.traded != 0)
        text += " traded " + std::to_string(event.traded);
    if (event.place.Known())
        text += " @" + (event.place.baseName.empty() ? event.place.systemName : event.place.baseName);
    for (const fl::Hop& hop : event.way)
        text += " " + hop.fromName + ">" + hop.toName + (hop.kind == fl::JumpKind::Hole ? "(hole)" : "") + (hop.fresh ? "*" : "");
    if (!event.supported)
        text += " unsupported";
    if (event.number != 0 || event.numberBefore != 0)
        text += " " + std::to_string(event.numberBefore) + "->" + std::to_string(event.number);
    if (event.before != 0.0 || event.after != 0.0)
        text += " " + Number(std::round(event.before * 1000) / 1000) + ".." + Number(std::round(event.after * 1000) / 1000);
    if (event.crossing == fl::Crossing::BecameHostile)
        text += " hostile";
    if (event.crossing == fl::Crossing::NoLongerHostile)
        text += " not hostile";
    if (event.crossing == fl::Crossing::BecameFriendly)
        text += " friendly";
    if (event.crossing == fl::Crossing::NoLongerFriendly)
        text += " not friendly";
    if (event.textId != 0)
        text += " #" + std::to_string(event.textId);
    if (event.story)
        text += " story";
    if (event.withShip)
        text += " with ship";
    if (event.forMission)
        text += " for mission";
    if (event.amount != 0.0)
        text += " pays " + Number(event.amount);
    if (event.credits != 0.0 || event.money != fl::Money::None)
        text += (event.credits > 0.0 ? " +" : " ") + Number(event.credits);
    if (event.money == fl::Money::Estimated)
        text += "~";
    if (event.money == fl::Money::AddsUp)
        text += "=";
    if (event.money == fl::Money::Exact)
        text += "!";
    return text;
}

std::string Say(const std::vector<fl::Event>& events)
{
    std::string text;
    for (const fl::Event& event : events)
        text += (text.empty() ? "" : "; ") + Say(event);
    return text;
}

double Sum(const std::vector<fl::Event>& events)
{
    double sum = 0.0;
    for (const fl::Event& event : events)
        sum += event.credits;
    return sum;
}

// What happened between two snapshots; only the kinds asked for, if any are.
std::string Between(const fl::Catalog& catalog, const fl::Snapshot& before, const fl::Snapshot& after, std::vector<EventKind> only = {})
{
    std::vector<fl::Event> events = fl::EventsBetween(catalog, before, after);
    CHECK_EQ(Sum(events), after.pilot.money - before.pilot.money);
    if (!only.empty())
        events.erase(std::remove_if(events.begin(), events.end(),
                                    [&only](const fl::Event& event) { return std::find(only.begin(), only.end(), event.kind) == only.end(); }),
                     events.end());
    return Say(events);
}

const std::vector<EventKind> kTrade = {EventKind::Sold, EventKind::Bought, EventKind::PickedUp, EventKind::Used, EventKind::Lost, EventKind::OtherMoney,
                                       EventKind::Fitted, EventKind::Removed, EventKind::ShipChanged};

std::string Way(const fl::Snapshot& before, const fl::Snapshot& after)
{
    bool supported = true;
    std::string text;
    for (const fl::Hop& hop : fl::WayFlown(MiniCatalog(), before, after, &supported))
        text += (text.empty() ? "" : " ") + hop.fromName + ">" + hop.toName + (hop.kind == fl::JumpKind::Hole ? "(hole)" : "");
    return text + (supported ? "" : " unsupported");
}

}  // namespace

// --- the catalog --------------------------------------------------------------------------------

TEST(events_catalog_finds_what_a_save_names)
{
    const fl::Catalog& catalog = MiniCatalog();
    CHECK_EQ(catalog.Good(CreateId("commodity_gold")).name, std::string("Gold"));
    CHECK_EQ(catalog.Good(CreateId("COMMODITY_GOLD")).nickname, std::string("commodity_gold"));
    CHECK(catalog.WareOf(CreateId("commodity_gold")) == fl::Ware::Commodity);
    CHECK(catalog.WareOf(CreateId("test_gun_01")) == fl::Ware::Equipment);
    CHECK(catalog.WareOf(CreateId("test_gun_01_ammo")) == fl::Ware::Supplies);
    CHECK(catalog.WareOf(12345) == fl::Ware::None);
    CHECK_EQ(catalog.Good(12345).index, -1);
    CHECK_EQ(catalog.Good(12345).id, 12345u);
    // Equipment that is not for sale has no good, but it has a name.
    CHECK_EQ(catalog.Good(CreateId("test_gun_01_ammo")).index, -1);
    CHECK_EQ(catalog.Good(CreateId("test_gun_01_ammo")).name, std::string("test_gun_01_ammo"));
    CHECK_EQ(catalog.Ship(CreateId("test_fighter")).name, std::string("Test Fighter"));
    CHECK_EQ(catalog.Faction("LI_N_GRP").name, std::string("Alpha Navy"));
    CHECK_EQ(catalog.FactionById(fl::FactionId("fc_b_grp")).name, std::string("Bandits"));
    CHECK_EQ(catalog.FactionByName(65598).name, std::string("Alpha Police"));
    CHECK_EQ(catalog.FactionByName(65599).name, std::string("Alpha Police"));  // by its short name
    CHECK_EQ(catalog.FactionByName(0).index, -1);
    CHECK_EQ(catalog.Text(65616), std::string("Gold holds steady"));

    const fl::Place place = catalog.Of(AtBeta());
    CHECK_EQ(place.baseName, std::string("Beta Station"));
    CHECK_EQ(place.systemName, std::string("Beta"));
    const fl::Place space = catalog.Of(Pilot("Dd01", "", {}));
    CHECK_EQ(space.base, -1);
    CHECK_EQ(space.systemName, std::string("Delta"));
    CHECK(!catalog.Of(Pilot("Zz99", "Lost_Base", {})).Known());
}

// --- the made-up career -------------------------------------------------------------------------

TEST(events_goods_bought_without_leaving)
{
    CHECK_EQ(Between(MiniCatalog(), Past("a1-start.fl"), Past("a2-loaded.fl")), std::string("Bought 30 Gold @Planet Alpha -1500="));
}

// With the game's own saves the first save after a landing is the one made as the pilot leaves again: a flight has what was sold where it
// ended, and what was bought there for the next one. The flight says how much that was. (c3y-opus M3, c3y-fable S1.)
namespace {

std::vector<fl::Flight> FlightsBy(const fl::Catalog& catalog, const std::vector<fl::Snapshot>& saves)
{
    std::vector<int> line;
    for (size_t i = 0; i < saves.size(); ++i)
        line.push_back(static_cast<int>(i));
    return fl::FlightsOf(catalog, saves, fl::StretchesOf(catalog, saves, line));
}

// "-1700, -200 of it to go on": all that a flight did to the credits, and what of that it leaves out; '~' where that is an estimate,
// "less old" where something was traded in for it.
std::string Onward(const fl::Flight& flight)
{
    std::string text = Number(flight.credits);
    if (flight.boughtToGoOn != 0.0)
        text += ", " + Number(flight.boughtToGoOn) + (flight.onwardIsKnown ? "" : "~") + (flight.onwardTradedIn ? " less old" : "") + " of it to go on";
    return text;
}
std::string Onward(const fl::Catalog& catalog, const std::vector<fl::Snapshot>& saves)
{
    std::string text;
    for (const fl::Flight& flight : FlightsBy(catalog, saves))
        text += (text.empty() ? "" : "; ") + Onward(flight);
    return text;
}

fl::Snapshot With(fl::Snapshot save, double money, const char* item = nullptr, int count = 0)
{
    save.pilot.money = money;
    if (item != nullptr)
        Load(&save, item, count);
    return save;
}

}  // namespace

TEST(events_a_flight_says_what_was_bought_at_its_end_for_the_way_on)
{
    // 10 gold are 500 credits at Planet Alpha and 1,500 at Beta Station; 20 water are 200 at Beta Station, and Planet Alpha sells none.
    const fl::Snapshot empty = With(Leaving(AtAlpha()), 10000), loaded = With(Leaving(AtAlpha()), 10000, "commodity_gold", 10);
    CHECK_EQ(Onward(MiniCatalog(), {loaded, With(Leaving(AtBeta()), 11300, "commodity_water", 20)}), std::string("1300, -200 of it to go on"));
    // Also where nothing was sold: the next load is no loss of the flight that ended there.
    CHECK_EQ(Onward(MiniCatalog(), {empty, With(Leaving(AtBeta()), 9800, "commodity_water", 20)}), std::string("-200, -200 of it to go on"));
    // By a save made in a room as well. The pilot has not left yet, and may never.
    CHECK_EQ(Onward(MiniCatalog(), {empty, With(AtBeta(), 9800, "commodity_water", 20)}), std::string("-200, -200 of it to go on"));
    // Something else came in or went out besides: the price is the listed one, and an estimate.
    CHECK_EQ(Onward(MiniCatalog(), {empty, With(Leaving(AtBeta()), 10577, "commodity_water", 20)}), std::string("577, -200~ of it to go on"));

    // Sold there and nothing bought; bought before the flight and sold after it; one that is still under way.
    CHECK_EQ(Onward(MiniCatalog(), {loaded, With(Leaving(AtBeta()), 11500)}), std::string("1500"));
    CHECK_EQ(Onward(MiniCatalog(), {With(AtAlpha(), 10500), loaded, With(Leaving(AtBeta()), 11500)}), std::string("1000"));
    CHECK_EQ(Onward(MiniCatalog(), {loaded, With(Pilot("Bb01", "", {"Aa01", "Bb01", "Cc01"}, kGates), 10000, "commodity_gold", 10)}), std::string("0"));
    // A save between landing and buying: what was bought is in the next flight to begin with.
    CHECK_EQ(Onward(MiniCatalog(), {loaded, With(AtBeta(), 11500), With(Leaving(AtBeta()), 11300, "commodity_water", 20)}), std::string("1500; -200"));
}

TEST(events_what_may_have_been_bought_for_the_flight_itself_stays_in_its_amount)
{
    // The gun is 2,200 at Planet Alpha and 2,000 at Beta Station. From a room of the one to the other, and the credits do not come out: it
    // is told at the cheaper one, and that is all that speaks for it.
    const fl::Snapshot bought = With(Leaving(AtBeta()), 8500, "test_gun_01", 1);
    CHECK_EQ(Onward(MiniCatalog(), {AtAlpha(), bought}), std::string("-1500"));
    // They do come out with Beta Station, and with it alone.
    CHECK_EQ(Onward(MiniCatalog(), {AtAlpha(), With(bought, 8000)}), std::string("-2000, -2000 of it to go on"));
    // Saved on leaving Planet Alpha: nothing was bought there any more.
    CHECK_EQ(Onward(MiniCatalog(), {Leaving(AtAlpha()), bought}), std::string("-1500, -2000~ of it to go on"));
    // The other base does not sell it.
    CHECK_EQ(Onward(MiniCatalog(), {AtAlpha(), With(Leaving(AtBeta()), 10577, "commodity_water", 20)}), std::string("577, -200~ of it to go on"));
    // A base first landed on along the way sells it too.
    const fl::Snapshot gamma = Leaving(Pilot("Cc01", "Cc01_01_Base", {"Bb01", "Cc01"}, kGates));
    CHECK_EQ(Onward(MiniCatalog(), {gamma, bought}), std::string("-1500"));
    CHECK_EQ(Onward(MiniCatalog(), {gamma, With(Leaving(AtBeta()), 10577, "commodity_water", 20)}), std::string("577, -200~ of it to go on"));

    // Saved as they landed, or nobody knows when: by the save nothing had been bought there yet.
    const fl::Snapshot load = With(AtBeta(), 9800, "commodity_water", 20);
    CHECK_EQ(Onward(MiniCatalog(), {Leaving(AtAlpha()), Landing(load)}), std::string("-200"));
    fl::Snapshot strange = load;
    strange.room = 0;
    CHECK_EQ(Onward(MiniCatalog(), {Leaving(AtAlpha()), strange}), std::string("-200"));
}

TEST(events_what_was_sold_again_before_leaving_was_not_for_the_way_on)
{
    const fl::Snapshot before = Leaving(AtAlpha()), bought = With(AtBeta(), 9800, "commodity_water", 20);
    CHECK_EQ(Onward(MiniCatalog(), {before, bought, With(Leaving(AtBeta()), 9950, "commodity_water", 5)}), std::string("-200, -50 of it to go on; 150"));
    CHECK_EQ(Onward(MiniCatalog(), {before, bought, With(AtBeta(), 9950, "commodity_water", 5), Leaving(AtBeta())}), std::string("-200; 200"));
    // Sold where the next flight ended: that is what it was bought for.
    CHECK_EQ(Onward(MiniCatalog(), {before, bought, Leaving(bought), With(Leaving(AtAlpha()), 10200)}), std::string("-200, -200 of it to go on; 400"));
    // Also where the next base pays no more than this one: the credits come out with either, and here nothing was sold any more.
    const fl::Snapshot gun = With(AtBeta(), 8000, "test_gun_01", 1), gone = With(Leaving(Pilot("Aa01", "Aa01_01_Base", {"Aa01", "Bb01", "Cc01"}, kGates)), 8600);
    CHECK_EQ(Onward(MiniCatalog(), {before, gun, Leaving(gun), gone}), std::string("-2000, -2000 of it to go on; 600"));
    CHECK_EQ(Onward(MiniCatalog(), {before, gun, With(gone, 8660)}), std::string("-2000, -2000 of it to go on; 660"));
    // And sold at the same base, but after another flight.
    fl::Snapshot back = With(Leaving(AtBeta()), 10000);
    Destroy(&back, 1);
    CHECK_EQ(Onward(MiniCatalog(), {before, bought, Leaving(bought), back}), std::string("-200, -200 of it to go on; 200"));
    // That flight may have left no trace but the save the story asked for as it landed.
    const fl::Snapshot sold = With(Leaving(AtBeta()), 10000);
    CHECK_EQ(Onward(FlightsBy(MiniCatalog(), {before, Leaving(bought), Landing(bought), sold}).front()), std::string("-200, -200 of it to go on"));
    // Without it nothing tells it from a game that was left and gone on with: the amount stays as it is.
    CHECK_EQ(Onward(FlightsBy(MiniCatalog(), {before, Leaving(bought), sold}).front()), std::string("-200"));
}

// The ship's old things go against the price of its new ones: else what a gun or the old engine fetched would read as earned by the flight.
TEST(events_what_the_ship_got_at_the_end_counts_less_what_was_traded_in)
{
    // A turret (30 as a used one) taken off and sold, and a gun at 2,000 bought and fitted.
    fl::Snapshot before = Leaving(AtAlpha()), after = Leaving(AtBeta());
    Fit(&before, "turret", "HpTurret01");
    fl::Snapshot sold = With(after, 10030);
    Fit(&after, "test_gun_01", "HpWeapon01");
    CHECK_EQ(Onward(RichCatalog(), {before, With(after, 8030)}), std::string("-1970, -1970~ less old of it to go on"));
    // Only taken off and sold: income, and no price it could go against. A load bought beside it is another matter.
    CHECK_EQ(Onward(RichCatalog(), {before, sold}), std::string("30"));
    CHECK_EQ(Onward(RichCatalog(), {before, With(sold, 9830, "commodity_water", 20)}), std::string("-170, -200 of it to go on"));
    // Sold out of the hold: loot, so income of the flight.
    fl::Snapshot loot = Leaving(AtAlpha());
    Load(&loot, "turret", 1);
    CHECK_EQ(Onward(RichCatalog(), {loot, With(after, 8030)}), std::string("-1970, -2000 of it to go on"));

    // Another ship at 20,000, for the old one (0.8 of 10,000) with its engine (0.3 of 500).
    before = With(Leaving(AtAlpha()), 50000);
    Fit(&before, "test_engine_01", "HpEngine01");
    after = With(Leaving(AtBeta()), 50000 - 20000 + 8000 + 150);
    after.pilot.ship = CreateId("freighter");
    CHECK_EQ(Onward(RichCatalog(), {before, after}), std::string("-11850, -11850 less old of it to go on"));
    after.pilot.money += 777;
    CHECK_EQ(Onward(RichCatalog(), {before, after}), std::string("-11073, -11850~ less old of it to go on"));
}

TEST(events_a_flight_that_ends_in_space)
{
    CHECK_EQ(Between(MiniCatalog(), Past("a2-loaded.fl"), Past("a3-ambush.fl")),
             std::string("MissionTaken story; Left @Planet Alpha; Travelled 1 Alpha>Beta*; FoundSystem @Beta; Destroyed 2 Test Fighter; Damaged 1 1..0.9; "
                         "PickedUp 1 TEST LASER; StoryReached 2->2 #32005; StoryNote #30010"));
}

TEST(events_landing_and_a_chapter_of_the_story)
{
    CHECK_EQ(Between(MiniCatalog(), Past("a3-ambush.fl"), Past("a4-beta.fl")),
             std::string("FoundBase @Beta Station; MissionDone 1 story; StoryReached 2->5; StoryNote #30020; Landed @Beta Station; Repaired 1 0.9..1; "
                         "LevelChanged 1->2; OtherMoney +2000"));
}

TEST(events_a_trade_whose_credits_come_out)
{
    // Gamma Outpost would have paid 6,000 for the gold, but only the sale at Beta Station adds up.
    CHECK_EQ(Between(MiniCatalog(), Past("a4-beta.fl"), Past("a5-gamma.fl")),
             std::string("Sold 30 Gold @Beta Station +4500=; Fitted 1 TEST LASER; Bought 20 Water @Beta Station -200=; Left @Beta Station; "
                         "Travelled 1 Beta>Gamma*; FoundSystem @Gamma; FoundBase @Gamma Outpost; FoundHole @Gamma Gamma>Delta(hole)*; Destroyed 3 Test Fighter; "
                         "MissionDone 1 Alpha Police against Bandits +1000!; Landed @Gamma Outpost; StandingChanged Bandits -0.5..-0.62 hostile; "
                         "StandingChanged Alpha Police 0.1..0.22"));
}

TEST(events_back_on_the_other_branch)
{
    CHECK_EQ(Between(MiniCatalog(), Past("a4-beta.fl"), Past("b1-back-home.fl")),
             std::string("Left @Beta Station; Travelled 1 Beta>Alpha; Destroyed 1 Test Fighter; MissionFailed 1; Landed @Planet Alpha"));
    // The credits do not come out whatever is tried: each at the best price, and the rest is said to be missing.
    CHECK_EQ(Between(MiniCatalog(), Past("b1-back-home.fl"), Past("b2-new-job.fl")),
             std::string("Sold 1 TEST LASER @Planet Alpha +495~; Left @Planet Alpha; Travelled 1 Alpha>Beta; StoryReached 5->8; StoryNote #30030; Landed @Beta Station; Sold 30 Gold @Beta Station "
                         "+4500~; Bought 10 Water @Beta Station -100~; MissionTaken Alpha Police against Bandits @Beta Station pays 1500; "
                         "LevelChanged 2->3; OtherMoney -2495"));
}

TEST(events_none_where_nothing_happened)
{
    CHECK_EQ(Between(MiniCatalog(), Past("b2-new-job.fl"), Past("b3-idle.fl")), std::string());
}

TEST(events_what_is_read_and_what_is_worked_out)
{
    for (const fl::Event& event : fl::EventsBetween(MiniCatalog(), Past("a4-beta.fl"), Past("a5-gamma.fl"))) {
        const bool workedOut = event.kind == EventKind::Sold || event.kind == EventKind::Bought || event.kind == EventKind::Travelled;
        CHECK_EQ(event.exact, !workedOut);
        if (event.kind == EventKind::Sold) {
            CHECK_EQ(event.unitPrice, 150.0);
            CHECK(event.ware == fl::Ware::Commodity);
            CHECK(event.when == fl::When::AtStart);
        }
    }
}

// --- trade --------------------------------------------------------------------------------------

TEST(events_trade_goes_where_it_pays_unless_the_credits_say_otherwise)
{
    fl::Snapshot before = AtAlpha(), after = AtBeta();
    Load(&before, "commodity_gold", 10);
    after.pilot.money = 10777;  // 500 at Planet Alpha, 1,500 at Beta Station
    CHECK_EQ(Between(MiniCatalog(), before, after, kTrade), std::string("Sold 10 Gold @Beta Station +1500~; OtherMoney -723"));
    after.pilot.money = 10500;
    CHECK_EQ(Between(MiniCatalog(), before, after, kTrade), std::string("Sold 10 Gold @Planet Alpha +500="));
    after.pilot.money = 10501;  // one credit off is rounding, and goes where the credits went
    CHECK_EQ(Between(MiniCatalog(), before, after, kTrade), std::string("Sold 10 Gold @Planet Alpha +501="));

    // Saved by the game on landing: there was no time to sell anything there yet.
    after = Landing(after);
    after.pilot.money = 10777;
    CHECK_EQ(Between(MiniCatalog(), before, after, kTrade), std::string("Sold 10 Gold @Planet Alpha +500~; OtherMoney +277"));
    after.pilot.money = 11500;
    CHECK_EQ(Between(MiniCatalog(), before, after, kTrade), std::string("Sold 10 Gold @Beta Station +1500="));
}

// The game saves by itself when the pilot leaves a base. By then all that was to be done there is done, so it is done
// at the base that is left in the later save, and at the one left in the save before nothing is done any more.
TEST(events_a_save_made_on_leaving_has_all_that_was_done_there)
{
    fl::Snapshot before = Leaving(AtAlpha()), after = Leaving(AtBeta());
    Load(&before, "commodity_gold", 10);  // 500 at Planet Alpha, 1,500 at Beta Station
    after.pilot.money = 10777;            // and something else was paid for
    CHECK_EQ(Between(MiniCatalog(), before, after, kTrade), std::string("Sold 10 Gold @Beta Station +1500~; OtherMoney -723"));
    after.pilot.money = 11500;
    CHECK_EQ(Between(MiniCatalog(), before, after, kTrade), std::string("Sold 10 Gold @Beta Station +1500="));

    // Bought: Planet Alpha has the gun as well, at 2,200.
    before = Leaving(AtAlpha());
    after = Leaving(AtBeta());
    Load(&after, "test_gun_01", 1);
    after.pilot.money = 7900;
    CHECK_EQ(Between(MiniCatalog(), before, after, kTrade), std::string("Bought 1 TEST LASER @Beta Station -2000~; OtherMoney -100"));

    // From a room of the base to leaving another: both bases count, and the better one is taken.
    before = AtAlpha();
    Load(&before, "commodity_gold", 10);
    after = Leaving(AtBeta());
    after.pilot.money = 10777;
    CHECK_EQ(Between(MiniCatalog(), before, after, kTrade), std::string("Sold 10 Gold @Beta Station +1500~; OtherMoney -723"));

    // Left, fought, and back to the same base: sold after that, not before.
    before = Leaving(AtAlpha());
    Load(&before, "commodity_gold", 10);
    after = Leaving(AtAlpha());
    Destroy(&after, 1);
    after.pilot.money = 10500;
    CHECK_EQ(Between(MiniCatalog(), before, after),
             std::string("Left @Planet Alpha; Destroyed 1 Test Fighter; Landed @Planet Alpha; Sold 10 Gold @Planet Alpha +500="));

    // The game left while docked, and the save it made then loaded again: there is one base only, and no doubt.
    after = AtAlpha();
    after.pilot.money = 10500;
    CHECK_EQ(Between(MiniCatalog(), before, after), std::string("Sold 10 Gold @Planet Alpha +500="));
    CHECK(fl::EventsBetween(MiniCatalog(), before, after)[0].PlaceIsKnown());
}

// Docked, in no room, and with a title that is neither the game's own nor one of its story: no save the game is known to make. Whether
// the trades at that base were made by then nobody can say, so where any beside it was made is a guess, also if the credits come out.
TEST(events_beside_a_save_of_no_known_kind_a_place_is_a_guess)
{
    for (const uint32_t title : {0u, 1u, 1627u, 1629u, 1700u, 31999u, 33400u, 0xFFFFFFFFu}) {
        const auto strange = [title](fl::Snapshot save) {
            save.room = 0;
            save.pilot.description = title;
            CHECK(!fl::MadeOnLeaving(save) && !fl::MadeOnLanding(save) && fl::MadeNobodyKnowsWhen(save));
            return save;
        };
        const auto guessed = [](const fl::Catalog& catalog, const fl::Snapshot& before, const fl::Snapshot& after) {
            int trades = 0, guesses = 0;
            for (const fl::Event& event : fl::EventsBetween(catalog, before, after))
                if (event.place.base >= 0 && (event.kind == EventKind::Sold || event.kind == EventKind::ShipChanged || event.traded > 0)) {
                    ++trades;
                    guesses += !event.PlaceIsKnown();
                }
            CHECK(trades > 0);
            return guesses == trades;
        };
        const std::vector<std::pair<fl::Snapshot, fl::Snapshot>> between = {
            {strange(AtAlpha()), AtBeta()},          {AtAlpha(), strange(AtBeta())},          {strange(AtAlpha()), strange(AtBeta())},
            {strange(AtAlpha()), Leaving(AtBeta())}, {Leaving(AtAlpha()), strange(AtBeta())}, {strange(AtAlpha()), Landing(AtBeta())}};
        for (auto [before, after] : between) {
            Load(&before, "commodity_gold", 10);
            for (const double credits : {500.0, 1500.0, 777.0}) {  // sold at Planet Alpha; at Beta Station; and something else besides
                after.pilot.money = before.pilot.money + credits;
                CHECK(guessed(MiniCatalog(), before, after));
            }
            before.hold.clear();
            Fit(&before, "test_engine_01", "HpEngine01");
            after.pilot.ship = CreateId("freighter");  // and a ship, with what went with it
            after.pilot.money = before.pilot.money - 20000 + 0.8 * 10000 + 0.3 * 500;
            CHECK(guessed(RichCatalog(), before, after));
        }
        // Not where there is one base only: whenever the save was made, it was there.
        for (auto [before, after] : std::vector<std::pair<fl::Snapshot, fl::Snapshot>>{{strange(AtAlpha()), AtAlpha()}, {AtAlpha(), strange(AtAlpha())}}) {
            Load(&before, "commodity_gold", 10);
            after.pilot.money = before.pilot.money + 500.0;
            CHECK_EQ(Between(MiniCatalog(), before, after, kTrade), std::string("Sold 10 Gold @Planet Alpha +500="));
            CHECK(!guessed(MiniCatalog(), before, after));
        }
    }
    // What the game does make is of a known kind, or was made in a room or in space.
    CHECK(fl::MadeOnLanding(Landing(AtBeta())) && !fl::MadeNobodyKnowsWhen(Landing(AtBeta())));
    CHECK(fl::MadeOnLeaving(Leaving(AtBeta())) && !fl::MadeNobodyKnowsWhen(Leaving(AtBeta())));
    CHECK(!fl::MadeNobodyKnowsWhen(AtBeta()) && !fl::MadeNobodyKnowsWhen(Pilot("Bb01", "", {"Bb01"})));
}

TEST(events_a_save_made_on_landing_has_nothing_that_was_done_there)
{
    fl::Snapshot before = AtAlpha(), after = Landing(AtBeta());
    Load(&before, "commodity_gold", 10);
    after.pilot.money = 10777;
    CHECK_EQ(Between(MiniCatalog(), before, after, kTrade), std::string("Sold 10 Gold @Planet Alpha +500~; OtherMoney +277"));
    // And with that save the one before, it is all still to be done there.
    before = Landing(AtAlpha());
    Load(&before, "commodity_gold", 10);
    after = AtBeta();
    after.pilot.money = 10500;
    CHECK_EQ(Between(MiniCatalog(), before, after, kTrade), std::string("Sold 10 Gold @Planet Alpha +500="));
}

// Where the credits come out with a base at which, by the saves, nothing can have been traded any more (or yet), the
// pilot was back there without a trace, or it is chance. It is taken, and it is a guess.
TEST(events_a_trade_where_none_can_have_been_is_a_guess)
{
    const auto known = [](const fl::Snapshot& before, const fl::Snapshot& after) {
        for (const fl::Event& event : fl::EventsBetween(MiniCatalog(), before, after))
            if (event.kind == EventKind::Sold)
                return event.place.baseName + (event.PlaceIsKnown() ? "" : ", probably");
        return std::string("nothing sold");
    };
    fl::Snapshot before = AtAlpha(), after = AtBeta();
    Load(&before, "commodity_gold", 10);
    after.pilot.money = 10500;
    CHECK_EQ(known(before, after), std::string("Planet Alpha"));
    CHECK_EQ(known(Leaving(before), Leaving(after)), std::string("Planet Alpha, probably"));
    CHECK_EQ(known(before, Leaving(after)), std::string("Planet Alpha"));
    after.pilot.money = 11500;
    CHECK_EQ(known(before, Leaving(after)), std::string("Beta Station"));
    CHECK_EQ(known(Leaving(before), Leaving(after)), std::string("Beta Station"));
    CHECK_EQ(known(before, Landing(after)), std::string("Beta Station, probably"));

    // Used equipment fetches the same nearly everywhere. Of two bases that both make the credits come out it is the one
    // where there was still time for it, and still a guess.
    before = AtAlpha();
    after = AtBeta();
    Load(&before, "test_engine_01", 1);
    after.pilot.money = 10150;
    CHECK_EQ(known(Leaving(before), Leaving(after)), std::string("Beta Station, probably"));
    CHECK_EQ(known(before, Landing(after)), std::string("Planet Alpha, probably"));
}

TEST(events_what_else_is_done_at_a_base_goes_by_when_the_save_was_made)
{
    // A gun fitted from the hold, and the hull repaired.
    fl::Snapshot before = AtAlpha(), after = AtBeta();
    Load(&before, "test_gun_01", 1);
    before.hull = 0.5;
    Fit(&after, "test_gun_01", "HpWeapon01");
    const std::string way = "Travelled 1 Alpha>Beta";
    CHECK_EQ(Between(MiniCatalog(), before, after), "Repaired 0.5..1; Fitted 1 TEST LASER; Left @Planet Alpha; " + way + "; Landed @Beta Station");
    CHECK_EQ(Between(MiniCatalog(), Leaving(before), Leaving(after)),
             "Left @Planet Alpha; " + way + "; Landed @Beta Station; Repaired 0.5..1; Fitted 1 TEST LASER");
    // Repaired in flight, with nanobots: the save was made as they landed.
    before = Leaving(AtAlpha());
    before.hull = 0.5;
    CHECK_EQ(Between(MiniCatalog(), before, Landing(AtBeta())), "Left @Planet Alpha; " + way + "; Repaired 0.5..1; StoryReached 1->1 #32100; Landed @Beta Station");

    // A mission of the story taken, and one from the job board of the base the pilot had left and came back to.
    before = AtAlpha();
    after = AtBeta();
    after.storyMission = true;
    CHECK_EQ(Between(MiniCatalog(), before, after), "MissionTaken story; Left @Planet Alpha; " + way + "; Landed @Beta Station");
    CHECK_EQ(Between(MiniCatalog(), Leaving(before), Leaving(after)), "Left @Planet Alpha; " + way + "; Landed @Beta Station; MissionTaken story");
    before = Leaving(AtBeta());
    after = Leaving(AtBeta());
    Destroy(&after, 1);
    after.job.type = "DestroyMission";
    after.job.offeredBy = fl::FactionId("li_p_grp");
    after.job.against = fl::FactionId("fc_b_grp");
    after.job.offeredAt = CreateId("Bb01_01_Base");
    after.job.reward = 3100;
    CHECK_EQ(Between(MiniCatalog(), before, after), std::string("Left @Beta Station; Destroyed 1 Test Fighter; Landed @Beta Station; "
                                                                "MissionTaken Alpha Police against Bandits @Beta Station pays 3100"));
}

// A trader on the real map, whose saves are those the game makes by itself: as they leave a base, and as they come into another
// system. Here it is known where each thing was bought and sold. The last time round the same saves are read without
// saying which kind they are, which is how all of them were read before.
TEST(full_events_a_trader_whose_saves_the_game_made)
{
    const fl::Index* index = fulldata::Install();
    if (index == nullptr)
        return;
    const fl::Catalog catalog(*index);
    const int bases = static_cast<int>(index->universe.bases.size()), goods = static_cast<int>(index->goods.goods.size());
    const auto good = [index](int i) -> const fl::Good& { return index->goods.goods[static_cast<size_t>(i)]; };
    std::vector<std::vector<int>> sells(static_cast<size_t>(bases));
    std::vector<int> markets;
    for (int base = 0; base < bases; ++base) {
        for (int i = 0; i < goods; ++i)
            if (good(i).category == fl::GoodCategory::Commodity && index->Offer(base, i) != nullptr && index->Offer(base, i)->sells)
                sells[static_cast<size_t>(base)].push_back(i);
        if (!sells[static_cast<size_t>(base)].empty() && index->universe.bases[static_cast<size_t>(base)].system >= 0)
            markets.push_back(base);
    }
    CHECK(markets.size() > 100);

    struct Told {
        int trades = 0, elsewhere = 0, wrong = 0, wrongAndSure = 0, sure = 0;
    };
    // kind: the title the saves made at a base have. extra: whether money comes in that no trade explains.
    const auto fly = [&](uint32_t title, bool extra) {
        std::mt19937 dice(20261227);
        const auto one = [&dice](const std::vector<int>& of) { return of[dice() % of.size()]; };
        Told told;
        int at = markets.front();
        fl::Snapshot last;
        last.pilot.money = 1000000;
        last.pilot.ship = CreateId("ge_fighter");
        for (const fl::Base& base : index->universe.bases)
            last.visited.bases.insert(CreateId(base.nickname));
        for (const fl::System& system : index->universe.systems)
            last.visited.systems.insert(CreateId(system.nickname));
        const auto dock = [&](int base, fl::Snapshot* save) {
            save->pilot.base = index->universe.bases[static_cast<size_t>(base)].nickname;
            save->pilot.system = index->universe.systems[static_cast<size_t>(index->universe.bases[static_cast<size_t>(base)].system)].nickname;
            save->pilot.description = title;
        };
        dock(at, &last);
        for (int leg = 0; leg < 4000; ++leg) {
            const int system = index->universe.bases[static_cast<size_t>(at)].system;
            std::vector<int> near;
            for (const int base : markets)
                if (base != at && index->universe.bases[static_cast<size_t>(base)].system == system)
                    near.push_back(base);
            const int to = !near.empty() && dice() % 3 != 0 ? one(near) : one(markets);
            if (to == at)
                continue;
            if (index->universe.bases[static_cast<size_t>(to)].system != system) {
                last.pilot.base.clear();
                last.pilot.system = index->universe.systems[static_cast<size_t>(index->universe.bases[static_cast<size_t>(to)].system)].nickname;
                last.pilot.description = fl::kAutoSaveTitle;
            }
            fl::Snapshot save = last;
            dock(to, &save);
            save.pilot.secondsPlayed += 300;
            std::vector<fl::Snapshot::Carried> kept;
            const auto trade = [&](int what, int count) {
                save.pilot.money += std::round((count > 0 ? -1 : 1) * index->PriceAt(to, what) * std::abs(count));
            };
            for (const fl::Snapshot::Carried& load : save.hold) {
                const int what = catalog.Good(load.item).index;
                if (index->Offer(to, what) != nullptr)
                    trade(what, -load.count);
                else
                    kept.push_back(load);
            }
            save.hold = kept;
            const int buy = one(sells[static_cast<size_t>(to)]);
            const uint32_t item = CreateId(good(buy).nickname);
            if (std::none_of(kept.begin(), kept.end(), [item](const fl::Snapshot::Carried& load) { return load.item == item; }) && kept.size() < 5) {
                const int count = 5 + static_cast<int>(dice() % 40);
                trade(buy, count);
                fl::Snapshot::Carried load;
                load.item = item;
                load.count = count;
                save.hold.push_back(load);
            }
            if (extra && dice() % 2 == 0)
                save.pilot.money += 100 + static_cast<double>(dice() % 9000);
            for (const fl::Event& event : fl::EventsBetween(catalog, last, save)) {
                if (event.kind != EventKind::Sold && event.kind != EventKind::Bought)
                    continue;
                ++told.trades;
                told.elsewhere += event.place.base != to && event.place.base != at;
                told.wrong += event.place.base != to;
                told.sure += event.PlaceIsKnown();
                told.wrongAndSure += event.place.base != to && event.PlaceIsKnown();
            }
            last = save;
            at = to;
        }
        return told;
    };
    for (const bool extra : {false, true}) {
        const Told now = fly(fl::kAutoSaveTitle, extra), before = fly(0, extra);
        const auto print = [extra](const char* read, const Told& told) {
            std::printf("    %s, %s: %d trades, %d told of the wrong base (%d of them as certain), %d as certain\n", extra ? "with other income" : "trade alone", read,
                        told.trades, told.wrong, told.wrongAndSure, told.sure);
        };
        print("read without the kind", before);
        print("read as made on leaving", now);
        CHECK(now.trades > 5000);
        CHECK_EQ(now.elsewhere, 0);
        CHECK_EQ(now.wrongAndSure, 0);
        CHECK(now.wrong * 100 < now.trades);
        CHECK(now.wrong * 20 < before.wrong);
    }
}

TEST(events_credits_that_come_out_by_chance_are_not_believed)
{
    fl::Snapshot before = AtAlpha(), after = AtBeta();
    Load(&before, "commodity_gold", 10);
    after.pilot.money = 10500;  // what the gold fetches at Planet Alpha, but a mission paid as well
    after.missionsDone = {{0, 1}};
    CHECK_EQ(Between(MiniCatalog(), before, after, kTrade), std::string("Sold 10 Gold @Beta Station +1500~; OtherMoney -1000"));
}

TEST(events_everything_sold_at_one_base_is_tried)
{
    fl::Snapshot before = AtAlpha(), after = AtBeta();
    Load(&before, "commodity_gold", 10);
    Load(&before, "test_gun_01", 1);
    Load(&before, "test_engine_01", 1);
    // All three at Planet Alpha: 500, 0.3 x 2,200 and 0.3 x 500.
    after.pilot.money = 10000 + 500 + 660 + 150;
    CHECK_EQ(Between(MiniCatalog(), before, after, {EventKind::Sold, EventKind::OtherMoney}),
             std::string("Sold 1 TEST LASER @Planet Alpha +660=; Sold 10 Gold @Planet Alpha +500=; Sold 1 Test Engine @Planet Alpha +150="));
}

// Two hulls, a gun and repair kits whose prices leave something behind the point.
TEST(events_a_dealer_deals_in_whole_credits)
{
    fl::Index index = RichCatalog().index;
    const auto price = [&](const char* nickname, double own) {
        const int good = index.goods.FindGood(nickname);
        index.goods.goods[static_cast<size_t>(good)].price = own;
        index.goodPrices[static_cast<size_t>(good)] = fl::TraderPrice(own, 1.0);
    };
    price("test_fighter_hull", 10002.5);  // 10,002, and 0.8 of that is 8,001.6: the dealer gives 8,001
    price("freighter_hull", 20000.75);    // 20,000
    price("test_gun_01", 1721.0);         // used 516.3: 516 for each, by itself
    price("kit", 91.5);                  // 91
    const fl::Catalog catalog(index);
    fl::Snapshot before = AtBeta(), after = AtBeta();
    after.pilot.ship = CreateId("freighter");
    after.pilot.money = 10000 - 20000 + 8001;
    CHECK_EQ(Between(catalog, before, after, {EventKind::ShipChanged, EventKind::OtherMoney}), std::string("ShipChanged freighter for Test Fighter @Beta Station -11999~"));

    before = after = AtBeta();
    Load(&before, "test_gun_01", 5);
    after.pilot.money = 10000 + 5 * 516;
    CHECK_EQ(Between(catalog, before, after, kTrade), std::string("Sold 5 TEST LASER @Beta Station +2580="));

    before = after = AtBeta();
    Load(&after, "kit", 10);
    after.pilot.money = 10000 - 10 * 91;
    CHECK_EQ(Between(catalog, before, after, kTrade), std::string("Bought 10 kit @Beta Station -910="));
}

TEST(events_a_base_first_landed_on_along_the_way_counts)
{
    fl::Snapshot before = Pilot("Aa01", "Aa01_01_Base", {"Aa01"}, kGates), after = before;
    after.visited.systems.insert(CreateId("Bb01"));
    after.visited.bases.insert(CreateId("Bb01_01_Base"));
    Load(&before, "commodity_gold", 10);
    after.pilot.money = 11500;
    CHECK_EQ(Between(MiniCatalog(), before, after),
             std::string("Left @Planet Alpha; Travelled 2 Alpha>Beta Beta>Alpha; FoundSystem @Beta; FoundBase @Beta Station; "
                         "Sold 10 Gold @Beta Station +1500=; Landed @Planet Alpha"));
}

TEST(events_bought_or_picked_up)
{
    fl::Snapshot before = AtAlpha(), after = AtBeta();
    Load(&after, "commodity_engines", 3);  // Planet Alpha sells them at 500; they take 6 of the 35 units
    after.pilot.money = 9000;
    CHECK_EQ(Between(MiniCatalog(), before, after, kTrade), std::string("Bought 3 Engine Components @Planet Alpha -1500~; OtherMoney +500"));
    Destroy(&after, 4);
    CHECK_EQ(Between(MiniCatalog(), before, after, kTrade), std::string("PickedUp 3 Engine Components; OtherMoney -1000"));
    after.pilot.money = 8500;  // the credits say they were bought after all
    CHECK_EQ(Between(MiniCatalog(), before, after, kTrade), std::string("Bought 3 Engine Components @Planet Alpha -1500="));
    after.hold[0].count = 5;  // 10 units is more than wrecks give
    after.pilot.money = 9000;
    CHECK_EQ(Between(MiniCatalog(), before, after, kTrade), std::string("Bought 5 Engine Components @Planet Alpha -2500~; OtherMoney +1500"));

    // Nobody in between sells gold but Planet Alpha.
    fl::Snapshot space = Pilot("Bb01", "", {"Aa01", "Bb01"}, kGates), later = AtBeta();
    Load(&later, "commodity_gold", 30);
    CHECK_EQ(Between(MiniCatalog(), space, later, kTrade), std::string("PickedUp 30 Gold"));
}

TEST(events_goods_that_are_gone)
{
    fl::Snapshot before = AtAlpha(), after = AtBeta();
    Load(&before, "commodity_engines", 4);  // Beta Station does not list them, Planet Alpha does
    after.pilot.money = 10000;
    CHECK_EQ(Between(MiniCatalog(), before, after, kTrade), std::string("Lost 4 Engine Components"));  // the credits have not moved
    fl::Snapshot space = Pilot("Bb01", "", {"Aa01", "Bb01", "Cc01"}, kGates);
    Load(&space, "commodity_engines", 4);
    after.pilot.money = 10700;
    CHECK_EQ(Between(MiniCatalog(), space, after, kTrade), std::string("Lost 4 Engine Components; OtherMoney +700"));

    // What belongs to a mission is handed over, not sold.
    fl::Snapshot pod = AtAlpha(), home = AtBeta();
    Load(&pod, "commodity_gold", 1, 1.0, true);
    home.pilot.money = 10150;
    CHECK_EQ(Between(MiniCatalog(), pod, home, kTrade), std::string("Lost 1 Gold for mission; OtherMoney +150"));
    CHECK_EQ(Between(MiniCatalog(), AtAlpha(), pod, kTrade), std::string("PickedUp 1 Gold for mission"));
}

TEST(events_supplies_are_used_found_and_bought)
{
    fl::Snapshot before = AtBeta(), after = AtAlpha();
    Load(&before, "kit", 9);
    Load(&before, "missile", 20);
    Load(&after, "kit", 5);
    Load(&after, "missile", 12);
    CHECK_EQ(Between(RichCatalog(), before, after, kTrade), std::string("Used 4 kit; Used 8 missile"));

    // Unless the credits say that they were sold.
    after.pilot.money = 10080;
    CHECK_EQ(Between(RichCatalog(), before, after, kTrade), std::string("Sold 8 missile @Beta Station +80=; Used 4 kit"));
    after.pilot.money = 10000;

    // Two more than before after five ships: wrecks give that. After two ships they do not.
    fl::Snapshot fewer = AtBeta();
    Load(&fewer, "kit", 3);
    Destroy(&after, 5);
    after.hold.resize(1);
    after.pilot.money = 9950;
    CHECK_EQ(Between(RichCatalog(), fewer, after, kTrade), std::string("PickedUp 2 kit; OtherMoney -50"));
    after.killsByShip[0].count = 2;
    CHECK_EQ(Between(RichCatalog(), fewer, after, kTrade), std::string("Bought 2 kit @Beta Station -600~; OtherMoney +550"));
    after.pilot.money = 10000;
    CHECK_EQ(Between(RichCatalog(), fewer, after, kTrade), std::string("PickedUp 2 kit"));

    // Without leaving they cannot have been used.
    fl::Snapshot still = AtBeta();
    still.pilot.money = 11200;
    Load(&still, "kit", 5);
    before.hold.resize(1);
    CHECK_EQ(Between(RichCatalog(), before, still), std::string("Sold 4 kit @Beta Station +1200="));
}

TEST(events_equipment)
{
    // Bought and fitted, taken off and kept, taken off and sold, sold from the hold in poor condition.
    fl::Snapshot before = AtBeta(), after = AtBeta();
    Fit(&after, "test_gun_01", "HpWeapon01");
    after.pilot.money = 8000;
    CHECK_EQ(Between(MiniCatalog(), before, after), std::string("Fitted 1 TEST LASER traded 1 @Beta Station -2000="));

    before = after;
    after = AtBeta();
    after.pilot.money = 8000;
    Load(&after, "test_gun_01", 1);
    CHECK_EQ(Between(MiniCatalog(), before, after), std::string("Removed 1 TEST LASER"));
    after.hold.clear();
    after.pilot.money = 8600;
    CHECK_EQ(Between(MiniCatalog(), before, after), std::string("Removed 1 TEST LASER traded 1 @Beta Station +600="));

    before = AtBeta();
    Load(&before, "test_gun_01", 1, 0.5);
    after = AtBeta();
    after.pilot.money = 10300;
    CHECK_EQ(Between(MiniCatalog(), before, after), std::string("Sold 1 TEST LASER @Beta Station +300="));

    // From one place on the ship to another is no change.
    before = AtBeta();
    after = AtBeta();
    Fit(&before, "test_gun_01", "HpWeapon01");
    Fit(&after, "test_gun_01", "HpWeapon02");
    CHECK_EQ(Between(MiniCatalog(), before, after), std::string());

    // A gun nobody sells was found, fitted or not.
    before = Pilot("Cc01", "Cc01_01_Base", {"Aa01", "Bb01", "Cc01"}, kGates);
    after = before;
    Destroy(&after, 1);
    Fit(&after, "test_gun_01", "HpWeapon01");
    CHECK_EQ(Between(MiniCatalog(), before, after, kTrade), std::string("PickedUp 1 TEST LASER; Fitted 1 TEST LASER"));
}

TEST(events_another_ship)
{
    fl::Snapshot before = AtBeta(), after = AtBeta();
    Fit(&before, "test_engine_01", "HpEngine01");
    after.pilot.ship = CreateId("freighter");
    after.pilot.money = 10000 - 20000 + 0.8 * 10000 + 0.3 * 500 + 5000;  // and 5,000 from somewhere
    CHECK_EQ(Between(RichCatalog(), before, after),
             std::string("ShipChanged freighter for Test Fighter @Beta Station -12000~; Removed 1 Test Engine traded 1 @Beta Station with ship +150~; "
                         "OtherMoney +5000"));
    after.pilot.money -= 5000;
    CHECK_EQ(Between(RichCatalog(), before, after),
             std::string("ShipChanged freighter for Test Fighter @Beta Station -12000=; Removed 1 Test Engine traded 1 @Beta Station with ship +150="));

    // What is new on it came with it, or from a base that sells it; and it cannot have been bought
    // where nobody has it.
    before = AtAlpha();
    before.pilot.ship = CreateId("freighter");
    after = AtAlpha();
    Fit(&after, "test_engine_01", "HpEngine01");
    CHECK_EQ(Between(RichCatalog(), before, after, {EventKind::Fitted}),
             std::string("Fitted 1 Test Engine traded 1 @Planet Alpha with ship -500~"));
    before = AtAlpha();
    after = AtBeta();
    after.pilot.ship = CreateId("freighter");
    Fit(&after, "turret", "HpTurret01");
    Fit(&after, "test_engine_01", "HpEngine01");
    CHECK_EQ(Between(RichCatalog(), before, after, {EventKind::Fitted, EventKind::PickedUp}),
             std::string("Fitted 1 turret traded 1 @Planet Alpha with ship -100~; PickedUp 1 Test Engine; Fitted 1 Test Engine with ship"));

    // Where nobody in between sells it, the story gave it.
    fl::Snapshot given = Pilot("Cc01", "", {"Aa01", "Bb01", "Cc01"}, kGates), start = given;
    given.pilot.ship = CreateId("freighter");
    Fit(&given, "test_gun_01", "HpWeapon01");
    CHECK_EQ(Between(RichCatalog(), start, given), std::string("ShipChanged freighter for Test Fighter; Fitted 1 TEST LASER with ship"));
    given.fitted.clear();
    start.pilot.ship = 0;  // a save that names no ship says nothing about it
    CHECK_EQ(Between(RichCatalog(), start, given), std::string());
}

// A freighter for sale at Beta Station with all that is on it, and the pilot who trades their fighter in for it there.
struct TradeIn {
    explicit TradeIn(bool equipmentDealer = true);
    TradeIn(const TradeIn&) = delete;  // the catalog keeps hold of the index
    const fl::Index index;
    const fl::Catalog catalog;
    fl::Snapshot before = With(AtBeta(), 50000), after = AtBeta();
    // What there is to say of it with nothing else done, without how sure it is, and the credits it leaves.
    std::vector<std::string> lines;
    static constexpr double kLeft = 50000 - 12000 + 150 + 600 + 60 + 45 - 800 - 1200 - 200 - 150;

    // All of that said, in whatever order, and nothing else.
    void Says(const char* sign) const
    {
        const std::string text = "; " + Between(catalog, before, after) + "; ";
        size_t there = 0;
        for (const std::string& line : lines)
            there += text.find("; " + line + sign + "; ") != std::string::npos;
        const bool all = there == lines.size() && std::count(text.begin(), text.end(), ';') == static_cast<std::ptrdiff_t>(lines.size()) + 1;
        CHECK_EQ(all ? "" : std::to_string(there) + " of " + std::to_string(lines.size()) + " lines are in " + text, std::string());
    }
};
fl::Index WithAllOnIt(bool equipmentDealer)
{
    fl::Index index = RichCatalog().index;
    const auto part = [&index](const char* nickname, const char* kind, double price) {
        fl::Good made;
        made.nickname = made.equipment = nickname;
        made.category = fl::GoodCategory::Equipment;
        made.price = price;
        fl::Equipment item;
        item.nickname = nickname;
        item.kind = kind;
        index.goods.equipmentIndex[nickname] = static_cast<int>(index.goods.equipment.size());
        index.goods.equipment.push_back(item);
        index.goods.goodIndex[nickname] = static_cast<int>(index.goods.goods.size());
        index.goods.goods.push_back(made);
        index.goodNames.push_back(nickname);
        index.goodPrices.push_back(price);
        index.goodVolumes.push_back(0.0);
    };
    part("old_power", "Power", 2001);  // used 600.3: 600
    part("new_engine", "Engine", 800);
    part("new_power", "Power", 1200);
    part("scanner", "Scanner", 200);
    part("tractor", "Tractor", 150);
    part("shield", "ShieldGenerator", 1000);
    fl::Good& package = index.goods.goods[static_cast<size_t>(index.goods.FindGood("freighter_package"))];
    for (const char* own : {"new_engine", "new_power", "scanner", "tractor", "shield"}) {
        fl::Good::Addon addon;
        addon.good = own;
        package.addons.push_back(addon);
    }
    std::vector<fl::MarketGood>& sold = index.markets.bases[static_cast<size_t>(index.universe.FindBase("Bb01_01_Base"))].goods;
    if (!equipmentDealer)
        sold.erase(std::remove_if(sold.begin(), sold.end(), [&](const fl::MarketGood& line) {
            return index.goods.goods[static_cast<size_t>(line.good)].category == fl::GoodCategory::Equipment;
        }), sold.end());
    return index;
}
const std::string kWithShip = " traded 1 @Beta Station with ship ";
TradeIn::TradeIn(bool equipmentDealer) : index(WithAllOnIt(equipmentDealer)), catalog(index)
{
    after.pilot.ship = CreateId("freighter");
    after.pilot.money = kLeft;
    for (const char* own : {"test_engine_01", "old_power", "scanner", "tractor"})
        Fit(&before, own, "");
    for (const char* own : {"new_engine", "new_power", "scanner", "tractor"})
        Fit(&after, own, "");
    lines = {"ShipChanged freighter for Test Fighter @Beta Station -12000",
             "Removed 1 Test Engine" + kWithShip + "+150",
             "Removed 1 old_power" + kWithShip + "+600",
             "Removed 1 scanner" + kWithShip + "+60",
             "Removed 1 tractor" + kWithShip + "+45",
             "Fitted 1 new_engine" + kWithShip + "-800",
             "Fitted 1 new_power" + kWithShip + "-1200",
             "Fitted 1 scanner" + kWithShip + "-200",
             "Fitted 1 tractor" + kWithShip + "-150"};
}

// By the game's own reckoning (docs/references.md, Prices): 0.8 of the price for the old hull alone, 0.3 for each thing built into it, also
// for a scanner and a tractor beam the new ship has the same of: that one has its own, at the full price.
TEST(events_what_is_built_into_a_ship_traded_in_goes_as_used_equipment)
{
    TradeIn trade;
    trade.Says("=");
    // The old scanner taken along in the hold: nothing was paid for it, and the new ship's own cost what it costs.
    Load(&trade.after, "scanner", 1);
    trade.after.pilot.money -= 60;
    trade.lines.erase(trade.lines.begin() + 3);
    trade.Says("=");
    // Where the credits do not come out the same amounts are the listed ones: about right.
    trade.after.pilot.money += 777;
    const std::string text = Between(trade.catalog, trade.before, trade.after, {EventKind::Removed, EventKind::OtherMoney});
    CHECK(text.find("Test Engine" + kWithShip + "+150~") != std::string::npos && text.find("old_power" + kWithShip + "+600~") != std::string::npos);
    CHECK(text.find("OtherMoney +777") != std::string::npos && text.find('=') == std::string::npos);
}

// 60 credits went for something no save tells of, a repair say. The old scanner fetched as much, but it stayed with the dealer, who pays
// for it: it is not told as lost to make the credits come out.
TEST(events_nothing_built_into_a_ship_traded_in_is_lost)
{
    TradeIn trade;
    trade.after.pilot.money -= 60;
    const std::string text = Between(trade.catalog, trade.before, trade.after);
    std::printf("    %s\n", text.c_str());
    CHECK(text.find("Lost") == std::string::npos && text.find('=') == std::string::npos);
    CHECK(text.find("Removed 1 scanner" + kWithShip + "+60~") != std::string::npos && text.find("OtherMoney -60") != std::string::npos);

    // Where the story gave the ship nobody bought the old one, and what was on it is gone.
    fl::Snapshot given = Pilot("Cc01", "", {"Aa01", "Bb01", "Cc01"}, kGates), start = given;
    given.pilot.ship = CreateId("freighter");
    Fit(&start, "scanner", "");
    CHECK_EQ(Between(trade.catalog, start, given, {EventKind::Removed}), std::string("Removed 1 scanner with ship"));
}

// A shield generator is not built in, it can go across to the new ship. That one has its own all the same: here the same as the old one had.
TEST(events_a_ship_traded_in_for_one_with_the_same_shield_generator)
{
    const std::string own = "Fitted 1 shield" + kWithShip + "-1000", old = "Removed 1 shield" + kWithShip + "+300";
    const auto fitBoth = [](TradeIn* trade, const char* where) {
        Fit(&trade->before, "shield", where);
        Fit(&trade->after, "shield", where);
    };
    {  // one of the two in the hold now: the new ship's own was paid in full
        TradeIn trade;
        fitBoth(&trade, "HpShield01");
        Load(&trade.after, "shield", 1);
        trade.after.pilot.money -= 1000;
        trade.lines.push_back(own);
        trade.Says("=");
    }
    {  // the old one left with the dealer
        TradeIn trade;
        fitBoth(&trade, "HpShield01");
        trade.after.pilot.money += 300 - 1000;
        trade.lines.insert(trade.lines.end(), {own, old});
        trade.Says("=");
        // Of two the new ship came with one.
        fitBoth(&trade, "HpShield02");
        trade.Says("=");
    }
    {  // the old one taken across, the new one never paid: by the saves it looks the same, and only the credits tell. Nothing to say.
        TradeIn trade;
        fitBoth(&trade, "HpShield01");
        trade.Says("=");
        // Where they come out neither way nobody knows which it was: nothing is said of it then either.
        trade.after.pilot.money -= 777;
        const std::string text = Between(trade.catalog, trade.before, trade.after);
        CHECK(text.find("shield") == std::string::npos && text.find('=') == std::string::npos && text.find("OtherMoney -777") != std::string::npos);
    }
}

// Whoever sells the ship takes the old one with all that is left on it, also where nobody deals in equipment.
TEST(events_a_ship_traded_in_where_nobody_deals_in_equipment)
{
    TradeIn trade(false);
    CHECK(!trade.catalog.HasEquipmentDealer(trade.index.universe.FindBase("Bb01_01_Base")));
    Fit(&trade.before, "shield", "HpShield01");
    trade.after.pilot.money += 300;
    trade.lines.push_back("Removed 1 shield" + kWithShip + "+300");
    trade.Says("=");
}

// --- missions, standings, damage ------------------------------------------------------------------

TEST(events_missions_of_the_job_board)
{
    fl::Snapshot before = AtBeta(), after = AtBeta();
    after.job.type = "DestroyMission";
    after.job.offeredBy = fl::FactionId("li_p_grp");
    after.job.against = fl::FactionId("fc_b_grp");
    after.job.offeredAt = CreateId("Bb01_01_Base");
    after.job.reward = 3100;
    CHECK_EQ(Between(MiniCatalog(), before, after), std::string("MissionTaken Alpha Police against Bandits @Beta Station pays 3100"));

    before = after;
    after = AtBeta();
    after.missionsDone = {{2, 1}};
    after.pilot.money = 13100;
    const std::vector<EventKind> missions = {EventKind::MissionDone, EventKind::MissionFailed, EventKind::MissionGivenUp, EventKind::OtherMoney};
    CHECK_EQ(Between(MiniCatalog(), before, after, missions), std::string("MissionDone 1 Alpha Police against Bandits +3100!"));
    after.missionsDone[0].count = 3;  // of the others nothing is known
    after.pilot.money = 17200;
    CHECK_EQ(Between(MiniCatalog(), before, after, missions),
             std::string("MissionDone 1 Alpha Police against Bandits +3100!; MissionDone 2; OtherMoney +4100"));

    after = AtBeta();
    after.missionsFailed = {{2, 1}};
    CHECK_EQ(Between(MiniCatalog(), before, after, missions), std::string("MissionFailed 1 Alpha Police against Bandits"));
    after = AtBeta();
    after.missionsGivenUp = {{2, 1}};
    CHECK_EQ(Between(MiniCatalog(), before, after, missions), std::string("MissionGivenUp 1 Alpha Police against Bandits"));
}

TEST(events_standings)
{
    fl::Snapshot before = AtBeta(), after = AtBeta();
    before.pilot.standing = {{"li_n_grp", 0.595}, {"li_p_grp", -0.65}, {"fc_b_grp", 0.7}, {"fc_a_grp", 0.1}, {"gd_z_grp", -0.599}, {"unknown_grp", 0.2}};
    after.pilot.standing = {{"li_n_grp", 0.6}, {"li_p_grp", -0.3}, {"fc_b_grp", 0.4}, {"fc_a_grp", 0.104}, {"gd_z_grp", -0.6}, {"unknown_grp", 0.3}};
    CHECK_EQ(Between(MiniCatalog(), before, after),
             std::string("StandingChanged Alpha Police -0.65..-0.3 not hostile; StandingChanged Bandits 0.7..0.4 not friendly; "
                         "StandingChanged Alpha Navy 0.595..0.6 friendly; StandingChanged Drifters -0.599..-0.6 hostile; "
                         "StandingChanged unknown_grp 0.2..0.3"));
}

TEST(events_damage_to_the_hull_where_a_save_says)
{
    fl::Snapshot before = AtBeta(), after = Pilot("Bb01", "", {"Aa01", "Bb01", "Cc01"}, kGates);
    after.hull = 0.4;
    CHECK_EQ(Between(MiniCatalog(), before, after), std::string("Left @Beta Station; Damaged 1..0.4"));
    CHECK_EQ(Between(MiniCatalog(), after, AtBeta()), std::string("Landed @Beta Station; Repaired 0.4..1"));
    fl::Snapshot worse = after;
    worse.hull = 0.2;
    CHECK_EQ(Between(MiniCatalog(), after, worse), std::string("Damaged 0.4..0.2"));
    CHECK_EQ(Between(MiniCatalog(), worse, after), std::string("Repaired 0.2..0.4"));
}

// --- the way flown ------------------------------------------------------------------------------

TEST(way_flown_is_the_shortest_there_is)
{
    const fl::Snapshot alpha = AtAlpha(), gamma = Pilot("Cc01", "Cc01_01_Base", {"Aa01", "Bb01", "Cc01"}, kGates);
    CHECK_EQ(Way(alpha, gamma), std::string("Alpha>Beta Beta>Gamma"));
    CHECK_EQ(Way(alpha, alpha), std::string());
    CHECK_EQ(Way(alpha, Pilot("Zz99", "", {})), std::string(" unsupported"));
}

TEST(way_flown_by_a_hole_only_if_it_was_used)
{
    fl::Snapshot alpha = AtAlpha(), gamma = Pilot("Cc01", "Cc01_01_Base", {"Aa01", "Bb01", "Cc01"}, kGates);
    alpha.map = gamma.map = {};
    CHECK_EQ(Way(alpha, gamma), std::string("Alpha>Beta Beta>Gamma"));
    gamma.visited.holes = {CreateId("Aa01_to_Cc01_hole"), CreateId("Cc01_to_Aa01_hole")};
    CHECK_EQ(Way(alpha, gamma), std::string("Alpha>Gamma(hole)"));
    alpha.visited.holes = gamma.visited.holes;
    CHECK_EQ(Way(alpha, gamma), std::string("Alpha>Gamma(hole)"));
    // Closed to the pilot all along; and opened in between.
    alpha.pilot.lockedGates = gamma.pilot.lockedGates = {CreateId("Aa01_to_Cc01_hole")};
    CHECK_EQ(Way(alpha, gamma), std::string("Alpha>Beta Beta>Gamma"));
    gamma.pilot.lockedGates.clear();
    CHECK_EQ(Way(alpha, gamma), std::string("Alpha>Gamma(hole)"));
}

TEST(way_flown_takes_in_what_is_new)
{
    // Back where the pilot was, but Gamma was entered and a hole flown through.
    fl::Snapshot before = Pilot("Bb01", "Bb01_01_Base", {"Aa01", "Bb01"}, kGates);
    fl::Snapshot after = Pilot("Bb01", "Bb01_01_Base", {"Aa01", "Bb01", "Cc01"}, kGates);
    CHECK_EQ(Way(before, after), std::string("Beta>Gamma Gamma>Beta"));
    after.visited.holes = {CreateId("Aa01_to_Cc01_hole"), CreateId("Cc01_to_Aa01_hole")};
    const std::string round = Way(before, after);
    CHECK(round == "Beta>Gamma Gamma>Alpha(hole) Alpha>Beta" || round == "Beta>Alpha Alpha>Gamma(hole) Gamma>Beta");
    CHECK_EQ(Between(MiniCatalog(), before, after, {EventKind::UsedHole}).substr(0, 9), std::string("UsedHole "));
}

TEST(way_flown_past_what_the_save_bears_out)
{
    // Delta was reached, but the hole that leads there is not among those used.
    const fl::Snapshot gamma = Pilot("Cc01", "", {"Aa01", "Bb01", "Cc01"}, kGates);
    const fl::Snapshot delta = Pilot("Dd01", "", {"Aa01", "Bb01", "Cc01", "Dd01"}, kGates);
    CHECK_EQ(Way(gamma, delta), std::string("Gamma>Delta(hole) unsupported"));
}

// --- stretches and flights ------------------------------------------------------------------------

namespace {

std::string Say(const fl::Flight& flight)
{
    const auto name = [](const fl::Place& place) { return place.base >= 0 ? place.baseName : "(" + place.systemName + ")"; };
    std::string text = name(flight.from) + (flight.state == fl::Flight::State::Landed ? " > " + name(flight.to)
                                            : flight.state == fl::Flight::State::InSpace ? " > space " + name(flight.to)
                                                                                         : " stays");
    text += ", " + Number(flight.seconds) + " s, " + Number(flight.credits) + " cr, " + std::to_string(flight.jumps) + " jumps, " +
            std::to_string(flight.destroyed) + " destroyed, " + std::to_string(flight.missions) + " missions";
    for (const fl::Flight::Load& load : flight.cargo)
        text += ", " + std::to_string(load.count) + " " + load.good.name;
    for (const fl::Place& stop : flight.stops)
        text += ", by " + name(stop);
    return text;
}

std::vector<fl::Flight> Fly(const fl::Catalog& catalog, const std::vector<fl::Snapshot>& saves, const std::vector<int>& line)
{
    return fl::FlightsOf(catalog, saves, fl::StretchesOf(catalog, saves, line));
}

}  // namespace

TEST(flights_of_the_made_up_career)
{
    const std::vector<fl::Snapshot> saves = fl::ReadSnapshots(FixtureSaves() / "past", nullptr);
    const fl::Lineage lineage = fl::TraceLineage(saves);
    const std::vector<fl::Stretch> stretches = fl::StretchesOf(MiniCatalog(), saves, lineage.careers[0].line);
    CHECK_EQ(stretches.size(), size_t(7));
    CHECK_EQ(Say(stretches[0].events), std::string("Began @Planet Alpha +5000!"));
    CHECK_EQ(stretches[0].before, -1);

    const std::vector<fl::Flight> flights = fl::FlightsOf(MiniCatalog(), saves, stretches);
    CHECK_EQ(flights.size(), size_t(4));
    if (flights.size() != 4)
        return;
    CHECK_EQ(Say(flights[0]), std::string("Planet Alpha > Beta Station, 900 s, 500 cr, 1 jumps, 2 destroyed, 1 missions, 30 Gold"));
    CHECK_EQ(Say(flights[1]), std::string("Beta Station > Planet Alpha, 400 s, 0 cr, 1 jumps, 1 destroyed, 0 missions, 30 Gold"));
    CHECK_EQ(Say(flights[2]), std::string("Planet Alpha > Beta Station, 1100 s, 2400 cr, 1 jumps, 0 destroyed, 0 missions, 10 Water"));
    CHECK_EQ(Say(flights[3]), std::string("Beta Station stays, 30 s, 0 cr, 0 jumps, 0 destroyed, 0 missions, 10 Water"));
    CHECK_EQ(saves[static_cast<size_t>(flights[0].last)].file, std::string("a4-beta.fl"));
    CHECK_EQ(flights[1].first, flights[0].last);

    // Bought before leaving, saved on the way, and landed: one flight.
    CHECK_EQ(Say(flights[0].events),
             std::string("Began @Planet Alpha +5000!; Bought 30 Gold @Planet Alpha -1500=; MissionTaken story; Left @Planet Alpha; "
                         "Travelled 1 Alpha>Beta*; FoundSystem @Beta; FoundBase @Beta Station; Destroyed 2 Test Fighter; Damaged 1 1..0.9; "
                         "PickedUp 1 TEST LASER; MissionDone 1 story; StoryReached 2->2 #32005; StoryReached 2->5; StoryNote #30010; StoryNote #30020; "
                         "Landed @Beta Station; Repaired 1 0.9..1; LevelChanged 1->2; OtherMoney +2000"));
}

TEST(flights_put_the_same_thing_done_twice_together)
{
    std::vector<fl::Snapshot> saves = {AtAlpha(), AtAlpha(), AtAlpha(), Pilot("Bb01", "", {"Aa01", "Bb01", "Cc01"}, kGates),
                                       Pilot("Cc01", "", {"Aa01", "Bb01", "Cc01"}, kGates)};
    Load(&saves[1], "commodity_gold", 5);
    saves[1].pilot.money = 9750;
    Load(&saves[2], "commodity_gold", 12);
    saves[2].pilot.money = 9390;  // 350 by the list
    saves[3].hold = saves[4].hold = saves[2].hold;
    saves[3].pilot.money = saves[4].pilot.money = 9390;
    const double standings[] = {0.0, 0.0, 0.01, 0.02, 0.62};
    for (size_t i = 0; i < saves.size(); ++i)
        saves[i].pilot.standing = {{"li_n_grp", standings[i]}, {"fc_b_grp", i == 3 ? 0.3 : 0.1}};
    const std::vector<fl::Flight> flights = Fly(MiniCatalog(), saves, {0, 1, 2, 3, 4});
    CHECK_EQ(flights.size(), size_t(1));
    if (flights.size() != 1)
        return;
    CHECK_EQ(Say(flights[0]), std::string("Planet Alpha > space (Gamma), 0 s, -610 cr, 2 jumps, 0 destroyed, 0 missions, 12 Gold"));
    // Bought twice, and told as two: with the ten credits over, nothing says that the first seven were bought here.
    const std::string rest = "Left @Planet Alpha; Travelled 2 Alpha>Beta Beta>Gamma; StandingChanged Alpha Navy 0..0.62 friendly; OtherMoney -10";
    CHECK_EQ(Say(flights[0].events), "Began @Planet Alpha +10000!; Bought 7 Gold @Planet Alpha -350~; Bought 5 Gold @Planet Alpha -250=; " + rest);

    // The ten were lost later: both come out to the last credit, and are one.
    saves[1].pilot.money = 9750;
    saves[2].pilot.money = 9400;
    CHECK_EQ(Say(Fly(MiniCatalog(), saves, {0, 1, 2, 3, 4})[0].events), "Began @Planet Alpha +10000!; Bought 12 Gold @Planet Alpha -600=; " + rest);
    // And ten credits over in both.
    saves[1].pilot.money = 9740;
    saves[2].pilot.money = 9380;
    saves[3].pilot.money = saves[4].pilot.money = 9380;
    CHECK_EQ(Say(Fly(MiniCatalog(), saves, {0, 1, 2, 3, 4})[0].events),
             "Began @Planet Alpha +10000!; Bought 12 Gold @Planet Alpha -600~; " + rest.substr(0, rest.size() - 2) + "20");
}

TEST(flights_from_a_first_save_made_in_space_and_with_a_stop)
{
    std::vector<fl::Snapshot> saves = {Pilot("Aa01", "", {"Aa01"}, kGates), Pilot("Cc01", "Cc01_01_Base", {"Aa01", "Bb01", "Cc01"}, kGates)};
    const std::vector<fl::Flight> flights = Fly(MiniCatalog(), saves, {0, 1});
    CHECK_EQ(flights.size(), size_t(1));
    if (flights.size() == 1)
        CHECK_EQ(Say(flights[0]), std::string("(Alpha) > Gamma Outpost, 0 s, 0 cr, 2 jumps, 0 destroyed, 0 missions, by Beta Station"));
    CHECK(Fly(MiniCatalog(), saves, {}).empty());
}

TEST(flights_add_up_to_the_last_credit)
{
    const std::vector<fl::Snapshot> saves = fl::ReadSnapshots(FixtureSaves() / "past", nullptr);
    const fl::Lineage lineage = fl::TraceLineage(saves);
    for (const fl::Lineage::Career& career : lineage.careers) {
        double change = 0.0, events = 0.0;
        for (const fl::Flight& flight : Fly(MiniCatalog(), saves, career.line)) {
            change += flight.credits;
            events += Sum(flight.events);
        }
        const double first = saves[static_cast<size_t>(career.line.front())].pilot.money, last = saves[static_cast<size_t>(career.line.back())].pilot.money;
        CHECK_EQ(change, last - first);
        CHECK_EQ(events, last);
    }
}
