# Contributing to TradeView

Thank you for looking into this. This page has the rules that every change has to keep, and how to build and test. The rules
are few, but they are strict, because TradeView runs inside somebody else's game.

- What the mod does: the [wiki](docs/wiki/Home.md).
- The layout of the source, every test run, and how to add a tab: [For modders and developers](docs/wiki/For-Modders-and-Developers.md).
- Why it is built this way, and what was measured: [docs/design.md](docs/design.md).
- Where each fact about the game comes from: [docs/references.md](docs/references.md).

## Reporting a problem

Open an issue on GitHub, or leave a comment on the mod's page on ModDB. Say what you did, what you expected and what happened.
Add the log, `%LOCALAPPDATA%\TradeView\TradeView.log`; copy it before you start the game again. Look through it first, because everybody
can read it there: it names the folders of the game and of your saves, usually with your Windows user name in them, and your pilot.

Please do not attach `computer.db` or your saves unless you are asked to. They hold your whole career.

## The rules

### What TradeView may touch

1. **The game's files are never changed.** The only change to an install is one line added to `EXE\dacom.ini`, with the player's
   consent, after a backup has been made.
2. **The game's files and the saves are only read.** Open a save so that the game can still write, rename or delete it.
3. **TradeView writes only in its own folder,** `%LOCALAPPDATA%\TradeView`: the log, the small file `picked-route.txt` while something is picked, and the
   database `computer.db` with the files that belong to it. Never in the game's folder, never beside a save.
4. **Nothing in the running game is changed:** no credits, no cargo, no standing. Besides the calls and messages that go through TradeView
   (see below) there are three exceptions. One touches none of the game's data: the reserve of the stack, under
   [How it behaves](#how-it-behaves). The second is **prices, and only if the player has set `economy = on`**: in single player, after the game has saved, never at the base the pilot
   is docked at, through a function the game exports and that is found by its name, each one read back, and put back when the pilot is gone or others join
   (`src/plugin/live/economy_writer.h`).
   It ships switched off. The third is **the waypoints of the game's navigation, and only when the player presses the button for it**: in single player,
   not during a mission, through a function the game exports and that is found by its name. They are taken out again only by the player's own press, and
   only if TradeView set them (`src/plugin/live/waypoints.h`). Do not add another.
5. **No network.**

### How it is attached to the game

*Hooking* means having a call go through TradeView first.

1. **Only calls that the game itself makes are hooked:** `Direct3DCreate8` in `d3d8.dll`, then `IDirect3D8::CreateDevice`, then
   the device's `Reset` and `Present`; and DirectInput's `GetDeviceState` and `GetDeviceData`. The window's messages are read by
   chaining to its window procedure. One thing more, only for what is typed into a text box of the window: a `WH_GETMESSAGE` hook on the thread of the game's window, never on another thread or
   program. It keeps key messages from the game while such a box has the keyboard, and passes everything on untouched otherwise (`MessageTaken` in `src/plugin/hooks/input_hook.cpp`). Do not use it for anything else.
2. **Nothing below that is touched.** Not `d3d9.dll`, not `dxgi.dll`, not DxWrapper, not ReShade. `d3d8.dll` and `d3d9.dll` are
   never replaced.
3. **The way it is done is settled:**
   - Direct3D: the import slot of `RP8.dll` is redirected, and the game is handed objects that pass every call through.
   - DirectInput: entries 9 and 10 of the device method table in `dinput8.dll` are replaced in place, and what they held is
     called.
   - No code is patched, and there is no hooking library. The code at those places can belong to DxWrapper, ReShade or
     security software.
   - An object is never given a private copy of its method table. That was tried, and crashed under Windows' compatibility
     layer.

   If you change any of this, run all five of these again: native, native `-FirstRun -Brief`, game, native `-Fault` and
   game `-Fault` (see [Testing](#testing)).
4. **No fixed addresses in `Freelancer.exe`.** If there is truly no other way, check the version of the file first, leave the
   feature off when it is another one, and say so in the documents.

### How it behaves

1. **Fail soft.** If something cannot be done, write one line to the log and leave it out. A fault in TradeView must never become
   a fault of the game. For the same reason TradeView asks Windows once, on the game's own thread, to keep 32 KB of its stack in reserve
   (`KeepRoomForTheEnd` in `src/plugin/stack.h`): without that, a stack that runs out inside TradeView ends the game before the fault can
   be caught. It is the only thing TradeView sets for a thread of the game. Do not add another.
2. **`DllMain` does as little as possible:** read the settings, open the log, install the first hook. Everything else starts with
   the first picture on the screen.
3. **No file is read on the drawing thread.** That is the background thread's job. The drawing thread gets finished things that no
   longer change.
4. **Say what is not known.** What was read, what was measured and what is a guess are kept apart, in the documents and on the
   screen. Do not show a percentage where there is only an estimate.

### How it is built

1. **Win32 (x86) only,** because the game is. CMake, MSVC v143, C++17, the C runtime linked in (`/MT`).
2. **One DLL that needs nothing but Windows.** No other DLL to ship.
3. **No warnings.**
4. **LF line endings, and no conversion.** Git is told to store every file byte for byte (`.gitattributes`). Test files, such as
   game data and saves, must keep their bytes, whatever line endings they have. Make sure that your editor does not change them.

### What may be copied

1. TradeView is under the MIT licence. By contributing you agree that your part is too.
2. **FLUF is under the AGPL.** Read it for ideas, and copy nothing from it. Nothing has been copied from FLHook or the
   Freelancer Decomp project either; both were read for facts.
3. **None of the game's files go into the project,** nor any of HD Edition's. Tests use files made by hand.
4. `third_party` holds unchanged copies. Configure them from outside. If you add something, its licence goes into that folder, into the
   lists in `third_party\README.md`, `README.md` and `docs\release\README.txt`, and, if it asks for it, into the archive
   (`scripts\make-release.ps1`).

### The database

1. The steps in `kSteps` (`src/plugin/data/remembered.cpp`) are how an old `computer.db` becomes a new one. **A step that was in
   a release is never changed.** Add a new one at the end.
2. If you add a field to `fl::Snapshot`, the build stops at a `static_assert` in `snapshot_code.cpp`. That is on purpose: the field
   has to be stored as well, or it would be lost without a word. The comment there says how.
3. A file made by a newer version is left alone. A damaged one is renamed, never deleted.

## Building

You need Visual Studio 2022 or its Build Tools with "Desktop development with C++". The CMake that comes with it is found by
itself.

```powershell
.\scripts\build.ps1            # Release: dist\TradeView.dll and the test programs
.\scripts\build.ps1 -NoTests   # without the test programs
.\scripts\build.ps1 -Clean     # from scratch
```

### If your antivirus objects

TradeView attaches itself to a game, and a new, unsigned program that does so looks suspicious. On the development machine the
antivirus removed `fldata_dump.exe`, a command-line viewer for the game's data, shortly after it was built. That is why it is
built only with `.\scripts\build.ps1 -Tools`.

**Do not work around it:** no renaming, no packing, no switching off protection from a script. Whether to allow a file is the
decision of whoever owns the computer.

## Testing

**Tests come first.** Write the test, see it fail, then write the code.

**No test starts the game, and none changes an install or a save folder.** Keep it that way. Give a test its own folder under
`build\`. Do not test against a running game.

```powershell
.\scripts\run-unit-tests.ps1                     # files made by hand
.\scripts\run-unit-tests.ps1 -GameDir '<your Freelancer folder>' -SaveDir '<your save folder>'
.\scripts\run-host-test.ps1 -Stack native        # the window, in a stand-in for the game
.\scripts\run-host-test.ps1 -Stack game -GameDir '<your Freelancer folder>'
.\scripts\run-install-test.ps1                   # install.ps1, on a made-up install; needs PowerShell 7
.\scripts\run-release-test.ps1                   # makes both archives, installs from them and runs TradeView; needs PowerShell 7 and Python 3
.\scripts\run-release-test.ps1 -Archive <file>   # the same with archives that are there already
python pack\test_pack.py                         # the module pack; with --game '<your Freelancer folder>' also whether it fits that install
```

Every run ends with how many checks there were and how many failed. The number that failed has to be 0.

| You changed | Run at least |
|---|---|
| `src/fldata` or `src/store` | The unit tests, also with a real install if you have one |
| A tab | The unit tests; the window test native, `-ShowAll`, `-Large` and `-Small` |
| `src/plugin/data` | The unit tests; the window test native, `-SlowData -Brief`, `-SaveFaults` and `-Remember` |
| `src/plugin/hooks` or `src/plugin/render` | The five runs named above, `-Live off` (the orders of key presses), and `-Fault -OutOfStack` with `drawing`, `messages`, `mouse`, `mousedata` and `keys` |
| `scripts\install.ps1` or `dist\TradeView.ini` | The installer's test |
| `scripts\make-release.ps1`, or which files a player needs | `.\scripts\run-release-test.ps1` |
| `src/plugin/live`, or what a page says of prices | The unit tests; `-Live prices`, `-Live preview`, `-Live economy` and `-Live failing` |
| `pack` | Make the pack anew with `make_pack.py --game`, then `python pack\test_pack.py --game` and the unit tests |

**The window test opens a window, but behind the others, and does not take the keyboard.** You can go on working meanwhile. Do
not close that window, drag it or click into it: that can make a run fail. The last lines of a run say how often its window was
activated all the same.

**Test files with names like `test_c3s_fable_smuggle.cpp`, `test_r3a-fable_config.cpp` or `test_c1_opus_history.cpp`** were written by
independent reviewers of 0.5.0. Those were AI agents (see [How it was made](README.md#how-it-was-made)), and their tests were kept under the
name they came with. `review` or `r` and a number is a review of one part of the program, `c` and a number a check of what was put right
after a review, and a letter behind the number stands for the part. `opus` and `fable` are the Claude models the reviewers ran on. A comment
there may say that a test fails: it did when it was written, and that was the finding. A comment may also name a report or a folder that you
do not find: those were working files and are not in the project. Leave these names as they are, and name a new test after what it tests.

**Pictures** of each run are in `build\x86\test-results\`. Look at them when you have changed how something looks, at 1920 x 1080
(the default) and at 2560 x 1600 (`-Large`). The pages are laid out for these sizes and larger ones. At 800 x 600 (`-Small`) not everything
has room; there it only matters that nothing fails and that everything can be reached.

**The pictures in the wiki** are made by a script, with a made-up pilot. When a page looks different from its picture, run
`.\scripts\take-pictures.ps1 -GameDir '<your Freelancer folder>'` and look at each picture before you commit it. See
[The pictures in this wiki](docs/wiki/For-Modders-and-Developers.md#the-pictures-in-this-wiki).

## Making a release

1. Set the version in `src\plugin\version.h`, `CMakeLists.txt`, `README.md`, `docs\release\README.txt` and `pack\player\README.txt`, make the module
   pack anew (`pack\make_pack.py --game`), and begin a new part in `docs/wiki/Version-History.md`. The next steps stop if one of them is forgotten.
2. Build, and run every test, `.\scripts\run-release-test.ps1` too.
3. In PowerShell 7, `.\scripts\make-release.ps1`. It builds the DLL once more from the sources beside it, from nothing, and packs what a
   player needs into `build\release\TradeView-<version>.zip`, and the module pack into `TradeView-modules-<version>.zip` beside it. It never takes a
   `TradeView.dll` that is there already, and the pack's `TVModules.dll` only if building it from its texts once more gives the same bytes. It refuses any
   file that has your user name, your computer's name or a folder of your computer in it, any that still has a place marked "TO FILL IN", and settings
   that are only for tests.
4. Test those two files: `.\scripts\run-release-test.ps1 -Archive .\build\release\TradeView-<version>.zip`. It takes the pack's from beside it, only
   reads them, and says their SHA-256 at the end. Step 2 tested another archive: no two are the same byte for byte. Then try it in the game, installed from the
   archive and not from `dist`.
5. Upload those very files, and publish the SHA-256 beside each. If you make the archives again, begin again with step 4.

## Writing it down

- What you found out about the game goes into `docs/references.md`, with its source and how sure it is.
- What you measured, and why something is built the way it is, goes into `docs/design.md`.
- What a player can see goes into the wiki under `docs/wiki`. Write for players first: short sentences, the words that are on the
  screen, and no promises about what has not been tried in the game.
- Links between those pages name the file, `[Map](Map.md)`, so that they work where the pages are, in this folder. If the pages are ever
  copied into a GitHub wiki, the `.md` has to come off every such link there, and the folder `images` has to go along.
- How to install and remove is said in three places: `README.md`, `docs/wiki/Installing-and-Removing.md` and
  `docs/release/README.txt`. Change all three.
- A new setting needs a line with a note in `dist\TradeView.ini`, a row in the tables of `docs/wiki/Settings.md` and
  `README.md`, and a line in the list in `scripts\run-release-test.ps1`, which knows what ships.
- Nothing personal: no names from your computer, no paths to your own folders, no picture of your own saves.
