#include "landing.h"

#include "index.h"
#include "ini_reader.h"
#include "pilot.h"

namespace fl {
namespace {

struct Word {
    const char* word;
    unsigned docks;
};

// The game's own table (Common.dll). A ring asks of a ship what a berth does.
constexpr Word kSpheres[] = {{"berth", Dock::Berth},           {"ring", Dock::Berth},           {"pad", Dock::Berth},
                             {"moor_small", Dock::MoorSmall},  {"moor_medium", Dock::MoorMedium}, {"moor_large", Dock::MoorLarge},
                             {"jump", Dock::AnyShip},          {"airlock", Dock::AnyShip}};
constexpr Word kProperties[] = {{"can_use_berths", Dock::Berth}, {"can_use_med_moors", Dock::MoorMedium}, {"can_use_large_moors", Dock::MoorLarge}};

template <size_t N>
unsigned Find(const Word (&words)[N], std::string_view text, unsigned otherwise)
{
    for (const Word& one : words)
        if (EqualsNoCase(text, one.word))
            return one.docks;
    return otherwise;
}

bool IsBase(const Index& index, int base) { return base >= 0 && static_cast<size_t>(base) < index.universe.bases.size(); }

unsigned Uses(const Index& index, const Situation* pilot)
{
    const int ship = pilot != nullptr ? pilot->ship : -1;
    const unsigned docks = ship >= 0 && static_cast<size_t>(ship) < index.goods.ships.size() ? index.goods.ships[static_cast<size_t>(ship)].docks : 0;
    return docks != 0 ? docks : static_cast<unsigned>(Dock::Berth);
}

}  // namespace

unsigned DockOf(std::string_view sphere) { return Find(kSpheres, sphere, Dock::NotKnown); }
unsigned DocksFor(std::string_view property) { return Find(kProperties, property, 0); }

Landing LandingAt(const Index& index, const Situation* pilot, int base)
{
    if (!IsBase(index, base))
        return Landing::Open;
    const unsigned docks = index.universe.bases[static_cast<size_t>(base)].docks;
    if (docks == 0)
        return Landing::NoWayIn;
    return (docks & (Uses(index, pilot) | Dock::AnyShip | Dock::NotKnown)) != 0 ? Landing::Open : Landing::WrongDock;
}

std::string WhyNoLanding(const Index& index, const Situation* pilot, int base, std::string_view names)
{
    const std::string which(names);
    switch (LandingAt(index, pilot, base)) {
    case Landing::NoWayIn:
        return "Nothing in space leads " + (which.empty() ? "here" : "to " + which) + ".";
    case Landing::WrongDock: {
        const std::string where = which.empty() ? "here" : "at " + which;
        // Whoever flies what the game sells uses berths, and a base without one has moorings only.
        if (Uses(index, pilot) == Dock::Berth)
            return "Player ships cannot land " + where + ": there are only moorings, for transports and other big ships.";
        return "Your ship cannot land " + where + ": there is no dock for a ship of its kind.";
    }
    default:
        return std::string();
    }
}

}  // namespace fl
