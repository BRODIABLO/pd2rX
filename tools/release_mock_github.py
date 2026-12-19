"""An in-memory GitHub for rehearsing the pd2rX release publication without a network (BRODIABLO/Diablo#1303).

The toolkit's publication (`release/github_release.py`) talks to GitHub through two seams: a `gh` runner (`gh(args)` ->
CompletedProcess) and urllib (`opener`, or `urllib.request.urlopen` in the packager). `MockGitHub` implements both over a
folder, so a rehearsal runs the toolkit's real `publish_assets` and `publish_feed` on a real `dist/` and nothing leaves the
machine:

    mock = MockGitHub(folder)                      # state.json and blobs/ live in `folder`
    mock.seed_catalog("BRODIABLO/resurrected-launcher", "catalog")   # the catalog pre-release, no feed.json yet
    github_release.publish_assets(cfg, version, dist, gh=mock.gh, opener=mock.urlopen, ...)
    mock.install_urlopen()                         # also patches urllib.request.urlopen (the packager reads earlier packs)

Only the gh verbs the toolkit uses are implemented (`release view|create|upload|download|edit|delete-asset`); any other
verb fails, so a toolkit change that needs more shows up as a failed rehearsal, not a silent pass. Faults are explicit:
`deny_write`, `fail`, `on_download`, `corrupt`, `remove_asset`.
"""
from __future__ import annotations

import fnmatch
import hashlib
import io
import json
import os
import re
import shutil
import subprocess
import uuid
import urllib.error
import urllib.parse
import urllib.request
from pathlib import Path

API = re.compile(r"https://api\.github\.com/repos/([^/]+/[^/]+)/releases/tags/([^/?]+)")
DOWNLOAD = re.compile(r"https://github\.com/([^/]+/[^/]+)/releases/download/([^/]+)/([^/?]+)")


def sha256_file(path: Path) -> str:
    h = hashlib.sha256()
    with open(path, "rb") as f:
        for block in iter(lambda: f.read(1 << 22), b""):
            h.update(block)
    return h.hexdigest()


class MockGitHub:
    """Releases of any number of repositories, their assets stored as files under `root/blobs`."""

    def __init__(self, root):
        self.root = Path(root)
        (self.root / "blobs").mkdir(parents=True, exist_ok=True)
        self.repos: dict = {}        # repo -> tag -> {draft, prerelease, latest, target, title, assets{name: {blob, size, digest}}}
        self.write_denied: set = set()  # repositories the token cannot write to
        self.failing: list = []      # [verb prefix, remaining count, stderr]
        self.download_hooks: list = []   # fn(repo, tag, name, count) called before an asset is served by `release download`
        self.calls: list = []        # every gh call, for assertions
        self._hits: dict = {}

    # ------------------------------------------------------------------ state
    def clone(self, root) -> "MockGitHub":
        """A copy of this state in `root` (state.json copied, blobs hard-linked: a link never changes through the copy)."""
        self.save()
        shutil.copytree(self.root, root, copy_function=lambda a, b: shutil.copy2(a, b) if a.endswith(".json") else os.link(a, b))
        return MockGitHub.load(root)

    def save(self) -> None:
        state = {"repos": self.repos, "write_denied": sorted(self.write_denied)}
        (self.root / "state.json").write_text(json.dumps(state, indent=1), "utf-8")

    @classmethod
    def load(cls, root) -> "MockGitHub":
        mock = cls(root)
        state = json.loads((Path(root) / "state.json").read_text("utf-8"))
        mock.repos, mock.write_denied = state["repos"], set(state["write_denied"])
        return mock

    def release(self, repo: str, tag: str):
        return self.repos.get(repo, {}).get(tag)

    def seed_release(self, repo: str, tag: str, *, draft=False, prerelease=False, latest=False) -> dict:
        rel = self.repos.setdefault(repo, {}).setdefault(tag, {"assets": {}})
        rel.update(draft=draft, prerelease=prerelease, latest=latest, target="", title=tag)
        return rel

    def seed_catalog(self, repo: str, tag: str, feed: bytes | None = None) -> dict:
        """The catalog release the owner creates once: public, a pre-release, never Latest."""
        rel = self.seed_release(repo, tag, prerelease=True)
        if feed is not None:
            self.put_asset(repo, tag, "feed.json", feed)
        return rel

    def put_asset(self, repo: str, tag: str, name: str, data: bytes | Path) -> dict:
        blob = self.root / "blobs" / f"{uuid.uuid4().hex[:10]}-{name}"
        if isinstance(data, bytes):
            blob.write_bytes(data)
        else:
            try:
                os.link(data, blob)  # a hard link: a 2.4 GB pack costs no copy
            except OSError:
                shutil.copyfile(data, blob)
        a = {"blob": blob.name, "size": blob.stat().st_size, "digest": "sha256:" + sha256_file(blob), "state": "uploaded"}
        self.repos[repo][tag]["assets"][name] = a
        return a

    def asset_bytes(self, repo: str, tag: str, name: str) -> bytes:
        return (self.root / "blobs" / self.repos[repo][tag]["assets"][name]["blob"]).read_bytes()

    # ------------------------------------------------------------------ faults
    def deny_write(self, repo: str) -> None:
        self.write_denied.add(repo)

    def fail(self, verb: str, times: int = 1, stderr: str = "HTTP 502: Bad Gateway") -> None:
        """Make the next `times` gh calls whose first words start with `verb` ("release upload") fail."""
        self.failing.append([verb, times, stderr])

    def on_download(self, fn) -> None:
        self.download_hooks.append(fn)

    def corrupt(self, repo: str, tag: str, name: str, keep_size=True) -> None:
        """The stored asset's bytes change (one flipped byte; the last byte dropped without keep_size). GitHub reports the
        digest of what it holds, so the recorded digest follows the new bytes: only a comparison with the manifest sees it."""
        a = self.repos[repo][tag]["assets"][name]
        data = bytearray((self.root / "blobs" / a["blob"]).read_bytes())
        data[len(data) // 2] ^= 0xFF
        fresh = self.root / "blobs" / f"{uuid.uuid4().hex[:10]}-{name}"
        fresh.write_bytes(bytes(data if keep_size else data[:-1]))
        a.update(blob=fresh.name, size=fresh.stat().st_size, digest="sha256:" + sha256_file(fresh))

    def remove_asset(self, repo: str, tag: str, name: str) -> None:
        del self.repos[repo][tag]["assets"][name]

    # ------------------------------------------------------------------ gh
    def gh(self, args) -> subprocess.CompletedProcess:
        args = [str(a) for a in args]
        self.calls.append(args)
        done = lambda out="", code=0, err="": subprocess.CompletedProcess(args, code, out, err)  # noqa: E731
        verb = " ".join(args[:2])
        for f in self.failing:
            if f[1] > 0 and verb.startswith(f[0]):
                f[1] -= 1
                return done(code=1, err=f[2])
        if args[0] != "release":
            return done(code=1, err=f"mock gh: {args[0]!r} is not implemented")
        repo = args[args.index("-R") + 1] if "-R" in args else ""
        tag = args[2] if len(args) > 2 and not args[2].startswith("-") else ""
        rels = self.repos.get(repo, {})
        if args[1] in ("create", "upload", "edit", "delete-asset") and repo in self.write_denied:
            return done(code=1, err=f"HTTP 403: Resource not accessible by personal access token ({repo})")
        if args[1] == "view":
            if not tag:  # the repository's Latest release
                tag = next((t for t, r in rels.items() if r["latest"] and not r["draft"] and not r["prerelease"]), "")
            rel = rels.get(tag)
            if not rel:
                return done(code=1, err="release not found")
            fields = args[args.index("--json") + 1].split(",") if "--json" in args else []
            values = {"isDraft": rel["draft"], "isPrerelease": rel["prerelease"], "tagName": tag,
                      "assets": [{"name": n, "size": a["size"], "state": a["state"], "digest": a["digest"]}
                                 for n, a in rel["assets"].items()]}
            q = args[args.index("-q") + 1] if "-q" in args else ""
            lower = lambda v: str(v).lower() if isinstance(v, bool) else str(v)  # noqa: E731
            if q == ".isDraft":
                return done(lower(rel["draft"]) + "\n")
            if q == ".tagName":
                return done(tag + "\n")
            if q.startswith('"\\(.isDraft)'):
                return done(f"{lower(rel['draft'])} {lower(rel['prerelease'])}\n")
            return done(json.dumps({f: values[f] for f in fields}))
        if args[1] == "create":
            if tag in rels:
                return done(code=1, err="HTTP 422: tag already exists")
            rel = self.seed_release(repo, tag, draft="--draft" in args, prerelease="--prerelease" in args)
            rel["title"] = args[args.index("--title") + 1] if "--title" in args else tag
            rel["target"] = args[args.index("--target") + 1] if "--target" in args else ""
            return done(f"https://github.com/{repo}/releases/tag/{tag}\n")
        rel = rels.get(tag)
        if rel is None:
            return done(code=1, err="release not found")
        if args[1] == "upload":
            files = []
            for a in args[3:]:
                if a == "-R":
                    break
                if not a.startswith("--"):
                    files.append(Path(a))
            for f in files:
                if f.name in rel["assets"] and "--clobber" not in args:
                    return done(code=1, err="HTTP 422: Validation Failed (already_exists)")
            for f in files:
                self.put_asset(repo, tag, f.name, f)
            return done()
        if args[1] == "download":
            dest = Path(args[args.index("-D") + 1])
            names = [args[i + 1] for i, a in enumerate(args) if a == "-p"]
            picked = [n for n in rel["assets"] if not names or any(fnmatch.fnmatchcase(n, p) for p in names)]
            if not picked:
                return done(code=1, err="no assets match the file pattern")
            dest.mkdir(parents=True, exist_ok=True)
            for n in picked:
                self._hits[(repo, tag, n)] = self._hits.get((repo, tag, n), 0) + 1
                for hook in self.download_hooks:
                    hook(repo, tag, n, self._hits[(repo, tag, n)])
                shutil.copyfile(self.root / "blobs" / self.repos[repo][tag]["assets"][n]["blob"], dest / n)
            return done()
        if args[1] == "edit":
            if "--draft=false" in args:
                rel["draft"] = False
            if "--prerelease" in args:
                rel["prerelease"] = True
            if "--latest" in args or "--latest=true" in args:
                for other in rels.values():
                    other["latest"] = False
                rel["latest"] = True
            if "--latest=false" in args:
                rel["latest"] = False
            return done()
        if args[1] == "delete-asset":
            if rel["assets"].pop(args[3], None) is None:
                return done(code=1, err="asset not found")
            return done()
        return done(code=1, err=f"mock gh: release {args[1]} is not implemented")

    # ------------------------------------------------------------------ urllib
    def urlopen(self, req, timeout=None):
        """A replacement for urllib.request.urlopen for the release API and public asset downloads."""
        url = req if isinstance(req, str) else req.full_url
        if m := API.fullmatch(url):
            repo, tag = m[1], urllib.parse.unquote(m[2])
            rel = self.release(repo, tag)
            if not rel or rel["draft"]:  # a draft is not visible to an anonymous reader
                raise urllib.error.HTTPError(url, 404, "Not Found", {}, io.BytesIO(b"{}"))
            body = {"tag_name": tag, "draft": rel["draft"], "prerelease": rel["prerelease"], "assets": [
                {"name": n, "size": a["size"], "state": a["state"], "digest": a["digest"],
                 "browser_download_url": f"https://github.com/{repo}/releases/download/{tag}/{n}"}
                for n, a in rel["assets"].items()]}
            return _Response(json.dumps(body).encode())
        if m := DOWNLOAD.fullmatch(url):
            repo, tag, name = m[1], urllib.parse.unquote(m[2]), urllib.parse.unquote(m[3])
            rel = self.release(repo, tag)
            if not rel or rel["draft"] or name not in rel["assets"]:
                raise urllib.error.HTTPError(url, 404, "Not Found", {}, io.BytesIO(b""))
            return _Response((self.root / "blobs" / rel["assets"][name]["blob"]).open("rb"), rel["assets"][name]["size"])
        raise urllib.error.URLError(f"the mock GitHub does not serve {url}")

    def install_urlopen(self) -> None:
        """Patch urllib.request.urlopen for this process (the packager's reads of earlier releases)."""
        urllib.request.urlopen = self.urlopen


class _Response:
    def __init__(self, body, length=None):
        self._body = io.BytesIO(body) if isinstance(body, bytes) else body
        self.status = 200
        self.headers = {"Content-Length": str(length if length is not None else len(body))}

    def read(self, n=-1):
        return self._body.read(n)

    def __enter__(self):
        return self

    def __exit__(self, *exc):
        if hasattr(self._body, "close"):
            self._body.close()
        return False
