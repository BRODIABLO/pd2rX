# Zhar the Mad (#3188): build scripts

Run folder and tools come from the environment: `ZHAR_RUN` (the monster3d work folder: `monster.json`, `master.blend`,
`export/`, `stage/`, `render/`, `data/`), `M3D_WORK` (its parent), `PYTHONPATH` (d2rAI-toolkit checkout), `BLENDER`, `XATLAS_PYTHON` (any Python with xatlas).
Chain: `src/master.sh` / `src/rigclips.sh` (export, `hd_wrap.py`, `glow_fx.py`), then `author render`, `legacy_violet.py` (render -> render_violet, gain 2.5), `author legacy`,
`author index` plus `index_glow.py` (the glow models' LOD records). `provenance.md` has the full record.
`zhar.blend` already carries `robeweights_bl.py` then `deathfold_bl.py` (#3269: run once each, in that order, on the
#3190 master; do not run them again). Rebuild from it: `author_bl.py export` -> `hd_wrap.py` -> `glow_fx.py stage/overlay --models`
(glow models from the new torso; masks, effects and unit JSON kept) -> `author index` + `index_glow.py` on
`files/data/hd/model_lod_desc.bin` -> `author_bl.py render` (all modes) -> `legacy_violet.py` -> `author legacy`.
