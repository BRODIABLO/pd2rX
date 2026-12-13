$b=$env:ASSETKIT_M3D_BLENDER
& $b -b preclips.blend --python-exit-code 1 -P src/robe.py
if ($LASTEXITCODE){exit 1}
python -m assetkit.monster3d fidelity weights fitted.blend --object low_figure --smooth 27 --smooth-alpha .56 --rigid head --report src/weights.json --save weighted.blend
if ($LASTEXITCODE){exit 1}
& $b -b weighted.blend --python-exit-code 1 -P src/direct.py
if ($LASTEXITCODE){exit 1}
& $b -b master.blend --python-exit-code 1 -P "$env:PYTHONPATH/assetkit/monster3d/blender/author_bl.py" -- export export *> src/export.log
if ($LASTEXITCODE){exit 1}
& ./src/pack.ps1
if ($LASTEXITCODE){exit 1}
python src/rebased.py | Tee-Object src/fullstretch.log
& ./src/grid.ps1
python src/targets.py
