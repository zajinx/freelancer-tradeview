// Review of 0.5.0, part 3 (the pages), r3b-opus: what the pages leave the player with, on the mini
// install and on a real one with real saves. The two on the real install failed on the reviewed tree; the one on the
// mini install passed there (it has no faction that is hostile and does not scan).
#include "testing.h"

#include <algorithm>
#include <cstdio>
#include <string>
#include <vector>

#include "fixture_install.h"
#include "fixture_saves.h"
#include "fldata/repplan.h"
#include "fldata/savegame.h"
#include "fulldata.h"
#include "plugin/ui/black_market_model.h"
#include "plugin/ui/reputation_view.h"

namespace {

namespace rep = tv::ui::rep;
namespace sm = tv::ui::smuggling;

const fl::Index& Mini()
{
    static fl::Index index;
    static bool built = false;
    if (!built) {
        std::string error;
        CHECK(fl::BuildIndex(MiniExe(), &index, &error));
        built = true;
    }
    return index;
}

struct Player {
    fl::Situation pilot;
    fl::Known known;
};

Player MiniPlayer(const char* save)
{
    Player player;
    fl::Pilot raw;
    std::string error;
    CHECK(fl::LoadPilot(FixtureSaves() / save, &raw, &error));
    player.pilot = fl::MakeSituation(Mini(), raw);
    player.known = KnownFrom(Mini().universe, save);
    return player;
}

bool RealPlayer(const fl::Index& index, Player* player)
{
    std::filesystem::path folder;
    if (!fulldata::Saves(&folder))
        return false;
    fl::SaveFile newest;
    fl::Pilot raw;
    fl::Visited visited;
    std::string error;
    if (!fl::NewestSave(folder, &newest) || !fl::LoadPilot(newest.path, &raw, &error) || !fl::LoadVisited(newest.path, &visited, &error))
        return false;
    player->pilot = fl::MakeSituation(index, raw);
    player->known = fl::MakeKnown(index.universe, visited);
    return true;
}

// Of the bribes a page advises: how many are for a lawful faction, and how many of those say nothing of
// scans in what stands there while the way is folded (its title, its text and its caution; `notes` are
// drawn only when it is unfolded, and it starts folded).
void Bribes(const fl::Index& index, const Player& player, const fl::Known* known, int* lawful, int* silent)
{
    fl::RepRules rules;
    fl::LoadRepRules(index.files.dataDir, index.factions, index.universe, &rules);
    const std::vector<std::string> names = rep::NamesApart(index);
    std::string example;
    for (size_t f = 0; f < index.factions.factions.size(); ++f) {
        const rep::Page page = rep::MakePage(index, rules, names, player.pilot, known, static_cast<int>(f));
        std::vector<const rep::Way*> ways = {&page.bribe};
        for (const rep::Way& way : page.detours)
            ways.push_back(&way);
        for (const rep::Way* way : ways) {
            if (way->kind != fl::WayKind::Bribe || way->state == rep::Way::State::Closed || way->with < 0 ||
                index.factions.factions[static_cast<size_t>(way->with)].legality != fl::Legality::Lawful)
                continue;
            ++*lawful;
            const std::string seen = way->title + " " + way->text + " " + way->caution + " " + page.verdict;
            if (seen.find("scan") != std::string::npos)
                continue;
            if (++*silent == 1)
                example = page.name + ": " + way->title + ": " + way->text + (way->caution.empty() ? "" : " " + way->caution);
        }
    }
    std::printf("    bribes for lawful factions advised: %d; without a word on scans while folded: %d (%s)\n", *lawful, *silent, example.c_str());
}

// Over every way of every run offered: how often "Whom to square" says of a faction that its ships attack in a
// system, while "The way" does not name it in that system; and how often it says there, in green, that no
// patrol that looks for the good comes near, although such a faction flies there.
void Attackers(const fl::Index& index, const Player& player, int* said, int* missing, int* green)
{
    fl::PatrolMap patrols;
    fl::LoadPatrols(index, &patrols);
    const sm::Asker asker = sm::MakeAsker(index, &patrols, &player.known, &player.pilot);
    const sm::Offers offers = sm::FindOffers(asker);
    std::string example, greenExample;
    for (const std::vector<fl::RunOffer>* runs : {&offers.open, &offers.closed})
        for (const fl::RunOffer& offer : *runs)
            for (const fl::WayChoice kind : {fl::WayChoice::Shortest, fl::WayChoice::Quietest, fl::WayChoice::Balanced}) {
                const fl::Way& way = offer.run.By(kind);
                for (size_t leg = 0; leg < way.legs.size(); ++leg) {
                    const int system = way.legs[leg].system;
                    const std::vector<sm::Phrase> words = sm::LegWords(asker, offer.run, kind, leg);
                    std::string text;
                    bool allClear = false;
                    for (const sm::Phrase& phrase : words) {
                        text += phrase.text + " ";
                        allClear = allClear || phrase.tone == sm::Tone::Good;
                    }
                    bool enemy = false;
                    for (const fl::ToSquare& one : way.toSquare) {
                        if (!one.hostile || one.robs || std::find(one.systems.begin(), one.systems.end(), system) == one.systems.end())
                            continue;
                        std::string square;
                        for (const sm::Phrase& phrase : sm::SquareWords(asker, offer, one))
                            square += phrase.text + " ";
                        if (square.find("Their ships attack you") == std::string::npos)
                            continue;
                        ++*said;
                        const std::string& name = index.factionNames[static_cast<size_t>(one.faction)];
                        if (text.find(name) != std::string::npos)
                            continue;
                        enemy = true;
                        if (++*missing == 1)
                            example = index.systemNames[static_cast<size_t>(system)] + ": the way: " + text + "/ whom to square: " + name + ": " + square;
                    }
                    if (enemy && allClear && ++*green == 1)
                        greenExample = index.systemNames[static_cast<size_t>(system)] + ": " + text;
                }
            }
    std::printf("    said to attack in a system on a way: %d; of these not named by The way there: %d; with a green line there: %d\n      %s\n      %s\n", *said, *missing,
                *green, example.c_str(), greenExample.c_str());
}

}  // namespace

TEST(r3b_full_a_bribe_for_the_law_says_folded_that_scans_go_on)
{
    const fl::Index* const index = fulldata::Install();
    Player player;
    if (index == nullptr || !RealPlayer(*index, &player)) return;
    int lawful = 0, silent = 0;
    Bribes(*index, player, &player.known, &lawful, &silent);
    CHECK(lawful > 0);
    CHECK_EQ(silent, 0);
}

TEST(r3b_the_way_names_who_is_said_to_attack_on_it)
{
    int said = 0, missing = 0, green = 0;
    Attackers(Mini(), MiniPlayer("log-last.fl"), &said, &missing, &green);
    CHECK(said > 0);
    CHECK_EQ(missing, 0);
    CHECK_EQ(green, 0);
}

TEST(r3b_full_the_way_names_who_is_said_to_attack_on_it)
{
    const fl::Index* const index = fulldata::Install();
    Player player;
    if (index == nullptr || !RealPlayer(*index, &player)) return;
    int said = 0, missing = 0, green = 0;
    Attackers(*index, player, &said, &missing, &green);
    CHECK(said > 0);
    CHECK_EQ(missing, 0);
    CHECK_EQ(green, 0);
}
