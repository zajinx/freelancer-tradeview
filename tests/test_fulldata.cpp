// Checks against a real install. They run only when the environment variable FLHDE_DIR names
// one (the folder that holds EXE and DATA); otherwise each reports itself as skipped.
// Nothing is written to the install: every file is opened for reading only.
//
// The numbers here were read off a Freelancer: HD Edition install by other means (a separate
// script over the same files, and the game's own shortest-path tables), not by this library.
#include "testing.h"
#include "fulldata.h"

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

double Price(const fl::Index& index, const char* base, const char* good)
{
    return index.PriceAt(index.universe.FindBase(base), index.goods.FindGood(good));
}

bool Sells(const fl::Index& index, const char* base, const char* good)
{
    const fl::MarketGood* line = index.Offer(index.universe.FindBase(base), index.goods.FindGood(good));
    return line != nullptr && line->sells;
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

TEST(full_universe_has_the_known_number_of_systems_and_bases)
{
    const fl::Index* index = Full();
    if (index == nullptr) return;
    CHECK_EQ(index->universe.systems.size(), size_t(53));
    CHECK_EQ(index->universe.bases.size(), size_t(198));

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

TEST(full_markets_cover_the_known_number_of_bases)
{
    const fl::Index* index = Full();
    if (index == nullptr) return;
    int withCommodities = 0, commodityLines = 0, commodities = 0;
    for (const fl::BaseMarket& market : index->markets.bases) {
        int lines = 0;
        for (const fl::MarketGood& line : market.goods)
            lines += index->goods.goods[static_cast<size_t>(line.good)].category == fl::GoodCategory::Commodity ? 1 : 0;
        withCommodities += lines != 0 ? 1 : 0;
        commodityLines += lines;
    }
    for (const fl::Good& good : index->goods.goods)
        commodities += good.category == fl::GoodCategory::Commodity ? 1 : 0;
    CHECK_EQ(withCommodities, 178);
    CHECK_EQ(commodityLines, 1994);
    CHECK_EQ(commodities, 40);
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

TEST(full_prices_match_values_read_off_the_files_by_hand)
{
    const fl::Index* index = Full();
    if (index == nullptr) return;
    // Planet Manhattan: gold 425 x 2, boron 120 x 1.3, water 30 x 0.5. The boron is 155 and not 156: see TraderPrice.
    CHECK_NEAR(Price(*index, "Li01_01_Base", "commodity_gold"), 850.0, 1e-6);
    CHECK(!Sells(*index, "Li01_01_Base", "commodity_gold"));
    CHECK_NEAR(Price(*index, "Li01_01_Base", "commodity_boron"), 155.0, 1e-6);
    CHECK(Sells(*index, "Li01_01_Base", "commodity_boron"));
    CHECK_NEAR(Price(*index, "Li01_01_Base", "commodity_water"), 15.0, 1e-6);
    // Planet New London: gold x 1.08, diamonds 660 x 1.6.
    CHECK_NEAR(Price(*index, "Br01_01_Base", "commodity_gold"), 459.0, 1e-6);
    CHECK(Sells(*index, "Br01_01_Base", "commodity_gold"));
    CHECK_NEAR(Price(*index, "Br01_01_Base", "commodity_diamonds"), 1056.0, 1e-6);
    // Planet New Tokyo: diamonds x 2.5, niobium x 1.6.
    CHECK_NEAR(Price(*index, "Ku01_01_Base", "commodity_diamonds"), 1650.0, 1e-6);
    CHECK(!Sells(*index, "Ku01_01_Base", "commodity_diamonds"));
    CHECK_NEAR(Price(*index, "Ku01_01_Base", "commodity_niobium"), 512.0, 1e-6);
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
    CHECK(lines > 10000);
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
    CHECK_EQ(index->universe.jumps.size(), size_t(232));
    CHECK_EQ(locked, 28);  // one for each locked_gate line in initialworld.ini
    CHECK_EQ(gates, 92);
    CHECK_EQ(holes, 140);
    CHECK_EQ(other, 0);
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
    CHECK_EQ(result.pairs, 2079);
    CHECK_EQ(result.unknownSystem, 0);
    CHECK_EQ(result.differ, 0);
    CHECK_EQ(result.equal, 2034);
    CHECK_EQ(result.unreachableElsewhere, 0);  // the other 45 all start in a system with only locked exits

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
    CHECK_EQ(result.pairs, 1225);
    CHECK_EQ(result.equal, 1225);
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
    CHECK_EQ(result.pairs, 2071);
    CHECK_EQ(result.differ, 0);
    CHECK_EQ(result.unreachableElsewhere, 0);
    CHECK(result.equal > 2000);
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
// The counts come from a separate script over the same goods files: 72 different icon files, all
// of them 64 x 64; 937 goods name one and the 31 ship packages borrow their hull's.
TEST(full_every_icon_a_good_names_can_be_read)
{
    const fl::Index* index = Full();
    if (index == nullptr)
        return;
    CHECK_EQ(index->iconFiles.size(), size_t(72));
    int unreadable = 0, otherSize = 0, transparent = 0;
    std::string firstProblem;
    for (const fs::path& file : index->iconFiles) {
        fl::Image image;
        std::string error;
        if (!fl::LoadItemIcon(file, &image, &error)) {
            if (unreadable++ == 0)
                firstProblem = file.filename().string() + ": " + error;
            continue;
        }
        otherSize += image.width != 64 || image.height != 64;
        for (size_t i = 3; i < image.rgba.size(); i += 4)
            transparent += image.rgba[i] != 255;
    }
    if (unreadable != 0)
        std::printf("    first icon that could not be read: %s\n", firstProblem.c_str());
    CHECK_EQ(unreadable, 0);
    CHECK_EQ(otherSize, 0);
    CHECK_EQ(transparent, 0);
    int withPicture = 0;
    for (const int icon : index->goodIcon)
        withPicture += icon >= 0;
    CHECK_EQ(index->goodIcon.size(), index->goods.goods.size());
    CHECK_EQ(withPicture, 968);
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
