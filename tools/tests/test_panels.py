import inspect
import struct
import shutil
import sys
import tempfile
import unittest
from pathlib import Path

sys.path.insert(0, str(Path(__file__).resolve().parent.parent))
import pd2_panels as P  # noqa: E402
from pd2_skilltrees import Image  # noqa: E402
from data_tables import need, rows  # noqa: E402
from reference_data import digest, json_digest, load, python_digest  # noqa: E402

ROOT = Path(__file__).resolve().parents[2]
ALTAR_INPUTS = ("files/data/hd/global/ui/panel/horadric_cube/horadriccube_bg.sprite",
                "files/data/global/ui/panel/supertransmogrifier.dc6", "files/data/global/ui/panel/pd2_invchar6.dc6")
# These files ship as owner-approved hand art, committed as final bytes: altar_bg is the Engraved Bronze art (slot 3,
# 2026-12-17); the Cube background and controller inventory are the Dark Cathedral UI (BRODIABLO/Diablo#1313).
# Every other generated file must still match "checks".
FRAMED = {
    "files/data/hd/global/ui/panel/horadric_cube/horadriccube_bg.sprite":
        "4c61fdf853cb7143b9d1a000009e83253391671a78712b460043f0fe857b9370",
    "files/data/hd/global/ui/panel/pd2r/altar_bg.sprite":
        "65e3e0e31f945317a466052791b085a346717ff9cdb37df0e68788da5b9e4ead",
    "files/data/hd/global/ui/controller/panel/pd2r/inventorybg.sprite":
        "f4819289a15f2560f560eaf0f5a174238748f8eb92587564389c26c4f66ff9e7",
    "files/data/hd/global/ui/controller/panel/pd2r/inventorybg.lowend.sprite":
        "5e2d78729081b63b1b7fb024dfdc7338d55804aabc3a3877621e33730b0e3dd3",
    "files/data/hd/global/ui/controller/panel/pd2r/inventorybg_classic.sprite":
        "5bdcf9b2b6adbe55f7318296b4aa55b1fd7956bad541889519c4b6c566b88d9e",
    "files/data/hd/global/ui/controller/panel/pd2r/inventorybg_classic.lowend.sprite":
        "ae9be7b3a2d34d08c0de4239ccd83bda70b77e942025886fcd812729d2adaaef",
}


def generator_digest():
    dc6, _, images = P.pd2_art.modkit()
    sources = [P.__file__, P.pd2_art.__file__, inspect.getfile(P.read_sprite), dc6.__file__, images.__file__]
    return json_digest({Path(path).name: python_digest(Path(path)) for path in sources})


def reference(stock):
    paths = ["hd/global/ui/panel/inventory/classic_background.sprite", "global/palette/act1/pal.dat",
             *(f"{P.CONTROLLER_INV}/{name}" for name in P.CONTROLLER_INV_ART)]
    for path in paths:
        stock.path("data/" + path)
    with tempfile.TemporaryDirectory() as temporary:
        target = Path(temporary)
        for rel in ALTAR_INPUTS:
            (target / rel).parent.mkdir(parents=True, exist_ok=True)
            shutil.copy(ROOT / rel, target / rel)
        for rel in (P.HD_ALTAR, P.SD_ALTAR, P.CONTROLLER_INV_OUT):
            (target / rel).parent.mkdir(parents=True, exist_ok=True)
        P.build_altar(target, stock.root / "data")
        P.build_controller_inventory(target, stock.root / "data")
        controller = [f"{P.CONTROLLER_INV_OUT}/{name}" for name in P.CONTROLLER_INV_ART]
        return {
            "generator": generator_digest(),
            "altar_inputs": {p: digest((ROOT / p).read_bytes()) for p in ALTAR_INPUTS},
            "altar": {p: digest((target / p).read_bytes()) for p in (P.HD_ALTAR, P.SD_ALTAR)},
            "controller": {p: digest((target / p).read_bytes()) for p in controller},
        }


def ramp(w: int, h: int) -> Image:
    """Each pixel's first byte is its x, drawn (byte 3 255) except column 0."""
    img = Image(w, h)
    for y in range(h):
        for x in range(1, w):
            img.px[(y * w + x) * 4], img.px[(y * w + x) * 4 + 3] = x, 255
    return img


class PanelsTests(unittest.TestCase):
    def test_widen_draws_the_second_column_twice_and_moves_the_frame_apart(self):
        img = ramp(10, 4)
        P.widen(img, grid=[2, 1], cell=2, size=[2, 1], border=1)  # frame x 1-6: border, cells 2-3 and 4-5, border
        self.assertEqual([img.px[(1 * 10 + x) * 4] for x in range(10)], [1, 2, 3, 4, 5, 4, 5, 6, 8, 9])

    def test_dc6_panel_round_trips_and_keeps_later_frames(self):
        panel = ramp(5, 6)
        frames = [(3, 4, 0, 0), (2, 4, 0, 0), (3, 2, 0, 0), (2, 2, 0, 0)]
        blobs = [struct.pack("<8i", 0, w, h, ox, oy, 0, 0, len(b := P.dc6_frame(panel, (k % 2) * 3, (k // 2) * 4, w, h)))
                 + b + b"\xee\xee\xee" for k, (w, h, ox, oy) in enumerate(frames)]
        blobs.append(b"extra frame")
        ptrs, at = [], 24 + 4 * len(blobs)
        for blob in blobs:
            ptrs.append(at)
            at += len(blob)
        data = struct.pack("<6I", 6, 1, 0, 0xEEEEEEEE, 1, len(blobs)) + struct.pack(f"<{len(ptrs)}I", *ptrs) + b"".join(blobs)
        _, back = P.dc6_panel(data)
        self.assertEqual(back.px, panel.px)
        out = P.redraw_dc6(data, {"grid": [1, 1], "cell": 1, "size": [2, 1], "border": 0})
        self.assertTrue(out.endswith(b"extra frame"))
        _, wide = P.dc6_panel(out)
        self.assertEqual([wide.px[(1 * 5 + x) * 4] for x in range(5)], [0, 1, 2, 2, 4])

    def test_altar_art_rebuilds_byte_for_byte(self):  # #1413
        stock = load("checks")["panels"]
        self.assertEqual(generator_digest(), stock["generator"], "regenerate panel reference outputs")
        for rel, expected in (stock["altar_inputs"] | stock["altar"]).items():
            self.assertEqual(digest((ROOT / rel).read_bytes()), FRAMED.get(rel, expected), rel)

    def test_classic_and_expansion_use_the_shared_inventory_geometry(self):
        need(self)
        rotw = rows("inventory")
        base = rows("base/inventory")
        self.assertEqual(base, rotw)
        player_classes = {row["Player Class"] for row in rows("playerclass")} - {"Expansion"}
        for suffix in ("", "2"):
            for player_class in player_classes:
                row = next(row for row in base if row["class"] == player_class + suffix)
                self.assertEqual((row["gridX"], row["gridY"]), ("10", "8"), row["class"])

    def test_taller_tiles_the_strip_at_the_row(self):
        img = Image(1, 5)
        for y in range(5):
            img.px[y * 4] = y
        out = P.taller(img, at=1, cell=2, rows=2)
        self.assertEqual([out.px[y * 4] for y in range(out.h)], [0, 1, 2, 1, 2, 1, 2, 3, 4])

    def test_controller_inventory_art_rebuilds_byte_for_byte(self):  # #1440
        stock = load("checks")["panels"]
        self.assertEqual(generator_digest(), stock["generator"], "regenerate panel reference outputs")
        for rel, expected in stock["controller"].items():
            self.assertEqual(digest((ROOT / rel).read_bytes()), FRAMED.get(rel, expected), rel)


if __name__ == "__main__":
    unittest.main()
