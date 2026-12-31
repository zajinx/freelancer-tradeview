# Reputation

This page shows how every faction regards you, how that changed while you flew, and what you can do to improve it.

A *faction* is one of the game's groups: a navy, a police force, a company, a band of pirates. Your **standing** with a
faction is a number from -1 to 1. At -0.60 or below the window calls it hostile, at 0.60 or above friendly, and neutral
in between.

![The Reputation page with one faction picked](images/reputation.png)
<!-- PICTURE: images/reputation.png: the Reputation tab, a faction picked that is neutral and has something under "Ways to improve it" (a bribe and jobs), a chart with several saves, and one line at the top of the page about a faction close to turning hostile; made-up pilot, show = visited -->

## At the top: what is at stake

Up to three lines warn of factions whose bases you know: those that are close to turning hostile, and those that are hostile and
trade in what you have in your hold. A line says how little is missing, for example:

> Alpha Navy (-0.52): destroy 3 more of their ships, by estimate, and they shut you out of Planet Alpha, where your Gold is traded.

Click a line to see that faction. If there is nothing to warn of, it says "No faction whose bases you know is close to
turning hostile." or, if there is none left that could turn, "Every faction whose bases you know is hostile to you already."

## The list

| Column | Meaning |
|---|---|
| **Faction** | Its name. Type a part of one into **Filter by name** to find it |
| **Standing** | A bar with marks at -0.60 and 0.60, the number, and the word |
| **Change** | What changed since the save before. Empty if nothing did. A save made within the same minute of flying does not count as the one before |

Click a heading to sort by it. In a narrow window **Change** is left out, unless the list is sorted by it, and then the bars.

The list has every faction in your save, also ones you have not met yet. Only copies of factions that the story uses for itself are left
out. The game's own status screen leaves out the same ones, by its code.

Where two factions have the same name, the second has a number behind it.

## The page of a faction

### Standing by time flown

A line through your save games: to the right is time played, upwards is the standing. The upper part is where the faction
is friendly, the lower part where it is hostile. Each dot is one save; where saves lie very close together, only some have one. Point at
a dot to read the number and when it was.

With one save there is one dot: "One save game so far; the line starts with the next."

### Ways to improve it

What you can do. Click a way to unfold it. What is closed for this faction stands at the end:

| Way | What it means |
|---|---|
| **Bribe** | Somebody on a base takes money and puts in a word for you. The page says about what it costs, who to ask and where. With a lawful faction it adds "The law still scans your hold." |
| **Jobs from them** | Missions of this faction from a job board. The page says about how many it takes |
| **Fight** a faction | Destroying the ships of their enemies. The page says about how many, and where they fly |

Under "Through others, whose regard carries over to them:" are bribes for other factions and jobs from them. Factions
have friends and enemies: what you do for one changes how the others see you.

What is green can be done now. For the rest, a line beginning with "First:" says what has to come before: more credits, a
better standing with somebody, or a later point in the story. For a station that is closed to you at the moment it says "First:
wait; it is closed by the story for now."

Each way also names its price in other people's regard. "Makes ... hostile." in amber is a warning: this way turns another
faction against you. "Doing it once also changes:" lists who else moves, and by how much, the most affected first.

Places come with how far they are, counted in jumps from where you are. With `show = visited` only bases you have landed on
and systems you have been to are named. If there are others, the page says how many you have not found yet, not where they
are. A base where no ship of yours can land is never named or counted, whoever sits in its bar. See
[How it works](How-It-Works.md#where-you-can-land).

![The ways to improve a standing](images/reputation-ways.png)
<!-- PICTURE: images/reputation-ways.png: the Reputation tab, only the part "Ways to improve it": a way in green, unfolded, and one with a line "First:" and an amber warning; made-up pilot, show = visited -->

If nothing is listed, the page says why:

| What it says | Meaning |
|---|---|
| "As good as it gets: nothing you do lifts a standing past 0.90." | You are at the top. If the story has set it higher, it goes on: "The next thing you do that moves it brings it back down to that." |
| "Nothing you can do right now; below is what has to come first." | There are ways, but none is open yet |
| "You know of no way to raise it yet." | There are ways, but at bases you have not found |
| "By the game's files there is no way to raise it." | Nobody sells a bribe for them, they have no jobs, and no fight helps |

### Click to go on

The name of a base or a system opens it in [Stations](Stations.md). The name of a faction opens its page here.

## Things to know about standing

- **Your own acts move a standing no further than 0.90 and -0.90.** The story can go beyond. The first thing you then do that moves
  it brings it back to the limit. The page counts from there.
- **A bribe lifts a standing to 0.60 at most.** The worse it was, the more it costs.
- **No navy can be bribed.** Nobody sells it.
- **A bribe never stops the law's scans.** It opens bases and calms patrols. It does not make contraband legal. See
  [Black Market](Black-Market.md#whom-to-square).
- **Bar visitors come and go.** They may not be there every time. The people who always stand in a bar are.
- **Some people want to like you first.** A visitor sells a bribe only if your standing with the visitor's own faction is 0
  or better. The job board has work for you only while your standing with that faction is above -0.20.
- **While you have accepted a mission of the story**, nobody gives you another job and the ships you destroy do not count.

## How sure is this?

The page keeps a list of its own, folded, under **What these numbers rest on**. In short:

| What | How sure |
|---|---|
| Your standing | Read from your save game |
| How much one act moves a standing, and who else moves with it | From the game's files. Worked out again for eight real flights, it matched every one of 355 changes |
| -0.60 and 0.60 | What players and modders report, and what the game's own code has. Not tried out in flight for this mod |
| What a bribe costs and does | From studies of the game's code. Not confirmed in the game yet, so the page says "About" |
| How many jobs or fights it takes | Counted as if you did only that one thing. Every other act on the way changes the count |

## What it cannot know

- **What the story will do.** The story can set a standing outright, and it can close bases for a while. The page knows which are
  closed as of your last save. What comes next it does not foresee.
- **Who is in a bar right now, and what is on the job board.** The game draws both anew.
- **Anything since the last save.** See [How it works](How-It-Works.md#what-it-cannot-know).

## When the page is empty

| What it says | What to do |
|---|---|
| "No save game was found, so how the factions regard you is not known. This page fills once the game has saved." | Save the game once. On a server it stays empty |
| "Multiplayer game: the server keeps your pilot, so how the factions regard you is not known, and this page stays empty." | Nothing: see [Multiplayer](Multiplayer.md) |
| "Reading the game's rules of reputation..." | Wait a second |
| "Your save game lists no factions." | See [Troubleshooting](Troubleshooting-and-FAQ.md) |
