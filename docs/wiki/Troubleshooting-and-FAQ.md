# Troubleshooting and FAQ

## The log file

Start here when something does not work. The log is a text file:

```
%LOCALAPPDATA%\TradeView\TradeView.log
```

Type `%LOCALAPPDATA%\TradeView` into the address bar of Windows Explorer to open its folder. The file is
replaced each time the game starts, so **copy it before you start the game again**. It stops at 16 MB; its last line then
says so. If Windows does not say where `%LOCALAPPDATA%` is, which hardly ever happens, the log, the ship's memory and the picked route are in a folder
`TradeView` in the folder for temporary files, `%TEMP%`.

The first line names the version of TradeView and when it was built, in UTC, which can be some hours off your own clock:
`TradeView 0.6.0 (ship's computer), built 2026-12-28 18:48:33 UTC`. The times in front of the lines are your computer's.

**Before you give the log to anybody, look through it.** It names the folders of the game and of your saves,
which usually contain your Windows user name, and your pilot's name and credits. Put something else in the place of what you do not
want to show. Do not add your saves or `computer.db`: they hold your whole career.

Report a problem on ModDB or on GitHub, where everybody can read it, and add the log. The addresses are on the page
[Installing and removing](Installing-and-Removing.md#where-to-get-it-and-where-to-report-a-problem).

## The script stops

| What it says | What to do |
|---|---|
| "running scripts is disabled on this system", or "is not digitally signed" | Type the whole line from [Installing and removing](Installing-and-Removing.md#with-the-script), with `powershell -ExecutionPolicy Bypass -File` in front |
| "The term '-ExecutionPolicy' is not recognized" | The first word of the line is missing. It begins with `powershell` |
| "needs administrator rights" | Most often the game is under `C:\Program Files`. See [If the game is under Program Files](Installing-and-Removing.md#if-the-game-is-under-program-files) |
| "Freelancer is running from this install" | Close the game. If you see no game, look for `Freelancer.exe` in Windows' Task Manager |
| "... is in use" | Close the game, or the program that has this file open |
| "... is read-only" | Right-click the file in Windows Explorer, choose Properties, and take the tick off "Read-only" |
| "does not look like a Freelancer install" | Give the folder that holds `EXE` and `DATA`, not `EXE` itself |
| "Illegal characters in path" | Leave out the `\` at the end of the folder's name |
| "A positional parameter cannot be found" | Put the folder's name between double quotes, `"` |

In each of these cases nothing was changed. Only if it says "This could not be put back as it was", look at the files it names:
`EXE\dacom.ini.bak` is the backup of `dacom.ini`.

## The window does not open

Look at the date of the log file.

**There is no log, or it is from an earlier day.** The game did not load the plugin. Check that:

- `TradeView.dll` is in the game's `EXE` folder. If you copied it there and it is gone, see
  [My antivirus removed it](#my-antivirus-removed-it);
- `EXE\dacom.ini` has the line `TradeView.dll` in its section `[Libraries]`, without a `;` in front;
- you started the game from the folder you installed it into.

The game keeps a log of its own, `%LOCALAPPDATA%\Freelancer\FLSpew.txt`. Search it for `TradeView.dll`:

| In the game's log | Meaning |
|---|---|
| `AddLibrary: DLL '...\TradeView.dll' [0.6.0]` | The game has loaded it. The number is its version |
| `unable to find dll 'TradeView.dll' in path` | The line is in `dacom.ini`, but the file is not in `EXE` |
| `unable to load dll 'TradeView.dll', ignoring...` | The file is there, but Windows did not load it. See [My antivirus removed it](#my-antivirus-removed-it) |
| Nothing | The line is not in `dacom.ini`, or is switched off |

Only the first was seen in the game, with an earlier version. The other two are in the code of the part that loads the plugins. This
file, too, usually contains your Windows user name.

It can also be that an older `Freelancer.exe` is still running, for example one that hung when you closed it. It keeps TradeView's log file
for itself, so the new game writes none. Look for it in Windows' Task Manager.

**The log is new.** Search it for these words:

| In the log | Meaning |
|---|---|
| `overlay stays off` | TradeView could not attach itself to the game. The line says at which step |
| `the overlay is switched off for this session` | Something went wrong while drawing. It is off until you start the game again |
| `settings:` | Which `TradeView.ini` was read, and what TradeView took from it, setting by setting. `hotkey` is the key that opens the window. A second line, `not understood, and left as they ship`, names values that made no sense |

If neither of the first two is there, another program may be taking the key. Set another `hotkey` in the
[settings](Settings.md).

## The window opens but the lists are empty

| What it says | What to do |
|---|---|
| "Reading the game's data files..." | Wait a second |
| "The game's data files could not be read: ..." | The text after it is the reason. The log has more, on lines with `data:` |
| "No save game was found, so nothing counts as visited yet." | See [below](#no-save-game-was-found-so-nothing-counts-as-visited-yet) |
| "Multiplayer game: the server keeps your pilot, so nothing counts as visited." | Set `show = all` in `EXE\TradeView.ini` and start the game again. See [Multiplayer](Multiplayer.md) |
| "You have not landed anywhere yet.", or "0 bases ..." at the right end of the line at the top | Land on a base and save, or [show everything](First-Steps.md#showing-everything) |

For an empty list in Trade Routes see
[When the list is empty](Trade-Routes.md#when-the-list-is-empty).

### "No save game was found, so nothing counts as visited yet."

TradeView knows who you are and where you have been from the game's single-player saves on your computer. It found none it could read. Which of these is it?

- **You have just begun a game.** Save once, or take off from a base, which makes the game save. The lists fill within a few seconds.
- **You play on a server.** The server keeps your pilot, and there will be no save. Close the game, set `show = all` in `EXE\TradeView.ini` and start it again:
  Trade Routes, Stations, Items, Map and Black Market then have every base, with the prices in your own game's files. Reputation and the Log stay empty.
  [Multiplayer](Multiplayer.md) says what works there, page by page.
- **You have saves, and it does not find them.** The log says where it looks: "save games are looked for in".

## The log does not go back far enough

The game writes over its automatic save. TradeView remembers those saves only from the day it was installed, and only
while `remember` is on. What was written over before that is lost.

If the log used to go back further, look at the line at the bottom of the page [Log](The-Ships-Log.md):

| What it says | What to do |
|---|---|
| "From N save games, back to ..." | The ship's memory is off, or cannot be used. If it cannot be used, "The ship's memory is not in use." stands behind it: point at these words to read why. More is in the log file, on lines with `data: memory:`. What they mean is on the page [The Ship's Memory](The-Ships-Memory.md#when-something-is-wrong-with-it) |
| "From the ship's memory and the save games: ..." | It works. `computer.db` was perhaps deleted, or replaced because it could not be used. Then there is a file `computer.db.damaged-` with a date beside it |
| "There are saves of 2 careers; this is the one being played." | The log shows the career with the newest save. Save in the other one, and it shows that |
| "2 saves could not be read." | They are left out. Point at the words to see which and why |

## My antivirus removed it

A DLL that is new, not signed and attaches itself to a game looks suspicious to an antivirus. Attaching itself is
what every window drawn over a game has to do. On the computer where TradeView is developed, the antivirus
removed one of the project's own programs, a command-line tool that is not part of the mod. It has not removed
`TradeView.dll` there.

Do not try to trick the antivirus. If you built the file yourself, or trust the place you got it from, you can
allow it in the antivirus. If you are not sure, leave it out: the game runs without it. If only the file is
gone, take the line out of `dacom.ini` too.

**A thing to try:** Windows marks files that were downloaded, and `TradeView.dll` still has that mark in the game's folder. Whether
Windows or an antivirus is stricter with it for that is not known. If you trust the archive, you can take the mark off before you unpack
it: right-click the archive, choose Properties, tick "Unblock" and press OK. Then unpack it and install again.

**Windows 11 may also block it by itself.** Its Smart App Control, where it is on, lets a program run only if it is signed or Microsoft
takes it to be safe. TradeView is not signed, so it may be blocked. This has not been tried. Whether Smart App Control is on stands in
the app Windows Security, under "App & browser control". Microsoft says that no exception can be made for a single program. Do not
switch it off for a mod: it guards the whole computer. Leave TradeView out then.

## The window opens, but nothing in it can be clicked

Version 0.6.3 puts two causes of this right. Up to 0.6.2 it was so if there was a `dinput8.dll` in the game's `EXE` folder, which some mods use to have themselves loaded, and
if `TradeView.ini` said `mouse = window`.

If it still happens, look in the log for the lines with `input:` and `hook:` and send them with your report. `pointer driven by` says where the window gets its mouse from. Say as well whether
a second pointer moves in the window, whether the game runs in a window or fullscreen, and at which resolution.

## The pointer does not move, or moves oddly

- Too fast or too slow: change `mouse_speed` in the [settings](Settings.md).
- It does not move at all: try `mouse = window`. The game then keeps receiving the mouse while the window is
  open, so the ship may turn with it.

## A key does nothing in a search box

Up to version 0.6.0 this was so for the keys that the game uses itself, Backspace and N among them. Version 0.6.1 puts it right. If it still happens, look
in the log for the last line with `keys for a text box`. It says how many presses came the usual way, how many TradeView had to find by itself, and how many it kept from the game. Send that line along with your report, and say whether you were docked,
and which screen of the base was open.

## The ship does something while I type

While a box of the window has the keyboard, the game should hear nothing of what you type. See that the cursor blinks in the box: when none has the keyboard, the game's keys work as always. If the
game acts on what you type all the same, look in the log for a line with `WH_GETMESSAGE`. If it says that Windows refused the hook, TradeView cannot keep these keys from the game on your
computer. Send that line along with your report.

## ReShade, DxWrapper and other overlays

HD Edition can come with DxWrapper, which translates the game's old graphics for newer Windows versions, and
ReShade, which adds effects to the picture. TradeView was made and tested with both. It does not change their
files.

- ReShade opens its own menu with the Home key. Do not use that key for TradeView.
- ReShade's effects also work on TradeView's window. In the tests its sharpening made thin lines on the Map look a
  little different. That does no harm.
- HD Edition's other graphics options (dgVoodoo, or the old Direct3D 8 file) have not been tried.

## Fullscreen, Alt+Tab and changing the resolution

These should work with the window open. Version 0.3.0 went through several changes between fullscreen and windowed
in the game with its window open. When the screen size changes, the window is put back in the middle and made to
fit. Text and controls take the size that goes with the new screen, unless you have set `ui_scale`. That is new in 0.5.0 and has been
tried outside the game only, there also with DxWrapper and ReShade. If the window does not come back, close it with Esc and open it
again, and please keep the [log file](#the-log-file). Before you send it to anybody, read there what it holds.

## The text is too small or too large

Set `ui_scale` in the [settings](Settings.md), for example to 1.5. The window will not get smaller than size 1.

## There are no sounds

They follow the game's volume for interface sounds, as it was when the game started. If that is at zero, the
window is silent. Also look at `sounds` and `sound_volume` in the [settings](Settings.md).

## Questions

**Does it cheat?** It shows what is in the game's files, and changes nothing, unless you set `economy = on`. With `show = visited`, the default,
it shows only places you have been to. With `show = all` it tells you about places the game has not shown you.

**Can it break my saves?** The plugin opens them for reading only and never writes to them. If you use the [module pack](Modules.md), a download of its
own: its `Remove modules.bat` does write to them, when you run it. It takes the modules out of your saves, and copies each save it changes before.
On a copy of the game that was tried once: the save it had changed could be loaded, with ship and credits as before.

**What does it keep about me?** With `remember` on, what each of your saves said, in a file on your own computer. See
[Privacy](The-Ships-Memory.md#privacy). And its [log file](#the-log-file), which is replaced each time the game starts.

**What are the lines that begin with `test_`?** Switches for the tests of TradeView itself. They are not in your `TradeView.ini`, and you
do not need them. They change no file of the game and no save. See [Settings](Settings.md#not-in-the-file).

**Does it slow the game down?** With the window closed there is next to nothing for it to do. With the window
open, one short run of version 0.2.0 had about 37 frames a second instead of about 43. That is a rough figure
from one computer. In 50 minutes of flight with 0.5.0 the game ran at the pace its player is used to there; nobody has measured it
without TradeView to compare, and 0.6.0 not at all. Reading and remembering a save happens in the background.

**Why is the base I just landed on missing?** The game has not saved since. It saves by itself when you leave again; by its code it does
not when you land. Save, and the base appears within a few seconds.

**Why is an Asteroid Miner grey, and why does no route go there?** It has only moorings, for transports and other big ships. No ship you can
buy docks there. So its lines are dimmed in Items, and its name is grey on the Map, and in Stations a grey line under its name says why. No
route goes to the 16 bases that nothing in space leads to either; those are not on the Map at all until you have been there. See
[How it works](How-It-Works.md#where-you-can-land). There is a plugin by another author, `moors.dll`, that is said to let players use
moorings: TradeView does not know of it, and shows the miners as bases where you cannot land all the same.

**I loaded an older save and the window shows the other one.** It works from the newest save file, whichever game you have loaded, and shows the pilot of that one until
the game saves the next time. If you load another game while you are docked, the game first saves the one you leave, and that is then the newest. Save your game
once, or take off, and the window follows.

**The route I picked shows old figures.** They are kept as they were when you picked it. Click it in the list again. See
[Details of a route](Trade-Routes.md#details-of-a-route).

**A faction shut me out. What now?** Open [Reputation](Reputation.md), pick the faction and read "Ways to improve it".

**I paid a bribe and was scanned all the same.** That is how it is: a bribe never stops the law's scans. See
[Black Market](Black-Market.md#whom-to-square).

**Why is "Other income" so large?** Because there is often no save from between taking a mission and being paid for it. See
[Credits in and out](The-Ships-Log.md#credits-in-and-out).

**A tab has a padlock.** The game has the module pack, and your ship's computer is of a level that does not have that page, or there is none aboard. Open the page to
see which level it needs and where that is sold, or set `modules = all`. See [Modules](Modules.md).

**I bought a better ship's computer, and the old one is still aboard.** The dealer takes nothing in exchange. The new one lies in the hold and works there. The old one does
nothing any more: sell it. See [Buying and keeping it](Modules.md#buying-and-keeping-it).

**What are the "living prices" on Market?** What bases would pay in a market that moves. The game charges its own unless you set `economy = on`.
See [Market](Market.md).

**What does "Some prices have moved" mean?** You have set `economy = on`, and the page goes by what the traders ask now. A small arrow shows where that is not the
usual price. See [Market](Market.md#the-other-pages-go-by-what-the-trader-asks).

**Why does the log say something else about old flights than before?** Either a mod has changed prices, or you came from 0.5.0. A save does
not tell what a thing cost, so the log works out old trades with the prices of today. And since 0.5.1 it counts less for the engine, power
plant, scanner and tractor beam of a ship you traded in. The credits in your saves and the chart stay as they are. See
[What it cannot know](The-Ships-Log.md#what-it-cannot-know).

**Why does the price not match the game?** It should, also with `economy = on`, unless [Market](Market.md) says that some prices could not be put back. Please
report it, with the base, the good, both prices and the line at the top of Market.
Prices have not been compared with the trading screen yet.

**Does it work in multiplayer?** In part, and hardly anybody has tried. It knows only single-player saves. If you have one, it shows that pilot on a server too, not
the one you are flying, and says so at the top. If you have none, set `show = all`. The prices are those of your own files. It sends nothing to the server and changes nothing
in the game there. But a server
may look at your files and refuse an added DLL, or have rules against helpers like this one. Ask whoever runs it, or take TradeView out
before you play there. See [Multiplayer](Multiplayer.md).

**Does the game stop while the window is open?** No.

**Can I buy, sell or bribe from the window?** No. It only shows.
