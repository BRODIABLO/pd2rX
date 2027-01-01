"""Fail a pull request that leaves the pd2rX wiki broken or out of date (BRODIABLO/Diablo#2068).

Usage:
    python pd2rx/tools/check_wiki.py --base origin/main [--wiki CHECKOUT]  # merge base of BASE and HEAD, against HEAD
    python pd2rx/tools/check_wiki.py                        # base from $GITHUB_BASE_REF; no base = not a PR, pass

CHECKOUT is a pd2rX-wiki checkout (default: $PD2RX_WIKI_CHECKOUT). Without it, as on a pull request from a fork, the
imported PD2 wiki text and the website are not seen, and the output says so.

The wiki is built for the base and for the head, and the sections that differ are named. It fails when
  1. the head's wiki does not build, an in-game page is over its widget budget, or a link leads nowhere;
  2. a new skill, runeword, unique, set item, base item, recipe or zone has no page. A kind listed in
     pd2rx/tools/wiki/not_covered/ has no page group yet and is listed as "not covered yet" instead;
  3. numbers change in a section that has explanations, or player-facing plugin source or a shipped plugin DLL
     changes, and the pull request neither changes the wiki text under pd2rx/wiki/ nor has a commit with a `Wiki: none - <reason>` line.
A pull request of only tests, docs, `*.md`, .github/ or changelog fragments passes without a build. A PD2R sync (the
register's `upstream` moves) fails on rule 1 and when a changed section lacks its "explanation being checked" mark
(pd2rx/tools/mark_wiki.py, BRODIABLO/Diablo#2069); 2 and 3 are listed and never block it.

Exit codes: 0 = pass, 1 = FAIL.
"""

from __future__ import annotations

import argparse
import copy
import json
import os
import re
import subprocess
import sys
import tempfile
import tomllib
from html.parser import HTMLParser
from pathlib import Path

sys.path.insert(0, str(Path(__file__).resolve().parent))
import check_changelog  # noqa: E402
import item_database as db  # noqa: E402
import mark_wiki  # noqa: E402
from wiki import content, game, marks, pd2r, rules, site, snapshot  # noqa: E402
from wiki.marks import numbers, sections  # noqa: E402

REPO = Path(__file__).resolve().parents[2]
NOT_COVERED = "pd2rx/tools/wiki/not_covered"  # one file per page group that has no page yet
WIKI_TEXT = "pd2rx/wiki/"
NOT_TEXT = ("pd2rx/wiki/updates.json", marks.FILE)  # the daily job's settings and a sync's marks, no wiki text
PLUGINS = ("plugin/", "pd2rx/companions/")
SOURCE = (".c", ".cpp", ".h", ".hpp", ".inc", ".inl", ".def", ".rc", ".json", ".toml", ".js", ".lua", ".dll", ".patch")
NO_WIKI = re.compile(r"^Wiki:[ \t]*none[ \t]*-[ \t]*\S.*$", re.IGNORECASE | re.MULTILINE)
SHOWN = 40  # sections listed one by one when they need no action
FIX = (f"change the wiki text in this pull request ({WIKI_TEXT}corrections/<group>.json, see pd2rx/docs/wiki.md), or, when "
       "the text is still right, add a commit with the line `Wiki: none - <reason>`")


def touches_wiki(path):
    """False for a change that cannot alter the wiki or make its text wrong: tests, docs, CI and changelog fragments."""
    if path.startswith(WIKI_TEXT):
        return True
    parts = path.split("/")
    return not (path.endswith(".md") or parts[0] in ("docs", ".github", "changelog.d") or "tests" in parts[:-1]
                or path.startswith("pd2rx/changelog.d/"))


def plugin_code(path):
    """True for plugin source or a shipped plugin DLL (with the patches it is built from) that a player runs."""
    parts = path.split("/")
    return (path.startswith(PLUGINS) and path.endswith(SOURCE) and not {"tests", "tools"} & set(parts[:-1])
            and not path.endswith("CMakePresets.json"))


def inventory(root):
    """{(kind, internal key): shown name} of the player-facing content in the tables under `root`."""
    gen = db.Generator(db.Tables(root))
    found = {}

    def rows(table):
        try:
            return gen.tables.table(table)
        except FileNotFoundError:
            return []

    descs = {r["skilldesc"] for r in rows("skilldesc") if r["skilldesc"]}
    for row in rows("skills"):
        if row["*Id"] and row["skilldesc"] in descs:
            found[f"skill:{row['charclass'] or 'item'}", row["skill"]] = gen.skills[row["*Id"]][0]
    for row in rows("runes"):
        if row["complete"] == "1" and row["disallowCraftingInNonLadder"] != "1":
            found["runeword", row["Name"]] = gen.tr(row["Name"], row["*Rune Name"] or row["Name"])
    for kind, table, code in (("unique", "uniqueitems", "code"), ("set", "setitems", "item")):
        for row in rows(table):
            if row["index"] and row[code] and row["disabled"] != "1" and row["spawnable"] != "0":
                found[kind, row["index"]] = gen.tr(row["index"], row["index"])
    for code, row in gen.bases.items():
        if row["spawnable"] == "1":
            found["base", code] = gen.base_name(row) or row["name"]
    for row in rows("cubemain"):
        if row["enabled"] == "1" and row["description"]:
            found["recipe", row["description"]] = row["description"]
    for row in rows("levels"):
        if row["Name"] and row["LevelName"]:
            found["zone", row["Name"]] = gen.tr(row["LevelName"], row["Name"])
    return found


def explained(entry):
    """True when a section holds written text that a number change can make wrong."""
    if entry is None:
        return False
    imported = entry.get("imported", {})
    return bool(entry.get("corrections")
                or any(imported.get(kind) for kind in ("notes", "facts", "synergies", "blocks"))
                or any(not row.get("replaced_by_pd2rx") for row in imported.get("rows", []))
                or any("wiki" in row for variant in entry.get("variants", []) for row in variant.get("compared", [])))


def compared(before, after):
    """[(section, what changed, needs wiki text)] for every section that differs."""
    old, new = sections(before), sections(after)
    out = []
    for where in sorted(old.keys() | new.keys()):
        a, b = old.get(where), new.get(where)
        if a == b:
            continue
        if a is None:
            out.append((where, "new", False))
            continue
        changed = numbers(a) != numbers(b)
        what = "removed" if b is None else "numbers" if changed else "text"
        out.append((where, what, changed and (explained(a) or explained(b))))
    return out


class Links(HTMLParser):
    def __init__(self, text):
        super().__init__()
        self.ids, self.links, self.pictures = set(), [], []
        self.feed(text)

    def handle_starttag(self, tag, attrs):
        attrs = dict(attrs)
        if "id" in attrs:
            self.ids.add(attrs["id"])
        if tag == "a" and "href" in attrs:
            self.links.append(attrs["href"])
        if tag == "img":
            self.pictures.append(attrs.get("src", ""))


def broken_site_links(files):
    """Links, anchors, search entries and pictures of the site's {file name: bytes} that lead nowhere."""
    pages = {name: Links(data.decode("utf-8")) for name, data in files.items() if name.endswith(".html")}
    index = files["search.js"].decode("utf-8").removeprefix("const INDEX = ").rstrip(";\n")
    wrong = []
    for name, links in [*((n, p.links) for n, p in pages.items()), ("search.js", [a for _, a in json.loads(index)])]:
        for link in links:
            target, _, anchor = link.partition("#")
            if not link.startswith(("https://", "http://")):
                there = pages.get(target or name)
                if there is None or (anchor and anchor not in there.ids):
                    wrong.append(f"{name}: {link}")
    return wrong + [f"{name}: {src}" for name, page in pages.items() for src in page.pictures if src not in files]


def holds(node, name):
    """True when the layout `node` or a widget under it has this name."""
    return node.get("name") == name or any(holds(child, name) for child in node.get("children", []))


def broken_panel_links(folder):
    """In-game buttons under `folder` that open a panel no file holds; `<Page>/<n>` also needs its widget `S<n>`."""
    wrong, opened = [], re.compile(rf"PanelManager:OpenPanel:{game.pages.NS}/([^\"\\]+)")
    for path in sorted(folder.glob("*.json")):
        for target in opened.findall(path.read_text(encoding="utf-8")):
            page, _, section = target.partition("/")
            panel = folder / f"{page.lower()}hd.json"
            if not panel.is_file() or section and not holds(json.loads(panel.read_text(encoding="utf-8")), f"S{section}"):
                wrong.append(f"{path.name}: {target}")
    return wrong


def build_head(repo, checkout, work):
    """(content, report, broken links) of the working tree; raises what the builder raises."""
    pin = (repo / WIKI_TEXT / "pin.txt").read_text(encoding="utf-8").strip()
    built, report = content.build(repo, content.load_corrections(repo / WIKI_TEXT / "corrections"), checkout, pin)
    # what is rendered carries the marks; `built` stays bare, for the comparison with the base
    shown = pd2r.apply(copy.deepcopy(built), repo, checkout)
    rules.place(shown, repo)  # `rules.problems` names what is wrong with them
    into = work / "game"
    game.write(shown, repo, into)
    broken = broken_panel_links(into / game.LAYOUTS / game.pages.NS)
    if checkout is not None:
        broken += broken_site_links(site.render(shown, repo))
    return built, report, broken


def base_command(folder, out, checkout):
    """The base commit's own builder, so a change to the builder is compared too."""
    command = [sys.executable, "-B", str(folder / "pd2rx/tools/build_wiki.py"), "content", str(out),
               "--root", str(folder)]
    return command + (["--wiki", str(checkout)] if checkout else [])


def uncovered(repo, built, new):
    """(failures, notes) for the content keys `new`, as {(kind, key): name}."""
    groups = [tomllib.loads(path.read_text(encoding="utf-8")) for path in sorted((repo / NOT_COVERED).glob("*.toml"))]
    waiting = {kind: group for group in groups for kind in group["covers"]}
    # an entry's name, or a recipe or other row it lists as covered
    paged = {name.casefold() for entry in sections(built).values() if "name" in entry
             for name in (entry["name"], *entry.get("covers", []))}
    failures, notes = [], []
    for (kind, key), name in sorted(new.items()):
        if name.casefold() in paged:
            continue
        label = f"{kind} {name!r}" + (f" ({key})" if key != name else "")
        if kind in waiting:
            notes.append(f"not covered yet (BRODIABLO/Diablo#{waiting[kind]['ticket']}): new {label}")
        else:
            failures.append(f"new {label} has no wiki page. Fix: add it to its page group's topic in "
                            "pd2rx/tools/wiki/topics/ (pd2rx/docs/wiki.md, \"Add a topic\")")
    return failures, notes


def listed(differences):
    """The lines naming the sections that differ: all that need text, then the first SHOWN of the others."""
    def line(where, what, needs):
        return f"  {' / '.join(where)}: {what}" + (" (has explanations)" if needs else "")

    need = [d for d in differences if d[2]]
    other = [d for d in differences if not d[2]]
    out = [f"sections that differ: {len(differences)}"] + [line(*d) for d in need + other[:SHOWN]]
    return out + ([f"  ... and {len(other) - SHOWN} more"] if len(other) > SHOWN else [])


def run(repo: Path, base: str, checkout: Path | None = None) -> tuple[int, list[str]]:
    repo = Path(repo)
    changes = [path for _, path in check_changelog.changed(repo, base)]
    if not any(map(touches_wiki, changes)):
        return 0, ["OK: nothing here can change the wiki (tests, docs, CI and changelog fragments only)"]
    merge_base = check_changelog.git(repo, "merge-base", base, "HEAD").decode().strip()
    # against the merge base: a sync that reached the target after this branch left it is not this branch's
    upstream = [check_changelog.show(repo, ref, check_changelog.REGISTER).get("upstream") for ref in (merge_base, "HEAD")]
    sync = upstream[0] != upstream[1]
    out, failures = [], []
    if checkout is None:
        out.append("ran without the wiki text (no pd2rX-wiki checkout): the imported PD2 wiki explanations and the "
                   "website were not seen; only our corrections count as explanations")
    with tempfile.TemporaryDirectory(prefix="pd2rx-wiki-") as folder:
        work = Path(folder)
        old = snapshot.unpack(repo, merge_base, work / "base")
        builder = None
        if (old / "pd2rx/tools/build_wiki.py").is_file():  # both builds at once
            builder = subprocess.Popen(base_command(old, work / "base-out", checkout), cwd=work,
                                       stdout=subprocess.PIPE, stderr=subprocess.STDOUT)
        try:
            built, report, broken = build_head(repo, checkout, work)
        except (Exception, SystemExit) as error:
            if builder:
                builder.communicate()
            return 1, out + [f"the wiki does not build: {type(error).__name__}: {error}. Fix the table, the wiki "
                             "text or the builder, then run: python pd2rx/tools/check_wiki.py --base origin/main"]
        failures += [f"broken wiki link {link}" for link in broken]
        differences, unmarked = [], []
        if builder is None:
            out.append("the base has no wiki builder: no sections to compare")
        else:
            said = builder.communicate()[0].decode("utf-8", "replace").strip()
            if builder.returncode:
                out.append("the base's wiki does not build, so no sections are compared: " + said.splitlines()[-1])
            else:
                differences = compared(json.loads((work / "base-out/content.json").read_text(encoding="utf-8")),
                                       json.loads(db.dump(built)))
        if sync and builder is not None:
            shown = marks.active(marks.load(repo), content.load_corrections(repo / mark_wiki.CORRECTIONS))
            marked = {(m["page"], m["section"]) for m in shown}
            unmarked = [f"{w['page']} / {w['section']}" for w in mark_wiki.due(repo, merge_base, work / "marks")
                        if (w["page"], w["section"]) not in marked]
        new = inventory(repo)
        for known in inventory(old):
            new.pop(known, None)
    out += listed(differences)
    if report["flagged"]:
        out += ["corrections that are not applied:"] + [f"  {line}" for line in report["flagged"]]
    missing, notes = uncovered(repo, built, new)
    out += notes
    missing += rules.problems(repo, built, changes)  # adds the register's texts to `built`: nothing compares it after
    stale = [" / ".join(where) for where, _, needs in differences if needs]
    code = [path for path in changes if plugin_code(path)]
    text = [path for path in changes if path.startswith(WIKI_TEXT) and path not in NOT_TEXT]
    none = NO_WIKI.search(check_changelog.git(repo, "log", "--format=%B", f"{base}..HEAD").decode("utf-8"))
    if (stale or code) and not text and not none:
        reasons = []
        if stale:
            reasons.append(f"numbers changed in sections with explanations: {'; '.join(stale)}")
        if code:
            reasons.append(f"player-facing plugin code changed: {', '.join(code[:5])}{', ...' if len(code) > 5 else ''}")
        missing.append(f"{' and '.join(reasons)}. Fix: {FIX}")
    elif stale or code:
        out.append("wiki text: " + (f"changed ({', '.join(text)})" if text else none[0].strip()))
    if sync and unmarked:  # a clean sync writes them itself; this is for one resolved by hand
        failures.append(f"sections this sync changed lack the \"{marks.LABEL}\" mark: {'; '.join(unmarked)}. Fix: run "
                        f"python pd2rx/tools/mark_wiki.py --base {base} and commit {marks.FILE}")
    if sync:
        out += [f"PD2R sync, not blocking (BRODIABLO/Diablo#2069): {line}" for line in missing]
    else:
        failures += missing
    if failures:
        return 1, out + failures
    return 0, out + ["OK: the wiki builds and is up to date with this change"]


def main(argv: list[str] | None = None) -> int:
    parser = argparse.ArgumentParser(description=__doc__, formatter_class=argparse.RawDescriptionHelpFormatter)
    parser.add_argument("--base", help="ref the PR targets, e.g. origin/main (default: origin/$GITHUB_BASE_REF)")
    parser.add_argument("--repo", type=Path, default=REPO)
    parser.add_argument("--wiki", type=Path, help="pd2rX-wiki checkout (default: $PD2RX_WIKI_CHECKOUT)")
    args = parser.parse_args(argv)
    base = args.base or (f"origin/{os.environ['GITHUB_BASE_REF']}" if os.environ.get("GITHUB_BASE_REF") else None)
    if not base:
        print("OK: not a pull request, nothing to check")
        return 0
    wiki = args.wiki or os.environ.get("PD2RX_WIKI_CHECKOUT")
    wiki = Path(wiki) if wiki and Path(wiki, ".git").exists() else None
    code, lines = run(args.repo, base, wiki)
    for line in lines:
        print(line)
    if code:
        print("FAIL wiki check")
    return code


if __name__ == "__main__":
    sys.stdout.reconfigure(errors="backslashreplace")
    sys.exit(main())
