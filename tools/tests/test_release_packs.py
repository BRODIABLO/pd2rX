from pathlib import Path
import io
import sys
import tempfile
import tomllib
import unittest
import unittest.mock
import urllib.error

sys.path.insert(0, str(Path(__file__).resolve().parents[1]))
import release_precheck
from release_precheck import launcher_problem

ROOT = Path(__file__).resolve().parents[2]
LAUNCHER = "BRODIABLO/resurrected-launcher"


def http_error(code: int) -> urllib.error.HTTPError:
    return urllib.error.HTTPError("https://api.github.com/repos/o/launcher/releases/latest", code, "error", {}, None)


class LauncherGate(unittest.TestCase):
    cfg = {"catalog": {"feed_repo": "o/launcher", "min_launcher_version": "0.2.0"}, "packs": {"fallback": "core"}}

    def test_packs_wait_for_the_launcher_that_reads_them(self):
        self.assertIn("0.2.0", launcher_problem(self.cfg, lambda repo: "launcher-v0.1.9"))
        self.assertIn("0.2.0", launcher_problem(self.cfg, lambda repo: "launcher-v0.1.10"))
        self.assertEqual(launcher_problem(self.cfg, lambda repo: "launcher-v0.2.0"), "")
        self.assertEqual(launcher_problem(self.cfg, lambda repo: "launcher-v0.2.1"), "")

    def test_a_lowered_min_launcher_still_waits_for_the_first_reader(self):
        cfg = {**self.cfg, "catalog": {**self.cfg["catalog"], "min_launcher_version": "0.1.9"}}
        self.assertIn("0.2.0", launcher_problem(cfg, lambda repo: "launcher-v0.1.9"))

    def test_a_release_without_packs_is_refused_without_a_lookup(self):
        # pd2rX ships packs only: schema 3 has no production path
        for packs in ({"fallback": ""}, {}):
            cfg = {**self.cfg, "packs": packs}
            with self.subTest(packs=packs):
                why = launcher_problem(cfg, lambda repo: self.fail("no lookup for a config the release refuses"))
                self.assertIn("packs.fallback", why)
                self.assertNotIn("--no-packs", why)

    def test_the_gate_reads_the_latest_launcher_release_of_the_feed_repo(self):
        asked = []
        launcher_problem(self.cfg, lambda repo: asked.append(repo) or "launcher-v0.2.1")
        self.assertEqual(asked, ["o/launcher"])

    def test_a_latest_release_that_is_no_launcher_release_is_refused(self):
        # the shared repo also holds the catalog pre-release and other tags: only launcher-v* counts
        for tag in ("catalog", "v0.9.0", "pd2rx-0.9.0"):
            with self.subTest(tag=tag):
                self.assertIn("launcher-v", launcher_problem(self.cfg, lambda repo: tag))

    def test_a_config_without_a_feed_repo_is_refused_without_a_lookup(self):
        cfg = {**self.cfg, "catalog": {"min_launcher_version": "0.2.0"}}
        self.assertIn("catalog.feed_repo", launcher_problem(cfg, lambda repo: self.fail("no repository to ask")))

    def test_loader_series_waits_for_its_reader(self):
        cfg = {"catalog": {**self.cfg["catalog"], "loader_series": ["1.4"]}, "packs": {"fallback": "core"}}
        self.assertIn("0.2.1", launcher_problem(cfg, lambda repo: "launcher-v0.2.0"))
        self.assertEqual(launcher_problem(cfg, lambda repo: "launcher-v0.2.1"), "")

    def test_this_repositorys_release_config_passes_the_gate_on_the_launcher_repo(self):
        cfg = tomllib.loads((ROOT / "release.toml").read_text("utf-8"))
        asked = []
        self.assertEqual(launcher_problem(cfg, lambda repo: asked.append(repo) or "launcher-v9.9.9"), "")
        self.assertEqual(asked, [LAUNCHER])

    def test_the_command_line_runs_the_gate_with_the_config(self):
        with tempfile.TemporaryDirectory() as tmp:
            config = Path(tmp) / "release-stage.toml"
            config.write_text((ROOT / "release.toml").read_text("utf-8"), "utf-8")
            with unittest.mock.patch.object(release_precheck, "launcher_problem", return_value="stop here") as gate:
                self.assertEqual(release_precheck.main(["--root", tmp, "--config", str(config)]), 1)
            gate.assert_called_once_with(tomllib.loads(config.read_text("utf-8")))

    def test_a_launcher_repo_with_no_release_yet_says_publish_the_launcher_first(self):
        # releases/latest answers 404 until the first public release
        with tempfile.TemporaryDirectory() as tmp:
            config = Path(tmp) / "release-stage.toml"
            config.write_text('[catalog]\nfeed_repo = "o/launcher"\nmin_launcher_version = "0.2.0"\n'
                              '[packs]\nfallback = "core"\n', "utf-8")
            with unittest.mock.patch("urllib.request.urlopen", side_effect=http_error(404)), \
                    unittest.mock.patch("sys.stderr", new_callable=io.StringIO) as err:
                self.assertEqual(release_precheck.main(["--root", tmp, "--config", str(config)]), 1)
        self.assertIn("o/launcher", err.getvalue())
        self.assertIn("publish the launcher first", err.getvalue())
        self.assertNotIn("Traceback", err.getvalue())

    def test_another_http_or_network_error_is_not_taken_for_no_release(self):
        for error in (http_error(403), http_error(500), urllib.error.URLError("offline")):
            with self.subTest(error=str(error)), unittest.mock.patch("urllib.request.urlopen", side_effect=error):
                with self.assertRaises(type(error)):
                    launcher_problem(self.cfg)


class ReleaseConfig(unittest.TestCase):
    """release.toml names pd2rX's own destinations and is pack-only (BRODIABLO/Diablo#1300)."""
    cfg = tomllib.loads((ROOT / "release.toml").read_text("utf-8"))

    def test_content_releases_go_to_pd2rx(self):
        self.assertEqual(self.cfg["repos"]["github"], "BRODIABLO/pd2rX")

    def test_the_catalog_is_the_shared_feed_on_the_launcher_repository(self):
        cat = self.cfg["catalog"]
        self.assertEqual(cat["feed_repo"], LAUNCHER)
        self.assertEqual(cat["feed_tag"], "catalog")
        self.assertEqual(cat["feed_url"], f"https://github.com/{LAUNCHER}/releases/download/catalog/feed.json")
        self.assertEqual(cat["product_id"], "pd2rx")

    def test_no_destination_names_pd2r_or_the_retired_releases_repository(self):
        text = "\n".join(line for line in (ROOT / "release.toml").read_text("utf-8").splitlines()
                         if not line.lstrip().startswith("#") and "website" not in line)
        self.assertNotIn("Project-Resurrected/resurrected-launcher", text)
        self.assertNotIn("synpoox/resurrected-launcher", text)
        self.assertNotIn("pd2rX-releases", text)

    def test_there_is_no_complete_archive_and_the_pack_limits_stand(self):
        packs = self.cfg["packs"]
        self.assertIs(packs["complete_archive"], False)
        self.assertEqual(packs["fallback"], "core")
        self.assertEqual((packs["budget"], packs["max_archive_size"]), (1 << 30, 1 << 30))
        self.assertGreaterEqual(self.cfg["catalog"]["min_launcher_version"].split("."), ["0", "2", "1"])

    def test_the_cathedral_groups_lead_the_groups_unchanged(self):
        groups = self.cfg["packs"]["groups"]
        self.assertEqual([g["name"] for g in groups[:3]], ["cathedral-sky", "cathedral-fx", "cathedral-scene"])
        self.assertEqual(groups[0]["paths"], ["pd2rX.mpq/data/hd/global/ui/mc12d6/storm*"])
        self.assertEqual(groups[1]["paths"], ["pd2rX.mpq/data/hd/global/ui/mc12d5/", "pd2rX.mpq/data/hd/global/ui/mc12d6/"])
        self.assertEqual(len(groups[2]["paths"]), 9)

    def test_the_loader_pin_is_1_4_1(self):
        self.assertEqual(self.cfg["d2rloader"]["version"], "1.4.2-beta")
        self.assertEqual(self.cfg["catalog"]["loader_versions"], ["1.4.2-beta"])


if __name__ == "__main__":
    unittest.main()
