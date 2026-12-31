# Trade Routes

This page lists what you can buy at one base and sell for more at another, best profit first.

![The Trade Routes page](images/trade-routes.png)
<!-- PICTURE: images/trade-routes.png: the same picture as on the page Home -->

*A test run with everything shown and a made-up pilot. Your own list is much shorter at first: it holds
only bases you have landed on.*

It covers commodities, the goods you carry in the hold. Ships and equipment are not in it.

## The settings

| Setting | What it does |
|---|---|
| **Hold** | How many cargo units the ship carries |
| **Credits** | Money to buy the cargo with. 0 means no limit |
| **Start in** | Only routes that begin in this system. "Anywhere" lists all |
| **My ship** | Puts hold, credits and start back to your ship's |
| **Max jumps** | The longest trip one way, counted in jumps between systems. "any", which is 0, means any length |
| **Jump gates only** | Do not travel through jump holes |
| **Avoid locked gates** | Leave out the jump gates and jump holes that are closed to you |
| **Skip hostile bases** | Neither buy nor sell where the base's owners are hostile to you |
| **Round trip** | Out and back between two bases, with the best load each way |

**They follow your ship.** Hold, credits and start are filled in from your newest save, and again each
time the game saves. A field you change by hand keeps your value until you press **My ship**.

"Avoid locked gates" and "Skip hostile bases" are switched on from the start. When no save game could be
read, the page does not know you: the hold starts at 100, credits at 0, "My ship" and "Skip hostile bases"
are missing, and "Avoid locked gates" is off.

## The columns

| Column | Meaning |
|---|---|
| **Commodity** | What to carry |
| **Scan** | Somebody on the way looks for this cargo. See [below](#the-scan-column) |
| **Buy at**, **Price** | Where to buy, and the price of one unit |
| **Sell at**, **Price** | Where to sell, and what you get for one unit |
| **Units** | How many you can carry and pay for |
| **Jumps** | How many jumps between systems. For a round trip, there and back |
| **Load back** | Round trips only: what to carry on the way back, and what it earns |
| **Profit** | What the trip earns |
| **Per jump** | The profit divided by the jumps |

Click the heading of a column to sort by it, and again to turn the order round. "Scan" and "Load back"
cannot be sorted.

Names of bases are green where the owners are friendly to you and red where they are hostile.

**Where the names need more room than there is**, the bases stand there without their systems and "Load back" has only the name of
the good, if every column fits then. **In a narrow window** where that is not enough, columns are left out before a name is cut off:
first the two prices, then the units, then the jumps. The column the list is sorted by stays. If they do not fit even so, the
systems go too. What is left out is in the details of the route. In a very narrow one the table can be scrolled sideways. A name
that is cut off all the same ends in dots: point at the row to read it whole.

## What is in your hold

If your newest save has commodities in the hold, they stand above the list, one line for each. It does not matter where you bought them,
or whether you still have money.

| Column | Meaning |
|---|---|
| **In your hold** | How many, and of what |
| **Scan** | As in the list below, for the way to that base |
| **Sells best at**, **Price** | The base that gives the most for one unit, and how much. Of two that give the same, the nearer one |
| **Jumps** | From where the game last saved you. 0 is the system you are in |
| **Brings** | What all of it sells for there |
| **Per jump** | That, divided by the jumps |
| **Buyers** | **All 5** lists every base that takes it, in place of the routes: click the heading of a column to sort them. **Back to the routes** brings the list back |

Only bases that the list below would sell at as well are in it: known to you, where you can land, not closed by the story. **Max jumps**, **Jump
gates only**, **Avoid locked gates** and **Skip hostile bases** count here too. Hold, Credits and Start in do not. If nobody is left, the line says why: "No base you know takes it", "No buyer
with these settings".

Click a line, or a base in the long list, to pick it. It is then the picked route like any other, and begins where you are: **Show on map** draws the way from
there, and [Set waypoints](Map.md#waypoints-in-the-game) works for it. With each save the way begins where you are by then, and once the load is sold the pick is let go of.

**What you paid** is not in the list, because a save does not say it. The strip under the list says what the [ship's log](The-Ships-Log.md) can tell: "You paid
about 1,200 for this load: a profit of about 2,300." or "What you paid for this load is not known."

Equipment, ammunition and the levels of the ship's computer are not in the block, also if they lie in the hold. If there is nothing to sell, the block is not there.

## Details of a route

Point at a row to read it in full: what to pay, who owns each base, the way, and who scans for the cargo. Where your money and not your
hold limits the load, it says so: "8,462 credits buy no more: the hold takes 35."

![Pointing at a route shows its details](images/route-details.png)
<!-- PICTURE: images/route-details.png: the Trade Routes tab, the pointer on a row whose details name somebody who wants the cargo; only the table and the whole of the tooltip; made-up pilot, everything shown -->

Click a row to pick it. The details then stay in a strip under the list, and pointing at that row shows nothing more. The strip has five
buttons:

- **Show on map** draws the way on the [Map](Map.md);
- the names of the two bases open their pages in [Stations](Stations.md);
- the name of the commodity opens its page in [Items](Items.md);
- **Clear** lets go of the route: the strip goes, no row is lit, and the way is taken off the map if it was drawn there.
  [Waypoints](Map.md#waypoints-in-the-game) set in the game for that route are taken out as well.

**A picked route stays picked**, also when the game saves again, when you have spent your money on the cargo, or
when you change the settings and the route is no longer in the list. The units and the profit stay as they were
when you picked it. Only the way is looked for again, so a gate that has closed meanwhile is taken into account.
Click the route in the list again for figures as of now.

If you tick or untick **Round trip**, and the new list has the same load, the strip goes over to that trip. If it does not, the strip
stays as it was and begins with "As picked, one way." or "As picked, there and back."

**It is still there when you start the game again,** the route, the round trip or the load from your hold, with the figures it was picked
with. TradeView keeps it in a small file: see [How it works](How-It-Works.md#what-it-writes). It comes back for the pilot it was picked for, by name, and only if
the route is still one for them. If you load the game of a pilot of another name first, it waits. The waypoints in the game do not come back: press
**Set waypoints** again.

It is let go of when you press **Clear** here or on the Map, when you pick something else, or when you load the game of a pilot who does not know one of its
bases.

If you put a smuggling run from [Black Market](Black-Market.md) on the map, the route picked here stays picked. **Show on map** brings
it back.

If something is wrong with the way, the strip says so: "It leads through a connection that is closed to you.",
"There is no way by jump gates alone." or "You know no way there." If the story has closed the station where you would sell since you
picked the route: "It is closed by the story for now: you cannot dock there."

## How the figures are worked out

**Price.** Each good has a list price in the game's files, and each base a factor for it. The price is one
times the other in whole credits: as in the game, what is behind the point is left off and not rounded. 239.99 is 239. Now and
then a price is one credit below what your calculator says, because the game keeps a factor like 1.3 as a number a
little smaller: 100 × 1.3 is 129. Everything else on the page is reckoned with these whole prices.

With [`economy = on`](Market.md#the-other-pages-go-by-what-the-trader-asks) the page reckons with what the traders of the running game ask. It then says
"Some prices have moved: see Market", and the details of a route have the usual price beside each one that has moved: "146 each (usually 150)".

**Units.** The hold divided by the room one unit takes, rounded down. If you have set Credits, no more than
you can pay for.

**Profit.** Units × (selling price − buying price).

**Per jump.** Profit ÷ jumps. A trip inside one system counts as one jump.

**Where you can sell.** Every base that has the commodity on its list takes it at the price shown, also if it
sells the same commodity itself. A base that does not list it is not offered as a buyer. Neither is a station that the
story had closed when the game last saved.

**Bases where no ship of yours can land.** The game's files give some bases a market and no dock for a player's ship. No route sends you
to one, neither to buy nor to sell, also with `show = all`. If the story has brought you into one, a route can begin there for as long as you
are docked. Nothing comes back to it, so there is no round trip. See [How it works](How-It-Works.md#where-you-can-land).

**Where you can buy.** Where the base sells the commodity, and where your level and standing are high enough
for it. These two limits do not count for selling. A station that the story has closed counts only while you are docked there, and
only for trips one way: nothing comes back to it.

**Order.** Highest profit first. Where two are equal, the one with fewer jumps, then by name.

### Round trips

A round trip is listed once for each pair of bases, with the best load for each way. What you earned on the
way out can be spent on the way back. If nothing is worth carrying back, the flight home still counts in the
jumps. "Max jumps" is for each way separately.

### The way

The way is the one with the fewest jumps through the systems and connections you know, under the settings
you have ticked. How far you fly inside a system, trade lanes and the time it takes are **not** taken into
account. Two routes with the same number of jumps can take very different times.

### Closed gates

During the story the game closes jump gates and jump holes. Your save lists the ones that are closed to you
at that moment, and that list is used. Without a save, the list for a new game is used, which most players
have long left behind.

## The Scan column

| Mark | Meaning |
|---|---|
| Red triangle | **Contraband:** a lawful faction somewhere on the way scans for this cargo |
| Amber dot | **Robbers:** an unlawful faction that is not friendly to you wants it for itself |
| Dim question mark | Not known: where the patrols fly is still being read, or could not be read for all of the way |
| Nothing | Neither, or only factions that are less keen on it or friendly to you. The details name them |

![A round-trip list with red and amber marks](images/round-trips.png)
<!-- PICTURE: images/round-trips.png: the Trade Routes tab with Round trip ticked, no route picked, red triangles and amber dots both to be seen, all eleven columns; made-up pilot, show = visited -->

It counts a faction only in the systems where its ships fly along **patrol paths**, because those are the ships that look into
holds. Convoys of freighters on the trade paths are among them. Point at a route to read who they are and where: "Robbers want it for
themselves: Anglers in Beta." Point at the word **Scan** above the column to read what the marks mean.

Read a mark as "may happen", not as "will happen". It counts whole systems. It does not know how close to a patrol your way
passes. For contraband, [Black Market](Black-Market.md) looks closer: it compares three ways and says where on them the patrols are.
None of this has been checked in the game yet.

## When the list is empty

**At first there is too little to choose from.** A route needs two bases you have landed on. If there can be none whatever you set, the
page says why:

| What it says | Meaning |
|---|---|
| "No save game was found, so nothing counts as visited yet. A route needs two bases you have landed on." | The game has not saved yet, its saves were not found, or you play on a server |
| "Multiplayer game: the server keeps your pilot, so nothing counts as visited." | There is no single-player save to go by. See [Multiplayer](Multiplayer.md) |
| "You have not landed anywhere yet. A route needs two bases you have landed on." | Land, and let the game save |
| "You have landed on one base so far, and a route needs two." | One more |
| "Between the 2 bases you have landed on there is nothing worth carrying." | Land on more bases |
| "What could be carried between the bases you have landed on is out of your reach for now: a station is closed, or does not sell to you." | Land on more bases, or see [Stations](Stations.md) for what they ask of you |

Behind each of these stands how to see everything instead: with `show = all` in `TradeView.ini`. See
[Showing everything](First-Steps.md#showing-everything).

**Otherwise it is the settings:**

| What it says | What to do |
|---|---|
| "Set the hold size to see what it could carry." | Hold is 0. Type a number |
| "You have no credits to buy cargo with. Set an amount in Credits to plan with." | Your pilot has less than one credit. Type an amount to plan with |
| "... will not buy anything worth carrying." | You have too little money. Earn some, or type a larger amount to plan with |
| "... will not buy anything worth carrying from ..." | The same for one system. Press **Look anywhere**, or type a larger amount |
| "Nothing worth carrying starts in ..." | Press **Look anywhere**, or choose another system in "Start in" |
| "The story has closed ... for now: no round trip comes back to it." | You are docked at a station that is closed. Untick **Round trip** to see what can be carried out of it |
| "Nothing in space leads to ... No round trip comes back to it." | The story has brought you into a base where you cannot land by yourself. Untick **Round trip** to see what can be carried out of it. For a base with moorings only it says that instead |
| "Nothing worth carrying with these settings." | Allow more jumps, or untick a box |

If the list is only short, look at the line above it: "12 more are out of reach with 40 credits." means that there are
more routes, but you cannot pay for one unit of their cargo.

A 0 that you type into Credits yourself always means no limit, also if your pilot has no money.

## Good to know

- Prices have not been compared with the game's trading screen yet.
