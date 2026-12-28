# Settings

The settings are in `TradeView.ini`, next to `TradeView.dll` in the game's `EXE` folder. Open it in a text
editor. **Changes count from the next time the game starts.**

All lines belong in the section `[TradeView]`. A line that begins with `;` is a note, and a note may follow behind any value, after a
`;`. If a line is missing, the default is used. If the whole file is missing, every setting has its default.

**A value that makes no sense** counts as the default too, and the [log file](Troubleshooting-and-FAQ.md#the-log-file) names it, for
example so: `settings: not understood, and left as they ship: sounds = hush`. That goes for every line on this page. Numbers have a point
and not a comma: `1.5` is one and a half, `1,5` makes no sense.

`sounds`, `remember`, `diagnostics` and `diagnostics_tab` are on or off. `on`, `yes`, `true` and `1` all mean on, and `off`, `no`,
`false` and `0` mean off. Capital letters make no difference.

## What you may want to change

| Line | Default | Values |
|---|---|---|
| `show` | `visited` | `visited`: only the bases you have landed on. `all`: every base in the game. See [First steps](First-Steps.md#only-where-you-have-been) |
| `hotkey` | `122` | The key that opens and closes the window, as a Windows key number up to 255. 122 is F11, 123 is F12. The buttons of the mouse (1 to 6) and Esc (27) cannot be used. Esc always closes the window |
| `ui_scale` | `0` | Size of text and controls. 0 takes it from the height of the screen. Otherwise a number from 1 to 3, where 1 is the size for a screen 1080 pixels high |
| `font` | `game` | `game`: Agency FB, the font of the game's own screens. `system`: Segoe UI from Windows |
| `fade_ms` | `120` | How long the window takes to fade in, in thousandths of a second, up to 2000. 0 is no fade. It always closes at once |
| `sounds` | `game` | `game`: the game's own interface sounds. `off`: silent |
| `sound_volume` | `1.0` | Louder or quieter than the game's setting for interface sounds, from 0 to 4. 0.5 is half |
| `remember` | `on` | `on`: every save the game makes is remembered for the [log](The-Ships-Log.md) and the charts, also after the game has written over it. `off`: nothing is remembered. See [The Ship's Memory](The-Ships-Memory.md) |
| `mouse_speed` | `1.0` | How fast the pointer moves in the window, from 0.1 to 10 |

### Some key numbers

| Key | Number |
|---|---|
| F1 to F12 | 112 to 123 |
| Insert | 45 |
| Home | 36 (ReShade's own menu often uses it) |
| Pause | 19 |

Choose a key that the game does not use. In HD Edition F11 and F12 are free. F9 is not.

## When something is wrong

| Line | Default | Values |
|---|---|---|
| `mouse` | `auto` | Where the window gets the mouse from. `auto`: the game's own mouse, and if that fails, Windows' messages. `dinput`: only the game's own mouse. `window`: only Windows' messages; the game then keeps receiving the mouse while the window is open |
| `log_level` | `1` | Meant for how much goes into the [log file](Troubleshooting-and-FAQ.md#the-log-file): 1 is normal, 2 is for more. In this version 0, 1 and 2 write the same |
| `diagnostics` | `1` | `1`: extra measurements in the log. `0`: none |
| `diagnostics_tab` | `0` | `1`: a tab named Diagnostics with those measurements and a few test controls |

## Not in the file

| Line | What it does |
|---|---|
| `live = probe` | An experiment for the developers. Once a second it writes the pilot's state to the log, through functions of the game that, by all that is known of them, only read. It has not been run in the real game. No other word switches it on. Leave it out unless you are asked to try it |

There are also lines whose names begin with `test_`. They are for the tests of TradeView itself: they make it read other folders, wait,
play its sounds silently, or fail on purpose. None of them changes the game or a save. They are explained in
[For modders and developers](For-Modders-and-Developers.md#settings-for-the-tests).

## What the window forgets

What you choose in the window itself is kept until you close the game, not longer: the boxes in Trade Routes and
in the Log, the place and size of the window, the picked route, the picked run and faction.

What it does keep is the memory of your saves, if `remember` is on. That is not a setting but a file of its own.
