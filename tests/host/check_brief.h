// The short walk (--brief 1), for the runs that are about one thing and not about what stands on the pages: a program folder
// Windows has not seen before, data that arrives late, the look with its settings turned off, a screen of another size. In place of
// WalkTheTabs: Round trip is turned on and off, a route is picked, every tab is brought up once and has something on it, and the
// game saves once. All that RunTest does before and after that is the same as in the whole walk: settings, input, closing, Reset, a
// second device.
//
// Included by host.cpp inside its unnamed namespace, after the other checks.
#pragma once

// What a page writes down once it has something to show; the number in it, where there is one, may not be 0.
struct PageOf { const char* tab; const char* says; bool counted; };
const PageOf kPages[] = {
    {"Stations", "ui: stations: ", true},          {"Items", "ui: items: ", true},      {"Map", "ui: map: laid out ", true},
    {"Reputation", "ui: reputation: list: ", true}, {"Black Market", "ui: black market: shows ", false}, {"Log", "ui: log: flights: ", true},
    {"Market", "ui: market: ", false},
    {"Trade Routes", "ui: trade routes: ", true},
};

// With the data held back: every tab comes up and none has anything yet. The one the window opens on is the last, and stays.
void CheckTabsBeforeTheData()
{
    std::string stayed, early;
    for (const PageOf& page : kPages) {
        if (!ClickLogged((std::string("ui: tab '") + page.tab + "'").c_str()) || TabThatIsUp() != page.tab)
            stayed += std::string(stayed.empty() ? "" : ", ") + page.tab;
        RenderFrames(2);
        if (LogHas(page.says))
            early += std::string(early.empty() ? "" : ", ") + page.tab;
    }
    Check(stayed.empty() && !LogHas("data: index ready"), "late data: every tab comes up before there is anything to show%s%s", stayed.empty() ? "" : "; not so: ", stayed.c_str());
    Check(early.empty(), "late data: and none of them shows what is not there yet%s%s", early.empty() ? "" : "; not so: ", early.c_str());
}

// Brings a tab up. Whether it then has something on it: what it writes down, and as pixels, against the page before it.
void LookAtThePage(const PageOf& page, int number, Image* before)
{
    const size_t from = LogEnd();
    const bool came = ClickLogged((std::string("ui: tab '") + page.tab + "'").c_str()) && TabThatIsUp() == page.tab;
    // By the clock: some of it is read in the background only when it is asked for.
    for (const ULONGLONG started = GetTickCount64(); !LogHasSince(from, page.says) && GetTickCount64() - started < 5000;)
        RenderFrame();
    RenderFrames(3);
    MovePointerTo(static_cast<float>(g_width / 2), static_cast<float>(InsideTheWindow().top + 6));
    RenderFrames(3);
    Image shot;
    Capture(&shot);
    SavePng(shot, (L"8-" + std::to_wstring(number) + L".png").c_str());
    // What is below the tabs; their bar is about 80 pixels down at scale 1.
    RECT below = InsideTheWindow();
    below.top += static_cast<LONG>(80.0f * std::max(1.0f, static_cast<float>(g_height) / 1080.0f));
    const int changed = CountDifferent(*before, shot, below, 40);
    const std::string said = LogLastLine(page.says);
    Check(came && LogHasSince(from, page.says) && (!page.counted || atoi(said.c_str()) > 0) && changed > 1000, "brief: %s comes up and has something on it (%s; %d pixels are others than before)",
          page.tab, said.c_str(), changed);
    *before = shot;
}

void WalkBriefly(const Run& run)
{
    CheckTheDataArrives(run);
    OpenOnTheRoutes(run);
    const int routes = LogLastNumber("ui: trade routes: ");
    Check(run.miniData ? routes == (run.everything ? 2 : 1) : routes > 0, "trade routes: the table is filled (%d routes)", routes);
    Check(WaitForLogSeconds("data: icons: ", 15) && WaitForLog("ui: first route's picture (", 30), "icons: the first route is drawn with its good's picture");
    CheckTheColumns("trade routes");
    // The widest table there is. With the whole of a real install in a small window this is where names are cut.
    const bool trips = ClickRoutes("ui: 'Round trip' box") && LogLastLine("ui: trade routes: ").find(" round trips (hold") != std::string::npos;
    Check(trips, "brief: Round trip fills the table with round trips (%d)", LogLastNumber("ui: trade routes: "));
    RenderFrames(3);
    CheckTheColumns("round trips");
    Check(ClickRoutes("ui: 'Round trip' box") && LogLastNumber("ui: trade routes: ") == routes, "brief: and the single routes are back (%d)", routes);
    const size_t before = LogEnd();
    const bool picked = ClickRoutes("ui: route row 1") && LogHasSince(before, "ui: route picked: ");
    Check(picked, "brief: a route can be picked (%s)", LogLastLine("ui: route picked: ").c_str());
    Image shot;
    Capture(&shot);
    SavePng(shot, L"8-0.png");

    int number = 0;
    for (const PageOf& page : kPages) {
        if (strcmp(page.tab, "Trade Routes") == 0)
            continue;
        LookAtThePage(page, ++number, &shot);
        if (strcmp(page.tab, "Stations") == 0) {
            CheckNoNameIsCut("stations: ships", "ui: ships");
            CheckNoNameIsCut("stations: equipment", "ui: equipment");
        }
    }
    CheckTabsFit("brief:");

    // The game saves, with the last of them on screen: what can only be followed if the folder is watched.
    if (!run.saveFrom.empty())
        Check(GameSaves(run, run.saveFrom) && LogHas("data: visited: 4 systems, 4 bases, 1 jump holes (AutoSave.fl"), "brief: the newer save game is picked up while the window is open");
    CheckPilotAndSounds(run);
    if (run.remember)
        CheckDatabase(run);
    CheckKeysTheGameTakes();
    CheckKeysStayInTheBox();

    Check(ClickLogged("ui: tab 'Diagnostics'") && WaitForLog("ui: showing tab 'Diagnostics'", 10), "tabs: a click brings up Diagnostics");
    RenderFrames(4);
}
