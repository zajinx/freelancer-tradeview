// The living market of the career being played (fldata/economy.h), worked out on the background thread whenever the
// history has been, and handed out finished: an Economy never changes once it is there.
//
// It needs the plugin's memory of the saves (remember.h). The save folder alone does not tell enough: the game writes over its one automatic
// save each time a ship leaves a base, so most trades would be missing, and once the oldest save is written over, the career would have
// another seed and with it other shortages and gluts (fl::CareerSeed). So with remember = off, and as long as the memory cannot be used,
// there is no living market: nothing is worked out, and no price is set.
//
// The settings say what is done with it: economy = off works nothing out, preview shows it, on has the running game
// charge its prices as well. The last part of this file is where the writer (live/economy_run.h) takes them from and where it
// tells what came of it. It is worked out whichever modules are aboard: what the game charges does not hang on whether
// the pilot's computer can show it.
#pragma once

#include <cstdint>
#include <memory>
#include <string>
#include <vector>

#include "config.h"
#include "fldata/economy.h"

namespace tv::data {

struct Economy {
    int version = 0;  // goes up each time it has been worked out again
    EconomyMode mode = EconomyMode::Off;
    bool failed = false;     // it could not be worked out; the log says why
    // The history is made without the memory. `whyNoMemory` is History::withoutMemory: what is wrong with it, a sentence or two for the
    // player; empty if it is switched off.
    bool noMemory = false;
    std::string whyNoMemory;
    bool haveSave = false;   // there is a save to go by; without one, without the memory, and with `off`, `market` is empty
    fl::EconomyNow market;
};

// Null until the history has been there for the first time.
std::shared_ptr<const Economy> GetEconomy();

// --- for the background thread, and for the tests ------------------------------------------------------

// Works it out from the history that is there now (GetHistory) and publishes it; does nothing if that is the one it was
// last made of. The index has to stay where it is.
void WorkOutEconomy(const fl::Index& index);
// After that has failed: if there is none at all yet, one that says so takes its place.
void StandInForEconomy();

// --- between the model and the running game ------------------------------------------------------------
//
// What sets prices in the running game (live/economy_run.h) asks PricesToSet() for them, from any thread, and tells
// with TellPricesSet() what came of it, for the Market page.
//
//   - PricesToSet() is null as long as nothing may be set: with economy = off or preview, before a save has been read, and without the
//     memory of the saves. That can change while the game runs: what was set has to be put back then.
//   - It lists every price that is not the one in the game's files. One that was set before and is not listed any more has to be
//     put back to that (Index::PriceAt).
//   - No base is in it with a good that it has for sale: such a price never moves (fldata/economy.h). The writer refuses one as well, by what
//     the running game says of the good (EconomyWriter::SetOne).
//   - The prices are those of the career whose newest save was read last, as of that save. A game that is loaded from an older save is not
//     told apart here before it has made a save of its own.
//   - `version` only ever goes up, and it does each time the list is made again: for every save the game makes, also if every price
//     comes out as before, one to three seconds after the save is written (one that cannot be read gives none, and two written
//     within that time give one between them). So after a game has been loaded, another version than the one that was there then means
//     that this game has saved, with one exception: a save of the game before, written so shortly before the load that the pilot is back within
//     those seconds. The game makes such a save when it is left at a base. The writer lets a list pass that comes so soon
//     (EconomyWriter::kSaveToListMs). Without a save the version goes up only when the save folder
//     changes by other hands (a save is copied into it, or the newest is deleted) and when the memory can be used again.
//     The first list of a session comes when the game's data has been read, which can be after a game was loaded.
struct PricesForTheGame {
    struct Price {
        int base = -1;            // Universe::bases
        int good = -1;            // GoodsData::goods
        uint32_t baseId = 0;      // the hashes of their nicknames (fl::CreateId), which the game knows them by
        uint32_t goodId = 0;
        double filePrice = 0.0;   // what the game charges by its files: whole credits
        double price = 0.0;       // what to charge: fl::MovedPrice, whole credits, at least 1
        double factor = 1.0;      // `price` before it was cut to whole credits, as a part of `filePrice`
    };
    int version = 0;
    std::vector<Price> prices;    // by base, then good
};
std::shared_ptr<const PricesForTheGame> PricesToSet();

// How far the writer is. The page has the words for it; why something failed is in the log.
struct PricesSet {
    enum class State {
        Working,      // they are being set, a few in each frame
        Done,         // all that can be set are
        Docked,       // all are but those of the base the pilot is at (`later`): its trader keeps his prices until the pilot has left
        NotSaved,     // no save of the game that was loaded has counted yet, and until one does it charges its own prices. It may have made one,
                      // too soon after the game before (EconomyWriter::kSaveToListMs)
        NoPilot,      // no game is being played
        Multiplayer,  // where nothing is ever set
        Waiting,      // for something else, which comes by itself
        Failed,       // switched off until the game is started again
    };
    State state = State::Waiting;
    int version = 0;    // PricesForTheGame::version of the list; 0 for that of a test
    int set = 0;        // prices in the running game that are not its own at this moment, each read back. Failed, and Waiting: they are still to
                        // be put back, those of the base the pilot is at once that has been left
    int leftAlone = 0;  // of the list: could not be set, so there the game's own price is in force
    int later = 0;      // Docked: of the list, at the base the pilot is at
    int stuck = 0;      // Failed: were set and could not be put back; they are there until the game is closed
    bool test = false;  // the list is that of test_economy_factor, not the economy's
};
void TellPricesSet(const PricesSet& came);
std::shared_ptr<const PricesSet> GetPricesSet();  // null: nothing has been told yet

}  // namespace tv::data
