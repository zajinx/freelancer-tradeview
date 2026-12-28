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

The legend lists only the signs that are on the map at the moment.

With `show = visited` only the connections you know are drawn. See
["Only where you have been"](First-Steps.md#only-where-you-have-been).

## The picked route

Pick a route in [Trade Routes](Trade-Routes.md) and press **Show on map**. The map draws the way that page
found, under the settings ticked there. For a round trip it draws the way out. The route stays on the map until you pick another
one, or clear it: see [Details of a route](Trade-Routes.md#details-of-a-route).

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
button stands in front of the route's line under it. The game's own Nav Map is not touched by any of this.

## Pointing at a system

![Pointing at New York](images/map-pointing.png)
<!-- PICTURE: images/map-pointing.png: the Map tab, the pointer on New York, its page beside the map, Planet Manhattan in it several times; made-up pilot, everything shown -->

Point at a system to see:

- its bases, or with `show = visited` the ones you have landed on, coloured by how the owners regard you. If there
  is room, the owner is named as well;
- which factions fly there, lawful and unlawful;
- its connections that are closed to you, and in red the stations there that the story has closed for now.

Click the system to see its bases in [Stations](Stations.md).

With `show = visited` nothing is lit before the first save, and the text beside the map says why: "No save game was found, so nothing
counts as visited yet. The systems you have been to light up here."

**The names beside the map can be clicked as well:** a base or a system opens in Stations, the commodity in [Items](Items.md), a
faction in [Reputation](Reputation.md). The text about a system stays while you move the pointer from the system across to it.

## Good to know

- On a crowded map a name may find no room. Point at the dot to read it.
- Several systems share a name. There is more than one "Omicron Major", and one base can be listed several
  times, like Planet Manhattan in the picture above. The game's files have them that way, for the story.
- Six systems are left out, even with everything shown, until you have been there or a picked route leads through
  them. The game's files mark them as hidden. They belong to the story.
- In a small window, the text goes under the map and the details of a system appear next to the pointer. Their names cannot be
  clicked then. The picked route has one line there. If its warnings ("smuggling run", "through a connection that is closed to you") do
  not fit behind it, they have a line of their own above it. What is still too long ends in dots: point at it to read it all.
