"""Keep the shared HD character-select scene intact across PD2R menu updates."""

import json
import unittest
from pathlib import Path

DATA = Path(__file__).resolve().parents[2] / "files/data"
MENU = DATA / "global/ui/layouts/mainmenupanelhd.json"
PRESET = DATA / "hd/env/preset/ui/frontendact2.json"


class Moonrise(unittest.TestCase):
    @classmethod
    def setUpClass(cls):
        cls.widgets = json.loads(MENU.read_bytes())["children"]
        cls.scene = json.loads(PRESET.read_bytes())

    def test_all_act_events_use_the_same_camera_and_stance(self):
        for kind, suffix in (("Camera3DWidget", "Camera"), ("PlayerMoverWidget", "Player")):
            widgets = [w for w in self.widgets if w["type"] == kind]
            self.assertCountEqual([w["name"] for w in widgets], [f"Act{i}{suffix}" for i in range(1, 6)])
            profiles = {w["name"]: w["fields"] for w in widgets}
            first = {k: v for k, v in profiles[f"Act1{suffix}"].items()
                     if k not in ("activateOnMessage", "activateOnOpened")}
            for act in range(1, 6):
                with self.subTest(act=act, kind=kind):
                    fields = profiles[f"Act{act}{suffix}"].copy()
                    self.assertEqual(fields.pop("activateOnMessage"), f"CharacterSelect:SelectAct:Act{act}")
                    self.assertEqual(fields.pop("activateOnOpened", False), act == 1 and suffix == "Camera")
                    self.assertEqual(fields, first)

            if suffix == "Camera":
                self.assertEqual(first["position"], [50, 4, 483])
                self.assertEqual((first["yawDegrees"], first["pitchDegrees"], first["fovDegrees"]), (-90, -1, 42))
                self.assertEqual(first["visDataPath"], "data/hd/env/vis/ui_frontend_act5_vignette.json")
                self.assertTrue((DATA.parent / first["visDataPath"]).is_file())
            else:
                self.assertEqual((first["position"], first["yawDegrees"]), ([36, 0.5, 483], 75))

    def test_shared_preset_loads_the_chapel_and_depth_tested_windows(self):
        for name, kind, group, filename in (
            ("px_chapel", "ModelDefinitionComponent", "models", "data/hd/env/model/ui/ui_skybox/px_chapel.model"),
            ("WindowEmission", "VfxDefinitionComponent", "particles", "data/hd/vfx/particles/px_moonrise/glass.particles"),
        ):
            with self.subTest(entity=name):
                entities = [e for e in self.scene["entities"] if e["name"] == name]
                self.assertEqual(len(entities), 1)
                components = entities[0]["components"]
                self.assertEqual([c["filename"] for c in components if c["type"] == kind], [filename])
                self.assertTrue(any(d["path"] == filename for d in self.scene["dependencies"][group]), filename)
                self.assertTrue((DATA.parent / filename.replace(".model", "_lod0.model")).is_file())

        for texture in ("glass", "unit"):
            path = f"data/hd/vfx/textures/px_moonrise/{texture}.texture"
            self.assertTrue(any(d["path"] == path for d in self.scene["dependencies"]["textures"]), path)
            self.assertTrue((DATA.parent / path).is_file())

    def test_texture_headers_declare_their_real_mip_count(self):
        # D2R sizes the GPU texture from header byte 7 and reads one mip-table entry per level.
        # A byte larger than the table made the menu upload a mip past glass.texture's data
        # (access violation in UploadTextureSubresourceInBands on return to character select).
        for path in (DATA / "hd").rglob("*.texture"):
            if not path.stem.startswith("px_") and path.parent.name != "px_moonrise":
                continue
            with self.subTest(texture=path.name):
                data = path.read_bytes()
                levels = int.from_bytes(data[28:32], "little")
                self.assertEqual(data[7], levels)
                width, height = (int.from_bytes(data[i:i + 4], "little") for i in (8, 12))
                self.assertEqual(levels, max(width, height).bit_length())
                for level in range(levels):
                    size = int.from_bytes(data[36 + 8 * level:40 + 8 * level], "little")
                    start = 40 + 8 * level + int.from_bytes(data[40 + 8 * level:44 + 8 * level], "little")
                    self.assertLessEqual(start + size, len(data))

    def test_rear_windows_are_never_drawn_over_the_character(self):
        strips = [w["fields"]["filename"] for w in self.widgets
                  if w.get("fields", {}).get("filename", "").startswith("px_cathedral/")]
        self.assertCountEqual(strips, ["px_cathedral/" + s for s in ("veil", "veil", "bell", "threshold", "west")])
        for name in set(strips):
            for ext in (".sprite", ".lowend.sprite"):
                self.assertTrue((DATA / "hd/global/ui" / (name + ext)).is_file())
