# Skill preview recorder

One command records a skill's preview clip from its scene record on a test slot; another lists the clips that are missing
or old (BRODIABLO/Diablo#1807, parent BRODIABLO/Diablo#1805).

```
python tools/skill_preview_recorder list
python tools/skill_preview_recorder record "Fire Ball" "Frozen Orb" Blizzard --diablo <Diablo checkout>
```

`record` needs Windows, a Python with numpy and Pillow, and a Diablo checkout for the slot tools. It builds pd2rX at `HEAD` (commit the data
first) or at `--ref`, takes the first free slot (`--slot N` picks one), and always closes the slot, also after a failure.
It writes `<skill id>.sprite` and `.lowend.sprite` into the mod's `skillpreviews` panel folder (`CLIPS` in `preview_catalog.py`)
and `scenes/<skill id>.fingerprint`. `--dest DIR` writes both there instead. The run folder (`--out`) keeps a GIF of each
clip and `receipt.json`. A recorder that is killed (not one that fails) cannot close its slot: run
`live_slot.py close --owner <the owner it printed>`, and give a run no shorter time limit than the slot wait.
The same holds for Ctrl+C while the slot is still opening, which the recorder cannot close: release it with
`py -3.12 -B <Diablo checkout>/tools/agent-workflow/live_slot.py close --owner skill-preview-<pid>-<n>`, the name in the
`slot <N> locked by ...` line. With no such line, no slot was taken.
Every input and capture goes through Diablo's `slot_owner.OwnedGame`: when the run no longer holds the slot's lock, the
recorder sends and captures nothing more and prints `STOP` with the slot, its holder and the caller.

`--ref` is refused when its skill, missile or skill description table differs from this checkout's, which the
fingerprint is read from.

A Darker Atmosphere lights Dry Hills like day, and the clips are dark. The run lays two files over the slot's copies: the
checkout's `horror-night/levels.tsv` with Dry Hills' `dark` set to 100, and the lighting file
that dark level shows (Dry Hills uses the Act 2 town's `act2_town_dawn2.json`) with the light and fog values of the look
the first clips were recorded in (`LOOK_VALUES` in `preview_live.py`). `close` puts the slot's files back, and the mod's lighting does not change (BRODIABLO/Diablo#1865).

The loot filter is off for the run, and each later scene leaves the game by Save and Exit: beams and glows on dropped
items, and Recreate Game on a game with effects, have asserted (BRODIABLO/Diablo#1331). If the loader log shows
`ASSERTION`, the recorder stops at once, names the scene and closes the slot; clips already written stay. A slot's crash
gate then refuses the next open until `record` gets `--after-crash "<why>"`.

The recorder pins one map seed through MapSense's seed picker, so a scene meets the same ground every time.
A clip is written only when at least `kills` monsters die inside its time window; a shortfall prints `FAIL` and exits 1.

## Scene record (`scenes/<skill id>.json`)

A scene names a `template` in `scenes/templates/` and states only what differs: `cast` and `clip` merge key by key,
every other key replaces the template's. The scene keys below are fixed; change values, not the format.

| Template | Use for | Kills |
| --- | --- | --- |
| `single` | A missile without splash, one cast a monster | 3 of 3 |
| `splash` | One missile, beam or stream that reaches a small group | 3 of 3 |
| `group` | An area or chaining spell on a pack | 7 of 7 |
| `nova` | A ring around the caster | 6 of 7 (the farthest monster is out of reach) |
| `wall` | Ground fire under a pack | 4 of 7 |
| `buff` | A self cast, then monsters come in; add `then` for melee swings | per scene |
| `movement` | Teleport-like skills: away and back | none |
| `summon` | A summon that fights | 2 of 3 |

| Key | Meaning |
| --- | --- |
| `skill` | The `skill` name in `skills.txt`. |
| `caster` | A save-writer loadout beside this file. Plain gear: no procs, no mercenary. |
| `skill_icon` | Where the skill sits in the right-skill picker, as fractions of the window. |
| `warp` | The caster's step from the Dry Hills waypoint, in subtiles. |
| `setup` | Console lines run before the monsters appear, such as a damage boost. |
| `monster` | Optional `monstats` row instead of the zombie. |
| `monsters` | One offset from the caster per zombie (`monstats` row 941, which drops no loot). |
| `cast` | `at`: an offset from the caster, `centre` for a direct hit on the middle monster, `each` for the monsters in turn, or a list of offsets used in turn. `times`, `gap` (seconds), `hold` (seconds the button stays down, for a stream). |
| `then` | Optional more clicks: the `cast` keys plus `after` (seconds) and `button`. |
| `clip` | `start`: seconds after the first cast. `frames`: at most 40, at 12 a second. |
| `kills` | How many monsters have to die inside the clip. |

The fingerprint covers the skill row, every missile row it reaches, the scene record and the caster loadout. A change to
one of them makes `list` print `WARN stale clip`. It never fails a build.

## Notes for the class tickets

- A new class needs its own caster loadout. One slot run holds one caster; scenes of several casters open one run each.
- A class lane needs: a caster loadout JSON beside this file, one scene record per active skill, and the passive skills'
  icon and text. Every scene boosts the level (`cheat stat item_allskills,17`) and its element's mastery itself; a
  buff with melee swings also needs `cheat easykill 1`.
- After each click the recorder rests the cursor on the caster, so nothing under it shows a label.
- A movement scene is relative to where the caster stands after the last cast.
- A click held over the waypoint, 8 right and 8 up of the caster `(8, -8)`, shows its label. Aim elsewhere.
- Spawned monsters mostly stand still, so a trail or aura scene has to reach them.
- Find `skill_icon` by opening the picker on a slot with that loadout and hovering the icons. It changes when the loadout's
  skill list changes.
- A console stat set by one scene stays on the character for the rest of the run, so each scene states every boost it needs.
- To tune a scene, run `record --scene <file> --dest <scratch dir>` and read the GIF. The run prints where each monster
  stood: the game moves a spawn that would overlap another one.
- The crop leaves out the HUD, the loader's debug text and the plugin buttons. Damage numbers are off for the run.
- Measured 2026-12-26 on the pinned seed: the Dry Hills waypoint is at 5058,4938 and the caster warps to 5050,4946. The
  window point of an offset `(dx, dy)` is `0.5 + 0.015 * (dx - dy), 0.42 + 0.0153 * (dx + dy)`; a click there hits the
  monster. In the 400x224 frame that monster's feet are at `85 + 12 * (dx - dy), 114 + 6.9 * (dx + dy)`. `state` reads monster positions but its `at=` stays `unreadable(not-ready)` for spawned monsters.
- `mspawn` moves a zombie a few subtiles from the asked point, the same way on every run. Fire Ball's splash reached a
  zombie 5 subtiles from the hit and missed one 6 away.
- A scene where monsters must attack the caster states `cheat monfreeze 0` and `god 0` in `setup`, and raises
  `item_maxhp_percent`. Sand raiders (29) and skeleton archers (170) attack; Fallen did not. `cheat stat armorclass,-20000`
  makes more attacks land. Timing differs between runs, so record several takes and keep one.
- Melee, aura, curse, summon, shapeshift, trap and movement scenes may need new record keys.
