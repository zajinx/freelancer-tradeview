// Orders of key messages, and keys from programs that press them for the player. (From c3h-fable, the check of the
// second round of fixes; D3 to D7 were added with the fix of what it found.) Included by host.cpp after check_r3a_opus.h,
// called at the end of the -Live off and -Live other runs. As everything here, the messages are posted to the test
// window: no real key is pressed.
#pragma once

LPARAM C3hBits(UINT scan, bool extended, bool up, bool repeated, bool alt = false)
{
    LPARAM bits = 1 | (static_cast<LPARAM>(scan & 0xFF) << 16);
    if (extended) bits |= 1L << 24;
    if (alt) bits |= 1L << 29;
    if (repeated || up) bits |= 1L << 30;
    if (up) bits |= static_cast<LPARAM>(0x80000000u);
    return bits;
}

void C3hDown(UINT key, UINT scan, bool extended = false, bool repeated = false)
{
    BYTE none[256] = {};
    SetKeyboardState(none);
    PostMessageA(g_window, WM_KEYDOWN, key, C3hBits(scan, extended, false, repeated));
}

void C3hUp(UINT key, UINT scan, bool extended = false)
{
    PostMessageA(g_window, WM_KEYUP, key, C3hBits(scan, extended, true, false));
}

int C3hOpened() { return LogCount("] overlay opened\r"); }
int C3hClosed() { return LogCount("] overlay closed\r"); }
bool C3hIsUp() { return C3hOpened() > C3hClosed(); }
std::string C3hSeen(UINT key) { return std::to_string(g_keyDowns[key]) + "/" + std::to_string(g_keyUps[key]); }

void C3hOpen(const char* what)
{
    const int before = C3hOpened();
    PostKey(g_hotkey);
    RenderFrames(8);
    WaitForFade(before + 1);
    Check(C3hOpened() == before + 1 && C3hIsUp(), "c3h %s: the hotkey opens the window", what);
}

void C3hCloseWithEscape(const char* what)
{
    const int before = C3hClosed();
    PostKey(VK_ESCAPE);
    RenderFrames(6);
    Check(C3hClosed() == before + 1 && !C3hIsUp(), "c3h %s: Esc closes the window", what);
}

// D3. Esc from such a program closes the window. Like a real one it is not the game's, whole; the next one is.
void C3hBareEscape()
{
    C3hOpen("D3");
    const int downs = g_keyDowns[VK_ESCAPE], ups = g_keyUps[VK_ESCAPE], chars = g_chars[VK_ESCAPE], closed = C3hClosed();
    C3hDown(VK_ESCAPE, 0);
    C3hDown(VK_ESCAPE, 0, false, true);
    C3hUp(VK_ESCAPE, 0);
    RenderFrames(4);
    Check(C3hClosed() == closed + 1 && !C3hIsUp(), "c3h D3: Esc without a scan code closes the window");
    Check(g_keyDowns[VK_ESCAPE] == downs && g_keyUps[VK_ESCAPE] == ups && g_chars[VK_ESCAPE] == chars, "c3h D3: and nothing of it reaches the game (down %d, up %d, characters %d)",
          g_keyDowns[VK_ESCAPE] - downs, g_keyUps[VK_ESCAPE] - ups, g_chars[VK_ESCAPE] - chars);
    C3hDown(VK_ESCAPE, 0);
    C3hUp(VK_ESCAPE, 0);
    RenderFrames(4);
    Check(g_keyDowns[VK_ESCAPE] == downs + 1 && g_keyUps[VK_ESCAPE] == ups + 1 && g_chars[VK_ESCAPE] == chars + 1 && !C3hIsUp(), "c3h D3: the next one is the game's, whole (down %d, up %d, characters %d)",
          g_keyDowns[VK_ESCAPE] - downs, g_keyUps[VK_ESCAPE] - ups, g_chars[VK_ESCAPE] - chars);
}

// D4. A program that sends the same scan code whatever the key (an old example of how to press Num Lock has 0x45, and
// was copied for every other key): two such keys held in the game, a third pressed in the window.
void C3hOneScanCodeForAll()
{
    C3hDown('F', 0x45);
    C3hDown('I', 0x45);
    RenderFrames(1);
    C3hOpen("D4");
    C3hDown('M', 0x45);
    C3hUp('F', 0x45);
    C3hUp('M', 0x45);
    C3hUp('I', 0x45);
    RenderFrames(2);
    Check(C3hSeen('F') == "1/1" && C3hSeen('I') == "1/1", "c3h D4: two keys with one scan code, held in the game while a third is pressed in the window, are both let go for the game (%s and %s down/up)",
          C3hSeen('F').c_str(), C3hSeen('I').c_str());
    Check(C3hSeen('M') == "0/0", "c3h D4: and the third is none of the game's (%s)", C3hSeen('M').c_str());
    C3hCloseWithEscape("D4");
}

// D5. A key held in the game that is pressed once more in the window, without having been let go and without the
// mark of a repeat, as a program may send it.
void C3hPressedAgain()
{
    for (const UINT scan : {0u, 0x19u}) {
        const int downs = g_keyDowns['P'], ups = g_keyUps['P'];
        C3hDown('P', scan);
        RenderFrames(1);
        C3hOpen("D5");
        C3hDown('P', scan);
        C3hUp('P', scan);
        RenderFrames(2);
        Check(g_keyDowns['P'] == downs + 1 && g_keyUps['P'] == ups + 1, "c3h D5: a key held in the game and pressed again in the window (scan code %u) is let go for the game (down %d, up %d)", scan,
              g_keyDowns['P'] - downs, g_keyUps['P'] - ups);
        C3hCloseWithEscape("D5");
    }
}

// D7. Alt and the hotkey: the press goes to the game, as every key with Alt does. So the release has to as well, also
// when Alt is let go first and it comes as an ordinary one.
void C3hAltAndTheHotkey()
{
    const UINT scan = MapVirtualKeyA(g_hotkey, MAPVK_VK_TO_VSC);
    const int downs = g_sysDowns[g_hotkey], ups = g_keyUps[g_hotkey], opened = C3hOpened();
    PostMessageA(g_window, WM_SYSKEYDOWN, g_hotkey, C3hBits(scan, false, false, false, true));
    C3hUp(g_hotkey, scan);
    RenderFrames(2);
    Check(g_sysDowns[g_hotkey] == downs + 1 && g_keyUps[g_hotkey] == ups + 1 && !g_gameHolds[g_hotkey], "c3h D7: with Alt the hotkey's press is the game's, and so is its release (down %d, up %d)",
          g_sysDowns[g_hotkey] - downs, g_keyUps[g_hotkey] - ups);
    PostKey(g_hotkey);
    RenderFrames(4);
    Check(C3hOpened() == opened + 1 && g_keyUps[g_hotkey] == ups + 1, "c3h D7: without Alt it opens the window as ever, and none of it is the game's");
    C3hCloseWithEscape("D7");
}

// D6. The rule itself: a key the game saw go down is let go for it, whatever came in between. Six keys from three
// sources that know nothing of each other (a keyboard, a program without scan codes, one with the same for every
// key), pressed, repeated and let go in any order, with Alt or without, while the window opens and closes.
void C3hAnyOrder()
{
    const UINT keys[] = {'F', 'I', 'M', 'P', 'S', 'Z'};
    bool held[3][6] = {};
    unsigned seed = 20261227;
    const auto any = [&](unsigned below) { seed = seed * 1664525u + 1013904223u; return (seed >> 16) % below; };
    const auto scanOf = [&](unsigned source, UINT key) { return source == 0 ? MapVirtualKeyA(key, MAPVK_VK_TO_VSC) : source == 1 ? 0u : 0x45u; };
    const auto letGo = [&](unsigned source, unsigned k) {
        PostMessageA(g_window, any(8) == 0 ? WM_SYSKEYUP : WM_KEYUP, keys[k], C3hBits(scanOf(source, keys[k]), false, true, false));
        held[source][k] = false;
    };
    const int opened = C3hOpened();
    int pressed = 0, seen = 0, stuck = 0;
    std::string which;
    for (const UINT key : keys)
        seen -= g_keyDowns[key];
    for (int round = 0; round < 40; ++round) {
        for (int step = 0; step < 30; ++step) {
            const unsigned source = any(3), k = any(6), what = any(12);
            if (what == 0) {
                C3hDown(g_hotkey, scanOf(source, g_hotkey));
                C3hUp(g_hotkey, scanOf(source, g_hotkey));
            } else if (what == 1 && C3hIsUp()) {
                C3hDown(VK_ESCAPE, scanOf(source, VK_ESCAPE));
                C3hUp(VK_ESCAPE, scanOf(source, VK_ESCAPE));
            } else if (held[source][k] && what < 8) {
                letGo(source, k);
            } else {  // a press, or one more of a key that is down: with the mark of a repeat, or now and then without
                PostMessageA(g_window, what == 11 ? WM_SYSKEYDOWN : WM_KEYDOWN, keys[k], C3hBits(scanOf(source, keys[k]), false, false, held[source][k] && any(4) != 0));
                held[source][k] = true;
                ++pressed;
            }
            if (any(4) == 0)
                RenderFrame();
        }
        for (unsigned source = 0; source < 3; ++source)
            for (unsigned k = 0; k < 6; ++k)
                if (held[source][k])
                    letGo(source, k);
        RenderFrame();
        for (const UINT key : keys)
            if (g_gameHolds[key]) {
                ++stuck;
                which += static_cast<char>(key);
                g_gameHolds[key] = false;
            }
    }
    for (const UINT key : keys)
        seen += g_keyDowns[key];
    Check(stuck == 0, "c3h D6: whatever the order, no key stays down in the game once all are let go (%d did in 40 rounds%s%s)", stuck, stuck == 0 ? "" : ": ", which.c_str());
    Check(C3hOpened() - opened > 20 && seen > 100 && pressed - seen > 100, "c3h D6: (the window opened %d times; of %d presses the game saw %d)", C3hOpened() - opened, pressed, seen);
    if (C3hIsUp())
        C3hCloseWithEscape("D6");
}

void C3hKeyOrders()
{
    Check(!C3hIsUp(), "c3h: starts with the window closed");

    // A. A key pressed in the window and still held when the HOTKEY closes it (the fixer tried Esc).
    C3hOpen("A");
    PostKeyDown('N');
    RenderFrames(2);
    PostKey(g_hotkey);
    RenderFrames(4);
    Check(!C3hIsUp(), "c3h A: the hotkey closes the window while N is held");
    PostKeyDown('N', true);
    PostKeyDown('N', true);
    PostKeyUp('N');
    RenderFrames(2);
    Check(C3hSeen('N') == "0/0" && g_chars['n'] + g_chars['N'] == 0, "c3h A: a key pressed in the window and held while the hotkey closes it is none of the game's (%s down/up, %d characters)",
          C3hSeen('N').c_str(), g_chars['n'] + g_chars['N']);
    PostKey('N');
    RenderFrames(2);
    Check(C3hSeen('N') == "1/1" && g_chars['n'] + g_chars['N'] == 1, "c3h A: the next press of it is the game's (%s, %d characters)", C3hSeen('N').c_str(), g_chars['n'] + g_chars['N']);

    // B. Esc held while the hotkey is pressed: it closes, the hotkey opens again, and only then Esc is let go.
    {
        C3hOpen("B");
        const int downs = g_keyDowns[VK_ESCAPE], ups = g_keyUps[VK_ESCAPE], chars = g_chars[VK_ESCAPE], opened = C3hOpened(), closed = C3hClosed();
        PostKeyDown(VK_ESCAPE);
        RenderFrames(2);
        PostKey(g_hotkey);
        RenderFrames(8);
        WaitForFade(opened + 1);
        PostKeyUp(VK_ESCAPE);
        RenderFrames(2);
        Check(C3hOpened() == opened + 1 && C3hClosed() == closed + 1 && C3hIsUp(), "c3h B: Esc closes, the hotkey opens again while Esc is still held, and letting Esc go leaves it open (opened %d, closed %d)",
              C3hOpened() - opened, C3hClosed() - closed);
        Check(g_keyDowns[VK_ESCAPE] == downs && g_keyUps[VK_ESCAPE] == ups && g_chars[VK_ESCAPE] == chars, "c3h B: the game saw nothing of that Esc (down %d, up %d, characters %d)",
              g_keyDowns[VK_ESCAPE] - downs, g_keyUps[VK_ESCAPE] - ups, g_chars[VK_ESCAPE] - chars);
        C3hCloseWithEscape("B");
        Check(g_keyDowns[VK_ESCAPE] == downs && g_keyUps[VK_ESCAPE] == ups, "c3h B: nor of the one that closed it again");
    }

    // E. Two keys that share a scan code and differ in the "extended" bit: the left Ctrl held in the game, the right
    // one pressed and let go in the window.
    {
        const int downs = g_keyDowns[VK_CONTROL], ups = g_keyUps[VK_CONTROL];
        C3hDown(VK_CONTROL, 0x1D, false);
        RenderFrames(1);
        C3hOpen("E");
        C3hDown(VK_CONTROL, 0x1D, true);
        C3hUp(VK_CONTROL, 0x1D, true);
        RenderFrames(2);
        Check(g_keyDowns[VK_CONTROL] == downs + 1 && g_keyUps[VK_CONTROL] == ups, "c3h E: the right Ctrl pressed in the window is not the game's, though the left one is held for it (down %d, up %d)",
              g_keyDowns[VK_CONTROL] - downs, g_keyUps[VK_CONTROL] - ups);
        C3hUp(VK_CONTROL, 0x1D, false);
        RenderFrames(2);
        Check(g_keyDowns[VK_CONTROL] == downs + 1 && g_keyUps[VK_CONTROL] == ups + 1, "c3h E: and the left one's release reaches the game (down %d, up %d)", g_keyDowns[VK_CONTROL] - downs,
              g_keyUps[VK_CONTROL] - ups);
        // Print Screen has no "down" message at all: its "up" must reach the game also while the window is open.
        const int snaps = g_keyUps[VK_SNAPSHOT];
        C3hUp(VK_SNAPSHOT, 0x37, true);
        // Alt and a key while the window is open: both of the game's, down and up.
        const int sysDowns = g_sysDowns['L'], sysUps = g_sysUps['L'];
        PostMessageA(g_window, WM_SYSKEYDOWN, 'L', C3hBits(MapVirtualKeyA('L', MAPVK_VK_TO_VSC), false, false, false, true));
        PostMessageA(g_window, WM_SYSKEYUP, 'L', C3hBits(MapVirtualKeyA('L', MAPVK_VK_TO_VSC), false, true, false, true));
        RenderFrames(2);
        Check(g_keyUps[VK_SNAPSHOT] == snaps + 1, "c3h E: Print Screen's release reaches the game while the window is open (%d)", g_keyUps[VK_SNAPSHOT] - snaps);
        Check(g_sysDowns['L'] == sysDowns + 1 && g_sysUps['L'] == sysUps + 1, "c3h E: Alt and a key, down and up, reach the game while the window is open (down %d, up %d)", g_sysDowns['L'] - sysDowns,
              g_sysUps['L'] - sysUps);
        C3hCloseWithEscape("E");
    }

    // F. The window loses the keyboard and gets it back while keys are held.
    {
        PostKeyDown('R');  // the game's
        RenderFrames(1);
        C3hOpen("F");
        PostKeyDown('Y');  // the window's
        RenderFrames(2);
        SendMessageA(g_window, WM_KILLFOCUS, 0, 0);
        RenderFrames(1);
        SendMessageA(g_window, WM_SETFOCUS, 0, 0);
        RenderFrames(1);
        const bool stillUp = C3hIsUp();
        PostKeyUp('R');
        PostKeyUp('Y');
        RenderFrames(2);
        Check(C3hSeen('R') == "1/1", "c3h F: a key held for the game across the window losing the keyboard and getting it back is let go for it (%s)", C3hSeen('R').c_str());
        Check(g_keyDowns['Y'] == 0 && g_keyUps['Y'] <= 1, "c3h F: one pressed in the window and held across that is not pressed for the game (%s: a release alone does no harm)", C3hSeen('Y').c_str());
        Say("note  c3h F: after losing and regaining the keyboard the window is %s", stillUp ? "still open" : "closed");
        if (C3hIsUp())
            C3hCloseWithEscape("F");
    }

    // G. Opened and closed many times quickly: thirty presses of the hotkey waiting in the queue at once, then ten
    // rounds with a key pressed in each opening and let go after each closing, a game's key held through all of it.
    {
        const int opened = C3hOpened(), closed = C3hClosed();
        PostKeyDown('W');
        RenderFrames(1);
        for (int i = 0; i < 30; ++i) {
            PostKeyDown(g_hotkey);
            PostKeyUp(g_hotkey);
        }
        RenderFrames(3);
        Check(C3hOpened() == opened + 15 && C3hClosed() == closed + 15 && !C3hIsUp(), "c3h G: thirty presses of the hotkey at once open it fifteen times and close it fifteen times (%d, %d)",
              C3hOpened() - opened, C3hClosed() - closed);
        for (int i = 0; i < 10; ++i) {
            PostKey(g_hotkey);
            RenderFrame();
            PostKeyDown('Q');
            RenderFrame();
            PostKey(g_hotkey);
            RenderFrame();
            PostKeyDown('Q', true);
            PostKeyUp('Q');
            RenderFrame();
        }
        Check(C3hOpened() == opened + 25 && C3hClosed() == closed + 25 && !C3hIsUp(), "c3h G: ten quick rounds more (%d, %d)", C3hOpened() - opened, C3hClosed() - closed);
        Check(C3hSeen('Q') == "0/0" && g_chars['q'] + g_chars['Q'] == 0, "c3h G: a key pressed in each opening and let go after each closing never reaches the game (%s, %d characters)", C3hSeen('Q').c_str(),
              g_chars['q'] + g_chars['Q']);
        PostKeyUp('W');
        RenderFrames(2);
        Check(C3hSeen('W') == "1/1", "c3h G: and the key the game held through all of it is let go for it (%s)", C3hSeen('W').c_str());
        Check(g_keyDowns[g_hotkey] == 0 && g_keyUps[g_hotkey] == 0, "c3h G: the hotkey itself never reached the game (%s)", C3hSeen(g_hotkey).c_str());
    }

    // I. A character that comes without a key (an input method, a paste tool): scan code 0. Closed, it is the game's.
    {
        const int before = g_chars['e'];
        PostMessageA(g_window, WM_CHAR, 'e', 1);
        RenderFrames(2);
        Check(g_chars['e'] == before + 1, "c3h I: a character without a key reaches the game while the window is closed (%d)", g_chars['e'] - before);
    }

    // D. Programs that press keys for the player (a controller mapped to keys, voice control, a macro tool) often send
    // no scan code: every key of theirs then has scan code 0. One such key is held in the game, another such key is
    // pressed in the window; the first is let go while the window is open.
    {
        PostKeyDown('V');  // a real key, as a comparison: held in the game the same way
        C3hDown('U', 0);
        RenderFrames(1);
        C3hOpen("D");
        C3hDown('X', 0);  // pressed in the window by the same program
        RenderFrames(1);
        C3hUp('U', 0);
        PostKeyUp('V');
        RenderFrames(2);
        Check(C3hSeen('V') == "1/1", "c3h D: (comparison) a real key held in the game and let go in the window is let go for the game (%s)", C3hSeen('V').c_str());
        Check(C3hSeen('U') == "1/1", "c3h D: a key without a scan code, held in the game and let go in the window after another such key was pressed there, is let go for the game (%s down/up)",
              C3hSeen('U').c_str());
        C3hUp('X', 0);
        RenderFrames(1);
        C3hCloseWithEscape("D");
    }
    // D2. The same with the hotkey itself coming from such a program.
    {
        const int opened = C3hOpened();
        C3hDown('O', 0);
        RenderFrames(1);
        C3hDown(g_hotkey, 0);
        C3hUp(g_hotkey, 0);
        RenderFrames(8);
        WaitForFade(opened + 1);
        Check(C3hOpened() == opened + 1 && C3hIsUp(), "c3h D2: a hotkey press without a scan code opens the window");
        C3hUp('O', 0);
        RenderFrames(2);
        Check(C3hSeen('O') == "1/1", "c3h D2: a key without a scan code, held in the game when a hotkey press without a scan code opens the window, is let go for the game (%s down/up)", C3hSeen('O').c_str());
        C3hCloseWithEscape("D2");
        const int before = g_chars['e'];
        PostMessageA(g_window, WM_CHAR, 'e', 1);
        RenderFrames(2);
        Check(g_chars['e'] == before + 1, "c3h D2: after that, a character without a key still reaches the game while the window is closed (%d)", g_chars['e'] - before);
    }
    C3hBareEscape();
    C3hOneScanCodeForAll();
    C3hPressedAgain();
    C3hAnyOrder();
    C3hAltAndTheHotkey();
    Check(!C3hIsUp(), "c3h: ends with the window closed");
}
