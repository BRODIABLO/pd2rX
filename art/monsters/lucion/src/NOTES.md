# Lucion run notes (toolkit #570)

Start 2026-12-09 1:31 PM (setup); owner brief received ~1:40 PM.

## Skill and docs gaps found
- SKILL.md / monster-authoring.md never say to stop and ask the owner for a brief when none is given; the agent wrote
  its own first (owner corrected, pre-approval message). Only #570's "Needs" says it.
- `assetkit.view render --bg` refuses the doc's `#1b1b1e` written without the `#` (fine) but the readability recipe has
  no tool: wrote src/readability.py (candidate tool).
- `assetkit.view render hd/character/enemy/diablo.json --rig game` draws Diablo with red/white blotches (tint maps?).
- `gen image` concurrent runs: the "--newer" wait was mine; no finish marker per job besides the .json.

- `gen mesh` (trellis2 adapter) wrote the shape only, while the skill makes the generator's baked PBR the default
  look; only Leoric's example script kept it. Patched `_trellis2_run.py` to also write `<out>.tex.glb` (toolkit PR).
- monster-authoring.md "What you need" names `megademon1` as the donor "for a winged demon biped"; it has wings but
  no tail and HD slots for 7 of Lucion's 12 modes. Choose the donor by slots and spare chains, not body type alone.
- My first donor answer said Diablo lacks GH (from monstats2 mGH); the HD state machine has a `gethit` slot. The
  skill should say: compare the donor's HD clip slots (state machine), not monstats2's mode flags.
- PD2 $7 A2: animdata 5 frames per direction but the hit event at frame 7 (COF 15 frames).

- The runner's `refine` phase refuses open meshes, and the default generator (TRELLIS.2) gives open meshes, so a run
  on the default route cannot use `refine` (graft, closed skin, budget) at all; Leoric's remake did it by hand
  (build1_bl.py). Lucion copies that (src/build_bl.py). Either refine should skin open meshes (solidify + voxel, as
  build1 does) or the doc should say the TRELLIS.2 route skips refine.
- `fidelity place` gives a transform with a 23 degree pitch for a front-view head close-up and sets the neck low;
  the doc warns about height only.

## Owner messages after approval
(none yet; pre-approval: 1 brief correction, 1 concept note "remove shoulder smoke")

## Timeline
- 2:01 PM concept approved (`author approve`, 19 sheets, 255d0ff1021a) on the owner's go after the donor check.
  Owner messages before approval: 3 (brief, "remove shoulder smoke", donor question + approval).

## Toolkit PRs during the run
- #595 trellis2 adapter writes the PBR glb (OUT.tex.glb)
- #596 fidelity Blender tools get absolute paths (pbrbake wrote under C:\)
- #597 rig_ignore: a donor with a second rig (diablo spirit) could not be fitted
- #600 author hd: donor with 4 LODs (diablo) failed on torso_lod4
- #602 review look: fixed 160px canvas crops bosses (diablo 258px)
- integrate leaves the old legacy layers (PD2 Lucion s1/s2 DCCs) when the new COFs drop them; removed by hand
- review clips GH warning ("exported state machine plays skill5") reads as an error; it is the spare-slot host, by design
- review stretch mis-skins diablo-rigged units (native diablo max 329): unusable for this donor
- review look: Lucion lit luminance ~half of diablo (23-25 vs 40-46); diablo inflated by viewer blotches; offer albedo lift in report

The scripts in `src/` read the run folder from `LUCION_RUN` (and the Hunyuan venv python from `HUNYUAN_PY`).
