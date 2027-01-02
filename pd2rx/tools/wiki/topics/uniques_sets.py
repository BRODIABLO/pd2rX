"""Unique and set item pages (BRODIABLO/Diablo#2073). This module also holds what the other item topics share."""

import copy
import re

import item_database as db

from .. import markup, source
from ..properties import roll
from . import runewords

ORDER = 300
# page id -> item type codes; an item goes to the first page whose codes its type inherits.
WEAPONS = {
    "Class Weapons": ("h2h", "h2h2", "orb", "abow", "aspe", "ajav"), "Throwing": ("taxe", "tkni", "jave"), "Axes": ("axe",), "Maces": ("mace", "club", "hamm"),
    "Swords": ("swor",), "Daggers": ("knif",), "Spears": ("spea",),
    "Polearms": ("pole",), "Bows": ("bow",), "Crossbows": ("xbow",), "Staves": ("staf",), "Wands": ("wand",),
    "Scepters": ("scep",),
}
ARMOR = {
    "Helms": ("helm",), "Chests": ("tors",), "Shields": ("shld",), "Gloves": ("glov",), "Boots": ("boot",),
    "Belts": ("belt",), "Quivers": ("misl", "bowq", "xboq"), "Amulets": ("amul",), "Rings": ("ring",),
    "Charms": ("char", "jewl"),
}
# Unique rows no drop roll picks that a player still gets, with how (deviations/03 row 76; treasureclassex).
OBTAINED = {
    "Armageddon Blade": "Made only by imbuing a normal Phase Blade (Charsi)",
    "Defender's Bile": "Dropped by Talic of the Colossal Ancients",
    "Defender's Fire": "Dropped by Talic of the Colossal Ancients",
    "Guardian's Thunder": "Dropped by Madawc of the Colossal Ancients",
    "Guardian's Light": "Dropped by Madawc of the Colossal Ancients",
    "Protector's Frost": "Dropped by Korlic of the Colossal Ancients",
    "Protector's Stone": "Dropped by Korlic of the Colossal Ancients",
}
# Kadala's Heirloom has no cells of its own: the Gheed event's store builds it (plugin/core-events/maps/gheed_store.cpp).
HEIRLOOM_FIXED = (("levelreq", 75, 75), ("cheap", 5, 10), ("gold%", 50, 75), ("mag%", 20, 30))
HEIRLOOM_SETS = (
    (("fireskill", 1, 1), ("res-fire", 30, 40), ("res-cold", -20, -10)),
    (("coldskill", 1, 1), ("res-cold", 30, 40), ("res-fire", -20, -10)),
    (("ltngskill", 1, 1), ("res-ltng", 30, 40), ("res-pois", -20, -10)),
    (("poisskill", 1, 1), ("res-pois", 30, 40), ("res-ltng", -20, -10)),
    (("magskill", 1, 1), ("red-mag", 6, 10), ("res-all", -5, -3)),
    (("dmg%", 30, 30), ("red-dmg", 6, 10), ("res-all", -5, -3)),
)
# Order on the pages is the PD2 wiki's; a class weapon is tested before the plain type it also is.
SHOWN = ("Axes", "Maces", "Swords", "Daggers", "Throwing", "Spears", "Polearms", "Bows", "Crossbows", "Staves",
         "Wands", "Scepters", "Class Weapons")
# What PD2R's `next` tables lack. The wiki lacks more of them, but those are PD2R's too.
PD2RX_ONLY = {"Beacon of Hope"}
# The items with a rare alternate inventory skin are the rows of this file's table.
ALT_SKINS = "plugin/core-rules/item/alt_skins.cpp"
ALT_SKIN_LINE = "May drop with an Alternate skin"
# The highest item level a monster drops (the Uber bosses in Hell, CODE-113c): it caps a skill level left to the item.
TOP_ITEM_LEVEL = 110
FACETS = {"dmg-fire": "Fire", "dmg-cold": "Cold", "dmg-ltng": "Lightning", "dmg-pois": "Poison"}
# Items with no stat cell: what they do is pd2rX's own (pd2rx/docs/souls.md).
NOTES = {"Beacon of Hope": ["Upgraded with class tokens in the Horadric Cube to grant a class Soul companion"]}
# Codes whose game tooltip has no line: durations inside a damage line, looks, and cells with no property behind them.
NO_LINE = {"oskill_hide", "state", "pois-len", "cold-len", "bloody", "es-efficiency", "socketed-text",
           # Nightmare's Feast: the game never applies the splash radius per missing life (ir3-combat-stats.md).
           "splash%/missinghp%"}
PROPS = range(1, 13)
# What of a wiki section is no prose: comments, the item's box and picture, and the Before and After table.
NOT_PROSE = re.compile(r"<!--.*?-->|<div class=\"item-(?:info-box|image-text)\"[^>]*>.*?</div>|^\{\|.*?^\|\}", re.S | re.M)
POINTER = re.compile(r"\s*For more information,? see:?.*$", re.I)  # to a wiki page we do not have
# The group headings, besides a page's lead, whose prose belongs to the page: (heading, level).
GROUPS = {"Class Weapons": (("Bows", 4),), "Charms": (("Sunder Charms", 3),)}


def enabled(row):
    return row["index"] and row["*ID"] != "" and row["disabled"] != "1" and row["spawnable"] == "1"


def clean(text):
    return db.clean(text).replace("\u2014", "-").replace("\u2013", "-")


def name_of(gen, row):
    text = gen.tr(row["index"])
    return clean(text.splitlines()[0]) if text else row["index"]


# Vanilla's propertygroups.txt, which pd2rX does not ship, so the game reads the original's: (code, param, min, max).
# "magdam-rand" gives one of its six entries at equal weight.
MAGDAM_RAND = (("extra-mag", "", "3", "5"), ("dmg%", "", "20", "40"), ("extra-fire", "", "3", "5"),
               ("extra-cold", "", "3", "5"), ("extra-ltng", "", "3", "5"), ("extra-pois", "", "3", "5"))


RANDOM = "One of these, at random:"  # its choices follow it, so a random group is said last

ELEMENTS = {"coldskill": "Cold", "ltngskill": "Lightning", "poisskill": "Poison", "magskill": "Magic"}


def special(context, key, value, low, high, ilvl=0):
    """The lines the shared builder cannot say yet (PROGRESS.md, "Needs from the builder"), else None."""
    gen = context.gen
    definition = gen.props.get(key, {})
    stat = definition.get("stat1", "")
    amount = low if low == high else f"[{low}-{high}]"
    if key == "skilltab-war":  # one random Warlock tab (skilltab 21 to 23)
        return ["+1 to a random Warlock Skill Tree (Warlock Only)"]
    if key == "magdam-rand":
        return [RANDOM] + [line for code, param, lo, hi in MAGDAM_RAND
                                               for line in context.properties.lines(code, param, lo, hi)]
    if definition.get("func1") == "36":  # val1 levels of the class min to max picks
        return [f"+{definition['val1']} to a random class's Skill Levels"]
    if definition.get("func1") == "11" and high == "0":  # no skill level of its own: the item level sets it
        skill = next(r for r in gen.tables.table("skills") if value in (r["*Id"], r["skill"]))
        need = int(db.number(skill["reqlevel"]))
        lo, hi = ((level - need) // 4 + 1 for level in (ilvl, TOP_ITEM_LEVEL))
        hi = min(hi, int(db.number(skill["maxlvl"])))
        return context.properties.lines(key, value, low, str(hi))[0].replace(f"level {hi} ", f"level [{lo}-{hi}] ").split("\n")
    if stat == "item_howl":  # descfunc 5 shows value * 100 / 128
        lo, hi = (int(db.number(v)) * 100 // 128 for v in (low, high))
        return context.properties.lines(key, value, str(lo), str(hi))
    if stat == "item_mindamage_energy":  # op base energy, not the character level
        per = db.number(value or low) / 2 ** int(db.number(gen.item_stats[stat]["op param"]))
        return [f"+{per:g} to Minimum Damage per point of Energy"]
    if key == "dmg-elem":  # one stat pair per element, so one tooltip line each
        return [line for code in ("dmg-fire", "dmg-ltng", "dmg-cold")
                for line in context.properties.lines(code, "", low, high)]
    if key == "fade":  # the game shows no text for it: only the faded look, as the PD2 wiki says
        return ["Visual Fade Effect"]
    if key == "skill-rand":  # the param is the level, min and max the ids of the skills to pick from
        ids = range(int(low), int(high) + 1)
        owners = {r["charclass"] for r in gen.tables.table("skills") if r["*Id"] and int(r["*Id"]) in ids}
        if len(owners) == 1:
            owner = db.CLASS_NAMES[owners.pop()]
            return [f"+{value} to a random {owner} Skill ({owner} Only)"]
    if stat == "item_dmgpercent_pereth":
        return [f"+{amount}% Enhanced Damage per Equipped Ethereal Item"]
    if key == "ethereal":
        return ["Ethereal (Cannot be Repaired)"]
    if key == "sorc-skill-rand-ctc":  # docs/research/items/p12-ormus-robes.md
        return ["[8-12]% Chance to cast a random Sorceress skill at level [22-26]"]
    if stat == "item_elemskill" and key in ELEMENTS:  # the builder names a class for these
        return [f"+{amount} to {ELEMENTS[key]} Skills"]
    if key == "res-all" and high.startswith("-"):
        return [f"All Resistances -[{high[1:]}-{low[1:]}]%"]
    if stat == "item_numsockets" or key == "sock":
        return [f"Socketed ({amount})"] if low or high else [f"Socketed ({value})"]
    if stat == "maxdurability":
        return [f"+{amount} Maximum Durability"]
    if definition.get("func1") == "24" and stat == "item_reanimate":
        monsters = [r for r in gen.tables.table("monstats") if r["Id"] != "Expansion"]
        return [f"{amount}% Reanimate as: {gen.tr(monsters[int(value)]['NameStr'])}"]
    if stat in ("eaglehorn_raven", "extra_cold_arrows"):
        row = gen.item_stats[stat]
        return [f"{gen.tr(row['descstrpos'])} {amount} {gen.tr(row.get('descstr2', ''), '')}".strip()]
    return None


def joined(context, cells):
    """The lines of `cells` ({code: (param, min, max)}) that the tooltip says as one, {code: line or None}."""
    out = {}
    if {"pois-min", "pois-max", "pois-len"} <= cells.keys():  # per frame in 256ths, over the length
        length, low, high = (cells[k][1] for k in ("pois-len", "pois-min", "pois-max"))
        out["pois-min"], out["pois-max"] = context.properties.lines("dmg-pois", length, low, high)[0], None
    for element, word in (("dmg", ""), ("fire", "Fire "), ("ltng", "Lightning "), ("cold", "Cold "), ("mag", "Magic ")):
        low, high = cells.get(f"{element}-min"), cells.get(f"{element}-max")
        if not (low and high and all(low[1:]) and all(high[1:])):
            continue
        if element == "dmg" and db.number(low[2]) >= db.number(high[1]):
            continue  # only the physical lines stay apart; elemental and magic ones are always one
        first, second = (roll(db.number(a), db.number(b)) for _, a, b in (low, high))
        said = f"+{first} {word}Damage" if first == second and low[1] == low[2] else f"Adds {first}-{second} {word}Damage"
        out[f"{element}-min"], out[f"{element}-max"] = said, None
    return out


def lines(context, row, groups, ilvl=0):
    """Our readable lines of the (code, param, min, max) column groups of `row`."""
    cells = []
    for code, param, low, high in groups:
        key = row.get(code, "").lower()
        if not key or key.startswith("*"):
            continue
        value, low, high = row.get(param, ""), row.get(low, ""), row.get(high, "")
        if low or high or value not in ("", "0"):  # a property with every cell blank does nothing
            cells.append((key, value, low, high))
    merged = joined(context, {key: (value, low, high) for key, value, low, high in cells})
    out, picks = [], []
    for key, value, low, high in cells:
        if key in merged:
            found = [merged[key]] if merged[key] else []
        elif key in NO_LINE:
            continue
        else:
            found = special(context, key, value, low, high, ilvl) or context.properties.lines(
                key, "" if value == "0" and key != "skilltab" else value, low, high)
        (picks if found[:1] == [RANDOM] else out).extend(clean(line) for line in found)
    return out + picks


def as_item(gen, base, row):
    """`base` with the numbers the item's own cells change: a quarter more damage and defense when ethereal
    (pd2rX's bonus; its durability has no proven number), 10 less to wear, and the "Requirements" percent."""
    codes = {row.get(f"prop{i}", ""): i for i in PROPS}
    out = copy.copy(base)
    ethereal = "ethereal" in codes
    if ethereal:
        out["durability"] = "0"
        for key in ("minac", "maxac", "mindam", "maxdam", "2handmindam", "2handmaxdam", "minmisdam", "maxmisdam"):
            if db.number(out.get(key, "")):
                out[key] = str(int(db.number(out[key]) * 1.25))
    percent = db.number(row[f"min{codes['ease']}"]) if "ease" in codes else 0
    for key in ("reqstr", "reqdex"):
        need = int(db.number(out[key]))
        if need:
            out[key] = str(max(0, need + int(need * percent / 100) - (10 if ethereal else 0)))
    return out


def is_blunt(gen, base):
    return "blun" in gen.ancestors(db.values(base["type"], base["type2"]))


def blunt(gen, base, row):
    """`row` as a blunt weapon's tooltip says it: its damage to undead includes the weapon type's own 50%."""
    if not base or not is_blunt(gen, base):
        return row
    out = dict(row)
    for i in PROPS:
        if out.get(f"prop{i}") == "dmg-undead":
            for key in (f"min{i}", f"max{i}"):
                out[key] = str(int(db.number(out[key])) + 50)
    return out


def base_label(detail):
    """A damage or defense number is the base item's (with the ethereal bonus): the item's own modifiers are not in it."""
    return f"Base {detail}" if detail.split(":")[0].endswith(("Damage", "Defense")) else detail


def block(context, row, code):
    """One item: its name, its base and requirements, and its stat lines."""
    gen = context.gen
    base = gen.bases.get(code)
    numbers, details = gen.base_details(as_item(gen, base, row) if base else base)
    level = int(max(numbers.get("required_level", 0), db.number(row["lvl req"])))
    meta = [clean(gen.base_name(base))] if base else []
    meta += [f"Required Level: {level}"] if level else []  # quest items have none
    meta += [base_label(clean(d)) for d in details if d.split(":")[0] not in
             ("Required Level", "Base weapon speed", "Base socket caps (through ilvl 25, through 40, above)")
             and not d.startswith("Base socket")]
    name = name_of(gen, row)
    row = blunt(gen, base, row)
    if name in PD2RX_ONLY:
        meta.append("pd2rX")
    if name == "Rainbow Facet":  # eight rows of one name, told apart as the PD2 wiki does, and by their trigger
        trigger = "Death" if row["prop4"] == "death-skill" else "Level Up"
        name = f"{name} ({FACETS[row['prop1']]}, {trigger})"
    ilvl = int(max(db.number(row.get("lvl", "")), db.number(base["level"]) if base else 0))
    said = lines(context, row, [(f"prop{i}", f"par{i}", f"min{i}", f"max{i}") for i in PROPS], ilvl)
    # A blunt weapon without the stat still shows its type's own 50% (D2R 1.4.2 tooltip, image rva 0x2dc6e6).
    if base and is_blunt(gen, base) and all(row.get(f"prop{i}") != "dmg-undead" for i in PROPS):
        said.insert(said.index(RANDOM) if RANDOM in said else len(said), "+50% Damage to Undead")
    return {"title": name, "row": row["index"], "level": level, "meta": meta, "bonuses": [],
            "lines": NOTES.get(name, []) + said}


def alt_skins(context):
    """The unique and set rows of the alternate skin table."""
    path = context.gen.tables.root / ALT_SKINS
    return set(re.findall(r'\{(?:(?:true|false), )?"([^"]+)", \d+,', path.read_text(encoding="utf-8"))) if path.is_file() else set()


def mark_alt_skins(context, entry, skinned):
    """Says it on the items the entry's own wiki notes do not."""
    said = any("lternate skin" in note["text"] for note in entry.get("imported", {}).get("notes", []))
    for item in entry["blocks"]:
        if item.pop("row", None) in skinned:
            if said:
                entry["alt_skin"] = True  # for `pd2r.compare`, which reads no wiki note
            else:
                item["meta"].append(ALT_SKIN_LINE)


def tell_apart(entries):
    """Entries of one name say the lines the others of that name lack."""
    named = {}
    for entry in entries:
        named.setdefault(entry["name"], []).append(entry["blocks"][0])
    for blocks in named.values():
        if len(blocks) > 1:
            shared = set.intersection(*(set(b["lines"]) for b in blocks))
            for item in blocks:
                item["meta"].append("This version: " + ", ".join(x for x in item["lines"] if x not in shared))


def heirloom(context):
    def say(cells):
        out = []
        for key, low, high in cells:
            low, high = str(low), str(high)
            out += [clean(x) for x in special(context, key, "", low, high) or context.properties.lines(key, "", low, high)]
        return out

    level = HEIRLOOM_FIXED[0][1]
    meta = [clean(context.gen.base_name(context.gen.bases["rin"])), f"Required Level: {level}",
            "Sold only by Gheed in a map's Gheed event"]
    lines = say(HEIRLOOM_FIXED[1:]) + [RANDOM] + [", ".join(say(row)) for row in HEIRLOOM_SETS]
    return {"title": "Kadala's Heirloom", "level": level, "meta": meta, "bonuses": [], "lines": lines}


def page_of(gen, code):
    base = gen.bases.get(code)
    found = gen.ancestors(db.values(base["type"], base["type2"])) if base else set()
    for pages in (WEAPONS, ARMOR):
        for page, codes in pages.items():
            if found & set(codes):
                return page
    return None  # the unique maps, which the zones pages hold (#2076)


def wiki_bodies(context, page, level):
    """{entry name: its section} of the imported page; nothing without the wiki checkout."""
    text = context.page(page.replace("_", " "))
    return {} if text is None else {markup.plain(k): v for k, v in source.sections(text, level).items()}


def item_notes(body):
    """The wiki's notes on one item or group: its prose and bullets, outside boxes and tables."""
    found = []
    for line in NOT_PROSE.sub("", body).split("\n"):
        if not line.lstrip().startswith(("=", "{", "|", "!", "[[Category")):
            text = POINTER.sub("", re.sub(r"^Notes?:\s*", "", markup.plain(line).lstrip("*: ")))
            if len(text) > 12:
                found.append(text)
    return found


def proven(context, page, section, texts):
    """The statements our corrections or a "checked" entry stand behind; the others are left off."""
    return [note for note in context.notes(page, section, texts) if note["checked"]]


def page_intro(context, ident, text):
    """The page's proven sentences: the wiki's lead and the prose of its group headings."""
    found = runewords.intro(context, ident, text)
    for section in found:
        section["blocks"] = [block for block in section["blocks"] if block["checked"]]
    for heading, level in GROUPS.get(ident, ()):
        bodies = {markup.plain(k): v for k, v in source.sections(text, level).items()}
        if heading in bodies:  # the group's own prose stops at its first item
            body = context.corrected(ident, heading, re.split(r"^=", bodies[heading], maxsplit=1, flags=re.M)[0])
            found.append({"heading": heading, "blocks": [
                {"depth": 0, **note} for note in proven(context, ident, heading, item_notes(body))]})
    return [section for section in found if section["blocks"]]


def unique_topic(context, ident, title, wiki_page, wanted):
    found = {page: [] for page in wanted}
    for row in context.gen.tables.table("uniqueitems"):
        how = OBTAINED.get(row["index"])
        if (enabled(row) or how) and row["code"] in context.gen.bases:
            page = page_of(context.gen, row["code"])
            if page in found:
                item = block(context, row, row["code"])
                item["meta"] += [how] if how else []
                found[page].append({"name": item["title"], "corrections": [], "blocks": [item]})
    if "Rings" in found:
        item = heirloom(context)
        found["Rings"].append({"name": item["title"], "corrections": [], "blocks": [item]})
    skinned = alt_skins(context)
    for page, entries in found.items():
        bodies = {}  # jewelry items are level 3, class weapons level 5
        for level in (3, 4, 5):
            bodies.update(wiki_bodies(context, page, level))
        for entry in entries:
            entry["corrections"] = context.corrections(page, entry["name"])
            if entry["name"] in bodies:
                body = context.corrected(page, entry["name"], bodies[entry["name"]])
                notes = proven(context, page, entry["name"], item_notes(body))
                entry["imported"] = {"notes": notes, "changelog": []}
            mark_alt_skins(context, entry, skinned)
        tell_apart(entries)
    out = topic(ident, title, wiki_page, [(page, page.replace("_", " "), sorted(
        entries, key=lambda e: (e["blocks"][0]["level"], e["name"]))) for page, entries in found.items()])
    for page in out["pages"]:
        text = context.page(page["wiki_page"])
        if text is not None:
            page["imported_intro"] = page_intro(context, page["id"], text)
    return out


def topic(ident, title, wiki_page, pages):
    return {"id": ident, "title": title, "kind": "items",
            "all_page": {"id": wiki_page, "title": title, "wiki_page": wiki_page,
                         "sections": [label for _, label, _ in pages]},
            "pages": [{"id": page, "title": label, "label": label, "wiki_page": page.replace("_", " "),
                       "entries": entries} for page, label, entries in pages]}


def absent():
    """What a root without the item tables gets (the builder's test fixture): a topic with no page, which adds
    nothing to the shared All page it names. See PROGRESS.md, "Needs from the builder"."""
    return {"id": "items-absent", "title": "Items", "kind": "items", "pages": [], "all_page": runewords.ALL_PAGE}


def has_items(context):
    return all((context.gen.tables.root / "files/data/global/excel" / f"{name}.txt").is_file()
               for name in ("uniqueitems", "setitems", "sets", "monstats"))


def build(context):
    if not has_items(context):
        return absent()
    return unique_topic(context, "unique-weapons", "Unique Weapons", "All Unique Weapons", SHOWN)
