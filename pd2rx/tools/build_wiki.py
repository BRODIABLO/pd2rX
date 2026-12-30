"""Build the pd2rX wiki's content file (BRODIABLO/Diablo#2064); see pd2rx/docs/wiki.md.

    python pd2rx/tools/build_wiki.py content OUT [--wiki PD2RX_WIKI_CHECKOUT]

Writes OUT/content.json and OUT/report.json. Without `--wiki` the file has no imported text.
"""

import argparse
import sys
from pathlib import Path

import item_database as db
from wiki import content

WIKI = db.ROOT / "pd2rx" / "wiki"


def main(argv=None):
    parser = argparse.ArgumentParser(description=__doc__.splitlines()[0])
    parser.add_argument("command", choices=["content"])
    parser.add_argument("out", type=Path, help="folder that receives content.json and report.json")
    parser.add_argument("--wiki", type=Path, help="pd2rX-wiki checkout that holds the pinned commit")
    parser.add_argument("--root", type=Path, default=db.ROOT, help="pd2rX checkout (default: this one)")
    args = parser.parse_args(argv)
    checkout = args.wiki if args.wiki and args.wiki.is_dir() else None
    pin = (WIKI / "pin.txt").read_text(encoding="utf-8").strip()
    built, report = content.build(args.root, content.load_corrections(WIKI / "corrections.json"), checkout, pin)
    args.out.mkdir(parents=True, exist_ok=True)
    for name, value in (("content.json", built), ("report.json", report)):
        (args.out / name).write_text(db.dump(value, 1), encoding="utf-8", newline="\n")
    if checkout is None:
        print("imported wiki text: absent" + (f" ({args.wiki} is not a folder)" if args.wiki else ""))
    print(f"applied {len(report['applied'])}, flagged {len(report['flagged'])}, "
          f"differences {len(report['differences'])}")
    for line in report["flagged"]:
        print("FLAGGED", line)
    return 0


if __name__ == "__main__":
    sys.exit(main())
