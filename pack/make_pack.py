"""Makes the data pack that puts the ship's computer into Freelancer: HD Edition as an item, sold in six levels.

    python pack\\make_pack.py --game "<install>" [--out <folder>]
    python pack\\make_pack.py --check [--out <folder>]

The install is only read. Everything the pack consists of is written into the output folder (by
default TradeView-modules beside this script), and two runs over the same install give the same
bytes. Nothing here changes a game: the player does that with "Install modules.bat" in the output.

Python 3, standard library only. The names and descriptions live in a resource-only DLL, which
needs rc.exe (Windows SDK) and link.exe (Visual Studio) when a text has changed; otherwise the
copy kept in pack\\prebuilt is used.

--check needs no install and writes nothing. It says whether the pack in that folder is what this
script makes: every file, and no other. For that the text DLL is built from the texts anew, and has
to be the one in the pack byte for byte. scripts\\make-release.ps1 asks this before it packs one.
"""
import argparse
import glob
import hashlib
import os
import re
import shutil
import struct
import subprocess
import sys
import tempfile
from xml.sax.saxutils import escape

HERE = os.path.dirname(os.path.abspath(__file__))

# ------------------------------------------------------------------------------------------------
# What can be changed. Run the generator again afterwards.
# ------------------------------------------------------------------------------------------------

# What sort of item a level is. The game fits one item of a class of internal equipment at a time.
#   repair_droid  a [RepairDroid] that repairs nothing: internal equipment, no hardpoint, no room. Nothing in the game's own data
#                 is of that class, and nothing in HD-Diversity, so it takes no other item's place
#   armor         an [Armor] entry that multiplies the hull by 1: the same, but it takes the place of real armor
#   commodity     cargo that takes no room; sold by commodity traders and bought back at full price
KIND = "repair_droid"

# Bases by nickname, with their names for whoever reads this.
CAPITALS = [
    "li01_01_base",  # Planet Manhattan, New York: open from the first landing
    "br01_01_base",  # Planet New London
    "ku01_01_base",  # Planet New Tokyo
    "rh01_01_base",  # Planet New Berlin
]
FREEPORTS = [
    "bw01_02_base",  # Freeport 1, Omega-3
    "iw01_02_base",  # Freeport 2, Bering
    "iw03_01_base",  # Freeport 4, Magellan
    "ew03_02_base",  # Freeport 5, Omega-41
    "bw09_03_base",  # Freeport 6, Tau-29
    "ew04_01_base",  # Freeport 9, Omicron Theta
    "ew01_01_base",  # Freeport 10, Tau-37
]
LAWFUL = CAPITALS + FREEPORTS

# One row per level, the lowest first: nickname, page it adds, name, price, bases, level, standing, icon, text. A level does all that
# the ones before it do; the plugin goes by the highest one aboard (src\fldata\modules.cpp has the same six nicknames).
# Level and standing are what the pilot needs to be allowed to buy; 0 and -1 mean nothing.
# A dealer pays 0.3 of the price for what is brought back, so with the old one sold each step costs 500, 1,000, 1,500, 2,500, 4,000
# and 6,000. That follows the money a pilot has when the page starts to matter: the game starts with 500, the first three story
# missions pay 750, 3,500 and 5,000.
ICON = "equipicon_weaponupgrade"  # one for all: they differ by their names
MODULES = [
    ("tv_computer_mk1", "Log", "Ship's Computer Mk1", 500, LAWFUL, 0, -1, ICON,
     ["Every licensed captain has to keep a log. The Mk1 keeps it for you: where the ship has been, what it carried and what the "
      "voyage earned, in an account that not even its owner can alter. Pilots who study their own records tend to live longer than "
      "those who do not.",
      "* Switches on the Log page of the ship's computer. Each higher level adds a page to it."]),
    ("tv_computer_mk2", "Trade Routes", "Ship's Computer Mk2", 1150, LAWFUL, 0, -1, ICON,
     ["Developed by Ageira for the independent hauler, the Mk2 compares the prices of every market known to the ship and works out "
      "which cargo pays best for the time it takes. It has made more pilots rich than any weapon ever mounted on a hull.",
      "* Adds the Trade Routes page. It does all that the Mk1 does, so that one can be sold."]),
    ("tv_computer_mk3", "Map", "Ship's Computer Mk3", 1845, LAWFUL, 0, -1, ICON,
     ["The Mk3 plots a course across several systems at once, by Jump Gate and by Jump Hole, and displays it on a single chart. "
      "Survey crews on the Edge Worlds refuse to leave port with anything less.",
      "* Adds the Map page. It does all that the lower levels do, so the old one can be sold."]),
    ("tv_computer_mk4", "Reputation", "Ship's Computer Mk4", 3054, LAWFUL, 0, -1, ICON,
     ["First built for consular couriers, the Mk4 records who is at war with whom, who owes whom a favor, and how each of them "
      "regards the bearer. It cannot mend a poor reputation, but it does explain where one came from and what it would take to "
      "repair it.",
      "* Adds the Reputation page. It does all that the lower levels do, so the old one can be sold."]),
    ("tv_computer_mk5", "Black Market", "Ship's Computer Mk5", 4916, LAWFUL, 0, -1, ICON,
     ["From the outside it is a Mk4. What has been added has no manufacturer's mark and no serial number: it listens in on the "
      "channels used by fences and smugglers, and matches what they are paying against the patrols that would rather they did not. "
      "The dealer will tell you that it is for weather reports.",
      "* Adds the Black Market page. It does all that the lower levels do, so the old one can be sold."]),
    ("tv_computer_mk6", "Market", "Ship's Computer Mk6", 7475, LAWFUL, 0, -1, ICON,
     ["A brokerage in a box. The Mk6 follows supply and demand from one landing to the next and estimates which prices are about to "
      "move, a service for which the trading houses of New Tokyo charge a great deal more.",
      "* Adds the Market page. It does all that the lower levels do, so the old one can be sold."]),
]

STOCK = (10, 10)          # least and most on the shelf, as the game's own equipment has it
FIRST_TEXT = 101          # the first level's text number within our DLL; the others follow
DLL = "TVModules.dll"
ICONS = "equipment\\models\\commodities\\nn_icons\\"
CRATE = "equipment\\models\\commodities\\crates\\crate_grey.3db"
MATERIALS = "equipment\\models\\commodities\\commodities.mat"  # not in the install; the goods that name it work all the same

# The lines the game's own list of files needs: section of EXE\freelancer.ini, key, value. Each goes
# behind the last line of the same kind, so that nothing that is there already changes its number.
LINES = [
    ("Resources", "DLL", DLL),
    ("Data", "equipment", "equipment\\tv_equip.ini"),
    ("Data", "goods", "equipment\\tv_good.ini"),
    ("Data", "markets", "equipment\\tv_market.ini"),
]


# Sold at bases that have no equipment dealer too, so they do not show that there is one.
NOT_FROM_A_DEALER = {"ge_s_repair_01", "ge_s_battery_01"}


class PackError(Exception):
    pass


# ------------------------------------------------------------------------------------------------
# Reading an install
# ------------------------------------------------------------------------------------------------

def read_ini(path):
    """[(section, [(key, value), ...]), ...]: keys and sections in lower case, comments gone."""
    try:
        with open(path, "rb") as f:
            raw = f.read()
    except OSError as e:
        raise PackError("cannot read %s: %s" % (path, e.strerror))
    if raw[:4] == b"BINI":
        return read_bini(raw, path)
    sections = []
    for line in raw.decode("latin-1").splitlines():
        line = line.split(";")[0].strip()
        m = re.match(r"\[\s*(.+?)\s*\]", line)
        if m:
            sections.append((m[1].lower(), []))
        elif line and sections:
            key, _, value = line.partition("=")
            sections[-1][1].append((key.strip().lower(), value.strip()))
    return sections


def read_bini(raw, path):
    """The game's packed form of the same thing."""
    def text(at):
        end = raw.index(b"\0", table + at)
        return raw[table + at:end].decode("latin-1")
    try:
        table = struct.unpack_from("<I", raw, 8)[0]
        at, sections = 12, []
        while at < table:
            name, entries = struct.unpack_from("<HH", raw, at)
            at += 4
            sections.append((text(name).lower(), []))
            for _ in range(entries):
                key, count = struct.unpack_from("<HB", raw, at)
                at += 3
                values = []
                for _ in range(count):
                    kind = raw[at]
                    values.append(str(struct.unpack_from("<i", raw, at + 1)[0]) if kind == 1 else
                                  repr(struct.unpack_from("<f", raw, at + 1)[0]) if kind == 2 else
                                  text(struct.unpack_from("<I", raw, at + 1)[0]))
                    at += 5
                sections[-1][1].append((text(key).lower(), ", ".join(values)))
        return sections
    except (struct.error, ValueError, IndexError):
        raise PackError("%s is damaged" % path)


def value_of(entries, key):
    return next((v for k, v in entries if k == key), None)


class Install:
    """What the generator needs to know about a game, read and never written."""

    def __init__(self, folder):
        self.exe = os.path.join(folder, "EXE")
        main = read_ini(os.path.join(self.exe, "freelancer.ini"))
        path = next((v for s, e in main if s == "freelancer" for k, v in e if k == "data path"), "..\\DATA")
        self.data = os.path.normpath(os.path.join(self.exe, path.replace("\\", os.sep)))
        ours = {value.lower() for _, _, value in LINES}
        self.dlls = [v for s, e in main if s == "resources" for k, v in e if k == "dll" and v.lower() not in ours]
        self.slot = len(self.dlls) + 1  # resources.dll is number 0 without being listed

        def files(key):
            return [v for s, e in main if s == "data" for k, v in e if k == key and v.lower() not in ours]
        self.nicknames = {value_of(e, "nickname").lower()
                          for f in files("goods") + files("equipment") for _, e in read_ini(self.path(f)) if value_of(e, "nickname")}
        self.bases = {value_of(e, "nickname").lower()
                      for f in files("universe") for s, e in read_ini(self.path(f)) if s == "base" and value_of(e, "nickname")}
        category = {value_of(e, "nickname").lower(): (value_of(e, "category") or "").lower()
                    for f in files("goods") for s, e in read_ini(self.path(f)) if s == "good" and value_of(e, "nickname")
                    and value_of(e, "nickname").lower() not in NOT_FROM_A_DEALER}
        self.sells = {"equipment": set(), "commodity": set()}  # bases with something of that sort on the shelf
        for f in files("markets"):
            for s, e in read_ini(self.path(f)):
                base = value_of(e, "base")
                if s != "basegood" or base is None:
                    continue
                for k, v in e:
                    field = [x.strip() for x in v.split(",")]
                    if k == "marketgood" and len(field) > 5 and field[5] == "0" and category.get(field[0].lower()) in self.sells:
                        self.sells[category[field[0].lower()]].add(base.lower())

    def path(self, name):
        return os.path.join(self.data, name.replace("\\", os.sep))


# ------------------------------------------------------------------------------------------------
# What the pack consists of
# ------------------------------------------------------------------------------------------------

def create_id(name):
    """The number the game keeps a nickname as, in a save game for one."""
    table = []
    for i in range(256):
        x = i
        for _ in range(8):
            x = (x >> 1) ^ (0xA001 << 14) if x & 1 else x >> 1
        table.append(x)
    h = 0
    for c in name.lower().encode("latin-1"):
        h = (h >> 8) ^ table[(h ^ c) & 0xFF]
    h = struct.unpack("<I", struct.pack(">I", h))[0]
    return (h >> 2) | 0x80000000


def check(install, modules, kind):
    """Everything that would only show in the game: said here, before a file is written."""
    wrong = []
    if kind not in KINDS:
        raise PackError("KIND is '%s'; it can be %s" % (kind, ", ".join(sorted(KINDS))))
    trader = "commodity" if kind == "commodity" else "equipment"
    for nick, _, name, price, bases, _, _, icon, _ in modules:
        if nick.lower() in install.nicknames:
            wrong.append("%s: the install has an item of that nickname already" % nick)
        if price <= 0:
            wrong.append("%s: a price of 0 hides the item and is said to crash the dealer" % nick)
        if not name:
            wrong.append("%s: no name" % nick)
        if len(set(bases)) != len(bases):
            wrong.append("%s: a base is listed twice" % nick)
        for base in bases:
            if base not in install.bases:
                wrong.append("%s: there is no base %s in this install" % (nick, base))
            elif base not in install.sells[trader]:
                wrong.append("%s: %s sells no %s, so nobody there could sell the module" % (nick, base, trader))
        for file in (ICONS + icon + ".3db", CRATE):
            if not os.path.isfile(install.path(file)):
                wrong.append("%s: the install has no %s" % (nick, file))
    if wrong:
        raise PackError("\n".join(dict.fromkeys(wrong)))


KINDS = {
    "armor": ("Armor", ["hit_pts_scale = 1", "volume = 0", "mass = 1", "lootable = false"]),
    "repair_droid": ("RepairDroid", ["repair_rate = 0", "volume = 0", "mass = 1", "lootable = false"]),
    "commodity": ("Commodity", ["units_per_container = 1", "pod_appearance = cargopod_grey", "loot_appearance = lootcrate_grey",
                                "decay_per_second = 0", "volume = 0", "hit_pts = 250"]),
}


def equipment_file(modules, kind, slot):
    section, lines = KINDS[kind]
    out = ["; TradeView: the ship's computer, in six levels. Written by pack\\make_pack.py."]
    for i, m in enumerate(modules):
        number = slot * 65536 + FIRST_TEXT + i
        out += ["", "[%s]" % section, "nickname = " + m[0], "ids_name = %d" % number, "ids_info = %d" % number] + lines
    return "\n".join(out) + "\n"


def goods_file(modules, kind, slot):
    out = ["; TradeView: what the ship's computer costs."]
    for i, m in enumerate(modules):
        number = slot * 65536 + FIRST_TEXT + i
        out += ["", "[Good]", "nickname = " + m[0], "equipment = " + m[0],
                "category = " + ("commodity" if kind == "commodity" else "equipment"), "price = %d" % m[3],
                "item_icon = " + ICONS + m[7] + ".3db", "combinable = false",
                "ids_name = %d" % number, "ids_info = %d" % number,
                "shop_archetype = " + CRATE, "attachment_archetype = " + CRATE, "material_library = " + MATERIALS]
    return "\n".join(out) + "\n"


def market_file(modules):
    out = ["; TradeView: who sells the ship's computer. good, level, standing, stock from, stock to, 0 = sells, price factor"]
    for base in dict.fromkeys(b for m in modules for b in m[4]):
        out += ["", "[BaseGood]", "base = " + base]
        out += ["MarketGood = %s, %d, %g, %d, %d, 0, 1" % (m[0], m[5], m[6], STOCK[0], STOCK[1]) for m in modules if base in m[4]]
    return "\n".join(out) + "\n"


def card(name, paragraphs):
    text = "".join("<TEXT>%s</TEXT><PARA/><PARA/>" % escape(p) for p in paragraphs)
    return ('<?xml version="1.0" encoding="UTF-16"?><RDL><PUSH/><JUST loc="c"/><TRA bold="true"/><TEXT>%s</TEXT>'
            '<TRA bold="false"/><PARA/><JUST loc="l"/><PARA/>%s<POP/></RDL>' % (escape(name), text))


def texts_source(modules):
    """What the DLL is built from: the resource script, and the cards it takes in by their numbers."""
    cards = {FIRST_TEXT + i: b"\xff\xfe" + card(m[2], m[8]).encode("utf-16-le") for i, m in enumerate(modules)}
    script = ["LANGUAGE 9, 1", "STRINGTABLE", "BEGIN"]
    script += ['  %d, "%s"' % (FIRST_TEXT + i, m[2].replace('"', '""')) for i, m in enumerate(modules)]
    script += ["END"] + ['%d 23 "card%d.xml"' % (n, n) for n in cards]
    return "\n".join(script) + "\n", cards


def texts_dll(modules, say):
    """The names and descriptions as a DLL without code. Built only when a text has changed."""
    source, cards = texts_source(modules)
    mark = hashlib.sha256(source.encode("utf-8") + b"".join(cards.values())).hexdigest()
    kept, kept_mark = os.path.join(HERE, "prebuilt", DLL), os.path.join(HERE, "prebuilt", "texts.sha256")
    if os.path.isfile(kept) and os.path.isfile(kept_mark):
        with open(kept_mark) as f, open(kept, "rb") as d:
            if f.read().split() == [mark, hashlib.sha256(d.read()).hexdigest()]:
                with open(kept, "rb") as g:
                    return g.read()
    data = build_texts(source, cards)
    os.makedirs(os.path.dirname(kept), exist_ok=True)
    with open(kept, "wb") as f:
        f.write(data)
    with open(kept_mark, "w", newline="\n") as f:
        f.write(mark + "\n" + hashlib.sha256(data).hexdigest() + "\n")
    say("%s was built from the texts and kept in pack\\prebuilt" % DLL)
    return data


def build_texts(source, cards):
    """The DLL, built here and now. The same tools make the same bytes of the same texts: /BREPRO keeps the time out of it."""
    rc = tool("rc.exe", "Windows Kits\\10\\bin\\10.*\\x86\\rc.exe")
    link = tool("link.exe", "Microsoft Visual Studio\\*\\*\\VC\\Tools\\MSVC\\*\\bin\\Hostx64\\x86\\link.exe")
    if not rc or not link:
        raise PackError("%s to build %s from its texts is not on this computer"
                        % (" and ".join(n for n, t in (("rc.exe (Windows SDK)", rc), ("link.exe (Visual Studio)", link)) if not t), DLL))
    with tempfile.TemporaryDirectory() as work:
        with open(os.path.join(work, "texts.rc"), "w", encoding="utf-8", newline="\n") as f:
            f.write("#pragma code_page(65001)\n" + source)
        for number, data in cards.items():
            with open(os.path.join(work, "card%d.xml" % number), "wb") as f:
                f.write(data)
        for command in ([rc, "/nologo", "/fo", "texts.res", "texts.rc"],
                        [link, "/nologo", "/DLL", "/NOENTRY", "/MACHINE:X86", "/BREPRO", "/OUT:" + DLL, "texts.res"]):
            done = subprocess.run(command, cwd=work, capture_output=True, text=True)
            if done.returncode:
                raise PackError("%s failed: %s" % (os.path.basename(command[0]), (done.stdout + done.stderr).strip()))
        with open(os.path.join(work, DLL), "rb") as f:
            return f.read()


def tool(name, where):
    """The newest one installed, else the one on the path."""
    found = [f for root in ("ProgramFiles(x86)", "ProgramFiles") for f in glob.glob(os.path.join(os.environ.get(root, "C:\\-"), where))]
    found.sort(key=lambda f: [int(x) for x in re.findall(r"\d+", f)])
    return found[-1] if found else shutil.which(name)


def make(game, out, modules=None, kind=None, say=print):
    """Reads the install and writes the pack. Returns {path within the pack: bytes}."""
    modules, kind = modules or MODULES, kind or KIND
    out, inside = os.path.realpath(out), os.path.realpath(game)
    if os.path.normcase(out + os.sep).startswith(os.path.normcase(inside + os.sep)):
        raise PackError("the output folder lies inside the install, which is only read")
    install = Install(game)
    check(install, modules, kind)
    files = contents(modules, kind, install.slot, texts_dll(modules, say))
    for name, data in files.items():
        path = os.path.join(out, name.replace("/", os.sep))
        os.makedirs(os.path.dirname(path), exist_ok=True)
        with open(path, "wb") as f:
            f.write(data)
    say("%d modules (%s), %d files, text DLL number %d: %s" % (len(modules), kind, len(files), install.slot, out))
    return files


def windows_lines(data):
    """The .bat files and the README: cmd.exe can misread a file whose lines end as on Unix, and an older Notepad shows it as one line.
    Everything else in the project has LF alone. .gitattributes keeps both sorts as they are."""
    return re.sub(rb"\r?\n", b"\r\n", data)


def contents(modules, kind, slot, dll):
    """{path within the pack: bytes}"""
    files = {
        "files/DATA/equipment/tv_equip.ini": equipment_file(modules, kind, slot),
        "files/DATA/equipment/tv_good.ini": goods_file(modules, kind, slot),
        "files/DATA/equipment/tv_market.ini": market_file(modules),
        "files/EXE/" + DLL: dll,
        "setup/lines.tsv": "section\tkey\tvalue\n" + "".join("%s\t%s\t%s\n" % line for line in LINES),
        "setup/modules.tsv": "nickname\thash\tpage\tname\tprice\tlevel\tstanding\tbases\n" + "".join(
            "%s\t%d\t%s\t%s\t%d\t%d\t%g\t%s\n" % (m[0], create_id(m[0]), m[1], m[2], m[3], m[5], m[6], " ".join(m[4])) for m in modules),
    }
    for name in ("Install modules.bat", "Remove modules.bat", "README.txt", "setup/modules.ps1"):
        with open(os.path.join(HERE, "player", name.replace("/", os.sep)), "rb") as f:
            files[name] = f.read() if name.endswith(".ps1") else windows_lines(f.read())
    return {name: data if isinstance(data, bytes) else data.encode("latin-1") for name, data in files.items()}


def compare(out, modules=None, kind=None, build=build_texts):
    """Whether the pack in that folder is what this script makes. [] if it is, else what is not. Only the number of the text DLL is
    taken from the pack: it is the install's, and Install modules.bat works it out anew in any case."""
    modules, kind = modules or MODULES, kind or KIND
    there = {}
    for folder, _, names in os.walk(out):
        for name in names:
            path = os.path.join(folder, name)
            with open(path, "rb") as f:
                there[os.path.relpath(path, out).replace(os.sep, "/")] = f.read()
    number = re.search(rb"(?m)^ids_name = (\d+)", there.get("files/DATA/equipment/tv_equip.ini", b""))
    wanted = contents(modules, kind, int(number[1]) // 65536 if number else 0, build(*texts_source(modules)))
    wrong = ["%s is not in it" % name for name in sorted(wanted.keys() - there.keys())]
    wrong += ["%s does not belong to it" % name for name in sorted(there.keys() - wanted.keys())]
    wrong += ["%s is not what %s" % (name, "is built from the texts" if name.endswith(DLL) else "this script makes")
              for name in sorted(wanted.keys() & there.keys()) if wanted[name] != there[name]]
    return wrong


def main():
    p = argparse.ArgumentParser(description="Makes TradeView's module pack from an install, which is only read.")
    what = p.add_mutually_exclusive_group(required=True)
    what.add_argument("--game", help="the folder that holds EXE and DATA")
    what.add_argument("--check", action="store_true", help="write nothing: is the pack what this script makes?")
    p.add_argument("--out", default=os.path.join(HERE, "TradeView-modules"), help="where the pack is written, or lies")
    a = p.parse_args()
    if a.check:
        try:
            wrong = compare(a.out)
        except PackError as e:
            sys.exit("The pack could not be checked.\n%s" % e)
        if wrong:
            sys.exit("The pack is not what make_pack.py makes:\n%s" % "\n".join("  " + one for one in wrong))
        print("The pack is what make_pack.py makes, %s built anew from its texts and the same byte for byte" % DLL)
        return
    try:
        make(a.game, a.out)
    except PackError as e:
        sys.exit("Nothing was written.\n%s" % e)


if __name__ == "__main__":
    main()
