# Clear the armature's leftover pose (rig_bl leaves 80 bones posed, knees ~1.3, ankles ~2.2, likely its stress test) so
# the master's mesh matches its rest at any frame without an action, and set Pose Position back on for the clips.
# General. blender -b master.blend -P clearpose_bl.py
import bpy
from mathutils import Quaternion, Vector
for o in bpy.data.objects:
    if o.type == "ARMATURE":
        o.data.pose_position = "POSE"
        for pb in o.pose.bones:
            pb.location = Vector(); pb.rotation_quaternion = Quaternion(); pb.rotation_euler = (0, 0, 0); pb.scale = (1, 1, 1)
bpy.ops.wm.save_mainfile()
