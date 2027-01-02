"""The caster skill pages: numbers from the tables, on the website and in game (BRODIABLO/Diablo#2071)."""

import sys
import unittest
from pathlib import Path

ROOT = Path(__file__).resolve().parents[2]
sys.path.insert(0, str(ROOT / "pd2rx" / "tools"))
from wiki import content, site  # noqa: E402
from wiki.game import font, pages  # noqa: E402
from wiki.topics import _caster_skills  # noqa: E402

FIRE = ("Fire Bolt", "Warmth", "Inferno", "Blaze", "Fire Wall", "Fire Ball", "Lesser Hydra", "Enchant Fire",
        "Meteor", "Combustion", "Hydra", "Fire Mastery")


def setUpModule():
    global CONTENT
    CONTENT = content.build(ROOT, content.load_corrections(ROOT / "pd2rx/wiki/corrections"))[0]


def page(title):
    return next(p for t in CONTENT["topics"] for p in t["pages"] if p["id"] == title)


def values(title, skill, label):
    entry = next(e for e in page(title)["entries"] if e["name"] == skill)
    return next(r["values"] for r in entry["rows"] if r["label"] == label)


class Pages(unittest.TestCase):
    def test_every_skill_of_the_tree_has_an_entry(self):
        self.assertEqual(sorted(e["name"] for e in page("Fire Spells")["entries"]), sorted(FIRE))

    def test_numbers_come_from_the_tables(self):
        for skill, label, level, value in (
                ("Fire Bolt", "Fire Damage (min)", 20, "141"), ("Fire Bolt", "Mana Cost", 1, "2.25"),
                ("Inferno", "Fire Damage (min)", 2, "13"), ("Inferno", "Enemy Fire Resistance %", 23, "-26"),
                ("Blaze", "Explosion Damage (min)", 19, "1.938"), ("Blaze", "Explosion Damage (max)", 20, "3.062"),
                ("Blaze", "Trail Damage (min)", 20, "42"),
                ("Fire Wall", "Burning Damage (min)", 1, "14"), ("Meteor", "Burning Damage (min)", 1, "17"),
                ("Fire Mastery", "Fire Resistance Pierce %", 60, "-30")):
            with self.subTest(skill=skill, label=label, level=level):
                self.assertEqual(values("Fire Spells", skill, label)[level - 1], value)

    def test_a_hard_level_value_is_not_also_shown_by_total_level(self):
        for title, spec in _caster_skills.PAGES.items():
            for entry in page(title)["entries"]:
                hard = {label for label, *_ in spec.get("hard", {}).get(entry["name"], ())}
                self.assertFalse(hard & {r["label"] for r in entry["rows"] if r.get("start", 1)}, entry["name"])

    def test_mage_damage_is_at_the_missile_level(self):
        # summoning level 20 fires missile level 9 (skills.txt sumsk1calc)
        self.assertEqual(values("Summoning Spells", "Raise Skeletal Mage", "Fire Damage (min)")[19], "37")

    def test_table_values_ship_without_the_wiki_text(self):
        bare = content.build(ROOT, content.load_corrections(ROOT / "pd2rx/wiki/corrections"), checkout=None)[0]
        entries = {e["name"]: e for t in bare["topics"] for p in t["pages"] for e in p["entries"] if "rows" in e}
        hard = next(r for r in entries["Energy Shield"]["rows"] if r.get("start") == 0)
        self.assertEqual((hard["label"], hard["values"][0]), ("Mana Loss Multiplier %", "212.5"))
        self.assertIn("Number of Golems", [r["label"] for r in entries["Golem Mastery"]["rows"]])
        self.assertIn("Crushing Blow", [f["label"] for f in entries["Clay Golem"]["fixed"]])
        self.assertTrue(entries["Bone Nova"]["fixed"] or entries["Bone Nova"]["rows"])

    def test_curse_and_wall_synergies_ship_without_the_wiki_text(self):
        bare = content.build(ROOT, content.load_corrections(ROOT / "pd2rx/wiki/corrections"), checkout=None)[0]
        entries = {e["name"]: e for t in bare["topics"] for p in t["pages"] for e in p["entries"] if "rows" in e}
        for skill, effect in (("Amplify Damage", "+0.6 yd Radius per Three Levels"),
                              ("Bone Wall", "+5% Life and Damage per Level"),
                              ("Dark Pact", "+0.6 yd Radius per Three Levels"),
                              ("Static Field", "+0.2 seconds increased duration")):
            with self.subTest(skill=skill):
                self.assertIn(effect, [s["effect"] for s in entries[skill]["synergies"]])
        labels = [f["value"] for f in entries["Redemption"]["fixed"] if f["label"] == "Radius"]
        self.assertEqual(labels, ["10.6 yards"])

    def test_burning_rates_are_the_tooltips(self):
        self.assertEqual(values("Iron Wolf Skills", "Meteor (Mercenary-Only)", "Burning Damage (min)")[0], "4")

    def test_a_radius_is_two_thirds_of_the_subtiles_cut_to_one_decimal(self):
        self.assertEqual(values("Lightning Spells", "Static Field", "Radius (yards)")[0], "2.6")

    def test_a_hard_level_row_is_computed_and_compared_with_the_wiki(self):
        row = _caster_skills.hard_row("Energy Shield", "Mana Loss Multiplier %", _caster_skills.context_row(
            ROOT, "Energy Shield"))
        self.assertEqual((row[0], row[20]), ("212.5", "87.5"))

    def test_curse_numbers_come_from_the_tables(self):
        for skill, label, level, value in (
                ("Amplify Damage", "Enemy Physical Resistance %", 1, "-15"),
                ("Lower Resist", "Enemy Fire/Cold/Lightning/Poison Resistance %", 20, "-39"),
                ("Decrepify", "Enemy Movement Speed %", 47, "-60"), ("Life Tap", "Duration (seconds)", 60, "20"),
                ("Attract", "Enemy Defense", 1, "-120")):
            with self.subTest(skill=skill, label=label, level=level):
                self.assertEqual(values("Curses", skill, label)[level - 1], value)

    def test_curse_hard_level_rows(self):
        for skill, label, ends in (("Curse Mastery", "Maximum Curses", ("1", "3")),
                                   ("Decrepify", "Leap/Leap Attack Speed %", ("-19", "-39")),
                                   ("Attract", "Radius (yards)", ("2.6", "6.6"))):
            row = _caster_skills.hard_row(skill, label, _caster_skills.context_row(ROOT, skill))
            with self.subTest(skill=skill, label=label):
                self.assertEqual((row[0], row[20]), ends)

    def test_poison_and_bone_numbers_come_from_the_tables(self):
        for skill, label, level, value in (
                ("Teeth", "Number of Teeth", 60, "24"), ("Poison Strike", "Poison Damage (min)", 1, "3"),
                ("Bone Armor", "Physical Damage Absorbed", 2, "10"), ("Bone Wall", "Life (Hell)", 2, "538"),
                ("Bone Prison", "Life (Hell)", 6, "969"), ("Bone Prison", "Mana Cost", 60, "1"),
                ("Poison Nova", "Poison Damage (min)", 1, "50"), ("Bone Spear", "Number of Spears", 25, "3")):
            with self.subTest(skill=skill, label=label, level=level):
                self.assertEqual(values("Poison and Bone Spells", skill, label)[level - 1], value)

    def test_summoning_numbers_come_from_the_tables(self):
        for skill, label, level, value in (
                ("Raise Skeleton Warrior", "Physical Damage (max)", 60, "227"),
                ("Skeleton Mastery", "Warrior Attack Rating +", 1, "75"),
                ("Clay Golem", "Slows Target %", 1, "-3"), ("Golem Mastery", "Velocity +%", 3, "14"),
                ("Raise Skeletal Mage", "Poison Damage", 2, "4"),
                ("Raise Skeletal Mage", "Cold Length (seconds)", 60, "8"), ("Blood Warp", "Cooldown (seconds)", 1, "5.8"),
                ("Fire Golem", "Fire Aura Damage (min)", 1, "7")):
            with self.subTest(skill=skill, label=label, level=level):
                page_id = "Summoning Spells 2" if skill in ("Blood Warp", "Fire Golem") else "Summoning Spells"
                self.assertEqual(values(page_id, skill, label)[level - 1], value)

    def test_offensive_aura_numbers_come_from_the_tables(self):
        for skill, label, level, value in (
                ("Might", "Ally Damage +%", 20, "210"), ("Holy Fire", "Fire Attack Damage (min)", 1, "5"),
                ("Holy Fire", "Radius (yards)", 20, "9.3"), ("Thorns", "Your Open Wounds Damage", 20, "42"),
                ("Concentration", "Chance of Uninterrupted Attack +%", 20, "21"),
                ("Holy Freeze", "Enemy Speed %", 1, "-30"), ("Sanctuary", "Enemy Magic Resistance %", 20, "-15"),
                ("Fanaticism", "Your Damage +%", 2, "65"), ("Conviction", "Enemy Defense %", 1, "-19")):
            with self.subTest(skill=skill, label=label, level=level):
                self.assertEqual(values("Offensive Auras", skill, label)[level - 1], value)

    def test_defensive_aura_numbers_come_from_the_tables(self):
        for skill, label, level, value in (
                ("Prayer", "Life After Each Hit +", 20, "11"), ("Prayer", "Mana Cost", 20, "10"),
                ("Resist Fire", "Fire Resistance +%", 1, "25"), ("Redemption", "Life Recovered", 1, "7"),
                ("Defiance", "Defense +%", 2, "74"), ("Cleansing", "Curse & Poison Duration %", 1, "-25"),
                ("Cleansing", "Curse Resistance +%", 20, "20"), ("Vigor", "Movement Speed +%", 1, "13"),
                ("Meditation", "Mana Recovery +%", 2, "162"), ("Redemption", "Chance to Redeem Soul %", 1, "23"),
                ("Salvation", "Fire/Cold/Lightning Damage +%", 2, "2")):
            with self.subTest(skill=skill, label=label, level=level):
                self.assertEqual(values("Defensive Auras", skill, label)[level - 1], value)

    def test_paladin_combat_numbers_come_from_the_tables(self):
        first, second = "Combat Skills (Paladin)", "Combat Skills (Paladin) 2"
        for title, skill, label, level, value in (
                (first, "Sacrifice", "Damage +%", 20, "750"), (first, "Smite", "Crushing Blow Efficiency +%", 20, "41"),
                (first, "Holy Bolt", "Heals (max)", 1, "2"), (first, "Holy Light", "Heals (min)", 2, "35"),
                (second, "Vengeance", "Chance to Chain %", 1, "22"), (second, "Joust", "Critical Strike +%", 60, "75"),
                (second, "Joust", "Cooldown (seconds)", 2, "3.96"), (second, "Holy Nova", "Heals", 1, "100")):
            with self.subTest(skill=skill, label=label, level=level):
                self.assertEqual(values(title, skill, label)[level - 1], value)

    def test_a_monsters_values_are_facts_and_formula_synergies_are_resolved(self):
        topic = next(t for t in CONTENT["topics"] if t["id"] == "necromancer-summoning")
        self.assertEqual([p["id"] for p in topic["pages"]], ["Summoning Spells", "Summoning Spells 2"])
        entries = {e["name"]: e for p in topic["pages"] for e in p["entries"]}
        golem = _caster_skills.context_row(ROOT, "Clay Golem")
        self.assertEqual(_caster_skills.life(golem), "Normal 100, Nightmare 300, Hell 500")
        self.assertEqual([s["value"] for s in entries["Revive"]["synergies"]], ["20", "10"])
        self.assertNotIn("skill(", "".join(s["effect"] for s in entries["Clay Golem"]["synergies"]))

    def test_the_page_is_on_the_website_and_in_game(self):
        topic = next(t for t in CONTENT["topics"] if t["id"] == "sorceress-fire")
        self.assertEqual(topic["all_page"]["id"], "All Sorceress Skills")
        html = "".join(site.topic_pages(topic, topic["pages"], {}, None)[0][1].parts)
        self.assertIn("Fire Wall", html)
        laid = next(p for p in pages.pages(CONTENT, font.load(ROOT)) if p.title == "Sorceress - Fire Spells")
        self.assertEqual(laid.all_page, "All Sorceress Skills")

    def test_a_checkout_without_the_tables_has_no_pages(self):
        root = ROOT / "pd2rx/tests/fixtures/wiki/root"  # no missiles.txt
        built = content.build(root, content.load_corrections(ROOT / "pd2rx/wiki/corrections"))[0]
        topic = next(t for t in built["topics"] if t["id"] == "sorceress-fire")
        self.assertEqual((topic["pages"], "icons" in topic), ([], False))

    def test_item_skills_take_their_level_from_the_items(self):
        entries = {e["name"]: e for e in page("Item Skills")["entries"]}
        self.assertEqual(entries["Blade Dance"]["required_level"], 57)  # the Ohm rune of Chaos
        dance = entries["Blade Dance"]  # its picture is on the Assassin sheet, not the item skills' one
        self.assertEqual((Path(dance["icons"]["sprite"]).stem, dance["icon_frame"]), ("asskillicon", 62))
        self.assertEqual(entries["Blink"]["required_level"], "39 (Spellsteel), 65 (Enigma), 78 (Naj's Puzzler)")
        self.assertEqual(values("Item Skills", "Lesser Fade", "Reduces Curse Duration by %")[:2], ["10", "12"])

    def test_mercenary_skill_levels_come_from_the_hireling_table(self):
        merc_level = values("Rogue Scout Skills", "Fire Arrow (Mercenary-Only)", "Merc Level")
        self.assertEqual(merc_level[:3], ["6", "7", "10"])  # required level 6, then 10 thirty-seconds a level
        self.assertEqual(values("Rogue Scout Skills", "Fire Arrow (Mercenary-Only)", "Fire Damage (min)")[:2], ["2", "4"])
        self.assertEqual(values("Barbarian Mercenary Skills", "Bash", "Merc Level")[:5], ["-", "-", "-", "28", "32"])

    def test_mercenary_synergies_are_those_of_the_same_mercenary(self):
        bash = next(e for e in page("Barbarian Mercenary Skills")["entries"] if e["name"] == "Bash")
        self.assertEqual([(s["skill"], s["value"]) for s in bash["synergies"]], [("Concentrate", "20")])
        thorns = next(e for e in page("Desert Guard Skills")["entries"] if e["name"] == "Thorns Aura")
        self.assertEqual(thorns["synergies"], [])  # Defiance belongs to another mercenary

    def test_mercenary_masteries_stop_at_their_own_highest_level(self):
        mastery = values("Iron Wolf Skills", "Fire Mastery (Mercenary-Only)", "Fire Damage +%")
        self.assertEqual((mastery[0], mastery[31], mastery[32]), ("19", "298", "303"))  # +9 to level 32, then +5
        self.assertEqual(values("Iron Wolf Skills", "Fire Mastery (Mercenary-Only)", "Merc Level")[32], "-")


if __name__ == "__main__":
    unittest.main()
