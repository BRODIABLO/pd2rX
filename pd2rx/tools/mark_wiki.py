"""Mark the wiki sections whose numbers a PD2R sync changed (BRODIABLO/Diablo#2069); see pd2rx/docs/wiki.md.

    python pd2rx/tools/mark_wiki.py --base REF [--upstream SHA]

REF is main before the sync's merge. upstream_sync.py runs it with HEAD^1; on a sync resolved by hand, run it with
--base origin/main and commit pd2rx/wiki/checking.json. It needs no wiki checkout. It exits 1 when the wiki does not
build.
"""

from __future__ import annotations

import argparse
import sys
import tempfile
import tomllib
from pathlib import Path

sys.path.insert(0, str(Path(__file__).resolve().parent))
from wiki import content, marks, snapshot  # noqa: E402

REPO = Path(__file__).resolve().parents[2]
CORRECTIONS = "pd2rx/wiki/corrections"


def due(repo, base, folder):
    """marks.due between the commit `base`, unpacked into `folder`, and the working tree."""
    old = snapshot.unpack(repo, base, folder)
    return marks.due(old, repo, content.load_corrections(old / CORRECTIONS), content.load_corrections(repo / CORRECTIONS))


def main(argv: list[str] | None = None) -> int:
    parser = argparse.ArgumentParser(description=__doc__, formatter_class=argparse.RawDescriptionHelpFormatter)
    parser.add_argument("--base", required=True, help="main before the sync's merge")
    parser.add_argument("--upstream", help="the merged PD2R commit (default: the register's `upstream`)")
    args = parser.parse_args(argv)
    register = REPO / "pd2rx/customizations.toml"
    upstream = args.upstream or tomllib.loads(register.read_text(encoding="utf-8"))["upstream"]
    with tempfile.TemporaryDirectory(prefix="pd2rx-marks-") as folder:
        more = due(REPO, args.base, Path(folder))
    entries = content.load_corrections(REPO / CORRECTIONS)
    present = {(page, section) for _, page, section in marks.built(REPO, entries)}
    found = marks.update(marks.load(REPO), more, entries, upstream[:12], present)
    (REPO / marks.FILE).write_text(marks.dump(found), encoding="utf-8", newline="\n")
    for where in more:
        print(f"{marks.LABEL}: {where['page']} / {where['section']}")
    print(f"{len(more)} section(s) marked by this merge, {len(found)} open mark(s) in {marks.FILE}")
    return 0


if __name__ == "__main__":
    sys.stdout.reconfigure(errors="backslashreplace")
    sys.exit(main())
