"""The in-game pages of the `warlock_skills` kind."""

from ...site.warlock_skills import view
from .. import pages


def page(font, topic, page):
    title = f"Warlock - {page['title']}"
    column = pages.skill_page(font, {**page, "entries": [view(e) for e in page["entries"]]}, pages.icon_file(topic),
                              color_key=False)
    return "Skills", page["label"], title, column
