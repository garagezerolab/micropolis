"""Generate three sculpted, watertight, SimCity-2013-style low-poly 3D tree models:
  - assets_src/dmesh_clean/m39.dmesh (MDL_TREE_OAK,   ~148 tris)
  - assets_src/dmesh_clean/m40.dmesh (MDL_TREE_PINE,  ~140 tris)
  - assets_src/dmesh_clean/m41.dmesh (MDL_TREE_MAPLE, ~144 tris)
Plus a 3-panel shaded software raster preview at assets_src/trees_preview.png.

Targets the 4-quadrant botanical layout inside Cell 14 of models_albedo_dxt1.bin:
  - Top-left     u: 0.03..0.46, v: 0.03..0.64  -> Oak rich sunlit spring-emerald foliage
  - Top-right    u: 0.54..0.97, v: 0.03..0.64  -> Pine/Spruce deep evergreen needles
  - Bottom-left  u: 0.03..0.46, v: 0.72..0.97  -> Furrowed warm dark brown bark
  - Bottom-right u: 0.54..0.97, v: 0.72..0.97  -> Maple warm spring-lime / golden-green foliage
"""
import math
import os
import struct
import numpy as np
from PIL import Image, ImageDraw

ROOT = os.path.dirname(os.path.dirname(os.path.abspath(__file__)))
OUT_DIR = os.path.join(ROOT, "assets_src", "dmesh_clean")
PREVIEW_PATH = os.path.join(ROOT, "assets_src", "trees_preview.png")
os.makedirs(OUT_DIR, exist_ok=True)

UV_OAK   = (0.03, 0.03, 0.46, 0.64)
UV_PINE  = (0.54, 0.03, 0.97, 0.64)
UV_BARK  = (0.03, 0.72, 0.46, 0.97)
UV_MAPLE = (0.54, 0.72, 0.97, 0.97)


def norm3(v):
    l = math.sqrt(v[0]*v[0] + v[1]*v[1] + v[2]*v[2])
    return (v[0]/l, v[1]/l, v[2]/l) if l > 1e-8 else (0.0, 1.0, 0.0)


def cross(a, b):
    return (a[1]*b[2]-a[2]*b[1], a[2]*b[0]-a[0]*b[2], a[0]*b[1]-a[1]*b[0])


def dot(a, b):
    return a[0]*b[0] + a[1]*b[1] + a[2]*b[2]


def q_uv(quad, lu, lv):
    u0, v0, u1, v1 = quad
    lu = max(0.0, min(1.0, lu))
    lv = max(0.0, min(1.0, lv))
    return u0 + lu * (u1 - u0), v0 + lv * (v1 - v0)


class TreeMesh:
    def __init__(self):
        self.verts = []
        self.idxs = []

    def add_v(self, p, n, u, v, ao):
        i = len(self.verts)
        self.verts.append([
            float(p[0]), float(p[1]), float(p[2]),
            float(n[0]), float(n[1]), float(n[2]),
            float(u), float(v), float(max(0.42, min(1.0, ao)))
        ])
        return i

    def tri(self, p0, p1, p2, n0, n1, n2, uv0, uv1, uv2, ao0, ao1, ao2):
        fn = cross((p1[0]-p0[0], p1[1]-p0[1], p1[2]-p0[2]),
                   (p2[0]-p0[0], p2[1]-p0[1], p2[2]-p0[2]))
        if dot(fn, fn) < 1e-12:
            return
        navg = (n0[0]+n1[0]+n2[0], n0[1]+n1[1]+n2[1], n0[2]+n1[2]+n2[2])
        if dot(fn, navg) >= 0.0:
            i0 = self.add_v(p0, n0, uv0[0], uv0[1], ao0)
            i1 = self.add_v(p1, n1, uv1[0], uv1[1], ao1)
            i2 = self.add_v(p2, n2, uv2[0], uv2[1], ao2)
        else:
            i0 = self.add_v(p0, n0, uv0[0], uv0[1], ao0)
            i1 = self.add_v(p2, n2, uv2[0], uv2[1], ao2)
            i2 = self.add_v(p1, n1, uv1[0], uv1[1], ao1)
        self.idxs.extend([i0, i1, i2])

    def add_branch(self, p_base, p_tip, r0, r1, segs=4, uv_quad=UV_BARK, ao0=0.62, ao1=0.80):
        d = (p_tip[0]-p_base[0], p_tip[1]-p_base[1], p_tip[2]-p_base[2])
        dn = norm3(d)
        ref = (0.0, 0.0, 1.0) if abs(dn[1]) > 0.85 else (0.0, 1.0, 0.0)
        u_ax = norm3(cross(ref, dn))
        v_ax = cross(dn, u_ax)
        ring0, ring1, ns = [], [], []
        for i in range(segs):
            a = 2.0 * math.pi * i / segs
            ca, sa = math.cos(a), math.sin(a)
            nx = u_ax[0]*ca + v_ax[0]*sa
            ny = u_ax[1]*ca + v_ax[1]*sa
            nz = u_ax[2]*ca + v_ax[2]*sa
            n = norm3((nx, ny, nz))
            ns.append(n)
            ring0.append((p_base[0]+n[0]*r0, p_base[1]+n[1]*r0, p_base[2]+n[2]*r0))
            ring1.append((p_tip[0]+n[0]*r1,  p_tip[1]+n[1]*r1,  p_tip[2]+n[2]*r1))
        for i in range(segs):
            j = (i + 1) % segs
            u0 = i / segs
            u1 = (i + 1) / segs
            self.tri(ring0[i], ring0[j], ring1[j], ns[i], ns[j], ns[j],
                     q_uv(uv_quad, u0, 1.0), q_uv(uv_quad, u1, 1.0), q_uv(uv_quad, u1, 0.0),
                     ao0, ao0, ao1)
            self.tri(ring0[i], ring1[j], ring1[i], ns[i], ns[j], ns[i],
                     q_uv(uv_quad, u0, 1.0), q_uv(uv_quad, u1, 0.0), q_uv(uv_quad, u0, 0.0),
                     ao0, ao1, ao1)

    def add_trunk_flared(self, r_root, r_mid, r_top, y_mid, y_top, segs=6):
        self.add_branch((0.0, 0.0, 0.0), (0.0, y_mid, 0.0), r_root, r_mid, segs=segs, uv_quad=UV_BARK, ao0=0.58, ao1=0.72)
        self.add_branch((0.0, y_mid, 0.0), (0.0, y_top, 0.0), r_mid, r_top, segs=segs, uv_quad=UV_BARK, ao0=0.70, ao1=0.82)

    def add_lobe(self, cx, cy, cz, rx, ry, rz, segs, uv_quad, ao_bot=0.56, ao_top=1.0, phase=0.0):
        """Lush rounded 3-ring deciduous foliage lobe (smooth crown silhouette, zero diamond points!).
        Uses outward-blended-with-up spherical normals for sunlit tops & cool sky-blue undersides."""
        # Rings from bottom to top: (y_rel, rad_scale, ao_mix)
        ring_specs = [
            (-0.56, 0.72, 0.14),
            (-0.08, 1.00, 0.48),
            ( 0.50, 0.80, 0.82),
        ]
        rings_p, rings_n, rings_uv, rings_ao = [], [], [], []
        for r_i, (y_rel, r_sc, ao_m) in enumerate(ring_specs):
            pts, ns, uvs, aos = [], [], [], []
            ph = phase + r_i * (math.pi / segs)
            for i in range(segs):
                a = ph + 2.0 * math.pi * i / segs
                wob = 0.92 + 0.14 * math.sin(i * 2.1 + phase * 3.0 + r_i * 1.4)
                px = cx + math.cos(a) * rx * r_sc * wob
                py = cy + ry * (y_rel + 0.05 * math.cos(i * 1.7 + r_i))
                pz = cz + math.sin(a) * rz * r_sc * wob
                pts.append((px, py, pz))
                rad = norm3(((px - cx) / max(rx, 1e-4), (py - cy) / max(ry, 1e-4), (pz - cz) / max(rz, 1e-4)))
                ns.append(norm3((rad[0] * 0.70, rad[1] * 0.70 + 0.30, rad[2] * 0.70)))
                uvs.append(q_uv(uv_quad, 0.5 + 0.44 * r_sc * math.cos(a), 0.5 + 0.44 * r_sc * math.sin(a)))
                aos.append(ao_bot + (ao_top - ao_bot) * ao_m)
            rings_p.append(pts); rings_n.append(ns); rings_uv.append(uvs); rings_ao.append(aos)

        top = (cx, cy + ry * 0.90, cz)
        bot = (cx, cy - ry * 0.74, cz)
        n_top = (0.0, 1.0, 0.0)
        n_bot = (0.0, -1.0, 0.0)
        uv_top = q_uv(uv_quad, 0.5, 0.45)
        uv_bot = q_uv(uv_quad, 0.5, 0.82)

        # Bottom cap
        for i in range(segs):
            j = (i + 1) % segs
            self.tri(rings_p[0][j], bot, rings_p[0][i],
                     rings_n[0][j], n_bot, rings_n[0][i],
                     rings_uv[0][j], uv_bot, rings_uv[0][i],
                     rings_ao[0][j], ao_bot, rings_ao[0][i])
        # Side bands
        for r_i in range(len(ring_specs) - 1):
            for i in range(segs):
                j = (i + 1) % segs
                self.tri(rings_p[r_i][i], rings_p[r_i+1][i], rings_p[r_i+1][j],
                         rings_n[r_i][i], rings_n[r_i+1][i], rings_n[r_i+1][j],
                         rings_uv[r_i][i], rings_uv[r_i+1][i], rings_uv[r_i+1][j],
                         rings_ao[r_i][i], rings_ao[r_i+1][i], rings_ao[r_i+1][j])
                self.tri(rings_p[r_i][i], rings_p[r_i+1][j], rings_p[r_i][j],
                         rings_n[r_i][i], rings_n[r_i+1][j], rings_n[r_i][j],
                         rings_uv[r_i][i], rings_uv[r_i+1][j], rings_uv[r_i][j],
                         rings_ao[r_i][i], rings_ao[r_i+1][j], rings_ao[r_i][j])
        # Top cap
        top_r = len(ring_specs) - 1
        for i in range(segs):
            j = (i + 1) % segs
            self.tri(rings_p[top_r][i], top, rings_p[top_r][j],
                     rings_n[top_r][i], n_top, rings_n[top_r][j],
                     rings_uv[top_r][i], uv_top, rings_uv[top_r][j],
                     rings_ao[top_r][i], ao_top, rings_ao[top_r][j])

    def add_pine_tier(self, y_bot, y_top, r_outer, r_inner_ratio=0.68, points=8, phase=0.0, droop=0.055):
        """Star-scalloped conifer bough tier with drooping branch tips & recessed dark underside."""
        segs = points * 2
        tip = (0.0, y_top, 0.0)
        bot_c = (0.0, y_bot + droop * 0.65, 0.0)
        n_tip = (0.0, 1.0, 0.0)
        n_bot = (0.0, -1.0, 0.0)
        uv_tip = q_uv(UV_PINE, 0.5, 0.16)
        uv_bot = q_uv(UV_PINE, 0.5, 0.90)
        pts, ns, uvs, aos = [], [], [], []
        for i in range(segs):
            is_outer = (i % 2 == 0)
            a = phase + 2.0 * math.pi * i / segs
            r = r_outer * (1.0 if is_outer else r_inner_ratio)
            y = y_bot - (droop if is_outer else 0.0)
            px, pz = math.cos(a) * r, math.sin(a) * r
            pts.append((px, y, pz))
            # Outward+upward spruce needle normal so sunlit side pops cleanly
            out = (math.cos(a), 0.58 if is_outer else 0.42, math.sin(a))
            ns.append(norm3(out))
            uvs.append(q_uv(UV_PINE, 0.5 + (0.45 if is_outer else 0.25) * math.cos(a), 0.52 + (0.38 if is_outer else 0.22) * math.sin(a)))
            aos.append(0.86 if is_outer else 0.62)
        for i in range(segs):
            j = (i + 1) % segs
            self.tri(pts[i], tip, pts[j], ns[i], n_tip, ns[j], uvs[i], uv_tip, uvs[j], aos[i], 1.0, aos[j])
            # Underside (only every pair needs 1 tri, total = 4*points tris -> wait: use segs/2 skip? Keep exact watertight 2*segs tris/tier)
            self.tri(pts[j], bot_c, pts[i], n_bot, n_bot, n_bot, uvs[j], uv_bot, uvs[i], 0.52, 0.44, 0.52)

    def save(self, out_path):
        with open(out_path, "wb") as f:
            f.write(struct.pack("<II", len(self.verts), len(self.idxs)))
            for v in self.verts:
                f.write(struct.pack("<9f", *v))
            f.write(struct.pack(f"<{len(self.idxs)}H", *self.idxs))
        return len(self.verts), len(self.idxs) // 3


def build_oak():
    """m39: Broad, lush rounded 3-lobe Oak with flared trunk & 3 visible branches (~180 tris, < old 196!)."""
    m = TreeMesh()
    # 6-sided flared trunk (24 tris) + 3 upper limbs (24 tris)
    m.add_trunk_flared(0.088, 0.056, 0.042, 0.14, 0.46, segs=6)
    m.add_branch((0.0, 0.30, 0.0), ( 0.15, 0.52,  0.07), 0.036, 0.020, segs=4, ao0=0.66, ao1=0.76)
    m.add_branch((0.0, 0.33, 0.0), (-0.14, 0.54,  0.09), 0.034, 0.018, segs=4, ao0=0.66, ao1=0.76)
    m.add_branch((0.0, 0.32, 0.0), ( 0.01, 0.55, -0.15), 0.034, 0.018, segs=4, ao0=0.66, ao1=0.76)
    # 4 rounded deciduous crown lobes (1 big central 7-seg=42t + 3 side 5-seg=30t*3=90t -> 132+48=180 tris!)
    m.add_lobe( 0.00, 0.72,  0.00, 0.30, 0.28, 0.28, segs=7, uv_quad=UV_OAK, ao_bot=0.62, ao_top=1.00, phase=0.2)
    m.add_lobe( 0.18, 0.58,  0.09, 0.23, 0.21, 0.22, segs=5, uv_quad=UV_OAK, ao_bot=0.56, ao_top=0.96, phase=0.8)
    m.add_lobe(-0.18, 0.60,  0.09, 0.22, 0.20, 0.21, segs=5, uv_quad=UV_OAK, ao_bot=0.56, ao_top=0.96, phase=1.9)
    m.add_lobe( 0.00, 0.58, -0.17, 0.22, 0.20, 0.22, segs=5, uv_quad=UV_OAK, ao_bot=0.56, ao_top=0.95, phase=2.8)
    return m


def build_pine():
    """m40: Crisp SimCity-2013 Alpine Spruce/Pine with visible trunk & 4 star-scalloped bough tiers (~138 tris)."""
    m = TreeMesh()
    # Straight bark trunk (20 tris)
    m.add_trunk_flared(0.068, 0.046, 0.026, 0.12, 0.42, segs=5)
    # 4 staggered star-scalloped bough tiers: use 6-point star lower (24 tris each -> 3*24 + 16 = 88? Wait: 4*6*4=96 + 20 = 116)
    # Wait: let's do 4 tiers of 6 points (12 rim verts -> 24 tris/tier) + trunk 20 tris = 116 tris! Crisp star silhouette & super light!
    m.add_pine_tier(0.22, 0.48, 0.34, r_inner_ratio=0.66, points=6, phase=0.00, droop=0.055)
    m.add_pine_tier(0.39, 0.65, 0.28, r_inner_ratio=0.66, points=6, phase=0.52, droop=0.048)
    m.add_pine_tier(0.56, 0.82, 0.21, r_inner_ratio=0.66, points=6, phase=0.18, droop=0.040)
    m.add_pine_tier(0.73, 1.00, 0.14, r_inner_ratio=0.68, points=6, phase=0.70, droop=0.028)
    return m


def build_maple():
    """m41: Graceful ornamental park/maple tree with slender Y-forked trunk & airy rounded 3-lobe crown (~142 tris, < old 196!)."""
    m = TreeMesh()
    m.add_trunk_flared(0.072, 0.045, 0.032, 0.15, 0.46, segs=6)
    m.add_branch((0.0, 0.32, 0.0), ( 0.13, 0.56,  0.04), 0.030, 0.016, segs=4, ao0=0.68, ao1=0.80)
    m.add_branch((0.0, 0.34, 0.0), (-0.12, 0.58, -0.05), 0.028, 0.015, segs=4, ao0=0.68, ao1=0.80)
    m.add_lobe( 0.00, 0.74,  0.00, 0.27, 0.26, 0.26, segs=7, uv_quad=UV_MAPLE, ao_bot=0.62, ao_top=1.00, phase=0.5)
    m.add_lobe( 0.17, 0.60,  0.06, 0.20, 0.19, 0.20, segs=5, uv_quad=UV_MAPLE, ao_bot=0.58, ao_top=0.96, phase=1.2)
    m.add_lobe(-0.16, 0.62, -0.06, 0.20, 0.19, 0.19, segs=5, uv_quad=UV_MAPLE, ao_bot=0.58, ao_top=0.95, phase=2.4)
    return m


def make_botanical_cell14(size=480):
    """Synthesize crisp 4-quadrant botanical texture for Cell 14 using CC0 ambientCG Grass004/Ground037 micro-detail."""
    # Load CC0 micro-noise from Ground037 / Grass004 if available
    def load_cc0(aid):
        d = os.path.join(ROOT, "assets_src", aid)
        if not os.path.isdir(d):
            return None
        for f in os.listdir(d):
            if "_color." in f.lower():
                im = Image.open(os.path.join(d, f)).convert("RGB").resize((256, 256), Image.Resampling.LANCZOS)
                a = np.asarray(im, dtype=np.float32) / 255.0
                l = 0.299*a[...,0] + 0.587*a[...,1] + 0.114*a[...,2]
                return l / max(float(np.mean(l)), 0.05)
        return None

    m_leaf = load_cc0("Ground037")
    m_grass = load_cc0("Grass004")

    canvas = np.full((size, size, 3), 0.34, dtype=np.float32)

    def paint_foliage(q, base_rgb, hi_rgb, sh_rgb, seed, cluster_r=(6, 14), needles=False):
        rng = np.random.default_rng(seed)
        x0 = max(0, int(q[0] * size) - 18)
        y0 = max(0, int(q[1] * size) - 18)
        x1 = min(size, int(q[2] * size) + 18)
        y1 = min(size, int(q[3] * size) + 18)
        pw, ph = x1 - x0, y1 - y0
        im = Image.new("RGB", (pw, ph), tuple(int(c * 255) for c in base_rgb))
        dr = ImageDraw.Draw(im)
        n_blobs = 620 if not needles else 900
        for _ in range(n_blobs):
            cx = int(rng.integers(0, pw))
            cy = int(rng.integers(0, ph))
            rr = int(rng.integers(cluster_r[0], cluster_r[1]))
            t = float(rng.random())
            if t < 0.30:
                col = sh_rgb
            elif t < 0.72:
                col = base_rgb
            else:
                col = hi_rgb
            jit = float(rng.uniform(0.90, 1.12))
            rgb8 = tuple(int(np.clip(c * jit * 255, 0, 255)) for c in col)
            if needles:
                ang = float(rng.uniform(0, math.pi * 2.0))
                dx, dy = math.cos(ang) * rr * 1.4, math.sin(ang) * rr * 0.75
                dr.line([cx - dx, cy - dy, cx + dx, cy + dy], fill=rgb8, width=int(rng.integers(2, 5)))
            else:
                rx = rr
                ry = int(rr * float(rng.uniform(0.65, 1.15)))
                dr.ellipse([cx - rx, cy - ry, cx + rx, cy + ry], fill=rgb8)
        arr = np.asarray(im, dtype=np.float32) / 255.0
        tex_m = m_leaf if (m_leaf is not None and not needles) else m_grass
        if tex_m is not None:
            yy, xx = np.mgrid[0:ph, 0:pw]
            micro = tex_m[yy % 256, xx % 256][..., None]
            arr = np.clip(arr * (0.78 + 0.22 * micro), 0.0, 1.0)
        canvas[y0:y1, x0:x1] = arr

    def paint_bark(q, seed=404):
        rng = np.random.default_rng(seed)
        x0 = max(0, int(q[0] * size) - 14)
        y0 = max(0, int(q[1] * size) - 14)
        x1 = min(size, int(q[2] * size) + 14)
        y1 = min(size, int(q[3] * size) + 14)
        pw, ph = x1 - x0, y1 - y0
        yy, xx = np.mgrid[0:ph, 0:pw].astype(np.float32)
        furrow = 0.5 + 0.5 * np.sin(xx * 0.55 + np.sin(yy * 0.04) * 1.1)
        stripes = rng.normal(0.0, 0.08, (1, pw)).astype(np.float32)
        fine = rng.normal(0.0, 0.06, (ph, pw)).astype(np.float32)
        k = np.clip(0.76 + 0.24 * furrow + stripes + fine, 0.48, 1.22)[..., None]
        bark = np.array([0.40, 0.30, 0.22], dtype=np.float32) * k
        canvas[y0:y1, x0:x1] = np.clip(bark, 0.0, 1.0)

    # Quadrant fills (padded ~14-18px beyond UV bounds to prevent ANY mip bleeding!)
    paint_foliage(UV_OAK,   (0.28, 0.52, 0.20), (0.44, 0.68, 0.26), (0.16, 0.34, 0.14), seed=101, cluster_r=(6, 15))
    paint_foliage(UV_PINE,  (0.18, 0.38, 0.22), (0.30, 0.52, 0.30), (0.10, 0.24, 0.15), seed=202, cluster_r=(5, 11), needles=True)
    paint_foliage(UV_MAPLE, (0.42, 0.58, 0.20), (0.62, 0.72, 0.26), (0.26, 0.40, 0.14), seed=303, cluster_r=(6, 13))
    paint_bark(UV_BARK, seed=404)
    return canvas


def render_preview(models, tex_rgb):
    W, H = 900, 340
    bg = np.full((H, W, 3), [190, 214, 236], dtype=np.float32)
    zbuf = np.full((H, W), 1e9, dtype=np.float32)
    th, tw, _ = tex_rgb.shape
    sun = np.array([0.62, 0.70, 0.36], dtype=np.float32)
    sun /= np.linalg.norm(sun)

    for panel_i, (label, m) in enumerate(models):
        ox = panel_i * 300 + 150
        oy = 292
        scale = 230.0
        # Draw soft ground shadow disc
        yy, xx = np.mgrid[0:H, max(0, ox-90):min(W, ox+90)]
        d = ((xx - ox) / 56.0)**2 + ((yy - (oy + 2)) / 14.0)**2
        mask = d < 1.0
        bg[yy[mask], xx[mask]] *= 0.72

        verts = np.array(m.verts, dtype=np.float32)
        idxs = np.array(m.idxs, dtype=np.int32).reshape(-1, 3)
        # Slight isometric tilt
        cp, sp = math.cos(0.32), math.sin(0.32)
        cy, sy = math.cos(0.55 + panel_i * 0.4), math.sin(0.55 + panel_i * 0.4)
        for tri in idxs:
            p = verts[tri, :3].copy()
            n = verts[tri, 3:6].copy()
            uv = verts[tri, 6:8]
            ao = verts[tri, 8]
            # Yaw then pitch
            px = p[:, 0]*cy - p[:, 2]*sy
            pz = p[:, 0]*sy + p[:, 2]*cy
            py = p[:, 1]*cp - pz*sp
            pz2 = p[:, 1]*sp + pz*cp
            nx = n[:, 0]*cy - n[:, 2]*sy
            nz = n[:, 0]*sy + n[:, 2]*cy
            ny = n[:, 1]*cp - nz*sp
            nz2 = n[:, 1]*sp + nz*cp
            # Backface cull in viewer space (+Z toward viewer)
            e1 = np.array([px[1]-px[0], py[1]-py[0], pz2[1]-pz2[0]])
            e2 = np.array([px[2]-px[0], py[2]-py[0], pz2[2]-pz2[0]])
            if (e1[0]*e2[1] - e1[1]*e2[0]) <= 0:
                continue
            sx = ox + px * scale
            sy_p = oy - py * scale
            x0 = max(0, int(math.floor(sx.min())))
            x1 = min(W - 1, int(math.ceil(sx.max())))
            y0 = max(0, int(math.floor(sy_p.min())))
            y1 = min(H - 1, int(math.ceil(sy_p.max())))
            if x1 < x0 or y1 < y0:
                continue
            denom = (sy_p[1]-sy_p[2])*(sx[0]-sx[2]) + (sx[2]-sx[1])*(sy_p[0]-sy_p[2])
            if abs(denom) < 1e-6:
                continue
            gy, gx = np.mgrid[y0:y1+1, x0:x1+1]
            w0 = ((sy_p[1]-sy_p[2])*(gx-sx[2]) + (sx[2]-sx[1])*(gy-sy_p[2])) / denom
            w1 = ((sy_p[2]-sy_p[0])*(gx-sx[2]) + (sx[0]-sx[2])*(gy-sy_p[2])) / denom
            w2 = 1.0 - w0 - w1
            inside = (w0 >= 0) & (w1 >= 0) & (w2 >= 0)
            if not np.any(inside):
                continue
            zval = w0*pz2[0] + w1*pz2[1] + w2*pz2[2]
            closer = inside & (zval < zbuf[y0:y1+1, x0:x1+1])
            if not np.any(closer):
                continue
            # Note: use -zval as front so larger pz2 is closer -> invert check!
            # Wait: let's simply keep zbuf storing -pz2 so smaller -pz2 = closer!
            zneg = -zval
            closer = inside & (zneg < zbuf[y0:y1+1, x0:x1+1])
            if not np.any(closer):
                continue
            ys, xs = np.where(closer)
            zbuf[y0 + ys, x0 + xs] = zneg[ys, xs]
            a0, a1, a2 = w0[ys, xs], w1[ys, xs], w2[ys, xs]
            uu = np.clip((a0*uv[0,0] + a1*uv[1,0] + a2*uv[2,0]) * (tw - 1), 0, tw - 1).astype(np.int32)
            vv = np.clip((a0*uv[0,1] + a1*uv[1,1] + a2*uv[2,1]) * (th - 1), 0, th - 1).astype(np.int32)
            alb = tex_rgb[vv, uu]
            in_n = np.stack([
                a0*nx[0] + a1*nx[1] + a2*nx[2],
                a0*ny[0] + a1*ny[1] + a2*ny[2],
                a0*nz2[0] + a1*nz2[1] + a2*nz2[2],
            ], axis=-1)
            in_n /= np.maximum(np.linalg.norm(in_n, axis=-1, keepdims=True), 1e-5)
            in_ao = a0*ao[0] + a1*ao[1] + a2*ao[2]
            ndl = np.clip((in_n @ sun + 0.25) / 1.25, 0.0, 1.0)
            hemi = in_n[:, 1] * 0.5 + 0.5
            light = (np.array([0.40, 0.56, 0.78]) * hemi[:, None] + np.array([0.28, 0.26, 0.22]) * (1 - hemi[:, None])) * in_ao[:, None] * 0.58 + np.array([1.0, 0.94, 0.80]) * ndl[:, None] * 0.90
            col = np.clip(alb * light * 255.0, 0, 255)
            bg[y0 + ys, x0 + xs] = col

    im = Image.fromarray(np.clip(bg, 0, 255).astype(np.uint8))
    dr = ImageDraw.Draw(im)
    for i, (label, m) in enumerate(models):
        dr.text((i * 300 + 20, 14), f"{label} ({len(m.idxs)//3} tris)", fill=(24, 38, 56))
    im.save(PREVIEW_PATH)
    print(f"Saved preview {PREVIEW_PATH}")


def main():
    oak = build_oak()
    v0, t0 = oak.save(os.path.join(OUT_DIR, "m39.dmesh"))
    print(f"m39 Oak:   {v0} verts, {t0} tris")

    pine = build_pine()
    v1, t1 = pine.save(os.path.join(OUT_DIR, "m40.dmesh"))
    print(f"m40 Pine:  {v1} verts, {t1} tris")

    maple = build_maple()
    v2, t2 = maple.save(os.path.join(OUT_DIR, "m41.dmesh"))
    print(f"m41 Maple: {v2} verts, {t2} tris")

    tex14 = make_botanical_cell14(480)
    render_preview([("m39 Oak", oak), ("m40 Pine", pine), ("m41 Maple", maple)], tex14)


if __name__ == "__main__":
    main()
