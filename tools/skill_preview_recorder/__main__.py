"""Record skill preview clips and list the ones that are missing or old (BRODIABLO/Diablo#1807).

    python tools/skill_preview_recorder list
    python tools/skill_preview_recorder record "Fire Ball" --diablo <Diablo checkout> [--slot N] [--dest DIR]

`list` always exits 0: it warns and never blocks a build.
"""
from __future__ import annotations

import argparse
import sys
from pathlib import Path

import preview_catalog as catalog


def show(tables: catalog.Tables) -> int:
    missing, stale = catalog.report(tables)
    for label, rows in (("NO CLIP", missing), ("WARN stale clip", stale)):
        for row in rows:
            print(f"{label}: {row['*Id']} {row['charclass']} {row['skill']}")
    print(f"{len(tables.tree)} tree skills: {len(missing)} with no clip and no passive entry, {len(stale)} stale")
    return 0


def main(argv: list[str] | None = None) -> int:
    parser = argparse.ArgumentParser(prog="skill_preview_recorder", description=__doc__.splitlines()[0])
    commands = parser.add_subparsers(dest="command", required=True)
    commands.add_parser("list", help="tree skills with no clip, and clips older than their data")
    record = commands.add_parser("record", help="record skills from their scene records on a test slot")
    record.add_argument("skill", nargs="*", help="skill names or ids with a scene record")
    record.add_argument("--scene", action="append", default=[], type=Path, help="a scene file, for tuning a scene")
    record.add_argument("--diablo", required=True, type=Path, help="Diablo checkout that holds the slot tools")
    record.add_argument("--slot", type=int, help="test slot (default: the first free one)")
    record.add_argument("--ref", help="pd2rX commit the slot builds (default: HEAD, with clean files/data and plugin)")
    record.add_argument("--out", type=Path, help="run folder (default: under the Diablo checkout's analysis-cache)")
    record.add_argument("--after-crash", help="why the slot runs again after a crash, for live_slot.py's crash gate")
    record.add_argument("--dest", type=Path, help="write clips and fingerprints here instead of the mod and scenes/")
    args = parser.parse_args(argv)
    tables = catalog.Tables()
    if args.command == "list":
        return show(tables)

    import preview_live as live  # needs Windows, numpy and Pillow

    try:
        scenes = [catalog.scene_path(tables.skill(name)["*Id"]) for name in args.skill] + args.scene
        if not scenes:
            raise ValueError("name a skill or give --scene")
        for path in scenes:
            if not path.is_file():
                raise ValueError(f"no scene record {path}")
        diablo = args.diablo.resolve()
        live.record(tables, scenes, diablo, (args.out or live.default_out(diablo)).resolve(),
                    live.built_ref(args.ref), args.slot, args.dest and args.dest.resolve(), args.after_crash)
    except (ValueError, live.RecordError) as error:
        print(f"FAIL {error}", file=sys.stderr)
        return 1
    return 0


if __name__ == "__main__":
    sys.exit(main())
