"""Reproduce the #911 Soul Shard lab from the committed pd2rX tables."""

import argparse
import csv
import re
import sys
from collections import defaultdict
from dataclasses import dataclass
from fractions import Fraction as F
from functools import cache
from pathlib import Path

ROOT = Path(__file__).resolve().parents[2]
EXCEL = Path("files/data/global/excel")
PLAYERS = (1, 3, 5, 8)
SHARD = "sfg"  # misc.txt Soul Shard (#913)
MISS = "Soul lab miss"
GATE = "Soul lab gate"
# BRODIABLO/Diablo#914: the committed rows. Gate suffix -> its approved source; plugin/common/soul_shard_drop.h GateName
# uses the same suffixes. #916's pinnacle gates are PINNACLE_GATES below.
COMMITTED_MISS = "Soul Miss"
HELL_GATES = {
    "Ordinary": "Ordinary Hell", "OrdinaryD": "Ordinary Hell Desecrated",
    "Champion": "Hell champion", "Unique": "Hell random unique", "Super": "Hell superunique",
    "Andariel": "Andariel", "AndarielD": "Desecrated Andariel",
    "Duriel": "Duriel", "DurielD": "Desecrated Duriel",
    "Mephisto": "Mephisto", "MephistoD": "Desecrated Mephisto",
    "Diablo": "Diablo", "DiabloD": "Desecrated Diablo",
    "Baal": "Baal", "BaalD": "Desecrated Baal",
}

# BRODIABLO/Diablo#915: the native map gates, T1-T4. The ordinary and completion odds follow the tier; the elite and miniboss
# odds are shared across tiers (#300).
MAP_GATES = {
    "MapT1": "Ordinary T1", "MapT2": "Ordinary T2", "MapT3": "Ordinary T3", "MapT4": "Ordinary T4",
    "MapChampion": "Map champion", "MapUnique": "Map random unique", "MapSuper": "Map superunique",
    "MapMini": "Map miniboss",
    "DoneT1": "T1 completion", "DoneT2": "T2 completion", "DoneT3": "T3 completion", "DoneT4": "T4 completion",
}
# BRODIABLO/Diablo#1295: the unique maps, T5, one step above T4 on the tier ladder (Vincent, 2026-12-18). Appended after
# #915's gates so their rows keep their place; the elite and miniboss gates above serve T5 too.
UNIQUE_MAP_GATES = {"MapT5": "Ordinary T5", "DoneT5": "T5 completion"}
TIERS = (1, 2, 3, 4, 5)

# BRODIABLO/Diablo#916: the pinnacle gates. Rates revised x5 with the rest (10% mini-Uber, 25% Uber Tristram completion, 50% each
# for Diablo Clone, Rathma and Lucion at P1).
PINNACLE_GATES = {
    "MiniUber": "Mini-Uber", "Tristram": "Uber Tristram completion", "Clone": "Diablo Clone",
    "Rathma": "Rathma", "Lucion": "Lucion",
}
COMMITTED_GATES = {**HELL_GATES, **MAP_GATES, **PINNACLE_GATES, **UNIQUE_MAP_GATES}

# Every approved P1 target in BRODIABLO/Diablo#300, in issue order. Revised on 2026-12-16 (PR BRODIABLO/pd2rX#86 review): every
# rate x5 except the Act bosses; Andariel, Duriel and Mephisto drop to a fifth of Diablo; Diablo and Baal stay.
TARGETS = {
    "Ordinary Hell": F(1, 100000), "Ordinary Hell Desecrated": F(3, 200000),
    "Ordinary T1": F(1, 50000), "Ordinary T2": F(1, 40000),
    "Ordinary T3": F(1, 32000), "Ordinary T4": F(1, 20000),
    "Hell champion": F(1, 10000), "Map champion": F(1, 5000),
    "Hell random unique": F(1, 2000), "Map random unique": F(1, 1000),
    "Hell superunique": F(1, 400), "Map superunique": F(1, 200),
    "Map miniboss": F(1, 40),
    "Andariel": F(1, 500), "Desecrated Andariel": F(3, 1000),
    "Duriel": F(1, 500), "Desecrated Duriel": F(3, 1000),
    "Mephisto": F(1, 500), "Desecrated Mephisto": F(3, 1000),
    "Diablo": F(1, 100), "Desecrated Diablo": F(3, 200),
    "Baal": F(1, 50), "Desecrated Baal": F(1, 40),
    "T1 completion": F(1, 10), "T2 completion": F(3, 20),
    "T3 completion": F(1, 5), "T4 completion": F(1, 4),
    "Mini-Uber": F(1, 10), "Uber Tristram completion": F(1, 4),
    "Diablo Clone": F(1, 2), "Rathma": F(1, 2), "Lucion": F(1, 2),
    # BRODIABLO/Diablo#1295: the unique maps (T5), T4's ordinary rate x1.25 (the T1-T3 step) and the completion +5 points
    "Ordinary T5": F(1, 16000), "T5 completion": F(3, 10),
}


@dataclass(frozen=True)
class TC:
    picks: int
    no_drop: int
    entries: tuple[tuple[str, int], ...]


def read_rows(root, name):
    with (root / EXCEL / f"{name}.txt").open(encoding="utf-8-sig", errors="surrogateescape", newline="") as source:
        return list(csv.DictReader(source, delimiter="\t", quoting=csv.QUOTE_NONE))


def load_tcs(root):
    rows = (row for row in read_rows(root, "treasureclassex") if row["Picks"])
    classes = {}
    for row in rows:
        name = row["Treasure Class"]
        if name in classes:
            raise ValueError(f"duplicate treasure class {name!r}")
        entries = tuple(
            (row[f"Item{i}"].strip('"').split(",", 1)[0], int(row[f"Prob{i}"]))
            for i in range(1, 11) if row[f"Item{i}"] and row[f"Prob{i}"]
        )
        classes[name] = TC(int(row["Picks"]), int(row["NoDrop"] or "0"), entries)
    return classes


def exponent(players, party=1, stat100=8):
    """Nearby party includes the killer; offline /players adds unpartied slots."""
    if not 1 <= party <= players <= 8:
        raise ValueError("expected 1 <= party <= players <= 8")
    return min(max(stat100, 1), party + (players - party) // 2)


def scaled_nodrop(no_drop, total, n):
    if n == 1 or not no_drop or not total:
        return no_drop
    failure = F(no_drop, no_drop + total) ** n
    return int(total * failure / (1 - failure))


def payload_factors(chance):
    """Factor the approved odds so no compiled selection total exceeds 1,000."""
    denominator = chance.denominator
    factors = []
    for divisor in (1000, 500, 250, 200, 160, 100, 80, 50, 40, 20, 10, 5, 4, 2):
        while denominator > 1000 and denominator % divisor == 0:
            factors.append(F(1, divisor))
            denominator //= divisor
    if denominator > 1000 or chance.numerator > denominator:
        raise ValueError(f"no small-weight fixture for {chance}")
    return (F(chance.numerator, denominator), *factors)


def lab_graph(target):
    """In-memory TC rows. The payload uses weighted empty outcomes at NoDrop=0."""
    classes = {MISS: TC(-1, 0, ())}
    child = SHARD
    for step, chance in reversed(list(enumerate(payload_factors(target * 2), 1))):
        name = f"Soul lab payload {step}"
        classes[name] = TC(1, 0, ((child, chance.numerator), (MISS, chance.denominator - chance.numerator)))
        child = name
    classes[GATE] = TC(1, 16, ((child, 16),))
    return classes


def committed_rows():
    """The Hell, Desecrated and native map rows #914 and #915 commit, children before parents: (name, picks, no_drop, entries)."""
    rows = [(COMMITTED_MISS, -1, 0, ())]
    for key, source in COMMITTED_GATES.items():
        factors = payload_factors(TARGETS[source] * 2)
        if factors == (F(1),):  # a 50% target: the gate's own admission is the whole roll, so it names the shard directly
            rows.append((f"Soul Gate {key}", 1, 16, ((SHARD, 16),)))
            continue
        names = [f"Soul Pay {key} {step}" for step in range(1, len(factors) + 1)]
        child = SHARD
        for step in range(len(factors), 0, -1):
            chance = factors[step - 1]
            rows.append((names[step - 1], 1, 0,
                         ((child, chance.numerator), (COMMITTED_MISS, chance.denominator - chance.numerator))))
            child = names[step - 1]
        rows.append((f"Soul Gate {key}", 1, 16, ((child, 16),)))
    return rows


def committed_lines(header):
    """Each committed row as a table line (no line ending), columns in `header` order."""
    lines = []
    for name, picks, no_drop, entries in committed_rows():
        cells = dict.fromkeys(header, "")
        cells.update({"Treasure Class": name, "Picks": str(picks), "NoDrop": str(no_drop), "*eol": "0"})
        for i, (item, weight) in enumerate(entries, 1):
            cells[f"Item{i}"], cells[f"Prob{i}"] = item, str(weight)
        lines.append("\t".join(cells[column] for column in header))
    return lines


@dataclass(frozen=True)
class Drop:
    old_items: int = 0
    shards: int = 0

    def __add__(self, other):
        return Drop(self.old_items + other.old_items, self.shards + other.shards)


def distribution(classes, root, n, cap=6):
    """Exact count PMF; opaque leaves are successful item picks, including generated TCs.

    Models table picks and successful placement only. Item quality, entry/row
    conditions, unavailable bases and physical placement are outside this PMF.
    """
    miss = {Drop(): F(1)}

    @cache
    def visit(name, remaining):
        if not remaining:
            return miss
        if name not in classes:
            return {Drop(shards=1) if name == SHARD else Drop(old_items=1): F(1)}
        tc = classes[name]
        if not tc.entries:
            return miss

        if tc.picks < 0:
            ordered = [((entry, F(1)),) for entry, count in tc.entries for _ in range(count)]
            picks = ordered[:abs(tc.picks)]
        else:
            total = sum(weight for _, weight in tc.entries)
            nd = scaled_nodrop(tc.no_drop, total, n)
            outcomes = tuple((item, F(weight, total + nd)) for item, weight in tc.entries if weight)
            picks = [(*outcomes, (None, F(nd, total + nd)))] * tc.picks

        states = miss
        for pick in picks:
            result = defaultdict(F)
            for previous, earlier in states.items():
                space = remaining - previous.old_items - previous.shards
                for item, weight in pick:
                    if weight:
                        for added, probability in (visit(item, space) if item else miss).items():
                            result[previous + added] += earlier * weight * probability
            states = result
        return states

    return dict(visit(root, cap))


def shard_probability(outcomes):
    return sum((p for drop, p in outcomes.items() if drop.shards), F(0))


def fmt(probability):
    return f"{float(probability * 100):.10g}%"


def report_rates(stat100, nearby_party):
    print("| Source | P1 | P3 | P5 | P8 |")
    print("| --- | ---: | ---: | ---: | ---: |")
    for source, target in TARGETS.items():
        classes = lab_graph(target)
        rates = [shard_probability(distribution(classes, GATE, exponent(p, p if nearby_party else 1, stat100), cap=1))
                 for p in PLAYERS]
        if rates[0] != target:
            raise ValueError(f"{source}: calculated {rates[0]}, expected {target}")
        print(f"| {source} | " + " | ".join(map(fmt, rates)) + " |")


def report_weights():
    print("Every gate: Picks 1, NoDrop 16, first payload weight 16. Empty outcome: Picks -1, no entries.")
    for source, target in TARGETS.items():
        payloads = ", then ".join(f"{chance.numerator} success / {chance.denominator - chance.numerator} miss"
                                  for chance in payload_factors(target * 2))
        print(f"{source}: {payloads}")


def report_sources(root, classes):
    monsters = {row["Id"]: row for row in read_rows(root, "monstats")}
    suffixes = ("", "Champ", "Unique", "Quest", "Desecrated", "DesecratedChamp", "DesecratedUnique", "Herald")
    fields = [f"TreasureClass{suffix}(H)" for suffix in suffixes]
    print("Hell monstats TC columns (base | champion | unique | quest | desecrated | desecrated champion | "
          "desecrated unique | herald)")
    for name in ("zombie1", "zombieSiege", "quillrat1", "wraith1", "andariel", "duriel", "mephisto", "diablo", "baalcrab",
                 "andarielMap", "durielMap", "mephistoMap", "diabloMap", "baalcrabMap", "griswoldmap", "baalminionboss",
                 "fingermageboss", "siegebeastMapBoss", "KanemithBoss", "ZharMiniBossBigHead", "WarlordMiniBossShaman",
                 "uberandariel", "uberduriel", "uberizual", "ubermephisto", "uberdiablo", "uberbaal", "diabloclone",
                 "uberdiablonew", "rathmaBone", "rathmaPoison", "rathmaBoneClone", "rathmaPoisonClone", "Lucion"):
        print(f"{name}: " + " | ".join(monsters[name][field] or "-" for field in fields))

    print("Superunique row examples (Hell | Hell Desecrated)")
    for row in read_rows(root, "superuniques"):
        if row["Superunique"] in {"The Countess", "Griswold", "The Cow King"}:
            print(f"{row['Superunique']}: {row['TC(H)'] or '-'} | {row['TC(H) Desecrated'] or '-'}")

    print("Native map entry tiers and levels (shared mob examples follow)")
    misc = read_rows(root, "misc")
    print(f"Soul item row {SHARD}: {'present' if any(row['code'] == SHARD for row in misc) else 'absent'}")
    maps = [row for row in misc if re.fullmatch(r"m\d\d", row["code"])]
    levels = {row["Id"]: row for row in read_rows(root, "levels")}
    mob_maps = defaultdict(set)
    for row in maps:
        level = levels[row["len"]]
        print(f"{row['code']} {row['type']} {level['Id']} {level['Name']}")
        for i in range(1, 26):
            if level[f"nmon{i}"]:
                mob_maps[level[f"nmon{i}"]].add((row["type"], row["code"]))
    for name, locations in sorted(mob_maps.items()):
        if len({tier for tier, _ in locations}) > 1:
            print(f"{name}: " + ", ".join(f"{code} {tier}" for tier, code in sorted(locations)))
    mismatches = []
    for name, locations in sorted(mob_maps.items()):
        tc = monsters[name]["TreasureClass(H)"]
        tc_tier = re.fullmatch(r"Map \w+ t([1-3])", tc)
        if tc_tier:
            mismatches.extend(f"{code} {tier}: {name} uses {tc}" for tier, code in sorted(locations)
                              if tier[1] != tc_tier[1])
    print(f"{len(mismatches)} map entry-pool references use a TC with a different tier suffix. Examples:")
    for example in mismatches[:10]:
        print(example)

    print("Existing table examples (picks, NoDrop, weighted branches)")
    for name in ("Act 1 (H) H2H A", "Act 5 (H) H2H C", "Map H2H t3",
                 "Map Swarm t3", "Act 1 (H) Champ A", "Map Champ t3", "Act 1 (H) Unique A", "Map Unique t3",
                 "Countess (H)", "Map Boss T3", "Map Miniboss t3", "Andariel (H)", "Andarielq (H) Desecrated A",
                 "Duriel (H)", "Duriel (H) - Base", "Mephisto (H)", "Diablo (H)", "Baal (H)", "Baal (H) Desecrated",
                 "T4MidMapBoss", "T4FinalMapBoss", "UberAncients", "Uber Izual", "Uber Andariel", "Uber Duriel"):
        print(f"{name}: {classes[name]}")


# BRODIABLO/Diablo#915 and #1295: the kills of one T1-T5 map clear. The engine fills a region from MonDen, the pack counts and the level's
# shape, so the lab takes the population as input instead of inferring it from levels.txt: a clear of `kills` ordinary
# monsters, `champions` champions, `uniques` random uniques, `supers` superuniques and, in T4, the entrance miniboss. A unique
# map (T5) has 0-3 minibosses by map; the clear counts none, so its figure is the floor.
CLEAR_DEFAULTS = {"kills": 600, "champions": 25, "uniques": 12, "supers": 1}


def clear_rate(rows, gate, players, nearby_party, stat100):
    return shard_probability(distribution(rows, gate, exponent(players, players if nearby_party else 1, stat100), cap=1))


def expected_shards_per_clear(rows, tier, players, nearby_party, stat100, population):
    """Expected shards of one clear of `tier`: every kill's category once, plus the completion roll (the final boss kill rolls
    the completion instead of its own category, so it takes one ordinary kill off the count)."""
    def rate(gate):
        return clear_rate(rows, f"Soul Gate {gate}", players, nearby_party, stat100)
    kills = population["kills"] - 1
    miniboss = 1 if tier == 4 else 0
    return (kills * rate(f"MapT{tier}") + population["champions"] * rate("MapChampion") +
            population["uniques"] * rate("MapUnique") + population["supers"] * rate("MapSuper") +
            miniboss * rate("MapMini") + rate(f"DoneT{tier}"))


def report_clears(root, stat100, nearby_party, population):
    rows = load_tcs(root)
    print(f"One clear: {population['kills']} kills, {population['champions']} champions, {population['uniques']} random "
          f"uniques, {population['supers']} superuniques, one completion (T4 adds its entrance miniboss)")
    print("| Tier | P1 | P3 | P5 | P8 | of which completion at P1 |")
    print("| --- | ---: | ---: | ---: | ---: | ---: |")
    for tier in TIERS:
        values = [expected_shards_per_clear(rows, tier, p, nearby_party, stat100, population) for p in PLAYERS]
        done = clear_rate(rows, f"Soul Gate DoneT{tier}", 1, nearby_party, stat100)
        print(f"| T{tier} | " + " | ".join(f"{float(v):.5f}" for v in values) + f" | {float(done):.5f} |")


def report_impact(classes, stat100, nearby_party):
    print("root / P setting | old expected | old P(cap=6) | old expected if shard consumes a slot with 100% success")
    for root in ("Act 1 (H) H2H A", "Map H2H t3", "Map Swarm t3", "Act 1 (H) Champ A", "Map Unique t3",
                 "Countess (H)", "Map Boss T3", "Andariel (H)", "Duriel (H)", "Mephisto (H)", "Diablo (H)",
                 "Baal (H)", "Baal (H) Desecrated", "UberAncients", "Uber Izual"):
        for p in PLAYERS:
            n = exponent(p, p if nearby_party else 1, stat100)
            full = distribution(classes, root, n)
            five = distribution(classes, root, n, cap=5)
            old = sum(drop.old_items * w for drop, w in full.items())
            occupied = sum(drop.old_items * w for drop, w in five.items())
            print(f"{root} / P{p} | {float(old):.8f} | {fmt(full.get(Drop(old_items=6), F(0)))} | {float(occupied):.8f}")


def main():
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument("section", choices=("rates", "weights", "sources", "impact", "tables", "clears"))
    parser.add_argument("--root", type=Path, default=ROOT, help="pd2rX checkout")
    parser.add_argument("--stat100", type=int, default=8, help="NoDrop exponent cap")
    parser.add_argument("--nearby-party", action="store_true", help="all players are nearby party members")
    for name, value in CLEAR_DEFAULTS.items():
        parser.add_argument(f"--{name}", type=int, default=value, help="clears: monsters of this kind in one map clear")
    args = parser.parse_args()
    if args.section == "tables":
        header = list(read_rows(args.root, "treasureclassex")[0])
        sys.stdout.buffer.write("".join(line + "\r\n" for line in committed_lines(header)).encode("utf-8"))
    elif args.section == "clears":
        report_clears(args.root, args.stat100, args.nearby_party, {name: getattr(args, name) for name in CLEAR_DEFAULTS})
    elif args.section == "rates":
        report_rates(args.stat100, args.nearby_party)
    elif args.section == "weights":
        report_weights()
    else:
        classes = load_tcs(args.root)
        if args.section == "sources":
            report_sources(args.root, classes)
        else:
            report_impact(classes, args.stat100, args.nearby_party)


if __name__ == "__main__":
    main()
