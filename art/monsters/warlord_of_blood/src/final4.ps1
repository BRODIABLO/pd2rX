& $b -b round2.blend -noaudio --python-exit-code 1 -P src/rig4.py *> rig4.log
if($LASTEXITCODE){throw 'rig'}
& $b -b master.blend -noaudio --python-exit-code 1 -P src/check4.py *> check4.log
Get-Content check4.log -First 12
python -m assetkit.monster3d fidelity grip master.blend --hand R_Wrist --weapon-material sword --grip-half .145 --report grip4.json *> grip4.log
python -m assetkit.monster3d fidelity gripframes master.blend --hand R_Wrist --weapon-material sword --thumb '-.216,-.115,-.224' --tip '-3.5,-.55,.6' --report frames4.json *> frames4.log
Get-Content frames4.log -Tail 10
& $b -b master.blend -noaudio --python-exit-code 1 -P "$m/blender/author_bl.py" -- export export *> export4.log
if($LASTEXITCODE){throw 'export'}
python -m assetkit.monster3d author hd --monster monster.json export stage *> stage4.log
if($LASTEXITCODE){throw 'hd'}
python src/states3.py *> states4.log
if($LASTEXITCODE){throw 'states'}
python -m assetkit.monster3d review clips --work . --round 4 --root stage/overlay --root casc --unit hd/character/enemy/warlord_of_blood.json --monster monster.json --scale 2 --size 320 --facings 0,8,16,24,32,40,48,56 *> clips4.log
Get-Content clips4.log -Tail 16
