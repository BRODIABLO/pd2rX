"""Fail a pd2rX customization PR that adds no player changelog fragment (BRODIABLO/Diablo#866).

Usage:
    python pd2rx/tools/check_changelog.py --base origin/main    # the PR's changes: merge base of BASE and HEAD, to HEAD
    python pd2rx/tools/check_changelog.py                       # base from $GITHUB_BASE_REF; no base = not a PR, pass

A PR is a customization PR when it changes
  - a PD2R file that has a [[change]] entry in pd2rx/customizations.toml (in the base or the PR's register, so removing
    a customization counts), unless it ships nothing to the player (below), or
  - pd2rX code: any file under pd2rx/ that is not one of the exempt paths below.
It then needs a new file `pd2rx/changelog.d/<n>-<slug>.md` (see pd2rx/changelog.d/README.md).

Exempt, so docs-only and tool-only PRs pass without a fragment: pd2rx/changelog.d/, pd2rx/tools/, pd2rx/tests/, pd2rx/hooks/, every
*.md under pd2rx/, the register itself (pd2rx/customizations.toml, pd2rx/identities.toml and pd2rx/customizations/*.toml: it records the change; the fragment tells the player),
every *.md and everything under .github/, tools/ and docs/ outside pd2rx/ (CI workflows, PD2R tooling, docs: registered
or not, they reach no player), and everything else outside pd2rx/ that no register entry names.
A PR that moves `upstream` in the register is a PD2R sync: PD2R's own changelog covers it, so it is exempt too.
A PR with a `Changelog: none` trailer line in one of its commits changes nothing the player sees (a refactor, a renumbering):
it is exempt, so the player changelog gets no filler line.

Exit codes: 0 = pass, 1 = FAIL (customization PR without a valid new fragment).
"""

from __future__ import annotations

import argparse
import os
import re
import subprocess
import sys
import tomllib
from pathlib import Path

sys.path.insert(0, str(Path(__file__).resolve().parent))
import fold_changelog  # noqa: E402
import git_blobs  # noqa: E402

REPO = Path(__file__).resolve().parents[2]
REGISTER = "pd2rx/customizations.toml"
IDENTITIES = "pd2rx/identities.toml"  # the pinned-ID manifest: its rows reach a player through register entries (#912)
ENTRIES = "pd2rx/customizations/"  # one [[change]] file per change
FRAGMENTS = "pd2rx/changelog.d/"
FRAGMENT_NAME = re.compile(r"^\d+-[a-z0-9]+(-[a-z0-9]+)*\.md$")
EXEMPT_PREFIXES = (FRAGMENTS, "pd2rx/tools/", "pd2rx/tests/", "pd2rx/hooks/")
NO_CHANGELOG = re.compile(r"^Changelog:[ \t]*none[ \t]*$", re.IGNORECASE | re.MULTILINE)


def git(repo: Path, *args: str) -> bytes:
    return subprocess.run(["git", "-C", str(repo), *args], capture_output=True, check=True).stdout


def changed(repo: Path, base: str) -> list[tuple[str, str]]:
    """(status, path) for every file the PR changes: HEAD against the merge base with `base`."""
    out = git(repo, "diff", "--name-status", "--no-renames", "-z", f"{base}...HEAD").decode("utf-8")
    parts = [p for p in out.split("\0") if p]
    return [(status[0], path) for status, path in zip(parts[0::2], parts[1::2])]


def declares_no_changelog(repo: Path, base: str) -> bool:
    """True when a commit the PR adds (merge base with `base` to HEAD) carries a `Changelog: none` trailer line."""
    return bool(NO_CHANGELOG.search(git(repo, "log", "--format=%B", f"{base}..HEAD").decode("utf-8")))


def parsed(raw: bytes | None) -> dict:
    return tomllib.loads(raw.decode("utf-8")) if raw is not None else {}


def show(repo: Path, ref: str, path: str) -> dict:
    return parsed(git_blobs.read(repo, ref, [path], subprocess.run)[path])


def register_at(repo: Path, ref: str) -> dict:
    """The register at `ref`: `upstream` from pd2rx/customizations.toml, plus every [[change]] in it and in
    pd2rx/customizations/*.toml (one file per change)."""
    listed = subprocess.run(["git", "-C", str(repo), "ls-tree", "-z", "--name-only", f"{ref}", ENTRIES],
                            capture_output=True)
    names = [p for p in listed.stdout.decode("utf-8").split("\0") if p.endswith(".toml")] if listed.returncode == 0 else []
    files = git_blobs.read(repo, ref, [REGISTER, *sorted(names)], subprocess.run)
    register = parsed(files[REGISTER])
    changes = list(register.get("change", []))
    for name in sorted(names):
        changes += parsed(files[name]).get("change", [])
    return {**register, "change": changes}


SHIPS_NOTHING = (".github/", "tools/", "docs/")  # outside pd2rx/: CI, PD2R tooling and docs reach no player


def exempt(path: str) -> bool:
    """True when a change to `path` ships nothing the player sees."""
    if path.startswith("pd2rx/"):
        return path.startswith(EXEMPT_PREFIXES) or path.endswith(".md") or path in (REGISTER, IDENTITIES) or path.startswith(ENTRIES)
    return path.startswith(SHIPS_NOTHING) or path.endswith(".md")


def customization_paths(paths: list[str], registered: set[str]) -> list[str]:
    """The changed paths that make the PR a customization PR."""
    return [p for p in paths if not exempt(p) and (p.startswith("pd2rx/") or p in registered)]


def valid_fragment(repo: Path, path: str) -> str | None:
    """None when the added fragment is well formed, else why not."""
    name = path[len(FRAGMENTS):]
    if not FRAGMENT_NAME.match(name):
        return f"{path}: name must be <diablo issue>-<slug>.md (lower case, digits, hyphens)"
    text = (repo / path).read_text(encoding="utf-8")
    try:  # the fold's own parser: what it rejects would break every fold on main
        if not fold_changelog.parse_bullets(text, path):
            return f"{path}: needs one bullet line, `- <one plain sentence for the player>`"
    except fold_changelog.FragmentError as error:
        return str(error)
    return None


def run(repo: Path, base: str) -> tuple[int, list[str]]:
    changes = changed(repo, base)
    register, before = register_at(repo, "HEAD"), register_at(repo, base)
    if before.get("upstream") != register.get("upstream"):
        return 0, ["OK: PD2R sync (register `upstream` moved); PD2R's changelog covers it"]
    # union of both registers: a PR that removes a customization (file restored, entry deleted) still counts
    registered = {e["file"] for r in (register, before) for e in r.get("change", [])}
    triggers = customization_paths([p for _, p in changes], registered)
    if not triggers:
        return 0, ["OK: no customization changed (docs, tools, tests and CI need no fragment)"]
    skipped = (f"{FRAGMENTS}README.md", f"{FRAGMENTS}.gitkeep")
    fragments = [p for s, p in changes if s == "A" and p.startswith(FRAGMENTS) and p not in skipped]
    if not fragments and declares_no_changelog(repo, base):
        return 0, ["OK: a commit declares `Changelog: none` (no player-visible change)"]
    if not fragments:
        shown = ", ".join(triggers[:3]) + (", ..." if len(triggers) > 3 else "")
        return 1, [f"customization changed ({shown}) but the PR adds no {FRAGMENTS}<diablo issue>-<slug>.md; "
                   f"see pd2rx/changelog.d/README.md (a change no player sees: add a `Changelog: none` "
                   f"commit trailer)"]
    problems = [m for m in (valid_fragment(repo, p) for p in fragments) if m]
    if problems:
        return 1, problems
    return 0, [f"OK: customization PR with fragment {', '.join(fragments)}"]


def main(argv: list[str] | None = None) -> int:
    parser = argparse.ArgumentParser(description=__doc__, formatter_class=argparse.RawDescriptionHelpFormatter)
    parser.add_argument("--base", help="ref the PR targets, e.g. origin/main (default: origin/$GITHUB_BASE_REF)")
    parser.add_argument("--repo", type=Path, default=REPO)
    args = parser.parse_args(argv)
    base = args.base or (f"origin/{os.environ['GITHUB_BASE_REF']}" if os.environ.get("GITHUB_BASE_REF") else None)
    if not base:
        print("OK: not a pull request, nothing to check")
        return 0
    code, lines = run(args.repo, base)
    for line in lines:
        print(("FAIL " if code else "") + line)
    return code


if __name__ == "__main__":
    sys.exit(main())
