#pragma once

#include <filesystem>
#include <string>
#include <string_view>
#include <vector>

namespace fl {

// One of the game's "UTF" files (.3db, .cmp, .mat, .txm): a tree of named entries whose leaves
// hold bytes, the way a folder holds files.
struct UtfFile {
    struct Leaf {
        std::string path;  // the names from below the root down to the leaf, joined with '/'
        size_t offset = 0; // where its bytes start in `bytes`
        size_t size = 0;
    };

    std::string bytes;         // the whole file
    std::vector<Leaf> leaves;  // in file order

    // Null if there is no leaf of that path; letter case does not matter.
    const Leaf* Find(std::string_view path) const;
    std::string_view Data(const Leaf& leaf) const { return std::string_view(bytes).substr(leaf.offset, leaf.size); }
};

// False (with the reason) for anything that is not a sound tree: every entry, name and leaf has
// to lie inside the file, and the tree has to end.
bool ParseUtf(std::string bytes, UtfFile* out, std::string* error);
bool LoadUtf(const std::filesystem::path& path, UtfFile* out, std::string* error);

}  // namespace fl
