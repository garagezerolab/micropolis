#include "textures.h"
#include <math.h>
#include <string.h>

static inline uint32_t pack_argb(int a, int r, int g, int b) {
    if (a < 0) a = 0;
    if (a > 255) a = 255;
    if (r < 0) r = 0;
    if (r > 255) r = 255;
    if (g < 0) g = 0;
    if (g > 255) g = 255;
    if (b < 0) b = 0;
    if (b > 255) b = 255;
    return ((uint32_t)a << 24) | ((uint32_t)r << 16) | ((uint32_t)g << 8) | (uint32_t)b;
}

static inline float hash2(int x, int y, int seed) {
    uint32_t h = (uint32_t)(x * 374761393 + y * 668265263 + seed * 1442695041);
    h = (h ^ (h >> 13)) * 1274126177u;
    h = h ^ (h >> 16);
    return (float)(h & 0xFFFFu) / 65535.0f;
}

static inline float value_noise(float x, float y, int period, int seed) {
    int ix = (int)floorf(x);
    int iy = (int)floorf(y);
    float fx = x - (float)ix;
    float fy = y - (float)iy;
    fx = fx * fx * (3.0f - 2.0f * fx);
    fy = fy * fy * (3.0f - 2.0f * fy);
    int x0 = ((ix % period) + period) % period;
    int y0 = ((iy % period) + period) % period;
    int x1 = (x0 + 1) % period;
    int y1 = (y0 + 1) % period;
    float a = hash2(x0, y0, seed);
    float b = hash2(x1, y0, seed);
    float c = hash2(x0, y1, seed);
    float d = hash2(x1, y1, seed);
    return (a + (b - a) * fx) + ((c + (d - c) * fx) - (a + (b - a) * fx)) * fy;
}

static inline float fbm_tileable(float u, float v, int base_freq, int seed) {
    float n = 0.0f;
    n += value_noise(u * base_freq, v * base_freq, base_freq, seed) * 0.55f;
    n += value_noise(u * base_freq * 2, v * base_freq * 2, base_freq * 2, seed + 17) * 0.30f;
    n += value_noise(u * base_freq * 4, v * base_freq * 4, base_freq * 4, seed + 53) * 0.15f;
    return n;
}

void generate_world_atlas(uint32_t *dst) {
    const int CS = WORLD_ATLAS_SIZE / WORLD_ATLAS_GRID; // 128

    for (int cell = 0; cell < 16; ++cell) {
        int ox = (cell & 3) * CS;
        int oy = (cell >> 2) * CS;

        for (int ly = 0; ly < CS; ++ly) {
            float v = (float)ly / (float)(CS - 1);
            for (int lx = 0; lx < CS; ++lx) {
                float u = (float)lx / (float)(CS - 1);
                int a = 255, r = 255, g = 255, b = 255;

                switch (cell) {
                case CELL_WHITE: {
                    // Subtle architectural concrete/plaster texture (prevents sterile flat slabs)
                    float n = fbm_tileable(u, v, 8, 1);
                    float sp = hash2(lx, ly, 2);
                    int c = 230 + (int)((n - 0.5f) * 26.0f + (sp - 0.5f) * 10.0f);
                    r = g = b = c;
                    break;
                }
                case CELL_GRASS: {
                    float n1 = fbm_tileable(u, v, 6, 3);
                    float n2 = value_noise(u * 32.0f, v * 32.0f, 32, 9);
                    float k = 0.80f + n1 * 0.24f + (n2 - 0.5f) * 0.10f;
                    r = (int)(228.0f * k);
                    g = (int)(242.0f * k);
                    b = (int)(220.0f * k);
                    break;
                }
                case CELL_SAND: {
                    float n1 = fbm_tileable(u, v, 8, 11);
                    float sp = hash2(lx, ly, 12);
                    int v8 = 225 + (int)((n1 - 0.5f) * 34.0f) + (sp > 0.94f ? -22 : 0);
                    r = v8;
                    g = v8 - 6;
                    b = v8 - 18;
                    break;
                }
                case CELL_FOLIAGE: {
                    float n1 = fbm_tileable(u, v, 8, 21);
                    float n2 = value_noise(u * 24.0f, v * 24.0f, 24, 22);
                    float k = 0.62f + n1 * 0.34f + n2 * 0.16f;
                    r = (int)(182.0f * k);
                    g = (int)(218.0f * k);
                    b = (int)(172.0f * k);
                    break;
                }
                case CELL_ASPHALT: {
                    float n1 = fbm_tileable(u, v, 8, 31);
                    float gr = hash2(lx, ly, 32);
                    int v8 = 212 + (int)((n1 - 0.5f) * 30.0f + (gr - 0.5f) * 28.0f);
                    r = v8;
                    g = v8 + 2;
                    b = v8 + 6;
                    break;
                }
                case CELL_BRICK: {
                    int row = ly / 16;
                    int off = (row & 1) * 16;
                    int bx = (lx + off) % 32;
                    int by = ly % 16;
                    bool mortar = (bx < 2 || by < 2);
                    float n = hash2((lx + off) / 32, row, 41);
                    if (mortar) {
                        r = g = b = 192;
                    } else {
                        int shade = 210 + (int)((n - 0.5f) * 44.0f);
                        r = shade + 10;
                        g = shade - 4;
                        b = shade - 10;
                    }
                    break;
                }
                case CELL_SHINGLE: {
                    int row = ly / 16;
                    int off = (row & 1) * 16;
                    int sx = (lx + off) % 32;
                    int sy = ly % 16;
                    float n = hash2((lx + off) / 32, row, 51);
                    int shade = 205 + (int)((n - 0.5f) * 34.0f);
                    if (sy < 2) shade -= 45;
                    else if (sx < 1) shade -= 25;
                    else shade += (sy * 2);
                    r = shade;
                    g = shade - 4;
                    b = shade - 6;
                    break;
                }
                case CELL_METAL: {
                    // Seamless corrugated steel panels (removed harsh mid-cell horizontal line!)
                    float rib = sinf(u * 6.2831853f * 14.0f);
                    float n = fbm_tileable(u, v, 8, 61);
                    float seam = (ly == 0 || ly == 1) ? -14.0f : 0.0f;
                    int v8 = 198 + (int)(rib * 20.0f + (n - 0.5f) * 20.0f + seam);
                    r = v8 - 2;
                    g = v8 + 2;
                    b = v8 + 8;
                    break;
                }
                case CELL_WIN_RES: {
                    // Cozy house stucco with recessed shuttered windows (alpha < 100 = pane)
                    float n = fbm_tileable(u, v, 8, 71);
                    int wall = 232 + (int)((n - 0.5f) * 20.0f);
                    int gx = lx % 64;
                    int gy = ly % 64;
                    bool in_win = (gx >= 18 && gx <= 45 && gy >= 16 && gy <= 46);
                    bool frame = (gx >= 15 && gx <= 48 && gy >= 13 && gy <= 49) && !in_win;
                    bool mullion = (gx >= 31 && gx <= 32) || (gy >= 30 && gy <= 31);
                    if (in_win && !mullion) {
                        r = 95; g = 115; b = 138; a = 45;
                    } else if (frame || (in_win && mullion)) {
                        r = 240; g = 238; b = 232; a = 255;
                    } else {
                        r = wall; g = wall - 2; b = wall - 6; a = 255;
                    }
                    break;
                }
                case CELL_WIN_COM: {
                    // Rich 8x8 skyscraper curtain wall: anodized spandrels, varied tinted glass, subtle vertical sky reflection
                    int gx = lx % 16;
                    int gy = ly % 16;
                    bool floor_band = (gy < 3 || gy == 15);
                    bool mullion = (gx < 2 || gx == 15);
                    float room = hash2(lx / 16, ly / 16, 82);
                    if (floor_band) {
                        r = 166; g = 176; b = 192; a = 255;
                    } else if (mullion) {
                        r = 188; g = 196; b = 208; a = 255;
                    } else {
                        int grad = (14 - gy) * 3;
                        int tint = 70 + (int)(room * 48.0f) + grad;
                        r = tint; g = tint + 24; b = tint + 50; a = 26;
                    }
                    break;
                }
                case CELL_WIN_APT: {
                    // Crisp 8x8 apartment facade with concrete slab bands, sill shadow, recessed dark windows
                    int gx = lx % 16;
                    int gy = ly % 16;
                    bool band = (gy < 4 || gy >= 14);
                    bool post = (gx < 2 || gx >= 14);
                    if (band) {
                        int c = (gy == 3) ? 168 : (gy < 2 ? 198 : 226);
                        r = c; g = c - 3; b = c - 6; a = 255;
                    } else if (post) {
                        float wn = hash2(lx / 16, ly / 16, 84);
                        int c = 208 + (int)((wn - 0.5f) * 16.0f);
                        r = c; g = c - 4; b = c - 8; a = 255;
                    } else {
                        float room = hash2(lx / 16, ly / 16, 85);
                        int grad = (14 - gy) * 2;
                        int tint = 72 + (int)(room * 34.0f) + grad;
                        r = tint; g = tint + 16; b = tint + 34; a = 34;
                    }
                    break;
                }
                case CELL_WIN_IND: {
                    // Factory concrete + clerestory ribbon windows (4 rows)
                    float n = fbm_tileable(u, v, 8, 91);
                    int gy = ly % 32;
                    int gx = lx % 16;
                    if (gy >= 8 && gy <= 18 && gx >= 2 && gx <= 13) {
                        r = 92; g = 108; b = 122; a = 45;
                    } else if (gy >= 6 && gy <= 20 && (gx < 2 || gx > 13)) {
                        r = 185; g = 190; b = 196; a = 255;
                    } else {
                        int c = 214 + (int)((n - 0.5f) * 24.0f);
                        r = c; g = c; b = c - 2; a = 255;
                    }
                    break;
                }
                case CELL_WATER: {
                    float n1 = fbm_tileable(u, v, 6, 101);
                    float n2 = fbm_tileable(u + 0.35f, v + 0.61f, 8, 107);
                    float caustic = 1.0f - fabsf(n1 - n2) * 3.2f;
                    if (caustic < 0.0f) caustic = 0.0f;
                    int c = 210 + (int)(caustic * 45.0f);
                    r = c - 8; g = c; b = c + 12;
                    break;
                }
                case CELL_PUFF: {
                    float dx = (u - 0.5f) * 2.0f;
                    float dy = (v - 0.5f) * 2.0f;
                    float d = sqrtf(dx * dx + dy * dy);
                    float alpha = 1.0f - d;
                    if (alpha < 0.0f) alpha = 0.0f;
                    alpha = alpha * alpha * (3.0f - 2.0f * alpha);
                    r = g = b = 255;
                    a = (int)(alpha * 255.0f);
                    break;
                }
                case CELL_PITCH: {
                    // Mowed football/stadium pitch stripes with inset white lines (no edge bleed border!)
                    bool stripe = ((lx / 16) & 1) != 0;
                    r = stripe ? 54 : 68;
                    g = stripe ? 156 : 178;
                    b = stripe ? 60 : 70;
                    bool border = ((lx >= 10 && lx <= 12) || (lx >= CS - 13 && lx <= CS - 11)) && (ly >= 10 && ly <= CS - 11);
                    bool border_h = ((ly >= 10 && ly <= 12) || (ly >= CS - 13 && ly <= CS - 11)) && (lx >= 10 && lx <= CS - 11);
                    bool mid = (abs(lx - CS / 2) <= 1) && (ly >= 10 && ly <= CS - 11);
                    float dx = (float)(lx - CS / 2);
                    float dy = (float)(ly - CS / 2);
                    float rd = sqrtf(dx * dx + dy * dy);
                    bool circle = (rd >= 15.0f && rd <= 17.5f);
                    if (border || border_h || mid || circle) {
                        r = 238; g = 242; b = 236;
                    }
                    break;
                }
                case CELL_GRAVEL: {
                    float n = hash2(lx, ly, 121);
                    float n2 = value_noise(u * 32.0f, v * 32.0f, 32, 122);
                    int v8 = 186 + (int)((n - 0.5f) * 60.0f + (n2 - 0.5f) * 26.0f);
                    r = v8; g = v8 - 2; b = v8 - 6;
                    break;
                }
                }

                dst[(oy + ly) * WORLD_ATLAS_SIZE + (ox + lx)] = pack_argb(a, r, g, b);
            }
        }
    }
}

void downsample_world_atlas_mip(const uint32_t *src, uint32_t src_size, uint32_t *dst) {
    const uint32_t dst_size = src_size >> 1;
    const uint32_t src_cs = src_size / WORLD_ATLAS_GRID;
    const uint32_t dst_cs = dst_size / WORLD_ATLAS_GRID;

    for (uint32_t cy = 0; cy < WORLD_ATLAS_GRID; ++cy) {
        for (uint32_t cx = 0; cx < WORLD_ATLAS_GRID; ++cx) {
            const uint32_t sox = cx * src_cs, soy = cy * src_cs;
            const uint32_t dox = cx * dst_cs, doy = cy * dst_cs;
            for (uint32_t ly = 0; ly < dst_cs; ++ly) {
                for (uint32_t lx = 0; lx < dst_cs; ++lx) {
                    uint32_t acc_a = 0, acc_r = 0, acc_g = 0, acc_b = 0;
                    for (uint32_t dy = 0; dy < 2; ++dy) {
                        for (uint32_t dx = 0; dx < 2; ++dx) {
                            uint32_t sx = lx * 2u + dx;
                            uint32_t sy = ly * 2u + dy;
                            if (sx >= src_cs) sx = src_cs - 1u;
                            if (sy >= src_cs) sy = src_cs - 1u;
                            uint32_t p = src[(soy + sy) * src_size + (sox + sx)];
                            acc_a += (p >> 24) & 0xFFu;
                            acc_r += (p >> 16) & 0xFFu;
                            acc_g += (p >> 8) & 0xFFu;
                            acc_b += p & 0xFFu;
                        }
                    }
                    dst[(doy + ly) * dst_size + (dox + lx)] =
                        pack_argb((int)((acc_a + 2u) >> 2), (int)((acc_r + 2u) >> 2),
                                  (int)((acc_g + 2u) >> 2), (int)((acc_b + 2u) >> 2));
                }
            }
        }
    }
}

void generate_rounded_box(uint32_t *dst) {
    const float sz = (float)ROUND_TEX_SIZE;
    const float radius = 14.0f;
    const float half = sz * 0.5f;
    for (int y = 0; y < (int)ROUND_TEX_SIZE; ++y) {
        for (int x = 0; x < (int)ROUND_TEX_SIZE; ++x) {
            float dx = fabsf((float)x + 0.5f - half) - (half - radius - 1.0f);
            float dy = fabsf((float)y + 0.5f - half) - (half - radius - 1.0f);
            if (dx < 0.0f) dx = 0.0f;
            if (dy < 0.0f) dy = 0.0f;
            float dist = sqrtf(dx * dx + dy * dy) - radius;
            float cov = 0.5f - dist;
            if (cov < 0.0f) cov = 0.0f;
            if (cov > 1.0f) cov = 1.0f;
            dst[y * ROUND_TEX_SIZE + x] = pack_argb((int)(cov * 255.0f), 255, 255, 255);
        }
    }
}

// Helper drawing primitives for crisp 48x48 tool icons
static void icon_blend(uint32_t *buf, int ix, int x, int y, uint32_t col, float cov) {
    if (x < 0 || x >= (int)ICON_SIZE || y < 0 || y >= (int)ICON_SIZE || cov <= 0.0f) return;
    if (cov > 1.0f) cov = 1.0f;
    int px = ix * (int)ICON_SIZE + x;
    int py = y;
    uint32_t dst = buf[py * ICON_ATLAS_W + px];
    float da = (float)((dst >> 24) & 0xFF) / 255.0f;
    float dr = (float)((dst >> 16) & 0xFF);
    float dg = (float)((dst >> 8) & 0xFF);
    float db = (float)(dst & 0xFF);

    float sa = ((float)((col >> 24) & 0xFF) / 255.0f) * cov;
    float sr = (float)((col >> 16) & 0xFF);
    float sg = (float)((col >> 8) & 0xFF);
    float sb = (float)(col & 0xFF);

    float oa = sa + da * (1.0f - sa);
    if (oa < 0.001f) return;
    float or_ = (sr * sa + dr * da * (1.0f - sa)) / oa;
    float og = (sg * sa + dg * da * (1.0f - sa)) / oa;
    float ob = (sb * sa + db * da * (1.0f - sa)) / oa;
    buf[py * ICON_ATLAS_W + px] = pack_argb((int)(oa * 255.0f), (int)or_, (int)og, (int)ob);
}

static void ico_rect(uint32_t *b, int i, float x0, float y0, float x1, float y1, uint32_t c) {
    for (int y = (int)floorf(y0 - 1); y <= (int)ceilf(y1 + 1); ++y)
        for (int x = (int)floorf(x0 - 1); x <= (int)ceilf(x1 + 1); ++x) {
            float cx = (float)x + 0.5f, cy = (float)y + 0.5f;
            float dx = fmaxf(x0 - cx, cx - x1);
            float dy = fmaxf(y0 - cy, cy - y1);
            float d = fmaxf(dx, dy);
            icon_blend(b, i, x, y, c, 0.5f - d);
        }
}

static void ico_circle(uint32_t *b, int i, float cx0, float cy0, float rad, uint32_t c) {
    for (int y = (int)floorf(cy0 - rad - 1); y <= (int)ceilf(cy0 + rad + 1); ++y)
        for (int x = (int)floorf(cx0 - rad - 1); x <= (int)ceilf(cx0 + rad + 1); ++x) {
            float dx = (float)x + 0.5f - cx0;
            float dy = (float)y + 0.5f - cy0;
            icon_blend(b, i, x, y, c, rad + 0.5f - sqrtf(dx * dx + dy * dy));
        }
}

static void ico_tri(uint32_t *b, int i, float ax, float ay, float bx, float by, float cx, float cy, uint32_t col) {
    auto edge = [](float x0, float y0, float x1, float y1, float px, float py) {
        return (px - x0) * (y1 - y0) - (py - y0) * (x1 - x0);
    };
    float area = edge(ax, ay, bx, by, cx, cy);
    float s = area < 0 ? -1.0f : 1.0f;
    for (int y = 0; y < (int)ICON_SIZE; ++y)
        for (int x = 0; x < (int)ICON_SIZE; ++x) {
            float px = (float)x + 0.5f, py = (float)y + 0.5f;
            float e0 = edge(ax, ay, bx, by, px, py) * s;
            float e1 = edge(bx, by, cx, cy, px, py) * s;
            float e2 = edge(cx, cy, ax, ay, px, py) * s;
            if (e0 >= 0 && e1 >= 0 && e2 >= 0) icon_blend(b, i, x, y, col, 1.0f);
        }
}

static void ico_line(uint32_t *b, int i, float x0, float y0, float x1, float y1, float thick, uint32_t col) {
    float vx = x1 - x0, vy = y1 - y0;
    float len2 = vx * vx + vy * vy;
    if (len2 < 0.001f) return;
    for (int y = 0; y < (int)ICON_SIZE; ++y)
        for (int x = 0; x < (int)ICON_SIZE; ++x) {
            float px = (float)x + 0.5f, py = (float)y + 0.5f;
            float t = ((px - x0) * vx + (py - y0) * vy) / len2;
            if (t < 0.0f) t = 0.0f;
            if (t > 1.0f) t = 1.0f;
            float dx = px - (x0 + t * vx), dy = py - (y0 + t * vy);
            float d = sqrtf(dx * dx + dy * dy);
            icon_blend(b, i, x, y, col, thick * 0.5f + 0.5f - d);
        }
}

void generate_icon_atlas(uint32_t *dst) {
    memset(dst, 0, (size_t)ICON_ATLAS_W * ICON_ATLAS_H * sizeof(uint32_t));
    // Matches Micropolis EditingTool enum 0..19:
    // 0 Res, 1 Com, 2 Ind, 3 Fire, 4 Police, 5 Query, 6 Wire, 7 Bulldozer, 8 Rail, 9 Road,
    // 10 Stadium, 11 Park, 12 Seaport, 13 Coal, 14 Nuclear, 15 Airport, 16 Network, 17 Water, 18 Land, 19 Forest

    // 0: Residential (cozy green house)
    ico_rect(dst, 0, 12, 22, 36, 40, 0xFFEDE8DC);
    ico_tri(dst, 0, 7, 24, 24, 8, 41, 24, 0xFF42C767);
    ico_rect(dst, 0, 20, 29, 28, 40, 0xFF6B4423);
    ico_rect(dst, 0, 14, 26, 19, 31, 0xFF7FD4FF);
    ico_rect(dst, 0, 29, 26, 34, 31, 0xFF7FD4FF);

    // 1: Commercial (blue glass skyscrapers)
    ico_rect(dst, 1, 8, 18, 22, 41, 0xFF3A8DDE);
    ico_rect(dst, 1, 20, 8, 39, 41, 0xFF56B4FF);
    for (int r = 0; r < 4; ++r) {
        ico_rect(dst, 1, 24, 12 + r * 7, 35, 16 + r * 7, 0xFFD9F2FF);
        if (r > 0) ico_rect(dst, 1, 11, 16 + r * 7, 19, 20 + r * 7, 0xFFBDE3FF);
    }

    // 2: Industrial (amber factory + smokestacks)
    ico_rect(dst, 2, 26, 9, 32, 26, 0xFF8D96A0);
    ico_rect(dst, 2, 34, 12, 40, 26, 0xFF7A838C);
    ico_circle(dst, 2, 29, 6, 3.5f, 0xFFDDE3EA);
    ico_circle(dst, 2, 37, 8, 3.0f, 0xFFCBD2DA);
    ico_rect(dst, 2, 8, 24, 41, 41, 0xFFE5A436);
    ico_tri(dst, 2, 8, 24, 16, 16, 22, 24, 0xFFC98720);
    ico_rect(dst, 2, 12, 30, 18, 36, 0xFF3A414A);
    ico_rect(dst, 2, 22, 30, 28, 36, 0xFF3A414A);
    ico_rect(dst, 2, 32, 30, 38, 36, 0xFF3A414A);

    // 3: Fire Station (red Maltese/badge + garage)
    ico_rect(dst, 3, 9, 18, 39, 41, 0xFFD9413A);
    ico_rect(dst, 3, 7, 14, 41, 19, 0xFFB52822);
    ico_rect(dst, 3, 14, 27, 34, 41, 0xFF2E343D);
    ico_rect(dst, 3, 16, 29, 32, 34, 0xFFEDE8DC);
    ico_circle(dst, 3, 24, 10, 5.0f, 0xFFFF7A2E);
    ico_circle(dst, 3, 24, 10, 2.5f, 0xFFFFE566);

    // 4: Police Station (blue shield)
    ico_tri(dst, 4, 24, 42, 8, 18, 40, 18, 0xFF2B6FD6);
    ico_rect(dst, 4, 8, 10, 40, 21, 0xFF2B6FD6);
    ico_rect(dst, 4, 12, 13, 36, 18, 0xFF72B5FF);
    ico_circle(dst, 4, 24, 26, 6.0f, 0xFFFFD84D);

    // 5: Query (magnifying glass)
    ico_circle(dst, 5, 21, 20, 12.0f, 0xFF78D5FF);
    ico_circle(dst, 5, 21, 20, 8.0f, 0xFF1A2A3B);
    ico_line(dst, 5, 29, 29, 40, 40, 6.0f, 0xFFFFFFFF);
    ico_circle(dst, 5, 18, 17, 2.5f, 0x99FFFFFF);

    // 6: Power Line (yellow lightning bolt)
    ico_tri(dst, 6, 28, 6, 12, 26, 26, 26, 0xFFFFD43B);
    ico_tri(dst, 6, 21, 22, 36, 22, 20, 42, 0xFFFFB21A);

    // 7: Bulldozer (yellow blade + tracks)
    ico_rect(dst, 7, 10, 31, 32, 40, 0xFF3E444D);
    ico_circle(dst, 7, 14, 35, 4.5f, 0xFF262B32);
    ico_circle(dst, 7, 28, 35, 4.5f, 0xFF262B32);
    ico_rect(dst, 7, 12, 21, 30, 32, 0xFFF2BE22);
    ico_rect(dst, 7, 15, 12, 25, 22, 0xFF5FA8E0);
    ico_line(dst, 7, 30, 33, 39, 28, 4.0f, 0xFFD08D10);
    ico_rect(dst, 7, 36, 20, 42, 39, 0xFFC5CCD4);

    // 8: Rail (ties + parallel steel rails)
    for (int k = 0; k < 5; ++k) ico_rect(dst, 8, 9, 9 + k * 7, 39, 13 + k * 7, 0xFF8C6239);
    ico_rect(dst, 8, 14, 6, 18, 42, 0xFFD8E0E8);
    ico_rect(dst, 8, 30, 6, 34, 42, 0xFFD8E0E8);

    // 9: Road (asphalt + yellow dashes)
    ico_rect(dst, 9, 11, 5, 37, 43, 0xFF454B54);
    ico_rect(dst, 9, 9, 5, 12, 43, 0xFFC8CFD6);
    ico_rect(dst, 9, 36, 5, 39, 43, 0xFFC8CFD6);
    ico_rect(dst, 9, 22, 8, 26, 16, 0xFFFFD84D);
    ico_rect(dst, 9, 22, 20, 26, 28, 0xFFFFD84D);
    ico_rect(dst, 9, 22, 32, 26, 40, 0xFFFFD84D);

    // 10: Stadium (oval bowl + bright green pitch)
    ico_circle(dst, 10, 24, 24, 17.5f, 0xFFDDE3EA);
    ico_circle(dst, 10, 24, 24, 12.5f, 0xFF39B54A);
    ico_rect(dst, 10, 23, 12, 25, 36, 0xFFFFFFFF);
    ico_circle(dst, 10, 24, 24, 4.0f, 0xFFFFFFFF);
    ico_circle(dst, 10, 24, 24, 2.5f, 0xFF39B54A);

    // 11: Park (lush tree + fountain pool)
    ico_circle(dst, 11, 24, 24, 17.0f, 0xFF5DC969);
    ico_circle(dst, 11, 24, 24, 9.0f, 0xFF45B3F0);
    ico_circle(dst, 11, 24, 24, 4.0f, 0xFFD6F3FF);
    ico_circle(dst, 11, 13, 13, 5.5f, 0xFF2F8C46);
    ico_circle(dst, 11, 35, 34, 5.5f, 0xFF2F8C46);

    // 12: Seaport (water + ship hull + crane)
    ico_rect(dst, 12, 6, 32, 42, 42, 0xFF2889D4);
    ico_rect(dst, 12, 10, 25, 34, 33, 0xFFD94A38);
    ico_rect(dst, 12, 15, 19, 24, 26, 0xFFF2F5F8);
    ico_line(dst, 12, 36, 32, 36, 10, 3.5f, 0xFFF2B632);
    ico_line(dst, 12, 36, 11, 20, 14, 3.0f, 0xFFF2B632);

    // 13: Coal Power (grey hall + dark chimney + smoke)
    ico_circle(dst, 13, 30, 8, 4.5f, 0xFF8C949E);
    ico_circle(dst, 13, 36, 6, 3.5f, 0xFFACB3BC);
    ico_rect(dst, 13, 27, 11, 34, 32, 0xFF565E68);
    ico_rect(dst, 13, 10, 24, 38, 40, 0xFF707882);
    ico_rect(dst, 13, 14, 30, 22, 37, 0xFFFFB02E);

    // 14: Nuclear Power (cooling tower + bright cyan glow)
    ico_rect(dst, 14, 14, 16, 34, 38, 0xFFCFD6DE);
    ico_circle(dst, 14, 24, 16, 9.0f, 0xFF7AE8FF);
    ico_circle(dst, 14, 24, 10, 6.0f, 0xFFEAFBFF);
    ico_circle(dst, 14, 24, 28, 6.0f, 0xFF39D95C);

    // 15: Airport (crisp airplane silhouette)
    ico_line(dst, 15, 24, 8, 24, 40, 5.5f, 0xFFFFFFFF);
    ico_tri(dst, 15, 24, 17, 7, 29, 41, 29, 0xFFE0ECFA);
    ico_tri(dst, 15, 24, 34, 16, 40, 32, 40, 0xFFE0ECFA);
    ico_circle(dst, 15, 24, 9, 2.8f, 0xFF5CB8FF);

    // 16: Network (cyan connected nodes)
    ico_line(dst, 16, 12, 34, 24, 12, 3.5f, 0xFF56D4FF);
    ico_line(dst, 16, 24, 12, 36, 34, 3.5f, 0xFF56D4FF);
    ico_line(dst, 16, 12, 34, 36, 34, 3.5f, 0xFF56D4FF);
    ico_circle(dst, 16, 24, 12, 5.0f, 0xFFFFFFFF);
    ico_circle(dst, 16, 12, 34, 5.0f, 0xFFFFFFFF);
    ico_circle(dst, 16, 36, 34, 5.0f, 0xFFFFFFFF);

    // 17: Water (blue wave droplet)
    ico_circle(dst, 17, 24, 28, 12.0f, 0xFF289DF2);
    ico_tri(dst, 17, 24, 7, 13, 25, 35, 25, 0xFF289DF2);
    ico_circle(dst, 17, 20, 26, 4.0f, 0x999CE0FF);

    // 18: Land (raised brown/green plateau)
    ico_rect(dst, 18, 7, 23, 41, 37, 0xFF9C6D3B);
    ico_rect(dst, 18, 7, 18, 41, 25, 0xFF66C24E);

    // 19: Forest (pair of lush pine trees)
    ico_rect(dst, 19, 15, 33, 19, 41, 0xFF6B4423);
    ico_tri(dst, 19, 17, 10, 7, 34, 27, 34, 0xFF268740);
    ico_rect(dst, 19, 30, 31, 34, 41, 0xFF6B4423);
    ico_tri(dst, 19, 32, 7, 22, 32, 42, 32, 0xFF39AB56);
}
