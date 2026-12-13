python src/stagespec.py
$env:ASSETKIT_M3D_MONSTER=(Resolve-Path src/stagespec.json).Path
if ($LASTEXITCODE){exit 1}
python -m assetkit.monster3d author hd export stage *> src/hd.log
if ($LASTEXITCODE){exit 1}
python -m assetkit.monster3d.s5_glow stage/overlay --sets "0=parts/figure/glow.png,1=parts/cathedral/glow.png" --set-rgb 48,153,255 --mask-size 2048 --die-fade --report vfx/glow.json *> src/glow.log
if ($LASTEXITCODE){exit 1}
python src/emitters.py stage/overlay *> src/emitters.log
if ($LASTEXITCODE){exit 1}
python src/slots.py
if ($LASTEXITCODE){exit 1}
$env:ASSETKIT_M3D_MONSTER=(Resolve-Path monster.json).Path
