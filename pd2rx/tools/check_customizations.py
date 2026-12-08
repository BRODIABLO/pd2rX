"""Check pd2rX's customization register against the working tree and PD2R's release tags.

Usage:
    python pd2rx/tools/check_customizations.py                 # check the working tree
    python pd2rx/tools/check_customizations.py --sync v0.5.1-alpha
        # also flag registered rows and files PD2R changed between the register's `upstream` tag and the new tag

Exit codes: 0 = clean, 1 = FAIL (a customization was lost, or a numbered row / string ID was added),
2 = NEED (only upstream-touched customizations: the merge may be clean, but a person must review them).
"""

from __future__ import annotations

import argparse
import json
import subprocess
import sys
import tomllib
from dataclasses import dataclass, field
from pathlib import Path

REPO = Path(__file__).resolve().parents[2]
REGISTER = REPO / "pd2rx" / "customizations.toml"
EXCEL = "files/data/global/excel"
STRINGS = "files/data/local/lng/strings"

# Tables whose row position is the id a save or the engine reads (PD2R ADR 0003). pd2rX adds no rows here (#839).
NUMBERED_TABLES = (
    "itemstatcost", "skills", "states", "missiles", "uniqueitems", "setitems", "runes",
    "magicprefix", "magicsuffix", "rareprefix", "raresuffix", "automagic", "itemtypes",
    "levels", "lvlprest", "lvlwarp", "objects", "objgroup",
)


@dataclass
class Report:
    fails: list[str] = field(default_factory=list)
    needs: list[str] = field(default_factory=list)

    @property
    def code(self) -> int:
        return 1 if self.fails else 2 if self.needs else 0


def git_show(repo: Path, ref: str, path: str) -> bytes | None:
    result = subprocess.run(["git", "-C", str(repo), "show", f"{ref}:{path}"], capture_output=True)
    return result.stdout if result.returncode == 0 else None


def parse_table(raw: bytes) -> tuple[list[str], list[list[str]]]:
    lines = raw.decode("latin-1").replace("\r\n", "\n").split("\n")
    if lines and lines[-1] == "":
        lines.pop()
    header = lines[0].split("\t")
    return header, [line.split("\t") for line in lines[1:]]


def find_rows(raw: bytes, key: dict[str, str]) -> list[dict[str, str]]:
    header, rows = parse_table(raw)
    named = [dict(zip(header, row)) for row in rows]
    return [row for row in named if all(row.get(col) == val for col, val in key.items())]


def string_ids(repo: Path, ref: str | None) -> set[int]:
    """Every string id in the strings JSON files, in the working tree (ref None) or at a git ref."""
    ids: set[int] = set()
    if ref is None:
        files = [(p.name, p.read_bytes()) for p in sorted((repo / STRINGS).glob("*.json"))]
    else:
        listing = subprocess.run(["git", "-C", str(repo), "ls-tree", "--name-only", f"{ref}:{STRINGS}"],
                                 capture_output=True, text=True, check=True).stdout.split()
        files = [(n, git_show(repo, ref, f"{STRINGS}/{n}") or b"[]") for n in listing if n.endswith(".json")]
    for _, raw in files:
        for entry in json.loads(raw.decode("utf-8-sig")):
            if isinstance(entry, dict) and isinstance(entry.get("id"), int):
                ids.add(entry["id"])
    return ids


def check_entry(repo: Path, entry: dict, report: Report, base: str | None, new: str | None) -> None:
    name, path = entry["id"], entry["file"]
    current = (repo / path).read_bytes() if (repo / path).is_file() else None
    if current is None:
        report.fails.append(f"{name}: {path} is missing")
        return

    if entry["kind"] == "row":
        rows = find_rows(current, entry["key"])
        if len(rows) != 1:
            report.fails.append(f"{name}: {len(rows)} rows match {entry['key']} in {path} (expected 1)")
        else:
            for col, want in entry["cells"].items():
                if rows[0].get(col) != want:
                    report.fails.append(f"{name}: {path} {entry['key']} {col} = {rows[0].get(col)!r}, register says {want!r}")
    elif entry["kind"] == "file":
        text = current.decode("utf-8", errors="replace")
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
        if entry["kind"] == "row":
            old_rows = find_rows(old_raw, entry["key"]) if old_raw else []
            new_rows = find_rows(new_raw, entry["key"]) if new_raw else []
            if old_rows != new_rows:
                report.needs.append(f"{name}: PD2R changed {path} {entry['key']} between {base} and {new}")
        elif old_raw != new_raw:
            report.needs.append(f"{name}: PD2R changed {path} between {base} and {new}")


def check_no_new_ids(repo: Path, upstream: str, report: Report) -> None:
    for table in NUMBERED_TABLES:
        path = f"{EXCEL}/{table}.txt"
        theirs = git_show(repo, upstream, path)
        ours = (repo / path).read_bytes() if (repo / path).is_file() else None
        if theirs is None or ours is None:
            continue
        n_theirs, n_ours = len(parse_table(theirs)[1]), len(parse_table(ours)[1])
        if n_ours != n_theirs:
            report.fails.append(f"{path}: {n_ours} rows, PD2R {upstream} has {n_theirs}; pd2rX adds or removes no numbered rows (#839)")
    added = string_ids(repo, None) - string_ids(repo, upstream)
    if added:
        report.fails.append(f"strings: {len(added)} string ids not in PD2R {upstream}, e.g. {sorted(added)[:5]}; pd2rX adds no string ids (#839)")


def run(repo: Path, register: Path, sync_to: str | None) -> Report:
    data = tomllib.loads(register.read_text(encoding="utf-8"))
    upstream = data["upstream"]
    report = Report()
    for entry in data.get("change", []):
        check_entry(repo, entry, report, upstream if sync_to else None, sync_to)
    check_no_new_ids(repo, sync_to or upstream, report)
    return report


def main(argv: list[str] | None = None) -> int:
    parser = argparse.ArgumentParser(description=__doc__, formatter_class=argparse.RawDescriptionHelpFormatter)
    parser.add_argument("--sync", metavar="TAG", help="PD2R release tag being merged in")
    parser.add_argument("--register", type=Path, default=REGISTER)
    parser.add_argument("--repo", type=Path, default=REPO)
    args = parser.parse_args(argv)
    report = run(args.repo, args.register, args.sync)
    for line in report.fails:
        print(f"FAIL {line}")
    for line in report.needs:
        print(f"NEED {line}")
    if report.code == 0:
        print("OK: every customization is in place and no numbered rows or string ids were added")
    return report.code


if __name__ == "__main__":
    sys.exit(main())
