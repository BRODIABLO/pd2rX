"""Affix pages from magicprefix.txt and magicsuffix.txt, in the game's groups."""

import re

import item_database as db

from .. import source
from ._bases_affixes import empty, hyphenated, intro, missing, stats, type_name, unlisted

ORDER = 401
# Column weights: each column holds its longest word of the tables at the in-game text size.
HEAD = [["Affix", 20], ["Attributes", 29], ["Item Types", 19], ["On", 9], ["Affix Level", 9], ["Req Level", 8],
        ["Frequency", 14]]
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
    """[(row, [cells])] of the affixes that can spawn. A type without a base that drops, as the PvP charms, is not
    named, and a row with no type left is not listed."""
    gen = context.gen
    bases = [(gen.ancestors(db.values(b["type"], b["type2"])), b["type"]) for b in gen.bases.values()
             if b["spawnable"] == "1"]
    exist = set().union(*(found for found, _ in bases))
    out = []
    for r in gen.tables.table(table):
        if r["spawnable"] != "1" or not db.number(r["frequency"]):
            continue
        lines = stats(context, [[r[f"mod{i}{p}"] for p in ("code", "param", "min", "max")] for i in (1, 2, 3)],
                      db.number(r["level"]))
        types = [t for t in db.values(*[r[f"itype{i}"] for i in range(1, 8)]) if t in exist]
        without = [t for t in db.values(*[r[f"etype{i}"] for i in range(1, 6)]) if t in exist]
        if not types:
            continue
        words = ", ".join(type_name(gen, t) for t in types)
        if without:
            words += " (not " + ", ".join(type_name(gen, t) for t in without) + ")"
        level = r["level"] + (f"-{r['maxlevel']}" if r["maxlevel"] else "")
        rare = any(gen.types[own]["Rare"] == "1" for found, own in bases
                   if not found.isdisjoint(types) and found.isdisjoint(without))
        quality = {"1": "Magic, Rare", "3": "Rare"}[r["rare"]] if rare and r["rare"] in ("1", "3") else "Magic"
        out.append((types, db.number(r["group"]), [gen.tr(r["Name"], r["Name"]), "; ".join(lines) or "-", words,
                                                  quality, level, r["levelreq"] or "0", r["frequency"]]))
    return sorted(out, key=lambda item: item[1])


def entries(title, found):
    out = []
    for start in range(0, len(found), SIZE):
        part = found[start:start + SIZE]
        group = f"{title} {start // SIZE + 1}"
        rows = [{"name": cells[0], "group": group, "row": cells, "corrections": []} for _, _, cells in part]
        rows[0].update(first=True, head=HEAD, notes=[])
        rows[-1]["last"] = True
        out += rows
    return out


def build(context):
    if missing(context, "magicprefix", "magicsuffix") or unlisted(context, "Item Affixes"):
        return empty("item-affixes", "Item Affixes")
    tables = {table: records(context, table) for table in ("magicprefix", "magicsuffix")}
    charms = lambda x: all("Charm" in context.gen.type_name(t) for t in x[0])  # noqa: E731
    found = []
    # a table's name is its Contents entry, which is short enough to show at full size
    equipment = lambda x: x[0] != [JEWEL] and not charms(x)  # noqa: E731
    for title, table, keep in (("Prefixes", "magicprefix", equipment), ("Suffixes", "magicsuffix", equipment),
                               ("Charm Prefix", "magicprefix", charms), ("Charm Suffix", "magicsuffix", charms)):
        found += entries(title, [x for x in tables[table] if keep(x)])
    jewel = [x for table in tables.values() for x in table if x[0] == [JEWEL]]
    found += entries("Jewel Affixes", sorted(jewel, key=lambda x: x[1]))
    pages = [{"id": "Item Affixes", "title": "Item Affixes", "label": "Item Affixes", "wiki_page": "Item Affixes",
              "entries": found}]
    text = context.page("Item Affixes")
    if text is not None:
        pages[0]["imported_intro"] = intro(context, "Item Affixes", explanations(text), "Affix Tables")
    return hyphenated({"id": "item-affixes", "title": "Item Affixes", "kind": "tables", "pages": pages,
                       "all_page": {"id": "All Item Affixes", "title": "All Item Affixes", "wiki_page": "Item Affixes",
                                    "sections": ["Item Affixes"]}})
