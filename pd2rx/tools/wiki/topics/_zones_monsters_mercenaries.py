"""The Mercenaries page (BRODIABLO/Diablo#2076).

The text is the PD2 wiki's Mercenaries page with our corrections. Its level tables are computed here from
hireling.txt instead of being copied; the wiki's damage rows are left off until a game check has proven them.
"""

import re

import item_database as db

from .. import source
from . import _zones_monsters_maps as maps

PAGE = "Mercenaries"
OWN_PAGE = "pd2rX Mercenaries"  # pd2rX's own changes are on this page (BRODIABLO/Diablo#2078)
AURAS = "Template:MercAuras"
TEMPLATE = "{{MercAuras}}"
ACTS = ((1, "Act 1 Rogue Scout"), (2, "Act 2 Desert Guard"), (3, "Act 3 Iron Wolf"), (4, "Act 4 Ascendant"),
        (5, "Act 5 Barbarian"))
HEAD = ["Level", "HP", "Def", "Str", "Dex", "AR", "Res"]
LEVELS = range(2, 99)
LEAST_LIFE = 40
STAT_COLUMNS = ("HP", "HP/Lvl", "Defense", "Def/Lvl", "Str", "Str/Lvl", "Dex", "Dex/Lvl", "AR", "AR/Lvl",
                "ResistFire", "ResistFire/Lvl")
EXAMPLE = re.compile(r"^\{\|[^\n]*\n\|\+ *(Example[^\n]*)\n\|-\n\|\n(.*?)\n\|\}", re.M | re.S)


def hireable(context):
    """The rows a player can hire: expansion rows of Acts 1 to 5 (Act 6 holds D2R's own, which nobody sells)."""
    acts = {str(act) for act, _name in ACTS}
    return [row for row in context.gen.tables.table("hireling") if row["Version"] == "100" and row["Act"] in acts]


def stat_row(context, act, level, difficulty):
    """The row a mercenary of this level scales from: the highest one not above it, else the first."""
    rows = [row for row in hireable(context) if row["Act"] == str(act) and row["Difficulty"] == str(difficulty)]
    rows = sorted((row for row in rows if row["Id"] == rows[0]["Id"]), key=lambda row: db.number(row["Level"]))
    return ([row for row in rows if db.number(row["Level"]) <= level] or rows[:1])[-1]


def values(context, act, level, difficulty=1):
    """[life, defense, strength, dexterity, attack rating, resistance] of a hired mercenary."""
    row = stat_row(context, act, level, difficulty)
    above = level - db.number(row["Level"])

    def grown(column, per, parts=1):
        return db.number(row[column]) + int(db.number(row[per]) * above / parts)  # the game truncates toward zero

    return [max(LEAST_LIFE, grown("HP", "HP/Lvl")),
            *(max(0, value) for value in (grown("Defense", "Def/Lvl"), grown("Str", "Str/Lvl", 8),
                                          grown("Dex", "Dex/Lvl", 8), grown("AR", "AR/Lvl"),
                                          grown("ResistFire", "ResistFire/Lvl", 4)))]


def stats_at(context, act, level, difficulty):
    """(life, defense, resistance), the three the difficulty example compares."""
    found = values(context, act, level, difficulty)
    return found[0], found[1], found[5]


def stat_rows(context, act):
    return [[str(level), *map(str, values(context, act, level))] for level in LEVELS]


def filled(context, body):
    """The body with each number our corrections ask the tables for."""
    highest = max(db.number(row["Level"]) for row in hireable(context))
    body = body.replace("{same_level}", str(highest))
    [pierce] = [row for row in context.gen.tables.table("skills") if row["skill"] == "RoguePierce"]
    body = body.replace("{pierce}", pierce["passivecalc1"])
    for name, difficulty in (("nm", 2), ("hell", 3)):
        for level in (36, 66, 67):
            life, defense, resist = stats_at(context, 1, level, difficulty)
            body = body.replace(f"{{{name}{level}}}", f"HP: {life}  Def: {defense}  Resist: {resist}")
    return body


def sections(text):
    """{entry name: wiki body}: the "=" sections, Skill Information split at its "==" sections."""
    found = {}
    for name, body in source.sections(text, 1).items():
        inner = source.sections(body, 2)
        found[name] = re.split(r"^==", body, maxsplit=1, flags=re.M)[0]
        found.update(inner)
    return found


def auras(context):
    [rows] = maps.wiki_tables(context.page(AURAS))
    return {"type": "table", "rows": [[maps.cell(cell) for cell in row] for row in rows]}


def notes(body):
    """The text under the level tables: the notes, then the wiki's folded example."""
    body = body[body.index("'''Notes:'''"):]
    found = maps.text_blocks(body)[1:]
    if example := EXAMPLE.search(body):
        found += [{"type": "h3", "text": example[1]}, *maps.text_blocks(example[2])]
    return found


def page(context):
    text = context.page(PAGE)
    bodies = {name: filled(context, context.corrected(PAGE, name, body)) for name, body in sections(text).items()}
    found = []

    def add(name, blocks, level=2):
        found.append({"name": name, "title": name, "level": level, "blocks": blocks, "links": {},
                      "corrections": [{**e, "text": filled(context, e["text"])}
                                      for e in context.corrections(PAGE, name)]})

    add("General", maps.text_blocks(bodies["General"]))
    add("Equipment", maps.text_blocks(bodies["Equipment"]))
    add("Skill Information", [*maps.text_blocks(bodies["Skill Information"])])
    before, _mark, after = bodies["Aura Changes"].partition(TEMPLATE)
    add("Aura Changes", [*maps.text_blocks(before), auras(context), *maps.text_blocks(after)], 3)
    add("Skill Changes", maps.text_blocks(bodies["Skill Changes"]), 3)
    stats = bodies["Stats"]
    add("Stats", maps.text_blocks(stats.partition("<li>")[0]))
    for act, name in ACTS:
        add(name, [{"type": "grid", "share": 0.12, "rows": [HEAD, *stat_rows(context, act)]}], 3)
    add("Notes", notes(stats), 3)
    add("Other Info", maps.text_blocks(bodies["Other Info"]))
    add("pd2rX Changes", [{"type": "p", "text": f"[[{OWN_PAGE}]]"}], 2)
    found[-1]["links"] = {OWN_PAGE: [OWN_PAGE, OWN_PAGE]}
    add("Sources", maps.text_blocks(bodies["Sources"]))
    return {"id": PAGE, "title": PAGE, "label": PAGE, "wiki_page": PAGE, "entries": found}
