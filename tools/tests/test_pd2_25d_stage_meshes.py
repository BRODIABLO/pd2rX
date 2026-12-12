"""2.5D stage floor and wall mesh geometry and quantization."""
import sys
import unittest
from pathlib import Path

sys.path.insert(0, str(Path(__file__).resolve().parent.parent))
import pd2_25d_stage as S  # noqa: E402


class ClippedFloorMeshTests(unittest.TestCase):
    """#2953: a floor picture smaller than its cell is laid over its own rect only, never stretched over the diamond."""
    import types
    WS = types.SimpleNamespace(KINK=80, PX_PER_UNIT=8.0, FLOOR_LIFT=0.04, PAD=4, floor_mesh=lambda rect, uv: "mxl",
                               wound=lambda verts, n, base, faces: [tuple(base + i for i in f) for f in faces])

    def mesh(self, rect, uv=(0.5, 0.25, 0.75, 0.5)):
        return S.clipped_floor_mesh(self.WS)(rect, uv)

    def test_a_full_or_nearly_full_tile_keeps_mxls_mesh(self):
        for rect in ((0, 0, 160, 79), (0, 0, 158, 79), (2, 1, 160, 78)):   # within solid_edges' 2 texels of the 160 x 80 diamond
            self.assertEqual(self.mesh(rect), "mxl")

    def test_descends_void_speck_samples_only_its_own_picture(self):
        verts, tris = self.mesh((107, 13, 116, 24))   # (0, 26, 22): 26/86's 9 x 11 picture
        self.assertEqual(len(tris), len(verts) - 2)
        du, dv = 2 * 0.25 / 9, 2 * 0.25 / 11          # the 2 texels solid_edges spreads
        for (x, y, z), _n, _t, (u, v) in verts:
            self.assertEqual(y, 0.04)
            self.assertTrue(0 <= x <= 10 and 0 <= z <= 10)                       # inside its cell
            self.assertTrue(0.5 - du - 1e-9 <= u <= 0.75 + du + 1e-9 and 0.25 - dv - 1e-9 <= v <= 0.5 + dv + 1e-9)
        xs = sorted(p[0] for p, *_ in verts)
        self.assertLess(xs[-1] - xs[0], 4)                                       # a speck, not the 10-unit diamond

    def test_a_pit_edge_keeps_its_lower_part_only(self):
        verts, _ = self.mesh((0, 35, 160, 79))   # (0, 50, 61): the lower part of a pit edge
        self.assertIn((10.0, 0.04, 10.0), [p for p, *_ in verts])               # MXL's bottom corner (80, 80)
        self.assertNotIn((0.0, 0.04, 0.0), [p for p, *_ in verts])              # the top corner (80, 0) is cut


class OverlappedSkirtTests(unittest.TestCase):
    """#3019: an upright tile's skirt reaches SKIRT_OVERLAP px above the floor line, where its curtain stops, so no
    pixel on that line is left to neither (the dark diamond-grid lines in game), and it shows the picture's own pixels."""
    import types
    LIFT, VIEW = 0.06, 1.5 ** 0.5
    WS = types.SimpleNamespace(KINK=80, PX_PER_UNIT=8.0, WALL_Y=80,
                               wound=lambda verts, n, base, faces: [tuple(base + i for i in f) for f in faces])
    SS = types.SimpleNamespace(ws=WS, SKIRT_LIFT=LIFT, VIEW_XZ_PER_Y=VIEW)
    RECT, UV = (20, -100, 150, 10), (0.25, 0.5, 0.75, 0.625)   # 130 x 110 px, from 20 px above the cell's top corner to 90 below

    def screen(self, p):   # the diamond-frame pixel the game camera shows a skirt point on (inverse of the vertex map)
        x, _y, z = p
        d = self.LIFT * self.VIEW
        return 80 + 8 * (x - z), 4 * (x - d + z - d)

    def covered(self, verts, tris, pt):
        def side(a, b, c):
            return (b[0] - a[0]) * (c[1] - a[1]) - (b[1] - a[1]) * (c[0] - a[0])
        for t in tris:
            a, b, c = (self.screen(verts[i][0]) for i in t)
            s = (side(a, b, pt), side(b, c, pt), side(c, a, pt))
            if min(s) >= 0 or max(s) <= 0:
                return True
        return False

    def test_the_skirt_covers_both_sides_of_the_floor_line(self):
        verts, tris = S.overlapped_skirt(self.SS)(self.RECT, self.UV)
        top, bottom = self.RECT[1] + 80, self.RECT[3] + 80
        for x in range(self.RECT[0] + 1, self.RECT[2]):
            foot = abs(x - 80) / 2
            if not top < foot < bottom:
                continue
            for dy in (-S.SKIRT_OVERLAP + 0.05, -0.05, 0.0, 0.05, 1.0):   # the curtain draws rows above foot, the skirt now from foot - 1
                if top < foot + dy < bottom:
                    self.assertTrue(self.covered(verts, tris, (x, foot + dy)), (x, dy))
            if foot - S.SKIRT_OVERLAP - 0.5 > top:
                self.assertFalse(self.covered(verts, tris, (x, foot - S.SKIRT_OVERLAP - 0.5)))   # only the overlap: no more

    def test_every_vertex_samples_the_picture_pixel_it_shows(self):
        (x0, y0, x1, y1), (u0, v0, u1, v1) = self.RECT, self.UV
        verts, _ = S.overlapped_skirt(self.SS)(self.RECT, self.UV)
        for p, n, _t, (u, v) in verts:
            sx, sy = self.screen(p)
            self.assertEqual((p[1], n), (self.LIFT, (0.0, 1.0, 0.0)))
            self.assertAlmostEqual(u, u0 + (u1 - u0) * (sx - x0) / (x1 - x0))
            self.assertAlmostEqual(v, v0 + (v1 - v0) * (sy - (y0 + 80)) / (y1 - y0))

    def test_no_skirt_where_the_curtain_reaches_the_pictures_bottom(self):
        self.assertEqual(S.overlapped_skirt(self.SS)((0, -150, 160, -80), self.UV), ([], []))   # ends on the top corner's row
        verts, _ = S.overlapped_skirt(self.SS)((0, -150, 160, -60), self.UV)   # ends 20 rows below it: the middle 80 columns
        self.assertTrue(all(39 <= self.screen(p)[0] <= 121 for p, *_ in verts))


class CornerBackTests(unittest.TestCase):
    """#3019: an upright picture whose edge stands on a cell corner (column 0 or 160) leans its top back along the view line,
    so the next cell's corner piece (drawn later in classic) wins the post over a later wall layer's edge; the screen
    pixels, the foot on the floor line and the skirt stay where they were, and nothing is added."""
    import types
    S15 = 1.5 ** 0.5
    SS = types.SimpleNamespace(ws=types.SimpleNamespace(KINK=80, PX_PER_UNIT=8.0), LOWER_ORIENTATIONS=frozenset(range(16, 20)),
                               VIEW_XZ_PER_Y=S15)
    N, T, UV = (0.0, 1.0, 0.0), (0.7071, 0.0, -0.7071, -1.0), (0.0, 0.0)

    def vert(self, x_minus_z, y, x_plus_z=6.0):
        return (((x_plus_z + x_minus_z) / 2, y, (x_plus_z - x_minus_z) / 2), self.N, self.T, self.UV)

    def lean(self, key, rect, verts):
        got = S.corner_back(self.SS, lambda *a: (verts, ["tris"]))(self.types.SimpleNamespace(key=key), rect, None, "up", True)
        self.assertEqual(got[1], ["tris"])
        self.assertEqual(len(got[0]), len(verts))   # nothing added: no strip, no stub at an open end
        return [p for p, *_ in got[0]]

    def test_a_cell_corner_edge_leans_back_from_its_top_and_keeps_its_foot(self):
        verts = [self.vert(-10, 5.0), self.vert(-10, 0.0), self.vert(0, 4.0), self.vert(0, 0.0),   # column 0 and the kink
                 self.vert(-10, 0.06)]                                                            # a skirt vertex
        got = self.lean((4, 1, 3), (0, -128, 80, -24), verts)
        e = S.CORNER_BACK
        want = tuple(a - d for a, d in zip(verts[0][0], (e * self.S15, e, e * self.S15)))
        for g, w in zip(got[0], want):
            self.assertAlmostEqual(g, w)
        self.assertAlmostEqual(got[0][0] - got[0][2], -10)   # still on column 0: the same screen x
        self.assertEqual(got[1:], [p for p, *_ in verts[1:]])  # its foot, the kink and the skirt stay

    def test_the_far_corner_edge_too_and_only_cell_corner_edges_of_upright_tiles(self):
        verts = [self.vert(10, 5.0), self.vert(0, 5.0)]
        got = self.lean((3, 1, 3), (80, -141, 160, -30), verts)   # wall_3_1_3: its edge on column 160 leans, the kink cut not
        self.assertNotEqual(got[0], verts[0][0])
        self.assertEqual(got[1], verts[1][0])
        for key, rect in (((3, 1, 3), (80, -141, 150, -30)), ((0, 1, 5), (0, 0, 160, 79)), ((15, 0, 0), (0, 0, 160, 79)),
                          ((17, 2, 0), (0, 0, 160, 79))):        # an edge off the corner; floor, roof, lower wall
            self.assertEqual(self.lean(key, rect, verts), [p for p, *_ in verts])


class ExactScaleTests(unittest.TestCase):
    """#3019: D2R's vertex shader scales a model by exp2(13 w), not VertexScale (vs_models_v.bin), so the written scale
    must be a w step, a floor chunk's far border must not decode short of the next chunk's first cell, and two models of
    one chunk (its atlas bands) must decode a point they share to the same place."""
    import math
    import types

    @staticmethod
    def v(x, z):
        return ((x, 0.04, z), (0.0, 1.0, 0.0), (0.7071, 0.0, -0.7071, -1.0), (0.0, 0.0))

    def write(self, verts, least=160.0, alb="data/hd/env/texture/pd2r25d/x_floor0_alb"):
        got = []
        ws = self.types.SimpleNamespace(TILE=10.0, sprite_model=lambda d, v, t, x, pad=True: got.append(v) or (b"", 0, 0))
        S.exact_scale(ws, least, "_floor")(b"donor", verts, [(0, 1, 2)], {"alb": alb}, False)
        pts = [p for p, *_ in got[0]]
        return pts, max(1.0, max(abs(c) for p in pts for c in p))   # the scale MXL's sprite_model takes

    def decode(self, c, scale):   # as MXL writes (w, snorm16) and the game decodes: float32 exp2(13 w)
        import numpy as np
        w = round(self.math.log2(scale) / 13 * 32767)
        return float(np.float32(round(c / scale * 32767)) / np.float32(32767) * np.exp2(np.float32(13 * w / 32767)))

    def test_a_chunk_decodes_as_written_and_its_border_never_short(self):
        v = self.v
        verts = [v(0, 0), v(160, 0), v(160, 160), v(0, 160), v(70, 90)]   # a 16-cell chunk's corners
        w = round(self.math.log2(160) / 13 * 32767)
        self.assertLess(2 ** (w * 13 / 32767), 160)                        # MXL's w: the game's chunk is 0.009 short
        pts, scale = self.write(verts)
        self.assertEqual(pts[:5], [p for p, *_ in verts])                  # the mesh's own vertices are untouched
        w = round(self.math.log2(scale) / 13 * 32767)
        self.assertAlmostEqual(2 ** (w * 13 / 32767), scale, places=9)     # exp2(13 w) gives the scale back
        self.assertGreaterEqual(scale, 160)
        self.assertGreaterEqual(self.decode(160, scale), 160)              # the border meets or overlaps

    def test_two_bands_of_one_chunk_decode_a_shared_border_alike(self):
        v = self.v
        _, a = self.write([v(0, 0), v(160, 160), v(70, 90)])               # one band reaches the chunk's far border
        _, b = self.write([v(0, 0), v(130, 130), v(70, 90)])               # another stops at cell 13
        _, c = self.write([v(0, 0), v(28.9, 7.2), v(5, 9)], alb="data/hd/env/texture/pd2r25d/wallsprite/t/x_alb")
        self.assertEqual(a, b)
        self.assertLess(c, 30)                                             # a wall keeps its own, finer step
        for x in (70, 90, 130):
            self.assertEqual(self.decode(x, a), self.decode(x, b))

    def test_a_model_past_the_shared_scale_takes_its_own_step(self):
        v = ((1.0, 0.5, 0.25), (0.0, 1.0, 0.0), (0.7071, 0.0, -0.7071, -1.0), (0.0, 0.0))
        pts, scale = self.write([v, v, v], least=0.5)
        self.assertEqual((len(pts), scale), (3, 1.0))                      # 1.0 = exp2(0): w 0, on a step: nothing added

if __name__ == "__main__":
    unittest.main()
