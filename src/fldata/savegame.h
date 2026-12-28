// What a save game says about where the player has been.
//
// Freelancer keeps single-player saves as INI text in <Documents>\My Games\<folder>\Accts\SinglePlayer.
// Among much else, the [mPlayer] section lists the systems entered (sys_visited), the bases
// landed on (base_visited) and the jump holes found (holes_visited), each as the hash of the
// object's nickname. FLHDE writes the files as plain text; the original game scrambles them
// behind a four-byte "FLS1" mark. Both are read here. Nothing is ever written.
#pragma once

#include <cstdint>
#include <filesystem>
#include <string>
#include <string_view>
#include <unordered_set>

#include "universe.h"

namespace fl {

// A file's name or a whole path as UTF-8, for the window and the log. Never throws, which
// path::u8string() does: Windows allows names that are no valid text, and what is none in them
// comes out as the replacement mark (U+FFFD).
std::string PathText(const std::filesystem::path& path);

struct Visited {
    std::unordered_set<uint32_t> systems;  // systems entered
    std::unordered_set<uint32_t> bases;    // bases landed on
    std::unordered_set<uint32_t> holes;    // jump holes found (the object on the side it was found from)
};

// The text of a save file, whichever way it was written.
std::string DecodeSave(std::string bytes);

// False if the text is not a save game (it has no [mPlayer] section).
bool ParseVisited(std::string_view saveText, Visited* out, std::string* error);

// Reads the file in one go, without keeping it from being written, renamed or deleted meanwhile.
bool LoadVisited(const std::filesystem::path& file, Visited* out, std::string* error);

// Where the game keeps its single-player saves. `documents` is the user's Documents folder.
// Follows EXE\flplusplus.ini where FLHDE has one (save_folder_name, save_in_directory).
std::filesystem::path SaveFolder(const std::filesystem::path& exeDir, const std::filesystem::path& documents);

struct SaveFile {
    std::filesystem::path path;
    std::filesystem::file_time_type written;
    uintmax_t size = 0;
};

// The save in the folder that was written last. Restart.fl is not counted: it is what a new game
// starts from, and the game rewrites it at times that say nothing about the game being played.
// False if the folder has no save.
bool NewestSave(const std::filesystem::path& folder, SaveFile* out);

// The parts of a universe the save's player has been to:
//   a base     if it was landed on;
//   a system   if it was entered, or a base in it was landed on;
//   a jump     if both its systems are known and, for a jump hole, it was found from either side.
Known MakeKnown(const Universe& universe, const Visited& visited);

}  // namespace fl
