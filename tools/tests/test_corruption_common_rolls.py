"""BRODIABLO/Diablo#2061 (pd2rX): the weakest common corruption rolls are gone, their odds shared among the common rolls
that stay. A corruption's outcome is the first enabled op 16 row on stat 414, in file order, that takes the item and
whose value is at or above the roll of 1 to 1000. This test expands those rows for every item kind and version."""
import hashlib
import unittest
from collections import Counter
from functools import cache

import data_tables

NAMED = {"Spellsteel": set(), "Pus Spiter": {"xbow"}, "The Reedeemer": set()}
WEAPONS = ("weap", "bow", "xbow", "2han", *NAMED)
ARMOR = ("tors", "helm", "shld", "boot", "glov", "belt")
SOCKETABLE = (*WEAPONS, "tors", "helm", "shld", "misl")
UNCHANGED = ("shld", "misl", "Annihilus", "t1me", "t2me", "t3me", "t4me")
KINDS = (*WEAPONS, *ARMOR, "misl", "rin", "amul", *UNCHANGED[2:])
RES = ("res-fire", "res-cold", "res-ltng", "res-pois")

# The common rolls that stay, in file order, and how many of the 1,000 rolls each has. A share that does not divide
# evenly gives one roll more to each of the first rows.
WEAPON = ("dmg%", "att", "heal-hit", "att-demon", "mag%", "mana-kill", "cast2")
TORS = ("ac%", "mag%", "balance1", *RES, "mana")
HELM = ("balance1", *RES, "mag%")
GLOV = ("mag%", "gold%", *RES)
STATS = ("str", "dex", "vit", *RES)


def spread(props, rolls):
    share, extra = divmod(rolls, len(props))
    return {p: share + (i < extra) for i, p in enumerate(props)}


def common(kind, socketed):
    """(first roll, last roll, {property: rolls}) of the kind's common results, or None: this kind did not change."""
    if kind in WEAPONS:
        lo, hi, props = (251, 625, WEAPON) if socketed else (501, 750, WEAPON)
    elif kind in ("tors", "helm"):
        lo, hi = (251, 610) if socketed else (501, 740)
        props = TORS[1:] if kind == "tors" else HELM  # body armour and helms lose enhanced defense on its own
    elif kind in ("glov", "boot", "belt", "rin", "amul"):
        lo, hi = 251, 610
        props = GLOV if kind in ("glov", "boot") else STATS
    else:
        return None
    return lo, hi, spread(props, hi - lo + 1)


def codes(kind):
    out = {kind} | NAMED.get(kind, set())
    if kind in WEAPONS:
        out.add("weap")
    if kind in ARMOR:
        out.add("armo")
    if kind == "rin":
        out.add("ring")
    return out


WHITE = ("nor", "hiq", "low")


def versions():
    for kind in KINDS:
        qualities = ("mag", "rar", "set", "uni", "crf")
        if kind in NAMED:
            qualities = ("uni",)  # the three are unique items
        elif kind not in ("rin", "amul"):  # rings and amulets are never white
            qualities = (*WHITE, *qualities)
        for quality in qualities:
            for sockets in ("nos", "sock"):
                if sockets == "nos" or kind in SOCKETABLE:
                    yield kind, quality, sockets


def input_of(row):
    spec = [t.replace(" cwss", "").replace(" wss", "") for t in row["input 1"].strip('"').split(",")]
    return spec[0], {t for t in spec[1:] if t != "qty=1"}


def result(row):
    mods = tuple((row[f"mod {n}"], row[f"mod {n} param"], row[f"mod {n} min"], row[f"mod {n} max"]) for n in range(1, 6)
                 if row[f"mod {n}"] not in ("", "corrupt", "corruptnum", "dye"))
    return row["output"], mods


@cache
def expanded():
    """{(kind, quality, sockets): [result of roll 1, ... of roll 1000]} for every version a row takes."""
    rows = [(*input_of(r), int(r["value"]), result(r)) for r in data_tables.rows("cubemain")
            if r["enabled"] == "1" and r["op"] == "16" and r["param"] == "414"]
    out = {}
    for kind, quality, sockets in versions():
        mine = [(value, res) for head, flags, value, res in rows if head in codes(kind) and flags <= {quality, sockets}]
        if mine:
            out[kind, quality, sockets] = [next((res for value, res in mine if value >= roll), None) for roll in range(1, 1001)]
    return out


def digest(kind):
    """The kind's rolls outside the common range (all of them for a kind that did not change), every version."""
    h = hashlib.sha256()
    for (k, quality, sockets), table in sorted(expanded().items()):
        if k != kind:
            continue
        band = common(kind, sockets == "sock") if quality not in WHITE else None
        rolls = [(n, res) for n, res in enumerate(table, 1) if band is None or not band[0] <= n <= band[1]]
        h.update(repr((quality, sockets, rolls)).encode())
    return h.hexdigest()[:16]


# digest() of the table before #2061 (pd2rX 14d60219e): brick, socket, middle and top results, and the unchanged kinds;
# maps (t2me to t4me) as PD2R#4096 left their speed penalty
BEFORE = {
    "weap": "f7d5cf762f38ae15", "bow": "b2267acf81e2125a", "xbow": "b2267acf81e2125a", "2han": "b2267acf81e2125a",
    "Spellsteel": "842f4a73582e5428", "Pus Spiter": "a3d501d32a4f7f28", "The Reedeemer": "842f4a73582e5428", "tors": "94e0419cb551e80b",
    "helm": "f6c54ac22b3167c9", "shld": "3d4718c649da153b", "boot": "0c12d5bd467781a3", "glov": "aec5d7bde53a6ba1",
    "belt": "96eedad1e4099d71", "misl": "b6559817b0bafb01", "rin": "cd4825ee7735cd9d", "amul": "41b2cd88ed1ab6cc",
    "Annihilus": "e9ba722cf87c655c", "t1me": "5e4b44bef6cae297", "t2me": "076089cbe6669bfb", "t3me": "3ee75a1f61f68d5d",
    "t4me": "a07ed33f6e52fa4b",
}


class CorruptionCommonRolls(unittest.TestCase):
    def setUp(self):
        data_tables.need(self)

    def test_common_odds_of_every_kind_and_version(self):
        checked = Counter()
        for (kind, quality, sockets), table in expanded().items():
            band = common(kind, sockets == "sock")
            if band is None or quality in WHITE:  # a white item has no common results
                continue
            lo, hi, odds = band
            got = Counter()
            for res in table[lo - 1:hi]:
                output, mods = res
                got[mods[0][0] if output == "useitem" else output] += 1
            with self.subTest(kind=kind, quality=quality, sockets=sockets):
                self.assertEqual(dict(got), odds)
            checked[kind] += 1
        self.assertEqual(set(checked), {*WEAPONS, "tors", "helm", "glov", "boot", "belt", "rin", "amul"})

    def test_named_weapons_roll_like_every_weapon(self):
        for kind in NAMED:
            for sockets in ("nos", "sock"):
                with self.subTest(kind=kind, sockets=sockets):
                    self.assertEqual(expanded()[kind, "uni", sockets], expanded()["weap", "uni", sockets]
                                     if sockets == "sock" or kind != "Pus Spiter" else expanded()["xbow", "uni", sockets])

    def test_everything_else_is_unchanged(self):
        for kind in KINDS:
            with self.subTest(kind=kind):
                self.assertEqual(digest(kind), BEFORE[kind])


if __name__ == "__main__":
    unittest.main()
