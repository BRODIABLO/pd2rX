"""The in-game pages of the `runewords` kind."""

from .. import pages


def page(font, topic, page):
    return topic["title"], page["label"], page["title"], pages.runeword_page(font, page)
