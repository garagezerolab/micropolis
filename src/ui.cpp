#include "ui.h"
#ifdef PSP_BUILD
#include "generated/psp/psp_font_512.h"
#else
#include "generated/assets_font.h"
#endif
#include "generated/assets_cities.h"
#include "textures.h"
#include "micropolis.h"

#include <algorithm>
#include <cmath>
#include <cstdio>
#include <cstring>

static inline float ui_eff_scale(float scale, bool bold) {
#ifdef PSP_BUILD
    return std::max(scale * 1.08f, bold ? 0.66f : 0.68f);
#else
    (void)bold;
    return scale;
#endif
}

namespace {

struct Color { float r, g, b, a; };

static inline Color rgba(uint32_t hex, float alpha = -1.0f) {
    float a = (alpha >= 0.0f) ? alpha : ((float)((hex >> 24) & 0xFF) / 255.0f);
    return {
        (float)((hex >> 16) & 0xFF) / 255.0f,
        (float)((hex >> 8) & 0xFF) / 255.0f,
        (float)(hex & 0xFF) / 255.0f,
        a
    };
}

// Palette (Xbox 360 HD sleek slate-glass aesthetic)
static const uint32_t COL_PANEL      = 0x0C1320;
static const uint32_t COL_PANEL_HI   = 0x16243B;
static const uint32_t COL_BORDER     = 0x7EB8FF;
static const uint32_t COL_ACCENT     = 0x38BDF8;
static const uint32_t COL_EMERALD    = 0x34D399;
static const uint32_t COL_GOLD       = 0xFCD34D;
static const uint32_t COL_AMBER      = 0xF59E0B;
static const uint32_t COL_RED        = 0xF87171;
static const uint32_t COL_TEXT       = 0xF1F5F9;
static const uint32_t COL_MUTED      = 0x94A3B8;

// Ordered tool dock (excludes unused TOOL_NETWORK unless chosen)
static const int DOCK_TOOLS[] = {
    TOOL_RESIDENTIAL, TOOL_COMMERCIAL, TOOL_INDUSTRIAL,
    TOOL_ROAD, TOOL_RAILROAD, TOOL_WIRE, TOOL_BULLDOZER, TOOL_QUERY,
    TOOL_PARK, TOOL_FIRESTATION, TOOL_POLICESTATION, TOOL_STADIUM,
    TOOL_COALPOWER, TOOL_NUCLEARPOWER, TOOL_SEAPORT, TOOL_AIRPORT,
    TOOL_FOREST, TOOL_WATER, TOOL_LAND
};
static const int DOCK_COUNT = (int)(sizeof(DOCK_TOOLS) / sizeof(DOCK_TOOLS[0]));

// Push textured quad helper (handles automatic batch coalescing)
struct UiBuilder {
    UiDrawList &dl;

    void push_quad(UiTexId tex, float x0, float y0, float x1, float y1,
                   float u0, float v0, float u1, float v1, Color c) {
        if (dl.batches.empty() || dl.batches.back().tex != tex) {
            UiBatch b = { tex, (uint32_t)dl.verts.size(), 0 };
            dl.batches.push_back(b);
        }
        UiVertex q[6] = {
            { x0, y0, c.r, c.g, c.b, c.a, u0, v0 },
            { x1, y0, c.r, c.g, c.b, c.a, u1, v0 },
            { x1, y1, c.r, c.g, c.b, c.a, u1, v1 },
            { x0, y0, c.r, c.g, c.b, c.a, u0, v0 },
            { x1, y1, c.r, c.g, c.b, c.a, u1, v1 },
            { x0, y1, c.r, c.g, c.b, c.a, u0, v1 },
        };
        for (int i = 0; i < 6; ++i) dl.verts.push_back(q[i]);
        dl.batches.back().vertex_count += 6;
    }

    void rect(float x, float y, float w, float h, Color c) {
        push_quad(UITEX_WHITE, x, y, x + w, y + h, 0.0f, 0.0f, 1.0f, 1.0f, c);
    }

    void rect_grad_h(float x, float y, float w, float h, Color cl, Color cr) {
        if (dl.batches.empty() || dl.batches.back().tex != UITEX_WHITE) {
            UiBatch b = { UITEX_WHITE, (uint32_t)dl.verts.size(), 0 };
            dl.batches.push_back(b);
        }
        UiVertex q[6] = {
            { x,     y,     cl.r, cl.g, cl.b, cl.a, 0.0f, 0.0f },
            { x + w, y,     cr.r, cr.g, cr.b, cr.a, 1.0f, 0.0f },
            { x + w, y + h, cr.r, cr.g, cr.b, cr.a, 1.0f, 1.0f },
            { x,     y,     cl.r, cl.g, cl.b, cl.a, 0.0f, 0.0f },
            { x + w, y + h, cr.r, cr.g, cr.b, cr.a, 1.0f, 1.0f },
            { x,     y + h, cl.r, cl.g, cl.b, cl.a, 0.0f, 1.0f },
        };
        for (int i = 0; i < 6; ++i) dl.verts.push_back(q[i]);
        dl.batches.back().vertex_count += 6;
    }

    // Crisp 9-slice rounded panel using ROUND_TEX_SIZE (64x64, radius 14)
    void round_rect(float x, float y, float w, float h, float rad, Color c) {
        float r = std::min(rad, std::min(w * 0.5f, h * 0.5f));
        const float u_edge = 15.0f / 64.0f;
        const float u_mid0 = u_edge, u_mid1 = 1.0f - u_edge;
        float xs[4] = { x, x + r, x + w - r, x + w };
        float ys[4] = { y, y + r, y + h - r, y + h };
        float us[4] = { 0.0f, u_mid0, u_mid1, 1.0f };
        float vs[4] = { 0.0f, u_mid0, u_mid1, 1.0f };
        for (int iy = 0; iy < 3; ++iy) {
            if (ys[iy + 1] <= ys[iy] + 0.01f) continue;
            for (int ix = 0; ix < 3; ++ix) {
                if (xs[ix + 1] <= xs[ix] + 0.01f) continue;
                push_quad(UITEX_ROUND, xs[ix], ys[iy], xs[ix + 1], ys[iy + 1],
                          us[ix], vs[iy], us[ix + 1], vs[iy + 1], c);
            }
        }
    }

    // Frosted glass card with subtle outer shadow and crisp top accent border
    void glass_panel(float x, float y, float w, float h, float rad = 12.0f, uint32_t border_hex = COL_BORDER, float bg_alpha = 0.86f) {
        round_rect(x + 3.0f, y + 5.0f, w, h, rad, { 0.0f, 0.0f, 0.0f, 0.42f });
        round_rect(x - 1.5f, y - 1.5f, w + 3.0f, h + 3.0f, rad + 1.0f, rgba(border_hex, 0.30f));
        round_rect(x, y, w, h, rad, rgba(COL_PANEL, bg_alpha));
        // Subtle glossy top highlight line
        rect(x + rad, y + 1.0f, std::max(0.0f, w - rad * 2.0f), 1.5f, { 1.0f, 1.0f, 1.0f, 0.14f });
    }

    void line(float x0, float y0, float x1, float y1, float thick, Color c) {
        float dx = x1 - x0, dy = y1 - y0;
        float len = sqrtf(dx * dx + dy * dy);
        if (len < 0.01f) return;
        float nx = (-dy / len) * (thick * 0.5f);
        float ny = ( dx / len) * (thick * 0.5f);
        if (dl.batches.empty() || dl.batches.back().tex != UITEX_WHITE) {
            UiBatch b = { UITEX_WHITE, (uint32_t)dl.verts.size(), 0 };
            dl.batches.push_back(b);
        }
        UiVertex q[6] = {
            { x0 + nx, y0 + ny, c.r, c.g, c.b, c.a, 0, 0 },
            { x1 + nx, y1 + ny, c.r, c.g, c.b, c.a, 1, 0 },
            { x1 - nx, y1 - ny, c.r, c.g, c.b, c.a, 1, 1 },
            { x0 + nx, y0 + ny, c.r, c.g, c.b, c.a, 0, 0 },
            { x1 - nx, y1 - ny, c.r, c.g, c.b, c.a, 1, 1 },
            { x0 - nx, y0 - ny, c.r, c.g, c.b, c.a, 0, 1 },
        };
        for (int i = 0; i < 6; ++i) dl.verts.push_back(q[i]);
        dl.batches.back().vertex_count += 6;
    }

    void icon(int tool_id, float x, float y, float sz, Color tint = { 1, 1, 1, 1 }) {
        if (tool_id < 0 || tool_id >= 20) return;
        float u0 = (float)(tool_id * ICON_SIZE) / (float)ICON_ATLAS_W;
        float u1 = (float)((tool_id + 1) * ICON_SIZE) / (float)ICON_ATLAS_W;
        float v0 = 0.0f;
        float v1 = (float)ICON_SIZE / (float)ICON_ATLAS_H;
        push_quad(UITEX_ICONS, x, y, x + sz, y + sz, u0, v0, u1, v1, tint);
    }

    static uint32_t decode_utf8(const char **p) {
        const uint8_t *s = (const uint8_t *)(*p);
        if (!*s) return 0;
        if (s[0] < 0x80) { *p += 1; return s[0]; }
        if ((s[0] & 0xE0) == 0xC0 && s[1]) {
            uint32_t cp = ((uint32_t)(s[0] & 0x1F) << 6) | (uint32_t)(s[1] & 0x3F);
            *p += 2;
            return cp;
        }
        if ((s[0] & 0xF0) == 0xE0 && s[1] && s[2]) {
            uint32_t cp = ((uint32_t)(s[0] & 0x0F) << 12) | ((uint32_t)(s[1] & 0x3F) << 6) | (uint32_t)(s[2] & 0x3F);
            *p += 3;
            return cp;
        }
        *p += 1;
        return '?';
    }

    static const FontGlyph *find_glyph(const FontFace &face, uint32_t cp) {
        for (uint32_t i = 0; i < face.glyph_count; ++i) {
            if (face.glyphs[i].codepoint == cp) return &face.glyphs[i];
        }
        return nullptr;
    }

    void text(float x, float y, const char *utf8, bool bold, float scale, Color c, bool shadow = true) {
        if (!utf8 || !utf8[0]) return;
        scale = ui_eff_scale(scale, bold);
        const FontFace &face = bold ? FONT_FACE_BOLD : FONT_FACE_REG;
        auto emit_pass = [&](float ox, float oy, Color pc) {
            float cx = x + ox;
            const char *p = utf8;
            while (*p) {
                uint32_t cp = decode_utf8(&p);
                if (cp == 0) break;
                const FontGlyph *g = find_glyph(face, cp);
                if (!g) g = find_glyph(face, '?');
                if (!g) continue;
                if (g->w > 0 && g->h > 0) {
                    float gx0 = cx + (float)g->ox * scale;
                    float gy0 = y + oy + (float)g->oy * scale;
                    float gx1 = gx0 + (float)g->w * scale;
                    float gy1 = gy0 + (float)g->h * scale;
                    float u0 = (float)g->x / (float)FONT_ATLAS_W;
                    float v0 = (float)g->y / (float)FONT_ATLAS_H;
                    float u1 = (float)(g->x + g->w) / (float)FONT_ATLAS_W;
                    float v1 = (float)(g->y + g->h) / (float)FONT_ATLAS_H;
                    push_quad(UITEX_FONT, gx0, gy0, gx1, gy1, u0, v0, u1, v1, pc);
                }
                cx += g->advance * scale;
            }
        };
        if (shadow) emit_pass(1.2f, 1.5f, { 0.0f, 0.0f, 0.0f, c.a * 0.65f });
        emit_pass(0.0f, 0.0f, c);
    }

    void text_center(float cx, float y, const char *utf8, bool bold, float scale, Color c) {
        float w = ui_measure_text(utf8, bold, scale);
        text(cx - w * 0.5f, y, utf8, bold, scale, c);
    }

    void text_right(float rx, float y, const char *utf8, bool bold, float scale, Color c) {
        float w = ui_measure_text(utf8, bold, scale);
        text(rx - w, y, utf8, bold, scale, c);
    }

    // Xbox 360 colored pill button badge ("A", "B", "X", "Y", "LB", "RB")
    void button_pill(float x, float y, const char *label, uint32_t col_hex) {
        float lw = ui_measure_text(label, false, 0.66f);
        float pw = std::max(22.0f, lw + 12.0f);
        round_rect(x, y, pw, 22.0f, 11.0f, rgba(col_hex, 0.95f));
        text_center(x + pw * 0.5f, y + 1.0f, label, false, 0.66f, { 0.05f, 0.08f, 0.12f, 1.0f });
    }
};

static void format_money(int val, char *buf, size_t n) {
    bool neg = val < 0;
    int abs_v = neg ? -val : val;
    char raw[32];
    snprintf(raw, sizeof(raw), "%d", abs_v);
    int len = (int)strlen(raw);
    char out[48];
    int j = 0;
    if (neg) out[j++] = '-';
    out[j++] = '$';
    for (int i = 0; i < len; ++i) {
        if (i > 0 && (len - i) % 3 == 0) out[j++] = ',';
        out[j++] = raw[i];
    }
    out[j] = '\0';
    snprintf(buf, n, "%s", out);
}

static void format_int(int val, char *buf, size_t n) {
    bool neg = val < 0;
    int abs_v = neg ? -val : val;
    char raw[32];
    snprintf(raw, sizeof(raw), "%d", abs_v);
    int len = (int)strlen(raw);
    char out[48];
    int j = 0;
    if (neg) out[j++] = '-';
    for (int i = 0; i < len; ++i) {
        if (i > 0 && (len - i) % 3 == 0) out[j++] = ',';
        out[j++] = raw[i];
    }
    out[j] = '\0';
    snprintf(buf, n, "%s", out);
}

static uint32_t minimap_tile_color(int t) {
    if (t == 0) return 0xFF3E783B;
    if (t >= RIVER && t <= LASTRIVEDGE) return 0xFF1E6CA8;
    if (t >= WOODS && t <= LASTTREE) return 0xFF285C2A;
    if (t >= RUBBLE && t <= LASTRUBBLE) return 0xFF7B7770;
    if (t >= FLOOD && t <= FLOOD + 3) return 0xFF347380;
    if (t >= RADTILE && t <= RADTILE + 3) return 0xFF56E028;
    if (t >= FIRE && t <= FIRE + 7) return 0xFFFF5518;
    if (t >= ROADBASE && t <= LASTROAD) return 0xFF474E57;
    if (t >= POWERBASE && t <= LASTPOWER) return 0xFFF5D138;
    if (t >= RAILBASE && t <= LASTRAIL) return 0xFF6B5340;
    if (t >= RESBASE && t <= 404) return 0xFF46C962;
    if (t >= HOSPITALBASE && t <= CHURCH + 4) return 0xFFE8EDF2;
    if (t >= COMBASE && t <= COMLAST) return 0xFF3B9BF5;
    if (t >= INDBASE && t <= 692) return 0xFFE8A838;
    if (t >= PORTBASE && t <= LASTPORT) return 0xFF8B63C2;
    if (t >= AIRPORTBASE && t <= 744) return 0xFFCBD5E1;
    if (t >= COALBASE && t <= LASTPOWERPLANT) return 0xFF57534E;
    if (t >= FIRESTBASE && t <= 769) return 0xFFDC2626;
    if (t >= POLICESTBASE && t <= 778) return 0xFF2563EB;
    if (t >= STADIUMBASE && t <= 810) return 0xFF84CC16;
    if (t >= NUCLEARBASE && t <= LASTZONE) return 0xFF38BDF8;
    if (t >= FOUNTAIN && t <= FOUNTAIN + 3) return 0xFF4AC3F7;
    return 0xFF4C8042;
}

} // namespace

float ui_measure_text(const char *utf8, bool bold, float scale) {
    if (!utf8 || !utf8[0]) return 0.0f;
    scale = ui_eff_scale(scale, bold);
    const FontFace &face = bold ? FONT_FACE_BOLD : FONT_FACE_REG;
    float w = 0.0f;
    const char *p = utf8;
    while (*p) {
        uint32_t cp = UiBuilder::decode_utf8(&p);
        const FontGlyph *g = UiBuilder::find_glyph(face, cp);
        if (!g) g = UiBuilder::find_glyph(face, '?');
        if (g) w += g->advance * scale;
    }
    return w;
}

int ui_tool_cost(int tool_id) {
    static const int COSTS[20] = {
        100, 100, 100, 500, 500, 0, 5, 1, 20, 10,
        5000, 10, 3000, 3000, 5000, 10000, 100, 0, 0, 0
    };
    if (tool_id < 0 || tool_id >= 20) return 0;
    return COSTS[tool_id];
}

int ui_tool_size(int tool_id) {
    static const int SIZES[20] = {
        3, 3, 3, 3, 3, 1, 1, 1, 1, 1,
        4, 1, 4, 4, 4, 6, 1, 1, 1, 1
    };
    if (tool_id < 0 || tool_id >= 20) return 1;
    return SIZES[tool_id];
}

void build_minimap_pixels(const Micropolis &sim, OverlayMode ovl, uint32_t *out) {
    for (int y = 0; y < WORLD_H; ++y) {
        for (int x = 0; x < WORLD_W; ++x) {
            uint32_t c = minimap_tile_color((int)(sim.map[x][y] & LOMASK));
            float r, g, b, a;
            if (ovl != OVL_NONE && get_overlay_color(sim, ovl, x, y, &r, &g, &b, &a)) {
                float br = (float)((c >> 16) & 0xFF) / 255.0f;
                float bg = (float)((c >> 8) & 0xFF) / 255.0f;
                float bb = (float)(c & 0xFF) / 255.0f;
                float k = std::min(0.88f, a * 1.25f);
                int nr = (int)((br * (1.0f - k) + r * k) * 255.0f);
                int ng = (int)((bg * (1.0f - k) + g * k) * 255.0f);
                int nb = (int)((bb * (1.0f - k) + b * k) * 255.0f);
                c = 0xFF000000u | ((uint32_t)nr << 16) | ((uint32_t)ng << 8) | (uint32_t)nb;
            }
            out[y * WORLD_W + x] = c;
        }
    }
}

static void draw_hud(UiBuilder &b, const Micropolis &sim, const UiState &ui) {
    const Language lang = ui.lang;

    // --- Top status glass bar ---
    b.glass_panel(22.0f, 14.0f, 1236.0f, 58.0f, 14.0f, COL_BORDER, 0.82f);

    // City name & Date
    const char *cname = sim.cityName.empty() ? "Micropolis" : sim.cityName.c_str();
    b.text(40.0f, 20.0f, cname, true, 0.68f, rgba(COL_TEXT, 1.0f));
    int year = (int)(sim.cityTime / 48) + 1900;
    int month = (int)((sim.cityTime % 48) / 4);
    char date_buf[40];
    snprintf(date_buf, sizeof(date_buf), "%s %d", loc_month(lang, month), year);
    b.text(40.0f, 44.0f, date_buf, false, 0.82f, rgba(COL_ACCENT, 1.0f));

    // Divider
    b.rect(290.0f, 24.0f, 1.5f, 38.0f, rgba(COL_BORDER, 0.25f));

    // Funds
    char money_buf[40];
    format_money((int)sim.totalFunds, money_buf, sizeof(money_buf));
    b.text(312.0f, 20.0f, loc_str(lang, STR_HUD_FUNDS), false, 0.72f, rgba(COL_MUTED, 1.0f));
    b.text(312.0f, 35.0f, money_buf, true, 0.68f, rgba(sim.totalFunds >= 0 ? COL_GOLD : COL_RED, 1.0f));

    b.rect(496.0f, 24.0f, 1.5f, 38.0f, rgba(COL_BORDER, 0.25f));

    // Population
    char pop_buf[40];
    format_int((int)sim.cityPop, pop_buf, sizeof(pop_buf));
    b.text(518.0f, 20.0f, loc_str(lang, STR_HUD_POP), false, 0.72f, rgba(COL_MUTED, 1.0f));
    b.text(518.0f, 35.0f, pop_buf, true, 0.68f, rgba(COL_TEXT, 1.0f));

    b.rect(672.0f, 24.0f, 1.5f, 38.0f, rgba(COL_BORDER, 0.25f));

    // RCI Demand mini-gauges
    const float rci_x = 698.0f, rci_mid = 49.0f;
    float demands[3] = {
        std::max(-1.0f, std::min(1.0f, (float)sim.getResValve() / 2000.0f)),
        std::max(-1.0f, std::min(1.0f, (float)sim.getComValve() / 1500.0f)),
        std::max(-1.0f, std::min(1.0f, (float)sim.getIndValve() / 1500.0f))
    };
    uint32_t dcols[3] = { COL_EMERALD, COL_ACCENT, COL_AMBER };
    const char *dlbl[3] = { "R", "C", "I" };
    b.rect(rci_x - 4.0f, rci_mid - 1.0f, 78.0f, 2.0f, rgba(COL_TEXT, 0.35f));
    for (int i = 0; i < 3; ++i) {
        float bx = rci_x + i * 26.0f;
        float bh = demands[i] * 14.0f;
        if (bh >= 0) b.rect(bx, rci_mid - bh, 16.0f, std::max(2.0f, bh), rgba(dcols[i], 0.95f));
        else         b.rect(bx, rci_mid, 16.0f, std::max(2.0f, -bh), rgba(dcols[i], 0.55f));
        b.text_center(bx + 8.0f, 16.0f, dlbl[i], false, 0.68f, rgba(dcols[i], 1.0f));
    }

    b.rect(794.0f, 24.0f, 1.5f, 38.0f, rgba(COL_BORDER, 0.25f));

    // Speed, Time-of-Day, Camera & Overlay pills
    const char *spd_txt = (ui.sim_speed == 0) ? loc_str(lang, STR_HUD_SPEED_PAUSE)
                        : (ui.sim_speed == 1) ? "1x"
                        : (ui.sim_speed == 2) ? "2x" : "3x";
    uint32_t spd_col = (ui.sim_speed == 0) ? COL_AMBER : COL_EMERALD;
    b.round_rect(812.0f, 28.0f, 78.0f, 30.0f, 8.0f, rgba(spd_col, 0.20f));
    b.text_center(851.0f, 31.0f, spd_txt, false, 0.85f, rgba(spd_col, 1.0f));

    static const StringId time_ids[4] = { STR_TIME_AUTO, STR_TIME_DAY, STR_TIME_SUNSET, STR_TIME_NIGHT };
    b.round_rect(900.0f, 28.0f, 108.0f, 30.0f, 8.0f, rgba(COL_PANEL_HI, 0.90f));
    b.text_center(954.0f, 32.0f, loc_str(lang, time_ids[ui.time_preset]), false, 0.76f, rgba(COL_GOLD, 0.95f));

    static const StringId cam_ids[4] = { STR_CAM_DIORAMA, STR_CAM_ISO, STR_CAM_TOPDOWN, STR_CAM_CINEMATIC };
    b.round_rect(1018.0f, 28.0f, 122.0f, 30.0f, 8.0f, rgba(COL_PANEL_HI, 0.90f));
    b.text_center(1079.0f, 32.0f, loc_str(lang, cam_ids[ui.cam_preset]), false, 0.74f, rgba(COL_TEXT, 0.95f));

    // Active overlay badge (rightmost)
#ifdef PSP_BUILD
    if (ui.psp_cam_mode) {
        b.round_rect(1148.0f, 28.0f, 96.0f, 30.0f, 8.0f, rgba(COL_ACCENT, 0.36f));
        b.text_center(1196.0f, 32.0f, "CAMERA", true, 0.64f, rgba(COL_ACCENT, 1.0f));
    } else if (ui.overlay != OVL_NONE) {
        b.round_rect(1148.0f, 28.0f, 96.0f, 30.0f, 8.0f, rgba(COL_ACCENT, 0.28f));
        b.text_center(1196.0f, 32.0f, loc_overlay_name(lang, ui.overlay), false, 0.65f, rgba(COL_ACCENT, 1.0f));
    } else {
        b.round_rect(1148.0f, 28.0f, 96.0f, 30.0f, 8.0f, rgba(COL_PANEL_HI, 0.75f));
        b.text_center(1196.0f, 32.0f, lang == LANG_IT ? "SEL: Cam" : "SEL: Cam", false, 0.64f, rgba(COL_MUTED, 1.0f));
    }
#else
    if (ui.overlay != OVL_NONE) {
        b.round_rect(1148.0f, 28.0f, 96.0f, 30.0f, 8.0f, rgba(COL_ACCENT, 0.28f));
        b.text_center(1196.0f, 32.0f, loc_overlay_name(lang, ui.overlay), false, 0.65f, rgba(COL_ACCENT, 1.0f));
    } else {
        b.round_rect(1148.0f, 28.0f, 96.0f, 30.0f, 8.0f, rgba(COL_PANEL_HI, 0.75f));
        b.text_center(1196.0f, 32.0f, lang == LANG_IT ? "Back: Mappe" : "Back: Maps", false, 0.64f, rgba(COL_MUTED, 1.0f));
    }
#endif

    // --- Advisor News Ticker ---
    if (ui.ticker_timer > 0.0f && ui.ticker_text[0]) {
        float fade = std::min(1.0f, ui.ticker_timer * 1.5f);
        uint32_t tcol = ui.ticker_urgent ? COL_RED : COL_ACCENT;
        float tw = std::min(760.0f, ui_measure_text(ui.ticker_text, false, 0.85f) + 46.0f);
        float tx = 640.0f - tw * 0.5f;
        b.glass_panel(tx, 82.0f, tw, 36.0f, 10.0f, tcol, 0.86f * fade);
        b.text_center(640.0f, 88.0f, ui.ticker_text, false, 0.84f, rgba(ui.ticker_urgent ? COL_GOLD : COL_TEXT, fade));
    }

    // --- Selected Tool Name & Cost Floating Pill above Dock ---
    int cur_tool = ui.tool_idx;
    int cost = ui_tool_cost(cur_tool);
    char cost_buf[64];
    if (cost > 0) snprintf(cost_buf, sizeof(cost_buf), "%s  •  $%d  —  %s",
                           loc_tool_name(lang, cur_tool), cost, loc_tool_desc(lang, cur_tool));
    else snprintf(cost_buf, sizeof(cost_buf), "%s  •  %s  —  %s",
                  loc_tool_name(lang, cur_tool), loc_str(lang, STR_HUD_FREE), loc_tool_desc(lang, cur_tool));
#ifdef PSP_BUILD
    float cw = std::min(516.0f, ui_measure_text(cost_buf, false, 0.72f) + 28.0f);
#else
    float cw = std::min(570.0f, ui_measure_text(cost_buf, false, 0.72f) + 30.0f);
#endif
    b.glass_panel(22.0f, 582.0f, cw, 30.0f, 9.0f, COL_ACCENT, 0.82f);
    b.text(36.0f, 587.0f, cost_buf, false, 0.70f, rgba(COL_TEXT, 1.0f));

    // --- Bottom Tool Dock ---
    b.glass_panel(22.0f, 620.0f, 992.0f, 84.0f, 14.0f, COL_BORDER, 0.84f);
    // Scroll window centered around selected tool
    int dock_pos = 0;
    for (int i = 0; i < DOCK_COUNT; ++i) if (DOCK_TOOLS[i] == cur_tool) { dock_pos = i; break; }
    const int vis = 14;
    int start = std::max(0, std::min(DOCK_COUNT - vis, dock_pos - vis / 2));

#ifdef PSP_BUILD
    b.button_pill(34.0f, 650.0f, "L", COL_MUTED);
#else
    b.button_pill(34.0f, 650.0f, "LB", COL_MUTED);
#endif
    for (int k = 0; k < vis; ++k) {
        int tid = DOCK_TOOLS[start + k];
        bool sel = (tid == cur_tool);
        float bx = 76.0f + k * 63.0f;
        float by = sel ? 626.0f : 636.0f;
        float bw = 54.0f, bh = sel ? 62.0f : 52.0f;
        if (sel) {
            b.round_rect(bx - 2.0f, by - 2.0f, bw + 4.0f, bh + 4.0f, 11.0f, rgba(COL_ACCENT, 0.90f));
            b.round_rect(bx, by, bw, bh, 10.0f, rgba(COL_PANEL_HI, 0.98f));
        } else {
            b.round_rect(bx, by, bw, bh, 9.0f, rgba(0x1E293B, 0.82f));
        }
        b.icon(tid, bx + 7.0f, by + 4.0f, 40.0f);
        int tc = ui_tool_cost(tid);
        if (tc > 0 && sel) {
            char cb[16]; snprintf(cb, sizeof(cb), "$%d", tc);
            b.text_center(bx + bw * 0.5f, by + 44.0f, cb, false, 0.58f, rgba(COL_GOLD, 1.0f));
        }
    }
#ifdef PSP_BUILD
    b.button_pill(962.0f, 650.0f, "R", COL_MUTED);
#else
    b.button_pill(962.0f, 650.0f, "RB", COL_MUTED);
#endif

    // Clean unclipped controller legend pills in a subtle dark glass backing pill
    if (!ui.drawer_open) {
#ifdef PSP_BUILD
        float hx = 552.0f, hy = 586.0f;
        b.glass_panel(542.0f, 582.0f, 472.0f, 30.0f, 9.0f, COL_BORDER, 0.78f);
        b.button_pill(hx, hy, "X", COL_EMERALD);
        b.text(hx + 27.0f, hy + 1.0f, lang == LANG_IT ? "Costruisci" : "Build", false, 0.65f, rgba(COL_TEXT, 0.96f));
        hx += 120.0f;
        b.button_pill(hx, hy, "[]", COL_ACCENT);
        b.text(hx + 27.0f, hy + 1.0f, lang == LANG_IT ? "Info" : "Query", false, 0.65f, rgba(COL_TEXT, 0.96f));
        hx += 80.0f;
        b.button_pill(hx, hy, "/\\", COL_GOLD);
        b.text(hx + 27.0f, hy + 1.0f, lang == LANG_IT ? "Categorie" : "Drawer", false, 0.65f, rgba(COL_TEXT, 0.96f));
        hx += 120.0f;
        b.button_pill(hx, hy, "Start", COL_MUTED);
        b.text(hx + 56.0f, hy + 1.0f, "Menu", false, 0.65f, rgba(COL_TEXT, 0.96f));
#else
        float hx = 608.0f, hy = 586.0f;
        b.glass_panel(598.0f, 582.0f, 416.0f, 30.0f, 9.0f, COL_BORDER, 0.78f);
        b.button_pill(hx, hy, "A", COL_EMERALD);
        b.text(hx + 27.0f, hy + 1.0f, lang == LANG_IT ? "Costruisci" : "Build", false, 0.65f, rgba(COL_TEXT, 0.96f));
        hx += 108.0f;
        b.button_pill(hx, hy, "X", COL_ACCENT);
        b.text(hx + 27.0f, hy + 1.0f, lang == LANG_IT ? "Info" : "Query", false, 0.65f, rgba(COL_TEXT, 0.96f));
        hx += 78.0f;
        b.button_pill(hx, hy, "Y", COL_GOLD);
        b.text(hx + 27.0f, hy + 1.0f, lang == LANG_IT ? "Categorie" : "Drawer", false, 0.65f, rgba(COL_TEXT, 0.96f));
        hx += 102.0f;
        b.button_pill(hx, hy, "Start", COL_MUTED);
        b.text(hx + 46.0f, hy + 1.0f, "Menu", false, 0.65f, rgba(COL_TEXT, 0.96f));
#endif
    }

    // --- Live Interactive Minimap (bottom-right) ---
    const float mx = 1030.0f, my = 516.0f, mw = 228.0f, mh = 188.0f;
    b.glass_panel(mx, my, mw, mh, 12.0f, COL_BORDER, 0.88f);
    float ix = mx + 8.0f, iy = my + 8.0f, iw = mw - 16.0f, ih = mh - 28.0f;
    b.push_quad(UITEX_MINIMAP, ix, iy, ix + iw, iy + ih, 0.0f, 0.0f, 1.0f, 1.0f, { 1, 1, 1, 1 });
    // Camera target box on minimap
    float view_span = std::max(8.0f, ui.cam_zoom * 0.72f);
    float vx0 = ix + (std::max(0.0f, ui.cam_target_x - view_span) / (float)WORLD_W) * iw;
    float vx1 = ix + (std::min((float)WORLD_W, ui.cam_target_x + view_span) / (float)WORLD_W) * iw;
    float vy0 = iy + (std::max(0.0f, ui.cam_target_z - view_span * 0.65f) / (float)WORLD_H) * ih;
    float vy1 = iy + (std::min((float)WORLD_H, ui.cam_target_z + view_span * 0.65f) / (float)WORLD_H) * ih;
    Color box_c = rgba(0xFFFFFF, 0.85f);
    b.line(vx0, vy0, vx1, vy0, 1.5f, box_c);
    b.line(vx1, vy0, vx1, vy1, 1.5f, box_c);
    b.line(vx1, vy1, vx0, vy1, 1.5f, box_c);
    b.line(vx0, vy1, vx0, vy0, 1.5f, box_c);
    // Cursor dot
    float cxp = ix + ((float)ui.cursor_x / (float)WORLD_W) * iw;
    float cyp = iy + ((float)ui.cursor_y / (float)WORLD_H) * ih;
    b.rect(cxp - 2.5f, cyp - 2.5f, 5.0f, 5.0f, rgba(COL_GOLD, 1.0f));
    // Coordinates + overlay label under map
    char pos_buf[48];
#ifdef PSP_BUILD
    if (ui.overlay == OVL_NONE) snprintf(pos_buf, sizeof(pos_buf), "(%d, %d)", ui.cursor_x, ui.cursor_y);
    else snprintf(pos_buf, sizeof(pos_buf), "(%d,%d) %s", ui.cursor_x, ui.cursor_y, loc_overlay_name(lang, ui.overlay));
    b.text(ix + 2.0f, iy + ih + 2.0f, pos_buf, false, 0.58f, rgba(COL_MUTED, 1.0f));
#else
    snprintf(pos_buf, sizeof(pos_buf), "(%d, %d)  %s", ui.cursor_x, ui.cursor_y, loc_overlay_name(lang, ui.overlay));
    b.text(ix + 2.0f, iy + ih + 3.0f, pos_buf, false, 0.62f, rgba(COL_MUTED, 1.0f));
#endif

    // --- Quick Category Drawer (toggled with Y) ---
    if (ui.drawer_open) {
        static const int CAT_TOOLS[5][4] = {
            { TOOL_RESIDENTIAL, TOOL_COMMERCIAL, TOOL_INDUSTRIAL, TOOL_PARK },
            { TOOL_ROAD, TOOL_RAILROAD, TOOL_SEAPORT, TOOL_AIRPORT },
            { TOOL_FIRESTATION, TOOL_POLICESTATION, TOOL_STADIUM, TOOL_QUERY },
            { TOOL_COALPOWER, TOOL_NUCLEARPOWER, TOOL_WIRE, TOOL_BULLDOZER },
            { TOOL_FOREST, TOOL_WATER, TOOL_LAND, TOOL_BULLDOZER },
        };
        static const StringId CAT_IDS[5] = { STR_CAT_ZONES, STR_CAT_TRANSPORT, STR_CAT_CIVIC, STR_CAT_ENERGY, STR_CAT_TERRAIN };
        b.glass_panel(22.0f, 434.0f, 700.0f, 136.0f, 14.0f, COL_GOLD, 0.92f);
        for (int c = 0; c < 5; ++c) {
            bool csel = (c == ui.drawer_cat);
            float tx = 38.0f + c * 134.0f;
            b.round_rect(tx, 448.0f, 124.0f, 28.0f, 7.0f, rgba(csel ? COL_GOLD : COL_PANEL_HI, csel ? 0.95f : 0.85f));
            b.text_center(tx + 62.0f, 452.0f, loc_str(lang, CAT_IDS[c]), false, 0.72f,
                          csel ? Color{ 0.06f, 0.08f, 0.12f, 1.0f } : rgba(COL_TEXT, 0.90f));
        }
        for (int j = 0; j < 4; ++j) {
            int tid = CAT_TOOLS[ui.drawer_cat][j];
            bool isel = (j == ui.drawer_item);
            float px = 38.0f + j * 168.0f;
            b.round_rect(px, 488.0f, 158.0f, 68.0f, 10.0f, rgba(isel ? COL_ACCENT : COL_PANEL_HI, isel ? 0.30f : 0.90f));
            if (isel) b.round_rect(px - 1.5f, 486.5f, 161.0f, 71.0f, 11.0f, rgba(COL_ACCENT, 0.45f));
            b.icon(tid, px + 8.0f, 498.0f, 46.0f);
            b.text(px + 60.0f, 498.0f, loc_tool_name(lang, tid), false, 0.68f, rgba(COL_TEXT, 1.0f));
            int tc = ui_tool_cost(tid);
            char cb[20];
            if (tc > 0) snprintf(cb, sizeof(cb), "$%d", tc);
            else snprintf(cb, sizeof(cb), "%s", loc_str(lang, STR_HUD_FREE));
            b.text(px + 60.0f, 522.0f, cb, false, 0.70f, rgba(COL_GOLD, 1.0f));
        }
    }
}

static void draw_title(UiBuilder &b, const UiState &ui) {
    const Language lang = ui.lang;
    // Left translucent cinematic scrim with smooth alpha gradient fade (zero harsh vertical seam!)
    b.rect(0.0f, 0.0f, 410.0f, 720.0f, { 0.02f, 0.05f, 0.10f, 0.80f });
    b.rect_grad_h(410.0f, 0.0f, 150.0f, 720.0f, { 0.02f, 0.05f, 0.10f, 0.80f }, { 0.02f, 0.05f, 0.10f, 0.0f });

    // Title branding
    b.text(54.0f, 92.0f, "MICROPOLIS", true, 1.48f, rgba(COL_TEXT, 1.0f));
#ifdef PSP_BUILD
    b.text(56.0f, 142.0f, "PSP", true, 1.90f, rgba(COL_ACCENT, 1.0f));
#elif defined(_WIN32)
    b.text(56.0f, 148.0f, "WINDOWS", true, 1.38f, rgba(COL_ACCENT, 1.0f));
#elif defined(LINUX_BUILD)
    b.text(56.0f, 146.0f, "LINUX", true, 1.55f, rgba(COL_ACCENT, 1.0f));
#else
    b.text(56.0f, 142.0f, "360", true, 1.90f, rgba(COL_ACCENT, 1.0f));
#endif
    b.text(58.0f, 212.0f, loc_str(lang, STR_TITLE_SUBTITLE), false, 0.90f, rgba(COL_GOLD, 0.95f));
    b.rect(58.0f, 246.0f, 340.0f, 2.0f, rgba(COL_ACCENT, 0.55f));

    static const StringId ITEMS[5] = {
        STR_MENU_NEW_CITY, STR_MENU_SCENARIOS, STR_MENU_CLASSIC, STR_MENU_LOAD_SAVE, STR_MENU_OPTIONS
    };
    for (int i = 0; i < 5; ++i) {
        bool sel = (i == ui.menu_idx);
        float y = 286.0f + i * 62.0f;
        if (sel) {
            b.round_rect(54.0f, y, 360.0f, 50.0f, 10.0f, rgba(COL_ACCENT, 0.92f));
            b.text(78.0f, y + 10.0f, loc_str(lang, ITEMS[i]), true, 0.76f, { 0.04f, 0.07f, 0.12f, 1.0f });
        } else {
            b.round_rect(54.0f, y, 360.0f, 50.0f, 10.0f, rgba(COL_PANEL_HI, 0.65f));
            b.text(78.0f, y + 11.0f, loc_str(lang, ITEMS[i]), false, 0.94f, rgba(COL_TEXT, 0.92f));
        }
    }

#ifdef PSP_BUILD
    b.button_pill(58.0f, 646.0f, "X", COL_EMERALD);
#else
    b.button_pill(58.0f, 646.0f, "A", COL_EMERALD);
#endif
    b.text(88.0f, 646.0f, loc_str(lang, STR_HINT_MENU), false, 0.68f, rgba(COL_MUTED, 0.95f));
    b.text(58.0f, 676.0f, "GPLv3 • Original engine by Will Wright / Don Hopkins (SimHacker/micropolis)", false, 0.54f, rgba(COL_MUTED, 0.72f));
}

static void draw_pause(UiBuilder &b, const UiState &ui) {
    const Language lang = ui.lang;
    b.rect(0, 0, 1280, 720, { 0, 0, 0, 0.45f });
    b.glass_panel(440.0f, 92.0f, 400.0f, 540.0f, 16.0f, COL_ACCENT, 0.94f);
#ifdef PSP_BUILD
    b.text_center(640.0f, 114.0f, "MICROPOLIS PSP", true, 0.92f, rgba(COL_TEXT, 1.0f));
#elif defined(_WIN32)
    b.text_center(640.0f, 114.0f, "MICROPOLIS WINDOWS", true, 0.90f, rgba(COL_TEXT, 1.0f));
#elif defined(LINUX_BUILD)
    b.text_center(640.0f, 114.0f, "MICROPOLIS LINUX", true, 0.92f, rgba(COL_TEXT, 1.0f));
#else
    b.text_center(640.0f, 114.0f, "MICROPOLIS 360", true, 0.92f, rgba(COL_TEXT, 1.0f));
#endif

    static const StringId ITEMS[9] = {
        STR_MENU_RESUME, STR_MENU_BUDGET, STR_MENU_EVAL, STR_MENU_GRAPHS,
        STR_MENU_DISASTERS, STR_MENU_SAVE_CITY, STR_MENU_LOAD_SAVE, STR_MENU_OPTIONS, STR_MENU_BACK_TITLE
    };
    for (int i = 0; i < 9; ++i) {
        bool sel = (i == ui.menu_idx);
        float y = 166.0f + i * 48.0f;
        if (sel) {
            b.round_rect(472.0f, y, 336.0f, 40.0f, 9.0f, rgba(COL_ACCENT, 0.92f));
            b.text_center(640.0f, y + 8.0f, loc_str(lang, ITEMS[i]), true, 0.64f, { 0.04f, 0.07f, 0.12f, 1.0f });
        } else {
            b.round_rect(472.0f, y, 336.0f, 40.0f, 9.0f, rgba(COL_PANEL_HI, 0.65f));
            b.text_center(640.0f, y + 9.0f, loc_str(lang, ITEMS[i]), false, 0.85f, rgba(COL_TEXT, 0.92f));
        }
    }
    b.text_center(640.0f, 602.0f, loc_str(lang, STR_HINT_BACK), false, 0.68f, rgba(COL_MUTED, 0.9f));
}

static void draw_budget(UiBuilder &b, const Micropolis &sim, const UiState &ui) {
    const Language lang = ui.lang;
    b.rect(0, 0, 1280, 720, { 0, 0, 0, 0.50f });
    b.glass_panel(300.0f, 110.0f, 680.0f, 495.0f, 16.0f, COL_GOLD, 0.94f);
    b.text_center(640.0f, 134.0f, loc_str(lang, STR_BUDGET_TITLE), true, 0.95f, rgba(COL_GOLD, 1.0f));

    int tax_rev = (int)sim.taxFund;
    int road_cost = (int)sim.roadFund * ui.road_pct / 100;
    int fire_cost = (int)sim.fireFund * ui.fire_pct / 100;
    int pol_cost = (int)sim.policeFund * ui.police_pct / 100;
    int net = tax_rev - road_cost - fire_cost - pol_cost;
    int proj = (int)sim.totalFunds + net;

    const char *labels[4] = {
        loc_str(lang, STR_BUDGET_TAX), loc_str(lang, STR_BUDGET_ROAD),
        loc_str(lang, STR_BUDGET_FIRE), loc_str(lang, STR_BUDGET_POLICE)
    };
    int vals[4] = { ui.tax_rate, ui.road_pct, ui.fire_pct, ui.police_pct };
    int maxv[4] = { 20, 100, 100, 100 };
    const char *unit[4] = { "%", "%", "%", "%" };

    for (int i = 0; i < 4; ++i) {
        bool sel = (i == ui.budget_row);
        float y = 200.0f + i * 56.0f;
        b.round_rect(334.0f, y, 612.0f, 46.0f, 9.0f, rgba(sel ? COL_PANEL_HI : 0x101929, 0.92f));
        if (sel) b.rect(334.0f, y + 6.0f, 4.0f, 34.0f, rgba(COL_GOLD, 1.0f));
        b.text(352.0f, y + 10.0f, labels[i], false, 0.88f, rgba(sel ? COL_GOLD : COL_TEXT, 1.0f));
        // Slider bar
        float sx = 590.0f, sw = 240.0f;
        b.round_rect(sx, y + 17.0f, sw, 12.0f, 6.0f, rgba(0x334155, 0.9f));
        float frac = (float)vals[i] / (float)maxv[i];
        b.round_rect(sx, y + 17.0f, std::max(8.0f, sw * frac), 12.0f, 6.0f, rgba(i == 0 ? COL_GOLD : COL_ACCENT, 1.0f));
        char vb[24]; snprintf(vb, sizeof(vb), "%d%s", vals[i], unit[i]);
        b.text_right(924.0f, y + 10.0f, vb, true, 0.68f, rgba(COL_TEXT, 1.0f));
    }

    char buf1[48], buf2[48], buf3[48], buf4[48];
    format_money(tax_rev, buf1, sizeof(buf1));
    format_money(net, buf2, sizeof(buf2));
    format_money((int)sim.totalFunds, buf3, sizeof(buf3));
    format_money(proj, buf4, sizeof(buf4));

    b.rect(334.0f, 444.0f, 612.0f, 1.5f, rgba(COL_BORDER, 0.25f));
    b.text(352.0f, 460.0f, loc_str(lang, STR_BUDGET_TAX_REV), false, 0.82f, rgba(COL_MUTED, 1.0f));
    b.text_right(616.0f, 460.0f, buf1, false, 0.86f, rgba(COL_EMERALD, 1.0f));
    b.text(650.0f, 460.0f, loc_str(lang, STR_BUDGET_NET), false, 0.82f, rgba(COL_MUTED, 1.0f));
    b.text_right(924.0f, 460.0f, buf2, false, 0.86f, rgba(net >= 0 ? COL_EMERALD : COL_RED, 1.0f));

    b.text(352.0f, 502.0f, loc_str(lang, STR_BUDGET_CURRENT), false, 0.82f, rgba(COL_MUTED, 1.0f));
    b.text_right(616.0f, 502.0f, buf3, false, 0.86f, rgba(COL_GOLD, 1.0f));
    b.text(650.0f, 502.0f, loc_str(lang, STR_BUDGET_PROJECTED), false, 0.82f, rgba(COL_MUTED, 1.0f));
    b.text_right(924.0f, 502.0f, buf4, false, 0.86f, rgba(proj >= 0 ? COL_TEXT : COL_RED, 1.0f));

    b.text_center(640.0f, 560.0f, loc_str(lang, STR_BUDGET_HINT), false, 0.72f, rgba(COL_MUTED, 0.9f));
}

static void draw_eval(UiBuilder &b, const Micropolis &sim, const UiState &ui) {
    const Language lang = ui.lang;
    b.rect(0, 0, 1280, 720, { 0, 0, 0, 0.50f });
    b.glass_panel(300.0f, 110.0f, 680.0f, 495.0f, 16.0f, COL_EMERALD, 0.94f);
    b.text_center(640.0f, 134.0f, loc_str(lang, STR_EVAL_TITLE), true, 0.95f, rgba(COL_EMERALD, 1.0f));

    // Big approval gauge
    int yes = (int)sim.cityYes;
    b.text(348.0f, 194.0f, loc_str(lang, STR_EVAL_APPROVAL), false, 0.86f, rgba(COL_MUTED, 1.0f));
    char apb[24]; snprintf(apb, sizeof(apb), "%d%%", yes);
    b.text(348.0f, 222.0f, apb, true, 1.35f, rgba(yes >= 50 ? COL_EMERALD : COL_RED, 1.0f));
    b.round_rect(348.0f, 286.0f, 240.0f, 14.0f, 7.0f, rgba(COL_RED, 0.55f));
    b.round_rect(348.0f, 286.0f, std::max(8.0f, 240.0f * (float)yes / 100.0f), 14.0f, 7.0f, rgba(COL_EMERALD, 1.0f));
    b.text(348.0f, 310.0f, loc_str(lang, yes >= 50 ? STR_EVAL_GOOD_JOB : STR_EVAL_NO_JOB), false, 0.78f, rgba(COL_TEXT, 0.92f));

    // Key stats
    char pb[32], gb[32], vb[32], sb[32];
    format_int((int)sim.cityPop, pb, sizeof(pb));
    format_int((int)sim.cityPopDelta, gb, sizeof(gb));
    format_money((int)sim.cityAssessedValue, vb, sizeof(vb));
    snprintf(sb, sizeof(sb), "%d / 1000", (int)sim.cityScore);
    const char *slabels[4] = { loc_str(lang, STR_EVAL_CLASS), loc_str(lang, STR_EVAL_POP), loc_str(lang, STR_EVAL_GROWTH), loc_str(lang, STR_EVAL_SCORE) };
    const char *svals[4]   = { loc_city_class(lang, (int)sim.cityClass), pb, gb, sb };
    for (int i = 0; i < 4; ++i) {
        float y = 362.0f + i * 38.0f;
        b.text(348.0f, y, slabels[i], false, 0.80f, rgba(COL_MUTED, 1.0f));
        b.text_right(588.0f, y, svals[i], false, 0.86f, rgba(COL_TEXT, 1.0f));
    }

    // Top 4 citizen complaints
    b.text(638.0f, 194.0f, loc_str(lang, STR_EVAL_PROBLEMS), true, 0.70f, rgba(COL_TEXT, 1.0f));
    for (int i = 0; i < 4; ++i) {
        int pid = (int)sim.problemOrder[i];
        if (pid < 0 || pid >= 7) continue;
        int pct = (int)sim.problemVotes[pid];
        float y = 240.0f + i * 62.0f;
        b.text(638.0f, y, loc_problem_name(lang, pid), false, 0.84f, rgba(COL_TEXT, 1.0f));
        char pvb[16]; snprintf(pvb, sizeof(pvb), "%d%%", pct);
        b.text_right(936.0f, y, pvb, false, 0.84f, rgba(COL_AMBER, 1.0f));
        b.round_rect(638.0f, y + 30.0f, 298.0f, 12.0f, 6.0f, rgba(0x334155, 0.85f));
        b.round_rect(638.0f, y + 30.0f, std::max(4.0f, 298.0f * std::min(1.0f, (float)pct / 100.0f)), 12.0f, 6.0f, rgba(COL_RED, 0.90f));
    }
    b.text_center(640.0f, 560.0f, loc_str(lang, STR_HINT_BACK), false, 0.74f, rgba(COL_MUTED, 0.9f));
}

static void draw_graphs(UiBuilder &b, const Micropolis &sim, const UiState &ui) {
    const Language lang = ui.lang;
    b.rect(0, 0, 1280, 720, { 0, 0, 0, 0.52f });
    b.glass_panel(190.0f, 92.0f, 900.0f, 536.0f, 16.0f, COL_ACCENT, 0.94f);
    b.text(224.0f, 114.0f, loc_str(lang, STR_GRAPH_TITLE), true, 0.92f, rgba(COL_ACCENT, 1.0f));

    // Toggle 10Y / 120Y pill
    b.round_rect(860.0f, 114.0f, 194.0f, 34.0f, 9.0f, rgba(COL_PANEL_HI, 0.95f));
    b.text_center(957.0f, 120.0f, loc_str(lang, ui.graph_120y ? STR_GRAPH_120Y : STR_GRAPH_10Y), false, 0.82f, rgba(COL_GOLD, 1.0f));

    float gx = 230.0f, gy = 178.0f, gw = 820.0f, gh = 340.0f;
    b.round_rect(gx, gy, gw, gh, 10.0f, rgba(0x070C15, 0.92f));
    for (int r = 1; r < 5; ++r) {
        float ly = gy + gh * (float)r / 5.0f;
        b.line(gx + 8.0f, ly, gx + gw - 8.0f, ly, 1.0f, { 1.0f, 1.0f, 1.0f, 0.08f });
    }

    const short *series[6] = {
        sim.resHist, sim.comHist, sim.indHist, sim.moneyHist, sim.crimeHist, sim.pollutionHist
    };
    const uint32_t scols[6] = { COL_EMERALD, COL_ACCENT, COL_AMBER, COL_GOLD, COL_RED, 0xC084FC };
    const StringId sids[6] = { STR_GRAPH_RES, STR_GRAPH_COM, STR_GRAPH_IND, STR_GRAPH_MONEY, STR_GRAPH_CRIME, STR_GRAPH_POLL };

    int offset = ui.graph_120y ? 120 : 0;
    int count = 120;
    for (int s = 0; s < 6; ++s) {
        int max_v = 10;
        for (int i = 0; i < count; ++i) max_v = std::max(max_v, (int)series[s][offset + i]);
        Color lc = rgba(scols[s], 0.95f);
        for (int i = 0; i < count - 1; ++i) {
            // Micropolis history stores newest at index 0! Plot oldest on left -> newest on right
            int i0 = count - 1 - i;
            int i1 = count - 2 - i;
            float v0 = std::max(0.0f, (float)series[s][offset + i0] / (float)max_v);
            float v1 = std::max(0.0f, (float)series[s][offset + i1] / (float)max_v);
            float x0 = gx + 12.0f + ((float)i / (float)(count - 1)) * (gw - 24.0f);
            float x1 = gx + 12.0f + ((float)(i + 1) / (float)(count - 1)) * (gw - 24.0f);
            float y0 = gy + gh - 14.0f - v0 * (gh - 28.0f);
            float y1 = gy + gh - 14.0f - v1 * (gh - 28.0f);
            b.line(x0, y0, x1, y1, 2.2f, lc);
        }
        // Legend item
        float lx = gx + s * 138.0f;
        b.rect(lx, gy + gh + 20.0f, 16.0f, 6.0f, lc);
        b.text(lx + 22.0f, gy + gh + 11.0f, loc_str(lang, sids[s]), false, 0.68f, rgba(COL_TEXT, 0.92f));
    }

#ifdef PSP_BUILD
    b.text_center(640.0f, 588.0f, lang == LANG_IT ? "X: 10Y / 120Y   •   O: Chiudi" : "X: 10Y / 120Y   •   O: Close", false, 0.72f, rgba(COL_MUTED, 0.9f));
#else
    b.text_center(640.0f, 588.0f, "A: 10Y / 120Y   •   B: Chiudi", false, 0.72f, rgba(COL_MUTED, 0.9f));
#endif
}

static void draw_query(UiBuilder &b, const UiState &ui) {
    const Language lang = ui.lang;
    b.glass_panel(836.0f, 128.0f, 412.0f, 356.0f, 14.0f, COL_ACCENT, 0.92f);
    b.text(862.0f, 148.0f, loc_str(lang, STR_QUERY_TITLE), true, 0.78f, rgba(COL_ACCENT, 1.0f));
    char pos[32]; snprintf(pos, sizeof(pos), "(%d, %d)", ui.query.x, ui.query.y);
    b.text_right(1222.0f, 152.0f, pos, false, 0.76f, rgba(COL_MUTED, 1.0f));

    const char *labels[7] = {
        loc_str(lang, STR_QUERY_ZONE), loc_str(lang, STR_QUERY_POWER), loc_str(lang, STR_QUERY_DENSITY),
        loc_str(lang, STR_QUERY_VALUE), loc_str(lang, STR_QUERY_CRIME), loc_str(lang, STR_QUERY_POLL),
        loc_str(lang, STR_QUERY_GROWTH)
    };
    const char *values[7] = {
        loc_tile_kind_name(lang, ui.query.tile),
        loc_str(lang, ui.query.powered ? STR_HUD_POWER_OK : STR_HUD_NO_POWER),
        loc_density_name(lang, ui.query.density),
        loc_value_name(lang, ui.query.value),
        loc_crime_name(lang, ui.query.crime),
        loc_poll_name(lang, ui.query.pollution),
        loc_growth_name(lang, ui.query.growth)
    };
    for (int i = 0; i < 7; ++i) {
        float y = 200.0f + i * 34.0f;
        b.text(862.0f, y, labels[i], false, 0.78f, rgba(COL_MUTED, 1.0f));
        uint32_t vc = COL_TEXT;
        if (i == 1) vc = ui.query.powered ? COL_EMERALD : COL_RED;
        b.text_right(1222.0f, y, values[i], false, 0.80f, rgba(vc, 1.0f));
    }
    b.text_center(1042.0f, 450.0f, loc_str(lang, STR_HINT_BACK), false, 0.68f, rgba(COL_MUTED, 0.9f));
}

static void draw_list_screen(UiBuilder &b, const UiState &ui, bool is_scenarios) {
    const Language lang = ui.lang;
    b.rect(0, 0, 1280, 720, { 0, 0, 0, 0.55f });
    b.glass_panel(260.0f, 88.0f, 760.0f, 548.0f, 16.0f, COL_ACCENT, 0.94f);
    b.text_center(640.0f, 112.0f, loc_str(lang, is_scenarios ? STR_MENU_SCENARIOS : STR_MENU_CLASSIC), true, 0.92f, rgba(COL_ACCENT, 1.0f));

    int total = is_scenarios ? (int)EMBEDDED_SCENARIO_COUNT : (int)EMBEDDED_CITY_COUNT;
    const int vis = 8;
    int start = std::max(0, std::min(std::max(0, total - vis), ui.list_scroll));
    for (int k = 0; k < vis && start + k < total; ++k) {
        int idx = start + k;
        bool sel = (idx == ui.menu_idx);
        float y = 166.0f + k * 52.0f;
        b.round_rect(294.0f, y, 692.0f, 44.0f, 9.0f, rgba(sel ? COL_ACCENT : COL_PANEL_HI, sel ? 0.92f : 0.72f));
        Color tc = sel ? Color{ 0.04f, 0.07f, 0.12f, 1.0f } : rgba(COL_TEXT, 0.96f);
        Color sc = sel ? Color{ 0.08f, 0.12f, 0.20f, 0.88f } : rgba(COL_MUTED, 0.95f);
        if (is_scenarios) {
            const EmbeddedScenario &es = EMBEDDED_SCENARIOS[idx];
#ifdef PSP_BUILD
            b.text(314.0f, y + 1.0f, es.name, true, 0.56f, tc);
            b.text(314.0f, y + 25.0f, loc_scenario_desc(lang, es.id), false, 0.58f, sc);
#else
            b.text(314.0f, y + 6.0f, es.name, true, 0.64f, tc);
            b.text(314.0f, y + 24.0f, loc_scenario_desc(lang, es.id), false, 0.62f, sc);
#endif
        } else {
            const EmbeddedCity &ec = EMBEDDED_CITIES[idx];
            b.text(314.0f, y + 8.0f, ec.display_name, true, 0.64f, tc);
            char meta[64];
            snprintf(meta, sizeof(meta), "%d  •  $%d  •  %s %d", ec.start_year, ec.initial_funds,
                     loc_str(lang, STR_CITY_DEV), ec.developed_tiles);
            b.text_right(966.0f, y + 11.0f, meta, false, 0.68f, sc);
        }
    }
    b.text_center(640.0f, 598.0f, loc_str(lang, STR_HINT_MENU), false, 0.70f, rgba(COL_MUTED, 0.9f));
}

static void draw_disasters(UiBuilder &b, const UiState &ui) {
    const Language lang = ui.lang;
    b.rect(0, 0, 1280, 720, { 0, 0, 0, 0.48f });
    b.glass_panel(430.0f, 140.0f, 420.0f, 430.0f, 16.0f, COL_RED, 0.94f);
    b.text_center(640.0f, 164.0f, loc_str(lang, STR_DIS_TITLE), true, 0.88f, rgba(COL_RED, 1.0f));
    static const StringId IDS[6] = {
        STR_DIS_FIRE, STR_DIS_FLOOD, STR_DIS_TORNADO, STR_DIS_QUAKE, STR_DIS_MONSTER, STR_DIS_MELTDOWN
    };
    for (int i = 0; i < 6; ++i) {
        bool sel = (i == ui.menu_idx);
        float y = 222.0f + i * 50.0f;
        b.round_rect(466.0f, y, 348.0f, 42.0f, 9.0f, rgba(sel ? COL_RED : COL_PANEL_HI, sel ? 0.90f : 0.72f));
        b.text_center(640.0f, y + 10.0f, loc_str(lang, IDS[i]), false, 0.86f,
                      sel ? Color{ 0.05f, 0.05f, 0.05f, 1.0f } : rgba(COL_TEXT, 0.94f));
    }
    b.text_center(640.0f, 536.0f, loc_str(lang, STR_HINT_BACK), false, 0.70f, rgba(COL_MUTED, 0.9f));
}

static void draw_save_load(UiBuilder &b, const UiState &ui, bool saving) {
    const Language lang = ui.lang;
    b.rect(0, 0, 1280, 720, { 0, 0, 0, 0.50f });
    b.glass_panel(360.0f, 150.0f, 560.0f, 410.0f, 16.0f, COL_ACCENT, 0.94f);
    b.text_center(640.0f, 174.0f, loc_str(lang, saving ? STR_SAVE_TITLE : STR_LOAD_TITLE), true, 0.90f, rgba(COL_ACCENT, 1.0f));
    for (int i = 0; i < 4; ++i) {
        bool sel = (i == ui.menu_idx);
        float y = 236.0f + i * 68.0f;
        b.round_rect(396.0f, y, 488.0f, 56.0f, 10.0f, rgba(sel ? COL_ACCENT : COL_PANEL_HI, sel ? 0.90f : 0.78f));
        Color tc = sel ? Color{ 0.04f, 0.07f, 0.12f, 1.0f } : rgba(COL_TEXT, 0.96f);
        char lbl[96];
        if (ui.slots[i].used) {
            snprintf(lbl, sizeof(lbl), "%s %d  •  %s  (%d, $%d)", loc_str(lang, STR_SAVE_SLOT), i + 1,
                     ui.slots[i].name, ui.slots[i].year, ui.slots[i].funds);
        } else {
            snprintf(lbl, sizeof(lbl), "%s %d  •  %s", loc_str(lang, STR_SAVE_SLOT), i + 1, loc_str(lang, STR_SAVE_EMPTY));
        }
        b.text(420.0f, y + 16.0f, lbl, false, 0.84f, tc);
    }
    b.text_center(640.0f, 524.0f, loc_str(lang, STR_HINT_BACK), false, 0.70f, rgba(COL_MUTED, 0.9f));
}

static void draw_options(UiBuilder &b, const UiState &ui) {
    const Language lang = ui.lang;
    b.rect(0, 0, 1280, 720, { 0, 0, 0, 0.50f });
    b.glass_panel(310.0f, 82.0f, 660.0f, 556.0f, 16.0f, COL_ACCENT, 0.94f);
    b.text_center(640.0f, 104.0f, loc_str(lang, STR_OPT_TITLE), true, 0.92f, rgba(COL_ACCENT, 1.0f));

    static const StringId time_ids[4] = { STR_TIME_AUTO, STR_TIME_DAY, STR_TIME_SUNSET, STR_TIME_NIGHT };
    static const StringId cam_ids[4] = { STR_CAM_DIORAMA, STR_CAM_ISO, STR_CAM_TOPDOWN, STR_CAM_CINEMATIC };
    char sfx_b[16], mus_b[16];
    snprintf(sfx_b, sizeof(sfx_b), "%d%%", (int)(ui.sfx_volume * 100.0f + 0.5f));
    snprintf(mus_b, sizeof(mus_b), "%d%%", (int)(ui.music_volume * 100.0f + 0.5f));

    const char *labels[9] = {
        loc_str(lang, STR_OPT_LANG), loc_str(lang, STR_OPT_TIME), loc_str(lang, STR_OPT_CAM),
        loc_str(lang, STR_OPT_AUTO_BUDGET), loc_str(lang, STR_OPT_AUTO_DOZE), loc_str(lang, STR_OPT_AUTO_DISASTER),
        loc_str(lang, STR_OPT_SFX_VOL), loc_str(lang, STR_OPT_MUSIC_VOL), loc_str(lang, STR_OPT_INVERT_CAM)
    };
    const char *vals[9] = {
        (lang == LANG_IT) ? "Italiano" : "English",
        loc_str(lang, time_ids[ui.time_preset]),
        loc_str(lang, cam_ids[ui.cam_preset]),
        loc_str(lang, ui.auto_budget ? STR_OPT_ON : STR_OPT_OFF),
        loc_str(lang, ui.auto_bulldoze ? STR_OPT_ON : STR_OPT_OFF),
        loc_str(lang, ui.auto_disasters ? STR_OPT_ON : STR_OPT_OFF),
        sfx_b, mus_b,
        loc_str(lang, ui.invert_cam ? STR_OPT_ON : STR_OPT_OFF)
    };
    for (int i = 0; i < 9; ++i) {
        bool sel = (i == ui.menu_idx);
        float y = 160.0f + i * 48.0f;
        b.round_rect(344.0f, y, 592.0f, 40.0f, 9.0f, rgba(sel ? COL_PANEL_HI : 0x101929, 0.90f));
        if (sel) b.rect(344.0f, y + 6.0f, 4.0f, 28.0f, rgba(COL_ACCENT, 1.0f));
        b.text(364.0f, y + 8.0f, labels[i], false, 0.84f, rgba(sel ? COL_ACCENT : COL_TEXT, 1.0f));
        b.text_right(912.0f, y + 8.0f, vals[i], true, 0.60f, rgba(sel ? COL_GOLD : COL_TEXT, 0.96f));
    }
    b.text_center(640.0f, 602.0f, loc_str(lang, STR_HINT_BACK), false, 0.70f, rgba(COL_MUTED, 0.9f));
}

static void draw_new_city(UiBuilder &b, const UiState &ui) {
    const Language lang = ui.lang;
    b.glass_panel(30.0f, 520.0f, 540.0f, 168.0f, 14.0f, COL_EMERALD, 0.90f);
    b.text(54.0f, 538.0f, loc_str(lang, STR_MENU_NEW_CITY), true, 0.82f, rgba(COL_EMERALD, 1.0f));
    static const StringId DIFFS[3] = { STR_DIFF_EASY, STR_DIFF_MED, STR_DIFF_HARD };
    for (int i = 0; i < 3; ++i) {
        bool sel = (i == ui.new_difficulty);
        float x = 52.0f + i * 168.0f;
        b.round_rect(x, 586.0f, 158.0f, 40.0f, 8.0f, rgba(sel ? COL_EMERALD : COL_PANEL_HI, sel ? 0.92f : 0.82f));
        b.text_center(x + 79.0f, 595.0f, loc_str(lang, DIFFS[i]), false, 0.68f,
                      sel ? Color{ 0.04f, 0.07f, 0.12f, 1.0f } : rgba(COL_TEXT, 0.92f));
    }
    char hints[96];
    snprintf(hints, sizeof(hints), "%s   •   %s   •   %s", loc_str(lang, STR_NEW_REGEN), loc_str(lang, STR_NEW_START), loc_str(lang, STR_HINT_BACK));
    b.text(54.0f, 646.0f, hints, false, 0.68f, rgba(COL_MUTED, 0.95f));
}

void build_ui(const Micropolis &sim, const UiState &ui, UiDrawList &dl) {
    dl.clear();
    UiBuilder b{ dl };

    switch (ui.screen) {
    case SCR_TITLE:          draw_title(b, ui); break;
    case SCR_NEW_CITY:       draw_new_city(b, ui); break;
    case SCR_SCENARIOS:      draw_list_screen(b, ui, true); break;
    case SCR_CLASSIC_CITIES: draw_list_screen(b, ui, false); break;
    case SCR_PLAYING:        draw_hud(b, sim, ui); break;
    case SCR_PAUSE:          draw_hud(b, sim, ui); draw_pause(b, ui); break;
    case SCR_BUDGET:         draw_hud(b, sim, ui); draw_budget(b, sim, ui); break;
    case SCR_EVAL:           draw_hud(b, sim, ui); draw_eval(b, sim, ui); break;
    case SCR_GRAPHS:         draw_hud(b, sim, ui); draw_graphs(b, sim, ui); break;
    case SCR_QUERY:          draw_hud(b, sim, ui); draw_query(b, ui); break;
    case SCR_DISASTERS:      draw_hud(b, sim, ui); draw_disasters(b, ui); break;
    case SCR_SAVE:           draw_hud(b, sim, ui); draw_save_load(b, ui, true); break;
    case SCR_LOAD:           draw_save_load(b, ui, false); break;
    case SCR_OPTIONS:        draw_options(b, ui); break;
    }
}
