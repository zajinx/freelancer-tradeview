// A multiplayer game: whether the running game is one (src/plugin/live/multiplayer) against the stand-in common.dll of
// tests/host/fake_game, and what the pages say with and without a save on this computer. The line above the tabs: test_fit.cpp.
#include "testing.h"

#include <windows.h>

#include <algorithm>
#include <cstring>
#include <string>

#include "fldata/flhash.h"
#include "host/fake_game/fake_game.h"
#include "page_window.h"
#include "plugin/config.h"
#include "plugin/data/economy.h"
#include "plugin/data/memory.h"
#include "plugin/live/multiplayer.h"
#include "plugin/ui/ui_common.h"

namespace {

using namespace pages;
using tv::live::InMultiplayer;

const std::string kEverything = "to see everything, with the prices of your own game's files.";

// The stand-in for the game's common.dll, loaded for as long as it lives. Its flag starts out as the game's does: single player.
class Common {
public:
    explicit Common(const char* folder = TV_FAKE_GAME) : dll_(LoadLibraryA((std::string(folder) + "/common.dll").c_str()))
    {
        CHECK(dll_ != nullptr);
        market = reinterpret_cast<FakeMarketState_t>(GetProcAddress(dll_, "FakeMarketState"))();
        tv::live::MultiplayerAsAtTheStart();
        stand_ins::Logged().clear();
    }
    ~Common()
    {
        SetMultiPlayer(false);
        FreeLibrary(dll_);
        tv::live::MultiplayerAsAtTheStart();
    }
    Common(const Common&) = delete;
    Common& operator=(const Common&) = delete;
    void SetMultiPlayer(bool on) const { reinterpret_cast<void(__cdecl*)(bool)>(GetProcAddress(dll_, "?SetMultiPlayer@@YAX_N@Z"))(on); }
    FakeMarket* market = nullptr;

private:
    HMODULE dll_;
};

int LinesLogged()
{
    return static_cast<int>(std::count_if(stand_ins::Logged().begin(), stand_ins::Logged().end(), [](const std::string& line) { return line.find("multiplayer: ") == 0; }));
}

// What a page says to somebody without a save: with show = visited, unless `everything`.
std::string WithoutASave(void (*page)(const ui::Frame&), bool multiplayer, bool everything = false)
{
    fl::Known nothing = KnownFrom(Mini().universe, "four-systems.fl");
    std::fill(nothing.bases.begin(), nothing.bases.end(), static_cast<char>(0));
    std::fill(nothing.systems.begin(), nothing.systems.end(), static_cast<char>(0));
    static int versions = 91000;
    tv::data::History history;
    history.version = ++versions;
    tv::data::Economy economy;
    economy.version = ++versions;
    economy.mode = tv::EconomyMode::Preview;
    Window window(page, 1000.0f, 640.0f);
    window.frame.known = everything ? nullptr : &nothing;
    window.frame.patrols = &MiniPatrols();
    window.frame.history = &history;
    window.frame.economy = &economy;
    window.frame.multiplayer = multiplayer;
    const std::string text = Flat(window.Draw());
    return page == ui::DrawMap ? Flat(Said("ui: map: says of no system: ")) : text;
}

}  // namespace

TEST(multiplayer_is_asked_four_times_a_second)
{
    const Common common;
    CHECK(!InMultiplayer(1000));
    CHECK_EQ(common.market->singlePlayerCalls, 1);
    CHECK_EQ(LinesLogged(), 0);  // a single-player game is nothing to write home about
    common.SetMultiPlayer(true);
    CHECK(!InMultiplayer(1249));
    CHECK_EQ(common.market->singlePlayerCalls, 1);
    CHECK(InMultiplayer(1250));
    CHECK(InMultiplayer(1300) && InMultiplayer(1499));
    CHECK_EQ(common.market->singlePlayerCalls, 2);
    CHECK_EQ(LinesLogged(), 1);
    CHECK(InMultiplayer(90000));  // the window was closed for a while
    CHECK_EQ(common.market->singlePlayerCalls, 3);
    CHECK_EQ(LinesLogged(), 1);
    common.SetMultiPlayer(false);
    CHECK(!InMultiplayer(90250));
    CHECK_EQ(LinesLogged(), 2);
    CHECK_EQ(common.market->calls, 0);  // nothing else was called
}

// Without the DLL, without the function, and after a fault in it: not known, which is false, and the game goes on.
TEST(multiplayer_is_false_where_it_cannot_be_known)
{
    tv::live::MultiplayerAsAtTheStart();
    CHECK(GetModuleHandleW(L"common.dll") == nullptr);
    CHECK(!InMultiplayer(1000));
    {
        const Common common;
        common.SetMultiPlayer(true);
        CHECK(InMultiplayer(2000));
        strcpy_s(common.market->faultIn, "SinglePlayer");
        CHECK(!InMultiplayer(3000));
        CHECK_EQ(common.market->singlePlayerCalls, 2);
        common.market->faultIn[0] = '\0';
        CHECK(!InMultiplayer(4000) && !InMultiplayer(5000));  // it is not asked again
        CHECK_EQ(common.market->singlePlayerCalls, 2);
        CHECK(stand_ins::LoggedLine("multiplayer: the game is not asked any more in this session: fault 0xC0000005 at "));
        CHECK_EQ(LinesLogged(), 2);
    }
    // Gone, and back: nothing of the DLL that was there is kept.
    {
        const Common common;
        common.SetMultiPlayer(true);
        CHECK(InMultiplayer(1000));
    }
    CHECK(!InMultiplayer(1000));
}

// Without a save every page that has nothing to show says why that can be, also to somebody on a server, and what to do.
TEST(multiplayer_pages_without_a_save_name_both_reasons)
{
    const std::string server = "In multiplayer the server keeps your pilot and no save comes: set show = all in EXE\\TradeView.ini then, and start the game again, " + kEverything;
    for (void (*const page)(const ui::Frame&) : {ui::DrawTradeRoutes, ui::DrawStations, ui::DrawItems, ui::DrawMap, ui::DrawBlackMarket}) {
        const std::string text = WithoutASave(page, false);
        CHECK(Has(text, ui::kNoSave));
        CHECK(Has(text, server));
        CHECK(!Has(text, "To see everything instead"));  // once is enough
    }
    CHECK(Has(WithoutASave(ui::DrawReputation, false), "This page fills once the game has saved. In multiplayer it stays empty: the server keeps your pilot."));
    CHECK(Has(WithoutASave(ui::DrawLog, false), "The log starts when the game first saves. In multiplayer it stays empty: it is made from the saves on this computer, and the server keeps your pilot."));
    CHECK(Has(WithoutASave(ui::DrawMarket, false), "The markets start to move when the game first saves. In multiplayer they do not: they go by the saves on this computer, and the server keeps your pilot."));
}

// Where it is known to be one, nobody is told to save, which would change nothing.
TEST(multiplayer_pages_without_a_save_know_that_it_is_one)
{
    const std::string server = std::string(ui::kServerKeepsPilot) + " Set show = all in EXE\\TradeView.ini and start the game again " + kEverything;
    for (void (*const page)(const ui::Frame&) : {ui::DrawTradeRoutes, ui::DrawStations, ui::DrawItems, ui::DrawMap, ui::DrawBlackMarket}) {
        const std::string text = WithoutASave(page, true);
        CHECK(Has(text, server));
        CHECK(!Has(text, "No save game") && !Has(text, "has saved") && !Has(text, "To see everything instead"));
    }
    CHECK(Has(WithoutASave(ui::DrawReputation, true), "Multiplayer game: the server keeps your pilot, so how the factions regard you is not known, and this page stays empty."));
    CHECK(Has(WithoutASave(ui::DrawLog, true), "Multiplayer game: the server keeps your pilot, and the log is made from the saves on this computer. So it stays empty."));
    CHECK(Has(WithoutASave(ui::DrawMarket, true), "Multiplayer game: the server keeps your pilot, and the living market goes by the saves on this computer. So there is none here, and no price is set in the game."));
    for (void (*const page)(const ui::Frame&) : {ui::DrawReputation, ui::DrawLog, ui::DrawMarket})
        CHECK(!Has(WithoutASave(page, true), "No save game"));
}

// What the documents promise for show = all without a save, on a server or not: the pages that go by the game's files are filled.
TEST(multiplayer_with_everything_shown_the_pages_are_filled)
{
    for (const bool multiplayer : {false, true}) {
        for (void (*const page)(const ui::Frame&) : {ui::DrawTradeRoutes, ui::DrawStations, ui::DrawItems, ui::DrawBlackMarket}) {
            const std::string text = WithoutASave(page, multiplayer, true);
            CHECK(!Has(text, ui::kNoSave) && !Has(text, ui::kServerKeepsPilot));
        }
        CHECK(Has(WithoutASave(ui::DrawTradeRoutes, multiplayer, true), "Planet Alpha"));
        CHECK(!Has(WithoutASave(ui::DrawTradeRoutes, multiplayer, true), "Skip hostile bases"));  // whose they are to the pilot is not known
        CHECK(!Has(WithoutASave(ui::DrawTradeRoutes, multiplayer, true), "In your hold"));
        CHECK(Has(WithoutASave(ui::DrawStations, multiplayer, true), "Planet Alpha"));
        CHECK(Has(WithoutASave(ui::DrawItems, multiplayer, true), "Gold"));
        CHECK(Has(WithoutASave(ui::DrawBlackMarket, multiplayer, true), "any amount of money"));
    }
}

// The list of the Black Market is not made again in every frame: joining a server has to bring the other words all the same.
TEST(multiplayer_black_market_follows_when_it_becomes_one)
{
    fl::Known nothing = KnownFrom(Mini().universe, "four-systems.fl");
    std::fill(nothing.bases.begin(), nothing.bases.end(), static_cast<char>(0));
    Window window(ui::DrawBlackMarket, 1000.0f, 640.0f);
    window.frame.known = &nothing;
    window.frame.patrols = &MiniPatrols();
    CHECK(Has(Flat(window.Draw()), ui::kNoSave));
    window.frame.multiplayer = true;
    CHECK(Has(Flat(window.Draw()), ui::kServerKeepsPilot));
    window.frame.multiplayer = false;
    CHECK(Has(Flat(window.Draw()), ui::kNoSave));
}

// On a server the game's server.dll need not be there, which the waypoints' button takes for "no pilot".
TEST(multiplayer_the_waypoints_button_says_why_it_is_grey)
{
    const Player player = Now("log-last.fl");
    tv::g_cfg = tv::Config();
    Window window(ui::DrawMap, 1140.0f, 700.0f);
    window.frame.known = window.frame.visited = &player.known;
    window.frame.pilot = &player.pilot;
    window.frame.patrols = &MiniPatrols();
    window.frame.mapPicture = 1;
    ui::Shared& shared = *window.frame.shared;
    shared.waypoints.state = tv::live::WaypointsState::Nobody;
    shared.waypoints.system = fl::CreateId("Aa01");
    shared.routeGood = Mini().goods.FindGood("commodity_gold");
    shared.routeFrom = Mini().universe.FindBase("Aa01_01_Base");
    shared.routeTo = Mini().universe.FindBase("Cc01_01_Base");
    shared.routeOwner = ui::kTabRoutes;
    window.Draw();
    CHECK_EQ(Said("ui: map: the waypoints' button is "), std::string("grey: No pilot is in the game."));
    window.frame.multiplayer = true;
    window.Draw();
    CHECK_EQ(Said("ui: map: the waypoints' button is "), std::string("grey: Only in a single-player game."));
}
