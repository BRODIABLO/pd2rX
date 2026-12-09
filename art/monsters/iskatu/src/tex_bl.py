"""Blender: master.blend -> baked albedo / normal / roughness for LOD0, from a procedural material on the high body.

  blender -b master.blend -noaudio --python tex_bl.py -- joints.json symbols.png out_dir [--size 2048]

Masks per high-body vertex (colour attribute "mask"): R spike glow, G claw/fang ivory, B ventral, A wrist wrap.
A part is "thin" where a ray cast inward along -normal leaves the body within THIN units: spikes, claws, fangs, horns.
Colours follow the approved design: navy scales, steel-blue ventral, glowing blue spines and eyes, ivory claws, rope
wraps, ember symbol scars on chest and arms only. Saves the master with LOD0's material wired to the baked maps.
"""
import json
import math
import os
import sys

import bpy
from mathutils import Vector
from mathutils.bvhtree import BVHTree

a = sys.argv[sys.argv.index("--") + 1:]
J = {k: (Vector(h), Vector(t)) for k, (h, t) in json.load(open(a[0])).items()}
sym_path, out = os.path.abspath(a[1]), os.path.abspath(a[2])
SIZE = int(a[a.index("--size") + 1]) if "--size" in a else 2048
THIN = 0.24
os.makedirs(out, exist_ok=True)
sc = bpy.context.scene
hi, lo = bpy.data.objects["body_high"], bpy.data.objects["iskatu"]


def smooth(e0, e1, x):
    t = min(1.0, max(0.0, (x - e0) / (e1 - e0)))
    return t * t * (3 - 2 * t)


def seg_dist(p, h, t):
    """Distance from p to segment h-t and the parameter along it."""
    d = t - h; s = max(0.0, min(1.0, (p - h).dot(d) / d.length_squared))
    return (p - (h + d * s)).length, s


# 1. per-vertex masks on the high body
hi.hide_set(False)
me = hi.data
bvh = BVHTree.FromObject(hi, bpy.context.evaluated_depsgraph_get())
eyes = [J["L_eyeball"][0], J["R_eyeball"][0]]
CORE = [J[n] for n in ("DemonSpine_spine0", "DemonSpine_spine1", "DemonSpine_spine3", "DemonNeck_neck0", "DemonNeck_neck1",
                       "back_cloth_BASE", "DemonBackCloth_back_cloth0", "DemonBackCloth_back_cloth1",
                       "DemonBackCloth_back_cloth2", "DemonBackCloth_back_cloth3", "back_cloth_base_END")]
col = me.color_attributes.new("mask", "FLOAT_COLOR", "POINT")
vals = []
for v in me.vertices:
    p, n = v.co, v.normal
    hit = bvh.ray_cast(p - n * 1e-3, -n, 1.0)
    th = hit[3] if hit[0] is not None else 1.0
    thin = 1.0 - smooth(0.6 * THIN, THIN, th)
    ax = abs(p.x)
    hand = ax > 1.8 and p.z < 5.3
    foot = p.z < 0.5
    fang = p.y < -0.9 and 7.9 < p.z < 8.6        # grafted head: mouth line z 8.4, fang tips 8.1
    claw = thin * (1.0 if (hand or foot or fang) else 0.0)
    spike = thin * (1.0 - smooth(0.35, 0.55, ax)) * (0.0 if fang else 1.0) * (1.0 if p.z > 0.15 else 0.0)
    if p.z < 7.6:  # below the head: only spikes standing off the spine/tail core glow, not the thin tail tip itself
        spike *= smooth(0.22, 0.34, min(seg_dist(p, h, t)[0] for h, t in CORE))
    spike = max(spike, 1.0 - smooth(0.0, 0.09, min((p - e).length for e in eyes) - 0.05))  # eyes glow too
    vent = smooth(0.25, 0.6, -n.y) * (1.0 - smooth(0.8, 1.2, ax)) * smooth(2.4, 3.0, p.z) * (1.0 - smooth(7.6, 8.1, p.z))
    wrap = 0.0
    for pre in ("L_", "R_"):
        dd, s = seg_dist(p, *J[pre + "DemonArm_ForeArm"])
        if dd < 0.75:
            wrap = max(wrap, smooth(0.62, 0.68, s) * (1.0 - smooth(0.88, 0.94, s)) * (1.0 - thin))
    vals += [spike, claw, vent, wrap]
col.data.foreach_set("color", vals)

# 2. procedural material on the high body
mat = bpy.data.materials.new("iskatu_src"); mat.use_nodes = True
nt = mat.node_tree; N = nt.nodes; L = nt.links
N.clear()
o = N.new("ShaderNodeOutputMaterial"); em = N.new("ShaderNodeEmission")
L.new(em.outputs[0], o.inputs["Surface"])
attr = N.new("ShaderNodeAttribute"); attr.attribute_name = "mask"
sep = N.new("ShaderNodeSeparateColor"); L.new(attr.outputs["Color"], sep.inputs[0])
amask = attr.outputs["Alpha"]
tc = N.new("ShaderNodeTexCoord")
vor = N.new("ShaderNodeTexVoronoi"); vor.feature = "DISTANCE_TO_EDGE"; vor.inputs["Scale"].default_value = 9.0
L.new(tc.outputs["Object"], vor.inputs["Vector"])
edge = N.new("ShaderNodeMapRange"); edge.inputs[1].default_value = 0.0; edge.inputs[2].default_value = 0.08
L.new(vor.outputs["Distance"], edge.inputs[0])            # 0 on scale seams, 1 inside a scale
noise = N.new("ShaderNodeTexNoise"); noise.inputs["Scale"].default_value = 3.0
L.new(tc.outputs["Object"], noise.inputs["Vector"])
ao = N.new("ShaderNodeAmbientOcclusion"); ao.inputs["Distance"].default_value = 0.25; ao.samples = 16


def rgb(c):
    n = N.new("ShaderNodeRGB"); n.outputs[0].default_value = (*c, 1.0); return n.outputs[0]


def mix(fac, c0, c1):
    m = N.new("ShaderNodeMix"); m.data_type = "RGBA"
    L.new(fac, m.inputs["Factor"]); L.new(c0, m.inputs["A"]); L.new(c1, m.inputs["B"])
    return m.outputs["Result"]


def mul(x, y):
    m = N.new("ShaderNodeMath"); m.operation = "MULTIPLY"
    L.new(x, m.inputs[0]); L.new(y, m.inputs[1]); return m.outputs[0]


# navy scales: darker seams, slight hue noise; steel-blue ventral plates
c = mix(edge.outputs[0], rgb((0.012, 0.016, 0.035)), rgb((0.030, 0.045, 0.110)))
c = mix(noise.outputs["Fac"], c, mix(edge.outputs[0], rgb((0.010, 0.014, 0.030)), rgb((0.040, 0.050, 0.120))))
c = mix(sep.outputs["Blue"], c, mix(edge.outputs[0], rgb((0.040, 0.060, 0.110)), rgb((0.120, 0.170, 0.270))))
c = mix(amask, c, mix(noise.outputs["Fac"], rgb((0.180, 0.110, 0.050)), rgb((0.260, 0.170, 0.080))))   # rope
c = mix(sep.outputs["Green"], c, rgb((0.620, 0.560, 0.430)))                                              # ivory
c = mix(sep.outputs["Red"], c, rgb((0.250, 0.700, 1.000)))                                                # glow
# symbol scars: front projection, front-facing only
geo = N.new("ShaderNodeNewGeometry")
xyz = N.new("ShaderNodeSeparateXYZ"); L.new(tc.outputs["Object"], xyz.inputs[0])
u = N.new("ShaderNodeMapRange"); u.inputs[1].default_value = -3.2; u.inputs[2].default_value = 3.2
v = N.new("ShaderNodeMapRange"); v.inputs[1].default_value = 3.8; v.inputs[2].default_value = 8.0
L.new(xyz.outputs["X"], u.inputs[0]); L.new(xyz.outputs["Z"], v.inputs[0])
uv = N.new("ShaderNodeCombineXYZ"); L.new(u.outputs[0], uv.inputs["X"]); L.new(v.outputs[0], uv.inputs["Y"])
img = N.new("ShaderNodeTexImage"); img.image = bpy.data.images.load(sym_path); img.extension = "CLIP"
img.image.colorspace_settings.name = "Non-Color"
L.new(uv.outputs[0], img.inputs["Vector"])
nrm = N.new("ShaderNodeSeparateXYZ"); L.new(geo.outputs["Normal"], nrm.inputs[0])
front = N.new("ShaderNodeMapRange"); front.inputs[1].default_value = -0.2; front.inputs[2].default_value = -0.5
L.new(nrm.outputs["Y"], front.inputs[0])
notthin = N.new("ShaderNodeMath"); notthin.operation = "SUBTRACT"; notthin.inputs[0].default_value = 1.0
L.new(sep.outputs["Red"], notthin.inputs[1])
scar = mul(mul(img.outputs["Color"], front.outputs[0]), notthin.outputs[0])
c = mix(scar, c, rgb((0.600, 0.090, 0.030)))
aoc = N.new("ShaderNodeMix"); aoc.data_type = "RGBA"; aoc.blend_type = "MULTIPLY"; aoc.inputs["Factor"].default_value = 0.85
L.new(c, aoc.inputs["A"]); L.new(ao.outputs["Color"], aoc.inputs["B"])
glowkeep = mix(sep.outputs["Red"], aoc.outputs["Result"], c)                       # glow is not darkened by AO
L.new(glowkeep, em.inputs["Color"])
# roughness value: scales 0.6, ventral 0.5, ivory 0.35, glow 0.3, rope 0.85
r = N.new("ShaderNodeMix"); r.data_type = "FLOAT"; r.inputs["A"].default_value = 0.6; r.inputs["B"].default_value = 0.5
L.new(sep.outputs["Blue"], r.inputs["Factor"]); rv = r.outputs["Result"]
for fac, val in ((amask, 0.85), (sep.outputs["Green"], 0.35), (sep.outputs["Red"], 0.3)):
    m = N.new("ShaderNodeMix"); m.data_type = "FLOAT"; m.inputs["B"].default_value = val
    L.new(fac, m.inputs["Factor"]); L.new(rv, m.inputs["A"]); rv = m.outputs["Result"]
hi.data.materials.clear(); hi.data.materials.append(mat)

# 3. bake onto LOD0's UVs
sc.render.engine = "CYCLES"; sc.cycles.samples = 16
try:
    sc.cycles.device = "GPU"
    bpy.context.preferences.addons["cycles"].preferences.compute_device_type = "OPTIX"
    bpy.context.preferences.addons["cycles"].preferences.get_devices()
    for d in bpy.context.preferences.addons["cycles"].preferences.devices:
        d.use = True
except Exception as e:
    print("bake on CPU:", e)
lmat = bpy.data.materials.new("iskatu"); lmat.use_nodes = True
lo.data.materials.clear(); lo.data.materials.append(lmat)
LN = lmat.node_tree.nodes; LL = lmat.node_tree.links
bsdf = LN["Principled BSDF"]


def target(name, noncolor):
    im = bpy.data.images.new(name, SIZE, SIZE, alpha=False, float_buffer=False)
    if noncolor:
        im.colorspace_settings.name = "Non-Color"
    n = LN.new("ShaderNodeTexImage"); n.image = im
    for x in LN:
        x.select = False
    n.select = True; LN.active = n
    return n


def bake(kind, name, noncolor):
    n = target(name, noncolor)
    bpy.ops.object.select_all(action="DESELECT")
    hi.select_set(True); lo.select_set(True); bpy.context.view_layer.objects.active = lo
    bpy.ops.object.bake(type=kind, use_selected_to_active=True, cage_extrusion=0.06, max_ray_distance=0.12,
                        margin=8, normal_space="TANGENT")
    n.image.filepath_raw = os.path.join(out, name + ".png"); n.image.file_format = "PNG"; n.image.save()
    return n


hi.hide_render = False
alb = bake("EMIT", "iskatu_albedo", False)
nmap = bake("NORMAL", "iskatu_normal", True)
L.new(rv, em.inputs["Color"])                       # reuse the emission path for roughness
rough = bake("EMIT", "iskatu_rough", True)
L.new(attr.outputs["Color"], em.inputs["Color"])    # part masks (R glow, G ivory) for proj.py
bake("EMIT", "iskatu_mask", True)
LL.new(alb.outputs["Color"], bsdf.inputs["Base Color"])
nm = LN.new("ShaderNodeNormalMap"); LL.new(nmap.outputs["Color"], nm.inputs["Color"]); LL.new(nm.outputs["Normal"], bsdf.inputs["Normal"])
LL.new(rough.outputs["Color"], bsdf.inputs["Roughness"])
hi.hide_render = True; hi.hide_set(True)
for im in (alb.image, nmap.image, rough.image):
    im.filepath = im.filepath_raw
bpy.ops.wm.save_mainfile()
print("TEX baked", SIZE, out)
