"""The offline half of tools/skill_preview_recorder: scene records, fingerprints and the list command."""
import contextlib
import copy
import io
import json
import os
import subprocess
import sys
import tempfile
import time
import unittest
from pathlib import Path
from unittest import mock

ROOT = Path(__file__).resolve().parents[2]
RECORDER = ROOT / "tools" / "skill_preview_recorder"
sys.path.insert(0, str(RECORDER))
import preview_catalog as catalog  # noqa: E402
import preview_live as live  # noqa: E402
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

    def test_only_deaths_inside_the_clip_count(self):
        def line(second, unit):
            return (f"[2026-12-26 09:37:{second}] [INFO] [Plugin:test-harness] test-harness: event: seq=2 type=death "
                    f"unit=monster:{unit} unit_class=941 killer=player:1\n")

        begin = time.mktime((2026, 12, 26, 9, 37, 48, 0, 0, -1))
        log = line("47.900", 1) + line("48.100", 2) + line("49.900", 3) + line("50.100", 4) + line("49.000", 9)
        self.assertEqual(live.deaths(log, {1, 2, 3, 4}, begin, begin + 2.0), 2)

    def test_ref_is_refused_when_its_tables_are_not_the_checkouts(self):
        with tempfile.TemporaryDirectory() as folder:
            root = Path(folder)

            def git(*arguments):
                identity = ("-c", "user.name=t", "-c", "user.email=t@t", "-c", "commit.gpgsign=false")
                return subprocess.run(["git", "-C", folder, *identity, *arguments], capture_output=True, text=True,
                                      check=True).stdout.strip()

            (root / catalog.EXCEL).mkdir(parents=True)
            skills = root / catalog.EXCEL / "skills.txt"
            git("init", "-q")
            commits = []
            for text in ("old", "new"):
                skills.write_text(text, encoding="ascii")
                git("add", "-A")
                git("commit", "-q", "-m", text)
                commits.append(git("rev-parse", "HEAD"))
            self.assertEqual(live.built_ref("HEAD", root), commits[1])
            with self.assertRaises(live.RecordError):
                live.built_ref(commits[0], root)
            skills.write_text("edited", encoding="ascii")
            with self.assertRaises(live.RecordError):
                live.built_ref("HEAD", root)

    def test_a_run_lays_dry_hills_dark_and_leaves_the_other_levels(self):
        table = catalog.ROOT / catalog.EXCEL / live.LEVELS
        before = table.read_bytes().decode("utf-8")
        laid = live.overlays_of()[f"pd2rX.mpq/data/global/excel/{live.LEVELS}"]
        changed = [(old, new) for old, new in zip(before.split("\n"), laid.split("\n"), strict=True) if old != new]
        columns = next(line for line in before.splitlines() if line.startswith("level\t")).split("\t")
        self.assertEqual(len(changed), 1)
        row = dict(zip(columns, changed[0][1].rstrip("\r").split("\t"), strict=True))
        self.assertEqual((row["level"], row["dark"]), (str(live.AREA), "100"))
        self.assertEqual(table.read_bytes().decode("utf-8"), before)  # the mod keeps its own lighting

    def test_a_run_lays_the_dark_look_with_only_its_values_changed(self):
        def components(node):
            if isinstance(node, dict):
                own = [node] if str(node.get("type", "")).endswith("Component") else []
                return own + [found for child in node.values() for found in components(child)]
            return [found for child in node for found in components(child)] if isinstance(node, list) else []

        before = components(json.loads((catalog.ROOT / "files" / live.LOOK).read_text(encoding="utf-8-sig")))
        laid = components(json.loads(live.overlays_of()[f"pd2rX.mpq/{live.LOOK}"]))
        self.assertEqual([each["name"] for each in before], [each["name"] for each in laid])
        for old, new in zip(before, laid):
            values = live.LOOK_VALUES.get(old["name"], {})
            self.assertEqual(new, {**old, **values}, old["name"])
        with self.assertRaises(live.RecordError):
            live.old_look("{}")

    def test_a_failed_write_keeps_the_old_pair(self):
        with tempfile.TemporaryDirectory() as folder:
            targets = (Path(folder) / "47.sprite", Path(folder) / "47.lowend.sprite")
            for target in targets:
                target.write_bytes(b"old")
            write_bytes = Path.write_bytes

            def fail_on_the_twin(path, data):
                if "lowend" in path.name:
                    raise OSError("disk full")
                return write_bytes(path, data)

            with mock.patch.object(Path, "write_bytes", fail_on_the_twin), self.assertRaises(OSError):
                sprite.replace_both(targets, [b"new", b"new"])
            self.assertEqual([target.read_bytes() for target in targets], [b"old", b"old"])
            self.assertEqual(sorted(os.listdir(folder)), ["47.lowend.sprite", "47.sprite"])
            sprite.replace_both(targets, [b"new", b"new"])
            self.assertEqual([target.read_bytes() for target in targets], [b"new", b"new"])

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
