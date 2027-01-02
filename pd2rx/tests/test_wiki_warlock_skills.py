"""The Warlock skill pages of both wikis (BRODIABLO/Diablo#2072)."""

import sys
import tempfile
import unittest
from functools import cache
from pathlib import Path

ROOT = Path(__file__).resolve().parents[2]
sys.path.insert(0, str(ROOT / "pd2rx" / "tools"))
from wiki import content, snapshot  # noqa: E402
from wiki.game import font, pages  # noqa: E402
from wiki.site import renderer_of  # noqa: E402

# the `git archive` of HEAD in the snapshot test (pd2rx/tools/proofs.py)
CHILD_READS = tuple(path if Path(path).suffix else f"{path}/" for path in snapshot.PATHS)


@cache
def built():
    entries = content.load_corrections(ROOT / "pd2rx/wiki/corrections")
    return content.build(ROOT, entries)


def topic():
    return next(t for t in built()[0]["topics"] if t["id"] == "warlock-skills")


def entry(name):
    return next(e for p in topic()["pages"] for e in p["entries"] if e["name"] == name)


def row(name, label):
    return next(r["values"] for r in entry(name)["rows"] if r["label"] == label)


class Numbers(unittest.TestCase):
    def test_three_trees_hold_all_31_skills(self):
        self.assertEqual([p["label"] for p in topic()["pages"]], ["Demon Skills", "Eldritch Skills", "Chaos Skills"])
        self.assertEqual(sum(len(p["entries"]) for p in topic()["pages"]), 31)

    def test_a_snapshot_of_a_commit_holds_all_31_skills(self):
        """The wiki-text gate and the release marks compare against a snapshot, not a checkout."""
        with tempfile.TemporaryDirectory() as folder:
            found = content.build(snapshot.unpack(ROOT, "HEAD", Path(folder)), [])[0]
        warlock = next(t for t in found["topics"] if t["id"] == "warlock-skills")
        self.assertEqual(sum(len(p["entries"]) for p in warlock["pages"]), 31)

    def test_no_page_claims_a_pd2_wiki_page(self):
        warlock = topic()
        self.assertEqual([p["wiki_page"] for p in [*warlock["pages"], warlock["all_page"]]], [None] * 4)

    def test_values_follow_the_tables(self):
        arc = row("Cleave", "Cleave Arc (degrees)")
        self.assertEqual([arc[0], arc[9], arc[59]], ["132", "240", "240"])
        self.assertEqual(row("Hex: Purge", "Chance to Erupt (%)")[:3], ["69", "69", "70"])
        self.assertEqual(row("Summon Goatman", "Life Bonus (%)")[:2], ["0", "35"])

    def test_echoing_strike_shows_the_99_percent_its_tooltip_computes(self):
        low, high = row("Echoing Strike", "Physical Damage (min)"), row("Echoing Strike", "Physical Damage (max)")
        self.assertEqual([(low[i], high[i]) for i in (0, 9, 19)], [("7", "11"), ("36", "58"), ("84", "129")])

    def test_bind_demon_shows_the_mana_per_second_its_tooltip_shows(self):
        cost = row("Bind Demon", "Mana Cost per Second")
        self.assertEqual([cost[0], cost[19]], ["9", "13"])

    def test_a_negative_value_is_cut_toward_zero_without_losing_one(self):
        self.assertEqual(row("Levitation Mastery", "Weapon Requirements (%)")[:2], ["-2", "-4"])

    def test_a_synergy_reads_the_other_skills_row(self):
        engorge = [(s["skill"], s["value"]) for s in entry("Engorge")["synergies"]]
        self.assertEqual(engorge, [("Blood Oath", "25"), ("Blood Oath", "5")])

    def test_every_skill_is_explained_and_nothing_is_unchecked(self):
        for page in topic()["pages"]:
            for found in page["entries"]:
                self.assertTrue(found["corrections"], found["name"])
                self.assertNotIn("imported", found)
                self.assertTrue(found["rows"] or found["corrections"], found["name"])

    def test_blade_warp_says_what_mirrored_blades_does_to_its_damage(self):
        texts = " ".join(c["text"] for c in entry("Blade Warp")["corrections"])
        start, late = row("Mirrored Blades", "Mirrored Blade Damage (%)")[0:20:19]
        self.assertIn("deal 50% of it without Mirrored Blades", texts)
        self.assertIn(f"({late}% at level 20)", texts)

    def test_no_radius_is_printed(self):
        labels = [r["label"] for p in topic()["pages"] for e in p["entries"] for r in e["rows"]]
        self.assertEqual([x for x in labels if "adius" in x or "Width" in x or "Range" in x], [])


class CutDownTree(unittest.TestCase):
    def test_a_tree_without_the_warlock_icons_has_no_warlock_page(self):
        found, _ = content.build(ROOT / "pd2rx/tests/fixtures/wiki/root", [])
        warlock = next(t for t in found["topics"] if t["id"] == "warlock-skills")
        self.assertEqual(warlock["pages"], [])
        self.assertNotIn("icons", warlock)  # the website reads the sheet of every topic that names one


class Renderers(unittest.TestCase):
    def test_the_website_shows_requirements_and_the_explanation(self):
        class Page:
            def __init__(self):
                self.parts = []

            def add(self, *parts):
                self.parts += parts

            def heading(self, *_args, **_kwargs):
                pass

        page = Page()
        renderer_of("warlock_skills").render(page, entry("Demonic Mastery"), "icon.png")
        html = "".join(page.parts)
        self.assertIn("Required Skills:</b> Summon Goatman", html)
        self.assertIn(entry("Demonic Mastery")["corrections"][0]["text"].replace("'", "&#x27;"), html)

    def test_each_game_page_has_its_own_title_and_fits_the_budget(self):
        content_file = {"topics": [topic()]}
        found = pages.pages(content_file, font.load(ROOT))
        self.assertEqual([p.title for p in found], ["Warlock - Demon Skills", "Warlock - Eldritch Skills",
                                                    "Warlock - Chaos Skills"])


if __name__ == "__main__":
    unittest.main()
