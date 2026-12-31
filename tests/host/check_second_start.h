// The game started once more over what an earlier run has left in its folder: the plugin's memory and the
// save games. Included by host.cpp inside its unnamed namespace, after the other checks; RunTest calls it in
// place of everything that comes after the overlay is up for the first time.
//
// scripts\run-host-test.ps1 -Remember starts it right after the run itself. The save folder is as that run
// left it, so everything in it is remembered already: nothing may be stored a second time, and the
// history is the one the first start had. run.firstStart is the log of that one, and it has to have looked at its history
// after its last save (host.cpp and check_database.h see to that): without anything to compare with, this fails.
#pragma once

int RunSecondStart(const Run& run)
{
    g_script.dx = 0;
    g_script.dy = 0;
    const int before = RememberedIn(run.firstStart);
    const std::string kept = KeptInTheFile("route");
    Check(before > 0, "second start: the first one has left a memory of %d saves", before);
    Check(OpenOverlay(1), "second start: F11 opens the overlay");
    Check(WaitForLogSeconds("; made of the save games in ", 30), "second start: the history is worked out");
    RenderFrames(6);

    // What was picked when the first one ended is picked again, or let go of if its last save came too late for that, or waits if that
    // save is another pilot's: one of them, once, and with a word in the log.
    const std::string back = LogLastLine("ui: picked again, as it was before the game was left: ");
    const int dealt = LogCount("ui: picked again, as it was before the game was left: ") + LogCount("ui: what was picked before the game was left is let go of: ") +
                      LogCount("ui: what was picked before the game was left is another pilot's");
    Check(dealt == (kept.empty() ? 0 : 1), "second start: what was picked at the end of the first (%s) is seen to once (%d times; again: %s)", kept.empty() ? "nothing" : kept.c_str(), dealt,
          back.empty() ? "no" : back.c_str());

    const std::string begun = LogFirstLine("data: memory: ");
    int saves = 0, fresh = -1;
    const bool counted = sscanf(begun.c_str(), "%d save%*[s] are remembered in computer.db, %d of them new;", &saves, &fresh) == 2;
    Check(counted && saves == before && fresh == 0, "second start: they are all there, and none was stored a second time (%s; %d before)", begun.c_str(), before);
    const History history = LastHistory();
    Check(history.parsed && history.fromMemory && history.saves == before, "second start: the history is made of them (%s)", history.said.c_str());
    // The same one.
    const std::string marker = "data: history: ", all = " of " + std::to_string(before) + " saves, ";
    const size_t at = run.firstStart.rfind(marker);
    std::string last = at == std::string::npos ? std::string() : run.firstStart.substr(at + marker.size(), run.firstStart.find("; made of ", at) - at - marker.size());
    if (run.firstStart.find("self-test: faulting on purpose") != std::string::npos) {
        // The first start's window was switched off before its last save, so nobody has looked since. But which saves those
        // are is known: log-1, log-2, log-3 (gone back on), log-now and, a minute later than it says, log-last.
        Check(run.miniData && last.find(" of 4 saves, ") != std::string::npos, "second start: the first one had seen four of them before its window was switched off (%s)", last.c_str());
        last = "3 flights along 4 of 5 saves, 1 gone back on; 1 career";
    }
    Check(last.find(all) != std::string::npos, "second start: what the first one's history of all %d was is known (%s)", before, last.c_str());
    Check(history.said.find(last + "; made of ") == 0, "second start: and it is the one from before (%s)", last.c_str());

    Check(ClickLogged("ui: tab 'Log'") && WaitForLog("ui: log: shows the flights", 30), "second start: the Log page comes up");
    RenderFrames(6);
    MovePointerTo(static_cast<float>(g_width / 2), static_cast<float>(InsideTheWindow().top + 6));
    RenderFrames(3);
    CheckTheFoot(run, "second start");
    Image shot;
    Capture(&shot);
    SavePng(shot, L"8-second-start-log.png");
    Check(CloseOverlayWithEscape(1), "second start: Esc closes the overlay");
    Check(DatabaseIsClosed() && FilesBesideTheLog() == "computer.db", "second start: beside the log there is the one file, and it is closed (%s)", FilesBesideTheLog().c_str());
    Check(RememberedIn(ReadLog()) == before, "second start: and it has as many saves as at first");
    CheckStateSoFar("second start");
    Check(!LogHas("fault 0x") && !LogHas("imgui assertion failed") && !LogHas("stays off"), "log: no fault, no assertion, nothing switched off");

    ReleaseSceneResources();
    ULONG left = g_device->Release();
    g_device = nullptr;
    Check(left == 0, "second start: the device's reference count reaches zero (left %lu)", left);
    left = g_d3d->Release();
    g_d3d = nullptr;
    Check(left == 0, "second start: the Direct3D object's reference count reaches zero (left %lu)", left);
    if (g_mouse != nullptr) {
        g_mouse->Unacquire();
        g_mouse->Release();
    }
    if (g_directInput != nullptr)
        g_directInput->Release();
    return g_failures;
}
