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


class FakeSlots:
    """Stands in for Diablo's slot_owner module: the slot lock is a dict, and every game call asks it first."""

    class Error(Exception):
        pass

    def __init__(self, holder=None):
        self.locks, self.sent = {3: holder}, []
        self.game_ctl = type("game_ctl", (), {"GameCtlError": self.Error})
        slots = self

        class OwnedGame:
            def __init__(self, config, slot, owner=None, log=None):
                self.slot, self.caller = slot, owner

            def require_lock(self):
                holder = slots.locks.get(self.slot)
                if holder != self.caller:
                    raise slots.Error(f"slot {self.slot}: holder {holder}, caller {self.caller}")

            def need_window(self, wait=20.0):
                self.require_lock()
                return 77

            def console(self, command):
                self.require_lock()
                slots.sent.append(command)

            def click(self, *at, **options):
                self.require_lock()
                slots.sent.append("click")

            def key(self, spec):
                self.require_lock()
                slots.sent.append(spec)

        self.OwnedGame = OwnedGame


class SlotOwner(unittest.TestCase):
    """BRODIABLO/Diablo#1933: the recorder never drives or captures a slot this run does not hold."""

    def setUp(self):
        folder = tempfile.TemporaryDirectory()
        self.addCleanup(folder.cleanup)
        self.folder = Path(folder.name)
        self.config = mock.Mock()
        self.config.mod_dir.return_value = self.folder / "mods" / "pd2rX"
        for target, value in ((live.time, "sleep"), (live.preview_capture, "record")):
            patch = mock.patch.object(target, value, return_value=([], []))
            setattr(self, value, patch.start())
            self.addCleanup(patch.stop)

    def game(self, slots):
        return live.Game(slots, self.config, 3, "me")

    def test_an_owned_slot_is_driven_and_captured_as_before(self):
        slots = FakeSlots("me")
        game = self.game(slots)
        game.console("god 1")
        game.ctl.click(0.5, 0.5)
        game.record(77, 1.5)
        self.assertEqual(slots.sent, ["god 1", "click"])
        self.record.assert_called_once_with(77, 1.5)

    def test_a_stale_saved_slot_gets_no_input_and_no_capture(self):
        for holder in ("another-lane", None):  # taken by another lane, or closed
            slots = FakeSlots("me")
            game = self.game(slots)
            slots.locks[3] = holder
            for call in (lambda: game.console("god 1"), lambda: game.ctl.click(0.5, 0.5),
                         lambda: game.ctl.key("esc"), lambda: game.record(77, 1.0)):
                with self.assertRaisesRegex(FakeSlots.Error, f"slot 3: holder {holder}, caller me"):
                    call()
            self.assertEqual(slots.sent, [])
            self.record.assert_not_called()

    def test_a_slot_taken_during_a_capture_gives_no_frames(self):
        slots = FakeSlots("me")
        game = self.game(slots)
        self.record.side_effect = lambda *_: slots.locks.update({3: "another-lane"}) or ([], [])
        with self.assertRaisesRegex(FakeSlots.Error, "another-lane"):
            game.record(77, 1.0)

    def scene_game(self, slots, on_cast_click=lambda: None):
        """A game ready for `play`, and a scene of one cast; `on_cast_click` runs at the cast's click."""
        game = self.game(slots)
        game.log = self.folder / "test-harness.log"
        game.log.write_text("", encoding="utf-8")
        game.ask = game.check = lambda *_, **__: ""
        game.position, game.monsters = lambda: (100, 100), lambda kind: []

        def click(*at, **options):
            if "hold" in options:
                on_cast_click()

        game.ctl.click = click
        scene = {"skill_icon": [0.5, 0.5], "setup": [], "monsters": [], "cast": {"at": [1, 1]},
                 "clip": {"start": 0, "frames": 1}}
        return game, scene

    def play(self, game, scene):
        with mock.patch.object(live, "enter"), mock.patch.object(live, "cut", return_value=[]), \
                contextlib.redirect_stdout(io.StringIO()):
            live.play(game, scene, first=True)

    def refuse(self):
        raise FakeSlots.Error("cast refused")

    def test_a_refused_cast_click_stops_the_scene(self):
        game, scene = self.scene_game(FakeSlots("me"), self.refuse)
        with self.assertRaisesRegex(FakeSlots.Error, "cast refused"):
            self.play(game, scene)

    def test_a_cast_click_that_fails_on_an_assertion_is_reported_as_asserted(self):
        asserted = []

        def fail():
            asserted.append(True)
            self.refuse()

        def check():
            if asserted:
                raise live.Asserted("the loader log shows ASSERTION")

        game, scene = self.scene_game(FakeSlots("me"), fail)
        game.check = check
        with self.assertRaisesRegex(live.Asserted, "ASSERTION"):
            self.play(game, scene)

    def test_the_window_is_not_looked_up_between_the_cast_clock_and_the_capture(self):
        events = []
        game, scene = self.scene_game(FakeSlots("me"))
        look_up = game.ctl.need_window
        game.ctl.need_window = lambda *_: events.append("window") or look_up()
        self.record.side_effect = lambda *_: events.append("capture") or ([], [])
        with mock.patch.object(live.time, "time", side_effect=lambda: events.append("begin") or 0.0):
            self.play(game, scene)
        self.assertEqual(events, ["window", "begin", "capture"])

    def test_a_refusal_fails_the_run_with_its_message_and_still_closes(self):
        slots = FakeSlots("another-lane")
        scene = catalog.scene_path(FIRE_BALL)
        with mock.patch.object(live, "open_slot", return_value=(slots, self.config, 3)), \
                mock.patch.object(live, "live_slot", return_value=(0, "")) as tool, \
                contextlib.redirect_stdout(io.StringIO()), \
                self.assertRaisesRegex(live.RecordError, "slot 3: holder another-lane, caller skill-preview-"):
            live.record(catalog.Tables(), [scene], self.folder, self.folder / "out", "HEAD")
        self.assertEqual(tool.call_args.args[1], "close")

    def test_an_open_slot_comes_with_the_checkouts_slot_owner(self):
        tools = self.folder / "tools" / "agent-workflow"
        tools.mkdir(parents=True)
        (tools / "slot_owner.py").write_text("FROM_CHECKOUT = True\n", encoding="utf-8")
        (tools / "testing_config.py").write_text("def load():\n    return 'config'\n", encoding="utf-8")
        with mock.patch.dict(sys.modules), mock.patch.object(sys, "path", list(sys.path)), \
                mock.patch.dict(os.environ), mock.patch.object(live, "overlays_of", return_value={}), \
                mock.patch.object(live, "live_slot", return_value=(0, "MODKIT_SLOT=3\n")), \
                mock.patch.object(live.subprocess, "run", side_effect=AssertionError("no subprocess")):
            sys.modules.pop("slot_owner", None)
            sys.modules.pop("testing_config", None)
            module, config, slot = live.open_slot(self.folder, self.folder / "out", "me", None, "HEAD", "c.json")
            self.assertEqual((module.FROM_CHECKOUT, config, slot), (True, "config", 3))


if __name__ == "__main__":
    unittest.main()
