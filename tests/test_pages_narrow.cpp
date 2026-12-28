// Black Market and Reputation in a window that has been dragged narrow, down to the least it can be (548 by 300 pixels):
// no name is broken inside a word or cut, and what has no room can be scrolled to. See page_window.h for how a page is
// drawn here. The letters are wider than those in the window, so everything gets narrow sooner than there.
#include "testing.h"

#include <cstdio>
#include <string>
#include <vector>

#include "fixtures/smuggle/install.h"
#include "fldata/reprules.h"
#include "page_window.h"

namespace {

using namespace pages;

const float kWidths[] = {800.0f, 720.0f, 690.0f, 660.0f, 630.0f, 600.0f, 570.0f, 548.0f};

float WidthOf(const ImGuiTable& table, int column) { return table.Columns[column].WorkMaxX - table.Columns[column].WorkMinX; }

}  // namespace

// The three ways of a run. The names of the systems have the column that takes what the others leave.
TEST(page_black_market_the_ways_in_a_narrow_window)
{
    fl::Index index = Mini();
    index.systemNames[static_cast<size_t>(index.universe.FindSystem("Aa01"))] = "New Pennsylvania";
    const Player player = Now("log-last.fl");
    fl::PatrolMap patrols = MiniPatrols();
    for (fl::Passage& passage : In(patrols, "Aa01").byLane)
        passage.hullDamage = 5420.0;
    float usual = 0.0f;
    for (const float width : kWidths) {
        Window window(ui::DrawBlackMarket, width, width < 600.0f ? 300.0f : 600.0f);
        window.frame.index = &index;
        window.frame.known = window.frame.visited = &player.known;
        window.frame.pilot = &player.pilot;
        window.frame.patrols = &patrols;
        window.Draw();
        CHECK(window.Click("ui: black market: row 'Planet Alpha > Beta Station'"));
        window.Draw();
        CHECK(Has(Said("ui: black market: way Shortest: "), "law scans: New Pennsylvania"));
        const ImGuiTable* const ways = TableWith("Scanned in");
        CHECK(ways != nullptr);
        if (ways == nullptr)
            continue;
        const float names = WidthOf(*ways, 4), high = ways->OuterRect.GetHeight(), line = ImGui::GetFontSize();
        std::printf("    %.0f wide: names have %.0f, need %.0f; the table is %.0f high, %.0f of it out of reach; cut: %s\n", width, names, WidestWord("New Pennsylvania"), high, OutOfReach(*ways),
                    Cut("Scanned in").c_str());
        CHECK_EQ(Cut("Scanned in"), std::string());
        CHECK(names >= WidestWord("New Pennsylvania") && names >= WidestWord("Scanned"));
        CHECK_EQ(OutOfReach(*ways), 0.0f);
        if (usual == 0.0f)
            usual = high;
        CHECK(high <= usual + line * 3.5f);  // each row a line higher at the most
        // The line below the table, whole or not there at all; and the button beside it.
        const std::string text = Flat(window.Draw());
        CHECK(Has(text, "Estimates."));
    }
}

// The rows of the list beside it: the names on as many lines as they take, and none of the numbers beyond the edge.
TEST(page_black_market_the_list_in_a_narrow_window)
{
    fl::Index index = Mini();
    index.baseNames[static_cast<size_t>(index.universe.FindBase("Aa01_01_Base"))] = "Battleship Mississippi Shipyards";
    Player player = Now("log-last.fl");
    player.known = KnownFrom(Mini().universe, "two-systems.fl");  // one run to look at
    fl::PatrolMap patrols = MiniPatrols();
    for (fl::PatrolStretch& stretch : In(patrols, "Aa01").stretches)
        stretch.metresPerPatrol /= 20.0;
    for (const float width : kWidths) {
        Window window(ui::DrawBlackMarket, width, 600.0f);
        window.frame.index = &index;
        window.frame.known = window.frame.visited = &player.known;
        window.frame.pilot = &player.pilot;
        window.frame.patrols = &patrols;
        window.Draw();
        CHECK(window.Click("ui: black market: row 'Gold'"));  // the runs are in no other colour than their own then
        window.Draw();
        float x = 0.0f, y = 0.0f;
        CHECK(Window::PlaceOf("ui: black market: row 'Battleship Mississippi Shipyards > Beta Station'", &x, &y));
        const float half = ImGui::GetFontSize() * 3.5f, left = 0.0f, right = x * 2.0f;  // the list begins where the window does
        const int names = CornersOf(tv::style::Text, left, y - half, right, y + half) / 4, level = CornersOf(tv::style::Bad, left, y - half, right, y + half) / 4;
        std::printf("    %.0f wide: the list is about %.0f; %d letters of the names, %d of the level\n", width, right, names, level);
        CHECK_EQ(names, 30 + 1 + 11);  // "Battleship Mississippi Shipyards", ">", "Beta Station"
        CHECK_EQ(level, 14);           // "heavily watched"
    }
}

// The bases outside the law that buy a good: their names and those of their systems.
TEST(page_black_market_the_fences_in_a_narrow_window)
{
    using smuggle_install::Made;
    static fl::PatrolMap map;
    fl::LoadPatrols(Made(), &map);
    fl::Index index = Made();
    index.baseNames[static_cast<size_t>(smuggle_install::Base("Sf01_01_Base"))] = "Battleship Mississippi";
    index.systemNames[static_cast<size_t>(smuggle_install::System("Sf01"))] = "New Pennsylvania";
    fl::Situation pilot;
    pilot.hold = 10;
    pilot.money = 10000.0;
    pilot.rank = 1;
    pilot.closedJumps.assign(Made().universe.jumps.size(), 0);
    pilot.closedBases.assign(Made().universe.bases.size(), 0);
    pilot.standing[Made().factions.factions[static_cast<size_t>(Made().baseOwner[static_cast<size_t>(smuggle_install::Base("Sf01_01_Base"))])].nickname] = -0.8;
    for (const float width : kWidths) {
        Window window(ui::DrawBlackMarket, width, 1400.0f);
        window.frame.index = &index;
        window.frame.patrols = &map;
        window.frame.pilot = &pilot;
        window.Draw();
        CHECK(window.Click("ui: black market: row '" + index.goodNames[static_cast<size_t>(smuggle_install::Good("commodity_spice"))] + "'"));
        window.Draw();
        const ImGuiTable* const fences = TableWith("Pays");
        CHECK(fences != nullptr);
        if (fences == nullptr)
            continue;
        std::printf("    %.0f wide: %.0f for the bases, %.0f for the systems, %.0f out of reach; cut: %s\n", width, WidthOf(*fences, 0), WidthOf(*fences, 1), OutOfReach(*fences), Cut("Pays").c_str());
        CHECK_EQ(Cut("Pays"), std::string());
        CHECK(WidthOf(*fences, 0) >= ImGui::CalcTextSize("Battleship Mississippi").x);
        CHECK_EQ(OutOfReach(*fences), 0.0f);
    }
}

namespace {

// Reputation with a faction whose name has a long word, in a window that is dragged narrower and wider.
struct Regard {
    Regard() : index(Mini()), player(Now("log-last.fl")), window(ui::DrawReputation, 800.0f, 600.0f)
    {
        fl::LoadRepRules(Mini().files.dataDir, Mini().factions, Mini().universe, &rules);
        index.factionNames[static_cast<size_t>(index.factions.Find("li_n_grp"))] = "Golden Chrysanthemums";
        window.frame.index = &index;
        window.frame.known = window.frame.visited = &player.known;
        window.frame.pilot = &player.pilot;
        window.frame.repRules = &rules;
        window.Draw();
    }
    const ImGuiTable* At(float width)
    {
        ImGui::GetIO().DisplaySize.x = width;
        window.frame.tabFrames = 0;
        window.Draw();
        return TableWith("Faction");
    }
    fl::Index index;
    fl::RepRules rules;
    Player player;
    Window window;
};

}  // namespace

// The list of factions: what changed gives way to the names, and then the bars do. Neither what the list is sorted by
// nor the standing itself ever goes.
TEST(page_reputation_the_list_in_a_narrow_window)
{
    Regard up;
    const auto whole = [&up](float width) {
        const ImGuiTable* const list = up.At(width);
        CHECK(list != nullptr);
        if (list == nullptr)
            return std::string("(no list)");
        const bool change = list->Columns[2].IsEnabled;
        const float names = WidthOf(*list, 0);
        std::printf("    %.0f wide: the list is %.0f, names have %.0f of %.0f%s; cut: %s\n", width, list->OuterRect.GetWidth(), names, WidestWord("Golden Chrysanthemums"), change ? "" : ", no 'Change'",
                    Cut("Faction").c_str());
        CHECK(names >= WidestWord("Golden Chrysanthemums"));
        CHECK_EQ(Cut("Faction"), std::string());
        CHECK_EQ(OutOfReach(*list), 0.0f);
        CHECK(list->OuterRect.GetWidth() <= width * 0.7f);  // the page beside it is there as well
        return std::string(change ? "all" : "no change");
    };
    CHECK_EQ(whole(800.0f), std::string("all"));
    CHECK_EQ(whole(548.0f), std::string("no change"));
    for (const float width : kWidths)
        whole(width);
    CHECK_EQ(whole(800.0f), std::string("all"));  // there again

    CHECK(up.window.Click("ui: reputation: column 'Change'"));
    CHECK(Has(Said("ui: reputation: list: "), "sorted by change"));
    for (const float width : kWidths)
        CHECK_EQ(whole(width), std::string("all"));
    CHECK(Has(Said("ui: reputation: list: "), "sorted by change"));
}
