#include "risk.h"

#include <algorithm>

#include "ini_reader.h"

namespace fl {

std::vector<std::vector<int>> PatrolsThatScan(const PatrolMap& patrols)
{
    std::vector<std::vector<int>> scanning(patrols.systems.size());
    for (size_t s = 0; s < scanning.size(); ++s) {
        std::vector<int>& there = scanning[s];
        for (const PatrolStretch& stretch : patrols.systems[s].stretches)
            for (const PatrolStretch::Share& share : stretch.flownBy) {
                const size_t f = static_cast<size_t>(share.faction);
                const double chance = f < patrols.habits.size() ? patrols.habits[f].scanChance : PatrolMap::Habit().scanChance;
                if (share.part > 0.0 && chance > 0.0)
                    there.push_back(share.faction);
            }
        std::sort(there.begin(), there.end());
        there.erase(std::unique(there.begin(), there.end()), there.end());
    }
    return scanning;
}

bool PatrolsKnown(const PatrolMap& patrols)
{
    return patrols.warnings.empty() ||
           std::any_of(patrols.systems.begin(), patrols.systems.end(), [](const SystemPatrols& system) { return !system.stretches.empty(); });
}

bool PatrolsKnown(const PatrolMap& patrols, const std::vector<int>& systems)
{
    return PatrolsKnown(patrols) && std::all_of(systems.begin(), systems.end(), [&patrols](int system) {
        return system >= 0 && static_cast<size_t>(system) < patrols.systems.size() && patrols.systems[static_cast<size_t>(system)].known;
    });
}

std::vector<Scanner> ScannersOnWay(const Index& index, int good, const std::vector<int>& systems,
                                   const std::vector<std::vector<int>>& scanning)
{
    std::vector<Scanner> scanners;
    if (good < 0 || static_cast<size_t>(good) >= index.goodScans.size())
        return scanners;

    for (const Index::Scan& scan : index.goodScans[static_cast<size_t>(good)]) {
        Scanner scanner;
        scanner.faction = scan.faction;
        scanner.lawful = index.factions.factions[static_cast<size_t>(scan.faction)].legality == Legality::Lawful;
        scanner.keenness = scan.keenness;
        for (const int system : systems) {
            if (system < 0 || static_cast<size_t>(system) >= scanning.size())
                continue;
            const std::vector<int>& there = scanning[static_cast<size_t>(system)];
            if (std::binary_search(there.begin(), there.end(), scan.faction) &&
                std::find(scanner.systems.begin(), scanner.systems.end(), system) == scanner.systems.end())
                scanner.systems.push_back(system);
        }
        if (!scanner.systems.empty())
            scanners.push_back(std::move(scanner));
    }

    std::sort(scanners.begin(), scanners.end(), [&](const Scanner& x, const Scanner& y) {
        if (x.lawful != y.lawful) return x.lawful;
        if (x.keenness != y.keenness) return x.keenness > y.keenness;
        const std::string& nameX = index.factionNames[static_cast<size_t>(x.faction)];
        const std::string& nameY = index.factionNames[static_cast<size_t>(y.faction)];
        if (nameX != nameY) return LessNoCase(nameX, nameY);
        return x.faction < y.faction;  // the game has two factions called Liberty Navy
    });
    return scanners;
}

}  // namespace fl
