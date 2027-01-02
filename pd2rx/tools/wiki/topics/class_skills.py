"""Amazon Javelin and Spear Skills (BRODIABLO/Diablo#2070)."""

from ._class_skills import topic

ORDER = 210  # place among the topics


def build(context):
    return topic(context, "Javelin and Spear Skills")
