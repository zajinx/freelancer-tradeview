// What the stand-in server.dll (server.cpp) answers and what it has been asked, shared with the
// tests that load it. The stand-ins exist so that the live probe can be tested without the game:
// they export functions under the names the game's own server.dll and common.dll use, and nothing
// else of them is like the game.
#pragma once

#include <windows.h>

struct FakeGame {
    // What there is to read. The pilot is player 1, as in the game's single player.
    bool pilotThere;
    unsigned system, base, objectInSpace, shipArchetype;
    int credits, level, kills, missionsDone, missionsFailed;
    float hull;
    unsigned mission;
    int standing;  // the number the pilot's standing goes by

    struct Stack { unsigned good; int count; unsigned short slot; } hold[16];
    int stacks;
    struct Feeling { char faction[16]; unsigned group; float value; } feelings[16];
    int feelingCount;
    struct Offer { unsigned base, good; float price; } offers[32];
    int offerCount;

    // Ways to misbehave.
    char faultIn[32];   // the function of this name reads through a null pointer
    bool endlessHold;   // the list of what is in the hold never ends

    // What was asked.
    int calls;                // all of them
    int singlePlayerCalls;    // SinglePlayer only: one per reading
    int cargoCalls;           // EnumerateCargo only: the last thing a reading asks
    int badCalls;             // calls the real game could take badly: another player, a base or good it does not have
    char firstBadCall[32];
    DWORD lastThread;
};

using FakeGameState_t = FakeGame* (__cdecl*)();  // exported by the stand-in server.dll as "FakeGameState"
