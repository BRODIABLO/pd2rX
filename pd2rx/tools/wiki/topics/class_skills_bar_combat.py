"""Barbarian Combat Skills (BRODIABLO/Diablo#2070)."""

from ._class_skills import topic

ORDER = 218  # place among the topics


def build(context):
    return topic(context, "Combat Skills (Barbarian)")
