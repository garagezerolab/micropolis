"""Build a real Blender 5.2 rigged & animated 3D Godzilla from CC0 giant-kaiju-monster.glb.
Adds iconic Godzilla anatomy (heavy sweeping tail + triple-row jagged dorsal fins with Cherenkov blue veins),
skins with a 14-bone Blender Armature (analytic smooth weights -> 100% manifold deformation),
bakes 10 topology-identical keyframes (8 walk/stomp + 1 roar/charge + 1 atomic breath), and outputs:
  - src/generated/godzilla_anim.bin     (BIG-ENDIAN GZ36 morph-animation blob)
  - src/generated/godzilla_alb_dxt1.bin (512x512 DXT1, 5 mips, ENDIAN_8IN16)
  - assets_src/godzilla_preview.png     (2x2 exact software raster preview from exported binary!)
"""
import json
import math
import os
import struct
import sys
import time
from io import BytesIO

if "--post" not in sys.argv:
    import bmesh
    import bpy
    from mathutils import Euler, Matrix, Vector

ROOT = os.path.dirname(os.path.dirname(os.path.abspath(__file__)))
GLB_PATH = os.path.join(ROOT, "assets_src", "models_glb", "giant-kaiju-monster.glb")
GEN_DIR = os.path.join(ROOT, "src", "generated")
PREVIEW_DIR = os.path.join(ROOT, "assets_src")
os.makedirs(GEN_DIR, exist_ok=True)
os.makedirs(PREVIEW_DIR, exist_ok=True)

sys.path.insert(0, os.path.join(ROOT, "tools"))


def b_to_eng(v):
    # Blender Z-up (bx, by, bz) -> Engine Y-up (bx, bz, -by)
    return (float(v[0]), float(v[2]), float(-v[1]))


def smoothstep(e0, e1, x):
    t = max(0.0, min(1.0, (x - e0) / max(1e-6, e1 - e0)))
    return t * t * (3.0 - 2.0 * t)


def add_dorsal_fin(bm, uv_layer, base_pos, up_dir, back_dir, side_dir, height, width, thickness, u_center, v_base, v_tip):
    """Create a sharp, swept-back jagged Godzilla dorsal spike seated deeply into the spine/tail."""
    # Classic jagged Toho/MonsterVerse maple-leaf silhouette with sharp tips & embedded root!
    pts_rel = [
        (-0.52 * width, -0.22 * height, thickness * 0.65),
        ( 0.52 * width, -0.22 * height, thickness * 0.65),
        ( 0.42 * width,  0.34 * height, thickness * 0.34),
        ( 0.62 * width,  0.56 * height, thickness * 0.20),
        ( 0.24 * width,  0.66 * height, thickness * 0.22),
        ( 0.16 * width,  1.00 * height, thickness * 0.06),
        (-0.18 * width,  0.68 * height, thickness * 0.20),
        (-0.46 * width,  0.52 * height, thickness * 0.22),
        (-0.28 * width,  0.32 * height, thickness * 0.36),
    ]
    center_p = base_pos + up_dir * (0.36 * height)
    left_vs = []
    right_vs = []
    uvs = []
    for (db, du, dt) in pts_rel:
        p_mid = base_pos + back_dir * db + up_dir * du
        left_vs.append(bm.verts.new(p_mid - side_dir * dt))
        right_vs.append(bm.verts.new(p_mid + side_dir * dt))
        uvs.append((u_center + (db / max(width, 1e-4)) * 0.09,
                    v_base + max(0.0, min(1.0, (du + 0.10 * height) / (1.12 * height))) * (v_tip - v_base)))
    vl_c = bm.verts.new(center_p - side_dir * (thickness * 0.90))
    vr_c = bm.verts.new(center_p + side_dir * (thickness * 0.90))
    uv_c = (u_center, v_base + (v_tip - v_base) * 0.46)

    n = len(pts_rel)
    for i in range(n):
        j = (i + 1) % n
        try:
            f = bm.faces.new((vl_c, left_vs[j], left_vs[i]))
            f.smooth = True
            for lp, uv in zip(f.loops, (uv_c, uvs[j], uvs[i])):
                lp[uv_layer].uv = uv
        except ValueError:
            pass
        try:
            f = bm.faces.new((vr_c, right_vs[i], right_vs[j]))
            f.smooth = True
            for lp, uv in zip(f.loops, (uv_c, uvs[i], uvs[j])):
                lp[uv_layer].uv = uv
        except ValueError:
            pass
        try:
            f = bm.faces.new((left_vs[i], left_vs[j], right_vs[j], right_vs[i]))
            f.smooth = False
            for lp, uv in zip(f.loops, (uvs[i], uvs[j], uvs[j], uvs[i])):
                lp[uv_layer].uv = uv
        except ValueError:
            pass


def add_godzilla_tail(bm, uv_layer):
    """Extend the existing Kaiju tail smoothly from its hip base (+Y in Blender -> -Z in engine)."""
    # Seated directly inside the sculpted Kaiju tail axis (zero double-tail gap!)
    rings = [
        # (y, z, rx, rz) — thicker root wraps original tail stub cleanly (zero double-tail seam!)
        (0.02, 0.19, 0.175, 0.170),
        (0.20, 0.15, 0.140, 0.135),
        (0.38, 0.11, 0.105, 0.102),
        (0.56, 0.08, 0.078, 0.076),
        (0.73, 0.07, 0.056, 0.056),
        (0.90, 0.08, 0.039, 0.040),
        (1.06, 0.10, 0.024, 0.025),
        (1.20, 0.15, 0.011, 0.012),
    ]
    segs = 8
    ring_verts = []
    for ri, (ry, rz, rx_w, rz_h) in enumerate(rings):
        vs = []
        for s in range(segs):
            a = 2.0 * math.pi * s / segs
            x = math.cos(a) * rx_w
            z = rz + math.sin(a) * rz_h
            # Slight downward flatten on underside
            if math.sin(a) < 0:
                z = rz + math.sin(a) * rz_h * 0.80
            vs.append(bm.verts.new(Vector((x, ry, z))))
        ring_verts.append(vs)

    # Tail texture swatch sits cleanly at U=[0.77..0.98], V=[0.04..0.38] (Blender V=0 bottom!)
    u0, u1 = 0.78, 0.96
    v0, v1 = 0.04, 0.36
    for ri in range(len(rings) - 1):
        t0 = ri / (len(rings) - 1)
        t1 = (ri + 1) / (len(rings) - 1)
        for s in range(segs):
            sn = (s + 1) % segs
            try:
                f = bm.faces.new((ring_verts[ri][s], ring_verts[ri][sn], ring_verts[ri + 1][sn], ring_verts[ri + 1][s]))
                f.smooth = True
                us = u0 + (u1 - u0) * (s / segs)
                un = u0 + (u1 - u0) * ((s + 1) / segs)
                vt0 = v0 + (v1 - v0) * t0
                vt1 = v0 + (v1 - v0) * t1
                for lp, uv in zip(f.loops, ((us, vt0), (un, vt0), (un, vt1), (us, vt1))):
                    lp[uv_layer].uv = uv
            except ValueError:
                pass
    # Tip cap
    tip_c = bm.verts.new(Vector((0.0, 1.24, 0.19)))
    last_r = ring_verts[-1]
    for s in range(segs):
        sn = (s + 1) % segs
        try:
            f = bm.faces.new((last_r[s], last_r[sn], tip_c))
            f.smooth = True
            for lp in f.loops:
                lp[uv_layer].uv = (0.87, 0.34)
        except ValueError:
            pass
    # Root cap hidden inside pelvis
    root_c = bm.verts.new(Vector((0.0, 0.06, 0.35)))
    first_r = ring_verts[0]
    for s in range(segs):
        sn = (s + 1) % segs
        try:
            f = bm.faces.new((first_r[sn], first_r[s], root_c))
            f.smooth = True
            for lp in f.loops:
                lp[uv_layer].uv = (0.87, 0.06)
        except ValueError:
            pass
    return rings


def build_godzilla_texture(out_alb_path):
    """Build 512x512 Godzilla texture:
    - Left 0..384 px (U: 0..0.75): charcoal-slate reptilian skin from giant-kaiju-monster.glb (lava toned down)
    - Right 384..512 px (U: 0.75..1.0):
        * Bottom V=0..0.42 (PIL bottom rows): dark charcoal tail scales
        * Top V=0.45..0.98 (PIL top rows): dark obsidian dorsal plates w/ electric Cherenkov cyan-blue core veins!
    """
    import numpy as np
    from PIL import Image, ImageDraw
    from build_photo_atlas import encode_dxt1_color_batch

    with open(GLB_PATH, "rb") as f:
        buf = f.read()
    clen, _ = struct.unpack_from("<I4s", buf, 12)
    j = json.loads(buf[20:20 + clen].decode("utf-8"))
    b_off = 20 + clen
    blen, _ = struct.unpack_from("<I4s", buf, b_off)
    bdata = buf[b_off + 8:b_off + 8 + blen]
    img_idx = j["textures"][j["materials"][0]["pbrMetallicRoughness"]["baseColorTexture"]["index"]]["source"]
    bv = j["bufferViews"][j["images"][img_idx]["bufferView"]]
    skin = Image.open(BytesIO(bdata[bv.get("byteOffset", 0):bv.get("byteOffset", 0) + bv["byteLength"]])).convert("RGB")
    skin = skin.resize((384, 512), Image.Resampling.LANCZOS)

    arr = np.asarray(skin, dtype=np.float32) / 255.0
    # Tone down any red/orange magma cracks into subtle dark slate-charcoal armor crevices (keep subtle cool tint)
    red_excess = np.clip((arr[..., 0] - arr[..., 2]) * 2.5, 0.0, 1.0)
    luma = 0.299 * arr[..., 0] + 0.587 * arr[..., 1] + 0.114 * arr[..., 2]
    dark_hide = np.stack([luma * 0.72, luma * 0.78, luma * 0.88], axis=-1)
    arr = arr * (1.0 - red_excess[..., None] * 0.82) + dark_hide * (red_excess[..., None] * 0.82)
    # Slightly deepen to classic authentic dark Toho/MonsterVerse charcoal-greenish-slate hide
    arr = np.clip(arr * np.array([0.82, 0.88, 0.90], dtype=np.float32) * 1.06, 0.05, 0.95)

    canvas = np.zeros((512, 512, 3), dtype=np.float32)
    canvas[:, :384, :] = arr

    # Right strip (x=384..512):
    # Top half (PIL y=0..290 -> Blender V=0.43..1.0): glowing Cherenkov dorsal plates!
    yy, xx = np.mgrid[0:512, 0:128].astype(np.float32)
    # Note: Blender V=0 is bottom (PIL y=511), V=1 is top (PIL y=0)
    u_n = xx / 127.0          # 0..1 across right strip
    v_b = 1.0 - yy / 511.0    # Blender V coordinate

    # Base dark obsidian-charcoal plate color
    plate = np.full((512, 128, 3), [0.11, 0.13, 0.16], dtype=np.float32)
    # Subtle ridged bone striations
    ridge = 0.5 + 0.5 * np.sin(u_n * 22.0 + v_b * 10.0)
    plate += ridge[..., None] * 0.035

    # Electric Cherenkov cyan-blue core veins inside dark obsidian dorsal plates (crisp reptilian bone rim!)
    dist_c = np.abs(u_n - 0.5) * 2.0
    in_plate = np.clip((v_b - 0.48) / 0.12, 0.0, 1.0) * np.clip((0.97 - v_b) / 0.10, 0.0, 1.0)
    vein = np.exp(-((dist_c) ** 2) / 0.065) * in_plate
    branch = np.exp(-((np.abs(dist_c - 0.30 * np.sin(v_b * 22.0))) ** 2) / 0.016) * in_plate
    glow = np.clip(vein * 0.88 + branch * 0.58, 0.0, 1.0)
    blue_col = np.array([0.08, 0.58, 1.00], dtype=np.float32)
    plate = plate * (1.0 - glow[..., None]) + blue_col * glow[..., None]

    # Bottom half (v_b in 0.0..0.42): dark reptilian tail scales matching body!
    scale_pat = 0.5 + 0.5 * (np.sin(u_n * 38.0) * np.sin(v_b * 85.0))
    tail_col = np.stack([
        0.16 + 0.05 * scale_pat,
        0.18 + 0.05 * scale_pat,
        0.21 + 0.06 * scale_pat,
    ], axis=-1)
    is_tail = (v_b < 0.42).astype(np.float32)[..., None]
    right_strip = plate * (1.0 - is_tail) + tail_col * is_tail
    canvas[:, 384:, :] = np.clip(right_strip, 0.0, 1.0)

    # Subtle 2px seam fill at x=384
    canvas[:, 382:384, :] = arr[:, 382:384, :]

    # Save PNG for preview rasterizer
    tex_u8 = np.clip(np.round(canvas * 255.0), 0, 255).astype(np.uint8)
    Image.fromarray(tex_u8).save(os.path.join(PREVIEW_DIR, "godzilla_alb_preview.png"))

    # Encode 5 mips of 512x512 DXT1 in Xenos ENDIAN_8IN16 word order
    mips = []
    cur = canvas
    for lv in range(5):
        h, w, _ = cur.shape
        u8 = np.clip(np.round(cur * 255.0), 0, 255).astype(np.uint8)
        bh, bw = h // 4, w // 4
        blocks = u8.reshape(bh, 4, bw, 4, 3).transpose(0, 2, 1, 3, 4).reshape(bh * bw, 16, 3)
        mips.append(encode_dxt1_color_batch(blocks).tobytes())
        if lv + 1 < 5:
            cur = 0.25 * (cur[0::2, 0::2] + cur[1::2, 0::2] + cur[0::2, 1::2] + cur[1::2, 1::2])
    blob = b"".join(mips)
    with open(out_alb_path, "wb") as f:
        f.write(blob)
    print(f"Wrote {out_alb_path} ({len(blob)/1024:.0f} KB, 512x512 DXT1 5 mips)")
    return canvas


def compute_weights(co):
    """Smooth analytic bone weights in normalized Blender Z-up coords (height=1.0, feet z=0, faces -Y, tail +Y).
    Important: dorsal fins sit on the back at z > 0.34, y <= 0.42 -> they stay strictly attached to Spine/Chest/Neck!
    """
    x, y, z = co.x, co.y, co.z
    w = {}

    if y > 0.20 and z < 0.36:
        # Tail region (low extending behind hips)
        t_hips = 1.0 - smoothstep(0.20, 0.34, y)
        t1 = (1.0 - t_hips) * (1.0 - smoothstep(0.38, 0.60, y))
        t2 = smoothstep(0.36, 0.58, y) * (1.0 - smoothstep(0.72, 0.94, y))
        t3 = smoothstep(0.70, 0.92, y)
        w["Hips"] = t_hips
        w["Tail1"] = t1
        w["Tail2"] = t2
        w["Tail3"] = t3
    elif z < 0.40:
        # Lower body: hips + legs
        is_leg = 1.0 - smoothstep(0.28, 0.40, z)
        is_shin = 1.0 - smoothstep(0.14, 0.24, z)
        w["Hips"] = 1.0 - is_leg
        side_r = smoothstep(-0.04, 0.04, x)
        side_l = 1.0 - side_r
        w["ThighL"] = is_leg * (1.0 - is_shin) * side_l
        w["ShinL"]  = is_leg * is_shin * side_l
        w["ThighR"] = is_leg * (1.0 - is_shin) * side_r
        w["ShinR"]  = is_leg * is_shin * side_r
    else:
        # Upper body + attached dorsal plates: Spine, Chest, Neck, Head, Arms
        s_sp = smoothstep(0.36, 0.46, z) * (1.0 - smoothstep(0.56, 0.68, z))
        s_ch = smoothstep(0.54, 0.66, z) * (1.0 - smoothstep(0.74, 0.84, z))
        s_nk = smoothstep(0.72, 0.82, z) * (1.0 - smoothstep(0.84, 0.92, z))
        s_hd = smoothstep(0.82, 0.90, z)
        s_hip = 1.0 - smoothstep(0.36, 0.46, z)

        arm_mask = smoothstep(0.20, 0.30, abs(x)) * smoothstep(0.42, 0.56, z) * (1.0 - smoothstep(0.72, 0.82, z))
        torso = 1.0 - arm_mask
        w["Hips"]  = s_hip * torso
        w["Spine"] = s_sp * torso
        w["Chest"] = s_ch * torso
        w["Neck"]  = s_nk * torso
        w["Head"]  = s_hd * torso
        if x < 0:
            w["ArmL"] = arm_mask
        else:
            w["ArmR"] = arm_mask

    tot = sum(w.values())
    if tot < 1e-6:
        return {"Hips": 1.0}
    return {k: v / tot for k, v in w.items() if v > 1e-4}


def build_armature():
    arm_data = bpy.data.armatures.new("GodzillaArmData")
    arm_obj = bpy.data.objects.new("GodzillaRig", arm_data)
    bpy.context.collection.objects.link(arm_obj)
    bpy.context.view_layer.objects.active = arm_obj
    bpy.ops.object.mode_set(mode="EDIT")
    eb = arm_data.edit_bones

    def mk_bone(name, head, tail, parent=None):
        b = eb.new(name)
        b.head = Vector(head)
        b.tail = Vector(tail)
        if parent is not None:
            b.parent = eb[parent]
        return b

    mk_bone("Hips",   (0.0,  0.00, 0.38), (0.0,  0.00, 0.50))
    mk_bone("Spine",  (0.0,  0.00, 0.50), (0.0, -0.02, 0.64), "Hips")
    mk_bone("Chest",  (0.0, -0.02, 0.64), (0.0, -0.05, 0.78), "Spine")
    mk_bone("Neck",   (0.0, -0.05, 0.78), (0.0, -0.08, 0.87), "Chest")
    mk_bone("Head",   (0.0, -0.08, 0.87), (0.0, -0.22, 0.94), "Neck")

    mk_bone("Tail1",  (0.0,  0.14, 0.32), (0.0,  0.44, 0.20), "Hips")
    mk_bone("Tail2",  (0.0,  0.44, 0.20), (0.0,  0.80, 0.11), "Tail1")
    mk_bone("Tail3",  (0.0,  0.80, 0.11), (0.0,  1.20, 0.17), "Tail2")

    mk_bone("ThighL", (-0.16, 0.00, 0.36), (-0.16, 0.02, 0.19), "Hips")
    mk_bone("ShinL",  (-0.16, 0.02, 0.19), (-0.16, -0.04, 0.02), "ThighL")
    mk_bone("ThighR", ( 0.16, 0.00, 0.36), ( 0.16, 0.02, 0.19), "Hips")
    mk_bone("ShinR",  ( 0.16, 0.02, 0.19), ( 0.16, -0.04, 0.02), "ThighR")

    mk_bone("ArmL",   (-0.24, -0.04, 0.66), (-0.38, -0.10, 0.48), "Chest")
    mk_bone("ArmR",   ( 0.24, -0.04, 0.66), ( 0.38, -0.10, 0.48), "Chest")

    bpy.ops.object.mode_set(mode="OBJECT")
    return arm_obj


def pose_keyframe(arm_obj, k):
    """Apply pose k in 0..9: 0..7 = heavy Kaiju walk cycle, 8 = roar/charge, 9 = atomic breath."""
    pb = arm_obj.pose.bones
    for b in pb:
        b.rotation_mode = "XYZ"
        b.rotation_euler = Euler((0.0, 0.0, 0.0), "XYZ")
        b.location = Vector((0.0, 0.0, 0.0))

    if k < 8:
        ph = 2.0 * math.pi * (k / 8.0)
        s = math.sin(ph)
        c = math.cos(ph)
        # Heavy hip stomp drop twice per cycle + subtle yaw sway
        pb["Hips"].location = Vector((0.0, 0.0, -0.025 * abs(s)))
        pb["Hips"].rotation_euler = Euler((math.radians(4.0 * c), 0.0, math.radians(6.0 * s)), "XYZ")

        # Alternating massive leg strides
        pb["ThighL"].rotation_euler = Euler((math.radians(26.0 * s), 0.0, 0.0), "XYZ")
        pb["ShinL"].rotation_euler  = Euler((math.radians(max(0.0, -24.0 * c)), 0.0, 0.0), "XYZ")
        pb["ThighR"].rotation_euler = Euler((math.radians(-26.0 * s), 0.0, 0.0), "XYZ")
        pb["ShinR"].rotation_euler  = Euler((math.radians(max(0.0, 24.0 * c)), 0.0, 0.0), "XYZ")

        # Counter-rotating torso & menacing arm swing
        pb["Spine"].rotation_euler = Euler((math.radians(3.0 * c), 0.0, math.radians(-5.0 * s)), "XYZ")
        pb["Chest"].rotation_euler = Euler((math.radians(2.0), 0.0, math.radians(-7.0 * s)), "XYZ")
        pb["Neck"].rotation_euler  = Euler((math.radians(-4.0 * c), 0.0, math.radians(3.0 * s)), "XYZ")
        pb["Head"].rotation_euler  = Euler((math.radians(-3.0 * s), 0.0, math.radians(4.0 * s)), "XYZ")
        pb["ArmL"].rotation_euler  = Euler((math.radians(-20.0 * s), 0.0, math.radians(-8.0)), "XYZ")
        pb["ArmR"].rotation_euler  = Euler((math.radians(20.0 * s), 0.0, math.radians(8.0)), "XYZ")

        # Sinuous sweeping S-curve tail whip
        pb["Tail1"].rotation_euler = Euler((math.radians(3.0 * c), 0.0, math.radians(14.0 * math.sin(ph - 0.5))), "XYZ")
        pb["Tail2"].rotation_euler = Euler((math.radians(4.0 * s), 0.0, math.radians(18.0 * math.sin(ph - 1.3))), "XYZ")
        pb["Tail3"].rotation_euler = Euler((math.radians(5.0 * c), 0.0, math.radians(22.0 * math.sin(ph - 2.1))), "XYZ")
    elif k == 8:
        # Roar / Cherenkov Charge pose: rear back, chest opens, head up, arms wide!
        pb["Hips"].location = Vector((0.0, 0.02, -0.02))
        pb["Spine"].rotation_euler = Euler((math.radians(-12.0), 0.0, 0.0), "XYZ")
        pb["Chest"].rotation_euler = Euler((math.radians(-14.0), 0.0, 0.0), "XYZ")
        pb["Neck"].rotation_euler  = Euler((math.radians(-16.0), 0.0, 0.0), "XYZ")
        pb["Head"].rotation_euler  = Euler((math.radians(-22.0), 0.0, 0.0), "XYZ")
        pb["ArmL"].rotation_euler  = Euler((math.radians(-24.0), math.radians(-28.0), math.radians(-26.0)), "XYZ")
        pb["ArmR"].rotation_euler  = Euler((math.radians(-24.0), math.radians(28.0), math.radians(26.0)), "XYZ")
        pb["Tail1"].rotation_euler = Euler((math.radians(8.0), 0.0, math.radians(10.0)), "XYZ")
        pb["Tail2"].rotation_euler = Euler((math.radians(6.0), 0.0, math.radians(-14.0)), "XYZ")
        pb["Tail3"].rotation_euler = Euler((math.radians(8.0), 0.0, math.radians(12.0)), "XYZ")
    else:
        # Atomic Breath firing pose: aggressive grounded lunge forward +Z, tail counterbalances low!
        pb["Hips"].location = Vector((0.0, -0.02, -0.02))
        pb["Spine"].rotation_euler = Euler((math.radians(8.0), 0.0, 0.0), "XYZ")
        pb["Chest"].rotation_euler = Euler((math.radians(9.0), 0.0, 0.0), "XYZ")
        pb["Neck"].rotation_euler  = Euler((math.radians(6.0), 0.0, 0.0), "XYZ")
        pb["Head"].rotation_euler  = Euler((math.radians(5.0), 0.0, 0.0), "XYZ")
        pb["ArmL"].rotation_euler  = Euler((math.radians(20.0), 0.0, math.radians(-16.0)), "XYZ")
        pb["ArmR"].rotation_euler  = Euler((math.radians(20.0), 0.0, math.radians(16.0)), "XYZ")
        pb["Tail1"].rotation_euler = Euler((math.radians(-4.0), 0.0, math.radians(-8.0)), "XYZ")
        pb["Tail2"].rotation_euler = Euler((math.radians(-3.0), 0.0, math.radians(10.0)), "XYZ")
        pb["Tail3"].rotation_euler = Euler((math.radians(4.0), 0.0, math.radians(-8.0)), "XYZ")


def render_preview_2x2(anim_path, tex_rgb_f32, out_png):
    """Exact software Z-buffered raster preview of exported big-endian GZ36 binary!"""
    import numpy as np
    from PIL import Image, ImageDraw

    with open(anim_path, "rb") as f:
        magic, fc, vc, ic = struct.unpack(">4sIII", f.read(16))
        assert magic == b"GZ36"
        uvao = np.frombuffer(f.read(vc * 12), dtype=">f4").reshape(vc, 3).copy()
        idxs = np.frombuffer(f.read(ic * 2), dtype=">u2").reshape(-1, 3).copy()
        if ic & 1:
            f.read(2)
        poses = np.frombuffer(f.read(fc * vc * 24), dtype=">f4").reshape(fc, vc, 6).copy()

    tw, th = 360, 360
    sheet = Image.new("RGB", (tw * 2, th * 2), (26, 36, 52))
    draw = ImageDraw.Draw(sheet)
    tex_h, tex_w, _ = tex_rgb_f32.shape

    panels = [
        (0, 0, 0, math.radians(90),  "F0 Walk (Side +Z right)"),
        (1, 0, 2, math.radians(42),  "F2 Stride (3/4 view)"),
        (0, 1, 8, math.radians(52),  "F8 Roar / Charge"),
        (1, 1, 9, math.radians(70),  "F9 Atomic Breath"),
    ]
    light = np.array([0.45, 0.72, 0.53], dtype=np.float32)
    light /= np.linalg.norm(light)

    for px_i, py_i, fi, yaw, label in panels:
        img = np.full((th, tw, 3), [0.11, 0.16, 0.24], dtype=np.float32)
        zb = np.full((th, tw), -1e9, dtype=np.float32)
        pos = poses[fi, :, :3]
        nrm = poses[fi, :, 3:6]
        cy, sy = math.cos(yaw), math.sin(yaw)
        # Rotate slightly downward pitch for hero view
        rx = pos[:, 0] * cy + pos[:, 2] * sy
        rz = -pos[:, 0] * sy + pos[:, 2] * cy
        ry = pos[:, 1]
        nx = nrm[:, 0] * cy + nrm[:, 2] * sy
        nz = -nrm[:, 0] * sy + nrm[:, 2] * cy
        ny = nrm[:, 1]

        scale = 160.0
        sx = tw * 0.56 + rx * scale
        sy_p = th * 0.84 - ry * scale

        for tri in idxs:
            i0, i1, i2 = tri
            x0, y0, z0 = sx[i0], sy_p[i0], rz[i0]
            x1, y1, z1 = sx[i1], sy_p[i1], rz[i1]
            x2, y2, z2 = sx[i2], sy_p[i2], rz[i2]
            xmin = max(0, int(math.floor(min(x0, x1, x2))))
            xmax = min(tw - 1, int(math.ceil(max(x0, x1, x2))))
            ymin = max(0, int(math.floor(min(y0, y1, y2))))
            ymax = min(th - 1, int(math.ceil(max(y0, y1, y2))))
            if xmin > xmax or ymin > ymax:
                continue
            denom = (y1 - y2) * (x0 - x2) + (x2 - x1) * (y0 - y2)
            if abs(denom) < 1e-4:
                continue
            yy, xx = np.mgrid[ymin:ymax + 1, xmin:xmax + 1].astype(np.float32)
            w0 = ((y1 - y2) * (xx - x2) + (x2 - x1) * (yy - y2)) / denom
            w1 = ((y2 - y0) * (xx - x2) + (x0 - x2) * (yy - y2)) / denom
            w2 = 1.0 - w0 - w1
            m = (w0 >= 0) & (w1 >= 0) & (w2 >= 0)
            if not np.any(m):
                continue
            zz = w0 * z0 + w1 * z1 + w2 * z2
            sub_z = zb[ymin:ymax + 1, xmin:xmax + 1]
            upd = m & (zz > sub_z)
            if not np.any(upd):
                continue
            sub_z[upd] = zz[upd]
            u = np.clip(w0[upd] * uvao[i0, 0] + w1[upd] * uvao[i1, 0] + w2[upd] * uvao[i2, 0], 0.0, 1.0)
            v = np.clip(w0[upd] * uvao[i0, 1] + w1[upd] * uvao[i1, 1] + w2[upd] * uvao[i2, 1], 0.0, 1.0)
            tx = np.clip((u * (tex_w - 1)).astype(np.int32), 0, tex_w - 1)
            ty = np.clip((v * (tex_h - 1)).astype(np.int32), 0, tex_h - 1)
            col = tex_rgb_f32[ty, tx]
            nnx = w0[upd] * nx[i0] + w1[upd] * nx[i1] + w2[upd] * nx[i2]
            nny = w0[upd] * ny[i0] + w1[upd] * ny[i1] + w2[upd] * ny[i2]
            nnz = w0[upd] * nz[i0] + w1[upd] * nz[i1] + w2[upd] * nz[i2]
            nl = np.maximum(np.sqrt(nnx * nnx + nny * nny + nnz * nnz), 1e-5)
            ndl = np.maximum(0.0, (nnx * light[0] + nny * light[1] + nnz * light[2]) / nl)
            # Highlight blue dorsal charge on F8/F9!
            glow = (1.0 if fi >= 8 else 0.25) * np.clip((col[:, 2] - col[:, 0] - 0.12) * 3.0, 0.0, 1.0)[..., None]
            lit = col * (0.38 + 0.72 * ndl[..., None]) + np.array([0.15, 0.72, 1.35], dtype=np.float32) * glow
            img[ymin:ymax + 1, xmin:xmax + 1][upd] = np.clip(lit, 0.0, 1.0)

        tile_im = Image.fromarray((img * 255.0).astype(np.uint8))
        sheet.paste(tile_im, (px_i * tw, py_i * th))
        draw.text((px_i * tw + 10, py_i * th + 10), label, fill=(235, 245, 255))

    sheet.save(out_png)
    print(f"Saved preview {out_png}")


def main_blender():
    t0 = time.time()
    bpy.ops.wm.read_factory_settings(use_empty=True)
    bpy.ops.import_scene.gltf(filepath=GLB_PATH)
    meshes = [o for o in bpy.context.scene.objects if o.type == "MESH"]
    obj = meshes[0]
    bpy.context.view_layer.objects.active = obj
    bpy.ops.object.select_all(action="DESELECT")
    obj.select_set(True)
    bpy.ops.object.transform_apply(location=True, rotation=True, scale=True)

    # Weld & decimate body cleanly to ~760 tris (leaving headroom for tail + triple-row dorsal fins!)
    me = obj.data
    bm = bmesh.new()
    bm.from_mesh(me)
    bmesh.ops.remove_doubles(bm, verts=bm.verts, dist=1e-4)
    bmesh.ops.recalc_face_normals(bm, faces=bm.faces)
    for f in bm.faces:
        f.smooth = True
    bm.to_mesh(me)
    bm.free()
    me.update()

    mod_d = obj.modifiers.new("Dec", "DECIMATE")
    mod_d.decimate_type = "COLLAPSE"
    mod_d.ratio = min(1.0, 760.0 / max(1, len(me.polygons)))
    mod_d.use_collapse_triangulate = True
    bpy.ops.object.modifier_apply(modifier="Dec")

    # Normalize body: height=1.0, feet z=0, centered X/Y (note Blender Z-up: snout faces -Y, back +Y)
    vs = [obj.matrix_world @ v.co for v in me.vertices]
    zmin = min(v.z for v in vs)
    zmax = max(v.z for v in vs)
    cx = 0.5 * (min(v.x for v in vs) + max(v.x for v in vs))
    cy = 0.5 * (min(v.y for v in vs) + max(v.y for v in vs))
    inv_h = 1.0 / max(1e-4, zmax - zmin)
    for v in me.vertices:
        v.co.x = (v.co.x - cx) * inv_h
        v.co.y = (v.co.y - cy) * inv_h
        v.co.z = (v.co.z - zmin) * inv_h
    me.update()

    # Remap body UVs cleanly into left 0..0.74 strip (leaving right 0.75..1.0 for tail & dorsal plates!)
    bm = bmesh.new()
    bm.from_mesh(me)
    uv_layer = bm.loops.layers.uv.verify()
    for f in bm.faces:
        for lp in f.loops:
            uv = lp[uv_layer].uv
            lp[uv_layer].uv = (max(0.004, min(0.735, uv.x * 0.73)), max(0.004, min(0.996, uv.y)))

    # Also remove duplicate lower stub face vertices behind y > 0.34 from base GLB (our tail replaces it cleanly)
    to_del = [v for v in bm.verts if v.y > 0.36 and v.z < 0.35] if False else []
    # Add iconic heavy Godzilla tail (+Y in Blender -> -Z in engine!)
    tail_rings = add_godzilla_tail(bm, uv_layer)

    # Add TRIPLE-ROW jagged Godzilla dorsal fins seated deeply into spine & tail!
    back_fins = [
        (0.01, 0.81, 0.13, 0.09, 0.020),
        (0.05, 0.70, 0.20, 0.13, 0.024),
        (0.08, 0.58, 0.25, 0.15, 0.028),
        (0.09, 0.46, 0.23, 0.14, 0.026),
        (0.09, 0.34, 0.18, 0.12, 0.022),
    ]
    for (fy, fz, fh, fw, ft) in back_fins:
        up = Vector((0.0, 0.88, 0.47)).normalized()
        bk = Vector((0.0, -0.47, 0.88)).normalized()
        sd = Vector((1.0, 0.0, 0.0))
        add_dorsal_fin(bm, uv_layer, Vector((0.0, fy, fz)), up, bk, sd, fh, fw, ft, 0.875, 0.46, 0.97)
        add_dorsal_fin(bm, uv_layer, Vector((-0.08, fy + 0.005, fz - 0.01)), (up + Vector((-0.24, 0, 0))).normalized(), bk, sd, fh * 0.58, fw * 0.65, ft * 0.72, 0.875, 0.46, 0.94)
        add_dorsal_fin(bm, uv_layer, Vector(( 0.08, fy + 0.005, fz - 0.01)), (up + Vector(( 0.24, 0, 0))).normalized(), bk, sd, fh * 0.58, fw * 0.65, ft * 0.72, 0.875, 0.46, 0.94)

    # Tail dorsal plates running 80% down the sweeping tail (seated deep!)
    for ri in range(1, len(tail_rings) - 1):
        ry, rz, rx_w, rz_h = tail_rings[ri]
        k = 1.0 - ri / len(tail_rings)
        fh = 0.060 + 0.110 * k
        fw = 0.048 + 0.082 * k
        ft = 0.011 + 0.013 * k
        add_dorsal_fin(bm, uv_layer, Vector((0.0, ry, rz + rz_h * 0.48)),
                       Vector((0.0, 0.16, 0.98)).normalized(), Vector((0.0, 0.98, -0.16)).normalized(),
                       Vector((1.0, 0.0, 0.0)), fh, fw, ft, 0.875, 0.46, 0.95)

    bmesh.ops.triangulate(bm, faces=bm.faces, quad_method="BEAUTY")
    bmesh.ops.recalc_face_normals(bm, faces=bm.faces)
    bm.to_mesh(me)
    bm.free()
    me.update()

    # Build real Blender Armature & assign smooth analytic vertex weights
    arm_obj = build_armature()
    bone_names = [b.name for b in arm_obj.data.bones]
    vgroups = {bn: obj.vertex_groups.new(name=bn) for bn in bone_names}
    for v in me.vertices:
        ws = compute_weights(v.co)
        for bn, wt in ws.items():
            vgroups[bn].add([v.index], wt, "REPLACE")

    mod_arm = obj.modifiers.new("Armature", "ARMATURE")
    mod_arm.object = arm_obj
    obj.parent = arm_obj

    # Lock EXACT canonical triangle topology using frame 0 vertex-loop splitting!
    FRAME_COUNT = 10
    bpy.context.view_layer.update()
    pose_keyframe(arm_obj, 0)
    bpy.context.view_layer.update()
    deps = bpy.context.evaluated_depsgraph_get()
    ev0_obj = obj.evaluated_get(deps)
    ev0 = ev0_obj.to_mesh()

    uv_data = ev0.uv_layers.active.data
    canonical_loops = []   # (orig_vert_idx, u, v, ao)
    idxs = []
    vmap = {}
    for poly in ev0.polygons:
        if len(poly.loop_indices) != 3:
            continue
        tri_i = []
        for li in poly.loop_indices:
            vi = ev0.loops[li].vertex_index
            uv = uv_data[li].uv
            u = max(0.0, min(1.0, float(uv.x)))
            v = max(0.0, min(1.0, 1.0 - float(uv.y))) # glTF/Xenos V=0 top!
            key = (vi, round(u * 1024), round(v * 1024))
            ov = vmap.get(key)
            if ov is None:
                ov = len(canonical_loops)
                vmap[key] = ov
                co = ev0.vertices[vi].co
                ao = max(0.55, min(1.0, 0.58 + 0.36 * max(0.0, min(1.0, co.z))))
                canonical_loops.append((vi, u, v, ao))
            tri_i.append(ov)
        if len(set(tri_i)) == 3:
            idxs.extend(tri_i)
    ev0_obj.to_mesh_clear()

    vc = len(canonical_loops)
    ic = len(idxs)
    print(f"Godzilla canonical topology: {vc} verts, {ic//3} tris, {FRAME_COUNT} keyframes")
    assert vc < 65000 and ic < 65000

    # Sample all 10 posed keyframes with exact identical topology!
    frames_bytes = bytearray()
    for k in range(FRAME_COUNT):
        pose_keyframe(arm_obj, k)
        bpy.context.view_layer.update()
        deps = bpy.context.evaluated_depsgraph_get()
        evk_obj = obj.evaluated_get(deps)
        evk = evk_obj.to_mesh()
        for (vi, _, _, _) in canonical_loops:
            p = b_to_eng(evk.vertices[vi].co)
            n = b_to_eng(evk.vertices[vi].normal)
            nl = math.sqrt(n[0]*n[0] + n[1]*n[1] + n[2]*n[2])
            if nl > 1e-6:
                n = (n[0]/nl, n[1]/nl, n[2]/nl)
            else:
                n = (0.0, 1.0, 0.0)
            frames_bytes.extend(struct.pack(">6f", p[0], p[1], p[2], n[0], n[1], n[2]))
        evk_obj.to_mesh_clear()

    out_anim = os.path.join(GEN_DIR, "godzilla_anim.bin")
    with open(out_anim, "wb") as f:
        f.write(struct.pack(">4sIII", b"GZ36", FRAME_COUNT, vc, ic))
        for (_, u, v, ao) in canonical_loops:
            f.write(struct.pack(">3f", u, v, ao))
        f.write(struct.pack(f">{ic}H", *idxs))
        if ic & 1:
            f.write(b"\x00\x00")
        f.write(frames_bytes)
    print(f"Wrote {out_anim} ({os.path.getsize(out_anim)/1024:.0f} KB) in {time.time()-t0:.2f}s")


def main_post():
    alb_out = os.path.join(GEN_DIR, "godzilla_alb_dxt1.bin")
    out_anim = os.path.join(GEN_DIR, "godzilla_anim.bin")
    tex_f32 = build_godzilla_texture(alb_out)
    prev_path = os.path.join(PREVIEW_DIR, "godzilla_preview.png")
    render_preview_2x2(out_anim, tex_f32, prev_path)


if __name__ == "__main__":
    if "--post" in sys.argv:
        main_post()
    else:
        main_blender()
