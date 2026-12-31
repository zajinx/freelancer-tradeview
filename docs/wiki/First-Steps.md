# First steps

## Opening and closing

| Key | What it does |
|---|---|
| **F11** | Opens the window, and closes it again |
| **Esc** | Closes it |
| The cross at the top right | Closes it |

F11 can be changed in the [settings](Settings.md).

**The game does not stop while the window is open.** Your ship keeps flying and others keep shooting.
Open it when docked, or somewhere quiet.

While the window is open, the mouse belongs to it. The window brings its own pointer. When you close it, the game has the mouse back.

**The keyboard belongs to it while you type into a box.** The game then hears nothing of the keys you press, except those with Alt, and F11. When no box has the keyboard, the game's keys do what they always
do, also with the window open: Backspace folds the panels, and letters drop a mine or use a nanobot. Click into a box before you type. Enter leaves it, and so does a click beside it.

You can move the window by its title bar and make it larger or smaller at its edges. It has a smallest size, at which the pictures of
all tabs still fit. It goes back to the middle when the screen size changes, and when the game is started again.

The pages are laid out for screens of Full HD (1920 x 1080) and larger. On a small one, such as 800 x 600, nothing fails and everything
stays within reach, but not everything has room: some columns are left out, and some pages have to be scrolled.

## The pages

The window is called **NEURAL NET : SHIP'S COMPUTER**. Behind that stands which version of TradeView it is. Its tabs are its pages:

| Tab | What it is for |
|---|---|
| [Trade Routes](Trade-Routes.md) | What to buy where, and where to sell it |
| [Stations](Stations.md) | One base: its market, its story, what people there say |
| [Items](Items.md) | Find a good, and who trades it |
| [Map](Map.md) | Where you are, and the way of the route or the smuggling run you picked |
| [Reputation](Reputation.md) | How the factions regard you, and how to improve it |
| [Black Market](Black-Market.md) | Contraband, and how closely the ways are watched |
| [Log](The-Ships-Log.md) | What happened in your career, and where the credits came from |
| [Market](Market.md) | What goods would cost in a living market |

A small padlock on a tab means that the game has the [module pack](Modules.md), and your ship's computer is of a level without that page.

Each tab has a small picture. If the window is too narrow for all the names, the tabs show their pictures only, and the name of
the open page stands to the right of them, if there is room. Point at a tab to read its name.

The pages lead to each other. A name with a faint line under it can be clicked: a base, a system, a good or a faction, and
the page about it opens. In a list you pick from, the whole row can be clicked, and the names have no line.

## The line at the top

![The top of the window: the pilot's line and the tabs](images/header.png)
<!-- PICTURE: images/header.png: the top of the window only: title bar, the one line with the pilot on the left and "... bases in ... systems · save ..." on the right, the eight tabs with icons and names; made-up pilot, show = visited -->

*From a test run with a made-up pilot.*

**On the left is you:** your name, level, credits, ship, the size of its hold, and the base where you are
docked or the system you are in.

**On the right is what the lists are limited to**, and the time of the save that comes from: "42 bases in 12 systems · save 17:26".
If that save is not from today, the day stands before the time: "save 14 Dec 17:26". Where there is little room, because the window is
narrow or your own line is long, it gets shorter: first the systems go, then the bases, and last the time of the save. With `show = all` it
says "every base and system".

Both come from the game's newest save. They do not change while you fly. They change after the game has
saved the next time. Point at the line to see more about it, also what had no room.

## "Only where you have been"

At first the window lists only what you have found yourself:

- **a base** if you have landed on it;
- **a system** if you have flown into it, or landed on a base in it;
- **a jump gate** if you know the systems at both ends;
- **a jump hole** if you know both systems and have flown through the hole. A hole you have only seen does not
  count: the list in the save that TradeView goes by holds the ones you have used.

So a new base turns up after you have landed on it *and* the game has saved. The game saves by itself when you take off from the base
again, or when you end the game while you are docked there. By its code it does not save when you land.

If the line says "No save game was found, so nothing counts as visited yet.", the lists are empty. Save the
game once and look again. On a server that does not help, as the server keeps your pilot: [show everything](#showing-everything) there. See
[Multiplayer](Multiplayer.md).

### Showing everything

To see every base and system in the game:

1. Close the game.
2. Open `EXE\TradeView.ini` in a text editor.
3. Change `show = visited` to `show = all`.
4. Start the game.

This tells you about places the game has not shown you yet. Among them are 31 bases where no ship of yours can land, such as the Asteroid
Miners. Items and Stations say so, and no route goes there. See
[Where you can land](How-It-Works.md#where-you-can-land).

## Colours

| Colour | Meaning |
|---|---|
| Green | A base or faction that is friendly to you |
| Red | One that is hostile to you, or a limit you do not meet |
| Amber | Look here first: a warning |
| Yellow | What you have picked, and what belongs to you |
| Dimmed | Out of your reach, or not important |

*Hostile*, *neutral* and *friendly* are worked out from your **standing**: how much a faction likes you, as
a number from -1 to 1. At -0.60 or below it is called hostile, at 0.60 or above friendly. Players and
modders have long given these two figures, and both are in the game's own code. They have not been tried out in
flight for this mod.

## A first trade run

1. Dock somewhere and save the game.
2. Press F11. [Trade Routes](Trade-Routes.md) already has your hold, your credits and your system.
3. Click a route. The strip below says what to buy, where to sell it and which way to fly.
4. Press **Show on map** to see the way.
5. Fly it, and sell the load. Once the game has saved, the [Log](The-Ships-Log.md) says what the trip brought.
