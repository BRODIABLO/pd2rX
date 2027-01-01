"""The general half of the Maps page (BRODIABLO/Diablo#2076): events, map recipes, affixes and immunes.

The text and the recipe and immunity tables are the PD2 wiki's with our corrections. The affix lists and the
resistances of the monsters they add come from magicprefix.txt, magicsuffix.txt and monstats.txt.
"""

import html
import re

import item_database as db

from .. import markup, source

PAGE = "Maps"
TABLES = ("magicprefix", "magicsuffix")
TIERS = ("t1m", "t2m", "t3m")  # a T2 map is also a t1m item, a T3 map both (itemtypes.txt); t4m is a Dungeon
EXP, DENSITY, FIND = "map-play-addxp", "map-glob-density", "map-play-mag-gold%"
ADD_MONSTER = "map-glob-add-mon-"
# What an affix does, by the first property of its row, in the PD2 wiki's words.
ATTRIBUTES = {
    "map-play-ac%": "Players have -X% Enhanced Defense",
    "map-play-block": "Players have -X% Chance to Block",
    "map-play-balance1": "Players have -X% Faster Hit Recovery",
    "map-play-res-all": "Players have -X% to All Resistances",
    "map-play-regen": "Players have -X Drain Life",
    "map-mon-curseresist-hp%": "Monsters have X% Curse Duration Reduction",
    "map-mon-lifesteal-hp%": "Monsters have X% Life Stolen per Hit",
    "map-mon-hp%": "Monsters have X% Increased Maximum Life",
    "map-mon-att-cast-speed": "Monsters have +X% Increased Cast and Attack Speed",
    "map-mon-velocity%": "Monsters have X% increased Velocity",
    "map-mon-red-dmg": "Monsters take X Reduced Physical Damage",
    "map-mon-balance1": "Monsters have +X% Faster Hit Recovery",
    "map-mon-att-pierce": "Monsters have +X% Attack Rating and Chance to Pierce",
    "map-mon-crush": "Monsters have X% Chance of Crushing Blow",
    "map-mon-openwounds": "Monsters have X% Chance of Open Wounds",
    "map-mon-ed%": "Monsters have +X% Enhanced Physical Damage",
    "map-mon-ac%": "Monsters have +X% Enhanced Defense",
    "map-mon-regen": "Monsters have +X Replenish Life",
    "map-mon-extra-fire": "Monsters have +X% to Fire Skill Damage",
    "map-mon-extra-cold": "Monsters have +X% to Cold Skill Damage",
    "map-mon-extra-ltng": "Monsters have +X% to Lightning Skill Damage",
    "map-mon-extra-pois": "Monsters have +X% to Poison Skill Damage",
    "map-mon-phys-as-extra-fire": "Monsters have +X% of Physical Damage as Extra Fire Damage",
    "map-mon-phys-as-extra-cold": "Monsters have +X% of Physical Damage as Extra Cold Damage",
    "map-mon-phys-as-extra-ltng": "Monsters have +X% of Physical Damage as Extra Lightning Damage",
    "map-mon-phys-as-extra-pois": "Monsters have +X% of Physical Damage as Extra Poison Damage over 5 seconds",
    "map-mon-phys-as-extra-mag": "Monsters have +X% of Physical Damage as Extra Magic Damage",
    "map-mon-abs-fire%": "Monsters have X% Fire Absorb",
    "map-mon-abs-cold%": "Monsters have X% Cold Absorb",
    "map-mon-abs-ltng%": "Monsters have X% Lightning Absorb",
    "map-mon-abs-mag%": "Monsters have X% Magic Absorb",
    "map-mon-splash": "Monster Melee Attacks Deal Splash Damage",
    "map-mon-dropweapons": "Monsters have X% chance to drop additional weapons",
    "map-mon-droparmor": "Monsters have X% chance to drop additional armor",
    "map-mon-dropcrafting": "Monsters have X% chance to drop additional jewelry & charms",
    "map-glob-monsterrarity": "Monster Rarity +X%",
    "map-glob-extra-boss": "Map Contains an additional Boss",
}
NO_VALUE = ("map-mon-splash", "map-glob-extra-boss")  # their min and max are a skill level or a count of one
RESISTANCES = ("ResDm(H)", "ResMa(H)", "ResFi(H)", "ResLi(H)", "ResCo(H)", "ResPo(H)")
GRID_HEAD = ["Affix", "Maps", "X", "Density", "Exp", "MF/GF"]
MONSTER_HEAD = ["Monster", "Phys", "Magic", "Fire", "Light", "Cold", "Pois", "Type", "Drain"]
IMMUNE_HEAD = ["Map", "Tier", "Phys", "Magic", "Fire", "Light", "Cold", "Pois"]


def mods(row):
    """{property: (min, max, param)} of one affix row."""
    return {row[f"mod{i}code"]: (db.number(row[f"mod{i}min"]), db.number(row[f"mod{i}max"]), row[f"mod{i}param"])
            for i in (1, 2, 3) if row[f"mod{i}code"]}


def span(found, code):
    """A property's range without its sign, "-" when the row does not carry it."""
    if code not in found:
        return "-"
    low, high = sorted(abs(value) for value in found[code][:2])
    return str(low) if low == high else f"{low}-{high}"


def item_types(row):
    return {row[f"itype{i}"] for i in range(1, 5)} - {""}


def maps_of(types):
    """Which maps can roll a row, from its item types."""
    tiers = [n for n in (1, 2, 3) if set(TIERS[:n]) & types]
    found = [] if not tiers else [f"T{tiers[0]}" if len(tiers) == 1 else f"T{tiers[0]}-T{tiers[-1]}"]
    return ", ".join(found + (["Dungeon"] if "t4m" in types else []))


def live_rows(context, table):
    """The table's rows that a map can roll."""
    return [row for row in context.gen.tables.table(table)
            if row["spawnable"] == "1" and db.number(row["frequency"]) > 0 and item_types(row) & {*TIERS, "t4m"}]


def families(context):
    """[(P or S, name, first property, rows)]: the bands of one affix, which its later rows name otherwise."""
    found = {}
    for table in TABLES:
        for row in live_rows(context, table):
            key = (table, row["group"], row["mod1code"])
            if key not in found:
                name = context.gen.tr(row["Name"], row["Name"]).removeprefix("of the ").removeprefix("of ")
                found[key] = ("P" if table == "magicprefix" else "S", name, row["mod1code"], [])
            found[key][3].append(row)
    return list(found.values())


def attribute(context, code):
    if not code.startswith(ADD_MONSTER):
        return ATTRIBUTES[code]
    # the game's own line for the stat: it names the monster the row adds
    prop = next(p for p in context.gen.tables.table("properties") if p["code"] == code)
    stat = next(s for s in context.gen.tables.table("itemstatcost") if s["Stat"] == prop["stat1"])
    return context.gen.tr(stat["descstrpos"], stat["descstrpos"])


def attribute_rows(context):
    """The key of the two grids: every affix once, with what it does and what limits it."""
    usual = {}  # table letter and `rare`: its most common frequency
    every = families(context)
    for letter, _name, _code, rows in every:
        for row in rows:
            usual.setdefault((letter, row["rare"]), []).append(db.number(row["frequency"]))
    usual = {key: max(set(values), key=values.count) for key, values in usual.items()}
    found = [["Affix", "P/S", "Attributes", "Notes"]]
    for letter, name, code, rows in every:
        notes = []
        if all(2 * db.number(r["frequency"]) == usual[letter, r["rare"]] for r in rows):
            notes.append("Half as common")
        if not any("t4m" in item_types(r) for r in rows):
            notes.append("T1-T3 maps only")
        found.append([name, letter, attribute(context, code), ", ".join(notes)])
    return found


def grid_rows(context, rare):
    """One line per band of the rows that magic and rare maps roll (`rare`), or magic maps only."""
    found = [GRID_HEAD]
    for _letter, name, code, rows in families(context):
        for row in rows:
            if (row["rare"] == "1") != rare:
                continue
            values = mods(row)
            own = "-" if code in NO_VALUE or code.startswith(ADD_MONSTER) else span(values, code)
            found.append([name, maps_of(item_types(row)), own,
                          span(values, DENSITY), span(values, EXP), span(values, FIND)])
    return found


def monster_row(context, row):
    kind = "Demon" if row["demon"] == "1" else "Undead" if "1" in (row["lUndead"], row["hUndead"]) else ""
    return [re.sub("\xffc.", "", context.gen.tr(row["NameStr"], row["NameStr"])),
            *(str(db.number(row[key]) or "-") for key in RESISTANCES), kind or "-", str(db.number(row["Drain(H)"]))]


def added_monsters(context):
    """Resistances of the monsters the affixes add; the row's value counts monstats rows without "Expansion"."""
    monsters = [row for row in context.gen.tables.table("monstats") if row["Id"] != "Expansion"]
    found = [MONSTER_HEAD]
    for _letter, _name, code, rows in families(context):
        if code.startswith(ADD_MONSTER):
            found.append(monster_row(context, monsters[mods(rows[0])[code][0]]))
    return found


LISTED = re.compile(r"(\u2022|\d\.)\s")  # a part of a cell that is an item of a list


def join(parts):
    """A cell's lines as one: ";" between them, and a list reads as "of: this, that, the other. Next"."""
    out, listed = "", False
    for part in parts:
        item = LISTED.match(part)
        if item:
            part = part.removeprefix("\u2022").strip()
            mark = " " if out.endswith(":") else ", "
        else:
            mark = (" " if out.endswith((".", ":")) else ". ") if listed else "; "
        out += (mark if out else "") + part
        listed = bool(item)
    return out


def cell(text, lines=False):
    """One cell of a wiki table as plain text; its line breaks become ";", or stay with `lines`."""
    text = re.sub(r"^\s*[\w-]+=[^|\[]*\|", "", text)  # rowspan="2" | and style="..." |
    parts = [html.unescape(markup.plain(part)).replace("\xa0", " ").strip()
             for part in re.split(r"(?:<br\s*/?>\s*)+", text)]
    if lines:
        return "\n".join(re.sub("^\u2022 *", "- ", part) for part in parts if part)
    joined = join(part for part in parts if part)
    return joined.replace(".;", ".")


def cells(line):
    return re.split(r"\|\||!!", line[1:])


def wiki_tables(body):
    """[[raw cells per row]] of every table in a section; a row may go over several lines."""
    found = []
    for table in re.findall(r"^\{\|[^\n]*\n(.*?)^\|\}", body, re.M | re.S):
        rows = [re.sub(r"\n(?![|!])", " ", part.strip()) for part in re.split(r"^\|-.*$", table, flags=re.M)]
        found.append([[c for line in row.split("\n") if not line.startswith("|+") for c in cells(line)]
                      for row in rows if row and not row.startswith("|+")])
    return found


def text_blocks(body):
    """Paragraphs and lists of a section without its tables; a ":" line stands one level under the list item above
    it. A list with sub-items also says each item's level."""
    found, depth = [], 0
    for line in re.sub(r"^\{\|.*?^\|\}", "", body, flags=re.M | re.S).split("\n"):
        line = line.strip()
        after = line.startswith(":")
        bullet = line.startswith("*")
        text = markup.plain(html.unescape(line.lstrip(":" if after else "*"))).replace("\xa0", " ")
        # a footnote's stars: a text that opens with "**" would be read as bold markup
        text = re.sub(r"^(\*+)\s*", r"(\1) ", text) if after else text
        if not text or line.startswith("="):
            continue
        if after and found and found[-1]["type"] == "ul":
            found[-1]["items"].append(text)
            found[-1]["levels"].append(depth + 1)
        elif bullet:
            if not (found and found[-1]["type"] == "ul"):
                found.append({"type": "ul", "items": [], "levels": []})
            depth = len(line) - len(line.lstrip("*"))
            found[-1]["items"].append(text)
            found[-1]["levels"].append(depth)
        else:
            found.append({"type": "p", "text": text})
    for block in found:
        if set(block.get("levels", ())) == {1}:
            del block["levels"]
    return found


def recipe_blocks(body):
    """The section's two wiki tables: the crafting items (orbs, then ears) and the recipes without one."""
    items, recipes = wiki_tables(body)
    head = ["Item", "Additional Ingredients", "Map Affixes", "Notes"]
    orbs, ears, shared, carried, left = [head], [head[:3]], "", "", 0
    target = orbs
    for row in items[1:]:
        if row[1].strip() == "Item":  # the second header row starts the ears
            target = ears
            continue
        row = row[1:]  # the icon
        if len(row) == 2 + (target is orbs) and left:  # under a cell that spans rows
            if target is orbs:
                row.insert(2, carried)
            left -= 1
        elif spanned := re.match(r'\s*rowspan="(\d+)"', row[2] if target is orbs else row[-1]):
            left = int(spanned[1]) - 1
            if target is orbs:
                carried = row[2]
            elif len(row) > 3:
                shared = row.pop()
        target.append([cell(c) for c in row])
    return [{"type": "table", "rows": orbs},
            {"type": "h3", "text": "Corrupted Ears"},
            {"type": "table", "rows": ears},
            {"type": "p", "text": f"Shared by all ears: {cell(shared)}"},
            {"type": "h3", "text": "Other Recipes"},
            *text_blocks(body.partition("\n|}")[2].partition("{|")[0]),
            {"type": "table", "rows": [[cell(c) for c in row] for row in recipes]}]


def immune_rows(body):
    """The wiki's immunity chart as corrected, the map's name first."""
    [table] = wiki_tables(body)
    found = [IMMUNE_HEAD]
    for row in table[1:]:
        values = [cell(c) or "-" for c in row]
        if len(values) == len(IMMUNE_HEAD):
            found.append([values[1], values[0], *values[2:]])
    return found


def affix_blocks(context, body):
    # the wiki's own list is read from the tables instead; its notes stay around ours
    before, _mark, after = body.partition("{|")
    last = body.rpartition("\n|}")[2]
    notes = after.partition("\n|}")[2].partition("{|")[0]
    added = [{"type": "h3", "text": "List of Map Affixes"},
             {"type": "table", "rows": attribute_rows(context)},
             {"type": "h3", "text": "Magic and rare maps"},
             {"type": "grid", "rows": grid_rows(context, True)},
             {"type": "h3", "text": "Magic maps only"},
             {"type": "p", "text": "Magic maps can also roll these stronger rows. Rare maps cannot."},
             {"type": "grid", "rows": grid_rows(context, False)}]
    return [*text_blocks(before), *added, *text_blocks(notes),
            {"type": "h3", "text": "Resistances of Monsters Added by Affixes"},
            {"type": "table", "rows": added_monsters(context)}, *text_blocks(last)]


def sections(text):
    """{entry name: wiki body}: the text before the first "===" and each "===" section of General Info."""
    general = source.sections(text, 2)["General Info"]
    return {"General Info": general.partition("\n===")[0] + "\n",
            **{markup.plain(k): v for k, v in source.sections(general, 3).items()}}


def entries(context, text):
    bodies = {} if text is None else {name: context.corrected(PAGE, name, body)
                                      for name, body in sections(text).items()}
    found = []
    for name in ("General Info", "Map Events", "Map Modification", "Affixes", "Immunes"):
        body = bodies.get(name)
        if name == "Affixes":
            blocks = affix_blocks(context, body or "")
        elif body is None:
            continue
        elif name == "Map Modification":
            blocks = [*text_blocks(body.partition("{|")[0]), *recipe_blocks(body)]
        elif name == "Immunes":
            before, _mark, after = body.partition("{|")
            blocks = [*text_blocks(before), {"type": "grid", "rows": immune_rows(body)},
                      *text_blocks(after.partition("\n|}")[2])]
        else:
            blocks = text_blocks(body)
        found.append({"name": name, "title": name, "level": 2 if name == "General Info" else 3, "blocks": blocks,
                      "corrections": context.corrections(PAGE, name)})
    return found


def page(context):
    return {"id": PAGE, "title": "Maps", "label": "Maps", "wiki_page": PAGE,
            "entries": entries(context, context.page(PAGE))}
