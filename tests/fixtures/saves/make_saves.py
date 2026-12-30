"""Writes the save games the tests read. Run from this folder: python make_saves.py

The files imitate what Freelancer writes to Accts\\SinglePlayer: a [Player] section with the
map's own "visit" list, and an [mPlayer] section that lists the systems entered, the bases landed
on and the jump holes found, each by the hash of its nickname. The nicknames are those of the
hand-made install in ..\\mini.

The pilot-*.fl files say more about the player: name, ship, cargo, standing with the factions,
locked gates, kills, missions. They also have sections with keys of the same names that are about
something else, as the real files do.

The log-*.fl files are one pilot's saves over an evening, for the pilot's log and the history: the same
kind of save with the time played, kills, missions and a title in it, and with what tells the order they
were made in. The last three are what AutoSave.fl holds one after the other while the overlay test runs.
log-no-money.fl is log-later.fl by a pilot who has spent everything; the overlay test puts it in
AutoSave.fl's place for a moment. So it does with three more that differ from log-later.fl in one
thing each: log-40-left.fl, where a cargo has been paid for and 40 credits are left;
log-gate-closed.fl, where the only way from Beta to Gamma is closed to the pilot; and
log-hole-open.fl, where they have found the jump hole from Alpha to Gamma and it is open.
log-epsilon.fl is log-last.fl by a pilot who has been to Epsilon, which the game's own map never shows.
What happens in them is told where they are made.

The files in past\\ are the saves of one folder after some weeks of playing, for the history: a career
in which an older save was loaded and flown another way, and a second career begun after it. They have
everything of a real save that changes over a career: what is fitted, the game's own log, the map,
the two clocks, missions, damage. What happens in them is told at the bottom of this file. damaged\\
holds what is left of a save that was cut off. modules\\ holds three saves of a pilot who buys and sells the
computer's modules.

FLHDE writes these files as plain text; the original game scrambles them and puts "FLS1" in
front. Two files are written both ways.
"""

import datetime
import os

TABLE = []
for i in range(256):
    x = i
    for _ in range(8):
        x = (x >> 1) ^ (0xA001 << 14) if x & 1 else x >> 1
    TABLE.append(x)


def create_id(nickname):
    h = 0
    for c in nickname.lower().encode("latin-1"):
        h = (h >> 8) ^ TABLE[(h & 0xFF) ^ c]
    h = ((h >> 24) | ((h >> 8) & 0xFF00) | ((h << 8) & 0xFF0000) | ((h << 24) & 0xFF000000)) & 0xFFFFFFFF
    return (h >> 2) | 0x80000000


def scramble(plain):
    gene = b"Gene"
    return b"FLS1" + bytes(b ^ (((gene[i % 4] + i) % 256) | 0x80) for i, b in enumerate(plain))


def save(systems, bases, holes, where_system, where_base, objects_on_the_map):
    lines = ["", "[Player]", "descrip_strid = 0", "tstamp = 31154297, 2974221568", "name = Trent", "rank = 4",
             "house = -0.700000, li_n_grp", "house = 0.650000, li_p_grp", "money = 12345", "system = " + where_system]
    if where_base:
        lines.append("base = " + where_base)
    lines += ["ship_archetype = %u" % create_id("test_fighter"), "cargo = 2596081674, 12, , , 0"]
    lines += ["visit = %u, 41" % create_id(o) for o in objects_on_the_map]
    lines += ["visit = 2620, 65", "interface = 3", "",
              "[mPlayer]", "locked_gate = %u" % create_id("Aa01_to_Cc01_hole"), "can_dock = 2282106630",
              "vnpc = 2532469505, 2893612934, 0, 2"]
    lines += ["sys_visited = %u" % create_id(s) for s in systems]
    lines += ["base_visited = %u" % create_id(b) for b in bases]
    lines += ["holes_visited = %u" % create_id(h) for h in holes]
    lines += ["", "[StoryInfo]", "ship_bought = false", "Mission = Mission_13", "",
              "[Time]", "seconds = 4711.5", "",
              "[locked_gates]", "npc_locked_gate = %u" % create_id("Cc01_to_Dd01_hole"),
              "locked_gate = %u" % create_id("Aa01_to_Cc01_hole"), ""]
    return "\r\n".join(lines).encode("latin-1")


def hex_name(name):
    """The way the game writes the player's name: the hex digits of its UTF-16 code units."""
    return name.encode("utf-16-be").hex()


def docked_pilot():
    """A player docked at Beta Station, as the game writes it: everything by hash. The numbers are made up."""
    lines = ["", "[MarkObj]", "name = Before_The_Player", "system = Ee01", "money = 1", "",
             "[Player]", "descrip_strid = 1628", "", "tstamp = 31296496,884877014", "name = " + hex_name("Zo\u00eb"),
             "rank = 16", "house = -0.87294, li_n_grp", "house = 0.9, co_be_grp", "house = 4.31206e-005, gd_im_grp",
             "house = 0, fc_uk_grp", "money = 8462", "num_kills = 0", "num_misn_successes = 0", "",
             "voice = trent_voice", "com_body = 3144214861", "", "system = Bb01", "base = Bb01_01_Base", "",
             "ship_archetype = %u" % create_id("test_fighter"), "",
             "equip = %u, HpEngine01, 1" % create_id("test_engine_01"),
             "cargo = %u, 20, , , 0" % create_id("commodity_gold"),
             "cargo = %u, 5, , , 0" % create_id("commodity_engines"),
             "equip = %u, HpWeapon01, 1" % create_id("test_gun_01"),
             "cargo = %u, 1, , 0.618437, 0" % create_id("test_gun_01"),
             "cargo = %u, 3, , , 1" % create_id("no_such_thing"), "",
             "visit = %u, 65" % create_id("Aa01_01"), "log = 30005, 0", "", "interface = 3", "",
             "[mPlayer]", "locked_gate = %u" % create_id("Aa01_to_Cc01_hole"), "locked_gate = %u" % create_id("Bb01_to_Cc01"),
             "locked_gate = %u" % create_id("Dd01_01"),  # a station: story missions close those too
             "vnpc = 3176341570, 2306961223, 2, 0 ; Br04_01_Base, 0x89816f47", "can_dock = 1",
             "ship_type_killed = %u, 4" % create_id("test_fighter"), "ship_type_killed = 2917601664, 137",
             "rm_completed = 0, 14", "rm_completed = 1, 5", "rm_completed = 7, 4", "rm_failed = 4, 2",
             "total_cash_earned = 0.000000", "total_time_played = 30816.000000",
             "sys_visited = %u" % create_id("Bb01"), "base_visited = %u" % create_id("Bb01_01_Base"), "",
             "[MissionState]", "mission_accepted = 0", "", "[MsnSolarSave]", "name = A_Platform", "system = Cc01",
             "base = Cc01_01_Base", "rank = 99", "ship_archetype = 1", "cargo = %u, 77" % create_id("commodity_water"), "",
             "[StoryInfo]", "ship_bought = true", "Mission = Mission_04", "MissionNum = 14", "",
             "[Time]", "seconds = 38127.6", "total_time_played = 5", "",
             "[Group]", "nickname = li_n_grp", "rep = 0.91, li_n_grp", "house = 0.5, li_n_grp", "name = 1234",
             "ship_type_killed = 1, 1000", "locked_gate = %u" % create_id("Aa01_to_Bb01"), "",
             "[locked_gates]", "npc_locked_gate = %u" % create_id("Cc01_to_Dd01_hole"),
             "locked_gate = %u" % create_id("Aa01_to_Cc01_hole"), "locked_gate = %u" % create_id("Cc01_to_Aa01_hole"), ""]
    return "\r\n".join(lines).encode("latin-1")


def new_pilot():
    """A player in space, written by hand with nicknames, the way the game's own Restart.fl is."""
    lines = ["[Player]", "name = Trent", "rank = 0", "Description = NewPlayer", "", "money = 500", "",
             "system = Aa01", "pos = 1, 2, 3", "ship_archetype = Test_Fighter", "equip = test_engine_01, HpEngine01",
             "cargo = commodity_water, 12", "house = 0.65, li_n_grp", "",
             "[mPlayer]", "", "[StoryInfo]", "Mission = Mission_01a", "MissionNum = 1", "",
             "[locked_gates]", "locked_gate = %u   ;Aa01_to_Bb01" % create_id("Aa01_to_Bb01"), ""]
    return "\r\n".join(lines).encode("latin-1")


def stamp(day, clock):
    """When a save was made, as the game writes it: local time as a Windows file time, in two halves."""
    moment = datetime.datetime.strptime("2026-12-%02d %s" % (day, clock), "%Y-%m-%d %H:%M:%S")
    ticks = int((moment - datetime.datetime(1601, 1, 1)).total_seconds()) * 10000000
    return "%d,%d" % (ticks >> 32, ticks & 0xFFFFFFFF)


def later(plain, clock, seconds, kills, missions, rank=4, money=12345, title=None, navy=None, police=None, gold=0, failed=0, room=None, day=25):
    """The same save as made by a pilot who has come this far, at that time on 25 December (or another day)."""
    text = plain.decode("latin-1")

    def swap(old, new):
        nonlocal text
        assert text.count(old + "\r\n") == 1
        text = text.replace(old + "\r\n", "".join(line + "\r\n" for line in new))

    swap("rank = 4", ["rank = %d" % rank])
    swap("money = 12345", ["money = %d" % money])
    if title:  # the game writes one or the other: a number for a title of its own, or what the player typed
        swap("descrip_strid = 0", ["description = " + hex_name(title)])
    swap("can_dock = 2282106630", ["can_dock = 2282106630", "ship_type_killed = %u, %d" % (create_id("test_fighter"), kills),
                                   "rm_completed = 0, %d" % missions, "total_time_played = %f" % seconds]
         + (["rm_failed = 4, %d" % failed] if failed else []))
    # The two clocks. The game's own runs a little ahead of the time played, and the further the longer.
    swap("tstamp = 31154297, 2974221568", ["tstamp = " + stamp(day, clock)])
    swap("seconds = 4711.5", ["seconds = %g" % (seconds * 1.005 + 40)])
    if navy is not None:
        swap("house = -0.700000, li_n_grp", ["house = %f, li_n_grp" % navy])
    if police is not None:
        swap("house = 0.650000, li_p_grp", ["house = %f, li_p_grp" % police])
    if room:  # the pilot is walking about the base; without it the game made the save itself, as they left or landed
        swap("base = " + room[:-4] + "_Base", ["base = " + room[:-4] + "_Base", "location = %u" % create_id(room)])
    if gold:
        swap("cargo = 2596081674, 12, , , 0", ["cargo = 2596081674, 12, , , 0", "cargo = %u, %d, , , 0" % (create_id("commodity_gold"), gold)])
    return text.encode("latin-1")


# Landed on Planet Alpha and Beta Station only; the far side of the Alpha-Gamma hole was never seen.
two = save(["Aa01", "Bb01"], ["Aa01_01_Base", "Bb01_01_Base"], [], "Bb01", "Bb01_01_Base",
           ["Aa01_01", "Bb01_01", "Aa01_to_Bb01", "Bb01_to_Aa01", "Bb01_to_Cc01"])
# Later: all four bases, and the jump hole from Gamma to Delta (found from the Gamma side).
four = save(["Aa01", "Bb01", "Cc01", "Dd01"], ["Aa01_01_Base", "Bb01_01_Base", "Cc01_01_Base", "Dd01_01_Base"],
            ["Cc01_to_Dd01_hole"], "Dd01", "",
            ["Aa01_01", "Bb01_01", "Cc01_01", "Dd01_01", "Aa01_to_Bb01", "Bb01_to_Aa01", "Bb01_to_Cc01", "Cc01_to_Bb01"])
# Landed on Gamma Outpost, but the save does not list Gamma's system among those entered.
odd = save(["Aa01"], ["Aa01_01_Base", "Cc01_01_Base"], [], "Aa01", "Aa01_01_Base", ["Aa01_01"])
# What a new game starts from (Restart.fl): the sections are there, nothing is visited.
fresh = save([], [], [], "Aa01", "", [])
docked = docked_pilot()
# One evening: just started; the first base; short of money; then two-systems.fl and
# four-systems.fl again, further on in time; and last, level 5 and docked at Planet Alpha.
#
# As a history: "First flight" is made in space in Alpha. The first flight ends at Planet Alpha,
# where 30 gold are bought. The second goes to Beta Station with them, but a mission fails on the
# way, the gold is still aboard at the end of it, and the pilot thinks better of it: "Before the long
# haul" is gone back on, Save1a02.fl loaded again. Flown another way (no mission failed, the gold
# sold at Beta Station) it leads to log-now.fl. From there on to Delta, and back to Planet Alpha.
# The Navy thinks less and less of the pilot and turns hostile on the way to Beta Station; the Police
# think better of them and become friendly there.
evening = [("log-1.fl", later(save(["Aa01"], [], [], "Aa01", "", []), "15:15:00", 900, 0, 0, 0, 500, "First flight", navy=-0.4, police=0.5)),
           ("log-2.fl", later(save(["Aa01"], ["Aa01_01_Base"], [], "Aa01", "Aa01_01_Base", ["Aa01_01"]), "16:30:00", 5400, 3, 1, 2, 4700,
                              navy=-0.52, police=0.55, gold=30)),
           ("log-3.fl", later(two, "18:30:00", 12600, 9, 2, 4, 2260, "Before the long haul", navy=-0.58, police=0.5, gold=30, failed=1)),
           ("log-now.fl", later(two, "21:10:00", 14700, 12, 3, room="Bb01_01_Bar")),
           ("log-later.fl", later(four, "21:38:00", 16380, 14, 3)),
           ("log-last.fl", later(four.replace(b"system = Dd01", b"system = Aa01\r\nbase = Aa01_01_Base"), "22:15:00", 18600, 15, 4, 5, 25800))]
no_money = later(four, "21:38:00", 16380, 14, 3, money=0)
paid = later(four, "21:38:00", 16380, 14, 3, money=40)
shut, sees = b"locked_gate = %u\r\n", b"holes_visited = %u\r\n"
hole, found = create_id("Aa01_to_Cc01_hole"), sees % create_id("Cc01_to_Dd01_hole")
gate_closed = later(four.replace(b"[mPlayer]\r\n", b"[mPlayer]\r\n" + shut % create_id("Bb01_to_Cc01")), "21:38:00", 16380, 14, 3)
hole_open = later(four.replace(shut % hole, b"").replace(found, found + sees % hole), "21:38:00", 16380, 14, 3)
been = b"sys_visited = %u\r\n"
epsilon = evening[-1][1].replace(been % create_id("Dd01"), been % create_id("Dd01") + been % create_id("Ee01"))
assert epsilon != evening[-1][1]
# For the Market page: ten hours played, docked at Beta Station, and the 30 gold of log-2.fl sold there a moment ago. In this
# pilot's world (src/fldata/economy.h) Alpha is then short of water. tests/test_economy_data.cpp keeps an eye on both. They have been to
# no third base, or nothing would say where the gold was sold.
market = later(two, "03:05:00", 36000, 20, 5, 5, 9200, room="Bb01_01_Bar", day=26)
# A quarter of an hour before that, with the gold still aboard: for who remembers log-now.fl too, where that of log-2.fl was sold long since.
loaded = later(two, "02:48:00", 35000, 19, 5, 5, 4700, room="Bb01_01_Bar", gold=30, day=26)
# Not a save game at all.
other = b"[Something]\r\nelse = 1\r\n"

for name, data in (("two-systems.fl", two), ("two-systems-scrambled.fl", scramble(two)), ("four-systems.fl", four),
                   ("base-without-system.fl", odd), ("new-game.fl", fresh), ("not-a-save.fl", other),
                   ("pilot-docked.fl", docked), ("pilot-docked-scrambled.fl", scramble(docked)),
                   ("pilot-in-space.fl", new_pilot()), *evening, ("log-no-money.fl", no_money), ("log-40-left.fl", paid),
                   ("log-gate-closed.fl", gate_closed), ("log-hole-open.fl", hole_open),
                   ("log-epsilon.fl", epsilon), ("log-market.fl", market), ("log-loaded.fl", loaded)):
    with open(name, "wb") as out:
        out.write(data)
    print("%-28s %5d bytes" % (name, len(data)))


# --- past\ ---------------------------------------------------------------------------------------
# One pilot's weeks, on the hand-made install:
#
#   Aa01 ==gate== Bb01 ==gate== Cc01 --hole-- Dd01          (Aa01 --locked hole-- Cc01)
#
#   gold    (100):  Planet Alpha sells at 50;  Beta Station pays 150, Gamma Outpost 200, Delta Base 300
#   water    (20):  Beta Station sells at 10;  Planet Alpha pays 40, Delta Base 60


def faction_id(nickname):
    """The 16-bit number the game writes for a faction in [RandomMission] and in the map's list."""
    h = 0xFFFF
    for c in nickname.lower().encode("latin-1"):
        i = (h & 0xFF) ^ c
        x = i << 8
        for _ in range(8):
            x = ((x << 1) ^ 0x1021) & 0xFFFF if x & 0x8000 else (x << 1) & 0xFFFF
        h = (h >> 8) ^ x
    return h


def past(day, clock, played, seconds, money, system, base=None, room=True, title=None, story_title=None, rank=1, ship="test_fighter",
         fitted=(("test_engine_01", "HpEngine01"),), hold=(), standing=(("li_n_grp", 0.3), ("li_p_grp", 0.1), ("fc_b_grp", -0.5)),
         systems=("Aa01",), bases=("Aa01_01_Base",), holes=(), on_map=(), kills=(), done=(), failed=(), given_up=(), log=("30000, 0",),
         story=("Mission_01a", 2), accepted=None, job=None, parts=(), hull=None):
    lines = ["", "[Player]", "description = " + hex_name(title) if title else "descrip_strid = %d" % (story_title or 1628), "",
             "tstamp = " + stamp(day, clock), "name = " + hex_name("Trent"), "rank = %d" % rank]
    lines += ["house = %g, %s" % (value, faction) for faction, value in standing]
    lines += ["money = %d" % money, "num_kills = 0", "", "system = " + system]
    if base:
        lines.append("base = " + base)
        if room:
            lines.append("location = %u" % create_id(base[:-5] + "_Bar"))
    else:
        lines += ["pos = 100.5, -20, 3000", "rotate = 0, 90, 0"]
    lines.append("ship_archetype = %u" % create_id(ship))
    if hull is not None:
        lines.append("hull_status = %g" % hull)
    lines += ["collision_group = %s, %g" % part for part in parts]
    lines += ["equip = %u, %s, 1" % (create_id(item), where) for item, where in fitted]
    for load in hold:  # what, how many, condition where it is not new, 1 for a mission's
        item, count, condition, mission = tuple(load) + (None, 0)[len(load) - 2:]
        lines.append("cargo = %u, %d, , %s, %d" % (create_id(item), count, "%g" % condition if condition else "", mission))
    lines += ["visit = %u, %d" % (faction_id("li_n_grp"), 65)]
    lines += ["visit = %u, %d" % (create_id(name), flags) for name, flags in on_map]
    lines += ["log = " + line for line in log] + ["", "interface = 3", "", "[mPlayer]", "can_dock = %d" % (0 if accepted == 1 and not base else 1),
                                                    "can_tl = 1"]
    lines += ["ship_type_killed = %u, %d" % (create_id(name), count) for name, count in kills]
    lines += ["rm_completed = %d, %d" % pair for pair in done] + ["rm_aborted = %d, %d" % pair for pair in given_up]
    lines += ["rm_failed = %d, %d" % pair for pair in failed]
    lines += ["total_cash_earned = 0.000000", "total_time_played = %f" % played]
    lines += ["sys_visited = %u" % create_id(name) for name in systems] + ["base_visited = %u" % create_id(name) for name in bases]
    lines += ["holes_visited = %u" % create_id(name) for name in holes]
    if accepted is not None:
        lines += ["", "[MissionState]", "mission_accepted = %d" % accepted, "msn_offer = 21805"]
    if job:
        by, against, reward, where, at = job
        lines += ["", "[RandomMission]", "type = DestroyMission", "offer_group = %d" % faction_id(by), "offer_base = %u" % create_id(at),
                  "reward = %d" % reward, "rep_reward = 0.15", "rep_hit = -0.15", "difficulty = 0.25", "enemy_group = %d" % faction_id(against),
                  "dest_sys = %u" % create_id(where), "objective_pos = 1, 2, 3", "objective_zone = 77"]
    lines += ["", "[StoryInfo]", "ship_bought = false", "Mission = " + story[0], "MissionNum = %d" % story[1], "delta_worth = -1.000000", "",
              "[Time]", "seconds = %g" % seconds, "", "[Group]", "nickname = li_n_grp", "rep = 0.91, li_n_grp", "", "[locked_gates]",
              "locked_gate = %u" % create_id("Aa01_to_Cc01_hole"), "locked_gate = %u" % create_id("Cc01_to_Aa01_hole"), ""]
    return "\r\n".join(lines).encode("latin-1")


# What the game's own log holds, newest line first: the diary (30000 and on) stays, the rest goes with
# the next mission. The mission text is the way the game writes one: a text made of three others,
# each behind a memory address that differs from save to save (here 5293...).
DIARY = ["30030, 0", "30020, 0", "30010, 0", "30000, 0"]


def job_lines(address, reward, enemy_name):
    return "327681, 3, %d, 33, 0, 327682, 2, 3, 100, 0, %d, 100, 1, %d, 33, 1, 328132, 1, %d, 70, 0, %d, 33, 2, 327983, 0" % (
        address, reward, address + 32, enemy_name, address + 64)


GUN = ("test_gun_01", "HpWeapon01")
ENGINE = ("test_engine_01", "HpEngine01")
ALPHA_MAP = [("Aa01_01", 31), ("Aa01_to_Bb01", 1)]
BETA_MAP = ALPHA_MAP + [("Bb01_to_Aa01", 1), ("Bb01_to_Cc01", 1), ("Bb01_01", 31)]
GAMMA_MAP = BETA_MAP + [("Cc01_to_Bb01", 1), ("Cc01_01", 31), ("Cc01_to_Dd01_hole", 1)]

PAST = {
    # Docked at Planet Alpha, 5,000 credits, nothing in the hold.
    "a1-start.fl": past(1, "18:00:00", 600, 650.5, 5000, "Aa01", "Aa01_01_Base", title="Start", on_map=ALPHA_MAP),
    # Still there: 30 gold bought at 50.
    "a2-loaded.fl": past(1, "18:02:00", 700, 752, 3500, "Aa01", "Aa01_01_Base", title="Loaded", hold=[("commodity_gold", 30)], on_map=ALPHA_MAP),
    # In space in Beta: a story save. Two fighters destroyed, a gun picked up, the wing damaged.
    "a3-ambush.fl": past(1, "18:12:00", 1200, 1290, 3500, "Bb01", story_title=32005, hold=[("commodity_gold", 30), ("test_gun_01", 1, 0.75)],
                         systems=["Aa01", "Bb01"], on_map=ALPHA_MAP + [("Bb01_to_Aa01", 1)], kills=[("test_fighter", 2)], accepted=1,
                         log=["21825, 1, 21825, 115, 0", "30010, 0", "30000, 0"], parts=[("port_wing_lod1", 0.9)]),
    # Landed at Beta Station with all of it, and saved in the bar before anything was sold.
    "a4-beta.fl": past(1, "18:17:00", 1500, 1595, 5500, "Bb01", "Bb01_01_Base", title="Beta", hold=[("commodity_gold", 30), ("test_gun_01", 1, 0.75)],
                       systems=["Aa01", "Bb01"], bases=["Aa01_01_Base", "Bb01_01_Base"], on_map=BETA_MAP, kills=[("test_fighter", 2)],
                       done=[(7, 1)], log=["30020, 0", "21825, 1, 21825, 115, 0", "30010, 0", "30000, 0"], story=("No_Mission", 5), rank=2),
    # On to Gamma Outpost: 30 gold sold at Beta Station (4,500), 20 water bought there (200), the gun
    # fitted, a mission flown for 1,000. Standing moved, and the Bandits turned hostile.
    "a5-gamma.fl": past(1, "18:33:00", 2400, 2550, 10800, "Cc01", "Cc01_01_Base", hold=[("commodity_water", 20)], fitted=[ENGINE, GUN],
                        systems=["Aa01", "Bb01", "Cc01"], bases=["Aa01_01_Base", "Bb01_01_Base", "Cc01_01_Base"], on_map=GAMMA_MAP,
                        kills=[("test_fighter", 5)], done=[(7, 1), (0, 1)], story=("No_Mission", 5), rank=2, title="Gamma",
                        standing=[("li_n_grp", 0.3), ("li_p_grp", 0.22), ("fc_b_grp", -0.62), ("gd_z_grp", 0.001)],
                        log=["1231, 0", "327731, 1, 65598, 70, 0", job_lines(529301744, 1000, 65600), "30020, 0", "30010, 0", "30000, 0"]),
    # The save made at Beta Station loaded again and flown another way: back to Planet Alpha, the
    # gold still aboard, a mission failed. Played for less than the save at Gamma Outpost.
    "b1-back-home.fl": past(2, "20:00:00", 1900, 2010, 5500, "Aa01", "Aa01_01_Base", title="Back home",
                            hold=[("commodity_gold", 30), ("test_gun_01", 1, 0.75)], systems=["Aa01", "Bb01"],
                            bases=["Aa01_01_Base", "Bb01_01_Base"], on_map=BETA_MAP, kills=[("test_fighter", 3)], done=[(7, 1)],
                            failed=[(4, 1)], log=["30020, 0", "30010, 0", "30000, 0"], story=("No_Mission", 5), rank=2),
    # Further than Gamma Outpost by the clock, and still never been there. A mission taken, not flown yet.
    "b2-new-job.fl": past(2, "20:20:00", 3000, 3130, 7900, "Bb01", "Bb01_01_Base", title="New job", hold=[("commodity_water", 10)],
                          fitted=[ENGINE], systems=["Aa01", "Bb01"], bases=["Aa01_01_Base", "Bb01_01_Base"], on_map=BETA_MAP,
                          kills=[("test_fighter", 3)], done=[(7, 1)], failed=[(4, 1)], story=("Mission_02", 8), rank=3,
                          log=[job_lines(545310432, 1500, 65600)] + DIARY,
                          job=("li_p_grp", "fc_b_grp", 1500, "Aa01", "Bb01_01_Base")),
    # Nothing has shrunk since, and nothing has changed but the clocks: saved again half a minute on, by the game (no room),
    # as when the player leaves the game at a base.
    "b3-idle.fl": past(2, "20:20:30", 3030, 3160.4, 7900, "Bb01", "Bb01_01_Base", room=False, hold=[("commodity_water", 10)],
                       fitted=[ENGINE], systems=["Aa01", "Bb01"], bases=["Aa01_01_Base", "Bb01_01_Base"], on_map=BETA_MAP,
                       kills=[("test_fighter", 3)], done=[(7, 1)], failed=[(4, 1)], story=("Mission_02", 8), rank=3,
                       log=[job_lines(561509408, 1500, 65600)] + DIARY,
                       job=("li_p_grp", "fc_b_grp", 1500, "Aa01", "Bb01_01_Base")),
    # A second career, begun the day before the pilot went back to the first one. Its early saves have
    # been to the same places, and the same story save comes round again.
    "z1-new-game.fl": past(1, "21:00:00", 630, 660, 500, "Aa01", "Aa01_01_Base", room=False, on_map=ALPHA_MAP[:1]),
    "z2-ambush-again.fl": past(1, "21:20:00", 1700, 1735, 500, "Bb01", story_title=32005, systems=["Aa01", "Bb01"],
                               on_map=ALPHA_MAP + [("Bb01_to_Aa01", 1)], kills=[("test_fighter", 2)], accepted=1,
                               log=["21825, 1, 21825, 115, 0", "30010, 0", "30000, 0"]),
}

whole = PAST["a5-gamma.fl"]
DAMAGED = {
    "cut-in-the-lists.fl": whole[:whole.index(b"base_visited")],  # what was visited is missing or half there
    "cut-before-the-lists.fl": whole[:whole.index(b"[mPlayer]")],
    "empty.fl": b"",
    "whole.fl": whole,
}

# modules\: the pilot of log-now.fl, log-later.fl and log-last.fl in an install that has the ship's computer
# (..\modules): first with Mk1 fitted, then with Mk3 in the hold as well, and last with that one sold again. The
# hardpoint is empty, as it is for what sits inside a ship.
def with_modules(plain, fitted=(), held=()):
    cargo = b"cargo = 2596081674, 12, , , 0\r\n"
    assert plain.count(cargo) == 1
    lines = ["equip = %u, , 1" % create_id(m) for m in fitted] + ["cargo = %u, 1, , , 0" % create_id(m) for m in held]
    return plain.replace(cargo, cargo + "".join(line + "\r\n" for line in lines).encode("latin-1"))


SAID = dict(evening)
MODULES = {
    "1-recorder-fitted.fl": with_modules(SAID["log-now.fl"], fitted=["tv_computer_mk1"]),
    "2-nav-in-the-hold.fl": with_modules(SAID["log-later.fl"], fitted=["tv_computer_mk1"], held=["tv_computer_mk3"]),
    "3-nav-sold-again.fl": with_modules(SAID["log-last.fl"], fitted=["tv_computer_mk1"]),
}

for folder, files in (("past", PAST), ("damaged", DAMAGED), ("modules", MODULES)):
    os.makedirs(folder, exist_ok=True)
    for name, data in files.items():
        with open(os.path.join(folder, name), "wb") as out:
            out.write(data)
        print("%-28s %5d bytes" % (folder + "\\" + name, len(data)))
