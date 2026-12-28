// For the checks against a real install (see test_fulldata.cpp). Shared, so that every test file
// that has such checks reads the install once between them.
//   FLHDE_DIR    the install: the folder that holds EXE and DATA
//   FLHDE_SAVES  the folder with that install's single-player saves
// Both are only ever read.
#pragma once

#include "testing.h"

#include "fldata/index.h"

#include <cstdio>
#include <cstdlib>
#include <filesystem>
#include <string>

namespace fulldata {

// What an environment variable holds; empty if it is not set.
inline std::string Variable(const char* name)
{
    char* value = nullptr;
    size_t length = 0;
    std::string text;
    if (_dupenv_s(&value, &length, name) == 0 && value != nullptr)
        text = value;
    std::free(value);
    return text;
}

// The index of the install. Null (after reporting the skip) when there is no install to read.
inline const fl::Index* Install()
{
    static fl::Index index;
    static int state = 0;  // 0 not tried, 1 loaded, 2 no install named, 3 could not load
    static std::string error;
    if (state == 0) {
        const std::string dir = Variable("FLHDE_DIR");
        if (dir.empty()) {
            state = 2;
        } else {
            state = fl::BuildIndex(std::filesystem::path(dir) / "EXE", &index, &error) ? 1 : 3;
            if (state == 1)
                std::printf("    index of %s built in %.0f ms\n", dir.c_str(), index.buildMilliseconds);
        }
    }
    if (state == 2)
        testing::Skip("FLHDE_DIR is not set");
    if (state == 3)
        testing::Fail(__FILE__, __LINE__, "could not load the install named by FLHDE_DIR: " + error);
    return state == 1 ? &index : nullptr;
}

// The folder with the install's saves. False (after reporting the skip) when none is named.
inline bool Saves(std::filesystem::path* folder)
{
    const std::string dir = Variable("FLHDE_SAVES");
    if (dir.empty()) {
        testing::Skip("FLHDE_SAVES is not set");
        return false;
    }
    *folder = std::filesystem::path(dir);
    return true;
}

}  // namespace fulldata
