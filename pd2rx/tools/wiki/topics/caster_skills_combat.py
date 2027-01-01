"""Paladin - Combat Skills (BRODIABLO/Diablo#2071)."""

from . import _caster_skills

ORDER = 228  # place among the topics


def build(context):
    return _caster_skills.build(context, "Combat Skills (Paladin)")
