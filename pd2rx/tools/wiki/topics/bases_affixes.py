"""Item base pages: every base item of armor.txt and weapons.txt, one table per item type."""

import item_database as db

from .. import source
from ._bases_affixes import empty, intro, item_name, missing, stats, unlisted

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


def potion_damage(gen, row):
    """A throwing potion's damage is its missile's; its own weapons.txt cells are a dummy. Poison is left off."""
    missile = next((m for m in gen.tables.table("missiles") if m["*ID"] == row["missiletype"]), None)
    if missile is None or missile["EType"] == "pois":
        return "-"
    low, high = (db.number(missile[part]) + db.number(missile[element])
                 for part, element in (("MinDamage", "EMin"), ("MaxDamage", "EMax")))
    return db.span(str(low), str(high)) + {"cold": " cold", "ltng": " lightning"}.get(missile["EType"], "")


def cells(gen, row):
    fields = gen.base_fields(row)
    numbers, _ = gen.base_details(row)
    head = [item_name(gen, row), fields["tier"][0], str(numbers["required_level"])]
    sockets = str(numbers.get("max_sockets", "-"))
    if row["file"] == "weapons.txt":
        return head + [str(numbers["strength"] or "-"), str(numbers["dexterity"] or "-"), row["level"],
                       potion_damage(gen, row) if row["type"] == POTIONS else damage(row),
                       str(db.number(row["speed"])), sockets]
    # an armor's damage is a shield's Smite or a boot's kick
    types, other = gen.ancestors(db.values(row["type"], row["type2"])), damage(row)
    if "shld" in types:
        other = ", ".join(filter(None, (f"{db.number(row['block'])}%", other and f"{other} smite")))
    elif "boot" in types and other:
        other += " kick"
    return head + [str(numbers["strength"] or "-"), row["level"],
                   db.span(row["minac"], row["maxac"]) if db.number(row["maxac"]) else "-", other or "-", sockets]


def automods(context):
    """{base code: [the lines of each automagic row its group can give it]}."""
    gen, out = context.gen, {}
    for row in gen.gear:
        types = gen.ancestors(db.values(row["type"], row["type2"]))
        out[row["code"]] = [
            tuple(stats(context, [[a.get(f"mod{i}{k}", "") for k in ("code", "param", "min", "max")]
                                  for i in (1, 2, 3)]))
            for a in gen.auto.get(row["auto prefix"], [])
            if any(a[f"itype{i}"] in types for i in range(1, 8))
            and not any(a[f"etype{i}"] in types for i in range(1, 6))]
    return out


def automod_note(rolls):
    """What every roll gives, then the rest of each roll: the game gives a base one of them."""
    always = [line for line in rolls[0] if all(line in roll for roll in rolls)]
    others = db.distinct(", ".join(line for line in roll if line not in always) for roll in rolls)
    parts = ["; ".join(always)] if always else []
    if any(others):
        parts.append("by base, one of: " + " / ".join(filter(None, others)))
    return "Automods: " + "; ".join(parts)


def rows(gen, file):
    """The bases of one table: spawnable ones, and of the throwing potions the tp* ones, as the original six drop
    nowhere."""
    found = [r for r in gen.bases.values() if r["file"] == file and
             (r["code"].startswith("tp") if r["type"] == POTIONS else r["spawnable"] == "1")]
    return sorted(found, key=lambda r: (gen.type_name(r["type"]), db.number(r["level"]), r["code"]))


def entries(context, file, head):
    gen, extra = context.gen, automods(context)
    groups = db.group_by(rows(gen, file), lambda r: gen.type_name(r["type"]))
    out = []
    for group, members in groups.items():
        notes = []
        if members[0]["type"] == POTIONS:
            notes.append("A throwing potion's fire damage is part physical damage and part fire damage.")
        rolls = db.distinct(roll for r in members for roll in extra.get(r["code"], []) if roll)
        if rolls:
            notes.append(automod_note(rolls))
        listed = [cells(gen, r) for r in members]
        found = [{"name": row[0], "group": group, "row": list(row), "corrections": []} for row in listed]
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
