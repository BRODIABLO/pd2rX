"""Unique and set item entries: one box per item with its stat lines."""

from html import escape

from .page import new_mark, next_note, next_release, notes

HEADING = 2


def key(entries):
    return '<p>Lines in <span class="fix">green</span> are set bonuses.</p>' \
        if any(b["bonuses"] for e in entries for b in e["blocks"]) else ""


def order(entries):
    return entries


def render(page, entry, picture):
    page.heading(HEADING, entry["name"], entry=True)
    if entry.get("released_new"):
        page.add(next_note(f"{entry['name']} is new."))
    for block in entry["blocks"]:
        title = f"<p><b>{escape(block['title'])}</b>{new_mark(block)}</p>" if block["title"] != entry["name"] else ""
        meta = "<br>".join(said(block, "meta"))
        stats = "".join(f"<li>{x}</li>" for x in said(block, "lines"))
        stats += "".join(f'<li class="fix">{x}</li>' for x in said(block, "bonuses"))
        page.add('<div class="box">', title, next_note("this item is new.") if block.get("new") else "",
                 f"<p>{meta}</p>" if meta else "", f"<ul>{stats}</ul>",
                 *(next_note(f"\"{line}\" is removed.") for line in block.get("released_only", [])), "</div>")
    for name in entry.get("released_only", []):
        page.add(next_note(f"{name} is removed."))
    page.add(notes(entry))


def said(block, part):
    """One part's lines, each with its mark when the latest release says it differently."""
    released = dict(block.get("released", {}).get(part, []))
    return [escape(text) + (next_release(released[i]) if i in released else "") for i, text in enumerate(block[part])]
