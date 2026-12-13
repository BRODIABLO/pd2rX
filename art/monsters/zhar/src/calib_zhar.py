# Zhar texture calibration (after the per-set pbrbakes in texture/gen/): targeted concept colour shifts where the
# generator missed the approved concept, per zone (hue shifted by the median difference, saturation and value mapped
# rank for rank onto the concept's own pixels, so all shading stays), metal only on gold and bronze, glow zones bright.
#   body set:  robe violet (generator maroon) -> concept robe violet; hand/forearm skin -> concept ashen skin;
#              gold trim, chains, pendant -> metal
#   head set:  hood violet -> concept hood violet; face skin -> concept ashen face; eyes -> violet-white glow; gold -> metal
#   staff set: wood (olive) -> concept blackened wood; cage/bands (copper-pink) -> concept aged bronze, metal;
#              crystal (copper) -> concept violet-white crystal, glow
# Writes texture/<set>albedo.png, roughness.png, metal.png (the files texture_bl.py apply reads) and build/glow_<set>.png
# (texels whose occlusion goes to 1 after calib --recal). Zhar only (zones, boxes). py -3 calib_zhar.py
import os
import json, numpy as np
from PIL import Image, ImageFilter

W = os.environ["ZHAR_RUN"]
N = 2048
C = np.load(W + "build/face_ctr.npy")


def load(p, mode="RGB"):
    return np.asarray(Image.open(p).convert(mode).resize((N, N), Image.BILINEAR)).astype(float) / 255


def hsv(rgb):
    return np.asarray(Image.fromarray((np.clip(rgb, 0, 1) * 255).astype(np.uint8)).convert("HSV")).astype(float) / 255


def rgb(h):
    return np.asarray(Image.fromarray((np.clip(h, 0, 1) * 255).astype(np.uint8), "HSV").convert("RGB")).astype(float) / 255


def fid(nm):
    f = np.load(W + "build/fid_%s.npy" % nm)
    return np.asarray(Image.fromarray(f.astype(np.int32)).resize((N, N), Image.NEAREST))


def concept(sheet, box, test):
    a = np.asarray(Image.open(W + "concept/" + sheet).convert("RGB")).astype(float)[box[1]:box[3], box[0]:box[2]] / 255
    h = hsv(a).reshape(-1, 3)
    return h[test(h)]


def rankmap(H, m, ref, hue=True):
    """zone texels m of HSV image H: hue shifted by the median (circular) difference, s and v rank-mapped onto ref."""
    if m.sum() < 16 or len(ref) < 16:
        return H, {}
    z = H[m]
    out = z.copy()
    if hue:
        d = np.angle(np.mean(np.exp(2j * np.pi * ref[:, 0]))) - np.angle(np.mean(np.exp(2j * np.pi * z[:, 0])))
        out[:, 0] = (z[:, 0] + d / (2 * np.pi)) % 1.0
    q = np.linspace(0, 1, 101)
    for c in (1, 2):
        r = np.argsort(np.argsort(z[:, c])) / max(len(z) - 1, 1)
        out[:, c] = np.interp(r, q, np.quantile(ref[:, c], q))
    H = H.copy(); H[m] = out
    return H, {"texels": int(m.sum()), "v_before": float(np.median(z[:, 2])), "v_after": float(np.median(out[:, 2]))}


def soft(m, r=2.0):
    return np.asarray(Image.fromarray((m * 255).astype(np.uint8)).filter(ImageFilter.GaussianBlur(r))).astype(float) / 255


def lum(a):
    return 0.2126 * a[..., 0] + 0.7152 * a[..., 1] + 0.0722 * a[..., 2]


purple = lambda h: (h[:, 0] > 0.70) & (h[:, 0] < 0.92) & (h[:, 1] > 0.25) & (h[:, 2] > 0.15)
warm = lambda h: (h[:, 0] > 0.04) & (h[:, 0] < 0.17) & (h[:, 1] > 0.25) & (h[:, 2] > 0.30)
REF = {
    "robe": concept("front.png", (330, 130, 760, 1010), purple),
    "hood": concept("head.png", (180, 0, 850, 420), purple),
    "skin": concept("head.png", (420, 200, 650, 520),
                    lambda h: (h[:, 2] > 0.30) & ~((h[:, 0] > 0.70) & (h[:, 1] > 0.30)) & (h[:, 1] < 0.35)),
    "eye": concept("head.png", (440, 270, 620, 320), lambda h: (h[:, 0] > 0.70) & (h[:, 2] > 0.75)),
    "wood": concept("staff.png", (490, 200, 535, 980), lambda h: (h[:, 2] < 0.38) & ~warm(h)),
    "bronze": concept("staff.png", (440, 20, 590, 1000), warm),
    "crystal": concept("staff.png", (470, 30, 560, 165),
                       lambda h: ((h[:, 0] > 0.68) & (h[:, 0] < 0.95) & (h[:, 1] > 0.15)) | ((h[:, 2] > 0.85) & (h[:, 1] < 0.2))),
}
rep = {"ref_counts": {k: len(v) for k, v in REF.items()}, "ref_v50": {k: float(np.median(v[:, 2])) for k, v in REF.items()}}


from scipy import ndimage as ndi

ST = 7.722 / 8.086          # round 2: staff 1.10x (was 1.15x) -> staff heights scale by this


def fill(img, bad, cov):
    """Texels in `bad` take the nearest good covered texel's colour (UV space)."""
    good = cov & ~bad
    if not bad.any() or not good.any():
        return img
    _, (iy, ix) = ndi.distance_transform_edt(~good, return_indices=True)
    out = img.copy(); out[bad] = img[iy[bad], ix[bad]]
    return out


def flatten(v, m, sigma=40.0, k=0.7):
    """Low-frequency value blotches inside zone m evened out (normalised convolution, local mean -> zone median)."""
    w = ndi.gaussian_filter(m.astype(float), sigma)
    mean = ndi.gaussian_filter(np.where(m, v, 0.0), sigma) / np.maximum(w, 1e-3)
    tgt = np.median(v[m])
    return np.where(m, np.clip(v * (1 - k + k * tgt / np.maximum(mean, 1e-3)), 0, 1), v)


def zone_set(nm, pre):
    a = load(W + "texture/gen/%salbedo.png" % pre)
    rough = load(W + "texture/gen/%sroughness.png" % pre, "L")
    pz = np.load(W + "build/pos_%s.npz" % nm); P, cov = pz["pos"].astype(float), pz["cov"]
    miss = cov & (a.max(-1) < 4 / 255)                  # bake misses (black): neighbours' colour, not black blotches
    a = fill(a, miss, cov)
    H = hsv(a)
    h, s, v = H[..., 0], H[..., 1], H[..., 2]
    gold = cov & (h > 0.06) & (h < 0.17) & (s > 0.30) & (v > 0.28)
    metal = np.zeros((N, N)); glow = np.zeros((N, N)); occ = np.zeros((N, N), bool); R = rough.copy()
    r = {"misses_filled": int(miss.sum())}
    slit = cov & (P[..., 2] > 5.6) & (P[..., 2] < 6.4) & (P[..., 1] > -0.05) & (np.abs(P[..., 0]) < 0.8) & (v < 0.08)
    post = []                                           # (mask, rgb) painted over the final albedo
    if nm == "body":
        robe = cov & ((h > 0.72) | (h < 0.02)) & (s > 0.18) & (v > 0.05) & ~((h < 0.02) & (s > 0.6))   # not the red seals
        hands = cov & ((np.linalg.norm(P - [-1.46, -0.56, 5.0], axis=-1) < 0.55)
                       | ((P[..., 0] > -0.3) & (P[..., 0] < 1.0) & (P[..., 1] < -0.25) & (P[..., 2] > 4.0) & (P[..., 2] < 5.1)))
        skin = hands & ~robe & ~gold & (v > 0.25) & (s < 0.55)
        H[..., 2] = flatten(H[..., 2], robe)                                  # review 1: robe blotches (seams 3)
        r["robe_flatten"] = True
        H, r["robe"] = rankmap(H, robe, REF["robe"])
        H, r["skin"] = rankmap(H, skin, REF["skin"])
        veins = hands & (h > 0.70) & (h < 0.92) & (s > 0.25) & ~robe          # violet-stained veins on the hands
        H[..., 2] = np.where(veins, np.minimum(H[..., 2] * 1.25, 1.0), H[..., 2])
        under = cov & ~robe & ~gold & ~skin & ~hands & (s < 0.30) & (v < 0.20)   # charcoal under-robe: a little lighter
        H[..., 2] = np.where(under, np.minimum(H[..., 2] * 1.35 + 0.02, 1.0), H[..., 2])
        r["under_robe"] = int(under.sum())
        relic = cov & (P[..., 1] < -0.42) & (np.abs(P[..., 0] + 0.05) < 0.10) & (P[..., 2] > 4.95) & (P[..., 2] < 5.40)
        glass = relic & (v < 0.24)
        H, r["relic_glass"] = rankmap(H, glass, REF["crystal"])
        H[..., 2] = np.where(glass, np.maximum(H[..., 2], 0.85), H[..., 2])
        glow = np.maximum(glow, glass * 1.0)
        # concept projection (src/proj_zhar.py): tarnished-gold embroidery, rune columns, back panel and the wax seals
        pr = np.load(W + "build/proj_body.npz"); pc = pr["col"].astype(float); pw = pr["w"].astype(float)
        PH = hsv(pc); ph, ps, pv = PH[..., 0], PH[..., 1], PH[..., 2]
        seen = cov & (pw > 0.25) & ~hands & ~relic
        pgold = seen & (ph > 0.05) & (ph < 0.18) & (ps > 0.25) & (pv > 0.30) & (pv < 0.72)   # concept gold s 0.25-0.45; parchment paler
        pred = seen & ((ph < 0.03) | (ph > 0.96)) & (ps > 0.50) & (pv > 0.25)
        post += [(pgold, np.clip(pc * 1.05, 0, 1), 0.85), (pred, pc, 1.0)]
        metal[gold | pgold] = 1.0; metal[pred] = 0.0
        R = np.where(gold | pgold, 0.45, np.where(pred, 0.35, np.maximum(R, 0.55)))
        r.update(proj_gold=int(pgold.sum()), proj_red=int(pred.sum()))
    elif nm == "head":
        face = cov & (P[..., 1] < -0.22) & (P[..., 2] > 6.05) & (P[..., 2] < 6.62) & (np.abs(P[..., 0] + 0.1) < 0.28)
        hood = cov & ~face & (h > 0.70) & (h < 0.95) & (s > 0.15)
        skin = face & (s < 0.8) & (v > 0.12) & ~((h > 0.70) & (s > 0.3))     # round 2: warm skin is not gold
        gold = gold & ~face
        # round 2: centres from the sockets' red texels (the second eye was 0.075 in front of its socket and never glowed)
        E = [np.linalg.norm(P - c, axis=-1) for c in ([-0.212, -0.382, 6.440], [0.013, -0.385, 6.448])]
        eyes = cov & ((E[0] < 0.035) | (E[1] < 0.035))
        socket = cov & ~eyes & ((E[0] < 0.075) | (E[1] < 0.075))
        # review 1: pale strands on the hood's back (hair through the hood high) -> hood colour
        fleck = cov & ~face & (P[..., 1] > 0.0) & (P[..., 2] > 6.0) & (v > 0.38) & (s < 0.30)
        H = hsv(fill(rgb(H), fleck | slit, cov)); h, s, v = H[..., 0], H[..., 1], H[..., 2]
        r.update(flecks=int(fleck.sum()), slit=int(slit.sum()))
        hair = cov & (P[..., 1] < -0.05) & (P[..., 2] > 6.40) & (P[..., 2] < 6.85) & (np.abs(P[..., 0] + 0.1) < 0.40) \
            & (s < 0.30) & (v > 0.40) & ~eyes
        H, r["hood"] = rankmap(H, hood, REF["hood"])
        H, r["skin"] = rankmap(H, skin & ~eyes, REF["skin"])
        # review 1: ashen pale skin (the concept's), not speckled tan under the hood: speckle smoothed, saturation low,
        # value up; violet-stained sockets around the eyes as in the concept
        sk = skin & ~eyes
        wv = ndi.gaussian_filter(sk.astype(float), 2.0)
        sv = ndi.gaussian_filter(np.where(sk, H[..., 2], 0.0), 2.0) / np.maximum(wv, 1e-3)
        H[..., 2] = np.where(sk, 0.2 * H[..., 2] + 0.8 * sv, H[..., 2])
        H[..., 0] = np.where(sk, 0.075, H[..., 0])
        H[..., 1] = np.where(sk, np.minimum(H[..., 1] * 0.55, 0.13), H[..., 1])
        H[..., 2] = np.where(sk, np.clip(H[..., 2] * 1.2 + 0.06, 0, 0.82), H[..., 2])
        so = socket & skin
        H[..., 0] = np.where(so, 0.78, H[..., 0]); H[..., 1] = np.where(so, 0.22, H[..., 1])
        H[..., 2] = np.where(so, H[..., 2] * 0.85, H[..., 2])
        H, r["eye"] = rankmap(H, eyes, REF["eye"])
        H[..., 2] = np.where(eyes, np.maximum(H[..., 2], 0.95), H[..., 2])
        # review 1: hair as wild strands, not a headband strip. Strands: wavy vertical bands, each with its own
        # brightness and length (hash of its index); over the pale band, and falling down the hood's inner sides
        # beside the face as in the concept (pale grey-beige over the dark lining, ending at random heights)
        u = 48 * (P[..., 0] + 0.1) + 0.9 * np.sin(6.5 * P[..., 2] + 3 * P[..., 0]) + 0.4 * np.sin(17 * P[..., 2] + 11 * P[..., 0])
        sid = np.floor(u); fr_ = u - sid
        hsh = lambda k: (np.sin(sid * 12.9898 + k * 78.233) * 43758.5453) % 1.0
        prof = np.exp(-((fr_ - 0.5) / 0.24) ** 2)
        strand = prof * (0.35 + 0.65 * hsh(1)) * (hsh(2) > 0.18)
        H[..., 0] = np.where(hair, 0.09, H[..., 0]); H[..., 1] = np.where(hair, np.minimum(H[..., 1], 0.12), H[..., 1])
        H[..., 2] = np.where(hair, np.clip(0.30 + 0.48 * strand, 0, 1), H[..., 2])
        dx = np.abs(P[..., 0] + 0.1)
        side = cov & ~face & ~hair & (P[..., 1] < -0.18) & (dx > 0.10) & (dx < 0.36) & (P[..., 2] > 5.95 - 0.35 * hsh(3))             & (P[..., 2] < 6.70) & ~eyes
        a_ = np.where(side, strand * (hsh(4) > 0.35), 0.0)
        post.append((a_ > 0, rgb(np.broadcast_to([0.09, 0.10, 0.70], (N, N, 3)).copy()), a_))   # RGB blend, not hue
        r["hair"] = int(hair.sum()); r["hair_sides"] = int((a_ > 0.3).sum())
        glow = np.maximum(glow, np.clip(2.0 - np.minimum(E[0], E[1]) / 0.035, 0, 1) * cov)   # round 2b: full to r 0.035, 0 at 0.07
        occ |= cov & (P[..., 1] < -0.12) & (P[..., 2] > 6.0) & (P[..., 2] < 6.85) & (np.abs(P[..., 0] + 0.1) < 0.40)
        metal[gold & ~face] = 1.0
        R = np.where(gold & ~face, 0.45, np.where(eyes, 0.40, np.maximum(R, 0.55)))
    else:
        ax = np.array([-1.461, -0.558])
        rr = np.linalg.norm(P[..., :2] - ax, axis=-1)
        crystal = cov & (P[..., 2] > 7.0 * ST) & (rr < 0.30) & ~gold                 # inside the cage's prongs
        crystal |= cov & (P[..., 2] > 7.75 * ST) & (rr < 0.12)                       # the tip spike
        # the shaft is twisted strands of one hue: bronze by geometry. Bands and collar are the heights where most strands
        # are pushed out (> 60% of vertices beyond 1.15 x the shaft's median radius; round 2: the core pins the low
        # percentiles), the ferrule is low, the spiral wire is the outer 18% of shaft radii
        d = np.load(W + "refine/body.npz"); S = d["verts"][np.unique(d["faces"][json.load(open(W + "refine/sets.json"))["sets"]["staff"][0]:])]
        Sr = np.linalg.norm(S[:, :2] - ax, axis=1)
        top = S[:, 2].max(); sh = (S[:, 2] > 0.15 * top) & (S[:, 2] < 0.8 * top)
        p50, p82 = np.percentile(Sr[sh], [50, 82])
        zs = np.arange(0.9 * ST, 7.0 * ST, 0.05)
        band_z = [z for z in zs if (abs(S[:, 2] - z) < 0.05).sum() > 3 and (Sr[abs(S[:, 2] - z) < 0.05] > 1.15 * p50).mean() > 0.6]
        band = np.zeros((N, N), bool)
        for z in band_z:
            band |= np.abs(P[..., 2] - z) < 0.06
        shaft = cov & ~crystal & (P[..., 2] < 7.0 * ST)
        bronze_geo = shaft & ((P[..., 2] < 0.9 * ST) | band | (rr > p82))
        wood = shaft & ~bronze_geo
        bronze = cov & ~crystal & ~wood
        r["band_z"] = [round(float(z), 2) for z in band_z]
        H, r["wood"] = rankmap(H, wood, REF["wood"])
        H, r["bronze"] = rankmap(H, bronze, REF["bronze"])
        # review 1: aged, oxidised bronze, not rust/copper: hue to olive-gold, less saturated, verdigris in the darks
        H[..., 0] = np.where(bronze, 0.115, H[..., 0])
        H[..., 1] = np.where(bronze, H[..., 1] * 0.72, H[..., 1])
        dark = bronze & (H[..., 2] < 0.32)
        H[..., 0] = np.where(dark, 0.115 + (0.42 - 0.115) * 0.45, H[..., 0])
        H, r["crystal"] = rankmap(H, crystal, REF["crystal"])
        H[..., 2] = np.where(crystal, np.maximum(H[..., 2], 0.85), H[..., 2])
        glow = np.maximum(glow, crystal * 1.0)
        metal[bronze] = 1.0
        R = np.where(bronze, 0.42, np.where(crystal, 0.30, np.maximum(R, 0.60)))
    out = np.where(cov[..., None], rgb(H), a)
    if nm != "head":
        out = fill(out, slit, cov); r["slit"] = int(slit.sum())
    for m, c, k in post:
        k = np.asarray(k, float)[..., None] if np.ndim(k) else k
        out = np.where(m[..., None], out * (1 - k) + c * k, out)
    Image.fromarray((np.clip(out, 0, 1) * 255).astype(np.uint8)).save(W + "texture/%salbedo.png" % pre)
    Image.fromarray((np.clip(R, 0, 1) * 255).astype(np.uint8)).save(W + "texture/%sroughness.png" % pre)
    Image.fromarray((soft(metal, 1.5) * 255).astype(np.uint8)).save(W + "texture/%smetal.png" % pre)
    Image.fromarray((np.clip(glow, 0, 1) * 255).astype(np.uint8)).save(W + "build/glow_%s.png" % nm)
    Image.fromarray((occ * 255).astype(np.uint8)).save(W + "build/occlift_%s.png" % nm)
    L = lum(out)[cov]
    r.update(L_before=float(np.median(lum(a)[cov])), L_after=float(np.median(L)), metal_share=float((metal[cov] > 0.5).mean()),
             glow=int((glow > 0.5).sum()))
    rep[nm] = r


for nm, pre in (("body", ""), ("head", "set1_"), ("staff", "set2_")):
    zone_set(nm, pre)
json.dump(rep, open(W + "build/calib_zhar.json", "w"), indent=1)
print(json.dumps(rep, indent=1))
