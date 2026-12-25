// Micropolis 360 - APEX 360 PRO Xbox 360 (xsdk) Entry Point & Direct-to-eDRAM 2-Pass Xenos Renderer
// Self-contained .xex (embedded assets), watertight Blender 5.2 CC0 models, PowerPC Xenon + VMX128 ASM,
// direct untiled 1280x720 eDRAM with full Hardware Hi-Z, disjoint 768x768 shadow map (tiles 1440..1919),
// Early-Z HDRI sky, 2-tap PCF, MacroVariation, Poly Haven IBL & inline ACES Filmic.
// Modified Xbox 360 HD 3D port of SimHacker/micropolis under GPLv3.

#include <math.h>
#include <stdint.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <vector>

#include "app.h"
#include "audio.h"
#include "generated/assets_font.h"
#include "mesh_builder.h"
#include "model_library.h"
#include "micropolis.h"
#include "micropolis360_shaders.h"
#include "ppc_fast.h"
#include "textures.h"
#include "ui.h"

#include "xsdk/gpu.h"
#include "xsdk/kernel.h"
#include "xsdk/log.h"
#include "xsdk/present.h"
#include "xsdk/shader.h"
#include "xsdk/system.h"
#include "xsdk/texture.h"
#include "xsdk/xam.h"

// Embedded assets from src/apex_assets.S (zero external file dependency on real Xbox 360!)
extern "C" {
    extern const uint8_t apex_world_alb_start[],   apex_world_alb_end[];
    extern const uint8_t apex_world_nrm_start[],   apex_world_nrm_end[];
    extern const uint8_t apex_world_orm_start[],   apex_world_orm_end[];
    extern const uint8_t apex_macro_var_start[],   apex_macro_var_end[];
    extern const uint8_t apex_sky_day_start[],     apex_sky_day_end[];
    extern const uint8_t apex_sky_sunset_start[],  apex_sky_sunset_end[];
    extern const uint8_t apex_models_mesh_start[], apex_models_mesh_end[];
    extern const uint8_t apex_models_alb_start[],  apex_models_alb_end[];
    extern const uint8_t apex_models_orm_start[],  apex_models_orm_end[];
    extern const uint8_t apex_arch_alb_start[],      apex_arch_alb_end[];
    extern const uint8_t apex_arch_nrm_start[],      apex_arch_nrm_end[];
    extern const uint8_t apex_arch_orm_start[],      apex_arch_orm_end[];
    extern const uint8_t apex_godzilla_anim_start[], apex_godzilla_anim_end[];
    extern const uint8_t apex_godzilla_alb_start[],  apex_godzilla_alb_end[];
}

namespace {

enum {
    PRESENT_BUFFERS = 3,
    SWAP_INTERVAL = 1,
    BEGIN_TIMEOUT_MS = 5000,
    FENCE_TIMEOUT_MS = 1000,
    CLEAR_ARGB = 0xFF101B2E,

    // Real-hardware friendly physical allocations (28 MiB chunk arena fits all 80 chunks with zero overflow!)
    CHUNK_ARENA_BYTES = 28u * 1024u * 1024u,
    INST_VB_BYTES = 2u * 1024u * 1024u, // 43,690 instances/frame
    DYN_WORLD_BYTES = 1u * 1024u * 1024u,
    UI_VB_BYTES = 512u * 1024u,

    SHADOW_EDRAM_DEPTH_TILE = 1440u,    // Disjoint from 1280x720 color (0..719) & depth (720..1439); 768x768=480 tiles -> 1440..1919
};

static const int32_t STICK_DEAD_ZONE = 7800;

static void write_gpu_words(volatile uint32_t *dst, const void *src, uint32_t bytes) {
    ppc_wc_copy_128(dst, src, bytes);
    xsdk_gpu_invalidate(xsdk_gpu_address(dst), (bytes + 3u) & ~3u);
}

static bool upload_dxt_mem(const char *label, const uint8_t *data, size_t total_bytes,
                           XsdkTexture *tex, uint32_t format, uint32_t size, uint32_t mips, uint32_t bytes_per_block) {
    NTSTATUS st = xsdk_texture_create(tex, format, size, size, mips, true);
    if (!NT_SUCCESS(st)) {
        xsdk_log_write("micropolis360: xsdk_texture_create(%s) failed: 0x%08X", label, (unsigned)st);
        return false;
    }
    const uint8_t *p = data;
    size_t rem = total_bytes;
    uint32_t sz = size;
    for (uint32_t lv = 0; lv < mips; ++lv) {
        const uint32_t blocks = (sz + 3u) >> 2u;
        const uint32_t row_bytes = blocks * bytes_per_block;
        const size_t level_bytes = (size_t)row_bytes * (size_t)blocks;
        if (level_bytes > rem) {
            xsdk_log_write("micropolis360: truncated mip %u in %s", (unsigned)lv, label);
            return false;
        }
        xsdk_texture_upload(tex, lv, p, row_bytes);
        p += level_bytes;
        rem -= level_bytes;
        sz = (sz > 1u) ? (sz >> 1u) : 1u;
    }
    xsdk_gpu_invalidate(tex->address, tex->size_bytes);
    xsdk_log_write("micropolis360: uploaded %s (%u KB)", label, (unsigned)((total_bytes + 1023) / 1024));
    return true;
}

static bool upload_cube_mem(const char *label, const uint8_t *data, size_t total_bytes, XsdkTexture *tex) {
    if (total_bytes < 12 || memcmp(data, "CUBE", 4) != 0) {
        xsdk_log_write("micropolis360: invalid CUBE header in %s", label);
        return false;
    }
    uint32_t sz = 0, mips = 0;
    memcpy(&sz, data + 4, 4);
    memcpy(&mips, data + 8, 4);
    NTSTATUS st = xsdk_texture_init_cube(tex, XSDK_FORMAT_A8R8G8B8, sz, mips);
    if (!NT_SUCCESS(st)) {
        xsdk_log_write("micropolis360: xsdk_texture_init_cube(%s) failed: 0x%08X", label, (unsigned)st);
        return false;
    }
    volatile uint32_t *mem = xsdk_gpu_alloc(tex->size_bytes);
    if (!mem) {
        xsdk_log_write("micropolis360: cube alloc failed (%u bytes)", (unsigned)tex->size_bytes);
        return false;
    }
    xsdk_texture_attach(tex, mem);
    const uint8_t *p = data + 12;
    size_t rem = total_bytes - 12;
    uint32_t cur = sz;
    for (uint32_t lv = 0; lv < mips; ++lv) {
        const uint32_t row_bytes = cur * 4u;
        const size_t face_bytes = (size_t)row_bytes * (size_t)cur;
        for (uint32_t face = 0; face < 6; ++face) {
            if (face_bytes > rem) return false;
            xsdk_texture_upload_slice_rows(tex, lv, face, 0, cur, p, row_bytes);
            p += face_bytes;
            rem -= face_bytes;
        }
        cur = (cur > 1u) ? (cur >> 1u) : 1u;
    }
    xsdk_gpu_invalidate(tex->address, tex->size_bytes);
    xsdk_log_write("micropolis360: uploaded %s (%ux%ux6, %u KB)", label, (unsigned)sz, (unsigned)sz, (unsigned)((total_bytes + 1023) / 1024));
    return true;
}

static float norm_stick(int16_t raw) {
    int32_t v = (int32_t)raw;
    if (v > -STICK_DEAD_ZONE && v < STICK_DEAD_ZONE) return 0.0f;
    float s = (float)(v > 0 ? v - STICK_DEAD_ZONE : v + STICK_DEAD_ZONE) / (32767.0f - (float)STICK_DEAD_ZONE);
    if (s > 1.0f) s = 1.0f;
    if (s < -1.0f) s = -1.0f;
    return s * fabsf(s) * 0.65f + s * 0.35f;
}

static uint32_t map_buttons(uint16_t b) {
    uint32_t out = 0;
    if (b & INPUT_GAMEPAD_A)              out |= BTN_A;
    if (b & INPUT_GAMEPAD_B)              out |= BTN_B;
    if (b & INPUT_GAMEPAD_X)              out |= BTN_X;
    if (b & INPUT_GAMEPAD_Y)              out |= BTN_Y;
    if (b & INPUT_GAMEPAD_LEFT_SHOULDER)  out |= BTN_LB;
    if (b & INPUT_GAMEPAD_RIGHT_SHOULDER) out |= BTN_RB;
    if (b & INPUT_GAMEPAD_BACK)           out |= BTN_BACK;
    if (b & INPUT_GAMEPAD_START)          out |= BTN_START;
    if (b & INPUT_GAMEPAD_DPAD_UP)        out |= BTN_UP;
    if (b & INPUT_GAMEPAD_DPAD_DOWN)      out |= BTN_DOWN;
    if (b & INPUT_GAMEPAD_DPAD_LEFT)      out |= BTN_LEFT;
    if (b & INPUT_GAMEPAD_DPAD_RIGHT)     out |= BTN_RIGHT;
    if (b & INPUT_GAMEPAD_LEFT_THUMB)     out |= BTN_LS;
    if (b & INPUT_GAMEPAD_RIGHT_THUMB)    out |= BTN_RS;
    return out;
}

struct ChunkGpu {
    uint32_t byte_offset;
    uint32_t capacity_bytes;
    uint32_t vertex_count;
};

struct GpuSurfaceCompat {
    uint32_t address;
    uint32_t width;
    uint32_t height;
    uint32_t pitch;
};
extern "C" bool xsdk_gpu_swap(volatile const uint32_t *front_buffer, uint32_t width, uint32_t height, GpuSurfaceCompat *shown);

struct GpuState {
    XsdkShader shadow_vs, shadow_ps;
    XsdkShader inst_shadow_vs;
    XsdkShader inst_vs, arch_ps, inst_ps;
    XsdkShader world_vs, world_ps;
    XsdkShader sky_vs, sky_ps;
    XsdkShader ui_vs, ui_ps;

    XsdkDepthStencilState ds_opaque;
    XsdkDepthStencilState ds_translucent;
    XsdkDepthStencilState ds_ui;
    XsdkBlendState blend_opaque;
    XsdkBlendState blend_alpha;
    XsdkBlendState blend_shadow;
    XsdkRasterState raster_world;
    XsdkRasterState raster_shadow;
    XsdkRasterState raster_decal;
    XsdkRasterState raster_none;

    XsdkTexture shadow_tex;

    XsdkTexture world_tex, normal_tex, orm_tex, macro_tex;
    XsdkTexture arch_alb_tex, arch_nrm_tex, arch_orm_tex;
    XsdkTexture models_alb_tex, models_orm_tex;
    XsdkTexture sky_day_cube, sky_sunset_cube;

    XsdkTexture font_tex, round_tex, icon_tex, white_tex, minimap_tex[2];
    XsdkSamplerState samp_shadow, samp_world, samp_normal, samp_orm, samp_macro;
    XsdkSamplerState samp_arch_alb, samp_arch_nrm, samp_arch_orm;
    XsdkSamplerState samp_prop_alb, samp_prop_orm;
    XsdkSamplerState samp_cube, samp_ui, samp_point;

    volatile uint32_t *sky_vb;
    volatile uint32_t *chunk_arena;
    uint32_t chunk_bump;
    ChunkGpu chunks[CHUNK_COUNT];

    volatile uint32_t *dyn_world_vb[2];
    volatile uint32_t *inst_vb[2];
    volatile uint32_t *ui_vb[2];
    volatile uint32_t *emu_fb[2];
    uint32_t frame_fence[2];
    bool use_emu_swap;
    uint32_t last_fence;
    uint32_t frame_idx;
};

struct GodzillaAnim {
    bool loaded = false;
    bool yaw_init = false;
    float cur_yaw = 0.0f;
    uint32_t frame_count = 0;
    uint32_t vert_count = 0;
    uint32_t idx_count = 0;
    std::vector<float> uvao;
    std::vector<float> poses;
    std::vector<ModelVertex> morph_cpu;
    volatile uint32_t *vb[2] = {};
    volatile uint32_t *inst_vb[2] = {};
    volatile uint32_t *ib = nullptr;
    XsdkRepeatedIndices rep{};
    XsdkTexture alb_tex{};
    XsdkTexture orm_tex{};
    XsdkSamplerState samp_alb{};
};

static GpuState g_gpu;
static App g_app;
static ModelLibrary g_models;
static GodzillaAnim g_godzilla;
static uint32_t g_gz_orm_cpu[16 * 16];
static std::vector<WorldVertex> g_chunk_cpu[CHUNK_COUNT];
// Pre-packed ModelInstance arrays grouped by model_id (ZERO per-frame cosf/sinf!)
static std::vector<ModelInstance> g_chunk_inst_by_mdl[CHUNK_COUNT][MDL_COUNT];
static float g_chunk_bounds_xz[CHUNK_COUNT][4];
static std::vector<ChunkInstance> g_dyn_inst_cpu;
alignas(16) static ModelInstance g_inst_flat[INST_VB_BYTES / sizeof(ModelInstance)];
static std::vector<WorldVertex> g_dyn_opaque_cpu;
static std::vector<WorldVertex> g_dyn_cpu;
static UiDrawList g_ui_cpu;
static uint32_t g_minimap_cpu[WORLD_W * WORLD_H];
static uint32_t g_round_cpu[ROUND_TEX_SIZE * ROUND_TEX_SIZE];
static uint32_t g_icon_cpu[ICON_ATLAS_W * ICON_ATLAS_H];
static uint32_t g_white_cpu[16 * 16];

// Perf telemetry (logged every 60 frames)
static uint64_t g_perf_start_us = 0;
static uint32_t g_perf_frames = 0;
static uint32_t g_last_draws = 0;
static uint32_t g_last_inst = 0;
static uint32_t g_last_tris = 0;

static bool init_shaders_and_states() {
    static const XsdkVertexElement world_layout[] = {
        { .usage = XSDK_USAGE_POSITION, .usage_index = 0, .format = XSDK_VERTEX_FLOAT3, .stream = 0, .offset_bytes = 0,  .components = {0,0,0,0}, .per_instance = false },
        { .usage = XSDK_USAGE_COLOR,    .usage_index = 0, .format = XSDK_VERTEX_FLOAT4, .stream = 0, .offset_bytes = 12, .components = {0,0,0,0}, .per_instance = false },
        { .usage = XSDK_USAGE_TEXCOORD, .usage_index = 0, .format = XSDK_VERTEX_FLOAT4, .stream = 0, .offset_bytes = 28, .components = {0,0,0,0}, .per_instance = false },
        { .usage = XSDK_USAGE_TEXCOORD, .usage_index = 1, .format = XSDK_VERTEX_FLOAT2, .stream = 0, .offset_bytes = 44, .components = {0,0,0,0}, .per_instance = false },
    };
    static const XsdkVertexElement sky_layout[] = {
        { .usage = XSDK_USAGE_POSITION, .usage_index = 0, .format = XSDK_VERTEX_FLOAT2, .stream = 0, .offset_bytes = 0, .components = {0,0,0,0}, .per_instance = false },
    };
    static const XsdkVertexElement ui_layout[] = {
        { .usage = XSDK_USAGE_POSITION, .usage_index = 0, .format = XSDK_VERTEX_FLOAT2, .stream = 0, .offset_bytes = 0,  .components = {0,0,0,0}, .per_instance = false },
        { .usage = XSDK_USAGE_COLOR,    .usage_index = 0, .format = XSDK_VERTEX_FLOAT4, .stream = 0, .offset_bytes = 8,  .components = {0,0,0,0}, .per_instance = false },
        { .usage = XSDK_USAGE_TEXCOORD, .usage_index = 0, .format = XSDK_VERTEX_FLOAT2, .stream = 0, .offset_bytes = 24, .components = {0,0,0,0}, .per_instance = false },
    };
    static const XsdkVertexElement shadow_layout[] = {
        { .usage = XSDK_USAGE_POSITION, .usage_index = 0, .format = XSDK_VERTEX_FLOAT3, .stream = 0, .offset_bytes = 0, .components = {0,0,0,0}, .per_instance = false },
    };
    static const XsdkVertexElement inst_layout[] = {
        { .usage = XSDK_USAGE_POSITION, .usage_index = 0, .format = XSDK_VERTEX_FLOAT3, .stream = 0, .offset_bytes = 0,  .components = {0,0,0,0}, .per_instance = false },
        { .usage = XSDK_USAGE_COLOR,    .usage_index = 0, .format = XSDK_VERTEX_FLOAT3, .stream = 0, .offset_bytes = 12, .components = {0,0,0,0}, .per_instance = false },
        { .usage = XSDK_USAGE_TEXCOORD, .usage_index = 0, .format = XSDK_VERTEX_FLOAT3, .stream = 0, .offset_bytes = 24, .components = {0,0,0,0}, .per_instance = false },
        { .usage = XSDK_USAGE_TEXCOORD, .usage_index = 1, .format = XSDK_VERTEX_FLOAT4, .stream = 1, .offset_bytes = 0,  .components = {0,0,0,0}, .per_instance = true },
        { .usage = XSDK_USAGE_TEXCOORD, .usage_index = 2, .format = XSDK_VERTEX_FLOAT4, .stream = 1, .offset_bytes = 16, .components = {0,0,0,0}, .per_instance = true },
        { .usage = XSDK_USAGE_TEXCOORD, .usage_index = 3, .format = XSDK_VERTEX_FLOAT4, .stream = 1, .offset_bytes = 32, .components = {0,0,0,0}, .per_instance = true },
    };
    static const XsdkVertexElement inst_sh_layout[] = {
        { .usage = XSDK_USAGE_POSITION, .usage_index = 0, .format = XSDK_VERTEX_FLOAT3, .stream = 0, .offset_bytes = 0,  .components = {0,0,0,0}, .per_instance = false },
        { .usage = XSDK_USAGE_COLOR,    .usage_index = 0, .format = XSDK_VERTEX_FLOAT4, .stream = 1, .offset_bytes = 0,  .components = {0,0,0,0}, .per_instance = true },
        { .usage = XSDK_USAGE_TEXCOORD, .usage_index = 0, .format = XSDK_VERTEX_FLOAT4, .stream = 1, .offset_bytes = 16, .components = {0,0,0,0}, .per_instance = true },
    };

    const uint32_t world_stride = (uint32_t)sizeof(WorldVertex);
    const uint32_t sky_stride = 8u;
    const uint32_t ui_stride = (uint32_t)sizeof(UiVertex);
    const uint32_t inst_strides[2] = { (uint32_t)sizeof(ModelVertex), (uint32_t)sizeof(ModelInstance) };

    NTSTATUS st = xsdk_shader_load(&g_gpu.shadow_vs, shadow_vert.container, shadow_vert.container_bytes);
    if (NT_SUCCESS(st)) st = xsdk_shader_load(&g_gpu.shadow_ps, shadow_frag.container, shadow_frag.container_bytes);
    if (NT_SUCCESS(st)) st = xsdk_shader_set_vertex_layout(&g_gpu.shadow_vs, shadow_layout, 1, &world_stride);

    if (NT_SUCCESS(st)) st = xsdk_shader_load(&g_gpu.inst_shadow_vs, instanced_shadow_vert.container, instanced_shadow_vert.container_bytes);
    if (NT_SUCCESS(st)) st = xsdk_shader_set_vertex_layout(&g_gpu.inst_shadow_vs, inst_sh_layout, 3, inst_strides);

    if (NT_SUCCESS(st)) st = xsdk_shader_load(&g_gpu.inst_vs, instanced_vert.container, instanced_vert.container_bytes);
    if (NT_SUCCESS(st)) st = xsdk_shader_load(&g_gpu.arch_ps, arch_frag.container, arch_frag.container_bytes);
    if (NT_SUCCESS(st)) st = xsdk_shader_load(&g_gpu.inst_ps, instanced_frag.container, instanced_frag.container_bytes);
    if (NT_SUCCESS(st)) st = xsdk_shader_set_vertex_layout(&g_gpu.inst_vs, inst_layout, 6, inst_strides);

    if (NT_SUCCESS(st)) st = xsdk_shader_load(&g_gpu.world_vs, world_vert.container, world_vert.container_bytes);
    if (NT_SUCCESS(st)) st = xsdk_shader_load(&g_gpu.world_ps, world_frag.container, world_frag.container_bytes);
    if (NT_SUCCESS(st)) st = xsdk_shader_set_vertex_layout(&g_gpu.world_vs, world_layout, 4, &world_stride);

    if (NT_SUCCESS(st)) st = xsdk_shader_load(&g_gpu.sky_vs, sky_vert.container, sky_vert.container_bytes);
    if (NT_SUCCESS(st)) st = xsdk_shader_load(&g_gpu.sky_ps, sky_frag.container, sky_frag.container_bytes);
    if (NT_SUCCESS(st)) st = xsdk_shader_set_vertex_layout(&g_gpu.sky_vs, sky_layout, 1, &sky_stride);

    if (NT_SUCCESS(st)) st = xsdk_shader_load(&g_gpu.ui_vs, ui_vert.container, ui_vert.container_bytes);
    if (NT_SUCCESS(st)) st = xsdk_shader_load(&g_gpu.ui_ps, ui_frag.container, ui_frag.container_bytes);
    if (NT_SUCCESS(st)) st = xsdk_shader_set_vertex_layout(&g_gpu.ui_vs, ui_layout, 3, &ui_stride);

    if (!NT_SUCCESS(st)) {
        xsdk_log_write("micropolis360: shader load failed: 0x%08X", (unsigned)st);
        return false;
    }

    XsdkDepthStencil ds{};
    ds.depth_test = true;
    ds.depth_write = true;
    ds.depth_compare = XSDK_COMPARE_LESS_EQUAL;
    xsdk_gpu_depth_stencil_state(&g_gpu.ds_opaque, &ds);
    ds.depth_write = false;
    xsdk_gpu_depth_stencil_state(&g_gpu.ds_translucent, &ds);
    ds.depth_test = false;
    xsdk_gpu_depth_stencil_state(&g_gpu.ds_ui, &ds);

    XsdkBlend bl{};
    bl.color_source = XSDK_BLEND_ONE;
    bl.color_dest = XSDK_BLEND_ZERO;
    bl.color_op = XSDK_BLEND_OP_ADD;
    bl.alpha_source = XSDK_BLEND_ONE;
    bl.alpha_dest = XSDK_BLEND_ZERO;
    bl.alpha_op = XSDK_BLEND_OP_ADD;
    bl.write_mask = XSDK_WRITE_ALL;
    xsdk_gpu_blend_state(&g_gpu.blend_opaque, &bl);
    bl.color_source = XSDK_BLEND_SRC_ALPHA;
    bl.color_dest = XSDK_BLEND_ONE_MINUS_SRC_ALPHA;
    bl.alpha_source = XSDK_BLEND_ONE;
    bl.alpha_dest = XSDK_BLEND_ONE_MINUS_SRC_ALPHA;
    xsdk_gpu_blend_state(&g_gpu.blend_alpha, &bl);
    bl = XsdkBlend{};
    bl.color_source = XSDK_BLEND_ONE;
    bl.color_dest = XSDK_BLEND_ZERO;
    bl.color_op = XSDK_BLEND_OP_ADD;
    bl.alpha_source = XSDK_BLEND_ONE;
    bl.alpha_dest = XSDK_BLEND_ZERO;
    bl.alpha_op = XSDK_BLEND_OP_ADD;
    bl.write_mask = 0;
    xsdk_gpu_blend_state(&g_gpu.blend_shadow, &bl);

    XsdkRaster rs{};
    rs.cull = XSDK_CULL_BACK;
    rs.front_clockwise = false;
    rs.fill = XSDK_FILL_SOLID;
    xsdk_gpu_raster_state(&g_gpu.raster_world, &rs);
    rs.depth_bias = 0.00075f;
    rs.depth_bias_slope = 1.75f;
    xsdk_gpu_raster_state(&g_gpu.raster_shadow, &rs);
    rs = XsdkRaster{};
    rs.cull = XSDK_CULL_NONE;
    rs.front_clockwise = false;
    rs.fill = XSDK_FILL_SOLID;
    xsdk_gpu_raster_state(&g_gpu.raster_none, &rs);
    rs.depth_bias = -0.00015f;
    rs.depth_bias_slope = -1.0f;
    xsdk_gpu_raster_state(&g_gpu.raster_decal, &rs);
    return true;
}

static bool init_godzilla_gpu() {
    const uint8_t *blob = apex_godzilla_anim_start;
    const size_t bytes = (size_t)(apex_godzilla_anim_end - apex_godzilla_anim_start);
    if (bytes < 16 || memcmp(blob, "GZ36", 4) != 0) {
        xsdk_log_write("godzilla: invalid GZ36 header");
        return false;
    }
    uint32_t fc = 0, vc = 0, ic = 0;
    memcpy(&fc, blob + 4, 4);
    memcpy(&vc, blob + 8, 4);
    memcpy(&ic, blob + 12, 4);
    if (fc < 2 || vc == 0 || ic == 0 || vc > 4096 || ic > 16384) {
        xsdk_log_write("godzilla: bad dims fc=%u vc=%u ic=%u", (unsigned)fc, (unsigned)vc, (unsigned)ic);
        return false;
    }
    const size_t uvao_off = 16;
    const size_t uvao_bytes = (size_t)vc * 12;
    const size_t idx_off = uvao_off + uvao_bytes;
    const size_t idx_bytes = (size_t)ic * 2;
    const size_t pose_off = (idx_off + idx_bytes + 3u) & ~3u;
    const size_t pose_bytes = (size_t)fc * (size_t)vc * 24;
    if (pose_off + pose_bytes > bytes) {
        xsdk_log_write("godzilla: truncated GZ36 blob");
        return false;
    }

    g_godzilla.frame_count = fc;
    g_godzilla.vert_count = vc;
    g_godzilla.idx_count = ic;
    g_godzilla.uvao.resize((size_t)vc * 3);
    memcpy(g_godzilla.uvao.data(), blob + uvao_off, uvao_bytes);
    g_godzilla.poses.resize((size_t)fc * (size_t)vc * 6);
    memcpy(g_godzilla.poses.data(), blob + pose_off, pose_bytes);
    g_godzilla.morph_cpu.resize(vc);

    std::vector<uint32_t> tmp_idx(ic);
    for (uint32_t k = 0; k < ic; ++k) {
        uint16_t i16 = 0;
        memcpy(&i16, blob + idx_off + k * 2u, 2);
        tmp_idx[k] = (uint32_t)i16;
    }
    uint32_t need_ib = (xsdk_gpu_repeated_index_bytes(tmp_idx.data(), ic, 2u) + 63u) & ~63u;
    uint32_t vb_bytes = (vc * (uint32_t)sizeof(ModelVertex) + 63u) & ~63u;
    g_godzilla.ib = xsdk_gpu_alloc(need_ib);
    g_godzilla.vb[0] = xsdk_gpu_alloc(vb_bytes);
    g_godzilla.vb[1] = xsdk_gpu_alloc(vb_bytes);
    g_godzilla.inst_vb[0] = xsdk_gpu_alloc(64);
    g_godzilla.inst_vb[1] = xsdk_gpu_alloc(64);
    if (!g_godzilla.ib || !g_godzilla.vb[0] || !g_godzilla.vb[1] || !g_godzilla.inst_vb[0] || !g_godzilla.inst_vb[1]) {
        return false;
    }
    xsdk_gpu_repeat_indices(&g_godzilla.rep, g_godzilla.ib, tmp_idx.data(), ic, 2u);
    xsdk_gpu_invalidate(xsdk_gpu_address(g_godzilla.ib), need_ib);

    if (!upload_dxt_mem("godzilla_alb", apex_godzilla_alb_start, (size_t)(apex_godzilla_alb_end - apex_godzilla_alb_start),
                        &g_godzilla.alb_tex, XSDK_FORMAT_DXT1, GODZILLA_TEX_SIZE, GODZILLA_TEX_MIPS, 8u)) {
        return false;
    }
    // Dedicated 16x16 matte reptilian ORM (AO=1.0, Rough=0.68, Metal=0.06) so UVs 0..1 never hit prop atlas!
    for (int i = 0; i < 16 * 16; ++i) g_gz_orm_cpu[i] = 0xFFFFAE10u; // A=FF R=FF(AO) G=AE(Rough~0.68) B=10(Metal~0.06)
    NTSTATUS st = xsdk_texture_create(&g_godzilla.orm_tex, XSDK_FORMAT_A8R8G8B8, 16, 16, 1, false);
    if (!NT_SUCCESS(st)) return false;
    xsdk_texture_upload(&g_godzilla.orm_tex, 0, g_gz_orm_cpu, 16 * 4u);
    xsdk_gpu_invalidate(g_godzilla.orm_tex.address, g_godzilla.orm_tex.size_bytes);

    XsdkSampler sg{};
    sg.mag_filter = sg.min_filter = sg.mip_filter = XSDK_FILTER_LINEAR;
    sg.address_u = sg.address_v = XSDK_ADDRESS_CLAMP;
    sg.max_anisotropy = 4;
    sg.level_count = GODZILLA_TEX_MIPS;
    xsdk_texture_sampler_state(&g_godzilla.samp_alb, &sg);

    g_godzilla.loaded = true;
    xsdk_log_write("godzilla: ready (%u frames, %u verts, %u tris)", (unsigned)fc, (unsigned)vc, (unsigned)(ic / 3u));
    return true;
}

static bool update_godzilla_gpu(const Micropolis &sim, float time_sec, uint32_t slot) {
    if (!g_godzilla.loaded) return false;
    const SimSprite *gz = nullptr;
    for (const SimSprite *sp = sim.spriteList; sp != nullptr; sp = sp->next) {
        if (sp->type == SPRITE_MONSTER && sp->frame > 0) { gz = sp; break; }
    }
    if (!gz) { g_godzilla.yaw_init = false; return false; }

    float sx = (float)(gz->x + gz->xHot) / 16.0f;
    float sz = (float)(gz->y + gz->yHot) / 16.0f;
    int md = (gz->frame > 0) ? ((gz->frame - 1) / 3) : 0;
    static const float GX[5] = { 1.0f, 1.0f, -1.0f, -1.0f, 0.0f };
    static const float GZ[5] = { -1.0f, 1.0f, 1.0f, -1.0f, 1.0f };
    float targ_yaw = atan2f(GX[(md >= 0 && md < 5) ? md : 0], GZ[(md >= 0 && md < 5) ? md : 0]);
    if (!g_godzilla.yaw_init) { g_godzilla.cur_yaw = targ_yaw; g_godzilla.yaw_init = true; }
    else {
        float diff = targ_yaw - g_godzilla.cur_yaw;
        while (diff > 3.14159265f) diff -= 6.2831853f;
        while (diff < -3.14159265f) diff += 6.2831853f;
        g_godzilla.cur_yaw += diff * 0.14f;
    }

    // Match Atomic Breath cycle in mesh_builder.cpp!
    float cyc = fmodf(time_sec, 5.5f);
    bool charging = (cyc >= 2.4f && cyc < 3.8f);
    bool firing = (cyc >= 3.8f && cyc < 5.5f) || (md == 4 && cyc > 1.2f);
    float em_charge = 0.0f;
    uint32_t k0 = 0, k1 = 0;
    float frac = 0.0f;
    if (firing && g_godzilla.frame_count >= 10) {
        k0 = 9; k1 = 9; frac = 0.0f; em_charge = 1.0f;
    } else if (charging && g_godzilla.frame_count >= 10) {
        k0 = 8; k1 = 8; frac = 0.0f; em_charge = (cyc - 2.4f) / 1.4f;
    } else {
        float wf = fmodf(time_sec * 4.2f, 8.0f);
        k0 = (uint32_t)wf & 7u;
        k1 = (k0 + 1u) & 7u;
        frac = wf - floorf(wf);
        em_charge = 0.12f;
    }

    const float *p0 = g_godzilla.poses.data() + (size_t)k0 * g_godzilla.vert_count * 6u;
    const float *p1 = g_godzilla.poses.data() + (size_t)k1 * g_godzilla.vert_count * 6u;
    const float *uv = g_godzilla.uvao.data();
    const float inv_f = 1.0f - frac;
    for (uint32_t i = 0; i < g_godzilla.vert_count; ++i) {
        ModelVertex &mv = g_godzilla.morph_cpu[i];
        const float *a = p0 + i * 6u;
        const float *b = p1 + i * 6u;
        mv.x = a[0] * inv_f + b[0] * frac;
        mv.y = a[1] * inv_f + b[1] * frac;
        mv.z = a[2] * inv_f + b[2] * frac;
        float nx = a[3] * inv_f + b[3] * frac;
        float ny = a[4] * inv_f + b[4] * frac;
        float nz = a[5] * inv_f + b[5] * frac;
        float nl = sqrtf(nx * nx + ny * ny + nz * nz);
        if (nl > 1e-4f) { nx /= nl; ny /= nl; nz /= nl; } else { nx = 0.0f; ny = 1.0f; nz = 0.0f; }
        mv.nx = nx; mv.ny = ny; mv.nz = nz;
        mv.u = uv[i * 3u + 0u];
        mv.v = uv[i * 3u + 1u];
        mv.ao = uv[i * 3u + 2u];
    }
    write_gpu_words(g_godzilla.vb[slot], g_godzilla.morph_cpu.data(),
                    g_godzilla.vert_count * (uint32_t)sizeof(ModelVertex));

    ModelInstance mi{};
    mi.px = sx; mi.py = 0.0f; mi.pz = sz; mi.cos_yaw = cosf(g_godzilla.cur_yaw);
    mi.sx = 4.6f; mi.sy = 4.6f; mi.sz = 4.6f; mi.sin_yaw = sinf(g_godzilla.cur_yaw);
    mi.tr = 1.0f; mi.tg = 1.0f; mi.tb = 1.0f;
    mi.emissive = 2.85f + em_charge * 1.15f; // Ignites Cherenkov blue dorsal plates in instanced.frag!
    write_gpu_words(g_godzilla.inst_vb[slot], &mi, sizeof(ModelInstance));
    return true;
}

static bool init_textures_and_buffers() {
    generate_rounded_box(g_round_cpu);
    generate_icon_atlas(g_icon_cpu);
    for (int i = 0; i < 16 * 16; ++i) g_white_cpu[i] = 0xFFFFFFFFu;

    // Precompute chunk XZ bounds once for VMX/ASM frustum culling
    for (int cy = 0; cy < CHUNKS_Y; ++cy) {
        for (int cx = 0; cx < CHUNKS_X; ++cx) {
            const int idx = cy * CHUNKS_X + cx;
            g_chunk_bounds_xz[idx][0] = (float)(cx * CHUNK_W) - 3.0f;
            g_chunk_bounds_xz[idx][1] = (float)(cy * CHUNK_H) - 3.0f;
            g_chunk_bounds_xz[idx][2] = (float)((cx + 1) * CHUNK_W) + 3.0f;
            g_chunk_bounds_xz[idx][3] = (float)((cy + 1) * CHUNK_H) + 3.0f;
        }
    }

    // Disjoint 768x768 untiled shadow map (eDRAM tiles 1440..1919; zero offscreen 720p color/depth/bloom buffers!)
    NTSTATUS st = xsdk_texture_create(&g_gpu.shadow_tex, XSDK_FORMAT_D24S8, SHADOW_MAP_W, SHADOW_MAP_H, 1, true);
    if (!NT_SUCCESS(st)) return false;
    xsdk_texture_base_at_corner(&g_gpu.shadow_tex);

    // Upload ALL embedded .rodata PBR atlases & Poly Haven HDRI cubemaps (zero disk I/O!)
    if (!upload_dxt_mem("world_alb", apex_world_alb_start, (size_t)(apex_world_alb_end - apex_world_alb_start),
                        &g_gpu.world_tex, XSDK_FORMAT_DXT5, WORLD_ATLAS_SIZE, WORLD_ATLAS_MIPS, 16u)) return false;
    if (!upload_dxt_mem("world_nrm", apex_world_nrm_start, (size_t)(apex_world_nrm_end - apex_world_nrm_start),
                        &g_gpu.normal_tex, XSDK_FORMAT_DXN, WORLD_NORMAL_SIZE, WORLD_NORMAL_MIPS, 16u)) return false;
    if (!upload_dxt_mem("world_orm", apex_world_orm_start, (size_t)(apex_world_orm_end - apex_world_orm_start),
                        &g_gpu.orm_tex, XSDK_FORMAT_DXT1, WORLD_ORM_SIZE, WORLD_ORM_MIPS, 8u)) return false;
    if (!upload_dxt_mem("macro_var", apex_macro_var_start, (size_t)(apex_macro_var_end - apex_macro_var_start),
                        &g_gpu.macro_tex, XSDK_FORMAT_DXT1, MACRO_VAR_SIZE, MACRO_VAR_MIPS, 8u)) return false;
    if (!upload_cube_mem("sky_day", apex_sky_day_start, (size_t)(apex_sky_day_end - apex_sky_day_start),
                         &g_gpu.sky_day_cube)) return false;
    if (!upload_cube_mem("sky_sunset", apex_sky_sunset_start, (size_t)(apex_sky_sunset_end - apex_sky_sunset_start),
                         &g_gpu.sky_sunset_cube)) return false;

    if (g_models.load_xbox360(apex_models_mesh_start, (uint32_t)(apex_models_mesh_end - apex_models_mesh_start))) {
        if (!upload_dxt_mem("arch_alb", apex_arch_alb_start, (size_t)(apex_arch_alb_end - apex_arch_alb_start),
                            &g_gpu.arch_alb_tex, XSDK_FORMAT_DXT5, ARCH_ATLAS_SIZE, ARCH_ATLAS_MIPS, 16u)) return false;
        if (!upload_dxt_mem("arch_nrm", apex_arch_nrm_start, (size_t)(apex_arch_nrm_end - apex_arch_nrm_start),
                            &g_gpu.arch_nrm_tex, XSDK_FORMAT_DXN, ARCH_NORMAL_SIZE, ARCH_NORMAL_MIPS, 16u)) return false;
        if (!upload_dxt_mem("arch_orm", apex_arch_orm_start, (size_t)(apex_arch_orm_end - apex_arch_orm_start),
                            &g_gpu.arch_orm_tex, XSDK_FORMAT_DXT1, ARCH_ORM_SIZE, ARCH_ORM_MIPS, 8u)) return false;
        if (!upload_dxt_mem("models_alb", apex_models_alb_start, (size_t)(apex_models_alb_end - apex_models_alb_start),
                            &g_gpu.models_alb_tex, XSDK_FORMAT_DXT1, MODEL_ATLAS_SIZE, MODEL_ATLAS_MIPS, 8u)) return false;
        if (!upload_dxt_mem("models_orm", apex_models_orm_start, (size_t)(apex_models_orm_end - apex_models_orm_start),
                            &g_gpu.models_orm_tex, XSDK_FORMAT_DXT1, MODEL_ORM_SIZE, MODEL_ORM_MIPS, 8u)) return false;
    }
    (void)init_godzilla_gpu();

    st = xsdk_texture_create(&g_gpu.font_tex, XSDK_FORMAT_R8, FONT_ATLAS_W, FONT_ATLAS_H, 1, true);
    if (!NT_SUCCESS(st)) return false;
    static const uint32_t font_swizzle[4] = { XSDK_CHANNEL_ONE, XSDK_CHANNEL_ONE, XSDK_CHANNEL_ONE, XSDK_CHANNEL_RED };
    xsdk_texture_swizzle(&g_gpu.font_tex, font_swizzle);
    xsdk_texture_upload(&g_gpu.font_tex, 0, FONT_ATLAS_PIXELS, FONT_ATLAS_W);
    xsdk_gpu_invalidate(g_gpu.font_tex.address, g_gpu.font_tex.size_bytes);

    st = xsdk_texture_create(&g_gpu.round_tex, XSDK_FORMAT_A8R8G8B8, ROUND_TEX_SIZE, ROUND_TEX_SIZE, 1, true);
    if (!NT_SUCCESS(st)) return false;
    xsdk_texture_upload(&g_gpu.round_tex, 0, g_round_cpu, ROUND_TEX_SIZE * 4u);
    xsdk_gpu_invalidate(g_gpu.round_tex.address, g_gpu.round_tex.size_bytes);

    st = xsdk_texture_create(&g_gpu.icon_tex, XSDK_FORMAT_A8R8G8B8, ICON_ATLAS_W, ICON_ATLAS_H, 1, true);
    if (!NT_SUCCESS(st)) return false;
    xsdk_texture_upload(&g_gpu.icon_tex, 0, g_icon_cpu, ICON_ATLAS_W * 4u);
    xsdk_gpu_invalidate(g_gpu.icon_tex.address, g_gpu.icon_tex.size_bytes);

    st = xsdk_texture_create(&g_gpu.white_tex, XSDK_FORMAT_A8R8G8B8, 16, 16, 1, false);
    if (!NT_SUCCESS(st)) return false;
    xsdk_texture_upload(&g_gpu.white_tex, 0, g_white_cpu, 16 * 4u);
    xsdk_gpu_invalidate(g_gpu.white_tex.address, g_gpu.white_tex.size_bytes);

    for (int i = 0; i < 2; ++i) {
        st = xsdk_texture_create(&g_gpu.minimap_tex[i], XSDK_FORMAT_A8R8G8B8, WORLD_W, WORLD_H, 1, false);
        if (!NT_SUCCESS(st)) return false;
    }

    XsdkSampler ssh{};
    ssh.mag_filter = ssh.min_filter = ssh.mip_filter = XSDK_FILTER_POINT;
    ssh.address_u = ssh.address_v = XSDK_ADDRESS_CLAMP;
    xsdk_texture_sampler_state(&g_gpu.samp_shadow, &ssh);

    XsdkSampler ssc{};
    ssc.mag_filter = ssc.min_filter = XSDK_FILTER_LINEAR;
    ssc.mip_filter = XSDK_FILTER_POINT;
    ssc.address_u = ssc.address_v = XSDK_ADDRESS_CLAMP;

    XsdkSampler sw{};
    sw.mag_filter = sw.min_filter = sw.mip_filter = XSDK_FILTER_LINEAR;
    sw.address_u = sw.address_v = XSDK_ADDRESS_CLAMP;
    sw.max_anisotropy = 4; // Xenos bandwidth sweet spot!
    sw.level_count = 4;    // Stops at mip 256 so DXT 4x4 padding never bleeds at far horizon!
    xsdk_texture_sampler_state(&g_gpu.samp_world, &sw);

    XsdkSampler sn = sw; sn.level_count = 4;
    xsdk_texture_sampler_state(&g_gpu.samp_normal, &sn);
    XsdkSampler so = sw; so.level_count = 4;
    xsdk_texture_sampler_state(&g_gpu.samp_orm, &so);

    XsdkSampler saa = sw; saa.level_count = ARCH_ATLAS_MIPS;
    xsdk_texture_sampler_state(&g_gpu.samp_arch_alb, &saa);
    XsdkSampler san = sw; san.level_count = ARCH_NORMAL_MIPS;
    xsdk_texture_sampler_state(&g_gpu.samp_arch_nrm, &san);
    XsdkSampler sao = sw; sao.level_count = ARCH_ORM_MIPS;
    xsdk_texture_sampler_state(&g_gpu.samp_arch_orm, &sao);

    XsdkSampler spa = sw; spa.level_count = MODEL_ATLAS_MIPS;
    xsdk_texture_sampler_state(&g_gpu.samp_prop_alb, &spa);
    XsdkSampler spo = sw; spo.level_count = MODEL_ORM_MIPS;
    xsdk_texture_sampler_state(&g_gpu.samp_prop_orm, &spo);

    XsdkSampler sm{};
    sm.mag_filter = sm.min_filter = sm.mip_filter = XSDK_FILTER_LINEAR;
    sm.address_u = sm.address_v = XSDK_ADDRESS_WRAP;
    sm.max_anisotropy = 4;
    sm.level_count = MACRO_VAR_MIPS;
    xsdk_texture_sampler_state(&g_gpu.samp_macro, &sm);

    XsdkSampler scb{};
    scb.mag_filter = scb.min_filter = scb.mip_filter = XSDK_FILTER_LINEAR;
    scb.address_u = scb.address_v = scb.address_w = XSDK_ADDRESS_CLAMP;
    scb.level_count = SKY_CUBE_MIPS;
    xsdk_texture_sampler_state(&g_gpu.samp_cube, &scb);

    xsdk_texture_sampler_state(&g_gpu.samp_ui, &ssc);
    xsdk_texture_sampler_state(&g_gpu.samp_point, &ssh);

    static const float sky_tri[6] = { -1.0f, -1.0f,  3.0f, -1.0f,  -1.0f, 3.0f };
    g_gpu.sky_vb = xsdk_gpu_alloc(64);
    if (!g_gpu.sky_vb) return false;
    write_gpu_words(g_gpu.sky_vb, sky_tri, sizeof(sky_tri));

    g_gpu.chunk_arena = xsdk_gpu_alloc(CHUNK_ARENA_BYTES);
    g_gpu.dyn_world_vb[0] = xsdk_gpu_alloc(DYN_WORLD_BYTES);
    g_gpu.dyn_world_vb[1] = xsdk_gpu_alloc(DYN_WORLD_BYTES);
    g_gpu.inst_vb[0] = xsdk_gpu_alloc(INST_VB_BYTES);
    g_gpu.inst_vb[1] = xsdk_gpu_alloc(INST_VB_BYTES);
    g_gpu.ui_vb[0] = xsdk_gpu_alloc(UI_VB_BYTES);
    g_gpu.ui_vb[1] = xsdk_gpu_alloc(UI_VB_BYTES);
    if (!g_gpu.chunk_arena || !g_gpu.dyn_world_vb[0] || !g_gpu.dyn_world_vb[1] ||
        !g_gpu.inst_vb[0] || !g_gpu.inst_vb[1] || !g_gpu.ui_vb[0] || !g_gpu.ui_vb[1]) {
        xsdk_log_write("micropolis360: xsdk_gpu_alloc failed");
        return false;
    }

    g_gpu.chunk_bump = 0;
    memset(g_gpu.chunks, 0, sizeof(g_gpu.chunks));

    // One-time clear of disjoint shadow depth (tiles 1440..1919) so frame 0 starts with clean depth
    xsdk_gpu_set_target_at(SHADOW_MAP_W, SHADOW_MAP_H, 0u, SHADOW_EDRAM_DEPTH_TILE);
    xsdk_gpu_resolve_depth_texture(&g_gpu.shadow_tex);
    if (g_gpu.use_emu_swap) {
        xsdk_gpu_set_target(SCREEN_W, SCREEN_H);
        xsdk_gpu_resolve(xsdk_gpu_address(g_gpu.emu_fb[0]), SCREEN_W, SCREEN_H, CLEAR_ARGB);
    }
    return true;
}

static void compact_chunk_arena() {
    g_gpu.chunk_bump = 0;
    for (int i = 0; i < CHUNK_COUNT; ++i) {
        const uint32_t bytes = (uint32_t)g_chunk_cpu[i].size() * (uint32_t)sizeof(WorldVertex);
        const uint32_t aligned = (bytes + 63u) & ~63u;
        if (bytes == 0 || g_gpu.chunk_bump + aligned > CHUNK_ARENA_BYTES) {
            if (bytes > 0) xsdk_log_write("micropolis360: chunk arena FULL at chunk %d (need %u, bump %u)", i, (unsigned)aligned, (unsigned)g_gpu.chunk_bump);
            g_gpu.chunks[i] = { 0, 0, 0 };
            continue;
        }
        g_gpu.chunks[i].byte_offset = g_gpu.chunk_bump;
        g_gpu.chunks[i].capacity_bytes = aligned;
        g_gpu.chunks[i].vertex_count = (uint32_t)g_chunk_cpu[i].size();
        write_gpu_words(g_gpu.chunk_arena + (g_gpu.chunk_bump / 4u), g_chunk_cpu[i].data(), bytes);
        g_gpu.chunk_bump += aligned;
    }
}

static void sync_dirty_chunks() {
    bool any_dirty = false;
    for (int i = 0; i < CHUNK_COUNT; ++i) if (g_app.chunk_dirty[i]) { any_dirty = true; break; }
    if (!any_dirty) return;
    if (g_gpu.last_fence != 0) xsdk_gpu_wait(g_gpu.last_fence, FENCE_TIMEOUT_MS);

    static std::vector<ChunkInstance> tmp_inst;
    bool need_compact = false;
    for (int cy = 0; cy < CHUNKS_Y; ++cy) {
        for (int cx = 0; cx < CHUNKS_X; ++cx) {
            int idx = cy * CHUNKS_X + cx;
            if (!g_app.chunk_dirty[idx]) continue;
            g_app.chunk_dirty[idx] = false;

            if (g_models.loaded) {
                build_chunk_scene(*g_app.sim, cx, cy, g_chunk_cpu[idx], tmp_inst);
                for (int m = 0; m < MDL_COUNT; ++m) g_chunk_inst_by_mdl[idx][m].clear();
                for (const ChunkInstance &ci : tmp_inst) {
                    if (ci.model_id >= MDL_COUNT) continue;
                    ModelInstance mi{};
                    mi.px = ci.px; mi.py = ci.py; mi.pz = ci.pz; mi.cos_yaw = cosf(ci.yaw);
                    mi.sx = ci.sx; mi.sy = ci.sy; mi.sz = ci.sz; mi.sin_yaw = sinf(ci.yaw);
                    mi.tr = ci.tr; mi.tg = ci.tg; mi.tb = ci.tb; mi.emissive = ci.emissive;
                    g_chunk_inst_by_mdl[idx][ci.model_id].push_back(mi);
                }
            } else {
                build_chunk_mesh(*g_app.sim, cx, cy, g_chunk_cpu[idx]);
                for (int m = 0; m < MDL_COUNT; ++m) g_chunk_inst_by_mdl[idx][m].clear();
            }

            const uint32_t bytes = (uint32_t)g_chunk_cpu[idx].size() * (uint32_t)sizeof(WorldVertex);
            if (bytes == 0) { g_gpu.chunks[idx].vertex_count = 0; continue; }
            if (bytes <= g_gpu.chunks[idx].capacity_bytes) {
                g_gpu.chunks[idx].vertex_count = (uint32_t)g_chunk_cpu[idx].size();
                write_gpu_words(g_gpu.chunk_arena + (g_gpu.chunks[idx].byte_offset / 4u), g_chunk_cpu[idx].data(), bytes);
            } else {
                const uint32_t aligned = (bytes + 16383u) & ~16383u;
                if (g_gpu.chunk_bump + aligned > CHUNK_ARENA_BYTES) need_compact = true;
                else {
                    g_gpu.chunks[idx].byte_offset = g_gpu.chunk_bump;
                    g_gpu.chunks[idx].capacity_bytes = aligned;
                    g_gpu.chunks[idx].vertex_count = (uint32_t)g_chunk_cpu[idx].size();
                    write_gpu_words(g_gpu.chunk_arena + (g_gpu.chunk_bump / 4u), g_chunk_cpu[idx].data(), bytes);
                    g_gpu.chunk_bump += aligned;
                }
            }
        }
    }
    if (need_compact) compact_chunk_arena();
}

static void draw_fullscreen_quad() {
    xsdk_gpu_set_vertices(0, xsdk_gpu_address(g_gpu.sky_vb), 24u);
    xsdk_gpu_draw(XSDK_PRIMITIVE_TRIANGLE_LIST, 3);
}

static void render_frame(uint32_t target_addr, uint32_t width, uint32_t height, uint32_t slot) {
    sync_dirty_chunks();

    if (g_app.minimap_dirty) {
        g_app.minimap_dirty = false;
        build_minimap_pixels(*g_app.sim, g_app.ui.overlay, g_minimap_cpu);
        xsdk_texture_upload(&g_gpu.minimap_tex[slot], 0, g_minimap_cpu, WORLD_W * 4u);
        xsdk_gpu_invalidate(g_gpu.minimap_tex[slot].address, g_gpu.minimap_tex[slot].size_bytes);
    }

    float eye[3];
    SkyParams sky;
    WorldPush wpush;
    g_app.compute_camera((float)width / (float)height, eye, sky, wpush);

    const float sunset = sky.cam_fwd[3];
    const float night = sky.zenith[3];
    const XsdkTexture *active_cube = (sunset > 0.35f) ? &g_gpu.sky_sunset_cube : &g_gpu.sky_day_cube;

    DynamicSceneParams dyn_p{};
    dyn_p.time_sec = g_app.ui.time_sec;
    dyn_p.night_factor = night;
    dyn_p.cam_x = eye[0]; dyn_p.cam_y = eye[1]; dyn_p.cam_z = eye[2];
    dyn_p.overlay = g_app.ui.overlay;
    dyn_p.cursor.visible = (g_app.ui.screen == SCR_PLAYING);
    dyn_p.cursor.tile_x = g_app.ui.cursor_x; dyn_p.cursor.tile_y = g_app.ui.cursor_y;
    dyn_p.cursor.size = ui_tool_size(g_app.ui.tool_idx);
    dyn_p.cursor.valid = g_app.ui.cursor_valid;
    dyn_p.cursor.pulse = g_app.ui.time_sec;
    dyn_p.particles = &g_app.particles;

    build_dynamic_meshes(*g_app.sim, dyn_p, g_dyn_opaque_cpu, g_dyn_cpu, g_models.loaded);
    if (g_models.loaded) build_dynamic_instances(*g_app.sim, dyn_p, g_dyn_inst_cpu);
    else g_dyn_inst_cpu.clear();

    const uint32_t max_dyn_verts = DYN_WORLD_BYTES / (uint32_t)sizeof(WorldVertex);
    if (g_dyn_opaque_cpu.size() > max_dyn_verts) { g_dyn_opaque_cpu.resize(max_dyn_verts); g_dyn_cpu.clear(); }
    else if (g_dyn_opaque_cpu.size() + g_dyn_cpu.size() > max_dyn_verts) g_dyn_cpu.resize(max_dyn_verts - g_dyn_opaque_cpu.size());
    const uint32_t dyn_opaque_bytes = (uint32_t)g_dyn_opaque_cpu.size() * (uint32_t)sizeof(WorldVertex);
    const uint32_t dyn_trans_bytes  = (uint32_t)g_dyn_cpu.size() * (uint32_t)sizeof(WorldVertex);
    if (dyn_opaque_bytes > 0) write_gpu_words(g_gpu.dyn_world_vb[slot], g_dyn_opaque_cpu.data(), dyn_opaque_bytes);
    if (dyn_trans_bytes > 0)  write_gpu_words(g_gpu.dyn_world_vb[slot] + (dyn_opaque_bytes / 4u), g_dyn_cpu.data(), dyn_trans_bytes);

    build_ui(*g_app.sim, g_app.ui, g_ui_cpu);
    uint32_t ui_bytes = (uint32_t)g_ui_cpu.verts.size() * (uint32_t)sizeof(UiVertex);
    if (ui_bytes > UI_VB_BYTES) {
        g_ui_cpu.verts.resize(UI_VB_BYTES / sizeof(UiVertex));
        ui_bytes = (uint32_t)g_ui_cpu.verts.size() * (uint32_t)sizeof(UiVertex);
    }
    if (ui_bytes > 0) write_gpu_words(g_gpu.ui_vb[slot], g_ui_cpu.verts.data(), ui_bytes);

    // PowerPC ASM frustum cull across all 80 chunks for main camera + shadow pass!
    uint8_t cm_vis_flag[CHUNK_COUNT]{};
    uint8_t sh_vis_flag[CHUNK_COUNT]{};
    ppc_frustum_cull_chunks_vmx(wpush.view_proj, g_chunk_bounds_xz, cm_vis_flag, CHUNK_COUNT, -1.0f, 16.0f);
    ppc_frustum_cull_chunks_vmx(wpush.shadow_view_proj, g_chunk_bounds_xz, sh_vis_flag, CHUNK_COUNT, -1.0f, 16.0f);

    int cm_vis[CHUNK_COUNT], cm_n = 0;
    int sh_vis[CHUNK_COUNT], sh_n = 0;
    for (int i = 0; i < CHUNK_COUNT; ++i) {
        if (g_gpu.chunks[i].vertex_count == 0) continue;
        if (cm_vis_flag[i]) cm_vis[cm_n++] = i;
        if (sh_vis_flag[i]) sh_vis[sh_n++] = i;
    }

    // Distance-filtered VMX128 instance gathering (ZERO cosf/sinf per frame!)
    uint32_t inst_first[MDL_COUNT]{}, inst_count[MDL_COUNT]{};
    uint32_t inst_total = 0;
    const uint32_t max_inst = INST_VB_BYTES / (uint32_t)sizeof(ModelInstance);
    if (g_models.loaded) {
        for (int m = 0; m < MDL_COUNT; ++m) {
            inst_first[m] = inst_total;
            float max_d2 = 85.0f * 85.0f;
            if (m == MDL_STREET_LIGHT || m == MDL_TRAFFIC_LIGHT) max_d2 = 18.0f * 18.0f;
            else if (m >= MDL_TREE_OAK && m <= MDL_TREE_MAPLE) max_d2 = 56.0f * 56.0f;
            else if (m >= MDL_HOUSE_RED && m <= MDL_HOUSE_MODERN) max_d2 = 52.0f * 52.0f;

            for (int i = 0; i < cm_n && inst_total < max_inst; ++i) {
                const auto &vec = g_chunk_inst_by_mdl[cm_vis[i]][m];
                if (vec.empty()) continue;
                uint32_t wrote = ppc_filter_copy_instances(
                    g_inst_flat + inst_total, max_inst - inst_total,
                    vec.data(), (uint32_t)vec.size(), g_app.cam_tx, g_app.cam_tz, max_d2);
                inst_total += wrote;
            }
            // Append dynamic vehicles of this model
            for (const ChunkInstance &ci : g_dyn_inst_cpu) {
                if ((int)ci.model_id != m || inst_total >= max_inst) continue;
                ModelInstance &mi = g_inst_flat[inst_total++];
                mi.px = ci.px; mi.py = ci.py; mi.pz = ci.pz; mi.cos_yaw = cosf(ci.yaw);
                mi.sx = ci.sx; mi.sy = ci.sy; mi.sz = ci.sz; mi.sin_yaw = sinf(ci.yaw);
                mi.tr = ci.tr; mi.tg = ci.tg; mi.tb = ci.tb; mi.emissive = ci.emissive;
            }
            inst_count[m] = inst_total - inst_first[m];
        }
        if (inst_total > 0) {
            write_gpu_words(g_gpu.inst_vb[slot], g_inst_flat, inst_total * (uint32_t)sizeof(ModelInstance));
        }
    }
    const XsdkRepeatedIndices *rep_idx = g_models.loaded ? (const XsdkRepeatedIndices *)g_models.repeated_indices : nullptr;

    const bool gz_active = update_godzilla_gpu(*g_app.sim, g_app.ui.time_sec, slot);
    uint32_t draws = 0, tris = 0;

    // --- Pass 0: Ultra-Fast Untiled 768x768 Shadow Map in Disjoint eDRAM Tiles 1440..1919 ---
    xsdk_gpu_set_target_at(SHADOW_MAP_W, SHADOW_MAP_H, 0u, SHADOW_EDRAM_DEPTH_TILE);
    xsdk_gpu_set_raster(&g_gpu.raster_shadow);
    xsdk_gpu_set_depth_stencil(&g_gpu.ds_opaque);
    xsdk_gpu_set_blend(&g_gpu.blend_shadow);
    xsdk_gpu_set_shaders(&g_gpu.shadow_vs, &g_gpu.shadow_ps);
    xsdk_built_shader_set_literals(&shadow_vert);
    xsdk_built_shader_set_literals(&shadow_frag);
    xsdk_gpu_set_vertex_constants(SHADOW_VERT_PUSH, wpush.shadow_view_proj, SHADOW_VERT_PUSH_REGISTERS);
    for (int i = 0; i < sh_n; ++i) {
        const ChunkGpu &cg = g_gpu.chunks[sh_vis[i]];
        xsdk_gpu_set_vertices(0, xsdk_gpu_address(g_gpu.chunk_arena) + cg.byte_offset, cg.vertex_count * (uint32_t)sizeof(WorldVertex));
        xsdk_gpu_draw(XSDK_PRIMITIVE_TRIANGLE_LIST, cg.vertex_count);
        draws++; tris += cg.vertex_count / 3u;
    }
    if (rep_idx && (inst_total > 0 || gz_active)) {
        xsdk_gpu_set_shaders(&g_gpu.inst_shadow_vs, &g_gpu.shadow_ps);
        xsdk_built_shader_set_literals(&instanced_shadow_vert);
        xsdk_built_shader_set_literals(&shadow_frag);
        xsdk_gpu_set_vertex_constants(INSTANCED_SHADOW_VERT_PUSH, wpush.shadow_view_proj, INSTANCED_SHADOW_VERT_PUSH_REGISTERS);
        if (inst_total > 0) {
            xsdk_gpu_set_vertices(1, xsdk_gpu_address(g_gpu.inst_vb[slot]), inst_total * (uint32_t)sizeof(ModelInstance));
            for (int m = 0; m < MDL_COUNT; ++m) {
                // Skip vehicles, streetlights, traffic lights & trees in shadow pass (buildings 0..23 + infra 44..47 cast shadows!)
                if (inst_count[m] == 0) continue;
                if (m >= MDL_VEH_TAXI && m <= MDL_VEH_SEMI) continue;
                if (m >= MDL_TREE_OAK && m <= MDL_TRAFFIC_LIGHT) continue;
                const ModelMeta &mm = g_models.meta[m];
                xsdk_gpu_set_vertices(0, g_models.vb_addr + mm.vb_offset, mm.vert_count * (uint32_t)sizeof(ModelVertex));
                xsdk_gpu_draw_indexed_instanced(XSDK_PRIMITIVE_TRIANGLE_LIST, &rep_idx[m], inst_first[m], inst_count[m]);
                draws++; tris += (mm.idx_count / 3u) * inst_count[m];
            }
        }
        if (gz_active) {
            xsdk_gpu_set_vertices(1, xsdk_gpu_address(g_godzilla.inst_vb[slot]), (uint32_t)sizeof(ModelInstance));
            xsdk_gpu_set_vertices(0, xsdk_gpu_address(g_godzilla.vb[slot]), g_godzilla.vert_count * (uint32_t)sizeof(ModelVertex));
            xsdk_gpu_draw_indexed_instanced(XSDK_PRIMITIVE_TRIANGLE_LIST, &g_godzilla.rep, 0u, 1u);
            draws++; tris += g_godzilla.idx_count / 3u;
        }
    }
    xsdk_gpu_resolve_depth_texture(&g_gpu.shadow_tex);

    // --- Pass 1: Direct Untiled 1280x720 eDRAM Main Scene + Early-Z Sky + UI -> Single Final Resolve! ---
    xsdk_gpu_set_target(width, height);
    xsdk_gpu_set_raster(&g_gpu.raster_world);
    xsdk_gpu_set_depth_stencil(&g_gpu.ds_opaque);
    xsdk_gpu_set_blend(&g_gpu.blend_opaque);
    xsdk_gpu_set_shaders(&g_gpu.world_vs, &g_gpu.world_ps);
    xsdk_built_shader_set_literals(&world_vert);
    xsdk_built_shader_set_literals(&world_frag);
    xsdk_gpu_set_vertex_constants(WORLD_VERT_PUSH, wpush.view_proj, WORLD_VERT_PUSH_REGISTERS);
    xsdk_gpu_set_pixel_constants(WORLD_FRAG_PUSH, wpush.view_proj, WORLD_FRAG_PUSH_REGISTERS);
    xsdk_gpu_set_texture(WORLD_FRAG_SAMPLER_0_0, &g_gpu.world_tex, &g_gpu.samp_world);
    xsdk_gpu_set_texture(WORLD_FRAG_SAMPLER_0_1, &g_gpu.shadow_tex, &g_gpu.samp_shadow);
    xsdk_gpu_set_texture(WORLD_FRAG_SAMPLER_0_2, &g_gpu.normal_tex, &g_gpu.samp_normal);
    xsdk_gpu_set_texture(WORLD_FRAG_SAMPLER_0_3, &g_gpu.orm_tex, &g_gpu.samp_orm);
    xsdk_gpu_set_texture(WORLD_FRAG_SAMPLER_0_4, &g_gpu.macro_tex, &g_gpu.samp_macro);
    xsdk_gpu_set_texture(WORLD_FRAG_SAMPLER_0_5, active_cube, &g_gpu.samp_cube);

    for (int i = 0; i < cm_n; ++i) {
        const ChunkGpu &cg = g_gpu.chunks[cm_vis[i]];
        xsdk_gpu_set_vertices(0, xsdk_gpu_address(g_gpu.chunk_arena) + cg.byte_offset, cg.vertex_count * (uint32_t)sizeof(WorldVertex));
        xsdk_gpu_draw(XSDK_PRIMITIVE_TRIANGLE_LIST, cg.vertex_count);
        draws++; tris += cg.vertex_count / 3u;
    }
    if (dyn_opaque_bytes > 0) {
        xsdk_gpu_set_vertices(0, xsdk_gpu_address(g_gpu.dyn_world_vb[slot]), dyn_opaque_bytes);
        xsdk_gpu_draw(XSDK_PRIMITIVE_TRIANGLE_LIST, (uint32_t)g_dyn_opaque_cpu.size());
        draws++;
    }
    if (rep_idx && (inst_total > 0 || gz_active)) {
        if (inst_total > 0) {
            // 1) AAA Hard-Surface Architectural Buildings (00..23) + Infra/Ruins (44..47) with real CC0 DXN normals!
            xsdk_gpu_set_shaders(&g_gpu.inst_vs, &g_gpu.arch_ps);
            xsdk_built_shader_set_literals(&instanced_vert);
            xsdk_built_shader_set_literals(&arch_frag);
            xsdk_gpu_set_vertex_constants(INSTANCED_VERT_PUSH, wpush.view_proj, INSTANCED_VERT_PUSH_REGISTERS);
            xsdk_gpu_set_pixel_constants(ARCH_FRAG_PUSH, wpush.view_proj, ARCH_FRAG_PUSH_REGISTERS);
            xsdk_gpu_set_texture(ARCH_FRAG_SAMPLER_0_0, &g_gpu.arch_alb_tex, &g_gpu.samp_arch_alb);
            xsdk_gpu_set_texture(ARCH_FRAG_SAMPLER_0_1, &g_gpu.shadow_tex, &g_gpu.samp_shadow);
            xsdk_gpu_set_texture(ARCH_FRAG_SAMPLER_0_2, &g_gpu.arch_nrm_tex, &g_gpu.samp_arch_nrm);
            xsdk_gpu_set_texture(ARCH_FRAG_SAMPLER_0_3, &g_gpu.arch_orm_tex, &g_gpu.samp_arch_orm);
            xsdk_gpu_set_texture(ARCH_FRAG_SAMPLER_0_4, active_cube, &g_gpu.samp_cube);
            xsdk_gpu_set_vertices(1, xsdk_gpu_address(g_gpu.inst_vb[slot]), inst_total * (uint32_t)sizeof(ModelInstance));
            for (int m = 0; m < MDL_COUNT; ++m) {
                if (m >= 24 && m < 44) continue;
                if (inst_count[m] == 0) continue;
                const ModelMeta &mm = g_models.meta[m];
                xsdk_gpu_set_vertices(0, g_models.vb_addr + mm.vb_offset, mm.vert_count * (uint32_t)sizeof(ModelVertex));
                xsdk_gpu_draw_indexed_instanced(XSDK_PRIMITIVE_TRIANGLE_LIST, &rep_idx[m], inst_first[m], inst_count[m]);
                draws++; tris += (mm.idx_count / 3u) * inst_count[m];
            }
        }

        // 2) High-Res 512px/cell Props (24..43: vehicles, aircraft, ship, locomotive, trees, street furniture)
        xsdk_gpu_set_shaders(&g_gpu.inst_vs, &g_gpu.inst_ps);
        xsdk_built_shader_set_literals(&instanced_vert);
        xsdk_built_shader_set_literals(&instanced_frag);
        xsdk_gpu_set_vertex_constants(INSTANCED_VERT_PUSH, wpush.view_proj, INSTANCED_VERT_PUSH_REGISTERS);
        xsdk_gpu_set_pixel_constants(INSTANCED_FRAG_PUSH, wpush.view_proj, INSTANCED_FRAG_PUSH_REGISTERS);
        xsdk_gpu_set_texture(INSTANCED_FRAG_SAMPLER_0_0, &g_gpu.models_alb_tex, &g_gpu.samp_prop_alb);
        xsdk_gpu_set_texture(INSTANCED_FRAG_SAMPLER_0_1, &g_gpu.shadow_tex, &g_gpu.samp_shadow);
        xsdk_gpu_set_texture(INSTANCED_FRAG_SAMPLER_0_2, &g_gpu.models_orm_tex, &g_gpu.samp_prop_orm);
        xsdk_gpu_set_texture(INSTANCED_FRAG_SAMPLER_0_3, active_cube, &g_gpu.samp_cube);
        if (inst_total > 0) {
            xsdk_gpu_set_vertices(1, xsdk_gpu_address(g_gpu.inst_vb[slot]), inst_total * (uint32_t)sizeof(ModelInstance));
            for (int m = 24; m < 44 && m < MDL_COUNT; ++m) {
                if (inst_count[m] == 0) continue;
                const ModelMeta &mm = g_models.meta[m];
                xsdk_gpu_set_vertices(0, g_models.vb_addr + mm.vb_offset, mm.vert_count * (uint32_t)sizeof(ModelVertex));
                xsdk_gpu_draw_indexed_instanced(XSDK_PRIMITIVE_TRIANGLE_LIST, &rep_idx[m], inst_first[m], inst_count[m]);
                draws++; tris += (mm.idx_count / 3u) * inst_count[m];
            }
        }
        // 3) Animated 3D Godzilla (dedicated 512x512 DXT1 skin + Cherenkov dorsal plates + matte reptile ORM!)
        if (gz_active) {
            xsdk_gpu_set_texture(INSTANCED_FRAG_SAMPLER_0_0, &g_godzilla.alb_tex, &g_godzilla.samp_alb);
            xsdk_gpu_set_texture(INSTANCED_FRAG_SAMPLER_0_2, &g_godzilla.orm_tex, &g_gpu.samp_point);
            xsdk_gpu_set_vertices(1, xsdk_gpu_address(g_godzilla.inst_vb[slot]), (uint32_t)sizeof(ModelInstance));
            xsdk_gpu_set_vertices(0, xsdk_gpu_address(g_godzilla.vb[slot]), g_godzilla.vert_count * (uint32_t)sizeof(ModelVertex));
            xsdk_gpu_draw_indexed_instanced(XSDK_PRIMITIVE_TRIANGLE_LIST, &g_godzilla.rep, 0u, 1u);
            draws++; tris += g_godzilla.idx_count / 3u;
        }
    }

    // Draw Sky LAST with depth_test=LESS_EQUAL, depth_write=false so Early-Z rejects ~88% of sky pixels!
    xsdk_gpu_set_raster(&g_gpu.raster_none);
    xsdk_gpu_set_depth_stencil(&g_gpu.ds_translucent);
    xsdk_gpu_set_blend(&g_gpu.blend_opaque);
    xsdk_gpu_set_shaders(&g_gpu.sky_vs, &g_gpu.sky_ps);
    xsdk_built_shader_set_literals(&sky_vert);
    xsdk_built_shader_set_literals(&sky_frag);
    xsdk_gpu_set_pixel_constants(SKY_FRAG_PUSH, sky.zenith, SKY_FRAG_PUSH_REGISTERS);
    xsdk_gpu_set_texture(SKY_FRAG_SAMPLER_0_0, &g_gpu.sky_day_cube, &g_gpu.samp_cube);
    xsdk_gpu_set_texture(SKY_FRAG_SAMPLER_0_1, &g_gpu.sky_sunset_cube, &g_gpu.samp_cube);
    draw_fullscreen_quad();
    draws++;

    if (dyn_trans_bytes > 0) {
        xsdk_gpu_set_shaders(&g_gpu.world_vs, &g_gpu.world_ps);
        xsdk_built_shader_set_literals(&world_vert);
        xsdk_built_shader_set_literals(&world_frag);
        xsdk_gpu_set_vertex_constants(WORLD_VERT_PUSH, wpush.view_proj, WORLD_VERT_PUSH_REGISTERS);
        xsdk_gpu_set_pixel_constants(WORLD_FRAG_PUSH, wpush.view_proj, WORLD_FRAG_PUSH_REGISTERS);
        xsdk_gpu_set_texture(WORLD_FRAG_SAMPLER_0_0, &g_gpu.world_tex, &g_gpu.samp_world);
        xsdk_gpu_set_texture(WORLD_FRAG_SAMPLER_0_1, &g_gpu.shadow_tex, &g_gpu.samp_shadow);
        xsdk_gpu_set_texture(WORLD_FRAG_SAMPLER_0_2, &g_gpu.normal_tex, &g_gpu.samp_normal);
        xsdk_gpu_set_texture(WORLD_FRAG_SAMPLER_0_3, &g_gpu.orm_tex, &g_gpu.samp_orm);
        xsdk_gpu_set_texture(WORLD_FRAG_SAMPLER_0_4, &g_gpu.macro_tex, &g_gpu.samp_macro);
        xsdk_gpu_set_texture(WORLD_FRAG_SAMPLER_0_5, active_cube, &g_gpu.samp_cube);
        xsdk_gpu_set_raster(&g_gpu.raster_decal);
        xsdk_gpu_set_depth_stencil(&g_gpu.ds_translucent);
        xsdk_gpu_set_blend(&g_gpu.blend_alpha);
        xsdk_gpu_set_vertices(0, xsdk_gpu_address(g_gpu.dyn_world_vb[slot]) + dyn_opaque_bytes, dyn_trans_bytes);
        xsdk_gpu_draw(XSDK_PRIMITIVE_TRIANGLE_LIST, (uint32_t)g_dyn_cpu.size());
        draws++;
    }

    // Crisp Native 720p UI drawn directly into eDRAM before the single final resolve!
    if (!g_ui_cpu.batches.empty() && ui_bytes > 0) {
        xsdk_gpu_set_raster(&g_gpu.raster_none);
        xsdk_gpu_set_depth_stencil(&g_gpu.ds_ui);
        xsdk_gpu_set_blend(&g_gpu.blend_alpha);
        xsdk_gpu_set_shaders(&g_gpu.ui_vs, &g_gpu.ui_ps);
        xsdk_built_shader_set_literals(&ui_vert);
        xsdk_built_shader_set_literals(&ui_frag);
        const float screen_scale[4] = { 2.0f / (float)SCREEN_W, -2.0f / (float)SCREEN_H, -1.0f, 1.0f };
        xsdk_gpu_set_vertex_constants(UI_VERT_PUSH, screen_scale, UI_VERT_PUSH_REGISTERS);
        const uint32_t vb_addr = xsdk_gpu_address(g_gpu.ui_vb[slot]);
        for (const UiBatch &b : g_ui_cpu.batches) {
            if (b.vertex_count == 0) continue;
            const XsdkTexture *tex = &g_gpu.white_tex;
            const XsdkSamplerState *samp = &g_gpu.samp_ui;
            switch (b.tex) {
            case UITEX_FONT:    tex = &g_gpu.font_tex; break;
            case UITEX_ROUND:   tex = &g_gpu.round_tex; break;
            case UITEX_ICONS:   tex = &g_gpu.icon_tex; break;
            case UITEX_MINIMAP: tex = &g_gpu.minimap_tex[slot]; samp = &g_gpu.samp_point; break;
            default: break;
            }
            xsdk_gpu_set_texture(UI_FRAG_SAMPLER_0_0, tex, samp);
            xsdk_gpu_set_vertices(0, vb_addr + b.first_vertex * (uint32_t)sizeof(UiVertex), b.vertex_count * (uint32_t)sizeof(UiVertex));
            xsdk_gpu_draw(XSDK_PRIMITIVE_TRIANGLE_LIST, b.vertex_count);
            draws++;
        }
    }

    xsdk_gpu_resolve(target_addr, width, height, CLEAR_ARGB);
    g_gpu.frame_fence[slot] = xsdk_gpu_fence();
    g_gpu.last_fence = g_gpu.frame_fence[slot];
    g_gpu.frame_idx++;
    g_last_draws = draws;
    g_last_inst = inst_total;
    g_last_tris = tris;
}

static uint64_t get_perf_us() {
    uint64_t t100ns = 0;
    KeQuerySystemTime(&t100ns);
    return t100ns / 10ULL;
}

static void free_gpu_resources() {
    xsdk_texture_free(&g_gpu.shadow_tex);
    xsdk_texture_free(&g_gpu.world_tex);
    xsdk_texture_free(&g_gpu.normal_tex);
    xsdk_texture_free(&g_gpu.orm_tex);
    xsdk_texture_free(&g_gpu.macro_tex);
    xsdk_texture_free(&g_gpu.arch_alb_tex);
    xsdk_texture_free(&g_gpu.arch_nrm_tex);
    xsdk_texture_free(&g_gpu.arch_orm_tex);
    xsdk_texture_free(&g_gpu.models_alb_tex);
    xsdk_texture_free(&g_gpu.models_orm_tex);
    g_models.free_xbox360();
    if (g_godzilla.ib) xsdk_gpu_free(g_godzilla.ib);
    if (g_godzilla.vb[0]) xsdk_gpu_free(g_godzilla.vb[0]);
    if (g_godzilla.vb[1]) xsdk_gpu_free(g_godzilla.vb[1]);
    if (g_godzilla.inst_vb[0]) xsdk_gpu_free(g_godzilla.inst_vb[0]);
    if (g_godzilla.inst_vb[1]) xsdk_gpu_free(g_godzilla.inst_vb[1]);
    xsdk_texture_free(&g_godzilla.alb_tex);
    xsdk_texture_free(&g_godzilla.orm_tex);
    xsdk_texture_free(&g_gpu.sky_day_cube);
    xsdk_texture_free(&g_gpu.sky_sunset_cube);
    xsdk_texture_free(&g_gpu.font_tex);
    xsdk_texture_free(&g_gpu.round_tex);
    xsdk_texture_free(&g_gpu.icon_tex);
    xsdk_texture_free(&g_gpu.white_tex);
    xsdk_texture_free(&g_gpu.minimap_tex[0]);
    xsdk_texture_free(&g_gpu.minimap_tex[1]);
    if (g_gpu.sky_vb) xsdk_gpu_free(g_gpu.sky_vb);
    if (g_gpu.chunk_arena) xsdk_gpu_free(g_gpu.chunk_arena);
    if (g_gpu.dyn_world_vb[0]) xsdk_gpu_free(g_gpu.dyn_world_vb[0]);
    if (g_gpu.dyn_world_vb[1]) xsdk_gpu_free(g_gpu.dyn_world_vb[1]);
    if (g_gpu.inst_vb[0]) xsdk_gpu_free(g_gpu.inst_vb[0]);
    if (g_gpu.inst_vb[1]) xsdk_gpu_free(g_gpu.inst_vb[1]);
    if (g_gpu.ui_vb[0]) xsdk_gpu_free(g_gpu.ui_vb[0]);
    if (g_gpu.ui_vb[1]) xsdk_gpu_free(g_gpu.ui_vb[1]);
    if (g_gpu.emu_fb[0]) xsdk_gpu_free(g_gpu.emu_fb[0]);
    if (g_gpu.emu_fb[1]) xsdk_gpu_free(g_gpu.emu_fb[1]);
    xsdk_shader_free(&g_gpu.shadow_vs); xsdk_shader_free(&g_gpu.shadow_ps);
    xsdk_shader_free(&g_gpu.inst_shadow_vs);
    xsdk_shader_free(&g_gpu.inst_vs); xsdk_shader_free(&g_gpu.arch_ps); xsdk_shader_free(&g_gpu.inst_ps);
    xsdk_shader_free(&g_gpu.world_vs); xsdk_shader_free(&g_gpu.world_ps);
    xsdk_shader_free(&g_gpu.sky_vs); xsdk_shader_free(&g_gpu.sky_ps);
    xsdk_shader_free(&g_gpu.ui_vs); xsdk_shader_free(&g_gpu.ui_ps);
}

} // namespace

int main(void) {
    xsdk_log_write("micropolis360: booting APEX 360 ARCHITECT Edition (AAA buildings + linear PBR + direct eDRAM)");
    NTSTATUS st = xsdk_gpu_open();
    if (!NT_SUCCESS(st)) {
        xsdk_log_write("micropolis360: xsdk_gpu_open failed: 0x%08X", (unsigned)st);
        return 1;
    }

    // Open display FIRST so the real Xbox 360 TV lights up immediately during asset upload!
    uint32_t width = SCREEN_W, height = SCREEN_H;
    st = xsdk_present_open(XSDK_DISPLAY_720P, PRESENT_BUFFERS, SWAP_INTERVAL, &width, &height);
    if (!NT_SUCCESS(st)) {
        xsdk_log_write("micropolis360: xsdk_present_open failed: 0x%08X; using VdSwap fallback", (unsigned)st);
        const uint32_t fb_bytes = xsdk_gpu_resolve_bytes(SCREEN_W, SCREEN_H);
        g_gpu.emu_fb[0] = xsdk_gpu_alloc(fb_bytes);
        g_gpu.emu_fb[1] = xsdk_gpu_alloc(fb_bytes);
        if (!g_gpu.emu_fb[0] || !g_gpu.emu_fb[1]) { xsdk_gpu_close(); return 1; }
        g_gpu.use_emu_swap = true;
        width = SCREEN_W; height = SCREEN_H;
    } else {
        uint32_t boot_addr = 0;
        if (NT_SUCCESS(xsdk_present_begin(&boot_addr, BEGIN_TIMEOUT_MS))) {
            xsdk_gpu_set_target(width, height);
            xsdk_gpu_resolve(boot_addr, width, height, CLEAR_ARGB);
            xsdk_present_end();
        }
    }

    if (!init_shaders_and_states() || !init_textures_and_buffers()) {
        xsdk_log_write("micropolis360: GPU asset init failed");
        if (!g_gpu.use_emu_swap) xsdk_present_close();
        free_gpu_resources();
        xsdk_gpu_close();
        return 1;
    }

    Language lang = (xsdk_system_language() == XSDK_LANGUAGE_ENGLISH) ? LANG_EN : LANG_IT;
    audio_init();
    g_app.init(lang, "game:/saves");
    xsdk_log_write("micropolis360: ready %ux%u MSAA=%ux shadow=%u",
                   (unsigned)width, (unsigned)height, (unsigned)MSAA_SAMPLES, (unsigned)SHADOW_MAP_W);

    uint32_t prev_buttons = 0;
    uint64_t last_us = get_perf_us();
    g_perf_start_us = last_us;
    float last_rumble_low = 0.0f, last_rumble_high = 0.0f;
    (void)xsdk_system_ui_open();

    while (!g_app.quit_requested) {
        const uint64_t now_us = get_perf_us();
        float dt = (last_us > 0 && now_us > last_us) ? (float)(now_us - last_us) / 1000000.0f : (1.0f / 60.0f);
        last_us = now_us;
        if (dt > 0.05f) dt = 0.05f;

        const bool guide_open = xsdk_system_ui_open();
        audio_set_paused(guide_open || g_app.ui.screen == SCR_PAUSE);

        GameInput in{};
        if (!guide_open) {
            INPUT_STATE pad{};
            if (XamInputGetState(0, 0, &pad) == 0) {
                uint32_t held = map_buttons(pad.gamepad.buttons);
                in.held = held; in.pressed = held & ~prev_buttons; prev_buttons = held;
                in.lx = norm_stick(pad.gamepad.thumb_lx); in.ly = norm_stick(pad.gamepad.thumb_ly);
                in.rx = norm_stick(pad.gamepad.thumb_rx); in.ry = norm_stick(pad.gamepad.thumb_ry);
                in.lt = (float)pad.gamepad.left_trigger / 255.0f;
                in.rt = (float)pad.gamepad.right_trigger / 255.0f;
            } else {
                prev_buttons = 0;
            }
        }

        g_app.update(in, dt);

        if (g_app.rumble_low != last_rumble_low || g_app.rumble_high != last_rumble_high) {
            last_rumble_low = g_app.rumble_low; last_rumble_high = g_app.rumble_high;
            INPUT_VIBRATION vib{};
            vib.left_motor_speed = (uint16_t)(last_rumble_low * 65535.0f);
            vib.right_motor_speed = (uint16_t)(last_rumble_high * 65535.0f);
            XamInputSetState(0, 0, &vib);
        }

        const uint32_t slot = g_gpu.frame_idx & 1u;
        // Wait for previous use of double-buffered command buffer & VBs (critical on real Xbox 360!)
        if (g_gpu.frame_fence[slot] != 0) {
            xsdk_gpu_wait(g_gpu.frame_fence[slot], FENCE_TIMEOUT_MS);
        }

        if (!g_gpu.use_emu_swap) {
            uint32_t target_addr = 0;
            st = xsdk_present_begin(&target_addr, BEGIN_TIMEOUT_MS);
            if (!NT_SUCCESS(st)) { xsdk_log_write("micropolis360: present_begin failed: 0x%08X", (unsigned)st); break; }
            render_frame(target_addr, width, height, slot);
            xsdk_present_end();
        } else {
            uint32_t target_addr = xsdk_gpu_address(g_gpu.emu_fb[slot]);
            render_frame(target_addr, width, height, slot);
            GpuSurfaceCompat shown{};
            (void)xsdk_gpu_swap(g_gpu.emu_fb[slot], width, height, &shown);
            g_gpu.frame_fence[slot] = xsdk_gpu_fence();
            g_gpu.last_fence = g_gpu.frame_fence[slot];
        }

        if (++g_perf_frames >= 60u) {
            const uint64_t end_us = get_perf_us();
            const float avg_ms = (float)(end_us - g_perf_start_us) / (1000.0f * (float)g_perf_frames);
            const float fps = avg_ms > 0.01f ? (1000.0f / avg_ms) : 0.0f;
            xsdk_log_write("perf: avg_ms=%.2f fps=%.1f draws=%u inst=%u tris=%u",
                           avg_ms, fps, (unsigned)g_last_draws, (unsigned)g_last_inst, (unsigned)g_last_tris);
            g_perf_frames = 0;
            g_perf_start_us = end_us;
        }
    }

    INPUT_VIBRATION zero_vib{};
    XamInputSetState(0, 0, &zero_vib);
    audio_shutdown();
    g_app.shutdown();
    if (!g_gpu.use_emu_swap) xsdk_present_close();
    free_gpu_resources();
    xsdk_gpu_close();
    xsdk_log_write("micropolis360: clean exit");
    return 0;
}
