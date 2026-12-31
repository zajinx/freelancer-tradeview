# Version history

All versions so far date from December 2026.

## 0.6.3

**The window could be opened, but nothing in it could be clicked.** A player reported this, at 7680 x 1440. Two causes were found that look just like it, and both are put right. Whether
either of them is that player's is not known yet. The resolution alone is not the cause, as far as the tests outside the game can show: every tab could be clicked at that size.

- **A `dinput8.dll` beside the game,** as some mods bring one to have themselves loaded. TradeView then took the game's mouse for somebody else's and left it alone, and fell back on Windows.
- **That way back did not work.** It waited for Windows to tell of the mouse, and Freelancer's window is told next to nothing: four movements in fifty minutes of play. Now TradeView asks Windows
  once a frame where the cursor is and which buttons are down. The same holds for `mouse = window` in the [settings](Settings.md).

Both were tried on 31 December 2026 on a copy of the game, by the AI that writes TradeView: with 0.6.1, whose window is that of 0.6.2, a click on a tab did nothing, and with this version it brought the tab up.

## 0.6.2

**The window is that of 0.6.1.** New is how it gets into the game; that was tried on a made-up game folder, by an automated test. Its log calls it `TradeView 0.6.2 (ship's computer)`.

- **[Installing with a double click](Installing-and-Removing.md#with-a-double-click):** the archive has `Install TradeView.bat` and `Remove TradeView.bat`. They ask for your
  Freelancer folder; paste it or drag it into the window. Until now a line had to be typed into PowerShell, and it was easy to leave out its first word.
- **The script takes the folder as you give it:** with quotes, with a `\` at the end, or `EXE` instead of the folder that holds it. When it stops it says why in one line, without the insides
  of the script.
- **More has been seen in the game,** on 31 December 2026 on a copy of it, steered by the AI that writes TradeView. With `economy = on` a trader asked the prices that TradeView had set, and
  that is what the game took for a purchase. The game went on from one waypoint to the next after a jump, and none was left after the landing. What is in the hold, **Where to sell it** and
  the kept pick worked. The Mk3 and the Mk6 of the ship's computer were bought and worked. What the traders of two bases asked was what the pages said, to the credit.

## 0.6.1

**Tested outside the game. In the game, only the typing was tried:** on 31 December 2026, on a copy of the game, by the AI that writes TradeView,
which steered the game itself. In space, "engine" arrived whole in the box and Backspace took letters away without folding the HUD; keys of the ship typed into the box did nothing to the ship; a key
held down while the window was opened was let go of properly; at a trader, digits typed into the box left the trader's quantity alone. What is in your hold and the kept pick were seen there after the
release, on the same day. The words about multiplayer have not been seen on a server yet.

- **[What is in your hold](Trade-Routes.md#what-is-in-your-hold)** is new in Trade Routes. For every commodity you carry it says which base gives the most for it,
  what all of it brings, and how many jumps away that is from where you are. **All** lists every base that takes it. A click picks the load like a route: the Map draws the way from
  where you are, and **Set waypoints** works for it. Until now the page had nothing to say about goods that were already aboard. In Items,
  **Where to sell it** beside "In your hold" leads there.
- **What you have picked is still picked when you start the game again:** a route, a round trip, a load from the hold, or the smuggling run on the map. It
  comes back for the same pilot, if it is still possible for them. **Clear** and **Remove from map** remove it for good. TradeView keeps it in a file of its own, `picked-route.txt`:
  see [How it works](How-It-Works.md#what-it-writes).
- **[Multiplayer](Multiplayer.md):** the line at the top now says when the game is a multiplayer game, and that the pilot in the window is then that of your newest single-player save, or not
  known. Until now the window showed that pilot on a server as if it were yours. Pages that are empty without a save say why that can be, and what to do on a server: `show = all`. A new page
  of this wiki lists what works there and what does not. Nobody has seen the new words on a real server yet.
- **Typing into the boxes of the window works for every key.** Backspace, the arrows and some letters did nothing, because the game takes the keys it has a use for before
  TradeView can hear of them: "engine" came out as "egie". Now they get into the box, and what you type there no longer acts in the game as well: see
  [First steps](First-Steps.md#opening-and-closing). For that TradeView sets a message hook, for the game alone ([How it works](How-It-Works.md#why-it-is-safe-to-take-out)). The boxes to filter by a name have a cross at the end that empties them.

## 0.6.0

**Flown in the game on 29 December 2026, for half an hour and with the settings it ships with.** **Set waypoints** and the levels of the
ship's computer came after that. They were tried on 30 December on a copy of the game, in part: of the levels, the Mk1 and the Mk2. With `economy = on`
prices were set and put back there too, those of the living market among them; no trader has been seen asking them yet. Its log calls it
`TradeView 0.6.0 (ship's computer)`.

- **[Market](Market.md)** is new: what bases would pay in a living market, with shortages and gluts, and prices that fall where you sell.
  New settings: `economy` and `economy_strength`. As it ships, the game goes on charging its own prices. With `economy = on` it charges these, and Trade
  Routes, Stations, Items and Black Market go by what the traders ask. A price that has moved is marked, with the usual one beside it or at the pointer.
- **[Modules](Modules.md):** with a separate pack, the ship's computer has to be bought in the game. Equipment dealers sell one computer in six levels, Mk1 to
  Mk6. Each adds a page and has all that the lower ones have. Without the pack every page works, as before. The pack is an archive of its own, `TradeView-modules-0.6.0.zip`. New setting: `modules`; `modules = all` switches every page on.
- **[Set waypoints](Map.md#waypoints-in-the-game):** a button on the Map puts the way of the picked route or smuggling run into the game's own navigation.
  If you have yet to fetch the cargo from another system, they lead there first.
  Taking that way off the map takes it out again: **Clear** there and in Trade Routes, **Remove from map** in Black Market. New setting: `waypoints`;
  `waypoints = off` hides the button.

## 0.5.1

**Tested outside the game. Not run in the game by itself:** it was not released, and what it brought was flown with [0.6.0](#060). Its log calls it
`TradeView 0.5.1 (ship's computer)`.

It puts right what was found in 0.5.0 after that was published:

- **Bases where no ship of yours can land** are no longer the end of a route or a round trip. The game's files have 31 of them: the 15
  Asteroid Miners, which have only moorings for big ships, and 16 bases that nothing in space leads to. Smuggling runs, bribes and jobs go by
  the same rule. Items and Stations say why you cannot land there, and with `show = all` the Map no longer lists Planet Manhattan five times
  in New York. In the Log, such a base no longer counts among those you could visit. See [How it works](How-It-Works.md#where-you-can-land).
  In Items these bases stand at the end of each list, whatever their price, and the line above the list says how many of them there are.
  The base you are docked in is never taken to be closed to you. Where the game's files do not say, because a dock is not described or a
  file cannot be read, a base counts as open.
- **Round trips** keep both their prices on a Full HD screen. Where the names of the bases were long, the two columns **Price** were
  missing. Now the systems behind the names go first. They are in the details of the route.
- **[Credits in and out](The-Ships-Log.md#credits-in-and-out)** in the ledger says "about" before a sum with an amount in it that was worked
  out from the listed prices. A save does not tell what a thing cost, so the log takes the prices the game's files have today. If a mod
  changed them in the middle of a career, old trades came out differently, those of ships above all, and these sums moved without a word.
  "exactly", in the lines of a flight, still stands only where the credits in the saves on both sides come out to the last one.
- **What the parts of a ship bring when you trade it in.** The log counted its engine, power plant, scanner and tractor beam at 0.8 of their
  price, like the hull. By the game's code it is 0.3, as for any used equipment. No save has shown that yet. After the update "Equipment" and
  "Other income" in your ledger can differ from before, and so can a flight on which you changed ships. See
  [The Ship's Log](The-Ships-Log.md#what-it-cannot-know).
- **A change of ships in the Log.** A part built into the old ship is no longer taken for lost to make the credits come out, so the log
  does not say "exactly" for such a trade any more. If your old and your new ship have the same shield generator, the log now recognises
  the trade, and says "exactly" where the credits come out.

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
- **Prices** are whole credits, reckoned as the game does: what is behind the point is left off. Before, one in six was shown a credit too high.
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

**A fault of this version, cured in 0.5.1:** with `show = all` many routes begin or end at an Asteroid Miner, where no ship of yours can
land. Some do at Benford Station and Ithaca Research Station, to which nothing in space leads.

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
