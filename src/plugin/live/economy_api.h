// Finds the functions the economy's writer needs by name, and reads one record of a base's table.
#pragma once

#include <windows.h>

#include <cstddef>

#include "economy_decls.h"

namespace tv::live {

// A member function found by its name is called as a plain function that takes the object first.
template <class Member>
struct AsFunction;
template <class Result, class Class, class... Parameters>
struct AsFunction<Result (Class::*)(Parameters...)> {
    using Pointer = Result(__thiscall*)(Class*, Parameters...);
};
template <class Result, class Class, class... Parameters>
struct AsFunction<Result (Class::*)(Parameters...) const> {
    using Pointer = Result(__thiscall*)(const Class*, Parameters...);
};

struct EconomyApi {
    // common.dll. Enough to put prices back when server.dll has gone.
    decltype(&::SinglePlayer) singlePlayer = nullptr;
    decltype(&::BaseDataList_get) baseDataListGet = nullptr;
    AsFunction<decltype(&BaseDataList::get_base_data)>::Pointer getBaseData = nullptr;
    AsFunction<decltype(&BaseData::get_market)>::Pointer getMarket = nullptr;
    AsFunction<decltype(&BaseData::set_market_good)>::Pointer setMarketGood = nullptr;
    // server.dll
    decltype(&pub::Player::GetSystem) getSystem = nullptr;
    decltype(&pub::Player::GetBase) getBase = nullptr;
    decltype(&pub::Market::GetPrice) getPrice = nullptr;
    decltype(&pub::Market::GetNominalPrice) getNominalPrice = nullptr;
    decltype(&pub::Market::GetMinInventory) getMinInventory = nullptr;
};

struct EconomyFunction {
    bool inServer;                                 // server.dll exports it, otherwise common.dll does
    const char* exportName;
    const char* signature;                         // what undname makes of that name
    void (*keep)(EconomyApi* api, FARPROC found);
};
extern const EconomyFunction kEconomyFunctions[];
extern const int kEconomyFunctionCount;

// Looks them all up in modules that are loaded already; server.dll's only if it is. Null if all are there,
// otherwise the name of the first that is not.
const char* FindEconomyFunctions(HMODULE common, HMODULE server, EconomyApi* api);

// How the C++ library the game was built with keeps a table, read in common.dll's own code. This is the one
// thing the writer assumes that no exported name says, so it checks every record it finds against what
// server.dll's functions say before it writes.
struct MarketNode {
    MarketNode* smaller;
    MarketNode* parent;
    MarketNode* greater;
    unsigned int good;
    MarketGoodInfo info;
    char colour;
    char isEnd;
};
struct MarketTable {
    int unused;
    MarketNode* head;  // its parent is the top of the tree
    MarketNode* end;   // stands where there is no further node
    int several;
    unsigned int count;
};
static_assert(offsetof(MarketNode, good) == 0x0C && offsetof(MarketNode, info) == 0x10 && offsetof(MarketNode, isEnd) == 0x2D);
static_assert(offsetof(MarketTable, head) == 4 && offsetof(MarketTable, end) == 8 && offsetof(MarketTable, count) == 0x10);

// Copies the good's record out of a base's table. False if the base does not trade it. Reads the game's
// memory, so it is to be called guarded; it never goes on for longer than a sound table is deep.
bool ReadMarketGood(const void* table, unsigned int good, MarketGoodInfo* info);

}  // namespace tv::live