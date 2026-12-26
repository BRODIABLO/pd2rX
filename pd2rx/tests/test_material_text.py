"""Material, rune and Worldstone Shard descriptions match the tables (BRODIABLO/Diablo#1537).

Every recipe, drop source and chance in those texts is derived here from the tables (and, for the drops the plugins
make, from their source), then compared with the strings. A changed recipe or chance fails until the text follows.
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
GREY = "ÿc5"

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

# misc.txt code -> the pinned string this change added for it
NEW = {code: f"pd2rxNote_{code}" for code in KEYS + ORGANS + ESSENCES + RUNES[:-1]}


def rows(name):
    with open(EXCEL / f"{name}.txt", encoding="utf-8", newline="") as f:
        return list(csv.DictReader(f, delimiter="\t"))


def load_strings(folder="strings"):
    out = {}
    for name in ("item-names", "item-modifiers", "item-runes", "monsters", "levels"):
        path = LNG / folder / f"{name}.json"
        out.update((r["Key"], r["enUS"]) for r in json.loads(path.read_text("utf-8-sig")))
    return out


def load():
    tables = {n: rows(n) for n in ("misc", "cubemain", "treasureclassex", "monstats", "superuniques", "levels")}
    tables["strings"] = load_strings()
    tables["uber_drops"] = (ROOT / "plugin/core-events/uber_drops.cpp").read_text("utf-8")
    tables["uber_tristram"] = (ROOT / "plugin/core-events/uber_tristram.cpp").read_text("utf-8")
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
    found = re.findall(r'\{(\d+), \{D2RL::Items::MakeItemCode\("(\w+)"\)', t["uber_drops"])
    monster = next(int(m) for m, c in found if c == code)
    row = next(r for r in t["monstats"] if r["*hcIdx"] == str(monster))
    return f"Drops from: {re.sub('ÿc.', '', t['strings'][row['NameStr']])} ({ORGAN_AREAS[monster]})"


def shard_roll(t, kinds, quality, socketed):
    """Shares of 1000 per outcome when a Worldstone Shard corrupts an item with these cube types: the first enabled
    row in table order that matches the item and the roll wins, as the cube does."""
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
    shares, done = {}, 0
    for row in matching:
        top = int(row["value"])
        if top <= done:
            continue
        mods = [row[f"mod {n}"] for n in range(1, 6)]
        outcome = "rare" if row["output"].startswith('"usetype,rar') or row["output"].startswith("usetype,rar") \
            else "sockets" if "sock" in mods else "bonus"
        shares[outcome] = shares.get(outcome, 0) + top - done
        done = top
    if done != 1000:
        raise AssertionError(f"{sorted(kinds)} {quality}: the rolls stop at {done} of 1000")
    return shares


SOCKETABLE = ({"weap"}, {"weap", "2han"}, {"weap", "misl", "bow", "2han"}, {"weap", "misl", "xbow", "2han"},
              {"armo", "helm"}, {"armo", "tors"}, {"armo", "shld"})
NEVER_SOCKETED = ({"armo", "belt"}, {"armo", "boot"}, {"armo", "glov"}, {"ring", "rin"}, {"amul"})
BETTER = ("mag", "rar", "set", "uni", "crf")


def shard_lines(t):
    labels = {"rare": "turns into a random rare", "sockets": "sockets", "bonus": "bonus"}

    def odds(items):
        seen = {tuple(sorted(shard_roll(t, k, q, s).items())) for k, q, s in items}
        if len(seen) != 1:
            raise AssertionError(f"one line, several odds: {seen}")
        shares = dict(seen.pop())
        return ", ".join(f"{shares[k] / 10:g}% {labels[k]}" for k in labels if k in shares)

    white = [(k, q, False) for k in SOCKETABLE for q in ("nor", "hiq", "low")]
    open_ = [(k, q, False) for k in SOCKETABLE for q in BETTER]
    closed = [(k, q, False) for k in NEVER_SOCKETED for q in BETTER] + [(k, q, True) for k in SOCKETABLE for q in BETTER]
    return [f"White items: {odds(white)}", f"Can gain sockets: {odds(open_)}", f"Cannot gain sockets: {odds(closed)}"]


def stored(lines):
    """D2R draws a description bottom line first, so the string holds the display lines in reverse order."""
    return "\n".join(GREY + line for line in reversed(lines))


def expected(t):
    """Display lines per string Key, top line first. `new` strings are whole texts; `added` lines follow old ones."""
    new, added = {}, {}
    keys = " + ".join(name_of(t, c) for c in KEYS)
    combine_output(t, KEYS)
    areas = [level_name(t, n) for n in (133, 134, 135)]
    for code in KEYS:
        new[code] = [f"Combine: {keys}", f"Opens: {areas[0]}, {areas[1]} or {areas[2]}", drop_line(t, code)]
    if combine_output(t, ORGANS) != "Pandemonium Finale Portal":
        raise AssertionError("the organs no longer open the finale portal")
    rewards = [name for var, name in (("Torch", "Hellfire Torch"), ("Soulstone", name_of(t, "dcho")))
               if f"Drop(game, monster, {var}," in t["uber_tristram"]]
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
    added["dcxxDesc"] = [f"Combine: all 3 souls = {name_of(t, combine_output(t, ('dcbl', 'dcho', 'dcso')))}"]
    added["lucxDesc"] = [f"Combine: all 3 marks = {name_of(t, combine_output(t, ('lucb', 'lucc', 'lucd')))}"]
    voidstone = name_of(t, combine_output(t, ("rtmv", "rtmo", "cm2f")))
    if combine_output(t, ("rtmv", "rtmo", "Hellfire Torch")) != "rtma":
        raise AssertionError("the Torch no longer makes the Voidstone")
    added["rtmxDesc"] = ["Combine: Jawbone + Splinter + Hellfire Torch or Ashes", f"Makes: {voidstone}"]
    added["cm2fDesc"] = [f"Combine: Jawbone + Splinter + Ashes = {voidstone}"]
    added["wssDesc"] = shard_lines(t)
    return new, added


def mismatches(t, strings):
    new, added = expected(t)
    wrong = []
    for code, lines in new.items():
        if strings.get(NEW[code]) != stored(lines):
            wrong.append(NEW[code])
    # added lines sit below the text the item already had, which starts the stored string
    for key, lines in added.items():
        if not strings.get(key, "").startswith(stored(lines) + "\n"):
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

    def test_legacy_copies_match(self):
        legacy, modern = load_strings("strings-legacy"), self.tables["strings"]
        for key in expected(self.tables)[1]:
            added = stored(expected(self.tables)[1][key]) + "\n"
            self.assertTrue(legacy[key].startswith(added) and modern[key].startswith(added), key)

    def test_every_described_item_points_at_its_text(self):
        misc = {r["code"]: r for r in self.tables["misc"]}
        for code, key in NEW.items():
            self.assertEqual((misc[code]["spelldesc"], misc[code]["spelldescstr"]), ("1", key), code)

    def test_runes_list_upgrades_only(self):
        new, _ = expected(self.tables)
        self.assertEqual([c for c in RUNES if c not in new], ["r33"])
        for code in RUNES[:-1]:
            self.assertRegex(self.tables["strings"][NEW[code]], r"\AÿGREYUpgrade: \dx \w+ = \w+\Z".replace("ÿGREY", GREY))

    def test_catches_a_changed_recipe(self):
        t = self.changed("cubemain", lambda r: r["input 1"].strip('"') == "r20,qty=3" and not r["input 2"],
                         **{"input 1": "r20,qty=2"})
        self.assertEqual(mismatches(t, self.tables["strings"]), [NEW["r20"]])

    def test_catches_a_changed_chance(self):
        t = self.changed("cubemain", lambda r: r["input 2"].strip('"') == "wss,qty=1" and r["value"] == "250", value="300")
        self.assertIn("wssDesc", mismatches(t, self.tables["strings"]))

    def test_catches_a_changed_drop(self):
        t = self.changed("treasureclassex", lambda r: r["Treasure Class"] == "Izual (H)",
                         **{f"Item{n}": "" for n in range(1, 11)})
        self.assertEqual(mismatches(t, self.tables["strings"]), [NEW["pk3"]])


if __name__ == "__main__":
    unittest.main()
