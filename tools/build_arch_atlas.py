"""Build real 2K CC0 ambientCG photographic architectural PBR atlas (4x4 = 16 cells) for Xbox 360.
Outputs (ENDIAN_8IN16 Xenos-ready):
  - src/generated/arch_albedo_dxt5.bin  (2048x2048 DXT5, 5 mips, A = glass mask: <0.35 glass, 1.0 solid)
  - src/generated/arch_normal_dxn.bin   (1024x1024 DXN,  4 mips)
  - src/generated/arch_orm_dxt1.bin     (1024x1024 DXT1, 4 mips, R=AO, G=Roughness, B=Metallic)
  - assets_src/arch_atlas_preview.png   (1024x1024 RGB preview)
True 16px edge-extruded gutters on albedo (8px on normal/ORM) -> ZERO bleeding, ZERO UV shift!
"""
import os
import sys
import time
import numpy as np
from PIL import Image, ImageDraw

ROOT = os.path.dirname(os.path.dirname(os.path.abspath(__file__)))
OUT_DIR = os.path.join(ROOT, "src", "generated")
PREVIEW_DIR = os.path.join(ROOT, "assets_src")
sys.path.insert(0, os.path.join(ROOT, "tools"))
import build_photo_atlas as bpa

GRID = 4
CS_ALB = 512
PAD_ALB = 16            # Inner = 480x480, 16px gutter (4 DXT blocks @ mip 0, 1 block @ mip 2!)
INNER_ALB = CS_ALB - 2 * PAD_ALB
ALB_MIPS = 5            # 2048 -> 128

CS_NRM = 256
PAD_NRM = 8             # Inner = 240x240, 8px gutter
INNER_NRM = CS_NRM - 2 * PAD_NRM
NRM_MIPS = 4            # 1024 -> 128

CS_ORM = 256
PAD_ORM = 8
INNER_ORM = CS_ORM - 2 * PAD_ORM
ORM_MIPS = 4            # 1024 -> 128


def pad_edge(arr, pad):
    if arr.ndim == 3:
        return np.pad(arr, ((pad, pad), (pad, pad), (0, 0)), mode="edge")
    return np.pad(arr, ((pad, pad), (pad, pad)), mode="edge")


def load_rgb_inner(aid, size, rotate=0):
    return bpa.load_rgb(aid, size, "_color.", rotate=rotate)


def load_gray_inner(aid, size, key, rotate=0):
    return bpa.load_gray(aid, size, key=key, rotate=rotate)


def load_nrm_inner(aid, size, rotate=0, strength=1.0):
    return bpa.load_normal(aid, size, rotate=rotate, strength=strength)


def build_orm_inner(aid, size, rotate=0, metallic=0.0, rough_scale=1.0, rough_bias=0.0, ao_floor=0.35):
    ao = load_gray_inner(aid, size, "_ambientocclusion.", rotate=rotate)
    r = load_gray_inner(aid, size, "_roughness.", rotate=rotate) * rough_scale + rough_bias
    m = np.full((size, size), metallic, dtype=np.float32)
    return np.stack([np.clip(ao, ao_floor, 1.0), np.clip(r, 0.08, 1.0), np.clip(m, 0.0, 1.0)], axis=-1)


def glass_mask_from_luma(rgb, low=0.22, high=0.46):
    luma = 0.299 * rgb[..., 0] + 0.587 * rgb[..., 1] + 0.114 * rgb[..., 2]
    return np.clip((luma - low) / max(high - low, 1e-4), 0.08, 1.0)


def downsample_cell_isolated(img, levels):
    mips = [img]
    cur = img
    for _ in range(1, levels):
        h, w = cur.shape[:2]
        nh, nw = h // 2, w // 2
        nxt = np.empty((nh, nw, cur.shape[2]), dtype=np.float32)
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


def encode_dxt1_mip_chunked(rgb_f32, chunk_rows=512):
    h, w, _ = rgb_f32.shape
    parts = []
    for y0 in range(0, h, chunk_rows):
        sub = rgb_f32[y0:min(h, y0 + chunk_rows)]
        u8 = np.clip(np.round(sub * 255.0), 0, 255).astype(np.uint8)
        sh = u8.shape[0]
        bh, bw = sh // 4, w // 4
        blocks = u8.reshape(bh, 4, bw, 4, 3).transpose(0, 2, 1, 3, 4).reshape(bh * bw, 16, 3)
        parts.append(bpa.encode_dxt1_color_batch(blocks).tobytes())
    return b"".join(parts)


def encode_dxt5_mip_chunked(rgba_f32, chunk_rows=512):
    h, _, _ = rgba_f32.shape
    return b"".join(bpa.encode_dxt5_mip(rgba_f32[y0:min(h, y0 + chunk_rows)]) for y0 in range(0, h, chunk_rows))


def encode_dxn_mip_chunked(nrm_f32, chunk_rows=512):
    h, _, _ = nrm_f32.shape
    return b"".join(bpa.encode_dxn_mip(nrm_f32[y0:min(h, y0 + chunk_rows)]) for y0 in range(0, h, chunk_rows))


def main():
    t0 = time.time()
    os.makedirs(OUT_DIR, exist_ok=True)
    os.makedirs(PREVIEW_DIR, exist_ok=True)

    alb_atlas = np.ones((GRID * CS_ALB, GRID * CS_ALB, 4), dtype=np.float32)
    nrm_atlas = np.zeros((GRID * CS_NRM, GRID * CS_NRM, 3), dtype=np.float32)
    nrm_atlas[..., 2] = 1.0
    orm_atlas = np.ones((GRID * CS_ORM, GRID * CS_ORM, 3), dtype=np.float32)

    def put_cell(cell, rgb, alpha, nrm, orm):
        cx, cy = cell & 3, cell >> 2
        if alpha is None:
            alpha = np.ones((INNER_ALB, INNER_ALB), dtype=np.float32)
        rgba = np.concatenate([np.clip(rgb, 0.0, 1.0), np.clip(alpha, 0.0, 1.0)[..., None]], axis=-1)
        alb_atlas[cy*CS_ALB:(cy+1)*CS_ALB, cx*CS_ALB:(cx+1)*CS_ALB] = pad_edge(rgba, PAD_ALB)

        ln = np.maximum(np.linalg.norm(nrm, axis=-1, keepdims=True), 1e-5)
        nrm_atlas[cy*CS_NRM:(cy+1)*CS_NRM, cx*CS_NRM:(cx+1)*CS_NRM] = pad_edge(nrm / ln, PAD_NRM)
        orm_atlas[cy*CS_ORM:(cy+1)*CS_ORM, cx*CS_ORM:(cx+1)*CS_ORM] = pad_edge(np.clip(orm, 0.0, 1.0), PAD_ORM)

    # 0: ARCH_GLASS_BLUE — Facade006 modern steel-and-blue-glass curtain wall
    c = load_rgb_inner("Facade006", INNER_ALB)
    c_ao = load_gray_inner("Facade006", INNER_ALB, "_ambientocclusion.")
    c = bpa.apply_ao(c, c_ao, 0.25)
    a = glass_mask_from_luma(c, low=0.34, high=0.58)
    put_cell(0, c * np.array([0.88, 0.94, 1.02], dtype=np.float32), a,
             load_nrm_inner("Facade006", INNER_NRM, strength=1.15),
             build_orm_inner("Facade006", INNER_ORM, metallic=0.32, rough_scale=0.32, rough_bias=0.05))

    # 1: ARCH_ART_DECO — Facade021A NYC/Chicago stone-ribbed skyscraper
    c = load_rgb_inner("Facade021A", INNER_ALB)
    c = bpa.apply_ao(c, load_gray_inner("Facade021A", INNER_ALB, "_ambientocclusion."), 0.28)
    a = glass_mask_from_luma(c, low=0.28, high=0.48)
    put_cell(1, c * np.array([1.02, 0.98, 0.93], dtype=np.float32), a,
             load_nrm_inner("Facade021A", INNER_NRM, strength=1.25),
             build_orm_inner("Facade021A", INNER_ORM, metallic=0.14, rough_scale=0.55, rough_bias=0.08))

    # 2: ARCH_OFFICE_INT — Facade017 concrete piers with real photographed office interiors!
    c = load_rgb_inner("Facade017", INNER_ALB)
    # Darken unlit glass slightly for daytime sky reflections while keeping interior warmth visible
    c_luma = 0.299 * c[..., 0] + 0.587 * c[..., 1] + 0.114 * c[..., 2]
    sat = np.max(c, axis=-1) - np.min(c, axis=-1)
    # Concrete piers are neutral/bright (low saturation, mid-high luma); glass windows have tint or are dark!
    is_pier = ((sat < 0.08) & (c_luma > 0.34)).astype(np.float32)
    a = np.clip(0.16 + 0.84 * is_pier, 0.16, 1.0)
    put_cell(2, np.clip(c * 0.92, 0.0, 1.0), a,
             load_nrm_inner("Facade017", INNER_NRM, strength=1.10),
             build_orm_inner("Facade017", INNER_ORM, metallic=0.20, rough_scale=0.45, rough_bias=0.06))

    # 3: ARCH_APT_BRICK — Facade013 dense brick/stone high-rise apartments
    c = load_rgb_inner("Facade013", INNER_ALB)
    c_luma = 0.299 * c[..., 0] + 0.587 * c[..., 1] + 0.114 * c[..., 2]
    sat = np.max(c, axis=-1) - np.min(c, axis=-1)
    is_frame = ((sat < 0.10) & (c_luma > 0.42)).astype(np.float32)
    a = np.clip(0.18 + 0.82 * is_frame, 0.18, 1.0)
    put_cell(3, np.clip(c * 0.95, 0.0, 1.0), a,
             load_nrm_inner("Facade013", INNER_NRM, strength=1.20),
             build_orm_inner("Facade013", INNER_ORM, metallic=0.10, rough_scale=0.60, rough_bias=0.08))

    # 4: ARCH_GLASS_DARK — Facade001 sleek corporate dark blue-slate curtain wall
    c = load_rgb_inner("Facade001", INNER_ALB)
    c = bpa.apply_ao(c, load_gray_inner("Facade001", INNER_ALB, "_ambientocclusion."), 0.22)
    # Dark grid mullions are solid (thin lines), glass panes are smooth dark blue-grey (alpha=0.14)
    a = np.full((INNER_ALB, INNER_ALB), 0.14, dtype=np.float32)
    step = INNER_ALB // 10
    for k in range(11):
        p = min(INNER_ALB - 1, k * step)
        a[max(0, p-1):min(INNER_ALB, p+2), :] = 1.0
        a[:, max(0, p-1):min(INNER_ALB, p+2)] = 1.0
    put_cell(4, c * np.array([0.82, 0.92, 1.06], dtype=np.float32), a,
             load_nrm_inner("Facade001", INNER_NRM, strength=0.95),
             build_orm_inner("Facade001", INNER_ORM, metallic=0.55, rough_scale=0.22, rough_bias=0.04))

    # 5: ARCH_EURO_STONE — Facade004 warm sandstone/terracotta modular apartment grid
    c = load_rgb_inner("Facade004", INNER_ALB)
    a = glass_mask_from_luma(c, low=0.26, high=0.45)
    put_cell(5, bpa.normalize_neutral(c, 0.68, desat=0.14) * np.array([1.03, 0.98, 0.92], dtype=np.float32), a,
             load_nrm_inner("Facade004", INNER_NRM, strength=1.15),
             build_orm_inner("Facade004", INNER_ORM, metallic=0.08, rough_scale=0.68, rough_bias=0.08))

    # 6: ARCH_BRICK — Bricks097 weathered red-brown masonry
    c = load_rgb_inner("Bricks097", INNER_ALB)
    c = bpa.apply_ao(c, load_gray_inner("Bricks097", INNER_ALB, "_ambientocclusion."), 0.40)
    put_cell(6, bpa.normalize_neutral(c, 0.56, desat=0.16) * np.array([1.06, 0.94, 0.88], dtype=np.float32), None,
             load_nrm_inner("Bricks097", INNER_NRM, strength=1.35),
             build_orm_inner("Bricks097", INNER_ORM, metallic=0.0, rough_scale=0.95, rough_bias=0.05))

    # 7: ARCH_CONCRETE — Concrete034 industrial wall + horizontal clerestory window ribbons
    c = load_rgb_inner("Concrete034", INNER_ALB)
    c = bpa.apply_ao(c, load_gray_inner("Concrete034", INNER_ALB, "_ambientocclusion."), 0.36)
    c = bpa.normalize_neutral(c, 0.68, desat=0.18)
    n_ind = load_nrm_inner("Concrete034", INNER_NRM, strength=0.95)
    a_ind = np.ones((INNER_ALB, INNER_ALB), dtype=np.float32)
    rib = load_rgb_inner("Facade001", INNER_ALB)
    rib_n = load_nrm_inner("Facade001", INNER_NRM, strength=0.90)
    for row in range(3):
        y0 = int(INNER_ALB * (0.12 + row * 0.30))
        y1 = y0 + int(INNER_ALB * 0.11)
        c[y0:y1, :] = rib[y0:y1, :] * 0.72
        a_ind[y0:y1, :] = 0.22
        c[y0-3:y0, :] *= 0.62
        n_ind[y0//2:y1//2, :] = rib_n[y0//2:y1//2, :]
    put_cell(7, c, a_ind, n_ind,
             build_orm_inner("Concrete034", INNER_ORM, metallic=0.05, rough_scale=0.88, rough_bias=0.06))

    # 8: ARCH_PLASTER_WIN — Plaster001 warm limestone/stucco with clean framed residential windows (2x2 grid)
    pl = load_rgb_inner("Plaster001", INNER_ALB)
    pl = bpa.normalize_neutral(pl, 0.78, desat=0.12) * np.array([1.02, 1.00, 0.96], dtype=np.float32)
    pl_n = load_nrm_inner("Plaster001", INNER_NRM, strength=0.80)
    pl_a = np.ones((INNER_ALB, INNER_ALB), dtype=np.float32)
    pl_o = build_orm_inner("Plaster001", INNER_ORM, metallic=0.0, rough_scale=0.88, rough_bias=0.06)
    im_c = Image.fromarray(np.clip(pl * 255, 0, 255).astype(np.uint8))
    im_a = Image.fromarray((pl_a * 255).astype(np.uint8))
    dc = ImageDraw.Draw(im_c)
    da = ImageDraw.Draw(im_a)
    # Draw crisp architectural double-hung windows with recessed sills, lintels & mullions
    for gy in (0.16, 0.58):
        for gx in (0.14, 0.56):
            x0, y0 = int(gx * INNER_ALB), int(gy * INNER_ALB)
            x1, y1 = x0 + int(0.28 * INNER_ALB), y0 + int(0.24 * INNER_ALB)
            # Subtle shadow/lintel + sill
            dc.rectangle([x0 - 4, y0 - 8, x1 + 4, y0], fill=(165, 160, 152))
            dc.rectangle([x0 - 6, y1, x1 + 6, y1 + 8], fill=(185, 180, 172))
            # Dark frame
            dc.rectangle([x0, y0, x1, y1], fill=(228, 226, 220), outline=(92, 96, 102), width=3)
            # Interior glass panes
            mx, my = (x0 + x1) // 2, (y0 + y1) // 2
            pane_col = (44, 58, 76)
            dc.rectangle([x0 + 6, y0 + 6, mx - 3, my - 3], fill=pane_col)
            dc.rectangle([mx + 3, y0 + 6, x1 - 6, my - 3], fill=pane_col)
            dc.rectangle([x0 + 6, my + 3, mx - 3, y1 - 6], fill=(38, 52, 68))
            dc.rectangle([mx + 3, my + 3, x1 - 6, y1 - 6], fill=(38, 52, 68))
            da.rectangle([x0 + 6, y0 + 6, mx - 3, my - 3], fill=38)
            da.rectangle([mx + 3, y0 + 6, x1 - 6, my - 3], fill=38)
            da.rectangle([x0 + 6, my + 3, mx - 3, y1 - 6], fill=38)
            da.rectangle([mx + 3, my + 3, x1 - 6, y1 - 6], fill=38)
            # Smooth recessed ORM on panes
            ox0, oy0, ox1, oy1 = (x0 + 6) // 2, (y0 + 6) // 2, (x1 - 6) // 2, (y1 - 6) // 2
            pl_o[oy0:oy1, ox0:ox1, 1] = 0.14
            pl_o[oy0:oy1, ox0:ox1, 2] = 0.35
    put_cell(8, np.asarray(im_c, dtype=np.float32) / 255.0,
             np.asarray(im_a, dtype=np.float32) / 255.0, pl_n, pl_o)

    # 9: ARCH_ROOF_SLATE — RoofingTiles002 dark charcoal scalloped slate
    c = load_rgb_inner("RoofingTiles002", INNER_ALB)
    c = bpa.apply_ao(c, load_gray_inner("RoofingTiles002", INNER_ALB, "_ambientocclusion."), 0.38)
    put_cell(9, np.clip(c * 0.92, 0.0, 1.0), None,
             load_nrm_inner("RoofingTiles002", INNER_NRM, strength=1.35),
             build_orm_inner("RoofingTiles002", INNER_ORM, metallic=0.04, rough_scale=0.80, rough_bias=0.05))

    # 10: ARCH_ROOF_CLAY — RoofingTiles013A warm terracotta/slate tiles
    c = load_rgb_inner("RoofingTiles013A", INNER_ALB)
    c = bpa.apply_ao(c, load_gray_inner("RoofingTiles013A", INNER_ALB, "_ambientocclusion."), 0.36)
    put_cell(10, np.clip(c * np.array([1.08, 0.88, 0.74], dtype=np.float32) * 0.88, 0.0, 1.0), None,
             load_nrm_inner("RoofingTiles013A", INNER_NRM, strength=1.30),
             build_orm_inner("RoofingTiles013A", INNER_ORM, metallic=0.02, rough_scale=0.85, rough_bias=0.05))

    # 11: ARCH_STEEL — CorrugatedSteel009 ribbed industrial steel
    c = load_rgb_inner("CorrugatedSteel009", INNER_ALB, rotate=90)
    c = bpa.apply_ao(c, load_gray_inner("CorrugatedSteel009", INNER_ALB, "_ambientocclusion.", rotate=90), 0.35)
    put_cell(11, bpa.normalize_neutral(c, 0.66, desat=0.14), None,
             load_nrm_inner("CorrugatedSteel009", INNER_NRM, rotate=90, strength=1.25),
             build_orm_inner("CorrugatedSteel009", INNER_ORM, rotate=90, metallic=0.72, rough_scale=0.58, rough_bias=0.06))

    # 12: ARCH_ROOF_GRAVEL — Gravel041 authentic dark flat-roof ballast membrane
    c = load_rgb_inner("Gravel041", INNER_ALB)
    c = bpa.apply_ao(c, load_gray_inner("Gravel041", INNER_ALB, "_ambientocclusion."), 0.42)
    put_cell(12, bpa.normalize_neutral(c, 0.44, desat=0.18), None,
             load_nrm_inner("Gravel041", INNER_NRM, strength=1.20),
             build_orm_inner("Gravel041", INNER_ORM, metallic=0.0, rough_scale=1.0, rough_bias=0.08))

    # 13: ARCH_PLAZA_STONE — PavingStones152 warm architectural stone/plaza/cornices (muted to blend naturally!)
    c = load_rgb_inner("PavingStones152", INNER_ALB)
    c = bpa.apply_ao(c, load_gray_inner("PavingStones152", INNER_ALB, "_ambientocclusion."), 0.38)
    put_cell(13, bpa.normalize_neutral(c, 0.56, desat=0.18), None,
             load_nrm_inner("PavingStones152", INNER_NRM, strength=1.25),
             build_orm_inner("PavingStones152", INNER_ORM, metallic=0.0, rough_scale=0.92, rough_bias=0.06))

    # 14: ARCH_METAL_TRIM — Brushed dark charcoal architectural steel / granite trim / mullions
    rng = np.random.default_rng(104)
    yy, xx = np.mgrid[0:INNER_ALB, 0:INNER_ALB].astype(np.float32)
    brush = 0.28 + 0.04 * np.sin(xx * 0.08) + 0.025 * rng.normal(0.0, 1.0, (INNER_ALB, INNER_ALB)).astype(np.float32)
    # Soft panel seam grid
    seam = np.ones((INNER_ALB, INNER_ALB), dtype=np.float32)
    for k in (0, INNER_ALB // 2):
        seam[k:k+2, :] = 0.72
        seam[:, k:k+2] = 0.72
    mt = np.clip(brush * seam, 0.14, 0.42)
    mt_rgb = np.stack([mt * 0.96, mt * 1.00, mt * 1.06], axis=-1)
    mt_nrm = np.zeros((INNER_NRM, INNER_NRM, 3), dtype=np.float32)
    mt_nrm[..., 2] = 1.0
    mt_orm = np.empty((INNER_ORM, INNER_ORM, 3), dtype=np.float32)
    mt_orm[..., 0] = 0.95
    mt_orm[..., 1] = 0.28
    mt_orm[..., 2] = 0.80
    put_cell(14, mt_rgb, None, mt_nrm, mt_orm)

    # 15: ARCH_PITCH_ACCENT — Top half stadium grass pitch, bottom-left red/copper, bottom-right civic blue/white
    p_rgb = np.full((INNER_ALB, INNER_ALB, 3), 0.75, dtype=np.float32)
    p_nrm = np.zeros((INNER_NRM, INNER_NRM, 3), dtype=np.float32)
    p_nrm[..., 2] = 1.0
    p_orm = np.ones((INNER_ORM, INNER_ORM, 3), dtype=np.float32)
    p_orm[..., 1] = 0.72
    p_orm[..., 2] = 0.05

    gr = load_rgb_inner("Grass004", INNER_ALB)
    gr = gr[:INNER_ALB // 2, :, :]
    stripe = ((np.arange(INNER_ALB) // 40) & 1).astype(np.float32)[None, :, None]
    gr = np.clip(bpa.normalize_neutral(gr, 0.48, desat=0.14) * np.array([0.88, 1.0, 0.82], dtype=np.float32) * (0.90 + 0.18 * stripe), 0.0, 1.0)
    im_p = Image.fromarray(np.clip(gr * 255, 0, 255).astype(np.uint8))
    dp = ImageDraw.Draw(im_p)
    hh = INNER_ALB // 2
    dp.rectangle([20, 16, INNER_ALB - 20, hh - 16], outline=(232, 234, 228), width=4)
    dp.line([INNER_ALB // 2, 16, INNER_ALB // 2, hh - 16], fill=(232, 234, 228), width=4)
    dp.ellipse([INNER_ALB // 2 - 34, hh // 2 - 34, INNER_ALB // 2 + 34, hh // 2 + 34], outline=(232, 234, 228), width=4)
    p_rgb[:hh, :, :] = np.asarray(im_p, dtype=np.float32) / 255.0

    # Bottom strip 1 (v: 0.50..0.74): red / blue / white architectural enamel accents
    t1 = INNER_ALB // 3
    t2 = (INNER_ALB * 2) // 3
    y_m = hh + hh // 2
    p_rgb[hh:y_m, :t1, :]   = np.array([0.74, 0.18, 0.16], dtype=np.float32)  # red
    p_rgb[hh:y_m, t1:t2, :] = np.array([0.18, 0.38, 0.64], dtype=np.float32)  # blue
    p_rgb[hh:y_m, t2:, :]   = np.array([0.86, 0.87, 0.88], dtype=np.float32)  # white
    # Bottom strip 2 (v: 0.76..1.0): safety yellow (cranes/containers) + shipping green (containers)
    p_rgb[y_m:, :hh, :]     = np.array([0.86, 0.64, 0.14], dtype=np.float32)  # safety yellow
    p_rgb[y_m:, hh:, :]     = np.array([0.20, 0.50, 0.32], dtype=np.float32)  # container green
    put_cell(15, p_rgb, None, p_nrm, p_orm)

    # Save visual preview
    prev = Image.fromarray(np.clip(alb_atlas[..., :3] * 255, 0, 255).astype(np.uint8)).resize((1024, 1024), Image.Resampling.LANCZOS)
    prev_path = os.path.join(PREVIEW_DIR, "arch_atlas_preview.png")
    prev.save(prev_path)
    print(f"Saved preview {prev_path}")

    # Encode Xenos-swapped DXT5/DXN/DXT1 mips
    alb_bytes = b"".join(encode_dxt5_mip_chunked(m, 512) for m in downsample_cell_isolated(alb_atlas, ALB_MIPS))
    p_alb = os.path.join(OUT_DIR, "arch_albedo_dxt5.bin")
    with open(p_alb, "wb") as f:
        f.write(alb_bytes)
    print(f"Wrote {p_alb} ({len(alb_bytes)/(1024*1024):.2f} MB)")

    nrm_bytes = b"".join(encode_dxn_mip_chunked(m, 512) for m in downsample_cell_isolated(nrm_atlas, NRM_MIPS))
    p_nrm = os.path.join(OUT_DIR, "arch_normal_dxn.bin")
    with open(p_nrm, "wb") as f:
        f.write(nrm_bytes)
    print(f"Wrote {p_nrm} ({len(nrm_bytes)/(1024*1024):.2f} MB)")

    orm_bytes = b"".join(encode_dxt1_mip_chunked(m, 512) for m in downsample_cell_isolated(orm_atlas, ORM_MIPS))
    p_orm = os.path.join(OUT_DIR, "arch_orm_dxt1.bin")
    with open(p_orm, "wb") as f:
        f.write(orm_bytes)
    print(f"Wrote {p_orm} ({len(orm_bytes)/(1024*1024):.2f} MB)")

    print(f"Done arch PBR atlas in {time.time()-t0:.1f}s")


if __name__ == "__main__":
    main()
