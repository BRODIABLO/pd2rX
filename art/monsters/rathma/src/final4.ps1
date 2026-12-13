$b=$env:ASSETKIT_M3D_BLENDER
$a="$env:PYTHONPATH/assetkit/monster3d/blender/author_bl.py"
& $b -b master.blend --python-exit-code 1 -P $a -- export export *> src/export4.log
if ($LASTEXITCODE){exit 1}
& ./src/pack.ps1
if ($LASTEXITCODE){exit 1}
python -m assetkit.monster3d review clips --work . --unit hd/character/enemy/rathmabone.json --monster monster.json --root stage/overlay --root ../cache/casc/95032 --round 4 --size 392 --clips DT,DD
python src/contract4.py
python src/tiles4.py
python src/rebased4.py *> src/stretch4.log
