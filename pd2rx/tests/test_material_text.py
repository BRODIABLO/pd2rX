"""Material, rune and Worldstone Shard descriptions match the tables (BRODIABLO/Diablo#1537).

Every recipe, drop source and chance in those texts is derived here from the tables (and, for the drops the plugins
make, from their source), then compared with the strings. A changed recipe or chance fails until the text follows.
The colour codes follow one rule, `coloured` (BRODIABLO/Diablo#1826).
The map orbs, the Catalyst Shard and the Standard of Heroes add who sells them and which maps and batches their
recipes take (BRODIABLO/Diablo#1743).
Where no table holds a fact, the plugin line that makes it true is pinned exactly in PINS.
"""
import copy
import csv
import json
import re
import unittest
from pathlib import Path

ROOT = Path(__file__).resolve().parents[2]
EXCEL = ROOT / "files/data/global/excel"
LNG = ROOT / "files/data/local/lng"
GOLD, WHITE, GREY = "ÿc4", "ÿc0", "ÿc5"
# Quality names keep the game's colour: magic blue, rare yellow, crafted orange. Normal and white stay in the line's
QUALITIES = {"magic Small Charm": "ÿc3", "Magic": "ÿc3", "rare amulet": "ÿc9", "rare": "ÿc9", "crafted": "ÿc8"}
QUALITY = re.compile(rf"\b(?:{'|'.join(QUALITIES)})\b")
# A label ends with its colon and starts a line, or follows a full stop on a line with two pairs
LABEL = re.compile(r"(?:\A|(?<=\. ))[^.:]+:")

# The act and quest bosses a treasure class can name, in the order a line lists them
BOSSES = {
    "SU:The Countess": "The Countess", "bloodraven": "Blood Raven", "summoner": "The Summoner",
    "SU:The Summoner": "The Summoner", "SU:Bloodwitch the Wild": "Bloodwitch the Wild", "nihlathakboss": "Nihlathak",
    "SU:Nihlathak Boss": "Nihlathak", "izual": "Izual", "andariel": "Andariel", "duriel": "Duriel",
    "mephisto": "Mephisto", "diablo": "Diablo", "baalcrab": "Baal",
}
# Rows that name the same treasure class but are no second place to farm: the Countess's extra-drop helper and the
# Wisp Boss superunique (BRODIABLO/Diablo#1537 pull request lists it as unsettled)
NOT_A_SOURCE = {"tcextradrop", "SU:Wisp Boss"}
# The mini-ubers' areas. The engine spawns them, no table does (docs/pd2/pandemonium-uber-tristram.md, section 3)
ORGAN_AREAS = {707: "Matron's Den", 708: "Forgotten Sands", 706: "Furnace of Pain"}

KEYS = ("pk1", "pk2", "pk3")
ORGANS = ("dhn", "bey", "mbr")
ESSENCES = ("tes", "ceh", "bet", "fed")
RUNES = tuple(f"r{n:02}" for n in range(1, 34))

# Items that shared one description and now drop from different places: misc.txt code -> the shared string it started from
SPLIT = {**dict.fromkeys(("dcbl", "dcho", "dcso"), "dcxxDesc"), **dict.fromkeys(("lucb", "lucc", "lucd"), "lucxDesc"),
         **dict.fromkeys(("rtmo", "rtmv"), "rtmxDesc")}
# misc.txt code -> the pinned string this change added for it
NEW = {code: f"pd2rxNote_{code}" for code in KEYS + ORGANS + ESSENCES + RUNES[:-1] + tuple(SPLIT)}
# The uber keys whose use the plugin refuses under its level. ubtm and uba are not usable items, so they keep their text
UBER_KEYS = ("rtmaDesc", "DCloneDesc", "lucaDesc")

ORBS = ("imma", "imra", "rera", "scou", "upma", "upmp", "fort")
# orb -> its Infused version
INFUSED = {"imma": "irma", "imra": "irra", "upma": "urma", "rera": "rrra"}
# the cube codes of the infusing ingredients, as the text names them
INGREDIENTS = {"jewg": "jewels", "rune": "runes", "ggm4": "Perfect Gems"}
MAP_CODES = ("t1me", "t2me", "t3me", "t4me", "t5me", "map", "cmap")
# the strings that gain lines from #1743. Their older lines may be uncoded, so each block ends in white
ORB_KEYS = tuple(f"{c}Desc" for c in (*ORBS, *INFUSED.values(), "iwss", "std"))

PLUGIN_FILES = ("common/boss_sets.h", "common/cube_refusals.h", "core-events/cube_ops.cpp", "core-events/key_drops.cpp",
                "core-events/lucion.cpp", "core-events/maps/native_area.h", "core-events/maps/native_open.h",
                "core-events/maps/native_unique.cpp", "core-events/nihlathak_ai.cpp", "core-events/rathma.cpp",
                "core-events/uber_drops.cpp", "core-events/uber_entry.cpp", "core-events/uber_tristram.cpp")
# (file under plugin/, the source a text relies on, word for word; runs of white space count as one space)
PINS = (
    # map bosses drop the Pure Demonic Essence, in the map levels, and maps open in Hell only
    ("core-events/maps/native_area.h", "return level >= 170 && level <= 231;"),
    ("core-events/maps/native_area.h",
     "} groups[] = {{MaterialBossesA, 11}, {MaterialBossesB, 25}, {MaterialBossesC, 15}, {MaterialBossesD, 20}};"),
    ("core-events/maps/native_area.h",
     "const uint32_t odds = IsMaterialDropLevel(level) ? EssenceDropOdds(monsterClass) : 0;"),
    ("common/boss_sets.h", "inline constexpr int32_t MaterialBossesD[] = {764, 1017, 1120};"),
    ("core-events/maps/native_open.h", "f.difficulty != Hell ? Refusal::NotHell"),
    # the Outer Void's three steps drop one of StepDrops
    ("core-events/maps/native_unique.cpp", "StepDrops[static_cast<size_t>(RollRand()) % std::size(StepDrops)]"),
    # Uber Tristram, Mephisto and the key drop rolls
    ("core-events/uber_tristram.cpp", 'constexpr uint32_t Soulstone = D2RL::Items::MakeItemCode("dcho");'),
    ("core-events/uber_tristram.cpp", "Drop(game, monster, Soulstone, d2r::rva::QualityNormal, -1);"),
    ("core-events/key_drops.cpp", "constexpr int32_t Mephisto = 242, SoulItemLevel = 130;"),
    ("core-events/key_drops.cpp", "if (At<int32_t>(monster, UnitClassId) == Mephisto && difficulty == 2 &&"),
    ("core-events/key_drops.cpp", 'DropUniqueAt(game, monster, D2RL::Items::MakeItemCode("dcso")'),
    ("core-events/key_drops.cpp", "case Where::Undead: return (At<uint32_t>(monstats, MonFlags) & MonUndead) != 0;"),
    ("core-events/key_drops.cpp", "case Where::Demon: return (At<uint32_t>(monstats, MonFlags) & MonDemon) != 0;"),
    ("core-events/key_drops.cpp", "case Where::RedPortal: return level >= FirstRedPortal && level <= LastRedPortal;"),
    ("core-events/key_drops.cpp",
     "return level >= 0 && d2r::Engine<bool (*)(Game*, int32_t) noexcept>(d2r::sig::InTerrorZone)(game, level);"),
    ("core-events/key_drops.cpp", "const int64_t odds = TcOdds(dataFlag, r.tc[difficulty], players);"),
    # Shadow of Mendeln
    ("core-events/nihlathak_ai.cpp", 'DropUniqueAt(game, unit, D2RL::Items::MakeItemCode("rtmv")'),
    ("core-events/nihlathak_ai.cpp", "DropMendelnLoot(game, unit);"),
    # uber keys: rewards, the level, the tier-0 portals
    ("core-events/rathma.cpp", 'constexpr uint32_t Shard = D2RL::Items::MakeItemCode("cwss");'),
    ("core-events/rathma.cpp", "Drop(game, monster, Shard, QualityNormal, -1);"),
    ("core-events/uber_drops.cpp", "constexpr int32_t Dclone = 806;"),
    ("core-events/uber_drops.cpp", 'constexpr Unique Annihilus {D2RL::Items::MakeItemCode("cm1"), 381, 130};'),
    ("core-events/uber_drops.cpp", "Drop(game, monster, Annihilus);"),
    ("core-events/uber_entry.cpp", "} else if (charLevel < MinCharLevel) {"),
    ("core-events/uber_entry.cpp", "const int32_t made = tier == 0 ? OpenGreyPortals("),
    # Lucion's desecration
    ("core-events/lucion.cpp", "if (!altar::ClaimAttempt(*stage, LucionDeadStage, AttemptedStage)) {"),
    ("core-events/lucion.cpp", 'const uint32_t AmuletCode = items::MakeItemCode("amu");'),
    ("core-events/lucion.cpp", ".quality = items::Quality::Rare,"),
    ("core-events/lucion.cpp", 'stat(item, StatCorrupted, 0) == 0 ? "not corrupted"'),
    # Cube refusals
    ("common/cube_refusals.h",
     "if (any([](const Item& i) { return i.mirrored; })) { return Refusal::Mirrored; }"),
    ("common/cube_refusals.h", 'if (has(Code("lsvl")) && any([](const Item& i) { return i.indestructible || i.bow || '
                               'i.throwingPotion || i.code == Code("7cr "); })) { return Refusal::CannotBeEthereal; }'),
    ("core-events/cube_ops.cpp",
     ".bow = isType(item, refuse::TypeBow) != 0 || isType(item, refuse::TypeCrossbow) != 0,"),
    ("core-events/cube_ops.cpp", ".indestructible = stat(item, refuse::StatIndestructible, 0) != 0,"),
)


def rows(name):
    with open(EXCEL / f"{name}.txt", encoding="utf-8", newline="") as f:
        return list(csv.DictReader(f, delimiter="\t"))


def load_strings(folder="strings"):
    out = {}
    for name in ("item-names", "item-modifiers", "item-runes", "monsters", "levels"):
        path = LNG / folder / f"{name}.json"
        out.update((r["Key"], r["enUS"]) for r in json.loads(path.read_text("utf-8-sig")))
    return out


def string_record(folder, key):
    records = json.loads((LNG / folder / "item-modifiers.json").read_text("utf-8-sig"))
    return next((r for r in records if r["Key"] == key), None)


def load():
    tables = {n: rows(n) for n in ("misc", "cubemain", "treasureclassex", "monstats", "superuniques", "levels")}
    tables["plugin"] = {f: " ".join((ROOT / "plugin" / f).read_text("utf-8").split()) for f in PLUGIN_FILES}
    tables["strings"] = load_strings()
    return tables


def name_of(t, code):
    row = next(r for r in t["misc"] if r["code"] == code)
    text = re.sub("ÿc.", "", t["strings"][row["namestr"]])
    return "".join(c for c in text if c.isascii()).strip()


def recipes(t):
    """Enabled cube rows as (inputs as (code, qty) pairs, output code, row)."""
    for row in t["cubemain"]:
        if row["enabled"] != "1":
            continue
        inputs = []
        for n in range(1, 8):
            cell = row[f"input {n}"].strip('"')
            if cell:
                code = cell.split(",")[0]
                qty = re.search(r"qty=(\d+)", cell)
                inputs.append((code, int(qty[1]) if qty else 1))
        yield inputs, row["output"].strip('"').split(",")[0], row


def combine_output(t, codes):
    """The output of the recipe that takes exactly one of each of `codes`."""
    outputs = {out for inputs, out, _ in recipes(t)
               if sorted(c for c, _ in inputs) == sorted(codes) and all(q == 1 for _, q in inputs)}
    if len(outputs) != 1:
        raise AssertionError(f"recipe {'+'.join(codes)}: outputs {sorted(outputs)}")
    return outputs.pop()


def upgrade(t, code):
    """The cheapest upgrade: the recipe that takes only this rune, as (quantity, result code), or None."""
    found = {(inputs[0][1], out) for inputs, out, _ in recipes(t)
             if len(inputs) == 1 and inputs[0][0] == code and out in RUNES and out != code}
    if not found:
        return None
    return min(found)


def drop_line(t, code):
    """`Drops from: <bosses> (<difficulties>)`, from the treasure classes outside terror zones."""
    classes = {r["Treasure Class"]: [r[f"Item{n}"].strip('"').split(",")[0] for n in range(1, 11)]
               for r in t["treasureclassex"]}
    cache = {}

    def holds(tc):
        if tc not in cache:
            cache[tc] = False
            cache[tc] = any(i == code or (i in classes and holds(i)) for i in classes.get(tc, ()))
        return cache[tc]

    found = {}
    for table, key, prefixes in (("monstats", "Id", "TreasureClass"), ("superuniques", "Superunique", "TC")):
        for row in t[table]:
            source = row[key] if table == "monstats" else f"SU:{row[key]}"
            for column, tc in row.items():
                if not column or not column.startswith(prefixes) or "Desecrated" in column or not holds(tc):
                    continue
                source_id = source.removesuffix("Map")
                if source_id in NOT_A_SOURCE:
                    continue
                if source_id not in BOSSES:
                    raise AssertionError(f"{code} also drops from {source} ({column} = {tc}): name it in the text")
                difficulty = "Hell" if "(H)" in column else "Nightmare" if "(N)" in column else "Normal"
                found.setdefault(source_id, set()).add(difficulty)
    difficulties = {frozenset(v) for v in found.values()}
    if len(difficulties) != 1:
        raise AssertionError(f"{code}: sources differ in difficulty: {found}")
    names = dict.fromkeys(BOSSES[s] for s in BOSSES if s in found)
    order = [d for d in ("Normal", "Nightmare", "Hell") if d in next(iter(difficulties))]
    return f"Drops from: {', '.join(names)} ({', '.join(order)})"


def level_name(t, level):
    row = next(r for r in t["levels"] if r["Id"] == str(level))
    return t["strings"][row["LevelName"]]


def organ_source(t, code):
    found = re.findall(r'\{(\d+), \{D2RL::Items::MakeItemCode\("(\w+)"\)', t["plugin"]["core-events/uber_drops.cpp"])
    monster = next(int(m) for m, c in found if c == code)
    row = next(r for r in t["monstats"] if r["*hcIdx"] == str(monster))
    return f"Drops from: {re.sub('ÿc.', '', t['strings'][row['NameStr']])} ({ORGAN_AREAS[monster]})"


def shard_roll(t, kinds, quality, socketed):
    """Shares of 1000 per outcome when a Worldstone Shard corrupts an item with these cube types, and the lowest and
    highest socket count it can roll (or None): the first enabled row in table order that matches the item and the roll
    wins, as the cube does."""
    matching = []
    for inputs, _, row in recipes(t):
        cells = [row[f"input {n}"].strip('"').split(",") for n in (1, 2)]
        if row["op"] != "16" or cells[1][0] != "wss":
            continue
        code, quals = cells[0][0], set(cells[0][1:])
        wanted = quals & {"nor", "hiq", "low", "mag", "rar", "set", "uni", "crf"}
        if code not in kinds or (wanted and quality not in wanted):
            continue
        if ("nos" in quals and socketed) or ("sock" in quals and not socketed):
            continue
        matching.append(row)
    shares, counts, done = {}, [], 0
    for row in matching:
        top = int(row["value"])
        if top <= done:
            continue
        mods = [row[f"mod {n}"] for n in range(1, 6)]
        outcome = "rare" if row["output"].startswith('"usetype,rar') or row["output"].startswith("usetype,rar") \
            else "sockets" if "sock" in mods else "bonus"
        if outcome == "sockets":
            n = mods.index("sock") + 1
            counts += [int(row[f"mod {n} min"]), int(row[f"mod {n} max"])]
        shares[outcome] = shares.get(outcome, 0) + top - done
        done = top
    if done != 1000:
        raise AssertionError(f"{sorted(kinds)} {quality}: the rolls stop at {done} of 1000")
    return shares, (min(counts), max(counts)) if counts else None


SOCKETABLE = ({"weap"}, {"weap", "2han"}, {"weap", "misl", "bow", "2han"}, {"weap", "misl", "xbow", "2han"},
              {"armo", "helm"}, {"armo", "tors"}, {"armo", "shld"})
NEVER_SOCKETED = ({"armo", "belt"}, {"armo", "boot"}, {"armo", "glov"}, {"ring", "rin"}, {"amul"})
BETTER = ("mag", "rar", "set", "uni", "crf")
QUIVERS = {"misl"}
# boots, gloves and belts: no socket in the game whatever a `sock` row rolls, so their white rows' sockets share is nothing
WORN = ({"armo", "boot"}, {"armo", "glov"}, {"armo", "belt"})
# What the "White, can gain sockets" line covers, as (cube types, quality). Quivers have a normal white row only. Boots, gloves and
# belts have their own line: they cannot gain sockets (armor.txt gemsockets 0), whatever their white rows roll
WHITE_LINE = tuple((k, q) for k in SOCKETABLE for q in ("nor", "hiq", "low")) + ((QUIVERS, "nor"),)


def shard_lines(t):
    labels = {"rare": "turns into a random rare", "sockets": "sockets", "bonus": "bonus"}

    def same(items, part, what):
        seen = {repr(part(*shard_roll(t, *item))) for item in items}
        if len(seen) != 1:
            raise AssertionError(f"one line, several {what}: {sorted(seen)}")
        return part(*shard_roll(t, *items[0]))

    def odds(items, names=labels):
        shares = same(items, lambda shares, _: dict(sorted(shares.items())), "odds")
        return ", ".join(f"{shares[k] / 10:g}% {names[k]}" for k in names if k in shares)

    def sockets(*kinds, items=None):
        low, high = same(items or [(k, q, False) for k in kinds for q in BETTER], lambda _, counts: counts, "ranges")
        return f"{low}-{high}"

    white = [(k, q, False) for k, q in WHITE_LINE]
    open_ = [(k, q, False) for k in (*SOCKETABLE, QUIVERS) for q in BETTER]
    # the non-white items that cannot gain sockets: the types that never have any, and items that already have them
    closed = [(k, q, False) for k in NEVER_SOCKETED for q in BETTER] + [(k, q, True) for k in SOCKETABLE for q in BETTER]
    white_worn = [(k, q, False) for k in WORN for q in ("nor", "hiq", "low")]
    other, two, bow, xbow, *worn = SOCKETABLE
    return [f"White, can gain sockets: {odds(white, labels | {'sockets': sockets(items=white) + ' sockets'})}",
            f"White boots, gloves, belts: {odds(white_worn, labels | {'sockets': 'nothing'})}",
            f"Can gain sockets: {odds(open_)}",
            f"Two-handed, bow, crossbow: {sockets(two, bow, xbow)}. Other weapons: {sockets(other)}",
            f"Helm, armor, shield: {sockets(*worn)}. Quiver: {sockets(QUIVERS)}",
            f"Not white, cannot gain sockets: {odds(closed)}",
            "The item's maximum sockets still apply"]


def bonus_claims_on_white_worn(text):
    """The lines of a stored shard text that promise a bonus and do not leave out white boots, gloves and belts. Those
    cannot gain sockets, so only a condition on sockets one can gain, or on the item not being white, leaves them out."""
    excluding = ("White, can gain sockets:", "Can gain sockets:", "Not white, ")
    lines = plain(text).split("\n")
    return [line for line in lines if "bonus" in line and not line.startswith(excluding)]


def source(t, file, pattern):
    """The groups of the one match of `pattern` in a plugin file."""
    found = re.findall(pattern, t["plugin"][file])
    if len(found) != 1:
        raise AssertionError(f"plugin/{file}: {len(found)} matches of {pattern}")
    return found[0]


def cube_rows(t, code):
    """Enabled cube rows whose second ingredient is `code`, as (first ingredient's words, row)."""
    return [(row["input 1"].strip('"').split(","), row) for _, _, row in recipes(t)
            if row["input 2"].strip('"').split(",")[0] == code]


def one(values, what):
    if len(set(values)) != 1:
        raise AssertionError(f"{what}: {sorted(set(values))}")
    return values[0]


def drop_places(t):
    """`Drops from: ...` of the boss materials, from the plugin's rolls and the treasure classes."""
    outer = re.findall(r'MakeItemCode\("(\w+)"\)', source(t, "core-events/maps/native_unique.cpp",
                                                          r"StepDrops\[\] = \{(.*?)\};"))
    if sorted(outer) != sorted([*SPLIT, "cm2f"]):
        raise AssertionError(f"the Outer Void drops {outer}")
    void = "Outer Void Map"
    classes = {r["Treasure Class"]: r for r in t["treasureclassex"]}
    rolls = dict(re.findall(r'MakeItemCode\("(\w+)"\), Where::(\w+),', t["plugin"]["core-events/key_drops.cpp"]))
    first, last = map(int, source(t, "core-events/key_drops.cpp", r"FirstRedPortal = (\d+), LastRedPortal = (\d+);"))
    places = {"Undead": "undead", "Demon": "demons", "TerrorZone": "Terror Zone monsters",
              "RedPortal": ", ".join(level_name(t, n) for n in range(first, last + 1))}
    found = {}
    for code in ("lucb", "lucc", "lucd", "rtmo"):
        tcs = source(t, "core-events/key_drops.cpp",
                     rf'MakeItemCode\("{code}"\), Where::\w+, \{{"([^"]+)", "([^"]+)", "([^"]+)"\}}')
        rolled = [int(classes[tc]["Unique"] or 0) > 0 for tc in tcs]
        if rolled not in ([False, False, True], [True, True, True]):
            raise AssertionError(f"{code}: rolls on difficulties {rolled}")
        hell = "" if all(rolled) else " (Hell)"
        found[code] = f"{places[rolls[code]]}, {void}{hell}"
    bosses = drop_line(t, "dcso").removeprefix("Drops from: ")
    if not bosses.endswith(" (Hell)"):
        raise AssertionError(f"dcso: {bosses}")
    mephisto = source(t, "core-events/key_drops.cpp", r"Mephisto = (\d+),")
    row = next(r for r in t["monstats"] if r["*hcIdx"] == mephisto)
    found["dcso"] = f"{t['strings'][row['NameStr']]}, {bosses.removesuffix(' (Hell)')}, {void} (Hell)"
    found["dcbl"] = f"map bosses, {void} (Hell)"
    found["dcho"] = f"Uber {level_name(t, 136)}, {void}"
    found["rtmv"] = f"Shadow of Mendeln (map event), {void} (Hell)"
    return {code: f"Drops from: {text}" for code, text in found.items()}


def uber_key_lines(t):
    level = source(t, "core-events/uber_entry.cpp", r"MinCharLevel = (\d+);")
    portals = source(t, "core-events/uber_entry.cpp", r"GreyPortalIds\[\] = \{(.*?)\};").count('"') // 2
    other, high = source(t, "core-events/lucion.cpp", r"chance = tier == 1 \|\| tier == 2 \? (\d+) : (\d+);")[::-1]
    tiers = f"Tier 0: {portals} portals to return. Tiers 1-2: no return"
    opens = {"rtmaDesc": ["Opens: Rathma and Mendeln", f"Reward: {name_of(t, 'cwss')}"],
             "DCloneDesc": ["Opens: Diablo Clone", f"Reward: {t['strings']['Annihilus']}"],
             "lucaDesc": ["Opens: Lucion", "Reward: 1 try to desecrate a corrupted amulet",
                          f"Success: {other}% (tier 0), {high}% (tiers 1-2), else a new rare amulet"]}
    return level, {key: lines + [tiers] for key, lines in opens.items()}


def socket_lines(t, code):
    found = {}
    for words, row in cube_rows(t, code):
        if "nos" not in words or row["mod 1"] != "sock":
            raise AssertionError(f"{code}: {words} {row['mod 1']}")
        found[words[0]] = f"{row['mod 1 min']}-{row['mod 1 max']}"
    two = ("2han", "bow", "xbow")
    others = ("weap", "helm", "tors", "shld", "misl")
    if set(found) - {"thro"} != set(two + others):
        raise AssertionError(f"{code}: takes {sorted(found)}")
    return [f"Two-handed weapons, bows, crossbows: {one([found[k] for k in two], code)} sockets",
            f"Other weapons, helms, armor, shields, quivers: {one([v for k, v in found.items() if k not in two], code)}",
            "Item must have no sockets; its base maximum applies"]


def tainted_lines(t):
    """The Tainted Worldstone Shard's five outcomes on an Annihilus."""
    done, outcomes = 0, {}
    for _, row in cube_rows(t, "cwss"):
        if row["op"] != "16":
            continue
        share, done = int(row["value"]) - done, int(row["value"])
        mods = {row[f"mod {n}"]: (row[f"mod {n} min"], row[f"mod {n} max"]) for n in range(1, 6) if row[f"mod {n}"]}
        for mod in ("corrupt", "corruptnum", "dye"):
            mods.pop(mod, None)
        outcomes[row["output"].strip('"') if not mods else "+".join(mods)] = (share, mods)
    if done != 1000 or sorted(outcomes) != ["addxp", "allskills", "cm1,mag", "res-all", "vit+enr"]:
        raise AssertionError(f"Tainted Worldstone Shard: {sorted(outcomes)} of {done}")
    share = one([s for s, _ in outcomes.values()], "Tainted Worldstone Shard shares") // 10

    def value(outcome, mod):
        low, high = outcomes[outcome][1][mod]
        return low if low == high else f"{low}-{high}"

    return [f"{share}% each: +{value('allskills', 'allskills')} All Skills, {value('addxp', 'addxp')}% Experience, "
            f"+{value('res-all', 'res-all')} All Resists,",
            f"+{value('vit+enr', 'vit')} Vit and +{value('vit+enr', 'enr')} Energy, or a magic Small Charm",
            "(the Small Charm replaces the Annihilus)"]


def mirror_lines(t):
    kinds = {"weap": "weapon", "armo": "armor", "ring": "ring", "amul": "amulet"}
    kinds.update({f"{k}{n}": "quiver" for k in ("aqv", "cqv") for n in ("", "2", "3")})
    qualities = {"mag": "Magic", "rar": "rare", "crf": "crafted"}
    seen = set()
    for words, row in cube_rows(t, "llmr"):
        both = (row["output"], row["output b"], row["mod 2"], row["b mod 2"])
        if both != ("useitem", "useitem", "mirrored", "mirrored"):
            raise AssertionError(f"Lilith's Mirror on {words}: {both}")
        seen.add((words[0], words[1]))
    if seen != {(k, q) for k in kinds for q in qualities}:
        raise AssertionError(f"Lilith's Mirror takes {sorted(seen)}")
    return [f"{', '.join(qualities.values())}: {', '.join(dict.fromkeys(kinds.values()))}",
            "You end up with 2 of the item, both mirrored", "Mirrored items cannot be used in the Cube again"]


def vial_lines(t):
    found = sorted((words[0], words[1], row["mod 1"]) for words, row in cube_rows(t, "lsvl"))
    if found != [("armo", "noe", "ethereal"), ("weap", "noe", "ethereal")]:
        raise AssertionError(f"Vial of Lightsong: {found}")
    return ["Weapons and armor only", "Not bows, crossbows or indestructible items"]


def ashes_lines(t):
    alone = [row for inputs, _, row in recipes(t) if inputs == [("Hellfire Torch", 1)]]
    if [row[c].strip('"').split(",")[0] for row in alone for c in ("output", "output c") if row[c]].count("cm2f") != 1:
        raise AssertionError("a Hellfire Torch cubed alone no longer makes the Ashes")
    return ["Made from: a Hellfire Torch cubed alone"]


def coloured(line, above=""):
    """The colour rule for one display line, `above` being the plain line over it (BRODIABLO/Diablo#1826): a label up
    to its colon is gold and its value white, the value's continuation line (the line above ends with a comma) is white
    too, and any other line is grey. A quality name takes the game's colour, then the line's colour comes back."""
    def part(colour, text):
        return colour + QUALITY.sub(lambda m: f"{QUALITIES[m[0]]}{m[0]}{colour}", text)

    labels = list(LABEL.finditer(line))
    if not labels:
        return part(WHITE if LABEL.match(above) and above.endswith(",") else GREY, line)
    ends = [label.start() for label in labels[1:]] + [len(line)]
    return "".join(part(GOLD, label[0]) + part(WHITE, line[label.end():end]) for label, end in zip(labels, ends))


def plain(text):
    return re.sub("ÿc.", "", text)


def vendors(t, code):
    row = next(r for r in t["misc"] if r["code"] == code)
    return [m[1] for column, value in row.items() if value not in ("", "0")
            and (m := re.fullmatch(r"([A-Z][a-z]+)Min", column or ""))]


def map_rows(t, code):
    """Enabled cube rows that take `code` and a map, as (map words, the other input codes, row)."""
    found = []
    for inputs, _, row in recipes(t):
        codes = [c for c, _ in inputs]
        maps = [row[f"input {n}"].strip('"').split(",") for n in range(1, 8)]
        maps = [words for words in maps if words[0] in MAP_CODES]
        if code in codes and maps:
            found.append((maps[0], [c for c in codes if c != code and c not in MAP_CODES], row))
    if not found:
        raise AssertionError(f"{code}: no map recipe")
    return found


def batches(numbers):
    """1, 2, 3, 10, 20 -> "1-3, 10 or 20"."""
    runs = []
    for n in sorted(numbers):
        if runs and n == runs[-1][1] + 1:
            runs[-1][1] = n
        else:
            runs.append([n, n])
    words = [str(a) if a == b else f"{a}-{b}" for a, b in runs]
    return " or ".join(filter(None, (", ".join(words[:-1]), words[-1])))


def infusing_lines(t, code):
    sizes, ingredients = [], set()
    for inputs, out, row in recipes(t):
        if out != INFUSED[code] or code not in [c for c, _ in inputs]:
            continue
        size = one([q for _, q in inputs], f"{code} batch")
        if f"qty={size}" not in row["output"]:
            raise AssertionError(f"{code}: {size} orbs make {row['output']}")
        sizes.append(size)
        ingredients.add(tuple(c for c, _ in inputs if c != code))
    if len(ingredients) != 1 or len(sizes) != len(set(sizes)):
        raise AssertionError(f"{code}: infusing rows take {sorted(ingredients)} in {sorted(sizes)}")
    return [f"Infuse: Cube {batches(sizes)} orbs,",
            f"with as many {' and '.join(INGREDIENTS[c] for c in ingredients.pop())}"]


def refuses_normal_maps_only(t, code):
    """The quality words of the map rows of `code`: op 30 rows refuse Normal maps and the others take any quality."""
    rows_ = map_rows(t, code)
    refused = {q for words, _, row in rows_ if row["op"] == "30" for q in words[1:]}
    taken = [words for words, _, row in rows_ if row["op"] != "30"]
    if refused != {"nor"} or any(len(words) > 1 for words in taken):
        raise AssertionError(f"{code}: refuses {sorted(refused)}, takes {taken}")
    return {words[0] for words in taken}


def orb_lines(t):
    """The lines #1743 adds, per string Key."""
    added = {}
    for code in ORBS:
        lines = []
        # these orbs change a map's quality: every such row asks for a map that is not corrupted
        if code in ("scou", *INFUSED):
            gates = {(row["op"], row["param"], row["value"]) for _, _, row in map_rows(t, code)}
            if gates != {("18", "414", "0")}:
                raise AssertionError(f"{code}: map rows gated on {sorted(gates)}")
            lines.append("Does not work on corrupted maps")
        if code in INFUSED:
            lines += infusing_lines(t, code)
        if code == "upmp":
            taken = map_rows(t, code)
            if any(len(words) > 1 and words[1] in ("nor", "mag", "rar", "uni") for words, _, _ in taken):
                raise AssertionError("upmp: a row names a map quality")
            made = {(words[0], row["output"].strip('"')) for words, _, row in taken}
            if made != {("t1me", "t2me,nor"), ("t2me", "t3me,nor")}:
                raise AssertionError(f"upmp: makes {sorted(made)}")
            lines += ["Tier 1 or 2 maps only", "The new map is always Normal"]
        lines.append(f"Sold by: {', '.join(vendors(t, code))}")
        added[f"{code}Desc"] = lines
    for code in INFUSED.values():
        if vendors(t, code) or any(others for _, others, _ in map_rows(t, code)):
            raise AssertionError(f"{code}: sold, or takes more than the map")
        added[f"{code}Desc"] = ["Needs only the map - no jewel, rune or gem"]
    if refuses_normal_maps_only(t, "iwss") != {"t1me", "t2me", "t3me"}:
        raise AssertionError("iwss: takes other maps")
    added["iwssDesc"] = ["Magic or Rare maps only"]
    # the Standard takes unique maps too, which its older line names
    if refuses_normal_maps_only(t, "std") != {"map"}:
        raise AssertionError("std: takes other maps")
    added["stdDesc"] = ["Not for Normal maps"]
    return added


def block(key, lines):
    return stored(lines, WHITE if key in ORB_KEYS else GREY)


def stored(lines, behind=GREY):
    """D2R draws a description bottom line first, so the string holds the display lines in reverse order. A colour
    carries into the lines stored after it, so the block ends in `behind`, the colour the older lines start in: grey for
    the older uncoded how-to lines of #1537."""
    text = [coloured(line, above) for above, line in zip(["", *lines], lines)]
    if re.findall("ÿc.", text[0])[-1] != behind:
        text[0] += behind
    return "\n".join(reversed(text))


def expected(t):
    """Display lines per string Key, top line first. `new` strings are whole texts; `added` lines follow old ones."""
    for file, snippet in PINS:
        if snippet not in t["plugin"][file]:
            raise AssertionError(f"plugin/{file} no longer says: {snippet}")
    new, added = {}, {}
    keys = " + ".join(name_of(t, c) for c in KEYS)
    combine_output(t, KEYS)
    areas = [level_name(t, n) for n in (133, 134, 135)]
    for code in KEYS:
        new[code] = [f"Combine: {keys}", f"Opens: {areas[0]}, {areas[1]} or {areas[2]}", drop_line(t, code)]
    if combine_output(t, ORGANS) != "Pandemonium Finale Portal":
        raise AssertionError("the organs no longer open the finale portal")
    rewards = [name for var, name in (("Torch", "Hellfire Torch"), ("Soulstone", name_of(t, "dcho")))
               if f"Drop(game, monster, {var}," in t["plugin"]["core-events/uber_tristram.cpp"]]
    for code in ORGANS:
        new[code] = [f"Combine: {' + '.join(name_of(t, c) for c in ORGANS)}",
                     f"Opens: Uber {level_name(t, 136)} - Mephisto, Diablo and Baal at once",
                     f"Reward: {', '.join(rewards)}", organ_source(t, code)]
    token = combine_output(t, ESSENCES)
    for code in ESSENCES:
        new[code] = [f"Combine: all 4 Essences = {name_of(t, token)}", "Token: resets your skill and stat points",
                     drop_line(t, code)]
    for code in RUNES:
        found = upgrade(t, code)
        if found:
            rune = name_of(t, code).removesuffix(" Rune")
            new[code] = [f"Upgrade: {found[0]}x {rune} = {name_of(t, found[1]).removesuffix(' Rune')}"]
    added["toaDesc"] = [f"Made from: all {len(ESSENCES)} Essences"]
    combine = {"dcxxDesc": [f"Combine: all 3 souls = {name_of(t, combine_output(t, ('dcbl', 'dcho', 'dcso')))}"],
               "lucxDesc": [f"Combine: all 3 marks = {name_of(t, combine_output(t, ('lucb', 'lucc', 'lucd')))}"]}
    voidstone = name_of(t, combine_output(t, ("rtmv", "rtmo", "cm2f")))
    if combine_output(t, ("rtmv", "rtmo", "Hellfire Torch")) != "rtma":
        raise AssertionError("the Torch no longer makes the Voidstone")
    combine["rtmxDesc"] = ["Combine: Jawbone + Splinter + Hellfire Torch or Ashes", f"Makes: {voidstone}"]
    for code, drops in drop_places(t).items():
        new[code] = (combine[SPLIT[code]] + [drops], SPLIT[code])
    added["cm2fDesc"] = [f"Combine: Jawbone + Splinter + Ashes = {voidstone}"] + ashes_lines(t)
    added.update(uber_key_lines(t)[1])
    added["lboxDesc"] = socket_lines(t, "lbox")
    added["lppDesc"] = socket_lines(t, "lpp")
    added["cwssDesc"] = tainted_lines(t)
    added["llmrDesc"] = mirror_lines(t)
    added["lsvlDesc"] = vial_lines(t)
    added["wssDesc"] = shard_lines(t)
    added.update(orb_lines(t))
    return new, added


def mismatches(t, strings):
    new, added = expected(t)
    wrong = []
    for code, lines in new.items():
        # a split item's lines sit below the text it shared, which keeps its own words
        text = stored(lines) if code not in SPLIT else stored(lines[0]) + "\n" + strings[lines[1]]
        if strings.get(NEW[code]) != text:
            wrong.append(NEW[code])
    # added lines sit below the text the item already had, which starts the stored string
    for key, lines in added.items():
        below = block(key, lines) + "\n"
        if key in UBER_KEYS:
            below += f"ÿc1Requires level {uber_key_lines(t)[0]}\n"
        if not strings.get(key, "").startswith(below):
            wrong.append(key)
    return wrong


class MaterialTextTests(unittest.TestCase):
    @classmethod
    def setUpClass(cls):
        cls.tables = load()

    def changed(self, table, match, **cells):
        t = dict(self.tables)
        t[table] = copy.deepcopy(t[table])
        hits = [r for r in t[table] if match(r)]
        self.assertTrue(hits)
        for row in hits:
            row.update(cells)
        return t

    def test_texts_match_the_tables(self):
        self.assertEqual(mismatches(self.tables, self.tables["strings"]), [])

    def test_wording_without_colour_codes_is_approved(self):
        new, added = expected(self.tables)
        for folder in ("strings", "strings-legacy"):
            strings = load_strings(folder)
            texts = [(NEW[code], lines[0] if code in SPLIT else lines) for code, lines in new.items()]
            for key, lines in texts + list(added.items()):
                self.assertEqual(plain(strings[key]).split("\n")[:len(lines)], lines[::-1], (folder, key))

    def test_colour_rule(self):
        self.assertEqual(coloured("Upgrade: 3x El = Eld"), "ÿc4Upgrade:ÿc0 3x El = Eld")
        self.assertEqual(coloured("Quiver only"), "ÿc5Quiver only")
        self.assertEqual(coloured("Helm: 1-3. Quiver: 1-2"), "ÿc4Helm:ÿc0 1-3. ÿc4Quiver:ÿc0 1-2")
        self.assertEqual(coloured("+10 Vit, or a magic Small Charm", "20% each: +1 All Skills,"),
                         "ÿc0+10 Vit, or a ÿc3magic Small Charmÿc0")
        self.assertEqual(stored(["Makes: Voidstone", "Quiver only"]), "ÿc5Quiver only\nÿc4Makes:ÿc0 Voidstoneÿc5")
        self.assertEqual(coloured("Magic, rare: ring"), "ÿc4ÿc3Magicÿc4, ÿc9rareÿc4:ÿc0 ring")

    def test_catches_a_wrong_colour_or_wording(self):
        for key, old, new in (("wssDesc", "ÿc4Quiver:", "ÿc5Quiver:"),
                              (NEW["pk1"], "ÿc0 The Countess", "ÿc5 The Countess"),
                              (NEW["r01"], "3x El", "4x El"),
                              ("toaDesc", "Essencesÿc5", "Essences"),
                              ("llmrDesc", "ÿc9rare", "rare"),
                              ("cwssDesc", "ÿc0+20-25", "ÿc5+20-25")):
            strings = dict(self.tables["strings"])
            self.assertIn(old, strings[key])
            strings[key] = strings[key].replace(old, new, 1)
            self.assertEqual(mismatches(self.tables, strings), [key], new)

    def test_legacy_copies_match(self):
        legacy, modern = load_strings("strings-legacy"), self.tables["strings"]
        for key, lines in expected(self.tables)[1].items():
            added = block(key, lines) + "\n"
            self.assertTrue(legacy[key].startswith(added) and modern[key].startswith(added), key)
        for key in UBER_KEYS:
            self.assertIn("ÿc1Requires level 80\n", legacy[key])
        # legacy graphics read strings-legacy: every new key must exist there, with the same id and text
        for key in NEW.values():
            self.assertEqual(string_record("strings-legacy", key), string_record("strings", key), key)

    def test_every_described_item_points_at_its_text(self):
        misc = {r["code"]: r for r in self.tables["misc"]}
        for code, key in NEW.items():
            self.assertEqual((misc[code]["spelldesc"], misc[code]["spelldescstr"]), ("1", key), code)

    def test_runes_list_upgrades_only(self):
        new, _ = expected(self.tables)
        self.assertEqual([c for c in RUNES if c not in new], ["r33"])
        for code in RUNES[:-1]:
            self.assertRegex(self.tables["strings"][NEW[code]], rf"\A{GOLD}Upgrade:{WHITE} \dx \w+ = \w+{GREY}\Z")

    def test_no_shard_line_claims_a_bonus_for_white_boots_gloves_or_belts(self):
        worn = [r for r in rows("armor") if r["type"] in ("boot", "glov", "belt")]
        self.assertEqual({r["gemsockets"] or "0" for r in worn}, {"0"})
        for kinds in WORN:
            for quality in ("nor", "hiq", "low"):
                self.assertNotIn("bonus", shard_roll(self.tables, kinds, quality, False)[0], (kinds, quality))
        for folder in ("strings", "strings-legacy"):
            self.assertEqual(bonus_claims_on_white_worn(load_strings(folder)["wssDesc"]), [], folder)
        old = "Cannot gain sockets: 25% turns into a random rare, 75% bonus"
        self.assertEqual(bonus_claims_on_white_worn(GREY + old), [old])

    def test_catches_a_changed_recipe(self):
        t = self.changed("cubemain", lambda r: r["input 1"].strip('"') == "r20,qty=3" and not r["input 2"],
                         **{"input 1": "r20,qty=2"})
        self.assertEqual(mismatches(t, self.tables["strings"]), [NEW["r20"]])

    def test_catches_a_changed_chance(self):
        t = self.changed("cubemain", lambda r: r["input 2"].strip('"') == "wss,qty=1" and r["value"] == "250", value="300")
        self.assertIn("wssDesc", mismatches(t, self.tables["strings"]))

    def test_catches_a_changed_shard_socket_range(self):
        # one changed table range per socket count the text names: (first ingredient of the rows, line, new range)
        for first, line, text in (
                (("weap,nos,nor", "weap,nos,hiq", "weap,nos,low", "armo,nos,nor", "armo,nos,hiq", "armo,nos,low",
                  "misl,nos,nor"), 0, "1-7 sockets"),
                (("bow,nos", "xbow,nos", "2han,nos"), 3, "Two-handed, bow, crossbow: 3-7."),
                (("weap,nos",), 3, "Other weapons: 2-7"),
                (("tors,nos", "helm,nos", "shld,nos"), 4, "Helm, armor, shield: 1-7."),
                (("misl,nos",), 4, "Quiver: 1-7")):
            t = dict(self.tables)
            t["cubemain"] = copy.deepcopy(t["cubemain"])
            hits = [r for r in t["cubemain"] if r["input 1"].strip('"') in first
                    and r["input 2"].strip('"').startswith("wss") and r["mod 2"] == "sock"]
            top = max(int(r["mod 2 max"]) for r in hits)
            for row in hits:
                if int(row["mod 2 max"]) == top:
                    row["mod 2 max"] = "7"
            self.assertIn(text, shard_lines(t)[line])
            self.assertEqual(mismatches(t, self.tables["strings"]), ["wssDesc"], text)

    def test_catches_one_shard_line_with_two_ranges(self):
        for first in ("misl,nos,nor", "xbow,nos", "helm,nos"):
            t = self.changed("cubemain", lambda r: r["input 1"].strip('"') == first and r["mod 2"] == "sock"
                             and r["input 2"].strip('"').startswith("wss"), **{"mod 2 max": "7"})
            with self.assertRaisesRegex(AssertionError, "one line, several ranges"):
                mismatches(t, self.tables["strings"])

    def test_catches_changed_quiver_odds(self):
        # the normal white row, the unsocketed any-quality row and the normal quiver's last bonus row
        for quals, value in (("nor", "500"), ("", "250"), ("", "500")):
            first = ",".join(filter(None, ("misl", "nos", quals)))
            t = self.changed("cubemain", lambda r: r["input 1"].strip('"') == first and r["op"] == "16"
                             and r["input 2"].startswith(('wss', '"wss')) and r["value"] == value, value="300")
            with self.assertRaisesRegex(AssertionError, "one line, several odds"):
                mismatches(t, self.tables["strings"])

    def test_catches_a_changed_reward_item(self):
        for file, old, new in (("core-events/uber_tristram.cpp", 'MakeItemCode("dcho")', 'MakeItemCode("dcso")'),
                               ("core-events/uber_drops.cpp", 'MakeItemCode("cm1"), 381', 'MakeItemCode("cm2"), 381'),
                               ("core-events/uber_drops.cpp", '"cm1"), 381', '"cm1"), 382')):
            with self.assertRaisesRegex(AssertionError, f"{file} no longer says"):
                mismatches(self.plugin_changed(file, old, new), self.tables["strings"])

    def test_catches_a_changed_drop(self):
        t = self.changed("treasureclassex", lambda r: r["Treasure Class"] == "Izual (H)",
                         **{f"Item{n}": "" for n in range(1, 11)})
        self.assertEqual(mismatches(t, self.tables["strings"]), [NEW["pk3"]])

    def plugin_changed(self, file, old, new):
        t = dict(self.tables)
        t["plugin"] = dict(t["plugin"])
        self.assertIn(old, t["plugin"][file])
        t["plugin"][file] = t["plugin"][file].replace(old, new)
        return t

    def test_usable_uber_keys_only_say_requires(self):
        for key in ("UberTristDesc", "ubaDesc"):
            self.assertIn("Recommended level 80", self.tables["strings"][key])
        misc = {r["code"]: r for r in self.tables["misc"]}
        self.assertEqual([misc[c]["useable"] for c in ("ubtm", "uba", "rtma", "dcma", "luca")], ["0", "0", "1", "1", "1"])

    def test_catches_a_changed_mirror_row(self):
        t = self.changed("cubemain", lambda r: r["input 2"].strip('"') == "llmr", **{"b mod 2": ""})
        with self.assertRaisesRegex(AssertionError, "Lilith's Mirror"):
            mismatches(t, self.tables["strings"])

    def test_catches_a_changed_socket_count(self):
        t = self.changed("cubemain", lambda r: r["input 2"].strip('"').startswith("lpp"), **{"mod 1 max": "3"})
        self.assertEqual(mismatches(t, self.tables["strings"]), ["lppDesc"])

    def test_orb_lines_leave_the_older_lines_as_they_were(self):
        self.assertEqual(stored(["Not for Normal maps"], WHITE), "ÿc5Not for Normal mapsÿc0")
        self.assertEqual(stored(["Sold by: Anya"], WHITE), "ÿc4Sold by:ÿc0 Anya")
        self.assertEqual(batches([50, 1, 2, 3, 40]), "1-3, 40 or 50")

    def test_catches_a_changed_vendor_column(self):
        for code, cells in (("upmp", {"AnyaMin": ""}), ("imma", {"AkaraMin": "1"})):
            t = self.changed("misc", lambda r: r["code"] == code, **cells)
            self.assertEqual(mismatches(t, self.tables["strings"]), [f"{code}Desc"], cells)
        t = self.changed("misc", lambda r: r["code"] == "irma", AnyaMin="1")
        with self.assertRaisesRegex(AssertionError, "irma: sold"):
            mismatches(t, self.tables["strings"])

    def test_catches_a_changed_infusing_batch(self):
        for code, size in (("imma", "1"), ("rera", "50")):
            t = self.changed("cubemain", lambda r: r["input 1"].strip('"') == f"{code},qty={size}", enabled="0")
            self.assertEqual(mismatches(t, self.tables["strings"]), [f"{code}Desc"], (code, size))
        t = self.changed("cubemain", lambda r: r["input 1"].strip('"') == "imra,qty=7", **{"input 3": ""})
        with self.assertRaisesRegex(AssertionError, "imra: infusing rows take"):
            mismatches(t, self.tables["strings"])

    def test_catches_a_changed_map_recipe(self):
        def first_two(row):
            return [row[f"input {n}"].strip('"').split(",") for n in (1, 2)]

        for match, cells, error in (
                (lambda r: r["description"] == "t2 map scour rare", {"op": ""}, "scou: map rows gated"),
                (lambda r: first_two(r)[0] == ["t2me", "qty=3"], {"output": "t3me,mag"}, "upmp: makes"),
                (lambda r: r["op"] == "30" and first_two(r)[1][0] == "iwss", {"enabled": "0"}, "iwss: refuses"),
                (lambda r: r["op"] == "30" and first_two(r)[1][0] == "std", {"enabled": "0"}, "std: refuses"),
                (lambda r: r["description"] == "imbued t1 map reroll rare", {"input 3": "jewg"}, "rrra: sold, or")):
            t = self.changed("cubemain", match, **cells)
            with self.assertRaisesRegex(AssertionError, error):
                mismatches(t, self.tables["strings"])

    def test_catches_a_changed_level_in_the_plugin(self):
        t = self.plugin_changed("core-events/uber_entry.cpp", "MinCharLevel = 80;", "MinCharLevel = 70;")
        self.assertEqual(sorted(mismatches(t, self.tables["strings"])), sorted(UBER_KEYS))

    def test_catches_a_removed_plugin_drop(self):
        t = self.plugin_changed("core-events/uber_drops.cpp", "Drop(game, monster, Annihilus);", "")
        with self.assertRaisesRegex(AssertionError, "uber_drops.cpp no longer says"):
            mismatches(t, self.tables["strings"])


if __name__ == "__main__":
    unittest.main()
