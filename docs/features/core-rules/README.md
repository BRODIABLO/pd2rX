# core-rules hook list

One row per engine rule (see `GLOSSARY.md`). Hand-edited. Built by research ticket [#19](https://github.com/synpoox/pd2-resurrected/issues/19); method, evidence and open questions are in
[docs/features/core-rules-inventory.md](../core-rules-inventory.md).

Columns:

- **PD2 source**: table column and value (`srvdo` = skills `srvdofunc`, `cltdo` = `cltdofunc`, `srvst`/`cltst` = start functions,
  `prg` = `srvprgfunc1-3`/`cltprgfunc1-3` (`srvprg`/`cltprg` for one side), `shit`/`chit` = missiles `pSrvHitFunc`/`pCltHitFunc`, `sdo`/`cdo` = missiles
  `pSrvDoFunc`/`pCltDoFunc`, `dmg` = `pSrvDmgFunc`), or the DLL source for server rules.
- **Bucket**: (a) data only, (b) D2RLoader service, (c) native hook, (d) UI rebuild, (e) cut.
- **D2R slot**: PD2's number where that slot is free in D2R. `->` marks a re-map (collision or past the table end), logged here.
  Slots 191+ need the srvdofunc overflow table (plumbing, see the research file, Q1).
- **RVAs**: names only; the values live in the per-build header. `?` = not located yet.
- **Tier**: Exact or Function-equivalent (glossary).
- **Size**: sessions. S under 1, M 1-2, L 3+. Every size here is an estimate from the spike, not measured.
- **Status**: `spiked` (proven in a spike), `open` (to build), `verify` (a value inside D2R's range, or a rule whose effect is not
  yet confirmed: treat as different from D2R until checked), `data` (no plugin code expected; listed so the check is not lost),
  `unreachable` (no row reaches it in play; not added to the deviation list), `cut`.
- **Work item**: the build slice that carries the row (see Work items below); empty = after the alpha 0.1.0 cut (in the alpha), in the order
  below. map system rows name their `MS` work item from [map-system.md](../map-system.md), whose map-only code lives in `core-events`; uber boss rows name their `UB` work item from [uber-bosses.md](../uber-bosses.md); item rule rows name their `IR` work item from [item-rules.md](../item-rules.md); `later release` rows wait for multiplayer.
- **Test**: the log assertion the `tests/game/` check makes. Expected values come from PD2's data unless noted.

<!-- split by docs/features/core-rules/_split.py (#2867) -->
## Sections

- [Work items](work-items.md)
- [Skill functions (server and client halves), Amazon](skill-functions-amazon.md)
- [Skill functions (server and client halves), Sorceress](skill-functions-sorceress.md)
- [Skill functions (server and client halves), Necromancer](skill-functions-necromancer.md)
- [Skill functions (server and client halves), Paladin](skill-functions-paladin.md)
- [Skill functions (server and client halves), Barbarian](skill-functions-barbarian.md)
- [Skill functions (server and client halves), Druid](skill-functions-druid.md)
- [Skill functions (server and client halves), Assassin](skill-functions-assassin.md)
- [Skill functions (server and client halves), monsters and shared](skill-functions-shared.md)
- [Start functions shared by several skills](start-functions.md)
- [Missile functions](missile-functions.md)
- [Item events and item rules](item-rules.md)
- [Hot-path log lines (#1609)](hot-path-log-lines.md)
- [Cube ops](cube-ops.md)
- [Server rules from the DLL triage, part 1 of 2](server-rules-1.md)
- [Server rules from the DLL triage, part 2 of 2](server-rules-2.md)
- [Splash tier 1 unlock (pd2rX)](splash-unlock.md)
