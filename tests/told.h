// A snapshot and a history told in full, as text, so that two of them can be compared to the last
// detail and a difference can be read.
#pragma once

#include <string>

#include "fldata/snapshot.h"
#include "plugin/data/memory.h"

std::string Told(const fl::Snapshot& save);
// One line for each moment, flight, event and so on. Leaves version, source and problems out.
std::string Told(const tv::data::History& history);

// Where the two part, a line of each; empty if they are the same.
std::string FirstDifference(const std::string& a, const std::string& b);
