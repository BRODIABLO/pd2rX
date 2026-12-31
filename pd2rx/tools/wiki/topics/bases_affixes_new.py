"""New items: what the wiki names as new to PD2, as far as our tables hold it, and more it cannot name."""

import re

import item_database as db

from .. import markup
from ._bases_affixes import empty, hyphenated, item_name, missing, type_name, unlisted

ORDER = 403
HEAD = [["Item", 3], ["Kind", 2], ["Base", 2], ["Req Level", 1]]
# misc.txt codes of the items cut from pd2rX, which its tables still hold: PD2's Uber Ancients and Uber Tristram
# items and the PvP potion. `spawnable` cannot tell them apart, as live items have 0 too.
CUT = ("uba", "ubaa", "ubab", "ubac", "ubtm", "pvpp")
# Items PD2 lacks that the wiki cannot name, by misc.txt code and armor.txt type; only those of ONLY_PD2RX are absent
# from PD2R too.
ALSO_NEW = ("sfg", "ua1", "ua2", "ua3", "ua4", "ua5")
ALSO_NEW_TYPE = "grim"
ONLY_PD2RX = ("sfg",)
# Kadala's Heirloom is a uniqueitems row without a base code: Gheed's map event makes it on a ring of level
# requirement 75 (pd2rx/docs/features/map-system.md, "The map event's Gheed").
KADALA = ("Nethercrow", "rin", "75")
MAPS = {"t1m": "Tier 1 maps", "t2m": "Tier 2 maps", "t3m": "Tier 3 maps", "t4m": "Dungeon maps (tier 4)",
        "t5m": "Unique maps"}
# The wiki's spellings, in lower case, of names our strings write otherwise
ALIASES = {"horadrim navigator": "horadric navigator", "horadrim almanac": "horadric almanac",
           "kyovoshad": "kyovashad", "ruins of viz-jun": "ruins of viz'jun",
           "stygian caverns": "warlord of blood map"}


def known(gen):
    """{name in lower case: cells} of every item our tables name."""
    out = {}
    for code, row in gen.bases.items():
        if code in CUT:
            continue
        out[item_name(gen, row).casefold()] = [item_name(gen, row), "Item", "-", str(db.number(row["levelreq"]))]
    for table, code, kind in (("uniqueitems", "code", "Unique"), ("setitems", "item", "Set")):
        for row in gen.tables.table(table):
            base = gen.bases.get(row[code])
            if base and row["disabled"] != "1" and row["spawnable"] != "0":
                name = gen.tr(row["index"], row["index"])
                level = max(db.number(row["lvl req"]), db.number(base["levelreq"]))
                out[name.casefold()] = [name, kind, item_name(gen, base), str(level)]
    for row in gen.tables.table("runes"):
        if row["complete"] == "1":
            name = gen.tr(row["Name"], row["*Rune Name"] or row["Name"])
            levels = [db.number(gen.bases[row[f"Rune{i}"]]["levelreq"]) for i in range(1, 7) if row[f"Rune{i}"]]
            types = db.values(*[row[f"itype{i}"] for i in range(1, 7)])
            previous = out.get(name.casefold())
            if previous and previous[1] == "Runeword":  # one runeword over several rows
                types = db.distinct([*previous[2].split(", "), *(type_name(gen, t) for t in types)])
            else:
                types = [type_name(gen, t) for t in types]
            out[name.casefold()] = [name, "Runeword", ", ".join(types), str(max(levels))]
    index, code, level = KADALA
    if code in gen.bases:
        name = gen.tr(index, index)
        out[name.casefold()] = [name, "Unique", item_name(gen, gen.bases[code]), level]
    return out


def table(group, found, notes=()):
    rows = [{"name": cells[0], "group": group, "row": cells, "corrections": []} for cells in found]
    if rows:
        rows[0].update(first=True, head=HEAD, notes=list(notes))
        rows[-1]["last"] = True
    return rows


def wiki_names(text):
    """{section title: [names]} of the wiki's list items: the linked names, else the line's own name and the one it
    adds as "(and ...)". A line in italics is a heading."""
    out, title = {}, "New Items"
    for line in text.split("\n"):
        head = re.match(r"^=+\s*([^=]+?)\s*=+$", line.strip())
        if head:
            title = markup.plain(head[1])
        elif line.startswith("*"):
            body = line.lstrip("*").strip()
            found = [markup.plain(x) for x in re.findall(r"\[\[[^\]]+\]\]", body)]
            if not found and not body.startswith("''"):
                words = markup.plain(body)
                found = [words.split(" (")[0], *re.findall(r"\(and ([^)]+)\)", words)]
            out.setdefault(title, []).extend(found)
    return out


def maps(gen):
    """[(group, cells)] of every map our tables hold, by tier; the wiki's lists omit some."""
    # the unique maps are made as uniques, whose level is higher than their base's
    unique = {r["code"]: db.number(r["lvl req"]) for r in gen.tables.table("uniqueitems") if r["disabled"] != "1"}
    out = []
    for kind, group in MAPS.items():
        found = sorted((item_name(gen, r), str(max(db.number(r["levelreq"]), unique.get(r["code"], 0)
                                                   if kind == "t5m" else 0) or "-"))
                       for r in gen.bases.values() if r["type"] == kind)
        cell = "Unique map" if kind == "t5m" else "Map"
        out.extend((group, [name, cell, "-", level]) for name, level in found)
    return out


def listing(gen, text, report):
    """The page's entries: the wiki's names that our tables hold, under its headings, then the maps and more."""
    names, entries, used = known(gen), [], set()
    mapped = maps(gen)
    map_names = {cells[0].casefold() for _, cells in mapped}
    for title, listed in wiki_names(text).items():
        found = []
        for name in listed:
            key = ALIASES.get(name.casefold(), name.casefold())
            if key in map_names or f"{key} map" in map_names:
                continue  # listed from the tables below
            cells = names.get(key)
            if not cells:
                report.append(f"New Items: on the wiki, not in pd2rX's tables: {name}")
            elif key not in used:
                used.add(key)
                found.append(cells)
        entries += table(title, found)
    for group, members in db.group_by(mapped, lambda pair: pair[0]).items():
        entries += table(group, [cells for _, cells in members])
    also = [gen.bases[c] for c in ALSO_NEW if c in gen.bases]
    also += [r for r in gen.bases.values() if r["type"] == ALSO_NEW_TYPE]
    return entries + table("Also new", [[item_name(gen, r), "Item (pd2rX)" if r["code"] in ONLY_PD2RX else "Item",
                                         gen.type_name(r["type"]), str(db.number(r["levelreq"]))] for r in also])


def build(context):
    if missing(context, "uniqueitems", "setitems", "runes", "misc") or unlisted(context, "New Items"):
        return empty("new-items", "New Items")
    entries = listing(context.gen, context.page("New Items") or "", context.report["differences"])
    page = {"id": "New Items", "title": "New Items", "label": "New Items", "wiki_page": "New Items", "entries": entries}
    return hyphenated({"id": "new-items", "title": "New Items", "kind": "tables", "pages": [page],
                       "all_page": {"id": "All New Items", "title": "All New Items", "wiki_page": "New Items",
                                    "sections": ["New Items"]}})
