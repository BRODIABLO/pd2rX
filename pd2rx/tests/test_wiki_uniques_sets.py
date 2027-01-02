import re
import sys
import tempfile
import unittest
from pathlib import Path
from types import SimpleNamespace

ROOT = Path(__file__).resolve().parents[2]
sys.path.insert(0, str(ROOT / "pd2rx" / "tools"))

from wiki import content, corrections, marks  # noqa: E402
from wiki.game import font, pages  # noqa: E402
from wiki.game.renderers import items  # noqa: E402
from wiki.site import page as site_page  # noqa: E402
from wiki.topics import uniques_sets, uniques_sets_armor, uniques_sets_sets  # noqa: E402

RAW = re.compile(r"[a-z0-9]_[a-z]|^[a-z][a-z0-9_-]*: |%[+dis]|\u2014|^$|[a-z]+/[a-z]+:")


class UniquesSetsTest(unittest.TestCase):
    @classmethod
    def setUpClass(cls):
        cls.context = content.Context(ROOT, [], None, None)
        cls.topics = [m.build(cls.context) for m in (uniques_sets, uniques_sets_armor, uniques_sets_sets)]
        cls.blocks = [b for t in cls.topics for p in t["pages"] for e in p["entries"] for b in e["blocks"]]

    def test_every_enabled_item_is_on_a_page(self):
        table = self.context.gen.tables.table
        gen = self.context.gen
        rows = [(r, r.get("code", r.get("item"))) for name in ("uniqueitems", "setitems") for r in table(name)
                if uniques_sets.enabled(r)]
        rows = [(r, code) for r, code in rows if code in gen.bases]
        left_out = [r["index"] for r, code in rows if not uniques_sets.page_of(gen, code)]
        self.assertEqual([name for name in left_out if not name.endswith(" Map")], [])
        made = 1  # Kadala's Heirloom, which the game builds in code
        imbued_or_dropped = len([r for r in table("uniqueitems") if r["index"] in uniques_sets.OBTAINED])
        self.assertEqual(len([b for b in self.blocks if b["title"] != "Set bonuses"]),
                         len(rows) - len(left_out) + imbued_or_dropped + made)

    def test_every_unique_a_player_can_get_is_on_a_page(self):
        gen = self.context.gen
        titles = {b["title"].split(" (")[0] for b in self.blocks}
        missing = {uniques_sets.name_of(gen, r) for r in gen.tables.table("uniqueitems")
                   if r["code"] in gen.bases and r["*ID"] != "" and r["disabled"] != "1"
                   and uniques_sets.page_of(gen, r["code"])} - titles
        # Never dropped or made: the Sunder charms are cut (#2299) and their crafted forms need one of them; Darkfear
        # has no drop or recipe; Embersworn never drops; the rest are the developers' own.
        cut = ("Cold Rupture", "Flame Rift", "Crack of the Heavens", "Rotting Fissure", "Bone Break", "Black Cleft")
        allowed = ("Darkfear", "Embersworn", "Developers Bag Of Tricks")
        self.assertEqual(sorted(n for n in missing if not n.endswith((*cut, *allowed)) and "Trophy" not in n), [])
        heirloom = next(b for b in self.blocks if b["title"] == "Kadala's Heirloom")["lines"]
        self.assertEqual([x for x in heirloom if "Skill Levels" in x or "+[-" in x], [])
        self.assertIn("+1 to Magic Skills, Magic Damage Taken Reduced by [6-10], All Resistances -[3-5]%", heirloom)
        for name in ("Armageddon's Blade", "Defender's Bile", "Guardian's Light", "Kadala's Heirloom"):
            self.assertIn(name, titles)

    def test_the_heirloom_is_what_the_gheed_code_builds(self):
        code = (ROOT / "plugin/core-events/maps/gheed_store.cpp").read_text(encoding="utf-8")
        found = code[code.index("HeirloomFixed[]"):code.index("HeirloomRow[]")]
        cells = [(c, int(a), int(b)) for c, a, b in re.findall(r'\{"([^"]+)", (-?\d+), (-?\d+)\}', found)]
        ours = [*uniques_sets.HEIRLOOM_FIXED, *(cell for row in uniques_sets.HEIRLOOM_SETS for cell in row)]
        self.assertEqual(ours, cells)

    def test_every_line_is_readable_game_text(self):
        bad = [(b["title"], x) for b in self.blocks for x in [*b["lines"], *b["bonuses"]] if RAW.search(x)]
        self.assertEqual(bad, [])
        self.assertEqual(sorted(self.context.properties.unknown), [])

    def test_damage_and_defense_are_labelled_as_the_base_items(self):
        meta = [m for b in self.blocks for m in b["meta"]]
        self.assertEqual([m for m in meta if re.match(r"(?!Base )[^:]*(Damage|Defense):", m)], [])
        labels = {m.split(":")[0] for m in meta}
        for label in ("Defense", "Damage", "Two-Hand Damage", "Throw Damage", "Smite Damage", "Kick Damage"):
            self.assertIn(f"Base {label}", labels)

    def test_the_box_shows_the_item_not_its_plain_base(self):
        blocks = {b["title"]: b for b in self.blocks}
        meta = {title: b["meta"] for title, b in blocks.items()}
        self.assertIn("Required Strength: 32", meta["Pus Spitter"])  # Requirements -60%
        self.assertIn("Required Strength: 167", meta["Dark Abyss"])
        self.assertIn("Required Strength: 55", meta["Ghostflame"])  # ethereal: 10 less
        self.assertIn("Required Dexterity: 57", meta["Ghostflame"])
        self.assertIn("Base Defense: 463-525", meta["Spectral Plate"])  # ethereal: a quarter more
        self.assertEqual([m for m in meta["Spectral Plate"] if m.startswith("Durability")], [])
        self.assertIn("+[150-250]% Damage to Undead", blocks["Immortal King's Stone Crusher"]["lines"])  # blunt: 50 more
        self.assertEqual([x for x in blocks["Ursa's Nightmare"]["lines"] if "Splash" in x], [])  # the game applies none
        self.assertEqual([m for b in self.blocks for m in b["meta"] if "\u2013" in m or "\u2014" in m], [])

    def test_property_groups_are_said(self):  # vanilla's propertygroups.txt, which pd2rX does not ship
        lines = {b["title"]: b["lines"] for b in self.blocks}
        self.assertIn("+1 to a random Warlock Skill Tree (Warlock Only)", lines["Wraithstep"])
        start = lines["Opalvein"].index("One of these, at random:")
        self.assertEqual(lines["Opalvein"][start + 1], "+[3-5]% To Magic Skill Damage")
        self.assertIn("+[20-40]% Enhanced Damage", lines["Opalvein"][start:])

    def test_a_random_group_follows_every_fixed_line(self):  # else the fixed lines read as choices
        opalvein = next(b for b in self.blocks if b["title"] == "Opalvein")["lines"]
        self.assertEqual(len(opalvein) - opalvein.index("One of these, at random:"), 7)
        row = {"prop1": "magdam-rand", "min1": "1", "max1": "1", "prop2": "sock", "min2": "1", "max2": "1"}
        said = uniques_sets.lines(self.context, row, [(f"prop{i}", f"par{i}", f"min{i}", f"max{i}") for i in (1, 2)])
        self.assertEqual(said[:2], ["Socketed (1)", "One of these, at random:"])

    def test_the_lines_the_game_words_with_no_text_of_their_own(self):
        lines = {b["title"]: b["lines"] + b["bonuses"] for b in self.blocks}
        self.assertIn("+2 to a random Druid Skill (Druid Only)", lines["Spirit Keeper"])
        self.assertIn("+60% Enhanced Damage per Equipped Ethereal Item", lines["Purgatory"])
        every = [x for b in self.blocks for x in b["lines"] + b["bonuses"]]
        self.assertIn("Visual Fade Effect (full set)", every)
        self.assertEqual([x for x in every if x.startswith("(")], [])

    def test_the_values_the_game_computes_are_said_as_it_shows_them(self):
        lines = {b["title"]: b["lines"] + b["bonuses"] for b in self.blocks}
        for title, line in (
                ("Hellfire Torch", "+2 to a random class's Skill Levels"),
                ("Spirit Ward", "+2 to a random class's Skill Levels"),
                ("Steelgoad", "Hit Causes Monster to Flee +10%"),
                ("Ume's Lament", "Hit Causes Monster to Flee +50%"),
                ("Snowclash", "5% Chance to cast level [7-20] Blizzard when struck"),
                ("Rakescar", "+76 Poison Damage over 2 Seconds"),
                ("Hellplague", "Adds 28-56 Poison Damage over 6 Seconds"),
                ("Basilisk's Quill", "Adds 540-640 Poison Damage over 2 Seconds"),
                ("Cleglaw's Pincers", "+15 Poison Damage over 3 Seconds"),
                ("Uldyssian's Awakening", "+1 to Minimum Damage per point of Energy"),
                ("Hellrack", "Adds 63-324 Fire Damage"), ("Hellrack", "Adds 63-324 Cold Damage"),
                ("Gravenspine", "Adds 4-8 Cold Damage"),
                ("Gleamscythe", "Adds [3-6]-[6-10] Cold Damage")):
            self.assertIn(line, lines[title], title)
        every = [x for b in self.blocks for x in b["lines"] + b["bonuses"]]
        self.assertIn("Adds 13-17 Poison Damage over 3 Seconds (full set)", every)
        self.assertEqual([x for x in every if re.match(r"\+0 |.*to (Minimum|Maximum) Poison Damage", x)], [])
        for title in ("Heart Carver", "Fleshripper", "The Iron Jang Bong", "Gravenspine"):
            joined = [x for x in lines[title] if re.search(r"to (Minimum|Maximum) (Cold )?Damage", x)]
            self.assertEqual(joined, [], title)

    def test_a_blunt_weapon_without_the_stat_says_the_types_own_damage_to_undead(self):
        lines = {b["title"]: b["lines"] for b in self.blocks}
        gen = self.context.gen
        for row in (*gen.tables.table("uniqueitems"), *gen.tables.table("setitems")):
            base = gen.bases.get(row.get("code", row.get("item")))
            title = uniques_sets.name_of(gen, row) if row["index"] else ""
            if title in lines and base and "blun" in gen.ancestors([base["type"], base["type2"]]):
                said = [x for x in lines[title] if x.endswith("% Damage to Undead")]
                self.assertEqual(len(said), 1, title)

    def test_a_set_items_own_bonus_says_what_turns_it_on(self):
        blocks = {b["title"]: b for b in self.blocks}
        self.assertIn("+[10-14] Life after each Kill",
                      blocks["Sazabi's Cobalt Redeemer"]["lines"])
        self.assertEqual(blocks["Sazabi's Cobalt Redeemer"]["bonuses"], [])
        self.assertEqual(blocks["Sazabi's Mental Sheath"]["bonuses"], [])
        ward = blocks["Civerb's Ward"]["bonuses"]
        self.assertTrue(ward[0].endswith("(with Civerb's Icon)"), ward)
        self.assertTrue(ward[1].endswith("(with Civerb's Cudgel)"), ward)

    def test_only_beacon_of_hope_is_marked_as_pd2rx_only(self):
        self.assertEqual([b["title"] for b in self.blocks if "pd2rX" in b["meta"]], ["Beacon of Hope"])

    def test_javelins_are_with_the_throwing_weapons(self):
        pages = {p["id"]: [e["name"] for e in p["entries"]] for t in self.topics[:2] for p in t["pages"]}
        for name in ("Demon's Arch", "Wraith Flight", "Gargoyle's Bite"):
            self.assertIn(name, pages["Throwing"])
            self.assertNotIn(name, pages["Spears"])

    def test_the_small_notes(self):
        blocks = {b["title"]: b for b in self.blocks}
        self.assertEqual([b["title"] for b in self.blocks if "Required Level: 0" in b["meta"]], [])
        entries = {e["name"]: e for t in self.topics for p in t["pages"] for e in p["entries"]}
        for name, title in (("The Spirit Shroud", "The Spirit Shroud"), ("Blood Raven's Charge", "Blood Raven's Charge"),
                            ("Natalya's Odium", "Natalya's Shadow")):
            self.assertTrue(entries[name] and uniques_sets.ALT_SKIN_LINE in blocks[title]["meta"], title)
        for t in self.topics[:2]:
            for page in t["pages"]:
                seen = {}
                for e in page["entries"]:
                    seen.setdefault(e["name"], []).append(tuple(e["blocks"][0]["meta"]))
                for name, metas in seen.items():
                    self.assertEqual(len(set(metas)), len(metas), name)
        body = "Vampire Form turns you into a Vampire. For more information See: [[X|Vampire Form]].\n"
        self.assertEqual(uniques_sets_sets.set_notes(body), ["Vampire Form turns you into a Vampire."])

    def test_the_entries_are_told_apart(self):
        entries = [e for t in self.topics[:2] for p in t["pages"] for e in p["entries"]]
        facets = [e["name"] for e in entries if e["name"].startswith("Rainbow Facet")]
        self.assertEqual(len(set(facets)), 8)
        self.assertIn("Rainbow Facet (Fire, Level Up)", facets)
        self.assertEqual([b["title"] for b in self.blocks if not b["lines"] and not b["bonuses"]], [])
        self.assertEqual([p["title"] for p in self.topics[2]["pages"]],
                         ["Common Sets", "Uncommon Sets", "Class-Focused Sets"])

    def test_no_bonus_asks_for_more_pieces_than_the_set_has(self):
        for entry in (e for p in self.topics[2]["pages"] for e in p["entries"]):
            pieces = len(entry["blocks"]) - 1
            over = [x for b in entry["blocks"] for x in b["bonuses"]
                    if (m := re.search(r"\((\d) items\)$", x)) and int(m[1]) > pieces]
            self.assertEqual(over, [], entry["name"])

    def test_the_skin_table_is_read_in_pd2rs_older_format_and_in_ours(self):
        with tempfile.TemporaryDirectory() as folder:
            path = Path(folder, uniques_sets.ALT_SKINS)
            path.parent.mkdir(parents=True)
            path.write_text('{"Old One", 322, 40, 5, {"a"}},\n{false, "New One", 309, 50, Pick::Fixed, {"b"}},\n',
                            encoding="utf-8")
            context = SimpleNamespace(gen=SimpleNamespace(tables=SimpleNamespace(root=Path(folder))))
            self.assertEqual(uniques_sets.alt_skins(context), {"Old One", "New One"})

    def test_a_skin_a_wiki_note_says_is_noted_on_its_entry(self):
        entry = {"imported": {"notes": [{"text": "A special Alternate skin."}]}, "blocks": [{"row": "A", "meta": []}]}
        uniques_sets.mark_alt_skins(None, entry, {"A"})
        self.assertEqual((entry["alt_skin"], entry["blocks"][0]["meta"]), (True, []))

    def test_a_sets_notes_are_the_prose_outside_boxes_and_tables(self):
        body = ("'''Notes:''' \n\nOnly Hell Bovines drop this set.\n==== Horns ====\n<div class=\"x\">\n"
                "* <p><b>Base Defense:</b> 45</p>\n{| class=\"wikitable\"\n|-\n| +1 to All Skills (Complete Set)\n|}\n"
                "'''Note''': [[Item_Skills#Cow_Form|Cow Form]] turns you into a cow.\n")
        self.assertEqual(uniques_sets_sets.set_notes(body),
                         ["Only Hell Bovines drop this set.", "Cow Form turns you into a cow."])

    def test_a_marked_card_says_so_once_under_the_name(self):
        block = {"title": "Block", "meta": ["Required Level: 1"], "lines": ["+1 to All Skills"], "bonuses": []}
        metrics = font.load(ROOT)

        def card(blocks, checking):
            entry = {"name": "Card", "blocks": [block] * blocks, "checking": checking}
            drawn = items.page(metrics, {"title": "T"}, {"label": "L", "title": "P", "entries": [entry]})[3]
            return [w["fields"] for w in drawn.children]

        for blocks, above in ((1, 1), (2, 1)):  # the widgets above the warning: the name, as title or heading
            with self.subTest(blocks=blocks):
                plain, marked = card(blocks, False), card(blocks, True)
                found = [i for i, w in enumerate(marked) if w.get("text") == marks.LABEL]
                self.assertEqual(found, [2 + above])  # after the card's background and bar
                warning = marked.pop(found[0])
                rect, frame = warning["rect"], marked[0]["rect"]
                self.assertEqual((warning["style"]["fontColor"], warning["style"]["pointSize"]), (pages.RED, 26))
                self.assertLessEqual(metrics.width(marks.LABEL, 26), rect["width"])
                self.assertLessEqual(rect["x"] + rect["width"], frame["x"] + frame["width"])
                self.assertGreaterEqual(rect["y"], marked[found[0] - 1]["rect"]["y"]
                                        + marked[found[0] - 1]["rect"]["height"])
                self.assertLessEqual(rect["y"] + rect["height"], marked[found[0]]["rect"]["y"])
                down = rect["height"]
                self.assertEqual(frame["height"], plain[0]["rect"]["height"] + down)
                for i, (before, after) in enumerate(zip(plain[2:], marked[2:]), 2):
                    self.assertEqual(after["rect"]["y"], before["rect"]["y"] + (down if i >= found[0] else 0))

    def test_the_pages(self):
        ids = [p["id"] for t in self.topics for p in t["pages"]]
        self.assertEqual(len(ids), 26)
        self.assertEqual([p["id"] for t in self.topics for p in t["pages"] if not p["entries"]], [])
        common = [e["name"] for e in self.topics[2]["pages"][0]["entries"]]
        self.assertEqual(len(common), len(uniques_sets_sets.COMMON))


    def test_an_items_notes_are_its_prose_and_bullets_without_the_wikis_pointer(self):
        body = ("<div class=\"item-info-box\">\n* <p><b>Base Durability:</b> 20</p>\n</div>\n"
                "{| class=\"wikitable\"\n|-\n| +1 to All Skills\n|}\n'''Notes:''' \n"
                "*This item drops exclusively from Rathma.\n"
                "* It may drop with an Alternate skin. For more information, see: [[Cosmetics|Alternate Skins]].\n")
        self.assertEqual(uniques_sets.item_notes(body),
                         ["This item drops exclusively from Rathma.", "It may drop with an Alternate skin."])

    def test_a_unique_page_shows_only_the_proven_statements(self):
        lead = "Proven page sentence.\nUnproven page sentence.\n"
        item = "Note: Proven item sentence.\nNote: Unproven item sentence.\n"
        text = f"== Unique Axes ==\n{lead}=== Normal Axes ===\n==== The Gnasher ====\n{item}"
        entries = [{"page": "Axes", "section": section, "wiki_sha": corrections.fingerprint(body), "checked": [name],
                    "why": "test"} for section, body, name in
                   (("Unique Axes", lead, "Proven page"), ("The Gnasher", item, "Proven item"))]
        context = content.Context(ROOT, entries, None, None)
        context.page = lambda title: text if title == "Axes" else None
        page = next(p for p in uniques_sets.build(context)["pages"] if p["id"] == "Axes")
        self.assertEqual([(s["heading"], [b["text"] for b in s["blocks"]]) for s in page["imported_intro"]],
                         [("Unique Axes", ["Proven page sentence."])])
        entry = next(e for e in page["entries"] if e["name"] == "The Gnasher")
        self.assertEqual([n["text"] for n in entry["imported"]["notes"]], ["Proven item sentence."])

    def test_a_correction_in_a_table_row_prints_no_wiki_markup(self):
        text = "== Unique Axes ==\n=== Normal Axes ===\n==== The Gnasher ====\n{|\n| +1 Damage || +2 Damage\n|}\n"
        entries = [{"page": "Axes", "section": "The Gnasher", "text": "| +9 Damage || +2 Damage", "why": "test",
                    "wiki_sha": corrections.fingerprint("{|\n| +1 Damage || +2 Damage\n|}\n"),
                    "find": "| +1 Damage || +2 Damage"}]
        context = content.Context(ROOT, entries, None, None)
        context.page = lambda title: text if title == "Axes" else None
        page = next(p for p in uniques_sets.build(context)["pages"] if p["id"] == "Axes")
        entry = next(e for e in page["entries"] if e["name"] == "The Gnasher")
        self.assertTrue(entry["corrections"])
        self.assertIn("imported", entry)
        self.assertEqual(site_page.notes(entry), "")

if __name__ == "__main__":
    unittest.main()
