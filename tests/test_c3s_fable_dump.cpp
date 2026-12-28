// c3s-fable, check of the second round of fixes to standing and smuggling.
//
//   c3s_dump   writes what build\scripts\hull.py compares with the game's own system files: every flight
//              the product has measured inside a system, and every way of every run of the whole map.
//              Only when C3S_DUMP names a folder; otherwise skipped.
#include "testing.h"
#include "fulldata.h"

#include "fldata/contraband.h"
#include "fldata/exposure.h"
#include "fldata/smuggle.h"

#include <cstdio>
#include <filesystem>
#include <string>

TEST(c3s_dump)
{
    const std::string folder = fulldata::Variable("C3S_DUMP");
    if (folder.empty()) {
        testing::Skip("C3S_DUMP is not set");
        return;
    }
    const fl::Index* const index = fulldata::Install();
    if (index == nullptr)
        return;
    fl::PatrolMap map;
    fl::LoadPatrols(*index, &map);
    const fl::Universe& universe = index->universe;

    FILE* file = nullptr;
    CHECK(fopen_s(&file, (std::filesystem::path(folder) / "passages.tsv").string().c_str(), "wb") == 0);
    if (file == nullptr)
        return;
    for (size_t s = 0; s < map.systems.size(); ++s) {
        const fl::SystemPatrols& system = map.systems[s];
        const size_t n = system.places.size();
        for (size_t a = 0; a < n; ++a)
            for (size_t b = 0; b < n; ++b) {
                if (a == b)
                    continue;
                const fl::Passage &x = system.straight[a * n + b], &l = system.byLane[a * n + b];
                std::fprintf(file, "%s\t%s\t%s\t%.3f\t%.3f\t%.3f\t%.3f\t%.3f\t%.3f\t%.3f\t%.6f\t%.6f\t%d\t%.3f\t%.3f\t%.6f\t%.6f\t%d\n",
                             universe.systems[s].nickname.c_str(), system.places[a].object.c_str(), system.places[b].object.c_str(), system.places[a].at.x,
                             system.places[a].at.y, system.places[a].at.z, system.places[b].at.x, system.places[b].at.y, system.places[b].at.z, x.openMetres,
                             x.hullDamage, x.hullAtEnds, x.danger ? 1 : 0, l.openMetres, l.laneMetres, l.hullDamage, l.hullAtEnds, l.danger ? 1 : 0);
            }
    }
    std::fclose(file);

    file = nullptr;
    CHECK(fopen_s(&file, (std::filesystem::path(folder) / "ways.tsv").string().c_str(), "wb") == 0);
    if (file == nullptr)
        return;
    static const char* const kinds[] = {"shortest", "quietest", "balanced"};
    size_t runs = 0;
    for (const fl::Contraband& contraband : fl::FindContraband(*index, {})) {
        const fl::Exposure exposure(*index, map, contraband.good);
        const fl::WayFinder finder(*index, exposure, {});
        for (const fl::Dealer& seller : contraband.sellers)
            for (const fl::Dealer& buyer : contraband.buyers) {
                if (buyer.base == seller.base || buyer.price <= seller.price)
                    continue;
                const fl::SmugglingRun run = finder.Plan(seller.base, buyer.base);
                if (!run.By(fl::WayChoice::Shortest).Found())
                    continue;
                ++runs;
                for (int kind = 0; kind < 3; ++kind) {
                    const fl::Way& way = run.ways[static_cast<size_t>(kind)];
                    std::fprintf(file, "%s\t%s\t%s\t%s\t%d\t%.6f\t%.6f\t%d\t", index->goods.goods[static_cast<size_t>(contraband.good)].nickname.c_str(),
                                 universe.bases[static_cast<size_t>(seller.base)].nickname.c_str(), universe.bases[static_cast<size_t>(buyer.base)].nickname.c_str(),
                                 kinds[kind], way.jumps, way.hullDamage, way.watch.Patrols(), static_cast<int>(way.watch.Level()));
                    for (const fl::WayLeg& leg : way.legs) {
                        const fl::SystemPatrols& system = map.systems[static_cast<size_t>(leg.system)];
                        int at = leg.arriveBy >= 0 ? map.arriveAt[static_cast<size_t>(leg.arriveBy)] : map.baseAt[static_cast<size_t>(seller.base)];
                        for (const fl::WayLeg::Flight& flight : leg.flights) {
                            std::fprintf(file, "%s|%s|%s|%d|%.6f|%.6f|%.3f|%.3f;", universe.systems[static_cast<size_t>(leg.system)].nickname.c_str(),
                                         at >= 0 ? system.places[static_cast<size_t>(at)].object.c_str() : "?", system.places[static_cast<size_t>(flight.to)].object.c_str(),
                                         flight.straight ? 1 : 0, flight.hullDamage, flight.hullAtEnds, flight.openMetres, flight.laneMetres);
                            at = flight.to;
                        }
                    }
                    std::fprintf(file, "\n");
                }
            }
    }
    std::fclose(file);
    std::printf("    %zu runs written\n", runs);
    CHECK(runs > 0);
}
