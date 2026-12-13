param([string]$n='back')
python -m assetkit.view fx "hd/vfx/particles/m3d/rathmaBone/rathmaBone_fire_$n.particles" --unit hd/character/enemy/rathmabone.json --root stage/overlay --root ../cache/casc/95032 --size 896x896 --scale 2 --clip neutral --t 1.16 --out "vfx/$n" --name $n *> "src/fx_$n.log"
