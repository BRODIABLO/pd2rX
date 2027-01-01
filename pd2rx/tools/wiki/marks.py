"""The "explanation being checked" marks a PD2R sync leaves on the wiki (BRODIABLO/Diablo#2069).

`pd2rx/wiki/checking.json` lists the sections whose numbers a sync changed. A mark holds the fingerprint of our
corrections for its section at the time: it shows while they are unchanged, so editing the text removes it. A text that
is still right is confirmed by deleting the mark's line.
"""

import json
from pathlib import Path

import item_database as db

from . import corrections

FILE = "pd2rx/wiki/checking.json"
LABEL = "explanation being checked"


def written(entries, page, section):
    """The fingerprint of what our corrections say about one section."""
    ours = [e for e in entries if (e.get("page"), e.get("section")) == (page, section)]
    return corrections.fingerprint(json.dumps(ours, sort_keys=True, ensure_ascii=False))


def load(root):
    path = Path(root) / FILE
    return json.loads(path.read_text(encoding="utf-8")) if path.is_file() else []


def dump(found):
    """One mark a line, so two edits of the file rarely conflict."""
    lines = ",\n".join(" " + json.dumps(mark, ensure_ascii=False) for mark in found)
    return f"[\n{lines}\n]\n" if found else "[]\n"


def active(found, entries):
    return [m for m in found if m["text"] == written(entries, m["page"], m["section"])]


def sections(built):
    """{(topic title, page id, entry name or introduction heading): entry}"""
    found = {}
    for topic in built["topics"]:
        for page in topic["pages"]:
            for entry in page["entries"]:
                found[topic["title"], page["id"], entry["name"]] = entry
            for intro in page.get("imported_intro", []):
                found[topic["title"], page["id"], intro["heading"]] = {"imported": intro}
    return found


def numbers(entry):
    """What the tables give an entry: everything but the imported text, our corrections and the wiki comparison."""
    if entry is None:
        return None
    ours = {k: v for k, v in entry.items() if k not in ("imported", "corrections", "icon_frame", "icons", "skill_id", "checking")}
    if "variants" in ours:
        ours["variants"] = [{k: v for k, v in variant.items() if k != "compared"} for variant in ours["variants"]]
    return ours


def built(root, entries):
    """The sections of the tables under `root`, without the imported text."""
    from . import content
    return sections(json.loads(db.dump(content.build(root, entries)[0])))


def due(before, after, old_entries, entries):
    """[{page, section}] of the tables under `after`: new, or with other numbers than under `before`, and whose
    corrections did not change in the same step. Both are built by this builder, so only the tables count."""
    old, new = built(before, old_entries), built(after, entries)
    return [{"page": page, "section": section} for (topic, page, section), entry in sorted(new.items())
            if numbers(entry) != numbers(old.get((topic, page, section)))
            and written(old_entries, page, section) == written(entries, page, section)]


def update(found, more, entries, upstream, sections=None):
    """The marks after a sync: those still open (and in `sections`, the (page, section) that exist), then `more`."""
    keep = {(m["page"], m["section"]): m for m in active(found, entries)
            if sections is None or (m["page"], m["section"]) in sections}
    for where in more:
        page, section = where["page"], where["section"]
        keep[page, section] = {"page": page, "section": section, "text": written(entries, page, section),
                               "upstream": upstream}
    return [keep[key] for key in sorted(keep)]
