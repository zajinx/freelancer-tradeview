#include "access.h"

namespace fl {

Attitude AttitudeAt(double standing)
{
    if (standing <= -0.6)
        return Attitude::Hostile;
    return standing >= 0.6 ? Attitude::Friendly : Attitude::Neutral;
}

bool StandingAt(const Index& index, const Situation& pilot, int base, double* standing)
{
    *standing = 0.0;
    if (base < 0 || static_cast<size_t>(base) >= index.baseOwner.size())
        return false;
    const int owner = index.baseOwner[static_cast<size_t>(base)];
    if (owner < 0 || static_cast<size_t>(owner) >= index.factions.factions.size())
        return false;
    *standing = pilot.Standing(index.factions.factions[static_cast<size_t>(owner)].nickname);
    return true;
}

Refusal CannotBuy(const Index& index, const Situation& pilot, int base, const MarketGood& line)
{
    Refusal refusal;
    refusal.level = pilot.rank < line.minLevel;
    // Where nobody is known to own the base there is no standing to fall short of.
    double standing = 0.0;
    if (StandingAt(index, pilot, base, &standing))
        refusal.standing = standing < line.minRep;
    return refusal;
}

}  // namespace fl
