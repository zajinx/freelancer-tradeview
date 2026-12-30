// The mini install with the ship's computer added to it, the way a data pack adds things to the game: files of its own,
// and lines in freelancer.ini that name them. Made anew for each run of the tests, beside the mini install in the build
// folder. Which of the six levels it has is told by a folder of tests/fixtures/modules.
#pragma once

#include <filesystem>
#include <fstream>
#include <iterator>
#include <string>

#include "fixture_install.h"
#include "fldata/index.h"
#include "testing.h"

namespace modules_install {

inline std::filesystem::path FolderOf(const std::string& name) { return MiniInstall().parent_path().parent_path() / "modules-install" / name; }
inline std::filesystem::path ExeOf(const std::string& name) { return FolderOf(name) / "EXE"; }

// `files`: which of the pack's three come along, and `lines`: which of them freelancer.ini names. A pack laid in by half lacks
// some of either. One that is not whole needs a name of its own.
inline std::filesystem::path Make(const std::string& which, const std::string& name, const std::string& files = "equip goods market", const std::string& lines = "equip goods market")
{
    namespace fs = std::filesystem;
    const fs::path to = FolderOf(name), from = fs::path(TV_FIXTURE_DIR) / "modules" / which;
    std::error_code ignored;
    fs::remove_all(to, ignored);
    fs::create_directories(to);
    for (const char* part : {"DATA", "EXE"})  // not all of it: other tests keep their scratch there, files in use among it
        fs::copy(MiniInstall() / part, to / part, fs::copy_options::recursive | fs::copy_options::overwrite_existing);
    fs::create_directories(to / "DATA" / "modules");
    std::ofstream ini(to / "EXE" / "freelancer.ini", std::ios::app | std::ios::binary);
    ini << "\n[Data]\n";
    const struct { const char *part, *key; } parts[] = {{"equip", "equipment"}, {"goods", "goods"}, {"market", "markets"}};
    for (const auto& one : parts) {
        const std::string file = std::string(one.part) + ".ini";
        if (files.find(one.part) != std::string::npos)
            fs::copy_file(from / file, to / "DATA" / "modules" / file, fs::copy_options::overwrite_existing);
        if (lines.find(one.part) != std::string::npos)
            ini << one.key << " = modules\\" << file << "\n";
    }
    return to;
}

// Read once in a run; the folder stays, as its resource DLLs are in use until the end.
inline const fl::Index& Index(const std::string& which)
{
    static fl::Index all, some;
    static bool built[2] = {};
    fl::Index& index = which == "all" ? all : some;
    bool& done = built[which == "all"];
    if (!done) {
        std::string error;
        done = fl::BuildIndex(Make(which, which) / "EXE", &index, &error);
        CHECK(done);
        CHECK_EQ(error, std::string());
    }
    return index;
}
inline const fl::Index& All() { return Index("all"); }
inline const fl::Index& Some() { return Index("some"); }

}  // namespace modules_install