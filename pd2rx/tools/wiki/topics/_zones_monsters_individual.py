"""The "Individual Maps" half of the Maps page (BRODIABLO/Diablo#2076): every tier and the unique maps.

The text is the PD2 wiki's with our corrections. Which monsters a map holds comes from
_zones_monsters_maps.json (monstats ids per map); their names, resistances, type and drain, and the
"Other Attributes" of the unique maps, are read from pd2rX's tables.
"""

import json
import re
from pathlib import Path

from .. import markup, source
from . import _zones_monsters_maps as maps

PAGE = "Maps"
PAGE_ID = "Individual Maps"
MONSTERS = Path(__file__).with_name("_zones_monsters_maps.json")
SECTION = "Individual Maps"
INTRO = "Individual Maps"
SOURCE_NOTE = "Source of Information on this Page"
SOURCE_MARK = f'<noinclude><span class="emphasis">{SOURCE_NOTE}</span></noinclude>'
OTHER = "Other Attributes:"
# Words for the properties of unique maps that no affix has.
UNIQUE_ONLY = {
    "map-mon-deadlystrike": ("Monsters have X% Chance of Deadly Strike",),
    "map-mon-cannotbefrozen": ("Monsters cannot be frozen",),
    "map-play-speed-all": ("Players have +X% Attack and Cast Speed", "Players have +X% to Velocity"),
}
# The wiki lists these under "Unique Attributes" for these maps, so the built list leaves them out.
SAID_ABOVE = {"City of Ureh": ("map-mon-dropweapons", "map-mon-droparmor")}
# How misc.txt names a map item when the wiki heading differs.
ITEM_NAMES = {"Ruins of Viz'jun": "Ruins of Viz-Jun", "Djinns Domain": "Djinn's Domain",
              "Descent from Mount Arreat": "Descent From Mount Arreat"}


def sections(text):
    """{entry name: wiki body} in page order: the intro, each tier, each map, then the source note."""
    body = re.sub(r"<!--.*?-->", "", source.sections(text, 2)[SECTION], flags=re.S)
    body, mark, note = body.partition(SOURCE_MARK)
    found = {INTRO: body.partition("\n===")[0] + "\n"}
    for tier, part in source.sections(body, 3).items():
        found[markup.plain(tier)] = part.partition("\n====")[0] + "\n"
        found.update({markup.plain(name).strip(): inner for name, inner in source.sections(part, 4).items()})
    if mark:
        found[SOURCE_NOTE] = note
    return found


def monster_table(context, ids):
    rows = {row["Id"]: row for row in context.gen.tables.table("monstats")}
    return {"type": "grid", "rows": [maps.MONSTER_HEAD, *(maps.monster_row(context, rows[i]) for i in ids)]}


def map_code(context, name):
    for item in context.gen.tables.table("misc"):
        if re.fullmatch(r"m\d\d", item["code"]):
            title = re.sub("\xffc.", "", context.gen.tr(item["namestr"], item["name"])).removesuffix(" Map")
            if ITEM_NAMES.get(title, title) == name:
                return item["code"]
    return None


def attributes(context, name):
    """What a unique map does to its players and monsters, from its row of uniqueitems.txt."""
    code = map_code(context, name)
    [row] = [r for r in context.gen.tables.table("uniqueitems") if r["code"] == code]
    found = []
    for n in range(1, 13):
        prop = row.get(f"prop{n}")
        if not prop or prop in SAID_ABOVE.get(name, ()):
            continue
        if prop.startswith(maps.ADD_MONSTER):
            found.append(maps.attribute(context, prop))
            continue
        texts = UNIQUE_ONLY.get(prop) or ([maps.ATTRIBUTES[prop]] if prop in maps.ATTRIBUTES else [])
        values = maps.span({prop: (int(row[f"min{n}"]), int(row[f"max{n}"]))}, prop)
        if "-" in values:
            values = f"[{values}]"
        found += [re.sub(r"\bX\b", values, text) for text in texts if prop not in maps.NO_VALUE or text]
    return found


def blocks(context, name, body, ids):
    text = maps.text_blocks(body)
    for i, block in enumerate(text):
        if block == {"type": "p", "text": OTHER}:
            text[i + 1] = {"type": "ul", "items": attributes(context, name)}
    return ([monster_table(context, ids)] if ids else []) + text


def entries(context, text):
    if text is None:
        return []
    monsters = json.loads(MONSTERS.read_text(encoding="utf-8"))
    found = []
    for name, body in sections(text).items():
        body = context.corrected(PAGE_ID, name, body)
        level = 3 if name in monsters else 2
        found.append({"name": name, "title": name, "level": level,
                      "blocks": blocks(context, name, body, monsters.get(name)),
                      "corrections": context.corrections(PAGE_ID, name)})
    return found


def page(context):
    return {"id": PAGE_ID, "title": PAGE_ID, "label": PAGE_ID, "wiki_page": PAGE,
            "entries": entries(context, context.page(PAGE))}
