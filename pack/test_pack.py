"""Tests of the generator and of the player's script, on made-up installs under build\\test-results.

    python pack\\test_pack.py                       the made-up install only
    python pack\\test_pack.py --game "<install>"    also: the pack in the tree is what that install gives

What the pack looks like to the plugin, and that the script looks for the saves where the plugin does, is
tested by tests\\test_pack.cpp. No test may come near the player's own saves: see Case.script.
"""
import ctypes
import filecmp
import os
import re
import shutil
import stat
import subprocess
import sys
import tempfile
import time
import unittest

sys.dont_write_bytecode = True
HERE = os.path.dirname(os.path.abspath(__file__))
sys.path.insert(0, HERE)
import make_pack as mp  # noqa: E402

MINI = os.path.join(HERE, "..", "tests", "fixtures", "mini")
PACK = os.path.join(HERE, "TradeView-modules")
WORK = os.path.normpath(os.path.join(HERE, "..", "build", "test-results", "pack-scripts"))
KEPT = "_TradeView-modules_backup"
EVERYONE = "*S-1-1-0"
GAME = None
SMALL = [m[:4] + ((["bb01_01_base"] if m[1] == "Black Market" else ["aa01_01_base"]),) + m[5:] for m in mp.MODULES]
# The six separate modules this pack had before there was one computer. They were tried on a copy of the game, and saves name them.
BEFORE = {"tv_module_log": 2186300868, "tv_module_trade": 2554131846, "tv_module_nav": 2877967621, "tv_module_rep": 2602233157,
          "tv_module_smuggle": 2251829317, "tv_module_market": 2555701184}


def read(path):
    with open(path, "rb") as f:
        return f.read()


def write(path, data):
    os.makedirs(os.path.dirname(path), exist_ok=True)
    with open(path, "wb") as f:
        f.write(data)


def tree(folder):
    return {os.path.relpath(os.path.join(d, n), folder): read(os.path.join(d, n)) for d, _, names in os.walk(folder) for n in names}


class Case(unittest.TestCase):
    def setUp(self):
        os.makedirs(WORK, exist_ok=True)
        self.work = tempfile.mkdtemp(prefix="t", dir=WORK)
        self.addCleanup(self.clean)
        self.game = os.path.join(self.work, "a game, with spaces")
        shutil.copytree(MINI, self.game)
        write(os.path.join(self.game, "EXE", "Freelancer.exe"), b"")
        for icon in {m[7] for m in mp.MODULES}:
            write(os.path.join(self.game, "DATA", *(mp.ICONS + icon + ".3db").split("\\")), b"")
        write(os.path.join(self.game, "DATA", *mp.CRATE.split("\\")), b"")
        self.list = os.path.join(self.game, "EXE", "freelancer.ini")
        self.saves = os.path.join(self.work, "saves")
        os.makedirs(self.saves)

    def clean(self):
        for d, _, names in os.walk(self.work):
            for n in names:
                os.chmod(os.path.join(d, n), stat.S_IWRITE)
        shutil.rmtree(self.work)

    def start(self, folder, name="Freelancer.exe"):
        """Runs a program of that name out of that game's folder until the test ends, or until what this gives back is called."""
        exe = os.path.join(folder, "EXE", name)
        os.makedirs(os.path.dirname(exe), exist_ok=True)
        shutil.copyfile(os.path.join(os.environ["SystemRoot"], "System32", "waitfor.exe"), exe)
        program = subprocess.Popen([exe, "/t", "300", "TradeViewPack%s" % os.path.basename(self.work).replace("_", "")], stdout=subprocess.DEVNULL, stderr=subprocess.DEVNULL)

        def end():
            program.kill()
            program.wait()
        self.addCleanup(end)
        return end

    def make(self, out="pack", modules=None, kind=None):
        out = os.path.join(self.work, out)
        mp.make(self.game, out, modules or SMALL, kind, say=lambda text: None)
        return out

    def refused(self, *words, **how):
        with self.assertRaises(mp.PackError) as caught:
            self.make(**how)
        for word in words:
            self.assertIn(word, str(caught.exception))

    def script(self, mode, code=0, pack=None, saves=True, more=(), answers=None, bat=False):
        """Runs the script and gives back what it said. saves=False: it has to find them by itself. answers: what is typed; else -Yes."""
        folder = pack or self.pack
        command = [os.path.join(folder, mode.capitalize() + " modules.bat")] if bat else [
            "powershell.exe", "-NoProfile", "-ExecutionPolicy", "Bypass", "-File", os.path.join(folder, "setup", "modules.ps1"), "-Mode", mode]
        if answers is None:
            command += ["-Yes", "-GameDir", self.game]
        elif not bat:
            command += ["-GameDir", self.game]
        if saves:
            command += ["-SaveDir", self.saves]
        else:
            # Without this it would go by Windows' own Documents folder, where the player's saves are.
            self.assertIn(b"[string]$Documents", read(os.path.join(folder, "setup", "modules.ps1")), "the script cannot be kept away from the real saves")
            self.assertIn("-Documents", more)
        done = subprocess.run(command + list(more), capture_output=True, text=True, errors="replace", env=dict(os.environ, TV_NOPAUSE="1"),
                              input="".join(a + "\n" for a in answers or []))
        self.said = done.stdout + done.stderr
        self.assertEqual(done.returncode, code, self.said)
        return self.said


class Generator(Case):
    def test_two_runs_give_the_same_bytes_and_the_install_is_not_touched(self):
        before = tree(self.game)
        first, second = tree(self.make("one")), tree(self.make("two"))
        self.assertEqual(first, second)
        self.assertEqual(len(first), 10)
        self.assertEqual(tree(self.game), before)

    def test_what_would_only_show_in_the_game_is_refused(self):
        def changed(at, value):
            return [SMALL[0][:at] + (value,) + SMALL[0][at + 1:]] + SMALL[1:]
        self.refused("no base zz99_01_base", modules=changed(4, ["zz99_01_base"]))
        self.refused("dd01_01_base sells no equipment", modules=changed(4, ["dd01_01_base"]))
        self.refused("price of 0", modules=changed(3, 0))
        self.refused("nickname already", modules=changed(0, "test_gun_01"))
        self.refused("no equipment\\models", modules=changed(7, "no_such_icon"))
        self.refused("listed twice", modules=changed(4, ["aa01_01_base", "aa01_01_base"]))
        self.refused("KIND", kind="hat")
        self.assertFalse(os.path.exists(os.path.join(self.work, "pack")))

    def test_the_install_itself_is_no_place_for_the_pack(self):
        before = tree(self.game)
        for inside in (self.game, os.path.join(self.game, "DATA"), os.path.join(self.game.upper(), "pack")):
            with self.assertRaises(mp.PackError):
                mp.make(self.game, inside, SMALL, say=lambda text: None)
        self.assertEqual(tree(self.game), before)

    def test_the_kind_can_be_changed_in_one_place(self):
        for kind, section, category in (("armor", b"[Armor]", b"equipment"), ("repair_droid", b"[RepairDroid]", b"equipment"), ("commodity", b"[Commodity]", b"commodity")):
            files = tree(self.make(kind, kind=kind))
            self.assertEqual(files[os.path.join("files", "DATA", "equipment", "tv_equip.ini")].count(section), 6)
            self.assertEqual(files[os.path.join("files", "DATA", "equipment", "tv_good.ini")].count(b"category = " + category), 6)

    def test_the_pack_in_the_tree_is_what_this_generator_makes(self):
        self.assertEqual(mp.compare(PACK), [])

    def test_the_text_dll_is_built_from_the_texts_and_comes_out_the_same_every_time(self):
        source, cards = mp.texts_source(mp.MODULES)
        first = mp.build_texts(source, cards)
        self.assertEqual(mp.build_texts(source, cards), first)
        self.assertEqual(first, read(os.path.join(HERE, "prebuilt", mp.DLL)))
        other = [m[:8] + ([m[8][0].replace("Ageira", "Ageirb")] + m[8][1:],) for m in mp.MODULES]
        self.assertNotEqual(mp.build_texts(*mp.texts_source(other)), first)

    def test_a_pack_that_is_not_what_it_makes_is_found_out(self):
        pack = self.make()
        kept = read(os.path.join(HERE, "prebuilt", mp.DLL))

        def wrong():
            return mp.compare(pack, SMALL, build=lambda source, cards: kept)
        self.assertEqual(wrong(), [])
        write(os.path.join(pack, "setup", "notes.txt"), b"mine")
        write(os.path.join(pack, "files", "EXE", mp.DLL), kept[:-1] + b"\1")
        market = os.path.join(pack, "files", "DATA", "equipment", "tv_market.ini")
        write(market, read(market) + b"[BaseGood]\n")
        os.remove(os.path.join(pack, "README.txt"))
        self.assertEqual(wrong(), ["README.txt is not in it", "setup/notes.txt does not belong to it",
                                   "files/DATA/equipment/tv_market.ini is not what this script makes",
                                   "files/EXE/%s is not what is built from the texts" % mp.DLL])

    def test_an_install_that_has_the_pack_gives_the_same_pack(self):
        self.pack = self.make("one")
        self.script("install")
        self.assertEqual(tree(self.make("two")), tree(self.pack))

    def test_what_a_player_opens_or_starts_has_windows_line_ends(self):
        opened = {"Install modules.bat", "Remove modules.bat", "README.txt"}
        for folder in (os.path.join(HERE, "player"), PACK, self.make()):
            files = tree(folder)
            self.assertLessEqual(opened, set(files))
            for name, data in files.items():
                if name.endswith(".dll"):
                    continue
                ends = (data.count(b"\r\n"), data.count(b"\n"), data.count(b"\r"))
                self.assertTrue(data.endswith(b"\n"), (folder, name))
                self.assertEqual(ends, (ends[1],) * 3 if name in opened else (0, ends[1], 0), (folder, name))
                data.decode("ascii")  # Notepad, cmd.exe and Windows PowerShell each take other letters in their own way

    def test_the_generator_and_git_keep_these_line_ends(self):
        self.assertEqual(mp.windows_lines(b"a\nb\r\n\nc"), b"a\r\nb\r\n\r\nc")
        rules = read(os.path.join(HERE, "..", ".gitattributes")).decode().splitlines()
        self.assertEqual([line for line in rules if "eol" in line], ["/pack/%s text eol=crlf" % f for f in (
            "player/*.bat", "player/README.txt", "TradeView-modules/*.bat", "TradeView-modules/README.txt")])
        self.assertLess(rules.index("* -text"), min(i for i, line in enumerate(rules) if "eol" in line))  # the last rule that fits counts

    def test_it_is_one_computer_in_six_levels(self):
        self.assertEqual([m[:3] for m in mp.MODULES], [("tv_computer_mk%d" % (i + 1), page, "Ship's Computer Mk%d" % (i + 1)) for i, page in enumerate(
            ("Log", "Trade Routes", "Map", "Reputation", "Black Market", "Market"))])
        for m in mp.MODULES:
            self.assertEqual((m[4], m[5], m[6]), (mp.CAPITALS + mp.FREEPORTS, 0, -1), m[0])  # every level at every one of these bases, to anybody
            self.assertIn(m[1] + " page", m[8][-1])
        self.assertEqual(len({mp.create_id(nick) for nick in [m[0] for m in mp.MODULES] + list(BEFORE)}), 12)

    def test_each_step_costs_what_it_should_when_the_old_one_is_sold(self):
        """The dealer pays 0.3 of the price for what is brought back, in whole credits."""
        prices = [m[3] for m in mp.MODULES]
        self.assertEqual([new - int(old * 0.3 + 0.5) for old, new in zip([0] + prices, prices)], [500, 1000, 1500, 2500, 4000, 6000])

    def test_a_level_takes_no_other_items_place(self):
        """The game fits one item of a class at a time, and there is no other repair droid. This one repairs nothing."""
        equipment = tree(self.make())[os.path.join("files", "DATA", "equipment", "tv_equip.ini")]
        self.assertEqual([equipment.count(x) for x in (b"[RepairDroid]\n", b"\nrepair_rate = 0\n", b"\nvolume = 0\n", b"\nlootable = false\n", b"[")], [6, 6, 6, 6, 6])

    def test_the_readme_gives_the_prices_of_the_table(self):
        readme = read(os.path.join(HERE, "player", "README.txt")).decode()
        for m in mp.MODULES:
            self.assertRegex(readme, r"%s +%s +%s\b" % (re.escape(m[2]), re.escape(m[1]), format(m[3], ",")))

    def test_the_pack_in_the_tree_is_what_the_install_gives(self):
        if not GAME:
            self.skipTest("no --game")
        out = os.path.join(self.work, "real")
        mp.make(GAME, out, say=lambda text: None)
        self.assertEqual(tree(out), tree(PACK))


class Script(Case):
    def setUp(self):
        super().setUp()
        self.pack = self.make("the pack (1), unpacked")
        self.dll = os.path.join(self.game, "EXE", mp.DLL)

    def numbers(self, file="tv_equip.ini"):
        return [int(n) for n in re.findall(rb"ids_name = (\d+)", read(os.path.join(self.game, "DATA", "equipment", file)))]

    def dlls(self):
        """The text DLLs of the list with their numbers, as the game counts them."""
        section, found = "", {}
        for line in read(self.list).decode("latin-1").splitlines():
            line = line.split(";")[0].strip()
            if line.startswith("["):
                section = line
            elif section == "[Resources]" and line.startswith("DLL"):
                found[line.split("=")[1].strip()] = len(found) + 1
        return found

    def ours(self):
        """What the game's folder has of the pack, lines and files."""
        lines = [line.split(b"=")[1].split(b";")[0].strip().decode() for line in read(self.list).splitlines() if b"TVModules" in line or b"\\tv_" in line]
        files = [os.path.basename(f) for f in tree(self.game) if KEPT not in f and os.path.basename(f).lower().startswith(("tv_", "tvm"))]
        return sorted(lines), sorted(files)

    def without_copies(self):
        return {k: v for k, v in tree(self.work).items() if KEPT not in k}

    def fill(self, folder=None, names=("a.fl", "b.fl", "c.fl")):
        """Saves with a module each, and one without."""
        folder = folder or self.saves
        for i, name in enumerate(names):
            write(os.path.join(folder, name), b"[Player]\r\nmoney = 7\r\nequip = %d, , 1\r\nvisit = 1, 65\r\n" % mp.create_id(mp.MODULES[i % 6][0]))
        write(os.path.join(folder, "none.fl"), self.CLEAN)
    CLEAN = b"[Player]\r\nmoney = 7\r\nvisit = 1, 65\r\n"

    def aboard(self, folder=None):
        """How many saves name a module."""
        folder = folder or self.saves
        return sum(read(os.path.join(folder, n)) != self.CLEAN for n in os.listdir(folder) if n.endswith(".fl"))

    def add_behind(self, name="OtherMod.dll"):
        write(self.list, read(self.list).replace(b"DLL = TVModules.dll\n", b"DLL = TVModules.dll\nDLL = %s ; another mod's\n" % name.encode()))

    # --- in and out -------------------------------------------------------------------------------

    def test_in_and_out_leaves_the_game_as_it_was(self):
        for name, text in (("as it is", read(self.list)), ("CRLF", read(self.list).replace(b"\n", b"\r\n")), ("no last line end", read(self.list).rstrip())):
            with self.subTest(name):
                write(self.list, text)
                before = tree(self.game)
                self.script("install")
                self.assertEqual(self.numbers(), [4 * 65536 + mp.FIRST_TEXT + i for i in range(6)])  # three DLLs are listed
                self.assertEqual(self.numbers("tv_good.ini"), self.numbers())
                self.assertEqual([len(x) for x in self.ours()], [4, 4])
                self.fill()
                write(os.path.join(self.saves, "notes.txt"), b"cargo = %d, 1\r\n" % mp.create_id("tv_computer_mk1"))  # no save
                others = {k: v for k, v in tree(self.saves).items() if not k.endswith(".fl")}
                self.assertEqual(self.aboard(), 3)
                self.script("remove")
                self.assertEqual(tree(self.saves), dict(others, **{k: self.CLEAN for k in ("a.fl", "b.fl", "c.fl", "none.fl")}))
                after = {k: v for k, v in tree(self.game).items() if KEPT not in k}
                if name == "no last line end":  # that line had to be ended before another could follow it
                    self.assertEqual(after.pop(os.path.join("EXE", "freelancer.ini")).rstrip(), before.pop(os.path.join("EXE", "freelancer.ini")))
                self.assertEqual(after, before)
                shutil.rmtree(os.path.join(self.game, KEPT))

    def test_a_second_install_changes_nothing(self):
        self.script("install")
        once = tree(self.game)
        times = {f: os.stat(os.path.join(self.game, f)).st_mtime_ns for f in once}
        self.assertIn("Nothing was changed", self.script("install"))
        self.assertEqual(tree(self.game), once)
        self.assertEqual({f: os.stat(os.path.join(self.game, f)).st_mtime_ns for f in once}, times)

    def test_the_pack_works_as_it_comes_out_of_the_archive(self):
        """scripts\\make-release.ps1 gives every text of it Windows' line ends, the script and the lists too."""
        for name, data in tree(self.pack).items():
            if not name.endswith(".dll"):
                write(os.path.join(self.pack, name), mp.windows_lines(data))
        before = tree(self.game)
        self.fill()
        self.script("install", bat=True)
        self.assertEqual((self.numbers()[0], [len(x) for x in self.ours()]), (4 * 65536 + mp.FIRST_TEXT, [4, 4]))
        self.assertIn("Nothing was changed", self.script("install", bat=True))
        self.script("remove", bat=True)
        self.assertEqual(({k: v for k, v in tree(self.game).items() if KEPT not in k}, self.aboard()), (before, 0))

    def test_a_folder_that_is_no_game_is_left_alone(self):
        os.remove(os.path.join(self.game, "DATA", *mp.CRATE.split("\\")))
        before = tree(self.game)
        self.assertIn("Nothing was changed", self.script("install", code=1))
        self.assertEqual(tree(self.game), before)
        write(self.list, b"[Freelancer]\n[Data]\n")
        self.assertIn("Nothing was changed", self.script("install", code=1))
        self.assertEqual(read(self.list), b"[Freelancer]\n[Data]\n")

    def test_a_word_it_does_not_know_stops_it(self):
        before = tree(self.work)
        self.script("install", code=1, more=["-SaveDri", "somewhere"])
        self.assertEqual(tree(self.work), before)

    # --- where the saves are ------------------------------------------------------------------------

    def documents(self, text=b"[flplusplus]\r\nsave_folder_name = FreelancerHD\r\n"):
        """A Documents folder with saves where that flplusplus.ini has them, and others in the plain game's folder."""
        docs = os.path.join(self.work, "One Drive", "Documents")
        write(os.path.join(self.game, "EXE", "flplusplus.ini"), text)
        self.mine = os.path.join(docs, "My Games", "FreelancerHD", "Accts", "SinglePlayer")
        self.plain = os.path.join(docs, "My Games", "Freelancer", "Accts", "SinglePlayer")
        self.fill(self.mine)
        self.fill(self.plain)
        return ["-Documents", docs]

    def test_the_saves_are_found_under_the_name_flplusplus_gives_them(self):
        docs = self.documents()
        self.script("install", saves=False, more=docs)
        self.assertEqual((self.aboard(self.mine), self.aboard(self.plain)), (3, 3))
        said = self.script("remove", saves=False, more=docs)
        self.assertEqual((self.aboard(self.mine), self.aboard(self.plain)), (0, 3))
        self.assertIn(self.mine, said)
        self.assertIn("looked at 4", said)
        self.assertIn("out of 3", said)
        self.assertEqual(self.ours(), ([], []))

    def test_the_saves_are_found_in_the_games_own_folder(self):
        docs = self.documents(b"[flplusplus]\nsave_folder_name = FreelancerHD\nsave_in_directory = TRUE ; as it says\n")
        own = os.path.join(self.game, "SAVE", "Accts", "SinglePlayer")
        self.fill(own)
        self.script("install", saves=False, more=docs)
        self.script("remove", saves=False, more=docs)
        self.assertEqual((self.aboard(own), self.aboard(self.mine), self.aboard(self.plain)), (0, 3, 3))

    def test_no_saves_found_stops_the_removal(self):
        self.script("install")
        empty = os.path.join(self.work, "not there")
        write(os.path.join(self.saves, "Restart.fl"), b"[Player]\r\nmoney = 500\r\n")  # what a new game starts from is no saved game
        self.saves, only_restart = empty, self.saves
        for folder in (empty, only_restart):
            self.saves = folder
            before = tree(self.work)
            said = self.script("remove", code=1)
            self.assertIn("No saved games were found", said)
            self.assertIn("Nothing was changed", said)
            self.assertIn("-NoSaves", said)
            self.assertEqual(tree(self.work), before)
        said = self.script("remove", more=["-NoSaves"])
        self.assertEqual(self.ours(), ([], []))
        self.assertIn("No saves were looked at", said)

    def test_without_saves_the_player_is_asked_for_them(self):
        docs = ["-Documents", os.path.join(self.work, "no documents")]
        self.fill()
        self.script("install", saves=False, more=docs)
        before = tree(self.work)
        for answers in ([], [""], [self.game, ""]):  # nothing at all; Enter; a folder without saves, then Enter
            self.assertIn("Nothing was changed", self.script("remove", code=1, saves=False, more=docs, answers=answers))
            self.assertEqual(tree(self.work), before)
        self.script("remove", saves=False, more=docs, answers=['"%s"' % self.saves, "y"])
        self.assertEqual((self.aboard(), self.ours()), (0, ([], [])))
        self.script("install", saves=False, more=docs)
        self.script("remove", saves=False, more=docs, answers=["none", "y"])
        self.assertEqual(self.ours(), ([], []))

    def test_saves_that_turn_up_later_are_cleaned_too(self):
        self.script("install")
        self.script("remove", more=["-NoSaves"])
        self.fill()
        game = tree(self.game)
        said = self.script("remove")
        self.assertIn("out of 3", said)
        self.assertEqual(self.aboard(), 0)
        self.assertEqual({k: v for k, v in tree(self.game).items() if KEPT not in k}, {k: v for k, v in game.items() if KEPT not in k})
        self.assertIn("nothing to remove", self.script("remove"))

    # --- what the removal does to a save --------------------------------------------------------------

    def test_the_modules_leave_every_save_and_nothing_else_does(self):
        def scramble(text):
            return b"FLS1" + bytes(b ^ (((b"Gene"[i % 4] + i) % 256) | 0x80) for i, b in enumerate(text))
        self.script("install")
        ours = {m[0]: mp.create_id(m[0]) for m in mp.MODULES}
        plain = b"[Player]\r\nname = 005A006F00EB\r\nequip = 2723858309, , 1\r\ncargo = 2596081674, 6, , , 0\r\nbase_visited = %d\r\n" % (2 ** 32 - ours["tv_computer_mk1"])  # nearly ours
        aboard = plain
        for i, (nick, number) in enumerate(ours.items()):
            line = (b"equip = %d, , 1\r\n" % number, b"cargo = %d, 1, , , 0\r\n" % number, b"cargo = %s, 1\r\n" % nick.encode())[i % 3]
            aboard = aboard.replace(b"cargo = 2596081674", line + b"cargo = 2596081674")
        for name, data in (("plain.fl", aboard), ("scrambled.fl", scramble(aboard)), ("last.FL", plain + b"equip = %d, , 1" % ours["tv_computer_mk4"]), ("none.fl", plain)):
            write(os.path.join(self.saves, name), data)
        for name in ("plain.fl", "scrambled.fl"):
            os.utime(os.path.join(self.saves, name), (1700000000, 1700000000))
        said = self.script("remove")
        self.assertIn("looked at 4", said)
        self.assertIn("out of 3", said)
        for name in ("plain.fl", "last.FL", "none.fl"):
            self.assertEqual(read(os.path.join(self.saves, name)), plain, name)
        self.assertEqual(read(os.path.join(self.saves, "scrambled.fl")), scramble(plain))  # as the game wrote it
        self.assertEqual({int(os.path.getmtime(os.path.join(self.saves, n))) for n in ("plain.fl", "scrambled.fl")}, {1700000000})
        self.assertEqual(sorted(os.listdir(self.saves)), ["last.FL", "none.fl", "plain.fl", "scrambled.fl"])
        kept = {os.path.basename(k): v for k, v in tree(os.path.join(self.game, KEPT)).items() if "saves_" in k}
        self.assertEqual({k: kept[k] for k in ("plain.fl", "scrambled.fl")}, {"plain.fl": aboard, "scrambled.fl": scramble(aboard)})
        self.assertEqual(len(kept), 3)

    def test_a_module_in_another_form_stops_the_removal(self):
        """The two forms the script takes out are the ones the game was seen to write for the armor these modules once were. In a form it does
        not know a module would stay there, with the game lacking it."""
        self.script("install")
        number = mp.create_id("tv_computer_mk1")
        scrambled = b"FLS1" + bytes(b ^ (((b"Gene"[i % 4] + i) % 256) | 0x80) for i, b in enumerate(self.CLEAN + b"equip = %d, , 1\r\n" % (number - 2 ** 32)))
        for line in (b"equip = %d, , 1" % (number - 2 ** 32), b"cargo = %d, 1, , , 0" % (number - 2 ** 32), b"base_equip = %d, , 1" % number, b"addon = TV_Computer_Mk1, x, 1",
                     b"equip = HpArmor01, %d, 1" % number, b"equip = %d , , 1 ; %d" % (number, number - 2 ** 32), scrambled):
            with self.subTest(line[:40]):
                self.fill()  # these it knows: they stay too
                write(os.path.join(self.saves, "odd.fl"), scrambled if line is scrambled else self.CLEAN + line + b"\r\n[mPlayer]\r\n")
                if b";" in line:  # that whole line goes, whatever stands in it
                    self.script("remove")
                    self.assertEqual(read(os.path.join(self.saves, "odd.fl")), self.CLEAN + b"[mPlayer]\r\n")
                    self.script("install")
                    continue
                before = tree(self.work)
                said = self.script("remove", code=1)
                self.assertIn("odd.fl", said)
                self.assertIn("line 4: " + ("equip = %d, , 1" % (number - 2 ** 32) if line is scrambled else line.decode()), said)
                self.assertIn("Nothing was changed", said)
                self.assertEqual(tree(self.work), before)
        for line in (b"visit = %d, 65" % (2 ** 32 - number), b"equip = %d0, , 1" % number, b"cargo = 1%d, 1, , , 0" % number, b"equip = tv_computer_mk10, , 1", b"name = 00%d00" % number):
            write(os.path.join(self.saves, "odd.fl"), self.CLEAN + line + b"\r\n")  # none of these is ours
            before = read(os.path.join(self.saves, "odd.fl"))
            self.script("remove")
            self.assertEqual(read(os.path.join(self.saves, "odd.fl")), before)
            self.script("install")

    def before(self):
        """The pack as it was when there were six separate modules, put into the game."""
        old = self.make("the old pack", kind="armor", modules=[(nick,) + m[1:] for nick, m in zip(BEFORE, SMALL)])
        self.script("install", pack=old)
        self.assertEqual(read(os.path.join(self.game, "DATA", "equipment", "tv_equip.ini")).count(b"nickname = tv_module_"), 6)

    def test_the_six_modules_of_before_leave_the_saves_too(self):
        def scramble(text):
            return b"FLS1" + bytes(b ^ (((b"Gene"[i % 4] + i) % 256) | 0x80) for i, b in enumerate(text))
        self.assertEqual({nick: mp.create_id(nick) for nick in BEFORE}, BEFORE)
        whole = {k: v for k, v in tree(self.game).items()}
        self.before()
        fitted = b"".join(b"equip = %d, , 1\r\n" % n for n in BEFORE.values())
        held = b"".join(b"cargo = %d, 1, , , 0\r\n" % n for n in BEFORE.values())
        named = b"".join(b"cargo = %s, 1, , , 0\r\n" % nick.encode() for nick in BEFORE)
        both = b"equip = %d, , 1\r\ncargo = %d, 1, , , 0\r\n" % (BEFORE["tv_module_trade"], mp.create_id("tv_computer_mk2"))
        saves = {"fitted.fl": fitted, "held.fl": held, "named.fl": named, "both.fl": both}
        for name, lines in saves.items():
            write(os.path.join(self.saves, name), self.CLEAN + lines)
        write(os.path.join(self.saves, "scrambled.fl"), scramble(self.CLEAN + held))
        self.assertIn("out of 5", self.script("remove"))
        for name in saves:
            self.assertEqual(read(os.path.join(self.saves, name)), self.CLEAN, name)
        self.assertEqual(read(os.path.join(self.saves, "scrambled.fl")), scramble(self.CLEAN))
        self.assertEqual({k: v for k, v in tree(self.game).items() if KEPT not in k}, whole)
        for number in BEFORE.values():  # in a form it does not know they stop it as the new ones do
            write(os.path.join(self.saves, "odd.fl"), self.CLEAN + b"equip = %d, , 1\r\n" % (number - 2 ** 32))
            self.assertIn("line 4: ", self.script("remove", code=1))

    def test_the_modules_of_before_have_to_go_before_the_computer_comes(self):
        """Its files have the same names. Copied over the old ones the game would not know the old items any more, and the saves name them."""
        self.before()
        write(os.path.join(self.saves, "a.fl"), self.CLEAN + b"equip = %d, , 1\r\n" % BEFORE["tv_module_trade"])
        write(os.path.join(self.saves, "none.fl"), self.CLEAN)
        old = tree(self.work)
        said = self.script("install", code=1)
        self.assertIn("Nothing was changed", said)
        self.assertIn("'Remove modules.bat'", said)
        self.assertEqual(tree(self.work), old)
        os.remove(os.path.join(self.game, "DATA", "equipment", "tv_equip.ini"))  # each of the three says so
        self.assertIn("'Remove modules.bat'", self.script("install", code=1))
        self.script("remove")
        self.script("install")
        self.assertEqual((self.aboard(), [len(x) for x in self.ours()]), (0, [4, 4]))
        self.assertEqual(read(os.path.join(self.game, "DATA", "equipment", "tv_equip.ini")).count(b"nickname = tv_computer_mk"), 6)

    def test_all_that_is_new_is_on_the_disk_before_the_first_old_file_goes(self):
        """A power cut must not take both. What a cut leaves cannot be tried here: this looks at the order, and that Windows was told to write."""
        pack, trace = os.path.join(self.work, "traced"), os.path.join(self.work, "trace.txt")
        shutil.copytree(self.pack, pack)
        path = os.path.join(pack, "setup", "modules.ps1")
        text = read(path).decode()
        for call, note in (("$file.Flush($true)", "$file.Flush($true); [IO.File]::AppendAllText('%s', \"on the disk: $path`n\")"), ("[IO.File]::Replace(", "[IO.File]::AppendAllText('%s', \"goes: $path`n\"); [IO.File]::Replace("),
                           ("[IO.File]::Move(", "[IO.File]::AppendAllText('%s', \"goes: $path`n\"); [IO.File]::Move(")):
            self.assertEqual(text.count(call), 1, call)
            text = text.replace(call, note % trace)
        self.assertNotRegex(text, r"WriteAll|IO\.File\]::Copy")  # no other way to write a file
        write(path, text.encode())
        self.fill()
        for mode, new in (("install", 5), ("remove", 4)):
            self.script(mode, pack=pack)
            notes = read(trace).decode("mbcs").splitlines()
            os.remove(trace)
            first = next(i for i, line in enumerate(notes) if line.startswith("goes: "))
            self.assertEqual(sum(line.startswith("on the disk: ") for line in notes[:first]), new + (1 if mode == "install" else 4))  # and the copies
            self.assertTrue(all(line.startswith("goes: ") for line in notes[first:]), notes)
            self.assertEqual(len(notes) - first, new)
        copies = os.path.join(self.game, KEPT)
        self.assertEqual({int(os.path.getmtime(os.path.join(d, n))) for d, _, names in os.walk(copies) for n in names if n.endswith(".fl")},
                         {int(os.path.getmtime(os.path.join(self.saves, "a.fl")))})  # the game goes by the time of a save

    # --- the game is running ------------------------------------------------------------------------------

    def test_a_running_game_is_noticed(self):
        self.fill()
        link = os.path.join(self.work, "another way to it")
        for mode in ("install", "remove"):
            for name in ("Freelancer.exe", "FLServer.exe"):
                end = self.start(self.game, name)
                before = tree(self.work)
                self.assertIn("The game is running", self.script(mode, code=1))
                subprocess.run(["cmd", "/c", "mklink", "/J", link, self.game], check=True, capture_output=True)
                there, self.game = self.game, link  # the same folder, spelled otherwise
                try:
                    said = self.script(mode, code=1)
                finally:
                    self.game = there
                    os.rmdir(link)
                self.assertIn("The game is running", said)
                self.assertIn("Nothing was changed", said)
                self.assertEqual(tree(self.work), before)
                end()
            exe = os.path.join(self.game, "EXE", "Freelancer.exe")
            os.chmod(exe, stat.S_IREAD)  # as from an old CD: that alone stops nothing
            self.script(mode)
            os.chmod(exe, stat.S_IWRITE)
        self.assertEqual((self.aboard(), self.ours()), (0, ([], [])))

    def test_a_running_game_whose_file_may_not_be_written_is_noticed_too(self):
        self.start(self.game)
        os.chmod(os.path.join(self.game, "EXE", "Freelancer.exe"), stat.S_IREAD)
        for mode in ("install", "remove"):
            self.assertIn("The game is running", self.script(mode, code=1))

    def test_a_program_that_only_looks_at_the_game_is_not_the_game(self):
        """A virus scanner does, for a moment, and right after a game has ended."""
        exe = os.path.join(self.game, "EXE", "Freelancer.exe")
        with open(exe, "rb"):
            self.script("install")
        file = ctypes.WinDLL("kernel32", use_last_error=True)
        file.CreateFileW.restype = ctypes.c_void_p
        held = file.CreateFileW(ctypes.c_wchar_p(exe), 0x80000000, 0, None, 3, 0, None)  # nobody else may open it at all
        self.assertNotEqual(held, ctypes.c_void_p(-1).value)
        script = subprocess.Popen(["powershell.exe", "-NoProfile", "-ExecutionPolicy", "Bypass", "-File", os.path.join(self.pack, "setup", "modules.ps1"), "-Mode", "remove", "-Yes",
                                   "-GameDir", self.game, "-SaveDir", self.saves, "-NoSaves"], stdout=subprocess.PIPE, stderr=subprocess.STDOUT, stdin=subprocess.DEVNULL)
        said = script.stdout.readline()  # Game: ...; it looks next
        time.sleep(0.5)
        file.CloseHandle(ctypes.c_void_p(held))
        said += script.communicate(timeout=60)[0]
        self.assertEqual(script.returncode, 0, said)
        self.assertEqual(self.ours(), ([], []))

    def while_asked(self, mode, does, code=1):
        """Runs the script and does something while its question stands; the answer then is yes. Gives back what it said."""
        asked, go = os.path.join(self.work, "asked"), os.path.join(self.work, "go")
        shutil.rmtree(os.path.join(self.work, "changed"), ignore_errors=True)
        pack = self.changed_script({"function Get-Answer($question) {": "function Get-Answer($question) { [IO.File]::Create('%s').Dispose(); while (-not [IO.File]::Exists('%s')) { Start-Sleep -Milliseconds 50 }; return 'y';" % (asked, go)})
        script = subprocess.Popen(["powershell.exe", "-NoProfile", "-ExecutionPolicy", "Bypass", "-File", os.path.join(pack, "setup", "modules.ps1"), "-Mode", mode,
                                   "-GameDir", self.game, "-SaveDir", self.saves], stdout=subprocess.PIPE, stderr=subprocess.STDOUT, stdin=subprocess.DEVNULL)
        while not os.path.exists(asked):
            if script.poll() is not None:
                self.fail("it asked nothing:\n" + script.communicate()[0].decode(errors="replace"))
            time.sleep(0.1)
        does()
        write(go, b"")
        said = script.communicate(timeout=60)[0].decode(errors="replace")
        os.remove(asked)
        os.remove(go)
        self.assertEqual(script.returncode, code, said)
        return said

    def test_a_game_started_while_the_question_stands_is_noticed(self):
        self.fill()
        for mode in ("install", "remove"):
            before = {k: v for k, v in tree(self.game).items() if not k.endswith("Freelancer.exe")}, tree(self.saves)
            end = []
            said = self.while_asked(mode, lambda: end.append(self.start(self.game)))
            self.assertIn("The game is running", said)
            self.assertEqual(({k: v for k, v in tree(self.game).items() if not k.endswith("Freelancer.exe")}, tree(self.saves)), before)
            end[0]()
            self.script(mode)

    def test_a_save_made_while_the_question_stands_is_not_overwritten_or_missed(self):
        """The text above the question sends the player back into the game. What was read before it is an older state by then."""
        self.fill()
        write(os.path.join(self.saves, "none too.fl"), self.CLEAN)
        self.script("install")
        level = b"cargo = %d, 1, , , 0\r\n" % mp.create_id("tv_computer_mk2")

        def add(name, data):
            path = os.path.join(self.saves, name)
            write(path, (read(path) if os.path.exists(path) else self.CLEAN) + data)
        played = {"one that had a level was written again": (("a.fl",), lambda: add("a.fl", b"visit = 2, 65\r\n")),
                  "one that had none has a level now": (("none.fl",), lambda: add("none.fl", level)),
                  "a new one": (("new.fl",), lambda: add("new.fl", level)),
                  "one is gone": (("c.fl",), lambda: os.remove(os.path.join(self.saves, "c.fl"))),
                  "two at once": (("a.fl", "b.fl"), lambda: (add("a.fl", b"visit = 3, 65\r\n"), add("b.fl", b"visit = 3, 65\r\n"))),
                  "the game's list": (("EXE\\freelancer.ini",), self.add_behind)}
        for what, (names, play) in played.items():
            with self.subTest(what):
                then = []
                said = self.while_asked("remove", lambda: (play(), then.append((tree(self.game), tree(self.saves)))))
                self.assertEqual((tree(self.game), tree(self.saves)), then[0])
                self.assertIn("Nothing was changed", said)
                self.assertIn("'Remove modules.bat' again", said)
                told = re.search(r"(?m)^Changed since then: (.*?)\r?$", said)
                self.assertIsNotNone(told, said)
                self.assertEqual(told.group(1), ", ".join(names))
        self.while_asked("remove", lambda: os.utime(os.path.join(self.saves, "a.fl")), code=0)  # nothing new in it
        self.assertEqual({name: data.replace(self.CLEAN, b"") for name, data in tree(self.saves).items()},
                         {"a.fl": b"visit = 2, 65\r\nvisit = 3, 65\r\n", "b.fl": b"visit = 3, 65\r\n", "none.fl": b"", "none too.fl": b"", "new.fl": b""})

    def test_a_game_that_runs_from_another_folder_counts_if_the_saves_can_be_its_own(self):
        self.script("install")
        other = os.path.join(self.work, "another game")
        self.start(other)
        own = os.path.join(other, "SAVE", "Accts", "SinglePlayer")
        docs = self.documents(b"[flplusplus]\n")
        self.fill(own)
        self.fill()
        # Windows' own Documents folder, which every Freelancer uses that does not keep its saves: here another one plays its part.
        pack = self.changed_script({"[Environment]::GetFolderPath('MyDocuments')": "'%s'" % docs[1]}, times=2)
        self.saves, here = own, self.saves
        for how in (dict(), dict(pack=pack, saves=False, more=docs)):
            before = tree(self.work)
            said = self.script("remove", code=1, **how)
            self.assertIn("running from another folder", said)
            self.assertIn(other, said)
            self.assertIn("Nothing was changed", said)
            self.assertEqual(tree(self.work), before)
        self.script("install", pack=pack, saves=False, more=docs)  # that touches no save
        self.saves = here
        self.script("remove")  # and these saves are not its own
        self.assertEqual((self.aboard(), self.aboard(own), self.ours()), (0, 3, ([], [])))

    # --- everything that could refuse is tried first ----------------------------------------------------

    def test_what_refuses_does_so_before_anything_is_changed(self):
        def read_only(path):
            os.chmod(path, stat.S_IREAD)
            return lambda: os.chmod(path, stat.S_IWRITE)

        def denied(folder):
            subprocess.run(["icacls", folder, "/deny", EVERYONE + ":(OI)(CI)(WD,AD,WA,WEA,DC,DE)"], check=True, capture_output=True)
            return lambda: subprocess.run(["icacls", folder, "/remove:d", EVERYONE], check=True, capture_output=True)

        def in_the_way(path):
            write(path, b"a file where the folder for the copies has to be")
            return lambda: os.remove(path)
        self.fill()
        copies = os.path.join(self.game, KEPT)
        hurdles = {"the list is read-only": lambda: read_only(self.list), "no writing in EXE": lambda: denied(os.path.join(self.game, "EXE")),
                   "no writing in DATA": lambda: denied(os.path.join(self.game, "DATA", "equipment")), "no writing in the game": lambda: denied(self.game),
                   "no folder for the copies": lambda: in_the_way(copies)}
        removing = dict(hurdles, **{"one save is read-only": lambda: read_only(os.path.join(self.saves, "c.fl")), "no writing among the saves": lambda: denied(self.saves),
                                    "one of its files is read-only": lambda: read_only(os.path.join(self.game, "DATA", "equipment", "tv_market.ini"))})
        for mode, all_of_them in (("install", hurdles), ("remove", removing)):
            for name, put in all_of_them.items():
                with self.subTest(mode + ": " + name):
                    before = self.without_copies()
                    undo = put()
                    try:
                        said = self.script(mode, code=1)
                    finally:
                        undo()
                    self.assertIn("Nothing was changed", said)
                    self.assertIn("again", said)
                    self.assertNotIn("CategoryInfo", said)  # PowerShell's own way to say it
                    self.assertEqual(self.without_copies(), before)
                    shutil.rmtree(copies, ignore_errors=True)
            self.script(mode)
        self.assertEqual((self.aboard(), self.ours()), (0, ([], [])))

    def changed_script(self, changes, times=1):
        """The pack with other words in its script."""
        pack = os.path.join(self.work, "changed")
        shutil.copytree(self.pack, pack)
        path = os.path.join(pack, "setup", "modules.ps1")
        text = read(path).decode()
        for old, new in changes.items():
            self.assertEqual(text.count(old), times, old)
            text = text.replace(old, new)
        write(path, text.encode())
        return pack

    def planted(self, number, what):
        """The pack with a script that is stopped before its number-th change: by an error, or cut off as when its window is closed."""
        pack = os.path.join(self.work, "planted")
        shutil.copytree(self.pack, pack, dirs_exist_ok=True)
        path = os.path.join(pack, "setup", "modules.ps1")
        text, places = re.subn(r"\[IO\.(?:File|Directory)\]::(?:Replace|Move|Delete|CreateDirectory)\(|(?<!function )Write-Bytes ", r"Tick; \g<0>", read(path).decode())
        self.assertGreaterEqual(places, 5)
        self.assertEqual(text.count("$ErrorActionPreference = 'Stop'\n"), 1)
        write(path, text.replace("$ErrorActionPreference = 'Stop'\n", "$ErrorActionPreference = 'Stop'\n$global:ticks = 0\n"
                                 "function Tick { $global:ticks++; if ($global:ticks -eq %d) { %s } }\n" % (number, what)).encode())
        return pack

    def halfway(self, mode, what, code, look=None):
        """Stops it before its first change, its second, and so on. With look: does it say how things stand? Without: does the script as it
        is finish the work?"""
        start = {k: v for k, v in tree(self.work).items() if k.split(os.sep)[0] in (os.path.basename(self.game), "saves")}
        for number in range(1, 60):
            for folder in (self.game, self.saves):
                shutil.rmtree(folder)
            for name, data in start.items():
                write(os.path.join(self.work, name), data)
            pack = self.planted(number, what)
            shutil.rmtree(os.path.join(self.work, "end"), ignore_errors=True)
            done = subprocess.run(["powershell.exe", "-NoProfile", "-ExecutionPolicy", "Bypass", "-File", os.path.join(pack, "setup", "modules.ps1"), "-Mode", mode,
                                   "-Yes", "-GameDir", self.game, "-SaveDir", self.saves], capture_output=True, text=True, errors="replace")
            if done.returncode == 0:
                return number - 1
            with self.subTest("%s stopped before change %d" % (mode, number)):
                self.assertEqual(done.returncode, code, done.stdout + done.stderr)
                if look:
                    look(done.stdout, {k: v for k, v in tree(self.work).items() if k in start} == start)
                    continue
                self.script(mode)
                self.assertFalse([f for f in tree(self.work) if f.endswith("-new")])
                self.assertEqual(self.aboard(), 0 if mode == "remove" else 3)
                self.assertEqual([len(x) for x in self.ours()], [0, 0] if mode == "remove" else [4, 4])
        self.fail("it never came to its end")

    def test_a_removal_that_stops_halfway_says_where_it_stands(self):
        whole = read(self.list)
        self.script("install")
        self.fill()
        seen = set()

        def look(said, unchanged):
            lines, files = self.ours()
            left = self.aboard()
            self.assertFalse([f for f in tree(self.work) if f.endswith("-new")], said)
            self.assertIn("planted", said)
            self.assertIn("'Remove modules.bat' again", said)
            if unchanged:
                seen.add("nothing")
                self.assertIn("Nothing was changed.", said)
                return
            self.assertNotIn("Nothing was changed", said)
            self.assertIn("out of %d of the 3 saves" % (3 - left), said)
            copies = [v for k, v in tree(os.path.join(self.game, KEPT)).items() if "saves_" in k]
            self.assertEqual(len(copies), 3)
            if lines:
                seen.add("saves %d" % (3 - left))
                self.assertEqual((len(lines), len(files)), (4, 4))
                self.assertIn("still in the game", said)
            else:
                seen.add("files %d" % len(files))
                self.assertEqual((left, read(self.list)), (0, whole))
                self.assertIn("out of the game", said)
                for file in ("TVModules.dll", "tv_equip.ini", "tv_good.ini", "tv_market.ini"):
                    self.assertEqual(file in said.split("Of its files", 1)[1], file in files, said)
        self.assertGreater(self.halfway("remove", "throw 'planted'", 1, look), 15)
        self.assertEqual(seen, {"nothing", "saves 1", "saves 2", "saves 3", "files 4", "files 3", "files 2", "files 1"})
        self.assertEqual(read(self.list), whole)

    def test_a_removal_that_is_cut_off_is_finished_by_the_next(self):
        self.script("install")
        self.fill()
        self.assertGreater(self.halfway("remove", "[Environment]::Exit(9)", 9), 15)

    def test_an_installation_that_stops_halfway_says_where_it_stands(self):
        self.fill()

        def look(said, unchanged):
            self.assertEqual(self.ours()[0], [])  # the list comes last
            self.assertIn("Nothing was changed." if unchanged and not self.ours()[1] else "freelancer.ini is as it was", said)
            self.assertIn("'Install modules.bat' again", said)
        self.assertGreater(self.halfway("install", "throw 'planted'", 1, look), 8)

    def test_an_installation_that_is_cut_off_is_finished_by_the_next(self):
        self.fill()
        self.assertGreater(self.halfway("install", "[Environment]::Exit(9)", 9), 8)

    def stopped(self, mode, number, what):
        """What the script says when it is stopped before its number-th change."""
        done = subprocess.run(["powershell.exe", "-NoProfile", "-ExecutionPolicy", "Bypass", "-File", os.path.join(self.planted(number, what), "setup", "modules.ps1"),
                               "-Mode", mode, "-Yes", "-GameDir", self.game, "-SaveDir", self.saves], capture_output=True, text=True, errors="replace")
        self.assertNotEqual(done.returncode, 0, done.stdout)
        return done.stdout

    def test_what_a_run_that_was_cut_off_left_is_cleared_by_the_other_one(self):
        def left():
            return sorted(os.path.basename(f) for f in tree(self.work) if f.endswith("-new"))
        self.script("install")
        self.fill()
        os.remove(self.dll)  # so that there is something to put in
        self.stopped("install", 2, "[Environment]::Exit(9)")
        self.assertEqual(left(), ["TVModules.dll.tv-new"])
        self.script("remove")
        self.assertEqual((left(), self.ours()), ([], ([], [])))
        self.script("install")
        self.fill()
        self.stopped("remove", 6, "[Environment]::Exit(9)")
        self.assertEqual(left(), ["a.fl.tv-new", "b.fl.tv-new", "c.fl.tv-new", "freelancer.ini.tv-new"])
        os.remove(self.dll)
        self.script("install")
        self.assertEqual((left(), self.aboard()), ([], 3))

    def test_a_stop_while_the_game_lacks_the_modules_is_said_as_it_is(self):
        """Saves with modules, and a list that another mod has put back without them: such a save may not load."""
        whole = read(self.list)
        self.script("install")
        write(self.list, whole)
        self.fill()
        said = self.stopped("remove", 9, "throw 'planted'")  # 3 new saves, a folder, 3 copies, then the saves themselves
        self.assertEqual(self.aboard(), 2, said)
        self.assertIn("out of 1 of the 3 saves", said)
        self.assertIn("Do not start it before this is finished", said)
        self.assertNotIn("You can play", said)

    # --- the place of a text DLL in the list --------------------------------------------------------------

    def test_a_mod_that_comes_in_front_of_ours_is_followed(self):
        self.script("install")
        write(self.list, read(self.list).replace(b"DLL = Cards.dll", b"DLL = Other.dll ; another mod's\nDLL = Cards.dll"))
        moved = read(self.list)
        self.script("install")
        self.assertEqual(self.numbers()[0], 5 * 65536 + mp.FIRST_TEXT)
        self.assertEqual(self.numbers("tv_good.ini"), self.numbers())
        self.assertEqual(read(self.list), moved)
        self.script("remove", more=["-NoSaves"])
        self.assertEqual(self.dlls(), {"Names.dll": 1, "Other.dll": 2, "Cards.dll": 3, "Missing.dll": 4})

    def test_our_dll_keeps_its_place_when_another_stands_behind_it(self):
        self.script("install")
        self.add_behind()
        before = tree(self.game)
        self.assertEqual((self.dlls()["TVModules.dll"], self.dlls()["OtherMod.dll"]), (4, 5))
        self.assertIn("Nothing was changed", self.script("install"))
        self.assertEqual(tree(self.game), before)

    def test_removal_moves_no_other_dll(self):
        whole = read(self.list)
        self.script("install")
        self.add_behind()
        self.fill()
        before = self.dlls()
        said = self.script("remove")
        self.assertEqual(self.dlls(), before)
        self.assertEqual(self.ours(), (["TVModules.dll"], ["TVModules.dll"]))
        self.assertEqual(self.aboard(), 0)
        self.assertIn("TVModules.dll stays", said)
        self.assertIn("OtherMod.dll", said)
        now = self.without_copies()
        self.assertIn("TVModules.dll stays", self.script("remove"))  # again: the same, and no fault
        self.assertEqual(self.without_copies(), now)
        self.script("install")  # back in: in the old place
        self.assertEqual((self.dlls(), self.numbers()[0]), (before, 4 * 65536 + mp.FIRST_TEXT))
        self.script("remove")
        write(self.list, read(self.list).replace(b"DLL = OtherMod.dll ; another mod's\n", b""))  # the other mod goes
        self.assertIn("looked at 4, changed none", self.script("remove"))
        self.assertEqual((read(self.list), self.ours()), (whole, ([], [])))

    def test_a_dll_between_two_lines_of_ours_keeps_its_place(self):
        self.script("install")
        self.add_behind()
        write(self.list, read(self.list).replace(b"DLL = OtherMod.dll ; another mod's\n", b"DLL = OtherMod.dll ; another mod's\nDLL = TVModules.dll\n"))
        before = self.dlls()["OtherMod.dll"]
        self.script("remove", more=["-NoSaves"])
        self.assertEqual(self.dlls()["OtherMod.dll"], before)

    # --- a list that another mod has put back --------------------------------------------------------------

    def test_lines_without_their_files_are_put_right(self):
        """HD-Diversity copies back the list it found when it was installed. If the modules were in it and have been removed since, that list
        names files that are gone."""
        whole = read(self.list)
        self.script("install")
        good, named = tree(self.game), read(self.list)
        for lost in (4, 1):  # all of our files; one of them
            for mode in ("install", "remove"):
                with self.subTest(mode, lost=lost):
                    for name, data in good.items():
                        write(os.path.join(self.game, name), data)
                    if lost == 4:
                        self.script("remove", more=["-NoSaves"])
                        write(self.list, named)
                    else:
                        os.remove(os.path.join(self.game, "DATA", "equipment", "tv_good.ini"))
                    self.fill()
                    said = self.script(mode)
                    self.assertIn("another mod", said.lower())
                    if mode == "install":
                        self.assertIn("Remove modules.bat", said)  # whoever had taken them out wants the other one
                        self.assertEqual({k: v for k, v in tree(self.game).items() if KEPT not in k}, {k: v for k, v in good.items() if KEPT not in k})
                    else:
                        self.assertEqual((read(self.list), self.ours(), self.aboard()), (whole, ([], []), 0))

    def test_a_line_that_has_to_stay_gets_its_file_back(self):
        self.script("install")
        self.add_behind()
        os.remove(self.dll)
        before = self.dlls()
        self.script("remove", more=["-NoSaves"])
        self.assertEqual((self.dlls(), self.ours()), (before, (["TVModules.dll"], ["TVModules.dll"])))
        self.assertEqual(read(self.dll), read(os.path.join(self.pack, "files", "EXE", mp.DLL)))
        os.remove(self.dll)  # lost once more, with everything else out already and no save that has a module
        write(os.path.join(self.saves, "none.fl"), self.CLEAN)
        said = self.script("remove")
        self.assertIn("The modules were out of the game already. EXE\\TVModules.dll was missing and is there again.", said)
        self.assertIn("TVModules.dll stays", said)
        self.assertNotIn("out of your saves", said)
        self.assertEqual((self.dlls(), self.ours()), (before, (["TVModules.dll"], ["TVModules.dll"])))

    def test_files_without_their_lines_are_put_right(self):
        whole = read(self.list)
        for mode in ("install", "remove"):
            with self.subTest(mode):
                self.script("install")
                good = read(self.list)
                write(self.list, whole)
                self.fill()
                self.script(mode)
                self.assertEqual((read(self.list), self.aboard()), (good, 3) if mode == "install" else (whole, 0))
                self.assertEqual(len(self.ours()[1]), 4 if mode == "install" else 0)
        self.assertIn("nothing to remove", self.script("remove"))

    # --- the questions, and the .bat files --------------------------------------------------------------------

    def test_nothing_happens_without_a_yes(self):
        self.fill()
        for mode in ("install", "remove"):
            before = tree(self.work)
            for answers in ([], [""], ["n"], ["what?"]):
                self.assertIn("Nothing was changed", self.script(mode, code=1, answers=answers))
                self.assertEqual(tree(self.work), before)
            self.script(mode, answers=["y"])
        self.assertEqual((self.aboard(), self.ours()), (0, ([], [])))

    def test_the_question_says_what_the_removal_does_to_the_saves(self):
        self.script("install")
        docs = self.documents()
        for n in range(4):
            os.utime(os.path.join(self.mine, ("a.fl", "b.fl", "c.fl", "none.fl")[n]), (1700000000 - n * 86400,) * 2)
        newest = time.strftime("%Y-%m-%d %H:%M", time.localtime(1700000000))
        said = self.script("remove", code=1, saves=False, more=docs, answers=["n"])
        question = said[said.index("without payment"):]
        self.assertIn("answer n, sell them in the game", question)
        self.assertIn("every Freelancer on this computer that does not keep its own", question)
        self.assertIn("the 4 saves in %s, the newest from %s? (y/n)" % (self.mine, newest), question)
        own = os.path.join(self.game, "SAVE", "Accts", "SinglePlayer")
        self.fill(own)
        self.saves = own
        said = self.script("remove", code=1, answers=["n"])
        self.assertIn("the 4 saves in %s, the newest from " % own, said)
        self.assertNotIn("every Freelancer", said)  # they are this game's alone

    def test_as_administrator_it_says_whose_documents_folder_it_uses(self):
        """With the password of another account it is that account's, and the player's saves are not in it."""
        docs = self.documents()
        who = subprocess.run(["whoami"], capture_output=True, text=True, check=True).stdout.strip().lower()
        for elevated in ("$true", "$false"):
            pack = self.changed_script({"$elevated = ([Security.Principal.WindowsPrincipal][Security.Principal.WindowsIdentity]::GetCurrent()).IsInRole([Security.Principal.WindowsBuiltInRole]::Administrator)": "$elevated = " + elevated})
            words = "as administrator, so this is the documents folder of " + who
            for mode in ("install", "remove"):
                (self.assertIn if elevated == "$true" else self.assertNotIn)(words, self.script(mode, pack=pack, saves=False, more=docs).lower())
                self.assertNotIn("administrator", self.script(mode, pack=pack))  # a folder that was given is nobody's
            shutil.rmtree(pack)

    def test_what_is_said_of_saves_kept_elsewhere_is_always_said(self):
        words = "kept anywhere else"
        self.assertIn(words, self.script("remove"))  # never installed
        self.script("install")
        self.assertIn(words, self.script("remove", more=["-NoSaves"]))
        self.script("install")
        self.fill()
        self.assertIn(words, self.script("remove"))
        self.assertIn(words, self.script("remove"))  # a second time
        self.script("install")
        self.add_behind()
        self.assertIn(words, self.script("remove"))
        self.assertIn(words, self.script("remove"))

    def test_where_nothing_is_to_be_removed_nothing_is_asked(self):
        docs = ["-Documents", os.path.join(self.work, "no documents")]
        before = tree(self.work)

        def look():
            for how in (dict(saves=False, more=docs, answers=[]), dict(saves=False, more=docs), dict(answers=[])):
                said = self.script("remove", **how)
                self.assertIn("There is nothing to remove", said)
                self.assertIn("Nothing was changed", said)
                self.assertNotIn("Where are your saves", said)
        look()  # a game that never had the pack
        self.assertEqual(tree(self.work), before)
        self.script("install")
        self.script("remove", more=["-NoSaves"])
        look()  # and one it has been taken out of

    def test_a_bat_file_started_inside_the_archive_says_what_to_do(self):
        """The Explorer unpacks nothing but the file that was started."""
        alone = os.path.join(self.work, "Temp1 (x86) & co.zip")
        for name in ("Install modules.bat", "Remove modules.bat"):
            write(os.path.join(alone, name), read(os.path.join(self.pack, name)))
            done = subprocess.run([os.path.join(alone, name)], capture_output=True, text=True, errors="replace", env=dict(os.environ, TV_NOPAUSE="1"), input="")
            self.assertEqual(done.returncode, 1, done.stdout + done.stderr)
            self.assertIn("Unpack the whole archive first", done.stdout)
            self.assertNotIn("-File", done.stdout + done.stderr)

    def test_asked_where_it_would_look_it_touches_nothing(self):
        """tests\\test_pack.cpp asks so about the player's own Documents folder. No list of it is made, which would be refused here."""
        docs = self.documents()
        write(os.path.join(self.mine, "a.fl.tv-new"), b"left over")
        before = tree(self.work)
        subprocess.run(["icacls", self.mine, "/deny", EVERYONE + ":(RD)"], check=True, capture_output=True)
        try:
            for how in (dict(), dict(answers=[])):
                said = self.script("where", saves=False, more=docs, **how)
                self.assertEqual(said.splitlines(), ["Game:   " + self.game, "Saves:  " + self.mine])
            self.script("install", code=1, saves=False, more=docs)  # as any other does that looks into it
        finally:
            subprocess.run(["icacls", self.mine, "/remove:d", EVERYONE], check=True, capture_output=True)
        self.assertEqual(tree(self.work), before)

    def test_the_bat_files_ask_for_the_game_and_work_in_folders_with_spaces(self):
        self.fill()
        for folder in (self.game, self.game + " & co [HD], it's"):  # a name with everything cmd.exe and PowerShell trip over
            if folder != self.game:
                os.rename(self.game, folder)
                self.game, self.list = folder, os.path.join(folder, "EXE", "freelancer.ini")
            before = {k: v for k, v in tree(self.game).items() if KEPT not in k}
            self.assertIn("Cancelled", self.script("install", code=1, answers=["C:\\no such game", ""], bat=True))
            self.script("install", answers=["C:\\no such game", '"%s"' % self.game, "y"], bat=True)
            self.assertEqual([len(x) for x in self.ours()], [4, 4])
            self.script("remove", answers=[self.game, "y"], bat=True)
            self.assertEqual({k: v for k, v in tree(self.game).items() if KEPT not in k}, before)
        self.assertEqual(self.aboard(), 0)


if __name__ == "__main__":
    if "--game" in sys.argv:
        at = sys.argv.index("--game")
        GAME = sys.argv[at + 1]
        del sys.argv[at:at + 2]
    unittest.main(verbosity=2)
