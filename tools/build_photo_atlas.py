"""
Micropolis 360 - Photorealistic CC0 PBR Atlas & Xbox 360 DXT5/DXN Compiler
Builds:
  - src/generated/photo_albedo_dxt5.bin  (2048x2048 XSDK_FORMAT_DXT5, 6 cell-isolated mips, BE 16-bit words)
  - src/generated/photo_normal_dxn.bin   (1024x1024 XSDK_FORMAT_DXN / BC5, 5 cell-isolated mips, BE 16-bit words)
  - assets_src/atlas_albedo_preview.png  (2048x2048 RGBA for visual inspection & host previewer)
  - assets_src/atlas_normal_preview.png  (1024x1024 RGB normal map for visual inspection & host previewer)
  - assets_src/atlas_albedo_rgba.bin     (1024x1024 RGBA raw for fast host previewer loading)
  - assets_src/atlas_normal_rgb.bin      (1024x1024 RGB raw for fast host previewer loading)
All source textures are 100% CC0 public domain from ambientCG.com.
"""
import os, struct, time
import numpy as np
from PIL import Image, ImageDraw

ROOT = r"C:\Users\iz2rp\.gemini\antigravity\scratch\micropolis-xbox360"
SRC_DIR = os.path.join(ROOT, "assets_src")
GEN_DIR = os.path.join(ROOT, "src", "generated")
os.makedirs(GEN_DIR, exist_ok=True)

GRID = 4
CS_ALB = 512           # 4 * 512 = 2048
CS_NRM = 256           # 4 * 256 = 1024
ALB_MIPS = 6           # 2048 -> 1024 -> 512 -> 256 -> 128 -> 64 (16px/cell)
NRM_MIPS = 5           # 1024 -> 512 -> 256 -> 128 -> 64 (16px/cell)

def find_map(aid, key):
    d = os.path.join(SRC_DIR, aid)
    for f in os.listdir(d):
        if key in f.lower():
            return os.path.join(d, f)
    return None

def load_rgb(aid, size, key="_color.", rotate=0):
    p = find_map(aid, key)
    if p is None:
        return None
    im = Image.open(p).convert("RGB")
    if im.size != (size, size):
        im = im.resize((size, size), Image.Resampling.LANCZOS)
    if rotate:
        im = im.rotate(rotate, expand=False)
    return np.asarray(im, dtype=np.float32) / 255.0

def load_gray(aid, size, key="_ambientocclusion.", rotate=0):
    p = find_map(aid, key)
    if p is None:
        return np.ones((size, size), dtype=np.float32)
    im = Image.open(p).convert("L")
    if im.size != (size, size):
        im = im.resize((size, size), Image.Resampling.LANCZOS)
    if rotate:
        im = im.rotate(rotate, expand=False)
    return np.asarray(im, dtype=np.float32) / 255.0

def load_normal(aid, size, rotate=0, strength=1.0):
    arr = load_rgb(aid, size, "_normalgl.", rotate=rotate)
    if arr is None:
        out = np.zeros((size, size, 3), dtype=np.float32)
        out[..., 2] = 1.0
        return out
    n = arr * 2.0 - 1.0
    if rotate == 90:
        n = np.stack([-n[..., 1], n[..., 0], n[..., 2]], axis=-1)
    n[..., 0] *= strength
    n[..., 1] *= strength
    ln = np.maximum(np.linalg.norm(n, axis=-1, keepdims=True), 1e-5)
    return n / ln

def normalize_neutral(rgb, target_mean=0.84, desat=0.0):
    """Adjust brightness/saturation so vertex tints multiply naturally without over-darkening."""
    luma = 0.299 * rgb[..., 0] + 0.587 * rgb[..., 1] + 0.114 * rgb[..., 2]
    if desat > 0.0:
        rgb = rgb * (1.0 - desat) + luma[..., None] * desat
    cur_mean = float(np.mean(luma))
    if cur_mean > 0.01:
        rgb = rgb * (target_mean / cur_mean)
    return np.clip(rgb, 0.0, 1.0)

def apply_ao(rgb, ao, strength=0.35):
    return np.clip(rgb * (1.0 - strength + strength * ao[..., None]), 0.0, 1.0)

def flat_normal(size):
    n = np.zeros((size, size, 3), dtype=np.float32)
    n[..., 2] = 1.0
    return n

def make_glass_mask_from_luma_and_sat(rgb, dark_thresh=0.52):
    """Auto-detect architectural glass panes vs frames/mullions (low alpha = reflective/emissive glass)."""
    luma = 0.299 * rgb[..., 0] + 0.587 * rgb[..., 1] + 0.114 * rgb[..., 2]
    # Soft ramp: dark panes -> alpha ~0.10, bright mullions/spandrels -> alpha 1.0
    a = np.clip((luma - (dark_thresh - 0.16)) / 0.18, 0.08, 1.0)
    return a

def tile_2x2(arr):
    """Tile a square texture 2x2 and downsample back to same size for realistic urban scale."""
    h, w = arr.shape[:2]
    if arr.ndim == 3:
        big = np.tile(arr, (2, 2, 1))
        im = Image.fromarray(np.clip(big * 255.0, 0, 255).astype(np.uint8)).resize((w, h), Image.Resampling.LANCZOS)
        return np.asarray(im, dtype=np.float32) / 255.0
    big = np.tile(arr, (2, 2))
    im = Image.fromarray(np.clip(big * 255.0, 0, 255).astype(np.uint8)).resize((w, h), Image.Resampling.LANCZOS)
    return np.asarray(im, dtype=np.float32) / 255.0

def tile_2x2_normal(n):
    enc = np.clip(n * 0.5 + 0.5, 0.0, 1.0)
    t = tile_2x2(enc) * 2.0 - 1.0
    ln = np.maximum(np.linalg.norm(t, axis=-1, keepdims=True), 1e-5)
    return t / ln

def make_water_normal(size):
    """Natural isotropic multi-octave tileable water ripple normal map (zero diagonal plaid artifacts)."""
    rng = np.random.default_rng(77)
    h = np.zeros((size, size), dtype=np.float32)
    yy, xx = np.mgrid[0:size, 0:size].astype(np.float32) / size * (2.0 * np.pi)
    for freq, amp in [(2, 0.30), (3, 0.24), (5, 0.16), (8, 0.11), (13, 0.07), (21, 0.04)]:
        for _ in range(4):
            kx = int(rng.integers(-freq, freq + 1))
            ky = int(rng.integers(-freq, freq + 1))
            if kx == 0 and ky == 0:
                kx = 1
            ph = float(rng.uniform(0.0, 2.0 * np.pi))
            h += np.sin(xx * kx + yy * ky + ph) * (amp * 0.35)
    dx = np.roll(h, -1, axis=1) - np.roll(h, 1, axis=1)
    dy = np.roll(h, -1, axis=0) - np.roll(h, 1, axis=0)
    n = np.stack([-dx * 2.2, -dy * 2.2, np.ones_like(h)], axis=-1)
    return n / np.maximum(np.linalg.norm(n, axis=-1, keepdims=True), 1e-5)

def build_cells():
    alb_atlas = np.ones((GRID * CS_ALB, GRID * CS_ALB, 4), dtype=np.float32)
    nrm_atlas = np.zeros((GRID * CS_NRM, GRID * CS_NRM, 3), dtype=np.float32)
    nrm_atlas[..., 2] = 1.0

    def put(cell, rgb, alpha, nrm):
        cx, cy = cell & 3, cell >> 2
        if rgb.shape[0] != CS_ALB:
            rgb = np.asarray(Image.fromarray(np.clip(rgb * 255, 0, 255).astype(np.uint8)).resize((CS_ALB, CS_ALB), Image.Resampling.LANCZOS), dtype=np.float32) / 255.0
        if alpha is None:
            alpha = np.ones((CS_ALB, CS_ALB), dtype=np.float32)
        if nrm.shape[0] != CS_NRM:
            enc = np.clip(nrm * 0.5 + 0.5, 0.0, 1.0)
            enc = np.asarray(Image.fromarray((enc * 255).astype(np.uint8)).resize((CS_NRM, CS_NRM), Image.Resampling.LANCZOS), dtype=np.float32) / 255.0
            nrm = enc * 2.0 - 1.0
            nrm /= np.maximum(np.linalg.norm(nrm, axis=-1, keepdims=True), 1e-5)
        alb_atlas[cy*CS_ALB:(cy+1)*CS_ALB, cx*CS_ALB:(cx+1)*CS_ALB, :3] = np.clip(rgb, 0.0, 1.0)
        alb_atlas[cy*CS_ALB:(cy+1)*CS_ALB, cx*CS_ALB:(cx+1)*CS_ALB, 3] = np.clip(alpha, 0.0, 1.0)
        nrm_atlas[cy*CS_NRM:(cy+1)*CS_NRM, cx*CS_NRM:(cx+1)*CS_NRM] = nrm

    # 0: CELL_WHITE - real weathered plaster/concrete (neutral brightness for clean architectural vertex tinting)
    c = apply_ao(load_rgb("Plaster001", CS_ALB), load_gray("Plaster001", CS_ALB), 0.30)
    put(0, normalize_neutral(c, 0.88, desat=0.25), None, load_normal("Plaster001", CS_NRM, strength=0.75))

    # 1: CELL_GRASS - real aerial meadow grass (slightly cooled & neutralized from yellow-green)
    c = apply_ao(load_rgb("Grass004", CS_ALB), load_gray("Grass004", CS_ALB), 0.35)
    c = tile_2x2(c)
    c = normalize_neutral(c, 0.72, desat=0.14)
    c = np.clip(c * np.array([0.84, 1.02, 0.88], dtype=np.float32), 0.0, 1.0)
    put(1, c, None, tile_2x2_normal(load_normal("Grass004", CS_NRM, strength=0.85)))

    # 2: CELL_SAND - real coastal sand / riverbank earth
    c = apply_ao(load_rgb("Ground054", CS_ALB), load_gray("Ground054", CS_ALB), 0.35)
    put(2, normalize_neutral(c, 0.82, desat=0.05), None, load_normal("Ground054", CS_NRM, strength=0.90))

    # 3: CELL_FOLIAGE - real mossy organic leaf canopy
    c = apply_ao(load_rgb("Ground037", CS_ALB), load_gray("Ground037", CS_ALB), 0.42)
    c = tile_2x2(c)
    put(3, normalize_neutral(c, 0.78, desat=0.08), None, tile_2x2_normal(load_normal("Ground037", CS_NRM, strength=1.10)))

    # 4: CELL_ASPHALT - real weathered asphalt aggregate with subtle micro-detail
    c = apply_ao(load_rgb("Asphalt025A", CS_ALB), load_gray("Asphalt025A", CS_ALB), 0.30)
    c2 = load_rgb("Asphalt033", CS_ALB)
    c = c * 0.70 + c2 * 0.30
    # Slight organic aggregate modulation (never harsh artificial stripes)
    rng = np.random.default_rng(42)
    grain = rng.normal(0.0, 0.03, (CS_ALB, CS_ALB, 1)).astype(np.float32)
    c = np.clip(normalize_neutral(c, 0.72, desat=0.35) + grain, 0.0, 1.0)
    put(4, c, None, load_normal("Asphalt025A", CS_NRM, strength=1.05))

    # 5: CELL_BRICK - real weathered running-bond brick wall
    c = apply_ao(load_rgb("Bricks097", CS_ALB), load_gray("Bricks097", CS_ALB), 0.45)
    c = normalize_neutral(c, 0.76, desat=0.08)
    put(5, c, None, load_normal("Bricks097", CS_NRM, strength=1.35))

    # 6: CELL_SHINGLE - real dark slate roof tiles normalized so vertex tint gives terracotta/slate/brown/moss!
    c = apply_ao(load_rgb("RoofingTiles013A", CS_ALB), load_gray("RoofingTiles013A", CS_ALB), 0.45)
    c = tile_2x2(c)
    put(6, normalize_neutral(c, 0.78, desat=0.65), None, tile_2x2_normal(load_normal("RoofingTiles013A", CS_NRM, strength=1.30)))

    # 7: CELL_METAL - real weathered corrugated galvanized steel (rotated 90 deg for vertical ribs)
    c = apply_ao(load_rgb("CorrugatedSteel009", CS_ALB, rotate=90), load_gray("CorrugatedSteel009", CS_ALB, rotate=90), 0.40)
    put(7, normalize_neutral(c, 0.80, desat=0.18), None, load_normal("CorrugatedSteel009", CS_NRM, rotate=90, strength=1.20))

    # 8: CELL_WIN_RES - real plaster stucco composited with crisp recessed shuttered house windows (2x2)
    stucco = normalize_neutral(apply_ao(load_rgb("Plaster001", CS_ALB), load_gray("Plaster001", CS_ALB), 0.30), 0.88, desat=0.20)
    n_res = load_normal("Plaster001", CS_NRM, strength=0.65)
    a_res = np.ones((CS_ALB, CS_ALB), dtype=np.float32)
    # Draw crisp recessed architectural windows at 2x2 grid positions
    for gy in (0, 1):
        for gx in (0, 1):
            x0, y0 = gx * 256 + 76, gy * 256 + 64
            x1, y1 = x0 + 104, y0 + 124
            # Stone sill + frame shadow
            stucco[y0-8:y1+12, x0-8:x1+8] = np.array([0.88, 0.87, 0.84], dtype=np.float32)
            stucco[y1+4:y1+14, x0-12:x1+12] = np.array([0.74, 0.72, 0.68], dtype=np.float32)
            # Dark recessed glass panes (slightly blue-grey interior reflection)
            pane = np.array([0.20, 0.25, 0.31], dtype=np.float32)
            stucco[y0:y1, x0:x1] = pane
            # Soft interior vertical curtain gradient
            grad = np.linspace(1.25, 0.72, y1 - y0, dtype=np.float32)[:, None, None]
            stucco[y0:y1, x0:x1] = np.clip(stucco[y0:y1, x0:x1] * grad, 0.0, 1.0)
            a_res[y0:y1, x0:x1] = 0.14
            # Crisp white sash mullions
            stucco[y0+58:y0+66, x0:x1] = np.array([0.86, 0.85, 0.82], dtype=np.float32)
            stucco[y0:y1, x0+49:x0+55] = np.array([0.86, 0.85, 0.82], dtype=np.float32)
            a_res[y0+58:y0+66, x0:x1] = 1.0
            a_res[y0:y1, x0+49:x0+55] = 1.0
            # Normal map recessed reveal around window
            nx0, ny0, nx1, ny1 = x0 // 2, y0 // 2, x1 // 2, y1 // 2
            n_res[ny0-3:ny0, nx0:nx1] = [0.0, -0.75, 0.66]
            n_res[ny1:ny1+3, nx0:nx1] = [0.0,  0.75, 0.66]
            n_res[ny0:ny1, nx0-3:nx0] = [ 0.75, 0.0, 0.66]
            n_res[ny0:ny1, nx1:nx1+3] = [-0.75, 0.0, 0.66]
            n_res[ny0:ny1, nx0:nx1] = [0.0, 0.0, 1.0]
    put(8, stucco, a_res, n_res)

    # 9: CELL_WIN_COM - REAL modern skyscraper curtain wall (Facade006 authentic colors, ZERO clipping!)
    f6 = load_rgb("Facade006", CS_ALB)
    f6_ao = load_gray("Facade006", CS_ALB)
    f6 = apply_ao(f6, f6_ao, 0.25)
    a6 = make_glass_mask_from_luma_and_sat(f6, dark_thresh=0.56)
    f6 = np.clip(f6 * 1.10, 0.0, 1.0)
    put(9, f6, a6, load_normal("Facade006", CS_NRM, strength=1.15))

    # 10: CELL_WIN_APT - REAL high-rise stone-ribbed apartment/office facade (Facade021A authentic colors!)
    f21 = load_rgb("Facade021A", CS_ALB)
    f21_ao = load_gray("Facade021A", CS_ALB)
    f21 = apply_ao(f21, f21_ao, 0.30)
    a21 = make_glass_mask_from_luma_and_sat(f21, dark_thresh=0.45)
    f21 = np.clip(f21 * 1.15, 0.0, 1.0)
    put(10, f21, a21, load_normal("Facade021A", CS_NRM, strength=1.25))

    # 11: CELL_WIN_IND - REAL architectural concrete factory facade + Facade001 horizontal clerestory ribbon windows
    conc = normalize_neutral(apply_ao(load_rgb("Concrete034", CS_ALB), load_gray("Concrete034", CS_ALB), 0.38), 0.80, desat=0.18)
    n_ind = load_normal("Concrete034", CS_NRM, strength=0.95)
    a_ind = np.ones((CS_ALB, CS_ALB), dtype=np.float32)
    rib_glass = load_rgb("Facade001", CS_ALB)
    rib_nrm = load_normal("Facade001", CS_NRM, strength=1.0)
    for row in range(4):
        y0, y1 = row * 128 + 28, row * 128 + 70
        conc[y0:y1, :] = rib_glass[y0:y1, :] * 0.78
        a_ind[y0:y1, :] = 0.22
        # Dark horizontal lintel above window band
        conc[y0-4:y0, :] *= 0.62
        n_ind[y0//2:y1//2, :] = rib_nrm[y0//2:y1//2, :]
    put(11, conc, a_ind, n_ind)

    # 12: CELL_WATER - subtle natural water tint + multi-octave wave normal map
    wn = make_water_normal(CS_NRM)
    yy, xx = np.mgrid[0:CS_ALB, 0:CS_ALB].astype(np.float32) / CS_ALB * (2.0 * np.pi)
    caus = 0.88 + 0.08 * np.sin(xx * 5.0 + yy * 3.0) * np.cos(xx * 4.0 - yy * 6.0)
    wc = np.stack([caus * 0.90, caus * 0.96, caus * 1.00], axis=-1)
    put(12, wc, None, wn)

    # 13: CELL_PUFF - soft volumetric radial smoke/glow sprite
    yy, xx = np.mgrid[0:CS_ALB, 0:CS_ALB].astype(np.float32) / (CS_ALB - 1)
    d = np.sqrt((xx - 0.5)**2 + (yy - 0.5)**2) * 2.0
    al = np.clip(1.0 - d, 0.0, 1.0)
    al = al * al * (3.0 - 2.0 * al)
    put(13, np.ones((CS_ALB, CS_ALB, 3), dtype=np.float32), al, flat_normal(CS_NRM))

    # 14: CELL_PITCH - REAL aerial Grass004 mowed stadium stripes + crisp inset white lines (zero border bleed!)
    pitch = apply_ao(load_rgb("Grass004", CS_ALB), load_gray("Grass004", CS_ALB), 0.25)
    pitch = tile_2x2(pitch)
    stripe_mask = ((np.arange(CS_ALB) // 64) & 1).astype(np.float32)[None, :, None]
    pitch = np.clip(normalize_neutral(pitch, 0.72, desat=0.05) * (0.90 + 0.20 * stripe_mask), 0.0, 1.0)
    # Inset crisp white markings
    ln_col = np.array([0.92, 0.93, 0.90], dtype=np.float32)
    m = 40
    pitch[m:m+6, m:CS_ALB-m] = ln_col
    pitch[CS_ALB-m-6:CS_ALB-m, m:CS_ALB-m] = ln_col
    pitch[m:CS_ALB-m, m:m+6] = ln_col
    pitch[m:CS_ALB-m, CS_ALB-m-6:CS_ALB-m] = ln_col
    pitch[m:CS_ALB-m, CS_ALB//2-3:CS_ALB//2+3] = ln_col
    # Center circle
    yy, xx = np.mgrid[0:CS_ALB, 0:CS_ALB].astype(np.float32)
    rd = np.sqrt((xx - CS_ALB * 0.5)**2 + (yy - CS_ALB * 0.5)**2)
    ring = (rd >= 54.0) & (rd <= 60.0)
    pitch[ring] = ln_col
    put(14, pitch, None, tile_2x2_normal(load_normal("Grass004", CS_NRM, strength=0.75)))

    # 15: CELL_GRAVEL - real commercial flat-roof gravel ballast & railroad bed
    c = apply_ao(load_rgb("Gravel041", CS_ALB), load_gray("Gravel041", CS_ALB), 0.42)
    c = tile_2x2(c)
    put(15, normalize_neutral(c, 0.72, desat=0.15), None, tile_2x2_normal(load_normal("Gravel041", CS_NRM, strength=1.25)))

    return alb_atlas, nrm_atlas

def downsample_cell_isolated_rgba(img, levels):
    mips = [img]
    cur = img
    for _ in range(1, levels):
        h, w = cur.shape[:2]
        nh, nw = h // 2, w // 2
        nxt = np.empty((nh, nw, 4), dtype=np.float32)
        cs_s, cs_d = h // GRID, nh // GRID
        for cy in range(GRID):
            for cx in range(GRID):
                sub = cur[cy*cs_s:(cy+1)*cs_s, cx*cs_s:(cx+1)*cs_s]
                nxt[cy*cs_d:(cy+1)*cs_d, cx*cs_d:(cx+1)*cs_d] = 0.25 * (
                    sub[0::2, 0::2] + sub[1::2, 0::2] + sub[0::2, 1::2] + sub[1::2, 1::2]
                )
        mips.append(nxt)
        cur = nxt
    return mips

def downsample_cell_isolated_normal(nrm, levels):
    mips = [nrm]
    cur = nrm
    for _ in range(1, levels):
        h, w = cur.shape[:2]
        nh, nw = h // 2, w // 2
        nxt = np.empty((nh, nw, 3), dtype=np.float32)
        cs_s, cs_d = h // GRID, nh // GRID
        for cy in range(GRID):
            for cx in range(GRID):
                sub = cur[cy*cs_s:(cy+1)*cs_s, cx*cs_s:(cx+1)*cs_s]
                avg = sub[0::2, 0::2] + sub[1::2, 0::2] + sub[0::2, 1::2] + sub[1::2, 1::2]
                ln = np.maximum(np.linalg.norm(avg, axis=-1, keepdims=True), 1e-5)
                nxt[cy*cs_d:(cy+1)*cs_d, cx*cs_d:(cx+1)*cs_d] = avg / ln
        mips.append(nxt)
        cur = nxt
    return mips

def encode_bc4_block_batch(vals_u8):
    """Vectorized BC4 / DXT5-alpha encoder. Input: (N, 16) uint8. Output: (N, 8) uint8 in BE-16bit word order for Xenos."""
    N = vals_u8.shape[0]
    vmin = vals_u8.min(axis=1)
    vmax = vals_u8.max(axis=1)
    # Use 8-value interpolated ramp (a0 > a1) for smooth normals & alphas
    a0 = vmax.astype(np.uint16)
    a1 = vmin.astype(np.uint16)
    same = (a0 == a1)
    # Avoid a0 == a1 ambiguity (keeps exact constant value)
    a0_f = a0.astype(np.float32)
    a1_f = a1.astype(np.float32)
    span = np.maximum(a0_f - a1_f, 1.0)
    # 8 palette entries: [a0, a1, (6a0+a1)/7, (5a0+2a1)/7, ..., (a0+6a1)/7]
    pal = np.stack([
        a0_f, a1_f,
        (6*a0_f + 1*a1_f) / 7.0,
        (5*a0_f + 2*a1_f) / 7.0,
        (4*a0_f + 3*a1_f) / 7.0,
        (3*a0_f + 4*a1_f) / 7.0,
        (2*a0_f + 5*a1_f) / 7.0,
        (1*a0_f + 6*a1_f) / 7.0,
    ], axis=1)  # (N, 8)
    dist = np.abs(vals_u8[:, :, None].astype(np.float32) - pal[:, None, :])  # (N, 16, 8)
    idx = np.argmin(dist, axis=2).astype(np.uint64)  # (N, 16)
    idx[same] = 0
    # Pack 16 * 3-bit indices into 48 bits (little-endian bit stream matching DDS)
    bits = np.zeros(N, dtype=np.uint64)
    for k in range(16):
        bits |= (idx[:, k] << np.uint64(3 * k))
    w0 = a0 | (a1 << np.uint16(8))
    w1 = (bits & np.uint64(0xFFFF)).astype(np.uint16)
    w2 = ((bits >> np.uint64(16)) & np.uint64(0xFFFF)).astype(np.uint16)
    w3 = ((bits >> np.uint64(32)) & np.uint64(0xFFFF)).astype(np.uint16)
    # Store as BIG-ENDIAN 16-bit words (exact order expected by xsdk_texture_upload for ENDIAN_8IN16!)
    out = np.empty((N, 4), dtype=">u2")
    out[:, 0] = w0
    out[:, 1] = w1
    out[:, 2] = w2
    out[:, 3] = w3
    return out.view(np.uint8).reshape(N, 8)

def encode_dxt1_color_batch(rgb_u8):
    """Vectorized DXT1 color block encoder using min/max bbox with inset. Input: (N, 16, 3) uint8. Output: (N, 8) uint8 BE-16."""
    N = rgb_u8.shape[0]
    rf = rgb_u8.astype(np.float32)
    cmin = rf.min(axis=1)
    cmax = rf.max(axis=1)
    # Slight 1/16 inset suppresses outlier sparkle
    inset = (cmax - cmin) * (1.0 / 16.0)
    cmin = np.clip(cmin + inset, 0.0, 255.0)
    cmax = np.clip(cmax - inset, 0.0, 255.0)

    def to565(c):
        r = np.clip(np.round(c[:, 0] * (31.0 / 255.0)), 0, 31).astype(np.uint16)
        g = np.clip(np.round(c[:, 1] * (63.0 / 255.0)), 0, 63).astype(np.uint16)
        b = np.clip(np.round(c[:, 2] * (31.0 / 255.0)), 0, 31).astype(np.uint16)
        return (r << np.uint16(11)) | (g << np.uint16(5)) | b

    def from565(w):
        r = ((w >> 11) & 31).astype(np.float32) * (255.0 / 31.0)
        g = ((w >> 5) & 63).astype(np.float32) * (255.0 / 63.0)
        b = (w & 31).astype(np.float32) * (255.0 / 31.0)
        return np.stack([r, g, b], axis=1)

    p0 = to565(cmax)
    p1 = to565(cmin)
    # Ensure p0 >= p1 (4-color opaque mode)
    swap = p0 < p1
    t = p0[swap].copy()
    p0[swap] = p1[swap]
    p1[swap] = t

    c0 = from565(p0)
    c1 = from565(p1)
    pal = np.stack([
        c0,
        c1,
        (2.0 * c0 + c1) / 3.0,
        (c0 + 2.0 * c1) / 3.0,
    ], axis=1)  # (N, 4, 3)

    diff = rf[:, :, None, :] - pal[:, None, :, :]
    dist = np.sum(diff * diff, axis=3)  # (N, 16, 4)
    idx = np.argmin(dist, axis=2).astype(np.uint32)
    idx[p0 == p1] = 0

    bits = np.zeros(N, dtype=np.uint32)
    for k in range(16):
        bits |= (idx[:, k] << np.uint32(2 * k))

    out = np.empty((N, 4), dtype=">u2")
    out[:, 0] = p0
    out[:, 1] = p1
    out[:, 2] = (bits & np.uint32(0xFFFF)).astype(np.uint16)
    out[:, 3] = ((bits >> np.uint32(16)) & np.uint32(0xFFFF)).astype(np.uint16)
    return out.view(np.uint8).reshape(N, 8)

def encode_dxt5_mip(rgba_f32):
    h, w, _ = rgba_f32.shape
    u8 = np.clip(np.round(rgba_f32 * 255.0), 0, 255).astype(np.uint8)
    bh, bw = h // 4, w // 4
    blocks = u8.reshape(bh, 4, bw, 4, 4).transpose(0, 2, 1, 3, 4).reshape(bh * bw, 16, 4)
    ab = encode_bc4_block_batch(blocks[:, :, 3])
    cb = encode_dxt1_color_batch(blocks[:, :, :3])
    return np.concatenate([ab, cb], axis=1).tobytes()

def encode_dxn_mip(nrm_f32):
    h, w, _ = nrm_f32.shape
    xy = np.clip(np.round((nrm_f32[..., :2] * 0.5 + 0.5) * 255.0), 0, 255).astype(np.uint8)
    bh, bw = h // 4, w // 4
    blocks = xy.reshape(bh, 4, bw, 4, 2).transpose(0, 2, 1, 3, 4).reshape(bh * bw, 16, 2)
    rb = encode_bc4_block_batch(blocks[:, :, 0])
    gb = encode_bc4_block_batch(blocks[:, :, 1])
    return np.concatenate([rb, gb], axis=1).tobytes()

def main():
    t0 = time.time()
    alb, nrm = build_cells()
    print(f"Built source atlases in {time.time() - t0:.2f}s")

    # Save visual inspection PNGs (RGB preview without alpha transparency bleed!) & raw host previewer bins
    Image.fromarray(np.clip(alb[..., :3] * 255, 0, 255).astype(np.uint8)).save(os.path.join(SRC_DIR, "atlas_albedo_preview.png"))
    nrm_u8 = np.clip((nrm * 0.5 + 0.5) * 255, 0, 255).astype(np.uint8)
    Image.fromarray(nrm_u8).save(os.path.join(SRC_DIR, "atlas_normal_preview.png"))

    alb_1k = np.asarray(Image.fromarray(np.clip(alb * 255, 0, 255).astype(np.uint8)).resize((1024, 1024), Image.Resampling.LANCZOS), dtype=np.uint8)
    alb_1k.tofile(os.path.join(SRC_DIR, "atlas_albedo_rgba.bin"))
    nrm_u8.tofile(os.path.join(SRC_DIR, "atlas_normal_rgb.bin"))

    # Encode full cell-isolated mip chains into Xenos-ready DXT5 & DXN!
    t1 = time.time()
    alb_mips = downsample_cell_isolated_rgba(alb, ALB_MIPS)
    alb_bytes = b"".join(encode_dxt5_mip(m) for m in alb_mips)
    alb_out = os.path.join(GEN_DIR, "photo_albedo_dxt5.bin")
    with open(alb_out, "wb") as f:
        f.write(alb_bytes)
    print(f"Wrote {alb_out} ({len(alb_bytes)/(1024*1024):.2f} MB, {ALB_MIPS} mips) in {time.time()-t1:.2f}s")

    t2 = time.time()
    nrm_mips = downsample_cell_isolated_normal(nrm, NRM_MIPS)
    nrm_bytes = b"".join(encode_dxn_mip(m) for m in nrm_mips)
    nrm_out = os.path.join(GEN_DIR, "photo_normal_dxn.bin")
    with open(nrm_out, "wb") as f:
        f.write(nrm_bytes)
    print(f"Wrote {nrm_out} ({len(nrm_bytes)/(1024*1024):.2f} MB, {NRM_MIPS} mips) in {time.time()-t2:.2f}s")

if __name__ == "__main__":
    main()
