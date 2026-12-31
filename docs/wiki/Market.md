# Market

*New in version 0.6.0. The page has been opened in the game. Letting the game charge these prices has been tried on a copy of it only, and not to the end: see
[In the game as well](#in-the-game-as-well).*

The prices in Freelancer never change. The tab **Market** shows what bases would pay in a living market: what you sell gets cheaper where you
sold it, that wears off with time, and now and then a system runs short of something and pays more, or has too much of it and pays less.
**What a good costs where it is for sale never moves.** Only bases that buy a good and have none for sale change what they pay.

**These prices are worked out by TradeView. They are not the game's.** The line at the top of the page always says which prices the game
charges at this moment. As TradeView ships, it goes on charging its own, and the page is there to look at. One
[setting](#in-the-game-as-well) changes that.

With the [module pack](Modules.md) the page needs the Ship's Computer Mk6 aboard, the highest level.

It also needs the [ship's memory](The-Ships-Memory.md), which is on unless you have switched it off. The game keeps writing over its own saves, and
without the memory most of what you sold would be missing. With `remember = off`, or while the memory cannot be used, the page says so and
shows no prices, and `economy = on` sets none.

## What the page shows

- **Shortages and gluts:** a good of which a system has too little or too much. You read where, how much more or less is paid, since
  when, for how much longer, and what the bases you know there would pay. **Show on map** points out the system on the
  [Map](Map.md). Systems you have not been to are only counted, not named.
- **Prices you have moved:** the twelve you have moved furthest. "Game's price" is the one in the game's files, "Living price" the one of
  the living market, and "Back in" says in about how long it is back to the game's. The change is green where the base pays more than in the game, and red
  where it pays less. With the pointer on it you see how much is your selling and how much is what goes on in the system.
- **Lately over:** shortages and gluts that ended within the last hour and a half.
- **How prices move:** the rules in short.

All times are time played, not time by the clock.

## The rules

- **Where a base has a good for sale, its price stays the game's.** Whatever you buy or sell there, and whatever goes on. The game has one
  price for buying and selling. If that moved, you could buy, wait and sell again at the same base, and earn without flying.
- **Where a base only buys a good,** each load you bring makes it cheaper there.
- **What counts is what the load is worth.** One worth 3,000 credits brings the price down by about 2 %, one worth 30,000 by about 12 %. The
  more you have brought already, the less the next load adds.
- **The other bases of the system** that only buy the good feel a quarter of it.
- **It wears off:** half of it within an hour played.
- **A shortage** makes them pay up to 35 % more, **a glut** up to 25 % less. A shortage is the only thing that pays more than the game does.
- **The limit:** no price goes below 65 % of the game's.
- **Only goods for trading** move. Equipment and ships do not, and neither does the ship's computer of the module pack.
- **Only what your saves show counts.** A trade at a base on the way, of which the saves do not say where it was, is left out. A trade shows after the
  next save. By its code, the game saves when you leave a base.
- Prices are whole credits. A move of less than a credit is none, so cheap goods often keep their price.

Shortages and gluts come by themselves: a system with a base that only buys something has a chance of one every ten hours. It has to be a base [where a ship can
land](How-It-Works.md#where-you-can-land), and the page names no others, unless you are docked in one. They last between an hour
and a half and four hours, build up and fade out. If you load an older save, you find what was going on at that time. Every career has its own. They
hang on your pilot's name and on the first save of the career that the ship's memory knows, so they are others after you have deleted that memory.

## Settings

In `EXE\TradeView.ini`:

| Line | Values |
|---|---|
| `economy` | `preview`, as it ships: the page shows the living prices and the game charges its own. `on`: the game charges the living prices as well. `off`: no living market |
| `economy_strength` | How far prices move: 1.0 is as described here, 0.25 hardly, 2.0 twice as far, the limit included. How long anything lasts stays the same |

### In the game as well

**`economy = on` has been tried on a copy of the game only, for a few minutes at a time, from 29 to 31 December 2026.** With the living market's own prices and
`economy_strength = 2.0`, 14 prices were set and read back after take-off, TradeView's pages went by them, and all 14 were put back when another game was loaded. With a setting for
tests that makes every trade good a quarter dearer, the trader on Planet Kyushu asked the new price for each of his eight goods after the next landing, and that is what the game took for a purchase.
Its own "Best Known Price" went by the new prices too. Nothing went wrong. Nobody has landed yet at a base with a shortage or a glut. Everything else here was read in the game's code and tested
outside the game.

With `economy = on`, TradeView sets the prices in the running game, through a function that the game has for it.

- **Only in single player.** A trader keeps the prices of the moment you docked. So if prices change while you are docked, they do so at once
  everywhere else, and at your base when you have taken off.
- **A game you have just loaded charges its own prices until it saves again.** You may have loaded an older save, and what was short in the newest one
  may not be short there. By its code, the game saves when you leave a base and when you arrive in another system. A few seconds later the living
  prices are set. So if you load a game at a base, the trader there has the game's own prices, and the next base you come to has the living ones.
- **A save made in the first ten seconds after loading may not count.** TradeView cannot tell it from the last save of the game you played before. Then the
  game's own prices stay until the next save: take off, and they are set when you arrive in another system or leave the next base.
- **Loading a game spares you a lower price.** If a base pays less because you have sold there or because of a glut, save there, load that save, and its trader pays
  what he pays in the game. It never brings more than that, and what you buy costs the same either way.
- **None of the game's files is changed, and nothing about it is written into a save.** What you were paid stays yours, of course.
- **Closing the game undoes it.** TradeView also puts the game's own prices back as soon as you are in the main menu or load a game, and in a game with
  other players.
- **If something goes wrong,** TradeView stops setting prices until the next start and puts back what it can: everything at once, but what the
  trader has at the base you are docked at, which follows when you take off or leave the game. The top line of the page says so, and the
  [log file](Troubleshooting-and-FAQ.md#the-log-file) says why. If it could not put everything back, it asks you to close the game before you play online.
- **A few prices may be left as they are.** If the game does not answer for a base, or a base no longer trades a good, the price there stays the game's own.
  The top line and the log say how many.
- **The page need not be open,** and it does not matter which ship's computer you have: the page only shows you what is behind the prices.

### The other pages go by what the trader asks

[Trade Routes](Trade-Routes.md), [Stations](Stations.md), [Items](Items.md) and [Black Market](Black-Market.md) show and reckon with the prices
that are in force in the game at that moment, not with those TradeView would like to set:

| What is going on | The prices on those pages |
|---|---|
| `economy = on`, and the living prices are in the game | the living ones |
| You are docked while a newer save has moved the prices further | at your base those of the moment you docked, which is what this trader asks; everywhere else the newer ones |
| You have loaded a game, and no save of it has counted yet | the game's own |
| Setting them went wrong, or the ship's memory cannot be used any more | the game's own. If you are docked, those of your base are still the ones its trader asks, until you take off |
| `preview`, `off`, no game or one with other players | the game's own |

When prices have moved, these pages have the line "Some prices have moved: see Market". Stations, Items and Black Market also have a small arrow beside such
a price, up or down: point at the row to read what the good usually costs there. On Trade Routes that stands in the details of a route. Trade Routes looks for its routes once more when the prices change, and a route you have picked keeps its load and
takes the new prices. If it does not pay any longer, it says so.

Two things to know:

- **If some prices could not be put back** after something went wrong, those traders go on asking the living price while the pages show the game's.
  Market says how many there are. Closing the game puts them right.
- **The [log](The-Ships-Log.md) reckons with the prices in the game's files.** What you had before and after a trade is exact, as it is in your saves. But what a
  single load cost or brought is worked out from the files, so with `economy = on` it can be a little off. The difference then stands under "Other
  income" or "Other costs".
