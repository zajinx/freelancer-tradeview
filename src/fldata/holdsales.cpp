#include "holdsales.h"

#include <algorithm>

#include "access.h"
#include "doubles.h"
#include "ini_reader.h"
#include "landing.h"

namespace fl {
namespace {

size_t At(int i) { return static_cast<size_t>(i); }

// Something that is carried to be sold. The same question Trades asks in routes.cpp.
bool IsCargo(const Index& index, int good)
{
    return good >= 0 && At(good) < index.goods.goods.size() && index.goods.goods[At(good)].category == GoodCategory::Commodity && index.goodVolumes[At(good)] > 0.0;
}

}  // namespace

int UnitsAboard(const Index& index, const Situation& pilot, int good)
{
    int units = 0;
    if (IsCargo(index, good))
        for (const Situation::Load& load : pilot.cargo)
            units += load.good == good ? std::max(0, load.count) : 0;
    return units;
}

HoldBuyer BuyerAt(const Index& index, const AskedPrices* asked, int good, int units, int base, int jumps)
{
    HoldBuyer buyer;
    buyer.base = base;
    buyer.price = PriceNow(index, asked, base, good);
    buyer.jumps = jumps;
    buyer.brings = Times(buyer.price, units);
    buyer.perJump = buyer.brings / std::max(jumps, 1);
    return buyer;
}

std::vector<HoldSale> SellTheHold(const Index& index, const HoldQuery& query)
{
    std::vector<HoldSale> sales;
    if (query.pilot == nullptr)
        return sales;
    const Situation& pilot = *query.pilot;
    for (const Situation::Load& load : pilot.cargo) {
        const bool counted = std::any_of(sales.begin(), sales.end(), [&load](const HoldSale& sale) { return sale.good == load.good; });
        const int units = counted ? 0 : UnitsAboard(index, pilot, load.good);
        if (units > 0)
            sales.push_back({load.good, units, {}});
    }
    if (sales.empty())
        return sales;

    JumpFilter filter;
    filter.gatesOnly = query.gatesOnly;
    filter.avoidLocked = query.avoidLocked;
    filter.known = query.known;
    filter.closed = &pilot.closedJumps;
    const HopTable hops = CountHops(index.universe, filter);
    for (int base = 0; At(base) < index.universe.bases.size(); ++base) {
        const int jumps = hops.Count(pilot.system, index.universe.bases[At(base)].system);
        if (jumps < 0 || (query.maxJumps >= 0 && jumps > query.maxJumps) || (query.known != nullptr && !query.known->Base(base)))
            continue;
        // Whoever is docked there has got in, whatever has become of it since.
        if (base != pilot.base && (!CanLand(index, &pilot, base) || pilot.Closed(base)))
            continue;
        double standing = 0.0;
        if (query.skipHostile && StandingAt(index, pilot, base, &standing) && AttitudeAt(standing) == Attitude::Hostile)
            continue;
        for (HoldSale& sale : sales)
            if (index.Offer(base, sale.good) != nullptr)
                sale.buyers.push_back(BuyerAt(index, query.asked, sale.good, sale.units, base, jumps));
    }
    const auto baseName = [&index](const HoldBuyer& buyer) -> const std::string& { return index.baseNames[At(buyer.base)]; };
    for (HoldSale& sale : sales)
        std::sort(sale.buyers.begin(), sale.buyers.end(), [&](const HoldBuyer& a, const HoldBuyer& b) {
            if (a.brings != b.brings) return a.brings > b.brings;
            if (a.jumps != b.jumps) return a.jumps < b.jumps;
            if (baseName(a) != baseName(b)) return LessNoCase(baseName(a), baseName(b));
            return a.base < b.base;
        });
    std::sort(sales.begin(), sales.end(), [&index](const HoldSale& a, const HoldSale& b) {
        const double x = a.buyers.empty() ? -1.0 : a.buyers[0].brings, y = b.buyers.empty() ? -1.0 : b.buyers[0].brings;
        if (x != y) return x > y;
        const std::string &first = index.goodNames[At(a.good)], &second = index.goodNames[At(b.good)];
        return first != second ? LessNoCase(first, second) : a.good < b.good;
    });
    return sales;
}

bool StillBuys(const Index& index, int good, int base, const Known* known, const Situation* pilot)
{
    if (!IsCargo(index, good) || base < 0 || At(base) >= index.universe.bases.size() || (known != nullptr && !known->Base(base)) || index.Offer(base, good) == nullptr)
        return false;
    return CanLand(index, pilot, base) || (pilot != nullptr && pilot->base == base);
}

void SortBuyers(const Index& index, std::vector<HoldBuyer>* buyers, BuyerColumn column, bool descending)
{
    const auto number = [column](const HoldBuyer& buyer) {
        switch (column) {
        case BuyerColumn::Price: return buyer.price;
        case BuyerColumn::Jumps: return static_cast<double>(buyer.jumps);
        case BuyerColumn::PerJump: return buyer.perJump;
        default: return buyer.brings;
        }
    };
    std::stable_sort(buyers->begin(), buyers->end(), [&](const HoldBuyer& a, const HoldBuyer& b) {
        const HoldBuyer &x = descending ? b : a, &y = descending ? a : b;
        return column == BuyerColumn::Base ? LessNoCase(index.baseNames[At(x.base)], index.baseNames[At(y.base)]) : number(x) < number(y);
    });
}

bool PaidForLoad(const Ledger& ledger, int good, int units, double* paid)
{
    for (const Ledger::GoodRecord& record : ledger.goods)
        if (good >= 0 && record.good.index == good) {
            *paid = record.heldCost;
            return units > 0 && record.held == units && record.heldFree == 0 && record.heldCost > 0.0;
        }
    return false;
}

}  // namespace fl
