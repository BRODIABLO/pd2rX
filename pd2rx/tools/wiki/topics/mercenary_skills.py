"""Mercenary Skills: one page per act's mercenary (BRODIABLO/Diablo#2071).

The skill level a mercenary has at each level comes from hireling.txt, the values from skills.txt and missiles.txt.
The wiki's own level tables are not used.
"""

import re

import item_database as db

from .. import markup, source
from . import _caster_skills as shared

ORDER = 228.5  # place among the topics

PAGE = "Mercenary Skills"
ICONS, FRAMES, NO_ICON = "files/data/hd/global/ui/spells/submenu/skillicon.sprite", 48, 0
LEVELS = 50  # skill levels shown, as on the wiki
TOP = 99  # the highest mercenary level

# {page: (hireling.txt Act, the wiki's heading of the act, {section: skills.txt row or None})}
ACTS = {
    "Rogue Scout Skills": ("1", "Act 1: Rogue Scout", {
        "Auras": None, "Basic Attack": None, "Dodge": "Dodge", "Evade": "Evade",
        "Fire Arrow (Mercenary-Only)": "Merc Fire Arrow", "Exploding Arrow": "Exploding Arrow", "Vigor Aura": "Vigor",
        "Cold Arrow (Mercenary-Only)": "Merc Cold Arrow", "Freezing Arrow": "Freezing Arrow",
        "Meditation Aura": "Meditation", "Magic Arrow (Mercenary-Only)": "Merc Magic Arrow", "Strafe": "Strafe",
        "Slow Movement": "Slow Missiles"}),
    "Desert Guard Skills": ("2", "Act 2: Desert Guard", {
        "Basic Attack": None, "Jab": "Jab", "Defiance Aura": "Defiance", "Blessed Aim Aura": "Blessed Aim",
        "Thorns Aura": "Thorns"}),
    "Iron Wolf Skills": ("3", "Act 3: Iron Wolf", {
        "Fire Ball (Mercenary-Only)": "A3 Merc Fire Ball", "Meteor (Mercenary-Only)": "A3 Merc Meteor",
        "Fire Mastery (Mercenary-Only)": "A3 Mastery Fire", "Cleansing Aura": "Cleansing",
        "Ice Blast (Mercenary-Only)": "A3 Merc Ice Blast", "Blizzard (Mercenary-Only)": "A3 Merc Blizzard",
        "Cold Mastery (Mercenary-Only)": "A3 Mastery Cold", "Prayer Aura": "Prayer",
        "Lightning (Mercenary-Only)": "A3 Merc Lightning", "Static Field (Mercenary-Only)": "Merc Static Field",
        "Lightning Mastery (Mercenary-Only)": "A3 Mastery Ltng", "Holy Shock Aura": "Holy Shock"}),
    "Ascendant Skills": ("4", "Act 4: Ascendant", {
        "Mastery (Mercenary-Only)": "A4 Mastery", "Teeth": "Teeth", "Bone Spear": "Bone Spear",
        "Bone Armor": "Bone Armor", "Amplify Damage (Mercenary-Only)": "A4 AmpDmg", "Curse Mastery": "CurMas",
        "Holy Bolt": "Holy Bolt", "Fist of the Heavens": "Fist of the Heavens", "Holy Light": "Holy Light",
        "Sanctuary Aura": "Sanctuary"}),
    "Barbarian Mercenary Skills": ("5", "Act 5: Barbarian", {
        "Basic Attack": None, "Bash": "Bash", "Concentrate": "Concentrate", "Might Aura": "Might",
        "Whirlwind (Mercenary-Only)": "MonWhirlwind", "Battle Cry": "Battle Cry", "Battle Orders": "Battle Orders"}),
}

# The mercenary types, by a skill only that type has.
TYPES = {"Merc Fire Arrow": "Fire", "Merc Cold Arrow": "Cold", "Merc Magic Arrow": "Physical", "Jab": "Desert Guard",
         "A3 Merc Fire Ball": "Fire", "A3 Merc Ice Blast": "Cold", "A3 Merc Lightning": "Lightning",
         "Bash": "Combat", "MonWhirlwind": "Warcries"}
DIFFICULTY = {"2": "Nightmare", "3": "Hell"}
# Text of our own where the skill has no tooltip, or its tooltip speaks of the player's skill.
DESCRIPTIONS = {
    "Auras": "the auras of the mercenaries",
    "Basic Attack": "the mercenary's ordinary attack",
    "Merc Cold Arrow": "magically enhances your arrows or bolts by adding cold damage and a slowing effect",
    "MonWhirlwind": "a whirling dance of death that cuts a path through the legions of your enemies",
    "A3 Mastery Fire": "raises the mercenary's fire skills", "A3 Mastery Cold": "raises the mercenary's cold skills",
    "A3 Mastery Ltng": "raises the mercenary's lightning skills", "A4 Mastery": "gives life after kills and replenishes life",
    "CurMas": "lets one more curse stay on a monster the mercenary curses",
}


def meteor_ground(column):
    # the burning ground's damage a second, 75 times the table's, as the Meteor tooltip has it
    return lambda s, n: s.missile_damage("A3 Merc meteorfire", column, n, 75)


def mastery(column):
    """A passive's value at level n; the mercenary's own (hard) levels stop at the skill's highest level."""
    def value(skill, n):
        formula = skill.row[column].replace("blvl", str(min(n, int(skill.value("maxlvl")))))
        formula = formula.replace("lvl", str(n))
        if not re.fullmatch(r"[\d +*,()min-]+", formula):
            raise SystemExit(f"wiki: {skill.row['skill']} {column} is no formula of levels: {formula}")
        return eval(formula, {"__builtins__": {}, "min": min})  # noqa: S307 - digits, + * - and min only
    return value


def pierce(column):
    value = mastery(column)
    return lambda s, n: -value(s, n)


def attack_rating(s, n):
    return s.value("ToHit") + s.value("LevToHit") * (n - 1)


AR = ("Attack Rating +%", "floor", attack_rating)
ROWS = {
    "Merc Fire Arrow": [*shared.FIRE, AR],
    "Merc Cold Arrow": [*shared.COLD, ("Cold Length (seconds)", "dec", lambda s, n: s.length(n)), AR],
    "Merc Magic Arrow": [AR],  # its flat damage is left off: whether the weapon share scales it is unproven
    "A3 Merc Fire Ball": shared.FIRE,
    "A3 Merc Meteor": [*shared.damage("Physical", columns=("MinDam", "MaxDam")), *shared.FIRE,
                       ("Burning Damage (min)", "floor", meteor_ground("EMin")),
                       ("Burning Damage (max)", "floor", meteor_ground("EMax"))],
    "A3 Mastery Fire": [("Fire Damage +%", "floor", mastery("passivecalc1")),
                        ("Fire Resistance Pierce %", "floor", pierce("passivecalc2")),
                        ("Life after each Kill", "floor", mastery("passivecalc3"))],
    "A3 Merc Ice Blast": shared.COLD,
    "A3 Merc Blizzard": shared.COLD,
    "A3 Mastery Cold": [("Cold Damage +%", "floor", mastery("passivecalc1")),
                        ("Cold Resistance Pierce %", "floor", pierce("passivecalc2")),
                        ("Life after each Kill", "floor", mastery("passivecalc3"))],
    "A3 Merc Lightning": shared.LIGHTNING,
    "Merc Static Field": [("Enemy Lightning Resistance %", "floor", lambda s, n: s.resist_cut(n)),
                          ("Radius (yards)", "cut", lambda s, n: shared.yards(min(s.ln(1, n), 16)))],
    "A3 Mastery Ltng": [("Lightning Damage +%", "floor", mastery("passivecalc1")),
                        ("Life after each Kill", "floor", mastery("passivecalc2"))],
    "A4 Mastery": [("Life after each Kill", "floor", mastery("passivecalc1")),
                   ("Replenish Life", "floor", mastery("passivecalc2"))],
    "A4 AmpDmg": [("Enemy Physical Resistance %", "floor", lambda s, n: -(s.value("Param5") + s.value("Param6") * n)),
                  ("Duration (seconds)", "dec", lambda s, n: s.ln(3, n) / 25)],
    "MonWhirlwind": [("Damage +%", "floor", lambda s, n: s.ln(1, n))],
}
# Damage words of a synergy, by skills.txt EType.
ELEMENT = {"fire": "Fire ", "cold": "Cold ", "mag": "Magic ", "ltng": "Lightning "}
CAPPED = ("A3 Mastery Fire", "A3 Mastery Cold", "A3 Mastery Ltng", "A4 Mastery")
# Their formulas pass level 32 for the highest mercenaries; whether the game stops them there is unproven.
UNPROVEN_ABOVE_32 = ("Bone Armor", "A4 AmpDmg")
PLAIN_DAMAGE = ("Bash", "Concentrate", "Fist of the Heavens", "Holy Light")  # more than one kind of damage


def hires(rows, act, skill):
    """[(mercenary level, skill level, 32nds per level)] of one act's skill, from its hireling.txt rows."""
    found = set()
    for row in rows:
        if row["Version"] == "100" and row["Act"] == act:
            for i in range(1, 7):
                if row.get(f"Skill{i}") == skill:
                    found.add((int(row["Level"]), int(row[f"Level{i}"] or 0), int(row[f"LvlPerLvl{i}"] or 0)))
    return sorted(found)


def levels_by_mercenary(table, row, cap=False):
    """{mercenary level: skill level} from the level the skill can be used at."""
    out = {}
    for level in range(max(table[0][0], int(db.number(row["reqlevel"]))), TOP):
        hired, base, per = [hire for hire in table if hire[0] <= level][-1]
        found = base + ((level - hired) * per >> 5)
        if cap:
            found = min(found, int(db.number(row["maxlvl"])))
        if found and not (found > 32 and row["skill"] in UNPROVEN_ABOVE_32):
            out[level] = found
    return out


def first_reached(levels, count):
    """The mercenary level at which each skill level is first reached."""
    first = {}
    for merc, level in levels.items():
        first.setdefault(level, merc)
    return [str(first.get(level, "-")) for level in range(1, count + 1)]


def drops(levels):
    """[(mercenary level, before, after)] where the skill level goes down."""
    return [(merc, levels[merc - 1], level) for merc, level in levels.items()
            if merc - 1 in levels and level < levels[merc - 1]]


def chances(rows, act, skill):
    """{type or type with difficulty and level: percent} of `skill` (None: the ordinary attack)."""
    found = {}
    for row in rows:
        if row["Version"] != "100" or row["Act"] != act:
            continue
        own = {row[f"Skill{i}"]: int(row[f"Chance{i}"] or 0) for i in range(1, 7) if row.get(f"Skill{i}")}
        kind = next((TYPES[name] for name, chance in own.items() if name in TYPES and chance), None)
        default = int(row["DefaultChance"] or 0)
        weight = default if skill is None else own.get(skill, 0)
        if not kind or not weight:
            continue
        percent = int(weight * 100 / (default + sum(own.values())) + 0.5)
        found.setdefault(kind, []).append((percent, row["Difficulty"], int(row["Level"])))
    out = {}
    for kind, shown in found.items():
        usual = shown[0][0]
        out[kind] = usual
        for percent, difficulty, level in shown:
            if percent != usual:
                out[f"{kind}, hired in {DIFFICULTY[difficulty]}, from Merc Level {level}"] = percent
    return out


def own_synergies(context, row, names, tables, act):
    """The synergies of a mercenary skill's formulas from skills the same mercenary has."""
    formula = next((row.get(c) for c in ("EDmgSymPerCalc", "calc1") if "skill(" in (row.get(c) or "")), "")
    skills = {r["skill"]: r for r in context.gen.tables.table("skills")}
    own = [[r.get(f"Skill{i}") for i in range(1, 7)] for r in tables if r["Version"] == "100" and r["Act"] == act]
    together = {other for hired in own if row["skill"] in hired for other in hired}
    out = []
    for group, param, alone, single in re.findall(
            r"\(((?:skill\('[^']+'\.blvl\)(?: *\+ *)?)+)\) *\* *par(\d)|skill\('([^']+)'\.blvl\) *\* *par(\d)", formula):
        for other in re.findall(r"skill\('([^']+)'", group) if group else [alone]:
            if other not in names or other not in together:
                continue
            value = str(int(db.number(row[f"Param{param or single}"])))
            most = max(levels_by_mercenary(hires(tables, act, other), skills[other]).values())
            kind = "" if row["skill"] in PLAIN_DAMAGE else ELEMENT.get(row["EType"], "")
            limit = "" if other in UNPROVEN_ABOVE_32 else f" (up to Level {most})"
            out.append({"skill": names[other], "value": value,
                        "effect": f"+{value}% {kind}Damage per Level{limit}"})
    return out


def records(context, page):
    gen = context.gen
    act, _heading, sections = ACTS[page]
    try:
        table = {r["skill"]: r for r in gen.tables.table("skills")}
        descs = {r["skilldesc"]: r for r in gen.tables.table("skilldesc") if r["skilldesc"]}
        missiles = {r["Missile"]: r for r in gen.tables.table("missiles") if r["Missile"]}
        tables = gen.tables.table("hireling")
    except FileNotFoundError:  # a checkout without a table the topic needs has no pages
        return []
    if any(row_name and (row_name not in table or not hires(tables, act, row_name)) for row_name in sections.values()):
        return []
    # the shown names of every skill of the act, over all its pages
    names = {row_name: name.removesuffix(" (Mercenary-Only)").removesuffix(" Aura")
             for _act, _h, own in ACTS.values() if _act == act for name, row_name in own.items() if row_name}
    entries = []
    for name, row_name in sections.items():
        entry = {"name": name, "icon_frame": NO_ICON, "source": "pd2rx", "required_skills": [], "hard": {},
                 "fixed": {}, "rows": [], "synergies": [], "own": []}
        if row_name is None:
            entry.update(skill_id=0, required_level=1, description=DESCRIPTIONS[name])
            if name == "Basic Attack":
                entry["own"] = [(f"Attack Chance ({kind})", f"{percent}%")
                                for kind, percent in chances(tables, act, None).items()]
            if name == "Basic Attack" and act == "1":  # the wiki's act introduction; a trait of the monster
                entry["own"].append(("Innate Pierce Chance", "66%"))
            entries.append(entry)
            continue
        row = table[row_name]
        skill = shared.Skill(row, missiles, gen=gen)
        desc = descs.get(row["skilldesc"], {})
        text = DESCRIPTIONS.get(row_name) or shared.described(gen.tr(desc["str long"], ""))
        entry.update(skill_id=int(row["*Id"]), required_level=int(db.number(row["reqlevel"]) or 1), description=text)
        levels = levels_by_mercenary(hires(tables, act, row_name), row, row_name in CAPPED)
        entry["own"] = [(f"Attack Chance ({kind})", f"{percent}%")
                        for kind, percent in chances(tables, act, row_name).items()]
        entry["own"] += [("Level Drop", f"at Merc Level {merc}, from {before} to {after}")
                         for merc, before, after in drops(levels)]
        if len(set(levels.values())) == 1:  # a level that never changes is a fact, not a table
            entry["own"].append(("Skill Level", str(next(iter(levels.values())))))
        else:
            own_rows = ROWS.get(row_name, [])
            count = LEVELS if own_rows else max(levels.values())
            entry["rows"] = [{"label": "Merc Level", "values": first_reached(levels, count), "source": "pd2rx"}]
            entry["rows"] += [{"label": label, "values": shared.computed(skill, rounding, function, range(1, count + 1)),
                               "source": "pd2rx"} for label, rounding, function in own_rows]
        entry["synergies"] = own_synergies(context, row, names, tables, act)
        entries.append(entry)
    return entries


def wiki_bodies(text, heading):
    """{section: body} of one act, with the sections of "General Information"."""
    parts = re.split(r"^=(?!=) *(.+?) *=[ \t]*\n", text, flags=re.M)
    acts = {markup.plain(k): v for k, v in zip(parts[1::2], parts[2::2])}
    bodies = {markup.plain(k): v for k, v in source.sections(acts.get(heading, ""), 3).items()}
    general = source.sections(acts.get("General Information", ""), 2)
    return {**{markup.plain(k): v for k, v in general.items()}, **bodies}


def build(context):
    text = None
    found = []
    for page, (_act, heading, sections) in ACTS.items():
        entries = records(context, page)
        if entries and text is None:
            text = context.page(PAGE)
        bodies = {} if text is None else wiki_bodies(text, heading)
        order = list(sections)
        for entry in entries:
            name = entry["name"]
            own = entry.pop("own")
            entry["corrections"] = context.corrections(page, name)
            if text is not None:
                imported = shared.imported(context, page, entry, bodies.get(name, ""))
                # the wiki's level tables are ours from the tables; only checked statements ship
                imported["rows"] = []
                for key in ("facts", "notes", "synergies"):
                    imported[key] = [item for item in imported[key] if item["checked"]]
                imported["facts"] = [f for f in imported["facts"] if f["label"] not in ("Required Level", "Skill Level")]
                imported["facts"] += [{"label": label, "value": value, "checked": True, "corrected": False}
                                      for label, value in own]
                entry["imported"] = {"order": order.index(name), **imported}
            del entry["hard"], entry["required_skills"], entry["fixed"]
        if entries:
            found.append({"id": page, "title": page, "label": page, "wiki_page": PAGE, "entries": entries})
    return {"id": "mercenary-skills", "title": PAGE, "kind": "skills",
            **({"icons": {"sprite": ICONS, "frames": FRAMES},
                "all_page": {"id": PAGE, "title": PAGE, "wiki_page": PAGE,
                             "sections": [p["id"] for p in found]}} if found else {}),
            "pages": found}
