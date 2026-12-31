"""Warlock numbers: what each skill's in-game tooltip line shows, computed from its table row for levels 1 to 60.

Left off on purpose: radius, width and range rows (their unit is not settled) and damage per second (not proven).
"""

import math
import re

import item_database as db

from ..properties import num
from .druid_elemental import scaled

LEVELS = range(1, 61)
BASE_CAP = 20  # a value from base points (`blvl`) stops where base points do
PARAMS = {"12": (1, 2), "34": (3, 4), "56": (5, 6), "78": (7, 8), "91": (9, 10), "21": (11, 12), "43": (13, 14)}
# Passives, and Bind Demon's per-second mana
NO_MANA_ROW = ("Demonic Mastery", "Blood Oath", "Levitate", "Enhanced Entropy", "Bind Demon")


def rows(all_rows, name):
    """{label: 60 values} of the skill whose table row is named `name`."""
    row = all_rows[name]

    def p(i, of=row):
        return db.number(of[f"Param{i}"])

    def ln(code, level):
        a, b = PARAMS[code]
        return p(a) + (level - 1) * p(b)

    def dm(code, level):
        a, b = PARAMS[code]
        return dm_between(p(a), p(b), level)

    def dm_between(low, high, level):
        value = low + int((high - low) * int(110 * level / (level + 6)) / 100)
        return min(value, high) if high > low else max(value, high)

    def elemental(column, step):
        return lambda level: int(scaled(row, column, step, level))

    def seconds(frames):
        return lambda level: frames(level) / 25

    fire = {"Fire Damage (min)": elemental("EMin", "EMinLev"), "Fire Damage (max)": elemental("EMax", "EMaxLev")}
    magic = {"Magic Damage (min)": elemental("EMin", "EMinLev"), "Magic Damage (max)": elemental("EMax", "EMaxLev")}
    physical = {"Physical Damage (min)": lambda n: int(scaled(row, "MinDam", "MinLevDam", n)),
                "Physical Damage (max)": lambda n: int(scaled(row, "MaxDam", "MaxLevDam", n))}
    attack = {"Attack Rating (%)": lambda n: db.number(row["ToHit"]) + db.number(row["LevToHit"]) * (n - 1)}
    life = {"Life Bonus (%)": lambda n: p(1) * (n - 1)}
    out = {}
    if name not in NO_MANA_ROW:
        out["Mana Cost"] = lambda n: max(
            db.number(row["minmana"]),
            (db.number(row["mana"]) + db.number(row["lvlmana"]) * (n - 1)) * 2 ** (db.number(row["manashift"]) - 8))
    if name == "Summon Goatman":
        out.update({"Defense": lambda n: ln("91", n), "Attack Rating": lambda n: ln("78", n),
                    "Attack Speed (%)": lambda n: min(ln("21", n), 25), **life, "Damage Bonus (%)": lambda n: ln("56", n)})
    elif name == "Demonic Mastery":
        out.update({"Demon Run/Walk Speed (%)": lambda n: dm("91", n), "Demon Damage (%)": lambda n: ln("21", n),
                    "Demon Attack Speed (%)": lambda n: min(ln("12", n), 25),
                    "Demon Attack Rating": lambda n: ln("56", n)})
    elif name == "Death Mark":
        out.update({"Duration (seconds)": seconds(lambda n: ln("34", n)), "Enemy Defense": lambda n: ln("56", n),
                    "Physical Damage Taken Increased By": lambda n: -ln("12", n),
                    "Magic Damage Taken Increased By": lambda n: -ln("12", n)})
    elif name == "Summon Tainted":
        resist = all_rows["Tainted Resist Fire"]
        ball = all_rows["Tainted Fire Ball"]
        out.update({"Defense": lambda n: ln("78", n), "Attack Speed (%)": lambda n: min(ln("21", n), 25), **life,
                    # the aura's own level stops at 30
                    "Resist Fire (%)": lambda n: min(dm_between(p(3, resist), p(4, resist), min(ln("56", n), 30)), 65),
                    "Fire Damage (min)": lambda n: int(scaled(ball, "EMin", "EMinLev", n)),
                    "Fire Damage (max)": lambda n: int(scaled(ball, "EMax", "EMaxLev", n))})
    elif name == "Summon Defiler":
        link = all_rows["Health Link"]

        def shared(low, high):  # the tooltip's own formula, in the game's integer arithmetic
            return lambda n: 110 * n * int(high - low) // (100 * (n + 6)) + low

        out.update({"Defense": lambda n: ln("78", n), **life, "Damage Bonus (%)": lambda n: p(2) * (n - 1),
                    "Shared Damage (%)": shared(p(1, link), p(2, link)),
                    "Max Bound Souls": shared(p(3, link), p(4, link))})
    elif name == "Blood Oath":
        out.update({"Your Damage Taken Sent to Your Demons (%)": lambda n: min(n, BASE_CAP),
                    "Demon Physical Damage Reduction (%)": lambda n: dm("91", n),
                    "Demon Resist All (%)": lambda n: dm("78", n), "Summoned Demon Life (%)": lambda n: ln("56", n)})
    elif name == "Engorge":
        out.update({"Duration (seconds)": seconds(lambda n: ln("56", n)), "Heal Demon's Life (%)": lambda n: ln("34", n),
                    "Life Steal (%)": lambda n: min(ln("21", n), 50),
                    "Attack Speed (%)": lambda n: min(ln("12", n), 35)})
    elif name == "Blood Boil":
        out.update({"Demon's Life Cost (%)": lambda n: max(ln("12", n), 5), **fire, **physical})
    elif name == "Consume":
        out.update({"Duration (seconds)": seconds(lambda n: ln("12", n)),
                    "Max Life (%)": lambda n: p(3) + min(n, BASE_CAP), "Run/Walk Speed (%)": lambda n: dm("56", n)})
    elif name == "Bind Demon":
        per_frame = 2 ** (db.number(row["manashift"]) - 8)
        # the tooltip's `mps` is the per-frame cost x 12.5, cut to a whole number (read in game at levels 1 and 20)
        out.update({"Mana Cost per Second": lambda n: int((db.number(row["mana"]) + db.number(row["lvlmana"]) * (n - 1))
                    * per_frame * 12.5),
                    "Chance to Bind (%)": lambda n: dm("34", n), "Bound Demon Damage": lambda n: ln("43", n),
                    "Bound Demon Damage (%)": lambda n: ln("56", n)})
    elif name == "Levitate":
        out.update({"Weapon Requirements (%)": lambda n: -min(ln("78", n), 50),
                    "Critical Strike Chance (%)": lambda n: dm("12", n), "Attack Rating (%)": lambda n: ln("56", n),
                    "Damage (%)": lambda n: ln("34", n)})
    elif name == "Cleave":
        out.update({"Cleave Arc (degrees)": lambda n: min(n + 10, 20) * p(10), "Damage (%)": lambda n: ln("12", n),
                    "Attack Speed (%)": lambda n: dm("34", n), **attack})
    elif name == "Echoing Strike":
        # the tooltip multiplies by 2 echo halves of 50% less one: 99% with no Mirrored Blades
        out.update({"Attack Rating (%)": lambda n: 10 * n, "Damage (%)": lambda n: ln("12", n),
                    **{label: (lambda n, raw=raw: raw(n) * 99 // 100) for label, raw in physical.items()}})
    elif name == "Hex Bane":
        out.update({"Duration (seconds)": seconds(lambda n: ln("34", n)), **magic, **attack,
                    "Enemy Defense (%)": lambda n: -min(ln("56", n), 50)})
    elif name == "Hex Siphon":
        out.update({"Duration (seconds)": seconds(lambda n: ln("34", n)), "Life After Each Kill": lambda n: ln("12", n),
                    "Mana After Each Kill": lambda n: ln("56", n), **attack,
                    "Enemy Damage (%)": lambda n: -(10 + min(n, BASE_CAP))})
    elif name == "Hex Purge":
        out.update({"Duration (seconds)": seconds(lambda n: ln("34", n)), **magic, **attack,
                    "Attack Speed (%)": lambda n: min(30, ln("56", n)),
                    "Chance to Erupt (%)": lambda n: int(ln("21", n) / 100),
                    "Explosions to End Hex": lambda n: min(1 + n // 10, 3)})
    elif name == "Psychic Ward":
        out.update({"Damage Absorbed": lambda n: ln("34", n), "Stun Length (seconds)": seconds(lambda n: dm("12", n))})
    elif name == "Mirrored Blades":
        out.update({"Mirrored Weapons Created": lambda n: min(2 + min(n, BASE_CAP) // 5, 5) - 1,
                    "Mirrored Blade Damage (%)": lambda n: dm("12", n), "Attack Speed (%)": lambda n: dm("34", n),
                    **attack})
    elif name == "Sigil Lethargy":
        slow = {label: (lambda n: -min(p(7) + n, 45)) for label in ("Run/Walk Speed (%)", "Attack Speed (%)")}
        out.update({"Duration (seconds)": lambda n: 4 + n, "Enemy Defense (%)": lambda n: -min(-ln("56", n), 60), **slow})
    elif name == "Sigil Rancor":
        out.update({"Duration (seconds)": lambda n: 4 + n, "Damage (%)": lambda n: ln("34", n),
                    "Attack Speed (%)": lambda n: ln("56", n)})
    elif name == "Sigil Death":
        out.update({"Duration (seconds)": lambda n: 4 + n,
                    "Slays Enemies Below Life (%)": lambda n: 5 + min(n, BASE_CAP) * 2 // 5})
    elif name == "Enhanced Entropy":
        out["Miasma Duration Bonus (seconds)"] = seconds(lambda n: min(n * 5, 100))
    elif name == "Apocalypse":
        out.update({"Resist Fire (%)": lambda n: -min(ln("12", n), 40), **fire})
    elif name == "Infernal Descent":
        out.update({"Impact Fire Damage (min)": fire["Fire Damage (min)"],
                    "Impact Fire Damage (max)": fire["Fire Damage (max)"],
                    # without synergies the tooltip's imp formula is four times the impact
                    "Imp Fire Damage (min)": lambda n: int(scaled(row, "EMin", "EMinLev", n) * 4),
                    "Imp Fire Damage (max)": lambda n: int(scaled(row, "EMax", "EMaxLev", n) * 4)})
    elif name in ("Ring of Fire", "Flame Wave"):
        out.update(fire)
    elif name in ("Blade Warp", "Eldritch Blast", "Miasma Bolt", "Miasma Chains", "Abyss"):
        out.update(magic)
    else:
        raise SystemExit(f"wiki: no rows are written for the Warlock skill {name!r}")
    # fractions only where the tooltip has them; everything else is cut as the game cuts it
    whole = {label: fn for label, fn in out.items() if not re.search(r"Mana|seconds", label)}
    return {label: [num(int(v + math.copysign(1e-9, v)) if label in whole else round(v + 1e-9, 2)) for v in map(fn, LEVELS)]
            for label, fn in out.items()}
