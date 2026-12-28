// Finds the game's exported functions by name, and calls them so that a fault stays inside.
#pragma once

#include <windows.h>

#include "game_decls.h"

namespace tv::live {

struct Api {
    decltype(&pub::SinglePlayer) singlePlayer = nullptr;
    decltype(&pub::Player::GetSystem) getSystem = nullptr;
    decltype(&pub::Player::GetBase) getBase = nullptr;
    decltype(&pub::Player::GetShip) getShip = nullptr;
    decltype(&pub::Player::GetShipID) getShipId = nullptr;
    decltype(&pub::Player::InspectCash) inspectCash = nullptr;
    decltype(&pub::Player::GetRank) getRank = nullptr;
    decltype(&pub::Player::GetRelativeHealth) getRelativeHealth = nullptr;
    decltype(&pub::Player::GetNumKills) getNumKills = nullptr;
    decltype(&pub::Player::GetNumMissionSuccesses) getNumMissionSuccesses = nullptr;
    decltype(&pub::Player::GetNumMissionFailures) getNumMissionFailures = nullptr;
    decltype(&pub::Player::GetMsnID) getMsnId = nullptr;
    decltype(&pub::Player::GetRep) getRep = nullptr;
    decltype(&pub::Player::EnumerateCargo) enumerateCargo = nullptr;
    decltype(&pub::Reputation::GetReputationGroup) getReputationGroup = nullptr;
    decltype(&pub::Reputation::GetGroupFeelingsTowards) getGroupFeelingsTowards = nullptr;
    decltype(&pub::Market::GetCommoditiesForSale) getCommoditiesForSale = nullptr;
    decltype(&pub::Market::GetPrice) getPrice = nullptr;
};

// One line of the table in game_api.cpp.
struct Function {
    const char* exportName;                 // as server.dll exports it
    const char* signature;                  // what undname makes of that name, for a reader to check
    void (*keep)(Api* api, FARPROC found);  // puts it where it belongs, under its own type
};
extern const Function kFunctions[];
extern const int kFunctionCount;

// Looks up every function of the table in a module that is loaded already. Returns null if all
// are there, otherwise the name of the first that is not.
const char* FindFunctions(HMODULE server, Api* api);

// What went wrong in a call.
struct Fault {
    DWORD code = 0;
    const void* address = nullptr;
};

int NoteFault(const EXCEPTION_POINTERS* info, Fault* fault);
void TidyAfterFault(const Fault& fault);

// Makes one call. False if it faulted; what it was doing is then abandoned and `fault` says what
// happened. `call` must own nothing that needs a destructor: a fault does not run them.
template <class Call>
bool Guarded(const Call& call, Fault* fault)
{
    __try {
        call();
        return true;
    } __except (NoteFault(GetExceptionInformation(), fault)) {
        TidyAfterFault(*fault);
        return false;
    }
}

}  // namespace tv::live
