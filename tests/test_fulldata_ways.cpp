// Every way of every run of a real install, and how the labels fall on them (see fulldata.h).
//
// Read this when a rule of exposure.h or smuggle.h changes: it prints how many of the ways are
// quiet, watched and heavily watched, and writes every way as a line of text into the file that
// TV_WAYS_FILE names, so that two builds can be compared line by line.
#include "testing.h"
#include "fulldata.h"

#include "fldata/smuggle.h"

#include <cstdio>
#include <cstdlib>
#include <string>

TEST(full_smuggle_how_the_labels_fall)
{
    const fl::Index* const index = fulldata::Install();
    if (index == nullptr)
        return;
    fl::PatrolMap map;
    fl::LoadPatrols(*index, &map);
    FILE* file = nullptr;
    const char* const name = std::getenv("TV_WAYS_FILE");
    if (name != nullptr && *name != 0 && fopen_s(&file, name, "wb") != 0)
        file = nullptr;

    static const char* const kinds[] = {"shortest", "quietest", "balanced"};
    size_t runs = 0, levels[3][4] = {};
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
                    ++levels[kind][static_cast<size_t>(way.watch.Level())];
                    if (file == nullptr)
                        continue;
                    std::fprintf(file, "%s\t%s\t%s\t%s\t%d\t%d\t%.6f\t%.6f\t", index->goods.goods[static_cast<size_t>(contraband.good)].nickname.c_str(),
                                 index->universe.bases[static_cast<size_t>(seller.base)].nickname.c_str(), index->universe.bases[static_cast<size_t>(buyer.base)].nickname.c_str(),
                                 kinds[kind], static_cast<int>(way.watch.Level()), way.jumps, way.watch.Patrols(), way.watch.ChanceOfScan());
                    for (const fl::WayLeg& leg : way.legs)
                        std::fprintf(file, "%s%s %s ", index->universe.systems[static_cast<size_t>(leg.system)].nickname.c_str(), leg.straight ? "*" : "",
                                     leg.leaveBy >= 0 ? index->universe.jumps[static_cast<size_t>(leg.leaveBy)].nickname.c_str() : "-");
                    // Then the hull it takes, system by system, and every single flight: across open space with a star.
                    double hull = 0.0;
                    std::string flights;
                    for (const fl::WayLeg& leg : way.legs) {
                        hull += leg.hullDamage;
                        const fl::SystemPatrols& system = map.systems[static_cast<size_t>(leg.system)];
                        flights += index->universe.systems[static_cast<size_t>(leg.system)].nickname + "[" + std::to_string(static_cast<int>(leg.hullDamage)) + "]:";
                        for (const fl::WayLeg::Flight& flight : leg.flights)
                            flights += system.places[static_cast<size_t>(flight.to)].object + (flight.straight ? "* " : " ");
                    }
                    std::fprintf(file, "\t%.0f\t%s\n", hull, flights.c_str());
                }
            }
    }
    if (file != nullptr)
        std::fclose(file);
    for (int kind = 0; kind < 3; ++kind) {
        std::printf("    %s ways of %zu runs: quiet %zu, watched %zu, heavily watched %zu, not known %zu\n", kinds[kind], runs, levels[kind][0], levels[kind][1],
                    levels[kind][2], levels[kind][3]);
        CHECK_EQ(levels[kind][0] + levels[kind][1] + levels[kind][2], runs);  // every file of this install can be read
    }
    CHECK(runs > 0);
    // The labels are there to tell one way from another: none of them takes nearly everything, and none
    // is hardly ever used. (The shortest ways go by the gates, and most of those are heavily watched.)
    for (const int kind : {1, 2})
        for (int level = 0; level < 3; ++level)
            CHECK(levels[kind][level] * 10 > runs && levels[kind][level] * 10 < runs * 8);
}
