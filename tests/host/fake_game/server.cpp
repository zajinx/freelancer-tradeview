// Stand-in for the game's server.dll (see fake_game.h). The functions are defined from the same
// declarations the probe takes its types from, so this DLL exports them under the names the
// compiler makes of those; the probe looks for the names in its own table. Finding them here
// therefore shows that table and declarations agree, and comparing this DLL's export list with
// the real one's shows that both are the game's.
//
// Built a second time with TV_WITHOUT_INSPECTCASH, where one function is missing.

#include "fake_game.h"

#include <cstring>

#define TV_GAME_API __declspec(dllexport)
#include "live/game_decls.h"

__declspec(dllimport) bool __cdecl SinglePlayer();  // from common.dll, as in the game

namespace {

const unsigned kPilot = 1;
const int kNoSuchPlayer = -2;
const int kNotAllowed = -4;

FakeGame g_game = {};

void Bad(const char* function)
{
    if (g_game.badCalls++ == 0)
        strcpy_s(g_game.firstBadCall, function);
}

// Every function comes through here first.
void Asked(const char* function)
{
    ++g_game.calls;
    g_game.lastThread = GetCurrentThreadId();
    if (strcmp(function, g_game.faultIn) == 0) {
        const volatile int* nowhere = nullptr;
        g_game.calls += *nowhere;
    }
}

// Answers a question about the pilot; anyone else is not known, and neither is the pilot while
// there is none (`otherwise` is then left in the result, as the game's functions do).
template <class T>
int Answer(const char* function, unsigned player, T& result, T value, T otherwise)
{
    Asked(function);
    if (player != kPilot)
        Bad(function);
    const bool known = player == kPilot && g_game.pilotThere;
    result = known ? value : otherwise;
    return known ? 0 : kNoSuchPlayer;
}

bool IsABase(unsigned base)
{
    for (int i = 0; i < g_game.offerCount; ++i) {
        if (g_game.offers[i].base == base)
            return true;
    }
    return base != 0 && base == g_game.base;
}

}  // namespace

extern "C" __declspec(dllexport) FakeGame* __cdecl FakeGameState()
{
    return &g_game;
}

namespace pub {

bool __cdecl SinglePlayer()
{
    Asked("SinglePlayer");
    ++g_game.singlePlayerCalls;
    return ::SinglePlayer();
}

namespace Player {

int __cdecl GetSystem(unsigned int const& player, unsigned int& system)
{
    // Unlike the others, it leaves the result alone when it does not know the player.
    return Answer("GetSystem", player, system, g_game.system, system);
}

int __cdecl GetBase(unsigned int const& player, unsigned int& base)
{
    return Answer("GetBase", player, base, g_game.base, base);
}

int __cdecl GetShip(unsigned int const& player, unsigned int& objectInSpace)
{
    return Answer("GetShip", player, objectInSpace, g_game.objectInSpace, objectInSpace);
}

int __cdecl GetShipID(unsigned int const& player, unsigned int& shipArchetype)
{
    return Answer("GetShipID", player, shipArchetype, g_game.shipArchetype, shipArchetype);
}

#ifndef TV_WITHOUT_INSPECTCASH
int __cdecl InspectCash(unsigned int const& player, int& credits)
{
    return Answer("InspectCash", player, credits, g_game.credits, 0);
}
#endif

int __cdecl GetRank(unsigned int const& player, int& level)
{
    return Answer("GetRank", player, level, g_game.level, 0);
}

int __cdecl GetRelativeHealth(unsigned int const& player, float& hull)
{
    return Answer("GetRelativeHealth", player, hull, g_game.hull, -1.0f);
}

int __cdecl GetNumKills(unsigned int const& player, int& kills)
{
    return Answer("GetNumKills", player, kills, g_game.kills, -1);
}

int __cdecl GetNumMissionSuccesses(unsigned int const& player, int& missions)
{
    return Answer("GetNumMissionSuccesses", player, missions, g_game.missionsDone, -1);
}

int __cdecl GetNumMissionFailures(unsigned int const& player, int& missions)
{
    return Answer("GetNumMissionFailures", player, missions, g_game.missionsFailed, -1);
}

int __cdecl GetMsnID(unsigned int player, unsigned int& mission)
{
    Answer("GetMsnID", player, mission, g_game.mission, mission);
    return 0;  // always, also for a player it does not know
}

int __cdecl GetRep(unsigned int const& player, int& standing)
{
    return Answer("GetRep", player, standing, g_game.standing, -1);
}

int __cdecl EnumerateCargo(unsigned int const& player, CargoEnumerator& visitor)
{
    ++g_game.cargoCalls;
    int stacks = 0;
    const int result = Answer("EnumerateCargo", player, stacks, g_game.stacks, 0);
    for (int i = 0; i < stacks || g_game.endlessHold; ++i) {
        const FakeGame::Stack& stack = g_game.hold[i % 16];
        const unsigned good = stack.good;
        visitor.Stack(good, stack.count, stack.slot);
    }
    return result;
}

}  // namespace Player

namespace Reputation {

int __cdecl GetReputationGroup(unsigned int& group, char const* nickname)
{
    Asked("GetReputationGroup");
    if (nickname == nullptr || strlen(nickname) > 15) {
        Bad("GetReputationGroup");
        return kNotAllowed;
    }
    for (int i = 0; i < g_game.feelingCount; ++i) {
        if (strcmp(g_game.feelings[i].faction, nickname) == 0) {
            group = g_game.feelings[i].group;
            return 0;
        }
    }
    group = 0xFFFFFFFF;
    return kNoSuchPlayer;
}

int __cdecl GetGroupFeelingsTowards(int const& standing, unsigned int const& group, float& feeling)
{
    Asked("GetGroupFeelingsTowards");
    feeling = 0.0f;
    if (standing != g_game.standing)
        Bad("GetGroupFeelingsTowards");
    for (int i = 0; i < g_game.feelingCount; ++i) {
        if (g_game.feelings[i].group == group) {
            feeling = g_game.feelings[i].value;
            return 0;
        }
    }
    Bad("GetGroupFeelingsTowards");
    return 0;
}

}  // namespace Reputation

namespace Market {

int __cdecl GetCommoditiesForSale(unsigned int base, unsigned int* const goods, int* count)
{
    Asked("GetCommoditiesForSale");
    if (!IsABase(base)) {
        Bad("GetCommoditiesForSale");
        return kNotAllowed;
    }
    const int room = *count;
    int written = 0;
    for (int i = 0; i < g_game.offerCount && written < room; ++i) {
        if (g_game.offers[i].base == base)
            goods[written++] = g_game.offers[i].good;
    }
    *count = written;
    return 0;
}

int __cdecl GetPrice(unsigned int base, unsigned int good, float& price)
{
    Asked("GetPrice");
    for (int i = 0; i < g_game.offerCount; ++i) {
        if (g_game.offers[i].base == base && g_game.offers[i].good == good) {
            price = g_game.offers[i].price;
            return 0;
        }
    }
    Bad("GetPrice");  // the game's own function can fault here
    return kNotAllowed;
}

}  // namespace Market

}  // namespace pub
