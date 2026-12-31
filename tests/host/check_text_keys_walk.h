// The checks for check_text_keys.h: what gets into the Items tab's search box, and what the game is shown of it.
//
//   CheckKeysTheGameTakes        the box where the game takes some of the keys first and no hook of the plugin's can prevent it;
//   CheckKeysStayInTheBox        with that hook: the game hears nothing of what is typed into the box, and all of the rest;
//   CheckKeysAsTheWindowCloses   the same as the window closes under a key that is held;
//   CheckHowTheKeysCame          what the log says of it.
// Included by host.cpp inside its unnamed namespace, with the other tabs' checks.
#pragma once

int g_backspacesTaken = 0, g_lettersTaken = 0;  // presses the box can only know of from the table of keys
int g_pressesKept = 0;                          // presses in the box that the game must not have seen

void KeyGoesDown(UINT key, bool repeated = false)
{
    PostMessageA(g_window, WM_KEYDOWN, key, static_cast<LPARAM>(MapVirtualKeyA(key, MAPVK_VK_TO_VSC)) << 16 | 1 | (repeated ? 1L << 30 : 0));
}

void KeyGoesUp(UINT key)
{
    PostMessageA(g_window, WM_KEYUP, key, static_cast<LPARAM>(MapVirtualKeyA(key, MAPVK_VK_TO_VSC)) << 16 | 1 | static_cast<LPARAM>(0xC0000000u));
}

// Down for `frames` frames, as a finger on a keyboard has it. 0: down and up again before the next frame.
void Strike(UINT key, int frames = 3)
{
    KeyGoesDown(key);
    RenderFrames(frames);
    KeyGoesUp(key);
    RenderFrames(4);
}

std::string InTheBox() { return LogLastWord(" matches for '", '\''); }

// What was in the box one after the other since that place in the log: "g go gol".
std::string InTheBoxSince(size_t from)
{
    const std::string text = ReadLog().substr(from), marker = " matches for '";
    std::string all;
    for (size_t at = text.find(marker); at != std::string::npos; at = text.find(marker, at + 1)) {
        const size_t begin = at + marker.size();
        all += (all.empty() ? "" : " ") + ("'" + text.substr(begin, text.find('\'', begin) - begin) + "'");
    }
    return all;
}

// With the keyboard in it. However much there is, as long as Backspace goes on taking something away.
void EmptyTheBox()
{
    for (int inVain = 0; !InTheBox().empty() && inVain < 5;) {
        const size_t before = InTheBox().size();
        PostKey(VK_END);
        PostKey(VK_BACK);
        RenderFrames(4);
        inVain = InTheBox().size() < before ? 0 : inVain + 1;
    }
}

void CheckKeysTheGameTakes()
{
    Check(BringUp("Items") && ClickLogged("ui: item search box"), "keys: Items comes up, and its search box can be clicked");
    EmptyTheBox();  // of whatever the walk has left in it
    g_hidesKeys = SetWindowsHookExA(WH_GETMESSAGE, HideKeys, nullptr, GetCurrentThreadId());  // after the plugin's, so before it in the row
    Check(g_hidesKeys != nullptr, "keys: the test can hide them from the plugin's hook");
    BYTE none[256] = {};
    SetKeyboardState(none);
    g_asTheGame = true;
    for (const UINT key : {static_cast<UINT>(VK_BACK), static_cast<UINT>(VK_LEFT), static_cast<UINT>(VK_END), static_cast<UINT>('O'), static_cast<UINT>('L')})
        g_gameTakes[key] = true;
    RenderFrames(4);

    // Letters, the third and second of them the game's own keys. Each once, whichever way it came.
    size_t from = LogEnd();
    const int typed = g_keyDowns['O'] + g_keyDowns['L'];
    for (const UINT key : {'G', 'O', 'L', 'D'})
        Strike(key);
    g_lettersTaken += 2;
    Check(InTheBoxSince(from) == "'g' 'go' 'gol' 'gold'", "keys: letters the game takes for itself get into the box, once each (%s)", InTheBoxSince(from).c_str());
    Check(g_keyDowns['O'] + g_keyDowns['L'] == typed, "keys: and the game is told nothing of them a second time (%d)", g_keyDowns['O'] + g_keyDowns['L'] - typed);

    // Backspace, and an arrow and End to move about with.
    from = LogEnd();
    Strike(VK_BACK);
    Strike(VK_LEFT);
    Strike(VK_BACK);
    Strike(VK_END);
    Strike(VK_BACK, 0);  // so short that no frame falls into it
    g_backspacesTaken += 3;
    Check(InTheBoxSince(from) == "'gol' 'gl' 'g'", "keys: Backspace, Left and End work in the box although the game takes them (%s)", InTheBoxSince(from).c_str());

    // Only the press is missing: the character comes all the same. One press, one letter.
    from = LogEnd();
    Strike('O');
    ++g_lettersTaken;
    PostMessageA(g_window, WM_CHAR, VK_BACK, static_cast<LPARAM>(MapVirtualKeyA(VK_BACK, MAPVK_VK_TO_VSC)) << 16 | 1);
    Strike(VK_BACK);
    PostMessageA(g_window, WM_CHAR, VK_BACK, static_cast<LPARAM>(MapVirtualKeyA(VK_BACK, MAPVK_VK_TO_VSC)) << 16 | 1);
    RenderFrames(4);
    g_backspacesTaken += 2;
    Check(InTheBoxSince(from) == "'go' 'g' ''", "keys: a Backspace of which only the character arrives deletes one letter (%s)", InTheBoxSince(from).c_str());

    // Shift is the game's to see but not to take, and the letter follows it.
    KeyGoesDown(VK_SHIFT);
    Strike('L');
    ++g_lettersTaken;
    KeyGoesUp(VK_SHIFT);
    Strike('O');
    ++g_lettersTaken;
    Check(InTheBox() == "Lo", "keys: with Shift such a letter is a capital, and without it is not ('%s')", InTheBox().c_str());

    // Held, it goes on deleting; let go, it stops, also when the game takes that message as well.
    g_gameTakesUp[VK_BACK] = true;
    for (const UINT key : {'G', 'G', 'G'})
        Strike(key);
    KeyGoesDown(VK_BACK);
    ++g_backspacesTaken;
    for (const ULONGLONG started = GetTickCount64(); !InTheBox().empty() && GetTickCount64() - started < 5000;)
        RenderFrame();
    Check(InTheBox().empty(), "keys: held down, Backspace empties the box ('%s')", InTheBox().c_str());
    KeyGoesUp(VK_BACK);
    RenderFrames(4);
    Strike('G');
    for (const ULONGLONG started = GetTickCount64(); GetTickCount64() - started < 600;)
        RenderFrame();
    Check(InTheBox() == "g", "keys: and it is not left down when it is let go ('%s')", InTheBox().c_str());

    // Nor when the box is left while it is held: what is typed there next would be eaten.
    KeyGoesDown(VK_BACK);
    ++g_backspacesTaken;
    RenderFrames(3);
    Strike(VK_RETURN);
    KeyGoesUp(VK_BACK);
    RenderFrames(4);
    ClickLogged("ui: item search box");
    Strike('G');
    Strike('D');
    for (const ULONGLONG started = GetTickCount64(); GetTickCount64() - started < 600;)
        RenderFrame();
    Check(InTheBox() == "gd", "keys: nor when the box was left with it held ('%s')", InTheBox().c_str());
    Strike(VK_BACK);
    ++g_backspacesTaken;

    // The same keys by message, which is how they come wherever the game has no use for them.
    ZeroMemory(g_gameTakes, sizeof(g_gameTakes));
    ZeroMemory(g_gameTakesUp, sizeof(g_gameTakesUp));
    from = LogEnd();
    Strike('O');
    Strike(VK_BACK);
    Strike('O', 0);
    Strike(VK_BACK, 0);
    Check(InTheBoxSince(from) == "'go' 'g' 'go' 'g'", "keys: and those that come by message count once as well (%s)", InTheBoxSince(from).c_str());

    // The cross at the end of the box empties it, and leaves the keyboard in it.
    from = LogEnd();
    Check(ClickLogged("ui: cross that empties the box"), "keys: while something is in the box there is a cross to empty it");
    RenderFrames(4);
    Strike('D');
    Check(InTheBoxSince(from) == "'' 'd'", "keys: it does, and what is typed next is in the box without another click (%s)", InTheBoxSince(from).c_str());
    Strike(VK_BACK);

    UnhookWindowsHookEx(g_hidesKeys);
    g_asTheGame = false;
    SetKeyboardState(none);
    RenderFrames(4);
}

// Four keys pressed, repeated and let go at random, while the box gets the keyboard and loses it again. Called with the
// keyboard in the box, and leaves it there.
void KeysAtRandomInAndOutOfTheBox()
{
    struct Key { UINT key; bool down, heard, askedFor; } keys[] = {{'A', false, false, false}, {'S', false, false, false}, {'D', false, false, false}, {'F', false, false, false}};
    unsigned state = 20261231;
    const auto random = [&state](unsigned most) { state = state * 22695477u + 1u; return (state >> 16) % most; };
    bool inTheBox = true;
    int wrong = 0, messages = 0;
    std::string first;
    const auto letGo = [&keys](Key& key) {
        key.down = false;
        if (!key.heard && !key.askedFor)
            return std::string();
        for (Key& other : keys)  // see the strafing keys, below
            other.askedFor = other.askedFor || (other.down && !other.heard);
        return "-" + NameOfKey(key.key);
    };
    const auto compare = [&](const std::string& expected) {
        RenderFrames(2);
        ++messages;
        if (g_heard != expected && wrong++ == 0)
            first = "message " + std::to_string(messages) + ": '" + g_heard + "' and not '" + expected + "'";
        g_heard.clear();
    };
    g_heard.clear();
    for (int part = 0; part < 24; ++part) {
        for (int i = 0; i < 10; ++i) {
            Key& key = keys[random(4)];
            const std::string typed = NameOfKey(key.key) + " '" + static_cast<char>(key.key + 32) + "'";
            if (!key.down) {
                key = {key.key, true, !inTheBox, false};
                g_pressesKept += inTheBox;
                KeyGoesDown(key.key);
                compare(inTheBox ? "" : "+" + typed);
            } else if (random(2) == 0) {
                KeyGoesDown(key.key, true);
                compare(inTheBox || !key.heard ? "" : "=" + typed);
            } else {
                KeyGoesUp(key.key);
                compare(letGo(key));
            }
        }
        if (inTheBox) {
            Strike(VK_RETURN);
            ++g_pressesKept;
        } else {
            ClickLogged("ui: item search box");
        }
        inTheBox = !inTheBox;
        compare("");
    }
    for (Key& key : keys) {
        if (!key.down)
            continue;
        KeyGoesUp(key.key);
        compare(letGo(key));
    }
    Check(wrong == 0, "keys: at random, in the box and out of it, the game hears what it should and nothing else (%d of %d times it did not; %s)", wrong, messages, first.c_str());
}

// Called with the keyboard in the box and nothing in that. No key is taken by the game here: it is asked what it was shown.
void CheckKeysStayInTheBox()
{
    BYTE none[256] = {};
    SetKeyboardState(none);
    g_asTheGame = true;
    RenderFrames(4);
    g_heard.clear();

    size_t from = LogEnd();
    for (const UINT key : {static_cast<UINT>('G'), static_cast<UINT>('O'), static_cast<UINT>('L'), static_cast<UINT>('D'), static_cast<UINT>(VK_BACK), static_cast<UINT>(VK_LEFT), static_cast<UINT>(VK_BACK)})
        Strike(key);
    KeyGoesDown(VK_SHIFT);
    Strike('L', 0);
    KeyGoesUp(VK_SHIFT);
    RenderFrames(4);
    g_pressesKept += 9;
    Check(InTheBoxSince(from) == "'g' 'go' 'gol' 'gold' 'gol' 'gl' 'gLl'", "keys: typed into the box, they are there once each (%s)", InTheBoxSince(from).c_str());
    Check(g_heard.empty(), "keys: and the game hears nothing of them, not even in its own look at the messages (%s)", g_heard.c_str());

    g_heard.clear();
    from = LogEnd();
    KeyGoesDown('D');
    RenderFrames(3);
    KeyGoesDown('D', true);
    KeyGoesDown('D', true);
    KeyGoesUp('D');
    RenderFrames(6);
    ++g_pressesKept;
    Check(InTheBox() == "gLdddl" && g_heard.empty(), "keys: nor of one that is held, which repeats in the box ('%s'; %s)", InTheBox().c_str(), g_heard.c_str());

    // A character beyond the plain ones has two numbers, the window's and the one the queue keeps it under.
    const char beyond = static_cast<char>(0x80);  // the euro sign in most of Windows' code pages
    WCHAR wide[2] = {};
    char expected[8] = {};
    MultiByteToWideChar(CP_ACP, 0, &beyond, 1, wide, 1);
    WideCharToMultiByte(CP_UTF8, 0, wide, 1, expected, sizeof(expected) - 1, nullptr, nullptr);
    g_heard.clear();
    PostMessageA(g_window, WM_CHAR, 0x80, 1);
    RenderFrames(4);
    Check(InTheBox() == std::string("gLddd") + expected + "l" && g_heard.empty(), "keys: a character beyond the plain ones arrives as what it is ('%s'; %s)", InTheBox().c_str(), g_heard.c_str());

    // Pressed in the box and held as that loses the keyboard: none of it is the game's.
    g_heard.clear();
    KeyGoesDown('D');
    RenderFrames(2);
    Strike(VK_RETURN);
    KeyGoesDown('D', true);
    RenderFrames(2);
    KeyGoesUp('D');
    RenderFrames(4);
    g_pressesKept += 2;
    Check(g_heard.empty(), "keys: one pressed in the box and let go after the box was left is kept from the game to its end (%s)", g_heard.c_str());

    // Without the box the game sees what it always has, with the window open as well. (What it has no use for is the window's.)
    g_heard.clear();
    const int told = g_keyDowns['N'];
    Strike('N');
    Check(g_heard == "+N 'n' -N" && g_keyDowns['N'] == told, "keys: with the window open and nothing to type into, the game looks at each key as it always has (%s)", g_heard.c_str());

    // Pressed before the box gets the keyboard, let go in it.
    g_heard.clear();
    KeyGoesDown('D');
    RenderFrames(2);
    ClickLogged("ui: item search box");
    KeyGoesDown('D', true);
    RenderFrames(2);
    KeyGoesUp('D');
    RenderFrames(4);
    Check(g_heard == "+D 'd' -D", "keys: one the game saw go down is let go for it, though the box has the keyboard by then (%s)", g_heard.c_str());

    // The real game, told that a strafing key is let go, asks Windows whether another of them is down, and strafes on that
    // way until it is told of the end of that one. So a key typed over it ends for the game too.
    Strike(VK_RETURN);
    ++g_pressesKept;
    g_heard.clear();
    KeyGoesDown('A');
    RenderFrames(2);
    ClickLogged("ui: item search box");
    KeyGoesDown('D');
    RenderFrames(2);
    KeyGoesUp('A');
    RenderFrames(2);
    KeyGoesDown('D', true);
    RenderFrames(2);
    KeyGoesUp('D');
    RenderFrames(4);
    ++g_pressesKept;
    Check(g_heard == "+A 'a' -A -D", "keys: one that was down in the box as the game was told of another's end is let go for it as well (%s)", g_heard.c_str());

    // Alt and a key are the game's and Windows', whoever has the keyboard.
    g_heard.clear();
    const LPARAM withAlt = static_cast<LPARAM>(MapVirtualKeyA('X', MAPVK_VK_TO_VSC)) << 16 | 1 | (1L << 29);
    const int before = g_sysDowns['X'];
    PostMessageA(g_window, WM_SYSKEYDOWN, 'X', withAlt);
    PostMessageA(g_window, WM_SYSKEYUP, 'X', withAlt | static_cast<LPARAM>(0xC0000000u));
    RenderFrames(4);
    Check(g_heard == "+X -X" && g_sysDowns['X'] == before + 1, "keys: Alt and a key go to the game with the keyboard in the box (%s)", g_heard.c_str());

    // How much that leaves in the box depends on how fast the frames come: two clicks into it within 0.3 seconds are a
    // double click, which selects what is there, and the next letter takes its place. So it is filled up here.
    KeysAtRandomInAndOutOfTheBox();
    for (int i = 0; i < 80; ++i)
        PostMessageA(g_window, WM_CHAR, 'x', 1);
    RenderFrames(4);
    const size_t full = InTheBox().size();
    EmptyTheBox();
    const size_t left = InTheBox().size();
    Strike('G');
    ++g_pressesKept;
    Check(full == 63 && left == 0 && InTheBox() == "g", "keys: after all that the box still takes them: Backspace empties it when it is full, and a letter is there once (%zu, then %zu, then '%s')", full, left, InTheBox().c_str());
    Strike(VK_BACK);

    g_asTheGame = false;
    SetKeyboardState(none);
    RenderFrames(4);
}

// With the window closed, `opens` openings behind it, and Diagnostics the page it was closed on. Leaves it so, with the
// pointer at that place. How many times it opened the window.
int CheckKeysAsTheWindowCloses(int opens, float x, float y)
{
    const int before = opens;
    BYTE none[256] = {};
    SetKeyboardState(none);
    g_script.dx = g_script.dy = 0;
    g_asTheGame = true;

    g_heard.clear();
    int told = g_keyDowns['N'];
    Strike('N');
    Check(g_heard == "+N 'n' -N" && g_keyDowns['N'] == told + 1, "keys: with the window closed they are the game's, all the way (%s)", g_heard.c_str());

    // Both presses are in the queue before the window has gone, and what they type comes after it.
    Check(OpenOverlay(++opens) && BringUp("Items"), "keys: the window opens on Items, whose box has the keyboard");
    RenderFrames(4);
    g_heard.clear();
    KeyGoesDown('O');
    KeyGoesDown(VK_ESCAPE);
    RenderFrames(3);
    KeyGoesDown(VK_ESCAPE, true);
    KeyGoesUp(VK_ESCAPE);
    KeyGoesUp('O');
    RenderFrames(4);
    Check(LogCount("] overlay closed\r") == opens && g_heard.empty(), "keys: Esc in the box closes the window, and the game hears nothing of it nor of the key before it (%s)", g_heard.c_str());

    Check(OpenOverlay(++opens) && ClickLogged("ui: item search box"), "keys: and again, with a click into the box");
    KeyGoesDown('O');
    RenderFrames(3);
    g_heard.clear();
    Strike(VK_F11);
    KeyGoesDown('O', true);
    RenderFrames(2);
    KeyGoesUp('O');
    RenderFrames(4);
    Check(LogCount("] overlay closed\r") == opens && g_heard == "+F11 -F11", "keys: the hotkey closes it too, over a key held in the box, of which the game hears nothing (%s)", g_heard.c_str());
    g_heard.clear();
    told = g_keyDowns['O'];
    Strike('O');
    Check(g_heard == "+O 'o' -O" && g_keyDowns['O'] == told + 1, "keys: the next press of that key is the game's (%s)", g_heard.c_str());

    Check(OpenOverlay(++opens) && ClickLogged("ui: item search box"), "keys: the window opens once more");
    EmptyTheBox();
    Check(ClickLogged("ui: tab 'Diagnostics'"), "keys: and is brought back to Diagnostics");
    MovePointerTo(x, y);
    Check(CloseOverlayWithEscape(opens), "keys: Esc closes it");
    g_asTheGame = false;
    SetKeyboardState(none);
    RenderFrames(4);
    return opens - before;
}

// Once the window has closed: the log says how the keys came.
void CheckHowTheKeysCame()
{
    const std::string said = LogLastLine("measure (closed): keys for a text box: ");
    int byMessage = 0, without = 0, others = 0, othersWithout = 0, letters = 0, lettersWithout = 0, characters = 0, late = 0, kept = 0;
    const int found = sscanf(said.c_str(), "Backspace %d by message and %d without; other editing keys %d and %d; keys that type %d and %d; Backspace characters without the key %d; messages that came late %d; kept from the game %d",
                             &byMessage, &without, &others, &othersWithout, &letters, &lettersWithout, &characters, &late, &kept);
    Check(found >= 8 && byMessage >= 3 && without == g_backspacesTaken && othersWithout == 2 && letters >= 8 && lettersWithout == g_lettersTaken && characters == 2 && late == 0,
          "keys: the log says how many came by message and how many did not (%s; taken here: Backspace %d, letters %d)", said.c_str(), g_backspacesTaken, g_lettersTaken);
    Check(found == 9 && kept >= g_pressesKept && g_pressesKept > 20, "keys: and how many of them were kept from the game (%d; at least %d here)", kept, g_pressesKept);
}
