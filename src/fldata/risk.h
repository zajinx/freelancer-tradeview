#pragma once

#include <vector>

#include "exposure.h"
#include "index.h"

namespace fl {

// A faction that looks for a good in the holds of the ships it meets.
struct Scanner {
    int faction = -1;          // index into Factions::factions
    bool lawful = false;       // true: carrying it is illegal to them; false: they want it for themselves
    int keenness = 0;          // see Faction::Wanted
    std::vector<int> systems;  // which systems of the way they do so in, in the order of the way, each once
};

// Per system, the factions whose patrols look into holds there, ascending. Only ships that fly a
// patrol path do (exposure.h): most of the factions that fly in a system scan nobody in it.
std::vector<std::vector<int>> PatrolsThatScan(const PatrolMap& patrols);

// Whether the map says anything about who patrols where. It does not where it stands in for one
// that could not be read: no patrols at all, and a warning that says why. An install where nobody
// patrols has none either, and no warning.
bool PatrolsKnown(const PatrolMap& patrols);

// The same for a way through these systems: false where who patrols in any of them could not be read. Whom
// ScannersOnWay names on such a way do look for the good; that nobody else does is not known.
bool PatrolsKnown(const PatrolMap& patrols, const std::vector<int>& systems);

// Who, along a way through these systems, scans holds for this good: lawful factions first,
// then by keenness (highest first), then by name so that the order never wobbles.
// `scanning` says who does so where, in the form of PatrolsThatScan. Index::systemFactions, everyone
// who flies there, has the same form and gives those who might: more than do, and nobody is missing.
std::vector<Scanner> ScannersOnWay(const Index& index, int good, const std::vector<int>& systems,
                                   const std::vector<std::vector<int>>& scanning);

}  // namespace fl
