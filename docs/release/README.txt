TradeView 0.6.3
===============

A ship's computer for Freelancer: HD Edition. In the game, F11 opens a
window with trade routes for your ship, the market, news and rumours of
every base, a search for goods, a star map, your standing with every
faction, the risks of smuggling, a log of your career, and a living
market.

TradeView only reads the game's files and your saves. As it ships, it
changes nothing in the game or in a save by itself, and it never uses
the network.
Two things in the running game it can change, both in single player.
If you write  economy = on  into TradeView.ini: the prices of trade
goods, until you close the game. If you press "Set waypoints" on the
Map: the waypoints of the game's own navigation. Both were tried on a
copy of the game only. There a trader asked the prices that were set,
and the game went on from one waypoint to the next by itself.

While you type into a box of TradeView's window, those keys are kept
from the game. For that it sets a message hook in Windows, for the game
alone. It does not see what you type in other programs.

One thing it asks of Windows while the game runs: to keep 32 KB of the
game's stack, memory that every program works with, in reserve. If
TradeView ever used that memory up by mistake, its window can then be
switched off, and the game goes on. None of the game's data is changed
by it.

The author flew an earlier version for half an hour on 29 December 2026,
with the settings it ships with, and nothing went wrong. What came after
that flight was tried on 30 and 31 December on a copy of the game, in
part: "Set waypoints", four levels of the ship's computer, what is in
your hold, the pick that is kept, and typing into the boxes. New in this
version: the window can also be clicked where another mod has put a
dinput8.dll beside the game, and with  mouse = window  in the
settings. Both were tried on that copy. The two .bat files were tried on
a made-up game folder. The words about multiplayer have not been seen on
a server yet. All of it is tested outside the game too, in a stand-in
for it.

You need Freelancer: HD Edition, installed and working. The original
game without it, and other mods, have not been tried.

Multiplayer: hardly anybody has tried it. A server keeps your pilot
itself, and TradeView knows single-player saves only. So on a server
write  show = all  into TradeView.ini, or the lists are empty, and type
in your hold and credits. If you have a single-player save, the window
shows that pilot and not the one you fly. Prices are those of your own
game's files. A server may refuse an added DLL: ask first.


INSTALLING
----------

1. Close the game.

2. Unpack the whole archive. It holds one folder, TradeView-0.6.3. That
   folder can be anywhere, but not in the game.

3. Double-click  Install TradeView.bat  in that folder, the one this
   file is in.

4. It asks for your Freelancer folder, the one that holds EXE and DATA.
   Paste it, or drag the folder into the window, and press Enter.

5. It asks whether to show only the bases you have visited or
   everything. Press Enter for "visited". You can change it later.

6. Start the game and press F11.

Windows may warn you of a file that was downloaded. Run it only if you
trust where you got it from.

It copies TradeView.dll and TradeView.ini into EXE, adds one line to
EXE\dacom.ini, the game's list of plugins, and keeps a copy of that file
as EXE\dacom.ini.bak. It changes nothing else.

To update, do the same again. Your settings are kept.


THE SAME BY TYPING A LINE
-------------------------

The .bat file starts a script. You can start it yourself: open
PowerShell in the folder this file is in (type  powershell  into the
address bar of Windows Explorer and press Enter), and type this, all on
one line and with the first word too. Between the quotes goes your
Freelancer folder:

powershell -ExecutionPolicy Bypass -File .\scripts\install.ps1 -GameDir "C:\Games\Freelancer HD Edition"

"-ExecutionPolicy Bypass" is there because Windows does not run scripts
that were downloaded unless it is told to. It counts for this one line
and changes no setting of Windows. The .bat file does the same. The line
works in the Command Prompt too.


IF WINDOWS DENIES ACCESS
------------------------

If the game is in C:\Program Files or C:\Program Files (x86), only an
administrator may write there. The script then stops and says "Nothing
was changed. Writing to ...\EXE needs administrator rights".

Right-click  Install TradeView.bat  and choose "Run as administrator".
Paste the name of your Freelancer folder there: Windows does not let you
drag a folder into such a window.

If it says that a file "is in use", close the game or the program that
has it open. If a file "is read-only", take that mark off in the file's
properties. In both cases too nothing was changed.


INSTALLING BY HAND
------------------

1. Close the game.

2. Make a copy of EXE\dacom.ini.

3. Copy TradeView.dll and TradeView.ini from the folder dist into EXE.

4. Open EXE\dacom.ini in Notepad and find the section [Libraries]. After
   the last DLL named in that section, add a line of its own:

TradeView.dll

   If the section ends with a line that begins with @include, yours goes
   before it.

In C:\Program Files, start Notepad as administrator and open the file
from there. Otherwise Windows does not let you save it.


REMOVING IT
-----------

Close the game, double-click  Remove TradeView.bat  and give it your
Freelancer folder. Or type the same line with -Uninstall behind it:

powershell -ExecutionPolicy Bypass -File .\scripts\install.ps1 -GameDir "C:\Games\Freelancer HD Edition" -Uninstall

By hand: delete the line from EXE\dacom.ini, and TradeView.dll and
TradeView.ini from EXE. Do both, the line and the files. Either way your
settings go too.

Two things stay, and you may delete both:

- EXE\dacom.ini.bak, the copy made before the line was added. It may be
  older than TradeView or come from another mod, so look at it before
  you use it.
- The folder %LOCALAPPDATA%\TradeView with the log file, the route you
  have picked (picked-route.txt) and computer.db, from which the log of
  your career is made. Keep it if you may install TradeView again.

Nothing is left in your saves.


THE MODULE PACK
---------------

TradeView-modules-0.6.3 is a second archive, and an extra that nobody
needs. With it the ship's computer has to be bought in the game, as
equipment: six levels, and each adds a page. Without it every page works
from the start.


SETTINGS
--------

They are in EXE\TradeView.ini, each with a note. They are read when the
game starts.


WHEN SOMETHING GOES WRONG
-------------------------

TradeView writes a log file:

%LOCALAPPDATA%\TradeView\TradeView.log

Type  %LOCALAPPDATA%\TradeView  into the address bar of Windows Explorer
to get there. The game replaces the file at every start, so copy it
before you start the game again.

- No window, and no new log: the game did not load the DLL. Look whether
  EXE\dacom.ini has the line and TradeView.dll is still in EXE.
- The DLL is gone, or Windows does not let it run: an antivirus or
  Windows itself may object to a new, unsigned DLL that attaches itself
  to a game. Do not work around that. Allow the file only if you trust
  where you got it from.
- The lists are empty: the line at the top of the window says why. Save
  the game once.

BEFORE YOU GIVE THE LOG TO ANYBODY, look through it. It names the
folders of the game and of your saves, which usually contain your
Windows user name, and your pilot's name and credits. Put something else
in the place of what you do not want to show. Do not add computer.db or
your saves: they hold your whole career.


WHERE TO REPORT A PROBLEM, AND WHERE TO READ MORE
-------------------------------------------------

ModDB:  https://www.moddb.com/mods/tradeview-ships-computer
GitHub: https://github.com/zajinx/freelancer-tradeview

A page for everything in the window, and the source, are on GitHub.


HOW IT WAS MADE
---------------

TradeView is written and reviewed by AI: Anthropic's Claude models,
working as agents. ZaJinx directs them, decides what TradeView does, and
flies it in the game.


LICENCE
-------

TradeView is made by ZaJinx and released under the MIT licence: see the
file LICENSE.

It contains work by others:

- Dear ImGui, by Omar Cornut. MIT licence:
  third_party\imgui\LICENSE.txt
- The font ProggyClean, by Tristan Grimmer. MIT licence:
  third_party\proggyclean\LICENSE.txt
- Declarations of Direct3D 8 from d3d8to9, by Patrick Mours. BSD
  2-Clause licence: third_party\d3d8\LICENSE.md
- SQLite. Public domain: third_party\sqlite\README.txt

Freelancer and Freelancer: HD Edition are the work of other people.
TradeView contains none of their files.
