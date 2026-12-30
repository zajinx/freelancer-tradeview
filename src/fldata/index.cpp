#include "index.h"

#include <algorithm>
#include <chrono>
#include <string_view>
#include <utility>

#include "ini_reader.h"

namespace fl {
namespace {

void Gather(std::vector<std::string>* all, const std::vector<std::string>& some)
{
    all->insert(all->end(), some.begin(), some.end());
}

std::string NameOr(const Resources& resources, uint32_t id, const std::string& fallback)
{
    std::string name = id != 0 ? resources.Name(id) : std::string();
    return name.empty() ? fallback : name;
}

// Nothing in it that can be seen: spaces of any kind, the one that does not break (C2 A0) among them.
bool Blank(std::string_view name)
{
    for (size_t i = 0; i < name.size(); ++i) {
        if (name.compare(i, 2, "\xC2\xA0") == 0)
            ++i;
        else if (std::string_view(" \t\r\n\v\f").find(name[i]) == std::string_view::npos)
            return false;
    }
    return true;
}

// Which infocard carries on where another one ends. The game opens this file by its fixed path:
// freelancer.ini does not mention it.
void LoadInfocardMap(const GameFiles& files, std::unordered_map<uint32_t, uint32_t>* sequels, std::vector<std::string>* warnings)
{
    IniFile ini;
    std::string reason;
    if (!LoadIni(files.dataDir / "INTERFACE" / "infocardmap.ini", &ini, &reason)) {
        warnings->push_back(reason);
        return;
    }
    for (const IniSection& section : ini.sections)
        if (section.Is("InfocardMapTable"))
            for (const IniEntry* entry : section.All("Map"))
                sequels->emplace(static_cast<uint32_t>(entry->Int(0, 0)), static_cast<uint32_t>(entry->Int(1, 0)));
}

// Fills everything in the index that is about factions, once the rest of it is there. Names of
// factions that do not exist are warned about only where there are factions at all: without them
// the one missing file has been reported, and every base and system would add a line of its own.
void AddFactions(Index* index, const std::unordered_map<std::string, int>& goodForEquipment, std::vector<std::string>* warnings)
{
    const Factions& factions = index->factions;
    const bool any = !factions.factions.empty();

    for (const Faction& faction : factions.factions) {
        // One faction's name in the game is a single space: that is none.
        const std::string name = NameOr(*index->resources, faction.idsName, std::string());
        index->factionNames.push_back(Blank(name) ? std::string() : name);
    }

    for (const Base& base : index->universe.bases) {
        const int owner = base.owner.empty() ? -1 : factions.Find(base.owner);
        if (owner < 0 && any && !base.owner.empty())
            warnings->push_back("base " + base.nickname + " belongs to unknown faction '" + base.owner + "'");
        index->baseOwner.push_back(owner);
    }

    for (const System& system : index->universe.systems) {
        std::vector<int> flying;
        for (const std::string& nickname : system.factions) {
            const int faction = factions.Find(nickname);
            if (faction >= 0)
                flying.push_back(faction);
            else if (any)
                warnings->push_back("unknown faction '" + nickname + "' flies in " + system.nickname + "; left out");
        }
        std::sort(flying.begin(), flying.end());
        index->systemFactions.push_back(std::move(flying));
    }

    index->goodScans.resize(index->goods.goods.size());
    for (size_t i = 0; i < factions.factions.size(); ++i) {
        for (const Faction::Wanted& wanted : factions.factions[i].scansFor) {
            // In the game's own files a commodity's good and its equipment entry have the same
            // nickname, so they do not tell which of the two is meant here. Either will do.
            int good = index->goods.FindGood(wanted.commodity);
            if (good < 0) {
                const auto carried = goodForEquipment.find(ToLower(wanted.commodity));
                good = carried != goodForEquipment.end() ? carried->second : -1;
            }
            if (good < 0) {
                warnings->push_back("faction " + factions.factions[i].nickname + " scans for unknown good '" + wanted.commodity + "'; left out");
                continue;
            }
            std::vector<Index::Scan>& scans = index->goodScans[static_cast<size_t>(good)];
            const int faction = static_cast<int>(i);
            if (!scans.empty() && scans.back().faction == faction)  // listed twice: the keener line counts
                scans.back().keenness = std::max(scans.back().keenness, wanted.keenness);
            else
                scans.push_back({faction, wanted.keenness});
        }
    }
}

// The ids of the thing a good stands for: its equipment, or the ship behind a hull or a package.
uint32_t NameIdOf(const GoodsData& goods, const Good& good)
{
    if (good.category == GoodCategory::Ship || good.category == GoodCategory::ShipHull) {
        const Good* hull = &good;
        if (good.category == GoodCategory::Ship) {
            const int index = goods.FindGood(good.hull);
            if (index < 0)
                return 0;
            hull = &goods.goods[static_cast<size_t>(index)];
        }
        const int ship = goods.FindShip(hull->ship);
        return ship >= 0 ? goods.ships[static_cast<size_t>(ship)].idsName : 0;
    }
    const int item = goods.FindEquipment(good.equipment);
    return item >= 0 ? goods.equipment[static_cast<size_t>(item)].idsName : 0;
}

}  // namespace

std::string FactionInWords(const Index& index, int faction, bool begins)
{
    std::string name = faction >= 0 && static_cast<size_t>(faction) < index.factionNames.size() ? index.factionNames[static_cast<size_t>(faction)] : std::string();
    if (name.empty()) {
        name = kUnknownFaction;
        if (begins)
            name[0] = 'A';
    }
    return name;
}

std::string TheFaction(const Index& index, int faction)
{
    const std::string name = FactionInWords(index, faction);
    return name == kUnknownFaction || name.compare(0, 4, "The ") == 0 ? name : "the " + name;
}

const MarketGood* Index::Offer(int base, int good) const
{
    if (base < 0 || static_cast<size_t>(base) >= markets.bases.size())
        return nullptr;
    for (const MarketGood& line : markets.bases[static_cast<size_t>(base)].goods)
        if (line.good == good)
            return &line;
    return nullptr;
}

AskedPrices::AskedPrices(std::vector<One> prices) : prices_(std::move(prices))
{
    std::sort(prices_.begin(), prices_.end(), [](const One& a, const One& b) { return a.base != b.base ? a.base < b.base : a.good < b.good; });
}

const AskedPrices::One* AskedPrices::Find(int base, int good) const
{
    const auto at = std::lower_bound(prices_.begin(), prices_.end(), std::make_pair(base, good),
                                     [](const One& one, const std::pair<int, int>& wanted) { return one.base != wanted.first ? one.base < wanted.first : one.good < wanted.second; });
    return at != prices_.end() && at->base == base && at->good == good ? &*at : nullptr;
}

double PriceNow(const Index& index, const AskedPrices* asked, int base, int good)
{
    const AskedPrices::One* const one = asked != nullptr ? asked->Find(base, good) : nullptr;
    return one != nullptr ? one->price : index.PriceAt(base, good);
}

double Index::PriceAt(int base, int good) const
{
    if (good < 0 || static_cast<size_t>(good) >= goodPrices.size())
        return 0.0;
    const double list = goodPrices[static_cast<size_t>(good)];
    const MarketGood* line = Offer(base, good);
    if (line == nullptr)
        return list;
    // The good's own price as the file has it, not the list price: that one is cut already. (A ship package has only that one.)
    const Good& one = goods.goods[static_cast<size_t>(good)];
    return TraderPrice(one.category == GoodCategory::Ship ? list : one.price, line->multiplier);
}

std::string Index::BaseDescription(int base) const
{
    if (base < 0 || static_cast<size_t>(base) >= universe.bases.size())
        return {};
    return CardText(universe.bases[static_cast<size_t>(base)].idsInfo);
}

std::string Index::CardText(uint32_t card) const
{
    if (resources == nullptr || card == 0)
        return {};
    std::string text = resources->Infocard(card);
    const auto sequel = infocardSequel.find(card);
    const std::string rest = sequel != infocardSequel.end() ? resources->Infocard(sequel->second) : std::string();
    if (!text.empty() && !rest.empty())
        text += "\n\n";
    return text + rest;
}

bool BuildIndex(const std::filesystem::path& exeDir, Index* out, std::string* error)
{
    const auto started = std::chrono::steady_clock::now();
    *out = Index();

    if (!LocateGameFiles(exeDir, &out->files, error))
        return false;
    if (!LoadUniverse(out->files, &out->universe, error))
        return false;
    if (!LoadGoods(out->files, &out->goods, error))
        return false;
    if (!LoadMarkets(out->files, out->universe, out->goods, &out->markets, error))
        return false;

    out->resources = std::make_shared<Resources>();
    std::vector<std::string> resourceWarnings;
    out->resources->Load(out->files.resourceDlls, &resourceWarnings);

    Gather(&out->warnings, out->universe.warnings);
    Gather(&out->warnings, out->goods.warnings);
    Gather(&out->warnings, out->markets.warnings);
    Gather(&out->warnings, resourceWarnings);

    // Who owns and flies what is extra: an install without usable faction data can still trade.
    std::string reason;
    if (!LoadFactions(out->files, &out->factions, &reason))
        out->warnings.push_back("no factions: " + reason);
    Gather(&out->warnings, out->factions.warnings);
    LoadInfocardMap(out->files, &out->infocardSequel, &out->warnings);

    const Resources& resources = *out->resources;
    const GoodsData& goods = out->goods;

    for (const System& system : out->universe.systems)
        out->systemNames.push_back(NameOr(resources, system.idsName, system.nickname));
    for (const Base& base : out->universe.bases)
        out->baseNames.push_back(NameOr(resources, base.idsName, base.nickname));

    // What a fitted item costs: an add-on names the equipment, and the good for it carries the price.
    std::unordered_map<std::string, int> goodForEquipment;
    for (size_t i = 0; i < goods.goods.size(); ++i)
        if (!goods.goods[i].equipment.empty())
            goodForEquipment.emplace(ToLower(goods.goods[i].equipment), static_cast<int>(i));

    for (const Good& good : goods.goods) {
        out->goodNames.push_back(NameOr(resources, NameIdOf(goods, good), good.nickname));

        double price = TraderPrice(good.price, 1.0);
        double volume = 0.0;
        if (good.category == GoodCategory::Ship) {
            const int hull = goods.FindGood(good.hull);
            // The dealer's total: every part at its own whole price.
            price = hull >= 0 ? TraderPrice(goods.goods[static_cast<size_t>(hull)].price, 1.0) : 0.0;
            for (const Good::Addon& addon : good.addons) {
                const auto fitted = goodForEquipment.find(ToLower(addon.good));
                if (fitted != goodForEquipment.end())
                    price += TraderPrice(goods.goods[static_cast<size_t>(fitted->second)].price, 1.0) * addon.count;
            }
        } else if (good.category != GoodCategory::ShipHull) {
            const int item = goods.FindEquipment(good.equipment);
            if (item >= 0)
                volume = goods.equipment[static_cast<size_t>(item)].volume;
        }
        out->goodPrices.push_back(price);
        out->goodVolumes.push_back(volume);
    }

    AddFactions(out, goodForEquipment, &out->warnings);

    // The pictures: each file once, however the goods spell its path.
    std::unordered_map<std::string, int> iconIndex;
    out->goodIcon.assign(goods.goods.size(), -1);
    for (size_t i = 0; i < goods.goods.size(); ++i) {
        const std::string& written = goods.goods[i].icon;
        if (written.empty())
            continue;
        std::string key = ToLower(written);
        for (char& c : key)
            if (c == '/')
                c = '\\';
        const auto found = iconIndex.find(key);
        if (found != iconIndex.end()) {
            out->goodIcon[i] = found->second;
            continue;
        }
        // Paths in the ini files are Latin-1 bytes with backslashes.
        std::wstring wide;
        for (const char c : written)
            wide.push_back(static_cast<wchar_t>(static_cast<unsigned char>(c)));
        out->goodIcon[i] = static_cast<int>(out->iconFiles.size());
        iconIndex.emplace(std::move(key), out->goodIcon[i]);
        out->iconFiles.push_back((out->files.dataDir / std::filesystem::path(wide)).lexically_normal());
    }
    // A ship package has no picture of its own: it is shown with its hull's.
    for (size_t i = 0; i < goods.goods.size(); ++i) {
        if (out->goodIcon[i] >= 0 || goods.goods[i].hull.empty())
            continue;
        const int hull = goods.FindGood(goods.goods[i].hull);
        if (hull >= 0)
            out->goodIcon[i] = out->goodIcon[static_cast<size_t>(hull)];
    }

    out->goodTraded.assign(goods.goods.size(), 0);
    for (const BaseMarket& market : out->markets.bases)
        for (const MarketGood& line : market.goods)
            out->goodTraded[static_cast<size_t>(line.good)] = 1;

    out->buildMilliseconds = std::chrono::duration<double, std::milli>(std::chrono::steady_clock::now() - started).count();
    return true;
}

}  // namespace fl
