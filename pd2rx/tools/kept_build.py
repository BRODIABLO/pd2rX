"""Keep plugin/build between two CI runs of one runner, so that a pull request compiles only what changed.

Usage (pd2rx-ci.yml, around the plugin build; BRODIABLO/Diablo#2148):
    python pd2rx/tools/kept_build.py restore --cache DIR    # before it: move the folder of this runner's last build back
    python pd2rx/tools/kept_build.py keep --cache DIR       # after it, passed or failed: move it out of the checkout's way

MSBuild then compiles each file that is newer than its object, or that includes such a file. Git gives a file it changes
the time of the checkout, which is later than any build before it, so a changed source is always newer. All checks link
and run either way: only the compiling of unchanged files is saved.

What MSBuild cannot see ends the folder's life (`fixed`): the build's own files, Python generators, the toolkit pin, the
compiler and CMake. A cancelled build is not kept: its `keep` never runs, and `restore` removed the record. A push to main
and a manual run never restore, so each merge is built from nothing and a stale object cannot outlive it unseen.
"""

from __future__ import annotations

import argparse
import hashlib
import json
import os
import shutil
import subprocess
import sys
from pathlib import Path

REPO = Path(__file__).resolve().parents[2]
BUILD = Path("plugin/build")
RECORD = "kept.json"
# Under plugin/, what MSBuild or CMake follows by itself: sources and their includes, and text nothing compiles.
FOLLOWED = (".c", ".cc", ".cpp", ".h", ".hpp", ".inc", ".rc", ".md")
ALSO = ("toolkit.version", ".gitattributes", ".github/workflows/pd2rx-ci.yml", "tools/guest_item_grid.py",
        "pd2rx/tools/kept_build.py")


def compiler() -> list[str]:
    """The installed MSVC and Windows SDK versions, and CMake's."""
    roots = [Path(os.environ.get(name, "")) for name in ("ProgramFiles", "ProgramFiles(x86)") if os.environ.get(name)]
    found = [str(p) for root in roots for p in (*root.glob("Microsoft Visual Studio/*/*/VC/Tools/MSVC/*"),
                                                *root.glob("Windows Kits/10/Include/*"))]
    cmake = shutil.which("cmake")
    said = subprocess.run([cmake, "--version"], capture_output=True, text=True).stdout.splitlines()[:1] if cmake else []
    return sorted(found) + said


def fixed(repo: Path) -> str:
    """A hash of everything a kept folder has to agree on with the checkout it is used for."""
    listed = subprocess.run(["git", "-C", str(repo), "ls-files", "-s", "-z", "--", "plugin", *ALSO], capture_output=True,
                            check=True).stdout.decode("utf-8", "surrogateescape").split("\0")
    rows = [row for row in listed if row]
    rows = [row for row in rows if not (row.split("\t", 1)[1].startswith("plugin/") and row.lower().endswith(FOLLOWED))]
    return hashlib.sha256(json.dumps([str(repo.resolve()), os.environ.get("D2R_TOOLKIT", ""), sys.executable, rows,
                                      compiler()]).encode("utf-8", "surrogateescape")).hexdigest()


def restore(repo: Path, cache: Path) -> str:
    record, kept = cache / RECORD, cache / "build"
    if (repo / BUILD).exists():
        return "plugin/build is there already: left as it is"
    try:
        then = json.loads(record.read_text(encoding="utf-8"))["fixed"]
    except (OSError, ValueError, KeyError, TypeError):
        then = None
    record.unlink(missing_ok=True)
    if then is None or not kept.is_dir():
        return "a build from nothing: no folder was kept"
    if then != fixed(repo):
        return "a build from nothing: the build files, the toolkit or the compiler changed"
    os.replace(kept, repo / BUILD)
    return "the last build's folder is back: only what changed is compiled"


def keep(repo: Path, cache: Path) -> str:
    record, kept = cache / RECORD, cache / "build"
    if not (repo / BUILD / "CMakeCache.txt").is_file():
        return "nothing to keep: no configured plugin/build"
    cache.mkdir(parents=True, exist_ok=True)
    record.unlink(missing_ok=True)
    if kept.exists():
        shutil.rmtree(kept)
    os.replace(repo / BUILD, kept)
    record.write_text(json.dumps({"fixed": fixed(repo)}), encoding="utf-8")
    return "kept plugin/build for this runner's next pull request"


def main(argv: list[str] | None = None) -> int:
    parser = argparse.ArgumentParser(description=__doc__, formatter_class=argparse.RawDescriptionHelpFormatter)
    parser.add_argument("action", choices=("restore", "keep"))
    parser.add_argument("--cache", type=Path, required=True, help="a folder of this runner, on the checkout's drive")
    parser.add_argument("--repo", type=Path, default=REPO)
    args = parser.parse_args(argv)
    try:
        print((restore if args.action == "restore" else keep)(args.repo, args.cache))
    except (OSError, subprocess.CalledProcessError) as error:  # saving time must not fail a run; a build from nothing works
        print(f"{args.action}: {type(error).__name__}: {error}; the next build starts from nothing")
    return 0


if __name__ == "__main__":
    sys.stdout.reconfigure(errors="backslashreplace")
    sys.exit(main())
