"""Druid Shape Shifting Skills (BRODIABLO/Diablo#2070)."""

from ._class_skills import topic

ORDER = 219  # place among the topics


def build(context):
    return topic(context, "Shape Shifting Skills")
