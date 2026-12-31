# Installing and removing

TradeView is one file, `TradeView.dll`, and one line in a file of the game that lists the plugins to
load. A *plugin* here is a DLL that the game loads when it starts. Freelancer: HD Edition loads several
of its own in the same way.

## What you need

- **Freelancer: HD Edition**, installed and working. The original game without HD Edition, and other
  mods, have not been tried.
- **TradeView.** Download the latest release from ModDB or from the project's page on GitHub, and unpack it. It holds one folder,
  `TradeView-` and the version. That folder can be anywhere, but not in the game. You can also build TradeView from the source: see
  [For modders and developers](For-Modders-and-Developers.md#building).

## Where to get it, and where to report a problem

| Where | What is there |
|---|---|
| **ModDB**: <https://www.moddb.com/mods/tradeview-ships-computer> | The latest release. Problems and questions can go into the comments |
| **GitHub**: <https://github.com/zajinx/freelancer-tradeview> | The source, all releases, and the list of problems (Issues) |

Please take TradeView from nowhere else. The page you download it from should give the SHA-256 of the archive, a number that belongs to
this one file. `Get-FileHash <the archive>` in PowerShell shows the number of the file you have. The two have to be the same.

Before you report a problem, look at [Troubleshooting and FAQ](Troubleshooting-and-FAQ.md), and keep the
[log file](Troubleshooting-and-FAQ.md#the-log-file). Look through it before you give it to anybody: it usually contains your Windows
user name.

Below, `<your Freelancer folder>` is the folder that holds the folders `EXE` and `DATA`.

## With a double click

*New in version 0.6.2. The archives before it have no such file: with one of those, [type the line](#with-the-script).*

1. Close the game.
2. Double-click `Install TradeView.bat` in the TradeView folder, the one that holds `README.txt`. Windows may warn you of a file that was
   downloaded. Run it only if you trust where you got it from.
3. Give it your Freelancer folder: paste its name, or drag the folder into the window, and press Enter.

It starts the script below, which asks the same question and does the same.

## With the script

Close the game. Open PowerShell in the TradeView folder, the one that holds `README.txt`: type `powershell` into the address bar of
Windows Explorer there and press Enter. Then type this, all on one line and with the first word, `powershell`, too:

```powershell
powershell -ExecutionPolicy Bypass -File .\scripts\install.ps1 -GameDir "<your Freelancer folder>"
```

- **Leave out a `\` at the end of the folder's name.** Otherwise the script cannot read the name.
- **Why "Bypass"?** Windows does not run scripts that were downloaded unless it is told to. Without it you are told that "running scripts
  is disabled on this system" or that the file "is not digitally signed". This allows this one script, this once. It changes no setting of
  Windows.
- **The line is the same in the Command Prompt** (`cmd`). The quotes have to be double ones, `"`, there.

If the script stops with a message, see [The script stops](Troubleshooting-and-FAQ.md#the-script-stops).

The script asks whether to show only the bases you have visited or everything. Press Enter for
"visited". You can also say it in the command, and then nothing is asked: put `-Show visited` or `-Show all` behind it.

What the script does:

1. It checks that the folder is an install, and stops if the game is running from it. It works out everything it is going to write
   before it writes anything.
2. It copies `TradeView.dll` to `EXE\`.
3. It copies `TradeView.ini` to `EXE\`. If you have one already, yours stays, with your settings.
4. It copies `EXE\dacom.ini` to `EXE\dacom.ini.bak`. A backup that is already there is kept.
5. It adds the line `TradeView.dll` to `EXE\dacom.ini`, after the last plugin listed there.

It changes no other file. If a step fails, for example because another program has a file open, the script puts back what it had
changed before and says "Nothing was changed.", and what to do if it can tell. If something could not be put back, it names the file:
"This could not be put back as it was: ..."

### If the game is under Program Files

In `C:\Program Files` and `C:\Program Files (x86)` only an administrator may write. The script then stops and says: "Nothing was
changed. Writing to ...\EXE needs administrator rights." Right-click `Install TradeView.bat` and choose "Run as administrator". Paste the
name of your Freelancer folder there: Windows does not let you drag a folder into such a window. With the line it goes so:

1. Look for Windows PowerShell in the Start menu, right-click it and choose "Run as administrator".
2. Go to the folder you unpacked: `cd "<the TradeView folder>"`.
3. Type the line from above again.

Removing it needs the same. By hand, Windows Explorer asks for permission when you copy the two files, but an editor that was opened
as usual cannot save `dacom.ini` there: open the editor as administrator too.

## By hand

1. Close the game.
2. Make a copy of `EXE\dacom.ini`.
3. Copy `TradeView.dll` and `TradeView.ini` from TradeView's folder `dist` into the game's folder `EXE`.
4. Open `EXE\dacom.ini` in a text editor and find the section `[Libraries]`. Put this on a line of its
   own after the last DLL named in that section:

   ```ini
   TradeView.dll
   ```

   Lines that begin with `;` are switched off. If the section ends with a line that begins with
   `@include`, put yours before it.

## Did it work?

Start the game and press **F11**. If the window does not open, see
[Troubleshooting and FAQ](Troubleshooting-and-FAQ.md#the-window-does-not-open).

## Updating

Close the game and run the script again. It replaces the DLL and keeps your settings. Settings that
are new in this version are added at the end of your `TradeView.ini`, each with its explanation.
Nothing you have set is changed. If you have marked `TradeView.ini` as read-only and something has to be added, the script stops and
says so.

If your `TradeView.ini` had lost its line `[TradeView]`, none of its settings counted. The script then puts that line at the end, with
every setting as it ships, and tells you. Put what you had set below it.

By hand: replace `EXE\TradeView.dll`. Settings that are missing from your `TradeView.ini` have their
default.

Which version you have stands in the window's title bar, beside the title. It is also in the first line of the
[log file](Troubleshooting-and-FAQ.md#the-log-file), and in the properties of `EXE\TradeView.dll`, under "Details".

If something else replaces `dacom.ini` later, for example a reinstall of HD Edition, the line for
TradeView is gone. Run the script again.

## Removing it

Close the game, double-click `Remove TradeView.bat` and give it your Freelancer folder. Or type the same line with `-Uninstall` behind it:

```powershell
powershell -ExecutionPolicy Bypass -File .\scripts\install.ps1 -GameDir "<your Freelancer folder>" -Uninstall
```

This removes the line from `dacom.ini`, every one if it is there more than once, and deletes `TradeView.dll` and `TradeView.ini`, so
**your settings go too**. By hand it is the same: remove the line, delete the two files. Do both. What happens when only the DLL is gone
is [here](How-It-Works.md#why-it-is-safe-to-take-out).

Two things stay behind, and you can delete both:

- `EXE\dacom.ini.bak`, the backup. It may be older than TradeView or come from another mod, so look at it
  before you use it.
- The folder `%LOCALAPPDATA%\TradeView`. It holds the log file and `computer.db`, the
  [ship's memory](The-Ships-Memory.md), from which the log of your career is made. Keep it if you may install TradeView
  again. If a route is picked, a third small file, `picked-route.txt`, holds it. The script says at the end where the folder is. You can also type that name into the address bar of Windows Explorer.

Taking TradeView out is safe at any time. It leaves nothing in your save games.
