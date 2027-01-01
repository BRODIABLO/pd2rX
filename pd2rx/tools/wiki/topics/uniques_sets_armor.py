"""Unique non-weapon pages."""

from .uniques_sets import ARMOR, absent, has_items, unique_topic

ORDER = 301


def build(context):
    if not has_items(context):
        return absent()
    return unique_topic(context, "unique-non-weapons", "Unique Non-Weapons", "All Unique Non-Weapons", tuple(ARMOR))
