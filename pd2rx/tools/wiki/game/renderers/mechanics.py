"""The in-game pages of the `mechanics` kind: the wiki's text and then our tables, both drawn as prose.

A nested list draws like its parent: the prose list has one level."""

from . import prose


def page(font, topic, page):
    entries = [{**entry, "blocks": entry.get("imported", {}).get("blocks", []) + entry["blocks"]}
               for entry in page["entries"]]
    return prose.page(font, topic, {**page, "entries": entries})
