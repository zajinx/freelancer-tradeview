// Overlay test: a page that needs a higher level of the ship's computer than is aboard; then that is bought, then sold.
// Included by host.cpp inside its unnamed namespace, after the helpers; RunTest calls it in place of everything that comes
// after the overlay is up for the first time.
//
// The run's game data knows two of the six levels (tests\fixtures\modules\some), Mk1 with the Log and Mk3 with the Map. The
// save it begins with has Mk1 fitted; the next one has Mk3 in the hold as well; in the last that is sold again.
bool WaitForMore(const char* line, int than)
{
    const ULONGLONG started = GetTickCount64();
    while (LogCount(line) <= than && GetTickCount64() - started < 15000)
        RenderFrame();
    RenderFrames(4);
    return LogCount(line) > than;
}

int RunLockedTest(const Run& run)
{
    g_script.dx = 0;
    g_script.dy = 0;
    g_pointerX = static_cast<float>(g_width / 2);  // where the window's own pointer begins, whatever the screen's size
    g_pointerY = static_cast<float>(g_height / 2);
    const char* const drawn = "ui: map: laid out ";
    const char* const missing = "ui: locked: Map: ";
    Check(WaitForLogSeconds("data: modules (auto): ", 20) && LogLastLine("data: modules (auto): ") == "this install has: Mk1, Mk3; aboard: Mk1; pages off for want of: Mk3",
          "locked: the game's data has two levels and the save one of them (%s)", LogLastLine("data: modules (auto): ").c_str());
    Check(OpenOverlay(1), "locked: F11 opens the overlay");
    RenderFrames(4);

    float x = 0, y = 0;
    Check(LogLastPoint("ui: tab 'Map' centre at ", &x, &y), "locked: the Map keeps its place in the bar");
    MovePointerTo(x, y);
    WaitForLogSeconds("ui: tab 'Map': its name is shown at the pointer, and what it needs", 3);
    RenderFrames(3);
    Image shot;
    Capture(&shot);
    SavePng(shot, L"8-locked-tab.png");
    Check(LogHas("ui: tab 'Map': its name is shown at the pointer, and what it needs"), "locked: and says at the pointer what it needs");
    const bool there = ClickLogged("ui: tab 'Map'") && WaitForMore(missing, 0);
    Check(there && LogLastLine(missing) == "'Alpha Computer Mk3', price 6000, sold at 1 bases that are known; aboard: Mk1; newest save read: yes",
          "locked: its page says what is missing (%s)", LogLastLine(missing).c_str());
    Check(LogLastLine("ui: locked: seller 1: ") == "Planet Alpha, 1 jumps, 6000", "locked: and where the pilot can buy it (%s)", LogLastLine("ui: locked: seller 1: ").c_str());
    Check(!LogHas(drawn), "locked: no map is drawn");
    MovePointerTo(static_cast<float>(g_width / 2), static_cast<float>(InsideTheWindow().top + 6));
    RenderFrames(3);
    Capture(&shot);
    SavePng(shot, L"8-locked-page.png");
    Check(ClickLogged("ui: locked: seller 'Planet Alpha'") && LogLastWord("ui: showing tab '", '\'') == "Stations", "locked: a press on that base brings up its page");

    // A page that is on leads to the one that says what is missing, and leaves the map alone.
    Check(ClickLogged("ui: tab 'Trade Routes'"), "locked: Trade Routes needs no computer here, as nobody sells Mk2");
    RenderFrames(4);
    Check(ClickLogged("ui: 'Skip hostile bases' box"), "locked: the only route there is leads to a hostile base");
    RenderFrames(4);
    Check(ClickLogged("ui: route row 1"), "locked: a route is picked");
    RenderFrames(4);
    Check(ClickLogged("ui: route button 'map'") && LogLastWord("ui: showing tab '", '\'') == "Map" && !LogHas(drawn), "locked: 'Show on map' brings up the page that says what is missing");
    RenderFrames(4);

    // Bought: with the next save the Map is there, in the tab that is up, with the route that is still picked.
    Check(GameSaves(run, MadeUpSave(run, L"modules\\2-nav-in-the-hold.fl")) && WaitForMore(drawn, 0), "locked: with Mk3 in the hold the Map is there, and nothing was clicked");
    Check(LogLastLine("data: modules (auto): ").find("aboard: Mk1, Mk3; pages off for want of: none") != std::string::npos, "locked: the save has both (%s)",
          LogLastLine("data: modules (auto): ").c_str());
    RenderFrames(4);
    Check(LogHas("ui: map: route: "), "locked: and it has the way of the route that was picked (%s)", LogLastLine("ui: map: route: ").c_str());
    Capture(&shot);
    SavePng(shot, L"8-bought.png");

    // Sold.
    const int maps = LogCount(drawn), pages = LogCount(missing);
    Check(GameSaves(run, MadeUpSave(run, L"modules\\3-nav-sold-again.fl")) && WaitForMore(missing, pages), "locked: once it is sold the page says so again");
    Check(LogLastLine("ui: locked: seller 1: ") == "Planet Alpha, 0 jumps, 6000" && LogLastLine("ui: locked: seller 2: ").find("Delta Base, ") == 0,
          "locked: with the bases found since then, nearest first (%s; %s)", LogLastLine("ui: locked: seller 1: ").c_str(), LogLastLine("ui: locked: seller 2: ").c_str());
    RenderFrames(4);
    Check(LogCount(drawn) == maps, "locked: and no map is drawn any more");
    Capture(&shot);
    SavePng(shot, L"8-sold.png");

    // The next save is cut short as it is written. What is known stays, and the page says as of when it is; the Log stays on.
    const int said = LogCount("data: modules (auto): "), before = LogCount(missing);
    Check(CopyBytes(MadeUpSave(run, L"damaged\\cut-before-the-lists.fl"), run.saveTo) && DateBack(run.saveTo, 1100) && WaitForMore("data: modules (auto): ", said) && WaitForMore(missing, before),
          "locked: a save that cannot be read is noticed");
    Check(LogLastLine("data: modules (auto): ") == "this install has: Mk1, Mk3; aboard: Mk1; pages off for want of: Mk3; as of an older save, as the newest cannot be read",
          "locked: and nothing opens or shuts for it (%s)", LogLastLine("data: modules (auto): ").c_str());
    Check(LogLastLine(missing) == "'Alpha Computer Mk3', price 6000, sold at 2 bases that are known; aboard: Mk1; newest save read: no", "locked: the page goes by the older one (%s)",
          LogLastLine(missing).c_str());
    RenderFrames(4);
    Capture(&shot);
    SavePng(shot, L"8-older.png");
    Check(ClickLogged("ui: tab 'Log'") && WaitForLogSeconds("ui: log: ", 15) && !LogHas("ui: locked: Log: "), "locked: the Log, which Mk1 has, was never locked");

    Check(CloseOverlayWithEscape(1), "locked: Esc closes the overlay");
    CheckStateSoFar("locked");
    Check(!LogHas("fault 0x") && !LogHas("imgui assertion failed") && !LogHas("stays off"), "log: no fault, no assertion, nothing switched off");
    ReleaseSceneResources();
    ULONG left = g_device->Release();
    g_device = nullptr;
    Check(left == 0, "locked: the device's reference count reaches zero (left %lu)", left);
    left = g_d3d->Release();
    g_d3d = nullptr;
    Check(left == 0, "locked: the Direct3D object's reference count reaches zero (left %lu)", left);
    if (g_mouse != nullptr) {
        g_mouse->Unacquire();
        g_mouse->Release();
    }
    if (g_directInput != nullptr)
        g_directInput->Release();
    return g_failures;
}