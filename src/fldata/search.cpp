#include "search.h"

#include <algorithm>

#include "ini_reader.h"

namespace fl {
namespace {

bool Contains(const std::string& haystack, const std::string& lowerNeedle)
{
    return lowerNeedle.empty() || ToLower(haystack).find(lowerNeedle) != std::string::npos;
}

// By display name, then by position so that equal names keep a fixed order.
void SortByName(std::vector<int>* found, const std::vector<std::string>& names)
{
    std::sort(found->begin(), found->end(), [&names](int a, int b) {
        const std::string& x = names[static_cast<size_t>(a)];
        const std::string& y = names[static_cast<size_t>(b)];
        return x != y ? LessNoCase(x, y) : a < b;
    });
}

}  // namespace

std::vector<int> SearchGoods(const Index& index, std::string_view text, const Known* known)
{
    // For a player: what the bases landed on list between them.
    std::vector<char> listed;
    if (known != nullptr) {
        listed.assign(index.goods.goods.size(), 0);
        for (size_t base = 0; base < index.markets.bases.size(); ++base)
            if (known->Base(static_cast<int>(base)))
                for (const MarketGood& line : index.markets.bases[base].goods)
                    listed[static_cast<size_t>(line.good)] = 1;
    }

    const std::string needle = ToLower(text);
    std::vector<int> found;
    for (size_t i = 0; i < index.goods.goods.size(); ++i) {
        const Good& good = index.goods.goods[i];
        if (good.category == GoodCategory::ShipHull)
            continue;
        if (known != nullptr && !listed[i])
            continue;
        if (Contains(index.goodNames[i], needle) || Contains(good.nickname, needle))
            found.push_back(static_cast<int>(i));
    }
    SortByName(&found, index.goodNames);
    return found;
}

std::vector<int> SearchBases(const Index& index, std::string_view text, const Known* known)
{
    const std::string needle = ToLower(text);
    std::vector<int> found;
    for (size_t i = 0; i < index.universe.bases.size(); ++i) {
        if (known != nullptr && !known->Base(static_cast<int>(i)))
            continue;
        if (Contains(index.baseNames[i], needle) || Contains(index.universe.bases[i].nickname, needle))
            found.push_back(static_cast<int>(i));
    }
    SortByName(&found, index.baseNames);
    return found;
}

GoodListings WhoTrades(const Index& index, int good, const Known* known, const AskedPrices* asked)
{
    GoodListings out;
    if (good < 0 || static_cast<size_t>(good) >= index.goods.goods.size())
        return out;
    for (size_t base = 0; base < index.markets.bases.size(); ++base) {
        if (known != nullptr && !known->Base(static_cast<int>(base)))
            continue;
        const MarketGood* line = index.Offer(static_cast<int>(base), good);
        if (line == nullptr)
            continue;
        Listing listing;
        listing.base = static_cast<int>(base);
        listing.price = PriceNow(index, asked, listing.base, good);
        listing.line = line;
        (line->sells ? out.sellers : out.buyers).push_back(listing);
    }
    const auto name = [&index](const Listing& l) -> const std::string& { return index.baseNames[static_cast<size_t>(l.base)]; };
    std::sort(out.sellers.begin(), out.sellers.end(), [&](const Listing& a, const Listing& b) {
        return a.price != b.price ? a.price < b.price : name(a) != name(b) ? LessNoCase(name(a), name(b)) : a.base < b.base;
    });
    std::sort(out.buyers.begin(), out.buyers.end(), [&](const Listing& a, const Listing& b) {
        return a.price != b.price ? a.price > b.price : name(a) != name(b) ? LessNoCase(name(a), name(b)) : a.base < b.base;
    });
    return out;
}

}  // namespace fl
