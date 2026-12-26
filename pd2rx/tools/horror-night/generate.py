"""Regenerate A Darker Atmosphere's data in files/data/ from its D2RMM mod (BRODIABLO/Diablo#1386, #1472).

latedozer's mod.js (with Castalia's zone darkness and pd2rX's changes) runs headless through d2rmm_shim.js against pd2rX's own tables, with
the options in options.json; files pd2rX does not ship (most hd/env/vis lighting profiles) come from a vanilla D2R
extract. Its new missiles.txt rows take the IDs pinned in pd2rx/identities.toml, after the namespace's 16 fillers.

    py -3 pd2rx/tools/horror-night/generate.py --vanilla <extract of data/> [--vanilla <another>]

A vanilla extract needs hd/env/vis/*.json, hd/missiles/missiles.json and global/excel/*.txt (D2R 3.4).
"""
from __future__ import annotations

import argparse
import json
import os
import shutil
import subprocess
import sys
import tempfile
from pathlib import Path

HERE = Path(__file__).resolve().parent
REPO = HERE.parents[2]
DATA = REPO / "files" / "data"
sys.path.insert(0, str(REPO / "pd2rx" / "tools"))
import identities  # noqa: E402

MISSILES = "global/excel/missiles.txt"
MISSILE_ART = "hd/missiles/missiles.json"
VIS = "hd/env/vis/"
PREFIX = "hn"  # every row the mod adds to missiles.txt


def pinned_missiles(manifest: identities.Manifest) -> dict[str, int]:
    return {e["key"]: e["id"] for e in manifest.of("missiles")}


def place_missiles(raw: bytes, manifest: identities.Manifest) -> bytes:
    """PD2R's rows, the namespace's fillers, then the mod's rows at their pinned IDs."""
    header, rows = identities.parse_table(raw)
    name = header.index("Missile")
    column = header.index("*ID")
    added = [r for r in rows if r[name].startswith(PREFIX)]
    upstream = [r for r in rows if not r[name].startswith(PREFIX)]
    # A PD2R append replaces the first filler (pd2rx/README.md, Identities): fillers run from PD2R's
    # row count up to the first pinned ID, which never moves.
    count, start = len(identities.ordinal(upstream)), manifest.start("missiles")
    if count > start:
        raise SystemExit(f"missiles.txt has {count} PD2R rows, past the first pinned ID {start}: the reserve is used up")
    pins = pinned_missiles(manifest)
    fillers = [identities.filler_row(header, "missiles", i) for i in range(count, start)]
    for row in added:
        if row[name] not in pins:
            raise SystemExit(f"missiles.txt row {row[name]} has no pin in identities.toml")
        row[column] = str(pins[row[name]])
    added.sort(key=lambda r: int(r[column]))
    return identities.serialize(header, upstream + fillers + added)


def add_missile_art(text: str, generated: Path) -> str:
    """PD2R's missiles.json as it is, its compact form kept, with the mod's missiles appended: the mod re-serializes
    the whole file, which would change every PD2R line the register checks."""
    ours = json.loads(text)
    added = {k: v for k, v in json.loads(generated.read_text(encoding="utf-8")).items() if k not in ours}
    if not added:
        return text
    body = text.rstrip()
    if not body.endswith("}"):
        raise SystemExit("hd/missiles/missiles.json does not end with }")
    return body[:-1] + "".join(f",{json.dumps(k)}:{json.dumps(v)}" for k, v in added.items()) + "}" + text[len(body):]


def main() -> int:
    parser = argparse.ArgumentParser(description=__doc__, formatter_class=argparse.RawDescriptionHelpFormatter)
    parser.add_argument("--vanilla", type=Path, action="append", required=True, help="a vanilla D2R data/ extract")
    args = parser.parse_args()
    options = json.loads((HERE / "options.json").read_text(encoding="utf-8"))
    manifest = identities.load()
    with tempfile.TemporaryDirectory() as tmp:
        out, base = Path(tmp) / "out", Path(tmp) / "base"
        # Rerunnable: the mod reads PD2R's missiles.txt without its earlier rows and fillers, and the lighting
        # profiles from vanilla only (it darkens what it reads, so its own output would be darkened twice).
        header, rows = identities.parse_table((DATA / MISSILES).read_bytes())
        name = header.index("Missile")
        pristine = [r for r in rows if not r[name].startswith(PREFIX) and not identities.is_filler(r)]
        (base / MISSILES).parent.mkdir(parents=True)
        (base / MISSILES).write_bytes(identities.serialize(header, pristine))
        env = {**os.environ, "D2RMM_CONFIG": json.dumps(options)}
        subprocess.run(["node", str(HERE / "d2rmm_shim.js"), str(HERE), str(out), str(base), f"{DATA}::{VIS}",
                        *map(str, args.vanilla)], check=True, env=env)
        written = sorted(p for p in out.rglob("*") if p.is_file())
        for path in written:
            rel = path.relative_to(out).as_posix()
            target = DATA / rel
            target.parent.mkdir(parents=True, exist_ok=True)
            if rel == MISSILES:
                target.write_bytes(place_missiles(path.read_bytes(), manifest))
            elif rel == MISSILE_ART and target.exists():
                target.write_text(add_missile_art(target.read_text(encoding="utf-8"), path), encoding="utf-8")
            else:
                shutil.copyfile(path, target)
        print(f"{len(written)} files written to files/data/")
    return 0


if __name__ == "__main__":
    raise SystemExit(main())
