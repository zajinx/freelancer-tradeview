#pragma once

#include <windows.h>

struct ImGuiIO;

namespace tv::input {

// Called on the first rendered frame.
//
// Window procedure: the game's window is subclassed so the hotkey can toggle the overlay and, while
// it is open, keyboard and mouse messages go to Dear ImGui instead of the game.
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

// Feeds this frame's pointer position, buttons and wheel to Dear ImGui (DirectInput source only).
void FeedMouse(ImGuiIO& io, float width, float height);

const char* MouseSourceName();

// Where our own pointer is, in back buffer pixels. False while the pointer follows window messages.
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
};
const Stats& GetStats();

}  // namespace tv::input
