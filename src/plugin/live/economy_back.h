// What the economy's writer has in the running game, and the way back from it.
//
// A price that was set is in the game until the program ends, and the one thing that must never happen is that one of them is there
// in a game with other players. So the way back has to work when nothing else of the plugin does, after a fault in the plugin's own
// code too. It is kept apart from the writer, and as small as it can be:
//   - What was set is written down before it is set, in one piece of memory that is there from the start and never grows (PriceBook).
//   - Going back needs that and common.dll's functions. It asks nothing of the writer, its list or the heap, and each call into the
//     game is guarded by itself.
//
// THE RULE for when a price is put back, whatever the reason. The first of these that is so decides:
//   1. In a game with other players, or when the game cannot be asked whether it is one: all of them in that very frame.
//   2. In a single-player game without a pilot, which is the main menu or a game being loaded: the same. No trader is there to be
//      minded, and whoever is loaded next finds the game's own prices.
//   3. With a pilot in it: a few in each frame, and never those of the base the pilot is docked at. Its trader copied his prices when
//      the pilot came in and goes on asking those, so what is in the game there stays what he asks until the pilot has left him.
#pragma once

#include <cstdint>

#include "economy_api.h"
#include "game_api.h"

namespace tv::live {

// One price that is, or once was, not the game's own.
struct BookedPrice {
    uint32_t base = 0;        // both 0: nothing has ever been written down here
    uint32_t good = 0;
    MarketGoodInfo before{};  // the whole record as the game had it
    float ownPrice = 0.0f;    // of the good, which the game's function multiplies
    int now = 0;              // what was set
    unsigned pass = 0;        // the writer's: the last list that asked for it
    bool ours = false;        // it is in the game
    bool doubtful = false;    // setting it went wrong: what is there now is not known
    bool stuck = false;       // putting it back was tried and went wrong
};

struct PriceBook {
    static constexpr int kPlaces = 8192;       // a power of two
    static constexpr int kMost = kPlaces / 2;  // written down at the most. HD Edition 0.7.1 has 1,994 prices of commodities [M]

    BookedPrice* Find(uint32_t base, uint32_t good);        // null if it was never set
    const BookedPrice* Find(uint32_t base, uint32_t good) const;
    int InForce(uint32_t base, uint32_t good) const;        // what was set and read back; 0: the game's own is in force, or it is not known (stuck)
    BookedPrice* Take(uint32_t base, uint32_t good);        // the same, or a new one; null if the book is full
    void Mark(BookedPrice* price, bool ours);
    void Clear();                                           // common.dll has gone, and they with it

    BookedPrice places[kPlaces];
    int used = 0;
    int ours = 0;              // how many are in the game. After a fault on the way it may be too high, and never too low
    uint32_t pilotAt = 0;      // the base the pilot was docked at when the game was last asked; 0: at none
    bool triedOnline = false;  // in this game with other players those that are stuck have been tried once more
};

// A call into the game that faulted; `function` is null if none did.
struct CallFault {
    const char* function = nullptr;
    Fault fault;
};

// Where the game keeps the good at the base, and what it has there. False only on a fault.
bool FindRecord(const EconomyApi& api, uint32_t base, uint32_t good, BaseData** data, MarketGoodInfo* there, bool* found, CallFault* fault);
// Has the game make the record anew, with that price in whole credits, and looks at what came of it.
struct Written {
    enum class How { Right, Fault, NoSuchPrice, Gone, OtherPrice, MoreThanThePrice };
    How how = How::Right;
    float there = 0.0f;  // OtherPrice
};
Written WriteRecord(const EconomyApi& api, BaseData* data, uint32_t base, const MarketGoodInfo& wanted, float ownPrice, CallFault* fault);
bool MultiplierFor(float price, float ownPrice, float* multiplier);

// Puts the game's own record back. After Yes and NotOurs it is not ours any more; after No it is stuck.
enum class CameBack { Yes, NotOurs, No };
CameBack PutBack(const EconomyApi& api, PriceBook* book, BookedPrice* price, CallFault* fault);

double Milliseconds();

// How it stands after a step back.
struct BackStep {
    int back = 0;        // put back in this step
    int waiting = 0;     // still in the game: those of the base the pilot is docked at, and those the step did not get to
    int stuck = 0;       // still in the game: they could not be put back
    CallFault fault;     // the first one of this step
};

// One step after another, one per frame on the thread the game draws on, for whoever wants everything put back.
class WayBack {
public:
    WayBack(PriceBook* book, void (*line)(const char* text)) : book_(book), line_(line) {}
    BackStep Step(int most, double milliseconds);

private:
    PriceBook* book_;
    void (*line_)(const char* text);
    int at_ = 0;            // in the book
    int back_ = 0;          // since that was last said
    int saidWaiting_ = 0;
    int saidStuck_ = 0;
};

}  // namespace tv::live
