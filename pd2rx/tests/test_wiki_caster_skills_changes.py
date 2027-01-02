"""The Skill Overview page (BRODIABLO/Diablo#2071)."""

import sys
import unittest
from pathlib import Path
from types import SimpleNamespace
from unittest import mock

sys.path.insert(0, str(Path(__file__).resolve().parents[1] / "tools"))

from wiki.topics import caster_skills_changes as changes  # noqa: E402

CONTEXT = SimpleNamespace(checkout=None, pin="")


class SkillOverview(unittest.TestCase):
    def test_page_by_class_with_our_values_and_no_proof_comments(self):
        page, = changes.build(CONTEXT)["pages"]
        self.assertEqual((page["id"], page["label"], page["title"]), ("Skill Changes", "Skill Overview", "Skill Overview"))
        self.assertEqual([entry["name"] for entry in page["entries"] if entry["level"]],
                         ["Amazon", "Assassin", "Barbarian", "Druid", "Necromancer", "Paladin", "Sorceress"])
        items = [item for entry in page["entries"] for block in entry["blocks"] for item in block.get("items", ())]
        self.assertIn("**Battle Cry**: duration is now 12 seconds", items)
        self.assertFalse([item for item in items if "<!--" in item or "\u2014" in item])

    def test_no_page_without_the_file(self):
        with mock.patch.object(changes, "FILE", Path("absent.md")):
            self.assertEqual(changes.build(CONTEXT)["pages"], [])


if __name__ == "__main__":
    unittest.main()
