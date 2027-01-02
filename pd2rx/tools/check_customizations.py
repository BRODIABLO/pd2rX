"""Check pd2rX's customization register against the working tree and PD2R (its `upstream` commit).

Usage:
    python pd2rx/tools/check_customizations.py                 # check the working tree
    python pd2rx/tools/check_customizations.py --sync v0.5.1-alpha
        # also flag registered rows and files PD2R changed between the register's `upstream` tag and the new tag

Every run also diffs the tree against the PD2R tag (`upstream`, or the --sync tag) and fails any changed table row,
string or file outside pd2rx/ that no [[change]] entry covers (BRODIABLO/Diablo#847).

A full run takes minutes, so it prints its progress to stderr; stdout holds only the results (#1349).

Pinned itemstatcost rows also WARN (exit code unchanged) when ItemStatCostRows or a descpriority would fail PD2R's tests (#995).

Exit codes: 0 = clean, 1 = FAIL (a customization was lost or unregistered, or a numbered row / string ID was added),
2 = NEED (only upstream-touched customizations: the merge may be clean, but a person must review them).
"""

from __future__ import annotations

import argparse
import json
import re
import subprocess
import sys
import time
import tomllib
from collections.abc import Callable
from dataclasses import dataclass, field
from pathlib import Path

import git_blobs
import identities
from identities import parse_table

REPO = Path(__file__).resolve().parents[2]
REGISTER = REPO / "pd2rx" / "customizations.toml"
EXCEL = "files/data/global/excel"
STRINGS = "files/data/local/lng/strings"
OWN = "pd2rx/"
# Pristine copies of vanilla D2R strings files that PD2R does not ship. When pd2rX ships one (to restyle a vanilla
# string), its copy here is the baseline instead of PD2R's: its ids are vanilla's, already loaded by every game, so they
# are not new ids (BRODIABLO/Diablo#839 exception, approved by Vincent 2026-12-18). Changes to it still need entries.
VANILLA_STRINGS = "pd2rx/vanilla/strings"
HOW ="add a [[change]] entry in a new file pd2rx/customizations/<topic>.toml (see pd2rx/README.md)"

# Tables whose row position is the id a save or the engine reads (PD2R ADR 0003). New rows go through identities.toml.
NUMBERED_TABLES = tuple(identities.ID_COLUMNS)
Progress = Callable[[str], None]
RULE = "every changed PD2R file needs a [[change]] entry (pd2rx/README.md); a full run takes minutes"


def quiet(message: str) -> None:
    pass


@dataclass
class Report:
    fails: list[str] = field(default_factory=list)
    needs: list[str] = field(default_factory=list)
    warnings: list[str] = field(default_factory=list)  # printed, never change the exit code

    @property
    def code(self) -> int:
        return 1 if self.fails else 2 if self.needs else 0


# What run() read from Git once, empty outside a run: PD2R's files, {(repo, ref, path): bytes or None}, and the names of
# its strings files, {(repo, ref): names}. One `git show` a table took most of a run (BRODIABLO/Diablo#2148).
_ahead: dict[tuple[Path, str, str], bytes | None] = {}
_ahead_names: dict[tuple[Path, str], list[str]] = {}


def read_ahead(repo: Path, ref: str, paths: list[str]) -> None:
    missing = [path for path in paths if (repo, ref, path) not in _ahead]
    for path, raw in git_blobs.read(repo, ref, missing, subprocess.run).items():
        _ahead[repo, ref, path] = raw


def git_show(repo: Path, ref: str, path: str) -> bytes | None:
    if (repo, ref, path) in _ahead:
        return _ahead[repo, ref, path]
    result = subprocess.run(["git", "-C", str(repo), "show", f"{ref}:{path}"], capture_output=True)
    return result.stdout if result.returncode == 0 else None


def named_rows(raw: bytes) -> list[dict[str, str]]:
    header, rows = parse_table(raw)
    return [dict(zip(header, row)) for row in rows]


def find_rows(raw: bytes, key: dict[str, str]) -> list[dict[str, str]]:
    return [row for row in named_rows(raw) if matches(row, key)]


def parse_strings(raw: bytes) -> list[dict]:
    return [e for e in json.loads(raw.decode("utf-8-sig")) if isinstance(e, dict)]


def matches(record: dict, key: dict) -> bool:
    return all(record.get(col) == val for col, val in key.items())


def candidates(parsed: dict, which: tuple, key: dict) -> list[dict]:
    """The records of parsed[which] whose first key column has the key's value: thousands of entries look up one record
    each in files of thousands."""
    column = next(iter(key), None)
    index = parsed.get((which, column))
    if index is None:
        index = parsed[which, column] = {}
        for record in parsed[which]:
            index.setdefault(repr(record.get(column)), []).append(record)
    return index.get(repr(key[column]), []) if key else parsed[which]


def string_files(repo: Path, ref: str) -> list[str]:
    """The names of the strings JSON files at a git ref."""
    if (repo, ref) in _ahead_names:
        return _ahead_names[repo, ref]
    listing = subprocess.run(["git", "-C", str(repo), "ls-tree", "--name-only", f"{ref}:{STRINGS}"],
                             capture_output=True, text=True, check=True).stdout.split()
    return [name for name in listing if name.endswith(".json")]


def string_ids(repo: Path, ref: str | None) -> set[int]:
    """Every string id in the strings JSON files, in the working tree (ref None) or at a git ref."""
    ids: set[int] = set()
    if ref is None:
        files = [(p.name, p.read_bytes()) for p in sorted((repo / STRINGS).glob("*.json"))]
    else:
        files = [(n, git_show(repo, ref, f"{STRINGS}/{n}") or b"[]") for n in string_files(repo, ref)]
    for _, raw in files:
        for entry in json.loads(raw.decode("utf-8-sig")):
            if isinstance(entry, dict) and isinstance(entry.get("id"), int):
                ids.add(entry["id"])
    return ids


def vanilla_strings(repo: Path, ref: str, name: str) -> bytes | None:
    """The vanilla copy of strings file `name` when PD2R at `ref` ships no file of that name, else None."""
    copy = repo / VANILLA_STRINGS / name
    if not copy.is_file() or git_show(repo, ref, f"{STRINGS}/{name}") is not None:
        return None
    return copy.read_bytes()


def vanilla_string_ids(repo: Path, ref: str) -> set[int]:
    """Ids of the vanilla copies whose file pd2rX ships and PD2R at `ref` does not."""
    ids: set[int] = set()
    for copy in sorted((repo / VANILLA_STRINGS).glob("*.json")):
        if (repo / STRINGS / copy.name).is_file() and (raw := vanilla_strings(repo, ref, copy.name)) is not None:
            ids.update(e["id"] for e in parse_strings(raw) if isinstance(e.get("id"), int))
    return ids


def check_entry(repo: Path, entry: dict, report: Report, base: str | None, new: str | None,
                parsed: dict | None = None) -> None:
    """`parsed` keeps each table and strings file parsed for the entries that follow (BRODIABLO/Diablo#1862)."""
    name, path = entry["id"], entry["file"]
    # no read here: opening a file costs milliseconds on Windows, and most entries only need it to exist
    present = (repo / path).is_file()
    parsed = {} if parsed is None else parsed
    if entry.get("deleted"):  # a PD2R file pd2rX deliberately removes: only a kind = "file" entry may say so
        if entry["kind"] != "file":
            report.fails.append(f"{name}: `deleted` belongs to a kind = \"file\" entry")
        elif present:
            report.fails.append(f"{name}: {path} exists, but the register says pd2rX deletes it")
        return
    if not present:
        report.fails.append(f"{name}: {path} is missing")
        return

    if entry["kind"] in ("row", "string"):
        which = (entry["kind"], path)
        if which not in parsed:
            parsed[which] = (named_rows if entry["kind"] == "row" else parse_strings)((repo / path).read_bytes())
        rows = [e for e in candidates(parsed, which, entry["key"]) if matches(e, entry["key"])]
        if len(rows) != 1:
            report.fails.append(f"{name}: {len(rows)} rows match {entry['key']} in {path} (expected 1)")
        else:
            for col, want in entry["cells"].items():
                if rows[0].get(col) != want:
                    report.fails.append(f"{name}: {path} {entry['key']} {col} = {rows[0].get(col)!r}, register says {want!r}")
    elif entry["kind"] == "file":
        needles = entry.get("contains") or entry.get("excludes")  # most entries have neither: skip decoding sprites
        text = (repo / path).read_bytes().decode("utf-8", errors="replace") if needles else ""
        for needle in entry.get("contains", []):
            if needle not in text:
                report.fails.append(f"{name}: {path} no longer contains {needle!r}")
        for needle in entry.get("excludes", []):
            if needle in text:
                report.fails.append(f"{name}: {path} contains {needle!r}, which pd2rX replaced")
    else:
        report.fails.append(f"{name}: unknown kind {entry['kind']!r}")
        return

    if base and new:
        old_raw, new_raw = git_show(repo, base, path), git_show(repo, new, path)
        if entry["kind"] == "string":
            old_rows = [e for e in parse_strings(old_raw) if matches(e, entry["key"])] if old_raw else []
            new_rows = [e for e in parse_strings(new_raw) if matches(e, entry["key"])] if new_raw else []
            if old_rows != new_rows:
                report.needs.append(f"{name}: PD2R changed {path} {entry['key']} between {base} and {new}")
        elif entry["kind"] == "row":
            old_rows = find_rows(old_raw, entry["key"]) if old_raw else []
            new_rows = find_rows(new_raw, entry["key"]) if new_raw else []
            if old_rows != new_rows:
                report.needs.append(f"{name}: PD2R changed {path} {entry['key']} between {base} and {new}")
        elif old_raw != new_raw:
            report.needs.append(f"{name}: PD2R changed {path} between {base} and {new}")


def check_no_new_ids(repo: Path, upstream: str, report: Report, manifest: identities.Manifest) -> None:
    for table in NUMBERED_TABLES:
        path = f"{EXCEL}/{table}.txt"
        theirs = git_show(repo, upstream, path)
        ours = (repo / path).read_bytes() if (repo / path).is_file() else None
        if theirs is None or ours is None:
            continue
        if table in manifest.tables():  # pinned custom rows: the fixed-start layout is checked instead (#912)
            header, their_rows = parse_table(theirs)
            report.fails.extend(identities.check_table(table, path, header, their_rows, parse_table(ours)[1], manifest))
            continue
        n_theirs, n_ours = len(parse_table(theirs)[1]), len(parse_table(ours)[1])
        if n_ours != n_theirs:
            report.fails.append(f"{path}: {n_ours} rows, PD2R {upstream} has {n_theirs}; pin new rows in identities.toml; pd2rX removes none")
    check_custom_strings(repo, upstream, report, manifest)
    pinned = {e["id"] for e in manifest.of("strings")}
    added = string_ids(repo, None) - string_ids(repo, upstream) - pinned - vanilla_string_ids(repo, upstream)
    if added:
        report.fails.append(f"strings: {len(added)} string ids not in PD2R {upstream}, e.g. {sorted(added)[:5]}; pin new string ids in identities.toml")


ENGINE_HEADER = "plugin/common/pd2_engine.h"
CORRUPTED_PRIORITY = 255  # PD2R's test_tooltip_order: "corrupted" is the only stat at 255 or above


def check_itemstatcost_pin(repo: Path, manifest: identities.Manifest, report: Report) -> None:
    """Warn when a pinned itemstatcost row lacks its two companion changes (BRODIABLO/Diablo#995).

    PD2R's test_itemstatcost_rows ties ItemStatCostRows (plugin/common/pd2_engine.h) to the row count, and its
    test_tooltip_order keeps every descpriority below Corrupted's 255. Vincent approved the header edit for pins
    (#913); register it as `itemstatcost-rows-constant`.
    """
    pins = manifest.of("itemstatcost")
    table, header = repo / EXCEL / "itemstatcost.txt", repo / ENGINE_HEADER
    if not pins or not table.is_file():
        return
    columns, rows = parse_table(table.read_bytes())
    found = re.search(r"ItemStatCostRows\s*=\s*(\d+)", header.read_text(encoding="utf-8")) if header.is_file() else None
    if not found or int(found.group(1)) != len(rows):
        report.warnings.append(
            f"itemstatcost has {len(rows)} rows but {ENGINE_HEADER} ItemStatCostRows is "
            f"{found.group(1) if found else 'missing'}; an itemstatcost pin moves that constant (PD2R's "
            f"test_itemstatcost_rows fails otherwise): set it to {len(rows)} and register it as "
            f"`itemstatcost-rows-constant` (pd2rx/README.md, Identities)")
    if "descpriority" in columns:
        at = columns.index("descpriority")
        for pin in pins:
            for row in rows:
                value = row[at] if len(row) > at else ""
                if row[0] == pin["key"] and value.isdigit() and int(value) >= CORRUPTED_PRIORITY:
                    report.warnings.append(
                        f"itemstatcost {pin['key']}: descpriority {value} is not below Corrupted's "
                        f"{CORRUPTED_PRIORITY} (PD2R's test_tooltip_order fails otherwise)")


def custom_strings(repo: Path) -> list[dict]:
    path = repo / identities.CUSTOM_STRINGS
    return parse_strings(path.read_bytes()) if path.is_file() else []


def check_custom_strings(repo: Path, upstream: str, report: Report, manifest: identities.Manifest) -> None:
    """Pinned string ids and Keys against every PD2R string file at `upstream`; strings added to PD2R's own files still fail."""
    own = custom_strings(repo)
    if not own and not manifest.of("strings"):
        return
    records = []
    for name in string_files(repo, upstream):
        records.extend(parse_strings(git_show(repo, upstream, f"{STRINGS}/{name}") or b"[]"))
    report.fails.extend(identities.check_strings(manifest, records, own))
    for name in manifest.tail_files():  # strings pinned at the end of a PD2R file (#913)
        path = f"{STRINGS}/{name}"
        theirs, ours = git_show(repo, upstream, path), repo / path
        if theirs is None or not ours.is_file():
            report.fails.append(f"strings: identities.toml pins strings in {name}, which is not a PD2R strings file "
                                f"at {upstream} and in the tree")
            continue
        report.fails.extend(identities.check_string_tail(manifest, path, parse_strings(theirs),
                                                         parse_strings(ours.read_bytes())))
    mine = Path(identities.CUSTOM_STRINGS).name  # a registered edit may rename a PD2R string onto a pinned Key or id
    tail = {(e["file"], e["id"]) for e in manifest.of("strings") if "file" in e}  # the pinned records themselves
    tree = [e for p in sorted((repo / STRINGS).glob("*.json")) if p.name != mine
            for e in parse_strings(p.read_bytes()) if (p.name, e.get("id")) not in tail]
    for entry in manifest.of("strings"):
        for record in tree:
            if isinstance(record.get("Key"), str) and record["Key"].casefold() == entry["key"].casefold():
                report.fails.append(f"strings: custom Key {entry['key']!r} is also the Key of PD2R string id {record.get('id')} in the tree")
            if record.get("id") == entry["id"]:
                report.fails.append(f"strings: custom id {entry['id']} is also used by a record in PD2R's files in the tree")


def changed_paths(repo: Path, base: str) -> list[tuple[str, str]]:
    """(status, path) for every file the tree changes against `base`: committed, staged, unstaged or untracked."""
    def git(*args: str) -> list[str]:  # -z: raw UTF-8 paths, never quoted
        out = subprocess.run(["git", "-C", str(repo), *args, "-z"], capture_output=True, check=True).stdout
        return [field for field in out.decode("utf-8").split("\0") if field]

    diff = git("diff", "--name-status", "--no-renames", base)  # status, path, status, path...
    changed = list(zip(diff[0::2], diff[1::2]))
    changed += [("A", path) for path in git("ls-files", "--others", "--exclude-standard")]
    return [(status[0], path) for status, path in changed if not path.startswith(OWN)]


def pair_rows(rows: list[list[str]], their_rows: list[list[str]]) -> tuple[list[tuple], list[list[str]]]:
    """Pair each row with PD2R's row of the same first-column value (nth with nth), so an added or removed row does
    not shift the others. Returns ([(index, row, PD2R's row or None)] for changed or added rows, removed rows)."""
    theirs: dict[str, list[list[str]]] = {}
    for old in their_rows:
        theirs.setdefault(old[0], []).append(old)
    changed = []
    for i, row in enumerate(rows):
        candidates = theirs.get(row[0])
        old = candidates.pop(0) if candidates else None
        if row != old:
            changed.append((i, row, old))
    return changed, [old for olds in theirs.values() for old in olds]


def check_table(path: str, theirs: bytes | None, ours: bytes | None, entries: list[dict], report: Report) -> None:
    if theirs is None or ours is None:
        report.fails.append(f"{path}: table {'added' if theirs is None else 'deleted'}; pd2rX changes PD2R's tables "
                            f"row by row only (#839)")
        return
    their_header, their_rows = parse_table(theirs)
    header, rows = parse_table(ours)
    if header != their_header:
        report.fails.append(f"{path}: columns differ from PD2R's; pd2rX changes PD2R's tables row by row only (#839)")
        return
    if rows and Path(path).stem in identities.ID_COLUMNS and any(identities.is_filler(r) for r in rows):
        rows = [r for r in rows if not identities.is_filler(r)]  # generated fillers need no entry; the layout check owns them
    if Path(path).stem in NUMBERED_TABLES:  # row position is the id: every row stays where PD2R put it (#839)
        for i, (row, old) in enumerate(zip(rows, their_rows)):
            if row[0] != old[0]:
                report.fails.append(f"{path} line {i + 2}: {header[0]}={row[0]!r} where PD2R has {old[0]!r}; "
                                    f"pd2rX moves no rows in a numbered table (#839)")
    changed, removed = pair_rows(rows, their_rows)
    for old in removed:
        report.fails.append(f"{path}: PD2R's row {header[0]}={old[0]!r} removed or renamed; pd2rX removes no PD2R rows "
                            f"(see pd2rx/README.md)")
    for i, row, old in changed:
        named = dict(zip(header, row))
        where = f"{path} line {i + 2} ({header[0]}={row[0]!r})"
        covering = [e for e in entries if matches(named, e["key"])]
        if not covering:
            what = "added" if old is None else "changed"
            report.fails.append(f"{where}: {what} with no kind = \"row\" entry; {HOW}")
            continue
        if len(row) > len(header) or (old is not None and len(old) > len(header)):
            report.fails.append(f"{where}: more cells than {path} has columns")
            continue
        def cell(r: list[str], j: int) -> str:
            return r[j] if j < len(r) else ""
        # an added row's entry lists every cell it fills (the sync rebuilds it from them)
        cols = [h for j, h in enumerate(header) if (cell(row, j) != "" if old is None else cell(row, j) != cell(old, j))]
        missing = [c for c in cols if not any(c in e["cells"] or c in e["key"] for e in covering)]
        if missing:
            report.fails.append(f"{where}: columns {missing} changed but no entry lists them in `cells`; {HOW}")


def check_strings(path: str, theirs: bytes | None, ours: bytes | None, entries: list[dict], report: Report,
                  pinned: frozenset[int] = frozenset()) -> None:
    """`pinned`: ids identities.toml pins at the end of this file; check_custom_strings owns them (#913)."""
    if theirs is None or ours is None:
        report.fails.append(f"{path}: strings file {'added' if theirs is None else 'deleted'}; {HOW}")
        return
    old_records, new_records = parse_strings(theirs), parse_strings(ours)
    old_by_id = {e.get("id"): e for e in old_records}
    new_by_id = {e.get("id"): e for e in new_records}
    if len(old_by_id) != len(old_records) or len(new_by_id) != len(new_records):
        report.fails.append(f"{path}: a record has no id or a duplicate id; the check pairs strings by id")
        return
    for sid in old_by_id.keys() - new_by_id.keys():
        report.fails.append(f"{path}: PD2R's string id {sid} removed; pd2rX removes no PD2R strings (see pd2rx/README.md)")
    for sid, record in new_by_id.items():
        old = old_by_id.get(sid)
        where = f"{path} string id {sid} ({record.get('Key')!r})"
        if old is None and sid in pinned:
            continue
        if old is None:  # new to this file, even if the id exists in another strings file
            report.fails.append(f"{where}: added; pd2rX adds no strings to PD2R's files (#839)")
            continue
        if old == record:
            continue
        covering = [e for e in entries if matches(record, e["key"])]
        if not covering:
            report.fails.append(f"{where}: changed with no kind = \"string\" entry; {HOW}")
            continue
        fields = [f for f in record.keys() | old.keys() if record.get(f) != old.get(f)]
        missing = sorted(f for f in fields if not any(f in e["cells"] or f in e["key"] for e in covering))
        if missing:
            report.fails.append(f"{where}: fields {missing} changed but no entry lists them in `cells`; {HOW}")


def check_unregistered(repo: Path, entries: list[dict], base: str, report: Report,
                       manifest: identities.Manifest | None = None, progress: Progress = quiet) -> None:
    """Fail every change to a PD2R file, against the PD2R tag `base`, that no [[change]] entry covers (#847)."""
    manifest = manifest or identities.Manifest()
    changed = changed_paths(repo, base)
    read_ahead(repo, base, [path for _, path in changed if path.startswith(f"{EXCEL}/") and path.endswith(".txt")
                            or path.startswith(f"{STRINGS}/") and path.endswith(".json")])
    by_file: dict[str, list[dict]] = {}
    for entry in entries:
        by_file.setdefault(entry["file"], []).append(entry)
    for done, (status, path) in enumerate(changed, 1):
        if done % 1000 == 0 or done == len(changed):
            progress(f"changed files {done}/{len(changed)}")
        # PD2R's copy is read only for the table and strings checks below, which read_ahead covers
        current = repo / path
        file_entries = by_file.get(path, [])
        if path == identities.CUSTOM_STRINGS:  # owned by identities.toml, validated by check_custom_strings
            continue
        if path.endswith("/"):  # an untracked repository or directory git does not descend into
            report.fails.append(f"{path}: untracked repository inside the tree; remove it or ignore it")
        elif path.startswith(f"{EXCEL}/") and path.endswith(".txt") and not (
                path.startswith(f"{EXCEL}/d2rloader/") and git_show(repo, base, path) is None):
            # a table PD2R ships; a custom table of a plugin (excel/d2rloader/<plugin>/, not a game table) added by pd2rX
            # falls through to the kind = "file" entry below (BRODIABLO/Diablo#859)
            ours = current.read_bytes() if current.is_file() else None
            check_table(path, git_show(repo, base, path), ours, [e for e in file_entries if e["kind"] == "row"], report)
        elif path.startswith(f"{STRINGS}/") and path.endswith(".json"):
            pinned = frozenset(e["id"] for e in manifest.tail(Path(path).name))
            theirs, ours = git_show(repo, base, path), current.read_bytes() if current.is_file() else None
            if theirs is None:  # a vanilla file PD2R does not ship: its pristine copy is the baseline
                theirs = vanilla_strings(repo, base, Path(path).name)
            check_strings(path, theirs, ours, [e for e in file_entries if e["kind"] == "string"], report, pinned)
        elif not current.is_file() and any(e["kind"] == "file" and e.get("deleted") for e in file_entries):
            continue  # an explicit register entry marks this deletion as deliberate
        elif not current.is_file():
            report.fails.append(f"{path}: deleted; pd2rX does not delete PD2R files (see pd2rx/README.md)")
        elif not any(e["kind"] == "file" for e in file_entries):
            what = "added" if status == "A" else "changed"
            report.fails.append(f"{path}: {what} with no kind = \"file\" entry; {HOW}")


def load_register(register: Path, report: Report) -> tuple[str, list[dict]]:
    """The register's `upstream` tag and its entries: those in `register` plus every `*.toml` in the folder of the
    same name (pd2rx/customizations/), one file per change so that parallel PRs never edit the same lines."""
    data = tomllib.loads(register.read_text(encoding="utf-8"))
    entries = list(data.get("change", []))
    folder = register.with_suffix("")
    for path in sorted(folder.glob("*.toml")) if folder.is_dir() else []:
        part = tomllib.loads(path.read_text(encoding="utf-8"))
        if "upstream" in part:
            report.fails.append(f"{path.name}: `upstream` belongs in {register.name} only")
        entries.extend(part.get("change", []))
    seen: set[str] = set()
    for entry in entries:
        if entry.get("id") in seen:
            report.fails.append(f"{entry['id']}: id used by two [[change]] entries")
        seen.add(entry.get("id"))
    return data["upstream"], entries


def run(repo: Path, register: Path, sync_to: str | None, manifest_path: Path | None = None,
        progress: Progress = quiet) -> Report:
    try:
        return _run(repo, register, sync_to, manifest_path, progress)
    finally:
        _ahead.clear()  # a ref can move between two runs
        _ahead_names.clear()


def _run(repo: Path, register: Path, sync_to: str | None, manifest_path: Path | None, progress: Progress) -> Report:
    report = Report()
    try:
        manifest = identities.load(manifest_path or register.with_name("identities.toml"))
    except (identities.Refused, ValueError) as error:
        report.fails.append(str(error))
        manifest = identities.Manifest()
    upstream, entries = load_register(register, report)
    parsed: dict = {}
    for done, entry in enumerate(entries, 1):
        check_entry(repo, entry, report, upstream if sync_to else None, sync_to, parsed)
        if done % 1000 == 0 or done == len(entries):
            progress(f"register entries {done}/{len(entries)}")
    progress("new rows and string ids")
    target = sync_to or upstream
    _ahead_names[repo, target] = string_files(repo, target)
    strings = {*string_files(repo, target), *(p.name for p in (repo / VANILLA_STRINGS).glob("*.json"))}
    read_ahead(repo, target, [*(f"{EXCEL}/{table}.txt" for table in NUMBERED_TABLES),
                              *(f"{STRINGS}/{name}" for name in sorted(strings))])
    check_no_new_ids(repo, sync_to or upstream, report, manifest)
    check_itemstatcost_pin(repo, manifest, report)
    progress("listing changed files")
    check_unregistered(repo, entries, sync_to or upstream, report, manifest, progress)
    return report


def main(argv: list[str] | None = None) -> int:
    parser = argparse.ArgumentParser(description=__doc__, formatter_class=argparse.RawDescriptionHelpFormatter)
    parser.add_argument("--sync", metavar="REF", help="PD2R ref (tag or next commit) being merged in")
    parser.add_argument("--register", type=Path, default=REGISTER)
    parser.add_argument("--repo", type=Path, default=REPO)
    args = parser.parse_args(argv)
    started = time.monotonic()

    def progress(message: str) -> None:  # stderr: upstream_sync puts stdout in an issue body
        print(f"[{time.monotonic() - started:4.0f}s] {message}", file=sys.stderr, flush=True)

    progress(RULE)
    report = run(args.repo, args.register, args.sync, progress=progress)
    for line in report.fails:
        print(f"FAIL {line}")
    for line in report.needs:
        print(f"NEED {line}")
    for line in report.warnings:
        print(f"WARN {line}")
    if report.code == 0:
        print("OK: every customization is registered and in place, and every new numbered row or string id is pinned")
    return report.code


if __name__ == "__main__":
    sys.exit(main())
