TradeView modules 0.6.3
=======================

An extra for TradeView, the ship's computer for Freelancer: HD Edition.
With it the computer has to be bought. Equipment dealers sell it in six
levels, called the modules here. Each level adds a page and has all that
the lower ones have:

  Ship's Computer Mk1   Log             500 credits
  Ship's Computer Mk2   Trade Routes  1,150
  Ship's Computer Mk3   Map           1,845
  Ship's Computer Mk4   Reputation    3,054
  Ship's Computer Mk5   Black Market  4,916
  Ship's Computer Mk6   Market        7,475

Stations and Items need no module.

The four capitals and the seven freeports sell all six. A new pilot finds
them on Planet Manhattan. You may skip levels.

The highest level aboard your ship counts, fitted or in the hold. So one
is enough, and the old one can be sold when you have a better one. Dealers
pay 30 % for what is brought back: one level after the other, with the old
one sold each time, costs 500, then 1,000, 1,500, 2,500, 4,000 and 6,000
credits, 15,500 in all. The Mk6 bought at once costs 7,475, and whoever
saves up for it has no page until then.

The dealer takes nothing in exchange. When you buy a better one, you pay
the full price, the new one goes into the hold, and the old one stays
fitted. The new one works in the hold just as well. Sell the old one
yourself.

You do not need this pack. Without it every page works from the start.
With it you need TradeView 0.6.3, which is a download of its own: the
modules alone do nothing.

On 30 December 2026 this pack was tried on a copy of the game. The dealer
on Planet Manhattan had all six levels. The Mk1 and the Mk2 were bought
and worked, one fitted and one in the hold. Remove modules.bat took both
out of the save again, and the save could be loaded. On 31 December the
Mk3 and the Mk6 were bought there, and worked. Nobody has flown with a
computer beside HD-Diversity's armor yet. Make a copy of your save folder
before you try it.


INSTALLING
----------

1. Close the game.
2. Unpack the whole archive. It holds one folder, TradeView-modules-0.6.3.
   That folder can be anywhere, but not in the game. Keep it: you need it
   to take the modules out again.
3. Run  Install modules.bat  and give it your Freelancer folder, the one
   that holds EXE and DATA.

Windows may warn you of a file that was downloaded. Run it only if you
trust where you got it from. If the game is in C:\Program Files, run it
as administrator. If Windows asks for the password of another account for
that, the script looks into the Documents folder of that account: when you
remove the pack, give it your save folder yourself (see REMOVING).

It copies four files of its own into the game and adds four lines to
EXE\freelancer.ini, the game's list of files. It changes no other file and
no save. A copy of freelancer.ini as it was goes to
_TradeView-modules_backup in the game's folder.


OTHER MODS
----------

After you have installed or removed another mod, HD-Diversity for one,
and before you start the game, run one of the two once more:

  Install modules.bat    if you want to have the modules
  Remove modules.bat     if you do not

Another mod can change the number the game finds the modules' names by.
And when it is removed it can put back an old list of files: one without
the modules although your saves have them, or one that still names them
although you have taken them out. The modules then have wrong names, or a
save may not load. Both .bat files look for this and put it right. Where
everything is in order, Install modules.bat changes nothing.

If you want to remove two mods, begin with the one you installed last. If
you have done it the other way round, run  Remove modules.bat  once more
at the end.


REMOVING
--------

1. If you want some of the money back, sell the modules in the game first,
   and save. The script takes them out without payment.
2. Close the game.
3. Run  Remove modules.bat.  Its question names the folder it takes for
   your save folder, how many saves are in it, and the date of the newest.
   Look at them before you answer y. Do not play while the question
   stands: if a save has changed by the time you answer, it names that
   save, changes nothing, and has to be run again.

If you have a second Freelancer on this computer, a copy of the game for
one, both use the same save folder, unless  save_in_directory = true  is
set in EXE\flplusplus.ini of one of them. The modules then go out of the
saves of both.

It takes the modules out of your saves first, then out of the game. Only
single-player saves are looked at. Everything that could refuse is tried
before anything is changed, and each save it changes is copied before, to

   _TradeView-modules_backup\saves_(date and time)

in the game's folder. To go back, run  Install modules.bat  and copy those
files into your save folder. THAT OVERWRITES WHAT YOU HAVE PLAYED SINCE:
the copies have the names of your saves, and they are as old as the day you
removed the modules. If you have played on, copy your save folder to
another place first.

If it finds no saves it stops and asks you where they are. If it has found
the wrong folder, answer n, open a command prompt in this folder, and
write, with your own folder:

   "Remove modules.bat" -SaveDir "D:\where my saves are"

The same line cleans saves that you keep anywhere else. It never looks at
those by itself.

If a save names a module in a way that the script does not know, it changes
nothing, and shows you the save and the line. Leave the modules in the game
then, and report that line.

If it stops halfway it says what is done and what is not. Put right what
it names and run it again: it does the rest.

TVModules.dll can stay behind. The game finds a mod's texts by the place
of its DLL in the list, so if another mod has put its DLL behind ours,
taking ours out would give that mod wrong names. The script tells you when
that is so. The DLL holds a few names and is not used any more. When the
other mod is gone, run  Remove modules.bat  again and it goes too.

Do not delete the four files by hand: a save with a module aboard may then
not load.


ALL PAGES WITHOUT BUYING ANYTHING
---------------------------------

With the pack installed, write  modules = all  into EXE\TradeView.ini.
Without the pack nothing needs to be set.


HOW IT WAS MADE, AND THE LICENCE
--------------------------------

TradeView and this pack are written and reviewed by AI: Anthropic's
Claude models, working as agents. ZaJinx directs them, decides what
TradeView does, and flies it in the game.

They are made by ZaJinx and released under the MIT licence: see the file
LICENSE. The source of the pack, and the script that makes it, are in the
folder "pack" of TradeView's source. TVModules.dll holds the names and
descriptions of the modules and no program code.

Where to report a problem is in the README.txt of TradeView.

Freelancer and Freelancer: HD Edition are the work of other people. The
pack contains none of their files. It names a few pictures that are in
the game already.
