"""The Zones page (BRODIABLO/Diablo#2076): levels.txt by act, then the maps and the other areas a portal opens.

The explanations are the PD2 wiki's sections with our corrections; the Terror Zone text and groups come from
desecratedzones.json. `place` says for every row of levels.txt where it stands, or why it is not on the page.
"""

import json

import item_database as db

from .. import markup, source
from . import _zones_monsters_individual as individual
from . import _zones_monsters_maps as maps
from . import _zones_monsters_mercenaries as mercenaries
from . import _zones_monsters_monsters as monsters

ORDER = 600
TABLE = "files/data/global/excel/levels.txt"
TERROR = "files/data/hd/global/excel/desecratedzones.json"
LAST_CAMPAIGN = 132  # Worldstone Chamber; later rows are event areas and maps, whatever their Act cell says
LAST_EMPTY_ACT = 39  # levels.txt leaves Act empty only for Act 1, the Secret Cow Level being its last row
EVENTS = range(133, 138)  # Pandemonium Event, Uber Tristram and Colossal Summit: cube portals
RETIRED = range(138, 170)  # D2R Cartographer slots and arenas: nothing opens them
MAP_SPELL, UBER_SPELL = "16", "19"  # misc.txt pSpell of an item that opens the level in `len`
# Portals that code opens, which no table lists: (group, how a player gets there).
CODE_PORTALS = {
    170: ("Other zones", "Horadric Cube portal"),  # the Uber Map item stores the retired arena 145
    198: ("Maps", "Zhar's Sanctum"), 199: ("Maps", "Zhar's Sanctum"), 200: ("Maps", "Zhar's Sanctum"),
    205: ("Maps", "Portal after Rakanoth dies"), 212: ("Maps", "Portal after Kamyr dies"),
    220: ("Maps", "Tomb map event's gold portal"), 225: ("Other zones", "Portal in the Rathma fight"),
    226: ("Other zones", "Portal in the Rathma fight"), 228: ("Other zones", "Portal after Lucion dies"),
}
ACT_HEAD = ["Zone", "Normal", "NM", "Hell", "WP", "Hell density"]  # short, so a phone shows every column
AREA_HEAD = ["Zone", "Level", "Density", "Entered from"]
AREA_NOTE = "Level and density are the Hell values."
CUBE = "Horadric Cube portal"


def name_of(context, row):
    return context.gen.tr(row["LevelName"], row["Name"])


def place(context):
    """({level id: (group, how a player gets there)}, {level id or row name: why it is left off})."""
    rows = context.gen.tables.table("levels")
    opened = {}  # level id: the pSpell of the item that opens it
    for item in context.gen.tables.table("misc"):
        if item["pSpell"] in (MAP_SPELL, UBER_SPELL):
            opened[db.number(item["len"])] = item["pSpell"]
    maps = {level: row for row in rows if (level := db.number(row["Id"])) and opened.get(level) == MAP_SPELL}
    second = {}  # a level reached on foot from a map
    for level, row in maps.items():
        for i in range(8):
            target = db.number(row[f"Vis{i}"])
            if target > LAST_CAMPAIGN and target not in maps:
                second[target] = name_of(context, row)
    shown, left = {}, {}
    for number, row in enumerate(rows):
        level = db.number(row["Id"])
        if not level:
            left[row["Name"] or f"row {number + 2}"] = "not a level"
        elif level <= LAST_CAMPAIGN:
            if not row["Act"] and level > LAST_EMPTY_ACT:
                raise SystemExit(f"wiki: levels.txt {level} has no Act and is not an Act 1 level")
            shown[level] = (f"Act {db.number(row['Act']) + 1}", "")
        elif level in EVENTS:
            shown[level] = ("Other zones", CUBE)
        elif level in RETIRED:
            left[level] = "retired Cartographer slot or arena: no item or portal opens it"
        elif level in maps:
            shown[level] = ("Maps", "Map item")
        elif level in second:
            shown[level] = ("Maps", second[level])
        elif opened.get(level) == UBER_SPELL:
            shown[level] = ("Other zones", CUBE)
        elif level in CODE_PORTALS:
            shown[level] = CODE_PORTALS[level]
        else:
            left[level] = "no map item, level link or portal opens it"
    return shown, left


def level_tables(context):
    """{group: table rows}, rows that are the same in every cell written once (Tal Rasha's seven tombs)."""
    shown, _left = place(context)
    groups = {name: [] for name in (*(f"Act {n}" for n in range(1, 6)), "Maps", "Other zones")}
    for row in context.gen.tables.table("levels"):
        level = db.number(row["Id"])
        if level not in shown:
            continue
        group, how = shown[level]
        hell, density = (str(db.number(row[key]) or "") or "-" for key in ("MonLvlEx(H)", "MonDen(H)"))
        if group.startswith("Act"):
            cells = [name_of(context, row),
                     *(str(db.number(row[key]) or "") or "-" for key in ("MonLvlEx", "MonLvlEx(N)")), hell,
                     "" if row["Waypoint"] in ("", "255") else "yes", density]
        else:
            cells = [name_of(context, row), hell, density, how]
        if cells not in groups[group]:
            groups[group].append(cells)
    return {group: rows for group, rows in groups.items() if rows}


def level_85(context):
    """One line per group: every zone on the page whose Hell area level is 85."""
    shown, _left = place(context)
    found = {}
    for row in context.gen.tables.table("levels"):
        level = db.number(row["Id"])
        if level in shown and db.number(row["MonLvlEx(H)"]) == 85:
            names = found.setdefault(shown[level][0], [])
            if name_of(context, row) not in names:
                names.append(name_of(context, row))
    return [f"**{group}** - {', '.join(names)}" for group, names in sorted(found.items())]


def terror(context):
    """The Terror Zone text and its groups, which stand in for the PD2 wiki's Corrupted Zones."""
    path = context.gen.tables.root / TERROR
    if not path.exists():
        return []
    config = json.loads(path.read_text(encoding="utf-8-sig"))["desecrated_zones"][0]
    difficulties = config["game_difficulties"]["expansion"]
    defaults = [difficulties[name]["defaults"] for name in ("normal", "nightmare", "hell")]
    bounds = [f"{d['bound_incl_min']}-{d['bound_incl_max']} in {name}"
              for d, name in zip(defaults[:2], ("Normal", "Nightmare"))]
    hell = defaults[2]
    low, high, bonus = hell["bound_incl_min"], hell["bound_incl_max"], hell["boost_experience_percent"]
    hell_level = (f"zones below level {low} rise to level {low}" if low == high
                  else f"zones are held to level {low}-{high}")
    hell_experience = f"Monsters give {bonus}% more experience." if bonus else "Experience is normal."
    odds = {row["Treasure Class"]: row["Unique"] for row in context.gen.tables.table("treasureclassex")}
    levels = {db.number(row["Id"]): row for row in context.gen.tables.table("levels")}
    rows = [["Act", "Zones"]]
    for group in config["zones"]:
        members = [levels[part["level_id"]] for part in group["levels"]]
        names = list(dict.fromkeys(name_of(context, row) for row in members))
        rows.append([str(db.number(members[0]["Act"]) + 1), ", ".join(names)])
    rows[1:] = sorted(rows[1:], key=lambda row: row[0])
    return [{"type": "ul", "items": [
        "D2R's Terror Zones stand in for PD2's Corrupted Zones. One group of zones is terrorized at a time, and the "
        f"group changes every {config['zone_duration_minutes']} minutes, also during a game.",
        "They appear in all three difficulties, ladder and non-ladder, and have no Heralds. A game has them once Eve "
        "of Destruction is completed in that difficulty, and completing it starts the zone in the same game.",
        f"In Normal and Nightmare, monsters there are {defaults[0]['boost_level']} levels above the level the host had on "
        f"joining, held to {bounds[0]} and {bounds[1]}, and never below their normal level. They give "
        f"{defaults[0]['boost_experience_percent']}% more experience. The number of monsters does not change.",
        f"In Hell, {hell_level}, and most zones hold "
        "1.5 to 4.5 times as many monsters, as in PD2. Flayer Jungle has 10% more. The Secret Cow Level, the Valley of "
        f"Snakes and the three hell pits of Act 5 keep their normal number. {hell_experience}",
        "PD2 picks its Corrupted Zone once per game, in Hell only, and raises it to level 85.",
        "Each monster killed in an active Terror Zone can drop a Worldstone Shard (1 in "
        f"{int(odds['Corrupted Zone']):,}), a T1 map (1 in {int(odds['Corrupted Zone T1 Maps']):,}) or the Talisman of "
        f"Transgression (1 in {int(odds['lucc']):,}). More players raise these odds.",
        f"There are {len(config['zones'])} groups."]},
        {"type": "table", "rows": rows}]


def blocks(body):
    """The blocks of a wiki section without its tables: paragraphs, '''bold''' lines as headings and lists."""
    found = []
    for line in body.split("{|")[0].split("\n"):
        line = line.strip()
        text = markup.plain(line.lstrip("*"))
        if not text or line.startswith((":", "=")):  # ":" lines are the footnotes of the wiki's own table
            continue
        if line.startswith("*"):
            if not (found and found[-1]["type"] == "ul"):
                found.append({"type": "ul", "items": []})
            found[-1]["items"].append(text)
        elif line.startswith("'''"):
            found.append({"type": "h3", "text": text})
        else:
            found.append({"type": "p", "text": text})
    return found


SHORT = {"Physical": "Phys", "Lightning": "Light", "Poison": "Pois"}


def immunity_rows(body):
    """The wiki's immunity chart as corrected, without its column of pre-PD2 levels."""
    table = body.split("{|", 1)[1].split("\n|}")[0]
    rows = []
    for part in table.split("\n|-"):
        for line in part.split("\n"):
            line = markup.plain(line.replace("<br>", " "))
            if line.startswith("!"):
                head = [cell.strip().removesuffix(" Immunes") for cell in line[1:].split("!!")][:-1]
                rows.append([SHORT.get(cell, cell) for cell in head])
            elif line.startswith("|") and not line.startswith(("|+", "|}")):
                rows.append([cell.strip() for cell in line[1:].split("||")][:-1])
    return rows


def entries(context, text):
    """The page's sections in the PD2 wiki's order; an entry's name is the wiki heading its corrections name."""
    bodies = {} if text is None else source.sections(text, 2)
    bodies = {markup.plain(title): context.corrected("Zones", markup.plain(title), body)
              for title, body in bodies.items()}
    found = []

    def add(name, content, title=None, level=2, covers=()):
        # `covers`: the zones its tables show, so check_wiki.py knows that they have a page
        found.append({"name": name, "title": title or name, "level": level, "blocks": content, "covers": list(covers),
                      "corrections": context.corrections("Zones", name)})

    if "General" in bodies:
        add("General", blocks(bodies["General"]))
    add("Zone Levels", [])
    for group, rows in level_tables(context).items():
        head = ACT_HEAD if group.startswith("Act") else AREA_HEAD
        note = [] if group.startswith("Act") else [{"type": "p", "text": AREA_NOTE}]
        add(group, [*note, {"type": "grid", "rows": [head, *rows]}], level=3, covers=[row[0] for row in rows])
    body = bodies.get("Level 85 Zone Info")
    content = blocks(body) if body else []
    content += [{"type": "h3", "text": "Level 85 Zones"}, {"type": "ul", "items": level_85(context)}]
    if body:
        content += [{"type": "h3", "text": "Immunities"}, {"type": "table", "rows": immunity_rows(body), "names": True}]
    add("Level 85 Zone Info", content)
    if zones := terror(context):
        add("Corrupted Zones", zones, title="Terror Zones")
    return found


def build(context):
    pages = []
    if (context.gen.tables.root / TABLE).exists():
        pages.append({"id": "Zones", "title": "Zones", "label": "Zones", "wiki_page": "Zones",
                      "entries": entries(context, context.page("Zones"))})
    if (context.gen.tables.root / "files/data/global/excel/magicprefix.txt").exists():
        pages.append(maps.page(context))
        each = individual.page(context)
        if each["entries"]:  # all of it is imported text
            pages.append(each)
        pages += monsters.pages(context)
        if context.checkout is not None:  # its tables stand under imported text
            pages.append(mercenaries.page(context))
    every = {"id": "All World Pages", "title": "All World Pages", "wiki_page": "Zones" if pages else "Main Page",
             "sections": ["Zones", "Maps", "Individual Maps", "Monsters", "Pinnacle Bosses", "Mercenaries"]}
    return {"id": "zones-monsters", "title": "World", "kind": "zones_monsters", "all_page": every, "pages": pages}
