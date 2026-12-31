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
   PD2R's loot-filter.dll stays deleted, because pd2rX ships its own, and a conflict that is only that DLL's new hash
   resolves with it. Step 1 has already opened a `loot-filter-update` ticket for each PD2R commit that changes the
   DLL, so its improvements are looked at without holding up the sync.
Every run first opens, updates or closes one `wiki-checking` ticket with the wiki sections main marks "explanation being
checked". A clean or a NEED merge also runs mark_wiki.py, which commits the marks of the sections whose numbers changed
(BRODIABLO/Diablo#2069).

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
import tempfile
import tomllib
from pathlib import Path

import identities
from wiki import content, marks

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
FILTER_DIR = "plugin/loot-filter"
FILTER_DLL = f"{FILTER_DIR}/loot-filter.dll"
FILTER_LABEL = "loot-filter-update"
FILTER_BUILT_FROM = "91c1e075e5d3"   # PD2R's last filter update when pd2rX built its own; later ones get a ticket
FILTER_PIN = re.compile(rb'"loot_filter_(?:sha256|source_commit)": "([0-9a-f]+)"')
MARKS_LABEL = "wiki-checking"
MARKS_TITLE = "Wiki: explanations to check after PD2R syncs"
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


def own_filter() -> bool:
    """True once main ships pd2rX's own loot filter, so PD2R's DLL is deleted there."""
    return run("git", "cat-file", "-e", f"HEAD:{FILTER_DLL}", check=False).returncode != 0


def without_new_pins(theirs: bytes, old_manifest: bytes, new_manifest: bytes) -> bytes:
    """PD2R's file with its filter DLL's new hash and source commit put back to the old ones, so they are no change."""
    old, new = FILTER_PIN.findall(old_manifest), FILTER_PIN.findall(new_manifest)
    for was, now in zip(old, new) if len(old) == len(new) else ():
        theirs = theirs.replace(now, was)
    return theirs


def merge_text(ours: bytes, base: bytes, theirs: bytes) -> bytes | None:
    """git's three-way merge of one file, or None when it conflicts."""
    with tempfile.TemporaryDirectory() as folder:
        paths = [Path(folder, name) for name in ("ours", "base", "theirs")]
        for path, data in zip(paths, (ours, base, theirs)):
            with open(path, "wb") as f:
                f.write(data)
        merged = subprocess.run(["git", "merge-file", "-p", *map(str, paths)], capture_output=True)
    return merged.stdout if merged.returncode == 0 else None


def resolve_filter_pins(files: list[str], base: str, sha: str) -> dict[str, bytes]:
    """The conflicted files whose only conflict is the filter DLL's new hash, merged. Writes nothing."""
    path = "companions/manifest.json"
    manifests = git_bytes("show", f"{base}:{path}"), git_bytes("show", f"{sha}:{path}")
    fixed = {}
    for f in files:
        try:
            ours, old, theirs = (git_bytes("show", f"{ref}:{f}") for ref in ("HEAD", base, sha))
        except subprocess.CalledProcessError:
            continue   # added or deleted on one side
        reverted = without_new_pins(theirs, *manifests)
        if reverted != theirs and (merged := merge_text(ours, old, reverted)) is not None:
            fixed[f] = merged
    return fixed


def rename_mod(data: bytes) -> bytes:
    """PD2R's file with its mod name, in both spellings, renamed to pd2rX's."""
    for name in PD2R_NAMES:
        data = data.replace(name, MOD_NAME)
    return data


def resolve_conflicts(files: list[str], base: str, sha: str, manifest: identities.Manifest | None = None) -> str:
    """Resolve the merge in progress: renamed release files from PD2R's side, pinned tables by regeneration, and
    PD2R's loot filter DLL (with its hash) as deleted. Returns
    "" when it resolved every file, else why it did not (nothing is written then)."""
    if "release.toml" in files:
        return "Reconcile release.toml manually to preserve the Cathedral pack groups"
    try:
        renamed = {f: rename_mod(git_bytes("show", f"{sha}:{f}")) for f in files if f in RENAMED_FILES}
    except subprocess.CalledProcessError:
        return "PD2R deleted a release identity file"
    rest = [f for f in files if f not in renamed]
    drop_dll = FILTER_DLL in rest and own_filter()
    if drop_dll:
        rest.remove(FILTER_DLL)
        merged = resolve_filter_pins(rest, base, sha) if rest else {}
        renamed.update(merged)
        rest = [f for f in rest if f not in merged]
    if rest:
        reason = resolve_identity_conflicts(rest, base, sha, manifest)
        if reason:
            return f"{reason}: {', '.join(rest)}" if drop_dll else reason
    if drop_dll:
        run("git", "rm", "--quiet", "--", FILTER_DLL)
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
    if FILTER_DLL in files and own_filter():
        why += (f"Keep `{FILTER_DLL}` and its hashes deleted: pd2rX ships its own loot filter. What PD2R changed in it has its "
                f"own `{FILTER_LABEL}` ticket and does not hold up this merge.\n\n")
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


def ticket_filter_updates(repo: str, sha: str) -> None:
    """Open one ticket for the PD2R commits that change its loot filter plugin and are in no ticket yet. The range
    starts at a fixed commit, not at the last sync, so a commit a person merged between two runs is still found."""
    if not own_filter():
        return
    log = run("git", "log", "--reverse", "--format=%H%x09%s", f"{FILTER_BUILT_FROM}..{sha}", "--", FILTER_DIR).stdout
    commits = [line.split("\t", 1) for line in log.splitlines()]
    if not commits:
        return
    known = "\n".join(i["body"] for i in gh_json("issue", "list", "--repo", repo, "--state", "all", "--label", FILTER_LABEL,
                                                 "--limit", "1000", "--json", "body"))
    fresh = [(commit, subject) for commit, subject in commits if commit not in known]
    if not fresh:
        return
    # In code marks a subject links no pd2rX issue and pings nobody.
    listing = "\n".join(f"- [{commit[:12]}]({PD2R}/commit/{commit}) `{subject.replace('`', chr(39))}`"
                        for commit, subject in fresh)
    body = (f"PD2R changed its loot filter plugin:\n\n{listing}\n\n"
            "pd2rX ships its own, Ruff Loot Filter, so the sync does not bring these changes. PD2R's profiles, "
            "settings page and other files still arrive with the sync.\n\n"
            "1. Read each commit and its PD2R pull request.\n"
            f"2. Compare `{FILTER_DLL}` before and after each commit with REA; its source is closed.\n"
            "3. Port what does not conflict with ours.\n"
            "4. Before closing, list here what was ported, and what was skipped and why.\n")
    run("gh", "label", "create", FILTER_LABEL, "--repo", repo, "--color", "5319e7", "--force")
    created = run("gh", "issue", "create", "--repo", repo, "--title", f"PD2R loot filter update {fresh[-1][0][:12]}",
                  "--label", FILTER_LABEL, "--body", body)
    print(f"loot filter update: {created.stdout.strip()}")


def open_marks() -> list[dict]:
    """The marks the checked-out tree still shows."""
    return marks.active(marks.load(REPO_ROOT), content.load_corrections(REPO_ROOT / "pd2rx/wiki/corrections"))


def ticket_marks(repo: str) -> None:
    """Keep one ticket listing main's "explanation being checked" sections; close it when none is left."""
    found = open_marks()
    issues = gh_json("issue", "list", "--repo", repo, "--state", "open", "--label", MARKS_LABEL, "--json",
                     "number,title,body")
    existing = [i for i in issues if i["title"] == MARKS_TITLE]
    if not found:
        if existing:
            run("gh", "issue", "close", str(existing[0]["number"]), "--repo", repo, "--comment",
                "No section is marked any more.")
        return
    listing = "\n".join(f"- {m['page']} / {m['section']} (PD2R `{m['upstream']}`)" for m in found)
    body = (f"A PD2R sync changed the numbers of these sections. Both wikis show \"{marks.LABEL}\" on each:\n\n"
            f"{listing}\n\nReread each one. If its text is wrong, correct it in `pd2rx/wiki/corrections/`, which "
            f"removes the mark. If it is right, delete its line from `{marks.FILE}`. See `pd2rx/docs/wiki.md`.")
    if existing:
        if existing[0]["body"].replace("\r\n", "\n").strip() != body:
            run("gh", "issue", "edit", str(existing[0]["number"]), "--repo", repo, "--body", body)
        return
    run("gh", "label", "create", MARKS_LABEL, "--repo", repo, "--color", "fbca04", "--force")
    run("gh", "issue", "create", "--repo", repo, "--title", MARKS_TITLE, "--label", MARKS_LABEL, "--body", body)
    print("wiki marks: opened the ticket")


def main() -> int:
    repo = os.environ["REPO"]
    failed = 0
    try:  # before the merge changes the tree; a ticket that cannot be written never holds up the sync
        ticket_marks(repo)
    except (Exception, SystemExit) as error:
        print(f"::error::wiki marks ticket: {error}")
        failed = 1
    return sync(repo) or failed


def sync(repo: str) -> int:
    """Merge PD2R's `next` and open the pull request."""
    base = tomllib.loads(REGISTER.read_text(encoding="utf-8"))["upstream"]
    run("git", "fetch", "--no-tags", "--quiet", PD2R, PD2R_BRANCH)
    sha = run("git", "rev-parse", "FETCH_HEAD").stdout.strip()
    ticket_filter_updates(repo, sha)   # first: an open sync PR or an up-to-date main must not hide an update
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
    marked = run(sys.executable, "-B", "pd2rx/tools/mark_wiki.py", "--base", "HEAD^1", "--upstream", sha, check=False)
    if marked.returncode == 0:
        run("git", "add", marks.FILE)
    else:  # a wiki that does not build holds the sync for a person
        said = f"{marked.stdout}\n{marked.stderr}".strip().splitlines()[-1:]
        lines = [checked.stdout.rstrip(), "FAIL the wiki does not build:", *said]
        checked = subprocess.CompletedProcess(checked.args, checked.returncode or 1, "\n".join(lines))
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
