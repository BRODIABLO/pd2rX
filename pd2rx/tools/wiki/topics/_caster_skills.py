"""Caster skill pages: per-level numbers from skills.txt and missiles.txt (BRODIABLO/Diablo#2071).

A page is one entry of `PAGES` and a module `caster_skills[_<part>].py` with `ORDER` and `build`. A row is
(label, rounding, value at level n); a `hard` row is read at hard levels 0 to 20.
"""

import re

import item_database as db

from .. import markup, source
from ..properties import num
from .druid_elemental import PER_FRAME, described, differing_level, MISSILE_LEVELS, same_bonus, scaled, synergies, wiki_tables

ROUNDING = {
    "floor": lambda v: int(v + 1e-9 if v >= 0 else v - 1e-9),
    "halfup": lambda v: int(v + 0.5),
    "dec": lambda v: round(v, 3),
    "cut": lambda v: int(v * 10 + 1e-9) / 10,  # as the game's tooltips do
}


def yards(subtiles):
    return subtiles * 2 / 3


class Skill:
    """A skill's table rows and the formulas its values use."""

    def __init__(self, row, missiles, monsters=None, gen=None):
        self.row, self.missiles, self.gen = row, missiles, gen
        self.monsters = monsters or {}

    def other(self, name):
        """Another skill, by its name in skills.txt."""
        row = next(r for r in self.gen.tables.table("skills") if r["skill"] == name)
        return Skill(row, self.missiles, self.monsters, self.gen)

    @property
    def monster(self):
        return self.monsters[self.row["summon"].lower()]

    def dm(self, low, high, n):
        """The diminishing-returns value between Param<low> and Param<high>."""
        a, b = self.value(f"Param{low}"), self.value(f"Param{high}")
        return min(a + int((b - a) * int(110 * n / (n + 6)) / 100), b)

    def value(self, column):
        return db.number(self.row[column])

    def ln(self, first, n):
        """Param<first> at level 1, plus Param<first + 1> per further level."""
        return self.value(f"Param{first}") + self.value(f"Param{first + 1}") * (n - 1)

    def damage(self, column, n, times=1):
        stem = {"EMin": "EMinLev", "EMax": "EMaxLev", "MinDam": "MinLevDam", "MaxDam": "MaxLevDam"}[column]
        return scaled(self.row, column, stem, n) * times

    def missile_damage(self, name, column, n, times):
        row = self.missiles[name]
        stem = {"EMin": "MinELev", "EMax": "MaxELev"}[column]
        return scaled(row, column, stem, n) * times

    def length(self, n):
        """Cold or freeze length in seconds: ELen, and ELevLen per level of 2-8, 9-16 and 17 and up."""
        frames = self.value("ELen")
        for i, (first, last) in enumerate(((2, 8), (9, 16), (17, 999)), 1):
            frames += self.value(f"ELevLen{i}") * max(0, min(n, last) - first + 1)
        return frames / 25

    def missile_length(self, name, n):
        row = self.missiles[name]
        frames = db.number(row["ELen"])
        for i, (first, last) in enumerate(((2, 8), (9, 16), (17, 999)), 1):
            frames += db.number(row.get(f"ELevLen{i}") or 0) * max(0, min(n, last) - first + 1)
        return frames / 25

    def mana(self, n, frames=1):
        cost = (self.value("mana") + self.value("lvlmana") * (n - 1)) * 2 ** (self.value("manashift") - 8)
        return max(self.value("minmana"), cost) * frames

    def summoned_life(self, column, percent):
        """The summoned monster's life at `percent` % of its monstats value."""
        return int(db.number(self.monster[column]) * percent / 100)

    def resist_cut(self, n):
        return -min(self.value("Param5") + (n if n < 22 else 22 + (n - 22) // 2), 100)


def damage(element, times=1, rounding="floor", columns=("EMin", "EMax"), name=None):
    """The pair of damage rows, such as "Fire Damage (min)" and "(max)"."""
    name = name or f"{element} Damage"
    return [(f"{name} ({end})", rounding, lambda s, n, c=column: s.damage(c, n, times))
            for end, column in zip(("min", "max"), columns)]


MANA = ("Mana Cost", "dec", lambda s, n: s.mana(n))
FIRE, COLD, LIGHTNING = damage("Fire"), damage("Cold"), damage("Lightning")


def length(label="Cold Length (seconds)"):
    return (label, "dec", lambda s, n: s.length(n))


DEFENSE = ("Defense +%", "floor", lambda s, n: s.ln(1, n))
ARMOR_TIME = ("Duration (seconds)", "dec", lambda s, n: s.ln(3, n) / 25)

SORCERESS = {"charclass": "sor", "class": "Sorceress", "frames": 68,
             "icons": "files/data/hd/global/ui/spells/sorceress/soskillicon.sprite",
             "trees": ["Cold Spells", "Lightning Spells", "Fire Spells"]}  # the order of "All Sorceress Skills"

NECROMANCER = {"charclass": "nec", "class": "Necromancer", "frames": 70,
               "icons": "files/data/hd/global/ui/spells/necromancer/neskillicon.sprite",
               "trees": ["Summoning Spells", "Summoning Spells 2", "Poison and Bone Spells", "Curses"]}

# {charclass: (icon sheet, its frames)}, for an entry that stands on a page of no single class
SHEETS = {charclass: (f"files/data/hd/global/ui/spells/{folder}/{stem}skillicon.sprite", frames)
          for charclass, folder, stem, frames in (
              ("ama", "amazon", "am", 60), ("ass", "assassin", "as", 64), ("bar", "barbarian", "ba", 64),
              ("dru", "druid", "dr", 62), ("nec", "necromancer", "ne", 70), ("pal", "paladin", "pa", 68),
              ("sor", "sorceress", "so", 68), ("war", "warlock", "wa", 62))}


def class_icon(entry, charclass, desc):
    """Give `entry` its own icon from a class's sheet, when the skill has a frame there."""
    frame = desc.get("IconCel")
    if charclass in SHEETS and frame not in (None, ""):
        sprite, frames = SHEETS[charclass]
        entry.update(icon_frame=int(db.number(frame)), icons={"sprite": sprite, "frames": frames})


def radius(base, per=3):
    """A hard-level radius row: Param`base` subtiles, one more per `per` levels."""
    return ("Radius (yards)", "cut", lambda s, n: yards(s.value(f"Param{base}") + n // per))


def per_level(skill, n):
    """Param5 and Param6 per level, the first level counted too."""
    return skill.value("Param5") + skill.value("Param6") * n


def duration(rounding="dec", cap=None, label="Duration (seconds)"):
    """Param3 frames at level 1 and Param4 per further level, at most `cap` frames."""
    return (label, rounding, lambda s, n: min(s.ln(3, n), cap or s.ln(3, n)) / 25)


def wall_life(difficulty, column):
    """A bone wall's life: 25% of the monster's more per level."""
    return (f"Life ({difficulty})", "floor", lambda s, n: s.summoned_life(column, 100 + s.value("Param1") * (n - 1)))


WALL = [wall_life("Normal", "minHP"), wall_life("Nightmare", "MinHP(N)"), wall_life("Hell", "MinHP(H)"),
        ("Damage Returned", "floor", lambda s, n: s.damage("EMin", n))]


def over_length(element, column="ELen"):
    """A poison's total over its `column` frames."""
    return [(f"{element} Damage ({end})", "floor", lambda s, n, c=c: s.damage(c, n) * s.value(column))
            for end, c in (("min", "EMin"), ("max", "EMax"))]


DIFFICULTIES = ("Normal", "", ""), ("Nightmare", "(N)", "(N)"), ("Hell", "(H)", "(H)")


def life(skill):
    """The summoned monster's monstats life per difficulty."""
    columns = ("minHP", "MinHP(N)", "MinHP(H)")
    return ", ".join(f"{d} {skill.monster[c]}" for (d, _, _), c in zip(DIFFICULTIES, columns))


def hits(skill):
    return ", ".join(f"{d} {skill.monster['A1MinD' + s]}-{skill.monster['A1MaxD' + s]}" for d, s, _ in DIFFICULTIES)


def monprop(skill, prop):
    """A property the monster always has, from monprop."""
    row = next(r for r in skill.gen.tables.table("monprop") if (r["Id"] or "").lower() == skill.row["summon"].lower())
    i = next(i for i in range(1, 7) if row.get(f"prop{i}") == prop)
    return row[f"min{i}"]


def param_row(label, param, owner=None):
    """Param<param> per level, the first one counted."""
    return (label, "floor", lambda s, n: (s.other(owner) if owner else s).value(f"Param{param}") * n)


def pet_count(label, extra=0):
    """The pets allowed at n hard levels; "-" where no level is learned."""
    return (label, "floor", lambda s, n: min(n if n < 4 else 2 + n // 3, 8))


def per_minus(param, label="Life +%"):
    """Param<param> per level above 3."""
    return (label, "floor", lambda s, n: s.value(f"Param{param}") * max(0, n - 3))


def missile_row(label, missile, column, times=1):
    return (label, "floor", lambda s, n: s.missile_damage(missile, column, n, times(s, missile) if callable(times) else times))


def at_mage_level(row):
    """A missile's row by the summoning skill's level: a Skeletal Mage casts it at `mage_level`."""
    label, rounding, function = row
    return (label, rounding, lambda s, n: function(s, mage_level(s, n)))


def missile_frames(skill, missile):
    return db.number(skill.missiles[missile]["ELen"])


def mage_level(skill, n):
    return max(0 if n < 4 else (n - 2) // 2, 1)


def golem_velocity():
    return ("Velocity +%", "floor", lambda s, n: s.dm(3, 4, n))


def warp_cooldown(skill, n):
    return max(150 - n * 5, 0) / 25


# by missile level
MAGE_MISSILES = [
    missile_row("Fire Damage (min)", "necromage3", "EMin"), missile_row("Fire Damage (max)", "necromage3", "EMax"),
    missile_row("Lightning Damage (min)", "necromage4", "EMin"),
    missile_row("Lightning Damage (max)", "necromage4", "EMax"),
    missile_row("Cold Damage (min)", "necromage2", "EMin"), missile_row("Cold Damage (max)", "necromage2", "EMax"),
    ("Cold Length (seconds)", "dec", lambda s, n: s.missile_length("necromage2", n)),
    missile_row("Poison Damage", "necromage1", "EMin", missile_frames)]

SUMMONING_ROWS = {
    "Raise Skeleton Warrior": [
        ("Physical Damage (min)", "floor", lambda s, n: db.number(s.monster["A1MinD"]) + s.damage("EMin", n)),
        ("Physical Damage (max)", "floor", lambda s, n: db.number(s.monster["A1MaxD"]) + s.damage("EMin", n)),
        ("Damage +%", "floor", lambda s, n: s.value("Param3") * max(0, n - 3)),
        per_minus(2), param_row("Base Defense +", 5), param_row("Attack Rating +", 4),
        pet_count("Number of Warriors"), MANA],
    "Skeleton Mastery": [
        param_row("Skeleton Base Life +", 1), param_row("Warrior Base Damage +", 2),
        ("Warrior Velocity +%", "floor", lambda s, n: min(n, 40)),
        param_row("Warrior Defense +", 5, "Raise Skeleton"), param_row("Warrior Attack Rating +", 4, "Raise Skeleton"),
        ("Necromage Missile Skill Levels +", "floor", lambda s, n: n),
        param_row("Mage Elemental Damage +%", 3),
        ("Mage/Archer Velocity +%", "floor", lambda s, n: min(n, 25)),
        param_row("Mage/Archer Defense +", 5, "Raise Skeletal Mage"),
        param_row("Archer Attack Rating +", 4, "Summon Resist")],
    "Clay Golem": [
        ("Damage +%", "floor", lambda s, n: s.value("Param2") * (n - 1)),
        ("Melee Splash Radius +%", "floor", lambda s, n: min(n, 20)),
        param_row("Life +%", 7), param_row("Attack Rating +", 8),
        ("Slows Target %", "floor", lambda s, n: -s.dm(3, 4, n)), MANA],
    "Raise Skeletal Mage": [
        ("Necromage Missile Level", "floor", mage_level),
        per_minus(2), param_row("Base Defense +", 5), MANA,
        *(at_mage_level(row) for row in MAGE_MISSILES)],
    "Golem Mastery": [
        ("Life +%", "floor", lambda s, n: s.ln(1, n)), ("Attack Rating +", "floor", lambda s, n: s.ln(5, n)),
        golem_velocity()],
    "Blood Golem": [
        ("Damage +%", "floor", lambda s, n: s.value("Param4") * (n - 1)),
        ("Open Wounds Damage", "floor", lambda s, n: s.damage("EMax", n)),
        param_row("Life +%", 7), ("Life After Each Hit", "floor", lambda s, n: s.ln(1, n)), MANA],
    "Blood Warp": [
        ("Cooldown (seconds)", "dec", warp_cooldown),
        ("Minimum Life Cost", "floor", lambda s, n: min(s.ln(3, n), 60))],
    "Iron Golem": [
        param_row("Life +%", 7), param_row("Base Defense +", 8),
        ("Damage Returned %", "floor", lambda s, n: s.ln(1, n))],
    "Raise Skeleton Archer": [
        ("Physical Damage (min)", "floor", lambda s, n: s.damage("MinDam", n)),
        ("Physical Damage (max)", "floor", lambda s, n: s.damage("MaxDam", n)),
        per_minus(2), param_row("Base Defense +", 5), param_row("Attack Rating +", 4), MANA],
    "Fire Golem": [
        ("Fire Attack Damage (min)", "floor", lambda s, n: s.damage("EMin", n)),
        ("Fire Attack Damage (max)", "floor", lambda s, n: s.damage("EMax", n)),
        ("Fire Aura Damage (min)", "floor", lambda s, n: s.other("Holy Fire Fire Golem").damage("EMin", n)),
        ("Fire Aura Damage (max)", "floor", lambda s, n: s.other("Holy Fire Fire Golem").damage("EMax", n)),
        param_row("Life +%", 7), MANA],
    "Revive": [
        param_row("Elemental Damage +%", 6), param_row("Physical Damage +%", 2)],
}

MISSILE_TABLES = {"Raise Skeletal Mage": MAGE_MISSILES}

# what a level of 0, with the skill from an item only, gives is not proven
UNPROVEN_AT_0 = ("Number of Magi", "Number of Archers")

SUMMONING_HARD = {
    "Golem Mastery": [("Number of Golems", "floor", lambda s, n: 1 + n // 5)],
    "Raise Skeletal Mage": [pet_count("Number of Magi")],
    "Raise Skeleton Archer": [pet_count("Number of Archers")],
    "Revive": [("Monster Skill Levels +", "floor", lambda s, n: n),
               ("Number of Revives", "floor", lambda s, n: 3 + n // 4)],
}

MONSTER_FACTS = {"Base Life": life, "Base Damage": hits}

SUMMONING_FIXED = {
    "Clay Golem": {**MONSTER_FACTS, "Crushing Blow": lambda s: f"{monprop(s, 'crush')}%"},
    "Blood Golem": {**MONSTER_FACTS, "Open Wounds %": lambda s: str(s.row["aurastatcalc1"])},
    "Iron Golem": MONSTER_FACTS,
    "Raise Skeleton Warrior": {"Base Life": life},
    "Raise Skeletal Mage": {"Base Life": life},
    "Raise Skeleton Archer": {"Base Life": life},
    "Fire Golem": {"Base Life": life,
                   "Aura Radius": lambda s: f"{num(ROUNDING['cut'](yards(s.other('Holy Fire Fire Golem').value('Param1'))))} Yards",
                   "Aura Damage Frequency": lambda s: "{0} seconds ({1} frames)".format(
                       num(s.other("Holy Fire Fire Golem").value("perdelay") / 25),
                       num(s.other("Holy Fire Fire Golem").value("perdelay")))},
    "Revive": {"Duration (seconds)": lambda s: "no limit - a revived monster stays until it is killed"},
}

def aura_radius(cap=None):
    """An aura's radius from Param1 and Param2 in subtiles, at most `cap`."""
    return ("Radius (yards)", "cut", lambda s, n: yards(min(s.ln(1, n), cap or s.ln(1, n))))


def half(label, function):
    return (label, "floor", lambda s, n: int(function(s, n)) // 2)


def aura_attack(element, share=5):
    """The damage an aura adds to attacks: Param`share` times its pulse's."""
    return [(f"{element} Attack Damage ({end})", "floor",
             lambda s, n, c=c, share=share: s.damage(c, n) * s.value(f"Param{share}"))
            for end, c in (("min", "EMin"), ("max", "EMax"))]


ATTACK_RATING = ("Attack Rating +%", "floor", lambda s, n: s.value("ToHit") + s.value("LevToHit") * (n - 1))


def physical(s, n):
    return s.damage("EMin", n)


OFFENSIVE_ROWS = {
    "Might": [("Your Damage +%", "floor", physical), half("Ally Damage +%", physical), aura_radius()],
    "Holy Fire": [*aura_attack("Fire"), *damage("Fire", name="Fire Aura Damage"), ATTACK_RATING, aura_radius(14)],
    "Thorns": [("Damage Returned", "floor", lambda s, n: s.damage("EMax", n)),
               ("Open Wounds +%", "floor", lambda s, n: 15 + n // 3),
               ("Double Open Wounds +%", "floor", lambda s, n: 14 + n),
               ("Your Open Wounds Damage", "floor", lambda s, n: int(s.damage("EMin", n)) * 4 // 3),
               ("Ally Open Wounds Damage", "floor", physical), aura_radius()],
    "Blessed Aim": [("Deadly Strike +%", "floor", lambda s, n: s.value("Param5") + n // 2),
                    ("Attack Rating +%", "floor", lambda s, n: s.ln(3, n)), aura_radius()],
    "Concentration": [("Your Damage +%", "floor", lambda s, n: s.ln(3, n)),
                      half("Ally Damage +%", lambda s, n: s.ln(3, n)),
                      ("Chance of Uninterrupted Attack +%", "floor", lambda s, n: s.value("Param5") + n // 3),
                      ATTACK_RATING, aura_radius()],
    "Holy Freeze": [*aura_attack("Cold"), *damage("Cold", name="Cold Aura Damage"),
                    ("Enemy Speed %", "floor", lambda s, n: -s.dm(3, 4, n)), ATTACK_RATING],
    "Holy Shock": [*aura_attack("Lightning"), *damage("Lightning", name="Lightning Aura Damage"), ATTACK_RATING],
    "Sanctuary": [*aura_attack("Magic", 7), *damage("Magic", name="Magic Aura Damage"),
                  ("Enemy Magic Resistance %", "floor", lambda s, n: -(5 + n // 2)), ATTACK_RATING],
    "Fanaticism": [("Your Damage +%", "floor", lambda s, n: s.ln(5, n)),
                   half("Ally Damage +%", lambda s, n: s.ln(5, n)),
                   ("Attack Speed +%", "floor", lambda s, n: s.dm(3, 4, n)), ATTACK_RATING, aura_radius()],
    "Conviction": [("Enemy Defense %", "floor", lambda s, n: -s.dm(5, 6, n)),
                   ("Enemy Fire/Cold/Lightning Resistance %", "floor", lambda s, n: -min(s.ln(3, n), 150)),
                   aura_radius()],
}

OFFENSIVE_HARD = {"Blessed Aim": [("Passive Enemy Defense %", "floor", lambda s, n: -n)]}

def resistance(element):
    """A Resist aura's rows: the resistance, the skill damage and the hard-level maximum resistance."""
    return [(f"{element} Resistance +%", "floor", lambda s, n: min(s.damage("EMin", n), 100)),
            (f"{element} Damage +%", "floor", lambda s, n: s.damage("EMax", n)), aura_radius()]


DEFENSIVE_ROWS = {
    "Prayer": [("Life After Each Hit +", "floor", lambda s, n: 1 + n // 2),
               ("Heals", "floor", physical), aura_radius(), MANA],
    "Resist Fire": resistance("Fire"),
    "Resist Cold": resistance("Cold"),
    "Resist Lightning": resistance("Lightning"),
    "Defiance": [("Defense +%", "floor", lambda s, n: s.damage("EMax", n)),
                 ("Physical Damage Reduction %", "floor", lambda s, n: n // 2),
                 ("Physical Damage Reduction", "floor", lambda s, n: n // 2), aura_radius()],
    "Cleansing": [("Curse & Poison Duration %", "floor", lambda s, n: -s.damage("EMin", n)),
                  ("Curse Resistance +%", "floor", lambda s, n: 10 + n // 2), aura_radius()],
    "Vigor": [("Movement Speed +%", "floor", lambda s, n: s.dm(5, 6, n)),
              ("Stamina +%", "floor", lambda s, n: s.ln(3, n)),
              ("Stamina Recovery +%", "floor", lambda s, n: s.ln(3, n)), aura_radius()],
    "Meditation": [("Mana Recovery +%", "floor", lambda s, n: s.ln(3, n)), aura_radius()],
    "Redemption": [("Chance to Redeem Soul %", "floor", lambda s, n: s.dm(3, 4, n)),
                   ("Life Recovered", "floor", lambda s, n: 5 + 2 * n),
                   ("Mana Recovered", "floor", lambda s, n: s.ln(5, n))],
    "Salvation": [("Fire/Cold/Lightning Resistance +%", "floor", lambda s, n: min(s.damage("EMin", n), 75)),
                  half("Fire/Cold/Lightning Damage +%", lambda s, n: s.damage("EMax", n)), aura_radius()],
}


def maximum_resistance(element):
    return [(f"Passive Maximum {element} Resistance +%", "floor", lambda s, n: n // 2)]


DEFENSIVE_HARD = {
    "Prayer": [("Passive Life Replenish +", "floor", lambda s, n: n)],
    "Resist Fire": maximum_resistance("Fire"),
    "Resist Cold": maximum_resistance("Cold"),
    "Resist Lightning": maximum_resistance("Lightning"),
    "Cleansing": [("Passive Curse & Poison Duration %", "floor", lambda s, n: -n)],
    "Vigor": [("Passive Faster Run/Walk %", "floor", lambda s, n: n)],
    "Meditation": [("Passive Mana after Each Kill", "floor", lambda s, n: n // 2)],
}

DEFENSIVE_FIXED = {"Redemption": {"Radius": lambda s: f"{num(ROUNDING['cut'](yards(s.value('Param1'))))} yards"}}

def effect(label, value, rounding="floor"):
    return (label, rounding, value)


def missile_pair(label, missile):
    return [missile_row(f"{label} ({end})", missile, column) for end, column in (("min", "EMin"), ("max", "EMax"))]


DAMAGE_LN = effect("Damage +%", lambda s, n: s.ln(3, n))

COMBAT_ROWS = {
    "Sacrifice": [effect("Damage +%", lambda s, n: s.ln(1, n)),
                  effect("Explosion Radius (yards)",
                         lambda s, n: yards(min(s.value("Param4") + n // 3, 10)), "cut"), ATTACK_RATING],
    "Smite": [DAMAGE_LN, effect("Stun Length (seconds)", lambda s, n: min(250, s.ln(1, n)) / 25, "dec"),
              effect("Crushing Blow Efficiency +%", lambda s, n: s.damage("EMax", n)), MANA],
    "Holy Bolt": [*damage("Magic"),
                  # the healing is the row's length columns, in frames
                  effect("Heals (min)", lambda s, n: round(s.length(n) * 25)),
                  effect("Heals (max)", lambda s, n: round(s.length(n) * 25) + 1), MANA],
    "Holy Light": [*damage("Magic"), effect("Heals (min)", lambda s, n: s.ln(1, n)),
                   effect("Heals (max)", lambda s, n: s.ln(3, n)), MANA],
    "Zeal": [DAMAGE_LN, ATTACK_RATING, MANA],
    "Charge": [DAMAGE_LN, ATTACK_RATING, MANA],
    "Vengeance": [*FIRE, *COLD, *LIGHTNING, effect("Elemental Damage +%", lambda s, n: s.ln(1, n)),
                  effect("Chance to Chain %", lambda s, n: min(s.ln(3, n), 95)), ATTACK_RATING, MANA],
    "Blessed Hammer": [*damage("Magic"), MANA],
    "Holy Shield": [*damage("Smite", columns=("MinDam", "MaxDam"), name="Smite Damage +"),
                    effect("Defense +%", lambda s, n: s.ln(3, n)),
                    effect("Block Chance +%", lambda s, n: s.dm(5, 6, n)),
                    effect("Duration (seconds)", lambda s, n: s.ln(1, n) / 25, "dec"), MANA],
    "Joust": [effect("Damage +%", lambda s, n: s.ln(1, n)), effect("Critical Strike +%", lambda s, n: min(s.ln(3, n), 75)),  # PickStrike caps at 75
              ATTACK_RATING, effect("Movement Speed +%", lambda s, n: min(3 + 2 * n, 65)),
              effect("Cooldown (seconds)", lambda s, n: max(104 - n * 5 // 2, 38) / 25, "dec"), MANA],
    "Fist of the Heavens": [*LIGHTNING, *missile_pair("Bolt Magic Damage", "fistoftheheavensbolt"), MANA],
    "Holy Sword": [effect("Damage to Demons/Undead +%", lambda s, n: s.ln(3, n)),
                   effect("Chance to Parry % (before Block)", lambda s, n: s.dm(5, 6, n)),
                   effect("Duration (seconds)", lambda s, n: s.ln(1, n) / 25, "dec"), MANA],
    "Holy Nova": [*damage("Magic"), effect("Heals", lambda s, n: s.ln(1, n)), MANA],
}

COMBAT_HARD = {"Smite": [("Crushing Blow +%", "floor", lambda s, n: 5 + n)]}

PALADIN = {"charclass": "pal", "class": "Paladin", "frames": 68,
           "icons": "files/data/hd/global/ui/spells/paladin/paskillicon.sprite",
           "trees": ["Defensive Auras", "Offensive Auras", "Combat Skills (Paladin)", "Combat Skills (Paladin) 2"]}  # "All Paladin Skills"


# "anchor" is a skill on the tab of the class's tree that the page lists.
PAGES = {
    "Defensive Auras": {
        "topic": "paladin-defensive-auras", "owner": PALADIN, "anchor": "Prayer",
        "rows": DEFENSIVE_ROWS, "hard": DEFENSIVE_HARD, "fixed": DEFENSIVE_FIXED,
    },
    "Offensive Auras": {
        "topic": "paladin-offensive-auras", "owner": PALADIN, "anchor": "Might",
        "rows": OFFENSIVE_ROWS, "hard": OFFENSIVE_HARD,
    },
    "Combat Skills (Paladin)": {
        "topic": "paladin-combat", "owner": PALADIN, "anchor": "Smite",
        "rows": COMBAT_ROWS, "hard": COMBAT_HARD,
        # one in-game page of all thirteen is over 1,000 widgets; the second holds the wiki's last seven sections
        "second": ("Combat Skills (Paladin) 2", ("Vengeance", "Blessed Hammer", "Holy Shield", "Joust",
                                                 "Fist of the Heavens", "Holy Sword", "Holy Nova")),
    },
    "Summoning Spells": {
        "topic": "necromancer-summoning", "owner": NECROMANCER, "anchor": "Raise Skeleton Warrior",
        "rows": SUMMONING_ROWS, "hard": SUMMONING_HARD, "fixed": SUMMONING_FIXED,
        # one in-game page of all eleven is over 1,000 widgets; the second holds the wiki's last five sections
        "second": ("Summoning Spells 2",
                   ("Blood Warp", "Iron Golem", "Raise Skeleton Archer", "Fire Golem", "Revive")),
    },
    "Curses": {
        "topic": "necromancer-curses", "owner": NECROMANCER, "anchor": "Amplify Damage",
        "rows": {
            "Amplify Damage": [("Enemy Physical Resistance %", "floor", lambda s, n: -per_level(s, n)), duration(), MANA],
            "Curse Mastery": [],
            "Dim Vision": [("Enemy Attack Rating", "floor", lambda s, n: -s.ln(5, n)), duration(), MANA],
            "Dark Pact": [*damage("Magic"), MANA],
            "Iron Maiden": [("Damage Returned %", "floor", lambda s, n: s.ln(5, n)), duration(), MANA],
            "Life Tap": [duration(cap=500), MANA],
            "Terror": [MANA],
            "Weaken": [("Enemy Defense %", "floor", lambda s, n: -s.ln(7, n)),
                       ("Enemy Damage %", "floor", lambda s, n: -s.ln(5, n)), duration(), MANA],
            "Confuse": [("Enemy Attack Speed +%", "floor", lambda s, n: s.value("Param5") + s.value("Param6") * n), MANA],
            "Attract": [("Enemy Defense", "floor", lambda s, n: -s.ln(5, n)), duration(cap=375, label="Duration")],
            "Decrepify": [("Enemy Physical Resistance %", "floor", lambda s, n: -(10 + n // 2)),
                          ("Enemy Movement Speed %", "floor", lambda s, n: -min(s.value("Param5") + n, 60)),
                          ("Enemy Attack & Cast Speed %", "floor", lambda s, n: -min(s.value("Param6") + n, 60)),
                          duration(), MANA],
            "Lower Resist": [("Enemy Fire/Cold/Lightning/Poison Resistance %", "floor", lambda s, n: -per_level(s, n)),
                             duration(), MANA],
        },
        "hard": {
            "Amplify Damage": [radius(1)],
            "Curse Mastery": [("Maximum Curses", "floor", lambda s, n: s.value("Param3") + n // 10)],
            "Dim Vision": [radius(1)],
            "Iron Maiden": [radius(1)],
            "Life Tap": [radius(1), ("Life Steal +%", "floor", lambda s, n: s.value("Param5") + s.value("Param6") * n)],
            "Terror": [("Enemy Movement Speed %", "floor", lambda s, n: -(s.value("Param3") + s.value("Param4") * n))],
            "Weaken": [radius(1)],
            "Attract": [radius(1)],
            "Decrepify": [radius(1), ("Leap/Leap Attack Speed %", "floor",
                                      lambda s, n: -min(s.value("Param5") + n, 60))],
            "Lower Resist": [radius(1)],
        },
    },
    "Poison and Bone Spells": {
        "topic": "necromancer-poison-bone", "owner": NECROMANCER, "anchor": "Teeth",
        "rows": {
            "Teeth": [*damage("Magic"), ("Number of Teeth", "floor", lambda s, n: min(s.ln(1, n), s.value("Param8"))),
                      MANA],
            "Poison Strike": [*over_length("Poison"),
                              ("Poison Resistance Pierce %", "floor", lambda s, n: -min(s.ln(1, n), 50)),
                              ("Attack Rating +%", "floor", lambda s, n: s.value("ToHit") + s.value("LevToHit") * (n - 1)),
                              MANA],
            "Bone Armor": [("Physical Damage Absorbed", "floor", lambda s, n: s.damage("EMax", n)), MANA],
            "Corpse Explosion": [*damage("Physical"), *damage("Fire"), MANA],
            "Bone Wall": WALL,
            "Desecrate": [*over_length("Poison"), MANA],
            "Bone Spear": [*damage("Magic"),
                           ("Number of Spears", "floor", lambda s, n: 1 + (n >= 15) + (n >= 25)), MANA],
            "Bone Prison": [*WALL, MANA],
            "Poison Nova": over_length("Poison"),
            "Bone Spirit": [*damage("Magic"), MANA],
        },
        "hard": {
            "Bone Armor": [("Defense +%", "floor", lambda s, n: n * 10)],
        },
    },
    "Cold Spells": {
        "topic": "sorceress-cold", "owner": SORCERESS, "anchor": "Ice Bolt",
        "rows": {
            "Ice Bolt": [*COLD, length(), MANA],
            "Cold Enchant": [*damage("Cold", name="Cold Attack Damage"),
                             ("Attack Rating +%", "floor", lambda s, n: s.value("ToHit") + s.value("LevToHit") * (n - 1)),
                             MANA],
            "Frost Nova": [*COLD, length(), MANA],
            "Ice Blast": [*COLD, length("Freeze Length (seconds)"), MANA],
            "Shiver Armor": [*COLD, length("Freeze Length (seconds)"), DEFENSE, ARMOR_TIME, MANA],
            "Glacial Spike": [*COLD, MANA],
            "Chilling Armor": [*COLD, length(), DEFENSE, ARMOR_TIME, MANA],
            "Ice Barrage": [*COLD, ("Cold Length (seconds)", "dec", lambda s, n: s.ln(3, n) / 25), MANA],
            "Blizzard": [*COLD, MANA],
            "Frozen Orb": [*COLD, length(), MANA],
            "Cold Mastery": [("Cold Damage +%", "floor", lambda s, n: s.ln(3, n)),
                             ("Cold Resistance Pierce %", "floor", lambda s, n: -min(s.ln(1, n), 45))],
        },
        "hard": {
            "Shiver Armor": [("Faster Block Rate +%", "floor", lambda s, n: 10 + n * 2)],
            "Chilling Armor": [("Chance to Block +%", "floor", lambda s, n: 5 + n)],
            "Ice Barrage": [("Number of Lances", "floor",
                             lambda s, n: s.value("Param5") + min(n // 3, s.value("Param6")))],
        },
    },
    "Lightning Spells": {
        "topic": "sorceress-lightning", "owner": SORCERESS, "anchor": "Charged Bolt",
        "rows": {
            "Charged Bolt": [*LIGHTNING, ("Number of Bolts", "floor", lambda s, n: min(28, s.ln(1, n))), MANA],
            "Telekinesis": [*LIGHTNING, MANA],
            "Static Field": [("Enemy Lightning Resistance %", "floor", lambda s, n: s.resist_cut(n)),
                             ("Radius (yards)", "cut", lambda s, n: yards(min(s.ln(1, n) // 2, 14))), MANA],
            "Nova": [*LIGHTNING, MANA],
            "Lightning": [*LIGHTNING, MANA],
            "Teleport": [("Spell Damage %", "floor", lambda s, n: min(s.damage("EMin", n), 50) - 50), MANA],
            "Chain Lightning": [*LIGHTNING, ("Number of Chains per Bolt", "floor",
                                             lambda s, n: min(s.ln(3, n) // 4, 14)), MANA],
            "Thunder Storm": [*LIGHTNING, ("Duration (seconds)", "dec", lambda s, n: s.ln(1, n) / 25), MANA],
            "Energy Shield": [("Absorbs % Damage", "floor", lambda s, n: min(s.damage("EMin", n), 90)),
                              ("Duration (seconds)", "dec", lambda s, n: s.ln(1, n) / 25), MANA],
            "Lightning Mastery": [("Lightning Damage +%", "floor", lambda s, n: s.ln(1, n))],
        },
        "hard": {
            "Thunder Storm": [("Delay between Strikes (seconds)", "dec",
                               lambda s, n: (s.value("Param3") - n * 25 // 20) / 25)],
            # the tooltip's own formula, (max(par5 - blvl - Telekinesis, 14) * 100) / 16, without Telekinesis
            "Energy Shield": [("Mana Loss Multiplier %", "dec",
                               lambda s, n: max(s.value("Param5") - n, 14) * 100 / 16)],
        },
    },
    "Fire Spells": {
        "topic": "sorceress-fire", "owner": SORCERESS, "anchor": "Fire Bolt",
        "rows": {
            "Fire Bolt": [*FIRE, MANA],
            "Warmth": [("Mana Recovery +%", "floor", lambda s, n: s.ln(1, n)),
                       ("Attack Rating +", "floor", lambda s, n: s.value("ToHit") + s.value("LevToHit") * (n - 1))],
            "Inferno": [*damage("Fire", 25, "halfup"),
                        ("Enemy Fire Resistance %", "floor", lambda s, n: s.resist_cut(n)),
                        ("Number of Flames", "floor", lambda s, n: min(2 + n // 4, 5)),
                        ("Mana Cost", "dec", lambda s, n: s.mana(n, 25))],
            # trail: 75 frames a second; explosion: one hit of its own missile, measured in game (the tooltip is about 10x)
            "Blaze": [*[(f"Explosion Damage ({end})", "dec", lambda s, n, c=column: s.missile_damage("blaze2ignite", c, n, 1))
                        for end, column in (("min", "EMin"), ("max", "EMax"))], *damage("Fire", 75, name="Trail Damage"),
                      ("Movement Speed +%", "floor", lambda s, n: min(s.ln(3, n), s.value("Param5"))),
                      ("Duration (seconds)", "dec", lambda s, n: min(s.ln(1, n), 250) / 25), MANA],
            "Fire Wall": [*damage("Fire", 75, name="Burning Damage"), MANA],
            "Fire Ball": [*FIRE, MANA],
            "Lesser Hydra": [*FIRE, MANA],
            "Enchant Fire": [*damage("Fire", name="Fire Attack Damage"),
                             ("Attack Rating +%", "floor", lambda s, n: s.value("ToHit") + s.value("LevToHit") * (n - 1)),
                             MANA],
            "Meteor": [*damage("Physical", columns=("MinDam", "MaxDam")), *FIRE,
                       *[(f"Burning Damage ({end})", "floor",
                          lambda s, n, c=column: s.missile_damage("meteorfire", c, n, 75))
                         for end, column in (("min", "EMin"), ("max", "EMax"))], MANA],
            "Combustion": [*FIRE, MANA],
            "Hydra": [*FIRE, MANA],
            "Fire Mastery": [("Fire Damage +%", "floor", lambda s, n: s.ln(1, n)),
                             ("Fire Resistance Pierce %", "floor", lambda s, n: -min(n, 30))],
        },
    },
}


def spec_of(skill):
    return next(p for p in PAGES.values() if skill in p["rows"])


def computed(skill, rounding, function, levels):
    return [num(ROUNDING[rounding](function(skill, n))) for n in levels]


def hard_row(name, label, skill):
    """A hard-level row's values for levels 0 to 20."""
    rounding, function = next((r, f) for text, r, f in spec_of(name)["hard"][name] if text == label)
    return computed(skill, rounding, function, range(21))


def tables_of(gen, charclass):
    """The skills table, the missiles and monsters by name and {shown name: row} of one class's skills."""
    missiles = {r["Missile"]: r for r in gen.tables.table("missiles") if r["Missile"]}
    monsters = {r["Id"].lower(): r for r in gen.tables.table("monstats") if r["Id"]}
    skills = gen.tables.table("skills")
    return skills, missiles, monsters, {gen.skills[r["*Id"]][0]: r for r in skills
                              if r["charclass"] == charclass and r["*Id"] and r["*Id"] in gen.skills}


def context_row(root, name):
    """The `Skill` of a skill by its shown name, for a test."""
    gen = db.Generator(db.Tables(root))
    _skills, missiles, monsters, named = tables_of(gen, spec_of(name)["owner"]["charclass"])
    return Skill(named[name], missiles, monsters, gen)


def chain(row, by_table_name):
    """Every skill that has to be learned first."""
    found = set()
    for i in (1, 2, 3):
        needed = row.get(f"reqskill{i}")
        if needed:
            found |= {needed} | chain(by_table_name[needed], by_table_name)
    return found


def resolved(context, row, found):
    """Synergy values the tooltip writes as a formula: another skill's parameter, or a part of one of ours."""
    for synergy in found:
        value = synergy["value"]
        other = re.fullmatch(r"skill\('(.+?)'\.par(\d)\)", value)
        part = re.fullmatch(r"par(\d) */ *(\d+)", value)
        if other:
            source_row = next(r for r in context.gen.tables.table("skills") if r["skill"] == other[1])
            number = source_row[f"Param{other[2]}"]
        elif part:
            number = str(int(db.number(row[f"Param{part[1]}"])) // int(part[2]))
        else:
            continue
        synergy.update(value=number, effect=synergy["effect"].replace(value, number))
    return found


def records(context, page):
    gen = context.gen
    spec = PAGES[page]
    try:
        skills, missiles, monsters, named = tables_of(gen, spec["owner"]["charclass"])
    except FileNotFoundError:  # a checkout without a table the topic needs has no pages
        return []
    descs = {r["skilldesc"]: r for r in gen.tables.table("skilldesc") if r["skilldesc"]}
    own = [(name, row, descs[row["skilldesc"]]) for name, row in named.items() if row["skilldesc"] in descs]
    tab = next((desc["SkillPage"] for name, _, desc in own if name == spec["anchor"]), None)
    if tab is None:
        return []
    by_table_name = {r["skill"]: r for r in skills}
    shown = {r["skill"]: name for name, r in named.items()}
    entries = []
    for name, row, desc in sorted((s for s in own if s[2]["SkillPage"] == tab),
                                  key=lambda s: (db.number(s[1]["reqlevel"]), int(s[1]["*Id"]))):
        if name not in spec["rows"]:
            raise SystemExit(f"wiki: {page} has no rows for {name} (topics/_caster_skills.py)")
        skill = Skill(row, missiles, monsters, gen)
        entries.append({
            "name": name, "skill_id": int(row["*Id"]), "icon_frame": db.number(desc["IconCel"]),
            "description": described(gen.tr(desc["str long"], "")),
            "required_level": db.number(row["reqlevel"]), "source": "pd2rx",
            "required_skills": sorted(shown[s] for s in chain(row, by_table_name)),
            "rows": [{"label": label, "values": computed(skill, rounding, function, range(1, 61)), "source": "pd2rx"}
                     for label, rounding, function in spec["rows"][name]],
            "hard": {label: hard_row(name, label, skill) for label, _r, _f in spec.get("hard", {}).get(name, [])},
            "fixed": {label: function(skill) for label, function in spec.get("fixed", {}).get(name, {}).items()},
            "synergies": resolved(context, row, synergies(context, row, desc))})
        if name in MISSILE_TABLES:
            entries[-1]["missile"] = {label: computed(skill, rounding, function, range(1, 61))
                                      for label, rounding, function in MISSILE_TABLES[name]}
    return entries


def numbers(text):
    """The numbers of a fixed value, without the difficulty names."""
    return re.findall(r"\d+(?:\.\d+)?", text)


def imported(context, page, entry, body):
    """The wiki's facts, notes and changelog; a value the tables hold is ours, the others say if they are checked."""
    name = entry["name"]
    body = context.corrected(page, name, body)
    ours = {r["label"]: r for r in entry["rows"]}
    result = {"facts": [], "rows": [], "synergies": [], "notes": [], "changelog": markup.changelog(body)}
    for start, label, values in wiki_tables(body):
        label = " ".join(label.split())  # the wiki writes some labels with &nbsp;
        values = [re.sub(r'colspan="\d+" \|', "", v).lstrip("| ").strip() for v in values]  # stray cell markup
        if label in entry["fixed"]:  # a value that is the same at every level is a fact, not a table
            value = entry["fixed"][label]
            differs = value is None or numbers(" ".join(values)) != numbers(value)
            if differs:
                context.report["differences"].append(f"{page} / {name}: {label} wiki {values}, pd2rX {value}")
            if value is not None:
                result["facts"].append({"label": label, "value": value, "checked": True, "corrected": differs})
            continue
        if start == MISSILE_LEVELS:  # only compared: ours are shown by the summoning skill's level
            ours_by_missile = entry["missile"][label]
            level = differing_level(label, values, ours_by_missile)
            if level:
                context.report["differences"].append(
                    f"{page} / {name}: {label} at missile level {level}: wiki {values[level - 1]}, "
                    f"pd2rX {ours_by_missile[level - 1]}")
            continue
        hard = entry["hard"].get(label) if start == 0 else None
        row = ours.get(label) if start == 1 and len(values) > 1 else None  # one value: cast by an item
        table = hard or (row and row["values"])
        if table is None:
            result["rows"].append({"label": label, "start": start, "values": values,
                                   **context.value_marks(page, name, label, f"{label} {' '.join(values)}")})
            continue
        level = differing_level(label, values, table)
        if level:
            context.report["differences"].append(
                f"{page} / {name}: {label} at level {level - 1 + start}: wiki {values[level - 1]}, "
                f"pd2rX {table[level - 1]}")
        if level:  # ours is shown, in the color of a correction
            result["rows"].append({"label": label, "start": start, "values": values, "replaced_by_pd2rx": True})
    in_synergies = False
    main = re.sub(r"\{\|.*?\n\|\}", "", body, flags=re.S)
    for line in main.split("\n"):
        raw, text = line.strip(), markup.plain(line).lstrip("*: ")
        if not text or raw.startswith(("{", "|", "!", "}")):
            continue
        fact = re.match(r"(Description|Required Level|Required Skills):\s*(.*)", text) \
            or (raw.startswith("*") and re.match(r"\*\s*'''.*?'''\s*:|\*\s*'''[^']*:'''", raw)
                and re.match(r"([^:]+):\s*(.*)", text))
        if re.search(r"(receives|benefits from|gets) bonuses from", text, re.I):
            in_synergies = True
        elif fact:
            in_synergies = False
            label, value = fact[1].strip(), fact[2].strip()
            known = {"Required Level": str(entry["required_level"]),
                     "Mana Cost": ours.get("Mana Cost", {}).get("values", [None])[0]}.get(label)
            if label == "Description" or known == value:
                continue
            if label in entry["fixed"]:
                continue
            if label == "Required Skills":
                wanted = sorted(x for x in (re.sub(r"\[\d+\]", "", v).strip() for v in value.split(",")) if x not in ("", "None"))  # "Ice Bolt [1]"
                if wanted == entry["required_skills"]:
                    result["facts"].append({"label": label, "value": value, "checked": True, "corrected": False})
                    continue
            if known is not None:
                context.report["differences"].append(f"{page} / {name}: {label} wiki {value}, pd2rX {known}")
            else:
                result["facts"].append({"label": label, "value": value,
                                        **context.value_marks(page, name, label, f"{label}: {value}")})
        elif in_synergies and raw.startswith("*"):
            skill, _, rest = text.partition(":")
            known, exact = same_bonus(entry["synergies"], skill, rest)
            if not known:
                result["synergies"].append({"text": text, **context.value_marks(page, name, text, text)})
            if not exact:
                context.report["differences"].append(
                    f"{page} / {name}: wiki synergy {text}, pd2rX {', '.join(known) or 'none'}")
        else:
            in_synergies = False
            result["notes"] += context.notes(page, name, [PER_FRAME.sub("", text)])
    return result


def publish(entry, own=()):
    """What the tables hold ships with or without the wiki text: hard-level rows, and `fixed` as both renderers
    read it, a list of facts."""
    entry["rows"] += [{"label": label, "start": 0, "source": "pd2rx",
                       "values": ["-", *values[1:]] if label in UNPROVEN_AT_0 else values}
                      for label, values in entry.pop("hard").items()]
    entry["fixed"] = [{"label": label, "value": value} for label, value in [*entry["fixed"].items(), *own]
                      if value is not None]
    del entry["required_skills"]
    entry.pop("missile", None)


def build(context, page):
    spec = PAGES[page]
    owner = spec["owner"]
    entries = records(context, page)
    text = context.page(page) if entries else None
    bodies = {} if text is None else {markup.plain(k): v for k, v in source.sections(text, 2).items()}
    order = list(bodies)
    second, later = spec.get("second", (None, ()))
    for entry in entries:
        shown_on = second if entry["name"] in later else page  # corrections name the page a section is on
        entry["corrections"] = context.corrections(shown_on, entry["name"])
        if entry["name"] in bodies:
            entry["imported"] = {"order": order.index(entry["name"]),
                                 **imported(context, shown_on, entry, bodies[entry["name"]])}
        publish(entry)
    if text is not None:
        names = {e["name"] for e in entries}
        context.report["differences"] += [f"{page} / {n}: on the wiki, not in pd2rX's tables"
                                          for n in order if n not in names]
    name = f"All {owner['class']} Skills"
    split = [(page, [e for e in entries if e["name"] not in later]), (second, [e for e in entries if e["name"] in later])]
    found = [{"id": title, "title": title, "label": title, "wiki_page": page, "entries": own}
             for title, own in split if own]
    return {"id": spec["topic"], "title": f"{owner['class']} - {page}", "kind": "skills",
            # the website reads the sprite of every topic that has one
            **({"icons": {"sprite": owner["icons"], "frames": owner["frames"]}} if found else {}),
            "all_page": {"id": name, "title": name, "wiki_page": name if found else "Main Page",
                         "sections": owner["trees"]},
            "pages": found}
