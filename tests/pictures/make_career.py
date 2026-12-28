"""Writes the save games behind the wiki's pictures. Run from this folder: python make_career.py

The pilot is made up, and so is all that happens to them. Unlike the saves in ..\\fixtures\\saves these
name places, goods and ships of Freelancer: HD Edition, since the pictures are taken with an install's
own data (scripts\\take-pictures.ps1). Nobody's save game was used.

What happens: two evenings of honest work round New York, for the police, the Navy and the shipping
companies, in a Starflier and then in a Rhino. Then a landing at Rochester Base, a job for the Junkers
and a bribe for the Rogues; and from there on Cardamine, and one patrol of the Navy after the other. At
the end the Navy is close to being hostile, and the pilot is on Planet Manhattan with money in hand.

The format is that of make_saves.py, which says more about it. Prices, and how far a deed moves a
standing, are those of the game's files and stand here as numbers, so that no install is needed.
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


def faction_id(nickname):
    h = 0xFFFF
    for c in nickname.lower().encode("latin-1"):
        i = (h & 0xFF) ^ c
        x = i << 8
        for _ in range(8):
            x = ((x << 1) ^ 0x1021) & 0xFFFF if x & 0x8000 else (x << 1) & 0xFFFF
        h = (h >> 8) ^ x
    return h


NAVY, SECURITY, POLICE, JUNKERS, ROGUES, OUTCASTS, HACKERS, XENOS = (
    "li_n_grp", "li_lsf_grp", "li_p_grp", "fc_j_grp", "fc_lr_grp", "fc_ou_grp", "fc_lh_grp", "fc_x_grp")
AGEIRA, DEEP_SPACE, INTERSPACE, UNIVERSAL, SYNTH, CRYER, HUNTERS = (
    "co_vr_grp", "co_me_grp", "co_ic_grp", "co_ss_grp", "co_ni_grp", "co_hsp_grp", "gd_bh_grp")

# A new pilot's standings, but for a Navy and a police that have yet to be won over.
STANDING = {
    NAVY: 0.36, SECURITY: 0.40, POLICE: 0.30, "br_n_grp": 0.0, "br_p_grp": 0.0, "ku_n_grp": 0.0, "ku_p_grp": 0.0, "rh_n_grp": 0.0,
    "rh_p_grp": 0.0, "co_alg_grp": 0.0, "co_be_grp": 0.0, "br_m_grp": 0.0, "co_nws_grp": 0.0, CRYER: 0.0, INTERSPACE: 0.35,
    "co_khc_grp": -0.3, "co_kt_grp": -0.3, "rh_m_grp": 0.0, DEEP_SPACE: 0.35, SYNTH: 0.35, "co_os_grp": 0.0, "co_rs_grp": -0.3,
    "co_shi_grp": -0.3, UNIVERSAL: 0.35, "co_ti_grp": 0.0, AGEIRA: 0.35, "fc_bd_grp": -0.3, "fc_b_grp": -0.3, "fc_c_grp": -0.65,
    "fc_fa_grp": -0.3, "fc_g_grp": -0.3, "fc_gc_grp": -0.3, "fc_h_grp": -0.3, JUNKERS: -0.1, HACKERS: -0.65, ROGUES: -0.55,
    "fc_lwb_grp": -0.3, "fc_m_grp": -0.65, OUTCASTS: -0.5, "fc_rh_grp": -0.65, "fc_or_grp": 0.0, "fc_u_grp": -0.65, XENOS: -0.65,
    "gd_gm_grp": 0.0, "fc_n_grp": -0.65, "gd_im_grp": 0.0, "gd_z_grp": 0.0, HUNTERS: 0.0,
}

# How one deed moves the standings: a ship of theirs destroyed, a job done for them.
DESTROYED = {
    ROGUES: {ROGUES: -0.018, OUTCASTS: -0.0063, HACKERS: -0.0063, NAVY: 0.0045, SECURITY: 0.0045, POLICE: 0.0045, INTERSPACE: 0.0045,
             UNIVERSAL: 0.0045, XENOS: 0.0045, DEEP_SPACE: 0.0036, CRYER: 0.0027, JUNKERS: -0.0027, HUNTERS: 0.0027},
    XENOS: {XENOS: -0.0084, NAVY: 0.0038, SECURITY: 0.0038, POLICE: 0.0038, HUNTERS: 0.0025, AGEIRA: 0.0021, OUTCASTS: 0.0021, ROGUES: 0.0021},
    NAVY: {NAVY: -0.03, XENOS: 0.0135, SECURITY: -0.012, OUTCASTS: 0.012, POLICE: -0.0105, HACKERS: 0.0105, SYNTH: -0.009, UNIVERSAL: -0.009,
           DEEP_SPACE: -0.0083, AGEIRA: -0.0075, INTERSPACE: -0.0075, CRYER: -0.0075, ROGUES: 0.0075, "co_os_grp": -0.006},
}
JOB = {
    POLICE: {POLICE: 0.0896, XENOS: -0.0403, SECURITY: 0.0358, OUTCASTS: -0.0358, NAVY: 0.0314, HACKERS: -0.0314, DEEP_SPACE: 0.0224,
             AGEIRA: 0.0224, SYNTH: 0.0224, INTERSPACE: 0.0224, UNIVERSAL: 0.0224, CRYER: 0.0224, "co_os_grp": 0.0224, ROGUES: -0.0224, JUNKERS: -0.009},
    AGEIRA: {AGEIRA: 0.1101, HACKERS: -0.0385, NAVY: 0.0275, SECURITY: 0.0275, POLICE: 0.0275, DEEP_SPACE: 0.0275, INTERSPACE: 0.0275,
             XENOS: -0.0275, UNIVERSAL: 0.0165, ROGUES: -0.011},
    UNIVERSAL: {UNIVERSAL: 0.1195, NAVY: 0.0358, SECURITY: 0.0358, HACKERS: -0.0358, POLICE: 0.0299, ROGUES: -0.0299, INTERSPACE: 0.0239,
                XENOS: -0.0239, AGEIRA: 0.0179, OUTCASTS: -0.0179, DEEP_SPACE: 0.012, CRYER: 0.012},
    JUNKERS: {JUNKERS: 0.1381, "fc_h_grp": -0.0276, "fc_c_grp": 0.0207, OUTCASTS: 0.0207, ROGUES: 0.0207, POLICE: -0.0138, "fc_rh_grp": 0.0138,
              "fc_m_grp": 0.0138, XENOS: -0.0138, NAVY: -0.0069, SECURITY: -0.0069},
    ROGUES: {ROGUES: 0.14, OUTCASTS: 0.049, HACKERS: 0.049, NAVY: -0.035, SECURITY: -0.035, POLICE: -0.035, "co_shi_grp": -0.035,
             "co_kt_grp": -0.035, INTERSPACE: -0.035, UNIVERSAL: -0.035, XENOS: -0.035, DEEP_SPACE: -0.028, "co_rs_grp": -0.028, JUNKERS: 0.021,
             "fc_u_grp": 0.021, HUNTERS: -0.021, AGEIRA: -0.014, SYNTH: -0.014},
}

MANHATTAN, PITTSBURGH, NORFOLK, ROCHESTER = "Li01_01_Base", "Li01_02_Base", "Li01_07_Base", "Li01_13_Base"
LOS_ANGELES, ALCATRAZ = "Li02_01_Base", "Li02_06_Base"
DENVER, PUEBLO = "Li03_01_Base", "Li03_04_Base"
HOUSTON = "Li04_01_Base"

CONSUMER, BORON, PHARMA, ALLOY, CARDAMINE, DIAMONDS = (
    "commodity_consumer_goods", "commodity_boron", "commodity_pharm", "commodity_super_alloys", "commodity_cardamine", "commodity_diamonds")
PRICE = {
    (MANHATTAN, CONSUMER): 66, (PITTSBURGH, CONSUMER): 72, (PITTSBURGH, BORON): 120, (NORFOLK, BORON): 155, (PUEBLO, BORON): 167,
    (MANHATTAN, PHARMA): 120, (PITTSBURGH, PHARMA): 144, (LOS_ANGELES, PHARMA): 144, (PUEBLO, ALLOY): 120, (DENVER, ALLOY): 132, (NORFOLK, ALLOY): 180,
    (ROCHESTER, CARDAMINE): 1409, (ALCATRAZ, CARDAMINE): 1049, (MANHATTAN, CARDAMINE): 1500, (HOUSTON, CARDAMINE): 1319,
    (HOUSTON, DIAMONDS): 857, (MANHATTAN, DIAMONDS): 990,
}
NANOBOTS, BATTERY, TURRET = "ge_s_repair_01", "ge_s_battery_01", "li_turret01_mark02"
EQUIPMENT_PRICE = {NANOBOTS: 200, BATTERY: 200, TURRET: 1830}

# What a ship has built in and fitted, how much it holds, and what it costs.
SHIPS = {
    "ge_fighter": (20, 5400, ["hdd_eng_gf1", "hdd_pow_gf1", "ge_s_scanner_01", "ge_s_tractor_01", "shield01_mark01_lf", "LargeWhiteSpecial"]),
    "li_freighter": (80, 7250, ["hdd_eng_lfr", "hdd_pow_lfr", "ge_s_scanner_01", "ge_s_tractor_01", "shield01_mark01_fr", "LargeWhiteSpecial"]),
    "pi_freighter": (90, 16800, ["hdd_eng_pfr", "hdd_pow_pfr", "ge_s_scanner_01", "ge_s_tractor_01", "shield01_mark02_fr", "LargeWhiteSpecial"]),
}
HARDPOINT = ["HpEngine01", "HpCloak01", "", "", "HpShield01", "HpHeadlight"]
GATES = {
    "Li01": ["Li01_to_Li02", "Li01_to_Li03", "Li01_to_Li04", "Li01_to_Iw03"],
    "Li02": ["Li02_to_Li01", "Li02_to_Iw04", "Li02_to_Iw03"],
    "Li03": ["Li03_to_Li01", "Li03_to_Iw05", "Li03_to_Iw06"],
    "Li04": ["Li04_to_Li01", "Li04_to_Iw01", "Li04_to_Iw02"],
}


class Pilot:
    def __init__(self):
        self.clock = datetime.datetime(2026, 12, 5, 19, 40, 12)
        self.played = 1320.0
        self.money, self.rank = 2000, 1
        self.ship, self.guns = "ge_fighter", ["li_gun01_mark01", "li_gun01_mark01"]
        self.hold = {BATTERY: 6, NANOBOTS: 6}
        self.standing = dict(STANDING)
        self.system, self.base = "Li01", MANHATTAN
        self.systems, self.bases, self.holes = ["Li01"], [MANHATTAN], []
        self.kills, self.done, self.job = {}, {}, None
        self.made = 0

    def wait(self, minutes, seconds=0):
        self.played += minutes * 60 + seconds
        self.clock += datetime.timedelta(minutes=minutes, seconds=seconds + 9)

    def another_evening(self, day, clock):
        self.clock = datetime.datetime.strptime("2026-12-%02d %s" % (day, clock), "%Y-%m-%d %H:%M:%S")

    def pay(self, credits):
        self.money += credits
        assert self.money >= 0, (self.made, self.money)

    def buy(self, good, count):
        self.pay(-count * PRICE[self.base, good])
        self.hold[good] = self.hold.get(good, 0) + count
        assert sum(n for item, n in self.hold.items() if item.startswith("commodity")) <= SHIPS[self.ship][0], self.made

    def sell(self, good):
        self.pay(self.hold.pop(good) * PRICE[self.base, good])

    def buy_ship(self, ship):
        self.pay(int(0.8 * SHIPS[self.ship][1]) - SHIPS[ship][1])
        self.ship = ship

    def move(self, deed, times=1):
        for faction, by in deed.items():
            self.standing[faction] = max(-0.9, min(0.9, self.standing[faction] + by * times))

    def take_job(self, by, against, reward):
        self.job = (by, against, reward, self.system, self.base)

    def job_done(self):
        by, _, reward, _, _ = self.job
        self.pay(reward)
        self.move(JOB[by])
        self.done[0] = self.done.get(0, 0) + 1
        self.job = None

    def destroy(self, whose, ship, count):
        self.kills[ship] = self.kills.get(ship, 0) + count
        self.move(DESTROYED[whose], count)

    def jump(self, through, minutes):
        self.wait(minutes, 21)
        if through.endswith("_hole") and through not in self.holes:
            self.holes.append(through)
        self.system, self.base = through.split("_")[2].capitalize(), None
        if self.system not in self.systems:
            self.systems.append(self.system)
        self.save("after a jump")

    def land(self, base, minutes):
        self.wait(minutes, 34)
        self.base = base
        assert base.startswith(self.system)
        if base not in self.bases:
            self.bases.append(base)

    def save(self, why, title=None):
        """`title`: the player's own save, made in the bar. Without one the game made it: as they took off, or after a jump."""
        ticks = int((self.clock - datetime.datetime(1601, 1, 1)).total_seconds()) * 10000000
        lines = ["", "[Player]", "description = " + title.encode("utf-16-be").hex() if title else "descrip_strid = 1628", "",
                 "tstamp = %d,%d" % (ticks >> 32, ticks & 0xFFFFFFFF), "name = " + "Trent".encode("utf-16-be").hex(), "rank = %d" % self.rank]
        lines += ["house = %.6g, %s" % (value, faction) for faction, value in self.standing.items()]
        lines += ["money = %d" % self.money, "num_kills = 0", "", "system = " + self.system]
        if self.base:
            lines.append("base = " + self.base)
            if title:
                lines.append("location = %u" % create_id(self.base[:-5] + "_Bar"))
        else:
            lines += ["pos = 1200.5, 0, -30800", "rotate = 0, 90, 0"]
        lines.append("ship_archetype = %u" % create_id(self.ship))
        built_in = list(zip(SHIPS[self.ship][2], HARDPOINT)) + [(gun, "HpWeapon0%d" % (i + 1)) for i, gun in enumerate(self.guns)]
        lines += ["equip = %u, %s, 1" % (create_id(item), where) for item, where in built_in]
        lines += ["cargo = %u, %d, , , 0" % (create_id(item), count) for item, count in self.hold.items()]
        lines += ["visit = %u, 65" % faction_id(NAVY)]
        seen = [gate for system in self.systems for gate in GATES[system]] + self.holes + [base[:-5] for base in self.bases]
        lines += ["visit = %u, %d" % (create_id(name), 41) for name in seen]
        lines += ["log = 30000, 0", "", "interface = 3", "", "[mPlayer]", "can_dock = 1", "can_tl = 1"]
        lines += ["ship_type_killed = %u, %d" % (create_id(name), count) for name, count in self.kills.items()]
        lines += ["rm_completed = %d, %d" % pair for pair in self.done.items()]
        lines += ["total_cash_earned = 0.000000", "total_time_played = %f" % self.played]
        lines += ["sys_visited = %u" % create_id(name) for name in self.systems] + ["base_visited = %u" % create_id(name) for name in self.bases]
        lines += ["holes_visited = %u" % create_id(name) for name in self.holes]
        if self.job:
            by, against, reward, where, at = self.job
            lines += ["", "[RandomMission]", "type = DestroyMission", "offer_group = %d" % faction_id(by), "offer_base = %u" % create_id(at),
                      "reward = %d" % reward, "rep_reward = 0.15", "rep_hit = -0.15", "difficulty = 0.25", "enemy_group = %d" % faction_id(against),
                      "dest_sys = %u" % create_id(where), "objective_pos = 1, 2, 3", "objective_zone = 77"]
        lines += ["", "[StoryInfo]", "ship_bought = true", "Mission = No_Mission", "MissionNum = 41", "delta_worth = -1.000000", "",
                  "[Time]", "seconds = %g" % (self.played * 1.004 + 30), "", "[locked_gates]", ""]
        self.made += 1
        name = "%02d-%s.fl" % (self.made, (title or why).lower().replace(" ", "-").replace(",", ""))
        with open(os.path.join("saves", name), "wb") as out:
            out.write("\r\n".join(lines).encode("latin-1"))
        print("%-34s %s  level %2d  %6d credits  Navy %5.2f  police %5.2f  Rogues %5.2f  Junkers %5.2f" % (
            name, self.clock.strftime("%d %b %H:%M"), self.rank, self.money, self.standing[NAVY], self.standing[POLICE], self.standing[ROGUES], self.standing[JUNKERS]))

    def take_off(self):
        self.wait(2, 10)
        self.save("off from " + self.base[:-5].lower())


os.makedirs("saves", exist_ok=True)
for old in os.listdir("saves"):
    os.remove(os.path.join("saves", old))

p = Pilot()
p.save("", "A new start")
# The first evening, in a Starflier.
p.buy(CONSUMER, 20)
p.take_job(POLICE, ROGUES, 1800)
p.take_off()
p.destroy(ROGUES, "pi_fighter", 4)
p.job_done()
p.land(PITTSBURGH, 15)
p.sell(CONSUMER)
p.rank = 2
p.buy(BORON, 20)
p.take_off()
p.destroy(ROGUES, "pi_fighter", 1)
p.land(NORFOLK, 9)
p.sell(BORON)
p.take_job(UNIVERSAL, ROGUES, 2600)
p.take_off()
p.destroy(ROGUES, "pi_fighter", 5)
p.job_done()
p.land(MANHATTAN, 19)
p.rank = 3
p.buy_ship("li_freighter")
p.buy(PHARMA, 28)
p.save("", "First freighter")
# The second: the hold is larger, and so is the way.
p.another_evening(6, "20:05:40")
p.take_off()
p.land(PITTSBURGH, 8)
p.sell(PHARMA)
p.take_job(AGEIRA, XENOS, 2400)
p.buy(BORON, 33)
p.take_off()
p.jump("Li01_to_Li03", 7)
p.destroy(XENOS, "ge_fighter", 6)
p.job_done()
p.land(PUEBLO, 12)
p.sell(BORON)
p.rank = 4
p.buy(ALLOY, 66)
p.take_off()
p.jump("Li03_to_Li01", 8)
p.land(NORFOLK, 6)
p.sell(ALLOY)
p.pay(-2 * EQUIPMENT_PRICE[TURRET])
p.guns += [TURRET, TURRET]
p.rank = 5
p.take_job(POLICE, XENOS, 3200)
p.take_off()
p.jump("Li01_to_Li03", 6)
p.destroy(XENOS, "ge_fighter", 5)
p.job_done()
p.land(DENVER, 14)
p.buy(ALLOY, 80)
p.take_off()
p.jump("Li03_to_Li01", 7)
p.land(NORFOLK, 5)
p.sell(ALLOY)
p.rank = 6
p.save("", "Honest work")
# A week later: Rochester Base, and the other side of the law.
p.another_evening(12, "21:12:05")
p.take_off()
p.land(ROCHESTER, 17)
p.take_job(JUNKERS, NAVY, 5200)
p.pay(-6500)  # the bribe
p.standing[ROGUES] = -0.12
p.take_off()
p.destroy(NAVY, "li_fighter", 7)
p.destroy(NAVY, "li_elite", 3)
p.job_done()
p.land(ROCHESTER, 18)
p.buy(CARDAMINE, 10)
p.rank = 7
p.take_off()
p.land(MANHATTAN, 14)
p.sell(CARDAMINE)
p.buy(PHARMA, 78)
p.save("", "The other side")
p.another_evening(13, "19:31:50")
p.take_off()
p.jump("Li01_to_Li02", 6)
p.land(LOS_ANGELES, 9)
p.sell(PHARMA)
p.take_off()
p.land(ALCATRAZ, 13)
p.buy_ship("pi_freighter")
p.rank = 8
p.buy(CARDAMINE, 6)
p.take_job(ROGUES, NAVY, 6400)
p.take_off()
p.destroy(NAVY, "li_fighter", 8)
p.destroy(NAVY, "li_elite", 4)
p.job_done()
p.jump("Li02_to_Li04_hole", 12)
p.land(HOUSTON, 8)
p.sell(CARDAMINE)
p.rank = 9
p.buy(DIAMONDS, 17)
p.take_off()
p.jump("Li04_to_Li01", 6)
p.land(MANHATTAN, 5)
p.sell(DIAMONDS)
p.save("", "Diamonds")
# The last evening: to California and back.
p.another_evening(20, "20:22:31")
p.take_off()
p.jump("Li01_to_Li02", 6)
p.land(ALCATRAZ, 14)
p.buy(CARDAMINE, 16)
p.take_job(ROGUES, NAVY, 7800)
p.take_off()
p.destroy(NAVY, "li_fighter", 9)
p.destroy(NAVY, "li_elite", 4)
p.job_done()
p.jump("Li02_to_Li04_hole", 11)
p.hold[NANOBOTS] += 3
p.jump("Li04_to_Li01_hole", 9)
p.land(MANHATTAN, 7)
p.sell(CARDAMINE)
p.rank = 10
p.buy(PHARMA, 60)
p.wait(3)
p.save("", "Cardamine delivered")
