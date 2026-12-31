// The parts of the plugin that its data readers lean on, for testing those readers on their own:
// the log, and where the index and the lore are kept. (Inside the plugin that is log.cpp and
// game_data.cpp, which need the game.)
#pragma once

#include <string>
#include <vector>

#include "fldata/index.h"
#include "fldata/lore.h"
#include "plugin/data/kept_pick.h"

namespace stand_ins {

std::vector<std::string>& Logged();  // every line since it was last cleared
// What the readers find as the game's data. Either may be null: not read yet.
void SetData(const fl::Index* index, const fl::Lore* lore);

// In place of the file with what is picked: what the pages find there (null: not looked for yet), and all they have had written.
std::shared_ptr<const tv::data::KeptPick>& KeptPick();
std::vector<tv::data::KeptPick>& PicksStored();

// Whether a logged line begins that way.
bool LoggedLine(const char* beginning);

// As long as one of these is there, no memory is left for this thread: every `new` of this program throws std::bad_alloc. The stand-ins for the
// game's DLLs have a heap of their own, and the log goes on, as the plugin's own needs none for a line.
class NoMemory {
public:
    NoMemory();
    ~NoMemory();
    NoMemory(const NoMemory&) = delete;
    NoMemory& operator=(const NoMemory&) = delete;
};

}  // namespace stand_ins
