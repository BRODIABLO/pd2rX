"""What the website's values are next to the latest pd2rX release (BRODIABLO/Diablo#2068).

`mark` compares the content file with one built from the release's tables and notes on each value what the release
has. `built_from` in the content file holds the release, the commit and the entries only the release has.
"""

import subprocess
import tempfile
from pathlib import Path

from . import content, markup, snapshot
from .site.runewords import kinds

REPOSITORY = "BRODIABLO/pd2rX"
FACTS = ("required_level", "sockets", "runes", "description")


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
    return {(topic["id"], page["id"], entry["name"]): entry
            for topic in built["topics"] for page in topic["pages"] for entry in page["entries"]}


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


def mark_entry(entry, old):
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
    if was:
        entry["released_facts"] = was
    if gone:
        entry["released_only"] = gone


def mark(built, released):
    """Note on `built` what differs from `released`; returns {page id: [names only the release has]}."""
    old = entries(released)
    for where, entry in entries(built).items():
        if where in old:
            mark_entry(entry, old.pop(where))
        else:
            entry["released_new"] = True
    removed = {}
    for _, page, name in old:
        removed.setdefault(page, []).append(name)
    return removed


def add(built, root, tag):
    """Fill `built_from` and, when there is a release `tag`, mark every value that differs from it."""
    built["built_from"] = {"commit": commit(root), "release": tag, "removed": {}}
    if tag is None:
        return
    with tempfile.TemporaryDirectory(prefix="pd2rx-release-") as folder:
        released, _ = content.build(snapshot.unpack(Path(root), tag, Path(folder)), [])
    built["built_from"]["removed"] = mark(built, released)
