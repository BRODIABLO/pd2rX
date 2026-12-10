# Zhar: lows (build/stage1.blend) -> mesh.npz/refine -> rig fit -> texture master -> rest copy -> per-set pbrbakes ->
# texture/gen + face-id rasters. Then: bash src/texture.sh, then src/master.sh. Zhar only. bash src/rebuild.sh
set -e
export PYTHONPATH=$PYTHONPATH ASSETKIT_CONFIG=$ZHAR_RUN/assetkit.toml ASSETKIT_M3D_BLENDER=$BLENDER
BL=$BLENDER; TB=$PYTHONPATH/assetkit/monster3d/blender; W=$ZHAR_RUN
$BL -b build/stage1.blend -noaudio -P src/export_npz_bl.py 2>&1 | grep -E 'NPZ|Error|Trace'
$BL -b rig/rig.blend -noaudio --python src/rig_wrap_bl.py -- rig/rig.json mesh.npz rig --fit refine.json 2>&1 | grep -E 'RIGFIT|Error|Trace' | cut -c1-400
cp rig/fit.blend texture/master.blend
$BL -b texture/master.blend -noaudio --python $TB/texture_bl.py -- uv refine/body.npz 2>&1 | grep -iE 'error|trace' || true
$BL -b texture/master.blend -noaudio -P src/sets_bl.py 2>&1 | grep -E 'SETS|Error|Trace'
$BL -b texture/master.blend -noaudio -P src/restpose_bl.py -- $W/texture/bake_rest.blend 2>&1 | grep -iE 'error|trace' || true
for h in hi:body hi_head:head hi_staff:staff; do
  py -3 -m assetkit.monster3d fidelity pbrbake $W/texture/bake_rest.blend --out $W/bake/pbr_${h##*:} --high ${h%%:*} --object body --size 2048 2>&1 | tail -1 | cut -c1-200
done
mkdir -p texture/gen
cp bake/pbr_body/{albedo,roughness,metal}.png texture/gen/
for k in albedo roughness metal; do cp bake/pbr_head/set1_$k.png texture/gen/; cp bake/pbr_staff/set2_$k.png texture/gen/; done
py -3 src/fid.py
