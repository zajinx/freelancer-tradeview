// c3s-fable, check of the second round of fixes to standing and smuggling: the Black Market's model on the
// real install, with made-up pilots. All need the install (FLHDE_DIR).
//
//   c3s_hull_in_the_cloud_round_a_star_is_left_out   FAILS: the finding. Ew03, from the hole to Ew04 to the hole to
//                                                    Bw02: the whole line lies in a cloud of 50 a second, the product
//                                                    counts only the part outside the sun's own zone
//   c3s_runs_offered_are_the_runs_that_can_be_flown  docked at a hostile base, at a closed one, in space beside it,
//                                                    with nothing, the good, or a mixed hold aboard: every pair of
//                                                    bases worked out anew and compared with both lists; and what
//                                                    a good's own words name
//   c3s_best_runs_keep_their_order                   the same twice, the same with the old floating point unit set
//                                                    as the game's thread has it (patrols read that way too), and
//                                                    in the order the page's sentence names
//   c3s_whom_to_square_and_the_way_agree             who is hostile where: the list and each leg's words
#include "testing.h"
#include "fulldata.h"

#include "fldata/contraband.h"
#include "fldata/exposure.h"
#include "fldata/ini_reader.h"
#include "fldata/routes.h"
#include "fldata/smuggle.h"
#include "ui/black_market_model.h"

#include <algorithm>
#include <cfloat>
#include <cmath>
#include <cstdio>
#include <set>
#include <string>
#include <tuple>
#include <vector>

namespace {

namespace sm = tv::ui::smuggling;

size_t At(int i) { return static_cast<size_t>(i); }

const fl::PatrolMap& Patrols(const fl::Index& index)
{
    static fl::PatrolMap map;
    static bool loaded = false;
    if (!loaded) {
        fl::LoadPatrols(index, &map);
        loaded = true;
    }
    return map;
}

// Somebody nobody minds, with money and a hold, docked at `base` (or in space in `system`).
fl::Situation Somebody(const fl::Index& index, int base, int system = -1)
{
    fl::Situation pilot;
    pilot.closedJumps.assign(index.universe.jumps.size(), 0);
    pilot.closedBases.assign(index.universe.bases.size(), 0);
    pilot.base = base;
    pilot.system = base >= 0 ? index.universe.bases[At(base)].system : system;
    pilot.money = 400000.0;
    pilot.hold = 80;
    pilot.rank = 38;
    return pilot;
}

std::string Said(const std::vector<sm::Phrase>& words)
{
    std::string text;
    for (const sm::Phrase& phrase : words)
        text += (text.empty() ? "" : " | ") + phrase.text;
    return text;
}

// Whether a base takes this pilot in, worked out here: not closed, and its owners above -0.6.
bool Lets(const fl::Index& index, const fl::Situation& pilot, int base)
{
    if (pilot.closedBases[At(base)] != 0)
        return false;
    const int owner = index.baseOwner[At(base)];
    return owner < 0 || pilot.Standing(index.factions.factions[At(owner)].nickname) > -0.6;
}

int Place(const fl::SystemPatrols& system, const char* object)
{
    for (size_t i = 0; i < system.places.size(); ++i)
        if (fl::ToLower(system.places[i].object) == fl::ToLower(object))
            return static_cast<int>(i);
    return -1;
}

// The old floating point unit as Direct3D 8 leaves it on the game's thread.
struct GamesThread {
    unsigned before = 0;
    GamesThread()
    {
        unsigned now = 0;
        _controlfp_s(&before, 0, 0);
        _controlfp_s(&now, _PC_24, _MCW_PC);
    }
    ~GamesThread()
    {
        unsigned now = 0;
        _controlfp_s(&now, before, _MCW_PC);
    }
};

using Key = std::tuple<int, int, int>;
Key KeyOf(const fl::RunOffer& offer) { return {offer.run.good, offer.run.buyBase, offer.run.sellBase}; }

}  // namespace

// DATA\UNIVERSE\SYSTEMS\EW03\Ew03.ini: Zone_Ew03_planetary_fragments is a ball of 100,000 m about (308, 0, 236)
// with damage = 50 and no edge_fraction; Zone_Ew03_sun_exclusion a ball of 7,000 m about (98, 0, 187) with damage =
// 1000. Both holes are less than 18,000 m from the middle of the cloud, so every path between them stays in it,
// and none is shorter than the straight line. The game takes 50 a second all the way (the smallest zone a ship is
// in counts; flown round the sun the ship is never in the sun's zone).
TEST(c3s_hull_in_the_cloud_round_a_star_is_left_out)
{
    const fl::Index* const index = fulldata::Install();
    if (index == nullptr)
        return;
    const fl::PatrolMap& map = Patrols(*index);
    const int ew03 = index->universe.FindSystem("Ew03");
    CHECK(ew03 >= 0);
    if (ew03 < 0)
        return;
    const fl::SystemPatrols& system = map.systems[At(ew03)];
    const int a = Place(system, "Ew03_to_Ew04_hole"), b = Place(system, "Ew03_to_Bw02_hole");
    CHECK(a >= 0 && b >= 0);
    if (a < 0 || b < 0)
        return;
    const size_t n = system.places.size();
    const fl::Passage& flight = system.straight[At(a) * n + At(b)];
    const auto &from = system.places[At(a)].at, &to = system.places[At(b)].at;
    const double metres = std::sqrt((to.x - from.x) * (to.x - from.x) + (to.y - from.y) * (to.y - from.y) + (to.z - from.z) * (to.z - from.z));
    const double least = metres / 320.0 * 50.0;
    std::printf("    Ew03, hole to Ew04 > hole to Bw02: %.0f m, all of it in a cloud of 50 a second: at least %.0f off the hull however it is flown; the product says %.0f (%s)\n",
                metres, least, flight.hullDamage, flight.danger ? "and: through a star, fly round it" : "no star");
    CHECK_NEAR(metres, 34645.0, 5.0);
    CHECK(flight.danger);
    CHECK(flight.hullDamage >= least - 1.0);  // 3,305 against 5,413

    // What the page says of a run that goes this way: Cardamine from Planet Malta to Planet Manhattan.
    const int good = index->goods.FindGood("commodity_cardamine"), buy = index->universe.FindBase("Hi01_01_Base"), sell = index->universe.FindBase("Li01_01_Base");
    CHECK(good >= 0 && buy >= 0 && sell >= 0);
    if (good < 0 || buy < 0 || sell < 0)
        return;
    const sm::Asker asker = sm::MakeAsker(*index, &map, nullptr, nullptr);
    const fl::Exposure exposure(*index, map, good);
    const fl::SmugglingRun run = fl::WayFinder(*index, exposure, {}).Plan(buy, sell);
    const fl::Way& way = run.By(fl::WayChoice::Quietest);
    CHECK(way.Found());
    double others = 0.0;
    bool through = false;
    for (size_t leg = 0; leg < way.legs.size(); ++leg) {
        if (way.legs[leg].system != ew03) {
            others += way.legs[leg].hullDamage;
            continue;
        }
        through = true;
        std::printf("    the leg's words: %s\n", Said(sm::LegWords(asker, run, fl::WayChoice::Quietest, leg)).c_str());
    }
    std::printf("    the quietest way: hull \"%s\" (%.0f); the other systems %.0f, so at least %.0f\n", sm::AboutHull(way).c_str(), way.hullDamage, others, others + least);
    CHECK(through);
    if (through)
        CHECK(way.hullDamage >= others + least - 1.0);  // 3,956 against 6,064
}

TEST(c3s_runs_offered_are_the_runs_that_can_be_flown)
{
    const fl::Index* const index = fulldata::Install();
    if (index == nullptr)
        return;
    const fl::PatrolMap& map = Patrols(*index);
    const fl::Universe& universe = index->universe;
    const std::vector<fl::Contraband> all = fl::FindContraband(*index, fl::TradeRules());
    CHECK(!all.empty());
    if (all.empty())
        return;
    const int gold = index->goods.FindGood("commodity_gold");

    // Bases that take contraband, of different owners, each with the good it pays most for; and the cheapest
    // seller of the first good, which is where a run begins.
    std::vector<std::pair<int, int>> docks;
    std::set<int> owners;
    for (const fl::Contraband& one : all)
        for (const fl::Dealer& buyer : one.buyers)
            if (docks.size() < 4 && index->baseOwner[At(buyer.base)] >= 0 && owners.insert(index->baseOwner[At(buyer.base)]).second)
                docks.push_back({buyer.base, one.good});
    for (const fl::Dealer& seller : all[0].sellers)
        if (index->baseOwner[At(seller.base)] >= 0 && owners.insert(index->baseOwner[At(seller.base)]).second) {
            docks.push_back({seller.base, all[0].good});
            break;
        }

    int states = 0, offered = 0, cannotBeFlown = 0, held = 0, hidden = 0, lost = 0, notFirst = 0, unsaid = 0, named = 0, fromInside = 0, backInside = 0;
    std::string first;
    const auto look = [&](const fl::Situation& pilot, const char* what, int base) {
        ++states;
        const sm::Asker asker = sm::MakeAsker(*index, &map, nullptr, &pilot);
        fl::RunQuery query;
        query.hold = asker.hold;
        query.credits = asker.credits;
        query.fromSystem = asker.from;
        query.limit = 100000;
        std::vector<fl::RunOffer> shut;
        const std::vector<fl::RunOffer> open = fl::BestRuns(*index, map, asker.rules, query, &shut);
        std::set<Key> openSet, shutSet;
        for (const fl::RunOffer& offer : open)
            openSet.insert(KeyOf(offer));
        for (const fl::RunOffer& offer : shut)
            shutSet.insert(KeyOf(offer));
        const auto note = [&](const char* fault, int good, int buy, int sell) {
            if (first.empty())
                first = std::string(what) + " " + index->baseNames[At(base)] + ": " + fault + ": " + index->goodNames[At(good)] + ", " + index->baseNames[At(buy)] + " > " +
                        index->baseNames[At(sell)];
        };
        const std::vector<fl::Contraband> goods = fl::FindContraband(*index, asker.rules);
        for (const fl::Contraband& one : goods) {
            for (const fl::Dealer& seller : one.sellers) {
                if (seller.refusal.Any())
                    continue;
                for (const fl::Dealer& buyer : one.buyers) {
                    if (buyer.base == seller.base || buyer.price <= seller.price)
                        continue;
                    const bool can = (Lets(*index, pilot, seller.base) || pilot.base == seller.base) && Lets(*index, pilot, buyer.base);
                    const Key key{one.good, seller.base, buyer.base};
                    if (openSet.count(key) != 0) {
                        ++offered;
                        fromInside += seller.base == pilot.base && !Lets(*index, pilot, seller.base) ? 1 : 0;
                        if (!can) {
                            ++cannotBeFlown;
                            note("offered and cannot be flown", one.good, seller.base, buyer.base);
                        }
                    } else if (shutSet.count(key) != 0) {
                        ++held;
                        backInside += buyer.base == pilot.base ? 1 : 0;
                        if (can) {
                            ++hidden;
                            note("can be flown and is among the shut ones", one.good, seller.base, buyer.base);
                        }
                    } else if (can) {
                        // In neither list: then there must be no way for it.
                        const fl::Exposure exposure(*index, map, one.good, &pilot);
                        if (fl::WayFinder(*index, exposure, asker.rules).Plan(seller.base, buyer.base).By(fl::WayChoice::Balanced).Found()) {
                            ++lost;
                            note("can be flown and is in neither list", one.good, seller.base, buyer.base);
                        }
                    }
                }
            }
            // The good's own words: a base the pilot cannot use is named only with the reason beside it.
            const sm::Ends ends = sm::WhereItPays(asker, one);
            const auto saidOf = [&](int which) {
                return std::any_of(ends.words.begin(), ends.words.end(), [&](const sm::Phrase& phrase) {
                    return phrase.tone == sm::Tone::Bad && phrase.text.find(index->baseNames[At(which)]) != std::string::npos;
                });
            };
            if (ends.buyBase >= 0 && !(Lets(*index, pilot, ends.buyBase) || pilot.base == ends.buyBase)) {
                ++named;
                if (!saidOf(ends.buyBase)) {
                    ++unsaid;
                    note("the good's words name, without a word, where to buy", one.good, ends.buyBase, ends.sellBase);
                }
            }
            if (ends.sellBase >= 0 && ends.sellBase != ends.buyBase && !Lets(*index, pilot, ends.sellBase)) {
                ++named;
                if (!saidOf(ends.sellBase)) {
                    ++unsaid;
                    note("the good's words name, without a word, where to sell", one.good, ends.buyBase, ends.sellBase);
                }
            }
        }
        // The page's two lists are the first ten of these, in the same order.
        const sm::Offers offers = sm::FindOffers(asker);
        const auto begins = [](const std::vector<fl::RunOffer>& few, const std::vector<fl::RunOffer>& many) {
            if (few.size() != std::min(many.size(), sm::kMostRuns))
                return false;
            for (size_t i = 0; i < few.size(); ++i)
                if (KeyOf(few[i]) != KeyOf(many[i]))
                    return false;
            return true;
        };
        notFirst += begins(offers.open, open) && begins(offers.closed, shut) ? 0 : 1;
    };

    for (const auto& [base, good] : docks) {
        const int owner = index->baseOwner[At(base)];
        const std::string nick = fl::ToLower(index->factions.factions[At(owner)].nickname);
        const int other = all[all[0].good == good ? all.size() - 1 : 0].good;
        const auto load = [&](fl::Situation* pilot, bool mixed) {
            pilot->cargo.push_back({good, 30});
            pilot->cargoUnits = 30.0;
            if (mixed) {
                pilot->cargo.push_back({other, 10});
                if (gold >= 0)
                    pilot->cargo.push_back({gold, 20});
                pilot->cargoUnits = 60.0;
            }
        };
        for (const int hold : {0, 1, 2}) {  // nothing, the good, a mixed hold
            fl::Situation hostile = Somebody(*index, base);
            hostile.standing[nick] = -0.75;
            fl::Situation closed = Somebody(*index, base);
            closed.closedBases[At(base)] = 1;
            fl::Situation both = Somebody(*index, base);
            both.standing[nick] = -0.75;
            both.closedBases[At(base)] = 1;
            fl::Situation outside = Somebody(*index, -1, universe.bases[At(base)].system);
            outside.standing[nick] = -0.75;
            for (fl::Situation* const pilot : {&hostile, &closed, &both, &outside})
                if (hold > 0)
                    load(pilot, hold == 2);
            look(hostile, "docked where the owners are hostile, at", base);
            look(closed, "docked at the closed", base);
            if (hold == 2)
                look(both, "docked at the closed and hostile", base);
            look(outside, "in space beside the hostile", base);
        }
    }
    std::printf("    %d pilots at %zu bases: %d runs offered (%d begin at the base the pilot is in and could not come back to), %d cannot be flown; %d held back (%d would end "
                "where the pilot is docked), %d of them can be flown; %d that can be flown are in neither list; %d times the page's lists are not the first ten; a good's "
                "words name a base the pilot cannot use %d times, %d times without the reason\n",
                states, docks.size(), offered, fromInside, cannotBeFlown, held, backInside, hidden, lost, notFirst, named, unsaid);
    if (!first.empty())
        std::printf("      first: %s\n", first.c_str());
    CHECK(offered > 0);
    CHECK(held > 0);
    CHECK(fromInside > 0);
    CHECK(backInside > 0);
    CHECK_EQ(cannotBeFlown, 0);
    CHECK_EQ(hidden, 0);
    CHECK_EQ(lost, 0);
    CHECK_EQ(notFirst, 0);
    CHECK_EQ(unsaid, 0);
}

TEST(c3s_best_runs_keep_their_order)
{
    const fl::Index* const index = fulldata::Install();
    if (index == nullptr)
        return;
    // Everything the page shows of a run, as one text: any difference between two turns shows in it.
    const auto all = [&](const fl::PatrolMap& map, const fl::Situation* pilot, std::vector<fl::RunOffer>* runs) {
        const sm::Asker asker = sm::MakeAsker(*index, &map, nullptr, pilot);
        fl::RunQuery query;
        query.hold = asker.hold;
        query.credits = asker.credits;
        query.fromSystem = asker.from;
        query.limit = 60;
        std::vector<fl::RunOffer> shut;
        *runs = fl::BestRuns(*index, map, asker.rules, query, &shut);
        std::string text;
        char line[200];
        for (const std::vector<fl::RunOffer>* const list : {static_cast<const std::vector<fl::RunOffer>*>(runs), static_cast<const std::vector<fl::RunOffer>*>(&shut)})
            for (const fl::RunOffer& offer : *list) {
                std::snprintf(line, sizeof(line), "%d %d %d u%d %a %a %a | ", offer.run.good, offer.run.buyBase, offer.run.sellBase, offer.units, offer.expected,
                              offer.expectedPerJump, offer.profit);
                text += line + sm::RunTip(asker, offer) + " | " + Said(sm::RunWords(asker, offer));
                for (const fl::WayChoice choice : {fl::WayChoice::Shortest, fl::WayChoice::Quietest, fl::WayChoice::Balanced}) {
                    const fl::Way& way = offer.run.By(choice);
                    std::snprintf(line, sizeof(line), " | j%d %a %a ", way.jumps, way.hullDamage, way.watch.Patrols());
                    text += line + sm::AboutHull(way) + " " + sm::AboutPatrols(way.watch);
                    for (size_t leg = 0; leg < way.legs.size(); ++leg)
                        text += " / " + Said(sm::LegWords(asker, offer.run, choice, leg));
                }
                text += "\n";
            }
        return text;
    };
    fl::Situation somebody = Somebody(*index, -1, index->universe.FindSystem("Br01"));
    somebody.money = 12345.0;
    somebody.hold = 45;
    somebody.standing["li_p_grp"] = -0.7;
    somebody.standing["fc_ou_grp"] = -0.65;
    int differ = 0, unordered = 0, ties = 0, runs = 0;
    for (const fl::Situation* const pilot : {static_cast<const fl::Situation*>(nullptr), static_cast<const fl::Situation*>(&somebody)}) {
        std::vector<fl::RunOffer> first, second, third;
        fl::PatrolMap map;
        fl::LoadPatrols(*index, &map);
        const std::string once = all(map, pilot, &first), twice = all(map, pilot, &second);
        std::string asTheGame;
        {
            const GamesThread thread;
            fl::PatrolMap theirs;
            fl::LoadPatrols(*index, &theirs);
            asTheGame = all(theirs, pilot, &third);
        }
        differ += once == twice ? 0 : 1;
        differ += once == asTheGame ? 0 : 1;
        runs += static_cast<int>(first.size());
        CHECK(!first.empty());
        // "Best first, by what they bring for each jump on the average"; those that lose come last.
        for (size_t i = 0; i + 1 < first.size(); ++i) {
            const fl::RunOffer &a = first[i], &b = first[i + 1];
            if (a.WorthIt() && b.WorthIt()) {
                unordered += a.expectedPerJump < b.expectedPerJump ? 1 : 0;
                ties += a.expectedPerJump == b.expectedPerJump ? 1 : 0;
            } else if (!a.WorthIt() && b.WorthIt()) {
                ++unordered;
            } else if (!a.WorthIt()) {
                unordered += a.expected < b.expected ? 1 : 0;
            }
        }
    }
    std::printf("    %d runs: %d of 4 repeats differ (twice on this thread, once as the game's thread counts); %d pairs out of order; %d neighbours with the same number\n", runs,
                differ, unordered, ties);
    CHECK_EQ(differ, 0);
    CHECK_EQ(unordered, 0);
}

TEST(c3s_whom_to_square_and_the_way_agree)
{
    const fl::Index* const index = fulldata::Install();
    if (index == nullptr)
        return;
    const fl::PatrolMap& map = Patrols(*index);
    const std::vector<fl::Faction>& factions = index->factions.factions;
    fl::Situation pilot = Somebody(*index, -1, index->universe.FindSystem("Li01"));
    // Every third faction hostile: lawful ones and others, owners of bases and those who only fly about.
    for (size_t f = 0; f < factions.size(); f += 3)
        pilot.standing[fl::ToLower(factions[f].nickname)] = f % 2 == 0 ? -0.6 : -0.95;
    const auto hostile = [&](int faction) { return pilot.Standing(factions[At(faction)].nickname) <= -0.6; };
    const sm::Asker asker = sm::MakeAsker(*index, &map, nullptr, &pilot);
    fl::RunQuery query;
    query.hold = asker.hold;
    query.credits = asker.credits;
    query.fromSystem = asker.from;
    query.limit = 25;
    std::vector<fl::RunOffer> shut;
    std::vector<fl::RunOffer> runs = fl::BestRuns(*index, map, asker.rules, query, &shut);
    runs.insert(runs.end(), shut.begin(), shut.end());
    CHECK(!runs.empty());
    int legs = 0, enemies = 0, notInList = 0, notOnLeg = 0, calledQuiet = 0, wrongly = 0, noScanWord = 0, lawfulScanning = 0;
    std::string first;
    for (const fl::RunOffer& offer : runs)
        for (const fl::WayChoice choice : {fl::WayChoice::Shortest, fl::WayChoice::Quietest, fl::WayChoice::Balanced}) {
            const fl::Way& way = offer.run.By(choice);
            for (const fl::ToSquare& one : way.toSquare) {
                // The law's scans go on, whatever is paid: said with each of them.
                bool scans = false;
                for (const fl::WayLeg& leg : way.legs)
                    for (const fl::WayLeg::Seen& seen : leg.seen)
                        scans = scans || (seen.who.faction == one.faction && seen.who.lawful);
                if (!scans)
                    continue;
                ++lawfulScanning;
                const std::string text = Said(sm::SquareWords(asker, offer, one));
                noScanWord += text.find("scan") == std::string::npos ? 1 : 0;
            }
            for (size_t leg = 0; leg < way.legs.size(); ++leg) {
                ++legs;
                const fl::WayLeg& here = way.legs[leg];
                const std::vector<sm::Phrase> words = sm::LegWords(asker, offer.run, choice, leg);
                std::string hostileWords;
                bool green = false;
                for (const sm::Phrase& phrase : words) {
                    if (phrase.text.find("hostile") != std::string::npos)
                        hostileWords += phrase.text + " ";
                    green = green || phrase.tone == sm::Tone::Good;
                }
                bool any = false;
                for (const int faction : index->systemFactions[At(here.system)]) {
                    const std::string& name = index->factionNames[At(faction)];
                    if (!hostile(faction)) {
                        // Named as hostile though it is not: only if no hostile one has the same name in its own.
                        const bool shared = std::any_of(index->systemFactions[At(here.system)].begin(), index->systemFactions[At(here.system)].end(), [&](int other) {
                            return other != faction && hostile(other) && index->factionNames[At(other)].find(name) != std::string::npos;
                        });
                        wrongly += !shared && !name.empty() && hostileWords.find(name) != std::string::npos ? 1 : 0;
                        continue;
                    }
                    any = true;
                    ++enemies;
                    const auto listed = std::find_if(way.toSquare.begin(), way.toSquare.end(), [&](const fl::ToSquare& one) {
                        return one.faction == faction && one.hostile && std::find(one.systems.begin(), one.systems.end(), here.system) != one.systems.end();
                    });
                    if (listed == way.toSquare.end())
                        ++notInList;
                    else if (Said(sm::SquareWords(asker, offer, *listed)).find(index->systemNames[At(here.system)]) == std::string::npos && listed->systems.size() <= 3)
                        ++notInList;
                    if (hostileWords.find(name) == std::string::npos) {
                        ++notOnLeg;
                        if (first.empty())
                            first = name + " in " + index->systemNames[At(here.system)] + ": " + Said(words);
                    }
                }
                calledQuiet += any && green ? 1 : 0;
            }
        }
    std::printf("    %zu runs, %d legs: a hostile faction flies on a leg %d times; missing under whom to square %d, missing in the leg's words %d; legs with enemies shown in "
                "green %d; called hostile and is not %d; of %d lawful factions that scan on a way, %d without a word of it\n",
                runs.size(), legs, enemies, notInList, notOnLeg, calledQuiet, wrongly, lawfulScanning, noScanWord);
    if (!first.empty())
        std::printf("      first: %s\n", first.c_str());
    CHECK(enemies > 0);
    CHECK(lawfulScanning > 0);
    CHECK_EQ(notInList, 0);
    CHECK_EQ(notOnLeg, 0);
    CHECK_EQ(calledQuiet, 0);
    CHECK_EQ(wrongly, 0);
    CHECK_EQ(noScanWord, 0);
}
