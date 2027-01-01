"""The Monsters and Pinnacle Bosses pages of the wiki (BRODIABLO/Diablo#2076)."""

import json
import unittest

from test_wiki_zones_monsters import CHECKOUT, CORRECTIONS, HAS_TEXT, context
from wiki.topics import _zones_monsters_monsters as monsters

OURS = [e for e in json.loads(CORRECTIONS.read_text(encoding="utf-8"))
        if e["page"] in (monsters.PAGE, monsters.PINNACLE)]


def text(entry):
    return json.dumps(entry["blocks"])


class NumberTests(unittest.TestCase):
    def test_numbers_come_from_the_tables(self):
        built = context()
        stats = monsters.stat_tables(built, monsters.UBERS, defense=True)[0]["rows"]
        magic = {row[0]: row[2] for row in stats[1:]}
        self.assertEqual([magic[n] for n in ("Diablo-Clone", "Rathma", "Mendeln", "Lucion")], ["15", "20", "20", "20"])
        self.assertEqual(monsters.holder_table(built)[0]["rows"][1][3], "108")  # the Countess is Fire Enchanted
        self.assertEqual(monsters.health(built, "bloodraven"), "115,658")
        auras = monsters.aura_tables(built)[0]["rows"]
        self.assertEqual((auras[1][2], auras[-1][2], auras[-1][-1]), ("40", "170", "60"))


@unittest.skipUnless(HAS_TEXT, "the wiki text is not checked out")
class TextTests(unittest.TestCase):
    def setUp(self):
        self.context = context(CHECKOUT)
        self.pages = monsters.pages(self.context)
        self.entries = {e["name"]: e for page in self.pages for e in page["entries"]}

    def test_every_boss_section_is_present(self):
        self.assertEqual([p["id"] for p in self.pages], ["Monsters", "Pinnacle Bosses"])
        for name, _level in (*monsters.ENTRIES, *monsters.BOSSES):
            self.assertTrue(self.entries[name]["blocks"], name)

    def test_each_correction_is_applied_once(self):
        self.assertGreater(len(OURS), 20)
        self.assertEqual([x for x in self.context.report["flagged"] if x.startswith(("Monsters /", "Pinnacle"))], [])
        applied = [x for x in self.context.report["applied"] if x.startswith(("Monsters /", "Pinnacle"))]
        self.assertEqual(len(applied), len(OURS))

    def test_the_cut_uber_ancients_encounter_is_off(self):
        entry = self.entries["Uber Ancients"]
        self.assertEqual([block["type"] for block in entry["blocks"]], ["p"])
        self.assertIn("pd2rX does not include PD2's Uber Ancients encounter", entry["blocks"][0]["text"])
        shown = " ".join(map(text, self.entries.values()))
        for gone in ("for each Ancient", "Custom Holy Freeze", "Fight selection", "for the Uber Ancients", "one, two or all three"):
            self.assertNotIn(gone, shown)

    def test_open_statements_and_held_back_rates_are_off(self):
        shown = " ".join(map(text, self.entries.values()))
        for gone in ("sub level 20", "Dolls", "Terror, Confuse", "Sanctuary", "closer to Mephisto", "19,770",
                     "63,036", "Static Field", "1 in 75", "1 in 50 in Tier 2", "temporary invulnerability",
                     "Burning Souls", "Decayed Highlands", "{bloodraven}", "[[Monsters", "[[Desec"):
            self.assertNotIn(gone, shown)
        for kept in ("115,658", "300% damage to summons", "about 13 yards", "lasts about 20 seconds"):
            self.assertIn(kept, shown)


if __name__ == "__main__":
    unittest.main()
