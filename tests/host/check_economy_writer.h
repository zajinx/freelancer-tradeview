// Overlay test, four more -Live runs: the economy's writer (src/plugin/live/economy_run) inside the plugin,
// against the same stand-ins as the live probe's runs. Included by check_live.h, inside host.cpp.
//
//   prices   economy = on, and test_economy_factor = 1.25 in place of the economy's own list
//   preview  the same with economy = preview: nothing is looked for, asked or set
//   economy  economy = on and nothing else: the prices the living market makes of the saves, and the pages that go by them
//   failing  the same, and then the game's own function that sets a price faults: the pages go back to the files' prices

float FakePrice(const char* base, const char* good)
{
    const auto find = reinterpret_cast<FakeMarketFind_t>(GetProcAddress(g_fakeCommon, "FakeMarketFind"));
    const FakeMarketGood* const traded = find(fl::CreateId(base), fl::CreateId(good));
    return traded != nullptr ? traded->price : -1.0f;
}

FakeMarket& TheFakeMarket()
{
    return *reinterpret_cast<FakeMarketState_t>(GetProcAddress(g_fakeCommon, "FakeMarketState"))();
}

// Two of the hand-made install's bases and some of what they trade, at the prices its files say: the plugin asks
// for nine prices, four of which this game knows. The pilot is flying.
void PutMarketsThere()
{
    const auto add = reinterpret_cast<FakeMarketAdd_t>(GetProcAddress(g_fakeCommon, "FakeMarketAdd"));
    const unsigned a = fl::CreateId("Aa01_01_Base"), b = fl::CreateId("Bb01_01_Base");
    const unsigned gold = fl::CreateId("commodity_gold"), water = fl::CreateId("commodity_water");
    add(a, gold, 100.0f, 50.0f, 150, 500, 0, 0.0f, -1.0f);
    add(a, water, 20.0f, 40.0f, 0, 0, 1, 0.0f, -1.0f);
    add(b, gold, 100.0f, 150.0f, 0, 0, 1, 0.0f, -1.0f);
    add(b, water, 20.0f, 10.0f, 150, 500, 0, 2.0f, 0.1f);
    g_fake->base = 0;
    g_fake->objectInSpace = 4711;
}

bool EconomySays(const std::string& text, int times = 1)
{
    const std::string line = "] economy: " + text;
    const ULONGLONG started = GetTickCount64();
    while (LogCount(line.c_str()) < times && GetTickCount64() - started < 5000)
        RenderFrame();
    return Check(LogCount(line.c_str()) == times, "economy: the log says \"%s\" (%d time%s)", text.c_str(), times, times == 1 ? "" : "s");
}

void CheckEconomyPrices()
{
    EconomySays("on (economy = on in the ini): prices of a single-player game are set in the running game; no file is changed");
    Check(WaitForLogSeconds("data: index ready in ", 20), "economy: the plugin's own data is ready");
    EconomySays("a test: every one of the 9 prices of commodities times 1.25 (test_economy_factor in the ini)");
    EconomySays("4 prices set and read back, 0 put back, 0 as they should be already, 5 left alone (the first is commodity_engines at Aa01_01_Base: the base does not trade it);");
    Check(FakePrice("Aa01_01_Base", "commodity_gold") == 62.0f && FakePrice("Aa01_01_Base", "commodity_water") == 50.0f &&
              FakePrice("Bb01_01_Base", "commodity_gold") == 187.0f && FakePrice("Bb01_01_Base", "commodity_water") == 12.0f,
          "economy: the four prices are a quarter higher, less what is behind the point");
    FakeMarket& market = TheFakeMarket();
    Check(market.setCalls == 4 && market.goodsAdded == 0, "economy: each was set once, and no base trades anything it did not (%d, %d)", market.setCalls, market.goodsAdded);
    Check(market.lastThread == GetCurrentThreadId() && g_fake->lastThread == GetCurrentThreadId(), "economy: all on the thread that draws");

    Check(OpenOverlay(1), "economy: F11 opens the overlay");
    RenderSeconds(1.5);
    Check(CloseOverlayWithEscape(1), "economy: Esc closes it");
    Check(market.setCalls == 4, "economy: meanwhile nothing is set again (%d)", market.setCalls);

    g_fake->base = fl::CreateId("Bb01_01_Base");
    EconomySays("at Bb01_01_Base the trader asks 187 for commodity_gold (150 in the game's files)");
    EconomySays("at Bb01_01_Base the trader asks 12 for commodity_water (10 in the game's files)");
    g_fake->base = 0;
    RenderSeconds(0.6);

    SetFakeMultiPlayer(true);
    EconomySays("4 prices put back as the game had them");
    EconomySays("no prices to set: this is not a single-player game");
    Check(FakePrice("Bb01_01_Base", "commodity_gold") == 150.0f && FakePrice("Aa01_01_Base", "commodity_gold") == 50.0f, "economy: the game's own prices are there again");
    const int calls = market.calls + g_fake->calls;
    RenderSeconds(1.5);
    Check(market.calls + g_fake->calls == calls, "economy: in multiplayer nothing is asked but whether it still is");

    SetFakeMultiPlayer(false);
    EconomySays("4 prices set and read back", 2);
    g_fake->pilotThere = false;
    EconomySays("4 prices put back as the game had them", 2);
    EconomySays("no prices to set: no pilot is in the game");
    Check(FakePrice("Bb01_01_Base", "commodity_gold") == 150.0f, "economy: at the main menu too");
    Check(g_fake->badCalls == 0, "economy: no question the real game could take badly was asked (%d, the first: %s)", g_fake->badCalls, g_fake->firstBadCall);
    Check(!LogHas("] economy: switched off"), "economy: the writer was never switched off");
    Check(LiveLines() == 0, "economy: the probe says nothing, it was not asked for (%d)", LiveLines());
}

void CheckEconomyPreview()
{
    Check(WaitForLogSeconds("data: index ready in ", 20), "economy: the plugin's own data is ready");
    RenderSeconds(2.5);
    CheckOverlayCarriesOn();
    Check(!LogHas("] economy: "), "economy: with economy = preview the writer says nothing");
    Check(g_liveModuleLookups == 0 && g_liveFunctionLookups == 0, "economy: the server and the game's functions for prices were not looked for (%d, %d)", g_liveModuleLookups, g_liveFunctionLookups);
    const FakeMarket& market = TheFakeMarket();
    Check(market.calls == 0 && market.setCalls == 0 && g_fake->calls == 0, "economy: and none was called");
    // Whether it is a multiplayer game is asked while the window is open, whatever the settings.
    const int asked = market.singlePlayerCalls;
    RenderSeconds(1.0);
    Check(asked > 0 && g_liveQuestions > 0 && market.singlePlayerCalls == asked, "multiplayer: the game was asked whether it is one while the window was open, and not since (%d, %d)", asked,
          market.singlePlayerCalls);
    Check(FakePrice("Bb01_01_Base", "commodity_gold") == 150.0f, "economy: every price is the game's");
}

// The Market page's words on whose prices these are; it writes them down whenever they change.
bool MarketSays(const char* text)
{
    const ULONGLONG started = GetTickCount64();
    while (LogLastLine("ui: market: says: ").find(text) == std::string::npos && GetTickCount64() - started < 10000)
        RenderFrame();
    const std::string said = LogLastLine("ui: market: says: ");
    return Check(said.find(text) != std::string::npos, "economy: the page says \"%s\" (%s)", text, said.c_str());
}

// Waits until the game asks something else there. How long that took in ms; -1 if it never did.
int PriceMoves(const char* base, const char* good)
{
    const float before = FakePrice(base, good);
    const ULONGLONG started = GetTickCount64();
    while (FakePrice(base, good) == before)
        if (RenderFrame(); GetTickCount64() - started > 15000)
            return -1;
    return static_cast<int>(GetTickCount64() - started);
}

// The two bases of PutMarketsThere, and what they trade there, in the words of the pages.
const struct { const char *base, *baseName, *good, *goodName; } kTraded[] = {
    {"Aa01_01_Base", "Planet Alpha", "commodity_gold", "Gold"}, {"Aa01_01_Base", "Planet Alpha", "commodity_water", "Water"},
    {"Bb01_01_Base", "Beta Station", "commodity_gold", "Gold"}, {"Bb01_01_Base", "Beta Station", "commodity_water", "Water"},
};

// What the game charges there for a good, as a page writes it; empty if this game does not know the two.
std::string Charged(const std::string& baseName, const std::string& goodName)
{
    for (const auto& one : kTraded)
        if (baseName == one.baseName && goodName == one.goodName)
            return std::to_string(static_cast<int>(FakePrice(one.base, one.good)));
    return "";
}

// The routes on the page, each looked up in the game: "Gold | Planet Alpha | 50 | Beta Station | 146 | ...". `gold` is what Beta
// Station has to give for the gold. How many of them the game knows; -1 if one of them has another price than the game's.
int RoutesAsTheGameCharges(int gold)
{
    const std::string log = ReadLog(), marker = "ui: route listed ";
    const size_t shown = log.rfind("ui: trade routes: ");
    int known = 0;
    bool right = true, goldThere = false;
    for (size_t at = log.find(marker, std::min(log.size(), shown)); at != std::string::npos; at = log.find(marker, at + 1)) {
        std::string line = log.substr(at + marker.size(), log.find('\r', at) - at - marker.size());
        std::vector<std::string> cells;
        for (size_t bar = line.find(" | "); bar != std::string::npos; bar = line.find(" | ")) {
            cells.push_back(line.substr(0, bar));
            line.erase(0, bar + 3);
        }
        if (cells.size() < 6 || cells[0].find_first_not_of("0123456789") != std::string::npos)
            continue;  // the tooltip's and the picked one's lines have a word in place of the number
        const std::string buys = Charged(cells[2], cells[1]), sells = Charged(cells[4], cells[1]);
        if (buys.empty() || sells.empty())
            continue;
        ++known;
        right = right && cells[3] == buys && cells[5] == sells;
        goldThere = goldThere || (cells[1] == "Gold" && cells[4] == "Beta Station" && cells[5] == std::to_string(gold));
        if (cells[3] != buys || cells[5] != sells)
            printf("    %s from %s at %s, to %s at %s; the game asks %s and gives %s\n", cells[1].c_str(), cells[2].c_str(), cells[3].c_str(), cells[4].c_str(), cells[5].c_str(), buys.c_str(), sells.c_str());
    }
    return right && goldThere ? known : -1;
}

// Brings up Trade Routes and lets it look everywhere: the pilot is at Beta Station, and the owners of the other base are hostile to them.
bool BringUpEveryRoute()
{
    return BringUp("Trade Routes") && ClickRoutes("ui: 'Look anywhere' button") && ClickRoutes("ui: 'Skip hostile bases' box") && LogLastNumber("ui: trade routes: ") == 2;
}

// The whole way, as a player with economy = on goes it: the game saves, the background thread remembers the save and makes the prices,
// the writer sets them in the game, and the page tells what is in force there. All of it with one automatic save that is written
// over again and again, as the game does it: the plugin's memory has the ones before.
void CheckEconomyOfTheSaves(const Run& run)
{
    EconomySays("on (economy = on in the ini): prices of a single-player game are set in the running game; no file is changed");
    Check(WaitForLogSeconds("data: economy: on, strength 1.00, ", 20), "economy: the prices are made of the saves (%s)", LogLastLine("data: economy: ").c_str());
    EconomySays("no prices to set: no save of the game that was loaded has counted yet");
    RenderSeconds(1.5);
    const FakeMarket& market = TheFakeMarket();
    Check(FakePrice("Bb01_01_Base", "commodity_gold") == 150.0f && FakePrice("Aa01_01_Base", "commodity_water") == 40.0f && market.setCalls == 0,
          "economy: until the game that was loaded has saved, it charges its own prices");

    // The window has never been open: nobody has asked for the newest save. Nearly six hours later there is more gold aboard, what was sold
    // is forgotten, and Alpha is short of water, which Planet Alpha takes.
    Check(CopyBytes(MadeUpSave(run, L"log-loaded.fl"), run.saveTo), "economy: the test wrote a newer save game");
    const int took = PriceMoves("Aa01_01_Base", "commodity_water");
    RenderSeconds(0.5);
    const int water = static_cast<int>(FakePrice("Aa01_01_Base", "commodity_water"));
    Check(took >= 0 && LogCount("] overlay opened\r") == 0, "economy: the game's prices follow its saves while the window is closed (after %d ms)", took);
    Check(water > 40 && FakePrice("Bb01_01_Base", "commodity_gold") == 150.0f, "economy: water is dearer where it is short (%d instead of 40), and gold has its old price", water);
    Check(FakePrice("Aa01_01_Base", "commodity_gold") == 50.0f && FakePrice("Bb01_01_Base", "commodity_water") == 10.0f, "economy: and nothing has moved where it is for sale");
    // Then the gold is sold at Beta Station.
    Check(CopyBytes(MadeUpSave(run, L"log-market.fl"), run.saveTo), "economy: the test wrote the save after the next sale");
    Check(PriceMoves("Bb01_01_Base", "commodity_gold") >= 0, "economy: and the sale moves the price");
    RenderSeconds(0.5);
    const int gold = static_cast<int>(FakePrice("Bb01_01_Base", "commodity_gold"));
    Check(gold >= 140 && gold < 150, "economy: gold is cheaper where it was sold (%d instead of 150)", gold);
    Check(FakePrice("Bb01_01_Base", "commodity_gold") == static_cast<float>(gold) && market.goodsAdded == 0, "economy: in whole credits, and no base trades anything it did not (%d)", market.goodsAdded);

    char line[160];
    g_fake->base = fl::CreateId("Bb01_01_Base");
    snprintf(line, sizeof(line), "at Bb01_01_Base the trader asks %d for commodity_gold (150 in the game's files)", gold);
    EconomySays(line);
    g_script.dx = g_script.dy = 0;
    g_pointerX = static_cast<float>(g_width / 2);  // where the window's own pointer begins
    g_pointerY = static_cast<float>(g_height / 2);
    Check(OpenOverlay(1), "economy: F11 opens the overlay");
    Check(WaitForLog("ui: tab 'Market' centre at ", 60) && ClickLogged("ui: tab 'Market'") && WaitForLog("ui: showing tab 'Market'", 10), "economy: the Market page comes up");
    MarketSays("The game charges these prices: ");
    RenderFrames(8);
    const std::string moved = LogLastLine("ui: market: moved: Gold at Beta Station, Beta: ");
    int shown = 0;
    Check(sscanf(moved.c_str(), "-%*f%%, %d instead of 150, ", &shown) == 1 && shown == gold, "economy: the price on the page is the one in the game, %d (%s)", gold, moved.c_str());
    MovePointerTo(static_cast<float>(g_width / 2), static_cast<float>(InsideTheWindow().top + 6));
    Picture(L"5a-market-on.png");

    // The other pages: a route brings what the trader gives, and a station's list is his.
    Check(BringUpEveryRoute(), "economy: Trade Routes comes up, with a load for each way between the two bases");
    const int routes = RoutesAsTheGameCharges(gold);
    Check(routes == 2, "economy: every route there between bases of this game has the prices of its traders, the gold at Beta Station %d (%d routes)", gold, routes);
    Check(LogCount("ui: 'see Market' link centre at ") > 0, "economy: the page says that prices have moved");
    MovePointerTo(static_cast<float>(g_width / 2), static_cast<float>(InsideTheWindow().top + 6));
    Picture(L"5b-routes-on.png");
    snprintf(line, sizeof(line), "Gold %d instead of 150", gold);
    Check(BringUp("Stations"), "economy: Stations comes up, with the base the pilot is docked at");
    Check(LogLastLine("ui: station 'Beta Station' prices that have moved: ").find(line) == 0, "economy: the gold there is \"%s\" (%s)", line, LogLastLine("ui: station 'Beta Station' prices that have moved: ").c_str());
    MovePointerTo(static_cast<float>(g_width / 2), static_cast<float>(InsideTheWindow().top + 6));
    Picture(L"5c-station-on.png");
    Check(ClickLogged("ui: 'see Market' link") && LogLastWord("ui: showing tab '", '\'') == "Market", "economy: 'see Market' leads back to the Market page");

    // The pilot goes back to the save before the sale and plays on from there: for that moment nothing was sold yet.
    Check(GameSavesAs(run, L"log-3.fl", 600, run.saveTo), "economy: the test wrote a save that goes on from an earlier one");
    MarketSays("You are docked, and a trader keeps the prices of the moment you arrived.");
    Check(FakePrice("Bb01_01_Base", "commodity_gold") == static_cast<float>(gold) && FakePrice("Aa01_01_Base", "commodity_water") == 40.0f,
          "economy: where the pilot is docked nothing is set meanwhile, and everywhere else at once");
    Check(BringUp("Trade Routes") && RoutesAsTheGameCharges(gold) > 0, "economy: and Trade Routes still goes by what that trader asks for gold, not by the newer list");
    Check(BringUp("Market"), "economy: back to Market");
    g_fake->base = 0;
    const bool moves = PriceMoves("Bb01_01_Base", "commodity_gold") >= 0;
    RenderSeconds(0.5);
    const float goldThen = FakePrice("Bb01_01_Base", "commodity_gold"), waterThen = FakePrice("Aa01_01_Base", "commodity_water");
    Check(moves && goldThen == 150.0f && waterThen == 40.0f, "economy: after take-off the prices are those of the earlier moment (gold %.0f, water %.0f)", goldThen, waterThen);
    MarketSays("The game charges ");

    Check(BringUp("Trade Routes") && RoutesAsTheGameCharges(150) > 0, "economy: Trade Routes has them too");
    Check(BringUp("Market"), "economy: back to Market");

    // Out to the menu at the base where the gold was sold, for which the game saves, and in again before that save has been read. That save
    // does not count for the game that was loaded. Then the pilot saves there, and takes off.
    Check(GameSavesAs(run, L"log-market.fl", 700, run.saveTo), "economy: the test wrote the save with the sale again");
    Check(PriceMoves("Aa01_01_Base", "commodity_water") >= 0, "economy: and its prices are set");
    g_fake->base = fl::CreateId("Bb01_01_Base");
    RenderSeconds(0.5);
    Check(GameSavesAs(run, L"log-market.fl", 701, run.saveTo), "economy: the test wrote the save the game makes as it is left");
    g_fake->pilotThere = false;
    MarketSays("No game is being played.");
    Check(FakePrice("Bb01_01_Base", "commodity_gold") == 150.0f && FakePrice("Aa01_01_Base", "commodity_water") == 40.0f, "economy: at the main menu every price is the game's own");
    const int lists = LogCount("] data: economy: on, ");
    g_fake->pilotThere = true;
    MarketSays("The game you loaded charges its own prices until TradeView has seen it save.");
    RenderSeconds(10.5);
    Check(LogCount("] data: economy: on, ") > lists, "economy: meanwhile the list of that save came (%d)", LogCount("] data: economy: on, ") - lists);
    Check(FakePrice("Bb01_01_Base", "commodity_gold") == 150.0f && FakePrice("Aa01_01_Base", "commodity_water") == 40.0f, "economy: and the game that was loaded charges its own prices all the same");
    MarketSays("The game you loaded charges its own prices until TradeView has seen it save.");
    Check(BringUp("Trade Routes") && RoutesAsTheGameCharges(150) > 0 && BringUp("Market"), "economy: Trade Routes has those as well");
    Check(GameSavesAs(run, L"log-market.fl", 702, run.saveTo), "economy: the test wrote a save of that game");
    Check(PriceMoves("Aa01_01_Base", "commodity_water") >= 0 && FakePrice("Bb01_01_Base", "commodity_gold") == 150.0f, "economy: its prices are set, but where the pilot is docked");
    MarketSays("You are docked, and a trader keeps the prices of the moment you arrived.");
    g_fake->base = 0;
    Check(PriceMoves("Bb01_01_Base", "commodity_gold") >= 0, "economy: and there after take-off");
    MarketSays("The game charges these prices: ");

    SetFakeMultiPlayer(true);
    MarketSays("This is not a single-player game, and nothing is set in it.");
    Check(FakePrice("Bb01_01_Base", "commodity_gold") == 150.0f && FakePrice("Aa01_01_Base", "commodity_water") == 40.0f, "economy: in multiplayer every price is the game's own");
    SetFakeMultiPlayer(false);
    g_fake->pilotThere = false;
    MarketSays("No game is being played.");
    Check(CloseOverlayWithEscape(1), "economy: Esc closes it");
    Check(market.lastThread == GetCurrentThreadId() && g_fake->lastThread == GetCurrentThreadId(), "economy: all on the thread that draws");
    Check(g_fake->badCalls == 0, "economy: no question the real game could take badly was asked (%d, the first: %s)", g_fake->badCalls, g_fake->firstBadCall);
    Check(!LogHas("] economy: switched off") && LiveLines() == 0, "economy: the writer was never switched off, and the probe says nothing");
}

// The game's own function that sets a price works for the first list and faults in the next one, half way through: what is set cannot be
// put back either. From then on the pages go by the files' prices, as in a game without all this, and Market says what is left behind.
void CheckEconomyFailing(const Run& run)
{
    Check(WaitForLogSeconds("data: economy: on, strength 1.00, ", 20), "economy: the prices are made of the saves (%s)", LogLastLine("data: economy: ").c_str());
    RenderSeconds(1.5);
    g_script.dx = g_script.dy = 0;
    g_pointerX = static_cast<float>(g_width / 2);
    g_pointerY = static_cast<float>(g_height / 2);
    Check(CopyBytes(MadeUpSave(run, L"log-loaded.fl"), run.saveTo) && PriceMoves("Aa01_01_Base", "commodity_water") >= 0, "economy: a newer save game, and its prices are in the game");
    Check(CopyBytes(MadeUpSave(run, L"log-market.fl"), run.saveTo) && PriceMoves("Bb01_01_Base", "commodity_gold") >= 0, "economy: and those after the next sale");
    RenderSeconds(0.5);
    const int gold = static_cast<int>(FakePrice("Bb01_01_Base", "commodity_gold")), water = static_cast<int>(FakePrice("Aa01_01_Base", "commodity_water"));
    Check(gold < 150 && water > 40, "economy: gold %d instead of 150, water %d instead of 40", gold, water);
    Check(OpenOverlay(1), "economy: F11 opens the overlay");
    Check(WaitForLog("ui: tab 'Market' centre at ", 60) && BringUp("Market"), "economy: the Market page comes up");
    MarketSays("The game charges these prices: ");
    const std::string moved = "ui: station 'Beta Station' prices that have moved: ", station = "ui: station 'Beta Station' header: ";
    Check(BringUp("Stations") && LogLastLine(moved.c_str()).find("Gold " + std::to_string(gold) + " instead of 150") == 0, "economy: Stations has the trader's price of gold (%s)", LogLastLine(moved.c_str()).c_str());
    const int stations = LogCount(station.c_str()), stationsMoved = LogCount(moved.c_str());
    Check(BringUpEveryRoute() && RoutesAsTheGameCharges(gold) == 2, "economy: Trade Routes goes by them");

    // The next list: back to the moment before the sale. Both prices have to be put back for it, and the function does that no more.
    FakeMarket& market = TheFakeMarket();
    strcpy_s(market.faultIn, "set_market_good");
    market.faultAfter = 0;
    const int found = LogCount("ui: trade routes: ");
    Check(GameSavesAs(run, L"log-3.fl", 600, run.saveTo), "economy: the test wrote a save that goes on from an earlier one");
    EconomySays("switched off for this session: fault 0xC0000005 at ");
    EconomySays("2 prices could not be put back; close the game before you play online");
    const ULONGLONG started = GetTickCount64();
    while (LogLastLine("data: economy: the pages reckon with ") != "the prices of the game's files" && GetTickCount64() - started < 5000)
        RenderFrame();
    RenderFrames(8);
    Check(FakePrice("Bb01_01_Base", "commodity_gold") == static_cast<float>(gold), "economy: the trader still asks %d", gold);
    const std::string routes = ReadLog();
    Check(LogCount("ui: trade routes: ") > found && routes.find("Gold | Planet Alpha | 50 | Beta Station | 150 | ", routes.rfind("ui: trade routes: ")) != std::string::npos,
          "economy: Trade Routes has found its routes anew, with the prices of the files (150)");
    const bool up = BringUp("Stations");
    const int made = LogCount(station.c_str()) - stations, saysMoved = LogCount(moved.c_str()) - stationsMoved;
    Check(up && made > 0 && saysMoved == 0, "economy: Stations is made anew (%d), and no price at Beta Station is said to have moved (%d)", made, saysMoved);
    Check(BringUp("Market"), "economy: back to Market");
    MarketSays("Setting prices in the game went wrong and is switched off until you start the game again; TradeView.log says why.");
    MarketSays("2 prices could not be put back: there the traders ask something else than the other pages show. Close the game before you play online: that puts them right.");
    MovePointerTo(static_cast<float>(g_width / 2), static_cast<float>(InsideTheWindow().top + 6));
    Picture(L"5d-market-failed.png");
    const int calls = market.calls;
    RenderSeconds(1.5);
    Check(market.calls == calls, "economy: nothing in the game is called any more");
    Check(CloseOverlayWithEscape(1), "economy: Esc closes it");
    Check(LiveLines() == 0, "economy: the probe says nothing");
}
