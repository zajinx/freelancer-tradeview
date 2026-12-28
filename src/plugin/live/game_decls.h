// The game's own functions the probe calls, declared so that the compiler makes from each one the
// very name server.dll exports it under. Such a name holds the calling convention, the result and
// every parameter, so a function found by its name has exactly the shape written here.
//
// The declarations were written from the names alone (server.dll's export table through undname);
// game_api.cpp has the list. The plugin only takes their types: nothing here is linked against.
// The stand-in server.dll of the tests (tests/host/fake_game) defines the same functions and
// exports them, and that is what shows that these declarations and the names belong together.
//
// "player" is always the number the server knows a player by; results are 0 for "done".
#pragma once

#ifndef TV_GAME_API
#define TV_GAME_API
#endif

namespace pub {

// Handed to EnumerateCargo, which calls it once for every stack in the hold. The one thing here
// that no exported name describes. Its shape was read from the code of EnumerateCargo in the
// game's server.dll file: it calls the first entry of the object's function table with the object
// in ecx, three parameters on the stack that the callee removes, and no use of a result.
struct CargoEnumerator {
    virtual void Stack(unsigned int const& good, int count, unsigned short slot) = 0;
};

TV_GAME_API bool __cdecl SinglePlayer();

namespace Player {
TV_GAME_API int __cdecl GetSystem(unsigned int const& player, unsigned int& system);
TV_GAME_API int __cdecl GetBase(unsigned int const& player, unsigned int& base);
TV_GAME_API int __cdecl GetShip(unsigned int const& player, unsigned int& objectInSpace);
TV_GAME_API int __cdecl GetShipID(unsigned int const& player, unsigned int& shipArchetype);
TV_GAME_API int __cdecl InspectCash(unsigned int const& player, int& credits);
TV_GAME_API int __cdecl GetRank(unsigned int const& player, int& level);
TV_GAME_API int __cdecl GetRelativeHealth(unsigned int const& player, float& hull);
TV_GAME_API int __cdecl GetNumKills(unsigned int const& player, int& kills);
TV_GAME_API int __cdecl GetNumMissionSuccesses(unsigned int const& player, int& missions);
TV_GAME_API int __cdecl GetNumMissionFailures(unsigned int const& player, int& missions);
TV_GAME_API int __cdecl GetMsnID(unsigned int player, unsigned int& mission);
TV_GAME_API int __cdecl GetRep(unsigned int const& player, int& standing);
TV_GAME_API int __cdecl EnumerateCargo(unsigned int const& player, CargoEnumerator& visitor);
}  // namespace Player

namespace Reputation {
TV_GAME_API int __cdecl GetReputationGroup(unsigned int& group, char const* nickname);
TV_GAME_API int __cdecl GetGroupFeelingsTowards(int const& standing, unsigned int const& group, float& feeling);
}  // namespace Reputation

namespace Market {
TV_GAME_API int __cdecl GetCommoditiesForSale(unsigned int base, unsigned int* const goods, int* count);
TV_GAME_API int __cdecl GetPrice(unsigned int base, unsigned int good, float& price);
}  // namespace Market

}  // namespace pub
