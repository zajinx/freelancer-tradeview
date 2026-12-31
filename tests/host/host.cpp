// Test host for TradeView.dll. It builds as "Freelancer.exe" and behaves the way the game does as
// far as the plugin can tell:
//
//   - a module called rp8.dll imports d3d8.dll!Direct3DCreate8 (tests/host/rp8_shim.cpp);
//   - TradeView.dll is loaded early with LoadLibrary, the way dacom.ini [Libraries] entries are;
//   - a DirectInput mouse is created before Direct3D, and read every frame;
//   - a Direct3D 8 device renders, is reset, and is destroyed and created again.
//
// Around that it checks what the overlay does: that it opens and closes on the hotkey, that the
// scene is pixel-for-pixel the same after it closes, that every piece of device state it touches is
// put back, that the game's mouse and keyboard are cut off while it is open and nothing else is,
// that Reset still works, and that the device's reference count reaches zero.
//
// Mouse movement is not simulated on the machine. The host puts its own layer on the DirectInput
// read methods first (which is also what ReShade or security software does in the real game) and
// that layer reports scripted movement, so the test neither needs nor moves the real mouse.
//
// Somebody may be using the computer meanwhile. The test's window does not take the keyboard from
// them, and does not mind other windows coming and going: see CreateHostWindow and WM_ACTIVATE.
//
// Usage: Freelancer.exe [--out <folder>] [--label <text>] [--fault 1] [--data real] [--slow-data 1]
//                       [--show all] [--save-from <file> --save-to <file>]
//                       [--font game|missing|broken|system] [--fade 0] [--small 1] [--large 1] [--brief 1] [--save-faults 1]
//                       [--live read|missing|fault|nogame|off|other|prices|preview|economy|failing|waypoints|waypoints-off] [--throw 1] [--locked 1]
//                       [--remember 1 [--second-start 1]]
//
// The plugin reads game data from the folder this program runs in, so that folder must look like
// an install's EXE folder: scripts\run-host-test.ps1 puts the hand-made install of
// tests\fixtures\mini there (freelancer.ini and three resource DLLs here, DATA next door).
// --data real says the plugin was pointed at a real install instead (test_exe_dir in its ini):
// the checks on the trade tabs then ask for plausible numbers, not exact ones.
// --remember 1 says that the ship's memory is on (remember = on in its ini). --second-start 1 is for a
// second run in the same folder after such a one: only what the first one left behind is looked at.
// --show all says the plugin was told to show everything (show = all); otherwise it shows what
// the newest save game in its save folder (test_save_dir) lists as visited.
// --save-from <file> --save-to <file>: half-way through, write the first over the second, the way
// the game writes a save, and check that the window follows.
// --slow-data 1 says the plugin was told to hold the data back (test_data_delay_ms): the test
// then also checks what the window shows meanwhile, and that the tabs fill once it arrives.
// --font says which font the window should end up with: the game's own (its files are there), or
// the system's because the game's are missing, are damaged, or were not asked for (font = system).
// --fade 0 says the plugin was told not to fade the window in (fade_ms = 0).
// The screen is one of 1920 by 1080, which is what the pages are laid out for and most people have. --small 1 makes it
// 800 by 600, where not everything has room: that run is for what has to work there all the same.
// --large 1 runs a shorter test on a 2560x1600 back buffer, for looking at the window at the size
// it has on a large screen: only the tabs, and what the plugin's log says about the cost.
// --brief 1 brings each tab up once instead of going through all that is on them: for a run that is about something else
// (tests/host/check_brief.h).
// --live <which> runs one of the live probe's tests instead: see check_live.h.
// --save-faults 1 runs another shorter test, of save games that cannot be read (check_save_faults.h).
// --locked 1 runs another one, of a page that needs a module aboard (check_locked.h).
//
// --fault 1 runs the other, shorter test: TradeView.ini next to the DLL must then carry
// test_fault_frame = <n>, which makes the plugin fault on purpose half-way through drawing its
// n-th frame. The test checks that the "game" does not notice. --throw 1 says that this fault is to be a
// C++ exception (test_fault_throw = 1); without it, it has to be an access violation.
// Exit code: number of failed checks.

#ifndef DIRECTINPUT_VERSION
#define DIRECTINPUT_VERSION 0x0800
#endif
#include <windows.h>
#include <dinput.h>
#include <d3d8.hpp>
#include <malloc.h>  // _resetstkoflw

#include <algorithm>
#include <array>
#include <cstdarg>
#include <cstdio>
#include <cstdlib>
#include <cstring>
#include <map>
#include <set>
#include <string>
#include <vector>

#include "fake_game/fake_game.h"
#include "fldata/flhash.h"
#include "hooks/iat.h"
#include "log.cpp"  // the plugin's log once more, to fill one in CheckLogLimit; the plugin has its own inside the DLL

// GDI+ (used only to write PNG files) expects the min/max macros that NOMINMAX removes.
namespace Gdiplus {
using std::max;
using std::min;
}  // namespace Gdiplus
#include <objidl.h>
#include <gdiplus.h>
#include <timeapi.h>  // timeBeginPeriod

extern "C" __declspec(dllimport) IDirect3D8* WINAPI Rp8Direct3DCreate8(UINT sdkVersion);

tv::Config tv::g_cfg;  // log.cpp asks it for log_level

namespace {

const UINT kD3D8SdkVersion = 220;
const DWORD kBackground = 0xFF204060;
DWORD g_background = kBackground;  // what the scene is cleared to; changed only to see what shines through the window
const DWORD kVertexFormat = D3DFVF_XYZ | D3DFVF_DIFFUSE;

struct Vertex {
    float x, y, z;
    DWORD colour;
};

// ---------------------------------------------------------------------------------------------
// Reporting
// ---------------------------------------------------------------------------------------------
std::wstring g_outDir;
FILE* g_report = nullptr;
int g_failures = 0;
int g_checks = 0;
bool g_expectFault = false;  // the fault test: the first fault is the one that was asked for
volatile LONG g_expectOverflows = 0;  // and so many times a thread runs out of stack, of the plugin's or this one

void Say(const char* format, ...)
{
    char line[1024];
    va_list args;
    va_start(args, format);
    vsnprintf(line, sizeof(line), format, args);
    va_end(args);
    printf("%s\n", line);
    fflush(stdout);
    if (g_report != nullptr) {
        fprintf(g_report, "%s\n", line);
        fflush(g_report);
    }
}

bool Check(bool ok, const char* format, ...)
{
    char text[900];
    va_list args;
    va_start(args, format);
    vsnprintf(text, sizeof(text), format, args);
    va_end(args);
    ++g_checks;
    if (!ok)
        ++g_failures;
    Say("%s  %s", ok ? "PASS" : "FAIL", text);
    return ok;
}

// ---------------------------------------------------------------------------------------------
// The plugin's log
// ---------------------------------------------------------------------------------------------
std::wstring LogPath()
{
    wchar_t base[MAX_PATH] = L"";
    GetEnvironmentVariableW(L"LOCALAPPDATA", base, MAX_PATH);
    return std::wstring(base) + L"\\TradeView\\TradeView.log";
}

// All of it as it is now. It only grows, so what has been read stays and the rest is put behind it: a run asks for it
// more than ten thousand times, and it is half a megabyte long before the end. Another file, or none, begins anew.
const std::string& ReadLog()
{
    static std::wstring path;
    static std::string text;
    if (path != LogPath()) {
        path = LogPath();
        text.clear();
    }
    HANDLE file = CreateFileW(path.c_str(), GENERIC_READ, FILE_SHARE_READ | FILE_SHARE_WRITE | FILE_SHARE_DELETE,
                              nullptr, OPEN_EXISTING, FILE_ATTRIBUTE_NORMAL, nullptr);
    if (file == INVALID_HANDLE_VALUE) {
        text.clear();
        return text;
    }
    if (GetFileSize(file, nullptr) < text.size())
        text.clear();
    SetFilePointer(file, static_cast<LONG>(text.size()), nullptr, FILE_BEGIN);
    char buffer[4096];
    DWORD got = 0;
    while (ReadFile(file, buffer, sizeof(buffer), &got, nullptr) && got > 0)
        text.append(buffer, got);
    CloseHandle(file);
    return text;
}

int LogCount(const char* needle)
{
    const std::string& text = ReadLog();
    int count = 0;
    for (size_t at = text.find(needle); at != std::string::npos; at = text.find(needle, at + 1))
        ++count;
    return count;
}

bool LogHas(const char* needle)
{
    return LogCount(needle) > 0;
}

// Finds the last "<marker> X, Y" in the log.
bool LogLastPoint(const char* marker, float* x, float* y)
{
    const std::string& text = ReadLog();
    const size_t at = text.rfind(marker);
    if (at == std::string::npos)
        return false;
    return sscanf(text.c_str() + at + strlen(marker), "%f, %f", x, y) == 2;
}

// ---------------------------------------------------------------------------------------------
// Window
// ---------------------------------------------------------------------------------------------
HWND g_window = nullptr;
HWND g_keyboardRest = nullptr;  // an invisible child of it, which takes the keyboard in its place (see WM_ACTIVATE)
bool g_quit = false;
int g_keyDowns[256] = {};
int g_keyUps[256] = {};
int g_chars[256] = {};  // WM_CHAR, which TranslateMessage posts for a key press before the press is dispatched
int g_sysDowns[256] = {};  // WM_SYSKEYDOWN and WM_SYSKEYUP: Alt and a key
int g_sysUps[256] = {};
bool g_gameHolds[256] = {};  // the keys that are down as far as the game was told
int g_mouseMessages = 0;
const UINT kSentFromOutside = WM_APP + 1;  // see SendWhileKeyIsHandled
int g_sentArrived = 0;
UINT g_hotkey = VK_F11;    // what opens the window: -Live other sets another in the plugin's ini
bool g_handlingKey = false; // DispatchMessage has a key press in hand
struct GameKey { UINT message; WPARAM wParam; LPARAM lParam; };
std::vector<GameKey> g_gameKeys;  // check_c3h_opus.h: the key messages the game was sent, while that is asked for
bool g_recordKeys = false;

int g_sentInside = 0;       // messages from elsewhere that got to this window while it had
int g_quitMessages = 0;     // WM_QUIT, taken from the queue by this program's loop...
int g_quitCode = 0;         // ...and the code that came with the last one
int g_timesActivated = 0;   // the window was made the active one, in front of all others or only among this program's own
int g_timesFocusLost = 0;   // it had the keyboard and lost it, which makes the plugin let go of a held button

LRESULT CALLBACK HostWindowProc(HWND window, UINT message, WPARAM wParam, LPARAM lParam)
{
    if (g_recordKeys && message >= WM_KEYFIRST && message <= WM_SYSDEADCHAR) {
        g_gameKeys.push_back({message, wParam, lParam});
        if (message == WM_SYSKEYDOWN || message == WM_SYSKEYUP)
            return 0;  // Windows would open the window's own menu at an Alt let go, and wait there
    }
    switch (message) {
    case WM_KEYDOWN:
        if (wParam < 256) { ++g_keyDowns[wParam]; g_gameHolds[wParam] = true; }
        return 0;
    case WM_KEYUP:
        if (wParam < 256) { ++g_keyUps[wParam]; g_gameHolds[wParam] = false; }
        return 0;
    case WM_CHAR:
        if (wParam < 256) ++g_chars[wParam];
        return 0;
    case WM_SYSKEYDOWN:
        if (wParam < 256) { ++g_sysDowns[wParam]; g_gameHolds[wParam] = true; }
        return DefWindowProcA(window, message, wParam, lParam);
    case WM_SYSKEYUP:
        if (wParam < 256) { ++g_sysUps[wParam]; g_gameHolds[wParam] = false; }
        return DefWindowProcA(window, message, wParam, lParam);
    case WM_LBUTTONDOWN:
    case WM_MOUSEMOVE:
        ++g_mouseMessages;
        return 0;
    case WM_SYSCHAR:
        return 0;  // Alt and a letter: Windows would look for a menu, and sound the warning
    case kSentFromOutside:
        ++g_sentArrived;
        g_sentInside += g_handlingKey;
        return 0;
    case WM_ACTIVATE:
        // Something activated the window after all (see CreateHostWindow): Alt+Tab, a press on its
        // title bar, or DxWrapper, which does it while the device is created. The keyboard goes to the
        // invisible child then: what this window never had it cannot lose when the next one comes to
        // the front, and what is typed meanwhile does not end up in the test. A test that is about
        // the keyboard can still take it, and lose it, with SetFocus.
        if (LOWORD(wParam) != WA_INACTIVE) {
            ++g_timesActivated;
            SetFocus(g_keyboardRest);
        }
        return 0;
    case WM_KILLFOCUS:
        ++g_timesFocusLost;
        return DefWindowProcA(window, message, wParam, lParam);
    case WM_CLOSE:
        g_quit = true;
        return 0;
    default:
        return DefWindowProcA(window, message, wParam, lParam);
    }
}

// As large as the back buffer, so that what is on the screen is what is looked at. Where that has no room it is smaller, and
// Windows shrinks the picture into it: nothing here depends on the window's size, everything is read from the back buffer.
bool CreateHostWindow(int width, int height)
{
    WNDCLASSA wc = {};
    wc.lpfnWndProc = HostWindowProc;
    wc.hInstance = GetModuleHandleA(nullptr);
    wc.hCursor = LoadCursorA(nullptr, MAKEINTRESOURCEA(32512));  // IDC_ARROW
    wc.lpszClassName = "TradeViewTestHost";
    if (!RegisterClassA(&wc))
        return false;

    RECT rect = {0, 0, width, height};
    const DWORD style = WS_OVERLAPPED | WS_CAPTION | WS_SYSMENU | WS_MINIMIZEBOX;
    AdjustWindowRect(&rect, style, FALSE);
    RECT work = {};
    if (SystemParametersInfoA(SPI_GETWORKAREA, 0, &work, 0) && (work.left + 80 + rect.right - rect.left > work.right || work.top + 80 + rect.bottom - rect.top > work.bottom)) {
        Say("note  the test's window is 800x600: one of %dx%d has no room on this screen (%ldx%ld)", width, height, work.right - work.left, work.bottom - work.top);
        rect = {0, 0, 800, 600};
        AdjustWindowRect(&rect, style, FALSE);
    }
    // Somebody may be working at this computer. When a window loses the keyboard the plugin lets go of
    // a held button, as it should, and a press the test is in the middle of is lost. Without
    // WS_EX_NOACTIVATE Windows gives this window the keyboard when it is clicked, and also whenever
    // the window in front is closed or minimised and this one is next in line; and takes it away
    // again when the person goes on working. With it, Windows leaves the window out of that; what
    // still activates it is dealt with at WM_ACTIVATE.
    g_window = CreateWindowExA(WS_EX_NOACTIVATE, wc.lpszClassName, "TradeView test host (not the game)", style, 80, 80,
                               rect.right - rect.left, rect.bottom - rect.top, nullptr, nullptr, wc.hInstance, nullptr);
    if (g_window == nullptr)
        return false;
    g_keyboardRest = CreateWindowExA(0, "STATIC", "", WS_CHILD, 0, 0, 0, 0, g_window, nullptr, wc.hInstance, nullptr);
    if (g_keyboardRest == nullptr)
        return false;
    ShowWindow(g_window, SW_SHOWNOACTIVATE);  // visible, but it does not take the keyboard from whoever has it
    // ...and behind all others: at this size it would lie over most of what somebody is working on.
    SetWindowPos(g_window, HWND_BOTTOM, 0, 0, 0, 0, SWP_NOMOVE | SWP_NOSIZE | SWP_NOACTIVATE);
    return true;
}

UINT g_sendDuringKey = 0;  // the key whose next press finds a message from elsewhere waiting; see SendWhileKeyIsHandled
int g_sentDuringKey = 0;

// Another program can send this window a message at any moment (one that moves windows about does, and so
// does Windows itself). It then waits at this thread's door until the thread next asks for messages. Here
// that moment is made to be the worst one: a key press has been taken from the queue, its character has been
// put there by TranslateMessage, and the plugin has yet to see the press. Sent by a thread of the test's
// own, and to its own window alone.
DWORD WINAPI SendOne(void*)
{
    return SendNotifyMessageA(g_window, kSentFromOutside, 0, 0) != FALSE;
}
void SendWhileKeyIsHandled(const MSG& msg)
{
    if (msg.message != WM_KEYDOWN || g_sendDuringKey == 0 || msg.wParam != g_sendDuringKey)
        return;
    g_sendDuringKey = 0;
    const HANDLE thread = CreateThread(nullptr, 0, SendOne, nullptr, 0, nullptr);
    if (thread == nullptr)
        return;
    DWORD sent = 0;
    WaitForSingleObject(thread, INFINITE);  // it does not wait for an answer, so this does not wait for long
    GetExitCodeThread(thread, &sent);
    CloseHandle(thread);
    g_sentDuringKey += static_cast<int>(sent);
}

UINT g_quitDuringKey = 0;  // the key whose next press finds that the program has just been asked to end

#include "check_text_keys.h"

void PumpMessages()
{
    MSG msg;
    while (PeekMessageA(&msg, nullptr, 0, 0, PM_NOREMOVE)) {
        NoteInTheTable(msg);
        if (!PeekMessageA(&msg, nullptr, 0, 0, PM_REMOVE))  // the game asks GetMessage, which would wait here if somebody else took it meanwhile
            break;
        BringBackHidden(&msg);
        if (msg.message == WM_QUIT) {
            ++g_quitMessages;
            g_quitCode = static_cast<int>(msg.wParam);
            continue;  // the test goes on; the game would leave its loop here
        }
        if (TakenByTheGame(msg))
            continue;
        TranslateMessage(&msg);
        SendWhileKeyIsHandled(msg);
        if (msg.message == WM_KEYDOWN && g_quitDuringKey != 0 && msg.wParam == g_quitDuringKey) {
            g_quitDuringKey = 0;
            PostQuitMessage(7);
        }
        g_handlingKey = msg.message == WM_KEYDOWN;
        DispatchMessageA(&msg);
        g_handlingKey = false;
    }
}

// Key messages are posted to this program's own window only; nothing is injected system-wide.
void PostKey(UINT key)
{
    // Which character a key types also depends on what this thread believes is held down or locked,
    // and that follows the real keyboard whenever the window is in front.
    BYTE none[256] = {};
    SetKeyboardState(none);
    const LPARAM scan = static_cast<LPARAM>(MapVirtualKeyA(key, MAPVK_VK_TO_VSC)) << 16;
    PostMessageA(g_window, WM_KEYDOWN, key, scan | 1);
    PostMessageA(g_window, WM_KEYUP, key, scan | 1 | static_cast<LPARAM>(0xC0000000u));
}

// ---------------------------------------------------------------------------------------------
// DirectInput, with a scripted layer underneath the plugin
// ---------------------------------------------------------------------------------------------
IDirectInput8A* g_directInput = nullptr;
IDirectInputDevice8A* g_mouse = nullptr;

using GetDeviceState_t = HRESULT (STDMETHODCALLTYPE*)(IDirectInputDevice8A*, DWORD, LPVOID);
using GetDeviceData_t = HRESULT (STDMETHODCALLTYPE*)(IDirectInputDevice8A*, DWORD, LPDIDEVICEOBJECTDATA, LPDWORD, DWORD);
GetDeviceState_t g_realGetDeviceState = nullptr;
GetDeviceData_t g_realGetDeviceData = nullptr;

struct Script {
    long dx = 0, dy = 0;     // reported by every polled read
    long dz = 0;             // and the wheel
    bool button0 = false;    // left button as the polled read reports it
    std::vector<DIDEVICEOBJECTDATA> buffered;  // handed out by the next buffered read
    bool untouched = false;  // say that all went well, and leave the caller's memory alone
} g_script;

HRESULT STDMETHODCALLTYPE Scripted_GetDeviceState(IDirectInputDevice8A* self, DWORD size, LPVOID data)
{
    if (g_script.untouched)
        return DI_OK;
    const HRESULT hr = g_realGetDeviceState(self, size, data);
    if (self != g_mouse || data == nullptr || size < sizeof(DIMOUSESTATE))
        return hr;
    // Whatever the real mouse did is replaced, so a person using the computer cannot disturb the test.
    memset(data, 0, size);
    DIMOUSESTATE* state = static_cast<DIMOUSESTATE*>(data);
    state->lX = g_script.dx;
    state->lY = g_script.dy;
    state->lZ = g_script.dz;
    state->rgbButtons[0] = g_script.button0 ? 0x80 : 0;
    return DI_OK;
}

HRESULT STDMETHODCALLTYPE Scripted_GetDeviceData(IDirectInputDevice8A* self, DWORD objectSize, LPDIDEVICEOBJECTDATA data,
                                                 LPDWORD count, DWORD flags)
{
    if (g_script.untouched)
        return DI_OK;
    if (self != g_mouse || count == nullptr)
        return g_realGetDeviceData(self, objectSize, data, count, flags);

    DWORD drained = 16;  // keep the real buffer from filling up; its contents are not used
    DIDEVICEOBJECTDATA scratch[16];
    g_realGetDeviceData(self, sizeof(DIDEVICEOBJECTDATA), scratch, &drained, 0);

    const DWORD capacity = *count;
    DWORD written = 0;
    if (data != nullptr) {
        while (written < capacity && written < g_script.buffered.size()) {
            memcpy(reinterpret_cast<BYTE*>(data) + written * objectSize, &g_script.buffered[written],
                   std::min<size_t>(objectSize, sizeof(DIDEVICEOBJECTDATA)));
            ++written;
        }
        if ((flags & DIGDD_PEEK) == 0)
            g_script.buffered.erase(g_script.buffered.begin(), g_script.buffered.begin() + written);
    }
    *count = written;
    return DI_OK;
}

bool PatchSlot(void** slot, void* value, void** previous)
{
    DWORD oldProtect = 0;
    if (!VirtualProtect(slot, sizeof(void*), PAGE_READWRITE, &oldProtect))
        return false;
    *previous = *slot;
    *slot = value;
    VirtualProtect(slot, sizeof(void*), oldProtect, &oldProtect);
    return true;
}

bool CreateMouse()
{
    HRESULT hr = DirectInput8Create(GetModuleHandleA(nullptr), DIRECTINPUT_VERSION, IID_IDirectInput8A,
                                    reinterpret_cast<void**>(&g_directInput), nullptr);
    if (FAILED(hr)) {
        Say("DirectInput8Create failed: 0x%08lX", static_cast<unsigned long>(hr));
        return false;
    }
    hr = g_directInput->CreateDevice(GUID_SysMouse, &g_mouse, nullptr);
    if (FAILED(hr)) {
        Say("CreateDevice(GUID_SysMouse) failed: 0x%08lX", static_cast<unsigned long>(hr));
        return false;
    }
    g_mouse->SetDataFormat(&c_dfDIMouse);
    g_mouse->SetCooperativeLevel(g_window, DISCL_BACKGROUND | DISCL_NONEXCLUSIVE);
    DIPROPDWORD buffer = {};
    buffer.diph.dwSize = sizeof(DIPROPDWORD);
    buffer.diph.dwHeaderSize = sizeof(DIPROPHEADER);
    buffer.diph.dwHow = DIPH_DEVICE;
    buffer.dwData = 32;
    g_mouse->SetProperty(DIPROP_BUFFERSIZE, &buffer.diph);
    hr = g_mouse->Acquire();
    Say("mouse device %p acquired: 0x%08lX", static_cast<void*>(g_mouse), static_cast<unsigned long>(hr));

    void** table = *reinterpret_cast<void***>(g_mouse);
    return PatchSlot(table + 9, reinterpret_cast<void*>(&Scripted_GetDeviceState), reinterpret_cast<void**>(&g_realGetDeviceState)) &&
           PatchSlot(table + 10, reinterpret_cast<void*>(&Scripted_GetDeviceData), reinterpret_cast<void**>(&g_realGetDeviceData));
}

// What the "game" got from its last reads, after the plugin had its say.
DIMOUSESTATE g_lastState = {};
int g_eventsDelivered = 0;        // buffered entries the game has been handed, in total
int g_rightButtonReleases = 0;    // of those, "right button up"

void ReadMouse()
{
    memset(&g_lastState, 0xEE, sizeof(g_lastState));
    g_mouse->GetDeviceState(sizeof(g_lastState), &g_lastState);

    DIDEVICEOBJECTDATA data[16] = {};
    DWORD count = 16;
    if (FAILED(g_mouse->GetDeviceData(sizeof(DIDEVICEOBJECTDATA), data, &count, 0)))
        count = 0;
    for (DWORD i = 0; i < count && i < 16; ++i) {
        ++g_eventsDelivered;
        if (data[i].dwOfs == DIMOFS_BUTTON1 && (data[i].dwData & 0x80) == 0)
            ++g_rightButtonReleases;
    }
}

bool LastStateIsIdle()
{
    return g_lastState.lX == 0 && g_lastState.lY == 0 && g_lastState.lZ == 0 && g_lastState.rgbButtons[0] == 0 &&
           g_lastState.rgbButtons[1] == 0;
}

// ---------------------------------------------------------------------------------------------
// Direct3D 8 scene
// ---------------------------------------------------------------------------------------------
IDirect3D8* g_d3d = nullptr;
IDirect3DDevice8* g_device = nullptr;
IDirect3DVertexBuffer8* g_vertices = nullptr;
IDirect3DIndexBuffer8* g_indices = nullptr;
IDirect3DTexture8* g_texture = nullptr;
IDirect3DSurface8* g_depthAtStart = nullptr;
D3DPRESENT_PARAMETERS8 g_pp = {};
int g_width = 1920, g_height = 1080;
D3DVIEWPORT8 g_sceneViewport = {};
D3DMATRIX g_world, g_view, g_projection;
int g_presentFailures = 0;

struct StatePair { DWORD state; DWORD value; const char* name; };

// Deliberately different from what the overlay sets, wherever the scene does not care.
const StatePair kRenderStates[] = {
    {D3DRS_ZENABLE, D3DZB_TRUE, "ZENABLE"},
    {D3DRS_ZWRITEENABLE, TRUE, "ZWRITEENABLE"},
    {D3DRS_ALPHABLENDENABLE, FALSE, "ALPHABLENDENABLE"},
    {D3DRS_SRCBLEND, D3DBLEND_ONE, "SRCBLEND"},
    {D3DRS_DESTBLEND, D3DBLEND_ZERO, "DESTBLEND"},
    {D3DRS_CULLMODE, D3DCULL_CCW, "CULLMODE"},
    {D3DRS_SPECULARENABLE, TRUE, "SPECULARENABLE"},
    {D3DRS_COLORWRITEENABLE, 0x7, "COLORWRITEENABLE"},
    {D3DRS_ZFUNC, D3DCMP_LESSEQUAL, "ZFUNC"},
};
const StatePair kStage0States[] = {
    {D3DTSS_COLOROP, D3DTOP_SELECTARG2, "COLOROP"},
    {D3DTSS_COLORARG1, D3DTA_TEXTURE, "COLORARG1"},
    {D3DTSS_COLORARG2, D3DTA_DIFFUSE, "COLORARG2"},
    {D3DTSS_ALPHAOP, D3DTOP_SELECTARG2, "ALPHAOP"},
    {D3DTSS_ALPHAARG1, D3DTA_TEXTURE, "ALPHAARG1"},
    {D3DTSS_ALPHAARG2, D3DTA_DIFFUSE, "ALPHAARG2"},
    {D3DTSS_MINFILTER, D3DTEXF_POINT, "MINFILTER"},
    {D3DTSS_MAGFILTER, D3DTEXF_POINT, "MAGFILTER"},
    {D3DTSS_MIPFILTER, D3DTEXF_POINT, "MIPFILTER"},
    {D3DTSS_ADDRESSU, D3DTADDRESS_WRAP, "ADDRESSU"},
    {D3DTSS_ADDRESSV, D3DTADDRESS_MIRROR, "ADDRESSV"},
    {D3DTSS_TEXCOORDINDEX, 0, "TEXCOORDINDEX"},
};

// What the overlay sets as well, and to the same value as the scene needs: left behind by the overlay, nobody
// would see it. So once the scene is drawn each of these gets another value, as a game leaves the state of what
// it drew last, and gets the scene's back before the next frame is drawn (`value` here is what is left behind).
struct LeftBehind { int stage; DWORD state; DWORD drawing; DWORD value; const char* name; };  // stage -1: a render state
const LeftBehind kLeftBehind[] = {
    {-1, D3DRS_ALPHATESTENABLE, FALSE, TRUE, "ALPHATESTENABLE"},
    {-1, D3DRS_LIGHTING, FALSE, TRUE, "LIGHTING"},
    {-1, D3DRS_FOGENABLE, FALSE, TRUE, "FOGENABLE"},
    {-1, D3DRS_RANGEFOGENABLE, FALSE, TRUE, "RANGEFOGENABLE"},
    {-1, D3DRS_SHADEMODE, D3DSHADE_GOURAUD, D3DSHADE_FLAT, "SHADEMODE"},
    {-1, D3DRS_FILLMODE, D3DFILL_SOLID, D3DFILL_WIREFRAME, "FILLMODE"},
    {-1, D3DRS_STENCILENABLE, FALSE, TRUE, "STENCILENABLE"},
    {-1, D3DRS_CLIPPING, TRUE, FALSE, "CLIPPING"},
    {-1, D3DRS_CLIPPLANEENABLE, 0, 1, "CLIPPLANEENABLE"},
    {-1, D3DRS_BLENDOP, D3DBLENDOP_ADD, D3DBLENDOP_SUBTRACT, "BLENDOP"},
    {-1, D3DRS_VERTEXBLEND, D3DVBF_DISABLE, D3DVBF_1WEIGHTS, "VERTEXBLEND"},
    {0, D3DTSS_TEXTURETRANSFORMFLAGS, D3DTTFF_DISABLE, D3DTTFF_COUNT2, "TEXTURETRANSFORMFLAGS"},
    {1, D3DTSS_COLOROP, D3DTOP_DISABLE, D3DTOP_MODULATE, "COLOROP"},
    {1, D3DTSS_ALPHAOP, D3DTOP_DISABLE, D3DTOP_MODULATE, "ALPHAOP"},
};

// What the device itself reported for each of those right after the scene set them. A wrapper may
// answer differently from what was asked (DxWrapper's forced anisotropic filtering changes the
// texture filters, for one), so "unchanged" is judged against this, not against the request.
DWORD g_renderBaseline[sizeof(kRenderStates) / sizeof(kRenderStates[0])] = {};
DWORD g_stageBaseline[sizeof(kStage0States) / sizeof(kStage0States[0])] = {};
DWORD g_leftBaseline[sizeof(kLeftBehind) / sizeof(kLeftBehind[0])] = {};
int g_baselineOverrides = 0;

D3DMATRIX Identity()
{
    D3DMATRIX m = {};
    m._11 = m._22 = m._33 = m._44 = 1.0f;
    return m;
}

bool CreateDevice(int width, int height)
{
    D3DDISPLAYMODE mode = {};
    if (FAILED(g_d3d->GetAdapterDisplayMode(D3DADAPTER_DEFAULT, &mode)))
        return false;

    g_pp = D3DPRESENT_PARAMETERS8();
    g_pp.BackBufferWidth = static_cast<UINT>(width);
    g_pp.BackBufferHeight = static_cast<UINT>(height);
    g_pp.BackBufferFormat = mode.Format;
    g_pp.BackBufferCount = 1;
    g_pp.MultiSampleType = D3DMULTISAMPLE_NONE;
    g_pp.SwapEffect = D3DSWAPEFFECT_COPY;  // the back buffer survives Present, so it can be read back
    g_pp.hDeviceWindow = g_window;
    g_pp.Windowed = TRUE;
    g_pp.EnableAutoDepthStencil = TRUE;
    g_pp.AutoDepthStencilFormat = D3DFMT_D16;
    g_pp.Flags = D3DPRESENTFLAG_LOCKABLE_BACKBUFFER;

    const HRESULT hr = g_d3d->CreateDevice(D3DADAPTER_DEFAULT, D3DDEVTYPE_HAL, g_window,
                                           D3DCREATE_SOFTWARE_VERTEXPROCESSING, &g_pp, &g_device);
    if (FAILED(hr) || g_device == nullptr) {
        Say("CreateDevice failed: 0x%08lX", static_cast<unsigned long>(hr));
        return false;
    }
    g_width = width;
    g_height = height;
    return true;
}

// Managed-pool resources, so nothing of the host's own stands in the way of Reset.
bool CreateSceneResources()
{
    // Vertex 0 is a decoy. The triangle is vertices 1..3, reached through a base vertex index of 1:
    // if the overlay leaves the base index changed, the triangle visibly changes shape.
    const Vertex vertices[4] = {
        {-0.95f, 0.95f, 0.5f, 0xFFFF0000},
        {-0.50f, -0.50f, 0.5f, 0xFFFFC000},
        {0.00f, 0.50f, 0.5f, 0xFF00C0FF},
        {0.50f, -0.50f, 0.5f, 0xFF40FF40},
    };
    const WORD indices[3] = {0, 1, 2};

    if (FAILED(g_device->CreateVertexBuffer(sizeof(vertices), D3DUSAGE_WRITEONLY, kVertexFormat, D3DPOOL_MANAGED, &g_vertices)))
        return false;
    BYTE* data = nullptr;
    if (FAILED(g_vertices->Lock(0, sizeof(vertices), &data, 0)))
        return false;
    memcpy(data, vertices, sizeof(vertices));
    g_vertices->Unlock();

    if (FAILED(g_device->CreateIndexBuffer(sizeof(indices), D3DUSAGE_WRITEONLY, D3DFMT_INDEX16, D3DPOOL_MANAGED, &g_indices)))
        return false;
    if (FAILED(g_indices->Lock(0, sizeof(indices), &data, 0)))
        return false;
    memcpy(data, indices, sizeof(indices));
    g_indices->Unlock();

    if (FAILED(g_device->CreateTexture(4, 4, 1, 0, D3DFMT_A8R8G8B8, D3DPOOL_MANAGED, &g_texture)))
        return false;
    D3DLOCKED_RECT locked;
    if (SUCCEEDED(g_texture->LockRect(0, &locked, nullptr, 0))) {
        for (int y = 0; y < 4; ++y)
            for (int x = 0; x < 4; ++x)
                static_cast<DWORD*>(static_cast<void*>(static_cast<BYTE*>(locked.pBits) + y * locked.Pitch))[x] = 0xFFFFFFFF;
        g_texture->UnlockRect(0);
    }
    return true;
}

void ReleaseSceneResources()
{
    if (g_device != nullptr) {
        g_device->SetStreamSource(0, nullptr, 0);
        g_device->SetIndices(nullptr, 0);
        g_device->SetTexture(0, nullptr);
    }
    if (g_depthAtStart != nullptr) { g_depthAtStart->Release(); g_depthAtStart = nullptr; }
    if (g_texture != nullptr) { g_texture->Release(); g_texture = nullptr; }
    if (g_indices != nullptr) { g_indices->Release(); g_indices = nullptr; }
    if (g_vertices != nullptr) { g_vertices->Release(); g_vertices = nullptr; }
}

void SetLeftBehind(const LeftBehind& entry, DWORD value)
{
    if (entry.stage < 0)
        g_device->SetRenderState(static_cast<D3DRENDERSTATETYPE>(entry.state), value);
    else
        g_device->SetTextureStageState(static_cast<DWORD>(entry.stage), static_cast<D3DTEXTURESTAGESTATETYPE>(entry.state), value);
}

DWORD GetLeftBehind(const LeftBehind& entry)
{
    DWORD value = 0xDEADBEEF;
    if (entry.stage < 0)
        g_device->GetRenderState(static_cast<D3DRENDERSTATETYPE>(entry.state), &value);
    else
        g_device->GetTextureStageState(static_cast<DWORD>(entry.stage), static_cast<D3DTEXTURESTAGESTATETYPE>(entry.state), &value);
    return value;
}

// Set once after the device is created or reset, never again (but for kLeftBehind, once a frame): the overlay
// must leave all of it alone.
void ApplySceneState()
{
    for (const StatePair& pair : kRenderStates)
        g_device->SetRenderState(static_cast<D3DRENDERSTATETYPE>(pair.state), pair.value);
    for (const StatePair& pair : kStage0States)
        g_device->SetTextureStageState(0, static_cast<D3DTEXTURESTAGESTATETYPE>(pair.state), pair.value);

    g_world = Identity();
    g_world._41 = 0.05f;
    g_view = Identity();
    g_projection = Identity();
    g_projection._11 = 1.1f;
    g_projection._22 = 1.1f;
    g_device->SetTransform(D3DTS_WORLD, &g_world);
    g_device->SetTransform(D3DTS_VIEW, &g_view);
    g_device->SetTransform(D3DTS_PROJECTION, &g_projection);

    g_device->SetVertexShader(kVertexFormat);
    g_device->SetPixelShader(0);
    g_device->SetStreamSource(0, g_vertices, sizeof(Vertex));
    g_device->SetIndices(g_indices, 1);
    g_device->SetTexture(0, g_texture);

    g_sceneViewport.X = 40;
    g_sceneViewport.Y = 30;
    g_sceneViewport.Width = static_cast<DWORD>(g_width - 80);
    g_sceneViewport.Height = static_cast<DWORD>(g_height - 60);
    g_sceneViewport.MinZ = 0.1f;
    g_sceneViewport.MaxZ = 0.9f;
    g_device->SetViewport(&g_sceneViewport);

    if (g_depthAtStart != nullptr) { g_depthAtStart->Release(); g_depthAtStart = nullptr; }
    g_device->GetDepthStencilSurface(&g_depthAtStart);

    g_baselineOverrides = 0;
    for (size_t i = 0; i < sizeof(kRenderStates) / sizeof(kRenderStates[0]); ++i) {
        g_renderBaseline[i] = 0xDEADBEEF;
        g_device->GetRenderState(static_cast<D3DRENDERSTATETYPE>(kRenderStates[i].state), &g_renderBaseline[i]);
        if (g_renderBaseline[i] != kRenderStates[i].value) {
            ++g_baselineOverrides;
            Say("note  the device reports render state %s as %lu although %lu was set (not the overlay: nothing has been drawn yet)",
                kRenderStates[i].name, g_renderBaseline[i], kRenderStates[i].value);
        }
    }
    for (size_t i = 0; i < sizeof(kStage0States) / sizeof(kStage0States[0]); ++i) {
        g_stageBaseline[i] = 0xDEADBEEF;
        g_device->GetTextureStageState(0, static_cast<D3DTEXTURESTAGESTATETYPE>(kStage0States[i].state), &g_stageBaseline[i]);
        if (g_stageBaseline[i] != kStage0States[i].value) {
            ++g_baselineOverrides;
            Say("note  the device reports stage 0 %s as %lu although %lu was set (not the overlay: nothing has been drawn yet)",
                kStage0States[i].name, g_stageBaseline[i], kStage0States[i].value);
        }
    }
    for (size_t i = 0; i < sizeof(kLeftBehind) / sizeof(kLeftBehind[0]); ++i) {
        SetLeftBehind(kLeftBehind[i], kLeftBehind[i].value);
        g_leftBaseline[i] = GetLeftBehind(kLeftBehind[i]);
        SetLeftBehind(kLeftBehind[i], kLeftBehind[i].drawing);
        if (g_leftBaseline[i] == GetLeftBehind(kLeftBehind[i]))
            Say("note  the device reports %s as %lu whatever is set, so whether the overlay changes it cannot be seen here", kLeftBehind[i].name, g_leftBaseline[i]);
    }
}

// Compares everything the scene set against what the device reports now. Returns the number of
// differences and describes the first few.
int VerifyState(std::string* details)
{
    int wrong = 0;
    char line[160];
    auto note = [&](const char* text) {
        if (++wrong <= 6) {
            details->append(wrong == 1 ? "" : "; ");
            details->append(text);
        }
    };

    for (size_t i = 0; i < sizeof(kRenderStates) / sizeof(kRenderStates[0]); ++i) {
        DWORD value = 0xDEADBEEF;
        g_device->GetRenderState(static_cast<D3DRENDERSTATETYPE>(kRenderStates[i].state), &value);
        if (value != g_renderBaseline[i]) {
            snprintf(line, sizeof(line), "render state %s is %lu, was %lu", kRenderStates[i].name, value, g_renderBaseline[i]);
            note(line);
        }
    }
    for (size_t i = 0; i < sizeof(kStage0States) / sizeof(kStage0States[0]); ++i) {
        DWORD value = 0xDEADBEEF;
        g_device->GetTextureStageState(0, static_cast<D3DTEXTURESTAGESTATETYPE>(kStage0States[i].state), &value);
        if (value != g_stageBaseline[i]) {
            snprintf(line, sizeof(line), "stage 0 %s is %lu, was %lu", kStage0States[i].name, value, g_stageBaseline[i]);
            note(line);
        }
    }
    for (size_t i = 0; i < sizeof(kLeftBehind) / sizeof(kLeftBehind[0]); ++i) {
        const DWORD value = GetLeftBehind(kLeftBehind[i]);
        if (value != g_leftBaseline[i]) {
            snprintf(line, sizeof(line), "%s %s is %lu, was %lu", kLeftBehind[i].stage < 0 ? "render state" : kLeftBehind[i].stage == 0 ? "stage 0" : "stage 1", kLeftBehind[i].name, value, g_leftBaseline[i]);
            note(line);
        }
    }

    D3DMATRIX m;
    if (FAILED(g_device->GetTransform(D3DTS_WORLD, &m)) || memcmp(&m, &g_world, sizeof(m)) != 0) note("world transform changed");
    if (FAILED(g_device->GetTransform(D3DTS_VIEW, &m)) || memcmp(&m, &g_view, sizeof(m)) != 0) note("view transform changed");
    if (FAILED(g_device->GetTransform(D3DTS_PROJECTION, &m)) || memcmp(&m, &g_projection, sizeof(m)) != 0) note("projection transform changed");

    D3DVIEWPORT8 viewport = {};
    g_device->GetViewport(&viewport);
    if (memcmp(&viewport, &g_sceneViewport, sizeof(viewport)) != 0) {
        snprintf(line, sizeof(line), "viewport is %lu,%lu %lux%lu z %.2f..%.2f", viewport.X, viewport.Y, viewport.Width,
                 viewport.Height, viewport.MinZ, viewport.MaxZ);
        note(line);
    }

    DWORD shader = 0xDEADBEEF;
    g_device->GetVertexShader(&shader);
    if (shader != kVertexFormat) { snprintf(line, sizeof(line), "vertex shader is 0x%lX", shader); note(line); }
    shader = 0xDEADBEEF;
    g_device->GetPixelShader(&shader);
    if (shader != 0) { snprintf(line, sizeof(line), "pixel shader is 0x%lX", shader); note(line); }

    IDirect3DVertexBuffer8* stream = nullptr;
    UINT stride = 0;
    g_device->GetStreamSource(0, &stream, &stride);
    if (stream != g_vertices || stride != sizeof(Vertex)) note("stream 0 changed");
    if (stream != nullptr) stream->Release();

    IDirect3DIndexBuffer8* indexBuffer = nullptr;
    UINT baseVertex = 0xFFFF;
    g_device->GetIndices(&indexBuffer, &baseVertex);
    if (indexBuffer != g_indices || baseVertex != 1) {
        snprintf(line, sizeof(line), "index buffer %s, base vertex index %u (expected 1)", indexBuffer == g_indices ? "kept" : "changed", baseVertex);
        note(line);
    }
    if (indexBuffer != nullptr) indexBuffer->Release();

    IDirect3DBaseTexture8* texture = nullptr;
    g_device->GetTexture(0, &texture);
    if (texture != g_texture) note("texture 0 changed");
    if (texture != nullptr) texture->Release();

    IDirect3DSurface8* target = nullptr;
    IDirect3DSurface8* backBuffer = nullptr;
    g_device->GetRenderTarget(&target);
    g_device->GetBackBuffer(0, D3DBACKBUFFER_TYPE_MONO, &backBuffer);
    if (target != backBuffer) note("render target changed");
    if (target != nullptr) target->Release();
    if (backBuffer != nullptr) backBuffer->Release();

    IDirect3DSurface8* depth = nullptr;
    g_device->GetDepthStencilSurface(&depth);
    if (depth != g_depthAtStart) note("depth buffer changed");
    if (depth != nullptr) depth->Release();

    if (wrong > 6) {
        snprintf(line, sizeof(line), "; and %d more", wrong - 6);
        details->append(line);
    }
    return wrong;
}

int g_stateFaultFrames = 0;      // frames after which the device state was not what the scene set
std::string g_firstStateFault;
bool g_bareScene = false;        // without the triangle, for pictures.h

void RenderFrame()
{
    PumpMessages();
    ReadMouse();

    for (const LeftBehind& entry : kLeftBehind)
        SetLeftBehind(entry, entry.drawing);
    // The viewport is opened up for the clear and put back, as a game does every frame.
    D3DVIEWPORT8 full = {0, 0, static_cast<DWORD>(g_width), static_cast<DWORD>(g_height), 0.0f, 1.0f};
    g_device->SetViewport(&full);
    g_device->Clear(0, nullptr, D3DCLEAR_TARGET | D3DCLEAR_ZBUFFER, g_background, 1.0f, 0);
    g_device->SetViewport(&g_sceneViewport);

    if (SUCCEEDED(g_device->BeginScene())) {
        if (!g_bareScene)
            g_device->DrawIndexedPrimitive(D3DPT_TRIANGLELIST, 0, 3, 0, 1);
        g_device->EndScene();
    }
    for (const LeftBehind& entry : kLeftBehind)
        SetLeftBehind(entry, entry.value);
    if (FAILED(g_device->Present(nullptr, nullptr, nullptr, nullptr)))
        ++g_presentFailures;

    std::string details;
    if (VerifyState(&details) != 0) {
        if (g_stateFaultFrames++ == 0)
            g_firstStateFault = details;
    }
    Sleep(4);
}

void RenderFrames(int count)
{
    for (int i = 0; i < count && !g_quit; ++i)
        RenderFrame();
}

void CheckStateSoFar(const char* phase)
{
    Check(g_stateFaultFrames == 0, "%s: device state after Present is exactly as the scene left it%s%s", phase,
          g_stateFaultFrames == 0 ? "" : " -- ", g_firstStateFault.c_str());
    g_stateFaultFrames = 0;
    g_firstStateFault.clear();
}

// ---------------------------------------------------------------------------------------------
// Reading the back buffer
// ---------------------------------------------------------------------------------------------
struct Image {
    int width = 0, height = 0;
    std::vector<DWORD> pixels;  // 0x00RRGGBB
    DWORD At(int x, int y) const { return pixels[static_cast<size_t>(y) * width + x] & 0x00FFFFFF; }
};

bool CopySurfacePixels(IDirect3DSurface8* surface, const D3DSURFACE_DESC8& desc, Image* image)
{
    D3DLOCKED_RECT locked;
    if (FAILED(surface->LockRect(&locked, nullptr, D3DLOCK_READONLY)))
        return false;
    image->width = static_cast<int>(desc.Width);
    image->height = static_cast<int>(desc.Height);
    image->pixels.resize(static_cast<size_t>(desc.Width) * desc.Height);
    for (UINT y = 0; y < desc.Height; ++y) {
        const BYTE* row = static_cast<const BYTE*>(locked.pBits) + static_cast<size_t>(y) * locked.Pitch;
        DWORD* out = &image->pixels[static_cast<size_t>(y) * desc.Width];
        if (desc.Format == D3DFMT_X8R8G8B8 || desc.Format == D3DFMT_A8R8G8B8) {
            memcpy(out, row, static_cast<size_t>(desc.Width) * 4);
        } else if (desc.Format == D3DFMT_R5G6B5) {
            const WORD* in = reinterpret_cast<const WORD*>(row);
            for (UINT x = 0; x < desc.Width; ++x)
                out[x] = ((in[x] >> 11) << 19) | (((in[x] >> 5) & 0x3F) << 10) | ((in[x] & 0x1F) << 3);
        } else {
            surface->UnlockRect();
            return false;
        }
    }
    surface->UnlockRect();
    return true;
}

bool Capture(Image* image)
{
    IDirect3DSurface8* backBuffer = nullptr;
    if (FAILED(g_device->GetBackBuffer(0, D3DBACKBUFFER_TYPE_MONO, &backBuffer)) || backBuffer == nullptr)
        return false;
    D3DSURFACE_DESC8 desc = {};
    backBuffer->GetDesc(&desc);

    bool ok = false;
    IDirect3DSurface8* copy = nullptr;
    if (SUCCEEDED(g_device->CreateImageSurface(desc.Width, desc.Height, desc.Format, &copy)) && copy != nullptr) {
        if (SUCCEEDED(g_device->CopyRects(backBuffer, nullptr, 0, copy, nullptr)))
            ok = CopySurfacePixels(copy, desc, image);
        copy->Release();
    }
    if (!ok)
        ok = CopySurfacePixels(backBuffer, desc, image);  // the back buffer was created lockable for this
    backBuffer->Release();
    return ok;
}

bool SavePng(const Image& image, const wchar_t* name)
{
    if (image.pixels.empty())
        return false;
    CLSID encoder;
    if (FAILED(CLSIDFromString(L"{557CF406-1A04-11D3-9A73-0000F81EF32E}", &encoder)))  // GDI+'s PNG encoder
        return false;
    Gdiplus::Bitmap bitmap(image.width, image.height, image.width * 4, PixelFormat32bppRGB,
                           reinterpret_cast<BYTE*>(const_cast<DWORD*>(image.pixels.data())));
    const std::wstring path = g_outDir + L"\\" + name;
    return bitmap.Save(path.c_str(), &encoder, nullptr) == Gdiplus::Ok;
}

int ChannelDiff(DWORD a, DWORD b)
{
    int worst = 0;
    for (int shift = 0; shift < 24; shift += 8)
        worst = std::max(worst, std::abs(static_cast<int>((a >> shift) & 0xFF) - static_cast<int>((b >> shift) & 0xFF)));
    return worst;
}

// Pixels that differ by more than `tolerance` in any channel, inside the given rectangle.
int CountDifferent(const Image& a, const Image& b, int left, int top, int right, int bottom, int tolerance)
{
    if (a.width != b.width || a.height != b.height || a.pixels.empty())
        return -1;
    int count = 0;
    for (int y = std::max(0, top); y < std::min(a.height, bottom); ++y)
        for (int x = std::max(0, left); x < std::min(a.width, right); ++x)
            if (ChannelDiff(a.At(x, y), b.At(x, y)) > tolerance)
                ++count;
    return count;
}

int CountDifferent(const Image& a, const Image& b, const RECT& box, int tolerance)
{
    return CountDifferent(a, b, box.left, box.top, box.right, box.bottom, tolerance);
}

// ...and anywhere at all.
int CountDifferent(const Image& a, const Image& b, int tolerance)
{
    return CountDifferent(a, b, 0, 0, a.width, a.height, tolerance);
}

// The rectangle that has all of those in it; an empty one if there are none.
RECT WhereDifferent(const Image& a, const Image& b, int tolerance)
{
    RECT box = {a.width, a.height, 0, 0};
    if (a.width == b.width && a.height == b.height && !a.pixels.empty())
        for (int y = 0; y < a.height; ++y)
            for (int x = 0; x < a.width; ++x)
                if (ChannelDiff(a.At(x, y), b.At(x, y)) > tolerance)
                    box = {std::min<LONG>(box.left, x), std::min<LONG>(box.top, y), std::max<LONG>(box.right, x + 1), std::max<LONG>(box.bottom, y + 1)};
    return box.right > box.left ? box : RECT{};
}

// 300 by 200 pixels in the middle of the screen. The window lies over them on a screen of any size.
RECT TheMiddle()
{
    return RECT{g_width / 2 - 150, g_height / 2 - 100, g_width / 2 + 150, g_height / 2 + 100};
}

// ---------------------------------------------------------------------------------------------
// The test itself
// ---------------------------------------------------------------------------------------------
bool WaitForLog(const char* needle, int frames)
{
    for (int i = 0; i < frames; ++i) {
        if (LogHas(needle))
            return true;
        RenderFrame();
    }
    return LogHas(needle);
}

// For what comes by the clock, such as what a pointer that rests on something brings up: a frame here is 5 to 16 ms long.
void RenderFor(ULONGLONG milliseconds)
{
    const ULONGLONG started = GetTickCount64();
    do
        RenderFrame();
    while (GetTickCount64() - started < milliseconds && !g_quit);
}

// The number that follows the last occurrence of `needle` in the log, or -1.
int LogLastNumber(const char* needle)
{
    const std::string& text = ReadLog();
    const size_t at = text.rfind(needle);
    if (at == std::string::npos)
        return -1;
    return atoi(text.c_str() + at + strlen(needle));
}

// Where the overlay's pointer is. It starts in the middle of the screen and moves only when the
// scripted DirectInput mouse does.
float g_pointerX = 960.0f, g_pointerY = 540.0f;
bool g_gameSawIdleMouse = true;  // while the overlay had the mouse, the game's own reads stayed empty

// From one side of the screen to the other in 40 frames, whatever its size: a fifth of a second.
void MovePointerTo(float targetX, float targetY)
{
    const float most = static_cast<float>(g_width) / 40.0f;
    while (std::abs(targetX - g_pointerX) >= 1.0f || std::abs(targetY - g_pointerY) >= 1.0f) {
        const long stepX = static_cast<long>(std::max(-most, std::min(most, targetX - g_pointerX)));
        const long stepY = static_cast<long>(std::max(-most, std::min(most, targetY - g_pointerY)));
        g_script.dx = stepX;
        g_script.dy = stepY;
        RenderFrame();
        g_gameSawIdleMouse = g_gameSawIdleMouse && LastStateIsIdle();
        g_pointerX += static_cast<float>(stepX);
        g_pointerY += static_cast<float>(stepY);
    }
    g_script.dx = g_script.dy = 0;
    RenderFrames(2);
}

void ClickPolled()
{
    g_script.button0 = true;
    RenderFrames(3);
    g_gameSawIdleMouse = g_gameSawIdleMouse && LastStateIsIdle();
    g_script.button0 = false;
    RenderFrames(4);
}

// Moves to a control whose place the overlay wrote to its log ("<what> centre at x, y") and clicks it.
bool ClickLogged(const char* what)
{
    const std::string needle = std::string(what) + " centre at ";
    float x = 0, y = 0;
    if (!LogLastPoint(needle.c_str(), &x, &y))
        return false;
    MovePointerTo(x, y);
    ClickPolled();
    return true;
}

// What the test was told about the run.
struct Run {
    bool miniData = true;    // the hand-made install's data (exact numbers are known), not a real install's
    bool slowData = false;   // the plugin holds the data back until the window is open
    bool everything = false; // show = all; otherwise only what the save game lists as visited
    std::wstring saveFrom;   // a later save game to write half-way through, as the game would...
    std::wstring saveTo;     // ...and the file it replaces (only ever in the test's own folder)
    std::string font = "missing";  // which font the window should have, see the top of this file
    bool fade = true;        // the window fades in when it opens
    bool tight = false;      // a back buffer of 800x600...
    bool large = false;      // ...or the short test on one of 2560x1600; without either it is 1920x1080
    bool brief = false;      // the short walk through the tabs: each comes up once
    std::string mouse;       // where the window's mouse comes from, if not the usual way (see check_mouse.h)
    std::string live;        // which of the live probe's tests to run (see check_live.h); empty for none
    bool saveFaults = false; // the short test in which looking at the save games fails (test_save_faults)
    bool locked = false;     // the short test of a page that needs a module
    bool faultThrows = false; // the fault asked for is a C++ exception (test_fault_throw), not an access violation
    int outOfStack = 0;      // it is the stack running out, and where (test_fault_stack, see src/plugin/config.h)
    // The ship's memory is on (remember = on in the run's ini): the script says so, and the checks of the
    // database compare it with what the plugin's log says.
    bool remember = false;
    bool secondStart = false; // the run's folder once more, see check_second_start.h...
    std::string firstStart;   // ...and the plugin's log of the first time
    std::wstring pictures;    // no test but the wiki's pictures: the file with the steps, see pictures.h
    // Whether the history is exactly that of the made-up evening, so that its numbers are known. With the
    // memory on it also has every save the test has written over since: see check_any_history.h.
    bool ExactHistory() const { return miniData && !remember; }
    SIZE Screen() const { return tight ? SIZE{800, 600} : large ? SIZE{2560, 1600} : SIZE{1920, 1080}; }
    // Another one, for a change of resolution: the least a game of that time knows, or a larger one, with larger letters.
    SIZE OtherScreen() const { return tight ? SIZE{640, 480} : SIZE{2560, 1440}; }
};

bool CopyBytes(const std::wstring& from, const std::wstring& to)
{
    FILE* in = _wfopen(from.c_str(), L"rb");
    if (in == nullptr)
        return false;
    std::string bytes;
    char chunk[4096];
    for (size_t got; (got = fread(chunk, 1, sizeof(chunk), in)) > 0;)
        bytes.append(chunk, got);
    fclose(in);
    FILE* out = _wfopen(to.c_str(), L"wb");  // written afresh, so it carries the time of writing
    if (out == nullptr)
        return false;
    const bool ok = fwrite(bytes.data(), 1, bytes.size(), out) == bytes.size();
    fclose(out);
    return ok;
}

// Says that the file was written so many milliseconds before now.
bool DateBack(const std::wstring& path, unsigned milliseconds)
{
    const HANDLE file = CreateFileW(path.c_str(), FILE_WRITE_ATTRIBUTES, FILE_SHARE_READ | FILE_SHARE_WRITE | FILE_SHARE_DELETE, nullptr, OPEN_EXISTING, 0, nullptr);
    if (file == INVALID_HANDLE_VALUE)
        return false;
    FILETIME now;
    GetSystemTimeAsFileTime(&now);
    ULARGE_INTEGER then = {{now.dwLowDateTime, now.dwHighDateTime}};
    then.QuadPart -= static_cast<ULONGLONG>(milliseconds) * 10000;
    const FILETIME written = {then.LowPart, then.HighPart};
    const bool ok = SetFileTime(file, nullptr, nullptr, &written) != FALSE;
    CloseHandle(file);
    return ok;
}

// Whether the frame's pixel at (x, y) is that colour, give or take what filtering leaves.
bool PixelIs(const Image& image, float x, float y, DWORD rgb)
{
    const int px = static_cast<int>(x), py = static_cast<int>(y);
    if (image.pixels.empty() || px < 0 || py < 0 || px >= image.width || py >= image.height)
        return false;
    return ChannelDiff(image.At(px, py), rgb) <= 10;
}

DWORD PixelAt(const Image& image, float x, float y)
{
    const int px = static_cast<int>(x), py = static_cast<int>(y);
    return image.pixels.empty() || px < 0 || py < 0 || px >= image.width || py >= image.height ? 0xFF000000 : image.At(px, py);
}

// The colours of the hand-made install's icons (tests/fixtures/icons/make_icons.py): each is one
// colour all over, but for a white square in its top left corner.
DWORD MiniIconColour(const std::string& good)
{
    if (good == "commodity_gold") return 0xE0B020;
    if (good == "commodity_water") return 0x2060E0;
    if (good == "commodity_engines") return 0x9696A0;
    return 0xFF000000;  // nothing is this colour
}

// The text between the last occurrence of `before` in the log and the next `until`.
std::string LogLastWord(const char* before, char until)
{
    const std::string& text = ReadLog();
    const size_t at = text.rfind(before);
    if (at == std::string::npos)
        return std::string();
    const size_t start = at + strlen(before), end = text.find(until, start);
    return end == std::string::npos ? std::string() : text.substr(start, end - start);
}

bool WaitForLogSeconds(const char* needle, int seconds)
{
    const ULONGLONG started = GetTickCount64();
    while (!LogHas(needle) && GetTickCount64() - started < static_cast<ULONGLONG>(seconds) * 1000)
        RenderFrame();
    return LogHas(needle);
}

// Which font the window ended up with, by the plugin's own account.
void CheckFont(const Run& run)
{
    const int complaints = LogCount("overlay: the game's font is not used (");
    if (run.font == "game")
        Check(LogHas(", font Agency FB ") && complaints == 0, "font: the window uses the game's own font");
    else if (run.font == "system")
        Check(LogHas(", font Segoe UI ") && complaints == 0, "font: font = system keeps the system's font, and nothing is said about the game's");
    else
        Check(LogHas(", font Segoe UI ") && complaints == 1 && LogHas(run.font == "broken" ? "is damaged or not a TrueType font" : "is not there"),
              "font: the game's font %s, so the system's is used and the log says so in one line (%d)",
              run.font == "broken" ? "is damaged" : "is missing", complaints);
}

// The part of the screen that is well inside the overlay's window: it is centred, 1140 x 660 at
// scale 1, and leaves a margin on a small screen.
RECT InsideTheWindow()
{
    const float scale = std::max(1.0f, static_cast<float>(g_height) / 1080.0f);
    const int halfWidth = static_cast<int>(std::min(1140.0f * scale, static_cast<float>(g_width) - 80.0f) * 0.5f) - 4;
    const int halfHeight = static_cast<int>(std::min(660.0f * scale, static_cast<float>(g_height) - 60.0f) * 0.5f) - 4;
    return RECT{g_width / 2 - halfWidth, g_height / 2 - halfHeight, g_width / 2 + halfWidth, g_height / 2 + halfHeight};
}

// The window has its size and its place, and nothing is drawn beside it: 1140 by 660, times the scale, in the middle of a
// screen that has the room; on a small one all but a margin of 40 by 30. `with` and `without`: the screen with the window and without.
void CheckWhereItIs(const char* where, const Image& with, const Image& without)
{
    const RECT in = InsideTheWindow(), wanted = {in.left - 4, in.top - 4, in.right + 4, in.bottom + 4}, drawn = WhereDifferent(with, without, 8);
    Check(std::abs(drawn.left - wanted.left) <= 1 && std::abs(drawn.top - wanted.top) <= 1 && std::abs(drawn.right - wanted.right) <= 1 && std::abs(drawn.bottom - wanted.bottom) <= 1,
          "%s: the window is %ld by %ld in the middle of the %d by %d, and nothing is drawn beside it (from %ld, %ld to %ld, %ld)", where, wanted.right - wanted.left, wanted.bottom - wanted.top,
          g_width, g_height, drawn.left, drawn.top, drawn.right, drawn.bottom);
}

// The scene behind the window turns white, and the window must hardly change: that is what keeps
// it readable in front of a sun or a planet.
void CheckOverWhite()
{
    MovePointerTo(static_cast<float>(g_width / 2), static_cast<float>(InsideTheWindow().top + 6));  // off the rows, so no tooltip comes up in between
    RenderFrames(3);
    // Only a page that stands still tells something about the scene: at this point of the walk the patrols may still be on their way,
    // and with them the marks in the Scan column. So the dark scene is looked at before and after, and all of it again if they differ.
    const RECT box = InsideTheWindow();
    Image dark, bright, darkAgain;
    int looks = 0, moved = 0;
    do {
        Capture(&dark);
        g_background = 0xFFFFFFFF;
        RenderFrames(2);
        Capture(&bright);
        g_background = kBackground;
        RenderFrames(2);
        Capture(&darkAgain);
        moved = CountDifferent(dark, darkAgain, box, 0);
    } while (moved != 0 && ++looks < 10);
    SavePng(bright, L"2a-over-white.png");

    int worst = 0;
    if (!dark.pixels.empty() && !bright.pixels.empty())
        for (int y = box.top; y < box.bottom; ++y)
            for (int x = box.left; x < box.right; ++x)
                worst = std::max(worst, ChannelDiff(dark.At(x, y), bright.At(x, y)));
    const int sceneChange = ChannelDiff(kBackground & 0xFFFFFF, 0xFFFFFF);
    Check(moved == 0 && worst > 0 && worst * 10 <= sceneChange, "look: at most a tenth of the scene shines through the window (%d of %d; the page changed by itself %d times meanwhile%s)", worst,
          sceneChange, looks, moved == 0 ? "" : ", and did not come to rest");
}

// Whether there is a line under the letters at that point, as under every name that leads to a page: a row of
// pixels all alike but for the letters that reach through it, and other than the row above it or below. It ends
// where the name does: one that runs on is the edge of something. And it is right under the letters (6 to 9 pixels
// below their middle, 13 in the large window): lower down lies the edge of the picture beside a good's name.
bool LineUnder(const Image& image, float x, float y)
{
    const int reach = g_height > 1200 ? 14 : 8, deep = g_height > 1200 ? 17 : 10;
    const auto alike = [&](int row, DWORD colour) {
        int count = 0;
        for (int dx = -reach; dx <= reach; ++dx)
            count += ChannelDiff(PixelAt(image, x + static_cast<float>(dx), static_cast<float>(row)), colour) <= 12;
        return count;
    };
    const int all = reach * 2 + 1, longest = g_height > 1200 ? 420 : 240;
    const auto runs = [&](int row, DWORD colour) {
        int length = 0;
        for (const int step : {-1, 1})
            for (int dx = step, others = 0; others <= 6 && length <= longest; dx += step) {
                const bool same = ChannelDiff(PixelAt(image, x + static_cast<float>(dx), static_cast<float>(row)), colour) <= 12;
                others = same ? 0 : others + 1;
                length += same;
            }
        return length;
    };
    for (int row = static_cast<int>(y) + deep / 2 - 1; row <= static_cast<int>(y) + deep; ++row) {
        const DWORD here = PixelAt(image, x, static_cast<float>(row)), side = PixelAt(image, x + static_cast<float>(reach), static_cast<float>(row));
        for (const DWORD colour : {here, side})
            if (alike(row, colour) * 10 >= all * 8 && alike(row + 2, colour) * 10 <= all * 2 && runs(row, colour) <= longest)
                return true;
    }
    return false;
}

// The look of a name that leads to a page, the same on every page: `what` is how the log names it. `left`: what
// can be pressed is a row, and the name is up to that far to the left of its middle, at 800 x 600 (a page's right half,
// where all of these rows are, is twice as wide at 1920 x 1080, and three times in the large window). `leave`: with the
// pointer off everything; what is only there for as long as something is pointed at is looked at with the pointer on that.
void CheckNameLook(const char* where, const std::string& what, float left = 0.0f, bool leave = true)
{
    if (leave)
        MovePointerTo(static_cast<float>(g_width / 2), static_cast<float>(InsideTheWindow().top + 6));
    RenderFrames(3);
    Image shot;
    Capture(&shot);
    float x = 0, y = 0;
    const bool placed = LogLastPoint((what + " centre at ").c_str(), &x, &y);
    bool line = false;
    left *= g_height > 1200 ? 3.0f : g_width > 1000 ? 2.0f : 1.0f;
    for (float back = 0.0f; placed && !line && back <= left; back += 8.0f)
        line = LineUnder(shot, x - back, y);
    Check(line, "names: %s: a name that leads to a page has a line under it (%s, at %.0f, %.0f)", where, what.c_str(), x, y);
}

// The three trade tabs, with the overlay open: bring each up, change something, and see that the
// right thing was shown. `miniData` says the host runs on the hand-made install, whose numbers
// are known exactly; on a real install's data only "something sensible" can be asked for.
// The checks of what was added after the three trade tabs; see the end of WalkTheTabs.
#include "check_pilot.h"
#include "check_routes.h"
#include "check_stations_items.h"
#include "check_any_history.h"
#include "check_map_log.h"
#include "check_landing.h"
#include "check_window.h"
#include "check_reputation.h"
#include "check_black_market.h"
#include "check_history.h"
#include "check_database.h"
#include "check_market.h"
#include "check_text_keys_walk.h"

void CheckTabsBeforeTheData();

// From the open window to the data being there, for the whole walk and the short one.
void CheckTheDataArrives(const Run& run)
{
    // With the made-up saves, the player has landed on two of the hand-made install's four bases.
    const bool miniData = run.miniData, visited = !run.everything;
    const auto onlyRoutesSoFar = [] { return LogLastWord("ui: showing tab '", '\'') == "Trade Routes" && LogCount("ui: showing tab '") == 1; };
    bool opensOnRoutes = true;
    if (run.slowData) {
        // The plugin was told to hold the data back: the window is open with nothing to show yet.
        RenderFrames(8);
        Check(!LogHas("data: index ready") && LogHas("ui: the window is open before the data is read"),
              "late data: the window opens before the data is read, and says so");
        const HeadSaid head = HeadSays();
        Check(head.left == "Reading the game's last save..." && head.right == (visited ? "only where you have been" : "every base and system"),
              "late data: and so does the line at its top, which has its place from the start (%s)", LogLastWord("ui: head: ", '\r').c_str());
        Image waiting;
        Capture(&waiting);
        SavePng(waiting, L"2-waiting-for-data.png");
        if (run.brief) {
            opensOnRoutes = onlyRoutesSoFar();
            CheckTabsBeforeTheData();
        }
    }
    // By the clock, not by frames: how long the reading takes does not depend on the frame rate.
    Check(WaitForLogSeconds("data: index ready", 20), "data: the game's data files were read in the background");
    RenderFrames(4);
    if (!visited)
        Check(LogHas("data: showing everything (show = all)") && !LogHas("data: visited:"), "show = all: everything is shown, whatever the save game lists as visited");
    else if (miniData)
        Check(LogHas("data: visited: 2 systems, 2 bases, 0 jump holes (AutoSave.fl"),
              "visited: read from the newest save game, which is not Restart.fl");
    else
        Check(LogHas("data: visited: ") && LogLastNumber("data: visited: ") > 0, "visited: read from the newest save game");
    if (!run.slowData || !run.brief)  // else it was looked at before the test pressed the tabs
        opensOnRoutes = onlyRoutesSoFar();
    Check(opensOnRoutes, "tabs: the window opens on Trade Routes");
}

#include "check_brief.h"

void WalkTheTabs(const Run& run)
{
    if (run.brief)
        return WalkBriefly(run);
    const bool miniData = run.miniData, visited = !run.everything;
    CheckTheDataArrives(run);
    OpenOnTheRoutes(run);
    const int routes = LogLastNumber("ui: trade routes: ");
    const bool plenty = !visited && RouteSettings("from -1");  // the whole of a real install, and no pilot of its own to start from
    // From Beta Station, once hostile Planet Alpha counts: water to Alpha, and with show = all to Delta Base too.
    Check(!miniData ? routes > (plenty ? 1000 : 0) : routes == (visited ? 1 : 2), "trade routes: the table is filled (%d routes)", routes);

    // The pictures are read after the data, in the background, and then drawn beside the names.
    Check(WaitForLogSeconds("data: icons: ", 15), "icons: the goods' pictures were read in the background");
    if (miniData)
        Check(LogHas("data: icons: 4 pictures for 6 of 8 goods") && LogHas("gun.3db: the picture is empty"),
              "icons: four of the five icon files could be read, and the log names the one that could not");
    else
        Check(LogLastNumber("data: icons: ") > 50, "icons: the install's pictures were read (%d)", LogLastNumber("data: icons: "));
    Check(WaitForLog("ui: first route's picture (", 30), "icons: the first route is drawn with its good's picture");
    RenderFrames(2);
    Image shot;
    Capture(&shot);
    SavePng(shot, L"2a-trade-routes.png");
    CheckTheColumns("trade routes");
    if (miniData) {
        const std::string good = LogLastWord("ui: first route's picture (", ')');
        float x = 0, y = 0;
        const bool placed = LogLastPoint(("ui: first route's picture (" + good + ") centre at ").c_str(), &x, &y);
        Check(placed && PixelIs(shot, x, y, MiniIconColour(good)), "icons: the first route's picture has the colour of %s's icon (0x%06lX at %.0f, %.0f)",
              good.c_str(), PixelAt(shot, x, y), x, y);
    }

    CheckOverWhite();

    Check(ClickLogged("ui: 'Round trip' box"), "trade routes: the Round trip box can be found and clicked");
    const int trips = LogLastNumber("ui: trade routes: ");
    Check(LogHas("round trips (hold") && (!miniData ? trips > (plenty ? 100 : 0) : trips == (visited ? 1 : 2)),
          "trade routes: ticking Round trip refills the table (%d round trips)", trips);
    RenderFrames(3);
    const int topProfit = LogLastNumber("first row's profit ");
    // 35 water to Planet Alpha for 1,050 and, with the 12,345 credits, 35 gold back for 3,500.
    Check(!miniData ? topProfit > 0 : topProfit == 4550,
          "trade routes: the round trips are still listed best first (first row earns %d)", topProfit);
    Capture(&shot);
    SavePng(shot, L"2b-round-trips.png");
    CheckTheColumns("round trips");

    Check(ClickLogged("ui: tab 'Stations'") && WaitForLog("ui: showing tab 'Stations'", 10), "tabs: a click brings up Stations");
    RenderFrames(4);
    const int bases = LogLastNumber("ui: stations: ");
    Check(!miniData ? bases > (visited ? 0 : 150) : bases == (visited ? 2 : 7), "stations: the list is filled (%d bases)", bases);
    Check(miniData ? LogHas("ui: station 'Beta Station': 3 market lines") : LogHas("ui: station '"),
          "stations: the first base's market is shown");
    Capture(&shot);
    SavePng(shot, L"2c-stations.png");
    CheckNoNameIsCut("stations: ships", "ui: ships");
    CheckNoNameIsCut("stations: equipment", "ui: equipment");

    Check(ClickLogged("ui: tab 'Items'") && WaitForLog("ui: showing tab 'Items'", 10), "tabs: a click brings up Items");
    RenderFrames(4);
    const int everything = LogLastNumber("ui: items: ");
    Check(!miniData ? everything > (visited ? 0 : 500) : everything == (visited ? 5 : 7),
          "items: with nothing typed, the whole list is shown (%d)", everything);
    Check(ClickLogged("ui: item search box"), "items: the search box can be found and clicked");
    const int charsBefore = g_chars['g'] + g_chars['o'] + g_chars['l'] + g_chars['d'];
    for (const char key : {'G', 'O', 'L', 'D'}) {
        PostKey(key);
        RenderFrames(2);
    }
    RenderFrames(2);
    const int found = LogLastNumber("ui: items: ");
    Check(LogHas("matches for 'gold'") && (miniData ? found == 1 : found >= 1), "items: typing \"gold\" narrows the list (%d left)", found);
    Check(LogHas("ui: item 'Gold': sold at "), "items: Gold's sellers and buyers are shown");
    Check(g_chars['g'] + g_chars['o'] + g_chars['l'] + g_chars['d'] == charsBefore, "items: what is typed into the box does not reach the game");
    Check(WaitForLog("ui: item 'Gold': picture centre at ", 20), "icons: the item's page shows its picture, large");
    RenderFrames(2);
    Capture(&shot);
    SavePng(shot, L"2d-items.png");
    CheckNoNameIsCut("items: who sells it", "ui: sellers");
    CheckNoNameIsCut("items: who only buys it", "ui: buyers");
    if (miniData) {
        // The right way up and in the right colours: the white square is in the top left corner.
        float x = 0, y = 0, side = 0;
        const bool placed = sscanf(LogLastWord("ui: item 'Gold': picture centre at ", '\n').c_str(), "%f, %f, side %f", &x, &y, &side) == 3;
        const float off = side * 0.375f;  // from the centre to the middle of a corner square
        Check(placed && side >= 32.0f && PixelIs(shot, x, y, 0xE0B020), "icons: Gold's large picture is gold in the middle (0x%06lX at %.0f, %.0f, %.0f px a side)",
              PixelAt(shot, x, y), x, y, side);
        Check(placed && PixelIs(shot, x - off, y - off, 0xFFFFFF) && PixelIs(shot, x + off, y - off, 0xE0B020) && PixelIs(shot, x - off, y + off, 0xE0B020),
              "icons: it is the right way up (top left 0x%06lX, top right 0x%06lX, bottom left 0x%06lX)", PixelAt(shot, x - off, y - off),
              PixelAt(shot, x + off, y - off), PixelAt(shot, x - off, y + off));
    }

    if (!run.saveFrom.empty()) {
        // The game saves again: by now the player has landed on all four bases. Nothing is clicked
        // or typed; the window has to notice by itself.
        Check(LogHas("ui: item 'Gold': sold at 1 bases, only bought at 1"), "visited: Gold is listed at the two bases landed on");
        Check(CopyBytes(run.saveFrom, run.saveTo), "visited: the test wrote a newer save game");
        const ULONGLONG saved = GetTickCount64();
        Check(WaitForLogSeconds("data: visited: 4 systems, 4 bases, 1 jump holes (AutoSave.fl", 15),
              "visited: the newer save game is picked up while the window is open");
        const ULONGLONG waited = GetTickCount64() - saved;
        Check(waited >= 950, "visited: but not before it is a second old, as the game may still be writing it (after %llu ms)", waited);
        RenderFrames(4);
        Check(LogHas("ui: item 'Gold': sold at 1 bases, only bought at 3"), "visited: the tab on screen follows without being touched");
        Check(LogLastNumber("ui: items: ") == 1 && LogHas("ui: items: 1 matches for 'gold'"), "visited: what was typed into the search box is kept");
        Capture(&shot);
        SavePng(shot, L"2e-after-saving.png");
    }

    // What came after the three trade tabs, each part's checks in a file of its own. By now, on
    // the made-up saves, the game has "saved again": see the top of check_pilot.h for where that
    // leaves the pilot. Each leaves the window open, on whatever tab it likes.
    CheckPilotAndSounds(run);
    CheckRoutesMore(run);
    CheckStationsAndItemsMore(run);
    CheckMapAndLog(run);
    CheckTabBar();
    CheckHeadLine(run);
    CheckReputation(run);
    CheckBlackMarket(run);
    CheckHistory(run);
    CheckDatabase(run);
    CheckMarket(run);
    CheckWhereNobodyLands(run);
    CheckKeysTheGameTakes();
    CheckKeysStayInTheBox();

    // Back to the tab the rest of the test works on.
    Check(ClickLogged("ui: tab 'Diagnostics'") && WaitForLog("ui: showing tab 'Diagnostics'", 10), "tabs: a click brings up Diagnostics");
    RenderFrames(4);
}

bool g_fades = true;  // the window fades in when it opens (fade_ms is not 0)

// While the window fades in its colours are not yet its own, so wait until the plugin says it is done.
void WaitForFade(int expectedOpens)
{
    const ULONGLONG started = GetTickCount64();
    while (g_fades && LogCount("overlay: faded in after ") < expectedOpens && GetTickCount64() - started < 5000)
        RenderFrame();
    RenderFrame();
}

bool OpenOverlay(int expectedOpens)
{
    PostKey(g_hotkey);
    RenderFrames(8);
    WaitForFade(expectedOpens);
    return LogCount("] overlay opened\r") == expectedOpens;
}

bool CloseOverlayWithEscape(int expectedCloses)
{
    PostKey(VK_ESCAPE);
    RenderFrames(6);
    return LogCount("] overlay closed\r") == expectedCloses;
}

#include "check_r3a_opus.h"
#include "check_c3h_fable.h"
#include "check_c3h_opus.h"
#include "check_stack.h"

// The plugin faults on purpose while drawing (see the top of this file). Nothing the game can
// observe may change: its frames, its device state, its input, Reset, and the device's lifetime.
int RunFaultTest(const Run& run, const Image& closed)
{
    g_script.dx = 0;
    g_script.dy = 0;
    if (run.outOfStack == 0)
        g_expectFault = true;
    else
        ExpectToRunOutOfStack();
    PostKey(VK_F11);
    RenderFrame();
    // The pilot presses a button in the window, and holds it over what comes; not if that is a fault in looking at the
    // mouse, after which nothing is kept from the game any more.
    g_script.button0 = run.outOfStack < 3;
    int gameSawPress = 0;
    for (int i = 0; i < 10; ++i) {  // the overlay opens, draws, and faults on the frame the ini names
        if (run.outOfStack != 0)
            MakeItRunOut(run.outOfStack, i);
        RenderFrame();
        gameSawPress += g_lastState.rgbButtons[0] != 0;
    }
    g_expectFault = false;

    Check(LogCount("] overlay opened\r") == 1, "fault: F11 opened the overlay");
    if (run.outOfStack == 0)
        Check(LogHas("self-test: faulting on purpose"), "fault: the plugin faulted on purpose while drawing");
    const char* const wanted = run.outOfStack != 0 ? "fault 0xC00000FD" : run.faultThrows ? "fault 0xE06D7363" : "fault 0xC0000005";
    Check(LogHas(wanted), "fault: the %s was caught and logged (%s; the log says 0x%s)",
          run.outOfStack != 0 ? "stack's end" : run.faultThrows ? "C++ exception" : "access violation", wanted, LogLastWord("fault 0x", ' ').c_str());
    if (run.outOfStack != 0)
        CheckTheStack(run.outOfStack);
    Check(LogHas("the overlay is switched off for this session"), "fault: the overlay switched itself off");
    Check(LogCount("fault 0x") == 1, "fault: nothing else failed while cleaning up (%d fault lines)", LogCount("fault 0x"));
    Check(!LogHas("the window's lock is left at depth"), "fault: the window's lock was given back exactly once");
    // This run's ini says nothing about the Diagnostics tab beyond what the shipped one says.
    Check(LogHas("ui: tab 'Items' centre at ") && !LogHas("ui: tab 'Diagnostics'"), "tabs: unless asked for, there is no Diagnostics tab");
    Check(g_presentFailures == 0, "fault: every Present still succeeded (%d failures)", g_presentFailures);
    CheckStateSoFar("fault");

    Image after;
    Capture(&after);
    SavePng(after, L"2-after-fault.png");
    const int residue = CountDifferent(closed, after, 0);
    Check(residue == 0, "fault: the game's frames are back to what they were, pixel for pixel (%d differ)", residue);

    Check(gameSawPress == 0, "fault: a button pressed in the window and still held does not turn into a press in the game (it saw one in %d frames)", gameSawPress);
    g_script.button0 = false;
    RenderFrames(2);
    g_script.button0 = true;
    RenderFrames(1);
    Check(g_lastState.rgbButtons[0] == 0x80, "fault: let go and pressed again it is the game's");
    g_script.button0 = false;

    PostKey('C');
    g_script.dx = 3;
    g_script.dy = 2;
    RenderFrames(3);
    Check(g_keyDowns['C'] == 1 && g_keyUps['C'] == 1, "fault: keys reach the game again (down %d, up %d)", g_keyDowns['C'], g_keyUps['C']);
    Check(g_lastState.lX == 3 && g_lastState.lY == 2, "fault: the game has its mouse back (%ld, %ld)", g_lastState.lX, g_lastState.lY);

    PostKey(VK_F11);
    RenderFrames(6);
    Check(LogCount("] overlay opened\r") == 1, "fault: the hotkey does not bring the overlay back in this session");
    Image stillClosed;
    Capture(&stillClosed);
    Check(CountDifferent(closed, stillClosed, 0) == 0, "fault: and nothing is drawn");
    CheckDatabaseAfterFault(run);

    const SIZE other = run.OtherScreen();
    g_pp.BackBufferWidth = static_cast<UINT>(other.cx);
    g_pp.BackBufferHeight = static_cast<UINT>(other.cy);
    if (g_depthAtStart != nullptr) { g_depthAtStart->Release(); g_depthAtStart = nullptr; }
    const HRESULT resetResult = g_device->Reset(&g_pp);
    Check(resetResult == D3D_OK, "fault: Reset still succeeds, so nothing of the overlay's was left on the device (0x%08lX)",
          static_cast<unsigned long>(resetResult));
    if (resetResult == D3D_OK) {
        g_width = other.cx;
        g_height = other.cy;
        ApplySceneState();
        g_stateFaultFrames = 0;
        RenderFrames(4);
        CheckStateSoFar("fault, after Reset");
    }

    ReleaseSceneResources();
    ULONG left = g_device->Release();
    g_device = nullptr;
    Check(left == 0, "fault: the device's reference count reaches zero (left %lu)", left);
    left = g_d3d->Release();
    g_d3d = nullptr;
    Check(left == 0, "fault: the Direct3D object's reference count reaches zero (left %lu)", left);
    Check(g_presentFailures == 0, "fault: Present never failed (%d failures)", g_presentFailures);
    Check(!LogHas("imgui assertion failed"), "log: no Dear ImGui assertion");

    if (g_mouse != nullptr) {
        g_mouse->Unacquire();
        g_mouse->Release();
    }
    if (g_directInput != nullptr)
        g_directInput->Release();
    return g_failures;
}

// The window on a large screen: the tabs once more, for their pictures, and what drawing them takes.
int RunLargeTest(const Run& run)
{
    g_script.dx = 0;
    g_script.dy = 0;
    Check(LogHas("scale 1.48"), "large: the window's scale follows the height of the screen");
    CheckFont(run);
    Check(OpenOverlay(1), "large: F11 opens the overlay");
    WalkTheTabs(run);
    Check(ClickLogged("ui: tab 'Trade Routes'"), "large: back to Trade Routes");
    RenderFrames(4);
    const ULONGLONG started = GetTickCount64();
    RenderFrames(200);
    Say("note  Trade Routes, 200 frames: %.2f ms each, of which the test itself sleeps at least 4", static_cast<double>(GetTickCount64() - started) / 200.0);
    Check(CloseOverlayWithEscape(1), "large: Esc closes the overlay");
    Say("note  Trade Routes at this size takes %d draw calls a frame", LogLastNumber("measure (closed): last frame "));
    Say("note  the letters' texture is %s", LogLastWord("overlay: font texture ", '\r').c_str());
    CheckStateSoFar("large");
    CheckDatabaseClosed(run);
    LookOnceMore(run, 2);
    CheckScaleFollowsTheScreen();

    ReleaseSceneResources();
    ULONG left = g_device->Release();
    g_device = nullptr;
    Check(left == 0, "large: the device's reference count reaches zero (left %lu)", left);
    left = g_d3d->Release();
    g_d3d = nullptr;
    Check(left == 0, "large: the Direct3D object's reference count reaches zero (left %lu)", left);
    Check(!LogHas("fault 0x") && !LogHas("imgui assertion failed") && !LogHas("stays off"), "log: no fault, no assertion, nothing switched off");
    if (g_mouse != nullptr) {
        g_mouse->Unacquire();
        g_mouse->Release();
    }
    if (g_directInput != nullptr)
        g_directInput->Release();
    return g_failures;
}

#include "check_live.h"
#include "check_save_faults.h"
#include "check_locked.h"
#include "check_second_start.h"
#include "check_mouse.h"
#include "pictures.h"

// ReShade writes a banner across the top of the screen for the first seconds of a run. The test
// compares frames taken minutes apart pixel for pixel, so every picture it compares with is taken
// after the banner has gone. On plain Direct3D there is none, and this returns at once.
void WaitForReShadesBanner()
{
    const ULONGLONG started = GetTickCount64();
    Image image;
    while (Capture(&image) && ChannelDiff(PixelAt(image, static_cast<float>(g_width / 2), 12.0f), kBackground & 0xFFFFFF) > 8 && GetTickCount64() - started < 15000)
        RenderFrame();
}

int RunTest(const char* label, bool faultTest, const Run& run)
{
    Say("TradeView overlay test, stack: %s%s", label, faultTest ? " (fault on purpose)" : "");

    // --- start-up, in the order the game does it ---------------------------------------------
    wchar_t exePath[MAX_PATH];
    GetModuleFileNameW(nullptr, exePath, MAX_PATH);
    std::wstring folder(exePath);
    folder.erase(folder.find_last_of(L'\\'));

    if (!CheckLogFolder(folder))
        return g_failures;  // it would write into the player's own folder
    if (!faultTest && !run.large && !run.saveFaults && !run.secondStart && run.pictures.empty() && run.mouse.empty() && (run.live.empty() || run.live == "off"))
        CheckLogLimit();
    const HMODULE plugin = LoadLibraryW((folder + L"\\TradeView.dll").c_str());
    if (!Check(plugin != nullptr, "TradeView.dll loads (error %lu)", plugin ? 0 : GetLastError()))
        return g_failures;
    Check(LogHas("hook: rp8.dll's import of d3d8.dll!Direct3DCreate8 now goes through TradeView"),
          "log: the Direct3DCreate8 import was redirected");
    CheckSettings(run);
    if (!run.live.empty())
        PrepareLive(run, plugin, folder);
    if (run.mouse == "window")
        PrepareMouse(plugin);

    const SIZE screen = run.Screen();
    if (!Check(CreateHostWindow(screen.cx, screen.cy), "window created"))
        return g_failures;
    if (!Check(CreateMouse(), "DirectInput mouse created, with the scripted layer on its read methods"))
        return g_failures;

    g_d3d = Rp8Direct3DCreate8(kD3D8SdkVersion);
    if (!Check(g_d3d != nullptr, "Direct3DCreate8 returned an object"))
        return g_failures;
    Check(LogHas("hook: IDirect3D8::CreateDevice now goes through TradeView"), "log: IDirect3D8::CreateDevice hooked");

    if (!Check(CreateDevice(screen.cx, screen.cy), "device created (%ldx%ld, windowed)", screen.cx, screen.cy))
        return g_failures;
    g_pointerX = static_cast<float>(g_width / 2);
    g_pointerY = static_cast<float>(g_height / 2);
    Check(LogHas("hook: the device's Release, Reset and Present now go through TradeView"), "log: device Release/Reset/Present hooked");
    if (!Check(CreateSceneResources(), "scene resources created"))
        return g_failures;
    ApplySceneState();

    // --- 1. overlay closed --------------------------------------------------------------------
    g_script.dx = 3;
    g_script.dy = 2;
    g_expectFault = run.live == "fault" || run.saveFaults;  // the probe's first reading comes with the first frame
    RenderFrames(6);
    WaitForReShadesBanner();
    Image closed;
    Check(Capture(&closed), "back buffer can be read back");
    SavePng(closed, L"1-closed.png");
    if (!closed.pixels.empty()) {
        const DWORD corner = closed.At(5, 5), triangle = PixelAt(closed, static_cast<float>(g_width) * 0.5275f, static_cast<float>(g_height) * 0.5917f);
        Check(ChannelDiff(corner, kBackground & 0xFFFFFF) <= 8, "scene: corner pixel is the background colour (0x%06lX)", corner);
        Check(ChannelDiff(triangle, kBackground & 0xFFFFFF) > 40, "scene: the triangle is drawn (centre pixel 0x%06lX)", triangle);
    }
    Check(LogHas("overlay: Dear ImGui"), "log: Dear ImGui started on the first frame");
    if (run.mouse != "window")
        Check(LogHas("hook: DirectInput GetDeviceState and GetDeviceData now go through TradeView first"), "log: DirectInput read methods hooked");
    Check(g_lastState.lX == 3 && g_lastState.lY == 2, "closed: the game receives its mouse movement untouched (%ld, %ld)", g_lastState.lX, g_lastState.lY);
    CheckTheGamesOwnDrag();
    CheckStateSoFar("closed");

    // As if somebody at this computer were holding Ctrl just now, which makes another character of an A.
    BYTE held[256] = {};
    held[VK_CONTROL] = held[VK_LCONTROL] = 0x80;
    SetKeyboardState(held);
    PostKey('A');
    RenderFrames(2);
    Check(g_keyDowns['A'] == 1 && g_keyUps['A'] == 1, "closed: an ordinary key reaches the game (down %d, up %d)", g_keyDowns['A'], g_keyUps['A']);
    Check(g_chars['a'] + g_chars['A'] == 1, "closed: and so does the character it types (%d)", g_chars['a'] + g_chars['A']);

    g_fades = run.fade;
    if (faultTest)
        return RunFaultTest(run, closed);
    if (!run.pictures.empty())
        return TakePictures(run);
    if (run.large)
        return RunLargeTest(run);
    if (!run.live.empty())
        return RunLiveTest(run);
    if (run.saveFaults)
        return RunSaveFaultsTest(run);
    if (run.locked)
        return RunLockedTest(run);
    if (run.secondStart)
        return RunSecondStart(run);
    if (!run.mouse.empty())
        return RunMouseTest(run);
    CheckFont(run);

    // --- 2. open with the hotkey ---------------------------------------------------------------
    PostKeyDown('D');  // held while the window opens
    RenderFrames(1);
    g_script.dx = 0;
    g_script.dy = 0;
    PostKey(VK_F11);
    RenderFrame();
    Image firstFrame;  // the very first one with the window in it
    Capture(&firstFrame);
    SavePng(firstFrame, L"2-first-frame.png");
    RenderFrames(7);
    WaitForFade(1);
    Check(LogCount("] overlay opened\r") == 1, "F11 opens the overlay");
    Check(g_keyDowns[VK_F11] == 0 && g_keyUps[VK_F11] == 0, "the hotkey itself never reaches the game (down %d, up %d)", g_keyDowns[VK_F11], g_keyUps[VK_F11]);
    Check(LogHas("input: pointer driven by DirectInput"), "log: the pointer is driven by the game's DirectInput mouse");

    Image open;
    Capture(&open);
    SavePng(open, L"2-open.png");
    const int changedCentre = CountDifferent(closed, open, TheMiddle(), 8);
    Check(changedCentre > 20000, "open: the overlay window covers the middle of the screen (%d of 60000 pixels changed)", changedCentre);
    CheckWhereItIs("open", open, closed);
    CheckStateSoFar("open");

    // The fade: hardly there at first, all there after the time the ini asks for (by the clock:
    // the game runs anywhere from 15 to 200 frames a second). "All there" is most of the window's pixels:
    // text, lit rows and, with the game's stack, ReShade's banner are nearer the scene's colour.
    const RECT inside = InsideTheWindow();
    const int faint = CountDifferent(closed, firstFrame, inside, 25), full = CountDifferent(closed, open, inside, 25);
    const bool most = full / 4 > (inside.right - inside.left) * (inside.bottom - inside.top) / 7;
    if (run.fade) {
        const int took = LogLastNumber("overlay: faded in after ");
        Check(most && faint * 20 < full, "fade: the window's first frame is still faint (%d pixels clearly changed, %d once it is open)", faint, full);
        Check(took >= 120 && took < 1000, "fade: over 120 ms after opening, by the clock (%d ms)", took);
    } else {
        Check(most && faint * 20 > full * 19 && !LogHas("overlay: faded in after "),
              "fade: with fade_ms = 0 the window is all there from its first frame (%d pixels clearly changed, %d later)", faint, full);
    }
    Check(LogHas("overlay: window 'NEURAL NET : SHIP'S COMPUTER', closes with F11 or Esc"), "look: the window has its title, and the hint that says how to close it");
    const std::string log = ReadLog(), itself = "TradeView ";  // what the log's first line calls the plugin: "TradeView 0.6.0 (ship's computer)"
    const size_t first = log.find(itself);
    const std::string version = first != std::string::npos ? log.substr(first, log.find(" (", first) - first) : std::string();
    Check(version.size() > itself.size() && LogLastLine("ui: title bar: ").find("'" + version + "' from ") == 0 && LogLastLine("ui: title bar: ").find("; 'F11 or Esc closes' from ") != std::string::npos,
          "look: the title bar says which version it is, the one the log begins with (%s; %s)", version.c_str(), LogLastLine("ui: title bar: ").c_str());

    PostKeyUp('D');
    PostKey('B');
    RenderFrames(2);
    Check(g_keyDowns['D'] == 1 && g_keyUps['D'] == 1, "open: a key the game saw go down is let go for it (down %d, up %d)", g_keyDowns['D'], g_keyUps['D']);
    Check(g_keyDowns['B'] == 0 && g_keyUps['B'] == 0, "open: a key pressed in the window is kept from the game, and so is its release (down %d, up %d)", g_keyDowns['B'], g_keyUps['B']);
    Check(g_chars['b'] + g_chars['B'] == 0, "open: the character it types is kept from the game too (%d)", g_chars['b'] + g_chars['B']);

    // --- 2b. the trade tabs, driven by the polled mouse and the keyboard ----------------------------
    WalkTheTabs(run);
    CheckStateSoFar("tabs");

    // --- 3. pointer and click through the polled mouse ------------------------------------------
    float buttonX = 0, buttonY = 0;
    const bool haveButton = LogLastPoint("spike: 'Click me' button centre at ", &buttonX, &buttonY);
    Check(haveButton, "log: the overlay reported where its test button is (%.0f, %.0f)", buttonX, buttonY);
    if (haveButton) {
        MovePointerTo(buttonX, buttonY);
        ClickPolled();
        Check(g_gameSawIdleMouse, "open: the game sees a mouse that is not moving and has no button down");
        Check(LogHas("spike: button clicked (1)"), "open: moving and clicking through the polled DirectInput mouse presses the overlay's button");
        Image clicked;
        Capture(&clicked);
        SavePng(clicked, L"3-pointer-on-button.png");
    }
    if (haveButton) {
        CheckNarrowWindow();
        MovePointerTo(buttonX, buttonY);
    }
    CheckStateSoFar("pointer");

    // --- 4. close with Esc ------------------------------------------------------------------------
    PostKey(VK_ESCAPE);
    RenderFrame();
    Image justClosed;
    Capture(&justClosed);
    const int lingering = CountDifferent(closed, justClosed, 0);
    Check(lingering == 0, "closing: window and pointer are gone in the very next frame (%d pixels differ)", lingering);
    RenderFrames(5);
    Check(LogCount("] overlay closed\r") == 1, "Esc closes the overlay");
    Check(g_keyDowns[VK_ESCAPE] == 0, "that Esc does not reach the game (down %d)", g_keyDowns[VK_ESCAPE]);
    Check(g_chars[VK_ESCAPE] == 0, "nor does the character message Windows makes for it (%d)", g_chars[VK_ESCAPE]);
    CheckHowTheKeysCame();
    g_script.dx = 3;
    g_script.dy = 2;
    RenderFrames(3);
    Image closedAgain;
    Capture(&closedAgain);
    SavePng(closedAgain, L"4-closed-again.png");
    const int residue = CountDifferent(closed, closedAgain, 0);
    Check(residue == 0, "closed again: the frame is identical to the first one, pixel for pixel (%d differ)", residue);
    Check(g_lastState.lX == 3 && g_lastState.lY == 2, "closed again: the game has its mouse back (%ld, %ld)", g_lastState.lX, g_lastState.lY);
    CheckStateSoFar("closed again");
    CheckDatabaseClosed(run);
    const int more = CheckKeysAsTheWindowCloses(1, buttonX, buttonY);  // the openings are counted, so the numbers below follow

    // --- 5. the buffered mouse path ------------------------------------------------------------
    g_script.dx = g_script.dy = 0;
    DIDEVICEOBJECTDATA event = {};
    event.dwOfs = DIMOFS_BUTTON1;
    event.dwData = 0x80;
    g_script.buffered.push_back(event);  // the game is told the right button went down...
    RenderFrames(2);
    Check(g_eventsDelivered == 1, "buffered, closed: the game receives its mouse events (%d delivered)", g_eventsDelivered);
    Check(OpenOverlay(2 + more), "F11 opens the overlay a second time");  // ...and the overlay opens while it is held
    Check(g_rightButtonReleases == 1 && g_eventsDelivered == 2,
          "buffered: a button the game thinks is held is released for it when the overlay opens (%d release, %d events in all)",
          g_rightButtonReleases, g_eventsDelivered);

    const int deliveredBefore = g_eventsDelivered;
    event.dwOfs = DIMOFS_BUTTON0;
    event.dwData = 0x80;
    g_script.buffered.push_back(event);
    RenderFrames(3);
    event.dwData = 0;
    g_script.buffered.push_back(event);
    RenderFrames(4);
    Check(g_eventsDelivered == deliveredBefore, "buffered: the game receives no mouse events while the overlay is open (%d leaked)",
          g_eventsDelivered - deliveredBefore);
    Check(LogHas("spike: button clicked (2)"), "buffered: a click through the buffered DirectInput mouse presses the overlay's button");

    event.dwOfs = DIMOFS_X;
    event.dwData = static_cast<DWORD>(40);
    g_script.buffered.push_back(event);
    event.dwOfs = DIMOFS_Y;
    event.dwData = static_cast<DWORD>(-25);
    g_script.buffered.push_back(event);
    RenderFrames(3);
    g_sendDuringKey = VK_ESCAPE;
    Check(CloseOverlayWithEscape(2 + more), "Esc closes the overlay again");
    Check(g_sentDuringKey == 1 && g_sentArrived == 1 && g_keyDowns[VK_ESCAPE] == 0 && g_chars[VK_ESCAPE] == 0,
          "that Esc and its character stay away from the game also while a message from elsewhere is waiting (%d sent, %d arrived; down %d, character %d)", g_sentDuringKey, g_sentArrived,
          g_keyDowns[VK_ESCAPE], g_chars[VK_ESCAPE]);
    Check(g_sentInside == 0, "and that message reaches the game when the game asks for messages, not from inside the handling of the key (%d did)", g_sentInside);
    float pointerX = 0, pointerY = 0;
    const bool havePointer = LogLastPoint("measure (closed): pointer at ", &pointerX, &pointerY);
    Check(havePointer && haveButton && std::abs(pointerX - (buttonX + 40)) < 1.5f && std::abs(pointerY - (buttonY - 25)) < 1.5f,
          "buffered: movement moves the pointer by the same amount (now %.0f, %.0f; button %.0f, %.0f)", pointerX, pointerY, buttonX, buttonY);
    CheckStateSoFar("buffered");

    // --- 5b. keys held longer than a tap, and the end of the program at the wrong moment -----------------
    HoldEscapeWhileItCloses(2 + more);
    HoldKeysAcrossTheWindow(3 + more);
    QuitWhileAKeyIsHandled(4 + more);
    CheckStateSoFar("held keys");

    // --- 6. Reset while the overlay is open -------------------------------------------------------
    Check(OpenOverlay(6 + more), "F11 opens the overlay once more");
    const SIZE other = run.OtherScreen();
    g_pp.BackBufferWidth = static_cast<UINT>(other.cx);
    g_pp.BackBufferHeight = static_cast<UINT>(other.cy);
    if (g_depthAtStart != nullptr) { g_depthAtStart->Release(); g_depthAtStart = nullptr; }
    const HRESULT resetResult = g_device->Reset(&g_pp);
    Check(resetResult == D3D_OK, "Reset succeeds with the overlay open (0x%08lX)", static_cast<unsigned long>(resetResult));
    if (resetResult == D3D_OK) {
        g_width = other.cx;
        g_height = other.cy;
        ApplySceneState();
        g_stateFaultFrames = 0;
        RenderFrames(6);
        // The pointer is still where it was on the other screen, which may be beside the window on this one. By now the mouse is read buffered.
        event.dwOfs = DIMOFS_X;
        event.dwData = static_cast<DWORD>(g_width / 2 - static_cast<int>(pointerX));
        g_script.buffered.push_back(event);
        event.dwOfs = DIMOFS_Y;
        event.dwData = static_cast<DWORD>(g_height / 2 - static_cast<int>(pointerY));
        g_script.buffered.push_back(event);
        RenderFrames(4);
        Image afterReset;
        Capture(&afterReset);
        SavePng(afterReset, L"5-open-after-reset.png");
        const std::string size = std::to_string(other.cx) + "x" + std::to_string(other.cy);
        Check(LogHas(("drawing surface is " + size).c_str()), "log: the overlay picked up the new %s back buffer", size.c_str());
        CheckTabsFit(("at " + size + " too").c_str());
        Check(CloseOverlayWithEscape(6 + more), "Esc closes the overlay after the reset");
        RenderFrames(3);
        Image resetClosed;
        Capture(&resetClosed);
        const int drawn = CountDifferent(afterReset, resetClosed, TheMiddle(), 8);
        Check(drawn > 20000, "after Reset: the overlay was still being drawn (%d of 60000 pixels)", drawn);
        CheckWhereItIs("after Reset", afterReset, resetClosed);
        CheckStateSoFar("after Reset");
    }

    // --- 7. destroy the device, create another ----------------------------------------------------
    OpenOverlay(7 + more);  // the hardest case: the game drops the device while the overlay holds objects on it
    ReleaseSceneResources();
    ULONG left = g_device->Release();
    g_device = nullptr;
    Check(left == 0, "the device's reference count reaches zero when the game releases it (left %lu)", left);

    if (Check(CreateDevice(screen.cx, screen.cy), "a second device is created") && CreateSceneResources()) {
        ApplySceneState();
        g_stateFaultFrames = 0;
        RenderFrames(8);
        Image secondDevice;
        Capture(&secondDevice);
        SavePng(secondDevice, L"6-open-on-second-device.png");
        const int drawn = CountDifferent(closed, secondDevice, TheMiddle(), 8);
        Check(drawn > 20000, "second device: the overlay is drawn there too (%d of 60000 pixels)", drawn);
        CheckStateSoFar("second device");
        PostKey(VK_F11);  // the hotkey closes as well as opens
        RenderFrames(6);
        WaitForReShadesBanner();
        Image secondClosed;
        Capture(&secondClosed);
        const int residueSecond = CountDifferent(closed, secondClosed, 0);
        Check(residueSecond == 0, "second device: closed with F11, the frame matches the very first one (%d differ)", residueSecond);

        ReleaseSceneResources();
        left = g_device->Release();
        g_device = nullptr;
        Check(left == 0, "the second device's reference count reaches zero too (left %lu)", left);
    }

    left = g_d3d->Release();
    g_d3d = nullptr;
    Check(left == 0, "the Direct3D object's reference count reaches zero (left %lu)", left);

    // --- 8. the log as a whole -----------------------------------------------------------------
    Check(g_presentFailures == 0, "Present never failed (%d failures)", g_presentFailures);
    Check(!LogHas("fault 0x"), "log: no fault inside the overlay");
    Check(!LogHas("imgui assertion failed"), "log: no Dear ImGui assertion");
    // An install given with -DataDir may have the modules pack in it; such a run has `modules = all`.
    if (LogHas("data: modules (all): this install has: "))
        Check(LogHas("pages off for want of: none") && !LogHas("ui: locked: "), "log: where the game's data has the modules and the ini says all, no page is off for want of one");
    else
        Check(!LogHas("data: modules (") && !LogHas("ui: locked: ") && !LogHas("what it needs"), "log: where the game's data knows no modules, not a word is said of them");
    Check(!LogHas("stays off"), "log: nothing was switched off");
    Check(!LogHas("refused a clip rectangle"), "log: the device accepted every clip rectangle");
    Check(LogCount("input: pointer driven by") == 1, "log: the pointer's source was chosen once and did not change (%d lines)",
          LogCount("input: pointer driven by"));

    FaultWhileTheGameReadsItsMouse();  // after the log as a whole has been looked at: it has a fault in it from here on
    if (g_mouse != nullptr) {
        g_mouse->Unacquire();
        g_mouse->Release();
    }
    if (g_directInput != nullptr)
        g_directInput->Release();
    return g_failures;
}

}  // namespace

// If anything crashes, say where before the process dies: which module, and what it touched.
LONG CALLBACK ReportCrash(EXCEPTION_POINTERS* info)
{
    const DWORD code = info->ExceptionRecord->ExceptionCode;
    if (code != EXCEPTION_ACCESS_VIOLATION && code != EXCEPTION_ILLEGAL_INSTRUCTION && code != EXCEPTION_STACK_OVERFLOW &&
        code != EXCEPTION_PRIV_INSTRUCTION && code != EXCEPTION_INT_DIVIDE_BY_ZERO)
        return EXCEPTION_CONTINUE_SEARCH;

    if (code == EXCEPTION_STACK_OVERFLOW && g_expectOverflows > 0) {
        InterlockedDecrement(&g_expectOverflows);  // and not a word: there is no stack left to say it with
        return EXCEPTION_CONTINUE_SEARCH;
    }
    if (g_expectFault) {
        g_expectFault = false;
        Say("note  the plugin faulted as it was told to (exception 0x%08lX); what follows shows whether the game notices", code);
        return EXCEPTION_CONTINUE_SEARCH;
    }

    static bool reported = false;
    if (reported)
        return EXCEPTION_CONTINUE_SEARCH;
    reported = true;

    auto describe = [](const void* address, char* out, size_t size) {
        MEMORY_BASIC_INFORMATION mbi = {};
        char path[MAX_PATH] = "";
        if (address != nullptr && VirtualQuery(address, &mbi, sizeof(mbi)) != 0 && mbi.Type == MEM_IMAGE &&
            GetModuleFileNameA(static_cast<HMODULE>(mbi.AllocationBase), path, MAX_PATH) != 0) {
            const char* name = strrchr(path, '\\');
            snprintf(out, size, "%s+0x%zX", name ? name + 1 : path,
                     static_cast<size_t>(static_cast<const BYTE*>(address) - static_cast<const BYTE*>(mbi.AllocationBase)));
        } else {
            snprintf(out, size, "%p (not in a module)", address);
        }
    };

    char at[160];
    describe(info->ExceptionRecord->ExceptionAddress, at, sizeof(at));
    Say("CRASH  exception 0x%08lX at %s", code, at);
    if (code == EXCEPTION_ACCESS_VIOLATION && info->ExceptionRecord->NumberParameters >= 2)
        Say("CRASH  it tried to %s address 0x%08lX", info->ExceptionRecord->ExceptionInformation[0] == 0 ? "read" :
            info->ExceptionRecord->ExceptionInformation[0] == 8 ? "execute" : "write",
            static_cast<unsigned long>(info->ExceptionRecord->ExceptionInformation[1]));

    // Return addresses still on the stack, as a rough picture of who called whom.
    const DWORD* stack = reinterpret_cast<const DWORD*>(info->ContextRecord->Esp);
    int shown = 0;
    for (int i = 0; i < 400 && shown < 14; ++i) {
        MEMORY_BASIC_INFORMATION mbi = {};
        if (VirtualQuery(stack + i, &mbi, sizeof(mbi)) == 0 || mbi.State != MEM_COMMIT)
            break;
        const void* value = reinterpret_cast<const void*>(static_cast<UINT_PTR>(stack[i]));
        if (VirtualQuery(value, &mbi, sizeof(mbi)) != 0 && mbi.State == MEM_COMMIT && mbi.Type == MEM_IMAGE &&
            (mbi.Protect & (PAGE_EXECUTE | PAGE_EXECUTE_READ | PAGE_EXECUTE_READWRITE | PAGE_EXECUTE_WRITECOPY)) != 0) {
            describe(value, at, sizeof(at));
            Say("CRASH    stack[%3d] %s", i, at);
            ++shown;
        }
    }
    return EXCEPTION_CONTINUE_SEARCH;
}

int main(int argc, char** argv)
{
    AddVectoredExceptionHandler(1, ReportCrash);
    timeBeginPeriod(1);  // without it the Sleep(4) of every frame is one tick of Windows' clock long, 15.6 ms
    SetProcessDPIAware();  // or a screen with its display scaled has no room for a window of 1920 by 1080

    const char* label = "unnamed";
    bool faultTest = false;
    Run run;
    wchar_t exePath[MAX_PATH];
    GetModuleFileNameW(nullptr, exePath, MAX_PATH);
    g_outDir = exePath;
    g_outDir.erase(g_outDir.find_last_of(L'\\'));

    for (int i = 1; i + 1 < argc; i += 2) {
        if (strcmp(argv[i], "--out") == 0) {
            wchar_t wide[MAX_PATH];
            MultiByteToWideChar(CP_ACP, 0, argv[i + 1], -1, wide, MAX_PATH);
            g_outDir = wide;
        } else if (strcmp(argv[i], "--label") == 0) {
            label = argv[i + 1];
        } else if (strcmp(argv[i], "--fault") == 0) {
            faultTest = strcmp(argv[i + 1], "0") != 0;
        } else if (strcmp(argv[i], "--out-of-stack") == 0) {
            run.outOfStack = atoi(argv[i + 1]);
        } else if (strcmp(argv[i], "--throw") == 0) {
            run.faultThrows = strcmp(argv[i + 1], "0") != 0;
        } else if (strcmp(argv[i], "--data") == 0) {
            run.miniData = strcmp(argv[i + 1], "real") != 0;
        } else if (strcmp(argv[i], "--slow-data") == 0) {
            run.slowData = strcmp(argv[i + 1], "0") != 0;
        } else if (strcmp(argv[i], "--show") == 0) {
            run.everything = strcmp(argv[i + 1], "all") == 0;
        } else if (strcmp(argv[i], "--font") == 0) {
            run.font = argv[i + 1];
        } else if (strcmp(argv[i], "--fade") == 0) {
            run.fade = strcmp(argv[i + 1], "0") != 0;
        } else if (strcmp(argv[i], "--small") == 0) {
            run.tight = strcmp(argv[i + 1], "0") != 0;
        } else if (strcmp(argv[i], "--brief") == 0) {
            run.brief = strcmp(argv[i + 1], "0") != 0;
        } else if (strcmp(argv[i], "--large") == 0) {
            run.large = strcmp(argv[i + 1], "0") != 0;
        } else if (strcmp(argv[i], "--mouse") == 0) {
            run.mouse = argv[i + 1];
        } else if (strcmp(argv[i], "--live") == 0) {
            run.live = argv[i + 1];
            if (run.live == "other")
                g_hotkey = 'T';
        } else if (strcmp(argv[i], "--locked") == 0) {
            run.locked = strcmp(argv[i + 1], "0") != 0;
        } else if (strcmp(argv[i], "--save-faults") == 0) {
            g_expectFault = run.saveFaults = strcmp(argv[i + 1], "0") != 0;
        } else if (strcmp(argv[i], "--remember") == 0) {
            run.remember = strcmp(argv[i + 1], "0") != 0;
        } else if (strcmp(argv[i], "--second-start") == 0) {
            run.secondStart = strcmp(argv[i + 1], "0") != 0;
        } else if (strcmp(argv[i], "--pictures") == 0) {
            wchar_t wide[MAX_PATH];
            MultiByteToWideChar(CP_ACP, 0, argv[i + 1], -1, wide, MAX_PATH);
            run.pictures = wide;
        } else if (strcmp(argv[i], "--save-from") == 0 || strcmp(argv[i], "--save-to") == 0) {
            wchar_t wide[MAX_PATH];
            MultiByteToWideChar(CP_ACP, 0, argv[i + 1], -1, wide, MAX_PATH);
            (strcmp(argv[i], "--save-from") == 0 ? run.saveFrom : run.saveTo) = wide;
        }
    }
    CreateDirectoryW(g_outDir.c_str(), nullptr);
    g_report = _wfopen((g_outDir + L"\\result.txt").c_str(), L"w");

    ULONG_PTR gdiplusToken = 0;
    Gdiplus::GdiplusStartupInput gdiplusInput;
    Gdiplus::GdiplusStartup(&gdiplusToken, &gdiplusInput, nullptr);

    if (run.secondStart)
        run.firstStart = ReadLog();  // the test clears the log away before the plugin starts

    const int failures = RunTest(label, faultTest, run);
    // Not a check: nothing here is the plugin's doing. But if a press went missing, this says why.
    Say("note  the test window was activated %d times and lost the keyboard %d times", g_timesActivated, g_timesFocusLost);
    if (g_window != nullptr && (GetWindowLongA(g_window, GWL_EXSTYLE) & WS_EX_NOACTIVATE) == 0)
        Say("note  something took the style away that keeps the test window from being put in front (WS_EX_NOACTIVATE)");

    CopyFileW(LogPath().c_str(), (g_outDir + L"\\TradeView.log").c_str(), FALSE);
    Say("");
    Say("%d checks, %d failed", g_checks, failures);
    if (g_report != nullptr)
        fclose(g_report);
    Gdiplus::GdiplusShutdown(gdiplusToken);
    return failures;
}
