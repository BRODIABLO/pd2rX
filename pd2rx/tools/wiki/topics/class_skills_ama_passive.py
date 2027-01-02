"""Amazon Passive and Magic Skills (BRODIABLO/Diablo#2070)."""

from ._class_skills import topic

ORDER = 210.1  # place among the topics


def build(context):
    return topic(context, "Passive and Magic Skills")
