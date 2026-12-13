param([string]$n)
$ErrorActionPreference='Stop'
$b=$env:ASSETKIT_M3D_BLENDER
$t=$env:PYTHONPATH
$d=Join-Path (Get-Location) "parts/$n"
python src/skin.py $n
& $b -b sculpt.blend --python-exit-code 1 -P src/forge.py -- $n *> "src/$n.log"
if ($LASTEXITCODE){exit 1}
& $b -b "$d/part.blend" --python-exit-code 1 -P "$t/assetkit/monster3d/blender/fidelity_bl.py" -- pbrbake --out $d --high $n --size 2048 --cage .035 --ray .095 *> "$d/bake.log"
if ($LASTEXITCODE){exit 1}
& $b -b "$d/part.blend" --python-exit-code 1 -P "$t/assetkit/monster3d/blender/texture_bl.py" -- apply $d --size 2048 --cage .035 --ray .095 --high $n *> "$d/apply.log"
if ($LASTEXITCODE){exit 1}
& $b -b -P src/posbake_bl.py -- $n *> "$d/pos.log"
