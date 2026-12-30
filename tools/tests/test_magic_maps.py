"""Magic maps as in PD2 (BRODIABLO/Diablo#1708): the table facts and the two type ids the rules rest on."""
import json
import re
import unittest

import data_tables

MAP_TYPES = ("map", "cmap", "t1m", "t2m", "t3m", "t4m", "t5m", "t1me", "t2me", "t3me", "t4me", "t5me")


def constant(source, name):
    return int(re.search(rf"\b{name} = (\d+);", (data_tables.ROOT / source).read_text("utf-8")).group(1))


class MagicMapTests(unittest.TestCase):
    def setUp(self):
        data_tables.need(self)

    def test_the_rules_ask_for_the_rows_named_map(self):
        codes = [r["Code"] for r in data_tables.rows("itemtypes") if r["ItemType"] != "Expansion"]
        for source, name in (("plugin/core-rules/item/shared.h", "ItemTypeAllMaps"),
                             ("plugin/core-rules/item/affix_counts.cpp", "TypeMap")):
            self.assertEqual(codes[constant(source, name)], "map", name)

    def test_a_map_type_is_neither_always_magic_nor_always_normal(self):
        for r in data_tables.rows("itemtypes"):
            if r["Code"] in MAP_TYPES:
                self.assertNotEqual(r["Magic"], "1", r["Code"])
                self.assertNotEqual(r["Normal"], "1", r["Code"])

    def test_magic_maps_have_pd2s_magic_only_affixes(self):
        for table, count in (("magicprefix", 54), ("magicsuffix", 57)):
            magic_only = [r for r in data_tables.rows(table)
                          if r["spawnable"] == "1" and r["rare"] != "1" and r["itype1"] in MAP_TYPES]
            self.assertEqual(len(magic_only), count, table)

    def test_tier_1_to_3_maps_have_pd2s_level(self):
        # The quality roll compares the drop's item level with this cell; PD2's is 60 (BRODIABLO/Diablo#1745).
        level = {r["code"]: r["level"] for r in data_tables.rows("misc") if re.fullmatch(r"m\d\d", r["code"])}
        self.assertEqual({c for c, v in level.items() if v == "60"}, {f"m{n:02}" for n in range(1, 30)})
        self.assertEqual({v for c, v in level.items() if int(c[1:]) > 29}, {"1"})

    def test_no_map_affix_is_gated_by_affix_level(self):
        # The affix level of a map moves with its `level` cell; level 1 and no maxlevel roll at every affix level.
        for table in ("magicprefix", "magicsuffix"):
            for r in data_tables.rows(table):
                if any(r.get(f"itype{n}") in MAP_TYPES for n in range(1, 8)):
                    self.assertEqual((r["level"], r["maxlevel"]), ("1", ""), f"{table} {r['Name']}")

    def test_pd2s_orb_rows_make_and_reroll_magic_maps(self):
        made = {(r["input 1"].split(",")[0].strip('"'), r["description"])
                for r in data_tables.rows("cubemain")
                if r["enabled"] == "1" and r["output"].strip('"') == "usetype,mag" and r["op"] != "30"}
        for tier in (1, 2, 3):
            for kind in ("map imbue magic", "map reroll magic"):
                for name in (f"t{tier} {kind}", f"imbued t{tier} {kind}"):
                    self.assertIn((f"t{tier}me", name), made)

    def test_the_orb_texts_are_pd2s(self):
        magic, rare = "\u00ffc3Magic Map\u00ffc0", "\u00ffc9Rare Map\u00ffc0"
        texts = {
            "immaDesc": f"to upgrade it to a {magic}\nCube with a Normal Map and a jewel\nCube with a {magic} to reroll it or",
            "scouDesc": f"to downgrade it to a Normal Map\nCube with a {magic} or {rare}",
            "upmaDesc": f"Rune to upgrade it to a {rare}\nCube with a {magic}, a Perfect Gem, and a",
        }
        # pd2rX's lines (BRODIABLO/Diablo#1743) sit under PD2's: stored ahead of them, the same in both folders
        sold, not_corrupted = "\u00ffc4Sold by:\u00ffc0 Anya\n", "\u00ffc5Does not work on corrupted maps\u00ffc0\n"
        infuse = "\u00ffc4Infuse:\u00ffc0 Cube 1-10, 20, 30, 40 or 50 orbs,\n"
        added = {
            "immaDesc": sold + "\u00ffc0with as many jewels\n" + infuse + not_corrupted,
            "scouDesc": sold + not_corrupted,
            "upmaDesc": sold + "\u00ffc0with as many runes and Perfect Gems\n" + infuse + not_corrupted,
        }
        for folder in ("strings", "strings-legacy"):
            path = data_tables.DATA / f"local/lng/{folder}/item-modifiers.json"
            shown = {e["Key"]: e["enUS"] for e in json.loads(path.read_text("utf-8-sig"))}
            for key, want in texts.items():
                # HD greys each line and returns to grey (c5) where the legacy text returns to white (c0).
                self.assertTrue(shown[key].startswith(added[key]), (folder, key, shown[key]))
                got = shown[key].removeprefix(added[key])
                if folder == "strings":
                    got = got.replace("\u00ffc0", "").replace("\u00ffc5", "")
                    self.assertEqual(got, want.replace("\u00ffc0", ""), key)
                else:
                    self.assertEqual(got, want, key)

    def test_the_fortify_orb_names_the_extra_drop_chance(self):
        for folder in ("strings", "strings-legacy"):
            path = data_tables.DATA / f"local/lng/{folder}/item-modifiers.json"
            shown = {e["Key"]: e["enUS"] for e in json.loads(path.read_text("utf-8-sig"))}
            self.assertIn("\nMonsters grant +100% experience\nMonsters have +100% chance to drop additional items\n",
                          shown["fortDesc"], folder)


if __name__ == "__main__":
    unittest.main()
