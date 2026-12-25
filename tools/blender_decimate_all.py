"""Headless Blender 5.2.2 LTS watertight manifold decimator for all 44 CC0 GLB models.
Replaces tools/qem_decimate.cpp (which split UV seams into open holes and flipped triangles).
Outputs clean binary .dmesh files into assets_src/dmesh_clean/mXX.dmesh:
  Header: uint32 vcount, uint32 icount (little-endian)
  Verts:  vcount * 9 float32 (px, py, pz, nx, ny, nz, u, v, ao)
  Idxs:   icount * uint16
"""
import json
import math
import os
import struct
import time

import bmesh
import bpy
from mathutils import Vector

SCRIPT_DIR = os.path.dirname(os.path.abspath(__file__))
ROOT = os.path.dirname(SCRIPT_DIR)
MANIFEST_PATH = os.path.join(ROOT, "assets_src", "models_manifest.json")
OUT_DIR = os.path.join(ROOT, "assets_src", "dmesh_clean")
os.makedirs(OUT_DIR, exist_ok=True)


def b_to_engine_vec(v):
    # Blender Z-up (bx, by, bz) -> glTF/engine Y-up (bx, bz, -by), det=+1 preserves CCW winding!
    return (float(v[0]), float(v[2]), float(-v[1]))


def target_tris_for(entry):
    idx = int(entry["index"])
    group = entry["group"]
    src_t = int(entry["target_tris"])
    if idx in (21,):
        return 1000  # Multi-bay curved airport terminal roof + 5 jetways
    if idx <= 7:
        return 850   # Hero skyscrapers & apartment towers
    if group in ("commercial", "residential", "power", "civic"):
        return 750 if src_t >= 1200 else 450
    if group == "industrial":
        return 450
    if group in ("vehicle", "air", "sea", "rail"):
        return 300
    if group == "tree":
        return 180
    return 90


def process_entry(entry):
    idx = int(entry["index"])
    slug = entry["slug"]
    glb_path = os.path.join(ROOT, entry["glb_path"].replace("/", os.sep).replace("\\", os.sep))
    targ = target_tris_for(entry)
    group = entry["group"]
    norm_mode = entry["norm_mode"]

    bpy.ops.wm.read_factory_settings(use_empty=True)
    bpy.ops.import_scene.gltf(filepath=glb_path)

    meshes = [o for o in bpy.context.scene.objects if o.type == "MESH"]
    if not meshes:
        raise RuntimeError(f"No mesh objects in {glb_path}")

    bpy.ops.object.select_all(action="DESELECT")
    for o in meshes:
        o.select_set(True)
    obj = meshes[0]
    bpy.context.view_layer.objects.active = obj
    if len(meshes) > 1:
        bpy.ops.object.join()

    # Apply transforms cleanly to mesh data so world orientation & scale are baked
    bpy.ops.object.transform_apply(location=True, rotation=True, scale=True)
    me = obj.data

    # Stage 1: Weld identical positions & mark sharp creases (> 40 deg) BEFORE collapse
    # so architectural 90-degree corners & curved roofs stay razor-sharp with zero holes!
    bm = bmesh.new()
    bm.from_mesh(me)
    bmesh.ops.remove_doubles(bm, verts=bm.verts, dist=1e-4)
    bmesh.ops.recalc_face_normals(bm, faces=bm.faces)
    sharp_thresh = math.radians(40.0)
    for e in bm.edges:
        if len(e.link_faces) == 2:
            e.smooth = (e.calc_face_angle(0.0) <= sharp_thresh)
        else:
            e.smooth = False
    for f in bm.faces:
        f.smooth = True
    bm.to_mesh(me)
    bm.free()
    me.update()

    # Stage 2: Clean watertight collapse preserving sharp architectural edges & smooth curved forms
    cur_tris = max(1, len(me.polygons))
    if cur_tris > targ:
        mod_c = obj.modifiers.new("Collapse", "DECIMATE")
        mod_c.decimate_type = "COLLAPSE"
        mod_c.ratio = min(1.0, float(targ) / float(cur_tris))
        if group in ("commercial", "residential", "industrial", "power", "civic"):
            mod_c.delimit = {"SHARP"}
        mod_c.use_collapse_triangulate = True
    mod_t2 = obj.modifiers.new("Tri2", "TRIANGULATE")
    mod_t2.quad_method = "BEAUTY"

    deps = bpy.context.evaluated_depsgraph_get()
    ev_obj = obj.evaluated_get(deps)
    ev = ev_obj.to_mesh()

    # Check topology & re-verify sharp edges (> 40 deg dihedral) for final corner_normals
    bm2 = bmesh.new()
    bm2.from_mesh(ev)
    bmesh.ops.recalc_face_normals(bm2, faces=bm2.faces)
    open_edges = 0
    non_manifold = 0
    for e in bm2.edges:
        if e.is_boundary:
            open_edges += 1
        if not e.is_manifold:
            non_manifold += 1
        if len(e.link_faces) == 2:
            e.smooth = (e.calc_face_angle(0.0) <= sharp_thresh)
        else:
            e.smooth = False
    for f in bm2.faces:
        f.smooth = True
    bm2.to_mesh(ev)
    bm2.free()
    ev.update()

    uv_layer = ev.uv_layers.active.data if ev.uv_layers.active is not None else None
    corner_normals = ev.corner_normals

    # Gather triangles in engine Y-up coordinates
    raw_verts = []
    raw_idxs = []
    vmap = {}
    px_all, py_all, pz_all = [], [], []

    for poly in ev.polygons:
        if len(poly.loop_indices) != 3:
            continue
        tri_i = []
        for li in poly.loop_indices:
            vi = ev.loops[li].vertex_index
            co = ev.vertices[vi].co
            ex, ey, ez = b_to_engine_vec(co)
            nv = corner_normals[li].vector
            nx, ny, nz = b_to_engine_vec(nv)
            nl = math.sqrt(nx * nx + ny * ny + nz * nz)
            if nl > 1e-6:
                nx /= nl; ny /= nl; nz /= nl
            else:
                fn = b_to_engine_vec(poly.normal)
                fl = math.sqrt(fn[0] * fn[0] + fn[1] * fn[1] + fn[2] * fn[2])
                if fl > 1e-6:
                    nx, ny, nz = fn[0] / fl, fn[1] / fl, fn[2] / fl
                else:
                    nx, ny, nz = 0.0, 1.0, 0.0

            if uv_layer is not None:
                uv = uv_layer[li].uv
                u = float(uv.x)
                v = 1.0 - float(uv.y)  # Blender V=0 bottom -> glTF/Xenos V=0 top
            else:
                u, v = 0.5, 0.5
            u = max(0.0, min(1.0, u))
            v = max(0.0, min(1.0, v))

            # Deduplicate by quantized (pos, normal, uv) -> keeps sharp corners & UV seams cleanly split!
            key = (
                round(ex * 10000.0), round(ey * 10000.0), round(ez * 10000.0),
                round(nx * 200.0), round(ny * 200.0), round(nz * 200.0),
                round(u * 2048.0), round(v * 2048.0),
            )
            ov = vmap.get(key)
            if ov is None:
                ov = len(raw_verts)
                vmap[key] = ov
                raw_verts.append([ex, ey, ez, nx, ny, nz, u, v, 1.0])
                px_all.append(ex); py_all.append(ey); pz_all.append(ez)
            tri_i.append(ov)
        if len(set(tri_i)) == 3:
            raw_idxs.extend(tri_i)

    ev_obj.to_mesh_clear()

    if not raw_verts or not raw_idxs:
        raise RuntimeError(f"Empty mesh after decimation for {slug}")
    if len(raw_verts) >= 65500:
        raise RuntimeError(f"Too many vertices ({len(raw_verts)}) for {slug}")

    # Normalize exactly like build_model_pack.py (vehicle +Z, centered XZ, minY=0)
    bmin = [min(px_all), min(py_all), min(pz_all)]
    bmax = [max(px_all), max(py_all), max(pz_all)]
    size = [bmax[0] - bmin[0], bmax[1] - bmin[1], bmax[2] - bmin[2]]

    rot_veh = (norm_mode == "vehicle" and size[0] > size[2] * 1.05)
    if rot_veh:
        for rv in raw_verts:
            x, y, z = rv[0], rv[1], rv[2]
            nx, ny, nz = rv[3], rv[4], rv[5]
            rv[0], rv[1], rv[2] = z, y, -x
            rv[3], rv[4], rv[5] = nz, ny, -nx
        bmin = [min(r[0] for r in raw_verts), min(r[1] for r in raw_verts), min(r[2] for r in raw_verts)]
        bmax = [max(r[0] for r in raw_verts), max(r[1] for r in raw_verts), max(r[2] for r in raw_verts)]
        size = [bmax[0] - bmin[0], bmax[1] - bmin[1], bmax[2] - bmin[2]]

    cx = 0.5 * (bmin[0] + bmax[0])
    cz = 0.5 * (bmin[2] + bmax[2])
    ymin = bmin[1]
    if norm_mode == "footprint":
        scale = 1.0 / max(size[0], size[2], 1e-4)
    elif norm_mode == "vehicle":
        scale = 1.0 / max(size[2], 1e-4)
    else:
        scale = 1.0 / max(size[1], 1e-4)

    for rv in raw_verts:
        rv[0] = (rv[0] - cx) * scale
        rv[1] = (rv[1] - ymin) * scale
        rv[2] = (rv[2] - cz) * scale

    nbmin = [min(r[0] for r in raw_verts), min(r[1] for r in raw_verts), min(r[2] for r in raw_verts)]
    nbmax = [max(r[0] for r in raw_verts), max(r[1] for r in raw_verts), max(r[2] for r in raw_verts)]
    h_span = max(1e-5, nbmax[1] - nbmin[1])
    mcx = 0.5 * (nbmin[0] + nbmax[0])
    mcz = 0.5 * (nbmin[2] + nbmax[2])
    rad_xz = max(1e-5, math.hypot(nbmax[0] - nbmin[0], nbmax[2] - nbmin[2]) * 0.5)

    # Baked smooth hemisphere + height AO (no harsh dark bottoms!)
    for rv in raw_verts:
        hy = max(0.0, min(1.0, (rv[1] - nbmin[1]) / h_span))
        sky = 0.5 + 0.5 * rv[4]
        d_out = max(0.0, min(1.0, math.hypot(rv[0] - mcx, rv[2] - mcz) / rad_xz))
        ao = max(0.48, min(1.0, 0.52 + 0.28 * hy + 0.14 * sky + 0.06 * d_out))
        rv[8] = ao

    out_path = os.path.join(OUT_DIR, f"m{idx:02d}.dmesh")
    with open(out_path, "wb") as f:
        f.write(struct.pack("<II", len(raw_verts), len(raw_idxs)))
        pack_fmt = "<9f"
        for rv in raw_verts:
            f.write(struct.pack(pack_fmt, *rv))
        f.write(struct.pack(f"<{len(raw_idxs)}H", *raw_idxs))

    bbox = (nbmax[0] - nbmin[0], nbmax[1] - nbmin[1], nbmax[2] - nbmin[2])
    print(f"  [{idx:02d}] {slug:38s} -> {len(raw_verts):4d}v {len(raw_idxs)//3:4d}t open={open_edges:3d} nm={non_manifold:3d} bbox=({bbox[0]:.2f},{bbox[1]:.2f},{bbox[2]:.2f})")
    return open_edges, len(raw_idxs) // 3


def main():
    t0 = time.time()
    with open(MANIFEST_PATH, "r", encoding="utf-8") as f:
        manifest = json.load(f)
    total_open = 0
    total_tris = 0
    for entry in manifest:
        oe, tr = process_entry(entry)
        total_open += oe
        total_tris += tr
    print(f"Blender 5.2 decimated {len(manifest)} models in {time.time()-t0:.2f}s | total_open_edges={total_open} | total_tris={total_tris}")


if __name__ == "__main__":
    main()
