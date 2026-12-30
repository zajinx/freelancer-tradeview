// Stand-in for the game's common.dll: the flag for single player, and the bases with what they trade.
// Like the game's, the flag starts out true, so it is also true at the main menu.
//
// The table of goods is built here from what was read in the real common.dll's code (where each value lies,
// what set_market_good does with its parameters, and what it does wrong), not from the plugin's way of
// reading it, so that the two can disagree. Built a second time with TV_WITHOUT_SETMARKETGOOD, where the
// function that sets a price is missing.

// The game's own table is a std::map with an allocator today's library would refuse. Only its name is used.
#define _ENFORCE_MATCHING_ALLOCATORS 0

#include "fake_game.h"

#include <cstring>

#define TV_COMMON_API __declspec(dllexport)
#include "live/economy_decls.h"

__declspec(dllexport) void __cdecl SetMultiPlayer(bool multiPlayer);

namespace {

bool g_singlePlayer = true;
FakeMarket g_market = {};

struct Node {        // 0x30 bytes
    Node* left;
    Node* up;
    Node* right;
    unsigned key;
    unsigned good;   // 0x10: the record, 28 bytes
    float price;
    int least, stock, type;
    float level, standing;
    char black, nil; // 0x2C, 0x2D
};
struct Base {        // the game's BaseData
    unsigned id;
    unsigned startRoom;
    float priceVariance;
    float repairCost;
    struct Map {     // 0x10
        char allocator, compare, unused[2];
        Node* head;
        Node* nil;
        bool multi;
        unsigned size;
    } map;
};
static_assert(sizeof(Node) == 0x30 && offsetof(Base, map) == 0x10);

const int kBases = 16, kGoods = 64, kNodes = 8192;
Node g_nil = {nullptr, nullptr, nullptr, 0, 0, 0, 0, 0, 0, 0, 0, 1, 1};
Node g_heads[kBases];
Base g_bases[kBases];
int g_baseCount = 0;
Node g_nodes[kNodes];
int g_nodeCount = 0;
struct Own { unsigned good; float price; } g_goods[kGoods * 32];
int g_goodCount = 0;
char g_theList;
struct Copied { unsigned good; float price; } g_trader[kNodes];
int g_traderCount = 0;

void Asked(const char* function)
{
    ++g_market.calls;
    g_market.lastThread = GetCurrentThreadId();
    if (strcmp(function, g_market.faultIn) == 0 && g_market.faultAfter-- <= 0) {
        const volatile int* nowhere = nullptr;
        g_market.calls += *nowhere;
    }
}

const float* OwnPrice(unsigned good)
{
    for (int i = 0; i < g_goodCount; ++i) {
        if (g_goods[i].good == good)
            return &g_goods[i].price;
    }
    return nullptr;
}

Node* Find(Base& base, unsigned good, bool add)
{
    Node** at = &base.map.head->up;
    Node* above = base.map.head;
    while (*at != &g_nil) {
        above = *at;
        if (above->key == good)
            return above;
        at = good < above->key ? &above->left : &above->right;
    }
    if (!add || g_nodeCount == kNodes)
        return nullptr;
    Node* const node = &g_nodes[g_nodeCount++];
    *node = Node{&g_nil, above, &g_nil, good, good};
    *at = node;
    ++base.map.size;
    return node;
}

Base* FindBase(unsigned id)
{
    for (int i = 0; i < g_baseCount; ++i) {
        if (g_bases[i].id == id)
            return &g_bases[i];
    }
    return nullptr;
}

void Copy(const Node* node)
{
    if (node == &g_nil)
        return;
    Copy(node->left);
    g_trader[g_traderCount++] = {node->good, node->price};
    Copy(node->right);
}

}  // namespace

extern "C" __declspec(dllexport) FakeMarket* __cdecl FakeMarketState()
{
    return &g_market;
}

extern "C" __declspec(dllexport) void __cdecl FakeMarketAdd(unsigned id, unsigned good, float ownPrice, float price, int least, int stock,
                                                            int type, float level, float standing)
{
    Base* base = FindBase(id);
    if (base == nullptr) {
        base = &g_bases[g_baseCount];
        Node& head = g_heads[g_baseCount++];
        head = Node{&head, &g_nil, &head};
        *base = Base{id, 0, 0.0f, 0.33f, {0, 0, {0, 0}, &head, &g_nil, false, 0}};
    }
    if (OwnPrice(good) == nullptr)
        g_goods[g_goodCount++] = {good, ownPrice};
    Node* const node = Find(*base, good, true);
    node->price = price;
    node->least = least;
    node->stock = stock;
    node->type = type;
    node->level = level;
    node->standing = standing;
}

extern "C" __declspec(dllexport) FakeMarketGood* __cdecl FakeMarketFind(unsigned id, unsigned good)
{
    Base* const base = FindBase(id);
    Node* const node = base != nullptr ? Find(*base, good, false) : nullptr;
    return node != nullptr ? reinterpret_cast<FakeMarketGood*>(&node->good) : nullptr;
}

extern "C" __declspec(dllexport) void __cdecl FakeTraderCopies(unsigned id)
{
    g_traderCount = 0;
    if (const Base* const base = FindBase(id))
        Copy(base->map.head->up);
}

extern "C" __declspec(dllexport) float __cdecl FakeTraderAsks(unsigned good)
{
    for (int i = 0; i < g_traderCount; ++i) {
        if (g_trader[i].good == good)
            return g_trader[i].price;
    }
    return -1.0f;
}

extern "C" __declspec(dllexport) const float* __cdecl FakeMarketOwnPrice(unsigned good)
{
    return OwnPrice(good);
}

bool __cdecl SinglePlayer()
{
    ++g_market.singlePlayerCalls;
    if (strcmp(g_market.faultIn, "SinglePlayer") == 0)
        Asked("SinglePlayer");
    return g_singlePlayer;
}

void __cdecl SetMultiPlayer(bool multiPlayer)
{
    g_singlePlayer = !multiPlayer;
}

BaseDataList* __cdecl BaseDataList_get()
{
    Asked("BaseDataList_get");
    return g_market.notLoaded ? nullptr : reinterpret_cast<BaseDataList*>(&g_theList);
}

BaseData* BaseDataList::get_base_data(unsigned int base) const
{
    Asked("get_base_data");
    return reinterpret_cast<BaseData*>(FindBase(base));
}

std::map<unsigned int, MarketGoodInfo, std::less<unsigned int>, std::allocator<MarketGoodInfo>> const* BaseData::get_market() const
{
    Asked("get_market");
    const char* const map = reinterpret_cast<const char*>(&reinterpret_cast<const Base*>(this)->map);
    if (g_market.otherLayout) {
        // What the plugin takes for the price is the stock here, as in a game built otherwise.
        static Node other[2];
        static Base::Map table;
        other[0] = Node{&other[1], &other[1], &other[1]};
        other[1] = *reinterpret_cast<const Base::Map*>(map)->head->up;
        other[1].price = static_cast<float>(other[1].stock);
        table = {0, 0, {0, 0}, &other[0], &g_nil, false, 1};
        return reinterpret_cast<decltype(get_market())>(&table);
    }
    return reinterpret_cast<decltype(get_market())>(map);
}

#ifndef TV_WITHOUT_SETMARKETGOOD
void BaseData::set_market_good(unsigned int good, int leastStock, int stock, TransactionType type, float multiplier, float level, float standing)
{
    ++g_market.setCalls;
    Asked("set_market_good");
    if (leastStock == 0 && stock == 0 && type == 0 && multiplier == 1.0f && level == 0.0f && standing == -1.0f)
        return;
    const float price = static_cast<float>(static_cast<int>(*OwnPrice(good) * multiplier));  // a good it does not know: a null pointer
    Base& base = *reinterpret_cast<Base*>(this);
    if (Find(base, good, false) == nullptr)
        ++g_market.goodsAdded;
    if (g_market.setsNothing)
        return;
    Node* const node = Find(base, good, true);
    node->good = good;
    node->price = price + (g_market.setsOneMore ? 1.0f : 0.0f);
    node->least = leastStock;
    node->stock = g_market.setsStockToo ? stock + 1 : stock;
    node->type = type;
    node->level = level;
    node->standing = standing;
}
#endif