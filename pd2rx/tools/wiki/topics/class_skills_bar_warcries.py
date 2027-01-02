"""Barbarian Warcries (BRODIABLO/Diablo#2070)."""

from ._class_skills import topic

ORDER = 216  # place among the topics


def build(context):
    return topic(context, "Warcries")
