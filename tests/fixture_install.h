// The hand-made mini install under tests/fixtures/mini, as copied into the build folder next to
// its three resource DLLs (see CMakeLists.txt). Shared by the tests that load it.
#pragma once

#include <filesystem>

inline std::filesystem::path MiniInstall()
{
    return std::filesystem::path(TV_MINI_INSTALL);
}

inline std::filesystem::path MiniExe()
{
    return MiniInstall() / "EXE";
}
