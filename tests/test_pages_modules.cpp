// Pages that are switched off because they need a higher level of the ship's computer than is aboard (src/plugin/ui/tabs.h):
// the table of the tabs, the page that says what is missing and where it is sold, and what becomes of whatever leads to such a
// page from another one. The install is the mini install with the six levels added (modules_install.h). See page_window.h for how a page is drawn here.
#include "testing.h"

#include <string>
#include <vector>

#include "fldata/landing.h"
#include "fldata/modules.h"
#include "modules_install.h"
#include "page_window.h"
#include "plugin/ui/tabs.h"
#include "plugin/ui/ui_common.h"

namespace {

using namespace pages;
using fl::Module;

// Both have Mk1 aboard.
const char kDocked[] = "modules/3-nav-sold-again.fl";   // docked at Planet Alpha; has been to all four bases
const char kAtBeta[] = "modules/1-recorder-fitted.fl";  // docked at Beta Station; has been there and to Planet Alpha

struct Flying {
    fl::Situation pilot;
    fl::Known known;
    fl::Modules modules;
};
Flying As(const fl::Index& index, const char* save, bool all = false)
{
    Flying now;
    fl::Pilot raw;
    std::string error, text;
    CHECK(fl::LoadPilot(FixtureSaves() / save, &raw, &error, &text));
    now.pilot = fl::MakeSituation(index, raw);
    now.known = KnownFrom(index.universe, save);
    const std::vector<uint32_t> aboard = fl::ItemsAboard(text);
    now.modules = fl::FindModules(index, &aboard, all);
    return now;
}

void Give(Window* window, const fl::Index& index, const Flying& now)
{
    window->frame.index = &index;
    window->frame.known = window->frame.visited = &now.known;
    window->frame.pilot = &now.pilot;
    window->frame.modules = &now.modules;
}

// One page more, or one less: also what no single computer does, as where the install has only some of the levels.
fl::Modules With(fl::Modules modules, Module module, bool aboard)
{
    fl::Modules::One& one = modules.of[static_cast<int>(module)];
    one.aboard = aboard;
    one.locked = one.known && !aboard;
    modules.level = 0;
    for (const fl::ModuleInfo& info : fl::kModules)
        if (modules.of[static_cast<int>(info.module)].aboard)
            modules.level = fl::LevelOf(info.module);
    return modules;
}
fl::Modules AllAboard()
{
    fl::Modules modules = fl::FindModules(modules_install::All(), nullptr, false);
    for (const fl::ModuleInfo& info : fl::kModules)
        modules = With(modules, info.module, true);
    modules.saveRead = true;
    return modules;
}

int g_tab = ui::kTabMap;
void ATabUnderThePointer(const ui::Frame& frame)  // as overlay.cpp draws one: in the faint colour, and then what it needs
{
    ImGui::PushStyleColor(ImGuiCol_Text, tv::style::Off);
    ui::NeedsTooltip(frame, g_tab);
    ImGui::PopStyleColor();
}
void TheLockedPage(const ui::Frame& frame) { ui::DrawLockedPage(frame, g_tab); }

const struct { float width, height; } kSizes[] = {{800.0f, 600.0f}, {1000.0f, 900.0f}, {548.0f, 300.0f}, {1140.0f, 660.0f}, {1920.0f, 1080.0f}};

}  // namespace

// The bar's table: every Tab value once and in its order, every level on one page, and the Market among them.
TEST(tabs_the_table_has_every_page_and_every_module_once)
{
    int next = 0, modules[fl::kModuleCount] = {};
    for (const ui::TabEntry& entry : ui::kTabs) {
        CHECK_EQ(entry.tab, next);
        ++next;
        CHECK(ui::EntryOf(entry.tab) == &entry);
        CHECK((entry.draw != nullptr) == (entry.tab != ui::kTabDiagnostics));
        if (entry.module != Module::None)
            ++modules[static_cast<int>(entry.module)];
    }
    CHECK_EQ(next, static_cast<int>(ui::kTabDiagnostics) + 1);
    for (const int pages : modules)
        CHECK_EQ(pages, 1);
    CHECK(ui::EntryOf(-1) == nullptr);
    CHECK(ui::EntryOf(1000) == nullptr);
    CHECK(ui::EntryOf(ui::kTabStations)->module == Module::None && ui::EntryOf(ui::kTabItems)->module == Module::None);
    CHECK(ui::EntryOf(ui::kTabMap)->module == Module::Nav && ui::EntryOf(ui::kTabRoutes)->module == Module::Trade);
    CHECK(ui::EntryOf(ui::kTabReputation)->module == Module::Rep && ui::EntryOf(ui::kTabBlackMarket)->module == Module::Smuggle && ui::EntryOf(ui::kTabLog)->module == Module::Log);
    CHECK(ui::EntryOf(ui::kTabMarket)->module == Module::Market);
}

// What a faint tab says at the pointer is not faint itself.
TEST(tabs_a_locked_one_says_what_it_needs_in_the_colour_of_text)
{
    const Flying now = As(modules_install::All(), kDocked);
    g_tab = ui::kTabMap;
    Window window(ATabUnderThePointer, 1140.0f, 660.0f);
    Give(&window, modules_install::All(), now);
    ImGui::GetIO().AddMousePosEvent(100.0f, 100.0f);
    CHECK_EQ(Flat(window.Draw()), std::string("The Map page needs the Alpha Computer Mk3 or higher aboard."));
    CHECK(CornersOf(tv::style::Text, 0.0f, 0.0f, 1140.0f, 660.0f) > 100);
    CHECK_EQ(CornersOf(tv::style::Off, 0.0f, 0.0f, 1140.0f, 660.0f), 0);
}

// Where the pilot can buy it, nearest first, though it is dearest there; and it is all in sight at every size.
TEST(locked_page_says_what_is_missing_and_where_it_is_sold)
{
    const Flying now = As(modules_install::All(), kDocked);
    g_tab = ui::kTabMap;
    for (const auto& size : kSizes) {
        Window window(TheLockedPage, size.width, size.height);
        Give(&window, modules_install::All(), now);
        const std::string text = Flat(window.Draw());
        CHECK(Has(text, "Alpha Computer Mk3 You have Mk1; the Map page needs Mk3 or higher, fitted or in the hold. List price 6,000 Charts for every ship. It shows where the lanes go."));
        CHECK(Has(text, "Where to buy it"));
        CHECK(Has(text, "Planet Alpha | Alpha | 0 | 9,000"));
        CHECK(Has(text, "Beta Station | Beta | 1 | 6,000"));
        CHECK(Has(text, "Delta Base | Delta | 3 | 3,000"));
        CHECK(text.find("Planet Alpha |") < text.find("Beta Station |") && text.find("Beta Station |") < text.find("Delta Base |"));
        CHECK(Has(text, "The game makes one as you leave a base."));
        CHECK(!Has(text, "No save game") && !Has(text, "tv_computer"));
        CHECK_EQ(Cut("Jumps"), std::string());
        CHECK_EQ(OutOfReach(*TableWith("Jumps")), 0.0f);
        CHECK(TableWith("Level") == nullptr && TableWith("Standing") == nullptr);  // nobody asks for either
    }
}

// A press on a row opens that base's page, which needs no module. The pointer has the way there, as there may be no map.
TEST(locked_page_a_base_leads_to_its_page)
{
    const Flying now = As(modules_install::All(), kDocked);
    g_tab = ui::kTabMap;
    Window window(TheLockedPage, 1140.0f, 660.0f);
    Give(&window, modules_install::All(), now);
    window.Draw();
    CHECK(window.PointAt("ui: locked: seller 'Delta Base'"));
    CHECK(Has(Flat(window.Draw(40)), "Delta Base (Delta) The way: Alpha > Beta > Gamma > Delta."));
    CHECK(window.PointAt("ui: locked: seller 'Planet Alpha'"));
    CHECK(Has(Flat(window.Draw(40)), "Planet Alpha (Alpha) You are docked here."));
    CHECK(window.Click("ui: locked: seller 'Delta Base'"));
    CHECK_EQ(window.frame.shared->showTab, static_cast<int>(ui::kTabStations));
    CHECK_EQ(window.frame.shared->showBase, modules_install::All().universe.FindBase("Dd01_01_Base"));
}

// show = visited holds here too: a base the pilot has not been to is not named. With show = all it is.
TEST(locked_page_names_no_base_the_pilot_has_not_found)
{
    const fl::Index& index = modules_install::All();
    const Flying now = As(index, kAtBeta);
    g_tab = ui::kTabReputation;
    Window window(TheLockedPage, 800.0f, 600.0f);
    Give(&window, index, now);
    std::string text = Flat(window.Draw());
    CHECK(Has(text, "Alpha Computer Mk4 You have Mk1; the Reputation page needs Mk4 or higher, fitted or in the hold. List price 5,000"));
    CHECK(Has(text, "Where to buy it"));
    // The pilot may have landed at a base that sells it since that save, and even have bought it: nothing here may say otherwise, and
    // it has to say when the page will know.
    CHECK(Has(text, "None of the bases the computer knows of sells it. Another base does: one you have not found yet, or one you have landed at since the save game it goes by. "
                    "The computer finds out what is aboard from the newest save game. The game makes one as you leave a base."));
    CHECK(!Has(text, "Delta") && TableWith("Jumps") == nullptr);

    g_tab = ui::kTabMap;
    text = Flat(window.Draw());
    CHECK(Has(text, "Beta Station | Beta | 0 | 6,000") && Has(text, "Planet Alpha | Alpha | 1 | 9,000") && !Has(text, "Delta"));

    g_tab = ui::kTabReputation;
    window.frame.known = nullptr;  // show = all
    text = Flat(window.Draw());
    CHECK(Has(text, "Delta Base | Delta | 2 | 5,000"));
}

// A seller the pilot's ship cannot land at (fldata/landing.h) is nowhere to go to, so it is not in the list, unless they are docked in it.
// If there is no other, the page says so, and not that nobody sells it. The hauler here can land at Planet Alpha alone.
TEST(locked_page_sends_nobody_where_they_cannot_land)
{
    fl::Index index = modules_install::All();
    Flying now = As(index, kDocked);
    now.pilot.ship = index.goods.FindShip("test_fighter");
    CHECK(now.pilot.ship >= 0);
    const auto at = [&](const char* base) { return static_cast<size_t>(index.universe.FindBase(base)); };
    index.goods.ships[static_cast<size_t>(now.pilot.ship)].docks = fl::Dock::MoorMedium;
    for (const char* const base : {"Aa01_01_Base", "Bb01_01_Base", "Dd01_01_Base"})
        index.universe.bases[at(base)].docks = fl::Dock::Berth;
    index.universe.bases[at("Aa01_01_Base")].docks |= fl::Dock::MoorMedium;
    now.pilot.base = -1;  // in space
    const auto page = [&](int tab) {
        g_tab = tab;
        Window window(TheLockedPage, 1140.0f, 660.0f);
        Give(&window, index, now);
        const std::string drawn = Flat(window.Draw());
        return drawn + (TableWith("Jumps") != nullptr ? " [a list]" : " [no list]");
    };
    std::string text = page(ui::kTabMap);
    CHECK(Has(text, "Planet Alpha | Alpha | 0 | 9,000") && Has(text, "[a list]"));
    CHECK(!Has(text, "Beta Station") && !Has(text, "Delta Base") && !Has(text, "cannot land"));
    CHECK(Has(Said("ui: locked: Map: "), "sold at 1 bases that are known, and at 2 where the pilot cannot land"));

    text = page(ui::kTabReputation);  // Delta Base alone has it
    CHECK(Has(text, "The computer knows of a base that sells it, but your ship cannot land there. There may be another that you have not found yet."));
    CHECK(!Has(text, "None of the bases") && !Has(text, "Delta") && Has(text, "[no list]"));

    index.universe.bases[at("Aa01_01_Base")].docks = fl::Dock::Berth;
    text = page(ui::kTabMap);
    CHECK(Has(text, "The computer knows of bases that sell it, but your ship cannot land at any of them. There may be another"));

    // Docked in one of them, it can be bought there.
    now.pilot.base = static_cast<int>(at("Dd01_01_Base"));
    now.pilot.system = index.universe.bases[at("Dd01_01_Base")].system;
    text = page(ui::kTabReputation);
    CHECK(Has(text, "Delta Base | Delta | 0 | 5,000") && !Has(text, "cannot land"));
    now.pilot.base = -1;

    // show = all: there is no base it does not know, but there is a way without the module.
    g_tab = ui::kTabReputation;
    Window everything(TheLockedPage, 1140.0f, 660.0f);
    Give(&everything, index, now);
    everything.frame.known = nullptr;
    text = Flat(everything.Draw());
    CHECK(Has(text, "but your ship cannot land there. With modules = all in TradeView.ini the page opens without it."));
    CHECK(!Has(text, "not found yet"));
}

// None aboard: nothing is said of what the pilot has. Neither a name nor a description in the game's data: ours. One that asks for a
// level of the pilot and a standing says so. And there is none higher than the highest.
TEST(locked_page_of_the_other_levels)
{
    const fl::Index& index = modules_install::All();
    Flying now = As(index, kDocked);
    now.modules = With(now.modules, Module::Log, false);
    Window window(TheLockedPage, 1140.0f, 660.0f);
    Give(&window, index, now);
    g_tab = ui::kTabLog;
    std::string text = Flat(window.Draw());
    CHECK(Has(text, "Ship's Computer Mk1 The Log page needs Mk1 or higher aboard, fitted or in the hold. List price 3,000 " + std::string(fl::kModules[static_cast<int>(Module::Log)].does)));
    CHECK(Has(text, "Planet Alpha | Alpha | 0 | 3,000"));

    g_tab = ui::kTabBlackMarket;
    text = Flat(window.Draw());
    CHECK(Has(text, "Beta Station | Beta | 1 | 9,000 | 9 | 0.40"));
    CHECK(TableWith("Level") != nullptr && TableWith("Standing") != nullptr);
    CHECK(window.PointAt("ui: locked: seller 'Beta Station'"));
    CHECK(Has(Flat(window.Draw(40)), "Needs level 9; you are level 5."));

    g_tab = ui::kTabRoutes;
    text = Flat(window.Draw());
    CHECK(Has(text, "Alpha Computer Mk2 The Trade Routes page needs Mk2 or higher aboard, fitted or in the hold."));
    CHECK(!Has(text, "You have"));

    g_tab = ui::kTabMarket;
    text = Flat(window.Draw());
    CHECK(Has(text, "Alpha Computer Mk6 The Market page needs Mk6 aboard, fitted or in the hold."));
    CHECK_EQ(ui::NeedsLine(window.frame, ui::kTabMarket), std::string("The Market page needs the Alpha Computer Mk6 aboard."));
}

// Sold nowhere at all: there is no such page. That level is not asked for.
TEST(locked_page_never_where_nobody_sells_it)
{
    fl::Index index = modules_install::Some();
    for (fl::BaseMarket& market : index.markets.bases)
        market.goods.clear();
    const Flying now = As(index, kDocked);
    g_tab = ui::kTabMap;
    Window window(TheLockedPage, 800.0f, 600.0f);
    Give(&window, index, now);
    CHECK_EQ(Flat(window.Draw()), std::string());
    CHECK(!ui::Locked(window.frame, ui::kTabMap));
    CHECK_EQ(ui::NeedsLine(window.frame, ui::kTabMap), std::string());
}

// The pack is there and no save says what is aboard: likewise, for every page.
TEST(locked_page_never_without_a_save)
{
    const fl::Index& index = modules_install::All();
    fl::Known nowhere;
    nowhere.systems.assign(index.universe.systems.size(), 0);
    nowhere.bases.assign(index.universe.bases.size(), 0);
    nowhere.jumps.assign(index.universe.jumps.size(), 0);
    const fl::Modules modules = fl::FindModules(index, nullptr, false);
    g_tab = ui::kTabMap;
    Window window(TheLockedPage, 800.0f, 600.0f);
    window.frame.index = &index;
    window.frame.known = &nowhere;
    window.frame.modules = &modules;
    CHECK_EQ(Flat(window.Draw()), std::string());
    for (const ui::TabEntry& entry : ui::kTabs)
        CHECK(!ui::Locked(window.frame, entry.tab));
}

// The newest save could not be read and an older one speaks: the page says so, and that is all it says of it. If the places the
// pilot has been to are not known either, it says that, and not that nobody sells the computer.
TEST(locked_page_says_that_an_older_save_speaks)
{
    const fl::Index& index = modules_install::All();
    Flying now = As(index, kDocked);
    const std::string older = "List price 6,000 The newest save game could not be read, so this is as of an older one. Charts for every ship.";
    g_tab = ui::kTabMap;
    for (const auto& size : kSizes) {
        Window window(TheLockedPage, size.width, size.height);
        Give(&window, index, now);
        CHECK(!Has(Flat(window.Draw()), "older"));
        now.modules.older = true;
        CHECK(Has(Flat(window.Draw()), older));
        CHECK(Has(Flat(window.Draw()), "Planet Alpha | Alpha | 0 | 9,000"));
        now.modules.older = false;
    }
    now.modules.older = true;
    now.known = fl::Known();
    now.known.systems.assign(index.universe.systems.size(), 0);
    now.known.bases.assign(index.universe.bases.size(), 0);
    now.known.jumps.assign(index.universe.jumps.size(), 0);
    Window window(TheLockedPage, 1140.0f, 660.0f);
    Give(&window, index, now);
    window.frame.visited = nullptr;
    window.frame.pilot = nullptr;
    const std::string text = Flat(window.Draw());
    CHECK(Has(text, older));
    CHECK(Has(text, "Where to buy it Where you have been could not be read. The bases you know that sell it are listed here once the game has saved again. "
                    "The computer finds out what is aboard from the newest save game. The game makes one as you leave a base."));
    CHECK(!Has(text, "No save game") && !Has(text, "No base"));
}

// Bought: the page is the page again, and so is every page of a lower level, bought or not. Those above it say what the pilot has now.
TEST(locked_page_goes_when_the_level_is_aboard)
{
    const fl::Index& index = modules_install::All();
    const Flying now = As(index, "modules/2-nav-in-the-hold.fl");
    g_tab = ui::kTabMap;
    Window window(TheLockedPage, 800.0f, 600.0f);
    Give(&window, index, now);
    CHECK(!ui::Locked(window.frame, ui::kTabMap));
    CHECK(ui::Locked(window.frame, ui::kTabReputation));
    CHECK_EQ(ui::NeedsLine(window.frame, ui::kTabMap), std::string());
    CHECK_EQ(ui::NeedsLine(window.frame, ui::kTabReputation), std::string("The Reputation page needs the Alpha Computer Mk4 or higher aboard."));
    CHECK_EQ(Flat(window.Draw()), std::string());
    CHECK(!ui::Locked(window.frame, ui::kTabRoutes) && !ui::Locked(window.frame, ui::kTabLog));
    g_tab = ui::kTabReputation;
    CHECK(Has(Flat(window.Draw()), "You have Mk3; the Reputation page needs Mk4 or higher, fitted or in the hold."));
}

// Without the pack, and with modules = all: no page is locked, and none says a word of levels.
TEST(modules_no_pack_no_trace)
{
    const Flying without = As(Mini(), "log-last.fl"), all = As(modules_install::All(), kDocked, true);
    const auto look = [](const fl::Index& index, const Flying& now, void (*page)(const ui::Frame&), bool modules) {
        Window window(page, 1140.0f, 660.0f);
        Give(&window, index, now);
        window.frame.patrols = &MiniPatrols();
        if (!modules)
            window.frame.modules = nullptr;
        for (const ui::TabEntry& entry : ui::kTabs) {
            CHECK(!ui::Locked(window.frame, entry.tab));
            CHECK_EQ(ui::NeedsLine(window.frame, entry.tab), std::string());
        }
        return Flat(window.Draw());
    };
    for (const ui::TabEntry& entry : ui::kTabs) {
        if (entry.draw == nullptr)
            continue;
        const std::string text = look(Mini(), without, entry.draw, true);
        CHECK(!text.empty());
        CHECK_EQ(text, look(Mini(), without, entry.draw, false));
        CHECK(!Has(text, "odule") && !Has(text, "omputer Mk"));
        if (entry.tab == ui::kTabItems || entry.tab == ui::kTabStations)  // those list the computers, as things that are sold
            continue;
        const std::string withThem = look(modules_install::All(), all, entry.draw, true);
        CHECK(!Has(withThem, "odule") && !Has(withThem, "omputer Mk"));
    }
}

// A faction's name leads to Reputation. With that page off it is a name and no more, wherever it stands.
TEST(modules_a_name_does_not_lead_to_a_page_that_is_off)
{
    const fl::Index& index = modules_install::All();
    Flying now = As(index, kDocked);
    now.modules = AllAboard();
    Window window(ui::DrawItems, 1140.0f, 660.0f);
    Give(&window, index, now);
    CHECK(ui::LeadsSomewhere(window.frame, ui::Leads::Faction, 0));
    window.frame.shared->showGood = index.goods.FindGood("commodity_gold");
    window.Draw();
    float x = 0.0f, y = 0.0f;
    const std::string link = "ui: item scanned for by 'Alpha Navy'";
    CHECK(window.PlaceOf(link, &x, &y));
    CHECK(window.Click(link));
    CHECK_EQ(window.frame.shared->showTab, static_cast<int>(ui::kTabReputation));

    window.frame.shared->showTab = window.frame.shared->showFaction = -1;
    now.modules = With(now.modules, Module::Rep, false);
    ++window.frame.knownVersion;
    stand_ins::Logged().clear();
    CHECK(!ui::LeadsSomewhere(window.frame, ui::Leads::Faction, 0));
    CHECK(ui::LeadsSomewhere(window.frame, ui::Leads::Base, index.universe.FindBase("Aa01_01_Base")));
    CHECK(ui::LeadsSomewhere(window.frame, ui::Leads::Good, index.goods.FindGood("commodity_gold")));
    CHECK(Has(Flat(window.Draw()), "Alpha Navy"));
    CHECK(!window.PlaceOf(link, &x, &y));
    window.ClickAt(x, y);
    CHECK_EQ(window.frame.shared->showTab, -1);
    CHECK_EQ(window.frame.shared->showFaction, -1);
}

namespace {

// Picks the first route of Trade Routes, or a run of Black Market. The routes are those for a ship and a purse of any size.
void PickRoute(Window* window)
{
    window->frame.pilot = nullptr;
    window->Draw();
    CHECK(window->Click("ui: route row 1"));
    window->Draw();
}
void PickRun(Window* window)
{
    window->Draw();
    CHECK(window->Click("ui: black market: row 'Planet Alpha > Beta Station'"));
}
bool MapIsEmpty(const ui::Shared& shared) { return shared.routeGood < 0 && shared.routeFrom < 0 && shared.routeTo < 0 && shared.routeWay.empty(); }

}  // namespace

// "Show on map" stays while the Map is off. It says why nothing is shown, brings up the page that says where to buy the
// computer that has it, and puts nothing on a map nobody can see.
TEST(modules_show_on_map_leads_to_the_page_that_says_what_is_missing)
{
    const fl::Index& index = modules_install::All();
    Flying now = As(index, kDocked);
    now.modules = With(AllAboard(), Module::Nav, false);
    const std::string tip = "The Map page needs the Alpha Computer Mk3 or higher aboard. Press to see where it is sold.";
    {
        Window window(ui::DrawTradeRoutes, 1140.0f, 660.0f);
        Give(&window, index, now);
        PickRoute(&window);
        window.frame.shared->routeOwner = ui::kTabBlackMarket;  // whatever is on a map nobody can see: the button leaves it alone
        CHECK(window.PointAt("ui: route button 'map'"));
        CHECK(Has(Flat(window.Draw(40)), tip));
        CHECK(window.PointAt("ui: route button 'clear'"));
        const std::string clear = Flat(window.Draw(40));
        CHECK(Has(clear, "Let go of this route.") && !Has(clear, "take it off the map"));
        CHECK(window.Click("ui: route button 'map'"));
        CHECK_EQ(window.frame.shared->showTab, static_cast<int>(ui::kTabMap));
        CHECK_EQ(window.frame.shared->routeOwner, static_cast<int>(ui::kTabBlackMarket));
    }
    {
        Window window(ui::DrawBlackMarket, 1140.0f, 660.0f);
        Give(&window, index, now);
        window.frame.patrols = &MiniPatrols();
        PickRun(&window);
        CHECK(window.PointAt("ui: black market: button 'Show on map'"));
        CHECK(Has(Flat(window.Draw(40)), tip));
        CHECK(window.Click("ui: black market: button 'Show on map'"));
        CHECK_EQ(window.frame.shared->showTab, static_cast<int>(ui::kTabMap));
        CHECK(MapIsEmpty(*window.frame.shared));
        CHECK(Has(Flat(window.Draw()), "Show on map"));  // and not "Remove from map"

        // With the map it does what it says.
        now.modules = AllAboard();
        CHECK(window.PointAt("ui: black market: button 'Show on map'"));
        CHECK(Has(Flat(window.Draw(40)), "way on the map."));
        CHECK(window.Click("ui: black market: button 'Show on map'"));
        CHECK_EQ(window.frame.shared->routeOwner, static_cast<int>(ui::kTabBlackMarket));
        CHECK(!MapIsEmpty(*window.frame.shared));
    }
}

// Sold: a run goes from the map with its page, and with the map.
TEST(modules_a_run_leaves_the_map_when_its_page_or_the_map_goes)
{
    const fl::Index& index = modules_install::All();
    for (const Module sold : {Module::Smuggle, Module::Nav, Module::Rep}) {
        Flying now = As(index, kDocked);
        now.modules = AllAboard();
        Window window(ui::DrawBlackMarket, 1140.0f, 660.0f);
        Give(&window, index, now);
        window.frame.patrols = &MiniPatrols();
        PickRun(&window);
        CHECK(window.Click("ui: black market: button 'Show on map'"));
        ui::KeepWithinModules(window.frame);
        CHECK(!MapIsEmpty(*window.frame.shared));
        now.modules = With(now.modules, sold, false);
        ui::KeepWithinModules(window.frame);
        const bool goes = sold != Module::Rep;
        CHECK_EQ(MapIsEmpty(*window.frame.shared), goes);
        CHECK_EQ(window.frame.shared->routeOwner, static_cast<int>(goes ? ui::kTabRoutes : ui::kTabBlackMarket));
    }
}

// The route picked in Trade Routes goes with that page, and does not come back by itself. While only the map is off it
// stays picked.
TEST(modules_a_picked_route_goes_with_trade_routes_and_stays_without_the_map)
{
    const fl::Index& index = modules_install::All();
    Flying now = As(index, kDocked);
    now.modules = AllAboard();
    Window window(ui::DrawTradeRoutes, 1140.0f, 660.0f);
    Give(&window, index, now);
    PickRoute(&window);
    CHECK(!MapIsEmpty(*window.frame.shared));

    now.modules = With(now.modules, Module::Nav, false);
    ui::KeepWithinModules(window.frame);
    CHECK(!MapIsEmpty(*window.frame.shared));
    CHECK(Has(Flat(window.Draw()), "Show on map"));
    now.modules = With(now.modules, Module::Nav, true);

    now.modules = With(now.modules, Module::Trade, false);
    ++window.frame.knownVersion;
    ui::KeepWithinModules(window.frame);
    ui::KeepPickedRouteCurrent(window.frame);
    CHECK(MapIsEmpty(*window.frame.shared));
    now.modules = With(now.modules, Module::Trade, true);
    ++window.frame.knownVersion;
    ui::KeepWithinModules(window.frame);
    ui::KeepPickedRouteCurrent(window.frame);
    CHECK(!Has(Flat(window.Draw()), "Show on map"));
    CHECK(MapIsEmpty(*window.frame.shared));
    PickRoute(&window);  // picked again it is on the map as ever
    CHECK(!MapIsEmpty(*window.frame.shared));
}

// The empty map does not send the player to a page that is off.
TEST(modules_the_empty_map_names_only_pages_that_are_on)
{
    const fl::Index& index = modules_install::All();
    Flying now = As(index, kDocked);
    const struct { bool routes, runs; const char* says; } cases[] = {{true, true, "Pick a route in Trade Routes, or a run in Black Market, to see its way here."},
                                                                     {true, false, "Pick a route in Trade Routes to see its way here."},
                                                                     {false, true, "Pick a run in Black Market to see its way here."},
                                                                     {false, false, "The way of a route is drawn here once Trade Routes or Black Market is switched on."}};
    for (const auto& one : cases) {
        now.modules = With(With(AllAboard(), Module::Trade, one.routes), Module::Smuggle, one.runs);
        Window window(ui::DrawMap, 1140.0f, 660.0f);
        Give(&window, index, now);
        window.Draw();
        CHECK(Has(Flat(window.Draw()), one.says));
    }
}