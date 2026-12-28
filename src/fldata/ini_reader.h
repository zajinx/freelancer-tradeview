#pragma once

#include <filesystem>
#include <string>
#include <string_view>
#include <vector>

namespace fl {

// Freelancer's ini dialect, as its data files use it:
//   - ';' starts a comment anywhere on a line
//   - sections repeat, and so do keys inside a section; order matters (a list, not a map)
//   - names are case-insensitive
//   - a value is a comma-separated list; empty values and keys without '=' occur
//   - text is Latin-1 bytes; nothing here converts it
// The same structure is produced from the binary form of these files ("BINI", see bini_reader.h).

struct IniEntry {
    std::string key;                  // as written
    std::vector<std::string> values;  // split at commas, each trimmed
    int line = 0;                     // 1-based; 0 when read from a BINI file

    std::string_view Str(size_t index = 0, std::string_view fallback = {}) const;
    long long Int(size_t index = 0, long long fallback = 0) const;
    double Num(size_t index = 0, double fallback = 0.0) const;
};

struct IniSection {
    std::string name;                 // as written, without the brackets
    std::vector<IniEntry> entries;    // in file order
    int line = 0;

    bool Is(std::string_view sectionName) const;                    // case-insensitive
    const IniEntry* Find(std::string_view key) const;               // first entry with that key, or null
    std::vector<const IniEntry*> All(std::string_view key) const;   // every entry with that key, in order
    std::string_view Str(std::string_view key, std::string_view fallback = {}) const;  // first value of the first such entry
    long long Int(std::string_view key, long long fallback = 0) const;
    double Num(std::string_view key, double fallback = 0.0) const;
};

struct IniFile {
    std::vector<IniSection> sections;  // in file order
};

bool EqualsNoCase(std::string_view a, std::string_view b);
// Alphabetical order that ignores case (ASCII letters). Names equal but for case fall back to
// plain byte order, so that sorting with it always gives the same result.
bool LessNoCase(std::string_view a, std::string_view b);
std::string ToLower(std::string_view text);

void ParseIniText(std::string_view text, IniFile* out);

// Reads a file in either form, telling them apart by content. False (with a reason) if the file
// cannot be read or is a damaged BINI file.
bool LoadIni(const std::filesystem::path& path, IniFile* out, std::string* error);

}  // namespace fl
