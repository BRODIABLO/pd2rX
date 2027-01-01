"""The Horadric Cube pages: every enabled cubemain row in one player-facing group, or left out with a reason."""

import functools
import itertools
import re

from .. import markup, source

ORDER = 500  # place among the topics
# Cube ops whose rows ship switched off and core-rules switches on as the tables load (plugin/core-rules/cube_rules.cpp,
# EnableCubeRows): the Demonic Cube reroll and the splash ladder upgrades.
REROLL, SPLASH = "31", "32"
SWITCHED_ON = (REROLL, SPLASH)
# A row with one of these ops matches only while an item's stat or the difficulty says so.
ON_A_VALUE = {"16", "18"}
SHADOWED = "An earlier row takes the same ingredients, so this one never matches."
NO_SET_QUIVER = "It asks for a set quiver and no set quiver exists."
# What cube refuses (plugin/common/cube_refusals.h).
NOT_ETHEREAL = "Not bows, crossbows, throwing potions, Phase Blades or indestructible items"
NOT_ETHEREAL_ARMOR = "Not indestructible items"
NO_CIRCLETS = "Circlets, coronets, tiaras and diadems are refused"
ALL_PAGE = {"id": "All Recipes", "title": "All Recipes", "wiki_page": "Recipes",
            "sections": ["Recipes"]}
GEM_CODES = {p + c for p in ("gc", "gf", "gs", "gl", "gp", "sk") for c in "vrbygwc"} | \
    {"skz", "sku", "skl", "skf", "skc", "gzv", "gzs", "gsw", "gsv", "gsr", "gsb", "gsy", "gsg", "gpv", "gpw", "gpr",
     "gpb", "gpy", "gpg", "gem0", "gem1", "gem2", "gem3", "gemz", "gemd", "gemr"}
MAPS = {"t1me", "t2me", "t3me", "t4me", "t5me", "map"}
ORBS = {"urma", "rrra", "irma", "irra"}
# Item codes that a player reads as something else than the table or string names.
NAMES = {"weap": "Weapon", "tors": "Body Armor", "helm": "Helm", "armo": "Armor", "shld": "Shield",
         "misl": "Quiver", "any": "Item", "amul": "Amulet", "amu": "Amulet", "ring": "Ring", "rin": "Ring",
         "boot": "Boots", "glov": "Gloves", "belt": "Belt", "axe": "Axe", "blun": "Blunt Weapon", "bow": "Bow",
         "xbow": "Crossbow", "bowq": "Bow Quiver", "xboq": "Crossbow Quiver", "bshi": "Bone Shield",
         "sshi": "Spiked Shield", "knif": "Knife", "rod": "Staff or Rod", "spea": "Spear", "staf": "Staff",
         "swor": "Sword", "thro": "Throwing Weapon", "pole": "Polearm", "2han": "Two-Handed Melee Weapon",
         "rune": "Rune", "jew": "Jewel", "jewg": "Jewel", "hpot": "Healing Potion", "mpot": "Mana Potion",
         "rvs": "Rejuvenation Potion", "rvl": "Full Rejuvenation Potion", "map": "Map",
         "gem0": "Chipped Gem", "gem1": "Flawed Gem", "gem2": "Gem", "gem3": "Flawless Gem", "gemd": "Diamond",
         "gemr": "Ruby", "gemz": "Skull", "gg4r": "Perfect Ruby", "gg4a": "Perfect Amethyst",
         "gg4d": "Perfect Diamond", "gg4e": "Perfect Emerald", "gg4s": "Perfect Sapphire",
         "gg4t": "Perfect Topaz", "gg4z": "Perfect Skull", "ggm3": "Flawless Gem", "ggm4": "Perfect Gem",
         "ggmd": "Diamond", "ggmr": "Ruby", "ggmz": "Skull",
         "Cow Portal": "Portal to the Cow Level",
         "Pandemonium Portal": "Portal to Matron's Den, Forgotten Sands or Furnace of Pain",
         "gpl": "Strangling Gas Potion", "opm": "Exploding Potion", "wms": "Thawing Potion",
         "yps": "Antidote Potion", "Red Portal": "Portal to Tristram", "Pandemonium Finale Portal": "Portal to Uber Tristram"}
QUALITIES = {"low": "Low Quality", "nor": "Normal", "hiq": "Superior", "mag": "Magic", "rar": "Rare",
             "set": "Set", "uni": "Unique", "crf": "Crafted"}
TIERS = {"bas": "Basic", "exc": "Exceptional", "eli": "Elite"}
SILENT_MODS = {"corruptnum", "corrupt", "ethereal", "uber-difficulty", "dye", "sock", "levelreq"}
DIFFICULTIES = "Set to the next difficulty: Normal, Nightmare, Hell, then Normal again"


class Row:
    """One cubemain row."""

    def __init__(self, data):
        self.data = data
        self.inputs = [data[f"input {i}"].strip('"').split(",") for i in range(1, 8) if data[f"input {i}"]]
        self.codes = [i[0] for i in self.inputs]
        self.set = set(self.codes)
        self.out = data["output"].strip('"').split(",")
        self.o = self.out[0]
        self.op, self.mod = data["op"], data["mod 1"]
        self.mods = {data[f"mod {i}"] for i in range(1, 6)}
        self.line = data["line"]
        self.description = data["description"].strip('"')

    def has(self, *codes):
        return bool(self.set & set(codes))

    def quantity(self, code):
        return sum(next((int(t[4:]) for t in i if t.startswith("qty=")), 1) for i in self.inputs if i[0] == code)


def rune(code):
    return bool(re.fullmatch(r"r\d\dg?", code))


def craft(r):
    return "crf" in r.out


def corruption(r):
    return r.has("wss", "cwss")


def on_map(r):
    return bool(r.set & MAPS)


def gear(r):
    return not craft(r) and not corruption(r) and not on_map(r)


def only_gems(r):
    return all(c in GEM_CODES or rune(c) or c == "key" for c in r.codes)


def runes_in(r):
    return any(rune(c) for c in r.codes)


def joined(r):
    """Whether the row has two or three of one rune."""
    return any(rune(c) and r.quantity(c) > 1 for c in r.codes)


def beacon(r):
    return r.has("boh") or r.codes[0] in {f"ft{i}" for i in range(1, 8)}


def plain_map(r):
    return on_map(r) and not corruption(r)


def map_quality(r):
    return r.o == "usetype" and r.quantity(r.codes[0]) == 1 and not r.has("scrb") or r.has("irma", "imma")


REFUSAL = "A refusal: when its items are in the Cube nothing is made, so it is not a recipe."
MAP_PAGE = "A map recipe: it is on the map pages (BRODIABLO/Diablo#2076)."


def map_recipe(r):
    return r.o in ORBS or plain_map(r) and (map_quality(r) or r.quantity(r.codes[0]) == 3
                                            or r.has("scrb", "std", "fort", "iwss")
                                            or any(c.startswith("ive") for c in r.set))


FAMILIES = {"Blood": ("gg4r", "gpr", "crfb"), "Caster": ("gg4a", "gpv", "crfc"), "Hitpower": ("gg4s", "gpb", "crfh"),
            "Safety": ("gg4e", "gpg", "crfs"), "Vampiric": ("gg4z", "skz", "crfv"),
            "Bountiful": ("gg4t", "gpy", "crfu"), "Brilliant": ("gg4d", "gpw", "crfp")}

# {page: [(wiki heading, [(table title, rule, only pd2rX has it)])]}
GROUPS = {"Recipes": [
    ("Socketing Recipes", [
        ("Add sockets", lambda r: gear(r) and r.o == "useitem" and (r.mod == "sock" or "sock=1" in r.out), False),
        ("Empty sockets", lambda r: "uns" in r.out, False)]),
    ("Upgrading Recipes", [
        ("Upgrade an item to exceptional or elite", lambda r: "exc" in r.out or "eli" in r.out, False)]),
    ("Other Modification Recipes", [
        ("Demonic Cube reroll", lambda r: r.op == REROLL, False),
        ("Repair and recharge", lambda r: "rep" in r.out or "rch" in r.out, False),
        ("Vial of Lightsong", lambda r: r.has("lsvl"), False),
        ("Lilith's Mirror", lambda r: r.has("llmr"), False)]),
    ("Equipment Creation Recipes", [
        ("Quest items", lambda r: r.has("msf", "qf1"), False),
        ("Ammunition, javelins and throwing axes",
         lambda r: len(r.inputs) == 1 and r.codes[0] in ("aqv", "cqv") and r.o in ("aqv", "cqv")
         or r.o in ("jav", "tax"), False),
        ("Restore a low quality item", lambda r: gear(r) and "low" in r.inputs[0][1:], False),
        ("Named magic items", lambda r: any(t.startswith(("pre=", "suf=")) for t in r.out), False),
        ("New socketed items, rings and amulets",
         lambda r: r.o == "usetype" and r.mod == "sock" or r.codes[0] in ("rin", "amu") and r.quantity(r.codes[0]) == 3,
         False),
        ("Reroll a magic or rare item", lambda r: r.codes[0] == "any" and r.o == "usetype", False)]),
    ("Promotion Recipes", [
        ("Promote gems", lambda r: only_gems(r) and not runes_in(r), False),
        ("Promote runes", lambda r: only_gems(r) and joined(r), False),
        ("Break runes down", lambda r: only_gems(r) and runes_in(r) and not joined(r), True)]),
    ("Consumables", [
        ("Jewel Fragments and Hellfire Ashes",
         lambda r: r.has("jew") and not craft(r) or r.o == "cm2f" or r.has("Hellfire Torch") and r.has("key"), False),
        ("Potions", lambda r: r.o in ("rvs", "rvl", "yps"), False),
        ("Token of Absolution", lambda r: r.o == "toa", False),
        ("Open a portal", lambda r: "Portal" in r.o, False),
        ("Boss access items", lambda r: r.o in ("dcma", "rtma", "luca"), False),
        ("Change boss difficulty", lambda r: r.mod == "uber-difficulty", False)]),
    ("Sunder charms", [("Upgrade a sunder charm", lambda r: r.codes[0].startswith("PreCrafted"), True)]),
    ("Soul Beacon", [("Soul Beacon and class tokens", beacon, True)]),
    ("Splash Upgrades", [("Raise the splash tier", lambda r: r.op == SPLASH, True)]),
]}
# Single rows only pd2rX has, inside a group both have: the Colossal Summit portal.
PD2RX_ONLY = {2284}


def word(gen, code):
    if code in NAMES:
        return NAMES[code]
    if re.fullmatch(r"r\d\dg", code):
        code = code[:-1]
    if code in gen.bases:
        name = gen.base_name(gen.bases[code])
        # A throwing potion's game name is a colored glyph and its tier digit: read the table's name instead.
        if not name.isdigit():
            return name
        table = gen.bases[code]["name"]
        thrown = re.fullmatch(r"TPot (\w+) (\w+)", table)
        return f"{thrown[2]} {thrown[1].replace('Light', 'Lightning')} Throwing Potion" if thrown else table
    return gen.tr(code, gen.type_name(code))


def affix(gen, table, number, description):
    """The name of a `pre=` or `suf=` affix: its row in the affix table, checked against the recipe's description."""
    row = gen.tables.table(table)[number]
    name = gen.tr(row["Name"])
    if name.lower() not in description.lower():
        gen.warnings[f"cube affix {table}[{number}] {name}"] = description
    return name


def ingredient(gen, flags, drop=()):
    code, *rest = flags
    count = next((int(t[4:]) for t in rest if t.startswith("qty=")), 1)
    rest = [t for t in rest if t not in drop]
    before = ["Ethereal"] if "eth" in rest else ["Non-ethereal"] if "noe" in rest else []
    before += ["Unsocketed"] if "nos" in rest else ["Socketed"] if "sock" in rest else []
    before += [TIERS[t] for t in rest if t in TIERS]
    before += [QUALITIES[t] for t in rest if t in QUALITIES]
    after = " (that base item or its upgrades)" if "upg" in rest else ""
    return " ".join([*before, word(gen, code)]) + after, count


def ingredients(gen, row, drop=()):
    found = {}
    for flags in row.inputs:
        name, count = ingredient(gen, flags, drop)
        found[name] = found.get(name, 0) + count
    return [f"{count} x {name}" if count > 1 else name for name, count in found.items()]


def spread(low, high):
    """"5", "4-8" or "-[5-15]" as a map stat shows its roll."""
    a, b = int(low), int(high or low)
    if a == b:
        return str(a)
    return f"-[{-b}-{-a}]" if b < 0 else f"[{a}-{b}]"


def map_lines(context, code, low, high):
    """The lines of a property made of map stats ("Monsters have ..."), which the shared renderer lacks; else None."""
    gen = context.gen
    prop = gen.props.get(code, {})
    stats = [gen.item_stats.get(prop[f"stat{i}"], {}) for i in range(1, 8) if prop.get(f"stat{i}")]
    if not stats or any(s.get("descfunc") not in ("7", "8", "9") or not s["Stat"].startswith("map_") for s in stats):
        return None
    lines = []
    for stat in stats:
        value = ""
        if stat.get("descval") != "0":
            value = spread(low, high) + ("%" if stat["descfunc"] != "9" else "")
            value = f"+{value}" if stat["descfunc"] == "8" and int(low) > 0 else value
        words = (gen.tr(stat["descstrpos"]), value, gen.tr(stat["descstr2"]))
        lines.append(" ".join(w for w in words if w))
    return lines


def modifiers(context, row, prefix=""):
    lines = []
    for i in range(1, 6):
        key = f"{prefix}mod {i}"
        code = row.data[key]
        if not code or code in SILENT_MODS:
            continue
        low = row.data[f"{key} min"]
        if code == "pd2rx-soul-points" and low.startswith("-"):
            lines.append(f"Costs {low[1:]} Soul Points")
            continue
        if code == "oskill" and low.startswith("-"):
            continue  # the upgrade takes the tier below away
        chance = row.data[f"{key} chance"]
        param = row.data[f"{key} param"]
        if code.startswith("rep-") and not param:
            param = low  # the cube gives the repair rate as the value
        high = row.data[f"{key} max"]
        mapped = map_lines(context, code, low, high)
        for line in mapped if mapped is not None else context.properties.lines(code, param, low, high):
            lines.append(f"{chance}% chance: {line}" if chance not in ("", "0", "100") else line)
    return lines


def item_level(row, prefix=""):
    fixed, player, item = (row.data[f"{prefix}{key}"] for key in ("lvl", "plvl", "ilvl"))
    if fixed:
        return [f"Item level {fixed}"]
    parts = [f"{value}% of {whose}" for value, whose in ((player, "your level"), (item, "the item level")) if value]
    return [f"Item level: {' plus '.join(parts)}"] if parts else []


def sockets(row, prefix):
    for i in range(1, 6):
        if row.data[f"{prefix}mod {i}"] == "sock":
            low, high = row.data[f"{prefix}mod {i} min"], row.data[f"{prefix}mod {i} max"]
            count = low if low == high or not high else f"{low}-{high}"
            return f"with {count} {'socket' if count == '1' else 'sockets'}" if count else "with sockets"
    return None


def result(context, row, suffix="", drop=()):
    """The lines that say what one output column makes."""
    gen = context.gen
    code, *flags = row.data[f"output{suffix}"].strip('"').split(",")
    flags = [t for t in flags if t not in drop]
    prefix = f"{suffix.strip()} " if suffix else ""
    values = dict(t.split("=", 1) for t in flags if "=" in t)
    quality = [QUALITIES[t] for t in flags if t in QUALITIES]
    if "eth" in flags:
        quality.insert(0, "Ethereal")
    changes = [f"upgraded to {TIERS[t].lower()}" for t in ("exc", "eli") if t in flags]
    changes += [text for flag, text in (("rep", "repaired"), ("rch", "recharged"),
                                        ("uns", "with its sockets emptied")) if flag in flags]
    if values.get("sock"):
        changes.append(f"with {values['sock']} {'socket' if values['sock'] == '1' else 'sockets'}")
    elif sockets(row, prefix) or "sock" in flags:
        changes.append(sockets(row, prefix) or "with sockets")
    same = code in ("useitem", "usetype")
    ethereal_now = row.has("lsvl") and "ethereal" in row.mods
    if ethereal_now:
        quality.insert(0, "Ethereal")
    if "lvl" in values:  # a portal to a level of levels.txt
        level = next(r for r in gen.tables.table("levels") if r["Id"] == values["lvl"])
        name = f"Portal to {gen.tr(level['LevelName'])}"
    elif code == "useitem":
        kept = word(gen, row.codes[0])
        name = "A copy of it" if suffix and row.has("llmr") else f"Your {kept}" + (
            f", now {' '.join(quality)}" if quality else "")
    elif code == "usetype":
        name = " ".join(["A new", *quality, "item of the same type"])
    else:
        name = " ".join([*quality, word(gen, code)])
    if values.get("qty", "1") != "1" and not same:
        name = f"{values['qty']} x {name}"
    for key, table in (("pre", "magicprefix"), ("suf", "magicsuffix")):
        if key in values:
            kind = "prefix" if key == "pre" else "suffix"
            changes.append(f"with the {kind} {affix(gen, table, int(values[key]), row.description)}")
    lines = [", ".join([name, *changes]), *modifiers(context, row, prefix)]
    if row.mod == "uber-difficulty":
        lines.append(DIFFICULTIES)
    if "Portal" in code and (row.data["min diff"] == "2" or code == "Pandemonium Portal"):
        lines.append("Hell only")
    elif row.data["min diff"] not in ("", "0"):
        gen.warnings[f"cube row {row.line} min diff"] = row.data["min diff"]
    if ethereal_now:
        lines.append(NOT_ETHEREAL if "weap" in row.codes else NOT_ETHEREAL_ARMOR)
    plain = code in gen.bases and (rune(code) or code in GEM_CODES) and row.data[f"{prefix}ilvl"] == "100"
    return lines + (item_level(row, prefix) if code != "useitem" and not plain else [])


def outputs(context, row, drop=()):
    found = []
    for suffix in ("", " b", " c"):
        if row.data[f"output{suffix}"]:
            found += result(context, row, suffix, drop)
    kept = [line for line in found if line != "Mirrored"]
    if row.has("llmr") and len(kept) == 2 and len(found) == 4:  # both outputs carry the same mark: say it once
        found = [f"{kept[0]} and {kept[1][0].lower()}{kept[1][1:]}, both Mirrored"]
    return found + ([f"Class: {row.data['class']} only"] if row.data["class"] else [])


def entry(name, rows, tables):
    return {"name": name, "covers": list(dict.fromkeys(r.description for r in rows)),
            "lines": sorted(r.line for r in rows), "tables": tables}


QUALITY_WORD = re.compile(r"\b(Low Quality|Normal|Superior|Magic|Rare|Set|Unique|Crafted)\b")


def merge(found):
    """[(ingredient lines, result lines)] without rows that say the same, or differ in one quality word only."""
    kept = {}
    for needs, makes in found:
        text = "\n".join([*needs, "=", *makes])
        key = QUALITY_WORD.sub("?", text)
        words = QUALITY_WORD.findall(text)
        kept.setdefault(key, []).append(words)
    out = []
    for key, variants in kept.items():
        slots = [list(dict.fromkeys(column)) for column in zip(*variants)]
        filled = iter(" or ".join(column) for column in slots)
        text = re.sub(r"\?", lambda _: next(filled), key)
        needs, makes = text.split("\n=\n")
        out.append((needs.split("\n"), makes.split("\n")))
    return out


def collapse(found):
    """Recipes that only repeat in larger amounts become the smallest one and a line that says so."""
    series = {}
    for needs, makes in found:
        key = re.sub(r"\d+ x |\n", " ", "\n".join([*needs, "=", *makes]))
        series.setdefault(key, []).append((needs, makes))
    out = []
    for same in series.values():
        if len(same) < 4:
            out += same
            continue
        amounts = [max([1, *map(int, re.findall(r"(\d+) x ", " ".join(needs)))]) for needs, _ in same]
        needs, makes = same[amounts.index(min(amounts))]
        out.append((needs, [*makes, f"Also in larger amounts, up to {max(amounts)} at once"]))
    return out


def stripped(context, rows):
    """[(ingredient lines, result lines)] of the rows; an ethereal and a non-ethereal row that match are one."""
    drop = ("eth", "noe")
    pairs = {}
    for row in rows:
        plain = (tuple(ingredients(context.gen, row, drop)), tuple(outputs(context, row, drop)))
        pairs.setdefault(plain, []).append(row)
    found = []
    for (needs, makes), same in pairs.items():
        flags = {t for r in same for i in r.inputs for t in i[1:] if t in drop}
        if len(flags) == 2:
            found.append((list(needs), list(makes)))
        else:
            found += [(ingredients(context.gen, r), outputs(context, r)) for r in same]
    return collapse(merge(found))


PIECE = "Larzuk's Puzzlepiece"
BOX = "Larzuk's Puzzlebox"


def either_puzzle(found):
    """A Puzzlebox recipe and the Puzzlepiece recipe that makes the same thing become one."""
    lines = [(tuple(needs), tuple(makes)) for needs, makes in found]
    pieces = {(needs, makes) for needs, makes in lines if PIECE in needs}
    out, merged = [], set()
    for needs, makes in lines:
        twin = (tuple(PIECE if n == BOX else n for n in needs), makes)
        if BOX in needs and twin in pieces:
            merged.add(twin)
            needs = tuple(f"{BOX} or Puzzlepiece" if n == BOX else n for n in needs)
            makes = (*makes, "The Puzzlepiece does not work on unique or set items")
        out.append((needs, makes))
    return [(list(needs), list(makes)) for needs, makes in out if (needs, makes) not in merged]


def listed(words):
    return " or ".join([", ".join(words[:-1]), words[-1]] if len(words) > 1 else words)


def by_item_type(found):
    """The recipes that take the same ingredients and do the same to different item types become one row; what
    only one type gains is named after it. A row that does not start with an item and end in "Your <type>" stays."""
    groups = {}
    for needs, makes in found:
        head, _, done = makes[0].partition(", ")
        kind = head.removeprefix("Your ")
        key = ("\n".join(needs[1:]), done) if head != kind and needs[0].endswith(f" {kind}") else (len(groups),)
        groups.setdefault(key, []).append((kind, needs, makes))
    out = []
    for same in groups.values():
        if len(same) == 1:
            out.append(same[0][1:])
            continue
        prefixes, bonuses = {}, {}
        for kind, needs, makes in same:
            prefixes.setdefault(needs[0][:-len(kind)], []).append(kind)
            bonuses.setdefault(tuple(makes[1:]), []).append(kind)
        items = [f"{prefix}{listed(kinds)}" for prefix, kinds in prefixes.items()]
        items[1:] = [f"or {item}" for item in items[1:]]
        _, needs, makes = same[0]
        result = [", ".join(filter(None, ["Your item", makes[0].partition(", ")[2]]))]
        for extra, kinds in bonuses.items():
            every = len(kinds) == len(same)
            result += [line if every else f"{listed(kinds)}: {line}" for line in extra]
        out.append(([*items, *needs[1:]], result))
    return out


def table(title, head, found, pd2rx=False):
    return {"title": title + (" (pd2rX)" if pd2rx else ""), "head": head,
            "rows": [[needs, makes] for needs, makes in found]}


def deposits(context, rows):
    """The shard deposits as one recipe: every amount from 1 up gives the same points per shard."""
    picked = [r for r in rows if r.has("sfg")]
    if not picked:
        return []
    amounts = [r.quantity("sfg") for r in picked]
    per = {(int(r.data["mod 1 min"]) / n, int(r.data["mod 1 max"]) / n) for r, n in zip(picked, amounts)}
    if len(per) != 1:
        return stripped(context, picked)
    low, high = per.pop()
    return [([word(context.gen, "boh"), f"{min(amounts)} to {max(amounts)} x {word(context.gen, 'sfg')}"],
             [f"Your {word(context.gen, 'boh')}", f"{low:g} to {high:g} Soul Points for each shard"])]


def rerolls(context, rows):
    """The Demonic Cube rows as one recipe for unique items and one for set items."""
    out = []
    for quality in ("uni", "set"):
        codes = [r.codes[0] for r in rows if quality in r.inputs[0][1:]]
        # Spiked and bone shields have rows of their own and are not armor in itemtypes.
        kinds = [word(context.gen, code) for code in codes]
        out.append(([f"{QUALITIES[quality]} {listed(kinds)}", word(context.gen, "imrn")],
                    ["Your item, with its variable bonuses rolled again",
                     "Sockets, socketed items and defense are kept", "Not corrupted or mirrored items"]))
    return out


def splash_upgrades(context, rows):
    out = []
    for r in rows:
        tier = int(r.data["param"])
        level = re.search(r"\(level (\d+)\)", r.description)[1]
        out.append((ingredients(context.gen, r), [f"Splash tier {tier - 1} becomes {tier}", f"Needs level {level}"]))
    return out


OWN_RECIPES = {"Demonic Cube reroll": rerolls, "Raise the splash tier": splash_upgrades}
BY_ITEM_TYPE = {"Add sockets", "Upgrade an item to exceptional or elite"}


def recipe_entries(context, rows):
    out = []
    for heading, groups in GROUPS["Recipes"]:
        tables, used = [], []
        for title, rule, ours in groups:
            own = OWN_RECIPES.get(title)
            picked = [r for r in rows if rule(r) and (own is not None or r.op not in SWITCHED_ON)]
            used += picked
            if own:
                found = own(context, picked)
            else:
                found = deposits(context, picked) + stripped(context, [r for r in picked if not r.has("sfg")])
            for needs, makes in stripped(context, [r for r in picked if r.line in PD2RX_ONLY]):
                found[found.index((needs, makes))] = (needs, [*makes, "pd2rX"])
            if title in BY_ITEM_TYPE:
                found = by_item_type(either_puzzle(found))
            tables.append(table(title, ["Ingredients", "Result"], found, ours))
        out.append(entry(heading, used, tables))
    return out


def crafts(context, rows, family):
    """One row per item and modifiers; the infusion stands for the jewel, the rune and the gem."""
    gen = context.gen
    infusion = FAMILIES[family][2]
    found, level = {}, set()
    for r in rows:
        item = tuple(t for t in r.inputs[0] if t not in ("mag", "rar", "eth", "noe"))
        mods = tuple(modifiers(context, r))
        needs = [ingredient(gen, flags)[0] for flags in r.inputs[1:]]
        same = found.setdefault((item, mods), {"qualities": [], "recipes": {}})
        same["qualities"] += [t for t in r.inputs[0] if t in ("mag", "rar")]
        same["recipes"][tuple(needs)] = r.has(infusion)
        level.update(item_level(r))
    out = []
    for (item, mods), same in found.items():
        name = ingredient(gen, list(item))[0]
        add = [line for needs, short in sorted(same["recipes"].items(), key=lambda x: x[1]) if not short
               for line in needs]
        short = [f"or {line}" if add else line for needs, is_short in same["recipes"].items() if is_short
                 for line in needs]
        qualities = " or ".join(QUALITIES[t] for t in ("mag", "rar") if t in same["qualities"])
        label = f"{qualities} {name}"
        if item[0] == "helm":
            label = [f"{label} (not circlets)", NO_CIRCLETS]
        out.append([label, add + short, list(mods)])
    if len(level) != 1:
        raise ValueError(f"{family} crafts differ in item level: {level}")
    return {"title": "", "head": ["Item", "Add", f"Modifiers ({level.pop()})"], "rows": out}


def crafting_entries(context, rows):
    out = []
    for family, (gem, perfect, infusion) in FAMILIES.items():
        picked = [r for r in rows if craft(r) and r.has(gem, perfect, infusion)]
        out.append(entry(f"{family} Items", picked, [crafts(context, picked, family)]))
    return out


CLASSES = (("One-Handed Weapons", {"weap"}), ("Two-Handed Weapons", {"weap", "2han"}), ("Bows", {"weap", "bow"}),
           ("Crossbows", {"weap", "xbow"}), ("Quivers", {"misl"}), ("Body Armor", {"armo", "tors"}),
           ("Helms", {"armo", "helm"}), ("Shields", {"armo", "shld"}), ("Boots", {"armo", "boot"}),
           ("Gloves", {"armo", "glov"}), ("Belts", {"armo", "belt"}), ("Amulets", {"amul"}),
           ("Rings", {"ring", "rin"}))
# The states of an item that a corruption row can ask for.
STATES = tuple((quality, socket) for quality in ("nor", "hiq", "low", "mag", "rar", "set", "uni", "crf")
               for socket in ("nos", "sock"))


def outcome(context, r):
    """(kind, text) of a corruption roll's row."""
    if r.o == "usetype" and "rar" in r.out:
        return "rare", "Becomes a rare item of the same type"
    if sockets(r, ""):
        count = sockets(r, "")[5:]
        if "-" in count.split()[0]:  # a ranged roll is cut to what the base takes
            count = "random, up to the base's maximum"
        return "sockets", "Gains sockets: " + count
    text = "\n".join(modifiers(context, r))  # one line per property: a cell lists them
    if r.o not in ("useitem", "usetype"):
        name = " ".join([*(QUALITIES[t] for t in r.out if t in QUALITIES), word(context.gen, r.o)])
        return "item", f"Becomes: {name}"
    return ("modifier", text) if text else ("nothing", "No new modifier")


NO_SOCKETS = {"boot", "glov", "belt", "amul", "ring"}  # these item types never have a socket
ALWAYS_MAGIC = {"amul", "ring", "Annihilus"}  # no normal, superior or low quality ones exist


def states_of(types):
    """The states an item of this class can be in."""
    plain = {"nor", "hiq", "low"} if types & ALWAYS_MAGIC else {"hiq", "low", "set"} if "misl" in types else set()
    return tuple((q, s) for q, s in STATES if q not in plain and (s == "nos" or not types & NO_SOCKETS))


def odds(rows, types, state):
    """[(chance out of the total, row)] for an item of these types in this state: the first row in file order
    whose value the roll does not pass wins."""
    covered, out = 0, []
    for r in rows:
        flags = {t for t in r.inputs[0][1:] if not t.startswith("qty=")}
        if r.codes[0] in types and flags <= set(state):
            value = int(r.data["value"])
            if value > covered:
                out.append((value - covered, r))
                covered = value
    return out


def percent(part, total):
    return f"{round(100 * part / total, 2):g}%"


def state_name(states):
    """The words for the item states that share one set of odds."""
    qualities = list(dict.fromkeys(q for q, _ in states))
    socketed = {s for _, s in states}
    magic = {"mag", "rar", "set", "uni", "crf"}
    named = "Magic or better" if set(qualities) == magic else ", ".join(QUALITIES[q] for q in qualities)
    words = [] if set(qualities) >= magic and len(qualities) > 5 else [named]
    if len(socketed) == 1:
        words.append("without sockets" if socketed == {"nos"} else "with sockets")
    return ", ".join(words) or "Any item"


def chances(context, rows, types, states):
    """{state name: {(kind, text): chance}}, the states with equal odds joined, and the total."""
    found = {}
    for state in states:
        rolled = odds(rows, types, state)
        if not rolled:
            continue
        summed = {}
        for chance, r in rolled:
            key = outcome(context, r)
            if key[0] == "sockets" and types & NO_SOCKETS:  # their socket limit is 0 (right-click-corruption.md)
                key = ("nothing", "No new modifier")
            summed[key] = summed.get(key, 0) + chance
        found.setdefault(tuple(summed.items()), []).append(state)
    total = max(int(r.data["value"]) for r in rows if r.codes[0] in types)
    if len(found) == 1:
        return {"Chance": dict(next(iter(found)))}, total
    every = {s for states in found.values() for _, s in states}
    named = {}
    for summed, states in found.items():
        name = state_name(states)
        if len(every) == 1:
            name = name.replace(", without sockets", "")
        named[name] = dict(summed)
    return named, total


def cell(text):
    return text.split("\n") if "\n" in text else text


def chance_table(title, head, columns, total, kinds=None):
    """A table of outcomes against the chance in each column; `kinds` sums the outcomes of one kind."""
    keys = list(dict.fromkeys(key for column in columns.values() for key in column))
    if kinds:
        rows = [[label, *(percent(sum(v for k, v in column.items() if k[0] == kind), total)
                          for column in columns.values())]
                for kind, label in kinds if any(k[0] == kind for k in keys)]
    else:
        rows = [[cell(key[1]), *(percent(column[key], total) if key in column else "-" for column in columns.values())]
                for key in keys if key[0] in ("modifier", "sockets")]
    return {"title": title, "head": [head, *columns], "rows": rows}


KINDS = (("rare", "Becomes rare"), ("sockets", "Gains sockets"), ("modifier", "Gains a modifier"),
         ("item", "Becomes another item"), ("nothing", "No new modifier"))


def corruption_entries(context, rows):
    shard = [r for r in rows if r.has("wss", "cwss")]
    rolls = [r for r in shard if r.op == "16"]
    gear_rows = [r for r in rolls if not on_map(r) and r.codes[0] != "Annihilus"]
    summary, added, used = [], [], set()
    for title, types in CLASSES:
        columns, total = chances(context, gear_rows, types, states_of(types))
        if not columns:
            continue
        summary.append(chance_table(title, "Result", columns, total, KINDS))
        with_one = {name: c for name, c in columns.items() if any(k[0] in ("modifier", "sockets") for k in c)}
        table = chance_table(title, "Modifier or sockets", with_one, total)
        if table["rows"]:
            added.append(table)
        # an ethereal item reaches the `eth` rows; the odds shown are the same
        used |= {r.line for state in states_of(types) for s in (state, (*state, "eth"))
                 for _, r in odds(gear_rows, types, s)}
    anni = [r for r in shard if r.codes[0] == "Annihilus" or "Annihilus" in r.description]
    stray = [r.line for r in gear_rows if r.line not in used]
    if stray:
        context.gen.warnings["corruption rows no item reaches"] = stray
    gear_shard = [r for r in shard if not on_map(r) and r not in anni]
    out = [entry("Equipment Corruptions", gear_shard, summary),
           {"name": "Equipment Corruption Modifiers", "covers": [], "lines": [], "tables": added}]

    map_rows = [r for r in rolls if on_map(r)]
    tables = []
    for tier in sorted({r.codes[0] for r in map_rows}):
        columns, total = chances(context, map_rows, {tier}, STATES)
        keys = list(dict.fromkeys(key for column in columns.values() for key in column))
        name = f"Tier {tier[1]} maps" if tier[1].isdigit() else "Maps"
        tables.append({"title": name, "head": ["Result", *(["Chance"] if len(columns) == 1 else columns)],
                       "rows": [[cell(key[1]), *(percent(c[key], total) if key in c else "-" for c in columns.values())]
                                for key in keys]})
    out.append(entry("Map Corruptions", [r for r in shard if on_map(r)], tables))

    columns, total = chances(context, [r for r in anni if r.op == "16"], {"Annihilus"}, STATES)
    keys = list(dict.fromkeys(key for column in columns.values() for key in column))
    out.append(entry("Annihilus Corruptions", anni, [{
        "title": "", "head": ["Result", "Chance"],
        "rows": [[cell(key[1]), percent(next(iter(columns.values()))[key], total)] for key in keys]}]))
    return out


def cube_rows(context):
    return [Row(r) for r in context.gen.tables.table("cubemain")
            if r["enabled"] == "1" or r["op"] in SWITCHED_ON]


def matcher(gen):
    """covers(earlier input, later input): whether every item the later takes, the earlier takes too."""
    types = {r["Code"]: r for r in gen.tables.table("itemtypes")}
    uniques = {r["index"]: r["code"] for r in gen.tables.table("uniqueitems")}

    @functools.cache  # the same few thousand questions, millions of times
    def ancestors(code):
        found, todo = set(), [code]
        while todo:
            kind = todo.pop()
            if kind and kind not in found:
                found.add(kind)
                todo += [types.get(kind, {}).get("Equiv1"), types.get(kind, {}).get("Equiv2")]
        return found

    @functools.cache
    def is_a(kind, code):
        base = uniques.get(code, code)
        if kind in (code, base, "any"):
            return True
        if base in gen.bases:
            item = gen.bases[base]
            return kind in ancestors(item.get("type")) | ancestors(item.get("type2"))
        return base in types and kind in ancestors(base)

    @functools.cache
    def covers(earlier, later):
        (code, count, flags), (other, needed, asked) = earlier, later
        if count != needed or not is_a(code, other) or not flags - {"upg"} <= asked:
            return False
        # "upg" also takes the upgrades of a base: only a type or another "upg" reaches those.
        return "upg" not in asked or "upg" in flags or code in types or code == "any"

    return covers


def specs(row):
    return [(i[0], next((int(t[4:]) for t in i[1:] if t.startswith("qty=")), 1),
             frozenset(t for t in i[1:] if not t.startswith("qty="))) for i in row.inputs]


def never_matches(gen, rows):
    """The lines of the rows that an earlier row always matches first. A row with an op, a ladder season, or a
    higher difficulty or another class than the later one does not always match. Rows with op 16 or 18 stay."""
    covers = matcher(gen)
    by_shape, found = {}, set()
    for row in sorted(rows, key=lambda r: r.line):
        inputs = specs(row)
        shape = tuple(sorted(i[1] for i in inputs))
        data = row.data

        def behind(wanted):
            return any((first["class"] in ("", data["class"]))
                       and int(first["min diff"] or 0) <= int(data["min diff"] or 0)
                       and any(all(map(covers, order, wanted)) for order in itertools.permutations(before))
                       for first, before in by_shape.get(shape, []))

        if row.op not in ON_A_VALUE and inputs:
            code, count, flags = inputs[0]
            # Every item is ethereal or not: an earlier row for each may stand in front together.
            split = [flags] if flags & {"eth", "noe"} else [flags | {"eth"}, flags | {"noe"}]
            if all(behind([(code, count, asked), *inputs[1:]]) for asked in split):
                found.add(row.line)
        if not row.op and not data["firstLadderSeason"] and not data["lastLadderSeason"]:
            by_shape.setdefault(shape, []).append((data, inputs))
    return found


def missing_set_quiver(gen):
    quivers = {code for code, base in gen.bases.items() if base.get("type") in ("bowq", "xboq")}
    exists = any(r["item"] in quivers for r in gen.tables.table("setitems"))
    return lambda r: not exists and r.codes[0] == "misl" and "set" in r.inputs[0][1:]


def left_out(gen, rows):
    """{line: reason}."""
    shadowed, no_quiver = never_matches(gen, rows), missing_set_quiver(gen)
    rules = ((REFUSAL, lambda r: r.op == "30"), (SHADOWED, lambda r: r.line in shadowed),
             (NO_SET_QUIVER, no_quiver), (MAP_PAGE, map_recipe))
    return {r.line: next(reason for reason, rule in rules if rule(r))
            for r in rows if any(rule(r) for _, rule in rules)}


def imported(context, page, name, body):
    """The checked or corrected paragraphs of the wiki's section; nothing else of its text ships."""
    body = context.corrected(page, name, body)
    text = re.sub(r"\{\|.*?\n\|\}", "", body, flags=re.S)
    lines = [re.sub(r"^(Note:|[*:]+)\s*", "", markup.plain(line)) for line in text.split("\n")
             if not re.match(r"\s*[{|!=<]", line)]
    notes = context.notes(page, name, [line for line in lines if len(line) > 12])
    return {"notes": [n for n in notes if n["checked"]]}


def row_corrections(entry):
    """A correction written as a wiki table row ("|..." or "!...") is shown on our tables, never as a paragraph: the
    row that holds all its cells is marked (`table["fixed"]`, {row index: why}); one no row holds is kept as cells
    (`entry["fix_rows"]`), printed under the tables."""
    prose = []
    for found in entry["corrections"]:
        text = found["text"].strip()
        if text[:1] not in ("|", "!"):
            prose.append(found)
            continue
        cells = [markup.plain(cell).strip() for line in text.split("\n") if not line.startswith("|-")
                 for cell in re.split(r"\|\||!!", line.lstrip("|!"))]
        cells = [cell for cell in cells if cell]
        for table, number, row in ((t, n, r) for t in entry["tables"] for n, r in enumerate(t["rows"])):
            held = [part.lower() for value in row
                    for part in ([value] if isinstance(value, str) else [*value, " ".join(value)])]
            if cells and all(cell.lower() in held for cell in cells):
                table.setdefault("fixed", {})[str(number)] = found["why"]
                break
        else:
            entry.setdefault("fix_rows", []).append({"cells": cells, "why": found["why"]})
    entry["corrections"] = prose


def build(context):
    try:
        rows = cube_rows(context)
    except FileNotFoundError:  # a tree without the Cube table, as the builder's test fixtures are: no pages
        return {"id": "recipes", "title": "Recipes and Crafting", "kind": "recipes", "pages": [],
                "all_page": {**ALL_PAGE, "wiki_page": "Main Page", "sections": []}}
    skipped = left_out(context.gen, rows)
    rows = [r for r in rows if r.line not in skipped]
    pages = []
    for page, make in (("Recipes", recipe_entries), ("Crafting", crafting_entries),
                       ("Corruptions", corruption_entries)):
        entries = make(context, rows)
        text = context.page(page)
        bodies = {} if text is None else {markup.plain(k): v for level in (2, 3)
                                          for k, v in source.sections(text, level).items()}
        for item in entries:
            item["corrections"] = context.corrections(page, item["name"])
            if item["name"] in bodies:
                item["imported"] = imported(context, page, item["name"], bodies[item["name"]])
            row_corrections(item)  # after `imported`, whose notes are matched against every correction
        pages.append({"id": page, "title": page, "label": page, "wiki_page": page, "entries": entries})
    return {"id": "recipes", "title": "Recipes and Crafting", "kind": "recipes",
            "all_page": {**ALL_PAGE, "sections": [p["label"] for p in pages]}, "pages": pages}
