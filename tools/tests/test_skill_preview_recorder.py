"""The offline half of tools/skill_preview_recorder: scene records, fingerprints and the list command."""
import contextlib
import copy
import io
import json
import sys
import tempfile
import unittest
from pathlib import Path

ROOT = Path(__file__).resolve().parents[2]
RECORDER = ROOT / "tools" / "skill_preview_recorder"
sys.path.insert(0, str(RECORDER))
import preview_catalog as catalog  # noqa: E402
import preview_sprite as sprite  # noqa: E402

FIRE_BALL, FROZEN_ORB, BLIZZARD = "47", "64", "59"


class Recorder(unittest.TestCase):
    @classmethod
    def setUpClass(cls):
        cls.tables = catalog.Tables()

    def scene(self, skill_id):
        return catalog.load_scene(catalog.scene_path(skill_id))

    def fingerprint(self, tables, skill_id="47", scene=None):
        scene = scene or self.scene(skill_id)
        caster = json.loads((RECORDER / scene["caster"]).read_text(encoding="utf-8"))
        return catalog.fingerprint(tables, scene, caster)

    def test_each_pilot_scene_names_its_skill_and_kills_every_monster(self):
        for skill_id, name in ((FIRE_BALL, "Fire Ball"), (FROZEN_ORB, "Frozen Orb"), (BLIZZARD, "Blizzard")):
            scene = self.scene(skill_id)
            self.assertEqual(self.tables.skill(scene["skill"])["*Id"], skill_id)
            self.assertEqual(scene["skill"], name)
            self.assertEqual(scene["kills"], len(scene["monsters"]))

    def test_fire_ball_is_one_cast_on_three_zombies(self):
        scene = self.scene(FIRE_BALL)
        self.assertEqual((len(scene["monsters"]), scene["cast"]["times"], scene["kills"]), (3, 1, 3))

    def test_writer_refuses_a_wrong_size_or_twin(self):
        def header(width, height, frames):
            return sprite.HEADER.pack(b"SpA1", 61, width, width * frames, height, 0, frames, 0, 0, 0, 4)

        sprite.check(header(400, 224, 22), header(200, 112, 22))
        for clip, twin in ((header(400, 200, 22), header(200, 112, 22)),
                           (header(400, 224, 22), header(400, 224, 22)),
                           (header(400, 224, 22), header(200, 112, 21))):
            with self.assertRaises(ValueError):
                sprite.check(clip, twin)

    def test_every_recorded_clip_passes_the_writers_check(self):
        for skill_id in (FIRE_BALL, FROZEN_ORB, BLIZZARD):
            clip = ROOT / catalog.CLIPS / f"{skill_id}.sprite"
            sprite.check(clip.read_bytes(), clip.with_name(f"{skill_id}.lowend.sprite").read_bytes())

    def test_missiles_follow_sub_missiles(self):
        found = self.tables.missiles_of(self.tables.skill("Frozen Orb"))
        self.assertLessEqual({"frozenorb", "frozenorbbolt", "frozenorbnova"}, set(found))

    def test_fingerprint_changes_with_skill_missile_and_scene(self):
        before = self.fingerprint(self.tables)
        skill = copy.deepcopy(self.tables)
        skill.skill("Fire Ball")["EMin"] += "1"
        missile = copy.deepcopy(self.tables)
        missile.missiles["fireball"]["Vel"] += "1"
        scene = self.scene(FIRE_BALL)
        scene["clip"]["start"] += 0.1
        other = copy.deepcopy(self.tables)
        other.skill("Blizzard")["EMin"] += "1"
        self.assertNotEqual(self.fingerprint(skill), before)
        self.assertNotEqual(self.fingerprint(missile), before)
        self.assertNotEqual(self.fingerprint(self.tables, scene=scene), before)
        self.assertEqual(self.fingerprint(other), before)

    def test_report_names_missing_and_stale_clips(self):
        with tempfile.TemporaryDirectory() as folder:
            root, scenes = Path(folder), Path(folder) / "scenes"
            clips = root / catalog.CLIPS
            clips.mkdir(parents=True)
            scenes.mkdir()
            for skill_id in (FIRE_BALL, FROZEN_ORB):
                for name in (f"{skill_id}.sprite", f"{skill_id}.lowend.sprite"):
                    (clips / name).write_bytes(b"clip")
                (scenes / f"{skill_id}.json").write_text(json.dumps(self.scene(skill_id)), encoding="utf-8")
                current = catalog.scene_fingerprint(self.tables, scenes / f"{skill_id}.json")
                (scenes / f"{skill_id}.fingerprint").write_text(current + "\n", encoding="ascii")
            changed = copy.deepcopy(self.tables)
            changed.skill("Frozen Orb")["mana"] += "1"
            missing, stale = catalog.report(changed, root, scenes)
        names = {row["skill"] for row in missing}
        self.assertIn("Blizzard", names)
        self.assertNotIn("Fire Ball", names)
        self.assertNotIn("Fire Mastery", names)  # passive: an icon and text, no clip
        self.assertEqual(len(missing), sum(row["passive"] != "1" for row in self.tables.tree) - 2)
        self.assertEqual([row["skill"] for row in stale], ["Frozen Orb"])

    def test_list_warns_and_never_fails(self):
        import importlib.util

        spec = importlib.util.spec_from_file_location("skill_preview_main", RECORDER / "__main__.py")
        main = importlib.util.module_from_spec(spec)
        spec.loader.exec_module(main)
        output = io.StringIO()
        with contextlib.redirect_stdout(output):
            self.assertEqual(main.main(["list"]), 0)
        self.assertIn("tree skills:", output.getvalue())


if __name__ == "__main__":
    unittest.main()
