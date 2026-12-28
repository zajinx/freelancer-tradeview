// Last check of 0.5.0's second round of fixes, by c3s-opus: what the model of the Black Market and of Reputation says,
// against rules written again here, on the real install and with real saves.
#include "testing.h"
#include "fulldata.h"

#include "fldata/ini_reader.h"
#include "fldata/repplan.h"
#include "fldata/reprules.h"
#include "fldata/savegame.h"
#include "fldata/smuggle.h"
#include "ui/black_market_model.h"
#include "ui/reputation_view.h"

#include <algorithm>
#include <cfloat>
#include <cmath>
#include <cstdio>
#include <map>
#include <random>
#include <set>
#include <string>
#include <vector>

namespace {

namespace sm = tv::ui::smuggling;
namespace rep = tv::ui::rep;

size_t At(int i) { return static_cast<size_t>(i); }

const fl::PatrolMap& Patrols(const fl::Index& index)
{
    static fl::PatrolMap map;
    static bool loaded = false;
    if (!loaded) fl::LoadPatrols(index, &map);
    loaded = true;
    return map;
}
const fl::RepRules& Rules(const fl::Index& index)
{
    static fl::RepRules rules;
    static bool loaded = false;
    if (!loaded) fl::LoadRepRules(index.files.dataDir, index.factions, index.universe, &rules);
    loaded = true;
    return rules;
}
std::string Nick(const fl::Index& index, int faction) { return fl::ToLower(index.factions.factions[At(faction)].nickname); }

fl::Situation Somebody(const fl::Index& index, int base)
{
    fl::Situation pilot;
    pilot.closedJumps.assign(index.universe.jumps.size(), 0);
    pilot.closedBases.assign(index.universe.bases.size(), 0);
    pilot.base = base;
    pilot.system = index.universe.bases[At(base)].system;
    pilot.money = 400000.0;
    pilot.hold = 80;
    pilot.rank = 38;
    return pilot;
}
std::string Said(const std::vector<sm::Phrase>& words)
{
    std::string text;
    for (const sm::Phrase& phrase : words) text += (text.empty() ? "" : " | ") + phrase.text;
    return text;
}
bool Has(const std::string& text, const std::string& part) { return text.find(part) != std::string::npos; }

struct Save {
    std::string file;
    fl::Situation pilot;
    fl::Known known;
    bool real = false;
};
const fl::Known* KnownOf(const Save& save) { return save.real ? &save.known : nullptr; }
std::vector<Save> Career(const fl::Index& index)
{
    std::vector<Save> saves;
    std::filesystem::path folder;
    if (!fulldata::Saves(&folder)) return saves;
    for (const fl::CareerEntry& entry : fl::ReadCareer(folder, nullptr)) {
        Save save;
        save.file = entry.fileName;
        save.real = true;
        save.pilot = fl::MakeSituation(index, entry.pilot);
        fl::Visited visited;
        std::string error;
        if (fl::LoadVisited(folder / entry.fileName, &visited, &error)) save.known = fl::MakeKnown(index.universe, visited);
        saves.push_back(std::move(save));
    }
    return saves;
}

class GamesThread {
public:
    GamesThread() { _controlfp_s(&before_, 0, 0); unsigned now = 0; _controlfp_s(&now, _PC_24, _MCW_PC); }
    ~GamesThread() { unsigned now = 0; _controlfp_s(&now, before_, _MCW_PC); }
private:
    unsigned before_ = 0;
};

// Everything the Black Market's model says to one pilot, in one text.
std::string Everything(const fl::Index& index, const fl::PatrolMap& map, const fl::Known* known, const fl::Situation& pilot)
{
    const sm::Asker asker = sm::MakeAsker(index, &map, known, &pilot);
    const sm::Offers offers = sm::FindOffers(asker);
    std::string all = sm::WhyNoRuns(asker, offers).text + "\n";
    for (const fl::Contraband& good : offers.goods) {
        const sm::Ends ends = sm::WhereItPays(asker, good);
        all += index.goodNames[At(good.good)] + std::to_string(ends.buyBase) + ">" + std::to_string(ends.sellBase) + Said(ends.words) + sm::WhyNotThis(asker, good) + sm::FencesHeading(asker, good) + sm::FencesFoot(good, 3) + "\n";
    }
    for (const std::vector<fl::RunOffer>* list : {&offers.open, &offers.closed})
        for (const fl::RunOffer& run : *list) {
            all += std::to_string(run.run.good) + ":" + std::to_string(run.run.buyBase) + ">" + std::to_string(run.run.sellBase) + " " + sm::RunTip(asker, run) + Said(sm::RunWords(asker, run)) + sm::BackWords(asker, run).text;
            for (const fl::WayChoice kind : {fl::WayChoice::Shortest, fl::WayChoice::Quietest, fl::WayChoice::Balanced}) {
                const fl::Way& way = run.run.By(kind);
                all += " [" + sm::AboutHull(way) + "," + sm::AboutPatrols(way.watch) + "," + sm::LevelName(way.watch.Level());
                for (size_t leg = 0; leg < way.legs.size(); ++leg) all += Said(sm::LegWords(asker, run.run, kind, leg));
                for (const fl::ToSquare& one : way.toSquare) all += Said(sm::SquareWords(asker, run, one));
                all += "]";
            }
            all += "\n";
        }
    return all;
}

std::string PageText(const rep::Page& page)
{
    std::string text = page.verdict + "\n";
    const auto way = [&text](const rep::Way& one) {
        text += one.title + "|" + one.gain + "|" + one.text + "|" + one.caution + "|" + one.more;
        for (const rep::Effect& effect : one.effects) text += "," + effect.name + effect.change + effect.after;
        for (const rep::Place& place : one.places) {
            text += ";" + place.name + place.distance + place.who + std::to_string(place.cost);
            for (const rep::Hurdle& hurdle : place.first) text += "!" + hurdle.text;
        }
        text += "\n";
    };
    way(page.bribe);
    way(page.jobs);
    for (const rep::Way& one : page.fights) way(one);
    for (const rep::Way& one : page.detours) way(one);
    return text;
}

}  // namespace

// Every base, every state of it (friendly, hostile, closed, both), docked there or not, one unit aboard or none. The
// rule written again: a run may begin where one is docked or is let in, and end only where one is let in.
TEST(c3s_opus_no_run_ends_where_nobody_is_let_in_and_none_is_hidden)
{
    const fl::Index* const index = fulldata::Install();
    if (index == nullptr) return;
    const fl::PatrolMap& map = Patrols(*index);
    std::set<int> bases;
    std::vector<int> goods;
    for (const fl::Contraband& good : fl::FindContraband(*index, {})) {
        goods.push_back(good.good);
        for (const fl::Dealer& one : good.buyers) bases.insert(one.base);
    }
    int looked = 0, wrongOpen = 0, wrongShut = 0, missed = 0, unsaid = 0, unknownWhy = 0, tip = 0, backBad = 0;
    std::string first;
    const auto note = [&first](const std::string& what) { if (first.size() < 900) first += "      " + what + "\n"; };
    for (const int base : bases) {
        const int owner = index->baseOwner[At(base)];
        if (owner < 0) continue;
        for (int state = 0; state < 4; ++state)
            for (int aboard = 0; aboard < 3; ++aboard) {
                fl::Situation pilot = Somebody(*index, base);
                if (state & 1) pilot.standing[Nick(*index, owner)] = -0.6;
                if (state & 2) pilot.closedBases[At(base)] = 1;
                if (aboard > 0) pilot.cargo.push_back({goods[0], 1});
                if (aboard > 1 && goods.size() > 1) pilot.cargo.push_back({goods[1], 7});
                const auto letsIn = [&](int b) {
                    const int o = index->baseOwner[At(b)];
                    return pilot.closedBases[At(b)] == 0 && (o < 0 || pilot.Standing(Nick(*index, o)) > -0.6);
                };
                const sm::Asker asker = sm::MakeAsker(*index, &map, nullptr, &pilot);
                const sm::Offers offers = sm::FindOffers(asker);
                ++looked;
                for (const fl::RunOffer& run : offers.open) {
                    if (!(run.run.buyBase == base || letsIn(run.run.buyBase)) || !letsIn(run.run.sellBase)) { ++wrongOpen; note("open: " + index->baseNames[At(run.run.buyBase)] + " > " + index->baseNames[At(run.run.sellBase)]); }
                    if (run.backUnits > 0 && !letsIn(run.run.buyBase)) { ++backBad; note("a load home to a shut base"); }
                    // the tip's numbers are the run's own
                    if (sm::RunTip(asker, run).empty()) ++tip;
                }
                for (const fl::RunOffer& run : offers.closed) {
                    if ((run.run.buyBase == base || letsIn(run.run.buyBase)) && letsIn(run.run.sellBase)) { ++wrongShut; note("shut: " + index->baseNames[At(run.run.buyBase)] + " > " + index->baseNames[At(run.run.sellBase)]); }
                    const std::string said = Said(sm::RunWords(asker, run));
                    if (!Has(said, "turns you away") && !Has(said, "closed by the story")) { ++unsaid; note("no word: " + said); }
                }
                // Is one left out? Only where the list is not full can that be told.
                if (offers.open.size() < sm::kMostRuns)
                    for (const fl::Contraband& good : offers.goods)
                        for (const fl::Dealer& seller : good.sellers)
                            for (const fl::Dealer& buyer : good.buyers) {
                                if (seller.base == buyer.base || buyer.price <= seller.price || seller.refusal.Any() || !(seller.base == base || letsIn(seller.base)) || !letsIn(buyer.base)) continue;
                                if (std::none_of(offers.open.begin(), offers.open.end(), [&](const fl::RunOffer& run) { return run.run.good == good.good && run.run.buyBase == seller.base && run.run.sellBase == buyer.base; })) {
                                    fl::RunOffer run;
                                    if (sm::FindRun(asker, good.good, seller.base, buyer.base, &run) && run.run.By(fl::WayChoice::Balanced).Found() && run.approach >= 0 && run.units > 0) { ++missed; note("left out: " + index->baseNames[At(seller.base)] + " > " + index->baseNames[At(buyer.base)]); }
                                }
                            }
                // What the page of the good names is of use, or the words say why not.
                for (const fl::Contraband& good : offers.goods) {
                    const sm::Ends ends = sm::WhereItPays(asker, good);
                    const std::string said = Said(ends.words);
                    for (const int end : {ends.buyBase, ends.sellBase})
                        if (end >= 0 && !(end == ends.buyBase && end == base) && !letsIn(end) && !Has(said, index->baseNames[At(end)])) { ++unknownWhy; note("named without a word: " + index->baseNames[At(end)]); }
                }
            }
    }
    std::printf("    %d pilots at %zu bases: open to a shut base %d, shut though it can be flown %d, left out %d, shut without a word %d, ends without a word %d, no tip %d, back to a shut base %d\n%s", looked, bases.size(), wrongOpen, wrongShut, missed, unsaid, unknownWhy, tip, backBad, first.c_str());
    CHECK_EQ(wrongOpen + wrongShut + missed + unsaid + unknownWhy + backBad, 0);
}

// The same pilot asked again, and asked on the game's thread, is told the same, letter for letter.
TEST(c3s_opus_the_same_words_on_the_games_thread_and_every_time)
{
    const fl::Index* const index = fulldata::Install();
    if (index == nullptr) return;
    const fl::PatrolMap& map = Patrols(*index);
    const fl::RepRules& rules = Rules(*index);
    const std::vector<std::string> names = rep::NamesApart(*index);
    std::vector<Save> pilots = Career(*index);
    std::mt19937 random(7);
    std::uniform_real_distribution<double> standing(-1.0, 1.0);
    for (int i = 0; i < 25; ++i) {
        Save made;
        made.file = "made up " + std::to_string(i);
        made.pilot = Somebody(*index, static_cast<int>(random() % index->universe.bases.size()));
        for (const fl::Faction& faction : index->factions.factions)
            made.pilot.standing[fl::ToLower(faction.nickname)] = i % 5 == 0 ? std::max(-1.0, std::min(1.0, std::round(standing(random) * 10.0) / 10.0)) : standing(random);
        made.pilot.money = 1000.0 + static_cast<double>(random() % 900000);
        made.pilot.hold = 20 + static_cast<int>(random() % 280);
        pilots.push_back(std::move(made));
    }
    int again = 0, thread = 0, pages = 0, pagesOff = 0;
    size_t letters = 0;
    for (const Save& one : pilots) {
        const fl::Known* const known = KnownOf(one);
        const std::string here = Everything(*index, map, known, one.pilot);
        letters += here.size();
        again += here != Everything(*index, map, known, one.pilot);
        std::string there;
        {
            const GamesThread on;
            there = Everything(*index, map, known, one.pilot);
        }
        if (here != there) {
            ++thread;
            size_t at = 0;
            while (at < here.size() && at < there.size() && here[at] == there[at]) ++at;
            at = at > 80 ? at - 80 : 0;
            std::printf("      %s: \"%s\" / \"%s\"\n", one.file.c_str(), here.substr(at, 160).c_str(), there.substr(at, 160).c_str());
        }
        for (int f = 0; f < static_cast<int>(names.size()); ++f) {
            ++pages;
            const std::string a = PageText(rep::MakePage(*index, rules, names, one.pilot, known, f));
            std::string b;
            {
                const GamesThread on;
                b = PageText(rep::MakePage(*index, rules, names, one.pilot, known, f));
            }
            if (a != b && ++pagesOff <= 3) {
                size_t at = 0;
                while (at < a.size() && at < b.size() && a[at] == b[at]) ++at;
                at = at > 80 ? at - 80 : 0;
                std::printf("      %s, %s: \"%s\" / \"%s\"\n", one.file.c_str(), names[At(f)].c_str(), a.substr(at, 160).c_str(), b.substr(at, 160).c_str());
            }
        }
    }
    std::printf("    %zu pilots, %zu letters of Black Market: %d differ when asked again, %d on the game's thread; %d pages of Reputation, %d differ\n", pilots.size(), letters, again, thread, pages, pagesOff);
    CHECK_EQ(again + thread + pagesOff, 0);
}

// Who is hostile where: the way's words and those of "Whom to square" about the same system. And what "Whom to square"
// promises where the story has closed the base.
TEST(c3s_opus_the_way_and_whom_to_square_agree)
{
    const fl::Index* const index = fulldata::Install();
    if (index == nullptr) return;
    const fl::PatrolMap& map = Patrols(*index);
    int runs = 0, legs = 0, silent = 0, extra = 0, promised = 0, realPromised = 0, hullPlaces = 0;
    std::string first;
    const auto note = [&first](const std::string& what) { if (first.size() < 1500) first += "      " + what + "\n"; };
    const auto look = [&](const fl::Known* known, const fl::Situation& pilot, bool real, const std::string& who) {
        const sm::Asker asker = sm::MakeAsker(*index, &map, known, &pilot);
        for (const fl::Contraband& good : fl::FindContraband(*index, asker.rules))
            for (const fl::Dealer& seller : good.sellers)
                for (const fl::Dealer& buyer : good.buyers) {
                    fl::RunOffer run;
                    if (seller.base == buyer.base || buyer.price <= seller.price || !sm::FindRun(asker, good.good, seller.base, buyer.base, &run)) continue;
                    ++runs;
                    for (const fl::WayChoice kind : {fl::WayChoice::Shortest, fl::WayChoice::Quietest, fl::WayChoice::Balanced}) {
                        const fl::Way& way = run.run.By(kind);
                        for (size_t leg = 0; leg < way.legs.size(); ++leg) {
                            ++legs;
                            const std::string said = Said(sm::LegWords(asker, run.run, kind, leg));
                            for (const fl::ToSquare& one : way.toSquare) {
                                const bool here = std::find(one.systems.begin(), one.systems.end(), way.legs[leg].system) != one.systems.end();
                                std::string name = index->factionNames[At(one.faction)];
                                if (one.hostile && here && !Has(said, name)) { ++silent; note(who + ": the way does not name " + name); }
                                if (one.hostile && here && !Has(said, "hostile")) ++silent;
                            }
                            if (Has(said, "are hostile") && std::none_of(way.toSquare.begin(), way.toSquare.end(), [&](const fl::ToSquare& one) { return one.hostile && std::find(one.systems.begin(), one.systems.end(), way.legs[leg].system) != one.systems.end(); })) { ++extra; note(who + ": hostile on the way only: " + said); }
                        }
                        for (const fl::ToSquare& one : way.toSquare) {
                            const std::string said = Said(sm::SquareWords(asker, run, one));
                            const bool shut = (one.ownsBuyBase && pilot.Closed(run.run.buyBase)) || (one.ownsSellBase && pilot.Closed(run.run.sellBase));
                            if (shut && one.hostile && !Has(said, "closed")) {
                                ++promised;
                                realPromised += real;
                                note(who + ", " + index->baseNames[At(run.run.buyBase)] + " > " + index->baseNames[At(run.run.sellBase)] + ": " + said);
                            }
                        }
                    }
                }
    };
    for (const Save& save : Career(*index)) look(&save.known, save.pilot, true, save.file);
    std::mt19937 random(11);
    std::uniform_real_distribution<double> standing(-1.0, 1.0);
    for (int i = 0; i < 6; ++i) {
        fl::Situation pilot = Somebody(*index, static_cast<int>(random() % index->universe.bases.size()));
        for (const fl::Faction& faction : index->factions.factions) pilot.standing[fl::ToLower(faction.nickname)] = standing(random);
        for (int c = 0; c < 20 && i % 2 == 1; ++c) pilot.closedBases[random() % pilot.closedBases.size()] = 1;
        look(nullptr, pilot, false, "made up " + std::to_string(i));
    }
    std::printf("    %d runs, %d systems flown through: %d hostile not named by the way, %d named only there; \"that stops above\" for a base the story has closed, not said there: %d (%d in the real saves)\n%s", runs, legs, silent, extra, promised, realPromised, first.c_str());
    (void)hullPlaces;
    CHECK_EQ(silent + extra, 0);
    CHECK_EQ(promised, 0);
}

// Every bribe's line for a lawful faction, usable or not, says that the scans go on; none for others does.
TEST(c3s_opus_every_lawful_bribe_says_that_scans_go_on)
{
    const fl::Index* const index = fulldata::Install();
    if (index == nullptr) return;
    const fl::RepRules& rules = Rules(*index);
    const std::vector<std::string> names = rep::NamesApart(*index);
    std::vector<Save> pilots = Career(*index);
    for (const double at : {-1.0, -0.95, -0.9, -0.9 + 1e-7, -0.6, -0.59, 0.0, 0.59, 0.6, 0.9 - 1e-7, 0.9, 1.0}) {
        Save made;
        made.file = "all at " + std::to_string(at);
        made.pilot = Somebody(*index, 0);
        for (const fl::Faction& faction : index->factions.factions) made.pilot.standing[fl::ToLower(faction.nickname)] = at;
        pilots.push_back(made);
        for (const fl::Faction& faction : index->factions.factions) if (faction.legality == fl::Legality::Lawful) made.pilot.standing[fl::ToLower(faction.nickname)] = 0.3;
        made.file += ", the law at 0.3";
        pilots.push_back(std::move(made));
    }
    int bribes = 0, lawful = 0, silent = 0, wrongly = 0, leap = 0, leapUnsaid = 0, order = 0, noGain = 0, down = 0;
    std::set<std::string> shown;
    for (const Save& one : pilots)
        for (int f = 0; f < static_cast<int>(names.size()); ++f) {
            const fl::Known* const known = KnownOf(one);
            const rep::Page page = rep::MakePage(*index, rules, names, one.pilot, known, f);
            std::vector<const rep::Way*> ways = {&page.bribe};
            for (const rep::Way& way : page.detours) ways.push_back(&way);
            for (const rep::Way* way : ways) {
                if (way->kind != fl::WayKind::Bribe || way->state == rep::Way::State::Closed) continue;
                ++bribes;
                const bool law = index->factions.factions[At(way->with)].legality == fl::Legality::Lawful;
                lawful += law;
                const bool said = Has(way->text, "The law still scans your hold.");
                silent += law && !said;
                wrongly += !law && said;
                // "+0.10", and the text beside it: the gain is what the bribe itself moves.
                const double before = one.pilot.Standing(Nick(*index, f)), from = std::max(-0.9, std::min(0.9, before));
                const double by = way->with == f ? 0.6 - before : std::max(0.0, 0.6 - one.pilot.Standing(Nick(*index, way->with))) * rules.effects[At(way->with)].ShareOf(f);
                const double worth = way->with == f ? by : std::max(-0.9, std::min(0.9, from + by)) - from;
                if (std::fabs(std::atof(way->gain.c_str()) - worth) > 0.0051) { ++order; shown.insert(one.file + ", " + names[At(f)] + ": " + way->title + " " + way->gain + " " + way->text); }
                if (worth <= 1e-6) ++noGain;
                const double after = way->with == f ? 0.6 : std::max(-0.9, std::min(0.9, before + by));
                if (after < before) ++down;
                const bool jump = way->with != f && after - before > worth + 1e-6;
                leap += jump;
                if (jump != Has(way->text, "Any first deed does that")) { ++leapUnsaid; shown.insert(one.file + ", " + names[At(f)] + ": " + way->title + " " + way->gain + " " + way->text); }
            }
        }
    std::printf("    %d bribes, %d for the law: %d silent, %d wrongly said; worth another number %d, worth nothing %d, lowers %d; %d with the way back, %d of those (or others) worded wrongly\n", bribes, lawful, silent, wrongly, order, noGain, down, leap, leapUnsaid);
    int n = 0;
    for (const std::string& line : shown) if (++n <= 6) std::printf("      %s\n", line.c_str());
    CHECK(lawful > 100);
    CHECK_EQ(silent + wrongly + order + noGain + down + leapUnsaid, 0);
}

// The order of "Best runs" is what the sentence above it says: by what a run brings on the average for each jump, and
// after those the ones that lose, by the whole loss.
TEST(c3s_opus_best_runs_are_in_the_order_the_words_name)
{
    const fl::Index* const index = fulldata::Install();
    if (index == nullptr) return;
    const fl::PatrolMap& map = Patrols(*index);
    std::vector<Save> pilots = Career(*index);
    for (int b = 0; b < static_cast<int>(index->universe.bases.size()); b += 9)
        for (const double money : {3000.0, 40000.0, 4000000.0}) {
            Save made;
            made.file = "made up at " + index->universe.bases[At(b)].nickname;
            made.pilot = Somebody(*index, b);
            made.pilot.money = money;
            pilots.push_back(std::move(made));
        }
    int lists = 0, rows = 0, off = 0, losersOff = 0, losers = 0, tipOff = 0, untold = 0;
    std::string first;
    for (const Save& one : pilots) {
        const sm::Asker asker = sm::MakeAsker(*index, &map, KnownOf(one), &one.pilot);
        const sm::Offers offers = sm::FindOffers(asker);
        for (const std::vector<fl::RunOffer>* list : {&offers.open, &offers.closed}) {
            ++lists;
            for (size_t i = 0; i < list->size(); ++i) {
                const fl::RunOffer& run = (*list)[i];
                ++rows;
                losers += !run.WorthIt();
                const int jumps = std::max(1, std::max(run.approach, 0) + run.run.By(run.judgedBy).jumps);
                const std::string tip = sm::RunTip(asker, run);
                if (std::fabs(run.expected / jumps - run.expectedPerJump) > 1e-6 * std::max(1.0, std::fabs(run.expected))) ++tipOff;
                if (tip.empty()) ++untold;
                if (i == 0) continue;
                const fl::RunOffer& above = (*list)[i - 1];
                if (run.WorthIt()) {
                    off += !above.WorthIt() || above.expected / std::max(1, std::max(above.approach, 0) + above.run.By(above.judgedBy).jumps) < run.expected / jumps - 1e-6;
                } else if (!above.WorthIt() && above.expected < run.expected - 1e-6) {
                    ++losersOff;
                    if (first.size() < 900) first += "      " + one.file + ": \"" + sm::RunTip(asker, above) + "\" stands above \"" + tip + "\" (" + std::to_string(above.expected) + ", " + std::to_string(run.expected) + ")\n";
                }
            }
        }
    }
    std::printf("    %d lists, %d rows, %d of them losing: %d worth it out of order, %d losing out of the order the words name; per jump wrong %d, no tip %d\n%s", lists, rows, losers, off, losersOff, tipOff, untold, first.c_str());
    CHECK_EQ(off + tipOff + untold, 0);
    CHECK_EQ(losersOff, 0);
    std::filesystem::path folder;
    CHECK(losers > 1 || !fulldata::Saves(&folder));  // only the real pilots have any
    CHECK(Has(sm::kRunsOrderTip, "for each jump on the average; those that lose come last, the smallest loss first"));
}

// Ew03 lies in one cloud of 100 km that takes 50 a second wherever one is. So a flight across it costs at
// least its own length at that rate, whichever way it goes, and more where a star has to be flown round.
TEST(c3s_opus_a_star_in_the_way_does_not_make_the_cloud_around_it_cheaper)
{
    const fl::Index* const index = fulldata::Install();
    if (index == nullptr) return;
    const fl::PatrolMap& map = Patrols(*index);
    const int system = index->universe.FindSystem("Ew03");
    if (system < 0) return;
    const fl::SystemPatrols& here = map.systems[At(system)];
    const size_t n = here.places.size();
    int flights = 0, through = 0, tooLittle = 0;
    for (size_t a = 0; a < n; ++a)
        for (size_t b = 0; b < n; ++b) {
            if (a == b || here.places[a].object.find("_to_") == std::string::npos || here.places[b].object.find("_to_") == std::string::npos) continue;
            const fl::Passage& flight = here.straight[a * n + b];
            const double least = flight.openMetres / fl::kCruiseMetresPerSecond * 50.0;
            ++flights;
            through += flight.danger;
            if (flight.hullDamage < 0.95 * least) {
                ++tooLittle;
                if (a < b) std::printf("      %s > %s: %.1f km at 50 a second take %.0f, said %.0f%s\n", here.places[a].object.c_str(), here.places[b].object.c_str(), flight.openMetres / 1000.0, least, flight.hullDamage, flight.danger ? " (a star in the way)" : "");
            }
        }
    // What the page says of such a run.
    const fl::Situation pilot = Somebody(*index, index->universe.FindBase("Bw05_03_Base"));
    const sm::Asker asker = sm::MakeAsker(*index, &map, nullptr, &pilot);
    for (const fl::Contraband& good : fl::FindContraband(*index, asker.rules)) {
        fl::RunOffer run;
        if (sm::FindRun(asker, good.good, pilot.base, index->universe.FindBase("Li01_01_Base"), &run))
            for (const fl::WayChoice kind : {fl::WayChoice::Shortest, fl::WayChoice::Quietest, fl::WayChoice::Balanced}) {
                const fl::Way& way = run.run.By(kind);
                std::printf("      %s > %s, %s: %s\n", index->baseNames[At(run.run.buyBase)].c_str(), index->baseNames[At(run.run.sellBase)].c_str(), sm::WayName(kind), sm::AboutHull(way).c_str());
                for (size_t leg = 0; leg < way.legs.size(); ++leg)
                    if (way.legs[leg].system == system) std::printf("        %s\n", Said(sm::LegWords(asker, run.run, kind, leg)).c_str());
            }
        if (run.run.sellBase >= 0) std::printf("      %s\n", Said(sm::RunWords(asker, run)).c_str());
    }
    std::printf("    %d flights between the ways out of Ew03, %d through its star, %d told less than the cloud takes on any way\n", flights, through, tooLittle);
    CHECK(flights > 0);
    CHECK_EQ(tooLittle, 0);
}

// Bribes against jobs, with the one asked about at the limit, a hair inside it and where only the story puts them: in the
// order of what each is worth by the rule written again here, after the way back to the limit.
TEST(c3s_opus_the_plan_is_in_the_order_of_what_each_way_is_worth)
{
    const fl::Index* const index = fulldata::Install();
    if (index == nullptr) return;
    const fl::RepRules& rules = Rules(*index);
    const int factions = static_cast<int>(rules.effects.size());
    int plans = 0, ways = 0, off = 0, order = 0, useless = 0, bribesFirst = 0, jobsFirst = 0;
    for (const double at : {-1.0, -0.95, -0.9 - 1e-7, -0.9, -0.9 + 1e-7, -0.6, 0.0, 0.9 - 1e-3, 0.9 - 1e-7, 0.9, 0.9 + 1e-7, 1.0})
        for (const double others : {-1.0, -0.9, -0.3, 0.1, 0.59})
            for (int asked = 0; asked < factions; ++asked) {
                fl::Situation pilot = Somebody(*index, 0);
                pilot.money = 1e9;
                for (int f = 0; f < factions; ++f) pilot.standing[Nick(*index, f)] = f == asked ? at : others;
                fl::RepQuery query;
                query.faction = asked;
                query.pilot = &pilot;
                query.fights = query.detours = 100000;
                const fl::RepPlan plan = fl::PlanStanding(*index, rules, query);
                ++plans;
                double last = 0.0;
                fl::WayState state = fl::WayState::Open;
                for (size_t i = 0; i < plan.detours.size(); ++i) {
                    const fl::RepWay& way = plan.detours[i];
                    ++ways;
                    const fl::RepEffects& effects = rules.effects[At(way.with)];
                    const double by = (way.kind == fl::WayKind::Bribe ? std::max(0.0, 0.6 - others) : effects.missionDone) * effects.ShareOf(asked);
                    const double from = std::max(-0.9, std::min(0.9, at)), worth = std::max(-0.9, std::min(0.9, from + by)) - from;
                    off += std::fabs(way.Gain() - worth) > 1e-9;
                    useless += worth < 5e-7;
                    if (i > 0 && way.state == state && worth > last + 1.1e-6) ++order;
                    if (i == 0) ++(way.kind == fl::WayKind::Bribe ? bribesFirst : jobsFirst);
                    last = worth;
                    state = way.state;
                }
            }
    std::printf("    %d plans, %d ways round: worth another number %d, worth nothing %d, out of order %d; a bribe first %d times, jobs %d\n", plans, ways, off, useless, order, bribesFirst, jobsFirst);
    CHECK(ways > 1000);
    CHECK_EQ(off + useless + order, 0);
}
