"""The mock GitHub of the release rehearsal (BRODIABLO/Diablo#1303): gh verbs, release API and downloads, faults."""
import json
import sys
import tempfile
import unittest
import urllib.error
import urllib.request
from pathlib import Path

sys.path.insert(0, str(Path(__file__).resolve().parents[1]))
from release_mock_github import MockGitHub  # noqa: E402

REPO, FEED_REPO = "BRODIABLO/pd2rX", "BRODIABLO/resurrected-launcher"


class MockGitHubTests(unittest.TestCase):
    def setUp(self):
        self._tmp = tempfile.TemporaryDirectory()
        self.addCleanup(self._tmp.cleanup)
        self.tmp = Path(self._tmp.name)
        self.mock = MockGitHub(self.tmp / "mock")
        self.file = self.tmp / "pack-abc.7z"
        self.file.write_bytes(b"pack bytes")

    def gh(self, *args):
        return self.mock.gh(list(args))

    def test_draft_upload_download_and_public_latest(self):
        self.assertEqual(self.gh("release", "create", "v1", "-R", REPO, "--draft", "--title", "t").returncode, 0)
        self.assertEqual(self.gh("release", "view", "v1", "-R", REPO, "--json", "isDraft", "-q", ".isDraft").stdout.strip(), "true")
        self.assertEqual(self.gh("release", "view", "-R", REPO, "--json", "tagName", "-q", ".tagName").returncode, 1)  # no Latest yet
        self.assertEqual(self.gh("release", "upload", "v1", str(self.file), "-R", REPO).returncode, 0)
        again = self.gh("release", "upload", "v1", str(self.file), "-R", REPO)
        self.assertEqual(again.returncode, 1)  # no --clobber
        self.assertIn("already_exists", again.stderr)
        self.assertEqual(self.gh("release", "upload", "v1", str(self.file), "-R", REPO, "--clobber").returncode, 0)
        dest = self.tmp / "dl"
        self.assertEqual(self.gh("release", "download", "v1", "-R", REPO, "-D", str(dest), "-p", "pack-*.7z").returncode, 0)
        self.assertEqual((dest / "pack-abc.7z").read_bytes(), b"pack bytes")
        miss = self.gh("release", "download", "v1", "-R", REPO, "-D", str(dest), "-p", "nope")
        self.assertIn("no assets match", miss.stderr)
        assets = json.loads(self.gh("release", "view", "v1", "-R", REPO, "--json", "assets").stdout)["assets"]
        self.assertEqual(assets[0]["state"], "uploaded")
        self.assertTrue(assets[0]["digest"].startswith("sha256:"))
        self.gh("release", "edit", "v1", "-R", REPO, "--draft=false", "--latest")
        self.assertEqual(self.gh("release", "view", "-R", REPO, "--json", "tagName", "-q", ".tagName").stdout.strip(), "v1")

    def test_latest_moves_only_with_an_explicit_edit(self):
        for tag in ("v1", "v2"):
            self.gh("release", "create", tag, "-R", REPO, "--draft")
            self.gh("release", "edit", tag, "-R", REPO, "--draft=false", "--latest")
        self.assertEqual(self.mock.release(REPO, "v1")["latest"], False)
        self.assertEqual(self.mock.release(REPO, "v2")["latest"], True)

    def test_a_catalog_release_is_a_public_prerelease_never_latest(self):
        self.mock.seed_catalog(FEED_REPO, "catalog")
        view = self.gh("release", "view", "catalog", "-R", FEED_REPO, "--json", "isDraft,isPrerelease", "-q",
                       '"\\(.isDraft) \\(.isPrerelease)"')
        self.assertEqual(view.stdout.split(), ["false", "true"])
        self.assertEqual(self.gh("release", "view", "-R", FEED_REPO, "--json", "tagName", "-q", ".tagName").returncode, 1)

    def test_a_denied_repository_refuses_every_write_and_changes_nothing(self):
        self.gh("release", "create", "v1", "-R", REPO, "--draft")
        self.mock.deny_write(REPO)
        for args in (("release", "create", "v2", "-R", REPO), ("release", "upload", "v1", str(self.file), "-R", REPO),
                     ("release", "edit", "v1", "-R", REPO, "--draft=false"), ("release", "delete-asset", "v1", "x", "-R", REPO)):
            r = self.gh(*args)
            self.assertEqual(r.returncode, 1, args)
            self.assertIn("403", r.stderr)
        self.assertEqual(list(self.mock.repos[REPO]), ["v1"])
        self.assertTrue(self.mock.release(REPO, "v1")["draft"])

    def test_fail_counts_down_and_unknown_verbs_fail(self):
        self.mock.fail("release create", 1)
        self.assertEqual(self.gh("release", "create", "v1", "-R", REPO).returncode, 1)
        self.assertEqual(self.gh("release", "create", "v1", "-R", REPO).returncode, 0)
        self.assertEqual(self.gh("api", "repos/x").returncode, 1)
        self.assertEqual(self.gh("release", "list", "-R", REPO).returncode, 1)

    def test_the_release_api_hides_drafts_and_serves_public_assets(self):
        self.gh("release", "create", "v1", "-R", REPO, "--draft")
        self.gh("release", "upload", "v1", str(self.file), "-R", REPO)
        api = f"https://api.github.com/repos/{REPO}/releases/tags/v1"
        with self.assertRaises(urllib.error.HTTPError) as hidden:
            self.mock.urlopen(urllib.request.Request(api))
        self.assertEqual(hidden.exception.code, 404)
        self.gh("release", "edit", "v1", "-R", REPO, "--draft=false")
        body = json.loads(self.mock.urlopen(urllib.request.Request(api)).read())
        self.assertIs(body["draft"], False)
        self.assertEqual(body["assets"][0]["size"], 10)
        with self.mock.urlopen(f"https://github.com/{REPO}/releases/download/v1/pack-abc.7z") as r:
            self.assertEqual(r.read(), b"pack bytes")
            self.assertEqual(r.headers["Content-Length"], "10")
        with self.assertRaises(urllib.error.HTTPError):
            self.mock.urlopen(f"https://github.com/{REPO}/releases/download/v1/other.7z")
        with self.assertRaises(urllib.error.URLError):
            self.mock.urlopen("https://example.com/")

    def test_corrupt_changes_the_bytes_and_their_recorded_digest_and_remove_deletes(self):
        self.gh("release", "create", "v1", "-R", REPO)
        self.gh("release", "upload", "v1", str(self.file), "-R", REPO)
        digest = self.mock.release(REPO, "v1")["assets"]["pack-abc.7z"]["digest"]
        self.mock.corrupt(REPO, "v1", "pack-abc.7z")
        self.assertNotEqual(self.mock.asset_bytes(REPO, "v1", "pack-abc.7z"), b"pack bytes")
        self.assertEqual(len(self.mock.asset_bytes(REPO, "v1", "pack-abc.7z")), 10)
        self.assertNotEqual(self.mock.release(REPO, "v1")["assets"]["pack-abc.7z"]["digest"], digest)
        self.mock.corrupt(REPO, "v1", "pack-abc.7z", keep_size=False)
        self.assertEqual(self.mock.release(REPO, "v1")["assets"]["pack-abc.7z"]["size"], 9)
        self.mock.remove_asset(REPO, "v1", "pack-abc.7z")
        self.assertEqual(self.mock.release(REPO, "v1")["assets"], {})

    def test_download_hooks_run_before_each_served_asset_and_state_round_trips(self):
        self.mock.seed_catalog(FEED_REPO, "catalog", feed=b'{"schema_version": 3}')
        seen = []
        self.mock.on_download(lambda repo, tag, name, n: seen.append((tag, name, n)))
        for _ in range(2):
            self.gh("release", "download", "catalog", "-R", FEED_REPO, "-D", str(self.tmp / "d"), "-p", "feed.json")
        self.assertEqual(seen, [("catalog", "feed.json", 1), ("catalog", "feed.json", 2)])
        self.mock.deny_write(REPO)
        self.mock.save()
        again = MockGitHub.load(self.tmp / "mock")
        self.assertEqual(again.asset_bytes(FEED_REPO, "catalog", "feed.json"), b'{"schema_version": 3}')
        self.assertEqual(again.write_denied, {REPO})

    def test_a_clone_never_changes_its_source(self):
        self.gh("release", "create", "v1", "-R", REPO)
        self.gh("release", "upload", "v1", str(self.file), "-R", REPO)
        self.mock.save()
        copy = self.mock.clone(self.tmp / "copy")
        copy.gh(["release", "create", "v2", "-R", REPO])
        copy.corrupt(REPO, "v1", "pack-abc.7z")
        copy.save()
        again = MockGitHub.load(self.tmp / "mock")
        self.assertEqual(list(again.repos[REPO]), ["v1"])
        self.assertEqual(again.asset_bytes(REPO, "v1", "pack-abc.7z"), b"pack bytes")


if __name__ == "__main__":
    unittest.main()
