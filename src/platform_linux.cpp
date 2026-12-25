// Micropolis Linux - Native Linux x64 Portable SDL2 + OpenGL Host
// Self-contained single binary: embeds full 2048x2048 textures, all 48 3D models,
// animated 3D giant monster, 1024x256 Selawik SIL OFL 1.1 font, 24 cities, 8 scenarios,
// 35 SFX + ambient synth (48 kHz SDL2 audio), Keyboard/Mouse/Gamepad, portable ./saves/.

#include <SDL2/SDL.h>
#include <SDL2/SDL_opengl.h>

#include <algorithm>
#include <cmath>
#include <cstdint>
#include <cstdio>
#include <cstdlib>
#include <cstring>
#include <string>
#include <vector>
#include <unistd.h>
#include <libgen.h>
#include <sys/stat.h>

#include "app.h"
#include "audio.h"
#include "generated/assets_font.h"
#include "mesh_builder.h"
#include "micropolis.h"
#include "model_library.h"
#include "textures.h"
#include "ui.h"

extern "C" {
    extern const uint8_t lnx_world_alb_start[],     lnx_world_alb_end[];
    extern const uint8_t lnx_arch_alb_start[],      lnx_arch_alb_end[];
    extern const uint8_t lnx_models_alb_start[],    lnx_models_alb_end[];
    extern const uint8_t lnx_godzilla_alb_start[],  lnx_godzilla_alb_end[];
    extern const uint8_t lnx_models_mesh_start[],   lnx_models_mesh_end[];
    extern const uint8_t lnx_godzilla_anim_start[], lnx_godzilla_anim_end[];
}

namespace {

static constexpr uint32_t DEFAULT_W = 1280;
static constexpr uint32_t DEFAULT_H = 720;
static constexpr float PI_F = 3.14159265f;
static constexpr uint32_t WORLD_TEX_SIZE = 2048;
static constexpr uint32_t ARCH_TEX_SIZE  = 2048;
static constexpr uint32_t PROP_TEX_SIZE  = 2048;
static constexpr uint32_t GZ_TEX_SIZE    = 512;

static inline uint16_t be16(const uint8_t *p) { return (uint16_t)(((uint16_t)p[0] << 8) | p[1]); }
static inline uint32_t be32(const uint8_t *p) {
    return ((uint32_t)p[0] << 24) | ((uint32_t)p[1] << 16) | ((uint32_t)p[2] << 8) | p[3];
}
static inline float bef32(const uint8_t *p) {
    uint32_t u = be32(p);
    float f = 0.0f;
    memcpy(&f, &u, 4);
    return f;
}
static inline float clamp01(float v) { return v < 0.0f ? 0.0f : (v > 1.0f ? 1.0f : v); }

// ---------- Pure C++ DXT1 / DXT5 Decoder (ENDIAN_8IN16 -> RGBA8) ----------
static void rgb565_to_888(uint16_t c, uint8_t out[3]) {
    uint32_t r = (c >> 11) & 31u;
    uint32_t g = (c >> 5) & 63u;
    uint32_t b = c & 31u;
    out[0] = (uint8_t)((r << 3) | (r >> 2));
    out[1] = (uint8_t)((g << 2) | (g >> 4));
    out[2] = (uint8_t)((b << 3) | (b >> 2));
}

static void decode_dxt_color_block(const uint8_t *blk, uint8_t rgba[16][4], bool is_dxt1) {
    uint16_t c0 = (uint16_t)(blk[0] | (blk[1] << 8));
    uint16_t c1 = (uint16_t)(blk[2] | (blk[3] << 8));
    uint8_t col[4][4];
    rgb565_to_888(c0, col[0]); col[0][3] = 255;
    rgb565_to_888(c1, col[1]); col[1][3] = 255;
    if (!is_dxt1 || c0 > c1) {
        for (int k = 0; k < 3; ++k) {
            col[2][k] = (uint8_t)((2 * col[0][k] + col[1][k]) / 3);
            col[3][k] = (uint8_t)((col[0][k] + 2 * col[1][k]) / 3);
        }
        col[2][3] = 255; col[3][3] = 255;
    } else {
        for (int k = 0; k < 3; ++k) {
            col[2][k] = (uint8_t)((col[0][k] + col[1][k]) / 2);
            col[3][k] = 0;
        }
        col[2][3] = 255; col[3][3] = 0;
    }
    uint32_t idx = (uint32_t)blk[4] | ((uint32_t)blk[5] << 8) | ((uint32_t)blk[6] << 16) | ((uint32_t)blk[7] << 24);
    for (int i = 0; i < 16; ++i) {
        uint32_t sel = (idx >> (i * 2)) & 3u;
        rgba[i][0] = col[sel][0];
        rgba[i][1] = col[sel][1];
        rgba[i][2] = col[sel][2];
        if (is_dxt1) rgba[i][3] = col[sel][3];
    }
}

static void decode_dxt5_alpha_block(const uint8_t *blk, uint8_t rgba[16][4]) {
    uint8_t a0 = blk[0], a1 = blk[1];
    uint8_t a[8];
    a[0] = a0; a[1] = a1;
    if (a0 > a1) {
        for (int i = 1; i <= 6; ++i) a[i + 1] = (uint8_t)(((7 - i) * a0 + i * a1) / 7);
    } else {
        for (int i = 1; i <= 4; ++i) a[i + 1] = (uint8_t)(((5 - i) * a0 + i * a1) / 5);
        a[6] = 0; a[7] = 255;
    }
    uint64_t bits = 0;
    for (int i = 0; i < 6; ++i) bits |= ((uint64_t)blk[2 + i]) << (i * 8);
    for (int i = 0; i < 16; ++i) rgba[i][3] = a[(bits >> (i * 3)) & 7u];
}

static std::vector<uint8_t> decode_x360_dxt_to_rgba(const uint8_t *raw, size_t raw_sz, uint32_t size, bool is_dxt5) {
    const uint32_t bpb = is_dxt5 ? 16u : 8u;
    const uint32_t bx_cnt = (size + 3u) >> 2u;
    const size_t level0_sz = (size_t)bx_cnt * bx_cnt * bpb;
    std::vector<uint8_t> swapped(std::min(raw_sz, level0_sz));
    const size_t n16 = swapped.size() / 2u;
    for (size_t i = 0; i < n16; ++i) {
        swapped[i * 2 + 0] = raw[i * 2 + 1];
        swapped[i * 2 + 1] = raw[i * 2 + 0];
    }

    std::vector<uint8_t> out((size_t)size * size * 4u, 255);
    uint8_t blk_rgba[16][4];
    for (uint32_t by = 0; by < bx_cnt; ++by) {
        for (uint32_t bx = 0; bx < bx_cnt; ++bx) {
            const uint8_t *bp = swapped.data() + ((size_t)by * bx_cnt + bx) * bpb;
            if (is_dxt5) {
                decode_dxt5_alpha_block(bp, blk_rgba);
                decode_dxt_color_block(bp + 8, blk_rgba, false);
            } else {
                decode_dxt_color_block(bp, blk_rgba, true);
            }
            for (uint32_t py = 0; py < 4; ++py) {
                uint32_t y = by * 4u + py;
                if (y >= size) continue;
                for (uint32_t px = 0; px < 4; ++px) {
                    uint32_t x = bx * 4u + px;
                    if (x >= size) continue;
                    uint8_t *dst = out.data() + ((size_t)y * size + x) * 4u;
                    memcpy(dst, blk_rgba[py * 4u + px], 4);
                }
            }
        }
    }
    return out;
}

static GLuint upload_rgba_mipmapped(uint32_t size, const std::vector<uint8_t> &rgba, bool force_opaque) {
    GLuint tex = 0;
    glGenTextures(1, &tex);
    glBindTexture(GL_TEXTURE_2D, tex);
    glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_WRAP_S, GL_CLAMP_TO_EDGE);
    glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_WRAP_T, GL_CLAMP_TO_EDGE);
    glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_MIN_FILTER, GL_LINEAR_MIPMAP_LINEAR);
    glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_MAG_FILTER, GL_LINEAR);

    uint32_t w = size, h = size;
    std::vector<uint8_t> cur = rgba;
    if (force_opaque) {
        for (size_t i = 3; i < cur.size(); i += 4) cur[i] = 255;
    }
    int level = 0;
    while (true) {
        glTexImage2D(GL_TEXTURE_2D, level, GL_RGBA8, (GLsizei)w, (GLsizei)h, 0, GL_RGBA, GL_UNSIGNED_BYTE, cur.data());
        if (w == 1 && h == 1) break;
        uint32_t nw = std::max(1u, w >> 1), nh = std::max(1u, h >> 1);
        std::vector<uint8_t> nxt((size_t)nw * nh * 4u);
        for (uint32_t y = 0; y < nh; ++y) {
            for (uint32_t x = 0; x < nw; ++x) {
                uint32_t r = 0, g = 0, b = 0, a = 0;
                for (uint32_t dy = 0; dy < 2; ++dy) {
                    for (uint32_t dx = 0; dx < 2; ++dx) {
                        uint32_t sx = std::min(w - 1, x * 2 + dx);
                        uint32_t sy = std::min(h - 1, y * 2 + dy);
                        const uint8_t *sp = cur.data() + ((size_t)sy * w + sx) * 4u;
                        r += sp[0]; g += sp[1]; b += sp[2]; a += sp[3];
                    }
                }
                uint8_t *dp = nxt.data() + ((size_t)y * nw + x) * 4u;
                dp[0] = (uint8_t)(r >> 2); dp[1] = (uint8_t)(g >> 2);
                dp[2] = (uint8_t)(b >> 2); dp[3] = (uint8_t)(a >> 2);
            }
        }
        cur.swap(nxt);
        w = nw; h = nh;
        ++level;
    }
    return tex;
}

static GLuint upload_rgba_simple(uint32_t w, uint32_t h, const void *rgba, bool nearest) {
    GLuint tex = 0;
    glGenTextures(1, &tex);
    glBindTexture(GL_TEXTURE_2D, tex);
    glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_WRAP_S, GL_CLAMP_TO_EDGE);
    glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_WRAP_T, GL_CLAMP_TO_EDGE);
    glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_MIN_FILTER, nearest ? GL_NEAREST : GL_LINEAR);
    glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_MAG_FILTER, nearest ? GL_NEAREST : GL_LINEAR);
    glTexImage2D(GL_TEXTURE_2D, 0, GL_RGBA8, (GLsizei)w, (GLsizei)h, 0, GL_RGBA, GL_UNSIGNED_BYTE, rgba);
    return tex;
}

// ---------- GPU Resources ----------
struct LinuxModelMeta {
    uint32_t vb_offset_bytes = 0;
    uint32_t vert_count = 0;
    uint32_t idx_offset = 0;
    uint32_t idx_count = 0;
};

struct LinuxChunk {
    bool built = false;
    std::vector<WorldVertex> verts;
    std::vector<ChunkInstance> insts;
};

struct LinuxMonster {
    bool loaded = false;
    uint32_t frame_count = 0, vert_count = 0, idx_count = 0;
    std::vector<float> uvao;
    std::vector<float> poses;
    std::vector<uint16_t> indices;
    std::vector<ModelVertex> morph;
    bool active = false;
    float px = 0, pz = 0, yaw = 0, anim_t = 0, scale = 2.15f;
    GLuint tex = 0;
};

struct LinuxState {
    SDL_Window *win = nullptr;
    SDL_GLContext gl = nullptr;
    SDL_AudioDeviceID audio_dev = 0;
    SDL_GameController *pad = nullptr;
    int width = (int)DEFAULT_W;
    int height = (int)DEFAULT_H;
    bool fullscreen = false;
    bool running = true;

    GLuint tex_world = 0;
    GLuint tex_arch_day = 0;
    GLuint tex_arch_night = 0;
    GLuint tex_prop = 0;
    GLuint tex_font = 0;
    GLuint tex_icons = 0;
    GLuint tex_round = 0;
    GLuint tex_white = 0;
    GLuint tex_minimap = 0;

    bool models_loaded = false;
    std::vector<ModelVertex> model_vb;
    std::vector<uint16_t> model_ib;
    LinuxModelMeta model_meta[MDL_COUNT]{};
    LinuxMonster gz;

    LinuxChunk chunks[CHUNK_COUNT]{};
    std::vector<WorldVertex> dyn_op, dyn_tr;
    std::vector<ChunkInstance> dyn_insts;
    UiDrawList ui_cpu;
    uint32_t minimap_cpu[WORLD_W * WORLD_H]{};
};

static LinuxState g_lx;
static App g_app;

// Audio callback (48 kHz stereo float mixing down 6ch planar audio_mix_frame)
static void sdl_audio_cb(void *, Uint8 *stream, int len) {
    float *dst = (float *)stream;
    int frames = len / (2 * (int)sizeof(float));
    static float mix6[6 * 256];
    static int pos = 256;
    for (int i = 0; i < frames; ++i) {
        if (pos >= 256) {
            audio_mix_frame(mix6);
            pos = 0;
        }
        float L = mix6[0 * 256 + pos] + 0.707f * mix6[2 * 256 + pos] + 0.5f * mix6[4 * 256 + pos];
        float R = mix6[1 * 256 + pos] + 0.707f * mix6[2 * 256 + pos] + 0.5f * mix6[5 * 256 + pos];
        dst[i * 2 + 0] = std::max(-1.0f, std::min(1.0f, L));
        dst[i * 2 + 1] = std::max(-1.0f, std::min(1.0f, R));
        ++pos;
    }
}

static bool load_models_linux() {
    const uint8_t *raw = lnx_models_mesh_start;
    size_t sz = (size_t)(lnx_models_mesh_end - lnx_models_mesh_start);
    if (sz < 16 || memcmp(raw, "M360", 4) != 0) return false;
    uint32_t ver = be32(raw + 4);
    uint32_t cnt = be32(raw + 8);
    uint32_t vb_tot = be32(raw + 12);
    if (ver != 1 || cnt != (uint32_t)MDL_COUNT) return false;
    const uint32_t entries_off = 16u;
    const uint32_t vb_off = entries_off + cnt * 32u;
    const uint32_t ib_off = vb_off + vb_tot;
    if (ib_off > sz) return false;

    uint32_t total_verts = (vb_tot + (uint32_t)sizeof(ModelVertex) - 1u) / (uint32_t)sizeof(ModelVertex);
    g_lx.model_vb.resize(total_verts);
    const float *fv = (const float *)(raw + vb_off);
    float *dst = (float *)g_lx.model_vb.data();
    size_t n_floats = vb_tot / 4u;
    for (size_t i = 0; i < n_floats; ++i) dst[i] = bef32((const uint8_t *)(fv + i));

    g_lx.model_ib.clear();
    for (uint32_t i = 0; i < cnt; ++i) {
        const uint8_t *e = raw + entries_off + i * 32u;
        uint32_t m_vbo = be32(e + 0);
        uint32_t m_vc  = be32(e + 4);
        uint32_t m_ibo = be32(e + 8);
        uint32_t m_ic  = be32(e + 12);
        g_lx.model_meta[i].vb_offset_bytes = m_vbo;
        g_lx.model_meta[i].vert_count = m_vc;
        g_lx.model_meta[i].idx_offset = (uint32_t)g_lx.model_ib.size();
        g_lx.model_meta[i].idx_count = m_ic;
        const uint8_t *raw_i = raw + ib_off + m_ibo;
        for (uint32_t k = 0; k < m_ic; ++k) g_lx.model_ib.push_back(be16(raw_i + k * 2u));
    }
    g_lx.models_loaded = true;
    return true;
}

static bool init_monster_linux() {
    const uint8_t *raw = lnx_godzilla_anim_start;
    size_t sz = (size_t)(lnx_godzilla_anim_end - lnx_godzilla_anim_start);
    if (sz < 16 || memcmp(raw, "GZ36", 4) != 0) return false;
    uint32_t fc = be32(raw + 4);
    uint32_t vc = be32(raw + 8);
    uint32_t ic = be32(raw + 12);
    const size_t uvao_off = 16;
    const size_t idx_off = uvao_off + (size_t)vc * 12;
    const size_t pose_off = (idx_off + (size_t)ic * 2 + 3u) & ~3u;
    if (pose_off + (size_t)fc * vc * 24 > sz) return false;

    g_lx.gz.frame_count = fc;
    g_lx.gz.vert_count = vc;
    g_lx.gz.idx_count = ic;
    g_lx.gz.uvao.resize((size_t)vc * 3);
    for (size_t i = 0; i < (size_t)vc * 3; ++i) g_lx.gz.uvao[i] = bef32(raw + uvao_off + i * 4);
    g_lx.gz.poses.resize((size_t)fc * vc * 6);
    for (size_t i = 0; i < (size_t)fc * vc * 6; ++i) g_lx.gz.poses[i] = bef32(raw + pose_off + i * 4);
    g_lx.gz.indices.resize(ic);
    for (uint32_t k = 0; k < ic; ++k) g_lx.gz.indices[k] = be16(raw + idx_off + k * 2);
    g_lx.gz.morph.resize(vc);

    auto gz_rgba = decode_x360_dxt_to_rgba(
        lnx_godzilla_alb_start, (size_t)(lnx_godzilla_alb_end - lnx_godzilla_alb_start), GZ_TEX_SIZE, false);
    g_lx.gz.tex = upload_rgba_mipmapped(GZ_TEX_SIZE, gz_rgba, true);
    g_lx.gz.loaded = true;
    return true;
}

static void init_assets() {
    auto world_rgba = decode_x360_dxt_to_rgba(
        lnx_world_alb_start, (size_t)(lnx_world_alb_end - lnx_world_alb_start), WORLD_TEX_SIZE, true);
    g_lx.tex_world = upload_rgba_mipmapped(WORLD_TEX_SIZE, world_rgba, true);

    auto arch_rgba = decode_x360_dxt_to_rgba(
        lnx_arch_alb_start, (size_t)(lnx_arch_alb_end - lnx_arch_alb_start), ARCH_TEX_SIZE, true);
    g_lx.tex_arch_day = upload_rgba_mipmapped(ARCH_TEX_SIZE, arch_rgba, true);

    // Build dedicated night-window atlas directly from arch alpha mask (alpha < 210 = window glass!)
    std::vector<uint8_t> arch_night = arch_rgba;
    for (uint32_t y = 0; y < ARCH_TEX_SIZE; ++y) {
        for (uint32_t x = 0; x < ARCH_TEX_SIZE; ++x) {
            uint8_t *p = arch_night.data() + ((size_t)y * ARCH_TEX_SIZE + x) * 4u;
            if (p[3] < 210) {
                uint32_t h = ((x / 18u) * 73856093u) ^ ((y / 22u) * 19349663u);
                if ((h & 3u) == 0u) {
                    p[0] = 255; p[1] = 212; p[2] = 135;
                } else {
                    p[0] = (uint8_t)(p[0] * 35 / 100);
                    p[1] = (uint8_t)(p[1] * 42 / 100);
                    p[2] = (uint8_t)(p[2] * 60 / 100);
                }
            } else {
                p[0] = (uint8_t)(p[0] * 55 / 100);
                p[1] = (uint8_t)(p[1] * 60 / 100);
                p[2] = (uint8_t)(p[2] * 78 / 100);
            }
            p[3] = 255;
        }
    }
    g_lx.tex_arch_night = upload_rgba_mipmapped(ARCH_TEX_SIZE, arch_night, true);

    auto prop_rgba = decode_x360_dxt_to_rgba(
        lnx_models_alb_start, (size_t)(lnx_models_alb_end - lnx_models_alb_start), PROP_TEX_SIZE, false);
    g_lx.tex_prop = upload_rgba_mipmapped(PROP_TEX_SIZE, prop_rgba, true);

    // Font atlas (Selawik 1.01 SIL OFL 1.1, R8 -> RGBA8)
    std::vector<uint8_t> font_rgba((size_t)FONT_ATLAS_W * FONT_ATLAS_H * 4u);
    for (uint32_t i = 0; i < FONT_ATLAS_W * FONT_ATLAS_H; ++i) {
        font_rgba[i * 4 + 0] = 255;
        font_rgba[i * 4 + 1] = 255;
        font_rgba[i * 4 + 2] = 255;
        font_rgba[i * 4 + 3] = FONT_ATLAS_PIXELS[i];
    }
    g_lx.tex_font = upload_rgba_simple(FONT_ATLAS_W, FONT_ATLAS_H, font_rgba.data(), false);

    static uint32_t icons_cpu[ICON_ATLAS_W * ICON_ATLAS_H];
    static uint32_t round_cpu[ROUND_TEX_SIZE * ROUND_TEX_SIZE];
    generate_icon_atlas(icons_cpu);
    generate_rounded_box(round_cpu);
    g_lx.tex_icons = upload_rgba_simple(ICON_ATLAS_W, ICON_ATLAS_H, icons_cpu, false);
    g_lx.tex_round = upload_rgba_simple(ROUND_TEX_SIZE, ROUND_TEX_SIZE, round_cpu, false);

    uint32_t white_px[16 * 16];
    for (int i = 0; i < 16 * 16; ++i) white_px[i] = 0xFFFFFFFFu;
    g_lx.tex_white = upload_rgba_simple(16, 16, white_px, true);
    g_lx.tex_minimap = upload_rgba_simple(WORLD_W, WORLD_H, g_lx.minimap_cpu, true);

    load_models_linux();
    init_monster_linux();
}

static void update_monster(Micropolis &sim, float time_sec) {
    g_lx.gz.active = false;
    if (!g_lx.gz.loaded) return;
    SimSprite *sp = sim.getSprite(SPRITE_MONSTER);
    if (!sp) return;
    g_lx.gz.active = true;
    g_lx.gz.px = (float)(sp->x + sp->xHot) / 16.0f;
    g_lx.gz.pz = (float)(sp->y + sp->yHot) / 16.0f;
    int dir = (sp->frame >= 1 && sp->frame <= 12) ? ((sp->frame - 1) / 3) : 0;
    static const float YAWS[4] = { 0.0f, PI_F * 0.5f, PI_F, -PI_F * 0.5f };
    g_lx.gz.yaw = YAWS[dir & 3];
    g_lx.gz.anim_t = fmodf(time_sec * 3.8f, 8.0f);

    uint32_t f0 = (uint32_t)floorf(g_lx.gz.anim_t) % g_lx.gz.frame_count;
    uint32_t f1 = (f0 + 1u) % g_lx.gz.frame_count;
    float frac = g_lx.gz.anim_t - floorf(g_lx.gz.anim_t);
    const float *p0 = g_lx.gz.poses.data() + (size_t)f0 * g_lx.gz.vert_count * 6u;
    const float *p1 = g_lx.gz.poses.data() + (size_t)f1 * g_lx.gz.vert_count * 6u;
    for (uint32_t i = 0; i < g_lx.gz.vert_count; ++i) {
        ModelVertex &mv = g_lx.gz.morph[i];
        mv.x  = p0[i * 6 + 0] + (p1[i * 6 + 0] - p0[i * 6 + 0]) * frac;
        mv.y  = p0[i * 6 + 1] + (p1[i * 6 + 1] - p0[i * 6 + 1]) * frac;
        mv.z  = p0[i * 6 + 2] + (p1[i * 6 + 2] - p0[i * 6 + 2]) * frac;
        mv.nx = p0[i * 6 + 3] + (p1[i * 6 + 3] - p0[i * 6 + 3]) * frac;
        mv.ny = p0[i * 6 + 4] + (p1[i * 6 + 4] - p0[i * 6 + 4]) * frac;
        mv.nz = p0[i * 6 + 5] + (p1[i * 6 + 5] - p0[i * 6 + 5]) * frac;
        mv.u  = g_lx.gz.uvao[i * 3 + 0];
        mv.v  = g_lx.gz.uvao[i * 3 + 1];
        mv.ao = g_lx.gz.uvao[i * 3 + 2];
    }
}

static void draw_sky(const SkyParams &sky, float cam_yaw, float night) {
    glMatrixMode(GL_PROJECTION); glLoadIdentity(); glOrtho(0, 1, 1, 0, -1, 1);
    glMatrixMode(GL_MODELVIEW); glLoadIdentity();
    glDisable(GL_DEPTH_TEST); glDisable(GL_LIGHTING); glDisable(GL_TEXTURE_2D); glDisable(GL_FOG);
    glBegin(GL_QUADS);
    glColor3f(sky.zenith[0], sky.zenith[1], sky.zenith[2]);  glVertex2f(0, 0); glVertex2f(1, 0);
    glColor3f(sky.horizon[0], sky.horizon[1], sky.horizon[2]); glVertex2f(1, 0.62f); glVertex2f(0, 0.62f);
    glColor3f(sky.horizon[0], sky.horizon[1], sky.horizon[2]); glVertex2f(0, 0.62f); glVertex2f(1, 0.62f);
    glColor3f(sky.ground[0], sky.ground[1], sky.ground[2]);    glVertex2f(1, 1); glVertex2f(0, 1);
    glEnd();

    // 2-layer misty alpine mountain horizon silhouettes
    for (int layer = 0; layer < 2; ++layer) {
        float base_y = (layer == 0) ? 0.56f : 0.61f;
        float amp    = (layer == 0) ? 0.065f : 0.042f;
        float phase  = cam_yaw * ((layer == 0) ? 2.2f : 3.4f) + (float)layer * 1.9f;
        float mix    = (layer == 0) ? (0.35f + night * 0.25f) : (0.18f + night * 0.20f);
        float mr = sky.horizon[0] * (1.0f - mix) + sky.zenith[0] * mix * 0.6f;
        float mg = sky.horizon[1] * (1.0f - mix) + sky.zenith[1] * mix * 0.65f;
        float mb = sky.horizon[2] * (1.0f - mix) + sky.zenith[2] * mix * 0.72f;
        glColor3f(mr, mg, mb);
        glBegin(GL_QUAD_STRIP);
        for (int i = 0; i <= 28; ++i) {
            float u = (float)i / 28.0f;
            float ridge = fabsf(sinf(u * 9.0f + phase)) * 0.55f + sinf(u * 21.0f + phase * 1.4f) * 0.22f;
            glVertex2f(u, base_y - ridge * amp);
            glVertex2f(u, base_y + 0.12f);
        }
        glEnd();
    }
}

static void draw_world_verts(const std::vector<WorldVertex> &verts) {
    if (verts.empty()) return;
    glEnableClientState(GL_VERTEX_ARRAY);
    glEnableClientState(GL_COLOR_ARRAY);
    glEnableClientState(GL_NORMAL_ARRAY);
    glEnableClientState(GL_TEXTURE_COORD_ARRAY);
    const uint8_t *base = (const uint8_t *)verts.data();
    glVertexPointer(3, GL_FLOAT, sizeof(WorldVertex), base + offsetof(WorldVertex, x));
    glColorPointer(4, GL_FLOAT, sizeof(WorldVertex), base + offsetof(WorldVertex, r));
    glNormalPointer(GL_FLOAT, sizeof(WorldVertex), base + offsetof(WorldVertex, nx));
    glTexCoordPointer(2, GL_FLOAT, sizeof(WorldVertex), base + offsetof(WorldVertex, u));
    glDrawArrays(GL_TRIANGLES, 0, (GLsizei)verts.size());
    glDisableClientState(GL_TEXTURE_COORD_ARRAY);
    glDisableClientState(GL_NORMAL_ARRAY);
    glDisableClientState(GL_COLOR_ARRAY);
    glDisableClientState(GL_VERTEX_ARRAY);
}

static void draw_instance(const ChunkInstance &ci, bool night_arch) {
    if (ci.model_id >= MDL_COUNT) return;
    const LinuxModelMeta &m = g_lx.model_meta[ci.model_id];
    if (m.idx_count == 0) return;

    GLuint want_tex = (ci.model_id >= 24 && ci.model_id <= 43) ? g_lx.tex_prop
                    : (night_arch ? g_lx.tex_arch_night : g_lx.tex_arch_day);
    glBindTexture(GL_TEXTURE_2D, want_tex);

    const uint8_t *mb = (const uint8_t *)g_lx.model_vb.data() + m.vb_offset_bytes;
    glVertexPointer(3, GL_FLOAT, sizeof(ModelVertex), mb + offsetof(ModelVertex, x));
    glNormalPointer(GL_FLOAT, sizeof(ModelVertex), mb + offsetof(ModelVertex, nx));
    glTexCoordPointer(2, GL_FLOAT, sizeof(ModelVertex), mb + offsetof(ModelVertex, u));
    glPushMatrix();
    glTranslatef(ci.px, ci.py, ci.pz);
    glRotatef(ci.yaw * (180.0f / PI_F), 0.0f, 1.0f, 0.0f);
    glScalef(ci.sx, ci.sy, ci.sz);
    glColor4f(ci.tr, ci.tg, ci.tb, 1.0f);
    glDrawElements(GL_TRIANGLES, (GLsizei)m.idx_count, GL_UNSIGNED_SHORT, g_lx.model_ib.data() + m.idx_offset);
    glPopMatrix();
}

static void render_frame() {
    // Rebuild dirty chunks (limit 6/frame during steady gameplay so UI stays silky)
    int built_now = 0;
    for (int cy = 0; cy < CHUNKS_Y; ++cy) {
        for (int cx = 0; cx < CHUNKS_X; ++cx) {
            int i = cy * CHUNKS_X + cx;
            if (g_app.chunk_dirty[i] || !g_lx.chunks[i].built) {
                if (built_now >= 12 && g_lx.chunks[i].built) continue;
                build_chunk_scene(*g_app.sim, cx, cy, g_lx.chunks[i].verts, g_lx.chunks[i].insts);
                g_app.chunk_dirty[i] = false;
                g_lx.chunks[i].built = true;
                ++built_now;
            }
        }
    }

    g_lx.dyn_op.clear(); g_lx.dyn_tr.clear(); g_lx.dyn_insts.clear();
    float eye[3]{};
    SkyParams sky{};
    WorldPush wp{};
    float aspect = (float)g_lx.width / (float)std::max(1, g_lx.height);
    g_app.compute_camera(aspect, eye, sky, wp);
    const float night = wp.sun_dir_night[3];

    DynamicSceneParams dsp{};
    dsp.time_sec = g_app.ui.time_sec;
    dsp.night_factor = night;
    dsp.cam_x = eye[0]; dsp.cam_y = eye[1]; dsp.cam_z = eye[2];
    dsp.overlay = g_app.ui.overlay;
    dsp.cursor.visible = (g_app.ui.screen == SCR_PLAYING);
    dsp.cursor.tile_x = g_app.ui.cursor_x;
    dsp.cursor.tile_y = g_app.ui.cursor_y;
    dsp.cursor.size = ui_tool_size(g_app.ui.tool_idx);
    dsp.cursor.valid = g_app.ui.cursor_valid;
    dsp.cursor.pulse = g_app.ui.time_sec;
    dsp.particles = &g_app.particles;

    build_dynamic_meshes(*g_app.sim, dsp, g_lx.dyn_op, g_lx.dyn_tr, true);
    build_dynamic_instances(*g_app.sim, dsp, g_lx.dyn_insts);
    update_monster(*g_app.sim, g_app.ui.time_sec);

    if (g_app.minimap_dirty) {
        build_minimap_pixels(*g_app.sim, g_app.ui.overlay, g_lx.minimap_cpu);
        glBindTexture(GL_TEXTURE_2D, g_lx.tex_minimap);
        glTexSubImage2D(GL_TEXTURE_2D, 0, 0, 0, WORLD_W, WORLD_H, GL_RGBA, GL_UNSIGNED_BYTE, g_lx.minimap_cpu);
        g_app.minimap_dirty = false;
    }

    glViewport(0, 0, g_lx.width, g_lx.height);
    glClear(GL_DEPTH_BUFFER_BIT);
    draw_sky(sky, g_app.cam_yaw, night);

    // 3D Projection & View
    glMatrixMode(GL_PROJECTION);
    glLoadMatrixf(wp.view_proj);
    glMatrixMode(GL_MODELVIEW);
    glLoadIdentity();

    glEnable(GL_DEPTH_TEST);
    glDepthFunc(GL_LEQUAL);
    glEnable(GL_CULL_FACE);
    glCullFace(GL_BACK);
    glEnable(GL_TEXTURE_2D);
    glDisable(GL_BLEND);

    // Lighting
    glEnable(GL_LIGHTING);
    glEnable(GL_LIGHT0);
    glEnable(GL_COLOR_MATERIAL);
    glColorMaterial(GL_FRONT_AND_BACK, GL_AMBIENT_AND_DIFFUSE);
    GLfloat ldir[4] = { wp.sun_dir_night[0], wp.sun_dir_night[1], wp.sun_dir_night[2], 0.0f };
    GLfloat lcol[4] = { wp.sun_color_fog[0] * 0.9f, wp.sun_color_fog[1] * 0.9f, wp.sun_color_fog[2] * 0.9f, 1.0f };
    GLfloat lamb[4] = {
        std::min(1.0f, wp.amb_sky[0] * 0.65f + (night > 0.45f ? 0.28f : 0.48f)),
        std::min(1.0f, wp.amb_sky[1] * 0.65f + (night > 0.45f ? 0.30f : 0.50f)),
        std::min(1.0f, wp.amb_sky[2] * 0.65f + (night > 0.45f ? 0.36f : 0.52f)), 1.0f
    };
    glLightfv(GL_LIGHT0, GL_POSITION, ldir);
    glLightfv(GL_LIGHT0, GL_DIFFUSE, lcol);
    glLightfv(GL_LIGHT0, GL_AMBIENT, lamb);
    glLightModelfv(GL_LIGHT_MODEL_AMBIENT, lamb);

    // Atmospheric Fog
    glEnable(GL_FOG);
    GLfloat fcol[4] = { wp.fog_color[0], wp.fog_color[1], wp.fog_color[2], 1.0f };
    glFogi(GL_FOG_MODE, GL_LINEAR);
    glFogfv(GL_FOG_COLOR, fcol);
    glFogf(GL_FOG_START, std::max(24.0f, wp.fog_color[3]));
    glFogf(GL_FOG_END, std::max(90.0f, g_app.cam_dist * 3.2f + 45.0f));

    // Pass 1: Terrain, Roads, Water, Bridges
    glBindTexture(GL_TEXTURE_2D, g_lx.tex_world);
    for (int i = 0; i < CHUNK_COUNT; ++i) {
        if (g_lx.chunks[i].built) draw_world_verts(g_lx.chunks[i].verts);
    }
    draw_world_verts(g_lx.dyn_op);

    // Pass 2: Real 3D Models (48 models + animated giant monster)
    if (g_lx.models_loaded) {
        const bool use_night_arch = (night > 0.45f);
        glEnableClientState(GL_VERTEX_ARRAY);
        glEnableClientState(GL_NORMAL_ARRAY);
        glEnableClientState(GL_TEXTURE_COORD_ARRAY);
        const uint8_t *mb = (const uint8_t *)g_lx.model_vb.data();
        glVertexPointer(3, GL_FLOAT, sizeof(ModelVertex), mb + offsetof(ModelVertex, x));
        glNormalPointer(GL_FLOAT, sizeof(ModelVertex), mb + offsetof(ModelVertex, nx));
        glTexCoordPointer(2, GL_FLOAT, sizeof(ModelVertex), mb + offsetof(ModelVertex, u));

        for (int i = 0; i < CHUNK_COUNT; ++i) {
            if (!g_lx.chunks[i].built) continue;
            for (const ChunkInstance &ci : g_lx.chunks[i].insts) draw_instance(ci, use_night_arch);
        }
        for (const ChunkInstance &ci : g_lx.dyn_insts) draw_instance(ci, use_night_arch);

        // Animated 3D Giant Monster
        if (g_lx.gz.active && g_lx.gz.loaded) {
            glBindTexture(GL_TEXTURE_2D, g_lx.gz.tex);
            const uint8_t *gb = (const uint8_t *)g_lx.gz.morph.data();
            glVertexPointer(3, GL_FLOAT, sizeof(ModelVertex), gb + offsetof(ModelVertex, x));
            glNormalPointer(GL_FLOAT, sizeof(ModelVertex), gb + offsetof(ModelVertex, nx));
            glTexCoordPointer(2, GL_FLOAT, sizeof(ModelVertex), gb + offsetof(ModelVertex, u));
            glPushMatrix();
            glTranslatef(g_lx.gz.px, 0.0f, g_lx.gz.pz);
            glRotatef(g_lx.gz.yaw * (180.0f / PI_F), 0.0f, 1.0f, 0.0f);
            glScalef(g_lx.gz.scale, g_lx.gz.scale, g_lx.gz.scale);
            glColor4f(1.0f, 1.0f, 1.0f, 1.0f);
            glDrawElements(GL_TRIANGLES, (GLsizei)g_lx.gz.idx_count, GL_UNSIGNED_SHORT, g_lx.gz.indices.data());
            glPopMatrix();
        }

        glDisableClientState(GL_TEXTURE_COORD_ARRAY);
        glDisableClientState(GL_NORMAL_ARRAY);
        glDisableClientState(GL_VERTEX_ARRAY);
    }

    // Pass 3: Translucent Overlays, Particles, Cursor
    glDisable(GL_LIGHTING);
    glDisable(GL_FOG);
    glEnable(GL_BLEND);
    glBlendFunc(GL_SRC_ALPHA, GL_ONE_MINUS_SRC_ALPHA);
    glDepthMask(GL_FALSE);
    glBindTexture(GL_TEXTURE_2D, g_lx.tex_world);
    draw_world_verts(g_lx.dyn_tr);
    glDepthMask(GL_TRUE);

    // Pass 4: 2D UI (virtual 1280x720 scaled cleanly)
    build_ui(*g_app.sim, g_app.ui, g_lx.ui_cpu);
    glMatrixMode(GL_PROJECTION); glLoadIdentity(); glOrtho(0, SCREEN_W, SCREEN_H, 0, -1, 1);
    glMatrixMode(GL_MODELVIEW); glLoadIdentity();
    glDisable(GL_DEPTH_TEST); glDisable(GL_CULL_FACE); glDisable(GL_LIGHTING); glDisable(GL_FOG);
    glEnable(GL_TEXTURE_2D);
    glEnable(GL_BLEND);
    glBlendFunc(GL_SRC_ALPHA, GL_ONE_MINUS_SRC_ALPHA);

    glEnableClientState(GL_VERTEX_ARRAY);
    glEnableClientState(GL_TEXTURE_COORD_ARRAY);
    glEnableClientState(GL_COLOR_ARRAY);
    const uint8_t *ub = (const uint8_t *)g_lx.ui_cpu.verts.data();
    glVertexPointer(2, GL_FLOAT, sizeof(UiVertex), ub + offsetof(UiVertex, x));
    glTexCoordPointer(2, GL_FLOAT, sizeof(UiVertex), ub + offsetof(UiVertex, u));
    glColorPointer(4, GL_FLOAT, sizeof(UiVertex), ub + offsetof(UiVertex, r));

    for (const UiBatch &b : g_lx.ui_cpu.batches) {
        if (b.vertex_count == 0) continue;
        GLuint tex = g_lx.tex_white;
        if (b.tex == UITEX_FONT) tex = g_lx.tex_font;
        else if (b.tex == UITEX_ICONS) tex = g_lx.tex_icons;
        else if (b.tex == UITEX_ROUND) tex = g_lx.tex_round;
        else if (b.tex == UITEX_MINIMAP) tex = g_lx.tex_minimap;
        glBindTexture(GL_TEXTURE_2D, tex);
        glDrawArrays(GL_TRIANGLES, (GLint)b.first_vertex, (GLsizei)b.vertex_count);
    }

    glDisableClientState(GL_COLOR_ARRAY);
    glDisableClientState(GL_TEXTURE_COORD_ARRAY);
    glDisableClientState(GL_VERTEX_ARRAY);

    SDL_GL_SwapWindow(g_lx.win);
}

static std::string get_save_dir() {
    char buf[1024]{};
    ssize_t len = readlink("/proc/self/exe", buf, sizeof(buf) - 1);
    std::string dir = ".";
    if (len > 0) {
        buf[len] = '\0';
        dir = dirname(buf);
    }
    std::string saves = dir + "/saves";
    mkdir(saves.c_str(), 0755);
    return saves;
}

} // namespace

int main(int argc, char **argv) {
    (void)argc; (void)argv;
    if (SDL_Init(SDL_INIT_VIDEO | SDL_INIT_AUDIO | SDL_INIT_GAMECONTROLLER) != 0) {
        fprintf(stderr, "SDL_Init failed: %s\n", SDL_GetError());
        return 1;
    }

    SDL_GL_SetAttribute(SDL_GL_DOUBLEBUFFER, 1);
    SDL_GL_SetAttribute(SDL_GL_DEPTH_SIZE, 24);
    SDL_GL_SetAttribute(SDL_GL_CONTEXT_MAJOR_VERSION, 2);
    SDL_GL_SetAttribute(SDL_GL_CONTEXT_MINOR_VERSION, 1);

    g_lx.win = SDL_CreateWindow(
        "Micropolis Linux - x64 Portable Edition (WASD/Mouse/Gamepad | Esc=Menu | F11=Fullscreen)",
        SDL_WINDOWPOS_CENTERED, SDL_WINDOWPOS_CENTERED,
        (int)DEFAULT_W, (int)DEFAULT_H,
        SDL_WINDOW_OPENGL | SDL_WINDOW_RESIZABLE | SDL_WINDOW_ALLOW_HIGHDPI);
    if (!g_lx.win) {
        fprintf(stderr, "SDL_CreateWindow failed: %s\n", SDL_GetError());
        SDL_Quit();
        return 1;
    }
    g_lx.gl = SDL_GL_CreateContext(g_lx.win);
    if (!g_lx.gl) {
        fprintf(stderr, "SDL_GL_CreateContext failed: %s\n", SDL_GetError());
        SDL_DestroyWindow(g_lx.win);
        SDL_Quit();
        return 1;
    }
    SDL_GL_SetSwapInterval(1);

    // Optional headless screenshot helper via env MICROPOLIS_SHOT_PREFIX
    const char *shot_prefix = getenv("MICROPOLIS_SHOT_PREFIX");
    int shot_frames = 0;

    // Audio
    audio_init();
    SDL_AudioSpec want{};
    want.freq = 48000; want.format = AUDIO_F32SYS; want.channels = 2; want.samples = 1024;
    want.callback = sdl_audio_cb;
    g_lx.audio_dev = SDL_OpenAudioDevice(nullptr, 0, &want, nullptr, 0);
    if (g_lx.audio_dev) SDL_PauseAudioDevice(g_lx.audio_dev, 0);

    // GameController if connected
    for (int i = 0; i < SDL_NumJoysticks(); ++i) {
        if (SDL_IsGameController(i)) { g_lx.pad = SDL_GameControllerOpen(i); break; }
    }

    init_assets();
    g_app.init(LANG_EN, get_save_dir());

    uint32_t prev_kbd = 0;
    bool rmb_down = false;
    int rmb_x = 0, rmb_y = 0;
    uint64_t freq = SDL_GetPerformanceFrequency();
    uint64_t last = SDL_GetPerformanceCounter();

    while (g_lx.running && !g_app.quit_requested) {
        GameInput in{};
        uint32_t edge_q = 0;

        SDL_Event ev;
        while (SDL_PollEvent(&ev)) {
            if (ev.type == SDL_QUIT) g_lx.running = false;
            else if (ev.type == SDL_WINDOWEVENT && ev.window.event == SDL_WINDOWEVENT_SIZE_CHANGED) {
                SDL_GL_GetDrawableSize(g_lx.win, &g_lx.width, &g_lx.height);
            } else if (ev.type == SDL_KEYDOWN && !ev.key.repeat) {
                SDL_Keycode k = ev.key.keysym.sym;
                if (k == SDLK_F11 || (k == SDLK_RETURN && (ev.key.keysym.mod & KMOD_ALT))) {
                    g_lx.fullscreen = !g_lx.fullscreen;
                    SDL_SetWindowFullscreen(g_lx.win, g_lx.fullscreen ? SDL_WINDOW_FULLSCREEN_DESKTOP : 0);
                } else if (k == SDLK_ESCAPE) {
                    edge_q |= (g_app.ui.screen == SCR_PLAYING && !g_app.ui.drawer_open) ? BTN_START : BTN_B;
                } else if (k == SDLK_LEFTBRACKET) edge_q |= BTN_LB;
                else if (k == SDLK_RIGHTBRACKET) edge_q |= BTN_RB;
                else if (k == SDLK_TAB || k == SDLK_y) edge_q |= BTN_Y;
                else if (k == SDLK_i || k == SDLK_x) edge_q |= BTN_X;
                else if (k == SDLK_o || k == SDLK_m) edge_q |= BTN_BACK;
                else if (k == SDLK_c) edge_q |= BTN_RS;
                else if (k == SDLK_p || k == SDLK_f) edge_q |= BTN_LS;
            } else if (ev.type == SDL_MOUSEWHEEL) {
                g_app.target_dist = std::max(8.5f, std::min(76.0f, g_app.target_dist - (float)ev.wheel.y * 2.2f));
            } else if (ev.type == SDL_MOUSEBUTTONDOWN && ev.button.button == SDL_BUTTON_RIGHT) {
                rmb_down = true; rmb_x = ev.button.x; rmb_y = ev.button.y;
            } else if (ev.type == SDL_MOUSEBUTTONUP && ev.button.button == SDL_BUTTON_RIGHT) {
                rmb_down = false;
            } else if (ev.type == SDL_MOUSEMOTION && rmb_down) {
                int dx = ev.motion.x - rmb_x, dy = ev.motion.y - rmb_y;
                if (g_app.ui.screen == SCR_PLAYING && !g_app.ui.drawer_open) {
                    if (g_app.ui.cam_preset == CAM_CINEMATIC) g_app.ui.cam_preset = CAM_DIORAMA;
                    float inv = g_app.ui.invert_cam ? -1.0f : 1.0f;
                    g_app.target_yaw -= (float)dx * 0.0045f * inv;
                    g_app.target_pitch = std::max(0.32f, std::min(1.50f, g_app.target_pitch + (float)dy * 0.0038f * inv));
                }
                rmb_x = ev.motion.x; rmb_y = ev.motion.y;
            }
        }

        const Uint8 *ks = SDL_GetKeyboardState(nullptr);
        uint32_t kh = 0;
        bool up = ks[SDL_SCANCODE_W] || ks[SDL_SCANCODE_UP];
        bool dn = ks[SDL_SCANCODE_S] || ks[SDL_SCANCODE_DOWN];
        bool lt = ks[SDL_SCANCODE_A] || ks[SDL_SCANCODE_LEFT];
        bool rt = ks[SDL_SCANCODE_D] || ks[SDL_SCANCODE_RIGHT];
        if (up) kh |= BTN_UP;
        if (dn) kh |= BTN_DOWN;
        if (lt) kh |= BTN_LEFT;
        if (rt) kh |= BTN_RIGHT;
        if (ks[SDL_SCANCODE_RETURN] || ks[SDL_SCANCODE_SPACE]) kh |= BTN_A;
        if (ks[SDL_SCANCODE_BACKSPACE]) kh |= BTN_B;
        if (g_app.ui.screen == SCR_PLAYING && !g_app.ui.drawer_open) {
            if (lt) in.lx -= 1.0f;
            if (rt) in.lx += 1.0f;
            if (up) in.ly += 1.0f;
            if (dn) in.ly -= 1.0f;
            if (ks[SDL_SCANCODE_Q]) in.rx -= 1.0f;
            if (ks[SDL_SCANCODE_E]) in.rx += 1.0f;
            if (ks[SDL_SCANCODE_MINUS] || ks[SDL_SCANCODE_KP_MINUS]) in.lt = 0.85f;
            if (ks[SDL_SCANCODE_EQUALS] || ks[SDL_SCANCODE_KP_PLUS]) in.rt = 0.85f;
        }
        in.held |= kh;
        in.pressed |= (kh & ~prev_kbd) | edge_q;
        prev_kbd = kh;

        uint64_t now = SDL_GetPerformanceCounter();
        float dt = (float)((double)(now - last) / (double)freq);
        last = now;
        if (dt > 0.05f) dt = 0.05f;
        if (dt < 0.001f) dt = 0.001f;

        g_app.update(in, dt);
        render_frame();

        if (shot_prefix && shot_prefix[0]) {
            ++shot_frames;
            if (shot_frames == 8 || shot_frames == 22) {
                std::vector<uint8_t> px((size_t)g_lx.width * g_lx.height * 3u);
                glReadPixels(0, 0, g_lx.width, g_lx.height, GL_RGB, GL_UNSIGNED_BYTE, px.data());
                char fname[512];
                snprintf(fname, sizeof(fname), "%s_%s.ppm", shot_prefix, (shot_frames == 8) ? "title" : "gameplay");
                FILE *fp = fopen(fname, "wb");
                if (fp) {
                    fprintf(fp, "P6\n%d %d\n255\n", g_lx.width, g_lx.height);
                    for (int y = g_lx.height - 1; y >= 0; --y) {
                        fwrite(px.data() + (size_t)y * g_lx.width * 3u, 1, (size_t)g_lx.width * 3u, fp);
                    }
                    fclose(fp);
                }
                if (shot_frames == 8) {
                    // Jump directly to live Kyoto gameplay for the second screenshot!
                    g_app.load_classic_city(0);
                } else {
                    g_lx.running = false;
                }
            }
        }
    }

    if (g_lx.audio_dev) SDL_CloseAudioDevice(g_lx.audio_dev);
    if (g_lx.pad) SDL_GameControllerClose(g_lx.pad);
    audio_shutdown();
    SDL_GL_DeleteContext(g_lx.gl);
    SDL_DestroyWindow(g_lx.win);
    SDL_Quit();
    return 0;
}
