"""The item database JSON is generated from the committed tables and matches them (BRODIABLO/Diablo#864)."""

import csv
import json
import sys
import tempfile
import unittest
from functools import cache
from pathlib import Path

ROOT = Path(__file__).resolve().parents[2]
sys.path.insert(0, str(ROOT / "pd2rx" / "tools"))
import item_database as db  # noqa: E402

TABLES = ROOT / "files/data/global/excel"
TABS = {"uniques", "sets", "runewords", "bases"}
GUIDE_TABS = {"cube-recipes", "item-enchants", "item-crafting", "orbs"}
REQUIRED = {"id", "tab", "name", "fields", "numbers", "properties", "display_lines", "source_ref", "search_text"}
# A unique PD2R added; vanilla 3.4's uniqueitems.txt has no such index.
PD2R_ONLY = "Uldyssian's Awakening"


@cache
def generated():
    return db.generate(ROOT)


def table_row(name, column, value):
    with (TABLES / f"{name}.txt").open(encoding="utf-8-sig", newline="") as source:
        rows = csv.DictReader(source, delimiter="\t", quoting=csv.QUOTE_NONE)
        return next(row for row in rows if row[column] == value)


class Helpers(unittest.TestCase):
    def test_number_is_whole_when_the_cell_is(self):
        self.assertEqual([db.number("5"), db.number("2.5"), db.number(""), db.number("x")], [5, 2.5, 0, 0])
        self.assertIsInstance(db.number("5"), int)

    def test_span_and_clean(self):
        self.assertEqual((db.span("3", "3"), db.span("3", "7")), ("3", "3\u20137"))
        self.assertEqual(db.clean("\u00ffc4Name\ue001 "), "Name")


class Catalog(unittest.TestCase):
    def test_every_record_has_the_plugin_contract(self):
        database, guides, _ = generated()
        for catalog, tabs in ((database, TABS), (guides, GUIDE_TABS)):
            self.assertEqual(catalog["schema_version"], 1)
            ids = [r["id"] for r in catalog["records"]]
            self.assertEqual(len(ids), len(set(ids)))
            for record in catalog["records"]:
                self.assertTrue(REQUIRED <= record.keys(), record["id"])
                self.assertIn(record["tab"], tabs)
                self.assertTrue(record["name"] and record["display_lines"], record["id"])
        self.assertEqual({r["tab"] for r in database["records"]}, TABS)

    def test_output_is_deterministic(self):
        first = db.dump(db.generate(ROOT)[0])
        self.assertEqual(first, db.dump(db.generate(ROOT)[0]))

    def test_a_pd2r_only_unique_matches_its_table_row(self):
        row = table_row("uniqueitems", "index", PD2R_ONLY)
        record = next(r for r in generated()[0]["records"] if r["tab"] == "uniques" and r["id"].endswith(f":{PD2R_ONLY}"))
        base = table_row("weapons", "code", row["code"]) if row["code"] in {
            r["code"] for r in csv.DictReader((TABLES / "weapons.txt").open(encoding="utf-8-sig", newline=""),
                                              delimiter="\t", quoting=csv.QUOTE_NONE)} else table_row("armor", "code", row["code"])
        self.assertEqual(record["fields"]["base_code"], [row["code"]])
        self.assertEqual(record["fields"]["origin"], [db.ORIGIN])
        self.assertEqual(record["numbers"]["required_level"], max(int(row["lvl req"]), int(base["levelreq"] or 0)))
        self.assertEqual(record["source_ref"]["code"], row["code"])
        self.assertEqual(record["name"], record["display_lines"][0])

    def test_percent_stats_keep_their_unit(self):
        """descfunc 2 (damageresist, red-dmg%) prints a percentage, descfunc 3 (normal_damage_reduction, red-dmg) a flat value."""
        self.assertEqual(table_row("itemstatcost", "Stat", "damageresist")["descfunc"], "2")
        self.assertEqual(table_row("itemstatcost", "Stat", "normal_damage_reduction")["descfunc"], "3")
        record = next(r for r in generated()[0]["records"] if r["tab"] == "uniques" and r["name"] == "Stormshield")
        percent = next(p for p in record["properties"] if p["raw"]["code"] == "red-dmg%")
        self.assertTrue(percent["text"].endswith("20\u201330%"), percent["text"])
        self.assertEqual(percent["unit"], "percent")
        flat = [p for r in generated()[0]["records"] for p in r["properties"] if p["raw"]["code"] == "red-dmg"]
        self.assertTrue(flat)
        self.assertFalse(any(p["text"].endswith("%") for p in flat))

    def test_runewords_follow_runes_txt(self):
        runewords = [r for r in generated()[0]["records"] if r["tab"] == "runewords"]
        with (TABLES / "runes.txt").open(encoding="utf-8-sig", newline="") as source:
            expected = [r for r in csv.DictReader(source, delimiter="\t", quoting=csv.QUOTE_NONE)
                        if r["complete"] == "1" and r["disallowCraftingInNonLadder"] != "1"]
        self.assertEqual(len(runewords), len(expected))
        self.assertTrue(all(r["numbers"]["sockets"] == len(r["fields"]["runes"]) for r in runewords))

    def test_no_reimagined_text_leaks_in(self):
        text = db.dump(generated()[0]) + db.dump(generated()[1])
        self.assertNotIn("Reimagined", text)

    def test_check_flag_detects_stale_output(self):
        with tempfile.TemporaryDirectory() as out:
            self.assertEqual(db.main([out]), 0)
            self.assertEqual(db.main([out, "--check"]), 0)
            (Path(out) / "database.json").write_text("{}", encoding="utf-8")
            self.assertEqual(db.main([out, "--check"]), 1)
            json.loads((Path(out) / "guides.json").read_text(encoding="utf-8"))


if __name__ == "__main__":
    unittest.main()
