"""Assassin Shadow Disciplines (BRODIABLO/Diablo#2070)."""

from ._class_skills import topic

ORDER = 215  # place among the topics


def build(context):
    return topic(context, "Shadow Disciplines")
