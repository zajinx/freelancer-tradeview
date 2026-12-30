// A living market: what goods would cost if trading moved the prices.
//
// The game's own prices never change. This works out, for one moment of a career, how far the price of each
// good at each base would stand from the one in the game's files: what the pilot has sold there moves it, time
// played brings it back, and now and then a system runs short of something or has too much of it. Nothing
// here comes from the game but the prices it starts from: the numbers below are a design, and whoever shows
// them says so.
//
// It is a pure function of the career's trades, the time played and the career's seed. The same past gives the same
// markets on every computer, an older save those of its own time, and there is nothing to keep in a file.
//
// The rules:
//   - A base has one price for a good, to buy it and to sell it. If that ever were higher than it was before, one could buy,
//     wait and sell, without flying anywhere; and it makes no difference what moved it, the pilot, a base next door or a shortage. A game
//     loaded at a base has the price of the files there, so any other price would be as good, by saving and loading. Therefore:
//   - The price of a good never moves at a base that has it for sale. What moves is what the bases pay that only take it. Nobody
//     can buy there, so all that can be made of it is a run that ends there, and it brings more than in the game only in a shortage.
//     (tests/test_economy_loops.cpp looks for a way around this.)
//   - Such a base pays less for a good the more of it it has been sold. What is bought somewhere moves nothing.
//   - What counts is the worth of the goods at that base's price in the files, not their number.
//   - Other bases of the same system that only take the good feel a part of it, other systems nothing.
//   - A system runs short only of what some base takes there that a ship can land at (landing.h).
//   - Only trades count that the saves show (TradesOf). Goods picked up, lost or handed over move nothing.
//   - Only commodities have a living price: no equipment, no ships.
#pragma once

#include <cstdint>
#include <string>
#include <string_view>
#include <vector>

#include "events.h"
#include "index.h"

namespace fl {

// Every number of the model, for a strength of 1. The strength (0.25 to 2.0) multiplies how far a price moves and its limit; it
// does not touch how long anything lasts.
namespace economy {

// How far below 1 a factor may go, whatever comes together: to 0.65 of the price in the files. A run that ends there still pays if it
// sells for more than 1.54 times what the goods cost (1 / 0.65), and a poorer one stops doing so. In the game's files every good
// that is for sale has runs above that: its best price is between 4.7 and 100 times its lowest (counted on one install).
constexpr double kLowest = 0.35;
// The worth of goods, in credits, that moves a market half of the way to its limit. A small freighter's load early on is worth
// some 3,000 and moves a price by 2 in a hundred: it shows, and does not hurt. 30,000 is a good load of the middle of a career and moves it
// by 12; a quarter of a million, the most the largest holds carry, by 28. The nearer the limit, the less one more load moves it, so no
// number of loads ever gets there.
constexpr double kDepth = 60000.0;
// What the other takers in the system feel of it: enough to see that the system is one market, too little to spoil the run next door.
constexpr double kNeighbours = 0.25;
// Half of what is left goes in an hour of play. A flight with its stops takes about half an hour, so flying the same run
// again at once is felt, and after four hours a market of a middling load is as it was.
constexpr double kHalfLife = 3600.0;
// A price less than this far from the one in the files is that one: here the drift back ends instead of never quite
// ending. So does one that would not differ by a whole credit.
constexpr double kAtRest = 0.005;

// What happens in the world. Each system with something to trade gets one chance in every ten hours played, at a
// moment of its own, and mostly something comes of it. With the 40 or so trading systems of the game about ten things go on at a time, of
// which a pilot who knows a quarter of them hears of two or three.
constexpr double kChanceEvery = 10.0 * 3600.0;
constexpr double kChance = 0.8;
// Long enough to be read of, flown to and used; short enough that the next look at the page finds another state of affairs.
constexpr double kShortest = 1.5 * 3600.0, kLongest = 4.0 * 3600.0;
// How far a shortage lifts and a glut lowers what is paid: more than most single loads do. A shortage goes further: it is the one
// thing that pays more than the game does, and the reason to look at the page. Nothing else lifts a price, so it is the upper limit too.
constexpr double kShortageLeast = 0.12, kShortageMost = 0.35;
constexpr double kGlutLeast = 0.10, kGlutMost = 0.25;
// It builds up and fades out, so that no price jumps between two saves without a reason that can be read.
constexpr double kBuildsUp = 20.0 * 60.0, kFadesOut = 40.0 * 60.0;
// For how long the page still tells of one that is over.
constexpr double kLately = 1.5 * 3600.0;

constexpr double kWeakest = 0.25, kStrongest = 2.0;  // what the strength may be; anything else counts as the nearer of them

}  // namespace economy

// Goods of one kind bought or sold at a base, as the saves show it.
struct MarketTrade {
    double at = 0.0;  // time played, in seconds
    int base = -1;    // Universe::bases
    int good = -1;    // GoodsData::goods
    int units = 0;    // above 0: bought there; below 0: sold there. Only what is sold moves anything
};

// What the model has to know of a career, as of one of its saves.
struct EconomyPast {
    uint64_t seed = 0;                // CareerSeed
    double now = 0.0;                 // time played, in seconds
    std::vector<MarketTrade> trades;  // in the order they were made; those after `now` do not count
};

// The same for every save of a career, and another for another career: made from the pilot's name and from when the
// first save of the career that is known was made. No save has a number of its own career, and by the name alone a second career
// under it would go through the same events. So that save has to stay known: the plugin's memory keeps it, whatever the game
// writes over, and without the memory there is no living market (plugin/data/economy.h). Other events come only of deleting the
// memory's file, or of putting a save into the folder that is older than all it has seen of the career.
uint64_t CareerSeed(std::string_view pilot, uint64_t firstSavedAt);

// The trades of a career that move a market: commodities bought or sold at a base, by how many, and when.
// `stretches` and `snapshots` as for MakeLedger. What is done at a base the ship is docked at in the save before or in the one after is
// taken as done there. What was done at a base somewhere on the way counts only if the credits show which
// (Event::PlaceIsKnown). Mission goods do not count.
std::vector<MarketTrade> TradesOf(const Catalog& catalog, const std::vector<Snapshot>& snapshots, const std::vector<Stretch>& stretches);

// A shortage of a good in a system, or a glut: its bases that only take the good pay more for it, or less.
struct MarketEvent {
    bool shortage = false;
    int system = -1;  // Universe::systems
    int good = -1;    // GoodsData::goods; at least one base of the system that a ship can land at takes it and has none for sale
    double begins = 0.0, ends = 0.0;  // time played, in seconds; it may have begun before the career did
    double most = 0.0;  // how far it moves the prices at its height, as a part of them; below 0 for a glut
    double now = 0.0;   // and at this moment; 0 once it is over
    bool Runs(double at) const { return at >= begins && at < ends; }
};

// What a trader asks once something has moved the price by that factor: whole credits, as all prices in the game, and one at least.
// What is no whole credit of the move is left off, up or down. So a price never moves further than the factor says, which on a cheap good
// would show (half a percent off 3 credits is not 2), and a move of less than a credit is none.
// The only place where a living price is made whole: the Market page shows this number, the running
// game is given it, and its trader charges it, so none of them can be a credit off another.
double MovedPrice(double filePrice, double factor);

// A good at a base whose price would not be the one in the game's files. The base only takes it: see the rules above.
struct MovedMarket {
    int base = -1;
    int good = -1;
    double factor = 1.0;      // on the price in the files; inside the limits
    double filePrice = 0.0;   // what the game charges: Index::PriceAt, so whole credits
    double price = 0.0;       // what the model would charge: MovedPrice(filePrice, factor), and never what the files say
    double byPilot = 0.0;     // how much of the factor's distance from 1 the pilot's own sales make, before the limit; never above 0
    double byEvents = 0.0;    // and how much what happens in the world does
    int event = -1;           // EconomyNow::events; -1 if none runs that touches it
    double secondsToRest = 0.0;  // time played until the pilot's part of it is gone; 0 if there is none
};

struct EconomyNow {
    double at = 0.0;        // time played, in seconds
    double strength = 1.0;  // as it was used
    std::vector<MovedMarket> markets;  // by base, then good; all others are at rest: the price in the files
    std::vector<MarketEvent> events;   // running ones first, the latest to begin first; then the ones lately over
    const MovedMarket* Find(int base, int good) const;  // null: at rest
    double FactorAt(int base, int good) const;          // 1 at rest
};

// `strength` is economy_strength of the settings. Nothing in the result refers to a base or good the index does not have, or to
// a good a base does not trade.
EconomyNow WorkOutEconomy(const Index& index, const EconomyPast& past, double strength);

}  // namespace fl
