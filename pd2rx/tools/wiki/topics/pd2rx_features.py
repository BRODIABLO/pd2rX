"""pd2rX's own features, Main Page, FAQ, Links, Credits and patch notes (BRODIABLO/Diablo#2078).

The pages are prose files in `pd2rx/wiki/pages/pd2rx-features/`, one per page and named after it. An entry is one "##"
section. `[[links]]` and `[address label]` stay in the text for the renderers; HTML comments are evidence and are removed
here, so they reach neither the content file nor a page.
"""

import re
from pathlib import Path

from .. import pd2r, source

ORDER = 800
FOLDER = Path(__file__).resolve().parents[3] / "wiki" / "pages" / "pd2rx-features"
MAIN = "mainpage"  # the menu's "Main Page" entry, in game and on the site
FRONT = "Main_Page"
NEW_ITEMS = "New_pd2rX_Items"  # the items of its sections that pd2rX added have the mark
ALL_ID = "All pd2rX Pages"
LINK = re.compile(r"\[\[([^\]|]+)(?:\|([^\]]*))?\]\]")
ITEM = re.compile(r"(-|\d+\.) +(.*)")


def parse(text):
    """(title, [{name, level, blocks}]) of one prose file; the text before the first "##" has level 0."""
    text = re.sub(r"(?ms)^<!--.*?-->[ \t]*\n", "", text.replace("\r\n", "\n"))
    text = re.sub(r"(?s)[ \t]*<!--.*?-->", "", text)
    title, entries, last = "", [], None
    for line in (line.strip() for line in text.split("\n")):
        heading = re.fullmatch(r"(#{1,3}) +(.*)", line)
        item = ITEM.match(line)
        kind = "table" if line.startswith("|") else ("ul" if item[1] == "-" else "ol") if item else "p"
        if not line:
            last = None
        elif heading and len(heading[1]) == 1:
            title, last = heading[2], None
            entries.append({"name": title, "level": 0, "blocks": []})
        elif heading and len(heading[1]) == 2:
            entries.append({"name": heading[2], "level": 2, "blocks": []})
            last = None
        elif heading:
            entries[-1]["blocks"].append({"type": "h3", "text": heading[2]})
            last = None
        else:
            if not (last and last["type"] == kind):
                last = {"type": kind, **({"rows": []} if kind == "table" else {"items": []} if item else {"text": ""})}
                entries[-1]["blocks"].append(last)
            if kind == "table":
                if not re.fullmatch(r"[|\s:-]+", line):
                    last["rows"].append([cell.strip() for cell in re.split(r"\|(?![^\[]*\]\])", line.strip("|"))])
            elif item:
                last["items"].append(item[2])
            else:
                last["text"] = f"{last['text']} {line}".strip()
    return title, [entry for entry in entries if entry["blocks"] or entry["level"]]


def added(text):
    """The "##" headings of the New pd2rX Items page whose comment says pd2rX added them, and not PD2R."""
    sections = re.split(r"(?m)^## +", text.replace("\r\n", "\n"))[1:]
    return {part.split("\n", 1)[0].strip() for part in sections if "<!-- added by: pd2rX" in part}


def marked(entry):
    """The entry with the "new" mark after each item's name: a list item's bold lead, a table row's first cell."""
    for block in entry["blocks"]:
        if block["type"] == "ul":
            block["items"] = [re.sub(r"^(\*\*[^*]+\*\*)", lambda m: m[1] + pd2r.NEW, item) for item in block["items"]]
        for row in block.get("rows", ())[1:]:
            row[0] += pd2r.NEW


def texts(entry):
    """Every text of an entry that can hold a link."""
    for block in entry["blocks"]:
        yield from block.get("items", ())
        yield from (cell for row in block.get("rows", ()) for cell in row)
        yield block.get("text", "")


def linked(entry, built):
    """{link target: [the site's page id, the in-game page id] or None while no page has it}."""
    return {target.strip(): built.get(target.strip()) for text in texts(entry) for target, _label in LINK.findall(text)}


def other_pages(context):
    """{link target: [site id, in-game id]} of the pages the other topics build, asked from their modules."""
    from .. import content  # content reads this folder while it is imported
    found = {}
    for module in content.topic_list():
        if module.__name__ == __name__:
            continue
        topic = module.build(content.Context(context.gen.tables.root, context.entries, context.checkout, context.pin))
        found.update({page["id"]: [page["id"], page["id"]] for page in topic["pages"]})
        if "all_page" in topic and topic["pages"]:  # in game an "All ..." page is its first page
            found.setdefault(topic["all_page"]["id"], [topic["all_page"]["id"], topic["pages"][0]["id"]])
    return found


def build(context):
    files = {path.stem: parse(path.read_text(encoding="utf-8")) for path in sorted(FOLDER.glob("*.md"))}
    # a tree without the prose files (the builder's own test repositories copy only the tools) has no pages
    front = (FOLDER / f"{FRONT}.md")
    order = [target.strip() for target, _label in LINK.findall(front.read_text(encoding="utf-8"))] if files else []
    names = sorted(files, key=lambda stem: (stem != FRONT, order.index(stem.replace("_", " "))
                                            if stem.replace("_", " ") in order else len(order), stem))
    labels = {stem: stem.replace("_", " ") for stem in names}
    ids = {stem: MAIN if stem == FRONT else labels[stem] for stem in names}
    own = {labels[stem]: [ids[stem], ids[stem]] for stem in names}
    own.update({ALL_ID: [ALL_ID, ids[name]] for name in names[:1]})
    built = other_pages(context) | own
    known = {} if context.checkout is None else source.origins(context.checkout, context.pin)
    pages = []
    for stem in names:
        title, entries = files[stem]
        ours = added((FOLDER / f"{stem}.md").read_text(encoding="utf-8")) if stem == NEW_ITEMS else set()
        for entry in entries:
            entry["links"], entry["corrections"] = linked(entry, built), []
            if entry["name"] in ours:
                marked(entry)
        # the builder wants a wiki page for every page: the one of the same name, which this page replaces
        for entry in entries:
            entry["front"] = stem == FRONT
        wiki_page = labels[stem] if labels[stem] in known else "Main Page"
        pages.append({"id": ids[stem], "title": title, "label": labels[stem], "wiki_page": wiki_page, "entries": entries})
    every = {"id": ALL_ID, "title": ALL_ID, "wiki_page": "Main Page",
             "sections": [labels[stem] for stem in names if stem != FRONT]}
    return {"id": "pd2rx-features", "title": "pd2rX Features", "kind": "prose", "all_page": every, "pages": pages}
