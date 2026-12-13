param([string[]]$Names=@('front','head','sword','shield','hands'))
foreach($a in $Names){
 $d="parts/$a"
 if(!(Test-Path "$d/ao.png")){continue}
 $floor=if($a -eq 'front'){.833}else{.64}
 python -m assetkit.monster3d fidelity calib --ref doomknight1 --recal --albedo "$d/gilt.png" --orm "$d/orm.png" --gen-ao "$d/ao.png" --gen-metal "$d/metal.png" --gen-rough "$d/roughness.png" --out "$d/giltorm.png" --json "$d/giltorm.json" --metal-lum 0.31,0.70 --occ-floor $floor *> "$d/giltorm.log"
 if($LASTEXITCODE){throw "calib $a"}
}
