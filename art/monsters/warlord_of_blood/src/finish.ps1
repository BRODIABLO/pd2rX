param([string]$Name)
& "$PSScriptRoot/part.ps1" $Name apply
if($LASTEXITCODE){throw 'apply failed'}
$d="parts/$Name"
python -c "from PIL import Image;Image.open('$d/orm.png').getchannel('R').save('$d/ao.png')"
python -m assetkit.monster3d fidelity calib --ref doomknight1 --recal --albedo "$d/albedo.png" --orm "$d/orm.png" --gen-ao "$d/ao.png" --gen-metal "$d/metal.png" --gen-rough "$d/roughness.png" --out "$d/calibrated.png" --json "$d/calib.json"
python src/maps.py $Name
