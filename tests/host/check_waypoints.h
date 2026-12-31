// Overlay test, two more -Live runs: the Map's button that hands the game waypoints (src/plugin/live/waypoints_run), inside the
// plugin and against the same stand-ins as the live probe's runs. Included by check_live.h, inside host.cpp.
//
//   waypoints      the button is there: grey during a mission, then pressed away from the cargo and where it is bought, cleared here and from
//                  the two other pages that put a way on the map, pressed half-way, lost to other players and to another game, and refused by the game
//   waypoints-off  the same folder once more with waypoints = off: no button, and the game is not looked at at all
//
// The pilot is docked at Beta Station at first. The route is the one of the ini (test_map_route): gold from Planet Alpha to Delta Base,
// by the gates to Beta and Gamma and the hole to Delta. The gold is bought at Planet Alpha, so the list leads there first: through the
// gate from Beta, and only to the planet for a pilot who is in Alpha.

void OpenOnTheMap(const Run& run)
{
    Check(WaitForLogSeconds("data: index ready in ", 20), "waypoints: the plugin's own data is ready");
    g_script.dx = g_script.dy = 0;
    g_pointerX = static_cast<float>(g_width / 2);  // where the window's own pointer begins
    g_pointerY = static_cast<float>(g_height / 2);
    Check(OpenOverlay(1), "waypoints: F11 opens the overlay");
    Check(GameSaves(run, run.saveFrom), "waypoints: the pilot knows all four systems");  // a save is looked for while the window is open
    Check(WaitForLog("ui: tab 'Map' centre at ", 60) && BringUp("Map"), "waypoints: the Map comes up");
}

void PutTheRouteOnTheMap()
{
    const size_t before = LogEnd();
    PostKey(VK_F9);
    for (int i = 0; i < 20 && !LogHasSince(before, "ui: map: route: "); ++i)
        RenderFrame();
    RenderFrames(4);
    const std::string route = LogLastWord("ui: map: route: ", '\r');
    Check(LogHasSince(before, "ui: map: route: ") && route == "Gold, Planet Alpha (Alpha) to Delta Base (Delta), 3 jumps: Alpha > Beta > Gamma > Delta", "waypoints: the route is on the map (%s)", route.c_str());
}

// Waits until the page's last word on it is this one.
bool TheButtonIs(const char* what)
{
    const char* const line = "ui: map: the waypoints' button is ";
    const ULONGLONG started = GetTickCount64();
    while (LogLastLine(line).find(what) != 0 && GetTickCount64() - started < 5000)
        RenderFrame();
    return Check(LogLastLine(line).find(what) == 0, "waypoints: the button is %s (%s)", what, LogLastLine(line).c_str());
}

bool TheNoteSays(const char* what)
{
    RenderFrames(6);
    return Check(LogLastLine("ui: map: the waypoints' note: ") == what, "waypoints: the page says \"%s\" (%s)", what, LogLastLine("ui: map: the waypoints' note: ").c_str());
}

// The same on one of the two other pages: "routes" or "black market".
bool PageSays(const char* page, const char* what)
{
    const std::string line = std::string("ui: ") + page + ": the waypoints' note: ";
    RenderFrames(6);
    return Check(LogLastLine(line.c_str()) == what, "waypoints: %s says \"%s\" (%s)", page, what, LogLastLine(line.c_str()).c_str());
}

bool PressSetWaypoints() { return ClickLogged("ui: map: button 'Set waypoints'"); }

// The pilot is in space in the system where the way on the map begins. The game is asked four times a second.
void ThePilotGoesWhereItBegins()
{
    const std::string route = LogLastWord("ui: map: route: ", '\r');
    const struct { const char *name, *system; } kSystems[] = {{"(Alpha) to ", "Aa01"}, {"(Beta) to ", "Bb01"}, {"(Gamma) to ", "Cc01"}, {"(Delta) to ", "Dd01"}};
    bool known = false;
    for (const auto& one : kSystems)
        if (route.find(one.name) != std::string::npos) {
            g_fake->system = fl::CreateId(one.system);
            g_fake->base = 0;
            known = true;
        }
    Check(known, "waypoints: the pilot is where the route begins (%s)", route.c_str());
    RenderFor(500);
}

// The save game the pilot knows all four systems from, with three units of gold in the hold as well.
bool TheGoldIsAboard(const Run& run)
{
    std::string bytes(1 << 16, '\0');
    FILE* file = _wfopen(run.saveFrom.c_str(), L"rb");
    if (file == nullptr)
        return false;
    bytes.resize(fread(&bytes[0], 1, bytes.size(), file));
    fclose(file);
    const size_t at = bytes.find("cargo = ");
    if (at == std::string::npos)
        return false;
    bytes.insert(at, "cargo = " + std::to_string(fl::CreateId("commodity_gold")) + ", 3, , , 0\n");
    const std::wstring with = g_outDir + L"\\with-gold.fl";
    file = _wfopen(with.c_str(), L"wb");
    if (file == nullptr)
        return false;
    const bool written = fwrite(bytes.data(), 1, bytes.size(), file) == bytes.size();
    fclose(file);
    return written && GameSaves(run, with);
}

void CheckWaypoints(const Run& run)
{
    RenderSeconds(1.0);
    OpenOnTheMap(run);
    TheButtonIs("grey: Nothing is on the map yet.");
    RenderSeconds(0.6);
    Check(g_fake->calls == 0 && g_liveModuleLookups == 0 && g_liveFunctionLookups == 0, "waypoints: until there is something to hand over the game is not looked at (%d calls)", g_fake->calls);

    PutTheRouteOnTheMap();
    TheButtonIs("grey: Not during a mission: the game's navigation shows its objectives.");
    Check(PressSetWaypoints(), "waypoints: the grey button is pressed");
    RenderFor(900);
    SaveView(L"6a-waypoints-grey.png");
    Check(g_fake->pathCalls == 0, "waypoints: which does nothing (%d)", g_fake->pathCalls);

    // From Beta it leads to the gold in Alpha first.
    g_fake->mission = 0;
    g_fake->lastAskedFor = 4711;
    TheButtonIs("ready");
    Check(g_fake->pathCalls == 0, "waypoints: nothing is handed over before it is pressed");
    Check(LogHas("ui: map: the dashed way to Planet Alpha (Alpha) is drawn by: gate\r"), "waypoints: the way to the gold is on the map");
    Check(PressSetWaypoints(), "waypoints: the button is pressed away from the gold");
    TheNoteSays("6 waypoints set. They begin where you are and lead to Planet Alpha first.");
    RenderFor(900);
    SaveView(L"6h-waypoints-to-the-cargo-first.png");
    Check(LogCount("waypoints: 6 handed to the game: Bb01_to_Aa01, Aa01_docking_ring, Aa01_to_Bb01, Bb01_to_Cc01, Cc01_to_Dd01_hole, Dd01_docking_ring\r") == 1, "waypoints: the log says that they lead there first");
    Check(g_fake->pathCalls == 1 && g_fake->waypointCount == 7 && g_fake->waypoints[0].object == fl::CreateId("Bb01_to_Aa01") && g_fake->waypoints[0].system == fl::CreateId("Bb01"),
          "waypoints: the first one is in the system the pilot is in (%d calls, %d points)", g_fake->pathCalls, g_fake->waypointCount);

    // In Alpha it is only the planet that comes before the route.
    ThePilotGoesWhereItBegins();
    TheButtonIs("ready");
    Check(PressSetWaypoints(), "waypoints: the button is pressed");
    TheNoteSays("5 waypoints set");
    RenderFor(900);
    SaveView(L"6b-waypoints-set.png");
    Check(LogCount("waypoints: 5 handed to the game: Aa01_docking_ring, Aa01_to_Bb01, Bb01_to_Cc01, Cc01_to_Dd01_hole, Dd01_docking_ring\r") == 1, "waypoints: one line in the log says which");
    static const struct { const char *object, *system; float x, z; } kExpected[] = {
        {"Aa01_docking_ring", "Aa01", 0.0f, 0.0f}, {"Aa01_to_Bb01", "Aa01", -83176.0f, 44831.0f}, {"Bb01_to_Cc01", "Bb01", 60000.0f, 30000.0f},
        {"Cc01_to_Dd01_hole", "Cc01", 0.0f, -40000.0f}, {"Dd01_docking_ring", "Dd01", 0.0f, 0.0f}};
    int right = 0;
    for (int i = 0; i < 5; ++i) {
        const FakeGame::Waypoint& point = g_fake->waypoints[i];
        right += point.object == fl::CreateId(kExpected[i].object) && point.system == fl::CreateId(kExpected[i].system) && point.x == kExpected[i].x && point.y == 0.0f && point.z == kExpected[i].z;
    }
    Check(g_fake->waypointCount == 6 && right == 5, "waypoints: the game has the five points of that way, and the last one once more (%d, %d of 5 right)", g_fake->waypointCount, right);
    Check(g_fake->waypoints[5].object == 4711 && g_fake->waypoints[5].system == g_fake->waypoints[4].system, "waypoints: what the game does to the last entry falls on the spare one");
    Check(g_fake->pathCalls == 2 && g_fake->lastThread == GetCurrentThreadId(), "waypoints: once for every press, on the thread that draws (%d)", g_fake->pathCalls);

    Check(ClickLogged("ui: map: button 'Clear'"), "waypoints: Clear is pressed");
    TheNoteSays("The game's waypoints were taken out as well.");
    Check(g_fake->waypointCount == 0 && g_fake->pathCalls == 3 && LogCount("waypoints: taken out of the game\r") == 1, "waypoints: the game's list is empty (%d, %d calls)", g_fake->waypointCount, g_fake->pathCalls);

    // A route of Trade Routes and a run of Black Market: the buttons there that take them off the map do the same.
    const struct { const char *tab, *row, *show, *off, *page; const wchar_t* picture; } others[] = {
        {"Trade Routes", "ui: route row 1", "ui: route button 'map'", "ui: route button 'clear'", "routes", L"6e-waypoints-cleared-in-trade-routes.png"},
        {"Black Market", "ui: black market: row 'Planet Alpha > Gamma Outpost'", "ui: black market: button 'Show on map'", "ui: black market: button 'Remove from map'", "black market",
         L"6f-waypoints-removed-in-black-market.png"}};
    int handed = 3, taken = 1;
    for (const auto& other : others) {
        bool picked = BringUp(other.tab);
        if (picked && other.tab == others[0].tab)
            picked = ClickRoutes("ui: 'Look anywhere' button");  // no route starts where the pilot is
        picked = picked && ClickRoutes(other.row) && ClickRoutes(other.show);
        Check(picked, "waypoints: something of %s is on the map", other.tab);
        ThePilotGoesWhereItBegins();
        TheButtonIs("ready");
        RenderFrames(4);
        const bool pressed = PressSetWaypoints();
        RenderFrames(6);
        Check(pressed && g_fake->pathCalls == ++handed && g_fake->waypointCount >= 2, "waypoints: it is handed over (%d calls, %d points)", g_fake->pathCalls, g_fake->waypointCount);
        Check(BringUp(other.tab) && ClickRoutes(other.off), "waypoints: its button there is pressed that takes it off");
        PageSays(other.page, "The game's waypoints were taken out as well.");
        SaveView(other.picture);
        Check(g_fake->pathCalls == ++handed && g_fake->waypointCount == 0 && LogCount("waypoints: taken out of the game\r") == ++taken, "waypoints: the game's list is empty (%d, %d calls)",
              g_fake->waypointCount, g_fake->pathCalls);
    }
    Check(BringUp("Map"), "waypoints: back to the Map");

    // The list is lost to other players: it is no longer the page's to clear.
    PutTheRouteOnTheMap();
    ThePilotGoesWhereItBegins();
    TheButtonIs("ready");
    Check(PressSetWaypoints(), "waypoints: set once more");
    TheNoteSays("5 waypoints set");
    SetFakeMultiPlayer(true);
    TheButtonIs("grey: Only in a single-player game.");
    Check(PressSetWaypoints(), "waypoints: the grey button is pressed among other players");
    RenderFor(400);
    const std::string among = HeadSays().left;
    Check(among.find("Multiplayer game, but this is your single-player pilot: ") == 0 && LogCount("] multiplayer: this is a multiplayer game") == 1,
          "multiplayer: the line above the tabs says whose pilot it shows ('%s')", among.c_str());
    SaveView(L"6h-multiplayer.png");
    SetFakeMultiPlayer(false);
    TheButtonIs("ready");
    RenderFor(400);
    const std::string alone = HeadSays().left;
    Check(!alone.empty() && alone.find("Multiplayer") == std::string::npos && LogCount("] multiplayer: this is a single-player game again") == 1, "multiplayer: and no more once it is over ('%s')", alone.c_str());
    Check(ClickLogged("ui: map: button 'Clear'"), "waypoints: and Clear");
    RenderFrames(6);
    Check(g_fake->pathCalls == handed + 1 && g_fake->waypointCount == 6, "waypoints: neither of them reaches the game (%d calls)", g_fake->pathCalls);
    Check(LogCount("waypoints: those in the game are not counted as ours any more: this is not a single-player game\r") == 1, "waypoints: the log says why they are left");

    // Half-way, with the cargo aboard, as after loading a save made there: the first point is the gate to go through next.
    Check(TheGoldIsAboard(run), "waypoints: a save game with the gold in the hold was read");
    PutTheRouteOnTheMap();
    g_fake->system = fl::CreateId("Bb01");
    g_fake->base = fl::CreateId("Bb01_01_Base");
    RenderFor(500);
    TheButtonIs("ready");
    Check(PressSetWaypoints(), "waypoints: pressed half-way");
    TheNoteSays("3 waypoints set");
    RenderFor(900);
    SaveView(L"6g-waypoints-half-way.png");
    Check(LogCount("waypoints: 3 handed to the game: Bb01_to_Cc01, Cc01_to_Dd01_hole, Dd01_docking_ring\r") == 1 && g_fake->waypointCount == 4 && g_fake->waypoints[0].system == g_fake->system,
          "waypoints: the list begins in the system the pilot is in (%d points)", g_fake->waypointCount);

    // From one base to the next in one frame: that is another game, and what stands in its list is the player's own.
    const char* const another = "waypoints: those in the game are not counted as ours any more: another game has been loaded\r";
    const int before = LogCount(another);  // it also was one when the pilot was put from Beta to Alpha, above
    g_fake->base = fl::CreateId("Bb01_02_Base");
    RenderFrames(3);
    Check(LogCount(another) == before + 1, "waypoints: another game is noticed though no frame was without a pilot");
    Check(ClickLogged("ui: map: button 'Clear'"), "waypoints: Clear is pressed in that game");
    RenderFrames(6);
    Check(g_fake->pathCalls == handed + 2 && g_fake->waypointCount == 4, "waypoints: its waypoints stay (%d calls)", g_fake->pathCalls);

    // The game does not take them.
    PutTheRouteOnTheMap();
    TheButtonIs("ready");
    g_fake->pathResult = -4;
    Check(PressSetWaypoints(), "waypoints: pressed where the game refuses");
    TheButtonIs("grey: It went wrong, and is off until the game is started again.");
    Check(LogCount("waypoints: off for this session: pub::Player::ReturnBestPath gave -4\r") == 1, "waypoints: one line in the log says so");
    Picture(L"6c-waypoints-refused.png");
    const int calls = g_fake->calls;
    RenderSeconds(1.5);
    Check(PressSetWaypoints(), "waypoints: and pressed again");
    RenderFrames(6);
    Check(g_fake->calls == calls && g_fake->pathCalls == handed + 3, "waypoints: the game is not touched any more (%d calls more)", g_fake->calls - calls);
    Check(g_fake->badCalls == 0, "waypoints: nothing the real game could take badly was asked or handed over (%d, the first: %s)", g_fake->badCalls, g_fake->firstBadCall);
    Check(LogHas("waypoints on, "), "waypoints: the line of settings names it");
    Check(CloseOverlayWithEscape(1), "waypoints: Esc closes the overlay");
}

void CheckWaypointsOff(const Run& run)
{
    OpenOnTheMap(run);
    PutTheRouteOnTheMap();
    RenderSeconds(1.0);
    Check(LogHas("ui: map: button 'Clear' centre at ") && !LogHas("ui: map: button 'Set waypoints'") && !LogHas("ui: map: the waypoints' button"), "waypoints off: there is Clear and no other button");
    Picture(L"6d-waypoints-off.png");
    Check(ClickLogged("ui: map: button 'Clear'"), "waypoints off: Clear is pressed");
    RenderFrames(6);
    Check(CloseOverlayWithEscape(1), "waypoints off: Esc closes the overlay");
    Check(g_fake->calls == 0 && g_liveModuleLookups == 0 && g_liveFunctionLookups == 0, "waypoints off: the game was not looked at (%d calls, %d and %d lookups)", g_fake->calls, g_liveModuleLookups,
          g_liveFunctionLookups);
    Check(LogHas("waypoints off, "), "waypoints off: the line of settings says so");
}
