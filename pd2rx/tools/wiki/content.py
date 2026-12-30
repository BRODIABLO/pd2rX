"""Build the one content file from the tables, our corrections and, optionally, the pinned wiki text.

A page group is one module in `wiki/topics/` with `build(context)`; TOPICS lists them.
"""

import json
import re
from pathlib import Path

import item_database as db

from . import corrections, markup, menu, source
from .properties import Properties
from .topics import druid_elemental, runewords

SCHEMA_VERSION = 1
MENU_PAGE, MAIN_PAGE = "MediaWiki:Sidebar", "Main Page"
TOPICS = (runewords, druid_elemental)


def words(text):
    """The words and numbers of a statement, whatever markup stands between them."""
    return " " + " ".join(re.findall(r"[\w.%~+-]+", markup.plain(text))) + " "


class Context:
    """What a topic reads: the tables, our corrections and the imported text when the checkout is there."""

    def __init__(self, root, entries, checkout, pin):
        self.gen = db.Generator(db.Tables(root))
        self.properties = Properties(self.gen)
        self.entries = entries
        self.checkout, self.pin = checkout, pin
        self.unused = {}  # (page, section): names a "checked" entry gives that no statement has claimed yet
        self.confirmed = {}
        self.report = {"applied": [], "flagged": [], "differences": []}

    def page(self, title):
        return None if self.checkout is None else source.page(self.checkout, self.pin, title)

    def notes(self, page, section, texts):
        """Imported paragraphs, each marked when one of our corrections is in it, and whether it is checked."""
        ours = [e["text"] for e in self.corrections(page, section)]
        found = [(text, any(own in text for own in ours)) for text in texts]
        return [{"text": text, "corrected": fixed, "checked": fixed or self.is_checked(page, section, text, start=True)}
                for text, fixed in found]

    def value_marks(self, page, section, name, statement):
        """{checked, corrected} of a value only the wiki has; `statement` is its name with the value."""
        fixed = any(words(statement) in words(own["text"]) for own in self.corrections(page, section))
        return {"checked": fixed or self.is_checked(page, section, name), "corrected": fixed}

    def is_checked(self, page, section, name, start=False):
        """True when a "checked" entry names this statement: in full, or by its first words when `start`."""
        known = [n for n in self.confirmed.get((page, section), ()) if n == name or (start and name.startswith(n))]
        self.unused.get((page, section), set()).difference_update(known)
        return bool(known)

    def corrections(self, page, section):
        """Our own corrected statements, which stand without the imported text; an empty one only leaves text out."""
        return [{"text": e["text"], "why": e["why"], "source": "pd2rx", "corrected": True}
                for e in self.entries if (e["page"], e["section"]) == (page, section) and e.get("text")]

    def corrected(self, page, section, body):
        """The imported section with the matching corrections applied; the others are reported as flagged."""
        mine = [e for e in self.entries if (e.get("page"), e.get("section")) == (page, section)]
        names, stale = corrections.confirmed(body, [e for e in mine if "checked" in e])
        self.confirmed[page, section], self.unused[page, section] = names, set(names)
        body, applied, flagged = corrections.apply(body, [e for e in mine if "checked" not in e])
        flagged = stale + flagged
        for name, found in (("applied", applied), ("flagged", flagged)):
            self.report[name] += [f"{page} / {section}: {e['why']}" for e in found]
        return body


def imported_text(context, topics):
    """What only the website needs: the menu, and the address and revision of every wiki page used."""
    used = {MENU_PAGE, MAIN_PAGE}
    for topic in topics:
        used |= {topic["all_page"]["wiki_page"], *(page["wiki_page"] for page in topic["pages"])}
    known = source.origins(context.checkout, context.pin)
    missing = sorted(used - set(known))
    if missing:
        raise SystemExit(f"wiki text: index.json at {context.pin} does not list {', '.join(missing)}")
    return {"pin": context.pin, "license": "CC BY-SA 4.0",
            "license_url": "https://creativecommons.org/licenses/by-sa/4.0/",
            "menu": menu.build(context.page(MENU_PAGE)), "sources": {title: known[title] for title in sorted(used)}}


def build(root, entries, checkout=None, pin=None):
    """(content, report) for the tables under `root`; `checkout` adds the imported text's separate layer."""
    context = Context(root, entries, checkout, pin)
    topics = [topic.build(context) for topic in TOPICS]
    seen = {(page["id"], entry["name"]) for topic in topics for page in topic["pages"] for entry in page["entries"]}
    if checkout is None:  # introductions are imported text
        seen |= {(e["page"], e["section"]) for e in entries}
    seen |= {(page["id"], section["heading"]) for topic in topics for page in topic["pages"]
             for section in page.get("imported_intro", [])}
    context.report["flagged"] += [f"{p} / {s}: nothing there is named {name!r}"
                                  for (p, s), names in sorted(context.unused.items()) for name in sorted(names)]
    names = {(e["page"], e["section"]) for e in entries}
    context.report["flagged"] += [f"{p} / {s}: no page or section of that name"
                                  for p, s in sorted(names) if (p, s) not in seen]
    context.report["imported_text"] = "absent" if checkout is None else pin
    context.report["unknown_properties"] = sorted(context.properties.unknown)
    content = {"schema_version": SCHEMA_VERSION,
               "imported_text": None if checkout is None else imported_text(context, topics),
               "topics": topics}
    return content, context.report


def load_corrections(path):
    return json.loads(Path(path).read_text(encoding="utf-8"))
