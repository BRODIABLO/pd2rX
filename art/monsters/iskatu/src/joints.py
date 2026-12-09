"""Iskatu joint layout, Blender space (x = its left, -y = forward, z up), units = donor units.
Landmarks from the owner's front/side references (feet 0, skull top ~8.6, crest top ~9.7)."""
import math, json, sys
J = {}
def S(name, head, tail): J[name] = (list(head), list(tail))
def mirror(p): return [-p[0], p[1], p[2]]
# trunk
S("cog", (0, 0.25, 4.55), (0, 0.05, 5.2))
S("pelvis", (0, 0.25, 4.55), (0, 0.05, 5.2))
S("DemonSpine_spine0", (0, 0.25, 4.55), (0, 0.02, 5.4))
S("DemonSpine_spine1", (0, 0.22, 5.4), (0, 0.0, 6.2))
S("DemonSpine_spine3", (0, 0.20, 6.2), (0, 0.0, 6.9))
S("chest", (0, 0.20, 6.2), (0, 0.0, 7.4))
S("DemonNeck_neck0", (0, 0.22, 7.4), (0, -0.05, 7.65))
S("DemonNeck_neck1", (0, -0.05, 7.65), (0, -0.12, 8.0))
S("DemonNeck_neck2", (0, -0.12, 8.0), (0, -0.15, 8.9))      # head (grafted TripoSG head: mouth z 8.4)
S("jaw", (0, -0.5, 8.4), (0, -1.38, 8.22))
S("DemonTongue_tongue0", (0, -0.55, 8.32), (0, -0.8, 8.31))
S("DemonTongue_tongue1", (0, -0.8, 8.31), (0, -1.02, 8.3))
S("DemonTongue_tongue2", (0, -1.02, 8.3), (0, -1.18, 8.29))
# tail on the back-cloth chain
tail = [(0, 0.55, 4.45), (0, 1.3, 3.95), (0, 2.1, 3.25), (0, 2.9, 2.3), (0, 3.7, 1.45), (0, 4.5, 0.85), (0, 5.4, 0.33)]  # measured on the TripoSG body
for n, a, b in zip(["back_cloth_BASE", "DemonBackCloth_back_cloth0", "DemonBackCloth_back_cloth1",
                    "DemonBackCloth_back_cloth2", "DemonBackCloth_back_cloth3", "back_cloth_base_END"], tail, tail[1:]):
    S(n, a, b)
def side(sign, P):
    m = (lambda p: p) if sign > 0 else mirror
    pre = "L_" if sign > 0 else "R_"
    for n, (h, t) in P.items():
        S(pre + n, m(h), m(t))
A = math.radians(62)                      # upper arm 62 degrees below horizontal, forearm bent 35 degrees forward
def nrm(v):
    l = math.sqrt(sum(c * c for c in v)); return tuple(c / l for c in v)
d = (math.cos(A), 0.0, -math.sin(A))
fd0 = nrm((math.cos(A) * math.cos(math.radians(35)), -math.sin(math.radians(35)), -math.sin(A) * math.cos(math.radians(35))))
sh = (1.25, 0.2, 7.1); up, fo = 1.6, 1.4
el = tuple(s + up * k for s, k in zip(sh, d)); wr = tuple(e + fo * k for e, k in zip(el, fd0))
hd = nrm((0.3, -0.25, -0.92))
def along(p, L, dd=d): return tuple(a + L * b for a, b in zip(p, dd))
hand_end = along(wr, 0.55, hd)
P = {
    "DemonClav_Clavicle": ((0.25, 0.15, 7.2), sh),
    "DemonArm_UpperArm": (sh, el),
    "DemonArm_ForeArm": (el, wr),
    "DemonArm_Wrist": (wr, hand_end),
    "DemonArm_Wrist_END": (hand_end, along(hand_end, 0.1, hd)),
    "DemonLeg_Thigh": ((0.75, 0.3, 4.3), (1.15, 0.2, 2.2)),
    "DemonLeg_Calf": ((1.15, 0.2, 2.2), (1.35, 0.35, 0.75)),
    "DemonLeg_Ankle": ((1.35, 0.35, 0.75), (1.45, -0.05, 0.3)),
    "DemonLeg_Foot": ((1.45, -0.05, 0.3), (1.52, -0.55, 0.16)),
    "DemonLeg_Ball": ((1.52, -0.55, 0.16), (1.62, -1.15, 0.08)),
    "DemonLeg_Toe_END": ((1.62, -1.15, 0.08), (1.64, -1.25, 0.08)),
}
# fingers: A index (forward) .. D pinky (back); 3 joints each, spread in the hand plane (x-z) with a y offset
for f, (dy, spread, L) in zip("ABCD", [(-0.2, -14, 0.95), (-0.07, -4, 1.0), (0.07, 6, 0.95), (0.19, 16, 0.8)]):
    fd = nrm((hd[0], hd[1] + math.radians(spread) * 0.9, hd[2]))
    base = (hand_end[0], hand_end[1] + dy, hand_end[2])
    segs = [0.4 * L, 0.32 * L, 0.28 * L]
    p = base
    for j, s in zip("ABC", segs):
        q = along(p, s, fd); P["DemonArm_finger_%s_%s" % (f, j)] = (p, q); p = q
tb = along(wr, 0.18, hd)
tb = (tb[0] - 0.08, tb[1] - 0.22, tb[2])
td = nrm((0.1, -0.7, -0.7))
P["DemonArm_thumb_A_A"] = (tb, tuple(t + 0.35 * k for t, k in zip(tb, td)))
t2 = P["DemonArm_thumb_A_A"][1]
P["DemonArm_thumb_A_B"] = (t2, tuple(t + 0.3 * k for t, k in zip(t2, td)))
side(+1, P); side(-1, P)
S("L_eyeball", (0.4, -0.94, 8.8), (0.4, -1.09, 8.8)); S("R_eyeball", (-0.4, -0.94, 8.8), (-0.4, -1.09, 8.8))  # measured
if __name__ == "__main__":
    json.dump(J, open(sys.argv[1], "w"), indent=1)
    print(len(J), "bones")
