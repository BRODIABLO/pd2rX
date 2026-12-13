# Iskatu pilot: techniques, failures, dependencies, lessons

Running log for the later `d2r-monster-author` skill. Coordinates: Blender, x = the monster's left, -y = forward, z up,
feet at z 0, crest top 9.66 (donor `megademon1` units).

## Pipeline as run

| Step | Script | Notes |
|-|-|-|
| Refs | owner images in `ref/` | front, side (its left side), back, 3/4, head (roar), hand/foot; flat grey background |
| Silhouettes | `mask_*.npy` | front sheet's cast-pose inset removed by hand (manual step) |
| Body image-to-3D | `run_triposg.py` on `front_rgba.png` | TripoSG, seed 42, 50 steps, cfg 7, octree depth 9, no flash decoder |
| Align | `ai_to_npz.py` | glTF (x, y up, faces +z) -> (x, -z, y); height to 9.66; x centred; chest slice centred on the rig's spine y |
| Head image-to-3D | `crop_rgba.py` + `run_triposg.py` | crop of the side ref only; full model resolution for the head |
| Head fit | `headfit.py` | crop silhouette box -> side-ref world box; width from the front ref at eye height; neck taper |
| Graft | `graft_bl.py` + `islands.py` | capped bisects, the head's neck cut to a cylinder, voxel remesh 0.01, seam smoothed, specks dropped |
| Joints | `joints.py` -> `joints.json`; `overlay.py` checks them on renders | 71 donor bones moved; tail on the back-cloth chain |
| Build | `build_ai_bl.py` | fit rig (align_roll keeps roll), symmetrise high (+x onto -x), decimate to 40k (stock 36-52k), bone heat on fitted bones only, nearest-vertex weights for islands bone heat skips, smart UV |
| Pose test | `pose_bl.py`, `wcheck_bl.py` | stress pose renders; dominant-bone counts per region |
| Texture (v1) | `tex_bl.py` | procedural: vertex masks (thin = ray inward < 0.24), Voronoi scales, AO; baked albedo/normal/roughness 2048 |
| Texture (v2) | `proj_bl.py` + `proj.py` | the owner's paintings projected per texel with a depth test; scars painted out; symbols drawn on |
| Symbols | `glyphs.py` | original marks, front-projected, chest and arms only |
| Clips | `anim_bl.py` | zero-based game frames mapped to Blender 0–100, rotations about rest axes, mesh-based grounding |
| Review | `animsheet_bl.py` + `sheet.py`, `look_bl.py`, `preview_bl.py`, `cmp.py` | contact sheet per mode with event frames boxed |
| Export | toolkit `author_bl.py export/render`, `author hd/legacy/check/sheet` | all modes agree on the first run |

## Dependencies

- TripoSG (MIT) at fc5c4099, in its own venv (Python 3.13, torch 2.11 cu128). Pins that matter: `diffusers==0.32.2`
  (0.43 dropped `LayerNorm` from `diffusers.models.normalization`), `transformers<4.50`.
- `diso` is not built (no CUDA toolkit): patched import to `DiffDMC = None`, run with `use_flash_decoder=False`
  (hierarchical skimage extraction). Fine at depth 9.
- No RMBG-1.4 (non-commercial licence): feed RGBA with alpha from the flat background.
- Blender 4.5 LTS (EEVEE Next, Cycles GPU for bakes), opencv, scipy, trimesh in the venv.

## Failed approaches and why

- Scripted SDF blockout from silhouettes: toy-like; rejected by the owner. Image-to-3D is required for organic forms.
- One full-body TripoSG pass: body good, head mushy (the head gets a small share of the 512^3 grid). Generate the head
  (and probably hands/feet) from their own crops and graft.
- Procedural Voronoi scales: read as cracked pavement next to the concept. Projecting the approved concept paintings
  gives the real scale pattern and colour.
- Adding separate rope-coil parts at the wrists: the AI mesh already modelled the wraps; extra parts floated outside.
- Voxel remesh of meshes with open cuts: OpenVDB fill leaks and makes a thin double shell (speckled shading
  everywhere). Every piece must be closed: bisect with `use_fill`, or boolean-intersect with a closed cutter.
- A head crop that includes the shoulder: TripoSG builds a shoulder plate under the head; cut the head above it and keep
  only its neck inside a cylinder.
- Pressing the body's old chin back to a flat plane leaves a visible wall.
- Exact boolean (intersect with a cylinder) on the TripoSG head left it open: speckle again. Capped bisects stay closed.
- A box-cut neck piece shows its flat walls wherever the head's neck is thicker than the body's.
- What worked: morph the head's neck onto the body's neck (per height and angle around the neck axis, radius scaled to
  the body outline held at the cut height, bilinear over a smoothed ratio grid, 3% inside so the cut leaves no lip,
  full below z 7.75, fading out by 8.05), then cut both flat in that region and voxel-fuse. Nearest-bin lookup
  terraced; a target outline above the cut copied the old chin forward.
- Faint slits remain at the cut line on close inspection (owner: "looks fine"); a later pass could fuse by SDF instead.

## Gotchas

- TripoSG treats the crop as a front view: a profile crop comes out with the snout toward -x; turn it a quarter
  (snout -x -> -y is (x, y) -> (-y, x)). Check orientation on a render before fitting (I fitted it backwards once).
- TripoSG centres the whole silhouette, tail included: re-centre the trunk, not the bounding box.
- Rotations keyed down a chain add up: give a tail lift and swing as tip totals, spread over the chain.
- Workbench `TEXTURE` colour shows grey when the active image node is not the albedo; use EEVEE for look checks.
- A Python one-liner with `python -` and an empty heredoc can hang on the Windows `python` store stub; call the venv
  interpreter by path.
- Blender relative output paths resolve against C:\ in background mode: pass absolute paths.

## Manual interventions so far

- Removing the front sheet's cast-pose inset from its mask.
- Choosing the head crop boxes and the TripoSG seed (from a 2 x 2 render sheet).
- Head-graft constants (cut heights, neck cylinder) tuned by eye on renders.
- Joint positions: hand-placed from references, then tail and eyes measured on the mesh.

## Provenance notes

- For #3268 the manifest input `master.blend` is the committed `iskatu.blend`, SHA-256
  `135c57ea8fb9e1af1ed9746d21bbd48d1be454a3259e93f59fe68c87ed3bf5ea`.
  The original pilot hashed the full master before `strip_bl.py` removed the HIGH bake source.
- `legacy_iskatu.json` in the manifest is the build report of `author legacy`, not a shipped file.
- The state machine is the donor's: it lists attack2, block, cast and skill2-4 states with no clip. Iskatu's monstats2
  has none of those modes, so they never play.

## Animation remaster (#3268)

Start from the retained master at `af85ab87`. Copy it to a scratch `master.blend` and run
`blender -b master.blend -noaudio --python-exit-code 1 --python /path/to/src/anim_bl.py` in Blender 4.5.17.
The script saves in place. Export that copy with the steps in [Original monsters](../../../../docs/features/original-monsters.md).
Only the seven actions change. The shipped bind, weights, mesh, maps and state bindings stay intact.

Hand-keyed after studying the native HD megademon1 walk, attack, hit and death. The walk loads each support leg,
the claw extends on A1 frame 7 and the staggered palms cast on S1 frame 7. The hit snaps back then recovers.
The death drops onto one side and holds the corpse pose from frame 20 through DD. Reviewed at game scale
before export, including wrist clearance, foot contact and the final body position.

The pilot's Legacy framing cut into the lower edge on GH, DT and DD. Moving the render anchor up by 20 pixels
leaves room for the tail and prone body. The encoder subtracts this anchor from the sprite coordinates.
All 552 oversampled renders clear the edges by at least 30 pixels at 2×.

Before `author check` and `author manifest`, copy the shipped `global/monsters/!8/cof/*.cof` into the
Legacy output and `hd/character/enemy/pd2r_iskatu/iskatu_orm.texture` into the HD overlay at those same paths.
The exporter fits new hover boxes to the animation and regenerates the ORM with a different hash.
Keep the original click targets and material. Only `combined.animations` and the seven DCCs ship anew.

## In-game check (2026-12-08, Slot 4, Hell, PR #3111 head 31c60471)

- HD and Legacy: neutral, walk, attack, cast (fire and cold missiles leave on the event), death and corpse all play;
  name, life bar and hover outline target it; no crash, no assert.
- The Legacy hover highlight brightens the sprite to pale grey; without the cursor it is dark blue-grey as in HD.
- Get-hit was not seen: a level-99 test character kills it in one hit, and `cheat mongod 1` (no damage) gives no
  hit recovery. GH timing is checked offline (`author check`).
- `blz-log`: one "Failed to find an animation state" line each for modes 12 and 8, the same one-off lookup stock
  units (sandleaper1, swords) log; both modes play.
- Without `god 1`, Iskatu's Hell spells kill a level-99 test character quickly; turn god on before spawning it.
