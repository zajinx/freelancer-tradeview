#include "multiplayer.h"

#include "economy_decls.h"  // SinglePlayer of common.dll
#include "game_api.h"

#include "log.h"

#include <windows.h>

namespace tv::live {
namespace {

const unsigned long long kBetweenLooksMs = 250;

bool g_multiplayer = false;
bool g_broken = false;  // the function faulted
unsigned long long g_nextLook = 0;

// The game's exe is linked against common.dll, so in the game it is always there, on a server as well; server.dll, which has a
// function of the same meaning, need not be. Both are looked for each time, which costs next to nothing: so no address is kept
// of a DLL that may have gone. In the overlay test it does go.
bool Ask()
{
    const HMODULE common = GetModuleHandleW(L"common.dll");
    const auto singlePlayer = common != nullptr ? reinterpret_cast<decltype(&::SinglePlayer)>(GetProcAddress(common, "?SinglePlayer@@YA_NXZ")) : nullptr;
    if (singlePlayer == nullptr)
        return false;
    bool single = true;
    Fault fault;
    if (Guarded([&] { single = singlePlayer(); }, &fault))
        return !single;
    g_broken = true;
    char where[160];
    Log("multiplayer: the game is not asked any more in this session: fault 0x%08lX at %s in SinglePlayer", fault.code, DescribeAddress(fault.address, where, sizeof(where)));
    return false;
}

}  // namespace

bool InMultiplayer(unsigned long long now)
{
    if (g_broken || now < g_nextLook)
        return g_multiplayer;
    g_nextLook = now + kBetweenLooksMs;
    const bool multiplayer = Ask();
    if (multiplayer != g_multiplayer && !g_broken)
        Log(multiplayer ? "multiplayer: this is a multiplayer game, and the window says that its pilot is not known here" : "multiplayer: this is a single-player game again");
    return g_multiplayer = multiplayer;
}

void MultiplayerAsAtTheStart()
{
    g_multiplayer = g_broken = false;
    g_nextLook = 0;
}

}  // namespace tv::live
