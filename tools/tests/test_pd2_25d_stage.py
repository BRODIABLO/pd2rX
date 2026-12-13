"""pd2_25d_stage (#2321) on synthetic inputs: missing inputs fail clearly, and the LOD check keeps unrelated models."""
import argparse
import json
import os
import struct
import sys
import tempfile
import unittest
from pathlib import Path

sys.path.insert(0, str(Path(__file__).resolve().parent.parent))
import pd2_25d_stage as S  # noqa: E402
from stage_fixtures import LOCAL_INPUTS, diablo_map_args, output_hashes  # noqa: E402


def table(models):
    """A model_lod_desc.bin: models = [(key, bound, [[mesh tag, ...] per LOD])], sorted by key."""
    n1 = len(models)
    n2 = sum(len(m[2]) for m in models)
    n3 = sum(len(lod) for m in models for lod in m[2])
    a1, a2 = 24, 24 + n1 * 44
    a3 = a2 + n2 * 12
    head = struct.pack("<6i", n1, a1 - 4, n2, a2 - 12, n3, a3 - 20)
    e1, e2, e3 = bytearray(), bytearray(), bytearray()
    for i, (key, b, lods) in enumerate(models):
        at = a1 + i * 44
        first_lod = a2 + len(e2)
        e1 += struct.pack("<I6fB3xIII", key, -b, -b, -b, b, b, b, (1 << len(lods)) - 1 << 1, len(lods),
                          first_lod - (at + 36), 32)
        for lod in lods:
            p = a2 + len(e2)
            e2 += struct.pack("<B3xII", 0, len(lod), a3 + len(e3) - (p + 8))
            for tag in lod:
                e3 += struct.pack("<6fIHH", -1, -1, -1, 1, 1, tag, 1, 1, 0x20)
    return head + bytes(e1 + e2 + e3)


class LodCheckTests(unittest.TestCase):
    BASE = [(10, 1.0, [[1], [2]]), (20, 2.0, [[3]])]

    def test_an_added_model_keeps_the_others(self):
        merged = table(self.BASE[:1] + [(15, 5.0, [[9]])] + self.BASE[1:])
        self.assertEqual(S.lost_entries(table(self.BASE), merged), [])

    def test_a_changed_or_dropped_model_is_reported(self):
        self.assertEqual(S.lost_entries(table(self.BASE), table([(10, 1.0, [[1], [7]]), (20, 2.0, [[3]])])),
                         ["0000000a"])
        self.assertEqual(S.lost_entries(table(self.BASE), table(self.BASE[:1])), ["00000014"])
        self.assertEqual(S.lost_entries(table(self.BASE), table(self.BASE[:1]), {20}), [])

    @unittest.skipUnless(os.environ.get("PD2R_MXL"), "trusted-tier: set PD2R_MXL to an MXL2012-D2R checkout")
    def test_mxl_merge_keeps_the_others(self):
        sys.path.insert(0, str(Path(os.environ["PD2R_MXL"]) / "tools"))
        import model_lod_desc
        donor, new = "data/hd/a/donor.model", "data/hd/b/new.model"
        fnv = model_lod_desc.fnv
        base = table(sorted([(fnv(donor), 1.0, [[1]]), (fnv("data/hd/c/other.model"), 2.0, [[2], [3]])]))
        merged = model_lod_desc.add(base, {new: donor}, {new: ((0, 0, 0), (4, 4, 4))})
        self.assertEqual(S.lost_entries(base, merged, {fnv(new)}), [])
        self.assertIn(fnv(new), S.lod_entries(merged))


@unittest.skipUnless(all(os.environ.get(k) for k in LOCAL_INPUTS), "trusted-tier: set " + ", ".join(LOCAL_INPUTS) + " to the local inputs")
class DeterministicBuildTests(unittest.TestCase):
    """PD2R_S14: pd2-data/s14-alliance with extract/pd2maps (MXL mpq_extract.py); PD2R_D2R_EXTRACT: D2R 93847 extract."""

    def test_two_clean_builds_match(self):
        with tempfile.TemporaryDirectory() as tmp:
            runs = []
            for n in (1, 2):
                out = Path(tmp) / f"out{n}"
                self.assertEqual(S.main(diablo_map_args(out)), 0)
                manifest = json.loads((out / "manifest.json").read_bytes())
                files = output_hashes(out)
                self.assertEqual({k: v for k, v in files.items() if k.startswith("data/")}, manifest["outputs"])
                self.assertEqual(set(files) - set(manifest["outputs"]), {"manifest.json", S.LOD_ADD})
                # The installer replays the stage's LOD sidecar when it combines multiple map builds.
                entries, _ = json.loads((out / S.LOD_ADD).read_bytes())
                self.assertTrue(entries)
                runs.append(files)
            self.assertEqual(runs[0], runs[1])
            self.assertEqual(manifest["audit"]["base_entries_kept"] + manifest["audit"]["models"],
                             manifest["audit"]["lod_entries"])


class InputTests(unittest.TestCase):
    def args(self, root, **kw):
        a = dict(mxl=root / "mxl", ds1=root / "m.ds1", dt1=["act4/fort/plaza.dt1=" + str(root / "p.dt1")],
                 palette=root / "pal.dat", act=4, excel=root / "excel", d2r=root / "d2r", lod_base=root / "lod.bin",
                 name="pd2r25d/x.ds1")
        a.update(kw)
        return argparse.Namespace(**a)

    def layout(self, root):
        files = ["mxl/tools/sprite_scene.py", "mxl/tools/ds1_remap.py", "m.ds1", "p.dt1", "pal.dat", "lod.bin",
                 "d2r/filelist.txt", "d2r/data/hd/model_lod_desc.bin", "d2r/data/global/excel/objpreset.txt",
                 *[f"excel/{t}" for t in ("Levels.txt", "LvlPrest.txt", "LvlTypes.txt", "MonStats.txt", "MonPreset.txt",
                                          "objects.txt", "LvlMaze.txt")],
                 *[f"d2r/{d}_lod{n}.model" for d in (S.DONOR, S.FOG_DONOR) for n in range(5)], f"d2r/{S.FOG_DCC}"]
        for f in files:
            (root / f).parent.mkdir(parents=True, exist_ok=True)
            (root / f).write_bytes(b"x")
        (root / "d2r/data/global/palette/act4").mkdir(parents=True)
        (root / "d2r/data/global/palette/act4/pal.dat").write_bytes(b"x")

    def test_complete_inputs_pass_and_are_hashed(self):
        with tempfile.TemporaryDirectory() as tmp:
            root = Path(tmp)
            self.layout(root)
            roles = S.check_inputs(self.args(root))
            self.assertIn("dt1:act4/fort/plaza.dt1", roles)
            self.assertEqual(roles["ds1"], S.sha(root / "m.ds1"))

    def test_each_staged_table_is_hashed(self):
        for rel in ("excel/MonPreset.txt", "d2r/data/global/excel/objpreset.txt"):   # the mod's and D2R's preset tables
            with self.subTest(rel), tempfile.TemporaryDirectory() as tmp:
                root = Path(tmp)
                self.layout(root)
                before = S.check_inputs(self.args(root))
                (root / rel).write_bytes(b"changed")
                self.assertNotEqual(S.check_inputs(self.args(root)), before)

    def test_each_missing_input_is_named(self):
        cases = [("d2r/filelist.txt", "filelist.txt"), (f"d2r/{S.DONOR}_lod3.model", "_lod3"), ("p.dt1", "--dt1"),
                 ("lod.bin", "--lod-base"), ("excel/LvlPrest.txt", "lvlprest.txt"), ("mxl/tools/sprite_scene.py", "--mxl")]
        for rel, word in cases:
            with self.subTest(rel), tempfile.TemporaryDirectory() as tmp:
                root = Path(tmp)
                self.layout(root)
                (root / rel).unlink()
                with self.assertRaisesRegex(SystemExit, word.replace(".", r"\.")):
                    S.check_inputs(self.args(root))

    def test_a_wrong_palette_or_a_casc_name_is_refused(self):
        with tempfile.TemporaryDirectory() as tmp:
            root = Path(tmp)
            self.layout(root)
            (root / "pal.dat").write_bytes(b"y")
            with self.assertRaisesRegex(SystemExit, "palette"):
                S.check_inputs(self.args(root))
            (root / "pal.dat").write_bytes(b"x")
            (root / "d2r/filelist.txt").write_text("data:data/global/tiles/pd2r25d/x.ds1\n")
            with self.assertRaisesRegex(SystemExit, "CASC"):
                S.check_inputs(self.args(root))
            with self.assertRaisesRegex(SystemExit, "REL=FILE"):
                S.check_inputs(self.args(root, name="other.ds1", dt1=["nofile"]))


class RevisionTests(unittest.TestCase):
    """#2623: the manifest's MXL commit is MXL's, never that of a repository its copy sits in."""

    def git(self, repo, *args):
        import subprocess
        return subprocess.run(["git", "-C", str(repo), *args], check=True, capture_output=True, text=True).stdout.strip()

    def test_a_copy_inside_another_repository_names_its_own_commit_or_none(self):
        with tempfile.TemporaryDirectory() as tmp:
            outer = Path(tmp) / "outer"
            (outer / "copy/tools").mkdir(parents=True)
            self.git(outer, "init", "-q")
            self.git(outer, "-c", "user.name=t", "-c", "user.email=t@t", "commit", "-q", "--allow-empty", "-m", "x")
            copy = outer / "copy"
            self.assertEqual(S.mxl_rev(copy), "unknown")   # the enclosing repository's HEAD is not MXL's
            (copy / S.REV_FILE).write_text("a" * 40)
            self.assertEqual(S.mxl_rev(copy), "a" * 40)
            self.assertEqual(S.mxl_rev(outer), self.git(outer, "rev-parse", "HEAD"))   # a checkout of its own

    def test_the_downloaded_zip_names_its_commit(self):
        with tempfile.TemporaryDirectory() as tmp:
            rev = "71a840313da4530f2bc4bf92b6513706fcf2364d"
            (Path(tmp) / ".done").write_text(f"https://codeload.github.com/Nugwa628/mxl2012-d2r/zip/{rev}")
            self.assertEqual(S.mxl_rev(tmp), rev)


class HiddenTileTests(unittest.TestCase):
    def test_hidden_cells_are_not_drawn(self):
        cells = [0x00a00001, 0x80a00001, 0x80000005, 0x00000005, 0x80000000 | 0x01207001, 0x00107001, 0x80000000, 0]

        class Ds1:  # stands in for MXL ds1_remap.Ds1: 2x1 cells, 1 wall layer (+ orientation), 1 floor, shadow, 8 header bytes
            width, height, walls, floors, layers_at = 2, 1, 1, 1, 8

            def __init__(self, data):
                self.data = data

            def cells(self, i):
                return struct.unpack_from("<2I", self.data, 8 + i * 8)

        data, n = S.drawn_only(b"HEADER!!" + struct.pack("<8I", *cells) + b"tail", Ds1)
        self.assertEqual(n, 2)  # the wall and the floor; the orientation and shadow layers keep their high bit
        self.assertEqual(data, b"HEADER!!" + struct.pack("<8I", 0x00a00001, 0, 0x80000005, 5, 0, 0x00107001,
                                                         0x80000000, 0) + b"tail")

        # #2941: D2Common hides a floor of style 30, sequence byte 0 or 1 (Horazon's Memory's void); not a wall, not 30/2
        cells = [0x01e00101, 0, 0, 0, 0x01e00101, 0x01e00201, 0, 0]
        data, n = S.drawn_only(b"HEADER!!" + struct.pack("<8I", *cells) + b"tail", Ds1)
        self.assertEqual(n, 1)
        self.assertEqual(data, b"HEADER!!" + struct.pack("<8I", 0x01e00101, 0, 0, 0, 0, 0x01e00201, 0, 0) + b"tail")
        self.assertTrue(S.hidden_floor(0x01e00001))
        self.assertFalse(S.hidden_floor(0x01e04101))   # the engine reads the whole byte: 0x41 is not 1

    def test_a_floor_atlas_over_the_4x_limits_is_cut_into_atlases_that_fit(self):
        # #3082: Poisoned Well's 8-bit keys make MXL pick 4096 x 4096 (16384 wide at 4x); a map that fits is untouched
        import types
        import numpy as np

        def pack(sizes, width, pad):   # MXL walls_sprite.pack
            x = y = shelf = 0
            places = {}
            for k in sorted(sizes, key=lambda k: (-sizes[k][1], -sizes[k][0], k)):
                w, h = sizes[k][0] + 2 * pad, sizes[k][1] + 2 * pad
                if x + w > width:
                    x, y, shelf = 0, y + shelf, 0
                places[k] = (x + pad, y + pad)
                x, shelf = x + w, max(shelf, h)
            return places, y + shelf

        ws = types.SimpleNamespace(PAD=4, pack=pack, bleed=lambda a: a,
                                   rect_of=lambda px: (min(p[0] for p in px), min(p[1] for p in px),
                                                       max(p[0] for p in px) + 1, max(p[1] for p in px) + 1))
        pal = np.zeros((256, 4), np.uint8)
        pal[:, 0] = np.arange(256)
        pixels = {(0, 1, i, 0): [(0, 0, 1 + i % 200), (159, 78, 1 + i % 200)] for i in range(700)}
        fits = (np.zeros((4096, 2048, 4), np.uint8), {}, {})
        ss = types.SimpleNamespace(ws=ws, MIN_SIDE=64, make_atlas=lambda px, p: fits)
        self.assertIs(S.floor_atlases(ss, pixels, pal)[0], fits)
        ss.make_atlas = lambda px, p: (np.zeros((4096, 4096, 4), np.uint8), {}, {})
        atlases = S.floor_atlases(ss, pixels, pal)
        self.assertEqual(len(atlases), 2)
        seen = set()
        for rgba, places, rects in atlases:
            self.assertEqual(rgba.shape[1], S.FLOOR_FIT[0])
            self.assertLessEqual(rgba.shape[0], S.FLOOR_FIT[1])
            for k, (x, y) in places.items():
                self.assertEqual(rgba[y, x, 0], pixels[k][0][2])   # each picture lands at its place
                self.assertEqual(rgba[y + 78, x + 159, 0], pixels[k][1][2])
            self.assertEqual(set(places), set(rects))
            seen |= set(places)
        self.assertEqual(seen, set(pixels))

    def test_cell_key_reads_the_whole_sequence_byte(self):
        # #3082: Poisoned Well's bridge 0/59/200 is not 0/59/8 (sequence & 63, a sparse plank-gap tile); bits 16-19 and
        # 26-31 are not part of the key
        self.assertEqual(S.cell_key(0x03b0c801), (59, 200))
        self.assertEqual(S.cell_key(0x83bfc801 | 0x7c000000), (59, 200))
        self.assertEqual(S.cell_key(0x00a00305), (10, 3))


class KeySpecularTests(unittest.TestCase):
    """#2342: the black ground and dark art reflected the stock key light (specularContribution 1.0) as a grey sheet."""

    def test_the_biome_gets_a_day_light_without_key_specular(self):
        def light(name, spec):
            return {"type": "Entity", "name": name, "components": [
                {"type": "DirectionalLightDefinitionComponent", "power": 25.0, "specularContribution": spec}]}
        with tempfile.TemporaryDirectory() as tmp:
            out, d2r = Path(tmp) / "out/data", Path(tmp) / "d2r"
            stock = [f"data/hd/env/vis/act4_fort_{t}.json" for t in ("day", "night")]
            vis = {"name": "act4_fort_day", "entities": [light("global_key_light", 1.0), light("player_key_light", 1.0)]}
            (d2r / "data/hd/env/vis").mkdir(parents=True)
            (d2r / stock[0]).write_text(json.dumps(vis), encoding="utf-8")
            biome = {"name": "pd2r25d_x", "dependencies": {"json": [{"path": p} for p in stock]},
                     "visualDataFilenames": [{"visualDataFilename": p} for p in stock]}
            (out / "hd/env/biome").mkdir(parents=True)
            (out / "hd/env/biome/pd2r25d_x.json").write_text(json.dumps(biome), encoding="utf-8")
            scene = Path(tmp) / "scene.json"
            scene.write_text(json.dumps({"biomeFilename": "data/hd/env/biome/pd2r25d_x.json"}), encoding="utf-8")
            rel = S.no_key_specular(out, d2r, scene)
            self.assertEqual(rel, "data/hd/env/vis/pd2r25d_x.json")
            got = json.loads((out / "hd/env/vis/pd2r25d_x.json").read_text("utf-8"))
            spec = {e["name"]: e["components"][0]["specularContribution"] for e in got["entities"]}
            self.assertEqual(spec, {"global_key_light": 0.0, "player_key_light": 1.0})
            b = json.loads((out / "hd/env/biome/pd2r25d_x.json").read_text("utf-8"))
            self.assertEqual({v["visualDataFilename"] for v in b["visualDataFilenames"]}, {rel})
            self.assertEqual(b["dependencies"]["json"], [{"path": rel}])


class LowerLiftTests(unittest.TestCase):
    """#2952: one slope for every lower wall, so of two cells' overlapping pixels the later row's is nearer the camera."""

    def test_the_later_row_is_higher_and_every_lift_between_ground_and_floor(self):
        for row, want in ((-80, S.LOWER_TOP), (0, S.LOWER_TOP), (S.LOWER_SPAN, S.LOWER_BOTTOM), (2000, S.LOWER_BOTTOM)):
            self.assertAlmostEqual(S.lower_lift(row), want)
        self.assertTrue(0 < S.LOWER_BOTTOM < S.LOWER_TOP < 0.04)   # black ground, floor art (MXL FLOOR_LIFT)
        for row in range(0, S.LOWER_SPAN - 40, 40):   # the same screen pixel: the earlier cell's 40 px per row lower
            self.assertGreater(S.lower_lift(row), S.lower_lift(row + 40))


class StackFlatTests(unittest.TestCase):
    """#2364: two wall layers' lower walls in one cell z-fight, so they are separated and verify's zfight finds none.
    #2952: the earlier ones sink (the last stays at the lift every other cell's lower wall has); a later roof is lifted."""

    @staticmethod
    def piece(name, model, x, z, y=0.0):
        return {"name": name, "components": [{"type": "TransformDefinitionComponent", "position": {"x": x, "y": y, "z": z}},
                                             {"type": "ModelDefinitionComponent", "filename": model}]}

    def test_a_zfight_pair_is_stacked_and_a_clean_scene_is_left_alone(self):
        import pd2_25d_light as L
        lower = "data/hd/env/model/pd2r25d/wallsprite/t/x-a2/lower_%d_0_1.model"
        wall = "data/hd/env/model/pd2r25d/wallsprite/t/x-a2/wall_1_0_1.model"
        roof = "data/hd/env/model/pd2r25d/wallsprite/t/x-a2/roof_15_0_1.model"
        doc = {"entities": [self.piece("mxt_17_8_0", lower % 17, 170.0, 80.0), self.piece("mxt_17_8_1", lower % 16, 170.0, 80.0),
                            self.piece("mxt_1_1_0", wall, 10.0, 10.0), self.piece("mxt_1_1_1", wall, 10.0, 10.0),
                            self.piece("mxt_2_2_0", lower % 16, 20.0, 20.0), self.piece("mxt_17_8_2", lower % 19, 170.0, 80.0),
                            self.piece("mxt_3_3_0", roof, 30.0, 30.0), self.piece("mxt_3_3_1", roof, 30.0, 30.0)]}
        def classes(d):
            return {c["filename"].lower(): L.model_class(c["filename"].lower()) for e in d["entities"]
                    for c in e["components"] if c.get("filename")}
        self.assertEqual(L.zfight(doc["entities"], classes(doc)),
                         [("mxt_17_8_0", "mxt_17_8_1"), ("mxt_17_8_0", "mxt_17_8_2"), ("mxt_3_3_0", "mxt_3_3_1")])
        with tempfile.TemporaryDirectory() as tmp:
            scene = Path(tmp) / "scene.json"
            scene.write_text(json.dumps(doc), encoding="utf-8")
            self.assertEqual(S.stack_flat(scene), 3)
            got = json.loads(scene.read_text("utf-8"))
            self.assertEqual(L.zfight(got["entities"], classes(got)), [])
            ys = [e["components"][0]["position"]["y"] for e in got["entities"]]
            sunk = [round(-n * S.LOWER_BOTTOM / 3, 6) for n in (2, 1)]   # a stack of 3: earlier layers 2/3 and 1/3 down
            self.assertEqual(ys, sunk + [0.0, 0.0, 0.0, 0.0, 0.0, S.LAYER_GAP])
            for e, before in zip(got["entities"], doc["entities"]):   # along the view line: x and z move sqrt(1.5) per y
                a, b = e["components"][0]["position"], before["components"][0]["position"]
                for axis in ("x", "z"):
                    self.assertAlmostEqual(a[axis] - b[axis], S.VIEW_XZ_PER_Y * (a["y"] - b["y"]), places=5)
            self.assertGreater(S.LOWER_BOTTOM + min(ys), 0)   # still over the black ground
            clean = json.dumps({"entities": doc["entities"][2:5]})
            scene.write_text(clean, encoding="utf-8")
            self.assertEqual(S.stack_flat(scene), 0)
            self.assertEqual(scene.read_text("utf-8"), clean)   # untouched, byte for byte


    def test_neighbouring_roofs_and_lower_walls_leave_one_plane(self):
        """#3081: roofs of edge neighbours and lower walls side by side on a diagonal tied in depth (striped wedges)."""
        roof = "data/hd/env/model/pd2r25d/wallsprite/t/x-a1/roof_15_0_1.model"
        lower = "data/hd/env/model/pd2r25d/wallsprite/t/x-a1/lower_17_0_1.model"
        cells = [(4, 4), (5, 4), (4, 5), (3, 5)]
        doc = {"entities": [self.piece("mxt_%d_%d_0" % c, roof, 10.0 * c[0], 10.0 * c[1]) for c in cells]
               + [self.piece("mxt_%d_%d_1" % c, lower, 10.0 * c[0], 10.0 * c[1]) for c in cells]}
        with tempfile.TemporaryDirectory() as tmp:
            scene = Path(tmp) / "scene.json"
            scene.write_text(json.dumps(doc), encoding="utf-8")
            S.stack_flat(scene)
            got = json.loads(scene.read_text("utf-8"))["entities"]
        y = {e["name"]: e["components"][0]["position"]["y"] for e in got}
        for a, b in (((4, 4), (5, 4)), ((4, 4), (4, 5))):   # roofs: edge neighbours
            self.assertNotEqual(y["mxt_%d_%d_0" % a], y["mxt_%d_%d_0" % b])
        self.assertNotEqual(y["mxt_4_4_1"], y["mxt_3_5_1"])   # lower walls: one diagonal, side by side
        self.assertLess(S.LOWER_TIE, S.lower_lift(0) - S.lower_lift(40))   # a later row still covers an earlier one
        for e in got:   # every piece keeps its screen point: 8 (x - z) across, 4 (x + z) - 9.8 y down
            p = e["components"][0]["position"]
            _, cx, cy, _n = e["name"].split("_")
            self.assertAlmostEqual(8 * (p["x"] - p["z"]), 80 * (int(cx) - int(cy)), places=4)
            self.assertAlmostEqual(4 * (p["x"] + p["z"]) - 8 * S.VIEW_XZ_PER_Y * p["y"], 40 * (int(cx) + int(cy)), places=4)


class ViewLayeredChunkTests(unittest.TestCase):
    """#3081: a layer-2 floor lies over layer 1 along the view line, on the same screen pixels (straight up it slid off)."""

    def test_layer_two_keeps_its_screen_point_and_lies_nearer(self):
        import types
        quad = [((0.0, 0.04, 0.0), (0, 1, 0), (1, 0, 0, 1), (0.0, 0.0)), ((10.0, 0.04, 0.0), (0, 1, 0), (1, 0, 0, 1), (1.0, 0.0))]
        ws = types.SimpleNamespace(TILE=10.0, floor_mesh=lambda rect, uv: (quad, [(0, 1, 1)]))
        mesh = S.view_layered_chunk(types.SimpleNamespace(ws=ws))
        verts, tris = mesh([(1, 2, 0, "a"), (1, 2, 1, "a")], {"a": None}, {"a": None})
        self.assertEqual(tris, [(0, 1, 1), (2, 3, 3)])
        for (p0, *_), (p1, *_) in zip(verts[:2], verts[2:]):
            self.assertAlmostEqual(8 * (p1[0] - p1[2]), 8 * (p0[0] - p0[2]))
            self.assertAlmostEqual(4 * (p1[0] + p1[2]) - 8 * S.VIEW_XZ_PER_Y * p1[1], 4 * (p0[0] + p0[2]) - 8 * S.VIEW_XZ_PER_Y * p0[1])
            self.assertGreater(p1[1], p0[1])


class ShipDt1Tests(unittest.TestCase):
    def test_only_mod_prefixed_tile_files_are_shipped(self):
        with tempfile.TemporaryDirectory() as tmp:
            src = Path(tmp) / "src.dt1"
            src.write_bytes(b"dt1")
            out = Path(tmp) / "data"
            got = S.ship_dt1([f"act2/palace/palace.dt1={src}", f"PD2R25D/PD2assets/DjinnFloor.dt1={src}"], out)
            self.assertEqual(got, ["pd2r25d/pd2assets/djinnfloor.dt1"])
            self.assertEqual((out / "global/tiles/pd2r25d/pd2assets/djinnfloor.dt1").read_bytes(), b"dt1")
            self.assertFalse((out / "global/tiles/act2").exists())


class LevelColumnsTests(unittest.TestCase):
    def test_an_act_v_test_row_draws_no_edges(self):
        """PD2 194 Imperial Boss Map (Act V, DrawEdges 1) crashed the warp at D2R+0x21D111 (#2350)."""
        imperial = {"Id": "194", "Act": "4", "DrawEdges": "1", "Pal": "4"}
        self.assertEqual(S.level_columns(imperial, ["Pal", "DrawEdges"]), {"Pal": "4", "DrawEdges": "0"})
        desert = {"Id": "194", "Act": "1", "DrawEdges": "1"}   # acts 1-3 have an edge tile: kept
        self.assertEqual(S.level_columns(desert, ["DrawEdges"]), {"DrawEdges": "1"})


class FogWashTests(unittest.TestCase):
    """#3079: classic's additive Fog objects as a white blended layer over the floor art."""

    def test_the_fog_presets_of_the_map_act_only(self):
        text = "Index\tAct\tObjectClass\n23\t4\tFog\n23\t3\tTorch\n107\t3\tfog\n5\t5\tFog\n"
        self.assertEqual(S.fog_ids(text, 4), {23})
        self.assertEqual(S.fog_ids(text, 3), {107})

    def test_the_layer_gives_classic_additive_light_over_any_floor(self):
        import numpy as np
        floor = np.array([0.0, 100.0, 200.0, 250.0, 255.0])
        fog = np.array([30.0, 30.0, 30.0, 30.0, 30.0])
        a = S.fog_alpha(fog, floor)
        np.testing.assert_allclose(floor + a * (255 - floor), np.minimum(255, floor + fog), atol=1e-4)
        self.assertTrue(((a >= 0) & (a <= 1)).all())

    def test_the_sprite_is_soft_to_its_grown_box(self):
        import numpy as np
        pal = np.zeros((256, 3))
        pal[7] = 40
        frames = (-10, -5, 20, 10, [(-10, -5, 20, 10, bytes([7]) * 200)])   # one frame, a hard 20 x 10 box of 40
        dx0, dy0, spr = S.fog_sprite(frames, pal)
        r = 3 * S.FOG_BLUR
        self.assertEqual((dx0, dy0, spr.shape), (-10 - r, -5 - r, (1, 10 + 2 * r, 20 + 2 * r)))   # one frame
        self.assertAlmostEqual(float(spr.sum()), 40 * 200, delta=1)    # the same light, spread
        self.assertLess(float(max(spr[0, 0].max(), spr[0, :, 0].max())), 0.5)
        self.assertLess(float(np.abs(np.diff(spr[0], axis=1)).max()), 20)   # was a step of 40

    def test_each_object_shows_one_whole_frame_neighbours_differ(self):
        phases = {S.fog_frame(u, v, 39) for u in range(5) for v in range(5)}
        self.assertGreater(len(phases), 15)   # 25 places in 39 frames: ~18 expected
        self.assertTrue(all(0 <= f < 39 for f in phases))

    @unittest.skipUnless(os.environ.get("PD2R_MXL") and os.environ.get("PD2R_D2R_EXTRACT"),
                         "trusted-tier: set PD2R_MXL and PD2R_D2R_EXTRACT")
    def test_the_wash_donor_draws_its_full_alpha(self):
        sys.path.insert(0, str(Path(os.environ["PD2R_MXL"]) / "tools"))
        import d2r_model as dm
        blob = (Path(os.environ["PD2R_D2R_EXTRACT"]) / (S.FOG_DONOR + "_lod0.model")).read_bytes()
        def values(b):
            out, todo, seen = [], list(dm.parse_tree(dm.Gr2File.read(b))["Materials"]), set()
            while todo:
                o = todo.pop()
                if id(o) in seen:
                    continue
                seen.add(id(o))
                if isinstance(o, dm.Variant):
                    todo.append(o.obj)
                elif isinstance(o, dm.Obj):
                    out += [o.f["AlphaIntensity"]] if "AlphaIntensity" in o.f else []
                    todo += o.f.values()
                elif isinstance(o, list):
                    todo += o
            return out
        self.assertAlmostEqual(values(blob)[0], 0.8, places=5)          # D2R's stock decal strength
        self.assertEqual(values(S.fog_donor(blob)), [S.FOG_INTENSITY])

    def test_the_floor_level_is_the_median_without_the_white_void(self):
        import numpy as np
        hist = np.zeros(256)
        hist[100], hist[180], hist[200], hist[255] = 10, 30, 10, 500   # void tiles (white) outnumber the floor
        self.assertEqual(S.fog_floor(hist), 180)
        self.assertEqual(S.fog_floor(np.eye(256)[255] * 9), 0)          # only white: as over black

    def test_a_chunk_without_fog_over_it_gets_no_layer(self):
        import numpy as np
        sprite = (-10, -5, np.full((1, 10, 20), 50.0, np.float32))
        self.assertIsNone(S.fog_chunk(0, 0, 2, [], sprite, 0, texels=8))
        self.assertIsNone(S.fog_chunk(5, 5, 2, [(5, 5)], sprite, 0, texels=8))   # cell (1, 1): chunk (0, 0) only

    def test_the_layer_sits_under_its_object_and_fades_from_it(self):
        import numpy as np
        sprite = (-40, -20, np.full((1, 40, 80), 60.0, np.float32))
        a = S.fog_chunk(0, 0, 2, [(5, 5)], sprite, 0, texels=9)   # sub-tile (5, 5): the corner of cells (0, 0)-(1, 1)
        self.assertIsNotNone(a)
        self.assertEqual(a.shape, (9, 9))
        self.assertEqual(int(a[4, 4]), 60)                       # the texel at that corner, as over a black floor
        self.assertEqual(int(a[0, 8]), 0)                        # the far corner of the chunk: no sprite reaches it
        self.assertEqual(int(S.fog_chunk(0, 0, 2, [(5, 5)], sprite, 195, texels=9)[4, 4]), 255)   # 60 over 195: white

    def test_neighbour_chunks_meet_with_no_edge(self):
        import numpy as np
        yy, xx = np.mgrid[0:81, 0:161]
        spr = np.maximum(0, 40 - np.hypot((xx - 80) / 2, yy - 40)).astype(np.float32)   # soft, like the Fog sprite
        objs = [(10, 3), (9, 6), (11, 9)]                       # on the edge X = 2 between chunks (0, 0) and (1, 0)
        a, b = (S.fog_chunk(c, 0, 2, objs, (-80, -40, spr[None]), 150, texels=33) for c in (0, 1))
        self.assertGreater(int(a[:, -1].max()), 50)
        np.testing.assert_array_equal(a[:, -1], b[:, 0])         # the shared edge, texel for texel
        self.assertLess(int(np.abs(np.diff(a.astype(int), axis=1)).max()), 40)   # no step inside either

    def test_the_quad_covers_the_chunk_over_the_floor_art(self):
        ws = argparse.Namespace(TILE=10.0, wound=lambda verts, n, base, faces: faces)
        verts, tris = S.fog_mesh(ws, 16, texels=4)
        self.assertEqual(sorted((v[0][0], v[0][2]) for v in verts), [(0, 0), (0, 160), (160, 0), (160, 160)])
        uv = {(v[0][0], v[0][2]): v[3] for v in verts}
        self.assertEqual((uv[(0, 0)], uv[(160, 160)]), ((0.125, 0.125), (0.875, 0.875)))   # the edge texels' centres
        self.assertTrue(all(v[0][1] == S.FOG_LIFT for v in verts))
        self.assertEqual(len(tris), 2)

if __name__ == "__main__":
    unittest.main()
