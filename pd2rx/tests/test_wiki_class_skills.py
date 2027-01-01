"""The class skill pages of the wiki (BRODIABLO/Diablo#2070)."""

import sys
import unittest
from pathlib import Path

ROOT = Path(__file__).resolve().parents[2]
sys.path.insert(0, str(ROOT / "pd2rx/tools"))

from wiki import content  # noqa: E402
from wiki.topics import (  # noqa: E402
    _class_skills,
    class_skills,
    class_skills_ama_bow,
    class_skills_ama_passive,
    class_skills_ass_martial,
    class_skills_ass_shadow,
    class_skills_bar_combat,
    class_skills_bar_masteries,
    class_skills_bar_warcries,
    class_skills_dru_shape,
    class_skills_dru_summon,
)

AMAZON = (class_skills, class_skills_ama_passive, class_skills_ama_bow)


class AmazonPages(unittest.TestCase):
    @classmethod
    def setUpClass(cls):
        context = content.Context(ROOT, [], None, None)
        cls.pages = {page["id"]: {e["name"]: e for e in page["entries"]}
                     for module in AMAZON for page in module.build(context)["pages"]}

    def row(self, page, skill, label):
        return next(r["values"] for r in self.pages[page][skill]["rows"] if r["label"] == label)

    def test_three_pages_with_every_skill_of_their_tree(self):
        self.assertEqual({page: len(entries) for page, entries in self.pages.items()},
                         {"Javelin and Spear Skills": 10, "Passive and Magic Skills": 9,
                          "Bow and Crossbow Skills": 10})

    def test_rows_come_from_the_table(self):
        self.assertEqual(self.row("Javelin and Spear Skills", "Jab", "Mana Cost")[:3], ["1.5", "1.75", "2"])
        self.assertEqual(self.row("Bow and Crossbow Skills", "Magic Arrow", "Magic Damage (min)")[:3], ["2", "3", "5"])

    def test_percent_chance_rows_use_the_nested_rounding(self):
        self.assertEqual(self.row("Passive and Magic Skills", "Critical Strike", "Critical Strike +%")[0], "15")
        self.assertEqual(self.row("Passive and Magic Skills", "Dodge", "Dodge Chance +%")[1], "10")

    def test_radius_is_cut_to_one_decimal(self):
        values = self.row("Passive and Magic Skills", "Inner Sight", "Radius (yards)")
        self.assertEqual(values[0], "6.6")  # 10 subtiles, not 6.7

    def test_a_summons_attack_rows_use_the_level_the_summon_has_it_at(self):
        # Valkyrie level 1 has Valk Power Strike level 5 (sumsk1calc 5+(lvl/2))
        first = {label: self.row("Passive and Magic Skills", "Valkyrie", label)[0]
                 for label in ("Valk Power Strike Level", "Lightning Damage (max)", "Nova Damage (max)",
                               "Attack Rating +%")}
        self.assertEqual(first, {"Valk Power Strike Level": "5", "Lightning Damage (max)": "9",
                                 "Nova Damage (max)": "19", "Attack Rating +%": "68"})

    def test_names_every_required_skill(self):
        skill = self.pages["Javelin and Spear Skills"]["Lightning Bolt"]
        context = content.Context(ROOT, [], None, None)
        tables = _class_skills.read_tables(context)
        self.assertEqual(_class_skills.required_skills(context, tables, tables["skills"]["Lightning Bolt"]),
                         "Jab [1], Poison Javelin [1], Power Strike [6]")
        self.assertEqual(skill["required_level"], 12)


def imported(title, name, body):
    context = content.Context(ROOT, [], None, None)
    tables = _class_skills.read_tables(context)
    entry, row, desc = next(found for found in _class_skills.records(context, tables, _class_skills.PAGES[title])
                            if found[0]["name"] == name)
    return context, _class_skills.imported(context, tables, title, entry, row, desc, body)


class AssassinPages(unittest.TestCase):
    @classmethod
    def setUpClass(cls):
        context = content.Context(ROOT, [], None, None)
        [page] = class_skills_ass_martial.build(context)["pages"]
        cls.skills = {e["name"]: e for e in page["entries"]}

    def row(self, skill, label):
        return next(r["values"] for r in self.skills[skill]["rows"] if r["label"] == label)

    def test_martial_arts_has_every_skill_of_its_tree(self):
        self.assertEqual(len(self.skills), 10)

    def test_each_charge_has_its_own_row(self):
        self.assertEqual(self.row("Tiger Strike", "Charge 2 Damage +%")[:2], ["100", "150"])

    def test_meteor_physical_damage_and_cooldown_come_from_the_tables(self):
        self.assertEqual(self.row("Fists of Fire", "Meteor Physical Damage (max)")[:2], ["2", "3"])
        self.assertEqual(self.row("Dragon Flight", "Cooldown (seconds)")[:3], ["2", "1.96", "1.92"])

    def test_a_table_of_the_wiki_matches_our_row_despite_its_charge_column(self):
        body = ('{| class="wikitable"\n|-\n! scope="row" | 2 !! Damage +%\n| 100 || 150\n|}\n')
        context, got = imported("Martial Arts", "Tiger Strike", body)
        self.assertEqual((got["rows"], context.report["differences"]), ([], []))


class ShadowDisciplinesPage(unittest.TestCase):
    @classmethod
    def setUpClass(cls):
        page = class_skills_ass_shadow.build(content.Context(ROOT, [], None, None))["pages"][0]
        cls.entries = {e["name"]: {r["label"]: r["values"] for r in e["rows"]} for e in page["entries"]}

    def test_a_shadow_has_its_life_of_each_difficulty(self):
        rows = self.entries["Shadow Master"]
        self.assertEqual([rows[f"Life ({name})"][1] for name in ("Normal", "Nightmare", "Hell")], ["630", "840", "1050"])

    def test_a_table_not_counted_by_level_has_no_level_column(self):
        self.assertNotIn("Extra Radius (yards)", self.entries["Mind Blast"])


class CombatMasteriesPage(unittest.TestCase):
    def test_every_mastery_has_its_rows(self):
        page = class_skills_bar_masteries.build(content.Context(ROOT, [], None, None))["pages"][0]
        entries = {e["name"]: [r["label"] for r in e["rows"]] for e in page["entries"]}
        self.assertEqual(len(entries), 8)
        self.assertIn("Crushing Blow Efficiency +%", entries["Two Handed Weapon Mastery"])


class WarcriesPage(unittest.TestCase):
    def test_war_cry_radius_stops_growing_at_level_32(self):
        page = class_skills_bar_warcries.build(content.Context(ROOT, [], None, None))["pages"][0]
        rows = {r["label"]: r["values"] for r in next(e for e in page["entries"] if e["name"] == "War Cry")["rows"]}
        self.assertEqual(rows["Radius (yards)"][30:33], ["10", "10.6", "10.6"])


class BarbarianCombatPage(unittest.TestCase):
    def test_berserk_pierce_stops_at_its_cap(self):
        page = class_skills_bar_combat.build(content.Context(ROOT, [], None, None))["pages"][0]
        rows = {r["label"]: r["values"] for r in next(e for e in page["entries"] if e["name"] == "Berserk")["rows"]}
        self.assertEqual([rows["Physical Resistance Pierce %"][0], rows["Physical Resistance Pierce %"][-1]],
                         ["-5", "-45"])


class DruidSummoningPage(unittest.TestCase):
    def test_every_summoning_skill_has_its_rows_under_our_page_name(self):
        page = class_skills_dru_summon.build(content.Context(ROOT, [], None, None))["pages"][0]
        self.assertEqual((page["id"], page["wiki_page"]), ("Summoning Skills", "Summoning Skills (Druid)"))
        self.assertEqual(len(page["entries"]), 10)
        rows = {r["label"]: r["values"] for r in next(e for e in page["entries"] if e["name"] == "Oak Sage")["rows"]}
        self.assertEqual(rows["Radius (yards)"][:2], ["20", "21.3"])  # the aura the spirit casts

    def test_a_summon_shows_its_life_of_each_difficulty(self):
        table = "{| class=\"wikitable\"\n|-\n! scope=\"row\" | Base Life\n| 1-2 || 3-4 || 5-6\n|}\n"
        _, got = imported("Summoning Skills", "Summon Spirit Wolf", table)
        fact = next(f for f in got["facts"] if f["label"] == "Base Life")
        self.assertEqual(fact["value"], "60-82 / 105-127 / 120-154 (Normal / Nightmare / Hell)")
        self.assertEqual((got["rows"], fact["corrected"]), ([], True))


class WikiTables(unittest.TestCase):
    def test_a_radius_difference_under_one_yard_is_reported(self):
        self.assertEqual(_class_skills.differing_level("Radius (yards)", ["10"], ["10.6"]), 1)
        self.assertIsNone(_class_skills.differing_level("Stun Radius (yards)", ["10.7"], ["10.6"]))


class ShapeShiftingPage(unittest.TestCase):
    def test_maul_stun_and_feral_rage_life_steal_stop_at_their_bounds(self):
        page = class_skills_dru_shape.build(content.Context(ROOT, [], None, None))["pages"][0]
        rows = {(e["name"], r["label"]): r["values"] for e in page["entries"] for r in e["rows"]}
        self.assertEqual(len(page["entries"]), 10)
        self.assertEqual(rows["Maul", "Stun Length (seconds)"][:2], ["1.2", "1"])
        self.assertEqual(rows["Maul", "Stun Length (seconds)"][-1], "0.2")
        self.assertEqual(rows["Feral Rage", "Life Steal +% at Maximum Charges"][0], "4")
        self.assertEqual(rows["Feral Rage", "Life Steal +% at Maximum Charges"][-1], "10")

    def test_rows_that_grow_with_charges_use_the_maximum_charges_of_the_level(self):
        page = class_skills_dru_shape.build(content.Context(ROOT, [], None, None))["pages"][0]
        rows = {(e["name"], r["label"]): r["values"] for e in page["entries"] for r in e["rows"]}
        charges = rows["Maul", "Maximum Charges"]
        self.assertEqual([charges[0], charges[19]], ["3", "13"])
        maul = rows["Maul", "Damage +% at Maximum Charges"]
        self.assertEqual([maul[0], maul[19]], ["120", "520"])
        rage = rows["Feral Rage", "Movement Speed +% at Maximum Charges"]
        self.assertEqual([rage[0], rage[19]], ["56", "95"])


class WikiSection(unittest.TestCase):
    def test_the_changelog_of_the_original_wiki_ships(self):
        body = '{| class="non-table"\n|+ Changelog\n|-\n|\nSeason 1:\n*Damage increased.\n|}\n'
        _, got = imported("Javelin and Spear Skills", "Jab", body)
        self.assertEqual(got["changelog"], [{"title": "Season 1", "lines": ["Damage increased."]}])

    def test_the_valkyrie_attributes_come_from_the_monster_table(self):
        _, got = imported("Passive and Magic Skills", "Valkyrie", "")
        facts = {f["label"]: f["value"] for f in got["facts"]}
        self.assertEqual(facts, {
            "Base Attack Rating": "250 / 300 / 350 (Normal / Nightmare / Hell)",
            "Base Defense": "141 / 152 / 164 (Normal / Nightmare / Hell)",
            "Physical Resist": "0 / 0 / 0 (Normal / Nightmare / Hell)",
            "Magic Resist": "0 / 0 / 0 (Normal / Nightmare / Hell)",
            "Life Regen": "1.2% per second", "AI Delay": "0.24 seconds (6 frames)"})


class OnlyProvenStatements(unittest.TestCase):
    def test_an_unproven_statement_is_left_off_and_reported(self):
        context, got = imported("Javelin and Spear Skills", "Jab", "* '''Attacks One Target 3 Times'''\n")
        self.assertEqual(got["notes"], [])
        self.assertIn("left off", context.report["differences"][0])


if __name__ == "__main__":
    unittest.main()
