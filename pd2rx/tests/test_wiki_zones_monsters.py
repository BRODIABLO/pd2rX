"""The Zones page of the wiki (BRODIABLO/Diablo#2076)."""

import json
import os
import subprocess
import sys
import unittest
from pathlib import Path

ROOT = Path(__file__).resolve().parents[2]
sys.path.insert(0, str(ROOT / "pd2rx/tools"))

import check_wiki  # noqa: E402
from wiki import content  # noqa: E402
from wiki.topics import zones_monsters  # noqa: E402

CORRECTIONS = ROOT / "pd2rx/wiki/corrections/zones-monsters.json"
PIN = (ROOT / "pd2rx/wiki/pin.txt").read_text().strip()
CHECKOUT = Path(os.environ.get("PD2RX_WIKI_CHECKOUT", "C:/Workspaces/pd2rX-wiki"))
HAS_TEXT = CHECKOUT.is_dir() and not subprocess.run(
    ["git", "-C", str(CHECKOUT), "cat-file", "-e", f"{PIN}^{{commit}}"], capture_output=True).returncode


def context(checkout=None):
    return content.Context(ROOT, json.loads(CORRECTIONS.read_text(encoding="utf-8")), checkout, PIN)


class PlacementTests(unittest.TestCase):
    def test_every_row_of_levels_txt_is_shown_once_or_left_off_with_a_reason(self):
        built = context()
        rows = built.gen.tables.table("levels")
        shown, left = zones_monsters.place(built)
        tables = zones_monsters.level_tables(built)
        keys = [int(row["Id"] or 0) or row["Name"] or f"row {number + 2}" for number, row in enumerate(rows)]
        self.assertEqual(len(keys), len(set(keys)))
        self.assertEqual(set(shown) | set(left), set(keys))
        self.assertEqual(set(shown) & set(left), set())
        self.assertTrue(all(left.values()))
        for key, row in zip(keys, rows):
            if key in shown:
                name = zones_monsters.name_of(built, row)
                self.assertIn(name, [cells[0] for cells in tables[shown[key][0]]], key)
        for group, cells in tables.items():
            self.assertEqual(len(cells), len({tuple(line) for line in cells}), group)

    def test_acts_maps_and_other_areas(self):
        shown, left = zones_monsters.place(context())
        for level, group in ((1, "Act 1"), (2, "Act 1"), (39, "Act 1"), (40, "Act 2"), (132, "Act 5"),
                             (136, "Other zones"), (170, "Other zones"), (171, "Maps"), (190, "Maps"),
                             (198, "Maps"), (217, "Maps"), (228, "Other zones")):
            self.assertEqual(shown[level][0], group, level)
        self.assertEqual(sorted(k for k in left if isinstance(k, int)), [*range(138, 170), 229, 230, 231])

    def test_the_level_85_list_is_every_shown_zone_of_hell_level_85(self):
        lines = " ".join(zones_monsters.level_85(context()))
        for name in ("Burial Grounds", "Tal Rasha's Chamber", "Flayer Dungeon Level 1"):
            self.assertIn(name, lines)
        self.assertNotIn("Blood Moor", lines)

    def test_terror_zones_come_from_the_json(self):
        text, table = zones_monsters.terror(context())
        self.assertIn("changes every 15 minutes", text["items"][0])
        self.assertIn("3-45 in Normal and 40-71 in Nightmare", text["items"][2])
        self.assertIn("rise to level 85", text["items"][3])
        self.assertIn("Worldstone Shard (1 in 150), a T1 map (1 in 450) or the Talisman of Transgression (1 in 2,000)", text["items"][5])
        self.assertEqual(text["items"][-1], "There are 34 groups.")
        self.assertEqual(len(table["rows"]), 35)

    def test_terror_zones_state_their_levels_and_gate(self):
        text = " ".join(zones_monsters.terror(context())[0]["items"])
        for there in ("also during a game", "once Eve of Destruction is completed in that difficulty",
                      "2 levels above the level the host had on joining, held to 3-45 in Normal and 40-71 "
                      "in Nightmare, and never below their normal level",
                      "The number of monsters does not change",
                      "PD2 picks its Corrupted Zone once per game, in Hell only, and raises it to level 85"):
            self.assertIn(there, text)

    def test_a_tree_without_levels_has_no_page(self):
        fixture = ROOT / "pd2rx/tests/fixtures/wiki/root"
        self.assertEqual(zones_monsters.build(content.Context(fixture, [], None, None))["pages"], [])


@unittest.skipUnless(HAS_TEXT, "needs the pinned pd2rX-wiki checkout")
class WikiTextTests(unittest.TestCase):
    @classmethod
    def setUpClass(cls):
        cls.context = context(CHECKOUT)
        page = zones_monsters.build(cls.context)["pages"][0]
        cls.entries = {entry["title"]: entry for entry in page["entries"]}

    def test_the_aggregate_names_every_page_of_the_topic(self):
        built = zones_monsters.build(self.context)
        names = built["all_page"]["sections"]
        self.assertEqual(names, [page["id"] for page in built["pages"]])

    def test_each_correction_is_applied_once(self):
        written = json.loads(CORRECTIONS.read_text(encoding="utf-8"))
        applied = self.context.report["applied"]
        self.assertEqual(self.context.report["flagged"], [])
        self.assertEqual(sorted(applied), sorted(f"{e['page']} / {e['section']}: {e['why']}" for e in written))
        self.assertEqual(len({(e["page"], e["section"], e["find"]) for e in written}), len(written))

    def test_sections_stand_in_the_wiki_order(self):
        self.assertEqual(list(self.entries), ["General", "Zone Levels", *(f"Act {n}" for n in range(1, 6)), "Maps",
                                              "Other zones", "Level 85 Zone Info", "Terror Zones"])

    def test_the_immunity_chart_holds_the_corrected_counts(self):
        rows = self.entries["Level 85 Zone Info"]["blocks"][-1]["rows"]
        self.assertEqual(rows[0], ["Zone", "Phys", "Magic", "Fire", "Light", "Cold", "Pois", "Location"])
        chart = {row[0]: row[1:7] for row in rows[1:]}
        self.assertEqual(chart["Catacombs 3"], ["", "", "2", "1", "1", ""])
        self.assertEqual(chart["Claw Viper Temple 1"][-1], "2")
        self.assertEqual(chart["Stony Tomb 2"], ["", "", "", "2", "1 + 1", "1 + 1"])
        self.assertEqual(chart["Flayer Dungeon 1"], ["1", "", "2", "1", "3", "3"])
        self.assertEqual(chart["Stony Tomb 1"], ["", "", "", "3", "1", "1"])
        self.assertEqual(chart["Halls of the Dead 3"], ["", "", "1", "1", "2 + 1", "3"])
        self.assertEqual(len(chart), 49)  # the wiki's 48 rows and Flayer Dungeon 1

    def test_statements_a_check_still_decides_stay_off(self):
        said = json.dumps([entry["blocks"] for entry in self.entries.values()])
        for text in ("+2/+3", "wider pathways", "super chests", "haven't changed", "TC 87", "pd2.tools",
                     "Amazon Basin", "corrupted"):
            self.assertNotIn(text, said)


@unittest.skipUnless(HAS_TEXT, "needs the pinned pd2rX-wiki checkout")
class ReviewTests(unittest.TestCase):
    def test_no_zone_claims_a_raised_campaign_density(self):
        page = zones_monsters.build(context(CHECKOUT))["pages"][0]
        self.assertNotIn("higher monster density than PD2", json.dumps(page))


class CoverageTests(unittest.TestCase):
    def test_a_zone_of_a_generated_table_counts_as_covered(self):
        built = zones_monsters.build(context())
        new = {("zone", name): name for name in ("Blood Moor", "Tristram")}
        failures, _notes = check_wiki.uncovered(ROOT, {"topics": [built]}, new)
        self.assertEqual(failures, [])


if __name__ == "__main__":
    unittest.main()
