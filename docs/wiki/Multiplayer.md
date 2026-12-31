# Multiplayer

**Nobody has tried TradeView on a server and told how all of it goes.** One player reported that on a server the window opens and says
"No save game was found, so nothing counts as visited yet." The rest of this page was read in TradeView's code and in the game's, and tested outside the
game. If you try it, please [tell us](Installing-and-Removing.md#where-to-get-it-and-where-to-report-a-problem) what you see.

## In short

- **On a server your pilot is kept by the server.** TradeView knows pilots only from the single-player saves on your computer. It asks the server nothing and sends it nothing.
- **If you have no single-player save,** the lists are empty at first. Set `show = all` in `EXE\TradeView.ini` and start the game again: then they have every base.
- **If you have one, the window shows that pilot,** with their credits, hold, standings and places. That is not the pilot you are flying. The line at the top says so.
- **All prices and goods are those of your own game's files.** A server can have others, and can move bases and gates. TradeView cannot see that.
- **Ask first.** A server may refuse a DLL that is not the game's, or have rules against helpers like this one.

## What the line at the top says

TradeView asks the game whether it is a multiplayer game, four times a second while the window is open. By the game's code it is one from the moment you
choose Multiplayer in the main menu until you are back there.

| What it says | What it means |
|---|---|
| "Multiplayer game: the server keeps your pilot, so nothing counts as visited." | There is no single-player save, and `show = visited`. The lists are empty. Set `show = all` |
| "Multiplayer game: the server keeps your pilot, so who is flying is not known." | There is no single-player save, and `show = all`. The lists have everything |
| "Multiplayer game, but this is your single-player pilot: ..." | What the window knows of a pilot comes from your newest single-player save. Behind it stands who that is |
| "Multiplayer game, and the single-player save does not say who is flying." | The same, and the save names no pilot |
| "No save game was found, so nothing counts as visited yet." | The game has not saved yet, or it could not be asked whether this is multiplayer. Versions up to 0.6.0 always say this |

Point at the line to read more.

## Page by page

What each page shows on a server with `show = all`:

| Page | Without a single-player save | With one |
|---|---|---|
| [Trade Routes](Trade-Routes.md) | Works, at the prices in your files. Type in your own **Hold**, **Credits** and **Start in**: the hold starts at 100, and 0 credits means no limit. There is no **My ship**, no **Skip hostile bases** and no "In your hold". **Avoid locked gates** is off. Whether a base sells to you is not checked | Hold, credits and start are those of the other pilot until you type in your own. "In your hold" lists that pilot's cargo. **Skip hostile bases** goes by that pilot's enemies: switch it off if yours are others |
| [Stations](Stations.md) | Works: what a base sells and buys, and its description. Of the news and rumours only those that are there at any point of the story | Works. News and rumours are those for that pilot's point in the story. Colours, and what is out of reach, are that pilot's |
| [Items](Items.md) | Works. It says neither how far a base is nor what is out of your reach | Works. What is dimmed, and the jumps, are as for that pilot |
| [Map](Map.md) | Works, and draws a picked route. It does not know where you are, who is hostile or which gates are closed to you | Works. Your place, the colours and the closed gates are that pilot's |
| [Reputation](Reputation.md) | Empty: the server keeps your standings | That pilot's standings, not yours |
| [Black Market](Black-Market.md) | Works, for a hold of 100 and any amount of money. It does not know who is hostile to you | Works, for that pilot's hold, credits and standings |
| [The Ship's Log](The-Ships-Log.md) | Empty: it is made from saves | That pilot's log. What you do on the server never gets into it |
| [Market](Market.md) | Empty: it goes by saves | The living market of that pilot. It has nothing to do with the server |

With `show = visited` the first four and Black Market are empty without a save. With one they list only where that pilot has been.

**Set waypoints** on the Map is grey: "Only in a single-player game."

**`economy = on` sets no prices.** It works in single player only. Prices that were set before are put back as soon as you choose Multiplayer.

**The [module pack](Modules.md):** without a single-player save every page is open. With one, the computer aboard *that* pilot's ship decides which are open. Set
`modules = all` to have them all.

**The [ship's memory](The-Ships-Memory.md)** keeps single-player saves only. Nothing of a server gets into it.

**What was picked before the game was left** comes back for the pilot who picked it. Without any save, that is what was picked without one.

## If you want to try it

1. Ask the people who run the server whether they allow it.
2. Close the game, set `show = all` in `EXE\TradeView.ini`, and start it again.
3. Join, press F11 and read the line at the top. It should begin with "Multiplayer game".
4. In Trade Routes, type in your hold and credits and choose where you are under **Start in**.
5. Dock at a base and compare a few prices with those in Stations. Where they differ, the server has its own.

Then please report it, with the name of the server, what the line at the top said, and the [log file](Troubleshooting-and-FAQ.md#the-log-file). Look through the log
first: it names the folder of your saves, which usually contains your Windows user name.
