// THE ONE PLACE THAT DECIDES which prices Trade Routes, Stations, Items and Black Market show and reckon with: what the trader asks now.
//
//   - The writer's list is in the game (Done), or all of it but at the base the pilot is docked at (Docked): the prices found in the game.
//     Not the list that would be set: at that base they are those the pilot found there, which its trader goes on asking.
//   - The writer has failed, or has no list any more, and prices are still to be put back (Failed and Waiting, `set` above 0): the same. They
//     are those of the base the pilot is docked at, and go when the pilot does.
//   - The writer is in the middle of a list (Working), or of putting everything back: what held before, until it is through. No page is
//     made of half a list.
//   - Anything else, as in a game that has not saved since it was loaded, and always in a test (test_economy_factor): the prices of the
//     files. So too for a price that is stuck: what became of it is not known, and Market says how many there are.
//
// All of it is the drawing thread's: the writer's step comes first in a frame, then this, then the pages.
#pragma once

#include <cstdint>
#include <functional>
#include <memory>

#include "economy.h"
#include "fldata/index.h"

namespace tv::data {

// Handed out whole, and never changed once it is there: a page takes it once a frame, so it never has some of the one and some of the other.
struct PricesInForce {
    int version = 0;         // goes up each time a price is another; what was reckoned with the one before is to be reckoned anew
    fl::AskedPrices asked;   // empty: the files' prices everywhere
};
std::shared_ptr<const PricesInForce> GetPricesInForce();  // null: the files' prices, as nothing has ever been set or as finding out went wrong

// The price that was set and read back in the running game, by the hashes the game knows the two by; 0 where the game's own is in force.
using PriceInGame = std::function<int(uint32_t base, uint32_t good)>;

// After every step of the writer: how far it says it is, and how to ask it for a price. It is asked for all of them, and only when something
// may have changed.
void DecidePricesInForce(const PricesSet& writer, const PriceInGame& priceInGame);
// When that has failed: the pages go by the prices of the files from here on. Needs no memory.
void GoByTheFiles();

}  // namespace tv::data
