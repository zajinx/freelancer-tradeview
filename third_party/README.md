# Third-party sources

Pinned copies. Nothing here is edited. `scripts\fetch-third-party.ps1` restores Dear ImGui and the Direct3D 8 headers; SQLite is put
back by hand, see `sqlite/README.txt`.

TradeView itself is under the MIT licence (`LICENSE` in the root of the project). What is in this folder keeps its own.

| Folder | What | Version | Licence | Used for |
|---|---|---|---|---|
| `imgui/` | [Dear ImGui](https://github.com/ocornut/imgui) core, plus `backends/imgui_impl_win32.*` | v1.91.9b, commit `f5befd2d29e66809cd1110a152e375a7f1981f06` | MIT (`imgui/LICENSE.txt`) | The window. Compiled into `TradeView.dll` |
| `proggyclean/` | Only the licence of [ProggyClean](https://github.com/bluescan/proggyfonts), the font that is inside Dear ImGui's `imgui_draw.cpp` | as in Dear ImGui | MIT (`proggyclean/LICENSE.txt`) | For when no other font can be read. Compiled into `TradeView.dll` |
| `d3d8/` | `d3d8.hpp`, `d3d8types.hpp` from [crosire/d3d8to9](https://github.com/crosire/d3d8to9) | commit `255338f698c8270b537f0a91a13f795f4f988250` | BSD-2-Clause (`d3d8/LICENSE.md`) | Direct3D 8 interface declarations, which the Windows SDK no longer ships. Headers only; none of d3d8to9's code is compiled in |
| `sqlite/` | [SQLite](https://www.sqlite.org/), `sqlite3.c` and `sqlite3.h` from the amalgamation | 3.55.0, released 2026-12-07 | Public domain (<https://www.sqlite.org/copyright.html>) | The database behind `src/store`, for the ship's memory (`computer.db`). Compiled into `TradeView.dll` |

The d3d8to9 commit is the one DxWrapper v1.9.8700.25 (the build FLHDE ships) is built from, so the
plugin and the wrapper it talks to agree on every method's position.

SQLite comes from <https://www.sqlite.org/2026/sqlite-amalgamation-3550000.zip>, fetched on 2026-12-26. SHA3-256, checked
against what sqlite.org publishes:

    the zip     d1ae05ff834bde94ce8d795034d3727ea12fae09711b96703539ba580b824214
    sqlite3.c   0ec0baba5c3f7d2a1b50193495f90d4336bf218d7d10ee29af0c7dedf16d3156

Do not go below 3.54.1, which fixed a buffer overflow that only 32-bit builds had. How it is compiled, and why, is in
`sqlite/README.txt`.

The SHA-256 of every file of Dear ImGui and d3d8to9 is in `scripts\fetch-third-party.ps1`, taken on 2026-12-27 from the files as GitHub
gives them out for those two commits. `.\scripts\fetch-third-party.ps1 -Check` compares the copies here with them. Line endings do not
count: git may have changed them on the way here.

What the licences ask for when `TradeView.dll` is given to somebody:

- **Dear ImGui** and **ProggyClean** (MIT): the copyright notice and the text of the licence "in all copies or substantial portions of the
  Software". So both files go with the DLL.
- **d3d8to9** (BSD-2-Clause): "Redistributions in binary form must reproduce" the notice, the conditions and the disclaimer "in the
  documentation and/or other materials provided with the distribution". None of its code is in the DLL, only what its headers
  declare, but the file goes with it all the same.
- **The three small libraries by Sean Barrett** in Dear ImGui (`imstb_*.h`) can be had under MIT or as public domain, "whichever you
  prefer", as their last lines say. TradeView takes them as public domain, which asks for nothing. So is the piece of his `stb.h` in
  `imgui_draw.cpp`.
- **SQLite** (public domain) asks for nothing.

`scripts\make-release.ps1` puts those three files into the archive, next to TradeView's own `LICENSE`.

Dear ImGui is configured through `src/plugin/tv_imconfig.h` (assertions go to the log; the demo
window, debug tools, gamepad and IME support are compiled out), not by editing `imgui/imconfig.h`.

The Direct3D 8 renderer, `src/plugin/render/imgui_impl_dx8.cpp`, is our own. It follows the shape
of Dear ImGui's MIT-licensed `imgui_impl_dx9.cpp`, and a few lines, such as the projection matrix, are the same. Dear ImGui's
licence covers them.

Not used: MinHook or any other hooking library (see "Step 1 as built" in `docs/design.md`), and
FLUF, which is AGPL-3.0 and was read for ideas only. FLHook and the Freelancer-Decomp project were read for facts about the
game; nothing was copied from either (see `docs/references.md`). On 2026-12-27 every three code lines in a row were compared with the
sources of FLUF, FLHook, FLSharp and the plugins of HD Edition: none in common. With Freelancer-Decomp it is two plain declarations in
`src/fldata/ini_reader.h`, an entry and a section of an ini file, which look like that by nature.
