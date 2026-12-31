"""One finished page: its headings with their anchors and Contents, and the shell every page shares."""

import re
from html import escape

from .. import pd2r

UNCHECKED = ' class="unc" title="From the PD2 wiki, not checked"'
CORRECTED = ' class="fix" title="Corrected for pd2rX"'


EXPLAINED = (' <span class="pd2rx">[New in pd2rX]</span> and <span class="pd2rx">[Changed in pd2rX]</span> compare '
             'this page with PD2R, the mod pd2rX builds on.')


def marked(body):
    """`body` with every pd2r token in words."""
    def words(m):
        said = "New in pd2rX" if m[1] is None else "Changed in pd2rX" + (f" - PD2R: {m[1]}" if m[1] else "")
        return f' <span class="pd2rx">[{said}]</span>'
    return pd2r.TOKEN.sub(words, body)


def new_mark(item):
    """The token of an entry, variant, row or table that PD2R lacks."""
    return pd2r.NEW if item.get("pd2r_new") else ""


def rule_lines(item):
    """The register's words about an entry or a page (`wiki/rules.py`), each with its mark's token."""
    return "".join(f"<p>{escape(said)}</p>" for said in item.get("rules", []))


def fact_mark(item, name, show=str):
    """The token of a number or list that PD2R gives otherwise."""
    facts = item.get("pd2r_facts", {})
    if name not in facts:
        return ""
    return pd2r.was("none" if facts[name] is None else escape(show(facts[name])))


def next_release(released):
    """The mark of a value that is not in the latest release, with the released value; None when it has none."""
    was = "not in it" if released is None else f"released: {escape(str(released))}"
    return f' <span class="next">next release, {was}</span>'


def next_note(text):
    return f'<p class="next">next release: {escape(text)}</p>'


def footer(built):
    if not built:
        return ""
    release = built["release"]
    marked = (f'the latest release is {escape(release)}; values marked "next release" differ from it' if release else
              'pd2rX has no release yet, so nothing is marked "next release"')
    return f'Built from pd2rX commit {escape(built["commit"])}; {marked}. '


def file_name(page_id):
    return re.sub(r"[^\w()-]+", "_", page_id) + ".html"


class Page:
    """A page's body under construction. Contents and search entries come from its headings."""

    def __init__(self, title, sources, files=None):
        self.title = title
        self.sources = [source for source in sources if source]  # the wiki pages its text comes from
        self.files = files or {}  # {page id: file name} of every page, for a renderer's links
        self.parts, self.headings, self.used = [], [], {}

    def add(self, *parts):
        self.parts += parts

    def heading(self, level, text, entry=False):
        """A heading with its own anchor; a name used twice on the page gets _2, as on the wiki."""
        base = re.sub(r"\s+", "_", text).replace("'", "")
        self.used[base] = self.used.get(base, 0) + 1
        anchor = base if self.used[base] == 1 else f"{base}_{self.used[base]}"
        self.headings.append((level, text, anchor, entry))
        self.add(f'<h{level} id="{escape(anchor)}">{escape(text)}</h{level}>')

    def contents(self):
        """The numbered Contents box, nested by heading level."""
        out, stack = [], []  # stack: [heading level, number of its last entry]
        for level, text, anchor, _ in self.headings:
            while stack and stack[-1][0] > level:
                stack.pop()
                out.append("</li></ul>")
            if stack and stack[-1][0] == level:
                stack[-1][1] += 1
                out.append("</li>")
            else:
                stack.append([level, 1])
                out.append("<ul>")
            number = ".".join(str(n) for _, n in stack)
            out.append(f'<li><a href="#{escape(anchor)}">{number} &nbsp;{escape(text)}</a>')
        out += ["</li></ul>"] * len(stack)
        return f'<details class="toc" open><summary>Contents</summary>{"".join(out)}</details>' if out else ""


def mark(item):
    """The look of an imported statement: dimmed until it is checked, green when we corrected it."""
    return UNCHECKED if not item.get("checked", True) else CORRECTED if item.get("corrected") else ""


def text_blocks(blocks):
    """Paragraphs (depth 0) and nested lists from [{depth, text}]."""
    out, open_lists = [], []  # open_lists: the depth of every open list
    for block in blocks:
        while open_lists and open_lists[-1] > block["depth"]:
            open_lists.pop()
            out.append("</li></ul>")
        text, look = escape(block["text"]), mark(block)
        if not block["depth"]:
            out.append(f"<p{look}>{text}</p>")
        elif open_lists and open_lists[-1] == block["depth"]:
            out.append(f"</li><li{look}>{text}")
        else:
            open_lists.append(block["depth"])
            out.append(f"<ul><li{look}>{text}")
    return "".join(out + ["</li></ul>"] * len(open_lists))


def notes(entry):
    """The wiki's notes with our corrections; an entry the wiki lacks shows our own statements in their place."""
    if "imported" not in entry:
        return "".join(f'<p>{escape(c["text"])}</p>' for c in entry.get("corrections", []))
    out = []
    for note in entry.get("imported", {}).get("notes", []):
        why = next((c["why"] for c in entry["corrections"] if c["text"] in note["text"]), "")
        out.append(f'<p class="fix" title="{escape(why)}">{escape(note["text"])} (corrected for pd2rX)</p>'
                   if note["corrected"] else f'<p{mark(note)}>{escape(note["text"])}</p>')
    return "".join(out)


def changelog(entry):
    groups = entry.get("imported", {}).get("changelog", [])
    body = "".join(f'<p>{escape(g["title"])}:</p><ul>' + "".join(f"<li>{escape(x)}</li>" for x in g["lines"]) + "</ul>"
                   for g in groups)
    return f'<details class="log"><summary>Changelog</summary>{body}</details>' if body else ""


def menu_items(entries, files):
    """List items; an entry whose page is not built yet is dimmed."""
    return "".join(f'<li><a href="{files[x["target"]]}">{escape(x["label"])}</a></li>' if x["target"] in files else
                   f'<li><span class="no" title="Not built yet">{escape(x["label"])}</span></li>' for x in entries)


def shell(page, name, imported, files, built=None):
    """The whole HTML document of `page`."""
    side = "".join(("" if g["title"] == "Navigation" else f'<h3>{escape(g["title"])}</h3>')
                   + f'<ul>{menu_items(g["entries"], files)}</ul>' for g in imported["menu"])
    sources = [(title, imported["sources"][title]) for title in page.sources]
    tab = f'<a href="{escape(sources[0][1]["url"])}">PD2 Wiki Page</a>' if sources else ""
    links = ", ".join(f'<a href="{escape(s["url"])}">{escape(title.replace("_", " "))}</a> (revision {s["revision"]}, '
                      f'{s["changed"]})' for title, s in sources)
    adapted = f""" Text and layout are adapted from the Project Diablo 2 \
Wiki: {links}. The adapted text is available under <a href="{escape(imported["license_url"])}">\
{escape(imported["license"])}</a>, with changes for pd2rX.""" if sources else ""
    body = marked("".join(page.parts))
    explained = EXPLAINED if 'class="pd2rx"' in body else ""
    return f"""<!doctype html>
<html lang="en"><head><meta charset="utf-8"><meta name="viewport" content="width=device-width, initial-scale=1">
<title>{escape(page.title)} - pd2rX Wiki</title><link rel="stylesheet" href="style.css"></head><body>
<div id="top"><button id="mbtn">Menu</button><div class="tabs"><a class="on" href="{name}">Page</a>\
{tab}</div><div id="search">\
<input placeholder="Search pd2rX Wiki" aria-label="Search"><div id="hits"></div></div></div>
<nav id="side"><a id="logo" href="index.html">pd2rX</a>{side}</nav>
<main><h1>{escape(page.title)}</h1>{body}</main>
<div id="foot">{footer(built)}Numbers come from pd2rX's game tables unless marked.{explained}{adapted} pd2rX is not affiliated with the Project Diablo 2 team or wiki.</div>
<script src="search.js"></script><script src="site.js"></script></body></html>
"""
