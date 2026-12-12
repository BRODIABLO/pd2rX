"""Reproduce #909's offline ID projection and extended-save check.

Custom starts are per-run projections relative to the current table and string
maxima (plus a provisional reserve), not pinned allocations. Pinning them is
the Diablo#839 decision.

The optional save check uses d2rAI-toolkit's version-6 item codec via PYTHONPATH.
All projected records are in memory. The only writes are disposable save pairs
and a JSON report on stdout. This tool does not build or install any game data.
"""

import argparse
import hashlib
import json
import random
import sys
from pathlib import Path

import identities

ROOT = Path(__file__).resolve().parents[2]
EXCEL = ROOT / "files/data/global/excel"
STRINGS = ROOT / "files/data/local/lng/strings"
TABLES = {"skills": "*Id", "itemstatcost": "*ID", "uniqueitems": "*ID", "monstats": "*hcIdx"}
NAMES = {"skills": "AmaSummonProbe", "itemstatcost": "Soul_Tracker_Probe",
         "uniqueitems": "Beacon of Hope Probe", "monstats": "amazonsoulprobe"}
RESERVE = identities.RESERVE  # the adopted 16-row layout (#912); --reserve 4 reproduces #909's probe
POINTS = 199


def project(existing, upstream, start, custom, padding):
    """Fit append-only upstream growth below an immutable custom boundary."""
    if upstream[:len(existing)] != existing:
        raise ValueError("upstream table prefix changed")
    if len(upstream) > start:
        raise ValueError("upstream reached the custom range")
    upstream_keys = {key.casefold() for key in upstream}
    custom_keys = {key.casefold() for key in custom}
    if len(custom_keys) != len(custom) or upstream_keys & custom_keys:
        raise ValueError("custom identity collision")
    gaps = [padding(i) for i in range(len(upstream), start)]
    gap_keys = {key.casefold() for key in gaps}
    if len(gap_keys) != len(gaps) or gap_keys & (upstream_keys | custom_keys):
        raise ValueError("padding identity collides with an active identity")
    return [*upstream, *gaps, *custom]


def check_strings(upstream, custom):
    for index, name in ((0, "ID"), (1, "key")):
        left = {entry[index] for entry in upstream}
        right = {entry[index] for entry in custom}
        if len(right) != len(custom) or left & right:
            raise ValueError(f"custom string {name} collision")


def strings_after_upstream(strings, custom, additions):
    """Add upstream string records after the highest ID and recheck the custom range."""
    last = max(row[0] for row in strings)
    grown = [*strings, *((last + i, f"pd2r_string_append_{i}") for i in range(1, additions + 1))]
    if max(row[0] for row in grown) >= min(row[0] for row in custom):
        raise ValueError("upstream strings reached the custom range")
    check_strings(grown, custom)
    return min(row[0] for row in custom)


def rows(table):
    return [line.split("\t") for line in (EXCEL / f"{table}.txt").read_text("latin-1").splitlines()[1:]
            if line.split("\t", 1)[0] != "Expansion"]


def simulate():
    identities = {}
    for table, name in NAMES.items():
        existing = [row[0] for row in rows(table)]
        start = len(existing) + RESERVE
        before = project(existing, existing, start, [name], lambda i: f"pd2rx_padding_{i}")
        growth = [*existing, f"pd2r_{table}_append_a", f"pd2r_{table}_append_b"]
        after = project(existing, growth, start, [name], lambda i: f"pd2rx_padding_{i}")
        identities[table] = {"existing": len(existing), "custom": before.index(name),
                             "after_upstream": after.index(name), "plain_append_after_growth": len(growth)}
    strings = []
    for path in sorted(STRINGS.glob("*.json")):
        strings.extend((row["id"], row["Key"]) for row in json.loads(path.read_text("utf-8-sig"))
                       if isinstance(row, dict) and isinstance(row.get("id"), int) and "Key" in row)
    if not strings:
        raise ValueError("no upstream string records")
    last = max(row[0] for row in strings)
    custom = [(last + RESERVE + 1, "pd2rx_soul_tracker_probe")]
    check_strings(strings, custom)
    after = strings_after_upstream(strings, custom, 2)
    identities["strings"] = {"highest_id": last, "custom": custom[0][0], "after_upstream": after}
    return identities


def verify_saves(fixtures, out, identities):
    from modkit import save_items

    # Reuse the mod's existing save-pair validator, including its sidecar link check.
    sys.path.insert(0, str(ROOT / "tools"))
    from player_identity import validate_pair

    class ProbeTables(save_items.Tables):
        def __init__(self, growth):
            self.growth = growth
            super().__init__(EXCEL)

        def rows(self, table):
            originals = super().rows(table)
            if table not in TABLES:
                return originals
            key = next(iter(originals[0]))
            id_col = TABLES[table]
            start = identities[table]["custom"]
            if len(originals) != identities[table]["existing"]:
                raise ValueError(f"record-count disagreement for {table}")
            names = [row[key] for row in originals]
            upstream = [*names, *(f"probe_upstream_{i}" for i in range(self.growth))]
            projected = project(names, upstream, start, [NAMES[table]], lambda i: f"probe_pad_{i}")
            added = [{key: name, id_col: str(i)} for i, name in enumerate(projected[len(names):start], len(names))]
            donor = {"skills": "Valkyrie", "monstats": "valkyrie",
                     "itemstatcost": "strength", "uniqueitems": "Annihilus"}[table]
            probe = dict(next(row for row in originals if row[key].casefold() == donor.casefold()))
            probe.update({key: NAMES[table], id_col: str(start)})
            if table == "skills":
                probe.update(charclass="", summon=NAMES["monstats"])
            if table == "itemstatcost":
                probe = {key: NAMES[table], id_col: str(start), "Save Bits": "11", "Save Add": "10"}
            return [*originals, *added, probe]

    def read_pair(tables, path):
        data = path.read_bytes()
        validate_pair(data, path.with_suffix(".d2rl").read_bytes())
        sections = save_items.Sections(tables, data, path)
        encoded = b"".join(save_items.encode_tree(tables, item) for item in sections.items)
        if encoded != data[sections.jm + 4:sections.items_end]:
            raise ValueError(f"{path.name}: inventory does not re-encode byte for byte")
        return sections, hashlib.sha256(data).hexdigest()

    base = save_items.Tables(EXCEL)
    before, after = ProbeTables(0), ProbeTables(2)
    existing = []
    template = None
    for path in sorted(fixtures):
        original, digest = read_pair(base, path)
        projected, _ = read_pair(before, path)
        updated, _ = read_pair(after, path)
        original_sections = original.stats, original.items, original.skills()
        for version, check in (("projected", projected), ("with upstream additions", updated)):
            if original_sections != (check.stats, check.items, check.skills()):
                raise ValueError(f"{path.name}: {version} tables changed existing character data")
        existing.append({"name": path.name, "sha256": digest, "root_items": len(original.items)})
        if original.data[0x18] == 0:
            template = path
    if template is None:
        raise ValueError("an Amazon version-6 save is required to seed the disposable check")

    # The offline carrier uses an existing base charm. The probe's item/skill
    # names and IDs are projected in memory. It is not a playable Beacon build.
    prop = before.props["oskill"]
    oskill = before.stat_ids[prop["stat1"]]
    stat = before.stat_ids[NAMES["itemstatcost"].lower()]
    skill = before.skill_id(NAMES["skills"])
    teleport = before.skill_id("Teleport")
    unique_id = identities["uniqueitems"]["custom"]
    expected = [[oskill, teleport, 1], [oskill, skill, 1], [stat, None, POINTS]]
    loadout = {"class": "Amazon", "name": "BeaconProbe", "level": 99,
               "items": [{"unique": NAMES["uniqueitems"], "at": [0, 0]}]}
    # Supply the representative serialized properties on the existing codec's
    # item-builder output. No definitions in the game's tables are mutated.
    seed = save_items.write_character(before, loadout, template, out, rng=random.Random(909))
    source, _ = read_pair(before, seed)
    item = {**source.items[0], "props": expected}
    data = bytearray(source.data[:source.jm + 4] + save_items.encode_tree(before, item) + source.data[source.items_end:])
    save_data, sidecar = save_items.saves.seal(data, seed.with_suffix(".d2rl").read_bytes())
    pair = out / "BeaconRoundtrip.d2s"
    with pair.open("xb") as file:
        file.write(save_data)
    with pair.with_suffix(".d2rl").open("xb") as file:
        file.write(sidecar)
    for bank in (before, after):
        loaded, digest = read_pair(bank, pair)
        got = loaded.items[0]
        if got["qid"] != unique_id or got["props"] != expected:
            raise ValueError(f"item did not round-trip: {got}")
        if (bank.rows("uniqueitems")[got["qid"]]["index"] != NAMES["uniqueitems"]
                or bank.stats[stat]["Stat"] != NAMES["itemstatcost"]
                or bank.skills[skill]["skill"] != NAMES["skills"]
                or bank.skills[skill]["summon"] != bank.rows("monstats")[identities["monstats"]["custom"]]["Id"]):
            raise ValueError("saved IDs resolved to another identity after simulated sync")
    return {"existing": existing, "disposable": {"sha256": hashlib.sha256(save_data).hexdigest(), "unique_id": unique_id, "props": expected},
            "declared_oskill_save_param_bits": int(base.stats[oskill]["Save Param Bits"]),
            "declared_oskill_send_param_bits": int(base.stats[oskill]["Send Param Bits"]),
            "nine_bit_alias": skill & 511}


def main():
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument("--fixture", action="append", type=Path, default=[])
    parser.add_argument("--out", type=Path)
    parser.add_argument("--reserve", type=int, default=identities.RESERVE)
    args = parser.parse_args()
    global RESERVE
    RESERVE = args.reserve
    if bool(args.fixture) != bool(args.out):
        parser.error("--fixture and --out are required together")
    report = {"identities": simulate()}
    if args.out:
        args.out.mkdir(parents=True, exist_ok=False)
        report["save_check"] = verify_saves(args.fixture, args.out, report["identities"])
    print(json.dumps(report, indent=2))


if __name__ == "__main__":
    main()
