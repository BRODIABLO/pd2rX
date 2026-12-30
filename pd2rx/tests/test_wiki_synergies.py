"""A synergy block holds lines per other skill and plain lines of text (BRODIABLO/Diablo#2101)."""

import sys
import unittest
from pathlib import Path
from types import SimpleNamespace

ROOT = Path(__file__).resolve().parents[2]
sys.path.insert(0, str(ROOT / "pd2rx" / "tools"))
from wiki import site  # noqa: E402,F401
from wiki.site import skills  # noqa: E402
from wiki.topics import druid_elemental  # noqa: E402

STRINGS = {"EnergyAbsorb": "Gains +3 Additional Absorb per Energy", "Twister": "Twister",
           "Absorb": "%s: %+d Damage Absorbed per Level", "Other": "Not a synergy"}
ROW = {"Param8": "10"}
# Line 2 of the block is plain text; the function 18 line in the second block is no synergy.
DESC = {"dsc2line1": "18", "dsc2texta1": "Other",
        "dsc3line1": "40", "dsc3texta1": "Sksyn", "dsc3calca1": "2",
        "dsc3line2": "18", "dsc3texta2": "EnergyAbsorb", "dsc3calca2": "",
        "dsc3line3": "76", "dsc3texta3": "Absorb", "dsc3textb3": "Twister", "dsc3calca3": "par8"}


class Context:
    def __init__(self):
        self.gen = SimpleNamespace(tr=lambda key, fallback=None: STRINGS.get(key, fallback or ""))
        self.report = {"differences": []}

    def corrected(self, page, name, body):
        return body

    def notes(self, page, name, lines):
        return []

    def value_marks(self, page, name, label, statement):
        return {"checked": False}


def entry():
    return {"name": "Cyclone Armor", "required_level": 6, "rows": [],
            "synergies": druid_elemental.synergies(Context(), ROW, DESC)}


class BothLineKinds(unittest.TestCase):
    def test_the_block_gives_the_plain_line_and_the_skill_line(self):
        self.assertEqual(entry()["synergies"], [
            {"skill": "", "value": "", "effect": "Gains +3 Additional Absorb per Energy", "source": "pd2rx"},
            {"skill": "Twister", "value": "10", "effect": "+10 Damage Absorbed per Level", "source": "pd2rx"}])

    def compare(self, line):
        context = Context()
        body = f"<b>Cyclone Armor Receives Bonuses From:</b>\n*{line}\n*Twister: +10 Damage Absorbed per Level"
        result = druid_elemental.imported(context, entry(), body)
        return result["synergies"], context.report["differences"]

    def test_the_wiki_line_for_the_plain_line_is_checked_and_no_difference(self):
        self.assertEqual(self.compare("Gains +3 Additional Absorb per Energy (''includes 20 base Energy'')"), ([], []))

    def test_a_wiki_line_with_another_number_stays_a_difference(self):
        unchecked, differences = self.compare("Gains +4 Additional Absorb per Energy")
        self.assertEqual(unchecked, [{"text": "Gains +4 Additional Absorb per Energy", "checked": False}])
        self.assertEqual(len(differences), 1)

    def test_the_page_shows_the_plain_line_without_a_skill_name(self):
        out = []
        page = SimpleNamespace(heading=lambda *a, **k: None, add=lambda *parts: out.extend(parts))
        skills.render(page, {**entry(), "description": "a shield"}, "icon.png")
        self.assertIn("<li>Gains +3 Additional Absorb per Energy</li>", out)
        self.assertIn("<li>Twister: +10 Damage Absorbed per Level</li>", out)


if __name__ == "__main__":
    unittest.main()
