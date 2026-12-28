#include "market.h"

#include "doubles.h"
#include "ini_reader.h"

namespace fl {

double TraderPrice(double price, double multiplier)
{
    // Two floats multiplied as doubles lose nothing, so this cuts the very number the game cuts.
    const double exact = Times(static_cast<float>(price), static_cast<float>(multiplier));
    if (!(exact > 0.0))
        return 0.0;
    return exact < kMostPrice ? static_cast<double>(static_cast<int>(exact)) : kMostPrice;
}

bool LoadMarkets(const GameFiles& files, const Universe& universe, const GoodsData& goods, Markets* out, std::string* error)
{
    *out = Markets();
    if (error != nullptr)
        error->clear();
    out->bases.resize(universe.bases.size());
    std::string reason;
    size_t filesRead = 0;

    // A base can have a section in each file (commodities, ships, equipment): they add up.
    for (const std::filesystem::path& path : files.markets) {
        IniFile ini;
        if (!LoadIni(path, &ini, &reason)) {
            out->warnings.push_back(reason);
            continue;
        }
        ++filesRead;
        const std::string file = path.filename().u8string();
        for (const IniSection& section : ini.sections) {
            if (!section.Is("BaseGood"))
                continue;
            const std::string_view baseName = section.Str("base");
            const int base = universe.FindBase(baseName);
            if (base < 0) {
                out->warnings.push_back(file + ": market for unknown base '" + std::string(baseName) + "'; left out");
                continue;
            }
            BaseMarket& market = out->bases[static_cast<size_t>(base)];
            for (const IniEntry* entry : section.All("MarketGood")) {
                MarketGood line;
                line.good = goods.FindGood(entry->Str(0));
                if (line.good < 0) {
                    out->warnings.push_back(file + ": base " + universe.bases[static_cast<size_t>(base)].nickname +
                                            " lists unknown good '" + std::string(entry->Str(0)) + "'; left out");
                    continue;
                }
                line.minLevel = static_cast<int>(entry->Int(1, 0));
                line.minRep = entry->Num(2, -1.0);
                line.stockMin = static_cast<int>(entry->Int(3, 0));
                line.stockMax = static_cast<int>(entry->Int(4, 0));
                line.sells = entry->Int(5, 0) == 0;  // 0: the base sells it; 1: it only buys it
                line.multiplier = entry->Num(6, 1.0);

                // Listed twice for one base: the later line stands.
                bool replaced = false;
                for (MarketGood& existing : market.goods) {
                    if (existing.good == line.good) {
                        existing = line;
                        replaced = true;
                        break;
                    }
                }
                if (!replaced)
                    market.goods.push_back(line);
            }
        }
    }

    if (filesRead == 0) {
        if (error != nullptr)
            *error = files.markets.empty() ? "freelancer.ini names no market file" : "no market file could be read (" + reason + ")";
        return false;
    }
    return true;
}

}  // namespace fl
