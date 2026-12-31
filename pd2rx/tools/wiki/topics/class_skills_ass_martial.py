"""Assassin Martial Arts (BRODIABLO/Diablo#2070)."""

from ._class_skills import topic

ORDER = 213  # place among the topics


def build(context):
    return topic(context, "Martial Arts")
