# Bake copy of the texture master with the armature in Rest Position: the fitted rig keeps pose offsets (80 bones,
# knees ~1.3, ankles ~2.2), so the skinned LOD0 the bakers evaluate sits away from the highs. General.
# blender -b texture/master.blend -P restpose_bl.py -- out.blend
import bpy, sys
for a in bpy.data.armatures:
    a.pose_position = "REST"
bpy.ops.wm.save_as_mainfile(filepath=sys.argv[sys.argv.index("--") + 1], copy=True)
