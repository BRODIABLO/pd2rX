"""What the website's values are next to the latest pd2rX release (BRODIABLO/Diablo#2068).

`mark` compares the content file with one built from the release's tables and notes on each value what the release
has. `built_from` in the content file holds the release, the commit and the entries only the release has.
"""

import subprocess
import tempfile
from pathlib import Path

from . import content, markup, snapshot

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


def mark_lines(variant, old):
    """Each line the release lacks gets "released": the release's line about the same property, or None."""
    said = [line["text"] for line in old["lines"]]
    now = [line["text"] for line in variant["lines"]]
    free = [text for text in said if text not in now]
    for line in variant["lines"]:
        if line["text"] not in said:
            was = next((text for text in free if markup.key(text) == markup.key(line["text"])), None)
            line["released"] = was
            if was is not None:
                free.remove(was)
    if free:
        variant["released_only"] = free


def mark_entry(entry, old):
    was = {name: old.get(name) for name in FACTS if name in entry and entry[name] != old.get(name)}
    gone = []
    for variant in entry.get("variants", []):
        same = next((v for v in old["variants"] if set(v["types"]) & set(variant["types"])), None)
        if same is None:
            variant["new"] = True
        else:
            mark_lines(variant, same)
            if (same["types"], same["excluded"]) != (variant["types"], variant["excluded"]):
                variant["released_types"] = {"types": same["types"], "excluded": same["excluded"]}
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
    gone += [f"{label} (row)" for label in rows]
    synergies = {s["skill"] or s["effect"]: s["effect"] for s in old.get("synergies", [])}
    for synergy in entry.get("synergies", []):
        effect = synergies.pop(synergy["skill"] or synergy["effect"], None)
        if effect != synergy["effect"]:
            synergy["released"] = effect
    gone += [effect if skill == effect else f"{skill}: {effect}" for skill, effect in synergies.items()]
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
