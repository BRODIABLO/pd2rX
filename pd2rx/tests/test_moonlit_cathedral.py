"""Regression checks for the HD creation panel, its preloads and native dependencies."""
import hashlib
import json
from pathlib import Path
import re
import struct
import unittest

ROOT = Path(__file__).resolve().parents[2]
DATA = ROOT / "files/data"
INDEX = json.loads((ROOT / "pd2rx/art/moonlit-cathedral/index.json").read_bytes())
CLOCK = "pd2rx/companions/cathedral-flight.dll"


def digest(value):
    return hashlib.sha256(json.dumps(value, sort_keys=True).encode()).hexdigest()


def panel(action):
    text = (DATA / f"global/ui/layouts/character{action}panelhd.json").read_text("utf-8")
    text = re.sub(r"//[^\n]*", "", text)
    return json.loads(re.sub(r",\s*([}\]])", r"\1", text))["children"]


def model_records():
    # Offsets are relative to their own fields. Hash only resolved Cathedral records,
    # so unrelated character or monster updates can move the shared arrays.
    for path, expected in INDEX["models"].items():
        key = 0x811C9DC5
        for byte in path.lower().encode("ascii"):
            key = ((key ^ byte) * 0x1000193) & 0xffffffff
        yield key, path, expected


class MoonlitCathedral(unittest.TestCase):
    def test_creation_and_preload(self):
        create = panel("create")
        select = panel("select")
        for widgets, key in ((create, "create"), (select, "select")):
            self.assertEqual(digest(widgets[:294]), INDEX[key])
        names = [v["fields"]["filename"] for v in create[:294]]
        self.assertEqual(names, [v["fields"]["filename"] for v in select[:294]])
        self.assertEqual(create[294]["name"], "Camera")
        camera = create[294]["fields"]
        self.assertEqual(camera["frustumBoundsMin"], [935, -6, 0])
        self.assertEqual(camera["frustumBoundsMax"], [1100, 65, 160])
        self.assertEqual(camera["fovDegrees"], 47)
        self.assertEqual(create[-1]["name"], "MC5Reveal")
        self.assertFalse(create[-1]["fields"]["loop"])
        self.assertEqual(sum(w["type"] == "HDCharacterSelectorWidget" for w in create), 8)
        for name in names + [create[-1]["fields"]["filename"]]:
            for suffix in (".sprite", ".lowend.sprite"):
                self.assertIn("files/data/hd/global/ui/" + name + suffix, INDEX["files"])

    def test_native_registrations(self):
        data = (DATA / "hd/model_lod_desc.bin").read_bytes()
        count, = struct.unpack_from("<I", data)
        offsets = {struct.unpack_from("<I", data, pos)[0]: pos for pos in range(24, 24+44*count, 44)}
        self.assertEqual(len(offsets), count)
        self.assertEqual(list(offsets), sorted(offsets))
        self.assertEqual(len(INDEX["models"]), 71)
        for key, path, expected in model_records():
            pos = offsets[key]
            _, *bounds, mask, levels, rel, kind = struct.unpack_from("<I6fB3xIII", data, pos)
            self.assertEqual(levels, 1)
            lod = pos + 36 + rel
            flip, meshes, offset = struct.unpack_from("<B3xII", data, lod)
            self.assertEqual(meshes, 1)
            mesh = struct.unpack_from("<6fIHH", data, lod + 8 + offset)
            self.assertEqual(digest([bounds, mask, kind, [[flip, [mesh]]]]), expected, path)
        rows = json.loads((DATA / "hd/texture_desc_cache.json").read_bytes())
        wanted = INDEX["textures"]
        self.assertEqual(len(wanted), 54)
        matches = [r for r in rows if r["filename"].lower() in wanted]
        self.assertEqual(len(matches), len(wanted))
        self.assertEqual({r["filename"]: digest(r) for r in matches}, wanted)

    def test_strip_formats(self):
        # Fire and sky are BC3 (v61, whole 4-pixel blocks); the small light strips stay raw (v31).
        for name in INDEX["files"]:
            if "/mc12d6/" not in name:
                continue
            path = ROOT / name
            with path.open("rb") as stream:
                magic, version, width, total, height, _, frames, _, _, size, channels = struct.unpack(
                    "<4sHH8I", stream.read(40))
            light = path.name.startswith("light")
            self.assertEqual((magic, version, frames, channels), (b"SpA1", 31 if light else 61, 480, 4), name)
            self.assertIn(total // frames - width, (0, 1, 2), name)
            self.assertEqual(size, total * height * (4 if light else 1), name)
            self.assertEqual(path.stat().st_size, 40 + size, name)
            if not light:
                self.assertEqual((total % 4, height % 4), (0, 0), name)

    def test_companion_and_payload(self):
        mapping = json.loads((ROOT / "companions/manifest.json").read_bytes())["project_files"]
        self.assertEqual(mapping[CLOCK], "d2rloader/plugins/cathedral-flight.dll")
        self.assertEqual(len(INDEX["files"]), 723)
        for name, expected in INDEX["files"].items():
            with (ROOT / name).open("rb") as stream:
                h = hashlib.sha256()
                for block in iter(lambda: stream.read(1024 * 1024), b""):
                    h.update(block)
            self.assertEqual(h.hexdigest(), expected, name)


if __name__ == "__main__":
    unittest.main()

