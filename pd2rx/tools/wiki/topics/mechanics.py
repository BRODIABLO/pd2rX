"""Game Mechanics, Breakpoints and General Changes (BRODIABLO/Diablo#2077).

An entry is one section of a page, up to the next heading. Its `blocks` come from pd2rX's tables, so a build without the
wiki text has them; `imported.blocks` is the wiki's text with our corrections.
"""

from . import _mechanics_wikitext as wikitext
from . import pd2rx_features

ORDER = 700  # place among the topics
ALL_PAGE = {"id": "All Mechanics", "title": "All Mechanics pages", "wiki_page": "General Changes",
            "sections": ["General Changes"]}
INTRO = "Introduction"  # the name corrections use for the text before the first heading
ZONES = ("Abaddon", "Pit of Acheron", "Infernal Pit")


def density(context):
    """The Hell monster density of the three Act 5 side zones, from levels.txt."""
    found = {row["*StringName"]: row["MonDen(H)"] for row in context.gen.tables.table("levels")
             if row["*StringName"] in ZONES}
    return {"type": "table", "rows": [["Zone", "Monster density (Hell)"]] + [[z, found[z]] for z in ZONES if z in found]}


def links_built(context):
    """{link target: [site id, in-game id]} of the pages the wiki's text can name.

    The pd2rX pages come from their file names: building that topic here would build this one again, without end."""
    from .. import content  # content reads this folder while it is imported
    found = {path.stem.replace("_", " "): [path.stem.replace("_", " ")] * 2
             for path in pd2rx_features.FOLDER.glob("*.md")}
    for module in content.topic_list():
        if module.__name__ in (__name__, pd2rx_features.__name__):
            continue
        topic = module.build(content.Context(context.gen.tables.root, context.entries, context.checkout, context.pin))
        found.update({page["id"]: [page["id"], page["id"]] for page in topic["pages"]})
        if "all_page" in topic and topic["pages"]:  # in game an "All ..." page is its first page
            found.setdefault(topic["all_page"]["id"], [topic["all_page"]["id"], topic["pages"][0]["id"]])
    return found


def entries(context, title, tables):
    """The page's entries. `tables` is {section: [our blocks]}."""
    text = context.page(title)
    if text is None:
        return [{"name": name, "level": 3, "corrections": context.corrections(title, name), "blocks": blocks,
                 "links": {}} for name, blocks in tables.items()]
    out, built = [], links_built(context)
    for level, name, body in wikitext.sections(text):
        name = name or INTRO
        blocks = wikitext.blocks(context.corrected(title, name, body))
        ours = tables.get(name, [])
        # a section we left off stays as an entry that draws nothing: its corrections still name it
        entry = {"name": name, "level": level if blocks or ours else 0, "corrections": context.corrections(title, name),
                 "blocks": ours, "imported": {"blocks": blocks}}
        entry["links"] = pd2rx_features.linked({"blocks": blocks}, built)
        out.append(entry)
    return out


def build(context):
    pages = []
    # a tree without the table (the builder's own test repositories hold few) has no pages
    if (context.gen.tables.root / "files/data/global/excel/levels.txt").is_file():
        title = "General Changes"
        found = entries(context, title, {"General Balancing": [density(context)]})
        pages.append({"id": title, "title": title, "label": title, "wiki_page": title, "entries": found})
    # without pages, name a wiki page every checkout has: the builder lists all_page's source either way
    all_page = ALL_PAGE if pages else {**ALL_PAGE, "wiki_page": "MediaWiki:Sidebar"}
    return {"id": "mechanics", "title": "Mechanics", "kind": "mechanics", "all_page": all_page, "pages": pages}
