# Rathma assembly in raw body units (TRELLIS body frame: z up, facing -y, anatomical right = -x), then scaled to game units.
#   blender -b -P src/assemble_bl.py -- raw|assembled|high
# raw: parts placed, nothing cut. assembled: body head/spire plate/forearms cut, parts trimmed (renders). high: same as
# assembled, saved as high.blend (one object per textured part, the bake source) and high/assembled.npz.
import sys, math, bmesh, numpy as np
from pathlib import Path
sys.path.insert(0, str(Path(__file__).parent))
from views import *
from mathutils import Matrix, Vector
stage = sys.argv[-1]
for _o in list(bpy.data.objects): bpy.data.objects.remove(_o)

# Body raw -> game: head top (raw z .332) to 12.6, robe tip (raw z -.493) to 0.6 (Mephisto rig height; checked in review look).
S = 12.0 / 0.825; T = Vector((0, 0, 0.6 + 0.493 * S))
P = dict(
    head=dict(s=0.1106, eye_h=0.146, eye_b=0.296, nose_y_h=-0.475, nose_y_b=-0.058, dx=0.0),
    spine=dict(s=0.378, sx=0.85, top_h=0.498, top_b=0.498, y=0.045),
    hand=dict(s=0.189, wrist_h=Vector((-0.01, 0.045, -0.06)), wrist_b=Vector((0.158, -0.021, -0.004)), angle=40, keep=0.05),
)

def edit(o, f):
    bm = bmesh.new(); bm.from_mesh(o.data); f(bm); bm.to_mesh(o.data); bm.free(); o.data.update()

def cut(o, discard):
    def f(bm):
        bmesh.ops.delete(bm, geom=[v for v in bm.verts if discard(v.co)], context='VERTS')
    edit(o, f)

def xf(o, M):
    o.data.transform(M); o.data.update()

def flip(o):
    edit(o, lambda bm: bmesh.ops.reverse_faces(bm, faces=bm.faces[:]))

pieces = []
body = read('front'); body.name = 'body'; pieces.append(body)

# head: eyes and nose tip to the body's face, uniform scale from eye-to-chin (concept front 42 px)
h = P['head']; head = read('head'); head.name = 'head'
xf(head, Matrix.Translation((h['dx'], h['nose_y_b'], h['eye_b'])) @ Matrix.Scale(h['s'], 4)
   @ Matrix.Translation((0, -h['nose_y_h'], -h['eye_h'])))
# hair below the chin falls further (concept: to the collarbones); the neck keeps its length
chin = h['eye_b'] - 0.0375
for v in head.data.vertices:
    c = v.co
    if c.z < chin:
        neck = abs(c.x) < 0.024 and c.y < 0.012
        k = min(1.0, (chin - c.z) / 0.006)          # blend in over 6 mm below the chin
        c.z = chin - (chin - c.z) * (1 + (0.45 if neck else 0.7) * k)   # concept: long neck, hair to the collarbones
pieces.append(head)

# spine plate: generated from the rear study, so turned 180 degrees about z (vertebrae face backwards, tallest spire
# on anatomical right = -x); tallest tip to the body's tip height
p = P['spine']; spine = read('spine'); spine.name = 'spine'
xf(spine, Matrix.Translation((0, p['y'], p['top_b'])) @ Matrix.Scale(p['sx'], 4, (1, 0, 0)) @ Matrix.Scale(p['s'], 4) @ Matrix.Rotation(math.pi, 4, 'Z')
   @ Matrix.Translation((0, 0, -p['top_h'])))
pieces.append(spine)

# hands: the palm study is a right forearm, palm forward, thumb lateral; mirrored for the left
hp = P['hand']; arms = {}
for side in (-1, 1):
    o = read('hand_palm'); o.name = 'hand_' + ('R' if side < 0 else 'L')
    wb = hp['wrist_b'].copy(); wb.x *= side
    M = Matrix.Translation(wb) @ Matrix.Rotation(math.radians(hp['angle'] * -side), 4, 'Y') @ Matrix.Scale(hp['s'], 4) \
        @ Matrix.Translation(-hp['wrist_h'])
    if side > 0:
        M = M @ Matrix.Scale(-1, 4, (1, 0, 0))
    xf(o, M)
    if side > 0: flip(o)
    a = Vector((side * math.sin(math.radians(hp['angle'])), 0, -math.cos(math.radians(hp['angle']))))
    arms[side] = (o, wb, a)
    pieces.append(o)

if stage != 'raw':
    # body: spire plate (detached sheet behind the back), head and hair above the neck, forearms beyond the graft plane
    def body_cut(c):
        x, y, z = c
        if y > 0.058 and z > -0.03: return True
        if z > 0.212 and abs(x) < 0.085 and y < 0.058: return True
        # the body's own hair: loose sheets ringing the neck down to the shoulders
        if z > 0.192 and abs(x) < 0.085 and y < 0.058 and math.hypot(x, y + 0.012) > 0.03: return True
        for side, (o, wb, a) in arms.items():
            d = c - wb; t = d.dot(a)
            if t > -hp['keep'] and (d - a * t).length < (0.032 if t < 0 else 0.05) and x * side > 0.09: return True
        return False
    cut(body, body_cut)
    # the body's own hair curtain lies on the chest and shoulders as near-white texels: remove those vertices
    img = next(n.image for n in body.data.materials[0].node_tree.nodes if n.type == 'TEX_IMAGE' and n.image and
               n.outputs[0].links and n.outputs[0].links[0].to_socket.name == 'Base Color')
    w, hgt = img.size; px = np.array(img.pixels[:], 'f').reshape(hgt, w, 4)
    me = body.data; uv = np.empty(len(me.loops) * 2, 'f'); me.uv_layers.active.data.foreach_get('uv', uv); uv = uv.reshape(-1, 2)
    lv = np.empty(len(me.loops), 'i'); me.loops.foreach_get('vertex_index', lv)
    c = px[np.clip((uv[:, 1] * hgt).astype(int), 0, hgt - 1), np.clip((uv[:, 0] * w).astype(int), 0, w - 1), :3]
    white = (c.min(1) > 0.62) & (c.max(1) - c.min(1) < 0.10)
    co = np.array([v.co[:] for v in me.vertices])
    region = (co[:, 2] > 0.10) & (np.abs(co[:, 0]) < 0.12) & (co[:, 1] < 0.058)
    hair = np.zeros(len(co), bool); hair[lv[white]] = True; hair &= region
    print('BODY_HAIR verts', int(hair.sum()), flush=True)
    idx = set(np.where(hair)[0].tolist())
    edit(body, lambda bm: bmesh.ops.delete(bm, geom=[v for v in bm.verts if v.index in idx], context='VERTS'))
    def prune(bm, min_verts=400):
        bmesh.ops.remove_doubles(bm, verts=bm.verts[:], dist=1e-6)   # the glb splits vertices at UV seams; loops keep their UVs
        seen = set(); drop = []; sizes = []
        for v in bm.verts:
            if v in seen: continue
            stack = [v]; seen.add(v); comp = []
            while stack:
                q = stack.pop(); comp.append(q)
                for e in q.link_edges:
                    r = e.other_vert(q)
                    if r not in seen: seen.add(r); stack.append(r)
            if len(comp) < min_verts: drop.extend(comp); sizes.append(len(comp))
        print('PRUNED', len(sizes), 'islands', len(drop), 'verts, largest', max(sizes or [0]), flush=True)
        bmesh.ops.delete(bm, geom=drop, context='VERTS')
    edit(body, prune)
    for side, (o, wb, a) in arms.items():
        cut(o, lambda c, wb=wb, a=a: (c - wb).dot(a) < -hp['keep'] - 0.004)   # 4 mm overlap into the body forearm
    # head study runs to the shoulders: keep its neck down to the clavicles only, never below the body's collar
    # hair curtain ends in a ragged strand line instead of the study's flat crop; the neck itself keeps its full length
    cut(head, lambda c: c.z < 0.205 + 0.010 * (0.5 + 0.5 * math.sin(c.x * 900 + 1.3)) * (0.6 + 0.4 * math.sin(c.x * 2300))
        and not (abs(c.x) < 0.022 and c.y < 0.012))

for o in pieces:
    xf(o, Matrix.Translation(T) @ Matrix.Scale(S, 4))
    _v = np.array([v.co[:] for v in o.data.vertices]); print('PART', o.name, len(_v), _v.min(0).round(3), _v.max(0).round(3), flush=True)
    tex(o)

if stage == 'high':
    hands = [o for o in pieces if o.name.startswith('hand_')]
    select(hands[0]); hands[1].select_set(True); bpy.ops.object.join(); hands[0].name = 'hands'
    keep = {'body', 'head', 'spine', 'hands'}; pieces = [bpy.data.objects[n] for n in ('body', 'head', 'spine', 'hands')]
    col = bpy.data.collections.new('HIGH'); sc.collection.children.link(col)
    for o in pieces:
        for c in list(o.users_collection): c.objects.unlink(o)
        col.objects.link(o)
    V, F, off = [], [], 0
    for o in pieces:
        v = np.empty(len(o.data.vertices) * 3, 'f'); o.data.vertices.foreach_get('co', v); v = v.reshape(-1, 3)
        f = np.array([p.vertices[:] for p in o.data.polygons]) + off
        V.append(v); F.append(f); off += len(v)
    np.savez(W / 'high' / 'assembled.npz', verts=np.concatenate(V), faces=np.concatenate(F),
             part=np.concatenate([np.full(len(v), i) for i, v in enumerate(V)]), names=[o.name for o in pieces])
    bpy.ops.wm.save_as_mainfile(filepath=str(W / 'high.blend'))
    sys.exit(0)

camera()
for mode in ['clay', 'colour']:
    for view, a in angles.items():
        render(stage + mode, (0, 0, 7.6), 16.2, view, a, mode, 1024)
    for name, tgt, w, a in [('head', (0, -0.3, 11.6), 3.0, 0), ('headside', (0, 0, 11.6), 3.6, 90), ('chest', (0, 0, 10.0), 4.5, 0),
                            ('backup', (0, 0, 11.0), 6.5, 180), ('handR', (-2.6, -0.3, 7.9), 2.2, 0), ('handL', (2.6, -0.3, 7.9), 2.2, 0),
                            ('quarterup', (0, 0, 11.0), 6.5, 35)]:
        render(stage + mode, tgt, w, name, a, mode, 640)
if stage == 'assembled':
    for o in pieces:
        if o.name in ('head', 'spine'): o.hide_render = True
    for name, a in [('neckfront', 0), ('neckq', 45), ('neckside', 90), ('neckback', 180)]:
        render(stage + 'clay', (0, 0, 10.6), 3.2, name, a, 'clay', 512)
