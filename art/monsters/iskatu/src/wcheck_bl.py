import bpy, collections
o = bpy.data.objects["iskatu"]; names = {g.index: g.name for g in o.vertex_groups}
def region(pred, label):
    c = collections.Counter()
    for v in o.data.vertices:
        if pred(v.co) and v.groups:
            g = max(v.groups, key=lambda g: g.weight); c[names[g.group]] += 1
    print(label, c.most_common(6))
region(lambda p: p.y > 2.0 and abs(p.x) < 0.6 and p.z < 3.5, "TAIL")
region(lambda p: p.y < -0.9 and p.z > 7.7 and p.z < 8.05, "JAWZONE")
region(lambda p: 1.0 < p.y < 2.0 and abs(p.x) < 0.6 and p.z < 4.3, "TAILROOT")
r = bpy.data.objects["rig"].data.bones
for n in ["DemonBackCloth_back_cloth0", "DemonBackCloth_back_cloth1", "back_cloth_BASE"]:
    b = r[n]; print(n, tuple(round(x, 2) for x in b.head_local), tuple(round(x, 2) for x in b.tail_local), b.use_deform, b.parent.name if b.parent else None)
