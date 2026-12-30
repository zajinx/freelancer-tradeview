// Overlay test: the Stations and Items tabs knowing the pilot, and a base's owners, description, rumours and news.
// Included by host.cpp inside its unnamed namespace, after the helpers (Check, ClickLogged,
// WaitForLog, LogHas, LogLastNumber, LogLastPoint, MovePointerTo, RenderFrames, Capture, SavePng,
// PixelAt, ...) and called at the end of WalkTheTabs with the window open. See check_pilot.h for
// what the made-up save games say about the pilot at that point.
//
// What the hand-made install has for them (tests/fixtures/mini, DATA/missions): the pilot is at
// point 40 of the story. Of Planet Alpha's three rumours one is always told, one from point 7 to
// the end, and one was over at point 2; of its two news items one is always shown and one was
// over at point 8. Beta Station has two news items on show and one rumour that is over. Gamma
// Outpost and Delta Base have none. Nothing in its markets is out of this pilot's reach: Engine
// Components at Gamma Outpost ask for level 5, but that base only buys them. And what the pilot
// carries is not a thing the hand-made install has. What cannot be bought, and what is in the
// hold, is therefore checked in the run on a real install's data with the made-up saves, where
// the same pilot, level 4, has twelve shield batteries.

// The style's own colours (src/plugin/render/style.h).
const DWORD kFriendlyColour = 0x70D660, kHostileColour = 0xF06054, kAccentColour = 0xF5EA52;

// How many pixels around (x, y) have that colour or nearly: a line of text in it has some.
int PixelsLike(const Image& image, float x, float y, int halfWidth, int halfHeight, DWORD rgb)
{
    int count = 0;
    for (int dy = -halfHeight; dy <= halfHeight; ++dy)
        for (int dx = -halfWidth; dx <= halfWidth; ++dx) {
            const DWORD pixel = PixelAt(image, x + static_cast<float>(dx), y + static_cast<float>(dy));
            count += pixel != 0xFF000000 && ChannelDiff(pixel, rgb) <= 40;
        }
    return count;
}

// The brightest any pixel around (x, y) gets, 0 to 255.
int Brightest(const Image& image, float x, float y, int halfWidth, int halfHeight)
{
    int most = 0;
    for (int dy = -halfHeight; dy <= halfHeight; ++dy)
        for (int dx = -halfWidth; dx <= halfWidth; ++dx) {
            const DWORD pixel = PixelAt(image, x + static_cast<float>(dx), y + static_cast<float>(dy));
            most = std::max(most, static_cast<int>((pixel >> 8) & 0xFF));
        }
    return most;
}

void TypeText(const char* capitals)
{
    for (const char* key = capitals; *key != '\0'; ++key) {
        PostKey(static_cast<UINT>(*key));
        RenderFrames(2);
    }
    RenderFrames(2);
}

// Clicks the Items tab's search box, empties it and types into it. Dear ImGui takes the going down
// and the coming up of one key in frames of their own, so how long a row of backspaces lasts is
// not counted here: what is waited for is the list for exactly this text.
void SearchItems(const char* capitals)
{
    std::string listed = std::string(" matches for '") + capitals + "'";
    for (size_t i = strlen(" matches for '"); i < listed.size(); ++i)
        listed[i] = static_cast<char>(tolower(static_cast<unsigned char>(listed[i])));
    ClickLogged("ui: item search box");
    PostKey(VK_END);
    for (int i = 0; i < 24; ++i)
        PostKey(VK_BACK);
    RenderFrames(60);  // empty before the typing starts, so that the count below is of the new search
    const int before = LogCount(listed.c_str());
    TypeText(capitals);
    for (int i = 0; i < 300 && LogCount(listed.c_str()) == before; ++i)
        RenderFrame();
    RenderFrames(4);  // the page writes down where its rows are on its third frame
}

// What the log has after the last occurrence of `marker`.
std::string LogAfter(const std::string& marker)
{
    const std::string text = ReadLog();
    const size_t at = text.rfind(marker);
    return at == std::string::npos ? std::string() : text.substr(at + marker.size());
}

// Types into the Stations tab's filter box, which has the keyboard, and waits for the list of exactly that.
void TypeFilter(const char* capitals)
{
    std::string listed = std::string("filter '") + capitals + "')";
    for (char& c : listed)
        c = static_cast<char>(tolower(static_cast<unsigned char>(c)));
    const int before = LogCount(listed.c_str());
    TypeText(capitals);
    for (int i = 0; i < 300 && LogCount(listed.c_str()) == before; ++i)
        RenderFrame();
}

bool BringUp(const char* tab)
{
    const std::string shown = std::string("ui: showing tab '") + tab + "'";
    const int before = LogCount(shown.c_str());
    if (!ClickLogged((std::string("ui: tab '") + tab + "'").c_str()))
        return false;
    RenderFrames(4);  // the tab writes down where its controls are on its third frame
    return LogCount(shown.c_str()) == before + 1;
}

void SaveView(const wchar_t* name)
{
    Image shot;
    Capture(&shot);
    SavePng(shot, name);
}

// The four parts of the page on screen, each pressed and photographed.
void ShowTheParts(const wchar_t* prefix)
{
    const struct { const char* part; const wchar_t* file; } parts[] = {
        {"ui: station part 'Description'", L"-description.png"}, {"ui: station part 'News'", L"-news.png"},
        {"ui: station part 'Rumours'", L"-rumours.png"}, {"ui: station part 'Market'", L"-market.png"}};
    bool pressed = true;
    for (const auto& part : parts) {
        pressed = ClickLogged(part.part) && pressed;
        RenderFrames(3);
        SaveView((std::wstring(prefix) + part.file).c_str());
    }
    Check(pressed, "base page: market, description, news and rumours are each one press away");
}

void CheckStationsOnMiniData(const Run& run)
{
    const bool docked = run.everything;  // where the save was replaced half-way, the pilot is in space by now
    // What the tab wrote the first time it was up, early in the run, with the pilot docked there in any case.
    std::string first = ReadLog();
    first.erase(0, std::min(first.size(), first.find("ui: showing tab 'Stations'")));
    first.resize(std::min(first.size(), first.find("ui: showing tab '", 1)));
    Check(first.find("ui: station 'Beta Station' header: Owned by Alpha Police, friendly to you (0.65). You are docked here.") != std::string::npos,
          "base page: Beta Station's says who owns it, how they regard the pilot, and that the pilot is docked there");
    Check(first.find("ui: station 'Beta Station' page: description 1 part, 11 bytes; news 2 on show, 0 not; rumours 0 on show, 1 not; latest from story point 9, the pilot is at 40") !=
              std::string::npos,
          "base page: Beta Station has two news items on show, and its one rumour is over");

    Check(BringUp("Stations"), "stations: the tab comes up again");
    Image shot;
    Capture(&shot);
    float x = 0, y = 0;
    bool placed = LogLastPoint("ui: station row 'Planet Alpha' centre at ", &x, &y);
    Check(placed && PixelsLike(shot, x, y, 120, 8, kHostileColour) > 20, "stations: Planet Alpha is listed in the colour of hostile owners (%d pixels)",
          placed ? PixelsLike(shot, x, y, 120, 8, kHostileColour) : -1);
    placed = LogLastPoint("ui: station tab: docked mark centre at ", &x, &y);
    if (docked)
        Check(placed && PixelIs(shot, x, y, kAccentColour), "stations: the base the pilot is docked at has a mark (0x%06lX at %.0f, %.0f)", PixelAt(shot, x, y), x, y);
    else
        Check(placed && LogCount("ui: station tab: docked mark centre at ") == 1 && !LogLastWord("ui: station 'Beta Station' header: ", '\r').empty() &&
                  LogLastWord("ui: station 'Beta Station' header: ", '\r').find("docked") == std::string::npos,
              "stations: once the pilot is in space, no base is marked and Beta Station's page no longer says so");

    // --- Planet Alpha ---------------------------------------------------------------------------------
    // Its page has been up before, for the route picked in Trade Routes: what counts is what was made last.
    const bool clicked = ClickLogged("ui: station row 'Planet Alpha'");
    RenderFrames(3);
    Check(clicked && LogLastWord("ui: station '", '\'') == "Planet Alpha", "stations: Planet Alpha can be found in the list and clicked");
    Check(LogLastWord("ui: station 'Planet Alpha' header: ", '\r') == "Owned by Alpha Navy, hostile to you (-0.70).",
          "base page: Planet Alpha's owners are hostile (%s)", LogLastWord("ui: station 'Planet Alpha' header: ", '\r').c_str());
    Check(LogLastWord("ui: station 'Planet Alpha' page: ", '\r').find("description 2 parts, 53 bytes; news 1 on show, 1 not; rumours 2 on show, 1 not; latest from story point 7, the pilot is at 40; ") == 0,
          "base page: Planet Alpha: a description in two parts, one of two news items, two of three rumours");
    Check(LogLastWord("ui: station 'Planet Alpha' market: ", '\r') == "4 for sale, 0 out of reach", "base page: this pilot can buy all of what Planet Alpha sells");
    Capture(&shot);
    placed = LogLastPoint("ui: station row 'Beta Station' centre at ", &x, &y);
    Check(placed && PixelsLike(shot, x, y, 120, 8, kFriendlyColour) > 20, "stations: Beta Station is listed in the colour of friendly owners (%d pixels)",
          placed ? PixelsLike(shot, x, y, 120, 8, kFriendlyColour) : -1);
    const size_t before = LogEnd();
    ShowTheParts(L"7a-planet-alpha");
    Check(LogHasSince(before, "ui: station 'Planet Alpha' shows its description: 2 parts, 'DIAMETER: 12 km'"), "base page: the description comes up");
    Check(LogHasSince(before, "ui: station 'Planet Alpha' shows its news: 1, 'Gold holds steady'") && !LogHas("Convoy leaves Alpha"),
          "base page: the news on show comes up, and the item that is over is not in it");
    Check(LogHasSince(before, "ui: station 'Planet Alpha' shows its rumours: 2, 'Gold is cheap at Beta.', 'After Beta, nothing was the same.'") &&
              !LogHas("They say a big job is starting"),
          "base page: the rumours on show come up, and the one that is over is not among them");

    // --- from there to its owner
    CheckNameLook("Stations, the owner", "ui: station header: owner 'Alpha Navy'");
    const size_t asked = LogEnd();
    Check(ClickRoutes("ui: station header: owner 'Alpha Navy'") && LogHasSince(asked, "ui: showing tab 'Reputation'") && LogHasSince(asked, "ui: reputation: asked to show 'Alpha Navy'"),
          "base page: its owner leads to their page in Reputation");
    Check(BringUp("Stations"), "base page: and back to Stations");

    // --- a base nobody is known to own, which only buys the one thing that asks for a higher level ------
    const size_t alpha = LogEnd();
    Check(ClickLogged("ui: station row 'Gamma Outpost'"), "stations: Gamma Outpost can be clicked");
    RenderFrames(3);
    Check(LogLastWord("ui: station 'Gamma Outpost' header: ", '\r') == "Owner unknown.", "base page: Gamma Outpost has no known owner, and the page says so");
    Check(LogHasSince(alpha, "ui: station 'Gamma Outpost' market: 0 for sale, 0 out of reach"), "base page: what a base only buys is never out of reach");
    Check(LogHasSince(alpha, "ui: station 'Gamma Outpost' page: description none; news 0 on show, 0 not; rumours 0 on show, 0 not"), "base page: Gamma Outpost has nothing to read");
    ShowTheParts(L"7b-gamma-outpost");
}

void CheckItemsOnMiniData(const Run& run)
{
    // A filter is left in the Stations tab that hides Planet Alpha; coming from the Items tab clears it.
    Check(ClickLogged("ui: station filter box"), "stations: the filter box can be found and clicked");
    TypeFilter("BETA");
    const std::string list = LogLastWord("ui: stations: ", '\r');
    Check(LogLastNumber("ui: stations: ") == (run.everything ? 2 : 1) && list.find("filter 'beta')") != std::string::npos,  // its miner too, where nobody lands
          "stations: typing \"beta\" leaves what is called that (%s)", list.c_str());

    Check(BringUp("Items"), "items: the tab comes up again");
    SearchItems("GOLD");
    Check(LogLastWord("ui: item 'Gold' scans: ", '\r') == "Contraband to the Alpha Navy and Alpha Police. Robbers want it for themselves: Bandits and Anglers.",
          "item page: who scans holds for gold (%s)", LogLastWord("ui: item 'Gold' scans: ", '\r').c_str());
    Check(!LogHas("ui: item 'Gold' pilot: "), "item page: with no gold in the hold, nothing is said about it");
    Image shot;
    Capture(&shot);
    SavePng(shot, L"7c-gold.png");
    float x = 0, y = 0;
    bool placed = LogLastPoint("ui: seller 'Planet Alpha' centre at ", &x, &y);
    const int half = g_height > 1200 ? g_width / 4 : g_width / 5;  // of the row, whose name is at its left end
    Check(placed && PixelsLike(shot, x, y, half, 8, kHostileColour) > 20, "item page: a seller is in the colour of its owners' attitude (%d pixels)",
          placed ? PixelsLike(shot, x, y, half, 8, kHostileColour) : -1);

    CheckNameLook("Items, a base", "ui: seller 'Planet Alpha'", 200.0f);
    CheckNameLook("Items, who scans for it", "ui: item scanned for by 'Bandits'");

    // --- from an item to a base ---------------------------------------------------------------------
    const int shownBefore = LogCount("ui: showing tab 'Stations'"), basesAsked = LogCount("ui: station tab: asked to show base 'Planet Alpha'\r");
    bool pressed = ClickLogged("ui: seller 'Planet Alpha'");
    RenderFrames(4);
    Check(pressed && LogCount("ui: station tab: asked to show base 'Planet Alpha'\r") == basesAsked + 1, "item page: a press on a base asks the Stations tab for it");
    Check(LogCount("ui: showing tab 'Stations'") == shownBefore + 1, "item page: and the Stations tab comes up");
    Check(LogLastNumber("ui: stations: ") == (run.everything ? 7 : 4) && LogLastWord("ui: station '", '\'') == "Planet Alpha",
          "stations: the filter that hid the base is cleared, and its page is shown");
    SaveView(L"7d-from-item-to-base.png");

    // --- and from a base's market to an item ----------------------------------------------------------
    const int goodsAsked = LogCount("ui: item tab: asked to show 'Water'\r");
    CheckNameLook("Stations, a good", "ui: market row 'Water'", 200.0f);
    pressed = ClickLogged("ui: market row 'Water'");
    RenderFrames(4);
    Check(pressed && LogCount("ui: item tab: asked to show 'Water'\r") == goodsAsked + 1, "base page: a press on a good asks the Items tab for it");
    Check(LogLastWord("ui: item '", '\'') == "Water" && LogLastNumber("ui: items: ") == (run.everything ? 7 : 5), "items: the search that hid the good is cleared, and its page is shown");
    Check(!LogHas("ui: item 'Water' scans: "), "item page: who only looks at water in passing is not worth a line");
    const size_t water = LogEnd();
    TypeText("FIGHTER");
    for (int i = 0; i < 300 && !LogHasSince(water, " matches for 'fighter'"); ++i)
        RenderFrame();
    RenderFrames(2);
    Check(LogHasSince(water, "ui: item 'Test Fighter' pilot: You are flying this ship."), "item page: the ship the pilot flies is marked");
    SaveView(L"7e-own-ship.png");
}

// The made-up pilot (level 4, -0.70 with the Liberty Navy) among everything in a real install.
void CheckMadeUpPilotOnRealData()
{
    Check(BringUp("Stations"), "stations: the tab comes up again");
    Check(ClickLogged("ui: station filter box"), "stations: the filter box can be found and clicked");
    TypeFilter("WEST POINT");
    RenderFrames(4);
    const std::string header = LogLastWord("ui: station 'West Point Military Academy' header: ", '\r');
    Check(header == "Owned by Liberty Navy, hostile to you (-0.70).", "base page: West Point is the Liberty Navy's (%s)", header.c_str());
    const std::string market = LogLastWord("ui: station 'West Point Military Academy' market: ", '\r');
    int sold = 0, refused = 0;
    Check(sscanf(market.c_str(), "%d for sale, %d out of reach", &sold, &refused) == 2 && refused > 0 && refused < sold &&
              (market.find("you are level 4.") != std::string::npos || market.find("with Liberty Navy; yours is -0.70.") != std::string::npos),
          "base page: some of what it sells is out of this pilot's reach, and why (%s)", market.c_str());
    float x = 0, y = 0;
    if (Check(LogLastPoint("' (out of reach) centre at ", &x, &y), "base page: a good out of reach is on screen")) {
        MovePointerTo(x, y);
        const bool said = WaitForLog("ui: market tooltip: Needs ", 200);
        Check(said, "base page: with the pointer on it, it says why (%s)", LogLastWord("ui: market tooltip: ", '\r').c_str());
        RenderFrames(3);
        SaveView(L"7a-west-point-tooltip.png");
    }
    ShowTheParts(L"7a-west-point");

    // Sold by the Liberty Navy, who ask for standing this pilot does not have, and by others who do not.
    Check(BringUp("Items"), "items: the tab comes up again");
    SearchItems("GOLD");
    const std::string scans = LogLastWord("ui: item 'Gold' scans: ", '\r');
    Check(scans.compare(0, 32, "Robbers want it for themselves: ") == 0 && scans.find("Liberty Rogues") != std::string::npos && scans.find("Contraband") == std::string::npos,
          "item page: gold is no contraband, and who is after it is named (%s)", scans.c_str());
    SearchItems("JUSTICE TURRET MK II");
    const std::string sellers = LogLastWord("ui: item 'Justice Turret Mk II' sellers: ", '\r');
    Check(sellers.find(" out of reach; the first: ") != std::string::npos && sellers.find("Needs standing ") != std::string::npos &&
              sellers.find(" with Liberty Navy; yours is -0.70.") != std::string::npos,
          "item page: the Liberty Navy does not sell its turret to this pilot (%s)", sellers.c_str());
    Image shot;
    Capture(&shot);
    float dimX = 0, dimY = 0;
    const bool placed = LogLastPoint("' (out of reach) centre at ", &dimX, &dimY) && LogLastPoint("ui: seller 'Fort Bush' centre at ", &x, &y);
    Check(placed && Brightest(shot, dimX, dimY, 200, 8) + 30 < Brightest(shot, x, y, 200, 8), "item page: and is dimmed beside those who do (brightest %d, theirs %d)",
          Brightest(shot, dimX, dimY, 200, 8), Brightest(shot, x, y, 200, 8));
    MovePointerTo(dimX, dimY);
    RenderFor(800);  // the pointer has to rest for a moment
    SaveView(L"7b-out-of-reach.png");

    // From there to that base, far down a list of nearly two hundred.
    ClickPolled();
    RenderFrames(6);
    const std::string asked = LogLastWord("ui: station tab: asked to show base '", '\'');
    const std::string since = LogAfter("ui: station tab: asked to show base '");  // the row may have been on screen before
    Check(!asked.empty() && LogLastWord("ui: station '", '\'') == asked && since.find("ui: station row '" + asked + "' centre at ") != std::string::npos,
          "stations: %s is shown, and its row is brought into view", asked.c_str());
    SaveView(L"7b-far-down.png");
    Check(BringUp("Items"), "items: the tab comes up again");

    const size_t before = LogEnd();
    SearchItems("SHIELD BATTERY");
    Check(LogHasSince(before, "ui: item 'Shield Battery' pilot: In your hold: 12"), "item page: what is in the hold is said");
    SaveView(L"7c-in-the-hold.png");
}

// Who tells a rumour leads to their page in Reputation. (In the hand-made install nobody knows whose the tellers
// are.) Starts and ends with Stations up.
void CheckWhoTellsIt()
{
    // The first on the page: another can be half below the window's edge.
    const std::string marker = "ui: station rumour from '", log = ReadLog();
    const size_t at = log.find(marker, std::min(log.size(), log.rfind("ui: showing tab 'Stations'")));
    const std::string teller = at == std::string::npos ? std::string() : log.substr(at + marker.size(), log.find('\'', at + marker.size()) - at - marker.size());
    if (teller.empty()) {
        Say("note  nobody with a name of their own tells a rumour here");
        return;
    }
    ClickLogged("ui: station part 'Rumours'");
    RenderFrames(4);
    CheckNameLook("Stations, who tells a rumour", marker + teller + "'");
    const size_t asked = LogEnd();
    Check(ClickRoutes((marker + teller + "'").c_str()) && LogHasSince(asked, "ui: showing tab 'Reputation'") && LogHasSince(asked, ("ui: reputation: asked to show '" + teller + "'").c_str()),
          "base page: who tells a rumour leads to their page in Reputation (%s)", teller.c_str());
    Check(BringUp("Stations"), "base page: and back to Stations");
}

// The player's own newest save on the install it belongs to. They go on playing, so nothing here
// asks for a particular base or number.
void CheckRealPilotOnRealData()
{
    const std::string pilot = LogLastWord("data: pilot: ", '\r');  // "..., docked at Planet Manhattan in New York; standing with ..."
    const size_t docked = pilot.find("docked at ");
    if (docked == std::string::npos) {
        Say("note  the newest save was made in space: there is no page of a base docked at to look at");
        return;
    }
    const std::string name = pilot.substr(docked + 10, pilot.find(" in ", docked) - docked - 10);
    const std::string about = "ui: station '" + name + "'";
    const std::string header = LogLastWord((about + " header: ").c_str(), '\r');
    const bool owned = header.find("Owned by ") == 0 && header.find(" to you (") != std::string::npos;
    const bool nobody = header.find("(no owner named)") == 0 || header.find("Owner unknown.") == 0;
    const bool mission = header.find("Owned by ") == 0 && header.find(" (by its mission)") != std::string::npos;  // there while a mission is flown
    Check((owned || mission || nobody) && header.find("You are docked here.") != std::string::npos,
          "base page: the tab opens on the base the pilot is docked at, with its owners and how they regard the pilot (%s)", header.c_str());
    const std::string page = LogLastWord((about + " page: ").c_str(), '\r');
    int parts = 0, bytes = 0, news = 0, newsNot = 0, rumours = 0, rumoursNot = 0, latest = 0, reached = 0;
    const bool read = sscanf(page.c_str(), "description %d part%*[s,] %d bytes; news %d on show, %d not; rumours %d on show, %d not; latest from story point %d, the pilot is at %d",
                             &parts, &bytes, &news, &newsNot, &rumours, &rumoursNot, &latest, &reached) == 8;
    Check(read && bytes > 20, "base page: it has a description (%s)", page.c_str());
    if (news + newsNot > 0 && rumours + rumoursNot > 0)
        Check(news > 0 && rumours > 0, "base page: there is news and there are rumours on show (%d, %d)", news, rumours);
    else
        Say("note  this base has no news or no rumours at any time");
    // Which of it is on show at which point of the story is checked for every base of the install in
    // test_basepage.cpp. Here: the page was made for the point this pilot has reached.
    const size_t story = pilot.find(", story point ");
    Check(read && story != std::string::npos && reached == atoi(pilot.c_str() + story + strlen(", story point ")),
          "base page: it was made for the point of the story the pilot has reached (%d, the latest on it is from %d)", reached, latest);

    // Whichever base was looked at before this, the filter leaves the docked one in the list and picks it.
    Check(BringUp("Stations") && ClickLogged("ui: station filter box"), "stations: the filter box can be found and clicked");
    PostKey(VK_END);
    for (int i = 0; i < 24; ++i)
        PostKey(VK_BACK);
    RenderFrames(60);
    std::string typed;  // as far as the name is made of what a key types by itself
    for (const char c : name) {
        if (isalnum(static_cast<unsigned char>(c)) == 0 && c != ' ')
            break;
        typed += static_cast<char>(toupper(static_cast<unsigned char>(c)));
    }
    TypeFilter(typed.c_str());
    RenderFrames(4);
    ClickLogged("ui: tab 'Items'");
    RenderFrames(4);
    const int marks = LogCount("ui: station tab: docked mark centre at ");
    Check(BringUp("Stations"), "stations: the tab comes up again");
    Image shot;
    Capture(&shot);
    float x = 0, y = 0;
    Check(LogCount("ui: station tab: docked mark centre at ") == marks + 1 && LogLastPoint("ui: station tab: docked mark centre at ", &x, &y) &&
              PixelIs(shot, x, y, kAccentColour),
          "stations: that base has a mark in the list");
    ShowTheParts(L"7a-docked");
    CheckWhoTellsIt();
    Check(BringUp("Items"), "items: the tab comes up again");
    SearchItems("GOLD");
    SaveView(L"7b-gold.png");
}

void CheckStationsAndItemsMore(const Run& run)
{
    ClickLogged("ui: tab 'Trade Routes'");  // whatever tab was left up, both of these are then brought up anew
    RenderFrames(3);
    if (run.miniData) {
        CheckStationsOnMiniData(run);
        CheckItemsOnMiniData(run);
    } else if (run.everything) {
        CheckMadeUpPilotOnRealData();
    } else {
        CheckRealPilotOnRealData();
    }
}
