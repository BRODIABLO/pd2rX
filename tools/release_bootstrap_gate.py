"""The release bootstrap gate (BRODIABLO/Diablo#1301, decision BRODIABLO/Diablo#1292).

Runs in the release workflow before staging and decides from the facts whether this is the first pd2rX release
(bootstrap) or an incremental one, instead of letting the toolkit read a 404 on the catalog feed as "first release":

    python tools/release_bootstrap_gate.py --bootstrap true|false [--config release.toml] [--github-output FILE]

1. catalog.feed_url must be https://github.com/<feed_repo>/releases/download/<feed_tag>/feed.json.
2. The <feed_tag> release of <feed_repo> must exist as a public pre-release (it is what tells an empty catalog from a
   wrong address).
3. The feed is read; any error other than 404, and any feed the launcher would refuse, stops the run in both modes.
4. 404 or a feed without a pd2rx recommendation: a first release, only with --bootstrap true. A feed that recommends
   pd2rx: incremental, and --bootstrap true is refused.
5. Incremental pins the recommended manifest: its size and SHA-256 must match the feed, and its URL is the output
   `previous_manifest` the workflow hands to stage.py --previous-manifest. Nothing here looks at a repository's Latest.

Outputs (GITHUB_OUTPUT): mode=bootstrap|incremental, previous_manifest=<url or empty>. Exit 1 with the fix on any refusal.
Tests: tools/tests/test_release_bootstrap_gate.py, with a fake HTTP layer.
"""
import argparse
import hashlib
import json
import re
import sys
import tomllib
import urllib.error
import urllib.request
from dataclasses import dataclass
from pathlib import Path

MAX_FEED = 1 << 20          # the launcher's feed limit (the toolkit's package_release.MAX_FEED)
MAX_MANIFEST = 64 << 20     # the launcher's schema 4 manifest limit
MAX_RELEASE_JSON = 1 << 20
FEED_SCHEMA = 3
USER_AGENT = "pd2rx-release-bootstrap-gate/1"
TIMEOUT = 60


class GateError(Exception):
    """A refusal: the message names the fix."""


@dataclass
class Decision:
    mode: str                  # "bootstrap" or "incremental"
    previous_manifest: str     # the pinned manifest URL in incremental mode, else ""
    message: str


def urllib_fetch(url: str, limit: int):
    """(status, body up to limit + 1 bytes). An HTTP error status is returned; a network error or timeout raises OSError."""
    req = urllib.request.Request(url, headers={"User-Agent": USER_AGENT, "Accept": "application/json, */*"})
    try:
        with urllib.request.urlopen(req, timeout=TIMEOUT) as r:
            return r.status, r.read(limit + 1)
    except urllib.error.HTTPError as e:
        return e.code, b""


def expected_feed_url(repo: str, tag: str) -> str:
    return f"https://github.com/{repo}/releases/download/{tag}/feed.json"


def check_config(cat: dict) -> None:
    for key in ("feed_url", "feed_repo", "feed_tag"):
        if not cat.get(key):
            hint = (expected_feed_url(cat["feed_repo"], cat["feed_tag"]) if cat.get("feed_repo") and cat.get("feed_tag")
                    else "https://github.com/<feed_repo>/releases/download/<feed_tag>/feed.json")
            raise GateError(f"release.toml [catalog] has no {key}: set it (feed_url must be {hint})")
    want = expected_feed_url(cat["feed_repo"], cat["feed_tag"])
    if cat["feed_url"] != want:
        raise GateError(f"catalog.feed_url is {cat['feed_url']!r} but feed_repo and feed_tag give {want!r}: "
                        "fix feed_url in release.toml (a typo there reads as an empty catalog)")


def _get(fetch, url: str, limit: int, what: str, fix: str):
    try:
        return fetch(url, limit)
    except (OSError, TimeoutError) as e:
        raise GateError(f"could not read {what} ({url}): {e or type(e).__name__}; this is not a first release: "
                        f"{fix}, then rerun") from e


def check_catalog_release(cat: dict, fetch) -> None:
    repo, tag = cat["feed_repo"], cat["feed_tag"]
    url = f"https://api.github.com/repos/{repo}/releases/tags/{tag}"
    create = (f"gh release create {tag} --repo {repo} --prerelease --title \"Catalog\" "
              "--notes \"The shared launcher catalog feed.\"")
    status, body = _get(fetch, url, MAX_RELEASE_JSON, f"the {tag} release of {repo}", "check the network and the repository")
    if status == 404:
        raise GateError(f"the {tag} release of {repo} does not exist or is not public: create it once with `{create}`, "
                        "then rerun (without it a 404 on feed_url cannot be told from a wrong address)")
    if status != 200:
        raise GateError(f"the {tag} release lookup ({url}) answered HTTP {status}: check feed_repo and the network, then rerun")
    try:
        rel = json.loads(body)
    except ValueError:
        rel = None
    if not isinstance(rel, dict):
        raise GateError(f"the {tag} release lookup ({url}) did not answer a release object: rerun, or check feed_repo")
    if rel.get("draft"):
        raise GateError(f"the {tag} release of {repo} is a draft: publish it as a pre-release "
                        f"(`gh release edit {tag} --repo {repo} --draft=false --prerelease`), then rerun")
    if not rel.get("prerelease"):
        raise GateError(f"the {tag} release of {repo} is not a pre-release (it would become that repository's Latest): "
                        f"mark it with `gh release edit {tag} --repo {repo} --prerelease`, then rerun")


def feed_problems(feed) -> list:
    if not isinstance(feed, dict) or feed.get("schema_version") != FEED_SCHEMA or not isinstance(feed.get("products"), list):
        return [f"must be an object {{schema_version: {FEED_SCHEMA}, products: [...]}}"]
    bad, seen = [], set()
    for p in feed["products"]:
        pid = p.get("product_id") if isinstance(p, dict) else None
        if not isinstance(pid, str) or not re.fullmatch(r"[a-z0-9][a-z0-9_-]*", pid):
            bad.append(f"a product has no machine product_id: {p!r}"[:120])
        elif pid in seen:
            bad.append(f"product_id {pid!r} is listed twice")
        seen.add(pid)
    return bad


def read_feed(cat: dict, fetch):
    """The feed dict, or None on HTTP 404. Everything else wrong raises."""
    url = cat["feed_url"]
    fix = "check feed_url and the network"
    status, body = _get(fetch, url, MAX_FEED, "the catalog feed", fix)
    if status == 404:
        return None
    if status != 200:
        raise GateError(f"the catalog feed ({url}) answered HTTP {status}, not 200 or 404: {fix}, then rerun; "
                        "never bootstrap past an error")
    if len(body) > MAX_FEED:
        raise GateError(f"the catalog feed ({url}) is over the launcher's {MAX_FEED} B: the feed is invalid, repair it first")
    try:
        feed = json.loads(body)
    except ValueError as e:
        raise GateError(f"the catalog feed ({url}) is not JSON ({e}): repair feed.json on the {cat['feed_tag']} release first")
    bad = feed_problems(feed)
    if bad:
        raise GateError(f"the catalog feed ({url}) is not a valid feed: " + "; ".join(bad[:5])
                        + f"; repair feed.json on the {cat['feed_tag']} release first")
    return feed


def pinned_manifest(rec, product: str, fetch) -> str:
    """The URL of the recommended manifest after its size and SHA-256 match the feed's pointer."""
    url = rec.get("manifest_url") if isinstance(rec, dict) else None
    size = rec.get("manifest_size") if isinstance(rec, dict) else None
    sha = rec.get("manifest_sha256") if isinstance(rec, dict) else None
    if (not isinstance(url, str) or not url.startswith("https://") or not isinstance(size, int) or isinstance(size, bool)
            or not isinstance(sha, str) or not re.fullmatch(r"[0-9a-f]{64}", sha)):
        raise GateError(f"the feed's recommended {product} entry has no usable manifest_url, manifest_size and "
                        "manifest_sha256: repair the feed first (the previous manifest cannot be pinned)")
    status, body = _get(fetch, url, MAX_MANIFEST, "the recommended manifest",
                        "check that release still exists and is public")
    if status != 200:
        raise GateError(f"the recommended manifest {url} answered HTTP {status}: the feed points at a release that is "
                        "gone or private; restore it or repair the feed, then rerun (never bootstrap over it)")
    if len(body) != size or hashlib.sha256(body).hexdigest() != sha:
        raise GateError(f"the recommended manifest {url} does not match the feed's SHA-256 or size: the release assets "
                        "changed after publication; restore the original or repair the feed, then rerun")
    try:
        man = json.loads(body)
    except ValueError:
        man = None
    if not isinstance(man, dict) or not isinstance(man.get("files"), list) or man.get("product_id") != product:
        raise GateError(f"the recommended manifest {url} is not a {product} release manifest: repair the feed first")
    return url


def decide(cat: dict, bootstrap: bool, fetch, product: str = None) -> Decision:
    product = product or cat.get("product_id") or "pd2rx"
    check_config(cat)
    check_catalog_release(cat, fetch)
    feed = read_feed(cat, fetch)
    rec = None
    for p in (feed or {}).get("products", []):
        if p["product_id"] == product and p.get("recommended"):
            rec = p["recommended"]
    if rec is None:
        why = "the catalog feed.json does not exist yet" if feed is None else f"the catalog feed has no {product} release"
        if not bootstrap:
            raise GateError(f"{why}, so there is no previous manifest: if this is the first {product} release, rerun with "
                            "the bootstrap input set to true; otherwise check feed_url and feed_repo in release.toml")
        return Decision("bootstrap", "", f"first release: {why}; staging builds every pack")
    release_id = rec.get("release_id", "?") if isinstance(rec, dict) else "?"
    if bootstrap:
        raise GateError(f"the catalog already recommends {release_id}: this is not a first release; rerun with the "
                        "bootstrap input set to false")
    url = pinned_manifest(rec, product, fetch)
    return Decision("incremental", url, f"incremental on {release_id}: previous manifest {url} verified by size and SHA-256")


def main(argv=None, catalog=None, http=None) -> int:
    ap = argparse.ArgumentParser(description=__doc__.split("\n")[0])
    ap.add_argument("--bootstrap", default="false", help="true for a first release (the workflow input); default false")
    ap.add_argument("--config", default="release.toml")
    ap.add_argument("--github-output", help="append mode= and previous_manifest= here (GITHUB_OUTPUT)")
    a = ap.parse_args(argv)
    flag = a.bootstrap.strip().lower()
    if flag not in ("true", "false", ""):
        print(f"release bootstrap gate refused: --bootstrap must be true or false, not {a.bootstrap!r}", file=sys.stderr)
        return 1
    try:
        cat = catalog if catalog is not None else tomllib.loads(Path(a.config).read_text(encoding="utf-8"))["catalog"]
        got = decide(cat, flag == "true", http or urllib_fetch)
    except GateError as e:
        print(f"release bootstrap gate refused: {e}", file=sys.stderr)
        return 1
    print(f"release bootstrap gate: {got.message}")
    if a.github_output:
        with open(a.github_output, "a", encoding="utf-8", newline="\n") as f:
            f.write(f"mode={got.mode}\nprevious_manifest={got.previous_manifest}\n")
    return 0


if __name__ == "__main__":
    sys.exit(main())
