"""The in-game pages of the `warlock_skills` kind."""

from ...site.warlock_skills import view
from .. import pages


def page(font, topic, page):
    title = f"Warlock - {page['title']}"
    column = pages.skill_page(font, {**page, "entries": [view(e) for e in page["entries"]]}, pages.icon_file(topic))
    column.children.pop(0)  # the key to the colors of imported text, which these pages have none of
    return "Skills", page["label"], title, column
