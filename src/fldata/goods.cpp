#include "goods.h"

#include "ini_reader.h"
#include "landing.h"

namespace fl {
namespace {

GoodCategory ParseCategory(std::string_view text)
{
    if (EqualsNoCase(text, "commodity")) return GoodCategory::Commodity;
    if (EqualsNoCase(text, "equipment")) return GoodCategory::Equipment;
    if (EqualsNoCase(text, "shiphull")) return GoodCategory::ShipHull;
    if (EqualsNoCase(text, "ship")) return GoodCategory::Ship;
    return GoodCategory::Unknown;
}

int Lookup(const std::unordered_map<std::string, int>& index, std::string_view nickname)
{
    const auto found = index.find(ToLower(nickname));
    return found != index.end() ? found->second : -1;
}

// Adds to the index; false if the nickname is already there (the first definition is the one kept).
bool Claim(std::unordered_map<std::string, int>* index, std::string_view nickname, size_t position)
{
    return index->emplace(ToLower(nickname), static_cast<int>(position)).second;
}

}  // namespace

int GoodsData::FindGood(std::string_view nickname) const { return Lookup(goodIndex, nickname); }
int GoodsData::FindEquipment(std::string_view nickname) const { return Lookup(equipmentIndex, nickname); }
int GoodsData::FindShip(std::string_view nickname) const { return Lookup(shipIndex, nickname); }

bool LoadGoods(const GameFiles& files, GoodsData* out, std::string* error)
{
    *out = GoodsData();
    if (error != nullptr)
        error->clear();
    std::string reason;

    for (const std::filesystem::path& path : files.goods) {
        IniFile ini;
        if (!LoadIni(path, &ini, &reason)) {
            out->warnings.push_back(reason);
            continue;
        }
        for (const IniSection& section : ini.sections) {
            if (!section.Is("Good") || section.Str("nickname").empty())
                continue;
            Good good;
            good.nickname = std::string(section.Str("nickname"));
            good.category = ParseCategory(section.Str("category"));
            good.price = section.Num("price", 0.0);
            good.equipment = std::string(section.Str("equipment"));
            good.ship = std::string(section.Str("ship"));
            good.hull = std::string(section.Str("hull"));
            good.icon = std::string(section.Str("item_icon"));
            for (const IniEntry* addon : section.All("addon")) {
                if (addon->Str().empty())
                    continue;
                Good::Addon fitted;
                fitted.good = std::string(addon->Str(0));
                fitted.count = static_cast<int>(addon->Int(2, 1));  // addon = what, hardpoint, how many
                good.addons.push_back(std::move(fitted));
            }
            if (!Claim(&out->goodIndex, good.nickname, out->goods.size())) {
                out->warnings.push_back("good " + good.nickname + " is defined more than once; the first definition is used");
                continue;
            }
            out->goods.push_back(std::move(good));
        }
    }

    // Every kind of equipment sits in its own kind of section; all of them carry a nickname.
    for (const std::filesystem::path& path : files.equipment) {
        IniFile ini;
        if (!LoadIni(path, &ini, &reason)) {
            out->warnings.push_back(reason);
            continue;
        }
        for (const IniSection& section : ini.sections) {
            if (section.Str("nickname").empty())
                continue;
            Equipment item;
            item.nickname = std::string(section.Str("nickname"));
            item.kind = section.name;
            item.idsName = static_cast<uint32_t>(section.Int("ids_name", 0));
            item.idsInfo = static_cast<uint32_t>(section.Int("ids_info", 0));
            item.volume = section.Num("volume", 0.0);
            if (!Claim(&out->equipmentIndex, item.nickname, out->equipment.size())) {
                out->warnings.push_back("equipment " + item.nickname + " is defined more than once; the first definition is used");
                continue;
            }
            out->equipment.push_back(std::move(item));
        }
    }

    for (const std::filesystem::path& path : files.ships) {
        IniFile ini;
        if (!LoadIni(path, &ini, &reason)) {
            out->warnings.push_back(reason);
            continue;
        }
        for (const IniSection& section : ini.sections) {
            if (!section.Is("Ship") || section.Str("nickname").empty())
                continue;
            Ship ship;
            ship.nickname = std::string(section.Str("nickname"));
            ship.idsName = static_cast<uint32_t>(section.Int("ids_name", 0));
            ship.idsInfo = static_cast<uint32_t>(section.Int("ids_info", 0));
            ship.holdSize = static_cast<int>(section.Int("hold_size", 0));
            ship.hullPoints = section.Num("hit_pts");
            for (const IniEntry* entry : section.All("mission_property"))
                ship.docks |= DocksFor(entry->Str());
            if (!Claim(&out->shipIndex, ship.nickname, out->ships.size())) {
                out->warnings.push_back("ship " + ship.nickname + " is defined more than once; the first definition is used");
                continue;
            }
            out->ships.push_back(std::move(ship));
        }
    }

    if (out->goods.empty()) {
        if (error != nullptr)
            *error = files.goods.empty() ? "freelancer.ini names no goods file" : "no goods could be read (" + reason + ")";
        return false;
    }
    return true;
}

}  // namespace fl
