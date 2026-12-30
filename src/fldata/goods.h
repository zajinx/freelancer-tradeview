#pragma once

#include <cstdint>
#include <string>
#include <string_view>
#include <unordered_map>
#include <vector>

#include "universe.h"

namespace fl {

enum class GoodCategory { Commodity, Equipment, ShipHull, Ship, Unknown };

// Something a base can trade. A good says what it costs; what it *is* (name, size) sits in the
// equipment or ship entry it points at.
struct Good {
    struct Addon {
        std::string good;
        int count = 1;
    };

    std::string nickname;
    GoodCategory category = GoodCategory::Unknown;
    double price = 0.0;         // as written; a ship package has none of its own
    std::string equipment;      // commodity, equipment: the equipment entry
    std::string ship;           // ship hull: the ship entry
    std::string hull;           // ship package: the hull good
    std::vector<Addon> addons;  // ship package: what comes fitted
    std::string icon;           // item_icon as written: a .3db file under the data folder; a ship package has none
};

struct Equipment {
    std::string nickname;
    std::string kind;  // the section it came from: Commodity, Gun, Engine, ...
    uint32_t idsName = 0;
    uint32_t idsInfo = 0;
    double volume = 0.0;  // cargo units each
};

struct Ship {
    std::string nickname;
    uint32_t idsName = 0;
    uint32_t idsInfo = 0;
    int holdSize = 0;
    double hullPoints = 0.0;  // hit_pts, what its hull can take; 0 if the file does not say
    unsigned docks = 0;       // what it may dock with: bits of Dock (landing.h); 0 if the file does not say
};

struct GoodsData {
    std::vector<Good> goods;
    std::vector<Equipment> equipment;
    std::vector<Ship> ships;
    std::vector<std::string> warnings;

    // -1 if there is none; case-insensitive.
    int FindGood(std::string_view nickname) const;
    int FindEquipment(std::string_view nickname) const;
    int FindShip(std::string_view nickname) const;

    // Filled by LoadGoods; lower-cased nickname to index.
    std::unordered_map<std::string, int> goodIndex, equipmentIndex, shipIndex;
};

bool LoadGoods(const GameFiles& files, GoodsData* out, std::string* error);

}  // namespace fl
