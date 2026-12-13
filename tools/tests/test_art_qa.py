"""pd2_art_qa (#2923): the GPU gate refuses while a game check runs, and the metrics tell a clean build from a broken one."""
import sys
import unittest
from pathlib import Path
from types import SimpleNamespace

import numpy as np

sys.path.insert(0, str(Path(__file__).resolve().parent.parent))
import pd2_art_qa as qa


def rng_image(seed=1, n=512):
    r = np.random.default_rng(seed)
    a = np.zeros((n, n, 4), np.uint8)
    a[..., :3] = lowres(r, n)
    a[..., 3] = 255
    return a


def lowres(r, n):
    small = r.integers(40, 200, (n // 8, n // 8, 3)).astype(np.uint8)
    return np.kron(small, np.ones((8, 8, 1), np.uint8))


class Gate(unittest.TestCase):
    def test_busy_refuses_and_free_passes(self):
        def busy(globs):
            return SimpleNamespace(free=False, why="lock held: game.lock.3")

        with self.assertRaises(SystemExit) as e:
            qa.gate(0, check=busy, globs=[])
        self.assertEqual(e.exception.code, 3)
        qa.gate(0, check=lambda globs: SimpleNamespace(free=True, why="free"), globs=[])

    def test_wait_retries_until_free(self):
        reads = iter([False, False, True])
        qa.gate(60, check=lambda g: SimpleNamespace(free=next(reads), why="busy"), globs=[], sleep=lambda s: None)

    def test_wait_gives_up(self):
        with self.assertRaises(SystemExit):
            qa.gate(30, check=lambda g: SimpleNamespace(free=False, why="busy"), globs=[], sleep=lambda s: None)

    def test_a_held_lock_file_blocks_and_none_frees(self):
        import tempfile
        with tempfile.TemporaryDirectory() as d:
            self.assertTrue(qa.locks_only([str(Path(d) / "game.lock.*")]).free)
            (Path(d) / "game.lock.3").write_text("x")
            self.assertFalse(qa.locks_only([str(Path(d) / "game.lock.*")]).free)

    def test_modkit_game_alone_reaches_the_site_locks(self):
        import os
        import types
        from unittest import mock
        seen = []
        site = types.SimpleNamespace(locks_of=lambda g: seen.append(g) or [], casc_game_dir=mock.Mock(side_effect=RuntimeError("none")))
        env = {k: v for k, v in os.environ.items() if k not in ("ASSETKIT_CASC_GAME", "MODKIT_GAME")}
        with mock.patch.dict(os.environ, {**env, "MODKIT_GAME": "G"}, clear=True), mock.patch.object(qa, "toolkit"),                 mock.patch.dict(sys.modules, {"assetkit": types.SimpleNamespace(site=site), "assetkit.site": site}):
            self.assertTrue(qa.locks_only().free)
        self.assertEqual(seen, ["G"])
        with mock.patch.dict(os.environ, env, clear=True), mock.patch.object(qa, "toolkit"),                 mock.patch.dict(sys.modules, {"assetkit": types.SimpleNamespace(site=site), "assetkit.site": site}):
            self.assertTrue(qa.locks_only().free)                  # no game folder: skipped, no crash

    def test_refusal_exits_3(self):
        with self.assertRaises(SystemExit) as e:
            qa.gate(0, check=lambda g: SimpleNamespace(free=False, why="lock held"), globs=[])
        self.assertEqual(e.exception.code, 3)


class Metrics(unittest.TestCase):
    def test_texture_bytes_match_the_relative_path_and_empty_fails(self):
        import tempfile
        with tempfile.TemporaryDirectory() as d:
            tex = Path(d) / "frozenriver1x" / "hd" / "env" / "texture"      # the map name in the root path must not count
            (tex / "pd2r25d" / "frozenriver1").mkdir(parents=True)
            (tex / "pd2r25d" / "other").mkdir()
            (tex / "pd2r25d" / "frozenriver1" / "a.texture").write_bytes(b"1234")
            (tex / "pd2r25d" / "other" / "b.texture").write_bytes(b"12")
            root = Path(d) / "frozenriver1x"
            self.assertEqual(qa.texture_bytes(root, "frozenriver1"), 4)
            self.assertEqual(qa.texture_bytes(root, "nomap"), 0)

    def test_transparent_crops_are_skipped_in_detail(self):
        a = rng_image()
        a[..., 3] = 0
        self.assertEqual(qa.compare(a, a.copy(), a.copy(), (0, 0, 0, 0), 1.0)["detail"]["crops"], 0)

    def test_de00_sharma_pair(self):
        self.assertAlmostEqual(float(qa.de00([50, 2.6772, -79.7751], [50, 0, -82.7485])), 2.0425, places=3)

    def test_phase_shift(self):
        g = qa.luma(rng_image())
        self.assertLess(qa.phase_shift(g, g), 0.5)
        self.assertGreater(qa.phase_shift(g, np.roll(g, 6, 1)), 4)

    def test_identical_renders_pass(self):
        a = rng_image()
        m = qa.compare(a, a.copy(), a.copy(), (0, 0, 0, 0), 1.0)
        self.assertEqual(m["silhouette_alpha_equal"], 1.0)
        self.assertEqual(m["colour"]["max_de00"], 0.0)
        self.assertTrue(all(v for k, v in m["pass"].items() if k != "joins"), m)

    def test_darker_remaster_fails_colour_and_silhouette(self):
        a = rng_image()
        b = a.copy()
        b[..., :3] = (b[..., :3] * 0.8).astype(np.uint8)
        b[:40, :, 3] = 0
        m = qa.compare(a, b, a, (0, 0, 0, 0), 1.0)
        self.assertFalse(m["pass"]["colour"])
        self.assertFalse(m["pass"]["silhouette"])


if __name__ == "__main__":
    unittest.main()
