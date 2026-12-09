# pd2rX

pd2rX is Vincent's build of [PD2 Resurrected](https://github.com/synpoox/pd2-resurrected) by synpoox (MIT, see
`LICENSE` and `NOTICE.md`). Everything outside this folder is PD2R's; this folder is pd2rX's own.

Decisions: BRODIABLO/Diablo#838 (map), #828 (layering), #839 (ids), #830 (this register).

## Rules

- **Sync:** `git merge <PD2R release tag>` from the `upstream` remote, never `next`. Update `upstream` in
  `customizations.toml` in the same PR.
- **Tables:** PD2R's committed TSV in `files/data/` is the source. Change existing rows in place; add no rows to a
  numbered table and no string ids (#839). Every change to a PD2R file gets a `[[change]]` entry in
  `customizations.toml`: a `kind = "row"` entry per table row, listing every changed column in `cells` (every filled
  column for a row added to a table that is not numbered); a
  `kind = "string"` entry per string, listing every changed field; a `kind = "file"` entry for any other file, new
  files outside `pd2rx/` included. CI fails a change with no entry (BRODIABLO/Diablo#847).
- **Own code:** plugins, tools and docs live under `pd2rx/`. Never edit PD2R's `plugin/` or `tools/`.

## Check

```
python pd2rx/tools/check_customizations.py                 # working tree
python pd2rx/tools/check_customizations.py --sync <tag>    # also flag customizations PD2R changed up to <tag>
python -m unittest discover -s pd2rx/tests
```

Each run diffs the tree against the `upstream` tag (or the `--sync` tag) and names every changed row, string or file
outside `pd2rx/` that no entry covers.

Exit 0 = clean, 1 = FAIL (a customization was lost or unregistered, or a row or string id was added), 2 = NEED (PD2R changed a
row or file pd2rX customizes: review before merging).

## Player changelog

pd2rX keeps its own player changelog, `pd2rx/pd2rXChangelog.md`, apart from PD2R's root `CHANGELOG.md` and
`changelog.d/` (never edit those). The file is newest first with a `## Unreleased` section on top; nobody edits it by
hand. Naming `## Unreleased` after a version at release belongs to BRODIABLO/Diablo#844.

**Fragment format.** A PR that changes what the player sees adds one fragment, `pd2rx/changelog.d/<diablo issue>-<slug>.md`
(lower case, digits, hyphens): an optional `#### <Category>` heading and one plain player-facing sentence under about
100 characters as a `- ` bullet. This is the format of PD2R's `changelog.d/` fragments; details and an example are in
`pd2rx/changelog.d/README.md`.

**The check.** `pd2rx-ci` runs `python pd2rx/tools/check_changelog.py --base origin/<base>` on a pull request: it diffs
the PR (merge base to HEAD) and fails a *customization PR* that adds no new fragment (the README does not count; the
name must match `<n>-<slug>.md`). A PR is a customization PR when it changes
- a PD2R file with a `[[change]]` entry in the register, read from the base and the PR head together, so a PR that
  removes a customization counts too; or
- any `pd2rx/` file that is not exempt.

It is **exempt** when it only changes files that reach no player: under `pd2rx/`, `pd2rx/tools/`, `pd2rx/tests/`,
`pd2rx/changelog.d/`, any `*.md` and `pd2rx/customizations.toml`; outside `pd2rx/`, anything under `.github/`,
`tools/` or `docs/` and any `*.md` (CI workflows, PD2R tooling, docs, even when registered), plus any file no register
entry names (the register check above catches an unregistered PD2R change). A PD2R sync PR (it moves `upstream` in the
register) is exempt: PD2R's changelog covers it. On `push` to `main` and `workflow_dispatch` there is no base branch,
and the check passes. Exit 0 = pass, 1 = FAIL.

**The fold.** The `fold-changelog` job of `pd2rx-ci` runs on every push to `main`, on the `pd2rx` runner, never on PR
code (no checkout `ref:`; job-level `contents: write`, the file's top level stays read-only). It runs `python pd2rx/tools/fold_changelog.py`: each fragment goes to the top of its
category under `## Unreleased` (a bullet with no heading goes under `Changes`, a bullet already listed is skipped), the
fragment is deleted, and the workflow commits the result to `main` with `github.token` (`contents: write`, which starts
no further workflow). It commits only when a fragment was folded. Its own concurrency group serializes folds and the push is retried after a pull with rebase. A
malformed fragment stops the fold before anything is written; fix it by hand on `main`.

```
python pd2rx/tools/check_changelog.py --base origin/main   # what pd2rx-ci runs on a pull request
python pd2rx/tools/fold_changelog.py --dry-run             # print the folded changelog, change nothing
python -m unittest discover -s pd2rx/tests
```
