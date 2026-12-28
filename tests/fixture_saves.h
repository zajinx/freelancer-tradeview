// The made-up save games under tests/fixtures/saves (see make_saves.py there), which describe
// a player of the hand-made mini install.
#pragma once

#include <filesystem>
#include <string>

#include "fldata/savegame.h"

inline std::filesystem::path FixtureSaves()
{
    return std::filesystem::path(TV_FIXTURE_DIR) / "saves";
}

// What the player of that save knows of a universe.
inline fl::Known KnownFrom(const fl::Universe& universe, const char* save)
{
    fl::Visited visited;
    std::string error;
    fl::LoadVisited(FixtureSaves() / save, &visited, &error);
    return fl::MakeKnown(universe, visited);
}
