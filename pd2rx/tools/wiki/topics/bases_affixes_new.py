"""New items: what is new to PD2, as the wiki lists it and as far as our tables hold it, and more it cannot name."""

import re

import item_database as db

from .. import markup
from ._bases_affixes import empty, hyphenated, item_name, missing, type_name, unlisted

ORDER = 403
HEAD = [["Item", 3], ["Kind", 2], ["Base", 2], ["Req Level", 1]]
# The wiki's New Items, as plain facts: its headings and the names under them that our tables hold, in its order. A
# build without the wiki's text lists them too; one with it reports where its page and this list differ.
SELECTION = {
    "Equipment": (
        "Pattern", "Plague", "Neophyte", "Purity", "Rampage", "Loyalty", "Rapture", "Dominion", "Asylum", "Zenith",
        "Unbending Will", "Mist", "Obsession", "Ferocity", "Wisdom", "Flickering Flame", "Shattered Wall", "Epiphany",
        "Hustle", "Innocence", "Bul-Kathos' Death Band", "Cyclopean Roar", "Quetzalcoatl", "Kalan's Legacy",
        "Sankekur's Fall", "True Silver", "Mage Slayer", "Tempest", "Purgatory", "Occultist", "Merman's Sprocket",
        "Raekor's Virtue", "Ursa's Nightmare", "Martyrdom", "Zerae's Resolve", "Stalker's Cull", "Akarat's Devotion",
        "Brimstone Rain", "Odium", "Uldyssian's Awakening", "Leoric's Mithril Bane", "Titan's Grip", "Wraithskin",
        "Twilight's Reflection", "Denmother", "Ebonbane", "Shatterblade", "Constricting Loop", "Skorn",
        "Whispering Mirage", "Skywarden", "Fenris", "Wildspeaker", "Achilles Strike", "Siggard's Staunch",
        "Sacred Totem", "Skyfall", "Giant Maimer", "Ephemeral", "Nethercrux", "Sage's Defiance", "Overlord's Helm",
        "Dark Abyss", "Itherael's Path", "Hadriel's Hand", "Aidan's Scar", "The Third Eye", "Band of Skulls",
        "Cage of the Unsullied", "Kadala's Heirloom",
    ),
    "Non-Equipment": (
        "Worldstone Shard", "Larzuk's Puzzlebox", "Larzuk's Puzzlepiece", "Larzuk's Malus", "Jewel Fragments",
        "Chilling Potion", "Frost Potion", "Freezing Potion", "Charged Potion", "Static Potion", "Shock Potion",
        "Blood Craft Infusion", "Caster Craft Infusion", "Hitpower Craft Infusion", "Safety Craft Infusion",
        "Vampiric Craft Infusion", "Bountiful Craft Infusion", "Brilliant Craft Infusion", "Demonic Cube",
        "Tainted Worldstone Shard", "Horadric Navigator", "Horadric Almanac", "Skeleton Key", "Vial of Lightsong",
        "Lilith's Mirror", "Vision of Terror", "Prime Evil Soul", "Black Soulstone", "Pure Demonic Essence",
        "Voidstone", "Splinter of the Void", "Trang-Oul's Jawbone", "Hellfire Ashes", "Shadow of Hatred",
        "Demonic Insignia", "Talisman of Transgression", "Flesh of Malic",
    ),
    "Mapping": (
        "Horadrim Orb", "Infused Horadrim Orb", "Angelic Orb", "Infused Angelic Orb", "Zakarum Orb",
        "Infused Zakarum Orb", "Arcane Orb", "Infused Arcane Orb", "Orb of Destruction", "Orb of Fortification",
        "Cartographer's Orb", "Horadrim Scarab", "Catalyst Shard",
    ),
}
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


def differences(names, map_names, text):
    """Where the wiki's page and SELECTION name different items; the maps of both are listed from the tables."""
    ours = {name.casefold(): name for listed in SELECTION.values() for name in listed}
    theirs = {}
    for name in (name for listed in wiki_names(text).values() for name in listed):
        key = ALIASES.get(name.casefold(), name.casefold())
        if key not in map_names and f"{key} map" not in map_names:
            theirs.setdefault(key, name)
    out = []
    for key, name in theirs.items():
        if key not in ours:
            lacking = "our list" if key in names else "pd2rX's tables"
            out.append(f"New Items: on the wiki, not in {lacking}: {name}")
    return out + [f"New Items: in our list, not on the wiki: {name}" for key, name in ours.items() if key not in theirs]


def listing(gen, text, report):
    """The page's entries: SELECTION's names that our tables hold, under its headings, then the maps and more. `text`,
    the wiki's page or None without its checkout, adds no entry and only reports differences."""
    names, entries = known(gen), []
    mapped = maps(gen)
    if text is not None:
        report += differences(names, {cells[0].casefold() for _, cells in mapped}, text)
    for title, listed in SELECTION.items():
        found = []
        for name in listed:
            cells = names.get(name.casefold())
            if cells:
                found.append(cells)
            else:
                report.append(f"New Items: in our list, not in pd2rX's tables: {name}")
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
    entries = listing(context.gen, context.page("New Items"), context.report["differences"])
    page = {"id": "New Items", "title": "New Items", "label": "New Items", "wiki_page": "New Items", "entries": entries}
    return hyphenated({"id": "new-items", "title": "New Items", "kind": "tables", "pages": [page],
                       "all_page": {"id": "All New Items", "title": "All New Items", "wiki_page": "New Items",
                                    "sections": ["New Items"]}})
