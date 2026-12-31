"""Item base pages: every base item of armor.txt and weapons.txt, one table per item type."""

import item_database as db

from .. import source
from ._bases_affixes import empty, intro, missing, unlisted

ORDER = 400
POTIONS = "tpot"
WEAPON_HEAD = [["Item", 3], ["Tier", 2], ["Req Level", 1], ["Str", 1], ["Dex", 1], ["Item Level", 1],
               ["Damage", 3], ["Speed", 1], ["Sockets", 1]]
ARMOR_HEAD = [["Item", 3], ["Tier", 2], ["Req Level", 1], ["Str", 1], ["Item Level", 1], ["Defense", 2],
              ["Block or Damage", 2], ["Sockets", 1]]


def damage(row):
    found = [db.span(row[lo], row[hi]) + note for lo, hi, note in
             (("mindam", "maxdam", ""), ("2handmindam", "2handmaxdam", " two-hand"),
              ("minmisdam", "maxmisdam", " thrown")) if db.number(row[hi])]
    return ", ".join(found)


def cells(gen, row):
    fields = gen.base_fields(row)
    numbers, _ = gen.base_details(row)
    head = [gen.base_name(row), fields["tier"][0], str(numbers["required_level"])]
    sockets = str(numbers.get("max_sockets", "-"))
    if row["file"] == "weapons.txt":
        return head + [str(numbers["strength"] or "-"), str(numbers["dexterity"] or "-"), row["level"],
                       damage(row), str(db.number(row["speed"])), sockets]
    other = f"{row['block']}%" if db.number(row["block"]) else damage(row)
    return head + [str(numbers["strength"] or "-"), row["level"],
                   db.span(row["minac"], row["maxac"]) if db.number(row["maxac"]) else "-", other or "-", sockets]


def automods(gen):
    """{base code: its automod lines}, from the same records the item database uses."""
    return {r["source_ref"]["code"]: [p["text"] for p in r["properties"]] for r in gen.base_records()}


def rows(gen, file):
    """The bases of one table, spawnable ones plus the throwing potions."""
    found = [r for r in gen.bases.values() if r["file"] == file and (r["spawnable"] == "1" or r["type"] == POTIONS)]
    return sorted(found, key=lambda r: (gen.type_name(r["type"]), db.number(r["level"]), r["code"]))


def entries(context, file, head):
    gen, extra = context.gen, automods(context.gen)
    groups = db.group_by(rows(gen, file), lambda r: gen.type_name(r["type"]))
    out = []
    for group, members in groups.items():
        notes = []
        if members[0]["type"] == POTIONS:
            notes.append("A throwing potion's fire damage is part physical damage and part fire damage.")
        possible = db.distinct(line for r in members for line in extra.get(r["code"], []))
        if possible:
            notes.append("Automods: " + "; ".join(p.split(" (possible")[0] for p in possible))
        found = [{"name": gen.base_name(r), "group": group, "row": cells(gen, r),
                  "corrections": []} for r in members]
        found[0].update(first=True, head=head, notes=notes)
        found[-1]["last"] = True
        out += found
    return out


def build(context):
    if missing(context, "armor", "weapons", "misc") or unlisted(context, "Item Bases"):
        return empty("item-bases", "Item Bases")
    found = entries(context, "weapons.txt", WEAPON_HEAD) + entries(context, "armor.txt", ARMOR_HEAD)
    pages = [{"id": "Item Bases", "title": "Item Bases", "label": "Item Bases", "wiki_page": "Item Bases",
              "entries": found}]
    text = context.page("Item Bases")
    if text is not None:
        parts = source.sections(text, 2)
        pages[0]["imported_intro"] = intro(context, "Item Bases", [(h, parts[h]) for h in ("General", "Automods")
                                                                   if h in parts], "Item Base Tables")
    return {"id": "item-bases", "title": "Item Bases", "kind": "tables", "pages": pages,
            "all_page": {"id": "All Item Bases", "title": "All Item Bases", "wiki_page": "Item Bases",
                         "sections": ["Item Bases"]}}
