# Map

The map shows the systems, how they are connected, where you are, and the way of the route or the smuggling run you picked.

![The map with a route from New York to Omicron Alpha](images/map-route.png)
<!-- PICTURE: images/map-route.png: the Map tab with the route of trade-routes.png on it, nothing pointed at; made-up pilot, everything shown -->

*A test run with everything shown and a made-up pilot.*

It uses the picture and the grid of the game's own universe map, so the systems are laid out as you know
them. It has not been laid beside the game's map to compare.

## Signs

![Part of the legend](images/map-legend.png)

| Sign | Meaning |
|---|---|
| Yellow ring that pulses | You are here |
| Solid line | Jump gate |
| Dashed line | Jump hole |
| Thin, faint line ("another way") | A connection that is neither a gate nor a hole |
| Line with a red cross | Closed to you, seen from the end the cross is nearer to |
| Faint dot | A system you have not visited. It has no name and no lines |
| Yellow line with arrows | The way of the picked route or run, with "(buy)" and "(sell)" at its ends. Where it runs behind a name it is dimmer |
| Yellow dashed line ("first, to buy") | From the system you are in to the one where you buy, if you have yet to fetch the commodity there: see [below](#waypoints-in-the-game). Where it takes a line of the route it is beside that |

The legend lists only the signs that are on the map at the moment.

With `show = visited` only the connections you know are drawn. See
["Only where you have been"](First-Steps.md#only-where-you-have-been).

## The picked route

Pick a route in [Trade Routes](Trade-Routes.md) and press **Show on map**. The map draws the way that page
found, under the settings ticked there. For a round trip it draws the way out. For a load from
[your hold](Trade-Routes.md#what-is-in-your-hold) it draws the way from the system you were in when the game last saved, and only the end has a word, "(sell)". The route stays on the map until you pick another
one, or clear it, also when you start the game again: see [Details of a route](Trade-Routes.md#details-of-a-route).

A run of the page [Black Market](Black-Market.md#three-ways-to-fly) comes here in the same way: choose one of its three ways and press
**Show on map** there. The text then says "smuggling run" beside the good, and which way it is: the shortest, the balanced or the
quietest. Where the run takes a jump hole and there is a gate beside it, the hole is drawn. Only one way is on the map at a time.
Pick a route in Trade Routes to have that one back.

![The map with a smuggling run from Omicron Beta to New Berlin](images/map-smuggling-run.png)
<!-- PICTURE: images/map-smuggling-run.png: the Map tab with the run of black-market.png on it, nothing pointed at; made-up pilot, everything shown -->

The text beside the map names the commodity, the two bases, the jumps and the systems on the way. If the way leads
through a connection that is closed to you, it says so. With nothing picked it says "Pick a route in Trade Routes, or a run in Black
Market, to see its way here."

**Clear**, under that text, empties the map. It takes a smuggling run off it, and lets go of the route picked in Trade Routes, so
nothing comes up in its place. The map then stays empty until you pick again. In a window too narrow for text beside the map, the
button stands in front of the route's line under it. The game's own Nav Map stays as it is, unless you use the next button.

## Waypoints in the game

**Set waypoints**, beside **Clear**, puts the way that is on the map into the game's own navigation, as if you had set the waypoints
yourself on the Nav Map. Nothing is set before you press it. A line below the button then says how many there are, and whether they lead to where you buy first.

**Tried once in the game, on a copy of it, on 30 December 2026.** For a route of four jumps from the system the pilot was in, six waypoints were set. The game listed them on its Nav Map
as "Player Waypoint 1" and so on, with a line from one to the next, and showed the first one in flight with the distance to it. **Clear** took them out again. Nobody has flown along them yet. So what
is said below about jumps, landings, missions and the story was read in the game's code and tested outside the game. That they lead to another system first, where you buy, came
after that day and is tested outside the game only.

- The waypoints are the gates and jump holes the map draws, one after the other, and the base where you sell. They begin with the base where you buy, unless you
  are docked there, or have that commodity aboard in the newest save.
- **They begin in the system you are in,** because the game marks only the first waypoint, and only in its own system. So with the commodity aboard you can press the
  button anywhere on the way: what lies behind you is left out. If the way does not go through your system, the button is grey.
- **If you have yet to fetch the commodity from another system, they lead there first.** That is the shortest way you know, by connections that are open to you, and by jump
  gates alone if the route was found with **Jump gates only**. The map draws it as a yellow dashed line. If you know no such way, the button is grey.
- What is aboard is known from your newest save only. The game makes one when you leave a base, so what you have just bought counts once you have taken off.
- They take the place of any waypoints you have set. The game keeps them while you fly, jump and dock, and strikes each off as you reach it. It forgets them when you
  load a game or go back to the main menu, and when a mission shows its objectives. Press the button again then.
- If the story wants to show you a way while waypoints are set, the game drops it, as it does with waypoints you set by hand.
- The last point can stand in the game's list twice. The game changes the last entry of such a list, and the second one is there for that.
- **Clear** takes the waypoints out of the game as well, but only if this button set them, and with them any you have added since. So does **Clear** in
  [Trade Routes](Trade-Routes.md), if they were set for a route from there, and **Remove from map** in [Black Market](Black-Market.md), if they were set for a run. The page you press
  it on says so. Waypoints that another button would take out stay: those of a run when you let go of a route, for example.

The button is grey when it cannot be used, and says why when you point at it: nothing is on the map, a mission is active, no game is loaded, you are not in
single player, or no way leads on from your system: the route does not come through it, or you know no open way to where you buy. During a mission the game's own buttons for waypoints are grey as well. It is also grey
while your newest save holds a way that the story is about to show you, because the game would drop that one if you had waypoints of your own.

If you do not want the button, write `waypoints = off` in [the settings](Settings.md).

## Pointing at a system

![Pointing at New York](images/map-pointing.png)
<!-- PICTURE: images/map-pointing.png: the Map tab, the pointer on New York, its page beside the map, Planet Manhattan in it once; made-up pilot, everything shown -->

Point at a system to see:

- its bases, or with `show = visited` the ones you have landed on, coloured by how the owners regard you. If there
  is room, the owner is named as well. A base where no ship of yours can land is grey, and a line below says why;
- which factions fly there, lawful and unlawful;
- its connections that are closed to you, and in red the stations there that the story has closed for now.

Click the system to see its bases in [Stations](Stations.md).

With `show = visited` nothing is lit before the first save, and the text beside the map says why: "No save game was found, so nothing
counts as visited yet. The systems you have been to light up here." On a server it stays so: see [Multiplayer](Multiplayer.md).

**The names beside the map can be clicked as well:** a base or a system opens in Stations, the commodity in [Items](Items.md), a
faction in [Reputation](Reputation.md). The text about a system stays while you move the pointer from the system across to it.

## Good to know

- On a crowded map a name may find no room. Point at the dot to read it.
- Several systems share a name. There is more than one "Omicron Major". The game's files have them that way, for the story.
- Bases that nothing in space leads to are left out until you have been there. Four of them are scenes of the game's own that are called
  Planet Manhattan too. In Stations and Items they are listed with `show = all`. See
  [How it works](How-It-Works.md#where-you-can-land).
- Six systems are left out, even with everything shown, until you have been there or a picked route leads through
  them. The game's files mark them as hidden. They belong to the story.
- In a small window, the text goes under the map and the details of a system appear next to the pointer. Their names cannot be
  clicked then. The picked route has one line there. If its warnings ("smuggling run", "through a connection that is closed to you") do
  not fit behind it, they have a line of their own above it. **Set waypoints** is there once a route is picked. What is still too long ends in dots: point at it to read it all.
