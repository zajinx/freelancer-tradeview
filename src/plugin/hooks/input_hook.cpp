#include "input_hook.h"

#ifndef DIRECTINPUT_VERSION
#define DIRECTINPUT_VERSION 0x0800
#endif
#include <dinput.h>

#include "config.h"
#include "iat.h"
#include "imgui.h"
#include "imgui_impl_win32.h"
#include "log.h"
#include "render/overlay.h"
#include "stack.h"
#include "text_keys.h"
#include "watched_buttons.h"

// Declared here as the backend's header asks: it keeps <windows.h> out of that header.
extern IMGUI_IMPL_API LRESULT ImGui_ImplWin32_WndProcHandler(HWND hWnd, UINT msg, WPARAM wParam, LPARAM lParam);

namespace tv::input {
namespace {

// ---------------------------------------------------------------------------------------------
// Shared state
// ---------------------------------------------------------------------------------------------
CRITICAL_SECTION g_lock;  // guards everything the DirectInput hooks share with the frame
bool g_lockReady = false;

Stats g_stats;
HWND g_window = nullptr;
bool g_pressToggled = false;  // the current press of the hotkey has already toggled the overlay
bool g_loggedPolledHotkey = false;

struct Locked {
    Locked() { EnterCriticalSection(&g_lock); }
    ~Locked() { LeaveCriticalSection(&g_lock); }
};

// ---------------------------------------------------------------------------------------------
// DirectInput
// ---------------------------------------------------------------------------------------------
enum : unsigned {
    kSlotGetDeviceState = 9,
    kSlotGetDeviceData = 10,
};

using DirectInput8Create_t = HRESULT (WINAPI*)(HINSTANCE, DWORD, REFIID, LPVOID*, LPUNKNOWN);
using GetDeviceState_t = HRESULT (STDMETHODCALLTYPE*)(IDirectInputDevice8A*, DWORD, LPVOID);
using GetDeviceData_t = HRESULT (STDMETHODCALLTYPE*)(IDirectInputDevice8A*, DWORD, LPDIDEVICEOBJECTDATA, LPDWORD, DWORD);

GetDeviceState_t g_previousGetDeviceState = nullptr;
GetDeviceData_t g_previousGetDeviceData = nullptr;
bool g_directInputHooked = false;

enum class Kind : unsigned char { Unknown, Mouse, Keyboard, Other };

struct DeviceInfo {
    IDirectInputDevice8A* device = nullptr;
    Kind  kind = Kind::Unknown;
    bool  relative = true;   // axis values are movement since the last read (the usual mouse setup)
    DWORD checked = 0;       // tick of the last classification
    long  last[3] = {};      // absolute axes only: last raw position
    bool  haveLast = false;
    long  hidden[3] = {};    // absolute axes only: movement kept from the game while the overlay was open
};
DeviceInfo g_devices[8];
const DWORD kRecheckMs = 5000;  // a freed device's address can be reused by a different one

// What the hooks have collected for the overlay since the last frame.
long g_pendingX = 0, g_pendingY = 0, g_pendingWheel = 0;
struct ButtonEvent { unsigned char button; bool down; };
ButtonEvent g_events[32];
unsigned g_eventCount = 0;
unsigned g_uiButtons = 0;      // what the overlay has been told is held
unsigned g_polledButtons = 0;  // buttons down according to the last GetDeviceState
unsigned g_gameButtons = 0;    // buttons the game believes are down, from buffered data it was given
unsigned g_holdMask = 0;       // buttons that were down when the overlay closed: hidden until let go
bool g_bufferedSeen = false;   // buffered data has delivered entries, so it is the movement source
DWORD g_lastMouseRead = 0;     // tick of the game's last mouse read
bool g_mouseReadSeen = false;  // ...which only means something once there has been one
bool g_loggedStateRead = false, g_loggedDataRead = false, g_loggedKeyboard = false;

bool g_useDirectInput = false;  // the overlay's pointer comes from DirectInput (else from the cursor of Windows)
unsigned g_sourceChangesLogged = 0;
float g_pointerX = 0.0f, g_pointerY = 0.0f;
WatchedButtons g_watchedButtons;  // of the mouse, while the pointer is the cursor of Windows
bool g_pointerPlaced = false;

DeviceInfo* Classify(IDirectInputDevice8A* device)  // g_lock held
{
    const DWORD now = GetTickCount();
    DeviceInfo* entry = nullptr;
    DeviceInfo* oldest = &g_devices[0];
    for (DeviceInfo& candidate : g_devices) {
        if (candidate.device == device) {
            if (now - candidate.checked < kRecheckMs)
                return &candidate;
            entry = &candidate;
            break;
        }
        if (candidate.device == nullptr) {
            if (entry == nullptr)
                entry = &candidate;
        } else if (now - candidate.checked > now - oldest->checked) {
            oldest = &candidate;
        }
    }
    if (entry == nullptr)
        entry = oldest;

    Kind kind = Kind::Other;
    DIDEVICEINSTANCEA instance = {};
    instance.dwSize = sizeof(instance);
    if (SUCCEEDED(device->GetDeviceInfo(&instance))) {
        const BYTE type = GET_DIDEVICE_TYPE(instance.dwDevType);
        if (type == DI8DEVTYPE_MOUSE)
            kind = Kind::Mouse;
        else if (type == DI8DEVTYPE_KEYBOARD)
            kind = Kind::Keyboard;
    }

    bool relative = true;
    if (kind == Kind::Mouse) {
        DIPROPDWORD mode = {};
        mode.diph.dwSize = sizeof(DIPROPDWORD);
        mode.diph.dwHeaderSize = sizeof(DIPROPHEADER);
        mode.diph.dwObj = 0;
        mode.diph.dwHow = DIPH_DEVICE;
        if (SUCCEEDED(device->GetProperty(DIPROP_AXISMODE, &mode.diph)))
            relative = mode.dwData == DIPROPAXISMODE_REL;
    }

    if (entry->device != device || entry->kind != kind || entry->relative != relative) {
        *entry = DeviceInfo();
        entry->device = device;
        entry->kind = kind;
        entry->relative = relative;
    }
    entry->checked = now;
    return entry;
}

void QueueButton(unsigned button, bool down)  // g_lock held
{
    if (button >= 5)
        return;  // Dear ImGui tracks five buttons
    const unsigned bit = 1u << button;
    if (((g_uiButtons & bit) != 0) == down)
        return;
    g_uiButtons = down ? (g_uiButtons | bit) : (g_uiButtons & ~bit);
    if (g_eventCount < sizeof(g_events) / sizeof(g_events[0]))
        g_events[g_eventCount++] = ButtonEvent{static_cast<unsigned char>(button), down};
}

void OnMouseState(DeviceInfo* info, void* data, DWORD size)  // g_lock held, the real call succeeded
{
    DIMOUSESTATE2* state = static_cast<DIMOUSESTATE2*>(data);  // DIMOUSESTATE is its first 16 bytes
    const unsigned buttonCount = size >= sizeof(DIMOUSESTATE2) ? 8u : 4u;

    long* axes[3] = {&state->lX, &state->lY, &state->lZ};
    long delta[3] = {};
    for (int i = 0; i < 3; ++i) {
        if (info->relative) {
            delta[i] = *axes[i];
        } else {
            delta[i] = info->haveLast ? *axes[i] - info->last[i] : 0;
            info->last[i] = *axes[i];
        }
    }
    info->haveLast = true;

    unsigned down = 0;
    for (unsigned i = 0; i < buttonCount; ++i)
        if (state->rgbButtons[i] & 0x80)
            down |= 1u << i;
    g_polledButtons = down;

    if (overlay::IsOpen()) {
        if (!g_bufferedSeen) {
            g_pendingX += delta[0];
            g_pendingY += delta[1];
            g_pendingWheel += delta[2];
            for (unsigned i = 0; i < buttonCount; ++i)
                QueueButton(i, (down & (1u << i)) != 0);
        }
        // The game gets a mouse that is not moving and has nothing pressed.
        for (int i = 0; i < 3; ++i) {
            if (info->relative) {
                *axes[i] = 0;
            } else {
                info->hidden[i] += delta[i];
                *axes[i] -= info->hidden[i];
            }
        }
        for (unsigned i = 0; i < buttonCount; ++i)
            state->rgbButtons[i] = 0;
        return;
    }

    if (!info->relative)
        for (int i = 0; i < 3; ++i)
            *axes[i] -= info->hidden[i];  // carry on from where the game last saw the mouse

    // A button still held from the moment the overlay closed must not turn into a click in the game.
    g_holdMask &= down;
    for (unsigned i = 0; i < buttonCount; ++i)
        if (g_holdMask & (1u << i))
            state->rgbButtons[i] = 0;
}

HRESULT OnMouseData(DeviceInfo* info, HRESULT result, DWORD objectSize, DIDEVICEOBJECTDATA* data,
                    DWORD* count, DWORD capacity, DWORD flags)  // g_lock held, the real call succeeded
{
    const bool peek = (flags & DIGDD_PEEK) != 0;
    const bool open = overlay::IsOpen();

    if (!peek) {
        for (DWORD i = 0; i < *count; ++i) {
            const DIDEVICEOBJECTDATA* entry =
                reinterpret_cast<const DIDEVICEOBJECTDATA*>(reinterpret_cast<const BYTE*>(data) + static_cast<size_t>(i) * objectSize);
            const DWORD offset = entry->dwOfs;
            if (offset == DIMOFS_X || offset == DIMOFS_Y || offset == DIMOFS_Z) {
                const int axis = static_cast<int>(offset / 4);
                long delta = static_cast<long>(entry->dwData);
                if (!info->relative) {
                    delta = info->haveLast ? delta - info->last[axis] : 0;
                    info->last[axis] = static_cast<long>(entry->dwData);
                }
                if (open) {
                    if (axis == 0) g_pendingX += delta;
                    else if (axis == 1) g_pendingY += delta;
                    else g_pendingWheel += delta;
                }
            } else if (offset >= DIMOFS_BUTTON0 && offset <= DIMOFS_BUTTON7) {
                const unsigned button = offset - DIMOFS_BUTTON0;
                const bool down = (entry->dwData & 0x80) != 0;
                if (open)
                    QueueButton(button, down);
                else
                    g_gameButtons = down ? (g_gameButtons | (1u << button)) : (g_gameButtons & ~(1u << button));
            }
        }
        if (*count > 0) {
            g_bufferedSeen = true;
            if (!info->relative)
                info->haveLast = true;
        }
    }

    if (!open)
        return result;

    // Nothing happened as far as the game is concerned, except that it lets go of whatever it
    // still believes is held (otherwise that button would stay "down" for as long as we are open).
    DWORD written = 0;
    if (!peek) {
        for (unsigned button = 0; button < 8 && written < capacity; ++button) {
            if ((g_gameButtons & (1u << button)) == 0)
                continue;
            DIDEVICEOBJECTDATA* entry =
                reinterpret_cast<DIDEVICEOBJECTDATA*>(reinterpret_cast<BYTE*>(data) + static_cast<size_t>(written) * objectSize);
            ZeroMemory(entry, objectSize);
            entry->dwOfs = DIMOFS_BUTTON0 + button;
            entry->dwData = 0;
            entry->dwTimeStamp = GetTickCount();
            g_gameButtons &= ~(1u << button);
            ++written;
        }
    }
    *count = written;
    return DI_OK;
}

void OnStateRead(IDirectInputDevice8A* self, HRESULT result, DWORD size, void* data)  // g_lock held
{
    DeviceInfo* info = Classify(self);
    if (info->kind == Kind::Mouse) {
        ++g_stats.mouseStateReads;
        g_stats.mouseStateSize = size;
        g_lastMouseRead = GetTickCount();
        g_mouseReadSeen = true;
        if (!g_loggedStateRead) {
            g_loggedStateRead = true;
            Log("input: the game polls a DirectInput mouse with GetDeviceState (%lu bytes, %s axes), first result 0x%08lX",
                size, info->relative ? "relative" : "absolute", static_cast<unsigned long>(result));
        }
        if (SUCCEEDED(result) && data != nullptr && size >= sizeof(DIMOUSESTATE)) {
            if (g_cfg.testFaultStack == 3 && static_cast<const DIMOUSESTATE*>(data)->lZ != 0)
                RunOutOfStack("the game's look at its mouse");  // when the test turns the wheel
            OnMouseState(info, data, size);
        }
    } else if (info->kind == Kind::Keyboard) {
        ++g_stats.keyboardReads;
        if (!g_loggedKeyboard) {
            g_loggedKeyboard = true;
            Log("input: the game also reads a DirectInput keyboard (GetDeviceState, %lu bytes)", size);
        }
        if (SUCCEEDED(result) && data != nullptr && overlay::IsOpen())
            ZeroMemory(data, size);  // no key is down while the overlay has the keyboard
    }
}

HRESULT OnDataRead(IDirectInputDevice8A* self, HRESULT result, DWORD objectSize, DIDEVICEOBJECTDATA* data,
                   DWORD* count, DWORD capacity, DWORD flags)  // g_lock held
{
    DeviceInfo* info = Classify(self);
    const bool usable = SUCCEEDED(result) && data != nullptr && count != nullptr && objectSize >= 8;
    if (info->kind == Kind::Mouse) {
        ++g_stats.mouseDataReads;
        g_lastMouseRead = GetTickCount();
        g_mouseReadSeen = true;
        if (!g_loggedDataRead) {
            g_loggedDataRead = true;
            Log("input: the game reads a DirectInput mouse with GetDeviceData (buffered, %lu bytes per entry, %s axes), first result 0x%08lX",
                objectSize, info->relative ? "relative" : "absolute", static_cast<unsigned long>(result));
        }
        if (g_cfg.testFaultStack == 4 && usable && *count > 0)
            RunOutOfStack("the game's reading of its mouse");  // when the test has something in the buffer
        if (usable)
            result = OnMouseData(info, result, objectSize, data, count, capacity, flags);
    } else if (info->kind == Kind::Keyboard) {
        ++g_stats.keyboardReads;
        if (!g_loggedKeyboard) {
            g_loggedKeyboard = true;
            Log("input: the game also reads a DirectInput keyboard (GetDeviceData, buffered)");
        }
        if (usable && overlay::IsOpen()) {
            *count = 0;
            result = DI_OK;
        }
    }
    return result;
}

int CrashFilter(unsigned long code);  // further down, with the window procedure

bool g_readsFaulted = false;  // one of the two below has faulted: from then on they only pass on

HRESULT STDMETHODCALLTYPE Hook_GetDeviceState(IDirectInputDevice8A* self, DWORD size, LPVOID data)
{
    const HRESULT result = g_previousGetDeviceState(self, size, data);
    if (g_readsFaulted)
        return result;
    __try {
        EnterCriticalSection(&g_lock);  // by hand: a fault runs no destructors
        __try {
            OnStateRead(self, result, size, data);
        } __finally {
            LeaveCriticalSection(&g_lock);
        }
    } __except (CrashFilter(GetExceptionCode())) {
        TidyStack(GetExceptionCode());
        overlay::OnCaught(GetExceptionCode());
        g_readsFaulted = true;
    }
    return result;
}

HRESULT STDMETHODCALLTYPE Hook_GetDeviceData(IDirectInputDevice8A* self, DWORD objectSize, LPDIDEVICEOBJECTDATA data,
                                             LPDWORD count, DWORD flags)
{
    const DWORD capacity = count != nullptr ? *count : 0;
    HRESULT result = g_previousGetDeviceData(self, objectSize, data, count, flags);
    if (g_readsFaulted)
        return result;
    __try {
        EnterCriticalSection(&g_lock);
        __try {
            result = OnDataRead(self, result, objectSize, data, count, capacity, flags);
        } __finally {
            LeaveCriticalSection(&g_lock);
        }
    } __except (CrashFilter(GetExceptionCode())) {
        TidyStack(GetExceptionCode());
        overlay::OnCaught(GetExceptionCode());
        g_readsFaulted = true;
    }
    return result;
}

void InstallDirectInputHooks()
{
    HMODULE dinput8 = GetModuleHandleA("dinput8.dll");
    if (dinput8 == nullptr) {
        Log("input: dinput8.dll is not loaded, so the game does not use DirectInput; the pointer follows the cursor of Windows");
        return;
    }
    const DirectInput8Create_t create =
        reinterpret_cast<DirectInput8Create_t>(GetProcAddress(dinput8, "DirectInput8Create"));
    if (create == nullptr) {
        Log("input: dinput8.dll has no DirectInput8Create; the pointer follows the cursor of Windows");
        return;
    }

    // A device of our own, used only to learn where dinput8.dll keeps the method table that all
    // its devices share. It is never acquired and is released again a few lines down.
    IDirectInput8A* factory = nullptr;
    HRESULT hr = create(GetModuleHandleA(nullptr), DIRECTINPUT_VERSION, IID_IDirectInput8A,
                        reinterpret_cast<void**>(&factory), nullptr);
    if (FAILED(hr) || factory == nullptr) {
        Log("input: DirectInput8Create failed (0x%08lX); the pointer follows the cursor of Windows", static_cast<unsigned long>(hr));
        return;
    }
    IDirectInputDevice8A* device = nullptr;
    hr = factory->CreateDevice(GUID_SysMouse, &device, nullptr);
    if (FAILED(hr) || device == nullptr) {
        Log("input: could not create a DirectInput mouse device (0x%08lX); the pointer follows the cursor of Windows", static_cast<unsigned long>(hr));
        factory->Release();
        return;
    }

    void** table = *reinterpret_cast<void***>(device);
    char tableWhere[96], stateWhere[96], dataWhere[96];
    Log("input: DirectInput device method table at %s; GetDeviceState -> %s, GetDeviceData -> %s",
        DescribeAddress(table, tableWhere, sizeof(tableWhere)),
        DescribeAddress(table[kSlotGetDeviceState], stateWhere, sizeof(stateWhere)),
        DescribeAddress(table[kSlotGetDeviceData], dataWhere, sizeof(dataWhere)));

    // Only dinput8.dll's own table is written to. If something handed us a wrapper object instead,
    // its table belongs to that other component and is left alone. A dinput8.dll in the game's folder, as mods
    // have themselves loaded, mostly hands on what Windows' own makes: then the table is that one's, and as good.
    if (!AddressInDllNamed(table + kSlotGetDeviceState, "dinput8.dll") || !AddressInDllNamed(table + kSlotGetDeviceData, "dinput8.dll")) {
        Log("input: that table is not inside dinput8.dll, so it is left alone; the pointer follows the cursor of Windows");
    } else {
        void* previousState = nullptr;
        void* previousData = nullptr;
        const bool stateOk = WritePointer(table + kSlotGetDeviceState, reinterpret_cast<void*>(&Hook_GetDeviceState),
                                          reinterpret_cast<void**>(&g_previousGetDeviceState));
        previousState = reinterpret_cast<void*>(g_previousGetDeviceState);
        bool dataOk = false;
        if (stateOk) {
            dataOk = WritePointer(table + kSlotGetDeviceData, reinterpret_cast<void*>(&Hook_GetDeviceData),
                                  reinterpret_cast<void**>(&g_previousGetDeviceData));
            previousData = reinterpret_cast<void*>(g_previousGetDeviceData);
        }
        if (stateOk && dataOk) {
            g_directInputHooked = true;
            Log("hook: DirectInput GetDeviceState and GetDeviceData now go through TradeView first");
        } else if (stateOk) {
            // Put the first entry back rather than run half-hooked.
            void* ours = nullptr;
            WritePointer(table + kSlotGetDeviceState, previousState, &ours);
            Log("hook: could not redirect DirectInput GetDeviceData (error %lu); the pointer follows the cursor of Windows", GetLastError());
        } else {
            Log("hook: could not redirect DirectInput GetDeviceState (error %lu); the pointer follows the cursor of Windows", GetLastError());
        }
        (void)previousData;
    }

    device->Release();
    factory->Release();
}

bool WantDirectInputSource()
{
    if (!g_directInputHooked)
        return false;
    if (g_cfg.mouseMode == MouseMode::DirectInput)
        return true;
    // auto: only if the game is in fact reading the mouse that way right now
    return g_mouseReadSeen && GetTickCount() - g_lastMouseRead < 1000;
}

void UpdateSource(const char* when)
{
    const bool wanted = WantDirectInputSource();
    if (wanted == g_useDirectInput && g_sourceChangesLogged != 0)
        return;
    g_useDirectInput = wanted;
    if (g_sourceChangesLogged < 6) {
        ++g_sourceChangesLogged;
        Log("input: pointer driven by %s (%s)", MouseSourceName(), when);
    }
}

// ---------------------------------------------------------------------------------------------
// Window procedure
// ---------------------------------------------------------------------------------------------
struct Subclass {
    HWND    window = nullptr;
    WNDPROC original = nullptr;
    bool    unicode = false;
};
Subclass g_subclasses[4];

LRESULT CALLBACK WindowProc(HWND window, UINT message, WPARAM wParam, LPARAM lParam);

Subclass* FindSubclass(HWND window)
{
    for (Subclass& entry : g_subclasses)
        if (entry.window == window)
            return &entry;
    return nullptr;
}

bool SubclassWindow(HWND window)
{
    if (window == nullptr || !IsWindow(window))
        return false;
    DWORD process = 0;
    GetWindowThreadProcessId(window, &process);
    if (process != GetCurrentProcessId())
        return false;
    if (FindSubclass(window) != nullptr)
        return true;

    Subclass* entry = FindSubclass(nullptr);
    if (entry == nullptr)
        return false;

    // The entry is complete before the window starts using our procedure, in case its messages
    // are handled on another thread.
    const bool unicode = IsWindowUnicode(window) != FALSE;
    entry->unicode = unicode;
    entry->original = reinterpret_cast<WNDPROC>(unicode ? GetWindowLongPtrW(window, GWLP_WNDPROC)
                                                        : GetWindowLongPtrA(window, GWLP_WNDPROC));
    entry->window = window;

    SetLastError(0);
    const LONG_PTR ours = reinterpret_cast<LONG_PTR>(&WindowProc);
    const LONG_PTR previous = unicode ? SetWindowLongPtrW(window, GWLP_WNDPROC, ours)
                                      : SetWindowLongPtrA(window, GWLP_WNDPROC, ours);
    if (previous == 0) {
        Log("hook: could not take over the window procedure of %p (error %lu); the hotkey will be polled instead",
            static_cast<void*>(window), GetLastError());
        *entry = Subclass();
        return false;
    }
    entry->original = reinterpret_cast<WNDPROC>(previous);
    Log("hook: window %p (%s) now passes its messages through TradeView", static_cast<void*>(window), unicode ? "Unicode" : "ANSI");
    return true;
}

void UnsubclassWindow(HWND window)
{
    Subclass* entry = FindSubclass(window);
    if (entry == nullptr || !IsWindow(window))
        return;
    const LONG_PTR current = entry->unicode ? GetWindowLongPtrW(window, GWLP_WNDPROC) : GetWindowLongPtrA(window, GWLP_WNDPROC);
    if (current != reinterpret_cast<LONG_PTR>(&WindowProc))
        return;  // someone subclassed after us; stay in the chain
    if (entry->unicode)
        SetWindowLongPtrW(window, GWLP_WNDPROC, reinterpret_cast<LONG_PTR>(entry->original));
    else
        SetWindowLongPtrA(window, GWLP_WNDPROC, reinterpret_cast<LONG_PTR>(entry->original));
    *entry = Subclass();
}

void Forward(HWND window, UINT message, WPARAM wParam, LPARAM lParam)
{
    overlay::LockUi();
    ImGui_ImplWin32_WndProcHandler(window, message, wParam, lParam);
    overlay::UnlockUi();
}

bool IsButtonUp(UINT message)
{
    return message == WM_LBUTTONUP || message == WM_RBUTTONUP || message == WM_MBUTTONUP || message == WM_XBUTTONUP;
}

// This is about what gets as far as the window. The game's own message loop sees every key before that, and one it makes
// use of there never comes here: it has acted on it, with our window open or not (see text_keys.h). Only while a text box
// of ours has the keyboard is a key kept from that loop as well, by the hook further down.
//
// A press is kept from the game whole or not at all: what comes of one it never saw (its repeats while the key is held,
// its release, and its characters, which the game's message loop has already put into the queue when the press gets
// here) is kept from it as it arrives, whether the window is still open or not. The queue itself is left alone: a
// look into it can come back with the message that ends the program, and lets other programs' messages in while it
// is made.
//
// One thing goes before everything else: a key the game saw go down is let go for it. So a release is kept only if the
// very press it ends was kept. "The very press" is all that a message says of its key: the scan code, the bit for the
// extended keys and the virtual key. A keyboard has a scan code for each key, but a program that presses keys for the
// player may send none, or the same one for all of them. The two Shift keys count as one: Windows says nothing when the
// first of them is let go while the other is down. A release that ends no press known here goes to the game: one too
// many does nothing there, one too few leaves the ship flying on.
enum class Press : unsigned char {
    None,
    Games,
    Kept,       // from the game's window; its message loop has seen it
    Unseen,     // kept from the loop as well: it was typed into a text box of ours
    UnseenYet,  // the same, but the game may have asked Windows about the key meanwhile, and is to be told of its end
};
Press g_down[1 << 17];  // the presses whose release is still to come
bool g_anyUnseen = false;  // there may be Unseen ones among them

enum class Typed : unsigned char { ForGame, ForWindow, ForNobody };
Typed g_typed[512];               // where the characters of the last press go, by scan code and extended bit
unsigned char g_bareTyped[256];   // without a scan code: how many characters of kept presses are still to come, by virtual key
bool g_typedUnseen[512];          // and of those, the ones whose press the message loop has not seen, so it may not see them either
unsigned char g_bareUnseen[256];

Press& PressOf(WPARAM wParam, LPARAM lParam)
{
    const ULONG_PTR scan = wParam == VK_SHIFT ? 0 : (static_cast<ULONG_PTR>(lParam) >> 16) & 0x1FF;
    return g_down[scan << 8 | (wParam & 0xFF)];
}

bool IsRepeat(LPARAM lParam)
{
    return (lParam & (1L << 30)) != 0;
}

bool HasScanCode(LPARAM lParam)
{
    return (lParam & 0x00FF0000) != 0;
}

size_t ScanCode(LPARAM lParam)  // with the bit for the extended keys
{
    return (static_cast<ULONG_PTR>(lParam) >> 16) & 0x1FF;
}

bool LoopHasNotSeen(Press press)
{
    return press == Press::Unseen || press == Press::UnseenYet;
}

// Whether a message about a key stops here. A fresh press does if the window is open (`mine`), and so does the hotkey's.
bool KeepsKey(UINT message, WPARAM wParam, LPARAM lParam, bool mine)
{
    Press& press = PressOf(wParam, lParam);
    if (message == WM_KEYUP || message == WM_SYSKEYUP) {
        const bool kept = press == Press::Kept || press == Press::Unseen;
        press = Press::None;
        return kept;
    }
    // Alt combinations (Alt+Tab, Alt+F4, Alt+Enter) keep working: WM_SYSKEYDOWN is always the game's.
    const bool kept = message == WM_KEYDOWN && (mine || (IsRepeat(lParam) && (press == Press::Kept || LoopHasNotSeen(press))));
    if (!kept)
        press = Press::Games;
    else if (!IsRepeat(lParam) && press != Press::Games)
        press = Press::Kept;

    if (HasScanCode(lParam)) {
        g_typed[ScanCode(lParam)] = !kept ? Typed::ForGame : wParam == static_cast<WPARAM>(g_cfg.hotkey) ? Typed::ForNobody : Typed::ForWindow;
        g_typedUnseen[ScanCode(lParam)] = false;  // the hook says so if it is
    } else if (kept && g_bareTyped[wParam & 0xFF] < 255) {
        ++g_bareTyped[wParam & 0xFF];
    }
    return kept;
}

unsigned KeyThatTypes(WPARAM character, bool unicode)
{
    return static_cast<unsigned>(unicode ? VkKeyScanW(static_cast<WCHAR>(character)) : VkKeyScanA(static_cast<CHAR>(character))) & 0xFF;
}

// Where a character goes that the press of a key made. It carries that key's scan code; if there is none, it is the
// key that types it that tells.
Typed GoesTo(WPARAM character, LPARAM lParam, bool unicode)
{
    if (HasScanCode(lParam))
        return g_typed[ScanCode(lParam)];
    const unsigned key = KeyThatTypes(character, unicode);
    if (g_bareTyped[key] == 0)
        return Typed::ForGame;
    --g_bareTyped[key];
    return key == static_cast<unsigned>(g_cfg.hotkey) ? Typed::ForNobody : Typed::ForWindow;
}

// ---------------------------------------------------------------------------------------------
// Keys for a text box that no message told of
// ---------------------------------------------------------------------------------------------
TextKeys g_textKeys;  // touched with the window's lock held: messages may arrive on another thread than frames

enum class Use : unsigned char { None, Edits, Types };

// What a text box does with a key. Esc and the hotkey are not among them: they are the window's.
Use UseOf(unsigned key)
{
    if (key == static_cast<unsigned>(g_cfg.hotkey))
        return Use::None;
    switch (key) {
    case VK_BACK: case VK_DELETE: case VK_LEFT: case VK_RIGHT: case VK_HOME: case VK_END: case VK_RETURN: case VK_TAB:
        return Use::Edits;
    default:
        return (key >= '0' && key <= '9') || (key >= 'A' && key <= 'Z') || key == VK_SPACE || (key >= VK_NUMPAD0 && key <= VK_DIVIDE && key != VK_SEPARATOR) ||
                       (key >= VK_OEM_1 && key <= VK_OEM_3) || (key >= VK_OEM_4 && key <= VK_OEM_8) || key == VK_OEM_102
                   ? Use::Types
                   : Use::None;
    }
}

void CountPress(unsigned key, bool byMessage)
{
    if (key == VK_BACK)
        ++(byMessage ? g_stats.backspaces : g_stats.backspacesMissed);
    else if (UseOf(key) == Use::Edits)
        ++(byMessage ? g_stats.edits : g_stats.editsMissed);
    else if (UseOf(key) == Use::Types)
        ++(byMessage ? g_stats.letters : g_stats.lettersMissed);
}

// Takes note of a key message or a Backspace character on its way to Dear ImGui. False if that press has been handed over
// already, and the message must not count again.
bool NoteForTextBox(UINT message, WPARAM wParam, LPARAM lParam)
{
    const unsigned key = static_cast<unsigned>(wParam);
    const unsigned scan = (static_cast<unsigned>(lParam) >> 16) & 0xFF;
    bool counts = true;
    overlay::LockUi();
    const bool wanted = ImGui::GetCurrentContext() != nullptr && ImGui::GetIO().WantTextInput;
    if (message == WM_KEYDOWN || message == WM_SYSKEYDOWN) {
        counts = g_textKeys.WentDown(key, IsRepeat(lParam));
        if (!counts)
            ++g_stats.lateMessages;
        else if (wanted && message == WM_KEYDOWN && !IsRepeat(lParam))
            CountPress(key, true);
    } else if (message == WM_KEYUP || message == WM_SYSKEYUP) {
        g_textKeys.LetGo(key);
    } else if (message == WM_CHAR && wParam == VK_BACK && !IsRepeat(lParam) && (scan == 0 || scan == MapVirtualKeyA(VK_BACK, MAPVK_VK_TO_VSC))) {
        // (Ctrl+H makes the same character, with the scan code of its H.)
        if (g_textKeys.Typed(VK_BACK) && wanted)
            ++g_stats.bareBackspaces;
    }
    overlay::UnlockUi();
    return counts;
}

// The rest of such a message, for the ones that did not come.
LPARAM KeyDownBits(unsigned key) { return static_cast<LPARAM>(MapVirtualKeyA(key, MAPVK_VK_TO_VSC)) << 16 | 1; }
LPARAM KeyUpBits(unsigned key) { return KeyDownBits(key) | static_cast<LPARAM>(0xC0000000u); }

// The character a key types with what is held and locked in that table of keys, as the message that did not come would have
// had it. Nothing for one with Ctrl, nor for a key that only puts an accent on the next.
void AddCharacter(ImGuiIO& io, unsigned key, const BYTE (&table)[256])
{
    const HKL layout = GetKeyboardLayout(0);
    if ((MapVirtualKeyExA(key, MAPVK_VK_TO_CHAR, layout) & 0x80000000u) != 0)
        return;
    WCHAR typed[8] = {};
    const UINT leaveTheAccentsAlone = 4;  // the keyboard keeps what it has pending (Windows 10 1607 and later)
    const int count = ToUnicodeEx(key, MapVirtualKeyExA(key, MAPVK_VK_TO_VSC, layout), table, typed, static_cast<int>(sizeof(typed) / sizeof(typed[0])), leaveTheAccentsAlone, layout);
    for (int i = 0; i < count; ++i)
        if (typed[i] >= L' ' && typed[i] != 0x7F)
            io.AddInputCharacterUTF16(typed[i]);
}

void HotkeyPressed()
{
    if (g_pressToggled)
        return;
    g_pressToggled = true;
    overlay::Toggle();
}

// Returns true if the message stops here; *result is then what the window procedure returns.
bool HandleMessage(HWND window, UINT message, WPARAM wParam, LPARAM lParam, bool unicode, LRESULT* result)
{
    *result = 0;
    if (g_stats.windowThread == 0)
        g_stats.windowThread = GetCurrentThreadId();
    switch (message) {
    case WM_MOUSEMOVE: ++g_stats.mouseMoveMessages; break;
    case WM_INPUT:     ++g_stats.rawInputMessages; break;
    case WM_KEYDOWN:   ++g_stats.keyDownMessages; break;
    case WM_CHAR:      ++g_stats.charMessages; break;
    default: break;
    }

    if (!overlay::IsReady())
        return false;

    // The hotkey never reaches the game, whichever way round it is being pressed. (With Alt it is an Alt combination.)
    if (wParam == static_cast<WPARAM>(g_cfg.hotkey)) {
        if (message == WM_KEYDOWN) {
            if (!IsRepeat(lParam))
                HotkeyPressed();
            return KeepsKey(message, wParam, lParam, true);
        }
        if (message == WM_KEYUP) {
            g_pressToggled = false;
            return KeepsKey(message, wParam, lParam, true);
        }
    }

    if (message == WM_SETFOCUS) {
        // What was let go meanwhile was let go elsewhere. What the game has down stays noted: its release is the game's.
        for (Press& press : g_down) {
            if (press != Press::Games)
                press = Press::None;
        }
        g_anyUnseen = false;
        ZeroMemory(g_typed, sizeof(g_typed));
        ZeroMemory(g_bareTyped, sizeof(g_bareTyped));
        ZeroMemory(g_typedUnseen, sizeof(g_typedUnseen));
        ZeroMemory(g_bareUnseen, sizeof(g_bareUnseen));
    }
    if (message == WM_SETFOCUS || message == WM_KILLFOCUS) {
        overlay::LockUi();
        g_textKeys.Forget();  // what is down on the way out or in was pressed for another window
        overlay::UnlockUi();
    }
    if (message == WM_SETFOCUS || message == WM_KILLFOCUS || message == WM_INPUTLANGCHANGE) {
        Forward(window, message, wParam, lParam);
        return false;
    }

    if (g_cfg.testFaultStack == 2 && message == WM_KEYDOWN && wParam == 'V')
        RunOutOfStack("a message to the game's window");  // when the test presses that key

    const bool open = overlay::IsOpen();
    bool kept = false;
    if (message == WM_KEYDOWN || message == WM_KEYUP || message == WM_SYSKEYDOWN || message == WM_SYSKEYUP) {
        kept = KeepsKey(message, wParam, lParam, open);
    } else if (message == WM_CHAR || message == WM_DEADCHAR) {
        const Typed typed = GoesTo(wParam, lParam, unicode);
        if (typed == Typed::ForNobody)
            return true;  // the hotkey is set to a key that types something: not for our own text boxes either
        kept = open || typed != Typed::ForGame;
    }
    if (!open)
        return kept;

    switch (message) {
    case WM_KEYDOWN:
        if (wParam == VK_ESCAPE) {
            overlay::SetOpen(false);
            return true;
        }
        if (NoteForTextBox(message, wParam, lParam))
            Forward(window, message, wParam, lParam);
        else if (HasScanCode(lParam))
            g_typed[ScanCode(lParam)] = Typed::ForNobody;  // nor may its character
        return kept;
    case WM_KEYUP:
    case WM_SYSKEYDOWN:
    case WM_SYSKEYUP:
    case WM_CHAR:
        NoteForTextBox(message, wParam, lParam);
        Forward(window, message, wParam, lParam);
        return kept;
    case WM_DEADCHAR:
        return kept;
    case WM_INPUT:
        // Raw input must still be cleaned up by the system, but the game does not get to read it.
        *result = unicode ? DefWindowProcW(window, message, wParam, lParam) : DefWindowProcA(window, message, wParam, lParam);
        return true;
    default:
        break;
    }

    if (message >= WM_MOUSEFIRST && message <= WM_MOUSELAST) {
        // Where the cursor is and which buttons are down Windows is asked once a frame, as next to none of these messages
        // come (watched_buttons.h). The wheel is the one thing it cannot be asked about.
        if (!g_useDirectInput && (message == WM_MOUSEWHEEL || message == WM_MOUSEHWHEEL))
            Forward(window, message, wParam, lParam);
        return !IsButtonUp(message);  // releases reach the game, so that a button held while the overlay opened cannot stay stuck
    }
    return false;
}

int CrashFilter(unsigned long code)
{
    overlay::OnCrash(code);
    return EXCEPTION_EXECUTE_HANDLER;
}

bool GuardedHandleMessage(HWND window, UINT message, WPARAM wParam, LPARAM lParam, bool unicode, LRESULT* result)
{
    __try {
        return HandleMessage(window, message, wParam, lParam, unicode, result);
    } __except (CrashFilter(GetExceptionCode())) {
        TidyStack(GetExceptionCode());
        overlay::OnCaught(GetExceptionCode());
        return false;
    }
}

// ---------------------------------------------------------------------------------------------
// Keys typed into a text box, before the game's message loop sees them
// ---------------------------------------------------------------------------------------------
// A WH_GETMESSAGE hook on the thread of the game's window, and on no other. Windows calls it with each message the thread is
// about to be given. The game's loop looks at the queue first, without taking anything from it, and then takes the message:
// both come by here, and only the second counts. What belongs to a text box of ours goes to Dear ImGui from here, by the same
// way as from the window procedure, and the loop is given an empty message in its place.
//
// It is set when a text box first has the keyboard, and stays. While none has it, everything passes as it is but the rest
// of a press that was kept from the loop. If Windows refuses the hook, the box has its keys from the table of keys, as text_keys.h
// says, and the game acts on them too.
HHOOK g_keyHook = nullptr;
bool g_keyHookTried = false;

bool TextBoxHasTheKeyboard()
{
    if (!overlay::IsOpen())
        return false;
    overlay::LockUi();
    const bool has = ImGui::GetCurrentContext() != nullptr && ImGui::GetIO().WantTextInput;
    overlay::UnlockUi();
    return has;
}

// The game is about to be told that a key was let go. It may then ask Windows which others are down (it does for the
// strafing keys), hear of one that is being typed here, and act on it until it is told of the end of that. So it will be.
void GameMayAskForTheOthers()
{
    if (!g_anyUnseen)
        return;
    g_anyUnseen = false;
    for (Press& press : g_down) {
        if (press == Press::Unseen)
            press = Press::UnseenYet;
    }
}

// Whether the message loop is given nothing in place of this message, which has then been dealt with.
bool KeepFromTheLoop(const MSG& msg)
{
    if (!overlay::IsReady())
        return false;
    const bool unicode = IsWindowUnicode(msg.hwnd) != FALSE;
    const bool character = msg.message == WM_CHAR || msg.message == WM_DEADCHAR;
    Press ofNoKey = Press::None;
    Press& press = character ? ofNoKey : PressOf(msg.wParam, msg.lParam);
    const bool hotkey = (character ? KeyThatTypes(msg.wParam, unicode) : msg.wParam) == static_cast<WPARAM>(g_cfg.hotkey);

    switch (msg.message) {
    case WM_SYSKEYDOWN:  // with Alt a key is always the game's
        if (LoopHasNotSeen(press))
            press = Press::Games;
        return false;
    case WM_KEYDOWN:
        if (hotkey || !(TextBoxHasTheKeyboard() || (IsRepeat(msg.lParam) && LoopHasNotSeen(press))))
            return false;
        break;
    case WM_KEYUP:
    case WM_SYSKEYUP:
        if (press != Press::Unseen) {
            if (!hotkey)
                GameMayAskForTheOthers();
            return false;
        }
        break;
    case WM_CHAR:
    case WM_DEADCHAR: {
        const bool scanned = HasScanCode(msg.lParam);
        unsigned char& bare = g_bareUnseen[KeyThatTypes(msg.wParam, unicode)];
        const bool unseen = scanned ? g_typedUnseen[ScanCode(msg.lParam)] : bare > 0;
        if (!unseen && ((scanned ? g_typed[ScanCode(msg.lParam)] == Typed::ForNobody : hotkey) || !TextBoxHasTheKeyboard()))
            return false;
        if (unseen && !scanned)
            --bare;
        break;
    }
    default:
        return false;
    }

    if (g_cfg.testFaultStack == 5 && msg.message == WM_KEYDOWN && msg.wParam == 'V')
        RunOutOfStack("a key typed into a text box");

    LRESULT unused = 0;
    HandleMessage(msg.hwnd, msg.message, msg.wParam, msg.lParam, unicode, &unused);
    if (msg.message != WM_KEYDOWN)
        return true;
    if (!IsRepeat(msg.lParam)) {
        ++g_stats.keptFromGame;
        if (press == Press::Kept) {
            press = Press::Unseen;
            g_anyUnseen = true;
        }
    }
    if (HasScanCode(msg.lParam))
        g_typedUnseen[ScanCode(msg.lParam)] = true;
    else if (g_bareUnseen[msg.wParam & 0xFF] < 255)
        ++g_bareUnseen[msg.wParam & 0xFF];
    TranslateMessage(&msg);  // the loop would have: puts the character into the queue, from where it comes by here
    return true;
}

bool GuardedKeepFromTheLoop(const MSG& msg)
{
    __try {
        return KeepFromTheLoop(msg);
    } __except (CrashFilter(GetExceptionCode())) {
        TidyStack(GetExceptionCode());
        overlay::OnCaught(GetExceptionCode());
        return false;
    }
}

LRESULT CALLBACK MessageTaken(int code, WPARAM wParam, LPARAM lParam)
{
    // Whoever else has such a hook here hears what it always has.
    const LRESULT result = CallNextHookEx(nullptr, code, wParam, lParam);
    if (code != HC_ACTION || (wParam & PM_REMOVE) == 0)
        return result;
    MSG* const msg = reinterpret_cast<MSG*>(lParam);
    if (msg->message >= WM_KEYFIRST && msg->message <= WM_KEYLAST && msg->hwnd != nullptr && msg->hwnd == g_window && !overlay::IsDisabled() &&
        GuardedKeepFromTheLoop(*msg))
        msg->message = WM_NULL;
    return result;
}

void SetKeyHook()
{
    if (g_keyHookTried || g_window == nullptr)
        return;
    g_keyHookTried = true;
    const DWORD thread = GetWindowThreadProcessId(g_window, nullptr);
    if (thread != 0)
        g_keyHook = IsWindowUnicode(g_window) ? SetWindowsHookExW(WH_GETMESSAGE, &MessageTaken, nullptr, thread) : SetWindowsHookExA(WH_GETMESSAGE, &MessageTaken, nullptr, thread);
    if (g_keyHook != nullptr)
        Log("hook: what is typed into a text box is kept from the game from here on (WH_GETMESSAGE, on thread %lu alone)", thread);
    else
        Log("hook: Windows refused a WH_GETMESSAGE hook on thread %lu (error %lu): a key typed into a text box acts in the game as well", thread, GetLastError());
}

LRESULT CALLBACK WindowProc(HWND window, UINT message, WPARAM wParam, LPARAM lParam)
{
    Subclass* entry = FindSubclass(window);
    if (entry == nullptr || entry->original == nullptr)
        return IsWindowUnicode(window) ? DefWindowProcW(window, message, wParam, lParam)
                                       : DefWindowProcA(window, message, wParam, lParam);

    const WNDPROC original = entry->original;
    const bool unicode = entry->unicode;

    if (message == WM_NCDESTROY) {
        // Last message this window will ever get: forget it, then let it finish.
        *entry = Subclass();
        if (g_window == window) {
            RemoveKeyHook();
            g_window = nullptr;
        }
    } else if (!overlay::IsDisabled()) {
        LRESULT result = 0;
        if (GuardedHandleMessage(window, message, wParam, lParam, unicode, &result))
            return result;
    }
    return unicode ? CallWindowProcW(original, window, message, wParam, lParam)
                   : CallWindowProcA(original, window, message, wParam, lParam);
}

}  // namespace

void Install(HWND window)
{
    if (!g_lockReady) {
        InitializeCriticalSection(&g_lock);
        g_lockReady = true;
    }

    g_window = window;
    SubclassWindow(window);

    if (g_cfg.mouseMode == MouseMode::Window)
        Log("input: mouse = window in TradeView.ini, so DirectInput is left alone and the game keeps receiving the mouse");
    else
        InstallDirectInputHooks();
}

void OnWindowChanged(HWND window)
{
    if (window == g_window)
        return;
    RemoveKeyHook();
    if (g_window != nullptr)
        UnsubclassWindow(g_window);
    g_window = window;
    SubclassWindow(window);
}

void RemoveKeyHook()
{
    if (g_keyHook == nullptr)
        return;
    UnhookWindowsHookEx(g_keyHook);
    g_keyHook = nullptr;
    g_keyHookTried = false;  // the next text box may have it again
    Log("hook: the one for keys typed into a text box is taken out");
}

void OnFrame()
{
    if (g_window == nullptr || GetForegroundWindow() != g_window)
        return;
    const bool down = (GetAsyncKeyState(g_cfg.hotkey) & 0x8000) != 0;
    if (!down) {
        g_pressToggled = false;
        return;
    }
    if (g_pressToggled)
        return;  // the window message got there first, or this press is already dealt with
    if (!g_loggedPolledHotkey) {
        g_loggedPolledHotkey = true;
        Log("input: the hotkey was picked up by polling the keyboard rather than from a window message");
    }
    HotkeyPressed();
}

void OnOverlayOpenChanged(bool open)
{
    if (!g_lockReady)
        return;
    g_textKeys.Forget();
    g_watchedButtons.Leave([](unsigned, bool) {});  // Dear ImGui forgets what is held by itself
    {
        Locked lock;
        g_pendingX = g_pendingY = g_pendingWheel = 0;
        g_eventCount = 0;
        g_uiButtons = 0;
        g_holdMask = open ? 0 : g_polledButtons;
    }
    if (open)
        UpdateSource("on opening");
}

bool PointerPosition(float* x, float* y)
{
    if (!g_useDirectInput || !g_pointerPlaced)
        return false;
    *x = g_pointerX;
    *y = g_pointerY;
    return true;
}

// The pointer where the cursor of Windows is, and the buttons as Windows says they are.
void FollowTheCursor(ImGuiIO& io, float width, float height)
{
    const auto tell = [&io](unsigned button, bool down) { io.AddMouseButtonEvent(static_cast<int>(button), down); };
    if (g_window == nullptr || GetForegroundWindow() != g_window) {
        g_watchedButtons.Leave(tell);  // the mouse is another program's
        return;
    }

    // The window may be larger or smaller than the picture drawn into it.
    POINT at;
    RECT client;
    if (GetCursorPos(&at) && ScreenToClient(g_window, &at) && GetClientRect(g_window, &client) && client.right > 0 && client.bottom > 0) {
        io.AddMouseSourceEvent(ImGuiMouseSource_Mouse);
        io.AddMousePosEvent(static_cast<float>(at.x) * width / static_cast<float>(client.right), static_cast<float>(at.y) * height / static_cast<float>(client.bottom));
    }

    // Windows answers for the buttons as they are on the mouse, whichever of them the player has made the first.
    const bool swapped = GetSystemMetrics(SM_SWAPBUTTON) != 0;
    const int keys[WatchedButtons::kButtons] = {swapped ? VK_RBUTTON : VK_LBUTTON, swapped ? VK_LBUTTON : VK_RBUTTON, VK_MBUTTON, VK_XBUTTON1, VK_XBUTTON2};
    unsigned down = 0, pressed = 0;
    for (unsigned button = 0; button < WatchedButtons::kButtons; ++button) {
        const SHORT state = GetAsyncKeyState(keys[button]);
        if ((state & 0x8000) != 0)
            down |= 1u << button;
        if ((state & 1) != 0)
            pressed |= 1u << button;
    }
    g_watchedButtons.Look(down, pressed, tell);
}

void FeedMouse(ImGuiIO& io, float width, float height)
{
    if (!g_lockReady)
        return;
    const bool before = g_useDirectInput;
    UpdateSource("while open");
    if (g_useDirectInput != before) {
        // What was held by one account of the mouse is let go: the other may not know of it.
        for (int button = 0; button < static_cast<int>(WatchedButtons::kButtons); ++button)
            io.AddMouseButtonEvent(button, false);
        g_watchedButtons.Leave([](unsigned, bool) {});
        Locked lock;
        g_eventCount = 0;
        g_uiButtons = 0;
    }
    if (!g_useDirectInput) {
        FollowTheCursor(io, width, height);
        return;
    }

    long dx, dy, wheel;
    ButtonEvent events[sizeof(g_events) / sizeof(g_events[0])];
    unsigned eventCount;
    {
        Locked lock;
        dx = g_pendingX;
        dy = g_pendingY;
        wheel = g_pendingWheel;
        g_pendingX = g_pendingY = g_pendingWheel = 0;
        eventCount = g_eventCount;
        for (unsigned i = 0; i < eventCount; ++i)
            events[i] = g_events[i];
        g_eventCount = 0;
    }

    if (!g_pointerPlaced) {
        g_pointerPlaced = true;
        g_pointerX = width * 0.5f;
        g_pointerY = height * 0.5f;
    }
    g_pointerX += static_cast<float>(dx) * g_cfg.mouseSpeed;
    g_pointerY += static_cast<float>(dy) * g_cfg.mouseSpeed;
    if (g_pointerX < 0.0f) g_pointerX = 0.0f;
    if (g_pointerY < 0.0f) g_pointerY = 0.0f;
    if (g_pointerX > width - 1.0f) g_pointerX = width - 1.0f;
    if (g_pointerY > height - 1.0f) g_pointerY = height - 1.0f;

    io.AddMouseSourceEvent(ImGuiMouseSource_Mouse);
    io.AddMousePosEvent(g_pointerX, g_pointerY);
    for (unsigned i = 0; i < eventCount; ++i)
        io.AddMouseButtonEvent(events[i].button, events[i].down);
    if (wheel != 0)
        io.AddMouseWheelEvent(0.0f, static_cast<float>(wheel) / static_cast<float>(WHEEL_DELTA));
}

void FeedKeys(ImGuiIO& io)
{
    if (io.WantTextInput)
        SetKeyHook();

    // The table is the thread's own. Windows writes into it as this thread takes a key message from its queue, so by now every
    // press it shows has had its message, and what did not reach the window will not come. (GetAsyncKeyState, which the
    // hotkey is looked up with, is ahead of the messages, and tells of keys pressed in other programs too.)
    BYTE table[256] = {};
    if (!io.WantTextInput || g_window == nullptr || GetCurrentThreadId() != g_stats.windowThread || !GetKeyboardState(table)) {
        for (unsigned key = 1; key < 256; ++key)
            if (g_textKeys.Leave(key))
                ImGui_ImplWin32_WndProcHandler(g_window, WM_KEYUP, key, KeyUpBits(key));
        return;
    }
    const auto down = [&](int key) { return (table[key] & 0x80) != 0; };
    const bool alt = down(VK_MENU) && !down(VK_CONTROL);  // both together are AltGr, which types
    for (unsigned key = 1; key < 256; ++key) {
        const Use use = UseOf(key);
        if (use == Use::None)
            continue;
        const TextKeys::Tell tell = g_textKeys.Look(key, down(static_cast<int>(key)));
        if (tell == TextKeys::Tell::Nothing)
            continue;
        // To Dear ImGui's backend it goes as the message that did not come. The game is told nothing.
        if (tell != TextKeys::Tell::Release && !alt) {
            CountPress(key, false);
            ImGui_ImplWin32_WndProcHandler(g_window, WM_KEYDOWN, key, KeyDownBits(key));
            if (use == Use::Types)
                AddCharacter(io, key, table);
        }
        if (tell != TextKeys::Tell::Press)
            ImGui_ImplWin32_WndProcHandler(g_window, WM_KEYUP, key, KeyUpBits(key));
    }
}

const char* MouseSourceName()
{
    return g_useDirectInput ? "DirectInput" : "the cursor of Windows";
}

const Stats& GetStats()
{
    return g_stats;
}

}  // namespace tv::input
