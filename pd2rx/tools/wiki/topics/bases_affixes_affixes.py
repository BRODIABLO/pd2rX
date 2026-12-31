"""Affix pages from magicprefix.txt and magicsuffix.txt, in the game's groups."""

import re

import item_database as db

from .. import source
from ._bases_affixes import empty, intro, missing, unlisted

ORDER = 401
HEAD = [["Affix", 2], ["Attributes", 4], ["Item Types", 3], ["On", 1], ["Affix Level", 1], ["Req Level", 1],
        ["Frequency", 1]]
JEWEL = "jewl"
SIZE = 40  # groups of the game in one table
EXPLAINED = ("Magic Items", "Rare Items", "Crafted Items", "Affix Level")


def explanations(text):
    """[(heading, wikitext)] of the wiki's general text; its lists of item types and quality levels are not taken."""
    general = source.sections(text, 1).get("General Affix Info", "")
    lead = re.split(r"^==(?!=)", general, maxsplit=1, flags=re.M)[0]
    found = source.sections(general, 2)
    return [("Affix Rules", lead)] + [(h, found[h]) for h in EXPLAINED if h in found]


def records(context, table):
    """[(row, [cells])] of the affixes that can spawn."""
    gen = context.gen
    out = []
    for r in gen.tables.table(table):
        if r["spawnable"] != "1" or not db.number(r["frequency"]):
            continue
        lines = [line for i in (1, 2, 3) if r[f"mod{i}code"]
                 for line in context.properties.lines(*[r[f"mod{i}{p}"] for p in ("code", "param", "min", "max")])]
        types = db.values(*[r[f"itype{i}"] for i in range(1, 8)])
        without = db.values(*[r[f"etype{i}"] for i in range(1, 6)])
        words = ", ".join(map(gen.type_name, types))
        if without:
            words += " (not " + ", ".join(map(gen.type_name, without)) + ")"
        level = r["level"] + (f"-{r['maxlevel']}" if r["maxlevel"] else "")
        quality = {"1": "Magic, Rare", "3": "Rare"}.get(r["rare"], "Magic")
        out.append((types, db.number(r["group"]), [gen.tr(r["Name"], r["Name"]), "; ".join(lines) or "-", words,
                                                  quality, level, r["levelreq"] or "0", r["frequency"]]))
    return sorted(out, key=lambda item: item[1])


def entries(title, found):
    out = []
    for start in range(0, len(found), SIZE):
        part = found[start:start + SIZE]
        group = f"{title} Groups {part[0][1]} to {part[-1][1]} ({start + 1}-{start + len(part)})"
        rows = [{"name": cells[0], "group": group, "row": cells, "corrections": []} for _, _, cells in part]
        rows[0].update(first=True, head=HEAD, notes=[])
        rows[-1]["last"] = True
        out += rows
    return out


def build(context):
    if missing(context, "magicprefix", "magicsuffix") or unlisted(context, "Item Affixes"):
        return empty("item-affixes", "Item Affixes")
    tables = {table: records(context, table) for table in ("magicprefix", "magicsuffix")}
    jewel = [x for found in tables.values() for x in found if x[0] == [JEWEL]]
    rest = {table: [x for x in found if x[0] != [JEWEL]] for table, found in tables.items()}
    found = []
    for title, part in (("Prefix", rest["magicprefix"]), ("Suffix", rest["magicsuffix"]),
                        ("Jewel Affix", sorted(jewel, key=lambda x: x[1]))):
        found += entries(title, part)
    pages = [{"id": "Item Affixes", "title": "Item Affixes", "label": "Item Affixes", "wiki_page": "Item Affixes",
              "entries": found}]
    text = context.page("Item Affixes")
    if text is not None:
        pages[0]["imported_intro"] = intro(context, "Item Affixes", explanations(text), "Affix Tables")
    return {"id": "item-affixes", "title": "Item Affixes", "kind": "tables", "pages": pages,
            "all_page": {"id": "All Item Affixes", "title": "All Item Affixes", "wiki_page": "Item Affixes",
                         "sections": ["Item Affixes"]}}
