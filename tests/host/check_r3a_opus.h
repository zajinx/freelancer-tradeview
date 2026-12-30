// Checks that came out of the review of what runs inside the game's process: keys held longer than a tap, the
// end of the program asked for at the worst moment, faults outside the drawing, the log's size, and the window
// after a change of resolution. Included by host.cpp inside its unnamed namespace, after the helpers.
#pragma once

void PostKeyDown(UINT key, bool repeated = false)
{
    BYTE none[256] = {};
    SetKeyboardState(none);
    const LPARAM scan = static_cast<LPARAM>(MapVirtualKeyA(key, MAPVK_VK_TO_VSC)) << 16;
    PostMessageA(g_window, WM_KEYDOWN, key, scan | 1 | (repeated ? 1L << 30 : 0));
}

void PostKeyUp(UINT key)
{
    const LPARAM scan = static_cast<LPARAM>(MapVirtualKeyA(key, MAPVK_VK_TO_VSC)) << 16;
    PostMessageA(g_window, WM_KEYUP, key, scan | 1 | static_cast<LPARAM>(0xC0000000u));
}

// --- settings ---------------------------------------------------------------------------------------------

// What the plugin made of its ini: one line of the log has every setting with the value in force, and another what
// was not understood. (-Live off and -Live other write such values: see run-host-test.ps1.)
void CheckSettings(const Run& run)
{
    const std::string line = LogLastLine("TradeView.ini read; ");
    std::string missing;
    for (const char* const name : {"show", "hotkey", "ui_scale", "font", "fade_ms", "sounds", "sound_volume", "remember", "economy", "economy_strength", "modules", "mouse_speed", "mouse", "log_level", "diagnostics", "diagnostics_tab", "live"})
        if ((", " + line).find(std::string(", ") + name + " ") == std::string::npos)
            missing += std::string(" ") + name;
    Check(missing.empty(), "settings: the log's line has every one with the value in force%s%s", missing.empty() ? "" : "; not there:", missing.c_str());
    Check(line.find(run.remember ? ", remember on," : ", remember off,") != std::string::npos, "settings: 'remember = %s ; and a note' is %s", run.remember ? "on" : "off", run.remember ? "on" : "off");
    if (run.live == "off")
        Check(LogHas("settings: not understood, and left as they ship: hotkey = 27, mouse_speed = 1,5, show = everything, sounds = hush, mouse = windows\r") &&
                  line.find("hotkey 122,") != std::string::npos && line.find("sounds game,") != std::string::npos && line.find("mouse_speed 1.00, mouse auto,") != std::string::npos,
              "settings: Esc as the hotkey, a number that is none and words nobody knows are not taken, and the log names them all");
    else if (run.live == "other")
        Check(LogHas("settings: not understood, and left as they ship: live = on\r") && line.find("hotkey 84,") != std::string::npos && line.find("live off") != std::string::npos,
              "settings: 'live = on' is not taken for the probe, and the log says so");
    else
        Check(!LogHas("settings: not understood") && line.find(run.everything ? "show all," : "show visited,") == 0 &&
                  line.find(run.live.empty() || run.live == "prices" || run.live == "preview" || run.live == "economy" || run.live == "failing" || run.live.find("waypoints") == 0 ? ", live off" : ", live probe") != std::string::npos,
              "settings: the rest is understood, notes and all");
}

// --- keys -------------------------------------------------------------------------------------------------

// The key that closes the window, held a moment longer than a tap. Windows then repeats the press (bit 30 of
// lParam says so) until the key is let go. Called with the overlay closed and `opens` openings behind it.
void HoldEscapeWhileItCloses(int opens)
{
    Check(OpenOverlay(opens + 1), "held Esc: the hotkey opens the overlay");
    const int downs = g_keyDowns[VK_ESCAPE], characters = g_chars[VK_ESCAPE], ups = g_keyUps[VK_ESCAPE];
    PostKeyDown(VK_ESCAPE);
    RenderFrames(3);
    for (int i = 0; i < 4; ++i) {
        PostKeyDown(VK_ESCAPE, true);
        RenderFrames(1);
    }
    PostKeyUp(VK_ESCAPE);
    RenderFrames(3);
    Check(LogCount("] overlay closed\r") == opens + 1, "held Esc: it closes the overlay once");
    Check(g_keyDowns[VK_ESCAPE] == downs, "held Esc: none of its repeats reaches the game (%d did)", g_keyDowns[VK_ESCAPE] - downs);
    Check(g_chars[VK_ESCAPE] == characters, "held Esc: nor the characters made of them (%d did)", g_chars[VK_ESCAPE] - characters);
    Check(g_keyUps[VK_ESCAPE] == ups, "held Esc: nor its release, since the game never saw it go down (%d did)", g_keyUps[VK_ESCAPE] - ups);

    // The next Esc is the game's again, all of it: down, two repeats, the characters of the three, and up.
    PostKeyDown(VK_ESCAPE);
    PostKeyDown(VK_ESCAPE, true);
    PostKeyDown(VK_ESCAPE, true);
    PostKeyUp(VK_ESCAPE);
    RenderFrames(2);
    Check(g_keyDowns[VK_ESCAPE] == downs + 3 && g_chars[VK_ESCAPE] == characters + 3 && g_keyUps[VK_ESCAPE] == ups + 1,
          "held Esc: the next one, with the window closed, is the game's (down %d, characters %d, up %d)", g_keyDowns[VK_ESCAPE] - downs, g_chars[VK_ESCAPE] - characters, g_keyUps[VK_ESCAPE] - ups);
    Check(LogCount("] overlay opened\r") == opens + 1 && LogCount("] overlay closed\r") == opens + 1, "held Esc: and the window has nothing to do with it");
}

// Keys that are down when the window opens or closes. One opening, as above.
void HoldKeysAcrossTheWindow(int opens)
{
    const auto seen = [](UINT key) { return std::to_string(g_keyDowns[key]) + "/" + std::to_string(g_keyUps[key]); };
    PostKeyDown('G');  // the game sees these two go down...
    PostKeyDown('J');
    RenderFrames(1);
    Check(OpenOverlay(opens + 1), "held keys: the hotkey opens the overlay");
    PostKeyDown('G', true);
    PostKeyUp('G');    // ...and this one is let go in the window
    PostKeyDown('H');  // the window's own
    // Alt and a key go to the game while the window is open (Alt+Tab, Alt+Enter), so their releases have to as well,
    // also when the same key went down without Alt first.
    PostKeyDown('K');
    PostMessageA(g_window, WM_SYSKEYDOWN, 'K', static_cast<LPARAM>(MapVirtualKeyA('K', MAPVK_VK_TO_VSC)) << 16 | 1 | (1L << 29) | (1L << 30));
    PostKeyUp('K');
    RenderFrames(2);
    Check(seen('G') == "1/1", "held keys: one the game saw go down gets its release while the window is open (%s down/up)", seen('G').c_str());
    Check(seen('K') == "0/1", "held keys: so does one the game was told of with Alt (%s)", seen('K').c_str());
    Check(CloseOverlayWithEscape(opens + 1), "held keys: Esc closes the overlay");
    PostKeyUp('J');
    PostKeyDown('H', true);
    PostKeyUp('H');
    RenderFrames(2);
    Check(seen('J') == "1/1", "held keys: and after it has closed (%s)", seen('J').c_str());
    Check(seen('H') == "0/0" && g_chars['h'] + g_chars['H'] == 0, "held keys: one pressed in the window and let go after it has closed is none of the game's (%s, %d characters)",
          seen('H').c_str(), g_chars['h'] + g_chars['H']);
}

// The hotkey can be a key that types something (-Live other has T). Held for a moment it opens the window once, and
// neither the presses nor the characters made of them are the game's. One opening, as above.
void HoldTheHotkey(int opens)
{
    PostKeyDown(g_hotkey);
    PostKeyDown(g_hotkey, true);
    PostKeyDown(g_hotkey, true);
    RenderFrames(4);
    PostKeyUp(g_hotkey);
    RenderFrames(4);
    WaitForFade(opens + 1);
    Check(LogCount("] overlay opened\r") == opens + 1 && LogCount("] overlay closed\r") == opens, "hotkey: held for a moment it opens the window, once");
    Check(CloseOverlayWithEscape(opens + 1), "hotkey: Esc closes it");
    PostKey(g_hotkey);
    RenderFrames(4);
    PostKey(g_hotkey);
    RenderFrames(4);
    Check(LogCount("] overlay opened\r") == opens + 2 && LogCount("] overlay closed\r") == opens + 2, "hotkey: it opens and closes it as well");
    Check(g_keyDowns[g_hotkey] == 0 && g_keyUps[g_hotkey] == 0 && g_chars['T'] + g_chars['t'] == 0,
          "hotkey: with key %u none of it reaches the game, whatever it types (down %d, up %d, characters %d)", g_hotkey, g_keyDowns[g_hotkey], g_keyUps[g_hotkey], g_chars['T'] + g_chars['t']);
}

// Somebody ends the game at the very moment the plugin handles a press it keeps. A look for that press's character
// in the queue could then come back with the message that ends the program, whatever it asks for: Windows makes that
// message when nothing else is waiting, so the press comes alone here and its release later.
void QuitWhileAKeyIsHandled(int opens)
{
    const int quits = g_quitMessages;
    g_quitDuringKey = g_hotkey;
    PostKeyDown(g_hotkey);
    RenderFrames(4);
    PostKeyUp(g_hotkey);
    RenderFrames(4);
    WaitForFade(opens + 1);
    Check(LogCount("] overlay opened\r") == opens + 1, "quit: the hotkey opens the overlay");
    Check(g_quitDuringKey == 0 && g_quitMessages == quits + 1 && g_quitCode == 7,
          "quit: the message that ends the program reaches the game's loop, whatever the plugin was looking for (%d, code %d)", g_quitMessages - quits, g_quitCode);
    Check(CloseOverlayWithEscape(opens + 1), "quit: Esc closes the overlay");
}

// The window has not been opened yet, so no button that goes up is any of the plugin's business. The game holds the
// mouse for a drag of its own here; Dear ImGui's Windows backend, told of the button, would end that.
void CheckTheGamesOwnDrag()
{
    SetCapture(g_window);
    PostMessageA(g_window, WM_LBUTTONUP, 0, MAKELPARAM(100, 100));
    RenderFrames(1);
    const bool held = GetCapture() == g_window;
    ReleaseCapture();
    Check(held, "closed: a button let go before the window was ever opened leaves the game's hold on the mouse alone");
}

// --- faults outside the drawing ----------------------------------------------------------------------------

DWORD WINAPI ReadMouseElsewhere(void*)
{
    DIMOUSESTATE state = {};
    g_mouse->GetDeviceState(sizeof(state), &state);
    DIDEVICEOBJECTDATA data[4] = {};
    DWORD count = 4;
    g_mouse->GetDeviceData(sizeof(DIDEVICEOBJECTDATA), data, &count, 0);
    return 1;
}

// Whether another thread can still read the mouse, and is not kept waiting by a lock nobody gives back.
bool MouseCanBeRead()
{
    const HANDLE thread = CreateThread(nullptr, 0, ReadMouseElsewhere, nullptr, 0, nullptr);
    if (thread == nullptr)
        return false;
    const bool done = WaitForSingleObject(thread, 3000) == WAIT_OBJECT_0;
    CloseHandle(thread);
    return done;
}

// The plugin looks at what the game has just read from its mouse. Here that is in memory nobody may touch, with
// the layer underneath saying that all went well. The last thing in a run: the overlay is off after it.
void FaultWhileTheGameReadsItsMouse()
{
    void* const nowhere = VirtualAlloc(nullptr, 4096, MEM_COMMIT | MEM_RESERVE, PAGE_NOACCESS);
    if (!Check(nowhere != nullptr, "mouse fault: the test has memory nobody may touch"))
        return;
    g_script.untouched = true;
    g_expectFault = true;
    const HRESULT polled = g_mouse->GetDeviceState(sizeof(DIMOUSESTATE), nowhere);
    Check(polled == DI_OK && LogCount("fault 0xC0000005") == 1, "mouse fault: the game's own read comes back as it was (0x%08lX), and the log has the fault (%d)",
          static_cast<unsigned long>(polled), LogCount("fault 0x"));
    g_script.untouched = false;
    Check(MouseCanBeRead(), "mouse fault: the mouse can still be read from another thread");

    g_script.untouched = true;
    g_expectFault = true;  // before the plugin keeps its hands off there would be a second one
    DWORD count = 1;
    const HRESULT buffered = g_mouse->GetDeviceData(sizeof(DIDEVICEOBJECTDATA), static_cast<DIDEVICEOBJECTDATA*>(nowhere), &count, 0);
    g_mouse->GetDeviceState(sizeof(DIMOUSESTATE), nowhere);
    Check(buffered == DI_OK && count == 1 && LogCount("fault 0x") == 1, "mouse fault: from then on the plugin only passes on what the game reads (0x%08lX, %lu, %d faults)",
          static_cast<unsigned long>(buffered), count, LogCount("fault 0x"));
    g_script.untouched = false;
    g_expectFault = false;
    VirtualFree(nowhere, 0, MEM_RELEASE);
    g_script.dx = 5;
    ReadMouse();
    Check(g_lastState.lX == 5, "mouse fault: and the game has its mouse (%ld)", g_lastState.lX);
    g_script.dx = 0;
}

// --- the log's size ----------------------------------------------------------------------------------------

// The plugin's log (src/plugin/log.cpp is compiled into this program as well), written until it is full, in a
// folder of its own. Before the plugin is loaded: it finds its folder in the same way.
void CheckLogLimit()
{
    const std::wstring folder = LogPath().substr(0, LogPath().rfind(L"\\TradeView\\")) + L"\\full-log";
    wchar_t before[MAX_PATH] = L"";
    GetEnvironmentVariableW(L"LOCALAPPDATA", before, MAX_PATH);
    CreateDirectoryW(folder.c_str(), nullptr);
    SetEnvironmentVariableW(L"LOCALAPPDATA", folder.c_str());
    tv::LogOpen();
    tv::Log("the first line");
    const std::string filling(1100, 'x');
    for (int i = 0; i < 20000; ++i)
        tv::Log("%05d %s", i, filling.c_str());
    tv::Log("one more line");
    const std::string text = ReadLog();
    const std::wstring file = LogPath();
    SetEnvironmentVariableW(L"LOCALAPPDATA", before);
    const size_t said = text.find("TradeView's log is full (16 MB)");
    Check(text.find("the first line\r\n") != std::string::npos && text.size() > 16u * 1024 * 1024 && text.size() < 16u * 1024 * 1024 + 2500,
          "log: it stops growing at 16 MB (%u bytes after 22 million were written)", static_cast<unsigned>(text.size()));
    Check(said != std::string::npos && text.find("TradeView's log is full", said + 1) == std::string::npos && text.find('\n', said) == text.size() - 1,
          "log: its last line says so, once");
    DeleteFileW(file.c_str());  // still open in here, so it goes when this program does
}

// --- after a change of resolution ---------------------------------------------------------------------------

bool ResetTo(int width, int height)
{
    g_pp.BackBufferWidth = static_cast<UINT>(width);
    g_pp.BackBufferHeight = static_cast<UINT>(height);
    if (g_depthAtStart != nullptr) { g_depthAtStart->Release(); g_depthAtStart = nullptr; }
    if (g_device->Reset(&g_pp) != D3D_OK)
        return false;
    g_width = width;
    g_height = height;
    ApplySceneState();
    g_stateFaultFrames = 0;
    return true;
}

// How high the window's title bar is on the screen: from the window's top edge to the first row that is not in
// the title bar's colour, a little inside its left edge.
int TitleBarHeight()
{
    LeaveTheTabs();
    Image shot;
    Capture(&shot);
    const RECT inside = InsideTheWindow();
    const int x = static_cast<int>(inside.left) + 2;
    int top = -1, y = static_cast<int>(inside.top) - 2;
    for (; y < shot.height; ++y) {
        const bool title = ChannelDiff(PixelAt(shot, static_cast<float>(x), static_cast<float>(y)), 0x0E2C46) <= 12;
        if (title && top < 0)
            top = y;
        if (!title && top >= 0)
            break;
    }
    return top < 0 ? 0 : y - top;
}

// The size of letters and controls goes by the height of the screen, also when that changes in the game's menu:
// while the window is open, while it is closed, and back again. The run began at 2560 x 1600.
void CheckScaleFollowsTheScreen()
{
    int opens = LogCount("] overlay opened\r");
    Check(OpenOverlay(++opens), "resolution: the hotkey opens the overlay");
    const int barLarge = TitleBarHeight();
    if (!Check(ResetTo(800, 600), "resolution: Reset to 800x600 succeeds with the overlay open"))
        return;
    RenderFrames(6);
    Check(LogHas("overlay: the screen is 600 pixels high now, scale 1.00, font "), "resolution: the window takes the size that goes with it (%s)", LogLastLine("overlay: the screen is ").c_str());
    const int barNow = TitleBarHeight();
    Check(barNow > 12 && barNow * 5 < barLarge * 4, "resolution: its title bar is %d pixels high, and was %d", barNow, barLarge);
    CheckTabsFit("resolution: at 800x600");
    Image shot;
    Capture(&shot);
    SavePng(shot, L"8-after-2560x1600-now-800x600.png");
    CheckStateSoFar("resolution, 800x600");
    Check(CloseOverlayWithEscape(opens), "resolution: Esc closes the overlay");

    if (!Check(ResetTo(2560, 1600), "resolution: Reset back to 2560x1600 succeeds with the overlay closed"))
        return;
    Check(OpenOverlay(++opens), "resolution: F11 opens the overlay there");
    RenderFrames(4);
    Check(LogHas("overlay: the screen is 1600 pixels high now, scale 1.48, font "), "resolution: and it is large again (%s)", LogLastLine("overlay: the screen is ").c_str());
    const int again = TitleBarHeight();
    Check(again == barLarge, "resolution: exactly as it was: its title bar is %d pixels high, and was %d", again, barLarge);
    Capture(&shot);
    SavePng(shot, L"8-back-at-2560x1600.png");
    CheckStateSoFar("resolution, back at 2560x1600");
    Check(CloseOverlayWithEscape(opens), "resolution: Esc closes the overlay again");
    Check(LogCount("overlay: the screen is ") == 2, "resolution: the letters were made anew twice, once for each change (%d)", LogCount("overlay: the screen is "));
}
