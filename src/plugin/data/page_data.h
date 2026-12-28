// What the Reputation and the Black Market page need out of the game's files: the reputation rules, who
// patrols where, and which rumours name a good that the law scans for. Read once, on the background
// thread, after everything the other tabs show, and kept for the session.
#pragma once

#include <vector>

#include "fldata/contraband.h"
#include "fldata/exposure.h"
#include "fldata/reprules.h"

namespace tv::data {

// Each is null until it has been read, and never again after that. What could not be read is there
// all the same, with nothing in it but as many entries as the index has factions, systems, bases and
// connections, so that the library can be asked with it.
const fl::RepRules* GetRepRules();
const fl::PatrolMap* GetPatrols();
const std::vector<fl::Mention>* GetMentions();  // of every good that is outlawed anywhere

// --- for the background thread, and for the tests ------------------------------------------------------

// Reads all three, one after the other, each on its own: what goes wrong with one leaves the others
// alone. `guarded` runs a piece of work and catches whatever that does. Needs the index and the lore.
void ReadPageData(void (*guarded)(void (*work)(), const char* what));

// Only the second half of that, for a thread that reads no more: puts a stand-in where nothing has been read.
void StandInForPageData(void (*guarded)(void (*work)(), const char* what));

// What stands in for rules, or patrols, that could not be read. Its warnings say so in one sentence.
// Without patrols no smuggling way is found at all, rather than one that is called quiet.
fl::RepRules NoRepRules(const fl::Index& index);
fl::PatrolMap NoPatrols(const fl::Index& index);

}  // namespace tv::data
