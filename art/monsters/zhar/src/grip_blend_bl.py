# Blend the left arm of `fidelity grip --two-hand` (solved on every frame of attack1, saved to <grip.blend>) into
# master.blend's attack1 by SPEC['attack1']['grip'] (src/keys_bl.py): the off hand joins the shaft for the windup and
# strike only, then releases back to the rest hold. Blender -b master.blend -P src/grip_blend_bl.py -- <grip.blend>
import bpy, sys, importlib.util
from pathlib import Path
from mathutils import Quaternion

src = str(Path(sys.argv[sys.argv.index('--') + 1]).resolve())
spec = importlib.util.spec_from_file_location('kz', str(Path(__file__).with_name('keys_bl.py')))
# keys_bl runs on import; read its tables only
text = Path(spec.origin).read_text()
ns = {}
exec(text[:text.index('def ev(')], {'bpy': bpy, 'math': __import__('math')}, ns)
exec(text[text.index('def ev('):text.index('AX = ')], ns)
w_keys, ev = ns['SPEC']['attack1']['grip'], ns['ev']
BONES = ['shoulder_L_JNT', 'elbow_L_JNT']

with bpy.data.libraries.load(src) as (a, b):
    b.actions = ['attack1']
g = b.actions[0]
act = bpy.data.actions['attack1']
rig = bpy.data.objects['rig']
FR = 100


def curve(action, bone):
    dp = 'pose.bones["%s"].rotation_quaternion' % bone
    fc = {f.array_index: f for f in action.fcurves if f.data_path == dp}
    return lambda f: Quaternion([fc[i].evaluate(f) for i in range(4)])


worst = 0
for bone in BONES:
    mine, theirs = curve(act, bone), curve(g, bone)
    vals = []
    for f in range(FR + 1):
        w = ev(w_keys, f / FR)
        q0, q1 = mine(f).normalized(), theirs(f).normalized()
        if q0.dot(q1) < 0:
            q1 = -q1
        vals.append(q0.slerp(q1, w))
    dp = 'pose.bones["%s"].rotation_quaternion' % bone
    for fc in [fc for fc in act.fcurves if fc.data_path == dp]:
        act.fcurves.remove(fc)
    pb, prev = rig.pose.bones[bone], None
    for f, q in enumerate(vals):
        if prev is not None and q.dot(prev) < 0:
            q = -q
        prev = q
        pb.rotation_quaternion = q
        pb.keyframe_insert('rotation_quaternion', frame=f, group=bone)
bpy.data.actions.remove(g)
bpy.ops.wm.save_mainfile()
print('gripblend attack1: %s blended by the grip weight' % ', '.join(BONES))
