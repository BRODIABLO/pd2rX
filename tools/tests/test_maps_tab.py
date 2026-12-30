"""The Maps tab's row, grid and material blocks in both HD stash layouts (BRODIABLO/Diablo#1709), and the tables core-ui
compiles from them: every widget map_grid_ui.inc names exists, the grid is regular, and nothing overlaps."""
import json
import re
import unittest
from pathlib import Path

ROOT = Path(__file__).resolve().parents[2]
LAYOUTS = [ROOT / "files/data/global/ui/layouts" / name
           for name in ("bankexpansionlayouthd.json", "controller/bankexpansionlayouthd.json")]
COMMON = ROOT / "plugin/common"
FRAMES = ROOT / "files/data/hd/global/ui/panel/pd2rx/collection/unified"

EARS = {"ivez": "amazon", "ivea": "assassin", "iveb": "barbarian", "ived": "druid", "iven": "necromancer",
        "ivep": "paladin", "ives": "sorceress", "ivew": "warlock"}
# Materials in MapMaterials order, then bosses: the HD screen cell of each before #1712
BEFORE = {
    "imma": (309, 1096), "irma": (113, 900), "imrn": (997, 900), "irrn": (211, 998), "imra": (1095, 802),
    "irra": (309, 900), "rera": (1193, 802), "rrra": (113, 998), "upma": (997, 802), "urma": (211, 900),
    "scou": (211, 1096), "upmp": (309, 802), "fort": (113, 1096), "scrb": (309, 998), "iwss": (211, 802),
    "ivea": (1095, 900), "ivez": (1193, 900), "iveb": (997, 998), "ived": (1095, 998), "iven": (1193, 998),
    "ivep": (997, 1096), "ives": (1095, 1096), "std": (113, 802), "ubtm": (849, 370), "dcma": (506, 272),
    "dcbl": (604, 272), "dcho": (702, 272), "dcso": (800, 272), "rtma": (457, 370), "rtmo": (555, 370),
    "rtmv": (653, 370), "rtmf": (126, 646), "luca": (506, 468), "lucb": (604, 468), "lucc": (702, 468),
    "lucd": (800, 468), "cm2f": (751, 370), "lsvl": (261, 594), "llmr": (1045, 594),
}


def widgets(path):
    return {node["name"]: node for node in json.loads(path.read_text("utf-8"))["children"]}


def spot(node):
    rect = node["fields"]["rect"]
    return rect["x"], rect["y"]


class MapsTab(unittest.TestCase):
    def test_the_grid_is_15_by_3_and_complete(self):
        for path in LAYOUTS:
            w = widgets(path)
            for c in range(45):
                at = (-33 + c % 15 * 98, 455 + c // 15 * 98)
                for part in ("Cell", "Stored", "Art", "Frame"):
                    self.assertEqual(spot(w[f"RXGrid{part}{c + 1}"]), at, (path.name, part, c + 1))
                for part in ("Mark", "Count"):
                    self.assertEqual(w[f"RXGrid{part}{c + 1}"]["type"], "TextBoxWidget")
                self.assertTrue(w[f"RXGridCell{c + 1}"]["fields"]["onClickMessage"].endswith(f"core-ui/StashGrid{c + 1}"))
            for name in ("RXGridHover", "RXGridRefuse", "RXMapSelected", "RXGridPrev", "RXGridNext", "RXGridPage"):
                self.assertIn(name, w)

    def test_no_two_cells_overlap(self):
        for path in LAYOUTS:
            w = widgets(path)
            grid = [spot(w[f"RXGridCell{c}"]) for c in range(1, 46)]
            shared = grid + [spot(w[f"RXMapSlot{i}"]) for i in range(41, 65)]
            self.assertEqual(len(shared), len(set(shared)))
            for a in shared:
                for b in shared:
                    self.assertFalse(a != b and abs(a[0] - b[0]) < 98 and abs(a[1] - b[1]) < 98, (path.name, a, b))
            for i in range(41, 65):  # clear of the cube
                x, _ = spot(w[f"RXMapSlot{i}"])
                self.assertTrue(x + 98 <= 506 or x >= 898, i)

    def test_every_map_has_its_flash_on_its_button(self):
        home = (COMMON / "stash_home.h").read_text("utf-8")
        tiers = re.findall(r"const char\* Tier(\d+)\[\] = \{([^}]*)\}", home)
        for path in LAYOUTS:
            w = widgets(path)
            for tier, body in tiers:
                for i, code in enumerate(re.findall(r'"m(\d\d)"', body)):
                    self.assertEqual(spot(w[f"pd2rBaseGlow{tier}_{i}"]), spot(w[f"RXMapSlot{int(code)}"]))

    def test_the_compiled_tables_match_the_layout(self):
        w = widgets(LAYOUTS[0])
        art = [json.loads(line.strip().rstrip(",")) for line in (COMMON / "map_art.inc").read_text("utf-8").splitlines()
               if line.startswith("    ")]
        self.assertEqual(art, [w[f"RXMapArt{i}"]["fields"]["filename"] for i in range(1, 41)])
        rows = re.findall(r'"RXCursor(\d+)"\},(-?\d+),(-?\d+),', (COMMON / "cursor_rows.inc").read_text("utf-8"))
        self.assertEqual(len(rows), 80)
        for i, x, y in rows:
            self.assertEqual((int(x), int(y)), spot(w[f"RXCursor{i}"]))
            if int(i) < 65:
                self.assertEqual((int(x), int(y)), spot(w[f"RXMapSlot{i}"]))

    def test_adding_the_warlock_ear_moved_no_cell_and_every_slot_still_opens_its_item(self):
        # #1712: each item's screen cell before the eighth ear, by item code. Its slot id comes from the lists
        # map_slots.h counts, so a shifted id has to take its widgets along.
        home = (COMMON / "stash_home.h").read_text("utf-8")

        def listed(name):
            return re.findall(r'"(\w+)"', re.search(name + r"\[\] = \{([^}]*)\}", home)[1])

        materials, bosses = listed("MapMaterials"), listed("Bossing")
        self.assertEqual(materials, [c for c in BEFORE if c in materials] + ["ivew"], "materials are only appended")
        singles = re.findall(r'"(\w+)"', re.search(r"miscSingles\[\]\{([^}]*)\}", (COMMON / "map_slots.h").read_text("utf-8"))[1])
        ids = {code: i for i, code in enumerate(materials + bosses + singles, 41)}
        self.assertEqual(sorted(ids), sorted([*BEFORE, "ivew"]))
        for path in LAYOUTS:
            w = widgets(path)
            for code, i in ids.items():
                slot = w[f"RXMapSlot{i}"]
                self.assertEqual(spot(slot), BEFORE.get(code, (1193, 1096)), (path.name, code))
                for name, message in (("Slot", "Take"), ("Drop", "Put")):
                    self.assertTrue(w[f"RXMap{name}{i}"]["fields"]["onClickMessage"].endswith(f"core-ui/Stash{message}{i}"))
                for name in ("Drop", "Stored", "Valid", "Invalid", "Art", "Preview", "InvalidPreview", "Ghost"):
                    self.assertEqual(spot(w[f"RXMap{name}{i}"]), spot(slot), (path.name, code, name))
                if code.startswith("ive"):  # an ear's cell shows that ear
                    self.assertEqual(w[f"RXMapArt{i}"]["fields"]["filename"],
                                     "items\\misc\\pd2\\inv_ear_" + EARS[code], (path.name, code))

    def test_the_pad_steps_the_row_as_the_layout_shows_it(self):
        view = (COMMON / "map_tab_view.h").read_text("utf-8")
        table = view[view.index("Rows[pd2::affinity::Tiers][10]"):view.index("constexpr int stepMap")]
        rows = [[int(n) for n in row.split(",")] for row in re.findall(r"\{([\d,]+)\}", table)]
        self.assertEqual(len(rows), 5)
        for path in LAYOUTS:
            w = widgets(path)
            for row in rows:
                self.assertEqual(row, sorted(row, key=lambda i: spot(w[f"RXMapSlot{i}"])[0]), path.name)

    def test_the_pad_hints_are_on_the_controller_panel(self):
        w = widgets(LAYOUTS[1])
        strings = json.loads((ROOT / "files/data/local/lng/strings/ui.json").read_text("utf-8-sig"))
        text = {record["Key"]: record["enUS"] for record in strings}
        hints = [(preset["action"], text[preset["description"][1:]])
                 for name in ("pd2rMapsLegend", "pd2rMapsPageLegend") for preset in w[name]["fields"]["presets"]]
        self.assertEqual(hints, [("cycleLeft", "Previous Map"), ("cycleRight", "Next Map"), ("option3", "Next Tier"),
                                 ("cycleLeft", "+ LT/RT Page")])
        # Children paint in order: under the opaque footer the hints would not show
        order = list(w)
        for name in ("pd2rMapsLegend", "pd2rMapsPageLegend"):
            self.assertLess(order.index("RXStorageFooter"), order.index(name), name)
            self.assertLess(order.index(name), order.index("CollectionBody"), name)

    def test_the_pad_can_focus_the_collection_cards(self):
        # The D-pad skips a FocusableWidget (BRODIABLO/Diablo#1614); the mouse layout keeps it.
        for layout, kind in zip(LAYOUTS, ("FocusableWidget", "ButtonWidget")):
            body = {node["name"]: node for node in widgets(layout)["CollectionBody"]["children"]}
            for slot in range(6):
                card = body[f"CollectionHit{slot}"]
                self.assertEqual(card["type"], kind)
                self.assertNotIn("onClickMessage", card["fields"])

    def test_every_frame_picture_ships(self):
        for name in ("white", "red", "yellow", "blue", "gold", "green", "selected"):
            for twin in ("", ".lowend"):
                self.assertTrue((FRAMES / f"mapframe_{name}{twin}.sprite").is_file(), name)


if __name__ == "__main__":
    unittest.main()
