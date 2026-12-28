#include "game_api.h"

#include <malloc.h>  // _resetstkoflw
#include <type_traits>

namespace tv::live {
namespace {

// Gives a found address the type of the slot it goes into.
template <auto Slot>
void Keep(Api* api, FARPROC found)
{
    using Pointer = std::remove_reference_t<decltype(api->*Slot)>;
    api->*Slot = reinterpret_cast<Pointer>(found);
}

}  // namespace

// The name, then what undname.exe prints for it. Both can be checked by hand:
//   undname "?GetSystem@Player@pub@@YAHABIAAI@Z"
// The unit tests do the same with Windows' own UnDecorateSymbolName, and find every one of these
// names in a DLL compiled from the declarations in game_decls.h.
const Function kFunctions[] = {
    {"?SinglePlayer@pub@@YA_NXZ",
     "bool __cdecl pub::SinglePlayer(void)", &Keep<&Api::singlePlayer>},
    {"?GetSystem@Player@pub@@YAHABIAAI@Z",
     "int __cdecl pub::Player::GetSystem(unsigned int const &,unsigned int &)", &Keep<&Api::getSystem>},
    {"?GetBase@Player@pub@@YAHABIAAI@Z",
     "int __cdecl pub::Player::GetBase(unsigned int const &,unsigned int &)", &Keep<&Api::getBase>},
    {"?GetShip@Player@pub@@YAHABIAAI@Z",
     "int __cdecl pub::Player::GetShip(unsigned int const &,unsigned int &)", &Keep<&Api::getShip>},
    {"?GetShipID@Player@pub@@YAHABIAAI@Z",
     "int __cdecl pub::Player::GetShipID(unsigned int const &,unsigned int &)", &Keep<&Api::getShipId>},
    {"?InspectCash@Player@pub@@YAHABIAAH@Z",
     "int __cdecl pub::Player::InspectCash(unsigned int const &,int &)", &Keep<&Api::inspectCash>},
    {"?GetRank@Player@pub@@YAHABIAAH@Z",
     "int __cdecl pub::Player::GetRank(unsigned int const &,int &)", &Keep<&Api::getRank>},
    {"?GetRelativeHealth@Player@pub@@YAHABIAAM@Z",
     "int __cdecl pub::Player::GetRelativeHealth(unsigned int const &,float &)", &Keep<&Api::getRelativeHealth>},
    {"?GetNumKills@Player@pub@@YAHABIAAH@Z",
     "int __cdecl pub::Player::GetNumKills(unsigned int const &,int &)", &Keep<&Api::getNumKills>},
    {"?GetNumMissionSuccesses@Player@pub@@YAHABIAAH@Z",
     "int __cdecl pub::Player::GetNumMissionSuccesses(unsigned int const &,int &)", &Keep<&Api::getNumMissionSuccesses>},
    {"?GetNumMissionFailures@Player@pub@@YAHABIAAH@Z",
     "int __cdecl pub::Player::GetNumMissionFailures(unsigned int const &,int &)", &Keep<&Api::getNumMissionFailures>},
    {"?GetMsnID@Player@pub@@YAHIAAI@Z",
     "int __cdecl pub::Player::GetMsnID(unsigned int,unsigned int &)", &Keep<&Api::getMsnId>},
    {"?GetRep@Player@pub@@YAHABIAAH@Z",
     "int __cdecl pub::Player::GetRep(unsigned int const &,int &)", &Keep<&Api::getRep>},
    {"?EnumerateCargo@Player@pub@@YAHABIAAUCargoEnumerator@2@@Z",
     "int __cdecl pub::Player::EnumerateCargo(unsigned int const &,struct pub::CargoEnumerator &)", &Keep<&Api::enumerateCargo>},
    {"?GetReputationGroup@Reputation@pub@@YAHAAIPBD@Z",
     "int __cdecl pub::Reputation::GetReputationGroup(unsigned int &,char const *)", &Keep<&Api::getReputationGroup>},
    {"?GetGroupFeelingsTowards@Reputation@pub@@YAHABHABIAAM@Z",
     "int __cdecl pub::Reputation::GetGroupFeelingsTowards(int const &,unsigned int const &,float &)",
     &Keep<&Api::getGroupFeelingsTowards>},
    {"?GetCommoditiesForSale@Market@pub@@YAHIQAIPAH@Z",
     "int __cdecl pub::Market::GetCommoditiesForSale(unsigned int,unsigned int * const,int *)", &Keep<&Api::getCommoditiesForSale>},
    {"?GetPrice@Market@pub@@YAHIIAAM@Z",
     "int __cdecl pub::Market::GetPrice(unsigned int,unsigned int,float &)", &Keep<&Api::getPrice>},
};
const int kFunctionCount = static_cast<int>(sizeof(kFunctions) / sizeof(kFunctions[0]));

const char* FindFunctions(HMODULE server, Api* api)
{
    for (const Function& function : kFunctions) {
        const FARPROC found = GetProcAddress(server, function.exportName);
        if (found == nullptr)
            return function.exportName;
        function.keep(api, found);
    }
    return nullptr;
}

int NoteFault(const EXCEPTION_POINTERS* info, Fault* fault)
{
    fault->code = info->ExceptionRecord->ExceptionCode;
    fault->address = info->ExceptionRecord->ExceptionAddress;
    return EXCEPTION_EXECUTE_HANDLER;
}

void TidyAfterFault(const Fault& fault)
{
    // The page at the end of the stack that reports the stack running out works once; without
    // this the next time would end the process.
    if (fault.code == EXCEPTION_STACK_OVERFLOW)
        _resetstkoflw();
}

}  // namespace tv::live
