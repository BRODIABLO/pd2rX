# Deviation list: Data rows

Part of the [deviation list](README.md) index.
<!-- split by docs/deviations/_split.py (#2870) -->

## Data rows

Hook-list rows that need no plugin. Checked in [W3](https://github.com/synpoox/pd2-resurrected/issues/46) (93847, PD2 baseline in `pd2-baseline.json`):

- **Exact by `merge/standins.tsv`**: Monster frenzy (srvdo 109 -> 9, srvst 64 -> 67, by `=`),
  Baal Corpse Explode client start (cltst 82 -> D2R's own blank, past D2R's table end) and the `*12` server hit (D2R's
  own blank or `-`: PD2 reads `*12` as no hit function, and a blank means the same without relying on D2R's parse). The player sees PD2's
  rule, so these are not deviations; only their function numbers differ, and a row in 07 lists those cells for the gate.
- **Equal numbers**: WispBossNova (srvdo 41, cltdo 15) keeps D2R's functions at the same numbers (Royal Fire's 143
  and 83 hold a PD2 branch, so they move: core-rules). The vanilla functions reassigned to other skills keep their numbers; the merge guard passes them.
- **Tables [P3](https://github.com/synpoox/pd2-resurrected/issues/47) merged**, checked against D2R's rows by key (the merge now ships PD2's values in these cells):
  - misc `pSpell` 1-9: 21 rows equal D2R's, 1 PD2-only row uses a value D2R uses. Herb (`hrb`) differs: PD2 9, D2R 10;
    the mod ships PD2's 9, and whether D2R's 9 is the same function is not checked yet ([#3182](https://github.com/synpoox/pd2-resurrected/issues/3182)).
  - properties `func` 3, 8, 22, 24: 35 equal, 63 PD2-only properties use D2R's functions. `fireskill` adds `func2` 3.
  - cubemain `op` 28: PD2's 8 rows set `param` blank, 1 or 2; D2R's 6 rows leave it blank. Same function.
  - itemstatcost `descfunc`: D2R moved nearly every stat to 19, which formats the stat's string itself; PD2 keeps
    0-4, 6-9 and 20. Merged with the strings written for it ([#67](https://github.com/synpoox/pd2-resurrected/issues/67)): see the stat display rows in 03.

