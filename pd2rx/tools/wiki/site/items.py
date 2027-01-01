"""Unique and set item entries: one box per item with its stat lines."""

from html import escape

from .page import new_mark, notes

HEADING = 2


def key(entries):
    return '<p>Lines in <span class="fix">green</span> are set bonuses.</p>' \
        if any(b["bonuses"] for e in entries for b in e["blocks"]) else ""


def order(entries):
    return entries


def render(page, entry, picture):
    page.heading(HEADING, entry["name"], entry=True)
    for block in entry["blocks"]:
        title = f"<p><b>{escape(block['title'])}</b>{new_mark(block)}</p>" if block["title"] != entry["name"] else ""
        meta = "".join(f"<br>{escape(m)}" for m in block["meta"])[4:]
        stats = "".join(f"<li>{escape(x)}</li>" for x in block["lines"])
        stats += "".join(f'<li class="fix">{escape(x)}</li>' for x in block["bonuses"])
        page.add('<div class="box">', title, f"<p>{meta}</p>" if meta else "", f"<ul>{stats}</ul></div>")
    page.add(notes(entry))
