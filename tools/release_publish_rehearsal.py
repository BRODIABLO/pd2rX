"""Rehearse the publication of a pd2rX release against the mock GitHub (BRODIABLO/Diablo#1303).

    py -3 tools/release_publish_rehearsal.py --toolkit DIR --work DIR --r1 DIST --r2 DIST --r3 DIST [case ...]

R1 is the packaged first release (bootstrap), R2 an incremental release over it (one changed Cathedral pack), R3 an
incremental release over R2 (a changed shipped default). Each case runs the toolkit's real `publish_assets`,
`publish_feed` and `package_release.read_manifest` and pd2rX's bootstrap gate over `release_mock_github.MockGitHub`: first
release, dry run, a single changed pack, an invalid previous manifest, a missing or corrupt reused pack, partial publication
and retry, a catalog changed by another publisher, an unauthorized token, and release isolation (the launcher's Latest and the
catalog never move, no asset points at PD2R). The launcher's validator is $RESURRECTED_VALIDATE_RELEASE. Nothing leaves the
machine. The result is `publish-cases.json` in --work."""
import argparse
import hashlib
import json
import os
import shutil
import subprocess
import sys
import traceback
import urllib.error
from pathlib import Path

_ap = argparse.ArgumentParser(description=__doc__, formatter_class=argparse.RawDescriptionHelpFormatter)
_ap.add_argument("--toolkit", type=Path, default=Path(os.environ.get("D2R_TOOLKIT", "")), help="the pinned d2rAI-toolkit checkout")
_ap.add_argument("--work", type=Path, required=True, help="folder for the mock GitHub states and the result")
for _n in (1, 2, 3):
    _ap.add_argument(f"--r{_n}", type=Path, required=True, help=f"packaged dist/ of release R{_n}")
_ap.add_argument("--config", type=Path, default=Path(__file__).resolve().parents[1] / "release.toml")
_ap.add_argument("cases", nargs="*", help="case names (default: all)")
ARGS = _ap.parse_args()
Q, TK = ARGS.work.resolve(), ARGS.toolkit.resolve()
DISTS = {1: ARGS.r1.resolve(), 2: ARGS.r2.resolve(), 3: ARGS.r3.resolve()}
for p in (TK / "release", TK, Path(__file__).resolve().parent):
    sys.path.insert(0, str(p))
import github_release as gr  # noqa: E402
import package_release as pr  # noqa: E402
import release_bootstrap_gate as gate  # noqa: E402
import release_config  # noqa: E402
from release_mock_github import MockGitHub  # noqa: E402

PRODUCT, LAUNCHER, CATALOG = "BRODIABLO/pd2rX", "BRODIABLO/resurrected-launcher", "catalog"
cfg = release_config.load(ARGS.config, required=True)
cat = cfg["catalog"]
SHA = "0" * 40  # the source commit the real workflow passes (github.sha)


def dist(n):
    d = DISTS[n]
    assert (d / "release-manifest.json").is_file(), f"{d} is not packaged yet"
    return d


def version_of(d):
    return json.loads((d / "release-manifest.json").read_bytes())["display_version"]


def tag(d):
    return pr.release_tag(version_of(d))


def new_mock(name, base=None):
    root = Q / "mock" / name
    if root.exists():
        shutil.rmtree(root)
    if base:  # a copy of an earlier state, assets hard-linked
        m = MockGitHub.load(Q / "mock" / base).clone(root)
    else:
        m = MockGitHub(root)
        m.seed_release(LAUNCHER, "launcher-v0.2.2", latest=True)    # the signed launcher's Latest, never to move
        m.seed_catalog(LAUNCHER, CATALOG)
    m.save()
    return m


def fetch_of(m):
    def fetch(url, limit):
        try:
            with m.urlopen(url) as r:
                return r.status, r.read(limit + 1)
        except urllib.error.HTTPError as e:
            return e.code, b""
    return fetch


def decide(m, bootstrap):
    return gate.decide(cat, bootstrap, fetch_of(m))


def publish(m, d, **kw):
    log = []
    url = gr.publish_assets(cfg, version_of(d), d, commit=SHA, gh=m.gh, opener=m.urlopen, log=log.append, **kw)
    return url, log


def snapshot(m):
    """What the launcher depends on: its repository's releases and the catalog feed bytes."""
    launcher = {t: (r["draft"], r["prerelease"], r["latest"], None if t == CATALOG else sorted(r["assets"])) for t, r in m.repos.get(LAUNCHER, {}).items()}
    feed = m.release(LAUNCHER, CATALOG)["assets"].get("feed.json")
    return {"launcher": launcher, "feed": feed and feed["digest"]}


def public(m, d):
    r = m.release(PRODUCT, tag(d))
    return bool(r) and not r["draft"] and r["latest"]


def tag_exists(m, n):
    return m.release(PRODUCT, tag(dist(n))) is not None


def refuses(fn, *needles):
    try:
        fn()
    except (gr.PublishFailed, gate.GateError, RuntimeError, ValueError) as e:
        msg = str(e)
        assert all(n in msg for n in needles), f"refused, but not as expected: {msg[:400]}"
        return msg.splitlines()[0][:220]
    raise AssertionError("expected a refusal")


def feed_rec(m):
    f = json.loads(m.asset_bytes(LAUNCHER, CATALOG, "feed.json"))
    return next(p for p in f["products"] if p["product_id"] == "pd2rx")["recommended"]


CASES = {}


def case(fn):
    CASES[fn.__name__] = fn
    return fn


@case
def c1_bootstrap(out):
    m = new_mock("c1")
    d = dist(1)
    out["gate_refuses_without_bootstrap_flag"] = refuses(lambda: decide(m, False), "bootstrap")
    dec = decide(m, True)
    assert dec.mode == "bootstrap" and not dec.previous_manifest
    before = snapshot(m)
    url, log = publish(m, d)
    rel = m.release(PRODUCT, tag(d))
    packs = [n for n in rel["assets"] if n.startswith("pack-")]
    man = json.loads((d / "release-manifest.json").read_bytes())
    assert public(m, d) and len(packs) == 59 == len(man["packs"]), (len(packs), rel["draft"])
    assert sorted(rel["assets"]) == sorted([*packs, "release-manifest.json", "SHA256SUMS"]), sorted(rel["assets"])[:3]
    assert not man.get("archive"), "a complete archive is published"
    assert feed_rec(m)["release_id"] == man["release_id"]
    assert snapshot(m)["launcher"] == before["launcher"], "the launcher repo's releases moved"
    out.update(url=url, packs=len(packs), assets=len(rel["assets"]), feed_recommends=man["release_id"],
               gate_second_bootstrap_refused=refuses(lambda: decide(m, True), "bootstrap"),
               gate_mode_after=decide(m, False).mode)
    m.save()


@case
def c2_dry_run(out):
    m = new_mock("c2", base="c1")
    before = snapshot(m)
    n = len(m.calls)
    url, log = publish(m, dist(2), dry_run=True)
    writes = [c for c in m.calls[n:] if c[1] in ("create", "upload", "edit", "delete-asset")]
    assert not writes and snapshot(m) == before and not tag_exists(m, 2), f"a dry run wrote: {writes[:3]}"
    out["dry_run_log"] = [x for x in log if "packs:" in x or "reused" in x or "dry run" in x][:4]
    out["dry_run_writes"] = 0


def incremental(name, base, n, out, key):
    """Publish dist n over state `base`: only the new packs go up, the reused ones stay on the earlier release."""
    m = new_mock(name, base=base)
    d = dist(n)
    dec = decide(m, False)
    assert dec.mode == "incremental" and dec.previous_manifest.startswith("https://github.com/BRODIABLO/pd2rX/releases/download/v")
    man = json.loads((d / "release-manifest.json").read_bytes())
    mine = [p for p in man["packs"] if f"/{tag(d)}/" in p["archive"]["url"]]
    before = snapshot(m)
    publish(m, d)
    rel = m.release(PRODUCT, tag(d))
    assert sorted(f"pack-{p['content_id']}.7z" for p in mine) == sorted(a for a in rel["assets"] if a.startswith("pack-"))
    assert public(m, d) and feed_rec(m)["release_id"] == man["release_id"]
    assert snapshot(m)["launcher"] == before["launcher"]
    out[key] = {"new_packs": [(p["name"], p["archive"]["size"]) for p in mine], "reused": len(man["packs"]) - len(mine),
                "uploaded_assets": len(rel["assets"]), "release": man["release_id"],
                "previous_manifest_pinned": dec.previous_manifest.rsplit("/", 2)[-2]}
    m.save()


@case
def c3_single_cathedral_pack(out):
    incremental("c3", "c1", 2, out, "r2")


@case
def c4_unchanged_content_new_version(out):
    incremental("c4", "c3", 3, out, "r3")


@case
def c5_invalid_previous_manifest(out):
    m = new_mock("c5a", base="c1")
    rec = feed_rec(m)
    t = "v" + rec["release_id"].removeprefix("pd2rx-")
    m.corrupt(PRODUCT, t, "release-manifest.json")
    out["manifest_bytes_changed"] = refuses(lambda: decide(m, False))
    m = new_mock("c5b", base="c1")
    m.remove_asset(PRODUCT, t, "release-manifest.json")
    out["manifest_missing"] = refuses(lambda: decide(m, False))
    # not JSON, with a matching size and hash (the feed itself vouches for junk)
    m = new_mock("c5c", base="c1")
    junk = b"not json"
    a = m.repos[PRODUCT][t]["assets"]["release-manifest.json"]
    (m.root / "blobs" / a["blob"]).unlink()
    (m.root / "blobs" / a["blob"]).write_bytes(junk)
    a.update(size=len(junk), digest="sha256:" + hashlib.sha256(junk).hexdigest())
    feed = json.loads(m.asset_bytes(LAUNCHER, CATALOG, "feed.json"))
    r = next(p for p in feed["products"] if p["product_id"] == "pd2rx")["recommended"]
    r.update(manifest_size=len(junk), manifest_sha256=hashlib.sha256(junk).hexdigest())
    m.put_asset(LAUNCHER, CATALOG, "feed.json", pr.json_bytes(feed))
    out["manifest_not_json"] = refuses(lambda: decide(m, False))
    out["packager_reader_wrong_hash"] = refuses(lambda: pr.read_manifest(r["manifest_url"], m.urlopen, len(junk), "0" * 64))
    out["feed_503_is_not_a_first_release"] = refuses(lambda: gate.decide(cat, True, lambda url, limit: (503, b"")))
    m = new_mock("c5d", base="c1")
    m.put_asset(LAUNCHER, CATALOG, "feed.json", b'{"schema_version": 99}')
    out["malformed_feed"] = refuses(lambda: decide(m, False))
    assert not tag_exists(m, 2)


@case
def c6_reused_pack_missing_or_corrupt(out):
    d2 = dist(2)
    man = json.loads((d2 / "release-manifest.json").read_bytes())
    victim = next(p for p in man["packs"] if f"/{tag(d2)}/" not in p["archive"]["url"])
    t, name = victim["archive"]["url"].split("/")[-2:]
    for label, act in (("missing", lambda m: m.remove_asset(PRODUCT, t, name)),
                       ("corrupt_same_size", lambda m: m.corrupt(PRODUCT, t, name)),
                       ("truncated", lambda m: m.corrupt(PRODUCT, t, name, keep_size=False))):
        m = new_mock("c6" + label, base="c1")
        act(m)
        before = snapshot(m)
        n = len(m.calls)
        res = {"pack": victim["name"], "refused": refuses(lambda: publish(m, d2), "reused pack")}
        res["writes_before_refusal"] = len([c for c in m.calls[n:] if c[1] in ("create", "upload", "edit")])
        res["tag_created"] = tag_exists(m, 2)
        assert res["writes_before_refusal"] == 0 and not res["tag_created"] and snapshot(m) == before
        out[label] = res


@case
def c7_partial_publication_and_retry(out):
    d2 = dist(2)
    m = new_mock("c7a", base="c1")
    m.fail("release upload", 1)
    before = snapshot(m)
    out["a_failed_upload"] = refuses(lambda: publish(m, d2), "stays a draft")
    assert m.release(PRODUCT, tag(d2))["draft"] and not public(m, d2) and snapshot(m) == before
    _, log = publish(m, d2)
    assert public(m, d2) and any("reusing the existing draft" in x for x in log)
    out["a_retry"] = "draft reused, completed, public"
    m = new_mock("c7b", base="c1")
    m.fail("release edit", 1)
    before = snapshot(m)
    out["b_failed_make_public"] = refuses(lambda: publish(m, d2), "stays a draft")
    assert m.release(PRODUCT, tag(d2))["draft"] and snapshot(m) == before
    publish(m, d2)
    assert public(m, d2) and feed_rec(m)["release_id"].endswith(version_of(d2))
    out["b_retry"] = "draft reused, public, feed merged"
    # c: the product release is public, the feed upload fails: the catalog still names the previous release
    m = new_mock("c7c", base="c1")
    prev = feed_rec(m)["release_id"]
    real = m.gh

    def flaky(args):
        a = [str(x) for x in args]
        if a[:2] == ["release", "upload"] and a[a.index("-R") + 1] == LAUNCHER and Path(a[3]).name == "feed.json":
            m.calls.append(a)
            return subprocess.CompletedProcess(a, 1, "", "HTTP 502: Bad Gateway")
        return real(a)
    m.gh = flaky
    out["c_feed_upload_fails"] = refuses(lambda: publish(m, d2), "feed")
    assert public(m, d2) and feed_rec(m)["release_id"] == prev
    assert "feed.lock" not in m.release(LAUNCHER, CATALOG)["assets"], "the feed lock was left behind"
    m.gh = real
    assert gr.publish_feed(cfg, version_of(d2), d2, gh=m.gh, opener=m.urlopen, log=lambda s: None)
    assert feed_rec(m)["release_id"].endswith(version_of(d2))
    out["c_retry"] = "publish_feed (github_release.py --feed) merged it; lock dropped"


@case
def c8_catalog_changed_by_another_publisher(out):
    d2 = dist(2)
    m = new_mock("c8", base="c1")
    other = {"product_id": "other", "availability": "upcoming"}  # another product another publisher announces
    state = {"fired": 0}

    def intrude(repo, tg, nm, n):
        if repo == LAUNCHER and nm == "feed.json" and n == 2 and not state["fired"]:  # the recheck before the upload
            state["fired"] += 1
            f = json.loads(m.asset_bytes(LAUNCHER, CATALOG, "feed.json"))
            f["products"].append(other)
            m.put_asset(LAUNCHER, CATALOG, "feed.json", pr.json_bytes(f))
    m.on_download(intrude)
    out["refused"] = refuses(lambda: publish(m, d2), "changed while")
    assert state["fired"] == 1
    assert not feed_rec(m)["release_id"].endswith(version_of(d2))
    assert any(p["product_id"] == "other" for p in json.loads(m.asset_bytes(LAUNCHER, CATALOG, "feed.json"))["products"])
    assert "feed.lock" not in m.release(LAUNCHER, CATALOG)["assets"]
    m.download_hooks.clear()
    gr.publish_feed(cfg, version_of(d2), d2, gh=m.gh, opener=m.urlopen, log=lambda s: None)
    feed = json.loads(m.asset_bytes(LAUNCHER, CATALOG, "feed.json"))
    assert feed_rec(m)["release_id"].endswith(version_of(d2)) and any(p["product_id"] == "other" for p in feed["products"])
    out["retry"] = "merged on top of the other publisher's entry, theirs kept"
    m = new_mock("c8b", base="c1")  # another publish holds the lock
    keep = next(iter(m.release(LAUNCHER, CATALOG)["assets"].values()))
    m.release(LAUNCHER, CATALOG)["assets"]["feed.lock"] = dict(keep)
    out["lock_held"] = refuses(lambda: publish(m, d2), "lock")


@case
def c9_unauthorized(out):
    d2 = dist(2)
    m = new_mock("c9a", base="c1")
    m.deny_write(PRODUCT)
    before = snapshot(m)
    out["product_repo_denied"] = refuses(lambda: publish(m, d2), "release create")
    assert not tag_exists(m, 2) and snapshot(m) == before
    m = new_mock("c9b", base="c1")
    m.deny_write(LAUNCHER)
    before = snapshot(m)
    out["catalog_repo_denied"] = refuses(lambda: publish(m, d2), "feed lock")
    assert snapshot(m) == before
    out["product_state_when_catalog_denied"] = "public" if public(m, d2) else "draft"
    out["note"] = ("the workflow's Release token step checks push permission on both repositories before anything is "
                   "downloaded or published, so the second case cannot be reached there")


@case
def c10_isolation(out):
    m = MockGitHub.load(Q / "mock" / "c4")
    feed = json.loads(m.asset_bytes(LAUNCHER, CATALOG, "feed.json"))
    launcher = m.repos[LAUNCHER]
    assert launcher["launcher-v0.2.2"]["latest"] and not launcher["launcher-v0.2.2"]["prerelease"]
    c = launcher[CATALOG]
    assert c["prerelease"] and not c["latest"] and not c["draft"]
    assert set(launcher) == {"launcher-v0.2.2", CATALOG}, set(launcher)
    assert sorted(c["assets"]) == ["feed.json"], sorted(c["assets"])
    urls = []

    def walk(o):
        if isinstance(o, dict):
            [walk(v) for v in o.values()]
        elif isinstance(o, list):
            [walk(v) for v in o]
        elif isinstance(o, str) and o.startswith("http"):
            urls.append(o)
    walk(feed)
    for n in (1, 2, 3):
        walk(json.loads(m.asset_bytes(PRODUCT, tag(dist(n)), "release-manifest.json")))
    bad = [u for u in urls if "synpoox" in u or "pd2-resurrected" in u]
    allowed = ("https://github.com/BRODIABLO/pd2rX/releases/download/",
               "https://github.com/BRODIABLO/resurrected-launcher/releases/download/catalog/")
    out.update(urls_checked=len(urls), urls_to_pd2r=bad, urls_outside_own_repos=sorted({u for u in urls if not u.startswith(allowed)})[:5],
               launcher_latest="launcher-v0.2.2 unchanged", catalog="pre-release, not Latest, only feed.json",
               product_latest=sorted(t for t, r in m.repos[PRODUCT].items() if r["latest"]))
    assert not bad and out["product_latest"] == [tag(dist(3))], out["product_latest"]


if __name__ == "__main__":
    names = ARGS.cases or list(CASES)
    Q.mkdir(parents=True, exist_ok=True)
    path = Q / "publish-cases.json"
    report = json.loads(path.read_text("utf-8")) if path.exists() else {}
    for n in names:
        out = {}
        try:
            CASES[n](out)
            report[n] = {"status": "passed", **out}
        except Exception as e:  # noqa: BLE001
            report[n] = {"status": "FAILED", "error": f"{type(e).__name__}: {e}"[:600], "trace": traceback.format_exc()[-900:], **out}
        print(n, report[n]["status"], report[n].get("error", ""), flush=True)
        path.write_text(json.dumps(report, indent=1, default=str), "utf-8")
