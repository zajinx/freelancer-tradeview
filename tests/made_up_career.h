// Years of flying that nobody has flown: as many saves as a test asks for, of a pilot who trades,
// fights, takes missions, explores, now and then loads an older save, and may begin a new game.
//
// The sizes are what a save has after some hours of flying: 55 factions, 27 things fitted, 66 lines of the game's
// log, 38 locked gates. The map grows faster than the real one, to 8,000 things on it.
#pragma once

#include <functional>
#include <vector>

#include "fldata/index.h"
#include "fldata/snapshot.h"

struct CareerPlan {
    int saves = 100;
    unsigned seed = 1;
    int goesBackEvery = 40;  // one flight in so many begins from an older save; 0: never
    int newGameEvery = 0;    // one flight in so many is the first of a new game, or goes on with the old; 0: never
};

// In the order they were made. Each can follow the one it was flown from (fl::CanFollow), and has bases,
// goods, ships and factions of that install.
std::vector<fl::Snapshot> MakeUpCareer(const fl::Index& index, const CareerPlan& plan);
// The same one after the other, for more of them than fit into memory.
void TellCareer(const fl::Index& index, const CareerPlan& plan, const std::function<void(const fl::Snapshot&)>& each);
