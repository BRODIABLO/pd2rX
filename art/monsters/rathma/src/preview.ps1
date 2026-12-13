param([string]$n="back",[int]$f=0)
python -m assetkit.view fx "hd/vfx/particles/m3d/rathmaBone/rathmaBone_fire_$n.particles" --unit hd/character/enemy/rathmabone.json --root stage/overlay --root ../cache/casc/95032 --size 1024x1024 --scale 2.7 --ground "#20212a" --facing $f --clip neutral --t 1.16 --out "review/2/fx_$f" --name $n *> "src/fx_final_$f.log"
