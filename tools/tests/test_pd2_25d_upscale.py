"""pd2_25d_upscale (#2323) on synthetic atlases: the cell checks catch seams, alpha loss, halos and missing cells, and the
cache reuses only entries whose hash checks out. The real 4x pipeline runs only with the local inputs set."""
import argparse
import json
import os
import struct
import sys
import tempfile
import unittest
from pathlib import Path

import numpy as np

sys.path.insert(0, str(Path(__file__).resolve().parent.parent))
import pd2_25d_stage as S  # noqa: E402
from stage_fixtures import LOCAL_INPUTS, diablo_map_args, output_hashes  # noqa: E402
import pd2_25d_upscale as U  # noqa: E402

FLOOR = (0, 0, 160, 79)     # x, y, w, h in the fixture atlas
WALL = (170, 4, 40, 60)


def fixture():
    """(1x rgba, table): a seamless floor diamond (its texture repeats on the floor grid) and a wall cell."""
    small = np.zeros((96, 224, 4), np.uint8)
    yy, xx = np.mgrid[0:79, 0:160].astype(np.float32) + 0.5
    u, v = xx / 160 + yy / 80, xx / 160 - yy / 80            # one period per floor-grid step
    tex = 128 + 40 * np.sin(2 * np.pi * u) + 30 * np.cos(2 * np.pi * v)
    diamond = np.abs(xx - 80) / 80 + np.abs(yy - 39.5) / 39.5 <= 1
    small[0:79, 0:160, :3] = np.clip(tex, 0, 255)[..., None].astype(np.uint8)
    small[0:79, 0:160, 3] = diamond * 255
    x, y, w, h = WALL
    wy, wx = np.mgrid[0:h, 0:w]
    small[y:y + h, x:x + w, :3] = (100 + wx + wy)[..., None].astype(np.uint8)
    small[y:y + h, x:x + w, 3] = 255
    table = {"atlas": "fix", "size": [224, 96], "tiles": {
        "floor": {"atlas_xy": [0, 0], "sprite_rect": [0, 0, 160, 79]},
        "wall": {"atlas_xy": [x, y], "sprite_rect": [0, 0, w, h]}}}
    return small, table


def up4(small):
    return np.kron(small, np.ones((4, 4, 1), np.uint8))


def region(big, cell):
    x, y, w, h = cell
    return big[y * 4:(y + h) * 4, x * 4:(x + w) * 4]


class CheckTests(unittest.TestCase):
    def problems(self, big):
        small, table = fixture()
        return U.check_atlas(small, big, table, 4)[0]

    def test_a_faithful_4x_passes(self):
        small, table = fixture()
        problems, stats = U.check_atlas(small, up4(small), table, 4)
        self.assertEqual(problems, [])
        self.assertEqual(stats["floor_tiles"], 1)
        self.assertLess(stats["seam_ratio_max"], U.SEAM_MAX)

    def test_each_defect_is_caught(self):
        small, _ = fixture()

        def missing(b):
            region(b, WALL)[...] = 0

        def alpha_loss(b):
            region(b, WALL)[:, :80, 3] = 0

        def spill(b):
            b[350:370, 100:120, 3] = 255     # between the cells

        def halo(b):
            r = region(b, WALL)
            r[:6, :, :3] //= 3
            r[-6:, :, :3] //= 3
            r[:, :6, :3] //= 3
            r[:, -6:, :3] //= 3

        def seam(b):
            r = region(b, FLOOR)
            ramp = np.linspace(-30, 30, r.shape[1], dtype=np.float32)[None, :, None]
            r[..., :3] = np.clip(r[..., :3] + ramp, 0, 255).astype(np.uint8)

        for fn, word in ((missing, "missing cell"), (alpha_loss, "alpha lost"), (spill, "alpha outside"),
                         (halo, "dark edge halo"), (seam, "seam")):
            with self.subTest(word):
                big = up4(small)
                fn(big)
                self.assertTrue(any(word in p for p in self.problems(big)), (word, self.problems(big)))

    def test_a_notched_floor_diamond_is_redrawn_inside_its_art(self):
        # #2430: MXL gives a nearly full diamond (a roof corner cut out) the whole 4x diamond, alpha over the notch
        small, table = fixture()
        full = np.kron(small[0:79, 0:160, 3], np.ones((4, 4), np.uint8))
        small[60:79, 40:80, 3] = 0
        big = up4(small)
        region(big, FLOOR)[..., 3] = full
        self.assertTrue(any("floor: alpha outside its art" in p for p in U.check_atlas(small, big, table, 4)[0]))

        def redraw(px):
            return np.dstack([up4(px)[..., :3], U.art_alpha(full, px[..., 3] > 0, 4)])
        self.assertEqual(U.repair(small, big, table, 4, redraw), ["floor"])
        self.assertEqual(U.check_atlas(small, big, table, 4)[0], [])
        self.assertTrue((U.art_alpha(full, full[::4, ::4] > 0, 4) == full).all())   # a full diamond keeps its alpha

    def test_a_redraw_that_still_fails_is_drawn_with_its_own_rim(self):
        # #2435: Act 4 lava, a bright crack on one edge only; the repeating canvas puts it on the opposite rim
        small, table = fixture()
        big = up4(small)
        region(big, FLOOR)[..., :3] //= 3                       # fails the halo check: MXL's picture
        calls = []

        def redraw(px, own=False):
            calls.append(own)
            b = up4(px)
            if not own:
                b[:8, :, :3] = 255                              # the first redraw: a bright halo along the top rim
            return b
        self.assertEqual(U.repair(small, big, table, 4, redraw), ["floor"])
        self.assertEqual(calls, [False, True])
        self.assertEqual(U.check_atlas(small, big, table, 4)[0], [])

    def test_the_own_canvas_keeps_the_tile_art_in_its_centre(self):
        small, _ = fixture()
        px = small[0:79, 0:160].copy()
        px[0:40, 0:80, :3] = 250                                # an edge that does not continue into the next copy
        px[..., 3] = U._grow(px[..., 3] > 0, U.FLOOR_GROWN) * 255   # a map floor atlas: alpha grown past the art
        op = px[..., 3] > 0
        centre = np.s_[79:158, 160:320]
        self.assertTrue((U.floor_canvas(px, own=True)[centre][op] == px[op]).all())
        self.assertFalse((U.floor_canvas(px)[centre][op] == px[op]).all())   # the repeating order replaces its rim

    def test_a_wrong_size_is_refused(self):
        small, table = fixture()
        self.assertIn("not 4 x", U.check_atlas(small, up4(small)[:-4], table, 4)[0][0])


class CacheTests(unittest.TestCase):
    def setUp(self):
        from PIL import Image
        self.tmp = tempfile.TemporaryDirectory()
        root = Path(self.tmp.name)
        self.exp = root / "export"
        self.exp.mkdir()
        small, table = fixture()
        Image.fromarray(small, "RGBA").save(self.exp / "fix_atlas.png")
        (self.exp / "fix_atlas.json").write_text(json.dumps(table), encoding="utf-8")
        self.root, self.calls = root, 0

    def tearDown(self):
        self.tmp.cleanup()

    def run_once(self, out):
        def fake(png, _table):
            self.calls += 1
            return up4(U.load(png))
        a = argparse.Namespace(export=self.exp, out=self.root / out, cache=self.root / "cache", mxl=None, esrgan=None)
        return U.atlas(a, upscale=fake)

    def test_warm_reuse_is_hash_checked(self):
        cold = self.run_once("a")
        self.assertEqual(self.calls, 1)
        warm = self.run_once("b")
        self.assertEqual(self.calls, 1)
        self.assertEqual(cold, warm)
        self.assertEqual((self.root / "a/fix_atlas.png").read_bytes(), (self.root / "b/fix_atlas.png").read_bytes())
        self.assertEqual((self.root / "a/fix_atlas.json").read_bytes(), (self.exp / "fix_atlas.json").read_bytes())
        obj = next((self.root / "cache/objects").glob("*.png"))
        obj.write_bytes(obj.read_bytes()[:-8] + b"tampered")
        self.assertEqual(self.run_once("c"), cold)
        self.assertEqual(self.calls, 2)

    def test_a_tile_miss_raises_and_starts_no_esrgan(self):   # #3090: GPU upscales are off
        from unittest import mock
        sent = []

        def exe(rgbs, _model, _esrgan):
            sent.append(len(rgbs))
            return [up4(r) for r in rgbs]
        a, b = (np.full((5, 7, 3), v, np.uint8) for v in (10, 20))
        with mock.patch.dict(os.environ, {"PD2R_ESRGAN_OWNER_RUN": "1"}):
            U.tile_cache(self.root / "cache", {"pins": {}}, exe)([a], "m", None)   # the owner's run fills the cache
        with mock.patch.dict(os.environ):
            os.environ.pop("PD2R_ESRGAN_OWNER_RUN", None)
            run = U.tile_cache(self.root / "cache", {"pins": {}}, exe)
            self.assertEqual(len(run([a], "m", None)), 1)   # a full hit needs no go
            with self.assertRaisesRegex(U.UpscaleError, "1 of 2 tiles are not in"):
                run([a, b], "m", None)
            with mock.patch.object(U.subprocess, "run", side_effect=AssertionError("Real-ESRGAN started")):
                with self.assertRaisesRegex(U.UpscaleError, "GPU upscales are off"):
                    U.devices(self.root / "x.exe")
        self.assertEqual(sent, [1])

    def test_shared_tiles_make_no_new_esrgan_call(self):
        from unittest import mock
        mock.patch.dict(os.environ, {"PD2R_ESRGAN_OWNER_RUN": "1"}).start()
        self.addCleanup(mock.patch.stopall)
        sent = []

        def exe(rgbs, _model, _esrgan):
            sent.append(len(rgbs))
            return [up4(r) for r in rgbs]
        run = U.tile_cache(self.root / "cache", {"pins": {}}, exe)
        a, b, c = (np.full((5, 7, 3), v, np.uint8) for v in (10, 20, 30))
        first = run([a, b], "m", None)
        second = run([b, c, a], "m", None)          # a second atlas: two tiles shared, one new
        self.assertEqual(sent, [2, 1])
        self.assertTrue(np.array_equal(second[0], first[1]) and np.array_equal(second[2], first[0]))
        run([a, b, c], "m", None)
        self.assertEqual(sent, [2, 1])
        self.assertEqual(run.stats, {"tiles": 8, "drawn": 3})
        U.tile_cache(self.root / "cache", {"pins": {"x": "y"}}, exe)([a], "m", None)   # other pins: drawn again
        self.assertEqual(sent, [2, 1, 1])

    def test_passed_devices_start_no_esrgan_process(self):
        from unittest import mock
        a = argparse.Namespace(mxl=self.root, esrgan=self.root / "x.exe", devices='["0 GPU"]')
        with mock.patch.object(U, "check_pins", return_value={}), mock.patch.object(U, "sha", return_value=""),                 mock.patch.object(U.subprocess, "run", side_effect=AssertionError("Real-ESRGAN started")):
            self.assertEqual(U.esrgan_env(a)["devices"], ["0 GPU"])   # tile hits then draw nothing (test above)

    def test_a_used_out_folder_is_refused(self):
        self.run_once("a")
        with self.assertRaisesRegex(SystemExit, "not empty"):
            self.run_once("a")

    def test_unpinned_files_are_refused(self):
        exe = self.root / "esr" / "realesrgan-ncnn-vulkan.exe"
        for rel in U.PINS:
            (exe.parent / rel).parent.mkdir(parents=True, exist_ok=True)
            (exe.parent / rel).write_bytes(b"x")
        with self.assertRaisesRegex(SystemExit, "not the pinned build"):
            U.check_pins(exe)
        (exe.parent / "models/realesrgan-x4plus.bin").unlink()
        with self.assertRaisesRegex(SystemExit, "pinned file missing"):
            U.check_pins(exe)


class AtlasTextureTests(unittest.TestCase):
    """pd2_25d_stage.atlas_textures: a --albedo build's atlas textures are BC1 (#2507), at the picture's size, with the mips."""

    def layout(self, root, fmt=S.FMT_BC1, mips=S.floor_mips(4), table=None):
        from PIL import Image
        for d in ("export", "albedo", "out"):
            (root / d).mkdir(exist_ok=True)
        t = {"atlas": "x_floor", "size": [8, 4], "tiles": {}}
        (root / "export/x_floor_atlas.json").write_text(json.dumps(t))
        (root / "albedo/x_floor_atlas.json").write_text(json.dumps(table or t))
        Image.new("RGBA", (32, 16)).save(root / "albedo/x_floor_atlas.png")
        tex = root / "out" / (S.ATLAS_TEX % ("m", "x_floor"))
        tex.parent.mkdir(parents=True, exist_ok=True)
        tex.write_bytes(b"<DE(" + struct.pack("<3I", fmt | 2 << 16 | mips << 24, 32, 16))

    def check(self, **kw):
        with tempfile.TemporaryDirectory() as tmp:
            root = Path(tmp)
            self.layout(root, **kw)
            return S.atlas_textures(root / "out", root / "albedo", root / "export")

    def test_a_4x_bc1_texture_passes(self):
        r = self.check()
        self.assertEqual((r["problems"], r["scale"]), ([], [4]))

    def test_wrong_format_mips_or_layout_are_reported(self):
        self.assertIn("want 58", self.check(fmt=S.FMT_BC3)["problems"][0])
        self.assertIn("4 mips", self.check(mips=5)["problems"][0])
        self.assertIn("layout", self.check(table={"atlas": "x_floor", "size": [8, 8], "tiles": {}})["problems"][0])

    def test_an_atlas_without_a_picture_is_reported(self):
        with tempfile.TemporaryDirectory() as tmp:
            root = Path(tmp)
            self.layout(root)
            (root / "albedo/x_floor_atlas.png").unlink()
            self.assertIn("fall back to 1x", S.atlas_textures(root / "out", root / "albedo", root / "export")["problems"][0])


LOCAL = (*LOCAL_INPUTS, "PD2R_ESRGAN")


@unittest.skipUnless(all(os.environ.get(k) for k in LOCAL), "trusted-tier: set " + ", ".join(LOCAL) + " to the local inputs")
class DeterministicUpscaleTests(unittest.TestCase):
    """PD2R_ESRGAN: the pinned realesrgan-ncnn-vulkan.exe. Two cold 4x builds (fresh caches) match file for file, and a
    warm run from the first cache gives the same atlases without upscaling."""

    def build(self, out, extra):
        self.assertEqual(S.main(diablo_map_args(out) + extra), 0)

    def upscale(self, exp, cache, out):
        U.atlas(argparse.Namespace(mxl=os.environ["PD2R_MXL"], esrgan=os.environ["PD2R_ESRGAN"], export=exp,
                                   cache=cache, out=out))

    def test_two_cold_4x_builds_match_and_the_warm_cache_agrees(self):
        with tempfile.TemporaryDirectory() as tmp:
            t = Path(tmp)
            self.build(t / "1x", ["--export", str(t / "export")])
            runs = []
            for n in (1, 2):
                self.upscale(t / "export", t / f"cache{n}", t / f"up{n}")
                self.build(t / f"4x{n}", ["--albedo", str(t / f"up{n}")])
                runs.append((output_hashes(t / f"up{n}"), output_hashes(t / f"4x{n}")))
            self.assertEqual(runs[0], runs[1])
            self.upscale(t / "export", t / "cache1", t / "warm")
            self.assertEqual(output_hashes(t / "warm"), runs[0][0])
            manifest = json.loads((t / "4x1/manifest.json").read_text("utf-8"))
            self.assertEqual(manifest["audit"]["albedo"], {"atlases": 3, "scale": [4]})
            one = json.loads((t / "1x/manifest.json").read_text("utf-8"))["outputs"]
            changed = sorted(k for k, v in manifest["outputs"].items() if one.get(k) != v)
            self.assertTrue(changed and all(k.endswith("_alb.texture") for k in changed), changed)


if __name__ == "__main__":
    unittest.main()
