#include "testing.h"

#include <cmath>
#include <cstdio>

#include "fixture_install.h"
#include "fixture_saves.h"
#include "fldata/eventwords.h"
#include "fldata/flhash.h"
#include "fldata/ledger.h"
#include "fldata/lineage.h"

namespace {

using fl::Ledger;

const fl::Catalog& MiniCatalog()
{
    static fl::Index index;
    static const fl::Catalog* catalog = nullptr;
    if (catalog == nullptr) {
        std::string error;
        CHECK(fl::BuildIndex(MiniExe(), &index, &error));
        catalog = new fl::Catalog(index);
    }
    return *catalog;
}

std::string Number(double value)
{
    char text[40];
    std::snprintf(text, sizeof(text), "%.0f", value);
    return text;
}

// "30 Gold Planet Alpha > Beta Station: 4500 - 1500 = 3000, 1 trip(s), 2300 s, 4696 an hour"
std::string Say(const Ledger::Run& run)
{
    const std::string from = run.origin == Ledger::Run::Origin::Bought     ? run.from.baseName
                             : run.origin == Ledger::Run::Origin::PickedUp ? std::string("picked up")
                                                                           : std::string("unknown");
    return std::to_string(run.units) + " " + run.good.name + " " + from + " > " + run.to.baseName + ": " + Number(run.earned) + " - " +
           Number(run.spent) + " = " + Number(run.Profit()) + ", " + std::to_string(run.trips) + " trip(s), " + Number(run.seconds) + " s, " +
           Number(run.PerHour()) + " an hour" + (run.addsUp ? ", adds up" : "");
}

std::string Say(const std::vector<Ledger::Run>& runs)
{
    std::string text;
    for (const Ledger::Run& run : runs)
        text += (text.empty() ? "" : "; ") + Say(run);
    return text;
}

std::string Say(const Ledger::GoodRecord& good)
{
    return good.good.name + ": bought " + std::to_string(good.bought) + ", picked up " + std::to_string(good.pickedUp) + ", sold " +
           std::to_string(good.sold) + ", lost " + std::to_string(good.lost) + ", held " + std::to_string(good.held) + ", profit " +
           Number(good.Profit());
}

double Total(const Ledger& ledger)
{
    return ledger.first + ledger.goodsSpent + ledger.goodsEarned + ledger.ships + ledger.equipment + ledger.supplies + ledger.missions +
           ledger.otherIncome + ledger.otherCosts;
}

Ledger Of(const std::vector<fl::Snapshot>& saves, const std::vector<int>& line)
{
    const Ledger ledger = fl::MakeLedger(MiniCatalog(), saves, fl::StretchesOf(MiniCatalog(), saves, line));
    CHECK_NEAR(Total(ledger), ledger.last, 0.001);
    return ledger;
}

// A pilot docked at a base after so many seconds, with this much of what in the hold.
struct Load {
    const char* item;
    int count;
};
fl::Snapshot At(const char* base, double played, double money, std::vector<Load> loads)
{
    fl::Snapshot save;
    save.pilot.system = std::string(base).substr(0, 4);
    save.pilot.base = base;
    save.pilot.secondsPlayed = played;
    save.pilot.money = money;
    save.room = 1;
    for (const char* system : {"Aa01", "Bb01", "Cc01"}) {
        save.visited.systems.insert(fl::CreateId(system));
        save.visited.bases.insert(fl::CreateId(std::string(system) + "_01_Base"));
    }
    for (const Load& load : loads) {
        fl::Snapshot::Carried carried;
        carried.item = fl::CreateId(load.item);
        carried.count = load.count;
        save.hold.push_back(carried);
    }
    return save;
}

}  // namespace

TEST(ledger_of_nothing)
{
    const Ledger ledger = Of({}, {});
    CHECK(ledger.runs.empty());
    CHECK_EQ(ledger.PerHour(), 0.0);
}

TEST(ledger_of_the_made_up_career)
{
    const std::vector<fl::Snapshot> saves = fl::ReadSnapshots(FixtureSaves() / "past", nullptr);
    const fl::Lineage lineage = fl::TraceLineage(saves);
    const Ledger ledger = Of(saves, lineage.careers[0].line);
    CHECK_EQ(Say(ledger.runs), std::string("30 Gold Planet Alpha > Beta Station: 4500 - 1500 = 3000, 1 trip(s), 2300 s, 4696 an hour"));
    CHECK_EQ(ledger.goods.size(), size_t(2));
    if (ledger.goods.size() == 2) {
        CHECK_EQ(Say(ledger.goods[0]), std::string("Gold: bought 30, picked up 0, sold 30, lost 0, held 0, profit 3000"));
        CHECK_EQ(Say(ledger.goods[1]), std::string("Water: bought 10, picked up 0, sold 0, lost 0, held 10, profit 0"));
    }
    CHECK_EQ(ledger.first, 5000.0);
    CHECK_EQ(ledger.last, 7900.0);
    CHECK_EQ(ledger.goodsSpent, -1600.0);
    CHECK_EQ(ledger.goodsEarned, 4500.0);
    CHECK_EQ(ledger.equipment, 495.0);
    CHECK_EQ(ledger.missions, 0.0);
    CHECK_EQ(ledger.otherIncome, 2000.0);
    CHECK_EQ(ledger.otherCosts, -2495.0);
    CHECK_EQ(ledger.seconds, 2430.0);
}

TEST(ledger_of_the_flight_gone_back_on)
{
    // The other branch: there the credits come out, and a mission's pay is known.
    const std::vector<fl::Snapshot> saves = fl::ReadSnapshots(FixtureSaves() / "past", nullptr);
    std::vector<int> line;
    for (size_t i = 0; i < saves.size(); ++i)
        if (saves[i].file[0] == 'a')
            line.push_back(static_cast<int>(i));
    CHECK_EQ(line.size(), size_t(5));
    const Ledger ledger = Of(saves, line);
    CHECK_EQ(Say(ledger.runs), std::string("30 Gold Planet Alpha > Beta Station: 4500 - 1500 = 3000, 1 trip(s), 800 s, 13500 an hour, adds up"));
    CHECK_EQ(ledger.missions, 1000.0);
}

TEST(ledger_what_was_loaded_first_is_sold_first)
{
    // 10 gold bought at Planet Alpha (500), 6 picked up on the way, all but 4 sold at Beta Station.
    std::vector<fl::Snapshot> saves = {At("Aa01_01_Base", 0, 10000, {}), At("Aa01_01_Base", 60, 9500, {{"commodity_gold", 10}}),
                                       At("Bb01_01_Base", 660, 9500, {{"commodity_gold", 16}}), At("Bb01_01_Base", 700, 11300, {{"commodity_gold", 4}}),
                                       At("Cc01_01_Base", 1300, 12100, {})};
    for (size_t i = 0; i < saves.size(); ++i) {
        saves[i].pilot.ship = fl::CreateId("test_fighter");
        saves[i].killsByShip = {{fl::CreateId("test_fighter"), i >= 2 ? 3 : 0}};
    }
    const Ledger ledger = Of(saves, {0, 1, 2, 3, 4});
    CHECK_EQ(Say(ledger.runs), std::string("10 Gold Planet Alpha > Beta Station: 1500 - 500 = 1000, 1 trip(s), 640 s, 5625 an hour, adds up; "
                                           "4 Gold picked up > Gamma Outpost: 800 - 0 = 800, 1 trip(s), 1240 s, 2323 an hour, adds up; "
                                           "2 Gold picked up > Beta Station: 300 - 0 = 300, 1 trip(s), 640 s, 1688 an hour, adds up"));
    CHECK_EQ(ledger.goods.size(), size_t(1));
    if (!ledger.goods.empty())
        CHECK_EQ(Say(ledger.goods[0]), std::string("Gold: bought 10, picked up 6, sold 16, lost 0, held 0, profit 2100"));
}

// As the ship's memory has it: the game saves by itself each time the pilot leaves a base. What was bought at Planet Alpha
// is sold at Beta Station, whatever else was paid for there, and not back at Planet Alpha before leaving.
TEST(ledger_of_saves_made_on_leaving_each_base)
{
    std::vector<fl::Snapshot> saves = {At("Aa01_01_Base", 100, 10000, {}), At("Aa01_01_Base", 200, 9500, {{"commodity_gold", 10}}),
                                       At("Bb01_01_Base", 800, 10777, {{"commodity_water", 20}})};
    for (size_t i = 1; i < saves.size(); ++i) {
        saves[i].room = 0;
        saves[i].pilot.description = fl::kAutoSaveTitle;
    }
    const Ledger ledger = Of(saves, {0, 1, 2});
    CHECK_EQ(Say(ledger.runs), std::string("10 Gold Planet Alpha > Beta Station: 1500 - 500 = 1000, 1 trip(s), 600 s, 6000 an hour"));
    CHECK_EQ(ledger.goodsSpent, -700.0);
    CHECK_EQ(ledger.otherCosts, -23.0);
}

// A sum with an amount in it that was only worked out from the listed prices is "about" that much, and so is what such an amount leaves
// over. The page has nothing else to tell it by: a mod that changes a price changes these sums too, for flights long over.
TEST(ledger_a_sum_with_a_guess_in_it_is_about)
{
    const auto say = [](const Ledger& ledger) {
        std::string text;
        for (const fl::Purpose& purpose : fl::PurposesOf(ledger))
            text += (text.empty() ? "" : "; ") + std::string(purpose.name) + (purpose.about ? " about " : " ") + fl::ChangeText(purpose.credits);
        return text;
    };
    // 10 gold for 500 at Planet Alpha, sold for 1,500 at Beta Station: the credits come out.
    std::vector<fl::Snapshot> saves = {At("Aa01_01_Base", 0, 1000, {}), At("Aa01_01_Base", 10, 500, {{"commodity_gold", 10}}), At("Bb01_01_Base", 610, 2000, {})};
    CHECK_EQ(say(Of(saves, {0, 1, 2})), std::string("Goods sold +1,500; Goods bought -500"));
    // Credits that came in beside no trade are the plain difference between two saves.
    saves.push_back(At("Bb01_01_Base", 700, 2300, {}));
    CHECK_EQ(say(Of(saves, {0, 1, 2, 3})), std::string("Goods sold +1,500; Other income +300; Goods bought -500"));
    // Sold with 23 credits short: about 1,500 for the gold, and about 23 for something else. What was paid for it stays as it is.
    saves[2].pilot.money = 1977;
    saves[3].pilot.money = 2277;
    CHECK_EQ(say(Of(saves, {0, 1, 2, 3})), std::string("Goods sold about +1,500; Other income +300; Goods bought -500; Other costs about -23"));
    // What was paid for goods, where it did not come out, and a ship, which is never more than worked out.
    saves = {At("Aa01_01_Base", 0, 1000, {}), At("Aa01_01_Base", 10, 493, {{"commodity_gold", 10}})};
    CHECK_EQ(say(Of(saves, {0, 1})), std::string("Goods bought about -500; Other costs about -7"));
    saves = {At("Aa01_01_Base", 0, 30000, {}), At("Aa01_01_Base", 10, 20000, {})};
    saves[0].pilot.ship = fl::CreateId("some_other_ship");
    saves[1].pilot.ship = fl::CreateId("test_fighter");
    CHECK_EQ(say(Of(saves, {0, 1})), std::string("Ships about -10,000"));
    // Equipment and supplies in the same way.
    saves = {At("Bb01_01_Base", 0, 9000, {}), At("Bb01_01_Base", 10, 7000, {{"test_gun_01", 1}}), At("Bb01_01_Base", 20, 4990, {{"test_gun_01", 2}})};
    CHECK_EQ(say(Of(saves, {0, 1})), std::string("Equipment -2,000"));
    CHECK_EQ(say(Of(saves, {0, 1, 2})), std::string("Equipment about -4,000; Other costs about -10"));
    fl::Index index = MiniCatalog().index;  // and a missile for 10, sold where the laser is
    fl::Good missile;
    missile.nickname = missile.equipment = "missile";
    missile.category = fl::GoodCategory::Equipment;
    missile.price = 10.0;
    fl::Equipment item;
    item.nickname = "missile";
    item.kind = "Munition";
    fl::MarketGood line;
    line.good = static_cast<int>(index.goods.goods.size());
    line.sells = true;
    index.goods.equipmentIndex["missile"] = static_cast<int>(index.goods.equipment.size());
    index.goods.equipment.push_back(item);
    index.goods.goodIndex["missile"] = line.good;
    index.goods.goods.push_back(missile);
    index.goodNames.push_back("Missile");
    index.goodPrices.push_back(10.0);
    index.goodVolumes.push_back(0.0);
    index.markets.bases[static_cast<size_t>(index.universe.FindBase("Bb01_01_Base"))].goods.push_back(line);
    const fl::Catalog catalog(index);
    saves = {At("Bb01_01_Base", 0, 9000, {}), At("Bb01_01_Base", 10, 8800, {{"missile", 20}}), At("Bb01_01_Base", 20, 8690, {{"missile", 30}})};
    CHECK_EQ(say(fl::MakeLedger(catalog, saves, fl::StretchesOf(catalog, saves, {0, 1}))), std::string("Ammunition and kits -200"));
    CHECK_EQ(say(fl::MakeLedger(catalog, saves, fl::StretchesOf(catalog, saves, {0, 1, 2}))), std::string("Ammunition and kits about -300; Other costs about -10"));
}

TEST(ledger_the_same_run_again)
{
    const std::vector<fl::Snapshot> saves = {At("Aa01_01_Base", 0, 1000, {{"commodity_gold", 10}}), At("Bb01_01_Base", 600, 2500, {}),
                                             At("Aa01_01_Base", 1200, 1500, {{"commodity_gold", 20}}), At("Bb01_01_Base", 1800, 4500, {}),
                                             At("Aa01_01_Base", 2400, 4500, {}), At("Bb01_01_Base", 3000, 5500, {})};
    // The first ten were aboard from the start; then twenty; then ten that no save shows aboard.
    const Ledger ledger = Of(saves, {0, 1, 2, 3, 4, 5});
    CHECK_EQ(Say(ledger.runs), std::string("20 Gold Planet Alpha > Beta Station: 3000 - 1000 = 2000, 1 trip(s), 600 s, 12000 an hour, adds up; "
                                           "10 Gold unknown > Beta Station: 1500 - 0 = 1500, 1 trip(s), 600 s, 9000 an hour, adds up"));
    CHECK_EQ(ledger.otherIncome, 1000.0);

    const std::vector<fl::Snapshot> twice = {At("Aa01_01_Base", 0, 1000, {}), At("Aa01_01_Base", 10, 500, {{"commodity_gold", 10}}),
                                             At("Bb01_01_Base", 610, 2000, {}), At("Aa01_01_Base", 1210, 1500, {{"commodity_gold", 10}}),
                                             At("Bb01_01_Base", 1810, 3000, {})};
    CHECK_EQ(Say(Of(twice, {0, 1, 2, 3, 4}).runs),
             std::string("20 Gold Planet Alpha > Beta Station: 3000 - 1000 = 2000, 2 trip(s), 1200 s, 6000 an hour, adds up"));
}

TEST(ledger_what_is_lost_is_a_loss)
{
    const std::vector<fl::Snapshot> saves = {At("Aa01_01_Base", 0, 1000, {}), At("Aa01_01_Base", 10, 500, {{"commodity_gold", 10}}),
                                             At("Bb01_01_Base", 610, 500, {{"commodity_gold", 4}})};
    const Ledger ledger = Of(saves, {0, 1, 2});
    CHECK(ledger.runs.empty());
    CHECK_EQ(ledger.goods.size(), size_t(1));
    if (!ledger.goods.empty()) {
        CHECK_EQ(Say(ledger.goods[0]), std::string("Gold: bought 10, picked up 0, sold 0, lost 6, held 4, profit -300"));
        CHECK_EQ(ledger.goods[0].heldCost, 200.0);
        CHECK_EQ(ledger.goods[0].heldFree, 0);
    }
}

// What lies in the hold is not all paid for: some of it was aboard before anything is known.
TEST(ledger_tells_how_much_of_the_hold_it_has_no_price_for)
{
    const std::vector<fl::Snapshot> saves = {At("Aa01_01_Base", 0, 1000, {{"commodity_gold", 3}}), At("Aa01_01_Base", 10, 500, {{"commodity_gold", 13}})};
    const Ledger ledger = Of(saves, {0, 1});
    CHECK_EQ(ledger.goods.size(), size_t(1));
    if (ledger.goods.empty())
        return;
    CHECK_EQ(ledger.goods[0].held, 13);
    CHECK_EQ(ledger.goods[0].heldCost, 500.0);
    CHECK_EQ(ledger.goods[0].heldFree, 3);
}
