# Modules

*New in version 0.6.0. Tried on 30 and 31 December 2026 on a copy of the game, with the Mk1, Mk2, Mk3 and Mk6. What was seen there, and what nobody has seen yet, is
[further down](#what-has-been-seen-in-the-game).*

With the module pack, the ship's computer has to be bought. Equipment dealers sell it in six levels, Mk1 to Mk6. Each level adds a page and
has all that the lower ones have. The pack calls each of them a *module*. It is a separate download and nobody needs it: **without it every page works from the
start.**

| Level | Adds the page | Price | The step costs, if the old one is sold |
|---|---|---|---|
| Ship's Computer Mk1 | [Log](The-Ships-Log.md) | 500 | 500 |
| Ship's Computer Mk2 | [Trade Routes](Trade-Routes.md) | 1,150 | 1,000 |
| Ship's Computer Mk3 | [Map](Map.md) | 1,845 | 1,500 |
| Ship's Computer Mk4 | [Reputation](Reputation.md) | 3,054 | 2,500 |
| Ship's Computer Mk5 | [Black Market](Black-Market.md) | 4,916 | 4,000 |
| Ship's Computer Mk6 | [Market](Market.md) | 7,475 | 6,000 |

[Stations](Stations.md) and [Items](Items.md) need no computer aboard.

All six are sold at the same eleven bases:

- **Capitals:** Planet Manhattan, Planet New London, Planet New Tokyo, Planet New Berlin.
- **Freeports:** 1, 2, 4, 5, 6, 9 and 10.

No level asks for a pilot's level or a standing. You only have to be allowed to land. The story keeps you in New York at first: Planet Manhattan
sells all six.

**You may skip levels.** A dealer pays 30 percent for what is brought back, so an old level sells for less than it cost. One level after the other, with the
old one sold each time, comes to 15,500 credits. The Mk6 bought at once costs 7,475, and whoever saves up for it has no page until then. That is meant to be so.

## A page the computer aboard does not have

Its name in the bar is fainter and its picture has a small padlock. You can open it all the same: it says which level it needs and which one you have, as in
"You have Mk2; the Reputation page needs Mk4 or higher", what that level does and costs, and which of the bases you have been to sell it, the nearest first. Press a base's name to see it in [Stations](Stations.md). A base
[where your ship cannot land](How-It-Works.md#where-you-can-land) is not in that list. If there are only such, the page says so.

TradeView switches a page off only when it knows that the level is missing: a base where a ship can land sells it, and a save game that could be read shows that
neither it nor a higher one is on your ship. In every other case the page is there:

- **You have not saved yet,** or TradeView does not find your save games. The pages go off, if they do, with the first save it can read. The
  game makes one when you leave the first base.
- **The newest save cannot be read.** Then the newest one that can be read counts, and a page that is off says so. If none can be read, every
  page is there.
- **Something is wrong with the pack,** for example after another mod has replaced a file: no page asks for a level that no base sells.

**The pages go by the newest save file in your save folder, not by the game you have loaded.** After you load an older save or another career, or start a
new game, pages can be off although you have the computer for them, or on although you do not. That lasts until the game saves the next time, which it does when you
leave a base.

**A copy of the game beside the real one uses the same save folder,** unless `save_in_directory = true` is set in the copy's `EXE\flplusplus.ini`. The pages of
both then go by whichever saved last, and if only one of the two has the pack, a save with a module aboard may not load in the other.

Everything behind the page goes on. The [log](The-Ships-Log.md) misses no flight, and with `economy = on` the [market](Market.md) goes on moving the
prices, and the pages you have go by them. Names that would lead to the page are plain text meanwhile. "Show on map" stays, and brings up the page that
says where the map is sold. So does "see Market", which other pages show when prices have moved.

## Buying and keeping it

- **Where:** at the equipment dealer, in the middle of the list of internal equipment, below the tractor beam. Each has its text there.
- **Aboard** means fitted to the ship or lying in the hold. Both count, and it takes no room in the hold.
- **The highest level aboard decides,** whatever else is aboard. One is enough: the old one does nothing any more when you have a better one.
- **Buying a better one:** a ship has one computer fitted at a time. The dealer does not take the old one in exchange: you pay the full price, the new one goes into
  the hold, and the old one stays fitted. That does not matter to the pages. Sell the old one yourself.
- **When the page comes on:** with the next save. The game saves by itself when you leave a base.
- **A new ship:** the computer moves to it with your other equipment, probably into the hold, and goes on working there. Look at the hold before you leave the ship
  dealer all the same.
- **Selling:** by the game's code a dealer gives you 30 percent of the price, as for other used equipment, and the full price as long as you have not left him since you
  bought it. The full price has been seen, the 30 percent not yet. The pages go off with the next save.
- **Armor from HD-Diversity** and the computer should not get in each other's way. To the game the computer is a repair droid that repairs nothing, and neither the
  game nor HD-Diversity has another item of that kind. Nobody has flown with both yet.

## Installing the pack

You need Freelancer: HD Edition and [TradeView](Installing-and-Removing.md) 0.6.0 or later. The pack is an archive of its own,
`TradeView-modules-0.6.3.zip`, beside the one with TradeView. **Make a copy of your save folder first:** the pack has been in the running game
once, on a copy, and only its two lowest levels were bought.

1. Close the game.
2. Unpack the whole archive anywhere but in the game, and keep the folder: you need it to take the modules out again.
3. Run `Install modules.bat` and give it your Freelancer folder, the one that holds `EXE` and `DATA`.

It copies four files of its own into the game (`EXE\TVModules.dll` and three files `tv_*.ini` in `DATA\equipment`) and adds four lines to
`EXE\freelancer.ini`, the game's list of files. A copy of that list as it was goes to `_TradeView-modules_backup` in the game's folder. No
save is changed.

### Together with other mods

**After you have installed or removed another mod, and before you start the game, run one of the two once more:** `Install modules.bat` if you
want to have the modules, `Remove modules.bat` if you do not.

- The game finds the modules' names by the place of `TVModules.dll` in its list. A mod that puts its own DLL in front of it changes that place.
  `Install modules.bat` then gives the modules' texts the right number again. It never moves a line that is in the list already, so no other mod's
  names change. Where everything is in order it changes nothing, and says so.
- HD-Diversity, when it is removed, puts back the list as it was when it was installed. If the modules came later, that list lacks them, and a save
  with a computer aboard may not load: run `Install modules.bat` again before you start the game. If the modules were there before and you have taken them
  out since, that list names files that are gone: run `Remove modules.bat` again. Both `.bat` files look for this and put it right.

**Removing two mods:** begin with the one you installed last. If you have done it the other way round, run `Remove modules.bat` once more at the end.

## Removing the pack

1. If you want part of the money back, sell the modules in the game, and save. The script takes them out without payment.
2. Close the game.
3. Run `Remove modules.bat`, and look at the folder it names before you answer `y`. Do not play while its question stands: if a save has changed
   by the time you answer, it names that save, changes nothing, and has to be run again.

It looks for your saves where TradeView does: in the folder that `EXE\flplusplus.ini` names (`save_folder_name`, `save_in_directory`), under the
Documents folder as Windows has it, OneDrive included. Run as administrator with the password of another account, it takes that account's Documents folder, and
says so. Before it asks for your yes it says which folder that is, how many saves are in it, the date of the newest, and how many have a module aboard. The saves
in that folder belong to every Freelancer on this computer that does not keep its own: the modules go out of them for each of those games. **If it finds no saves it stops and asks you where they are.** You can answer `NONE` if you have none. Only single-player saves are
looked at.

Then it takes the modules out of the saves, and after that the four lines and the four files out of the game. Everything that could refuse is tried before
anything is changed. The saves it changes are copied to `_TradeView-modules_backup\saves_...` in the game's folder before. If it stops halfway it says what is
done and what is not: put right what it names and run it again. **Do not delete the files by hand:** a save that has a module aboard may then not load.

It does not start while the game is running, from this folder or from another one that can use the same saves. If a save names a module in a way that the
script does not know, it changes nothing and shows you the save and the line. Leave the modules in the game then, and report that line.

**To go back,** run `Install modules.bat` and copy the files from `_TradeView-modules_backup\saves_...` into your save folder. **That overwrites what you have
played since:** the copies have the names of your saves, and they are as old as the day you removed the modules. If you have played on, copy your save folder to
another place first.

**`TVModules.dll` can stay behind.** If another mod has put its text DLL behind ours in the game's list, taking ours out would give that mod wrong names. The DLL
and its line then stay, and the script tells you so. It holds the modules' names, and nothing uses them any more. When the other mod is gone, run
`Remove modules.bat` again and it goes too.

A save from another computer, or one you had put away somewhere else, is not changed. Before you load it, install the pack again, or have the modules taken out
of it too: `"Remove modules.bat" -SaveDir "the folder it is in"`.

## All pages without buying anything

In `EXE\TradeView.ini`:

```ini
modules = all
```

- `auto` (the default): if the game has the pack, each page needs the level that adds it, or a higher one. If it does not have it, every page works.
- `all`: every page works, with or without the pack.

There is no other word for it. One that TradeView does not know, `off` for example, counts as `all`, and `TradeView.log` says so.

## What has been seen in the game

On 30 December 2026, on a copy of the game that kept its saves to itself:

- The equipment dealer on Planet Manhattan had all six levels, with their names, their texts and the prices in the table above.
- With none aboard, the page Trade Routes said that it needs the Mk2, what that costs, and that Planet Manhattan sells it.
- The Mk1 was bought and was fitted. The Mk2, bought after it for its full price, went into the hold, and the Mk1 stayed fitted.
- After take-off, Log and Trade Routes worked. The other four pages kept their padlocks.
- The save had the Mk1 as `equip = 2635534791, , 1` and the Mk2 as `cargo = 3172429255, 1, , , 0`. `Remove modules.bat` took both out. The save could be loaded, ship and
  credits were as before, and no page had a padlock any more. What the two had cost was not given back.

On 31 December, there too: the Mk3 was bought and fitted, and Log, Trade Routes and Map worked while the other three had a padlock. The Mk6, bought after it, went into the hold. The Mk3 was sold
back in the same visit for its full price. With the Mk6 alone, in the hold, every page worked.

**Nobody has seen yet:**

- the Mk4 or the Mk5 bought, or a level bought anywhere else;
- what a dealer pays for a level that was bought on an earlier visit;
- the computer together with armor from HD-Diversity;
- the computer moving to a new ship;
- whether damage to the ship can harm it, and what comes of throwing it out of the hold.
