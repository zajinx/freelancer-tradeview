// A keyboard made up here, whose messages are what Windows would send for it, pressed at random with the window opening
// and closing under it. (From c3h-opus, the check of the second round of fixes.) Included by host.cpp after
// check_c3h_fable.h, called at the end of the -Live off and -Live other runs.
#pragma once

struct MadeUpKey { UINT vk; unsigned scan; bool extended; char types; const char* name; bool down; bool withAlt; };

struct MadeUpKeyboard {
    std::vector<MadeUpKey> keys = {
        {'W', 0x11, false, 'w', "W", false, false}, {'G', 0x22, false, 'g', "G", false, false}, {'A', 0x1E, false, 'a', "A", false, false},
        {VK_SPACE, 0x39, false, ' ', "Space", false, false}, {VK_SHIFT, 0x2A, false, 0, "left Shift", false, false}, {VK_SHIFT, 0x36, false, 0, "right Shift", false, false},
        {VK_CONTROL, 0x1D, false, 0, "left Ctrl", false, false}, {VK_CONTROL, 0x1D, true, 0, "right Ctrl", false, false}, {VK_MENU, 0x38, false, 0, "left Alt", false, false},
        {VK_MENU, 0x38, true, 0, "right Alt", false, false}, {VK_DOWN, 0x50, false, 0, "keypad 2", false, false}, {VK_DOWN, 0x50, true, 0, "Down", false, false},
        {VK_RETURN, 0x1C, false, 13, "Enter", false, false}, {VK_RETURN, 0x1C, true, 13, "keypad Enter", false, false},
        {VK_ESCAPE, 0x01, false, 27, "Esc", false, false},
        {g_hotkey, MapVirtualKeyA(g_hotkey, MAPVK_VK_TO_VSC), false, static_cast<char>(g_hotkey == 'T' ? 't' : 0), "the hotkey", false, false}};
    bool scanCodes = true;
    int last = -1;                      // the key that repeats
    // What the game was told.
    bool gameHolds[256] = {};
    int repeatsOfNothing = 0, releasesOfNothing = 0, charactersOfNothing = 0, pressesLost = 0;
    std::string lost;

    bool latch = false;  // the plugin counts a press of the hotkey once, until WM_KEYUP (or a frame with the window in front, which it never is here)
    bool Alone(UINT vk) const { int with = 0; for (const MadeUpKey& key : keys) with += key.vk == vk; return with == 1; }
    bool Down(UINT vk) const { for (const MadeUpKey& key : keys) if (key.vk == vk && key.down) return true; return false; }

    void Send(UINT message, const MadeUpKey& key, LPARAM flags, WPARAM wParam)
    {
        const LPARAM where = scanCodes ? static_cast<LPARAM>(key.scan) << 16 | (key.extended ? 1L << 24 : 0) : 0;
        g_gameKeys.clear();
        SendMessageA(g_window, message, wParam, 1 | where | flags | (Down(VK_MENU) ? 1L << 29 : 0));
        for (const GameKey& seen : g_gameKeys) {
            const bool repeated = (seen.lParam & (1L << 30)) != 0;
            if (seen.message == WM_KEYDOWN || seen.message == WM_SYSKEYDOWN) {
                if (repeated && seen.message == WM_KEYDOWN && !gameHolds[seen.wParam & 255] && Alone(key.vk)) ++repeatsOfNothing;  // with Alt all of them are the game's
                gameHolds[seen.wParam & 255] = true;
            } else if (seen.message == WM_KEYUP || seen.message == WM_SYSKEYUP) {
                if (!gameHolds[seen.wParam & 255] && Alone(key.vk)) ++releasesOfNothing;
                gameHolds[seen.wParam & 255] = false;
            } else if (seen.message == WM_CHAR && !gameHolds[key.vk] && Alone(key.vk)) {
                ++charactersOfNothing;
            }
        }
    }
    void Press(int index)
    {
        MadeUpKey& key = keys[static_cast<size_t>(index)];
        const bool was = Down(key.vk), fresh = !key.down, closed = LogCountOpen() == 0;
        key.down = true;
        const bool sys = Down(VK_MENU) && !Down(VK_CONTROL);
        if (fresh) key.withAlt = sys;
        last = index;
        Send(sys ? WM_SYSKEYDOWN : WM_KEYDOWN, key, was ? 1L << 30 : 0, key.vk);
        if (fresh && !was && closed && key.vk != g_hotkey && g_gameKeys.empty()) { ++pressesLost; lost += std::string(" ") + key.name; }
        if (key.types != 0)
            Send(sys ? WM_SYSCHAR : WM_CHAR, key, was ? 1L << 30 : 0, static_cast<WPARAM>(key.types));
        if (key.vk == g_hotkey && !sys && !was && !latch) { open = !open; latch = true; }
        if (key.vk == VK_ESCAPE && !sys && open) open = false;
    }
    void Release(int index)
    {
        MadeUpKey& key = keys[static_cast<size_t>(index)];
        key.down = false;
        if (last == index) last = -1;
        if (key.vk == VK_SHIFT && Down(VK_SHIFT))
            return;  // Windows says nothing about the first of the two Shifts to go up (imgui_impl_win32.cpp 284)
        const bool sys = (Down(VK_MENU) || key.vk == VK_MENU) && !Down(VK_CONTROL);
        Send(sys ? WM_SYSKEYUP : WM_KEYUP, key, static_cast<LPARAM>(0xC0000000u), key.vk);
        if (key.vk == g_hotkey && !sys) latch = false;
    }
    bool open = false;
    int LogCountOpen() const { return open ? 1 : 0; }
    std::string Held(bool withoutShift, bool withoutHotkey) const
    {
        std::string names;
        for (const MadeUpKey& key : keys)
            if (gameHolds[key.vk] && !(withoutShift && key.vk == VK_SHIFT) && !(withoutHotkey && key.vk == g_hotkey) && names.find(key.name) == std::string::npos)
                names += std::string(" ") + key.name;
        return names;
    }
};

// Keys at random; every so often all are let go, and then the game must not believe any of them held.
void KeysAtRandom(const char* what, bool scanCodes, bool focusGoes, unsigned seed)
{
    MadeUpKeyboard board;
    board.scanCodes = scanCodes;
    board.open = LogCount("] overlay opened\r") > LogCount("] overlay closed\r");
    unsigned state = seed;
    const auto random = [&state](unsigned most) { state = state * 1664525u + 1013904223u; return (state >> 12) % most; };
    int stuck = 0, stuckShift = 0, rests = 0, stuckHotkey = 0;
    std::string who;
    g_recordKeys = true;
    for (int step = 0; step < 6000; ++step) {
        const int index = static_cast<int>(random(static_cast<unsigned>(board.keys.size())));
        MadeUpKey& key = board.keys[static_cast<size_t>(index)];
        const unsigned kind = random(10);
        if (kind < 6) {
            if (key.down) board.Release(index); else board.Press(index);
        } else if (kind < 9) {
            if (board.last >= 0) board.Press(board.last);  // Windows repeats the one pressed last
        } else if (focusGoes && random(4) == 0) {
            SendMessageA(g_window, WM_KILLFOCUS, 0, 0);
            for (MadeUpKey& other : board.keys)
                if (other.down && random(2) == 0) { other.down = false; board.gameHolds[other.vk] = false; }  // let go elsewhere: the game's own trouble
            board.last = -1;
            SendMessageA(g_window, WM_SETFOCUS, 0, 0);
        }
        if (step % 25 == 24) {
            for (size_t i = 0; i < board.keys.size(); ++i)
                if (board.keys[i].down) board.Release(static_cast<int>(i));
            ++rests;
            const std::string held = board.Held(true, true);
            if (!held.empty()) { ++stuck; if (who.size() < 200) who += held + ";"; }
            stuckShift += board.gameHolds[VK_SHIFT];
            stuckHotkey += board.gameHolds[g_hotkey];
            memset(board.gameHolds, 0, sizeof(board.gameHolds));
            if (rests % 20 == 0) { g_recordKeys = false; RenderFrame(); g_recordKeys = true; }
        }
    }
    g_recordKeys = false;
    const bool isOpen = LogCount("] overlay opened\r") > LogCount("] overlay closed\r");
    Check(isOpen == board.open, "c3h %s: the window is as open as the keys pressed make it", what);
    Check(stuck == 0, "c3h %s: all keys up, and the game believes none held (%d of %d times it did:%s)", what, stuck, rests, who.c_str());
    Check(stuckShift == 0, "c3h %s: Shift neither (%d of %d)", what, stuckShift, rests);
    Check(stuckHotkey == 0, "c3h %s: nor the hotkey, whose press is the game's with Alt (%d of %d)", what, stuckHotkey, rests);
    Check(board.pressesLost == 0, "c3h %s: every fresh press with the window closed reaches the game (%d did not:%s)", what, board.pressesLost, board.lost.substr(0, 200).c_str());
    Check(focusGoes || (board.repeatsOfNothing == 0 && board.charactersOfNothing == 0 && board.releasesOfNothing == 0),
          "c3h %s: and the game hears of no press it did not see begin (repeats %d, characters %d, releases %d)", what, board.repeatsOfNothing, board.charactersOfNothing, board.releasesOfNothing);
    PostKeyUp(g_hotkey);
    if (isOpen)
        PostKey(VK_ESCAPE);
    RenderFrames(6);
}

// The plain case: a flight key from a program that sends no scan codes (a gamepad's helper, a remote control), held
// while the same program presses the hotkey, and let go with the window open.
void KeysWithoutScanCodes()
{
    const int opened = LogCount("] overlay opened\r");
    const int downs = g_keyDowns['G'], ups = g_keyUps['G'];
    PostMessageA(g_window, WM_KEYDOWN, 'G', 1);
    PostMessageA(g_window, WM_KEYDOWN, g_hotkey, 1);
    PostMessageA(g_window, WM_KEYUP, g_hotkey, static_cast<LPARAM>(0xC0000001u));
    RenderFrames(4);
    PostMessageA(g_window, WM_KEYUP, 'G', static_cast<LPARAM>(0xC0000001u));
    RenderFrames(4);
    Check(LogCount("] overlay opened\r") == opened + 1, "c3h no scan codes: the hotkey opens the window");
    Check(g_keyDowns['G'] == downs + 1 && g_keyUps['G'] == ups + 1, "c3h no scan codes: a key the game saw go down is let go for it (down %d, up %d)", g_keyDowns['G'] - downs, g_keyUps['G'] - ups);
    PostKey(VK_ESCAPE);
    RenderFrames(6);
}

void C3hKeysAtRandom()
{
    KeysAtRandom("keys at random", true, false, 1);
    KeysAtRandom("keys at random, again", true, false, 77);
    KeysAtRandom("and the focus comes and goes", true, true, 5);
    KeysWithoutScanCodes();
    KeysAtRandom("no scan codes, at random", false, false, 9);
}
