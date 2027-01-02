"""Paladin - Offensive Auras (BRODIABLO/Diablo#2071)."""

from . import _caster_skills

ORDER = 226  # place among the topics


def build(context):
    return _caster_skills.build(context, "Offensive Auras")
