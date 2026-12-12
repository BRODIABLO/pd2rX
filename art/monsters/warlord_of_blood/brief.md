name: WarlordOfBlood
unit: warlord_of_blood
project: .
donor: ancientbarb3
size: 1.0
canvas: 320,280
anchor: 160,210
palette: act5
absent: wing, tail
holds: one heavy one-handed sword in right fist, thumb by guard, shield strapped to left forearm with left fist behind boss
rest: sword low outside right boot, tip above floor, shield forward on left, left elbow bent and visor clear

# Warlord of Blood

Create a completely original artistic replacement for the Warlord of Blood (`0n`) in PD2-Resurrected.
## Approved design, 2026-12-11

Direction B — The Vesper Court, with Direction C's sharp angular blade-like horns. Owner decision "B, with the horns of C." Two flat gold-edged black blades rise outwards in a broken V from the temples of the long beaked visor. Preserve B's low rounded right shoulder and high scalloped fan on anatomical left, fluted blackened steel, aged gold edging on every plate, dim crimson eyes and seam light, split torn crimson panels, right tapered broadsword and left eagle heater shield. Use the unarmed front for body generation. Keep equipment separate. The armed hold defines rest and the contact sheets illustrate the timing table below.

## Creative direction
An ancient executioner-king who conquered his kingdom through bloodshed, ultimately becoming an immortal, corrupted warlord. Centuries of warfare have transformed his once-regal armour into a terrifying instrument of intimidation.

He should convey overwhelming physical strength, authority, cruelty and restrained supernatural corruption.
## Visual design
- **Physique:** Towering, heavily armoured humanoid with broad shoulders and imposing proportions.
- **Helmet:** Enclosed angular blackened steel with exactly two horns, worn gold edging and faint crimson eyes deep in the visor.
- **Armour:** Battle-scarred black plate with tarnished gold edging on every piece from helmet through asymmetric pauldrons (left higher), cuirass, gauntlets, tassets, greaves and sabatons. Sparse royal engraving.
- **Equipment:** Heavy one-handed execution sword in the right hand. Formidable shield on left arm with aged gold rim and boss. Keep both shapes clear of waist cloth.
- **Clothing:** Torn crimson ceremonial cloth hanging from the waist, providing contrast and secondary movement.
- **Corruption:** Subtle crimson energy seeping through selected armour seams. His supernatural power should feel contained rather than constantly erupting.
- **Palette:** Black plate, cool iron highlights, deep crimson and aged gold.
## Animation direction

His movements should communicate immense weight, deliberate aggression and centuries of combat experience. Attacks should feel devastating and purposeful, with convincing momentum, strong impact poses and natural recovery.

His idle stance should project confidence and menace rather than uncontrolled rage.

Preserve the existing encounter's animation timing, combat behaviour and phase transitions.
## Artistic requirements
- Match D2R's grounded, dark-fantasy art direction and material quality.
- Maintain a distinctive, recognizable silhouette at normal gameplay scale.
- Ensure readability against the dark environments of Hellcave Fortress.
- Avoid exaggerated World of Warcraft-style proportions, excessive glowing effects or generic fantasy armour.
- Create independently authored artwork without tracing, upscaling or reconstructing the original PD2 sprites.
- Maintain visual consistency between HD and Legacy graphics.
## Production
Follow the `d2r-monster-author` skill from concept through modelling, texturing, rigging, animation, export and in-game integration.

Track the work under #3263. Preserve the existing encounter and gameplay mechanics.


## Rig and hold decision

Keep ancientbarb3 as the export base. Build 95032 fit_r2.json compares seven candidates against all eight modes, two arms and two legs. Five torso LODs, hth, 13 clips and all eight mode states. Hand-fit the leg branches. Use attack2 for missing skill2 and budget four leap slots for three SQ motions. States 15-18 are skill 367 steps 0-3. Rebind as four distinct skills with Blaze and Blink sharing motion. Verify transitions, step indices and skill IDs before export. No leap or neutral SQ in play. The advisor cannot validate these bindings until skills are authored. Keep scale, canvas and anchor provisional.

Use ancientbarb1 as primary motion reference. Native Talic has R_weapon_attach and shield_attach, ten decodable clips including block and whirlwind, only one SQ state and no named skill1/2 clips. Study neutral, walk, attack1/2, block, gethit, whirlwind and death/dead. Retarget by pose and hand-key the shield arm independently. Supplement with colbarbwhirl 1hs_additive_shield, 1hs_block, 1hs_run, 1hs_cast and 1hs_whirlwind (no author body template, missing S1/S2 states). Doomknight1, ancientbarb2 and act5barb1 have no SQ states, skeleton1 only one. Keep hth and TR lit. Seat authored props separately, check sword with grip and gripframes and inspect shield straps, palm contact, horn clearance and rim travel in eight facings. Use smooth HD arcs between locked gameplay samples.

## Encounter and animation contract

Source is the assigned mod worktree. files/data/global/excel/monstats.txt identifies WarlordOfBlood (PD2R 1077, PD2 0x424 per warlord_ai.cpp), BaseId doomknight3, DoomKnight AI, token 0N, speed 9/run 12, delay 8, sight 96. Its MonStatsEx warlordOfBlood in monstats2.txt sets TR lit only, hth, height 3, pixHeight 112, footprint 3 by 3 and eight directions. Keep the exact key WarlordOfBlood in merge/monsters-hd.tsv and files/data/hd/character/monsters.json. Both currently map to doomknight1. Replace only this binding when integrating.

COFs from files/data/global/monsters/0n/cof, eight directions throughout. Frames and events zero-based. Duration in seconds = frames * 256 / (25 * speed). Keep animdata and gameplay unchanged.

|Mode|Frames|Speed|Event|Motion|
|---|---:|---:|---|---|
|NU|8|120|none|Breathe behind the left shield, right blade still beyond boot, eyes level.|
|WL|8|200|none|Plant heels, transfer hips, let the right blade trail while the left shield rides steadily forward.|
|A1|16|256|10 attack 1|Draw sword over right shoulder, open shield left, plant and chop diagonally through frame 10. Brake at knees and recover behind shield. Also Bash.|
|GH|6|256|none|Recoil behind tilting shield, sword trails right, feet fixed. Keep final three samples reversible.|
|S1|16|256|11 missile 2|Brace sword beside right hip, thrust shield boss forward to release on 11, absorb recoil.|
|S2|16|256|11 missile 2|Turn shield edge out and sweep sword up from right hip to release on 11. Arrest torso first.|
|DT|19|256|none|Knees fold, shield rim grounds left, right sword settles outward, shoulder follows, cloth falls.|
|DD|1|256|none|Hold final DT with horns, grounded shield and blade apart.|
|BL inactive|6|168|none|Reserve crossed guard brace if enabled later.|
|S3 inactive|16|256|none|Reserve gathered stance if enabled later.|

BL and S3 are on disk only. SQ is enabled via monseq.txt without its own COF. Never substitute S1 or S2 for the sequence skills. Preserve these exact row orders and event columns, independent of COF markers.

- MonCharge level 1, seq_warlordofbloodcharge, WL 0 2 4 6 1 3 5 7 (event 1 each), then A1 5 6 7 8 9 11 13 14 15 (event 1 at 8). Lead with shield, stream sword back, open shield and drive right cut through contact.
- UberTalicWhirlwind level 15, seq_warlordofbloodwhirlwind, A1 0 through 7, event 1 on 3 and 7. Extend right blade outboard, pull shield close to left ribs and pivot through both contacts.
- UberTalicBlaze level 16 and Blink level 7 share seq_warlordofbloodsc, GH 5 5 4 4 3 3 then A1 3 2 1 0, event 2 at A1 3. Compress behind shield, snap sword outward at release and close guard. Bash level 3 plays A1 directly.
- Verify explicit HD skill states before export. The spec runner reads existing custom states only from the new unit folder. Its neutral SQ fallback alone does not establish these motions.

Hellcave Fortress is PD2R 203 (PD2 182), reached from PD2R 202. levels.txt gives intensity 140, RGB 255/210/210. Keep cool iron planes across the helm, shoulder and blade, readable gold edges and a single large crimson waist mass against warm near-black ground. Preserve the silhouette at 112 px in eight directions, even with no emission. Render Legacy from the same HD master.

Preserve plugin/common/warlord_rules.h and plugin/core-events/maps/warlord_ai.cpp. Nearest live player in level, squared subtile distances. Phase 0 target beyond 700 from centre starts immune blink return. Boss beyond 650 also blinks. Phase 1 beyond 400 blinks, inside holds NU 3-5 frames plus delay and clears immunity when the target returns within 700. Four return blinks take priority, clear immunity and params, then Whirlwind at return point. Beyond 500 use a free point 20 subtiles toward centre. Leave existing combat rolls, movement, target selection and immunity untouched. No new transformation or FX delay.
