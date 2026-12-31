#pragma once

#include <windows.h>

namespace tv {

enum class MouseMode { Auto, DirectInput, Window };
enum class EconomyMode { Off, Preview, On };

struct Config {
    int       hotkey = VK_F11;              // virtual-key code; F11 is unbound in FLHDE's keymap.ini
    float     uiScale = 0.0f;               // 0 = pick from the back buffer height
    float     mouseSpeed = 1.0f;
    MouseMode mouseMode = MouseMode::Auto;
    int       logLevel = 1;                 // for LogVerbose (log.h), which nothing uses in this version: 0, 1
                                            // and 2 write the same log
    bool      diagnostics = true;           // extra measurements in the log, and what the tabs showed
    bool      diagnosticsTab = false;       // the Diagnostics tab in the window
    bool      gameFont = true;              // font = game: the letters of the game's own interface; otherwise
                                            // (font = system) Windows' Segoe UI
    int       fadeMs = 120;                 // how long the window takes to fade in when it opens; 0 = no fade
    int       testFaultFrame = 0;           // self-test only (test_fault_frame): fault on purpose while
                                            // drawing this frame, to prove the game survives it. 0 = never
    bool      testFaultThrow = false;       // self-test only (test_fault_throw): that fault is a C++
                                            // exception and not an access violation
    int       testFaultStack = 0;           // self-test only (test_fault_stack): run out of stack instead, in the
                                            // drawing (1; test_fault_frame says when), at a message (2), as the
                                            // game reads its mouse (3 polled, 4 buffered), or at a key typed into
                                            // a text box (5); and in the sounds. 0 = never
    wchar_t   testExeDir[MAX_PATH] = L"";   // self-test only (test_exe_dir): read the data of the install
                                            // whose EXE folder this is, not of the folder the game runs from
    bool      showAll = false;              // show = all: the whole universe; otherwise (show = visited)
                                            // only what the newest save game lists as visited
    wchar_t   testSaveDir[MAX_PATH] = L"";  // self-test only (test_save_dir): the folder to look for
                                            // save games in, instead of the game's own
    bool      testSaveFaults = false;       // self-test only (test_save_faults): looking at the save games
                                            // fails for as long as their folder holds a file called fault.txt
    int       testDataDelayMs = 0;          // self-test only (test_data_delay_ms): wait this long before
                                            // reading the data, so the window can be opened without it
    bool      sounds = true;                // sounds = game: the game's own interface sounds; off: none
    float     soundVolume = 1.0f;           // sound_volume: on top of the game's own interface volume
    bool      testSoundSilent = false;      // self-test only (test_sound_silent): play the sounds, but
                                            // with every sample at zero
    bool      remember = true;              // remember = on: every save the game makes is kept in computer.db
                                            // beside the log, for the history (data/remember.h); off: nothing
                                            // is, and the history is that of the save folder
    EconomyMode economy = EconomyMode::Preview;  // economy = off | preview | on: whether a living market is worked out from the
                                            // pilot's trades (data/economy.h), and whether the running game is to charge
                                            // its prices (live/economy_run.h)
    float     economyStrength = 1.0f;       // economy_strength: how far it moves a price; 0.25 to 2.0
    bool      allModules = false;           // modules = all, or a word the plugin does not know: every page is on;
                                            // modules = auto: one that the game sells a level of the
                                            // ship's computer for needs that level aboard, or a
                                            // higher one (fldata/modules.h)
    bool      waypoints = true;             // waypoints = on: the Map has a button that hands the running game its way as
                                            // waypoints, at a press (live/waypoints.h); off: there is no such button
    bool      liveProbe = false;            // live = probe: write the pilot's live state to the log once a
                                            // second (src/plugin/live); anything else, or no key: nothing
    float     testEconomyFactor = 0.0f;     // self-test only (test_economy_factor): with economy = on, every
                                            // commodity's price times this, instead of the economy's. 0 = no
    char      notUnderstood[800] = "";      // settings whose value says nothing the plugin knows, for the log:
                                            // "remember = offf"; they stay as they are above, but for
                                            // modules, whose note says so: "modules = off (read as all)"
    bool      iniFound = false;
    wchar_t   iniPath[MAX_PATH] = L"";
};

extern Config g_cfg;

// Reads TradeView.ini from the folder that holds TradeView.dll. Missing file or keys keep the defaults, and so does
// a value that says nothing the plugin knows. Whatever is on or off takes on, yes, true and 1, or off, no, false and 0.
// After any value there may be a note, behind a ;.
void LoadConfig(HMODULE self);

}  // namespace tv
