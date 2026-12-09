#!/bin/sh
# Stage 2: the new mesh into the approved rig (master.remake.blend), loose islands removed, then a preview export.
# Needs LEORIC_WORK (run folder with master.polish.blend, remake/stage1.blend, remake/sword2/sword_baked.blend,
# remake/final/), TK (toolkit checkout) and BLENDER.
set -e
H=$(cd "$(dirname "$0")" && pwd); B="${BLENDER:-blender}"; W="${LEORIC_WORK:?}"; R="$W/remake"
"$B" -b "$W/master.polish.blend" --python-exit-code 1 -P "$H/build2_bl.py" -- "$R/stage1.blend" "$R/sword2/sword_baked.blend" "$W/master.remake.blend" "$R/final" > "$R/build2.log" 2>&1
"$B" -b "$W/master.remake.blend" --python-exit-code 1 -P "$H/islands_bl.py" -- 200 "$W/master.remake.blend" > "$R/islands.log" 2>&1
cd "${TK:?}"; export ASSETKIT_CONFIG="$W/assetkit.toml" PYTHONPATH="$TK"
rm -rf "$R/export" "$R/stage"
"$B" -b "$W/master.remake.blend" -noaudio --python-exit-code 1 --python assetkit/monster3d/blender/author_bl.py -- export "$R/export" > "$R/export.log" 2>&1
py -3 -m assetkit.monster3d author hd "$R/export" "$R/stage" --monster "$W/monster.json" > "$R/hd.log" 2>&1
