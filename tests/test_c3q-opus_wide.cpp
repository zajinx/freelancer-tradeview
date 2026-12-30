// Trade Routes with the whole game shown, at the sizes people play at: in the game's own letters, with the install's names.
#include "testing.h"

#include <algorithm>
#include <cmath>
#include <cstdio>
#include <filesystem>
#include <string>
#include <vector>

#include "fldata/format.h"
#include "fldata/exposure.h"
#include "fulldata.h"
#include "page_window.h"

namespace tv {
extern ImFont *g_testHeadingFont, *g_testFigureFont;  // test_pages.cpp
}

namespace {

using namespace pages;

// The letters and distances of render/style.cpp, for this window. They are put back with it.
class GameLook {
public:
    GameLook(Window* window, float scale)
    {
        ImGuiStyle& style = ImGui::GetStyle();
        style.WindowPadding = ImVec2(8.0f, 8.0f);
        style.FramePadding = ImVec2(6.0f, 2.0f);
        style.ItemSpacing = ImVec2(8.0f, 5.0f);
        style.ItemInnerSpacing = ImVec2(6.0f, 4.0f);
        style.CellPadding = ImVec2(4.0f, 2.0f);
        style.ScrollbarSize = 12.0f;
        style.ScaleAllSizes(scale);
        const std::filesystem::path fonts = std::filesystem::path(fulldata::Variable("FLHDE_DIR")) / "DATA" / "FONTS";
        const std::string regular = (fonts / "AGENCYR.TTF").u8string(), bold = (fonts / "AGENCYB.TTF").u8string();
        const float pixels = std::floor(19.2f * scale + 0.5f);
        static const ImWchar digits[] = {'0', '9', 0}, figures[] = {' ', '9', 0};
        ImFontAtlas& atlas = *ImGui::GetIO().Fonts;
        atlas.Clear();
        atlas.AddFontFromFileTTF(regular.c_str(), pixels, nullptr, fl::kTextRanges);
        tv::g_testHeadingFont = atlas.AddFontFromFileTTF(bold.c_str(), pixels, nullptr, fl::kTextRanges);
        ImFontConfig wide;
        wide.GlyphMinAdvanceX = pixels * 0.3666f;
        tv::g_testFigureFont = atlas.AddFontFromFileTTF(regular.c_str(), pixels, &wide, digits);
        ImFontConfig more;
        more.MergeMode = true;
        atlas.AddFontFromFileTTF(regular.c_str(), pixels, &more, figures);
        unsigned char* texture = nullptr;
        int width = 0, height = 0;
        atlas.GetTexDataAsAlpha8(&texture, &width, &height);
        atlas.SetTexID(1);
        window->frame.scale = scale;
        window->frame.iconSize = std::floor(std::floor(16.0f * scale + 0.5f) * 1.75f + 0.5f);
    }
    ~GameLook() { tv::g_testHeadingFont = tv::g_testFigureFont = nullptr; }
};

// The window opens wide enough for every column at every size of screen from Full HD up, with the names of all the game's
// bases and goods in the table. Round trips have a column more, and the longest text in it: there the bases stand without their
// systems, which the pointer has.
TEST(c3q_opus_wide_trade_routes_with_everything_shown)
{
    const fl::Index* const index = fulldata::Install();
    if (index == nullptr)
        return;
    int version = 91000;
    for (const ImVec2 screen : {ImVec2(1920.0f, 1080.0f), ImVec2(1920.0f, 1200.0f), ImVec2(2560.0f, 1080.0f), ImVec2(2560.0f, 1440.0f), ImVec2(2560.0f, 1600.0f), ImVec2(3440.0f, 1440.0f), ImVec2(3840.0f, 2160.0f)}) {
        const float scale = std::min(3.0f, std::max(1.0f, screen.y / 1080.0f));  // as render/overlay.cpp
        const float width = std::floor(std::min(ui::kWindowWidth * scale, screen.x - 80.0f));
        Window window(ui::DrawTradeRoutes, width, std::floor(540.0f * scale));
        const GameLook look(&window, scale);
        window.frame.index = index;
        window.frame.knownVersion = ++version;
        for (const bool both : {false, true}) {
            window.frame.tabFrames = 0;
            window.Draw();
            if (Has(Said("ui: trade routes: "), " round trips ") != both)
                CHECK(window.Click("ui: 'Round trip' box"));
            window.frame.tabFrames = 0;
            stand_ins::Logged().clear();
            window.Draw();
            std::string line;
            for (const std::string& one : stand_ins::Logged())
                if (one.find(" columns in ") != std::string::npos)
                    line = one;
            std::printf("    %.0f x %.0f, window %.0f, %s: %s\n", screen.x, screen.y, width, both ? "round trips" : "routes", line.c_str());
            CHECK(Has(line, ", 0 of them cut; "));
            CHECK(Has(line, both ? "bases without their systems: 11 of 11 columns " : "ui: routes: 10 of 10 columns "));
        }
        CHECK(window.Click("ui: 'Round trip' box"));  // the page keeps the tick
        const fl::Known nothing{};
        window.frame.known = window.frame.visited = &nothing;
        window.frame.index = &Mini();  // and what it has worked out from the install
        window.frame.knownVersion = ++version;
        window.Draw();
    }
}

// A row at the bottom of a long list is where the strip opens. The list moves up for it, and the log then tells where the row and
// the strip's buttons are: the row above the strip, and a press there is a press on that row.
TEST(page_wide_the_row_picked_at_the_bottom_is_told_of)
{
    const fl::Index* const index = fulldata::Install();
    if (index == nullptr)
        return;
    int version = 98000;
    for (const float scale : {1.0f, 1600.0f / 1080.0f}) {
        const float height = std::floor(600.0f * scale);
        Window window(ui::DrawTradeRoutes, std::floor(ui::kWindowWidth * scale), height);
        const GameLook look(&window, scale);
        window.frame.index = index;
        window.frame.knownVersion = ++version;
        window.Draw();
        ui::ClearTheMap(window.frame);
        window.Draw();
        float x = 0.0f, y = 0.0f, rowX = 0.0f, rowY = 0.0f, buttonX = 0.0f, buttonY = 0.0f;
        CHECK(Window::PlaceOf("ui: route row 1", &x, &y));
        stand_ins::Logged().clear();
        window.ClickAt(x, height - 24.0f * scale);
        CHECK(window.frame.shared->routeGood >= 0);
        const bool told = Window::PlaceOf("ui: picked row", &rowX, &rowY) && Window::PlaceOf("ui: route button 'map'", &buttonX, &buttonY);
        CHECK(told && rowY < buttonY - 20.0f * scale);
        if (told) {
            const ui::Shared before = *window.frame.shared;
            window.ClickAt(rowX, rowY);
            CHECK(window.frame.shared->routeGood == before.routeGood && window.frame.shared->routeFrom == before.routeFrom && window.frame.shared->routeTo == before.routeTo);
        }
        ui::ClearTheMap(window.frame);
        window.frame.index = &Mini();
        window.frame.knownVersion = ++version;
        window.Draw();
    }
}

// The buttons of a picked route with the longest names the game has, and the Map's own, at those sizes: all in sight.
TEST(page_wide_the_buttons_that_clear_the_map_are_in_sight)
{
    const fl::Index* const install = fulldata::Install();
    if (install == nullptr)
        return;
    const auto longest = [](const std::vector<std::string>& names) {
        return *std::max_element(names.begin(), names.end(), [](const std::string& a, const std::string& b) { return a.size() < b.size(); });
    };
    static fl::Index index;  // the pages keep hold of it
    index = Mini();
    for (std::string& name : index.baseNames)
        name = longest(install->baseNames);
    for (std::string& name : index.goodNames)
        name = longest(install->goodNames);
    Player player = Now("log-last.fl");
    for (const fl::Faction& faction : Mini().factions.factions)
        player.pilot.standing[faction.nickname] = 0.1;
    player.pilot.money = 100000.0;
    int version = 97000;
    for (const float scale : {1.0f, 1440.0f / 1080.0f, 1600.0f / 1080.0f, 2.0f}) {
        const float width = std::floor(ui::kWindowWidth * scale), height = std::floor(600.0f * scale);
        ui::Shared drawn;
        {
            Window window(ui::DrawTradeRoutes, width, height);
            const GameLook look(&window, scale);
            window.frame.index = &index;
            window.frame.pilot = &player.pilot;
            window.frame.knownVersion = ++version;
            window.Draw();
            ui::ClearTheMap(window.frame);
            CHECK(window.Click("ui: route row 1"));
            drawn = *window.frame.shared;
            float x = 0.0f, y = 0.0f, mapX = 0.0f, mapY = 0.0f;
            CHECK(Window::PlaceOf("ui: route button 'clear'", &x, &y) && Window::PlaceOf("ui: route button 'map'", &mapX, &mapY));
            const float half = ImGui::CalcTextSize("Clear").x * 0.5f + ImGui::GetStyle().FramePadding.x;
            std::printf("    scale %.2f: the strip's buttons from %.0f to %.0f of %.0f, %s\n", scale, mapX, x + half, width, y == mapY ? "in one line" : "in two lines");
            CHECK(x + half < width - ImGui::GetStyle().WindowPadding.x * 2.0f && y > 0.0f && y < height && y == mapY);
            ui::ClearTheMap(window.frame);
            window.frame.index = &Mini();
            window.frame.knownVersion = ++version;
            window.Draw();
        }
        // The Map, with everything shown on the install: at whatever system the pointer is, the button stays there.
        Window window(ui::DrawMap, width, height);
        const GameLook look(&window, scale);
        window.frame.index = install;
        window.frame.mapPicture = 1;
        window.frame.knownVersion = ++version;
        const auto route = [&](const char* from, const char* to) {
            window.frame.shared->routeFrom = install->universe.FindBase(from);
            window.frame.shared->routeTo = install->universe.FindBase(to);
        };
        route("Li01_01_Base", "Rh01_01_Base");
        window.frame.shared->routeGood = install->goods.FindGood("commodity_gold");
        window.Draw();
        int systems = 0, without = 0;
        const std::vector<std::string> logged = stand_ins::Logged();
        float x = 0.0f, y = 0.0f;
        CHECK(Window::PlaceOf("ui: map: button 'Clear'", &x, &y) && x < width && y < height);
        for (const std::string& line : logged) {
            const size_t at = line.find("' centre at ");
            if (line.find("ui: map: '") != 0 || at == std::string::npos || std::sscanf(line.c_str() + at, "' centre at %f, %f", &x, &y) != 2)
                continue;
            ++systems;
            ImGui::GetIO().AddMousePosEvent(x, y);
            if (!Has(window.Draw(3), "Clear")) {
                ++without;
                std::printf("    scale %.2f: no button while the pointer is on %s\n", scale, line.substr(10, at - 10).c_str());
            }
        }
        std::printf("    scale %.2f: %d systems pointed at, the button gone at %d\n", scale, systems, without);
        CHECK(systems > 30);
        CHECK_EQ(without, 0);
        window.frame.index = &Mini();
        *window.frame.shared = ui::Shared();
        window.frame.knownVersion = ++version;
        window.Draw();
    }
    index = Mini();
}

// Pilots of every kind, with every base of the game in their lists: next to no money or more than anybody has, a hold that is the
// smallest, the largest that is sold (275) or far larger, full or empty, docked at the base with the longest name; and one who has
// been nowhere. In the window as it opens on a screen of Full HD and on one of 2560 by 1600 no column goes or is cut for any of them.
TEST(page_wide_no_pilot_loses_a_column)
{
    const fl::Index* const index = fulldata::Install();
    if (index == nullptr)
        return;
    static fl::PatrolMap patrols;
    fl::LoadPatrols(*index, &patrols);
    fl::Known nothing;
    nothing.systems.assign(index->universe.systems.size(), 0);
    nothing.bases.assign(index->universe.bases.size(), 0);
    nothing.jumps.assign(index->universe.jumps.size(), 0);
    const int far = static_cast<int>(std::max_element(index->baseNames.begin(), index->baseNames.end(), [](const std::string& a, const std::string& b) { return a.size() < b.size(); }) - index->baseNames.begin());
    const struct {
        const char* who;
        int hold;
        double money;
        bool full, docked, beenAnywhere;
    } pilots[] = {{"no money to speak of, the smallest hold", 20, 70.0, false, true, true},
                  {"the largest hold, full", 275, 5000.0, true, true, true},
                  {"the largest hold and all the money", 275, 999999999.0, false, false, true},
                  {"a hold nobody has", 5000, 999999999.0, false, true, true},
                  {"been nowhere", 20, 2000.0, false, false, false}};
    int version = 95000;
    for (const float scale : {1.0f, 1600.0f / 1080.0f})
        for (const auto& one : pilots) {
            fl::Situation pilot = fl::MakeSituation(*index, fl::Pilot());
            pilot.name = "Somebody";
            pilot.rank = 90;
            pilot.hold = one.hold;
            pilot.money = one.money;
            pilot.system = index->universe.bases[static_cast<size_t>(far)].system;
            pilot.base = one.docked ? far : -1;
            if (one.full) {
                pilot.cargo.push_back({index->goods.FindGood("commodity_gold"), one.hold});
                pilot.cargoUnits = one.hold;
            }
            const float width = std::floor(ui::kWindowWidth * scale), height = std::floor(ui::kWindowHeight * scale);
            const auto show = [&](Window& window) {
                window.frame.index = index;
                window.frame.pilot = &pilot;
                window.frame.patrols = &patrols;
                window.frame.known = one.beenAnywhere ? nullptr : &nothing;
                window.frame.visited = window.frame.known;
                window.frame.knownVersion = ++version;
                window.Draw(4);
            };
            // The pages keep what they have worked out, and "Start in" its system by number: whoever comes next in the small index
            // must not be asked for one of the game's. (The plugin has one index for as long as it runs.)
            static fl::Situation nobody = fl::MakeSituation(Mini(), fl::Pilot());
            nobody.hold = 100;
            const auto leave = [&](Window& window) {
                window.frame.index = &Mini();
                window.frame.pilot = &nobody;
                window.frame.known = window.frame.visited = nullptr;
                window.frame.patrols = nullptr;
                window.frame.knownVersion = ++version;
                window.frame.tabFrames = 0;
                window.Click("ui: 'My ship' button");
                window.Draw(4);
            };
            std::string told;
            {
                Window window(ui::DrawTradeRoutes, width, height);
                const GameLook look(&window, scale);
                show(window);
                window.Click("ui: 'Look anywhere' button");  // where nothing starts in the pilot's own system
                for (const bool both : {false, true}) {
                    window.frame.tabFrames = 0;
                    stand_ins::Logged().clear();
                    const std::string text = Flat(window.Draw(4));
                    std::string columns;
                    for (const std::string& line : stand_ins::Logged())
                        if (line.find(" columns in ") != std::string::npos)
                            columns = line;
                    if (one.beenAnywhere)
                        CHECK(Has(columns, both ? ": 11 of 11 columns in " : ": 10 of 10 columns in ") && Has(columns, ", 0 of them cut; left out: none"));
                    else
                        CHECK(Has(text, "You have not"));
                    told += (told.empty() ? "" : "; ") + (columns.empty() ? "no table" : columns.substr(4, columns.find(" columns") - 4));
                    CHECK(window.Click("ui: 'Round trip' box"));
                }
                leave(window);
            }
            // Black Market: the runs in sight, one after another, each with its table of ways.
            Window window(ui::DrawBlackMarket, width, height);
            const GameLook look(&window, scale);
            show(window);
            std::vector<std::string> rows;
            for (const std::string& line : stand_ins::Logged())
                if (line.find("ui: black market: row '") == 0 && line.find(" > ") != std::string::npos)
                    rows.push_back(line.substr(0, line.find(" centre at ")));
            int tables = 0;
            for (const std::string& row : rows) {
                CHECK(window.Click(row));
                const ImGuiTable* const ways = TableWith("Scanned in");
                if (ways == nullptr)
                    continue;
                ++tables;
                CHECK_EQ(Cut("Scanned in"), std::string());
                CHECK_EQ(OutOfReach(*ways), 0.0f);
                float x = 0.0f, y = 0.0f;
                CHECK(Window::PlaceOf("ui: black market: button 'Show on map'", &x, &y) && x < width && y < height);
            }
            CHECK_EQ(tables, static_cast<int>(rows.size()));
            std::printf("    %.2f, %s: %s; %d runs of Black Market\n", scale, one.who, told.c_str(), tables);
            const std::string says = Said("ui: black market: list says: ");
            if (rows.empty())
                std::printf("        its list says: %s\n", says.c_str());
            CHECK(!rows.empty() || says != "(no such line)");
            leave(window);
        }
}

}  // namespace
