# For modders and developers

TradeView is a 32-bit DLL in C++17, loaded by Freelancer from `[Libraries]` in `dacom.ini`. It is released under
the MIT licence: see the file `LICENSE` in the root of the project.

The source is on GitHub. The address is on the page
[Installing and removing](Installing-and-Removing.md#where-to-get-it-and-where-to-report-a-problem).

Three documents in the project go further than this page:

- `CONTRIBUTING.md`: the rules for changing anything, and how to build and test. **Read it first;**
- `docs/design.md`: how everything is built, what was measured, and why it is done this way;
- `docs/references.md`: addresses, sources, and what each line of the log answers.

## Layout of the source

| Folder | What is in it |
|---|---|
| `src/plugin/hooks` | How the DLL attaches itself to the game: Direct3D 8, DirectInput, the window's messages, and the message loop while something is typed |
| `src/plugin/render` | The window, its look, the pictures, the Direct3D 8 drawing code for Dear ImGui |
| `src/plugin/ui` | One file per tab, and helpers they share: names that lead to a page (`ui_common`), the line at the top (`head_line`), what is left out in a narrow window (`fit`). Reputation and Black Market each have a second file that puts everything into words and knows nothing of drawing |
| `src/plugin/data` | The background thread that reads the game's data and the saves, and keeps the ship's memory |
| `src/plugin/live` | What asks the running game and tells it something, through functions it exports: the writer of the living market's prices (`economy = on`), the Map's button for waypoints (`waypoints`), whether it is a multiplayer game (`multiplayer`), and an experiment that only reads (`live = probe`) |
| `src/plugin/config.*`, `log.*`, `sound.*` | Settings, log file, sounds |
| `src/fldata` | A library that reads the game's files and works everything out. No graphics, no running game needed |
| `src/store` | A small wrapper around an SQLite database, for the ship's memory |
| `src/tools/fldata_dump` | A command-line viewer for the data. Not built by default |
| `tests` | Unit tests, and in `tests/host` a stand-in for the game |
| `pack` | The [module pack](Modules.md): the script that makes it, what it makes, and its test |
| `third_party` | Dear ImGui, the Direct3D 8 headers, SQLite |

*Dear ImGui* is the library that draws the window's buttons, tables and text.

### Which part does what

`src/fldata` can be used without the plugin. The larger parts:

| Files | What they answer |
|---|---|
| `index`, `universe`, `market`, `goods`, `resources` | Everything in the data files, joined and named |
| `routes`, `search`, `access` | What to carry; who trades what; what this pilot may buy |
| `holdsales` | Where what is aboard can be sold, from where the pilot is |
| `savegame`, `pilot`, `snapshot` | What a save says: where the player has been, the pilot, and everything that can change |
| `lineage` | Which save follows which, which careers there are, and what was gone back on |
| `events`, `eventwords` | What happened between two saves, put together into flights, and that in words |
| `ledger` | Where the credits came from and went, the best runs, the goods traded |
| `factions`, `reprules`, `repplan` | Who the factions are, how an act moves a standing, and what a pilot can do to raise one |
| `contraband`, `exposure`, `smuggle`, `risk` | What is outlawed, who patrols where, three ways for a run, and the Scan column |
| `economy` | The living market: from the trades of a career and the time played to what each base pays that only buys a good. Where a good is for sale its price never moves; why, and every number of it with its reason, is at the top of `economy.h` |
| `modules` | The six levels of the ship's computer, which of them the game knows, the highest one aboard, and which pages that leaves off |
| `lore`, `basepage` | Rumours, news and descriptions |
| `starmap` | Where everything on the Map goes |
| `waypoints` | The way on the Map as the waypoints the game's navigation takes |
| `utf`, `image`, `sound` | The game's pictures and sounds |

In `src/plugin/data`:

| Files | What they do |
|---|---|
| `game_data` | The background thread: what is read, and in which order |
| `memory`, `remember.h` | Works out the history, and takes in each new save |
| `remembered`, `snapshot_code` | The tables of `computer.db`, and how a save is packed into it |
| `page_data` | The rules of standing, the patrols and the rumours for the two pages that need them |
| `kept_pick` | `picked-route.txt`: what is picked, so that it is picked again at the next start |
| `economy` | Works the living market out after each save, for the page and for the writer in `src/plugin/live`, and takes in what became of the prices |

The [ship's memory](The-Ships-Memory.md) has a page of its own for players. How it is built is in `docs/design.md`.

## Building

You need Visual Studio 2022 or its Build Tools, with "Desktop development with C++". The CMake that comes with it
is found by itself.

```powershell
.\scripts\build.ps1            # Release: dist\TradeView.dll, the test programs
.\scripts\build.ps1 -NoTests   # without the test programs
.\scripts\build.ps1 -Clean     # from scratch
```

The result is one DLL with the C runtime built in. It uses only DLLs that Windows has: `KERNEL32`, `USER32`,
`SHELL32`, `WINMM` and `MSACM32`.

SQLite is compiled into the DLL as well. That is why the DLL is about 3 MB.

`third_party` is part of the project. `scripts\fetch-third-party.ps1` fetches Dear ImGui and the Direct3D 8
headers again and checks each file against a SHA-256 written down in it; with `-Check` it only checks the files that are there. SQLite
is not in that script, see `third_party\sqlite\README.txt`.

`build.ps1 -Tools` also builds `fldata_dump.exe`. On the development machine the antivirus removed it, so it has
never been run there.

## Tests

No test starts the game or changes an install.

### Unit tests

```powershell
.\scripts\run-unit-tests.ps1
.\scripts\run-unit-tests.ps1 -GameDir '<your Freelancer folder>' -SaveDir '<your save folder>'
.\scripts\run-unit-tests.ps1 -Filter routes
```

The first form uses small files made for the purpose, among them a made-up install with five systems. The second
also reads a real install and real saves. It only reads them. Tests that need them are skipped otherwise.

What they prove: files are read correctly, also damaged ones; routes, ways, limits and lists come out as worked
out by hand; standings, flights and accounts come out as in real saves; the database survives being killed in the middle
of writing. They also write the pictures of the tabs to `build\x86\test-results\tab-icons`, to look at.

### The overlay test

```powershell
.\scripts\run-host-test.ps1 -Stack native
```

A small program that calls itself `Freelancer.exe` loads the DLL the way the game does and draws a known picture.
It then presses F11, clicks through the tabs, types, saves a "game", changes the screen size, and compares what it
sees. The screen it draws is one of 1920 x 1080, which is what the pages are laid out for. It shows a window for a minute or two, or for
some seconds, depending on the run. Where your screen has no room for a window of that size, the window is smaller and what is tested is
the same. Pictures and the log go to `build\x86\test-results\`.

| Add | What that run proves |
|---|---|
| `-Stack native` | Everything works on plain Direct3D 8; after closing, the picture is the same as before opening |
| `-Stack game -GameDir <install>` | The same with copies of the install's own DxWrapper and ReShade |
| `-FirstRun` | It works from a folder Windows has never run it from, when Windows' compatibility layer steps in |
| `-Fault`, `-Fault -Throw` | A fault in TradeView's drawing does not harm the game |
| `-Fault -OutOfStack <where>` | The same when the stack runs out inside TradeView, on the game's own thread and in the sounds. `where` is `drawing`, `messages`, `mouse`, `mousedata` or `keys` (a key typed into a text box) |
| `-SlowData` | The window can be opened before the data has been read. With `-Brief` every tab is brought up before that, too |
| `-ShowAll` | `show = all` |
| `-SaveFaults` | The tabs are there even if every look at the saves fails |
| `-Remember` | The ship's memory, as it ships: saves that were written over stay in the log. The same folder is started a second time (results in `second-start\`), and no save is stored twice. Without it a run with the made-up saves has `remember = off`. Not together with `-Live` or `-SaveFaults` |
| `-PlainLook` | `font = system` and no fade. With `-GameDir <install>` the game's font is there and has to be left alone |
| `-GameDir <install>` with `-Stack native` | The window in the game's own font |
| `-DataDir <install>` | Real data in the tabs. Everything is shown |
| `-DataDir <install> -SaveDir <saves>` | Real data, limited to what the newest real save has visited |
| `-Large` | The tabs at 2560 x 1600, where the window is drawn larger |
| `-Small` | The same as without it at 800 x 600: not everything has room there, but nothing may fail, and everything the run presses must be within reach |
| `-Brief` | Nothing by itself: each tab is brought up once instead of going through all that is on it. For runs that are about something else, such as `-FirstRun`, `-SlowData` and `-PlainLook`. It takes seconds. Not together with `-Fault`, `-Live` or `-SaveFaults`, which do not go through the tabs |
| `-Locked` | The made-up game has two of the six levels of the ship's computer, and the pilot the lower one: the page of the other says what is missing, and comes on with the save in which it was bought |
| `-Mouse window`, `-Mouse loader` | The window can be clicked where its mouse does not come the usual way. `window`: `mouse = window`, with no mouse message at all, as in the real game. `loader`: with another program's `dinput8.dll` beside the game. The real cursor is not moved |
| `-Live <which>` | The live probe, against stand-ins for the game's DLLs. `which` is `read`, `missing`, `fault`, `nogame`, `off` or `other`. `off` and `other` are also the only runs that go through the orders in which keys can be pressed and let go, with F11 and with a letter as the hotkey |
| `-Live prices`, `-Live preview`, `-Live economy`, `-Live failing` | The prices of the living market, against the same stand-ins. `prices`: they are set, read back and put back, with `test_economy_factor`. `preview`: nothing is set. `economy`: the whole way with `economy = on` and the ship's memory, from a save to the trader and to the pages. `failing`: the game's function that sets a price fails on the way, and the pages go back to the prices in the files |

The window opens behind the others and does not take the keyboard, so you can go on working while it runs. Do not close it, drag it or
click into it: that can make a run fail.

### The installer's test

```powershell
.\scripts\run-install-test.ps1
```

It runs `install.ps1` on a made-up install under `build\` and checks, among other things, that taking TradeView out
leaves `dacom.ini` exactly as it was: 125 checks. This one needs PowerShell 7 (`pwsh`).

### The module pack

```powershell
python pack\make_pack.py --game '<your Freelancer folder>'   # makes pack\TradeView-modules anew; the install is only read
python pack\make_pack.py --check                             # is it still what the script makes? writes nothing
python pack\test_pack.py
```

Levels, prices, bases and texts are tables at the top of `make_pack.py`; `src\fldata\modules.cpp` has the same six nicknames in the same order, and a test compares them. The names and descriptions go into `TVModules.dll`, which has no code in it: the
script builds it with `rc.exe` and `link.exe`, both part of what [building](#building) needs, and the same tools make the same bytes of the same texts. A copy is kept in
`pack\prebuilt`, so that the pack can be made without them while no text changes. `--check` does not trust that copy: it builds the DLL once more and
compares. `make-release.ps1` asks it before it packs anything.

### The release's test

```powershell
.\scripts\run-release-test.ps1             # opens a window, for about two minutes
.\scripts\run-release-test.ps1 -NoWindow   # without starting the DLL
.\scripts\run-release-test.ps1 -Archive .\build\release\TradeView-0.6.3.zip   # the file you are going to upload
```

It needs PowerShell 7. It brings the build up to date, then goes through these:

1. **What is in the two archives,** TradeView's and the [module pack](Modules.md)'s: the files, compared with a list; the texts, compared with the tree;
   the settings, which have to be exactly those that ship; every version that is named; and the DLLs. `TradeView.dll` has to be the one `build.ps1` makes of
   this tree, but for the time it was built at. `TVModules.dll` has to be the one that `pack\make_pack.py` makes, byte for byte.
2. **Installing from it:** the unpacked files are marked as downloaded, and TradeView is installed, updated and removed with the very lines
   that `README.txt` gives, in Windows PowerShell with scripts switched off, as Windows ships it. Then the installer's test runs in that
   folder. The module pack is put into a made-up game and taken out again with its own two `.bat` files.
3. **Running it:** the overlay test, with the DLL and the `TradeView.ini` that had been installed.
4. **`make-release.ps1`:** a copy of the files is spoiled in one way after another. No archive may be made of it, and no older one may
   stay.

With `-Archive` it takes that file and the module pack's beside it, only reads them, and leaves the last part out. Without it, it makes both first. As long as there
are places marked "TO FILL IN", that is a trial and no release, and the last lines say so.

## The pictures in this wiki

```powershell
.\scripts\take-pictures.ps1 -GameDir '<your Freelancer folder>'
.\scripts\take-pictures.ps1 -GameDir '<your Freelancer folder>' -OutDir .\build\try   # to look at them first
```

It starts the stand-in twice, at 1920 x 1080, with the data of that install, which it only reads, and the saves of a made-up pilot. It
goes through the steps in `tests\pictures\visited.txt` and `everything.txt`, cuts the window out of the screen, and writes the pictures
to `docs\wiki\images`. It takes about a minute, and uses the DLL that was built last. If one step fails, no picture is replaced.

- **What a picture has to show** is in the comment under it in the page, `<!-- PICTURE: ... -->`. Look at each one before you commit it.
- **The pilot's career** is written by `tests\pictures\make_career.py`. No picture shows anybody's real saves.
- `map-legend.png` is the one picture that is not made this way.

## Settings for the tests

These lines in `TradeView.ini` are there for the tests. They are not in the file that is shipped. None of them writes to a file of the game
or to a save. What they can do is make the plugin read other folders, wait, or fail and switch its window off until the next start.
`test_economy_factor` changes the prices in the running game, but only with `economy = on`. With `test_save_dir` the saves of that other
folder go into `computer.db`, if `remember` is on.

**They work in every build, also in the one players have, and that is on purpose.** The DLL that is tested has to be the DLL that is
shipped: the release's test, the flight in the game and the upload all take one and the same archive. A second kind of build without these
lines would be one that nobody has flown.

| Line | What it does |
|---|---|
| `test_exe_dir` | Read the data of the install with this `EXE` folder |
| `test_save_dir` | Look for saves in this folder |
| `test_save_faults` | Every look at the saves fails while the save folder holds a file `fault.txt` |
| `test_data_delay_ms` | Wait this long before reading the data |
| `test_fault_frame` | Fail on purpose while drawing this frame |
| `test_fault_throw` | Make that a C++ exception |
| `test_fault_stack` | Run out of stack instead: 1 while drawing (`test_fault_frame` says when), 2 at a message to the window, 3 and 4 as the game reads its mouse; with each of them in the sounds as well |
| `test_sound_silent` | Play the sounds with no volume |
| `test_economy_factor` | With `economy = on`: in place of the living market's prices, every trade good costs this many times its own price, up to 20. To see in the game whether prices can be set at all |
| `test_map_route` | A route for the Map, as base, base, good. F9 on the Map picks it |

## Rules the project keeps

They are in `CONTRIBUTING.md`, with the reasons. The short form:

- The game's files and saves are only read. One line in `dacom.ini` is the only change to an install.
- In the running game two things can be changed, both in single player: the prices of trade goods, only if the player has set `economy = on`, and the
  waypoints of the game's navigation, only when the player presses the button for it.
- The plugin writes to its own folder and nowhere else. No network.
- Only the calls that the game itself makes are hooked, and the message loop of its window, for what is typed into a text box. No code is patched, no fixed addresses in `Freelancer.exe`.
- What fails is left out, with one line in the log. The game carries on.
- No file is read on the drawing thread.
- Tests come first, and what is not known is said to be not known.

## Adding a tab

1. **Work things out in `src/fldata`,** in a file of its own with unit tests. A tab only shows results.
2. **If it needs more from the disk,** read it on the background thread, in `src/plugin/data` (`page_data.cpp` is a short example),
   and hand it to the tabs as something that no longer changes.
3. **Write `src/plugin/ui/<name>_tab.cpp`** with a function `void DrawName(const Frame& frame)`. Declare it in
   `ui.h`, and add a value to `enum Tab` there, before `kTabDiagnostics`.
4. **Add it to the window** with one line in the table in `src/plugin/ui/tabs.cpp`: its value, its name, the level of the computer it needs
   (`fl::Module::None` if it needs none), and its function. The bar goes by that table, and a test fails if a value of `enum Tab` is not in it.

5. **Draw its picture:** a case in `DrawTabIcon` in `src/plugin/ui/tab_icons.cpp`. The pictures are lines, drawn by the plugin
   itself. There are no picture files.
6. **Add the files** to the target `TradeView` in `CMakeLists.txt`.
7. **Be ready for missing things.** `frame.pilot` is null without a save, and `frame.known` is null when everything is
   shown. `frame.lore`, `career`, `history`, `repRules`, `patrols` and `mentions` are null until they have been read.
   `frame.history` can be another one in the next frame: keep no pointer into it.
8. **Remember results.** Work a list out when a setting, `frame.knownVersion` or `frame.history->version` changes, not in every
   frame.
9. **Take colours from `render/style.h`** and names, limits and number cells from `ui/ui_common.h`, so that the new tab
   looks and speaks like the others.
10. **A name that leads to another tab** is drawn with `NameLink`, or `RowNameLink` in a table, and a sentence with such names with
    `TextWithNames` (`ui/ui_common.h`). They draw the line under it and do nothing where the other tab has nothing to show. For anything
    else that opens a page there is `LeadTo`.
11. **Add checks** to the overlay test in a file `tests/host/check_<name>.h`.

## Making a release

```powershell
.\scripts\make-release.ps1
.\scripts\make-release.ps1 -Trial   # although there are places to fill in; not for publishing
```

This makes `build\release\TradeView-<version>.zip` and, with the [module pack](Modules.md), `TradeView-modules-<version>.zip`, with the version from
`src\plugin\version.h`. Both are made or neither. For the second it needs Python 3, to ask `pack\make_pack.py` whether the pack is what it makes.

**It builds the DLL itself.** It copies the sources into a new folder, `build\release-source`, and builds them there from nothing. The DLL
in `dist` and the one of the last build are not used, so the archive cannot hold a DLL from other sources.

**What is the same from build to build.** Two builds of the same sources with the same compiler make the same DLL, but for the time: it
stands twice in its header and once in the first line of its log. `run-release-test.ps1` checks that. So no two archives are the
same byte for byte, and a SHA-256 belongs to one file. The script needs PowerShell 7, because Windows PowerShell packs the same files in
another way; another version of PowerShell 7 may do so too. Whoever wants to know whether a published archive comes from this source
can build it and let `run-release-test.ps1 -Archive` compare the two.

**Before a release, once:** the test that cuts save games short, as a file is that was not written to its end, and asks that none is taken for a
whole one. In the usual runs it goes all the way through a few of your saves only, because each takes seconds. With this it does so with all of
them:

```powershell
$env:FLHDE_EVERY_CUT = '1'
.\scripts\run-unit-tests.ps1 -GameDir '<your Freelancer folder>' -SaveDir '<your save folder>' -Filter full_c3y_the_real_saves
Remove-Item Env:FLHDE_EVERY_CUT
```

**Test, try in the game and upload one and the same file.**

In the first archive there is one folder, `TradeView-<version>`. In it, in the folders they have here, because `install.ps1` looks for the DLL
in `dist` beside its own folder:

- `README.txt`, a short guide for players, and `Install TradeView.bat` and `Remove TradeView.bat`, which start `scripts\install.ps1` with a
  double click. Here all three are in `docs\release`;
- `dist\TradeView.dll` and `dist\TradeView.ini`;
- `scripts\install.ps1`;
- `LICENSE`;
- what comes from others, and under which licence: `third_party\README.md`, and in the folders under it the licences of Dear ImGui, of its
  font ProggyClean and of d3d8to9, which ask for it, and the note about SQLite, which does not.

The texts get Windows' line endings.

An older archive of the same version is deleted first. The script then stops, and says why, if

- a file is missing;
- `README.md`, `README.txt`, `CMakeLists.txt` or the first heading of `Version-History.md` is about another version than `version.h`;
- `TradeView.ini` has a setting that is only for tests, `test_...` or `live`;
- a file for the archive still has a place marked "TO FILL IN";
- the build fails, or makes a DLL of another version;
- a file has your user name, your computer's name or a folder of your computer in it.

At the end it prints the SHA-256 of the archive. Publish it beside the archive, so that everybody can see that they have the same file.

## Other people's work

| What | Licence | Used for |
|---|---|---|
| [Dear ImGui](https://github.com/ocornut/imgui) v1.91.9b, © Omar Cornut | MIT | The window. Part of the DLL |
| The font [ProggyClean](https://github.com/bluescan/proggyfonts), © 2004, 2005 Tristan Grimmer, which Dear ImGui brings along | MIT | For when no other font can be read. Part of the DLL |
| Two headers from [d3d8to9](https://github.com/crosire/d3d8to9), © Patrick Mours | BSD 2-Clause | The declarations of Direct3D 8. None of its code is in the DLL |
| [SQLite](https://www.sqlite.org/) 3.55.0 | Public domain | The database behind the ship's memory. Part of the DLL |

Nothing was copied from FLUF (AGPL), from FLHook or from the
[Freelancer Decomp project](https://github.com/chaosgrid/Freelancer-Decomp). They were read to learn how the game works. Which
fact comes from where is in `docs/references.md`.

Freelancer and Freelancer: HD Edition are the work of other people. TradeView contains none of their files. The
pictures in this wiki show the game's own artwork and texts, as they appear in the window.
