#include "economy_api.h"

#include <type_traits>

namespace tv::live {
namespace {

template <auto Slot>
void Keep(EconomyApi* api, FARPROC found)
{
    using Pointer = std::remove_reference_t<decltype(api->*Slot)>;
    api->*Slot = reinterpret_cast<Pointer>(found);
}

}  // namespace

// The name, then what undname.exe prints for it; see game_api.cpp.
const EconomyFunction kEconomyFunctions[] = {
    {false, "?SinglePlayer@@YA_NXZ", "bool __cdecl SinglePlayer(void)", &Keep<&EconomyApi::singlePlayer>},
    {false, "?BaseDataList_get@@YAPAVBaseDataList@@XZ", "class BaseDataList * __cdecl BaseDataList_get(void)",
     &Keep<&EconomyApi::baseDataListGet>},
    {false, "?get_base_data@BaseDataList@@QBEPAVBaseData@@I@Z",
     "public: class BaseData * __thiscall BaseDataList::get_base_data(unsigned int)const ", &Keep<&EconomyApi::getBaseData>},
    {false, "?get_market@BaseData@@QBEPBV?$map@IUMarketGoodInfo@@U?$less@I@std@@V?$allocator@UMarketGoodInfo@@@3@@std@@XZ",
     "public: class std::map<unsigned int,struct MarketGoodInfo,struct std::less<unsigned int>,class std::allocator<struct MarketGoodInfo> >"
     " const * __thiscall BaseData::get_market(void)const ",
     &Keep<&EconomyApi::getMarket>},
    {false, "?set_market_good@BaseData@@QAEXIHHW4TransactionType@@MMM@Z",
     "public: void __thiscall BaseData::set_market_good(unsigned int,int,int,enum TransactionType,float,float,float)",
     &Keep<&EconomyApi::setMarketGood>},
    {true, "?GetSystem@Player@pub@@YAHABIAAI@Z", "int __cdecl pub::Player::GetSystem(unsigned int const &,unsigned int &)",
     &Keep<&EconomyApi::getSystem>},
    {true, "?GetBase@Player@pub@@YAHABIAAI@Z", "int __cdecl pub::Player::GetBase(unsigned int const &,unsigned int &)",
     &Keep<&EconomyApi::getBase>},
    {true, "?GetPrice@Market@pub@@YAHIIAAM@Z", "int __cdecl pub::Market::GetPrice(unsigned int,unsigned int,float &)",
     &Keep<&EconomyApi::getPrice>},
    {true, "?GetNominalPrice@Market@pub@@YAHIAAM@Z", "int __cdecl pub::Market::GetNominalPrice(unsigned int,float &)",
     &Keep<&EconomyApi::getNominalPrice>},
    {true, "?GetMinInventory@Market@pub@@YAHIIAAH@Z", "int __cdecl pub::Market::GetMinInventory(unsigned int,unsigned int,int &)",
     &Keep<&EconomyApi::getMinInventory>},
};
const int kEconomyFunctionCount = static_cast<int>(sizeof(kEconomyFunctions) / sizeof(kEconomyFunctions[0]));

const char* FindEconomyFunctions(HMODULE common, HMODULE server, EconomyApi* api)
{
    for (const EconomyFunction& function : kEconomyFunctions) {
        if (function.inServer && server == nullptr)
            continue;
        const FARPROC found = GetProcAddress(function.inServer ? server : common, function.exportName);
        if (found == nullptr)
            return function.exportName;
        function.keep(api, found);
    }
    return nullptr;
}

bool ReadMarketGood(const void* table, unsigned int good, MarketGoodInfo* info)
{
    const MarketTable& goods = *static_cast<const MarketTable*>(table);
    const MarketNode* node = goods.head->parent;
    for (int depth = 0; depth < 64 && node != goods.end && !node->isEnd; ++depth) {
        if (node->good == good) {
            *info = node->info;
            return true;
        }
        node = good < node->good ? node->smaller : node->greater;
    }
    return false;
}

}  // namespace tv::live