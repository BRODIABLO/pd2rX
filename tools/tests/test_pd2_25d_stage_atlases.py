"""2.5D stage texture formats, atlas dimensions, padding and splitting."""
import json
import os
import struct
import sys
import tempfile
import textwrap
import unittest
from pathlib import Path

sys.path.insert(0, str(Path(__file__).resolve().parent.parent))
import pd2_25d_stage as S  # noqa: E402


class Bc1Tests(unittest.TestCase):
    """#2507: BC3 atlases become BC1 without re-encoding, every mip kept, the same bytes on a rerun."""

    @staticmethod
    def bc3(a):
        import io
        from PIL import Image
        bio = io.BytesIO()
        Image.fromarray(a, "RGBA").save(bio, format="DDS", pixel_format="DXT5")
        d = bio.getvalue()
        return d[148:] if d[84:88] == b"DX10" else d[128:]

    def test_cut_pixels_and_opaque_blocks_survive(self):
        import numpy as np
        from PIL import Image
        rng = np.random.default_rng(1)
        a = rng.integers(0, 256, (64, 64, 4), dtype=np.uint8)
        a[..., 3] = np.where(rng.random((64, 64)) < 0.3, 0, 255)
        a[:8, :8, 3], a[8:16, 8:16, 3], a[16:20, 16:20, :3] = 0, 255, 77   # cut, opaque, one flat colour
        bc3 = self.bc3(a)
        bc1 = S.bc1_blocks(bc3)
        self.assertEqual((len(bc1), S.bc1_blocks(bc3)), (len(bc3) // 2, bc1))
        old, new = (np.array(Image.frombytes("RGBA", (64, 64), d, "bcn", n)) for d, n in ((bc3, 3), (bc1, 1)))
        cut = old[..., 3] < 128
        self.assertTrue(((new[..., 3] < 128) == cut).all())
        opaque = ~cut.reshape(16, 4, 16, 4).any((1, 3)).repeat(4, 0).repeat(4, 1)
        self.assertTrue((old[opaque][:, :3] == new[opaque][:, :3]).all())   # bit-exact colour
        self.assertTrue((new[:8, :8] == 0).all())                            # fully cut: transparent black

    def test_hand_made_blocks_take_the_mode_and_indices_bc1_needs(self):
        def block(a0, a1, abits, c0, c1, cidx):   # BC3: alpha endpoints, 16 3-bit alpha indices, colour block
            a = sum(i << 3 * k for k, i in enumerate(abits))
            return bytes([a0, a1]) + a.to_bytes(6, "little") + struct.pack("<HH", c0, c1) +                 sum(i << 2 * k for k, i in enumerate(cidx)).to_bytes(4, "little")

        def bc1(c0, c1, cidx):
            return struct.pack("<HH", c0, c1) + sum(i << 2 * k for k, i in enumerate(cidx)).to_bytes(4, "little")
        idx = [k % 4 for k in range(16)]
        opaque = [0] * 16                                  # alpha index 0 = a0 = 255
        half = [k % 2 for k in range(16)]                  # a0 = 255 > a1 = 0: odd pixels cut
        cases = (
            # opaque, c0 < c1: endpoints swapped, every index flipped (0<->1, 2<->3), the colours bit-exact
            (block(255, 255, opaque, 0x10, 0x20, idx), bc1(0x20, 0x10, [i ^ 1 for i in idx])),
            # opaque, c0 == c1: in BC1 that is the 3-colour mode, where index 3 is transparent: every index 0
            (block(255, 255, opaque, 0x30, 0x30, idx), bc1(0x30, 0x30, [0] * 16)),
            # opaque, c0 > c1: already BC1's 4-colour mode, unchanged
            (block(255, 255, opaque, 0x20, 0x10, idx), bc1(0x20, 0x10, idx)),
            # cut pixels, c0 > c1: 3-colour mode needs c0 <= c1, so swapped; 1/3 and 2/3 to the midpoint (2); cut -> 3
            (block(255, 0, half, 0x20, 0x10, idx),
             bc1(0x10, 0x20, [3 if k % 2 else {0: 1, 1: 0}.get(i, 2) for k, i in enumerate(idx)])),
        )
        for bc3, want in cases:
            self.assertEqual(S.bc1_blocks(bc3).hex(), want.hex())

    def test_to_bc1_rewrites_the_header_and_every_mip(self):
        import numpy as np
        a = np.full((16, 16, 4), 200, np.uint8)
        mips = [self.bc3(a), self.bc3(a[:8, :8]), self.bc3(a[:4, :4])]
        table, pos = b"", 0
        for i, m in enumerate(mips):
            table += struct.pack("<II", len(m), 0x24 + 8 * len(mips) + pos - (0x28 + 8 * i))
            pos += len(m)
        head = b"<DE(" + struct.pack("<8I", S.FMT_BC3 | 2 << 16 | 3 << 24, 16, 16, 1, 0, 0, 3, 4)
        with tempfile.TemporaryDirectory() as tmp:
            t = Path(tmp) / "x_alb.texture"
            t.write_bytes(head + table + b"".join(mips))
            S.to_bc1(t)
            d = t.read_bytes()
            S.to_bc1(t)   # already BC1: unchanged
            self.assertEqual(t.read_bytes(), d)
        v, w, h = struct.unpack_from("<3I", d, 4)
        self.assertEqual((v & 0xFF, v >> 24, w, h), (S.FMT_BC1, 3, 16, 16))
        for i, m in enumerate(mips):
            size, off = struct.unpack_from("<II", d, 0x24 + 8 * i)
            self.assertEqual(d[0x28 + 8 * i + off:][:size], S.bc1_blocks(m))

    def test_a_floor_atlas_keeps_only_the_mips_its_gutters_isolate(self):
        """#2841: a 4x floor texture (SET_MIPS + 2 = 7 mips) keeps floor_mips(4) = 4, both mip counts rewritten."""
        import numpy as np
        mips = [self.bc3(np.full((8, 8, 4), 10 * i, np.uint8)) for i in range(S.SET_MIPS + 2)]
        table, pos = b"", 0
        for i, m in enumerate(mips):
            table += struct.pack("<II", len(m), 0x24 + 8 * len(mips) + pos - (0x28 + 8 * i))
            pos += len(m)
        head = b"<DE(" + struct.pack("<8I", S.FMT_BC3 | 2 << 16 | len(mips) << 24, 8, 8, 1, 0, 0, len(mips), 4)
        with tempfile.TemporaryDirectory() as tmp:
            t = Path(tmp) / "m" / "x_floor_alb.texture"
            t.parent.mkdir()
            t.write_bytes(head + table + b"".join(mips))
            S.to_bc1(t, floor=True)
            d = t.read_bytes()
        n = S.floor_mips(4)
        v, w, h, _one, _z0, _z1, again = struct.unpack_from("<7I", d, 4)
        self.assertEqual((n, v & 0xFF, v >> 24, (v >> 16) & 0xFF, w, h, again), (4, S.FMT_BC1, n, 2, 8, 8, n))
        end = 0
        for i, m in enumerate(mips[:n]):
            size, off = struct.unpack_from("<II", d, 0x24 + 8 * i)
            self.assertEqual(d[0x28 + 8 * i + off:][:size], S.bc1_blocks(m))
            end = 0x28 + 8 * i + off + size
        self.assertEqual(end, len(d))


class FloorPaddingTests(unittest.TestCase):
    def test_full_floor_fills_its_gutter_without_changing_interior_or_partial_tiles(self):
        import numpy as np

        pad, scale = 4, 4
        places = {"full": (4, 4), "half": (172, 4)}
        rects = {"full": (0, 0, 160, 79), "half": (0, 0, 81, 58)}
        classic = np.zeros((87, 257, 4), dtype=np.uint8)
        atlas = np.zeros((87 * scale, 257 * scale, 4), dtype=np.uint8)
        tile = atlas[16:332, 16:656]
        tile[:, 318:321] = (30, 35, 43, 255)
        tile[100, 321:324] = (55, 57, 63, 255)
        tile[100, 320] = 0  # a transparent feature enclosed by opaque art
        before = atlas.copy()

        S.pad_floor_edges(atlas, classic, places, rects, scale, pad, lambda _: True)

        self.assertEqual(tuple(atlas[0, 0]), (30, 35, 43, 255))
        self.assertEqual(tuple(atlas[116, 671]), (55, 57, 63, 255))
        np.testing.assert_array_equal(tile[100, 320], (0, 0, 0, 0))
        np.testing.assert_array_equal(atlas[before[..., 3] == 255], before[before[..., 3] == 255])
        np.testing.assert_array_equal(atlas[:, 672:], before[:, 672:])

    def test_every_map_covers_the_mesh_diamond(self):
        """#2841: the upscaler's diamond alpha (inscribed in the 79-row sprite) stops short of the mesh's 80-row diamond;
        any map's written floor texture is opaque wherever the mesh samples, one texel of bilinear reach included."""
        import types
        from unittest import mock
        import numpy as np
        from PIL import Image
        scale, pad = 4, 4
        places, rects = {(0, 0): (pad, pad)}, {(0, 0): (0, 0, 160, 79)}
        H, W = 79 + 2 * pad, 160 + 2 * pad
        yy, xx = (np.mgrid[0:H * scale, 0:W * scale] + 0.5) / scale - pad
        px = np.zeros((H * scale, W * scale, 4), np.uint8)
        px[..., :3] = 90
        px[..., 3] = 255 * (abs(xx - 80) / 81.5 + abs(yy - 39.5) / 40.25 <= 1)   # maps_upscale.diamond_alpha's shape
        before, wrote = px.copy(), {}

        def write_texture(dest, a, s):
            wrote[dest.name] = a.copy()
            dest.parent.mkdir(parents=True, exist_ok=True)
            dest.write_bytes(b"t")
        ss = types.SimpleNamespace(
            ws=types.SimpleNamespace(PAD=pad, FLAT_NRM="n", FLAT_ORM="o"), CHUNK=16,
            FLOOR_ATLAS="data/m/%s_floor_alb.texture", CHUNK_MODEL="data/m/%s/rock_%d_%d.model",
            albedo_file=lambda albedo, name: Path(albedo), make_atlas=lambda pixels, pal: (px[::scale, ::scale], places, rects),
            solid_edges=lambda rgba, steps: rgba, texture_pixels=lambda rgba, name, opts: (px, scale),
            write_texture=write_texture,
            chunk_mesh=lambda quads, r, uvs: (quads, uvs), chunk_entity=lambda path, cx, cy, i: {"components": [{}, {}]})
        models = types.SimpleNamespace(write=lambda *a: None)
        floors = [(0, 0, 0, types.SimpleNamespace(key=(0,), n=0, pixels=None))]
        with tempfile.TemporaryDirectory() as tmp, \
                mock.patch.dict(sys.modules, {"maps_upscale": types.SimpleNamespace(is_diamond=lambda t: True)}):
            art = Path(tmp) / "jungle1_floor_atlas.png"
            Image.new("RGBA", (W * scale, H * scale)).save(art)
            S.split_write_floor(ss)(Path(tmp), types.SimpleNamespace(stem="jungle1", palette=None), floors,
                                    models, types.SimpleNamespace(albedo=str(art), export=None), iter(range(10)))
        out = wrote["jungle1_floor_alb.texture"]
        reach = 1 / scale   # one texel, in classic pixels
        mesh = abs(xx - 80) / (80 + 2 * reach) + abs(yy - 40) / (40 + reach) <= 1
        self.assertFalse((before[..., 3][mesh] == 255).all())   # the defect is in the fixture
        self.assertTrue((out[..., 3][mesh] == 255).all())
        inside = before[..., 3] == 255
        np.testing.assert_array_equal(out[inside], before[inside])

    def test_a_notch_that_passes_is_diamond_keeps_its_transparency(self):
        """#2841 review: MXL's is_diamond accepts a mask with up to 7% missing; a cut deeper than the rim stays cut."""
        import numpy as np

        def diamond(h, w, scale, grow):   # maps_upscale.diamond_alpha > 127
            yy, xx = np.mgrid[0:h * scale, 0:w * scale] + 0.5
            return abs(xx - w * scale / 2) / (w * scale / 2 + grow * scale) + abs(yy - h * scale / 2) / (
                h * scale / 2 + grow * scale / 2) <= 1

        def is_diamond(t):                # maps_upscale.is_diamond
            ideal, got = diamond(79, 160, 1, 2.0), t[..., 3] > 0
            return (got & ideal).sum() / max((got | ideal).sum(), 1) > 0.93

        pad, scale = 4, 4
        classic = np.zeros((87, 168, 4), np.uint8)
        tile = classic[pad:pad + 79, pad:pad + 160]
        tile[diamond(79, 160, 1, 2.0)] = (60, 70, 80, 255)
        tile[30:40, :35] = 0                                   # the review's notch
        self.assertTrue(is_diamond(tile))
        px = classic.repeat(scale, 0).repeat(scale, 1)         # a picture that kept the notch
        px[pad * scale:(pad + 79) * scale, pad * scale:(pad + 160) * scale, 3] *= diamond(79, 160, 4, 1.5)
        S.pad_floor_edges(px, classic, {0: (pad, pad)}, {0: (0, 0, 160, 79)}, scale, pad, is_diamond)
        at = lambda x, y: px[int((pad + y) * scale), int((pad + x) * scale), 3]   # noqa: E731
        self.assertEqual(at(30, 35), 0)       # inside the notch
        self.assertEqual(at(80, 79.6), 255)   # the mesh's bottom tip, past the picture's diamond
        self.assertEqual(at(159.8, 40), 255)  # the right tip

    def test_a_contrasting_neighbour_stays_out_of_the_tips_through_mip_3(self):
        """#2841 review: a white tile beside a black one, padded and box-filtered: its tips sample white through mip 3
        (a mip-3 texel is 2 classic px, the pad 4). Coarser mips mix the pads, as before padding (then with black)."""
        import numpy as np
        pad, scale = 4, 4
        places, rects = {"w": (pad, pad), "b": (160 + 3 * pad, pad)}, dict.fromkeys(("w", "b"), (0, 0, 160, 79))
        H, W = 96, 2 * (160 + 2 * pad)   # rows to a multiple of 8, as real atlases (powers of two)
        yy, xx = (np.mgrid[0:H * scale, 0:W * scale] + 0.5) / scale - pad
        px = np.zeros((H * scale, W * scale, 4), np.uint8)
        for k, v in (("w", 255), ("b", 0)):
            x = xx - (places[k][0] - pad)
            inside = abs(x - 80) / 81.5 + abs(yy - 39.5) / 40.25 <= 1
            px[inside] = (v, v, v, 255)
        S.pad_floor_edges(px, px[::scale, ::scale], places, rects, scale, pad, lambda t: True)
        mip = px.astype(float)
        for level in range(1, 4):
            mip = mip.reshape(mip.shape[0] // 2, 2, mip.shape[1] // 2, 2, 4).mean((1, 3))
            s = scale / 2 ** level
            for cx, cy in ((pad + 159.9, pad + 40), (pad + 80, pad + 79.9)):   # right and bottom tips of "w"
                x, y = cx * s - 0.5, cy * s - 0.5
                x0, y0 = int(np.floor(x)), int(np.floor(y))
                fx, fy = x - x0, y - y0
                got = ((1 - fx) * (1 - fy) * mip[y0, x0] + fx * (1 - fy) * mip[y0, x0 + 1]
                       + (1 - fx) * fy * mip[y0 + 1, x0] + fx * fy * mip[y0 + 1, x0 + 1])
                self.assertTrue((got == 255).all(), (level, cx, cy, got))

    def test_a_contrasting_neighbour_stays_out_of_the_tips_at_every_emitted_mip(self):
        """#2841 review: a white tile beside a black one, padded, box-filtered as MXL d2r_texture.mip_chain, encoded BC3
        then BC1 as the stage ships it: bilinear taps at its tips read white at every mip floor_mips keeps, the last
        included. Placed where the taps fall worst (tip 3 classic px past a 4-px boundary), one more mip reads grey."""
        import numpy as np
        from PIL import Image
        pad, scale = 4, 4
        places = {"w": (7, pad), "b": (7 + 160 + 2 * pad, pad)}
        rects = dict.fromkeys(places, (0, 0, 160, 79))
        H, W = 96, 352   # sides a multiple of 16: whole BC1 blocks down to mip 4
        gy, gx = (np.mgrid[0:H * scale, 0:W * scale] + 0.5) / scale
        px = np.zeros((H * scale, W * scale, 4), np.uint8)
        for k, v in (("w", 255), ("b", 0)):
            inside = abs(gx - places[k][0] - 80) / 81.5 + abs(gy - places[k][1] - 39.5) / 40.25 <= 1
            px[inside] = (v, v, v, 255)
        S.pad_floor_edges(px, px[::scale, ::scale], places, rects, scale, pad, lambda t: True)
        tips = ((7 + 159.9, pad + 40), (7 + 80, pad + 79.9))   # right and bottom tips of "w"
        n = S.floor_mips(scale)
        mip, got = px, {}
        for level in range(n + 1):
            if level:
                f = mip.astype(np.float32).reshape(mip.shape[0] // 2, 2, mip.shape[1] // 2, 2, 4).mean((1, 3))
                mip = np.clip(np.rint(f), 0, 255).astype(np.uint8)
            size = mip.shape[1], mip.shape[0]
            dec = np.array(Image.frombytes("RGBA", size, S.bc1_blocks(Bc1Tests.bc3(mip)), "bcn", 1)).astype(float)
            s = scale / 2 ** level
            for cx, cy in tips:
                x, y = cx * s - 0.5, cy * s - 0.5
                x0, y0 = int(np.floor(x)), int(np.floor(y))
                fx, fy = x - x0, y - y0
                got[level, cx] = ((1 - fx) * (1 - fy) * dec[y0, x0] + fx * (1 - fy) * dec[y0, x0 + 1]
                                  + (1 - fx) * fy * dec[y0 + 1, x0] + fx * fy * dec[y0 + 1, x0 + 1])[:3].min()
        for level in range(n):
            for cx, _cy in tips:
                self.assertEqual(got[level, cx], 255, (level, cx))
        self.assertLess(got[n, tips[0][0]], 250)   # the first mip dropped would mix the black neighbour in

    def test_full_size_cutout_is_left_alone(self):
        import numpy as np

        atlas = np.zeros((87, 168, 4), dtype=np.uint8)
        atlas[8, 40] = (70, 80, 90, 255)
        before = atlas.copy()
        S.pad_floor_edges(atlas, before, {"cutout": (4, 4)}, {"cutout": (0, 0, 160, 79)}, 1, 4, lambda _: False)
        np.testing.assert_array_equal(atlas, before)


class TextureLimitTests(unittest.TestCase):
    """#2438: no .texture over D2R's TEX_MAX_SIDE; a floor atlas over it is cut into bands without changing a pixel."""

    def test_a_texture_over_the_limit_is_reported(self):
        with tempfile.TemporaryDirectory() as tmp:
            for name, w, h in (("ok", 8192, 8192), ("big", 8192, 16384)):
                (Path(tmp) / f"{name}.texture").write_bytes(b"<DE(" + struct.pack("<3I", S.FMT_BC3, w, h))
            got = S.oversized(Path(tmp))
            self.assertEqual(len(got), 1)
            self.assertIn("big.texture is 8192 x 16384", got[0])

    def test_each_picture_lies_whole_in_one_band(self):
        pad, band, height = 4, 100, 260
        places = {k: (8, 4 + 40 * k) for k in range(6)}   # 32 rows tall + 2 pad: rows 0-40, 40-80, ... 200-240
        rects = {k: (0, 0, 16, 32) for k in places}
        starts, of = S.floor_bands(places, rects, height, band, pad)
        self.assertEqual(starts, [0, 80, 160])            # the picture at rows 80-120 would straddle row 100
        for k, (x, y) in places.items():
            y0 = starts[of[k]]
            self.assertTrue(y0 <= y - pad and y + 32 + pad <= y0 + band <= height)

    def test_a_split_wall_atlas_stays_under_the_limit_with_its_uvs(self):
        import types
        import numpy as np
        from PIL import Image
        scale, W, H = 4, 8, 4096   # #2482: 1x wall atlas 8 x 4096, picture 32 x 16384: two bands of 2048 rows
        keys = [(1, 0, k) for k in range(H // 40 - 1)]
        places = {"wall_%d_%d_%d" % k: (2, 4 + 40 * i) for i, k in enumerate(keys)}
        rects = {n: (0, 0, 4, 32) for n in places}
        px = np.random.default_rng(0).integers(0, 255, (H * scale, W * scale, 4), dtype=np.uint8)
        wrote, meshes, passed = {}, [], []

        def write_texture(dest, a, s):
            wrote[dest.name] = a
            dest.parent.mkdir(parents=True, exist_ok=True)
            dest.write_bytes(b"t")
        handle = types.SimpleNamespace(by_file={"w.dt1": {k: [types.SimpleNamespace(pixels=[(0, 0, 1)])] for k in keys}},
                                       group=lambda p: "g-a5", palette=None, name="m")
        ss = types.SimpleNamespace(
            ws=types.SimpleNamespace(PAD=4, FLAT_NRM="n", FLAT_ORM="o"), ATLAS="data/t/%s_alb.texture", MODEL="%s/%s/%d_%d_%d",
            CLASS_OF={1: "wall"}, WALL="wall", existing_tiles=lambda out, g: set(), tile_name=lambda key, n: "wall_%d_%d_%d" % key,
            albedo_file=lambda albedo, name: Path(albedo) if name == "g-a5" else None,
            make_atlas=lambda pixels, pal: (px[::scale, ::scale], places, rects), fill_pinholes=lambda rgba: rgba,
            texture_pixels=lambda rgba, name, opts: (px, scale), write_texture=write_texture,
            mesh_of=lambda v, r, uv, light, skirt: (uv, [0]))
        models = types.SimpleNamespace(write=lambda path, verts, tris, tex: meshes.append((path, verts, tex)))
        with tempfile.TemporaryDirectory() as tmp:
            art = Path(tmp) / "g-a5_atlas.png"
            Image.new("RGBA", (W * scale, H * scale)).save(art)
            opts = types.SimpleNamespace(albedo=str(art), export=None, black_fill="keep")
            needed = {"g-a5": {(k, 0) for k in keys}, "small-a5": set()}
            stats = S.split_write_groups(ss, lambda out, hs, nd, m, o: passed.append(sorted(nd)) or {})(
                Path(tmp), [handle], needed, models, opts)
        self.assertEqual(passed, [["small-a5"]])           # a group under the limit goes to MXL's own write_groups
        self.assertEqual(sorted(wrote), ["g-a5-b0_alb.texture", "g-a5-b1_alb.texture"])
        self.assertTrue(all(max(a.shape[:2]) <= S.TEX_MAX_SIDE for a in wrote.values()))
        self.assertEqual((stats["g-a5"]["tiles"], len(meshes)), (len(keys), len(keys)))
        for path, (u0, v0, u1, v1), tex in meshes:
            band = wrote[tex["alb"].rsplit("/", 1)[-1]]
            bh, bw = band.shape[:2]
            x, y = places["wall_" + path.rsplit("/", 1)[-1]]
            got = band[round(v0 * bh):round(v1 * bh), round(u0 * bw):round(u1 * bw)]
            self.assertTrue(np.array_equal(got, px[y * scale:(y + 32) * scale, x * scale:(x + 4) * scale]))

    def test_a_wall_tile_without_a_pixel_is_not_drawn(self):
        import types
        full, empty = types.SimpleNamespace(key=(1, 0, 0), pixels=[(0, 0, 5)]), types.SimpleNamespace(key=(1, 0, 0), pixels=[])
        walls = S.drawn_walls(None, lambda self, orients: [(0, 0, 0, full), (1, 0, 0, empty), (2, 0, 1, full)])
        self.assertEqual([w[0] for w in walls(None, {1})], [0, 2])

    def test_special_tiles_below_style_8_are_drawn(self):
        import types
        cliff = types.SimpleNamespace(key=(10, 1, 0), pixels=[(0, 0, 5), (1, 0, 9)])
        door = types.SimpleNamespace(key=(11, 7, 1), pixels=[(0, 0, 5)])
        marker = types.SimpleNamespace(key=(10, 9, 46), pixels=[(0, 0, 117), (1, 0, 117)])
        coloured = types.SimpleNamespace(key=(11, 8, 0), pixels=[(0, 0, 5), (1, 0, 9)])
        asked = []
        walls = S.drawn_walls(None, lambda self, orients: asked.append(orients) or
                              [(0, 0, 0, cliff), (1, 0, 0, marker), (2, 0, 0, coloured), (3, 0, 0, door)])
        self.assertEqual([w[0] for w in walls(None, {1, 15})], [0, 3])
        self.assertEqual(asked, [frozenset({1, 15, 10, 11})])

    @staticmethod
    def north_corner_walls(listed, variants):
        """drawn_walls over a MapHandle whose MXL walls() lists `listed` and whose tile set holds `variants`."""
        import types
        ss = types.SimpleNamespace(pick=lambda vs, x, y, n: vs[0])
        return S.drawn_walls(ss, lambda self, orients: list(listed)), types.SimpleNamespace(variants=variants)

    def test_a_north_corner_also_draws_its_left_part(self):
        import types
        right = types.SimpleNamespace(key=(3, 0, 5), pixels=[(0, 0, 5)])
        left = types.SimpleNamespace(key=(4, 0, 5), pixels=[(1, 0, 9)])
        other = types.SimpleNamespace(key=(4, 0, 6), pixels=[(1, 0, 9)])
        walls, h = self.north_corner_walls([(40, 50, 0, right), (41, 50, 0, right)],
                                           {(3, 0, 5): [right], (4, 0, 5): [left], (4, 0, 6): [other]})
        self.assertEqual(walls(h, {3, 4}), [(40, 50, 0, right), (40, 50, 0, left), (41, 50, 0, right), (41, 50, 0, left)])
        self.assertEqual(walls(h, {3}), [(40, 50, 0, right), (41, 50, 0, right)])   # 4 not asked for: not drawn

    def test_a_north_corner_on_two_layers_draws_two_left_parts(self):
        import types   # fortress1 (174,15): layers 0 and 1 both store (3, 1, 0), neither its left part
        right = types.SimpleNamespace(key=(3, 1, 0), pixels=[(0, 0, 5)])
        left = types.SimpleNamespace(key=(4, 1, 0), pixels=[(1, 0, 9)])
        walls, h = self.north_corner_walls([(174, 15, 0, right), (174, 15, 1, right)], {(3, 1, 0): [right], (4, 1, 0): [left]})
        self.assertEqual(walls(h, {3, 4}), [(174, 15, 0, right), (174, 15, 0, left), (174, 15, 1, right), (174, 15, 1, left)])

    def test_an_authored_left_part_is_not_drawn_twice(self):
        import types
        right = types.SimpleNamespace(key=(3, 0, 5), pixels=[(0, 0, 5)])
        left = types.SimpleNamespace(key=(4, 0, 5), pixels=[(1, 0, 9)])
        walls, h = self.north_corner_walls([(40, 50, 0, right), (40, 50, 1, left)], {(3, 0, 5): [right], (4, 0, 5): [left]})
        self.assertEqual(walls(h, {3, 4}), [(40, 50, 0, right), (40, 50, 1, left)])

    def test_a_left_part_without_a_tile_or_a_pixel_is_not_drawn(self):
        import types
        right = types.SimpleNamespace(key=(3, 0, 5), pixels=[(0, 0, 5)])
        hidden = types.SimpleNamespace(key=(3, 0, 7), pixels=[(0, 0, 5)])
        empty = types.SimpleNamespace(key=(4, 0, 5), pixels=[])
        walls, h = self.north_corner_walls([(40, 50, 0, right), (63, 97, 0, hidden)], {(3, 0, 5): [right], (4, 0, 5): [empty]})
        self.assertEqual(walls(h, {3, 4}), [(40, 50, 0, right), (63, 97, 0, hidden)])

    def test_every_scene_gets_the_budget_mxl_measured_in_game(self):
        """#2844: MXL's default cap (docktown3, 4423 pieces) dropped emitted tree and wall pieces on 7 maps."""
        import types
        from unittest import mock
        stub = types.SimpleNamespace(MAX_PLACED=4423, MAX_BYTES=4_651_080,
                                     MAP_LIMITS={S.BUDGET_MAP: (8620, 7_999_943), "act1/own.ds1": (9000, 9_000_000)})
        with mock.patch.dict(sys.modules, {"walls_hd": stub}):
            limits = S.scene_budget()
        self.assertEqual(limits(types.SimpleNamespace(name="pd2r25d/jungle1.ds1")), (8620, 7_999_943))
        self.assertEqual(limits(types.SimpleNamespace(name="act1/own.ds1")), (9000, 9_000_000))

    def test_the_converter_keeps_every_piece_and_fails_over_budget(self):
        """#2844: sprite_scene wires scene_budget and budget_checked into MXL's build: a 6000-piece scene (over MXL's
        4423 default) keeps every piece; a 9000-piece scene, or one whose base alone is over the bytes, fails the stage."""
        fake = textwrap.dedent('''
            import walls_hd
            ws = walls_hd
            def write_floor(*a): pass
            def write_groups(*a): pass
            def mesh_of(*a): pass
            CHUNK = 16
            class MapHandle:
                def __init__(self, *a): pass
                def walls(self, *a): pass
            class Models:
                def write_index(self, base): pass
            def limits(h):
                return walls_hd.MAP_LIMITS.get(h.name, (walls_hd.MAX_PLACED, walls_hd.MAX_BYTES))
            class H:
                def __init__(self, name): self.name = name
            def build(handles, out, opts):   # MXL build: cap the new pieces to what the limits leave after the base
                stats = {}
                for h in handles:
                    limit, max_bytes = limits(h)
                    kept = min(opts["pieces"], max(0, limit - opts["base"]))
                    stats[h.name] = {"capped": opts["pieces"] - kept, "entities": opts["base"] + kept,
                                     "scene_bytes": opts["bytes"] + 500 * kept}
                return stats
            def main(argv):
                if isinstance(argv, list):   # the key a cell of sequence byte 200 draws (#3082)
                    import ds1_remap
                    return ds1_remap.cell_key(0x03b0c801)
                return build([H("pd2r25d/jungle1.ds1")], None, argv)
            ''')
        walls_hd = ("MAX_PLACED, MAX_BYTES = 4423, 4_651_080\nMAP_LIMITS = {%r: (8620, 7_999_943)}\n"
                    "TILE = 10.0\ndef sprite_model(*a): pass\n" % S.BUDGET_MAP)
        with tempfile.TemporaryDirectory() as tmp:
            (Path(tmp) / "tools").mkdir()
            (Path(tmp) / "tools/sprite_scene.py").write_text(fake, "utf-8")
            (Path(tmp) / "tools/walls_hd.py").write_text(walls_hd + "KINK, PAD = 80, 4\nfloor_mesh = None\n", "utf-8")
            (Path(tmp) / "tools/ds1_remap.py").write_text("def cell_key(c):\n    return (c >> 20) & 0x3F, (c >> 8) & 0x3F\n", "utf-8")

            def run(argv=None, **opts):
                for m in ("sprite_scene", "walls_hd", "ds1_remap"):
                    sys.modules.pop(m, None)
                try:
                    return S.sprite_scene(tmp, opts if argv is None else argv)
                finally:
                    sys.path.remove(str(Path(tmp) / "tools"))
                    for m in ("sprite_scene", "walls_hd", "ds1_remap"):
                        sys.modules.pop(m, None)
            # #3082: Poisoned Well reads the whole sequence byte; every other map keeps MXL's 6-bit key
            self.assertEqual(run(["build", "m.ds1", "--name", "pd2r25d/poisonedwellv2.ds1"]), (59, 200))
            self.assertEqual(run(["build", "m.ds1", "--name", "pd2r25d/descend.ds1"]), (59, 8))
            stats = run(base=100, pieces=6000, bytes=1000)
            self.assertEqual(stats["pd2r25d/jungle1.ds1"]["capped"], 0)
            self.assertEqual(stats["pd2r25d/jungle1.ds1"]["entities"], 6100)
            with self.assertRaisesRegex(S.StageError, "jungle1.ds1: 480 pieces dropped"):
                run(base=100, pieces=9000, bytes=1000)
            with self.assertRaisesRegex(S.StageError, "0 pieces dropped, 100 entities / 9000000 bytes"):
                run(base=100, pieces=0, bytes=9_000_000)

    def test_westmarch_uses_complete_ramp_floors_only(self):
        from types import SimpleNamespace

        keys = (0, 16, 20), (0, 16, 21), (0, 16, 19), (1, 16, 20)
        tiles = {k: [SimpleNamespace(n=n, rarity=0) for n in range(2)] for k in keys}

        def init(h):
            h.variants = tiles.copy()
            h.source = dict.fromkeys(tiles, "buildingses.dt1")
            h.by_file = {"buildingses.dt1": tiles}

        for stem in ("shadowsofwestmarchv1", "shadowsofwestmarchv3", "fortress1"):
            h = SimpleNamespace(name=f"pd2r25d/{stem}.ds1")
            S.pooled_variants(None, init)(h)
            expected = [0, 0, 0, 0] if stem == "fortress1" else [1, 1, 0, 0]
            self.assertEqual([h.variants[k][0].n for k in keys], expected)
            self.assertTrue(all(len(vs) == 2 for vs in tiles.values()))

    def test_a_key_pools_the_later_files_tiles_with_a_rarity(self):
        import types

        class Variant:  # MXL sprite_scene.Variant's constructor
            def __init__(self, key, n, rarity, pixels=None, roof=0, blocked=0, animated=False, raw=None):
                self.key, self.n, self.rarity, self._pixels, self._raw = key, n, rarity, pixels, raw
                self.roof, self.blocked, self.animated = roof, blocked, animated

        a, b, c, d = (0, 1, 0), (0, 2, 0), (0, 3, 0), (0, 4, 0)
        files = {"first.dt1": {a: [Variant(a, 0, 0, "ice?")], b: [Variant(b, 0, 4, "b0")], d: [Variant(d, 0, 0, "d0")]},
                 "later.dt1": {a: [Variant(a, 0, 0, "dead"), Variant(a, 1, 7, "ice")], b: [Variant(b, 0, 0, "x")],
                               c: [Variant(c, 0, 2, "c")], d: [Variant(d, 0, 0, "d1")]}}
        shared = files["first.dt1"]

        def init(self):  # MXL MapHandle.__init__: the first file with a key wins
            self.variants, self.source, self.by_file = {}, {}, {}
            for p, t in files.items():
                self.by_file[p] = t
                for k, vs in t.items():
                    self.variants.setdefault(k, vs)
                    self.source.setdefault(k, p)

        h = types.SimpleNamespace(name="other.ds1")
        S.pooled_variants(types.SimpleNamespace(Variant=Variant), init)(h)
        self.assertEqual([(v.n, v.rarity, v._pixels) for v in h.variants[a]], [(0, 0, "ice?"), (1, 7, "ice")])
        self.assertIs(h.variants[b], shared[b])            # a later rarity-0 tile is never drawn: the key is untouched
        self.assertIs(h.variants[d], shared[d])            # rarity 0 in every file: the first tile, as the engine draws
        self.assertIs(h.by_file["first.dt1"][a], h.variants[a])   # write_groups finds the pooled tile by its number
        self.assertEqual(len(shared[a]), 1)                 # file_tiles' shared lists are not changed
        if os.environ.get("PD2R_MXL"):                      # MXL's own pick: the pooled rarity-0 tile is never drawn
            sys.path.insert(0, str(Path(os.environ["PD2R_MXL"]) / "tools"))
            import sprite_scene as ss
            self.assertEqual({ss.pick(h.variants[a], x, 0, 0)._pixels for x in range(50)}, {"ice"})

    def test_every_floor_variant_gets_its_own_slot(self):
        """#2919: two rarity variants of one key each get an atlas slot, and each cell's quad samples its own variant.
        Ported from MXL af17598 tests/test_sprite_scene.py:578-618 (https://github.com/Nugwa628/mxl2012-d2r, MIT)."""
        import types
        import numpy as np
        rects, wrote, meshes = {}, {}, []

        def make_atlas(pixels, pal):   # one 160 x 79 slot per key, stacked; the slot's colour is its pixels value
            places = {k: (4, 4 + 87 * i) for i, k in enumerate(sorted(pixels))}
            rects.update(dict.fromkeys(pixels, (0, 0, 160, 79)))
            rgba = np.zeros((4 + 87 * len(pixels), 168, 4), np.uint8)
            for k, (x, y) in places.items():
                rgba[y:y + 79, x:x + 160] = pixels[k]
            return rgba, places, rects

        def write_texture(dest, a, s):
            wrote[dest.name] = a
            dest.parent.mkdir(parents=True, exist_ok=True)
            dest.write_bytes(b"t")
        ss = types.SimpleNamespace(
            ws=types.SimpleNamespace(PAD=4, FLAT_NRM="n", FLAT_ORM="o"), CHUNK=16,
            FLOOR_ATLAS="data/m/%s_floor_alb.texture", CHUNK_MODEL="data/m/%s/rock_%d_%d.model",
            albedo_file=lambda albedo, name: None, make_atlas=make_atlas, solid_edges=lambda rgba, steps: rgba,
            texture_pixels=lambda rgba, name, opts: (rgba, 1), write_texture=write_texture,
            chunk_mesh=lambda quads, r, uvs: (quads, uvs), chunk_entity=lambda path, cx, cy, i: {"components": [{}, {}]})
        key = (0, 0, 1)
        first, last = (types.SimpleNamespace(key=key, n=n, pixels=c) for n, c in ((0, 50), (1, 90)))
        floors = [(0, 0, 0, first), (1, 0, 0, last), (2, 0, 0, first), (3, 0, 0, last)]
        models = types.SimpleNamespace(write=lambda path, quads, uvs, tex: meshes.append((quads, uvs)))
        with tempfile.TemporaryDirectory() as tmp:
            S.split_write_floor(ss)(Path(tmp), types.SimpleNamespace(stem="m", palette=None), floors, models,
                                    types.SimpleNamespace(albedo=None, export=tmp), iter(range(10)))
            table = json.loads((Path(tmp) / "m_floor_atlas.json").read_text("utf-8"))
        slots = {k: v["atlas_xy"] for k, v in table["tiles"].items()}
        self.assertEqual(sorted(slots), [str((*key, 0)), str((*key, 1))])
        self.assertNotEqual(slots[str((*key, 0))], slots[str((*key, 1))])
        atlas = wrote["m_floor_alb.texture"]
        (quads, uvs), = meshes
        for (_dx, _dy, _n, k), (_x, _y, _l, v) in zip(quads, floors):
            self.assertEqual(k, (*key, v.n))
            u0, v0, u1, v1 = uvs[k]
            h, w = atlas.shape[:2]
            self.assertTrue((atlas[round(v0 * h):round(v1 * h), round(u0 * w):round(u1 * w)] == v.pixels).all())

    def test_a_split_floor_keeps_every_pixel_and_its_uvs(self):
        import types
        import numpy as np
        from PIL import Image
        scale, W, H = 4, 8, 4096   # 1x atlas 8 x 4096, picture 32 x 16384: two bands of 2048 rows
        places = {(k, 0): (2, 4 + 40 * k) for k in range(H // 40 - 1)}
        rects = {k: (0, 0, 4, 32) for k in places}
        px = np.random.default_rng(0).integers(0, 255, (H * scale, W * scale, 4), dtype=np.uint8)
        wrote, meshes = {}, []

        def write_texture(dest, a, s):
            wrote[dest.name] = a
            dest.parent.mkdir(parents=True, exist_ok=True)
            dest.write_bytes(b"t")
        ss = types.SimpleNamespace(
            ws=types.SimpleNamespace(PAD=4, FLAT_NRM="n", FLAT_ORM="o"), CHUNK=16,
            FLOOR_ATLAS="data/m/%s_floor_alb.texture", CHUNK_MODEL="data/m/%s/rock_%d_%d.model",
            albedo_file=lambda albedo, name: Path(albedo), make_atlas=lambda pixels, pal: (px[::scale, ::scale], places, rects),
            solid_edges=lambda rgba, steps: rgba, texture_pixels=lambda rgba, name, opts: (px, scale),
            write_texture=write_texture, chunk_mesh=lambda quads, r, uvs: (quads, uvs),
            chunk_entity=lambda path, cx, cy, i: {"components": [{}, {}]})
        models = types.SimpleNamespace(write=lambda path, quads, uvs, tex: meshes.append((quads, uvs, tex)))
        floors = [(k % 16, k // 16 * 16, 0, types.SimpleNamespace(key=(k,), n=0, pixels=None)) for k, _n in places]
        with tempfile.TemporaryDirectory() as tmp:
            art = Path(tmp) / "m_floor_atlas.png"
            Image.new("RGBA", (W * scale, H * scale)).save(art)
            opts = types.SimpleNamespace(albedo=str(art), export=None)
            ents, _size = S.split_write_floor(ss)(Path(tmp), types.SimpleNamespace(stem="m", palette=None), floors,
                                                  models, opts, iter(range(10 ** 6)))
        self.assertEqual(sorted(wrote), ["m_floor0_alb.texture", "m_floor1_alb.texture"])
        self.assertTrue(all(a.shape[:2] == (S.TEX_MAX_SIDE, W * scale) for a in wrote.values()))
        self.assertEqual(len({e["name"] for e in ents}), len(ents))
        for quads, uvs, tex in meshes:
            band = wrote[tex["alb"].rsplit("/", 1)[-1]]
            bh, bw = band.shape[:2]
            for _dx, _dy, _n, k in quads:
                u0, v0, u1, v1 = uvs[k]
                x, y = places[k]
                got = band[round(v0 * bh):round(v1 * bh), round(u0 * bw):round(u1 * bw)]
                self.assertTrue(np.array_equal(got, px[y * scale:(y + 32) * scale, x * scale:(x + 4) * scale]))

if __name__ == "__main__":
    unittest.main()
