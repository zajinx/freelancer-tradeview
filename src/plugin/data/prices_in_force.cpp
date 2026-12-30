#include "prices_in_force.h"

#include <chrono>
#include <utility>
#include <vector>

#include "fldata/flhash.h"
#include "game_data.h"
#include "log.h"

namespace tv::data {
namespace {

std::shared_ptr<const PricesInForce> g_inForce;
int g_version = 0;

// Everything the writer has in the game. It can only have set what a base of this install trades, and only commodities.
fl::AskedPrices FindInGame(const PriceInGame& priceInGame)
{
    std::vector<fl::AskedPrices::One> found;
    const fl::Index* const index = GetIndex();
    if (index == nullptr)
        return fl::AskedPrices();
    const std::vector<fl::Good>& goods = index->goods.goods;
    std::vector<uint32_t> ids(goods.size(), 0);  // 0: no commodity. Asked for each line below, of which there are thousands
    for (size_t good = 0; good < goods.size(); ++good)
        if (goods[good].category == fl::GoodCategory::Commodity)
            ids[good] = fl::CreateId(goods[good].nickname);
    for (size_t base = 0; base < index->markets.bases.size(); ++base) {
        const uint32_t id = fl::CreateId(index->universe.bases[base].nickname);
        for (const fl::MarketGood& line : index->markets.bases[base].goods) {
            const size_t good = static_cast<size_t>(line.good);
            const int price = ids[good] != 0 ? priceInGame(id, ids[good]) : 0;
            if (price > 0)
                found.push_back({static_cast<int>(base), line.good, static_cast<double>(price)});
        }
    }
    return fl::AskedPrices(std::move(found));
}

void HandOut(fl::AskedPrices asked, double milliseconds)
{
    if (g_inForce == nullptr ? asked.Empty() : asked == g_inForce->asked)
        return;
    auto now = std::make_shared<PricesInForce>();
    now->version = ++g_version;
    now->asked = std::move(asked);
    if (now->asked.Empty())
        Log("data: economy: the pages reckon with the prices of the game's files");
    else
        Log("data: economy: the pages reckon with the %u prices found in the game that are not those of its files; looked up in %.2f ms",
            static_cast<unsigned>(now->asked.Count()), milliseconds);
    g_inForce = std::move(now);
}

}  // namespace

std::shared_ptr<const PricesInForce> GetPricesInForce() { return g_inForce; }

void DecidePricesInForce(const PricesSet& writer, const PriceInGame& priceInGame)
{
    using State = PricesSet::State;
    static PricesSet found;     // what the writer said when it was last asked for its prices
    static int stepBefore = 0;  // how many prices it had in the game a step ago
    const bool still = writer.set == stepBefore;
    stepBefore = writer.set;

    const bool goesBack = writer.state == State::Failed || writer.state == State::Waiting;
    const bool inTheGame = writer.state == State::Done || writer.state == State::Docked || (goesBack && writer.set > 0);
    if (writer.test || (writer.state != State::Working && !inTheGame)) {
        found = PricesSet();
        HandOut(fl::AskedPrices(), 0.0);
        return;
    }
    if (writer.state == State::Working || (goesBack && !still)) {
        found.state = State::Working;  // on its way: whatever comes of it is to be looked up
        return;
    }
    if (writer.state == found.state && writer.version == found.version && writer.set == found.set)
        return;
    found = writer;
    const auto started = std::chrono::steady_clock::now();
    fl::AskedPrices asked = FindInGame(priceInGame);
    HandOut(std::move(asked), std::chrono::duration<double, std::milli>(std::chrono::steady_clock::now() - started).count());
}

void GoByTheFiles() { g_inForce.reset(); }

}  // namespace tv::data
