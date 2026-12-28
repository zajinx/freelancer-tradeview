# Version history

All versions so far date from December 2026.

## 0.5.0

**Flown in the game on 27 and 28 December 2026.** What was changed after that, the last two points below among it, is tested outside the
game only. Its log calls it `TradeView 0.5.0 (ship's computer)`.

- **[Reputation](Reputation.md)** is new: how every faction regards you, how that changed, and what you can do to improve it.
- **[Black Market](Black-Market.md)** is new: where contraband pays, three ways to fly each run, how closely they are watched and what
  they take off the ship, and whom to be on good terms with.
- **[Log](The-Ships-Log.md)** is new from the ground up: your career flight by flight, and a ledger of where the credits came
  from. The list of saves is gone; each save is a dot on the chart.
- **[The ship's memory](The-Ships-Memory.md):** what each save said is remembered, also after the game has written over it.
  New setting: `remember`.
- **Trade Routes:** a picked route stays picked until you pick another or clear it. The Scan column counts only factions that patrol on the
  way. If you have too little money, the page says so. In a narrow window columns are left out before a name is cut off.
- **Clear**, on the Map and beside a picked route, takes a route off the map again. Black Market's button does it for a run.
- **Map:** shows a smuggling run as well as a route, and the names beside it can be clicked. Six hidden systems of the story are left
  out until you have been there.
- Stations that the story has closed are left out of routes and runs, and are marked on Stations, Items and the Map.
- An empty list says why it is empty: no save game, nowhere landed yet, or the settings.
- Every name that leads to another page has a faint line under it.
- The tabs have pictures. What stood in two lines at the top is one line now. The window is now called NEURAL NET : SHIP'S COMPUTER, and
  its version stands beside that name.
- The window opens wider than before, so that Trade Routes has room for every column on a Full HD screen.
- When the resolution changes, text and controls take the size that goes with the new screen.
- The log names settings it could not make sense of.
- If the installer cannot write a file, it puts back what it had changed, and says what to do.
- If the stack, memory that every running program works with, runs out inside TradeView, its window is switched off instead of the game
  ending. For that it asks Windows to keep 32 KB of the game's stack in reserve. See
  [How it works](How-It-Works.md#why-it-is-safe-to-take-out).
- **Prices** are whole credits, reckoned as the game does: what is behind the point is left off. Before, one in six was shown a credit too high.
- **What a flight brought**, in the Log, no longer counts what was bought at its end for the way on. That is named beside the amount.

## 0.4.0

**Tested outside the game. Never run in the game.**

- **Your pilot.** The window reads who you are, what you fly, what you carry and how the factions regard you from the
  newest save.
- **Trade Routes** starts with your hold, your credits and your system. It leaves out gates that are closed to you,
  bases that are hostile, and goods you may not buy. A mark warns of cargo that somebody on the way scans for. A route
  can be picked, and its details stay on the screen.
- **Stations** has a description, news and rumours for each base, and shows what is out of your reach.
- **Items** says what you carry and who scans for a commodity.
- **Map** is new: the picture and grid of the game's own universe map, with your place and the picked route.
- **Log** is new: a list of the saves in the folder, with a chart of your credits.
- The window has the game's font, colours and interface sounds.
- The installer adds new settings to an existing `TradeView.ini`.

## 0.3.0

**Run in the game: a short fullscreen run, through several changes between fullscreen and windowed.**

- The lists hold only what you have visited, read from the save games. `show = all` shows everything.
- Every good has its picture from the game's files.
- The script that installs and removes the plugin.

## 0.2.0

**Run in the game: a short windowed run.**

- The tabs Trade Routes, Stations and Items, filled from the game's data files.

## 0.1.0

**Run in the game: a short windowed run.**

- A test window over the game, opened with F11, to find out whether it can be done.
