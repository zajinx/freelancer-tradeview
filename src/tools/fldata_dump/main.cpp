// fldata_dump: prints what the fldata library reads out of an install. Read-only.
//
//   fldata_dump <install> [summary]
//   fldata_dump <install> routes [--cargo N] [--credits N] [--jumps N] [--gates] [--no-locked]
//                                [--round] [--from SYSTEM] [--anywhere] [--limit N]
//   fldata_dump <install> station <part of a name>
//   fldata_dump <install> item <part of a name>
//   fldata_dump <install> path <from system> <to system> [--gates] [--no-locked]
//
// <install> is the folder that holds EXE and DATA (the EXE folder itself also works).
#include <windows.h>

#include <cstdio>
#include <cstdlib>
#include <string>
#include <vector>

#include "fldata/ini_reader.h"
#include "fldata/routes.h"
#include "fldata/search.h"

namespace {

std::string Utf8(const wchar_t* text)
{
    const int size = WideCharToMultiByte(CP_UTF8, 0, text, -1, nullptr, 0, nullptr, nullptr);
    std::string out(static_cast<size_t>(size > 1 ? size - 1 : 0), '\0');
    if (size > 1)
        WideCharToMultiByte(CP_UTF8, 0, text, -1, out.data(), size, nullptr, nullptr);
    return out;
}

int Usage()
{
    std::puts("usage: fldata_dump <install> [summary]\n"
              "       fldata_dump <install> routes [--cargo N] [--credits N] [--jumps N] [--gates] [--no-locked]\n"
              "                                    [--round] [--from SYSTEM] [--anywhere] [--limit N]\n"
              "       fldata_dump <install> station <part of a name>\n"
              "       fldata_dump <install> item <part of a name>\n"
              "       fldata_dump <install> path <from system> <to system> [--gates] [--no-locked]\n"
              "<install> is the folder that holds EXE and DATA.");
    return 2;
}

struct Options {
    std::vector<std::string> words;  // arguments that are not options
    fl::RouteQuery query;
    std::string from;
    bool bad = false;
};

Options ParseOptions(const std::vector<std::string>& args)
{
    Options options;
    options.query.cargo = 100;
    options.query.limit = 20;
    for (size_t i = 0; i < args.size(); ++i) {
        const std::string& arg = args[i];
        const auto value = [&]() -> std::string {
            if (i + 1 < args.size())
                return args[++i];
            options.bad = true;
            return {};
        };
        if (arg == "--cargo") options.query.cargo = std::atoi(value().c_str());
        else if (arg == "--credits") options.query.credits = std::atof(value().c_str());
        else if (arg == "--jumps") options.query.maxJumps = std::atoi(value().c_str());
        else if (arg == "--limit") options.query.limit = static_cast<size_t>(std::atoi(value().c_str()));
        else if (arg == "--from") options.from = value();
        else if (arg == "--gates") options.query.gatesOnly = true;
        else if (arg == "--no-locked") options.query.avoidLocked = true;
        else if (arg == "--round") options.query.roundTrip = true;
        else if (arg == "--anywhere") options.query.sellAnywhere = true;
        else if (arg.rfind("--", 0) == 0) options.bad = true;
        else options.words.push_back(arg);
    }
    return options;
}

// A system by nickname, by exact name, or by part of its name.
int FindSystem(const fl::Index& index, const std::string& text)
{
    const int byNickname = index.universe.FindSystem(text);
    if (byNickname >= 0)
        return byNickname;
    const std::string needle = fl::ToLower(text);
    for (size_t i = 0; i < index.systemNames.size(); ++i)
        if (fl::ToLower(index.systemNames[i]) == needle)
            return static_cast<int>(i);
    for (size_t i = 0; i < index.systemNames.size(); ++i)
        if (fl::ToLower(index.systemNames[i]).find(needle) != std::string::npos)
            return static_cast<int>(i);
    return -1;
}

std::string Where(const fl::Index& index, int base)
{
    const fl::Base& b = index.universe.bases[static_cast<size_t>(base)];
    return index.baseNames[static_cast<size_t>(base)] + " (" + index.systemNames[static_cast<size_t>(b.system)] + ")";
}

const char* CategoryName(fl::GoodCategory category)
{
    switch (category) {
    case fl::GoodCategory::Commodity: return "Commodities";
    case fl::GoodCategory::Equipment: return "Equipment";
    case fl::GoodCategory::Ship: return "Ships";
    case fl::GoodCategory::ShipHull: return "Ship hulls";
    default: return "Other";
    }
}

int Summary(const fl::Index& index)
{
    size_t lines = 0, withMarket = 0, locked = 0, gates = 0, holes = 0;
    for (const fl::BaseMarket& market : index.markets.bases) {
        lines += market.goods.size();
        withMarket += market.goods.empty() ? 0 : 1;
    }
    for (const fl::Jump& jump : index.universe.jumps) {
        locked += jump.locked ? 1 : 0;
        gates += jump.kind == fl::JumpKind::Gate ? 1 : 0;
        holes += jump.kind == fl::JumpKind::Hole ? 1 : 0;
    }
    size_t perCategory[5] = {};
    for (const fl::Good& good : index.goods.goods)
        ++perCategory[static_cast<size_t>(good.category)];

    std::printf("data folder     %s\n", index.files.dataDir.u8string().c_str());
    std::printf("index built in  %.0f ms\n", index.buildMilliseconds);
    std::printf("resource DLLs   %zu\n", index.files.resourceDlls.size());
    std::printf("systems         %zu\n", index.universe.systems.size());
    std::printf("bases           %zu (%zu with a market)\n", index.universe.bases.size(), withMarket);
    std::printf("connections     %zu (%zu gates, %zu holes, %zu locked at the start of a game)\n",
                index.universe.jumps.size(), gates, holes, locked);
    std::printf("goods           %zu (%zu commodities, %zu equipment, %zu ship hulls, %zu ships)\n", index.goods.goods.size(),
                perCategory[0], perCategory[1], perCategory[2], perCategory[3]);
    std::printf("equipment       %zu entries\n", index.goods.equipment.size());
    std::printf("ships           %zu entries\n", index.goods.ships.size());
    std::printf("market lines    %zu\n", lines);
    std::printf("warnings        %zu\n", index.warnings.size());
    for (const std::string& warning : index.warnings)
        std::printf("  %s\n", warning.c_str());
    return 0;
}

void PrintLeg(const fl::Index& index, const char* label, const fl::Leg& leg)
{
    std::printf("      %-4s %d x %s: %s at %.0f -> %s at %.0f, %d jump%s, %.0f\n", label, leg.units,
                index.goodNames[static_cast<size_t>(leg.good)].c_str(), Where(index, leg.buyBase).c_str(), leg.buyPrice,
                Where(index, leg.sellBase).c_str(), leg.sellPrice, leg.jumps, leg.jumps == 1 ? "" : "s", leg.profit);
}

int Routes(const fl::Index& index, Options options)
{
    if (!options.from.empty()) {
        options.query.fromSystem = FindSystem(index, options.from);
        if (options.query.fromSystem < 0) {
            std::printf("no system called '%s'\n", options.from.c_str());
            return 1;
        }
    }
    const std::vector<fl::Route> routes = fl::FindRoutes(index, options.query);
    std::printf("%zu %s for a hold of %d%s%s%s\n", routes.size(), options.query.roundTrip ? "round trips" : "routes", options.query.cargo,
                options.query.gatesOnly ? ", jump gates only" : "", options.query.avoidLocked ? ", locked connections avoided" : "",
                options.query.sellAnywhere ? ", selling anywhere" : "");
    for (size_t i = 0; i < routes.size(); ++i) {
        const fl::Route& route = routes[i];
        std::printf("%3zu.  %.0f credits, %d jump%s, %.0f per jump\n", i + 1, route.profit, route.jumps, route.jumps == 1 ? "" : "s",
                    route.profitPerJump);
        PrintLeg(index, options.query.roundTrip ? "out" : "", route.out);
        if (route.hasBack)
            PrintLeg(index, "back", route.back);
        else if (options.query.roundTrip)
            std::printf("      back empty\n");
    }
    return 0;
}

int Station(const fl::Index& index, const std::string& text)
{
    const std::vector<int> found = fl::SearchBases(index, text);
    if (found.empty()) {
        std::printf("no base matches '%s'\n", text.c_str());
        return 1;
    }
    if (found.size() > 1) {
        std::printf("%zu bases match '%s'; showing the first. The others:\n", found.size(), text.c_str());
        for (size_t i = 1; i < found.size() && i <= 15; ++i)
            std::printf("  %s [%s]\n", Where(index, found[i]).c_str(), index.universe.bases[static_cast<size_t>(found[i])].nickname.c_str());
        std::puts("");
    }
    const int base = found[0];
    std::printf("%s [%s]\n", Where(index, base).c_str(), index.universe.bases[static_cast<size_t>(base)].nickname.c_str());
    const std::vector<fl::MarketGood>& lines = index.markets.bases[static_cast<size_t>(base)].goods;
    for (const fl::GoodCategory category : {fl::GoodCategory::Commodity, fl::GoodCategory::Ship, fl::GoodCategory::Equipment}) {
        // In name order.
        std::vector<const fl::MarketGood*> shown;
        for (const int good : fl::SearchGoods(index, ""))
            if (index.goods.goods[static_cast<size_t>(good)].category == category)
                for (const fl::MarketGood& line : lines)
                    if (line.good == good)
                        shown.push_back(&line);
        if (shown.empty())
            continue;
        std::printf("\n  %s (%zu)\n", CategoryName(category), shown.size());
        for (const fl::MarketGood* line : shown) {
            std::printf("    %-5s %-44s %10.0f", line->sells ? "sells" : "buys", index.goodNames[static_cast<size_t>(line->good)].c_str(),
                        index.PriceAt(base, line->good));
            if (line->minLevel > 0)
                std::printf("   level %d", line->minLevel);
            if (line->minRep > -1.0)
                std::printf("   standing %.2f", line->minRep);
            std::puts("");
        }
    }
    if (lines.empty())
        std::puts("  (no market)");
    return 0;
}

int Item(const fl::Index& index, const std::string& text)
{
    const std::vector<int> found = fl::SearchGoods(index, text);
    if (found.empty()) {
        std::printf("nothing matches '%s'\n", text.c_str());
        return 1;
    }
    const size_t shown = found.size() < 5 ? found.size() : 5;
    if (found.size() > shown)
        std::printf("%zu things match '%s'; showing the first %zu\n\n", found.size(), text.c_str(), shown);
    for (size_t i = 0; i < shown; ++i) {
        const int good = found[i];
        const fl::Good& g = index.goods.goods[static_cast<size_t>(good)];
        std::printf("%s [%s], %s, list price %.0f\n", index.goodNames[static_cast<size_t>(good)].c_str(), g.nickname.c_str(),
                    CategoryName(g.category), index.goodPrices[static_cast<size_t>(good)]);
        const fl::GoodListings listings = fl::WhoTrades(index, good);
        std::printf("  sold at %zu base%s\n", listings.sellers.size(), listings.sellers.size() == 1 ? "" : "s");
        for (const fl::Listing& listing : listings.sellers) {
            std::printf("    %10.0f  %s", listing.price, Where(index, listing.base).c_str());
            if (listing.line->minLevel > 0)
                std::printf("   level %d", listing.line->minLevel);
            if (listing.line->minRep > -1.0)
                std::printf("   standing %.2f", listing.line->minRep);
            std::puts("");
        }
        if (!listings.buyers.empty()) {
            std::printf("  bought (not sold) at %zu base%s\n", listings.buyers.size(), listings.buyers.size() == 1 ? "" : "s");
            for (const fl::Listing& listing : listings.buyers)
                std::printf("    %10.0f  %s\n", listing.price, Where(index, listing.base).c_str());
        }
        std::puts("");
    }
    return 0;
}

int Path(const fl::Index& index, const Options& options)
{
    if (options.words.size() != 2)
        return Usage();
    const int from = FindSystem(index, options.words[0]), to = FindSystem(index, options.words[1]);
    if (from < 0 || to < 0) {
        std::printf("no system called '%s'\n", (from < 0 ? options.words[0] : options.words[1]).c_str());
        return 1;
    }
    fl::JumpFilter filter;
    filter.gatesOnly = options.query.gatesOnly;
    filter.avoidLocked = options.query.avoidLocked;
    const std::vector<int> path = fl::ShortestPath(index.universe, from, to, filter);
    if (path.empty()) {
        std::printf("no way from %s to %s\n", index.systemNames[static_cast<size_t>(from)].c_str(), index.systemNames[static_cast<size_t>(to)].c_str());
        return 1;
    }
    std::printf("%zu jump%s: ", path.size() - 1, path.size() == 2 ? "" : "s");
    for (size_t i = 0; i < path.size(); ++i)
        std::printf("%s%s", i == 0 ? "" : " -> ", index.systemNames[static_cast<size_t>(path[i])].c_str());
    std::puts("");
    return 0;
}

}  // namespace

int wmain(int argc, wchar_t** argv)
{
    SetConsoleOutputCP(CP_UTF8);
    if (argc < 2)
        return Usage();

    std::filesystem::path install(argv[1]);
    std::error_code ec;
    if (!std::filesystem::exists(install / "freelancer.ini", ec))
        install /= "EXE";

    const std::string command = argc > 2 ? Utf8(argv[2]) : "summary";
    std::vector<std::string> args;
    for (int i = 3; i < argc; ++i)
        args.push_back(Utf8(argv[i]));
    const Options options = ParseOptions(args);
    if (options.bad)
        return Usage();

    fl::Index index;
    std::string error;
    if (!fl::BuildIndex(install, &index, &error)) {
        std::printf("cannot read the install: %s\n", error.c_str());
        return 1;
    }

    std::string text;
    for (const std::string& word : options.words)
        text += (text.empty() ? "" : " ") + word;

    if (command == "summary") return Summary(index);
    if (command == "routes") return Routes(index, options);
    if (command == "station") return text.empty() ? Usage() : Station(index, text);
    if (command == "item") return text.empty() ? Usage() : Item(index, text);
    if (command == "path") return Path(index, options);
    return Usage();
}
