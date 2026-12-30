// Goods the law scans holds for: who outlaws each, who deals in it, what it brings, and what
// people say about it.
//
// Contraband is not a property of a good. It is whatever a lawful faction's scan_for_cargo names,
// and to that faction only: a patrol of any other lawful faction lets it pass.
#pragma once

#include <cstdint>
#include <string>
#include <string_view>
#include <vector>

#include "access.h"
#include "index.h"
#include "lore.h"
#include "pilot.h"

namespace fl {

// Under which rules to travel and trade. The names and what they mean are RouteQuery's.
struct TradeRules {
    bool gatesOnly = false;
    bool avoidLocked = false;
    const Known* known = nullptr;
    const std::vector<char>* closed = nullptr;
    const Situation* pilot = nullptr;
    bool skipHostile = false;  // leave out runs that need a base that does not let the pilot in
    const AskedPrices* asked = nullptr;
    int begunAt = -1;  // a base to buy at though no ship can land there: the pilot was docked there when the run began

    JumpFilter Travel() const;
};

// Whether a base lets a pilot in who comes to it: a ship can land there (landing.h), its owners are not hostile, and
// the story has not closed it. The first is all that is asked without a pilot. A run can end only at such a base, also where the pilot is docked at it
// now and has some of the good aboard: the load has to be fetched first, and whoever comes back with it
// comes as anyone comes to a base.
bool LetsIn(const Index& index, const Situation* pilot, int base);
// Whether a run can begin there: the base the pilot is docked at has let them in already, also where no ship can land
// that comes from outside.
bool CanBuyAt(const Index& index, const Situation* pilot, int base);

// Whether any lawful faction scans holds for it.
bool Outlawed(const Index& index, int good);

// A base that deals in a good.
struct Dealer {
    int base = -1;
    double price = 0.0;     // per unit
    bool sells = false;     // it has the good for sale; every dealer buys it at that same price
    int owner = -1;         // a faction, -1 where nobody is known to own the base
    bool unlawful = false;  // the owner is outside the law
    double standing = 0.0;  // the pilot's with the owner; 0 without a pilot or an owner
    bool canDock = true;    // LetsIn: false where the owner is hostile to the pilot, or
    bool closed = false;    // where the story has closed the base for now
    Refusal refusal;        // where it is for sale: what the pilot is short of to buy it
};

// A good carried from one base to another. What it brings is given for each unit of hold space,
// so that goods of different size can be compared.
struct CargoOffer {
    int good = -1;  // -1: nothing worth carrying
    double buyPrice = 0.0, sellPrice = 0.0;  // per unit of the good
    double marginPerSpace = 0.0;             // per unit of hold space
};

struct Contraband {
    int good = -1;
    std::vector<int> outlawedBy;  // lawful factions that scan for it: keenest first, then by name
    std::vector<int> robbedBy;    // unlawful ones, who want it for themselves, in the same order
    std::vector<Dealer> sellers;  // cheapest first
    std::vector<Dealer> buyers;   // dearest first; bases that sell it are among them
    // The run that brings most for the hold space, of those there is a way for and that need no base the
    // story has closed. -1 if there is none.
    int buyBase = -1, sellBase = -1;
    // The cheapest base that sells it to this pilot and that the story has not closed, or that they are in; the
    // cheapest of all if there is no such. -1 where nobody sells it.
    int cheapest = -1;
    int jumps = 0;                // the fewest there can be
    CargoOffer offer;
    CargoOffer lawful;            // the best good on the same run that no lawful faction minds
};

// Every contraband good that is a commodity and that at least one of the bases deals in, the ones
// that bring most first. With `known` only bases the pilot has landed on count.
std::vector<Contraband> FindContraband(const Index& index, const TradeRules& rules);

// What the law lets through from one base to another, best first: a believable cargo for the way
// back, or beside the contraband. Only what the pilot may buy.
std::vector<CargoOffer> LawfulCargo(const Index& index, const TradeRules& rules, int buyBase, int sellBase);

// The buyers whose owners are outside the law and who do not sell the good themselves, dearest
// first. No lawful owner has to be on good terms with the pilot to sell there.
std::vector<Dealer> Fences(const Contraband& contraband);

// --- talk ----------------------------------------------------------------------------------------------

// Whether a text names something: as whole words, in any case, and one of a thing whose name is
// for many ("artifact" for "Artifacts").
bool Names(std::string_view text, std::string_view name);

// A rumour that names a good.
struct Mention {
    int good = -1;
    int base = -1;          // Universe::bases
    size_t loreBase = 0;    // Lore::bases
    size_t rumour = 0;      // BaseLore::rumours
};
// Reads the text of every rumour once. To be done where reading takes no time from the drawing.
std::vector<Mention> FindMentions(const Index& index, const Lore& lore, const std::vector<int>& goods);

struct Heard {
    int base = -1;
    uint32_t text = 0;            // RumourText has the words
    int faction = -1;             // the teller's; -1 if it is not in the index
    double standingNeeded = 0.0;  // how well that faction has to regard the pilot
    double standing = 0.0;        // how well it does
    bool told = true;             // it is well enough (without a pilot: always)
};
// What there is to hear about a good for a pilot who has come this far in the story (StoryReached),
// at the bases they know. What they would be told now comes first, then by base.
std::vector<Heard> HeardAbout(const Index& index, const Lore& lore, const std::vector<Mention>& mentions, int good,
                              const TradeRules& rules, int reached);

}  // namespace fl
