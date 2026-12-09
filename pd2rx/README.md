# pd2rX

pd2rX is Vincent's build of [PD2 Resurrected](https://github.com/synpoox/pd2-resurrected) by synpoox (MIT, see
`LICENSE` and `NOTICE.md`). Everything outside this folder is PD2R's; this folder is pd2rX's own.

Decisions: BRODIABLO/Diablo#838 (map), #828 (layering), #839 (ids), #830 (this register).

## Rules

- **Sync:** `git merge <PD2R release tag>` from the `upstream` remote, never `next`. Update `upstream` in
  `customizations.toml` in the same PR.
- **Tables:** PD2R's committed TSV in `files/data/` is the source. Change existing rows in place; add no rows to a
  numbered table and no string ids (#839). Every change to a PD2R file gets a `[[change]]` entry in the register:
  a `kind = "row"` entry per table row, listing every changed column in `cells` (every filled
  column for a row added to a table that is not numbered); a
  `kind = "string"` entry per string, listing every changed field; a `kind = "file"` entry for any other file, new
  files outside `pd2rx/` included. CI fails a change with no entry (BRODIABLO/Diablo#847).
- **Register files:** a PR puts its entries in a new file, `pd2rx/customizations/<topic>.toml` (the entry format is
  in `customizations.toml`'s header). `customizations.toml` holds only `upstream` and that format; never add entries
  to it or to another change's file, so two open PRs never edit the same lines. The check reads every file in the
  folder; ids must be unique across them.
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
