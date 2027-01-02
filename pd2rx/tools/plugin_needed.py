"""Whether a change can affect the plugin build and its ctest checks (BRODIABLO/Diablo#2148).

Usage:
    python pd2rx/tools/plugin_needed.py --base origin/main    # the pull request's changes: merge base of BASE and HEAD, to HEAD
    python pd2rx/tools/plugin_needed.py                       # no base (a push to main, a manual run): always needed

Prints the answer with its reason, and writes `needed=true` or `needed=false` to $GITHUB_OUTPUT when that is set.

The build reads: plugin/; toolkit.version; the tables, strings, items.json and item sprites
under files/ (CMakeLists.txt and the checks in plugin/tests/); READ's table in docs/; and tools/guest_item_grid.py, tools/entry_uses.py and
tools/check_plugin_repro.py. The rule is the other way round, so a mistake costs time and not a missed failure: UNREAD
lists what the build never reads, and every other path, known or not, needs the build.
pd2rx/tests/test_plugin_needed.py fails when plugin/ or one of those scripts names an UNREAD path in its code.
"""

from __future__ import annotations

import argparse
import os
import subprocess
import sys
from pathlib import Path
from subprocess import CalledProcessError

REPO = Path(__file__).resolve().parents[2]
# Folders end with a slash. .github/ is not here on purpose: a change to the workflow runs all of it.
UNREAD = (
    "pd2rx/changelog.d/", "pd2rx/customizations/", "pd2rx/customizations.toml", "pd2rx/docs/", "pd2rx/hooks/",
    "pd2rx/identities.toml", "pd2rx/tests/", "pd2rx/tools/", "pd2rx/wiki/",
    "changelog.d/", "docs/", "tools/tests/",
    # plugins that come as a finished DLL: nothing compiles or checks what is in these folders
    "plugin/auto-pickup/", "plugin/compendium/", "plugin/death-recap/", "plugin/stash-page-grid/",
)
UNREAD_FILES = ("AGENTS.md", "CHANGELOG.md", "CLAUDE.md", "CONTRIBUTING.md", "GLOSSARY.md", "README.md", "SECURITY.md",
                "pd2rx/README.md", "pd2rx/pd2rXChangelog.md")
# In an UNREAD folder, and still a reason to build: the table a check reads, and this rule, which a change to it puts in doubt.
READ = ("docs/features/map-clear-sizes.md", "pd2rx/tools/plugin_needed.py")


def reads(path: str) -> bool:
    """True unless `path` is known to be outside the plugin build."""
    if path in READ:
        return True
    return not (path in UNREAD_FILES or any(path.startswith(p) if p.endswith("/") else path == p for p in UNREAD))


def why(paths: list[str]) -> str | None:
    """The first changed path that needs the build, or None when none does. No path at all is a doubt, so it needs it."""
    if not paths:
        return "no changed file was found"
    return next((path for path in paths if reads(path)), None)


def changed(repo: Path, base: str) -> list[str]:
    """Every path the pull request adds, changes or deletes; both names of a renamed file."""
    out = subprocess.run(["git", "-C", str(repo), "diff", "--name-only", "--no-renames", "-z", f"{base}...HEAD"],
                         capture_output=True, check=True).stdout
    return [path for path in out.decode("utf-8", "surrogateescape").split("\0") if path]


def main(argv: list[str] | None = None) -> int:
    parser = argparse.ArgumentParser(description=__doc__, formatter_class=argparse.RawDescriptionHelpFormatter)
    parser.add_argument("--base", help="ref the pull request targets, e.g. origin/main")
    parser.add_argument("--repo", type=Path, default=REPO)
    args = parser.parse_args(argv)
    try:
        reason = why(changed(args.repo, args.base)) if args.base else "not a pull request"
    except (OSError, CalledProcessError) as error:
        reason = f"the changed files cannot be read ({error})"
    print(f"plugin build needed: {reason}" if reason else "plugin build not needed: no changed file can affect it")
    if os.environ.get("GITHUB_OUTPUT"):
        with open(os.environ["GITHUB_OUTPUT"], "a", encoding="utf-8") as out:
            out.write(f"needed={'true' if reason else 'false'}\n")
    return 0


if __name__ == "__main__":
    sys.stdout.reconfigure(errors="backslashreplace")
    sys.exit(main())
