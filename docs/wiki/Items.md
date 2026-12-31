# Items

This page finds a good by name and shows who sells it and who buys it. A *good* is anything that is traded:
a commodity, a piece of equipment or a ship.

![The page for Gold](images/items-gold.png)
<!-- PICTURE: images/items-gold.png: the Items tab, "gold" typed into the search box, the page of Gold; made-up pilot, everything shown -->

*A test run with everything shown and a made-up pilot.*

## Searching

The search box is ready as soon as you open the tab. Type a part of a name. Capital letters make no
difference. Goods that no base trades are greyed. The cross at the end of the box empties it.

With `show = visited` you find only goods that are traded at bases you have landed on. If there is none, the list says why, for example
"Nothing that the bases you have been to trade has that in its name." or "You have not landed anywhere yet."

## The page of a good

At the top: the picture, the name, what kind of good it is, and its **list price**. The list price is the
game's basic price, in whole credits. Each base has its own.

Under that, as far as it applies:

| Line | Meaning |
|---|---|
| "In your hold: 12" | How many you carried when the game last saved. **Where to sell it**, beside that, lists every base that takes this commodity, in [Trade Routes](Trade-Routes.md#what-is-in-your-hold) |
| "You are flying this ship." | It is your ship |
| "Contraband to the ..." | Lawful factions that scan for this commodity. See [Black Market](Black-Market.md) |
| "Robbers want it for themselves: ..." | Unlawful factions that scan for it |
| **Description** | The game's text. Click to unfold it |

Click the name of a faction to open it in [Reputation](Reputation.md).

### Sold at ...

Every base where you can buy it, cheapest first. **Level** and **Standing** are what the base asks of you.

![A turret that some bases will not sell to this pilot](images/items-out-of-reach.png)
<!-- PICTURE: images/items-out-of-reach.png: the Items tab, Justice Turret Mk II, the pointer on a dimmed line so that its tooltip gives the reason; the same pilot as in stations-market.png; everything shown -->

A dimmed line is out of your reach. Point at it to see why.

**"closed for now"** behind the name of a base, here and in the list below, means that the story has closed that station: you cannot dock
there. If you are docked in it, the line is not dimmed, but once you have left you cannot dock again.

With `show = all` some lines are dimmed because no ship of yours can land at that base. They stand at the end of the list, here and in the
list below, whatever their price. Point at one to read which of two reasons it is: "Player ships cannot land here: there are only moorings, for
transports and other big ships." or "Nothing in space leads here." They count in the number above the list, which
says how many they are: "Sold at 9 bases (1 where you cannot land)". If the story has brought you to
such a base, its line is like any other for as long as you are docked there. See [How it works](How-It-Works.md#where-you-can-land).

If nobody sells it, the page says "No base you have been to has it for sale.", or "No base has it for sale." with `show = all`.

### Bought, but not sold, at ...

Commodities only: the bases that take it but do not sell it, best price first. The bases under "Sold at" take
it as well, at the price shown there.

Click a base in either list to open it in [Stations](Stations.md).

With [`economy = on`](Market.md#the-other-pages-go-by-what-the-trader-asks) both lists have what the traders of the running game ask, and are in that
order. A small arrow marks a price that has moved. Point at the line to read the usual one. The list price at the top stays the game's.

## Good to know

Several goods can have the same name, for example a missile launcher and its ammunition. They are listed
one after the other. The picture and the price tell them apart.
