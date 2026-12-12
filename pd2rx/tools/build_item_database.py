"""Build the pd2rX item database plugin DLL from pinned upstream source (BRODIABLO/Diablo#864).

Falendar's D2RR Item Database (MIT) embeds its catalogs as DLL resources, so the DLL holds the data it shows. This
tool fetches the plugin source at the pinned commit and the SDK at its pinned commit (git verifies both by SHA),
rewrites the plugin's Reimagined branding, embeds the catalogs `item_database.py` wrote from pd2rX's tables, and
builds `d2rl-item-database.dll` with the Visual Studio 2022 Build Tools.

    python pd2rx/tools/build_item_database.py WORK_DIR     # WORK_DIR must not exist yet or must be empty

Prints the DLL path and its SHA-256. Rebuild after any change to the committed tables the catalogs read.
"""

import argparse
import hashlib
import json
import shutil
import subprocess
import sys
import urllib.request
from pathlib import Path

sys.path.insert(0, str(Path(__file__).resolve().parent))
import item_database  # noqa: E402

ROOT = Path(__file__).resolve().parents[2]
PLUGIN = ("https://github.com/falendar85/d2rr-item-database.git", "cc3818f8fb7d3126effd91413891d0cbc0473223")
SDK = ("https://github.com/D2RLoader/PluginSDK.git", "6fbabfc84a72b83ed812ce7f45f79a519fdd0877")
JSON_URL = "https://raw.githubusercontent.com/nlohmann/json/v3.12.0/single_include/nlohmann/json.hpp"
JSON_SHA256 = "aaf127c04cb31c406e5b04a63f1ae89369fccde6d8fa7cdda1ed4f32dfc5de63"
VERSION = "0.5.3-pd2rx.1"
# (file, old, new, expected count): the Reimagined branding the plugin prints, in the overlay title, the plugin
# list and the loader's input settings.
EDITS = (
    ("src/overlay.cpp", "D2R REIMAGINED ITEM DATABASE", "PD2RX ITEM DATABASE", 1),
    ("src/prototype.cpp", "D2R REIMAGINED ITEM DATABASE", "PD2RX ITEM DATABASE", 1),
    ("src/plugin.cpp", "Dynamic D2R Reimagined item database overlay.", "In-game item database for pd2rX.", 1),
    ("src/plugin.cpp", 'version = "0.5.3"', f'version = "{VERSION}"', 1),
    ("src/plugin.cpp", "D2RR Item Database", "pd2rX Item Database", 6),
    ("src/overlay.cpp", "D2RR Item Database", "pd2rX Item Database", 1),
)


def run(command, cwd=None):
    subprocess.run(command, cwd=cwd, check=True)


def fetch(repo, sha, dest):
    dest.mkdir(parents=True)
    run(["git", "init", "-q"], dest)
    run(["git", "fetch", "-q", "--depth", "1", repo, sha], dest)
    run(["git", "-c", "advice.detachedHead=false", "checkout", "-q", "FETCH_HEAD"], dest)
    head = subprocess.run(["git", "rev-parse", "HEAD"], cwd=dest, check=True, capture_output=True, text=True)
    if head.stdout.strip() != sha:
        raise SystemExit(f"{repo}: fetched {head.stdout.strip()}, expected {sha}")


def find_cmake():
    found = shutil.which("cmake")
    if found:
        return found
    for root in (Path("C:/Program Files/Microsoft Visual Studio"), Path("C:/Program Files (x86)/Microsoft Visual Studio")):
        for path in sorted(root.glob("2022/*/Common7/IDE/CommonExtensions/Microsoft/CMake/CMake/bin/cmake.exe")):
            return str(path)
    raise SystemExit("cmake not found: install the Visual Studio 2022 Build Tools with the C++ CMake component")


def build(work):
    work = work.resolve()
    if work.exists() and any(work.iterdir()):
        raise SystemExit(f"{work} is not empty")
    source = work / "source"
    fetch(*PLUGIN, source)
    fetch(*SDK, source / ".deps/sdk")
    header = source / ".deps/json/nlohmann/json.hpp"
    header.parent.mkdir(parents=True)
    with urllib.request.urlopen(JSON_URL, timeout=60) as response:  # noqa: S310 (fixed https URL, hash-checked)
        blob = response.read()
    if hashlib.sha256(blob).hexdigest() != JSON_SHA256:
        raise SystemExit("nlohmann json header hash mismatch")
    header.write_bytes(blob)
    for name, old, new, count in EDITS:
        path = source / name
        text = path.read_text(encoding="utf-8")
        if text.count(old) != count:
            raise SystemExit(f"{name}: expected {count} of {old!r}, found {text.count(old)}")
        path.write_text(text.replace(old, new), encoding="utf-8", newline="")
    database, guides, _ = item_database.generate(ROOT)
    (source / "data/database.json").write_text(item_database.dump(database), encoding="utf-8", newline="\n")
    (source / "data/guides.json").write_text(item_database.dump(guides), encoding="utf-8", newline="\n")
    cmake = find_cmake()
    run([cmake, "-S", str(source), "-B", str(work / "build"), "-A", "x64", "-DBUILD_TESTING=OFF"])
    run([cmake, "--build", str(work / "build"), "--config", "Release", "--target", "itemdb_plugin"])
    dll = next((work / "build").rglob("d2rl-item-database.dll"))
    print(json.dumps({"dll": str(dll), "sha256": hashlib.sha256(dll.read_bytes()).hexdigest()}))
    return dll


def main(argv=None):
    parser = argparse.ArgumentParser(description=__doc__.splitlines()[0])
    parser.add_argument("work", type=Path, help="empty folder for the source checkout and the build")
    build(parser.parse_args(argv).work)


if __name__ == "__main__":
    main()
