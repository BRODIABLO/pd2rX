"""Build the pd2rX wiki's content file and website and in-game pages (BRODIABLO/Diablo#2064, #2065); see pd2rx/docs/wiki.md.

    python pd2rx/tools/build_wiki.py content OUT [--wiki PD2RX_WIKI_CHECKOUT]
    python pd2rx/tools/build_wiki.py site OUT --wiki PD2RX_WIKI_CHECKOUT [--release auto|none|TAG]
    python pd2rx/tools/build_wiki.py game OUT --into DATA [--wiki PD2RX_WIKI_CHECKOUT] [--button]

`content` writes OUT/content.json and OUT/report.json; without `--wiki` the file has no imported text.
`site` writes the same two files and the website in OUT/site, marking what differs from the latest release
(`--release`) and from PD2R. `game` writes them, marks what differs from PD2R and puts the in-game pages
in the mod data folder DATA; `--button`, or PD2RX_WIKI_BUTTON=1, adds the pause menu's Wiki button. Output is never committed: OUT inside the
checkout must be a folder git ignores, such as `out/`.
"""

import argparse
import json
import os
import subprocess
import sys
from pathlib import Path

import item_database as db
from wiki import content, game, pd2r, release, rules, site

WIKI = db.ROOT / "pd2rx" / "wiki"


def ignored_or_outside(folder):
    """False when `folder` is in this checkout and git would offer its files for a commit."""
    if not folder.resolve().is_relative_to(db.ROOT):
        return True
    check = ["git", "-C", str(db.ROOT), "check-ignore", "-q", str(folder.resolve() / "content.json")]
    return subprocess.run(check, capture_output=True).returncode == 0


def main(argv=None):
    parser = argparse.ArgumentParser(description=__doc__.splitlines()[0])
    parser.add_argument("command", choices=["content", "site", "game"])
    parser.add_argument("out", type=Path, help="folder that receives content.json and report.json")
    parser.add_argument("--wiki", type=Path, help="pd2rX-wiki checkout that holds the pinned commit")
    parser.add_argument("--root", type=Path, default=db.ROOT, help="pd2rX checkout (default: this one)")
    parser.add_argument("--into", type=Path, help="`game`: mod data folder that receives the pages")
    parser.add_argument("--button", action="store_true", default=os.environ.get("PD2RX_WIKI_BUTTON") == "1",
                        help="`game`: add the Wiki button to the pause menu (off by default)")
    parser.add_argument("--release", default="auto",
                        help="`site`: the release to compare with: auto (the latest on GitHub), none, or a tag")
    args = parser.parse_args(argv)
    if args.command == "game" and args.into is None:
        raise SystemExit("the in-game pages need --into, the mod data folder")
    for folder in (args.out, args.into):
        if folder is not None and not ignored_or_outside(folder):
            raise SystemExit(f"{folder} is inside the checkout and git does not ignore it; use a folder such as out/wiki")
    if args.command == "site" and not (args.wiki and args.wiki.is_dir()):
        raise SystemExit("the website needs the imported wiki text: pass --wiki with a pd2rX-wiki checkout")
    checkout = args.wiki if args.wiki and args.wiki.is_dir() else None
    pin = (WIKI / "pin.txt").read_text(encoding="utf-8").strip()
    built, report = content.build(args.root, content.load_corrections(WIKI / "corrections"), checkout, pin)
    if args.command == "site":
        tag = release.latest() if args.release == "auto" else None if args.release == "none" else args.release
        release.add(built, args.root, tag)
    if args.command != "content":  # check_wiki.py diffs `content` builds, which take no marks
        pd2r.apply(built, args.root, checkout)
        report["unbuilt_rules"] = rules.apply(built, args.root)  # register texts for pages not built yet
    args.out.mkdir(parents=True, exist_ok=True)
    for name, value in (("content.json", built), ("report.json", report)):
        (args.out / name).write_text(db.dump(value, 1), encoding="utf-8", newline="\n")
    if args.command == "site":
        written = site.write(json.loads((args.out / "content.json").read_text(encoding="utf-8")), args.root,
                             args.out / "site")
        print(f"site: {len(written)} files in {args.out / 'site'}")
    if args.command == "game":
        parsed = json.loads((args.out / "content.json").read_text(encoding="utf-8"))
        counts = game.write(parsed, args.root, args.into, args.button)
        print(f"game: {len(counts)} pages, at most {max(counts.values())} widgets, "
              f"Wiki button {'on' if args.button else 'off'}")
    if checkout is None:
        print("imported wiki text: absent" + (f" ({args.wiki} is not a folder)" if args.wiki else ""))
    print(f"applied {len(report['applied'])}, flagged {len(report['flagged'])}, "
          f"differences {len(report['differences'])}")
    for line in report["flagged"]:
        print("FLAGGED", line)
    return 0


if __name__ == "__main__":
    sys.exit(main())
