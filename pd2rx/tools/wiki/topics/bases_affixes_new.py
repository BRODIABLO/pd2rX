"""New items: what the wiki names as new to PD2, as far as our tables hold it, and more it cannot name."""

import re

import item_database as db

from .. import markup
from ._bases_affixes import empty, item_name, missing, type_name, unlisted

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
    return out


def table(group, found, notes=()):
    rows = [{"name": cells[0], "group": group, "row": cells, "corrections": []} for cells in found]
    if rows:
        rows[0].update(first=True, head=HEAD, notes=list(notes))
        rows[-1]["last"] = True
    return rows


def wiki_names(text):
    """{section title: [names]} of the wiki's linked list items."""
    out, title = {}, "New Items"
    for line in text.split("\n"):
        head = re.match(r"^=+\s*([^=]+?)\s*=+$", line.strip())
        if head:
            title = markup.plain(head[1])
        elif line.startswith("*"):
            out.setdefault(title, []).extend(markup.plain(x) for x in re.findall(r"\[\[[^\]]+\]\]", line))
    return out


def build(context):
    if missing(context, "uniqueitems", "setitems", "runes", "misc") or unlisted(context, "New Items"):
        return empty("new-items", "New Items")
    gen = context.gen
    names, entries, used = known(gen), [], set()
    text = context.page("New Items")
    for title, listed in wiki_names(text or "").items():
        found = []
        for name in listed:
            cells = names.get(name.casefold())
            if not cells:
                context.report["differences"].append(f"New Items: on the wiki, not in pd2rX's tables: {name}")
            elif name.casefold() not in used:
                used.add(name.casefold())
                found.append(cells)
        entries += table(title, found)
    also = [gen.bases[c] for c in ALSO_NEW if c in gen.bases]
    also += [r for r in gen.bases.values() if r["type"] == ALSO_NEW_TYPE]
    entries += table("Also new", [[item_name(gen, r), "Item (pd2rX)" if r["code"] in ONLY_PD2RX else "Item",
                                   gen.type_name(r["type"]), str(db.number(r["levelreq"]))] for r in also])
    page = {"id": "New Items", "title": "New Items", "label": "New Items", "wiki_page": "New Items", "entries": entries}
    return {"id": "new-items", "title": "New Items", "kind": "tables", "pages": [page],
            "all_page": {"id": "All New Items", "title": "All New Items", "wiki_page": "New Items",
                         "sections": ["New Items"]}}
