# Rathma (#3264)

Both rathmaBone and rathmaBoneClone use rathmabone and the eight-direction $1 hth set.
The manifest hashes the source master.blend (archived as rathma.blend) and the 67 shipped
overlay and Legacy files. The combined mod index and unit mapping are shared files.

## Rebuild in the monster3d work folder

Use the production toolkit revision in manifest.json, Blender 4.5.17 LTS and the site
configuration described in provenance.md. Set PYTHONPATH to the toolkit, ASSETKIT_CONFIG
to the site TOML and ASSETKIT_M3D_BLENDER to Blender. Copy src, monster.json and the brief
into the run, replace <mod> in brief.md with the mod root and use rathma.blend as master.blend.
For mesh reduction set XATLAS_PYTHON to a Python executable with xatlas installed.
The master references external baked maps. Keep the original parts tree and CASC cache.
The WebPs are viewing copies. Sidecar hashes refer to the original PNGs. The readability
comparison with a native render stays in the work folder.

1. Follow the production record in provenance.md for the source meshes, bakes and rig.
   For the finished master run python src/flame_gradient.py and ./src/build4.ps1.
   Keep the binding repair in pack.ps1. HD staging replaces stage/data.
2. Render Legacy with pins.py and classic.json as recorded under Rebuild in provenance.md.
   Run ./src/legacy4.ps1 and python src/audit4.py. Keep the corpse alignment step.
3. Run python -m assetkit.monster3d author index --monster monster.json stage <bin>
   and python src/index_glow.py stage <bin> on the mod's hd/model_lod_desc.bin.
4. Copy stage/overlay/hd and replace global/monsters/$1 from stage/data. Run author check
   against stage and stage/data. For author manifest use master.blend, export, stage,
   a temporary data root containing only stage/data/global, and manifest.json.
   Regenerate after live QA to include game/check.json and crop hashes. Keep captures local.
