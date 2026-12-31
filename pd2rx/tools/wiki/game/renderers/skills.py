"""The in-game pages of the `skills` kind."""

from .. import pages


def page(font, topic, page):
    label = topic["title"].removesuffix(" Skills").replace(" - ", " ")
    return "Skills", label, topic["title"], pages.skill_page(font, page, pages.icon_file(topic))
