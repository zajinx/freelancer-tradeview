// The game's own functions the economy's writer calls, declared so that the compiler makes from each
// one the very name it is exported under (see game_decls.h, which does the same for the probe).
//
// common.dll keeps one list of bases, and for each base a table of what it trades: for every good a
// MarketGoodInfo with the price in whole credits. server.dll and the game's own screens read that same
// table, so a price set in it is the price. The declarations were written from the names in the export
// tables; what the parameters of set_market_good mean was read in common.dll's own loader of
// market_commodities.ini, which makes the same record from a line whose columns are known.
#pragma once

#include <map>

#include "game_decls.h"

#ifndef TV_COMMON_API
#define TV_COMMON_API
#endif

// Which way a good is traded at a base. The market files write 0 for what the base sells and 1 for what
// it only buys.
enum TransactionType { kBaseSellsAndBuys = 0, kBaseOnlyBuys = 1, kBaseOnlySells = 2 };

// One good at one base, as common.dll keeps it: 28 bytes.
struct MarketGoodInfo {
    unsigned int good;
    float price;       // in credits, whole: the good's own price times the line's multiplier, cut off
    int leastStock;
    int stock;
    TransactionType type;
    float level;       // the pilot's level needed to buy it
    float standing;    // the standing needed to buy it
};
static_assert(sizeof(MarketGoodInfo) == 28);

class BaseData {
public:
    // The base's table. The game was built with the C++ library of its day: the type is named here for the
    // sake of the function's name only, and nothing may be read through it (economy_api.h has the way).
    TV_COMMON_API std::map<unsigned int, MarketGoodInfo, std::less<unsigned int>, std::allocator<MarketGoodInfo>> const* get_market() const;

    // Makes the good's record anew. The price becomes the whole part of (the good's own price x multiplier).
    // Adds the good to the base if the base does not trade it, and reads through a null pointer if the game
    // does not know the good. Does nothing if the values are 0, 0, 0, 1.0, 0.0 and -1.0.
    TV_COMMON_API void set_market_good(unsigned int good, int leastStock, int stock, TransactionType type, float multiplier, float level,
                                       float standing);
};

class BaseDataList {
public:
    TV_COMMON_API BaseData* get_base_data(unsigned int base) const;  // null for a base it does not know
};

TV_COMMON_API BaseDataList* __cdecl BaseDataList_get();  // null while the game's data is not loaded
TV_COMMON_API bool __cdecl SinglePlayer();

namespace pub::Market {
TV_GAME_API int __cdecl GetNominalPrice(unsigned int good, float& price);  // the good's own price
TV_GAME_API int __cdecl GetMinInventory(unsigned int base, unsigned int good, int& leastStock);
}  // namespace pub::Market