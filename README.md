# TradeView for Freelancer: HD Edition

TradeView adds a ship's computer to Freelancer: a window, opened in the game with F11, with trade routes for your
ship, the market, news and rumours of every base, a search for goods, a star map, your standing with every faction and
how to improve it, the risks of smuggling, a log of your career, flight by flight, and a living market. It knows your ship and where you
have been from the game's save games, which it only reads. As it ships, it changes nothing in the game or in your saves.

![The Trade Routes page with one route picked](docs/wiki/images/trade-routes.png)
<!-- PICTURE: docs/wiki/images/trade-routes.png: the same picture as on the wiki's page Home -->

![The Map with that route on it](docs/wiki/images/map-route.png)
<!-- PICTURE: docs/wiki/images/map-route.png: the same picture as on the wiki's page Map -->

![The ship's log with one flight unfolded](docs/wiki/images/log-flights.png)
<!-- PICTURE: docs/wiki/images/log-flights.png: the same picture as on the wiki's page The Ship's Log -->

*Test runs with the real game's data and a made-up pilot, the first two with everything shown.*

**Version 0.6.3.** The window can now also be clicked where another mod has put a `dinput8.dll` of its own beside the game, and with `mouse = window`; both were tried on a copy of the game. Since 0.6.2 it is installed with a double click. What 0.6.1 added was tried on 31 December 2026 on a copy of the game: what is in your hold, a pick that is kept, and boxes that take every key; only its words about multiplayer were not. The author flew version 0.6.0 for half an hour on 29 December 2026, with the settings it ships with. Every page was
opened, and nothing went wrong. Version 0.5.0 was flown before that, on 27 and 28 December, both at 2560 x 1600 with DxWrapper and ReShade. The
button **Set waypoints**, the levels of the ship's computer and the living market's prices were tried on 30 and 31 December, on a copy of the game, in part.
Some things nobody has tried yet: see [Not tested, and known limits](#not-tested-and-known-limits).
What is new is in the [version history](docs/wiki/Version-History.md).

The [wiki](docs/wiki/Home.md) has a page for everything below. The archive of a release holds none of these documents, only a short
`README.txt` about installing and removing.

## Where to get it, and where to report a problem

Download the latest release from ModDB or from the project's page on GitHub. Report problems in the same two places: as a
comment on ModDB, or as an issue on GitHub. Add the [log](#when-something-goes-wrong), but look through it first: it names the folder
of your saves, which usually contains your Windows user name, and your pilot.

- **ModDB**: <https://www.moddb.com/mods/tradeview-ships-computer>
- **GitHub**: <https://github.com/zajinx/freelancer-tradeview>, with the [issues](https://github.com/zajinx/freelancer-tradeview/issues)

## What you need

- Freelancer: HD Edition. The original game without it, and other mods, have not been tried.
- TradeView: the latest release, or [built from the source](#building-from-source). The archive holds one folder, `TradeView-<version>`.
  Unpack it anywhere, but not into the game.

## Installing

Close the game first. `<your Freelancer folder>` is the folder that holds `EXE` and `DATA`.

**With a double click:** start `Install TradeView.bat` in the folder you unpacked, and give it your Freelancer folder: paste its name or drag
it into the window. Windows may warn you of a file that was downloaded; run it only if you trust where you got it from.

**With the script behind it:** open PowerShell in the folder you unpacked and type, all on one line and with the first word too:

```powershell
powershell -ExecutionPolicy Bypass -File .\scripts\install.ps1 -GameDir "<your Freelancer folder>"
```

Leave out a `\` at the end of the folder's name. Windows does not run scripts that were downloaded; `-ExecutionPolicy Bypass` allows
this one, this once, and changes no setting. The line works in the Command Prompt too.

Both ways do the same. You are asked whether to show only the bases you have visited or everything (or say it with `-Show visited` or `-Show all`),
then the two files are copied to `EXE`, `EXE\dacom.ini` is backed up and one line is added to it. Do it again to update: your settings
are kept.

**By hand:**

1. Copy `EXE\dacom.ini` somewhere safe.
2. Copy `TradeView.dll` and `TradeView.ini` from `dist` into `EXE`.
3. In `EXE\dacom.ini`, in the section `[Libraries]`, add the line `TradeView.dll` after the last DLL named there.

**If the game is under `C:\Program Files` or `C:\Program Files (x86)`,** only an administrator may write there. The script then stops,
says so, and changes nothing. Right-click `Install TradeView.bat` and choose "Run as administrator", or start PowerShell so, and by hand the editor.

**Removing it:** `Remove TradeView.bat`, or the same line with `-Uninstall` behind it, or delete the line in `dacom.ini` and the two files. This also deletes
your settings. Nothing is left in your saves. Two things stay, and you can delete both: `EXE\dacom.ini.bak`, the backup, and the folder
`%LOCALAPPDATA%\TradeView` with the log and the memory of your career.

More: [Installing and removing](docs/wiki/Installing-and-Removing.md).

## Using it

**F11** opens and closes the window, **Esc** closes it. The game does not stop meanwhile.

The top line says who you are and where, as of the game's newest save, and how much of the game the lists cover. At first the
window shows only the bases you have landed on, so a new base appears after you have landed there and the game has saved. For
everything, set `show = all`.

| Tab | What it does |
|---|---|
| **Trade Routes** | What to buy where and where to sell it, best profit first, for your hold and your credits. Leaves out closed gates and hostile bases, and marks cargo that somebody on the way scans for |
| **Stations** | One base: what it sells and buys, what it asks of you, its description, news and rumours |
| **Items** | Find a good by name, and see who sells and who buys it |
| **Map** | The game's star map with your place, the connections you know and the route or smuggling run you picked. A button puts that way into the game's own navigation |
| **Reputation** | How every faction regards you, how that changed, and what would improve it: bribes, jobs, fights, with places and about how many |
| **Black Market** | Contraband: where it pays, three ways to fly it and how closely they are watched, whom to be on good terms with |
| **Log** | Your career flight by flight, and a ledger: where the credits came from, your best runs, the goods you traded |
| **Market** | What goods would cost if trading moved their prices: shortages, gluts, and what your own loads have done. As it ships it only shows that |

The game writes over its own saves. TradeView remembers what each of them said, so that the log goes back further than your
save folder: see [The Ship's Memory](docs/wiki/The-Ships-Memory.md).

A separate pack puts the computer up for sale in the game, as equipment for your ship, in six levels that each add a page. Without it, every page works
from the start: see [Modules](docs/wiki/Modules.md).

## Settings

They are in `EXE\TradeView.ini` and are read when the game starts.

| Line | Default | What it does |
|---|---|---|
| `show` | `visited` | `visited`: only where you have been. `all`: everything |
| `hotkey` | `122` | The key, as a Windows key number. 122 is F11 |
| `ui_scale` | `0` | Size of the text, 1 to 3. 0 takes it from the screen |
| `font` | `game` | `game` or `system` |
| `fade_ms` | `120` | Time to fade in, in thousandths of a second |
| `sounds` | `game` | `game` or `off` |
| `sound_volume` | `1.0` | On top of the game's own volume |
| `remember` | `on` | `off`: the log and the charts know only the saves that are in the folder now, and there is no living market |
| `economy` | `preview` | `preview`: the tab Market shows a living market, the game charges its own prices. `on`: the game charges the living ones. `off`: none |
| `economy_strength` | `1.0` | How far that market moves prices, 0.25 to 2 |
| `modules` | `auto` | Only with the module pack. `all`: every page works without buying the ship's computer |
| `waypoints` | `on` | `off`: the Map has no button that sets waypoints in the game |
| `mouse_speed` | `1.0` | Speed of the pointer |
| `mouse` | `auto` | `auto`, `dinput` or `window` |
| `log_level` | `1` | Meant for how much goes into the log. In this version every value writes the same |
| `diagnostics` | `1` | Measurements in the log |
| `diagnostics_tab` | `0` | 1 shows them in a tab as well |

More: [Settings](docs/wiki/Settings.md).

## What it reads and writes

**Reads:** the game's data files, your single-player save games, and the game's option file `PerfOptions.ini` for the
sound volume.

**Writes:** only in the folder `%LOCALAPPDATA%\TradeView`: its log, `TradeView.log`, and its memory, `computer.db`, with up to two small
files beside it while it is in use. A memory that cannot be used is renamed, not deleted. While something is picked, `picked-route.txt` holds it for the
next start of the game. The memory holds what your saves say, so your
pilot's name, places and credits, and is not encrypted. Nothing is written into the game's folder or your saves. TradeView does not use
the network. Every file it can make is listed in [How it works](docs/wiki/How-It-Works.md#what-it-writes).

**In the running game** it changes no credits, no cargo, no standing and, as it ships, nothing else of the game's data. If you set `economy = on`, it
changes the prices of trade goods, in single player only, until the game is closed: see [Market](docs/wiki/Market.md#in-the-game-as-well). If you press
**Set waypoints** on the Map, it replaces the waypoints of the game's navigation, in single player only: see [Map](docs/wiki/Map.md#waypoints-in-the-game). The calls for the picture and
the mouse, and the messages for the game's window, pass through TradeView first. While you type into a box of the window, the game does not get those keys. And there is one thing it asks of Windows: to keep 32 KB
of the game's stack in reserve, which is memory that every running program works with. If TradeView ever used that memory up by a mistake
of its own, the fault can then be caught and the window switched off, where otherwise the game would end. You notice nothing of it.

## Multiplayer

On a server your pilot is kept by the server, and TradeView knows pilots only from the single-player saves on your computer. So:

- **Without a single-player save** the window says that nothing counts as visited, and the lists are empty. Set `show = all` in `EXE\TradeView.ini` and start the
  game again: Trade Routes, Stations, Items, Map and Black Market then list everything. Type in your hold and credits yourself. Reputation and the Log stay empty.
- **With one** the window shows that pilot, not the one you are flying. The line at the top says so.
- **Prices and goods are those of your own game's files.** A server can have others.
- TradeView sends the server nothing. `economy = on` and **Set waypoints** work in single player only.
- A server may refuse an added DLL, or have rules against helpers like this one. Ask first.

One player has reported that the window opens on a server. Nobody has reported more, and the words about multiplayer have not been seen on a real server. What works on each page is in the wiki, under
[Multiplayer](docs/wiki/Multiplayer.md).

## Not tested, and known limits

- The button **Set waypoints** was tried on a copy of the game: the game showed the waypoints, went on to the next one after a jump, and had none left after the landing; **Clear** took them
  out. That was one way of one jump. What a mission or the story does to them was only read in the game's code.
- Of the six levels of the ship's computer the Mk1, Mk2, Mk3 and Mk6 have been bought, on a copy of the game. They worked, and the pack could be
  taken out again. What a dealer pays for a level you bought on an earlier visit and how it goes with HD-Diversity's armor nobody has seen: see
  [Modules](docs/wiki/Modules.md#what-has-been-seen-in-the-game).
- `economy = on` was tried for a few minutes at a time, on a copy of the game. The prices were set, read back in the game and put back, and TradeView's pages went by them. That a trader asks
  them was seen at one base, with a setting for tests that made every trade good a quarter dearer. Nobody has seen it with a shortage or a glut of the living market.
- With `economy = on` the log still reckons what a load cost or brought with the prices in the game's files. The credits before and after are exact.
- What was changed after 0.5.0 was flown was in the flight of 0.6.0, but nobody has checked it there. This holds for everything in 0.5.1: which bases a player's ship
  can land at, which columns a list of round trips keeps, where the log's ledger says "about", and what the parts of a ship bring that is
  traded in. It also holds for what came into 0.5.0 between its flights and its release, most of all these two: prices are cut to whole
  credits, as the game does it, and the log leaves out of a flight's amount what was bought at its end for the way on.
- Where a player's ship can land is worked out from the game's files, by the rule in the game's code. Nobody has tried it in flight. A
  plugin of another mod that changes this rule is not noticed.
- Prices are worked out from the game's files. At two bases they were compared with the trading screen, nine goods in all, and agreed to the credit. The log uses today's prices for old
  flights too: after a mod has changed prices, what it says of old trades can change.
- What used equipment brings, 0.3 of its price, was read in the game's code. The equipment dealer's screen shows it for some parts of a ship; no save has yet.
- Hardly anybody has tried it on a server: see [Multiplayer](#multiplayer).
- HD Edition with dgVoodoo or the old Direct3D 8 file has not been tried, only DxWrapper with ReShade.
- Everything about scans, patrols and bribes comes from the game's files and from studies of its code. None of it has been
  checked in the game. "Quiet" and "watched" are estimates, and so is what radiation and minefields take off a ship.
- A bribe never stops the law's scans.
- The saves do not say where all credits came from. The log calls the rest "Other income": usually loot sold along the way, and mission
  pay the saves do not name.
- The log can be misled by two installs in which you began a game each, and by a computer's clock that was wrong.
- What the story will do cannot be foreseen: it closes bases and changes standings.
- Routes count jumps between systems. Distances inside a system and the time a trip takes are not counted.
- Everything is as of the last save. The game saves by itself when you take off from a base, when you arrive in another system, and when a
  game ends while you are docked: when you go back to the main menu, load another game or leave Freelancer. If you end it in space, it does
  not save, and when you land only where the story asks for it. That was read in the game's code. In the flight with 0.5.0 it saved at
  take-off, on arriving in a system and on leaving the game while docked, and with 0.6.0 on loading another game while docked; the rest nobody has
  watched yet.

## When something goes wrong

The log is `%LOCALAPPDATA%\TradeView\TradeView.log`. The game replaces it at every start, so copy it first. Before you give it to
anybody, look through it: it names the folders of the game and of your saves, usually with your Windows user name in them, and your
pilot's name and credits.

- **No window, no new log:** the game did not load the DLL. Look at the line in `dacom.ini`, and whether
  `TradeView.dll` is still in `EXE`.
- **The DLL is gone, or Windows blocks it:** an antivirus, or Windows 11's Smart App Control, may object to a new, unsigned DLL that
  attaches itself to a game. Do not work around it. Allow the file only if you trust where it came from.
- **No window, but a new log:** search it for `stays off` and `switched off`.
- **Empty lists:** the line at the top of the window says why. Save the game once.

More: [Troubleshooting and FAQ](docs/wiki/Troubleshooting-and-FAQ.md).

## Building from source

Visual Studio 2022 or its Build Tools with "Desktop development with C++". CMake comes with it.

```powershell
.\scripts\build.ps1              # writes dist\TradeView.dll
.\scripts\run-unit-tests.ps1     # the tests of the library that reads the game's files
.\scripts\run-host-test.ps1      # the tests of the window, in a stand-in for the game
.\scripts\run-install-test.ps1   # the tests of install.ps1 (needs PowerShell 7)
.\scripts\make-release.ps1       # builds once more and packs the two archives that players download (PowerShell 7, Python 3)
.\scripts\run-release-test.ps1   # tests those archives (PowerShell 7, Python 3)
```

No test starts the game or changes an install. With `-GameDir '<your Freelancer folder>'` the unit tests also read a real
install; with `-Stack game -GameDir '<your Freelancer folder>'` the window is tested on copies of its DxWrapper and
ReShade files.

| Where | What |
|---|---|
| [CONTRIBUTING.md](CONTRIBUTING.md) | The rules for changing anything, and which tests to run |
| [For modders and developers](docs/wiki/For-Modders-and-Developers.md) | The layout of the source, every test run, adding a tab |
| [docs/design.md](docs/design.md) | How it is built and what was measured |
| [docs/references.md](docs/references.md) | Where each fact comes from |

## How it was made

TradeView is written by AI. Anthropic's Claude models worked on it as agents: one planned the work, handed it out and put the parts
together; others wrote the code, the tests and these documents. Each part of 0.5.0 was then examined by independent reviewers, agents on
two different Claude models, and what they found went back to be put right. ZaJinx directs the work, decides what TradeView does, and
flies it in the game. What was tried on a copy of the game on 30 December, one of the agents did: it steered the game and read the pictures and the log.

It is tested by automated tests, and in a stand-in for the game that loads the real DLL. What has not been tried in the game itself is
under [Not tested, and known limits](#not-tested-and-known-limits).

## Licence

TradeView is made by ZaJinx and released under the **MIT licence**: see [LICENSE](LICENSE).

It contains or uses work by others, under their own licences:

| What | Licence | Used for |
|---|---|---|
| [Dear ImGui](https://github.com/ocornut/imgui) v1.91.9b, © Omar Cornut | MIT, `third_party/imgui/LICENSE.txt` | Drawing the window. Part of the DLL |
| The font [ProggyClean](https://github.com/bluescan/proggyfonts), © 2004, 2005 Tristan Grimmer, which Dear ImGui brings along | MIT, `third_party/proggyclean/LICENSE.txt` | For when no other font can be read. Part of the DLL |
| Two headers from [d3d8to9](https://github.com/crosire/d3d8to9), © Patrick Mours | BSD 2-Clause, `third_party/d3d8/LICENSE.md` | The declarations of Direct3D 8. None of its code is in the DLL |
| [SQLite](https://www.sqlite.org/) 3.55.0 | Public domain, `third_party/sqlite/README.txt` | The ship's memory. Part of the DLL |

Nothing was copied from FLUF (AGPL), FLHook or the Freelancer Decomp project; they were read to learn how the game works.

Freelancer and Freelancer: HD Edition are the work of other people, and TradeView ships none of their files. The pictures
above show the game's own artwork as it appears in the window.
