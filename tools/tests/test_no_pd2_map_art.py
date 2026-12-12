"""The 40 PD2 map-item icons stay removed (#1587); every map item's invfile names a shipped sprite."""
import subprocess
import unittest
from pathlib import Path

from data_tables import committed_csv_rows as rows

ROOT = Path(__file__).resolve().parents[2]
REMOVED = set("""a2sewersmap arcanemap ashesmap bastionmap caldeummap cryptsmap gravemap hellholemap icemap
invmap_dakenshar invmap_darktemple invmap_demonroad invmap_descent invmap_djinnsdomain invmap_imppalace
invmap_kyovashad invmap_nakrul invmap_outervoid invmap_poisonedwell invmap_skovoshold invmap_torturehalls
invmap_urehcity invmapfallengardens invmaphellcaves invmappvpdesert invmappvpmoor invmapzhar junglemap lavamap
librarymap marketmap mausmap pandemmap sanctuaryofsinmap secheronmap sewermap siegemap spidermap thronemap
westmarchmap""".split())


class NoPd2MapArt(unittest.TestCase):
    def test_removed_names_stay_gone(self):
        files = subprocess.check_output(["git", "ls-files", "files", "merge/art"], cwd=ROOT, text=True).splitlines()
        files = [f for f in files if not f.startswith(("files/data/global/tiles/", "files/data/hd/env/"))]  # map DS1s and presets share names
        back = [f for f in files if f.rsplit("/", 1)[-1].split(".")[0].split("-")[0] in REMOVED]
        self.assertEqual(back, [])
        for name in ("misc", "uniqueitems"):
            self.assertFalse({r["invfile"] for r in rows(name)} & REMOVED, name)
        for f in ("items/items.json", "items/uniques.json"):
            text = (ROOT / "files/data/hd" / f).read_text("utf-8")
            self.assertFalse([n for n in REMOVED if f'"pd2/{n}"' in text], f)

    def test_map_invfiles_have_sprites(self):
        maps = [r["invfile"] for r in rows("misc") if r["type"] in ("t1m", "t2m", "t3m")]
        maps += [r["invfile"] for r in rows("uniqueitems") if r["index"].endswith(" Map") and r["invfile"]]
        self.assertTrue(maps)
        for inv in maps:
            self.assertTrue((ROOT / f"files/data/global/items/{inv}.dc6").is_file(), inv)
            self.assertTrue((ROOT / f"files/data/hd/global/ui/items/misc/pd2/{inv}.sprite").is_file(), inv)


if __name__ == "__main__":
    unittest.main()
