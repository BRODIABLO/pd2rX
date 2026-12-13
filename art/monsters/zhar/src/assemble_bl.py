# Zhar stage 2 (assembled): the three TRELLIS.2 textured highs placed in the body frame. The head close-up is trimmed
# to its hood, face, hair and stand collar (the body keeps its pads, chains and pendant), seated by fidelity place
# (image3d/head_xf.npz) plus a hand lift DZ; the body's own hood, head and collar top under it are cut. The staff stands
# upright through the right fist's stub axis, butt on the floor, SCALE_STAFF x the body height.
# Zhar only (cut boxes, fist axis). blender -b --factory-startup -P assemble_bl.py -- out.blend
import os, sys, json
import bpy, bmesh, numpy as np
from mathutils import Matrix
from mathutils.kdtree import KDTree

OUT = os.path.abspath(sys.argv[sys.argv.index("--") + 1])
W = os.environ["ZHAR_RUN"]
DZ = float(os.environ.get("DZ", "0.0"))          # head lift after ICP (body units)
DY = float(os.environ.get("DY", "0.0"))          # head push back (+y) after ICP
PITCH = float(os.environ.get("PITCH", "0.0"))    # extra head pitch, degrees about x through the seat
SCALE_STAFF = float(os.environ.get("SCALE_STAFF", "1.10"))   # round 2: 1.15 -> 1.10 (look review 1)
HEAD_KEEP = dict(x=0.30, z=-0.10, back_y=0.05, back_z=-0.25)   # close-up frame: |x| < 0.30 and z > -0.10 (hood, face,
#   stand collar), and the hood's back drape (y > 0.05) down to z -0.25 so it laps over the body's cut on the back
BODY_CUT = dict(z=float(os.environ.get("CUTZ", "0.345")), x=0.09, cx=-0.005)   # body frame: the body's own hood and head
FIST = (-0.208, -0.080)                          # right-fist stub axis (x, y), measured from body.npz (z 0.20-0.25)
bpy.ops.wm.read_factory_settings(use_empty=True)
sc = bpy.context.scene
rep = {}


def imp(f, name):
    before = set(sc.objects)
    bpy.ops.import_scene.gltf(filepath=W + "image3d/" + f)
    ms = [o for o in set(sc.objects) - before if o.type == "MESH"]
    assert len(ms) == 1, (f, len(ms))
    o = ms[0]; o.name = name
    bpy.ops.object.select_all(action="DESELECT"); o.select_set(True); bpy.context.view_layer.objects.active = o
    bpy.ops.object.transform_apply(location=True, rotation=True, scale=True)
    return o


def cut(o, test):
    bm = bmesh.new(); bm.from_mesh(o.data)
    kill = [f for f in bm.faces if test(f.calc_center_median())]
    bmesh.ops.delete(bm, geom=kill, context="FACES")
    loose = [v for v in bm.verts if not v.link_faces]
    bmesh.ops.delete(bm, geom=loose, context="VERTS")
    bm.to_mesh(o.data); bm.free()
    return len(kill)


def bake_xf(o, M):
    o.matrix_world = M
    bpy.ops.object.select_all(action="DESELECT"); o.select_set(True); bpy.context.view_layer.objects.active = o
    bpy.ops.object.transform_apply(location=True, rotation=True, scale=True)


body = imp("body.tex.glb", "hi")
c = BODY_CUT
rep["body_cut"] = cut(body, lambda p: p.z > c["z"] and abs(p.x - c["cx"]) < c["x"] and -0.12 < p.y < 0.13)

head = imp("head.tex.glb", "hi_head")
k = HEAD_KEEP
rep["head_cut"] = cut(head, lambda p: not (abs(p.x) < k["x"] and (p.z > k["z"] or (p.y > k["back_y"] and p.z > k["back_z"]))))
x = np.load(W + "image3d/head_xf.npz"); s, R, t = float(x["s"]), np.asarray(x["R"]), np.asarray(x["t"])
M = Matrix([[*(s * R[i]), t[i]] for i in range(3)] + [[0, 0, 0, 1]])
seat = Matrix.Translation((t[0], t[1], t[2] + s * k["z"]))
M = Matrix.Translation((0, DY, DZ)) @ seat @ Matrix.Rotation(np.radians(PITCH), 4, "X") @ seat.inverted() @ M
bake_xf(head, M)
# body faces under the seated close-up (the walls the box leaves beside the hood): within NEAR of its surface
NEAR = float(os.environ.get("NEAR", "0.012"))
kd = KDTree(len(head.data.vertices))
for i, v in enumerate(head.data.vertices):
    kd.insert(v.co, i)
kd.balance()
rep["body_cut_near"] = cut(body, lambda p: p.z > 0.30 and kd.find(p)[2] < NEAR)

def nearest_uv(src, pts):
    """UV of the nearest vertex of `src` for each point: a filler surface takes the colour next to it."""
    me = src.data
    uvv = np.zeros((len(me.vertices), 2), np.float32)
    lv = np.zeros(len(me.loops), np.int64); me.loops.foreach_get("vertex_index", lv)
    luv = np.zeros(len(me.loops) * 2, np.float32); me.uv_layers.active.data.foreach_get("uv", luv)
    uvv[lv] = luv.reshape(-1, 2)
    kd = KDTree(len(me.vertices))
    for i, v in enumerate(me.vertices):
        kd.insert(v.co, i)
    kd.balance()
    return [uvv[kd.find(p)[1]] for p in pts]


def add_tube(o, rings, close_top, close_bot, uv_src, inner_pts=None):
    """Append a closed tube (rings: list of lists of (x, y, z), same length) to o, UVs from the nearest uv_src vertex."""
    bm = bmesh.new(); bm.from_mesh(o.data)
    uvl = bm.loops.layers.uv.active
    vs = [[bm.verts.new(p) for p in r] for r in rings]
    n = len(rings[0]); fs = []
    for a, b in zip(vs, vs[1:]):
        for i in range(n):
            fs.append(bm.faces.new((a[i], a[(i + 1) % n], b[(i + 1) % n], b[i])))
    if close_bot:
        fs.append(bm.faces.new(vs[0][::-1]))
    if close_top:
        fs.append(bm.faces.new(vs[-1]))
    bm.normal_update()
    uvs = nearest_uv(uv_src, [p for r in rings for p in r])
    k = 0; idx = {}
    for r in vs:
        for v in r:
            idx[v] = uvs[k]; k += 1
    for f in fs:
        for l in f.loops:
            l[uvl].uv = idx[l.vert]
    bmesh.ops.recalc_face_normals(bm, faces=fs)
    bm.to_mesh(o.data); bm.free()
    return len(fs)


# hem plug: a closed skirt just inside the robe from the floor to HEM_TOP, so tatter gaps show cloth, not the ground
HEM_TOP = float(os.environ.get("HEM_TOP", "-0.25"))
Vb = np.array([v.co[:] for v in body.data.vertices])
zb0 = Vb[:, 2].min()
NA, NZ = 48, 10
zs = np.linspace(zb0, HEM_TOP, NZ)
cen = np.median(Vb[(Vb[:, 2] < HEM_TOP) & (Vb[:, 2] > zb0 + 0.02), :2], 0)
ang = np.arctan2(Vb[:, 1] - cen[1], Vb[:, 0] - cen[0]); rad = np.hypot(Vb[:, 0] - cen[0], Vb[:, 1] - cen[1])
R = np.zeros((NZ, NA))
for i, z in enumerate(zs):
    mz = np.abs(Vb[:, 2] - z) < 0.03
    for j in range(NA):
        a0 = -np.pi + 2 * np.pi * j / NA
        m = mz & (((ang - a0) % (2 * np.pi)) < 2 * np.pi / NA)
        R[i, j] = np.percentile(rad[m], 8) if m.sum() > 20 else np.nan
R = np.where(np.isnan(R), np.nanmedian(R), R)
R = np.mean([np.roll(R, s, 1) for s in (-2, -1, 0, 1, 2)], 0) * 0.9
rings = [[(cen[0] + R[i, j] * np.cos(-np.pi + 2 * np.pi * (j + .5) / NA),
           cen[1] + R[i, j] * np.sin(-np.pi + 2 * np.pi * (j + .5) / NA), z) for j in range(NA)] for i, z in enumerate(zs)]
rep["hem_plug"] = {"faces": add_tube(body, rings, True, True, body), "top": HEM_TOP, "centre": cen.round(4).tolist(),
                   "r_min": round(float(R.min()), 4), "r_max": round(float(R.max()), 4)}

staff = imp("staff.tex.glb", "hi_staff")
# shaft: a dark core through the open double helix (no see-through gaps), then the shaft slimmed below the cage
SLIM, CORE_R, CORE_F = float(os.environ.get("SLIM", "0.8")), 0.0085, (0.08, 0.82)
Vs = np.array([v.co[:] for v in staff.data.vertices]); s0, s1 = Vs[:, 2].min(), Vs[:, 2].max()
NC = 24
crings = [[(CORE_R * np.cos(2 * np.pi * j / NC), CORE_R * np.sin(2 * np.pi * j / NC), s0 + f * (s1 - s0)) for j in range(NC)]
          for f in np.linspace(CORE_F[0], CORE_F[1], 24)]
rep["staff_core"] = add_tube(staff, crings, True, True, staff)
for v in staff.data.vertices:
    f = (v.co.z - s0) / (s1 - s0)
    w = 1.0 if f < 0.80 else 0.0 if f > 0.84 else (0.84 - f) / 0.04
    k_ = 1 - (1 - SLIM) * w
    v.co.x *= k_; v.co.y *= k_
zmin = min(v.co.z for v in body.data.vertices)
sz = min(v.co.z for v in staff.data.vertices)
ks = SCALE_STAFF * 0.9993                        # body height in generator units
bake_xf(staff, Matrix.Translation((FIST[0], FIST[1], zmin - sz * ks)) @ Matrix.Scale(ks, 4))
for o in (body, head, staff):
    zs = [v.co.z for v in o.data.vertices]
    rep[o.name] = {"verts": len(o.data.vertices), "faces": len(o.data.polygons), "z": [min(zs), max(zs)]}
rep.update(NEAR=NEAR, DZ=DZ, DY=DY, PITCH=PITCH, SCALE_STAFF=SCALE_STAFF, CUTZ=c["z"], SLIM=SLIM)
json.dump(rep, open(W + "build/assemble.json", "w"), indent=1)
print("ASSEMBLE", json.dumps(rep))
bpy.ops.wm.save_as_mainfile(filepath=OUT)
