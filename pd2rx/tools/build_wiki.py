"""Build the pd2rX wiki's content file and website (BRODIABLO/Diablo#2064); see pd2rx/docs/wiki.md.

    python pd2rx/tools/build_wiki.py content OUT [--wiki PD2RX_WIKI_CHECKOUT]
    python pd2rx/tools/build_wiki.py site OUT --wiki PD2RX_WIKI_CHECKOUT

`content` writes OUT/content.json and OUT/report.json; without `--wiki` the file has no imported text.
`site` writes the same two files and the website in OUT/site. Output is never committed: OUT inside the
checkout must be a folder git ignores, such as `out/`.
"""

import argparse
import json
import subprocess
import sys
from pathlib import Path

import item_database as db
from wiki import content, site

WIKI = db.ROOT / "pd2rx" / "wiki"


def ignored_or_outside(folder):
    """False when `folder` is in this checkout and git would offer its files for a commit."""
    if not folder.resolve().is_relative_to(db.ROOT):
        return True
    check = ["git", "-C", str(db.ROOT), "check-ignore", "-q", str(folder.resolve() / "content.json")]
    return subprocess.run(check, capture_output=True).returncode == 0


def main(argv=None):
    parser = argparse.ArgumentParser(description=__doc__.splitlines()[0])
    parser.add_argument("command", choices=["content", "site"])
    parser.add_argument("out", type=Path, help="folder that receives content.json and report.json")
    parser.add_argument("--wiki", type=Path, help="pd2rX-wiki checkout that holds the pinned commit")
    parser.add_argument("--root", type=Path, default=db.ROOT, help="pd2rX checkout (default: this one)")
    args = parser.parse_args(argv)
    if not ignored_or_outside(args.out):
        raise SystemExit(f"{args.out} is inside the checkout and git does not ignore it; use a folder such as out/wiki")
    if args.command == "site" and not (args.wiki and args.wiki.is_dir()):
        raise SystemExit("the website needs the imported wiki text: pass --wiki with a pd2rX-wiki checkout")
    checkout = args.wiki if args.wiki and args.wiki.is_dir() else None
    pin = (WIKI / "pin.txt").read_text(encoding="utf-8").strip()
    built, report = content.build(args.root, content.load_corrections(WIKI / "corrections.json"), checkout, pin)
    args.out.mkdir(parents=True, exist_ok=True)
    for name, value in (("content.json", built), ("report.json", report)):
        (args.out / name).write_text(db.dump(value, 1), encoding="utf-8", newline="\n")
    if args.command == "site":
        written = site.write(json.loads((args.out / "content.json").read_text(encoding="utf-8")), args.root,
                             args.out / "site")
        print(f"site: {len(written)} files in {args.out / 'site'}")
    if checkout is None:
        print("imported wiki text: absent" + (f" ({args.wiki} is not a folder)" if args.wiki else ""))
    print(f"applied {len(report['applied'])}, flagged {len(report['flagged'])}, "
          f"differences {len(report['differences'])}")
    for line in report["flagged"]:
        print("FLAGGED", line)
    return 0


if __name__ == "__main__":
    sys.exit(main())
