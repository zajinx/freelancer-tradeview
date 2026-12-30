#pragma once

#include <filesystem>
#include <memory>
#include <string>
#include <unordered_map>
#include <vector>

#include "factions.h"
#include "goods.h"
#include "market.h"
#include "resources.h"
#include "universe.h"

namespace fl {

// Everything the trade tools need, read once from an install and held in memory.
struct Index {
    GameFiles files;
    Universe universe;
    GoodsData goods;
    Markets markets;
    std::shared_ptr<Resources> resources;  // kept open for infocards

    // Display names in UTF-8, one per entry of the matching list. Where the game has no name
    // for something, its nickname stands in.
    std::vector<std::string> systemNames;  // per Universe::systems
    std::vector<std::string> baseNames;    // per Universe::bases
    std::vector<std::string> goodNames;    // per GoodsData::goods

    std::vector<double> goodPrices;   // list price per good, in whole credits; a ship package is its hull plus what is fitted
    std::vector<double> goodVolumes;  // cargo units per good; 0 where it is not cargo
    std::vector<char> goodTraded;     // 1 where at least one base lists the good

    // The icon files the goods name, each once however it is spelled, and for every good which
    // of them is its picture (-1 for none). A ship package is shown with its hull's.
    std::vector<std::filesystem::path> iconFiles;
    std::vector<int> goodIcon;

    Factions factions;                             // none where the install has no usable faction data
    std::vector<std::string> factionNames;         // per faction: the game's name for it; empty where that is missing or blank, see FactionInWords
    std::vector<int> baseOwner;                    // per Universe::bases: a faction, -1 if it has none or names an unknown one
    std::vector<std::vector<int>> systemFactions;  // per Universe::systems: the factions that fly there, ascending

    // Per good: the factions that scan holds for it, ascending, each once.
    struct Scan {
        int faction = -1;
        int keenness = 0;  // see Faction::Wanted
    };
    std::vector<std::vector<Scan>> goodScans;

    // infocardmap.ini: the card that carries on where another one ends.
    std::unordered_map<uint32_t, uint32_t> infocardSequel;

    std::vector<std::string> warnings;  // everything the loaders left out, gathered
    double buildMilliseconds = 0.0;

    // The base's market line for a good, or null if the base does not list it.
    const MarketGood* Offer(int base, int good) const;
    // What one unit costs (or fetches) at a base, in whole credits: see TraderPrice. Where the base does not list the
    // good, its list price. By the game's files: what is asked now is PriceNow.
    double PriceAt(int base, int good) const;
    // What the game's infocard says about a base, UTF-8: the facts, then after an empty line the
    // story, where infocardmap.ini joins the two. Empty if there is no text.
    std::string BaseDescription(int base) const;
    std::string CardText(uint32_t card) const;  // an infocard with its sequel, if it has one; empty if there is no such card
};

// What the traders of the running game ask at one moment where that is not what its files say: set there by the plugin, and read back
// (economy = on; tv::data::GetPricesInForce decides what goes in here). Whatever is not in it costs what the files say.
class AskedPrices {
public:
    struct One {
        int base = -1;       // Universe::bases
        int good = -1;       // GoodsData::goods
        double price = 0.0;  // whole credits
        bool operator==(const One& other) const { return base == other.base && good == other.good && price == other.price; }
    };
    AskedPrices() = default;
    explicit AskedPrices(std::vector<One> prices);  // in any order, each base and good once
    bool Empty() const { return prices_.empty(); }
    size_t Count() const { return prices_.size(); }
    const One* Find(int base, int good) const;      // null: what the files say
    bool operator==(const AskedPrices& other) const { return prices_ == other.prices_; }

private:
    std::vector<One> prices_;  // by base, then good
};

// What one unit costs (or fetches) at a base now: `asked` where that has another price, and Index::PriceAt otherwise; null for the
// files' prices alone. Whatever shows or reckons with a price at a base asks this and not PriceAt, which is for the living market
// itself (it starts from the files) and for what lies in the past.
double PriceNow(const Index& index, const AskedPrices* asked, int base, int good);

// A faction for a sentence that cannot leave it out: its name, or these words where it has none. `begins`: the sentence does so with it.
inline constexpr char kUnknownFaction[] = "an unknown faction";
std::string FactionInWords(const Index& index, int faction, bool begins = false);
// The same with an article: "the Liberty Navy"; names that bring their own keep it.
std::string TheFaction(const Index& index, int faction);

// exeDir is the folder that holds Freelancer.exe.
bool BuildIndex(const std::filesystem::path& exeDir, Index* out, std::string* error);

}  // namespace fl
