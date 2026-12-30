#include "testing.h"

#include "fixture_install.h"
#include "fldata/index.h"

#include <algorithm>
#include <cmath>

namespace {

struct Loaded {
    fl::GameFiles files;
    fl::Universe universe;
    fl::GoodsData goods;
    fl::Markets markets;
    bool goodsOk = false, marketsOk = false;
};

Loaded Load()
{
    Loaded data;
    std::string error;
    fl::LocateGameFiles(MiniExe(), &data.files, &error);
    fl::LoadUniverse(data.files, &data.universe, &error);
    data.goodsOk = fl::LoadGoods(data.files, &data.goods, &error);
    data.marketsOk = fl::LoadMarkets(data.files, data.universe, data.goods, &data.markets, &error);
    return data;
}

const fl::MarketGood* Line(const Loaded& data, const char* base, const char* good)
{
    const int b = data.universe.FindBase(base);
    const int g = data.goods.FindGood(good);
    if (b < 0 || g < 0 || static_cast<size_t>(b) >= data.markets.bases.size())
        return nullptr;
    for (const fl::MarketGood& line : data.markets.bases[static_cast<size_t>(b)].goods)
        if (line.good == g)
            return &line;
    return nullptr;
}

bool Has(const std::vector<std::string>& warnings, const char* text)
{
    return std::any_of(warnings.begin(), warnings.end(), [text](const std::string& w) { return w.find(text) != std::string::npos; });
}

const fl::Index& MiniIndex()
{
    static fl::Index index;
    static bool built = false;
    if (!built) {
        std::string error;
        fl::BuildIndex(MiniExe(), &index, &error);
        built = true;
    }
    return index;
}

}  // namespace

// --- goods, equipment, ships --------------------------------------------------------------------
TEST(goods_are_read_with_their_category_and_price)
{
    const Loaded data = Load();
    CHECK(data.goodsOk);
    CHECK_EQ(data.goods.goods.size(), size_t(8));
    const int gold = data.goods.FindGood("commodity_gold");
    CHECK(gold >= 0);
    if (gold >= 0) {
        const fl::Good& good = data.goods.goods[static_cast<size_t>(gold)];
        CHECK(good.category == fl::GoodCategory::Commodity);
        CHECK_NEAR(good.price, 100.0, 0.0);
        CHECK_EQ(good.equipment, std::string("commodity_gold"));
    }
    const int gun = data.goods.FindGood("TEST_GUN_01");  // case-insensitive
    CHECK(gun >= 0);
    if (gun >= 0)
        CHECK(data.goods.goods[static_cast<size_t>(gun)].category == fl::GoodCategory::Equipment);
    CHECK_EQ(data.goods.FindGood("no_such_good"), -1);
}

TEST(goods_a_ship_package_names_its_hull_and_what_is_fitted)
{
    const Loaded data = Load();
    const int package = data.goods.FindGood("test_fighter_package");
    const int hull = data.goods.FindGood("test_fighter_hull");
    CHECK(package >= 0);
    CHECK(hull >= 0);
    if (package >= 0) {
        const fl::Good& good = data.goods.goods[static_cast<size_t>(package)];
        CHECK(good.category == fl::GoodCategory::Ship);
        CHECK_EQ(good.hull, std::string("test_fighter_hull"));
        CHECK_EQ(good.addons.size(), size_t(3));
        if (good.addons.size() == 3) {
            CHECK_EQ(good.addons[0].good, std::string("test_engine_01"));
            CHECK_EQ(good.addons[1].good, std::string("test_gun_01"));
            CHECK_EQ(good.addons[1].count, 1);
        }
    }
    if (hull >= 0) {
        const fl::Good& good = data.goods.goods[static_cast<size_t>(hull)];
        CHECK(good.category == fl::GoodCategory::ShipHull);
        CHECK_EQ(good.ship, std::string("test_fighter"));
        CHECK_NEAR(good.price, 10000.0, 0.0);
    }
}

TEST(equipment_carries_name_ids_volume_and_the_section_it_came_from)
{
    const Loaded data = Load();
    const int engines = data.goods.FindEquipment("commodity_engines");
    const int gun = data.goods.FindEquipment("test_gun_01");
    CHECK(engines >= 0);
    CHECK(gun >= 0);
    if (engines >= 0) {
        const fl::Equipment& item = data.goods.equipment[static_cast<size_t>(engines)];
        CHECK_EQ(item.kind, std::string("Commodity"));
        CHECK_EQ(item.idsName, 65558u);
        CHECK_NEAR(item.volume, 2.0, 0.0);
    }
    if (gun >= 0) {
        const fl::Equipment& item = data.goods.equipment[static_cast<size_t>(gun)];
        CHECK_EQ(item.kind, std::string("Gun"));
        CHECK_EQ(item.idsInfo, 131076u);
    }
    CHECK(data.goods.FindEquipment("test_gun_01_ammo") >= 0);  // entries without a name are kept too
}

TEST(ships_carry_their_hold_size)
{
    const Loaded data = Load();
    const int ship = data.goods.FindShip("Test_Fighter");
    CHECK(ship >= 0);
    if (ship >= 0) {
        CHECK_EQ(data.goods.ships[static_cast<size_t>(ship)].holdSize, 35);
        CHECK_EQ(data.goods.ships[static_cast<size_t>(ship)].idsName, 65576u);
    }
}

// --- markets ------------------------------------------------------------------------------------
TEST(markets_have_one_entry_per_base)
{
    const Loaded data = Load();
    CHECK(data.marketsOk);
    CHECK_EQ(data.markets.bases.size(), data.universe.bases.size());
    CHECK_EQ(data.markets.bases.size(), size_t(7));
}

TEST(markets_a_line_gives_level_reputation_stock_and_multiplier)
{
    const Loaded data = Load();
    const fl::MarketGood* line = Line(data, "Cc01_01_Base", "commodity_engines");
    CHECK(line != nullptr);
    if (line != nullptr) {
        CHECK_EQ(line->minLevel, 5);
        CHECK_NEAR(line->minRep, 0.3, 1e-9);
        CHECK_EQ(line->stockMin, 0);
        CHECK_EQ(line->stockMax, 0);
        CHECK_NEAR(line->multiplier, 1.4019, 1e-9);
    }
}

TEST(markets_tell_selling_from_buying_only)
{
    const Loaded data = Load();
    const fl::MarketGood* sold = Line(data, "Aa01_01_Base", "commodity_gold");
    const fl::MarketGood* bought = Line(data, "Aa01_01_Base", "commodity_water");
    CHECK(sold != nullptr && sold->sells);
    CHECK(bought != nullptr && !bought->sells);
    if (sold != nullptr) {
        CHECK_EQ(sold->stockMin, 150);
        CHECK_EQ(sold->stockMax, 500);
    }
}

TEST(markets_sections_for_one_base_in_several_files_are_merged)
{
    const Loaded data = Load();
    const int base = data.universe.FindBase("Aa01_01_Base");
    CHECK(base >= 0);
    if (base >= 0 && static_cast<size_t>(base) < data.markets.bases.size())
        CHECK_EQ(data.markets.bases[static_cast<size_t>(base)].goods.size(), size_t(5));  // 3 commodities, a ship, a gun
    CHECK(Line(data, "Aa01_01_Base", "test_fighter_package") != nullptr);
    CHECK(Line(data, "Aa01_01_Base", "test_gun_01") != nullptr);
}

TEST(markets_base_and_key_names_ignore_case)
{
    const Loaded data = Load();
    CHECK(Line(data, "Cc01_01_Base", "commodity_gold") != nullptr);  // "cc01_01_base" in the file
    CHECK(Line(data, "Bb01_01_Base", "commodity_gold") != nullptr);  // "marketgood" in the file
}

TEST(markets_unknown_goods_and_bases_are_left_out_with_a_warning)
{
    const Loaded data = Load();
    const int base = data.universe.FindBase("Dd01_01_Base");
    if (base >= 0 && static_cast<size_t>(base) < data.markets.bases.size())
        CHECK_EQ(data.markets.bases[static_cast<size_t>(base)].goods.size(), size_t(2));
    CHECK(Has(data.markets.warnings, "commodity_unknown_thing"));
    CHECK(Has(data.markets.warnings, "Nowhere_Base"));
}

// --- the index: everything together -------------------------------------------------------------
TEST(index_builds_from_the_exe_folder)
{
    fl::Index index;
    std::string error;
    CHECK(fl::BuildIndex(MiniExe(), &index, &error));
    CHECK_EQ(error, std::string());
    CHECK_EQ(index.universe.systems.size(), size_t(5));
    CHECK_EQ(index.universe.bases.size(), size_t(7));
    CHECK_EQ(index.goods.goods.size(), size_t(8));
    CHECK_EQ(index.markets.bases.size(), size_t(7));
}

TEST(index_a_folder_that_is_not_an_install_is_refused)
{
    fl::Index index;
    std::string error;
    CHECK(!fl::BuildIndex(MiniInstall() / "DATA", &index, &error));
    CHECK(!error.empty());
}

TEST(index_gives_display_names)
{
    const fl::Index& index = MiniIndex();
    CHECK_EQ(index.systemNames.size(), size_t(5));
    CHECK_EQ(index.baseNames.size(), size_t(7));
    CHECK_EQ(index.goodNames.size(), size_t(8));
    if (index.systemNames.size() == 5) {
        CHECK_EQ(index.systemNames[0], std::string("Alpha"));
        CHECK_EQ(index.systemNames[4], std::string("Epsilon"));
    }
    if (index.baseNames.size() == 7) {
        CHECK_EQ(index.baseNames[0], std::string("Planet Alpha"));
        CHECK_EQ(index.baseNames[3], std::string("Delta Base"));
    }
    const int gold = index.goods.FindGood("commodity_gold");
    const int gun = index.goods.FindGood("test_gun_01");
    if (gold >= 0 && index.goodNames.size() == 8) CHECK_EQ(index.goodNames[static_cast<size_t>(gold)], std::string("Gold"));
    if (gun >= 0 && index.goodNames.size() == 8) CHECK_EQ(index.goodNames[static_cast<size_t>(gun)], std::string("TEST LASER"));
}

TEST(index_a_ship_is_named_after_its_ship_entry)
{
    const fl::Index& index = MiniIndex();
    const int package = index.goods.FindGood("test_fighter_package");
    const int hull = index.goods.FindGood("test_fighter_hull");
    CHECK(package >= 0 && hull >= 0);
    if (package >= 0 && hull >= 0 && index.goodNames.size() == 8) {
        CHECK_EQ(index.goodNames[static_cast<size_t>(package)], std::string("Test Fighter"));
        CHECK_EQ(index.goodNames[static_cast<size_t>(hull)], std::string("Test Fighter"));
    }
}

TEST(index_something_without_a_name_shows_its_nickname)
{
    const fl::Index& index = MiniIndex();
    const int nameless = index.goods.FindGood("nameless_good");
    CHECK(nameless >= 0);
    if (nameless >= 0 && index.goodNames.size() == 8)
        CHECK_EQ(index.goodNames[static_cast<size_t>(nameless)], std::string("nameless_good"));
}

TEST(index_price_at_a_base_is_list_price_times_its_multiplier)
{
    const fl::Index& index = MiniIndex();
    const int gold = index.goods.FindGood("commodity_gold");
    const int water = index.goods.FindGood("commodity_water");
    const int a = index.universe.FindBase("Aa01_01_Base");
    const int c = index.universe.FindBase("Cc01_01_Base");
    const int d = index.universe.FindBase("Dd01_01_Base");
    CHECK_NEAR(index.PriceAt(a, gold), 50.0, 1e-9);
    CHECK_NEAR(index.PriceAt(d, gold), 300.0, 1e-9);
    CHECK_NEAR(index.PriceAt(a, water), 40.0, 1e-9);
    CHECK_NEAR(index.PriceAt(c, water), 20.0, 1e-9);  // not listed there: the plain price
    CHECK(index.Offer(c, water) == nullptr);
    CHECK(index.Offer(a, water) != nullptr);
    CHECK(index.Offer(-1, water) == nullptr);
    CHECK(index.Offer(a, 999) == nullptr);
}

TEST(market_a_trader_deals_in_whole_credits)
{
    CHECK_EQ(fl::TraderPrice(1199.99, 1.0), 1199.0);  // cut, not rounded
    CHECK_EQ(fl::TraderPrice(91.5, 1.0), 91.0);
    CHECK_EQ(fl::TraderPrice(152.0, 1.5789), 239.0);  // 239.99
    CHECK_EQ(fl::TraderPrice(120.0, 0.0083), 0.0);    // 0.996: nothing at all
    CHECK_EQ(fl::TraderPrice(58.0, 0.8621), 50.0);    // 50.002
    // Whole on paper. The game keeps 1.3 as a number a little below it, and 1.08 as one a little above.
    CHECK_EQ(fl::TraderPrice(100.0, 1.3), 129.0);
    CHECK_EQ(fl::TraderPrice(300.0, 1.16), 347.0);
    CHECK_EQ(fl::TraderPrice(425.0, 1.08), 459.0);
    CHECK_EQ(fl::TraderPrice(100.0, 1.5), 150.0);
    CHECK_EQ(fl::TraderPrice(2000.0, 1.1), 2200.0);

    CHECK_EQ(fl::TraderPrice(0.0, 2.0), 0.0);
    CHECK_EQ(fl::TraderPrice(5000000.0, 1.5), 7500000.0);
    CHECK_EQ(fl::TraderPrice(5000000.0, 3.0), 9999999.0);  // the most the game asks
    CHECK_EQ(fl::TraderPrice(1e30, 1e30), 9999999.0);
}

TEST(index_every_price_is_whole)
{
    const fl::Index& index = MiniIndex();
    const auto good = [&](const char* nickname) { return index.goods.FindGood(nickname); };
    const auto base = [&](const char* nickname) { return index.universe.FindBase(nickname); };
    CHECK_EQ(index.PriceAt(base("Aa01_01_Base"), good("commodity_water")), 40.0);    // 20 x 2.04
    CHECK_EQ(index.PriceAt(base("Cc01_01_Base"), good("commodity_engines")), 700.0);  // 500 x 1.4019
    // Where a base does not list something, and in the list prices, the same.
    CHECK_EQ(index.PriceAt(base("Aa01_01_Base"), good("nameless_good")), 5.0);  // 5.5
    CHECK_EQ(index.PriceAt(-1, good("test_engine_01")), 500.0);                 // 500.5
    for (size_t g = 0; g < index.goodPrices.size(); ++g)
        for (int b = -1; b < static_cast<int>(index.universe.bases.size()); ++b) {
            const double price = index.PriceAt(b, static_cast<int>(g));
            CHECK_EQ(price, std::floor(price));
        }

    // It is the good's own price that is multiplied, and only what comes of it is cut: 2 x 5.5 is 11.
    fl::Index dearer = index;
    fl::MarketGood line;
    line.good = good("nameless_good");
    line.multiplier = 2.0;
    dearer.markets.bases[static_cast<size_t>(base("Aa01_01_Base"))].goods.push_back(line);
    CHECK_EQ(dearer.PriceAt(base("Aa01_01_Base"), line.good), 11.0);
}

TEST(index_a_ship_package_costs_its_hull_plus_what_is_fitted)
{
    const fl::Index& index = MiniIndex();
    const int package = index.goods.FindGood("test_fighter_package");
    CHECK(package >= 0);
    if (package >= 0 && index.goodPrices.size() == 8)
        CHECK_NEAR(index.goodPrices[static_cast<size_t>(package)], 10000.0 + 500.0 + 2000.0 + 2000.0, 1e-9);  // the engine at 500.5 for 500
}

TEST(index_cargo_volume_comes_from_the_commodity)
{
    const fl::Index& index = MiniIndex();
    const int gold = index.goods.FindGood("commodity_gold");
    const int engines = index.goods.FindGood("commodity_engines");
    if (gold >= 0 && engines >= 0 && index.goodVolumes.size() == 8) {
        CHECK_NEAR(index.goodVolumes[static_cast<size_t>(gold)], 1.0, 0.0);
        CHECK_NEAR(index.goodVolumes[static_cast<size_t>(engines)], 2.0, 0.0);
    } else {
        CHECK(false);
    }
}

TEST(index_knows_which_goods_some_base_lists)
{
    const fl::Index& index = MiniIndex();
    CHECK_EQ(index.goodTraded.size(), size_t(8));
    const auto traded = [&](const char* nickname) {
        const int good = index.goods.FindGood(nickname);
        return good >= 0 && static_cast<size_t>(good) < index.goodTraded.size() && index.goodTraded[static_cast<size_t>(good)] != 0;
    };
    CHECK(traded("commodity_gold"));
    CHECK(traded("test_gun_01"));
    CHECK(traded("test_fighter_package"));
    CHECK(!traded("test_fighter_hull"));  // bases list the ship, not the hull
    CHECK(!traded("nameless_good"));      // in no market at all
    CHECK(!traded("test_engine_01"));
}

TEST(index_gathers_the_warnings_of_every_loader)
{
    const fl::Index& index = MiniIndex();
    CHECK(Has(index.warnings, "Lost_Base"));                // universe
    CHECK(Has(index.warnings, "commodity_unknown_thing"));  // markets
    CHECK(Has(index.warnings, "Missing.dll"));              // resources
}
