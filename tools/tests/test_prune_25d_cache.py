"""prune_25d_cache (#2506): a dry run reports, live entries stay, and --delete never goes through a junction."""
import contextlib
import io
import json
import os
import subprocess
import sys
import tempfile
import unittest
from pathlib import Path
from unittest import mock

sys.path.insert(0, str(Path(__file__).resolve().parent.parent))
import prune_25d_cache as P  # noqa: E402

OLD = 1_000_000_000   # 2001: older than any --min-age


def junction(link: Path, target: Path):
    link.parent.mkdir(parents=True, exist_ok=True)
    subprocess.run(["cmd", "/c", "mklink", "/J", str(link), str(target)], capture_output=True, check=True)


def entry(root: Path, files: dict, old=True) -> Path:
    for rel, data in files.items():
        (root / rel).parent.mkdir(parents=True, exist_ok=True)
        (root / rel).write_bytes(data)
    if old:
        for p in [root, *root.rglob("*")]:
            os.utime(p, (OLD, OLD))
    return root


@unittest.skipUnless(os.name == "nt", "windows-only: junctions (cmd mklink) and kernel32")
class PruneTests(unittest.TestCase):
    def setUp(self):
        self.tmp = tempfile.TemporaryDirectory()
        t = Path(self.tmp.name)
        self.cache, self.slots, self.outside = t / "cache", t / "slots", t / "outside"
        c = self.cache
        entry(c / "maps/live", {".done": b"live", "out/a": b"1" * 10})
        entry(c / "maps/orphan", {".done": b"orphan", "out/a": b"2" * 100})
        entry(c / "maps/new", {".done": b"new", "out/a": b"3"}, old=False)                  # a lane's fresh build
        entry(c / f"maps/k.{os.getpid()}.tmp", {"out/a": b"4"})                              # a build in progress
        entry(c / "maps/k.999999999.tmp", {"out/a": b"5" * 7})                               # its process died
        entry(c / "installed/linked", {"hd/env/model/pd2r25d/m": b"6"})
        entry(c / "installed/unlinked", {"hd/env/model/pd2r25d/m": b"7" * 1000})
        entry(c / "esrgan/tiles/00", {"x.png": b"8" * 50})                                   # never a candidate
        entry(c / "esrgan/tmp/tmpold", {"x": b"9" * 3})
        entry(self.outside / "keep", {"f": b"outside"})
        # Slot1's mods is a junction to another drive, whose model folder is a junction into the cache
        (self.outside / "mods/m/data/hd/env").mkdir(parents=True)
        junction(self.outside / "mods/m/data/hd/env/model", c / "installed/linked/hd/env/model")
        self.slots.mkdir()
        junction(self.slots / "Slot1/mods", self.outside / "mods")
        junction(c / "maps/orphan/out/link", self.outside / "keep")                         # a junction inside an orphan
        entry(c / "maps/orphan", {})   # old again

    def tearDown(self):
        self.tmp.cleanup()

    def run_main(self, *extra, busy=(), failed=None, keep=0, game="g", builds=None, slots=()):
        out = io.StringIO()
        running = {"side_effect": builds} if builds else {"return_value": list(busy)}
        extra = ("--wait", "0", *extra)
        with mock.patch.object(P, "live_keys", return_value=({"live"}, failed or {})), \
                mock.patch.object(P, "running_builds", **running), \
                mock.patch.object(P, "config_slots", return_value=list(slots)), \
                mock.patch.object(P, "KEEP_INSTALLED", keep), \
                mock.patch.object(P, "POLL", 0), contextlib.redirect_stdout(out):
            code = P.main(["--game", str(game), "--cache", str(self.cache), "--slots", str(self.slots), "--checkout",
                           str(self.outside / "nocheckout"), *extra])
        text = out.getvalue()
        return code, json.JSONDecoder().raw_decode(text, text.index("{"))[0], text

    def left(self):
        return sorted(p.relative_to(self.cache).as_posix() for k in ("maps", "installed", "esrgan/tmp")
                      for p in (self.cache / k).iterdir())

    def test_a_dry_run_reports_the_orphans_and_deletes_nothing(self):
        before = self.left()
        code, r, _ = self.run_main()
        self.assertEqual(code, 0)
        self.assertEqual(self.left(), before)
        self.assertEqual(r["orphans"], {"maps": 2, "installed": 1, "esrgan tmp": 1})   # orphan, the dead .tmp; unlinked
        self.assertEqual(r["kept"], {"maps key": 1, "maps recent": 1, "maps building": 1, "installed junction": 1})
        self.assertEqual(r["reclaimable_bytes"], 100 + 6 + 7 + 1000 + 3)   # .done files count too; the junction does not
        self.assertEqual(len(r["junction_targets"]), 1)

    def test_a_file_also_linked_from_a_live_entry_frees_nothing(self):
        os.link(self.cache / "maps/live/out/a", self.cache / "maps/orphan/out/b")
        entry(self.cache / "maps/orphan", {})
        _, r, _ = self.run_main()
        self.assertEqual(r["orphan_bytes"] - r["reclaimable_bytes"], 10)

    def test_delete_removes_only_the_orphans_and_never_enters_a_junction(self):
        code, _, _ = self.run_main("--delete")
        self.assertEqual(code, 0)
        self.assertEqual(self.left(), sorted(["maps/live", "maps/new", f"maps/k.{os.getpid()}.tmp", "installed/linked"]))
        self.assertEqual((self.outside / "keep/f").read_bytes(), b"outside")
        self.assertTrue((self.cache / "esrgan/tiles/00/x.png").is_file())

    def test_an_upscale_entry_stays_whatever_its_key(self):   # #3090: GPU upscales are off, so it is never made again
        entry(self.cache / "maps/up", {".done": b"up", "out/upscale.json": b"{}", "out/a_atlas.png": b"u"})
        entry(self.cache / "maps/art", {".done": b"art", "out/upscale.json": b"{}", "out/art.json": b"{}"})
        code, r, _ = self.run_main("--delete")
        self.assertEqual(code, 0)
        self.assertEqual(r["kept"]["maps upscale"], 1)
        self.assertIn("maps/up", self.left())
        self.assertNotIn("maps/art", self.left())   # an art entry is CPU work: an orphan as before

    def test_delete_waits_for_running_builds_and_for_every_checkouts_keys(self):
        before = self.left()
        self.assertEqual(self.run_main("--delete", busy=["py -3 tools/pd2_25d_install.py --game x"])[0], 1)
        self.assertEqual(self.run_main("--delete", failed={"lane": "no keys"})[0], 1)
        self.assertEqual(self.left(), before)

    def test_an_orphan_a_junction_points_at_after_the_inventory_stays(self):
        real = P.junction_targets
        calls = []

        def later(roots, cache):   # a lane links the unlinked tree between the inventory and the delete
            calls.append(1)
            if len(calls) == 2:
                junction(self.outside / "mods/x", self.cache / "installed/unlinked/hd")
            return real(roots, cache)
        with mock.patch.object(P, "junction_targets", side_effect=later):
            self.run_main("--delete")
        self.assertIn("installed/unlinked", self.left())


    def test_the_newest_installed_trees_stay_whatever_points_at_them(self):
        os.utime(self.cache / "installed/unlinked", None)   # the newest tree
        _, r, _ = self.run_main(keep=1)
        self.assertEqual(r["kept"]["installed newest"], 1)
        self.assertNotIn("installed", r["orphans"])

    def test_a_tree_linked_from_the_games_or_a_config_slots_mods_stays(self):
        for where in ("game", "config"):
            other = Path(self.tmp.name) / f"{where}-slot"
            junction(other / "mods/m/model", self.cache / "installed/unlinked/hd")
            _, r, _ = self.run_main(**({"game": other} if where == "game" else {"slots": [other]}))
            self.assertEqual(r["kept"]["installed junction"], 2, where)
            os.rmdir(other / "mods/m/model")

    def test_a_slots_folder_with_no_slot_mods_stops(self):
        with self.assertRaises(SystemExit), contextlib.redirect_stderr(io.StringIO()):
            P.main(["--game", "g", "--cache", str(self.cache), "--slots", str(self.outside), "--checkout", "x"])

    def test_delete_pauses_when_a_build_starts_midway_and_retries_after_it(self):
        build = ["py pd2_25d_install.py"]
        calls = iter([[], build, build])   # the first look, the one after 1 removal, one wait; then it ended
        with mock.patch.object(P, "CHECK_EVERY", 1):
            code, _, text = self.run_main("--wait", "1", "--delete", builds=lambda: next(calls, []))
        self.assertEqual(code, 0)
        self.assertIn("paused after 1 deletions", text)
        self.assertEqual(self.left(), sorted(["maps/live", "maps/new", f"maps/k.{os.getpid()}.tmp", "installed/linked"]))

    def test_a_stale_checkout_without_keys_is_skipped_and_a_current_one_blocks(self):
        lane = str(self.outside / "nocheckout")
        other = str(self.outside / "other")   # the one with usable keys
        with mock.patch.object(P, "stale", return_value=[]):
            self.assertEqual(self.run_main("--delete", "--checkout", other, failed={lane: "drift"})[0], 1)
        self.assertIn("maps/orphan", self.left())
        with mock.patch.object(P, "stale", side_effect=lambda trees, repo: trees):
            self.assertEqual(self.run_main("--delete", failed={lane: "drift"})[0], 1)   # no checkout has keys at all
            self.assertIn("maps/orphan", self.left())
            code, r, _ = self.run_main("--delete", "--checkout", other, failed={lane: "drift"})
        self.assertEqual((code, r["checkouts_skipped_stale"], r["checkouts_failed"]), (0, {lane: "drift"}, {}))
        self.assertNotIn("maps/orphan", self.left())

    def test_linked_trees_stay_and_do_not_count_among_the_newest_unlinked(self):
        for i, name in enumerate(("u1", "u2", "u3")):
            entry(self.cache / "installed" / name, {"hd/m": b"x"})
            os.utime(self.cache / "installed" / name, (OLD + i, OLD + i))
        os.utime(self.cache / "installed/linked", (OLD - 1, OLD - 1))   # the oldest of all
        self.run_main("--delete", keep=2)
        self.assertEqual([x for x in self.left() if x.startswith("installed/")],
                         ["installed/linked", "installed/u2", "installed/u3"])   # u1 and "unlinked" (OLD) went

    def test_the_tree_link_maps_links_next_stays(self):
        entry(self.cache / "installed/unlinked", {P.I.MANIFEST: b"{}"})
        _, r, _ = self.run_main()
        self.assertEqual(r["kept"]["installed newest"], 1)

    def test_auto_starts_one_background_delete_only_when_the_disk_is_low(self):
        argv = ["--auto", "--game", "g", "--cache", str(self.cache)]
        with mock.patch.object(P.subprocess, "Popen") as popen, contextlib.redirect_stdout(io.StringIO()):
            popen.return_value.pid = os.getpid()
            for free in (P.FREE_TRIGGER, P.FREE_TRIGGER - 1, P.FREE_TRIGGER - 1):
                with mock.patch.object(P.shutil, "disk_usage", return_value=mock.Mock(free=free)):
                    self.assertEqual(P.main(argv), 0)
        popen.assert_called_once()   # not with room, and not while the first one still runs
        self.assertEqual(popen.call_args.args[0][2:], ["--game", "g", "--cache", str(self.cache), "--delete"])

    def test_a_file_in_esrgan_tmp_is_unlinked_without_a_del_left(self):
        entry(self.cache / "esrgan/tmp", {"tmpfile.png": b"x" * 4})
        self.run_main("--delete")
        self.assertEqual(list((self.cache / "esrgan/tmp").iterdir()), [])


class RunningBuildTests(unittest.TestCase):
    def test_a_process_list_that_fails_or_is_empty_counts_as_busy(self):
        for rc, out in ((1, "x pd2_25d_install.py\n"), (0, ""), (0, "\n\n")):
            with mock.patch.object(P.subprocess, "run", return_value=subprocess.CompletedProcess([], rc, out, "")):
                self.assertTrue(P.running_builds(), (rc, out))
        lines = ("explorer.exe\npy -3 tools/pd2_25d_stage.py build\npy -3 tools/prune_25d_cache.py\n"
                 "bash.exe grep x tools/pd2_25d_install.py\npython.exe -m unittest tools/tests/test_pd2_25d_install.py\n"
                 "python.exe -c import pd2_25d_install as I; tempfile.TemporaryDirectory(prefix='prune_25d_')\n")
        with mock.patch.object(P.subprocess, "run", return_value=subprocess.CompletedProcess([], 0, lines, "")):
            self.assertEqual(P.running_builds(), ["py -3 tools/pd2_25d_stage.py build"])


class StaleTests(unittest.TestCase):
    def test_stale_is_a_head_without_the_last_25d_commit_of_next(self):
        with tempfile.TemporaryDirectory() as tmp:
            repo, old = Path(tmp) / "repo", Path(tmp) / "old"
            git = lambda *a: subprocess.run(["git", "-C", str(repo), "-c", "user.name=t", "-c", "user.email=t@t", *a],  # noqa: E731
                                            capture_output=True, check=True)
            (repo / "tools").mkdir(parents=True)
            git("init", "-q")
            git("commit", "-qm", "a", "--allow-empty")
            git("worktree", "add", "-q", "--detach", str(old))
            (repo / "tools/pd2_25d_install.py").write_text("x", encoding="utf-8")
            git("add", "-A")
            git("commit", "-qm", "b")
            self.assertEqual(P.stale([repo, old], repo), [])   # no origin/next: git cannot say
            git("update-ref", "refs/remotes/origin/next", "HEAD")
            self.assertEqual(P.stale([repo, old, Path(tmp) / "gone"], repo), [old])


class GameBuildTests(unittest.TestCase):
    def test_the_keys_of_every_d2r_build_are_live(self):
        with tempfile.TemporaryDirectory() as tmp:
            t = Path(tmp)
            for name, info in (("a", b"3.4"), ("source", b"3.3"), ("Slot1", b"3.4")):
                entry(t / name, {".build.info": info})
            with mock.patch.dict(os.environ, {"MODKIT_GAME": str(t / "source")}):
                games = P.games_of(t / "a", [t / "Slot1/mods"])
        self.assertEqual(games, [t / "a", t / "source"])
        with mock.patch.object(P, "live_keys", side_effect=[({"x"}, {"l": "drift", "m": "drift"}), ({"y"}, {"m": "drift"})]):
            self.assertEqual(P.all_live_keys([], games, None, t), ({"x", "y"}, {"m": "drift"}))


class LiveKeyTests(unittest.TestCase):
    def test_a_checkout_without_keys_blocks_and_a_removed_one_drops_out(self):
        with tempfile.TemporaryDirectory() as tmp:
            broken = Path(tmp) / "broken"
            (broken / "tools").mkdir(parents=True)
            (broken / "tools/pd2_25d_install.py").write_text("raise SystemExit('old key code')\n", encoding="utf-8")
            keys, failed = P.live_keys([broken, Path(tmp) / "gone"], Path(tmp), None, Path(tmp))
        self.assertEqual((keys, list(failed)), (set(), [str(broken)]))


class ArtKeepTests(unittest.TestCase):
    def test_the_export_art_gen_picks_and_its_upscale_are_kept_whatever_their_key(self):
        sha = lambda b: __import__("hashlib").sha256(b).hexdigest()   # noqa: E731
        with tempfile.TemporaryDirectory() as tmp:
            c = Path(tmp)
            for name, png, t in (("oldexp", b"old", OLD), ("newexp", b"new", OLD + 100)):   # a key no checkout derives
                entry(c / "maps" / name, {".done": b"x", "out/export/m_floor_atlas.json": b"{}", "out/export/a_atlas.png": png}, old=False)
                os.utime(c / "maps" / name / ".done", (t, t))
            for name, png, extra in (("upnew", b"new", {}), ("upold", b"old", {}), ("upart", b"new", {"out/art.json": b"{}"}),
                                     ("upother", b"zzz", {})):
                rec = json.dumps({"atlases": {"a": {"in_png": sha(png)}}}).encode()
                entry(c / "maps" / name, {".done": b"x", "out/upscale.json": rec, **extra})
            art = c / "art"   # no ledger yet
            self.assertEqual(P.art_keep(c, store=art), {"newexp", "upnew"})
            self.assertEqual(P.art_keep(c / "none", store=art), set())
            # a ledger row of the last 7 days names the superseded export: it and its upscale stay; an old row's does not
            art.mkdir()
            rows = [{"t": 1000.0, "exports": ["oldexp"], "event": "call"}, {"t": 1000.0 + 8 * 86400, "event": "call"}]
            (art / "ledger.jsonl").write_text("\n".join([*map(json.dumps, rows), "not json"]) + "\n", encoding="utf-8")
            self.assertEqual(P.art_keep(c, now=1000.0 + 6 * 86400, store=art), {"newexp", "upnew", "oldexp", "upold"})
            self.assertEqual(P.art_keep(c, now=1000.0 + 8 * 86400 + 1, store=art), {"newexp", "upnew"})


if __name__ == "__main__":
    unittest.main()
