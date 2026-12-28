// Stand-in for the game's common.dll: the one flag of it that the stand-in server.dll asks for.
// Like the game's it starts out true, so it is also true at the main menu.

__declspec(dllexport) bool __cdecl SinglePlayer();
__declspec(dllexport) void __cdecl SetMultiPlayer(bool multiPlayer);

namespace {
bool g_singlePlayer = true;
}

bool __cdecl SinglePlayer()
{
    return g_singlePlayer;
}

void __cdecl SetMultiPlayer(bool multiPlayer)
{
    g_singlePlayer = !multiPlayer;
}
