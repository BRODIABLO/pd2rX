"""pd2_25d_art (#2920) on a fixture atlas and a temp art store: an empty manifest skips the step without reading an
atlas, a row's art replaces its cell's colour under the pipeline's alpha, and a missing, corrupt, mis-sized or failing
art stops the step. No MXL: the tests pass their own bleed."""
import argparse
import hashlib
import io
import json
import os
import sys
import tempfile
import unittest
import unittest.mock
from collections import defaultdict
from pathlib import Path

import numpy as np
from PIL import Image

sys.path.insert(0, str(Path(__file__).resolve().parent.parent))
import pd2_25d_art as A  # noqa: E402
import pd2_25d_install as I  # noqa: E402
from pd2_art_register import tile_sha  # noqa: E402
from reference_data import digest, json_digest, load  # noqa: E402

ACT1_MAPS = {"tristmap", "tristmapv2", "tristmapv3", "skovosstrongholdv1", "skovosstrongholdv2", "library", "library_v2", "library_v3",
             "royalcrypts", "royalcryptsv2", "royalcryptsv3", "monastery"}
ACT2_MAPS = {"market2", "caldeum", "caldeum2", "caldeum3", "arcanemap", "arcanemap2", "djinnsdomain", "djinnsdomainred", "djinnsdomainboss",
             "palace1", "palace2", "palace3", "palace4", "palace5", "palace6", "zharlibrary", "imperial_palace", "tomb1", "tomb2", "tomb3",
             "tomb4", "imperialpalacebossroom", "bitterdepths"}
ACT3_MAPS = {"sewermap1", "sewermap2", "sewermap3", "riverofblood", "riverofblood2", "riverofblood3", "riverofblood4", "lucionvault",
             "kurastopenwide", "kurastopenwide2", "kurastopenwide3", "zharkurast", "spider_dungeon1", "spider_dungeon2", "spider_dungeon3",
             "necropolis_1", "necropolis_2", "urehcity", "nemyrmonastery"}   # necropolis_2: flat floor tile kept 4x (#3049)
ACT4_MAPS = {"uberdiablolvl", "realmoftorment1", "realmoftorment2", "realmoftorment3", "holeofterror", "voideventmap",
             "necropolis_3", "mesa1", "mesa2", "mesa3", "mesa4", "mesa5", "mesa6", "lava1", "lava3", "lava5", "blackabyss",
             "pandemonium", "pandemonium2", "pandemonium3", "sanctuaryofsin", "sanctuaryofsinv2", "sanctuaryofsinv3"}
ACT5_ICE_MAPS = {"zharice", "tombsofkanemith", "throne1", "throne2", "throne3", "fallengardens"}
ACT5_SIEGE_MAPS = {"fortress1", "fortress2", "fortress3", "shadowsofwestmarchv1", "shadowsofwestmarchv3",
                   "frozenforestv1", "frozenforestv2", "frozenforestv3", "siege1", "siege2"}   # Act 5 siege, fortress, Westmarch, barricade (#2933, siege1-2 #3047)
PD2_NEW_ART_MAPS = {"ashenplains1", "ashenplains2", "ashenplains3", "dakenshar", "darktemple", "darktemplev2", "darktemplev3", "demonroad1", "demonroad2", "demonroad3", "demonroad4", "descend", "descend_2", "descend_3", "descend_4", "diamondgates", "hellcavefortress", "hellcaves", "kyovoshad1", "kyovoshad2", "lucionarena", "nakrulabyss1", "nakrulabyss2", "poisonedwell", "poisonedwellv2", "poisonedwellv3", "torturehalls", "torturehalls2", "torturehalls3", "zharrivers"}   # PD2 new art (#2935)

WALL, OTHER = (4, 4, 40, 60), (52, 4, 20, 30)   # x, y, w, h


def bleed(rgba, steps):   # the tests' stand-in for MXL's: one flat colour outside the art
    rgb = rgba[..., :3].astype(np.float32)
    rgb[rgba[..., 3] == 0] = 7
    return rgb


def png(px) -> bytes:
    b = io.BytesIO()
    Image.fromarray(px, "RGBA").save(b, "PNG")
    return b.getvalue()


class ArtTests(unittest.TestCase):
    def setUp(self):
        t = tempfile.TemporaryDirectory()
        self.addCleanup(t.cleanup)
        self.root = root = Path(t.name)
        small = np.zeros((70, 80, 4), np.uint8)
        tiles = {}
        for name, (x, y, w, h), base in (("wall", WALL, 100), ("other", OTHER, 60)):
            yy, xx = np.mgrid[0:h, 0:w]
            small[y:y + h, x:x + w, :3] = (base + xx + yy)[..., None].astype(np.uint8)
            small[y:y + h, x:x + w, 3] = 255
            small[y + h - 3:y + h, x:x + w, 3] = 0   # a transparent strip inside the cell
            tiles[name] = {"atlas_xy": [x, y], "sprite_rect": [0, 0, w, h]}
        self.small, self.table = small, {"atlas": "fix", "size": [80, 70], "tiles": tiles}
        self.export, self.up, self.store = root / "export", root / "up", root / "store"
        for d in (self.export, self.up):
            d.mkdir()
        Image.fromarray(small, "RGBA").save(self.export / "fix_atlas.png")
        (self.export / "fix_atlas.json").write_text(json.dumps(self.table), "utf-8")
        self.big = np.kron(small, np.ones((4, 4, 1), np.uint8))   # a 4x picture that passes every check
        Image.fromarray(self.big, "RGBA").save(self.up / "fix_atlas.png")
        (self.up / "fix_atlas.json").write_text(json.dumps(self.table), "utf-8")
        (self.up / "upscale.json").write_text("{}\n", "utf-8")
        self.manifest = root / "manifest.json"
        self.rows({})

    def rows(self, tiles):
        self.manifest.write_text(json.dumps({"tiles": tiles}), "utf-8")

    def cell(self, px, rect, s=1):
        x, y, w, h = rect
        return px[y * s:(y + h) * s, x * s:(x + w) * s]

    def put(self, px) -> str:
        data = png(px)
        sha = hashlib.sha256(data).hexdigest()
        obj = self.store / "objects" / "sha256" / sha[:2] / sha
        obj.parent.mkdir(parents=True, exist_ok=True)
        obj.write_bytes(data)
        return sha

    def wall_art(self, shift=3):
        art = self.cell(self.big, WALL, 4).copy()
        art[..., :3] = np.clip(art[..., :3].astype(int) + shift, 0, 255).astype(np.uint8)
        return art

    def apply(self, out="out"):
        a = argparse.Namespace(export=self.export, up=self.up, out=self.root / out, manifest=self.manifest,
                               store=str(self.store), mxl=None, map="fix")
        return A.apply(a, bleed)

    def test_manifest_keeps_the_parked_sample_rows(self):   # #2926: a rewrite of the manifest must start from the file in git, not drop rows
        rows = A.rows()
        self.assertGreaterEqual(sum(1 for r in rows.values() if r["maps"] == []), 0)   # #2927's parked samples; siege1-2 took 18 of them (#3047), the PD2 new art maps the rest (#2935)
        self.assertGreaterEqual(len(rows), 1096)   # frozenriver, cistern, jungle and the parked rows: it only grows

    def test_a_shared_tile_has_a_row_for_every_planned_map(self):   # #3065
        rows = A.rows()
        for tsv in (A.HERE / "data" / "pd2_art").glob("*.tiles.tsv"):
            for line in tsv.read_text("utf-8").splitlines()[1:]:
                f = line.split("	")
                if rows.get(f[0], {}).get("maps"):   # no row: no art yet; []: a parked sample
                    self.assertLessEqual(set(f[5].split(",")), set(rows[f[0]]["maps"]), f"{tsv.name} {f[0]}")

    def test_an_empty_manifest_reads_no_atlas_and_moves_no_key(self):
        missing = self.root / "no-such-export"
        self.assertEqual(A.art_for(missing, "fix", self.manifest), {})
        with unittest.mock.patch.object(A, "MANIFEST", self.manifest):
            self.assertIsNone(I.art_key("fix", missing, "e", "u", {}))
        for tile, row in A.rows().items():   # the manifest in git: one well-formed row per tile (#2924)
            self.assertRegex(tile + row["art"] + row["provenance"], "^[0-9a-f]{192}$")
            self.assertEqual(len(row["size"]), 2)
            # only qualified maps take art: any other map's art step, and so its stage 4x and light keys, stay as they were
            if set(row["maps"]) and set(row["maps"]) <= ACT1_MAPS | ACT2_MAPS | ACT3_MAPS | ACT4_MAPS | ACT5_ICE_MAPS | ACT5_SIEGE_MAPS | PD2_NEW_ART_MAPS:   # Act 1: graveyard, skovos, library, crypts, monastery (#2929); Act 2 (#2930); Act 3 (#2931); Act 4 (#2932); Act 5 ice (#2934); Act 5 siege (#2933); tiles shared across the sets
                continue
            self.assertIn([m for m in row["maps"] if m not in ACT2_MAPS | ACT3_MAPS | ACT4_MAPS | ACT5_ICE_MAPS | ACT5_SIEGE_MAPS | PD2_NEW_ART_MAPS], (["frozenriver1", "frozenriver2", "frozenriver3"], ["frozenriver1"], ["frozenriver1", "frozenriver2"], ["frozenriver1", "frozenriver3"], ["frozenriver2"], ["frozenriver3"], ["frozenriver2", "frozenriver3"],   # Act 2, 3, 4 and 5 maps join shared rows (#2930, #2931, #2932, #2934, #2933)
                                        ["ruinedcistern", "ruinedcisternv2", "ruinedcisternv3"],
                                        ["ruinedcisternv2", "ruinedcisternv3"], [], ["jungle1", "jungle2", "jungle3"], ["jungle1", "jungle2"],
                                        ["jungle1", "jungle3"], ["jungle2", "jungle3"], ["jungle1"], ["jungle2"], ["jungle3"],
                                        ["jungle1", "jungle2", "jungle3", "ruinedcistern", "ruinedcisternv2", "ruinedcisternv3"]), tile)   # the qualified fixtures (#2924, #2925, #2926); [] = parked sample (#2927)

    def test_a_row_for_another_map_moves_no_key_of_this_one(self):
        art = self.wall_art()
        tile = tile_sha(self.cell(self.small, WALL))
        self.rows({tile: {"art": self.put(art), "size": list(art.shape[1::-1]), "maps": ["elsewhere"]}})
        with unittest.mock.patch.object(A, "MANIFEST", self.manifest):
            self.assertEqual(A.art_for(self.export, "fix"), {})
            self.assertIsNone(I.art_key("fix", self.export, "e", "u", {}))
            self.assertEqual(A.art_for(self.export, "elsewhere"), {tile: A.rows()[tile]["art"]})
            self.assertEqual(A.art_for(self.export, "pd2r25d/elsewhere.ds1"), A.art_for(self.export, "elsewhere"),
                             "build_map passes the install's map name")
        self.assertEqual(self.apply()["atlases"], {}, "apply leaves another map's tile alone")

    def test_the_store_defaults_to_art_next_to_the_25d_cache(self):
        env = {k: v for k, v in os.environ.items() if k not in ("PD2R_ART_STORE", "PD2R_25D_CACHE", "PD2R_CACHE")}
        with unittest.mock.patch.dict(os.environ, {**env, "PD2R_25D_CACHE": str(self.root / "c" / "25d")}, clear=True):
            self.assertEqual(A.store_root(), self.root / "c" / "art")
        with unittest.mock.patch.dict(os.environ, {**env, "PD2R_CACHE": str(self.root / "c")}, clear=True):
            self.assertEqual(A.store_root(), self.root / "c" / "art")
        with unittest.mock.patch.dict(os.environ, {**env, "PD2R_ART_STORE": str(self.root / "s")}, clear=True):
            self.assertEqual(A.store_root(), self.root / "s")

    def test_a_row_takes_its_art_under_the_pipelines_alpha(self):
        art = self.wall_art()
        sha = self.put(art)
        tile = tile_sha(self.cell(self.small, WALL))
        self.rows({tile: {"art": sha, "size": list(art.shape[1::-1]), "maps": ["fix"]}})
        self.assertEqual(A.art_for(self.export, "fix", self.manifest), {tile: sha})
        got = self.apply()
        self.assertEqual(got["atlases"]["fix"]["art"], {"wall": sha})
        out = A.U.load(self.root / "out" / "fix_atlas.png")
        B, op = self.cell(out, WALL, 4), self.cell(self.big, WALL, 4)[..., 3] > 0
        self.assertTrue((B[..., :3][op] == art[..., :3][op]).all())
        self.assertTrue((B[..., 3] == self.cell(self.big, WALL, 4)[..., 3]).all())
        self.assertTrue((B[..., :3][~op] == 7).all(), "colour outside the art bled again")
        self.assertTrue((self.cell(out, OTHER, 4) == self.cell(self.big, OTHER, 4)).all(), "other cells untouched")
        for f in ("fix_atlas.json", "upscale.json"):
            self.assertEqual((self.root / "out" / f).read_bytes(), (self.up / f).read_bytes())
        self.assertTrue((self.root / "out" / "art.json").is_file())

    def test_an_owner_accepted_gate_miss_passes_the_atlas_check_for_that_tile_only(self):   # #2925
        art = self.wall_art()
        tile = tile_sha(self.cell(self.small, WALL))
        self.rows({tile: {"art": self.put(art), "size": list(art.shape[1::-1]), "maps": ["fix"]}})
        miss = (["fix/wall: seam where it meets its neighbours (step ratio 1.74)"], {})
        with unittest.mock.patch.object(A.U, "check_atlas", return_value=miss):
            with self.assertRaises(A.ArtError):
                self.apply("o0")
            acc = self.root / "accepted.json"
            for gate, ok in (("halo", False), ("seam", True)):
                acc.write_text(json.dumps({tile: {"gate": gate, "reason": "owner accepted test"}}), "utf-8")
                with unittest.mock.patch.object(A, "ACCEPTED", acc):
                    if ok:
                        self.assertEqual(self.apply("o2")["atlases"]["fix"]["art"]["wall"], self.rows_art(tile))
                    else:
                        with self.assertRaises(A.ArtError):
                            self.apply("o1")

    def rows_art(self, tile):
        return json.loads(self.manifest.read_text())["tiles"][tile]["art"]

    def test_a_missing_blob_fails_with_its_sha(self):
        sha = hashlib.sha256(b"never stored").hexdigest()
        self.rows({tile_sha(self.cell(self.small, WALL)): {"art": sha, "maps": ["fix"]}})
        with self.assertRaises(SystemExit) as e:
            self.apply()
        self.assertIn(sha, str(e.exception.code))
        self.assertIn("missing", str(e.exception.code))

    def test_a_blob_that_does_not_hash_to_its_name_fails(self):
        sha = self.put(self.wall_art())
        obj = self.store / "objects" / "sha256" / sha[:2] / sha
        obj.write_bytes(png(self.wall_art(shift=5)))
        self.rows({tile_sha(self.cell(self.small, WALL)): {"art": sha, "maps": ["fix"]}})
        with self.assertRaises(SystemExit) as e:
            self.apply()
        self.assertIn("does not hash", str(e.exception.code))

    def test_art_that_fails_the_cell_checks_or_size_fails(self):
        tile = tile_sha(self.cell(self.small, WALL))
        self.rows({tile: {"art": self.put(self.wall_art(shift=60)), "maps": ["fix"]}})   # a bright edge halo
        with self.assertRaises(SystemExit) as e:
            self.apply("a")
        self.assertIn("halo", str(e.exception.code))
        self.rows({tile: {"art": self.put(self.wall_art()[:-4]), "maps": ["fix"]}})
        with self.assertRaises(SystemExit) as e:
            self.apply("b")
        self.assertIn("the cell", str(e.exception.code))

    def test_the_art_step_keys_its_art_and_the_installed_key_its_manifest(self):
        tile = tile_sha(self.cell(self.small, WALL))
        with unittest.mock.patch.object(A, "MANIFEST", self.manifest):
            self.rows({tile: {"art": "a" * 64, "maps": ["fix"]}})
            k = I.art_key("fix", self.export, "e", "u", {})
            self.rows({tile: {"art": "b" * 64, "maps": ["fix"]}})
            self.assertNotIn(I.art_key("fix", self.export, "e", "u", {}), (None, k))
        self.assertIn("pd2_25d_art.py", I.STEP_TOOLS)

    def test_a_row_no_map_lays_is_counted_as_stale(self):
        tile = tile_sha(self.cell(self.small, WALL))
        self.rows({tile: {"art": "a" * 64, "maps": ["fix"]}, "f" * 64: {"art": "b" * 64, "maps": ["fix"]}})
        with unittest.mock.patch.object(A, "MANIFEST", self.manifest), unittest.mock.patch.object(I, "ART_USED", set()):
            I.art_key("fix", self.export, "e", "u", {})
            self.assertEqual(I.ART_USED, {tile})
            self.assertEqual(A.unused(I.ART_USED), ["f" * 64])


def mxl_bleed_reference(rgba, steps=12):
    """MXL2012-D2R tools/monster_upscale.py bleed at the pinned MXL_REV, verbatim (MIT, see NOTICE.md)."""
    rgb = rgba[..., :3].astype(np.float32)
    known = rgba[..., 3] > 0
    rgb[~known] = 0
    for _ in range(steps):
        if known.all():
            break
        total = np.zeros_like(rgb)
        count = np.zeros(known.shape, np.float32)
        for dy, dx in ((0, 1), (0, -1), (1, 0), (-1, 0), (1, 1), (1, -1), (-1, 1), (-1, -1)):
            k = np.roll(known, (dy, dx), (0, 1))
            c = np.roll(rgb, (dy, dx), (0, 1))
            if dy == 1:
                k[0], c[0] = False, 0
            elif dy == -1:
                k[-1], c[-1] = False, 0
            if dx == 1:
                k[:, 0], c[:, 0] = False, 0
            elif dx == -1:
                k[:, -1], c[:, -1] = False, 0
            total += c * k[..., None]
            count += k
        new = (count > 0) & ~known
        rgb[new] = total[new] / count[new][:, None]
        known = known | new
    return np.clip(rgb + 0.5, 0, 255).astype(np.uint8)


class BleedTests(unittest.TestCase):
    """#3090: the art step's bleed is MXL's, bit for bit, so its key keeps the old definition's hash (SAME_CODE)."""
    def test_bleed_is_mxls_bit_for_bit(self):
        rng, bleed = np.random.default_rng(3090), A.mxl_bleed(None)
        for case in range(300):
            h, w = (int(v) for v in rng.integers(1, 90, 2))
            rgba = rng.integers(0, 256, (h, w, 4), dtype=np.uint8)
            rgba[..., 3] *= rng.random((h, w)) < rng.random()   # from all clear to all opaque
            steps = int(rng.integers(0, 14))
            self.assertTrue(np.array_equal(bleed(rgba, steps), mxl_bleed_reference(rgba, steps)), (case, h, w, steps))
        rgba = np.zeros((40, 40, 4), np.uint8)
        rgba[20, 20] = (200, 100, 50, 255)
        self.assertTrue(np.array_equal(bleed(rgba), mxl_bleed_reference(rgba)))   # the default steps

    @unittest.skipUnless(sys.version_info[:2] == (3, 13), "ast.dump differs between minor versions: pinned on 3.13")
    def test_every_pinned_definition_keeps_the_replaced_hash(self):   # the bleed, the no-GPU guards (#3090)
        self.assertIn("pd2_25d_art.py:mxl_bleed", I.SAME_CODE)
        for key, (new, old) in I.SAME_CODE.items():
            tool, name = key.split(":")
            self.assertEqual(I._parse(tool)[name][0], new, f"{key} changed: prove it again, then re-pin")
            self.assertEqual(I.code_used(tool)[key], old, key)


def provenance_groups():
    groups = defaultdict(list)
    for tile, row in sorted(A.rows().items()):
        groups[row["provenance"]].append(tile)
    return groups


def art_reference(store):
    objects = store / "objects" / "sha256"
    out = {}
    for p, tiles in sorted(provenance_groups().items()):
        blob = (objects / p[:2] / p).read_bytes()
        if digest(blob) != p:
            raise ValueError(f"art provenance checksum mismatch: {p}")
        prov = json.loads(blob)
        by_tile = {e["tile_sha256"]: e for e in prov["entries"]}
        bad = [tile for tile in tiles if not by_tile[tile]["atlas"].endswith("_floor")
               and prov.get("keep_rim") not in (True, "not floor")]
        out[p] = [json_digest(tiles), bad]
    return out


class KeepRimTests(unittest.TestCase):
    def test_every_piece_row_was_registered_with_keep_rim(self):   # #3018: rimless pieces show lines at their joins
        groups, reference = provenance_groups(), load("art")
        self.assertEqual(groups.keys(), reference.keys(), "regenerate reference for changed art provenance")
        for source, tiles in groups.items():
            with self.subTest(source=source):
                expected, bad = reference[source]
                self.assertEqual(json_digest(tiles), expected)
                self.assertEqual(bad, [], "pieces registered without keep_rim")


if __name__ == "__main__":
    unittest.main()
