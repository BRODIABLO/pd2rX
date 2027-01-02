"""The Monsters and Pinnacle Bosses pages of the wiki (BRODIABLO/Diablo#2076)."""

import json
import re
import unittest
from types import SimpleNamespace

from test_wiki_zones_monsters import CHECKOUT, CORRECTIONS, HAS_TEXT, ROOT, context
from wiki.game import font, pages
from wiki.game.renderers import zones_monsters as renderer
from wiki.site import zones_monsters as site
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
        for gone in ("sub level 20", "smaller radius", "Sanctuary", "closer to Mephisto", "19,770",
                     "63,036", "or skeletons", "All ubers regenerate", "not shown beneath", "1 in 75", "1 in 50 in Tier 2", "temporary invulnerability",
                     "Burning Souls", "Decayed Highlands", "{bloodraven}", "[[Monsters", "[[Desec"):
            self.assertNotIn(gone, shown)
        for kept in ("115,658", "300% damage to summons", "about 13 yards", "lasts about 20 seconds"):
            self.assertIn(kept, shown)

    def test_the_settled_lines_are_on(self):
        shown = " ".join(map(text, self.entries.values()))
        for line in ("Dolls explode about one second after they die, in a radius of 4.",
                     "Prime Evil bosses are immune to Dim Vision, Terror, Confuse, and Attract. "
                     "Some of their minions are not, such as Diablo Clone's skeletons.",
                     "Uber Izual, Lilith and Uber Duriel regenerate life in proportion to their maximum life",
                     "ordinary hits do not", "Prevent Monster Heal does not affect the six classic Ubers",
                     "None of the six classic Ubers is immune to a damage type",
                     "heals the boss by 20% of its maximum life",
                     "heals every living boss of the fight by 20% of its maximum life",
                     "Static Field does no damage to Diablo-Clone, Rathma, Mendeln or Lucion",
                     "its lightning resistance debuff does land on them",
                     "It damages Diablo-Clone's skeletons like other monsters",
                     "a block stops the whole hit", "Players stop them", "Entering again gives no protection",
                     "in PD2 the novas pass through both",
                     "It rises with the tier and with each player entry made before that boss appears, not with later ones.",
                     "deals 20%, 26% or 32% of your maximum life (Tier 0, 1, 2)",
                     "cannot be blocked, parried, dodged, avoided or evaded",
                     "Each cast is randomly Amplify Damage (-50% physical resist)",
                     "ends with a small red nova that deals physical damage",
                     "halves the poison damage per second, not its length",
                     "569,500, 642,700 and 633,600 life in a one player game",
                     "1,260, 1,155 and 1,176 defense (3,360, 2,940 and 3,150)"):
            self.assertIn(line, shown.replace("[[", "").replace("]]", ""))
        self.assertNotIn("stone pillar", shown)


@unittest.skipUnless(HAS_TEXT, "needs the pinned pd2rX-wiki checkout")
class ReviewTests(unittest.TestCase):
    @classmethod
    def setUpClass(cls):
        cls.entries = {e["name"]: e for page in monsters.pages(context(CHECKOUT)) for e in page["entries"]}
        cls.shown = " ".join(text(e) for e in cls.entries.values())

    def tables(self, name):
        return [b["rows"] for b in self.entries[name]["blocks"] if b["type"] == "table"]

    def test_uber_tristram_is_opened_by_the_organs(self):
        self.assertNotIn("Pandemonium Talisman", self.shown)
        self.assertIn("cubing Diablo's Horn, Baal's Eye and Mephisto's Brain", self.shown)

    def test_our_own_text_does_not_contradict_itself(self):
        headings = [b["text"] for e in self.entries.values() for b in e["blocks"] if b["type"] == "h3"]
        self.assertNotIn("The transition novas deal cold damage.", headings)
        self.assertIn("Void Knights curse a player who comes close", self.shown)
        self.assertNotIn("curses, notably", self.shown)

    def test_wording_seen_in_game(self):
        self.assertNotIn("which deal deadly", self.shown)
        self.assertNotIn("after sometime", self.shown)

    def test_a_list_in_a_cell_keeps_its_items(self):
        cells = [c for e in self.entries for rows in self.tables(e) for row in rows for c in row]
        self.assertEqual([c for c in cells if "\u2022" in c or ":;" in c], [])
        joined = " ".join(cells)
        self.assertIn("one of:\n- Overlord's Helm\n- Dark Abyss\n", joined)
        self.assertIn("- Tier 0: 1 in 50\n- Tier 1: 1 in 44\n- Tier 2: 1 in 38\nA unique item", joined)
        self.assertIn("alternating with:\n1. Mendeln alone\n2. Rathma alone\n3. Both together", joined)

    def test_an_encounter_overview_keeps_entry_out_of_its_head(self):
        overviews = [rows for name in self.entries for rows in self.tables(name)
                     if any(row[0] == "Entry" for row in rows)]
        self.assertEqual(len(overviews), 3)
        for rows in overviews:
            self.assertEqual(rows[0], ["Topic", "Details"])


# The in-game name of every monster id written by hand in the topic; every one of them is on the page under it.
IN_GAME = {
    "uberandariel": "Lilith", "uberduriel": "Uber Duriel", "uberizual": "Uber Izual",
    "ubermephisto": "Uber Mephisto", "uberdiablo": "Uber Diablo", "uberbaal": "Baal",
    "uberdiablonew": "Diablo Clone", "rathmaBone": "Rathma", "rathmaPoison": "Mendeln", "Lucion": "Lucion",
    "dcloneskele": "Bone Warrior", "dcloneskelearcher": "Skeleton Archer",
    "dcloneskmage_fire": "Burning Dead Mage", "dcloneskmage_ltng": "Horror Mage", "dcloneskmage_cold": "Bone Mage",
    "dcloneskmage_pois": "Horror Mage", "voidKnightCold": "Void Knight", "rathmaTotem": "Conjured Soul",
    "rathmaBloodGolem": "Sanguine Bearer", "LucionSpawn": "Shivering Child",
    "LucionSpawnRanged": "Smouldering Defiler", "LucionSpawnTank": "Anguished Mother",
    "LucionSpawner": "Veiled Portal", "countess": "Dark Stalker", "bloodraven": "Blood Raven",
    "summoner": "The Summoner", "bloodwitch": "Huntress", "nihlathakboss": "Nihlathak", "izual": "Izual",
}


class MonsterIdTests(unittest.TestCase):
    def test_every_hand_written_id_is_the_monster_its_label_names(self):
        built = context()
        stats = monsters.rows_by(built, "monstats", "Id")
        uniques = monsters.rows_by(built, "superuniques", "Superunique")
        listed = (*monsters.UBERS, *monsters.CLONE, *monsters.RATHMA, *monsters.LUCION, *monsters.HOLDERS)
        for label, ident in listed:
            ident = uniques[ident]["Class"] if ident in uniques else ident
            row = stats[ident]
            name = re.sub("\xffc.", "", built.gen.tr(row["NameStr"], row["NameStr"]))
            self.assertEqual(name, IN_GAME.get(ident), (label, ident))
        labels = [label for label, _ident in (*monsters.CLONE, *monsters.RATHMA, *monsters.LUCION)]
        for label in ("Void Knights", "Bone Warriors", "Veiled Portals"):
            self.assertIn(label, labels)
        self.assertIn(("Uber Andariel (Lilith)", "uberandariel"), monsters.UBERS)

    def test_the_void_knights_row_is_that_of_all_four_void_knights(self):
        built = context()
        shown = monsters.stat_tables(built, monsters.RATHMA)
        knights = [("Void Knights", f"voidKnight{kind}") for kind in ("Cold", "Fire", "Poison", "Phys")]
        for knight in knights:
            for table, own in zip(shown, monsters.stat_tables(built, [knight])):
                self.assertIn(own["rows"][1], table["rows"], knight)


@unittest.skipUnless(HAS_TEXT, "needs the pinned pd2rX-wiki checkout")
class FixRoundTests(unittest.TestCase):
    @classmethod
    def setUpClass(cls):
        cls.entries = {e["name"]: e for page in monsters.pages(context(CHECKOUT)) for e in page["entries"]}
        cls.shown = " ".join(text(e) for e in cls.entries.values())

    def test_the_four_curses_are_named(self):
        shown = text(self.entries["Rathma and Mendeln"])
        for curse in ("Amplify Damage (", "Weaken (", "Lower Resist (", "Decrepify ("):
            self.assertEqual(shown.count(curse), 1, curse)

    def test_pinnacle_wording(self):
        for gone in ("fights have slightly", "uses slow, weaker", "never visible and invulnerable"):
            self.assertNotIn(gone, self.shown)
        for kept in ("fights has slightly", "uses a slow, weaker wave", "He cannot take damage while he disappears."):
            self.assertIn(kept, self.shown)

    def test_each_item_of_an_overview_cell_has_its_own_line(self):
        block = next(b for b in self.entries[monsters.PINNACLE]["blocks"] if b.get("lines"))
        rows = {row[0]: row[1:] for row in block["rows"]}
        self.assertEqual(rows["Main hazards"][2].split("\n"),
                         ["Lightning novas", "Ground lightning", "Minion-spawning portals", "Stunning attacks"])
        self.assertIn("- Overlord's Helm", rows["Possible rewards"][0].split("\n"))
        self.assertIn("1. Mendeln alone", rows["Fight structure"][1].split("\n"))

        column = pages.Column(font.load(ROOT))
        renderer.line_table(column, block["rows"])
        written = [line for node in column.children if node["type"] == "TextBoxWidget"
                   for line in node["fields"]["text"].split("\n")]
        self.assertIn("Stunning attacks", written)
        self.assertIn("Ground lightning", written)
        page = []
        site.render(SimpleNamespace(add=page.append, heading=lambda *a, **k: None),
                    {"level": 2, "title": "t", "blocks": [block], "links": {}}, None)
        self.assertIn("Ground lightning<br>Minion-spawning portals", "".join(page))


if __name__ == "__main__":
    unittest.main()
