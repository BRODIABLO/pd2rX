"""Stable custom identities: pd2rX's fixed-start allocation beside PD2R's append-only IDs (BRODIABLO/Diablo#912).

A saved item stores a row's position (a skill, stat, unique or monster ID) or a string ID. PD2R only appends, so a
pd2rX record appended after PD2R's last row would be pushed down by PD2R's next append and every save holding the
old ID would then point at another record. The scheme (decided under #839 and #912, 2026-12-11; opened to every numbered table 2026-12-18):

- `pd2rx/identities.toml` pins each custom record: namespace, key (first column, or the string Key) and ID.
- In every numbered table (`ID_COLUMNS`), `base` is PD2R's row count when the namespace was first pinned and
  `reserve` (16) generated filler rows follow it. The first custom ID is `base + reserve`. A filler is blank but for
  its name, its ID and the fixed cells in `FILLER_CELLS` (a monstats filler's own BaseId and its MonStatsEx link).
  An upstream append replaces the first filler; every later ID stays put.
- Custom strings take IDs from `string_start` (60000). A string entry with no `file` lives in its own file,
  `pd2rx-custom.json`, which PD2R never touches. D2R does not load that file, so a string entry may name a PD2R
  strings file in `file`: its record then sits after PD2R's last record in that file, the pinned records in ID
  order (Vincent's exception for pinned IDs, BRODIABLO/Diablo#913). IDs and Keys are checked against PD2R's records.
- A changed upstream prefix, a misplaced key, an inexact filler, a name, ID or Key collision or an exhausted reserve
  is refused. Nothing here ever renumbers a pinned record: the check fails and the sync holds the PR for a person.

The first entries are the Beacon of Hope's (BRODIABLO/Diablo#913). New rows and string IDs are allowed through this manifest only (Vincent, 2026-12-18; #839 forbade them).
"""

from __future__ import annotations

import tomllib
from dataclasses import dataclass, field
from pathlib import Path

EXCEL = "files/data/global/excel"
STRINGS = "files/data/local/lng/strings"
CUSTOM_STRINGS = f"{STRINGS}/pd2rx-custom.json"
MANIFEST = Path(__file__).resolve().parents[1] / "identities.toml"
# Every table whose row position is the ID a save or the engine reads (PD2R ADR 0003) -> its explicit ID column,
# filled in each filler row (None: the table has none). Any of them can pin custom rows (Vincent, 2026-12-18).
ID_COLUMNS = {
    "skills": "*Id", "itemstatcost": "*ID", "uniqueitems": "*ID", "monstats": "*hcIdx",
    "states": "*ID", "missiles": "*ID", "setitems": "*ID", "objects": "*ID", "objgroup": "*ID",
    "levels": "Id", "lvlwarp": "Id", "lvlprest": "Def",
    "runes": None, "magicprefix": None, "magicsuffix": None, "rareprefix": None, "raresuffix": None,
    "automagic": None, "itemtypes": None, "pettype": None,
}
FILLER = "pd2rx_filler_"
# Namespace -> the fixed cells a filler row carries besides its name and ID; `OWN_NAME` stands for the filler's own
# name. The modkit validator refuses a monstats row with a blank MonStatsEx, so a monstats filler links to one
# existing, harmless monstats2 row (BRODIABLO/Diablo#917, decision 7722790553). The D2RLoader 1.4.1 table loader
# refuses a blank BaseId ("Use the monster's own Id for a new family"), so a monstats filler is its own family
# (decision 7723358251). The loader's other monstats rules (unique Id, NextInClass empty or existing) already hold.
# A filler is never spawned.
OWN_NAME = object()
FILLER_CELLS = {"monstats": {"BaseId": OWN_NAME, "MonStatsEx": "skeleton1"}}
RESERVE = 16
STRING_START = 60000


class Refused(ValueError):
    """The layout cannot hold; a person decides. Never resolved by renumbering."""


@dataclass
class Manifest:
    reserve: int = RESERVE
    string_start: int = STRING_START
    base: dict[str, int] = field(default_factory=dict)
    entries: list[dict] = field(default_factory=list)

    def of(self, namespace: str) -> list[dict]:
        return sorted((e for e in self.entries if e["namespace"] == namespace), key=lambda e: e["id"])

    def start(self, namespace: str) -> int:
        if namespace not in self.base:
            raise Refused(f"{namespace}: entries are pinned but `[base]` has no {namespace} row count")
        return self.base[namespace] + self.reserve

    def tables(self) -> list[str]:
        """The namespaces laid out with fillers: those with pinned entries or a pinned `[base]` (BRODIABLO/Diablo#917
        pins the skills and monstats bases before their first entry)."""
        return [n for n in ID_COLUMNS if self.of(n) or n in self.base]

    def custom_file_strings(self) -> list[dict]:
        """String entries kept in pd2rx-custom.json (no `file`)."""
        return [e for e in self.of("strings") if "file" not in e]

    def tail(self, name: str) -> list[dict]:
        """String entries pinned at the end of the PD2R strings file `name`, in ID order."""
        return [e for e in self.of("strings") if e.get("file") == name]

    def tail_files(self) -> list[str]:
        return sorted({e["file"] for e in self.of("strings") if "file" in e})


def load(path: Path = MANIFEST) -> Manifest:
    if not path.is_file():
        return Manifest()
    data = tomllib.loads(path.read_text(encoding="utf-8"))
    manifest = Manifest(data.get("reserve", RESERVE), data.get("string_start", STRING_START),
                        dict(data.get("base", {})), list(data.get("identity", [])))
    seen = set()
    for entry in manifest.entries:
        namespace, key, ident = entry.get("namespace"), entry.get("key"), entry.get("id")
        if namespace not in (*ID_COLUMNS, "strings") or not isinstance(key, str) or not isinstance(ident, int):
            raise Refused(f"identities.toml: malformed entry {entry}")
        if "file" in entry:
            name = entry["file"]
            if (namespace != "strings" or not isinstance(name, str) or not name.endswith(".json") or "/" in name
                    or "\\" in name or name == Path(CUSTOM_STRINGS).name):
                raise Refused(f"identities.toml: `file` names a PD2R strings file, for strings only: {entry}")
        if (namespace, ident) in seen or (namespace, key.casefold()) in seen:
            raise Refused(f"identities.toml: {namespace} id {ident} or key {key!r} listed twice")
        seen.update({(namespace, ident), (namespace, key.casefold())})
    return manifest


def parse_table(raw: bytes) -> tuple[list[str], list[list[str]]]:
    lines = raw.decode("latin-1").replace("\r\n", "\n").split("\n")
    if lines and lines[-1] == "":
        lines.pop()
    if not lines:
        return [], []
    return lines[0].split("\t"), [line.split("\t") for line in lines[1:]]


def serialize(header: list[str], rows: list[list[str]]) -> bytes:
    return "".join(f"{'\t'.join(r)}\r\n" for r in [header, *rows]).encode("latin-1")


def ordinal(rows: list[list[str]]) -> list[list[str]]:
    """The rows that have an ID: `Expansion` is a separator, not a record."""
    return [r for r in rows if r[0] != "Expansion"]


def filler_row(header: list[str], namespace: str, index: int) -> list[str]:
    cells = [""] * len(header)
    cells[0] = f"{FILLER}{index}"
    if ID_COLUMNS[namespace] in header:  # None (no ID column) is never in the header
        cells[header.index(ID_COLUMNS[namespace])] = str(index)
    for column, value in FILLER_CELLS.get(namespace, {}).items():
        if column in header:
            cells[header.index(column)] = cells[0] if value is OWN_NAME else value
    return cells


def is_filler(row: list[str]) -> bool:
    return row[0].startswith(FILLER)


def check_table(namespace: str, path: str, header: list[str], upstream: list[list[str]], ours: list[list[str]],
                manifest: Manifest) -> list[str]:
    """Every way `ours` breaks the fixed-start layout against PD2R's rows `upstream` (empty list: it holds)."""
    fails: list[str] = []
    try:
        start = manifest.start(namespace)
    except Refused as error:
        return [str(error)]
    up, mine = ordinal(upstream), ordinal(ours)
    entries = manifest.of(namespace)
    if len(up) > start:
        return [f"{path}: reserve exhausted: PD2R has {len(up)} rows, custom IDs start at {start}; "
                f"a person moves the allocation (#912)"]
    for i, row in enumerate(up):
        if i >= len(mine) or mine[i][0] != row[0]:
            got = mine[i][0] if i < len(mine) else "(missing)"
            return [f"{path}: PD2R prefix changed at ID {i}: {got!r} where PD2R has {row[0]!r}"]
    for i in range(len(up), start):
        want = filler_row(header, namespace, i)
        if i >= len(mine) or mine[i] != want:
            fails.append(f"{path}: ID {i} is not the exact filler {want[0]!r}")
    wanted = list(range(start, start + len(entries)))
    if [e["id"] for e in entries] != wanted:
        fails.append(f"{path}: {namespace} custom IDs {[e['id'] for e in entries]} are not the contiguous run "
                     f"from {start}")
    for entry in entries:
        i = entry["id"]
        got = mine[i][0] if i < len(mine) else "(missing)"
        if got != entry["key"]:
            fails.append(f"{path}: {entry['key']!r} is pinned at ID {i} but the row there is {got!r}")
    if len(mine) > start + len(entries):
        fails.append(f"{path}: {len(mine) - start - len(entries)} row(s) past the last pinned ID "
                     f"{start + len(entries) - 1}; add them to identities.toml")
    taken = {r[0].casefold() for r in up} | {f"{FILLER}{i}".casefold() for i in range(len(up), start)}
    for entry in entries:
        if entry["key"].casefold() in taken:
            fails.append(f"{path}: custom name {entry['key']!r} collides with a PD2R or filler row")
    return fails


def check_strings(manifest: Manifest, upstream: list[dict], ours: list[dict], path: str = CUSTOM_STRINGS) -> list[str]:
    """`upstream`: every PD2R string record; `ours`: the records in the custom file. Every pinned string's ID and Key
    is checked against `upstream`; the custom file must hold exactly the entries that name no `file`."""
    fails: list[str] = []
    entries = {e["id"]: e for e in manifest.of("strings")}
    ids = [r.get("id") for r in ours]
    if len(set(ids)) != len(ids):
        fails.append(f"{path}: a string id appears twice")
    up_ids = {r["id"] for r in upstream if isinstance(r.get("id"), int)}
    up_keys = {r["Key"].casefold() for r in upstream if isinstance(r.get("Key"), str)}
    if up_ids and max(up_ids) >= manifest.string_start:
        fails.append(f"strings: reserve exhausted: PD2R reached id {max(up_ids)}, custom ids start at "
                     f"{manifest.string_start}")
    for entry in entries.values():
        if entry["id"] < manifest.string_start:
            fails.append(f"strings: {entry['key']!r} id {entry['id']} is below the custom start {manifest.string_start}")
        if entry["id"] in up_ids:
            fails.append(f"strings: custom id {entry['id']} collides with a PD2R string id")
        if entry["key"].casefold() in up_keys:
            fails.append(f"strings: custom Key {entry['key']!r} collides with a PD2R string Key")
    own = {e["id"]: e for e in manifest.custom_file_strings()}
    by_id = {r.get("id"): r for r in ours}
    for ident, entry in own.items():
        if ident not in by_id:
            fails.append(f"{path}: pinned string id {ident} ({entry['key']!r}) is missing")
        elif by_id[ident].get("Key") != entry["key"]:
            fails.append(f"{path}: string id {ident} has Key {by_id[ident].get('Key')!r}, pinned {entry['key']!r}")
    for ident in by_id.keys() - own.keys():
        fails.append(f"{path}: string id {ident} is not pinned to this file in identities.toml")
    return fails


def check_string_tail(manifest: Manifest, path: str, upstream: list[dict], ours: list[dict]) -> list[str]:
    """The PD2R strings file `path`: PD2R's records (`upstream`, edits in place allowed) in PD2R's order, then
    exactly the strings pinned to this file, in ID order (BRODIABLO/Diablo#913). Empty list: it holds."""
    entries = manifest.tail(Path(path).name)
    if not entries:
        return []
    up_ids = [r.get("id") for r in upstream]
    our_ids = [r.get("id") for r in ours]
    if our_ids[:len(up_ids)] != up_ids:
        return [f"{path}: PD2R's records are not first and in PD2R's order; the pinned strings go after PD2R's last "
                f"record (id {up_ids[-1] if up_ids else None})"]
    got = [(r.get("id"), r.get("Key")) for r in ours[len(up_ids):]]
    want = [(e["id"], e["key"]) for e in entries]
    if got != want:
        return [f"{path}: the records after PD2R's last are {got}; identities.toml pins {want} there, in ID order"]
    return []


def regenerate(namespace: str, old_upstream: bytes, new_upstream: bytes, ours: bytes, manifest: Manifest) -> bytes:
    """pd2rX's table after PD2R moved from `old_upstream` to `new_upstream`: PD2R's rows, pd2rX's in-place edits,
    fresh fillers, the pinned custom rows. Deterministic; raises Refused rather than renumber anything."""
    header, old = parse_table(old_upstream)
    new_header, new = parse_table(new_upstream)
    our_header, mine = parse_table(ours)
    if not header == new_header == our_header:
        raise Refused(f"{namespace}: the table's columns changed")
    start = manifest.start(namespace)
    n_new = len(ordinal(new))
    if n_new > start:
        raise Refused(f"{namespace}: reserve exhausted: PD2R has {n_new} rows, custom IDs start at {start}")
    bad = check_table(namespace, namespace, header, old, mine, manifest)
    if bad:
        raise Refused("; ".join(bad))
    cut = len(old)  # file order: PD2R's rows come first, the Expansion separator included
    prefix, custom = mine[:cut], mine[cut:]
    custom = custom[start - len(ordinal(old)):]  # drop the old fillers
    merged = []
    for i, row in enumerate(new):
        if i >= cut:
            merged.append(row)
            continue
        if row[0] != old[i][0]:
            raise Refused(f"{namespace}: PD2R changed the row order at line {i + 2}: {row[0]!r} where it had {old[i][0]!r}")
        ours_row, base = prefix[i], old[i]
        if ours_row == base or row == ours_row:
            merged.append(row)
        elif row == base:
            merged.append(ours_row)
        else:
            raise Refused(f"{namespace}: PD2R and pd2rX both changed {row[0]!r}")
    merged.extend(filler_row(header, namespace, i) for i in range(n_new, start))
    result = merged + custom
    bad = check_table(namespace, namespace, header, new, result, manifest)  # e.g. PD2R's new name equals a pinned one
    if bad:
        raise Refused("; ".join(bad))
    return serialize(header, result)
