"""The release bootstrap gate (BRODIABLO/Diablo#1301): first release or incremental, decided from the facts.

Fake HTTP only: no test here opens a socket."""
import hashlib
import json
import sys
import unittest
from pathlib import Path

sys.path.insert(0, str(Path(__file__).resolve().parents[1]))

import release_bootstrap_gate as gate  # noqa: E402

REPO = "BRODIABLO/resurrected-launcher"
TAG = "catalog"
FEED_URL = f"https://github.com/{REPO}/releases/download/{TAG}/feed.json"
RELEASE_URL = f"https://api.github.com/repos/{REPO}/releases/tags/{TAG}"
MANIFEST_URL = "https://github.com/BRODIABLO/pd2rX/releases/download/v1.0.0/release-manifest.json"
CATALOG = {"feed_url": FEED_URL, "feed_repo": REPO, "feed_tag": TAG, "product_id": "pd2rx"}

MANIFEST = json.dumps({"schema_version": 4, "product_id": "pd2rx", "release_id": "pd2rx-1.0.0", "files": []}).encode()


def release_json(**changes):
    body = {"tag_name": TAG, "draft": False, "prerelease": True}
    body.update(changes)
    return (200, json.dumps(body).encode())


def feed_json(*products):
    return (200, json.dumps({"schema_version": 3, "products": list(products)}).encode())


def pd2rx_entry(manifest=MANIFEST, **changes):
    rec = {"release_id": "pd2rx-1.0.0", "manifest_url": MANIFEST_URL, "manifest_size": len(manifest),
           "manifest_sha256": hashlib.sha256(manifest).hexdigest()}
    rec.update(changes)
    return {"product_id": "pd2rx", "availability": "available", "recommended": rec}


OTHER = {"product_id": "pd2r", "availability": "upcoming"}


class FakeHttp:
    """url -> (status, body) or an exception to raise; an unlisted url is a test bug."""

    def __init__(self, **by_name):
        self.routes = {}
        self.calls = []
        for name, answer in by_name.items():
            self.routes[{"release": RELEASE_URL, "feed": FEED_URL, "manifest": MANIFEST_URL}[name]] = answer

    def __call__(self, url, limit):
        self.calls.append(url)
        answer = self.routes[url]
        if isinstance(answer, BaseException):
            raise answer
        status, body = answer
        return status, body[: limit + 1]


def run(http, bootstrap=False, catalog=None):
    return gate.decide(catalog or CATALOG, bootstrap, http)


class ConfigTests(unittest.TestCase):
    def test_a_feed_url_that_does_not_match_repo_and_tag_refuses_before_any_request(self):
        for bad in (FEED_URL.replace("catalog", "catalogue"), FEED_URL.replace("BRODIABLO", "synpoox"),
                    FEED_URL.replace("feed.json", "feeds.json"), FEED_URL.replace("https", "http"), ""):
            http = FakeHttp()
            with self.assertRaises(gate.GateError) as cm:
                run(http, catalog={**CATALOG, "feed_url": bad})
            self.assertEqual(http.calls, [])
            self.assertIn("feed_url", str(cm.exception))
            self.assertIn(FEED_URL, str(cm.exception))   # names the fix: the url the other two keys give

    def test_a_missing_key_refuses_naming_it(self):
        for key in ("feed_repo", "feed_tag", "feed_url"):
            with self.assertRaises(gate.GateError) as cm:
                run(FakeHttp(), catalog={k: v for k, v in CATALOG.items() if k != key})
            self.assertIn(key, str(cm.exception))


class CatalogReleaseTests(unittest.TestCase):
    def test_404_on_the_feed_with_the_catalog_release_present_is_a_first_release_only_with_bootstrap(self):
        http = FakeHttp(release=release_json(), feed=(404, b""))
        got = run(http, bootstrap=True)
        self.assertEqual((got.mode, got.previous_manifest), ("bootstrap", ""))
        with self.assertRaises(gate.GateError) as cm:
            run(http, bootstrap=False)
        self.assertIn("bootstrap", str(cm.exception))

    def test_404_on_the_feed_without_the_catalog_release_refuses_in_both_modes_with_the_create_command(self):
        for bootstrap in (False, True):
            http = FakeHttp(release=(404, b'{"message":"Not Found"}'))
            with self.assertRaises(gate.GateError) as cm:
                run(http, bootstrap=bootstrap)
            msg = str(cm.exception)
            self.assertIn(f"gh release create {TAG} --repo {REPO} --prerelease", msg)
            self.assertNotIn(FEED_URL, http.calls)   # the feed is never read: a wrong address is not an empty catalog

    def test_the_catalog_release_must_be_a_public_pre_release(self):
        for changes, word in (({"prerelease": False}, "pre-release"), ({"draft": True}, "draft")):
            with self.assertRaises(gate.GateError) as cm:
                run(FakeHttp(release=release_json(**changes), feed=(404, b"")), bootstrap=True)
            self.assertIn(word, str(cm.exception))

    def test_an_unreadable_release_lookup_refuses(self):
        for answer in ((403, b""), (500, b""), (200, b"not json"), (200, b"[]"), TimeoutError("timed out")):
            with self.assertRaises(gate.GateError):
                run(FakeHttp(release=answer, feed=(404, b"")), bootstrap=True)


class FeedFetchTests(unittest.TestCase):
    def test_every_error_but_404_refuses_in_both_modes(self):
        for status in (401, 403, 429, 500, 502, 503):
            for bootstrap in (False, True):
                with self.assertRaises(gate.GateError) as cm:
                    run(FakeHttp(release=release_json(), feed=(status, b"")), bootstrap=bootstrap)
                self.assertIn(str(status), str(cm.exception))
                self.assertIn("feed_url", str(cm.exception))

    def test_a_timeout_or_network_error_refuses_in_both_modes(self):
        for err in (TimeoutError("timed out"), ConnectionResetError("reset"), OSError("dns")):
            for bootstrap in (False, True):
                with self.assertRaises(gate.GateError) as cm:
                    run(FakeHttp(release=release_json(), feed=err), bootstrap=bootstrap)
                self.assertIn("rerun", str(cm.exception))

    def test_invalid_json_and_an_invalid_feed_refuse_in_both_modes(self):
        bad = (b"<html>", b"[]", b'{"schema_version": 3}', b'{"schema_version": 2, "products": []}',
               b'{"schema_version": 3, "products": [1]}', b'{"schema_version": 3, "products": [{"availability": "x"}]}',
               json.dumps({"schema_version": 3, "products": [pd2rx_entry(), pd2rx_entry()]}).encode())
        for body in bad:
            for bootstrap in (False, True):
                with self.assertRaises(gate.GateError, msg=body) as cm:
                    run(FakeHttp(release=release_json(), feed=(200, body)), bootstrap=bootstrap)
                self.assertIn("feed", str(cm.exception))

    def test_an_oversized_feed_refuses_in_both_modes(self):
        body = json.dumps({"schema_version": 3, "products": [OTHER], "pad": "x" * gate.MAX_FEED}).encode()
        for bootstrap in (False, True):
            with self.assertRaises(gate.GateError) as cm:
                run(FakeHttp(release=release_json(), feed=(200, body)), bootstrap=bootstrap)
            self.assertIn("over", str(cm.exception))


class ModeTests(unittest.TestCase):
    def test_a_feed_without_pd2rx_is_a_first_release_only_with_bootstrap(self):
        for products in ([], [OTHER], [{"product_id": "pd2rx", "availability": "upcoming"}]):
            http = FakeHttp(release=release_json(), feed=feed_json(*products))
            got = run(http, bootstrap=True)
            self.assertEqual((got.mode, got.previous_manifest), ("bootstrap", ""))
            with self.assertRaises(gate.GateError) as cm:
                run(http, bootstrap=False)
            self.assertIn("bootstrap", str(cm.exception))

    def test_pd2rx_recommended_is_incremental_and_pins_the_verified_manifest(self):
        http = FakeHttp(release=release_json(), feed=feed_json(OTHER, pd2rx_entry()), manifest=(200, MANIFEST))
        got = run(http, bootstrap=False)
        self.assertEqual((got.mode, got.previous_manifest), ("incremental", MANIFEST_URL))
        self.assertIn("pd2rx-1.0.0", got.message)

    def test_bootstrap_is_refused_once_pd2rx_is_recommended(self):
        http = FakeHttp(release=release_json(), feed=feed_json(pd2rx_entry()), manifest=(200, MANIFEST))
        with self.assertRaises(gate.GateError) as cm:
            run(http, bootstrap=True)
        self.assertIn("pd2rx-1.0.0", str(cm.exception))
        self.assertIn("bootstrap", str(cm.exception))

    def test_a_wrong_digest_or_size_refuses_incremental(self):
        for changes in ({"manifest_sha256": "0" * 64}, {"manifest_size": len(MANIFEST) + 1}):
            http = FakeHttp(release=release_json(), feed=feed_json(pd2rx_entry(**changes)), manifest=(200, MANIFEST))
            with self.assertRaises(gate.GateError) as cm:
                run(http, bootstrap=False)
            self.assertIn("SHA-256 or size", str(cm.exception))

    def test_an_unreadable_manifest_refuses_incremental(self):
        for answer in ((404, b""), (500, b""), TimeoutError("timed out")):
            http = FakeHttp(release=release_json(), feed=feed_json(pd2rx_entry()), manifest=answer)
            with self.assertRaises(gate.GateError) as cm:
                run(http, bootstrap=False)
            self.assertIn(MANIFEST_URL, str(cm.exception))

    def test_a_manifest_of_another_product_or_not_a_manifest_refuses(self):
        for body in (b"junk", b"[]", json.dumps({"product_id": "pd2r", "files": []}).encode(),
                     json.dumps({"product_id": "pd2rx"}).encode()):
            entry = pd2rx_entry(manifest=body)
            http = FakeHttp(release=release_json(), feed=feed_json(entry), manifest=(200, body))
            with self.assertRaises(gate.GateError):
                run(http, bootstrap=False)

    def test_a_recommended_entry_without_a_usable_pointer_refuses(self):
        for changes in ({"manifest_url": "http://example.com/m.json"}, {"manifest_size": "12"}, {"manifest_sha256": "xyz"}):
            http = FakeHttp(release=release_json(), feed=feed_json(pd2rx_entry(**changes)), manifest=(200, MANIFEST))
            with self.assertRaises(gate.GateError):
                run(http, bootstrap=False)


class CliTests(unittest.TestCase):
    def test_outputs_are_written_for_the_workflow(self):
        import tempfile
        with tempfile.TemporaryDirectory() as d:
            out = Path(d) / "out"
            http = FakeHttp(release=release_json(), feed=feed_json(pd2rx_entry()), manifest=(200, MANIFEST))
            self.assertEqual(gate.main(["--bootstrap", "false", "--github-output", str(out)], catalog=CATALOG, http=http), 0)
            self.assertEqual(out.read_text(encoding="utf-8").splitlines(),
                             ["mode=incremental", f"previous_manifest={MANIFEST_URL}"])

    def test_a_refusal_exits_non_zero_and_writes_no_output(self):
        import tempfile
        with tempfile.TemporaryDirectory() as d:
            out = Path(d) / "out"
            http = FakeHttp(release=release_json(), feed=(404, b""))
            self.assertEqual(gate.main(["--bootstrap", "false", "--github-output", str(out)], catalog=CATALOG, http=http), 1)
            self.assertFalse(out.exists())

    def test_the_real_config_passes_the_consistency_check(self):
        import tomllib
        cat = tomllib.loads((Path(__file__).resolve().parents[2] / "release.toml").read_text(encoding="utf-8"))["catalog"]
        gate.check_config(cat)


if __name__ == "__main__":
    unittest.main()
