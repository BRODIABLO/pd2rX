# Zhar texture chain after the per-set pbrbakes (texture/gen/): calibrate -> apply (normal, AO, ORM) -> recal -> glow.
# Zhar only. bash src/texture.sh   (run from the work folder)
set -e
export PYTHONPATH=$PYTHONPATH ASSETKIT_CONFIG=$ZHAR_RUN/assetkit.toml
BL=$BLENDER
py -3 src/proj_zhar.py
py -3 src/calib_zhar.py > build/calib_zhar.log
$BL -b texture/master.blend -noaudio --python $PYTHONPATH/assetkit/monster3d/blender/texture_bl.py -- apply $ZHAR_RUN/texture --high-npz $ZHAR_RUN/refine/body_high.npz --size 2048 > build/apply.log 2>&1
grep APPLY build/apply.log
for pre in "" set1_ set2_; do
  py -3 -c "from PIL import Image; import shutil; Image.open('texture/${pre}orm.png').convert('RGB').split()[0].save('bake/apply/${pre}ao.png'); shutil.copy('texture/${pre}orm.png','bake/apply/${pre}orm_apply.png')"
  py -3 -m assetkit.monster3d fidelity calib --ref summoner --recal --albedo texture/${pre}albedo.png --gen-ao bake/apply/${pre}ao.png --gen-rough texture/${pre}roughness.png --gen-metal texture/${pre}metal.png --out texture/${pre}orm.png --json build/recal_${pre:-set0_}.json | grep recal
done
py -3 src/glow_orm.py
