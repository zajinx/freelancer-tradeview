# Black Market

This page is about contraband: which goods the law looks for, where they pay, how to fly them there, and who to be on good
terms with.

![The Black Market page with a run picked](images/black-market.png)
<!-- PICTURE: images/black-market.png: the Black Market tab, a run picked with all three ways found and different, "The way" open below; made-up pilot with a hold and some credits, everything shown -->

*A test run with everything shown and a made-up pilot. Your own list holds only runs between bases you have landed on.*

**Everything here is worked out from the game's files. None of it has been tried in flight yet.** Use it to compare one
way with another. It is no promise that you get through.

## What contraband is

A good is contraband only if the patrols of a lawful faction look for it, and only to that faction. In HD Edition's own
files that is two goods: Cardamine and Artifacts. If another mod adds more, they appear here by themselves.

## The list on the left

| Part | What it holds |
|---|---|
| **Contraband** | The goods the law looks for, with the best price to buy and to sell. "not seen for sale" means that no base you know sells it, "no run with it" that you know no trip that would bring anything |
| **Best runs** | Up to ten trips from one base to another with your ship and your money: the profit, the jumps, and how closely the way is watched. **damage** behind them means that every way takes a lot off the ship |
| **Cannot dock now** | Trips that would pay, but one of the two bases does not let you dock: its owners are hostile to you, or the story has closed it |
| **How smuggling works** | The rules in short |

**The way a run is judged by.** There are [three ways](#three-ways-to-fly) to fly each run. A run is judged by the balanced one if that
is likely to pay, and otherwise by the one of the others that is. The jumps and the word for how closely it is watched are those of that way.

**The colours.** The number of a run is green where it is likely to pay. It is amber where it is likely to cost more than it brings by
all three ways, because the load may be lost too often, or where nobody can say because the files about the patrols could not be read.
The word for how closely the way is watched has a colour of its own: amber for watched, red for heavily watched. "quiet" is green only
where nobody flies who is hostile to you. Otherwise it is plain: few look into your hold on that way, but somebody may shoot at you.

**The order.** First come the runs that bring most for each jump on average, with the scans and the way to the start counted in. Those
that lose come last, the smallest loss first. This is an estimate. The line above the list says it in short, "Best first, by estimate:
point at one.", and in full when you point at it. Point at a run to read about how much it brings or loses on average, and by which way.

The page takes your hold, your credits and your place from the newest save. There is nothing to set. It counts only bases
and connections you know, unless `show = all` is set, and it does not use connections that are closed to you. A run under **Best
runs** ends only at a base that lets you dock, also when you have the load aboard already. Bases where no ship of yours can land are
nowhere on this page, also not under **Cannot dock now**. See [How it works](How-It-Works.md#where-you-can-land).

## The page of a run

At the top: what a load costs and what it brings, for example "A load of 11 costs 8,910. If it gets through, it brings
7,590 profit." If you already carry some, it also says what that will bring.

Under that, in red or amber, anything that stands in the way: a base that turns you away, a station the story has closed for
now, a base where a run began that you cannot land at again, a level you have not reached, or "Likely to cost more than it brings by any of the three ways: too closely watched for what the
load costs." If one way still pays, it says which: "Likely to cost more than it brings by the shortest and the balanced way; by the
quietest way it pays on the average, by estimate."

Amber too is a warning about the ship itself: "Radiation, a minefield or the like takes a lot off the ship on every way (about
2,400), by estimate." It stands there when a way costs the ship 1,000 or more, and names the ways if it is not all of them.
**The number is for the whole ship.** Hull and mounted equipment share it. So the hull of an armed ship loses less than that, and
the equipment wears too. To compare with, **How smuggling works** says what hulls the ships you can fly have: 1,100 to 12,600 in HD
Edition.

### Three ways to fly

| Way | What it is |
|---|---|
| **Shortest** | The fewest jumps, by trade lane where there is one |
| **Balanced** | Goes one jump further for each patrol it avoids |
| **Quietest** | The fewest patrols, also across open space, away from the lanes, and by turning at another place of the same system |

| Column | Meaning |
|---|---|
| **Jumps** | How many jumps |
| **Patrols** | About how many patrols that look for this cargo come near you |
| **How watched** | **quiet**, **watched** or **heavily watched**. An estimate |
| **Scanned in** | The systems in which the law looks for it. "as shortest" means that this way is the same as the one named |

"not known" in one of these columns, or "or more" after a number, means that the files about the patrols could not be read for
all of that way. The page then takes it for a heavily watched way, not for a quiet one.

The word **damage** in amber under the name of a way means that it takes 1,000 or more off the ship, by estimate. That is about the hull
of the weakest ship you can fly.

Point at a way to see whose patrols they are, and what the way takes off the ship: "Off the ship: about 5,400, by estimate; hull and
equipment share it." If nothing on the way takes anything off it, it says nothing about that.

A run opens on the way it is judged by. Click another to choose it. What stands below then belongs to that way.

**Show on map**, at the foot of the page, draws the chosen way on the [Map](Map.md). It stays there until you pick something else to
show: another run here, or a route in [Trade Routes](Trade-Routes.md). While this run is on the map the button reads **Remove from
map**, and takes it off, with any [waypoints](Map.md#waypoints-in-the-game) set in the game for it. **Clear** on the
Map does that too, and lets go of the route picked in Trade Routes as well. A run that is on the map is there again when you
start the game the next time, by the same way.

### The way

System by system: how to fly to the next gate, hole or base, how far across open space, who may scan you there, and who is
hostile to you and flies there. "No patrol that looks for it comes near." is good news.

"The straight line runs through a star or a planet: fly round it." is a warning to take seriously. The page measures straight
lines.

Radiation, minefields and the like wear the ship. The page says how much they take, by estimate, where the flight begins or ends in
them, and where the straight line runs a long way through them. The first you cannot avoid. The second you can fly round. Where it
is less, the page only says that something on the way "takes something off the ship". **Near a star** the number is for flying close
round it. A wide circle can cost much less.

If something lawful is worth carrying on the way home, the last line names it. It is left out if there is no way back, or if the
first base would not let you in again.

### Whom to square

The factions on this way whose regard matters: who owns the two bases, who shoots at you, and who robs. For each it says which
standing ends the trouble, and who sells a bribe for them, if anybody does. Where nothing is left to settle it says so, and those
stand last. A station that the story has closed opens for no standing.

**A bribe never stops the law's scans.** It opens bases and keeps patrols from shooting. A police patrol that likes you
still looks into your hold. Robbers are different: above a standing of 0.20 they leave you and your cargo alone.

The number in the name of the part is how many are not settled yet. "(2+)" or "(?)" means that part of the way could not be read, so
there may be others. Point at the name of a part to read what is in it, and what the number means.

### Fences and talk

**Fences** are bases outside the law that pay more for the good than it costs, best price first, eight at most. "turns you away" in red
stands with a base whose owners are hostile to you; if you are docked there, it is "turns you away once you have left". Those that the
story has closed are not listed, but counted below the list. **What people say** has the rumours about the good from bases you have been
to. Rumours from people who want to know you better first are folded away.

### Click to go on

A name with a faint line under it leads to its page: a base or a system to [Stations](Stations.md), the good to [Items](Items.md), a
faction to [Reputation](Reputation.md).

## The page of a good

Click a good under **Contraband** to see who scans for it, which robbers want it for themselves, and where it pays: the
best base to buy at and the best to sell at, what each unit brings, and the best lawful cargo on the same trip to compare
with. If one of the two bases turns you away or is closed, it says so. It also names a base with a better price that the story has
closed for now. **Show the ways** opens the run.

With [`economy = on`](Market.md#the-other-pages-go-by-what-the-trader-asks) all of this goes by what the traders of the running game ask, and a price
that has moved has the usual one beside it.

![The page of a contraband good](images/black-market-good.png)
<!-- PICTURE: images/black-market-good.png: the Black Market tab, a good picked in the list, "Where it pays" and the button "Show the ways" to be seen; made-up pilot, show = visited -->

*The same pilot, with only the bases visited so far: nine in four systems. None of the runs is likely to pay yet, and the page says so.*

## The rules, as far as they are known

- **Ships that fly along a patrol path look into holds,** if their faction looks for what you carry. Convoys of freighters on the
  trade paths do so too. Ships that travel in trade lanes and ships that roam do not.
- Where several groups fly the same path, the game draws one of them each time, each by its weight against the others. The page
  counts them that way.
- A patrol notices you within 2.5 km and has to come within 500 m to scan. The law says so first; robbers do not.
- **Not every patrol that notices you scans you.** One that has let you pass does not ask again.
- What is found has to be dropped, all of it, within 20 seconds. Your standing stays as it was. If you refuse, that patrol
  turns on you.
- **Nobody is scanned inside a trade lane.** Patrols are near where you leave one, where you arrive and where you set out.
- The law patrols at most jump gates (64 of 74) and at few jump holes (3 of 83), in the systems it patrols.
- Open space far from the lanes has fewer patrols. Crossing it takes longer.
- **Radiation, clouds and minefields do not add up.** Where they lie in one another, only the smallest one you are in counts. A zone
  that only slows a ship down takes nothing off it.

These come from the game's files and from studies of its code, not from flying.

## What it cannot know

- **Whether a patrol is really there when you pass.** The game sends them out as you fly. The page counts how many there are
  on average.
- **How many patrols there really are.** The number is more likely too high than too low: wherever a patrol can be, one is counted.
- **How often a patrol that comes near also scans.** This is the weakest number behind "quiet" and "watched".
- **What a way really takes off your ship.** The number is an estimate. For the hull alone it is too high, because the mounted equipment
  takes its share. For the whole ship it can be too low, because the time it takes to reach cruise speed, to dock and to jump is not
  counted. Nothing was found in the game's code by which a shield keeps any of it off. Whether armour or a trade lane does is not known.
  The page does not know how much your own ship can take. No way is chosen to go round such places: it only says what they cost.
- **What the story will close next.** Stations that were closed when the game last saved are taken into account: no run goes
  there, except under **Cannot dock now**.
- **What has happened since the last save.**

It does not say how long a way takes.

## When there is nothing to show

| What it says | What to do |
|---|---|
| "No base you have been to trades in anything the law scans for." | Explore. With `show = all` it looks at every base |
| "No save game was found, so nothing counts as visited yet." | Save the game once. On a server set `show = all` |
| "Multiplayer game: the server keeps your pilot, so nothing counts as visited." | Set `show = all`. See [Multiplayer](Multiplayer.md) |
| "Where the patrols fly is still being read." | Wait a second |
| "You have no credits to buy a load with." | Earn some first |
| "Your ... credits do not buy any of it." | Earn some more: they do not pay for one unit |
| "None of these is likely to pay, by any of the three ways: they are watched too closely for what the load costs." | The runs are listed, but none is worth the risk |
| "None of these is known to pay: who patrols some of the ways could not be read." | The runs are listed, but nobody can say what they risk |
| "No way can be judged: ..." | Where the patrols fly could not be read at all. The words behind it are the reason |
| "None: every run you know of needs a base that turns you away." It may go on: "or that the story has closed for now." | See **Cannot dock now**, and [Reputation](Reputation.md) for how to be let in. What the story has closed only the story opens |
| "You know no open way from where you are to where one starts." | Find another gate or hole, or fly closer |
| "Cardamine: nobody sells it to you yet: your level or your standing is too low." | Rise in level, or see [Reputation](Reputation.md) |
| "Cardamine: no run with it can be flown for now: the story has closed a base that each of them needs." | Go on with the story |

## Good to know

- A run you have picked stays when the game saves again. A run the page chose by itself is chosen anew, unless you have its cargo
  in the hold by then.
- A way that is on the [Map](Map.md) follows the page: choose another way of the same run, or save the game, and the map shows the
  new one. If the run is no longer possible, the map goes back to the route you picked in Trade Routes.
- In a narrow window the tables of this page can be scrolled sideways.
- A shorter list of who scans for what is in the [Scan column](Trade-Routes.md#the-scan-column) of Trade Routes.
