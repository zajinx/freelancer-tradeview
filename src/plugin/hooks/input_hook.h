#pragma once

#include <windows.h>

struct ImGuiIO;

namespace tv::input {

// Called on the first rendered frame.
//
// Window procedure: the game's window is subclassed so the hotkey can toggle the overlay and, while
// it is open, keyboard and mouse messages go to Dear ImGui instead of the game. (A key the game makes use
// of in its message loop is not among them: the game has acted on it before the window could hear of it.)
//
// Message loop: from the first time a text box of ours has the keyboard there is a WH_GETMESSAGE hook on the
// thread of the game's window, and on no other. While such a box has the keyboard, what is typed goes to it and
// the game's loop hears nothing of that; at any other time the hook passes everything on as it is.
//
// Mouse: Freelancer reads the mouse through DirectInput, not window messages. The two read methods
// (GetDeviceState, GetDeviceData) are redirected by replacing their entries in dinput8.dll's device
// method table, which every device shares. While the overlay is open the real call still runs, its
// movement drives our own pointer, and the game is handed empty data.
//
// No code is patched. That matters here: ReShade replaces the same two entries and looks its hook
// up by the entry's address, and on some machines security software redirects them too. Replacing
// the entry again simply puts TradeView in front, and each layer still calls the one behind it.
void Install(HWND window);

// A new device may come with a different window.
void OnWindowChanged(HWND window);

// Once per rendered frame: the hotkey is also polled, in case its key message never reaches the window.
void OnFrame();

void OnOverlayOpenChanged(bool open);

// The overlay has come to its end, or draws nothing for now: the hook on the message loop is not to outlast it.
void RemoveKeyHook();

// Feeds this frame's pointer position, buttons and wheel to Dear ImGui: from what the game read of its mouse, or, where that
// cannot be listened to, from the cursor of Windows (watched_buttons.h). The game keeps receiving the mouse then.
void FeedMouse(ImGuiIO& io, float width, float height);

// Once a frame, with the window's lock held; without a box of ours that has the keyboard it does nothing. Sees to it that
// the hook on the message loop is there, and hands Dear ImGui the keys pressed for the box that no message told of, because the
// game made use of them first all the same (text_keys.h).
void FeedKeys(ImGuiIO& io);

const char* MouseSourceName();

// Where our own pointer is, in back buffer pixels. False while the pointer follows the cursor of Windows.
bool PointerPosition(float* x, float* y);

struct Stats {
    unsigned mouseStateReads = 0;    // GetDeviceState calls on a mouse device
    unsigned mouseDataReads = 0;     // GetDeviceData calls on a mouse device
    unsigned mouseStateSize = 0;     // bytes the game asks GetDeviceState for
    unsigned keyboardReads = 0;      // either call on a keyboard device
    unsigned mouseMoveMessages = 0;  // WM_MOUSEMOVE seen by the window procedure
    unsigned rawInputMessages = 0;   // WM_INPUT
    unsigned keyDownMessages = 0;    // WM_KEYDOWN
    unsigned charMessages = 0;       // WM_CHAR
    unsigned long windowThread = 0;  // thread the window's messages arrive on
    // Presses while a text box of ours had the keyboard, repeats not counted: those a message told of, and those only the
    // thread's table of keys did.
    unsigned backspaces = 0, backspacesMissed = 0;
    unsigned edits = 0, editsMissed = 0;      // Delete, Left, Right, Home, End, Enter, Tab
    unsigned letters = 0, lettersMissed = 0;  // every key that types something
    unsigned bareBackspaces = 0;              // Backspace characters whose key no message told of
    unsigned lateMessages = 0;                // key messages of presses that had been handed over already
    unsigned keptFromGame = 0;                // presses the game's message loop was not shown
};
const Stats& GetStats();

}  // namespace tv::input
