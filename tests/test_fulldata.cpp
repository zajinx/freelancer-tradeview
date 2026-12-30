// Checks against a real install. They run only when the environment variable FLHDE_DIR names
// one (the folder that holds EXE and DATA); otherwise each reports itself as skipped.
// Nothing is written to the install: every file is opened for reading only.
//
// What is expected here comes from the install itself by other means than this library: from its text files read by plain
// string work (raw_lines.h), and from the game's own shortest-path tables. So it holds after every mod that is installed or
// updated. Do not write down how many there are of anything: print it.
#include "testing.h"
#include "fulldata.h"
#include "raw_lines.h"

#include "fldata/ini_reader.h"
#include "fldata/flhash.h"
#include "fldata/image.h"
#include "fldata/routes.h"
#include "fldata/savegame.h"
#include "fldata/search.h"

#include <chrono>
#include <cmath>
#include <cstdio>
#include <cstdlib>
#include <deque>
#include <functional>
#include <map>
#include <set>

namespace {

namespace fs = std::filesystem;

// Null (after reporting the skip) when there is no install to read.
const fl::Index* Full()
{
    return fulldata::Install();
}

struct GamePath {
    int from, to, jumps;
    std::vector<int> systems;
};

// One of the game's own tables: Path = from, to, then every system passed through.
std::vector<GamePath> GamePaths(const fl::Index& index, const char* file)
{
    std::vector<GamePath> paths;
    fl::IniFile ini;
    std::string error;
    if (index.files.universe.empty() || !fl::LoadIni(index.files.universe[0].parent_path() / file, &ini, &error)) {
        testing::Fail(__FILE__, __LINE__, std::string("cannot read ") + file + ": " + error);
        return paths;
    }
    for (const fl::IniSection& section : ini.sections) {
        for (const fl::IniEntry* entry : section.All("Path")) {
            GamePath path;
            path.from = index.universe.FindSystem(entry->Str(0));
            path.to = index.universe.FindSystem(entry->Str(1));
            path.jumps = static_cast<int>(entry->values.size()) - 3;
            for (size_t i = 2; i < entry->values.size(); ++i)
                path.systems.push_back(index.universe.FindSystem(entry->values[i]));
            paths.push_back(std::move(path));
        }
    }
    return paths;
}

// Jump counts over the connections a test picks, to check tags the library's own filters do not single out.
std::vector<int> HopsWhere(const fl::Universe& universe, const std::function<bool(const fl::Jump&)>& use)
{
    const size_t count = universe.systems.size();
    std::vector<int> hops(count * count, -1);
    for (size_t from = 0; from < count; ++from) {
        std::deque<int> queue{static_cast<int>(from)};
        hops[from * count + from] = 0;
        while (!queue.empty()) {
            const int here = queue.front();
            queue.pop_front();
            for (const fl::Jump& jump : universe.jumps) {
                if (jump.from != here || !use(jump) || hops[from * count + static_cast<size_t>(jump.to)] != -1)
                    continue;
                hops[from * count + static_cast<size_t>(jump.to)] = hops[from * count + static_cast<size_t>(here)] + 1;
                queue.push_back(jump.to);
            }
        }
    }
    return hops;
}

bool EveryExitIsLocked(const fl::Universe& universe, int system)
{
    for (const fl::Jump& jump : universe.jumps)
        if (jump.from == system && !jump.locked)
            return false;
    return true;
}

struct Comparison {
    int pairs = 0, equal = 0, differ = 0, unreachable = 0, unreachableElsewhere = 0, unknownSystem = 0;
};

// ours(from, to) against the table. A pair we cannot reach is expected only from a system whose
// every exit is locked: the game's tables let a ship out of such a system anyway.
Comparison Compare(const fl::Index& index, const std::vector<GamePath>& paths, const std::function<int(int, int)>& ours)
{
    Comparison result;
    for (const GamePath& path : paths) {
        ++result.pairs;
        if (path.from < 0 || path.to < 0) {
            ++result.unknownSystem;
            continue;
        }
        const int count = ours(path.from, path.to);
        if (count < 0) {
            ++result.unreachable;
            if (!EveryExitIsLocked(index.universe, path.from))
                ++result.unreachableElsewhere;
        } else if (count == path.jumps) {
            ++result.equal;
        } else {
            ++result.differ;
        }
    }
    return result;
}

std::string SystemName(const fl::Index& index, const char* nickname)
{
    const int system = index.universe.FindSystem(nickname);
    return system >= 0 ? index.systemNames[static_cast<size_t>(system)] : std::string("(no such system)");
}

std::string BaseName(const fl::Index& index, const char* nickname)
{
    const int base = index.universe.FindBase(nickname);
    return base >= 0 ? index.baseNames[static_cast<size_t>(base)] : std::string("(no such base)");
}

std::string GoodName(const fl::Index& index, const char* nickname)
{
    const int good = index.goods.FindGood(nickname);
    return good >= 0 ? index.goodNames[static_cast<size_t>(good)] : std::string("(no such good)");
}

}  // namespace

TEST(full_universe_has_every_system_and_base_of_the_files)
{
    const fl::Index* index = Full();
    if (index == nullptr) return;
    if (const raw::Install* files = raw::Files()) {
        CHECK_EQ(index->universe.systems.size(), files->systems.size());
        CHECK_EQ(index->universe.bases.size(), files->bases.size());
        CHECK(!files->systems.empty() && !files->bases.empty());
        for (const std::pair<const std::string, raw::Section>& system : files->systems)
            CHECK(index->universe.FindSystem(system.first) >= 0);
        for (const std::pair<const std::string, raw::Section>& base : files->bases)
            CHECK(index->universe.FindBase(base.first) >= 0);
    }

    size_t withMarket = 0, perCategory[5] = {};
    for (const fl::BaseMarket& market : index->markets.bases)
        withMarket += market.goods.empty() ? 0 : 1;
    for (const fl::Good& good : index->goods.goods)
        ++perCategory[static_cast<size_t>(good.category)];
    std::printf("    %zu systems, %zu bases (%zu with a market), %zu connections, %zu resource DLLs\n", index->universe.systems.size(),
                index->universe.bases.size(), withMarket, index->universe.jumps.size(), index->files.resourceDlls.size());
    std::printf("    %zu goods (%zu commodities, %zu equipment, %zu ship hulls, %zu ships, %zu other), %zu equipment entries, %zu ship entries\n",
                index->goods.goods.size(), perCategory[0], perCategory[1], perCategory[2], perCategory[3], perCategory[4],
                index->goods.equipment.size(), index->goods.ships.size());
}

TEST(full_goods_and_markets_have_every_line_of_the_files)
{
    const fl::Index* index = Full();
    if (index == nullptr) return;
    const raw::Install* files = raw::Files();
    if (files == nullptr) return;
    int absent = 0;
    for (const std::pair<const std::string, raw::Section>& good : files->goods)
        if (index->goods.FindGood(good.first) < 0 && ++absent <= 20)
            std::printf("    not in the index: good %s\n", good.first.c_str());
    size_t lines = 0, commodityLines = 0, commodityLinesInFiles = 0;
    std::set<std::string> bases;
    for (const std::pair<const std::pair<std::string, std::string>, std::vector<std::string>>& line : files->marketLines) {
        const auto good = files->goods.find(line.first.second);
        if (index->Offer(index->universe.FindBase(line.first.first), index->goods.FindGood(line.first.second)) == nullptr && ++absent <= 20)
            std::printf("    not in the index: %s at %s\n", line.first.second.c_str(), line.first.first.c_str());
        if (good != files->goods.end() && raw::Small(good->second.Value("category")) == "commodity") {
            ++commodityLinesInFiles;
            bases.insert(line.first.first);
        }
    }
    size_t withCommodities = 0;
    for (const fl::BaseMarket& market : index->markets.bases) {
        size_t here = 0;
        for (const fl::MarketGood& line : market.goods)
            here += index->goods.goods[static_cast<size_t>(line.good)].category == fl::GoodCategory::Commodity ? 1 : 0;
        lines += market.goods.size();
        commodityLines += here;
        withCommodities += here != 0 ? 1 : 0;
    }
    std::printf("    %zu goods; %zu market lines, %zu of them for commodities, at %zu bases\n", files->goods.size(), files->marketLines.size(), commodityLinesInFiles, bases.size());
    CHECK_EQ(absent, 0);
    CHECK_EQ(index->goods.goods.size(), files->goods.size());
    CHECK_EQ(lines, files->marketLines.size());
    CHECK_EQ(commodityLines, commodityLinesInFiles);
    CHECK_EQ(withCommodities, bases.size());
    CHECK(commodityLines > 0);
}

TEST(full_install_loads_without_leaving_anything_out)
{
    const fl::Index* index = Full();
    if (index == nullptr) return;
    for (const std::string& warning : index->warnings)
        std::printf("    warning: %s\n", warning.c_str());
    CHECK_EQ(index->warnings.size(), size_t(0));
}

TEST(full_names_come_out_of_the_resource_dlls)
{
    const fl::Index* index = Full();
    if (index == nullptr) return;
    CHECK_EQ(SystemName(*index, "Li01"), std::string("New York"));
    CHECK_EQ(SystemName(*index, "Br01"), std::string("New London"));
    CHECK_EQ(SystemName(*index, "Ku01"), std::string("New Tokyo"));
    CHECK_EQ(SystemName(*index, "Rh01"), std::string("New Berlin"));
    CHECK_EQ(SystemName(*index, "St02c"), std::string("Omicron Major"));
    CHECK_EQ(BaseName(*index, "Li01_01_Base"), std::string("Planet Manhattan"));
    CHECK_EQ(BaseName(*index, "Li01_02_Base"), std::string("Planet Pittsburgh"));
    CHECK_EQ(BaseName(*index, "Br01_01_Base"), std::string("Planet New London"));
    CHECK_EQ(GoodName(*index, "commodity_gold"), std::string("Gold"));
    CHECK_EQ(GoodName(*index, "commodity_diamonds"), std::string("Diamonds"));
    CHECK_EQ(GoodName(*index, "commodity_H_fuel"), std::string("H-Fuel"));
}

TEST(full_every_system_base_and_traded_good_has_a_name)
{
    const fl::Index* index = Full();
    if (index == nullptr) return;
    int unnamed = 0;
    for (size_t i = 0; i < index->universe.systems.size(); ++i)
        if (index->systemNames[i] == index->universe.systems[i].nickname) {
            std::printf("    system without a name: %s\n", index->universe.systems[i].nickname.c_str());
            ++unnamed;
        }
    for (size_t i = 0; i < index->universe.bases.size(); ++i)
        if (index->baseNames[i] == index->universe.bases[i].nickname) {
            std::printf("    base without a name: %s\n", index->universe.bases[i].nickname.c_str());
            ++unnamed;
        }
    std::vector<char> traded(index->goods.goods.size(), 0);
    for (const fl::BaseMarket& market : index->markets.bases)
        for (const fl::MarketGood& line : market.goods)
            traded[static_cast<size_t>(line.good)] = 1;
    int tradedGoods = 0;
    for (size_t i = 0; i < traded.size(); ++i) {
        if (!traded[i])
            continue;
        ++tradedGoods;
        if (index->goodNames[i] == index->goods.goods[i].nickname) {
            if (unnamed < 40)
                std::printf("    traded good without a name: %s\n", index->goods.goods[i].nickname.c_str());
            ++unnamed;
        }
    }
    std::printf("    %d goods are listed by at least one base\n", tradedGoods);
    CHECK_EQ(unnamed, 0);
}

// Every line of every market, reckoned from the files' own text: the good's price by the base's multiplier, both as the game
// keeps them, and what is behind the point left off (see TraderPrice). A ship's price is the sum of its parts and not tested here.
TEST(full_prices_match_the_lines_of_the_files)
{
    const fl::Index* index = Full();
    if (index == nullptr) return;
    const raw::Install* files = raw::Files();
    if (files == nullptr) return;
    int lines = 0, wrong = 0, sold = 0;
    for (const std::pair<const std::pair<std::string, std::string>, std::vector<std::string>>& line : files->marketLines) {
        const auto good = files->goods.find(line.first.second);
        if (good == files->goods.end() || raw::Small(good->second.Value("category")) == "ship" || line.second.size() < 7)
            continue;
        const double exact = static_cast<double>(std::strtof(good->second.Value("price").c_str(), nullptr)) * std::strtof(line.second[6].c_str(), nullptr);
        const double expected = std::min(std::floor(exact), 9999999.0);
        const int base = index->universe.FindBase(line.first.first), item = index->goods.FindGood(line.first.second);
        const fl::MarketGood* offer = index->Offer(base, item);
        const bool sells = std::atoi(line.second[5].c_str()) == 0;
        ++lines;
        sold += sells ? 1 : 0;
        if ((offer == nullptr || offer->sells != sells || index->PriceAt(base, item) != expected) && ++wrong <= 20)
            std::printf("    %s at %s: %.0f, by the files %.0f\n", line.first.second.c_str(), line.first.first.c_str(), index->PriceAt(base, item), expected);
    }
    std::printf("    %d prices compared; %d of them of what the base sells\n", lines, sold);
    CHECK_EQ(wrong, 0);
    CHECK(lines > 0 && sold > 0 && sold < lines);
}

TEST(full_a_base_sells_exactly_what_it_keeps_in_stock)
{
    const fl::Index* index = Full();
    if (index == nullptr) return;
    // "Sells" is read from the flag; the stock numbers say the same on every line.
    int lines = 0, disagree = 0;
    for (const fl::BaseMarket& market : index->markets.bases)
        for (const fl::MarketGood& line : market.goods) {
            ++lines;
            disagree += line.sells != (line.stockMax > 0) ? 1 : 0;
        }
    std::printf("    %d market lines\n", lines);
    CHECK(lines > 0);
    CHECK_EQ(disagree, 0);
}

TEST(full_commodities_ask_for_no_level_or_standing)
{
    const fl::Index* index = Full();
    if (index == nullptr) return;
    // The route finder ignores level and standing; that is right only while no commodity asks for either.
    int asking = 0;
    for (const fl::BaseMarket& market : index->markets.bases)
        for (const fl::MarketGood& line : market.goods)
            if (index->goods.goods[static_cast<size_t>(line.good)].category == fl::GoodCategory::Commodity)
                asking += (line.minLevel > 0 || line.minRep > -1.0) ? 1 : 0;
    CHECK_EQ(asking, 0);
}

TEST(full_locked_connections_are_found)
{
    const fl::Index* index = Full();
    if (index == nullptr) return;
    int locked = 0, gates = 0, holes = 0, other = 0;
    for (const fl::Jump& jump : index->universe.jumps) {
        locked += jump.locked ? 1 : 0;
        gates += jump.kind == fl::JumpKind::Gate ? 1 : 0;
        holes += jump.kind == fl::JumpKind::Hole ? 1 : 0;
        other += jump.kind == fl::JumpKind::Other ? 1 : 0;
    }
    std::printf("    %zu connections: %d gates, %d jump holes; %d locked\n", index->universe.jumps.size(), gates, holes, locked);
    CHECK_EQ(other, 0);
    CHECK(gates > 0 && holes > 0);
    if (const raw::Install* files = raw::Files()) {
        size_t leading = 0;
        for (const std::pair<std::string, raw::Section>& object : files->objects)
            leading += object.second.Value("goto").empty() ? 0 : 1;
        CHECK_EQ(index->universe.jumps.size(), leading);
        CHECK_EQ(locked, files->lockedGates);  // one for each locked_gate line in initialworld.ini
    }
}

TEST(full_hop_counts_equal_the_games_shortest_paths)
{
    const fl::Index* index = Full();
    if (index == nullptr) return;
    fl::JumpFilter filter;
    filter.avoidLocked = true;
    const fl::HopTable hops = fl::CountHops(index->universe, filter);
    const std::vector<GamePath> paths = GamePaths(*index, "systems_shortest_path.ini");
    const Comparison result = Compare(*index, paths, [&](int from, int to) { return hops.Count(from, to); });
    std::printf("    %d pairs: %d equal, %d differ, %d not reachable for us\n", result.pairs, result.equal, result.differ, result.unreachable);
    CHECK_EQ(result.unknownSystem, 0);
    CHECK_EQ(result.differ, 0);
    CHECK_EQ(result.equal + result.unreachable, result.pairs);
    CHECK_EQ(result.unreachableElsewhere, 0);  // those all start in a system with only locked exits
    CHECK(result.equal > result.unreachable);

    // Every step of every path in the table is a connection we know.
    int missing = 0;
    for (const GamePath& path : paths)
        for (size_t i = 0; i + 1 < path.systems.size(); ++i) {
            bool found = false;
            for (const fl::Jump& jump : index->universe.jumps)
                found = found || (jump.from == path.systems[i] && jump.to == path.systems[i + 1]);
            missing += found ? 0 : 1;
        }
    CHECK_EQ(missing, 0);
}

TEST(full_gates_only_equals_the_games_legal_paths)
{
    const fl::Index* index = Full();
    if (index == nullptr) return;
    fl::JumpFilter filter;
    filter.gatesOnly = true;
    filter.avoidLocked = true;
    const fl::HopTable hops = fl::CountHops(index->universe, filter);
    const Comparison result = Compare(*index, GamePaths(*index, "shortest_legal_path.ini"),
                                      [&](int from, int to) { return hops.Count(from, to); });
    std::printf("    %d pairs: %d equal, %d differ, %d not reachable for us\n", result.pairs, result.equal, result.differ, result.unreachable);
    CHECK(result.pairs > 0);
    CHECK_EQ(result.equal, result.pairs);
}

TEST(full_jump_holes_alone_equal_the_games_illegal_paths)
{
    const fl::Index* index = Full();
    if (index == nullptr) return;
    const size_t count = index->universe.systems.size();
    const std::vector<int> hops = HopsWhere(index->universe, [](const fl::Jump& jump) { return jump.kind == fl::JumpKind::Hole && !jump.locked; });
    const Comparison result = Compare(*index, GamePaths(*index, "shortest_illegal_path.ini"), [&](int from, int to) {
        return hops[static_cast<size_t>(from) * count + static_cast<size_t>(to)];
    });
    std::printf("    %d pairs: %d equal, %d differ, %d not reachable for us\n", result.pairs, result.equal, result.differ, result.unreachable);
    CHECK_EQ(result.unknownSystem, 0);
    CHECK_EQ(result.differ, 0);
    CHECK_EQ(result.unreachableElsewhere, 0);
    CHECK(result.equal > result.unreachable);
}

TEST(full_infocards_are_plain_text)
{
    const fl::Index* index = Full();
    if (index == nullptr) return;
    const int gold = index->goods.FindEquipment("commodity_gold");
    CHECK(gold >= 0);
    if (gold < 0) return;
    const std::string card = index->resources->Infocard(index->goods.equipment[static_cast<size_t>(gold)].idsInfo);
    std::printf("    gold: %.70s...\n", card.c_str());
    CHECK(card.size() > 40);
    CHECK(card.find('<') == std::string::npos);
    CHECK(card.find("&amp;") == std::string::npos);

    int systemsWithCard = 0;
    for (const fl::System& system : index->universe.systems)
        systemsWithCard += (system.idsInfo != 0 && !index->resources->Infocard(system.idsInfo).empty()) ? 1 : 0;
    std::printf("    %d of %zu systems have an infocard\n", systemsWithCard, index->universe.systems.size());
    CHECK(systemsWithCard > 40);
}


TEST(full_every_price_is_what_the_files_say_less_what_is_behind_the_point)
{
    const fl::Index* index = Full();
    if (index == nullptr) return;
    int lines = 0, wrong = 0, below = 0;
    for (size_t b = 0; b < index->markets.bases.size(); ++b)
        for (const fl::MarketGood& line : index->markets.bases[b].goods) {
            const fl::Good& good = index->goods.goods[static_cast<size_t>(line.good)];
            if (good.category == fl::GoodCategory::Ship)
                continue;  // its price is its parts'
            const double onPaper = good.price * line.multiplier, price = index->PriceAt(static_cast<int>(b), line.good);
            ++lines;
            // Whole, and never more than on paper. A whole price on paper can be one less: the game's 1.3 is a little below 1.3.
            wrong += price != std::floor(price) || price > onPaper + 1e-6 || price < onPaper - 1.0 - 1e-6;
            below += std::round(onPaper) != price;
        }
    std::printf("    %d of %d prices are a credit below the nearest whole number\n", below, lines);
    CHECK_EQ(wrong, 0);
    CHECK(below > 0);
}

TEST(full_routes_are_found_and_make_sense)
{
    const fl::Index* index = Full();
    if (index == nullptr) return;
    fl::RouteQuery query;
    query.cargo = 100;
    query.limit = 100000;
    const auto clock = [] { return std::chrono::steady_clock::now(); };
    const auto since = [&](std::chrono::steady_clock::time_point start) {
        return std::chrono::duration<double, std::milli>(clock() - start).count();
    };
    auto started = clock();
    const std::vector<fl::Route> routes = fl::FindRoutes(*index, query);
    std::printf("    %zu one-way routes for a hold of 100, found in %.1f ms\n", routes.size(), since(started));
    CHECK(routes.size() > 1000);
    int wrong = 0;
    for (size_t i = 0; i < routes.size(); ++i) {
        const fl::Leg& leg = routes[i].out;
        const fl::MarketGood* bought = index->Offer(leg.buyBase, leg.good);
        const bool ok = bought != nullptr && bought->sells && index->Offer(leg.sellBase, leg.good) != nullptr &&
                        leg.sellPrice > leg.buyPrice && leg.units == 100 && leg.jumps >= 0 && routes[i].profit > 0.0 &&
                        (i == 0 || routes[i - 1].profit >= routes[i].profit);
        wrong += ok ? 0 : 1;
    }
    CHECK_EQ(wrong, 0);
    if (!routes.empty()) {
        const fl::Leg& best = routes[0].out;
        std::printf("    best: %s, %s -> %s, %d jumps, %.0f credits\n", index->goodNames[static_cast<size_t>(best.good)].c_str(),
                    index->baseNames[static_cast<size_t>(best.buyBase)].c_str(), index->baseNames[static_cast<size_t>(best.sellBase)].c_str(),
                    best.jumps, routes[0].profit);
    }

    query.roundTrip = true;
    started = clock();
    const std::vector<fl::Route> trips = fl::FindRoutes(*index, query);
    std::printf("    %zu round trips, found in %.1f ms\n", trips.size(), since(started));
    CHECK(trips.size() > 100);
    CHECK(!trips.empty() && !routes.empty() && trips[0].profit >= routes[0].profit);
}

TEST(full_search_finds_what_the_game_calls_things)
{
    const fl::Index* index = Full();
    if (index == nullptr) return;
    const std::vector<int> found = fl::SearchGoods(*index, "diamonds");
    CHECK(!found.empty());
    const fl::GoodListings diamonds = fl::WhoTrades(*index, index->goods.FindGood("commodity_diamonds"));
    CHECK(!diamonds.sellers.empty());
    CHECK(!diamonds.buyers.empty());
    CHECK(!fl::SearchBases(*index, "manhattan").empty());
}

// --- a real player's saves ---------------------------------------------------------------------
// For every [Good] of the goods files, read there by plain string work: the index has it, with the icon that is written there (a
// ship package with its hull's), and that file can be read. How many there are hangs on the mods of the day, so it is printed.
TEST(full_every_icon_a_good_names_can_be_read)
{
    const fl::Index* index = Full();
    if (index == nullptr)
        return;
    const raw::Install* files = raw::Files();
    if (files == nullptr)
        return;
    const auto path = [&](const std::string& written) { return raw::Small((index->files.dataDir / written).lexically_normal().u8string()); };
    std::map<std::string, std::string> wanted;  // each icon's file, and the first good that has it
    int naming = 0, borrowing = 0, astray = 0;
    for (const std::pair<const std::string, raw::Section>& good : files->goods) {
        std::string icon = good.second.Value("item_icon");
        naming += icon.empty() ? 0 : 1;
        const auto hull = files->goods.find(raw::Small(good.second.Value("hull")));
        if (icon.empty() && hull != files->goods.end()) {
            icon = hull->second.Value("item_icon");
            borrowing += icon.empty() ? 0 : 1;
        }
        if (!icon.empty())
            wanted.emplace(path(icon), good.first);
        const int at = index->goods.FindGood(good.first), picture = at >= 0 ? index->goodIcon[static_cast<size_t>(at)] : -1;
        const std::string has = picture >= 0 ? raw::Small(index->iconFiles[static_cast<size_t>(picture)].u8string()) : std::string();
        if (has != (icon.empty() ? std::string() : path(icon)) && ++astray <= 20)
            std::printf("    %s has the picture '%s', by the files '%s'\n", good.first.c_str(), has.c_str(), icon.c_str());
    }
    CHECK_EQ(astray, 0);
    CHECK_EQ(index->goodIcon.size(), index->goods.goods.size());
    CHECK_EQ(index->iconFiles.size(), wanted.size());

    int unreadable = 0, transparent = 0;
    std::map<std::string, int> sizes;
    for (const fs::path& file : index->iconFiles) {
        fl::Image image;
        std::string error;
        if (!fl::LoadItemIcon(file, &image, &error) || image.width <= 0 || image.height <= 0 ||
            image.rgba.size() != static_cast<size_t>(image.width) * static_cast<size_t>(image.height) * 4) {
            ++unreadable;
            std::printf("    cannot be read: %s, the icon of %s: %s\n", file.filename().u8string().c_str(), wanted[raw::Small(file.u8string())].c_str(), error.c_str());
            continue;
        }
        ++sizes[std::to_string(image.width) + " x " + std::to_string(image.height)];
        for (size_t i = 3; i < image.rgba.size(); i += 4)
            transparent += image.rgba[i] != 255;
    }
    std::printf("    %zu goods: %d name an icon, %d ships have their hull's; %zu icons, %d cannot be read;", files->goods.size(), naming, borrowing, wanted.size(), unreadable);
    for (const std::pair<const std::string, int>& size : sizes)
        std::printf(" %d of %s", size.second, size.first.c_str());
    std::printf("\n");
    CHECK_EQ(unreadable, 0);
    CHECK_EQ(transparent, 0);
    CHECK(naming > 0 && borrowing > 0);
}

// Runs only when FLHDE_SAVES names the folder with the saves of that install (and FLHDE_DIR the
// install). The saves are only read.
TEST(full_data_the_newest_save_names_only_things_the_install_has)
{
    char* dir = nullptr;
    size_t length = 0;
    const bool named = _dupenv_s(&dir, &length, "FLHDE_SAVES") == 0 && dir != nullptr && *dir != '\0';
    const fs::path folder = named ? fs::path(dir) : fs::path();
    std::free(dir);
    if (!named) {
        testing::Skip("FLHDE_SAVES is not set");
        return;
    }
    const fl::Index* index = Full();
    if (index == nullptr)
        return;

    fl::SaveFile newest;
    CHECK(fl::NewestSave(folder, &newest));
    fl::Visited visited;
    std::string error;
    CHECK(fl::LoadVisited(newest.path, &visited, &error));

    // Every hash in the save is the nickname of something in the install.
    std::unordered_set<uint32_t> systems, bases, holes;
    for (const fl::System& system : index->universe.systems) systems.insert(fl::CreateId(system.nickname));
    for (const fl::Base& base : index->universe.bases) bases.insert(fl::CreateId(base.nickname));
    for (const fl::Jump& jump : index->universe.jumps)
        if (jump.kind == fl::JumpKind::Hole) holes.insert(fl::CreateId(jump.nickname));
    size_t strangers = 0;
    for (const uint32_t id : visited.systems) strangers += systems.count(id) == 0;
    for (const uint32_t id : visited.bases) strangers += bases.count(id) == 0;
    for (const uint32_t id : visited.holes) strangers += holes.count(id) == 0;
    CHECK_EQ(strangers, size_t(0));
    CHECK(!visited.systems.empty());

    const fl::Known known = fl::MakeKnown(index->universe, visited);
    const auto count = [](const std::vector<char>& flags) {
        size_t n = 0;
        for (const char flag : flags) n += flag != 0;
        return n;
    };
    CHECK_EQ(count(known.bases), visited.bases.size());
    CHECK(count(known.systems) >= visited.systems.size());

    fl::RouteQuery query;
    query.cargo = 100;
    query.limit = 1000000;
    const size_t everything = fl::FindRoutes(*index, query).size();
    query.known = &known;
    const std::vector<fl::Route> routes = fl::FindRoutes(*index, query);
    CHECK(routes.size() < everything);
    for (const fl::Route& route : routes)
        CHECK(known.Base(route.out.buyBase) && known.Base(route.out.sellBase));
    std::printf("    %s: %zu systems, %zu bases, %zu jump holes; known: %zu systems, %zu bases, %zu of %zu connections; "
                "%zu routes for a hold of 100 (of %zu), %zu goods listed, %zu bases in the list\n",
                newest.path.filename().u8string().c_str(), visited.systems.size(), visited.bases.size(), visited.holes.size(),
                count(known.systems), count(known.bases), count(known.jumps), known.jumps.size(), routes.size(), everything,
                fl::SearchGoods(*index, "", &known).size(), fl::SearchBases(*index, "", &known).size());
}
