"""Hybrid AAA Model Pack Compiler for Xbox 360:
- Models 00..23: Razor-sharp watertight AAA architectural models (tools/build_aaa_buildings.py),
  keeping their exact UV coordinates into the 2K CC0 ambientCG arch atlas (arch_albedo_dxt5 / arch_normal_dxn / arch_orm_dxt1).
- Models 24..43: 20 high-res Blender-decimated props (vehicles, aircraft, ship, locomotive, trees, street/traffic lights),
  packed into a 4x4 2048x2048 prop atlas (512x512 per cell = 4x sharper!) with TRUE 16px edge-extruded gutters!
Outputs big-endian Xenos-ready assets into src/generated/:
  - models_mesh.bin
  - models_albedo_dxt1.bin (2048x2048, 5 mips)
  - models_orm_dxt1.bin    (1024x1024, 4 mips)
  - model_ids.h
"""
from concurrent.futures import ThreadPoolExecutor
from io import BytesIO
import json
import os
import struct
import sys
import time
import numpy as np
from PIL import Image

ROOT = os.path.dirname(os.path.dirname(os.path.abspath(__file__)))
MANIFEST_PATH = os.path.join(ROOT, "assets_src", "models_manifest.json")
GEN_DIR = os.path.join(ROOT, "src", "generated")
PREVIEW_DIR = os.path.join(ROOT, "assets_src")

sys.path.insert(0, os.path.join(ROOT, "tools"))
from build_photo_atlas import encode_dxt1_color_batch

GRID = 4
ALB_SIZE = 2048
ALB_CELL = ALB_SIZE // GRID     # 512
ALB_PAD = 16                    # 480x480 inner + 16px edge-extruded gutter
ALB_INNER = ALB_CELL - 2 * ALB_PAD
ALB_MIPS = 5                    # 2048 -> 128

ORM_SIZE = 1024
ORM_CELL = ORM_SIZE // GRID     # 256
ORM_PAD = 8                     # 240x240 inner + 8px edge-extruded gutter
ORM_INNER = ORM_CELL - 2 * ORM_PAD
ORM_MIPS = 4                    # 1024 -> 128

# Pack 20 props (24..43) cleanly onto 16 high-res 512x512 cells:
# Sub-rects are (cell_idx, u0, v0, u1, v1) inside the cell's inner safe area!
PROP_LAYOUT = {
    24: (0,  0.0, 0.0, 1.0, 1.0),   # yellow-taxi-cab
    25: (1,  0.0, 0.0, 1.0, 1.0),   # blue-city-bus
    26: (2,  0.0, 0.0, 1.0, 1.0),   # silver-luxury-suv
    27: (3,  0.0, 0.0, 1.0, 1.0),   # red-suv
    28: (4,  0.0, 0.0, 1.0, 1.0),   # hybrid-hatchback-car
    29: (5,  0.0, 0.0, 1.0, 1.0),   # orange-coupe-car
    30: (6,  0.0, 0.0, 1.0, 1.0),   # european-police-car
    31: (7,  0.0, 0.0, 1.0, 1.0),   # red-paramedic-ambulance
    32: (8,  0.0, 0.0, 1.0, 1.0),   # tiller-ladder-fire-truck
    33: (9,  0.0, 0.0, 1.0, 1.0),   # refrigerated-delivery-van
    34: (10, 0.0, 0.0, 1.0, 1.0),   # semi-truck-tractor
    35: (11, 0.0, 0.0, 1.0, 1.0),   # white-passenger-airplane
    36: (12, 0.0, 0.0, 1.0, 1.0),   # police-helicopter
    37: (13, 0.0, 0.0, 0.48, 1.0),  # cargo-container-ship
    38: (13, 0.52, 0.0, 1.0, 1.0),  # silver-streamlined-diesel-locomotive
    39: (14, 0.0, 0.0, 1.0, 1.0),   # sculpted AAA oak-tree (Cell 14 4-quadrant botanical)
    40: (14, 0.0, 0.0, 1.0, 1.0),   # sculpted AAA alpine spruce/pine-tree (Cell 14 4-quadrant botanical)
    41: (14, 0.0, 0.0, 1.0, 1.0),   # sculpted AAA ornamental maple-tree (Cell 14 4-quadrant botanical)
    42: (15, 0.52, 0.0, 1.0, 0.48), # modern-led-street-light
    43: (15, 0.0, 0.52, 1.0, 1.0),  # three-lamp-traffic-light
}


def load_glb_textures(path):
    with open(path, "rb") as f:
        buf = f.read()
    clen, ctype = struct.unpack_from("<I4s", buf, 12)
    assert ctype == b"JSON"
    j = json.loads(buf[20:20 + clen].decode("utf-8"))
    b_off = 20 + clen
    blen, btype = struct.unpack_from("<I4s", buf, b_off)
    assert btype == b"BIN\x00"
    bin_data = buf[b_off + 8:b_off + 8 + blen]

    def decode_img(img_idx):
        if img_idx is None or img_idx >= len(j.get("images", [])):
            return None
        im_meta = j["images"][img_idx]
        bv = j["bufferViews"][im_meta["bufferView"]]
        off = bv.get("byteOffset", 0)
        return Image.open(BytesIO(bin_data[off:off + bv["byteLength"]])).convert("RGB")

    mat = j["materials"][0] if j.get("materials") else {}
    pbr = mat.get("pbrMetallicRoughness", {})
    texs = j.get("textures", [])

    def tex_img(ref):
        return decode_img(texs[ref["index"]]["source"]) if ref is not None else None

    return tex_img(pbr.get("baseColorTexture")), tex_img(pbr.get("metallicRoughnessTexture"))


def read_dmesh(path):
    with open(path, "rb") as f:
        vc, ic = struct.unpack("<II", f.read(8))
        verts = np.frombuffer(f.read(vc * 36), dtype="<f4").reshape(vc, 9).copy()
        idxs = np.frombuffer(f.read(ic * 2), dtype="<u2").copy()
    return verts, idxs


def pad_edge(arr, pad):
    return np.pad(arr, ((pad, pad), (pad, pad), (0, 0)), mode="edge")


def downsample_cell_isolated_rgb(img, levels):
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


def encode_dxt1_mip_chunked(rgb_f32, chunk_rows=512):
    h, w, _ = rgb_f32.shape
    parts = []
    for y0 in range(0, h, chunk_rows):
        sub = rgb_f32[y0:min(h, y0 + chunk_rows)]
        u8 = np.clip(np.round(sub * 255.0), 0, 255).astype(np.uint8)
        sh = u8.shape[0]
        bh, bw = sh // 4, w // 4
        blocks = u8.reshape(bh, 4, bw, 4, 3).transpose(0, 2, 1, 3, 4).reshape(bh * bw, 16, 3)
        parts.append(encode_dxt1_color_batch(blocks).tobytes())
    return b"".join(parts)


def remap_prop_uvs(verts, cell, su0, sv0, su1, sv1):
    cx, cy = cell & 3, cell >> 2
    cell_u0 = (cx * ALB_CELL + ALB_PAD) / ALB_SIZE
    cell_v0 = (cy * ALB_CELL + ALB_PAD) / ALB_SIZE
    inner_span = ALB_INNER / ALB_SIZE
    u_lo = cell_u0 + su0 * inner_span
    v_lo = cell_v0 + sv0 * inner_span
    u_sp = (su1 - su0) * inner_span
    v_sp = (sv1 - sv0) * inner_span
    verts[:, 6] = u_lo + np.clip(verts[:, 6], 0.0, 1.0) * u_sp
    verts[:, 7] = v_lo + np.clip(verts[:, 7], 0.0, 1.0) * v_sp


def place_sub_with_gutter(canvas, arr, x0, y0, w, h, g=4):
    sub_im = np.asarray(Image.fromarray(np.clip(arr * 255, 0, 255).astype(np.uint8)).resize((max(1, w - 2*g), max(1, h - 2*g)), Image.Resampling.LANCZOS), dtype=np.float32) / 255.0
    padded = np.pad(sub_im, ((g, g), (g, g), (0, 0)), mode="edge")
    canvas[y0:y0+h, x0:x0+w] = padded[:h, :w]


def main():
    t0 = time.time()
    os.makedirs(GEN_DIR, exist_ok=True)
    with open(MANIFEST_PATH, "r", encoding="utf-8") as f:
        manifest = json.load(f)

    # 1. Load 24 AAA hard-surface buildings (00..23) + 4 new AAA infra/disaster models (44..47) preserving arch_atlas UVs!
    EXTRA_AAA = [
        (44, "MDL_SEAPORT",        "seaport-container-terminal"),
        (45, "MDL_AIRPORT_HANGAR", "airport-hangar"),
        (46, "MDL_BRIDGE_TOWER",   "bridge-cable-tower"),
        (47, "MDL_RUINS_PACK",     "collapsed-building-ruins"),
    ]
    total_models = len(manifest) + len(EXTRA_AAA)
    mesh_results = [None] * total_models
    for idx in range(24):
        dmesh = os.path.join(ROOT, "assets_src", "dmesh_clean", f"m{idx:02d}.dmesh")
        verts, idxs = read_dmesh(dmesh)
        bmin, bmax = verts[:, :3].min(axis=0), verts[:, :3].max(axis=0)
        bbox = bmax - bmin
        mesh_results[idx] = (verts, idxs, bbox)
        print(f"  [{idx:02d}] {manifest[idx]['slug']:36s} (AAA)  -> {len(verts):4d}v {len(idxs)//3:4d}t bbox=({bbox[0]:.2f},{bbox[1]:.2f},{bbox[2]:.2f})")
    for idx, enum_nm, slug in EXTRA_AAA:
        dmesh = os.path.join(ROOT, "assets_src", "dmesh_clean", f"m{idx:02d}.dmesh")
        verts, idxs = read_dmesh(dmesh)
        bmin, bmax = verts[:, :3].min(axis=0), verts[:, :3].max(axis=0)
        bbox = bmax - bmin
        mesh_results[idx] = (verts, idxs, bbox)
        print(f"  [{idx:02d}] {slug:36s} (AAA+) -> {len(verts):4d}v {len(idxs)//3:4d}t bbox=({bbox[0]:.2f},{bbox[1]:.2f},{bbox[2]:.2f})")

    # 2. Pack 20 Blender-decimated props (24..43) into high-res 4x4 512px/cell atlas with extruded gutters!
    alb_atlas = np.full((ALB_SIZE, ALB_SIZE, 3), 0.35, dtype=np.float32)
    orm_atlas = np.ones((ORM_SIZE, ORM_SIZE, 3), dtype=np.float32)
    orm_atlas[..., 1] = 0.55
    orm_atlas[..., 2] = 0.15

    # Cache cell inner buffers so shared cells (13, 15) composite cleanly before outer pad_edge!
    alb_inners = {c: np.full((ALB_INNER, ALB_INNER, 3), 0.35, dtype=np.float32) for c in range(16)}
    orm_inners = {c: np.ones((ORM_INNER, ORM_INNER, 3), dtype=np.float32) for c in range(16)}

    for idx in range(24, len(manifest)):
        entry = manifest[idx]
        dmesh = os.path.join(ROOT, "assets_src", "dmesh_clean", f"m{idx:02d}.dmesh")
        verts, idxs = read_dmesh(dmesh)
        bmin, bmax = verts[:, :3].min(axis=0), verts[:, :3].max(axis=0)
        bbox = bmax - bmin

        cell, su0, sv0, su1, sv1 = PROP_LAYOUT[idx]
        remap_prop_uvs(verts, cell, su0, sv0, su1, sv1)
        mesh_results[idx] = (verts, idxs, bbox)

        if idx in (39, 40, 41):
            print(f"  [{idx:02d}] {entry['slug']:36s} (TREE) -> {len(verts):4d}v {len(idxs)//3:4d}t cell=14")
            continue

        alb_im, mr_im = load_glb_textures(os.path.join(ROOT, entry["glb_path"]))
        if alb_im is not None:
            alb_arr = np.asarray(alb_im, dtype=np.float32) / 255.0
            luma = 0.299 * alb_arr[..., 0] + 0.587 * alb_arr[..., 1] + 0.114 * alb_arr[..., 2]
            desat = 0.12 if entry["group"] == "tree" else 0.08
            alb_arr = np.clip(alb_arr * (1.0 - desat) + luma[..., None] * desat, 0.0, 1.0)
        else:
            alb_arr = np.full((128, 128, 3), 0.72, dtype=np.float32)

        if mr_im is not None:
            mr = np.asarray(mr_im.resize((ORM_INNER, ORM_INNER), Image.Resampling.LANCZOS), dtype=np.float32) / 255.0
            orm_arr = np.stack([np.ones((ORM_INNER, ORM_INNER), dtype=np.float32),
                                np.clip(mr[..., 1], 0.10, 1.0),
                                np.clip(mr[..., 2], 0.0, 1.0)], axis=-1)
        else:
            orm_arr = np.ones((ORM_INNER, ORM_INNER, 3), dtype=np.float32)
            orm_arr[..., 1] = 0.55
            orm_arr[..., 2] = 0.15

        full_cell = (su0 == 0.0 and sv0 == 0.0 and su1 == 1.0 and sv1 == 1.0)
        if full_cell:
            alb_inners[cell] = np.asarray(Image.fromarray(np.clip(alb_arr * 255, 0, 255).astype(np.uint8)).resize((ALB_INNER, ALB_INNER), Image.Resampling.LANCZOS), dtype=np.float32) / 255.0
            orm_inners[cell] = orm_arr
        else:
            ax0, ay0 = int(round(su0 * ALB_INNER)), int(round(sv0 * ALB_INNER))
            ax1, ay1 = int(round(su1 * ALB_INNER)), int(round(sv1 * ALB_INNER))
            place_sub_with_gutter(alb_inners[cell], alb_arr, ax0, ay0, ax1 - ax0, ay1 - ay0, g=0)
            ox0, oy0 = int(round(su0 * ORM_INNER)), int(round(sv0 * ORM_INNER))
            ox1, oy1 = int(round(su1 * ORM_INNER)), int(round(sv1 * ORM_INNER))
            place_sub_with_gutter(orm_inners[cell], orm_arr, ox0, oy0, ox1 - ox0, oy1 - oy0, g=0)
        print(f"  [{idx:02d}] {entry['slug']:36s} (PROP) -> {len(verts):4d}v {len(idxs)//3:4d}t cell={cell:02d}")

    # Synthesize crisp 4-quadrant botanical texture for Cell 14 (Oak, Pine, Bark, Maple) + matte organic ORM!
    import build_aaa_trees as bat
    alb_inners[14] = bat.make_botanical_cell14(ALB_INNER)
    orm14 = np.empty((ORM_INNER, ORM_INNER, 3), dtype=np.float32)
    orm14[..., 0] = 0.95
    orm14[..., 1] = 0.84
    orm14[..., 2] = 0.0
    orm_inners[14] = orm14

    for c in range(16):
        cx, cy = c & 3, c >> 2
        alb_atlas[cy*ALB_CELL:(cy+1)*ALB_CELL, cx*ALB_CELL:(cx+1)*ALB_CELL] = pad_edge(alb_inners[c], ALB_PAD)
        orm_atlas[cy*ORM_CELL:(cy+1)*ORM_CELL, cx*ORM_CELL:(cx+1)*ORM_CELL] = pad_edge(orm_inners[c], ORM_PAD)

    # 3. Write BIG-ENDIAN models_mesh.bin (zero-swap Xbox 360 PowerPC loading!)
    vb_blobs = bytearray()
    ib_blobs = bytearray()
    entries_bytes = bytearray()
    for verts, idxs, bbox in mesh_results:
        vb_off = len(vb_blobs)
        ib_off = len(ib_blobs)
        vb_blobs.extend(verts.astype(">f4").tobytes())
        while len(vb_blobs) % 16 != 0:
            vb_blobs.append(0)
        ib_blobs.extend(idxs.astype(">u2").tobytes())
        while len(ib_blobs) % 16 != 0:
            ib_blobs.append(0)
        entries_bytes.extend(struct.pack(">IIIIffff", vb_off, len(verts), ib_off, len(idxs),
                                         float(bbox[0]), float(bbox[1]), float(bbox[2]), 0.0))

    mesh_out = os.path.join(GEN_DIR, "models_mesh.bin")
    with open(mesh_out, "wb") as f:
        f.write(struct.pack(">4sIII", b"M360", 1, len(mesh_results), len(vb_blobs)))
        f.write(entries_bytes)
        f.write(vb_blobs)
        f.write(ib_blobs)
    print(f"Wrote {mesh_out} ({os.path.getsize(mesh_out)/(1024*1024):.2f} MB, vb={len(vb_blobs)/1024:.0f}KB, ib={len(ib_blobs)/1024:.0f}KB)")

    # Write model_ids.h
    hdr_path = os.path.join(GEN_DIR, "model_ids.h")
    with open(hdr_path, "w", encoding="utf-8") as f:
        f.write("#pragma once\n// Auto-generated by tools/build_model_pack.py\n\nenum ModelId {\n")
        for m in manifest:
            f.write(f"    {m['enum']} = {m['index']},\n")
        for idx, enum_nm, _ in EXTRA_AAA:
            f.write(f"    {enum_nm} = {idx},\n")
        f.write(f"    MDL_COUNT = {total_models}\n}};\n")

    Image.fromarray(np.clip(alb_atlas * 255, 0, 255).astype(np.uint8)).resize((1024, 1024), Image.Resampling.LANCZOS).save(
        os.path.join(PREVIEW_DIR, "models_atlas_preview.png")
    )

    alb_bytes = b"".join(encode_dxt1_mip_chunked(m, 512) for m in downsample_cell_isolated_rgb(alb_atlas, ALB_MIPS))
    alb_out = os.path.join(GEN_DIR, "models_albedo_dxt1.bin")
    with open(alb_out, "wb") as f:
        f.write(alb_bytes)
    print(f"Wrote {alb_out} ({len(alb_bytes)/(1024*1024):.2f} MB)")

    orm_bytes = b"".join(encode_dxt1_mip_chunked(m, 512) for m in downsample_cell_isolated_rgb(orm_atlas, ORM_MIPS))
    orm_out = os.path.join(GEN_DIR, "models_orm_dxt1.bin")
    with open(orm_out, "wb") as f:
        f.write(orm_bytes)
    print(f"Wrote {orm_out} ({len(orm_bytes)/(1024*1024):.2f} MB)")

    print(f"Done hybrid model pack in {time.time()-t0:.1f}s")


if __name__ == "__main__":
    main()
