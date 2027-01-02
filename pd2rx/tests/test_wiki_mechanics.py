import json
import re
import sys
import tempfile
import unittest
import unittest.mock
from collections import Counter
from pathlib import Path

ROOT = Path(__file__).resolve().parents[2]
sys.path.insert(0, str(ROOT / "pd2rx" / "tools"))
from wiki import content, corrections  # noqa: E402
from wiki.game import font  # noqa: E402
from wiki.game.renderers import mechanics as game_mechanics  # noqa: E402
from wiki.site import mechanics as site_mechanics  # noqa: E402
from wiki.topics import _mechanics_tables as tables  # noqa: E402
from wiki.topics import _mechanics_wikitext as wikitext  # noqa: E402
from wiki.topics import mechanics  # noqa: E402

PAGE = (Path(__file__).parent / "test_wiki_mechanics_general.wiki").read_text(encoding="utf-8")
# the lines of PAGES-READY.md's "General Changes" corrections table, one number per row
# A row whose wiki line is true has no correction: 137 since #2178
ROWS = (12, 39, 40, 41, 42, 50, 59, 60, 62, 64, 65, 84, 90, 91, 98, 107, 107, 122, 131, 135, 139, 171, 231, 234)
# the same for its "Game Mechanics" table; 135 and 170 and 371 and 481 are more than one change
GAME_PAGE = (Path(__file__).parent / "test_wiki_mechanics_game.wiki").read_text(encoding="utf-8")
GAME_ROWS = (8, 9, 31, 39, 81, 85, 90, 135, 135, 170, 170, 294, 298, 300, 334, 371, 371, 382, 392, 401, 426,
             467, 477, 479, 481, 481, 481, 481, 518, 520, 574, 630)


def context(tree=None):
    found = content.Context(ROOT, content.load_corrections(ROOT / "pd2rx/wiki/corrections"), None, None)
    if tree:
        found.gen.tables.root = Path(tree)
    return found


class MechanicsTopic(unittest.TestCase):
    def test_density_stands_under_general_balancing(self):
        page = next(p for p in mechanics.build(context())["pages"] if p["id"] == "General Changes")
        self.assertEqual([entry["name"] for entry in page["entries"]], ["General Balancing"])
        rows = page["entries"][0]["blocks"][0]["rows"]
        self.assertEqual([r[0] for r in rows[1:]], list(mechanics.ZONES))
        self.assertTrue(all(r[1].isdigit() for r in rows[1:]))

    def test_no_pages_without_the_tables(self):
        with tempfile.TemporaryDirectory() as tree:
            (Path(tree) / "files/data/global/excel").mkdir(parents=True)
            self.assertEqual(mechanics.build(context(tree))["pages"], [])


class Wikitext(unittest.TestCase):
    def test_paragraphs_lists_headings_and_links(self):
        body = ("<noinclude>One [[Zones#Level|zones]]\nline.</noinclude>\n\n* ''.kills'' and [[All Items]]\n"
                "** [[#Here|below]]\n==== Sub ====\n: Also see: [[Bugs]]\n")
        self.assertEqual(wikitext.blocks(body), [
            {"type": "p", "text": "One [[Zones|zones]] line."},
            {"type": "ul", "items": [".kills and [[All Items]]"], "depth": 0},
            {"type": "ul", "items": ["below"], "depth": 1},
            {"type": "h3", "text": "Sub"},
            {"type": "p", "text": "Also see: [[Bugs]]"}])

    def test_table_repeats_spanned_cells(self):
        body = ('{| class="wikitable"\n! Level !! colspan="2" | Damage\n|-\n| rowspan="2" | 1 || [[A|a]] || 3\n'
                "|-\n| 4\n| 5\n|}\n")
        self.assertEqual(wikitext.blocks(body), [{"type": "table", "rows": [
            ["Level", "Damage", "Damage"], ["1", "[[A|a]]", "3"], ["1", "4", "5"]]}])

    def test_a_collapsed_box_draws_as_its_content(self):
        body = ('{| class="non-table mw-collapsible"\n|+ Example\n|-\n|\n* One\n\nText.\n{| class="wikitable"\n'
                "! A\n|-\n| 1\n|}\n|}\nAfter.\n")
        self.assertEqual(wikitext.blocks(body), [
            {"type": "h3", "text": "Example"},
            {"type": "ul", "items": ["One"], "depth": 0},
            {"type": "p", "text": "Text."},
            {"type": "table", "rows": [["A"], ["1"]]},
            {"type": "p", "text": "After."}])

    def test_indented_lines_are_lists_or_paragraphs_of_their_own(self):
        self.assertEqual(wikitext.blocks(":CC = chance\nTotal\n:* One\n:: Two\n"), [
            {"type": "p", "text": "CC = chance"},
            {"type": "p", "text": "Total"},
            {"type": "ul", "items": ["One"], "depth": 0},
            {"type": "p", "text": "Two"}])

    def test_a_coloured_word_keeps_its_neighbours(self):
        body = '[<span class="a">Life</span>/<span class="b">Mana</span>] one<br />two'
        self.assertEqual(wikitext.inline(body), "[Life/Mana] one two")

    def test_sections_end_at_the_next_heading(self):
        found = wikitext.sections("intro\n== A ==\na\n=== B ===\nb\n==== C ====\nc\n")
        self.assertEqual([(level, name) for level, name, _ in found], [(0, None), (2, "A"), (3, "B")])
        self.assertIn("==== C ====", found[2][2])


# lines added once code or a game check had settled them on both sides
SHOWN = (
    "* Targeting monsters has been improved - if you hold the button on an enemy and it dies, most attack skills "
    "continue instead of your character stopping all actions\n",
    "* Most active skills can be bound to left click, including auras, curses and Teleport. Self-buffs (Energy "
    "Shield, Enchant, the cold armors, Fade), most summons, Werewolf and Werebear, Shout, Battle Orders, Battle "
    "Command and most Assassin traps can only be bound to right click.\n",
    "* You can carry several Wirt's Legs at once.\n",
    "(activates the skill when the key is pressed rather than just switching to the skill)\n",
    "* Options for auto-partying\n",
    "* Chat log persists between games\n",
    "* Item names on the ground can stay on, or be shown with the Show Items key.\n",
    "* The red portal to Nihlathak's Temple in Harrogath near Anya no longer closes permanently",
    "at least its required level + 7: item level 13 for level 6 skills, 19 for 12, 25 for 18, 31 for 24 and 37 for 30",
    "Level 1 skills can roll at any item level. Warlock items are the exception: they keep Diablo II: "
    "Resurrected's own roll.",
    "(Holy Shield, Smite, most Barbarian combat skills, Poison Strike on Necromancer shields)",
    "to mercenaries and pets, and can be further reduced by Physical Damage Reduction",
    "* Dolls have a small delay before exploding when killed\n",
    "* Traps and Shadows no longer reduce the number of champion and unique packs that spawn nearby\n",
    "* Auras no longer change the speed of a Charge already under way\n",
    "* Cloak of Shadows can be cast at the Ancients on Arreat Summit, but not in the Pandemonium Event areas, at "
    "Uber Tristram, in the arenas of the Diablo Clone, Rathma and Lucion, or in some endgame maps\n",
    "* Quest items cannot be upgraded.\n",
    "* Fixed a bug which caused excess MDR to apply to physical damage",
)


class GeneralChangesCorrections(unittest.TestCase):
    TITLE, TEXT, SHEET, SHOWN = "General Changes", PAGE, ROWS, SHOWN

    def setUp(self):
        path = ROOT / "pd2rx/wiki/corrections/mechanics.json"
        self.entries = [e for e in json.loads(path.read_text(encoding="utf-8")) if e["page"] == self.TITLE]

    def test_every_row_of_the_fact_sheet_has_its_correction(self):
        found = (re.match(r"PAGES-READY line (\d+):", e["why"]) for e in self.entries)
        self.assertEqual(Counter(int(m[1]) for m in found if m), Counter(self.SHEET))

    def test_the_settled_lines_are_shown(self):
        shown = "".join(corrections.apply(body, [e for e in self.entries if e["section"] == (name or mechanics.INTRO)])[0]
                        for _level, name, body in wikitext.sections(self.TEXT))
        for text in self.SHOWN:
            self.assertIn(text, shown)

    def test_each_correction_applies_once_to_the_page(self):
        left = list(self.entries)
        for _level, name, body in wikitext.sections(self.TEXT):
            mine = [e for e in left if e["section"] == (name or mechanics.INTRO)]
            text, applied, flagged = corrections.apply(body, mine)
            self.assertEqual((flagged, len(applied)), ([], len(mine)), name)
            for entry in mine:
                left.remove(entry)
                if entry["text"] and entry["find"] not in entry["text"]:
                    self.assertNotIn(entry["find"], text, entry["why"])
                    self.assertIn(entry["text"], text, entry["why"])
        self.assertEqual(left, [])


class GameMechanicsCorrections(GeneralChangesCorrections):
    TITLE, TEXT, SHEET = "Game Mechanics", GAME_PAGE, GAME_ROWS
    SHOWN = ("The exceptions are the Diablo Clone and its minions, Rathma, Mendeln, "
             "Rathma's Conjured Souls, the Void Knights, and [[Lucion]] and its minions.",)

    def page_blocks(self):
        found = []
        for _level, name, body in wikitext.sections(self.TEXT):
            mine = [e for e in self.entries if e["section"] == (name or mechanics.INTRO)]
            found += wikitext.blocks(corrections.apply(body, mine)[0])
        return found

    def test_the_splash_tiers_are_drawn(self):
        drawn = json.dumps(self.page_blocks())
        for text in ("Your splash tier sets the base splash radius", "You and your mercenary have no limit"):
            self.assertIn(text, drawn)

    def test_no_markup_the_pages_cannot_draw_is_left(self):
        drawn = json.dumps(self.page_blocks())
        for markup in ("frac{", "lfloor", "{|", "|}", "omod", "theamazonbasin", "discord"):
            self.assertNotIn(markup, drawn)


BREAKPOINT_PAGE = (Path(__file__).parent / "test_wiki_mechanics_breakpoints.wiki").read_text(encoding="utf-8")


class BreakpointCorrections(GeneralChangesCorrections):
    TITLE, TEXT = "Breakpoints", BREAKPOINT_PAGE
    # the Act 2 mercenary's Jab: frames 26 to 2, its first and its second hit
    SHOWN = tuple("! %s\n|%s\n" % (hit, "||".join(" %s " % v for v in row)) for hit, row in (
        ("Hit 1", [""] * 19 + [-20, -16, 0, 25, 67, ""]),
        ("Hit 2 (from the start of the attack)", [""] * 14 + [-20, -17, -9, 0, 13, 29, 50] + [""] * 4)))

    def test_every_row_of_the_fact_sheet_has_its_correction(self):
        # PAGES-READY.md's Breakpoints tables became one correction per changed wiki line
        found = Counter(e["section"] for e in self.entries)
        self.assertEqual(found, Counter({
            "Introduction": 5, "Faster Hit Recovery": 3, "Faster Block Rate": 1, "Attack Speed": 4, "Standard": 56,
            "Multi-Hit Skills": 45, "Wereform": 90, "OSkill Wereform": 279, "Attack Speed Thresholds": 2,
            "Faster Run/Walk Thresholds": 2, "Magic Find Thresholds": 2}))


class BreakpointPage(unittest.TestCase):
    @classmethod
    def setUpClass(cls):
        found = context()
        found.page = lambda title: BREAKPOINT_PAGE
        with unittest.mock.patch.object(mechanics, "links_built", return_value={}):
            cls.entries = {e["name"]: e["imported"]["blocks"] for e in mechanics.entries(found, "Breakpoints", {})}

    def tables(self, name):
        return [block["rows"] for block in self.entries[name] if block["type"] == "table"]

    def test_every_table_of_the_wiki_page_is_drawn(self):
        with_tables = [name or mechanics.INTRO for _level, name, body in wikitext.sections(BREAKPOINT_PAGE)
                       if any(b["type"] == "table" for b in wikitext.blocks(body))]
        self.assertEqual(len(with_tables), 10)
        for name in with_tables:
            self.assertTrue(self.tables(name), name)
        # the OSkill table is one table per class
        self.assertEqual(len(self.tables("OSkill Wereform")), 6)

    def test_no_table_is_too_wide_to_read_in_game(self):
        for name in self.entries:
            for rows in self.tables(name):
                self.assertLessEqual(len(rows[0]), 12, name)
                self.assertTrue(all(len(row) == len(rows[0]) for row in rows), name)

    def test_a_breakpoint_row_lists_each_value_with_its_frames(self):
        rows = self.tables("Faster Cast Rate")[0]
        self.assertEqual(rows[0], ["Animation Type", "FCR needed (frames)"])
        self.assertIn(["Amazon", "0 (19), 7 (18), 14 (17), 22 (16), 32 (15), 48 (14), 68 (13), 99 (12), 152 (11)"],
                      rows)
        rows = self.tables("Wereform")[0]
        self.assertEqual(rows[0], ["Animation", "1H", "2H spear", "2H other", "Bow", "Xbow", "TAS needed (frames)"])
        self.assertEqual(rows[1][:6], ["Werebear Attack", "-20", "-3", "", "", ""])
        self.assertTrue(rows[1][6].startswith("-18 (33), -15 (32), "), rows[1][6])

    def test_the_two_row_threshold_tables_stand_on_end(self):
        rows = self.tables("Attack Speed Thresholds")[0]
        self.assertEqual(rows[0], ["Item IAS", "Gives"] * 4)
        pairs = [(row[i], row[i + 1]) for i in range(0, 8, 2) for row in rows[1:] if row[i]]
        self.assertEqual((pairs[0], pairs[1], len(pairs)), (("2", "1"), ("3", "2"), 100))

    def rows_of(self, name, first):
        return [row for rows in self.tables(name) for row in rows if row[0] == first]

    def test_attack_tables_count_total_attack_speed(self):
        for name in ("Standard", "Multi-Hit Skills", "Wereform", "OSkill Wereform"):
            self.assertEqual({rows[0][-1] for rows in self.tables(name)}, {"TAS needed (frames)"}, name)
        self.assertEqual(self.tables("Faster Hit Recovery")[0][0][-1], "FHR needed (frames)")

    def test_the_weapon_columns_are_explained(self):
        for name in ("Wereform", "OSkill Wereform"):
            self.assertIn(tables.WEAPON_NOTE, self.entries[name])
        found = [{"name": name, "level": 3, "blocks": [], "links": {}, "corrections": [],
                  "imported": {"blocks": self.entries.get(name, [])}} for name in ("Faster Cast Rate", "Wereform", "OSkill Wereform")]
        second = dict(mechanics.split("Breakpoints", found))["OSkill Wereform 2"]
        self.assertIn(tables.WEAPON_NOTE, second[0]["imported"]["blocks"])

    def test_the_amazon_swing_column_has_no_bow(self):
        heads = [rows[0] for rows in self.tables("OSkill Wereform") if "Bow" in rows[0]]
        self.assertFalse([head for head in heads if "1H swing, bow" in head])

    def test_assassin_traps_have_their_own_row(self):
        rows = self.tables("Standard")[0]
        found = {row[1]: row[-1] for row in rows if row[0] == "Assassin"}
        self.assertTrue(found["Bow, Thrown"].endswith("46 (10), 61 (9)"), found["Bow, Thrown"])
        self.assertTrue(found["[[Traps]]"].endswith("47 (10), 61 (9)"), found["[[Traps]]"])
        self.assertEqual(found["[[Traps]]"].split(", 46")[0].split(", 47")[0], found["Bow, Thrown"].split(", 46")[0])
        self.assertIn("[[Dragon Claw]]", found)

    def test_the_strafe_and_fend_rows_are_pd2rx_values(self):
        rows = self.tables("Multi-Hit Skills")[0]
        at = next(i for i, row in enumerate(rows) if row[1] == "[[Strafe]] (Crossbow)")
        self.assertEqual([row[-1] for row in rows[at:at + 4]], [
            "-10 (9), -2 (8), 13 (7), 31 (6), 57 (5)", "-10 (5), 9 (4), 46 (3)", "-10 (5), 9 (4), 46 (3)",
            "-10 (15), -6 (14), 0 (13), 8 (12), 17 (11), 27 (10), 40 (9), 56 (8), 75 (7)"])
        fend = next(row for row in rows if row[1] == "[[Fend]] (1H)")
        self.assertTrue(fend[-1].endswith("41 (5), 75 (4)"), fend[-1])

    def test_blade_fury_and_the_measured_rogue_strafe_are_stated(self):
        text = json.dumps(self.entries)
        for there in ("at least 4 frames apart while it is held (5 in the original game)", "do not apply to it",
                      "Long Battle Bow (base speed 10): it fires 5 arrows, 4 frames apart",
                      "12 frames after it with +105%"):
            self.assertIn(there, text)
        self.assertNotIn("is now affected by attack speed", text)

    def test_no_breakpoint_reason_leaves_a_shown_row_open(self):
        for entry in json.loads((ROOT / "pd2rx/wiki/corrections/mechanics.json").read_text(encoding="utf-8")):
            if entry["page"] == "Breakpoints" and entry["text"] and entry["section"] != "Introduction":
                self.assertNotRegex(entry["why"], r"(?i)\bopen\b|unread|not read|live count|^left off")

    def test_the_magic_find_text_has_no_joined_words(self):
        self.assertNotIn("eachother", json.dumps(self.entries["Magic Find Thresholds"]))

    def test_no_run_walk_value_reaches_the_cap(self):
        rows = self.tables("Faster Run/Walk Thresholds")[0]
        pairs = [(row[i], row[i + 1]) for i in range(0, 8, 2) for row in rows[1:] if row[i]]
        self.assertEqual(pairs[-1], ("22350", "149"))

    def test_the_notes_and_links_of_the_attack_pages_are_right(self):
        text = json.dumps(self.entries)
        for gone in ("colored", "multiple speeds", "further below", "Breakpoints#IAS", "Breakpoints|IAS",
                     "Breakpoints|Effective", "Breakpoints|wereform"):
            self.assertNotIn(gone, text)
        speed = json.dumps(self.entries["Attack Speed"])
        for there in ("[[Thresholds|IAS thresholds]]", "[[Thresholds|Effective Item IAS]]", "[[Wereform|wereform]]"):
            self.assertIn(there, speed)
        self.assertIn("first TAS that reaches", json.dumps(self.entries["Multi-Hit Skills"]))

    def test_the_thresholds_introduction_stands_on_their_page(self):
        intro = "thresholds emerge due to formula values being rounded"
        self.assertNotIn(intro, json.dumps(self.entries["OSkill Wereform"]))
        self.assertIn(intro, json.dumps(self.entries["Attack Speed Thresholds"]))
        title = "Diminishing Return Thresholds"
        self.assertNotIn(title, json.dumps(self.entries["OSkill Wereform"]))
        self.assertIn(title, json.dumps(self.entries["Attack Speed Thresholds"]))

    def test_a_level_one_heading_is_not_drawn_as_text(self):
        self.assertNotIn("=Changes=", json.dumps(self.entries))


class BreakpointDrawing(unittest.TestCase):
    def test_a_table_is_one_text_box_per_column_with_rows_on_the_same_lines(self):
        rows = [["Animation", "IAS"]] + [[f"a{i}", "9 (9), " * (60 if i == 1 else 1)] for i in range(7)]
        rows[3][0] = ""
        entry = {"name": "Standard", "level": 3, "links": {}, "blocks": [],
                 "imported": {"blocks": [{"type": "table", "rows": rows}]}}
        page = {"id": "Breakpoints", "title": "Breakpoints", "label": "Breakpoints", "wiki_page": "Breakpoints",
                "entries": [entry]}
        column = game_mechanics.page(font.load(ROOT), {"title": "Mechanics"}, page)[3]
        texts = [w["fields"]["text"].split("\n") for w in column.children if w["type"] == "TextBoxWidget"]
        self.assertEqual(texts[1:3], [["Animation"], ["IAS"]])  # after the section's heading
        first, second = texts[3:]
        self.assertEqual(len(first), len(second))
        self.assertGreater(len(first), 8)  # the long cell wraps, and a blank line follows the fifth row
        self.assertEqual([line for line in first if line.strip()], ["a0", "a1", "-", "a3", "a4", "a5", "a6"])


    def test_a_long_table_repeats_its_heading_row_in_boxes_of_thirty_rows(self):
        rows = [["Animation", "IAS"]] + [[f"a{i}", "9 (9)"] for i in range(70)]
        entry = {"name": "Standard", "level": 3, "links": {}, "blocks": [],
                 "imported": {"blocks": [{"type": "table", "rows": rows}]}}
        page = {"id": "Breakpoints", "title": "Breakpoints", "label": "Breakpoints", "wiki_page": "Breakpoints",
                "entries": [entry]}
        column = game_mechanics.page(font.load(ROOT), {"title": "Mechanics"}, page)[3]
        texts = [w["fields"]["text"] for w in column.children if w["type"] == "TextBoxWidget"]
        self.assertEqual(texts.count("Animation"), 3)
        self.assertEqual([t.split()[0] for t in texts if t.startswith("a") and t != "Animation"], ["a0", "a30", "a60"])


class Headings(unittest.TestCase):
    def test_a_heading_stays_when_only_its_subsections_have_text(self):
        # Introduction, a chapter of subsections only, its two, a left-off chapter with a left-off subsection
        found = mechanics.shown([(0, False), (2, False), (3, False), (3, True), (2, False), (3, False), (2, True)])
        self.assertEqual(found, [0, 2, 0, 3, 0, 0, 2])


    def test_the_website_draws_a_heading_that_has_no_text_of_its_own(self):
        drawn = []

        class Page:
            def heading(self, level, name, entry):
                drawn.append(name)

        site_mechanics.render(Page(), {"name": "Chapter", "level": 2, "blocks": [], "links": {}}, None)
        self.assertEqual(drawn, ["Chapter"])


class SplitPages(unittest.TestCase):
    def test_game_mechanics_splits_at_a_section_of_the_wiki(self):
        entries = [{"name": name} for name in ("Introduction", "Crushing Blow", "Open Wounds", "Distance")]
        first, second = mechanics.split("Game Mechanics", entries)
        self.assertEqual(first[0], "Game Mechanics")
        self.assertEqual([(e["name"], e.get("level")) for e in first[1]],
                         [("Introduction", None), ("Crushing Blow", None), ("Open Wounds", 0), ("Distance", 0)])
        self.assertEqual((second[0], [e["name"] for e in second[1]]), ("Game Mechanics 2", ["Open Wounds", "Distance"]))

    def test_breakpoints_splits_at_sections_and_inside_the_oskill_section(self):
        oskill = [{"type": "h3", "text": "Amazon weapon thresholds"}, {"type": "p", "text": "one"},
                  {"type": "h3", "text": "Paladin weapon thresholds"}, {"type": "p", "text": "two"}]
        entries = [{"name": name, "level": 2, "blocks": [], "imported": {"blocks": blocks}} for name, blocks in
                   (("Faster Cast Rate", []), ("Wereform", []), ("OSkill Wereform", oskill),
                    ("Attack Speed Thresholds", []), ("Magic Find Thresholds", []))]
        pages = mechanics.split("Breakpoints", entries)
        self.assertEqual([title for title, _ in pages],
                         ["Breakpoints", "Wereform", "OSkill Wereform", "OSkill Wereform 2", "Thresholds"])
        self.assertEqual([e["name"] for e in pages[0][1] if e["level"]], ["Faster Cast Rate"])
        self.assertEqual(pages[0][1][0]["imported"]["blocks"][-1]["text"],
                         "[[Wereform]] - [[OSkill Wereform]] - [[OSkill Wereform 2]] - [[Thresholds]]")
        self.assertEqual(pages[2][1][0]["imported"]["blocks"], oskill[:2])
        self.assertEqual(pages[3][1][0]["imported"]["blocks"][2:], oskill[2:])
        self.assertEqual([e["name"] for e in pages[4][1]], ["Attack Speed Thresholds", "Magic Find Thresholds"])

    def test_a_page_without_that_section_stays_whole(self):
        entries = [{"name": "General Balancing"}]
        self.assertEqual(mechanics.split("General Changes", entries), [("General Changes", entries)])


class MovedSections(unittest.TestCase):
    def test_a_link_to_a_moved_section_opens_the_page_it_is_on(self):
        texts = {"General Changes": PAGE, "Game Mechanics": GAME_PAGE, "Breakpoints": BREAKPOINT_PAGE}
        moved = mechanics.moved_sections(texts.get)
        link = re.compile(r"\[\[((?:Game[_ ]Mechanics|Breakpoints)#[^\]|]*)")
        found = {target.strip(): wikitext.inline(wikitext.retarget(f"[[{target}|x]]", moved))[2:-4]
                 for text in texts.values() for target in link.findall(text)}
        self.assertEqual(found, {
            "Breakpoints#Attack_Speed_Thresholds": "Thresholds",
            "Breakpoints#Faster_Run/Walk_Thresholds": "Thresholds",
            "Breakpoints#IAS": "Breakpoints", "Breakpoints#Multi": "Breakpoints",
            "Breakpoints#Standard": "Breakpoints", "Breakpoints#Wereform": "Wereform",
            "Game_Mechanics#Behavior_of_-enemy_resists": "Game Mechanics 2",
            "Game_Mechanics#Critical_damage": "Game Mechanics", "Game_Mechanics#Melee_Splash": "Game Mechanics",
            "Game_Mechanics#What's_different_in_PD2?": "Game Mechanics 2"})

    def test_the_built_page_links_to_the_page_of_the_section(self):
        found = context()
        found.page = {"Game Mechanics": GAME_PAGE, "Breakpoints": BREAKPOINT_PAGE}.get
        with unittest.mock.patch.object(mechanics, "links_built", return_value={}):
            drawn = json.dumps(mechanics.entries(found, "Game Mechanics", {}))
        self.assertIn("[[Thresholds|Faster Run/Walk Thresholds]]", drawn)


class Readable(unittest.TestCase):
    def test_a_wide_table_stands_on_end(self):
        rows = [["Player Count", "1", "2", "3", "4", "5"], ["Life", "a", "b", "c", "d", "e"]]
        self.assertEqual(tables.upright([{"type": "table", "rows": rows}])[0]["rows"][:2],
                         [["Player Count", "Life"], ["1", "a"]])

    def test_a_sub_item_stands_further_in_than_its_line(self):
        entry = {"name": "Item Changes", "level": 0, "links": {}, "blocks": [
            {"type": "ul", "items": ["line"], "depth": 0}, {"type": "ul", "items": ["under it"], "depth": 1}]}
        page = {"id": "General Changes", "title": "General Changes", "label": "General Changes",
                "wiki_page": "General Changes", "entries": [entry]}
        column = game_mechanics.page(font.load(ROOT), {"title": "Mechanics"}, page)[3]
        first, second = [w["fields"]["rect"]["x"] for w in column.children if w["type"] == "TextBoxWidget"]
        self.assertLess(first, second)


if __name__ == "__main__":
    unittest.main()
