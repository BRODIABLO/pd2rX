"""Fold pd2rX changelog fragments into pd2rx/pd2rXChangelog.md under `## Unreleased` (BRODIABLO/Diablo#866).

Usage:
    python pd2rx/tools/fold_changelog.py                 # fold every fragment in pd2rx/changelog.d/, then delete it
    python pd2rx/tools/fold_changelog.py --dry-run       # print the new changelog, change nothing

The fold-changelog job of pd2rx-ci runs this on every push to main. A fragment is `<diablo issue>-<slug>.md` holding an
optional `#### <Category>` heading and `- ` bullets (see pd2rx/changelog.d/README.md). Each bullet goes to the top of its
category in `## Unreleased`; a bullet without a heading goes under `Changes`. A bullet already in the section is not added
twice. A malformed fragment stops the run before anything is written or deleted.

Exit codes: 0 = done (or nothing to fold), 1 = a fragment is malformed.
"""

from __future__ import annotations

import argparse
import re
import sys
from pathlib import Path

REPO = Path(__file__).resolve().parents[2]
CHANGELOG = Path("pd2rx/pd2rXChangelog.md")
FRAGMENTS = Path("pd2rx/changelog.d")
KEPT = {"readme.md", ".gitkeep"}
DEFAULT_CATEGORY = "Changes"
UNRELEASED = "## Unreleased"
HEADER = (
    "# pd2rX changelog\n\n"
    "Player-facing changes, newest first. Entries follow PD2R unless noted. A bot folds each pull request's\n"
    "`pd2rx/changelog.d/` fragment into `## Unreleased` on merge; never edit this file by hand\n"
    "(see `pd2rx/README.md`).\n"
)

Sections = dict[str, list[str]]  # category -> bullets, in order


class FragmentError(ValueError):
    pass


def parse_bullets(text: str, name: str) -> Sections:
    """Categories and bullets of a fragment, or of the body of a section. Raises FragmentError on any other line."""
    sections: Sections = {}
    category = DEFAULT_CATEGORY
    for number, raw in enumerate(text.splitlines(), 1):
        line = raw.rstrip()
        if not line.strip():
            continue
        if line.startswith("#### "):
            category = line[5:].strip() or DEFAULT_CATEGORY
        elif re.fullmatch(r"- +\S.*", line):
            sections.setdefault(category, []).append(line[2:].strip())
        else:
            raise FragmentError(f"{name}:{number}: expected a `#### <Category>` heading or a `- ` bullet, got: {line}")
    return sections


def split_unreleased(changelog: str) -> tuple[str, str, str]:
    """(before, body, after): the text above `## Unreleased`, its body, and the text from the next `## ` heading on."""
    lines = changelog.splitlines(keepends=True)
    start = next((i for i, line in enumerate(lines) if line.rstrip() == UNRELEASED), None)
    if start is None:
        first = next((i for i, line in enumerate(lines) if line.startswith("## ")), len(lines))
        return "".join(lines[:first]), "", "".join(lines[first:])
    end = next((i for i in range(start + 1, len(lines)) if lines[i].startswith("## ")), len(lines))
    return "".join(lines[:start]), "".join(lines[start + 1:end]), "".join(lines[end:])


def render_unreleased(sections: Sections) -> str:
    out = [UNRELEASED + "\n"]
    for category, bullets in sections.items():
        out.append(f"\n#### {category}\n\n")
        out.append("".join(f"- {b}\n" for b in bullets))
    return "".join(out)


def fold(changelog: str, fragments: list[tuple[str, str]]) -> str:
    """The changelog with each (name, text) fragment folded into `## Unreleased`."""
    before, body, after = split_unreleased(changelog)
    merged = parse_bullets(body, UNRELEASED)
    seen = {b for bullets in merged.values() for b in bullets}
    added: Sections = {}
    for name, text in fragments:
        parsed = parse_bullets(text, name)
        if not parsed:
            raise FragmentError(f"{name}: expected at least one `- ` bullet")
        for category, bullets in parsed.items():
            for bullet in bullets:
                if bullet not in seen:
                    seen.add(bullet)
                    added.setdefault(category, []).append(bullet)
    for category, bullets in added.items():  # newest first: this run's bullets above the older ones
        merged[category] = bullets + merged.get(category, [])
    if not before.strip():
        before = HEADER
    result = before.rstrip("\n") + "\n\n" + render_unreleased(merged)
    if after.strip():
        result += "\n" + after.lstrip("\n")
    return result


def fragment_files(repo: Path) -> list[Path]:
    folder = repo / FRAGMENTS
    return sorted(p for p in folder.glob("*.md") if p.name.lower() not in KEPT) if folder.is_dir() else []


def run(repo: Path, dry_run: bool = False) -> tuple[int, str]:
    files = fragment_files(repo)
    if not files:
        return 0, "nothing to fold"
    path = repo / CHANGELOG
    current = path.read_text(encoding="utf-8") if path.exists() else ""
    try:
        result = fold(current, [(f.name, f.read_text(encoding="utf-8")) for f in files])
    except FragmentError as error:
        return 1, f"FAIL {error}"
    if dry_run:
        return 0, result
    path.write_bytes(result.encode("utf-8"))
    for f in files:
        f.unlink()
    return 0, f"folded {len(files)} fragment(s) into {CHANGELOG}: " + ", ".join(f.name for f in files)


def main(argv: list[str] | None = None) -> int:
    parser = argparse.ArgumentParser(description=__doc__, formatter_class=argparse.RawDescriptionHelpFormatter)
    parser.add_argument("--repo", type=Path, default=REPO)
    parser.add_argument("--dry-run", action="store_true")
    args = parser.parse_args(argv)
    code, message = run(args.repo, args.dry_run)
    print(message)
    return code


if __name__ == "__main__":
    sys.exit(main())
