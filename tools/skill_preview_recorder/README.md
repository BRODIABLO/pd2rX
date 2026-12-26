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
`--ref` is refused when its skill, missile or skill description table differs from this checkout's, which the
fingerprint is read from.

The recorder pins one map seed through MapSense's seed picker, so a scene meets the same ground every time.
A clip is written only when at least `kills` monsters die inside its time window; a shortfall prints `FAIL` and exits 1.

## Scene record (`scenes/<skill id>.json`)

| Key | Meaning |
| --- | --- |
| `skill` | The `skill` name in `skills.txt`. |
| `caster` | A save-writer loadout beside this file. Plain gear: no procs, no mercenary. |
| `skill_icon` | Where the skill sits in the right-skill picker, as fractions of the window. |
| `warp` | The caster's step from the Dry Hills waypoint, in subtiles. |
| `setup` | Console lines run before the monsters appear, such as a damage boost. |
| `monsters` | One offset from the caster per zombie (`monstats` row 941, which drops no loot). |
| `cast` | `at`: an offset from the caster, or `centre` for a direct hit on the middle monster. `times` and `gap` (seconds). |
| `clip` | `start`: seconds after the first cast. `frames`: at most 40, at 12 a second. |
| `kills` | How many monsters have to die inside the clip. |

The fingerprint covers the skill row, every missile row it reaches, the scene record and the caster loadout. A change to
one of them makes `list` print `WARN stale clip`. It never fails a build.

## Notes for the class tickets

- A new class needs its own caster loadout. One slot run holds one caster; scenes of several casters open one run each.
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
- Melee, aura, curse, summon, shapeshift, trap and movement scenes may need new record keys.
