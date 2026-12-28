// c3p-opus, last check of the Black Market and the Reputation page: every sentence the two pages take from their
// models, for every good, every run, every way and every faction of an install and for pilots of every kind, held
// against what those pages may never say. With C3P_SAY set to a file each sentence is written there once, its
// numbers as '#', with how often it was said and one example.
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
#include <cctype>
#include <cstdio>
#include <fstream>
#include <map>
#include <random>
#include <string>
#include <vector>

namespace {

namespace sm = tv::ui::smuggling;
namespace rep = tv::ui::rep;

size_t At(int i) { return static_cast<size_t>(i); }
bool Has(const std::string& text, const char* part) { return text.find(part) != std::string::npos; }

struct Sentence {
    int times = 0;
    std::string example;
};
std::map<std::string, Sentence> g_said;
int g_broken = 0;

// `where` it stands: "run", "leg", "bribe" ...
void Note(const char* where, const std::string& text)
{
    if (text.empty())
        return;
    std::string shape = std::string(where) + "\t";
    for (size_t i = 0; i < text.size(); ++i) {
        const bool digit = std::isdigit(static_cast<unsigned char>(text[i])) != 0;
        if (!digit)
            shape += text[i];
        else if (shape.back() != '#')
            shape += '#';
    }
    Sentence& one = g_said[shape];
    if (one.times++ == 0)
        one.example = text;
    const bool percent = Has(text, "%") || Has(text, "per cent") || Has(text, "percent") || Has(text, "chance") || Has(text, "probab");
    const bool hull = Has(text, "hull") && !Has(text, "hull and equipment share it") && !Has(text, "hull of an armed ship") && !Has(text, "have hulls of") && !Has(text, "For the hull alone");
    if (percent || hull) {
        if (g_broken++ < 20)
            std::printf("    %s: %s\n", where, text.c_str());
    }
}
void Note(const char* where, const std::vector<sm::Phrase>& words)
{
    for (const sm::Phrase& phrase : words)
        Note(where, phrase.text);
}

fl::Situation Somebody(const fl::Index& index, double standing, double money, const char* base)
{
    fl::Situation pilot;
    pilot.name = "Somebody";
    pilot.closedJumps.assign(index.universe.jumps.size(), 0);
    pilot.closedBases.assign(index.universe.bases.size(), 0);
    pilot.base = index.universe.FindBase(base);
    pilot.system = pilot.base >= 0 ? index.universe.bases[At(pilot.base)].system : -1;
    pilot.money = money;
    pilot.hold = 80;
    pilot.rank = 38;
    for (const fl::Faction& faction : index.factions.factions)
        pilot.standing[fl::ToLower(faction.nickname)] = standing;
    return pilot;
}

struct Who {
    const char* name;
    fl::Situation pilot;
    bool noPilot = false;
};

}  // namespace

TEST(c3p_opus_what_the_two_pages_may_never_say)
{
    const fl::Index* const index = fulldata::Install();
    if (index == nullptr)
        return;
    const fl::Universe& universe = index->universe;
    fl::PatrolMap map;
    fl::LoadPatrols(*index, &map);
    fl::RepRules rules;
    fl::LoadRepRules(index->files.dataDir, index->factions, universe, &rules);
    const std::vector<std::string> names = rep::NamesApart(*index);
    const size_t factions = index->factions.factions.size();

    std::vector<Who> all;
    all.push_back({"liked", Somebody(*index, 0.3, 400000.0, "Li01_01_Base")});
    all.push_back({"friend", Somebody(*index, 0.9, 400000.0, "Li01_01_Base")});
    all.push_back({"hostile", Somebody(*index, -0.8, 400000.0, "Li01_01_Base")});
    all.push_back({"hair", Somebody(*index, -0.5999, 5000.0, "Li01_01_Base")});
    all.push_back({"broke", Somebody(*index, 0.0, 0.0, "Li01_01_Base")});
    all.push_back({"shut", Somebody(*index, 0.3, 400000.0, "Li01_01_Base")});
    for (size_t i = 0; i < all.back().pilot.closedBases.size(); i += 2)
        all.back().pilot.closedBases[i] = 1;
    all.push_back({"nobody", fl::Situation(), true});

    size_t runs = 0, navies = 0;
    for (const Who& who : all) {
        const fl::Situation* const pilot = who.noPilot ? nullptr : &who.pilot;
        const sm::Asker asker = sm::MakeAsker(*index, &map, nullptr, pilot);
        const sm::Offers offers = sm::FindOffers(asker);
        Note("why no runs", sm::WhyNoRuns(asker, offers).text);
        for (const fl::RunOffer& offer : offers.open) {
            CHECK(sm::TakesLoad(asker, offer.run.sellBase) && sm::TakesIn(asker, offer.run.buyBase));
            Note("run at the pointer", sm::RunTip(asker, offer));
        }
        for (const fl::RunOffer& offer : offers.closed)
            Note("shut run at the pointer", sm::RunTip(asker, offer));

        for (const fl::Contraband& good : offers.goods) {
            Note("who looks", sm::WhoLooks(*index, good));
            const sm::Ends ends = sm::WhereItPays(asker, good);
            Note("where it pays", ends.words);
            // A buyer or seller the pilot cannot go to is not named without a word about it.
            const bool shut = (ends.sellBase >= 0 && !sm::TakesLoad(asker, ends.sellBase)) || (ends.buyBase >= 0 && !sm::TakesIn(asker, ends.buyBase));
            if (shut && ends.words.empty()) {
                ++g_broken;
                std::printf("    %s, %s: %d > %d is shut and nothing says so\n", who.name, index->goodNames[At(good.good)].c_str(), ends.buyBase, ends.sellBase);
            }
            if (good.sellBase < 0)
                Note("why not this", sm::WhyNotThis(asker, good));
            Note("fences", sm::FencesHeading(asker, good));
            Note("fences", sm::FencesFoot(good, 8));
            for (const fl::Dealer& seller : good.sellers)
                for (const fl::Dealer& buyer : good.buyers) {
                    fl::RunOffer offer;
                    if (buyer.base == seller.base || !sm::FindRun(asker, good.good, seller.base, buyer.base, &offer) || !offer.run.By(fl::WayChoice::Shortest).Found())
                        continue;
                    ++runs;
                    const std::vector<sm::Phrase> words = sm::RunWords(asker, offer);
                    Note("run", words);
                    if (pilot != nullptr && !sm::TakesLoad(asker, buyer.base)) {
                        bool said = false;
                        for (const sm::Phrase& phrase : words)
                            said = said || (phrase.tone != sm::Tone::Plain && Has(phrase.text, index->baseNames[At(buyer.base)].c_str()));
                        CHECK(said);
                    }
                    Note("start", sm::StartWords(asker, offer).text);
                    Note("back", sm::BackWords(asker, offer).text);
                    for (const fl::WayChoice choice : {fl::WayChoice::Shortest, fl::WayChoice::Balanced, fl::WayChoice::Quietest}) {
                        const fl::Way& way = offer.run.By(choice);
                        Note("patrols", sm::AboutPatrols(way.watch));
                        Note("wear", sm::WearLine(way));
                        for (size_t leg = 0; leg < way.legs.size(); ++leg)
                            Note("leg", sm::LegWords(asker, offer.run, choice, leg));
                        for (const fl::ToSquare& one : way.toSquare)
                            Note("square", sm::SquareWords(asker, offer, one));
                    }
                }
        }
        if (pilot == nullptr)
            continue;
        for (size_t f = 0; f < factions; ++f) {
            const rep::Page page = rep::MakePage(*index, rules, names, *pilot, nullptr, static_cast<int>(f));
            Note("verdict", page.verdict);
            std::vector<const rep::Way*> ways = {&page.bribe, &page.jobs};
            for (const std::vector<rep::Way>* list : {&page.fights, &page.detours})
                for (const rep::Way& way : *list)
                    ways.push_back(&way);
            for (const rep::Way* way : ways) {
                const char* const kind = way->kind == fl::WayKind::Bribe ? "bribe" : way->kind == fl::WayKind::Fight ? "fight" : "job";
                Note(kind, way->text);
                Note(kind, way->caution);
                Note(kind, way->more);
                for (const std::string& note : way->notes)
                    Note(kind, note);
                for (const rep::Place& place : way->places) {
                    Note("who", place.who);
                    for (const rep::Hurdle& hurdle : place.first)
                        Note("hurdle", hurdle.text);
                }
                // Every bribe for one the law's side, said without unfolding.
                if (way->kind == fl::WayKind::Bribe && way->state != rep::Way::State::Closed && way->with >= 0 &&
                    index->factions.factions[At(way->with)].legality == fl::Legality::Lawful && !Has(way->text, "The law still scans your hold.")) {
                    ++g_broken;
                    std::printf("    %s: %s: %s\n", who.name, way->title.c_str(), way->text.c_str());
                }
            }
            const std::string nickname = fl::ToLower(index->factions.factions[f].nickname);
            if (nickname == "li_n_grp" || nickname == "br_n_grp" || nickname == "ku_n_grp" || nickname == "rh_n_grp") {
                ++navies;
                CHECK(page.bribe.state == rep::Way::State::Closed);
                CHECK(page.bribe.text == "Nobody sells a bribe for them.");
            }
            fl::RepQuery query;
            query.faction = static_cast<int>(f);
            query.pilot = pilot;
            Note("black market's bribe", sm::BribeWords(*index, fl::PlanStanding(*index, rules, query)).text);
        }
    }
    for (const sm::Lesson& lesson : sm::HowItWorks())
        for (const std::string& point : lesson.points)
            Note("lesson", point);
    std::printf("    %zu runs, %zu pages of navies, %zu different sentences\n", runs, navies, g_said.size());
    CHECK(runs > 0);
    CHECK_EQ(navies, static_cast<size_t>(4 * 6));
    CHECK_EQ(g_broken, 0);

    const std::string file = fulldata::Variable("C3P_SAY");
    if (file.empty())
        return;
    std::ofstream out(file, std::ios::binary);
    for (const auto& [shape, one] : g_said)
        out << shape.substr(0, shape.find('\t')) << '\t' << one.times << '\t' << one.example << '\n';
}

// "Likely to cost more than it brings: too closely watched" stands above a table of three ways and is worked out from
// one of them, the balanced one. Whether another of the three would pay after all, by the same sums.
TEST(c3p_opus_no_run_is_called_a_loss_that_pays_by_another_way)
{
    const fl::Index* const index = fulldata::Install();
    if (index == nullptr)
        return;
    fl::PatrolMap map;
    fl::LoadPatrols(*index, &map);
    std::vector<Who> all;
    all.push_back({"rich, liked, small hold", Somebody(*index, 0.3, 2000000.0, "Li01_01_Base")});
    all.back().pilot.hold = 35;
    all.push_back({"rich, neutral", Somebody(*index, 0.0, 2000000.0, "Li01_01_Base")});
    all.push_back({"rich, hostile to all", Somebody(*index, -0.8, 2000000.0, "Li01_01_Base")});
    int wrong = 0, shown = 0;
    for (const Who& who : all) {
        const sm::Asker asker = sm::MakeAsker(*index, &map, nullptr, &who.pilot);
        const sm::Offers offers = sm::FindOffers(asker);
        int losing = 0, here = 0, listed = 0;
        const auto pays = [&](const fl::RunOffer& offer, double* by) {
            *by = 0.0;
            for (const fl::WayChoice kind : {fl::WayChoice::Shortest, fl::WayChoice::Quietest}) {
                const fl::Way& way = offer.run.By(kind);
                if (way.Found() && way.watch.notKnown == 0)
                    *by = std::max(*by, offer.profit * way.watch.Odds() - offer.cost * (1.0 - way.watch.Odds()));
            }
            return *by > 0.0;
        };
        for (const fl::Contraband& good : offers.goods)
            for (const fl::Dealer& seller : good.sellers)
                for (const fl::Dealer& buyer : good.buyers) {
                    fl::RunOffer offer;
                    double by = 0.0;
                    if (buyer.base == seller.base || buyer.price <= seller.price || !sm::FindRun(asker, good.good, seller.base, buyer.base, &offer) ||
                        !offer.run.By(fl::WayChoice::Balanced).Found() || offer.WorthIt())
                        continue;
                    ++losing;
                    if (!pays(offer, &by))
                        continue;
                    if (++here <= 6)
                        std::printf("    %s: %s, %s > %s: %.0f on the average by the balanced way (%d jumps, %s), %.0f by the quietest (%d jumps, %s)\n", who.name,
                                    index->goodNames[At(good.good)].c_str(), index->baseNames[At(seller.base)].c_str(), index->baseNames[At(buyer.base)].c_str(), offer.expected,
                                    offer.run.By(fl::WayChoice::Balanced).jumps, sm::LevelName(offer.run.By(fl::WayChoice::Balanced).watch.Level()), by,
                                    offer.run.By(fl::WayChoice::Quietest).jumps, sm::LevelName(offer.run.By(fl::WayChoice::Quietest).watch.Level()));
                }
        for (const std::vector<fl::RunOffer>* list : {&offers.open, &offers.closed})
            for (const fl::RunOffer& offer : *list) {
                double by = 0.0;
                listed += !offer.WorthIt() && offer.run.By(fl::WayChoice::Balanced).Found() && pays(offer, &by);
            }
        std::printf("    %s: %d runs are called a loss, %d of them pay by another way of the three; %d of those are in the page's lists\n", who.name, losing, here, listed);
        wrong += here;
        shown += listed;
    }
    // The same for pilots who know forty bases, as the page is used: what its list says over all, and of each run.
    {
        std::mt19937 dice(20261227);
        std::vector<int> selling;  // someone who has found no smuggler's base has no list at all
        for (const fl::Contraband& good : fl::FindContraband(*index, {}))
            for (const fl::Dealer& seller : good.sellers)
                selling.push_back(seller.base);
        int pilots = 0, runsListed = 0, called = 0, untrue = 0, none = 0, noneUntrue = 0;
        for (int turn = 0; turn < 300; ++turn) {
            fl::Known known;
            known.systems.assign(index->universe.systems.size(), 1);
            known.jumps.assign(index->universe.jumps.size(), 1);
            known.bases.assign(index->universe.bases.size(), 0);
            for (int i = 0; i < 40; ++i)
                known.bases[dice() % known.bases.size()] = 1;
            for (int i = 0; i < 2; ++i)
                known.bases[At(selling[dice() % selling.size()])] = 1;
            fl::Situation pilot = Somebody(*index, 0.3, 200000.0, "Li01_01_Base");
            pilot.hold = 35;
            const sm::Asker asker = sm::MakeAsker(*index, &map, &known, &pilot);
            const sm::Offers offers = sm::FindOffers(asker);
            if (offers.open.empty())
                continue;
            ++pilots;
            bool one = false;
            for (const fl::RunOffer& offer : offers.open) {
                ++runsListed;
                if (offer.WorthIt())
                    continue;
                ++called;
                const fl::Way& way = offer.run.By(fl::WayChoice::Quietest);
                const bool pays = way.Found() && offer.profit * way.watch.Odds() > offer.cost * (1.0 - way.watch.Odds());
                untrue += pays;
                one = one || pays;
            }
            const bool saysNone = Has(sm::WhyNoRuns(asker, offers).text, "None of these is likely to pay");
            none += saysNone;
            noneUntrue += saysNone && one;
        }
        std::printf("    %d pilots with 40 bases: %d runs listed, %d called a loss, %d of those pay by the quietest way; the list says 'None of these is likely to pay' to %d, wrongly to %d\n",
                    pilots, runsListed, called, untrue, none, noneUntrue);
        CHECK_EQ(untrue, 0);
        CHECK_EQ(noneUntrue, 0);
    }
    if (std::filesystem::path folder; fulldata::Saves(&folder)) {
        const std::vector<fl::CareerEntry> career = fl::ReadCareer(folder, nullptr);
        if (!career.empty()) {
            all.push_back({"the newest save, with 2,000,000 credits", fl::MakeSituation(*index, career.back().pilot)});
            all.back().pilot.money = 2000000.0;
        }
    }
    // How many of the runs the lists show in green take more off the ship on every way than any ship has.
    for (const Who& who : all) {
        const sm::Offers offers = sm::FindOffers(sm::MakeAsker(*index, &map, nullptr, &who.pilot));
        int worth = 0, marked = 0, every = 0, most = 0;
        for (const fl::RunOffer& offer : offers.open) {
            if (!offer.WorthIt())
                continue;
            ++worth;
            const double a = offer.run.By(fl::WayChoice::Shortest).hullDamage, b = offer.run.By(fl::WayChoice::Balanced).hullDamage, c = offer.run.By(fl::WayChoice::Quietest).hullDamage;
            const double least = std::min(a, std::min(b, c));
            marked += std::max(a, std::max(b, c)) >= fl::kHullToSpare;
            every += least >= fl::kHullToSpare;
            most += least >= 12600.0;
        }
        std::printf("    %s: %d open runs in green; damage on some way %d, on every way %d, more on every way than the strongest hull %d\n", who.name, worth, marked, every, most);
    }
    CHECK_EQ(wrong, 0);
    CHECK_EQ(shown, 0);
}
