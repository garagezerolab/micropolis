#pragma once
#include <stdint.h>
#include <vector>
#include "generated/model_ids.h"

// Per-vertex format matching dist/assets/models_mesh.bin & instanced.vert (36 bytes/vert).
struct ModelVertex {
    float x, y, z;
    float nx, ny, nz;
    float u, v, ao;
};

// Per-instance format matching instanced.vert stream 1 (48 bytes/instance, ZERO trig in vertex shader!).
struct ModelInstance {
    float px, py, pz, cos_yaw;
    float sx, sy, sz, sin_yaw;
    float tr, tg, tb, emissive; // tr/tg/tb = tint rgb (1,1,1 = neutral), emissive = night glow/window factor
};

// Compact CPU-side instance record emitted by mesh_builder for chunks & dynamic vehicles.
struct ChunkInstance {
    uint16_t model_id;
    uint16_t flags;       // bit 0 = car/vehicle (metallic clearcoat), bit 1 = tree/foliage, bit 2 = building (night windows)
    float px, py, pz;
    float sx, sy, sz;
    float yaw;            // radians around +Y
    float tr, tg, tb;     // tint
    float emissive;       // 0..1
};

struct ModelMeta {
    uint32_t vb_offset;
    uint32_t vert_count;
    uint32_t ib_offset;
    uint32_t idx_count;
    float bbox_w, bbox_h, bbox_d;
};

struct ModelLibrary {
    bool loaded = false;
    ModelMeta meta[MDL_COUNT]{};

    // GPU handles (opaque pointers/offsets populated on Xbox 360)
    volatile uint32_t *vb_mem = nullptr;
    uint32_t vb_addr = 0;
    uint32_t vb_bytes = 0;
    volatile uint32_t *ib_mem = nullptr;
    uint32_t ib_addr = 0;
    void *repeated_indices = nullptr; // XsdkRepeatedIndices[MDL_COUNT]

    bool load_xbox360(const uint8_t *blob, uint32_t blob_bytes);
    void free_xbox360();
};
