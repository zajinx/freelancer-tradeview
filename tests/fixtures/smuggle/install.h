// The made-up install in this folder, for the black market tests: seven systems, two goods that the
// law forbids, and patrols on some of the ways. Its freelancer.ini has the map. Four more systems lie
// apart from the others: Sh01 for the reading of paths, Si01 and Sj01 for ways round one, Sk01 (which Si01
// leads to) for what wears the hull.
#pragma once

#include "testing.h"

#include "fldata/index.h"

#include <filesystem>
#include <string>

namespace smuggle_install {

inline const fl::Index& Made()
{
    static fl::Index index;
    static bool built = false;
    if (!built) {
        std::string error;
        built = fl::BuildIndex(std::filesystem::path(TV_FIXTURE_DIR) / "smuggle" / "EXE", &index, &error);
        CHECK(built);
    }
    return index;
}

inline int System(const char* nickname) { return Made().universe.FindSystem(nickname); }
inline int Base(const char* nickname) { return Made().universe.FindBase(nickname); }
inline int Faction(const char* nickname) { return Made().factions.Find(nickname); }
inline int Good(const char* nickname) { return Made().goods.FindGood(nickname); }

inline int Jump(const char* nickname)
{
    for (size_t i = 0; i < Made().universe.jumps.size(); ++i)
        if (Made().universe.jumps[i].nickname == nickname)
            return static_cast<int>(i);
    return -1;
}

}  // namespace smuggle_install
