# TradeView for Freelancer: HD Edition — design

Last brought up to date: 2026-12-31, for version 0.6.3.

| Version | What it brought | State |
|---|---|---|
| 0.1.0 | Step 1: a window over the game | Run in the game |
| 0.2.0 | Steps 2 and 3: the data files, and the tabs Trade Routes, Stations and Items | Run in the game |
| 0.3.0 | Only what the player has visited; pictures of the goods | Run in the game |
| 0.4.0 | The ship's computer: the pilot, factions, rumours, sounds, the game's look, Map, Log | Never run in the game by itself; what it brought was flown with 0.5.0 |
| 0.5.0 | Reputation, Black Market, a new Log, the ship's memory | Run in the game: [0.5.0 in the game](#050-in-the-game-2026-12-27-and-28) |
| 0.5.1 | [Corrections to 0.5.0](#corrections-to-050-051-2026-12-28): where a ship can land, the columns of round trips, prices in the log | Never run in the game by itself; what it brought was flown with 0.6.0 |
| 0.6.0 | A living market, on a page and, if the player wants it, in the game; the computer as a thing to buy, in six levels that each add a page | Run in the game as it ships: [0.6.0 in the game](#060-in-the-game-2026-12-29). What came after that flight was tried [on a copy of the game](#on-a-copy-of-the-game-2026-12-30), in part |
| 0.6.1 | [What is in the hold, a pick that is kept, typing](#what-is-aboard-and-what-stays-picked-061-2026-12-30) | Tried [on a copy of the game](#on-a-copy-of-the-game-2026-12-31) |
| 0.6.2 | Two files that install and remove with a double click; the window is that of 0.6.1 | Tested outside the game |
| 0.6.3 | [The window's mouse](#a-window-that-could-not-be-clicked-063-2026-12-31) where another `dinput8.dll` is beside the game, and with `mouse = window` | Tried on a copy of the game |

No file of the game or of HD Edition is changed except for the one line in `dacom.ini`.

This document records how each part was planned, what was built, and what was measured, in the order in which it happened. The
sections "... as built" and those named after a version win over the plan further down (from "Intent" on), and a later section wins
over an earlier one. The rules that every change has to keep are in [CONTRIBUTING.md](../CONTRIBUTING.md).

The name `TradeView.dll` follows the style of HD Edition's own plugins: `VersionText.dll`, `HudShift.dll`.

## How this was researched

The research machine had no Freelancer install and no C++ toolchain, so everything below comes
from reading sources and configs on GitHub (text only, no binaries downloaded). **None of the
original design text had been compiled or run when it was written.** [references.md](references.md)
lists the checks to run first on a real install. Three later sections record what has been checked
since: "Measured on the development machine", "Step 1 as built", "Step 2 as built" and "Step 3 as
built". Where they disagree with the older text further down, they win.

"The install" below is the installation of Freelancer: HD Edition on the development machine; "the
player" is whoever plays there.

- `FLHDE/freelancer-hd-edition@main` — full file tree, `EXE\dacom.ini`, `freelancer.ini`,
  `dxwrapper.ini`, `ReShade.ini`, `flplusplus.ini`, `FLSharp.ini`, and `DATA\` samples
- `FLHDE/VersionText`, `HudShift`, `DelayDisplay`, `VC6-FL-Plugin`, `flplusplus` — plugin sources
- `FLHDE/freelancer-hd-edition-installer` — how the graphics wrapper is selected
- `BC46/FLSharp` — mouse/cursor internals
- `TheStarport/FLUF` — the only existing Dear ImGui overlay inside Freelancer (prior art)

Confidence tags: **[V]** read in source/config · **[I]** inferred · **[U]** unknown, measure in step 1 ·
**[M]** measured on the development machine (next two sections).

## Measured on the development machine (2026-12-26)

The pre-code checks from [references.md](references.md) were run against a real install (with the mod
HD-Diversity 1.1 in it), by reading files and the logs of a normal game session from the same day. Nothing in the install was changed. The lower
half of the table was measured later the same day while building step 1, in a test program that
stands in for the game (see "Step 1 as built").

| Check | Result | Effect on the design |
|---|---|---|
| Graphics option | **DxWrapper**: `d3d8_dxwrapper.dll` is the variant missing from `EXE\`; its log shows DxWrapper v1.9.8700.25 with D3d8to9 v1.16.0.0 | Test column "DxWrapper + ReShade" |
| ReShade | **Active**: 6.8.0.2157 (32-bit) loaded as `EXE\d3d9.dll`; `ReShade32.dll` is absent | Same |
| `RP8.dll` imports `Direct3DCreate8` | Yes, from `d3d8.dll` | The import-slot patch is available as the alternative in hook step 1 |
| `Freelancer.exe` and DirectInput | Imports `DINPUT8.dll!DirectInput8Create`. ReShade's log shows the game asking for **`IDirectInput8A`** and creating the system mouse device into `0x6167C8` | Confirms the mouse target and FLSharp's address. Create the throwaway device through `IDirectInput8A` too, so the slots read are the ones the game calls |
| ReShade and DirectInput | ReShade **is** in that path: its log shows it redirecting `DirectInput8Create` and `IDirectInput8A::CreateDevice` | See the note below; changes risk 2 |
| `d3d8.h` in the Windows SDK | **Absent** from 10.0.19041, 10.0.22621 and 10.0.26100; `d3d8.lib` is absent too | Vendor headers. Used: `d3d8.hpp` / `d3d8types.hpp` from crosire/d3d8to9 (BSD-2-Clause), the same declarations DxWrapper is built from |
| Is F11 free? | Yes. `keymap.ini` has no `key = 122` or `key = 123`; it binds 120 (plain and with ALT) and 121 (with ALT) | Default hotkey F11 stands |
| Order of first calls (one session) | Mouse device created at 15:20:52.952, `Direct3DCreate8` at 15:20:52.956, D3D9 device ready at 15:20:55.5 | The mouse device exists before the D3D device. Whether every `[Libraries]` DLL is loaded before `Direct3DCreate8` is still **[U]** |
| Display | Fullscreen 2560×1600, X8R8G8B8, MSAA 8 (quality 2), vsync on | The overlay draws into a multisampled back buffer |
| `dacom.ini [Libraries]` | Does not end with `VersionText.dll`: a comment and `@include FL_DevOnlyLibs.ini` follow it (that file does not exist in `EXE\`). `RP8.dll` is line 13 and `VersionText.dll` line 51. HD-Diversity added `MultiCruise.dll`, `EngClass.dll` and `HDDiversity.dll` | The install line goes directly after `VersionText.dll` (section 1); `RP8.dll` is loaded long before it |
| Who imports what | Of every DLL and exe under `EXE\` and `DLLS\`, only `RP8.dll` imports `d3d8.dll` and only `Freelancer.exe` imports `DINPUT8.dll` | One import slot to redirect; no other module can reach Direct3D 8 around us |
| DxWrapper's D3D9 wrapper | Its log says "Enabling d3d9 wrapper" although `EnableD3d9Wrapper = 0`, presumably forced by `AntiAliasing = 1` / `AnisotropicFiltering = 1` [I] | None: it sits below the interface we hook |
| Toolchain | VS 2022 Build Tools with MSVC 14.43.34808 (v143, x86 target), bundled CMake 3.30.5, Windows SDK x86 libraries, git. Only git is on `PATH` | `scripts\build.ps1` finds Visual Studio and CMake itself |
| How ReShade hooks the mouse (source, v6.8.0 `dinput8.cpp`, `hook_manager.cpp`) | For mouse and keyboard devices it replaces entries 9 and 10 **in dinput8.dll's shared device method table**, and finds its saved original by the **address of the entry**. It expects others to replace the entry after it | An object given a private copy of the table would make ReShade call a null pointer. Replacing the entry in place, after ReShade, is safe |
| What entries 9 and 10 hold on this machine | In a plain test process they already pointed into **private executable memory** (`push imm32; jmp` thunks), not into `dinput8.dll`. Security software is the likely owner [I]; a probe that tried to identify it was blocked by the antivirus and that was not pursued | "Only patch if the entry points into `dinput8.dll`" would have left the mouse unhooked. The rule became: only write to a table that **lives in** `dinput8.dll`, and chain to whatever the entry held |
| Windows' compatibility layer | The **first time** a program runs from a given folder, `apphelp.dll` takes `RP8.dll`'s `Direct3DCreate8` import and patches method-table entries of the Direct3D objects in place: `IDirect3D8` 0, 2, 15 and the device 0, 2, 13, 14. It finds its originals by the **table's address**. On later runs from the same folder it is absent | A private copy of the table (the plan's fallback, and the first thing built) made `apphelp.dll` jump to address 0 inside `CreateDevice`. Reproduced, then fixed by not touching the objects at all |
| Plain Direct3D 8 (Windows 11) | `IDirect3D8`'s table is in `d3d8.dll`; each device has its table in heap memory; every texture and buffer holds a reference on its device | Reference counts must be measured, not assumed |
| DxWrapper's Direct3D 8 (d3d8to9) | Both tables are in `dxwrapper.dll`. Textures and buffers do **not** hold a device reference (DxWrapper's own log says so). `AddRef` leaves the references of its shaders and state blocks out of its answer, `Release` does not. When its device dies it deletes every object still alive on it | The overlay keeps one device reference of its own while it has objects, and lets go of everything before the game's last `Release` |
| DxWrapper and texture filters | With `AnisotropicFiltering` on, the device reports `MINFILTER` 3 and `MIPFILTER` 2 whatever was set | Not ours; the state block still puts back what was there |

**ReShade and the mouse hook.** The original plan read entries 9 and 10 from a throwaway device and
patched the code of those two functions. That was dropped: the entries do not point at
`dinput8.dll`'s code on this machine (table above), and patching code that belongs to ReShade or to
security software is exactly what the rules forbid. What was built instead is described next.

## Step 1 as built (2026-12-26)

Code: `src/plugin/`. Build: `scripts\build.ps1`. Result: `dist\TradeView.dll` (x86, static CRT; at the
time it imported only `KERNEL32.dll` and `USER32.dll`) next to `dist\TradeView.ini`.

**What differs from the plan in sections 1 and 2, and why**

| Planned | Built | Why |
|---|---|---|
| MinHook on `d3d8.dll!Direct3DCreate8` | Redirect `RP8.dll`'s **import slot** for it (the plan's "zero bytes changed" alternative) | No code is patched anywhere, so there is no hooking library at all |
| MinHook on `IDirect3D8::CreateDevice` and the device's `Reset`/`Present`; fallback: private copy of the method table | The game is handed TradeView's own **pass-through objects** for `IDirect3D8` and `IDirect3DDevice8`. All 16 + 97 methods forward to the real object; `CreateDevice`, `Reset`, `Present`, `Release`, `GetDirect3D`, `BeginScene`/`EndScene` do a little extra | Under DxWrapper those methods are code inside `dxwrapper.dll`, which must not be patched. A private table copy breaks anything that hooked the table in place and looks itself up by its address (Windows' compatibility layer does; ReShade works the same way). A pass-through object changes nothing that belongs to anyone else |
| MinHook on DirectInput `GetDeviceState`/`GetDeviceData` | Replace entries 9 and 10 of `dinput8.dll`'s `IDirectInputDevice8A` method table **in place**, chaining to what was there. Only if the table lies inside a `dinput8.dll`; otherwise the pointer follows the cursor of Windows | See the table above |
| mingw-w64 Direct3D 8 headers | d3d8to9's headers | BSD-2-Clause instead of mixed licences; MSVC-clean |
| `DisableThreadLibraryCalls` in `DllMain` | Not called | Microsoft advises against it for a DLL with a static CRT |
| Log next to the DLL | `%LOCALAPPDATA%\TradeView\TradeView.log`, replaced on each start. It stops at 16 MB, so that a line that comes again and again cannot fill the disk | The game folder may not be writable, and nothing of ours should accumulate there |

**Other things settled while building**

- **State.** A D3D8 state block does not cover everything under d3d8to9, which keeps its own copy
  of the base vertex index, the shader handles and the clip-plane state. The renderer therefore
  also saves and restores, through the D3D8 calls themselves: transforms, viewport, vertex and
  pixel shader, stream 0, indices with base vertex index, texture 0, `D3DRS_CLIPPLANEENABLE`, and
  the render target with its depth buffer if the game left another target selected.
- **Clipping.** Viewport per draw command plus a matching projection. No device refused a clip
  rectangle in any run.
- **Device lifetime.** While it has objects on a device the overlay holds one reference of its own.
  When the game's `Release` would leave only the overlay's references, they are dropped first, so
  the count still reaches zero. They are also dropped before any new `CreateDevice`.
- **Pointer.** Our own, driven by the game's DirectInput mouse (polled or buffered, whichever the
  game uses; buffered wins once it has delivered anything), starting in the middle of the screen.
  While open the game is handed a mouse that is not moving; a button it believed was held is
  released for it; a button still held when the window closes stays hidden until it is let go.
  A DirectInput keyboard, if the game reads one, reads as "nothing pressed" while open.
- **Keys.** The **release** of a key the game saw go down always reaches it, so nothing can stay
  held. A press made while the window is open is kept from the game whole: with its repeats, its
  characters and its release, also when the window closes before the key is let go. So a release is
  kept only if the very press it ends was kept. A press is known by all that its message says of the
  key: the scan code, the bit for the extended keys and the virtual key together, because a program
  that presses keys for the player may send no scan code, or the same one for all of them. The two
  Shift keys count as one: Windows says nothing when the first is let go while the other is down.
  Alt combinations pass through, the hotkey with Alt too, press and release. Otherwise the hotkey
  never reaches the game. It is also polled once per frame in case its message never arrives.
  All this is about keys that get as far as the window. The game's message loop shows it every key first, and one the game makes use of never does.
  Only what is typed into a text box of ours is kept from that loop as well:
  see [Keys the game takes for itself](#keys-the-game-takes-for-itself).
- **Characters.** The game's message loop turns a key press into a `WM_CHAR` before the press
  itself is dispatched, so a press we keep (the hotkey, the Esc that closes the window) leaves a
  character message waiting in the queue. It is kept from the game when it arrives, because it
  belongs to such a press. Without that, the Esc character reached the game right after the window
  closed; the first in-game run showed it [M]. The queue itself is left alone: a look into it can come
  back with the message that ends the program.
- **Faults.** A structured-exception guard surrounds everything of the overlay that runs inside a call
  of the game: the creation of the device, the frame, what is done before and after `Reset`, the count
  of the device's references, the window's messages, and the two reads of the DirectInput mouse and
  keyboard. A fault switches the overlay off for the session and logs one line. If it
  happened half-way through drawing, the game's device state is put back, our scene is closed and
  everything the overlay made on the device is released, so the game's frames, its next `Reset`
  and the device's lifetime are unaffected. The ini key `test_fault_frame = <n>` (absent from the
  shipped ini) makes the plugin fault on purpose while drawing its n-th frame; the test uses it.
- **When the stack runs out.** The page at the end of a stack that reports this works once. So every
  guard first puts it in order again (`TidyStack` in `stack.h`), and what there is to say goes to the
  log only after the stack has been unwound, because one line there needs nearly all that is left.
  That was enough on plain Direct3D 8. With copies of the install's DxWrapper and ReShade files the
  test program still ended before any guard was reached [M]. **So there is one thing that TradeView
  sets for the stack of the game's own thread:** at the first frame it asks Windows once to keep 32 KB of the
  thread's stack in reserve (`SetThreadStackGuarantee`, in `KeepRoomForTheEnd`). It does the same on
  its thread for the sounds, and keeps 64 KB on its reading thread. This changes no file, none of the
  game's data and nothing the player can see. The game's thread has 1 MB of stack; if the game itself
  ever ran out of it, it would be told 32 KB sooner. Tried in the stand-in only: `-Fault -OutOfStack`
  with its four places on plain Direct3D 8, one of them with the install's own files.

**Off-game test** (`tests/host/`, run with `scripts\run-host-test.ps1`). A small program named
`Freelancer.exe` loads the plugin the way the game does (a module called `rp8.dll` importing
`Direct3DCreate8`; a DirectInput mouse created before Direct3D; a D3D8 device that renders, is
reset, destroyed and created again) and checks 63 things: the hooks install, the overlay opens on
F11 and closes on Esc and F11, the frame after closing is pixel-identical to the frame before
opening, every piece of device state the scene set is unchanged after every `Present`, the game's
mouse and keys are cut off while open and restored after, a click driven through the polled and
through the buffered mouse path lands on the overlay's button, `Reset` succeeds with the overlay
open, and the device's and the `IDirect3D8` object's reference counts reach zero. Mouse movement is
scripted in a layer the test puts under the plugin, so the real mouse is neither needed nor moved.

| Run | Result |
|---|---|
| Plain Direct3D 8 | 63 of 63 |
| Plain Direct3D 8, first run from a new folder (Windows' compatibility layer hooked in) | 63 of 63 |
| Copies of the game's `d3d8.dll`, `dxwrapper.dll`, `dxwrapper.ini`, `d3d9.dll` (ReShade), `ReShade.ini` | 63 of 63; ReShade's own banner draws above the overlay, as designed |
| Fault on purpose while drawing (`-Fault`), plain Direct3D 8 | 36 of 36 |
| Fault on purpose while drawing (`-Fault`), copies of the game's stack | 36 of 36 |

The fault runs check that after the fault the "game's" frames are pixel-identical to before the
overlay was opened, its device state is unchanged, it has keys and mouse back, the hotkey no longer
opens anything, `Reset` succeeds, and both reference counts reach zero.

Those were the first runs, on a screen of 800 x 600. The test has grown with the pages, and since December 28, 2026
it runs on one of **1920 x 1080**, because that is the size the pages are laid out for. `-Large` is 2560 x 1600, where the
window is drawn larger, and goes through the pages only: input, `Reset` and the second device do not depend on the size, and
the ordinary run's `Reset` goes to 2560 x 1440. `-Small` is the old 800 x 600: the whole walk, to show that nothing fails and
that every control can be reached where there is little room. With the whole of an install shown (`-Small -DataDir <install> -Brief`) it is the one size at
which names in Trade Routes are cut: they have to end in dots and be whole at the pointer. How the pages divide a narrow window is
tested without a device, at many sizes (`tests/test_pages_narrow.cpp`, `tests/test_c3q-opus_wide.cpp`).

Going through all that is on the pages takes most of a run's time. A run that is about something else, such as a first start or
data that arrives late, takes the short walk instead (`-Brief`): Round trip is turned on and off, a route is picked, each tab is
brought up once and has to have something on it, the game saves once, and all that a run does before and after its walk is done as ever.

Not covered by that test, and so still **[U]** until the in-game run: Freelancer's own call
pattern (scenes per frame, which DirectInput read it uses, the mouse's cooperative level, whether
window messages and frames share a thread, whether `WM_CHAR` is produced), fullscreen at
2560×1600 with 8× MSAA, alt-tab, a resolution change made from the game's menu, the other FLHDE
plugins, and the dgVoodoo and Legacy options. The log line prefixes `threads:`, `input:` and
`measure` exist to answer the first group.

**In-game run (2026-12-26, DxWrapper + ReShade, `Freelancer.exe -w`).** Installed as section 1
says (`dacom.ini` backed up to `dacom.ini.bak`). The player noticed nothing wrong; the table is what
the plugin's log shows.

| Was [U] | Found [M] |
|---|---|
| Is a line after `VersionText.dll` loaded, and early enough? | Yes. The plugin loaded and `Direct3DCreate8(120)` arrived 0.4 s later, so every hook went in (risk 4) |
| What the game asks for | One `IDirect3D8`, one device: behaviour `0x40` (hardware vertex processing), back buffer 2560×1600, format 22, no multisampling requested (DxWrapper adds it below us), swap effect 4, windowed |
| Whose objects the game holds | Both method tables are in `dxwrapper.dll`, all 16 and all 97 methods; nothing else had hooked them |
| DirectInput entries 9 and 10 before us | `d3d9.dll+0x169CC0` and `d3d9.dll+0x169E00`, i.e. ReShade. TradeView sits in front and calls through |
| How Freelancer reads the mouse | Both ways: buffered `GetDeviceData` (20 bytes per entry) and polled `GetDeviceState` (20 bytes, `DIMOUSESTATE2`), relative axes |
| Threads | Frames and window messages are on the same thread |
| Window | ANSI window procedure |
| Size | Scale 1.48, Segoe UI at 24 px on the 1600-line back buffer |
| Scenes per frame; is the scene closed at `Present`? | One `BeginScene`/`EndScene` pair per frame in all 4,907 frames. Our own `BeginScene` just before `Present` succeeded, so the game had closed its scene |
| Which read drives the pointer | DirectInput, chosen once. The game makes one polled and one buffered read per frame; six clicks on the test button arrived through them |
| Does the game read a DirectInput keyboard? | No (0 reads). Keys come as window messages, and `WM_CHAR` is produced, except for keys the game makes use of itself ([0.6.1](#keys-the-game-takes-for-itself)) |
| Does the hotkey's message always arrive first? | No. On the second press the once-per-frame poll saw F11 before the message did. Both paths are needed, and the press is counted once |
| Clip rectangles, state blocks, render target | 0 refused, 0 failed, the back buffer was always the selected target, over 1,178 drawn frames |
| Device references under the real DxWrapper | The overlay holds 1 (its own). At exit: "count 2, of which the overlay holds 1", released, device destroyed |
| Faults, assertions, anything switched off | None |

What that run covered: start-up, the window opened and closed twice (hotkey and Esc), pointer and
clicks, a clean exit; about two minutes, windowed. What the log shows was **not** exercised:
`Reset` (0 resets, so no resolution change and no alt-tab that lost the device), typing in the text
box, and it cannot tell whether the window was opened in space or whether ReShade's own overlay was
tried. Fullscreen, and the dgVoodoo and Legacy options, remain untested. None of this blocks step 2,
which never touches the game process; it should be tried before step 3 is called finished.

**Known gap.** A texture's or surface's `GetDevice` returns the real device, not our pass-through
object. Calls made through that pointer work but bypass the overlay, and a game that compares the
two pointers would see them differ. Whether Freelancer does either is [U].

## Step 2 as built (2026-12-26)

`src/fldata/` is a static library (C++17, namespace `fl`) with no graphics in it and no need of a
game process. It opens files for reading only. `fldata_tests.exe` is its test program.

| Part | What it does |
|---|---|
| `flhash` | `CreateId(nickname)`, the game's nickname hash. Agrees with all 58 hash-and-name pairs in `initialworld.ini` |
| `ini_reader`, `bini_reader` | The text dialect described in section 3; the binary form is read automatically when a file starts with `BINI` |
| `universe` | `LocateGameFiles` follows `EXE\freelancer.ini`. Systems, bases, and one `Jump` per object with a `goto`: gate or hole from the archetype's type in `solararch.ini`, locked or not from the hashes in `initialworld.ini`. `CountHops` and `ShortestPath` take a `JumpFilter` (gates only, avoid locked) |
| `resources` | Names (`RT_STRING`) and infocards (`RT_HTML`, turned into plain text) from the resource DLLs, mapped as data so none of their code runs. UTF-8 out |
| `landing` | Whether a ship of the player can land at a base, and why not: `LandingAt(index, pilot, base)`, `WhyNoLanding`. The one place that says so; every page asks it. Goes by the objects' `dock_with`, their archetypes' `docking_sphere` and the ship's `mission_property`, all read into `Base::docks` and `Ship::docks`. What is not known counts as open |
| `goods`, `market` | Goods, equipment and ships; each base's market lines, added up across the market files |
| `index` | `BuildIndex(exeDir)` loads all of the above once: display names, list prices (a ship package is its hull plus what is fitted), cargo volumes, `Offer(base, good)`, `PriceAt(base, good)`. Every price is made there, in whole credits, by `TraderPrice` (`market`) |
| `routes` | `FindRoutes`: hold size, credits, longest trip in jumps, gates only, avoid locked, start in one system, round trips |
| `search` | `SearchGoods`, `SearchBases`, `WhoTrades`: what the Station Browser and Item Search tabs will ask |

**Tests.** A one-header harness of our own (`tests/testing.h`), no third-party framework.
`scripts\run-unit-tests.ps1` runs them.

| Run | Result on 2026-12-26 |
|---|---|
| Fixtures only (no install named) | 105 tests, 414 checks, 0 failed; the 15 full-data tests report themselves skipped |
| With `-GameDir <install>` | 105 tests, 476 checks, 0 failed, 0 skipped |
| The five overlay runs of step 1, repeated after the build files changed | 63, 63, 63, 36, 36 checks; 0 failed |

- The fixture is a hand-made install under `tests/fixtures/mini`: five systems, four bases, three
  commodities, a gun, a ship, with a gate route, a locked hole, an open hole and an airlock. CMake
  copies it into the build folder and builds its three resource-only DLLs from `tests/fixtures/res`.
- Each group of tests was written first and seen to fail against empty stubs. The full-data tests
  passed on their first run, so one was checked the other way round: with `npc_locked_gate` lines
  also treated as locked, three of them fail (110 path lengths differ).
- The full-data tests compare with numbers that did not come from this library: a separate script
  over the same files, Windows' own `LoadString`, and the game's three shortest-path tables.

**What the real install's files showed [M]**

| Question | Found |
|---|---|
| Does everything load? | Yes, with no warning: 53 systems, 198 bases (187 with a market, 178 with commodities), 232 connections (92 gates, 140 holes), 969 goods (40 commodities, 866 equipment, 32 ship hulls, 31 ships), 2,127 equipment entries, 115 ships, 16,392 market lines, 9 resource DLLs. Nothing is defined twice |
| HD-Diversity's additions | `hdd_equip.ini`, `hdd_good.ini`, `hdd_market.ini` and `HDDResources.dll` are named in `freelancer.ini` and are read like the rest; nothing in the library knows about the mod |
| Locked gates | 28 `locked_gate` lines and 30 `npc_locked_gate` lines (the older text says 59 of one kind). 26 objects are on both lists; 4 jump holes are closed to computer-flown ships only. Only `locked_gate` counts as locked here |
| `systems_shortest_path.ini` | Any connection, locked ones avoided. 2,034 of its 2,079 pairs have exactly our jump count and none differs. The other 45 all start in Ku07 (Tohoku), whose only two exits are locked: the game's table lets a ship out anyway |
| `shortest_legal_path.ini` | Gates only, locked ones avoided: 1,225 of 1,225 pairs equal ours |
| `shortest_illegal_path.ini` | Jump holes only, locked ones avoided: 2,026 of 2,071 equal, none differs, the same 45 from Ku07 |
| Sells or only buys | The flag and the stock numbers say the same thing on all 16,392 lines (flag 0 with stock: sells; flag 1 with none: buys only). The reader goes by the flag |
| Level and standing on commodities | None: all 1,994 commodity lines have level 0 and standing -1, and all 40 commodities take one unit of hold. The route finder therefore ignores level and standing; a test fails if that stops being true |
| Names | Every system and base, and all 548 goods that some base lists, have a name in the resource DLLs. All 53 systems have an infocard |
| Speed | Index built in 108 to 116 ms (x86 Release; the files were very likely already in Windows' file cache, and a start from cold was not measured). Every one-way route for a hold of 100: 43,674 routes in 15 ms. Every round trip: 13,465 in 46 ms |

**Choices made while building** (not confirmed against the game)

- The six Dyson-sphere airlocks count as gates. It only matters for St02/St02c and St03/St03b
  under "gates only"; the game's legal-path table leaves those systems out altogether.
- One-way: one route per commodity, selling base and buying base. Round trip: one per pair of
  bases, the best load each way; the load back can be paid for with what the way out earned; the
  flight home is counted even when there is nothing to carry.
- A base that lists a commodity takes it at its own price whether or not it also sells it.
- Selling where the commodity is not listed is off unless asked for (`sellAnywhere`), because
  what such a base pays is still an assumption (see section 3).
- No cache: the measured index time is under the 300 ms line set in section 3, so `cache.{h,cpp}`
  was not written.
- Defined twice: the first definition is kept and a warning recorded. Listed twice by one base:
  the later line stands. Neither happens in the real data, so neither is confirmed against the game.

**Not done, or still open**

- **`fldata_dump` has never run.** Its source is in `src/tools/fldata_dump/main.cpp` and it built
  with no warnings. Seconds after it was linked the file could not be opened ("in use by another
  process"), and within about a minute it was gone. An antivirus was running; no log entry about it
  could be read, so the cause is very likely but not proven. This was not worked around. The tool is now off by default (`scripts\build.ps1 -Tools` builds it). It only
  formats what `routes` and `search` return, and those are tested.
- **The economy assumptions in section 3 are still [U]**: nothing here has been compared with
  what the game shows on a trading screen. A quick check: on Planet Manhattan the files say gold
  is bought for 850, boron sold for 156 and water sold for 15.
- The BINI reader has only seen hand-made files; this install has none.
- Travel inside a system (distances, trade lanes) is not modelled: a route's length is its jumps.

## Step 3 as built (2026-12-26)

The window now has the three tabs, filled from the `fldata` index. This is version 0.2.0. It was run
in the game once, on the day it was built (see "In the game" below).

| Part | What it does |
|---|---|
| `data/game_data` | On the first rendered frame, starts one below-normal-priority thread that runs `fl::BuildIndex` on the folder the game runs from, then publishes the finished index for good. A fault or an exception in there is caught: the tabs then say the data could not be read, and the game carries on |
| `ui/trade_routes_tab` | Hold, credits, longest trip in jumps, gates only, avoid locked, round trip, start system. A table of every route, drawn row by row as it scrolls, sortable by any column; pointing at a row shows the whole route, with the systems passed through |
| `ui/station_browser_tab` | System drop-down and name filter on the left; on the right the chosen base's commodities (sells / only buys, price), ships and equipment (price, level, standing) |
| `ui/item_search_tab` | A search box; matches in name order, greyed where no base trades the thing; for the chosen one its list price, description (the infocard), who sells it (cheapest first, with level and standing) and who only buys it (best price first); in both the bases no ship can land at come last |
| Diagnostics tab | The step 1 test controls, shown while `diagnostics = 1`. The off-game test still drives them |

Also changed: the window is sized to the screen and placed again whenever the screen changes
size; the font carries the dashes and curly quotes the game's texts use; `fldata` gained
`SortRoutes`, `FormatNumber`, `LessNoCase` and `Index::goodTraded`, each written test first.

**What the player's ship and money are is not known to the plugin** (it reads data files only):
the hold size starts at 100 and credits at "no limit", and both are typed in.

**Tests on 2026-12-26**

| Run | Result |
|---|---|
| Unit tests, fixtures only | 113 tests, 450 checks, 0 failed (15 full-data tests skipped) |
| Unit tests with the install | 113 tests, 512 checks, 0 failed, 0 skipped |
| Overlay: native, native `-FirstRun`, game stack | 80 checks each, 0 failed |
| Overlay: native `-Fault`, game stack `-Fault` | 36 checks each, 0 failed |
| Overlay with the real install's data in the tabs (`-DataDir`): native, and game stack | 80 checks each, 0 failed |
| Overlay with the data held back until the window is open (`-SlowData`): native, game stack, game stack with the real data | 81 checks each, 0 failed |

- The overlay test now also walks the tabs with the scripted DirectInput mouse and posted key
  messages: it reads the route count, ticks Round trip, opens Stations and Items, clicks the
  search box, types "gold" and checks what was found, and that none of it reached the "game".
  The host's folder is laid out like an install for this (the hand-made one from
  `tests/fixtures/mini`). `-DataDir <install>` points the plugin at a real install's files
  instead (`test_exe_dir`, a self-test key that is not in the shipped ini); they are only read.
- Two faults were found by looking at the screenshots and the real data, each pinned by a check
  that failed first: ticking Round trip left the table sorted by the wrong column (the extra
  column shifted the remembered sort order), and names in capitals ("GOLDEN BLADE") sorted
  ahead of everything else.
- A third showed up as one failed run out of two of the same kind (game stack, real data): the
  data arrived a moment after the window had been opened, and a tab counted its frames from
  when it was brought up, not from when its contents appeared. So the Round trip box never
  reported its place to the test, and the Items search box would not have taken the keyboard.
  `-SlowData` (`test_data_delay_ms`, a self-test key that is not in the shipped ini) makes the
  data late on purpose: the run failed the same way every time, and passes since the fix. The
  run that had failed then passed six times in a row.
- Until the data is there, a trade tab shows one line, "Reading the game's data files...", and
  fills by itself when it arrives.
- The DLL was still one x86 file with the C runtime linked in, importing only `KERNEL32.dll` and
  `USER32.dll`; 888,832 bytes.

**Measured with the real install's data** (off-game, 800x600 test window): index ready 101 to
128 ms after the first frame; 43,674 one-way routes or 13,465 round trips for a hold of 100; 198
bases; 937 goods in the Items list, 548 of them traded somewhere.

**In the game (2026-12-26, 19:02 to 19:05)**

A short run in a window (`Freelancer.exe -w`). The player noticed nothing wrong. What the log of that
run shows [M]:

| What | Seen |
|---|---|
| Start | 0.2.0 loaded, every hook installed, drawing surface 2560x1600 windowed, scale 1.48 |
| Data | Index ready in 128 ms, 0.16 s after the first frame and 26 s before the window was first opened: 53 systems, 198 bases, 232 connections, 969 goods, 16,392 market lines, no notes |
| Window | Opened and closed five times; 2,576 frames drawn with it open, of 6,209 |
| Trade Routes | Filled with 43,674 routes about 19 ms after the first opening. No setting was changed, so no second calculation |
| Stations | Bases picked from the list, the name filter typed into, three systems chosen from the drop-down |
| Items | Typed into the search box ("s", "sa", "sad"), list narrowed to 624, 39, 11 |
| Faults | None: no clip rectangle refused, no state block failure, no frame on another render target, no reset, one device, clean shutdown |
| Frame rate | About 37 frames a second with the window open (33 to 40 over five stretches) against about 43 closed (40 to 45). Rough: the game was not showing the same thing each time |

**Not done, or still open**

- That run was short and windowed. Not exercised in it: Round trip and the other Trade Routes
  settings, sorting by a column, a resolution change, fullscreen. Not known from the log:
  whether it was tried in space, with alt-tab, or with ReShade's own overlay open.
- Changing a setting on the Trade Routes tab recomputes on the frame it happens: about 15 ms
  one-way and 46 ms for round trips on the development machine, off-game. Whether that is felt as a hitch
  in the game is not known; no setting was changed in the in-game run.
- With the window open the game ran roughly six frames a second slower in that run (see the
  table). If that holds up, the likely cost is filling a large see-through window on an 8x
  multisampled 2560x1600 surface; not looked into.
- Typing into the window's text boxes worked in the game. Whether any of it also reached the
  game cannot be told from the log; the player noticed nothing of the kind.
- The economy assumptions of section 3 are still [U]: no price has been compared with the
  game's own trading screen. (On 2026-12-28 the rule for a price was read in the game's code; see section 3.) Easy to check: compare a base's prices in the Stations tab with
  the trading screen at that base.
- Station and item tables are in a fixed order (names; prices for sellers and buyers); only the
  route table sorts by column.

## After the MVP: only what was visited, and pictures (2026-12-26)

The first run with the three tabs showed two things. A list of every base in the game gives away places
the player has not found, so the window should show only what was visited, with everything as an option.
And there was too much text to see at a glance what is what, so every good should have its picture. Both
are built as version 0.3.0. It was installed with `scripts\install.ps1 -Show visited` over 0.2.0, whose
settings were kept, and run in the game (see "In the game" below).

### Only what the player has visited

Where "visited" comes from: the game's own save games. The plugin reads them and never writes
to them. Facts, all [M] on the development machine by reading the files:

| Fact | Value |
|---|---|
| Where saves are | `<Documents>\My Games\<save_folder_name>\Accts\SinglePlayer\*.fl`. `EXE\flplusplus.ini` `[flplusplus]` sets `save_folder_name` (here `Freelancer`) and `save_in_directory` (here `false`). The Documents folder can be redirected; the plugin asks Windows for it (`SHGetFolderPathW`) |
| Format | FLHDE writes them as plain ini text. The original game scrambles them ("FLS1", then every byte XORed with a running key); the reader undoes that too, checked against 26 scrambled saves of other mods |
| What is in them | `[mPlayer]`: `sys_visited`, `base_visited` (bases landed on), `holes_visited` (jump holes flown through), each the game's hash of a nickname |
| `Restart.fl` | The template for a new game (nothing visited), rewritten at odd moments. Ignored |
| The newest save looked at | 11 systems, 39 bases, 10 jump holes; every hash is a system, base or object of the install |
| When the game saves | `AutoSave.fl` was rewritten within a minute of loading a game in the in-game run. By the game's code, read since: when the pilot leaves a base, after a jump, and when a game ends while the pilot is docked. The saves of the flight with 0.5.0 agree. See [references.md](references.md#when-the-game-writes-its-automatic-save) |

`save_in_directory = true` means `EXE\..\SAVE` (from the FL++ documentation). It was [U] here; since
2026-12-30 it has been seen, on a copy of the game: it saved there, and the plugin found its saves.

The rule, in `fl::MakeKnown`: a base is known if the player has landed on it; a system if it was
entered or holds a base landed on; a connection if both its systems are known and, for a jump
hole, the hole was flown through from either side. Routes run only between known bases and their jumps
are counted through known connections only; the Stations and Items tabs list only known bases
and what those trade. With that save: 39 of 198 bases, 30 of 232 connections, 1,716 of
43,674 routes for a hold of 100.

| Part | What it does |
|---|---|
| `fldata/savegame` | Finds the save folder, picks the newest save other than `Restart.fl`, reads the three lists (plain or scrambled), turns them into what is known. Opens the file so that the game can still write, rename or delete it |
| `Known`, `JumpFilter::known`, `RouteQuery::known`, `SearchGoods/SearchBases/WhoTrades(..., known)` | The limit itself; null means everything |
| `data/game_data` | After the index is built, reads the newest save before handing the index out, so the tabs never show everything first. The thread then sleeps; the window wakes it on opening and once a second while open, and it looks for a newer save. A save less than a second old is left for the next look (the game may still be writing it). A save that cannot be read leaves what was known in place |
| The window | A line above the tabs: "Only where you have been: 39 bases in 11 systems, as of the game's last save (AutoSave.fl, 19:04)" (since 0.5.0 short, at the right-hand end of the pilot's line: "39 bases in 11 systems · save 19:04", with the day before the time if the save is not of today). The tabs recompute when the save changes; what was typed or chosen is kept |
| `show = visited` or `all` in `TradeView.ini` | `all` shows everything and reads no save. Read at game start |
| `scripts\install.ps1 -GameDir <install> [-Show visited\|all] [-Uninstall]` | The "at install" half. It refuses while that install's game runs, asks for `show` when run by hand without `-Show`, and works everything out before it writes. Then, in this order: it copies the DLL, keeps or creates the ini, backs `dacom.ini` up unless a backup exists, and adds the `dacom.ini` line once after the last library. If a step fails, it puts back what it had changed. `-Uninstall` puts `dacom.ini` back byte for byte and deletes the two files |

All of the data is still read at start, whatever `show` says: the setting decides what is
listed, not what is loaded. Reading takes about 130 ms on a background thread, so there was
nothing to save there, and "everything" stays one ini line away.

Limits: the list follows the game's saves, so a base landed on appears after the game next
saves. That is when the pilot leaves the base again, by the game's code and in the flight with 0.5.0. The newest save is taken to be the
game being played; loading an older save does not change the list until the game writes one. In
multiplayer without a single-player save, or with no save at all, nothing counts as visited and the window says so, naming `show =
all`. (What it says in multiplayer since 0.6.1 is [further down](#a-pilot-on-a-server).) (The locked gates of the player's own game were not used in 0.3.0; since 0.4.0 they are.)

### Pictures

Each `[Good]` names an icon: `item_icon = equipment\models\commodities\nn_icons\<name>.3db`,
relative to `DATA`. Measured on this install [M]: 937 of the 969 goods name one, in 72 different
files; the 31 ship packages name none and are shown with their hull's, so 968 goods have a
picture. A `.3db` is one of the game's "UTF" tree files (56-byte header, 44-byte entries, a block
of names, a block of data); the picture sits at `Texture library\<name>\MIP0` as a whole TGA
file. All 72 are 64 x 64: 68 with a 256-colour palette, 4 in 32-bit colour whose alpha is 255
throughout. The material type is `DcDt` (no transparency), so the pictures are drawn opaque.

| Part | What it does |
|---|---|
| `fldata/utf` | Reads a tree file into its leaves. Every entry, name and leaf has to lie inside the file and the tree has to end; anything else is refused |
| `fldata/image` | `DecodeTga` (plain or run-length packed; 24/32-bit or 8-bit with a palette), `LoadItemIcon` (the first texture of a `.3db`, made opaque), `Resized` (area average) |
| `Index::iconFiles`, `Index::goodIcon` | Each icon file once however its path is spelled, and which one each good shows |
| `data/game_data` | After the index is out, the same thread reads the 72 pictures (9 ms here). A file that cannot be read leaves its goods without a picture and is named in the log |
| `render/icons` | On the drawing thread: packs the pictures onto two textures, one at the size of a list row and one at 64 px, each picture with a one-pixel border of its own edge. Made again if the row size changes; forgotten with the device objects |
| `render/imgui_impl_dx8` | `CreateTexture` / `DestroyTexture`: textures of the backend's own (managed pool, survive a Reset, released at Shutdown, counted in the device references held) |
| The tabs | Rows that show a good are 1.75 text lines tall, with the picture before the name: every Trade Routes row (and the load back of a round trip), the Stations tables, the Items list. The item's own page shows the picture large |

Not read: DDS textures (`MIPS` instead of `MIP0`). This install has none among its icons; a
mod's would be listed without a picture, and the log says which file. There is no setting to
turn the pictures off.

### Tests

| Run | Result |
|---|---|
| `scripts\run-unit-tests.ps1` | 163 tests, 771 checks, 0 failed, 17 skipped (the ones that need a real install or its saves). New: 15 on save games, 7 on the known-only routes and searches, 25 on tree files, TGA pictures, resizing and which good shows which icon |
| ... `-GameDir <install> -SaveDir <its saves>` | 163 tests, 2,562 checks, 0 failed, 0 skipped. Among them: every hash in the newest real save names something in the install; all 72 icon files read as 64 x 64 and opaque; 968 goods have a picture |
| Overlay: native, native `-FirstRun`, game | 93 checks each, 0 failed |
| Overlay: native `-Fault`, game `-Fault` | 36 checks each, 0 failed. The icon textures exist by the time of the fault, so this covers letting go of them |
| Overlay: native `-SlowData`, game `-SlowData` | 94 checks each, 0 failed |
| Overlay: native `-ShowAll`, game `-ShowAll` | 88 checks each, 0 failed |
| Overlay with the real install's data (`-DataDir`, everything shown), native and game | 85 checks each, 0 failed |
| Overlay with the real data and the real saves (`-DataDir`, `-SaveDir`), native, game, game `-SlowData` | 85, 85 and 86 checks, 0 failed |
| `scripts\run-install-test.ps1` (against a made-up install under `build\`) | 25 checks, 0 failed |

What the overlay test now also does: starts with a save listing two of the mini install's four
bases and checks the numbers that follow from it (2 routes, 1 round trip, 2 bases, 5 items);
writes a newer save listing all four while the window is open and checks that the tab on screen
follows within seconds, untouched, with the search text kept; reads the colour of the first
route's picture off the frame, and of the item's large picture, including that its white corner
is top left (the mini install's icons are one colour each with a white corner). Every run now
works in a folder of its own under `build\x86\host-*`, with its own copy of the ini and its
own save folder. The real saves are only ever read (`-SaveDir`); the save the test writes goes
into its own folder.

Two things found on the way: a second `show =` line appended to a test ini was not read
(Windows takes the first), so the test now replaces the line; and a log line of the new code
began with the text an older check searched for, which made that check read 0 routes.

### In the game (2026-12-26, 20:00:54 to 20:04:33)

What follows is from the plugin's log, read afterwards. The player noticed nothing wrong.

| | |
|---|---|
| Loaded | 0.3.0, `show visited`; every hook installed; 2560 x 1600, **fullscreen** this time, scale 1.48, text 24 px |
| Data | Index ready in 124 ms; visited read from `AutoSave.fl` (written 19:04:53): 39 bases in 11 systems; 72 pictures for 968 goods read in 12 ms |
| Pictures | Two textures, 512 x 512 for the rows (42 px each) and 1024 x 512; made once and still in use after every reset |
| Window | Opened twice, for 32 s and 161 s; 3,140 frames drawn with it open. All three tabs brought up, the Items search typed into, two stations looked at |
| Resets | Five, all succeeded: two in fullscreen during the first opening, then fullscreen to windowed during the second, and back to fullscreen after closing. The window stayed up through four of them |
| Faults | None: no clip rectangle refused, no state block failure, one device, released cleanly at exit |
| Newer save | None was written during the run, so following a save in the game has still not been seen |

Frame rate cannot be read off this run: the averages with the window open (22 and 15 frames a
second, against about 36 in the 2.4 s between the two openings) span the resets and a stretch
in windowed mode, where the game may not have been in front.

**Not done, or still open**

- The frame cost of the pictures (two more textures; 39 draw calls on the Trade Routes tab
  against 12 on Items) is still not measured in the game; see above.
- The game did not save during the in-game run, so a base appearing after landing has been
  seen only in the off-game test.
- Whether the game rewrites a save in place or through a temporary file is not known; the
  one-second settle rule and the "keep what was known" rule are there for either.
- `save_in_directory = true`, scrambled saves from a non-FLHDE game and multiplayer were tested
  with fixtures only. (The first has been in use on a copy of the game since, with 0.6.0.)

## The ship's computer: 0.4.0 (2026-12-26)

0.4.0 turned the trade window into a ship's computer, with seven additions: the pilot read from the save
game, smuggling risk, what a base is and what people there say, a star map, a pilot's log, the game's look,
and the game's sounds. This section records what was built and measured. Where 0.5.0 changed something,
that is said in place.

Everything here is still read-only: the plugin reads the game's data files, its save games and
one of its option files, and in 0.4.0 wrote nothing but its own log.

### The pilot

The newest save game (the one that already says what was visited) also says who is flying.
`fl::ParsePilot` reads it; `fl::MakeSituation` joins it to the index:

| From the save | Where |
|---|---|
| Name | `[Player] name`, UTF-16 big-endian as hex |
| Level, credits | `rank`, `money` |
| Where | `system`, and `base` when docked (absent in space) |
| Ship | `ship_archetype`: a hash, or a nickname in some saves; the hold comes from the ship's entry in the index |
| Cargo | `cargo = hash, count, ...`; what takes no room (nanobots, batteries) is listed but not counted against the hold |
| Standing | `house = value, faction`, one line per faction (55 on this install) |
| Closed connections | `[mPlayer] locked_gate` and `[locked_gates] locked_gate` / `npc_locked_gate`, as one list; each is one direction of a jump |
| Career | `total_time_played`, `ship_type_killed`, `rm_completed` |
| Story | `[StoryInfo] Mission`, `MissionNum` |
| Title | `descrip_strid` (a string id: 1628 is "AUTO SAVE") or `description` (what the player typed, as hex) |

Measured on 31 save files of one player: the two lists of locked connections agree in only 5 of
them (`[mPlayer]` holds up to 60, stations included, during story missions), which is why they
are joined. The newest save has 19 closed connections against 28 at a new game, so "avoid locked
gates" from the data files alone is wrong for anyone who has played; the window now uses the
pilot's own list (`JumpFilter::closed`, `RouteQuery::closed`).

The pilot is read under `show = all` as well (the save is then used for the pilot and nothing
else). A line above the tabs says who is flying, in what, and where.

**Hostile, neutral, friendly.** `fl::AttitudeAt` calls a standing of -0.6 or lower hostile and
0.6 or higher friendly. That threshold is the figure modders commonly give. It is in no data file; it is in
the code of the game's `Content.dll`. It was **not confirmed in the game**, so the window says "hostile to you" and shows the
number, and does not claim a base will refuse docking. `fl::CannotBuy` says whether a market line
is out of reach for the pilot's level or standing (those two limits are in the market files).

### Factions: who owns a base, who flies where, what they scan for

`fl::LoadFactions` reads `initialworld.ini` and `faction_prop.ini`: 55 factions, 30 lawful and 25
unlawful.

- **Owner of a base:** the `reputation` of the base's object in its system file. 183 of 198 bases
  have one; the 15 without have no object (the Osiris entries, Benford, Ithaca, the intro bases).
  `mbases.ini local_faction` could fill 11 of those but disagrees with the system files
  elsewhere, so it is not used.
- **Who flies in a system:** the factions of its encounter zones; 47 of 53 systems have some,
  typically 9.
- **What they scan for:** `scan_for_cargo = commodity, n` with n from 0 to 2. For lawful factions
  the list is what the game treats as contraband; for unlawful ones it reads as what they are
  after. n is low, medium or high (0, 1, 2) and decides which good is demanded when the hold has several;
  0 is water, oxygen and food on almost every pirate's list. The window shows 1 and 2 only and words it as
  "scan for".
- One faction (`fc_uk_grp`, the owner of Planet Primus and Planet Gammu) has a single space for a name; several share a name.
  A name that is blank is none: `Index::factionNames` is empty there, and no page shows the nickname. Its base says "Owner unknown.",
  the Map and the tooltips name no owner, the Reputation page has no row for it, and a sentence that cannot leave it out says "an
  unknown faction" (`fl::FactionInWords`).
- A base's description is the two infocards `infocardmap.ini` joins (a data sheet and a story
  text); 180 bases have one.

Building the index went from 112 to 118 ms with all of this.

### What people say: rumours and news

`fl::LoadLore` reads `mbases.ini` (the people in each bar and their `rumor` lines) and `news.ini`:
4,466 rumours at 166 bases (3 to 139, typically 21) and 5,027 placements of news items at 165
bases, in 42 to 58 ms on the data thread. Lines of the `know` kind (things the game sells as
information) are left out.

**No spoilers.** Every rumour and news item carries a stretch of the story it is shown in. The
names of those points and their order were read out of `Content.dll` as data (a table of names;
no code was copied or patched): `base_0_rank` is 0 and `mission_end` 42, with 6 numbers unused.
`MissionNum` in the save is that number, and the game shows an item while `from <= number <= to`.
`fl::OnShow` applies the same rule with the pilot's number, so the window never shows what the
game itself would not yet show. Two things the game also does are not modelled: it needs the
teller's faction to regard the player well enough (the third field of a rumour, 1 to 3, for 0.2,
0.4 and 0.6; kept with each rumour, not filtered on) and it does not repeat rumours already heard.

### Sounds

The window plays five of the game's interface sounds: opening, closing, another tab, a press and
(quietly) pointing at something. They are looked up by the game's own names
(`ui_open_infocard`, `ui_close_infocard`, `ui_filter_select`, `ui_item_select`, `ui_rollover`)
through the sound lists `freelancer.ini` names.

- Most of the game's interface sounds are MP3 data inside a WAV file. They are decoded once, on
  the data thread, through Windows' own codec manager (`msacm32`; no new thread, about 4.5 ms for
  the first), the encoder's leading silence is cut off, and each is kept as plain PCM.
- **Loudness.** `attenuation` in the sound lists is decibels (0 to -25); `fl::VolumeFor` turns it
  into a factor, which puts the rollover sound at 0.056 and the others at 0.40 to 0.50. On top of
  that comes the player's own setting for interface sounds, `audio_interface` in
  `PerfOptions.ini` under `My Games\Freelancer` (read, never written), and
  `sound_volume` from TradeView's ini. That `audio_interface` scales linearly is an assumption.
- They are played with `PlaySound` from memory on a thread of the plugin's own, so nothing waits
  on the render thread and the game's own sound system is not touched. If Windows refuses once,
  the sounds turn themselves off and one line is logged.
- `sounds = off` in the ini silences them.

### The look

The window now looks like one of the game's own screens (`render\style.cpp`, the only place
with colour values):

- **Letters:** Agency FB, which `fonts.ini` gives to the game's headings and buttons, read from
  the game's `DATA\FONTS` folder (`AGENCYR.TTF` for text, `AGENCYB.TTF` for the title and
  headings; a checksum is verified before a file is used). Digits are all one width so columns
  line up; seven characters the font lacks come from Segoe UI. `font = system` in the ini, or a
  font file that cannot be read, gives Segoe UI as before.
- **Colours:** the game's text blue (135, 195, 224) and its yellow for what is selected
  (245, 234, 82), on a dark blue panel at 95 %; green, red and amber are kept for friendly,
  hostile and "look here".
- The title read "NEURAL NET : TRADE COMPUTER" (since 0.5.0 "NEURAL NET : SHIP'S COMPUTER"); the window fades in over 120 ms (`fade_ms`) and
  closes at once.
- The Diagnostics tab is hidden unless `diagnostics_tab = 1`.

Cost at 2560 x 1600 on the Trade Routes tab: 73 draw calls against 76 before, with a 512 x 512
font texture.

### Trade Routes: the ship's computer

- **It starts from the pilot.** Hold, credits and "Start in" take the ship's hold, the pilot's
  credits and the system the pilot is in, when a pilot is first known and again whenever a newer
  save is read. A field the player has changed by hand keeps what they typed until "My ship" puts
  all three back. Without a pilot the tab works as it did in 0.3.0.
- **An empty purse.** A pilot with no credits gets no routes and is told why: "You have no credits to buy
  cargo with. Set an amount in Credits to plan with." A 0 typed by hand means no limit. If money makes the
  list short, the tab says how many more routes are out of reach. That takes a second search, made only
  when fewer than 20 routes are found.
- **Closed connections.** "Avoid locked gates" uses the pilot's own list and is ticked when there
  is a pilot.
- **Where the pilot cannot trade.** `RouteQuery::pilot`: a market line the pilot cannot buy
  (level or standing too low) is not a place to buy. `RouteQuery::skipHostile`: a base whose
  owners are hostile to the pilot is used neither to buy nor to sell. "Skip hostile bases" is on
  by default with a pilot; unticked, hostile bases are listed in the hostile colour.
- **Cargo someone scans for.** A narrow "Scan" column, from `fl::ScannersOnWay` over the systems
  of the way: a red mark where a lawful faction on the way scans for the cargo (contraband), an
  amber one where an unlawful faction that is not friendly to the pilot scans for it at
  keenness 2 ("wanted by"); keenness 1 is named in the text only ("scanned for by"). 0.4.0 counted every
  faction that flies in a system. Since 0.5.0 a faction counts only where it patrols
  (`fl::PatrolsThatScan`), because only ships on a patrol path scan, and the mark is a dim "?" until the patrols have
  been read. It counts whole systems, not the flight through them. On the install's 43,674 routes the red
  marks stayed at 263, the amber ones went from 17,046 to 16,949, and 5,569 routes name fewer factions or
  systems.
- **Picking a route.** A click on a row picks it. A strip under the table spells it out (what to
  buy where for how much, where to sell, the profit, the way, who owns each end and how they
  regard the pilot, who scans for it) with five buttons: show it on the map, open the buy base,
  the sell base or the commodity, and let go of it. A click on the lit row does not let go: it picks the route
  anew, with the figures as of now, and brings it back to the map from under a run. The route, and the way exactly as this tab found it, go to the
  other tabs through `ui::Shared`.
- **The pick stays as it was picked** when the list is worked out again; only its way is looked for anew. It
  is dropped when the player of a newer save does not know one of its bases, or when its good is no longer
  traded there. `ui::KeepPickedRouteCurrent` sees to that once a frame before the tabs, so it follows a newer
  save whichever tab is up. If the way it was found by has closed, the best way there is takes its place, and
  both tabs say "It leads through a connection that is closed to you."
- If nothing worth carrying starts in the pilot's system the tab says so, with a "Look anywhere"
  button.

On one real save (a pilot part of the way through the story, with a hold of 35 and little money): 11 routes
with the defaults, 3 of them marked as wanted by pirates, none as contraband; 14 of the 39 visited bases are
hostile (35 of all 198). With everything shown and the test's made-up pilot, 263 of 40,790 routes are marked
contraband. (Counted while bases no ship can land at were still offered. Without them the same window lists 35,175 routes [M]; how many of
those are marked was not counted.)

Since 0.5.0 a narrow table leaves columns out before it cuts a name (`ui/fit`). If every column fits once the bases stand there without
their systems and "Load back" with the good alone, nothing else goes: so no column is missing at 1920 x 1080 with any of the game's bases
and any hold that is sold. Otherwise the two prices go first, then the units, then the jumps, and if that is not enough, the systems too.
The tooltip and the strip have everything. At 800 x 600 this shows 7 of the 10 columns, for round trips 8 of 11; the narrowest table tested,
532 pixels, still cuts no name.

Known limits: the search runs on the drawing thread, once per change
(15 to 20 ms one way and 40 to 90 ms for round trips with everything shown), so also at every digit of a credits
figure that is typed.

### Stations and Items: what a base is, and what it has for this pilot

`fl::MakeBasePage` puts a base's page together off the frame: its description in parts (mostly
two, the data sheet and the story), the news items and rumours on show for the pilot's point in
the story, and how many are held back for another point. It looks every text up in the resource
DLLs, so the tab makes a page when another base is picked, a newer save is read, or the rumours
arrive, and keeps it: 0.09 ms on average over 1,386 pages, 0.54 ms at worst; drawing a frame of
either tab takes about 0.06 to 0.08 ms.

- **Stations.** The list shows each base in the colour of its owners' attitude and marks the one
  the pilot is docked at; the tab opens on that base. A page starts with the name, the system,
  the owner and how they regard the pilot, and "You are docked here"; under it four parts, one
  press apart: Market, Description, News (n) and Rumours (n). A rumour names who it is heard
  from (the first of its tellers). A market line the pilot cannot buy is dimmed, with the reason
  in its tooltip ("Needs level 12; you are level 4."); a press on a market line opens that good
  in Items.
- **Items.** A good's page says how many the pilot has in the hold, or that this is the ship
  the pilot flies; for a commodity, who scans for it ("Contraband to ...", and since 0.5.0 "Robbers
  want it for themselves: ..."). Sellers the pilot cannot buy from are dimmed with the reason; a
  press on a base opens it in Stations.
- Both take requests from the other tabs (`showBase`, `showSystem`, `showGood`); where both a
  system and a base are asked for, the base wins and a filter that would hide it is cleared.

On one real save, for the base the pilot is docked at: a description of 249 bytes in 2 parts; 10 news items
on show and 28 held back; 16 rumours on show and 10 held back; 93 lines for sale, 20 of them out of reach.

The game's data sheets write a planet's mass with raised figures, which the font did not hold
("10²?"). The characters the window's font is asked for are now one list in the library
(`fl::kTextRanges`), and a test on the real install checks every name, description, rumour and
news text against it: three characters were missing (U+2074, U+2075, U+2082).

Not covered with made-up data, only on the real install: lines out of reach (the hand-made
market has none a base sells) and "In your hold" (the made-up save carries nothing the hand-made
install has).

### The pilot's log

(The page described here was replaced in 0.5.0; the reader is still in use, for the totals, which no longer repeat the level and the
credits from the top of the window.)

`fl::ReadCareer` reads every save in the folder (`Restart.fl` left out) in the order they were
played; the Log tab shows the totals as of the newest (time flown, level, credits, kills,
missions flown, systems and bases visited), a chart of credits against time flown with a mark
at each level reached, and the saves as a table, newest first, sortable by any column, with the
one the window is working from in the accent colour. Titles are the game's own ("Mission 05:
Route to Leeds") or what the player typed.

With 30 real saves: read in 33 to 42 ms on the data thread, and again whenever the game saves.

If reading the saves fails altogether (an exception or a fault, not just one bad file), an empty
career stands in the first time, so that the tab says there are no saves instead of waiting for
ever; a career read before that stays as it is.

### Map

The map has the layout of the game's own universe map. (A first version placed the systems freely in a wide
rectangle.) As built (`ui\map_tab.cpp`, with all geometry in `fldata\starmap`, which knows nothing of
graphics):

- **The game's own picture.** `DATA\INTERFACE\NEURONET\NAVMAP\NEWNAVMAP\nav_prettymap.3db`, which
  the game draws its universe map on. It is read on the data thread, made at most 1024 x 1024, treated as
  opaque, and drawn at 62 % of its brightness, because its clouds drown the names otherwise. The
  file is a tree file whose picture is a DDS (`MIPS`), so `fldata/image` now reads DDS as well (DXT1,
  DXT3, DXT5 and plain colour); item icons in that form are read too, which 0.3.0 could not do.
- **The game's own grid.** 16 x 16 cells, each system in the middle of its cell, by its `pos` in
  `universe.ini` (`fl::PlaceOnGrid`). Where a system stands never depends on what has been visited.
  Without the picture the map falls back to `fl::PlaceSystems`: as large as fits, one direction
  stretched up to twice as much as the other.
- **The map is a square, with a column beside it** (`fl::PlanMap`). The column holds the picked route, what is
  known about the system under the pointer, and the legend. When room is short the owners' names go from the
  system's page first, then the legend, then the route. If the column would be narrower than 200 units, the
  route's line and the legend go under the map and the system's page becomes a tooltip.
- **Lines.** A solid line is a jump gate, a dashed one a jump hole; the two objects of a connection are one
  line, and a gate and a hole between the same two systems run side by side. With `show = visited` only
  known connections are drawn, and unknown systems are faint dots without a name or a line. A line that
  would pass through a system it does not lead to is bent (`fl::BowLines`). A red cross marks a connection
  that is closed to the pilot, nearer to the end it is closed from.
- **Names** (`fl::PlaceLabels`) are placed beside their dots, never on another name or dot, where the
  fewest lines cross them. The pilot's system comes first, then the ends of the route, the systems on the
  way, those with bases, and the rest; the last may find no room. A name that finds none is then tried first, up
  to three times, and that is kept only if every name fits (`PlaceAllNames`). "(buy)" and "(sell)" are left out if they would
  cost another system its name. A plate of the window's colour behind each name keeps the lines out of the letters. The plates lie
  under the route, so that it does not end at a name; one that the route runs behind has a second plate over the route
  (`State::nameOnRoute`), through which that can still be followed, only dimmer.
- **The way** is the one Trade Routes found, under its own travel rules (`Shared::routeWay`); the map looks
  for one itself only when it was given none. For a round trip it is the way out.
- **Hidden systems.** Systems the game's own map never shows (`visit = 128` in `universe.ini`) are left out until
  the pilot has been there or a picked route leads through them. In the install these are six: St01, St02, St02c,
  St03, St03b and FP7_system. That 128 means this comes from posts by mod makers
  ([1](https://the-starport.com/forums/post/37829), [2](https://the-starport.com/forums/post/37883)), of which only
  search excerpts were read. It was not compared with the game's own map.
- **Pointing and pressing.** A system answers to the pointer up to 14 units from its middle, but never nearer
  to a neighbour than to itself, and on its name. Names win over dots, so no part of a name answers for the
  neighbour. Its page lists the bases, the factions that fly
  there (lawful, unlawful, others) and what is closed; a press opens its bases in Stations. Since 0.5.0 the names in the
  column can be pressed as well. So that the pointer can get there, a system's page stays until the pointer has rested on
  another one for 0.15 s, or on none for 0.6 s (`ui/linger.h`).
- **A smuggling run** (0.5.0). The map also draws the way chosen in Black Market: `Shared::routeOwner` says whose route it is,
  `routeJumps` which gate or hole each jump takes, so that the hole is drawn and not the gate beside it. The column says "smuggling
  run" and which of the three ways it is.
- Everything is worked out when an input changes (the size, the save, the route), not every frame.

Measured off-game with everything shown: 53 systems and 113 lines (45 gates, 68 holes); the map is 809
pixels square at 2560 x 1600 and 422 at 800 x 600; about 12,000 vertices in 5 draw calls for the
map; the picture is read in 7 ms. (These counts are from before the six hidden systems were left out. All 47
that remain have a name.) A later review measured 1.4 to 2.9 ms to lay the map out, and 8.3 pixels as the closest
any line comes to a system it does not lead to.

It has not been laid beside the game's own map. Whether the systems sit in the middle of their cells
there, as they do here, is **[U]**.

### What the reviews changed

The finished parts were reviewed three times. What the first two found and the player can see is described above: the
empty purse, the picked route that follows the saves, the empty career. Also from them:

- **A save file with a broken name.** A file name need not be valid UTF-16, and turning such a name into text
  threw; the exception ended the reading of the data, so one such file in the save folder emptied every tab.
  `fl::PathText` turns any path into text and never throws; a character that cannot be shown becomes a
  replacement mark. It is used wherever the save folder's names are handled.
- Checks in the tests that could not fail, or that a line from earlier in the log could satisfy, were given
  something to fail on.

### Tests (0.4.0, 2026-12-26, 23:40 to 23:48)

| Run | Result |
|---|---|
| Build | 0 warnings |
| Unit tests, fixtures only | 387 tests, 7,530 checks, 0 failed, 46 skipped |
| Unit tests with the install and its saves | 387 tests, 74,824 checks, 0 failed, 0 skipped |
| Overlay: native; native `-SlowData`; native with the game's font; game | 237 checks each, 0 failed |
| Overlay: native `-PlainLook`; native `-ShowAll` | 236; 198 checks, 0 failed |
| Overlay: native `-Fault`; `-Fault -Throw` | 38 checks each, 0 failed |
| Overlay with the real data, everything shown: native; native `-Large` | 157; 113 checks, 0 failed |
| Overlay with the real data and the real saves: native; native `-Large` | 150; 106 checks, 0 failed |
| Overlay: native `-Large`, the made-up install in the game's font | 193 checks, 0 failed |
| `scripts\run-install-test.ps1` | 29 checks, 0 failed |

With the findings of the last review fixed (2026-12-27, 01:43): 620 unit tests (11,465 checks with fixtures only,
163,392 with the install and the saves), 22 overlay runs and the installer's test, 0 failed.

Version 0.4.0 itself was never run in the game. What it brought was opened there with 0.5.0:
see [0.5.0 in the game](#050-in-the-game-2026-12-27-and-28).

### What the last review changed

Two independent readings of the finished 0.4.0 found no hang likely in the game and no write outside the plugin's own
folder. What they did find is fixed:

- **The picked route was let go of too early**: once its cargo was paid for, or after a save in another system. Now it
  stays (see "Trade Routes" above).
- **An error at the first look at the saves emptied every tab.** The first look now has the same guard as the later ones:
  "no save" is published and the tabs stay. A `save_folder_name` in `flplusplus.ini` that is not UTF-8 is read in the
  system's code page. The run `-SaveFaults` tests this.
- **A fault on the data thread while it held the lock on its results** would have left the drawing thread waiting for
  ever. Everything is now built, logged and freed outside the lock; inside it two pointers change places. No way was
  found to make this fail on demand, so it rests on reading the code.
- **Six systems of the story were on the Map**, and part of a name could answer for the neighbour. See "Map" above.
- **A route through a closed gate** beside an open jump hole was not marked on the Map. It is
  (`Shared::routeByGates`).
- **Paths outside Latin-1** left empty lines in the log. They are written as UTF-8 now.

## Reputation, Black Market, the log and the memory: 0.5.0 (2026-12-27)

0.5.0 looks at two things the first versions left out: time, and people. What happened between one save and the next, and
what the factions make of it. It was tested outside the game, and then [flown in it](#050-in-the-game-2026-12-27-and-28).

| Part | Where | What it does |
|---|---|---|
| History | `fldata`: `snapshot`, `lineage`, `events`, `ledger`, `eventwords` | Everything a save says that can change; which save follows which; what happened in between; the accounts; all of it in words |
| Standing | `fldata`: `reprules`, `repplan` | How an act moves the standings; what a pilot can do to raise one, where, and what has to come first |
| Smuggling | `fldata`: `contraband`, `exposure`, `smuggle`, `risk` | What is outlawed and where it pays; who patrols where; three ways for a run; the Scan column |
| Store | `store/db` | SQLite, wrapped: opening, upgrading in steps, setting a damaged file aside |
| Memory | `plugin/data`: `remembered`, `snapshot_code`, `memory`, `remember.h` | Takes in every save the game makes, and makes the history out of them |
| Page data | `plugin/data/page_data` | Rules, patrols and rumours, read once on the data thread |
| Pages | `plugin/ui`: `reputation_view`, `reputation_tab`, `black_market_model`, `black_market_tab`, `log_tab`, `tab_icons` | The three pages, and the pictures of the tabs |

The words of the Reputation and the Black Market page are made in files that know nothing of drawing (`reputation_view`,
`black_market_model`), and those of the log in `eventwords`, so the unit tests can read whole pages.

### What was corrected in earlier versions

| Said or done before | What was found | Now |
|---|---|---|
| Who flies in a system may scan there | Only ships on a **patrol path** scan, convoys of freighters on the trade paths among them | The Scan column counts who flies such paths |
| `holes_visited` holds the jump holes found | It holds the ones **flown through**, both ends at once; compared over the steps between 30 saves. Holes only seen are on the save's map list (`visit`) | The rule stays: a hole counts as known once it was flown through. The log can still say that one was found |
| -0.6 and 0.6 are nowhere but in modders' tables | They are in no data file, but both are in the code of the game's `Content.dll` | Not tried in the game: nobody has gone to see at which number a base refuses |
| What the number after `scan_for_cargo` means was inferred | 0 low, 1 medium, 2 high: which good is demanded when the hold has several | The same marks as before |
| `AutoSave.fl` is written on landing | By the game's code it is not, unless the story asks for it. It is written when the pilot **leaves** a base, with all that was done there, on arriving in a system after a jump, and when a game ends while the pilot is docked. Not when it ends in space. Read, not watched in the game yet | The window no longer says when. The Log goes by it when it tells where something was traded |
| The story closes gates only | It closes stations too, in the same list of the save | Such a station is no buyer in Trade Routes, no end of a smuggling run, and "First: wait" in Reputation |

Sources and certainty for each are in [references.md](references.md).

### Standing

- **The rules** come from `empathy.ini` (what each event does to a standing and which share of it the others take),
  `mbases.ini` (who sells bribes, who has jobs, and how hard), `rankdiff.ini` and `faction_prop.ini`. The reading reproduces
  355 of 355 standing changes over eight real flights.
- **Limits.** The pilot's own acts stop at 0.9 and -0.9. A bribe stops at 0.6. No navy is for sale in the install's files. Where the story
  has set a standing beyond the limit, the first act brings it back to that, and the counts go on from there. (Two saves show this for
  0.91. For -1.00 it rests on the code alone.)
- **Bribes:** about 100,000 credits for each full point of the way to 0.6, so 150,000 from -0.9. From the Freelancer Decomp
  project, and it agrees with the install's `Content.dll`. No save shows a bribe, so the page says "About".
- **The plan** for a faction (`fl::PlanStanding`) lists the bribe, its own jobs, whom to fight, and detours: bribes for and
  jobs from factions whose regard carries over. Every way has its places with distance, what has to come first
  (`Hurdle`), and what doing it once does to everybody else.
- **Stations the story has closed** are known from the save (`Situation::closedBases`): one is closed when any of its doors is, the
  station itself or its docking rings. What is done there has the hurdle "wait; it is closed by the story for now."
- **Factions of the story.** HD Edition lists seven copies of factions that only the campaign uses in `DATA\storyfactions.ini`, "Liberty
  Navy" a second time among them. The game's own status screen leaves them out, by its code, and so does the list: 48 factions
  instead of 54. Without that file nothing is left out. See [references.md](references.md#the-factions-of-the-story).
- **What it cannot see:** what the story does next, and who is in a bar today. It names factions the pilot may not have met. The page
  says all of this in a fold of its own.

### Contraband and patrols

- **Contraband** is what a lawful faction's patrols look for: Cardamine and Artifacts in the install.
- **Patrols** are read from the patrol paths in the system files and the encounters those name. From them `fl::Exposure`
  works out for a stretch of flight how many patrols come within 2,500 m on average, and how likely at least one of them
  scans. What counts is that a group's formation follows a patrol path and that its faction looks for the good, so convoys of
  freighters on the trade paths count as well. The number after an encounter is taken as its weight against the zone's other
  encounters. Both were read in the game's code: see [references.md](references.md#which-ships-look-into-a-hold).
- **What could not be read is not called quiet.** A system without its file, or a path whose encounter file is missing, makes a way "not
  known" (`Watch::notKnown`). In the search it weighs like two patrols, the least that would be called heavily watched. This does
  not occur in the install; only the made-up one tests it.
- **Ways.** `fl::WayFinder` gives three for a run: the shortest (fewest jumps, then least watched, by trade lane), the
  quietest (fewest patrols, also past the lanes) and a balanced one (one jump more for every patrol spared). A flight may turn at
  another place of the same system to keep clear of a patrol. No way leaves a system and comes straight back through the same
  connection.
- **What wears the ship.** A zone with a damage of 1,000 a second or more is taken for a star or a planet, and a straight line through it
  is warned of. Below that, what a flight takes off the ship is worked out for a straight line at 320 m/s, also where the flight begins or
  ends in such a zone. Zones do not add up: of those the ship is in, only the smallest counts that does damage or interferes with
  the scanner. One that only slows the ship never counts. Where a star is in the way, the way close round it is counted, which is up to
  pi/2 times the straight one. The page gives the number: hit points of the ship as a whole, which hull and mounted equipment share.
- **What the quietest way does about it.** It leaves a trade lane or turns at another place only where that costs less than 1,000. The
  plain flight from one place to the next is taken whatever it costs, so the way does not go round a cloud: by this estimate 208 of the 299
  quietest ways cost 1,000 or more. Such ways are marked.
- **How good that number is.** It is an estimate, and nobody has tried it in flight. For the hull alone it is too high. For the whole ship it
  can be too low, because the time to reach cruise speed, to dock and to jump is not in it. Near a star it was up to 29 % above flying
  close round it, and on some ways a wide circle costs less than half of it. What the pilot's own ship can take is not worked out.
- **Stations the story has closed.** No run goes there, not with a load that is already aboard either. Those that would are listed apart,
  with those whose owners turn the pilot away. Trade Routes has no round trip that comes back to one.
- **Words, never percentages.** Heavily watched: a scan is as likely as not, or likelier. Quiet: less than one in five.
  Watched: in between. How often a patrol that comes near gets close enough to scan is not known, so a number would claim more
  than there is. Over the 299 runs of the whole map the shortest way is quiet in 38, watched in 11 and heavily watched in 250, the
  quietest in 52, 48 and 199.
- **What a run is judged by.** The balanced way, if that is likely to pay; if not, whichever of the other two is known to pay and brings
  most for each jump (`RunOffer::judgedBy`). A run is said to lose only if none of the three pays. Its jumps, how closely it is watched and
  the way it opens on go by the same way.
- **Ranking.** Runs are ordered by what they bring on average for each jump by that way, the lost loads and the way to the start
  included. Those that lose come last, the smallest loss first. The page says so in short above the list, and in full at the pointer.
- **"quiet" is about scans alone,** but green reads as safe. So the word is green only where nobody flies who is hostile to the pilot.
- **A bribe never stops the law's scans.** The page says so first in the part about whom to square.
- None of the scan rules has been checked in the running game.

### The history

- **Which save follows which** (`fl::TraceLineage`): of the saves a new one can follow, the one with the least seen and done
  in between, then the most time played, then the one made last. "Most time played" alone mixed up two careers played in
  turn. A career is told from another by what can only grow. Which save **can** follow is decided without the clock.
- **The clock** of the computer is the weaker witness. A save is not taken to follow one that is dated after it, except where the
  dates cannot be right: more was played than they leave time for; an hour or more, with some twenty new things in it, would have been
  flown twice the same; or a save is dated later than now, or weeks after everything else. Where the memory took a save in within ten
  minutes of its being written, the order in which that happened decides. Weak: a clock put back for less than an hour of flying can still
  make a flight read as gone back on.
- **A doubt that is shown:** where a save is taken to follow one that the clock has after it, either the clock was wrong or the flight was
  flown first and given up. That is marked (`Lineage::againstClock`), and the Log puts a "?" behind the flight's date and says both.
- **The career shown** is that of the save made last, among those that came from the save folder in use, and it ends with the last save of
  that folder. Flights that were gone back on, because an older save was loaded, are kept apart. So are those flown on in another
  install.
- **Known and left:** if two installs each began a game, the career of one can be told as begun with a save of the other, because the memory
  keeps of a save only the folder it was first read from. And while the newest save is dated later than today, the wrong flights can
  read as given up; that is right again with the next save.
- **A flight** reaches from one base to the next. By its code the game does not save on landing but on leaving. So what was done at a
  base mostly belongs to the flight that ended there, and a flight takes in bases at which no save was made.
- **A flight's amount** leaves out what was bought at its end, for the way on (`Flight::boughtToGoOn`), whether or not something was sold
  there. With the game's own saves the load for the next flight is bought in this one, and hid what this one had brought. `Flight::credits`
  stays the whole change, so sums over flights still come out; the column on the page does not add up to the change in credits. The
  amount's colour goes by the same reckoning, and what was left out is said at the pointer and in the opened flight.
  - Goods and supplies are summed apart from equipment and ships. There the price of the new counts less what the old fetched, or the old
    engine of a traded ship would read as earned by the flight. If the old fetched more, nothing is left out.
  - What was bought stays in the amount where its place is a guess and another base in question sells it as well (it may have been bought for
    this flight), and where it was sold again at the same base before leaving. After a save made on landing, or one nobody knows the time of,
    nothing is told as bought at the end at all: it stands at the start of the next flight. Used-up supplies replaced, and repairs, are
    not told as bought either, and stay in.
  - Where a price or the place is an estimate, so is what was left out, and with it the amount: both say "about" (`Flight::onwardIsKnown`).
  - Weak: out and back to the same base with nothing on the way that a save shows cannot be told from a game left while docked and gone on
    with. What was sold after it then reads as sold again before leaving, and stays in the amount.
- **Where something was bought or sold** is told as known only if the credits come out with that base and no other base of the flight gives
  the same within one credit (`Event::PlaceIsKnown`). Else the line says "probably at" that base, or "probably here" under the
  heading of the base a flight leaves from or lands on. A base landed on again leaves no trace in a save, so this holds also where
  only one is known. Weak: where there are only saves made by hand in the rooms of a base, credits can come out by chance at another one.
  In a made-up career that was so for 10 of 1,020 trades told as known [M].
- **When a save was made** says more (`MadeOnLeaving`, `MadeOnLanding`). A save at a base without a room was made on leaving if it has the
  game's own title for its automatic save (1628), and on landing if it has a title of the story (32000 to 33399). A base the first save
  was made on leaving, or the second on landing, comes last among the places a trade can have been made at. A trade that ends up there is
  called probable even if the credits come out. A save at a base without a room and with neither title is a third kind
  (`MadeNobodyKnowsWhen`): beside it no place of a trade is certain, unless only one base comes into question. The game is not known to
  make one.
- **The accounts add up:** the credits of all events of a flight are the difference between its two saves. What cannot be told is
  "other income" or "other costs". The page explains the first as usually loot sold along the way, and mission pay the saves do not name.
- **What the saves do not hold:** repairs, the state of the hull, the pay of a mission taken and finished between two saves, and the
  order of things in flight.
- A half-written save is refused and read again later. It has to have the list of closed gates, or, as the game leaves that out where no
  gate is closed, as many `[Group]` sections as the pilot has standings, the last no shorter than the shortest of the others. The last
  line has to be whole. If only its line end is missing, because another program wrote the file, the save is taken.

### The ship's memory

The game has one automatic save and writes over it. So the plugin keeps what each save says in `computer.db`, beside its log.

- **How saves are noticed.** The data thread looks at the save folder every two seconds, also with the window closed. That is a
  listing of names, times and sizes; only a difference opens a file. A save less than a second old is left for the next look. One
  that cannot be read is tried for a minute.
- **What is kept:** each save whole (all of `fl::Snapshot`), and which one it follows. Never the same save twice. Not kept: flights
  and accounts. They depend on the install's names and prices and on rules that are still getting better, so they are worked out
  anew each time.
- **How it is kept small:** a save is stored as the difference to the one before, and at least every 8th whole, so that one damaged
  save takes few others with it. Each has a checksum. What cannot be read back is left out, and the Log counts it.
- **The tables** (`user_version` 1): `save`, with one row for each save and what it follows, and `save_bytes`, with the packed save.
  Later versions add steps to `kSteps` and never change one.
- **One memory for every install.** The column `folder` holds a 32-bit number made from the path of the save folder, so that each install
  is shown its own career, up to the last save of its folder; the path itself is not stored. The column `taken` says when the memory took
  the save in.
- **What it says about itself is not taken on trust.** On opening it is checked that each save can follow the one it is said to
  follow; one that cannot is given its place anew. Rows with a number no row should have (0, below zero, or far too great) are given
  another, and a row that is missing does not keep the rest from being used. A table version that no version has, or a header that lets
  nothing be written, is damage.
- **Safety:** write-ahead log, `synchronous = FULL`. The file is open only while it is in use, for some milliseconds after a save, so
  there is nothing to close when the game exits. The unit tests kill a second program while it writes: nothing it had
  reported as taken in is lost.
- **When it cannot be used** (no rights, disk full, held by another program, a fault), the history is made of the save folder alone,
  the log says so once, and it is tried again every 30 seconds; after a fault, not before the next start. After a fault the file is
  closed, unless the fault was inside SQLite: then it stays open until the game ends. A file from a newer version is left as it is, and
  nothing is remembered.
- **A file that is damaged,** or whose tables or rows are not what this version can use, is renamed to `computer.db.damaged-<date>` and a new
  one begun. Nothing is deleted. The second kind is set aside once in a session at the most. If another program holds the file, it stays.
- **What is no damage:** a part of the file that cannot be read just now, because the disk or another program does not let it. The file
  stays and is tried again. Nor is it the file's fault if statements of the plugin fail on a file that is in order: it stays too.
- **When the reading thread runs out of stack** and its end cannot be put in order, one more time would end the game. So the thread
  closes the file, gives the pages an empty answer where they still wait for one, writes a line to the log and ends. What was known
  stays on the pages. Nothing more is read or remembered until the next start.
- **`remember = off`:** the file is not looked at.
- **Why SQLite after all,** when the plan further down says no: that was about the index of the game's data, which still has no
  database and no cache. The memory is written while the game runs, has to survive a crash of the game, and has to open in later
  versions.

**Budgets**, measured with a made-up career of 5,012 saves and the install's data, in a single run on the development machine
while other work was going on:

| Budget | Measured | |
|---|---|---|
| File under 25 MB | 16.8 MB (5.1 with every 32nd save whole) | Met |
| The whole history within 2 s | 1.49 to 1.60 s, six times one after the other | Met. In nine earlier measurements one was 0.08 s over |
| One new save within 100 ms | 15 ms in the middle, 135 the slowest. By way of the save folder 55 and 63 ms | Met in the middle, which is what the test goes by. Single ones take longer on a busy machine, up to 150 ms so far |
| Memory in use for the history under 40 MB | 28.8 MB, the same after each of the six | Met |

**What the process takes for it is more:** 38.0 MB after the first history, then between 45.7 and 61.0, because the new history is made while
the old one is still there to be drawn from, and Windows takes back only what is free in one piece. For a moment it is up to 84.3 MB. That
would be less if the old and the new history shared their flights.

With 30 real saves the file has 64 KB. Taking them all in and making the history takes 118 ms, and 14 ms from the memory alone. All of this is
on the data thread.

### Other costs

| What | Time | Where |
|---|---|---|
| Reading the rules of standing | 22 ms | Data thread, once |
| Reading the patrols | 160 to 200 ms | Data thread, once |
| Finding the rumours that name contraband | 12 ms | Data thread, once |
| A plan for one faction | 0.24 ms, 0.58 at most; since the last fixes a page takes about a fifth longer | Drawing thread, when another faction is picked or a save is read |
| All runs of the Black Market page | 9.5 to 14 ms with everything shown and nobody flying, 12 to 14 ms with the slowest real save | Drawing thread, when a save is read or the tab first comes up |

The DLL grew from 1.6 to 2.6 MB with SQLite, and is 3.4 MB with everything. It is still one file. Besides `KERNEL32` and
`USER32` it now uses Windows' `SHELL32` (the Documents folder), `WINMM` and `MSACM32` (sounds).

### The window

- **Eight tabs:** Trade Routes, Stations, Items, Map, Reputation, Black Market, Log, and Diagnostics, which is hidden unless
  `diagnostics_tab = 1`.
- **Each tab has a picture,** drawn as lines by the plugin (`ui/tab_icons`), with no icon font and none of the game's art. All names
  are shown while they fit, which they do at 800 x 600 and above. In a narrower bar no tab has its name: the open page's stands to
  the right of the tabs, and each tab shows its own at the pointer. So the tabs stay where they are when another one opens.
- **One line at the top** (`ui/head_line`): the pilot on the left; on the right how much the lists cover and the time of the save, in the
  longest form there is room for. The pointer brings all of it. Two lines before took too much of a small window. For the same
  reason the Log's totals stand beside the names of its two views.
- **An empty list says what is missing,** not only that it is empty: no save, nowhere landed, one base only, or nothing between the bases
  known. Trade Routes finds that out by searching once more with every setting at its widest. Only if that finds something does it
  advise other settings.
- **A station the story has closed** is marked as such on Stations, Items and the Map as well, and a picked route that ends at one says so.
- **Names lead on:** a base or a system to Stations, a good to Items, a faction to Reputation, through `ui::Shared`. They look the
  same on every page, with a faint line under them (`NameLink`, `RowNameLink`, `TextWithNames` in `ui_common`). A name whose page has
  nothing about it has no line. Neither has a row that is only picked where it stands.
- **One route on the Map at a time:** the pick of Trade Routes or a run of Black Market (`Shared::routeOwner`). If the run is no longer
  possible, the pick comes back. If the player takes the run off the map, it does not: the owner is then `Shared::kNobody`, and only
  a press puts something there again. "Clear" on the Map (`ui::ClearTheMap`) lets go of the pick as well. What is picked is kept on disk since 0.6.1: see [below](#what-is-picked-stays-picked).
- **A smallest size:** 548 x 300, times the scale, and never more than the screen has room for. There the bar still has all its pictures and
  the open page's name.
- **In a narrow window** nothing is squeezed until a name or a number breaks. Trade Routes and Reputation leave columns out. The tables of
  Black Market keep a least width and scroll sideways, and its list narrows from 300 to 210, times the scale.
- **After a change of resolution** letters and controls are made anew at the size that goes with the new height, unless `ui_scale` is set. If
  the game's font cannot be read again, the old size stays. Tried in the stand-in only, on plain Direct3D 8 and on copies of the game's
  DxWrapper and ReShade.
- **Counts must not depend on the thread.** Direct3D 8 sets the drawing thread's old floating-point unit to single precision, and a
  `double` that a function returns goes through that unit. The same standing gave 26 steps in the tests and 25 in the window. Products
  and sums on which a count, a price or an order hangs go through `fl::Times` and `fl::Plus` (`fldata/doubles.h`).

### Tests of 0.5.0

Two lists of runs are kept. The **whole** one has 26 window runs and is run once before a release is published. The **short** one has 16
and is run before a build goes into the game for a flight. Both begin with the build and the unit tests, once with the made-up files only
and once with a real install and real saves, and end with the installer's test. The whole one ends with the release's test. The windows
alone are up for about 9 minutes in the short list and about 16 in the whole one. Where nothing else is said, a window run is at
1920 x 1080. What each switch proves is on the page
[For modders and developers](wiki/For-Modders-and-Developers.md#the-overlay-test).

The whole list on December 28, 2026, 08:38 to 09:49, on the code that the archive of 0.5.0 was built from. The second column says which runs are also in the short list:

| Run | In the short list | Result |
|---|---|---|
| Build | yes | 0 warnings |
| Unit tests, fixtures only | yes | 1,150 tests, 257,617 checks, 0 failed, 180 skipped |
| Unit tests with the install and real saves | yes | 1,150 tests, 546,608 checks, 0 failed, 3 skipped |
| native | yes | 520 checks, 0 failed |
| native `-ShowAll` | yes | 423 checks, 0 failed |
| native, the whole game shown (`-DataDir`) | yes | 322 checks, 0 failed |
| native, the game's data and real saves, `-Remember`; two starts | yes | 394 checks, 0 failed |
| game `-Remember`; two starts | yes | 574 checks, 0 failed |
| native `-FirstRun -Brief` | yes | 171 checks, 0 failed |
| native `-SlowData -Remember -Brief`; two starts | no | 231 checks, 0 failed |
| native `-PlainLook -Brief`, the game's font there | no | 170 checks, 0 failed |
| `-Large`, the game's data and real saves | yes | 280 checks, 0 failed |
| `-Large`, the whole game shown | no | 247 checks, 0 failed |
| `-Large`, the made-up install in the game's font | no | 445 checks, 0 failed |
| `-Small` | no | 518 checks, 0 failed |
| `-Small -Brief`, the whole game shown | no | 163 checks, 0 failed |
| native `-Fault` | yes | 46 checks, 0 failed |
| native `-Fault -Throw` | yes | 46 checks, 0 failed |
| native `-Fault -Remember`; two starts | yes | 93 checks, 0 failed |
| native `-SaveFaults` | yes | 50 checks, 0 failed |
| game `-Fault` | yes | 46 checks, 0 failed |
| game `-Fault -OutOfStack drawing` | yes | 50 checks, 0 failed |
| native `-Live read` | yes | 82 checks, 0 failed |
| native `-Live off` (the orders of key presses) | yes | 139 checks, 0 failed |
| native `-Live other` | no | 137 checks, 0 failed |
| native `-Live missing` | no | 37 checks, 0 failed |
| native `-Live fault` | no | 37 checks, 0 failed |
| native `-Live nogame` | no | 39 checks, 0 failed |
| game `-Live read` | no | 82 checks, 0 failed |
| `run-install-test.ps1` | yes | 107 checks, 0 failed |
| `run-release-test.ps1` | no | 48 checks, 0 failed |

The first time all parts of 0.5.0 were together (2026-12-27, 06:22 to 07:23) there were 748 unit tests and 27 window runs, on a screen of
800 x 600, and 29 checks of the installer; 0 failed. The rest came with the findings of three rounds of reviews, and with what the flights
in the game led to.

**How the archive is made.** `make-release.ps1` first packed the DLL that lay in `dist`, if its version was right and no source was newer.
That could be fooled: a DLL from other sources with the same version and a newer date got in, and a newer SQLite or a changed
`CMakeLists.txt` went unnoticed [M]. Dates do not tell what a file was built from. So the script now copies the sources into a new folder
and builds them there from nothing, and packs only that DLL. The price is a few minutes, and that the DLL in the archive is not the one in
`dist`: the linker puts the time of the build into it. That is the only difference: four bytes in each of two places of its header [M].
(The first line of the log names that time, in UTC. It is read from the header as the DLL starts, and it is the linker's and not the
compiler's `__DATE__`, which is only when that one file was last compiled.) So the test of the release compares the two with the times left out. That also catches an old DLL in an archive made in any
other way.

The test first made the archive that it tested, so the one that was uploaded would have been another. Now it can be given the file
(`-Archive`). It is only read.

A run in which the window belongs to a stand-in program says nothing about the game itself. For that there is the next part.

### 0.5.0 in the game (2026-12-27 and 28)

Two flights by the author, in a real career, with `show = visited` and `remember = on`. What is said here was read off the plugin's log and the
ship's memory afterwards.

| | |
|---|---|
| First flight | December 27, 22:48 to 23:38, 50 minutes: 2560 x 1600, fullscreen, through DxWrapper, with ReShade; scale 1.48, text in the game's font, 28 px |
| Data | Index ready in 116 ms, patrols read in 201 ms |
| Window | Opened and closed nine times, and each of the seven pages brought up; 7,513 of 109,854 frames drawn with it open |
| Memory | 21 new saves. Each was noticed within about 1 to 3 s and stored in 13 to 32 ms, and the history followed |
| Faults | None: no clip rectangle refused, no state block failure, one device, released cleanly at the end |
| Frame rate | 33 to 40 a second, with the window open as with it closed. The player calls that the usual pace of that computer. Nothing was measured without the plugin, so this is no promise |
| Automatic saves | On taking off, on arriving in another system, at some points of the story, and just before the game was left while docked. See [references.md](references.md#when-the-game-writes-its-automatic-save) |
| Second flight | December 28, 02:52 to 02:54, with what had been added since: "Clear", the version in the title bar, owners named by missions. A route was picked, shown on the Map and cleared, and so was a run of Black Market. One `Reset`, taken cleanly. No fault |

**Changed after these flights,** and in the game only with 0.6.0, where nobody checked it: prices are cut to whole credits (`fl::TraderPrice`), and what was bought at
the base where a flight ended is named beside its amount in the Log and not counted in it. So is all of
[0.5.1](#corrections-to-050-051-2026-12-28).

Not established, and needed most: the prices beside the trading screen; a bribe, with the price asked and the standing after it; a scan; what a
cloud takes off hull and equipment; that a game ended in space leaves no automatic save, and an ordinary landing none; and a change of
resolution in the game with the window open.

## Corrections to 0.5.0: 0.5.1 (2026-12-28)

0.5.0 was published on December 28. What was found in it after that is put right here. **It was in the game with
[0.6.0](#060-in-the-game-2026-12-29), but nobody has checked it there.**

### Where a ship can land

Some bases on the routes of 0.5.0 cannot be landed at. With everything shown, it took every base with a market for one to trade at. The
routes went to the 15 bases called Asteroid Miner, and to Benford Station and Ithaca Research Station: of the 31 bases where no
ship of a player can land, these 17 trade commodities [M].

Now one part answers the question for every page: `fldata/landing`, by three things in the files. Which these are, which docks a ship may
use, and where in the game's code that was read is in [references.md](references.md#where-a-ship-can-dock).

- **What is not known counts as open.** An archetype that is missing or has no dock at all, a kind of dock the game does not have: neither
  shuts a base. Nor does a system file that cannot be read: what leads to a base can lie in any system, so with one file missing no base is
  shut. So a mod's bases are at worst shown as before. A data file that is read only in part counts as one that cannot be read.
- **Nothing sends the pilot there,** but the base stays listed in Items and Stations, with the reason. A page that left it out would look as if
  it did not know it. In Items such bases come after all others, as their price is of no use. The Map leaves out what nothing leads to, unless
  the pilot is or was there: four of the 16 are more Planet Manhattans.
- **The base the pilot is docked in is within reach,** whatever leads there: Items neither dims it for that nor gives a reason. Stations still has the
  reason under its name, in grey: it is a fact about the place. A
  route or a smuggling run may begin there, and a bribe or a job there is offered. None ends there, and no round trip begins there either: once
  they have left they could not land again. A route picked there stays picked when they have left with the load. It is the same for a station
  the story has closed.
- **In the Log** the number of bases there are to visit is made by the same rule. Before, it had one of its own.
- **It is separate from the story's closed stations.** Those open again.

Routes with a hold of 100 and 12,345 credits, everything shown [M]:

| | Every base taken for open | Now |
|---|---|---|
| Single routes, no pilot | 43,399 | 37,774 |
| Round trips, no pilot | 13,454 | 11,320 |
| The test's made-up pilot, closed gates and hostile bases avoided | 40,567 | 35,175 |

In the first two rows exactly the routes with an end at one of the 31 are gone, and the best route is the same.

Not known: whether the game does turn a player away at a mooring. That was read, not tried. And a plugin that changes the rule while the game
runs is not noticed: `moors.dll` of another author is said to let players use moorings, and with it the 15 would be shut out wrongly.

### The columns of round trips

On a Full HD screen both prices were missing where the bases' names are long, although all eleven columns fit once the names stand without
their systems. The rule left the systems out only if more than the two prices would have to go otherwise. Now they go whenever that saves
a column. The rule as it is now is under [Trade Routes](#trade-routes-the-ships-computer). One state still loses the two prices at
1920 x 1080: a hold of 1,000,000 with 999,999,999 credits, which can only be typed.

### Prices in the log

A save does not say what a thing cost. The log reckons every trade with the prices the files have now, so a mod that changes prices changes
what it says of flights long over. Seen with HD-Diversity 1.2, which made every hull 350 cheaper and gave the scanner and the
tractor beam in it prices of their own [M]: a ship trade that had read "exactly" read "about" after it, and the ledger moved.

- **"Credits in and out" says "about" as well** (`Ledger::Guessed`): before each sum with an estimate in it, or with something that was left
  over beside one. Best runs, Goods traded and the lines of a flight did so already. A flight's line says "exactly" only where the credits of
  the saves on both sides come out.
- **What is built into a ship traded in counts as used equipment:** 0.3 of its price, no longer 0.8 like the hull. Where that was read is in
  [references.md](references.md#what-a-ship-traded-in-brings). A scanner or tractor beam that both ships have is told as sold and paid for
  anew, as the game does it.
- **What that moves:** amounts between "Equipment" and "Other income" in the ledger. A flight's own amount moves only where the ship was
  changed at its end, as that is left out of it (`Flight::boughtToGoOn`).
- **Not built:** keeping the prices of the day in the ship's memory. That needs a new form of the file, which 0.5.0 could not use, and
  helps only from then on.

Not known: whether the 0.3 holds in the game. No save has shown it. (The equipment dealer's screen has since, for four parts: see
[references.md](references.md#what-a-ship-traded-in-brings).) And an "exactly" can come out by chance after a change of prices: for a
made-up trader, with a tenth of all prices changed, 4 of 5,085 did [M].

### Tests of 0.5.1

The lists of runs are those under [Tests of 0.5.0](#tests-of-050).

The whole list on December 29, 2026, 00:28 to 01:18, with every real save cut all the way through (`FLHDE_EVERY_CUT=1`). After it only two comments and the documents were changed. The second column says which runs are also in the short list:

| Run | In the short list | Result |
|---|---|---|
| Build | yes | 0 warnings |
| Unit tests, fixtures only | yes | 1,192 tests, 259,954 checks, 0 failed, 189 skipped |
| Unit tests with the install and real saves | yes | 1,192 tests, 544,614 checks, 0 failed, 3 skipped |
| native | yes | 520 checks, 0 failed |
| native `-ShowAll` | yes | 432 checks, 0 failed |
| native, the whole game shown (`-DataDir`) | yes | 331 checks, 0 failed |
| native, the game's data and real saves, `-Remember`; two starts | yes | 394 checks, 0 failed |
| game `-Remember`; two starts | yes | 574 checks, 0 failed |
| native `-FirstRun -Brief` | yes | 171 checks, 0 failed |
| native `-SlowData -Remember -Brief`; two starts | no | 231 checks, 0 failed |
| native `-PlainLook -Brief`, the game's font there | no | 170 checks, 0 failed |
| `-Large`, the game's data and real saves | yes | 280 checks, 0 failed |
| `-Large`, the whole game shown | no | 256 checks, 0 failed |
| `-Large`, the made-up install in the game's font | no | 445 checks, 0 failed |
| `-Small` | no | 518 checks, 0 failed |
| `-Small -Brief`, the whole game shown | no | 163 checks, 0 failed |
| native `-Fault` | yes | 46 checks, 0 failed |
| native `-Fault -Throw` | yes | 46 checks, 0 failed |
| native `-Fault -Remember`; two starts | yes | 93 checks, 0 failed |
| native `-SaveFaults` | yes | 50 checks, 0 failed |
| game `-Fault` | yes | 46 checks, 0 failed |
| game `-Fault -OutOfStack drawing` | yes | 50 checks, 0 failed |
| native `-Live read` | yes | 82 checks, 0 failed |
| native `-Live off` (the orders of key presses) | yes | 139 checks, 0 failed |
| native `-Live other` | no | 137 checks, 0 failed |
| native `-Live missing` | no | 37 checks, 0 failed |
| native `-Live fault` | no | 37 checks, 0 failed |
| native `-Live nogame` | no | 39 checks, 0 failed |
| game `-Live read` | no | 82 checks, 0 failed |
| `run-install-test.ps1` | yes | 107 checks, 0 failed |
| `run-release-test.ps1` | no | 49 checks, 0 failed |

## A living market and modules: 0.6.0 (2026-12-28)

Two things that hang together in one place only, the page Market. What a player sees of them is in the wiki: [Market](wiki/Market.md) and
[Modules](wiki/Modules.md). This section says how the parts meet.

### From a save to the trader

| Step | Where | On which thread |
|---|---|---|
| What was traded and when: `History::past`. Only with the ship's memory | `plugin/data/memory` | data |
| The model: `fl::WorkOutEconomy(index, past, strength)`, a pure function without state or file. The same past gives the same market | `fldata/economy` | data |
| `tv::data::Economy` for the page, and with `economy = on` the list `PricesToSet()` for the writer | `plugin/data/economy` | data |
| The writer: once a frame, at most 64 prices and none begun after 1 ms, each read back | `plugin/live/economy_writer`, called from `economy_run` | drawing |
| What was set is written down before it is set, and put back by that; needs nothing of the writer | `plugin/live/economy_back` | drawing |
| What came of it, `TellPricesSet()`, and the sentence at the top of the page | `plugin/live/economy_run`, `plugin/ui/market_tab` | drawing |
| Which prices the other pages go by: `GetPricesInForce()`, handed to them as `Frame::asked` | `plugin/data/prices_in_force`, `render/overlay` | drawing |

- **The price of a good never moves at a base that has it for sale.** The game has one price for buying and for selling back. If that price is ever
  higher than it was before, one can buy, wait and sell without flying anywhere, whether the pilot, the base next door or a shortage has moved it. And because a
  game loaded at a base trades at the files' price, any other price there can be earned on by saving and loading. So what moves is what the bases pay that
  only buy a good, and an event is only about a good that some base of the system only buys. What is left to earn is a run that ends in a shortage. The first
  build let such prices move by rules meant to be safe, and two reviewers found the way around them; `tests/test_economy_loops.cpp` now searches for one.
- **Where no ship can land, nothing is offered** (`fldata/landing`, see [Where a ship can land](#where-a-ship-can-land)). A shortage or glut is only about a good that some base
  of the system takes where a ship the game sells can land: else the page would tell of a price nobody can get. The model does not know the pilot's own ship, so that it stays a function of the
  career. Such a base still feels what moves the rest of its system, and what a pilot sells there who got in all the same. No route or smuggling run ends there, whatever it
  pays: the searches leave the base out before they look at a price. Items puts it last. Market does not name it. All of this is by the pilot's own ship, and the base
  they are docked in is never shut.
- **A level that is sold only where no ship can land locks nothing,** like one that nobody sells. The locked page lists no seller the pilot's ship cannot land at, and says so if there is no other.
- **Both ends hold to that.** A market line says twice whether the good is for sale, by its flag and by its stock. In this install's 1,994 commodity lines the two
  agree [M]. Where a mod has them disagree, either is enough (`fl::HasForSale`). The writer asks the same of the line in the running game before it
  sets a price, whatever the list says. Only the list of `test_economy_factor` may set those as well.
- **The living market needs the ship's memory.** The game writes over its automatic save at each take-off. From the save folder alone the trades between two
  such saves are missing, and the career's seed changes when its oldest save is written over, and with it every shortage and glut. So without the memory nothing is worked out,
  shown or set, and the page says why. The seed is made of the pilot's name and the first save of the career that the memory has. The name alone would not do: a second career
  under the same name would go through the same events.
- **A price is made whole in one place,** `fl::MovedPrice` in `fldata/economy`. The page shows that number, the list carries it, and the writer sets exactly it, so none of
  them can be a credit off another. What is no whole credit of a move is left off, up or down. Cutting the price as the game cuts its own would
  make a price of 3 that fell by half a percent into 2.
- **The thread that reads the saves works with the window closed too, if `economy = on`.** Before, it looked for a newer save only while the window was
  open, or when it opened. Then the prices in the game would have stayed those of the last time the player looked.
- **The page says "the game charges these prices" only of a list that was set and read back,** and whose version is that of the market it shows. In all
  other cases it says what the writer waits for, or that it failed.
- **A locked page stops no price.** The model and the writer do not ask which computer is aboard. What a trader charges must not hang on what the
  pilot's computer can show, and it would jump each time one is bought or sold.
- **`test_economy_factor`** takes the place of the list, for a first try in the game. The page then says that a test is on.

### The writer's limits

What the game does was read in the files of HD Edition 0.7.1 [M: read, not run].

- **The base the pilot is docked at is never touched.** Its trader copies the base's prices when the pilot comes in: on docking, and at the end of
  loading a game there. What is changed after that he does not ask. All other bases get their prices at once, and this one when the pilot has left.
- **Nothing is set in a game that has not saved since it was loaded.** The list is that of the newest save, and the game that was loaded may be an older one. With
  the newest one's shortages it would pay more than it should, and loading could be worth more than playing. A list with another version than the one that was
  there when the pilot came is that of a new save. One exception: a game that is left while docked saves as well, and that list can come after the next
  game is loaded. So a list that comes within ten seconds of the end of the last game does not count, then or later. It takes one to three seconds.
  This has two prices, and the page Market and the wiki name both. A save the loaded game itself makes in those seconds does not count either, so its prices come with the
  next one. And a game loaded at a base pays the files' price there, so loading the save just made is a way round every lower price. It never brings more than the
  game does.
- **When a price is put back,** for whatever reason, the first of these that is so decides:
  1. A game with other players, or one that cannot be asked whether it is: everything in that frame. `SinglePlayer()` says no as soon as "Multiplayer" is
     chosen in the main menu, which is before there is a server to choose.
  2. No pilot in the game, which is the main menu or a game being loaded: everything in that frame.
  3. A pilot in a single-player game: 64 a frame, and those of the base they are docked at when they have left it.
- **A jump is not such a moment.** `SystemSwitchOutComplete` in `Server.dll` puts the new system in the place of the old one. In a single-player game the
  system is taken away only when the player leaves the game or loads another one. So the prices stay through a jump, and the save the game makes on arriving
  brings a new list.
- **A load is seen, also one from inside a game.** For that the game lets the pilot out, stops `Server.dll`, unloads it and starts it again. Meanwhile it draws its
  loading screen anew whenever a twentieth of a second has gone by, and each of those frames is one of ours. While something of ours is in the game, every
  frame asks whether the pilot is there. Only a load that takes less than a twentieth of a second would go unseen.
- **The first thing that is not as expected ends it for the session:** one line in the log, and what was set is put back.
- **A base the server does not answer for is left alone and counted.** `GetPrice` and `GetMinInventory` then give a number other than 0 and have looked at
  no table. That does not happen while a game is played in this install: the server makes an object for each base that has a table of goods.
- **After a fault in the plugin's own code** the writer is not run again. `economy_back` is: it has a memory of its own that never grows, asks nothing of the writer, its list
  or the heap, and is guarded by itself. If it faults itself it is tried again, after the third time once a second, and it is never given up: what is wrong in
  flight need not be wrong at the menu. Telling the pages how it stands does need memory. That is guarded apart from it, counts as nothing and is tried again, so
  with no memory left every price still comes back, up to the 4,096 the book holds. What it could not put back it tries once more when a game with
  other players begins. It cannot help if the plugin is no longer called for each frame, or if the game's own function faults each time. Closing the
  game always helps: these prices are nowhere but in its memory.
- `PricesToSet()` can become null in the middle of a game. Then everything is put back by the same rule, and the next list counts as one that was there when the
  pilot came.
- The ledger and the Log estimate a trade with the files' price. With `economy = on` the pilot may have paid another one, and then the trade no longer
  comes out to the credit. The price that was in force could be worked out from the history up to that save, but nothing in a save says whether it was in
  the game then: the setting, the strength, a game that has not saved since it was loaded and a writer that had failed all count.

### Every page goes by what the trader asks

- **One place decides,** `plugin/data/prices_in_force`. After each step of the writer it looks at how far that says it is, and asks it for the prices
  it has read back in the game (`PriceBook::InForce`), not for those it was asked to set. If a list is set whole, but perhaps for the base the pilot is
  docked at, those are the prices in force. They also are if the writer has failed or has no list any more and prices are still to be put back: these are
  the docked pilot's trader's. While a list is on its way, or prices are being put back, what was in force before stays, so no page ever reckons
  with half of one. In every other case, and with `test_economy_factor`, there are none: the pages go by the files. The version goes up only when a
  price is another one. After a fault in the plugin's own code this goes on, guarded by itself, so that no price misses its way back for it.
- **The library does the reckoning.** `fl::AskedPrices` holds the prices that differ from the files', and `fl::PriceNow` answers for any base and good. The search for
  routes, the list of who trades a good and the smuggling runs take it as a parameter, null for the files' prices. `Index::PriceAt` stays what the
  files say, because the model starts from that.
- **When the version changes, a page makes itself anew** at the same place as after a new save. A picked route keeps its load and gets the new prices (`fl::SetPrices`).
  Trade Routes searches on the drawing thread, as it did before: once for a change, which took up to 3 ms in the logs with what a pilot has visited and up to
  50 ms for round trips with `show = all` [M].
- **Prices that could not be put back** are the one case in which the pages differ from a trader. What the game has there is not known then, so the pages
  go by the files, and Market says how many there are.

### Waypoints for the game's own navigation

**Set waypoints** on the Map hands the game the way that is drawn there. What the game does with it is in [references.md](references.md#waypoints-in-the-running-game-the-maps-button);
it came after the flight of 0.6.0.

**Seen on a copy of the game on 2026-12-30** (0.6.0, in a window, no player at the controls), for a route of four jumps that begins in the pilot's system: six points were handed over, the dock
of the base where the cargo is bought, the four jumps and the dock at the end. The game's Nav Map listed them as "Player Waypoint 1" and on, with the line between them, and the display in flight
showed the first with the distance to it. **Clear** emptied the game's list. Set once more and then a game loaded: that gave a frame without a pilot, and the plugin stopped counting them as its own.
**Not seen:** a pilot flying along them; a list begun half-way; one that leads to the buying base first, which was built after that day; the Nav Map's own Best Path asked for before; a mission; a way of
the story; a load from space into space.

- **The list is a pure function** (`fl::FindWaypoints` in `fldata/waypoints`): each jump's own object in the system it is left from, then the dock of the base at the end, all from the
  install's files. A place that is not known makes the button grey. Nothing is guessed and no point is left out, as a gap would send the player past a gate. The jumps are the ones the Map draws, so a
  smuggling run goes by its holes.
- **It begins at the base where the cargo is bought,** unless the pilot is docked there or has that good aboard. For a round trip it is the way out.
- **And it begins in the system the pilot is in.** The game marks the first point only, and only in that point's own system. With the cargo aboard, the jumps behind the pilot are left out. From a system that is not on the way there
  is nothing to begin with, and the button is grey.
- **With the cargo still to be fetched from another system, the way there comes first** (`fl::JumpsThere`): the fewest jumps, by connections the pilot knows and that are open to them, and by gates alone if the
  route was found for who takes nothing else. A closed one is never taken, also where the player lets the route itself go through closed ones. This holds for a pilot in a later system of the
  way as well: they are flown back to where the cargo is. The Map draws that way dashed, and the button says that it leads there first. If there is none the button is grey and says whether it is
  closed, not known, or there by jump holes only. What is aboard is known from the newest save, so the button's text names that.
- **The last point goes in twice.** The game takes the object of the last entry from somewhere else, so a spare one stands there. That leaves 98 of the 99 places.
- **The page only leaves a wish** (`Shared::waypoints`), and `live/waypoints_run` carries it out in the same frame, on the game's thread. The functions are found by name each time, as the game unloads `server.dll` between two games. Every
  call is guarded. A fault, or an answer that is not 0, switches the button off for the session with one line in the log.
- **The game is asked first whether it would take them:** single player, a pilot, no mission. It is asked four times a second while the button is on the screen with a way on the map, and otherwise not at all. While a list of ours is in the game
  it is asked in every frame. A load, the main menu or a mission empties the list without telling, and what the player sets after that must not be emptied by **Clear**. A load is told by a frame without a pilot, or by the pilot being
  where nobody flies to in one frame: at another base, or in another system from or at a base. A load from space into space that leaves no frame without a pilot would be missed. A newer save says nothing about it, as the
  game makes one at every take-off and after every jump.
- **The list cannot be read back.** So the page says how many points were handed over, not how many are left. Points the player adds to ours go with **Clear**, and the button says so.
- **They belong to the way they were set for** (`Shared::waypointsOf`). **Clear** on the Map takes them out whatever that was. **Clear** in Trade Routes does so only for a route of its own, and
  **Remove from map** in Black Market only for a run: letting go of a route must not take away the way of the run that is flown. None of the three touches a list that this button did not set.
  All of it is in one place, `TakeWaypointsOut` and `FollowWaypointsNote` in `ui_common`, and the page the button was pressed on says what came of it.
- **A way the story is about to show** is known from the newest save only (`fl::StoryPathWaiting`). It makes the button grey, as the game would drop that way without a word.

### Tests of 0.6.1

The whole list on December 31, 2026, 09:07 to 09:56, on the tree as released, with every real save cut all the way through (`FLHDE_EVERY_CUT=1`): build 0 warnings;
1,467 unit tests, 0 failed (410,568 checks on fixtures only, 698,845 with the install and real saves); 31 window runs, 0 failed, among them `-Stack native` with 563 checks,
`-Stack game -GameDir <install> -Remember` with 617 and `-Fault -OutOfStack keys` with 53; install test 107 checks; release test 69; the archive itself 33. The install the runs read has the modules
pack in it since that day, so runs with its data set `modules = all`. In the game, on a copy of it, only the typing was tried: see the version history.

### Tests of 0.6.0

`tests/test_economy_joined.cpp` goes the whole way in one program: made-up saves, the model, the writer against stand-ins for `common.dll` and
`Server.dll`, and the pages. `scripts\run-host-test.ps1 -Stack native -Live economy` does it again in the stand-in for the game, with the plugin's own threads, and
`-Live failing` with a game whose function for setting a price fails on the way. `tests/test_prices_in_force.cpp` has the place that decides and each page with both kinds of prices.
What the stand-ins do is our own reading of the game's code. What the game itself has borne out of it is in the next two parts.

The whole list on December 30, 2026, 16:12 to 16:57, on the tree as released, with every real save cut all the way through (`FLHDE_EVERY_CUT=1`). The runs are named as `scripts\run-host-test.ps1` takes them.

| Run | Result |
|---|---|
| Build | 0 warnings |
| Unit tests, fixtures only | 1,415 tests, 399,822 checks, 0 failed, 196 skipped |
| Unit tests with the install and real saves | 1,415 tests, 685,689 checks, 0 failed, 4 skipped |
| `-Stack native` | 524 checks, 0 failed |
| `-Stack native -Fault` | 46 checks, 0 failed |
| `-Stack native -Live read` | 82 checks, 0 failed |
| `-Stack native -DataDir <install> -SaveDir <saves> -Remember`; two starts | 385 checks, 0 failed |
| `-Stack game -GameDir <install> -Remember`; two starts | 577 checks, 0 failed |
| `-Stack native -DataDir <install>` | 335 checks, 0 failed |
| `-Stack native -ShowAll` | 436 checks, 0 failed |
| `-Stack native -GameDir <install> -DataDir <install> -SaveDir <saves> -Large` | 271 checks, 0 failed |
| `-Stack native -FirstRun -Brief` | 173 checks, 0 failed |
| `-Stack native -Live off` | 139 checks, 0 failed |
| `-Stack native -Fault -Throw` | 46 checks, 0 failed |
| `-Stack native -Fault -Remember`; two starts | 93 checks, 0 failed |
| `-Stack native -SaveFaults` | 50 checks, 0 failed |
| `-Stack game -GameDir <install> -Fault` | 46 checks, 0 failed |
| `-Stack game -GameDir <install> -Fault -OutOfStack drawing` | 50 checks, 0 failed |
| `-Stack native -Live economy` | 85 checks, 0 failed |
| `-Stack native -Locked` | 53 checks, 0 failed |
| `-Stack native -Live waypoints`; two starts | 145 checks, 0 failed |
| `-Stack native -GameDir <install> -DataDir <install> -Large` | 259 checks, 0 failed |
| `-Stack native -GameDir <install> -Large` | 448 checks, 0 failed |
| `-Stack native -Small` | 522 checks, 0 failed |
| `-Stack native -Small -DataDir <install> -Brief` | 165 checks, 0 failed |
| `-Stack native -SlowData -Remember -Brief`; two starts | 233 checks, 0 failed |
| `-Stack native -GameDir <install> -PlainLook -Brief` | 172 checks, 0 failed |
| `-Stack native -Live missing` | 37 checks, 0 failed |
| `-Stack native -Live fault` | 37 checks, 0 failed |
| `-Stack native -Live nogame` | 39 checks, 0 failed |
| `-Stack native -Live other` | 137 checks, 0 failed |
| `-Stack game -GameDir <install> -Live read` | 82 checks, 0 failed |
| Install test | 107 checks, 0 failed |
| Release test, both archives | 69 checks, 0 failed |

The save folder, the installed DLL and the plugin's own folder were the same before and after.

### 0.6.0 in the game (2026-12-29)

One flight by the author with the settings it ships with, and one short start on a copy of the game. What is said here was read off the plugin's
log afterwards.

| | |
|---|---|
| The flight | 10:00 to 10:31, in a real career: 2560 x 1600, fullscreen, through DxWrapper, with ReShade; `economy = preview`, no module pack |
| Window | Opened and closed four times, and each of the eight pages brought up; 5,959 of 26,458 frames drawn with it open |
| Living market | Worked out in 0.3 ms: 8 events, and 15 prices that are not those of the files, 1 of them moved by the pilot's own trades |
| Memory | 4 new saves. The three made in the flight were stored in 14 to 23 ms, and none of the 44 save games was unreadable |
| Faults | None: three `Reset`s, taken cleanly, one device, released cleanly at the end |
| On a copy | 10:34 to 10:40, with `economy = on` and `test_economy_factor = 1.25`, which makes every trade good a quarter dearer |
| Prices set there | 1,893 while the pilot was docked, and the 17 of that base after take-off; each read back. 50 were right already, 34 were left alone. No frame took longer than 0.11 ms for it |
| Prices put back | All 1,910, each of the three times when no pilot was in the game any more. The last 1,893 went with the game, which was closed 15 seconds after they were set. Nothing was set at the main menu or in the list of servers |

**Not seen in either:** a trader asking a price that was set, as the pilot did not land again while they were in force; the living market's own
prices in the game; TradeView's pages with `economy = on`. The levels of the ship's computer came later: see the next part. So did **Set waypoints**: what a copy of the game showed of it
is [with the button](#waypoints-for-the-games-own-navigation).

### On a copy of the game (2026-12-30)

The levels of the ship's computer and the living market's own prices, on a copy with a save folder of its own (`save_in_directory = true`), in a window with a picture of 2560 x 1600. No
player sat at it. The agent that puts TradeView together started the game, steered it with simulated keys and mouse movements, and read its pictures and the plugin's log.

| | |
|---|---|
| The dealer | Planet Manhattan's list of internal equipment has all six levels, below the tractor beam, with the names, texts and prices of the pack: 500, 1,150, 1,845, 3,054, 4,916, 7,475 |
| A page that is off | Trade Routes named the Mk2, its price and its text, and Planet Manhattan as the place to buy it |
| Buying | The Mk1 was fitted. The Mk2 after it cost its whole 1,150 and went into the hold; the Mk1 stayed fitted. The dealer does not exchange |
| In the save | `equip = 2635534791, , 1` and `cargo = 3172429255, 1, , , 0` |
| After take-off | The log says "aboard: Mk1, Mk2". Log and Trade Routes were on, the other four off |
| Removal | `Remove modules.bat` took both out of the save. It could be loaded, with ship and credits as they were, and no page was off. What the levels had cost is not given back |
| Living prices | Another career, loaded at a base, with `economy = on` and `economy_strength = 2.0`. Nothing was set until the game had saved at take-off. Three seconds after that save 14 prices were set and read back, in one frame and in 0.05 ms, and the pages reckoned with them. Trade Routes was looked at, and said that prices have moved |
| Put back | All 14, as soon as the next game was loaded, not quite seven minutes later |
| Whose pilot | After the other career was loaded the window went on showing the pilot of the newest save file, until the game saved at take-off. That file was the automatic save of the game just left: it had been docked, and leaving a base by loading another game makes one |
| Faults | None |

**Not seen:** the Mk3 to the Mk6 bought; what the dealer pays for an old level; the computer beside armor of HD-Diversity that is fitted; what damage and jettison do to it; a move to a new
ship. And still a trader asking a price that was set, as nobody landed while they were in force. Stations, Items, Black Market and Market were not looked at with them.

### One computer in six levels

At first the pack had six separate modules, each for a page of its own, and they were armor that adds nothing to the hull. The game fits one item of a class of
internal equipment at a time, so with six of them aboard five lay in the hold, and real armor drove out the sixth. Tried on a copy of the game that worked, and it
was not what a computer with upgrades should feel like. Fitting all six would have meant changing how the dealer works in the running game. So there is one computer now:

- **The highest level aboard decides,** fitted or in the hold (`fl::FindModules`). Every page up to it is on. The dealer takes nothing in exchange: the new one goes into the
  hold while the old one stays fitted. That makes no difference here, and neither does a level that lies in the hold forgotten.
- **A page is off only if the very level that adds it is for sale.** With a pack that has lost a level, that level's page is on, and the others are as they should be.
- **It is a repair droid that repairs nothing.** Neither the game's data nor HD-Diversity's has another item of that class [M], so it drives out nothing and nothing
  drives it out.
- **The prices** are such that a step costs what the separate module cost, if the old one is sold: a dealer pays 0.3 of the price, in whole credits. So the whole ladder comes to
  15,500, and the Mk6 bought at once to 7,475. That stays as it is: whoever saves up for the Mk6 has no page until then.
- **The six modules of before** were never published. `Remove modules.bat` still takes them out of a save, and `Install modules.bat` does not write over them: its files
  have the same names, and a save that names what the game no longer has may not load.

### The module pack as a download

`make-release.ps1` packs it beside TradeView, as `TradeView-modules-<version>.zip`: both archives are made or neither. It has a built file in it, `TVModules.dll`, with
the names and descriptions of the modules and no code. What proves that it is what its source makes: `pack\make_pack.py --check` builds it from the texts in
that script once more and compares it byte for byte. The linker's `/BREPRO` keeps the time out of it. With other versions of `rc.exe` or `link.exe` the bytes could
differ. Then the check fails and the pack has to be made again, which is the right way round.

## What is aboard, and what stays picked: 0.6.1 (2026-12-30)

From a player's evening with 0.6.0: they loaded a game after a restart, with a load aboard that they had bought for a route. The route was gone, and
Trade Routes had nothing to say about that load, because it lists only what can be bought.

### What is in the hold

- **`fl::SellTheHold`** (`fldata/holdsales`) works it out: for every commodity aboard, each base that has it on its list, from the pilot's system. A base counts by the
  rules the routes go by: known, a ship can land, not closed by the story, not hostile, and the jumps under the page's settings. Only commodities
  with a volume count. Equipment is for the ship, and the levels of the ship's computer are equipment.
- **On the page it stands above the list,** at most four lines high, and only if something is aboard. "All" puts the list of buyers in the place of the routes, so
  there are never three tables at once.
- **A load that is picked is a route without a buying base** (`Leg::buyBase` is -1, `Shared::routeFromHere` is the system it begins in). So the strip, the scans on the way,
  the Map and the waypoints are the ones the routes have. With every newer save the way begins where the pilot is by then, and the units are what is aboard.
  Once nothing of it is aboard, or the base no longer takes it, the pick is let go of.
- **What was paid** is said only if the ledger knows it for all that is aboard (`fl::PaidForLoad`, `GoodRecord::heldFree`), and then with "about". Otherwise the strip says that
  it is not known. The block itself has no profit in it.

### What is picked stays picked

- **The file** is `picked-route.txt` beside the log (`data/kept_pick`): a few lines of text with the nicknames of the good and the bases, never the numbers of an index,
  which are others after a mod has been installed. It is written to `picked-route.txt.new` first and then put in place. It is there only while something is picked.
- **What is kept is what owns the Map** (`Shared::routeOwner`): the pick of Trade Routes, or a run of Black Market with its way. If the player has emptied the Map, nothing is.
- **The data thread reads and writes it,** each time through `Guarded`. The drawing thread compares what is picked with what it has handed over last, once a frame
  (`ui/kept_route`), and hands over a finished value. A file that cannot be read or written is one line in the log and no more.
- **It is picked again once,** in the first frame with an index and a save, by the rules that decide whether a pick stays (`StillOne`, `sm::FindRun`). If those say no, or
  its page is off for want of a level of the ship's computer, it is let go of, with one line in the log, and the file is deleted.
- **It belongs to a pilot, by the name in the save.** With another name the file stays as it is and waits, until that pilot's save is the newest or
  something else is picked. A name is all there is to go by: a save has no number of its career, and most single-player pilots are called Trent. Between two careers of the same name the
  known places decide.
- **Waypoints are not set again.** They are the game's, and only a press sets them.

### A pilot on a server

A player reported from a server that the window says "No save game was found". True, and no help: that pilot is never saved here. Worse is the case nobody reported. With a single-player save on
the disk the window shows its pilot on a server too, with credits, hold and standings that look current.

- **Whether it is a multiplayer game is asked of the game** (`live/multiplayer`): `SinglePlayer()` in `common.dll`, found by its name, guarded, on the drawing thread. It reads one byte. The game's exe is linked against that DLL, so it is
  there on a server as well, which is not known of `Server.dll`. It is asked four times a second while the window is open, and not at all while it is closed. One line in the log says when the answer changes.
- **"No" and "not known" are the same to the window.** So the words without a save name both reasons, a game that has not saved yet and a server, and hold either way. With "yes" they say it outright, and nobody is told to save.
- **With a save the line at the top turns amber** and begins with "Multiplayer game, but this is your single-player pilot". The pages go on showing that pilot. Emptying them was considered and left: a player may want to look something up
  in their own career, and what `show = visited` lists is still right about the places.
- **The button for waypoints** looks for a pilot in `Server.dll` and would say "No pilot is in the game." where that is not loaded. In a multiplayer game it says "Only in a single-player game."
- **Not done:** reading the pilot on the server. The functions the plugin knows ask the server's side of a single-player game, in the same process. What the client knows of its own pilot was not looked into.
- **Tested** in `tests/test_multiplayer.cpp` and `tests/test_fit.cpp`, against a stand-in for `common.dll`. On a copy of the game the plugin's log had "not a single-player game" in the list of servers, on 2026-12-29, by the same function. **On a real server
  none of it has been seen.**

### Keys the game takes for itself

A player's report from 0.6.0: a name typed into a search box is hard to correct, and Backspace does nothing. Their log showed letters missing too: "engine" came out as
"egie".

- **The cause, read in `Freelancer.exe`:** every message loop shows a key message to the game's own key handler first. If the game makes use of the key, the message is neither turned into a
  character nor passed to the window. So the plugin never hears of that press, **and the game acts on it, with our window open or not.** Backspace folds the panels in flight, N
  shows the last objective. The evidence is in `references.md`, under "Keys and the game's message loop".
- **The cure (`hooks/text_keys`, `input::FeedKeys`):** while a text box of ours has the keyboard, the thread's own table of keys (`GetKeyboardState`) is looked at once a frame. A key that
  is down there without a message having said so is handed to Dear ImGui's backend, with the character it types. This gives the box its keys, but the game acts on them too.
- **Why that table and not `GetAsyncKeyState`:** Windows writes into it as the loop takes the message out of the queue. By the time a frame is drawn, a press it shows has had its message
  or never will, so nothing has to be waited for. It also knows nothing of keys pressed in other programs. It needs frames and messages on one thread, as they are here;
  otherwise nothing is done.
- **Once each.** `TextKeys` keeps, for every key, whether a message or the table told of the press. A message that comes late does not count again. A Backspace character without its key
  counts as a press. A key held while the box loses the keyboard is let go of for Dear ImGui, as its release may never come.
- **The log counts them,** once at each closing of the window: `measure (closed): keys for a text box: ...`, those by message and those without.
- **What it does not do:** two such keys that go down within one frame arrive in the order of their numbers, not of the presses. If the game keeps both ends of a tap shorter than a frame, that tap is lost.
  A held letter that the game keeps is typed once and not repeated.
- **What is typed into a box is kept from the game (`MessageTaken`, `KeepFromTheLoop` in `hooks/input_hook.cpp`).** The player allowed a hook for it on 2026-12-31: one `WH_GETMESSAGE` hook,
  on the thread of the game's window alone. Windows calls it with each message that thread is about to be given. A key message for a box of ours goes to Dear ImGui from there, by the same
  code as from the window procedure, and the game's loop is given an empty message (`WM_NULL`) in its place. The loop peeks at the queue without taking anything (`PM_NOREMOVE`) and then takes the
  message; the hook acts on the second only. `TranslateMessage` is called in the loop's stead, so the layout and its accents work as ever.
  - **When it is there:** it is set the first time a text box has the keyboard, and stays, because setting and removing it at each change would leave gaps. While no box has the keyboard, it passes
    everything on untouched, but for the rest of a press that was typed into a box. It is removed when the overlay switches itself off after a fault and when the game lets go of its device.
  - **If Windows refuses it,** one line in the log says so, and the table of keys gives the box its keys, as above.
  - **What is kept:** presses, repeats, characters and releases of keys typed while a box has the keyboard. A press that was kept is kept to its end, also when the box is left or the window closes
    before the key is let go. One the game saw go down is let go for it, whoever has the keyboard by then. Not the hotkey, not Alt with a key, no mouse.
  - **One exception, for the strafing keys:** when the game is told that one of them was let go, it asks Windows whether another is down, and strafes on that way until it is told of the end
    of that one. A typed D would be such a key. So if the game is told of the end of one key while another is down in a box, it is told of the end of that one too. By the code, a release
    without a press only makes it ask again.
  - **Other listeners** in the same row of hooks are called first and hear what they always have. What looks at the message after the loop has it, as ReShade does, sees an empty one: its
    Home key does nothing while you type.
  - **What it cannot do:** the state of Shift, Ctrl and Alt stays Windows' own, and the game reads it. Keys count as typed from the frame after the click into the box.
- **The log says how many** at the end of the same line: `; kept from the game N`.
- **A cross at the end of the three boxes for a name** (`FilterBox`) empties them and leaves the keyboard in the box.
- **Tested** in `tests/test_text_keys.cpp`, and in the window test, whose loop peeks, takes and looks as the game's does and writes down every key it is shown. The plugin without the table fails eight
  of those checks, the one without the hook ten others. One run (`-Fault -OutOfStack keys`) lets the stack run out inside the hook. Tried on a copy of the game on 2026-12-31: see [below](#on-a-copy-of-the-game-2026-12-31).

### On a copy of the game (2026-12-31)

A copy of the install that keeps its saves to itself, with 0.6.1 and the module pack, steered from outside by keys and mouse. Each test began with a save of its own.

| What | What was seen |
|---|---|
| Typing | "engine" arrives whole, Backspace takes letters away and the HUD stays; a strafing or an afterburner key held over the opening is let go of; a trader's quantity stays as it was. After Alt+Tab the box has to be clicked again |
| In the hold | 10 x H-Fuel: the best buyer, what it brings, all 25 buyers, the way on the Map. "Where to sell it" on Items leads there |
| The kept pick | There again after the game was ended and started; gone for good after "Clear" |
| Waypoints | Kyushu to Shinkaku Station: two handed over. After the jump the game went on to the second one by itself; after the landing its list was empty |
| Prices of the files | Eight goods at Planet Kyushu and Water at Shinkaku Station: the trading screen has what the pages have, to the credit. 35 x Water at 75 brought 2,625 |
| `economy = on`, strength 2.0 | 14 prices set after take-off. None of them was in the system flown in, and the eight of the base landed at again were as before |
| `test_economy_factor = 1.25` | While docked, the 12 prices of that base wait; they are set at take-off. After the next landing the trader asked 217, 430, 62, 187, 518, 6, 298 and 18 where the files give 174, 344, 50, 150, 415, 5, 239 and 15. One Water was charged at 18. The game's "Best Known Price" went by the new prices |
| The computer | The Mk3 is fitted; the Mk6 bought after it goes into the hold and adds the rest. The dealer takes the Mk3 back at its full price in the same visit |
| Faults | None |

**Not seen:** a landing where the living market has a shortage or a glut; waypoints over more than one jump, or with a mission; what a dealer pays for a computer on a later visit; anything on a server.

### Two files to start with a double click: 0.6.2 (2026-12-31)

A player pasted the line of the instructions without its first word, `powershell`, and got an error that says nothing to a player. `docs/release/Install TradeView.bat` and
`Remove TradeView.bat` start `scripts/install.ps1` with the same switches as the line. The script asks for the folder if it is left out, and says in one line why it stops. It compares files
byte by byte itself: started from PowerShell 7 by way of `cmd`, Windows PowerShell does not find `Get-FileHash`. `.gitattributes` keeps both files with Windows' line ends, which `cmd` needs.

Tested on December 31, 2026: build 0 warnings; 1,467 unit tests on fixtures, 0 failed (410,598 checks); install test 125 checks; release test 74, with 617 checks in the window among them. The rest of the
list was not run again, as nothing in the DLL changed but its version.

### A window that could not be clicked: 0.6.3 (2026-12-31)

Issue 1 on GitHub: at 7680 x 1440 the window opens with F11 and nothing in it can be clicked. In the stand-in at that size every tab and every page could be clicked, so the resolution
alone does not explain it. What the reporter's log says is not known yet. Two faults were found that look exactly like the report:

| Fault | How it was seen | Now |
|---|---|---|
| The fallback was deaf. It took the pointer from window messages, and Freelancer's window gets next to none: 0 to 4 `WM_MOUSEMOVE` in a whole session, windowed or fullscreen. Why is not settled. No test had ever used it | On a copy of the game with `mouse = window`: two clicks on tabs, nothing happened. With `auto` the same two clicks brought the tabs up | Once a frame `GetCursorPos` and `GetAsyncKeyState` are asked, only while the game's window is in front. The place is scaled from the window to the picture. `src/plugin/hooks/watched_buttons.h` decides which presses are clicks: not one that was down as the window opened or as the game came to the front, but also one shorter than a frame |
| The fallback was used where it need not be. The device table had to lie in the module that `GetModuleHandle("dinput8.dll")` gives. With another `dinput8.dll` in the game's folder that is the other one, while the devices, and so the table, are those of Windows' own | On the copy, with a small DLL that only hands on `DirectInput8Create`: 0.6.1 left the table alone and a click did nothing | The table may lie in any loaded module of that file name. A device wrapped by another program is still left alone, and then the fallback is used |

In the fallback the game keeps receiving the mouse. The wheel can only come by message, so in the real game it probably does nothing in the window. Not tried in the game: the fallback in exclusive
fullscreen, with more than one screen, or with a real mod's `dinput8.dll`.

Tested on December 31, 2026: build 0 warnings; 1,471 unit tests, 0 failed (410,713 checks on fixtures, 698,693 with the install and saves); 24 window runs, 0 failed, among them the two new ones,
`-Mouse window` (48 checks) and `-Mouse loader` (33), which failed 10 and 4 checks before the repair; install test 125 checks.

## Intent

*From here on this is the plan of the first day, kept because it gives the reasons. What was built since is above.*

An in-game window that answers "what should I haul, from where to where" and "who sells X"
without alt-tabbing to a website. Read-only: it shows what the installed data files say.

- **Goals:** trade-route finder (jumps, cargo, credits, round trips), station browser, item search.
- **Non-goals (MVP):** live player state (credits, cargo, reputation, current system are typed in,
  not read from memory); pausing the game; multiplayer server economies.
- **Anti-goals:** replacing `d3d8.dll`/`d3d9.dll`; breaking alt-tab or resolution change;
  anything that stops DxWrapper or ReShade from working; editing FLHDE files beyond the one
  `dacom.ini` line added at install time, with the player's consent.

## Approaches considered

| Approach | Verdict |
|---|---|
| **A. Overlay drawn through the game's own `IDirect3DDevice8`**, hooks only at the game↔`d3d8.dll` boundary | **Chosen.** Works the same whichever wrapper sits below; touches nothing ReShade or DxWrapper own. |
| B. ReShade add-on (ReShade already ships ImGui) | Rejected: ReShade is optional in FLHDE, and under dgVoodoo it is a different build (`dxgi.dll`). |
| C. Hook the real D3D9 device under DxWrapper and use the official `imgui_impl_dx9` | Rejected: needs DxWrapper internals, dead under dgVoodoo/legacy, and shares hook targets with ReShade. |
| D. Build the UI from Freelancer's native controls, or as a FLUF module | Rejected for MVP: needs many fixed offsets; FLUF is pre-release, AGPL-3.0, and not part of FLHDE. |

---

## 1. Plugin loading

**How FLHDE loads client DLLs [V]**

- `EXE\dacom.ini` → `[Libraries]`. Each line is a DLL that DACOM loads in order at startup; text
  after the name is passed as arguments (`TurretZoom.dll inverse max=1000 …`, `Zone.dll upper`).
  FLHDE's list currently ends with `VersionText.dll`.
- `jflp.dll`, `flplusplus.dll` and `FLSharp.dll` are ordinary `[Libraries]` entries.
  `flplusplus.ini` and `FLSharp.ini` are feature settings only — neither loads other plugins.
- Not usable: `freelancer.ini [Initial SP DLLs]` (re-run on every game load),
  DxWrapper's ASI loader (`[Plugins] LoadPlugins = 0`), `EXE\plugins\` (FLHook server plugins).

**Entry point and lifecycle [V]** — identical in VersionText, DelayDisplay, VC6-FL-Plugin, flplusplus:

```cpp
BOOL WINAPI DllMain(HINSTANCE hinstDLL, DWORD fdwReason, LPVOID)
{
    if (fdwReason == DLL_PROCESS_ATTACH) { DisableThreadLibraryCalls(hinstDLL); Init(); }
    return TRUE;
}
```

No exports, no DACOM registration, nothing on detach. `Init()` only installs hooks.

**Our rules**

- `Init()` runs under the loader lock: read `TradeView.ini`, open the log, redirect `RP8.dll`'s
  import of `Direct3DCreate8`, return. ImGui, fonts, DirectInput and data indexing start on the
  first rendered frame. `DisableThreadLibraryCalls` is not called (static CRT), and the DLL pins
  itself so it can never be unloaded while its hooks are in place.
- Exit immediately unless the host module is `Freelancer.exe` (`dacomsrv.ini` shows FLServer
  loads some of the same DLLs).
- Install = copy `TradeView.dll` + `TradeView.ini` to `EXE\`, add `TradeView.dll` on its own line
  directly after `VersionText.dll` in `[Libraries]`. On the real install that is not the end of the
  section: a comment and `@include FL_DevOnlyLibs.ini` follow [M], and whether a line placed after
  the `@include` is still read is [U]. `RP8.dll` (and with it `d3d8.dll`) is already loaded by
  then: it is line 13, `VersionText.dll` line 51 [M]. If `RP8.dll` were missing the plugin logs
  one line and stays off.

**Target and build**

- **Win32 / x86 only.** FLHDE plugins address `Freelancer.exe` v1.1 by absolute VA (base
  `0x400000`); FLHDE pins that exe and flplusplus checks for v1.1 at load. [V]
- Existing toolchains [V]: small plugins use VC6 `nmake` with `/MD` (the game's own `msvcrt.dll`)
  or `/MT`; flplusplus uses CMake ≥ 3.13 with MSVC or mingw-w64 i686 `-static`.
- **Ours:** Dear ImGui needs C++11, so VC6 is out. CMake + MSVC v143, `-A Win32`,
  **static CRT** (`/MT`). One self-contained DLL; no VC redist dependency (the FLHDE installer
  bundles `VC_redist.x86.exe`, but we should not rely on it); friendlier under Wine.
- Consequence: never pass CRT/STL objects to or from Freelancer's DLLs (VC6 STL). The MVP only
  uses Win32 and COM, so this does not arise. It becomes a real constraint if a later phase
  reads live player state.

---

## 2. Graphics hook compatibility

**What the game is given**

- `dacom.ini [System] DirectX8` → `RP8.dll` ("implements IID_IRenderPipeline … under dx8") calls
  `Direct3DCreate8` in `EXE\d3d8.dll` and holds `IDirect3D8` / `IDirect3DDevice8` with its implicit
  swap chain. **The game-facing API is Direct3D 8 in every FLHDE configuration.** [V config;
  confirm the import with `dumpbin /imports rp8.dll` in step 1]
- The installer renames one of four files to `EXE\d3d8.dll` (`mod_options.iss:749-775`) [V]:

| Installer choice | `EXE\d3d8.dll` | Real API below | Optional ReShade |
|---|---|---|---|
| DxWrapper | `d3d8_dxwrapper.dll` stub → `dxwrapper.dll`, `D3d8to9 = 1` | Direct3D 9 | `ReShade32.dll` → `d3d9.dll` |
| dgVoodoo (new or old build, by GPU) | dgVoodoo `d3d8.dll` | Direct3D 11 | `ReShade32.dll` → `dxgi.dll` |
| Legacy | `d3d8_legacy.dll` (not examined) | — | none |

- Under DxWrapper the stack is: game → d3d8to9 wrapper objects in `dxwrapper.dll` → D3D9 device
  created through `d3d9.dll` (ReShade if installed, else system). ReShade is *below* DxWrapper.
- Relevant `dxwrapper.ini` values: `EnableD3d9Wrapper = 0`, `EnableDinput8Wrapper = 0`,
  `Dinputto8 = 0`, `EnableWindowMode = 0`, `LoadPlugins = 0`, `AntiAliasing`/`AnisotropicFiltering`
  set by the installer. [V]

**Rule: hook only what the game calls, never anything below it.** No patch in `d3d9.dll`,
`dxgi.dll`, or anything ReShade hooks. All hook addresses are read from live objects, none hard-coded.

**Hook chain** (as built; the original plan used MinHook, see "Step 1 as built" for why not)

1. `Init()`: redirect `RP8.dll`'s import slot for `d3d8.dll!Direct3DCreate8` to our function. No
   byte of code changes anywhere. `RP8.dll` is the only module that imports `d3d8.dll` [M].
2. In that function: call through, then return our own `IDirect3D8` pass-through object wrapped
   around the real one. Its **`CreateDevice`** is where step 3 happens; its other methods
   forward unchanged.
3. In `CreateDevice`: call through; on success store the real device, the window handle and the
   present parameters, and hand the game our `IDirect3DDevice8` pass-through object. Its
   **`Reset`**, **`Present`** and **`Release`** give the overlay its turn; the other methods
   forward unchanged.
4. If either object cannot be created: log one line, hand the game the real object, leave the
   overlay off, game unaffected.

Do **not** replace the fallback with a private copy of a method table ("shadow vtable"): that is
what crashed under Windows' compatibility layer [M].

**Drawing: in `Present`, not `EndScene`.** Our hook does `BeginScene` → ImGui draw → `EndScene` →
original `Present`. `Present` happens exactly once per frame; Freelancer may issue several
`BeginScene`/`EndScene` pairs per frame [U], and `EndScene` (slot 35) would need a once-per-frame guard.

**`Reset` (alt-tab, resolution change).** Before the original call, release every
`D3DPOOL_DEFAULT` object we own (dynamic vertex/index buffers, state blocks) — otherwise `Reset`
fails and the game cannot recover. Afterwards recreate lazily and update the display size from the
new present parameters. The font texture lives in `D3DPOOL_MANAGED` and survives. Skip drawing
while `TestCooperativeLevel() != D3D_OK`. If `CreateDevice` runs again, tear the renderer down and
re-initialise on the new device.

**Renderer.** Dear ImGui has no official Direct3D 8 backend.

- Platform side: official `imgui_impl_win32` (keyboard, text, timing).
- Renderer side: our own `imgui_impl_dx8.cpp`, about 450 lines modelled on the MIT
  `imgui_impl_dx9.cpp`: fixed-function pipeline, `XYZ|DIFFUSE|TEX1` vertices, dynamic buffers,
  state block captured before and applied after, plus explicit save/restore of what a state block
  misses under d3d8to9 (see "Step 1 as built").
- **D3D8 has no scissor test.** Clip rectangles are emulated by setting the viewport to each
  command's clip rect and shifting the projection. Validated on plain Direct3D 8 and on d3d8to9 [M].
  Stencil masks (FLUF's way) were not needed.
- FLUF's backend is AGPL-3.0: reference only, do not copy.
- FLUF documents ImGui as working with d3d8to9 and unsupported on native DX8, so the **Legacy**
  option is at risk and must fail soft. (Our renderer does work on Windows 11's plain Direct3D 8
  in the off-game test [M]; `d3d8_legacy.dll` itself is still untested.)
- Headers: the Windows SDK ships no Direct3D 8 headers [M], so `third_party/d3d8/` holds d3d8to9's
  `d3d8.hpp` and `d3d8types.hpp`. No import library needed — we never call a `d3d8.dll` export
  ourselves. (The test host does, and builds a throwaway import library for it.)

**ReShade interaction.** ReShade hooks `Present` on the D3D9/DXGI device below us; our pixels are
already in the back buffer. Its effects (FLHDE preset: sharpen, bloom, tonemap) apply to our window
as they do to the game HUD; its own overlay (`KeyOverlay=36`, Home) draws above ours. No hook is
shared, so there is no ordering problem. DxWrapper's forced MSAA applies to the same back buffer [I].

### Input

**Facts**

- **Mouse is DirectInput 8** [V]: FLSharp names the device at `*(IDirectInputDevice8**)0x6167C8`.
  Freelancer accumulates relative movement into its own cursor (`0x616840` x, `0x616844` y,
  `0x616848` wheel, `0x616850` buttons — FLUF, flplusplus and FLSharp agree) and draws its own
  cursor. `WM_MOUSEMOVE` and the OS cursor are not a reliable source.
- Keyboard commands go from the message loops into a key handler (`0x577850(msg, wParam, lParam)`, per
  FLUF) [V], before the window procedure (`0x5B2570`) is called. What the handler makes use of does not get there
  ([Keys the game takes for itself](#keys-the-game-takes-for-itself)). Held keys are asked for in two cases only, for the strafing keys and the fire key (`references.md`, "Keys and the game's message loop").
- **F9 is taken** [V]: `DATA\INTERFACE\keymap.ini` binds `key = 120` to `USER_HELP` and Alt+F9 to
  `DBG_OPTIONS`. F1–F9 are all bound; **F11 and F12 are unbound**.

**Design**

- **Message loop:** since 0.6.1 a `WH_GETMESSAGE` hook, only for what is typed into a text box
  ([Keys the game takes for itself](#keys-the-game-takes-for-itself)).
- **Window procedure:** on the first frame, `SetWindowLongPtrA(hwnd, GWLP_WNDPROC, …)` on the
  window captured from `CreateDevice`, chained with `CallWindowProcA`. No offset needed.
  - Hotkey `WM_KEYDOWN` (ignoring auto-repeat) toggles the window and is swallowed.
  - While open: feed `ImGui_ImplWin32_WndProcHandler`; swallow `WM_KEYDOWN`, `WM_CHAR`, mouse
    moves, presses and wheel, and `WM_INPUT`; pass everything else (activation, sizing, Alt+Tab,
    Alt+F4). The **releases** of buttons, and of keys the game saw go down, are passed on as well, so
    nothing the player was holding when the window opened can stay held. Esc closes.
  - As built it uses the A or W calls to match the window (`IsWindowUnicode`).
- **Mouse and held keys:** on the first frame create and release a throwaway DirectInput mouse
  device (through `IDirectInput8A`, the interface the game uses [M]) to find `dinput8.dll`'s
  device method table, which all its devices share, and replace entries 9 (`GetDeviceState`) and
  10 (`GetDeviceData`) **in place**, keeping what they held to call through. This covers the
  game's existing devices without knowing where they are, and it is the same thing ReShade has
  already done to those entries [M]. **Only a table that lies inside `dinput8.dll` is written
  to.** What the entries point at beforehand does not matter (ReShade, security software, or
  `dinput8.dll` itself) and is only logged. Never give a DirectInput object a private copy of its
  table: ReShade would call a null pointer [M].
  While open: let the real call run, turn its movement/buttons/wheel into our own cursor position
  (clamped to the back buffer) for ImGui, then hand Freelancer zeroed data. Nothing reaches ship
  controls. Fallback when the table cannot be hooked, or `mouse = window` in the ini: the pointer
  follows the cursor of Windows, asked for once a frame (up to 0.6.2 it followed window messages, which
  [do not come](#a-window-that-could-not-be-clicked-063-2026-12-31)). A further fallback, polling Freelancer's cursor globals above, would
  need the v1.1 exe and is not built.
- **Cursor:** ImGui's software cursor (`io.MouseDrawCursor = true`) at our tracked position. Never
  call `ShowCursor`, `ClipCursor` or `SetCursorPos` — FLSharp (`cursor_fix`, `mouse_warp_fix`) and
  flplusplus (`confine_cursor`) own those.
- **Hotkey:** configurable in `TradeView.ini`; default **F11** (unbound) rather than F9.
- The game keeps running while the window is open.

**Later polish (not MVP):** draw from Freelancer's own UI pass (FLUF detours `0x41F150`) so the
native cursor sits on top of our window. Needs a fixed offset, so gate it on an exe version check.

---

## 3. Data parsing (read-only files, no game memory)

**Locating files.** `EXE` = folder of `Freelancer.exe`. Parse `EXE\freelancer.ini` and follow it
instead of hard-coding lists:

- `[Freelancer] data path = ..\data`
- `[Resources] DLL = …` (order matters)
- `[Data]` keys `universe`, `equipment`, `ships`, `goods`, `markets`, `groups`

**Stock FLHDE paths [V]** — all present in the repo:

| What | Path | Sections / keys used |
|---|---|---|
| Text resources | `EXE\resources.dll` (index 0, implicit), then `InfoCards.dll` 1, `MiscText.dll` 2, `NameResources.dll` 3, `EquipResources.dll` 4, `OfferBribeResources.dll` 5, `MiscTextInfo2.dll` 6, `HDEResources.dll` 7 | id → DLL `id >> 16`, local `id & 0xFFFF` |
| Universe | `DATA\UNIVERSE\universe.ini` | `[Base] nickname, system, strid_name, file` (198) · `[system] nickname, file, pos, strid_name, ids_info` (53) |
| Systems | `DATA\UNIVERSE\SYSTEMS\<SYS>\<sys>.ini` | `[Object]` with `goto = system, object, tunnel` (jump) · `base = …` (it is that base) · `dock_with = …` (ships dock with it) · `prev_ring`/`next_ring` (trade lane) · `pos`, `Archetype`, `reputation` |
| Gate/hole type | `DATA\SOLAR\solararch.ini` | archetype → gate vs hole |
| Docks of a base | `DATA\UNIVERSE\SYSTEMS\*`, `DATA\SOLAR\solararch.ini` | `[Object] dock_with, archetype`; `[Solar] docking_sphere` (its first word) |
| Locked gates | `DATA\initialworld.ini` | `[locked_gates] locked_gate = <hash>` (28, plus 30 `npc_locked_gate`; see "Step 2 as built") · `[Group]` faction names |
| Game's own paths | `DATA\UNIVERSE\systems_shortest_path.ini`, `shortest_legal_path.ini`, `shortest_illegal_path.ini` | `Path = from, to, hop, hop, …` — used to cross-check our graph in tests |
| Markets | `DATA\EQUIPMENT\market_commodities.ini` (178 bases), `market_ships.ini`, `market_misc.ini` | `[BaseGood] base` · `MarketGood = nick, min_level, min_rep, stock_min, stock_max, flag, price_mult` |
| Goods | `DATA\EQUIPMENT\goods.ini`, `engine_good.ini`, `misc_good.ini`, `st_good.ini`, `weapon_good.ini` | `[Good] nickname, category (commodity/equipment/shiphull/ship), price, equipment, hull, addon, ship` |
| Ships | `DATA\SHIPS\shiparch.ini` | `[Ship] nickname, ids_name, ids_info, hold_size, mission_property, …` |
| Equipment | `DATA\EQUIPMENT\{select,misc,engine,st,weapon,light,prop}_equip.ini` | `[Commodity]`, `[Gun]`, … `nickname, ids_name, ids_info, volume` |

**Notes**

- Resource DLLs: `LoadLibraryExW(path, NULL, LOAD_LIBRARY_AS_DATAFILE | LOAD_LIBRARY_AS_IMAGE_RESOURCE)`.
  Names are `RT_STRING`; infocards are `RT_HTML` (type 23) holding UTF-16 XML, tags stripped for display.
  The repo's `*_tsr.dll` files are renamed over the originals by the installer — trust
  `freelancer.ini`, not the repo listing.
- Market lines seen: `…, 150, 500, 0, mult` = base sells; `…, 0, 0, 1, mult` = base only buys.
  Price = goods price × `mult`, **cut to whole credits, not rounded**, the same for buying and selling and in all
  the market files. The game keeps both numbers as 32-bit floats, multiplies them and leaves off what is behind the
  point (`Common.dll` `06265900`; [references](references.md#prices)). So 152 × 1.5789 = 239.99 costs 239, and
  100 × 1.3 costs 129, because the float 1.3 is a little below 1.3. `fl::TraderPrice` does the same, and everything
  that shows a price or reckons with one goes by that whole number. On this install 2,630 of the 16,392 lines come to
  a credit less than the nearest whole number, 590 of them commodities.
  Key case varies (`MarketGood` / `marketgood`).
- Locked-gate values are Freelancer's nickname hash, so the parser needs that hash function.
- INI dialect: `;` comments (also trailing), repeated sections and repeated keys are meaningful
  (ordered list, not a map), names are case-insensitive, Latin-1 bytes, empty values occur.

**BINI.** Every file above is plain text in FLHDE (checked: all `[Data]` entries, 53/53 system
files, 198/198 base files) [V], so a text parser is sufficient for a clean FLHDE install. Vanilla
ships the same files BINI-compressed, so include a BINI reader as an automatic fallback (sniff the
4-byte `BINI` magic). It is about 150 lines and covers unclean installs and other mods.

**Navigation graph.** Nodes = systems, edges = `goto` objects, tagged gate or hole and locked or
open. All-pairs BFS over 53 systems is instant. MVP reports jump counts with filters "gates only"
and "ignore locked". Travel-time estimates from positions and trade lanes come later.

**Cache.** Inputs total about 5 MB of text. Index on a background thread started after the first
frame; the window shows "indexing…" until done.

- Proposed cache: one versioned JSON snapshot in `%LOCALAPPDATA%\TradeView\`, keyed by a manifest of
  (path, size, mtime) for every input file plus a parser version. Any mismatch → rebuild.
- `EXE\` may be read-only, so nothing is written there.
- No SQLite for the index: it fits in memory as flat arrays and gains nothing from SQL. (The ship's memory, added in
  0.5.0, does use SQLite. It holds the history of the saves, not the index.)
- Build the cache only if the measured cold index exceeds ~300 ms; keep the index serialisable
  from day one so adding it is cheap.
- Measured in step 2: 108 to 116 ms, so no cache was built (see "Step 2 as built").

**Economy assumptions to confirm in-game [U]**

- Selling at a base that does not list the commodity pays the plain goods price (×1). By the game's code that is its price
  there, cut to whole credits; whether the trader takes the commodity at all was not looked into.
- `min_level` / `min_rep` in market files gate purchases in single player as written
  (FLHDE loads `MPRep.dll`; FLSharp has `print_rep_requirements`).
- Ship package price = hull + add-ons. By the game's code each part counts at its own price at that base, in whole credits,
  and the multiplier on the package's own line is not used (it is 1 on all 84 lines here).

---

## 4. MVP milestones

**Step 1 — Overlay spike.** `TradeView.dll` + one `dacom.ini` line; an empty ImGui window toggled by
the hotkey; a log file stating which hooks installed.

- Pass on each of: DxWrapper · DxWrapper + ReShade · dgVoodoo (+ ReShade) · Legacy (may fail soft).
- The real install covers only **DxWrapper + ReShade** [M]. Every other column means replacing
  `EXE\d3d8.dll`, which is an FLHDE file, so those runs need a separate copy of the game. Whether
  to make one is not decided.
- Each run: main menu → in space → toggle 20× → alt-tab 5× → change resolution → windowed and
  fullscreen → ReShade overlay still opens → ship ignores mouse and keys while the window is open.
- Also answers the unknowns: RP8 import, `EndScene` calls per frame, DirectInput mode, clip method.
- **Status:** built; passes the off-game test on plain Direct3D 8 and on copies of this install's
  DxWrapper and ReShade files, and a first in-game run on DxWrapper + ReShade (see "Step 1 as built"
  for what that run did and did not cover).

**Step 2 — Parser + tests.** `fldata` static library and a console test runner, no game process.

- Small hand-written fixtures (text and BINI) in the repo; full-data tests run against a real
  install via `FLHDE_DIR`.
- Golden checks: 53 systems, 198 bases, 178 commodity markets; our hop counts equal the game's
  `systems_shortest_path.ini`; spot-checked prices; every `ids_name` resolves.
- `fldata_dump` CLI prints routes, a station, or an item search.
- **Status:** built; 105 tests passed when it was finished (113 since step 3 added a few), 15 of
  them against the real install's files. `fldata_dump`
  is written but has never run (see "Step 2 as built").

**Step 3 — UI.** Three tabs wired to the index.

- Trade Routes: cargo, credits, max jumps, gates-only, round trip; sortable table.
- Station Browser: system → base → commodities / ships / equipment with price, level and rep.
- Item Search: type a name → who sells it, who buys it, at what price.
- **Status:** built and passing off-game, on the test fixture and on the real install's data;
  run in the game once (see "Step 3 as built").

**After the MVP.** Only what the player has visited (from the save games; `show = all` for
everything, also settable by `scripts\install.ps1`), and the goods' pictures in every list.

- **Status:** built as 0.3.0, passing off-game, and run in the game (see "After the MVP").

**After that:** 0.4.0, 0.5.0, 0.5.1 and 0.6.0, each with a section of its own above. 0.5.0, with all that 0.4.0 brought, has been run in the game,
and so has 0.6.0, with all that 0.5.1 brought. What was added to 0.6.0 after that flight has not.

---

## Risks and unknowns

1. **D3D8 ImGui renderer** — hand-written, no scissor test. Proven in the off-game test on plain
   Direct3D 8 and on d3d8to9 [M]; not yet under 8× MSAA at the game's resolution, nor on the
   Legacy or dgVoodoo options.
2. **Mouse capture** — relies on generic DirectInput hooks. ReShade replaces the same two table
   entries and we sit in front of it [M]; which read Freelancer uses and its cooperative level are
   still unknown, and the code handles both reads. Fallback is the cursor of Windows.
3. **`Reset` handling** — a single leaked default-pool object breaks alt-tab. Covered by the
   off-game test for a windowed `Reset` [M]. In the game, 0.3.0 went through five and 0.5.0 through one, from fullscreen to
   windowed and back among them.
4. **Hook timing** — assumes the device is created after `[Libraries]` load (FLUF relies on the
   same). If not, the overlay stays off.
5. **Fixed offsets** — the MVP uses none. Any later use must be gated on an exe version check.
6. **Multiplayer / anti-cheat** — Freelancer has no client anti-cheat and we modify no data files,
   but community servers with their own client checks may reject an unknown DLL, and a trade helper
   may be against a server's rules. The MVP shows the *local* data, which can differ from a
   server's economy. Document as single-player first.
7. **Wine / Proton** — FLHDE supports it; untested for this plugin.
8. **It has been in the game for less than an hour and a half** — 0.5.0 for 50 minutes and then two, 0.6.0 for 31, in one
   career on one computer. Setting prices and **Set waypoints** have been tried for a few minutes on a copy.
9. **Licences** — Dear ImGui and its font ProggyClean MIT, d3d8to9 headers BSD-2-Clause, SQLite public domain
   (`third_party/README.md`); FLUF AGPL-3.0 (not copied). No hooking library is used.
10. **Pass-through objects** — `GetDevice` on a texture or surface returns the real device, not
    ours (see "Known gap"). Other plugins that reach into the device object's memory, rather than
    calling its methods, would find our object instead of DxWrapper's. None is known to [U].
11. **Other software in the same seats** — Windows' compatibility layer, ReShade and security
    software all hook the same objects [M]. The design avoids disturbing them; a new one that
    works differently could still clash.
12. **Antivirus** — the DLL redirects an import and two DirectInput table entries, which is what
    game overlays do and also what some malware does. The antivirus on the development machine let
    the plugin and the test host run [M]; another product, or a later definition update, may not.
13. **The rules of the game taken from its files and code** — standings, bribes, patrols and scans in
    0.5.0 rest on the data files, on public studies of the game's code and on comparisons with saves.
    None has been watched in the running game (see [references.md](references.md)).
14. **The ship's memory holds a player's whole career** — unencrypted, like the saves themselves. It
    stays on the player's computer, and the wiki says what is in it.

## Directory structure

```
flhde-tradeview/
├─ CMakeLists.txt
├─ CMakePresets.json            # x86, x86-debug / x86-release, MSVC v143, static CRT
├─ README.md                    # what it is, installing, using, limits
├─ CONTRIBUTING.md              # the rules for changing anything, building, testing
├─ LICENSE                      # MIT
├─ docs/
│  ├─ design.md
│  ├─ references.md             # checks to run first, vtable slots, addresses, facts and their sources
│  ├─ release/README.txt        # the short guide in the archive that players download
│  └─ wiki/                     # the pages for players and modders, and their pictures (images/)
├─ scripts/
│  ├─ build.ps1                 # finds Visual Studio + CMake, builds the DLL, the test host and the unit tests
│  ├─ run-host-test.ps1         # runs the off-game overlay test (native, or with the game's stack)
│  ├─ run-unit-tests.ps1        # runs the unit tests (add -GameDir and -SaveDir for the full-data ones)
│  ├─ install.ps1               # puts the plugin into an install (-Show visited|all), or takes it out (-Uninstall)
│  ├─ run-install-test.ps1      # tests install.ps1 against a made-up install under build\
│  ├─ make-release.ps1          # builds the sources afresh and packs build\release\TradeView-<version>.zip and the module pack's
│  ├─ run-release-test.ps1      # tests make-release.ps1: what is in the two zips, that they install and run, when none is made
│  ├─ take-pictures.ps1         # makes the wiki's pictures: the window in the stand-in, with a made-up pilot
│  ├─ fetch-third-party.ps1     # re-fetches Dear ImGui and the Direct3D 8 headers, each file held to its SHA-256
│  └─ fetch-references.ps1      # clones reference plugins into reference\ (git-ignored)
├─ third_party/                 # pinned versions, see third_party/README.md
│  ├─ imgui/                    # Dear ImGui v1.91.9b (MIT)
│  ├─ proggyclean/              # the licence (MIT) of the font that is inside Dear ImGui's source
│  ├─ d3d8/                     # d3d8.hpp, d3d8types.hpp from d3d8to9 (BSD-2-Clause)
│  └─ sqlite/                   # SQLite 3.55.0 (public domain)
├─ src/
│  ├─ fldata/                   # static lib, no graphics, unit-testable
│  │  ├─ ini_reader, bini_reader, flhash, resources, format       # the game's files and texts
│  │  ├─ doubles.h                                                # products that come out the same on every thread
│  │  ├─ universe, goods, market, index                           # systems, bases, connections, goods, prices
│  │  ├─ routes, search, access                                   # routes, finding things, what a pilot may buy
│  │  ├─ savegame, pilot, snapshot                                # what a save game says
│  │  ├─ lineage, events, eventwords, ledger                      # the career: flights and accounts
│  │  ├─ factions, reprules, repplan                              # standings, and how to raise one
│  │  ├─ contraband, exposure, smuggle, risk                      # contraband, patrols, ways, the Scan column
│  │  ├─ lore, basepage                                           # rumours, news, descriptions
│  │  ├─ starmap                                                  # the geometry of the Map
│  │  └─ utf, image, sound                                        # pictures and sounds out of the game's files
│  ├─ store/db                  # static lib: SQLite, wrapped
│  ├─ plugin/                   # TradeView.dll
│  │  ├─ dllmain.cpp, version.h, tv_imconfig.h, TradeView.rc
│  │  ├─ config, log, sound
│  │  ├─ hooks/iat              # import-slot lookup, pointer write
│  │  ├─ hooks/d3d8_hook        # the two pass-through objects
│  │  ├─ hooks/input_hook       # window procedure, message hook for text boxes, DirectInput
│  │  ├─ render/imgui_impl_dx8  # Dear ImGui on Direct3D 8
│  │  ├─ render/overlay         # the window, its tab bar, the Diagnostics tab
│  │  ├─ render/style, icons    # colours and fonts; the goods' pictures as two textures
│  │  ├─ data/game_data         # the background thread: the index, the saves, pictures, sounds
│  │  ├─ data/memory, remember.h, remembered, snapshot_code   # the history, and computer.db behind it
│  │  ├─ data/page_data         # rules of standing, patrols, rumours about contraband
│  │  ├─ data/kept_pick         # picked-route.txt: what is picked, for the next start of the game
│  │  ├─ live/                  # the experiment `live = probe`
│  │  └─ ui/                    # ui.h, ui_common, tab_icons, head_line, fit, linger.h, and a file or two for each tab
│  └─ tools/fldata_dump/main.cpp   # built only with build.ps1 -Tools; never run so far
├─ tests/
│  ├─ host/                     # the stand-in for the game (builds as Freelancer.exe + rp8.dll), its checks (check_*.h),
│  │                            #   the walk for the wiki's pictures (pictures.h), and stand-ins for the game's own DLLs (fake_game/)
│  ├─ pictures/                 # what the wiki's pictures are taken of: the steps, and the saves of a made-up career with their script
│  ├─ fixtures/                 # hand-made .ini and BINI files, a five-system install, resource scripts, save games,
│  │                            #   icons, sounds; most with the script that writes them
│  ├─ testing.h, test_main.cpp  # the test harness and its runner
│  ├─ made_up_career, plugin_stand_ins, told, fulldata.h, raw_lines.h, fixture_*.h   # helpers
│  └─ test_*.cpp                # one file for each part; test_fulldata*.cpp need a real install
└─ dist/
   ├─ TradeView.ini             # the settings, with a note for each
   └─ TradeView.dll             # written by a Release build (git-ignored)
```
