# Zhar texture master prep (after texture_bl.py uv): three texture sets on LOD0 by refine/sets.json face ranges
# (zhar_body, zhar_head, zhar_staff), the staff rigid on staff_M_JNT1 (one weight, child of wrist_R_JNT), and the
# scaled highs from build/stage1.blend appended into collection HIGH_SRC for the per-set PBR bakes.
# Zhar only. blender -b texture/master.blend -P sets_bl.py
import os
import bpy, json
W = os.environ["ZHAR_RUN"]
s = json.load(open(W + "refine/sets.json"))
o = bpy.data.objects["body"]; me = o.data
names = ["zhar_body", "zhar_head", "zhar_staff"]
m0 = me.materials[0] if me.materials else bpy.data.materials.new("zhar_body")
m0.name = "zhar_body"
if not me.materials:
    me.materials.append(m0)
while len(me.materials) < 3:
    m = m0.copy(); m.name = names[len(me.materials)]; me.materials.append(m)
for p in me.polygons:
    p.material_index = 0 if p.index < s["sets"]["head"][0] else 1 if p.index < s["sets"]["staff"][0] else 2
staff_v = sorted({v for p in me.polygons if p.material_index == 2 for v in p.vertices})
for g in o.vertex_groups:
    g.remove(staff_v)
g = o.vertex_groups.get("staff_M_JNT1") or o.vertex_groups.new(name="staff_M_JNT1")
g.add(staff_v, 1.0, "REPLACE")
with bpy.data.libraries.load(W + "build/stage1.blend") as (src, dst):
    dst.objects = [n for n in src.objects if n in ("hi", "hi_head", "hi_staff")]
col = bpy.data.collections.new("HIGH_SRC"); bpy.context.scene.collection.children.link(col)
for h in dst.objects:
    col.objects.link(h); h.hide_render = True
bpy.ops.wm.save_mainfile()
print("SETS", [sum(1 for p in me.polygons if p.material_index == i) for i in range(3)], "staff verts", len(staff_v),
      "highs", [h.name for h in dst.objects])
