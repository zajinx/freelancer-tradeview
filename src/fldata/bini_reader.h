#pragma once

#include <cstddef>
#include <string>

#include "ini_reader.h"

namespace fl {

// "BINI" is the compact binary form the original game ships its ini files in. Freelancer: HD
// Edition ships them as text, but an unclean install or another mod may not. The layout
// (little-endian throughout):
//
//   header    "BINI", uint32 version (1), uint32 offset of the string table
//   sections  uint16 name, uint16 entry count, then that many entries
//   entry     uint16 name, uint8 value count, then that many values
//   value     uint8 type (1 int32, 2 float32, 3 string), then 4 bytes
//   strings   from the string table offset to the end of the file, each NUL-terminated;
//             a name or a string value is an offset into this table
bool IsBini(const void* data, size_t size);

// Numbers come out as text, so the result reads exactly like a parsed text file.
// False (with a reason) if the data is not BINI or runs past its own end.
bool ParseBini(const void* data, size_t size, IniFile* out, std::string* error);

}  // namespace fl
