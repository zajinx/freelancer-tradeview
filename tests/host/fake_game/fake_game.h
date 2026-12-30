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
    unsigned silentBase;  // the server has no object for this base: asked for a price or a stock there it gives -4 and no number

    // What was asked.
    int calls;                // all of them
    int singlePlayerCalls;    // SinglePlayer only: one per reading
    int cargoCalls;           // EnumerateCargo only: the last thing a reading asks
    int badCalls;             // calls the real game could take badly: another player, a base or good it does not have
    char firstBadCall[32];
    DWORD lastThread;

    // The player's own waypoints, as the game's client keeps them: what ReturnBestPath brings takes their place. The game does so
    // a frame later; here it is done at once.
    struct Waypoint { float x, y, z; unsigned object, system; } waypoints[99];
    int waypointCount;
    unsigned lastAskedFor;  // the object the player last asked the game's own "Best Path" for; it gets into the last waypoint
    int pathCalls;          // ReturnBestPath only
    int pathResult;         // what it answers; the game's own always 0
};

using FakeGameState_t = FakeGame* (__cdecl*)();  // exported by the stand-in server.dll as "FakeGameState"

// The stand-in common.dll: what its bases trade is filled in by the test (FakeMarketAdd), and is what the
// stand-in server.dll's GetPrice answers from for any base that is there. A base that is not is answered
// for from FakeGame::offers.
struct FakeMarketGood {  // laid out as the game's
    unsigned good;
    float price;
    int least, stock, type;
    float level, standing;
};
struct FakeMarket {
    // Ways to misbehave.
    char faultIn[32];   // the function of this name reads through a null pointer
    int faultAfter;     // but not the first so many times
    bool notLoaded;     // there is no list of bases
    bool otherLayout;   // a base's table lies otherwise than the plugin expects
    bool setsNothing;   // set_market_good leaves everything as it is
    bool setsOneMore;   // it makes the price one credit more
    bool setsStockToo;  // it changes the stock as well

    // What was asked.
    int calls;              // all but SinglePlayer, which the stand-in server.dll asks as well
    int singlePlayerCalls;
    int setCalls;
    int goodsAdded;         // goods a base was made to trade that it did not
    DWORD lastThread;
};
using FakeMarketState_t = FakeMarket* (__cdecl*)();
using FakeMarketAdd_t = void(__cdecl*)(unsigned base, unsigned good, float ownPrice, float price, int least, int stock, int type, float level,
                                       float standing);
using FakeMarketFind_t = FakeMarketGood* (__cdecl*)(unsigned base, unsigned good);  // null: not traded there

// The trader. In the game he is Freelancer.exe's, and only there: when the pilot comes into a base, by docking or because a game is loaded
// there, it copies what common.dll has of that base, once, some frames after the server knows that the pilot is there. What is changed
// in common.dll after that he does not see.
using FakeTraderCopies_t = void(__cdecl*)(unsigned base);  // 0: the pilot has left the base, and the copy is let go
using FakeTraderAsks_t = float(__cdecl*)(unsigned good);   // -1: he does not trade it, or nobody is at a base
