#pragma once

#include <string>
#include <vector>

#include "goods.h"
#include "universe.h"

namespace fl {

// One line of a base's market: MarketGood = good, level, reputation, stock min, stock max, flag, multiplier.
struct MarketGood {
    int good = -1;            // index into GoodsData::goods
    int minLevel = 0;         // player level needed to buy it here
    double minRep = -1.0;     // standing with the base's owners needed to buy it here
    int stockMin = 0;
    int stockMax = 0;
    bool sells = false;       // the base has it for sale; otherwise it only buys it
    double multiplier = 1.0;  // what the good costs here: TraderPrice(its own price, this)
};

// Whether anything can be bought there, for a price that must never move (fldata/economy.h). The line says it twice, by its flag and by its
// stock. In the game's own files the two always agree; where a mod has them disagree, the game may go by either, so either is enough.
inline bool HasForSale(const MarketGood& line) { return line.sells || line.stockMin > 0 || line.stockMax > 0; }

struct BaseMarket {
    std::vector<MarketGood> goods;
};

struct Markets {
    std::vector<BaseMarket> bases;      // one per Universe::bases entry, same order
    std::vector<std::string> warnings;  // lines that had to be left out, and why
};

// What a trader asks for one piece, and gives for one: a whole number, as in the game. The game multiplies the good's own
// price by the base's multiplier and leaves off what is behind the point, for buying and selling and for every kind of good
// alike. It does so with the numbers as it keeps them, with seven digits: 1.3 is a little less than 1.3 there, and
// 100 x 1.3 makes 129. No trader asks for more than kMostPrice. (Read in the game's code: docs/references.md, "Prices".)
constexpr double kMostPrice = 9999999.0;
double TraderPrice(double price, double multiplier);

bool LoadMarkets(const GameFiles& files, const Universe& universe, const GoodsData& goods, Markets* out, std::string* error);

}  // namespace fl
