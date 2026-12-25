// Micropolis 360 - Native Sony PSP (sceGu / sceGum VFPU) Host
// Self-contained EBOOT.PBP (480x272 widescreen, 333 MHz, 44.1 kHz stereo sceAudio,
// all 48 3D models + animated 3D Godzilla + baked night windows, swizzled mipmapped textures,
// canonical-scale baked normals for accurate PSP GE lighting, portable ./saves/).

#include <pspctrl.h>
#include <pspdebug.h>
#include <pspdisplay.h>
#include <pspge.h>
#include <pspgu.h>
#include <pspgum.h>
#include <pspiofilemgr.h>
#include <pspkernel.h>
#include <psppower.h>
#include <psputility.h>

#include <algorithm>
#include <cmath>
#include <cstdarg>
#include <cstdint>
#include <cstdio>
#include <cstdlib>
#include <cstring>
#include <vector>

#include "app.h"
#include "audio.h"
#include "generated/psp/psp_font_512.h"
#include "mesh_builder.h"
#include "micropolis.h"
#include "model_library.h"
#include "textures.h"
#include "ui.h"

PSP_MODULE_INFO("Micropolis360", 0, 1, 0);
PSP_MAIN_THREAD_ATTR(THREAD_ATTR_USER | THREAD_ATTR_VFPU);
PSP_HEAP_SIZE_KB(-1024);
PSP_MAIN_THREAD_STACK_SIZE_KB(256);

extern "C" {
    extern const uint8_t psp_world_alb_start[],      psp_world_alb_end[];
    extern const uint8_t psp_arch_alb_start[],       psp_arch_alb_end[];
    extern const uint8_t psp_arch_night_alb_start[], psp_arch_night_alb_end[];
    extern const uint8_t psp_prop_alb_start[],       psp_prop_alb_end[];
    extern const uint8_t psp_godzilla_alb_start[],   psp_godzilla_alb_end[];
    extern const uint8_t psp_models_mesh_start[],    psp_models_mesh_end[];
    extern const uint8_t psp_godzilla_anim_start[],  psp_godzilla_anim_end[];
}

namespace {

// ---------- Hardware Constants ----------
static constexpr uint32_t BUF_W = 512;
static constexpr uint32_t SCR_W = 480;
static constexpr uint32_t SCR_H = 272;
static constexpr int MAX_RESIDENT_CHUNKS = 40;
static constexpr uint32_t MAX_DYN_VERTS = 16384;
static constexpr uint32_t MAX_UI_VERTS  = 16384;
static constexpr float PI_F = 3.14159265f;

// 512 KB GE Display List (ample headroom for dense cities like Kyoto/Haight)
static unsigned int __attribute__((aligned(16))) g_list[131072];
// 256-entry CLUT for GU_PSM_T8 alpha font
static uint32_t __attribute__((aligned(16))) g_font_clut[256];

// Exit callback state
static volatile int g_psp_running = 1;

static int exit_callback(int, int, void *) {
    g_psp_running = 0;
    return 0;
}

static int callback_thread(SceSize, void *) {
    int cbid = sceKernelCreateCallback("Exit Callback", exit_callback, nullptr);
    sceKernelRegisterExitCallback(cbid);
    sceKernelSleepThreadCB();
    return 0;
}

static void setup_exit_callback() {
    SceUID thid = sceKernelCreateThread("update_thread", callback_thread, 0x11, 0xFA0, 0, nullptr);
    if (thid >= 0) sceKernelStartThread(thid, 0, nullptr);
}

// ---------- PSP Vertex Structs (GE hardware order: UV, Color, Normal, Pos) ----------
struct PspWorldVert {
    float u, v;
    uint32_t abgr;
    int8_t nx, ny, nz, pad;
    float x, y, z;
}; // 28 bytes

struct PspModelVert {
    float u, v;
    int8_t nx, ny, nz, pad;
    float x, y, z;
}; // 24 bytes

struct PspUiVert {
    float u, v;
    uint32_t abgr;
    float x, y, z;
}; // 20 bytes

struct PspSkyVert {
    uint32_t abgr;
    float x, y, z;
}; // 16 bytes

struct PspInst {
    uint16_t model_id;
    uint16_t flags;
    float px, py, pz;
    float sx, sy, sz; // pre-divided by canon_scale!
    float cos_y, sin_y;
    uint32_t abgr;
};

struct PspModelEntry {
    uint32_t vb_offset;
    uint32_t vert_count;
    uint32_t ib_offset;
    uint32_t idx_count;
    float canon_scale;
    float bbox_w, bbox_h, bbox_d;
};

struct PspChunk {
    std::vector<PspWorldVert> verts;
    std::vector<PspInst> insts;
    uint32_t last_used_frame = 0;
    bool built = false;
};

struct PspGodzilla {
    bool loaded = false;
    bool yaw_init = false;
    float cur_yaw = 0.0f;
    uint32_t frame_count = 0;
    uint32_t vert_count = 0;
    uint32_t idx_count = 0;
    const float *uv = nullptr;
    const uint16_t *idxs = nullptr;
    const float *poses = nullptr;
    std::vector<PspModelVert> morph_vb;
};

// ---------- Helpers ----------
static inline uint32_t pack_abgr_f(float r, float g, float b, float a) {
    auto c = [](float v) -> uint32_t {
        int i = (int)(v * 255.0f + 0.5f);
        if (i < 0) i = 0; else if (i > 255) i = 255;
        return (uint32_t)i;
    };
    return (c(a) << 24) | (c(b) << 16) | (c(g) << 8) | c(r);
}

static inline uint32_t argb_to_abgr(uint32_t argb) {
    return (argb & 0xFF00FF00u) | ((argb & 0x00FF0000u) >> 16) | ((argb & 0x000000FFu) << 16);
}

static inline uint16_t argb_to_psp4444(uint32_t argb) {
    uint16_t a = (uint16_t)((argb >> 28) & 0xFu);
    uint16_t r = (uint16_t)((argb >> 20) & 0xFu);
    uint16_t g = (uint16_t)((argb >> 12) & 0xFu);
    uint16_t b = (uint16_t)((argb >> 4)  & 0xFu);
    return (uint16_t)((a << 12) | (b << 8) | (g << 4) | r);
}

static void swizzle_fast(uint8_t *out, const uint8_t *in, uint32_t width_bytes, uint32_t height) {
    uint32_t rowblocks = width_bytes / 16u;
    for (uint32_t y = 0; y < height; ++y) {
        const uint8_t *src = in + y * width_bytes;
        uint32_t by = y >> 3;
        uint32_t ry = y & 7u;
        for (uint32_t bx = 0; bx < rowblocks; ++bx) {
            uint8_t *dst = out + ((by * rowblocks + bx) * 8u + ry) * 16u;
            memcpy(dst, src + bx * 16u, 16u);
        }
    }
}

static inline float clampf(float v, float lo, float hi) {
    return v < lo ? lo : (v > hi ? hi : v);
}

static inline int8_t norm_i8(float v) {
    int i = (int)lrintf(clampf(v, -1.0f, 1.0f) * 127.0f);
    return (int8_t)i;
}

static bool aabb_in_frustum(const float vp[16], const float b[4], float y0, float y1) {
    float xs[2] = { b[0], b[2] };
    float ys[2] = { y0, y1 };
    float zs[2] = { b[1], b[3] };
    int ol = 0, or_ = 0, ob = 0, ot = 0, on = 0, of = 0;
    for (int ix = 0; ix < 2; ++ix)
        for (int iy = 0; iy < 2; ++iy)
            for (int iz = 0; iz < 2; ++iz) {
                float x = xs[ix], y = ys[iy], z = zs[iz];
                float cx = vp[0]*x + vp[4]*y + vp[8]*z + vp[12];
                float cy = vp[1]*x + vp[5]*y + vp[9]*z + vp[13];
                float cz = vp[2]*x + vp[6]*y + vp[10]*z + vp[14];
                float cw = vp[3]*x + vp[7]*y + vp[11]*z + vp[15];
                if (cx < -cw) ol++;
                if (cx >  cw) or_++;
                if (cy < -cw) ob++;
                if (cy >  cw) ot++;
                if (cz < -cw) on++;
                if (cz >  cw) of++;
            }
    return !(ol == 8 || or_ == 8 || ob == 8 || ot == 8 || on == 8 || of == 8);
}

// ---------- Global State ----------
static App g_app;
static PspChunk g_chunks[CHUNK_COUNT];
static float g_chunk_bounds_xz[CHUNK_COUNT][4];

static bool g_models_loaded = false;
static PspModelEntry g_model_entries[MDL_COUNT];
static const uint8_t *g_model_vb = nullptr;
static const uint8_t *g_model_ib = nullptr;
static PspGodzilla g_gz;

static std::vector<WorldVertex> g_tmp_world;
static std::vector<WorldVertex> g_tmp_trans;
static std::vector<ChunkInstance> g_tmp_inst;
static std::vector<PspWorldVert> g_dyn_op_psp;
static std::vector<PspWorldVert> g_dyn_tr_psp;
static std::vector<PspUiVert> g_ui_psp;
static UiDrawList g_ui_cpu;
static uint32_t g_minimap_cpu[WORLD_W * WORLD_H];
static uint32_t g_frame_no = 0;

// VRAM pointers (offsets from 0x04000000 for draw/disp/depth, CPU pointers for textures!)
static uint32_t g_vram_cursor = 0;
static void *g_fbp0 = nullptr;
static void *g_fbp1 = nullptr;
static void *g_zbp  = nullptr;
static uint8_t *g_vram_font = nullptr;
static uint16_t *g_vram_icons = nullptr;
static uint16_t *g_vram_round = nullptr;
static uint32_t *g_vram_minimap = nullptr;
static uint32_t *g_vram_white = nullptr;

static uint32_t vram_alloc_bytes(uint32_t bytes) {
    bytes = (bytes + 15u) & ~15u;
    uint32_t off = g_vram_cursor;
    g_vram_cursor += bytes;
    return off;
}

static uint8_t *vram_ptr(uint32_t off) {
    return (uint8_t *)sceGeEdramGetAddr() + off;
}

// ---------- Asset Initialization ----------
static void init_models() {
    const uint8_t *blob = psp_models_mesh_start;
    size_t sz = (size_t)(psp_models_mesh_end - psp_models_mesh_start);
    if (sz < 20 || memcmp(blob, "P360", 4) != 0) return;
    uint32_t ver = 0, cnt = 0, vb_tot = 0, ib_tot = 0;
    memcpy(&ver, blob + 4, 4);
    memcpy(&cnt, blob + 8, 4);
    memcpy(&vb_tot, blob + 12, 4);
    memcpy(&ib_tot, blob + 16, 4);
    if (ver != 1 || cnt != (uint32_t)MDL_COUNT) return;
    const uint32_t entries_off = 20u;
    memcpy(g_model_entries, blob + entries_off, sizeof(PspModelEntry) * MDL_COUNT);
    g_model_vb = blob + entries_off + (uint32_t)sizeof(PspModelEntry) * MDL_COUNT;
    g_model_ib = g_model_vb + vb_tot;
    g_models_loaded = true;
}

static void init_godzilla() {
    const uint8_t *blob = psp_godzilla_anim_start;
    size_t sz = (size_t)(psp_godzilla_anim_end - psp_godzilla_anim_start);
    if (sz < 16 || memcmp(blob, "P36G", 4) != 0) return;
    uint32_t fc = 0, vc = 0, ic = 0;
    memcpy(&fc, blob + 4, 4);
    memcpy(&vc, blob + 8, 4);
    memcpy(&ic, blob + 12, 4);
    if (fc == 0 || vc == 0 || ic == 0) return;
    size_t off = 16;
    g_gz.uv = (const float *)(blob + off);
    off += vc * 8u;
    g_gz.idxs = (const uint16_t *)(blob + off);
    size_t ib_bytes = ((size_t)ic * 2u + 15u) & ~15u;
    off += ib_bytes;
    g_gz.poses = (const float *)(blob + off);
    g_gz.frame_count = fc;
    g_gz.vert_count = vc;
    g_gz.idx_count = ic;
    g_gz.morph_vb.resize(vc);
    g_gz.loaded = true;
}

static void init_ui_vram_textures() {
    // 1. Font: 512x512 swizzled GU_PSM_T8 (256 KB) + RGBA8888 CLUT
    for (uint32_t i = 0; i < 256; ++i) {
        g_font_clut[i] = (i << 24) | 0x00FFFFFFu;
    }
    g_vram_font = vram_ptr(vram_alloc_bytes(512u * 512u));
    swizzle_fast(g_vram_font, FONT_ATLAS_PIXELS, 512u, 512u);

    // 2. Icons: repack 20 48x48 icons from 1024x64 linear strip into 512x128 (10x2) swizzled GU_PSM_4444 (128 KB)
    std::vector<uint32_t> tmp_icons(ICON_ATLAS_W * ICON_ATLAS_H, 0);
    generate_icon_atlas(tmp_icons.data());
    std::vector<uint16_t> lin_icons(512u * 128u, 0);
    for (int i = 0; i < 20; ++i) {
        int col = i % 10;
        int row = i / 10;
        int sx0 = i * (int)ICON_SIZE;
        int dx0 = col * (int)ICON_SIZE;
        int dy0 = row * (int)ICON_SIZE;
        for (int y = 0; y < (int)ICON_SIZE; ++y) {
            for (int x = 0; x < (int)ICON_SIZE; ++x) {
                uint32_t argb = tmp_icons[(size_t)y * ICON_ATLAS_W + (size_t)(sx0 + x)];
                lin_icons[(size_t)(dy0 + y) * 512u + (size_t)(dx0 + x)] = argb_to_psp4444(argb);
            }
        }
    }
    g_vram_icons = (uint16_t *)vram_ptr(vram_alloc_bytes(512u * 128u * 2u));
    swizzle_fast((uint8_t *)g_vram_icons, (const uint8_t *)lin_icons.data(), 512u * 2u, 128u);

    // 3. Rounded 9-slice panel: 64x64 swizzled GU_PSM_4444 (8 KB)
    std::vector<uint32_t> tmp_round(ROUND_TEX_SIZE * ROUND_TEX_SIZE, 0);
    generate_rounded_box(tmp_round.data());
    std::vector<uint16_t> lin_round(ROUND_TEX_SIZE * ROUND_TEX_SIZE, 0);
    for (size_t i = 0; i < tmp_round.size(); ++i) lin_round[i] = argb_to_psp4444(tmp_round[i]);
    g_vram_round = (uint16_t *)vram_ptr(vram_alloc_bytes(ROUND_TEX_SIZE * ROUND_TEX_SIZE * 2u));
    swizzle_fast((uint8_t *)g_vram_round, (const uint8_t *)lin_round.data(), ROUND_TEX_SIZE * 2u, ROUND_TEX_SIZE);

    // 4. Minimap: 128x128 linear GU_PSM_8888 (64 KB)
    g_vram_minimap = (uint32_t *)vram_ptr(vram_alloc_bytes(128u * 128u * 4u));
    memset(g_vram_minimap, 0xFF, 128u * 128u * 4u);

    // 5. White 16x16 linear GU_PSM_8888 (1 KB)
    g_vram_white = (uint32_t *)vram_ptr(vram_alloc_bytes(16u * 16u * 4u));
    for (int i = 0; i < 256; ++i) g_vram_white[i] = 0xFFFFFFFFu;
}

static void init_gu() {
    g_vram_cursor = 0;
    const uint32_t fb_bytes = BUF_W * SCR_H * 4u; // 0x88000
    const uint32_t z_bytes  = BUF_W * SCR_H * 2u; // 0x44000
    g_fbp0 = (void *)(uintptr_t)vram_alloc_bytes(fb_bytes);
    g_fbp1 = (void *)(uintptr_t)vram_alloc_bytes(fb_bytes);
    g_zbp  = (void *)(uintptr_t)vram_alloc_bytes(z_bytes);
    init_ui_vram_textures();

    sceGuInit();
    sceGuStart(GU_DIRECT, g_list);
    sceGuDrawBuffer(GU_PSM_8888, g_fbp0, BUF_W);
    sceGuDispBuffer(SCR_W, SCR_H, g_fbp1, BUF_W);
    sceGuDepthBuffer(g_zbp, BUF_W);
    sceGuOffset(2048 - (SCR_W / 2), 2048 - (SCR_H / 2));
    sceGuViewport(2048, 2048, SCR_W, SCR_H);
    sceGuDepthRange(65535, 0);
    sceGuScissor(0, 0, SCR_W, SCR_H);
    sceGuEnable(GU_SCISSOR_TEST);
    sceGuDepthFunc(GU_GEQUAL);
    sceGuEnable(GU_DEPTH_TEST);
    sceGuFrontFace(GU_CCW);
    sceGuShadeModel(GU_SMOOTH);
    sceGuEnable(GU_CULL_FACE);
    sceGuEnable(GU_TEXTURE_2D);
    sceGuEnable(GU_CLIP_PLANES);
    sceGuBlendFunc(GU_ADD, GU_SRC_ALPHA, GU_ONE_MINUS_SRC_ALPHA, 0, 0);
    sceGuTexFunc(GU_TFX_MODULATE, GU_TCC_RGBA);
    sceGuTexEnvColor(0x00FFFFFF);
    sceGuFinish();
    sceGuSync(0, 0);
    sceDisplayWaitVblankStart();
    sceGuDisplay(GU_TRUE);
}

// ---------- Mesh Conversion & Lazy LRU Chunk Cache ----------
static void convert_world_verts(const std::vector<WorldVertex> &src, std::vector<PspWorldVert> &dst) {
    dst.resize(src.size());
    for (size_t i = 0; i < src.size(); ++i) {
        const WorldVertex &w = src[i];
        PspWorldVert &p = dst[i];
        p.u = w.u; p.v = w.v;
        // Boost slightly unlit/emissive/water vibrancy cleanly for fixed-function look
        float r = w.r, g = w.g, b = w.b;
        if (w.mat > 0.20f && w.mat < 0.30f) { // water turquoise lift
            r *= 0.85f; g *= 1.05f; b *= 1.15f;
        }
        p.abgr = pack_abgr_f(r, g, b, w.a);
        p.nx = norm_i8(w.nx);
        p.ny = norm_i8(w.ny);
        p.nz = norm_i8(w.nz);
        p.pad = 0;
        p.x = w.x; p.y = w.y; p.z = w.z;
    }
}

static void rebuild_chunk(int idx) {
    int cx = idx % CHUNKS_X;
    int cy = idx / CHUNKS_X;
    PspChunk &ch = g_chunks[idx];
    if (g_models_loaded) {
        build_chunk_scene(*g_app.sim, cx, cy, g_tmp_world, g_tmp_inst);
    } else {
        build_chunk_mesh(*g_app.sim, cx, cy, g_tmp_world);
        g_tmp_inst.clear();
    }
    convert_world_verts(g_tmp_world, ch.verts);
    ch.insts.clear();
    ch.insts.reserve(g_tmp_inst.size());
    for (const ChunkInstance &ci : g_tmp_inst) {
        if (ci.model_id >= MDL_COUNT) continue;
        float cs = g_model_entries[ci.model_id].canon_scale;
        if (cs < 0.01f) cs = 1.0f;
        PspInst pi{};
        pi.model_id = ci.model_id;
        pi.flags = ci.flags;
        pi.px = ci.px; pi.py = ci.py; pi.pz = ci.pz;
        pi.sx = ci.sx / cs; pi.sy = ci.sy / cs; pi.sz = ci.sz / cs;
        pi.cos_y = cosf(ci.yaw);
        pi.sin_y = sinf(ci.yaw);
        pi.abgr = pack_abgr_f(ci.tr, ci.tg, ci.tb, 1.0f);
        ch.insts.push_back(pi);
    }
    ch.built = true;
    ch.last_used_frame = g_frame_no;
    g_app.chunk_dirty[idx] = false;
}

static void evict_lru_chunks(const bool is_vis[CHUNK_COUNT]) {
    int resident = 0;
    for (int i = 0; i < CHUNK_COUNT; ++i) if (g_chunks[i].built) resident++;
    while (resident > MAX_RESIDENT_CHUNKS) {
        int victim = -1;
        uint32_t oldest = 0xFFFFFFFFu;
        for (int i = 0; i < CHUNK_COUNT; ++i) {
            if (!g_chunks[i].built || is_vis[i]) continue;
            if (g_chunks[i].last_used_frame < oldest) {
                oldest = g_chunks[i].last_used_frame;
                victim = i;
            }
        }
        if (victim < 0) break;
        std::vector<PspWorldVert>().swap(g_chunks[victim].verts);
        std::vector<PspInst>().swap(g_chunks[victim].insts);
        g_chunks[victim].built = false;
        g_app.chunk_dirty[victim] = true;
        resident--;
    }
}

// ---------- Texture Binding ----------
static void bind_swizzled_mips(const uint8_t *base, int psm, int w, int h, int levels) {
    sceGuClutMode(GU_PSM_8888, 0, 0, 0);
    sceGuTexMode(psm, levels - 1, 0, GU_TRUE);
    const uint8_t *p = base;
    int mw = w, mh = h;
    for (int lv = 0; lv < levels; ++lv) {
        sceGuTexImage(lv, mw, mh, mw, p);
        p += (size_t)mw * (size_t)mh * 2u;
        mw >>= 1;
        mh >>= 1;
    }
    sceGuTexLevelMode(GU_TEXTURE_AUTO, 0.0f);
    sceGuTexFunc(GU_TFX_MODULATE, GU_TCC_RGBA);
    sceGuTexFilter(GU_LINEAR_MIPMAP_LINEAR, GU_LINEAR);
    sceGuTexWrap(GU_CLAMP, GU_CLAMP);
    sceGuTexScale(1.0f, 1.0f);
    sceGuTexOffset(0.0f, 0.0f);
}

// ---------- Animated Godzilla ----------
static bool update_godzilla_psp(const Micropolis &sim, float time_sec) {
    if (!g_gz.loaded) return false;
    const SimSprite *sp = nullptr;
    for (const SimSprite *s = sim.spriteList; s != nullptr; s = s->next) {
        if (s->type == SPRITE_MONSTER && s->frame > 0) { sp = s; break; }
    }
    if (!sp) { g_gz.yaw_init = false; return false; }

    int md = (sp->frame > 0) ? ((sp->frame - 1) / 3) : 0;
    static const float GX[5] = { 1.0f, 1.0f, -1.0f, -1.0f, 0.0f };
    static const float GZ[5] = { -1.0f, 1.0f, 1.0f, -1.0f, 1.0f };
    float targ_yaw = atan2f(GX[(md >= 0 && md < 5) ? md : 0], GZ[(md >= 0 && md < 5) ? md : 0]);
    if (!g_gz.yaw_init) { g_gz.cur_yaw = targ_yaw; g_gz.yaw_init = true; }
    else {
        float diff = targ_yaw - g_gz.cur_yaw;
        while (diff > PI_F) diff -= 2.0f * PI_F;
        while (diff < -PI_F) diff += 2.0f * PI_F;
        g_gz.cur_yaw += diff * 0.14f;
    }

    float cyc = fmodf(time_sec, 5.5f);
    bool charging = (cyc >= 2.4f && cyc < 3.8f);
    bool firing = (cyc >= 3.8f && cyc < 5.5f) || (md == 4 && cyc > 1.2f);
    uint32_t k0 = 0, k1 = 0;
    float frac = 0.0f;
    if (firing && g_gz.frame_count >= 10) { k0 = 9; k1 = 9; }
    else if (charging && g_gz.frame_count >= 10) { k0 = 8; k1 = 8; }
    else {
        float wf = fmodf(time_sec * 4.2f, 8.0f);
        k0 = (uint32_t)wf & 7u;
        k1 = (k0 + 1u) & 7u;
        frac = wf - floorf(wf);
    }
    const float *p0 = g_gz.poses + (size_t)k0 * g_gz.vert_count * 6u;
    const float *p1 = g_gz.poses + (size_t)k1 * g_gz.vert_count * 6u;
    const float inv_f = 1.0f - frac;
    for (uint32_t i = 0; i < g_gz.vert_count; ++i) {
        PspModelVert &mv = g_gz.morph_vb[i];
        const float *a = p0 + i * 6u;
        const float *b = p1 + i * 6u;
        mv.u = g_gz.uv[i * 2 + 0];
        mv.v = g_gz.uv[i * 2 + 1];
        float nx = a[3] * inv_f + b[3] * frac;
        float ny = a[4] * inv_f + b[4] * frac;
        float nz = a[5] * inv_f + b[5] * frac;
        float nl = sqrtf(nx * nx + ny * ny + nz * nz);
        if (nl > 1e-4f) { nx /= nl; ny /= nl; nz /= nl; } else { nx = 0; ny = 1; nz = 0; }
        mv.nx = norm_i8(nx);
        mv.ny = norm_i8(ny);
        mv.nz = norm_i8(nz);
        mv.pad = 0;
        mv.x = a[0] * inv_f + b[0] * frac;
        mv.y = a[1] * inv_f + b[1] * frac;
        mv.z = a[2] * inv_f + b[2] * frac;
    }
    return true;
}

// ---------- Sky & Mountain Horizon Backdrop (Pass 0) ----------
static void draw_sky_backdrop(const SkyParams &sky, float cam_yaw, float night) {
    sceGuDisable(GU_DEPTH_TEST);
    sceGuDepthMask(GU_TRUE);
    sceGuDisable(GU_CULL_FACE);
    sceGuDisable(GU_TEXTURE_2D);
    sceGuDisable(GU_LIGHTING);
    sceGuDisable(GU_FOG);
    sceGuDisable(GU_BLEND);

    auto lift = [](float v) {
        // Gentle sRGB-like lift from linear sky params
        float c = clampf(v, 0.0f, 1.0f);
        return sqrtf(c);
    };
    uint32_t c_zen = pack_abgr_f(lift(sky.zenith[0]),  lift(sky.zenith[1]),  lift(sky.zenith[2]),  1.0f);
    uint32_t c_hor = pack_abgr_f(lift(sky.horizon[0]), lift(sky.horizon[1]), lift(sky.horizon[2]), 1.0f);
    uint32_t c_gnd = pack_abgr_f(lift(sky.ground[0]),  lift(sky.ground[1]),  lift(sky.ground[2]),  1.0f);
    // Mid-band blends smoothly from zenith to horizon
    uint32_t c_mid = pack_abgr_f(
        lift(sky.zenith[0] * 0.42f + sky.horizon[0] * 0.58f),
        lift(sky.zenith[1] * 0.42f + sky.horizon[1] * 0.58f),
        lift(sky.zenith[2] * 0.42f + sky.horizon[2] * 0.58f), 1.0f);

    PspSkyVert *sv = (PspSkyVert *)sceGuGetMemory(18 * sizeof(PspSkyVert));
    auto emit_band = [&](int idx, float y0, float y1, uint32_t ct, uint32_t cb) {
        sv[idx + 0] = { ct, 0.0f, y0, 0.0f };
        sv[idx + 1] = { ct, (float)SCR_W, y0, 0.0f };
        sv[idx + 2] = { cb, (float)SCR_W, y1, 0.0f };
        sv[idx + 3] = { ct, 0.0f, y0, 0.0f };
        sv[idx + 4] = { cb, (float)SCR_W, y1, 0.0f };
        sv[idx + 5] = { cb, 0.0f, y1, 0.0f };
    };
    emit_band(0,  0.0f,   76.0f,  c_zen, c_mid);
    emit_band(6,  76.0f,  148.0f, c_mid, c_hor);
    emit_band(12, 148.0f, 272.0f, c_hor, c_gnd);
    sceGuDrawArray(GU_TRIANGLES, GU_COLOR_8888 | GU_VERTEX_32BITF | GU_TRANSFORM_2D, 18, nullptr, sv);

    // 2-layer misty alpine mountain horizon silhouettes scrolling smoothly with cam_yaw
    const int segs = 24;
    for (int layer = 0; layer < 2; ++layer) {
        float mr = (layer == 0) ? (0.48f - night * 0.36f) : (0.34f - night * 0.25f);
        float mg = (layer == 0) ? (0.60f - night * 0.44f) : (0.46f - night * 0.33f);
        float mb = (layer == 0) ? (0.76f - night * 0.50f) : (0.62f - night * 0.39f);
        uint32_t mc_top = pack_abgr_f(mr, mg, mb, 1.0f);
        uint32_t mc_bot = pack_abgr_f(mr * 0.88f, mg * 0.90f, mb * 0.94f, 1.0f);
        float base_y = (layer == 0) ? 148.0f : 160.0f;
        float amp    = (layer == 0) ? 26.0f  : 18.0f;
        float phase  = cam_yaw * ((layer == 0) ? 2.2f : 3.4f) + (float)layer * 1.9f;
        PspSkyVert *mv = (PspSkyVert *)sceGuGetMemory(segs * 6 * sizeof(PspSkyVert));
        for (int i = 0; i < segs; ++i) {
            float x0 = (float)i / (float)segs * (float)SCR_W;
            float x1 = (float)(i + 1) / (float)segs * (float)SCR_W;
            float a0 = (float)i / (float)segs * 6.2831853f * 1.5f + phase;
            float a1 = (float)(i + 1) / (float)segs * 6.2831853f * 1.5f + phase;
            float h0 = (0.45f + 0.35f * sinf(a0 * 1.7f) + 0.20f * fabsf(sinf(a0 * 3.1f + 0.7f))) * amp;
            float h1 = (0.45f + 0.35f * sinf(a1 * 1.7f) + 0.20f * fabsf(sinf(a1 * 3.1f + 0.7f))) * amp;
            float y0 = base_y - h0;
            float y1 = base_y - h1;
            int k = i * 6;
            mv[k + 0] = { mc_top, x0, y0, 0.0f };
            mv[k + 1] = { mc_top, x1, y1, 0.0f };
            mv[k + 2] = { mc_bot, x1, 200.0f, 0.0f };
            mv[k + 3] = { mc_top, x0, y0, 0.0f };
            mv[k + 4] = { mc_bot, x1, 200.0f, 0.0f };
            mv[k + 5] = { mc_bot, x0, 200.0f, 0.0f };
        }
        sceGuDrawArray(GU_TRIANGLES, GU_COLOR_8888 | GU_VERTEX_32BITF | GU_TRANSFORM_2D, segs * 6, nullptr, mv);
    }
}

static void draw_model_inst(uint16_t mid, float px, float py, float pz,
                            float sx, float sy, float sz, float cos_y, float sin_y, uint32_t abgr) {
    const PspModelEntry &me = g_model_entries[mid];
    if (me.idx_count == 0) return;
    ScePspFMatrix4 m{};
    m.x.x =  sx * cos_y; m.x.y = 0.0f; m.x.z = -sx * sin_y; m.x.w = 0.0f;
    m.y.x =  0.0f;       m.y.y = sy;   m.y.z =  0.0f;       m.y.w = 0.0f;
    m.z.x =  sz * sin_y; m.z.y = 0.0f; m.z.z =  sz * cos_y; m.z.w = 0.0f;
    m.w.x =  px;         m.w.y = py;   m.w.z =  pz;         m.w.w = 1.0f;
    sceGumLoadMatrix(&m);
    sceGuColor(abgr);
    sceGumDrawArray(GU_TRIANGLES,
                    GU_TEXTURE_32BITF | GU_NORMAL_8BIT | GU_VERTEX_32BITF | GU_INDEX_16BIT | GU_TRANSFORM_3D,
                    (int)me.idx_count, g_model_ib + me.ib_offset, g_model_vb + me.vb_offset);
}

// ---------- Main Frame Render ----------
static void render_frame() {
    g_frame_no++;

    if (g_app.minimap_dirty) {
        g_app.minimap_dirty = false;
        build_minimap_pixels(*g_app.sim, g_app.ui.overlay, g_minimap_cpu);
        for (int y = 0; y < WORLD_H; ++y) {
            uint32_t *dst = g_vram_minimap + y * 128;
            const uint32_t *src = g_minimap_cpu + y * WORLD_W;
            for (int x = 0; x < WORLD_W; ++x) dst[x] = argb_to_abgr(src[x]);
        }
    }

    float eye[3];
    SkyParams sky{};
    WorldPush wpush{};
    g_app.compute_camera((float)SCR_W / (float)SCR_H, eye, sky, wpush);
    const float night = sky.zenith[3];

    // Tight 16-bit depth range for rock-solid PSP Z-buffer precision
    const float z_near = clampf(g_app.cam_dist * 0.20f, 1.5f, 10.0f);
    const float z_far  = clampf(g_app.cam_dist * 2.8f + 35.0f, 75.0f, 145.0f);

    // Visibility culling + lazy LRU chunk rebuild
    bool is_vis[CHUNK_COUNT]{};
    int vis_list[CHUNK_COUNT], vis_n = 0;
    for (int i = 0; i < CHUNK_COUNT; ++i) {
        if (aabb_in_frustum(wpush.view_proj, g_chunk_bounds_xz[i], -1.0f, 16.0f)) {
            is_vis[i] = true;
            vis_list[vis_n++] = i;
        }
    }
    int rebuilt = 0;
    int budget = (g_frame_no <= 2) ? 40 : 6;
    for (int k = 0; k < vis_n; ++k) {
        int idx = vis_list[k];
        if (!g_chunks[idx].built || g_app.chunk_dirty[idx]) {
            if (rebuilt < budget) {
                rebuild_chunk(idx);
                rebuilt++;
            }
        } else {
            g_chunks[idx].last_used_frame = g_frame_no;
        }
    }
    evict_lru_chunks(is_vis);

    // Dynamic geometry & instances
    DynamicSceneParams dp{};
    dp.time_sec = g_app.ui.time_sec;
    dp.night_factor = night;
    dp.cam_x = eye[0]; dp.cam_y = eye[1]; dp.cam_z = eye[2];
    dp.overlay = g_app.ui.overlay;
    dp.cursor.visible = (g_app.ui.screen == SCR_PLAYING);
    dp.cursor.tile_x = g_app.ui.cursor_x;
    dp.cursor.tile_y = g_app.ui.cursor_y;
    dp.cursor.size = ui_tool_size(g_app.ui.tool_idx);
    dp.cursor.valid = g_app.ui.cursor_valid;
    dp.cursor.pulse = g_app.ui.time_sec;
    dp.particles = &g_app.particles;

    build_dynamic_meshes(*g_app.sim, dp, g_tmp_world, g_tmp_trans, g_models_loaded);
    if (g_models_loaded) build_dynamic_instances(*g_app.sim, dp, g_tmp_inst);
    else g_tmp_inst.clear();

    if (g_tmp_world.size() > MAX_DYN_VERTS) g_tmp_world.resize(MAX_DYN_VERTS);
    if (g_tmp_trans.size() > MAX_DYN_VERTS) g_tmp_trans.resize(MAX_DYN_VERTS);
    convert_world_verts(g_tmp_world, g_dyn_op_psp);
    convert_world_verts(g_tmp_trans, g_dyn_tr_psp);
    const bool gz_active = update_godzilla_psp(*g_app.sim, g_app.ui.time_sec);

    // Build virtual 1280x720 UI and convert to 480x272 GU_TRANSFORM_2D vertices
    build_ui(*g_app.sim, g_app.ui, g_ui_cpu);
    if (g_ui_cpu.verts.size() > MAX_UI_VERTS) g_ui_cpu.verts.resize(MAX_UI_VERTS);
    const float usx = (float)SCR_W / (float)SCREEN_W;
    const float usy = (float)SCR_H / (float)SCREEN_H;
    g_ui_psp.resize(g_ui_cpu.verts.size());
    for (const UiBatch &b : g_ui_cpu.batches) {
        if (b.first_vertex >= g_ui_psp.size()) continue;
        uint32_t end_v = std::min((uint32_t)g_ui_psp.size(), b.first_vertex + b.vertex_count);
        if (b.tex == UITEX_ICONS) {
            for (uint32_t i = b.first_vertex; i + 5 < end_v; i += 6) {
                float u_min = g_ui_cpu.verts[i].u;
                for (uint32_t k = 1; k < 6; ++k) u_min = std::min(u_min, g_ui_cpu.verts[i + k].u);
                int icon_idx = (int)floorf(u_min * (float)ICON_ATLAS_W / (float)ICON_SIZE + 0.01f);
                if (icon_idx < 0) icon_idx = 0; else if (icon_idx >= 20) icon_idx = 19;
                int dx0 = (icon_idx % 10) * (int)ICON_SIZE;
                int dy0 = (icon_idx / 10) * (int)ICON_SIZE;
                for (uint32_t k = 0; k < 6; ++k) {
                    const UiVertex &uv = g_ui_cpu.verts[i + k];
                    float lu = uv.u * (float)ICON_ATLAS_W - (float)(icon_idx * (int)ICON_SIZE);
                    float lv = uv.v * (float)ICON_ATLAS_H;
                    g_ui_psp[i + k] = { (float)dx0 + lu, (float)dy0 + lv, pack_abgr_f(uv.r, uv.g, uv.b, uv.a),
                                        uv.x * usx, uv.y * usy, 0.0f };
                }
            }
        } else {
            float tw = 16.0f, th = 16.0f;
            if (b.tex == UITEX_FONT) { tw = (float)FONT_ATLAS_W; th = (float)FONT_ATLAS_H; }
            else if (b.tex == UITEX_ROUND) { tw = (float)ROUND_TEX_SIZE; th = (float)ROUND_TEX_SIZE; }
            else if (b.tex == UITEX_MINIMAP) { tw = (float)WORLD_W; th = (float)WORLD_H; }
            for (uint32_t i = b.first_vertex; i < end_v; ++i) {
                const UiVertex &uv = g_ui_cpu.verts[i];
                g_ui_psp[i] = { uv.u * tw, uv.v * th, pack_abgr_f(uv.r, uv.g, uv.b, uv.a),
                                uv.x * usx, uv.y * usy, 0.0f };
            }
        }
    }

    // Flush ALL updated CPU buffers to RAM before GE consumes them!
    sceKernelDcacheWritebackAll();

    // Begin Hardware Render Pass
    sceGuStart(GU_DIRECT, g_list);
    sceGuClearDepth(0);
    sceGuClear(GU_DEPTH_BUFFER_BIT);

    // --- Pass 0: 2D Sky + Alpine Mountain Silhouette ---
    draw_sky_backdrop(sky, g_app.cam_yaw, night);

    // --- Pass 1: Opaque World Geometry ---
    sceGuEnable(GU_DEPTH_TEST);
    sceGuDepthMask(GU_FALSE); // GU_FALSE ENABLES depth writes on PSP!
    sceGuEnable(GU_CULL_FACE);
    sceGuFrontFace(GU_CCW);
    sceGuEnable(GU_TEXTURE_2D);
    sceGuDisable(GU_BLEND);
    sceGuEnable(GU_LIGHTING);
    sceGuEnable(GU_FOG);

    // Atmosphere fog matching day/sunset/night
    float fog_r = sqrtf(clampf(wpush.fog_color[0], 0.0f, 1.0f));
    float fog_g = sqrtf(clampf(wpush.fog_color[1], 0.0f, 1.0f));
    float fog_b = sqrtf(clampf(wpush.fog_color[2], 0.0f, 1.0f));
    sceGuFog(wpush.fog_color[3], z_far * 0.94f, pack_abgr_f(fog_r, fog_g, fog_b, 1.0f));

    // 3-Point Hardware Lighting (Sun + Sky Fill + Ground Bounce)
    sceGuEnable(GU_LIGHT0);
    sceGuEnable(GU_LIGHT1);
    sceGuEnable(GU_LIGHT2);
    ScePspFVector3 sun_dir = { wpush.sun_dir_night[0], wpush.sun_dir_night[1], wpush.sun_dir_night[2] };
    ScePspFVector3 sky_dir = { 0.0f, 1.0f, 0.0f };
    ScePspFVector3 gnd_dir = { 0.0f, -1.0f, 0.0f };
    sceGuLight(0, GU_DIRECTIONAL, GU_DIFFUSE, &sun_dir);
    sceGuLight(1, GU_DIRECTIONAL, GU_DIFFUSE, &sky_dir);
    sceGuLight(2, GU_DIRECTIONAL, GU_DIFFUSE, &gnd_dir);
    sceGuLightColor(0, GU_DIFFUSE, pack_abgr_f(
        clampf(wpush.sun_color_fog[0] * 0.62f, 0.0f, 1.0f),
        clampf(wpush.sun_color_fog[1] * 0.62f, 0.0f, 1.0f),
        clampf(wpush.sun_color_fog[2] * 0.62f, 0.0f, 1.0f), 1.0f));
    sceGuLightColor(1, GU_DIFFUSE, pack_abgr_f(
        clampf(wpush.amb_sky[0] * 0.95f, 0.0f, 1.0f),
        clampf(wpush.amb_sky[1] * 0.95f, 0.0f, 1.0f),
        clampf(wpush.amb_sky[2] * 0.95f, 0.0f, 1.0f), 1.0f));
    sceGuLightColor(2, GU_DIFFUSE, pack_abgr_f(
        clampf(wpush.amb_ground[0] * 0.85f, 0.0f, 1.0f),
        clampf(wpush.amb_ground[1] * 0.85f, 0.0f, 1.0f),
        clampf(wpush.amb_ground[2] * 0.85f, 0.0f, 1.0f), 1.0f));
    float amb_boost = (night > 0.45f) ? 0.34f : 0.48f;
    sceGuAmbient(pack_abgr_f(
        clampf(wpush.amb_sky[0] * 0.65f + amb_boost, 0.0f, 1.0f),
        clampf(wpush.amb_sky[1] * 0.65f + amb_boost, 0.0f, 1.0f),
        clampf(wpush.amb_sky[2] * 0.65f + amb_boost * 1.05f, 0.0f, 1.0f), 1.0f));
    sceGuColorMaterial(GU_AMBIENT | GU_DIFFUSE);
    sceGuColor(0xFFFFFFFFu);

    // Camera matrices (exact match to App::compute_camera!)
    sceGumMatrixMode(GU_PROJECTION);
    sceGumLoadIdentity();
    sceGumPerspective(0.84f * (180.0f / PI_F), (float)SCR_W / (float)SCR_H, z_near, z_far);

    sceGumMatrixMode(GU_VIEW);
    sceGumLoadIdentity();
    ScePspFVector3 veye = { eye[0], eye[1], eye[2] };
    ScePspFVector3 vctr = { g_app.cam_tx, 0.2f, g_app.cam_tz };
    ScePspFVector3 vup  = { 0.0f, 1.0f, 0.0f };
    sceGumLookAt(&veye, &vctr, &vup);

    sceGumMatrixMode(GU_MODEL);
    sceGumLoadIdentity();

    // Draw terrain, roads, water, bridges & opaque dynamic meshes
    bind_swizzled_mips(psp_world_alb_start, GU_PSM_4444, 512, 512, 4);
    for (int k = 0; k < vis_n; ++k) {
        const PspChunk &ch = g_chunks[vis_list[k]];
        if (!ch.built || ch.verts.empty()) continue;
        sceGumDrawArray(GU_TRIANGLES,
                        GU_TEXTURE_32BITF | GU_COLOR_8888 | GU_NORMAL_8BIT | GU_VERTEX_32BITF | GU_TRANSFORM_3D,
                        (int)ch.verts.size(), nullptr, ch.verts.data());
    }
    if (!g_dyn_op_psp.empty()) {
        sceGumDrawArray(GU_TRIANGLES,
                        GU_TEXTURE_32BITF | GU_COLOR_8888 | GU_NORMAL_8BIT | GU_VERTEX_32BITF | GU_TRANSFORM_3D,
                        (int)g_dyn_op_psp.size(), nullptr, g_dyn_op_psp.data());
    }

    // --- Pass 2: Real 3D Models (Buildings, Props, Traffic, Trees, Godzilla) ---
    if (g_models_loaded) {
        const bool use_night_arch = (night > 0.45f);
        // 2A. Buildings (0..23, 44..47)
        if (use_night_arch) {
            bind_swizzled_mips(psp_arch_night_alb_start, GU_PSM_5650, 256, 256, 3);
            sceGuAmbient(0xFFE8E2D8u); // let baked warm glowing night windows shine clearly!
        } else {
            bind_swizzled_mips(psp_arch_alb_start, GU_PSM_5650, 512, 512, 4);
        }
        for (int k = 0; k < vis_n; ++k) {
            const PspChunk &ch = g_chunks[vis_list[k]];
            if (!ch.built) continue;
            for (const PspInst &pi : ch.insts) {
                if (pi.model_id >= 24 && pi.model_id < 44) continue;
                float dx = pi.px - g_app.cam_tx, dz = pi.pz - g_app.cam_tz;
                float d2 = dx * dx + dz * dz;
                float max_d2 = (pi.model_id >= MDL_HOUSE_RED && pi.model_id <= MDL_HOUSE_MODERN) ? (38.0f * 38.0f) : (58.0f * 58.0f);
                if (d2 > max_d2) continue;
                draw_model_inst(pi.model_id, pi.px, pi.py, pi.pz, pi.sx, pi.sy, pi.sz, pi.cos_y, pi.sin_y, pi.abgr);
            }
        }
        if (use_night_arch) {
            sceGuAmbient(pack_abgr_f(
                clampf(wpush.amb_sky[0] * 0.65f + amb_boost, 0.0f, 1.0f),
                clampf(wpush.amb_sky[1] * 0.65f + amb_boost, 0.0f, 1.0f),
                clampf(wpush.amb_sky[2] * 0.65f + amb_boost * 1.05f, 0.0f, 1.0f), 1.0f));
        }

        // 2B. Props (24..43: vehicles, aircraft, ship, train, trees, street furniture)
        bind_swizzled_mips(psp_prop_alb_start, GU_PSM_5650, 512, 512, 4);
        for (int k = 0; k < vis_n; ++k) {
            const PspChunk &ch = g_chunks[vis_list[k]];
            if (!ch.built) continue;
            for (const PspInst &pi : ch.insts) {
                if (pi.model_id < 24 || pi.model_id >= 44) continue;
                float dx = pi.px - g_app.cam_tx, dz = pi.pz - g_app.cam_tz;
                float max_d = 28.0f;
                if (pi.model_id == MDL_STREET_LIGHT || pi.model_id == MDL_TRAFFIC_LIGHT) max_d = 14.0f;
                else if (pi.model_id >= MDL_TREE_OAK && pi.model_id <= MDL_TREE_MAPLE) max_d = 34.0f;
                if (dx * dx + dz * dz > max_d * max_d) continue;
                draw_model_inst(pi.model_id, pi.px, pi.py, pi.pz, pi.sx, pi.sy, pi.sz, pi.cos_y, pi.sin_y, pi.abgr);
            }
        }
        // Dynamic living traffic + sprites
        for (const ChunkInstance &ci : g_tmp_inst) {
            if (ci.model_id >= MDL_COUNT) continue;
            float dx = ci.px - g_app.cam_tx, dz = ci.pz - g_app.cam_tz;
            if (dx * dx + dz * dz > 28.0f * 28.0f && ci.model_id != MDL_AIRPLANE && ci.model_id != MDL_HELICOPTER && ci.model_id != MDL_SHIP) continue;
            float cs = g_model_entries[ci.model_id].canon_scale;
            if (cs < 0.01f) cs = 1.0f;
            draw_model_inst(ci.model_id, ci.px, ci.py, ci.pz, ci.sx / cs, ci.sy / cs, ci.sz / cs,
                            cosf(ci.yaw), sinf(ci.yaw), pack_abgr_f(ci.tr, ci.tg, ci.tb, 1.0f));
        }

        // 2C. Animated 3D Godzilla!
        if (gz_active) {
            const SimSprite *gz = nullptr;
            for (const SimSprite *s = g_app.sim->spriteList; s != nullptr; s = s->next) {
                if (s->type == SPRITE_MONSTER && s->frame > 0) { gz = s; break; }
            }
            if (gz) {
                bind_swizzled_mips(psp_godzilla_alb_start, GU_PSM_5650, 256, 256, 3);
                float gx = (float)(gz->x + gz->xHot) / 16.0f;
                float gz_p = (float)(gz->y + gz->yHot) / 16.0f;
                float c = cosf(g_gz.cur_yaw), s = sinf(g_gz.cur_yaw);
                ScePspFMatrix4 m{};
                m.x.x = c;    m.x.y = 0.0f; m.x.z = -s;   m.x.w = 0.0f;
                m.y.x = 0.0f; m.y.y = 1.0f; m.y.z = 0.0f; m.y.w = 0.0f;
                m.z.x = s;    m.z.y = 0.0f; m.z.z = c;    m.z.w = 0.0f;
                m.w.x = gx;   m.w.y = 0.0f; m.w.z = gz_p; m.w.w = 1.0f;
                sceGumLoadMatrix(&m);
                sceGuColor(0xFFFFFFFFu);
                sceGumDrawArray(GU_TRIANGLES,
                                GU_TEXTURE_32BITF | GU_NORMAL_8BIT | GU_VERTEX_32BITF | GU_INDEX_16BIT | GU_TRANSFORM_3D,
                                (int)g_gz.idx_count, g_gz.idxs, g_gz.morph_vb.data());
            }
        }
    }

    // --- Pass 3: Translucent Overlays, Particles, Smoke, Fire, Tornado, Atomic Breath ---
    if (!g_dyn_tr_psp.empty()) {
        sceGumLoadIdentity();
        sceGuDisable(GU_LIGHTING);
        sceGuDisable(GU_CULL_FACE);
        sceGuEnable(GU_BLEND);
        sceGuDepthMask(GU_TRUE); // disable depth writes
        bind_swizzled_mips(psp_world_alb_start, GU_PSM_4444, 512, 512, 4);
        sceGumDrawArray(GU_TRIANGLES,
                        GU_TEXTURE_32BITF | GU_COLOR_8888 | GU_NORMAL_8BIT | GU_VERTEX_32BITF | GU_TRANSFORM_3D,
                        (int)g_dyn_tr_psp.size(), nullptr, g_dyn_tr_psp.data());
    }

    // --- Pass 4: Crisp 480x272 2D UI ---
    sceGuDisable(GU_DEPTH_TEST);
    sceGuDisable(GU_LIGHTING);
    sceGuDisable(GU_FOG);
    sceGuDisable(GU_CULL_FACE);
    sceGuEnable(GU_BLEND);
    sceGuEnable(GU_TEXTURE_2D);
    sceGuColor(0xFFFFFFFFu);
    sceGuTexFunc(GU_TFX_MODULATE, GU_TCC_RGBA);
    sceGuTexWrap(GU_CLAMP, GU_CLAMP);
    sceGuTexScale(1.0f, 1.0f);
    sceGuTexOffset(0.0f, 0.0f);

    for (const UiBatch &b : g_ui_cpu.batches) {
        if (b.vertex_count == 0 || b.first_vertex >= g_ui_psp.size()) continue;
        int cnt = (int)std::min(b.vertex_count, (uint32_t)g_ui_psp.size() - b.first_vertex);
        switch (b.tex) {
        case UITEX_FONT:
            sceGuClutMode(GU_PSM_8888, 0, 0xFF, 0);
            sceGuClutLoad(32, g_font_clut);
            sceGuTexMode(GU_PSM_T8, 0, 0, GU_TRUE);
            sceGuTexImage(0, 512, 512, 512, g_vram_font);
            sceGuTexFilter(GU_LINEAR, GU_LINEAR);
            break;
        case UITEX_ICONS:
            sceGuTexMode(GU_PSM_4444, 0, 0, GU_TRUE);
            sceGuTexImage(0, 512, 128, 512, g_vram_icons);
            sceGuTexFilter(GU_LINEAR, GU_LINEAR);
            break;
        case UITEX_ROUND:
            sceGuTexMode(GU_PSM_4444, 0, 0, GU_TRUE);
            sceGuTexImage(0, ROUND_TEX_SIZE, ROUND_TEX_SIZE, ROUND_TEX_SIZE, g_vram_round);
            sceGuTexFilter(GU_LINEAR, GU_LINEAR);
            break;
        case UITEX_MINIMAP:
            sceGuTexMode(GU_PSM_8888, 0, 0, GU_FALSE);
            sceGuTexImage(0, 128, 128, 128, g_vram_minimap);
            sceGuTexFilter(GU_NEAREST, GU_NEAREST);
            break;
        default:
            sceGuTexMode(GU_PSM_8888, 0, 0, GU_FALSE);
            sceGuTexImage(0, 16, 16, 16, g_vram_white);
            sceGuTexFilter(GU_NEAREST, GU_NEAREST);
            break;
        }
        sceGuDrawArray(GU_TRIANGLES,
                       GU_TEXTURE_32BITF | GU_COLOR_8888 | GU_VERTEX_32BITF | GU_TRANSFORM_2D,
                       cnt, nullptr, g_ui_psp.data() + b.first_vertex);
    }

    sceGuFinish();
    sceGuSync(0, 0);
    sceDisplayWaitVblankStart();
    sceGuSwapBuffers();
}

// ---------- PSP Controls ----------
static uint32_t g_prev_btn = 0;
static bool g_sel_held = false;
static bool g_sel_combo = false;

static float norm_analog(unsigned char raw) {
    int v = (int)raw - 128;
    const int dz = 26;
    if (v > -dz && v < dz) return 0.0f;
    float s = (float)(v > 0 ? v - dz : v + dz) / (127.0f - (float)dz);
    s = clampf(s, -1.0f, 1.0f);
    return s * fabsf(s) * 0.55f + s * 0.45f;
}

static GameInput gather_psp_input() {
    SceCtrlData pad{};
    sceCtrlPeekBufferPositive(&pad, 1);
    uint32_t cur = pad.Buttons;
    uint32_t press = cur & ~g_prev_btn;
    uint32_t rel   = g_prev_btn & ~cur;
    g_prev_btn = cur;

    GameInput in{};
    bool playing = (g_app.ui.screen == SCR_PLAYING && !g_app.ui.drawer_open);
    bool sel = (cur & PSP_CTRL_SELECT) != 0;
    float ax = norm_analog(pad.Lx);
    float ay = -norm_analog(pad.Ly); // PSP Ly=0 is UP

    if (playing && sel) {
        g_sel_held = true;
        if (fabsf(ax) > 0.01f || fabsf(ay) > 0.01f) { in.rx += ax * 1.35f; in.ry += ay * 1.20f; g_sel_combo = true; }
        if (cur & PSP_CTRL_LEFT)     { in.rx -= 1.30f; g_sel_combo = true; }
        if (cur & PSP_CTRL_RIGHT)    { in.rx += 1.30f; g_sel_combo = true; }
        if (cur & PSP_CTRL_UP)       { in.ry += 1.15f; g_sel_combo = true; }
        if (cur & PSP_CTRL_DOWN)     { in.ry -= 1.15f; g_sel_combo = true; }
        if (cur & PSP_CTRL_LTRIGGER) { in.lt = 0.90f; g_sel_combo = true; }
        if (cur & PSP_CTRL_RTRIGGER) { in.rt = 0.90f; g_sel_combo = true; }
        if (press & PSP_CTRL_SQUARE)   { in.pressed |= BTN_LS; g_sel_combo = true; }
        if (press & PSP_CTRL_TRIANGLE) { in.pressed |= BTN_RS; g_sel_combo = true; }
        if (press & PSP_CTRL_CIRCLE)   { in.pressed |= BTN_BACK; g_sel_combo = true; }
    } else if (playing && g_app.ui.psp_cam_mode) {
        // Persistent Camera Mode (toggled with SELECT tap): Analog/D-Pad orbit, L/R zoom!
        if (fabsf(ax) > 0.01f || fabsf(ay) > 0.01f) { in.rx += ax * 1.35f; in.ry += ay * 1.20f; }
        if (cur & PSP_CTRL_LEFT)     in.rx -= 1.30f;
        if (cur & PSP_CTRL_RIGHT)    in.rx += 1.30f;
        if (cur & PSP_CTRL_UP)       in.ry += 1.15f;
        if (cur & PSP_CTRL_DOWN)     in.ry -= 1.15f;
        if (cur & PSP_CTRL_LTRIGGER) in.lt = 0.90f;
        if (cur & PSP_CTRL_RTRIGGER) in.rt = 0.90f;
        if (press & PSP_CTRL_SQUARE)   in.pressed |= BTN_X;
        if (press & PSP_CTRL_TRIANGLE) in.pressed |= BTN_Y;
    } else {
        in.lx = ax;
        in.ly = ay;
        if (cur & PSP_CTRL_UP)       in.held |= BTN_UP;
        if (cur & PSP_CTRL_DOWN)     in.held |= BTN_DOWN;
        if (cur & PSP_CTRL_LEFT)     in.held |= BTN_LEFT;
        if (cur & PSP_CTRL_RIGHT)    in.held |= BTN_RIGHT;
        if (press & PSP_CTRL_UP)     in.pressed |= BTN_UP;
        if (press & PSP_CTRL_DOWN)   in.pressed |= BTN_DOWN;
        if (press & PSP_CTRL_LEFT)   in.pressed |= BTN_LEFT;
        if (press & PSP_CTRL_RIGHT)  in.pressed |= BTN_RIGHT;
        if (press & PSP_CTRL_LTRIGGER) in.pressed |= BTN_LB;
        if (press & PSP_CTRL_RTRIGGER) in.pressed |= BTN_RB;
        if (press & PSP_CTRL_SQUARE)   in.pressed |= BTN_X;
        if (press & PSP_CTRL_TRIANGLE) in.pressed |= BTN_Y;
    }

    if (cur & PSP_CTRL_CROSS)  in.held |= BTN_A;
    if (!(playing && sel)) {
        if (cur & PSP_CTRL_CIRCLE) in.held |= BTN_B;
        if (press & PSP_CTRL_CIRCLE) in.pressed |= BTN_B;
    }
    if (press & PSP_CTRL_CROSS)  in.pressed |= BTN_A;
    if (press & PSP_CTRL_START)  in.pressed |= BTN_START;

    // Standalone SELECT tap toggles persistent 3D Camera Mode (with HUD badge)
    if (playing && (rel & PSP_CTRL_SELECT)) {
        if (g_sel_held && !g_sel_combo) g_app.ui.psp_cam_mode = !g_app.ui.psp_cam_mode;
        g_sel_held = false;
        g_sel_combo = false;
    } else if (!sel) {
        g_sel_held = false;
        g_sel_combo = false;
    }
    if (!playing && g_app.ui.screen != SCR_PLAYING) {
        g_app.ui.psp_cam_mode = false;
    }
    return in;
}

} // namespace

int main(int argc, char **argv) {
    scePowerSetClockFrequency(333, 333, 166);
    setup_exit_callback();

    sceCtrlSetSamplingCycle(0);
    sceCtrlSetSamplingMode(PSP_CTRL_MODE_ANALOG);

    for (int cy = 0; cy < CHUNKS_Y; ++cy) {
        for (int cx = 0; cx < CHUNKS_X; ++cx) {
            int i = cy * CHUNKS_X + cx;
            g_chunk_bounds_xz[i][0] = (float)(cx * CHUNK_W);
            g_chunk_bounds_xz[i][1] = (float)(cy * CHUNK_H);
            g_chunk_bounds_xz[i][2] = (float)((cx + 1) * CHUNK_W);
            g_chunk_bounds_xz[i][3] = (float)((cy + 1) * CHUNK_H);
        }
    }

    std::string save_path = "saves";
    if (argc > 0 && argv && argv[0] && strncmp(argv[0], "disc0:", 6) == 0) {
        sceIoMkdir("ms0:/PSP", 0777);
        sceIoMkdir("ms0:/PSP/SAVEDATA", 0777);
        sceIoMkdir("ms0:/PSP/SAVEDATA/MICROPOLIS360", 0777);
        SceUID d = sceIoDopen("ms0:/PSP/SAVEDATA/MICROPOLIS360");
        if (d >= 0) {
            sceIoDclose(d);
            save_path = "ms0:/PSP/SAVEDATA/MICROPOLIS360";
        } else {
            sceIoMkdir("ef0:/PSP", 0777);
            sceIoMkdir("ef0:/PSP/SAVEDATA", 0777);
            sceIoMkdir("ef0:/PSP/SAVEDATA/MICROPOLIS360", 0777);
            save_path = "ef0:/PSP/SAVEDATA/MICROPOLIS360";
        }
    } else {
        sceIoMkdir("saves", 0777);
    }
    int sys_lang = PSP_SYSTEMPARAM_LANGUAGE_ENGLISH;
    sceUtilityGetSystemParamInt(PSP_SYSTEMPARAM_ID_INT_LANGUAGE, &sys_lang);
    Language lang = (sys_lang == PSP_SYSTEMPARAM_LANGUAGE_ITALIAN) ? LANG_IT : LANG_EN;

    init_models();
    init_godzilla();
    init_gu();
    sceKernelDcacheWritebackAll();

    audio_init();
    g_app.init(lang, save_path);

    uint64_t last_tick = sceKernelGetSystemTimeWide();
    while (g_psp_running && !g_app.quit_requested) {
        uint64_t now_tick = sceKernelGetSystemTimeWide();
        float dt = (float)(now_tick - last_tick) * 1.0e-6f;
        last_tick = now_tick;
        if (dt > 0.05f) dt = 0.05f;
        if (dt < 0.001f) dt = 0.001f;

        audio_set_paused(g_app.ui.screen == SCR_PAUSE);
        GameInput in = gather_psp_input();
        g_app.update(in, dt);
        render_frame();
    }

    audio_shutdown();
    g_app.shutdown();
    sceGuTerm();
    sceKernelExitGame();
    return 0;
}
