#!/usr/bin/env python3
"""Synthetic-fixture tests for automap_gen.py (no game data needed).

Each fixture is a tiny .mxv built here, with a known answer:
  quad            a flat quad: four outline edges, no diagonal
  seam            one flat surface split over two meshes with duplicate
                  vertices on the seam: welded, the seam draws nothing
  crease          two quads at 90 degrees: the fold is a major outline
  doorway         room + corridor + vertical shaft joined by portals: every
                  opening is a rim kept at FAR (so at every level of detail)
  tunnels         two disconnected tunnels overlapping in plan, at different
                  heights: nothing welded across, different colours
  curved          a curved wall (11.25 degrees per facet): minor contours kept
  partition       a thin wall (two faces 2 units apart): both kept
  reversed rim    the same portal polygon in both groups, reversed: drawn once,
                  both groups keep the link
  no visibility   geometry-only file: accepted, no links
  big group       one group with more vertices than a 16-bit index reaches:
                  split over batches, every triangle kept
  truncated       a cut companion / level file is rejected
  failed staging  a truncated level and one with a NaN vertex lose their
                  maps (and stale companions), the other level and the
                  command go on
  staging tree    stage refuses a tree without the staging marker or with
                  a symlinked data/levels and skips symlinked level dirs:
                  nothing is written through a link
  write paths     a planted .tmp symlink is replaced, not written through;
                  --cache / --report outside the staging tree's directory
                  or inside the tree are refused
plus determinism, decoded positions against the source, and size bounds.

Run: python3 tools/assets/test_automap_gen.py   (also `make -C tests`)
"""

import math
import os
import struct
import sys
import unittest

sys.path.insert(0, os.path.dirname(os.path.abspath(__file__)))
import automap_gen as A  # noqa: E402


# ---- synthetic .mxv writer ---------------------------------------------------

def mxv(groups, portals=None, dests=None, names=None):
    """groups: [[(verts, tris), ...meshes]]; portals: [[verts...] per portal]
    per group (None = geometry-only file); dests: [[dest...]] per group."""
    out = bytearray(b'PRJX' + struct.pack('<I', 3))
    out += struct.pack('<H', 1) + b'tex.bmp\0'
    out += struct.pack('<H', len(groups))
    for meshes in groups:
        out += struct.pack('<H', len(meshes))
        for verts, tris in meshes:
            out += struct.pack('<hHH', 0, 0, len(verts))
            for i, (x, y, z) in enumerate(verts):
                out += struct.pack('<3fIII2f', x, y, z, 0, 0xFFFFFFFF, 0, float(i), 0.0)
            out += struct.pack('<H', 1)
            out += struct.pack('<HHHHH', 0, 0, len(verts), 0, len(tris))
            for a, b, c in tris:
                out += struct.pack('<HHHH3f', a, b, c, 0, 0.0, 1.0, 0.0)
    if portals is None:
        out += struct.pack('<H', 0)          # no visibility: read as num_animations
        out += struct.pack('<HH', 0, 0)
        return bytes(out)
    out += struct.pack('<H', 2)
    ng = len(groups)
    for g in range(ng):
        out += (names[g] if names else b'g%d' % g) + b'\0'
        out += struct.pack('<3f3f', 0, 0, 0, 1, 1, 1)
        out += struct.pack('<H', len(portals[g]))
        for pv in portals[g]:
            out += struct.pack('<H', len(pv))
            for p in pv:
                out += struct.pack('<3f', *p)
            out += struct.pack('<H', 0)
    for g in range(ng):
        for d in dests[g]:
            out += struct.pack('<HH', d, 0)
    for _ in range(3):
        out += b'\0' * (ng * 4 * 4)
        out += struct.pack('<%dH' % ng, *([0] * ng))
    out += struct.pack('<%df' % (ng * ng), *([0.0] * (ng * ng)))
    out += struct.pack('<HHHH', 0, 0, 0, 0)  # cells, start positions, up, anims
    out += struct.pack('<HH', 0, 0)
    return bytes(out)


def quad(x0, y0, z0, du, dv):
    """Two-triangle quad from corner (x0,y0,z0) along vectors du, dv."""
    p0 = (x0, y0, z0)
    p1 = (x0 + du[0], y0 + du[1], z0 + du[2])
    p2 = (p1[0] + dv[0], p1[1] + dv[1], p1[2] + dv[2])
    p3 = (x0 + dv[0], y0 + dv[1], z0 + dv[2])
    return [p0, p1, p2, p3], [(0, 1, 2), (0, 2, 3)]


def box(x0, y0, z0, sx, sy, sz, open_faces=()):
    """Closed box as one mesh (faces: -x +x -y +y -z +z), minus open_faces."""
    verts, tris = [], []
    faces = {
        '-x': ((x0, y0, z0), (0, 0, sz), (0, sy, 0)),
        '+x': ((x0 + sx, y0, z0), (0, sy, 0), (0, 0, sz)),
        '-y': ((x0, y0, z0), (sx, 0, 0), (0, 0, sz)),
        '+y': ((x0, y0 + sy, z0), (0, 0, sz), (sx, 0, 0)),
        '-z': ((x0, y0, z0), (0, sy, 0), (sx, 0, 0)),
        '+z': ((x0, y0, z0 + sz), (sx, 0, 0), (0, sy, 0)),
    }
    for name in ('-x', '+x', '-y', '+y', '-z', '+z'):
        if name in open_faces:
            continue
        o, du, dv = faces[name]
        v, t = quad(o[0], o[1], o[2], du, dv)
        base = len(verts)
        verts += v
        tris += [(a + base, b + base, c + base) for a, b, c in t]
    return verts, tris


def model(src):
    geo = A.read_mxv_geometry(src)
    return A.build_level(geo)


def segs(lvl, g=None, cls=None):
    out = []
    for gm in lvl.groups:
        if g is not None and gm.index != g:
            continue
        for a, b, c, lod, kind in gm.segments:
            if cls is None or c == cls:
                out.append((gm.welder.pos[a], gm.welder.pos[b], c, lod, kind))
    return out


def same_seg(s, p, q, eps=1e-3):
    def close(u, v):
        return all(abs(u[k] - v[k]) <= eps for k in range(3))
    return (close(s[0], p) and close(s[1], q)) or (close(s[0], q) and close(s[1], p))


class AutomapTests(unittest.TestCase):

    def roundtrip(self, src):
        out, lvl = A.build_amap(src)
        a = A.decode_amap(out, src)
        return out, lvl, a

    def test_quad_has_four_edges_no_diagonal(self):
        v, t = quad(0, 0, 0, (512, 0, 0), (0, 0, 512))
        lvl = model(mxv([[(v, t)]]))
        s = segs(lvl)
        self.assertEqual(len(s), 4)
        for e in s:
            self.assertFalse(same_seg(e, (0, 0, 0), (512, 0, 512)), 'diagonal kept')
            self.assertFalse(same_seg(e, (512, 0, 0), (0, 0, 512)), 'diagonal kept')

    def test_seam_weld_adds_no_outline(self):
        # one 1024x512 floor split into two meshes sharing x=512 (duplicated
        # vertices, different UVs in the writer): the seam is flat
        v1, t1 = quad(0, 0, 0, (512, 0, 0), (0, 0, 512))
        v2, t2 = quad(512, 0, 0, (512, 0, 0), (0, 0, 512))
        lvl = model(mxv([[(v1, t1), (v2, t2)]]))
        gm = lvl.groups[0]
        self.assertEqual(gm.stats['welded_verts'], 6)
        for e in segs(lvl):
            self.assertFalse(same_seg(e, (512, 0, 0), (512, 0, 512)), 'seam drawn')
        # outline: the four sides, the long sides merged across the seam
        self.assertEqual(len(segs(lvl)), 4)

    def test_right_angle_crease_kept(self):
        v1, t1 = quad(0, 0, 0, (512, 0, 0), (0, 0, 512))         # floor
        v2, t2 = quad(0, 0, 0, (0, 0, 512), (0, 512, 0))         # wall x=0
        lvl = model(mxv([[(v1 + v2, t1 + [(a + 4, b + 4, c + 4) for a, b, c in t2])]]))
        crease = [e for e in segs(lvl) if same_seg(e, (0, 0, 0), (0, 0, 512))]
        self.assertEqual(len(crease), 1)
        self.assertEqual(crease[0][2], A.CLASS_MAJOR)

    def doorway_level(self):
        # group 0: room 0..1024 (x) with an opening on +x (x=1024, z 384..640,
        # y 0..256); group 1: corridor x 1024..2048; group 2: shaft above the
        # corridor's far end, through an opening in its ceiling.
        room = box(0, 0, 0, 1024, 512, 1024, open_faces=('+x',))
        corr = box(1024, 0, 384, 1024, 256, 256, open_faces=('-x', '+y'))
        shaft = box(1792, 256, 384, 256, 1024, 256, open_faces=('-y',))
        door = [(1024, 0, 384), (1024, 256, 384), (1024, 256, 640), (1024, 0, 640)]
        hole = [(1792, 256, 384), (2048, 256, 384), (2048, 256, 640), (1792, 256, 640)]
        return mxv([[room], [corr], [shaft]],
                   portals=[[door], [list(reversed(door)), hole], [list(reversed(hole))]],
                   dests=[[1], [0, 2], [1]])

    def test_doorway_and_shaft_kept_at_every_lod(self):
        src = self.doorway_level()
        out, lvl, a = self.roundtrip(src)
        rims = [e for e in segs(lvl) if e[4] == A.KIND_RIM]
        # each opening's four sides appear exactly once, at FAR
        for p, q in (((1024, 0, 384), (1024, 256, 384)),
                     ((1792, 256, 384), (2048, 256, 384))):
            hits = [e for e in rims if same_seg(e, p, q)]
            self.assertEqual(len(hits), 1)
            self.assertEqual(hits[0][3], A.LOD_FAR)
        self.assertEqual(len(rims), 8)
        # FAR prefix of the decoded file holds the rims (and all major FAR edges)
        far_pairs = sum(b.major[A.LOD_FAR] // 2 for b in a.batches)
        self.assertGreaterEqual(far_pairs, 8)
        # every group keeps its surfaces at every LOD (fills are LOD-free)
        for g, gr in enumerate(a.groups):
            self.assertGreater(gr.num_parts, 0)
        # links: both directions of both portals
        self.assertEqual(sorted((g, d) for g, _, d, _ in a.links), [(0, 1), (1, 0), (1, 2), (2, 1)])

    def test_overlapping_tunnels_stay_distinct(self):
        t1 = box(0, 0, 0, 2048, 256, 256, open_faces=('-x', '+x'))
        t2 = box(0, 600, 0, 2048, 256, 256, open_faces=('-x', '+x'))
        src = mxv([[t1], [t2]], portals=[[], []], dests=[[], []])
        out, lvl, a = self.roundtrip(src)
        ys0 = {p[1] for p in lvl.groups[0].welder.pos}
        ys1 = {p[1] for p in lvl.groups[1].welder.pos}
        self.assertEqual(ys0, {0.0, 256.0})
        self.assertEqual(ys1, {600.0, 856.0})
        self.assertNotEqual(a.groups[0].colour, a.groups[1].colour)
        self.assertLess(a.groups[0].max[1], a.groups[1].min[1])

    def test_curved_wall_keeps_contours(self):
        n = 8                                  # 90 degrees in 8 facets
        verts, tris = [], []
        for i in range(n + 1):
            ang = math.radians(90.0 * i / n)
            x, z = 1024 * math.cos(ang), 1024 * math.sin(ang)
            verts += [(x, 0.0, z), (x, 512.0, z)]
        for i in range(n):
            a, b, c, d = 2 * i, 2 * i + 2, 2 * i + 3, 2 * i + 1
            tris += [(a, b, c), (a, c, d)]
        lvl = model(mxv([[(verts, tris)]]))
        minor = [e for e in segs(lvl) if e[2] == A.CLASS_MINOR]
        self.assertEqual(len(minor), n - 1)    # every interior facet line
        for e in minor:
            self.assertEqual(abs(e[0][1] - e[1][1]), 512.0)   # vertical lines

    def test_thin_partition_kept(self):
        # two parallel 4x... faces 2 units apart joined by a 2-unit top cap
        left = quad(0, 0, 0, (0, 0, 512), (0, 512, 0))
        right = quad(2, 0, 0, (0, 512, 0), (0, 0, 512))
        cap = quad(0, 512, 0, (0, 0, 512), (2, 0, 0))
        verts, tris = [], []
        for v, t in (left, right, cap):
            base = len(verts)
            verts += v
            tris += [(a + base, b + base, c + base) for a, b, c in t]
        lvl = model(mxv([[(verts, tris)]]))
        gm = lvl.groups[0]
        self.assertEqual(gm.stats['welded_verts'], 8)        # not welded across
        top = [e for e in segs(lvl) if e[0][1] == 512.0 and e[1][1] == 512.0 and e[0][0] == e[1][0]]
        self.assertEqual(len(top), 2)                        # both top creases

    def test_reversed_duplicate_rim_drawn_once(self):
        room = box(0, 0, 0, 1024, 512, 1024, open_faces=('+x',))
        room2 = box(1024, 0, 0, 1024, 512, 1024, open_faces=('-x',))
        door = [(1024, 0, 0), (1024, 512, 0), (1024, 512, 1024), (1024, 0, 1024)]
        src = mxv([[room], [room2]], portals=[[door], [list(reversed(door))]], dests=[[1], [0]])
        out, lvl, a = self.roundtrip(src)
        rims = [e for e in segs(lvl) if e[4] == A.KIND_RIM]
        self.assertEqual(len(rims), 4)
        self.assertEqual(len(a.links), 2)
        self.assertEqual(sorted(f & 1 for _, _, _, f in a.links), [0, 1])
        # the open edges of both rooms lie on the rim and are not drawn again
        for gm in lvl.groups:
            self.assertEqual(gm.stats['open_on_rim'], 4)

    def test_missing_visibility_section(self):
        room = box(0, 0, 0, 1024, 512, 1024, open_faces=('+x',))
        src = mxv([[room]])
        geo = A.read_mxv_geometry(src)
        self.assertFalse(geo.has_visibility)
        out, lvl, a = self.roundtrip(src)
        self.assertEqual(a.links, [])
        opens = [e for e in segs(lvl) if e[3] == A.LOD_FAR]
        self.assertGreaterEqual(len(opens), 4)     # the opening's outline

    def test_group_over_16bit_batch(self):
        # 70000 distinct vertices in one group: a strip of thin triangles
        n = 35000
        verts, tris = [], []
        for i in range(n):
            verts += [(float(i * 4), 0.0, 0.0), (float(i * 4), 0.0, 64.0)]
        for i in range(n - 1):
            a, b, c, d = 2 * i, 2 * i + 2, 2 * i + 3, 2 * i + 1
            tris += [(a, b, c), (a, c, d)]
        # meshes hold at most 65535 vertices: four meshes sharing seam vertices
        meshes = []
        step = 17500
        for m in range(0, n - 1, step):
            lo, hi = m, min(n, m + step + 1)
            mv = verts[2 * lo:2 * hi]
            mt = [(a - 2 * lo, b - 2 * lo, c - 2 * lo) for a, b, c in tris[2 * lo:2 * (hi - 1)]]
            meshes.append((mv, mt))
        src = mxv([meshes])
        out, lvl, a = self.roundtrip(src)
        self.assertGreater(len(a.batches), 1)
        self.assertEqual(sum(len(b.fills) for b in a.batches) // 3, len(tris))
        self.assertEqual(a.groups[0].num_parts, len(a.batches))
        for b in a.batches:
            self.assertLessEqual(len(b.verts), A.MAX_BATCH_VERTS)

    def test_truncated_inputs_rejected(self):
        src = self.doorway_level()
        out, _, _ = self.roundtrip(src)
        for cut in (1, 10, A.HEADER_SIZE, len(out) // 2, len(out) - 1):
            with self.assertRaises(A.AmapError):
                A.decode_amap(out[:cut], src)
        with self.assertRaises(A.AmapError):
            A.decode_amap(out, src + b'\0')        # different level file
        bad = bytearray(out)
        struct.pack_into('<I', bad, 8, len(out) + 4)
        with self.assertRaises(A.AmapError):
            A.decode_amap(bytes(bad), src)
        for cut in (6, 40, 200, len(src) // 2):
            with self.assertRaises(A.MxvError):
                A.read_mxv_geometry(src[:cut])

    def test_deterministic_and_positions(self):
        src = self.doorway_level()
        o1, _, a = self.roundtrip(src)
        o2, _, _ = self.roundtrip(src)
        self.assertEqual(o1, o2)
        # every source vertex is represented within half a quantisation step
        geo = A.read_mxv_geometry(src)
        dec = set()
        for b in a.batches:
            for v in b.verts:
                dec.add(A.amap_world(a, v))
        for grp in geo.groups:
            for m in grp.meshes:
                for p in m.verts:
                    best = min(max(abs(p[k] - d[k]) for k in range(3)) for d in dec)
                    self.assertLessEqual(best, a.scale * 0.5 + 1e-6)

    def test_size_bound(self):
        src = self.doorway_level()
        out, lvl, a = self.roundtrip(src)
        nv = sum(len(b.verts) for b in a.batches)
        ni = sum(len(b.fills) + len(b.edges) for b in a.batches)
        bound = (A.HEADER_SIZE + A.GROUP_SIZE * len(a.groups) + A.PART_SIZE * len(a.parts)
                 + A.LINK_SIZE * len(a.links) + A.BATCH_SIZE * len(a.batches)
                 + A.VERTEX_SIZE * nv + 2 * ni + 4 * A.SECTION_ALIGN * (len(a.batches) + 1))
        self.assertLessEqual(len(out), bound)

    def test_stage_failure_costs_only_that_level(self):
        """A level that cannot be built, whatever the error, is reported,
        loses a companion left from an earlier staging, and does not stop the
        other levels or the command."""
        import tempfile
        good = self.doorway_level()
        geo = A.read_mxv_geometry(good)
        nan_src = bytearray(good)
        # first vertex x of the first mesh: header, 1 texture name, group
        # count, mesh count, 3 x u16 mesh header
        off = 8 + 2 + len(b'tex.bmp\0') + 2 + 2 + 6
        self.assertEqual(struct.unpack_from('<f', good, off)[0], geo.groups[0].meshes[0].verts[0][0])
        struct.pack_into('<f', nan_src, off, float('nan'))
        with tempfile.TemporaryDirectory() as tmp:
            romfs = os.path.join(tmp, 'romfs')
            levels = os.path.join(romfs, 'data', 'levels')
            os.makedirs(levels)
            open(os.path.join(romfs, A.STAGING_MARKER), 'w').close()
            for name, src in (('alpha', good[:len(good) // 2]), ('bravo', good), ('charlie', bytes(nan_src))):
                os.makedirs(os.path.join(levels, name))
                with open(os.path.join(levels, name, name + '.mxv'), 'wb') as f:
                    f.write(src)
            # companions from an earlier staging of alpha and charlie
            for name in ('alpha', 'charlie'):
                with open(os.path.join(levels, name, name + '.amap'), 'wb') as f:
                    f.write(b'old')
            report = os.path.join(tmp, 'report.txt')
            msgs = []
            failed = A.stage(romfs, os.path.join(tmp, 'cache'), report, log=msgs.append)
            self.assertEqual(failed, 2)
            self.assertFalse(os.path.exists(os.path.join(levels, 'alpha', 'alpha.amap')))
            self.assertFalse(os.path.exists(os.path.join(levels, 'charlie', 'charlie.amap')))
            with open(os.path.join(levels, 'bravo', 'bravo.amap'), 'rb') as f:
                A.decode_amap(f.read(), good)
            text = open(report).read()
            self.assertRegex(text, r'alpha +FAILED MxvError')
            self.assertRegex(text, r'charlie +FAILED ValueError')
            self.assertRegex(text, r'bravo +\d+ bytes')
            # the command reports failures and still succeeds
            self.assertEqual(A.main(['stage', romfs, '--report', report]), 0)

    def test_stage_writes_only_into_a_physical_staging_tree(self):
        """stage refuses a tree without the staging marker and a data/levels
        reached through a symlink, and skips a symlinked level directory,
        writing nothing through any link."""
        import tempfile
        good = self.doorway_level()
        with tempfile.TemporaryDirectory() as tmp:
            shared = os.path.join(tmp, 'shared', 'data', 'levels')
            for name in ('alpha', 'bravo'):
                os.makedirs(os.path.join(shared, name))
                with open(os.path.join(shared, name, name + '.mxv'), 'wb') as f:
                    f.write(good)

            def listing():
                return sorted(os.path.join(dp, f) for dp, _, fs in os.walk(os.path.join(tmp, 'shared')) for f in fs)
            before = listing()
            msgs = []
            # a source tree like the repository's: romfs/data -> shared data
            src_romfs = os.path.join(tmp, 'src_romfs')
            os.makedirs(src_romfs)
            os.symlink(os.path.join(tmp, 'shared', 'data'), os.path.join(src_romfs, 'data'))
            with self.assertRaises(SystemExit):
                A.stage(src_romfs, log=msgs.append)
            # the same, even with a marker
            open(os.path.join(src_romfs, A.STAGING_MARKER), 'w').close()
            with self.assertRaises(SystemExit):
                A.stage(src_romfs, log=msgs.append)
            # a physical tree with no marker (the shared tree itself)
            with self.assertRaises(SystemExit):
                A.stage(os.path.join(tmp, 'shared'), log=msgs.append)
            # a staging tree with one physical level and one symlinked level
            romfs = os.path.join(tmp, 'romfs')
            levels = os.path.join(romfs, 'data', 'levels')
            os.makedirs(os.path.join(levels, 'alpha'))
            open(os.path.join(romfs, A.STAGING_MARKER), 'w').close()
            with open(os.path.join(levels, 'alpha', 'alpha.mxv'), 'wb') as f:
                f.write(good)
            os.symlink(os.path.join(shared, 'bravo'), os.path.join(levels, 'bravo'))
            report = os.path.join(tmp, 'report.txt')
            self.assertEqual(A.stage(romfs, None, report, log=msgs.append), 1)
            self.assertTrue(os.path.isfile(os.path.join(levels, 'alpha', 'alpha.amap')))
            self.assertRegex(open(report).read(), r'bravo +SKIPPED symlinked directory')
            self.assertEqual(listing(), before)

    def test_stage_never_writes_through_links_or_outside(self):
        """A planted <name>.amap.tmp symlink is replaced, not written
        through; --cache and --report must lie beside the staging tree."""
        import tempfile
        good = self.doorway_level()
        with tempfile.TemporaryDirectory() as tmp, tempfile.TemporaryDirectory() as other:
            romfs = os.path.join(tmp, 'romfs')
            levels = os.path.join(romfs, 'data', 'levels')
            os.makedirs(os.path.join(levels, 'alpha'))
            open(os.path.join(romfs, A.STAGING_MARKER), 'w').close()
            with open(os.path.join(levels, 'alpha', 'alpha.mxv'), 'wb') as f:
                f.write(good)
            victim = os.path.join(other, 'victim')
            with open(victim, 'wb') as f:
                f.write(b'keep')
            os.symlink(victim, os.path.join(levels, 'alpha', 'alpha.amap.tmp'))
            os.symlink(victim, os.path.join(tmp, 'report.txt.tmp'))
            msgs = []
            self.assertEqual(A.stage(romfs, os.path.join(tmp, 'cache'), os.path.join(tmp, 'report.txt'),
                                     log=msgs.append), 0)
            self.assertEqual(open(victim, 'rb').read(), b'keep')
            self.assertFalse(os.path.lexists(os.path.join(levels, 'alpha', 'alpha.amap.tmp')))
            with open(os.path.join(levels, 'alpha', 'alpha.amap'), 'rb') as f:
                A.decode_amap(f.read(), good)
            for cache, report in ((os.path.join(other, 'cache'), None),
                                  (None, os.path.join(other, 'report.txt')),
                                  (os.path.join(romfs, 'cache'), None),
                                  (None, os.path.join(romfs, 'data', 'report.txt')),
                                  (None, tmp)):
                with self.assertRaises(SystemExit):
                    A.stage(romfs, cache, report, log=msgs.append)
            self.assertEqual(sorted(os.listdir(other)), ['victim'])


def write_fixtures(out_dir):
    """Companions for the C++ reader test (tests/test_amap_format.cpp): for
    each fixture NAME, NAME.mxv, NAME.amap and NAME.txt with what the reader
    must find (counts, source identity, per-batch ranges, sample vertices in
    world units)."""
    t = AutomapTests()
    fixtures = {'doorway': t.doorway_level()}
    n = 35000
    verts, tris = [], []
    for i in range(n):
        verts += [(float(i * 4), 0.0, 0.0), (float(i * 4), 0.0, 64.0)]
    for i in range(n - 1):
        a, b, c, d = 2 * i, 2 * i + 2, 2 * i + 3, 2 * i + 1
        tris += [(a, b, c), (a, c, d)]
    meshes = []
    step = 17500
    for m in range(0, n - 1, step):
        lo, hi = m, min(n, m + step + 1)
        meshes.append((verts[2 * lo:2 * hi],
                       [(a - 2 * lo, b - 2 * lo, c - 2 * lo) for a, b, c in tris[2 * lo:2 * (hi - 1)]]))
    fixtures['big'] = mxv([meshes])
    os.makedirs(out_dir, exist_ok=True)
    for name, src in fixtures.items():
        out, _ = A.build_amap(src)
        a = A.decode_amap(out, src)
        with open(os.path.join(out_dir, name + '.mxv'), 'wb') as f:
            f.write(src)
        with open(os.path.join(out_dir, name + '.amap'), 'wb') as f:
            f.write(out)
        lines = ['source %d %u' % (len(src), A.fnv1a32(src)),
                 'counts %d %d %d %d' % (len(a.groups), len(a.batches), len(a.parts), len(a.links)),
                 'scale %.9g' % a.scale]
        for b in a.batches:
            lines.append('batch %d %d %d %d %d %d %d %d %d %d' % (
                len(b.verts), len(b.fills), len(b.edges), b.major[0], b.major[1], b.major[2],
                b.minor_first, b.minor[0], b.minor[1], b.minor[2]))
        for bi, b in enumerate(a.batches):
            for vi in (0, len(b.verts) // 2, len(b.verts) - 1):
                w = A.amap_world(a, b.verts[vi])
                lines.append('vertex %d %d %.6f %.6f %.6f %d' % (bi, vi, w[0], w[1], w[2], b.verts[vi][3]))
        with open(os.path.join(out_dir, name + '.txt'), 'w') as f:
            f.write('\n'.join(lines) + '\n')
    print('fixtures written to %s' % out_dir)


if __name__ == '__main__':
    if len(sys.argv) == 3 and sys.argv[1] == '--write-fixtures':
        write_fixtures(sys.argv[2])
    else:
        unittest.main(verbosity=1)
