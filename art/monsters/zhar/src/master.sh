# Zhar: texture master -> master.blend (pose cleared, placeholder clips, no walk/gethit actions: Zhar has no WL/GH
# modes and they would take the spare slots attack1/skill2 need) -> export/ -> HD unit in stage/overlay (src/hd_wrap.py)
# -> per-set glow layer (src/glow_fx.py). Zhar only. bash src/master.sh
set -e
export PYTHONPATH=$PYTHONPATH ASSETKIT_CONFIG=$ZHAR_RUN/assetkit.toml
export ASSETKIT_M3D_MONSTER=$ZHAR_RUN/monster.json
BL=$BLENDER; TB=$PYTHONPATH/assetkit/monster3d/blender
cp texture/master.blend master.blend
$BL -b master.blend -noaudio -P src/clearpose_bl.py 2>&1 | grep -iE 'error|trace' || true
mkdir -p clips
$BL -b master.blend -noaudio --python $TB/clips_bl.py -- clips monster.json rig/classification.json --landmarks rig/landmarks.json --report clips/report.json 2>&1 | grep -iE 'error|trace' || true
$BL -b master.blend -noaudio --python src/dropacts_bl.py -- walk,gethit 2>&1 | grep -E 'actions:|Error'
rm -rf export stage
$BL -b master.blend -noaudio --python $TB/author_bl.py -- export $ZHAR_RUN/export 2>&1 | grep -iE '^lod|error|trace' | tail -6
py -3 src/hd_wrap.py author hd --monster monster.json export stage 2>&1 | grep -E '^hd:|^lod 0|Error|Trace|hd_wrap'
py -3 src/glow_fx.py stage/overlay | cut -c1-300
