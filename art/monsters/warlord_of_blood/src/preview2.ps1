$b=$env:ASSETKIT_M3D_BLENDER
$m="$env:PYTHONPATH/assetkit/monster3d"
Set-Location (Split-Path $PSScriptRoot)
& $b -b round1.blend -noaudio --python-exit-code 1 -P src/final2.py *> fit.log
if($LASTEXITCODE){throw 'assemble'}
python -m assetkit.monster3d fidelity islands master.blend --min-faces 100 --keep 20 --report islands.json *> islands.log
python -m assetkit.monster3d fidelity grip master.blend --hand R_Wrist --weapon-material sword --grip-half .145 --report grip.json *> grip.log
& $b -b master.blend -noaudio --python-exit-code 1 -P "$m/blender/author_bl.py" -- export export *> export.log
if($LASTEXITCODE){throw 'export'}
Get-Content export.log -First 6
python -m assetkit.monster3d author hd --monster monster.json export stage *> stage.log
if($LASTEXITCODE){Get-Content stage.log -Tail 10;throw 'hd'}
python -m assetkit.monster3d fidelity lumcmp --ref doomknight1 --root stage/overlay --asset hd/character/enemy/warlord_of_blood.json --dir64 0,16,32,48 --size 320x320 --out lum --json lum.json *> lum.log
Get-Content lum.log -Tail 8
