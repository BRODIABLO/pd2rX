Set-Location (Split-Path $PSScriptRoot)
$b=$env:ASSETKIT_M3D_BLENDER
foreach($phase in 'raw','assembled'){
 & $b -b fit.blend -noaudio --python-exit-code 1 -P src/assemble.py -- $phase *> "$phase.log"
 if(!(Test-Path "views/$phase/grip.png")){throw $phase}
}
& $b -b master.blend -noaudio --python-exit-code 1 -P src/lit.py *> lit.log
if($LASTEXITCODE){throw 'lit'}
python -m assetkit.monster3d review look --work . --round 1 --root stage/overlay --root casc --unit hd/character/enemy/warlord_of_blood.json --native hd/character/enemy/doomknight1.json --size 224 --facings 0,8,16,24,32,40,48,56 *> look.log
if($LASTEXITCODE){throw 'look'}
python src/sheets.py
if($LASTEXITCODE){throw 'sheets'}
python -m assetkit.monster3d review stages --work . --round 1 stages/raw stages/assembled stages/fitclay stages/baked stages/material stages/game4 stages/game1 --cell 320
Get-ChildItem review/1 -Name
