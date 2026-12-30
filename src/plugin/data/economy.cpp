#include "economy.h"

#include <algorithm>
#include <chrono>
#include <mutex>
#include <utility>

#include "fldata/flhash.h"
#include "fldata/eventwords.h"
#include "log.h"
#include "memory.h"

namespace tv::data {
namespace {

std::mutex g_lock;  // over the three pointers
std::shared_ptr<const Economy> g_economy;
std::shared_ptr<const PricesForTheGame> g_prices;
std::shared_ptr<const PricesSet> g_set;

// The background thread's own.
int g_version = 0;
const void* g_madeOf = nullptr;     // the index and the history the last one was made of
int g_madeOfVersion = -1;
bool g_toldOff = false;

void Publish(std::shared_ptr<const Economy> economy, std::shared_ptr<const PricesForTheGame> prices)
{
    const std::lock_guard<std::mutex> lock(g_lock);
    g_economy.swap(economy);  // the old ones go when the lock is let go of
    g_prices.swap(prices);
}

const char* ModeWord(EconomyMode mode) { return mode == EconomyMode::Off ? "off" : mode == EconomyMode::On ? "on" : "preview"; }

std::shared_ptr<const PricesForTheGame> Listed(const fl::Index& index, const Economy& economy)
{
    auto list = std::make_shared<PricesForTheGame>();
    list->version = economy.version;
    list->prices.reserve(economy.market.markets.size());
    for (const fl::MovedMarket& market : economy.market.markets) {
        PricesForTheGame::Price price;
        price.base = market.base;
        price.good = market.good;
        price.baseId = fl::CreateId(index.universe.bases[static_cast<size_t>(market.base)].nickname);
        price.goodId = fl::CreateId(index.goods.goods[static_cast<size_t>(market.good)].nickname);
        price.filePrice = market.filePrice;
        price.price = market.price;
        price.factor = market.factor;
        list->prices.push_back(price);
    }
    return list;
}

}  // namespace

std::shared_ptr<const Economy> GetEconomy()
{
    const std::lock_guard<std::mutex> lock(g_lock);
    return g_economy;
}

void WorkOutEconomy(const fl::Index& index)
{
    const std::shared_ptr<const History> history = GetHistory();
    auto economy = std::make_shared<Economy>();
    economy->mode = g_cfg.economy;
    if (economy->mode == EconomyMode::Off) {
        if (!g_toldOff)
            Log("data: economy: switched off (economy = off)");
        g_toldOff = true;
        if (const auto there = GetEconomy(); there == nullptr || there->mode != EconomyMode::Off) {
            economy->version = ++g_version;
            Publish(std::move(economy), nullptr);
        }
        return;
    }
    if (history == nullptr || (g_madeOf == &index && g_madeOfVersion == history->version))
        return;
    const bool remembered = history->source == History::Source::Database;
    economy->noMemory = !remembered && (!g_cfg.remember || !history->withoutMemory.empty());
    economy->whyNoMemory = history->withoutMemory;
    economy->haveSave = remembered && !history->line.empty();
    const auto started = std::chrono::steady_clock::now();
    if (economy->haveSave)
        economy->market = fl::WorkOutEconomy(index, history->past, g_cfg.economyStrength);
    const double took = std::chrono::duration<double, std::milli>(std::chrono::steady_clock::now() - started).count();
    economy->version = ++g_version;

    if (economy->haveSave) {
        const fl::EconomyNow& market = economy->market;
        const auto running = std::count_if(market.events.begin(), market.events.end(), [&market](const fl::MarketEvent& event) { return event.Runs(market.at); });
        const auto moved = std::count_if(market.markets.begin(), market.markets.end(), [](const fl::MovedMarket& one) { return one.secondsToRest > 0.0; });
        Log("data: economy: %s, strength %.2f, after %s played: %u trades known; %u prices are not those of the files, %d of them moved by the pilot; "
            "%d events run, %d are lately over; worked out in %.1f ms",
            ModeWord(economy->mode), market.strength, fl::PlayedText(market.at).c_str(), static_cast<unsigned>(history->past.trades.size()),
            static_cast<unsigned>(market.markets.size()), static_cast<int>(moved), static_cast<int>(running),
            static_cast<int>(market.events.size()) - static_cast<int>(running), took);
    } else if (economy->noMemory) {
        Log("data: economy: %s, but there is no living market without the memory of the saves, and that %s", ModeWord(economy->mode),
            g_cfg.remember ? "cannot be used" : "is switched off (remember = off)");
    } else {
        Log("data: economy: %s, but there is no save game to go by", ModeWord(economy->mode));
    }
    std::shared_ptr<const PricesForTheGame> prices = economy->mode == EconomyMode::On && economy->haveSave ? Listed(index, *economy) : nullptr;
    Publish(std::move(economy), std::move(prices));
    g_madeOf = &index;
    g_madeOfVersion = history->version;
}

void StandInForEconomy()
{
    if (GetEconomy() != nullptr)
        return;
    auto economy = std::make_shared<Economy>();
    economy->version = ++g_version;
    economy->mode = g_cfg.economy;
    economy->failed = economy->mode != EconomyMode::Off;
    Log("data: economy: there is none until a newer save game can be read");
    Publish(std::move(economy), nullptr);
}

std::shared_ptr<const PricesForTheGame> PricesToSet()
{
    const std::lock_guard<std::mutex> lock(g_lock);
    return g_prices;
}

void TellPricesSet(const PricesSet& came)
{
    std::shared_ptr<const PricesSet> told = std::make_shared<const PricesSet>(came);
    const std::lock_guard<std::mutex> lock(g_lock);
    g_set.swap(told);
}

std::shared_ptr<const PricesSet> GetPricesSet()
{
    const std::lock_guard<std::mutex> lock(g_lock);
    return g_set;
}

}  // namespace tv::data
