"""Caster skill pages: per-level numbers from skills.txt and missiles.txt (BRODIABLO/Diablo#2071).

A page is one entry of `PAGES` and a module `caster_skills[_<part>].py` with `ORDER` and `build`. A row is
(label, rounding, value at level n); a `hard` row is read at hard levels 0 to 20.
"""

import re

import item_database as db

from .. import markup, source
from ..properties import num
from .druid_elemental import PER_FRAME, described, differing_level, scaled, synergies, wiki_tables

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

    def __init__(self, row, missiles, monsters=None):
        self.row, self.missiles = row, missiles
        self.monsters = monsters or {}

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

    def mana(self, n, frames=1):
        cost = (self.value("mana") + self.value("lvlmana") * (n - 1)) * 2 ** (self.value("manashift") - 8)
        return max(self.value("minmana"), cost) * frames

    def summoned_life(self, column, percent):
        """The summoned monster's life at `percent` % of its monstats value."""
        return int(db.number(self.monsters[self.row["summon"]][column]) * percent / 100)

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
               "trees": ["Summoning Spells", "Poison and Bone Spells", "Curses"]}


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


# "anchor" is a skill on the tab of the class's tree that the page lists.
PAGES = {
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
            # the explosion does four times the trail's damage of one frame, 75 frames a second
            "Blaze": [*damage("Fire", 300, name="Explosion Damage"), *damage("Fire", 75, name="Trail Damage"),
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
    monsters = {r["Id"]: r for r in gen.tables.table("monstats") if r["Id"]}
    skills = gen.tables.table("skills")
    return skills, missiles, monsters, {gen.skills[r["*Id"]][0]: r for r in skills
                              if r["charclass"] == charclass and r["*Id"] and r["*Id"] in gen.skills}


def context_row(root, name):
    """The `Skill` of a skill by its shown name, for a test."""
    _skills, missiles, monsters, named = tables_of(db.Generator(db.Tables(root)), spec_of(name)["owner"]["charclass"])
    return Skill(named[name], missiles, monsters)


def chain(row, by_table_name):
    """Every skill that has to be learned first."""
    found = set()
    for i in (1, 2, 3):
        needed = row.get(f"reqskill{i}")
        if needed:
            found |= {needed} | chain(by_table_name[needed], by_table_name)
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
        skill = Skill(row, missiles, monsters)
        entries.append({
            "name": name, "skill_id": int(row["*Id"]), "icon_frame": db.number(desc["IconCel"]),
            "description": described(gen.tr(desc["str long"], "")),
            "required_level": db.number(row["reqlevel"]), "source": "pd2rx",
            "required_skills": sorted(shown[s] for s in chain(row, by_table_name)),
            "rows": [{"label": label, "values": computed(skill, rounding, function, range(1, 61)), "source": "pd2rx"}
                     for label, rounding, function in spec["rows"][name]],
            "hard": {label: hard_row(name, label, skill) for label, _r, _f in spec.get("hard", {}).get(name, [])},
            "synergies": synergies(context, row, desc)})
    return entries


def imported(context, page, entry, body):
    """The wiki's facts, notes and changelog; a value the tables hold is ours, the others say if they are checked."""
    name = entry["name"]
    body = context.corrected(page, name, body)
    ours = {r["label"]: r for r in entry["rows"]}
    result = {"facts": [], "rows": [], "synergies": [], "notes": [], "changelog": markup.changelog(body)}
    for start, label, values in wiki_tables(body):
        label = " ".join(label.split())  # the wiki writes some labels with &nbsp;
        values = [v.lstrip("| ") for v in values]  # some first cells keep a stray pipe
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
        if hard:
            result["rows"].append({"label": label, "start": 0, "values": hard, "checked": True,
                                   "corrected": bool(level)})
        elif level:
            result["rows"].append({"label": label, "start": start, "values": values, "replaced_by_pd2rx": True})
    in_synergies = False
    main = re.sub(r"\{\|.*?\n\|\}", "", body, flags=re.S)
    bonus = {s["skill"]: s["value"] for s in entry["synergies"]}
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
            said = re.search(r"\+(\d+)", rest)
            if skill not in bonus:
                result["synergies"].append({"text": text, **context.value_marks(page, name, text, text)})
            if not said or bonus.get(skill) != said[1]:
                context.report["differences"].append(
                    f"{page} / {name}: wiki synergy {text}, pd2rX {bonus.get(skill, 'none')}")
        else:
            in_synergies = False
            result["notes"] += context.notes(page, name, [PER_FRAME.sub("", text)])
    return result


def build(context, page):
    spec = PAGES[page]
    owner = spec["owner"]
    entries = records(context, page)
    text = context.page(page) if entries else None
    bodies = {} if text is None else {markup.plain(k): v for k, v in source.sections(text, 2).items()}
    order = list(bodies)
    for entry in entries:
        entry["corrections"] = context.corrections(page, entry["name"])
        if entry["name"] in bodies:
            entry["imported"] = {"order": order.index(entry["name"]),
                                 **imported(context, page, entry, bodies[entry["name"]])}
        del entry["hard"], entry["required_skills"]
    if text is not None:
        names = {e["name"] for e in entries}
        context.report["differences"] += [f"{page} / {n}: on the wiki, not in pd2rX's tables"
                                          for n in order if n not in names]
    name = f"All {owner['class']} Skills"
    found = [{"id": page, "title": page, "label": page, "wiki_page": page, "entries": entries}] if entries else []
    return {"id": spec["topic"], "title": f"{owner['class']} - {page}", "kind": "skills",
            # the website reads the sprite of every topic that has one
            **({"icons": {"sprite": owner["icons"], "frames": owner["frames"]}} if found else {}),
            "all_page": {"id": name, "title": name, "wiki_page": name if found else "Main Page",
                         "sections": owner["trees"]},
            "pages": found}
