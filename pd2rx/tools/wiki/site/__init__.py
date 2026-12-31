"""Render the website from the content file alone; pictures come from files pd2rX ships.

A page group's topic names its `kind`; the module of that name here draws the entries of that kind.
"""

import json
from html import escape
from importlib import import_module
from pathlib import Path

from .. import marks
from . import icons
from .page import Page, file_name, menu_items, next_note, shell, text_blocks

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
        if entry.get("checking"):  # the first part is the entry's heading
            page.parts.insert(start + 1, f'<p class="chk">{marks.LABEL}</p>')


def removed_note(page, found, built_from):
    """Name what the latest release has on this page and this build does not."""
    for name in (built_from or {}).get("removed", {}).get(found["id"], []):
        page.add(next_note(f"{name} is removed."))


def introduction(page, renderer, found):
    """The wiki's sections before the entries; the last one is the heading the entries stand under."""
    for section in found.get("imported_intro") or [{"heading": found["title"], "blocks": []}] * (renderer.HEADING == 3):
        page.heading(2, section["heading"])
        page.add(text_blocks(section["blocks"]))


def topic_pages(topic, others, pictures, built):
    """[(id, Page)] of one topic."""
    renderer, out = renderer_of(topic["kind"]), []
    every = topic["all_page"]
    for found in topic["pages"]:
        page = Page(found["title"], [found["wiki_page"]])
        siblings = [f'<a href="{file_name(p["id"])}">{escape(p["label"])}</a>' for p in others if p is not found]
        siblings.append(f'<a href="{file_name(every["id"])}">{escape(every["title"])}</a>')
        introduction(page, renderer, found)
        entries(page, renderer, found, pictures)
        removed_note(page, found, built)
        page.parts[:0] = [f'<p>This page lists all {escape(found["title"])}. See also: {", ".join(siblings)}.</p>',
                          renderer.key(found["entries"]), page.contents()]
        out.append((found["id"], page))
    return out


def all_page(spec, topics, pictures, built_from):
    """The page that holds every page of its topics; a section without a page yet is dimmed."""
    built = {found["label"]: (topic, found) for topic in topics for found in topic["pages"]}
    page = Page(spec["title"], [spec["wiki_page"]] + [f["wiki_page"] for _, f in built.values()])
    for label in spec["sections"]:
        if label in built:
            topic, found = built[label]
            renderer = renderer_of(topic["kind"])
            page.heading(1, label)
            introduction(page, renderer, found)
            entries(page, renderer, found, pictures)
            removed_note(page, found, built_from)
    files = {label: file_name(found["id"]) for label, (_, found) in built.items()}
    listed = menu_items([{"target": label, "label": label} for label in spec["sections"]], files)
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
        groups.setdefault(topic["all_page"]["id"], []).append(topic)
    for topics in groups.values():
        spec, every = topics[0]["all_page"], {}
        others = [page for topic in topics for page in topic["pages"]]
        for topic in topics:
            pictures = {}
            if "icons" in topic:
                sheet = (Path(root) / topic["icons"]["sprite"]).read_bytes()
                for entry in (e for page in topic["pages"] for e in page["entries"]):
                    name = f'img/{topic["id"]}-{entry["icon_frame"]}.png'
                    out[name] = icons.cut(sheet, topic["icons"]["frames"], entry["icon_frame"])
                    pictures[entry["name"]] = name
            every.update(pictures)
            pages += [(file_name(key), page, False) for key, page in topic_pages(topic, others, pictures, built)]
        pages.append((file_name(spec["id"]), all_page(spec, topics, every, built), True))
    files = {name.removesuffix(".html").replace("_", " "): name for name, _, _ in pages} | {"mainpage": "index.html"}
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
