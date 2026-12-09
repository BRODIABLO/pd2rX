#!/bin/sh
# Rig pass 2: master.remake.blend -> master.rig.blend (the shipped master; committed stripped as ../../leoric.blend).
# Needs LEORIC_WORK (the run folder with master.remake.blend) and BLENDER. hands.json, motion.py
# and ../common_arm.py are committed; polish2_bl.py imports motion and common_arm from $LEORIC_WORK/anim, so copy them
# there first.
set -e
H=$(cd "$(dirname "$0")" && pwd); B="${BLENDER:-blender}"; W="${LEORIC_WORK:?}"
mkdir -p "$W/rig2" "$W/anim"; cp "$H/hands.json" "$W/rig2/"; cp "$H/motion.py" "$H/../common_arm.py" "$W/anim/"
"$B" -b "$W/master.remake.blend" -noaudio --python-exit-code 1 --python "$H/meas_bl.py"          # rig2/islands.npy: 0 body, 1 head, 2 sword
LEO_SMOOTH=30 "$B" -b "$W/master.remake.blend" -noaudio --python-exit-code 1 --python "$H/fix_bl.py" -- "$W/rig2/t_fix.blend"
LEO_RPDOWN=0.5 "$B" -b "$W/rig2/t_fix.blend" -noaudio --python-exit-code 1 --python "$H/polish2_bl.py" -- "$W/master.rig.blend" \
  neutral walk attack1 attack2 cast gethit death dead
"$B" -b "$W/master.rig.blend" -noaudio --python-exit-code 1 --python "$H/../strip_bl.py" -- "$H/../../leoric.blend"
