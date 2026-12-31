# TradeView

TradeView is a mod for **Freelancer: HD Edition**. It adds a window to the game, opened with
**F11**, that works as your ship's computer: it lists trade routes for your ship, shows what every
base sells and what people there say, finds goods by name, draws the way on a star map, tells you how
the factions regard you and how to change that, weighs the risks of smuggling, keeps a log of your
career, and shows what bases would pay in a living market.

It knows your ship, your credits and where you have been, because it reads the game's save games. It
only reads them. As it ships, it changes nothing in the game or in your saves by itself. What it writes, its log file and its
memory, stays in a folder of its own. One button, [Set waypoints](Map.md#waypoints-in-the-game), sets waypoints in the game when you press it, and one
setting, [`economy = on`](Market.md#in-the-game-as-well), lets it change prices in the running game.

![The Trade Routes page with one route picked](images/trade-routes.png)

*Taken from a test run with the real game's data, everything shown, and a made-up pilot.*
<!-- PICTURE: images/trade-routes.png: the Trade Routes tab with one route picked and its details in the strip below the list; made-up pilot, everything shown -->

## Status

This wiki describes version **0.6.1**, which is tested outside the game; in the game, only typing into its boxes was tried, on 31 December 2026 on a copy of the game. Version 0.6.0, which it adds a little to, is released: its author flew it for half an hour on 29 December 2026, with the settings it
ships with, and opened every page, and nothing went wrong. What came after that flight, the button **Set waypoints** and the levels of the ship's
computer, was tried on 30 December on a copy of the game, in part, and is tested outside the game, in a stand-in for it. What nobody has tried yet is listed under
[What is not tested](How-It-Works.md#what-is-not-tested).

## For players

| Page | What it is about |
|---|---|
| [Installing and removing](Installing-and-Removing.md) | What you need, the script, doing it by hand, updating, taking it out |
| [First steps](First-Steps.md) | Opening the window, the line at the top, showing everything |
| [Trade Routes](Trade-Routes.md) | What to carry, from where to where, and how the figures are worked out |
| [Stations](Stations.md) | What a base sells and buys, its description, news and rumours |
| [Items](Items.md) | Finding a good and who sells or buys it |
| [Map](Map.md) | The star map, and the picked route or smuggling run on it |
| [Reputation](Reputation.md) | How the factions regard you, and how to improve it |
| [Black Market](Black-Market.md) | Contraband: where it pays, how closely the ways are watched, whom to be on good terms with |
| [The Ship's Log](The-Ships-Log.md) | Your career, flight by flight, and where your credits came from |
| [The Ship's Memory](The-Ships-Memory.md) | How the log remembers saves the game has written over; privacy, backups, switching it off |
| [Market](Market.md) | A living market: shortages, gluts, and prices that fall where you sell |
| [Modules](Modules.md) | A separate pack that puts the ship's computer up for sale in the game, in six levels |
| [Settings](Settings.md) | Every line of `TradeView.ini` |
| [Multiplayer](Multiplayer.md) | What the window shows on a server, page by page, and what it cannot know there |
| [Troubleshooting and FAQ](Troubleshooting-and-FAQ.md) | When something does not work, and common questions |

## Behind the scenes

| Page | What it is about |
|---|---|
| [How it works](How-It-Works.md) | What is read, what is estimated, what the mod cannot know |
| [For modders and developers](For-Modders-and-Developers.md) | The source, building, the tests, adding a tab. The rules for contributing are in `CONTRIBUTING.md` in the root of the project |
| [Version history](Version-History.md) | What each version brought |

## Where to get it, and where to report a problem

TradeView is published on ModDB and on GitHub, and problems are reported in the same two places. The addresses are on the
page [Installing and removing](Installing-and-Removing.md#where-to-get-it-and-where-to-report-a-problem).

## Licence

TradeView is made by ZaJinx and released under the MIT licence. The text is in the file `LICENSE` in the root of the project. What it uses
from others is listed under [Other people's work](For-Modders-and-Developers.md#other-peoples-work).

Freelancer and Freelancer: HD Edition are the work of other people. TradeView contains none of their files.
