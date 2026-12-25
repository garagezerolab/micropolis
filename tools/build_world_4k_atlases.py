"""Build 4K world PBR atlases (DXT5 Albedo, DXN Normal, DXT1 ORM) + Unreal MacroVariation for Xbox 360."""
import os
import sys
import time
import numpy as np
from PIL import Image

ROOT = os.path.dirname(os.path.dirname(os.path.abspath(__file__)))
DIST_ASSETS = os.path.join(ROOT, "src", "generated")
SRC_DIR = os.path.join(ROOT, "assets_src")

sys.path.insert(0, os.path.join(ROOT, "tools"))
import build_photo_atlas as bpa

# Balanced Xbox 360 2K Albedo (512/cell) + 1K Normal/ORM (256/cell) — fits comfortably in self-contained XEX!
GRID = 4
CS_ALB = 512
CS_NRM = 256
CS_ORM = 256
ALB_MIPS = 6  # 2048 -> 64
NRM_MIPS = 5  # 1024 -> 64
ORM_MIPS = 5  # 1024 -> 64


def load_rough(aid, size, rotate=0):
    return bpa.load_gray(aid, size, key="_roughness.", rotate=rotate)


def build_orm_cell(aid, size, rotate=0, metallic=0.0, rough_scale=1.0, rough_bias=0.0):
    ao = bpa.load_gray(aid, size, key="_ambientocclusion.", rotate=rotate)
    r = load_rough(aid, size, rotate=rotate) * rough_scale + rough_bias
    m = np.full((size, size), metallic, dtype=np.float32)
    return np.stack([np.clip(ao, 0.25, 1.0), np.clip(r, 0.08, 1.0), np.clip(m, 0.0, 1.0)], axis=-1)


def build_world_orm():
    orm = np.ones((GRID * CS_ORM, GRID * CS_ORM, 3), dtype=np.float32)
    def put(cell, arr):
        cx, cy = cell & 3, cell >> 2
        orm[cy*CS_ORM:(cy+1)*CS_ORM, cx*CS_ORM:(cx+1)*CS_ORM] = arr

    put(0,  build_orm_cell("Plaster001", CS_ORM, rough_scale=0.95, rough_bias=0.08))
    put(1,  build_orm_cell("Grass004", CS_ORM, rough_scale=1.0, rough_bias=0.08))
    put(2,  build_orm_cell("Ground054", CS_ORM, rough_scale=1.0, rough_bias=0.05))
    put(3,  build_orm_cell("Ground037", CS_ORM, rough_scale=1.0, rough_bias=0.08))
    put(4,  build_orm_cell("Asphalt025A", CS_ORM, rough_scale=0.82, rough_bias=0.05))  # slight realistic asphalt sheen!
    put(5,  build_orm_cell("Bricks097", CS_ORM, rough_scale=0.98, rough_bias=0.05))
    put(6,  build_orm_cell("RoofingTiles013A", CS_ORM, rough_scale=0.90, rough_bias=0.02))
    put(7,  build_orm_cell("CorrugatedSteel009", CS_ORM, rotate=90, metallic=0.72, rough_scale=0.65, rough_bias=0.05))
    put(8,  build_orm_cell("Plaster001", CS_ORM, rough_scale=0.92, rough_bias=0.05))
    put(9,  build_orm_cell("Facade006", CS_ORM, metallic=0.30, rough_scale=0.35, rough_bias=0.05))
    put(10, build_orm_cell("Facade021A", CS_ORM, metallic=0.18, rough_scale=0.50, rough_bias=0.05))
    put(11, build_orm_cell("Concrete034", CS_ORM, rough_scale=0.92, rough_bias=0.05))
    # 12: water (smooth glossy dielectric)
    w = np.ones((CS_ORM, CS_ORM, 3), dtype=np.float32)
    w[..., 1] = 0.08
    w[..., 2] = 0.02
    put(12, w)
    # 13: puff
    put(13, np.ones((CS_ORM, CS_ORM, 3), dtype=np.float32))
    # 14: pitch
    put(14, build_orm_cell("Grass004", CS_ORM, rough_scale=0.95, rough_bias=0.08))
    # 15: gravel
    put(15, build_orm_cell("Gravel041", CS_ORM, rough_scale=1.0, rough_bias=0.05))
    return orm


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
    h, w, _ = rgba_f32.shape
    parts = []
    for y0 in range(0, h, chunk_rows):
        parts.append(bpa.encode_dxt5_mip(rgba_f32[y0:min(h, y0 + chunk_rows)]))
    return b"".join(parts)


def encode_dxn_mip_chunked(nrm_f32, chunk_rows=512):
    h, w, _ = nrm_f32.shape
    parts = []
    for y0 in range(0, h, chunk_rows):
        parts.append(bpa.encode_dxn_mip(nrm_f32[y0:min(h, y0 + chunk_rows)]))
    return b"".join(parts)


def downsample_rgb(img, levels):
    mips = [img]
    cur = img
    for _ in range(1, levels):
        h, w = cur.shape[:2]
        nh, nw = h // 2, w // 2
        nxt = np.empty((nh, nw, 3), dtype=np.float32)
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


def build_macro_variation(size=512, mips=5):
    """Tileable multi-octave value noise (Unreal Engine T_MacroVariation): R=color, G=roughness, B=moisture."""
    rng = np.random.default_rng(2026)
    def tileable_fbm(seed_offset, octaves):
        r = np.random.default_rng(2026 + seed_offset)
        acc = np.zeros((size, size), dtype=np.float32)
        amp = 0.5
        amp_sum = 0.0
        for oc in range(octaves):
            freq = 4 << oc
            grid = r.random((freq, freq), dtype=np.float32)
            # Tileable bilinear upscale via PIL periodic wrap
            pad = np.pad(grid, ((1, 1), (1, 1)), mode="wrap")
            im = Image.fromarray((pad * 255.0).astype(np.uint8)).resize((size + 2 * (size // freq), size + 2 * (size // freq)), Image.Resampling.BICUBIC)
            arr = np.asarray(im, dtype=np.float32) / 255.0
            off = size // freq
            crop = arr[off:off + size, off:off + size]
            acc += crop * amp
            amp_sum += amp
            amp *= 0.52
        acc /= max(amp_sum, 1e-5)
        # Center around 0.5 with natural contrast
        return np.clip((acc - 0.5) * 1.45 + 0.5, 0.0, 1.0)

    r_ch = tileable_fbm(1, 5)
    g_ch = tileable_fbm(2, 5)
    b_ch = tileable_fbm(3, 5)
    rgb = np.stack([r_ch, g_ch, b_ch], axis=-1)
    # Periodic wrap-aware mip chain
    cur = rgb
    blobs = []
    for lv in range(mips):
        blobs.append(encode_dxt1_mip_chunked(cur, chunk_rows=512))
        if lv + 1 < mips:
            cur = 0.25 * (cur[0::2, 0::2] + cur[1::2, 0::2] + cur[0::2, 1::2] + cur[1::2, 1::2])
    return b"".join(blobs)


def main():
    t0 = time.time()
    os.makedirs(DIST_ASSETS, exist_ok=True)
    # Reuse bpa.build_cells directly at 2K albedo (512/cell) & 1K normal (256/cell)!
    bpa.CS_ALB = CS_ALB
    bpa.CS_NRM = CS_NRM
    alb_4k, nrm_2k = bpa.build_cells()

    # Further cool & mute Grass004 (cell 1) and Asphalt (cell 4) for natural aerial photography
    g_cell = alb_4k[0:CS_ALB, CS_ALB:2*CS_ALB, :3]
    gl = 0.299 * g_cell[..., 0] + 0.587 * g_cell[..., 1] + 0.114 * g_cell[..., 2]
    g_cell = g_cell * 0.58 + gl[..., None] * 0.42
    g_cell = np.clip(g_cell * np.array([0.74, 0.80, 0.66], dtype=np.float32), 0.0, 1.0)
    alb_4k[0:CS_ALB, CS_ALB:2*CS_ALB, :3] = g_cell

    a_cell = alb_4k[CS_ALB:2*CS_ALB, 0:CS_ALB, :3]
    alb_4k[CS_ALB:2*CS_ALB, 0:CS_ALB, :3] = np.clip(a_cell * 0.90, 0.0, 1.0)

    print("Encoding world_albedo_dxt5.bin (2048x2048 DXT5, 6 mips) ...")
    alb_mips = bpa.downsample_cell_isolated_rgba(alb_4k, ALB_MIPS)
    alb_bytes = b"".join(encode_dxt5_mip_chunked(m, 512) for m in alb_mips)
    p_alb = os.path.join(DIST_ASSETS, "world_albedo_dxt5.bin")
    with open(p_alb, "wb") as f:
        f.write(alb_bytes)
    print(f"Wrote {p_alb} ({len(alb_bytes)/(1024*1024):.2f} MB)")

    print("Encoding world_normal_dxn.bin (2048x2048 DXN, 5 mips) ...")
    nrm_mips = bpa.downsample_cell_isolated_normal(nrm_2k, NRM_MIPS)
    nrm_bytes = b"".join(encode_dxn_mip_chunked(m, 512) for m in nrm_mips)
    p_nrm = os.path.join(DIST_ASSETS, "world_normal_dxn.bin")
    with open(p_nrm, "wb") as f:
        f.write(nrm_bytes)
    print(f"Wrote {p_nrm} ({len(nrm_bytes)/(1024*1024):.2f} MB)")

    print("Encoding world_orm_dxt1.bin (2048x2048 DXT1, 5 mips) ...")
    orm_2k = build_world_orm()
    orm_mips = downsample_rgb(orm_2k, ORM_MIPS)
    orm_bytes = b"".join(encode_dxt1_mip_chunked(m, 512) for m in orm_mips)
    p_orm = os.path.join(DIST_ASSETS, "world_orm_dxt1.bin")
    with open(p_orm, "wb") as f:
        f.write(orm_bytes)
    print(f"Wrote {p_orm} ({len(orm_bytes)/(1024*1024):.2f} MB)")

    print("Encoding macro_var_dxt1.bin (512x512 DXT1, 5 mips) ...")
    mv_bytes = build_macro_variation(512, 5)
    p_mv = os.path.join(DIST_ASSETS, "macro_var_dxt1.bin")
    with open(p_mv, "wb") as f:
        f.write(mv_bytes)
    print(f"Wrote {p_mv} ({len(mv_bytes)/(1024*1024):.2f} MB)")

    print(f"Done world 4K PBR atlases in {time.time() - t0:.1f}s")


if __name__ == "__main__":
    main()
