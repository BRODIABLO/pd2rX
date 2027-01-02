"""Necromancer - Poison and Bone Spells (BRODIABLO/Diablo#2071)."""

from . import _caster_skills

ORDER = 224  # place among the topics


def build(context):
    return _caster_skills.build(context, "Poison and Bone Spells")
