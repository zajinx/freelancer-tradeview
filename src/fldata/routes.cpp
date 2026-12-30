#include "routes.h"

#include <algorithm>
#include <cmath>

#include "access.h"
#include "ini_reader.h"
#include "landing.h"

namespace fl {
namespace {

struct Stall {
    int base;
    double price;
};

// Who sells a commodity and who pays for it, with the price each asks or gives.
struct Trade {
    int good;
    double volume;
    std::vector<Stall> sellers;
    std::vector<Stall> buyers;
};

std::vector<Trade> Trades(const Index& index, const RouteQuery& query)
{
    std::vector<Trade> trades;
    const int bases = static_cast<int>(index.universe.bases.size());
    // Where the pilot had better not land at all. A base with no known owner is nobody's enemy.
    std::vector<char> shunned(static_cast<size_t>(bases), 0);
    for (int base = 0; query.pilot != nullptr && query.skipHostile && base < bases; ++base) {
        double standing = 0.0;
        shunned[static_cast<size_t>(base)] =
            StandingAt(index, *query.pilot, base, &standing) && AttitudeAt(standing) == Attitude::Hostile ? 1 : 0;
    }
    // Where the pilot cannot land: no ship of theirs can, or the story has closed it for now. Whoever is docked there
    // can still buy, and leave with it.
    std::vector<char> shut(static_cast<size_t>(bases), 0);
    for (int base = 0; base < bases; ++base)
        shut[static_cast<size_t>(base)] = !CanLand(index, query.pilot, base) || (query.pilot != nullptr && query.pilot->Closed(base)) ? 1 : 0;
    for (size_t g = 0; g < index.goods.goods.size(); ++g) {
        if (index.goods.goods[g].category != GoodCategory::Commodity)
            continue;
        Trade trade;
        trade.good = static_cast<int>(g);
        trade.volume = index.goodVolumes[g];
        if (trade.volume <= 0.0)
            continue;  // not something that goes in a hold
        for (int base = 0; base < bases; ++base) {
            if (shunned[static_cast<size_t>(base)])
                continue;
            const MarketGood* line = index.Offer(base, trade.good);
            // The level and the standing a line asks for are asked of whoever buys it there; the
            // base takes the same good from anyone.
            if (line != nullptr && line->sells && (query.pilot == nullptr || !CannotBuy(index, *query.pilot, base, *line).Any()) &&
                (!shut[static_cast<size_t>(base)] || (query.pilot != nullptr && query.pilot->base == base)))
                trade.sellers.push_back({base, PriceNow(index, query.asked, base, trade.good)});
            // A base that lists a commodity takes it at its own price, whether or not it sells it too.
            if ((line != nullptr || query.sellAnywhere) && !shut[static_cast<size_t>(base)])
                trade.buyers.push_back({base, PriceNow(index, query.asked, base, trade.good)});
        }
        if (!trade.sellers.empty() && !trade.buyers.empty())
            trades.push_back(std::move(trade));
    }
    return trades;
}

// How many units fit in the hold and can be paid for. A budget of 0 means money is no object.
int Units(int cargo, double volume, double budget, double buyPrice)
{
    double units = std::floor(cargo / volume + 1e-9);
    if (budget > 0.0 && buyPrice > 0.0)
        units = std::min(units, std::floor(budget / buyPrice + 1e-9));
    return units > 0.0 ? static_cast<int>(std::min(units, 2.0e9)) : 0;
}

bool MakeLeg(const Trade& trade, const Stall& from, const Stall& to, int jumps, int cargo, double budget, Leg* leg)
{
    if (from.base == to.base || to.price <= from.price)
        return false;
    const int units = Units(cargo, trade.volume, budget, from.price);
    if (units <= 0)
        return false;
    leg->good = trade.good;
    leg->buyBase = from.base;
    leg->sellBase = to.base;
    leg->buyPrice = from.price;
    leg->sellPrice = to.price;
    leg->units = units;
    leg->jumps = jumps;
    leg->profit = units * (to.price - from.price);
    return true;
}

// The most profitable load from one base to another, if any commodity is worth carrying.
bool BestLeg(const std::vector<Trade>& trades, const Index& index, int from, int to, int jumps, int cargo, double budget, Leg* best)
{
    bool found = false;
    for (const Trade& trade : trades) {
        const Stall* seller = nullptr;
        const Stall* buyer = nullptr;
        for (const Stall& stall : trade.sellers)
            if (stall.base == from)
                seller = &stall;
        for (const Stall& stall : trade.buyers)
            if (stall.base == to)
                buyer = &stall;
        Leg leg;
        if (seller == nullptr || buyer == nullptr || !MakeLeg(trade, *seller, *buyer, jumps, cargo, budget, &leg))
            continue;
        const bool better = !found || leg.profit > best->profit ||
                            (leg.profit == best->profit &&
                             LessNoCase(index.goodNames[static_cast<size_t>(leg.good)], index.goodNames[static_cast<size_t>(best->good)]));
        if (better) {
            *best = leg;
            found = true;
        }
    }
    return found;
}

// homeJumps: the flight back of a round trip, made whether or not there is a load to carry.
void Finish(Route* route, int homeJumps)
{
    route->jumps = route->out.jumps + homeJumps;
    route->profit = route->out.profit + (route->hasBack ? route->back.profit : 0.0);
    route->profitPerJump = route->profit / std::max(route->jumps, 1);
}

}  // namespace

std::vector<Route> FindRoutes(const Index& index, const RouteQuery& query)
{
    std::vector<Route> routes;
    if (query.cargo <= 0 || query.limit == 0)
        return routes;

    JumpFilter filter;
    filter.gatesOnly = query.gatesOnly;
    filter.avoidLocked = query.avoidLocked;
    filter.known = query.known;
    filter.closed = query.closed;
    const HopTable hops = CountHops(index.universe, filter);
    const std::vector<Base>& bases = index.universe.bases;
    const std::vector<Trade> trades = Trades(index, query);

    // Jumps between two bases, or -1 if the trip is not possible or longer than asked for.
    const auto trip = [&](int from, int to) {
        const int jumps = hops.Count(bases[static_cast<size_t>(from)].system, bases[static_cast<size_t>(to)].system);
        return (jumps < 0 || (query.maxJumps >= 0 && jumps > query.maxJumps)) ? -1 : jumps;
    };
    const auto startsHere = [&](int base) {
        return query.fromSystem < 0 || bases[static_cast<size_t>(base)].system == query.fromSystem;
    };
    // For a player, only the bases landed on: what the others trade is not known yet.
    const auto usable = [&](int base) { return query.known == nullptr || query.known->Base(base); };

    if (!query.roundTrip) {
        // One route for each commodity carried from a base that sells it to a base that pays more.
        for (const Trade& trade : trades) {
            for (const Stall& seller : trade.sellers) {
                if (!startsHere(seller.base) || !usable(seller.base))
                    continue;
                for (const Stall& buyer : trade.buyers) {
                    if (buyer.base == seller.base || !usable(buyer.base))
                        continue;
                    const int jumps = trip(seller.base, buyer.base);
                    Route route;
                    if (jumps < 0 || !MakeLeg(trade, seller, buyer, jumps, query.cargo, query.credits, &route.out))
                        continue;
                    Finish(&route, 0);
                    routes.push_back(route);
                }
            }
        }
    } else {
        // One route for each pair of bases: the best load one way and the best load back. A round trip comes
        // home, with a load or without: none has an end at a base the story has closed or no ship can land at, not
        // even where the pilot is docked at it now and could buy there.
        const auto comesHome = [&](int base) { return usable(base) && (query.pilot == nullptr || !query.pilot->Closed(base)) && CanLand(index, query.pilot, base); };
        const int count = static_cast<int>(bases.size());
        for (int a = 0; a < count; ++a) {
            if (!comesHome(a))
                continue;
            for (int b = a + 1; b < count; ++b) {
                if (!comesHome(b))
                    continue;
                const bool fromA = startsHere(a), fromB = startsHere(b);
                if (!fromA && !fromB)
                    continue;
                const int there = trip(a, b), back = trip(b, a);
                if (there < 0 || back < 0)
                    continue;  // no way out, or no way home

                Leg ab, ba;
                const bool hasAb = BestLeg(trades, index, a, b, there, query.cargo, query.credits, &ab);
                const bool hasBa = BestLeg(trades, index, b, a, back, query.cargo, query.credits, &ba);

                // Start at the end the query names; where either will do, with the better load.
                bool startAtA;
                if (fromA && fromB)
                    startAtA = hasAb && (!hasBa || ab.profit >= ba.profit);
                else
                    startAtA = fromA;
                if (startAtA ? !hasAb : !hasBa)
                    continue;

                Route route;
                route.out = startAtA ? ab : ba;
                // What the way out earned is there to spend on the way back.
                const double budget = query.credits > 0.0 ? query.credits + route.out.profit : 0.0;
                const int home = startAtA ? back : there;
                route.hasBack = BestLeg(trades, index, route.out.sellBase, route.out.buyBase, home, query.cargo, budget, &route.back);
                Finish(&route, home);
                routes.push_back(route);
            }
        }
    }

    const auto goodName = [&](const Leg& leg) -> const std::string& { return index.goodNames[static_cast<size_t>(leg.good)]; };
    const auto baseName = [&](int base) -> const std::string& { return index.baseNames[static_cast<size_t>(base)]; };
    std::sort(routes.begin(), routes.end(), [&](const Route& x, const Route& y) {
        if (x.profit != y.profit) return x.profit > y.profit;
        if (x.jumps != y.jumps) return x.jumps < y.jumps;
        if (goodName(x.out) != goodName(y.out)) return LessNoCase(goodName(x.out), goodName(y.out));
        if (baseName(x.out.buyBase) != baseName(y.out.buyBase)) return LessNoCase(baseName(x.out.buyBase), baseName(y.out.buyBase));
        if (baseName(x.out.sellBase) != baseName(y.out.sellBase)) return LessNoCase(baseName(x.out.sellBase), baseName(y.out.sellBase));
        if (x.out.good != y.out.good) return x.out.good < y.out.good;
        if (x.out.buyBase != y.out.buyBase) return x.out.buyBase < y.out.buyBase;
        return x.out.sellBase < y.out.sellBase;
    });
    if (routes.size() > query.limit)
        routes.resize(query.limit);
    return routes;
}

bool StillTraded(const Index& index, const Route& route, const Known* known, const Situation* pilot)
{
    const int bases = static_cast<int>(index.universe.bases.size()), goods = static_cast<int>(index.goods.goods.size());
    const auto stands = [&](const Leg& leg) {
        for (const int base : {leg.buyBase, leg.sellBase})
            if (base < 0 || base >= bases || (known != nullptr && !known->Base(base)))
                return false;
        // Where the route begins may be behind the pilot, load and all: they were docked there. Nothing else is.
        if (!CanLand(index, pilot, leg.sellBase) || (&leg != &route.out && !CanLand(index, pilot, leg.buyBase)))
            return false;
        if (leg.good < 0 || leg.good >= goods)
            return false;
        const MarketGood* const offer = index.Offer(leg.buyBase, leg.good);
        return offer != nullptr && offer->sells && index.Offer(leg.sellBase, leg.good) != nullptr;
    };
    return stands(route.out) && (!route.hasBack || stands(route.back));
}

void SetJumps(Route* route, int out, int back)
{
    route->out.jumps = out;
    if (route->hasBack)
        route->back.jumps = back;
    Finish(route, back);
}

void SetPrices(const Index& index, const AskedPrices* asked, Route* route)
{
    for (Leg* const leg : {&route->out, &route->back}) {
        if (leg == &route->back && !route->hasBack)
            continue;
        leg->buyPrice = PriceNow(index, asked, leg->buyBase, leg->good);
        leg->sellPrice = PriceNow(index, asked, leg->sellBase, leg->good);
        leg->profit = leg->units * (leg->sellPrice - leg->buyPrice);
    }
    Finish(route, route->jumps - route->out.jumps);
}

void SortRoutes(const Index& index, std::vector<Route>* routes, RouteColumn column, bool descending)
{
    const auto text = [&](const Route& route) -> const std::string& {
        switch (column) {
        case RouteColumn::BuyBase: return index.baseNames[static_cast<size_t>(route.out.buyBase)];
        case RouteColumn::SellBase: return index.baseNames[static_cast<size_t>(route.out.sellBase)];
        default: return index.goodNames[static_cast<size_t>(route.out.good)];
        }
    };
    const auto number = [&](const Route& route) -> double {
        switch (column) {
        case RouteColumn::BuyPrice: return route.out.buyPrice;
        case RouteColumn::SellPrice: return route.out.sellPrice;
        case RouteColumn::Units: return route.out.units;
        case RouteColumn::Jumps: return route.jumps;
        case RouteColumn::ProfitPerJump: return route.profitPerJump;
        default: return route.profit;
        }
    };
    const bool byName = column == RouteColumn::Commodity || column == RouteColumn::BuyBase || column == RouteColumn::SellBase;
    std::stable_sort(routes->begin(), routes->end(), [&](const Route& x, const Route& y) {
        if (byName)
            return descending ? LessNoCase(text(y), text(x)) : LessNoCase(text(x), text(y));
        return descending ? number(y) < number(x) : number(x) < number(y);
    });
}

}  // namespace fl
