"""Runes and gems from gems.txt."""

import re

import item_database as db

from ._bases_affixes import empty, missing, unlisted

ORDER = 402
PARTS = ("weapon", "helm", "shield")


def lines(context, row, part):
    found = [line for i in (1, 2, 3) if row[f"{part}Mod{i}Code"]
             for line in context.properties.lines(
                 *[row[f"{part}Mod{i}{p}"] for p in ("Code", "Param", "Min", "Max")])]
    return "; ".join(found) or "-"


def build(context):
    if missing(context, "gems", "misc") or unlisted(context, "Runes"):
        return empty("runes-gems", "Runes and Gems")
    gen = context.gen
    groups = {"Runes": [], "Gems": []}
    for row in gen.tables.table("gems"):
        base = gen.bases.get(row["code"])
        if not base:
            continue
        rune = re.fullmatch(r"r\d\d", row["code"])
        name = re.sub(r"\s+Rune(?:\s*\(#\d+\))?$", "", gen.base_name(base), flags=re.I) if rune else gen.base_name(base)
        cells = [name, str(db.number(base["levelreq"])), *(lines(context, row, part) for part in PARTS)]
        if rune:
            cells.insert(0, str(int(row["code"][1:])))
        groups["Runes" if rune else "Gems"].append((name, cells))
    effects = [["Weapon", 3], ["Chest and Helm", 3], ["Shield and Quiver", 3]]
    heads = {"Runes": [["#", 1], ["Rune", 2], ["Level", 1], *effects], "Gems": [["Gem", 3], ["Level", 1], *effects]}
    entries = []
    for group, found in groups.items():
        if not found:  # a partial gems.txt, as in the wiki tests
            continue
        rows = [{"name": name, "group": group, "row": cells, "corrections": []} for name, cells in found]
        rows[0].update(first=True, head=heads[group], notes=[])
        rows[-1]["last"] = True
        entries += rows
    page = {"id": "Runes", "title": "Runes & Gems", "label": "Runes & Gems", "wiki_page": "Runes", "entries": entries}
    return {"id": "runes-gems", "title": "Runes & Gems", "kind": "tables", "pages": [page],
            "all_page": {"id": "All Runes and Gems", "title": "All Runes and Gems", "wiki_page": "Runes",
                         "sections": ["Runes & Gems"]}}
