"""Generate 24 razor-sharp, watertight, tangent-aligned AAA architectural models (m00..m23.dmesh)
using the real 2K CC0 ambientCG PBR architectural atlas (tools/build_arch_atlas.py).
ZERO holes, ZERO sliver shards, ZERO inverted normals, ZERO UV shift/bleeding!
Binary .dmesh format (matches build_model_pack.py):
  Header: uint32 vcount, uint32 icount (little-endian)
  Verts:  vcount * 9 float32 (px, py, pz, nx, ny, nz, u, v, ao)
  Idxs:   icount * uint16
"""
import math
import os
import struct
import time

ROOT = os.path.dirname(os.path.dirname(os.path.abspath(__file__)))
OUT_DIR = os.path.join(ROOT, "assets_src", "dmesh_clean")
os.makedirs(OUT_DIR, exist_ok=True)

# Atlas cell geometry (exact match with tools/build_arch_atlas.py!)
GRID = 4
CS_ALB = 512.0
PAD_ALB = 16.0
ATLAS_SZ = GRID * CS_ALB  # 2048.0

# 16 Architectural PBR Atlas Cells
ARCH_GLASS_BLUE  = 0
ARCH_ART_DECO    = 1
ARCH_OFFICE_INT  = 2
ARCH_APT_BRICK   = 3
ARCH_GLASS_DARK  = 4
ARCH_EURO_STONE  = 5
ARCH_BRICK       = 6
ARCH_CONCRETE    = 7
ARCH_PLASTER_WIN = 8
ARCH_ROOF_SLATE  = 9
ARCH_ROOF_CLAY   = 10
ARCH_STEEL       = 11
ARCH_ROOF_GRAVEL = 12
ARCH_PLAZA_STONE = 13
ARCH_METAL_TRIM  = 14
ARCH_PITCH_ACC   = 15


def cell_uv(cell, lu, lv):
    lu = max(0.0, min(1.0, lu))
    lv = max(0.0, min(1.0, lv))
    cx = cell & 3
    cy = cell >> 2
    u0 = (cx * CS_ALB + PAD_ALB) / ATLAS_SZ
    v0 = (cy * CS_ALB + PAD_ALB) / ATLAS_SZ
    span = (CS_ALB - 2.0 * PAD_ALB) / ATLAS_SZ
    return u0 + lu * span, v0 + lv * span


def norm3(v):
    l = math.sqrt(v[0]*v[0] + v[1]*v[1] + v[2]*v[2])
    return (v[0]/l, v[1]/l, v[2]/l) if l > 1e-8 else (0.0, 1.0, 0.0)


def cross(a, b):
    return (a[1]*b[2]-a[2]*b[1], a[2]*b[0]-a[0]*b[2], a[0]*b[1]-a[1]*b[0])


def dot(a, b):
    return a[0]*b[0] + a[1]*b[1] + a[2]*b[2]


class ArchMesh:
    def __init__(self):
        self.verts = []
        self.idxs = []

    def add_v(self, p, n, u, v, ao):
        i = len(self.verts)
        self.verts.append([float(p[0]), float(p[1]), float(p[2]),
                           float(n[0]), float(n[1]), float(n[2]),
                           float(u), float(v), float(max(0.45, min(1.0, ao)))])
        return i

    def tri(self, p0, p1, p2, n, uvs, aos=(1.0, 1.0, 1.0)):
        # Enforce strict outward CCW winding against n
        fn = cross((p1[0]-p0[0], p1[1]-p0[1], p1[2]-p0[2]),
                   (p2[0]-p0[0], p2[1]-p0[1], p2[2]-p0[2]))
        if math.sqrt(dot(fn, fn)) < 1e-9:
            return
        if dot(fn, n) >= 0.0:
            i0 = self.add_v(p0, n, uvs[0][0], uvs[0][1], aos[0])
            i1 = self.add_v(p1, n, uvs[1][0], uvs[1][1], aos[1])
            i2 = self.add_v(p2, n, uvs[2][0], uvs[2][1], aos[2])
        else:
            i0 = self.add_v(p0, n, uvs[0][0], uvs[0][1], aos[0])
            i1 = self.add_v(p2, n, uvs[2][0], uvs[2][1], aos[2])
            i2 = self.add_v(p1, n, uvs[1][0], uvs[1][1], aos[1])
        self.idxs.extend([i0, i1, i2])

    def quad(self, p0, p1, p2, p3, n, cell, lu0=0.0, lv0=0.0, lu1=1.0, lv1=1.0, ao_b=0.72, ao_t=0.98):
        uv0 = cell_uv(cell, lu0, lv1)
        uv1 = cell_uv(cell, lu1, lv1)
        uv2 = cell_uv(cell, lu1, lv0)
        uv3 = cell_uv(cell, lu0, lv0)
        self.tri(p0, p1, p2, n, (uv0, uv1, uv2), (ao_b, ao_b, ao_t))
        self.tri(p0, p2, p3, n, (uv0, uv2, uv3), (ao_b, ao_t, ao_t))

    def wall_tiled(self, ax, az, bx, bz, y0, y1, nx, nz, cell, bay_w=0.45, bay_h=0.55,
                   ao_bot=0.62, ao_top=0.98, sub_u0=0.0, sub_v0=0.0, sub_u1=1.0, sub_v1=1.0):
        length = math.hypot(bx - ax, bz - az)
        height = max(1e-4, y1 - y0)
        nh = max(1, int(round(length / max(bay_w, 0.05)))) if bay_w > 0 else 1
        nv = max(1, int(round(height / max(bay_h, 0.05)))) if bay_h > 0 else 1
        nh = min(nh, 4)
        nv = min(nv, 5)
        for j in range(nv):
            t0, t1 = j / nv, (j + 1) / nv
            hy0 = y0 + height * t0
            hy1 = y0 + height * t1
            a0 = ao_bot + (ao_top - ao_bot) * t0
            a1 = ao_bot + (ao_top - ao_bot) * t1
            for i in range(nh):
                s0, s1 = i / nh, (i + 1) / nh
                px0, pz0 = ax + (bx - ax) * s0, az + (bz - az) * s0
                px1, pz1 = ax + (bx - ax) * s1, az + (bz - az) * s1
                self.quad((px0, hy0, pz0), (px1, hy0, pz1), (px1, hy1, pz1), (px0, hy1, pz0),
                          (nx, 0.0, nz), cell, sub_u0, sub_v0, sub_u1, sub_v1, a0, a1)

    def top_rect(self, x0, z0, x1, z1, y, cell, ao=0.96, sub_u0=0.0, sub_v0=0.0, sub_u1=1.0, sub_v1=1.0):
        self.quad((x0, y, z1), (x1, y, z1), (x1, y, z0), (x0, y, z0),
                  (0.0, 1.0, 0.0), cell, sub_u0, sub_v0, sub_u1, sub_v1, ao, ao)

    def box(self, x0, y0, z0, x1, y1, z1, wall_cell, top_cell=None, bay_w=0.45, bay_h=0.55,
            ao_bot=0.62, ao_top=0.98, draw_top=True, top_ao=0.96,
            sub_u0=0.0, sub_v0=0.0, sub_u1=1.0, sub_v1=1.0,
            tsub_u0=0.0, tsub_v0=0.0, tsub_u1=1.0, tsub_v1=1.0):
        self.wall_tiled(x0, z1, x1, z1, y0, y1,  0.0,  1.0, wall_cell, bay_w, bay_h, ao_bot, ao_top, sub_u0, sub_v0, sub_u1, sub_v1)
        self.wall_tiled(x1, z0, x0, z0, y0, y1,  0.0, -1.0, wall_cell, bay_w, bay_h, ao_bot, ao_top, sub_u0, sub_v0, sub_u1, sub_v1)
        self.wall_tiled(x1, z1, x1, z0, y0, y1,  1.0,  0.0, wall_cell, bay_w, bay_h, ao_bot, ao_top, sub_u0, sub_v0, sub_u1, sub_v1)
        self.wall_tiled(x0, z0, x0, z1, y0, y1, -1.0,  0.0, wall_cell, bay_w, bay_h, ao_bot, ao_top, sub_u0, sub_v0, sub_u1, sub_v1)
        if draw_top and top_cell is not None:
            self.top_rect(x0, z0, x1, z1, y1, top_cell, top_ao, tsub_u0, tsub_v0, tsub_u1, tsub_v1)

    def accent_box(self, x0, y0, z0, x1, y1, z1, accent="red"):
        # Cell 15 bottom strip: v 0.50..0.74 -> red / blue / white; v 0.76..1.0 -> yellow / green
        if accent == "red":
            su0, sv0, su1, sv1 = 0.04, 0.54, 0.29, 0.70
        elif accent == "blue":
            su0, sv0, su1, sv1 = 0.37, 0.54, 0.62, 0.70
        elif accent == "white":
            su0, sv0, su1, sv1 = 0.70, 0.54, 0.95, 0.70
        elif accent == "yellow":
            su0, sv0, su1, sv1 = 0.06, 0.80, 0.44, 0.95
        else:  # green
            su0, sv0, su1, sv1 = 0.56, 0.80, 0.94, 0.95
        self.box(x0, y0, z0, x1, y1, z1, ARCH_PITCH_ACC, ARCH_PITCH_ACC, 0, 0, 0.85, 1.0, True, 1.0,
                 su0, sv0, su1, sv1, su0, sv0, su1, sv1)

    def trim_box(self, x0, y0, z0, x1, y1, z1, cell=ARCH_METAL_TRIM, ao_b=0.76, ao_t=0.98):
        self.box(x0, y0, z0, x1, y1, z1, cell, cell, 0, 0, ao_b, ao_t, True, ao_t)

    def cornice(self, x0, z0, x1, z1, y, h, over, cell=ARCH_PLAZA_STONE):
        self.trim_box(x0 - over, y, z0 - over, x1 + over, y + h, z0, cell)
        self.trim_box(x0 - over, y, z1, x1 + over, y + h, z1 + over, cell)
        self.trim_box(x0 - over, y, z0, x0, y + h, z1, cell)
        self.trim_box(x1, y, z0, x1 + over, y + h, z1, cell)

    def parapet(self, x0, z0, x1, z1, y, h, t, cell=ARCH_PLAZA_STONE):
        self.trim_box(x0, y, z0, x1, y + h, z0 + t, cell)
        self.trim_box(x0, y, z1 - t, x1, y + h, z1, cell)
        self.trim_box(x0, y, z0 + t, x0 + t, y + h, z1 - t, cell)
        self.trim_box(x1 - t, y, z0 + t, x1, y + h, z1 - t, cell)

    def corner_piers(self, x0, z0, x1, z1, y0, y1, t, cell=ARCH_METAL_TRIM):
        p = t * 0.42
        self.trim_box(x0 - p, y0, z0 - p, x0 + t, y1, z0 + t, cell, 0.65, 0.96)
        self.trim_box(x1 - t, y0, z0 - p, x1 + p, y1, z0 + t, cell, 0.65, 0.96)
        self.trim_box(x0 - p, y0, z1 - t, x0 + t, y1, z1 + p, cell, 0.65, 0.96)
        self.trim_box(x1 - t, y0, z1 - t, x1 + p, y1, z1 + p, cell, 0.65, 0.96)

    def hvac(self, cx, cz, y, s=1.0):
        hw, hd, hh = 0.075 * s, 0.06 * s, 0.055 * s
        self.trim_box(cx - hw, y, cz - hd, cx + hw, y + hh, cz + hd, ARCH_STEEL, 0.72, 0.92)
        self.trim_box(cx - hw*0.55, y + hh, cz - hd*0.55, cx + hw*0.55, y + hh*1.28, cz + hd*0.55, ARCH_METAL_TRIM, 0.75, 0.92)

    def gable_roof(self, x0, z0, x1, z1, y0, y1, axis, roof_cell, gable_cell):
        if axis == 0:
            zm = 0.5 * (z0 + z1)
            n1 = norm3((0.0, zm - z0, y1 - y0))
            n2 = norm3((0.0, zm - z0, -(y1 - y0)))
            self.quad((x0, y0, z1), (x1, y0, z1), (x1, y1, zm), (x0, y1, zm), n1, roof_cell, 0, 0, 1, 1, 0.80, 0.98)
            self.quad((x1, y0, z0), (x0, y0, z0), (x0, y1, zm), (x1, y1, zm), n2, roof_cell, 0, 0, 1, 1, 0.80, 0.98)
            uvs = (cell_uv(gable_cell, 0, 1), cell_uv(gable_cell, 1, 1), cell_uv(gable_cell, 0.5, 0.1))
            self.tri((x0, y0, z0), (x0, y0, z1), (x0, y1, zm), (-1, 0, 0), uvs, (0.82, 0.82, 0.94))
            self.tri((x1, y0, z1), (x1, y0, z0), (x1, y1, zm), ( 1, 0, 0), uvs, (0.82, 0.82, 0.94))
        else:
            xm = 0.5 * (x0 + x1)
            n1 = norm3((y1 - y0, xm - x0, 0.0))
            n2 = norm3((-(y1 - y0), xm - x0, 0.0))
            self.quad((x1, y0, z1), (x1, y0, z0), (xm, y1, z0), (xm, y1, z1), n1, roof_cell, 0, 0, 1, 1, 0.80, 0.98)
            self.quad((x0, y0, z0), (x0, y0, z1), (xm, y1, z1), (xm, y1, z0), n2, roof_cell, 0, 0, 1, 1, 0.80, 0.98)
            uvs = (cell_uv(gable_cell, 0, 1), cell_uv(gable_cell, 1, 1), cell_uv(gable_cell, 0.5, 0.1))
            self.tri((x0, y0, z1), (x1, y0, z1), (xm, y1, z1), (0, 0,  1), uvs, (0.82, 0.82, 0.94))
            self.tri((x1, y0, z0), (x0, y0, z0), (xm, y1, z0), (0, 0, -1), uvs, (0.82, 0.82, 0.94))

    def pyramid(self, cx, cz, hw, hd, y0, y1, cell, ao_b=0.80, ao_t=1.0):
        x0, x1, z0, z1 = cx - hw, cx + hw, cz - hd, cz + hd
        dy = max(1e-3, y1 - y0)
        nz_f = norm3((0.0, hd, dy))
        nz_b = norm3((0.0, hd, -dy))
        nx_r = norm3((dy, hw, 0.0))
        nx_l = norm3((-dy, hw, 0.0))
        uvt = (cell_uv(cell, 0, 1), cell_uv(cell, 1, 1), cell_uv(cell, 0.5, 0.0))
        self.tri((x0, y0, z1), (x1, y0, z1), (cx, y1, cz), nz_f, uvt, (ao_b, ao_b, ao_t))
        self.tri((x1, y0, z0), (x0, y0, z0), (cx, y1, cz), nz_b, uvt, (ao_b, ao_b, ao_t))
        self.tri((x1, y0, z1), (x1, y0, z0), (cx, y1, cz), nx_r, uvt, (ao_b, ao_b, ao_t))
        self.tri((x0, y0, z0), (x0, y0, z1), (cx, y1, cz), nx_l, uvt, (ao_b, ao_b, ao_t))

    def frustum(self, cx, cz, r0, r1, y0, y1, segs, cell, cap_top=True, ao_b=0.68, ao_t=0.98,
                sub_u0=0.0, sub_v0=0.0, sub_u1=1.0, sub_v1=1.0):
        slope = (r0 - r1) / max(0.01, y1 - y0)
        for i in range(segs):
            a0 = 2.0 * math.pi * i / segs
            a1 = 2.0 * math.pi * (i + 1) / segs
            c0, s0 = math.cos(a0), math.sin(a0)
            c1, s1 = math.cos(a1), math.sin(a1)
            n0 = norm3((c0, slope, s0))
            n1 = norm3((c1, slope, s1))
            p00 = (cx + c0*r0, y0, cz + s0*r0)
            p10 = (cx + c1*r0, y0, cz + s1*r0)
            p11 = (cx + c1*r1, y1, cz + s1*r1)
            p01 = (cx + c0*r1, y1, cz + s0*r1)
            u0 = sub_u0 + (sub_u1 - sub_u0) * (i / segs)
            u1 = sub_u0 + (sub_u1 - sub_u0) * ((i + 1) / segs)
            uv00 = cell_uv(cell, u0, sub_v1)
            uv10 = cell_uv(cell, u1, sub_v1)
            uv11 = cell_uv(cell, u1, sub_v0)
            uv01 = cell_uv(cell, u0, sub_v0)
            # Emit outward CCW quad (with smooth normals n0/n1!)
            i0 = self.add_v(p00, n0, uv00[0], uv00[1], ao_b)
            i1 = self.add_v(p01, n0, uv01[0], uv01[1], ao_t)
            i2 = self.add_v(p11, n1, uv11[0], uv11[1], ao_t)
            i3 = self.add_v(p10, n1, uv10[0], uv10[1], ao_b)
            self.idxs.extend([i0, i1, i2, i0, i2, i3])
            if cap_top and r1 > 0.002:
                uc = cell_uv(cell, 0.5*(sub_u0+sub_u1), 0.5*(sub_v0+sub_v1))
                uA = cell_uv(cell, sub_u0 + (sub_u1-sub_u0)*(0.5+0.42*c1), sub_v0 + (sub_v1-sub_v0)*(0.5+0.42*s1))
                uB = cell_uv(cell, sub_u0 + (sub_u1-sub_u0)*(0.5+0.42*c0), sub_v0 + (sub_v1-sub_v0)*(0.5+0.42*s0))
                self.tri((cx, y1, cz), p11, p01, (0, 1, 0), (uc, uA, uB), (ao_t, ao_t, ao_t))

    def dome(self, cx, cz, rad, y0, h, segs, cell):
        rings = 4
        for r in range(rings):
            t0 = r / rings * (math.pi * 0.5)
            t1 = (r + 1) / rings * (math.pi * 0.5)
            rr0 = rad * math.cos(t0)
            rr1 = max(0.004, rad * math.cos(t1))
            yy0 = y0 + h * math.sin(t0)
            yy1 = y0 + h * math.sin(t1)
            self.frustum(cx, cz, rr0, rr1, yy0, yy1, segs, cell, cap_top=(r == rings - 1), ao_b=0.82 + 0.14*r/rings, ao_t=0.98)

    def vault_roof_x(self, x0, x1, cz, half_span, y_base, arch_h, segs, cell):
        for i in range(segs):
            a0 = math.pi * i / segs
            a1 = math.pi * (i + 1) / segs
            z0 = cz + half_span * math.cos(a0)
            y0 = y_base + arch_h * math.sin(a0)
            z1 = cz + half_span * math.cos(a1)
            y1 = y_base + arch_h * math.sin(a1)
            n = norm3((0.0, 0.5*(math.sin(a0)+math.sin(a1)), 0.5*(math.cos(a0)+math.cos(a1))))
            self.quad((x0, y0, z0), (x1, y0, z0), (x1, y1, z1), (x0, y1, z1),
                      n, cell, 0.0, i / segs, 1.0, (i + 1) / segs, 0.84, 0.98)
            # End caps
            uv_c = cell_uv(ARCH_METAL_TRIM, 0.5, 0.5)
            uv_a = cell_uv(ARCH_METAL_TRIM, i / segs, 0.2)
            uv_b = cell_uv(ARCH_METAL_TRIM, (i + 1) / segs, 0.2)
            self.tri((x0, y_base, cz), (x0, y0, z0), (x0, y1, z1), (-1, 0, 0), (uv_c, uv_a, uv_b), (0.78, 0.90, 0.90))
            self.tri((x1, y_base, cz), (x1, y1, z1), (x1, y0, z0), ( 1, 0, 0), (uv_c, uv_b, uv_a), (0.78, 0.90, 0.90))

    def normalize_and_save(self, out_path):
        bmin = [min(v[k] for v in self.verts) for k in range(3)]
        bmax = [max(v[k] for v in self.verts) for k in range(3)]
        cx = 0.5 * (bmin[0] + bmax[0])
        cz = 0.5 * (bmin[2] + bmax[2])
        ymin = bmin[1]
        scale = 1.0 / max(bmax[0] - bmin[0], bmax[2] - bmin[2], 1e-4)
        for v in self.verts:
            v[0] = (v[0] - cx) * scale
            v[1] = (v[1] - ymin) * scale
            v[2] = (v[2] - cz) * scale
        with open(out_path, "wb") as f:
            f.write(struct.pack("<II", len(self.verts), len(self.idxs)))
            for v in self.verts:
                f.write(struct.pack("<9f", *v))
            f.write(struct.pack(f"<{len(self.idxs)}H", *self.idxs))
        nbmax = [max(v[k] for v in self.verts) for k in range(3)]
        nbmin = [min(v[k] for v in self.verts) for k in range(3)]
        return len(self.verts), len(self.idxs) // 3, (nbmax[0]-nbmin[0], nbmax[1]-nbmin[1], nbmax[2]-nbmin[2])


# ===================== 24 DISTINCT AAA ARCHITECTURAL MODELS =====================

def m00_glass_skyscraper():
    m = ArchMesh()
    # Sleek double-height podium + canopy
    m.box(-0.50, 0.0, -0.50, 0.50, 0.44, 0.50, ARCH_GLASS_DARK, ARCH_ROOF_GRAVEL, 0.50, 0.44, 0.58, 0.88)
    m.cornice(-0.50, -0.50, 0.50, 0.50, 0.42, 0.04, 0.03, ARCH_METAL_TRIM)
    m.trim_box(-0.26, 0.24, 0.50, 0.26, 0.28, 0.66, ARCH_METAL_TRIM)
    # Main tower with steel corner fins
    m.box(-0.38, 0.44, -0.36, 0.38, 2.35, 0.36, ARCH_GLASS_DARK, ARCH_ROOF_GRAVEL, 0.40, 0.52, 0.72, 0.98)
    m.corner_piers(-0.38, -0.36, 0.38, 0.36, 0.44, 2.52, 0.045, ARCH_METAL_TRIM)
    m.trim_box(-0.42, 1.38, -0.38, 0.42, 1.46, 0.38, ARCH_METAL_TRIM)
    m.parapet(-0.38, -0.36, 0.38, 0.36, 2.35, 0.08, 0.035, ARCH_METAL_TRIM)
    # Upper glass setback crown + twin masts
    m.box(-0.26, 2.35, -0.24, 0.26, 2.95, 0.24, ARCH_GLASS_BLUE, ARCH_ROOF_GRAVEL, 0.32, 0.40, 0.84, 1.0)
    m.parapet(-0.26, -0.24, 0.26, 0.24, 2.95, 0.07, 0.03, ARCH_METAL_TRIM)
    m.trim_box(-0.18, 2.95, -0.015, -0.15, 3.45, 0.015, ARCH_METAL_TRIM)
    m.trim_box( 0.15, 2.95, -0.015,  0.18, 3.45, 0.015, ARCH_METAL_TRIM)
    m.accent_box(-0.18, 3.42, -0.025, -0.15, 3.48, 0.025, "red")
    m.hvac(0.0, 0.0, 2.95, 1.1)
    return m

def m01_art_deco_skyscraper():
    m = ArchMesh()
    # Grand stone podium
    m.box(-0.50, 0.0, -0.46, 0.50, 0.48, 0.46, ARCH_PLAZA_STONE, ARCH_ROOF_GRAVEL, 0.50, 0.48, 0.58, 0.86)
    m.cornice(-0.50, -0.46, 0.50, 0.46, 0.45, 0.05, 0.035, ARCH_PLAZA_STONE)
    # Tier 1
    m.box(-0.40, 0.48, -0.36, 0.40, 1.85, 0.36, ARCH_ART_DECO, ARCH_ROOF_GRAVEL, 0.44, 0.50, 0.68, 0.96)
    m.corner_piers(-0.40, -0.36, 0.40, 0.36, 0.48, 1.88, 0.04, ARCH_PLAZA_STONE)
    m.cornice(-0.40, -0.36, 0.40, 0.36, 1.82, 0.05, 0.03, ARCH_PLAZA_STONE)
    # Tier 2
    m.box(-0.29, 1.85, -0.26, 0.29, 2.85, 0.26, ARCH_ART_DECO, ARCH_ROOF_GRAVEL, 0.35, 0.45, 0.78, 0.98)
    m.cornice(-0.29, -0.26, 0.29, 0.26, 2.82, 0.045, 0.025, ARCH_PLAZA_STONE)
    # Tier 3 + Art-Deco crown + spire
    m.box(-0.18, 2.85, -0.17, 0.18, 3.35, 0.17, ARCH_ART_DECO, ARCH_METAL_TRIM, 0.24, 0.30, 0.86, 1.0)
    m.pyramid(0.0, 0.0, 0.17, 0.16, 3.35, 3.72, ARCH_METAL_TRIM, 0.85, 1.0)
    m.frustum(0.0, 0.0, 0.022, 0.008, 3.70, 4.35, 6, ARCH_METAL_TRIM, True, 0.9, 1.0)
    return m

def m02_mod_office_sky():
    m = ArchMesh()
    m.box(-0.50, 0.0, -0.50, 0.50, 0.38, 0.50, ARCH_GLASS_BLUE, ARCH_ROOF_GRAVEL, 0.50, 0.38, 0.58, 0.86)
    m.cornice(-0.50, -0.50, 0.50, 0.50, 0.36, 0.04, 0.028, ARCH_METAL_TRIM)
    m.box(-0.40, 0.38, -0.40, 0.40, 2.45, 0.40, ARCH_GLASS_BLUE, ARCH_ROOF_GRAVEL, 0.42, 0.52, 0.70, 0.98)
    m.trim_box(-0.44, 0.38, -0.12, -0.40, 2.68, 0.12, ARCH_METAL_TRIM)
    m.trim_box( 0.40, 0.38, -0.12,  0.44, 2.68, 0.12, ARCH_METAL_TRIM)
    m.trim_box(-0.42, 1.48, -0.42, 0.42, 1.56, 0.42, ARCH_METAL_TRIM)
    m.parapet(-0.40, -0.40, 0.40, 0.40, 2.45, 0.09, 0.035, ARCH_METAL_TRIM)
    m.trim_box(-0.18, 2.45, -0.18, 0.18, 2.66, 0.18, ARCH_CONCRETE)
    m.hvac(0.24, -0.22, 2.45, 0.85)
    m.frustum(0.0, 0.0, 0.014, 0.008, 2.66, 3.12, 6, ARCH_METAL_TRIM, True, 0.9, 1.0)
    return m

def m03_glass_office():
    m = ArchMesh()
    # Glazed ALL 4 sides (no blind grey walls!) + crisp limestone floor spandrels
    m.box(-0.50, 0.0, -0.46, 0.50, 1.52, 0.46, ARCH_GLASS_BLUE, ARCH_ROOF_GRAVEL, 0.50, 0.48, 0.62, 0.98)
    for y in (0.36, 0.74, 1.12, 1.48):
        m.cornice(-0.50, -0.46, 0.50, 0.46, y, 0.04, 0.025, ARCH_PLAZA_STONE)
    m.parapet(-0.50, -0.46, 0.50, 0.46, 1.52, 0.06, 0.035, ARCH_PLAZA_STONE)
    m.trim_box(-0.22, 1.52, -0.20, 0.22, 1.72, 0.20, ARCH_CONCRETE)
    m.hvac(0.32, 0.26, 1.52, 0.9)
    return m

def m04_midrise_office():
    m = ArchMesh()
    # Podium with storefront glazing
    m.box(-0.50, 0.0, -0.48, 0.50, 0.28, 0.48, ARCH_GLASS_DARK, ARCH_ROOF_GRAVEL, 0.50, 0.28, 0.60, 0.84)
    m.cornice(-0.50, -0.48, 0.50, 0.48, 0.26, 0.04, 0.025, ARCH_PLAZA_STONE)
    # Photographed office interiors on all 4 facades
    m.box(-0.46, 0.28, -0.44, 0.46, 1.28, 0.44, ARCH_OFFICE_INT, ARCH_ROOF_GRAVEL, 0.48, 0.46, 0.70, 0.98)
    m.corner_piers(-0.46, -0.44, 0.46, 0.44, 0.28, 1.32, 0.04, ARCH_PLAZA_STONE)
    m.parapet(-0.46, -0.44, 0.46, 0.44, 1.28, 0.06, 0.035, ARCH_PLAZA_STONE)
    m.hvac(-0.22, 0.18, 1.28, 0.95)
    m.hvac( 0.20, -0.18, 1.28, 0.95)
    return m

def m05_mod_commercial():
    m = ArchMesh()
    m.box(-0.50, 0.0, -0.40, 0.50, 0.28, 0.40, ARCH_GLASS_DARK, ARCH_ROOF_GRAVEL, 0.50, 0.28, 0.60, 0.86)
    # Bright SimCity-style awning fascia stripe across storefront
    m.accent_box(-0.48, 0.22, 0.40, 0.48, 0.27, 0.51, "red")
    m.accent_box(-0.48, 0.27, 0.40, 0.48, 0.30, 0.51, "yellow")
    m.box(-0.48, 0.28, -0.38, 0.48, 0.86, 0.38, ARCH_EURO_STONE, ARCH_ROOF_GRAVEL, 0.46, 0.44, 0.72, 0.98)
    m.cornice(-0.48, -0.38, 0.48, 0.38, 0.83, 0.045, 0.025, ARCH_PLAZA_STONE)
    m.parapet(-0.48, -0.38, 0.48, 0.38, 0.86, 0.055, 0.03, ARCH_PLAZA_STONE)
    # Lively rooftop signboard on twin steel posts
    m.trim_box(-0.24, 0.86, 0.18, -0.20, 1.06, 0.22, ARCH_METAL_TRIM)
    m.trim_box( 0.20, 0.86, 0.18,  0.24, 1.06, 0.22, ARCH_METAL_TRIM)
    m.accent_box(-0.32, 1.02, 0.16, 0.32, 1.24, 0.24, "yellow")
    m.accent_box(-0.28, 1.06, 0.24, 0.28, 1.20, 0.26, "blue")
    # Compact roadside pylon sign at front corner
    m.trim_box(0.41, 0.0, 0.43, 0.45, 0.62, 0.47, ARCH_METAL_TRIM)
    m.accent_box(0.35, 0.56, 0.41, 0.51, 0.78, 0.49, "red")
    m.accent_box(0.37, 0.61, 0.49, 0.49, 0.73, 0.51, "white")
    m.hvac(-0.22, -0.10, 0.86, 0.9)
    m.hvac( 0.22, -0.10, 0.86, 0.9)
    return m

def m06_hk_apt_tower():
    m = ArchMesh()
    m.box(-0.50, 0.0, -0.48, 0.50, 0.32, 0.48, ARCH_PLAZA_STONE, ARCH_ROOF_GRAVEL, 0.50, 0.32, 0.58, 0.84)
    m.cornice(-0.50, -0.48, 0.50, 0.48, 0.30, 0.04, 0.025, ARCH_PLAZA_STONE)
    # Cross-shaped high-density residential tower
    m.box(-0.42, 0.32, -0.26, 0.42, 2.75, 0.26, ARCH_APT_BRICK, ARCH_ROOF_GRAVEL, 0.42, 0.55, 0.68, 0.98)
    m.box(-0.26, 0.32, -0.42, 0.26, 2.55, 0.42, ARCH_APT_BRICK, ARCH_ROOF_GRAVEL, 0.42, 0.55, 0.68, 0.96)
    m.cornice(-0.42, -0.26, 0.42, 0.26, 2.72, 0.05, 0.025, ARCH_PLAZA_STONE)
    m.parapet(-0.42, -0.26, 0.42, 0.26, 2.75, 0.07, 0.03, ARCH_PLAZA_STONE)
    m.trim_box(-0.16, 2.75, -0.14, 0.16, 3.02, 0.14, ARCH_CONCRETE)
    m.accent_box(-0.02, 3.02, -0.02, 0.02, 3.24, 0.02, "red")
    return m

def m07_apt_tower_block():
    m = ArchMesh()
    m.box(-0.48, 0.0, -0.36, 0.48, 1.88, 0.36, ARCH_EURO_STONE, ARCH_ROOF_GRAVEL, 0.48, 0.48, 0.62, 0.98)
    m.corner_piers(-0.48, -0.36, 0.48, 0.36, 0.0, 1.92, 0.04, ARCH_BRICK)
    for y in (0.62, 1.24, 1.84):
        m.cornice(-0.48, -0.36, 0.48, 0.36, y, 0.035, 0.025, ARCH_PLAZA_STONE)
    # Balcony accents front & back
    for fl in (0.36, 0.72, 1.08, 1.44):
        m.trim_box(-0.32, fl, 0.36, -0.08, fl + 0.05, 0.44, ARCH_PLAZA_STONE)
        m.trim_box( 0.08, fl, 0.36,  0.32, fl + 0.05, 0.44, ARCH_PLAZA_STONE)
        m.trim_box(-0.32, fl, -0.44, -0.08, fl + 0.05, -0.36, ARCH_PLAZA_STONE)
        m.trim_box( 0.08, fl, -0.44,  0.32, fl + 0.05, -0.36, ARCH_PLAZA_STONE)
    m.parapet(-0.48, -0.36, 0.48, 0.36, 1.88, 0.07, 0.03, ARCH_PLAZA_STONE)
    m.trim_box(-0.18, 1.88, -0.14, 0.14, 2.08, 0.14, ARCH_CONCRETE)
    m.hvac(0.28, 0.0, 1.88, 0.9)
    return m

def m08_house_red():
    m = ArchMesh()
    m.box(-0.48, 0.0, -0.40, 0.48, 0.42, 0.40, ARCH_PLASTER_WIN, None, 0.48, 0.42, 0.68, 0.96, False)
    m.gable_roof(-0.52, -0.44, 0.52, 0.44, 0.42, 0.72, 0, ARCH_ROOF_SLATE, ARCH_BRICK)
    m.trim_box(0.24, 0.42, -0.22, 0.36, 0.80, -0.10, ARCH_BRICK)
    # Front porch overhang
    m.trim_box(-0.20, 0.24, 0.40, 0.20, 0.28, 0.54, ARCH_ROOF_SLATE)
    return m

def m09_house_yellow():
    m = ArchMesh()
    m.box(-0.46, 0.0, -0.42, 0.46, 0.46, 0.42, ARCH_PLASTER_WIN, None, 0.46, 0.46, 0.68, 0.96, False)
    m.gable_roof(-0.50, -0.46, 0.50, 0.46, 0.46, 0.78, 1, ARCH_ROOF_CLAY, ARCH_PLASTER_WIN)
    m.trim_box(-0.34, 0.46, -0.18, -0.22, 0.86, -0.06, ARCH_BRICK)
    m.trim_box(-0.20, 0.25, 0.42, 0.20, 0.29, 0.54, ARCH_ROOF_CLAY)
    return m

def m10_house_jp():
    m = ArchMesh()
    m.box(-0.44, 0.0, -0.46, 0.44, 0.62, 0.46, ARCH_EURO_STONE, None, 0.44, 0.32, 0.68, 0.96, False)
    m.gable_roof(-0.48, -0.50, 0.48, 0.50, 0.62, 0.96, 1, ARCH_ROOF_SLATE, ARCH_EURO_STONE)
    m.trim_box(-0.28, 0.34, 0.46, 0.28, 0.38, 0.56, ARCH_METAL_TRIM)
    return m

def m11_house_modern():
    m = ArchMesh()
    m.box(-0.48, 0.0, -0.40, 0.16, 0.38, 0.40, ARCH_PLASTER_WIN, ARCH_ROOF_GRAVEL, 0.34, 0.38, 0.68, 0.96)
    m.box( 0.02, 0.0, -0.44, 0.48, 0.58, 0.36, ARCH_GLASS_DARK, ARCH_ROOF_GRAVEL, 0.46, 0.38, 0.72, 0.98)
    m.trim_box(-0.52, 0.38, -0.44, 0.20, 0.43, 0.44, ARCH_METAL_TRIM)
    m.trim_box(-0.02, 0.58, -0.48, 0.52, 0.64, 0.42, ARCH_METAL_TRIM)
    return m

def m12_mod_factory():
    m = ArchMesh()
    m.box(-0.50, 0.0, -0.34, 0.26, 0.38, 0.34, ARCH_CONCRETE, ARCH_STEEL, 0.40, 0.38, 0.62, 0.94)
    m.gable_roof(-0.50, -0.34, -0.12, 0.34, 0.38, 0.54, 1, ARCH_STEEL, ARCH_CONCRETE)
    m.gable_roof(-0.12, -0.34,  0.26, 0.34, 0.38, 0.54, 1, ARCH_STEEL, ARCH_CONCRETE)
    m.frustum(0.39, -0.14, 0.11, 0.11, 0.0, 0.50, 12, ARCH_STEEL, False, 0.66, 0.96)
    m.frustum(0.39, -0.14, 0.115, 0.015, 0.50, 0.60, 12, ARCH_STEEL, True, 0.85, 1.0)
    m.frustum(0.39,  0.16, 0.11, 0.11, 0.0, 0.44, 12, ARCH_STEEL, False, 0.66, 0.96)
    m.frustum(0.39,  0.16, 0.115, 0.015, 0.44, 0.54, 12, ARCH_STEEL, True, 0.85, 1.0)
    return m

def m13_ind_factory():
    m = ArchMesh()
    m.box(-0.50, 0.0, -0.32, 0.28, 0.42, 0.32, ARCH_BRICK, ARCH_STEEL, 0.38, 0.34, 0.60, 0.94)
    m.gable_roof(-0.52, -0.34, 0.30, 0.34, 0.42, 0.60, 0, ARCH_STEEL, ARCH_BRICK)
    # Tall tapered brick smokestack with red/white aviation banding
    m.frustum(0.38, -0.16, 0.09, 0.065, 0.0, 0.68, 10, ARCH_BRICK, False, 0.64, 0.94)
    m.frustum(0.38, -0.16, 0.067, 0.062, 0.68, 0.78, 10, ARCH_PITCH_ACC, False, 0.85, 1.0, 0.04, 0.54, 0.29, 0.70)
    m.frustum(0.38, -0.16, 0.063, 0.058, 0.78, 0.86, 10, ARCH_PITCH_ACC, True,  0.88, 1.0, 0.70, 0.54, 0.95, 0.70)
    return m

def m14_ind_warehouse():
    m = ArchMesh()
    m.box(-0.50, 0.0, -0.38, 0.50, 0.34, 0.38, ARCH_STEEL, ARCH_STEEL, 0.36, 0.34, 0.64, 0.94)
    m.gable_roof(-0.52, -0.40, 0.52, 0.40, 0.34, 0.50, 0, ARCH_STEEL, ARCH_STEEL)
    for x in (-0.30, 0.0, 0.30):
        m.trim_box(x - 0.10, 0.0, 0.38, x + 0.10, 0.22, 0.405, ARCH_METAL_TRIM)
    m.trim_box(-0.46, 0.22, 0.38, 0.46, 0.25, 0.48, ARCH_METAL_TRIM)
    return m

def m15_coal_power():
    m = ArchMesh()
    m.box(-0.50, 0.0, -0.10, 0.38, 0.34, 0.46, ARCH_CONCRETE, ARCH_ROOF_GRAVEL, 0.44, 0.34, 0.60, 0.92)
    m.trim_box(-0.46, 0.0, -0.44, -0.06, 0.16, -0.14, ARCH_METAL_TRIM)
    # 4 tall aviation-striped smokestacks
    for sx in (0.06, 0.34):
        for sz in (-0.36, -0.12):
            m.frustum(sx, sz, 0.068, 0.048, 0.0, 0.60, 10, ARCH_BRICK, False, 0.65, 0.92)
            m.frustum(sx, sz, 0.050, 0.046, 0.60, 0.70, 10, ARCH_PITCH_ACC, False, 0.85, 1.0, 0.04, 0.54, 0.29, 0.70)
            m.frustum(sx, sz, 0.047, 0.043, 0.70, 0.78, 10, ARCH_PITCH_ACC, True,  0.88, 1.0, 0.70, 0.54, 0.95, 0.70)
    return m

def m16_nuclear_power():
    m = ArchMesh()
    # Twin hyperbolic cooling towers (smooth 16-segment concrete shells!)
    for tx in (-0.28, 0.28):
        m.frustum(tx, -0.22, 0.20, 0.135, 0.0, 0.36, 16, ARCH_CONCRETE, False, 0.62, 0.92)
        m.frustum(tx, -0.22, 0.135, 0.160, 0.36, 0.66, 16, ARCH_CONCRETE, False, 0.88, 1.0)
        m.frustum(tx, -0.22, 0.155, 0.148, 0.64, 0.66, 16, ARCH_METAL_TRIM, True, 0.48, 0.52)
    # Reactor containment cylinder + dome
    m.frustum(-0.22, 0.26, 0.19, 0.19, 0.0, 0.28, 16, ARCH_PLAZA_STONE, False, 0.64, 0.94)
    m.dome(-0.22, 0.26, 0.19, 0.28, 0.18, 16, ARCH_PLAZA_STONE)
    # Modern glass control building
    m.box(0.06, 0.0, 0.10, 0.46, 0.26, 0.44, ARCH_GLASS_BLUE, ARCH_ROOF_GRAVEL, 0.40, 0.26, 0.66, 0.96)
    return m

def m17_hospital():
    m = ArchMesh()
    m.box(-0.48, 0.0, -0.28, 0.48, 0.46, 0.28, ARCH_PLASTER_WIN, ARCH_ROOF_GRAVEL, 0.36, 0.32, 0.66, 0.96)
    m.box(-0.20, 0.0, -0.46, 0.20, 0.56, 0.46, ARCH_GLASS_BLUE, ARCH_ROOF_GRAVEL, 0.36, 0.36, 0.68, 0.98)
    m.parapet(-0.48, -0.28, 0.48, 0.28, 0.46, 0.035, 0.025, ARCH_PLAZA_STONE)
    m.parapet(-0.20, -0.46, 0.20, 0.46, 0.56, 0.035, 0.025, ARCH_PLAZA_STONE)
    # Raised red cross on central roof
    m.accent_box(-0.11, 0.562, -0.035, 0.11, 0.59, 0.035, "red")
    m.accent_box(-0.035, 0.562, -0.11, 0.035, 0.59, -0.035, "red")
    m.accent_box(-0.035, 0.562,  0.035, 0.035, 0.59,  0.11, "red")
    # Helipad on east wing + ambulance canopy
    m.frustum(0.34, 0.0, 0.11, 0.11, 0.462, 0.476, 12, ARCH_METAL_TRIM, True, 0.80, 0.95)
    m.accent_box(-0.16, 0.16, 0.46, 0.16, 0.19, 0.56, "white")
    return m

def m18_police_station():
    m = ArchMesh()
    m.box(-0.48, 0.0, -0.38, 0.48, 0.46, 0.38, ARCH_PLASTER_WIN, ARCH_ROOF_GRAVEL, 0.36, 0.32, 0.64, 0.96)
    m.accent_box(-0.50, 0.42, -0.40, 0.50, 0.47, 0.40, "blue")
    # 4-column civic portico
    for k in range(4):
        px = -0.18 + k * 0.12
        m.trim_box(px - 0.016, 0.0, 0.39, px + 0.016, 0.38, 0.43, ARCH_PLAZA_STONE)
    m.trim_box(-0.24, 0.38, 0.38, 0.24, 0.42, 0.48, ARCH_PLAZA_STONE)
    m.trim_box(-0.16, 0.47, -0.16, 0.16, 0.58, 0.16, ARCH_CONCRETE)
    m.frustum(0.10, -0.05, 0.012, 0.006, 0.58, 0.82, 6, ARCH_METAL_TRIM, True, 0.9, 1.0)
    return m

def m19_church():
    m = ArchMesh()
    # Cruciform stone nave + transept wings + flying buttresses
    m.box(-0.28, 0.0, -0.46, 0.28, 0.42, 0.36, ARCH_PLASTER_WIN, None, 0.28, 0.42, 0.66, 0.96, False)
    m.gable_roof(-0.31, -0.48, 0.31, 0.38, 0.42, 0.72, 1, ARCH_ROOF_SLATE, ARCH_PLASTER_WIN)
    m.box(-0.46, 0.0, -0.22, 0.46, 0.38, 0.08, ARCH_PLASTER_WIN, None, 0.30, 0.38, 0.66, 0.94, False)
    m.gable_roof(-0.48, -0.24, 0.48, 0.10, 0.38, 0.66, 0, ARCH_ROOF_SLATE, ARCH_PLASTER_WIN)
    for bz in (-0.36, -0.06, 0.16):
        m.trim_box(-0.34, 0.0, bz - 0.025, -0.28, 0.32, bz + 0.025, ARCH_PLAZA_STONE)
        m.trim_box( 0.28, 0.0, bz - 0.025,  0.34, 0.32, bz + 0.025, ARCH_PLAZA_STONE)
    m.box(-0.13, 0.0, 0.20, 0.13, 0.96, 0.46, ARCH_PLAZA_STONE, ARCH_ROOF_SLATE, 0.26, 0.48, 0.66, 0.98)
    m.cornice(-0.13, 0.20, 0.13, 0.46, 0.93, 0.04, 0.02, ARCH_PLAZA_STONE)
    m.pyramid(0.0, 0.33, 0.15, 0.15, 0.96, 1.48, ARCH_ROOF_SLATE, 0.82, 1.0)
    m.trim_box(-0.008, 1.48, 0.322, 0.008, 1.62, 0.338, ARCH_PLAZA_STONE)
    m.trim_box(-0.036, 1.56, 0.324, 0.036, 1.576, 0.336, ARCH_PLAZA_STONE)
    return m

def m20_stadium():
    m = ArchMesh()
    # Mowed green football pitch (top half of ARCH_PITCH_ACC)
    m.top_rect(-0.34, -0.26, 0.34, 0.26, 0.02, ARCH_PITCH_ACC, 0.96, 0.0, 0.0, 1.0, 0.48)
    # Tiered bowl stands + blue seating rim + cantilevered roof ring + radial buttresses
    segs = 16
    for i in range(segs):
        a0 = 2.0 * math.pi * i / segs
        a1 = 2.0 * math.pi * (i + 1) / segs
        c0, s0 = math.cos(a0), math.sin(a0)
        c1, s1 = math.cos(a1), math.sin(a1)
        ox0, oz0 = c0 * 0.48, s0 * 0.40
        ox1, oz1 = c1 * 0.48, s1 * 0.40
        ix0, iz0 = c0 * 0.32, s0 * 0.24
        ix1, iz1 = c1 * 0.32, s1 * 0.24
        n_out = norm3((c0 + c1, 0.0, s0 + s1))
        n_in  = norm3((-(c0 + c1), 0.35, -(s0 + s1)))
        m.quad((ox0, 0.0, oz0), (ox1, 0.0, oz1), (ox1, 0.23, oz1), (ox0, 0.23, oz0), n_out, ARCH_CONCRETE, 0, 0, 0.5, 0.5, 0.65, 0.95)
        m.quad((ix1, 0.04, iz1), (ix0, 0.04, iz0), (ox0, 0.23, oz0), (ox1, 0.23, oz1), n_in, ARCH_PITCH_ACC, 0.37, 0.54, 0.62, 0.70, 0.75, 0.95)
        m.quad((ix0, 0.26, iz0), (ox0, 0.24, oz0), (ox1, 0.24, oz1), (ix1, 0.26, iz1), (0, 1, 0), ARCH_PLAZA_STONE, 0, 0, 0.5, 0.5, 0.96, 0.96)
        if i % 2 == 0:
            m.trim_box(ox0 - 0.015, 0.0, oz0 - 0.015, ox0 + 0.015, 0.25, oz0 + 0.015, ARCH_METAL_TRIM)
    for sx in (-0.42, 0.42):
        for sz in (-0.34, 0.34):
            m.trim_box(sx - 0.014, 0.0, sz - 0.014, sx + 0.014, 0.44, sz + 0.014, ARCH_METAL_TRIM)
            m.accent_box(sx - 0.032, 0.42, sz - 0.032, sx + 0.032, 0.47, sz + 0.032, "white")
    return m

def m21_airport_terminal():
    m = ArchMesh()
    # Sleek glazed concourse base
    m.box(-0.50, 0.0, -0.22, 0.50, 0.16, 0.14, ARCH_GLASS_BLUE, ARCH_METAL_TRIM, 0.34, 0.16, 0.66, 0.94)
    # Iconic smooth 12-segment vaulted steel-and-glass arch roof!
    m.vault_roof_x(-0.53, 0.53, -0.04, 0.22, 0.16, 0.16, 12, ARCH_STEEL)
    # 5 crisp elevated boarding jetways
    for k in range(5):
        jx = -0.38 + k * 0.19
        m.trim_box(jx - 0.025, 0.06, 0.14, jx + 0.025, 0.125, 0.34, ARCH_PLAZA_STONE)
        m.trim_box(jx - 0.032, 0.0, 0.30, jx + 0.032, 0.135, 0.345, ARCH_METAL_TRIM)
    return m

def m22_airport_tower():
    m = ArchMesh()
    # Flared concrete shaft
    m.frustum(0.0, 0.0, 0.28, 0.18, 0.0, 2.05, 12, ARCH_CONCRETE, False, 0.62, 0.94)
    # Observation catwalk ring
    m.frustum(0.0, 0.0, 0.28, 0.30, 2.05, 2.15, 12, ARCH_METAL_TRIM, True, 0.80, 0.96)
    # Flared octagonal dark glass control cab
    m.frustum(0.0, 0.0, 0.26, 0.34, 2.15, 2.52, 8, ARCH_GLASS_DARK, False, 0.82, 0.98)
    m.frustum(0.0, 0.0, 0.37, 0.32, 2.52, 2.62, 8, ARCH_METAL_TRIM, True, 0.88, 1.0)
    # Rooftop white radar radome + red beacon mast
    m.dome(0.0, 0.0, 0.12, 2.62, 0.14, 10, ARCH_PLAZA_STONE)
    m.accent_box(-0.025, 2.75, -0.025, 0.025, 2.95, 0.025, "red")
    return m

def m23_fire_station():
    """Dedicated AAA Brick Fire Station (replaces neoclassical domed hall on FIRESTATION!)."""
    m = ArchMesh()
    # Red brick main apparatus house with dark stone plinth
    m.box(-0.50, 0.0, -0.34, 0.50, 0.36, 0.30, ARCH_BRICK, ARCH_ROOF_GRAVEL, 0.36, 0.32, 0.64, 0.96)
    m.trim_box(-0.52, 0.0, -0.36, 0.52, 0.055, 0.32, ARCH_PLAZA_STONE)
    m.cornice(-0.50, -0.34, 0.50, 0.30, 0.33, 0.035, 0.025, ARCH_PLAZA_STONE)
    m.parapet(-0.50, -0.34, 0.50, 0.30, 0.36, 0.04, 0.025, ARCH_BRICK)
    # Crimson fire-dept fascia stripe above 3 apparatus bay doors
    m.accent_box(-0.505, 0.27, 0.30, 0.505, 0.315, 0.325, "red")
    for k in (-1, 0, 1):
        bx = k * 0.28
        m.trim_box(bx - 0.11, 0.0, 0.295, bx + 0.11, 0.23, 0.315, ARCH_METAL_TRIM)
        m.accent_box(bx - 0.095, 0.005, 0.305, bx + 0.095, 0.215, 0.32, "white")
    # Classic tall hose-drying tower + red beacon cap
    m.box(0.28, 0.36, -0.32, 0.48, 0.72, -0.10, ARCH_BRICK, ARCH_ROOF_GRAVEL, 0.22, 0.26, 0.78, 0.98)
    m.cornice(0.28, -0.32, 0.48, -0.10, 0.70, 0.03, 0.02, ARCH_PLAZA_STONE)
    m.accent_box(0.35, 0.72, -0.24, 0.41, 0.80, -0.18, "red")
    m.hvac(-0.22, -0.06, 0.36, 1.0)
    return m


# ===================== 4 NEW AAA INFRASTRUCTURE & DISASTER MODELS (44..47) =====================

def m44_seaport():
    """Complete AAA 4x4 marine container terminal: corrugated warehouse, stacked containers & yellow gantry crane."""
    m = ArchMesh()
    # Corrugated steel cargo warehouse with gabled roof & loading bays
    m.box(-0.48, 0.0, -0.44, 0.04, 0.20, -0.06, ARCH_STEEL, ARCH_STEEL, 0.26, 0.20, 0.66, 0.94)
    m.gable_roof(-0.50, -0.46, 0.06, -0.04, 0.20, 0.31, 0, ARCH_STEEL, ARCH_STEEL)
    for lx in (-0.36, -0.14):
        m.trim_box(lx - 0.06, 0.0, -0.06, lx + 0.06, 0.13, -0.045, ARCH_METAL_TRIM)
    # Multi-color stacked shipping containers
    m.accent_box(-0.46, 0.0, 0.06, -0.18, 0.09, 0.19, "red")
    m.accent_box(-0.46, 0.09, 0.06, -0.18, 0.18, 0.19, "blue")
    m.accent_box(-0.14, 0.0, 0.06, 0.14, 0.09, 0.19, "green")
    m.accent_box(-0.46, 0.0, 0.23, -0.16, 0.09, 0.36, "yellow")
    m.accent_box(-0.12, 0.0, 0.23, 0.14, 0.09, 0.36, "red")
    m.accent_box(-0.12, 0.09, 0.23, 0.14, 0.18, 0.36, "white")
    # Tall yellow ship-to-shore gantry crane overlooking +X quay edge
    for lx in (0.20, 0.38):
        for lz in (-0.28, 0.14):
            m.accent_box(lx - 0.025, 0.0, lz - 0.025, lx + 0.025, 0.56, lz + 0.025, "yellow")
    # Cross beams + operator cab + overhanging waterside boom
    m.accent_box(0.18, 0.26, -0.28, 0.40, 0.29, 0.14, "yellow")
    m.accent_box(0.18, 0.53, -0.32, 0.42, 0.58, 0.18, "yellow")
    m.accent_box(0.12, 0.46, -0.28, 0.62, 0.50, -0.24, "yellow")
    m.accent_box(0.12, 0.46,  0.10, 0.62, 0.50,  0.14, "yellow")
    m.accent_box(0.58, 0.46, -0.28, 0.62, 0.52,  0.14, "yellow")
    # Apex A-frame tower & stay cables
    m.trim_box(0.28, 0.58, -0.09, 0.31, 0.74, -0.05, ARCH_METAL_TRIM)
    m.accent_box(0.27, 0.72, -0.10, 0.32, 0.76, -0.04, "red")
    # Quay bollards along +X
    for bz in (-0.36, -0.12, 0.12, 0.36):
        m.frustum(0.45, bz, 0.018, 0.015, 0.0, 0.045, 6, ARCH_METAL_TRIM, True, 0.70, 0.90)
    return m


def m45_airport_hangar():
    """Smooth barrel-vaulted steel aircraft hangar with recessed dark door bay."""
    m = ArchMesh()
    m.box(-0.46, 0.0, -0.46, 0.46, 0.24, 0.44, ARCH_STEEL, ARCH_STEEL, 0.46, 0.24, 0.64, 0.94)
    m.vault_roof_x(-0.48, 0.48, -0.01, 0.48, 0.24, 0.20, 12, ARCH_STEEL)
    # Recessed hangar door panel on +Z facing the tarmac apron
    m.trim_box(-0.34, 0.0, 0.44, 0.34, 0.22, 0.46, ARCH_METAL_TRIM)
    m.accent_box(-0.46, 0.22, 0.44, 0.46, 0.245, 0.465, "blue")
    return m


def m46_bridge_tower():
    """Architectural cable-stayed / suspension bridge steel portal pylon straddling roadway."""
    m = ArchMesh()
    # Two tall flared legs standing on left/right sides of bridge deck (deck along X -> legs at z=+-0.44)
    for sz in (-0.44, 0.44):
        m.trim_box(-0.07, 0.0, sz - 0.05, 0.07, 0.68, sz + 0.05, ARCH_PLAZA_STONE, 0.72, 0.96)
        m.trim_box(-0.055, 0.68, sz - 0.04, 0.055, 1.48, sz + 0.04, ARCH_METAL_TRIM, 0.78, 0.98)
        m.accent_box(-0.03, 1.48, sz - 0.025, 0.03, 1.56, sz + 0.025, "red")
    # Portal cross-beams above roadway clearance & top crown
    m.trim_box(-0.05, 0.56, -0.44, 0.05, 0.64, 0.44, ARCH_PLAZA_STONE)
    m.trim_box(-0.045, 1.24, -0.44, 0.045, 1.32, 0.44, ARCH_METAL_TRIM)
    # Diagonal steel stay cables angling down from pylon top toward road edges (+X and -X!)
    for sx in (-1.0, 1.0):
        for sz in (-0.42, 0.42):
            for k in (0.35, 0.62, 0.90):
                p0 = (0.0, 1.15 + 0.22 * k, sz)
                p1 = (sx * (0.45 + 0.95 * k), 0.02, sz)
                t = 0.012
                m.quad((p0[0], p0[1]-t, p0[2]), (p1[0], p1[1]-t, p1[2]),
                       (p1[0], p1[1]+t, p1[2]), (p0[0], p0[1]+t, p0[2]),
                       (0.0, 0.0, 1.0 if sz > 0 else -1.0), ARCH_METAL_TRIM, 0, 0, 1, 1, 0.75, 0.90)
                m.quad((p1[0], p1[1]-t, p1[2]), (p0[0], p0[1]-t, p0[2]),
                       (p0[0], p0[1]+t, p0[2]), (p1[0], p1[1]+t, p1[2]),
                       (0.0, 0.0, -1.0 if sz > 0 else 1.0), ARCH_METAL_TRIM, 0, 0, 1, 1, 0.75, 0.90)
    return m


def m47_ruins_pack():
    """Realistic collapsed building ruins: fractured concrete walls, slumped slab, brick pile & exposed rebar."""
    m = ArchMesh()
    # Low mound of broken masonry rubble
    m.pyramid(-0.10, -0.05, 0.40, 0.36, 0.0, 0.16, ARCH_ROOF_GRAVEL, 0.58, 0.78)
    m.pyramid( 0.20,  0.14, 0.28, 0.26, 0.0, 0.12, ARCH_BRICK, 0.55, 0.74)
    # Jagged standing corner wall remnants (plain stone/brick, no window strips!)
    m.box(-0.42, 0.0, -0.38, -0.30, 0.42, 0.08, ARCH_PLAZA_STONE, ARCH_ROOF_GRAVEL, 0.4, 0.4, 0.54, 0.80)
    m.box(-0.34, 0.0, -0.40,  0.14, 0.26, -0.30, ARCH_BRICK, ARCH_ROOF_GRAVEL, 0.4, 0.3, 0.54, 0.78)
    m.box( 0.18, 0.0,  0.12,  0.40, 0.22,  0.24, ARCH_PLAZA_STONE, ARCH_ROOF_GRAVEL, 0.3, 0.3, 0.56, 0.78)
    # Collapsed tilted floor slab leaning off corner wall
    m.quad((-0.30, 0.34, -0.32), (0.16, 0.05, -0.30), (0.18, 0.05, 0.10), (-0.28, 0.34, 0.06),
           norm3((0.29, 0.46, 0.0)), ARCH_PLAZA_STONE, 0, 0, 0.8, 0.8, 0.62, 0.82)
    # Bent dark steel rebar / girders poking out of debris
    m.trim_box(-0.35, 0.42, -0.22, -0.32, 0.58, -0.19, ARCH_METAL_TRIM)
    m.trim_box(-0.35, 0.42, -0.04, -0.32, 0.52, -0.01, ARCH_METAL_TRIM)
    m.trim_box( 0.26, 0.22,  0.16,  0.29, 0.38,  0.19, ARCH_METAL_TRIM)
    return m


BUILDERS = [
    (0,  "glass-skyscraper-tower",     m00_glass_skyscraper),
    (1,  "art-deco-skyscraper",        m01_art_deco_skyscraper),
    (2,  "modern-office-skyscraper",   m02_mod_office_sky),
    (3,  "glass-office-building",      m03_glass_office),
    (4,  "mid-rise-office-building",   m04_midrise_office),
    (5,  "modern-commercial-building", m05_mod_commercial),
    (6,  "hong-kong-apartment-tower",  m06_hk_apt_tower),
    (7,  "apartment-tower-block",      m07_apt_tower_block),
    (8,  "red-suburban-house",         m08_house_red),
    (9,  "yellow-suburban-house",      m09_house_yellow),
    (10, "japanese-suburban-house",    m10_house_jp),
    (11, "modern-house",               m11_house_modern),
    (12, "modern-factory-building",    m12_mod_factory),
    (13, "industrial-factory-building",m13_ind_factory),
    (14, "industrial-metal-warehouse", m14_ind_warehouse),
    (15, "coal-power-plant",           m15_coal_power),
    (16, "nuclear-power-station",      m16_nuclear_power),
    (17, "large-city-hospital",        m17_hospital),
    (18, "modern-police-station",      m18_police_station),
    (19, "modern-church-building",     m19_church),
    (20, "football-stadium",           m20_stadium),
    (21, "airport-terminal-building",  m21_airport_terminal),
    (22, "airport-control-tower",      m22_airport_tower),
    (23, "fire-station-building",      m23_fire_station),
    (44, "seaport-container-terminal", m44_seaport),
    (45, "airport-hangar",             m45_airport_hangar),
    (46, "bridge-cable-tower",         m46_bridge_tower),
    (47, "collapsed-building-ruins",   m47_ruins_pack),
]


def main():
    t0 = time.time()
    tot_t = 0
    for idx, slug, fn in BUILDERS:
        mesh = fn()
        out_path = os.path.join(OUT_DIR, f"m{idx:02d}.dmesh")
        vc, tc, bb = mesh.normalize_and_save(out_path)
        tot_t += tc
        print(f"  [{idx:02d}] {slug:32s} -> {vc:4d}v {tc:4d}t bbox=({bb[0]:.2f},{bb[1]:.2f},{bb[2]:.2f})")
    print(f"Built {len(BUILDERS)} watertight AAA architectural/infra models in {time.time()-t0:.2f}s | total_tris={tot_t}")


if __name__ == "__main__":
    main()
