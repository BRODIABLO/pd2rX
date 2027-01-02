"""Render the website from the content file alone; pictures come from files pd2rX ships.

A page group's topic names its `kind`; the module of that name here draws the entries of that kind.
"""

import json
import re
from html import escape
from importlib import import_module
from pathlib import Path

from .. import marks, menu, pd2r
from . import icons
from .page import Page, file_name, menu_items, new_mark, next_note, rule_lines, shell, text_blocks

ASSETS = ("style.css", "site.js")


def renderer_of(kind, package=__name__, function="render"):
    """The module of a topic kind, one file per kind in `package`; a kind without one stops the build."""
    name = f"{package}.{kind}"
    try:
        found = import_module(name)
    except ModuleNotFoundError as error:
        if error.name != name:
            raise
        found = None
    if not hasattr(found, function):
        raise SystemExit(f"wiki: no renderer for topic kind {kind!r}: {name} needs `{function}`")
    return found


def entries(page, renderer, found, pictures):
    for entry in renderer.order(found["entries"]):
        start = len(page.parts)
        renderer.render(page, entry, pictures.get(entry["name"]))
        page.parts.insert(start + 1, rule_lines(entry))  # the first part is the entry's heading
        if entry.get("checking"):
            page.parts.insert(start + 1, f'<p class="chk">{marks.LABEL}</p>')
        if "row" not in entry:  # a table row says it in its first cell, not on its group's heading
            page.parts[start] = page.parts[start].replace("</h", new_mark(entry) + "</h", 1)
        if entry.get("pd2r_removed"):
            page.add(f'<p>{pd2r.was("")} PD2R also has: {escape("; ".join(entry["pd2r_removed"]))}</p>')


def removed_note(page, found, built_from):
    """Name what the latest release has on this page and this build does not."""
    for name in (built_from or {}).get("removed", {}).get(found["id"], []):
        page.add(next_note(f"{name} is removed."))


def introduction(page, renderer, found):
    """The wiki's sections before the entries; the last one is the heading the entries stand under."""
    page.add(rule_lines(found))  # the page's lead
    for section in found.get("imported_intro") or [{"heading": found["title"], "blocks": []}] * (renderer.HEADING == 3):
        page.heading(2, section["heading"])
        page.add(text_blocks(section["blocks"]))


def topic_pages(topic, others, pictures, built, files=None):
    """[(id, Page)] of one topic; one without an "All" page is prose: no list of siblings, Contents below the lead."""
    renderer, out = renderer_of(topic["kind"]), []
    every = topic.get("all_page")
    if files is None:  # a caller that draws one topic alone
        files = {p["id"]: file_name(p["id"]) for p in [*others, *topic["pages"], *([every] if every else [])]}
    for found in topic["pages"]:
        page = Page(found["title"], [found.get("wiki_page")], files)
        introduction(page, renderer, found)
        entries(page, renderer, found, pictures)
        removed_note(page, found, built)
        contents = page.contents() if found.get("toc", True) else ""
        if every:
            siblings = [f'<a href="{files[p["id"]]}">{escape(p["label"])}</a>' for p in others if p is not found]
            siblings.append(f'<a href="{files[every["id"]]}">{escape(every["title"])}</a>')
            page.parts[:0] = [f'<p>This page lists all {escape(found["title"])}. See also: {", ".join(siblings)}.</p>',
                              renderer.key(found["entries"]), contents]
        else:
            lead = next((i for i, part in enumerate(page.parts) if re.match(r"<h\d", part)), len(page.parts))
            page.parts.insert(lead, contents)
            page.parts.insert(0, renderer.key(found["entries"]))
        out.append((found["id"], page))
    return out


def all_page(spec, topics, pictures, built_from, files=None):
    """The page that holds every page of its topics; a section without a page yet is dimmed."""
    built = {found["label"]: (topic, found) for topic in topics for found in topic["pages"]}
    if files is None:
        files = {found["id"]: file_name(found["id"]) for _, found in built.values()}
    page = Page(spec["title"], [spec.get("wiki_page")] + [f.get("wiki_page") for _, f in built.values()], files)
    for label in spec["sections"]:
        if label in built:
            topic, found = built[label]
            renderer = renderer_of(topic["kind"])
            page.heading(1, label)
            introduction(page, renderer, found)
            entries(page, renderer, found, pictures)
            removed_note(page, found, built_from)
    singles = {label: files[found["id"]] for label, (_, found) in built.items()}
    listed = menu_items([{"target": label, "label": label} for label in spec["sections"]], singles)
    keys = [renderer_of(kind).key([e for t in topics if t["kind"] == kind for f in t["pages"] for e in f["entries"]])
            for kind in dict.fromkeys(topic["kind"] for topic in topics)]
    page.parts[:0] = [f'<p>This page holds {escape(spec["title"])} in one place. Single pages:</p><ul>{listed}</ul>',
                      *keys, page.contents()]
    return page


def main_page(menu, files):
    page = Page("Main Page", ["Main Page", "MediaWiki:Sidebar"])
    page.add('<div class="welcome"><p><b>Welcome to the pd2rX Wiki!</b></p><p>Dimmed pages are not built yet.</p></div>',
             '<div class="home">', *(f'<div><h3>{escape(g["title"])}</h3><ul>{menu_items(g["entries"], files)}</ul></div>'
                                     for g in menu if g["title"] != "Navigation"), "</div>")
    return page


def search_index(pages):
    """[[name, address]]: every page, then every entry; a name on several pages says which."""
    found = [[page.title, name] for name, page, _ in pages]
    places = [(text, page.title, f"{name}#{anchor}") for name, page, whole in pages if not whole
              for _, text, anchor, entry in page.headings if entry]
    names = [text for text, _, _ in places]
    return found + [[f"{text} ({title})" if names.count(text) > 1 else text, address]
                    for text, title, address in places]


def render(content, root):
    """{file name: bytes} of the whole site."""
    imported = content["imported_text"]
    if imported is None:
        raise SystemExit("wiki site: the content file has no imported wiki text; build it with --wiki")
    out, pages, groups = {}, [], {}
    built = content.get("built_from")
    for topic in content["topics"]:
        groups.setdefault(topic.get("all_page", {}).get("id"), []).append(topic)
    # every page's file name, known before any page is drawn so that a renderer can link to it
    ids = [page["id"] for topic in content["topics"] for page in topic["pages"]]
    ids += [key for key, topics in groups.items() if key and any(topic["pages"] for topic in topics)]
    files = {key: file_name(key) for key in ids}
    own_front = "mainpage" in files
    files["mainpage"] = "index.html"
    for entry, target in menu.ALIASES.items():
        if target in files:
            files.setdefault(entry, files[target])
    for topics in groups.values():
        spec, every = topics[0].get("all_page"), {}
        others = [page for topic in topics for page in topic["pages"]]
        if not others:  # a cut-down tree has no page of this group: no "All" page, and the menu dims it
            continue
        for topic in topics:
            pictures = {}
            for entry in (e for page in topic["pages"] for e in page["entries"]):
                sheet = entry.get("icons") or topic.get("icons")  # an entry's own sheet goes first
                if not sheet:
                    continue
                stem = Path(entry["icons"]["sprite"]).stem if "icons" in entry else topic["id"]
                frame = entry.get("icon_frame", 0)
                name = f"img/{stem}-{frame}.png"
                out[name] = icons.cut((Path(root) / sheet["sprite"]).read_bytes(), sheet["frames"], frame)
                pictures[entry["name"]] = name
            every.update(pictures)
            pages += [(files[key], page, False) for key, page in topic_pages(topic, others, pictures, built, files)]
        if spec:
            pages.append((files[spec["id"]], all_page(spec, topics, every, built, files), True))
    if not own_front:
        pages.insert(0, ("index.html", main_page(imported["menu"], files), True))
    for name, page, _ in pages:
        out[name] = shell(page, name, imported, files, built).encode("utf-8")
    out["search.js"] = f"const INDEX = {json.dumps(search_index(pages), ensure_ascii=False)};\n".encode("utf-8")
    for name in ASSETS:
        out[name] = (Path(__file__).parent / name).read_text(encoding="utf-8").encode("utf-8")
    return out


def write(content, root, folder):
    """Write the site into `folder`; pages and pictures of an earlier build there are removed first."""
    files = render(content, root)
    for old in [*folder.glob("*.html"), *folder.glob("img/*.png")]:
        old.unlink()
    (folder / "img").mkdir(parents=True, exist_ok=True)
    for name, data in files.items():
        (folder / name).write_bytes(data)
    return sorted(files)
