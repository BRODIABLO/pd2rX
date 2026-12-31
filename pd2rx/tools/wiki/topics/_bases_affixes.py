"""Shared by this group's topics."""

import re

import item_database as db

from .. import markup, source


def missing(context, *tables):
    """True on a partial data folder, as the wiki tests build; the topic then has no page."""
    folder = context.gen.tables.root / db.DATA / "global/excel"
    return not all((folder / f"{name}.txt").exists() for name in tables)


def empty(ident, title):
    return {"id": ident, "title": title, "kind": "tables", "pages": [],
            "all_page": {"id": f"All {title}", "title": f"All {title}", "wiki_page": "MediaWiki:Sidebar",
                         "sections": []}}


def unlisted(context, page):
    """True when the imported text's checkout lacks this group's wiki page, as the wiki tests' small one does."""
    return context.checkout is not None and page not in source.origins(context.checkout, context.pin)


def table_lines(match):
    """A wiki table as its caption and one list item per row: "Head cell: Head cell, ..."; a "-" cell is left out."""
    caption, rows = [], [[]]
    for line in match[0].split("\n")[1:-1]:
        if line.startswith("|+"):
            caption.append(line[2:].strip())
        elif line.startswith("|-"):
            rows.append([])
        else:
            rows[-1] += [markup.plain(cell) for cell in re.split(r"!!|\|\|", line[1:])]
    head, *body = [row for row in rows if row]
    found = []
    for first, *cells in body:
        named = [f"{name} {cell}" if len(head) > 2 else cell
                 for name, cell in zip(head[1:], cells) if cell not in ("-", "\u2013", "\u2014")]
        found.append(f"* {head[0]} {first}: {', '.join(named)}")
    return "\n".join(caption + found)


def lines(body):
    """[(depth, text)] of a section's wikitext; depth 0 is a paragraph. Notes, templates and formulas are left out."""
    body = re.sub(r"<noinclude>.*?</noinclude>|<math>.*?</math>|\{\{[^{}]*\}\}|__TOC__", "", body, flags=re.S)
    body = re.sub(r"^\{\|.*?^\|\}", table_lines, body, flags=re.S | re.M)
    found = []
    for line in map(markup.plain, body.split("\n")):
        words = line.lstrip("*;: ").strip()
        if words:
            found.append((len(line) - len(line.lstrip("*")), words))
    return found


def intro(context, page, sections, closing):
    """The wiki's explanations, [(heading, wikitext)], and the heading that the tables of the page stand under."""
    found = []
    for heading, body in sections:
        blocks = [{"depth": depth, **context.notes(page, heading, [words])[0]}
                  for depth, words in lines(context.corrected(page, heading, body))]
        found.append({"heading": heading, "blocks": blocks})
    return found + [{"heading": closing, "blocks": []}]
