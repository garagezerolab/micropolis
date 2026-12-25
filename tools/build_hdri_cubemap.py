"""Download Poly Haven CC0 HDRIs and build prefiltered Xbox 360 A8R8G8B8 cubemaps."""
import json
import os
import struct
import urllib.request
import numpy as np

ROOT = os.path.dirname(os.path.dirname(os.path.abspath(__file__)))
HDRI_DIR = os.path.join(ROOT, "assets_src", "hdris")
DIST_ASSETS = os.path.join(ROOT, "src", "generated")
SIZE = 64
MIPS = 4  # 64, 32, 16, 8

HDRIS = [
    ("sky_day_cube.bin", "citrus_orchard_puresky"),
    ("sky_sunset_cube.bin", "belfast_sunset_puresky"),
]


def download_hdr(slug):
    os.makedirs(HDRI_DIR, exist_ok=True)
    out = os.path.join(HDRI_DIR, f"{slug}_1k.hdr")
    if os.path.exists(out) and os.path.getsize(out) > 10000:
        return out
    req = urllib.request.Request(f"https://api.polyhaven.com/files/{slug}", headers={"User-Agent": "micropolis360/1.0"})
    with urllib.request.urlopen(req, timeout=20) as r:
        meta = json.loads(r.read())
    url = meta["hdri"]["1k"]["hdr"]["url"]
    print(f"Downloading CC0 HDRI {slug}: {url}")
    req2 = urllib.request.Request(url, headers={"User-Agent": "micropolis360/1.0"})
    with urllib.request.urlopen(req2, timeout=45) as r:
        data = r.read()
    with open(out, "wb") as f:
        f.write(data)
    return out


def read_radiance_hdr(path):
    """Pure-Python/NumPy Radiance RGBE .hdr decoder (handles RLE scanlines)."""
    with open(path, "rb") as f:
        raw = f.read()
    idx = 0
    while True:
        nl = raw.index(b"\n", idx)
        line = raw[idx:nl].decode("ascii", "ignore")
        idx = nl + 1
        if line.strip() == "":
            break
    nl = raw.index(b"\n", idx)
    res_line = raw[idx:nl].decode("ascii").strip()
    idx = nl + 1
    parts = res_line.split()
    h = int(parts[1])
    w = int(parts[3])

    rgbe = np.empty((h, w, 4), dtype=np.uint8)
    pos = idx
    for y in range(h):
        if raw[pos] == 2 and raw[pos + 1] == 2 and ((raw[pos + 2] << 8) | raw[pos + 3]) == w:
            pos += 4
            for ch in range(4):
                x = 0
                row = rgbe[y, :, ch]
                while x < w:
                    cnt = raw[pos]
                    pos += 1
                    if cnt > 128:
                        cnt -= 128
                        val = raw[pos]
                        pos += 1
                        row[x:x + cnt] = val
                        x += cnt
                    else:
                        row[x:x + cnt] = np.frombuffer(raw, dtype=np.uint8, count=cnt, offset=pos)
                        pos += cnt
                        x += cnt
        else:
            row_bytes = np.frombuffer(raw, dtype=np.uint8, count=w * 4, offset=pos).reshape(w, 4)
            rgbe[y] = row_bytes
            pos += w * 4

    rgb = rgbe[..., :3].astype(np.float32)
    e = rgbe[..., 3].astype(np.float32)
    scale = np.where(e > 0, np.ldexp(1.0 / 256.0, (e - 128.0).astype(np.int32)), 0.0)
    return rgb * scale[..., None]


def cube_dir(face, u, v):
    # Matches Xenos / Vulkan cubemap face order: +X, -X, +Y, -Y, +Z, -Z
    if face == 0:   x, y, z =  np.ones_like(u), -v, -u
    elif face == 1: x, y, z = -np.ones_like(u), -v,  u
    elif face == 2: x, y, z =  u,  np.ones_like(u),  v
    elif face == 3: x, y, z =  u, -np.ones_like(u), -v
    elif face == 4: x, y, z =  u, -v,  np.ones_like(u)
    else:           x, y, z = -u, -v, -np.ones_like(u)
    n = np.stack([x, y, z], axis=-1)
    n /= np.maximum(np.linalg.norm(n, axis=-1, keepdims=True), 1e-6)
    return n


def sample_equirect(hdr, dirs):
    h, w, _ = hdr.shape
    dx, dy, dz = dirs[..., 0], dirs[..., 1], dirs[..., 2]
    phi = np.arctan2(dz, dx)  # [-pi, pi]
    theta = np.arccos(np.clip(dy, -1.0, 1.0))  # [0, pi]
    fx = ((phi / (2.0 * np.pi)) + 0.5) * w
    fy = (theta / np.pi) * (h - 1)
    x0 = np.floor(fx).astype(np.int32) % w
    x1 = (x0 + 1) % w
    y0 = np.clip(np.floor(fy).astype(np.int32), 0, h - 1)
    y1 = np.clip(y0 + 1, 0, h - 1)
    tx = (fx - np.floor(fx))[..., None]
    ty = (fy - np.floor(fy))[..., None]
    c0 = hdr[y0, x0] * (1.0 - tx) + hdr[y0, x1] * tx
    c1 = hdr[y1, x0] * (1.0 - tx) + hdr[y1, x1] * tx
    return c0 * (1.0 - ty) + c1 * ty


def prefilter_face(hdr, face, sz, roughness):
    lin = (np.arange(sz, dtype=np.float32) + 0.5) / sz * 2.0 - 1.0
    vv, uu = np.meshgrid(lin, lin, indexing="ij")
    n = cube_dir(face, uu, vv)
    if roughness <= 0.02:
        col = sample_equirect(hdr, n)
    else:
        # Cosine/GGX importance-like hemisphere blur via deterministic Hammersley cone samples
        rng = np.random.default_rng(100 + face)
        samples = 24 if sz >= 32 else 40
        up_ref = np.where(np.abs(n[..., 1:2]) > 0.9, np.array([0, 0, 1], np.float32), np.array([0, 1, 0], np.float32))
        t = np.cross(up_ref, n)
        t /= np.maximum(np.linalg.norm(t, axis=-1, keepdims=True), 1e-6)
        b = np.cross(n, t)
        spread = roughness * roughness * 1.15
        acc = np.zeros_like(n)
        wsum = 0.0
        for s in range(samples):
            ang = 2.0 * np.pi * (s / samples) + rng.uniform(0.0, 0.2)
            rad = np.sqrt((s + 0.5) / samples) * spread
            dx, dy = np.cos(ang) * rad, np.sin(ang) * rad
            dz = np.sqrt(max(0.05, 1.0 - rad * rad))
            d = t * dx + b * dy + n * dz
            d /= np.maximum(np.linalg.norm(d, axis=-1, keepdims=True), 1e-6)
            w = dz
            acc += sample_equirect(hdr, d) * w
            wsum += w
        col = acc / max(wsum, 1e-5)

    # Soft HDR compression into sRGB-like [0..1] (alpha stores mild luminance boost for sun highlight!)
    col = np.maximum(col, 0.0)
    # Reinhard extended roll-off preserving crisp sky blues & rich sunset gold
    mapped = col / (1.0 + col * 0.42)
    srgb = np.power(np.clip(mapped, 0.0, 1.0), 1.0 / 2.2)
    luma = 0.299 * col[..., 0] + 0.587 * col[..., 1] + 0.114 * col[..., 2]
    a = np.clip(luma / 6.0, 0.0, 1.0)
    rgba = np.concatenate([srgb, a[..., None]], axis=-1)
    rgba8 = np.clip(rgba * 255.0 + 0.5, 0, 255).astype(np.uint8)
    # Pack A8R8G8B8 big-endian words for Xbox 360 PowerPC / Xenos (A<<24 | R<<16 | G<<8 | B)
    argb = (
        (rgba8[..., 3].astype(np.uint32) << 24)
        | (rgba8[..., 0].astype(np.uint32) << 16)
        | (rgba8[..., 1].astype(np.uint32) << 8)
        | rgba8[..., 2].astype(np.uint32)
    )
    return argb.astype(">u4").tobytes()


def build_cube(out_name, slug):
    hdr_path = download_hdr(slug)
    print(f"Decoding {hdr_path} ...")
    hdr = read_radiance_hdr(hdr_path)
    # Mild exposure normalize so zenith/mid-sky sits cleanly around ~0.65 linear
    med = float(np.median(hdr[: hdr.shape[0] // 2]))
    if med > 0.01:
        hdr = hdr * np.clip(0.55 / med, 0.15, 2.5)
    hdr = np.clip(hdr, 0.0, 24.0)

    out_path = os.path.join(DIST_ASSETS, out_name)
    os.makedirs(DIST_ASSETS, exist_ok=True)
    # Layout: header (magic, size, mips) followed by level-major [face 0..5] A8R8G8B8 big-endian payloads
    with open(out_path, "wb") as f:
        f.write(struct.pack(">4sII", b"CUBE", SIZE, MIPS))
        sz = SIZE
        for lv in range(MIPS):
            rough = lv / max(1, MIPS - 1)
            for face in range(6):
                f.write(prefilter_face(hdr, face, sz, rough))
            sz = max(1, sz >> 1)
    print(f"Wrote {out_path} ({os.path.getsize(out_path) / 1024:.0f} KB)")


def main():
    for out_name, slug in HDRIS:
        build_cube(out_name, slug)


if __name__ == "__main__":
    main()
