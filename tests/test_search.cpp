#include "testing.h"

#include "fixture_install.h"
#include "fixture_saves.h"
#include "fldata/search.h"

namespace {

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

std::string GoodNicknames(const fl::Index& index, const std::vector<int>& goods)
{
    std::string out;
    for (const int good : goods)
        out += (out.empty() ? "" : " ") + index.goods.goods[static_cast<size_t>(good)].nickname;
    return out;
}

std::string BaseNicknames(const fl::Index& index, const std::vector<fl::Listing>& listings)
{
    std::string out;
    for (const fl::Listing& listing : listings)
        out += (out.empty() ? "" : " ") + index.universe.bases[static_cast<size_t>(listing.base)].nickname;
    return out;
}

}  // namespace

TEST(search_goods_matches_part_of_the_name_ignoring_case)
{
    const fl::Index& index = MiniIndex();
    CHECK_EQ(GoodNicknames(index, fl::SearchGoods(index, "gold")), std::string("commodity_gold"));
    CHECK_EQ(GoodNicknames(index, fl::SearchGoods(index, "ENGINE")), std::string("commodity_engines test_engine_01"));  // "Engine Components", "Test Engine"
    CHECK_EQ(GoodNicknames(index, fl::SearchGoods(index, "no such thing")), std::string());
}

TEST(search_goods_also_matches_the_nickname)
{
    const fl::Index& index = MiniIndex();
    CHECK_EQ(GoodNicknames(index, fl::SearchGoods(index, "commodity_w")), std::string("commodity_water"));
}

TEST(search_goods_lists_a_ship_once_and_sorts_by_name)
{
    const fl::Index& index = MiniIndex();
    // "Test Engine", "Test Fighter" (the package; the hull is not listed), "TEST LASER":
    // capitals do not jump the queue.
    CHECK_EQ(GoodNicknames(index, fl::SearchGoods(index, "test")), std::string("test_engine_01 test_fighter_package test_gun_01"));
}

TEST(search_goods_with_no_text_lists_everything)
{
    const fl::Index& index = MiniIndex();
    CHECK_EQ(fl::SearchGoods(index, "").size(), size_t(7));  // eight goods, less the hull
}

TEST(search_bases_matches_name_or_nickname)
{
    const fl::Index& index = MiniIndex();
    const std::vector<int> byName = fl::SearchBases(index, "station");
    CHECK_EQ(byName.size(), size_t(1));
    if (byName.size() == 1)
        CHECK_EQ(index.universe.bases[static_cast<size_t>(byName[0])].nickname, std::string("Bb01_01_Base"));
    const std::vector<int> byNickname = fl::SearchBases(index, "CC01_01");
    CHECK_EQ(byNickname.size(), size_t(1));
    const std::vector<int> all = fl::SearchBases(index, "");
    CHECK_EQ(all.size(), size_t(7));
    if (all.size() == 7) {
        // Sorted by name: Beta Miner, Beta Station, Delta Base, Delta Hideout, Gamma Outpost, Gamma Wreck, Planet Alpha.
        CHECK_EQ(index.baseNames[static_cast<size_t>(all[1])], std::string("Beta Station"));
        CHECK_EQ(index.baseNames[static_cast<size_t>(all[6])], std::string("Planet Alpha"));
    }
}

TEST(who_trades_lists_sellers_cheapest_first_and_buyers_best_first)
{
    const fl::Index& index = MiniIndex();
    const fl::GoodListings gold = fl::WhoTrades(index, index.goods.FindGood("commodity_gold"));
    CHECK_EQ(BaseNicknames(index, gold.sellers), std::string("Aa01_01_Base"));
    CHECK_EQ(BaseNicknames(index, gold.buyers), std::string("Bb01_02_Base Cc01_02_Base Dd01_02_Base Dd01_01_Base Cc01_01_Base Bb01_01_Base"));
    if (gold.sellers.size() == 1 && gold.buyers.size() == 6) {
        CHECK_NEAR(gold.sellers[0].price, 50.0, 1e-9);
        CHECK_NEAR(gold.buyers[3].price, 300.0, 1e-9);
        CHECK_NEAR(gold.buyers[5].price, 150.0, 1e-9);
        CHECK(gold.sellers[0].line != nullptr && gold.sellers[0].line->stockMax == 500);
    }
}

TEST(who_trades_gives_the_level_and_standing_a_base_asks_for)
{
    const fl::Index& index = MiniIndex();
    const fl::GoodListings gun = fl::WhoTrades(index, index.goods.FindGood("test_gun_01"));
    // Aa01 asks 2200 (x1.1), Bb01 asks 2000 and wants level 3.
    CHECK_EQ(BaseNicknames(index, gun.sellers), std::string("Bb01_01_Base Aa01_01_Base"));
    CHECK(gun.buyers.empty());
    if (gun.sellers.size() == 2) {
        CHECK(gun.sellers[0].line != nullptr && gun.sellers[0].line->minLevel == 3);
        CHECK_NEAR(gun.sellers[0].line->minRep, 0.2, 1e-9);
        CHECK_NEAR(gun.sellers[1].price, 2200.0, 1e-9);
    }
}

TEST(who_trades_nothing_for_an_unknown_good)
{
    const fl::GoodListings none = fl::WhoTrades(MiniIndex(), -1);
    CHECK(none.sellers.empty());
    CHECK(none.buyers.empty());
}

TEST(search_bases_for_a_player_lists_only_bases_landed_on)
{
    const fl::Index& index = MiniIndex();
    const fl::Known known = KnownFrom(index.universe, "two-systems.fl");
    const std::vector<int> all = fl::SearchBases(index, "", &known);
    CHECK_EQ(all.size(), size_t(2));
    if (all.size() == 2) {
        CHECK_EQ(index.baseNames[static_cast<size_t>(all[0])], std::string("Beta Station"));
        CHECK_EQ(index.baseNames[static_cast<size_t>(all[1])], std::string("Planet Alpha"));
    }
    CHECK(fl::SearchBases(index, "gamma", &known).empty());
}

TEST(search_goods_for_a_player_lists_only_what_those_bases_trade)
{
    const fl::Index& index = MiniIndex();
    const fl::Known two = KnownFrom(index.universe, "two-systems.fl");
    // Engine Components, Gold, Test Fighter, TEST LASER, Water; not the two things no base lists.
    CHECK_EQ(GoodNicknames(index, fl::SearchGoods(index, "", &two)),
             std::string("commodity_engines commodity_gold test_fighter_package test_gun_01 commodity_water"));
    CHECK_EQ(GoodNicknames(index, fl::SearchGoods(index, "gold", &two)), std::string("commodity_gold"));

    const fl::Known none = KnownFrom(index.universe, "new-game.fl");
    CHECK(fl::SearchGoods(index, "", &none).empty());
}

TEST(who_trades_for_a_player_lists_only_bases_landed_on)
{
    const fl::Index& index = MiniIndex();
    const fl::Known known = KnownFrom(index.universe, "two-systems.fl");
    const fl::GoodListings gold = fl::WhoTrades(index, index.goods.FindGood("commodity_gold"), &known);
    CHECK_EQ(BaseNicknames(index, gold.sellers), std::string("Aa01_01_Base"));
    CHECK_EQ(BaseNicknames(index, gold.buyers), std::string("Bb01_01_Base"));
}
