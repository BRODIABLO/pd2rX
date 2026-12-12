# Zhar the Mad (synpoox/pd2-resurrected#3188): provenance

Toolkit: `$PYTHONPATH` at `b57ca84122c6800db529dfc7c61f70af83b89df7`
(latest origin/main, per the owner's 2026-12-10 rule). Mod worktree branch `feat/3188-zhar-art` at origin/next
`cfba4c32`; no repo edits in the concept phase.

## Concept phase (2026-12-10, session pd2-resurrected-340)

### Spec

`author run <work> --only spec` -> `monster.json`, gate ok (`state.json`). Read from the mod's own tables and `$4` COFs:
token `$4`, wclass `hth`, unit `zhar` (folder `hd/character/enemy/zhar`), donor `summoner`, scale 1.0.
NU 8f/168; A1 14f/200 events {7:1}; S1 10f/168 {7:2}; S2 14f/200 {7:2}; DT 23f/168; DD 1f/256. Matches the
runtime contract on origin/next exactly; no `skills` (Zhar has no sequence-mode skill states). Nothing in the
encounter (monstats, skills, COFs) changes.

### Donor choice: summoner

`donor_report.json` (advisor with `--requirements monster.json --chain arm=2 --chain leg=2`, extract
`$M3D_WORK/cache/casc/95032`). Candidates missing from the CASC cache were fetched into it first
(unit JSON, state machine, skeleton, `combined.animations`, LOD models). `baal` and `skeleton_mage` have no HD unit
JSON under those names (not inspectable).

| Candidate | Mode states | Clips missing from the file | Advisor shortfall | Notes |
|-|-|-|-|-|
| summoner | all 6 | attack1, skill2 | 1 | Zhar's own BaseId; robed caster; sleeve chains (`sleeve_*`), `pauldron_L/R`, `staff_M` on the right arm; LOD 0-3 |
| cantor1 | all 6 | skill2 | 1 | Zakarum priest robe (`robe_bck`), no staff joint |
| councilmember1 | all 6 | skill2 | 1 | robed, one back cloth chain, no staff joint |
| diablo | all 6 | none | 0 | the only full cover, but a horned digitigrade demon rig (263 bones): wrong body |
| unraveler1, radament | all 6 | skill1, skill2 | 0 | mummy rigs, no robe or staff chains |
| andariel, mephisto, zealot1, izual, vampire1, fallenshaman1, megademon1 | all 6 | 1-2 | 0-1 | wrong silhouette (spider legs, no legs, armour, wings) or leg shortfall |

Why summoner: the silhouette is the brief's (tall robed caster holding a tall staff in the right hand), it is Zhar's
current BaseId, and its rig already has the parts the design needs: right-arm `staff_M` joint for the staff,
`pauldron_L/R` joints for the angular shoulder pieces, sleeve chains for the wide sleeves. Its native `neutral`,
`skill1`, `death`, `dead` and `cast` give HD-quality motion references.

The T-pose (docs/research/hd/zhar-missiles-hd.md) comes from summoner's file lacking `attack1` and `skill2`. The HD
export (`author.py` hd export, "a mode clip the donor's file has no slot for ... carried in a spare slot, its state
bound to it") hosts every missing mode clip in a donor slot that is not an authored clip, alias key or mode clip,
then rebinds that mode's state. For summoner that is `cast`, `walk` and `gethit` (3 spares for 2 clips). The
advisor counts a shortfall of 1 because it reserves alias values (`walk`, `gethit`) even though WL and GH are off
for Zhar (Velocity 0, mGH off), so those slots are free in practice. Reported to the orchestrator as an advisor and
exporter mismatch (not a blocker). The rig phase must confirm in the export report that `attack1` and `skill2` land
in spare slots and that the A1 and S2 states bind to them.

Other donor facts: summoner has native LODs 0-3 only (LOD 4 reuses an earlier model per the advisor note).

### Images (codex adapter, `gen doctor`: codex usable and selected)

Every sheet has its `<name>.png.json` (thread, prompt, refs, sha256) next to it in `concept/`.

| Sheet | How | Revisions |
|-|-|-|
| front.png | prompt (drafts/front_prompt.txt) | 1: first pass had no hood and faint eyes (`drafts/front_v1.png`); `--init` revision added the recessed hood and the violet-white eye glow, nothing else changed |
| side.png | `--ref front.png` | 1: first pass was mirrored (faced right while showing the right hip seals and staff on the near side, `drafts/side_v1.png`); regenerated from his right side facing left |
| back.png | `--ref front.png` | 1: first pass put the chest chains and pendant on his back (`drafts/back_v1.png`); `--init` revision removed them |
| threequarter.png | `--ref front.png` | none |
| hold.png | `--ref front.png` | none: staff upright in the right hand only, grip at shoulder height, butt beside the right foot, left hand empty and splayed |
| pose_a1.png | `--ref front.png` | none: two-handed overhead strike, crystal hitting the ground front-right at the hit frame |
| pose_s1.png | `--ref front.png` | none: release contortion, head thrown back, left arm flung out with shadow wisps, staff kept upright |
| pose_s2.png | `--ref front.png` | none: staff thrust with the crystal at the target, left palm shoved forward, torso pitched forward |
| head.png, staff.png | `--ref front.png` | none (close-ups for mesh generation) |
| readability.png | no prompt: `src/readability.py` (copy of the mod's `art/monsters/lucion/src/readability.py`) | front cut and scaled to the native height x 1.0 (132 px) beside `assetkit.view render hd/character/enemy/summoner.json --mode nu` at 1x (`ref/summoner_nu_k0.png`), ground #1b1b1e, 1x and 3x nearest |

### Notes for later phases

- The concept is darker overall than the native summoner at game size (deep violet and black against #1b1b1e).
  Staff, crystal glow, hood and the two raised shoulder flares still read at 1x. The texture phase should calibrate the
  violet and gold values against the native so the robe does not sink into the ground.
- The poses show boots under the robe in A1 and S2. The body has legs under the floor-length robe; only the hem
  needs to read.
- The staff in the turnaround is about 1.15-1.2x Zhar's height. Summoner's native staff is about his height, so
  the staff prop (`staff_M`) needs to be lengthened in the rig fit.

## Concept Round 2 (2026-12-10): even shoulderpads

Owner (verbatim): "I want the shoulderpads even on both sides. They should both be raised upwards; like the current left
shoulderpad: .ao/attachments/attachment-5c9d76969da1299cbf7b19e2267d7f30.png" and "Approved afterwards."
Reference crop: `ref/owner_shoulderpad_ref.png` (the Round 1 left pad).

- Round 1 sheets backed up as `drafts/r1_<name>.png` (+ `.png.json`).
- brief.md: shoulders now symmetric, both raised into the same curved pointed upward flare; the two rules added.
- front.png: `--init drafts/r1_front.png --ref ref/owner_shoulderpad_ref.png`; right pad mirrored to match the left.
- hold, threequarter, back, side, pose_a1, pose_s1, pose_s2, head: `--init drafts/r1_<name>.png --ref concept/front.png`,
  one change (both pads even and raised). Each checked at full size: pads match in height and shape (A1 differs
  only by perspective); face, hood, staff, grip, hands, seals, pendant, robe panels and palette unchanged. One pass
  each, no retries.
- readability.png rebuilt from the new front with `src/readability.py`; the script now trims 8 px off the image edge first (the new front carried a thin edge border that drew a box around the cut). staff.png unchanged (no shoulders).

### Reviewer notes

None yet (the concept set has no look review; the owner approves it).

## Model + texture phase (2026-12-10, session pd2-resurrected-341)

Toolkit `b57ca841` (zhar-main). Mod worktree `pd2-resurrected-341`, branch `zhar/3188-p2-model` at origin/next
`efbe20f8`, nothing committed. No game run. Scripts in `src/`; commands in the order below.

### Mesh

- Inputs (`src/prep.py`): concept/front.png with the staff box-masked out (`[0:252,250:340]`, `[0:128,340:374]`,
  `[310:1010,292:322]`), the hem behind the ferrule mirror-filled from y 972, background cleaned (distance > 30 from the
  corner median, fill holes, largest component) -> `image3d/body_rgba.png`; head.png and staff.png -> `head_rgba.png`,
  `staff_rgba.png`.
- TRELLIS.2 (`gen mesh --quality high --seed 1`), `.tex.glb` kept: body 594,406 v, head 759,342 v, staff 696,814 v.
  The trellis2 venv's base Python had been deleted; `uv python install 3.12.16` restored it.
- Inspection before rigging (`inspect/raw_geometry.txt`, `raw_texture*.txt`, clay and textured views): two arms with
  wide sleeves, both shoulder pads raised and even (right tip (-0.174, 0.041, 0.394), left (0.181, 0.010, 0.391),
  gen units), hood and high collar, chest chains and pendant, red hip seals with tassels, front panel and tattered
  hem, staff separate. The left hand is its own component (not fused to the chest). Chest albedo darker than the
  concept, pendant without glow: handled in calibration.
- Head graft (`src/assemble_bl.py`): head part ICP onto the body head (scale 0.2803, residual median 0.0030, p90 0.0096,
  about 7 deg pitch; `image3d/head_xf.json`); body head cut by box (142,831 faces) plus a KDTree proximity cut
  (9,060 faces within 0.012 of the head above z 0.30); head keeps its hood back drape down to z -0.25. Two attempts
  (the first left a seam at the hood back). No doubled head.
- Staff: 1.15 x his height (staff top 8.09 vs hood top 7.0 in game units), axis on the right fist (-0.208, -0.080),
  butt on the floor. **Decision:** the approved sheets measure 1.0-1.03x; the brief says 1.15-1.2x. Took 1.15x per
  the brief; flagged to the orchestrator.

### Lows (`src/lows_bl.py`)

Solidify + voxel remesh per part (voxel 0.0016 / 0.0010 / 0.0009 gen units), crumbs < 300 v removed, non-manifold
repair, decimated to budget, xatlas UVs (`src/xatlas_run.py`). Scale 7.0166 (floor to hood top = 7.0).

| Set | Tris | Verts | Open edges | Crumbs removed |
|-|-|-|-|-|
| body (zhar_body) | 26,000 | 12,746 | 0 | 19 islands, 839 v: 282 v (-0.007,-0.052,0.278), 250 v (-0.077,-0.049,0.175), 93, 54, 52 v, 14 more <= 8 v |
| head (zhar_head) | 7,998 | 3,241 | 0 | 695 islands, 20,412 v: loose hair strands at the hood rim, each <= 266 v |
| staff (zhar_staff) | 6,000 | 2,282 | 0 | 29 islands, 187 v, <= 8 v each |

Full per-island lists (size, gen-unit centre): `build/report.json` `lo_*_crumbs`.

Export LOD0 43,315 v / 39,998 tris (<= 65,535 per mesh); LOD1 26,967 / 19,998; LOD2 17,477 / 10,398; LOD3-4 15,922 / 9,242.

### Rig fit

`author rig` + `author_bl.py rig`, then `src/rig_wrap_bl.py` (the toolkit's rig_bl.py with two patches) with
`refine.json` (every chain hand-fit; staff prop box). Gate pass: unweighted 0, agree 0.966 (arm_L 0.941, arm_R 0.97,
axial 1.0, legs 0.971 / 0.93), snap_max 0. Staff vertices (2,282) bound rigidly to `staff_M_JNT1` (child of
`wrist_R_JNT`), weight 1 (`src/sets_bl.py`). `rig_ignore: ["jaw"]` in monster.json / brief.md: the mouth landmark
lands on the hood brim (snap 0.0635 > cap 0.05) and Zhar has no jaw motion.

### Bake and texture

- `pbrbake` per set from the highs, 2048: hit rate body 0.954, head 0.995, staff 0.999. Colour from **EMIT**, plus
  normal, AO, roughness, metal.
- `src/calib_zhar.py` (zones mapped onto the concept palette by rank, hue shift by circular mean), then
  `texture_bl.py apply`, `fidelity calib --ref summoner --recal` per set, `src/glow_orm.py` (chain in `src/texture.sh`).
  - Robes: violet kept, value raised to the concept (body L p50 0.091 -> 0.196; robe V 0.153 -> 0.302). Still darker
    than native (summoner L p50 0.30) **by design**.
  - Metal only on gold trim / chains / pendant (body), bronze cage, bands and ferrule (staff, roughness 0.42); wood
    roughness >= 0.60; staff metal share 0.418.
  - Emissives: eyes (radius 0.035 per eye, 1,508 texels), hand veins (V x 1.25) and the crystal (109,547 texels):
    bright albedo + occlusion 1, since D2R ignores EmissiveIntensity (knowledge/hd-graphics.md E14).
  - Recal: rough_floor 0.459, metal_rough 0.40, occ_floor 0.79 / 0.373 / 0.53, specular 0.0.
- **Offered, not applied:** an albedo lift. Candidate L p50 body 0.14, head 0.25, staff 0.28 vs summoner 0.30. A
  body lift of about 1.5-2x would bring the robes to native value if the look review wants it.

### HD export (`author hd` via `src/hd_wrap.py`)

- `walk` and `gethit` actions dropped from master.blend (Zhar has no WL/GH modes; they only took spare slots).
- Result: `cast <- attack1`, `gethit <- skill2`, `walk` and `knockback` hold neutral; the state machine binds
  `State_Attack1 -> cast` and `State_Skill2 -> gethit` (hth). The "groups the game would not draw" check passed on
  every LOD: no hidden material-set part groups. Three texture sets (`ZharTheMad`, `_s1`, `_s2`) in the unit.
- Clips are the parametric placeholders from `clips_bl.py`. The real clips come in Phase 3.

### Review round 1 (`review/1/`)

- `look.png` (`review look --size 300`: staff not cropped), `stages.png` (8 stages with loss notes; stage folders in
  %TEMP%/zh_stages). Copies registered as artifacts `zhar_look_r1.png`, `zhar_stages_r1.png`.
- Known faults left for the look reviewer (not visible at x1 / x4):
  - a thin dark slit at the hood back's lower edge (head/body graft line);
  - pale hair-coloured flecks on the hood back (hair strands baked into the hood);
  - the face reads dim inside the hood in the game renderer, with faint eye glow (bright in Blender).

### Toolkit bugs (reported to pd2-resurrected-339; worked round in `src/`)

1. `rigfit.classify`: summoner's hip bones become extra axial chains -> `'axial_C' is not in list`. Fix in
   `src/rig_wrap_bl.py` (fold extra axial chains into the legs).
2. `rig_ignore` bones keep their weights in rig_bl. The wrapper unweights them.
3. `rigfit._global_map` scales by the whole mesh, staff included. The wrapper measures `figure_verts` only.
4. `fit.blend` leaves ~80 pose bones offset (up to 4.9 units) after the fit. Bakes from it miss (body 15% hits).
   Fixed by baking from a rest-pose copy (`src/restpose_bl.py`) and clearing the pose (`src/clearpose_bl.py`).
5. `s5_death.ClipWriter` needs float curve types (DaK32fC32f, D4/D3Constant32f) the donor file must have. Summoner
   has only compressed curves, so `author hd` failed. `src/hd_wrap.py` borrows the templates from diablo's file.
6. Alias-value slots: exported `walk`/`gethit` clips use up spare slots even when the monster has no WL/GH mode,
   leaving only `cast` for 2 missing clips. Worked round by dropping those actions.

## Look review 1 answers and round 2 (2026-12-10, session pd2-resurrected-341)

Review: `review/1/look.json` (head 2, colour 3, seams 3, speckle 4, islands 4). Kept as passed: scale vs summoner,
symmetric raised pads at d00, no fused arms, overall hue and luminance (no global robe lift applied). Round-1 state
backed up in `r1/`. Chain now scripted: `src/assemble_bl.py` -> `src/lows_bl.py` -> `src/rebuild.sh` (npz, rig fit,
texture master, rest copy, 3 pbrbakes, `src/fid.py`) -> `src/texture.sh` (`src/proj_zhar.py`, `src/calib_zhar.py`,
apply, recal, `src/glow_orm.py`) -> `src/master.sh` (master, clips, export, `src/hd_wrap.py`, `src/glow_fx.py`).

| Note | Answer | Attempts | Status |
|-|-|-|-|
| 1 Face: dark brown smear, no eye glow, not ashen | Skin zone: speckle smoothed (normalised blur), hue 0.075, sat <= 0.13, value x1.2 +0.06; warm skin no longer counted as gold (it had kept the forehead/nose orange); violet sockets; hood cavity occlusion >= 0.9 (`build/occlift_head.png`). The second eye's centre was 0.075 in front of its socket and never glowed: both eyes re-centred on the sockets' red texels. Eyes: albedo >= 0.95 plus the glow layer (full to r 0.035, off at 0.07, full gain). x4 d00: ashen face, violet eye glow readable | skin 2, eyes 2 | fixed; eye glow restrained (small at x1) |
| 1 Hair: pale headband strip | Strand texture by rest position: wavy vertical strands, each with its own brightness and gap (hash), over the pale band, plus strands falling down the hood lining beside the face (RGB blend). No new geometry | 2 (stripes read as a fingerprint, then random strands) | improved; hair is still painted on the hood, not loose geometry |
| 1 Hood-back slit and flecks | Flecks: pale texels on the hood back (y > 0) refilled from hood neighbours. Slit: (a) near-black texels refilled; it remained, as it is geometric: the body's head cut leaves an opening in the voxel shell, seen through under the hood lip. (b) A neck plug closing the opening showed as a disc round the face (its front sat before the face) and was removed | 2 | flecks fixed; **slit open** (small; not visible at x1/x4 d40) |
| 2 Gold embroidery, rune columns, back gold panel | `src/proj_zhar.py` projects the concept front/back onto the body set; projected tarnished gold (h 0.05-0.18, s > 0.25, v 0.30-0.72) painted over at 0.85, metal 1, roughness 0.45: 30,940 texels at 2048 (rune column and glyphs on the back, embroidery borders, stoles) | 1 | fixed (faint at x1, as on the native's trim) |
| 2 Charcoal under-robe near-black | Low-saturation dark texels (not robe, gold or skin) value x1.35 + 0.02 (350,846 texels) | 1 | fixed |
| 2 Crystal and reliquary not luminous | Albedo value >= 0.85 and the self-lit layer (`src/glow_fx.py`): staff crystal 188,289 texels, reliquary glass 1,366 (the dark glass of the chest lantern, x -0.15..0.05, z 4.95-5.40, y < -0.42) | 1 | fixed in AssetKit; in-game unverified |
| 2 Staff cage rust/copper | Bronze zone hue 0.115 (olive gold), saturation x0.72, darks shifted 45% toward verdigris | 1 | fixed |
| 2 One wax seal (concept: three) | Projected seal red (s > 0.5) painted from the concept front: 1,200 texels; the hip shows the concept's seals where the geometry has the slips | 1 | improved (seal count follows the slips' geometry) |
| 3 Robe blotches at d16/d40 | Robe value flattened before the rank map (normalised Gaussian, sigma 40 px, 70% toward the zone median); bake misses (black, 97k body texels) refilled from neighbours instead of left black | 1 | fixed |
| 4 Hem holes 8-10 | A closed skirt plug inside the robe from the floor to gen z -0.25 (434 faces, r 0.047-0.203). Holes >= 4 px in the lower 25% at x4: r1 4/5/4, r2 3/5/5 (d00/d16/d40), largest 49/60/29 px: the rest are gaps between tatters of the flared train on the floor and staff-robe gaps (excluded by the reviewer), outside the plug | 1 | **open**: remaining gaps read as tattered train; a floor-level skirt would be attempt 2 |
| 4 Centre band as vertical strings | Not webbed geometry: the stoles are solid strips but rendered dark with only edge lines. The projected rune columns and borders now cover them | 1 | fixed (texture) |
| 5 Staff vs hood at d16 | Measured clearance: 0.55 game units at the nearest point (cage, z 6.92); the d16 overlap is line of sight, not contact. The shaft is also thinner now | 1 | no clip |
| 5 Open double helix | Dark-wood core (r 0.0085 staff units, 8-82% of height) inside the helix, shaft below the cage slimmed x0.8 (shaft radius p50 0.087, p95 0.125) | 1 | fixed |
| 5 Height 1.05-1.10x vs 1.15x | 1.10x (staff top 7.72 vs hood top 7.0): inside the reviewer's range and nearest the brief's 1.15-1.2 | 1 | done |

### New tools this round (all in `src/`)

- `proj_zhar.py`: exact per-texel rest positions for each texture set (barycentric in the set's UVs; texture_bl `prep`
  cannot handle overlapping sets) and `texproj.project` of the staff-free front (`image3d/body_rgba.png`) and
  `back.png` (staff columns masked) onto the body set. Fits: front overlap 0.99 / IoU 0.94, back 0.99 / 0.92.
- `glow_fx.py`: the self-lit layer for a multi-set unit. `s5_glow` assumes one UV atlas; with three overlapping sets
  each glowing set gets its own entity (`vfx_glow_s<k>`): the torso with only set k's topology group (`glow_s<k>.model`,
  every LOD) + a copy of the Fire Golem object effect masked in set k's UVs (BC4 1024, violet-white strip 200,170,255,
  gain 0.85, glow kept on the corpse). **In-game behaviour is unverified (no game run in this phase)**: the Fire Golem
  draws its effect from an entity with its own shell model the same way; Phase 4's game check must look at it.
- `view_glow.py` / `look_wrap.py`: `assetkit.view` only attaches a layer to a part with the same model file, so the
  per-set entities were skipped. The wrapper puts each layer on the torso and lets each torso draw (one per material
  group) keep only its own set's layer, the same as the per-set entities in game. `review look` round 2 ran through it.
- `rebuild.sh`, `master.sh`, `fid.py`: the chain as scripts.

### Round 2 result (`review/2/`, artifact `zhar_look_r2.png`)

- Rig gate pass (agree 0.964, unweighted 0); lows body 26,000 / head 7,998 / staff 6,000 tris, 0 open edges; LOD0
  41,872 vertices; `author check`: all modes agree; `cast <- attack1`, `gethit <- skill2`, A1/S2 states bound.
- x4 mean luminance r1 24.2 / 26.8 / 28.8, r2 25.7 / 27.7 / 30.1 (d00/d16/d40): no global lift.
- Crumbs (round 2 lows): body 19 islands / 839 v, head 695 / 20,412 v, staff 16 / 100 v (`build/report.json`).
- Toolkit findings for the orchestrator: (7) `s5_glow` and `assetkit.view` assume one UV atlas per glowing model;
  multi-set units need per-set glow entities and a viewer that draws them (`src/glow_fx.py`, `src/view_glow.py`);
  (8) `texture_bl.py prep` / `texproj` cannot rasterise overlapping texture sets (`src/proj_zhar.py` does it).
- Open: hood-back slit (2 attempts), hem train gaps (1 attempt), in-game glow layer unverified (Phase 4 game check).

## Rig + clips phase, round 3 (2026-12-10, session pd2-resurrected-343)

Toolkit `b57ca841` (zhar-main). Mod worktree `pd2-resurrected-343`, branch `zhar/3188-p3-rig-clips` at origin/next
`efbe20f8`, nothing committed. No game run. Chain: `bash src/rigclips.sh` (replaces `src/master.sh` from the weighted
master on): `rig3/weights3.blend` -> master.blend -> clearpose -> `clips_bl.py clips --native summoner=native/summoner.npz`
-> `src/keys_bl.py` -> drop walk/gethit -> `author_bl.py export` -> `src/hd_wrap.py` -> `src/glow_fx.py`.

### Rig and weights

- `fidelity weights texture/master.blend --object body --wrist wrist_R_JNT --wrist-radius 0.22 --wrist-extend 0.12
  --max-hops 2 --smooth 30 --rigid head_M_JNT,ankle_L_JNT,ankle_R_JNT,wrist_R_JNT,staff_M_JNT1` -> `rig3/weights.blend`
  (fist 279 v on wrist_R, 6,120 trimmed, 13,893 smoothed; report `rig3/weights.json`).
- `fidelity grip --hand wrist_R_JNT --weapon-material zhar_staff`: pass, 8/8 sectors, min gap -0.039 (`rig3/grip.json`).
- `src/hops_bl.py` -> `rig3/weights2.blend`: far-weight trim **after** smoothing (the toolkit trims before it smooths, so
  30 passes re-spread `sleeve_R`/`sleeveMid_R`/`wrist_R` onto ~1,100 robe vertices on the right hip where the fist rests at
  bind; the robe flank rode the raised arm), 8,734 vertices trimmed to <= 2 hops, then 6 seam passes (rigid parts fixed).
- `src/strays_bl.py` -> `rig3/weights3.blend`: 26 vertices whose main bone is a hand/wrist/elbow bone far from that hand
  (robe/chain on the right flank weighted to the LEFT middle fingertip, 0.9 away) take their nearest body vertex's weights.
- Robe chains (`robe_*`) carry no weights (the rig fit put the skirt on hips/knees); the skirt follows the legs.
- Pauldrons: untouched (on `pauldron_L/R` and clavicles); raised and even in every grid.

### Clip sources and timing (monster.json; classic timing unchanged, `author check`: all modes agree)

Native summoner clips via `reapply donor summoner native/summoner.npz` (124 bones; 25 fps: neutral 2.67 s, skill1 0.83,
cast 0.77, death 1.0, dead). Classic summoner (animdata `SU*HTH`): NU 8/128, S1 8/256, DT 16/256.

| Mode | Source | Timing | Hand keys (`src/keys_bl.py` SPEC) |
|-|-|-|-|
| NU | summoner `neutral` | `hd_length` 2.03 (2.67 x 0.488 / 0.64) | breath (spine_03 -2.5, clavicles), left fingers twitch/curl, head tic +9 at f3-4, rest hold |
| S1 | summoner `skill1` | `from_event` 0.27 (native release), span [0,1], `max_rate` 4 (settle by f9) | fold f0-5 (spine +10, head +18), snap f7 (spine -10, head -38 thrown back), fingers flung open, staff upright 0.9 |
| S2 | summoner `cast` (rear back, thrust) | `from_event` 0.40 | arch back f0-5, staff higher (shoulder_R +26), thrust f7: crystal aimed at the target (aim 0.85, dir (-0.1,-1,-0.15)), torso +14, left palm shoved forward |
| A1 | summoner `cast` as base | `from_event` 0.40 | twist right + crystal up/back over the right shoulder f2-6 (aim2), overhead strike f7: crystal down front-right (aim dir (-0.45,-0.75,-0.55)), spine +24, fist dropped (shoulder_R +22) so the shaft clears the hood (>= 0.27); left hand on the shaft f1-10 (2-bone IK, 1.3 toward the butt) |
| DT | summoner `death` (collapses cleanly, checked on the donor first) | 1.40 s over the 1.0 s native | convulsion (head -26, left arm out f2), staff slips: `staff_M_JNT1` follows the native dropped `staff_M_JNT` from u 0.12-0.32; body grounded; staff laid on the floor |
| DD | summoner `dead` | 1 frame | = DT end (root lift 0.64, staff on the floor) |

Rest hold for every mode (start/end): left arm half-raised before the waist (shoulder_L -22, elbow_L -50/-18), fingers
curled 18, head tilt +7, staff butt planted beside the right foot (right-arm IK lowers the fist until the butt is at
z 0.04-0.08; the native summoner holds his staff 0.55 higher).

### Staff in the fist

- The native clips key `staff_M_JNT1` about 90 deg off its bind relative to the wrist (summoner's fist differs). Kept at
  its bind every frame (the fist wraps the shaft as modelled); the wrist turns so the staff keeps the native world
  orientation. `fidelity gripframes --thumb 0,0,1 --tip -1.456,-0.559,7.7`: thumb toward the crystal, worst 0.1 deg over
  every frame of neutral, skill1, skill2, attack1 (pass; `rig3/gripframes.json`).
- A1 off hand: own IK on the posed staff axis. Miss <= 0.33 over the windup, 0 through the strike (f7-9), 0.42-0.63 in
  the fast swing around u 0.42-0.44 (gameplay frame 6 at u 0.429): visible as the left hand trailing the shaft for one frame.

### Grounding (death, dead)

Summoner's skeleton lies at the same height, but Zhar's hood, pads and robe are bulkier: 5,277 vertices (head, hood)
went through the floor (min z -1.07). `keys_bl.ground`: per frame the root lifts by the body's 0.3rd-percentile depth
(staff excluded; max 1.09 at u 0.63, end 0.62); the staff is tilted about its crystal so the butt rests on the floor
(butt z 0.06, crystal cage on the floor).

### Checks

- Blender 4.5: every action has its slot, `use_fake_user`, pose_position POSE, 0 quaternion hemisphere flips; re-keyed
  bones on whole frames only (curves removed first). Untouched bones keep the native retarget's whole + donor frames
  (`clips_bl` merge_frames, by design).
- `review clips` (review/3/resolver.log): only `A1 -> cast` and `S2 -> gethit` notes; no rest pose, no missing binding.
  Export: `cast <- attack1`, `gethit <- skill2`, walk/knockback hold neutral; `author check`: all modes agree.
- `review stretch` vs neutral (scratch, %TEMP%/zh3/pv/review/7-8): neutral max 1.8; actions 24-36 at the sleeve-robe
  seam (sleeve hems fused to the robe flank by the remesh) and, in death, the lower torso folding at the hips. Two
  attempts on the seam: (1) far-weight trim (robe flank no longer rides the arm, but the seam tore into slabs), (2) trim +
  6 seam passes (kept; slabs gone at game size). A face cut of 355 arm-robe bridge faces changed nothing visible and was
  dropped. Remaining: seam stretch numbers; nothing torn visible at x1 in the grids.
- `look.png` not refreshed: the rest mesh did not change (weights only).

### Round 3 (`review/3/`, facings 0, 16, 40, size 300; artifacts `zhar_<clip>_grid_r3.png`, `zhar_<clip>_r3.gif`)

Grid files: `neutral`, `cast` (= attack1), `skill1`, `gethit` (= skill2), `death`, `dead`. Author's targeted read:
S1 f5/7/8, A1 f0/3/6/7/9/13, S2 f0/4/7/10/13, DT f2-22 at full size. Known for the reviewer:
- DT/DD: once lying, the skirt flattens into angular shards at facing 16 (no cloth chain on the robe).
- A1 f6: left hand trails the shaft (IK miss ~0.5 in the fast swing).
- A1 hit: crystal low front-right (z ~1.9), not touching the ground.
- NU: summoner's native idle is subtle; the motion is mostly the hand keys (breath, fingers, head tic).

### Toolkit findings this phase (for the orchestrator)

9. `fidelity grip --two-hand` carries the weapon axis on `--hand`; a weapon on its own keyed bone (summoner's
   `staff_M_JNT1` under the wrist) gets an axis ~90 deg off: the off hand landed 1.4 off the shaft while the report said
   0.28. Worked round with the IK in `src/keys_bl.py` (`two_hand`).
10. `fidelity weights` runs `--max-hops` before `--smooth`, so smoothing re-spreads far weights (arm onto robe).
    Worked round with `src/hops_bl.py` (trim after smoothing + short seam passes).
11. Native retarget carries the donor's weapon-bone key (`staff_M_JNT1`) relative to the hand; a mesh whose weapon is
    bound at the master's bind needs it held at bind and the hand turned instead (`src/keys_bl.py`).
12. Death/dead grounding is only in the parametric template; native deaths of a bulkier mesh sink (here 1.07).
    `keys_bl.ground` lifts the root per frame by the mesh's low percentile. Candidate tool.
- Candidate tools: `src/keys_bl.py` (world-axis key layer, aim/upright/plant/two-hand IK, ground), `src/hops_bl.py`,
  `src/strays_bl.py`.
13. `s5_death.ClipWriter.set_track` rewrites orientation and position but never clears the donor's `ScaleShearCurve`
    (synpoox/d2rAI-toolkit#634): summoner's death/dead scale keys (wrist 0.009, staff x111, sleeves x3.09) rode on our
    tracks. Worked round in `src/hd_wrap.py` (reset to `DaIdentity` before `scale_track`).
14. The engine (and `assetkit.view`) ignores the root bone's translation, so any grounding lift keyed on `root` is
    lost in game; lift root's children instead (`src/keys_bl.py` `ground()`). Candidate check for `author check`.

### Reviewer notes (round 3)

Review: `review/3/review.md` (fresh reviewer, relayed by pd2-resurrected-339). Every note, with what round 4 did.
Fixed = seen fixed by eye in `review/4/`; open = kept after the attempt limit or only partly met.

| # | Clip | Note | Answer |
|-|-|-|-|
| 1 | DT | Staff kinks into Z/V ribbons f6-f9, shrinks to a thin stick at f9, pops back f10-11 | Fixed. Cause: 89 grip verts of the staff were weighted to `wrist_R_JNT`, and the staff followed summoner's retargeted `staff_M_JNT` drop. `src/parts_bl.py` puts every staff vertex rigidly on `staff_M_JNT1`; `keys_bl.py` hand-keys the fall (`drop_world`): leaves the fist at u .09 while upright, pivots on the butt with an ease-in to lie flat at u .40, unit scale every frame. No bone in death has a scale key. |
| 2 | DT | S-shaped twisted column d16 f8-12 | Fixed with 1 (same staff cause). |
| 3 | DT | Stretch slabs off the hem d16/d40 f13-17 | Fixed. Cause: hem verts (rest z 0.3-0.9) carried uneven mixes of `spine_01` (bends forward at the waist) and hip/knee weights (0.78 beside 0.18). New `src/hem_bl.py`: `spine_01` share handed to the hips below z 3.0 (full at 1.2), then 40 Laplacian passes on the skirt mix. Hem edges stretched >0.25 below z 1.5: 900 -> 0 at f40, ~150 short edges at f100. Attempt 1 (leg damp 0.8) made it worse and floated the body; reverted. |
| 4 | DT | Floating chips d0 f16-17, d16 f14-17, d40 f14-17 | Fixed with 3: the chips were torn hem pieces; no separate islands remain except head/neck parts sitting inside the hood. |
| 5 | DT/DD | Final heap reads as a slab with black blade shards | Fixed with 3: the corpse reads as a robed body lying forward, hood up, staff beside him. |
| 6 | DT | Crystal under cloth at d0 | Fixed: the staff falls back and to his right (`DROP_DIR` (-0.25, 1, 0), butt at (-2.0, -1.2)), clear of the corpse, which falls forward to -y. |
| 7 | DT/DD | Staff tip dashed dots f21-22 | Fixed in Blender: lowest staff vertex at z 0.14 (was 0.02, so small export errors dipped it under the floor). At d16 the thin butt end still reads as a 1-2 px line at size 300; watch in game. |
| 8 | DT | Staff keeps sliding down-screen | Fixed: the staff's world matrix is held from u .40 to the end (`ground()` restores it after the root lift); measured static in Blender f40-f100. |
| 9 | DD | Same heap, tip dots, specks; d0 bbox bottom y593/600 | Fixed with 3-8; DD uses the same final staff pose. Bottom margin: the staff now lies behind him (+y, up-screen), not toward the camera. |
| 10 | all | Right shoulderpad flattened (owner rule: both raised) | Fixed. Cause: the pads were mostly on `shoulder_twist_01_L/R` (arm bones), so the right arm's cast pose pressed the right pad flat. `src/parts_bl.py` blends pad verts (\|x\| > 0.45, z 5.30-5.55 smoothstep) onto `pauldron_L/R_JNT`; `keys_bl.py` holds both pauldron bones and buckles at rest every frame (REST list), so both pads stay raised and even in NU, S1, S2, A1, DT. |
| 11 | NU | Motion nearly invisible; fingers hooked down | Fixed: breath doubled (spine_02/03 pitch -2.5/-5, clavicles 3.5), head tic 17 deg at u .47 plus nod 7, left wrist +-10, finger curl to 42. Seamless loop kept (f7 -> f0). |
| 12 | NU | Face/eyes not visible at rest; d40 hood front beak-like | Partly: head pitched up 8 deg (HOLD) so the face and mask read at d0. The violet eyes are small at size 300; the beak-like hood lip at d40 is the mesh silhouette (Phase 2 shape), not a pose. Open for the pre-game review. |
| 13 | A1 | d0 f3-f4 staff out of the top of the hood; butt pokes out of the robe | Fixed: shoulder lifted outward (Y 50-52, X 26) and the staff aimed outside the right shoulder; d0 f3-f4 shaft passes beside the hood. |
| 14 | A1 | f0 -> f1 biggest step | Improved: 0.14 ease-in toward frame 0. Still the largest step of the windup by design (summoner's cast starts fast). |
| 15 | A1 | d16 f1 hem lifts as a flat underside slab | Fixed with 3 (same hem weights). |
| 16 | A1 | d40 f5 crystal over the hood | Fixed: windup aim behind the right shoulder (`aim2` (-0.75, 0.35, 0.55)). |
| 17 | A1 | No clear two-hand grip f1-f6 | Partly: left hand on the shaft (two-hand IK) f1-f6, worst miss 0.43 at u .26-.30 (A1 f4) where the swing is fastest; f6 miss 0.05. |
| 18 | A1 | Contact at knee-chest height; heavy overhead read | Fixed: strike aimed lower front-right (`aim` (-0.45, -0.6, -0.66)), spine pitch 30 at u .5; d16/d40 f7-f10 the crystal is low in front. |
| 19 | A1 | f10 -> f11 jump (crystal swings to camera) | Fixed: ease-out (u .70-.95) to the last frame. |
| 20 | S1 | d0 left arm never crosses the chest | Fixed: left hand IK to the chest (u .18-.56): d0 f1-f5 the forearm crosses the chest. |
| 21 | S1 | f8 -> f9 snap | Fixed: ease-out (u .72-.90) and a softer plant return. |
| 22 | S2 | d0 f3-f4 shaft crosses the face; d40 f5 crystal over the hood | Fixed: shoulder_R Y 34-36 and the windup aimed to his right (`aim2` (-0.55, 0.25, 0.8)); d0 f3 the shaft passes beside the face. |
| 23 | S2 | Left palm never forward | Partly: left hand IK forward along the shaft (u .5-.64): d16 f7-f9 the left hand is pushed forward on the shaft, but it lands mid-shaft rather than beside the crystal. Open (attempt limit for this round). |
| 24 | S2 | d16 f7-f9 nearly the same as A1 | Improved: S2 thrusts the staff level toward the target with the left palm out; A1 is an overhead chop to the floor. Both still come from summoner's `cast` timing. |
| 25 | S2 | d40 f10 butt into the robe at the hip | Fixed with the ease-out (u .72-.95) and the right aim; the butt stays outside the hip silhouette in `review/4/`. |

## Rig + clips phase, round 4 (2026-12-10, session pd2-resurrected-343)

Targeted fixes for the review above; no gates. Chain unchanged in order: `rig3/weights.blend` -> `src/hops_bl.py` ->
`src/strays_bl.py` -> `src/parts_bl.py` (new: rigid staff, pads on the pauldron bones; `rig3/weights4.blend`) ->
`src/hem_bl.py` (new: skirt mix, `rig3/weights5.blend`) -> `bash src/rigclips.sh` (native clips, `src/keys_bl.py`,
export, `src/hd_wrap.py`, `src/glow_fx.py`). `src/keys_bl.py` round 3 kept as `rig3/keys_bl.r3.py`.

- `keys_bl.py` new passes: `pre()` ease-in/out over all 124 bones (A1, S1, S2); REST hold for both pauldrons and their
  buckles; left-hand IK (`lhand`: S1 chest, S2 palm); `drop_world()` hand-keyed staff fall in death/dead; `ground()`
  now restores the fallen staff's world place after the root lift (was a tilt about the crystal).
- Death root lift: max 1.81 (f76), end 1.70 (the skirt now follows the hips and reaches lower); body zmin -0.06..-0.17
  after the lift (0.3rd percentile on the floor). Staff z 0.14..1.21 at rest, f40-f100 static.
- Checks: `author check` all modes agree; gripframes thumb worst 0.1 deg (pass); actions `attack1, dead, death,
  neutral, skill1, skill2` (no walk/gethit); export `cast <- attack1`, `gethit <- skill2`; `review/4/resolver.log`
  read (clips + look, no missing files). Mod worktree clean, nothing committed.
- Round 4 render (`review/4/`, facings 0, 16, 40, size 300): 6 grids + 6 GIFs + `look.png`. Artifacts
  `zhar_<clip>_grid_r4.png`, `zhar_<clip>_r4.gif` (neutral, cast = A1, skill1, gethit = S2, death, dead),
  `zhar_look_r4.png`. Targeted frames read by eye: DT f3-f22, A1 d0 f0-f6, S2 d0/d16 f3-f9, S1 and NU full grids,
  look.png.
- Open for the pre-game look review: S2 left palm mid-shaft (note 23); A1 off-hand miss 0.43 at f4 (note 17); NU eyes
  small at size 300 and the d40 hood lip silhouette (note 12); thin staff butt line at d16 at rest (note 7).

### Reviewer notes (round 4)

Review: `review/4/review.md` + `review/4/look.json` (fresh reviewer, REVISE, scores head 4, colour 4, seams 4,
speckle 4, islands 3; 3 blockers). Every note, with what round 5 did. Fixed = seen fixed by eye in the `review/5/r_*`
full-res frames.

| # | Kind | Note | Answer |
|-|-|-|-|
| B1 | blocker | DT f9 staff shrinks to a tiny wand, pops back f10 | Fixed. Two causes, both export-side (Blender was right): (a) `ClipWriter.set_track` kept summoner's `ScaleShearCurve` on every rewritten track (death 19: `wrist_R_JNT` 0.009, `staff_M_JNT1` x111, sleeves to x3.09; toolkit #634, finding 13): `src/hd_wrap.py` now resets each rewritten track to a fresh `DaIdentity` before `scale_track`; `combined.animations` has 131/131 identity scale curves in every clip, 0 donor curves. (b) The engine ignores the root bone's translation, and `ground()` lifted `root` (finding 14), so the staff and corpse sat 1.7 under the floor: the lift now goes on root's children. DT f0-f22 all facings: one continuous fall, full-size staff. |
| B2 | blocker | DT f17-22 / DD staff through the floor, end fragments; lies across the corpse | Fixed with B1(b): the staff rests on the floor (lowest vertex 0.20, `DROP_BUTT` z 0.34) behind and to his right, beside the corpse at d00/d16/d40, shaft whole. |
| B3 | blocker | A1 + S2 d40 f2-5 back-robe balloon | Fixed: `damp` (LOW_DAMP) pulls hips/knees/knee twists/ankles 0.85 and `root_main_00_M_JNT` 0.35 (rotation and location) toward the clip's own frame-0 stance in attack1 and skill2. A first try damped toward bind rest and laid the body over; frame 0 keeps him standing. d40 f1-f6 of both: slim rear robe, no sack; upper body and staff read unchanged. A1 off-hand miss 0.37 (was 0.43). |
| P1 | polish | DD corpse: slab with upright fins, no head or hands | Improved with B1(b): the corpse now sits on the floor instead of 1.7 under it, so the hood and sleeves show above the ground plane. Crumple direction (forward) is summoner's native death; open for the game check. |
| P2 | polish | DD staff across the body, not beside it | Fixed with B1/B2. |
| P3 | polish | S2 left palm grips the shaft instead of shoving forward | Open (2 attempts used in rounds 3-4: palm IK target beside the crystal lands mid-shaft). |
| P4 | polish | A1 d00 f10-f11 staff jump | Improved (2 attempts): bridge (u .64-1.0 slerp of the native recovery) did not move it, the cause was the strike `aim` releasing in one frame; now released evenly over f9-f13. Crystal height per frame f9-f13: 2.1, 3.1, 5.3, 6.9, 6.9 (largest step 2.25, was 3.5). |
| P5 | polish | Static colour darker and less saturated than the concept; gold and veins fade at x1 | Open, by design since look review 1 (no global lift); check against the native summoner in act lighting (Phase 4). |
| P6 | polish | Hood crown pinhole specks (d40) | Open: Phase 2 mesh/texture, not touched in Phase 3. |
| P7 | polish | Right pad flare hides behind the staff crystal at d00/d40 in the rest hold | Open: geometry is symmetric and both pads are held raised in every clip; moving the crystal would change the approved hold. Check at game scale. |
| S | static | Silhouette, owner pad rule, head, staff, hands match the concept | No change needed. |
| C | game check | Emissive glow, slot rebinding A1->cast / S2->gethit, pad symmetry at game scale, DT/DD staff over real terrain, Legacy sprites, brightness | Phase 4 items, unchanged. |

## Rig + clips phase, round 5 (2026-12-10, session pd2-resurrected-343)

- `src/hd_wrap.py`: `init()` captures a `CurveDataHeader_DaIdentity` template (tree, else the fallback file);
  wrapped `ClipWriter.set_track` resets `ScaleShearCurve` to a fresh identity on every rewritten track before
  `scale_track`. Round 4 copy `rig3/hd_wrap.r4.py`.
- `src/keys_bl.py`: `ground()` lifts root's children (the engine drops root translation); `pre()` damp toward the
  clip's frame 0 (rotation and location), `bridge` option; LOW_DAMP on attack1 and skill2; A1 `aim` released evenly
  f9-f13; `DROP_BUTT` z 0.34.
- Checks: `combined.animations` 131/131 `DaIdentity` scale curves in all 8 clips; `author check` all modes agree;
  gripframes thumb worst 0.1 deg; no pose-bone scale in death/skill2; `review/5/resolver.log` clean (clips + look).
- Render `review/5/` (facings 0, 16, 40, size 300): 6 grids + 6 GIFs + `look.png` + `look_renders/`. Artifacts
  `zhar_{neutral,cast,skill1,gethit,death,dead}_grid_r5.png`, `zhar_<same>_r5.gif`, `zhar_look_r5.png`. Read by eye:
  DT f0-f22 + DD f0 at d00/d16/d40, A1 and S2 d40 f1-f6, A1 d00 f8-f13.
- Open: P1 crumple direction, P3 S2 palm, P5 colour, P6 hood specks, P7 right pad behind the crystal at rest.

### Reviewer notes (round 5)

Review: `review/5/review.md` + `look.json` (fresh reviewer, REVISE, head 3, colour 3, seams 4, speckle 4, islands 4;
2 blockers; owner shoulder rule met; round 4 blockers fixed). Every note, with what round 6 did.

| # | Kind | Note | Answer |
|-|-|-|-|
| B1 | blocker | DT d40 f8-15 torso/robe corkscrew, d00 f9-12 pinched waist | **Open after 2 attempts.** Measured: the world twist hips vs shoulders stays 2-40 deg (21 at rest), so it is mostly an S-bend, not a twist: summoner's death folds the knees 80-85 deg forward while the torso arches back, and the hip/knee-weighted skirt (round 4 hem fix) follows both. Attempt 1: remove 80% of the twist about each waist bone's own axis (pelvis, spine_01-03, hips) since frame 0: no visible change (r5 vs r6 d40 f9/f11/f13 identical). Attempt 2: damp knees/knee twists/ankles 0.6 toward the standing frame 0: d16 straighter, but at d40 the straight legs push the lower skirt into a round sack (the A1/S2 balloon defect). Both reverted; DT/DD ship as round 5. A real fix needs robe chain bones/weights for the skirt (or a hand-keyed crumple), out of scope for a targeted fix. |
| B2 | blocker | A1 f11-13 never reach the rest hold; d00 f12-13 shaft in the torso | Fixed. Cause: the 14-frame clips sample f13 at u = 13/14 = 0.929, where A1 still had aim 0.1, an unfinished bridge and no upright pull. New `'end': .92` in `keys_bl.py` maps the tail curve time .64..1.0 onto game u .64..0.92, so aim, grip, plant, hold, spine keys, curl and lhand all finish by f13; `ease_out` (.72, .92) blends the native body to its last frame; new `upright` return. A1 game f13 (Blender frame 93): tip (-1.27, -1.26, 7.46), butt (-1.26, -1.25, 0.08) = NU f00 exactly; d00/d16/d40 f12-f13 read as the rest hold, f10 -> f11 -> f12 climbs without a pop. |
| P1 | polish | S2 f13 slight tilt vs NU f00 (small pop) | Fixed with B2 (same `end`, `ease_out`, `upright` on skill2): S2 f13 = NU f00 (same tip and butt). |
| P2 | polish | Skin to ashen pale, stronger eye glow, lift robe value and gold trim | Open: texture/look pass (Phase 2 material), not a rig/clip fix; no global lift since look review 1. Check against the native in act lighting (Phase 4). |
| P3 | polish | Pauldron flares thinner than the owner reference; squared tip at d40 | Open: Phase 2 mesh. The owner rule (both raised and even) is met per this review. |
| P4 | polish | DT shard panels (d00 f14-22, d40 f12-22); d00 end a symmetric mound; staff rises d00 f04-07 | Open: shard panels and mound come from the native crumple on this skirt (see B1); the staff rise at f04-07 is the convulsion lifting the arm before release at u .09. |
| P5 | polish | S2 d40 f02-04 cage covers the head | Open: foreshortening of the high windup (aim2 up and right of the head); kept for the S2 read at d16. |
| P6 | polish | Dark-grey slab under the hem at d00 and by the staff butt at d16 | Open: likely the viewer's ground contact/shadow plate; check in game. |
| P7 | polish | NU d16 left forearm a stiff rod | Open (NU motion was tuned in round 4; finger tics present). |
| S | static | Silhouette, hold, owner pad rule, seams, islands | No change needed. |
| C | game check | All modes HD + Legacy, spare-slot hosting, event frame 7, value vs native, A1/S2 -> NU transitions, DT -> DD, Legacy 8 dirs | Phase 4 items. |

## Rig + clips phase, round 6 (2026-12-10, session pd2-resurrected-343)

- `src/keys_bl.py`: `'end'` tail remap (A1, S2), `ease_out` (.72, .92) on both, `upright` return, A1 `aim` released
  by curve time .92, `bridge` dropped from A1; damp reference generalised (`ref`, `PRE0`), no change for death/dead.
- Checks: `combined.animations` 131/131 `DaIdentity` scale curves in all 8 clips; `author check` all modes agree;
  gripframes thumb worst 0.1 deg; A1/S2 frame 93 = NU frame 0; `review/6/resolver.log` clean (clips + look).
- Render `review/6/` (facings 0, 16, 40, size 300): 6 grids + 6 GIFs + `look.png` + `look_renders/`. Artifacts
  `zhar_{neutral,cast,skill1,gethit,death,dead}_grid_r6.png`, `zhar_<same>_r6.gif`, `zhar_look_r6.png`. Read by eye:
  A1 f10-13 and S2 f12-13 vs NU f00 at d00/d16/d40; DT d40 f7-16, d16 f7-16, d00 f8-14, DD f00 (and the two attempt
  previews for B1).
- Open: B1 DT S-bend (2 attempts, needs skirt chain bones or a hand-keyed crumple), P2-P7.

### Reviewer notes (round 6)

Waiting for the next review.

## Integrate + game check, Phase 4 (2026-12-10, session pd2-resurrected-349)

- Branch `feat/3188-zhar-hd-legacy-art` from origin/next `efbe20f8`; commits `8bc29c38` (art) and `69798dad` (Legacy colour).
- Legacy: `author_bl.py render` (ss 2) from round-6 `master.blend`. The default 256x200 canvas cut the fallen staff's crystal
  in DT/DD at d2/d6; `monster.json` legacy canvas is now 256x240 (anchor 128,170 kept). Every mode read by eye in 8 dirs.
- Legacy colour: the act palette has four violets, all far more saturated than the robe, so the plain quantise drew it
  blue-grey in game (Slot2). `src/legacy_violet.py` boosts saturation x2.5 on violet hues (lightness kept) into
  `render_violet/` before `author legacy`; re-checked in game (Slot3). `author check`: all modes agree (timing unchanged).
- HD: `stage/overlay` copied as is; `author index` writes only `torso.model`, so `src/index_glow.py` adds the three
  `glow_s*.model` LOD records (toolkit finding 15). `monsters.json` and `merge/monsters-hd.tsv`: `ZharTheMad` -> `zhar`.
- Mod: old PD2 `$4/s1`, `$4/s3` removed; monstats2 `zhar` S1/S1v off (Lucion precedent, TotalPieces kept); deviation rows.
  Old PD2 `$4` GH/WL COFs and TR DCCs kept: monstats2 has mGH/mWL off, so they never draw.
- Game check: Slot2 (loader 1.3.1; the mod's 1.4 plugins did not load there) for HD NU/A1/S1/S2; Slot3 (loader 1.4, all
  plugins) for Legacy NU/combat/DD and HD DT/DD via `core-events kill 1075`. Evidence `game/` + `game/check.json`.
  Assert `nSkillCastId` (Skills.cpp:2009) when Zhar casts is pre-existing (#1446, ZharArmageddon srvmissilea).
- Toolkit findings: 15 `author index` skips extra models (glow layers); 16 `author_bl.py render` with a relative out dir
  writes under the drive root (`\render`), pass an absolute path; 17 `author legacy` nearest-colour quantise loses
  low-saturation hues the palette lacks (violet), a hue-aware option would remove `legacy_violet.py`.

## Death fold fix (#3269, 2026-12-12)

- Cause (game camera, `author_bl.py render` DT): the summoner death ends knelt on the heels and doubled over (knees
  166-170 deg, hips flexed 144-155 deg, pelvis held 2.2 units up by grounding), and the robe skirt is skinned only to
  hip/knee bones (pelvis and robe chains have no weights). From the midpoint the skirt folds through itself: faces
  flipped against their bone's rigid normal grow with the knee bend from 488 (rest) to 3,375, squashed (<25% area)
  from 101 to 1,733. Also the head snapped 124 -> 177 deg between Blender frames 80 and 85 (game f18-19).
- Fix `src/deathfold_bl.py`, applied once to `zhar.blend`: knees buckle to <= ~50 deg, then the body topples forward
  from u .30 with an ease-in (t^1.6), lands prone at u .80 (game f18) with the legs angled a little down, bounces 4 deg
  and settles by u .94; pelvis pitch, spine_01 counter-pitch (torso: the clip's pitch until u .30, then the fall curve), hips and knees re-keyed;
  head held from frame 80; dead = death's last frame. Arms, staff release and world place, timing and every other bone
  unchanged. After: flipped max 1,296, squashed max 226.
- Toolkit `b57ca841` (git archive), Blender 4.5.17. Regenerated: `combined.animations` (only the death and dead
  clips differ; durations unchanged; models, textures and skeleton byte-identical), `$4trlitdthth.dcc`,
  `$4trlitddhth.dcc` (COFs byte-identical).
- Game check 1 (Slot3, head 300585cb) failed: the topple was back-loaded (t^2 over u .36-.76, ~20 deg and 0.9 units in
  the last game frame) and read as a snap from a hunched pose to the long corpse; the prone skirt (a stiff bell, no
  robe weights) held the body up so the robe looked arched. Round 2: the ease above (~12 deg, 0.5 units per frame at the
  end), legs angled down to 80 deg, and the corpse grounded on everything above the knees, so the hem bell dips up
  to 0.45 into the floor: robe top 2.8 -> 2.5 units. Rolling the thighs flattened the bell further but doubled the folds
  (rejected). The bell can only go flat with robe weights or bone scale (the clip export carries no scale).

### Round 3 (2026-12-12): robe weights (owner: "Hold, do robe weights")

- Game check 2 (Slot3, head c25ac367) failed: the Legacy front view still went from a hunch to the long corpse in a
  few frames, and the lying robe still looked raised and bunched (the stiff bell).
- `src/robeweights_bl.py` (run before `deathfold_bl.py`): 8,560 skirt vertices (below z 3.9, hip/knee/ankle/ball
  skinned, not the boots) move to the donor's 8 robe chains (robe_01..04 x FT_M, FT_L, L, BK_L, BK_M, BK_R, R, FT_R)
  by angle about the skirt centre and height along the chain, blended from the old weights over z 3.9..3.3, top 4.
  The chains' native summoner keys pulled the wider skirt into a thin tube, and with no keys they follow the pelvis
  bone's odd clip pose (the skirt flips up), so every clip re-keys them rigid with the mean of the two hips (what the
  skirt followed before): NU/A1/S1/S2 renders change by at most 0.8% of pixels; the COFs differ only in the box bottom
  (2 px; frames, speed, events unchanged).
- `deathfold_bl.py`: in death the chains turn toward gravity (share .15 standing, .85 lying), never nearer the floor
  than 0.35 plus 0.25 x their height over the lowest chain (the top cloth stays over the bottom cloth); the body is
  grounded on everything but the skirt and boots. The lying robe now spreads flat on the floor.
- Regenerated: torso and glow models (70 skinned bones; `glow_fx.py --models` keeps masks, effects and unit JSON),
  their `model_lod_desc.bin` records, `combined.animations` (robe tracks in every clip, death/dead poses), every
  Legacy DCC and the four standing-mode COFs. Textures and skeleton byte-identical.

### Round 4 (2026-12-12)

- Round 3 applied gravity and the stack limit again at each joint. The back centre dropped from 0.80 at the
  knee to 0.35 at the hem, below the ankle. The black shape in the HD captures lines up with the raised right
  sleeve and its shadow. The offline renderer does not reproduce that lighting.
- In `deathfold_bl.py` each segment now blends from its rigid hip position to a support height over u .55-.81.
  Back centre heights are 1.40, 1.21, 0.93 and 0.88, with the sides dropping to 0.32. The wrists settle at
  0.31 and 0.54 instead of 0.99 and 1.03. Staff release and landing times remain .09 and .40.
- Hold the final pose from frame 95 so the last Legacy sample (22/23) reaches DD. Across all eight views the
  largest DT-to-DD channel difference was 3/255 at 2x. All 368 standing views were compared against next.
  NU/A1/S1/S2 exported samples match round 3 exactly. Kept their DCCs, all COFs, models and glow unchanged.
