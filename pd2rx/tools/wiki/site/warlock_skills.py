"""Warlock skill entries: drawn as `skills`, with our own explanations where the wiki's notes would stand."""

from . import skills

HEADING = skills.HEADING


def view(entry):
    """The entry with its requirements and explanations in the places `skills` draws them."""
    facts = [{"label": "Required Skills", "value": ", ".join(entry["requires"]), "checked": True,
              "corrected": False}] if entry["requires"] else []
    notes = [{"text": c["text"], "checked": True, "corrected": False} for c in entry["corrections"]]
    return {**entry, "imported": {"facts": facts, "notes": notes}}


def key(entries):
    return ("<p>Numbers are pd2rX's, at the skill level shown, without synergies or other bonuses. "
            "Values that grow with base points stop at level 20.</p>")


def order(entries):
    return entries


def render(page, entry, icon):
    skills.render(page, view(entry), icon)
