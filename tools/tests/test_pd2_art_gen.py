"""pd2_art_gen (#2922): the committed fixture plan rebuilds byte for byte, and a fake cache goes scan -> plan -> guide ->
import -> rerun with nothing pending."""
import json
import os
import sys
import tempfile
import unittest
from pathlib import Path
from unittest import mock

import numpy as np
from PIL import Image

sys.path.insert(0, str(Path(__file__).resolve().parent.parent))
import pd2_art_gen as G  # noqa: E402

DATA = Path(__file__).resolve().parent.parent / "data" / "pd2_art"


class FixturePlan(unittest.TestCase):
    def test_plan_is_reproducible_byte_for_byte(self):
        spec = json.loads((DATA / "qualify.spec.json").read_text("utf-8"))
        tiles = G.read_tiles(DATA / "qualify.tiles.tsv")
        # a reused runner checkout can keep a CRLF copy (core.autocrlf) that .gitattributes cannot rewrite; the plan's
        # JSON has no raw CR (ensure_ascii), so dropping CRs removes only checkout line ends: every other byte is compared
        committed = (DATA / "qualify.plan.json").read_bytes().replace(b"\r\n", b"\n")
        self.assertEqual(G.plan_bytes(G.plan(spec, tiles)), committed)

    def test_odd_tile_plans_are_reproducible(self):
        for name in ("odd-tiles", "odd-halo-retry", "act2", "act2-retry", "act3", "act3-retry", "act4", "act4-retry", "act5-ice", "act5-ice-retry",
                     "act5-siege", "act5-siege-retry"):
            spec = json.loads((DATA / f"{name}.spec.json").read_text("utf-8"))
            committed = (DATA / f"{name}.plan.json").read_bytes().replace(b"\r\n", b"\n")
            self.assertEqual(G.plan_bytes(G.plan(spec, G.read_tiles(DATA / f"{name}.tiles.tsv"))), committed, name)

    def test_every_tile_on_exactly_one_sheet(self):
        p = json.loads((DATA / "qualify.plan.json").read_text("utf-8"))
        placed = [t for b in p["batches"] for s in b["sheets"] for t in s["tiles"]]
        self.assertEqual(sorted(placed), sorted(t["tile"] for t in G.read_tiles(DATA / "qualify.tiles.tsv")))
        self.assertEqual(len(placed), len(set(placed)))
        self.assertEqual([b["name"] for b in p["batches"]], ["ancestral-trial", "ruined-cistern", "torajan-jungle"])
        for b in p["batches"]:
            for s in b["sheets"]:
                self.assertTrue(1 <= len(s["tiles"]) <= G.PER_SHEET)
                self.assertIn(s["group"], b["prompts"])


def tile(seed, w, h, diamond=False):
    rng = np.random.default_rng(seed)
    px = np.zeros((h, w, 4), np.uint8)
    px[..., :3] = rng.integers(0, 255, (h, w, 3))
    px[..., 3] = 255
    if diamond:
        y, x = np.mgrid[:h, :w]
        px[abs(x - w / 2) / (w / 2) + abs(y - h / 2) / (h / 2) > 1, 3] = 0
    return px


def fake_cache(root: Path, m: str) -> None:
    """One map's finished stage-1x export (a floor atlas and a wall atlas) and its 4x upscale entry."""
    exp = root / "maps" / "s1" / "out" / "export"
    up = root / "maps" / "up" / "out"
    exp.mkdir(parents=True)
    up.mkdir(parents=True)
    atlases = {f"{m}_floor": {"(0, 1, 0)": tile(1, 16, 8, True), "(0, 1, 1)": tile(2, 16, 8, True)},
               "act1-x-a1": {"wall_1_0_0": tile(3, 10, 20), "tree_14_0_0": tile(4, 12, 30)}}
    info = {}
    for name, tiles in atlases.items():
        atlas, table, x = np.zeros((32, 64, 4), np.uint8), {}, 2
        for k, px in tiles.items():
            h, w = px.shape[:2]
            atlas[2:2 + h, x:x + w] = px
            table[k] = {"atlas_xy": [x, 2], "sprite_rect": [0, -h, w, 0]}
            x += w + 2
        Image.fromarray(atlas).save(exp / f"{name}_atlas.png")
        (exp / f"{name}_atlas.json").write_text(json.dumps({"atlas": name, "size": [64, 32], "maps": [m], "tiles": table}))
        Image.fromarray(atlas).resize((256, 128), Image.Resampling.NEAREST).save(up / f"{name}_atlas.png")
        info[name] = {"in_png": G.hashlib.sha256((exp / f"{name}_atlas.png").read_bytes()).hexdigest()}
    (up / "upscale.json").write_text(json.dumps({"atlases": info}))
    for k in ("s1", "up"):
        (root / "maps" / k / ".done").write_text(k)


class EndToEnd(unittest.TestCase):
    def setUp(self):
        self.tmp = Path(tempfile.mkdtemp(prefix="l2922_"))
        self.cache, self.store = self.tmp / "cache", self.tmp / "store"
        self.generated = self.tmp / "gen"
        self.enterContext(mock.patch.object(G, "GENERATED", self.generated))
        fake_cache(self.cache, "m1")
        self.addCleanup(__import__("shutil").rmtree, self.tmp, True)

    def run_guide(self, plan, **kw):
        return G.guide(plan, "b1", self.store, self.cache, kw.get("first"), kw.get("most", 60), self.tmp / "gen")

    def test_scan_plan_guide_import_rerun(self):
        rows = G.scan(["m1"], self.cache)
        self.assertEqual(sorted(r[1] for r in rows), ["floor", "floor", "tree", "wall"])
        tsv = self.tmp / "t.tsv"
        tsv.write_text("tile\tkind\tw\th\tname\tmaps\n" + "".join("\t".join(map(str, r)) + "\n" for r in rows))
        spec = {"name": "p", "batches": [{"name": "b1", "maps": ["m1"],
                                          "prompt": {"prefix": "Repaint.", "floor": "Floors.", "wall": "Walls.", "tree": "Trees."}}]}
        plan = self.tmp / "plan.json"
        plan.write_bytes(G.plan_bytes(G.plan(spec, G.read_tiles(tsv))))
        self.assertEqual([s["group"] for s in json.loads(plan.read_text())["batches"][0]["sheets"]], ["floor", "wall", "tree"])

        pending = self.run_guide(plan)
        self.assertEqual([p["sheet"] for p in pending], ["b1-floor-001", "b1-wall-001", "b1-tree-001"])
        req = Path(pending[0]["request"])
        self.assertEqual((req / "prompt.txt").read_text(), "Repaint. Floors.\n")
        with Image.open(req / "guide.png") as g, Image.open(req / "mask.png") as m:
            self.assertEqual((g.size, m.size), (G.SHEET, G.SHEET))
            self.assertEqual(g.getpixel((5, 5)), G.GREY)
            self.assertEqual(m.getpixel((256, 256)), 255)
        self.assertEqual(len(json.loads((req / "request.json").read_text())["slots"]), 2)
        self.assertEqual([p["sheet"] for p in self.run_guide(plan, first=1)], ["b1-floor-001"])
        self.assertEqual(self.run_guide(plan, most=1)[0]["request"], str(req))   # same command, same request

        out = self.tmp / "gen.png"
        Image.new("RGB", (1536, 1024), (1, 2, 3)).save(out)
        with mock.patch.dict(os.environ, {"PD2R_ART_STORE": str(self.store)}):
            res = G.import_sheet(self.store, req, out, "s1")
        self.assertTrue((self.store / res["object"]).is_file())
        self.assertEqual(G.import_sheet(self.store, req, out, "s1"), res)   # importing again changes nothing
        self.assertEqual(self.run_guide(plan, first=1), [])                 # rerun: nothing to generate
        self.assertEqual(len(self.run_guide(plan)), 2)
        status = json.loads((self.store / "plans/p/b1/status.json").read_text())
        self.assertEqual((status["done"], status["sheets"]), (1, 3))
        ledger = [json.loads(x) for x in (self.store / "ledger.jsonl").read_text().splitlines()]
        self.assertEqual([(x["event"], x["sheet"], x["raw"]) for x in ledger], [("import", "b1-floor-001", res["raw"])])
        # #3017: guide records the export entries it read; a call row carries them for prune_25d_cache
        exports = json.loads((self.store / "plans/p/b1/status.json").read_text())["exports"]
        self.assertTrue(exports)
        G.call(self.store, Path(self.run_guide(plan)[0]["request"]), "s1")
        row = [json.loads(x) for x in (self.store / "ledger.jsonl").read_text().splitlines()][-1]
        self.assertEqual((row["event"], row["exports"]), ("call", exports))

        other = Path(self.run_guide(plan)[0]["request"])
        with self.assertRaisesRegex(SystemExit, "already the result"):
            G.import_sheet(self.store, other, out, "s1")                    # one picture is never two sheets' result
        Image.new("RGB", (1536, 1025 + 30), (1, 2, 3)).save(out)
        with self.assertRaisesRegex(SystemExit, "not the guide's 3:2"):
            G.import_sheet(self.store, other, out, "s1")
        Image.new("RGB", (1536, 1024), (9, 9, 9)).save(out)
        with self.assertRaisesRegex(SystemExit, "already has result"):
            G.import_sheet(self.store, req, out, "s1")

    def make_plan(self):
        rows = G.scan(["m1"], self.cache)
        tsv = self.tmp / "t.tsv"
        tsv.write_text("tile\tkind\tw\th\tname\tmaps\n" + "".join("\t".join(map(str, r)) + "\n" for r in rows))
        spec = {"name": "p", "batches": [{"name": "b1", "maps": ["m1"],
                                          "prompt": {"prefix": "", "floor": "F", "wall": "W", "tree": "T"}}]}
        plan = self.tmp / "plan.json"
        plan.write_bytes(G.plan_bytes(G.plan(spec, G.read_tiles(tsv))))
        return plan

    def picture(self, folder, name, colour, stamp):
        path = folder / name
        Image.new("RGB", (1536, 1024), (colour,) * 3).save(path)
        os.utime(path, (stamp, stamp))
        return path

    def test_next_call_closes_the_previous_session_even_across_batches(self):
        first, second, _ = (Path(p["request"]) for p in self.run_guide(self.make_plan()))
        gen = self.generated / "s1"
        gen.mkdir(parents=True)
        self.picture(gen, "stale.png", 1, 120)  # already present despite its later timestamp
        with mock.patch.object(G.time, "time", return_value=100):
            G.call(self.store, first, "s1")
        saved = self.picture(gen, "exec-a.png", 2, 99.999)
        other = second / "request.json"
        other.write_text(json.dumps({**json.loads(other.read_text()), "batch": "other"}))
        with mock.patch.object(G.time, "time", return_value=200):
            G.call(self.store, second, "s2")
        self.picture(gen, "late.png", 3, 199.999)  # appeared after the second call
        self.assertEqual(G.recover(self.store, self.generated, "p", "b1"), ["b1-floor-001"])
        self.assertEqual(json.loads((first / "result.json").read_text())["source"], str(saved))
        self.assertFalse((second / "result.json").exists())
        self.assertEqual(G.recover(self.store, self.generated), [])

    def test_call_and_guide_must_use_the_same_output_folder(self):
        first = Path(self.run_guide(self.make_plan())[0]["request"])
        custom = self.tmp / "custom"
        with mock.patch.object(G, "store_root", return_value=self.store):
            G.main(["call", "--request", str(first), "--session", "s1", "--generated", str(custom)])
        for folder in (custom, self.generated):
            (folder / "s1").mkdir(parents=True)
            self.picture(folder / "s1", "exec-a.png", 3, 100)
        with self.assertRaisesRegex(SystemExit, "--generated"):
            G.recover(self.store, self.generated)
        self.assertFalse((first / "result.json").exists())
        self.assertEqual(G.recover(self.store, custom), ["b1-floor-001"])

    def test_same_session_excludes_previously_imported_content(self):
        first, second, _ = (Path(p["request"]) for p in self.run_guide(self.make_plan()))
        gen = self.generated / "s1"
        gen.mkdir(parents=True)
        G.call(self.store, first, "s1")
        saved = self.picture(gen, "exec-a.png", 1, 100)
        G.call(self.store, second, "s1")
        (gen / "copy.png").write_bytes(saved.read_bytes())
        self.picture(gen, "exec-b.png", 2, 100)
        self.assertEqual(G.recover(self.store, self.generated), ["b1-floor-001", "b1-wall-001"])
        self.assertEqual(G.recover(self.store, self.generated), [])

    def test_calls_keep_ledger_order_when_clock_moves_backwards(self):
        first, second, _ = (Path(p["request"]) for p in self.run_guide(self.make_plan()))
        for request, stamp in [(first, 200), (second, 100)]:
            with mock.patch.object(G.time, "time", return_value=stamp):
                G.call(self.store, request, "s1")
        gen = self.generated / "s1"
        gen.mkdir(parents=True)
        self.picture(gen, "exec-b.png", 2, 99)
        self.assertEqual(G.recover(self.store, self.generated), ["b1-wall-001"])
        self.assertFalse((first / "result.json").exists())

    def test_output_folder_can_change_only_after_pending_call_is_resolved(self):
        first, second, _ = (Path(p["request"]) for p in self.run_guide(self.make_plan()))
        G.call(self.store, first, "s1")
        custom = self.tmp / "custom"
        with self.assertRaisesRegex(SystemExit, "--generated"):
            G.call(self.store, second, "s2", custom)
        gen = self.generated / "s1"
        gen.mkdir(parents=True)
        self.picture(gen, "exec-a.png", 1, 99)
        self.assertEqual(G.recover(self.store, self.generated), ["b1-floor-001"])
        G.call(self.store, second, "s2", custom)
        self.assertEqual(G.recover(self.store, custom), [])

    def test_legacy_call_uses_inclusive_start_and_exclusive_end(self):
        first, second, _ = (Path(p["request"]) for p in self.run_guide(self.make_plan()))
        gen = self.generated / "s1"
        gen.mkdir(parents=True)
        for request, stamp in [(first, 100), (second, 200)]:
            req = json.loads((request / "request.json").read_text())
            G.log(self.store, event="call", request=req["key"], sheet=req["sheet"], session="s1", t=stamp)
        self.picture(gen, "before.png", 1, 99)
        for stamp in (100, 200):
            self.picture(gen, f"{stamp}.png", stamp, stamp)
        G.recover(self.store, self.generated)
        for request, stamp in [(first, 100), (second, 200)]:
            result = json.loads((request / "result.json").read_text())
            self.assertEqual(Path(result["source"]).name, f"{stamp}.png")

    def test_saved_not_imported_is_recovered_on_resume(self):
        plan = self.make_plan()
        first, second, third = (Path(p["request"]) for p in self.run_guide(plan))
        gen = self.tmp / "gen" / "s1"                                        # the caller's own output folder
        gen.mkdir(parents=True)
        with mock.patch.object(G.time, "time", return_value=100):
            G.call(self.store, first, "s1")
        self.picture(gen, "exec-a.png", 5, 99.999)  # Windows can stamp a new PNG just before the call
        self.assertEqual([Path(p["request"]) for p in self.run_guide(plan)], [second, third])   # resume imports it
        self.assertEqual(json.loads((first / "result.json").read_text())["session"], "s1")
        with self.assertRaisesRegex(SystemExit, "already has a result"):
            G.call(self.store, first, "s1")                                  # and it is never called again
        with mock.patch.object(G.time, "time", return_value=200):
            G.call(self.store, second, "s1")
        foreign = self.tmp / "gen" / "other-session"
        foreign.mkdir()
        Image.new("RGB", (1536, 1024), (6, 6, 6)).save(foreign / "exec-x.png")   # a lone picture of another session
        self.assertEqual([Path(p["request"]) for p in self.run_guide(plan)], [second, third])
        self.assertFalse((second / "result.json").exists())                 # the foreign picture was not filed
        for n in (7, 8):
            self.picture(gen, f"exec-{n}.png", n, 201)
        with self.assertRaisesRegex(SystemExit, "2 unimported pictures"):
            self.run_guide(plan)                                             # two candidates: a person picks

    def test_recover_never_touches_another_batch(self):
        plan = self.make_plan()
        first, second, _ = (Path(p["request"]) for p in self.run_guide(plan))
        gen = self.tmp / "gen" / "jungle-session"
        gen.mkdir(parents=True)
        with mock.patch.object(G.time, "time", return_value=100):
            G.call(self.store, first, "jungle-session")
        self.picture(gen, "exec-a.png", 5, 99.999)
        self.picture(gen, "exec-b.png", 6, 101)
        self.assertEqual(G.recover(self.store, self.tmp / "gen", "p", "act1"), [])
        self.assertFalse((first / "result.json").exists())
        with self.assertRaisesRegex(SystemExit, "2 unimported pictures"):
            G.recover(self.store, self.tmp / "gen", "p", "b1")               # its own batch still recovers

    def test_tile_key_ignores_place_and_hidden_rgb(self):
        a = tile(5, 8, 4, True)
        b = a.copy()
        b[a[..., 3] == 0, :3] = 77
        self.assertEqual(G.tile_sha(a), G.tile_sha(b))
        b[0, 4, 0] ^= 1
        self.assertNotEqual(G.tile_sha(a), G.tile_sha(b))
        import pd2_art_register
        self.assertEqual(G.tile_sha(a), pd2_art_register.tile_sha(a), "plans and manifest rows share one tile key (#2924)")

    def test_batches_take_only_what_earlier_ones_left(self):
        tiles = [{"tile": "a", "kind": "floor", "name": "x", "maps": "m1,m2"}, {"tile": "b", "kind": "prop", "name": "y", "maps": "m2"}]
        spec = {"name": "p", "batches": [{"name": "one", "maps": ["m1"], "prompt": {"prefix": "", "floor": "F"}},
                                         {"name": "two", "maps": ["m2"], "prompt": {"prefix": "", "floor": "F", "wall": "W"}}]}
        p = G.plan(spec, tiles)
        self.assertEqual([[s["tiles"] for s in b["sheets"]] for b in p["batches"]], [[["a"]], [["b"]]])
        spec["batches"][1]["prompt"].pop("wall")
        with self.assertRaisesRegex(SystemExit, "no wall prompt"):
            G.plan(spec, tiles)


if __name__ == "__main__":
    unittest.main()
