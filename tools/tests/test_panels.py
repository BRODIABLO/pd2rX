import inspect
import os
import json
import struct
import sys
import tempfile
import unittest
from pathlib import Path
from unittest.mock import patch

sys.path.insert(0, str(Path(__file__).resolve().parent.parent))
import pd2_panels as P  # noqa: E402
from pd2_skilltrees import Image  # noqa: E402
from data_tables import need, rows  # noqa: E402
from reference_data import digest, json_digest, load, python_digest  # noqa: E402

ROOT = Path(__file__).resolve().parents[2]
ALTAR_INPUTS = (P.CUBE_OUT, *P.SD_INPUTS)
STOCK_INPUTS = (P.CUBE, "hd/global/ui/panel/inventory/classic_background.sprite", "global/palette/act1/pal.dat",
                *(f"{P.CONTROLLER_INV}/{name}" for name in P.CONTROLLER_INV_ART))


def generator_digest():
    dc6, _, images = P.pd2_art.modkit()
    sources = [P.__file__, P.pd2_art.__file__, inspect.getfile(P.read_sprite), dc6.__file__, images.__file__]
    return json_digest({Path(path).name: python_digest(Path(path)) for path in sources})


def reference(stock):
    for path in STOCK_INPUTS:
        stock.path("data/" + path)
    with tempfile.TemporaryDirectory() as temporary:
        target = Path(temporary)
        P.build_stock(target, stock.root / "data")
        return {
            "generator": generator_digest(),
            "altar_inputs": {p: digest((target / p).read_bytes()) for p in ALTAR_INPUTS},
            "altar": {p: digest((target / p).read_bytes()) for p in P.ALTARS},
            "controller": {p: digest((target / p).read_bytes()) for p in P.CONTROLLER},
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

    def test_stock_generator_and_unmodified_altar_art(self):
        stock = load("checks")["panels"]
        self.assertEqual(generator_digest(), stock["generator"], "regenerate panel reference outputs")
        for rel in P.SD_INPUTS:
            self.assertEqual(digest((ROOT / rel).read_bytes()), stock["altar_inputs"][rel], rel)
        for rel in P.ALTARS:
            self.assertEqual(digest((ROOT / rel).read_bytes()), stock["altar"][rel], rel)

    def test_lightning_masters_match_approved_receipts(self):
        for receipt, paths in (("pass2", (P.CUBE_OUT,)), ("pass3", P.CONTROLLER)):
            hashes = json.loads((ROOT / "pd2rx/docs/lightning-ui" / receipt / "changes.json").read_bytes())
            for rel in paths:
                self.assertEqual(digest((ROOT / rel).read_bytes()), hashes[rel], rel)

    def test_overlay_replaces_only_verified_stock_and_rejects_drift(self):
        paths = (P.CUBE_OUT, *P.CONTROLLER)
        stock = {"altar_inputs": {}, "altar": {}, "controller": {rel: digest(b"stock") for rel in paths}}
        with tempfile.TemporaryDirectory() as temporary, patch.object(P, "load", return_value={"panels": stock}):
            stage = Path(temporary)
            for rel in paths:
                (stage / rel).parent.mkdir(parents=True, exist_ok=True)
                (stage / rel).write_bytes(b"stock")
            (stage / paths[-1]).write_bytes(b"drift")
            with self.assertRaisesRegex(ValueError, "stock panel mismatch"):
                P.apply_lightning(stage)
            self.assertEqual((stage / P.CUBE_OUT).read_bytes(), b"stock")
            (stage / paths[-1]).write_bytes(b"stock")
            P.apply_lightning(stage)
            for rel in paths:
                self.assertEqual(digest((stage / rel).read_bytes()), digest((ROOT / rel).read_bytes()), rel)

    def test_rebuild_stock_and_lightning_byte_for_byte(self):
        data = Path(os.environ.get("PD2_PANEL_DATA", P.pd2_table.D2R_DATA))
        if "PD2_PANEL_DATA" not in os.environ and not all((data / p).is_file() for p in STOCK_INPUTS):
            self.skipTest("set PD2_PANEL_DATA to extracted D2R data for the full rebuild")
        with tempfile.TemporaryDirectory() as temporary:
            target = Path(temporary)
            P.build_panels(target, data)
            for rel in (*P.ALTARS, P.CUBE_OUT, *P.CONTROLLER):
                self.assertEqual(digest((target / rel).read_bytes()), digest((ROOT / rel).read_bytes()), rel)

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


if __name__ == "__main__":
    unittest.main()
