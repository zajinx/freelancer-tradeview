// A faction whose name in the game's files is nothing that can be read: a single space in the real game. It has no
// name then, in the index and on every page: what is said of it is what is said where a faction is not known, and
// neither an empty label nor its nickname is shown.
#include "testing.h"

#include <algorithm>
#include <cstdio>
#include <fstream>
#include <initializer_list>
#include <iterator>
#include <string>
#include <vector>

#include "fldata/basepage.h"
#include "fldata/eventwords.h"
#include "fldata/ini_reader.h"
#include "fldata/reprules.h"
#include "page_window.h"
#include "plugin/data/memory.h"
#include "plugin/ui/reputation_view.h"
#include "plugin/ui/ui_common.h"

namespace {

using namespace pages;
namespace fs = std::filesystem;
namespace rep = tv::ui::rep;

constexpr int kNavy = 0, kPolice = 1, kBandits = 2, kAnglers = 3, kDrifters = 4, kSpace = 5;  // in the order of InitialWorld.ini

// The mini install once more, but the Police (they own Beta Station, scan for gold and patrol the gate there) are
// called a tab, a space that does not break and another space, and the Bandits (robbers, who want it too) have an id
// that no text belongs to. The sixth has a single space for a name as it is.
const fl::Index& Blank()
{
    static fl::Index index;
    static bool built = false;
    if (built)
        return index;
    built = true;
    const fs::path folder = MiniInstall() / "scratch" / "nameless";
    std::error_code ec;
    fs::remove_all(folder, ec);
    fs::create_directories(folder, ec);
    fs::copy(MiniInstall() / "DATA", folder / "DATA", fs::copy_options::recursive, ec);
    fs::copy(MiniExe(), folder / "EXE", fs::copy_options::recursive, ec);
    const fs::path file = folder / "DATA" / "InitialWorld.ini";
    std::ifstream in(file, std::ios::binary);
    std::string text{std::istreambuf_iterator<char>(in), std::istreambuf_iterator<char>()};
    in.close();
    for (const auto& [was, is] : {std::pair<std::string, std::string>{"ids_name = 65598", "ids_name = 65605"}, {"ids_name = 65600", "ids_name = 65735"}}) {
        const size_t at = text.find(was);
        CHECK(at != std::string::npos && text.find(was, at + 1) == std::string::npos);
        if (at != std::string::npos)
            text.replace(at, was.size(), is);
    }
    std::ofstream(file, std::ios::binary) << text;
    std::string error;
    CHECK(fl::BuildIndex(folder / "EXE", &index, &error));
    return index;
}

int Beta() { return Mini().universe.FindBase("Bb01_01_Base"); }
int Gold() { return Mini().goods.FindGood("commodity_gold"); }

std::string FirstOf(std::initializer_list<const char*> these, const std::string& text)
{
    for (const char* const one : these)
        if (fl::ToLower(text).find(one) != std::string::npos)
            return std::string("'") + one + "' in: " + text;
    return std::string();
}

// What nobody may read: a nickname, or an article before no name.
std::string Wrong(const std::string& text) { return FirstOf({"_grp", "the an ", "the the "}, text); }

// Nor a place where a name should be and is not. For what the pages tell the log: in the record of the text drawn, a
// name that leads somewhere is always missing.
std::string Gap(const std::string& text)
{
    const std::string wrong = Wrong(text);
    return !wrong.empty() ? wrong : FirstOf({"owned by ,", "owned by .", "with ;", "with .", " , ", "for against", " by ."}, text);
}

std::string AllSaid(const std::string& beginning)
{
    std::string all;
    for (const std::string& line : stand_ins::Logged())
        if (line.compare(0, beginning.size(), beginning) == 0)
            all += line.substr(beginning.size()) + "\n";
    return all;
}

std::string All(const std::vector<sm::Phrase>& phrases)
{
    std::string text;
    for (const sm::Phrase& phrase : phrases)
        text += (text.empty() ? "" : " | ") + phrase.text;
    return text;
}

}  // namespace

TEST(nameless_a_name_that_shows_nothing_is_none)
{
    const fl::Index& index = Blank();
    CHECK_EQ(index.factionNames.size(), size_t(6));
    if (index.factionNames.size() != 6)
        return;
    CHECK_EQ(index.factionNames[kNavy], std::string("Alpha Navy"));
    CHECK_EQ(index.factionNames[kPolice], std::string());
    CHECK_EQ(index.factionNames[kBandits], std::string());
    CHECK_EQ(index.factionNames[kAnglers], std::string("Anglers"));
    CHECK_EQ(index.factionNames[kSpace], std::string());
    CHECK_EQ(index.baseOwner[static_cast<size_t>(Beta())], kPolice);  // whose it is still counts: for docking, and for the colours
    CHECK_EQ(fl::FactionInWords(index, kPolice), std::string("an unknown faction"));
    CHECK_EQ(fl::FactionInWords(index, kPolice, true), std::string("An unknown faction"));
    CHECK_EQ(fl::FactionInWords(index, kAnglers, true), std::string("Anglers"));
    CHECK_EQ(fl::FactionInWords(index, -1), std::string("an unknown faction"));
}

TEST(nameless_the_owner_of_a_base_is_not_known)
{
    const Player player = Now("log-last.fl");
    static fl::Lore lore;
    static fl::Index index;  // the page keeps hold of it
    index = Blank();
    CHECK(fl::MakeBasePage(index, nullptr, Beta(), 40).ownerUnread);
    const auto header = [&](const fl::Lore* from) {
        Window window(ui::DrawStations, 1000.0f, 600.0f);
        window.frame.index = &index;
        window.frame.pilot = &player.pilot;
        window.frame.lore = from;
        window.Draw();
        window.frame.shared->showBase = Beta();
        CHECK(Has(Flat(window.Draw()), "Owner unknown."));
        return Said("ui: station 'Beta Station' header: ");
    };
    CHECK_EQ(header(nullptr), std::string("Owner unknown."));

    {
        Window window(ui::DrawStations, 1000.0f, 600.0f);
        window.frame.index = &index;
        window.frame.pilot = &player.pilot;
        CHECK_EQ(ui::OwnerLine(window.frame, Beta()), std::string());  // at the pointer, as for a base nobody owns
        fl::Attitude attitude = fl::Attitude::Neutral;
        double standing = 0.0;
        CHECK(ui::BaseAttitude(window.frame, Beta(), &attitude, &standing));  // the colour of its name still tells
        CHECK(!ui::LeadsSomewhere(window.frame, ui::Leads::Faction, kPolice) && ui::LeadsSomewhere(window.frame, ui::Leads::Faction, kNavy));
    }

    // By its mission it is theirs, and in no file.
    fl::Base& base = index.universe.bases[static_cast<size_t>(Beta())];
    base.owner.clear();
    base.doors.clear();
    index.baseOwner[static_cast<size_t>(Beta())] = -1;
    fl::StoryBase story;
    story.base = "bb01_01_base";
    story.faction = "li_p_grp";
    lore.storyBases.push_back(story);
    CHECK_EQ(header(&lore), std::string("Owner unknown."));
}

TEST(nameless_what_they_ask_for_is_said_all_the_same)
{
    Player player = Now("log-last.fl");
    player.pilot.standing["li_p_grp"] = 0.25;
    Window window(ui::DrawTradeRoutes, 800.0f, 600.0f);
    window.frame.index = &Blank();
    window.frame.pilot = &player.pilot;
    fl::MarketGood line;
    line.good = Gold();
    line.minRep = 0.4;
    CHECK_EQ(ui::RefusalText(window.frame, Beta(), line), std::string("Needs standing 0.40 with an unknown faction; yours is 0.25."));
}

// That somebody scans is never left out for want of a name.
TEST(nameless_who_scans_is_said_on_items_and_trade_routes)
{
    Player player = Now("log-last.fl");
    player.pilot.money = 100000.0;
    static fl::Index index;
    index = Blank();
    const auto items = [&] {
        Window window(ui::DrawItems, 1000.0f, 700.0f);
        window.frame.index = &index;
        window.frame.pilot = &player.pilot;
        window.Draw();
        window.frame.shared->showGood = Gold();
        window.Draw();
        return Said("ui: item 'Gold' scans: ");
    };
    CHECK_EQ(items(), std::string("Contraband to the Alpha Navy and an unknown faction. Robbers want it for themselves: an unknown faction and Anglers."));
    std::vector<fl::Index::Scan>& scans = index.goodScans[static_cast<size_t>(Gold())];
    scans.erase(scans.begin());  // not the Navy
    CHECK_EQ(items(), std::string("Contraband to an unknown faction. Robbers want it for themselves: an unknown faction and Anglers."));
    index = Blank();

    // The Bandits patrol everywhere here, so that they are met on every route.
    static fl::PatrolMap patrols;
    fl::LoadPatrols(Blank(), &patrols);
    for (fl::SystemPatrols& system : patrols.systems)
        for (fl::PatrolStretch& stretch : system.stretches)
            if (std::none_of(stretch.flownBy.begin(), stretch.flownBy.end(), [](const fl::PatrolStretch::Share& share) { return share.faction == kBandits; })) {
                stretch.flownBy.push_back({kBandits, 0.5});
                std::sort(stretch.flownBy.begin(), stretch.flownBy.end(), [](const auto& a, const auto& b) { return a.faction < b.faction; });
            }
    for (const fl::Faction& faction : index.factions.factions)
        player.pilot.standing[fl::ToLower(faction.nickname)] = 0.1;  // or no base trades with the pilot
    const auto routes = [&] {
        Window window(ui::DrawTradeRoutes, 1000.0f, 600.0f);
        window.frame.index = &index;
        window.frame.pilot = &player.pilot;
        window.frame.patrols = &patrols;
        window.Draw();
        for (int row = 1; row <= 4; ++row)
            window.Click("ui: route row " + std::to_string(row));
        return AllSaid("ui: route says: ");
    };
    std::string said = routes();
    std::printf("%s", said.c_str());
    CHECK(Has(said, "Contraband: an unknown faction and Alpha Navy scan for it in Alpha.") && Has(said, "Robbers want it for themselves: an unknown faction"));
    CHECK_EQ(Gap(said), std::string());
    // Robbers who are friends: the names stand in the middle of the sentence there.
    player.pilot.standing["fc_b_grp"] = 0.9;
    said = routes();
    std::printf("%s", said.c_str());
    CHECK(Has(said, "Scanned for by an unknown faction"));
    CHECK_EQ(Gap(said), std::string());
}

TEST(nameless_who_watches_a_run_is_said_on_black_market)
{
    Player player = Now("log-last.fl");
    player.pilot.standing["li_p_grp"] = -0.7;
    static fl::PatrolMap patrols;
    fl::LoadPatrols(Blank(), &patrols);
    const sm::Asker asker = sm::MakeAsker(Blank(), &patrols, &player.known, &player.pilot);
    const sm::Offers offers = sm::FindOffers(asker);
    CHECK_EQ(All(sm::WhoLooks(Blank(), offers.goods.at(0))), std::string("Scanned for by an unknown faction and Alpha Navy. | Robbers want it for themselves: an unknown faction and Anglers."));
    fl::RunOffer run;
    CHECK(sm::FindRun(asker, Gold(), Mini().universe.FindBase("Aa01_01_Base"), Beta(), &run));
    const std::string words = All(sm::RunWords(asker, run)), leg = All(sm::LegWords(asker, run.run, fl::WayChoice::Shortest, 0));
    std::printf("    %s\n    %s\n", words.c_str(), leg.c_str());
    CHECK(Has(words, "Beta Station turns you away: its owners, an unknown faction, are hostile to you (-0.70)."));
    CHECK(Has(leg, "The Alpha Navy and an unknown faction are hostile and attack "));
    CHECK_EQ(Gap(words + leg), std::string());

    Window window(ui::DrawBlackMarket, 1000.0f, 900.0f);
    window.frame.index = &Blank();
    window.frame.known = window.frame.visited = &player.known;
    window.frame.pilot = &player.pilot;
    window.frame.patrols = &patrols;
    window.Draw();
    CHECK(window.Click("ui: black market: row 'Planet Alpha > Beta Station'"));
    CHECK(window.PointAt("ui: black market: way Shortest"));
    window.Draw(40);
    CHECK(Has(Said("ui: black market: tooltip of way Shortest: "), "An unknown faction in Alpha"));
    CHECK(window.Click("ui: black market: part 'Whom to square'"));
    const std::string square = AllSaid("ui: black market: square says: ");
    std::printf("%s", square.c_str());
    CHECK(Has(square, "An unknown faction: "));
    CHECK_EQ(Gap(square), std::string());
}

// The game's own list leaves out the one faction it has no name for. A row without a name would be of no use to anybody.
TEST(nameless_reputation_has_no_row_for_them)
{
    Player player = Now("log-last.fl");
    for (const fl::Faction& faction : Blank().factions.factions)
        player.pilot.standing[fl::ToLower(faction.nickname)] = -0.1;
    const std::vector<std::string> names = rep::NamesApart(Blank());
    CHECK_EQ(names[kPolice], std::string("an unknown faction"));  // for the sentences about somebody else
    CHECK_EQ(names[kSpace], names[kPolice]);                        // and no "(2)": there is nothing to tell apart
    for (const int picked : {-1, kPolice, kSpace}) {
        std::string rows;
        for (const rep::Row& row : rep::MakeRows(Blank(), names, player.pilot, nullptr, picked, "", rep::SortBy::Name, false))
            rows += row.name + ";";
        CHECK_EQ(rows, std::string("Alpha Navy;Anglers;Drifters;"));
    }
    CHECK(rep::MakeRows(Blank(), names, player.pilot, nullptr, -1, "unknown", rep::SortBy::Name, false).empty());

    fl::Stake stake;
    stake.faction = kPolice;
    stake.goods = {Gold()};
    stake.markets = {Beta()};
    stake.standing = 0.1;
    CHECK_EQ(rep::StakeText(Blank(), names, stake, player.pilot).substr(0, 27), std::string("An unknown faction (0.10): "));

    // Asked for from elsewhere, the page stays with whom it is about.
    Window window(ui::DrawReputation, 1000.0f, 600.0f);
    window.frame.index = &Blank();
    window.frame.pilot = &player.pilot;
    window.Draw();
    window.frame.shared->showFaction = kDrifters;
    window.Draw();
    CHECK(Has(Said("ui: reputation: page: "), "'Drifters'"));
    window.frame.shared->showFaction = kPolice;
    const std::string text = window.Draw();
    CHECK(Has(Said("ui: reputation: page: "), "'Drifters'"));
    CHECK_EQ(window.frame.shared->showFaction, -1);
    CHECK_EQ(Wrong(Flat(text)), std::string());
    CHECK_EQ(Gap(AllSaid("ui: ")), std::string());
}

TEST(nameless_the_map_says_no_owner)
{
    const Player player = Now("four-systems.fl");
    Window window(ui::DrawMap, 1000.0f, 600.0f);
    window.frame.index = &Blank();
    window.frame.known = window.frame.visited = &player.known;
    window.frame.pilot = &player.pilot;
    window.Draw();
    for (const char* const system : {"Alpha", "Beta"}) {
        CHECK(window.PointAt("ui: map: '" + std::string(system) + "'"));
        window.Draw(60);
        const std::string said = Said("ui: map: says of it: ");
        std::printf("    %s\n", said.c_str());
        CHECK(Has(said, system) && !Has(said, "unknown"));
        CHECK_EQ(Gap(said), std::string());
    }
}

TEST(nameless_the_log_says_an_unknown_faction)
{
    const fl::Catalog catalog(Blank());
    const fl::Narrator narrator(catalog);
    fl::Flight flight;
    flight.from = catalog.At(-1, Mini().universe.FindBase("Aa01_01_Base"));
    flight.to = catalog.At(-1, Beta());
    fl::Event standing;
    standing.kind = fl::EventKind::StandingChanged;
    standing.when = fl::When::Overall;
    standing.what = catalog.Faction("li_p_grp");
    standing.before = 0.1;
    standing.after = 0.2;
    fl::Event job;
    job.kind = fl::EventKind::MissionDone;
    job.when = fl::When::Flight;
    job.what = catalog.Faction("fc_b_grp");
    job.count = 1;
    flight.events = {job, standing};
    std::string all;
    for (const fl::Chapter& chapter : narrator.Tell(flight).chapters)
        for (const fl::EventLine& line : chapter.lines) {
            all += fl::TextOf(line) + "\n";
            for (const fl::Words& folded : line.folded)
                all += fl::TextOf(folded) + "\n";
        }
    std::printf("%s", all.c_str());
    CHECK(Has(all, "an unknown faction (0.10 to 0.20)"));
    CHECK(Has(all, "a mission from the job board"));
    CHECK_EQ(Gap(all), std::string());
}

// Every page there is, as it comes up: neither a nickname nor a gap.
TEST(nameless_no_page_shows_a_nickname)
{
    const Player player = Now("four-systems.fl");
    static fl::PatrolMap patrols;
    fl::LoadPatrols(Blank(), &patrols);
    static fl::RepRules rules;
    fl::LoadRepRules(Blank().files.dataDir, Blank().factions, Blank().universe, &rules);
    int texts = 0;
    for (void (*const page)(const ui::Frame&) : {ui::DrawTradeRoutes, ui::DrawStations, ui::DrawItems, ui::DrawMap, ui::DrawReputation, ui::DrawBlackMarket, ui::DrawLog})
        for (int base = 0; base < 4; ++base) {
            Window window(page, 1200.0f, 900.0f);
            window.frame.index = &Blank();
            window.frame.pilot = &player.pilot;
            window.frame.patrols = &patrols;
            window.frame.repRules = &rules;
            window.Draw();
            window.frame.shared->showBase = base;
            window.frame.shared->showFaction = base + 1;
            window.frame.shared->showGood = Gold();
            const std::string text = Flat(window.Draw());
            texts += !text.empty();
            CHECK_EQ(Wrong(text), std::string());
            CHECK_EQ(Gap(AllSaid("ui: ")), std::string());
        }
    CHECK(texts > 20);
}
