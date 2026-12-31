"""Game Mechanics, Breakpoints and General Changes (BRODIABLO/Diablo#2077).

An entry is one section of a page. Its `blocks` come from pd2rX's tables, so a build without the wiki text has them.
"""

ORDER = 700  # place among the topics
ALL_PAGE = {"id": "All Mechanics", "title": "All Mechanics pages", "wiki_page": "General Changes",
            "sections": ["General Changes"]}
ZONES = ("Abaddon", "Pit of Acheron", "Infernal Pit")


def density(context):
    """The Hell monster density of the three Act 5 side zones, from levels.txt."""
    found = {row["*StringName"]: row["MonDen(H)"] for row in context.gen.tables.table("levels")
             if row["*StringName"] in ZONES}
    return {"type": "table", "rows": [["Zone", "Monster density (Hell)"]] + [[z, found[z]] for z in ZONES if z in found]}


def entry(context, page, name, blocks):
    return {"name": name, "level": 2, "corrections": context.corrections(page, name), "blocks": blocks}


def page(context, title, entries):
    return {"id": title, "title": title, "label": title, "wiki_page": title, "entries": entries}


def build(context):
    pages = []
    # a tree without the table (the builder's own test repositories hold few) has no pages
    if (context.gen.tables.root / "files/data/global/excel/levels.txt").is_file():
        title = "General Changes"
        pages.append(page(context, title, [entry(context, title, "Monster Density", [density(context)])]))
    # without pages, name a wiki page every checkout has: the builder lists all_page's source either way
    all_page = ALL_PAGE if pages else {**ALL_PAGE, "wiki_page": "MediaWiki:Sidebar"}
    return {"id": "mechanics", "title": "Mechanics", "kind": "mechanics", "all_page": all_page, "pages": pages}
