"""Micropolis 360 - Offline Sony PSP Asset Compiler.

Reads Xbox 360 big-endian assets in src/generated/ and builds native
little-endian, 16x8-swizzled, PSP-hardware-ready assets in src/generated/psp/:
  - psp_world_alb.bin      (512x512 GU_PSM_4444, 4 mips 512..64, preserves soft alpha)
  - psp_arch_alb.bin       (512x512 GU_PSM_5650, 4 mips 512..64)
  - psp_arch_night_alb.bin (256x256 GU_PSM_5650, 3 mips 256..64, baked golden night windows)
  - psp_prop_alb.bin       (512x512 GU_PSM_5650, 4 mips 512..64)
  - psp_godzilla_alb.bin   (256x256 GU_PSM_5650, 3 mips 256..64)
  - psp_models_mesh.bin    (P360: 48 models, canonical scale baked, 24B PSP GE verts)
  - psp_godzilla_anim.bin  (P36G: 10 keyframes pre-scaled by 4.6x, 24B morph source)
  - psp_font_512.h         (512x512 repacked GU_PSM_T8 font atlas, zero glyphs crossing x=512)
  - ICON0.PNG              (144x80 XMB icon)
  - PIC1.PNG               (480x272 XMB background)
Also writes build_preview/psp_atlas_check.png for visual RGB/BGR verification.
"""
import os
import re
import struct
import time
import numpy as np
from PIL import Image

ROOT = os.path.dirname(os.path.dirname(os.path.abspath(__file__)))
GEN_DIR = os.path.join(ROOT, "src", "generated")
PSP_DIR = os.path.join(GEN_DIR, "psp")
PREVIEW_DIR = os.path.join(ROOT, "build_preview")
os.makedirs(PSP_DIR, exist_ok=True)
os.makedirs(PREVIEW_DIR, exist_ok=True)

GRID = 4

# Canonical gameplay scales baked into vertex positions so PSP GE unit normals stay valid!
CANON_SCALES = {
    # 0..7 buildings/skyscrapers
    0: 2.40, 1: 2.40, 2: 2.40, 3: 2.40, 4: 2.40, 5: 2.30, 6: 2.40, 7: 2.40,
    # 8..11 houses
    8: 0.95, 9: 0.95, 10: 0.95, 11: 0.95,
    # 12..23 factories, power, civic, landmarks
    12: 2.40, 13: 2.40, 14: 2.40, 15: 2.40, 16: 2.40, 17: 2.40,
    18: 2.40, 19: 2.40, 20: 2.40, 21: 2.40, 22: 2.40, 23: 2.40,
    # 24..34 road vehicles
    24: 0.45, 25: 0.72, 26: 0.45, 27: 0.45, 28: 0.45, 29: 0.45,
    30: 0.45, 31: 0.45, 32: 0.72, 33: 0.45, 34: 0.65,
    # 35..38 air/sea/rail
    35: 1.55, 36: 0.90, 37: 1.55, 38: 0.90,
    # 39..41 trees
    39: 0.52, 40: 0.52, 41: 0.52,
    # 42..43 street furniture
    42: 0.38, 43: 0.24,
    # 44..47 extra infra/ruins
    44: 2.40, 45: 2.40, 46: 2.55, 47: 1.00,
}


def decode_dxt1_blocks(raw_bytes, w, h):
    """Decode ENDIAN_8IN16 big-endian-word DXT1 mip to (h, w, 3) float32 RGB in [0,1]."""
    bh, bw = h // 4, w // 4
    n = bh * bw
    words = np.frombuffer(raw_bytes, dtype=">u2", count=n * 4).reshape(n, 4)
    p0 = words[:, 0].astype(np.uint32)
    p1 = words[:, 1].astype(np.uint32)
    bits = words[:, 2].astype(np.uint32) | (words[:, 3].astype(np.uint32) << np.uint32(16))

    def unpack565(c):
        r = ((c >> 11) & 31).astype(np.float32) * (1.0 / 31.0)
        g = ((c >> 5) & 63).astype(np.float32) * (1.0 / 63.0)
        b = (c & 31).astype(np.float32) * (1.0 / 31.0)
        return np.stack([r, g, b], axis=1)

    c0 = unpack565(p0)
    c1 = unpack565(p1)
    pal = np.empty((n, 4, 3), dtype=np.float32)
    pal[:, 0] = c0
    pal[:, 1] = c1
    m4 = (p0 > p1)[:, None]
    pal[:, 2] = np.where(m4, (2.0 * c0 + c1) / 3.0, 0.5 * (c0 + c1))
    pal[:, 3] = np.where(m4, (c0 + 2.0 * c1) / 3.0, 0.0)

    idx = np.empty((n, 16), dtype=np.uint32)
    for k in range(16):
        idx[:, k] = (bits >> np.uint32(2 * k)) & np.uint32(3)

    rows = np.arange(n)[:, None]
    pixels = pal[rows, idx]  # (n, 16, 3)
    return pixels.reshape(bh, bw, 4, 4, 3).transpose(0, 2, 1, 3, 4).reshape(h, w, 3)


def decode_bc4_blocks(words_u16):
    """Decode (n, 4) uint16 big-endian-recovered BC4/DXT5 alpha words to (n, 16) float32 in [0,1]."""
    n = words_u16.shape[0]
    a0 = (words_u16[:, 0] & 0xFF).astype(np.float32)
    a1 = ((words_u16[:, 0] >> 8) & 0xFF).astype(np.float32)
    bits = (
        words_u16[:, 1].astype(np.uint64)
        | (words_u16[:, 2].astype(np.uint64) << np.uint64(16))
        | (words_u16[:, 3].astype(np.uint64) << np.uint64(32))
    )
    gt = (a0 > a1)[:, None]
    pal = np.empty((n, 8), dtype=np.float32)
    pal[:, 0] = a0
    pal[:, 1] = a1
    for i in range(1, 7):
        v8 = ((7 - i) * a0 + i * a1) / 7.0
        if i <= 4:
            v6 = ((5 - i) * a0 + i * a1) / 5.0
        elif i == 5:
            v6 = np.zeros(n, dtype=np.float32)
        else:
            v6 = np.full(n, 255.0, dtype=np.float32)
        pal[:, i + 1] = np.where(gt[:, 0], v8, v6)

    idx = np.empty((n, 16), dtype=np.uint32)
    for k in range(16):
        idx[:, k] = (bits >> np.uint64(3 * k)) & np.uint64(7)
    rows = np.arange(n)[:, None]
    return np.clip(pal[rows, idx] / 255.0, 0.0, 1.0)


def decode_dxt5_blocks(raw_bytes, w, h):
    """Decode ENDIAN_8IN16 DXT5 mip to (h, w, 4) float32 RGBA in [0,1]."""
    bh, bw = h // 4, w // 4
    n = bh * bw
    words = np.frombuffer(raw_bytes, dtype=">u2", count=n * 8).reshape(n, 8)
    alpha = decode_bc4_blocks(words[:, 0:4])
    c_words = words[:, 4:8]
    p0 = c_words[:, 0].astype(np.uint32)
    p1 = c_words[:, 1].astype(np.uint32)
    bits = c_words[:, 2].astype(np.uint32) | (c_words[:, 3].astype(np.uint32) << np.uint32(16))

    def unpack565(c):
        r = ((c >> 11) & 31).astype(np.float32) * (1.0 / 31.0)
        g = ((c >> 5) & 63).astype(np.float32) * (1.0 / 63.0)
        b = (c & 31).astype(np.float32) * (1.0 / 31.0)
        return np.stack([r, g, b], axis=1)

    c0 = unpack565(p0)
    c1 = unpack565(p1)
    pal = np.empty((n, 4, 3), dtype=np.float32)
    pal[:, 0] = c0
    pal[:, 1] = c1
    m4 = (p0 > p1)[:, None]
    pal[:, 2] = np.where(m4, (2.0 * c0 + c1) / 3.0, 0.5 * (c0 + c1))
    pal[:, 3] = np.where(m4, (c0 + 2.0 * c1) / 3.0, 0.0)

    idx = np.empty((n, 16), dtype=np.uint32)
    for k in range(16):
        idx[:, k] = (bits >> np.uint32(2 * k)) & np.uint32(3)
    rows = np.arange(n)[:, None]
    rgb = pal[rows, idx]
    rgba = np.concatenate([rgb, alpha[:, :, None]], axis=2)
    return rgba.reshape(bh, bw, 4, 4, 4).transpose(0, 2, 1, 3, 4).reshape(h, w, 4)


def mip_offset_and_size(base_sz, mip_idx, bpb):
    off = 0
    sz = base_sz
    for lv in range(mip_idx + 1):
        blocks = (sz + 3) // 4
        nbytes = blocks * blocks * bpb
        if lv == mip_idx:
            return off, nbytes, sz
        off += nbytes
        sz = max(1, sz // 2)
    raise ValueError("mip out of range")


def grade_diorama(rgb):
    """Gentle SimCity 2013 contrast/saturation lift (+8% sat) for non-ACES sRGB fixed-function."""
    luma = (0.299 * rgb[..., 0] + 0.587 * rgb[..., 1] + 0.114 * rgb[..., 2])[..., None]
    c = luma + (rgb - luma) * 1.08
    c = np.clip((c - 0.5) * 1.05 + 0.52, 0.0, 1.0)
    return c


def downsample_cell_isolated(img, levels, grid=GRID):
    mips = [img]
    cur = img
    ch = img.shape[2]
    for _ in range(1, levels):
        h, w = cur.shape[:2]
        nh, nw = h // 2, w // 2
        nxt = np.empty((nh, nw, ch), dtype=np.float32)
        if grid > 1:
            cs_s, cs_d = h // grid, nh // grid
            for cy in range(grid):
                for cx in range(grid):
                    sub = cur[cy * cs_s:(cy + 1) * cs_s, cx * cs_s:(cx + 1) * cs_s]
                    nxt[cy * cs_d:(cy + 1) * cs_d, cx * cs_d:(cx + 1) * cs_d] = 0.25 * (
                        sub[0::2, 0::2] + sub[1::2, 0::2] + sub[0::2, 1::2] + sub[1::2, 1::2]
                    )
        else:
            nxt = 0.25 * (cur[0::2, 0::2] + cur[1::2, 0::2] + cur[0::2, 1::2] + cur[1::2, 1::2])
        mips.append(nxt)
        cur = nxt
    return mips


def pack_psp_5650(rgb_f32):
    """PSP GU_PSM_5650: bits 0..4 = R, 5..10 = G, 11..15 = B (ABGR order, NOT RGB565!)."""
    u8 = np.clip(np.round(rgb_f32 * 255.0), 0, 255).astype(np.uint16)
    r5 = (u8[..., 0] >> 3) & 0x1F
    g6 = (u8[..., 1] >> 2) & 0x3F
    b5 = (u8[..., 2] >> 3) & 0x1F
    return ((b5 << 11) | (g6 << 5) | r5).astype("<u2")


def pack_psp_4444(rgba_f32):
    """PSP GU_PSM_4444: bits 0..3 = R, 4..7 = G, 8..11 = B, 12..15 = A."""
    u8 = np.clip(np.round(rgba_f32 * 255.0), 0, 255).astype(np.uint16)
    r4 = (u8[..., 0] >> 4) & 0xF
    g4 = (u8[..., 1] >> 4) & 0xF
    b4 = (u8[..., 2] >> 4) & 0xF
    a4 = (u8[..., 3] >> 4) & 0xF
    return ((a4 << 12) | (b4 << 8) | (g4 << 4) | r4).astype("<u2")


def swizzle_psp(arr_u16):
    """Hardware-native PSP 16-byte x 8-row tile swizzle."""
    h, w = arr_u16.shape
    raw = arr_u16.tobytes()
    row_bytes = w * 2
    assert row_bytes % 16 == 0 and h % 8 == 0, f"bad swizzle shape {h}x{w} ({row_bytes}B)"
    bx_count = row_bytes // 16
    by_count = h // 8
    src = np.frombuffer(raw, dtype=np.uint8).reshape(by_count, 8, bx_count, 16)
    return np.ascontiguousarray(src.transpose(0, 2, 1, 3)).tobytes()


def write_swizzled_mip_blob(path, base_img, levels, fmt, grid=GRID):
    mips = downsample_cell_isolated(base_img, levels, grid=grid)
    out = bytearray()
    for lv, m in enumerate(mips):
        packed = pack_psp_4444(m) if fmt == "4444" else pack_psp_5650(m)
        sw = swizzle_psp(packed)
        out.extend(sw)
    with open(path, "wb") as f:
        f.write(out)
    print(f"  wrote {os.path.basename(path):24s} {base_img.shape[1]}x{base_img.shape[0]} {fmt} {levels} mips -> {len(out):7d} B")
    return mips[0]


def synthesize_arch_night(arch_rgba_512):
    """Bake crisp warm night skyscraper windows onto a 256x256 arch atlas."""
    # Downsample 512 -> 256 cleanly per cell
    arch_256 = downsample_cell_isolated(arch_rgba_512, 2, grid=GRID)[1]
    rgb = arch_256[..., :3]
    alpha = arch_256[..., 3]

    # Cool midnight slate for solid walls
    dark = np.stack([rgb[..., 0] * 0.24, rgb[..., 1] * 0.28, rgb[..., 2] * 0.40], axis=-1)

    # Deterministic fine architectural window block grid (4x4 texel panes)
    h, w = alpha.shape
    blk_y = np.arange(h) // 3
    blk_x = np.arange(w) // 3
    yy, xx = np.meshgrid(blk_y, blk_x, indexing="ij")
    hv = ((xx * 374761393 + yy * 668265263) ^ 0x5BF03635) & 0xFFFFFFFF
    hv = ((hv ^ (hv >> 13)) * 1274126177) & 0xFFFFFFFF
    hv = (hv ^ (hv >> 16)) & 0xFF
    lit = (hv < 140)  # ~55% of panes lit
    warm_cream = (hv < 46)

    glow_amber = np.array([1.00, 0.80, 0.45], dtype=np.float32)
    glow_cream = np.array([0.95, 0.88, 0.72], dtype=np.float32)
    win_col = np.where(warm_cream[..., None], glow_cream, glow_amber)

    # Subtle variation per window
    flick = (0.72 + (hv.astype(np.float32) / 255.0) * 0.28)[..., None]
    win_lit = np.clip(win_col * flick, 0.0, 1.0)

    is_glass = (alpha < 0.45)
    # Dark unlit glass gets deep reflective navy-blue tint
    unlit_glass = np.array([0.06, 0.10, 0.18], dtype=np.float32)
    glass_col = np.where(lit[..., None], win_lit, unlit_glass)
    out = np.where(is_glass[..., None], glass_col, dark)
    return np.clip(out, 0.0, 1.0)


def build_models():
    src = os.path.join(GEN_DIR, "models_mesh.bin")
    with open(src, "rb") as f:
        blob = f.read()
    magic, ver, count, vb_tot = struct.unpack_from(">4sIII", blob, 0)
    assert magic == b"M360" and ver == 1 and count == 48, f"bad M360: {magic} {ver} {count}"

    entries_off = 16
    vb_off_src = entries_off + count * 32
    ib_off_src = vb_off_src + vb_tot

    out_vb = bytearray()
    out_ib = bytearray()
    out_entries = bytearray()
    total_tris = 0

    for i in range(count):
        e_vb, vc, e_ib, ic, bw, bh, bd, _ = struct.unpack_from(">IIIIffff", blob, entries_off + i * 32)
        cs = float(CANON_SCALES.get(i, 1.0))

        # Source ModelVertex: 9 big-endian floats = (x, y, z, nx, ny, nz, u, v, ao)
        verts_src = np.frombuffer(blob, dtype=">f4", count=vc * 9, offset=vb_off_src + e_vb).reshape(vc, 9)
        pos = verts_src[:, 0:3].astype(np.float32) * cs
        nrm = verts_src[:, 3:6].astype(np.float32)
        nlen = np.maximum(np.linalg.norm(nrm, axis=1, keepdims=True), 1e-5)
        nrm_i8 = np.clip(np.round((nrm / nlen) * 127.0), -127, 127).astype(np.int8)
        uv = verts_src[:, 6:8].astype(np.float32)

        # Pack PSP 24-byte vertex: float u, v; int8 nx, ny, nz, pad; float x, y, z
        cur_vb_off = len(out_vb)
        v_buf = bytearray(vc * 24)
        for v in range(vc):
            struct.pack_into("<ffbbbbfff", v_buf, v * 24,
                             float(uv[v, 0]), float(uv[v, 1]),
                             int(nrm_i8[v, 0]), int(nrm_i8[v, 1]), int(nrm_i8[v, 2]), 0,
                             float(pos[v, 0]), float(pos[v, 1]), float(pos[v, 2]))
        out_vb.extend(v_buf)
        while len(out_vb) % 16 != 0:
            out_vb.append(0)

        idxs = np.frombuffer(blob, dtype=">u2", count=ic, offset=ib_off_src + e_ib).astype("<u2")
        cur_ib_off = len(out_ib)
        out_ib.extend(idxs.tobytes())
        while len(out_ib) % 16 != 0:
            out_ib.append(0)

        out_entries.extend(struct.pack("<IIIIffff", cur_vb_off, vc, cur_ib_off, ic,
                                       cs, float(bw * cs), float(bh * cs), float(bd * cs)))
        total_tris += ic // 3

    dst = os.path.join(PSP_DIR, "psp_models_mesh.bin")
    with open(dst, "wb") as f:
        f.write(struct.pack("<4sIIII", b"P360", 1, count, len(out_vb), len(out_ib)))
        f.write(out_entries)
        f.write(out_vb)
        f.write(out_ib)
    print(f"  wrote psp_models_mesh.bin      48 models, {total_tris} tris -> {os.path.getsize(dst):7d} B")


def build_godzilla():
    src = os.path.join(GEN_DIR, "godzilla_anim.bin")
    with open(src, "rb") as f:
        blob = f.read()
    magic, fc, vc, ic = struct.unpack_from(">4sIII", blob, 0)
    assert magic == b"GZ36", f"bad GZ36: {magic}"

    off = 16
    uvao = np.frombuffer(blob, dtype=">f4", count=vc * 3, offset=off).reshape(vc, 3)
    off += vc * 12
    uv = uvao[:, 0:2].astype("<f4")
    idxs = np.frombuffer(blob, dtype=">u2", count=ic, offset=off).astype("<u2")
    off += ic * 2
    if ic & 1:
        off += 2

    poses_src = np.frombuffer(blob, dtype=">f4", count=fc * vc * 6, offset=off).reshape(fc, vc, 6).astype(np.float32)
    # Pre-scale Godzilla by 4.6x so runtime GU_MODEL scale is exact (1, 1, 1)!
    poses_out = poses_src.copy()
    poses_out[:, :, 0:3] *= 4.6
    nlen = np.maximum(np.linalg.norm(poses_out[:, :, 3:6], axis=2, keepdims=True), 1e-5)
    poses_out[:, :, 3:6] /= nlen

    ib_bytes = bytearray(idxs.tobytes())
    while len(ib_bytes) % 16 != 0:
        ib_bytes.append(0)

    dst = os.path.join(PSP_DIR, "psp_godzilla_anim.bin")
    with open(dst, "wb") as f:
        f.write(struct.pack("<4sIII", b"P36G", fc, vc, ic))
        f.write(uv.tobytes())
        f.write(ib_bytes)
        f.write(poses_out.astype("<f4").tobytes())
    print(f"  wrote psp_godzilla_anim.bin    {fc} frames, {vc}v, {ic//3}t -> {os.path.getsize(dst):7d} B")


def parse_font_array(txt, name):
    m = re.search(rf"static const FontGlyph {name}\[\]\s*=\s*\{{(.*?)\}};", txt, re.S)
    assert m, f"missing {name}"
    glyphs = []
    for g in re.finditer(
        r"\{\s*(\d+)u,\s*(\d+),\s*(\d+),\s*(\d+),\s*(\d+),\s*(-?\d+),\s*(-?\d+),\s*([-\d.]+)f\s*\}",
        m.group(1),
    ):
        glyphs.append([int(g.group(1)), int(g.group(2)), int(g.group(3)), int(g.group(4)),
                       int(g.group(5)), int(g.group(6)), int(g.group(7)), float(g.group(8))])
    return glyphs


def build_font_512():
    src = os.path.join(GEN_DIR, "assets_font.h")
    with open(src, "r", encoding="utf-8") as f:
        txt = f.read()

    g_reg = parse_font_array(txt, "FONT_GLYPHS_REG")
    g_bold = parse_font_array(txt, "FONT_GLYPHS_BOLD")
    m_pix = re.search(r"static const uint8_t FONT_ATLAS_PIXELS\[262144\]\s*=\s*\{(.*?)\};", txt, re.S)
    assert m_pix, "missing FONT_ATLAS_PIXELS"
    src_px = np.fromstring(m_pix.group(1), dtype=np.uint8, sep=",")[:262144].reshape(256, 1024)

    m_fr = re.search(r"FONT_FACE_REG\s*=\s*\{\s*(\d+),\s*(\d+),\s*(\d+),\s*(\d+),", txt)
    m_fb = re.search(r"FONT_FACE_BOLD\s*=\s*\{\s*(\d+),\s*(\d+),\s*(\d+),\s*(\d+),", txt)

    # Shelf-pack all glyphs from REG + BOLD into 512x512 with 2px gutter
    dst_px = np.zeros((512, 512), dtype=np.uint8)
    pad = 2
    cx, cy, shelf_h = pad, pad, 0

    def pack_list(glist):
        nonlocal cx, cy, shelf_h
        out = []
        # Sort tallest first for compact shelf packing, then restore codepoint order
        order = sorted(range(len(glist)), key=lambda idx: -glist[idx][4])
        placed = [None] * len(glist)
        for idx in order:
            cp, sx, sy, sw, sh, ox, oy, adv = glist[idx]
            if sw == 0 or sh == 0:
                placed[idx] = (cp, 0, 0, 0, 0, ox, oy, adv)
                continue
            if cx + sw + pad > 512:
                cx = pad
                cy += shelf_h + pad
                shelf_h = 0
            assert cy + sh + pad <= 512, f"font 512x512 overflow at y={cy + sh}"
            dst_px[cy:cy + sh, cx:cx + sw] = src_px[sy:sy + sh, sx:sx + sw]
            placed[idx] = (cp, cx, cy, sw, sh, ox, oy, adv)
            cx += sw + pad
            if sh > shelf_h:
                shelf_h = sh
        return placed

    p_reg = pack_list(g_reg)
    p_bold = pack_list(g_bold)
    used_h = cy + shelf_h + pad

    dst = os.path.join(PSP_DIR, "psp_font_512.h")
    with open(dst, "w", encoding="utf-8") as f:
        f.write("// Generated by tools/build_psp_assets.py - 512x512 PSP GU_PSM_T8 font atlas\n")
        f.write("#pragma once\n#include <stdint.h>\n\n")
        f.write("static const uint32_t FONT_ATLAS_W = 512;\n")
        f.write("static const uint32_t FONT_ATLAS_H = 512;\n\n")
        f.write("typedef struct {\n    uint32_t codepoint;\n    uint16_t x, y, w, h;\n    int16_t ox, oy;\n    float advance;\n} FontGlyph;\n\n")
        f.write("typedef struct {\n    int pixel_size, ascent, descent, line_height;\n    uint32_t glyph_count;\n    const FontGlyph *glyphs;\n} FontFace;\n\n")
        for name, plist in [("FONT_GLYPHS_REG", p_reg), ("FONT_GLYPHS_BOLD", p_bold)]:
            f.write(f"static const FontGlyph {name}[] = {{\n")
            for cp, x, y, w, h, ox, oy, adv in plist:
                f.write(f"    {{ {cp}u, {x}, {y}, {w}, {h}, {ox}, {oy}, {adv:.3f}f }},\n")
            f.write("};\n\n")
        f.write(f"static const FontFace FONT_FACE_REG = {{ {m_fr.group(1)}, {m_fr.group(2)}, {m_fr.group(3)}, {m_fr.group(4)}, {len(p_reg)}u, FONT_GLYPHS_REG }};\n")
        f.write(f"static const FontFace FONT_FACE_BOLD = {{ {m_fb.group(1)}, {m_fb.group(2)}, {m_fb.group(3)}, {m_fb.group(4)}, {len(p_bold)}u, FONT_GLYPHS_BOLD }};\n\n")
        flat = dst_px.reshape(-1)
        f.write(f"static const uint8_t FONT_ATLAS_PIXELS[{len(flat)}] = {{\n")
        for i in range(0, len(flat), 32):
            chunk = ",".join(str(int(v)) for v in flat[i:i + 32])
            f.write(f"    {chunk},\n")
        f.write("};\n")
    print(f"  wrote psp_font_512.h           {len(p_reg)+len(p_bold)} glyphs packed in 512x{used_h} -> {os.path.getsize(dst):7d} B")


def build_xmb_art():
    poster = os.path.join(ROOT, "dist", "locandina_micropolis360.png")
    im = Image.open(poster).convert("RGB")
    w, h = im.size  # 864x1152

    def crop_fit(tw, th, y_bias=0.38):
        target_ar = tw / th
        crop_h = int(round(w / target_ar))
        y0 = max(0, min(h - crop_h, int(round((h - crop_h) * y_bias))))
        return im.crop((0, y0, w, y0 + crop_h)).resize((tw, th), Image.Resampling.LANCZOS)

    # PIC1: 480x272 landscape showing full title + skyline + Godzilla (y_bias=0.11 avoids clipping title!)
    pic1 = crop_fit(480, 272, y_bias=0.11)
    pic1_path = os.path.join(PSP_DIR, "PIC1.PNG")
    pic1.save(pic1_path, "PNG", optimize=True)

    # ICON0: 144x80 iconic framing (full title + skyline)
    icon0 = crop_fit(144, 80, y_bias=0.09)
    icon0_path = os.path.join(PSP_DIR, "ICON0.PNG")
    icon0.save(icon0_path, "PNG", optimize=True)
    print(f"  wrote ICON0.PNG ({os.path.getsize(icon0_path)} B), PIC1.PNG ({os.path.getsize(pic1_path)} B)")


def main():
    t0 = time.time()
    print("=== Building PSP native assets ===")

    # 1. Decode mip 2 (512x512) of world_albedo_dxt5.bin -> GU_PSM_4444 (preserves particle puff alpha!)
    with open(os.path.join(GEN_DIR, "world_albedo_dxt5.bin"), "rb") as f:
        wb = f.read()
    off, sz, dim = mip_offset_and_size(2048, 2, 16)
    assert dim == 512
    world_512 = decode_dxt5_blocks(wb[off:off + sz], 512, 512)
    world_512[..., :3] = grade_diorama(world_512[..., :3])
    w_chk = write_swizzled_mip_blob(os.path.join(PSP_DIR, "psp_world_alb.bin"), world_512, 4, "4444")

    # 2. Decode mip 2 (512x512) of arch_albedo_dxt5.bin -> GU_PSM_5650 + synthesized 256x256 night atlas
    with open(os.path.join(GEN_DIR, "arch_albedo_dxt5.bin"), "rb") as f:
        ab = f.read()
    off, sz, dim = mip_offset_and_size(2048, 2, 16)
    assert dim == 512
    arch_512 = decode_dxt5_blocks(ab[off:off + sz], 512, 512)
    arch_rgb = grade_diorama(arch_512[..., :3])
    a_chk = write_swizzled_mip_blob(os.path.join(PSP_DIR, "psp_arch_alb.bin"), arch_rgb, 4, "5650")

    arch_night = synthesize_arch_night(arch_512)
    an_chk = write_swizzled_mip_blob(os.path.join(PSP_DIR, "psp_arch_night_alb.bin"), arch_night, 3, "5650")

    # 3. Decode mip 2 (512x512) of models_albedo_dxt1.bin -> GU_PSM_5650
    with open(os.path.join(GEN_DIR, "models_albedo_dxt1.bin"), "rb") as f:
        mb = f.read()
    off, sz, dim = mip_offset_and_size(2048, 2, 8)
    assert dim == 512
    prop_512 = grade_diorama(decode_dxt1_blocks(mb[off:off + sz], 512, 512))
    p_chk = write_swizzled_mip_blob(os.path.join(PSP_DIR, "psp_prop_alb.bin"), prop_512, 4, "5650")

    # 4. Decode mip 1 (256x256) of godzilla_alb_dxt1.bin -> GU_PSM_5650
    with open(os.path.join(GEN_DIR, "godzilla_alb_dxt1.bin"), "rb") as f:
        gb = f.read()
    off, sz, dim = mip_offset_and_size(512, 1, 8)
    assert dim == 256
    gz_256 = grade_diorama(decode_dxt1_blocks(gb[off:off + sz], 256, 256))
    write_swizzled_mip_blob(os.path.join(PSP_DIR, "psp_godzilla_alb.bin"), gz_256, 3, "5650", grid=1)

    # 5. Re-read packed binary blobs & unswizzle to verify exact RGB/BGR bit layout visually!
    def unswizzle_5650(path, w, h):
        with open(path, "rb") as f:
            raw = f.read(w * h * 2)
        rb = w * 2
        bx, by = rb // 16, h // 8
        u8 = np.frombuffer(raw, dtype=np.uint8).reshape(by, bx, 8, 16).transpose(0, 2, 1, 3).reshape(h, w, 2)
        p = u8.view("<u2").reshape(h, w)
        r = ((p & 0x1F) * 255 // 31).astype(np.uint8)
        g = (((p >> 5) & 0x3F) * 255 // 63).astype(np.uint8)
        b = (((p >> 11) & 0x1F) * 255 // 31).astype(np.uint8)
        return np.stack([r, g, b], axis=-1)

    def unswizzle_4444(path, w, h):
        with open(path, "rb") as f:
            raw = f.read(w * h * 2)
        rb = w * 2
        bx, by = rb // 16, h // 8
        u8 = np.frombuffer(raw, dtype=np.uint8).reshape(by, bx, 8, 16).transpose(0, 2, 1, 3).reshape(h, w, 2)
        p = u8.view("<u2").reshape(h, w)
        r = ((p & 0xF) * 17).astype(np.uint8)
        g = (((p >> 4) & 0xF) * 17).astype(np.uint8)
        b = (((p >> 8) & 0xF) * 17).astype(np.uint8)
        return np.stack([r, g, b], axis=-1)

    chk = Image.new("RGB", (512 * 2, 512 * 2))
    chk.paste(Image.fromarray(unswizzle_4444(os.path.join(PSP_DIR, "psp_world_alb.bin"), 512, 512)), (0, 0))
    chk.paste(Image.fromarray(unswizzle_5650(os.path.join(PSP_DIR, "psp_arch_alb.bin"), 512, 512)), (512, 0))
    chk.paste(Image.fromarray(unswizzle_5650(os.path.join(PSP_DIR, "psp_prop_alb.bin"), 512, 512)), (0, 512))
    an_img = Image.fromarray(unswizzle_5650(os.path.join(PSP_DIR, "psp_arch_night_alb.bin"), 256, 256)).resize((512, 512), Image.Resampling.NEAREST)
    chk.paste(an_img, (512, 512))
    chk_path = os.path.join(PREVIEW_DIR, "psp_atlas_check.png")
    chk.save(chk_path)
    print(f"  wrote {chk_path} for visual RGB/BGR verification")

    # 6. Models, Godzilla, Font, XMB Art
    build_models()
    build_godzilla()
    build_font_512()
    build_xmb_art()

    print(f"=== Done PSP assets in {time.time() - t0:.2f}s ===")


if __name__ == "__main__":
    main()
