"""Prose entries: one section of a written page, with its lists, tables and links."""

import re
from html import escape

from .page import file_name

HEADING = 2  # no heading of its own before the entries
MARKUP = re.compile(r"(\[\[[^\]]*\]\]|\[https?://[^\]]*\]|\*\*[^*]+\*\*|\{pd2rX\})")
# The builder puts "This page lists all ..." under every title, which says nothing true about a written page.
STYLE = "<style>main>h1:first-child+p{display:none}.rx{color:#c7b377;border:1px solid;padding:0 3px}</style>"


def key(entries):
    # the Main Page is a list of links under three lines of text: a Contents box would push those lines down
    front = all(entry.get("front") for entry in entries)
    return STYLE + ("<style>.toc{display:none}</style>" if front else "")


def order(entries):
    return entries


def inline(text, links):
    out = []
    for part in MARKUP.split(text):
        if part.startswith("[["):
            target, _, label = part[2:-2].partition("|")
            found, label = links.get(target.strip()), escape(label or target)
            out.append(f'<a href="{file_name(found[0])}">{label}</a>' if found else
                       f'<span class="no" title="Not built yet">{label}</span>')
        elif part.startswith("[http"):
            address, _, label = part[1:-1].partition(" ")
            out.append(f'<a href="{escape(address)}">{escape(label or address)}</a>')
        elif part == "{pd2rX}":
            out.append(' <small class="rx">pd2rX</small>')
        elif part.startswith("**") and len(part) > 4:
            out.append(f"<b>{inline(part[2:-2], links)}</b>")
        else:
            out.append(escape(part))
    return "".join(out)


def table(rows, links):
    cells = lambda row, tag: "".join(f"<{tag}>{inline(cell, links)}</{tag}>" for cell in row)  # noqa: E731
    body = "".join(f"<tr>{cells(row, 'td')}</tr>" for row in rows[1:])
    return f'<div style="overflow-x:auto"><table class="wt"><tr>{cells(rows[0], "th")}</tr>{body}</table></div>'


def render(page, entry, picture):
    links = entry["links"]
    if entry["level"]:
        page.heading(entry["level"], entry["name"], entry=True)
    for block in entry["blocks"]:
        kind = block["type"]
        if kind == "h3":
            page.heading(3, block["text"], entry=True)
        elif kind == "table":
            page.add(table(block["rows"], links))
        elif kind == "p":
            page.add(f"<p>{inline(block['text'], links)}</p>")
        else:
            items = "".join(f"<li>{inline(item, links)}</li>" for item in block["items"])
            page.add(f"<{kind}>{items}</{kind}>")
