"""Merge PD2R's `next` into pd2rX on a sync branch and open its PR (Diablo ADR 0011, amended 2026-12-09).

    py -3 -B pd2rx/tools/upstream_sync.py

.github/workflows/upstream-sync.yml runs it every three hours on a checkout of main whose credentials can push workflow files,
with GH_TOKEN and REPO set. It runs from main's tree, so it reads the register before the merge changes it.

1. Fetch PD2R's `next`. Stop when main already contains it, or when a sync PR is still open (one at a time).
2. Merge it on `sync/pd2r-<sha12>`. A conflict aborts the merge and opens or updates the `upstream-sync` issue.
   A conflict only in tables that pd2rx/identities.toml pins is regenerated first (identities.regenerate: PD2R's new rows,
   pd2rX's in-place edits, fresh fillers, the pinned rows at their IDs). It never renumbers: when PD2R changed a pinned
   table's columns, row order or a row pd2rX edited, or reached the reserve, the merge aborts and the issue says why.
   Only mod.json can be resolved by renaming. A release.toml conflict needs manual pack reconciliation.
3. Run check_customizations.py --sync <sha> on the merge (it also validates identities.toml), then set the register's `upstream` to <sha> and commit.
   A player-facing file in which the merge adds PD2R's mod name turns a clean check into a NEED, so it never merges on
   green with a PD2Resurrected path pd2rX would miss. So does a merge that changes release.toml's release contract: the
   upload and feed destinations, complete_archive or the pack groups (BRODIABLO/Diablo#1300).
4. Push and open the PR, labelled `upstream-sync`. A clean check (exit 0) also gets the `merge-on-green` label and
   the marker comment, posted with the owner's token, so merge-on-green.yml merges it as a merge commit once
   pd2rx-ci is green. A NEED or FAIL leaves the PR for a person, with the check's output in its body.
"""

from __future__ import annotations

import os
import re
import subprocess
import sys
import tomllib
from pathlib import Path

import identities

REPO_ROOT = Path(__file__).resolve().parents[2]
REGISTER = REPO_ROOT / "pd2rx" / "customizations.toml"
PD2R = "https://github.com/Project-Resurrected/pd2-resurrected"
PD2R_BRANCH = "next"
PREFIX = "sync/pd2r-"
LABEL = "upstream-sync"
MERGE_LABEL = "merge-on-green"
BOT_NAME = "pd2rX upstream sync"
BOT_EMAIL = "upstream-sync@users.noreply.github.com"
UPSTREAM_LINE = re.compile(r'^upstream = "[^"]*"', re.MULTILINE)
# Files whose every pd2rX customization is the mod name (mod-folder-pd2rx.toml), so a conflict resolves by renaming.
RENAMED_FILES = ("mod.json",)
PD2R_NAMES = (b"PD2Resurrected", b"PD2 Resurrected")
MOD_NAME = b"pd2rX"


def branch_for(sha: str) -> str:
    return f"{PREFIX}{sha[:12]}"


def set_upstream(text: str, sha: str) -> str:
    """The register text with `upstream` set to `sha`; line endings and every other line are kept."""
    updated, count = UPSTREAM_LINE.subn(f'upstream = "{sha}"', text, count=1)
    if count != 1:
        raise ValueError("the register has no `upstream = \"...\"` line")
    return updated


def open_sync_prs(prs: list[dict]) -> list[dict]:
    return [pr for pr in prs if str(pr.get("headRefName", "")).startswith(PREFIX)]


def pr_body(sha: str, base: str, code: int, output: str) -> str:
    verdict = {
        0: "Clean: every customization is in place and PD2R touched none of them. It merges on green.",
        1: "**FAIL**: a customization was lost or unregistered. A person resolves it on this branch.",
        2: "**NEED**: PD2R changed customizations pd2rX carries. A person reviews them on this branch.",
    }.get(code, f"The register check exited {code}. A person looks at it.")
    return (f"Merges PD2R `{PD2R_BRANCH}` at [{sha[:12]}]({PD2R}/commit/{sha}) "
            f"([changes since {base[:12]}]({PD2R}/compare/{base}...{sha})) and sets the register's `upstream` to it.\n\n"
            f"{verdict}\n\n"
            "Where PD2R now ships a feature pd2rX carried early, take PD2R's files and delete that feature's register "
            "file (`pd2rx/README.md`, Sync). Land this PR as a merge commit, never a squash.\n\n"
            f"`check_customizations.py --sync {sha[:12]}`:\n\n```\n{output.strip()}\n```\n")


def run(*args: str, check: bool = True, **kwargs) -> subprocess.CompletedProcess:
    result = subprocess.run(args, cwd=REPO_ROOT, capture_output=True, text=True, encoding="utf-8", **kwargs)
    if check and result.returncode != 0:
        raise SystemExit(f"{' '.join(args[:3])} failed ({result.returncode}):\n{result.stderr.strip()}")
    return result


def gh_json(*args: str):
    import json
    return json.loads(run("gh", *args).stdout or "null")


def git_bytes(*args: str) -> bytes:
    return subprocess.run(["git", *args], cwd=REPO_ROOT, capture_output=True, check=True).stdout


def resolve_identity_conflicts(files: list[str], base: str, sha: str, manifest: identities.Manifest | None = None) -> str:
    """Regenerate the conflicted pinned tables for the merge in progress. Returns "" when it resolved all of them,
    else why it did not (nothing is written then). It never renumbers a pinned record."""
    manifest = manifest or identities.load()
    pinned = {f"{identities.EXCEL}/{name}.txt": name for name in manifest.tables()}
    if not files or any(f not in pinned for f in files):
        return "the conflict reaches files that identities.toml does not pin"
    try:
        fixed = {f: identities.regenerate(pinned[f], git_bytes("show", f"{base}:{f}"), git_bytes("show", f"{sha}:{f}"),
                                          git_bytes("show", f"HEAD:{f}"), manifest) for f in files}
    except identities.Refused as error:
        return str(error)
    for f, data in fixed.items():
        (REPO_ROOT / f).write_bytes(data)
        run("git", "add", f)
    return ""


def rename_mod(data: bytes) -> bytes:
    """PD2R's file with its mod name, in both spellings, renamed to pd2rX's."""
    for name in PD2R_NAMES:
        data = data.replace(name, MOD_NAME)
    return data


def resolve_conflicts(files: list[str], base: str, sha: str, manifest: identities.Manifest | None = None) -> str:
    """Resolve the merge in progress: renamed release files from PD2R's side, pinned tables by regeneration. Returns
    "" when it resolved every file, else why it did not (nothing is written then)."""
    if "release.toml" in files:
        return "Reconcile release.toml manually to preserve the Cathedral pack groups"
    try:
        renamed = {f: rename_mod(git_bytes("show", f"{sha}:{f}")) for f in files if f in RENAMED_FILES}
    except subprocess.CalledProcessError:
        return "PD2R deleted a release identity file"
    rest = [f for f in files if f not in renamed]
    if rest:
        reason = resolve_identity_conflicts(rest, base, sha, manifest)
        if reason:
            return reason
    for f, data in renamed.items():
        (REPO_ROOT / f).write_bytes(data)
        run("git", "add", f)
    return ""


def reaches_players(path: str) -> bool:
    """False for docs and tests, which may name PD2R itself."""
    parts = path.split("/")
    return not (path.endswith(".md") or parts[0] == "docs" or "tests" in parts[:-1])


def name_leaks(before: dict[str, int], after: dict[str, int]) -> list[str]:
    """NEED lines for player-facing files in which the merge added PD2R's mod name (counts per file)."""
    return [f"NEED {f}: the merge adds {n - before.get(f, 0)} PD2Resurrected reference(s); rename them to pd2rX "
            "and register them, or confirm they name PD2R itself"
            for f, n in sorted(after.items()) if n > before.get(f, 0) and reaches_players(f)]


def release_contract(text: str) -> dict:
    """The release.toml values that make pd2rX's releases pack-only and name pd2rX's own destinations."""
    cfg = tomllib.loads(text)
    catalog, packs = cfg.get("catalog", {}), cfg.get("packs", {})
    contract = {"github": cfg.get("repos", {}).get("github"), "complete_archive": packs.get("complete_archive"),
                "groups": packs.get("groups", [])}
    contract.update({key: catalog.get(key) for key in ("feed_url", "feed_repo", "feed_tag")})
    return contract


def release_contract_changes(before: str, after: str) -> list[str]:
    """NEED lines for each release-contract value that differs between two release.toml texts. Comments and every
    other table are ignored, so an ordinary PD2R change to release.toml stays quiet."""
    old, new = release_contract(before), release_contract(after)
    lines = [f"NEED release.toml: the merge changes {key} (pd2rX {old[key]!r}, merged {new[key]!r}); keep pd2rX's value "
             "or confirm the change and update the release contract tests"
             for key in ("github", "feed_url", "feed_repo", "feed_tag", "complete_archive") if old[key] != new[key]]
    if old["groups"] != new["groups"]:
        names = lambda groups: [g.get("name") for g in groups]  # noqa: E731
        was = {g.get("name"): g for g in old["groups"]}
        now = {g.get("name"): g for g in new["groups"]}
        detail = [f"added {n}" for n in now if n not in was] + [f"removed {n}" for n in was if n not in now]
        detail += [f"changed {n}" for n in now if n in was and now[n] != was[n]]
        if not detail and names(old["groups"]) != names(new["groups"]):
            detail = ["reordered"]   # a file that moves group changes both packs
        lines.append(f"NEED release.toml: the merge changes the pack groups ({', '.join(detail)}); "
                     "a group that moves or changes repacks its files, so review them against the Cathedral groups")
    return lines


def release_contract_leaks() -> list[str]:
    """release_contract_changes between main (the merge's first parent) and the merge commit."""
    return release_contract_changes(git_bytes("show", "HEAD^1:release.toml").decode("utf-8"),
                                    git_bytes("show", "HEAD:release.toml").decode("utf-8"))


def name_counts(rev: str) -> dict[str, int]:
    found = run("git", "grep", "-c", "-I", "-F", "-e", PD2R_NAMES[0].decode(), "-e", PD2R_NAMES[1].decode(), rev,
                check=False).stdout
    counts = {}
    for line in found.splitlines():
        path, _, n = line.removeprefix(f"{rev}:").rpartition(":")
        counts[path] = int(n)
    return counts


def report_conflict(repo: str, sha: str, files: list[str], reason: str = "") -> None:
    title = "PD2R sync: merging next conflicts"
    listing = "\n".join(f"- `{f}`" for f in files)
    why = f"Identity regeneration refused: {reason}\n\n" if reason else ""
    body = (f"Merging PD2R `{PD2R_BRANCH}` at [{sha[:12]}]({PD2R}/commit/{sha}) into main conflicts in:\n\n{listing}\n\n{why}"
            f"Resolve it on a `{branch_for(sha)}` branch (`pd2rx/README.md`, Sync) and open the PR with `Closes` this "
            "issue. Each scheduled sync updates this issue until then.")
    issues = gh_json("issue", "list", "--repo", repo, "--state", "open", "--label", LABEL, "--json", "number,title")
    existing = [i for i in issues if i["title"] == title]
    if existing:
        run("gh", "issue", "edit", str(existing[0]["number"]), "--repo", repo, "--body", body)
        print(f"conflict: updated issue #{existing[0]['number']}")
    else:
        run("gh", "issue", "create", "--repo", repo, "--title", title, "--label", LABEL, "--body", body)
        print("conflict: opened an issue")


def main() -> int:
    repo = os.environ["REPO"]
    base = tomllib.loads(REGISTER.read_text(encoding="utf-8"))["upstream"]
    run("git", "fetch", "--no-tags", "--quiet", PD2R, PD2R_BRANCH)
    sha = run("git", "rev-parse", "FETCH_HEAD").stdout.strip()
    if run("git", "merge-base", "--is-ancestor", sha, "HEAD", check=False).returncode == 0:
        print(f"up to date: main contains PD2R {PD2R_BRANCH} {sha[:12]}")
        return 0
    waiting = open_sync_prs(gh_json("pr", "list", "--repo", repo, "--state", "open", "--json", "number,headRefName"))
    if waiting:
        print(f"skipped: sync PR #{waiting[0]['number']} is still open")
        return 0

    for name, color in ((LABEL, "0e8a16"), (MERGE_LABEL, "1d76db")):
        run("gh", "label", "create", name, "--repo", repo, "--color", color, "--force")
    branch = branch_for(sha)
    run("git", "config", "user.name", BOT_NAME)
    run("git", "config", "user.email", BOT_EMAIL)
    run("git", "switch", "--quiet", "-C", branch)
    merged = run("git", "merge", "--no-ff", "--no-edit", "-m", f"Merge PD2R {PD2R_BRANCH} {sha[:12]} into pd2rX", sha,
                 check=False)
    if merged.returncode != 0:
        files = run("git", "diff", "--name-only", "--diff-filter=U").stdout.split()
        reason = resolve_conflicts(files, base, sha)
        if reason:
            run("git", "merge", "--abort")
            report_conflict(repo, sha, files, reason)
            return 0
        run("git", "commit", "--quiet", "--no-edit")

    checked = run(sys.executable, "-B", "pd2rx/tools/check_customizations.py", "--sync", sha, check=False)
    leaks = name_leaks(name_counts("HEAD^1"), name_counts("HEAD")) + release_contract_leaks()
    if leaks:
        code = checked.returncode or 2
        checked = subprocess.CompletedProcess(checked.args, code, "\n".join([checked.stdout.rstrip(), *leaks]))
    raw = REGISTER.read_bytes().decode("utf-8")
    REGISTER.write_bytes(set_upstream(raw, sha).encode("utf-8"))
    run("git", "commit", "--quiet", "-am", f"chore(pd2rx): register PD2R {PD2R_BRANCH} {sha[:12]} as upstream")
    run("git", "push", "--quiet", "--force", "origin", f"HEAD:refs/heads/{branch}")

    title = f"chore(pd2rx): merge PD2R {PD2R_BRANCH} {sha[:12]}"
    labels = [LABEL] + ([MERGE_LABEL] if checked.returncode == 0 else [])
    created = run("gh", "pr", "create", "--repo", repo, "--base", "main", "--head", branch, "--title", title,
                  "--label", ",".join(labels), "--body", pr_body(sha, base, checked.returncode, checked.stdout))
    url = created.stdout.strip().splitlines()[-1]
    if checked.returncode == 0:
        head = run("git", "rev-parse", "HEAD").stdout.strip()
        run("gh", "pr", "comment", url, "--body", f"Register check clean.\n\nmerge-on-green: {head}")
    print(f"opened {url} (register check exit {checked.returncode})")
    return 0


if __name__ == "__main__":
    sys.exit(main())
