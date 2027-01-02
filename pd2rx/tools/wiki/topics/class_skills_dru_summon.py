"""Druid Summoning Skills (BRODIABLO/Diablo#2070)."""

from ._class_skills import topic

ORDER = 220  # place among the topics


def build(context):
    return topic(context, "Summoning Skills")
