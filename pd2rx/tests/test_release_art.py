"""pd2rx/tools/release_art.py: PD2R's map art fits the maps or nothing is laid (BRODIABLO/Diablo#844)."""
import hashlib
import json
from pathlib import Path
import sys
import tempfile
import unittest
from unittest import mock

ROOT = Path(__file__).resolve().parents[2]
sys.path[:0] = [str(ROOT / "pd2rx/tools"), str(ROOT / "tools")]
import pd2_table  # noqa: E402

sys.path.insert(0, str(pd2_table.toolkit(ROOT)))
from assetkit.formats import model_lod_desc  # noqa: E402
import model_lod_records  # noqa: E402
import release_art as art  # noqa: E402

LIQUIDS = {"lava": ("lava1",)}
EMPTY = b"".join(n.to_bytes(4, "little") for n in (0, 20, 0, 12, 0, 4))


def entry(size: float) -> dict:
    box = ((0.0, 0.0, 0.0), (size, size, size))
    return {"bounds": box, "model_type": 32, "lods": [{"flipbook": 0, "meshes": [{"bounds": box}]}]}


def put(root: Path, rel: str, body: bytes) -> None:
    (root / rel).parent.mkdir(parents=True, exist_ok=True)
    (root / rel).write_bytes(body)


MAP = "data/hd/env/model/pd2r25d/wall.model"
FLOW = "data/hd/env/model/pd2r_lava/lava1/flow.model"
OWN = "data/hd/character/enemy/ours.model"


class ReleaseArt(unittest.TestCase):
    def setUp(self):
        tmp = tempfile.TemporaryDirectory()
        self.addCleanup(tmp.cleanup)
        self.root = Path(tmp.name)
        self.art, self.data = self.root / "art", self.root / "data"
        for side in (self.art, self.data):
            put(side, f"{art.PRESETS}/crypt1.json", b"{}\n")
            put(side, f"{art.PRESETS}/lava1.json", b"painted\n")
            put(side, "hd/env/biome/pd2r25d_crypt1.json", b"{}\n")
            put(side, "global/tiles/pd2r25d/crypt1.ds1", b"layout")
            put(side, "hd/env/vis/pd2r25d_crypt1.json", b"{}\n")
        put(self.art, f"{art.PRESETS}/lava1.json", b"moving\n")
        for path in (MAP, FLOW):
            put(self.art, path[5:-6] + "_lod0.model", b"G" * 200)
        put(self.art, "hd/env/texture/pd2r25d/wall.texture", b"T")
        put(self.art, "hd/env/texture/pd2r_lava/flow.texture", b"T")
        self.table(self.art, {MAP: entry(1.0), FLOW: entry(2.0)})
        self.table(self.data, {MAP: entry(1.0), OWN: entry(3.0)})
        self.painted = art.painted_digest(self.data, ["lava1"])
        self.tiles = art.tiles_digest(self.data)

    def table(self, side: Path, models: dict) -> None:
        put(side, art.LOD_DESC, model_lod_desc.add_own(EMPTY, models))

    def check(self):
        art.check(self.art, self.data, LIQUIDS, self.painted, self.tiles)

    def refused(self, why: str):
        with self.assertRaisesRegex(art.ArtError, why):
            self.check()

    def test_matching_art_passes_whatever_the_line_endings(self):
        put(self.data, f"{art.PRESETS}/crypt1.json", b"{}\r\n")
        self.check()

    def test_a_changed_painted_map_is_refused(self):
        put(self.data, f"{art.PRESETS}/crypt1.json", b"{1}\n")
        self.refused("crypt1.json")

    def test_a_changed_layout_or_tile_is_refused(self):
        for rel in ("global/tiles/pd2r25d/crypt1.ds1", "global/tiles/PD2assets/new.dt1"):
            with self.subTest(rel):
                put(self.data, rel, b"changed")
                self.refused("DS1 or DT1")

    def test_a_runner_keeps_the_art_outside_its_checkout(self):
        with mock.patch.dict("os.environ", {"PD2R_CACHE": "", "RUNNER_TOOL_CACHE": "R:/tools"}):
            self.assertEqual(art.default_cache(), Path("R:/tools/pd2rx-release-art"))

    def test_an_archive_without_a_liquids_models_is_refused(self):
        put(self.data, f"{art.PRESETS}/lava1.json", b"painted\n")
        with self.assertRaisesRegex(art.ArtError, "has no pd2r_blood models"):
            art.check(self.art, self.data, {**LIQUIDS, "blood": ()}, self.painted, self.tiles)

    def test_a_new_map_is_refused(self):
        put(self.data, f"{art.PRESETS}/crypt2.json", b"{}\n")
        self.refused("only one side has .'crypt2.json'")

    def test_a_changed_painted_preset_of_a_liquid_map_is_refused(self):
        put(self.data, f"{art.PRESETS}/lava1.json", b"repainted\n")
        self.refused("painted presets of the liquid maps")

    def test_an_archive_without_the_moving_liquid_is_refused(self):
        put(self.art, f"{art.PRESETS}/lava1.json", b"painted\n")
        self.refused("still painted in it: .'hd/env/preset/pd2r25d/lava1.json'")

    def test_a_map_model_the_table_resolves_otherwise_is_refused(self):
        self.table(self.data, {MAP: entry(9.0)})
        self.refused("resolves 1 of 1 map models")

    def test_images_replace_what_was_there_and_leave_the_cache_whole(self):
        put(self.data, "hd/env/texture/pd2r25d/stale.texture", b"old")
        art.lay_images(self.art, self.data)
        self.assertEqual([p.name for p in (self.data / "hd/env/texture/pd2r25d").iterdir()], ["wall.texture"])
        self.assertTrue((self.art / "hd/env/texture/pd2r25d/wall.texture").is_file())
        records = json.loads((self.data / model_lod_records.RECORDS).read_text("utf-8"))["models"]
        self.assertEqual([r["path"] for r in records], [MAP])

    def test_liquids_join_the_mods_own_table_and_records(self):
        art.lay_images(self.art, self.data)
        art.lay_liquids(self.art, self.data, LIQUIDS)
        table = (self.data / art.LOD_DESC).read_bytes()
        for path, size in ((MAP, 1.0), (FLOW, 2.0), (OWN, 3.0)):
            self.assertEqual(model_lod_desc.records(table, path)["bounds"][1], (size,) * 3, path)
        self.assertEqual((self.data / art.PRESETS / "lava1.json").read_bytes(), b"moving\n")
        records = json.loads((self.data / model_lod_records.RECORDS).read_text("utf-8"))["models"]
        self.assertEqual([r["path"] for r in records], [MAP, FLOW])

    def test_an_archive_with_another_hash_is_refused_and_removed(self):
        cache = self.root / "cache"
        with self.assertRaisesRegex(art.ArtError, "not the pinned"):
            art.art_tree(cache, fetch=lambda url, out: out.write_bytes(b"other"), unpack=self.fail)
        self.assertEqual(list(cache.iterdir()), [])

    def test_the_archive_is_downloaded_and_extracted_once(self):
        calls = []

        def fetch(url, out):
            calls.append(url)
            out.write_bytes(b"archive")

        with mock.patch.object(art, "SHA256", hashlib.sha256(b"archive").hexdigest()):
            for _ in range(2):
                tree = art.art_tree(self.root / "cache", fetch, lambda archive, out: put(out, f"{art.INNER}/x", b"x"))
        self.assertEqual((tree / "x").read_bytes(), b"x")
        self.assertEqual(calls, [art.URL])


class Workflow(unittest.TestCase):
    def test_the_release_takes_both_halves_of_the_art_around_the_build(self):
        text = (ROOT / ".github/workflows/release.yml").read_text("utf-8")
        steps = [text.index(s) for s in ("release_art.py images", "-m modkit build", "map_objects.py out/data",
                                         "release_art.py liquids", "release\\stage.py")]
        self.assertEqual(steps, sorted(steps))
        for built_here in ("pd2_25d_install.py", "native_lava_maps.py"):
            self.assertNotIn(built_here, text)


if __name__ == "__main__":
    unittest.main()
