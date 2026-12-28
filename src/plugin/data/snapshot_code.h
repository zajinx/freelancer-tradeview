// A snapshot of a save game as bytes, the way the plugin's own memory keeps it (remembered.h), and
// the difference between two of those.
//
// The game's saves are long because of what only ever grows: the map, the places visited, the log.
// From one save to the next little of that changes, so of a save that follows another only the
// difference has to be kept: a few hundred bytes in place of twenty thousand.
#pragma once

#include <cstdint>
#include <string>
#include <string_view>

#include "fldata/snapshot.h"

namespace tv::data {

// Everything the snapshot says, but for what the database has columns of its own for (see `save` in
// remembered.cpp): file, content, savedAt, written, gameSeconds, and of the pilot name, system, base, money,
// rank, title, description, missionNum and secondsPlayed. The same snapshot always gives the same bytes.
std::string Pack(const fl::Snapshot& save);
// Fills in what Pack took, and leaves the rest of *save alone. False if the bytes are none of Pack's.
bool Unpack(std::string_view bytes, fl::Snapshot* save);

// What has to be done to `from` to get `to`. Any bytes will do; `from` may be empty.
std::string Difference(std::string_view from, std::string_view to);
// Does it. False if the difference does not go with `from`.
bool Rebuild(std::string_view from, std::string_view difference, std::string* to);

// A number that is another one when anything in the bytes is: SQLite does not notice a flipped bit
// in the middle of what it stores.
uint32_t Checksum(std::string_view bytes);

}  // namespace tv::data
