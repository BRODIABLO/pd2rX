# Implementation plan

[Design](README.md) · [Targets](balance.md) · [Registry guide](registry.md) · [Checks](validation.md)

This plan describes future work. The documentation package makes no gameplay changes. No generated patch,
new numbered row, new string, DLL, launcher setting, save migration or separate profile is planned.

## 1. Reconcile the baseline

Start in the maintained pd2rX worktree. Read its current rules and [customization contract](../../README.md).
Compare table identities, role inputs, spawn links, modes and target fields to the pinned snapshot before editing.
Keep unrelated work intact. Review any upstream difference by field. Never restore a whole donor row or reapply
a delta to a previously tuned value. Use the registry to account for every ID as changed, already meets target,
protected, held or unresolved. Record which behavior could not be expressed.

Resolve campaign and later routes as in the registry guide. Inspect existing rule overrides and quest-specific
behavior, especially resurrection, summons, Revive and named encounters. For ambiguous new classes, obtain a
role decision before inclusion. Keep separate evidence for area references, runtime spawns and observed behavior.

## 2. Prepare a reviewed cell diff

Use the Diablo workspace TSV reader and writer. Verify byte-exact round trips, unique keys, CRLF, column counts,
header spelling, row order, empty fields and final newline. Keep the original baseline and an old/new cell list.
Use exact case for `Id` and table headers. Resolve any missing or duplicate key before applying a change.

| Slice | Allowed target | Expected evidence |
|---|---|---|
| Random uniques | `monumod.txt` IDs 25–27, 29, 30 | 9 changed weights at baseline |
| Elite offense | Same table, IDs 10–15 | 6 changed constants with matching descriptions |
| Global skills | `difficultylevels.txt` Hell | 1 changed cell |
| Movement and awareness | `monstats.txt` mobile rows | Mode checks, shorter effective delays, distance precedence and exact boss overrides |
| Combat decisions | Same table, verified AI parameters | Decision branch and current values, preserved special conditions, evidence for every field |
| Physical attacks | Same table, active direct attack coefficients | Source-to-attack trace and rounded paired minima and maxima |

Limit gameplay changes to those three tables. A chapter of this plan is not permission to change a fourth
table. If a target needs other assets or native code, document the gap and seek a separate decision.

## 3. Trace attacks and decisions

For each changed AI use the workspace's pinned monster AI routine reference and current source values.
Verify the active attack and animation, `Skill1–8`, skill modes, levels, `MissA1`, `MissA2`, skill missiles,
secondary missiles and [missiles](../../../files/data/global/excel/missiles.txt) damage inheritance.
Check server authority and existing plugin overrides. Avoid changing a player skill to balance a monster.
A lower delay does not guarantee a shorter scripted wait or a higher casting rate.

Start with a contrasting sample before expanding to the full registry. Include `skeleton2`, `goatman1`,
`quillrat2`, `batdemon3`, `cr_archer1`, a caster, a support, a brute, a named-only candidate and the five bosses.
Use the same validated transformation on the remaining eligible rows. Do not overwrite firing ranges, curse
checks, fuse lengths or skill timers just because their numbers resemble percentages.

## 4. Integrate and qualify

Record future PD2R table edits through the register described in the pd2rX README. Use a dedicated campaign
fragment under `pd2rx/customizations/`, one row entry per changed row with exact cells and rationale.
Check existing owners first. Keep the upstream pointer, identities, protected records and unrelated fragments
intact. Documentation inside `pd2rx/` does not create a PD2R customization entry.

Run the [validation plan](validation.md) on the correct target worktree. Report offline checks separately from
gameplay. Deployment, game startup, Git delivery and publication require separate authorization.

## 5. Rollback

Retain independently reversible cell groups for weights, elite constants, global skill bonus, movement,
AI decisions, physical damage and bosses. Revert only cells still matching the candidate and reconcile their
register entries. Investigate any intervening changes. Recheck protected values, references, checkout diff and
the failing scenario. Restore any separately authorized test runtime through its own backup procedure. A source
revert alone cannot establish the state of a persistent Revive or an installed game.
