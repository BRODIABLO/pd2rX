$b=$env:ASSETKIT_M3D_BLENDER
python src/grade.py
if ($LASTEXITCODE){exit 1}
& $b -b master.blend --python-exit-code 1 -P "$env:PYTHONPATH/assetkit/monster3d/blender/author_bl.py" -- export export *> src/export4.log
if ($LASTEXITCODE){exit 1}
& ./src/pack.ps1
if ($LASTEXITCODE){exit 1}
python src/vfxcheck.py
python -m assetkit.monster3d review clips --work . --unit hd/character/enemy/rathmabone.json --monster monster.json --root stage/overlay --root ../cache/casc/95032 --round 4 --size 392 | Tee-Object src/clips4.log
if ($LASTEXITCODE){exit 1}
python src/contract4.py
if ($LASTEXITCODE){exit 1}
python -m assetkit.monster3d review look --work . --round 4 --unit hd/character/enemy/rathmabone.json --native hd/character/enemy/mephisto.json --root stage/overlay --root ../cache/casc/95032 --size 352 --facings 0,8,16,32 --clip neutral
