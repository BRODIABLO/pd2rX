# Zhar Phase 3: weighted master (rig3/weights.blend from `fidelity weights`) -> master.blend -> native summoner clips
# (monster.json "from") -> hand keys (src/keys_bl.py) -> drop walk/gethit -> export -> hd_wrap -> glow_fx.
# bash src/rigclips.sh [nokeys]
set -e
export PYTHONPATH=$PYTHONPATH ASSETKIT_CONFIG=$ZHAR_RUN/assetkit.toml
export ASSETKIT_M3D_MONSTER=$ZHAR_RUN/monster.json
BL=$BLENDER; TB=$PYTHONPATH/assetkit/monster3d/blender
cp rig3/weights5.blend master.blend   # = weights.blend + src/hops_bl.py (far weights trimmed after smoothing) + src/strays_bl.py + src/parts_bl.py
$BL -b master.blend -noaudio -P src/clearpose_bl.py 2>&1 | grep -iE 'error|trace' || true
$BL -b master.blend -noaudio --python $TB/clips_bl.py -- clips monster.json rig/classification.json --landmarks rig/landmarks.json --native summoner=native/summoner.npz --report clips/report.json 2>&1 | grep -iE '^clip|clips:|error|trace' || true
[ "$1" = nokeys ] || $BL -b master.blend -noaudio --python src/keys_bl.py 2>&1 | grep -E '^keys|Error|Trace' 
$BL -b master.blend -noaudio --python src/dropacts_bl.py -- walk,gethit 2>&1 | grep -E 'actions:|Error'
rm -rf export stage
$BL -b master.blend -noaudio --python $TB/author_bl.py -- export $ZHAR_RUN/export 2>&1 | grep -iE '^lod|error|trace' | tail -6
py -3 src/hd_wrap.py author hd --monster monster.json export stage 2>&1 | grep -E '^hd:|^lod 0|Error|Trace|hd_wrap'
py -3 src/glow_fx.py stage/overlay | cut -c1-300
