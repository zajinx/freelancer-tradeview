# The Ship's Memory

The game writes over its own saves. The automatic save is one file that is written again and again, and with each new one the
one before is gone. The ship's memory keeps what each of them said, so that [the ship's log](The-Ships-Log.md) and the charts of
[Reputation](Reputation.md) can look back over your whole career.

It works by itself. There is no page for it in the window.

## What it does

TradeView looks at your save folder every two seconds while the game runs, also with the window closed. When there is a new
save, it reads it and notes down what it says: place, credits, ship, cargo, standings, everything the log needs. It never
writes to the save itself.

The first time, it takes in all the saves that are in the folder. What the game had written over before TradeView was
installed is lost: the log begins with the oldest save there is.

## Where it is

The memory is one file, a small database, next to the [log file](Troubleshooting-and-FAQ.md#the-log-file):

```
%LOCALAPPDATA%\TradeView\computer.db
```

Type `%LOCALAPPDATA%\TradeView` into the address bar of Windows Explorer to open the folder. While the game runs you may see
`computer.db-wal` and `computer.db-shm` beside it. They belong to it. Leave them alone.

**It stays small.** It keeps what changes from one save to the next, and every eighth save whole, so that damage to one save does
not reach far. In tests 30 real saves took 64 KB, and a made-up career of 5,000 saves about 17 MB.

**One file for every install.** If you have Freelancer more than once on this computer, with TradeView in each, they share this file.
It remembers which save folder a save came from. The log shows the career that belongs to the folder of the game you have started, and
ends with the newest save in that folder. If you began a game in each install, the log of one can begin with a save of the other: see
[Which saves it uses](The-Ships-Log.md#which-saves-it-uses).

## Switching it off

1. Close the game.
2. Open `EXE\TradeView.ini` in a text editor.
3. Change `remember = on` to `remember = off`.
4. Start the game.

The memory is then neither read nor written. The log and the charts show only what is in your save folder at the moment, and there is no
[living market](Market.md): the page Market says so, and with `economy = on` the game charges its own prices. The
file stays where it is. Switch the setting on again and it goes on from there; the saves written over in the meantime are
missing.

## Starting over

Close the game and delete `computer.db`, together with the two files beside it if they are there. At the next start a new one is
made from the saves in your folder.

**What you lose:** every save that is no longer in the folder, and with it the flights that only those saves could tell of. On the page
[Market](Market.md) other shortages and gluts may go on from then on. Your save games and the game itself are not touched.

There is no way to delete one career only. Careers you no longer play stay in the memory, but the log shows only the one you are
playing.

## Backups, and another computer

Copy `computer.db` while the game is closed. To put it back, or to take it to another computer, copy it into the same folder there
while the game is closed.

A backup is worth it if the log matters to you. There is no second copy.

## Privacy

The file holds what your save games say: your pilot's name, where you have been, your credits, your ship. It also holds the name of
each save's file, when it was written, and a number that stands for the save folder. The path of the folder itself, which often has
your Windows user name in it, is not in the file. It is not encrypted. The save games of HD Edition are not either.

It stays on your computer. TradeView does not use the network. If you give the file to somebody, for example to report a problem,
they can read all of this.

## Removing TradeView

Taking TradeView out **leaves the memory where it is**, so that nothing is lost if you install it again. If you want it gone, delete
the folder `%LOCALAPPDATA%\TradeView`. See [Installing and removing](Installing-and-Removing.md#removing-it).

## When something is wrong with it

The game and the rest of the window do not depend on the memory. If it cannot be used, the log is made from your save folder, and at the
bottom of the page [Log](The-Ships-Log.md) stands **"The ship's memory is not in use."** Point at these words to read which of three things
it is:

| What it says | Meaning |
|---|---|
| "... was made by a newer version of TradeView. This version leaves it alone and remembers nothing." | You had a newer version installed. Install that again, and the memory is used again |
| "... cannot be used just now. It is tried again from time to time; the log file says why." | For example, another program has the file open, or the disk is full |
| "... failed and is left alone until the game is started again; the log file says why." | Something went wrong in TradeView |

If you have switched the memory off yourself, nothing is said. The log file has the details:

| In the log file | Meaning |
|---|---|
| `data: memory: 12 saves are remembered in computer.db, 1 of them new` | All is well |
| `data: memory: switched off (remember = off)` | You have switched it off |
| `the history is made of the save folder alone` | The memory could not be used. The words before it say why. TradeView tries again every 30 seconds, but not after a fault of its own |
| `but a part of it cannot be read just now` | The disk or another program did not let TradeView read the whole file. It is not taken for damaged: it stays, and is tried again |
| `the file stays where it is: nothing is wrong with it` | TradeView could not use the file, and the mistake is its own. Nothing is done to the file. Please [report it](Installing-and-Removing.md#where-to-get-it-and-where-to-report-a-problem) |
| `computer.db.damaged-` and a date | The file could not be used, and a new one was begun. See below |
| `computer.db can be used again` | It works again |
| `it is not remembered` | One save could not be read. The others are not affected |
| `of the remembered saves cannot be read back and are left out` | Some saves in the file are damaged. The log does without them and counts them at the bottom of its page. If such a save is still in your folder, it is taken in again |
| `were given their place anew` | The file had some saves in an order that cannot be. It was worked out again |
| `there was a fault while computer.db was in use` | Something went wrong in TradeView. The memory is left alone until you start the game again. What it had stored before is not affected |
| `data: the reading thread ends` | Something went wrong in TradeView, and it could not be put in order. The window keeps what it knew, but reads and remembers nothing more until you start the game again |

**A file that cannot be used,** because it is damaged or what is in it does not fit, is not deleted. It is renamed to
`computer.db.damaged-` with the date behind it, and a new one is started from the saves in your folder. The saves that the game has
written over are then only in the renamed file. If another program has the file open, it stays where it is, and the log file says so.

**A file made by a newer version** of TradeView is left as it is and not used. This version then remembers nothing, and the page Log says
"The ship's memory is not in use." If you want to stay with the older version, move `computer.db` to another folder while the game is
closed. A new one is then made from the saves in your folder.

## What it cannot do

- Bring back a save. It keeps what the log needs, not the save itself. Back up your saves separately.
- Catch every save. If the game writes over a save within about three seconds, the first one may be missed.
- Tell what happened between two saves that the game never made. See [What it cannot know](The-Ships-Log.md#what-it-cannot-know).
