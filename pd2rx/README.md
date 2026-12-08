# pd2rX

pd2rX is Vincent's build of [PD2 Resurrected](https://github.com/synpoox/pd2-resurrected) by synpoox (MIT, see
`LICENSE` and `NOTICE.md`). Everything outside this folder is PD2R's; this folder is pd2rX's own.

Decisions: BRODIABLO/Diablo#838 (map), #828 (layering), #839 (ids), #830 (this register).

## Rules

- **Sync:** `git merge <PD2R release tag>` from the `upstream` remote, never `next`. Update `upstream` in
  `customizations.toml` in the same PR.
- **Tables:** PD2R's committed TSV in `files/data/` is the source. Change existing rows in place; add no rows to a
  numbered table and no string ids (#839). Every change to a PD2R file gets a `[[change]]` entry in
  `customizations.toml`.
- **Own code:** plugins, tools and docs live under `pd2rx/`. Never edit PD2R's `plugin/` or `tools/`.

## Check

```
python pd2rx/tools/check_customizations.py                 # working tree
python pd2rx/tools/check_customizations.py --sync <tag>    # also flag customizations PD2R changed up to <tag>
python -m unittest discover -s pd2rx/tests
```

Exit 0 = clean, 1 = FAIL (a customization was lost, or a row or string id was added), 2 = NEED (PD2R changed a
row or file pd2rX customizes: review before merging).
