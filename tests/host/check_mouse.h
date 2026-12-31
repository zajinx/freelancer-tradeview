// Overlay test: the window's mouse where it does not come the usual way. Included by host.cpp inside its unnamed
// namespace, after the helpers; RunTest calls it in place of everything that comes after the first look at the scene.
//
//   --mouse window   mouse = window in the run's ini, so DirectInput is left alone. As in the real game, not one mouse
//                    message reaches the window: the cursor of Windows moves and its buttons go down, and that is all
//                    there is to go by. (Until 0.6.2 the plugin waited for messages here. The window opened, and nothing
//                    in it could be clicked.)
//   --mouse loader   another program's dinput8.dll beside the game, as many mods have themselves loaded. It hands on
//                    the devices of Windows' own dinput8.dll, so the window's mouse has to come from those as ever.
//
// The real cursor and the real buttons are left alone, as somebody may be using them: what the plugin asks Windows about
// them is answered from here.
struct WindowsMouse {
    POINT at = {};           // on the screen
    bool down = false;       // the left button
    bool pressed = false;    // it has gone down since the plugin last asked, however short that was
    bool inFront = true;     // the game's window is the one in front
} g_windowsMouse;

BOOL WINAPI Told_GetCursorPos(POINT* at)
{
    *at = g_windowsMouse.at;
    return TRUE;
}

HWND WINAPI Told_GetForegroundWindow()
{
    return g_windowsMouse.inFront ? g_window : nullptr;
}

SHORT WINAPI Told_GetAsyncKeyState(int key)
{
    if (key != (GetSystemMetrics(SM_SWAPBUTTON) != 0 ? VK_RBUTTON : VK_LBUTTON))
        return 0;
    const int state = (g_windowsMouse.down ? 0x8000 : 0) | (g_windowsMouse.pressed ? 1 : 0);
    g_windowsMouse.pressed = false;
    return static_cast<SHORT>(state);
}

// Right after the plugin is loaded, before the first frame.
void PrepareMouse(HMODULE plugin)
{
    void* before = nullptr;
    void** const cursor = tv::FindImportSlot(plugin, "USER32.dll", "GetCursorPos");
    void** const front = tv::FindImportSlot(plugin, "USER32.dll", "GetForegroundWindow");
    void** const key = tv::FindImportSlot(plugin, "USER32.dll", "GetAsyncKeyState");
    Check(cursor != nullptr && PatchSlot(cursor, reinterpret_cast<void*>(&Told_GetCursorPos), &before) &&
              front != nullptr && PatchSlot(front, reinterpret_cast<void*>(&Told_GetForegroundWindow), &before) &&
              key != nullptr && PatchSlot(key, reinterpret_cast<void*>(&Told_GetAsyncKeyState), &before),
          "mouse: what the plugin asks Windows about the mouse is answered by the test");
}

// The cursor over a place of the picture. The window is smaller than the picture here, as it is where a game draws more
// than its window has room for, and Windows shrinks the one into the other.
bool PutCursorOn(const char* what)
{
    float x = 0, y = 0;
    RECT client = {};
    if (!LogLastPoint((std::string(what) + " centre at ").c_str(), &x, &y) || !GetClientRect(g_window, &client))
        return false;
    g_windowsMouse.at.x = static_cast<LONG>(x * static_cast<float>(client.right) / static_cast<float>(g_width) + 0.5f);
    g_windowsMouse.at.y = static_cast<LONG>(y * static_cast<float>(client.bottom) / static_cast<float>(g_height) + 0.5f);
    ClientToScreen(g_window, &g_windowsMouse.at);
    RenderFrames(3);
    return true;
}

void ButtonDown()
{
    g_windowsMouse.down = g_windowsMouse.pressed = true;
    RenderFrames(3);
}

void ButtonUp()
{
    g_windowsMouse.down = false;
    RenderFrames(4);
}

std::string TabUp()
{
    return LogLastWord("ui: showing tab '", '\'');
}

void CheckTheCursorOfWindows()
{
    // As large as half the picture each way.
    RECT rect = {0, 0, g_width / 2, g_height / 2};
    AdjustWindowRect(&rect, static_cast<DWORD>(GetWindowLongA(g_window, GWL_STYLE)), FALSE);
    SetWindowPos(g_window, nullptr, 0, 0, rect.right - rect.left, rect.bottom - rect.top, SWP_NOMOVE | SWP_NOZORDER | SWP_NOACTIVATE);
    RECT client = {};
    GetClientRect(g_window, &client);
    Check(client.right < g_width && client.bottom < g_height, "mouse: the window is smaller than the picture (%ldx%ld)", client.right, client.bottom);

    Check(LogHas("input: mouse = window in TradeView.ini"), "mouse: the ini asks for the cursor of Windows");
    Check(OpenOverlay(1), "mouse: F11 opens the overlay");
    RenderFrames(4);
    const int messages = g_mouseMessages;

    Check(PutCursorOn("ui: tab 'Items'"), "mouse: the cursor is put on a tab");
    ButtonDown();
    ButtonUp();
    Check(TabUp() == "Items", "mouse: with no message at all a click brings up the tab under the cursor (%s)", TabUp().c_str());

    Check(PutCursorOn("ui: tab 'Stations'"), "mouse: the cursor is put on another");
    g_windowsMouse.pressed = true;  // down and up again between two frames
    RenderFrames(4);
    Check(TabUp() == "Stations", "mouse: a click shorter than a frame counts as well (%s)", TabUp().c_str());

    const int before = LogCount("ui: showing tab '");
    PutCursorOn("ui: tab 'Items'");
    g_windowsMouse.inFront = false;
    ButtonDown();
    ButtonUp();
    Check(TabUp() == "Stations" && LogCount("ui: showing tab '") == before, "mouse: a click while another program is in front is not ours (%s)", TabUp().c_str());
    g_windowsMouse.down = g_windowsMouse.pressed = true;
    RenderFrames(3);
    g_windowsMouse.inFront = true;  // brought to the front with the button still down
    RenderFrames(3);
    ButtonUp();
    Check(TabUp() == "Stations", "mouse: nor is the press that brings the game back to the front (%s)", TabUp().c_str());
    ButtonDown();
    ButtonUp();
    Check(TabUp() == "Items", "mouse: the next one is (%s)", TabUp().c_str());

    // Every press once: the test button on the Diagnostics page counts them.
    Check(PutCursorOn("ui: tab 'Diagnostics'"), "mouse: the page with the test button");
    ButtonDown();
    ButtonUp();
    RenderFrames(4);
    Check(PutCursorOn("spike: 'Click me' button"), "mouse: and the button");
    for (int i = 0; i < 3; ++i) {
        ButtonDown();
        ButtonUp();
    }
    Check(LogHas("spike: button clicked (3)") && !LogHas("spike: button clicked (4)"), "mouse: three clicks are three (%s)", LogLastLine("spike: button clicked ").c_str());

    // Where messages do come, they are of the same clicks.
    ButtonDown();
    POINT inside = g_windowsMouse.at;
    ScreenToClient(g_window, &inside);
    PostMessageA(g_window, WM_MOUSEMOVE, 0, MAKELPARAM(inside.x, inside.y));
    PostMessageA(g_window, WM_LBUTTONDOWN, MK_LBUTTON, MAKELPARAM(inside.x, inside.y));
    RenderFrames(3);
    ButtonUp();
    PostMessageA(g_window, WM_LBUTTONUP, 0, MAKELPARAM(inside.x, inside.y));
    RenderFrames(4);
    Check(LogHas("spike: button clicked (4)") && !LogHas("spike: button clicked (5)"), "mouse: a click that Windows tells of as well is one all the same (%s)",
          LogLastLine("spike: button clicked ").c_str());
    Check(g_mouseMessages == messages, "mouse: and the game is not told of it (%d)", g_mouseMessages - messages);

    // Held as the window opens, for the ship's guns: not a click in it.
    Check(CloseOverlayWithEscape(1), "mouse: Esc closes the overlay");
    g_windowsMouse.down = g_windowsMouse.pressed = true;
    RenderFrames(3);
    Check(OpenOverlay(2), "mouse: F11 opens it again, with the button held");
    RenderFrames(4);
    ButtonUp();
    Check(!LogHas("spike: button clicked (5)"), "mouse: a button held as the window opens clicks nothing in it");
    ButtonDown();
    ButtonUp();
    Check(LogHas("spike: button clicked (5)"), "mouse: and the next one does");
    Check(CloseOverlayWithEscape(2), "mouse: Esc closes it for good");
    Check(LogHas("input: pointer driven by the cursor of Windows ("), "mouse: the log says where the pointer comes from (%s)", LogLastLine("input: pointer driven by ").c_str());
}

void CheckAnotherLoader()
{
    wchar_t path[MAX_PATH] = L"";
    GetModuleFileNameW(GetModuleHandleW(L"dinput8.dll"), path, MAX_PATH);
    wchar_t windows[MAX_PATH] = L"";
    GetWindowsDirectoryW(windows, MAX_PATH);
    Check(path[0] != 0 && _wcsnicmp(path, windows, wcslen(windows)) != 0, "loader: the dinput8.dll the game has loaded is not Windows' own");
    Check(OpenOverlay(1), "loader: F11 opens the overlay");
    RenderFrames(4);
    g_gameSawIdleMouse = true;
    const bool clicked = ClickLogged("ui: tab 'Items'");
    Check(clicked && TabUp() == "Items", "loader: a click brings up a tab (%s)", TabUp().c_str());
    Check(g_gameSawIdleMouse, "loader: and the game has a mouse that is not moving meanwhile");
    Check(LogHas("input: pointer driven by DirectInput ("), "loader: the pointer is driven by the game's own mouse (%s)", LogLastLine("input: pointer driven by ").c_str());
    Check(CloseOverlayWithEscape(1), "loader: Esc closes the overlay");
}

int RunMouseTest(const Run& run)
{
    g_script.dx = 0;
    g_script.dy = 0;
    if (run.mouse == "window")
        CheckTheCursorOfWindows();
    else
        CheckAnotherLoader();

    Check(!LogHas("fault 0x") && !LogHas("imgui assertion failed") && !LogHas("stays off"), "log: no fault, no assertion, nothing switched off");
    ReleaseSceneResources();
    ULONG left = g_device->Release();
    g_device = nullptr;
    Check(left == 0, "mouse: the device's reference count reaches zero (left %lu)", left);
    left = g_d3d->Release();
    g_d3d = nullptr;
    Check(left == 0, "mouse: the Direct3D object's reference count reaches zero (left %lu)", left);
    if (g_mouse != nullptr) {
        g_mouse->Unacquire();
        g_mouse->Release();
    }
    if (g_directInput != nullptr)
        g_directInput->Release();
    return g_failures;
}
