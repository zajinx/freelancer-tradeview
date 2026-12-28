# How it works

## In short

When the game starts, it loads TradeView together with HD Edition's own plugins. When the first picture is on
the screen, TradeView reads the game's data files in the background. That takes a fraction of a second, and your
saves and the patrols about as much again. It then waits until you press F11, and draws its window on top of the
game's picture.

While you play, it looks at your save folder every two seconds, so that it notices each save the game makes.

## What it reads

**The game's data files**, as they are installed on your computer. If a mod has changed the prices, you see the
changed prices.

| What | From |
|---|---|
| Which files to read | `EXE\freelancer.ini` |
| Systems, bases, jump gates and jump holes, who owns a base, who flies where | `DATA\UNIVERSE` and the system files |
| Goods, ships, equipment and what each base trades | The goods, equipment, ship and market files |
| Names and descriptions | The game's text DLLs in `EXE` |
| Factions and what they scan for | `DATA\initialworld.ini`, `DATA\MISSIONS\faction_prop.ini` |
| How your acts change what the factions think of you | `DATA\MISSIONS\empathy.ini`, `rankdiff.ini` |
| Rumours, news, who sells bribes, which jobs a base gives | `DATA\MISSIONS\mbases.ini`, `news.ini` |
| Where patrols fly, and how many there are | The patrol paths in the system files, and the encounter files in `DATA\MISSIONS\ENCOUNTERS` |
| Pictures of goods, the picture behind the map, font, sounds | The game's own files under `DATA` |

**Your save games**, to know who and where you are, what you own, where you have been, how the factions regard you,
which gates are closed to you, and how far you are in the story. TradeView opens them so that the game can still
write, rename or delete them.

It looks for them in `Documents\My Games\Freelancer\Accts\SinglePlayer`. If HD Edition is set to another folder
in `EXE\flplusplus.ini`, it follows that.

The lists work from the save with the newest date. `Restart.fl` does not count: it is the game's template for a new
game. TradeView looks for a newer save when you open the window and once a second while it is open. The log and the
charts use all your saves, and those in the [ship's memory](The-Ships-Memory.md).

**One of the game's option files**, `PerfOptions.ini`, for the volume of the interface sounds.

**Its own settings,** `EXE\TradeView.ini`. It never writes to them; the script that installs it does.

**The clipboard,** only when you press Ctrl+V (or Shift+Insert) while you type in one of the boxes of the window. Ctrl+C and Ctrl+X there
put text from the box into it. Nothing else looks at the clipboard or changes it.

## What it writes

Only in the folder `%LOCALAPPDATA%\TradeView`:

| File | What it is |
|---|---|
| `TradeView.log` | The [log file](Troubleshooting-and-FAQ.md#the-log-file). A new one is started every time the game starts. It stops at 16 MB |
| `computer.db` | The [ship's memory](The-Ships-Memory.md): what each of your saves said. It is kept. `remember = off` switches it off |
| `computer.db-wal`, `computer.db-shm` | Beside the memory while it is in use. They belong to it |
| `computer.db.damaged-` and a date | A memory that could not be used, renamed. A second file, with `-wal` behind that name, may belong to it |

If Windows does not say where `%LOCALAPPDATA%` is, the folder `TradeView` is in the folder for temporary files, `%TEMP%`.

It writes nothing into the game's folders and nothing into your save games.

**It does not use the network.** There is no call for that in its source, and the DLL asks Windows for none of its network libraries,
only for `KERNEL32`, `USER32`, `SHELL32`, `WINMM` and `MSACM32`.

## What is estimated

| What | How sure |
|---|---|
| **Prices** | Worked out from the game's files, by the rule in the game's own code: what is behind the point is left off. One purchase in a real game came out to the credit that way. Not compared with the trading screen in the game yet |
| **Hostile and friendly** (-0.60 and 0.60) | The figures players and modders have long given. Both are in the game's own code. Not tried out in flight for this mod |
| **The Scan column** | Counts the factions that patrol in a system. It does not know how near to a patrol you pass. See [Trade Routes](Trade-Routes.md#the-scan-column) |
| **How patrols scan** | From the game's files and from studies of its code. Not checked in the game |
| **Quiet, watched, heavily watched** | Estimates, to compare one way with another. How often a patrol that comes near also scans is not known. Where the files about the patrols cannot be read, the page says "not known". See [Black Market](Black-Market.md) |
| **What radiation, minefields and the like take off the ship** | An estimate for the whole ship, hull and equipment together: a straight line at cruise speed, by what the game's files say. Not tried in flight. See [Black Market](Black-Market.md#what-it-cannot-know) |
| **How an act moves your standing** | From the game's files. It matched all 355 changes in eight real flights |
| **What a bribe costs and does** | From studies of the game's code. Not confirmed in the game. See [Reputation](Reputation.md#how-sure-is-this) |
| **Amounts in the log** | "about" is worked out from list prices, "exactly" comes out to the credit. See [The Ship's Log](The-Ships-Log.md#how-sure-a-line-is) |
| **Where something was bought or sold** | The log says "probably" unless the credits come out with that base and no other |
| **Closed gates and stations** | Taken from your save. For gates the game keeps two lists that do not always agree; TradeView takes both together |
| **News and rumours for your point in the story** | The same rule as the game's. The game also asks for a certain standing for some rumours; that is not applied |

## What it cannot know

- **Anything since the last save.** What you buy, where you fly and what you shoot is only seen when the game
  saves.
- **Which game you are playing, if you load an older save.** It takes the newest one until the game writes
  another.
- **Which save follows which, in every case.** Two installs in which you began a game each, or a computer's clock that was wrong, can
  mislead the log. See [Which saves it uses](The-Ships-Log.md#which-saves-it-uses).
- **How long a trip takes.** It counts jumps. Distances inside a system, trade lanes and fights are not
  counted.
- **A jump hole you have seen but not flown through.** It does not count as known, though the log may say that you found it.
- **What the story will do next:** which bases it closes, and which standings it sets. Those it has closed are known from the save.
- **Where most of your credits came from,** if there is no save from between the job and the pay. The log calls it "Other
  income".
- **What a repair cost, and the state of the hull.** The saves do not hold them.

## What is not tested

- What was changed in 0.5.0 after its author flew it, on 27 and 28 December 2026. It is tested outside the game only. Most of all: prices
  are cut to whole credits, and a flight's amount in the log leaves out what was bought at its end.
- Prices against the trading screen.
- Bribes: neither the price nor the effect.
- Scans: none of the rules on the page [Black Market](Black-Market.md).
- Some of when the game saves by itself. By its code it does so when you take off from a base, when you arrive in another system, and when
  a game ends while you are docked: when you go back to the main menu, load another game or leave Freelancer. If you end it in space, it
  does not save. When you land it saves only where the story asks for it. In the flight with 0.5.0 it saved at take-off, on arriving and
  on leaving Freelancer while docked. Nobody has watched the other cases yet.
- What radiation, minefields and the like take off a ship.
- **Multiplayer.** TradeView reads single-player saves only. On a server it would show the pilot of your newest single-player
  game, and a server can have its own prices. A server may also look at the files of whoever joins. Nobody knows what any of them makes
  of one more DLL.
- Freelancer without HD Edition, and other mods.
- HD Edition with dgVoodoo or with the old Direct3D 8 file as its graphics option. The tests and the runs in the
  game used DxWrapper, with ReShade.
- Saves kept in the game's own folder (`save_in_directory = true` in `flplusplus.ini`).

## Why it is safe to take out

- The game's own files stay as they are, apart from one line in `EXE\dacom.ini`. The script takes that line
  out again and leaves the file as it was.
- If you delete the DLL and forget the line, the game should start all the same. By the code of the part of the game that loads the
  plugins, one that is not there is left out, with a line in the game's own log. Nobody has tried it with TradeView. Take the line out
  too.
- Nothing about TradeView is ever written into a save.
- What it changes while the game runs, it changes in memory only: the calls with which the game shows its picture and
  reads the mouse, and the messages for its window, pass through TradeView first. That is gone when the game
  closes.
- One thing more it asks of Windows, once, at the first picture: to keep 32 KB of the game's stack in reserve. The stack is memory that
  every running program works with; the game's has 1 MB. If TradeView ever used it up by a mistake of its own, the fault can then be
  caught and the window switched off, where otherwise the game would end. This changes no file and none of the game's data, you notice
  nothing of it, and it too is gone when the game closes.

If TradeView cannot attach itself to the game, it writes a line to the log and stays off. If something goes wrong
while it draws, it switches itself off until the next start and the game carries on. The tests make it fail on
purpose to check that.
