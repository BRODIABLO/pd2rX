"""Cube recipe entries: one or more tables of a group, then the wiki's checked notes."""

from html import escape

from .page import new_mark, notes

HEADING = 2


def key(entries):
    return ""


def order(entries):
    return entries


def cell(value):
    return "<br>".join(map(escape, [value] if isinstance(value, str) else value))


def table(found):
    head = "".join(f"<th>{escape(name)}</th>" for name in found["head"])
    body = "".join("<tr>" + "".join(f"<td>{cell(value)}</td>" for value in row) + "</tr>" for row in found["rows"])
    markup = f'<table class="wt"><tr>{head}</tr>{body}</table>'
    # A wide table scrolls; one of two or three columns wraps its text instead.
    return f'<div class="scroll">{markup}</div>' if len(found["head"]) > 3 else markup


def render(page, entry, icon):
    page.heading(HEADING, entry["name"], entry=True)
    for found in entry["tables"]:
        if found["title"]:
            page.add(f'<p><b>{escape(found["title"])}</b>{new_mark(found)}</p>')
        elif new_mark(found):
            page.add(f"<p>{new_mark(found)}</p>")
        page.add(table(found))
    page.add(notes(entry))
