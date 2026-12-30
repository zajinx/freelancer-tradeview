#pragma once

#include <string_view>
#include <vector>

#include "index.h"

namespace fl {

// Goods whose display name or nickname contains the text, ignoring case, sorted by name.
// Empty text matches everything. Ship hulls are left out: bases list the ship, never the bare hull.
// With `known`, only goods that a known base lists.
std::vector<int> SearchGoods(const Index& index, std::string_view text, const Known* known = nullptr);

// Bases whose display name or nickname contains the text, ignoring case, sorted by name.
// With `known`, only known bases.
std::vector<int> SearchBases(const Index& index, std::string_view text, const Known* known = nullptr);

struct Listing {
    int base = -1;
    double price = 0.0;               // per unit, at that base
    const MarketGood* line = nullptr; // level, standing and stock for that base
};

struct GoodListings {
    std::vector<Listing> sellers;  // bases that have it for sale, cheapest first
    std::vector<Listing> buyers;   // bases that only buy it, best-paying first
};

// Where a good is traded. (A base that sells something also takes it back at the same price;
// such a base is listed under sellers only.)
// With `known`, only at known bases. `asked`: what the traders ask now (PriceNow); null for the prices of the files.
GoodListings WhoTrades(const Index& index, int good, const Known* known = nullptr, const AskedPrices* asked = nullptr);

}  // namespace fl
