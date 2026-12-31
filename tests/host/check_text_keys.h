// Typing into a text box in a game with a message loop like the real one's. It looks at the queue without taking anything from
// it, then takes the message, and shows it to the game first: a press the game makes use of is neither made into a character
// nor passed on to the window. Windows has that key down in the thread's table of keys all the same, from the moment the loop
// takes the message out of the queue. The keys here are posted, which leaves that table alone, so the loop below writes into
// it what Windows would. What the game was shown is written down.
// Included by host.cpp inside its unnamed namespace, before PumpMessages; the checks are in check_text_keys_walk.h.
#pragma once

bool g_asTheGame = false;     // the loop keeps the table of keys, and the game takes what is named here
bool g_gameTakes[256] = {};   // the press of these, with its repeats
bool g_gameTakesUp[256] = {}; // and the release as well, as the game's box for a quantity does
std::string g_heard;          // what the game was shown of the keyboard: "+N 'n' =N -N" is N pressed, its character, a repeat, let go

bool IsKeyMessage(UINT message) { return message >= WM_KEYFIRST && message <= WM_SYSDEADCHAR; }

std::string NameOfKey(WPARAM key)
{
    switch (key) {
    case VK_BACK:   return "Back";
    case VK_RETURN: return "Enter";
    case VK_ESCAPE: return "Esc";
    case VK_LEFT:   return "Left";
    case VK_SHIFT:  return "Shift";
    case VK_F11:    return "F11";
    default:        return (key >= 'A' && key <= 'Z') || (key >= '0' && key <= '9') ? std::string(1, static_cast<char>(key)) : "key " + std::to_string(key);
    }
}

// What Windows writes into the table as the loop takes this message.
void NoteInTheTable(const MSG& msg)
{
    if (!g_asTheGame || (msg.message != WM_KEYDOWN && msg.message != WM_KEYUP) || msg.wParam > 255)
        return;
    BYTE table[256] = {};
    GetKeyboardState(table);
    table[msg.wParam] = msg.message == WM_KEYDOWN ? 0x80 : 0;
    SetKeyboardState(table);
}

// Whether the message goes no further than the game's own look at it.
bool TakenByTheGame(const MSG& msg)
{
    if (!g_asTheGame || !IsKeyMessage(msg.message))
        return false;
    const bool down = msg.message == WM_KEYDOWN || msg.message == WM_SYSKEYDOWN, up = msg.message == WM_KEYUP || msg.message == WM_SYSKEYUP;
    if (down || up)
        g_heard += (g_heard.empty() ? "" : " ") + std::string(up ? "-" : (msg.lParam & (1L << 30)) != 0 ? "=" : "+") + NameOfKey(msg.wParam);
    else if (msg.message == WM_CHAR)
        g_heard += (g_heard.empty() ? "'" : " '") + (msg.wParam >= 32 && msg.wParam < 127 ? std::string(1, static_cast<char>(msg.wParam)) : std::to_string(msg.wParam)) + "'";
    return msg.wParam < 256 && ((msg.message == WM_KEYDOWN && g_gameTakes[msg.wParam]) || (msg.message == WM_KEYUP && g_gameTakesUp[msg.wParam]));
}

// A hook of somebody else's in front of the plugin's, which lets it see nothing of the keyboard: what is left to the plugin
// then is what it has where Windows refuses it a hook. The loop gets the message all the same.
HHOOK g_hidesKeys = nullptr;
MSG g_hidden = {};

LRESULT CALLBACK HideKeys(int code, WPARAM wParam, LPARAM lParam)
{
    MSG* const msg = reinterpret_cast<MSG*>(lParam);
    if (code == HC_ACTION && (wParam & PM_REMOVE) != 0 && IsKeyMessage(msg->message)) {
        g_hidden = *msg;
        msg->message = WM_NULL;
    }
    return CallNextHookEx(nullptr, code, wParam, lParam);
}

void BringBackHidden(MSG* msg)
{
    if (g_hidden.message != WM_NULL)
        *msg = g_hidden;
    g_hidden.message = WM_NULL;
}
