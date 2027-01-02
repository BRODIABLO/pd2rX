"""Item-Only Skills: the skills only an item or a set gives (BRODIABLO/Diablo#2071).

The wiki page is "Item Skills"; "Item-Only Skills" is its menu label.
"""

import item_database as db

from .. import markup, source
from . import _caster_skills as shared

ORDER = 229  # place among the topics

PAGE, TITLE = "Item Skills", "Item-Only Skills"
# The sheet of the skills no class owns. Blade Dance's icon is on the Assassin sheet and Bone Nova has none: a topic
# draws from one sheet, so both show its empty frame.
ICONS, FRAMES, NO_ICON = "files/data/hd/global/ui/spells/submenu/skillicon.sprite", 48, 0
# a class skill has its picture on that class's sheet, not on the item skills' one
CLASS_SHEETS = {"ass": {"sprite": "files/data/hd/global/ui/spells/assassin/asskillicon.sprite", "frames": 64}}
# Wiki rows left off: Blink's charges are no level table (own facts instead), and the cast breakpoints are unproven.
DROPPED = {"Enigma", "Naj's Puzzler", "Spellsteel", "Vampire Form FCR", "Necromancer FCR"}
TRANSFORMS = ("Vampire Form", "Delirium Form", "Cow Form")


def param(n):
    return lambda s: str(int(s.value(f"Param{n}")))


# {shown name: (skills.txt row, levels shown, rows, fixed values by the wiki's labels, items that give it)}
SKILLS = {
    "Blade Dance": ("Blade Dance", 60, [
        ("Damage +%", "floor", lambda s, n: s.ln(1, n)),
        ("Attack Rating +%", "floor", lambda s, n: s.value("ToHit") + s.value("LevToHit") * (n - 1)),
        ("Whirlwind Velocity %", "floor", lambda s, n: min(s.ln(5, n), 65)),
        shared.MANA], {}, [("runes", "Chaos")]),
    "Blink": ("Blink", 0, [], {}, [("uniqueitems", "Spellsteel"), ("runes", "Enigma"),
                                  ("setitem", "Naj's Puzzler")]),
    "Bone Nova": ("FingermageBossNova", 0, [], {
        "Projectiles": param(1),
        "Magic Damage": lambda s: f"{int(s.value('EMin'))}-{int(s.value('EMax'))}"},
        [("uniqueitems", "The Third Eye")]),
    "Lesser Fade": ("Lesser Fade", 10, [
        ("Reduces Curse Duration by %", "floor", lambda s, n: s.ln(3, n)),
        ("Physical Damage Reduction +%", "floor", lambda s, n: s.ln(7, n)),
        ("All Resistances +%", "floor", lambda s, n: s.ln(1, n))], {}, [("uniqueitems", "Spirit Ward")]),
    "Vampire Form": ("Vampire Form", 0, [], {
        "Maximum Curses +": lambda s: s.row["aurastatcalc4"], "Poison Damage +%": param(3),
        "Magic Damage +%": param(2), "Faster Cast Rate": param(1),
        "Life After Each Kill": lambda s: s.row["aurastatcalc5"]}, [("setitems", "Trang-Oul's Avatar")]),
    "Delirium Form": ("Delirium Form", 0, [], {"Physical Resistance Pierce %": lambda s: f"-{param(1)(s)}"},
                      [("runes", "Delirium")]),
    "Cow Form": ("Cow Form", 0, [], {
        "Damage +%": param(1), "Physical Damage Taken Reduced by %": param(3),
        "Better Chance of Getting Magic Items +%": param(2)}, [("setitems", "Cow King's Leathers")]),
}
# The items' names as the wiki's "Required Level" line writes them, where a skill has more than one.
SHORT = {"Spellsteel": "Spellsteel", "Enigma": "Enigma", "Naj's Puzzler": "Naj's Puzzler"}


def item_level(gen, table, name):
    """The level an item asks for: a unique's, a runeword's highest rune's, a set's highest piece's."""
    if table == "runes":
        row = next(r for r in gen.tables.table("runes") if r["*Rune Name"] == name)
        runes = {row[f"Rune{i}"] for i in range(1, 7) if row.get(f"Rune{i}")}
        return max(int(db.number(r["levelreq"])) for r in gen.tables.table("misc") if r["code"] in runes)
    table, column = {"uniqueitems": (table, "index"), "setitem": ("setitems", "index"), "setitems": (table, "set")}[table]
    return max(int(db.number(r["lvl req"])) for r in gen.tables.table(table) if r.get(column) == name)


def required_level(gen, items):
    if len(items) == 1:
        return item_level(gen, *items[0])
    return ", ".join(f"{item_level(gen, table, name)} ({SHORT[name]})" for table, name in items)


def blink_charges(gen, skill_id):
    """The charge facts of Blink, from the rows of the three items."""
    rows = {"Enigma": next(r for r in gen.tables.table("runes") if r["*Rune Name"] == "Enigma")}
    uniques = {r["index"]: r for r in gen.tables.table("uniqueitems")}
    rows["Naj's Puzzler"] = next(r for r in gen.tables.table("setitems") if r["index"] == "Naj's Puzzler")
    rows["Spellsteel"] = uniques["Spellsteel"]
    charges, restored = {}, {}
    for name, row in rows.items():
        code, value, count, count_of = (("T1Code", "T1Param", "T1Min", 8) if name == "Enigma"
                                        else ("prop", "par", "min", 13))
        for i in range(1, count_of):
            if row.get(f"{code}{i}") == "charged" and row[f"{value}{i}"] in ("Blink", skill_id):
                charges[name] = row[f"{count}{i}"]
            elif row.get(f"{code}{i}") == "rep-charge":
                restored[name] = round(100 / db.number(row[f"{value}{i}"]))
    return [("Blink Charges", ", ".join(f"{name} {n}" for name, n in charges.items())),
            ("Charges Restored", ", ".join(f"{name} 1 every {n} seconds" for name, n in restored.items()))]


def records(context):
    gen = context.gen
    try:
        table = gen.tables.table("skills")
        descs = {r["skilldesc"]: r for r in gen.tables.table("skilldesc") if r["skilldesc"]}
    except FileNotFoundError:  # a checkout without a table the topic needs has no pages
        return []
    by_name = {r["skill"]: r for r in table}
    if any(own[0] not in by_name for own in SKILLS.values()):
        return []
    entries = []
    for name, (row_name, levels, rows, fixed, items) in SKILLS.items():
        row = by_name[row_name]
        skill = shared.Skill(row, {}, gen=gen)
        desc = descs.get(row["skilldesc"], {})
        text = shared.described(gen.tr(desc["str long"], "")) if desc.get("str long") else ""
        frame = desc.get("IconCel")
        entries.append({
            "name": name, "skill_id": int(row["*Id"]),
            **icon(row["charclass"], frame),
            "description": text or "sends Teeth-like projectiles in all directions",
            "required_level": required_level(gen, items), "source": "pd2rx", "required_skills": [],
            "rows": [{"label": label, "values": shared.computed(skill, rounding, function, range(1, levels + 1)),
                      "source": "pd2rx"} for label, rounding, function in rows],
            "hard": {}, "fixed": {label: function(skill) for label, function in fixed.items()}, "synergies": []})
    return entries


def icon(charclass, frame):
    """The entry's picture: its frame, and the class's sheet when the skill has a class."""
    sheet = CLASS_SHEETS.get(charclass)
    if not frame or (charclass and not sheet):
        return {"icon_frame": NO_ICON}
    return {"icon_frame": int(db.number(frame)), **({"icons": sheet} if sheet else {})}


def own_facts(context, entry):
    """What the wiki's page lacks or writes as a table that is no level table."""
    if entry["name"] == "Blink":
        return blink_charges(context.gen, str(entry["skill_id"]))
    if entry["name"] in TRANSFORMS[1:]:
        speed = 3 if entry["name"] == "Delirium Form" else 4
        row = next(r for r in context.gen.tables.table("skills") if r["skill"] == entry["name"])
        ignore = [("Ignore Target's Defense", "yes")] if entry["name"] == "Delirium Form" else []
        return [*ignore, ("Faster Run/Walk +%", row[f"Param{speed}"])]
    return []


def same_as_ours(row, entry):
    """A wiki row that differs from ours only by stray markup inside its cells."""
    ours = next((r["values"] for r in entry["rows"] if r["label"] == row["label"]), None)
    return ours is not None and [v.replace("<p>", "") for v in row["values"]] == ours


def build(context):
    entries = records(context)
    text = context.page(PAGE) if entries else None
    bodies = {} if text is None else {markup.plain(k): v for k, v in source.sections(text, 2).items()}
    order = list(bodies)
    for entry in entries:
        name = entry["name"]
        entry["corrections"] = context.corrections(PAGE, name)
        if name in bodies:
            entry["imported"] = {"order": order.index(name), **shared.imported(context, PAGE, entry, bodies[name])}
            entry["imported"]["rows"] = [r for r in entry["imported"]["rows"] if r["label"] not in DROPPED and not same_as_ours(r, entry)]
        shared.publish(entry, own_facts(context, entry))
    found = [{"id": PAGE, "title": TITLE, "label": TITLE, "wiki_page": PAGE, "entries": entries}] if entries else []
    return {"id": "item-skills", "title": TITLE, "kind": "skills",
            **({"icons": {"sprite": ICONS, "frames": FRAMES}} if found else {}),
            "pages": found}
