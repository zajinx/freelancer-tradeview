// Where what is aboard can be sold (src/fldata/holdsales), on the mini install: see test_routes.cpp for its map and prices.
#include "testing.h"

#include <string>
#include <vector>

#include "fixture_install.h"
#include "fixture_saves.h"
#include "fldata/holdsales.h"

namespace {

const fl::Index& Mini()
{
    static fl::Index index;
    static bool built = false;
    if (!built) {
        std::string error;
        CHECK(fl::BuildIndex(MiniExe(), &index, &error));
        built = true;
    }
    return index;
}

int Good(const char* nickname) { return Mini().goods.FindGood(nickname); }
int Base(const char* nickname) { return Mini().universe.FindBase(nickname); }

// In space in that system, with nothing aboard.
fl::Situation In(const char* system)
{
    fl::Situation pilot;
    pilot.system = Mini().universe.FindSystem(system);
    return pilot;
}

fl::Situation With(fl::Situation pilot, std::vector<fl::Situation::Load> cargo)
{
    pilot.cargo = std::move(cargo);
    return pilot;
}

fl::HoldQuery Of(const fl::Situation& pilot)
{
    fl::HoldQuery query;
    query.pilot = &pilot;
    return query;
}

// "Dd01_01_Base 300 x3 = 3000 (1000); ..."
std::string Say(const std::vector<fl::HoldBuyer>& buyers)
{
    std::string text;
    const auto whole = [](double value) { return std::to_string(static_cast<long long>(value)); };
    for (const fl::HoldBuyer& buyer : buyers)
        text += (text.empty() ? "" : "; ") + Mini().universe.bases[static_cast<size_t>(buyer.base)].nickname + " " + whole(buyer.price) + ", " + std::to_string(buyer.jumps) + " jumps, " +
                whole(buyer.brings) + ", " + whole(buyer.perJump) + " a jump";
    return text;
}

std::string Buyers(const fl::HoldQuery& query)
{
    const std::vector<fl::HoldSale> sales = fl::SellTheHold(Mini(), query);
    return sales.empty() ? std::string("nothing to sell") : Say(sales[0].buyers);
}

}  // namespace

// Nobody can land at the four bases that would pay the most for gold (see test_landing.cpp).
TEST(holdsales_who_pays_best_first_from_where_the_pilot_is)
{
    const fl::Situation pilot = With(In("Bb01"), {{Good("commodity_gold"), 10}});
    const std::vector<fl::HoldSale> sales = fl::SellTheHold(Mini(), Of(pilot));
    CHECK_EQ(sales.size(), size_t(1));
    if (sales.size() != 1)
        return;
    CHECK_EQ(sales[0].good, Good("commodity_gold"));
    CHECK_EQ(sales[0].units, 10);
    CHECK_EQ(Say(sales[0].buyers), std::string("Dd01_01_Base 300, 2 jumps, 3000, 1500 a jump; Cc01_01_Base 200, 1 jumps, 2000, 2000 a jump; "
                                               "Bb01_01_Base 150, 0 jumps, 1500, 1500 a jump; Aa01_01_Base 50, 1 jumps, 500, 500 a jump"));
}

TEST(holdsales_each_good_once_the_most_worth_first)
{
    // Two stacks of water are one load; the gun and the engine are no cargo; a line without a count is nothing.
    const fl::Situation pilot = With(In("Bb01"), {{Good("commodity_water"), 30}, {Good("test_gun_01"), 2}, {Good("commodity_gold"), 10}, {Good("test_engine_01"), 1},
                                                  {Good("commodity_water"), 20}, {Good("commodity_engines"), 0}, {-1, 4}});
    const std::vector<fl::HoldSale> sales = fl::SellTheHold(Mini(), Of(pilot));
    CHECK_EQ(sales.size(), size_t(2));
    if (sales.size() != 2)
        return;
    CHECK_EQ(sales[0].good, Good("commodity_gold"));  // 3,000 against 50 x 60, and the name decides
    CHECK_EQ(sales[1].good, Good("commodity_water"));
    CHECK_EQ(sales[1].units, 50);
    CHECK_EQ(fl::UnitsAboard(Mini(), pilot, Good("commodity_water")), 50);
    CHECK_EQ(fl::UnitsAboard(Mini(), pilot, Good("test_gun_01")), 0);
    CHECK_EQ(fl::UnitsAboard(Mini(), pilot, -1), 0);
    CHECK_EQ(fl::UnitsAboard(Mini(), pilot, 9999), 0);
}

TEST(holdsales_nothing_aboard_or_nobody_to_ask)
{
    CHECK(fl::SellTheHold(Mini(), fl::HoldQuery()).empty());
    const fl::Situation empty = In("Bb01");
    CHECK(fl::SellTheHold(Mini(), Of(empty)).empty());
    // Aboard, but where the pilot is nobody can say: the good is there, and no way to anyone.
    fl::Situation lost = With(In("Bb01"), {{Good("commodity_gold"), 10}});
    lost.system = -1;
    const std::vector<fl::HoldSale> sales = fl::SellTheHold(Mini(), Of(lost));
    CHECK(sales.size() == 1 && sales[0].buyers.empty());
}

TEST(holdsales_go_by_the_rules_of_the_list)
{
    const fl::Situation pilot = With(In("Aa01"), {{Good("commodity_gold"), 10}});
    fl::HoldQuery query = Of(pilot);
    query.maxJumps = 1;  // the hole from Alpha to Gamma is closed when a game starts, and nobody has said to mind that
    CHECK_EQ(Buyers(query), std::string("Cc01_01_Base 200, 1 jumps, 2000, 2000 a jump; Bb01_01_Base 150, 1 jumps, 1500, 1500 a jump; Aa01_01_Base 50, 0 jumps, 500, 500 a jump"));
    query.avoidLocked = true;
    CHECK_EQ(Buyers(query), std::string("Bb01_01_Base 150, 1 jumps, 1500, 1500 a jump; Aa01_01_Base 50, 0 jumps, 500, 500 a jump"));
    query.maxJumps = -1;
    query.gatesOnly = true;  // Delta has only a hole
    CHECK_EQ(Buyers(query), std::string("Cc01_01_Base 200, 2 jumps, 2000, 1000 a jump; Bb01_01_Base 150, 1 jumps, 1500, 1500 a jump; Aa01_01_Base 50, 0 jumps, 500, 500 a jump"));

    // Only where the player has been, by the ways they have found.
    fl::Known known;
    known.systems.assign(Mini().universe.systems.size(), 1);
    known.jumps.assign(Mini().universe.jumps.size(), 1);
    known.bases.assign(Mini().universe.bases.size(), 0);
    known.bases[static_cast<size_t>(Base("Bb01_01_Base"))] = 1;
    query.known = &known;
    CHECK_EQ(Buyers(query), std::string("Bb01_01_Base 150, 1 jumps, 1500, 1500 a jump"));
    known.jumps.assign(Mini().universe.jumps.size(), 0);
    CHECK_EQ(Buyers(query), std::string());
}

TEST(holdsales_what_is_closed_to_this_pilot)
{
    fl::Situation pilot = With(In("Aa01"), {{Good("commodity_gold"), 10}});
    pilot.closedJumps.assign(Mini().universe.jumps.size(), 0);  // the story has opened everything
    fl::HoldQuery query = Of(pilot);
    query.avoidLocked = true;
    query.maxJumps = 1;
    CHECK(Buyers(query).find("Cc01_01_Base") == 0);
    pilot.closedBases.assign(Mini().universe.bases.size(), 0);
    pilot.closedBases[static_cast<size_t>(Base("Cc01_01_Base"))] = 1;
    CHECK(Buyers(query).find("Bb01_01_Base") == 0);
    // Whoever is docked there has got in.
    pilot.system = Mini().universe.FindSystem("Cc01");
    pilot.base = Base("Cc01_01_Base");
    CHECK(Buyers(query).find("Dd01_01_Base 300, 1 jumps, 3000, 3000 a jump; Cc01_01_Base 200, 0 jumps") == 0);
}

TEST(holdsales_hostile_bases_only_when_they_are_let_in)
{
    fl::Pilot raw;
    std::string error;
    CHECK(fl::LoadPilot(FixtureSaves() / "four-systems.fl", &raw, &error));
    fl::Situation pilot = fl::MakeSituation(Mini(), raw);  // Planet Alpha is hostile to them
    pilot.cargo = {{Good("commodity_water"), 10}};
    fl::HoldQuery query = Of(pilot);
    CHECK(Buyers(query).find("Aa01_01_Base 40") != std::string::npos);
    query.skipHostile = true;
    CHECK(Buyers(query).find("Aa01_01_Base") == std::string::npos);
    CHECK(Buyers(query).find("Dd01_01_Base 60, 0 jumps") == 0);
}

TEST(holdsales_at_what_the_traders_give_now)
{
    const fl::Situation pilot = With(In("Bb01"), {{Good("commodity_gold"), 10}});
    const fl::AskedPrices asked({{Base("Bb01_01_Base"), Good("commodity_gold"), 400.0}});
    fl::HoldQuery query = Of(pilot);
    query.asked = &asked;
    CHECK(Buyers(query).find("Bb01_01_Base 400, 0 jumps, 4000, 4000 a jump; Dd01_01_Base 300") == 0);
}

TEST(holdsales_sorted_by_a_column)
{
    const fl::Situation pilot = With(In("Bb01"), {{Good("commodity_gold"), 10}});
    std::vector<fl::HoldBuyer> buyers = fl::SellTheHold(Mini(), Of(pilot))[0].buyers;
    const auto order = [&](fl::BuyerColumn column, bool descending) {
        fl::SortBuyers(Mini(), &buyers, column, descending);
        std::string text;
        for (const fl::HoldBuyer& buyer : buyers)
            text += Mini().universe.bases[static_cast<size_t>(buyer.base)].nickname.substr(0, 2);
        return text;
    };
    CHECK_EQ(order(fl::BuyerColumn::Price, false), std::string("AaBbCcDd"));
    CHECK_EQ(order(fl::BuyerColumn::PerJump, true), std::string("CcBbDdAa"));  // Beta before Delta, as they were
    CHECK_EQ(order(fl::BuyerColumn::Brings, true), std::string("DdCcBbAa"));
    CHECK_EQ(order(fl::BuyerColumn::Jumps, false), std::string("BbCcAaDd"));
    CHECK_EQ(order(fl::BuyerColumn::Base, false), std::string("BbDdCcAa"));  // Beta Station, Delta Base, Gamma..., Planet Alpha
}

TEST(holdsales_a_base_that_was_picked_still_buys)
{
    const int gold = Good("commodity_gold"), beta = Base("Bb01_01_Base"), moorings = Base("Bb01_02_Base");
    fl::Situation pilot = With(In("Aa01"), {{gold, 10}});
    CHECK(fl::StillBuys(Mini(), gold, beta, nullptr, &pilot));
    CHECK(!fl::StillBuys(Mini(), gold, moorings, nullptr, &pilot));  // no ship of theirs can land there
    pilot.base = moorings;
    CHECK(fl::StillBuys(Mini(), gold, moorings, nullptr, &pilot));
    CHECK(!fl::StillBuys(Mini(), Good("commodity_engines"), beta, nullptr, &pilot));  // not on its list
    CHECK(!fl::StillBuys(Mini(), Good("test_gun_01"), beta, nullptr, &pilot));
    CHECK(!fl::StillBuys(Mini(), gold, -1, nullptr, &pilot));
    CHECK(!fl::StillBuys(Mini(), gold, 9999, nullptr, &pilot));
    fl::Known known;
    known.bases.assign(Mini().universe.bases.size(), 0);
    CHECK(!fl::StillBuys(Mini(), gold, beta, &known, &pilot));
}

TEST(holdsales_what_was_paid_only_where_all_of_it_is_known)
{
    fl::Ledger ledger;
    double paid = 0.0;
    CHECK(!fl::PaidForLoad(ledger, 3, 10, &paid));
    fl::Ledger::GoodRecord record;
    record.good.index = 3;
    record.held = 10;
    record.heldCost = 500.0;
    ledger.goods.push_back(record);
    CHECK(fl::PaidForLoad(ledger, 3, 10, &paid));
    CHECK_EQ(paid, 500.0);
    CHECK(!fl::PaidForLoad(ledger, 3, 11, &paid));  // the record is of an older save
    CHECK(!fl::PaidForLoad(ledger, 4, 10, &paid));
    CHECK(!fl::PaidForLoad(ledger, -1, 10, &paid));
    ledger.goods[0].heldFree = 4;  // of these, four were picked up
    CHECK(!fl::PaidForLoad(ledger, 3, 10, &paid));
}
