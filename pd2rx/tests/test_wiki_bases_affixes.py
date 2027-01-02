import json
import re
import sys
import unittest
from pathlib import Path
from types import SimpleNamespace

ROOT = Path(__file__).resolve().parents[2]
sys.path.insert(0, str(ROOT / "pd2rx" / "tools"))

from wiki import content  # noqa: E402
from wiki.game import font, pages as game  # noqa: E402
from wiki.game.renderers import tables  # noqa: E402
from wiki.topics import _bases_affixes, bases_affixes_new  # noqa: E402


def strings(value):
    if isinstance(value, str):
        yield value
    elif isinstance(value, (dict, list, tuple)):
        for item in value.values() if isinstance(value, dict) else value:
            yield from strings(item)


class Pages(unittest.TestCase):
    @classmethod
    def setUpClass(cls):
        built, _ = content.build(ROOT, [])
        cls.topics = {topic["id"]: topic for topic in built["topics"]}
        cls.pages = {page["id"]: page for topic in built["topics"] for page in topic["pages"]}

    def names(self, page):
        return {entry["name"] for entry in self.pages[page]["entries"]}

    def bases(self):
        return self.pages["Item Bases"]["entries"] + self.pages["Armor Bases"]["entries"]

    def test_bases_runes_and_gems_are_listed(self):
        self.assertIn("Hand Axe", self.names("Item Bases"))
        self.assertIn("Old Book", self.names("Armor Bases"))
        self.assertTrue({"Ber", "Perfect Topaz"} <= self.names("Runes"))

    def test_armor_and_quivers_have_their_own_page(self):
        # one page of every base passes the game's widget limit
        groups = {name: {e["group"] for e in self.pages[name]["entries"]} for name in ("Item Bases", "Armor Bases")}
        self.assertIn("Sword", groups["Item Bases"])
        self.assertFalse(groups["Item Bases"] & groups["Armor Bases"])
        self.assertTrue({"Armor", "Shield", "Bow Quiver"} <= groups["Armor Bases"])
        self.assertEqual(self.topics["item-bases"]["all_page"]["sections"], ["Item Bases", "Armor Bases"])

    def test_every_affix_page_has_rows_and_tables_are_closed(self):
        entries = self.pages["Item Affixes"]["entries"]
        self.assertTrue(entries)
        self.assertEqual(sum("first" in e for e in entries), sum("last" in e for e in entries))

    def test_wiki_tables_and_markup_become_lines(self):
        body = ("<noinclude>About the wiki page.</noinclude>\n{{Clickable button|x}}\n"
                "; 1-2 total affixes\n{| class=\"wikitable\"\n|+ Threshold:\n! Item Level !! Item Types\n"
                "|-\n! 65+\n| Armor\n|}\n{|\n! Level !! 1 Affix !! 2 Affixes\n|-\n! 1-30\n| 40% || -\n|}\n"
                "* one\n** two\n<math>x</math>")
        self.assertEqual(_bases_affixes.lines(body), [
            (0, "1-2 total affixes"), (0, "Threshold:"), (1, "Item Level 65+: Armor"),
            (1, "Level 1-30: 1 Affix 40%"), (1, "one"), (2, "two")])

    def test_stat_lines_read_as_a_player_reads_them(self):
        context = content.Context(ROOT, [], None, None)
        stats = lambda *cells, level=1: _bases_affixes.stats(context, list(cells), level)  # noqa: E731
        self.assertEqual(stats(("cold-min", "0", "6", "6"), ("cold-max", "0", "10", "10"), ("cold-len", "0", "60", "60")),
                         ["Adds 6-10 Cold Damage (2.4 second chill)"])
        self.assertEqual(stats(("pois-min", "0", "101", "101"), ("pois-max", "0", "101", "101"),
                               ("pois-len", "0", "152", "152")), ["+60 Poison Damage over 6 Seconds"])
        self.assertEqual(stats(("sock", "3", "", "")), ["Socketed (3)"])
        self.assertEqual(stats(("charged", "Teleport", "-30", "-6"), level=48),
                         ["Level [2-6] Teleport ([37-52] Charges)"])
        self.assertEqual(stats(("charged", "Lower Resist", "-28", "6")), ["Level 6 Lower Resist (49 Charges)"])

    def test_no_raw_property_reaches_a_page(self):
        for page in ("Item Bases", "Armor Bases", "Item Affixes", "Runes"):
            for entry in self.pages[page]["entries"]:
                text = " ".join([*entry["row"], *entry.get("notes", [])])
                self.assertNotRegex(text, r"%[+ds]|length:|item_num|map_|-\d+ Charges|\[parameter|\[roll")

    def test_no_cell_breaks_inside_a_word_or_a_number_range(self):
        measure = font.load(ROOT)
        head, checked = None, []
        for page in ("Item Bases", "Armor Bases", "Item Affixes", "Runes", "New Items"):
            for entry in self.pages[page]["entries"]:
                head = entry.get("head", head)
                checked.append((page, head, entry["row"]))
        gen = content.Context(ROOT, [], None, None).gen
        # any item we name can stand on New Items
        checked += [("New Items", bases_affixes_new.HEAD, row) for row in bases_affixes_new.known(gen).values()]
        broken = set()
        for page, head, row in checked:
            total = sum(weight for _, weight in head)
            for (title, weight), cell in zip(head, row):
                width = int(game.TEXT_WIDTH * weight / total) - game.MIN_GAP
                lines = measure.wrap(game.plain(cell), width, tables.SIZE)
                if " ".join(lines) != " ".join(game.plain(cell).split()):
                    broken.add((page, title, lines[0]))
        self.assertEqual(sorted(broken)[:12], [])

    def test_every_item_has_a_name(self):
        names = [name for page in ("Item Bases", "Armor Bases", "Item Affixes", "Runes", "New Items") for name in self.names(page)]
        gen = content.Context(ROOT, [], None, None).gen
        names += [cells[i] for cells in bases_affixes_new.known(gen).values() for i in (0, 2)]
        self.assertEqual(sorted({name for name in names if not name.strip() or name.strip().isdigit()}), [])
        self.assertTrue({"Fulminating Potion", "Rancid Gas Potion", "Chilling Potion", "Shock Potion"}
                        <= self.names("Item Bases"))

    def test_a_rolled_cold_damage_shows_both_rolls(self):
        context = content.Context(ROOT, [], None, None)
        self.assertEqual(_bases_affixes.stats(context, [("cold-min", "0", "20", "30"), ("cold-max", "0", "64", "101")]),
                         ["Adds [20-30]-[64-101] Cold Damage"])

    def test_a_throwing_potion_shows_its_missile_damage(self):
        rows = {e["name"]: e["row"] for e in self.bases()}
        shown = {name: rows[name][6] for name in ("Fulminating Potion", "Oil Potion", "Chilling Potion",
                                                  "Freezing Potion", "Shock Potion", "Rancid Gas Potion")}
        self.assertEqual(shown, {"Fulminating Potion": "5-15", "Oil Potion": "26-64", "Chilling Potion": "3-6 cold",
                                 "Freezing Potion": "20-42 cold", "Shock Potion": "1-88 lightning",
                                 "Rancid Gas Potion": "-"})

    def test_an_item_needs_at_least_its_base_level(self):
        gen = content.Context(ROOT, [], None, None).gen
        known = bases_affixes_new.known(gen)
        self.assertEqual(known["titan's grip"][3], "42")
        for table, code in (("uniqueitems", "code"), ("setitems", "item")):
            for row in gen.tables.table(table):
                cells = known.get(gen.tr(row["index"], row["index"]).casefold())
                if cells and cells[1] in ("Unique", "Set") and row[code] in gen.bases:
                    self.assertGreaterEqual(int(cells[3]), int(gen.bases[row[code]]["levelreq"] or 0), cells[0])

    def test_the_unique_maps_need_level_80(self):
        rows = [e["row"] for e in self.pages["New Items"]["entries"] if e["group"] == "Unique maps"]
        self.assertTrue(rows)
        self.assertEqual({row[3] for row in rows}, {"80"})

    def test_every_range_on_our_pages_uses_a_plain_hyphen(self):
        dashed = [(page, text) for page in ("Item Bases", "Armor Bases", "Item Affixes", "Runes", "New Items")
                  for text in strings(self.pages[page]) if re.search("[\u2013\u2014]", text)]
        self.assertEqual(dashed[:5], [])
        topic = _bases_affixes.hyphenated({"blocks": [{"text": "1\u20132 total affixes", "corrected": False}]})
        self.assertEqual(topic, {"blocks": [{"text": "1-2 total affixes", "corrected": False}]})

    def laid_out(self):
        built, _ = content.build(ROOT, [])
        return built, {page.target: page for page in game.pages(built, font.load(ROOT))}

    def test_no_table_header_is_shrunk_or_cut(self):
        built, laid = self.laid_out()
        for page in ("Item Bases", "Armor Bases", "Item Affixes", "Runes", "New Items"):
            titles = [title for topic in built["topics"] for found in topic["pages"] if found["id"] == page
                      for entry in found["entries"] for title, _ in entry.get("head", [])]
            headers = [widget["fields"] for widget in laid[page].column.children
                       if widget["type"] == "TextBoxWidget" and widget["fields"]["style"]["fontColor"] == game.GOLD
                       and widget["fields"]["style"]["pointSize"] <= tables.SIZE]
            self.assertTrue(titles, page)
            # a title shows whole: a cut word would read as two
            self.assertEqual([" ".join(h["text"].split()) for h in headers], titles, page)
            self.assertEqual({h["style"]["pointSize"] for h in headers}, {tables.SIZE}, page)
            self.assertLessEqual(max(h["text"].count("\n") for h in headers), 1, page)

    def test_the_affix_contents_names_are_unique_and_unshrunk(self):
        _, laid = self.laid_out()
        *_, view = game.contents(font.load(ROOT), laid["Item Affixes"])
        lines = [widget["fields"] for widget in view["children"] if widget["type"] == "TextBoxWidget"]
        self.assertEqual({line["style"]["pointSize"] for line in lines}, {28})
        names = [line["text"] for line in lines]
        self.assertEqual(len(names), len(set(names)))

    def affix_rows(self):
        return [(entry["group"], entry["row"]) for entry in self.pages["Item Affixes"]["entries"]]

    def test_an_affix_is_rare_only_where_a_base_it_rolls_on_can_be_rare(self):
        charms = [row for group, row in self.affix_rows() if group.startswith("Charm")]
        self.assertEqual({row[3] for row in charms}, {"Magic"})
        self.assertIn("Magic, Rare", {row[3] for _, row in self.affix_rows()})

    def test_every_printed_item_type_has_a_base_that_exists(self):
        types = " ".join(row[2] for _, row in self.affix_rows())
        self.assertNotIn("PVP", types.upper())
        self.assertEqual([row[0] for _, row in self.affix_rows() if not row[2] or row[2].startswith(" (not")], [])

    def test_item_types_carry_the_names_the_game_gives_them(self):
        types = {row[2] for _, row in self.affix_rows()}
        text = " ".join(types)
        for raw in ("Medium Charm", "Missile(?! Weapon)", "Staves And Rods", "Hand to Hand"):
            self.assertNotRegex(text, raw)
        for name in ("Small Charm", "Large Charm", "Grand Charm", "Quiver", "Body Armor", "Claw",
                     "Staff, Wand or Scepter"):
            self.assertIn(name, text)

    def test_the_affix_rules_say_which_affixes_crafted_items_take(self):
        path = ROOT / "pd2rx" / "wiki" / "corrections" / "bases-affixes.json"
        ours = [c.get("text", "") for c in json.loads(path.read_text(encoding="utf-8")) if c.get("section") == "Affix Rules"]
        self.assertIn("Affixes marked Magic, Rare can also be on crafted items; those marked Rare cannot.",
                      " ".join(ours))

    def test_shields_show_block_and_smite_and_boots_their_kick(self):
        rows = {e["name"]: e["row"] for e in self.bases()}
        self.assertRegex(rows["Aegis"][6], r"^\d+%, 37-57 smite$")
        self.assertRegex(rows["Buckler"][6], r"^0%, 1-3 smite$")
        self.assertRegex(rows["Boots"][6], r"^\S+ kick$")

    def test_an_orb_name_carries_no_icon_digit(self):
        # PD2R's strings write the icon's digit without a space: such a name never matches ours and reads as new
        gen = SimpleNamespace(base_name=lambda row: row["name"])
        for name in ("4 Horadrim Orb", "4Horadrim Orb", "Horadrim Orb"):
            self.assertEqual(_bases_affixes.item_name(gen, {"name": name}), "Horadrim Orb")
        self.assertEqual(_bases_affixes.item_name(gen, {"name": "4Orb of Destruction"}), "Orb of Destruction")

    def test_items_cut_from_pd2rx_are_not_listed(self):
        gen = content.Context(ROOT, [], None, None).gen
        known = bases_affixes_new.known(gen)
        for code in ("uba", "ubaa", "ubab", "ubac", "ubtm", "pvpp"):
            self.assertNotIn(_bases_affixes.item_name(gen, gen.bases[code]).casefold(), known)

    def test_only_an_item_pd2r_lacks_carries_the_pd2rx_mark(self):
        entries = self.pages["New Items"]["entries"]
        self.assertEqual([e["name"] for e in entries if "(pd2rX)" in e["row"][1]], ["Soul Shard"])
        self.assertNotIn("Only in pd2rX", {e["group"] for e in entries})

    def test_quivers_are_listed_with_their_automods(self):
        entries = self.bases()
        rows = {e["name"]: e for e in entries}
        head = next(e["head"] for e in entries if e["name"] == "Blunt Arrows")
        titles = [title for title, _ in head]
        shown = {name: [rows[name]["row"][titles.index(t)] for t in ("Tier", "Req Level", "Sockets")]
                 for name in ("Blunt Arrows", "Sharp Arrows", "War Bolts")}
        self.assertEqual(shown, {"Blunt Arrows": ["Normal", "0", "1"], "Sharp Arrows": ["Exceptional", "25", "2"],
                                 "War Bolts": ["Elite", "45", "2"]})
        note = self.automod_notes()["Bow Quiver"]
        self.assertRegex(note, r"^Automods, by base: Blunt Arrows: \+2 to Maximum Damage; Sharp Arrows: \+10")

    def automod_notes(self):
        return {e["group"]: note for e in self.bases() for note in e.get("notes", [])
                if note.startswith("Automods")}

    def test_automods_say_whether_the_item_level_or_the_base_decides(self):
        notes = self.automod_notes()
        for group in ("Amazon Bow", "Amazon Javelin", "Orb", "Auric Shields", "Grimoire", "Voodoo Heads"):
            self.assertIn("one of, by item level: ", notes[group], group)
            self.assertNotIn("by base", notes[group], group)
        self.assertEqual(notes["Axe"], "Automods: Melee Attacks Deal Splash Damage")
        self.assertRegex(notes["Staff"], r"by base: Short Staff, .*; Jo Staff, ")
        self.assertRegex(notes["Shield"], r"by base: Spiked Shield: Attacker Takes Damage of \[3-4\]; Bone Shield: ")
        self.assertRegex(notes["Knife"], r"by base: Cinquedeas, Fanged Knife: one of, by item level: .* / .*; "
                         r"others: Melee Attacks Deal Splash Damage, \+20% Deadly Strike$")

    def test_new_items_is_the_same_page_without_the_wiki_text(self):
        # self.pages is a build without a wiki checkout, which is how a release builds
        self.assertTrue({"Pattern", "Skeleton Key", "Kadala's Heirloom", "Cartographer's Orb", "Titan's Grip"}
                        <= self.names("New Items"))
        gen = content.Context(ROOT, [], None, None).gen
        text = "= Equipment =\n* [[Titan's Grip]]"
        self.assertEqual(bases_affixes_new.listing(gen, text, []), bases_affixes_new.listing(gen, None, []))

    def test_new_items_reports_where_the_wiki_and_our_list_differ(self):
        gen = content.Context(ROOT, [], None, None).gen
        text = "\n".join(["= Equipment =", "* ''Unique Items''", "*** [[Kadala's Heirloom]] (ring)",
                          "= Non-Equipment =", "** <span>Horadrim Navigator</span> (drops)", "** Skeleton Key (drops)",
                          "= Mapping =", "* ''Maps''", "** ''Tier 1''", "*** Ruins of Viz-Jun",
                          "*** Stygian Caverns ''(unique)''", "* ''Map Modification''",
                          "** Horadrim Orb (and Infused Horadrim Orb)", "** Cartographer's Orb"])
        report = []
        bases_affixes_new.listing(gen, text + "\n** Tome of Town Portal (drops)\n** No Such Item (drops)", report)
        self.assertIn("New Items: on the wiki, not in our list: Tome of Town Portal", report)
        self.assertIn("New Items: on the wiki, not in pd2rX's tables: No Such Item", report)
        self.assertIn("New Items: in our list, not on the wiki: Titan's Grip", report)
        # a name the wiki writes otherwise, a map and one both hold are no difference
        for name in ("Horadric Navigator", "Horadrim Navigator", "Ruins of Viz-Jun", "Skeleton Key"):
            self.assertEqual([line for line in report if line.endswith(": " + name)], [], name)

    def test_new_items_lists_the_maps_and_kadala(self):
        report = []
        entries = bases_affixes_new.listing(content.Context(ROOT, [], None, None).gen, None, report)
        rows = {e["name"]: (e["group"], e["row"]) for e in entries}
        for name in ("Horadric Navigator", "Skeleton Key", "Horadrim Orb", "Infused Horadrim Orb",
                     "Cartographer's Orb"):
            self.assertIn(name, rows)
        self.assertEqual(rows["Kadala's Heirloom"][1][1:], ["Unique", "Ring", "75"])
        self.assertEqual(rows["Sanatorium Map"][0], "Tier 1 maps")
        for name, group in (("Poisoned Well Map", "Tier 1 maps"), ("Fortress of Aranoch Map", "Tier 2 maps"),
                            ("Descent from Mount Arreat Map", "Tier 2 maps"), ("Ruins of Viz'jun Map", "Tier 1 maps"),
                            ("Plains of Torment Map", "Dungeon maps (tier 4)"), ("Outer Void Map", "Unique maps")):
            self.assertEqual(rows[name][0], group, name)
        self.assertEqual(len([e for e in entries if e["name"] == "Ruins of Viz'jun Map"]), 1)
        self.assertEqual(report, [])

    def test_map_affix_lines_name_their_stat(self):
        context = content.Context(ROOT, [], None, None)
        stats = lambda *cell: _bases_affixes.stats(context, [cell])  # noqa: E731
        self.assertEqual(stats("map-mon-abs-cold%", "", "4", "6"), ["Monsters have [4-6]% Cold Absorb"])
        self.assertEqual(stats("map-mon-ac%", "", "50", "100"), ["Monsters have +[50-100]% Enhanced Defense"])
        self.assertEqual(stats("map-play-regen", "", "-40", "-30"), ["Players have -[30-40] Drain Life"])
        self.assertEqual(stats("map-play-block", "", "-20", "-10"), ["Players have -[10-20]% Chance to Block"])
        self.assertEqual(stats("map-mon-red-dmg", "", "100", "200"),
                         ["Monsters take [100-200] Reduced Physical Damage"])
        self.assertEqual(stats("map-mon-splash", "430", "100", "1"), ["Monster's Melee Attacks Deal Splash Damage"])
        self.assertEqual(stats("map-mon-att-cast-speed", "", "40", "60"),
                         ["Monsters have +[40-60]% Increased Attack Speed", "Monsters have +[40-60]% Faster Cast Rate"])
        # every map line of the page ends in the stat noun the game's strings give it
        gen, printed = context.gen, "; ".join(e["row"][1] for e in self.pages["Item Affixes"]["entries"])
        for table in ("magicprefix", "magicsuffix"):
            for row in gen.tables.table(table):
                for i in (1, 2, 3):
                    prop = gen.props.get(row[f"mod{i}code"].lower(), {})
                    if row["spawnable"] != "1" or not row[f"mod{i}code"].startswith("map-"):
                        continue
                    for n in range(1, 8):
                        noun = gen.tr(gen.item_stats.get(prop.get(f"stat{n}"), {}).get("descstr2", ""), "")
                        self.assertIn(noun, printed)

    def test_a_short_page_has_a_rule_under_each_row(self):
        def rules(count):
            rows = [{"name": "x", "group": "Axes", "row": ["x"]} for _ in range(count)]
            rows[0].update(first=True, head=[["Name", 1]], notes=[])
            rows[-1]["last"] = True
            column = tables.page(font.load(ROOT), {}, {"label": "x", "title": "x", "entries": rows})[3]
            return [c["fields"] for c in column.children if c["fields"].get("color") == game.CRIMSON]

        self.assertEqual(len(rules(3)), 3)
        self.assertEqual(rules(tables.RULED + 1), [])

    def test_the_explanations_stand_above_the_tables_in_game(self):
        note = {"depth": 0, "checked": True, "corrected": False}
        page = {"label": "Item Bases", "title": "Item Bases", "imported_intro": [
            {"heading": "General", "blocks": [
                {**note, "text": "First statement, " + "long enough to wrap " * 20},
                {**note, "text": "Ours now.", "corrected": True},
                {**note, "text": "A list entry.", "depth": 1},
                {**note, "text": "Nobody proved this.", "checked": False}]},
            {"heading": "Item Base Tables", "blocks": []}],
            "entries": [{"name": "Hand Axe", "group": "Axes", "head": [["Name", 1]], "row": ["Hand Axe"],
                         "notes": [], "first": True, "last": True}]}
        column = tables.page(font.load(ROOT), {}, page)[3]
        texts = [c["fields"] for c in column.children if "text" in c["fields"]]
        shown = "\n".join(f["text"] for f in texts)
        order = ["General", "First statement", "Ours now.", "- A list entry.", "Item Base Tables", "Axes", "Hand Axe"]
        self.assertEqual(sorted(order, key=shown.index), order)
        self.assertNotIn("Nobody proved this.", shown)
        ours = next(f for f in texts if "Ours now." in f["text"])
        self.assertEqual(ours["style"]["fontColor"], game.GREEN)
        first = next(f for f in texts if f["text"].startswith("First statement"))
        self.assertGreater(len(first["text"].splitlines()), 1)
        tops = [f["rect"]["y"] + f["rect"]["height"] for f in texts]
        self.assertLessEqual(max(tops), column.y)


if __name__ == "__main__":
    unittest.main()
