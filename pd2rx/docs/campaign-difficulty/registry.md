# Monster registry guide

[Design](README.md) · [Open the 408-row registry](monsters.tsv) · [Role targets](balance.md)

The registry is tab-separated documentation in source order. Join on exact case-sensitive `Id`.
Use `hcIdx` as a drift check. Never use spreadsheet row numbers as game IDs. Each row has one primary role.
An AI identifies the behavior routine. A role selects the tuning policy. A monster tier (champion, unique,
SuperUnique or boss) is separate from both. A revived monster gains no new classification here.

## Coverage at the pinned revision

| Role | Direct campaign lists | Additional | Total | Direct later lists | Standard run mode |
|---|---:|---:|---:|---:|---:|
| Swarmer | 50 | 18 | 68 | 15 | 10 |
| Basic infantry | 56 | 5 | 61 | 21 | 17 |
| Aggressive melee | 48 | 3 | 51 | 15 | 12 |
| Heavy brute | 38 | 5 | 43 | 16 | 0 |
| Physical ranged | 37 | 2 | 39 | 11 | 8 |
| Arcane caster | 74 | 2 | 76 | 23 | 0 |
| Support | 45 | 7 | 52 | 11 | 0 |
| Act boss | 0 | 5 | 5 | 0 | 1 |
| Stationary | 3 | 7 | 10 | 0 | 0 |
| Special | 1 | 2 | 3 | 0 | 0 |
| Total | 352 | 56 | 408 | 112 | 48 |

390 are mobile non-act-boss candidates, 47 of which have standard run mode. The 48th is Diablo, whose
movement remains unchanged. Later lists overlap 112 IDs directly. Another 17 are linked from later roots
without appearing directly. This measures possible reach, including stationary entities. It does not
establish spawn frequency, every runtime path or 129 mobile map monsters.

Since the snapshot, the Dark Elder SuperUnique uses its own `darkelder` row for its HD model. That row keeps
the stats of `zombie5`, so it takes the same changes. The Cow King's `cowking` row stays unchanged, like
`hellbovine`. Neither row is in the registry files.

## Reconstruct the snapshot

1. Read [levels](../../../files/data/global/excel/levels.txt) with PD2R level IDs 1–132 excluding 39
   (Cow Level). Collect nonempty `mon1–25`, `nmon1–25` and `umon1–25`. Exclude ambient `cmon` critters.
   Keep all 352 IDs for review even if a row is not eligible for random selection.
2. Add the [SuperUnique](../../../files/data/global/excel/superuniques.txt) classes at `hcIdx` 0–65
   except the Cow King. These 65 entries refer to 61 classes. 45 entries share 44 area classes, leaving
   17 new classes. Exclude Wisp Boss at 66 from this original campaign set.
3. Add the five named act boss IDs from the balance table, then `bloodraven` and `izual`.
4. For each ID, follow [monstats](../../../files/data/global/excel/monstats.txt) fields `minion1`,
   `minion2` and `spawn`. Join each nonempty `Skill1–8` by exact skill name to
   [skills](../../../files/data/global/excel/skills.txt) and follow `summon`. Iterate distinct IDs until
   no new IDs appear. This adds 32. Preserve parent references, including self-links, without repeated counting.
5. Repeat the link traversal from lists on IDs above 132 to flag possible later-area effects. Resolve
   `MonStatsEx` in [monstats2](../../../files/data/global/excel/monstats2.txt) for every registry ID.

## Reading a row

| Columns | Interpretation |
|---|---|
| Id, hcIdx, BaseId, AI, Role | Source ID, original numeric index, family, routine and approved primary assignment |
| Origin | First matching source in order of area, named, boss, quest, linked |
| AreaPools, LaterPools | Pipe-separated PD2R level ID and list family, such as `4:mon`. Duplicates within a list collapse |
| SuperUnique | Pipe-separated SuperUnique index and internal name. Multiple names may share one class |
| CampaignLinks, LaterLinks | Immediate parent class and source field, such as `overseer1:Skill3`. A Skill field denotes the summon join |
| MonStatsEx, mWL, mRN | Mode row and raw walk/run flags. Empty means no flag |
| Velocity, Run, aidel, aidist | Baseline fields. Delay and distance triples use a dash for a blank |
| RangeRule | `role`, `boss`, `verify named` or `hold`. Apply the rules below |
| Review | Flags for nonrandom rows, unique-list-only references, shared Imp AI, Ancient quests, existing range 60, spawn or exclusivity checks and holds |

### Precedence and scope

- **Hold** the three Crow Nests, six Maggot Eggs, Maggot Queen, Bone Prison, monster Hydra and Baal taunt.
  Preserve their existing behavior. Review the Queen's spawning separately. A nonzero velocity alone does
  not establish movement. Do not give an egg a chase speed.
- **Boss** applies only to the five act bosses. **Verify named** marks 16 mobile candidates absent from
  direct campaign lists. Confirm exclusive named use in presets, ordinary packs, minions and later areas
  before applying 40/44/48. If shared, use role distances. If unresolved, record the gap and avoid an override.
- **Role** covers ordinary, shared and linked classes. Coldcrow and other users of `cr_archer1` keep the
  same ranged targets. The Countess uses her own `countess` row despite sharing a mode row with a Rogue.
  The three Ancients remain quest actors even though they occur in area lists.
- **Nonrandom** flags an absent `isSpawn`, not an exclusion from combat. Check the actual encounter route.
  `umon only` alone is insufficient to infer a normal pack. A later link can refer to an effect or summon.
- **Unlisted routes** need review of [presets](../../../files/data/global/excel/monpreset.txt), placement
  codes, quests, AI spawns, transformations and skills before declaring exhaustive coverage. Check Flying
  Scimitars, Pain Worm variants, nests, tentacles, Baal clone, sarcophagi, traps, catapults and Hydra variants.
  Record evidence or keep them outside the initial diff. Exclude map bosses, Ubers, ambient actors,
  NPCs, hirelings and player-owned summon templates from direct edits.

## Map monsters

[map-monsters.tsv](map-monsters.tsv) holds 344 classes that map levels list or link to, or that a map affix
adds, and the campaign registry does not. 337 are mobile and 7 are held: nests, eggs, towers, tentacles and
sarcophagi. `LaterLinks` names the affix for the five classes that only a `map-glob-add-mon` affix adds.

- `RoleSource` says where the role comes from. `family`: every campaign row with the same `BaseId` and AI has
  that role. `AI`: every campaign row with that AI has it. `assigned`: the six Flying Scimitars, set to Swarmer
  because the campaign registry has none. `hold`: stationary, no change.
- `aidel(H)` and `aidist(H)` are the Hell baseline. The columns are otherwise those of the campaign registry.
- Left out on purpose: the 13 classes of the Pandemonium mini-uber levels (133–135), one of which Uber Diablo
  also summons, the Rathma encounter's own classes (levels 146–148 and 224–226) and `TombBoss`.
  Map bosses are not in the area lists, so they are unchanged too.
- `hellbovine`, which the Bovine affix adds, is also the Secret Cow Level's monster. It is unchanged because
  its walk speed would change there on every difficulty.
- The adds that the Shadow of Mendeln event spawns (`*NihlMinion`) are part of a boss encounter and unchanged.

## Hybrid choices from Q60

Physical ranged covers Quill Rats, Blowgun Fetishes, Blood Raven and throwing Madawc. Wraiths use melee
infantry behavior. Moon Lords, melee Claw Vipers, Talic and Korlic use aggressive melee. Venom Lords and
Frozen Horrors are heavy brutes. Ranged Claw Vipers and Imps use caster targets. Council members and
Sand Maggots provide support. Dolls are swarmers. The role does not change a monster's native AI,
Multishot eligibility, spell damage source or quest identity.
