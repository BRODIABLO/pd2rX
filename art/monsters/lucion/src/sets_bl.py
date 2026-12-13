# Lucion only: texture set 1 (the head's own UV atlas) on the faces after refine/sets.json body_faces.
import bpy, json, os
s = json.load(open(os.environ["LUCION_RUN"].rstrip("/") + "/" + "refine/sets.json"))
o = next(o for o in bpy.data.objects if o.type == "MESH" and any(m.type == "ARMATURE" for m in o.modifiers))
m0 = o.data.materials[0]; m0.name = "lucion_body"
m1 = m0.copy(); m1.name = "lucion_head"; o.data.materials.append(m1)
for p in o.data.polygons:
    p.material_index = 1 if p.index >= s["body_faces"] else 0
bpy.ops.wm.save_mainfile(); print("SETS", len(o.data.materials), sum(p.material_index for p in o.data.polygons))
