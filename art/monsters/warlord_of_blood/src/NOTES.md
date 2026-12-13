# Warlord of Blood production notes

Use the toolkit revision in the manifest, Blender 4.5.17 and a configured AssetKit native cache.
Work outside the repository. Set PYTHONPATH to the toolkit root, ASSETKIT_CONFIG to the local
configuration, and ASSETKIT_M3D_BLENDER to Blender. Copy the contents of this monster directory
to that working directory. The master uses relative images in parts. Keep them together.

The approved reference PNGs are in ref. The historical production log calls this set concept.
Set XATLAS_PYTHON to a Python interpreter with xatlas for upstream reduction.
The scripts for preparing TRELLIS.2 parts, assembling, painting and fitting the mesh and keying
the rig document the upstream work. They use intermediate meshes, bakes and round saves from
the production cache. The committed master starts after these steps, with one 50,188-face mesh,
121 bones and eleven actions. High resolution bake meshes are omitted. The portable script
parents the mesh to the rig so the classic camera gets all eight yaw angles.

Run in PowerShell from the work directory. Use absolute output paths for Blender.

```powershell
$bl = $env:ASSETKIT_M3D_BLENDER
$script = "$env:PYTHONPATH/assetkit/monster3d/blender/author_bl.py"
& $bl -b warlord_of_blood.blend -noaudio --python-exit-code 1 -P $script -- export "$PWD/export"
python -m assetkit.monster3d author hd --monster monster.json export stage
python src/states3.py
& $bl -b warlord_of_blood.blend -noaudio --python-exit-code 1 -P $script -- render monster.json "$PWD/render" --ss 2
python -m assetkit.monster3d author legacy --monster monster.json render data
python -m assetkit.monster3d author check --monster monster.json stage data
python src/sheet.py
python -m assetkit.monster3d author manifest --monster monster.json warlord_of_blood.blend export stage data manifest.json
```

Always apply states3 after staging HD. It removes the separate donor axe, effects and variant
references, normalizes Walk to mode 2 and checks the four step-zero SQ states.
The sheet wrapper adds the native CASC root for shared resources and
requests attack2 for S2, which hosts the skill2 action. Compare the paired rows by direction.
Index the staged model with author index as described in the original monster art guide.

The repository manifest uses the committed blend name, includes the 25 external texture
hashes and lowercases Legacy paths. Exclude intermediate export and Legacy report JSON.
The shared model index and unit lookup tables are maintained separately.

## HD playback check

The client reported weapon class 0 lookup failures for Walk (2), Dead (12), SQ (14)
and Attack1 (4) in the first run. Only Walk recurred during the attachment recheck.
The warning gives neither the requested skill and step nor the selected fallback.
Walk, Dead and Attack1 each have a single hth binding. SQ selects by skill at step
zero (486, 579, 578 or 429). A generic SQ alias could hide a missed skill lookup.
Keep these bindings and timings until the failing lookup can be identified.

The diagnostic AI build showed a moving spin during SQ, a melee swing during A1
and walking during WL. The trace records mode and position, so it cannot confirm
every skill or distinguish Blaze from Blink by their shared cast clip.
