"""What the website's values are next to the latest pd2rX release (BRODIABLO/Diablo#2068).

`mark` compares the content file with one built from the release's tables and notes on each value what the release
has. `built_from` in the content file holds the release, the commit and the entries only the release has.
"""

import subprocess
import tempfile
from pathlib import Path

from . import content, markup, snapshot
from .site.runewords import kinds
from .topics.uniques_sets import ALT_SKIN_LINE

REPOSITORY = "BRODIABLO/pd2rX"
FACTS = ("required_level", "sockets", "runes", "description")
PARTS = ("meta", "lines", "bonuses")  # an item block's lines


def latest(repository=REPOSITORY):
    """The tag of the latest GitHub release; None when there is none. Any other failure stops the build."""
    command = ["gh", "api", f"repos/{repository}/releases/latest", "--jq", ".tag_name"]
    failed = "website: cannot ask GitHub for the latest release ({}); pass --release with a tag, or --release none"
    try:
        result = subprocess.run(command, capture_output=True, text=True, encoding="utf-8")
    except OSError as error:
        raise SystemExit(failed.format(error)) from error
    if result.returncode == 0 and result.stdout.strip():
        return result.stdout.strip()
    if "HTTP 404" in result.stderr:
        return None
    raise SystemExit(failed.format(result.stderr.strip()))


def commit(root):
    """The commit of the checkout `root`, saying when its tables or wiki files differ from it."""
    def git(*args):
        return subprocess.run(["git", "-C", str(root), *args], capture_output=True, text=True)

    head = git("rev-parse", "HEAD")
    if head.returncode:
        return "unknown"
    changed = git("status", "--porcelain", "--", "files/data", "pd2rx/wiki", "pd2rx/tools").stdout.strip()
    return head.stdout.strip()[:12] + (" with uncommitted changes" if changed else "")


def entries(built):
    """{(topic, page, name): the entries of that name}; item and table pages repeat names."""
    found = {}
    for topic in built["topics"]:
        for page in topic["pages"]:
            for entry in page["entries"]:
                found.setdefault((topic["id"], page["id"], entry["name"]), []).append(entry)
    return found


def boxes(entry):
    """The item boxes of an entry; a prose entry's "blocks" are paragraphs, not boxes."""
    return [block for block in entry.get("blocks", []) if "bonuses" in block]


def said(entry):
    """What an item or a table row says, to tell apart the entries of one name."""
    return set(enumerate(entry.get("row", []))) | {
        (block["title"], line) for block in boxes(entry) for part in PARTS for line in block[part]}


def pairs(news, olds):
    """[(new, old)] of the entries of one name, equal ones first, then the most alike; one side may be None."""
    now, then = [said(x) for x in news], [said(x) for x in olds]
    order = sorted(((i, j) for i in range(len(news)) for j in range(len(olds))),
                   key=lambda p: (now[p[0]] != then[p[1]], -len(now[p[0]] & then[p[1]])))
    found, taken = {}, set()
    for i, j in order:
        if i not in found and j not in taken:
            found[i] = j
            taken.add(j)
    return ([(new, olds[found[i]] if i in found else None) for i, new in enumerate(news)]
            + [(None, old) for j, old in enumerate(olds) if j not in taken])


def mark_lines(variant, olds):
    """Each line a release variant lacks gets "released": that variant's line about the same property, or None.

    `olds` are the release's variants of these item classes: more than one when classes that differed became one,
    and each value then names its classes."""
    now = [line["text"] for line in variant["lines"]]
    found, gone = {}, []
    for old in olds:
        on = f" on {kinds(old['types'])}" if len(olds) > 1 else ""
        said = [line["text"] for line in old["lines"]]
        free = [text for text in said if text not in now]
        for number, text in enumerate(now):
            if text not in said:
                was = next((x for x in free if markup.key(x) == markup.key(text)), None)
                if was is not None:
                    free.remove(was)
                found.setdefault(number, []).append(f"{was}{on}" if was else f"none{on}" if on else None)
        gone += [text + on for text in free]
    for number, values in found.items():
        variant["lines"][number]["released"] = ", ".join(values) if values[0] else None
    if gone:
        variant["released_only"] = gone


def mark_synergies(synergies, olds):
    """Each bonus the release says differently gets "released": its words, or None. Returns the bonuses only it has.

    One skill can give several bonuses, so equal words pair first, then equal words without numbers."""
    free = {}
    for old in olds:
        free.setdefault(old["skill"] or old["effect"], []).append(old["effect"])
    left = list(synergies)
    for same in (lambda a, b: a == b, lambda a, b: markup.key(a) == markup.key(b), lambda a, b: True):
        unpaired = []
        for synergy in left:
            said = free.get(synergy["skill"] or synergy["effect"], [])
            was = next((x for x in said if same(x, synergy["effect"])), None)
            if was is None:
                unpaired.append(synergy)
                continue
            said.remove(was)
            if was != synergy["effect"]:
                synergy["released"] = was
        left = unpaired
    for synergy in left:
        synergy["released"] = None
    return [effect if skill == effect else f"{skill}: {effect}" for skill, said in free.items() for effect in said]


def mark_blocks(entry, old):
    """The item boxes of `entry`: a line the release says differently is noted as [number, its words or None] in the
    block's "released", one only the release has in "released_only". Returns the titles of the boxes only it has."""
    was = {block["title"]: block for block in boxes(old)}
    for block in boxes(entry):
        then = was.pop(block["title"], None)
        if then is None:
            block["new"] = True
            continue
        gone = []
        for part in PARTS:
            variant = {"lines": [{"text": text} for text in block[part]]}
            mark_lines(variant, [{"types": [], "lines": [{"text": text} for text in then[part]]}])
            marks = [[number, line["released"]] for number, line in enumerate(variant["lines"]) if "released" in line]
            if marks:
                block.setdefault("released", {})[part] = marks
            gone += variant.get("released_only", [])
        if gone:
            block["released_only"] = gone
    return list(was)


def mark_row(entry, old):
    """A table row: "released_row" holds, per cell, the release's words where they differ, else None."""
    if "row" in entry and entry["row"] != old["row"]:
        entry["released_row"] = [None if a == b else a for a, b in zip(old["row"], entry["row"])]


def drop_unsaid(entry, old):
    """The head leaves the Alternate skin line off an entry whose wiki notes say it. The release is built without the
    wiki text, so its boxes have the line: it is no difference."""
    if any("lternate skin" in note["text"] for note in entry.get("imported", {}).get("notes", [])):
        for block in boxes(old):
            block["meta"] = [line for line in block["meta"] if line != ALT_SKIN_LINE]


def mark_entry(entry, old):
    drop_unsaid(entry, old)
    was = {name: old.get(name) for name in FACTS if name in entry and entry[name] != old.get(name)}
    gone = []
    for variant in entry.get("variants", []):
        olds = [v for v in old["variants"] if set(v["types"]) & set(variant["types"])]
        if not olds:
            variant["new"] = True
            continue
        mark_lines(variant, olds)
        if len(olds) > 1:
            variant["released_split"] = [v["types"] for v in olds]
        elif (olds[0]["types"], olds[0]["excluded"]) != (variant["types"], variant["excluded"]):
            variant["released_types"] = {"types": olds[0]["types"], "excluded": olds[0]["excluded"]}
    kept = {kind for variant in entry.get("variants", []) for kind in variant["types"]}
    dropped = [v["types"] for v in old.get("variants", []) if not kept & set(v["types"])]
    if dropped:
        entry["released_variants"] = dropped
    rows = {row["label"]: row["values"] for row in old.get("rows", [])}
    for row in entry.get("rows", []):
        values = rows.pop(row["label"], None)
        if values is None:
            row["released"] = None
        elif values != row["values"]:
            row["released"] = [None if a == b else a for a, b in zip(values, row["values"])]
    fixed = {row["label"]: row["value"] for row in old.get("fixed", [])}
    for row in entry.get("fixed", []):
        value = fixed.pop(row["label"], None)
        if value != row["value"]:
            row["released"] = value
    gone += [f"{label} (row)" for label in [*rows, *fixed]]
    gone += mark_synergies(entry.get("synergies", []), old.get("synergies", []))
    gone += mark_blocks(entry, old)
    mark_row(entry, old)
    if was:
        entry["released_facts"] = was
    if gone:
        entry["released_only"] = gone


def mark(built, released):
    """Note on `built` what differs from `released`; returns {page id: [names only the release has]}."""
    old, removed = entries(released), {}

    def pair(where, news, olds):
        for entry, then in pairs(news, olds):
            if then is None:
                entry["released_new"] = True
            elif entry is None:  # a removed row's released value is its cells
                name = " | ".join(then["row"]) if "row" in then else where[2]
                removed.setdefault(where[1], []).append(name)
            else:
                mark_entry(entry, then)

    for where, news in entries(built).items():
        pair(where, news, old.pop(where, []))
    for where, olds in old.items():
        pair(where, [], olds)
    return removed


def add(built, root, tag):
    """Fill `built_from` and, when there is a release `tag`, mark every value that differs from it."""
    built["built_from"] = {"commit": commit(root), "release": tag, "removed": {}}
    if tag is None:
        return
    with tempfile.TemporaryDirectory(prefix="pd2rx-release-") as folder:
        released, _ = content.build(snapshot.unpack(Path(root), tag, Path(folder)), [])
    built["built_from"]["removed"] = mark(built, released)
