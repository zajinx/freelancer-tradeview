// Overlay test, the -Live runs: the live probe (src/plugin/live) inside the plugin, against the
// stand-ins for the game's server.dll and common.dll in tests/host/fake_game.
// Included by host.cpp inside its unnamed namespace, after the helpers.
//
// run.live says which run it is; the ini of each says live = probe except where noted:
//   read     a pilot is there: every value set in the stand-in is read back through the log, a
//            change is one more line, and it copes with multiplayer, another pilot, and server.dll
//            being unloaded and loaded again
//   missing  the stand-in server.dll lacks one of the functions
//   fault    one of its functions faults
//   nogame   no single-player game is running: multiplayer first, then the main menu
//   off      the ini says nothing about the probe (no live key at all)
//   other    the ini has the key with a value that is not probe
//   prices, preview, economy, failing   the economy's writer, without the probe: see check_economy_writer.h
//   waypoints, waypoints-off            the Map's button for the game's own navigation, likewise: see check_waypoints.h
// off and other have nothing more to do for the probe, and so they are also where the orders of key messages are gone through
// (check_c3h_fable.h, and HoldTheHotkey): off with F11 as the hotkey, other with a letter. No other run does that.

using LiveGetModuleHandleW_t = HMODULE(WINAPI*)(LPCWSTR);
using LiveGetProcAddress_t = FARPROC(WINAPI*)(HMODULE, LPCSTR);
LiveGetModuleHandleW_t g_liveGetModuleHandleW = nullptr;
LiveGetProcAddress_t g_liveGetProcAddress = nullptr;
int g_liveModuleLookups = 0;    // times the plugin asked Windows for server.dll
int g_liveFunctionLookups = 0;  // times it asked for one of the game's functions, but for the next one
int g_liveQuestions = 0;        // times it asked for SinglePlayer of common.dll: whether this is a multiplayer game (src/plugin/live/multiplayer), while the window is open

HMODULE g_fakeCommon = nullptr, g_fakeServer = nullptr;
FakeGame* g_fake = nullptr;
std::wstring g_fakeFolder;

HMODULE WINAPI CountingGetModuleHandleW(LPCWSTR name)
{
    if (name != nullptr && _wcsnicmp(name, L"server", 6) == 0)
        ++g_liveModuleLookups;
    return g_liveGetModuleHandleW(name);
}

FARPROC WINAPI CountingGetProcAddress(HMODULE module, LPCSTR name)
{
    if (reinterpret_cast<UINT_PTR>(name) > 0xFFFF && name[0] == '?')  // a decorated C++ name; nothing else has one
        ++(strcmp(name, "?SinglePlayer@@YA_NXZ") == 0 ? g_liveQuestions : g_liveFunctionLookups);
    return g_liveGetProcAddress(module, name);
}

bool LoadFakeGame()
{
    g_fakeCommon = LoadLibraryW((g_fakeFolder + L"\\common.dll").c_str());
    g_fakeServer = LoadLibraryW((g_fakeFolder + L"\\server.dll").c_str());
    if (g_fakeCommon == nullptr || g_fakeServer == nullptr)
        return false;
    g_fake = reinterpret_cast<FakeGameState_t>(GetProcAddress(g_fakeServer, "FakeGameState"))();
    return true;
}

void UnloadFakeGame()
{
    g_fake = nullptr;
    FreeLibrary(g_fakeServer);
    FreeLibrary(g_fakeCommon);
    g_fakeServer = g_fakeCommon = nullptr;
}

void SetFakeMultiPlayer(bool on)
{
    reinterpret_cast<void(__cdecl*)(bool)>(GetProcAddress(g_fakeCommon, "?SetMultiPlayer@@YAX_N@Z"))(on);
}

// Docked at Beta Station in Beta, in the hand-made install's one ship. The nicknames are that
// install's, so the plugin's index can put names to their ids.
void PutAPilotThere()
{
    FakeGame& g = *g_fake;
    g.system = fl::CreateId("Bb01");
    g.base = fl::CreateId("Bb01_01_Base");
    g.objectInSpace = 0;
    g.shipArchetype = fl::CreateId("test_fighter");
    g.credits = 12345;
    g.level = 4;
    g.hull = 0.875f;
    g.kills = 31;
    g.missionsDone = 8;
    g.missionsFailed = 3;
    g.mission = 6;
    g.standing = 1207;
    g.feelings[0] = {"li_n_grp", 501, -0.7f};
    g.feelings[1] = {"li_p_grp", 502, 0.65f};
    g.feelings[2] = {"fc_x_grp", 503, -0.123456f};
    g.feelingCount = 3;
    g.offers[0] = {g.base, fl::CreateId("commodity_gold"), 120.0f};
    g.offers[1] = {g.base, fl::CreateId("commodity_water"), 17.5f};
    g.offerCount = 2;
    g.hold[0] = {fl::CreateId("commodity_gold"), 12, 40};
    g.hold[1] = {fl::CreateId("commodity_water"), 3, 41};
    g.stacks = 2;
    g.pilotThere = true;
}

void PutMarketsThere();  // check_economy_writer.h

// Right after the plugin is loaded, before the first frame.
void PrepareLive(const Run& run, HMODULE plugin, const std::wstring& folder)
{
    g_fakeFolder = folder;
    Check(LoadFakeGame(), "live: the stand-in server.dll and common.dll load");
    if (g_fake == nullptr)
        return;
    if (run.live != "read")
        PutAPilotThere();  // where nothing may be read there is something to read
    if (run.live == "nogame")
        SetFakeMultiPlayer(true);
    if (run.live == "prices" || run.live == "preview" || run.live == "economy" || run.live == "failing")
        PutMarketsThere();
    if (run.live == "fault")
        strcpy_s(g_fake->faultIn, "InspectCash");

    // Everything the plugin looks up goes through these two of its imports.
    void** const module = tv::FindImportSlot(plugin, "KERNEL32.dll", "GetModuleHandleW");
    void** const function = tv::FindImportSlot(plugin, "KERNEL32.dll", "GetProcAddress");
    Check(module != nullptr && PatchSlot(module, reinterpret_cast<void*>(&CountingGetModuleHandleW), reinterpret_cast<void**>(&g_liveGetModuleHandleW)) &&
              function != nullptr && PatchSlot(function, reinterpret_cast<void*>(&CountingGetProcAddress), reinterpret_cast<void**>(&g_liveGetProcAddress)),
          "live: the plugin's lookups are counted from here on");
}

int LiveLines()
{
    return LogCount("] live: ");
}

// Waits for a line that ends in exactly this text.
bool LiveSays(const std::string& text, int times = 1)
{
    const std::string line = "] live: " + text + "\r";
    const ULONGLONG started = GetTickCount64();
    while (LogCount(line.c_str()) < times && GetTickCount64() - started < 5000)
        RenderFrame();
    return Check(LogCount(line.c_str()) == times, "live: the log says \"%s\" (%d time%s)", text.c_str(), times, times == 1 ? "" : "s");
}

void RenderSeconds(double seconds)
{
    const ULONGLONG started = GetTickCount64();
    while (static_cast<double>(GetTickCount64() - started) < seconds * 1000.0 && !g_quit)
        RenderFrame();
}

std::string IdText(const char* nickname)
{
    return std::to_string(fl::CreateId(nickname));
}

void CheckLiveRead()
{
    LiveSays("nothing to read: no pilot is in the game (GetSystem gave -2, system 0)");
    Check(LogHas("] live: the probe is on (live = probe in the ini): it reads the pilot once a second and changes nothing"),
          "live: one line says that the probe is on");
    Check(WaitForLogSeconds("data: index ready in ", 20), "live: the plugin's own data is ready, for the names");
    RenderFrames(5);
    Check(LogHas("] live: the date is 20"), "live: and one says what day it is, which the times in the log do not");
    Check(LiveLines() == 3, "live: at the main menu it says no more than that (%d lines)", LiveLines());

    // A game is loaded.
    PutAPilotThere();
    const std::string base = IdText("Bb01_01_Base"), gold = IdText("commodity_gold"), water = IdText("commodity_water");
    LiveSays("cargo_stacks = 2");
    RenderFrames(3);
    LiveSays("system = " + IdText("Bb01") + " ; Bb01");
    LiveSays("base = " + base + " ; Bb01_01_Base");
    LiveSays("ship = 0 ; not in space");
    LiveSays("ship_archetype = " + IdText("test_fighter") + " ; test_fighter");
    LiveSays("money = 12345");
    LiveSays("rank = 4");
    LiveSays("hull_status = 0.875");
    LiveSays("num_kills = 31");
    LiveSays("num_misn_successes = 8");
    LiveSays("num_misn_failures = 3");
    LiveSays("mission = 6");
    LiveSays("house = -0.7, li_n_grp ; 501");
    LiveSays("house = 0.65, li_p_grp ; 502");
    LiveSays("house = -0.123456, fc_x_grp ; 503");
    LiveSays("commodities_for_sale = " + base + ", 2 ; Bb01_01_Base");
    LiveSays("price = " + base + ", " + gold + ", 120 ; commodity_gold");
    LiveSays("price = " + base + ", " + water + ", 17.5 ; commodity_water");
    LiveSays("cargo = " + gold + ", 12 ; commodity_gold");
    LiveSays("cargo = " + water + ", 3 ; commodity_water");

    // Nothing changes: nothing is written, and it still reads once a second.
    const int before = LiveLines(), readingsBefore = g_fake->singlePlayerCalls;
    RenderSeconds(3.5);
    const int readings = g_fake->singlePlayerCalls - readingsBefore;
    Check(LiveLines() == before, "live: while nothing changes nothing is written (%d more lines)", LiveLines() - before);
    Check(readings == 3 || readings == 4, "live: it reads once a second (%d readings in 3.5 s)", readings);
    Check(g_fake->lastThread == GetCurrentThreadId(), "live: and does so on the thread that draws");
    Check(g_liveModuleLookups > 0 && g_liveFunctionLookups > 0, "live: the server and its functions are looked up through what this test counts (%d, %d)",
          g_liveModuleLookups, g_liveFunctionLookups);

    // The gold is sold and he takes off.
    g_fake->credits = 13785;
    g_fake->hold[0] = g_fake->hold[1];
    g_fake->stacks = 1;
    g_fake->base = 0;
    g_fake->objectInSpace = 4711;
    LiveSays("cargo = " + gold + ", 0 ; commodity_gold");
    LiveSays("money = 13785");
    LiveSays("cargo_stacks = 1");
    LiveSays("base = 0 ; not docked");
    LiveSays("ship = 4711");
    RenderSeconds(1.5);
    Check(LiveLines() == before + 5, "live: what changed was written once each and nothing else was (%d more lines)", LiveLines() - before);

    // The overlay goes on working while it reads.
    Check(OpenOverlay(1), "live: F11 opens the overlay");
    RenderSeconds(1.5);
    Check(CloseOverlayWithEscape(1), "live: Esc closes it");

    // Multiplayer: one line, and then only the one question.
    SetFakeMultiPlayer(true);
    LiveSays("nothing to read: this is not a single-player game");
    Check(LogCount("] live: the pilot is gone after ") == 1, "live: and that the pilot is gone");
    const int quiet = LiveLines(), calls = g_fake->calls, asked = g_fake->singlePlayerCalls;
    RenderSeconds(2.5);
    Check(LiveLines() == quiet, "live: then it is silent in multiplayer");
    Check(g_fake->calls - calls == g_fake->singlePlayerCalls - asked && g_fake->calls > calls,
          "live: and asks only whether that is still so (%d calls)", g_fake->calls - calls);

    // Back in a single-player game: everything is said again, also what did not change.
    SetFakeMultiPlayer(false);
    LiveSays("cargo_stacks = 1", 2);
    LiveSays("money = 13785", 2);
    LiveSays("rank = 4", 2);

    // The game ends and server.dll goes, then comes back.
    Check(g_fake->badCalls == 0, "live: no question the real game could take badly was asked (%d, the first: %s)", g_fake->badCalls, g_fake->firstBadCall);
    UnloadFakeGame();
    Check(GetModuleHandleW(L"server.dll") == nullptr, "live: the probe does not keep server.dll loaded");
    LiveSays("nothing to read: server.dll is not loaded");
    RenderSeconds(1.5);
    if (Check(LoadFakeGame(), "live: server.dll is loaded again")) {
        PutAPilotThere();
        g_fake->credits = 777;
        LiveSays("money = 777");
        Check(g_fake->badCalls == 0, "live: still no question the real game could take badly");
    }
    Check(!LogHas("] live: switched off"), "live: the probe was never switched off");
}

// Whatever happened to the probe, the overlay is none the worse for it.
void CheckOverlayCarriesOn()
{
    Check(OpenOverlay(1), "live: F11 still opens the overlay");
    RenderFrames(4);
    Check(CloseOverlayWithEscape(1), "live: and Esc still closes it");
}

void CheckLiveMissing()
{
    LiveSays("switched off for this session: server.dll does not export ?InspectCash@Player@pub@@YAHABIAAH@Z");
    const int lines = LiveLines(), lookups = g_liveModuleLookups + g_liveFunctionLookups;
    RenderSeconds(2.5);
    Check(LiveLines() == lines && lines == 3, "live: that is all it says, after the two lines it starts with (%d lines)", LiveLines());
    Check(g_liveModuleLookups + g_liveFunctionLookups == lookups, "live: and it looks for nothing any more");
    Check(g_fake->calls == 0, "live: none of the functions that are there was called (%d)", g_fake->calls);
    CheckOverlayCarriesOn();
}

void CheckLiveFault()
{
    const std::string text = LogLastWord("] live: switched off for this session: fault 0xC0000005 at ", '\r');
    Check(text.find("server.dll+0x") == 0 && text.find(" in pub::Player::InspectCash") != std::string::npos,
          "live: the fault is told in one line, with where it was (%s)", text.c_str());
    Check(LogCount("fault 0x") == 1, "live: nothing else faulted (%d fault lines)", LogCount("fault 0x"));
    const int lines = LiveLines(), calls = g_fake->calls;
    RenderSeconds(2.5);
    Check(LiveLines() == lines, "live: then it is silent");
    Check(g_fake->calls == calls && calls > 0, "live: and calls nothing any more (%d calls before the fault)", calls);
    CheckOverlayCarriesOn();
    Check(LogCount("fault 0x") == 1, "live: still that one fault");
}

void CheckLiveNoGame()
{
    LiveSays("nothing to read: this is not a single-player game");
    RenderSeconds(2.5);
    Check(LiveLines() == 3, "live: in multiplayer that is all it says, after the two lines it starts with (%d lines)", LiveLines());
    Check(g_fake->calls > 1 && g_fake->calls == g_fake->singlePlayerCalls, "live: and it asks only whether the game is single player (%d calls)", g_fake->calls);

    SetFakeMultiPlayer(false);
    g_fake->pilotThere = false;
    LiveSays("nothing to read: no pilot is in the game (GetSystem gave -2, system 0)");
    RenderSeconds(2.5);
    Check(LiveLines() == 4, "live: at the main menu one line more (%d lines)", LiveLines());
    Check(g_fake->cargoCalls == 0 && g_fake->badCalls == 0, "live: and nothing about the pilot was asked");
    CheckOverlayCarriesOn();
}

void CheckLiveOff()
{
    RenderSeconds(2.5);
    CheckOverlayCarriesOn();
    HoldEscapeWhileItCloses(1);  // here as well as in the full run: this one is over in half a minute
    HoldKeysAcrossTheWindow(2);
    QuitWhileAKeyIsHandled(3);
    HoldTheHotkey(4);
    C3hKeyOrders();
    C3hKeysAtRandom();
    Check(LiveLines() == 0 && !LogHas("live:"), "live: unless the ini says live = probe there is no line about it (%d)", LiveLines());
    Check(g_liveModuleLookups == 0, "live: server.dll was not looked for (%d)", g_liveModuleLookups);
    Check(g_liveFunctionLookups == 0, "live: none of the game's functions was looked for, but for the one that knows a multiplayer game (%d)", g_liveFunctionLookups);
    Check(g_fake->calls == 0, "live: and none was called (%d)", g_fake->calls);
}

#include "check_economy_writer.h"
#include "check_waypoints.h"

int RunLiveTest(const Run& run)
{
    g_expectFault = false;
    if (g_fake != nullptr) {
        if (run.live == "read") CheckLiveRead();
        else if (run.live == "missing") CheckLiveMissing();
        else if (run.live == "fault") CheckLiveFault();
        else if (run.live == "nogame") CheckLiveNoGame();
        else if (run.live == "prices") CheckEconomyPrices();
        else if (run.live == "preview") CheckEconomyPreview();
        else if (run.live == "economy") CheckEconomyOfTheSaves(run);
        else if (run.live == "failing") CheckEconomyFailing(run);
        else if (run.live == "waypoints") CheckWaypoints(run);
        else if (run.live == "waypoints-off") CheckWaypointsOff(run);
        else CheckLiveOff();
    }
    CheckStateSoFar("live");
    if (run.live != "fault" && run.live != "failing")
        Check(!LogHas("fault 0x"), "log: no fault");
    Check(!LogHas("imgui assertion failed") && !LogHas("stays off"), "log: no assertion, and the overlay was not switched off");

    ReleaseSceneResources();
    ULONG left = g_device->Release();
    g_device = nullptr;
    Check(left == 0, "live: the device's reference count reaches zero (left %lu)", left);
    left = g_d3d->Release();
    g_d3d = nullptr;
    Check(left == 0, "live: the Direct3D object's reference count reaches zero (left %lu)", left);
    if (g_mouse != nullptr) {
        g_mouse->Unacquire();
        g_mouse->Release();
    }
    if (g_directInput != nullptr)
        g_directInput->Release();
    return g_failures;
}
