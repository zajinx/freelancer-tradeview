// Checks of the window as a whole: where the plugin keeps its log, the line at its top, and the bar with the
// tabs' names.
// Part of host.cpp.
#pragma once

// The tabs in the order they stand in. (The test's ini asks for the Diagnostics tab.)
const char* const kTabsInOrder[] = {"Trade Routes", "Stations", "Items", "Map", "Reputation", "Black Market", "Log", "Market", "Diagnostics"};

// The plugin writes its files under %LOCALAPPDATA%\TradeView. For a test that has to be a folder of the
// run's own, beside the one this program is in: the real one is the player's. Looked at before the plugin
// is loaded, and without it the plugin is not loaded at all. What an earlier run left there goes, so
// that every line found in the log later was written by this one.
bool CheckLogFolder(const std::wstring& exeFolder)
{
    const std::wstring own = exeFolder.substr(0, exeFolder.find_last_of(L'\\')) + L"\\appdata\\TradeView\\TradeView.log";
    const std::wstring log = LogPath();
    if (!Check(_wcsicmp(log.c_str(), own.c_str()) == 0, "folders: the plugin's log of this run lies inside the run's own folder (%ls)", log.c_str()))
        return false;
    DeleteFileW(log.c_str());
    ReadLog();  // which forgets what was in that one
    return Check(GetFileAttributesW(log.c_str()) == INVALID_FILE_ATTRIBUTES, "folders: and nothing is left there of an earlier run");
}

// The tab that is up, as the plugin said last.
std::string TabThatIsUp()
{
    return LogLastWord("ui: showing tab '", '\'');
}

// Puts the pointer on the window's title, away from the tabs.
void LeaveTheTabs()
{
    MovePointerTo(static_cast<float>(InsideTheWindow().left + 60), static_cast<float>(InsideTheWindow().top + 6));
    RenderFrames(3);
}

// The line at the top of the window as it is now: what it says at its left and at its right, and where.
struct HeadSaid {
    std::string left, right;
    float x = 0.0f, y = 0.0f, leftEnd = 0.0f, rightFrom = 0.0f, rightEnd = 0.0f;
    bool cut = false;   // the left part did not fit and ends in dots
    bool read = false;  // the plugin said all of that
};
HeadSaid HeadSays()
{
    HeadSaid head;
    const std::string said = LogLastWord("ui: head: '", '\r');
    const size_t place = said.find("' at "), right = said.find(": '", place), end = said.rfind('\'');
    if (place == std::string::npos || right == std::string::npos || end < right + 3)
        return head;
    head.left = said.substr(0, place);
    head.right = said.substr(right + 3, end - right - 3);
    head.cut = said.find("; cut", end) != std::string::npos;
    head.read = sscanf(said.c_str() + place, "' at %f, %f to %f; at the right, from %f to %f", &head.x, &head.y, &head.leftEnd, &head.rightFrom, &head.rightEnd) == 5;
    return head;
}

// Two things in one line: who is flying and, at its other end, how far the pages reach. The tabs begin right
// under it. `wide`: the window has room for both in full.
void CheckHeadLine(const Run& run)
{
    LeaveTheTabs();
    const HeadSaid head = HeadSays();
    if (!Check(head.read, "head: the plugin said what the line at the top says (%s)", LogLastWord("ui: head: ", '\r').c_str()))
        return;
    const bool ownSaves = !run.saveFrom.empty();
    const float scale = std::max(1.0f, static_cast<float>(g_height) / 1080.0f);
    Check(run.miniData && ownSaves ? head.left == "Trent  \xC2\xB7  level 5  \xC2\xB7  25,800 credits  \xC2\xB7  Test Fighter, hold 35  \xC2\xB7  docked at Planet Alpha, Alpha"
                                   : head.left.find("  \xC2\xB7  level ") != std::string::npos,
          "head: at its left it says who is flying (%s)", head.left.c_str());
    const std::string reach = run.everything ? "every base and system" : run.miniData && ownSaves ? "4 bases in 4 systems  \xC2\xB7  save " : "  \xC2\xB7  save ";
    Check(head.right.find(reach) != std::string::npos, "head: and at its right how far the pages reach (%s)", head.right.c_str());
    Check(!head.cut && head.leftEnd + 12.0f <= head.rightFrom && head.rightFrom < head.rightEnd && head.rightEnd <= static_cast<float>(InsideTheWindow().right) + 4.0f,
          "head: the two stand clear of each other (%.0f to %.0f, %.0f to %.0f)", head.x, head.leftEnd, head.rightFrom, head.rightEnd);
    float x = 0.0f, tabs = 0.0f;
    const bool placed = LogLastPoint("ui: tab 'Trade Routes' centre at ", &x, &tabs);
    Check(placed && tabs > head.y && tabs - head.y <= 34.0f * scale,
          "head: it is one line: the middle of the tabs is %.0f pixels below its own", tabs - head.y);
    Image shot;
    Capture(&shot);
    const float tall = 18.0f * scale;
    const int left = PixelsOf(shot, (head.x + head.leftEnd) * 0.5f, head.y, head.leftEnd - head.x, tall, 0x87C3E0);
    const int right = PixelsOf(shot, (head.rightFrom + head.rightEnd) * 0.5f, head.y, head.rightEnd - head.rightFrom, tall, 0x6C9AB4);
    Check(left > 60 && right > 40, "head: both are there, the right one in the dim colour (%d and %d pixels)", left, right);

    // In full at the pointer, and nothing in it that is not known.
    const int before = LogCount("ui: head: at the pointer: ");
    MovePointerTo(static_cast<float>(static_cast<int>((head.leftEnd + head.rightFrom) * 0.5f)), head.y);
    for (const ULONGLONG started = GetTickCount64(); LogCount("ui: head: at the pointer: ") == before && GetTickCount64() - started < 1500;)
        RenderFrame();
    RenderFrames(2);
    const std::string more = LogLastWord("ui: head: at the pointer: ", '\r');
    Check(LogCount("ui: head: at the pointer: ") == before + 1 && more.find("changes when the game writes one") != std::string::npos &&
              more.find(run.everything ? "Showing every base and system, visited or not." : "Only where you have been: ") != std::string::npos &&
              more.find("on landing") == std::string::npos,
          "head: the pointer resting anywhere on it brings the rest (%s)", more.c_str());
    Capture(&shot);
    SavePng(shot, L"7-head-at-pointer.png");
    LeaveTheTabs();
}

// What the plugin said last about its tab bar: every tab is in it in full, each with its name or, where
// that is too much, none of them, and the name of the one that is up beside them.
void CheckTabsFit(const char* where)
{
    const std::string said = LogLastWord("ui: tab bar: ", '\r');
    int tabs = 0, taken = 0, room = 0, around = 0;
    const bool read = sscanf(said.c_str(), "%d tabs take %d of %d pixels, %d around each ", &tabs, &taken, &room, &around) == 4;
    const bool named = said.find("; every name shown") != std::string::npos || said.find("; no name shown, '" + TabThatIsUp() + "' beside them") != std::string::npos;
    Check(read && tabs == static_cast<int>(std::size(kTabsInOrder)) && taken <= room && around >= 3 && named, "tabs: %s all of them fit beside each other (%s)", where,
          said.c_str());
}

// Where the middle of each tab is, as the plugin said last.
std::string TabPlaces()
{
    std::string places;
    for (const char* const tab : kTabsInOrder) {
        float x = 0.0f, y = 0.0f;
        LogLastPoint((std::string("ui: tab '") + tab + "' centre at ").c_str(), &x, &y);
        places += std::to_string(static_cast<int>(x)) + " ";
    }
    return places;
}

// Where a tab's icon was drawn last: its top left corner and its side.
bool IconBox(const char* tab, int* x, int* y, int* side)
{
    return sscanf(LogLastWord((std::string("ui: tab '") + tab + "' centre at ").c_str(), '\r').c_str(), "%*f, %*f; icon %d at %d, %d", side, x, y) == 3;
}

// The tabs whose icons are not on the picture, in the colour of the tab's name. The pointer has to be elsewhere.
std::string TabsWithoutIcon(const Image& shot)
{
    std::string missing;
    for (const char* const tab : kTabsInOrder) {
        int left = 0, top = 0, side = 0, inked = 0;
        const DWORD colour = TabThatIsUp() == tab ? 0xF5EA52 : 0x87C3E0;
        if (IconBox(tab, &left, &top, &side))
            for (int y = top; y < top + side; ++y)
                for (int x = left; x < left + side; ++x)
                    inked += PixelIs(shot, static_cast<float>(x), static_cast<float>(y), colour);
        if (side < 12 || inked * 20 < side * side)
            missing += std::string(missing.empty() ? "" : ", ") + tab;
    }
    return missing;
}

// Presses every tab where it is now; those that did not come up. `moving`: those with which up the tabs were not
// where they had been before the first press.
std::string TabsThatStayDown(std::string* moving = nullptr)
{
    const std::string places = TabPlaces();
    std::string stayed;
    for (const char* const tab : kTabsInOrder) {
        if (!ClickLogged((std::string("ui: tab '") + tab + "'").c_str()) || TabThatIsUp() != tab)
            stayed += std::string(stayed.empty() ? "" : ", ") + tab;
        if (moving != nullptr && TabPlaces() != places)
            *moving += std::string(moving->empty() ? "" : ", ") + tab;
    }
    return stayed;
}

// Rests the pointer on a tab. True if its name then comes up beside the pointer.
bool NameAtThePointer(const char* tab)
{
    const std::string says = std::string("ui: tab '") + tab + "': its name is shown at the pointer";
    const int before = LogCount(says.c_str());
    float x = 0.0f, y = 0.0f;
    if (!LogLastPoint((std::string("ui: tab '") + tab + "' centre at ").c_str(), &x, &y))
        return false;
    MovePointerTo(x, y);
    for (const ULONGLONG started = GetTickCount64(); LogCount(says.c_str()) == before && GetTickCount64() - started < 600;)
        RenderFrame();
    RenderFrames(2);
    return LogCount(says.c_str()) == before + 1;
}

// A picture of the bar alone, with what comes up below it.
void SaveTabBar(const Image& shot, const wchar_t* name)
{
    float x = 0.0f, y = 0.0f;
    if (shot.pixels.empty() || !LogLastPoint("ui: tab 'Trade Routes' centre at ", &x, &y))
        return;
    const RECT window = InsideTheWindow();
    Image bar;
    const int top = std::max(0, static_cast<int>(y) - 24), left = std::max(0, static_cast<int>(window.left) - 4);
    bar.width = std::min(shot.width, static_cast<int>(window.right) + 4) - left;
    bar.height = std::min(shot.height - top, 80);
    for (int row = 0; row < bar.height; ++row)
        for (int column = 0; column < bar.width; ++column)
            bar.pixels.push_back(shot.At(left + column, top + row));
    SavePng(bar, name);
}

// Drags whatever is at the first point to the second.
void Drag(float fromX, float fromY, float toX, float toY)
{
    MovePointerTo(fromX, fromY);
    g_script.button0 = true;
    RenderFrames(3);
    MovePointerTo(toX, toY);
    g_script.button0 = false;
    RenderFrames(4);
}

// Drags the window's lower right corner that far to the left.
void DragCorner(float by)
{
    const RECT inside = InsideTheWindow();
    static float right = static_cast<float>(inside.right);  // as it was laid out; the drags are added up here
    const float y = static_cast<float>(inside.bottom);
    Drag(right - 1.0f, y - 1.0f, right - 1.0f - by, y - 1.0f);
    right -= by;
}

// A player can drag the window narrower than any screen makes it. The tabs then move closer together
// before they lose their names, and after that none has one: the name of the one that is up is written beside
// them, and each shows its own when the pointer rests on it. So none of them moves when another comes up. The
// window is put back as it was, with the same tab up. On a screen of 800x600 nine tabs are that close from the
// start, which is a matter of looks: every name is still there.
void CheckNarrowWindow()
{
    int tabs = 0, taken = 0, room = 0, around = 0;
    const std::string usual = LogLastWord("ui: tab bar: ", '\r'), up = TabThatIsUp();
    if (!Check(sscanf(usual.c_str(), "%d tabs take %d of %d pixels, %d around each name", &tabs, &taken, &room, &around) == 4 && around == (g_width >= 1920 ? 6 : 4) &&
                   usual.find("; every name shown") != std::string::npos,
               "tabs: in a window of the usual size every tab has its name, with the room that goes with the screen (%s)", usual.c_str()))
        return;
    const int spaces = 2 * tabs + tabs - 1, closer = taken - spaces * around + spaces * 4 + 6;  // room for 4 around each
    DragCorner(static_cast<float>(room - closer));
    CheckTabsFit("in a window dragged narrower than that");
    Check(LogLastWord("ui: tab bar: ", '\r').find(" pixels, 4 around each name; every name shown") != std::string::npos,
          "tabs: they have moved closer together for it, and each has kept its name (%s)", LogLastWord("ui: tab bar: ", '\r').c_str());
    LeaveTheTabs();
    Image shot;
    Capture(&shot);
    SavePng(shot, L"3-narrow-window.png");

    const int narrow = 532;  // what a 640x480 screen leaves the bar
    DragCorner(static_cast<float>(closer - narrow));
    CheckTabsFit("in a window as narrow as a 640x480 screen makes it");
    Check(LogLastWord("ui: tab bar: ", '\r').find(" of 532 pixels, 6 around each icon; no name shown, '" + up + "' beside them") != std::string::npos,
          "tabs: there none has its name, and that of the one that is up is beside them (%s)", LogLastWord("ui: tab bar: ", '\r').c_str());
    const HeadSaid head = HeadSays();
    Check(head.read && !head.left.empty() && (head.right.empty() || (!head.cut && head.leftEnd + 12.0f <= head.rightFrom)),
          "head: in a narrow window it says less at its right, and nothing overlaps ('%s'%s, '%s')", head.left.c_str(), head.cut ? " (cut)" : "", head.right.c_str());
    // Looked at with each of them up: the last one pressed is the one that was up before.
    std::string moving;
    const std::string places = TabPlaces(), stayed = TabsThatStayDown(&moving);
    Check(stayed.empty(), "tabs: narrow: each of the nine comes up when it is pressed%s%s", stayed.empty() ? "" : "; not so: ", stayed.c_str());
    Check(moving.empty(), "tabs: narrow: and none of them moves, whichever is up (they are at %s)%s%s", places.c_str(), moving.empty() ? "" : "; not so with: ", moving.c_str());
    Check(ClickLogged("ui: tab 'Reputation'") && TabThatIsUp() == "Reputation", "tabs: narrow: Reputation, from the middle of the bar, is brought up to look at");
    CheckTabsFit("with a tab in the middle up");
    LeaveTheTabs();
    Capture(&shot);
    const std::string missing = TabsWithoutIcon(shot);
    Check(missing.empty(), "tabs: narrow: every tab's icon is there, in the colour of its tab%s%s", missing.empty() ? "" : "; not so: ", missing.c_str());
    float left = 0.0f, top = 0.0f, wide = 0.0f, tall = 0.0f;
    const bool beside = sscanf(LogLastWord("ui: tab bar: ", '\r').c_str(), "%*[^']'Reputation' beside them at %f, %f, %f x %f", &left, &top, &wide, &tall) == 4;
    const int written = beside ? PixelsOf(shot, left + wide * 0.5f, top + tall * 0.5f, wide, tall, 0xF5EA52) : 0;
    Check(written > 12, "tabs: narrow: the name of the page is written beside them, in the colour of its tab (%d pixels)", written);
    SaveTabBar(shot, L"3-tab-bar-narrow.png");
    std::string silent;
    for (const char* const tab : kTabsInOrder)
        if (!NameAtThePointer(tab))
            silent += std::string(silent.empty() ? "" : ", ") + tab;
    Check(silent.empty(), "tabs: narrow: the pointer resting on a tab brings its name up%s%s", silent.empty() ? "" : "; not so: ", silent.c_str());
    NameAtThePointer("Map");
    Capture(&shot);
    SaveTabBar(shot, L"3-tab-bar-name-at-pointer.png");

    Check(ClickLogged(("ui: tab '" + up + "'").c_str()) && TabThatIsUp() == up, "tabs: narrow: back to %s", up.c_str());
    // That is as narrow as it gets, and it stays 300 pixels high: anything less and the name of the page, or what a
    // page has to say above its rows, would be nowhere. (What a bar does in less room than that: test_tab_icons.cpp.)
    const RECT inside = InsideTheWindow();
    const float corner = static_cast<float>(inside.left + narrow) + 9.0f, upper = static_cast<float>(inside.top) - 4.0f, least = 300.0f;
    Drag(corner, static_cast<float>(inside.bottom) - 1.0f, static_cast<float>(inside.left) + 90.0f, upper + 60.0f);
    LeaveTheTabs();
    Capture(&shot);
    SavePng(shot, L"3-smallest-window.png");
    Check(LogLastWord("ui: tab bar: ", '\r').find("9 tabs take ") == 0 && LogLastWord("ui: tab bar: ", '\r').find(" pixels, 6 around each icon; ") != std::string::npos &&
              LogLastWord("ui: tab bar: ", '\r').find("'" + up + "' beside them") != std::string::npos && HeadSays().read && !HeadSays().left.empty(),
          "smallest window: its corner dragged far up and to the left, the bar still has every icon and the name of the page (%s)", LogLastWord("ui: tab bar: ", '\r').c_str());
    const float edge = static_cast<float>(inside.left) + 2.0f;
    const auto window = [&](float y) { return ChannelDiff(PixelAt(shot, edge, y), kBackground & 0xFFFFFF) > 20; };
    Check(window(upper + least - 8.0f) && !window(upper + least + 8.0f), "smallest window: it is 300 pixels high (0x%06lX above that line, 0x%06lX below)", PixelAt(shot, edge, upper + least - 8.0f),
          PixelAt(shot, edge, upper + least + 8.0f));
    Drag(corner, upper + least - 5.0f, corner, static_cast<float>(inside.bottom) - 1.0f);
    DragCorner(static_cast<float>(narrow - room));
    Check(LogLastWord("ui: tab bar: ", '\r').find(" of " + std::to_string(room) + " pixels, " + std::to_string(around) + " around each name; every name shown") != std::string::npos,
          "tabs: and every name is back when the window is as wide as before (%s)", LogLastWord("ui: tab bar: ", '\r').c_str());
}

// The bar on the screen as it is now: every tab is there, from left to right, on one line, with its icon
// and its name, and each comes up when it is pressed.
void CheckTabBar()
{
    float before = 0.0f, line = 0.0f;
    std::string wrong;
    for (const char* const name : kTabsInOrder) {
        float x = 0.0f, y = 0.0f;
        if (!LogLastPoint((std::string("ui: tab '") + name + "' centre at ").c_str(), &x, &y) || x <= before || (line != 0.0f && y != line) ||
            x > static_cast<float>(InsideTheWindow().right)) {
            wrong = name;
            break;
        }
        before = x;
        line = y;
    }
    Check(wrong.empty(), "tabs: all nine stand in their order, Trade Routes to Diagnostics%s%s", wrong.empty() ? "" : "; out of place: ", wrong.c_str());
    CheckTabsFit("in this window");
    Check(LogLastWord("ui: tab bar: ", '\r').find("; every name shown") != std::string::npos, "tabs: at %dx%d each has its icon and its name", g_width, g_height);
    const std::string stayed = TabsThatStayDown();
    Check(stayed.empty(), "tabs: each of the nine comes up when it is pressed%s%s", stayed.empty() ? "" : "; not so: ", stayed.c_str());
    Check(ClickLogged("ui: tab 'Map'") && TabThatIsUp() == "Map", "tabs: the Map is brought up to look at the bar");
    Check(!NameAtThePointer("Items"), "tabs: a tab that has its name does not say it again at the pointer");
    LeaveTheTabs();
    Image shot;
    Capture(&shot);
    const std::string missing = TabsWithoutIcon(shot);
    Check(missing.empty(), "tabs: every tab's icon is there, in the colour of its tab%s%s", missing.empty() ? "" : "; not so: ", missing.c_str());
    SaveTabBar(shot, L"7-tab-bar.png");
}
