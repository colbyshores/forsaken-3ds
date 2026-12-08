#!/usr/bin/env python3
"""
automap_gen.py - build the lower-screen automap companion (.amap) of a level.

The 3DS draws a live 3D map of the level on the bottom screen. Everything
that needs geometry processing happens here, at romfs-staging time, so the
ARM11 only loads a ready-to-draw file.

  1. Read the level mesh from the final staged `<short>.mxv`, the file
     mload.cpp reads (PreMload / Mload, MloadGroupMeshes, MloadPortals,
     MloadVisibilityTrees): per visibility group, every mesh's vertex
     positions (OLDLVERTEX x y z, untransformed) and its indexed triangles
     (mesh-local indices, as the engine uses them), and, when the visibility
     section is present, each group's portal polygons and destination group
     (the portal's root `visible.group`). A geometry-only file (visibility
     flag 0) is valid. Every count is checked against the engine's limits and
     against the bytes left before it is used.
  2. Per group: weld coincident vertices across mesh / texture / UV seams
     (exact key first, then WELD_EPS on a grid; in the shipped levels seams
     are exact or float noise below 0.01, distinct vertices of one group are
     further apart than 0.01 except one pair, see `stats`), drop degenerate
     and duplicate triangles (a wall drawn from both sides is one surface),
     split T-junctions on open edges, and classify every edge from the faces
     on it, with normals derived from positions (file normals are ignored):
       flat   fold below SOFT_DEG                  dropped (quad diagonals,
                                                     texture subdivisions)
       soft   SOFT_DEG..CREASE_DEG fold            minor contour (curved walls)
       crease >= CREASE_DEG                        major outline
       open   one face                             major outline
       fold / non-manifold                         major outline
     Each portal polygon is snapped onto the group's vertices (RIM_SNAP) and
     drawn as a major outline (the doorframe), once for the two groups it
     joins; open geometry edges lying on a rim of their group are dropped, so
     a doorway is drawn once.
  3. Consecutive collinear kept edges of one class are merged into one
     segment. Each segment gets the coarsest detail level that still shows
     it: FAR, MEDIUM or CLOSE (a segment kept at FAR is also drawn at MEDIUM
     and CLOSE). Portal rims are always FAR, so doorways and connectivity
     are drawn at every level; every other segment, open edges included,
     gets the level its length earns, and minor contours are never FAR. The
     fill triangles (every real surface) are drawn at every level, so a
     corridor keeps its width and height in the overview where its short
     outlines drop out. In the orthographic map every group's projected
     size changes together with the zoom, so detail by projected size is
     detail by segment length against the zoom's units per pixel: the
     header carries the zoom thresholds (units per pixel) at which the
     runtime moves between levels, and a segment is kept at a level when it
     is at least MIN_EDGE_PX pixels long at the geometric middle of the zoom
     band that level is drawn over (lod_keep_lengths).
  4. Colour: each group gets a height-palette coordinate from its centre
     height against the level's height range (widened to MIN_HEIGHT_RANGE
     so flat levels land mid-palette); the runtime maps it to red / amber /
     green.
  5. Quantise positions to one level-wide power-of-two grid (a coordinate
     two groups share quantises identically) and write the companion.

.amap layout, version 1. Little-endian, offsets from the start of the file,
sections 16-byte aligned. Reader / validator:
forsaken_3ds/src/automap/amap_format.h (AMAP_* constants match these).

  header (64 bytes)
     0  char[4] "AMAP"
     4  u16 version                     AMAP_VERSION
     6  u16 header_size                 64
     8  u32 file_length                 the whole file
    12  u32 source_length               bytes of the .mxv it was built from
    16  u32 source_digest               FNV-1a 32 of those bytes
    20  f32 origin[3]                   world = origin + q * scale
    32  f32 scale                       world units per step (a power of two)
    36  u16 num_groups                  = the level's group count
    38  u16 num_batches
    40  u16 num_parts
    42  u16 num_links
    44  u32 groups_offset               GROUP[num_groups]
    48  u32 parts_offset                PART[num_parts]
    52  u32 links_offset                LINK[num_links]
    56  u32 batches_offset              BATCH[num_batches]
    60  u16 lod_upp_medium              zoom (world units per pixel, x16)
    62  u16 lod_upp_far                 at or above which MEDIUM / FAR is
                                        drawn (below MEDIUM: CLOSE)
  GROUP (24 bytes)
     0  i16 min[3], i16 max[3]          quantised bounds (fills, edges, rims)
    12  u16 first_part, u16 num_parts
    16  u16 first_link, u16 num_links
    20  u8  colour (height palette 0..255), u8 flags (bit 0: has geometry)
    22  u16 reserved (0)
  PART (16 bytes): one group's fill triangles inside one batch
     0  u16 batch, u16 group
     4  u32 fill_first                  first index (in u16 units) in the
                                        batch's fill list
     8  u32 fill_count                  index count (a multiple of 3)
    12  u32 reserved (0)
  LINK (8 bytes): one portal of a group
     0  u16 group, u16 portal, u16 dest_group, u16 flags (bit 0: this
        group draws the rim)
  BATCH (64 bytes): one range of at most 65536 vertices
     0  u32 vertex_offset (bytes), u32 vertex_count
     8  u32 fill_offset (bytes), u32 fill_count (indices)
    16  u32 edge_offset (bytes)
    20  u32 major_count[3]              major-edge indices drawn at FAR,
                                        MEDIUM, CLOSE (prefixes of the block)
    32  u32 minor_first                 first index of the minor block
    36  u32 minor_count[3]              the same for minor edges
    48  u32 edge_count                  all edge indices of the batch
    52  u32 reserved[3] (0)
  VERTEX (8 bytes): i16 x, y, z, u16 colour (low byte; high byte 0)
  indices: u16. Fills are triangle lists; edges are index pairs.

Usage:
  automap_gen.py build IN.mxv OUT.amap        one level
  automap_gen.py stage ROMFS_DIR [--cache DIR] [--report FILE]
                                              every staged level (Makefile.3ds)
  automap_gen.py render IN.mxv|IN.amap OUT.png [--lod L] [--zoom U] ...
                                              offline preview
  automap_gen.py stats IN.mxv...              per-level counts
"""

import argparse
import hashlib
import math
import os
import struct
import sys

GENERATOR_VERSION = 1           # bump whenever the output for an input changes
AMAP_VERSION = 1
AMAP_MAGIC = b'AMAP'
HEADER_SIZE = 64
GROUP_SIZE = 24
PART_SIZE = 16
LINK_SIZE = 8
BATCH_SIZE = 64
VERTEX_SIZE = 8
SECTION_ALIGN = 16
MAX_BATCH_VERTS = 65536

# ---- .mxv on-disk constants (mload.cpp / mload.h / constants.h) -------------
MXV_MAGIC = b'PRJX'
MXV_VERSION = 3
MAXGROUPS = 128
MAXMESHESPERGROUP = 16
MAXPORTALSPERGROUP = 64
MAXVERTSPERPORTAL = 32
MAXPOLYSPERPORTAL = 32
OLDLVERTEX_SIZE = 32            # x y z, reserved, colour, specular, tu tv
MFACE_SIZE = 20                 # v1 v2 v3, pad, nx ny nz
MCFACE_SIZE = 52
VERT_SIZE = 12
VISTREE_MAX_DEPTH = 64

# ---- geometry parameters ----------------------------------------------------
WELD_EPS = 0.05                 # world units (seams are exact or < 0.01)
RIM_SNAP = 2.0                  # portal vertex onto a group vertex (99.6% of
                                # portal vertices are within 2 units of one)
ONLINE_EPS = 0.25               # vertex on a segment (T-junction split)
RIM_ON_EPS = 2.0                # open edge lying on a portal rim
SOFT_DEG = 5.0                  # folds below this are flat (dropped)
CREASE_DEG = 25.0
FOLD_DEG = 179.0
COLLINEAR_DEG = 1.0
MIN_EDGE_PX = 6.0
MIN_HEIGHT_RANGE = 2048.0
QUANT_LIMIT = 32000
LOD_FAR, LOD_MEDIUM, LOD_CLOSE = 0, 1, 2
LOD_NAMES = ('far', 'medium', 'close')
LOD_UPP_MEDIUM = 4.0            # units per pixel at which MEDIUM starts
LOD_UPP_FAR_MIN = 12.0          # FAR starts at max(this, fit zoom / 4)
MAP_W, MAP_H = 320, 168         # the runtime map rectangle (logical pixels)

CLASS_MAJOR, CLASS_MINOR = 0, 1
KIND_FLAT, KIND_SOFT, KIND_CREASE, KIND_OPEN, KIND_NONMANIFOLD, KIND_FOLD, KIND_RIM = range(7)
KIND_NAMES = ('flat', 'soft', 'crease', 'open', 'nonmanifold', 'fold', 'rim')


class MxvError(ValueError):
    pass


class AmapError(ValueError):
    pass


# =============================================================================
# Bounded .mxv reader
# =============================================================================

class Stream:
    """Little-endian cursor that refuses to read past the end."""

    def __init__(self, data, off=0):
        self.d = data
        self.o = off

    def need(self, n, what):
        if n < 0 or self.o + n > len(self.d):
            raise MxvError('truncated reading %s at 0x%x (+%d of %d)' %
                           (what, self.o, n, len(self.d)))

    def u16(self, what='u16'):
        self.need(2, what)
        v = struct.unpack_from('<H', self.d, self.o)[0]
        self.o += 2
        return v

    def peek_u16(self, what='u16'):
        self.need(2, what)
        return struct.unpack_from('<H', self.d, self.o)[0]

    def u32(self, what='u32'):
        self.need(4, what)
        v = struct.unpack_from('<I', self.d, self.o)[0]
        self.o += 4
        return v

    def f32x3(self, what='vec'):
        self.need(12, what)
        v = struct.unpack_from('<fff', self.d, self.o)
        self.o += 12
        return v

    def cstr(self, what='string'):
        end = self.d.find(b'\0', self.o)
        if end < 0:
            raise MxvError('unterminated %s at 0x%x' % (what, self.o))
        s = self.d[self.o:end]
        self.o = end + 1
        return s

    def skip(self, n, what='skip'):
        self.need(n, what)
        self.o += n


class Mesh:
    def __init__(self, mesh_type, verts, tris):
        self.mesh_type = mesh_type
        self.verts = verts          # [(x, y, z)]
        self.tris = tris            # [(a, b, c)] mesh-local indices


class Portal:
    def __init__(self, verts, dest):
        self.verts = verts          # [(x, y, z)]
        self.dest = dest            # destination group (root visible.group)


class Group:
    def __init__(self):
        self.meshes = []
        self.name = b''
        self.center = None
        self.half_size = None
        self.portals = []


class MxvGeometry:
    def __init__(self):
        self.texture_names = []
        self.groups = []
        self.has_visibility = False
        self.geometry_end = 0       # offset of the visibility flag


def read_mxv_geometry(data):
    """Parse the parts of a .mxv the map needs, with the engine's limits."""
    s = Stream(data)
    s.need(8, 'header')
    if data[0:4] != MXV_MAGIC:
        raise MxvError('not a PRJX file')
    s.o = 4
    version = s.u32('version')
    if version != MXV_VERSION:
        raise MxvError('unsupported mxv version %d' % version)
    geo = MxvGeometry()
    num_tex = s.u16('texture count')
    for _ in range(num_tex):
        geo.texture_names.append(s.cstr('texture name'))
    num_groups = s.u16('group count')
    if num_groups > MAXGROUPS:
        raise MxvError('num_groups %d > MAXGROUPS' % num_groups)
    for g in range(num_groups):
        grp = Group()
        num_meshes = s.u16('mesh count')
        if num_meshes > MAXMESHESPERGROUP:
            raise MxvError('group %d: num_meshes %d > %d' % (g, num_meshes, MAXMESHESPERGROUP))
        for m in range(num_meshes):
            s.skip(2, 'execute size')
            mesh_type = s.u16('mesh type')
            nv = s.u16('vertex count')
            s.need(nv * OLDLVERTEX_SIZE, 'vertices')
            verts = [struct.unpack_from('<fff', data, s.o + i * OLDLVERTEX_SIZE) for i in range(nv)]
            s.o += nv * OLDLVERTEX_SIZE
            ntg = s.u16('texture group count')
            tris = []
            for _ in range(ntg):
                s.skip(8, 'texture group header')
                nt = s.u16('triangle count')
                s.need(nt * MFACE_SIZE, 'triangles')
                for i in range(nt):
                    a, b, c = struct.unpack_from('<HHH', data, s.o + i * MFACE_SIZE)
                    if a >= nv or b >= nv or c >= nv:
                        raise MxvError('group %d mesh %d: index out of range' % (g, m))
                    tris.append((a, b, c))
                s.o += nt * MFACE_SIZE
            grp.meshes.append(Mesh(mesh_type, verts, tris))
        geo.groups.append(grp)

    geo.geometry_end = s.o
    flag = s.peek_u16('visibility flag')
    if flag == 0:
        return geo                  # geometry-only file
    if flag != 2:
        raise MxvError('visibility flag %d (expected 0 or 2)' % flag)
    s.u16()
    geo.has_visibility = True
    for g, grp in enumerate(geo.groups):
        grp.name = s.cstr('group name')
        grp.center = s.f32x3('group centre')
        grp.half_size = s.f32x3('group half size')
        np_ = s.u16('portal count')
        if np_ > MAXPORTALSPERGROUP:
            raise MxvError('group %d: %d portals > %d' % (g, np_, MAXPORTALSPERGROUP))
        for p in range(np_):
            nv = s.u16('portal vertex count')
            if nv > MAXVERTSPERPORTAL:
                raise MxvError('group %d portal %d: %d verts' % (g, p, nv))
            s.need(nv * VERT_SIZE, 'portal vertices')
            pv = [struct.unpack_from('<fff', data, s.o + i * VERT_SIZE) for i in range(nv)]
            s.o += nv * VERT_SIZE
            npoly = s.u16('portal poly count')
            if npoly > MAXPOLYSPERPORTAL:
                raise MxvError('group %d portal %d: %d polys' % (g, p, npoly))
            s.skip(npoly * MCFACE_SIZE, 'portal polys')
            grp.portals.append(Portal(pv, None))

    def skip_vistree(depth):
        if depth > VISTREE_MAX_DEPTH:
            raise MxvError('visibility tree deeper than %d' % VISTREE_MAX_DEPTH)
        portal = s.u16('vistree portal')
        group = s.u16('vistree group')
        if portal >= MAXPORTALSPERGROUP or group >= num_groups:
            raise MxvError('vistree node out of range')
        n = s.u16('vistree count')
        for _ in range(n):
            skip_vistree(depth + 1)

    for g, grp in enumerate(geo.groups):
        for p, portal in enumerate(grp.portals):
            dest = s.u16('portal destination')
            if dest >= num_groups:
                raise MxvError('group %d portal %d: destination %d >= %d' % (g, p, dest, num_groups))
            portal.dest = dest
            n = s.u16('portal visible count')
            for _ in range(n):
                skip_vistree(1)
    return geo


def fnv1a32(data):
    h = 0x811C9DC5
    for b in data:
        h = ((h ^ b) * 0x01000193) & 0xFFFFFFFF
    return h


# =============================================================================
# Vector helpers (tuples, double precision)
# =============================================================================

def vsub(a, b):
    return (a[0] - b[0], a[1] - b[1], a[2] - b[2])


def vdot(a, b):
    return a[0] * b[0] + a[1] * b[1] + a[2] * b[2]


def vcross(a, b):
    return (a[1] * b[2] - a[2] * b[1], a[2] * b[0] - a[0] * b[2], a[0] * b[1] - a[1] * b[0])


def vlen(a):
    return math.sqrt(vdot(a, a))


def vnorm(a):
    n = vlen(a)
    if n == 0.0:
        return (0.0, 0.0, 0.0)
    return (a[0] / n, a[1] / n, a[2] / n)


def point_segment_param(p, a, b):
    """(t, distance) of p's projection onto segment a-b."""
    ab = vsub(b, a)
    l2 = vdot(ab, ab)
    if l2 == 0.0:
        return 0.0, vlen(vsub(p, a))
    t = vdot(vsub(p, a), ab) / l2
    q = (a[0] + ab[0] * t, a[1] + ab[1] * t, a[2] + ab[2] * t)
    return t, vlen(vsub(p, q))


def crease_degrees(pa, pb, oa, ob):
    """How far two faces (a, b, oa) and (a, b, ob) on edge a-b fold away from
    one flat plane: 0 = flat and unfolded, 90 = a right-angle corner, 180 =
    folded back onto each other (both sides of a thin plate). Measured
    between the in-plane directions from the edge to the opposite vertices,
    so the faces' winding does not matter."""
    e = vsub(pb, pa)
    el = vdot(e, e)
    if el == 0.0:
        return 0.0

    def perp(o):
        w = vsub(o, pa)
        t = vdot(w, e) / el
        return vnorm((w[0] - e[0] * t, w[1] - e[1] * t, w[2] - e[2] * t))
    c = max(-1.0, min(1.0, vdot(perp(oa), perp(ob))))
    return 180.0 - math.degrees(math.acos(c))


# =============================================================================
# Welding and spatial queries
# =============================================================================

class Welder:
    """Deterministic weld: exact coordinates first, then the nearest earlier
    vertex within eps (ties to the lower id), found through a grid."""

    def __init__(self, eps):
        self.eps = eps
        self.exact = {}
        self.grid = {}
        self.pos = []
        self.exact_hits = 0
        self.tol_hits = 0

    def _cell(self, p):
        e = self.eps
        return (math.floor(p[0] / e), math.floor(p[1] / e), math.floor(p[2] / e))

    def find(self, p, eps):
        """Nearest existing vertex within eps (grid search radius eps)."""
        r = max(1, int(math.ceil(eps / self.eps)))
        c = self._cell(p)
        best = bestd = None
        for dx in range(-r, r + 1):
            for dy in range(-r, r + 1):
                for dz in range(-r, r + 1):
                    for j in self.grid.get((c[0] + dx, c[1] + dy, c[2] + dz), ()):
                        d = vlen(vsub(self.pos[j], p))
                        if d <= eps and (bestd is None or d < bestd or (d == bestd and j < best)):
                            best, bestd = j, d
        return best

    def insert(self, p):
        i = len(self.pos)
        self.pos.append(p)
        self.exact[p] = i
        self.grid.setdefault(self._cell(p), []).append(i)
        return i

    def add(self, p):
        p = (p[0], p[1], p[2])
        i = self.exact.get(p)
        if i is not None:
            self.exact_hits += 1
            return i
        j = self.find(p, self.eps)
        if j is not None:
            self.tol_hits += 1
            self.exact[p] = j
            return j
        return self.insert(p)


class SegmentGrid:
    """Coarse grid over positions for "which vertices lie on this segment"."""

    CELL = 64.0

    def __init__(self, pos):
        self.pos = pos
        self.cells = {}
        for i, p in enumerate(pos):
            self.cells.setdefault(self.cell(p), []).append(i)

    def cell(self, p):
        c = self.CELL
        return (math.floor(p[0] / c), math.floor(p[1] / c), math.floor(p[2] / c))

    def nearest(self, p, radius):
        """Nearest vertex within radius (<= CELL), ties to the lower id."""
        c = self.cell(p)
        best = bestd = None
        for dx in (-1, 0, 1):
            for dy in (-1, 0, 1):
                for dz in (-1, 0, 1):
                    for j in self.cells.get((c[0] + dx, c[1] + dy, c[2] + dz), ()):
                        d = vlen(vsub(self.pos[j], p))
                        if d <= radius and (bestd is None or d < bestd or (d == bestd and j < best)):
                            best, bestd = j, d
        return best

    def on_segment(self, a, b, eps):
        """Vertex ids strictly inside segment a-b (within eps), by position."""
        pa, pb = self.pos[a], self.pos[b]
        length = vlen(vsub(pb, pa))
        if length == 0.0:
            return []
        c0 = self.cell(tuple(min(pa[k], pb[k]) - eps for k in range(3)))
        c1 = self.cell(tuple(max(pa[k], pb[k]) + eps for k in range(3)))
        ncells = (c1[0] - c0[0] + 1) * (c1[1] - c0[1] + 1) * (c1[2] - c0[2] + 1)
        if ncells > 4096:
            candidates = range(len(self.pos))
        else:
            candidates = []
            for cx in range(c0[0], c1[0] + 1):
                for cy in range(c0[1], c1[1] + 1):
                    for cz in range(c0[2], c1[2] + 1):
                        candidates.extend(self.cells.get((cx, cy, cz), ()))
        found = []
        for v in candidates:
            if v == a or v == b:
                continue
            t, d = point_segment_param(self.pos[v], pa, pb)
            if d <= eps and t * length > eps and (1.0 - t) * length > eps:
                found.append((t, v))
        found.sort()
        return [v for _, v in found]


# =============================================================================
# Per-group processing
# =============================================================================

class GroupModel:
    def __init__(self, index):
        self.index = index
        self.pos = []               # welded positions
        self.tris = []              # fill triangles into pos
        self.kinds = {}             # (a, b) -> (kind, degrees)
        self.portals = []           # (portal index, dest, [vertex ids])
        self.rims = []              # rim edges this group draws
        self.segments = []          # (a, b, class, lod, kind)
        self.stats = {}


def weld_group(index, grp):
    gm = GroupModel(index)
    welder = Welder(WELD_EPS)
    raw = []
    for mesh in grp.meshes:
        ids = [welder.add(p) for p in mesh.verts]
        for a, b, c in mesh.tris:
            raw.append((ids[a], ids[b], ids[c]))
    pos = welder.pos
    seen = set()
    degenerate = duplicate = 0
    for a, b, c in raw:
        if a == b or b == c or a == c:
            degenerate += 1
            continue
        if vlen(vcross(vsub(pos[b], pos[a]), vsub(pos[c], pos[a]))) < 1e-6:
            degenerate += 1
            continue
        key = tuple(sorted((a, b, c)))
        if key in seen:
            duplicate += 1
            continue
        seen.add(key)
        gm.tris.append((a, b, c))
    gm.welder = welder
    gm.stats = {
        'raw_verts': sum(len(m.verts) for m in grp.meshes),
        'welded_verts': len(pos),
        'tol_welds': welder.tol_hits,
        'raw_tris': len(raw),
        'tris': len(gm.tris),
        'degenerate': degenerate,
        'duplicate': duplicate,
    }
    return gm


def classify_edges(gm):
    pos = gm.welder.pos
    adj = {}
    for fi, (a, b, c) in enumerate(gm.tris):
        for u, v, o in ((a, b, c), (b, c, a), (c, a, b)):
            k = (u, v) if u < v else (v, u)
            adj.setdefault(k, []).append((fi, o))
    # T-junctions: an open edge with other vertices lying on it is split at
    # them, so a subdivided neighbour on the far side pairs up with it.
    sg = SegmentGrid(pos)
    tsplit = 0
    for k in sorted(k for k, f in adj.items() if len(f) == 1):
        inner = sg.on_segment(k[0], k[1], ONLINE_EPS)
        if not inner:
            continue
        tsplit += 1
        fi, o = adj.pop(k)[0]
        chain = [k[0]] + inner + [k[1]]
        for u, v in zip(chain, chain[1:]):
            kk = (u, v) if u < v else (v, u)
            adj.setdefault(kk, []).append((fi, o))
    for k in sorted(adj):
        faces = adj[k]
        if len(faces) == 1:
            gm.kinds[k] = (KIND_OPEN, 180.0)
        elif len(faces) > 2:
            gm.kinds[k] = (KIND_NONMANIFOLD, 180.0)
        else:
            deg = crease_degrees(pos[k[0]], pos[k[1]], pos[faces[0][1]], pos[faces[1][1]])
            if deg >= FOLD_DEG:
                gm.kinds[k] = (KIND_FOLD, deg)
            elif deg >= CREASE_DEG:
                gm.kinds[k] = (KIND_CREASE, deg)
            elif deg >= SOFT_DEG:
                gm.kinds[k] = (KIND_SOFT, deg)
            else:
                gm.kinds[k] = (KIND_FLAT, deg)
    gm.stats['tjunction_splits'] = tsplit


def add_portals(gm, grp):
    """Snap each portal polygon onto the group's vertices (new vertices where
    none is within RIM_SNAP) and record the rim loop."""
    w = gm.welder
    near = SegmentGrid(list(w.pos))   # coarse grid over the surface vertices
    for pi, portal in enumerate(grp.portals):
        ids = []
        for p in portal.verts:
            p = (p[0], p[1], p[2])
            j = w.exact.get(p)
            if j is None:
                j = near.nearest(p, RIM_SNAP)
            if j is None:
                j = w.insert(p)
            if not ids or ids[-1] != j:
                ids.append(j)
        if len(ids) > 1 and ids[0] == ids[-1]:
            ids.pop()
        gm.portals.append((pi, portal.dest, ids))


def rim_key(pa, pb):
    ka = (round(pa[0] * 4), round(pa[1] * 4), round(pa[2] * 4))
    kb = (round(pb[0] * 4), round(pb[1] * 4), round(pb[2] * 4))
    return (ka, kb) if ka < kb else (kb, ka)


def merge_collinear(pos, edges):
    """Merge runs of edges (a, b) that continue in a straight line through a
    shared vertex. Returns [(start, end, length)] in a deterministic order."""
    at = {}
    for i, (a, b) in enumerate(edges):
        at.setdefault(a, []).append(i)
        at.setdefault(b, []).append(i)
    cos_lim = math.cos(math.radians(COLLINEAR_DEG))
    used = [False] * len(edges)

    def other(i, v):
        a, b = edges[i]
        return b if a == v else a

    def extend(prev, v):
        """Walk on from vertex v arriving from prev; return the far end."""
        while True:
            d0 = vnorm(vsub(pos[v], pos[prev]))
            best = None
            bestc = cos_lim
            for j in at[v]:
                if used[j]:
                    continue
                w = other(j, v)
                c = vdot(d0, vnorm(vsub(pos[w], pos[v])))
                if c >= bestc and (best is None or c > bestc):
                    best, bestc = j, c
            if best is None:
                return v
            used[best] = True
            prev, v = v, other(best, v)

    out = []
    for i in range(len(edges)):
        if used[i]:
            continue
        used[i] = True
        a, b = edges[i]
        end = extend(a, b)
        start = extend(b, a)
        out.append((start, end, vlen(vsub(pos[end], pos[start]))))
    return out


def lod_keep_lengths(lod_upp, fit_upp):
    """Shortest segment kept at FAR and at MEDIUM: MIN_EDGE_PX pixels at the
    geometric middle of the zoom band each level is drawn over (FAR from
    lod_upp[FAR] out to the whole-level fit, MEDIUM from lod_upp[MEDIUM] to
    lod_upp[FAR])."""
    far_hi = max(fit_upp, lod_upp[LOD_FAR])
    return (MIN_EDGE_PX * math.sqrt(lod_upp[LOD_FAR] * far_hi),
            MIN_EDGE_PX * math.sqrt(lod_upp[LOD_MEDIUM] * lod_upp[LOD_FAR]))


def lod_for_length(length, keep):
    """Coarsest level that keeps a segment this long."""
    if length >= keep[LOD_FAR]:
        return LOD_FAR
    if length >= keep[LOD_MEDIUM]:
        return LOD_MEDIUM
    return LOD_CLOSE


def select_segments(gm, keep):
    pos = gm.welder.pos
    rim_segs = []
    for _, _, ids in gm.portals:
        n = len(ids)
        for i in range(n):
            if ids[i] != ids[(i + 1) % n]:
                rim_segs.append((pos[ids[i]], pos[ids[(i + 1) % n]]))

    def on_rim(a, b):
        pa, pb = pos[a], pos[b]
        for ra, rb in rim_segs:
            ta, da = point_segment_param(pa, ra, rb)
            if da > RIM_ON_EPS:
                continue
            tb, db = point_segment_param(pb, ra, rb)
            if db <= RIM_ON_EPS and -0.01 <= ta <= 1.01 and -0.01 <= tb <= 1.01:
                return True
        return False

    major, minor = [], []
    dropped_on_rim = 0
    for k in sorted(gm.kinds):
        kind = gm.kinds[k][0]
        if kind == KIND_FLAT:
            continue
        if kind == KIND_SOFT:
            minor.append(k)
        elif kind == KIND_OPEN and on_rim(k[0], k[1]):
            dropped_on_rim += 1
        else:
            major.append(k)
    segs = []
    for a, b in gm.rims:
        segs.append((a, b, CLASS_MAJOR, LOD_FAR, KIND_RIM))
    for a, b, length in merge_collinear(pos, major):
        segs.append((a, b, CLASS_MAJOR, lod_for_length(length, keep), KIND_CREASE))
    for a, b, length in merge_collinear(pos, minor):
        segs.append((a, b, CLASS_MINOR, max(LOD_MEDIUM, lod_for_length(length, keep)), KIND_SOFT))
    gm.segments = segs
    gm.stats['open_on_rim'] = dropped_on_rim
    gm.stats['major_edges'] = len(major)
    gm.stats['minor_edges'] = len(minor)


class LevelModel:
    def __init__(self):
        self.groups = []
        self.links = []             # (group, portal, dest, drawn_here)
        self.lod_upp = (0.0, 0.0, 0.0)
        self.has_visibility = False
        self.warnings = []


def build_level(geo):
    lvl = LevelModel()
    lvl.has_visibility = geo.has_visibility
    groups = [weld_group(g, grp) for g, grp in enumerate(geo.groups)]
    for gm, grp in zip(groups, geo.groups):
        classify_edges(gm)
        add_portals(gm, grp)
    # rims: one owner per coincident rim edge
    owner = {}
    for gm in groups:
        for pi, dest, ids in gm.portals:
            n = len(ids)
            drawn = False
            for i in range(n):
                a, b = ids[i], ids[(i + 1) % n]
                if a == b:
                    continue
                key = rim_key(gm.welder.pos[a], gm.welder.pos[b])
                if key in owner:
                    continue
                owner[key] = gm.index
                gm.rims.append((a, b) if a < b else (b, a))
                drawn = True
            lvl.links.append((gm.index, pi, dest, drawn))
    # zoom thresholds from the level's size
    lo, hi = level_bounds(groups)
    if lo is None:
        extent = 0.0
    else:
        extent = max(hi[0] - lo[0], hi[1] - lo[1], hi[2] - lo[2])
    fit_upp = extent / float(MAP_H)
    lvl.lod_upp = (max(LOD_UPP_FAR_MIN, fit_upp / 4.0), LOD_UPP_MEDIUM, 0.0)
    lvl.keep = lod_keep_lengths(lvl.lod_upp, fit_upp)
    for gm in groups:
        select_segments(gm, lvl.keep)
        if not gm.tris and gm.welder.pos:
            lvl.warnings.append('group %d has portals but no surfaces' % gm.index)
    lvl.groups = groups
    return lvl


def level_bounds(groups):
    lo = hi = None
    for gm in groups:
        for p in gm.welder.pos:
            if lo is None:
                lo, hi = list(p), list(p)
            else:
                for k in range(3):
                    lo[k] = min(lo[k], p[k])
                    hi[k] = max(hi[k], p[k])
    return lo, hi


# =============================================================================
# Encoding
# =============================================================================

def align(n, a=SECTION_ALIGN):
    return (n + a - 1) // a * a


class Batch:
    def __init__(self):
        self.verts = []             # (qx, qy, qz, colour)
        self.fills = []             # u16 indices
        self.major = [[], [], []]   # per LOD: [(a, b)]
        self.minor = [[], [], []]


def quantise_setup(lo, hi):
    if lo is None:
        return (0.0, 0.0, 0.0), 1.0
    origin = tuple(float(round((lo[k] + hi[k]) * 0.5)) for k in range(3))
    half = max(max(hi[k] - origin[k], origin[k] - lo[k]) for k in range(3))
    scale = 1.0 / 64.0
    while half / scale > QUANT_LIMIT:
        scale *= 2.0
    return origin, scale


def colour_for(cy, ylo, yhi):
    if yhi - ylo < MIN_HEIGHT_RANGE:
        mid = (yhi + ylo) * 0.5
        ylo, yhi = mid - MIN_HEIGHT_RANGE * 0.5, mid + MIN_HEIGHT_RANGE * 0.5
    t = (cy - ylo) / (yhi - ylo)
    return max(0, min(255, int(round(t * 255.0))))


def encode_level(lvl, source):
    groups = lvl.groups
    lo, hi = level_bounds(groups)
    origin, scale = quantise_setup(lo, hi)

    def q(p):
        return tuple(int(round((p[k] - origin[k]) / scale)) for k in range(3))

    # group order inside the batches: bottom to top (centre height), so the
    # default downward-looking view draws far layers first
    order = []
    for gm in groups:
        pos = gm.welder.pos
        if pos:
            cy = (min(p[1] for p in pos) + max(p[1] for p in pos)) * 0.5
        else:
            cy = 0.0
        order.append((cy, gm.index))
    order.sort()
    ylo = lo[1] if lo else 0.0
    yhi = hi[1] if hi else 0.0

    batches = [Batch()]
    parts = []                      # (batch, group, first, count)
    group_parts = {}
    group_colour = {}
    for cy, gi in order:
        gm = groups[gi]
        pos = gm.welder.pos
        colour = colour_for(cy, ylo, yhi)
        group_colour[gi] = colour
        group_parts[gi] = []
        if not pos:
            continue
        # vertices this group uses, in first-use order (triangles, then edges)
        used = []
        seen = set()
        for t in gm.tris:
            for v in t:
                if v not in seen:
                    seen.add(v)
                    used.append(v)
        for a, b, _, _, _ in gm.segments:
            for v in (a, b):
                if v not in seen:
                    seen.add(v)
                    used.append(v)
        # split into chunks of at most MAX_BATCH_VERTS (a group that does not
        # fit in one 16-bit index range is spread over several batches)
        tri_left = list(gm.tris)
        seg_left = list(gm.segments)
        first = True
        while first or tri_left or seg_left:
            first = False
            b = batches[-1]
            room = MAX_BATCH_VERTS - len(b.verts)
            if room < 3 or (len(used) <= MAX_BATCH_VERTS and len(used) > room):
                batches.append(Batch())
                b = batches[-1]
                room = MAX_BATCH_VERTS
            local = {}

            def idx(v):
                i = local.get(v)
                if i is None:
                    i = len(b.verts)
                    local[v] = i
                    qp = q(pos[v])
                    b.verts.append((qp[0], qp[1], qp[2], colour))
                return i
            fill_first = len(b.fills)
            taken = 0
            for t in tri_left:
                new = sum(1 for v in set(t) if v not in local)
                if len(local) + new > room:
                    break
                for v in t:
                    b.fills.append(idx(v))
                taken += 1
            tri_left = tri_left[taken:]
            if len(b.fills) > fill_first:
                parts.append((len(batches) - 1, gi, fill_first, len(b.fills) - fill_first))
                group_parts[gi].append(len(parts) - 1)
            keep = []
            for sg in seg_left:
                a, bb, cls, lod, _ = sg
                new = (a not in local) + (bb not in local)
                if len(local) + new > room:
                    keep.append(sg)
                    continue
                (b.major if cls == CLASS_MAJOR else b.minor)[lod].append((idx(a), idx(bb)))
            if tri_left and not taken and len(local) == 0:
                raise AmapError('cannot place a triangle in an empty batch')
            if seg_left and len(keep) == len(seg_left) and not taken and not local:
                raise AmapError('cannot place an edge in an empty batch')
            seg_left = keep
            if tri_left or seg_left:
                batches.append(Batch())

    batches = [b for b in batches if b.verts]
    # re-number batch ids in parts after dropping empties
    # (empty batches only ever occur at the end of the list)
    nb = len(batches)
    for p in parts:
        if p[0] >= nb:
            raise AmapError('part refers to an empty batch')

    # ---- group table
    group_recs = []
    links_by_group = {}
    for li, (g, pi, dest, drawn) in enumerate(lvl.links):
        links_by_group.setdefault(g, []).append(li)
    ordered_parts = []
    part_remap = {}
    for gi in range(len(groups)):
        for pidx in group_parts.get(gi, []):
            part_remap[pidx] = len(ordered_parts)
            ordered_parts.append(parts[pidx])
    for gm in groups:
        gi = gm.index
        pos = gm.welder.pos
        if pos:
            qs = [q(p) for p in pos]
            mn = tuple(min(v[k] for v in qs) for k in range(3))
            mx = tuple(max(v[k] for v in qs) for k in range(3))
        else:
            mn = mx = (0, 0, 0)
        gp = [part_remap[p] for p in group_parts.get(gi, [])]
        lk = links_by_group.get(gi, [])
        flags = 1 if gm.tris else 0
        group_recs.append(struct.pack('<3h3hHHHHBBH', *mn, *mx,
                                      gp[0] if gp else 0, len(gp),
                                      lk[0] if lk else 0, len(lk),
                                      group_colour.get(gi, 128), flags, 0))
    part_recs = [struct.pack('<HHIII', b, g, first, count, 0) for b, g, first, count in ordered_parts]
    link_recs = [struct.pack('<HHHH', g, pi, dest, 1 if drawn else 0) for g, pi, dest, drawn in lvl.links]

    # ---- layout
    off = HEADER_SIZE
    groups_off = off
    off = align(off + GROUP_SIZE * len(group_recs))
    parts_off = off
    off = align(off + PART_SIZE * len(part_recs))
    links_off = off
    off = align(off + LINK_SIZE * len(link_recs))
    batches_off = off
    off = align(off + BATCH_SIZE * len(batches))
    batch_recs = []
    payload = []
    for b in batches:
        vert_off = off
        vbytes = b''.join(struct.pack('<hhhH', *v) for v in b.verts)
        off = align(off + len(vbytes))
        fill_off = off
        fbytes = struct.pack('<%dH' % len(b.fills), *b.fills)
        off = align(off + len(fbytes))
        edge_off = off
        major_counts = []
        e = []
        for lod in range(3):
            for a, c in b.major[lod]:
                e += (a, c)
            major_counts.append(len(e))
        minor_first = len(e)
        minor_counts = []
        for lod in range(3):
            for a, c in b.minor[lod]:
                e += (a, c)
            minor_counts.append(len(e) - minor_first)
        # every LOD's major prefix: FAR edges come first, then MEDIUM, then
        # CLOSE, so the count at a LOD covers that LOD and all coarser ones
        ebytes = struct.pack('<%dH' % len(e), *e)
        off = align(off + len(ebytes))
        batch_recs.append(struct.pack('<IIIII3II3II3I', vert_off, len(b.verts), fill_off, len(b.fills),
                                      edge_off, *major_counts, minor_first, *minor_counts, len(e), 0, 0, 0))
        payload.append((vert_off, vbytes))
        payload.append((fill_off, fbytes))
        payload.append((edge_off, ebytes))
    file_len = off

    def upp16(v):
        return max(0, min(0xFFFF, int(round(v * 16.0))))
    header = struct.pack('<4sHHIII3ffHHHHIIIIHH', AMAP_MAGIC, AMAP_VERSION, HEADER_SIZE, file_len,
                         len(source), fnv1a32(source), origin[0], origin[1], origin[2], scale,
                         len(group_recs), len(batches), len(part_recs), len(link_recs),
                         groups_off, parts_off, links_off, batches_off,
                         upp16(lvl.lod_upp[LOD_MEDIUM]), upp16(lvl.lod_upp[LOD_FAR]))
    assert len(header) == HEADER_SIZE
    out = bytearray(file_len)
    out[0:HEADER_SIZE] = header
    out[groups_off:groups_off + GROUP_SIZE * len(group_recs)] = b''.join(group_recs)
    out[parts_off:parts_off + PART_SIZE * len(part_recs)] = b''.join(part_recs)
    out[links_off:links_off + LINK_SIZE * len(link_recs)] = b''.join(link_recs)
    out[batches_off:batches_off + BATCH_SIZE * len(batches)] = b''.join(batch_recs)
    for o, b in payload:
        out[o:o + len(b)] = b
    return bytes(out)


def cross_check(source, geo):
    """Compare this reader with the extraction pipeline's verified parser
    (mxv_visi_repair.parse_mxv) where both apply: the geometry ends at the
    same offset and every group has the same name, portals and portal
    destinations."""
    if not geo.has_visibility:
        return
    import mxv_visi_repair
    pr = mxv_visi_repair.parse_mxv(source)
    if pr['mxvflag_ofs'] != geo.geometry_end or pr['num_groups'] != len(geo.groups):
        raise MxvError('geometry section disagrees with mxv_visi_repair.parse_mxv')
    for g, grp in enumerate(geo.groups):
        if (pr['groups'][g]['name'] != grp.name or
                pr['portal_dest_group'][g] != [p.dest for p in grp.portals]):
            raise MxvError('group %d disagrees with mxv_visi_repair.parse_mxv' % g)


def build_amap(source, check=True):
    geo = read_mxv_geometry(source)
    if check:
        cross_check(source, geo)
    lvl = build_level(geo)
    return encode_level(lvl, source), lvl


# =============================================================================
# Decoding (the Python twin of amap_format.h; used by tests and the renderer)
# =============================================================================

class Amap:
    pass


def decode_amap(data, source=None):
    """Parse and fully validate a companion. Raises AmapError on anything the
    3DS reader would reject."""
    if len(data) < HEADER_SIZE:
        raise AmapError('shorter than the header')
    (magic, version, hsize, flen, slen, sdig, ox, oy, oz, scale, ng, nb, npart, nlink,
     goff, poff, loff, boff, upp_med, upp_far) = struct.unpack_from('<4sHHIII3ffHHHHIIIIHH', data, 0)
    if magic != AMAP_MAGIC:
        raise AmapError('bad magic')
    if version != AMAP_VERSION:
        raise AmapError('unsupported version %d' % version)
    if hsize != HEADER_SIZE:
        raise AmapError('bad header size')
    if flen != len(data):
        raise AmapError('file length %d != %d' % (flen, len(data)))
    if source is not None and (slen != len(source) or sdig != fnv1a32(source)):
        raise AmapError('built from a different level file')
    if not (scale > 0.0) or ng > MAXGROUPS:
        raise AmapError('bad scale or group count')

    def table(off, n, size, what):
        if off % 4 or off < HEADER_SIZE or off + n * size > flen:
            raise AmapError('%s table out of range' % what)
    table(goff, ng, GROUP_SIZE, 'group')
    table(poff, npart, PART_SIZE, 'part')
    table(loff, nlink, LINK_SIZE, 'link')
    table(boff, nb, BATCH_SIZE, 'batch')
    a = Amap()
    a.origin = (ox, oy, oz)
    a.scale = scale
    a.source_length = slen
    a.source_digest = sdig
    a.lod_upp = (upp_far / 16.0, upp_med / 16.0, 0.0)
    a.groups = []
    a.batches = []
    a.parts = []
    a.links = []
    for i in range(nb):
        r = struct.unpack_from('<IIIII3II3II3I', data, boff + i * BATCH_SIZE)
        vo, vc, fo, fc, eo = r[0:5]
        major = r[5:8]
        minor_first = r[8]
        minor = r[9:12]
        ec = r[12]
        if vc == 0 or vc > MAX_BATCH_VERTS or vo % 4 or fo % 2 or eo % 2:
            raise AmapError('batch %d: bad vertex range' % i)
        if vo + vc * VERTEX_SIZE > flen or fo + fc * 2 > flen or eo + ec * 2 > flen:
            raise AmapError('batch %d: data out of range' % i)
        if fc % 3 or ec % 2:
            raise AmapError('batch %d: partial primitive' % i)
        if not (major[0] <= major[1] <= major[2] <= minor_first <= ec):
            raise AmapError('batch %d: bad major prefixes' % i)
        if not (minor[0] <= minor[1] <= minor[2] and minor_first + minor[2] <= ec):
            raise AmapError('batch %d: bad minor prefixes' % i)
        if major[0] % 2 or major[1] % 2 or major[2] % 2 or minor_first % 2 or any(m % 2 for m in minor):
            raise AmapError('batch %d: odd edge count' % i)
        fills = struct.unpack_from('<%dH' % fc, data, fo) if fc else ()
        edges = struct.unpack_from('<%dH' % ec, data, eo) if ec else ()
        for v in fills:
            if v >= vc:
                raise AmapError('batch %d: fill index out of range' % i)
        for v in edges:
            if v >= vc:
                raise AmapError('batch %d: edge index out of range' % i)
        verts = [struct.unpack_from('<hhhH', data, vo + k * VERTEX_SIZE) for k in range(vc)]
        b = Amap()
        b.verts = verts
        b.fills = fills
        b.edges = edges
        b.major = major
        b.minor_first = minor_first
        b.minor = minor
        a.batches.append(b)
    for i in range(npart):
        bi, g, first, count, _ = struct.unpack_from('<HHIII', data, poff + i * PART_SIZE)
        if bi >= nb or g >= ng or count % 3 or first % 3 or first + count > len(a.batches[bi].fills):
            raise AmapError('part %d out of range' % i)
        a.parts.append((bi, g, first, count))
    for i in range(nlink):
        g, pi, dest, flags = struct.unpack_from('<HHHH', data, loff + i * LINK_SIZE)
        if g >= ng or dest >= ng or pi >= MAXPORTALSPERGROUP:
            raise AmapError('link %d out of range' % i)
        a.links.append((g, pi, dest, flags))
    for i in range(ng):
        r = struct.unpack_from('<3h3hHHHHBBH', data, goff + i * GROUP_SIZE)
        mn, mx = r[0:3], r[3:6]
        fp, npp, fl, nl, colour, flags = r[6:12]
        if fp + npp > npart or fl + nl > nlink:
            raise AmapError('group %d: part/link range out of range' % i)
        for k in range(3):
            if mn[k] > mx[k]:
                raise AmapError('group %d: inverted bounds' % i)
        g = Amap()
        g.min, g.max, g.first_part, g.num_parts = mn, mx, fp, npp
        g.first_link, g.num_links, g.colour, g.flags = fl, nl, colour, flags
        a.groups.append(g)
    return a


def amap_world(a, v):
    return (a.origin[0] + v[0] * a.scale, a.origin[1] + v[1] * a.scale, a.origin[2] + v[2] * a.scale)


# =============================================================================
# Offline preview renderer (mirrors the 3DS map pass)
# =============================================================================

PALETTE = ((0xE6, 0x6B, 0x32), (0xE6, 0xBC, 0x50), (0x59, 0xCB, 0x76))
FILL_ALPHA = 0.16
MAJOR_BRIGHT = 1.0
MINOR_BRIGHT = 0.45
EDGE_WIDTH = 1.25


def palette(t):
    t = t / 255.0
    if t < 0.5:
        a, b, u = PALETTE[0], PALETTE[1], t * 2.0
    else:
        a, b, u = PALETTE[1], PALETTE[2], t * 2.0 - 1.0
    return tuple(a[k] + (b[k] - a[k]) * u for k in range(3))


def view_basis(yaw_deg, pitch_deg):
    """Map camera basis in world space (Y up, left-handed like the engine):
    right, up, forward(into the screen). Pitch > 0 looks down."""
    y, p = math.radians(yaw_deg), math.radians(pitch_deg)
    f = (math.sin(y) * math.cos(p), -math.sin(p), math.cos(y) * math.cos(p))
    r = (math.cos(y), 0.0, -math.sin(y))
    u = vcross(f, r)
    return r, u, f


DEPTH_FADE = 2.0               # full brightness at the pivot's depth, fading
MIN_DEPTH_K = 0.2              # to this over DEPTH_FADE map half-heights


def depth_k(depth, upp):
    span = DEPTH_FADE * (MAP_H * 0.5) * upp
    return max(MIN_DEPTH_K, 1.0 - abs(depth) / span)


def render_preview(a, out_path, pivot, yaw=35.0, pitch=30.0, upp=10.0, lod=None,
                   title='', scale=3, marker=None):
    import numpy as np
    from PIL import Image, ImageDraw
    W, H = 320, 240
    top, bottom = 20, 188
    img = np.zeros((H, W, 3), dtype=np.float32)
    r, u, f = view_basis(yaw, pitch)
    cx, cy = W * 0.5, (top + bottom) * 0.5
    if lod is None:
        lod = LOD_FAR if upp >= a.lod_upp[0] else LOD_MEDIUM if upp >= a.lod_upp[1] else LOD_CLOSE

    def proj(wp):
        d = vsub(wp, pivot)
        return (cx + vdot(d, r) / upp, cy - vdot(d, u) / upp, vdot(d, f))

    def raster(tri, colour, alpha):
        (x0, y0, _), (x1, y1, _), (x2, y2, _) = tri
        minx = max(0, int(math.floor(min(x0, x1, x2))))
        maxx = min(W - 1, int(math.ceil(max(x0, x1, x2))))
        miny = max(top, int(math.floor(min(y0, y1, y2))))
        maxy = min(bottom - 1, int(math.ceil(max(y0, y1, y2))))
        if minx > maxx or miny > maxy:
            return
        area = (x1 - x0) * (y2 - y0) - (x2 - x0) * (y1 - y0)
        if area == 0:
            return
        ys, xs = np.mgrid[miny:maxy + 1, minx:maxx + 1]
        px, py = xs + 0.5, ys + 0.5
        w0 = (x1 - px) * (y2 - py) - (x2 - px) * (y1 - py)
        w1 = (x2 - px) * (y0 - py) - (x0 - px) * (y2 - py)
        w2 = (x0 - px) * (y1 - py) - (x1 - px) * (y0 - py)
        if area < 0:
            w0, w1, w2 = -w0, -w1, -w2
        m = (w0 >= 0) & (w1 >= 0) & (w2 >= 0)
        if not m.any():
            return
        reg = img[miny:maxy + 1, minx:maxx + 1]
        col = np.array(colour, dtype=np.float32)
        reg[m] = reg[m] * (1.0 - alpha) + col * alpha

    def ribbon(p, q, colour, alpha, width):
        dx, dy = q[0] - p[0], q[1] - p[1]
        ln = math.hypot(dx, dy)
        if ln < 1e-3:
            return
        nx, ny = -dy / ln * width * 0.5, dx / ln * width * 0.5
        a0 = (p[0] + nx, p[1] + ny, 0)
        a1 = (p[0] - nx, p[1] - ny, 0)
        b0 = (q[0] + nx, q[1] + ny, 0)
        b1 = (q[0] - nx, q[1] - ny, 0)
        raster((a0, a1, b0), colour, alpha)
        raster((a1, b1, b0), colour, alpha)

    for b in a.batches:
        sp = [proj(amap_world(a, v)) for v in b.verts]
        cols = [palette(v[3] & 0xFF) for v in b.verts]
        for i in range(0, len(b.fills), 3):
            i0, i1, i2 = b.fills[i], b.fills[i + 1], b.fills[i + 2]
            k = depth_k((sp[i0][2] + sp[i1][2] + sp[i2][2]) / 3.0, upp)
            raster((sp[i0], sp[i1], sp[i2]), cols[i0], FILL_ALPHA * k)
    for b in a.batches:
        sp = [proj(amap_world(a, v)) for v in b.verts]
        cols = [palette(v[3] & 0xFF) for v in b.verts]
        lo = b.minor_first
        for i in range(lo, lo + b.minor[lod], 2):
            p, q = sp[b.edges[i]], sp[b.edges[i + 1]]
            k = depth_k((p[2] + q[2]) * 0.5, upp)
            ribbon(p, q, cols[b.edges[i]], MINOR_BRIGHT * k, EDGE_WIDTH)
        for i in range(0, b.major[lod], 2):
            p, q = sp[b.edges[i]], sp[b.edges[i + 1]]
            k = depth_k((p[2] + q[2]) * 0.5, upp)
            c = tuple(min(255.0, cc * 1.15 + 20) for cc in cols[b.edges[i]])
            ribbon(p, q, c, MAJOR_BRIGHT * k, EDGE_WIDTH)
    # marker: a small green arrow at the pivot
    if marker is not None:
        fwd, upv = marker
        fs = (vdot(fwd, r), -vdot(fwd, u))
        n = math.hypot(*fs) or 1.0
        fs = (fs[0] / n, fs[1] / n)
        side = (-fs[1], fs[0])
        tip = (cx + fs[0] * 6, cy + fs[1] * 6, 0)
        l = (cx - fs[0] * 5 + side[0] * 4, cy - fs[1] * 5 + side[1] * 4, 0)
        rr = (cx - fs[0] * 5 - side[0] * 4, cy - fs[1] * 5 - side[1] * 4, 0)
        raster((tip, l, rr), (20, 40, 20), 1.0)
        raster(((tip[0], tip[1] - 0, 0), (l[0], l[1], 0), (cx, cy, 0)), (60, 255, 80), 1.0)
        raster(((tip[0], tip[1], 0), (rr[0], rr[1], 0), (cx, cy, 0)), (40, 200, 60), 1.0)
    out = Image.fromarray(np.clip(img, 0, 255).astype(np.uint8), 'RGB')
    d = ImageDraw.Draw(out)
    d.rectangle((0, 0, W - 1, top - 1), fill=(0, 0, 0))
    d.rectangle((0, bottom, W - 1, H - 1), fill=(0, 0, 0))
    if title:
        tw = d.textlength(title)
        d.text(((W - tw) / 2, 4), title, fill=(255, 255, 255))
    d.text((4, 192), 'lod=%s upp=%.1f yaw=%.0f pitch=%.0f' % (LOD_NAMES[lod], upp, yaw, pitch), fill=(160, 160, 160))
    if scale != 1:
        out = out.resize((W * scale, H * scale), Image.NEAREST)
    out.save(out_path)


# =============================================================================
# Staging (Makefile.3ds)
# =============================================================================

def generator_fingerprint():
    """Identity of this generator's code, for the build cache key."""
    here = os.path.abspath(__file__)
    with open(here, 'rb') as f:
        return '%d-%08x' % (GENERATOR_VERSION, fnv1a32(f.read()))


STAGING_MARKER = '.edition'     # Makefile.3ds writes it into its romfs staging


def staging_levels_dir(romfs):
    """data/levels of the romfs staging tree `romfs`. stage writes and
    deletes files there, so it must be a physical copy Makefile.3ds made
    (rsync -aL, marked by .edition), never a source tree: the repository's
    romfs/data is a symlink into the shared, irreplaceable game data."""
    root = os.path.realpath(romfs)
    if not os.path.isfile(os.path.join(root, STAGING_MARKER)):
        raise SystemExit('automap: %s is not a romfs staging tree (no %s); refusing to write'
                         % (romfs, STAGING_MARKER))
    levels = os.path.join(romfs, 'data', 'levels')
    if os.path.lexists(levels) and os.path.realpath(levels) != os.path.join(root, 'data', 'levels'):
        raise SystemExit('automap: %s leads through a symlink to %s; refusing to write'
                         % (levels, os.path.realpath(levels)))
    return levels


def output_path(romfs, path, what):
    """--cache and --report must lie beside the staging tree (Makefile.3ds puts
    both in build/3ds): never inside it, where they would ship in the romfs,
    and never elsewhere, where a wrong argument would write over other files."""
    tree = os.path.realpath(romfs)
    base = os.path.dirname(tree)
    real = os.path.realpath(path)
    if real == base or os.path.commonpath([base, real]) != base or os.path.commonpath([tree, real]) == tree:
        raise SystemExit('automap: %s %s is not beside the staging tree %s; refusing to write'
                         % (what, path, romfs))
    return path


def write_file(path, data):
    """Write data to path through path.tmp. A leftover path.tmp is removed
    first and the new one is created exclusively without following links,
    and the rename replaces path itself, so nothing is ever written through
    a symlink."""
    tmp = path + '.tmp'
    if os.path.lexists(tmp):
        os.remove(tmp)
    fd = os.open(tmp, os.O_WRONLY | os.O_CREAT | os.O_EXCL | os.O_NOFOLLOW, 0o664)
    with os.fdopen(fd, 'wb') as f:
        f.write(data)
    os.replace(tmp, path)


def stage(romfs, cache_dir=None, report=None, log=print):
    """Write <short>.amap beside every staged data/levels/<short>/<short>.mxv
    and remove companions whose level file is gone. Cached by the .mxv bytes
    and the generator fingerprint.

    A level whose companion cannot be built, for any reason (a malformed or
    unsupported .mxv, a bug here), loses only its map: it is listed in the
    report as FAILED, any companion left from an earlier staging is removed
    (the runtime would accept one built from the same .mxv bytes), and the
    other levels and the build go on; the game shows NO MAP for it. Returns
    the number of failed levels.

    Writes only inside a physical staging tree (staging_levels_dir); a level
    directory that is a symlink is skipped and reported. The cache and the
    report must lie beside the tree (output_path), and every file is written
    without following links (write_file)."""
    levels_dir = staging_levels_dir(romfs)
    if cache_dir:
        output_path(romfs, cache_dir, '--cache')
    if report:
        output_path(romfs, report, '--report')
    fp = generator_fingerprint()
    lines = []
    used_keys = set()
    made = cached = failed = 0
    if cache_dir:
        os.makedirs(cache_dir, exist_ok=True)
    for name in sorted(os.listdir(levels_dir)) if os.path.isdir(levels_dir) else []:
        d = os.path.join(levels_dir, name)
        if os.path.islink(d):
            failed += 1
            lines.append('%-18s SKIPPED symlinked directory' % name)
            log('automap: %s: %s is a symlink, not staged data; skipped (NO MAP)' % (name, d))
            continue
        if not os.path.isdir(d):
            continue
        mxv = os.path.join(d, name + '.mxv')
        amap = os.path.join(d, name + '.amap')
        if not os.path.isfile(mxv):
            if os.path.exists(amap):
                os.remove(amap)
                log('automap: removed stale %s' % amap)
            continue
        try:
            with open(mxv, 'rb') as f:
                src = f.read()
            key = '%s-%s-%d-%s.amap' % (name, hashlib.sha256(src).hexdigest()[:24], len(src), fp)
            used_keys.add(key)
            cpath = os.path.join(cache_dir, key) if cache_dir else None
            if cpath and os.path.isfile(cpath):
                with open(cpath, 'rb') as f:
                    out = f.read()
                from_cache = True
                info = '%-18s cached %d bytes' % (name, len(out))
            else:
                out, lvl = build_amap(src)
                decode_amap(out, src)
                info = summarize(name, lvl, out)
                from_cache = False
                if cpath:
                    write_file(cpath, out)
            write_file(amap, out)
            if from_cache:
                cached += 1
            else:
                made += 1
        except Exception as e:  # any failure costs this level its map, not the build
            failed += 1
            why = '%s: %s' % (type(e).__name__, e)
            lines.append('%-18s FAILED %s' % (name, why))
            log('automap: %s: %s (this level shows NO MAP)' % (name, why))
            for stale in (amap, amap + '.tmp'):
                if os.path.lexists(stale):
                    os.remove(stale)
            continue
        lines.append(info)
    if cache_dir:
        # the cache is derived data: drop entries this staging did not use
        # (older generator versions, replaced level files)
        for f in sorted(os.listdir(cache_dir)):
            if f.endswith('.amap') and f not in used_keys:
                os.remove(os.path.join(cache_dir, f))
    log('automap: %d generated, %d from cache, %d failed' % (made, cached, failed))
    if report:
        write_file(report, ('\n'.join(lines) + '\n').encode())
    return failed


def summarize(name, lvl, out):
    st = {}
    for gm in lvl.groups:
        for k, v in gm.stats.items():
            st[k] = st.get(k, 0) + v
    a = decode_amap(out)
    nverts = sum(len(b.verts) for b in a.batches)
    nfill = sum(len(b.fills) for b in a.batches) // 3
    lod_edges = []
    for lod in range(3):
        lod_edges.append(sum(b.major[lod] // 2 + b.minor[lod] // 2 for b in a.batches))
    peak = max((gm.stats.get('welded_verts', 0) for gm in lvl.groups), default=0)
    w = ('; '.join(lvl.warnings)) if lvl.warnings else ''
    return ('%-18s %7d bytes groups %3d verts %6d tris %6d edges far/med/close %5d/%5d/%5d '
            'peak-group-verts %5d tol-welds %d tjunctions %d degenerate %d duplicate %d %s'
            % (name, len(out), len(lvl.groups), nverts, nfill, lod_edges[0], lod_edges[1], lod_edges[2],
               peak, st.get('tol_welds', 0), st.get('tjunction_splits', 0), st.get('degenerate', 0),
               st.get('duplicate', 0), w)).rstrip()


# =============================================================================
# CLI
# =============================================================================

def cmd_stats(paths):
    for path in paths:
        with open(path, 'rb') as f:
            src = f.read()
        out, lvl = build_amap(src)
        print(summarize(os.path.basename(path), lvl, out))


def load_any(path):
    with open(path, 'rb') as f:
        data = f.read()
    if data[:4] == AMAP_MAGIC:
        return decode_amap(data), None
    out, lvl = build_amap(data)
    return decode_amap(out, data), read_mxv_geometry(data)


def main(argv):
    ap = argparse.ArgumentParser(description='automap companion generator')
    sub = ap.add_subparsers(dest='cmd')
    b = sub.add_parser('build')
    b.add_argument('mxv')
    b.add_argument('out')
    s = sub.add_parser('stage')
    s.add_argument('romfs')
    s.add_argument('--cache')
    s.add_argument('--report')
    r = sub.add_parser('render')
    r.add_argument('src')
    r.add_argument('out')
    r.add_argument('--lod', choices=LOD_NAMES)
    r.add_argument('--zoom', type=float, help='world units per pixel (default: fit level)')
    r.add_argument('--yaw', type=float, default=35.0)
    r.add_argument('--pitch', type=float, default=30.0)
    r.add_argument('--pivot', type=float, nargs=3)
    r.add_argument('--group', type=int, help='pivot on this group\'s centre')
    r.add_argument('--title', default='')
    r.add_argument('--scale', type=int, default=3)
    st = sub.add_parser('stats')
    st.add_argument('mxv', nargs='+')
    args = ap.parse_args(argv)
    if args.cmd == 'build':
        with open(args.mxv, 'rb') as f:
            src = f.read()
        out, lvl = build_amap(src)
        decode_amap(out, src)
        with open(args.out, 'wb') as f:
            f.write(out)
        print(summarize(os.path.basename(args.mxv), lvl, out))
        return 0
    if args.cmd == 'stage':
        # failed levels are in the report and play without a map
        stage(args.romfs, args.cache, args.report)
        return 0
    if args.cmd == 'render':
        a, _ = load_any(args.src)
        if args.pivot:
            pivot = tuple(args.pivot)
        else:
            gi = args.group if args.group is not None else 0
            g = a.groups[gi]
            pivot = amap_world(a, tuple((g.min[k] + g.max[k]) * 0.5 for k in range(3)))
        upp = args.zoom
        if upp is None:
            upp = fit_upp(a, pivot, args.yaw, args.pitch)
        lod = LOD_NAMES.index(args.lod) if args.lod else None
        render_preview(a, args.out, pivot, args.yaw, args.pitch, upp, lod, args.title, args.scale,
                       marker=((0.0, 0.0, 1.0), (0.0, 1.0, 0.0)))
        return 0
    if args.cmd == 'stats':
        cmd_stats(args.mxv)
        return 0
    ap.print_help()
    return 2


def fit_upp(a, pivot, yaw, pitch):
    """Units per pixel that fits every group's bounds around the pivot into
    the map rectangle (the runtime's far zoom)."""
    r, u, f = view_basis(yaw, pitch)
    ext_x = ext_y = 1.0
    for g in a.groups:
        if not g.flags & 1:
            continue
        for cx in (g.min[0], g.max[0]):
            for cy in (g.min[1], g.max[1]):
                for cz in (g.min[2], g.max[2]):
                    d = vsub(amap_world(a, (cx, cy, cz)), pivot)
                    ext_x = max(ext_x, abs(vdot(d, r)))
                    ext_y = max(ext_y, abs(vdot(d, u)))
    return max(ext_x / (MAP_W * 0.5 - 4), ext_y / (MAP_H * 0.5 - 4))


if __name__ == '__main__':
    sys.exit(main(sys.argv[1:]))
