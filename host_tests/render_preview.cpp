// Offline software rasterizer rendering our EXACT game geometry, shaders (matching world.frag / sky.frag / ui.frag),
// procedural atlases, Segoe UI font, icons, minimap, and HUD to 1280x720 PPM frames for visual QA!

#include <algorithm>
#include <cmath>
#include <cstdint>
#include <cstdio>
#include <cstring>
#include <string>
#include <vector>

#include "app.h"
#include "generated/assets_cities.h"
#include "generated/assets_font.h"
#include "mesh_builder.h"
#include "micropolis.h"
#include "textures.h"
#include "ui.h"

static const int W = SCREEN_W;
static const int H = SCREEN_H;

static std::vector<uint32_t> g_fb(W * H);
static std::vector<float> g_zb(W * H);
static std::vector<float> g_shadow_zb(SHADOW_MAP_W * SHADOW_MAP_H);
static const int PREVIEW_ATLAS_SZ = 1024;
static std::vector<uint32_t> g_world_atlas(PREVIEW_ATLAS_SZ * PREVIEW_ATLAS_SZ);
static std::vector<uint8_t> g_normal_atlas(PREVIEW_ATLAS_SZ * PREVIEW_ATLAS_SZ * 3);
static std::vector<uint32_t> g_round_tex(ROUND_TEX_SIZE * ROUND_TEX_SIZE);
static std::vector<uint32_t> g_icon_tex(ICON_ATLAS_W * ICON_ATLAS_H);
static std::vector<uint32_t> g_minimap(WORLD_W * WORLD_H);

static inline float clampf(float v, float lo, float hi) { return v < lo ? lo : (v > hi ? hi : v); }
static inline float lerpf(float a, float b, float t) { return a + (b - a) * t; }
static inline float fractf(float x) { return x - floorf(x); }

static void sample_argb(const uint32_t *tex, int tw, int th, float u, float v, float out[4], bool bilinear = true) {
    u = clampf(u, 0.0f, 0.9999f);
    v = clampf(v, 0.0f, 0.9999f);
    if (!bilinear) {
        int ix = (int)(u * tw), iy = (int)(v * th);
        uint32_t c = tex[iy * tw + ix];
        out[0] = (float)((c >> 16) & 0xFF) / 255.0f;
        out[1] = (float)((c >> 8) & 0xFF) / 255.0f;
        out[2] = (float)(c & 0xFF) / 255.0f;
        out[3] = (float)((c >> 24) & 0xFF) / 255.0f;
        return;
    }
    float fx = u * (tw - 1), fy = v * (th - 1);
    int x0 = (int)fx, y0 = (int)fy;
    int x1 = std::min(tw - 1, x0 + 1), y1 = std::min(th - 1, y0 + 1);
    float tx = fx - x0, ty = fy - y0;
    auto ld = [&](int x, int y, int sh) { return (float)((tex[y * tw + x] >> sh) & 0xFF) / 255.0f; };
    for (int ch = 0; ch < 4; ++ch) {
        int sh = (ch == 0) ? 16 : (ch == 1) ? 8 : (ch == 2) ? 0 : 24;
        float a = lerpf(ld(x0, y0, sh), ld(x1, y0, sh), tx);
        float b = lerpf(ld(x0, y1, sh), ld(x1, y1, sh), tx);
        out[ch] = lerpf(a, b, ty);
    }
}

static void sample_r8(const uint8_t *tex, int tw, int th, float u, float v, float out[4]) {
    u = clampf(u, 0.0f, 0.9999f);
    v = clampf(v, 0.0f, 0.9999f);
    float fx = u * (tw - 1), fy = v * (th - 1);
    int x0 = (int)fx, y0 = (int)fy;
    int x1 = std::min(tw - 1, x0 + 1), y1 = std::min(th - 1, y0 + 1);
    float tx = fx - x0, ty = fy - y0;
    float a = lerpf(tex[y0 * tw + x0] / 255.0f, tex[y0 * tw + x1] / 255.0f, tx);
    float b = lerpf(tex[y1 * tw + x0] / 255.0f, tex[y1 * tw + x1] / 255.0f, tx);
    out[0] = out[1] = out[2] = 1.0f;
    out[3] = lerpf(a, b, ty);
}

static inline uint32_t pack_rgb(float r, float g, float b) {
    int ri = (int)clampf(r * 255.0f + 0.5f, 0.0f, 255.0f);
    int gi = (int)clampf(g * 255.0f + 0.5f, 0.0f, 255.0f);
    int bi = (int)clampf(b * 255.0f + 0.5f, 0.0f, 255.0f);
    return 0xFF000000u | ((uint32_t)ri << 16) | ((uint32_t)gi << 8) | (uint32_t)bi;
}

static inline void blend_pixel(int x, int y, float sr, float sg, float sb, float sa) {
    if (sa <= 0.002f) return;
    uint32_t dst = g_fb[y * W + x];
    float dr = ((dst >> 16) & 0xFF) / 255.0f;
    float dg = ((dst >> 8) & 0xFF) / 255.0f;
    float db = (dst & 0xFF) / 255.0f;
    float r = sr * sa + dr * (1.0f - sa);
    float g = sg * sa + dg * (1.0f - sa);
    float b = sb * sa + db * (1.0f - sa);
    g_fb[y * W + x] = pack_rgb(r, g, b);
}

static void draw_sky(const SkyParams &pc) {
    for (int y = 0; y < H; ++y) {
        float ny = 1.0f - ((float)y + 0.5f) / (float)H * 2.0f;
        float h = clampf(ny * 0.5f + 0.5f, 0.0f, 1.0f);
        float up = clampf((h - 0.35f) / 0.65f, 0.0f, 1.0f);
        float up_curve = sqrtf(up);
        float r = lerpf(pc.horizon[0], pc.zenith[0], up_curve);
        float g = lerpf(pc.horizon[1], pc.zenith[1], up_curve);
        float b = lerpf(pc.horizon[2], pc.zenith[2], up_curve);
        float low = clampf((0.38f - h) / 0.38f, 0.0f, 1.0f);
        r = lerpf(r, pc.ground[0], low * 0.65f);
        g = lerpf(g, pc.ground[1], low * 0.65f);
        b = lerpf(b, pc.ground[2], low * 0.65f);
        for (int x = 0; x < W; ++x) {
            float nx = ((float)x + 0.5f) / (float)W * 2.0f - 1.0f;
            float spx = nx - pc.ground[3];
            float spy = (ny - pc.horizon[3]) * 0.5625f;
            float sd = sqrtf(spx * spx + spy * spy);
            float halo = expf(-sd * 4.5f) * 0.45f;
            float disc = clampf(1.0f - sd * 28.0f, 0.0f, 1.0f);
            float k = halo + disc * 0.9f;
            g_fb[y * W + x] = pack_rgb(r + pc.sun[0] * k, g + pc.sun[1] * k, b + pc.sun[2] * k);
            g_zb[y * W + x] = 1.0f;
        }
    }
}

static float sample_shadow_depth(float u, float v) {
    int ix = (int)floorf(clampf(u, 0.0f, 0.99999f) * (float)SHADOW_MAP_W);
    int iy = (int)floorf(clampf(v, 0.0f, 0.99999f) * (float)SHADOW_MAP_H);
    return g_shadow_zb[iy * (int)SHADOW_MAP_W + ix];
}

static void draw_shadow_tris(const std::vector<WorldVertex> &verts, const WorldPush &pc) {
    const float *m = pc.shadow_view_proj;
    const int sw = (int)SHADOW_MAP_W, sh = (int)SHADOW_MAP_H;
    auto xform = [&](const WorldVertex &v, float &cx, float &cy, float &cz) {
        cx = m[0] * v.x + m[4] * v.y + m[8] * v.z + m[12];
        cy = m[1] * v.x + m[5] * v.y + m[9] * v.z + m[13];
        cz = m[2] * v.x + m[6] * v.y + m[10] * v.z + m[14];
    };
    for (size_t i = 0; i + 2 < verts.size(); i += 3) {
        const WorldVertex &v0 = verts[i], &v1 = verts[i + 1], &v2 = verts[i + 2];
        float cx0, cy0, cz0, cx1, cy1, cz1, cx2, cy2, cz2;
        xform(v0, cx0, cy0, cz0);
        xform(v1, cx1, cy1, cz1);
        xform(v2, cx2, cy2, cz2);
        float sx0 = (cx0 * 0.5f + 0.5f) * sw, sy0 = (0.5f - cy0 * 0.5f) * sh;
        float sx1 = (cx1 * 0.5f + 0.5f) * sw, sy1 = (0.5f - cy1 * 0.5f) * sh;
        float sx2 = (cx2 * 0.5f + 0.5f) * sw, sy2 = (0.5f - cy2 * 0.5f) * sh;
        float area = (sx1 - sx0) * (sy2 - sy0) - (sy1 - sy0) * (sx2 - sx0);
        if (area >= -0.001f) continue; // CCW front-face only
        float inv_a = 1.0f / area;
        int x0 = std::max(0, (int)floorf(std::min({ sx0, sx1, sx2 })));
        int x1 = std::min(sw - 1, (int)ceilf(std::max({ sx0, sx1, sx2 })));
        int y0 = std::max(0, (int)floorf(std::min({ sy0, sy1, sy2 })));
        int y1 = std::min(sh - 1, (int)ceilf(std::max({ sy0, sy1, sy2 })));
        if (x0 > x1 || y0 > y1) continue;
        // Slope-scaled caster depth bias matching Xenos raster_shadow
        float dzdx = fabsf(((cz1 - cz0) * (sy2 - sy0) - (cz2 - cz0) * (sy1 - sy0)) * inv_a);
        float dzdy = fabsf(((sx1 - sx0) * (cz2 - cz0) - (sx2 - sx0) * (cz1 - cz0)) * inv_a);
        float bias = 0.00075f + 1.75f * std::max(dzdx, dzdy);
        for (int y = y0; y <= y1; ++y) {
            float py = (float)y + 0.5f;
            for (int x = x0; x <= x1; ++x) {
                float px = (float)x + 0.5f;
                float b0 = ((sx1 - px) * (sy2 - py) - (sy1 - py) * (sx2 - px)) * inv_a;
                float b1 = ((sx2 - px) * (sy0 - py) - (sy2 - py) * (sx0 - px)) * inv_a;
                float b2 = 1.0f - b0 - b1;
                if (b0 < -0.0005f || b1 < -0.0005f || b2 < -0.0005f) continue;
                float z = b0 * cz0 + b1 * cz1 + b2 * cz2 + bias;
                if (z >= 0.0f && z <= 1.0f && z < g_shadow_zb[y * sw + x]) {
                    g_shadow_zb[y * sw + x] = z;
                }
            }
        }
    }
}

static void shade_world_frag(const WorldPush &pc, float px, float py, float pz,
                             float nx, float ny, float nz, float mat_id,
                             float cr, float cg, float cb, float ca,
                             float u, float v, float out[4]) {
    float nl = sqrtf(nx * nx + ny * ny + nz * nz);
    if (nl < 0.0001f) { ny = 1.0f; nl = 1.0f; }
    nx /= nl; ny /= nl; nz /= nl;
    float night = pc.sun_dir_night[3];
    float t = pc.cam_pos_time[3];

    float tex[4];
    sample_argb(g_world_atlas.data(), PREVIEW_ATLAS_SZ, PREVIEW_ATLAS_SZ, u, v, tex, true);

    // Sample normal map atlas + build analytic tangent frame (mirrors world.frag!)
    float nu = clampf(u, 0.0f, 0.9999f) * (PREVIEW_ATLAS_SZ - 1);
    float nv = clampf(v, 0.0f, 0.9999f) * (PREVIEW_ATLAS_SZ - 1);
    int nix = (int)nu, niy = (int)nv;
    const uint8_t *np = &g_normal_atlas[(niy * PREVIEW_ATLAS_SZ + nix) * 3];
    float nmx = (np[0] / 255.0f) * 2.0f - 1.0f;
    float nmy = (np[1] / 255.0f) * 2.0f - 1.0f;

    float is_water = clampf(1.0f - fabsf(mat_id - 0.25f) * 8.0f, 0.0f, 1.0f);
    float is_win = clampf(1.0f - fabsf(mat_id - 0.50f) * 8.0f, 0.0f, 1.0f);
    float is_em = clampf(1.0f - fabsf(mat_id - 0.75f) * 8.0f, 0.0f, 1.0f);
    float is_unlit = clampf(1.0f - fabsf(mat_id - 1.00f) * 8.0f, 0.0f, 1.0f);

    float ngx = nx, ngy = ny, ngz = nz;
    float nm_str = lerpf(0.88f, 0.0f, clampf(is_unlit + is_em, 0.0f, 1.0f));
    float nm_x = nmx * nm_str, nm_y = nmy * nm_str;
    float nm_z = sqrtf(std::max(0.05f, 1.0f - nm_x * nm_x - nm_y * nm_y));
    float urx = fabsf(ngy) >= 0.85f ? 0.0f : 0.0f;
    float ury = fabsf(ngy) >= 0.85f ? 0.0f : 1.0f;
    float urz = fabsf(ngy) >= 0.85f ? 1.0f : 0.0f;
    float tx_v = ury * ngz - urz * ngy, ty_v = urz * ngx - urx * ngz, tz_v = urx * ngy - ury * ngx;
    float tl = sqrtf(tx_v * tx_v + ty_v * ty_v + tz_v * tz_v);
    if (tl > 0.0001f) { tx_v /= tl; ty_v /= tl; tz_v /= tl; }
    float bx_v = ngy * tz_v - ngz * ty_v, by_v = ngz * tx_v - ngx * tz_v, bz_v = ngx * ty_v - ngy * tx_v;
    nx = tx_v * nm_x + bx_v * nm_y + ngx * nm_z;
    ny = ty_v * nm_x + by_v * nm_y + ngy * nm_z;
    nz = tz_v * nm_x + bz_v * nm_y + ngz * nm_z;
    float nln = sqrtf(nx * nx + ny * ny + nz * nz);
    if (nln > 0.0001f) { nx /= nln; ny /= nln; nz /= nln; }

    float dot_ns = nx * pc.sun_dir_night[0] + ny * pc.sun_dir_night[1] + nz * pc.sun_dir_night[2];
    float ndl = clampf(dot_ns, 0.0f, 1.0f);
    float wrap_ndl = clampf((dot_ns + 0.14f) / 1.14f, 0.0f, 1.0f);
    float hemi = ny * 0.5f + 0.5f;
    float contact_ao = clampf(0.82f + 0.18f * clampf(py * 0.72f, 0.0f, 1.0f), 0.82f, 1.0f);
    float micro_ao = clampf(0.89f + 0.11f * nm_z, 0.89f, 1.0f);
    float side_shade = 0.90f + 0.10f * ngy;

    // Patch B: slope-aware normal bias + 4-tap rotated disc PCF matching world.vert / world.frag
    float sin_s = sqrtf(std::max(0.0f, 1.0f - ndl * ndl));
    float nb = pc.shadow_params[2] * (0.30f + 0.70f * sin_s);
    float bpx = px + nx * nb, bpy = py + ny * nb, bpz = pz + nz * nb;
    const float *sm = pc.shadow_view_proj;
    float scx = sm[0] * bpx + sm[4] * bpy + sm[8] * bpz + sm[12];
    float scy = sm[1] * bpx + sm[5] * bpy + sm[9] * bpz + sm[13];
    float scz = sm[2] * bpx + sm[6] * bpy + sm[10] * bpz + sm[14];
    float suv_x = scx * 0.5f + 0.5f;
    float suv_y = 0.5f - scy * 0.5f;
    float sref = scz - 0.00035f;
    float tx = pc.shadow_params[0] * 1.15f, ty = pc.shadow_params[1] * 1.15f;
    float pcf = 0.0f;
    pcf += (sample_shadow_depth(suv_x - 0.94f * tx, suv_y - 0.34f * ty) >= sref) ? 0.25f : 0.0f;
    pcf += (sample_shadow_depth(suv_x + 0.34f * tx, suv_y - 0.94f * ty) >= sref) ? 0.25f : 0.0f;
    pcf += (sample_shadow_depth(suv_x + 0.94f * tx, suv_y + 0.34f * ty) >= sref) ? 0.25f : 0.0f;
    pcf += (sample_shadow_depth(suv_x - 0.34f * tx, suv_y + 0.94f * ty) >= sref) ? 0.25f : 0.0f;
    float edge_m = std::max(fabsf(suv_x * 2.0f - 1.0f), fabsf(suv_y * 2.0f - 1.0f));
    float in_d = (scz >= 0.001f && scz <= 0.995f) ? 1.0f : 0.0f;
    float box_fade = (1.0f - clampf((edge_m - 0.86f) * 7.5f, 0.0f, 1.0f)) * in_d;
    float shadow_vis = lerpf(1.0f, pcf, box_fade * pc.shadow_params[3]);

    float lit[3];
    for (int i = 0; i < 3; ++i) {
        float amb = lerpf(pc.amb_ground[i], pc.amb_sky[i], hemi) * (contact_ao * micro_ao);
        float sun_lit = pc.sun_color_fog[i] * (wrap_ndl * shadow_vis);
        lit[i] = (i == 0 ? cr : i == 1 ? cg : cb) * tex[i] * (amb + sun_lit) * side_shade;
    }

    float vx = pc.cam_pos_time[0] - px, vy = pc.cam_pos_time[1] - py, vz = pc.cam_pos_time[2] - pz;
    float dist = sqrtf(vx * vx + vy * vy + vz * vz);
    float invd = dist > 0.0001f ? 1.0f / dist : 1.0f;
    vx *= invd; vy *= invd; vz *= invd;

    float hx = pc.sun_dir_night[0] + vx, hy = pc.sun_dir_night[1] + vy, hz = pc.sun_dir_night[2] + vz;
    float hl = sqrtf(hx * hx + hy * hy + hz * hz);
    if (hl > 0.0001f) { hx /= hl; hy /= hl; hz /= hl; }
    float sp = clampf(nx * hx + ny * hy + nz * hz, 0.0f, 1.0f);
    float sp4 = sp * sp; sp4 = sp4 * sp4;
    float sp16 = sp4 * sp4; sp16 = sp16 * sp16 * shadow_vis;

    // Analytic sky/horizon reflection matching world.frag IBL
    float ndv = nx * vx + ny * vy + nz * vz;
    float rx = -vx + 2.0f * ndv * nx, ry = -vy + 2.0f * ndv * ny, rz = -vz + 2.0f * ndv * nz;
    float rup = clampf(ry * 0.5f + 0.5f, 0.0f, 1.0f);
    float sm_up = clampf((rup - 0.42f) / 0.16f, 0.0f, 1.0f); sm_up = sm_up * sm_up * (3.0f - 2.0f * sm_up);
    float sglint = powf(clampf(rx * pc.sun_dir_night[0] + ry * pc.sun_dir_night[1] + rz * pc.sun_dir_night[2], 0.0f, 1.0f), 10.0f) * shadow_vis;
    float env_r[3];
    for (int i = 0; i < 3; ++i) {
        float es = lerpf(pc.fog_color[i] * 1.04f, pc.amb_sky[i] * 1.55f, sqrtf(std::max(0.0f, ry)));
        float eg = pc.amb_ground[i] * 0.85f;
        env_r[i] = lerpf(eg, es, sm_up) + pc.sun_color_fog[i] * (sglint * 0.55f);
    }
    float fres = clampf(1.0f - std::max(0.0f, ndv), 0.0f, 1.0f);
    float fres3 = fres * fres * fres;
    for (int i = 0; i < 3; ++i) lit[i] += env_r[i] * (fres3 * 0.08f) + pc.sun_color_fog[i] * (sp16 * 0.06f);

    float rgb[3] = { lit[0], lit[1], lit[2] };

    if (is_water > 0.01f) {
        for (int i = 0; i < 3; ++i) {
            float amb = lerpf(pc.amb_ground[i], pc.amb_sky[i], hemi) * contact_ao;
            float base_c = (i == 0 ? 0.08f : i == 1 ? 0.20f : 0.29f) * (amb * 1.55f + pc.sun_color_fog[i] * (0.24f + 0.56f * ndl) * shadow_vis);
            float wc = lerpf(base_c, env_r[i] * 1.08f, clampf(0.24f + fres * 0.68f, 0.0f, 0.90f));
            wc += pc.sun_color_fog[i] * (sp16 * 1.45f * (1.0f - night * 0.65f));
            rgb[i] = lerpf(rgb[i], wc, is_water);
        }
    }
    if (is_win > 0.01f) {
        float pane = clampf((0.75f - tex[3]) * 2.2f, 0.0f, 1.0f);
        float hpx = fractf(floorf(px * 2.2f) * 0.1031f);
        float hpy = fractf(floorf(py * 2.8f) * 0.1030f);
        float hpz = fractf(floorf(pz * 2.2f) * 0.0973f);
        float d = hpx * (hpy + 33.33f) + hpy * (hpz + 33.33f) + hpz * (hpx + 33.33f);
        hpx += d; hpy += d; hpz += d;
        float rhash = fractf((hpx + hpy) * hpz);
        float lit_room = rhash >= 0.38f ? 1.0f : 0.10f;
        for (int i = 0; i < 3; ++i) {
            float gd = env_r[i] * (0.95f + 0.25f * ndl) + pc.sun_color_fog[i] * (sp16 * 0.92f);
            float wd = lerpf(lit[i], lerpf(lit[i] * 0.52f, gd, 0.78f), pane);
            float wg = (rhash >= 0.76f) ? (i == 0 ? 0.76f : i == 1 ? 0.90f : 1.0f) : (i == 0 ? 1.0f : i == 1 ? 0.72f : 0.36f);
            float wn = lit[i] + wg * (pane * lit_room * night * 1.20f);
            rgb[i] = lerpf(rgb[i], lerpf(wd, wn, night), is_win);
        }
    }
    if (is_em > 0.01f) {
        for (int i = 0; i < 3; ++i) {
            float c = (i == 0 ? cr : i == 1 ? cg : cb) * tex[i] * (1.0f + 0.35f * night);
            rgb[i] = lerpf(rgb[i], c, is_em);
        }
    }
    if (is_unlit > 0.01f) {
        for (int i = 0; i < 3; ++i) {
            float c = (i == 0 ? cr : i == 1 ? cg : cb) * tex[i];
            rgb[i] = lerpf(rgb[i], c, is_unlit);
        }
    }

    float fog_d = std::max(0.0f, dist - pc.fog_color[3]) * pc.sun_color_fog[3];
    float height_atten = expf(-std::max(0.0f, py) * 0.06f);
    float fog_t = clampf((1.0f - expf(-fog_d * fog_d * 0.85f)) * height_atten, 0.0f, 0.62f);
    fog_t *= (1.0f - is_unlit * 0.88f) * (1.0f - is_em * 0.45f);
    for (int i = 0; i < 3; ++i) out[i] = lerpf(rgb[i], pc.fog_color[i], fog_t);

    float out_a = lerpf(ca, ca * tex[3], is_unlit);
    if (ca >= 0.95f && (is_win > 0.5f || is_water > 0.5f)) out_a = 1.0f;
    out[3] = out_a;
}

static void draw_world_tris(const std::vector<WorldVertex> &verts, const WorldPush &pc, bool translucent) {
    const float *m = pc.view_proj;
    auto xform = [&](const WorldVertex &v, float &cx, float &cy, float &cz, float &cw) {
        cx = m[0] * v.x + m[4] * v.y + m[8] * v.z + m[12];
        cy = m[1] * v.x + m[5] * v.y + m[9] * v.z + m[13];
        cz = m[2] * v.x + m[6] * v.y + m[10] * v.z + m[14];
        cw = m[3] * v.x + m[7] * v.y + m[11] * v.z + m[15];
    };

    for (size_t i = 0; i + 2 < verts.size(); i += 3) {
        const WorldVertex &v0 = verts[i], &v1 = verts[i + 1], &v2 = verts[i + 2];
        float c0[4], c1[4], c2[4];
        xform(v0, c0[0], c0[1], c0[2], c0[3]);
        xform(v1, c1[0], c1[1], c1[2], c1[3]);
        xform(v2, c2[0], c2[1], c2[2], c2[3]);
        if (c0[3] <= 0.5f || c1[3] <= 0.5f || c2[3] <= 0.5f) continue;

        float iw0 = 1.0f / c0[3], iw1 = 1.0f / c1[3], iw2 = 1.0f / c2[3];
        float sx0 = (c0[0] * iw0 * 0.5f + 0.5f) * W, sy0 = (0.5f - c0[1] * iw0 * 0.5f) * H, sz0 = c0[2] * iw0;
        float sx1 = (c1[0] * iw1 * 0.5f + 0.5f) * W, sy1 = (0.5f - c1[1] * iw1 * 0.5f) * H, sz1 = c1[2] * iw1;
        float sx2 = (c2[0] * iw2 * 0.5f + 0.5f) * W, sy2 = (0.5f - c2[1] * iw2 * 0.5f) * H, sz2 = c2[2] * iw2;

        float area = (sx1 - sx0) * (sy2 - sy0) - (sy1 - sy0) * (sx2 - sx0);
        // Screen-space Y is flipped: CCW in clip space has negative area in screen pixels
        if (!translucent && area >= 0.0f) continue;
        if (fabsf(area) < 0.01f) continue;
        float inv_a = 1.0f / area;

        int x0 = std::max(0, (int)floorf(std::min({ sx0, sx1, sx2 })));
        int x1 = std::min(W - 1, (int)ceilf(std::max({ sx0, sx1, sx2 })));
        int y0 = std::max(0, (int)floorf(std::min({ sy0, sy1, sy2 })));
        int y1 = std::min(H - 1, (int)ceilf(std::max({ sy0, sy1, sy2 })));
        if (x0 > x1 || y0 > y1) continue;

        for (int y = y0; y <= y1; ++y) {
            float py = (float)y + 0.5f;
            for (int x = x0; x <= x1; ++x) {
                float px = (float)x + 0.5f;
                float b0 = ((sx1 - px) * (sy2 - py) - (sy1 - py) * (sx2 - px)) * inv_a;
                float b1 = ((sx2 - px) * (sy0 - py) - (sy2 - py) * (sx0 - px)) * inv_a;
                float b2 = 1.0f - b0 - b1;
                if (b0 < -0.0005f || b1 < -0.0005f || b2 < -0.0005f) continue;

                float z = b0 * sz0 + b1 * sz1 + b2 * sz2;
                if (z < 0.0f || z > g_zb[y * W + x]) continue;

                // Perspective-correct interpolation
                float pw = b0 * iw0 + b1 * iw1 + b2 * iw2;
                float k0 = (b0 * iw0) / pw, k1 = (b1 * iw1) / pw, k2 = (b2 * iw2) / pw;
                auto interp = [&](float a, float b, float c) { return k0 * a + k1 * b + k2 * c; };

                float out[4];
                shade_world_frag(pc,
                    interp(v0.x, v1.x, v2.x), interp(v0.y, v1.y, v2.y), interp(v0.z, v1.z, v2.z),
                    interp(v0.nx, v1.nx, v2.nx), interp(v0.ny, v1.ny, v2.ny), interp(v0.nz, v1.nz, v2.nz),
                    v0.mat,
                    interp(v0.r, v1.r, v2.r), interp(v0.g, v1.g, v2.g), interp(v0.b, v1.b, v2.b), interp(v0.a, v1.a, v2.a),
                    interp(v0.u, v1.u, v2.u), interp(v0.v, v1.v, v2.v), out);

                if (translucent) {
                    blend_pixel(x, y, out[0], out[1], out[2], out[3]);
                } else {
                    g_zb[y * W + x] = z;
                    g_fb[y * W + x] = pack_rgb(out[0], out[1], out[2]);
                }
            }
        }
    }
}

static void draw_ui(const UiDrawList &dl) {
    for (const UiBatch &b : dl.batches) {
        for (uint32_t i = 0; i + 2 < b.vertex_count; i += 3) {
            const UiVertex &v0 = dl.verts[b.first_vertex + i];
            const UiVertex &v1 = dl.verts[b.first_vertex + i + 1];
            const UiVertex &v2 = dl.verts[b.first_vertex + i + 2];
            float area = (v1.x - v0.x) * (v2.y - v0.y) - (v1.y - v0.y) * (v2.x - v0.x);
            if (fabsf(area) < 0.001f) continue;
            float inv_a = 1.0f / area;
            int x0 = std::max(0, (int)floorf(std::min({ v0.x, v1.x, v2.x })));
            int x1 = std::min(W - 1, (int)ceilf(std::max({ v0.x, v1.x, v2.x })));
            int y0 = std::max(0, (int)floorf(std::min({ v0.y, v1.y, v2.y })));
            int y1 = std::min(H - 1, (int)ceilf(std::max({ v0.y, v1.y, v2.y })));
            for (int y = y0; y <= y1; ++y) {
                float py = (float)y + 0.5f;
                for (int x = x0; x <= x1; ++x) {
                    float px = (float)x + 0.5f;
                    float b0 = ((v1.x - px) * (v2.y - py) - (v1.y - py) * (v2.x - px)) * inv_a;
                    float b1 = ((v2.x - px) * (v0.y - py) - (v2.y - py) * (v0.x - px)) * inv_a;
                    float b2 = 1.0f - b0 - b1;
                    if (b0 < -0.0005f || b1 < -0.0005f || b2 < -0.0005f) continue;
                    float u = b0 * v0.u + b1 * v1.u + b2 * v2.u;
                    float v = b0 * v0.v + b1 * v1.v + b2 * v2.v;
                    float tex[4] = { 1, 1, 1, 1 };
                    switch (b.tex) {
                    case UITEX_FONT:    sample_r8(FONT_ATLAS_PIXELS, FONT_ATLAS_W, FONT_ATLAS_H, u, v, tex); break;
                    case UITEX_ROUND:   sample_argb(g_round_tex.data(), ROUND_TEX_SIZE, ROUND_TEX_SIZE, u, v, tex, true); break;
                    case UITEX_ICONS:   sample_argb(g_icon_tex.data(), ICON_ATLAS_W, ICON_ATLAS_H, u, v, tex, true); break;
                    case UITEX_MINIMAP: sample_argb(g_minimap.data(), WORLD_W, WORLD_H, u, v, tex, false); break;
                    default: break;
                    }
                    float cr = b0 * v0.r + b1 * v1.r + b2 * v2.r;
                    float cg = b0 * v0.g + b1 * v1.g + b2 * v2.g;
                    float cb = b0 * v0.b + b1 * v1.b + b2 * v2.b;
                    float ca = b0 * v0.a + b1 * v1.a + b2 * v2.a;
                    blend_pixel(x, y, cr * tex[0], cg * tex[1], cb * tex[2], ca * tex[3]);
                }
            }
        }
    }
}

static void save_ppm(const char *path, const uint32_t *pix, int w, int h) {
    FILE *f = fopen(path, "wb");
    if (!f) return;
    fprintf(f, "P6\n%d %d\n255\n", w, h);
    std::vector<uint8_t> rgb((size_t)w * 3);
    for (int y = 0; y < h; ++y) {
        for (int x = 0; x < w; ++x) {
            uint32_t c = pix[y * w + x];
            rgb[x * 3 + 0] = (uint8_t)((c >> 16) & 0xFF);
            rgb[x * 3 + 1] = (uint8_t)((c >> 8) & 0xFF);
            rgb[x * 3 + 2] = (uint8_t)(c & 0xFF);
        }
        fwrite(rgb.data(), 1, rgb.size(), f);
    }
    fclose(f);
    printf("wrote %s (%dx%d)\n", path, w, h);
}

static void render_shot(App &app, const char *path, bool with_ui = true) {
    float eye[3]; SkyParams sky; WorldPush wp;
    app.compute_camera((float)W / (float)H, eye, sky, wp);
    draw_sky(sky);
    std::fill(g_shadow_zb.begin(), g_shadow_zb.end(), 1.0f);

    std::vector<WorldVertex> chunk_meshes[CHUNK_COUNT];
    for (int cy = 0; cy < CHUNKS_Y; ++cy) {
        for (int cx = 0; cx < CHUNKS_X; ++cx) {
            int idx = cy * CHUNKS_X + cx;
            build_chunk_mesh(*app.sim, cx, cy, chunk_meshes[idx]);
            draw_shadow_tris(chunk_meshes[idx], wp);
        }
    }

    DynamicSceneParams dp{};
    dp.time_sec = app.ui.time_sec;
    dp.night_factor = wp.sun_dir_night[3];
    dp.cam_x = eye[0]; dp.cam_y = eye[1]; dp.cam_z = eye[2];
    dp.overlay = app.ui.overlay;
    dp.cursor = { app.ui.screen == SCR_PLAYING, app.ui.cursor_x, app.ui.cursor_y, ui_tool_size(app.ui.tool_idx), app.ui.cursor_valid, app.ui.time_sec };
    dp.particles = &app.particles;

    std::vector<WorldVertex> dyn_opaque, dyn_trans;
    build_dynamic_meshes(*app.sim, dp, dyn_opaque, dyn_trans);
    draw_shadow_tris(dyn_opaque, wp);

    for (int i = 0; i < CHUNK_COUNT; ++i) {
        draw_world_tris(chunk_meshes[i], wp, false);
    }
    draw_world_tris(dyn_opaque, wp, false);
    draw_world_tris(dyn_trans, wp, true);

    // Mirror Patch C directional FXAA + sRGB-safe ACES Filmic post-pass before crisp UI
    static std::vector<uint32_t> src_fb(W * H);
    src_fb = g_fb;
    auto samp_lin = [&](float u, float v, float out_rgb[3]) {
        float fx = clampf(u, 0.0f, 0.9999f) * (W - 1), fy = clampf(v, 0.0f, 0.9999f) * (H - 1);
        int x0 = (int)fx, y0 = (int)fy, x1 = std::min(W - 1, x0 + 1), y1 = std::min(H - 1, y0 + 1);
        float tx = fx - x0, ty = fy - y0;
        for (int ch = 0; ch < 3; ++ch) {
            int sh = (ch == 0) ? 16 : (ch == 1) ? 8 : 0;
            float a = lerpf(((src_fb[y0 * W + x0] >> sh) & 0xFF) / 255.0f, ((src_fb[y0 * W + x1] >> sh) & 0xFF) / 255.0f, tx);
            float b = lerpf(((src_fb[y1 * W + x0] >> sh) & 0xFF) / 255.0f, ((src_fb[y1 * W + x1] >> sh) & 0xFF) / 255.0f, tx);
            out_rgb[ch] = lerpf(a, b, ty);
        }
    };
    auto luma = [](const float c[3]) { return 0.299f * c[0] + 0.587f * c[1] + 0.114f * c[2]; };
    const float inv_w = 1.0f / (float)W, inv_h = 1.0f / (float)H;
    for (int y = 0; y < H; ++y) {
        float v = ((float)y + 0.5f) * inv_h;
        for (int x = 0; x < W; ++x) {
            float u = ((float)x + 0.5f) * inv_w;
            float m[3], nw[3], ne[3], sw[3], se[3], a[3], b[3], c1[3], c2[3];
            samp_lin(u, v, m);
            samp_lin(u - inv_w, v - inv_h, nw);
            samp_lin(u + inv_w, v - inv_h, ne);
            samp_lin(u - inv_w, v + inv_h, sw);
            samp_lin(u + inv_w, v + inv_h, se);
            float lm = luma(m), lnw = luma(nw), lne = luma(ne), lsw = luma(sw), lse = luma(se);
            float lmin = std::min({ lm, lnw, lne, lsw, lse });
            float lmax = std::max({ lm, lnw, lne, lsw, lse });
            float lrange = lmax - lmin;
            float dx = -((lnw + lne) - (lsw + lse));
            float dy =  ((lnw + lsw) - (lne + lse));
            float red = std::max((lnw + lne + lsw + lse) * 0.03125f, 0.0078125f);
            float rcp = 1.0f / (std::min(fabsf(dx), fabsf(dy)) + red);
            dx = clampf(dx * rcp, -3.0f, 3.0f) * inv_w;
            dy = clampf(dy * rcp, -3.0f, 3.0f) * inv_h;
            samp_lin(u + dx * (1.0f / 3.0f - 0.5f), v + dy * (1.0f / 3.0f - 0.5f), c1);
            samp_lin(u + dx * (2.0f / 3.0f - 0.5f), v + dy * (2.0f / 3.0f - 0.5f), c2);
            for (int k = 0; k < 3; ++k) a[k] = 0.5f * (c1[k] + c2[k]);
            samp_lin(u - dx * 0.5f, v - dy * 0.5f, c1);
            samp_lin(u + dx * 0.5f, v + dy * 0.5f, c2);
            for (int k = 0; k < 3; ++k) b[k] = a[k] * 0.5f + 0.25f * (c1[k] + c2[k]);
            float lb = luma(b);
            float em = clampf((lrange - 0.06f) * 8.0f, 0.0f, 1.0f) * 0.85f;
            float out_c[3];
            for (int k = 0; k < 3; ++k) {
                float fc = (lb >= lmin && lb <= lmax) ? b[k] : a[k];
                float aa = lerpf(m[k], fc, em);
                float lin = aa * aa * 1.32f;
                float aces = (lin * (2.51f * lin + 0.03f)) / (lin * (2.43f * lin + 0.59f) + 0.14f);
                out_c[k] = lerpf(aa, sqrtf(clampf(aces, 0.0f, 1.0f)), 0.55f);
            }
            float lv = luma(out_c);
            for (int k = 0; k < 3; ++k) out_c[k] = clampf(lerpf(lv, out_c[k], 1.04f), 0.0f, 1.0f);
            g_fb[y * W + x] = pack_rgb(out_c[0], out_c[1], out_c[2]);
        }
    }

    if (with_ui) {
        build_minimap_pixels(*app.sim, app.ui.overlay, g_minimap.data());
        UiDrawList dl;
        build_ui(*app.sim, app.ui, dl);
        draw_ui(dl);
    }

    save_ppm(path, g_fb.data(), W, H);
}

int main() {
    // Load REAL CC0 photographic albedo + normal map atlases generated by tools/build_photo_atlas.py!
    FILE *fa = fopen("assets_src/atlas_albedo_rgba.bin", "rb");
    if (fa) {
        std::vector<uint8_t> rgba(PREVIEW_ATLAS_SZ * PREVIEW_ATLAS_SZ * 4);
        if (fread(rgba.data(), 1, rgba.size(), fa) == rgba.size()) {
            for (int i = 0; i < PREVIEW_ATLAS_SZ * PREVIEW_ATLAS_SZ; ++i) {
                g_world_atlas[i] = ((uint32_t)rgba[i * 4 + 3] << 24) | ((uint32_t)rgba[i * 4 + 0] << 16) |
                                   ((uint32_t)rgba[i * 4 + 1] << 8) | (uint32_t)rgba[i * 4 + 2];
            }
        }
        fclose(fa);
    }
    FILE *fn = fopen("assets_src/atlas_normal_rgb.bin", "rb");
    if (fn) {
        (void)fread(g_normal_atlas.data(), 1, g_normal_atlas.size(), fn);
        fclose(fn);
    }
    generate_rounded_box(g_round_tex.data());
    generate_icon_atlas(g_icon_tex.data());
    save_ppm("/tmp/atlas_icons.ppm", g_icon_tex.data(), ICON_ATLAS_W, ICON_ATLAS_H);

    App app;
    app.init(LANG_IT, "/tmp/m360_saves");

    // 1. Title screen over Kyoto at golden sunset!
    app.cam_tx = 58.0f; app.cam_tz = 48.0f;
    app.cam_yaw = 0.42f; app.cam_pitch = 0.46f; app.cam_dist = 27.0f;
    app.day_phase = 0.50f;
    app.ui.screen = SCR_TITLE;
    render_shot(app, "/tmp/shot_title_sunset.ppm");

    // 2. Gameplay Diorama 3D over Kyoto in bright crisp daylight!
    app.load_classic_city(0); // Kyoto
    for (int t = 0; t < 20; ++t) app.sim->simTick();
    app.cam_tx = 56.0f; app.cam_tz = 50.0f;
    app.cam_yaw = 0.35f; app.cam_pitch = 0.62f; app.cam_dist = 24.0f;
    app.day_phase = 0.24f;
    app.ui.time_preset = TIME_DAY;
    app.ui.cursor_x = 56; app.ui.cursor_y = 50; app.ui.tool_idx = TOOL_RESIDENTIAL;
    app.ui.cam_target_x = 56; app.ui.cam_target_z = 50; app.ui.cam_zoom = 24.0f;
    app.set_ticker(loc_message(LANG_IT, 37), false, 5.0f);
    spawn_burst_particles(app.particles, 54.0f, 49.0f, 3, 0, 8);
    render_shot(app, "/tmp/shot_play_day.ppm", true);
    // 2b. Clean UI-free aerial drone photography acceptance shot!
    app.ui.screen = SCR_TITLE;
    app.cam_pitch = 0.44f; app.cam_dist = 26.0f; app.day_phase = 0.28f;
    render_shot(app, "/tmp/shot_aerial_noui.ppm", false);
    app.ui.screen = SCR_PLAYING;

    // 3. Night skyline over Yokohama / Kyoto with glowing windows!
    app.load_classic_city(2); // Yokohama
    for (int t = 0; t < 20; ++t) app.sim->simTick();
    app.cam_tx = 60.0f; app.cam_tz = 48.0f;
    app.cam_yaw = 0.55f; app.cam_pitch = 0.48f; app.cam_dist = 26.0f;
    app.day_phase = 0.78f;
    app.ui.time_preset = TIME_NIGHT;
    app.ui.ticker_timer = 0.0f;
    app.ui.tool_idx = TOOL_COMMERCIAL;
    app.ui.cursor_x = 60; app.ui.cursor_y = 48;
    app.ui.cam_target_x = 60; app.ui.cam_target_z = 48; app.ui.cam_zoom = 26.0f;
    render_shot(app, "/tmp/shot_play_night.ppm");

    // 4. Overlay heatmap + Category Drawer!
    app.ui.overlay = OVL_POWER;
    app.ui.drawer_open = true;
    app.ui.drawer_cat = 0;
    app.ui.drawer_item = 1;
    app.day_phase = 0.24f;
    app.ui.time_preset = TIME_DAY;
    render_shot(app, "/tmp/shot_overlay_drawer.ppm");

    // 5. Evaluation + Graphs view!
    app.ui.drawer_open = false;
    app.ui.overlay = OVL_NONE;
    app.sim->cityEvaluation();
    app.ui.screen = SCR_EVAL;
    render_shot(app, "/tmp/shot_eval.ppm");

    app.ui.screen = SCR_GRAPHS;
    render_shot(app, "/tmp/shot_graphs.ppm");

    app.shutdown();
    return 0;
}
