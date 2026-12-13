param([string]$Name,[string]$Step='mesh')
$ErrorActionPreference='Stop'
$root=Split-Path $PSScriptRoot
Set-Location $root
$b=$env:ASSETKIT_M3D_BLENDER
$m="$env:PYTHONPATH/assetkit/monster3d/blender"
$d="$root/parts/$Name"
$cage=if($Name -eq "hands"){.056}else{.029}
$ray=if($Name -eq "hands"){.14}else{.068}
if($Step -eq 'mesh'){
    & $b -b -noaudio --python-exit-code 1 -P src/reduce.py -- $Name *> "high/$Name.reduce.log"
    if($LASTEXITCODE){throw "reduce $Name"}
    Get-Content "high/$Name.reduce.log" -Tail 8
    python -m assetkit.monster3d fidelity pbrbake "$d/part.blend" --size 2048 --cage $cage --ray $ray --out $d *> "$d/bake.log"
    if($LASTEXITCODE){throw "bake $Name"}
    Get-Content "$d/bake.log" -Tail 2
}
if($Step -eq 'apply'){
    & $b -b "$d/part.blend" -noaudio --python-exit-code 1 -P "$m/texture_bl.py" -- apply $d --size 2048 --cage $cage --ray $ray *> "$d/apply.log"
    if($LASTEXITCODE){throw "apply $Name"}
    Get-Content "$d/apply.log" -Tail 8
}
