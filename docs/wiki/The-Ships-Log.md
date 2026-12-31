# The Ship's Log

The tab **Log** tells what happened in your career, flight by flight, and where your credits came from and went.

It is worked out from your save games. Each save is compared with the one before it, and what is different is put into
words. So the log knows a great deal, but not everything: see [What it cannot know](#what-it-cannot-know).

![The flights, with one unfolded](images/log-flights.png)
<!-- PICTURE: images/log-flights.png: the Log tab, view Flights, the newest flight unfolded with entries under all three headings, the two views with the totals beside them and the "Show" boxes to be seen; made-up saves -->

## The totals

The page has two views, **Flights** and **Ledger**. Beside their names stands what your career comes to, as of the newest save: time
flown, kills, missions flown, and how many systems and bases you have visited, out of those there are to visit. Systems the game hides
from its map, with their bases, and [bases where no ship of yours can land](How-It-Works.md#where-you-can-land) count only once you have
been there. In a narrow window the last of these figures are left out. Point at the line to read them all.

Your level and your credits are in the line at the top of the window.

## Flights

A *flight* here goes from one base to the next: what you did at the base, the way, and the landing. The newest is at the top.

The game saves by itself when you take off from a base, and when a game ends while you are docked. By its code it does not save when you
land. So what you buy at a base for the next trip can stand in the flight that brought you there, under its landing.

| Column | Meaning |
|---|---|
| **Flight** | From where to where. "and back" means that you landed where you had set out. "still there" means that you have not left |
| **Last save** | Date and time of the last save of this flight. That is the one at its end, or, if you are still under way, the newest |
| **Flown** | How long it took, time on the base included |
| **Jumps** | How many jumps between systems |
| **Credits** | How much more or less you had afterwards, without what you paid at its end for the way on: see below |

**What the amount leaves out.** What you bought at the base where the flight ended, goods, supplies, equipment or a ship, was for the
way on. So it is not in the amount, whether or not you sold anything there; otherwise a full hold for the next trip would make a good flight
look like a loss. An amount in green is a gain by the same reckoning. What was left out is said when you point at the flight, and right
under its line when you unfold it:

> Not in it: what was bought at Beta Station for the way on, -38,599. With that the flight comes to -14,520.

- **For equipment and ships it is the price less what the old ones fetched there.** A gun you only took off and sold is income of the flight.
- **"about" before the amount** means that what was left out is an estimate, and so the amount is one too: the saves do not show for certain
  what was paid, or where. "With that the flight comes to" is read from the saves in any case.

What you bought stays in the amount where the saves do not show that it was for the way on:

- It may have been bought for this very flight: it is not certain where, and the base you set out from, or one you first landed on along the
  way, sells it too.
- You sold it again at the same base before you left.
- The game was saved between your landing and your buying, by you or by the story. Then it stands in the next flight, at its start.
- It replaced what you had used up on the way, such as ammunition. That and repairs are costs of the flight.

**So do not add the column up:** it comes to more than your credits grew by. What came in and went out in all is in the
[ledger](#ledger), and that adds up exactly.

Click a flight to unfold it. A made-up example:

```
Planet Manhattan > Planet Denver              21 min   1 jump   +3,630
   At Planet Manhattan
      Bought 30 Water, probably here                        about -450
      Took a mission from the job board
   Took off from Planet Manhattan
      Made 1 jump, probably by way of the gate to Colorado
      First time in Colorado
      Destroyed 4 Bloodhound
      Picked up 2 Nanobots
   Landed on Planet Denver
      Sold 30 Water, probably here                          about +780
   All in all
      Income the saves cannot break down: usually loot
      sold along the way, and mission pay the saves do
      not name                                            about +3,300
      Changed most: Liberty Rogues (-0.65 to -0.71)
      14 smaller changes in standing
```

**Choose what you want to read.** The boxes behind **Show** switch whole kinds of entries on and off: Travel, Trade,
Missions, Combat, Standing and Ship. They are all on at first. Point at one to see what belongs to it.

**Click a name with a line under it to go there.** A base or a system opens in [Stations](Stations.md), a good in [Items](Items.md), a
faction in [Reputation](Reputation.md). Names that the other page has nothing about have no line and do not react.

**Some lines unfold.** Small changes in standing are counted in one line, and so are new pages of your pilot's diary. Click the
line to read them.

### How sure a line is

| Word | Meaning |
|---|---|
| "exactly" before an amount | At the listed prices the credits come out to the last one. That is judged for everything between two saves at once: one thing that cannot be reckoned, a repair say, and all of it says "about" |
| "about" before an amount | Worked out from the listed prices, or, in a flight's own line and in the lines of the ledger, with an amount that is. What the saves cannot break down is not worked out: it is what is left over, and says "about" if it is left over beside such an amount |
| Neither | The amount was read from the save, or is the plain difference between two saves; in the ledger also a sum of amounts that are all exact |
| "probably at ..." | Between the two saves you were at more than one base. This is the one where it fits best |
| "probably here" | The same for the base that the heading names. A landing at a base you already knew leaves no trace in the save. So the place is certain only where the credits come out with this base and with no other |
| "probably by way of ..." | The save tells how many jumps you made, not which. This is the way that fits |
| "perhaps" | A guess with less behind it |
| "?" behind the date of a flight | By the computer's clock, this was before the flight below it, which it follows, or one save of it was made before the save it follows. Either the clock was wrong, or this was flown first and given up. Point at the flight, or unfold it, to read which |

### Flights you went back on

If you load an older save and fly on from there, what came after that save is no longer part of your career. Those flights
are not thrown away. They are folded into a line at the end of the list, for example "3 flights flown and then gone back
on". They do not count in the ledger.

## Ledger

![The ledger](images/log-ledger.png)
<!-- PICTURE: images/log-ledger.png: the Log tab, view Ledger, "Credits in and out", the chart with several level marks, and at least one row under "Best runs"; made-up saves -->

### Credits in and out

It starts with the credits in the first save and ends with those in the newest. What stands in between adds up exactly.
A line that says "about" has an amount in it that was worked out from the listed prices. "Other income" and "Other costs" are not worked out:
they are what is left over, and say "about" where it is left over beside such an amount. The sum of all lines is certain, the share of a line
that says "about" is not.

| Line | What is in it |
|---|---|
| **Goods sold**, **Goods bought** | Commodities, at the listed prices |
| **Mission pay** | Missions from the job board whose pay the saves tell |
| **Other income** | What the saves cannot break down: usually loot sold along the way, and mission pay the saves do not name |
| **Other costs** | The same for costs: usually repairs, and supplies bought and used up on the way |
| **Ships**, **Equipment** | What you paid, less what the old ones fetched |
| **Ammunition and kits** | Ammunition, repair kits and shield batteries |

"Other income" is often the largest line. That is no mistake. If there is no save from between taking a mission and being paid for it,
the next save shows more credits and nothing about where they came from.

Below is how many credits you made for each hour flown. It is on the low side: ships and equipment are paid out of it, and
the time on bases counts.

### Credits by time flown

A chart. Each dot is one save. Where saves lie so close together that their dots would cover one another, only some have one. To the
right is time played, upwards are your credits. The numbers at the top mark where a new level first shows. The yellow dot is the
newest save. Point at a dot to read about it.

### Best runs

The trips from one base to another that brought most: what you carried, from where, to where, the profit, and the profit for
each hour. "picked up" means that you found the goods in space, and "aboard at the first save" that you had them before the log begins.
All that such goods brought counts as profit.

"about" before the profit means that the saves do not show for certain where it was traded, or for how much. What stands there is the
likeliest. In a narrow window the profit for each hour is left out. Point at the profit to read it.

### Goods traded

Every commodity you have dealt in: how many you bought, picked up, sold, lost and still have aboard, and what it brought. "about" before
the profit means that it is an estimate.

## Which saves it uses

With the [ship's memory](The-Ships-Memory.md) switched on, as it is from the start, every save is remembered from the moment the
game writes it, also when the game writes over the file later. So the log grows longer than your save folder. The line at
the bottom says how far back it goes:

> From the ship's memory and the save games: 112 saves, back to 2026-12-01.

Without the memory it uses only the files in your save folder. If the memory is switched on but cannot be used, the line at the bottom goes
on: "The ship's memory is not in use." Point at these words to read why. See
[When something is wrong with it](The-Ships-Memory.md#when-something-is-wrong-with-it).

**Several careers.** If there are saves of more than one career, the log shows the one you are playing, which is the one
with the newest save in the save folder the game uses. It tells careers apart by what can only grow, such as the time flown and the
systems visited.

**Several installs.** The log of each ends with the newest save in its own save folder. If you copied your saves from one to the other,
what you flew on in the other one counts here as gone back on. If you began a game in each, the log of one can begin with a save of
the other, because two new games look alike. What you did in the other one after that is not in it.

**A wrong clock.** Which save follows which goes by the same things. The date of a save helps to choose where more than one order is
possible, and is not believed where it cannot be right. A flight that does not go with the clock has a "?" behind its date. If the
clock was put back while you flew, a short flight can still end up among those you went back on. If it was ahead, and the newest save
is dated later than today, the log can take the wrong flights for those you gave up, until the game saves again.

**Saves that cannot be read** are counted at the bottom, those in the folder and those in the ship's memory. Point at the line to
see why.

## What it cannot know

- **The order of things in flight.** It knows what happened between two saves, not what came first.
- **A flight on which the game never saved.** It becomes part of the next one.
- **What a repair cost**, and the state of the hull. The saves do not hold them.
- **The pay of a mission** that was taken and finished between two saves.
- **Why a standing jumped** when the story changed it.

The more often the game saves, the more exact the log is. It saves by itself when you take off from a base, when you arrive in another
system, and when a game ends while you are docked: when you go back to the main menu, load another game or leave Freelancer. If you end
it in space, it does not save. It does not save when you land either, unless the story asks for it. That was read in the game's code. In
the flight with 0.5.0 it saved at take-off, on arriving in a system, at some points of the story and on leaving the game while docked, and with 0.6.0 on
loading another game while docked. The rest nobody has watched yet. So if you want the log to be exact, save when you land.

The prices are those in the game's files, in whole credits, cut as the game cuts them. A used piece of equipment is reckoned at 0.3 of its
price, and a ship you trade in at 0.8 of what its hull costs. Its engine, power plant, scanner and tractor beam go with it, unless you keep
them, and count as used equipment, at 0.3; the new ship comes with its own, at the full price. It has its own shield generator too, which costs
the full price if you take it. If that is the same as your old one and you have one of them afterwards, the saves do not show which, and the
log speaks of it only if the credits then come out. Both figures were read in the game's code. The 0.8 has been seen in a save as well, and
came out to the credit. The 0.3 has not been seen in one yet.

They are the prices the files have today. A save does not say what a thing cost, so when you install, update or remove a mod that changes
prices, flights long over are worked out again with the new ones. What came out "exactly" may then say "about", what a line names may
come to more or less (by thousands of credits, where the mod prices engines or power plants in the thousands), what was told as sold may read as used, and the lines of the ledger shift with it. The credits in your saves, and the chart that is drawn from
them, stay as they are.

With [`economy = on`](Market.md#in-the-game-as-well) a trader may have asked something else. The log does not know that: your credits are right, but what a load cost
or brought is given at the price in the files, "exactly" becomes "about", and the difference is under "Other income" or "Other costs". A trade made at
a stop between two saves may be missing.

## When there is nothing to read

| What it says | Meaning |
|---|---|
| "Reading the pilot's log..." | Wait a second |
| "No save game was found, so nothing counts as visited yet. The log starts when the game first saves." | Save the game once. On a server it stays empty |
| "Multiplayer game: the server keeps your pilot, and the log is made from the saves on this computer. So it stays empty." | See [Multiplayer](Multiplayer.md) |
| "No save game could be read. The log starts when the game next saves." | There are saves, but none could be read. Below it stands why |
| "There is one save so far. The log tells of a flight once the game has saved again." | Fly, land and save |
| "Nothing but what is switched off above." | Tick more boxes behind **Show** |
