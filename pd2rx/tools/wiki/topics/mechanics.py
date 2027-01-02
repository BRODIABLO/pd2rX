"""Game Mechanics, Breakpoints and General Changes (BRODIABLO/Diablo#2077).

An entry is one section of a page, up to the next heading. Its `blocks` come from pd2rX's tables, so a build without the
wiki text has them; `imported.blocks` is the wiki's text with our corrections.
"""

from . import _mechanics_tables as reshaped
from . import _mechanics_wikitext as wikitext
from . import pd2rx_features

ORDER = 700  # place among the topics
INTRO = "Introduction"  # the name corrections use for the text before the first heading
ZONES = ("Abaddon", "Pit of Acheron", "Infernal Pit")
# Game Mechanics passes the 1,000 widgets an in-game page may hold, and Breakpoints is far deeper than a page can be
# read: both split at the wiki's own sections. {wiki page: [(our page, its first section, the heading of that section
# it starts at, or None for the whole section)]}
SPLITS = {
    "Game Mechanics": [("Game Mechanics 2", "Open Wounds", None)],
    "Breakpoints": [("Wereform", "Wereform", None), ("OSkill Wereform", "OSkill Wereform", None),
                    ("OSkill Wereform 2", "OSkill Wereform", "Paladin weapon thresholds"),
                    ("Thresholds", "Attack Speed Thresholds", None)],
}
PAGES = ("General Changes", "Game Mechanics", "Game Mechanics 2", "Breakpoints",
         *(name for name, _section, _heading in SPLITS["Breakpoints"]))
# headings of the wiki that name PD2 for what pd2rX does today
RENAMED = {"What's different in PD2?": "What's different from LoD?",
           "How does PD2 compare to LoD?": "Drop rates compared with LoD"}
ALL_PAGE = {"id": "All Mechanics", "title": "All Mechanics pages", "wiki_page": "General Changes",
            "sections": list(PAGES)}


def density(context):
    """The Hell monster density of the three Act 5 side zones, from levels.txt."""
    found = {row["*StringName"]: row["MonDen(H)"] for row in context.gen.tables.table("levels")
             if row["*StringName"] in ZONES}
    return {"type": "table", "rows": [["Zone", "Monster density (Hell)"]] + [[z, found[z]] for z in ZONES if z in found]}


def links_built(context):
    """{link target: [site id, in-game id]} of the pages the wiki's text can name.

    The pd2rX pages come from their file names: building that topic here would build this one again, without end."""
    from .. import content  # content reads this folder while it is imported
    found = {name: [name, name] for name in PAGES}  # this topic's own, not built here: that would be a loop
    found.update({path.stem.replace("_", " "): [path.stem.replace("_", " ")] * 2
                  for path in pd2rx_features.FOLDER.glob("*.md")})
    for module in content.topic_list():
        if module.__name__ in (__name__, pd2rx_features.__name__):
            continue
        topic = module.build(content.Context(context.gen.tables.root, context.entries, context.checkout, context.pin))
        found.update({page["id"]: [page["id"], page["id"]] for page in topic["pages"]})
        if "all_page" in topic and topic["pages"]:  # in game an "All ..." page is its first page
            found.setdefault(topic["all_page"]["id"], [topic["all_page"]["id"], topic["pages"][0]["id"]])
    return found


def shown(found):
    """[heading level] of [(level, has something to draw)]: 0 hides a section. A chapter whose text is all in its
    subsections keeps its heading."""
    out = []
    for number, (level, drawn) in enumerate(found):
        for below, deeper in found[number + 1:]:
            if not level or below <= level:
                break
            drawn = drawn or deeper
        out.append(level if drawn else 0)
    return out


def moved_sections(page):
    """{(wiki page, section name in lower case): our page} of the sections `SPLITS` moves. `page` reads a wiki page."""
    moved = {}
    for title, splits in SPLITS.items():
        text, ours = page(title), None
        for _level, name, _body in wikitext.sections(text) if text else ():
            starting = [our_page for our_page, section, _heading in splits if section == name]
            # a section split inside stands where it starts; what follows it is on its last page
            here, ours = (starting[0], starting[-1]) if starting else (ours, ours)
            if here and name:
                moved[title, name.lower()] = here
    return moved


def entries(context, title, tables):
    """The page's entries. `tables` is {section: [our blocks]}."""
    text = context.page(title)
    if text is None:
        return [{"name": name, "level": 3, "corrections": context.corrections(title, name), "blocks": blocks,
                 "links": {}} for name, blocks in tables.items()]
    out, built, moved = [], links_built(context), moved_sections(context.page)
    for level, name, body in wikitext.sections(text):
        name = name or INTRO
        blocks = wikitext.blocks(wikitext.retarget(context.corrected(title, name, body), moved))
        if title == "Breakpoints":
            blocks = reshaped.compact(name, blocks)
        else:
            blocks = reshaped.upright(blocks)
        ours = tables.get(name, [])
        # a section we left off stays as an entry that draws nothing: its corrections still name it
        entry = {"name": name, "level": level, "corrections": context.corrections(title, name),
                 "blocks": ours, "imported": {"blocks": blocks}}
        if name in RENAMED:
            entry["heading"] = RENAMED[name]
        entry["links"] = pd2rx_features.linked({"blocks": blocks}, built)
        out.append(entry)
    for entry, level in zip(out, shown([(e["level"], bool(e["blocks"] or e["imported"]["blocks"])) for e in out])):
        entry["level"] = level
    return out


def split(title, found):
    """[(page title, its entries)]: the wiki page as the pages we make of it."""
    names, parts, rest = [title], [], list(found)
    for name, section, heading in SPLITS.get(title, ()):
        at = next((i for i, entry in enumerate(rest) if entry["name"] == section), None)
        if at is None:
            continue
        head, tail = rest[:at], rest[at:]
        if heading:  # the section itself splits: it draws on both pages
            blocks = tail[0]["imported"]["blocks"]
            cut = next((i for i, block in enumerate(blocks) if block.get("text") == heading), None)
            if cut is None:
                continue
            head.append({**tail[0], "imported": {"blocks": blocks[:cut]}})
            tail[0] = {**tail[0], "blocks": [], "imported": {"blocks": [reshaped.NOTE, reshaped.WEAPON_NOTE, *blocks[cut:]]}}
        parts.append(head)
        names.append(name)
        rest = tail
    parts.append(rest)
    if len(names) > 1:  # the website's menu lists the first page only: it links the others
        first = parts[0][0]
        links = {"type": "p", "text": " - ".join(f"[[{name}]]" for name in names[1:])}
        blocks = [*first.get("imported", {}).get("blocks", []), links]
        parts[0] = [{**first, "imported": {"blocks": blocks},
                     "links": {**first.get("links", {}), **{name: [name, name] for name in names[1:]}}}, *parts[0][1:]]
    # the builder looks for a correction's section under the wiki page's own title: the first page keeps the names of
    # the sections that moved, as entries that draw nothing
    kept = {entry["name"] for entry in parts[0]}
    parts[0] += [{"name": entry["name"], "level": 0, "blocks": [], "links": {}, "corrections": []}
                 for entry in found if entry["name"] not in kept]
    return list(zip(names, parts))


def build(context):
    pages = []
    # a tree without the table (the builder's own test repositories hold few) has no pages
    if (context.gen.tables.root / "files/data/global/excel/levels.txt").is_file():
        for title, tables in (("General Changes", {"General Balancing": [density(context)]}), ("Game Mechanics", {}),
                              ("Breakpoints", {})):
            found = entries(context, title, tables)
            if found:  # a page of wiki text only has nothing to show in a build without it
                pages += [{"id": name, "title": name, "label": name, "wiki_page": title, "entries": part}
                          for name, part in split(title, found)]
    # without pages, name a wiki page every checkout has: the builder lists all_page's source either way
    all_page = ALL_PAGE if pages else {**ALL_PAGE, "wiki_page": "MediaWiki:Sidebar"}
    return {"id": "mechanics", "title": "Mechanics", "kind": "mechanics", "all_page": all_page, "pages": pages}
