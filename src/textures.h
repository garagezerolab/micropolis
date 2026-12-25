#pragma once
#include <stdint.h>

// APEX 360 TURBO: Balanced Xbox 360 PBR Atlas Specs (100% self-contained in .xex .rodata)
static const uint32_t WORLD_ATLAS_SIZE = 2048;
static const uint32_t WORLD_ATLAS_GRID = 4;
static const uint32_t WORLD_ATLAS_MIPS = 6;   // 2048 -> 64
static const uint32_t WORLD_NORMAL_SIZE = 1024;
static const uint32_t WORLD_NORMAL_MIPS = 5;  // 1024 -> 64
static const uint32_t WORLD_ORM_SIZE = 1024;
static const uint32_t WORLD_ORM_MIPS = 5;     // 1024 -> 64
static const uint32_t MACRO_VAR_SIZE = 512;
static const uint32_t MACRO_VAR_MIPS = 5;     // 512 -> 32
static const uint32_t SKY_CUBE_SIZE = 64;
static const uint32_t SKY_CUBE_MIPS = 4;      // 64 -> 8

static const uint32_t MODEL_ATLAS_SIZE = 2048;
static const uint32_t MODEL_ATLAS_MIPS = 5;   // 2048 -> 128
static const uint32_t MODEL_NORMAL_SIZE = 1024;
static const uint32_t MODEL_NORMAL_MIPS = 4;  // 1024 -> 128
static const uint32_t MODEL_ORM_SIZE = 1024;
static const uint32_t MODEL_ORM_MIPS = 4;     // 1024 -> 128

static const uint32_t ARCH_ATLAS_SIZE = 2048;
static const uint32_t ARCH_ATLAS_MIPS = 5;    // 2048 -> 128
static const uint32_t ARCH_NORMAL_SIZE = 1024;
static const uint32_t ARCH_NORMAL_MIPS = 4;   // 1024 -> 128
static const uint32_t ARCH_ORM_SIZE = 1024;
static const uint32_t ARCH_ORM_MIPS = 4;      // 1024 -> 128

static const uint32_t GODZILLA_TEX_SIZE = 512;
static const uint32_t GODZILLA_TEX_MIPS = 5;  // 512 -> 32

static const uint32_t MSAA_SAMPLES = 1;       // Direct untiled 1280x720 eDRAM with full Hardware Hi-Z (Xbox 360 speed sweet spot!)

enum AtlasCell {
    CELL_WHITE = 0,
    CELL_GRASS = 1,
    CELL_SAND = 2,
    CELL_FOLIAGE = 3,
    CELL_ASPHALT = 4,
    CELL_BRICK = 5,
    CELL_SHINGLE = 6,
    CELL_METAL = 7,
    CELL_WIN_RES = 8,
    CELL_WIN_COM = 9,
    CELL_WIN_APT = 10,
    CELL_WIN_IND = 11,
    CELL_WATER = 12,
    CELL_PUFF = 13,
    CELL_PITCH = 14,
    CELL_GRAVEL = 15,
};

static inline void atlas_uv(int cell, float u, float v, float *out_u, float *out_v) {
    if (u < 0.0f) u = 0.0f;
    else if (u > 1.0f) u = 1.0f;
    if (v < 0.0f) v = 0.0f;
    else if (v > 1.0f) v = 1.0f;
    int cx = cell & 3;
    int cy = cell >> 2;
    const float cell_sz = 1.0f / (float)WORLD_ATLAS_GRID;
    const float pad = 16.0f / (float)WORLD_ATLAS_SIZE;
    float u0 = cx * cell_sz + pad;
    float v0 = cy * cell_sz + pad;
    float span = cell_sz - pad * 2.0f;
    *out_u = u0 + u * span;
    *out_v = v0 + v * span;
}

void generate_world_atlas(uint32_t *dst);
void downsample_world_atlas_mip(const uint32_t *src, uint32_t src_size, uint32_t *dst);

static const uint32_t ROUND_TEX_SIZE = 64;
void generate_rounded_box(uint32_t *dst);

static const uint32_t ICON_ATLAS_W = 1024;
static const uint32_t ICON_ATLAS_H = 64;
static const uint32_t ICON_SIZE = 48;
void generate_icon_atlas(uint32_t *dst);
