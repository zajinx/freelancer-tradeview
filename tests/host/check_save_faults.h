// Overlay test: every look at the save games fails, until the test lets one succeed.
// Included by host.cpp inside its unnamed namespace, after the helpers; RunTest calls it in place of
// everything that comes after the overlay is up for the first time.
//
// The run's ini says test_save_faults = 1: while the made-up save folder holds a file called
// fault.txt, the plugin's first look at the saves ends in an access violation, and every later one, the
// reading of them for the pilot's log and for the history included, in a C++ exception. The game's data has nothing to do
// with that: the tabs have to be there, and to fill once the saves can be read. With a file called stack.txt there as well the
// plugin's thread runs out of stack at the next two looks: a thread can be told of that once, unless its stack is put in order
// after it (_resetstkoflw); the second time then ends the process, whoever would have caught it. The thread is as the plugin sets it up:
// it is the plugin that keeps some of the stack for whoever looks at the fault first, which here is this program. With a third file,
// lost.txt, the stack counts as one that could not be put in order: the thread has to end its work, and the game and the window go on.
int RunSaveFaultsTest(const Run& run)
{
    g_script.dx = 0;
    g_script.dy = 0;
    const std::wstring fault = run.saveTo.substr(0, run.saveTo.find_last_of(L'\\') + 1) + L"fault.txt";
    Check(WaitForLogSeconds("data: index ready", 20), "save faults: the game's data files were read in the background");
    const bool standsIn = WaitForLogSeconds("data: career: the pilot's log stays empty until the saves can be read", 20);
    Check(OpenOverlay(1), "save faults: F11 opens the overlay");
    RenderFrames(4);

    Check(LogHas("data: fault while looking at the save games") && !LogHas("data: could not read the game's data files"),
          "save faults: the first look at the saves faulted, and nobody blames the game's data files");
    Check(LogLastLine("ui: trade routes: ").find("0 routes (") == 0, "save faults: Trade Routes is there, with nothing visited (%s)", LogLastLine("ui: trade routes: ").c_str());
    Check(ClickLogged("ui: tab 'Stations'") && LogLastNumber("ui: stations: ") == 0, "save faults: and so is Stations");
    MovePointerTo(static_cast<float>(g_width / 2), static_cast<float>(InsideTheWindow().top + 6));
    RenderFrames(3);
    Image shot;
    Capture(&shot);
    SavePng(shot, L"7-saves-that-fault.png");
    // Between the title bar and the tabs, in sight without pointing at anything.
    const HeadSaid head = HeadSays();
    const int amber = PixelsOf(shot, (head.x + head.leftEnd) * 0.5f, head.y, head.leftEnd - head.x, 18.0f, kWarningAmber);
    Check(head.left == "No save game was found, so nothing counts as visited yet." && head.right.empty() && amber > 50,
          "save faults: the line above the tabs says that no save game was found ('%s', %d pixels)", head.left.c_str(), amber);

    // Nobody waits for a log that is not coming: an empty one stands in for it.
    Check(ClickLogged("ui: tab 'Log'") && standsIn && LogCount("data: career: the pilot's log stays empty until the saves can be read") == 1,
          "save faults: the saves could not be read for the pilot's log either, which is said once");
    Check(LogCount("data: history: could not be read (") == 1 && LogCount("data: history: stays empty until the saves can be read") == 1,
          "save faults: nor for the history, which is said once as well");
    RenderFrames(4);
    Capture(&shot);
    SavePng(shot, L"7-log-without-saves.png");
    Check(LogHas("ui: log: there are no saved games to show") && !LogHas("ui: log: totals: "), "save faults: the Log tab says that there is none, not that it is still being read");
    const ULONGLONG started = GetTickCount64();
    while (!LogHas("data: could not look at the save games (") && GetTickCount64() - started < 5000)
        RenderFrame();
    Check(LogHas("data: could not look at the save games (") && !LogHas("data: visited: "), "save faults: the next look failed as well, in the other way");

    const std::wstring stack = fault.substr(0, fault.find_last_of(L'\\') + 1) + L"stack.txt", lost = fault.substr(0, fault.find_last_of(L'\\') + 1) + L"lost.txt";
    const auto make = [](const std::wstring& path) {
        const HANDLE file = CreateFileW(path.c_str(), GENERIC_WRITE, 0, nullptr, CREATE_ALWAYS, FILE_ATTRIBUTE_NORMAL, nullptr);
        return file != INVALID_HANDLE_VALUE && CloseHandle(file) != FALSE;
    };
    Check(make(stack), "save faults: from now on the plugin's thread runs out of stack");
    const ULONGLONG since = GetTickCount64();
    while (LogCount("data: could not look at the save games (") < 2 && GetTickCount64() - since < 8000) {
        g_expectFault = true;  // each of the two is one that was asked for
        RenderFrame();
    }
    g_expectFault = false;
    Check(LogHas("data: self-test: running out of stack, time 1, with 64 KB of it kept for faults"), "save faults: the plugin's thread was set up for running out of stack (%s)",
          LogLastLine("data: self-test: running out of stack").c_str());
    Check(LogHas("data: self-test: running out of stack, time 2") && LogCount("data: fault while looking at the save games") == 2 &&
              LogCount("data: could not look at the save games (") == 2,
          "save faults: the thread ran out of stack twice, and goes on looking");
    DeleteFileW(stack.c_str());

    // The saves can be read again: nothing is clicked, and everything is there.
    Check(DeleteFileW(fault.c_str()) != FALSE, "save faults: the test lets the next look succeed");
    Check(WaitForLogSeconds("data: visited: 2 systems, 2 bases, 0 jump holes (AutoSave.fl", 15), "save faults: the saves are read after all");
    Check(WaitForLogSeconds("ui: log: flights: 2 on the line, 1 gone back on; ", 15) && LogHas("ui: log: totals: 4 h 05 min, 12 kills, 3 missions; ") &&
              LogHas("ui: log: foot: From 4 save games, back to "),
          "save faults: the Log tab fills by itself, with the newest save's totals and the flights of all four (%s)", LogLastLine("ui: log: flights: ").c_str());
    Check(ClickLogged("ui: tab 'Trade Routes'") && LogLastLine("ui: trade routes: ").find("(hold 35, credits 12345, ") != std::string::npos,
          "save faults: and Trade Routes knows the pilot (%s)", LogLastLine("ui: trade routes: ").c_str());
    Capture(&shot);
    SavePng(shot, L"7-saves-read-after-all.png");

    // Once more, and this time the stack cannot be put in order. That was the last look at the saves; what is there stays, and the window works.
    Check(make(lost) && make(stack) && make(fault), "save faults: the plugin's thread runs out of stack for good");
    const ULONGLONG lastly = GetTickCount64();
    while (!LogHas("data: the reading thread ends: ") && GetTickCount64() - lastly < 8000) {
        g_expectFault = true;
        RenderFrame();
    }
    g_expectFault = false;
    Check(LogHas("data: self-test: running out of stack, time 3") && LogCount("data: the reading thread ends: its stack could not be put in order after it ran out") == 1,
          "save faults: it ends its work and says so");
    DeleteFileW(fault.c_str());
    DeleteFileW(stack.c_str());
    DeleteFileW(lost.c_str());
    const int looks = LogCount("data: ");
    const ULONGLONG quiet = GetTickCount64();
    while (GetTickCount64() - quiet < 4000)
        RenderFrame();
    Check(LogCount("data: ") == looks, "save faults: nothing is read any more, though the window asks every second (%d lines, %d before)", LogCount("data: "), looks);
    Check(ClickLogged("ui: tab 'Log'") && ClickLogged("ui: tab 'Trade Routes'") && LogLastLine("ui: trade routes: ").find("(hold 35, credits 12345, ") != std::string::npos,
          "save faults: the tabs still open, and what was known is still there (%s)", LogLastLine("ui: trade routes: ").c_str());

    Check(CloseOverlayWithEscape(1), "save faults: Esc closes the overlay");
    CheckStateSoFar("save faults");
    Check(!LogHas("fault 0x") && !LogHas("imgui assertion failed") && !LogHas("stays off"), "log: no fault while drawing, no assertion, nothing switched off");
    ReleaseSceneResources();
    ULONG left = g_device->Release();
    g_device = nullptr;
    Check(left == 0, "save faults: the device's reference count reaches zero (left %lu)", left);
    left = g_d3d->Release();
    g_d3d = nullptr;
    Check(left == 0, "save faults: the Direct3D object's reference count reaches zero (left %lu)", left);
    if (g_mouse != nullptr) {
        g_mouse->Unacquire();
        g_mouse->Release();
    }
    if (g_directInput != nullptr)
        g_directInput->Release();
    return g_failures;
}
