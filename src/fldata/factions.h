#pragma once

#include <cstdint>
#include <string>
#include <string_view>
#include <vector>

#include "universe.h"

namespace fl {

enum class Legality { Unknown, Lawful, Unlawful };

struct Faction {
    std::string nickname;
    uint32_t idsName = 0, idsShortName = 0, idsInfo = 0;
    Legality legality = Legality::Unknown;
    bool story = false;  // storyfactions.ini lists it: the game's own list of reputations leaves it out

    // scan_for_cargo: what this faction's ships look for in a hold. Lawful factions list only
    // contraband there, unlawful ones what they rob.
    // The number with it is 0, 1 or 2. That it says how much they want the thing is read off the
    // data, not documented anywhere: robbers give 0 to water and oxygen, 2 to gold and diamonds.
    struct Wanted {
        std::string commodity;  // as written
        int keenness = 0;
    };
    std::vector<Wanted> scansFor;
};

struct Factions {
    std::vector<Faction> factions;      // the [Group] sections, in file order
    std::vector<std::string> warnings;  // data that had to be left out, and why

    int Find(std::string_view nickname) const;  // -1 if there is none; case-insensitive
};

// The factions are listed in initialworld.ini; what each is like is in faction_prop.ini. An install may
// have a storyfactions.ini as well: the campaign's own copies of factions, "Liberty Navy" a second time.
// The game asks Common.dll (Reputation::IsStoryFaction) and leaves those out where it lists what everyone
// thinks of the pilot. The names built in there are not taken from here: without the file no faction is `story`.
// A missing or unreadable faction_prop.ini is a warning, not a failure: the factions then have
// no legality and scan for nothing. False only if initialworld.ini cannot be read.
bool LoadFactions(const GameFiles& files, Factions* out, std::string* error);

}  // namespace fl
