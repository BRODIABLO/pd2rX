"""Offline invariants for the last Lightning UI composition layer."""
import json
from pathlib import Path
import sys
import unittest

import numpy as np

ROOT = Path(__file__).resolve().parents[2]
sys.path.insert(0, str(ROOT / "pd2rx/tools/lightning_ui"))
import cinder as c  # noqa: E402


class ExteriorFrames(unittest.TestCase):
    @classmethod
    def setUpClass(cls):
        cls.folder = ROOT / "pd2rx/lightning-ui/cinder"
        spec = json.loads((cls.folder / "frames.json").read_bytes())
        cls.jobs = spec["panels"]
        cls.ui = ROOT / "files/data/hd/global/ui"
        cls.thin = ROOT / "pd2rx/lightning-ui/thin" / c.PREFIX
        cls.kit, cls.stone = c.inputs(cls.folder, spec, (cls.ui / "panel/panel_bg.sprite").read_bytes())

    def render(self, key):
        job = self.jobs[key]
        path = self.thin / key
        before = (path if path.is_file() else self.ui / key).read_bytes()
        after, count = c.bake(before, job, self.folder, self.kit, self.stone)
        self.assertEqual((c.digest(after), count), (job["after"], job["changed"]), key)
        self.assertEqual(before[:40], after[:40])
        a, b = c.pixels(before), c.pixels(after)

        if "rect" in job:
            y, x = np.where(np.any(a != b, axis=2))
            left, t, r, bottom = job["rect"]
            self.assertTrue(np.all((x >= left) & (x < r) & (y >= t) & (y < bottom)))
            x = x-left+job["origin"][0]
            y = y-t+job["origin"][1]
            w, h = job["parent"]
            depth = 16 if ".lowend." in key else 32
            depth = max(depth, *job["bands"], *(max(size) for size in job.get("corner_masks", {}).values()))
            self.assertTrue(np.all(np.minimum.reduce([x, y, w-1-x, h-1-y]) < depth), key)
            # Independently bound alpha changes and verify every physical edge.
            yy, xx = np.ogrid[:bottom-t, :r-left]
            xx, yy = xx+job["origin"][0], yy+job["origin"][1]
            band = job["band"]
            mask = (xx < band) | (yy < band) | (xx >= w-band) | (yy >= h-band)
            a0, b0 = a[t:bottom, left:r], b[t:bottom, left:r]
            for start, top, end, bot in job.get("repairs", []):
                mask[top:bot, start:end] |= a0[top:bot, start:end, 3] < 255
            self.assertFalse(np.any((a0[:, :, 3] != b0[:, :, 3]) & ~mask), key)
            for edge, active in ((b0[0], yy.min() == 0), (b0[-1], yy.max() == h-1),
                                 (b0[:, 0], xx.min() == 0), (b0[:, -1], xx.max() == w-1)):
                if active:
                    self.assertEqual(int(edge[:, 3].min()), 255, key)
                    self.assertGreaterEqual(int(edge[:, 0].min()), 30, key)
        return b

    def test_bronze_uses_only_the_outer_strips(self):
        for key in ("panel/pd2rx/lightning/skill_frame.sprite", "pd2rx_hire_c/desktop_background.lowend.sprite"):
            job = self.jobs[key]
            b = self.render(key)
            art = c.frame(self.kit, job)
            depth = job["band"]
            self.assertTrue(np.array_equal(b[:depth], art[:depth]))
            raw = c.pixels((self.ui / key).read_bytes())
            self.assertTrue(np.array_equal(b[32:-32, 32:-32], raw[32:-32, 32:-32]))

    def test_perimeters_and_scopes(self):
        self.assertEqual(len(self.jobs), 128)
        for key in self.jobs:
            self.assertFalse(any(word in key.lower() for word in (
                "mainmenubg_r", "cathedral", "loading/", "button", "questlogtab",
                "cosmetics_backdrop", "skillfooter", "inventorybg", "list_trim", "selection", "slot_")))
            self.render(key)

    def test_compendium_crops_join_without_internal_borders(self):
        folder = "panel/pd2rx/collection/unified/"
        for ext, scale in ((".sprite", 1), (".lowend.sprite", 2)):
            whole = self.render(folder+"storage"+ext)
            self.assertTrue(np.array_equal(whole[:182//scale], self.render("compendium/grail_header"+ext)))
            for key, y in (("compendium/grail_field", 178), (folder+"catalogue_field", 182),
                           (folder+"footer-backing", 1194), (folder+"footer-storage", 1194)):
                self.assertTrue(np.array_equal(whole[y//scale:], self.render(key+ext)), key)

    def test_refuses_a_changed_source(self):
        for key in ("panel/pd2r/altar_bg.sprite", "pd2rx_mercenary_c/equipment_controller.sprite"):
            data = bytearray((self.ui / key).read_bytes())
            data[len(data)//2] ^= 1
            with self.assertRaisesRegex(ValueError, "Unreviewed source"):
                c.bake(data, self.jobs[key], self.folder, self.kit, self.stone)
