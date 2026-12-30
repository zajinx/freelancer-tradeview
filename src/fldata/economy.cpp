#include "economy.h"

#include <algorithm>
#include <cmath>
#include <map>
#include <tuple>
#include <utility>

#include "doubles.h"
#include "flhash.h"
#include "landing.h"
#include "market.h"

namespace fl {

double MovedPrice(double filePrice, double factor)
{
    // 100 times 0.55 is a hair more than 55 to a computer, and 100 times 1.15 a hair less than 115.
    constexpr double kHair = 1e-6;
    const double exact = Times(filePrice, factor);
    const double whole = factor < 1.0 ? std::ceil(exact - kHair) : std::floor(exact + kHair);
    return whole > 1.0 ? std::min(whole, kMostPrice) : 1.0;  // and 1 for what is no number
}

namespace {

using namespace economy;

size_t At(int i) { return static_cast<size_t>(i); }

// --- chance -------------------------------------------------------------------------------------------

// Every number is made from what it is for: the career, the system by its nickname, which of its chances, and a number for
// each question. So a mod that adds a system or a base changes nothing about the others.
enum Question : uint64_t { kPhase = 1, kWhether, kLength, kBegins, kWhich, kKind, kSize };

uint64_t Mixed(uint64_t x)  // the finishing step of SplitMix64
{
    x += 0x9E3779B97F4A7C15ull;
    x = (x ^ (x >> 30)) * 0xBF58476D1CE4E5B9ull;
    x = (x ^ (x >> 27)) * 0x94D049BB133111EBull;
    return x ^ (x >> 31);
}

uint64_t Drawn(uint64_t seed, uint32_t system, int64_t chance, uint64_t question)
{
    return Mixed(Mixed(Mixed(seed + system) + static_cast<uint64_t>(chance)) + question);
}

// A number from `from` to `to`.
double Between(uint64_t drawn, double from, double to)
{
    return from + (to - from) * (static_cast<double>(drawn >> 11) / 9007199254740992.0);
}

// --- the markets --------------------------------------------------------------------------------------------

// Whether the model can move it, and its price in the files: a commodity that costs a credit at least, at a base that takes it and has none
// for sale.
bool IsLiving(const Index& index, int base, int good, double* price)
{
    if (base < 0 || At(base) >= index.universe.bases.size() || At(base) >= index.markets.bases.size() || good < 0 || At(good) >= index.goods.goods.size() ||
        At(good) >= index.goodPrices.size() || index.goods.goods[At(good)].category != GoodCategory::Commodity)
        return false;
    const MarketGood* const offer = index.Offer(base, good);
    if (offer == nullptr || HasForSale(*offer))
        return false;
    *price = index.PriceAt(base, good);
    return std::isfinite(*price) && *price >= 1.0;
}

// Goods a base has taken in.
struct Stock {
    int base = -1;
    double price = 0.0;  // in the files
    double units = 0.0;  // as of `at`; never below 0
    double at = 0.0;

    void Pass(double until)
    {
        units = Times(units, std::exp2((at - until) / kHalfLife));
        at = until;
    }
    // How far it moves the price of its own base, for a strength of 1, when `left` of the units are left.
    double Moves(double left) const
    {
        const double worth = units * left * price;
        return -kLowest * (worth / (worth + kDepth));
    }
};

// Whether a price that is moved by `part` is the one in the files.
bool IsAtRest(double part, double strength, double filePrice)
{
    return std::fabs(part) < kAtRest || MovedPrice(filePrice, 1.0 + part * strength) == filePrice;
}

// Within the limit, for a strength of 1. Upwards there is nothing to limit: only a shortage goes there, and that has a size of its own.
double Limited(double part) { return std::max(part, -kLowest); }

// Time played until what the pilot did to one market is gone, if nothing more is sold.
double UntilRest(const std::vector<Stock>& stocks, int base, double strength, double filePrice)
{
    constexpr double kStep = 300.0;
    constexpr int kMost = 600;  // fifty hours: two thousand million units of anything are gone by then
    static const double each = std::exp2(-kStep / kHalfLife);
    double left = 1.0;
    int last = -1;  // the last step at which it was not at rest
    for (int step = 0; step <= kMost; ++step, left *= each) {
        double part = 0.0;
        for (const Stock& stock : stocks)
            part += stock.Moves(left) * (stock.base == base ? 1.0 : kNeighbours);
        if (IsAtRest(Limited(part), strength, filePrice))
            break;
        last = step;
    }
    return (last + 1) * kStep;
}

// The bases of each system, and what can run short there: the goods with a living price that at least one of them takes where a ship can
// land. A shortage nobody can sell into would be news of nothing.
struct Trading {
    std::vector<int> bases;
    std::vector<int> goods;  // ascending, each once
};

std::vector<Trading> TradingSystems(const Index& index)
{
    std::vector<Trading> systems(index.universe.systems.size());
    for (size_t base = 0; base < index.universe.bases.size() && base < index.markets.bases.size(); ++base) {
        const int system = index.universe.bases[base].system;
        if (system < 0 || At(system) >= systems.size())
            continue;
        systems[At(system)].bases.push_back(static_cast<int>(base));
        if (!CanLand(index, nullptr, static_cast<int>(base)))
            continue;
        for (const MarketGood& line : index.markets.bases[base].goods) {
            double price = 0.0;
            if (IsLiving(index, static_cast<int>(base), line.good, &price))
                systems[At(system)].goods.push_back(line.good);
        }
    }
    for (Trading& system : systems) {
        std::sort(system.goods.begin(), system.goods.end());
        system.goods.erase(std::unique(system.goods.begin(), system.goods.end()), system.goods.end());
    }
    return systems;
}

// --- the world -------------------------------------------------------------------------------------------------

std::vector<MarketEvent> EventsAt(const Index& index, const std::vector<Trading>& systems, uint64_t seed, double now, double strength)
{
    std::vector<MarketEvent> events;
    for (size_t i = 0; i < systems.size(); ++i) {
        if (systems[i].goods.empty())
            continue;
        const uint32_t id = CreateId(index.universe.systems[i].nickname);
        const double phase = Between(Drawn(seed, id, 0, kPhase), 0.0, kChanceEvery);
        // An event keeps inside its ten hours, so only this chance and the one before can still be told of.
        const int64_t chance = static_cast<int64_t>(std::floor((now + phase) / kChanceEvery));
        for (int64_t one = chance - 1; one <= chance; ++one) {
            if (Between(Drawn(seed, id, one, kWhether), 0.0, 1.0) >= kChance)
                continue;
            MarketEvent event;
            const double length = Between(Drawn(seed, id, one, kLength), kShortest, kLongest);
            event.begins = Plus(static_cast<double>(one) * kChanceEvery - phase, Between(Drawn(seed, id, one, kBegins), 0.0, kChanceEvery - length));
            event.ends = event.begins + length;
            if (now < event.begins || now >= event.ends + kLately)
                continue;
            event.system = static_cast<int>(i);
            // The good that draws the highest number: one more good takes only the events it wins.
            uint64_t highest = 0;
            for (const int good : systems[i].goods) {
                const uint64_t drawn = Mixed(Drawn(seed, id, one, kWhich) + CreateId(index.goods.goods[At(good)].nickname));
                if (event.good < 0 || drawn > highest) {
                    event.good = good;
                    highest = drawn;
                }
            }
            event.shortage = (Drawn(seed, id, one, kKind) & 1) != 0;
            const uint64_t size = Drawn(seed, id, one, kSize);
            event.most = Times(event.shortage ? Between(size, kShortageLeast, kShortageMost) : -Between(size, kGlutLeast, kGlutMost), strength);
            if (event.Runs(now))
                event.now = event.most * std::min(1.0, std::min((now - event.begins) / kBuildsUp, (event.ends - now) / kFadesOut));
            events.push_back(event);
        }
    }
    std::sort(events.begin(), events.end(), [now](const MarketEvent& a, const MarketEvent& b) {
        if (a.Runs(now) != b.Runs(now))
            return a.Runs(now);
        const double x = a.Runs(now) ? a.begins : a.ends, y = b.Runs(now) ? b.begins : b.ends;
        return x != y ? x > y : a.system < b.system;
    });
    return events;
}

}  // namespace

// --- what a career has to say ------------------------------------------------------------------------------------

uint64_t CareerSeed(std::string_view pilot, uint64_t firstSavedAt)
{
    uint64_t seed = 0xCBF29CE484222325ull;  // FNV-1a
    for (const char letter : pilot)
        seed = (seed ^ static_cast<unsigned char>(letter)) * 0x100000001B3ull;
    return Mixed(seed ^ Mixed(firstSavedAt));
}

std::vector<MarketTrade> TradesOf(const Catalog& catalog, const std::vector<Snapshot>& snapshots, const std::vector<Stretch>& stretches)
{
    std::vector<MarketTrade> trades;
    for (const Stretch& stretch : stretches) {
        if (stretch.before < 0 || stretch.after < 0)
            continue;
        const double before = snapshots[At(stretch.before)].pilot.secondsPlayed, after = snapshots[At(stretch.after)].pilot.secondsPlayed;
        // As in MakeLedger: what was done before leaving was done by the time of the save before.
        const bool flown = std::any_of(stretch.events.begin(), stretch.events.end(), [](const Event& event) {
            return event.when == When::Flight || event.when == When::AtEnd || event.kind == EventKind::Left;
        });
        for (const Event& event : stretch.events) {
            if ((event.kind != EventKind::Bought && event.kind != EventKind::Sold) || event.ware != Ware::Commodity || event.forMission || event.count <= 0 ||
                event.place.base < 0 || event.what.index < 0 || At(event.what.index) >= catalog.index.goods.goods.size())
                continue;
            if (event.when != When::AtStart && event.when != When::AtEnd && !event.PlaceIsKnown())
                continue;
            MarketTrade trade;
            trade.at = event.when == When::AtStart && flown ? before : after;
            trade.base = event.place.base;
            trade.good = event.what.index;
            trade.units = event.kind == EventKind::Bought ? event.count : -event.count;
            trades.push_back(trade);
        }
    }
    return trades;
}

// --- the market of a moment ------------------------------------------------------------------------------------------

const MovedMarket* EconomyNow::Find(int base, int good) const
{
    const auto market = std::lower_bound(markets.begin(), markets.end(), std::make_pair(base, good),
                                         [](const MovedMarket& a, const std::pair<int, int>& key) { return std::tie(a.base, a.good) < std::tie(key.first, key.second); });
    return market != markets.end() && market->base == base && market->good == good ? &*market : nullptr;
}

double EconomyNow::FactorAt(int base, int good) const
{
    const MovedMarket* const market = Find(base, good);
    return market != nullptr ? market->factor : 1.0;
}

EconomyNow WorkOutEconomy(const Index& index, const EconomyPast& past, double strength)
{
    EconomyNow result;
    result.at = std::isfinite(past.now) ? std::max(0.0, past.now) : 0.0;
    result.strength = std::isnan(strength) ? 1.0 : std::clamp(strength, kWeakest, kStrongest);

    // What the pilot has left behind in each market, trade by trade.
    std::map<std::pair<int, int>, Stock> stocks;  // by base and good
    std::vector<const MarketTrade*> order;
    for (const MarketTrade& trade : past.trades)
        if (trade.at <= result.at && trade.units != 0)
            order.push_back(&trade);
    std::stable_sort(order.begin(), order.end(), [](const MarketTrade* a, const MarketTrade* b) { return a->at < b->at; });
    for (const MarketTrade* const trade : order) {
        double price = 0.0;
        if (!IsLiving(index, trade->base, trade->good, &price))
            continue;
        Stock& stock = stocks[{trade->base, trade->good}];
        stock.base = trade->base;
        stock.price = price;
        stock.Pass(trade->at);
        stock.units = std::max(0.0, stock.units - trade->units);
    }

    // One good in one system is one market: what moves it at one base is felt at the others.
    std::map<std::pair<int, int>, std::vector<Stock>> markets;  // by system and good
    for (auto& [key, stock] : stocks) {
        stock.Pass(result.at);
        if (stock.Moves(1.0) != 0.0)
            markets[{index.universe.bases[At(key.first)].system, key.second}].push_back(stock);
    }

    const std::vector<Trading> systems = TradingSystems(index);
    result.events = EventsAt(index, systems, past.seed, result.at, result.strength);
    std::map<std::pair<int, int>, int> running;  // the event of a good in a system
    for (size_t i = 0; i < result.events.size(); ++i)
        if (result.events[i].Runs(result.at)) {
            const std::pair<int, int> key(result.events[i].system, result.events[i].good);
            running[key] = static_cast<int>(i);
            markets[key];
        }

    for (const auto& [key, moving] : markets) {
        if (key.first < 0 || At(key.first) >= systems.size())
            continue;  // a base in no system has no neighbours and nothing to fly to
        const auto event = running.find(key);
        const double byEvents = event != running.end() ? result.events[At(event->second)].now / result.strength : 0.0;
        for (const int base : systems[At(key.first)].bases) {
            MovedMarket market;
            if (!IsLiving(index, base, key.second, &market.filePrice))
                continue;
            double byPilot = 0.0;
            for (const Stock& stock : moving)
                byPilot += stock.Moves(1.0) * (stock.base == base ? 1.0 : kNeighbours);
            const double part = Limited(byPilot + byEvents);
            if (IsAtRest(part, result.strength, market.filePrice))
                continue;
            market.base = base;
            market.good = key.second;
            market.factor = 1.0 + part * result.strength;
            market.price = MovedPrice(market.filePrice, market.factor);
            market.byPilot = byPilot * result.strength;
            market.byEvents = byEvents * result.strength;
            market.event = event != running.end() ? event->second : -1;
            market.secondsToRest = moving.empty() ? 0.0 : UntilRest(moving, base, result.strength, market.filePrice);
            result.markets.push_back(market);
        }
    }
    std::sort(result.markets.begin(), result.markets.end(), [](const MovedMarket& a, const MovedMarket& b) { return std::tie(a.base, a.good) < std::tie(b.base, b.good); });
    return result;
}

}  // namespace fl
