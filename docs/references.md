# References and facts for TradeView

Companion to [design.md](design.md). Everything here was read from sources on 2026-12-26, except
"The ship's computer: facts and sources", which was added on 2026-12-27 and 28 for version 0.5.0. The
checks in the first section were then run on the development machine the same day; their results
are in the design under "Measured on the development machine" and "Step 1 as built".

## Check first on the real install

Run these before writing code. Each one settles an item the design marks **[U]** or **[I]**.
Use an "x86 Native Tools Command Prompt for VS 2022" so `dumpbin` is on the path, from the game's `EXE\` folder.

| Question | How to check | What it decides |
|---|---|---|
| Which graphics option is installed? | The installer renames one of `d3d8_dxwrapper.dll`, `d3d8_dgvoodoo_new.dll`, `d3d8_dgvoodoo_old.dll`, `d3d8_legacy.dll` to `d3d8.dll`, so the one missing from `EXE\` is the active one. | Which column of the test matrix you are on |
| Is ReShade active? | `ReShade32.dll` missing and `d3d9.dll` (DxWrapper) or `dxgi.dll` (dgVoodoo) present in `EXE\`. | Same |
| Does `RP8.dll` import `Direct3DCreate8`? | `dumpbin /imports rp8.dll \| findstr /i "d3d8 Direct3DCreate8"` | Whether the import slot can be redirected. It can, and that is what step 1 does |
| Who uses DirectInput? | `dumpbin /imports Freelancer.exe \| findstr /i dinput` | Confirms the mouse hook target |
| Does the Windows SDK ship `d3d8.h`? | `dir /s /b "C:\Program Files (x86)\Windows Kits\10\Include\d3d8.h"` | Use SDK headers, or vendor some. It does not; `third_party/d3d8/` holds d3d8to9's |
| Is F11 really free? | Search `DATA\INTERFACE\keymap.ini` for `key = 122` | Default hotkey |
| Is the built DLL x86 with a static CRT? | `dumpbin /headers TradeView.dll \| findstr machine` shows `14C`; `dumpbin /dependents TradeView.dll` lists no `VCRUNTIME*`/`MSVCP*` | Build settings are right |

Measured by the step 1 spike itself (log them): `BeginScene`/`EndScene` pairs per frame, whether the
device is created after the plugin loads, the mouse device's cooperative level, whether clip
rectangles work via viewport on each wrapper.

**Where to read the answers after an in-game run.** `%LOCALAPPDATA%\TradeView\TradeView.log`:

| Log line starts with | Answers |
|---|---|
| `hook:` | Which of the hooks went in (four lines when everything did: the import, `CreateDevice`, the device, DirectInput; a fifth for the window) |
| `IDirect3D8 …: method table at` / `IDirect3DDevice8 …: method table at` | Which module the game's Direct3D 8 objects really come from, and whether anything else has hooked them |
| `input: DirectInput device method table at` | What entries 9 and 10 pointed at before us (ReShade, security software, or `dinput8.dll`) |
| `input: the game polls …` / `input: the game reads …` | Which DirectInput read Freelancer uses for the mouse, and the axis mode |
| `input: pointer driven by` | Whether the DirectInput path or window messages ended up moving the pointer |
| `threads:` | Whether frames and window messages share a thread |
| `overlay: first frame drawn; our BeginScene returned` | Whether the game had closed its scene before `Present` |
| `measure (…)` | Scenes per game frame, resets, devices, DirectInput read counts, window-message counts (including `character`, i.e. `WM_CHAR`), clip rectangles refused, device references held |
| contains `stays off`, `fault 0x` or `imgui assertion failed` | A hook could not be installed, or something went wrong inside the overlay. The game carries on without it |

## COM vtable slots

| Interface | Method | Slot |
|---|---|---|
| `IDirect3D8` | `CreateDevice` | 15 |
| `IDirect3DDevice8` | `TestCooperativeLevel` | 3 |
| `IDirect3DDevice8` | `Reset` | 14 |
| `IDirect3DDevice8` | `Present` | 15 |
| `IDirect3DDevice8` | `BeginScene` / `EndScene` | 34 / 35 |
| `IDirectInputDevice8` | `Acquire` / `Unacquire` | 7 / 8 |
| `IDirectInputDevice8` | `GetDeviceState` / `GetDeviceData` | 9 / 10 |
| `IDirectInputDevice8` | `SetCooperativeLevel` | 13 |

FLUF uses slot 15 on `IDirect3D8` and slot 14 on the device; FLSharp's `mouse.h` gives the
DirectInput offsets `0x1C`, `0x20`, `0x34` (slots 7, 8, 13).

As built, the Direct3D slot numbers are not used by the plugin at all: it hands the game whole
pass-through objects, so the compiler lays the tables out from `third_party/d3d8/d3d8.hpp`
(16 methods on `IDirect3D8`, 97 on `IDirect3DDevice8`). Only the two DirectInput slots, 9 and 10,
are written by number. Measured on Windows 11: the `IDirectInputDevice8A` table is at
`DINPUT8.dll+0x265A0`.

## Known `Freelancer.exe` v1.1 addresses

**Not used by the MVP.** Listed for the fallback paths and later phases. Absolute, image base `0x400000`.

| Address | Meaning | Seen in |
|---|---|---|
| `0x5B2570` | Window procedure | FLUF `FLUF.UI.hpp` |
| `0x577850` | Key handler `(msg, wParam, lParam)` | FLUF `FLUF.UI.hpp`, `KeyManager.cpp` |
| `0x41F150` | UI render pass (draw here to sit under the game cursor) | FLUF `FLUF.UI.hpp` |
| `0x67ECA0` | Main window `HWND` | flplusplus `offsets.h` |
| `0x6679F4` | Pointer to main window `HWND` | FLUF `FLUF.UI.hpp` |
| `0x6167C8` | `IDirectInputDevice8*` for the mouse | FLSharp `mouse.cpp` |
| `0x616840`, `0x616844` | Game cursor x, y | flplusplus, FLSharp, FLUF |
| `0x616848`, `0x616850` | Mouse wheel, button bitmask | FLUF `ImGuiInterface.hpp` |
| `0x679BC8`, `0x679BCC` | Window width, height | flplusplus, FLSharp, HudShift |
| `0x679BE5` | Resolution flags, bit 0 = fullscreen | flplusplus, FLSharp |
| `0x67A7A4` | Game-started flag | flplusplus `offsets.h` |
| `0x673354`, `0x673358`, `0x67337C` | Current system id, base id, ship id | flplusplus `offsets.h` |

The last row is the natural starting point if a later phase shows "routes from where I am".

## Where each finding came from

| Finding | Source |
|---|---|
| Plugins load from `[Libraries]`; arguments allowed after the DLL name | `EXE/dacom.ini` in `FLHDE/freelancer-hd-edition` |
| A DLL named in `[Libraries]` that is not there, or that Windows does not load, is left out, and the next one follows | This install's `EXE\dacom.dll` (SHA-256 `1c2c809d...297abb`), read as a file with `dumpbin`: `AddLibrary` (`065B25B0`) reports "unable to find dll" or "unable to load dll" and returns an error, and the loop over the section (`065B2EB0`) goes on after it. **Read, not tried** |
| Those reports go into `%LOCALAPPDATA%\Freelancer\FLSpew.txt`, without a message box | `Common.dll`, `ErrorHandler::activate` and the function it puts in for reports (`0630ABD0`), read in the same way. The file of a real start has the loader's lines from its first one on, among them `AddLibrary: DLL '...\TradeView.dll' [0.3.0]` |
| `DllMain` convention | `VersionText/main.cpp`, `VC6-FL-Plugin/main.cpp`, `DelayDisplay/Main.cpp`, `flplusplus/src/flplusplus.cpp` |
| VC6 `nmake` builds, `/MD` or `/MT` | `VersionText/makefile`, `DelayDisplay/makefile`, `VersionText/.github/workflows/build.yml` |
| flplusplus builds with CMake, MSVC or mingw-w64 i686 | `flplusplus/CMakeLists.txt`, `README.md`, `build-release.yml` |
| Four `d3d8.dll` variants, ReShade as `d3d9.dll` or `dxgi.dll` | `mod_options.iss` lines 749-775 and 1383-1438 in `FLHDE/freelancer-hd-edition-installer` |
| DxWrapper converts D3D8 to D3D9; its other wrappers are off | `EXE/dxwrapper.ini` |
| ReShade overlay key is Home | `EXE/ReShade.ini` (`KeyOverlay=36`) |
| ImGui inside Freelancer via `Direct3DCreate8`, `CreateDevice`, `Reset` hooks | `modules/FLUF.UI/Source/FLUF.UI.cpp` in `TheStarport/FLUF` |
| ImGui needs d3d8to9, native DX8 unsupported | FLUF `README.md` |
| Mouse is a DirectInput device; game keeps its own cursor | `src/mouse.cpp` in `BC46/FLSharp`; `flplusplus/src/cursor.cpp` |
| F9 = `USER_HELP`, Alt+F9 = `DBG_OPTIONS`, F11/F12 unbound | `DATA/INTERFACE/keymap.ini` (`key = 120`) |
| Resource DLL order, `[Data]` file lists | `EXE/freelancer.ini` |
| All needed data files are plain text | First bytes of sampled files; every `[Data]` entry, 53/53 system files and 198/198 base files present in the repo tree |
| Market line layout | `DATA/EQUIPMENT/market_commodities.ini`, `market_ships.ini`, `market_misc.ini` |
| 28 locked gates (`locked_gate`) and 30 for computer-flown ships (`npc_locked_gate`), stored as hashes | `DATA/initialworld.ini` `[locked_gates]` |
| Game's own shortest paths | `DATA/UNIVERSE/systems_shortest_path.ini`, `shortest_legal_path.ini`, `shortest_illegal_path.ini` |

## Reference repositories

- https://github.com/FLHDE/freelancer-hd-edition — the mod (about 9 GB)
- https://github.com/FLHDE/freelancer-hd-edition-installer — installer scripts
- https://github.com/FLHDE/VersionText — closest model for a small FLHDE plugin (MIT)
- https://github.com/FLHDE/VC6-FL-Plugin — plugin boilerplate
- https://github.com/FLHDE/DelayDisplay, https://github.com/FLHDE/HudShift — other small plugins
- https://github.com/FLHDE/flplusplus — CMake-built plugin, useful offsets
- https://github.com/BC46/FLSharp — mouse, cursor and market structures
- https://github.com/TheStarport/FLUF — ImGui overlay prior art. **AGPL-3.0: read, do not copy.**
  The GitHub copy says the project moved to https://codeberg.org/TheStarport/FLUF

Libraries pinned for step 1 (see `third_party/README.md`): Dear ImGui v1.91.9b (MIT) and the two
Direct3D 8 interface headers from crosire/d3d8to9 (BSD-2-Clause). No hooking library is used.

Read while building step 1, for how they hook and count references (nothing copied):

- https://github.com/crosire/reshade — v6.8.0, `source/input/dinput8.cpp`, `source/hook_manager.cpp` (BSD-3-Clause)
- https://github.com/elishacloud/dxwrapper — v1.9.8700.25, the build FLHDE ships
- https://github.com/crosire/d3d8to9 — `source/d3d8to9_device.cpp`, `d3d8to9_base.cpp`
- https://github.com/ocornut/imgui — `backends/imgui_impl_dx9.cpp`, the model for our Direct3D 8 renderer (MIT)

## The ship's computer: facts and sources (2026-12-27)

What was established while building 0.5.0: the history (`fldata/snapshot`, `lineage`, `events`, `ledger`), standing (`reprules`,
`repplan`), smuggling (`contraband`, `exposure`, `smuggle`), the store, and `plugin/live`. The pages Reputation, Black Market and Log
rest on it. **Of all this only the automatic saves have been watched in the running game, and those in part:** see
[When the game writes its automatic save](#when-the-game-writes-its-automatic-save).

The sources, by the letter used in the tables:

| | Source | Used for |
|---|---|---|
| **F** | This install's data files | Everything that is a number in an ini |
| **S** | The saves in one player's folder (30, read only), each compared with the one before | What the save's lines mean, and whether the rules reproduce what happened |
| **C** | This install's own `DLLS\BIN\Content.dll` (sha1 `ad1f39dd...`, SHA-256 `eaf82c76...cc70be`), `Server.dll` and `Common.dll`, read as files with `dumpbin`; nothing run or changed | Checking a number or a calculation that another source names |
| **D** | https://github.com/chaosgrid/Freelancer-Decomp, a public reconstruction of the game's code (it states the Unlicense): `docs/ini/decomp_extended.md`, `docs/ini/ai-and-encounters.md`, `docs/ini/random-missions.md`, `docs/ini/systems-and-bases.md`, `world-data.md`, `docs/architecture/base-interiors-and-characters.md`, `src/Game/Server/PubPlayer.cpp`, `PubReputation.cpp`, `Pub.cpp`, `PubMisc.cpp`, `src/include/RPC/IClient.h`, `PatrolGuides.cpp`, `ZonePopulation.cpp` and matching files | How reputation, bribes, jobs, patrols and scans work; the functions `server.dll` exports. Read for facts, nothing copied |
| **H** | https://github.com/DiscoveryGC/FLHook: `Source/FLHook/HkFuncPlayers.cpp`, `HkFuncTools.cpp`, `HkFuncOther.cpp` | What those exported functions are for. Read for facts, nothing copied |
| **W** | the-starport.com: the wiki pages on [empathy.ini](https://the-starport.com/wiki/ini-editing/hardcoded-inis/data/missions/empathy.ini), [mbases.ini](https://the-starport.com/wiki/ini-editing/hardcoded-inis/data/missions/mbases.ini) and `faction_prop.ini`; forum posts [5372](https://the-starport.com/forums/post/5372), 65132 and 3479 | What the numbers in those files mean |
| **X** | freelancer.fandom.com, **seen only as search excerpts**: the site refuses automated reading | A second voice on contraband and scans. Never the only source |

"High" below means that two independent sources agree or the code was read; "good" that one good source says so and nothing
contradicts it.

### Standing

| Fact | Source | How sure |
|---|---|---|
| The event numbers in `empathy.ini` are added to the standing as they are; every other faction moves by that change times its `empathy_rate` | W, D, S | Certain: 355 of 355 changed standings over 8 flights come out within 0.00003 |
| Nothing the pilot does moves a standing past 0.9 or -0.9. The story can | D, S, C (`06f50c50`) | Certain |
| The story sets some standings outright | S, mission scripts | Certain |
| Ships destroyed while a story mission is accepted do not count | S (10 pairs of saves, 53 kills, nothing moved), D | Nearly certain |
| A failed job costs 0.045, an abandoned one 0.0675, for every faction | F | Failed: seen once in S. Abandoned: from the file only |
| Hostile at -0.6 or below: docking is refused, patrols attack | D, C, X | Good; not tried out in flight by us |
| A bribe lifts the standing to 0.6 (`06ed418d`, `06f50ea0`), and that change carries over to the others | D, C | Good, not measured |
| A bribe costs the file's price x 10 x (0.6 - standing), rounded down to two or three digits (`06ea897b`, `06f35b50`). All 2,386 lines here say 10,000 | D, W ("price per 0.1"), C | Good, not measured: no save shows a bribe |
| A bar visitor sells a bribe only to a pilot at 0 or better with the visitor's own faction; bartenders and dealers sell to anyone | D, W (post 5372) | Good, not measured |
| Jobs are on a board only above -0.2 with the faction (`06f35140`) | D, C | Good, not measured |
| The story point decides how hard the jobs on offer are (a factor of 1.3689, `06f4ad60`), the pilot's level does not | D, C | Fair, not measured |
| The game's status screen leaves out the factions that only the story uses. See [below](#the-factions-of-the-story) | F, C | Read in copies, **not looked at in the game** |

#### The factions of the story

- `DATA\storyfactions.ini` of this install names seven: `fc_ln_grp`, `fc_kn_grp`, `fc_rn_grp`, `fc_f_grp`, `fc_q_grp`, `fc_ouk_grp` and
  `fc_uk_grp`. Three of them have the name of a navy that is there already: Liberty Navy, Kusari Naval Forces and Rheinland Military. One has
  no name.
- `EXE\storyfactions.dll`, which `dacom.ini` loads, reads the file and puts these names in the place of the table built into `Common.dll`
  (`063ED5D8`: the same seven, `fc_n_grp` and `fc_or_grp`). The function `Reputation::IsStoryFaction` (`0631F910`) goes through that table.
- `Freelancer.exe` asks that function in one place (`004A8BD1`), where it fills the status screen's list of factions, and skips those for
  which the answer is yes. The same loop skips factions the pilot has not met.
- So the Reputation page leaves out the seven, and nobody else. It does list factions the pilot has not met.

### Contraband, patrols and scans

| Fact | Source | How sure |
|---|---|---|
| Contraband is two goods here: Cardamine (outlawed by the navies and police of all four houses) and Artifacts (those and the Liberty Security Force) | F, X | Certain for this install |
| Only ships whose formation flies along a patrol path scan (`behavior = patrol_path`). Convoys of freighters on the trade paths do as well; ships in trade lanes and ships that roam do not. See [below](#which-ships-look-into-a-hold) | F, C, D | High. The Scan column goes by it since 0.5.0; in 0.4.0 it did not |
| The number after a zone's `encounter =` is a weight against the zone's other encounters, not the chance that anybody comes. See [below](#the-number-after-an-encounter) | C, D, F | High |
| A zone's `damage` is hit points a second, less near its edge, taken from the whole ship: hull and mounted equipment each lose the same share. See [below](#zones-that-do-damage) | C, D; F for where it stands | Good; not seen in flight |
| The story closes stations as it closes gates: `Act_LockDock` with the station and its docking ring, for example `Li01_08`, `Li01_09` and `Dock_Ring_Li01_01` in `MISSIONS\M04\m04.ini` (l. 1839 to 1841) and `Li01_03` in `MISSIONS\M02\m02.ini` (l. 638). They stand among the save's `locked_gate` lines | F, S | Certain for these |
| A patrol looks 2,500 m around for a ship and scans at 500 m | C | High |
| It scans at any standing above -0.6; the law has no upper limit, robbers leave a pilot alone above 0.2. A bribe therefore does not stop the law's scans | C, D, X | High |
| `scan_chance` is rolled once per patrol for each ship it picks. It is 0.3 for all 25 factions that scan | F, C, D | High |
| `scan_announce`: whether they say so first | F, D, W | High |
| The number after `scan_for_cargo` (0 low, 1 medium, 2 high) decides only which good is demanded when the hold has several | D; W found no effect | Fairly high |
| After a find the pilot has 20 seconds to drop all of that good; the patrol takes it and the standing does not change | C, D, W | High |
| On a refusal the patrol turns hostile; being in a trade lane when the time runs out, or leaving the system, ends it | C, D, X | Fairly high |
| The law patrols right at 64 of 74 gates and at 3 of 83 jump holes, in the systems it patrols | F | Counted |
| How often a patrol that comes near gets close enough to scan | nobody | **Not established** |

The three facts marked "below" were read on 2026-12-27. The addresses are those of `Content.dll` as it is loaded by default, unless another
DLL is named. D was used for the facts only: it states the Unlicense, and nothing of it is in the product or in the tests. **None of this
was seen in flight.**

#### Which ships look into a hold

Three things have to be true of a ship:

1. **Its formation has `behavior = patrol_path`** (F, `MISSIONS\ENCOUNTERS\*.ini`). Not only patrols have it. All files `patrolp_*`,
   `tradep_*` and `miningp_*` do; `tradep_trade_trader.ini`, for one, has it together with `pilot_job = trader_job` (l. 3 and 6).
   `tradelane_*` and the trading groups of `area_*` say `trade`, the other `area_*` files `wander`.
2. **Its faction looks for the good:** `scan_for_cargo` in `MISSIONS\faction_prop.ini` (F; the Liberty Navy's begins at l. 47).
3. **Its scanner reaches farther than 500 m:** `cargo_scan_range` in `EQUIPMENT\misc_equip.ini` (F, l. 456 and 466; 2,000 for both
   scanners there are).

In C the function at `06F0C3F0` checks the second and the third: an empty list of goods ends it (`06F0C429` to `06F0C441`), and the
range is compared with 1F4h, which is 500 (`06F0C464` to `06F0C46B`). In D it is `PatrolGuides.cpp`, `CCargoScanRoute::SetShip` and
`FindScanTarget`. No `[JobBlock]` of `MISSIONS\pilots_population.ini` has a key about scanning, and a zone's `usage` only says what
kind of path it is. So the pilot's job makes no difference.

#### The number after an encounter

`encounter = patrolp_gov_patrol, 5, 0.29` in a zone of a system file: the last number is a weight. The function at `06EF95D0` in C adds
up the numbers of the zone's encounters (`06EF9800` to `06EF9808`), draws `rand() / 32768 * sum` (`06EF981F` to `06EF983D`; the constant
is at `06FB4448`), and walks through the list until what it has added up passes the draw (`06EF9850` to `06EF9865`). One of them always
comes out. There is no "nobody". D agrees (`ZonePopulation.cpp`, `PickFromPool`; `docs/ini/systems-and-bases.md`, l. 85).

In F 2,889 of the 3,017 paths that have an encounter have only one, so its number changes nothing there. In no zone do the numbers add
up to more than 1.

#### Zones that do damage

`damage` in a zone is what it takes from the ship each second, hull and equipment together. Read in copies of this install's own
`Server.dll` and `Common.dll`, and in D (`world-data.md` and its matching sources):

- **How it is taken.** The damage counts times how deep the ship is in the zone (`edge_fraction`). Once a second the game divides what has
  added up by the hit points of the whole ship: hull, parts and mounted equipment. If that share is above 0.01, it takes the share from each
  of them (`Server.dll` `06D01150` and `06D012E0`, `Common.dll` `062AB570`). So the hull loses only its own share. A share of 1
  destroys the ship.
- **Only one zone counts.** Of those the ship is in, the game asks the smallest that has damage or interference (`Common.dll` `0633B4B0` and
  `0633AD10`). A drag below 1 would count as well, but the function that reads it (`06337A41`) stores at least 1. So a zone that only slows a
  ship down never counts.
- **Not known:** which kinds of equipment are among the mounted ones (the mask 1EE0h is not decoded), and whether armour or a trade lane keeps
  any of it off. Neither of the two functions in `Server.dll` asks for a shield.

In F 178 zones have a damage:

| Damage | Zones | What they are |
|---|---|---|
| 2,000,000 | 71 | Planets |
| 10,000; 5,000; 1,000 | 46; 1; 1 | Suns (`st03b.ini` l. 66; `ew03.ini` l. 114) |
| Between 300 and 1,000 | 0 | |
| 300; 220; 200 | 2; 1; 2 | `rh05.ini` l. 1204, `st02c.ini` l. 57; `bw04.ini` l. 377; `rh04.ini` l. 2404, `bw01.ini` l. 3105 |
| 100 and less | 54 | Radiation, clouds, minefields, debris |

So from 1,000 on the Black Market page takes a zone for a star or a planet. The ships a pilot can fly have hulls of 1,100 to 12,600. The
weakest is not for sale; the weakest on sale has 1,300.

### Prices

Read on 2026-12-28 in this install's files on disk: `Common.dll` (loaded at `06260000`), `Server.dll` (`06CE0000`) and
`Freelancer.exe`. **No price has been compared with the trading screen yet.**

| Fact | Where in the code |
|---|---|
| A price is made once, when the market files are loaded: the good's price times the line's multiplier, both 32-bit floats, cut to a whole number | `Common.dll` `06265900`; the cut at `06265C1B` to `06265C50`. The game calls it for every `markets` line of `freelancer.ini`, so for commodities, equipment and ships alike |
| The product is exact before it is cut: the game's thread runs at 53 bits outside of drawing. At 24 bits, 100 x 1.3 would come to 130 and not to 129 | `Freelancer.exe` `00424B41`, and `005B1BC1` for when the files are loaded |
| The trader takes that number, cuts it once more, and asks 9,999,999 at the most. A good the base does not list has its own price there, cut as well | `Freelancer.exe` `00437DE0`, `00438060` |
| Buying: that whole number times the count. Selling a commodity, or what is used up in flight: the same | `Freelancer.exe` `0047ECCF`, `0047EFA9` |
| Selling used equipment: 0.3 of the whole price times its condition, **rounded** (0.499999 is added before the cut) | `Freelancer.exe` `0047EF6A` |
| A ship: the hull and every part it comes with, each at its whole price. The old one: 0.8 of its hull's whole price, cut | `Freelancer.exe` `004B76A1`, `004C6E90` |

The saves (S) agree. Between two automatic saves at one base, some minutes apart, ten pieces were bought whose price in the file ends
in .5, along with two other things. What was paid comes out to the credit with that price cut, and with neither the price
rounded nor the sum: so it is the price of one piece that is cut. Another pair speaks for the 53 bits: something was sold that is
whole on paper and a credit less by this rule, and only with the lower price is what is left over a round sum. A repair or a
reward of an odd amount in between cannot be ruled out there.

### The save games

| Fact | Source | How sure |
|---|---|---|
| `tstamp` is when the save was made, in local time, and survives copying the file | S | Certain |
| `total_time_played` is whole seconds, time on bases included | S | Certain |
| `holes_visited` lists jump holes **flown through**, both ends at once. Holes only found are on the map's list (`visit`) | S | Certain for these saves |
| `[RandomMission]` is a job-board mission taken and not finished; its `reward` is the pay | S (2 of 2) | Certain |
| The game charges the listed prices, and gives 0.8 of them for a traded-in ship, its engine and power plant | S | One ship trade that comes out to the credit (-1,625). One case |
| Used equipment fetches 0.3 | D, C (see [Prices](#prices)) | Not tested by itself |
| `visit` flags: 1 seen, 31 a base's own object after landing, 41 and 45 a zone entered, 65 a faction met | S | Read off the data |
| When the game writes `AutoSave.fl`: on leaving a base, after a jump, and when a game ends while the pilot is docked. See [below](#when-the-game-writes-its-automatic-save) | C, S | Read in the code; two saves agree with the first and with what the story asks for. Watched in part in the flight of 2026-12-27 |

#### When the game writes its automatic save

Read on 2026-12-27 in copies of this install's `Server.dll` (loaded at `06CE0000`), `Content.dll` and `Common.dll`:

| When | Where in the code | What the save says |
|---|---|---|
| The pilot **leaves a base** | `Server.dll` `06D177B0`: the room is cleared (`06D178F9`), the save is made (`06D17937`), and only then the base is cleared (`06D1794E`) | Docked there, no room, title 1628. What was bought and sold there is in it |
| A **game ends** while the pilot is docked: back to the main menu, another game loaded, Freelancer left | By the same code. `Freelancer.exe` loads `Server.dll` in single player too. The end of a game (`005A8260`, by `005AA440`) calls the server's `DisConnect` (`Server.dll` `06D44FD0`), which first has the pilot leave the base (the call at `06D4506C`) | As above |
| A game ends **in space** | `Server.dll` makes no save in single player when the pilot logs out (`06D54403`) | |
| The pilot **arrives in a system** after a jump | `Server.dll`, the call at `06CEF9C7` | In space, title 1628 |
| The pilot **lands** | `Server.dll` `06D17630` makes no save in single player | |
| The story asks for it | `Content.dll` `06EC48E0`. Three of the install's mission scripts can do it at a base, all on landing: titles 32100, 32610 and 33115 | Docked, no room, a title of the story, before anything is traded |

It is left out at the four bases that forbid it, and once after a failed mission. Of the 30 saves two are docked without a room, one of
each kind: one with the title 32100, made on landing, and `AutoSave.fl` with the title 1628, made by the code for leaving a base.

**In the game it was watched in part,** in the flight of 2026-12-27: 50 minutes with the ship's memory on, which kept every save it saw.
Saves were made on taking off (docked, no room), on arriving in another system (in space), at some points of the story, and just before
the game was left while docked. A new automatic save first has a name like `Save` with four characters behind it, and then becomes
`AutoSave.fl`. **Not watched:** a game that ends in space, going back to the main menu or loading another game, and that an ordinary
landing leaves no save.

At the end of a game there are two calls, one after the other. The second logs the pilot
out and makes no save in single player. The first one, the leaving of the base, does.

### The star map

| Fact | Source | How sure |
|---|---|---|
| `visit = 128` in `universe.ini` keeps a system off the game's own map. Six systems here: St01, St02, St02c, St03, St03b, FP7_system | W: forum posts [37829](https://the-starport.com/forums/post/37829) and [37883](https://the-starport.com/forums/post/37883), of which only search excerpts were read; F for which systems | Fairly. Not compared with the game's map |

### Live functions (`live = probe`)

Eighteen functions exported by `server.dll`, all `__cdecl`, found by their decorated names. They are declared in
`src/plugin/live/game_decls.h`.

| Fact | Source | How sure |
|---|---|---|
| What each function takes and returns | Its decorated name, run through Windows' `UnDecorateSymbolName`; D, H | Sure |
| `EnumerateCargo` calls back with the good's id, the count and the slot, and does not look at the result | C (`06D54D20`) | Sure for the file on disk |
| `pub::SinglePlayer` is false in multiplayer | D; C for what it reads | Good. True at the main menu as well |
| `GetSystem(1)` gives -2 before a game is loaded | C (`06D54A80`) | Sure for the file on disk |
| `GetNumKills`, `GetNumMissionSuccesses`, `GetNumMissionFailures` give the save's `num_kills`, `num_misn_successes`, `num_misn_failures`, which are 0 in every single-player save looked at | D, S | Fairly |
| All of it in the running game | nobody | **Not run in the game yet** |

### SQLite

| Fact | Source |
|---|---|
| Version 3.55.0, released 2026-12-07; the zip and its hash | https://www.sqlite.org/download.html, fetched 2026-12-26 |
| The hash of `sqlite3.c` | https://www.sqlite.org/changes.html |
| Which compile options are advised | https://www.sqlite.org/compile.html#recommended_compile_time_options |
| Public domain | https://www.sqlite.org/copyright.html |

The hashes, every compile option and its reason are in `third_party/sqlite/README.txt`.
