$b=$env:ASSETKIT_M3D_BLENDER
foreach ($n in 'paint','clay','seat','raw','bake'){
 $f=if ($n -eq 'raw'){'--factory-startup'}elseif($n -eq 'seat'){'sculpt.blend'}else{'master.blend'}
 & $b -b $f --python-exit-code 1 -P src/gate_bl.py -- $n *> "src/gate_$n.log"
 if ($LASTEXITCODE){exit 1}
}
