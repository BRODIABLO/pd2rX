"""Necromancer - Curses (BRODIABLO/Diablo#2071)."""

from . import _caster_skills

ORDER = 223  # place among the topics


def build(context):
    return _caster_skills.build(context, "Curses")
