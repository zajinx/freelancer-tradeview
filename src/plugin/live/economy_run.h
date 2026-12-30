// The economy's writer inside the plugin: with economy = on in the ini, the prices the living market made
// (data/economy.h) are set in the running single-player game (economy_writer.h), and the Market page is told what came
// of it. With anything else nothing here does anything: the game's DLLs are not even looked for.
#pragma once

#include <memory>

#include "data/economy.h"
#include "economy_writer.h"

namespace tv::live {

// THE ONE PLACE THE PRICES COME FROM. The list for the save that was read last, a new object whenever it changes, null
// while there is none. Called on the drawing thread, so it only hands over what is there already.
//
// With test_economy_factor in the ini it is another list: the same factor for every commodity at every base.
std::shared_ptr<const EconomyPrices> EconomyPricesForTheGame();

// What the page is told of the writer. `test`: its list is that of test_economy_factor.
data::PricesSet ForThePage(const EconomyStatus& status, bool test);

// Once per frame, on the thread the game draws on. `overlayIsOff`: the overlay was switched off after a
// fault; what the writer changed is then put back. After a fault in here nothing is set any more, and what was is put back
// by code that has no part in the rest (economy_back.h).
void EconomyFrame(bool overlayIsOff);

// For the tests: as if the game had just been started. Nothing is put back.
void EconomyAsAtTheStart();

}  // namespace tv::live
