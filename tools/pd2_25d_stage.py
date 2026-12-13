"""Stage one PD2 fixed preset as a 1x HD test overlay (#2321, 2.5D phase 1): explicit inputs in, an isolated folder out.

    py -3 tools/pd2_25d_stage.py filelist --mxl MXL --game D2R_GAME_DIR --d2r D2R_EXTRACT
    py -3 tools/pd2_25d_stage.py build --mxl MXL --ds1 FILE --dt1 REL=FILE [--dt1 ...] --palette FILE
        --act N --biome NAME --name REL --excel PD2_EXCEL --d2r D2R_EXTRACT --lod-base MOD_LOD_DESC --out NEW_DIR
        [--export ATLAS_DIR] [--albedo ATLAS_DIR]

Nothing here draws or converts. `build` checks every input, stages the layout the MXL2012-D2R tools read (MXL2012_EXTRACT:
data/global/excel + tiles; MXL_D2R_EXTRACT: a D2R extract with filelist.txt), and runs MXL `sprite_scene.py build --classic`
into OUT/data, then gives the scene's biome its own day light with no key-light specular (#2342: blacks stay black). The DS1 goes to OUT/data/global/tiles/<name> unchanged, with every object of
the source (its monster presets, entrances, waypoints, chests; #2416). Then it checks that the scene's models, their LOD
files, their textures and their model_lod_desc entries resolve, and that the merged model_lod_desc.bin keeps every entry of
the --lod-base table unchanged (the mod's own files/data/hd/model_lod_desc.bin: the overlay's copy replaces it in game). OUT/manifest.json records every input and output by sha256 (no local paths, no time), so two builds
of the same inputs give the same manifest. --export writes the atlases in MXL's exchange format (<name>_atlas.png + .json,
the input of tools/pd2_25d_upscale.py, #2323); --albedo builds from such a folder of whole-multiple (4x) atlases and checks
that its tables match this build's layout and that every atlas texture is BC1 (to_bc1, from MXL's BC3; #2507) at the
picture's size with the shared writer's mip count; a floor atlas picture over TEX_MAX_SIDE is cut into row bands, one texture each (#2438). Without --albedo the build is the 1x one, unchanged. `filelist` writes the filelist.txt that MXL casc_extract.py does not
(maps_hd.Inputs.load needs it): every CASC name, lower case, from the game's storage, read only.

The level's table rows live in files/data (levels.txt 170, lvlprest.txt 1095); the outputs never go into Git.
Docs: docs/research/pd2-original-maps-25d/phase0-dclone.md.

The model_lod_desc.bin layout read in lod_entries() follows MXL2012-D2R tools/model_lod_desc.py
(https://github.com/Nugwa628/mxl2012-d2r, MIT, Copyright (c) 2026 mxl2012-d2r contributors; see NOTICE.md).
"""
import argparse
import hashlib
import json
import os
import re
import shutil
import struct
import subprocess
import sys
import tempfile
from pathlib import Path

sys.dont_write_bytecode = True  # the MXL checkout stays read-only
LOD_DESC = "hd/model_lod_desc.bin"
# The mod tables MXL sprite_scene's imports name (ds1_remap, maps_hd, fxpaths, idmap, sprite_scene): the stage hands it
# only these, so a row added to any other table (automap, lvlwarp, lvlsub ...) cannot change a map (#2463).
EXCEL_READ = ("itemtypes.txt", "levels.txt", "lvlmaze.txt", "lvlprest.txt", "lvltypes.txt", "missiles.txt", "monpreset.txt",
              "monstats.txt", "monstats2.txt", "objects.txt", "objpreset.txt", "overlay.txt", "skills.txt", "states.txt")
REV_FILE = ".rev"   # in pd2_25d_install's renamed MXL copy: the commit it was copied from (#2623)
LOD_ADD = "lod_add.json"   # OUT/: this map's model_lod_desc.add() arguments (#2463)
DONOR = "data/hd/env/model/global/prop/objects/wood/wood_burning06"   # MXL walls_sprite.DONOR, 5 LODs
# #3079: the classic Fog object's wash. D2R draws objects.txt class Fog as its own HD particle (hd/objects/vfx_only/fog), so
# the additive white haze PD2 stacks over a level's edges (Diamond Gate: 1,897 of them) is drawn here instead, as an
# alpha-blended white decal over the floor art. FOG_DONOR: one quad with one GrungeMaterial (D2R's blended ground decal).
FOG_DONOR = "data/hd/env/model/act2/outdoors/act2_outdoors_dunes/dune_grunge01"   # 5 LODs
FOG_DCC = "data/global/objects/ud/tr/udtrlitnuhth.dcc"   # objects.txt Fog: token ud, mode NU, HTH; its COF: one TR layer, draw effect 3 (additive)
FOG_CLASS = "fog"          # objpreset.txt ObjectClass of the Fog object in every act
FOG_TEXELS = 512           # per floor chunk side: 32 a cell, 5 classic px a texel (the wash is soft)
FOG_LIFT = 0.055           # world units up: over both floor layers (FLOOR_LIFT 0.04 + 0.01), under the skirts (SKIRT_LIFT 0.06): at 0.1 it washed pillar feet
FOG_MIN = 2                # alpha (0-255) under which a chunk gets no fog model
FOG_BLUR = 2               # classic px: sigma of each Fog frame's blur (fog_sprite), under a texel (5 px)
FOG_INTENSITY = 1.0        # the donor GrungeMaterial's AlphaIntensity (0.8): opacity = it x texture alpha (game check)
SCRUB_ENV = ("MXL_SLOT", "MXL_D2R_GAME", "MXL_EXTRACT", "MXL_D2R_BASE", "MXL2012_D2R_EXTRACT", "MXL_TABLES",
             "MXL2012_SPRITE_ALBEDO", "MXL_ESRGAN", "MXL_TMP")
ATLAS_TEX = "hd/env/texture/pd2r25d/wallsprite/%s/%s_alb.texture"   # MXL sprite_scene ATLAS (t/) and FLOOR_ATLAS (m/)
SET_MIPS = 5                     # MXL walls_sprite.SET_MIPS; sprite_scene.write_texture adds log2(scale)
ATLAS_PAD = 4                    # MXL walls_sprite.PAD: classic px of gutter each atlas tile owns on every side
FMT_BC3 = 0x3E                   # MXL d2r_texture.FMT_BC3 (sRGB DXT5)
FMT_BC1 = 0x3A                   # 58: sRGB DXT1, as D2R's own *_alb$rgb env textures (#2507)
KEY_LIGHT = "global_key_light"   # MXL sprite_scene.KEY_LIGHT
# #2438: the largest atlas side D2R loads. Cistern's 8192 x 8192 BC3 floor loads; an 8192 x 16384 one asserts
# `size <= pageSize` (prism streaming_engine.cpp:158, D2R 0x107d53c; its page allocators are made with 1, 2 and 24 MB pages)
TEX_MAX_SIDE = 8192
# #2841: classic px inside the mesh diamond that pad_floor_edges may fill: the upscaler's alpha ends up to 1.25 px
# short of it and the classic staircase up to 2 px
RIM_DEPTH = 3


class StageError(SystemExit):
    def __init__(self, msg):
        super().__init__("pd2_25d_stage: " + msg)


def sha(p: Path) -> str:
    return hashlib.sha256(Path(p).read_bytes()).hexdigest()


def need(p, what: str) -> Path:
    p = Path(p)
    if not p.exists():
        raise StageError(f"{what} is missing: {p}")
    return p


# ---- inputs ------------------------------------------------------------------------------------------------------------
def check_inputs(a) -> dict:
    """Every input exists and fits; -> {role: sha256}. Fails on the first problem with what is missing."""
    need(Path(a.mxl) / "tools" / "sprite_scene.py", "--mxl (an MXL2012-D2R checkout)")
    need(Path(a.mxl) / "tools" / "ds1_remap.py", "--mxl (an MXL2012-D2R checkout)")
    need(a.ds1, "--ds1")
    if not a.dt1:
        raise StageError("--dt1 is missing: name the level type's tile files in Dt1Mask order (REL=FILE)")
    d2r = Path(a.d2r)
    for rel in ("filelist.txt", "data/" + LOD_DESC, "data/global/excel/objpreset.txt", FOG_DCC,
                *(f"{d}_lod{n}.model" for d in (DONOR, FOG_DONOR) for n in range(5))):
        need(d2r / rel, f"--d2r {rel} (MXL casc_extract.py; filelist.txt: this tool's `filelist`)")
    pal = need(a.palette, "--palette")
    want = d2r / "data/global/palette" / f"act{a.act}" / "pal.dat"
    if not want.exists() or want.read_bytes() != pal.read_bytes():
        raise StageError(f"--palette differs from the D2R extract's act{a.act}/pal.dat, which sprite_scene draws with")
    for t in ("levels.txt", "lvlprest.txt", "lvltypes.txt", "monstats.txt", "monpreset.txt", "objects.txt", "lvlmaze.txt"):
        if not any(f.name.lower() == t for f in need(a.excel, "--excel").iterdir()):
            raise StageError(f"--excel has no {t}")
    name = a.name.replace("\\", "/").lower()
    names = {ln.strip().lower() for ln in (d2r / "filelist.txt").read_text("utf-8", "replace").splitlines()}
    if "data:data/global/tiles/" + name in names:  # MXL ds1_paths.py: D2R reads a CASC path before the mod's
        raise StageError(f"--name {name} is a D2R CASC path; the game would ignore the staged DS1")
    roles = {"ds1": sha(a.ds1), "palette": sha(pal), "lod_base": sha(need(a.lod_base, "--lod-base"))}
    for f in sorted(need(a.albedo, "--albedo").iterdir()) if getattr(a, "albedo", None) else ():
        if f.is_file():
            roles["albedo:" + f.name] = sha(f)
    for spec in a.dt1:
        rel, sep, f = spec.partition("=")
        if not sep or not rel:
            raise StageError(f"--dt1 {spec!r}: expected REL=FILE (REL below data/global/tiles)")
        roles["dt1:" + rel.lower()] = sha(need(f, f"--dt1 {rel}"))
    for n in range(5):
        roles[f"donor_lod{n}"] = sha(d2r / f"{DONOR}_lod{n}.model")
        roles[f"fog_donor_lod{n}"] = sha(d2r / f"{FOG_DONOR}_lod{n}.model")
    roles["fog_dcc"] = sha(d2r / FOG_DCC)
    for f in sorted(Path(a.excel).iterdir()):   # the tables build stages for MXL (#2623)
        if f.name.lower() in EXCEL_READ:
            roles["excel:" + f.name.lower()] = sha(f)
    for f in sorted((d2r / "data/global/excel").iterdir()):   # D2R's own, which MXL reads too (objpreset.txt ...)
        if f.is_file() and f.suffix.lower() == ".txt":
            roles["d2r_excel:" + f.name.lower()] = sha(f)
    return roles


# ---- the DS1 -----------------------------------------------------------------------------------------------------------
HIDDEN = 1 << 31    # a DS1 floor/wall dword's hidden bit: classic draws nothing there (MXL mapview ds1.py, OpenDiablo2)


def hidden_floor(c: int) -> bool:
    """D2Common 1.13c FUN_6fdb9820 (rva 0x69820) also hides a floor of style 30 whose sequence byte is 0 or 1 (#2941):
    Horazon's Memory's void (0/30/1, one opaque near-black diamond) that would cover the arches under its platforms."""
    return (c >> 20) & 0x3F == 30 and (c >> 8) & 0xFF in (0, 1)


def cell_key(c: int) -> tuple:
    """(style, sequence) of a DS1 wall/floor dword: style bits 20-25, sequence the whole byte 8-15 as D2Common reads it
    (hidden_floor). MXL ds1_remap.cell_key keeps 6 bits, so PD2 tiles of sequence 64-255 drew sequence & 63 (#3082)."""
    return (c >> 20) & 0x3F, (c >> 8) & 0xFF


# The maps drawn with cell_key (#3082). The others keep MXL's 6-bit key, so their output stays as built (owner rule).
# shortcut: Descend, Djinn's Domain red, Monastery, Zhar rivers and Dark Temple also have sequence-64+ cells whose
# 6-bit key names another tile; add them here once the owner approves their change.
SEQUENCE_BYTE_MAPS = {"pd2r25d/poisonedwell.ds1", "pd2r25d/poisonedwellv2.ds1", "pd2r25d/poisonedwellv3.ds1"}


def drawn_only(data: bytes, ds1) -> tuple:
    """(bytes, cells blanked): the DS1 sprite_scene draws from, every hidden floor and wall dword (hidden_floor too) set to 0.
    MXL sprite_scene ignores the hidden bit, so it would paint tiles classic never draws (UberDiabloLvl's void, 0/18/7).
    The game still gets the real DS1: this copy only feeds the art. `ds1` is MXL ds1_remap's Ds1 (layer offsets); every
    other byte stays as it is."""
    d = ds1(data)
    n, out, cells = 0, bytearray(data), d.width * d.height
    for layer in [2 * j for j in range(d.walls)] + [2 * d.walls + j for j in range(d.floors)]:
        at, floor = d.layers_at + layer * cells * 4, layer >= 2 * d.walls
        for i, c in enumerate(d.cells(layer)):
            if c & HIDDEN or floor and hidden_floor(c):
                struct.pack_into("<I", out, at + 4 * i, 0)
                n += 1
    return bytes(out), n


# ---- table rows --------------------------------------------------------------------------------------------------------
def level_columns(pd2: dict, columns) -> dict:
    """The PD2 Levels.txt `columns` an overlay-only test row copies, with pd2_port's D2R overrides applied (#2350: a
    raw DrawEdges 1 on an Act V row draws D2R's null act edge tile and crashes the warp in FUN_14021d090)."""
    from pd2_port import DERIVED  # here, not at the top: it puts the toolkit on sys.path
    rules = DERIVED["levels"]
    return {k: rules[k](pd2) if k in rules else pd2[k] for k in columns}


# ---- checks ------------------------------------------------------------------------------------------------------------
def lod_entries(data: bytes) -> dict:
    """{key: (bounds + mask bytes, lod count, model type, [(flipbook, [mesh records])])} of a model_lod_desc.bin,
    pad bytes left out (they hold leftovers), so two tables compare by what each entry resolves to."""
    n1, r1 = struct.unpack_from("<2i", data, 0)
    out = {}
    for i in range(n1):
        at = 4 + r1 + i * 44
        key, = struct.unpack_from("<I", data, at)
        count, rel, mtype = struct.unpack_from("<3I", data, at + 32)
        lods = []
        for k in range(count):
            p = at + 36 + rel + k * 12
            meshes, rel3 = struct.unpack_from("<2I", data, p + 4)
            lods.append((data[p], [data[p + 8 + rel3 + j * 32:p + 8 + rel3 + (j + 1) * 32] for j in range(meshes)]))
        out.setdefault(key, (data[at + 4:at + 29], count, mtype, lods))
    return out


def lost_entries(base: bytes, merged: bytes, new_keys=()) -> list:
    """Keys of `base` that `merged` drops or changes, other than `new_keys` (the paths the merge meant to replace)."""
    b, m = lod_entries(base), lod_entries(merged)
    return sorted("%08x" % k for k, v in b.items() if k not in set(new_keys) and m.get(k) != v)


def models_of(entity: dict) -> list:
    out = []
    for c in entity.get("components", ()):
        for k in ("filename", "modelFilename"):
            v = c.get(k)
            if isinstance(v, str) and v.lower().endswith(".model"):
                out.append(v.lower())
    return out


def scene_models(scene: Path) -> list:
    """The data/... .model paths a scene's entities draw."""
    doc = json.loads(scene.read_text("utf-8-sig"))
    return sorted({m if m.startswith("data/") else "data/" + m for e in doc.get("entities", ()) for m in models_of(e)})


def audit(out_data: Path, d2r: Path, scene: Path, lod_base: Path, mxl: Path, replaced=()) -> dict:
    """Every model the scene draws has its LOD files, textures and a model_lod_desc entry with sane bounds; the base
    table's entries all survive the merge, but for this scene's models and the `replaced` keys (the other maps built
    with it, whose older entries a populated base still holds, #2463)."""
    sys.path.insert(0, str(Path(mxl) / "tools"))
    from model_lod_desc import fnv  # the table's key: FNV-1a of the lower-cased game path
    lod = (out_data / LOD_DESC).read_bytes()
    entries = lod_entries(lod)
    models = scene_models(scene)
    problems, textures = [], set()
    for m in models:
        rel = m[len("data/"):]
        e = entries.get(fnv(m))
        if e is None:
            problems.append(f"no model_lod_desc entry: {m}")
            continue
        lo, hi = struct.unpack("<3f", e[0][:12]), struct.unpack("<3f", e[0][12:24])
        if not all(a <= b for a, b in zip(lo, hi)):
            problems.append(f"inverted bounds: {m}")
        for n in range(e[1]):
            f = out_data / (rel[:-len(".model")] + f"_lod{n}.model")
            if not f.exists() and not (d2r / "data" / f.relative_to(out_data)).exists():
                problems.append(f"missing LOD file: {f.relative_to(out_data).as_posix()}")
            elif f.exists():
                textures |= {t.decode().lower() for t in _texture_refs(f.read_bytes())}
    for t in sorted(textures):
        t_rel = t[len("data/"):] if t.startswith("data/") else t
        if not (out_data / t_rel).exists() and not (d2r / "data" / t_rel).exists():
            problems.append(f"missing texture: {t}")
    base = Path(lod_base).read_bytes()
    lost = lost_entries(base, lod, {fnv(m) for m in models} | set(replaced))
    problems += [f"model_lod_desc entry of the base changed or dropped: {k}" for k in lost]
    return {"models": len(models), "textures": len(textures), "lod_entries": len(entries),
            "base_entries_kept": len(lod_entries(base)) - len(lost),
            "problems": problems}


FLAT = ("lower", "roof", "rock")   # the flat pieces pd2_25d_light.zfight checks
LAYER_GAP = 0.03                   # MXL walls_sprite.LAYER_GAP: what its upright pieces get per wall layer
LOWER_TOP, LOWER_BOTTOM = 0.034, 0.01   # a lower wall's lift at its picture's top and bottom: over the ground (y 0), under the floor art (0.04)
LOWER_SPAN = 800                   # px of picture (diamond frame) over which it falls from LOWER_TOP to LOWER_BOTTOM


def lower_lift(row: float) -> float:
    """The lift of a lower wall's pixel `row` px below its cell's diamond top. One slope for every lower wall: where two
    of different cells overlap, the earlier cell's pixel lies 40 px per row further down its picture, so it is lower and
    the later cell covers it, as classic's cell-by-cell order does (#2952: a corner's fog over the cliff 13 rows below)."""
    return LOWER_TOP - (LOWER_TOP - LOWER_BOTTOM) * min(1.0, max(0.0, row / LOWER_SPAN))


def tilted_lower(ss):
    """MXL lower_mesh (its picture painted on the floor, raised along the camera's view line, so the picture stays on its
    screen points) with lower_lift per vertex instead of one LOWER_LIFT. The quad is affine to the screen, so the lift is
    exact across it; a floor point (x, z) lies 4 (x + z) px below the cell's diamond top (maps_flat.floor_point)."""
    def lower_mesh(rect, uv_rect):
        import maps_flat   # MXL's, on the path once sprite_scene runs
        verts, tris = maps_flat.paint_mesh(rect, uv_rect, ss.ws.WALL_Y)
        out = []
        for p, n, t, uv in verts:
            lift = lower_lift(4 * (p[0] + p[2]))
            d = lift * ss.VIEW_XZ_PER_Y
            out.append(((p[0] + d, p[1] + lift, p[2] + d), n, t, uv))
        return out, tris
    return lower_mesh


SKIRT_OVERLAP = 1.0   # classic px a skirt reaches above its floor line, behind its curtain (#3019)


def overlapped_skirt(ss):
    """MXL skirt_mesh (an upright tile's picture under its floor line, flat on the floor, raised `lift` along the view
    line), its top SKIRT_OVERLAP px above the floor line instead of on it (#3019). The curtain (walls_sprite.tile_mesh)
    stops on that line: two edges of other vertices on one screen line leave pixels neither draws, a dark line along the
    diamond grid in game (the void shows). Above the line the skirt lies on the floor behind its curtain, so the curtain
    covers it, and where it shows it shows the same picture pixel (the same screen point). As #2841's floor padding,
    pieces now overlap across the cut. MXL's floor_point is inlined (no MXL import, so the unit test runs without it)."""
    ws = ss.ws

    def skirt_mesh(rect, uv_rect, lift=None):
        lift = ss.SKIRT_LIFT if lift is None else lift
        x0, y0, x1, y1 = rect
        top, bottom = y0 + ws.WALL_Y, y1 + ws.WALL_Y
        u0, v0, u1, v1 = uv_rect
        k, o = ws.KINK, SKIRT_OVERLAP
        if bottom <= 0:
            return [], []

        def foot(x):
            return abs(x - k) / 2
        # the corners of clamp(foot - o, top, bottom), MXL's kink and its floor-line-crosses-bottom cuts (walls_sprite.columns)
        cuts = {x0, x1} | {x for x in (k, k - 2 * bottom, k + 2 * bottom, k - 2 * (top + o), k + 2 * (top + o),
                                         k - 2 * (bottom + o), k + 2 * (bottom + o)) if x0 < x < x1}
        xs = sorted(cuts)
        n, t = (0.0, 1.0, 0.0), (0.7071, 0.0, -0.7071, -1.0)
        d = lift * ss.VIEW_XZ_PER_Y

        def vertex(x, y):   # MXL maps_flat.floor_point, raised along the view line
            dx, s = (x - k) / ws.PX_PER_UNIT, y / (ws.PX_PER_UNIT / 2)
            return (((s + dx) / 2 + d, lift, (s - dx) / 2 + d), n, t,
                    (u0 + (u1 - u0) * (x - x0) / (x1 - x0), v0 + (v1 - v0) * (y - top) / (bottom - top)))
        verts, tris = [], []
        for a, b in zip(xs, xs[1:]):
            if foot(a) >= bottom and foot(b) >= bottom:
                continue            # the curtain draws this column down to the picture's bottom: no cut, no skirt
            ya, yb = (min(bottom, max(top, foot(x) - o)) for x in (a, b))
            i = len(verts)
            verts += [vertex(a, ya), vertex(b, yb), vertex(b, bottom), vertex(a, bottom)]
            tris += ws.wound(verts, (0.0, 1.0, 0.0), i, [(0, 1, 2), (0, 2, 3)])
        return verts, tris
    return skirt_mesh


CORNER_BACK = 0.3   # world units an upright picture's top leans back along the view line at a cell-corner edge (#3019)


def corner_back(ss, mesh_of):
    """MXL mesh_of, with an upright tile's curtain leaning back along the view line at a cell-corner edge (its rect starts
    at column 0 or ends at 160): the top vertices of that column CORNER_BACK behind, its foot on the floor line (#3019).
    Such an edge stands on the post where the next cell's corner (its kink) stands too, so they meet in depth, and a later
    wall layer (MXL sprite_entity: LAYER_GAP nearer the camera per layer) won the post on one pixel column: a dark line of
    its own edge art through the next cell's picture. Classic draws that next cell later, over it. Leaning back the same
    screen pixels, it loses the post above its foot rows; the foot stays put, so the floor behind never shows through.
    Floors, roofs, lower walls and the skirt keep their mesh."""
    def wrapped(v, rect, uv_rect, light="up", skirt=False):
        verts, tris = mesh_of(v, rect, uv_rect, light, skirt)
        if v.key[0] in (0, 15) or v.key[0] in ss.LOWER_ORIENTATIONS or not (rect[0] == 0 or rect[2] == 2 * ss.ws.KINK):
            return verts, tris
        edge, e = ss.ws.KINK / ss.ws.PX_PER_UNIT, CORNER_BACK
        back = (-e * ss.VIEW_XZ_PER_Y, -e, -e * ss.VIEW_XZ_PER_Y)
        sides = [x for x, cut in ((-edge, rect[0] == 0), (edge, rect[2] == 2 * ss.ws.KINK)) if cut]

        def moved(pos):   # a curtain vertex over its foot on an edge column (the skirt lies flat at SKIRT_LIFT, under 0.5)
            return pos[1] > 0.5 and any(abs(pos[0] - pos[2] - x) < 1e-6 for x in sides)
        return [((tuple(a + d for a, d in zip(pos, back)),) + tuple(rest)) if moved(pos) else (pos, *rest)
                for pos, *rest in verts], tris
    return wrapped


def exact_scale(ws, least, floor_alb):
    """MXL walls_sprite.sprite_model with a vertex scale the game decodes exactly (#3019). D2R's model vertex shader
    (vs_models_v.bin: `mul r0.x, v0.w, l(13.0)`, `exp r0.x, r0.x`, `mul r0.xyz, r0.xxxx, v0.xyz`) scales the snorm16
    position by exp2(13 w) and never reads VertexScale. MXL rounds w to the nearest step, so a model came out up to
    1.4e-4 too small or large about its origin: a 16-cell floor chunk (160 units) 0.009 units short of the next, a dark
    line along every chunk border (AssetKit decodes VertexScale, so it never showed). Here the scale is a w step, the first
    at or over the model's largest coordinate at which its largest grid coordinate (a multiple of TILE: a chunk's far
    border) does not decode short, so chunks meet or overlap by a hair. Every floor model (albedo `floor_alb` in its
    name) that fits in `least` (one chunk) takes that one step, so a cell border two atlas bands of one chunk share
    decodes to the same place in both. Other models keep their own, finer step. MXL takes the largest coordinate as the scale, so one unused vertex (a copy
    of the farthest one, that coordinate moved out to the scale) sets it."""
    import math
    write = ws.sprite_model

    def step(big, grid):
        w = math.ceil(math.log2(big) / 13 * 32767 - 1e-9)
        while True:
            scale = 2 ** (w * 13 / 32767)
            if scale >= big and round(grid / scale * 32767) * scale / 32767 >= grid - 1e-9:
                return scale
            w += 1
    shared = step(least + 2 * FLOOR_LAYER_LIFT * VIEW_XZ_PER_Y, least)   # a layer-2 quad reaches that past the border (#3081)

    def sprite_model(donor, verts, tris, textures, pad=True):
        if not verts:
            return write(donor, verts, tris, textures, pad)
        far, axis = max(((v, i) for v in verts for i in range(3)), key=lambda vi: abs(vi[0][0][vi[1]]))
        big = max(1.0, abs(far[0][axis]))
        grid = max((abs(c) for v in verts for c in v[0] if abs(c) > 1e-6 and abs(c / ws.TILE - round(c / ws.TILE)) < 1e-6),
                   default=0.0)
        scale = shared if big <= shared and floor_alb in textures.get("alb", "") else step(big, grid)
        if scale != big:
            p = list(far[0])
            p[axis] = math.copysign(scale, p[axis] or 1.0)
            verts = list(verts) + [(tuple(p),) + tuple(far[1:])]
        return write(donor, verts, tris, textures, pad)
    return sprite_model


VIEW_XZ_PER_Y = 1.5 ** 0.5   # MXL sprite_scene.VIEW_XZ_PER_Y: x and z per unit of y along the camera's view line
ROOF_TIE = 0.01      # world units every other cell's roof moves nearer the camera (#3081; 0.002 already cleared it in game)
LOWER_TIE = 0.0006   # the same for a lower wall on an odd row: under lower_lift's 0.0012 a row, so classic's row order holds


def view_move(p: dict, dy: float) -> None:
    """Move an entity position `dy` along the camera's view line (x and z VIEW_XZ_PER_Y per unit of y): nearer the
    camera or farther, on the same screen pixels. Straight up, a flat piece slid 9.8 classic px per unit up the screen
    (#3081: a band model 0.03 up left a 1.4 px crack at 4K along its lower cell edges, Phlegethon's lines)."""
    for axis, k in (("x", VIEW_XZ_PER_Y), ("y", 1.0), ("z", VIEW_XZ_PER_Y)):
        p[axis] = round(p.get(axis, 0) + k * dy, 6)


def cell_tie(cls: str, name: str) -> float:
    """The depth tie-break of a roof or lower wall of cell (x, y) (entity mxt_<x>_<y>_<n>) against its neighbours' (#3081).
    Every roof of one height lies in one plane, and lower_lift gives two lower walls on one diagonal (x + y) the same plane;
    where their pictures' rectangles overlap (transparent corners included) the game drew them row by row in turn: black
    striped wedges on tents, roofs and under Zhar's arches. Roofs: every other cell (x + y odd), so no two edge neighbours
    share a plane (a roof picture stays in its 160 x 80 frame). Lower walls: odd rows, so two cells side by side on a
    diagonal differ; LOWER_TIE stays under one row's slope, so a later row still covers an earlier one."""
    m = re.fullmatch(r"mxt_(\d+)_(\d+)_\d+", name or "")
    if not m or cls not in ("roof", "lower"):
        return 0.0
    x, y = int(m.group(1)), int(m.group(2))
    return ROOF_TIE * ((x + y) % 2) if cls == "roof" else LOWER_TIE * (y % 2)


FLOOR_LAYER_LIFT = 0.01   # MXL chunk_mesh: world units a floor layer lies over the one below


def view_layered_chunk(ss):
    """MXL chunk_mesh (one chunk's floor art: each quad a ws.floor_mesh at its cell), with a floor layer's lift over the
    layer below along the camera's view line instead of straight up (#3081): straight up, a layer-2 floor (Phlegethon's
    ground over its lava) slid 0.1 classic px up the screen off the cells under it."""
    ws = ss.ws

    def chunk_mesh(quads, rects: dict, uvs: dict):
        verts, tris = [], []
        for dx, dy, layer, k in quads:
            v, f = ws.floor_mesh(rects[k], uvs[k])
            base, g = len(verts), layer * FLOOR_LAYER_LIFT
            d = g * VIEW_XZ_PER_Y
            verts += [((p[0] + dx * ws.TILE + d, p[1] + g, p[2] + dy * ws.TILE + d), n, t, uv) for p, n, t, uv in v]
            tris += [(a + base, b + base, c + base) for a, b, c in f]
        return verts, tris
    return chunk_mesh


def stack_flat(scene: Path) -> int:
    """Separate the flat pieces of one class that sit at one place (two DS1 wall layers holding lower walls in one cell, as
    Zhar's library does), as classic draws its layers in order; their coplanar pictures z-fight otherwise. A later roof or
    rock is lifted LAYER_GAP per piece under it. Lower walls instead sink each earlier layer under the cell's last one by a
    share of LOWER_BOTTOM: classic draws lower walls cell by cell before any floor, so a lifted one would cover the cliffs
    of the cells after it and the floor art over it (#2952: a pale slab on frozenforestv1's cliff). The earliest stays
    over the black ground. Roofs and lower walls of neighbouring cells also get cell_tie (#3081). Every move is along the
    view line (view_move), so no piece leaves its screen pixels. The scene is rewritten only when a piece moved. -> the
    pieces moved."""
    from pd2_25d_light import model_class
    doc = json.loads(scene.read_text("utf-8-sig"))
    stacks = {}
    for e in doc.get("entities", ()):
        comps = e.get("components", ())
        model = next((c.get("filename") for c in comps if c.get("type") == "ModelDefinitionComponent"), None)
        cls = model_class(model.lower()) if model else None
        if cls not in FLAT:
            continue
        p = next((c.get("position") for c in comps if c.get("type") == "TransformDefinitionComponent"), None)
        if p is None:
            continue
        k = (cls, round(p.get("x", 0), 3), round(p.get("y", 0), 3), round(p.get("z", 0), 3))
        stacks.setdefault(k, []).append((e.get("name"), p))
    lifted = 0
    for k, ps in stacks.items():
        for i, (name, p) in enumerate(ps):
            dy = -(len(ps) - 1 - i) * LOWER_BOTTOM / len(ps) if k[0] == "lower" else LAYER_GAP * i
            dy += cell_tie(k[0], name)
            if dy:
                view_move(p, dy)
                lifted += 1
    if lifted:
        scene.write_text(json.dumps(doc, separators=(",", ":")), encoding="utf-8")
    return lifted


def no_key_specular(out_data: Path, d2r: Path, scene: Path) -> str:
    """Point the scene's classic biome at its own copy of the biome's day visual data file with the global key light's
    specular share at 0 (MXL sprite_scene CLASSIC_LIGHT "spec", written as classic_vis and tinted_biome do). The black ground
    and dark art are a dielectric (F0 0.04) that reflects the key light as a grey sheet; classic has no specular light.
    -> the visual data file's game path."""
    biome_rel = json.loads(scene.read_text("utf-8-sig"))["biomeFilename"]
    biome_file = out_data / biome_rel[len("data/"):]
    biome = json.loads(biome_file.read_text("utf-8-sig"))
    names = [v["visualDataFilename"] for v in biome["visualDataFilenames"]]
    day = next((n for n in names if n.lower().endswith("_day.json")), names[0])
    src = out_data / day[len("data/"):]
    vis = json.loads((src if src.exists() else d2r / day).read_text("utf-8-sig"))
    keys = [c for e in vis["entities"] if e.get("name") == KEY_LIGHT for c in e["components"]
            if c.get("type") == "DirectionalLightDefinitionComponent"]
    if len(keys) != 1:
        raise StageError(f"{day}: {len(keys)} {KEY_LIGHT} lights, want 1")
    keys[0]["specularContribution"] = 0.0
    rel = f"data/hd/env/vis/{biome['name']}.json"
    vis["name"] = biome["name"]
    (out_data / rel[len("data/"):]).parent.mkdir(parents=True, exist_ok=True)
    (out_data / rel[len("data/"):]).write_text(json.dumps(vis, separators=(",", ":")), encoding="utf-8")
    for v in biome["visualDataFilenames"]:
        v["visualDataFilename"] = rel   # one look for every hour, as MXL tinted_biome
    deps = biome.setdefault("dependencies", {}).setdefault("json", [])
    deps[:] = [d for d in deps if d.get("path") not in names] + [{"path": rel}]
    biome_file.write_text(json.dumps(biome, separators=(",", ":")), encoding="utf-8")
    return rel


def atlas_textures(out_data: Path, albedo: Path, export: Path) -> dict:
    """With --albedo: every atlas this build made (`export`: its 1x tables) has a picture and the same table in `albedo`,
    and its texture is BC1 at the picture's size with SET_MIPS + log2(scale) mips (a floor's: floor_mips). -> {"atlases", "scale", "problems"}."""
    from PIL import Image
    problems, scales = [], set()
    tables = sorted(Path(export).glob("*_atlas.json"))
    for js in tables:
        name = js.name[:-len("_atlas.json")]
        mine, pic = albedo / js.name, albedo / (name + "_atlas.png")
        if not pic.is_file() or not mine.is_file():
            problems.append(f"atlas {name} has no picture in --albedo (it would fall back to 1x)")
            continue
        table = json.loads(js.read_text("utf-8"))
        if json.loads(mine.read_text("utf-8")) != table:
            problems.append(f"atlas {name}: the --albedo table differs from this build's layout (export and upscale again)")
            continue
        with Image.open(pic) as im:
            w, h = im.size
        scale = w // table["size"][0]
        scales.add(scale)
        tex = out_data / (ATLAS_TEX % ("m" if name.endswith("_floor") else "t", name))
        cut = name + ("[0-9]*" if name.endswith("_floor") else "-b[0-9]*")   # split_write_floor's, split_write_groups'
        bands = [] if tex.is_file() else sorted(tex.parent.glob(cut + "_alb.texture"))
        if not tex.is_file() and not bands:
            problems.append(f"atlas {name}: no texture {tex.relative_to(out_data).as_posix()}")
            continue
        for t in bands or [tex]:
            head = t.read_bytes()[:16]
            v, tw, th = struct.unpack_from("<3I", head, 4)
            mips = (v >> 24) & 0xFF
            want = floor_mips(scale) if name.endswith("_floor") else SET_MIPS + scale.bit_length() - 1
            wh = (w, min(h, TEX_MAX_SIDE)) if bands else (w, h)
            if head[:4] != b"<DE(" or v & 0xFF != FMT_BC1 or (tw, th) != wh or mips != want:
                problems.append(f"atlas {name}: texture {t.name} is format {v & 0xFF}, {tw} x {th}, {mips} mips; "
                                f"want {FMT_BC1} (BC1), {wh[0]} x {wh[1]}, {want} mips")
    return {"atlases": len(tables), "scale": sorted(scales), "problems": problems}


def floor_mips(scale: int) -> int:
    """#2841: the mips a floor atlas keeps. Each tile owns ATLAS_PAD * scale texels of gutter; at mip k a bilinear tap at
    its tip reaches up to 2^(k+1) texels past it, so a coarser mip would mix two tiles (4 at 4x: mips 0-3). The game's
    ortho camera is 53.03 world units high at any resolution, with no player zoom (MXL hdkit/view/camera.py): 1.5 screen px
    per classic px at 900 px high, so 4x floors sample LOD log2(2400 / height): 1.2 at 1080, 1.7 at 720, 3 only at 300."""
    return (ATLAS_PAD * scale).bit_length() - 1


def bc1_blocks(bc3: bytes) -> bytes:
    """One mip of BC3 blocks as BC1 blocks, without re-encoding (#2507; method: docs/research/pd2-original-maps-25d/
    texture-footprint.md). A block with no cut pixel (alpha < 128) keeps its colour bit-exact in BC1's 4-colour mode
    (endpoints swapped and indices flipped where it needs c0 > c1); one with cut pixels takes the 3-colour mode, both
    endpoints exact, its 1/3 and 2/3 colours at the midpoint and its cut pixels transparent; a fully cut block is
    transparent black. Integer arithmetic only: the same input gives the same bytes."""
    import numpy as np
    b = np.frombuffer(bc3, np.uint8).reshape(-1, 16)
    a0, a1 = b[:, 0:1].astype(np.int32), b[:, 1:2].astype(np.int32)
    bits = sum(b[:, 2 + k].astype(np.uint64) << np.uint64(8 * k) for k in range(6))
    ai = ((bits[:, None] >> (np.uint64(3) * np.arange(16, dtype=np.uint64))) & np.uint64(7)).astype(np.intp)
    w = np.arange(1, 7)
    pal = np.where(a0 > a1, np.hstack([a0, a1, ((7 - w) * a0 + w * a1) // 7]),
                   np.hstack([a0, a1, ((5 - w[:4]) * a0 + w[:4] * a1) // 5, np.zeros_like(a0), np.full_like(a0, 255)]))
    cut = np.take_along_axis(pal, ai, 1) < 128
    c0 = b[:, 8].astype(np.uint16) | b[:, 9].astype(np.uint16) << 8
    c1 = b[:, 10].astype(np.uint16) | b[:, 11].astype(np.uint16) << 8
    cbits = sum(b[:, 12 + k].astype(np.uint32) << np.uint32(8 * k) for k in range(4))
    ci = ((cbits[:, None] >> (np.uint32(2) * np.arange(16, dtype=np.uint32))) & np.uint32(3)).astype(np.uint32)
    some, every = cut.any(1), cut.all(1)
    # opaque: 4-colour mode needs c0 > c1 (equal endpoints: every index draws the same colour, so index 0)
    swap = np.where(some, c0 > c1, c0 < c1)[:, None]
    ci = np.where(~some[:, None] & (c0 == c1)[:, None], 0, ci)
    ci = np.where(some[:, None] & (ci >= 2), 2, ci)   # 3-colour mode: index 2 is the midpoint
    ci = np.where(swap & (~some[:, None] | (ci < 2)), ci ^ 1, ci)
    ci = np.where(cut, 3, ci)                           # transparent
    lo, hi = np.where(swap[:, 0], c1, c0), np.where(swap[:, 0], c0, c1)
    lo, hi = np.where(every, 0, lo), np.where(every, 0, hi)
    packed = (ci << (np.uint32(2) * np.arange(16, dtype=np.uint32))).sum(1, dtype=np.uint32)
    out = np.empty((len(b), 8), np.uint8)
    out[:, 0], out[:, 1], out[:, 2], out[:, 3] = lo & 0xFF, lo >> 8, hi & 0xFF, hi >> 8
    for k in range(4):
        out[:, 4 + k] = (packed >> np.uint32(8 * k)) & 0xFF
    return out.tobytes()


def to_bc1(path: Path, floor: bool = False):
    """A BC3 .texture (MXL d2r_texture's layout: header, a (size, offset) pair per mip, the mips largest first) rewritten
    as BC1 (format 58), every mip kept, a floor atlas's only up to floor_mips (#2841); a BC1 one is left as it is."""
    d = Path(path).read_bytes()
    v, w, h = struct.unpack_from("<3I", d, 4)
    if v & 0xFF == FMT_BC1:
        return
    if d[:4] != b"<DE(" or v & 0xFF != FMT_BC3:
        raise StageError(f"{path}: format {v & 0xFF}, not BC3 ({FMT_BC3})")
    n = (v >> 24) & 0xFF
    mips = []
    for i in range(n):
        size, off = struct.unpack_from("<II", d, 0x24 + 8 * i)
        mips.append(bc1_blocks(d[0x28 + 8 * i + off:0x28 + 8 * i + off + size]))
    if floor:   # write_texture made SET_MIPS + log2(scale) of them
        mips = mips[:floor_mips(1 << (n - SET_MIPS))]
    n = len(mips)
    table, pos = b"", 0
    for i, m in enumerate(mips):
        table += struct.pack("<II", len(m), 0x24 + 8 * n + pos - (0x28 + 8 * i))
        pos += len(m)
    if os.path.lexists(path):
        os.unlink(path)   # never write through a link
    head = bytearray(d[:0x24])
    struct.pack_into("<I", head, 4, (v & 0xFFFF00) | n << 24 | FMT_BC1)
    struct.pack_into("<I", head, 0x1C, n)   # MXL d2r_texture.write_texture: the mip count again
    Path(path).write_bytes(bytes(head) + table + b"".join(mips))


def oversized(out_data: Path) -> list:
    """Every .texture under `out_data` with a side over TEX_MAX_SIDE (#2438: D2R's streaming engine refuses it)."""
    out = []
    for t in sorted(Path(out_data).rglob("*.texture")):
        tw, th = struct.unpack_from("<2I", t.read_bytes()[:16], 8)
        if max(tw, th) > TEX_MAX_SIDE:
            out.append(f"{t.relative_to(out_data).as_posix()} is {tw} x {th}, over D2R's {TEX_MAX_SIDE} limit")
    return out


def floor_bands(places: dict, rects: dict, height: int, band: int, pad: int) -> tuple:
    """Rows of a floor atlas (1x) cut into bands of `band` rows, each picture with its padding whole in one band, so a
    band texture is a plain crop of the atlas picture (no pixel changes) -> ([first row of each band], {key: band})."""
    starts, of = [], {}
    for k in sorted(places, key=lambda k: (places[k][1], k)):
        top, bottom = places[k][1] - pad, places[k][1] + rects[k][3] - rects[k][1] + pad
        if not starts or bottom > starts[-1] + band:
            starts.append(min(top, height - band))
        of[k] = len(starts) - 1
    return starts, of


def pad_floor_edges(px, classic, places, rects, scale, pad, is_diamond):
    """Extend complete floor diamonds into their own atlas gutters before encoding mips."""
    import numpy as np

    gutter = pad * scale
    for key, (x, y) in places.items():
        # The floor mesh always uses the full 160x80 diamond. A smaller or cutout sprite can need its transparency.
        if tuple(rects[key]) != (0, 0, 160, 79) or not is_diamond(classic[y:y + 79, x:x + 160]):
            continue
        left, top, width, height = x * scale, y * scale, 160 * scale, 79 * scale
        tile = px[top:top + height, left:left + width]
        opaque = tile[..., 3] >= 128
        rows = np.flatnonzero(opaque.any(axis=1))
        if not len(rows):
            continue
        ys = np.arange(-gutter, height + gutter)
        xs = np.arange(-gutter, width + gutter)[None, :]
        # Edge colours come from the same row, or the nearest end row at a diamond tip.
        src_y = ys.clip(rows[0], rows[-1])
        first = opaque.argmax(axis=1)[src_y, None]
        last = width - 1 - opaque[:, ::-1].argmax(axis=1)[src_y, None]
        extend = (xs < first) | (xs > last) | (src_y != ys)[:, None]
        # Preserve any internal transparent features. A row wholly missing inside the tile also stays untouched.
        extend &= opaque.any(axis=1)[src_y, None]
        # #2841: only the rim is filled. A cut that the classic art has deeper than RIM_DEPTH inside the mesh diamond
        # (is_diamond accepts up to 7% of the mask missing) keeps its transparency.
        cy, cx = (ys[:, None] + 0.5) / scale, (xs + 0.5) / scale
        deep = (1 - abs(cx - 80) / 80 - abs(cy - 40) / 40) * 40 > RIM_DEPTH
        cut = classic[y + cy.astype(int).clip(0, 78), x + cx.astype(int).clip(0, 159), 3] == 0
        extend &= ~(deep & cut)
        target = px[top - gutter:top + height + gutter, left - gutter:left + width + gutter]
        target[extend, :3] = tile[src_y[:, None], xs.clip(first, last)][extend, :3]
        target[extend, 3] = 255


FLOOR_FIT = (TEX_MAX_SIDE // 4, TEX_MAX_SIDE // 2)   # 1x floor atlas: 4x bands cut rows only, and PIL opens ~179 Mpx


def floor_atlases(ss, pixels: dict, palette) -> list:
    """MXL make_atlas of the floor pictures -> [(rgba, places, rects)]; an atlas over FLOOR_FIT (Poisoned Well's 8-bit keys
    draw twice MXL's 2048 x 4096, #3082) becomes shelf packs FLOOR_FIT[0] wide cut at shelves into atlases of at most
    FLOOR_FIT[1] rows. A map that fits keeps MXL's one atlas as it is."""
    import math
    import numpy as np
    one = ss.make_atlas(pixels, palette)
    if one[0].shape[1] <= FLOOR_FIT[0] and one[0].shape[0] <= FLOOR_FIT[1]:
        return [one]
    ws, pad = ss.ws, ss.ws.PAD
    rects = {k: ws.rect_of(px) for k, px in pixels.items()}
    sizes = {k: (r[2] - r[0], r[3] - r[1]) for k, r in rects.items()}
    places, _ = ws.pack(sizes, FLOOR_FIT[0], pad)
    groups, base = [[]], 0
    for k in sorted(places, key=lambda k: (places[k][1], places[k][0], k)):
        if places[k][1] + sizes[k][1] + pad - base > FLOOR_FIT[1]:
            base = places[k][1] - pad
            groups.append([])
        groups[-1].append(k)
    out = []
    for g in groups:
        mine, used = ws.pack({k: sizes[k] for k in g}, FLOOR_FIT[0], pad)
        height = 1 << max(int(math.log2(ss.MIN_SIDE)), math.ceil(math.log2(used)))
        index = np.zeros((height, FLOOR_FIT[0]), np.uint8)
        for k in g:
            (ax, ay), (x0, y0, _x1, _y1) = mine[k], rects[k]
            for x, y, c in pixels[k]:
                index[ay + y - y0, ax + x - x0] = c
        out.append((ws.bleed(palette[index]), mine, {k: rects[k] for k in g}))
    return out


def split_write_floor(ss):
    """MXL sprite_scene.write_floor, with a floor atlas picture over TEX_MAX_SIDE cut into floor_bands (#2438): one
    texture per band, one model per chunk and band, its UVs in its band. Every upscaled floor also gets sampling padding (#2840, #2841).
    One atlas slot per (key, variant n), so every rarity variant is drawn (#2919; MXL af17598 sprite_scene.py:844-848, 868).
    The body follows MXL write_floor (https://github.com/Nugwa628/mxl2012-d2r, MIT, see NOTICE.md)."""
    import numpy as np
    from PIL import Image
    ws = ss.ws

    def write_floor(out, h, floors, models, opts, ids):
        if not floors:
            return [], 0
        atlases = floor_atlases(ss, {(*v.key, v.n): v.pixels for _x, _y, _n, v in floors}, h.palette)
        albs, size, of, uvs, rects, split = [], 0, {}, {}, {}, len(atlases) > 1
        for j, (rgba, places, mine) in enumerate(atlases):
            own = h.stem + ("_x%d" % j if j else "")   # the first keeps MXL's name (pd2_art_gen.export_of); "_floor" ends each
            name = own + "_floor"
            art = ss.albedo_file(opts.albedo, name)
            # shortcut: a 1x or --scale build is never cut or padded; upgrade if one goes over the limit
            cut = False
            if art is not None:
                with Image.open(art) as im:
                    cut = max(im.size) > TEX_MAX_SIDE
            split = split or cut
            if opts.export:
                Path(opts.export).mkdir(parents=True, exist_ok=True)
                (Path(opts.export) / (name + "_atlas.json")).write_text(json.dumps(
                    {"atlas": name, "size": [rgba.shape[1], rgba.shape[0]], "maps": [h.stem],
                     "tiles": {str(k): {"atlas_xy": places[k], "sprite_rect": mine[k]} for k in sorted(places)}}, indent=0),
                    encoding="utf-8")
            px, scale = ss.texture_pixels(ss.solid_edges(rgba, min(2, ws.PAD - 1)), name, opts)
            # #2841: the upscaler's diamond alpha is inscribed in the 79-row sprite, short of the mesh's 80-row diamond.
            # MXL's maps_upscale is imported only when a full-size tile needs the check.
            if art is not None:
                pad_floor_edges(px, rgba, places, mine, scale, ws.PAD, lambda tile: __import__("maps_upscale").is_diamond(tile))
            H, W = rgba.shape[:2]
            if W * scale > TEX_MAX_SIDE:
                raise SystemExit(f"pd2_25d_stage: floor atlas {name} is {W * scale} wide, over {TEX_MAX_SIDE} (bands cut rows only)")
            band = TEX_MAX_SIDE // scale if cut else H
            starts, mine_of = floor_bands(places, mine, H, band, ws.PAD) if cut else ([0], dict.fromkeys(places, 0))
            stem = ss.FLOOR_ATLAS.replace("_floor_alb", "_floor%d_alb") if cut else ss.FLOOR_ATLAS
            first = len(albs)   # bands of all atlases are numbered on: one model per chunk and band
            for i, y0 in enumerate(starts):
                alb = stem % ((own, i) if cut else own)
                dest = Path(out) / alb[len("data/"):]
                ss.write_texture(dest, np.ascontiguousarray(px[y0 * scale:(y0 + band) * scale]), scale)
                albs.append(alb)
                size += dest.stat().st_size
            for k, r in mine.items():
                of[k], rects[k] = first + mine_of[k], r
                uvs[k] = (places[k][0] / W, (places[k][1] - starts[mine_of[k]]) / band, (places[k][0] + r[2] - r[0]) / W,
                          (places[k][1] - starts[mine_of[k]] + r[3] - r[1]) / band)
        chunks = {}
        for x, y, n, v in floors:
            k = (*v.key, v.n)
            chunks.setdefault((x // ss.CHUNK, y // ss.CHUNK, of[k]), []).append((x % ss.CHUNK, y % ss.CHUNK, n, k))
        ents = []
        for (cx, cy, i) in sorted(chunks):
            path = (ss.CHUNK_MODEL.replace("rock_%d_%d", "rock_%d_%d_%d") % (h.stem, cx, cy, i)
                    if split else ss.CHUNK_MODEL % (h.stem, cx, cy))
            models.write(path, *ss.chunk_mesh(chunks[(cx, cy, i)], rects, uvs),
                         {"alb": albs[i], "nrm": ws.FLAT_NRM, "orm": ws.FLAT_ORM})
            e = ss.chunk_entity(path, cx, cy, next(ids))
            if split:
                e["name"] = "mxc_%d_%d_%d" % (cx, cy, i)   # one entity per chunk and band; MXL reads any mxc_ name as its own
                for c, part in zip(e["components"], ("_t", "_m")):
                    c["name"] = e["name"] + part
            ents.append(e)
        return ents, size
    return write_floor


def split_write_groups(ss, original):
    """MXL sprite_scene.write_groups, with a wall atlas picture over TEX_MAX_SIDE cut into floor_bands (#2482): one
    texture per band, each tile model's UVs in its band. Other groups go to `original` unchanged. The body follows MXL
    write_groups (https://github.com/Nugwa628/mxl2012-d2r, MIT, see NOTICE.md)."""
    import numpy as np
    from PIL import Image
    ws = ss.ws

    def over(opts, group):
        art = ss.albedo_file(getattr(opts, "albedo", None), group)
        if art is None:   # shortcut: a 1x or --scale build is never cut; upgrade if one goes over the limit
            return False
        with Image.open(art) as im:
            return max(im.size) > TEX_MAX_SIDE

    def write_groups(out, handles, needed, models, opts):
        big = {g for g in needed if over(opts, g)}
        stats = original(out, handles, {g: t for g, t in needed.items() if g not in big}, models, opts)
        tex_base = {"nrm": ws.FLAT_NRM, "orm": ws.FLAT_ORM}
        for group in sorted(big):
            h, variants = next((h, t) for h in handles for p, t in h.by_file.items() if h.group(p) == group)
            tiles = {}
            for key, n in needed[group] | ss.existing_tiles(out, group):
                vs = variants.get(key)
                if vs and n < len(vs):
                    px = vs[n].pixels
                    if opts.black_fill == "cut" and ss.CLASS_OF[key[0]] == ss.WALL:
                        px = ss.cut_black(px, h.palette) or px
                    tiles[(key, n)] = px
            rgba, places, rects = ss.make_atlas({ss.tile_name(*t): px for t, px in tiles.items()}, h.palette)
            if getattr(opts, "pinholes", "fill") == "fill":
                rgba = ss.fill_pinholes(rgba)
            if opts.export:
                Path(opts.export).mkdir(parents=True, exist_ok=True)
                (Path(opts.export) / (group + "_atlas.json")).write_text(json.dumps(
                    {"atlas": group, "size": [rgba.shape[1], rgba.shape[0]], "maps": sorted(x.name for x in handles),
                     "tiles": {k: {"atlas_xy": places[k], "sprite_rect": rects[k]} for k in sorted(places)}}, indent=0),
                    encoding="utf-8")
            px, scale = ss.texture_pixels(rgba, group, opts)
            H, W = rgba.shape[:2]
            if W * scale > TEX_MAX_SIDE:
                raise SystemExit(f"pd2_25d_stage: wall atlas {group} is {W * scale} wide, over {TEX_MAX_SIDE} (bands cut rows only)")
            band = TEX_MAX_SIDE // scale
            starts, of = floor_bands(places, rects, H, band, ws.PAD)
            albs, size = [], 0
            for i, y0 in enumerate(starts):
                alb = ss.ATLAS % f"{group}-b{i}"
                dest = Path(out) / alb[len("data/"):]
                ss.write_texture(dest, np.ascontiguousarray(px[y0 * scale:(y0 + band) * scale]), scale)
                albs.append(alb)
                size += dest.stat().st_size
            for (key, n) in sorted(tiles):
                name = ss.tile_name(key, n)
                (ax, ay), r = places[name], rects[name]
                y = ay - starts[of[name]]
                uv = (ax / W, y / band, (ax + r[2] - r[0]) / W, (y + r[3] - r[1]) / band)
                verts, tris = ss.mesh_of(variants[key][n], r, uv, getattr(opts, "light", "up"),
                                         getattr(opts, "classic", False) and getattr(opts, "skirt", "on") == "on")
                if tris:
                    models.write(ss.MODEL % ((group, name.split("_")[0]) + key), verts, tris,
                                 dict(tex_base, alb=albs[of[name]]))
            stats[group] = {"atlas": size, "tiles": len(tiles), "size": [px.shape[1], band * scale], "scale": scale}
        return stats
    return write_groups


SPECIAL = frozenset((10, 11))   # special wall tiles: MXL draws them only on its DOOR_MAPS


def drawn_walls(ss, walls):
    """MXL MapHandle.walls without the cells whose tile has no pixel (#2452), and with the special tiles classic
    draws (#2569) and the left part of each north corner (#2838). MXL keeps a tile whose blocks hold bytes (_has_pixels) even when they decode to index 0 only
    (Caldeum's town walls), and its atlas has no rect for it (walls_sprite.rect_of: min() of nothing); classic draws
    nothing there. Classic draws a special of style < 8 as a wall (207 Kanemith's warp corridor: an ice cliff;
    without it the void behind shows black). A DS1 stores a north corner once, as its right part (orientation 3);
    classic adds the left part (4) of the same style and sequence at the cell, which MXL lists only where the DS1
    stores it (frozenriver1's ice cliffs: a black triangle without it). It follows its right part, as classic adds it,
    unless the cell already has that tile."""
    def wrapped(self, orientations, *args, **kwargs):
        listed = walls(self, frozenset(orientations) | SPECIAL, *args, **kwargs)
        authored, out = {(x, y, v.key) for x, y, _n, v in listed}, []
        for x, y, n, v in listed:
            out.append((x, y, n, v))
            # 1.13c D2Common FUN_6fdb8f00 (rva 0x68f00): each wall of orientation 3 also adds one of orientation 4, same
            # cell and layer (fortress1 (174,15) stores the same corner on two layers: two left parts)
            left = (4,) + tuple(v.key[1:])
            if v.key[0] == 3 and 4 in orientations and left in self.variants and (x, y, left) not in authored:
                out.append((x, y, n, ss.pick(self.variants[left], x, y, n)))
        # 1.13c D2Common FUN_6fdb9820 (rva 0x69820): a special of style >= 8 is never added to the room
        return [w for w in out if w[3].pixels and (w[3].key[0] not in SPECIAL or w[3].key[1] < 8)]
    return wrapped


def clipped_floor_mesh(ws):
    """MXL walls_sprite.floor_mesh, with a floor whose picture covers part of its cell laid over that part only (#2953).
    MXL lays every floor over the cell's whole diamond and stretches its UVs from the picture's rect, so a smaller picture
    samples the atlas around it (its gutter, the next tiles). Classic blits only the tile's own pixels: descend's void
    (26/86, a 9 x 11 speck a cell) drew grey diamonds and its pit edges (50/61, 50/63) a black band. The rect grows by
    the texels MXL's solid_edges spreads each picture's alpha (closing the hairline between cells), so a tile at most that
    short of the diamond (79 rows of its 80, a missing tip) keeps MXL's mesh."""
    full, k, edge = ws.floor_mesh, ws.KINK, min(2, ws.PAD - 1)   # write_floor's solid_edges(rgba, min(2, ws.PAD - 1))

    def clip(poly, axis, bound, keep):   # the part of a convex polygon on the `keep` side of axis = bound
        out = []
        for i, p in enumerate(poly):
            q = poly[i - 1]
            dp, dq = keep * (p[axis] - bound), keep * (q[axis] - bound)
            if (dp >= 0) != (dq >= 0):
                t = dq / (dq - dp)
                out.append((q[0] + (p[0] - q[0]) * t, q[1] + (p[1] - q[1]) * t))
            if dp >= 0:
                out.append(p)
        return out

    def floor_mesh(rect, uv_rect):
        x0, y0, x1, y1 = rect[0] - edge, rect[1] - edge, rect[2] + edge, rect[3] + edge
        if x0 <= 0 and y0 <= 0 and x1 >= 2 * k and y1 >= k:
            return full(rect, uv_rect)
        poly = [(k, 0), (2 * k, k / 2), (k, k), (0, k / 2)]
        for axis, bound, keep in ((0, x0, 1), (0, x1, -1), (1, y0, 1), (1, y1, -1)):
            poly = clip(poly, axis, bound, keep)
        (rx0, ry0, rx1, ry1), (u0, v0, u1, v1) = rect, uv_rect
        n, t, verts = (0.0, 1.0, 0.0), (0.7071, 0.0, -0.7071, -1.0), []
        for px, py in poly:   # MXL floor_mesh's vertex, at a corner of the clipped polygon
            dx, s = (px - k) / ws.PX_PER_UNIT, py / (ws.PX_PER_UNIT / 2)
            verts.append((((s + dx) / 2, ws.FLOOR_LIFT, (s - dx) / 2), n, t,
                          (u0 + (u1 - u0) * (px - rx0) / (rx1 - rx0), v0 + (v1 - v0) * (py - ry0) / (ry1 - ry0))))
        return verts, ws.wound(verts, n, 0, [(0, i, i + 1) for i in range(1, len(verts) - 1)])
    return floor_mesh


def pooled_variants(ss, init):
    """MXL MapHandle.__init__, with each key's tiles pooled across the map's tile files as the engine pools them (#2565).
    MXL draws a key from the first file that has it. D2Common takes every tile of the key in the room's tile library (all
    the level type's DT1s, up to 40) and rolls by their summed rarity, so a rarity-0 tile is drawn only when no tile of
    the key has a rarity: 1.13c FUN_6fdb8b90 (rva 0x68b90; D2CMP 10059 gets the tiles, 10027 their rarity), 1.09d
    FUN_6fd791e0 (rva 0x391e0; D2CMP 10088, 10081). Only later files' tiles with a rarity join:
    the others are never drawn, so a key without them keeps MXL's variants and its output."""
    def wrapped(self, *args, **kwargs):
        init(self, *args, **kwargs)
        # Westmarch's ramp edge (#3279). Buildingses.dt1 has two zero-rarity floors per key.
        # Legacy shows the second (full paving). The first is only a 90- or 1765-pixel fragment.
        if self.name in ("pd2r25d/shadowsofwestmarchv1.ds1", "pd2r25d/shadowsofwestmarchv3.ds1"):
            for key in ((0, 16, 20), (0, 16, 21)):
                self.variants[key] = [self.variants[key][1]]
        pooled = {}
        for k, src in self.source.items():
            more = [v for p, t in self.by_file.items() if p != src for v in t.get(k, ()) if v.rarity > 0]
            if not more:
                continue
            vs = self.variants[k]
            pool = vs + [ss.Variant(k, len(vs) + i, v.rarity, v._pixels, v.roof, v.blocked, v.animated, raw=v._raw)
                         for i, v in enumerate(more)]
            self.variants[k] = pooled.setdefault(src, {})[k] = pool
        for src, keys in pooled.items():   # write_groups reads pixels here; file_tiles' dicts are shared, so copy
            self.by_file[src] = {**self.by_file[src], **keys}
    return wrapped


BUDGET_MAP = "expansion/ghetto/cypherpunk.ds1"   # MXL walls_hd.MAP_LIMITS: the scene budget MXL measured in game


def scene_budget():
    """MXL sprite_scene.limits with MXL's in-game-measured budget (8620 pieces, 7,999,943 bytes) for every map (#2844).
    MXL caps a scene at D2R's largest stock scene (docktown3: 4423 pieces); walls_hd notes D2R reads no entity or byte
    limit from a scene (the engine limit is distinct models). The cap dropped 8159 upright tile placements the converter
    emitted (7034 orientation-14 trees, 1125 other wall pieces) on market2, jungle1-2, tristmap(v2, v3) and urehcity."""
    import walls_hd
    budget = walls_hd.MAP_LIMITS[BUDGET_MAP]
    return lambda h: walls_hd.MAP_LIMITS.get(h.name, budget)


def budget_checked(ss, build):
    """MXL sprite_scene.build that fails when a scene loses a piece to its cap or still exceeds its budget (#2844): MXL
    drops pieces silently and keeps a scene whose base, floor and lights alone are over the limit."""
    def checked(handles, out, opts):
        stats = build(handles, out, opts)
        over = []
        for h in handles:
            s, (limit, max_bytes) = stats[h.name], ss.limits(h)
            if s["capped"] or s["entities"] > limit or s["scene_bytes"] > max_bytes:
                over.append("%s: %d pieces dropped, %d entities / %d bytes against %d / %d"
                            % (h.name, s["capped"], s["entities"], s["scene_bytes"], limit, max_bytes))
        if over:
            raise StageError("scene over its budget:\n  " + "\n  ".join(over))
        return stats
    return checked

def fog_ids(objpreset: str, act: int) -> set:
    """The objpreset Index values of class FOG_CLASS in `act` (1-based) of D2R's objpreset.txt text."""
    rows = [r.split("\t") for r in objpreset.splitlines()]
    h = [c.strip().lower() for c in rows[0]]
    ia, ii, ic = h.index("act"), h.index("index"), h.index("objectclass")
    return {int(r[ii]) for r in rows[1:] if len(r) > max(ia, ii, ic) and r[ia].strip() == str(act)
            and r[ic].strip().lower() == FOG_CLASS and r[ii].strip().isdigit()}


def fog_sprite(frames, palette):
    """(dx0, dy0, frames x h x w float32) of the Fog DCC's direction 0 (MXL dcc.decode): each frame's brightest channel
    in the direction's box, blurred by FOG_BLUR (a Gaussian, the box grown to hold it) so its hard palette-step outline
    does not alias on the texels. Each Fog object gets one whole frame (fog_frame), as classic shows one at a time: a
    mean of the frames was a smooth uniform band that stopped short of classic's cloud shapes."""
    import numpy as np
    dx0, dy0, dw, dh, fr = frames
    lum = np.asarray(palette, np.float32)[:, :3].max(1)
    r = 3 * FOG_BLUR
    k = np.exp(-0.5 * (np.arange(-r, r + 1) / FOG_BLUR) ** 2)
    k /= k.sum()
    out = np.zeros((max(len(fr), 1), dh + 2 * r, dw + 2 * r), np.float32)
    for i, (bx, by, bw, bh, pix) in enumerate(fr):
        a = out[i, r:r + dh, r:r + dw]
        a[by - dy0:by - dy0 + bh, bx - dx0:bx - dx0 + bw] = lum[np.frombuffer(pix, np.uint8).reshape(bh, bw)]
        out[i] = np.apply_along_axis(np.convolve, 1, np.apply_along_axis(np.convolve, 0, out[i], k, "same"), k, "same")
    return dx0 - r, dy0 - r, out


def fog_frame(u, v, n):
    """The frame (of n) Fog object (u, v) shows: a fixed phase from its place, so neighbours differ, as classic's do."""
    return ((u * 92837111) ^ (v * 689287499)) % n


def fog_alpha(fog, floor):
    """Alpha (0-1) of a white layer blended over `floor` (its brightest channel, 0-255) that gives classic's additive
    min(255, floor + fog): floor + a (255 - floor) = floor + fog."""
    import numpy as np
    return np.clip(fog / np.maximum(255.0 - floor, 1.0), 0.0, 1.0)


def fog_floor(hist):
    """The floor brightness the wash is drawn over (#3079): the median of a histogram (256 bins) of the map's classic floor
    pixels (brightest channel), white (255, the void tiles) left out, else 0. One value for the whole map: an alpha from
    each pixel's own floor jumps at every tile edge (a white void tile takes any fog to full white) and gave the HD wash
    stepped diamond edges; with one value the alpha is the summed sprites' own soft shape."""
    import numpy as np
    h = np.asarray(hist, np.float64).copy()
    h[255:] = 0
    return int(np.searchsorted(np.cumsum(h), h.sum() / 2)) if h.sum() else 0


def fog_chunk(cx, cy, chunk, objects, sprite, floor, texels=FOG_TEXELS):
    """The fog layer of floor chunk (cx, cy) (`chunk` cells a side): -> alpha (texels x texels uint8, row = Z, column = X
    across the chunk, its first and last texels on the chunk's edges), or None without fog. objects: [(sub-tile x,
    sub-tile y)] of the Fog objects; sprite: fog_sprite; floor: fog_floor. Classic screen: sub-tile (u, v) at
    ((u - v) 16, (u + v) 8), world (X, Z) cells at ((X - Z) 80, (X + Z) 40)."""
    import numpy as np
    dx0, dy0, spr = sprite
    sh, sw = spr.shape[1:]
    x0, y0 = (cx - cy - 1) * chunk * 80, (cx + cy) * chunk * 40          # the chunk's screen box
    W, H = 2 * chunk * 80 + 1, 2 * chunk * 40 + 1
    fog = np.zeros((H, W), np.float32)
    for u, v in objects:
        sx, sy = (u - v) * 16 + dx0 - x0, (u + v) * 8 + dy0 - y0
        a, b = max(sx, 0), max(sy, 0)
        c, d = min(sx + sw, W), min(sy + sh, H)
        if a < c and b < d:
            fog[b:d, a:c] += spr[fog_frame(u, v, len(spr)), b - sy:d - sy, a - sx:c - sx]
    s = np.linspace(0, chunk, texels)                                    # edge to edge: a neighbour's edge texels match
    X, Z = s[None, :] + cx * chunk, s[:, None] + cy * chunk
    px = np.clip(np.rint((X - Z) * 80 - x0).astype(int), 0, W - 1)
    py = np.clip(np.rint((X + Z) * 40 - y0).astype(int), 0, H - 1)
    out = (fog_alpha(fog[py, px], floor) * 255 + 0.5).astype(np.uint8)
    return out if out.max() >= FOG_MIN else None


def fog_mesh(ws, chunk, texels=FOG_TEXELS):
    """(vertices, triangles) of one quad over a whole floor chunk, FOG_LIFT up, its UV corners on the edge texels'
    centres (half a texel in), so no sampler wraps one edge's texels onto the other."""
    n, t, e, h = (0.0, 1.0, 0.0), (0.7071, 0.0, -0.7071, -1.0), chunk * ws.TILE, 0.5 / texels
    verts = [((x * e, FOG_LIFT, z * e), n, t, (h + x * (1 - 2 * h), h + z * (1 - 2 * h))) for x, z in ((0, 0), (1, 0), (1, 1), (0, 1))]
    return verts, ws.wound(verts, n, 0, [(0, 1, 2), (0, 2, 3)])


def fog_donor(blob: bytes, intensity: float = FOG_INTENSITY) -> bytes:
    """FOG_DONOR's .model with its GrungeMaterial's AlphaIntensity set to `intensity` (MXL d2r_model): at the stock 0.8 the
    wash's full alpha drew only ~0.8 of the white, which left the haze thin and a line where it met the lit white void."""
    import d2r_model as dm   # MXL's, on the path once sprite_scene runs
    gr2 = dm.Gr2File.read(blob)
    tree = dm.parse_tree(gr2)
    todo, seen, n = list(tree["Materials"]), set(), 0
    while todo:
        o = todo.pop()
        if id(o) in seen:
            continue
        seen.add(id(o))
        if isinstance(o, dm.Variant):
            todo.append(o.obj)
        elif isinstance(o, dm.Obj):
            if "AlphaIntensity" in o.f:
                o.f["AlphaIntensity"], n = intensity, n + 1
            todo += o.f.values()
        elif isinstance(o, list):
            todo += o
    if n != 1:
        raise StageError(f"{FOG_DONOR}: {n} AlphaIntensity values, not its one GrungeMaterial's")
    return dm.Writer(gr2).build(tree).write()


def fog_wash(ss, write_floor):
    """write_floor, then a fog model per floor chunk the map's classic Fog objects wash (#3079): FOG_DONOR's blended
    decal quad, its albedo white with fog_chunk's alpha. The DS1 and its objects stay as they are; D2R still spawns them."""
    def wrapped(out, h, floors, models, opts, ids):
        ents, size = write_floor(out, h, floors, models, opts, ids)
        import numpy as np
        import walls_hd   # MXL's, on the path once sprite_scene runs
        import dcc
        ds = h.ds
        want = fog_ids(walls_hd.d2r_bytes("data/global/excel/objpreset.txt").decode("latin-1"), h.act)
        objects = [(o[2], o[3]) for o in ds.objects if o[0] == 2 and o[1] in want]
        if not objects or not floors:
            return ents, size
        pal = np.asarray(h.palette, np.float32)
        sprite = fog_sprite(dcc.decode(walls_hd.d2r_bytes(FOG_DCC))[0], pal)
        lum, hist, seen = pal[:, :3].max(1).astype(int), np.zeros(256), {}
        for _x, _y, _n, v in floors:
            k = (*v.key, v.n)
            if k not in seen:
                seen[k] = np.bincount([lum[c] for _px, _py, c in v.pixels if c], minlength=256)
            hist += seen[k]
        floor = fog_floor(hist)
        donors = [fog_donor(walls_hd.d2r_bytes(FOG_DONOR + "_lod%d.model" % n)) for n in range(models.lods)]
        near = {((u // 5 + i) // ss.CHUNK, (v // 5 + j) // ss.CHUNK) for u, v in objects for i in (-1, 0, 1) for j in (-1, 0, 1)}
        for cx, cy in sorted({(x // ss.CHUNK, y // ss.CHUNK) for x, y, _n, _v in floors} | near):   # a sprite reaches < 1 cell
            if cx < 0 or cy < 0:
                continue
            alpha = fog_chunk(cx, cy, ss.CHUNK, objects, sprite, floor)
            if alpha is None:
                continue
            px = np.empty(alpha.shape + (4,), np.uint8)
            px[..., :3], px[..., 3] = 255, alpha
            alb = ss.FLOOR_ATLAS.replace("_floor_alb", "_fog%d_%d" % (cx, cy)) % h.stem
            dest = Path(out) / alb[len("data/"):]
            ss.write_texture(dest, px, 1)
            path = ss.CHUNK_MODEL.replace("rock_", "fog_") % (h.stem, cx, cy)
            keep, models.donors = models.donors, donors
            try:
                models.write(path, *fog_mesh(ss.ws, ss.CHUNK), {"alb": alb, "nrm": ss.ws.FLAT_NRM, "orm": ss.ws.FLAT_ORM})
            finally:
                models.donors = keep
            models.entries[-1] = (path, FOG_DONOR + ".model", models.entries[-1][2])   # its index entry from the decal's
            e = ss.chunk_entity(path, cx, cy, next(ids))
            e["name"] = "mxc_%d_%d_90" % (cx, cy)   # own (merge_scene), apart from the chunk's floor bands mxc_cx_cy[_i]
            for c, part in zip(e["components"], ("_t", "_m")):
                c["name"] = e["name"] + part
            ents.append(e)
            size += dest.stat().st_size
        return ents, size
    return wrapped


def sprite_scene(mxl: str, argv: list) -> int:
    """MXL `sprite_scene.py` ARGV with split_write_floor and split_write_groups in place of its write_floor and write_groups, drawn_walls around its walls, clipped_floor_mesh for its floor mesh, view_layered_chunk for its chunk_mesh, pooled_variants around MapHandle.__init__, tilted_lower for its lower_mesh, overlapped_skirt for its skirt_mesh, corner_back around its mesh_of, exact_scale around its sprite_model, scene_budget for its limits and budget_checked around its build (the
    checkout is not touched)."""
    sys.path.insert(0, str(Path(mxl) / "tools"))
    import ds1_remap
    import sprite_scene as ss
    if "--name" in argv and argv[argv.index("--name") + 1] in SEQUENCE_BYTE_MAPS:
        ds1_remap.cell_key = cell_key   # every MXL tile lookup calls it through the module
    ss.write_floor = fog_wash(ss, split_write_floor(ss))
    ss.write_groups = split_write_groups(ss, ss.write_groups)
    ss.MapHandle.walls = drawn_walls(ss, ss.MapHandle.walls)
    ss.ws.floor_mesh = clipped_floor_mesh(ss.ws)   # chunk_mesh and mesh_of look it up at each call
    ss.chunk_mesh = view_layered_chunk(ss)   # split_write_floor looks it up at each call
    ss.MapHandle.__init__ = pooled_variants(ss, ss.MapHandle.__init__)
    ss.lower_mesh = tilted_lower(ss)
    ss.skirt_mesh = overlapped_skirt(ss)   # mesh_of looks it up at each call
    ss.mesh_of = corner_back(ss, ss.mesh_of)   # write_groups looks it up at each call
    ss.ws.sprite_model = exact_scale(ss.ws, ss.CHUNK * ss.ws.TILE, "_floor")   # Models.write looks it up at each call
    ss.limits = scene_budget()
    ss.build = budget_checked(ss, ss.build)
    write_index = ss.Models.write_index

    def recorded(self, base):   # the add() arguments, so install replays the maps onto one table in map order (#2463)
        Path(LOD_ADD).write_text(json.dumps([self.entries, self.own or None], default=float), encoding="utf-8")
        return write_index(self, base)
    ss.Models.write_index = recorded
    return ss.main(argv)


def _texture_refs(blob: bytes) -> list:
    """The `data/hd/....texture` paths a .model file names (plain strings in its material block)."""
    out, i = [], blob.find(b"data/hd/")
    while i >= 0:
        j = blob.find(b".texture", i)
        if j < 0:
            break
        s = blob[i:j + len(".texture")]
        if b"\0" not in s and len(s) < 260:
            out.append(s)
        i = blob.find(b"data/hd/", i + 1)
    return out


# ---- commands ----------------------------------------------------------------------------------------------------------
def ship_dt1(specs, out_data: Path) -> list:
    """Copy each --dt1 under the mod-only prefix (pd2r25d/: a PD2-only tile file, #2330) into the overlay, where the
    overlay's lvltypes row names it; stock tile files stay in D2R's CASC. -> the copied rels."""
    shipped = []
    for spec in specs:
        rel, _, f = spec.partition("=")
        rel = rel.replace("\\", "/").lower()
        if rel.startswith("pd2r25d/"):
            dest = out_data / "global/tiles" / rel
            dest.parent.mkdir(parents=True, exist_ok=True)
            shutil.copyfile(f, dest)
            shipped.append(rel)
    return shipped


def build(a) -> dict:
    roles = check_inputs(a)
    out = Path(a.out)
    if out.exists() and any(out.iterdir()):
        raise StageError(f"--out {out} is not empty; a clean build needs a new folder")
    sys.path.insert(0, str(Path(a.mxl) / "tools"))
    from ds1_remap import Ds1
    name = a.name.replace("\\", "/").lower()
    data = Path(a.ds1).read_bytes()
    out_data = out / "data"
    with tempfile.TemporaryDirectory(prefix="pd2_25d_") as tmp:
        stage = Path(tmp)
        excel = stage / "data/global/excel"
        excel.mkdir(parents=True)
        for f in sorted(Path(a.excel).iterdir()):
            if f.name.lower() in EXCEL_READ:
                shutil.copyfile(f, excel / f.name.lower())
        rels = []
        for spec in a.dt1:
            rel, _, f = spec.partition("=")
            dest = stage / "data/global/tiles" / rel.lower()
            dest.parent.mkdir(parents=True, exist_ok=True)
            shutil.copyfile(f, dest)
            rels.append(rel.lower())
        ds1_file = stage / "map.ds1"
        art, hidden = drawn_only(data, Ds1)
        ds1_file.write_bytes(art)
        env = {k: v for k, v in os.environ.items() if k not in SCRUB_ENV}
        env.update(MXL2012_EXTRACT=str(stage), MXL_D2R_EXTRACT=str(Path(a.d2r).resolve()), MXL_TMP=str(stage / "tmp"),
                   MXL_D2R_CACHE=str(stage / "cache"), PYTHONDONTWRITEBYTECODE="1", PYTHONHASHSEED="0")
        report = stage / "report.json"
        albedo = Path(a.albedo).resolve() if getattr(a, "albedo", None) else None
        export = Path(a.export).resolve() if getattr(a, "export", None) else (stage / "export" if albedo else None)
        extra = (["--export", str(export)] if export else []) + (["--albedo", str(albedo)] if albedo else [])
        cmd = [sys.executable, str(Path(__file__).resolve()), "sprite-scene", str(Path(a.mxl).resolve()), "build", str(ds1_file), str(out_data),
               "--dt1", ",".join(rels), "--act", str(a.act), "--classic", "--biome", a.biome, "--name", name,
               "--lod-base", str(Path(a.lod_base).resolve()), "--report", str(report), *extra]
        r = subprocess.run(cmd, cwd=stage, env=env, capture_output=True, text=True)
        if r.returncode:
            raise StageError("sprite_scene failed:\n" + (r.stdout + r.stderr)[-4000:])
        stats = json.loads(report.read_text("utf-8"))
        shutil.copyfile(stage / LOD_ADD, out / LOD_ADD)
        if albedo:   # the 4x atlases (t/ walls, m/ floors) to BC1, top mip kept (#2507); the shared black_/flat_ maps stay
            for t in sorted((out_data / "hd/env/texture/pd2r25d/wallsprite").glob("*/*_alb.texture")):
                to_bc1(t, floor=t.parent.name == "m")
        tex = atlas_textures(out_data, albedo, export) if albedo else None
    tiles = out_data / "global/tiles" / name
    tiles.parent.mkdir(parents=True, exist_ok=True)
    tiles.write_bytes(data)
    ship_dt1(a.dt1, out_data)
    scene = out_data / "hd/env/preset" / (name[:-len(".ds1")] + ".json")
    need(scene, "the scene sprite_scene should have written")
    no_key_specular(out_data, Path(a.d2r), scene)
    stacked = stack_flat(scene)
    check =audit(out_data, Path(a.d2r), scene, Path(a.lod_base), Path(a.mxl))
    check["problems"] += oversized(out_data)
    if tex:
        check["problems"] += tex.pop("problems")
        check["albedo"] = tex
    if check["problems"]:
        raise StageError("the overlay does not resolve:\n  " + "\n  ".join(check["problems"][:40]))
    s = stats.get(name, next(v for k, v in stats.items() if k != "_all"))
    manifest = {
        "schema": "pd2r.25d-stage/1", "name": name, "act": a.act, "biome": a.biome, "hidden_cells_not_drawn": hidden, **({"flat_pieces_stacked": stacked} if stacked else {}), "dt1_order": rels, "inputs": roles,
        "tools": {"mxl": mxl_rev(a.mxl)},
        "scene": {k: s.get(k) for k in ("wall_pieces", "distinct_tiles", "floor_cells", "floor_chunks", "entities",
                                         "capped", "base", "biome", "cells_without_floor", "scene_bytes")},
        "audit": {k: v for k, v in check.items() if k != "problems"},
        "outputs": {p.relative_to(out).as_posix(): sha(p) for p in sorted(out_data.rglob("*")) if p.is_file()},
    }
    (out / "manifest.json").write_text(json.dumps(manifest, indent=1, sort_keys=True) + "\n", encoding="utf-8")
    return manifest


def mxl_rev(repo) -> str:
    """The MXL2012-D2R commit REPO holds (#2623): the REV_FILE pd2_25d_install writes into its renamed copy (which has
    no .git), else REPO's own git HEAD (never that of a repository it sits in), else the commit of the codeload zip
    pd2_25d_install unpacked it from, else unknown."""
    repo = Path(repo)
    try:
        return (repo / REV_FILE).read_text("utf-8").strip()
    except OSError:
        pass
    r = subprocess.run(["git", "-C", str(repo), "rev-parse", "--show-toplevel", "HEAD"], capture_output=True, text=True)
    top, head = (r.stdout.splitlines() + ["", ""])[:2]
    try:
        if not r.returncode and Path(top).samefile(repo):
            return head.strip()
    except OSError:
        pass
    try:
        url = (repo / ".done").read_text("utf-8").strip()
    except OSError:
        url = ""
    m = re.fullmatch(r"https://codeload\.github\.com/Nugwa628/mxl2012-d2r/zip/([0-9a-f]{40})", url)
    return m.group(1) if m else "unknown"


def filelist(a) -> int:
    sys.path.insert(0, str(Path(a.mxl) / "tools"))
    import native  # MXL's CascLib loader (build/CascLib or MXL_NATIVE_DIR)
    storage = native.open_casc(a.game)
    try:
        names = sorted(f.replace("\\", "/").lower() for f, _s, _ok in native.casc_files(storage, "*"))
    finally:
        native.casc.CascCloseStorage(storage)
    Path(a.d2r).mkdir(parents=True, exist_ok=True)
    (Path(a.d2r) / "filelist.txt").write_text("\n".join(names) + "\n", encoding="utf-8")
    print(f"{len(names)} names -> {Path(a.d2r) / 'filelist.txt'}")
    return 0


def main(argv=None) -> int:
    argv = sys.argv[1:] if argv is None else argv
    if argv[:1] == ["sprite-scene"]:   # build's own call: MXL sprite_scene.py with split_write_floor
        return sprite_scene(argv[1], argv[2:])
    ap = argparse.ArgumentParser(description=__doc__, formatter_class=argparse.RawDescriptionHelpFormatter)
    sub = ap.add_subparsers(dest="cmd", required=True)
    f = sub.add_parser("filelist")
    f.add_argument("--mxl", required=True)
    f.add_argument("--game", required=True, help="a D2R game folder (its CASC is read, never written)")
    f.add_argument("--d2r", required=True, help="the D2R extract folder that gets filelist.txt")
    b = sub.add_parser("build")
    for k in ("mxl", "ds1", "palette", "biome", "name", "excel", "d2r", "lod_base", "out"):
        b.add_argument("--" + k.replace("_", "-"), required=True)
    b.add_argument("--export", help="also write every 1x atlas here (<name>_atlas.png + .json, MXL's exchange format)")
    b.add_argument("--albedo", help="build from this folder of upscaled <name>_atlas.png + .json (pd2_25d_upscale.py)")
    b.add_argument("--act", type=int, required=True)
    b.add_argument("--dt1", action="append", default=[], help="REL=FILE, in Dt1Mask order (repeat)")
    a = ap.parse_args(argv)
    if a.cmd == "filelist":
        return filelist(a)
    m = build(a)
    print(json.dumps({"scene": m["scene"], "audit": m["audit"],
                      "outputs": len(m["outputs"])}, indent=1))
    return 0


if __name__ == "__main__":
    sys.exit(main())
