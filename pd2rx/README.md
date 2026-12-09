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

A PR that changes pd2rX customizations adds one fragment, `pd2rx/changelog.d/<diablo issue>-<slug>.md`: one plain
player-facing sentence (under about 100 characters) as a `- ` bullet, optionally under a `#### <Category>` heading, the
format of PD2R's `changelog.d/` fragments (details in `pd2rx/changelog.d/README.md`). Never edit PD2R's root
`changelog.d/` or `CHANGELOG.md`. The pd2rX release compiles the fragments into `pd2rx/CHANGELOG.md` (#844).

```
python pd2rx/tools/check_changelog.py --base origin/main   # what pd2rx-ci runs on a pull request
python -m unittest discover -s pd2rx/tests
```

The check diffs the PR (merge base with its base branch, to HEAD). It is a **customization PR**, and needs a new
fragment (the README does not count; the name must match `<n>-<slug>.md`), when it changes a PD2R file that has a
`[[change]]` entry in the register, or any `pd2rx/` file that is not exempt. It is **exempt** when it only changes:
`pd2rx/tools/`, `pd2rx/tests/`, any `*.md` under `pd2rx/`, `pd2rx/customizations.toml`, `pd2rx/changelog.d/`, or files
outside `pd2rx/` that no register entry names (CI workflows, docs; the register check above catches an unregistered
PD2R change). A PD2R sync PR (it moves `upstream` in the register) is exempt: PD2R's changelog covers it. On `push` to
`main` and `workflow_dispatch` there is no base branch, and the check passes. Exit 0 = pass, 1 = FAIL.
