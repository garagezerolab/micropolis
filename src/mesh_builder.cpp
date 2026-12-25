#include "mesh_builder.h"
#include "model_library.h"
#include "textures.h"
#include "micropolis.h"

#include <algorithm>
#include <cmath>
#include <cstdlib>

namespace {

static const float WATER_Y = -0.22f;
static const float PI_F = 3.14159265f;
static inline float clampf(float v, float lo, float hi) { return v < lo ? lo : (v > hi ? hi : v); }
static std::vector<ChunkInstance> *g_inst_sink = nullptr;

static inline void emit_inst(ModelId id, float px, float py, float pz, float sx, float sy, float sz,
                             float yaw, float tr = 1.0f, float tg = 1.0f, float tb = 1.0f, float em_flag = 0.0f) {
    if (!g_inst_sink) return;
    ChunkInstance ci{};
    ci.model_id = (uint16_t)id;
    ci.px = px; ci.py = py; ci.pz = pz;
    ci.sx = sx; ci.sy = sy; ci.sz = sz;
    ci.yaw = yaw;
    ci.tr = tr; ci.tg = tg; ci.tb = tb;
    ci.emissive = em_flag;
    g_inst_sink->push_back(ci);
}

static inline uint32_t tile_hash(int x, int y, int salt) {
    uint32_t h = (uint32_t)(x * 374761393u + y * 668265263u + salt * 1442695041u);
    h = (h ^ (h >> 13)) * 1274126177u;
    return h ^ (h >> 16);
}

static inline float tile_rand01(int x, int y, int salt) {
    return (float)(tile_hash(x, y, salt) & 0xFFFFu) / 65535.0f;
}

static inline int raw_tile(const Micropolis &sim, int x, int y) {
    if (x < 0 || y < 0 || x >= WORLD_W || y >= WORLD_H) return DIRT;
    return (int)(sim.map[x][y] & LOMASK);
}

static inline int raw_flags(const Micropolis &sim, int x, int y) {
    if (x < 0 || y < 0 || x >= WORLD_W || y >= WORLD_H) return 0;
    return (int)sim.map[x][y];
}

static inline bool is_water(int t) {
    return (t >= RIVER && t <= LASTRIVEDGE) || (t >= FLOOD && t <= FLOOD + 3);
}

static inline bool is_natural_bank_tile(int t) {
    return t == DIRT || (t >= TREEBASE && t <= UNUSED_TRASH2) || (t >= WOODS2 && t <= WOODS5) ||
           (t >= FOUNTAIN && t <= FOUNTAIN + 3);
}

static inline bool is_drawbridge_open_tile(int t) {
    if ((t >= HBRDG0 && t <= HBRDG3) || (t >= VBRDG0 && t <= VBRDG3)) return true;
    if (t == BRWH || t == BRWV) return true;
    return (t >= ROADBASE && t <= BRWXXX7 && (t & 15) == 15);
}

static inline bool is_road_bridge_tile(int t) {
    if (is_drawbridge_open_tile(t)) return true;
    if (t >= ROADBASE && t <= LASTROAD && ((t & 15) == 0 || (t & 15) == 1)) return true;
    return false;
}

static inline bool is_bridge_horiz(int t) {
    if (t == BRWH || (t >= HBRDG0 && t <= HBRDG3)) return true;
    if (t == BRWV || (t >= VBRDG0 && t <= VBRDG3)) return false;
    return ((t & 15) == 0);
}

static inline bool is_road_tile(int t) {
    if (t >= ROADBASE && t <= BRWXXX7) return true;
    if (t == HRAILROAD || t == VRAILROAD) return true;
    if (t >= HBRDG0 && t <= HBRDG3) return true;
    if (t >= VBRDG0 && t <= VBRDG3) return true;
    return false;
}

static inline bool is_bridge_tile(int t) {
    return is_road_bridge_tile(t);
}

static inline bool is_rail_tile(int t) {
    if (t >= RAILBASE && t <= LASTRAIL) return true;
    if (t == RAILHPOWERV || t == RAILVPOWERH) return true;
    return false;
}

static inline bool is_power_connect(int t) {
    if (t >= POWERBASE && t <= LASTPOWER) return true;
    if (t == HROADPOWER || t == VROADPOWER || t == RAILHPOWERV || t == RAILVPOWERH) return true;
    if (t >= RESBASE && t <= LASTZONE) return true;
    if (t >= CHURCH1BASE && t <= CHURCH7LAST) return true;
    return false;
}

static inline bool is_wire_only(int t) {
    return (t >= POWERBASE && t <= LASTPOWER) || t == HROADPOWER || t == VROADPOWER ||
           t == RAILHPOWERV || t == RAILVPOWERH;
}

// Fast triangle/quad emitter with automatic CCW winding aligned to normal.
struct MeshOut {
    std::vector<WorldVertex> &v;

    void emit_vert(float x, float y, float z, float r, float g, float b, float a,
                   float nx, float ny, float nz, float mat, int cell, float lu, float lv) {
        float u, vv;
        atlas_uv(cell, lu, lv, &u, &vv);
        WorldVertex wv = { x, y, z, r, g, b, a, nx, ny, nz, mat, u, vv };
        v.push_back(wv);
    }

    void tri(float ax, float ay, float az, float bx, float by, float bz, float cx, float cy, float cz,
             float r, float g, float b, float a, float nx, float ny, float nz, float mat, int cell,
             float u0, float v0, float u1, float v1, float u2, float v2) {
        // Check winding against (nx, ny, nz)
        float ux = bx - ax, uy = by - ay, uz = bz - az;
        float vx = cx - ax, vy = cy - ay, vz = cz - az;
        float fnx = uy * vz - uz * vy;
        float fny = uz * vx - ux * vz;
        float fnz = ux * vy - uy * vx;
        float dot = fnx * nx + fny * ny + fnz * nz;
        if (dot >= 0.0f) {
            emit_vert(ax, ay, az, r, g, b, a, nx, ny, nz, mat, cell, u0, v0);
            emit_vert(bx, by, bz, r, g, b, a, nx, ny, nz, mat, cell, u1, v1);
            emit_vert(cx, cy, cz, r, g, b, a, nx, ny, nz, mat, cell, u2, v2);
        } else {
            emit_vert(ax, ay, az, r, g, b, a, nx, ny, nz, mat, cell, u0, v0);
            emit_vert(cx, cy, cz, r, g, b, a, nx, ny, nz, mat, cell, u2, v2);
            emit_vert(bx, by, bz, r, g, b, a, nx, ny, nz, mat, cell, u1, v1);
        }
    }

    void quad(float ax, float ay, float az, float bx, float by, float bz,
              float cx, float cy, float cz, float dx, float dy, float dz,
              float r, float g, float b, float a, float nx, float ny, float nz, float mat, int cell,
              float u0, float v0, float u1, float v1) {
        tri(ax, ay, az, bx, by, bz, cx, cy, cz, r, g, b, a, nx, ny, nz, mat, cell,
            u0, v0, u1, v0, u1, v1);
        tri(ax, ay, az, cx, cy, cz, dx, dy, dz, r, g, b, a, nx, ny, nz, mat, cell,
            u0, v0, u1, v1, u0, v1);
    }

    void top_rect(float x0, float z0, float x1, float z1, float y,
                  float r, float g, float b, float a, float mat, int cell, float uv_s = 1.0f, float uv_t = 1.0f) {
        quad(x0, y, z1, x1, y, z1, x1, y, z0, x0, y, z0,
             r, g, b, a, 0.0f, 1.0f, 0.0f, mat, cell, 0.0f, 0.0f, uv_s, uv_t);
    }

    // Vertical wall from (ax,az) to (bx,bz); with 512x512 real CC0 photo facades, 2.4x2.2 bays keep sharp windows & low RAM!
    void wall_face(float ax, float az, float bx, float bz, float y0, float y1,
                   float r, float g, float b, float a, float nx, float nz,
                   float mat, int cell, float wu, float wv) {
        float len = sqrtf((bx - ax) * (bx - ax) + (bz - az) * (bz - az));
        int nh = 1, nv = 1;
        if (mat == MAT_WINDOW) {
            nh = std::max(1, (int)(len / 2.4f + 0.5f));
            nv = std::max(1, (int)((y1 - y0) / 2.2f + 0.5f));
        }
        for (int j = 0; j < nv; ++j) {
            float h0 = y0 + (y1 - y0) * (float)j / (float)nv;
            float h1 = y0 + (y1 - y0) * (float)(j + 1) / (float)nv;
            for (int i = 0; i < nh; ++i) {
                float s0 = (float)i / (float)nh, s1 = (float)(i + 1) / (float)nh;
                float px0 = ax + (bx - ax) * s0, pz0 = az + (bz - az) * s0;
                float px1 = ax + (bx - ax) * s1, pz1 = az + (bz - az) * s1;
                quad(px0, h0, pz0, px1, h0, pz1, px1, h1, pz1, px0, h1, pz0,
                     r, g, b, a, nx, 0.0f, nz, mat, cell, 0.0f, 0.0f, wu, wv);
            }
        }
    }

    // Complete box with independent top & side materials (perfect for buildings with window walls + solid roofs!)
    void box(float x0, float y0, float z0, float x1, float y1, float z1,
             float wr, float wg, float wb, float tr, float tg, float tb,
             int wall_cell, float wall_mat, int top_cell, float top_mat,
             float wall_u = 1.0f, float wall_v = 1.0f, float alpha = 1.0f, bool draw_top = true) {
        // Subtle vertical ambient occlusion darkening near ground base
        float ao = (y0 <= 0.05f) ? 0.86f : 1.0f;
        float r0 = wr * ao, g0 = wg * ao, b0 = wb * ao;
        // Walls: window facades are tiled into ~square floor/bay panels so windows keep realistic proportions
        wall_face(x0, z1, x1, z1, y0, y1, r0, g0, b0, alpha, 0.0f, 1.0f, wall_mat, wall_cell, wall_u, wall_v);   // +Z
        wall_face(x1, z0, x0, z0, y0, y1, r0, g0, b0, alpha, 0.0f, -1.0f, wall_mat, wall_cell, wall_u, wall_v);  // -Z
        wall_face(x1, z1, x1, z0, y0, y1, r0, g0, b0, alpha, 1.0f, 0.0f, wall_mat, wall_cell, wall_u, wall_v);   // +X
        wall_face(x0, z0, x0, z1, y0, y1, r0, g0, b0, alpha, -1.0f, 0.0f, wall_mat, wall_cell, wall_u, wall_v);  // -X
        if (draw_top) {
            top_rect(x0, z0, x1, z1, y1, tr, tg, tb, alpha, top_mat, top_cell, 1.0f, 1.0f);
        }
    }

    // Simple solid-colored box helper (note: box() never emits bottom faces, saving ~17% verts globally!)
    void sbox(float x0, float y0, float z0, float x1, float y1, float z1,
              float r, float g, float b, float mat = MAT_MATTE, int cell = CELL_WHITE, float alpha = 1.0f) {
        box(x0, y0, z0, x1, y1, z1, r, g, b, r * 1.06f, g * 1.06f, b * 1.06f,
            cell, mat, cell, mat, 1.0f, 1.0f, alpha, true);
    }

    // Slab with dark gravel/membrane roof texture (replaces overly bright flat white rooftops)
    void roof_cap(float x0, float z0, float x1, float z1, float y, float shade = 0.44f) {
        top_rect(x0, z0, x1, z1, y, shade, shade + 0.01f, shade + 0.03f, 1.0f, MAT_MATTE, CELL_GRAVEL);
    }

    // Pitched gabled roof (axis 0 = ridge along X, axis 1 = ridge along Z)
    void gable_roof(float x0, float z0, float x1, float z1, float y0, float y1, int axis,
                    float rr, float rg, float rb, float gr, float gg, float gb, int cell = CELL_SHINGLE) {
        if (axis == 0) {
            float zm = (z0 + z1) * 0.5f;
            // Front slope (+Z/+Y)
            float len = sqrtf((zm - z0) * (zm - z0) + (y1 - y0) * (y1 - y0));
            float ny = (zm - z0) / len, nz = (y1 - y0) / len;
            quad(x0, y0, z1, x1, y0, z1, x1, y1, zm, x0, y1, zm,
                 rr, rg, rb, 1.0f, 0.0f, ny, nz, MAT_MATTE, cell, 0, 0, 1, 1);
            // Back slope (-Z/+Y)
            quad(x1, y0, z0, x0, y0, z0, x0, y1, zm, x1, y1, zm,
                 rr * 0.94f, rg * 0.94f, rb * 0.94f, 1.0f, 0.0f, ny, -nz, MAT_MATTE, cell, 0, 0, 1, 1);
            // Gable ends
            tri(x0, y0, z0, x0, y0, z1, x0, y1, zm, gr, gg, gb, 1.0f, -1, 0, 0, MAT_MATTE, CELL_WHITE, 0,0,1,0,0.5f,1);
            tri(x1, y0, z1, x1, y0, z0, x1, y1, zm, gr, gg, gb, 1.0f,  1, 0, 0, MAT_MATTE, CELL_WHITE, 0,0,1,0,0.5f,1);
        } else {
            float xm = (x0 + x1) * 0.5f;
            float len = sqrtf((xm - x0) * (xm - x0) + (y1 - y0) * (y1 - y0));
            float ny = (xm - x0) / len, nx = (y1 - y0) / len;
            quad(x1, y0, z1, x1, y0, z0, xm, y1, z0, xm, y1, z1,
                 rr, rg, rb, 1.0f, nx, ny, 0.0f, MAT_MATTE, cell, 0, 0, 1, 1);
            quad(x0, y0, z0, x0, y0, z1, xm, y1, z1, xm, y1, z0,
                 rr * 0.94f, rg * 0.94f, rb * 0.94f, 1.0f, -nx, ny, 0.0f, MAT_MATTE, cell, 0, 0, 1, 1);
            tri(x0, y0, z1, x1, y0, z1, xm, y1, z1, gr, gg, gb, 1.0f, 0, 0,  1, MAT_MATTE, CELL_WHITE, 0,0,1,0,0.5f,1);
            tri(x1, y0, z0, x0, y0, z0, xm, y1, z0, gr, gg, gb, 1.0f, 0, 0, -1, MAT_MATTE, CELL_WHITE, 0,0,1,0,0.5f,1);
        }
    }

    // Pyramid / hip spire with exact analytic slope normals (fixes skewed shading on steep spires vs wide mounds)
    void pyramid(float cx, float cz, float half_w, float half_d, float y0, float y1,
                 float r, float g, float b, float mat = MAT_MATTE, int cell = CELL_WHITE) {
        float x0 = cx - half_w, x1 = cx + half_w, z0 = cz - half_d, z1 = cz + half_d;
        float dy = fmaxf(0.001f, y1 - y0);
        float l_z = sqrtf(half_d * half_d + dy * dy);
        float ny_z = half_d / l_z, nz_z = dy / l_z;
        float l_x = sqrtf(half_w * half_w + dy * dy);
        float ny_x = half_w / l_x, nx_x = dy / l_x;
        tri(x0, y0, z1, x1, y0, z1, cx, y1, cz, r, g, b, 1.0f,  0.0f, ny_z,  nz_z, mat, cell, 0,0,1,0,0.5f,1);
        tri(x1, y0, z0, x0, y0, z0, cx, y1, cz, r, g, b, 1.0f,  0.0f, ny_z, -nz_z, mat, cell, 0,0,1,0,0.5f,1);
        tri(x1, y0, z1, x1, y0, z0, cx, y1, cz, r, g, b, 1.0f,  nx_x, ny_x,  0.0f, mat, cell, 0,0,1,0,0.5f,1);
        tri(x0, y0, z0, x0, y0, z1, cx, y1, cz, r, g, b, 1.0f, -nx_x, ny_x,  0.0f, mat, cell, 0,0,1,0,0.5f,1);
    }

    // Tapered cylinder / cooling tower / chimney / dome base with smooth per-vertex normals & seamless planar cap UVs
    void frustum(float cx, float cz, float r0, float r1, float y0, float y1, int segs,
                 float r, float g, float b, float mat = MAT_MATTE, int cell = CELL_WHITE, bool cap_top = true) {
        float ny = (r0 - r1) / fmaxf(0.01f, y1 - y0);
        float nl = sqrtf(1.0f + ny * ny);
        float ny_n = ny / nl;
        for (int i = 0; i < segs; ++i) {
            float a0 = (float)i * (2.0f * PI_F / (float)segs);
            float a1 = (float)(i + 1) * (2.0f * PI_F / (float)segs);
            float c0 = cosf(a0), s0 = sinf(a0);
            float c1 = cosf(a1), s1 = sinf(a1);
            float nx0 = c0 / nl, nz0 = s0 / nl;
            float nx1 = c1 / nl, nz1 = s1 / nl;
            float u0 = (float)i / (float)segs, u1 = (float)(i + 1) / (float)segs;
            // CCW outward side quad (2 triangles with smooth per-corner normals)
            emit_vert(cx + c0 * r0, y0, cz + s0 * r0, r, g, b, 1.0f, nx0, ny_n, nz0, mat, cell, u0, 1.0f);
            emit_vert(cx + c0 * r1, y1, cz + s0 * r1, r, g, b, 1.0f, nx0, ny_n, nz0, mat, cell, u0, 0.0f);
            emit_vert(cx + c1 * r1, y1, cz + s1 * r1, r, g, b, 1.0f, nx1, ny_n, nz1, mat, cell, u1, 0.0f);

            emit_vert(cx + c0 * r0, y0, cz + s0 * r0, r, g, b, 1.0f, nx0, ny_n, nz0, mat, cell, u0, 1.0f);
            emit_vert(cx + c1 * r1, y1, cz + s1 * r1, r, g, b, 1.0f, nx1, ny_n, nz1, mat, cell, u1, 0.0f);
            emit_vert(cx + c1 * r0, y0, cz + s1 * r0, r, g, b, 1.0f, nx1, ny_n, nz1, mat, cell, u1, 1.0f);

            if (cap_top) {
                tri(cx, y1, cz, cx + c1 * r1, y1, cz + s1 * r1, cx + c0 * r1, y1, cz + s0 * r1,
                    r * 1.05f, g * 1.05f, b * 1.05f, 1.0f, 0, 1, 0, mat, cell,
                    0.5f, 0.5f, 0.5f + 0.45f * c1, 0.5f + 0.45f * s1, 0.5f + 0.45f * c0, 0.5f + 0.45f * s0);
            }
        }
    }

    // Stylized smooth dome
    void dome(float cx, float cz, float rad, float y0, float h, int segs, float r, float g, float b) {
        const float r1 = rad * 0.78f, r2 = rad * 0.42f;
        const float y1 = y0 + h * 0.48f, y2 = y0 + h * 0.84f, y3 = y0 + h;
        frustum(cx, cz, rad, r1, y0, y1, segs, r, g, b, MAT_MATTE, CELL_WHITE, false);
        frustum(cx, cz, r1, r2, y1, y2, segs, r * 1.04f, g * 1.04f, b * 1.04f, MAT_MATTE, CELL_WHITE, false);
        frustum(cx, cz, r2, 0.02f, y2, y3, segs, r * 1.08f, g * 1.08f, b * 1.08f, MAT_MATTE, CELL_WHITE, true);
    }

    // ---- Architectural detail kit (realistic silhouettes: parapets, cornices, columns, awnings, rooftop gear) ----

    // Raised roof-edge parapet ring
    void parapet(float x0, float z0, float x1, float z1, float y, float h, float t,
                 float r, float g, float b) {
        sbox(x0, y, z0, x1, y + h, z0 + t, r, g, b);
        sbox(x0, y, z1 - t, x1, y + h, z1, r, g, b);
        sbox(x0, y, z0 + t, x0 + t, y + h, z1 - t, r, g, b);
        sbox(x1 - t, y, z0 + t, x1, y + h, z1 - t, r, g, b);
    }

    // Overhanging perimeter cornice ring (hollow center eliminates ALL coplanar Z-fighting with flat roofs!)
    void cornice(float x0, float z0, float x1, float z1, float y, float h, float over,
                 float r, float g, float b) {
        sbox(x0 - over, y, z0 - over, x1 + over, y + h, z0, r, g, b);
        sbox(x0 - over, y, z1, x1 + over, y + h, z1 + over, r, g, b);
        sbox(x0 - over, y, z0, x0, y + h, z1, r, g, b);
        sbox(x1, y, z0, x1 + over, y + h, z1, r, g, b);
    }

    // Four structural corner piers slightly proud of the facade
    void corner_columns(float x0, float z0, float x1, float z1, float y0, float y1, float t,
                        float r, float g, float b) {
        const float p = t * 0.45f;
        sbox(x0 - p, y0, z0 - p, x0 + t, y1, z0 + t, r, g, b);
        sbox(x1 - t, y0, z0 - p, x1 + p, y1, z0 + t, r, g, b);
        sbox(x0 - p, y0, z1 - t, x0 + t, y1, z1 + p, r, g, b);
        sbox(x1 - t, y0, z1 - t, x1 + p, y1, z1 + p, r, g, b);
    }

    // Rooftop AC unit with fan housing
    void hvac(float cx, float cz, float y, float s) {
        sbox(cx - 0.17f * s, y, cz - 0.12f * s, cx + 0.17f * s, y + 0.14f * s, cz + 0.12f * s,
             0.70f, 0.72f, 0.75f, MAT_MATTE, CELL_METAL);
        frustum(cx - 0.07f * s, cz, 0.055f * s, 0.05f * s, y + 0.14f * s, y + 0.18f * s, 6,
                0.26f, 0.28f, 0.30f, MAT_MATTE, CELL_WHITE, true);
    }

    // Rooftop wooden water tank on legs
    void water_tank(float cx, float cz, float y, float s) {
        const float l = 0.10f * s;
        sbox(cx - l, y, cz - l, cx - l + 0.02f * s, y + 0.12f * s, cz - l + 0.02f * s, 0.30f, 0.30f, 0.32f);
        sbox(cx + l - 0.02f * s, y, cz - l, cx + l, y + 0.12f * s, cz - l + 0.02f * s, 0.30f, 0.30f, 0.32f);
        sbox(cx - l, y, cz + l - 0.02f * s, cx - l + 0.02f * s, y + 0.12f * s, cz + l, 0.30f, 0.30f, 0.32f);
        sbox(cx + l - 0.02f * s, y, cz + l - 0.02f * s, cx + l, y + 0.12f * s, cz + l, 0.30f, 0.30f, 0.32f);
        frustum(cx, cz, 0.12f * s, 0.12f * s, y + 0.12f * s, y + 0.30f * s, 8, 0.52f, 0.36f, 0.24f, MAT_MATTE, CELL_BRICK, false);
        frustum(cx, cz, 0.13f * s, 0.01f * s, y + 0.30f * s, y + 0.38f * s, 8, 0.36f, 0.30f, 0.28f, MAT_MATTE, CELL_METAL, false);
    }

    // Sloped striped awning over a storefront; dirz = +1 faces +Z, -1 faces -Z
    void awning_z(float xa, float xb, float z, float dirz, float y, float drop, float depth,
                  float r, float g, float b) {
        const float zf = z + dirz * depth;
        const float nl = sqrtf(depth * depth + drop * drop);
        quad(xa, y, z, xb, y, z, xb, y - drop, zf, xa, y - drop, zf,
             r, g, b, 1.0f, 0.0f, depth / nl, dirz * drop / nl, MAT_MATTE, CELL_WHITE, 0, 0, 1, 1);
        quad(xa, y - drop, zf, xb, y - drop, zf, xb, y - 0.012f, z, xa, y - 0.012f, z,
             r * 0.55f, g * 0.55f, b * 0.55f, 1.0f, 0.0f, -0.7f, -dirz * 0.7f, MAT_MATTE, CELL_WHITE, 0, 0, 1, 1);
        // front valance
        quad(xa, y - drop, zf, xb, y - drop, zf, xb, y - drop - 0.035f, zf, xa, y - drop - 0.035f, zf,
             r * 0.9f, g * 0.9f, b * 0.9f, 1.0f, 0.0f, 0.0f, dirz, MAT_MATTE, CELL_WHITE, 0, 0, 1, 1);
    }

    // Door slab on a +Z (dirz=+1) or -Z facade
    void door_z(float cx, float z, float dirz, float hw, float h, float r, float g, float b) {
        if (dirz > 0.0f) sbox(cx - hw, 0.02f, z, cx + hw, h, z + 0.03f, r, g, b);
        else             sbox(cx - hw, 0.02f, z - 0.03f, cx + hw, h, z, r, g, b);
    }

    // Plinth, front door, step and brick chimney shared by every pitched-roof house
    void house_details(float cx, float cz, float bw, float bd, float bh, float roof_h, int axis,
                       float door_r, float door_g, float door_b) {
        sbox(cx - bw - 0.015f, 0.01f, cz - bd - 0.015f, cx + bw + 0.015f, 0.06f, cz + bd + 0.015f,
             0.58f, 0.56f, 0.54f, MAT_MATTE, CELL_GRAVEL);
        door_z(cx, cz + bd + 0.015f, 1.0f, 0.055f, 0.20f, door_r, door_g, door_b);
        sbox(cx - 0.10f, 0.01f, cz + bd + 0.015f, cx + 0.10f, 0.035f, cz + bd + 0.085f, 0.66f, 0.65f, 0.62f);
        const float chx = axis == 0 ? cx + bw * 0.5f : cx;
        const float chz = axis == 0 ? cz : cz - bd * 0.5f;
        sbox(chx - 0.04f, bh + 0.02f, chz - 0.04f, chx + 0.04f, bh + roof_h + 0.10f, chz + 0.04f,
             0.62f, 0.34f, 0.26f, MAT_MATTE, CELL_BRICK);
        sbox(chx - 0.055f, bh + roof_h + 0.10f, chz - 0.055f, chx + 0.055f, bh + roof_h + 0.13f, chz + 0.055f,
             0.40f, 0.38f, 0.38f);
    }

    // Natural layered conifer (deep forest green boughs so distant pines NEVER look like bright white cones!)
    void pine_tree(float cx, float cz, float s, float tone) {
        sbox(cx - 0.042f * s, 0.0f, cz - 0.042f * s, cx + 0.042f * s, 0.24f * s, cz + 0.042f * s,
             0.30f, 0.19f, 0.11f, MAT_MATTE, CELL_WHITE);
        float gr = 0.09f + tone * 0.06f, gg = 0.29f + tone * 0.11f, gb = 0.12f + tone * 0.05f;
        pyramid(cx, cz, 0.26f * s, 0.26f * s, 0.18f * s, 0.56f * s, gr * 0.90f, gg * 0.90f, gb * 0.90f, MAT_MATTE, CELL_FOLIAGE);
        pyramid(cx, cz, 0.21f * s, 0.21f * s, 0.42f * s, 0.78f * s, gr, gg, gb, MAT_MATTE, CELL_FOLIAGE);
        pyramid(cx, cz, 0.15f * s, 0.15f * s, 0.64f * s, 0.98f * s, gr * 1.12f, gg * 1.14f, gb * 1.08f, MAT_MATTE, CELL_FOLIAGE);
    }

    // Lush deciduous tree (rich deep greens + occasional warm olive/autumn tint)
    void round_tree(float cx, float cz, float s, float tone) {
        sbox(cx - 0.042f * s, 0.0f, cz - 0.042f * s, cx + 0.042f * s, 0.28f * s, cz + 0.042f * s,
             0.32f, 0.20f, 0.12f, MAT_MATTE, CELL_WHITE);
        float gr = 0.16f + tone * 0.14f, gg = 0.39f + tone * 0.14f, gb = 0.13f + tone * 0.06f;
        sbox(cx - 0.23f * s, 0.25f * s, cz - 0.23f * s, cx + 0.23f * s, 0.54f * s, cz + 0.23f * s,
             gr, gg, gb, MAT_MATTE, CELL_FOLIAGE);
        pyramid(cx, cz, 0.22f * s, 0.22f * s, 0.54f * s, 0.70f * s, gr * 1.10f, gg * 1.12f, gb * 1.06f, MAT_MATTE, CELL_FOLIAGE);
    }

    // Billboard quad facing camera (for soft smoke/steam/fire/sparkle particles!)
    void billboard(float cx, float cy, float cz, float sz,
                   float camx, float camy, float camz,
                   float r, float g, float b, float a, float mat = MAT_UNLIT, int cell = CELL_PUFF) {
        float fx = camx - cx, fy = camy - cy, fz = camz - cz;
        float fl = sqrtf(fx * fx + fy * fy + fz * fz);
        if (fl < 0.001f) return;
        fx /= fl; fy /= fl; fz /= fl;
        // right = up(0,1,0) x forward
        float rx = fz, ry = 0.0f, rz = -fx;
        float rl = sqrtf(rx * rx + rz * rz);
        if (rl < 0.001f) { rx = 1.0f; rz = 0.0f; }
        else { rx /= rl; rz /= rl; }
        // true up = forward x right
        float ux = fy * rz - fz * ry;
        float uy = fz * rx - fx * rz;
        float uz = fx * ry - fy * rx;
        float h = sz * 0.5f;
        quad(cx - rx * h - ux * h, cy - ry * h - uy * h, cz - rz * h - uz * h,
             cx + rx * h - ux * h, cy + ry * h - uy * h, cz + rz * h - uz * h,
             cx + rx * h + ux * h, cy + ry * h + uy * h, cz + rz * h + uz * h,
             cx - rx * h + ux * h, cy - ry * h + uy * h, cz - rz * h + uz * h,
             r, g, b, a, fx, fy, fz, mat, cell, 0.0f, 0.0f, 1.0f, 1.0f);
    }

    // Overhead sagging wire span between (x0,y0,z0) and (x1,y1,z1)
    void wire_span(float x0, float y0, float z0, float x1, float y1, float z1, float sag, float thick) {
        const int segs = 4;
        for (int i = 0; i < segs; ++i) {
            float t0 = (float)i / (float)segs;
            float t1 = (float)(i + 1) / (float)segs;
            float ax = x0 + (x1 - x0) * t0;
            float az = z0 + (z1 - z0) * t0;
            float ay = y0 + (y1 - y0) * t0 - sag * 4.0f * t0 * (1.0f - t0);
            float bx = x0 + (x1 - x0) * t1;
            float bz = z0 + (z1 - z0) * t1;
            float by = y0 + (y1 - y0) * t1 - sag * 4.0f * t1 * (1.0f - t1);
            float dx = bx - ax, dz = bz - az;
            float dl = sqrtf(dx * dx + dz * dz);
            float nx = dl > 0.001f ? -dz / dl : 1.0f;
            float nz = dl > 0.001f ?  dx / dl : 0.0f;
            float px = nx * thick, pz = nz * thick;
            // Double-sided horizontal & vertical ribbons with unit normals so CULL_BACK never drops wires
            quad(ax - px, ay, az - pz, ax + px, ay, az + pz,
                 bx + px, by, bz + pz, bx - px, by, bz - pz,
                 0.16f, 0.18f, 0.22f, 1.0f, 0, 1, 0, MAT_MATTE, CELL_WHITE, 0, 0, 1, 1);
            quad(ax + px, ay, az + pz, ax - px, ay, az - pz,
                 bx - px, by, bz - pz, bx + px, by, bz + pz,
                 0.14f, 0.16f, 0.20f, 1.0f, 0, -1, 0, MAT_MATTE, CELL_WHITE, 0, 0, 1, 1);
            quad(ax, ay - thick, az, ax, ay + thick, az,
                 bx, by + thick, bz, bx, by - thick, bz,
                 0.16f, 0.18f, 0.22f, 1.0f, nx, 0, nz, MAT_MATTE, CELL_WHITE, 0, 0, 1, 1);
            quad(ax, ay + thick, az, ax, ay - thick, az,
                 bx, by - thick, bz, bx, by + thick, bz,
                 0.16f, 0.18f, 0.22f, 1.0f, -nx, 0, -nz, MAT_MATTE, CELL_WHITE, 0, 0, 1, 1);
        }
    }
};

// -------------------- Building Diorama Helpers --------------------

static void emit_ground_grass(MeshOut &m, const Micropolis &sim, int x, int y, float shade = 1.0f) {
    float v = (tile_rand01(x, y, 1) - 0.5f) * 0.06f;
    bool near_water = is_water(raw_tile(sim, x - 1, y)) || is_water(raw_tile(sim, x + 1, y)) ||
                      is_water(raw_tile(sim, x, y - 1)) || is_water(raw_tile(sim, x, y + 1));
    // Lush SimCity 2013 spring-meadow green everywhere (no blocky beige 1x1 sand tiles next to rivers!)
    float br = near_water ? 0.58f : 0.62f;
    float bg = near_water ? 0.72f : 0.78f;
    float bb = near_water ? 0.42f : 0.44f;
    m.top_rect((float)x, (float)y, (float)(x + 1), (float)(y + 1), 0.0f,
               (br + v) * shade, (bg + v) * shade, (bb + v * 0.6f) * shade, 1.0f, MAT_MATTE, CELL_GRASS);
}

// Smooth 45-degree outer-corner river bevels for convex peninsulas (ZERO grey staircases, ZERO cracks!)
static void emit_natural_land_tile(MeshOut &m, const Micropolis &sim, int x, int y, float shade, bool &out_beveled) {
    bool wn = is_water(raw_tile(sim, x, y - 1));
    bool ws = is_water(raw_tile(sim, x, y + 1));
    bool ww = is_water(raw_tile(sim, x - 1, y));
    bool we = is_water(raw_tile(sim, x + 1, y));
    bool c_nw = wn && ww;
    bool c_ne = wn && we;
    bool c_sw = ws && ww;
    bool c_se = ws && we;
    if (!c_nw && !c_ne && !c_sw && !c_se) {
        out_beveled = false;
        emit_ground_grass(m, sim, x, y, shade);
        return;
    }
    out_beveled = true;
    float v = (tile_rand01(x, y, 1) - 0.5f) * 0.06f;
    float gr = (0.58f + v) * shade, gg = (0.72f + v) * shade, gb = (0.42f + v * 0.6f) * shade;
    float sr = 0.58f, sg = 0.54f, sb = 0.44f;
    float wr = 0.22f, wg = 0.46f, wb = 0.54f;
    float x0 = (float)x, z0 = (float)y, x1 = x0 + 1.0f, z1 = z0 + 1.0f;
    float cx = x0 + 0.5f, cz = z0 + 0.5f;
    const float c = 0.44f;
    const float wy_bot = WATER_Y - 0.04f;

    // Build clipped convex CCW perimeter around tile (looking down +Y: (x0,z1)->(x1,z1)->(x1,z0)->(x0,z0))
    float px[8], pz[8];
    int np = 0;
    auto push = [&](float a, float b) { px[np] = a; pz[np] = b; np++; };
    if (c_sw) { push(x0, z1 - c); push(x0 + c, z1); } else { push(x0, z1); }
    if (c_se) { push(x1 - c, z1); push(x1, z1 - c); } else { push(x1, z1); }
    if (c_ne) { push(x1, z0 + c); push(x1 - c, z0); } else { push(x1, z0); }
    if (c_nw) { push(x0 + c, z0); push(x0, z0 + c); } else { push(x0, z0); }

    for (int i = 0; i < np; ++i) {
        int j = (i + 1) % np;
        m.tri(cx, 0.0f, cz, px[i], 0.0f, pz[i], px[j], 0.0f, pz[j],
              gr, gg, gb, 1.0f, 0.0f, 1.0f, 0.0f, MAT_MATTE, CELL_GRASS,
              0.5f, 0.5f, px[i] - x0, pz[i] - z0, px[j] - x0, pz[j] - z0);
    }

    // Matching shallow-water corner triangles + sloped sandy riverbank quads on beveled corners
    auto bevel_corner = [&](float ax, float az, float bx, float bz, float kox, float koz, float nx, float nz) {
        m.tri(kox, WATER_Y, koz, ax, WATER_Y, az, bx, WATER_Y, bz,
              wr, wg, wb, 1.0f, 0.0f, 1.0f, 0.0f, MAT_WATER, CELL_WATER,
              kox - x0, koz - z0, ax - x0, az - z0, bx - x0, bz - z0);
        // Sloped sandy bank from cut edge down toward corner (clamped inside tile!)
        float ax2 = ax + nx * 0.22f, az2 = az + nz * 0.22f;
        float bx2 = bx + nx * 0.22f, bz2 = bz + nz * 0.22f;
        m.quad(ax, 0.0f, az, bx, 0.0f, bz, bx2, wy_bot, bz2, ax2, wy_bot, az2,
               sr, sg, sb, 1.0f, nx * 0.55f, 0.83f, nz * 0.55f, MAT_MATTE, CELL_SAND, 0, 0, 1, 0.45f);
    };
    const float inv_s2 = 0.70710678f;
    if (c_sw) bevel_corner(x0, z1 - c, x0 + c, z1, x0, z1, -inv_s2,  inv_s2);
    if (c_se) bevel_corner(x1 - c, z1, x1, z1 - c, x1, z1,  inv_s2,  inv_s2);
    if (c_ne) bevel_corner(x1, z0 + c, x1 - c, z0, x1, z0,  inv_s2, -inv_s2);
    if (c_nw) bevel_corner(x0 + c, z0, x0, z0 + c, x0, z0, -inv_s2, -inv_s2);
}

static void emit_water_tile(MeshOut &m, const Micropolis &sim, int x, int y, bool flood) {
    int n_t = raw_tile(sim, x, y - 1);
    int s_t = raw_tile(sim, x, y + 1);
    int w_t = raw_tile(sim, x - 1, y);
    int e_t = raw_tile(sim, x + 1, y);
    bool nw = !is_water(n_t);
    bool sw = !is_water(s_t);
    bool ww = !is_water(w_t);
    bool ew = !is_water(e_t);
    int shore_cnt = (nw ? 1 : 0) + (sw ? 1 : 0) + (ww ? 1 : 0) + (ew ? 1 : 0);
    float wy = flood ? 0.068f : WATER_Y;
    // Depth-tinted clear river water: shallow teal-turquoise near banks -> rich sapphire-teal mid-river
    float r = flood ? 0.24f : (shore_cnt > 0 ? 0.22f : 0.10f);
    float g = flood ? 0.28f : (shore_cnt > 0 ? 0.46f : 0.28f);
    float b = flood ? 0.22f : (shore_cnt > 0 ? 0.54f : 0.42f);
    m.top_rect((float)x, (float)y, (float)(x + 1), (float)(y + 1), wy, r, g, b, 1.0f, MAT_WATER, CELL_WATER, 1.0f, 1.0f);

    if (flood) {
        // Muddy shoreline foam rim & floating wooden debris planks
        if (nw) m.top_rect((float)x, (float)y, (float)(x + 1), (float)y + 0.09f, wy + 0.004f, 0.72f, 0.70f, 0.62f, 1.0f, MAT_MATTE, CELL_WHITE);
        if (sw) m.top_rect((float)x, (float)y + 0.91f, (float)(x + 1), (float)(y + 1), wy + 0.004f, 0.72f, 0.70f, 0.62f, 1.0f, MAT_MATTE, CELL_WHITE);
        if (ww) m.top_rect((float)x, (float)y, (float)x + 0.09f, (float)(y + 1), wy + 0.004f, 0.72f, 0.70f, 0.62f, 1.0f, MAT_MATTE, CELL_WHITE);
        if (ew) m.top_rect((float)x + 0.91f, (float)y, (float)(x + 1), (float)(y + 1), wy + 0.004f, 0.72f, 0.70f, 0.62f, 1.0f, MAT_MATTE, CELL_WHITE);
        if ((tile_hash(x, y, 71) & 1u) != 0u) {
            float dx = (float)x + 0.25f + tile_rand01(x, y, 72) * 0.40f;
            float dz = (float)y + 0.25f + tile_rand01(x, y, 73) * 0.40f;
            m.sbox(dx, wy - 0.005f, dz, dx + 0.22f, wy + 0.025f, dz + 0.08f, 0.44f, 0.34f, 0.24f);
        }
        return;
    }

    bool n_nat = nw && is_natural_bank_tile(n_t);
    bool s_nat = sw && is_natural_bank_tile(s_t);
    bool w_nat = ww && is_natural_bank_tile(w_t);
    bool e_nat = ew && is_natural_bank_tile(e_t);
    float x0 = (float)x, z0 = (float)y, x1 = x0 + 1.0f, z1 = z0 + 1.0f;
    const float wy_bot = wy - 0.04f;
    const float bank_in = 0.26f;
    // Warm natural damp riverbank earth vs weathered dark urban quay wall (NO grey Minecraft coping ledges!)
    float sr = 0.58f, sg = 0.54f, sb = 0.44f;
    float ur = 0.46f, ug = 0.45f, ub = 0.43f;

    if (nw) {
        if (n_nat) m.quad(x0, 0.0f, z0, x1, 0.0f, z0, x1, wy_bot, z0 + bank_in, x0, wy_bot, z0 + bank_in,
                          sr, sg, sb, 1.0f, 0, 0.72f, 0.69f, MAT_MATTE, CELL_SAND, 0, 0, 1, 0.45f);
        else       m.quad(x0, wy, z0, x1, wy, z0, x1, 0.0f, z0, x0, 0.0f, z0,
                          ur, ug, ub, 1.0f, 0, 0, 1, MAT_MATTE, CELL_GRAVEL, 0, 0, 1, 0.40f);
    }
    if (sw) {
        if (s_nat) m.quad(x1, 0.0f, z1, x0, 0.0f, z1, x0, wy_bot, z1 - bank_in, x1, wy_bot, z1 - bank_in,
                          sr, sg, sb, 1.0f, 0, 0.72f, -0.69f, MAT_MATTE, CELL_SAND, 0, 0, 1, 0.45f);
        else       m.quad(x1, wy, z1, x0, wy, z1, x0, 0.0f, z1, x1, 0.0f, z1,
                          ur, ug, ub, 1.0f, 0, 0, -1, MAT_MATTE, CELL_GRAVEL, 0, 0, 1, 0.40f);
    }
    if (ww) {
        if (w_nat) m.quad(x0, 0.0f, z1, x0, 0.0f, z0, x0 + bank_in, wy_bot, z0, x0 + bank_in, wy_bot, z1,
                          sr, sg, sb, 1.0f, 0.69f, 0.72f, 0, MAT_MATTE, CELL_SAND, 0, 0, 1, 0.45f);
        else       m.quad(x0, wy, z1, x0, wy, z0, x0, 0.0f, z0, x0, 0.0f, z1,
                          ur, ug, ub, 1.0f, 1, 0, 0, MAT_MATTE, CELL_GRAVEL, 0, 0, 1, 0.40f);
    }
    if (ew) {
        if (e_nat) m.quad(x1, 0.0f, z0, x1, 0.0f, z1, x1 - bank_in, wy_bot, z1, x1 - bank_in, wy_bot, z0,
                          sr, sg, sb, 1.0f, -0.69f, 0.72f, 0, MAT_MATTE, CELL_SAND, 0, 0, 1, 0.45f);
        else       m.quad(x1, wy, z0, x1, wy, z1, x1, 0.0f, z1, x1, 0.0f, z0,
                          ur, ug, ub, 1.0f, -1, 0, 0, MAT_MATTE, CELL_GRAVEL, 0, 0, 1, 0.40f);
    }

    // 45-degree inner-corner natural beach fillets for smooth concave river bends!
    const float c = 0.44f;
    const float inv_s2 = 0.70710678f;
    float gr = 0.58f, gg = 0.72f, gb = 0.42f;
    auto inner_fillet = [&](float kox, float koz, float ax, float az, float bx, float bz, float nx, float nz) {
        m.tri(kox, 0.0f, koz, ax, 0.0f, az, bx, 0.0f, bz,
              gr, gg, gb, 1.0f, 0.0f, 1.0f, 0.0f, MAT_MATTE, CELL_GRASS,
              kox - x0, koz - z0, ax - x0, az - z0, bx - x0, bz - z0);
        float ax2 = ax + nx * 0.22f, az2 = az + nz * 0.22f;
        float bx2 = bx + nx * 0.22f, bz2 = bz + nz * 0.22f;
        m.quad(ax, 0.0f, az, bx, 0.0f, bz, bx2, wy_bot, bz2, ax2, wy_bot, az2,
               sr, sg, sb, 1.0f, nx * 0.55f, 0.83f, nz * 0.55f, MAT_MATTE, CELL_SAND, 0, 0, 1, 0.45f);
    };
    if (n_nat && w_nat) inner_fillet(x0, z0, x0, z0 + c, x0 + c, z0,  inv_s2,  inv_s2);
    if (n_nat && e_nat) inner_fillet(x1, z0, x1 - c, z0, x1, z0 + c, -inv_s2,  inv_s2);
    if (s_nat && w_nat) inner_fillet(x0, z1, x0 + c, z1, x0, z1 - c,  inv_s2, -inv_s2);
    if (s_nat && e_nat) inner_fillet(x1, z1, x1, z1 - c, x1 - c, z1, -inv_s2, -inv_s2);
}

static void emit_road(MeshOut &m, const Micropolis &sim, int x, int y, int t) {
    // Handle open drawbridge overflow sprites (clean water so nothing floats awkwardly!)
    if (t == HBRDG1 || t == HBRDG3 || t == VBRDG1 || t == VBRDG3) {
        emit_water_tile(m, sim, x, y, false);
        return;
    }
    if (t == BRWH || t == BRWV) {
        emit_water_tile(m, sim, x, y, false);
        // Channel navigation buoys
        m.frustum((float)x + 0.16f, (float)y + 0.16f, 0.05f, 0.03f, WATER_Y, WATER_Y + 0.14f, 6, 0.90f, 0.24f, 0.20f, MAT_EMISSIVE);
        m.frustum((float)x + 0.84f, (float)y + 0.84f, 0.05f, 0.03f, WATER_Y, WATER_Y + 0.14f, 6, 0.20f, 0.92f, 0.42f, MAT_EMISSIVE);
        return;
    }

    bool bridge = is_road_bridge_tile(t);
    bool n = is_road_tile(raw_tile(sim, x, y - 1));
    bool s = is_road_tile(raw_tile(sim, x, y + 1));
    bool w = is_road_tile(raw_tile(sim, x - 1, y));
    bool e = is_road_tile(raw_tile(sim, x + 1, y));
    if (!n && !s && !w && !e) {
        if (bridge ? is_bridge_horiz(t) : (t == ROADS)) { w = e = true; }
        else { n = s = true; }
    }

    float y_deck = bridge ? 0.22f : 0.030f;
    float r = 0.32f, g = 0.34f, b = 0.38f; // Sleek SimCity 2013 charcoal-slate asphalt!

    if (bridge) {
        emit_water_tile(m, sim, x, y, false);
        bool horiz = is_bridge_horiz(t);
        // Raised bascule drawbridge leaves for open bridge tiles!
        if (t == HBRDG0 || t == HBRDG2 || t == VBRDG0 || t == VBRDG2) {
            bool left_hinge = (t == HBRDG0 || t == VBRDG0);
            float lx0 = (float)x, lz0 = (float)y;
            if (horiz) {
                float hx = left_hinge ? lx0 + 0.08f : lx0 + 0.92f;
                float dir = left_hinge ? 1.0f : -1.0f;
                m.sbox(hx - 0.10f, WATER_Y - 0.08f, lz0 + 0.12f, hx + 0.10f, y_deck + 0.06f, lz0 + 0.88f, 0.54f, 0.56f, 0.58f);
                // Angled steel bascule leaf tilted up ~42 deg
                float ex = hx + dir * 0.56f, ey = y_deck + 0.50f;
                m.quad(hx, y_deck, lz0 + 0.16f, ex, ey, lz0 + 0.16f, ex, ey, lz0 + 0.84f, hx, y_deck, lz0 + 0.84f,
                       0.38f, 0.42f, 0.46f, 1.0f, -dir * 0.66f, 0.75f, 0.0f, MAT_MATTE, CELL_METAL, 0, 0, 1, 1);
                m.quad(hx, y_deck, lz0 + 0.84f, ex, ey, lz0 + 0.84f, ex, ey, lz0 + 0.16f, hx, y_deck, lz0 + 0.16f,
                       0.30f, 0.34f, 0.38f, 1.0f, dir * 0.66f, -0.75f, 0.0f, MAT_MATTE, CELL_METAL, 0, 0, 1, 1);
                m.sbox(hx - 0.04f, y_deck + 0.06f, lz0 + 0.14f, hx + 0.04f, y_deck + 0.24f, lz0 + 0.22f, 1.0f, 0.22f, 0.16f, MAT_EMISSIVE);
            } else {
                float hz = left_hinge ? lz0 + 0.08f : lz0 + 0.92f;
                float dir = left_hinge ? 1.0f : -1.0f;
                m.sbox(lx0 + 0.12f, WATER_Y - 0.08f, hz - 0.10f, lx0 + 0.88f, y_deck + 0.06f, hz + 0.10f, 0.54f, 0.56f, 0.58f);
                float ez = hz + dir * 0.56f, ey = y_deck + 0.50f;
                m.quad(lx0 + 0.16f, y_deck, hz, lx0 + 0.84f, y_deck, hz, lx0 + 0.84f, ey, ez, lx0 + 0.16f, ey, ez,
                       0.38f, 0.42f, 0.46f, 1.0f, 0.0f, 0.75f, -dir * 0.66f, MAT_MATTE, CELL_METAL, 0, 0, 1, 1);
                m.quad(lx0 + 0.16f, ey, ez, lx0 + 0.84f, ey, ez, lx0 + 0.84f, y_deck, hz, lx0 + 0.16f, y_deck, hz,
                       0.30f, 0.34f, 0.38f, 1.0f, 0.0f, -0.75f, dir * 0.66f, MAT_MATTE, CELL_METAL, 0, 0, 1, 1);
                m.sbox(lx0 + 0.14f, y_deck + 0.06f, hz - 0.04f, lx0 + 0.22f, y_deck + 0.24f, hz + 0.04f, 1.0f, 0.22f, 0.16f, MAT_EMISSIVE);
            }
            return;
        }

        // Standard closed concrete/steel highway bridge properly oriented along X (horiz) or Z (vert)!
        bool br_w = is_road_bridge_tile(raw_tile(sim, x - 1, y));
        bool br_e = is_road_bridge_tile(raw_tile(sim, x + 1, y));
        bool br_n = is_road_bridge_tile(raw_tile(sim, x, y - 1));
        bool br_s = is_road_bridge_tile(raw_tile(sim, x, y + 1));

        if (horiz) {
            // Concrete girder deck + roadbed
            m.sbox((float)x, y_deck - 0.08f, (float)y + 0.08f, (float)(x + 1), y_deck - 0.002f, (float)y + 0.92f, 0.56f, 0.58f, 0.60f, MAT_MATTE, CELL_GRAVEL);
            if ((x + y) % 2 == 0) {
                // Concrete cutwater pier down into river
                m.sbox((float)x + 0.38f, WATER_Y - 0.12f, (float)y + 0.14f, (float)x + 0.62f, y_deck - 0.08f, (float)y + 0.86f, 0.50f, 0.52f, 0.54f, MAT_MATTE, CELL_GRAVEL);
                m.sbox((float)x + 0.34f, WATER_Y - 0.12f, (float)y + 0.10f, (float)x + 0.66f, WATER_Y + 0.05f, (float)y + 0.90f, 0.44f, 0.46f, 0.48f, MAT_MATTE, CELL_GRAVEL);
            }
            // Curb parapets + steel guardrails (full detail on Xbox 360 instanced path; lean on legacy sim_test)
            if (g_inst_sink) {
                m.sbox((float)x, y_deck, (float)y + 0.08f, (float)(x + 1), y_deck + 0.05f, (float)y + 0.17f, 0.72f, 0.72f, 0.74f);
                m.sbox((float)x, y_deck, (float)y + 0.83f, (float)(x + 1), y_deck + 0.05f, (float)y + 0.92f, 0.72f, 0.72f, 0.74f);
                m.sbox((float)x, y_deck + 0.05f, (float)y + 0.09f, (float)(x + 1), y_deck + 0.11f, (float)y + 0.13f, 0.30f, 0.34f, 0.38f, MAT_MATTE, CELL_METAL);
                m.sbox((float)x, y_deck + 0.05f, (float)y + 0.87f, (float)(x + 1), y_deck + 0.11f, (float)y + 0.91f, 0.30f, 0.34f, 0.38f, MAT_MATTE, CELL_METAL);
            }
            // Smooth shoreline approach ramps!
            if (!br_w && w) {
                m.quad((float)x - 0.42f, 0.030f, (float)y + 0.82f, (float)x, y_deck, (float)y + 0.82f,
                       (float)x, y_deck, (float)y + 0.18f, (float)x - 0.42f, 0.030f, (float)y + 0.18f,
                       r, g, b, 1.0f, -0.42f, 0.91f, 0.0f, MAT_MATTE, CELL_ASPHALT, 0, 0, 0.4f, 1.0f);
                m.sbox((float)x - 0.04f, WATER_Y, (float)y + 0.08f, (float)x + 0.06f, y_deck, (float)y + 0.92f, 0.48f, 0.48f, 0.50f);
            }
            if (!br_e && e) {
                m.quad((float)(x + 1), y_deck, (float)y + 0.82f, (float)x + 1.42f, 0.030f, (float)y + 0.82f,
                       (float)x + 1.42f, 0.030f, (float)y + 0.18f, (float)(x + 1), y_deck, (float)y + 0.18f,
                       r, g, b, 1.0f, 0.42f, 0.91f, 0.0f, MAT_MATTE, CELL_ASPHALT, 0, 0, 0.4f, 1.0f);
                m.sbox((float)x + 0.94f, WATER_Y, (float)y + 0.08f, (float)x + 1.04f, y_deck, (float)y + 0.92f, 0.48f, 0.48f, 0.50f);
            }
            // Asphalt deck + center dashed yellow line
            m.top_rect((float)x, (float)y + 0.18f, (float)(x + 1), (float)y + 0.82f, y_deck, r, g, b, 1.0f, MAT_MATTE, CELL_ASPHALT);
            m.top_rect((float)x + 0.12f, (float)y + 0.486f, (float)x + 0.42f, (float)y + 0.514f, y_deck + 0.012f, 0.88f, 0.74f, 0.24f, 1.0f, MAT_MATTE, CELL_WHITE);
            m.top_rect((float)x + 0.58f, (float)y + 0.486f, (float)x + 0.88f, (float)y + 0.514f, y_deck + 0.012f, 0.88f, 0.74f, 0.24f, 1.0f, MAT_MATTE, CELL_WHITE);
            if (br_w && br_e && ((x + y) % 4 == 0) && g_inst_sink) {
                emit_inst(MDL_BRIDGE_TOWER, (float)x + 0.5f, y_deck - 0.06f, (float)y + 0.5f, 2.55f, 2.55f, 2.55f, 0.0f, 1, 1, 1, 1.0f);
            }
        } else {
            m.sbox((float)x + 0.08f, y_deck - 0.08f, (float)y, (float)x + 0.92f, y_deck - 0.002f, (float)(y + 1), 0.56f, 0.58f, 0.60f, MAT_MATTE, CELL_GRAVEL);
            if ((x + y) % 2 == 0) {
                m.sbox((float)x + 0.14f, WATER_Y - 0.12f, (float)y + 0.38f, (float)x + 0.86f, y_deck - 0.08f, (float)y + 0.62f, 0.50f, 0.52f, 0.54f, MAT_MATTE, CELL_GRAVEL);
                m.sbox((float)x + 0.10f, WATER_Y - 0.12f, (float)y + 0.34f, (float)x + 0.90f, WATER_Y + 0.05f, (float)y + 0.66f, 0.44f, 0.46f, 0.48f, MAT_MATTE, CELL_GRAVEL);
            }
            if (g_inst_sink) {
                m.sbox((float)x + 0.08f, y_deck, (float)y, (float)x + 0.17f, y_deck + 0.05f, (float)(y + 1), 0.72f, 0.72f, 0.74f);
                m.sbox((float)x + 0.83f, y_deck, (float)y, (float)x + 0.92f, y_deck + 0.05f, (float)(y + 1), 0.72f, 0.72f, 0.74f);
                m.sbox((float)x + 0.09f, y_deck + 0.05f, (float)y, (float)x + 0.13f, y_deck + 0.11f, (float)(y + 1), 0.30f, 0.34f, 0.38f, MAT_MATTE, CELL_METAL);
                m.sbox((float)x + 0.87f, y_deck + 0.05f, (float)y, (float)x + 0.91f, y_deck + 0.11f, (float)(y + 1), 0.30f, 0.34f, 0.38f, MAT_MATTE, CELL_METAL);
            }
            if (!br_n && n) {
                m.quad((float)x + 0.18f, 0.030f, (float)y - 0.42f, (float)x + 0.82f, 0.030f, (float)y - 0.42f,
                       (float)x + 0.82f, y_deck, (float)y, (float)x + 0.18f, y_deck, (float)y,
                       r, g, b, 1.0f, 0.0f, 0.91f, -0.42f, MAT_MATTE, CELL_ASPHALT, 0, 0, 1.0f, 0.4f);
                m.sbox((float)x + 0.08f, WATER_Y, (float)y - 0.04f, (float)x + 0.92f, y_deck, (float)y + 0.06f, 0.48f, 0.48f, 0.50f);
            }
            if (!br_s && s) {
                m.quad((float)x + 0.18f, y_deck, (float)(y + 1), (float)x + 0.82f, y_deck, (float)(y + 1),
                       (float)x + 0.82f, 0.030f, (float)y + 1.42f, (float)x + 0.18f, 0.030f, (float)y + 1.42f,
                       r, g, b, 1.0f, 0.0f, 0.91f, 0.42f, MAT_MATTE, CELL_ASPHALT, 0, 0, 1.0f, 0.4f);
                m.sbox((float)x + 0.08f, WATER_Y, (float)y + 0.94f, (float)x + 0.92f, y_deck, (float)y + 1.04f, 0.48f, 0.48f, 0.50f);
            }
            m.top_rect((float)x + 0.18f, (float)y, (float)x + 0.82f, (float)(y + 1), y_deck, r, g, b, 1.0f, MAT_MATTE, CELL_ASPHALT);
            m.top_rect((float)x + 0.486f, (float)y + 0.12f, (float)x + 0.514f, (float)y + 0.42f, y_deck + 0.012f, 0.88f, 0.74f, 0.24f, 1.0f, MAT_MATTE, CELL_WHITE);
            m.top_rect((float)x + 0.486f, (float)y + 0.58f, (float)x + 0.514f, (float)y + 0.88f, y_deck + 0.012f, 0.88f, 0.74f, 0.24f, 1.0f, MAT_MATTE, CELL_WHITE);
            if (br_n && br_s && ((x + y) % 4 == 0) && g_inst_sink) {
                emit_inst(MDL_BRIDGE_TOWER, (float)x + 0.5f, y_deck - 0.06f, (float)y + 0.5f, 2.55f, 2.55f, 2.55f, PI_F * 0.5f, 1, 1, 1, 1.0f);
            }
        }
        return;
    }

    // Standard land road: continuous sidewalks & raised 3D corner curbs (ZERO grass slivers!)
    emit_ground_grass(m, sim, x, y, 0.95f);
    float sw_x0 = w ? 0.0f : 0.06f, sw_x1 = e ? 1.0f : 0.94f;
    float sw_z0 = n ? 0.0f : 0.06f, sw_z1 = s ? 1.0f : 0.94f;
    float sw_r = 0.74f, sw_g = 0.75f, sw_b = 0.74f;
    float y_curb = 0.040f;
    // Continuous sidewalk fill underneath curbs
    m.top_rect((float)x + sw_x0, (float)y + sw_z0, (float)x + sw_x1, (float)y + sw_z1, 0.016f, sw_r, sw_g, sw_b, 1.0f, MAT_MATTE, CELL_WHITE);

    // Asphalt roadway arms [0..0.18] and [0.82..1.0] abutting [0.18..0.82] (zero coplanar overlap!)
    int deg = (n ? 1 : 0) + (s ? 1 : 0) + (w ? 1 : 0) + (e ? 1 : 0);
    float dash_end_lo = (deg >= 3) ? 0.14f : 0.28f;
    float dash_beg_hi = (deg >= 3) ? 0.86f : 0.72f;
    float y_mark = y_deck + 0.012f;
    m.top_rect((float)x + 0.18f, (float)y + 0.18f, (float)x + 0.82f, (float)y + 0.82f, y_deck, r, g, b, 1.0f, MAT_MATTE, CELL_ASPHALT);
    if (n) {
        m.top_rect((float)x + 0.18f, (float)y, (float)x + 0.82f, (float)y + 0.18f, y_deck, r, g, b, 1.0f, MAT_MATTE, CELL_ASPHALT);
        m.top_rect((float)x + 0.487f, (float)y + 0.04f, (float)x + 0.513f, (float)y + dash_end_lo, y_mark, 0.88f, 0.74f, 0.24f, 1.0f, MAT_MATTE, CELL_WHITE);
    }
    if (s) {
        m.top_rect((float)x + 0.18f, (float)y + 0.82f, (float)x + 0.82f, (float)y + 1.0f, y_deck, r, g, b, 1.0f, MAT_MATTE, CELL_ASPHALT);
        m.top_rect((float)x + 0.487f, (float)y + dash_beg_hi, (float)x + 0.513f, (float)y + 0.96f, y_mark, 0.88f, 0.74f, 0.24f, 1.0f, MAT_MATTE, CELL_WHITE);
    }
    if (w) {
        m.top_rect((float)x, (float)y + 0.18f, (float)x + 0.18f, (float)y + 0.82f, y_deck, r, g, b, 1.0f, MAT_MATTE, CELL_ASPHALT);
        m.top_rect((float)x + 0.04f, (float)y + 0.487f, (float)x + dash_end_lo, (float)y + 0.513f, y_mark, 0.88f, 0.74f, 0.24f, 1.0f, MAT_MATTE, CELL_WHITE);
    }
    if (e) {
        m.top_rect((float)x + 0.82f, (float)y + 0.18f, (float)x + 1.0f, (float)y + 0.82f, y_deck, r, g, b, 1.0f, MAT_MATTE, CELL_ASPHALT);
        m.top_rect((float)x + dash_beg_hi, (float)y + 0.487f, (float)x + 0.96f, (float)y + 0.513f, y_mark, 0.88f, 0.74f, 0.24f, 1.0f, MAT_MATTE, CELL_WHITE);
    }

    // Crisp raised concrete sidewalk pads outside asphalt edges (instanced path only; legacy sim_test uses apron!)
    if (g_inst_sink) {
        if (!n) m.top_rect((float)x + 0.18f, (float)y + 0.06f, (float)x + 0.82f, (float)y + 0.18f, y_curb, sw_r, sw_g, sw_b, 1.0f, MAT_MATTE, CELL_WHITE);
        if (!s) m.top_rect((float)x + 0.18f, (float)y + 0.82f, (float)x + 0.82f, (float)y + 0.94f, y_curb, sw_r, sw_g, sw_b, 1.0f, MAT_MATTE, CELL_WHITE);
        if (!w) m.top_rect((float)x + 0.06f, (float)y + 0.18f, (float)x + 0.18f, (float)y + 0.82f, y_curb, sw_r, sw_g, sw_b, 1.0f, MAT_MATTE, CELL_WHITE);
        if (!e) m.top_rect((float)x + 0.82f, (float)y + 0.18f, (float)x + 0.94f, (float)y + 0.82f, y_curb, sw_r, sw_g, sw_b, 1.0f, MAT_MATTE, CELL_WHITE);
    }

    // Crisp 3-bar zebra crosswalk stripes at 3/4-way intersections
    if (deg >= 3) {
        if (g_inst_sink) {
            for (int k = 0; k < 3; ++k) {
                float p = 0.25f + k * 0.20f;
                if (n) m.top_rect((float)x + p, (float)y + 0.12f, (float)x + p + 0.10f, (float)y + 0.21f, y_mark, 0.94f, 0.95f, 0.96f, 1.0f, MAT_MATTE, CELL_WHITE);
                if (s) m.top_rect((float)x + p, (float)y + 0.79f, (float)x + p + 0.10f, (float)y + 0.88f, y_mark, 0.94f, 0.95f, 0.96f, 1.0f, MAT_MATTE, CELL_WHITE);
                if (w) m.top_rect((float)x + 0.12f, (float)y + p, (float)x + 0.21f, (float)y + p + 0.10f, y_mark, 0.94f, 0.95f, 0.96f, 1.0f, MAT_MATTE, CELL_WHITE);
                if (e) m.top_rect((float)x + 0.79f, (float)y + p, (float)x + 0.88f, (float)y + p + 0.10f, y_mark, 0.94f, 0.95f, 0.96f, 1.0f, MAT_MATTE, CELL_WHITE);
            }
            emit_inst(MDL_TRAFFIC_LIGHT, (float)x + 0.12f, y_curb, (float)y + 0.12f, 0.24f, 0.24f, 0.24f, 0.0f);
            emit_inst(MDL_TRAFFIC_LIGHT, (float)x + 0.88f, y_curb, (float)y + 0.88f, 0.24f, 0.24f, 0.24f, PI_F);
        } else {
            if (n) m.top_rect((float)x + 0.26f, (float)y + 0.15f, (float)x + 0.74f, (float)y + 0.20f, y_mark, 0.90f, 0.91f, 0.92f, 1.0f, MAT_MATTE, CELL_WHITE);
            if (s) m.top_rect((float)x + 0.26f, (float)y + 0.80f, (float)x + 0.74f, (float)y + 0.85f, y_mark, 0.90f, 0.91f, 0.92f, 1.0f, MAT_MATTE, CELL_WHITE);
        }
    } else if ((x + y) % 3 == 0) {
        float lx = (float)x + 0.11f, lz = (float)y + 0.11f;
        if (g_inst_sink) {
            float yaw = (w || e) ? 0.0f : PI_F * 0.5f;
            emit_inst(MDL_STREET_LIGHT, lx, y_curb, lz, 0.38f, 0.38f, 0.38f, yaw, 1.0f, 1.0f, 1.0f, 2.0f);
        }
    }
}

static void emit_rail(MeshOut &m, const Micropolis &sim, int x, int y, int t) {
    // HRAIL (224) and VRAIL (225) are ALWAYS railway bridges over water!
    bool over_water = (t == HRAIL || t == VRAIL);
    bool n = is_rail_tile(raw_tile(sim, x, y - 1));
    bool s = is_rail_tile(raw_tile(sim, x, y + 1));
    bool w = is_rail_tile(raw_tile(sim, x - 1, y));
    bool e = is_rail_tile(raw_tile(sim, x + 1, y));
    if (!n && !s && !w && !e) {
        if (t == HRAIL || t == HRAILROAD || t == LHRAIL) w = e = true;
        else n = s = true;
    }

    float y_bed = over_water ? 0.22f : 0.022f;
    if (over_water) {
        emit_water_tile(m, sim, x, y, false);
        bool horiz = (t == HRAIL);
        if (horiz) {
            m.sbox((float)x, y_bed - 0.08f, (float)y + 0.20f, (float)(x + 1), y_bed - 0.002f, (float)y + 0.80f, 0.34f, 0.35f, 0.37f, MAT_MATTE, CELL_METAL);
            if ((x + y) % 2 == 0) {
                m.sbox((float)x + 0.38f, WATER_Y - 0.10f, (float)y + 0.24f, (float)x + 0.62f, y_bed - 0.08f, (float)y + 0.76f, 0.48f, 0.46f, 0.44f, MAT_MATTE, CELL_GRAVEL);
            }
            // Steel Pratt truss side girders & overhead portal arch! (full detail on Xbox 360 instanced path)
            if (g_inst_sink) {
                m.sbox((float)x, y_bed, (float)y + 0.18f, (float)(x + 1), y_bed + 0.14f, (float)y + 0.23f, 0.28f, 0.32f, 0.36f, MAT_MATTE, CELL_METAL);
                m.sbox((float)x, y_bed, (float)y + 0.77f, (float)(x + 1), y_bed + 0.14f, (float)y + 0.82f, 0.28f, 0.32f, 0.36f, MAT_MATTE, CELL_METAL);
                if ((x + y) % 2 == 0) {
                    m.sbox((float)x + 0.45f, y_bed + 0.14f, (float)y + 0.18f, (float)x + 0.53f, y_bed + 0.52f, (float)y + 0.23f, 0.30f, 0.34f, 0.38f, MAT_MATTE, CELL_METAL);
                    m.sbox((float)x + 0.45f, y_bed + 0.14f, (float)y + 0.77f, (float)x + 0.53f, y_bed + 0.52f, (float)y + 0.82f, 0.30f, 0.34f, 0.38f, MAT_MATTE, CELL_METAL);
                    m.sbox((float)x + 0.45f, y_bed + 0.48f, (float)y + 0.18f, (float)x + 0.53f, y_bed + 0.54f, (float)y + 0.82f, 0.30f, 0.34f, 0.38f, MAT_MATTE, CELL_METAL);
                }
            }
        } else {
            m.sbox((float)x + 0.20f, y_bed - 0.08f, (float)y, (float)x + 0.80f, y_bed - 0.002f, (float)(y + 1), 0.34f, 0.35f, 0.37f, MAT_MATTE, CELL_METAL);
            if ((x + y) % 2 == 0) {
                m.sbox((float)x + 0.24f, WATER_Y - 0.10f, (float)y + 0.38f, (float)x + 0.76f, y_bed - 0.08f, (float)y + 0.62f, 0.48f, 0.46f, 0.44f, MAT_MATTE, CELL_GRAVEL);
            }
            if (g_inst_sink) {
                m.sbox((float)x + 0.18f, y_bed, (float)y, (float)x + 0.23f, y_bed + 0.14f, (float)(y + 1), 0.28f, 0.32f, 0.36f, MAT_MATTE, CELL_METAL);
                m.sbox((float)x + 0.77f, y_bed, (float)y, (float)x + 0.82f, y_bed + 0.14f, (float)(y + 1), 0.28f, 0.32f, 0.36f, MAT_MATTE, CELL_METAL);
                if ((x + y) % 2 == 0) {
                    m.sbox((float)x + 0.18f, y_bed + 0.14f, (float)y + 0.45f, (float)x + 0.23f, y_bed + 0.52f, (float)y + 0.53f, 0.30f, 0.34f, 0.38f, MAT_MATTE, CELL_METAL);
                    m.sbox((float)x + 0.77f, y_bed + 0.14f, (float)y + 0.45f, (float)x + 0.82f, y_bed + 0.52f, (float)y + 0.53f, 0.30f, 0.34f, 0.38f, MAT_MATTE, CELL_METAL);
                    m.sbox((float)x + 0.18f, y_bed + 0.48f, (float)y + 0.45f, (float)x + 0.82f, y_bed + 0.54f, (float)y + 0.53f, 0.30f, 0.34f, 0.38f, MAT_MATTE, CELL_METAL);
                }
            }
        }
    } else if (t == HRAILROAD || t == VRAILROAD) {
        emit_road(m, sim, x, y, t);
        y_bed = 0.044f;
        // Concrete level-crossing plate + twin red crossing signal posts
        m.top_rect((float)x + 0.20f, (float)y + 0.20f, (float)x + 0.80f, (float)y + 0.80f, y_bed - 0.002f, 0.60f, 0.60f, 0.62f, 1.0f, MAT_MATTE, CELL_GRAVEL);
        m.sbox((float)x + 0.14f, 0.03f, (float)y + 0.14f, (float)x + 0.18f, 0.38f, (float)y + 0.18f, 0.24f, 0.24f, 0.26f);
        m.sbox((float)x + 0.12f, 0.32f, (float)y + 0.12f, (float)x + 0.20f, 0.38f, (float)y + 0.20f, 1.0f, 0.18f, 0.14f, MAT_EMISSIVE);
    } else {
        emit_ground_grass(m, sim, x, y, 0.95f);
    }

    // Gravel ballast, wooden sleepers & steel rails (staggered +0.004 on N/S when crossing E/W)
    bool ew = over_water ? (t == HRAIL) : (w || e);
    bool ns = over_water ? (t == VRAIL) : (n || s);
    if (ew) {
        m.top_rect((float)x, (float)y + 0.28f, (float)(x + 1), (float)y + 0.72f, y_bed, 0.56f, 0.53f, 0.49f, 1.0f, MAT_MATTE, CELL_GRAVEL);
        for (int k = 0; k < 4; ++k) {
            float sx = (float)x + 0.08f + k * 0.25f;
            m.sbox(sx, y_bed + 0.002f, (float)y + 0.30f, sx + 0.08f, y_bed + 0.026f, (float)y + 0.70f, 0.38f, 0.26f, 0.16f);
        }
        m.sbox((float)x, y_bed + 0.027f, (float)y + 0.35f, (float)(x + 1), y_bed + 0.056f, (float)y + 0.40f, 0.76f, 0.80f, 0.84f);
        m.sbox((float)x, y_bed + 0.027f, (float)y + 0.60f, (float)(x + 1), y_bed + 0.056f, (float)y + 0.65f, 0.76f, 0.80f, 0.84f);
    }
    if (ns) {
        float y_ns = ew ? (y_bed + 0.004f) : y_bed;
        if (!ew) {
            m.top_rect((float)x + 0.28f, (float)y, (float)x + 0.72f, (float)(y + 1), y_ns, 0.56f, 0.53f, 0.49f, 1.0f, MAT_MATTE, CELL_GRAVEL);
        } else {
            m.top_rect((float)x + 0.28f, (float)y, (float)x + 0.72f, (float)y + 0.28f, y_bed, 0.56f, 0.53f, 0.49f, 1.0f, MAT_MATTE, CELL_GRAVEL);
            m.top_rect((float)x + 0.28f, (float)y + 0.72f, (float)x + 0.72f, (float)(y + 1), y_bed, 0.56f, 0.53f, 0.49f, 1.0f, MAT_MATTE, CELL_GRAVEL);
        }
        for (int k = 0; k < 4; ++k) {
            float sz = (float)y + 0.08f + k * 0.25f;
            m.sbox((float)x + 0.30f, y_ns + 0.002f, sz, (float)x + 0.70f, y_ns + 0.026f, sz + 0.08f, 0.38f, 0.26f, 0.16f);
        }
        m.sbox((float)x + 0.35f, y_ns + 0.028f, (float)y, (float)x + 0.40f, y_ns + 0.057f, (float)(y + 1), 0.76f, 0.80f, 0.84f);
        m.sbox((float)x + 0.60f, y_ns + 0.028f, (float)y, (float)x + 0.65f, y_ns + 0.057f, (float)(y + 1), 0.76f, 0.80f, 0.84f);
    }
}

static void emit_power_pylon(MeshOut &m, const Micropolis &sim, int x, int y, int t) {
    bool over_road = (t == HROADPOWER || t == VROADPOWER);
    bool over_rail = (t == RAILHPOWERV || t == RAILVPOWERH);
    bool over_water = (t == HPOWER || t == VPOWER);
    if (over_road) emit_road(m, sim, x, y, t);
    else if (over_rail) emit_rail(m, sim, x, y, t);
    else if (over_water) emit_water_tile(m, sim, x, y, false);
    else emit_ground_grass(m, sim, x, y, 0.98f);

    float cx = (float)x + 0.5f, cz = (float)y + 0.5f;
    float base_y = over_water ? WATER_Y : 0.0f;
    // Concrete footing pad / water caisson + tapered 4-sided steel lattice transmission tower!
    if (g_inst_sink) {
        m.sbox(cx - 0.14f, base_y, cz - 0.14f, cx + 0.14f, base_y + (over_water ? 0.26f : 0.05f), cz + 0.14f, 0.54f, 0.55f, 0.56f, MAT_MATTE, CELL_GRAVEL);
        float py0 = base_y + (over_water ? 0.26f : 0.05f);
        m.frustum(cx, cz, 0.13f, 0.045f, py0, 0.90f, 4, 0.58f, 0.62f, 0.66f, MAT_MATTE, CELL_METAL, true);
        // Twin cross-arms + ceramic hanging insulators
        m.sbox(cx - 0.30f, 0.62f, cz - 0.025f, cx + 0.30f, 0.66f, cz + 0.025f, 0.52f, 0.56f, 0.60f, MAT_MATTE, CELL_METAL);
        m.sbox(cx - 0.22f, 0.78f, cz - 0.02f,  cx + 0.22f, 0.82f, cz + 0.02f,  0.52f, 0.56f, 0.60f, MAT_MATTE, CELL_METAL);
        m.sbox(cx - 0.28f, 0.56f, cz - 0.025f, cx - 0.23f, 0.62f, cz + 0.025f, 0.74f, 0.88f, 0.94f);
        m.sbox(cx + 0.23f, 0.56f, cz - 0.025f, cx + 0.28f, 0.62f, cz + 0.025f, 0.74f, 0.88f, 0.94f);
    } else {
        m.sbox(cx - 0.05f, base_y, cz - 0.05f, cx + 0.05f, 0.82f, cz + 0.05f, 0.58f, 0.62f, 0.66f, MAT_MATTE, CELL_METAL);
        m.sbox(cx - 0.26f, 0.62f, cz - 0.025f, cx + 0.26f, 0.66f, cz + 0.025f, 0.52f, 0.56f, 0.60f, MAT_MATTE, CELL_METAL);
    }

    if (is_power_connect(raw_tile(sim, x + 1, y))) m.wire_span(cx, 0.64f, cz, cx + 1.0f, 0.64f, cz, 0.10f, 0.015f);
    if (is_power_connect(raw_tile(sim, x, y + 1))) m.wire_span(cx, 0.64f, cz, cx, 0.64f, cz + 1.0f, 0.10f, 0.015f);
    if (is_power_connect(raw_tile(sim, x - 1, y)) && !is_wire_only(raw_tile(sim, x - 1, y)))
        m.wire_span(cx, 0.67f, cz, cx - 0.75f, 0.45f, cz, 0.06f, 0.014f);
    if (is_power_connect(raw_tile(sim, x, y - 1)) && !is_wire_only(raw_tile(sim, x, y - 1)))
        m.wire_span(cx, 0.67f, cz, cx, 0.45f, cz - 0.75f, 0.06f, 0.014f);
}

static void emit_house(MeshOut &m, int x, int y, int t) {
    float cx = (float)x + 0.5f, cz = (float)y + 0.5f;
    float h_pick = tile_rand01(x, y, 7);
    int tier = t - HOUSE; // 0..11
    if (g_inst_sink) {
        m.top_rect((float)x + 0.04f, (float)y + 0.04f, (float)x + 0.96f, (float)y + 0.96f,
                   0.01f, 0.58f, 0.65f, 0.50f, 1.0f, MAT_MATTE, CELL_GRASS);
        static const ModelId HOUSE_MDLS[4] = { MDL_HOUSE_RED, MDL_HOUSE_YELLOW, MDL_HOUSE_JP, MDL_HOUSE_MODERN };
        float yaw = (float)(tile_hash(x, y, 17) & 3u) * (PI_F * 0.5f);
        float sc = 0.72f + tile_rand01(x, y, 19) * 0.14f;
        emit_inst(HOUSE_MDLS[tier & 3], cx, 0.01f, cz, sc, sc, sc, yaw, 1.0f, 1.0f, 1.0f, 1.0f);
        if ((tile_hash(x, y, 23) & 1u) == 0u) {
            ModelId tr = (tile_hash(x, y, 25) & 1u) ? MDL_TREE_OAK : MDL_TREE_MAPLE;
            emit_inst(tr, cx + 0.34f, 0.01f, cz + 0.30f, 0.48f, 0.52f, 0.48f, h_pick * 6.28f);
        }
        return;
    }
    float bw = 0.28f + 0.06f * (tier % 3);
    float bd = 0.26f + 0.06f * ((tier + 1) % 3);
    float bh = 0.36f + 0.06f * (tier / 3);
    int axis = (x + y) & 1;

    static const float WALLS[4][3] = {
        { 0.94f, 0.90f, 0.80f }, { 0.88f, 0.82f, 0.72f }, { 0.84f, 0.90f, 0.92f }, { 0.95f, 0.85f, 0.78f }
    };
    static const float ROOFS[4][3] = {
        { 0.76f, 0.30f, 0.22f }, { 0.28f, 0.34f, 0.44f }, { 0.62f, 0.38f, 0.24f }, { 0.24f, 0.50f, 0.34f }
    };
    static const float DOORS[4][3] = {
        { 0.30f, 0.18f, 0.12f }, { 0.16f, 0.30f, 0.46f }, { 0.52f, 0.14f, 0.12f }, { 0.20f, 0.36f, 0.24f }
    };
    int wc = (int)(h_pick * 3.99f);
    int rc = (int)(tile_rand01(x, y, 9) * 3.99f);
    // Warm yard lawn + stone walkway to the street
    m.top_rect((float)x + 0.04f, (float)y + 0.04f, (float)x + 0.96f, (float)y + 0.96f,
               0.01f, 0.58f, 0.65f, 0.50f, 1.0f, MAT_MATTE, CELL_GRASS);
    m.top_rect(cx - 0.06f, cz + bd + 0.08f, cx + 0.06f, (float)y + 0.96f, 0.013f,
               0.74f, 0.72f, 0.68f, 1.0f, MAT_MATTE, CELL_WHITE);
    m.box(cx - bw, 0.01f, cz - bd, cx + bw, bh, cz + bd,
          WALLS[wc][0], WALLS[wc][1], WALLS[wc][2],
          WALLS[wc][0], WALLS[wc][1], WALLS[wc][2],
          CELL_WIN_RES, MAT_WINDOW, CELL_WHITE, MAT_MATTE, 1.0f, 0.5f, 1.0f, false);
    m.gable_roof(cx - bw - 0.04f, cz - bd - 0.04f, cx + bw + 0.04f, cz + bd + 0.04f,
                 bh, bh + 0.28f, axis, ROOFS[rc][0], ROOFS[rc][1], ROOFS[rc][2],
                 WALLS[wc][0], WALLS[wc][1], WALLS[wc][2], CELL_SHINGLE);
    // Roof ridge beam cap
    if (axis == 0)
        m.sbox(cx - bw - 0.045f, bh + 0.275f, cz - 0.025f, cx + bw + 0.045f, bh + 0.305f, cz + 0.025f,
               ROOFS[rc][0] * 0.72f, ROOFS[rc][1] * 0.72f, ROOFS[rc][2] * 0.72f);
    else
        m.sbox(cx - 0.025f, bh + 0.275f, cz - bd - 0.045f, cx + 0.025f, bh + 0.305f, cz + bd + 0.045f,
               ROOFS[rc][0] * 0.72f, ROOFS[rc][1] * 0.72f, ROOFS[rc][2] * 0.72f);
    int dc = (int)(tile_rand01(x, y, 13) * 3.99f);
    m.house_details(cx, cz, bw, bd, bh, 0.28f, axis, DOORS[dc][0], DOORS[dc][1], DOORS[dc][2]);
    // Tiny porch overhang above front door
    m.sbox(cx - 0.10f, 0.205f, cz + bd + 0.015f, cx + 0.10f, 0.23f, cz + bd + 0.10f,
           ROOFS[rc][0] * 0.85f, ROOFS[rc][1] * 0.85f, ROOFS[rc][2] * 0.85f);
    // Low picket fence along the street with a gap for the walkway
    m.sbox((float)x + 0.06f, 0.01f, (float)y + 0.93f, cx - 0.10f, 0.08f, (float)y + 0.95f, 0.94f, 0.94f, 0.92f);
    m.sbox(cx + 0.10f, 0.01f, (float)y + 0.93f, (float)x + 0.94f, 0.08f, (float)y + 0.95f, 0.94f, 0.94f, 0.92f);
    // Small garden bush
    m.round_tree(cx + (axis ? -0.34f : 0.34f), cz + 0.30f, 0.38f, h_pick);
}

static void emit_zone_pad(MeshOut &m, float cx, float cz, float half_sz, float br, float bg, float bb, float ir, float ig, float ib) {
    float x0 = cx - half_sz, x1 = cx + half_sz, z0 = cz - half_sz, z1 = cz + half_sz;
    // Realistic desaturated concrete/gravel empty urban plot + subtle SimCity R/C/I corner markers
    float mr = br * 0.22f + 0.50f, mg = bg * 0.22f + 0.50f, mb = bb * 0.22f + 0.48f;
    m.top_rect(x0, z0, x1, z1, 0.014f, mr, mg, mb, 1.0f, MAT_MATTE, CELL_WHITE);
    float p = 0.08f;
    m.top_rect(x0 + p, z0 + p, x1 - p, z1 - p, 0.020f, ir * 0.22f + 0.42f, ig * 0.22f + 0.42f, ib * 0.22f + 0.40f, 1.0f, MAT_MATTE, CELL_GRAVEL);
    float csz = 0.05f, ch = 0.09f;
    m.sbox(x0 + 0.02f, 0.014f, z0 + 0.02f, x0 + 0.02f + csz, ch, z0 + 0.02f + csz, mr, mg, mb);
    m.sbox(x1 - 0.02f - csz, 0.014f, z0 + 0.02f, x1 - 0.02f, ch, z0 + 0.02f + csz, mr, mg, mb);
    m.sbox(x0 + 0.02f, 0.014f, z1 - 0.02f - csz, x0 + 0.02f + csz, ch, z1 - 0.02f, mr, mg, mb);
    m.sbox(x1 - 0.02f - csz, 0.014f, z1 - 0.02f - csz, x1 - 0.02f, ch, z1 - 0.02f, mr, mg, mb);
}

static void emit_residential_3x3(MeshOut &m, int x, int y, int t) {
    float cx = (float)x + 0.5f, cz = (float)y + 0.5f;
    int idx = (t - RZB) / 9; // 0..15 (value*4 + den)
    int val = idx / 4;       // 0..3
    int den = idx % 4;       // 0..3
    float h = tile_rand01(x, y, 21);

    // Full +-1.50 seal eliminates void cracks between 3x3 courtyard slabs and adjacent roads!
    m.top_rect(cx - 1.50f, cz - 1.50f, cx + 1.50f, cz + 1.50f, 0.014f,
               0.58f, 0.74f, 0.42f, 1.0f, MAT_MATTE, CELL_GRASS);
    m.top_rect(cx - 1.24f, cz - 1.24f, cx + 1.24f, cz + 1.24f, 0.022f,
               0.74f, 0.73f, 0.70f, 1.0f, MAT_MATTE, CELL_WHITE);

    if (g_inst_sink) {
        static const ModelId HOUSE_MDLS[4] = { MDL_HOUSE_RED, MDL_HOUSE_YELLOW, MDL_HOUSE_JP, MDL_HOUSE_MODERN };
        float yaw = (float)(tile_hash(x, y, 29) & 3u) * (PI_F * 0.5f);
        if (den == 0) {
            float offs[4][2] = { { -0.68f, -0.68f }, { 0.68f, -0.68f }, { -0.68f, 0.68f }, { 0.68f, 0.68f } };
            for (int k = 0; k < 4; ++k) {
                float sc = 0.92f + tile_rand01(x + k, y, 33) * 0.14f;
                emit_inst(HOUSE_MDLS[(val + k) & 3], cx + offs[k][0], 0.022f, cz + offs[k][1], sc, sc, sc, yaw + (k & 1) * PI_F * 0.5f, 1, 1, 1, 1.0f);
            }
            emit_inst(MDL_TREE_OAK, cx, 0.022f, cz, 0.50f, 0.56f, 0.50f, h * 6.28f);
        } else if (den == 1) {
            float sc = 2.18f + val * 0.10f;
            float sy = sc * (0.90f + h * 0.14f);
            emit_inst(MDL_APT_TOWER_BLOCK, cx, 0.022f, cz, sc, sy, sc, yaw, 1, 1, 1, 1.0f);
            emit_inst(MDL_TREE_OAK, cx - 1.08f, 0.022f, cz + 1.06f, 0.44f, 0.50f, 0.44f, h * 6.28f);
            emit_inst(MDL_TREE_MAPLE, cx + 1.08f, 0.022f, cz - 1.06f, 0.64f, 0.70f, 0.64f, (1.0f - h) * 6.28f, 1.0f, 0.96f, 0.84f, 0.0f);
        } else {
            ModelId id = ((tile_hash(x, y, 31) & 1u) || den == 3) ? MDL_HK_APT_TOWER : MDL_APT_TOWER_BLOCK;
            float sc = 2.18f + h * 0.16f;
            float sy = sc * ((den == 2 ? 0.90f : 1.06f) + val * 0.05f + h * 0.10f);
            float tint = 0.92f + h * 0.12f;
            emit_inst(id, cx, 0.022f, cz, sc, sy, sc, yaw, tint, tint, 0.99f, 1.0f);
            emit_inst(MDL_TREE_OAK, cx - 1.08f, 0.022f, cz + 1.06f, 0.44f, 0.50f, 0.44f, h * 6.28f);
            emit_inst(MDL_TREE_PINE, cx + 1.08f, 0.022f, cz - 1.06f, 0.48f, 0.56f, 0.48f, (1.0f - h) * 6.28f);
        }
        return;
    }

    static const float RES_WALLS[4][3] = {
        { 0.94f, 0.88f, 0.78f }, { 0.86f, 0.72f, 0.62f }, { 0.80f, 0.88f, 0.92f }, { 0.96f, 0.84f, 0.68f }
    };
    int wc = (val + (int)(h * 3.99f)) & 3;
    if (den == 0) {
        // Cozy duplex/townhouse cluster (4 cottages!)
        float offs[4][2] = { { -0.68f, -0.68f }, { 0.68f, -0.68f }, { -0.68f, 0.68f }, { 0.68f, 0.68f } };
        for (int k = 0; k < 4; ++k) {
            float hx = cx + offs[k][0], hz = cz + offs[k][1];
            float bh = 0.42f + 0.14f * tile_rand01(x + k, y, 33);
            m.box(hx - 0.38f, 0.02f, hz - 0.34f, hx + 0.38f, bh, hz + 0.34f,
                  RES_WALLS[(wc + k) & 3][0], RES_WALLS[(wc + k) & 3][1], RES_WALLS[(wc + k) & 3][2], 0.9f, 0.9f, 0.9f,
                  CELL_WIN_RES, MAT_WINDOW, CELL_WHITE, MAT_MATTE, 0.5f, 0.5f, 1.0f, false);
            m.gable_roof(hx - 0.42f, hz - 0.38f, hx + 0.42f, hz + 0.38f, bh, bh + 0.32f, k & 1,
                         val >= 2 ? 0.28f : 0.78f, val >= 2 ? 0.40f : 0.30f, val >= 2 ? 0.56f : 0.22f,
                         0.90f, 0.85f, 0.76f);
            m.house_details(hx, hz, 0.38f, 0.34f, bh, 0.32f, k & 1, 0.34f, 0.20f, 0.14f);
        }
        m.round_tree(cx, cz, 0.55f, h);
    } else if (den == 1) {
        // Garden apartment blocks (warm brick & cream stucco) with balconies, canopy and roof gear
        float bh = 0.95f + val * 0.26f + h * 0.2f;
        float wr = RES_WALLS[wc][0], wg = RES_WALLS[wc][1], wb = RES_WALLS[wc][2];
        m.box(cx - 1.05f, 0.02f, cz - 0.60f, cx + 1.05f, bh, cz + 0.60f,
              wr, wg, wb, 0.72f, 0.36f, 0.28f, CELL_WIN_APT, MAT_WINDOW, CELL_SHINGLE, MAT_MATTE, 1.0f, 1.0f);
        m.box(cx - 0.58f, 0.02f, cz - 1.02f, cx + 0.58f, bh * 0.78f, cz + 1.02f,
              wr * 0.95f, wg * 0.96f, wb, 0.68f, 0.34f, 0.26f, CELL_WIN_APT, MAT_WINDOW, CELL_SHINGLE, MAT_MATTE, 1.0f, 1.0f);
        m.parapet(cx - 1.05f, cz - 0.60f, cx + 1.05f, cz + 0.60f, bh, 0.07f, 0.05f, 0.80f, 0.78f, 0.74f);
        m.cornice(cx - 1.05f, cz - 0.60f, cx + 1.05f, cz + 0.60f, bh - 0.05f, 0.05f, 0.04f, 0.84f, 0.82f, 0.78f);
        // Front balconies on the long +Z face and the back -Z face
        for (int fl = 1; fl <= 2; ++fl) {
            float by = 0.18f + fl * 0.30f;
            if (by + 0.12f > bh - 0.1f) break;
            for (int k = 0; k < 3; ++k) {
                float bx = cx - 0.86f + k * 0.62f;
                m.sbox(bx, by, cz + 0.60f, bx + 0.46f, by + 0.03f, cz + 0.76f, 0.84f, 0.82f, 0.78f);
                m.sbox(bx, by + 0.03f, cz + 0.745f, bx + 0.46f, by + 0.11f, cz + 0.76f, 0.30f, 0.32f, 0.36f);
                m.sbox(bx, by, cz - 0.76f, bx + 0.46f, by + 0.03f, cz - 0.60f, 0.84f, 0.82f, 0.78f);
                m.sbox(bx, by + 0.03f, cz - 0.76f, bx + 0.46f, by + 0.11f, cz - 0.745f, 0.30f, 0.32f, 0.36f);
            }
        }
        // Entrance canopy on the wing
        m.sbox(cx - 0.34f, 0.40f, cz + 1.02f, cx + 0.34f, 0.44f, cz + 1.22f, 0.30f, 0.34f, 0.40f);
        m.sbox(cx - 0.32f, 0.02f, cz + 1.17f, cx - 0.28f, 0.40f, cz + 1.21f, 0.80f, 0.80f, 0.82f);
        m.sbox(cx + 0.28f, 0.02f, cz + 1.17f, cx + 0.32f, 0.40f, cz + 1.21f, 0.80f, 0.80f, 0.82f);
        m.door_z(cx, cz + 1.02f, 1.0f, 0.14f, 0.34f, 0.22f, 0.26f, 0.32f);
        m.hvac(cx - 0.70f, cz, bh, 0.9f);
        m.hvac(cx + 0.70f, cz, bh, 0.9f);
        m.sbox(cx - 0.12f, bh, cz - 0.12f, cx + 0.12f, bh + 0.16f, cz + 0.12f, 0.74f, 0.72f, 0.70f);
        m.round_tree(cx - 1.12f, cz + 1.02f, 0.55f, h);
        m.round_tree(cx + 1.12f, cz - 1.02f, 0.50f, 1.0f - h);
    } else {
        // High-rise residential tower (modern terraced apartments with crisp palette variety!)
        float bh = (den == 2 ? 1.85f : 2.95f) + val * 0.45f + h * 0.45f;
        float wr = RES_WALLS[wc][0], wg = RES_WALLS[wc][1], wb = RES_WALLS[wc][2];
        // Podium with ground-floor glazing, cornice and entrance canopy
        m.box(cx - 1.12f, 0.02f, cz - 1.12f, cx + 1.12f, 0.48f, cz + 1.12f,
              0.78f, 0.76f, 0.72f, 0.46f, 0.68f, 0.46f, CELL_WIN_APT, MAT_WINDOW, CELL_WHITE, MAT_MATTE, 1.0f, 1.0f);
        m.cornice(cx - 1.12f, cz - 1.12f, cx + 1.12f, cz + 1.12f, 0.46f, 0.04f, 0.03f, 0.86f, 0.84f, 0.80f);
        m.sbox(cx - 0.40f, 0.30f, cz + 1.12f, cx + 0.40f, 0.34f, cz + 1.36f, 0.24f, 0.28f, 0.34f);
        m.sbox(cx - 0.36f, 0.02f, cz + 1.30f, cx - 0.32f, 0.30f, cz + 1.34f, 0.80f, 0.80f, 0.82f);
        m.sbox(cx + 0.32f, 0.02f, cz + 1.30f, cx + 0.36f, 0.30f, cz + 1.34f, 0.80f, 0.80f, 0.82f);
        m.door_z(cx, cz + 1.12f, 1.0f, 0.18f, 0.26f, 0.16f, 0.22f, 0.28f);
        // Main tower with structural corner piers and floor bands
        m.box(cx - 0.82f, 0.48f, cz - 0.78f, cx + 0.82f, bh, cz + 0.78f,
              wr, wg, wb, 0.70f, 0.72f, 0.76f, CELL_WIN_APT, MAT_WINDOW, CELL_WHITE, MAT_MATTE, 1.0f, 1.0f);
        m.corner_columns(cx - 0.82f, cz - 0.78f, cx + 0.82f, cz + 0.78f, 0.48f, bh, 0.09f,
                         wr * 0.86f, wg * 0.86f, wb * 0.88f);
        for (float by = 1.3f; by < bh - 0.5f; by += 1.3f) {
            m.cornice(cx - 0.82f, cz - 0.78f, cx + 0.82f, cz + 0.78f, by, 0.035f, 0.03f, 0.88f, 0.86f, 0.82f);
        }
        m.parapet(cx - 0.82f, cz - 0.78f, cx + 0.82f, cz + 0.78f, bh, 0.07f, 0.05f, 0.80f, 0.80f, 0.82f);
        // Penthouse setback with realistic dark gravel roof, stairwell bulkhead, HVAC & skylight
        m.box(cx - 0.54f, bh, cz - 0.50f, cx + 0.54f, bh + 0.55f, cz + 0.50f,
              wr * 1.00f, wg * 1.00f, wb * 1.00f, 0.36f, 0.38f, 0.42f, CELL_WIN_APT, MAT_WINDOW, CELL_GRAVEL, MAT_MATTE, 1.0f, 1.0f);
        m.cornice(cx - 0.54f, cz - 0.50f, cx + 0.54f, cz + 0.50f, bh + 0.52f, 0.035f, 0.04f, 0.72f, 0.72f, 0.76f);
        m.parapet(cx - 0.54f, cz - 0.50f, cx + 0.54f, cz + 0.50f, bh + 0.55f, 0.055f, 0.04f, 0.60f, 0.62f, 0.66f);
        m.roof_cap(cx - 0.77f, cz - 0.73f, cx + 0.77f, cz + 0.73f, bh + 0.004f, 0.42f);
        m.sbox(cx - 0.34f, bh + 0.55f, cz - 0.28f, cx - 0.02f, bh + 0.74f, cz + 0.06f, 0.62f, 0.62f, 0.64f, MAT_MATTE, CELL_WHITE);
        m.sbox(cx + 0.12f, bh + 0.55f, cz - 0.16f, cx + 0.38f, bh + 0.63f, cz + 0.20f, 0.32f, 0.54f, 0.76f, MAT_WINDOW, CELL_WIN_COM);
        m.hvac(cx - 0.66f, cz - 0.62f, bh, 0.8f);
        m.hvac(cx + 0.66f, cz + 0.62f, bh, 0.8f);
        if (den == 2) m.water_tank(cx + 0.66f, cz - 0.60f, bh, 1.0f);
        if (den >= 3 && val >= 2) {
            m.sbox(cx - 0.18f, bh + 0.55f, cz + 0.24f, cx + 0.18f, bh + 0.70f, cz + 0.38f, 0.96f, 0.90f, 0.72f, MAT_EMISSIVE);
        }
        if (den >= 3) {
            m.sbox(cx - 0.015f, bh + 0.55f, cz - 0.015f, cx + 0.015f, bh + 1.15f, cz + 0.015f, 0.72f, 0.75f, 0.80f);
            m.sbox(cx - 0.035f, bh + 1.12f, cz - 0.035f, cx + 0.035f, bh + 1.18f, cz + 0.035f, 1.0f, 0.25f, 0.20f, MAT_EMISSIVE);
        }
        // Small landscaped plaza trees at podium corners
        m.round_tree(cx - 1.24f, cz + 1.22f, 0.42f, h);
        m.round_tree(cx + 1.24f, cz - 1.22f, 0.40f, 1.0f - h);
    }
}

static void emit_commercial_3x3(MeshOut &m, int x, int y, int t) {
    float cx = (float)x + 0.5f, cz = (float)y + 0.5f;
    int idx = (t - CZB) / 9; // 0..19
    int val = idx / 5;       // 0..3
    int den = idx % 5;       // 0..4
    float h = tile_rand01(x, y, 41);

    // Full +-1.50 urban plaza seal eliminates void cracks next to roads!
    m.top_rect(cx - 1.50f, cz - 1.50f, cx + 1.50f, cz + 1.50f, 0.015f,
               0.64f, 0.66f, 0.70f, 1.0f, MAT_MATTE, CELL_WHITE);

    if (g_inst_sink) {
        float yaw = (float)(tile_hash(x, y, 43) & 3u) * (PI_F * 0.5f);
        float tint = 0.92f + h * 0.12f;
        if (den == 0) {
            emit_inst(MDL_MOD_COMMERCIAL, cx, 0.018f, cz, 2.30f, 2.10f + h * 0.28f, 2.30f, yaw, tint, tint, 0.98f, 1.0f);
        } else if (den <= 2) {
            ModelId id = ((tile_hash(x, y, 45) & 1u) != 0u) ? MDL_GLASS_OFFICE : MDL_MIDRISE_OFFICE;
            float sc = 2.25f + h * 0.18f;
            float sy = sc * (0.90f + den * 0.10f + h * 0.12f);
            emit_inst(id, cx, 0.018f, cz, sc, sy, sc, yaw, tint, tint, 1.0f, 1.0f);
        } else {
            static const ModelId SKY_MDLS[3] = { MDL_GLASS_SKYSCRAPER, MDL_ART_DECO_SKYSCRAPER, MDL_MOD_OFFICE_SKY };
            ModelId id = SKY_MDLS[tile_hash(x, y, 47) % 3u];
            float sc = 2.36f + h * 0.16f;
            float sy = sc * ((den == 3 ? 0.92f : 1.06f) + val * 0.04f + h * 0.12f);
            emit_inst(id, cx, 0.018f, cz, sc, sy, sc, yaw, tint, tint * 0.99f, 1.01f, 1.0f);
        }
        emit_inst(MDL_TREE_OAK, cx - 1.08f, 0.018f, cz + 1.06f, 0.42f, 0.48f, 0.42f, h * 6.28f);
        return;
    }

    static const float GLASS[4][3] = {
        { 0.36f, 0.58f, 0.80f }, { 0.34f, 0.68f, 0.74f }, { 0.56f, 0.66f, 0.82f }, { 0.78f, 0.72f, 0.58f }
    };
    static const float AWN[4][3] = {
        { 0.88f, 0.26f, 0.24f }, { 0.20f, 0.58f, 0.86f }, { 0.96f, 0.76f, 0.20f }, { 0.22f, 0.66f, 0.40f }
    };
    int gc = (val + (int)(h * 2.0f)) & 3;
    float gr = GLASS[gc][0], gg = GLASS[gc][1], gb = GLASS[gc][2];

    if (den == 0) {
        // Low-rise retail strip: storefront glazing, striped awnings front & back, parapet, billboard, rooftop gear
        m.box(cx - 1.15f, 0.02f, cz - 0.95f, cx + 1.15f, 0.62f, cz + 0.95f,
              0.86f, 0.83f, 0.78f, 0.52f, 0.55f, 0.60f, CELL_WIN_APT, MAT_WINDOW, CELL_WHITE, MAT_MATTE, 1.0f, 1.0f);
        m.sbox(cx - 1.10f, 0.05f, cz + 0.95f, cx + 1.10f, 0.27f, cz + 0.975f, 0.14f, 0.20f, 0.26f);
        m.sbox(cx - 1.10f, 0.05f, cz - 0.975f, cx + 1.10f, 0.27f, cz - 0.95f, 0.14f, 0.20f, 0.26f);
        for (int k = 0; k < 4; ++k) {
            float xa = cx - 1.12f + k * 0.56f, xb = xa + 0.56f;
            const float *c = AWN[(k + gc) & 3];
            m.awning_z(xa, xb, cz + 0.95f, 1.0f, 0.36f, 0.07f, 0.20f, c[0], c[1], c[2]);
            m.awning_z(xa, xb, cz - 0.95f, -1.0f, 0.36f, 0.07f, 0.20f, c[0], c[1], c[2]);
        }
        m.cornice(cx - 1.15f, cz - 0.95f, cx + 1.15f, cz + 0.95f, 0.58f, 0.04f, 0.03f, 0.92f, 0.90f, 0.86f);
        m.parapet(cx - 1.15f, cz - 0.95f, cx + 1.15f, cz + 0.95f, 0.62f, 0.07f, 0.05f, 0.76f, 0.74f, 0.70f);
        // Roof billboard on posts + hvac
        m.sbox(cx - 0.52f, 0.62f, cz - 0.02f, cx - 0.48f, 0.82f, cz + 0.02f, 0.40f, 0.42f, 0.46f);
        m.sbox(cx + 0.48f, 0.62f, cz - 0.02f, cx + 0.52f, 0.82f, cz + 0.02f, 0.40f, 0.42f, 0.46f);
        const float *sc = AWN[(gc + 2) & 3];
        m.sbox(cx - 0.58f, 0.82f, cz - 0.03f, cx + 0.58f, 1.06f, cz + 0.03f, sc[0], sc[1], sc[2], MAT_EMISSIVE);
        m.hvac(cx - 0.80f, cz + 0.40f, 0.62f, 1.0f);
        m.hvac(cx + 0.80f, cz - 0.40f, 0.62f, 1.0f);
    } else if (den <= 2) {
        // Mid-rise office / department store with storefront base, piers, cornice and rooftop plant
        float bh = 1.25f + den * 0.72f + val * 0.30f + h * 0.35f;
        m.box(cx - 1.10f, 0.02f, cz - 1.05f, cx + 1.10f, 0.48f, cz + 1.05f,
              0.72f, 0.75f, 0.82f, 0.45f, 0.48f, 0.54f, CELL_WIN_COM, MAT_WINDOW, CELL_WHITE, MAT_MATTE, 1.0f, 1.0f);
        m.sbox(cx - 1.02f, 0.05f, cz + 1.05f, cx + 1.02f, 0.30f, cz + 1.075f, 0.12f, 0.18f, 0.24f);
        m.sbox(cx - 1.02f, 0.05f, cz - 1.075f, cx + 1.02f, 0.30f, cz - 1.05f, 0.12f, 0.18f, 0.24f);
        m.awning_z(cx - 0.50f, cx + 0.50f, cz + 1.05f, 1.0f, 0.34f, 0.05f, 0.24f, AWN[gc][0], AWN[gc][1], AWN[gc][2]);
        m.cornice(cx - 1.10f, cz - 1.05f, cx + 1.10f, cz + 1.05f, 0.46f, 0.04f, 0.03f, 0.86f, 0.86f, 0.88f);
        m.box(cx - 0.92f, 0.48f, cz - 0.86f, cx + 0.92f, bh, cz + 0.86f,
              gr, gg, gb, 0.42f, 0.46f, 0.52f, CELL_WIN_COM, MAT_WINDOW, CELL_WHITE, MAT_MATTE, 1.0f, 1.0f);
        m.corner_columns(cx - 0.92f, cz - 0.86f, cx + 0.92f, cz + 0.86f, 0.48f, bh, 0.08f, 0.80f, 0.82f, 0.86f);
        m.cornice(cx - 0.92f, cz - 0.86f, cx + 0.92f, cz + 0.86f, bh - 0.05f, 0.05f, 0.04f, 0.88f, 0.88f, 0.90f);
        m.parapet(cx - 0.92f, cz - 0.86f, cx + 0.92f, cz + 0.86f, bh, 0.07f, 0.05f, 0.72f, 0.74f, 0.78f);
        m.sbox(cx - 0.40f, bh, cz - 0.40f, cx + 0.40f, bh + 0.30f, cz + 0.40f, 0.58f, 0.62f, 0.68f);
        m.hvac(cx - 0.68f, cz + 0.58f, bh, 0.9f);
        m.hvac(cx + 0.68f, cz - 0.58f, bh, 0.9f);
        if (den == 2) m.water_tank(cx + 0.66f, cz + 0.58f, bh, 0.9f);
    } else {
        // Two distinct iconic skyscraper silhouettes for a varied realistic downtown skyline!
        float bh = (den == 3 ? 3.2f : 4.6f) + val * 0.65f + h * 0.75f;
        int style = (tile_hash(x, y, 47) & 1);
        // Grand lobby podium with glazing and canopy
        m.box(cx - 1.22f, 0.02f, cz - 1.22f, cx + 1.22f, 0.62f, cz + 1.22f,
              0.66f, 0.70f, 0.78f, 0.36f, 0.40f, 0.46f, CELL_WIN_COM, MAT_WINDOW, CELL_GRAVEL, MAT_MATTE, 1.0f, 1.0f);
        m.sbox(cx - 1.10f, 0.05f, cz + 1.22f, cx + 1.10f, 0.40f, cz + 1.245f, 0.10f, 0.16f, 0.22f);
        m.sbox(cx - 1.10f, 0.05f, cz - 1.245f, cx + 1.10f, 0.40f, cz - 1.22f, 0.10f, 0.16f, 0.22f);
        m.sbox(cx - 0.55f, 0.44f, cz + 1.22f, cx + 0.55f, 0.49f, cz + 1.50f, 0.22f, 0.26f, 0.32f);
        m.sbox(cx - 0.50f, 0.02f, cz + 1.44f, cx - 0.46f, 0.44f, cz + 1.48f, 0.80f, 0.82f, 0.86f);
        m.sbox(cx + 0.46f, 0.02f, cz + 1.44f, cx + 0.50f, 0.44f, cz + 1.48f, 0.80f, 0.82f, 0.86f);
        m.cornice(cx - 1.22f, cz - 1.22f, cx + 1.22f, cz + 1.22f, 0.60f, 0.05f, 0.04f, 0.78f, 0.80f, 0.84f);

        if (style == 0) {
            // Art-Deco stepped glass tower with pyramid crown + spire
            float h1 = bh * 0.66f;
            m.box(cx - 0.94f, 0.62f, cz - 0.94f, cx + 0.94f, h1, cz + 0.94f,
                  gr, gg, gb, 0.36f, 0.40f, 0.46f, CELL_WIN_COM, MAT_WINDOW, CELL_GRAVEL, MAT_MATTE, 1.0f, 1.0f);
            m.corner_columns(cx - 0.94f, cz - 0.94f, cx + 0.94f, cz + 0.94f, 0.62f, h1, 0.09f, 0.72f, 0.75f, 0.80f);
            m.cornice(cx - 0.94f, cz - 0.94f, cx + 0.94f, cz + 0.94f, h1 * 0.5f, 0.04f, 0.035f, 0.80f, 0.82f, 0.86f);
            m.cornice(cx - 0.94f, cz - 0.94f, cx + 0.94f, cz + 0.94f, h1 - 0.05f, 0.05f, 0.05f, 0.84f, 0.86f, 0.90f);
            m.parapet(cx - 0.94f, cz - 0.94f, cx + 0.94f, cz + 0.94f, h1, 0.06f, 0.05f, 0.68f, 0.70f, 0.75f);
            m.box(cx - 0.66f, h1, cz - 0.66f, cx + 0.66f, bh, cz + 0.66f,
                  gr * 1.12f, gg * 1.12f, gb * 1.12f, 0.38f, 0.42f, 0.48f, CELL_WIN_COM, MAT_WINDOW, CELL_GRAVEL, MAT_MATTE, 1.0f, 1.0f);
            m.corner_columns(cx - 0.66f, cz - 0.66f, cx + 0.66f, cz + 0.66f, h1, bh, 0.07f, 0.76f, 0.78f, 0.84f);
            m.cornice(cx - 0.66f, cz - 0.66f, cx + 0.66f, cz + 0.66f, bh - 0.05f, 0.05f, 0.05f, 0.86f, 0.88f, 0.92f);
            m.hvac(cx - 0.80f, cz + 0.76f, h1, 0.8f);
            m.hvac(cx + 0.80f, cz - 0.76f, h1, 0.8f);
            m.box(cx - 0.42f, bh, cz - 0.42f, cx + 0.42f, bh + 0.48f, cz + 0.42f,
                  gr * 1.20f, gg * 1.20f, gb * 1.20f, 0.85f, 0.92f, 1.0f, CELL_WIN_COM, MAT_WINDOW, CELL_WHITE, MAT_MATTE, 1.0f, 1.0f, 1.0f, false);
            m.pyramid(cx, cz, 0.42f, 0.42f, bh + 0.48f, bh + 0.86f, 0.74f, 0.88f, 0.98f, MAT_MATTE, CELL_WHITE);
            m.sbox(cx - 0.435f, bh + 0.30f, cz - 0.435f, cx + 0.435f, bh + 0.35f, cz + 0.435f, 0.80f, 0.92f, 1.0f, MAT_EMISSIVE);
            m.sbox(cx - 0.025f, bh + 0.80f, cz - 0.025f, cx + 0.025f, bh + 1.55f, cz + 0.025f, 0.82f, 0.86f, 0.90f);
            m.sbox(cx - 0.07f, bh + 1.52f, cz - 0.07f, cx + 0.07f, bh + 1.66f, cz + 0.07f, 1.0f, 0.25f, 0.20f, MAT_EMISSIVE);
        } else {
            // Modern curtain-wall corporate tower: twin structural fins, glowing sky-lobby band, rooftop helipad
            float h_mid = bh * 0.56f;
            m.box(cx - 0.88f, 0.62f, cz - 0.76f, cx + 0.88f, bh, cz + 0.76f,
                  gr * 0.95f, gg * 1.02f, gb * 1.12f, 0.34f, 0.37f, 0.42f, CELL_WIN_COM, MAT_WINDOW, CELL_GRAVEL, MAT_MATTE, 1.0f, 1.0f);
            // Architectural steel side fins rising past the roofline
            m.sbox(cx - 0.96f, 0.62f, cz - 0.22f, cx - 0.88f, bh + 0.38f, cz + 0.22f, 0.78f, 0.82f, 0.88f, MAT_MATTE, CELL_METAL);
            m.sbox(cx + 0.88f, 0.62f, cz - 0.22f, cx + 0.96f, bh + 0.38f, cz + 0.22f, 0.78f, 0.82f, 0.88f, MAT_MATTE, CELL_METAL);
            // Glowing recessed mechanical / sky-lobby floor band
            m.sbox(cx - 0.90f, h_mid, cz - 0.78f, cx + 0.90f, h_mid + 0.14f, cz + 0.78f, 0.26f, 0.30f, 0.36f);
            m.sbox(cx - 0.905f, h_mid + 0.05f, cz - 0.785f, cx + 0.905f, h_mid + 0.09f, cz + 0.785f, 0.74f, 0.90f, 1.0f, MAT_EMISSIVE);
            m.parapet(cx - 0.88f, cz - 0.76f, cx + 0.88f, cz + 0.76f, bh, 0.14f, 0.06f, 0.64f, 0.68f, 0.74f);
            // Rooftop circular helipad + dual radio masts
            m.frustum(cx, cz, 0.42f, 0.42f, bh + 0.005f, bh + 0.03f, 12, 0.26f, 0.28f, 0.32f);
            m.sbox(cx - 0.14f, bh + 0.03f, cz - 0.18f, cx - 0.08f, bh + 0.04f, cz + 0.18f, 0.96f, 0.86f, 0.22f);
            m.sbox(cx + 0.08f, bh + 0.03f, cz - 0.18f, cx + 0.14f, bh + 0.04f, cz + 0.18f, 0.96f, 0.86f, 0.22f);
            m.sbox(cx - 0.08f, bh + 0.03f, cz - 0.03f, cx + 0.08f, bh + 0.04f, cz + 0.03f, 0.96f, 0.86f, 0.22f);
            m.sbox(cx - 0.94f, bh + 0.38f, cz - 0.02f, cx - 0.90f, bh + 1.05f, cz + 0.02f, 0.84f, 0.86f, 0.90f);
            m.sbox(cx + 0.90f, bh + 0.38f, cz - 0.02f, cx + 0.94f, bh + 1.05f, cz + 0.02f, 0.84f, 0.86f, 0.90f);
            m.sbox(cx - 0.95f, bh + 1.02f, cz - 0.04f, cx - 0.89f, bh + 1.10f, cz + 0.04f, 1.0f, 0.25f, 0.20f, MAT_EMISSIVE);
            m.sbox(cx + 0.89f, bh + 1.02f, cz - 0.04f, cx + 0.95f, bh + 1.10f, cz + 0.04f, 1.0f, 0.25f, 0.20f, MAT_EMISSIVE);
        }
    }
}

static void emit_industrial_3x3(MeshOut &m, int x, int y, int t) {
    float cx = (float)x + 0.5f, cz = (float)y + 0.5f;
    int idx = (t - IZB) / 9; // 0..7
    int den = idx % 4;
    float h = tile_rand01(x, y, 57);

    // Full +-1.50 concrete industrial apron with painted safety line
    m.top_rect(cx - 1.50f, cz - 1.50f, cx + 1.50f, cz + 1.50f, 0.015f,
               0.52f, 0.51f, 0.48f, 1.0f, MAT_MATTE, CELL_GRAVEL);
    m.top_rect(cx - 1.30f, cz + 1.26f, cx + 1.30f, cz + 1.30f, 0.026f, 0.86f, 0.74f, 0.22f, 1.0f, MAT_MATTE, CELL_WHITE);

    if (g_inst_sink) {
        static const ModelId IND_MDLS[3] = { MDL_IND_WAREHOUSE, MDL_MOD_FACTORY, MDL_IND_FACTORY };
        ModelId id = IND_MDLS[(den + (tile_hash(x, y, 59) % 3u)) % 3u];
        float yaw = (float)(tile_hash(x, y, 61) & 3u) * (PI_F * 0.5f);
        float sc = 2.65f + h * 0.18f;
        emit_inst(id, cx, 0.02f, cz, sc, sc * (0.95f + den * 0.12f), sc, yaw, 0.96f, 0.95f, 0.94f, 1.0f);
        return;
    }

    // Main factory/warehouse hall with plinth
    float bh = 0.55f + den * 0.24f + h * 0.16f;
    m.box(cx - 1.18f, 0.02f, cz - 0.72f, cx + 0.65f, bh, cz + 1.02f,
          0.72f, 0.68f, 0.62f, 0.48f, 0.50f, 0.54f, CELL_WIN_IND, MAT_WINDOW, CELL_METAL, MAT_MATTE, 1.0f, 1.0f);
    m.sbox(cx - 1.205f, 0.02f, cz - 0.735f, cx + 0.665f, 0.10f, cz + 1.035f, 0.46f, 0.46f, 0.48f, MAT_MATTE, CELL_GRAVEL);
    m.cornice(cx - 1.18f, cz - 0.72f, cx + 0.65f, cz + 1.02f, bh - 0.04f, 0.04f, 0.025f, 0.40f, 0.42f, 0.46f);

    // Loading docks with roll-up doors, bumpers and a covered ramp
    for (int k = 0; k < 3; ++k) {
        float dx = cx - 0.90f + k * 0.62f;
        m.sbox(dx, 0.10f, cz + 1.02f, dx + 0.40f, 0.34f, cz + 1.05f, 0.30f, 0.32f, 0.36f);
        m.sbox(dx + 0.02f, 0.12f, cz + 1.05f, dx + 0.06f, 0.30f, cz + 1.08f, 0.08f, 0.08f, 0.09f);
        m.sbox(dx + 0.34f, 0.12f, cz + 1.05f, dx + 0.38f, 0.30f, cz + 1.08f, 0.08f, 0.08f, 0.09f);
    }
    m.sbox(cx - 0.94f, 0.34f, cz + 1.02f, cx + 0.94f, 0.37f, cz + 1.22f, 0.40f, 0.42f, 0.46f);

    // Sawtooth skylights
    for (int s = 0; s < 2; ++s) {
        float sx = cx - 0.95f + s * 0.72f;
        m.gable_roof(sx, cz - 0.68f, sx + 0.66f, cz + 0.96f, bh, bh + 0.28f, 1,
                     0.56f, 0.58f, 0.62f, 0.72f, 0.68f, 0.62f, CELL_METAL);
    }
    // Roof vents
    m.frustum(cx + 0.48f, cz - 0.42f, 0.06f, 0.06f, bh, bh + 0.10f, 6, 0.62f, 0.64f, 0.68f, MAT_MATTE, CELL_METAL, false);
    m.frustum(cx + 0.48f, cz - 0.42f, 0.10f, 0.02f, bh + 0.10f, bh + 0.15f, 6, 0.50f, 0.52f, 0.56f, MAT_MATTE, CELL_METAL, false);

    // External pipe rack along the -X wall with risers
    m.sbox(cx - 1.26f, 0.28f, cz - 0.60f, cx - 1.21f, 0.33f, cz + 0.90f, 0.58f, 0.60f, 0.64f, MAT_MATTE, CELL_METAL);
    for (int k = 0; k < 4; ++k) {
        float pz = cz - 0.55f + k * 0.45f;
        m.sbox(cx - 1.255f, 0.02f, pz, cx - 1.215f, 0.28f, pz + 0.04f, 0.40f, 0.42f, 0.46f);
    }
    m.sbox(cx - 1.26f, 0.33f, cz - 0.04f, cx - 1.21f, bh + 0.12f, cz + 0.02f, 0.80f, 0.30f, 0.20f);

    // Storage silos with banding, cone caps and ladders
    if (den >= 1) {
        float ht0 = 0.98f + den * 0.12f, ht1 = 0.82f + den * 0.12f;
        m.frustum(cx + 0.98f, cz - 0.68f, 0.28f, 0.28f, 0.02f, ht0, 8, 0.78f, 0.80f, 0.82f, MAT_MATTE, CELL_METAL, false);
        m.frustum(cx + 0.98f, cz - 0.68f, 0.30f, 0.30f, ht0 * 0.5f, ht0 * 0.5f + 0.05f, 8, 0.52f, 0.54f, 0.58f, MAT_MATTE, CELL_METAL, false);
        m.frustum(cx + 0.98f, cz - 0.68f, 0.29f, 0.04f, ht0, ht0 + 0.16f, 8, 0.66f, 0.68f, 0.72f, MAT_MATTE, CELL_METAL, false);
        m.frustum(cx + 0.98f, cz + 0.05f, 0.28f, 0.28f, 0.02f, ht1, 8, 0.74f, 0.76f, 0.79f, MAT_MATTE, CELL_METAL, false);
        m.frustum(cx + 0.98f, cz + 0.05f, 0.30f, 0.30f, ht1 * 0.5f, ht1 * 0.5f + 0.05f, 8, 0.52f, 0.54f, 0.58f, MAT_MATTE, CELL_METAL, false);
        m.frustum(cx + 0.98f, cz + 0.05f, 0.29f, 0.04f, ht1, ht1 + 0.16f, 8, 0.62f, 0.64f, 0.68f, MAT_MATTE, CELL_METAL, false);
        m.sbox(cx + 0.66f, 0.02f, cz - 0.40f, cx + 0.69f, ht0 + 0.10f, cz - 0.37f, 0.30f, 0.30f, 0.32f);
    }

    // Smokestack(s) with red/white aviation banding and a cap ring
    float sh0 = 1.55f + den * 0.35f;
    m.frustum(cx + 0.96f, cz + 0.82f, 0.18f, 0.12f, 0.02f, sh0, 8, 0.68f, 0.44f, 0.36f, MAT_MATTE, CELL_BRICK);
    m.frustum(cx + 0.96f, cz + 0.82f, 0.14f, 0.125f, sh0 - 0.17f, sh0, 8, 0.90f, 0.90f, 0.90f);
    m.frustum(cx + 0.96f, cz + 0.82f, 0.150f, 0.140f, sh0 - 0.42f, sh0 - 0.30f, 8, 0.86f, 0.22f, 0.18f);
    if (den >= 2) {
        m.frustum(cx - 0.82f, cz - 1.05f, 0.16f, 0.11f, 0.02f, 1.35f + den * 0.28f, 8, 0.62f, 0.42f, 0.36f, MAT_MATTE, CELL_BRICK);
    }
    // Cargo crates + pallet stack
    m.sbox(cx - 1.15f, 0.02f, cz - 1.25f, cx - 0.45f, 0.28f, cz - 0.92f, 0.82f, 0.56f, 0.22f);
    m.sbox(cx - 0.30f, 0.02f, cz - 1.22f, cx + 0.08f, 0.20f, cz - 0.96f, 0.30f, 0.44f, 0.62f);
    m.sbox(cx - 0.26f, 0.20f, cz - 1.19f, cx + 0.04f, 0.36f, cz - 0.99f, 0.74f, 0.30f, 0.22f);
}

static void emit_hospital_3x3(MeshOut &m, int x, int y) {
    float cx = (float)x + 0.5f, cz = (float)y + 0.5f;
    m.top_rect(cx - 1.50f, cz - 1.50f, cx + 1.50f, cz + 1.50f, 0.015f, 0.70f, 0.73f, 0.76f, 1.0f, MAT_MATTE, CELL_WHITE);
    if (g_inst_sink) {
        emit_inst(MDL_HOSPITAL, cx, 0.02f, cz, 2.75f, 2.75f, 2.75f, 0.0f, 1.0f, 1.0f, 1.0f, 1.0f);
        return;
    }
    m.box(cx - 1.08f, 0.02f, cz - 0.72f, cx + 1.08f, 1.35f, cz + 0.72f,
          0.95f, 0.96f, 0.98f, 0.84f, 0.86f, 0.88f, CELL_WIN_APT, MAT_WINDOW, CELL_WHITE, MAT_MATTE, 1.0f, 1.0f);
    m.box(cx - 0.48f, 0.02f, cz - 1.12f, cx + 0.48f, 1.65f, cz + 1.12f,
          0.96f, 0.97f, 0.99f, 0.86f, 0.88f, 0.90f, CELL_WIN_APT, MAT_WINDOW, CELL_WHITE, MAT_MATTE, 1.0f, 1.0f);
    m.cornice(cx - 1.08f, cz - 0.72f, cx + 1.08f, cz + 0.72f, 1.30f, 0.05f, 0.03f, 0.80f, 0.84f, 0.88f);
    m.cornice(cx - 0.48f, cz - 1.12f, cx + 0.48f, cz + 1.12f, 1.60f, 0.05f, 0.03f, 0.80f, 0.84f, 0.88f);
    // Bright red cross on roof (split arms so center square never Z-fights itself, seated +0.004 above roof)
    m.sbox(cx - 0.32f, 1.654f, cz - 0.10f, cx + 0.32f, 1.710f, cz + 0.10f, 0.92f, 0.18f, 0.18f, MAT_EMISSIVE);
    m.sbox(cx - 0.10f, 1.654f, cz - 0.32f, cx + 0.10f, 1.710f, cz - 0.10f, 0.92f, 0.18f, 0.18f, MAT_EMISSIVE);
    m.sbox(cx - 0.10f, 1.654f, cz + 0.10f, cx + 0.10f, 1.710f, cz + 0.32f, 0.92f, 0.18f, 0.18f, MAT_EMISSIVE);
    // Ambulance bay canopy with posts and red stripe, entrance doors
    m.sbox(cx - 0.46f, 0.50f, cz + 1.12f, cx + 0.46f, 0.55f, cz + 1.46f, 0.90f, 0.92f, 0.94f);
    m.sbox(cx - 0.46f, 0.50f, cz + 1.44f, cx + 0.46f, 0.55f, cz + 1.46f, 0.88f, 0.20f, 0.18f);
    m.sbox(cx - 0.44f, 0.02f, cz + 1.40f, cx - 0.40f, 0.50f, cz + 1.44f, 0.82f, 0.84f, 0.86f);
    m.sbox(cx + 0.40f, 0.02f, cz + 1.40f, cx + 0.44f, 0.50f, cz + 1.44f, 0.82f, 0.84f, 0.86f);
    m.door_z(cx, cz + 1.12f, 1.0f, 0.20f, 0.36f, 0.20f, 0.30f, 0.38f);
    // Rooftop helipad on the east wing with an H marking and rim light
    m.frustum(cx + 0.78f, cz, 0.30f, 0.30f, 1.354f, 1.372f, 12, 0.30f, 0.32f, 0.34f);
    m.sbox(cx + 0.68f, 1.372f, cz - 0.14f, cx + 0.72f, 1.378f, cz + 0.14f, 0.96f, 0.96f, 0.96f);
    m.sbox(cx + 0.84f, 1.372f, cz - 0.14f, cx + 0.88f, 1.378f, cz + 0.14f, 0.96f, 0.96f, 0.96f);
    m.sbox(cx + 0.72f, 1.372f, cz - 0.02f, cx + 0.84f, 1.378f, cz + 0.02f, 0.96f, 0.96f, 0.96f);
    m.hvac(cx - 0.72f, cz + 0.34f, 1.35f, 1.0f);
    m.hvac(cx - 0.72f, cz - 0.34f, 1.35f, 1.0f);
}

static void emit_church_3x3(MeshOut &m, int x, int y) {
    float cx = (float)x + 0.5f, cz = (float)y + 0.5f;
    m.top_rect(cx - 1.50f, cz - 1.50f, cx + 1.50f, cz + 1.50f, 0.015f, 0.58f, 0.74f, 0.42f, 1.0f, MAT_MATTE, CELL_GRASS);
    m.top_rect(cx - 0.12f, cz + 1.04f, cx + 0.12f, cz + 1.44f, 0.02f, 0.76f, 0.74f, 0.70f, 1.0f, MAT_MATTE, CELL_WHITE);
    if (g_inst_sink) {
        emit_inst(MDL_CHURCH, cx, 0.02f, cz, 2.40f, 2.40f, 2.40f, 0.0f, 1.0f, 1.0f, 1.0f, 1.0f);
        emit_inst(MDL_TREE_OAK, cx - 1.1f, 0.02f, cz + 1.0f, 0.75f, 0.80f, 0.75f, 1.2f);
        emit_inst(MDL_TREE_PINE, cx + 1.1f, 0.02f, cz - 1.0f, 0.85f, 0.92f, 0.85f, 2.4f);
        return;
    }
    // Stone nave with plinth
    m.box(cx - 0.68f, 0.02f, cz - 1.02f, cx + 0.68f, 0.82f, cz + 0.92f,
          0.88f, 0.84f, 0.76f, 0.88f, 0.84f, 0.76f, CELL_WIN_RES, MAT_WINDOW, CELL_WHITE, MAT_MATTE, 0.5f, 0.5f, 1.0f, false);
    m.sbox(cx - 0.70f, 0.02f, cz - 1.04f, cx + 0.70f, 0.10f, cz + 0.94f, 0.64f, 0.62f, 0.58f, MAT_MATTE, CELL_GRAVEL);
    m.gable_roof(cx - 0.74f, cz - 1.06f, cx + 0.74f, cz + 0.96f, 0.82f, 1.38f, 1, 0.30f, 0.34f, 0.42f, 0.88f, 0.84f, 0.76f, CELL_SHINGLE);
    // Flying buttresses between the windows
    for (int k = 0; k < 3; ++k) {
        float bz = cz - 0.78f + k * 0.58f;
        m.sbox(cx - 0.78f, 0.02f, bz, cx - 0.68f, 0.64f, bz + 0.08f, 0.82f, 0.78f, 0.70f);
        m.sbox(cx + 0.68f, 0.02f, bz, cx + 0.78f, 0.64f, bz + 0.08f, 0.82f, 0.78f, 0.70f);
    }
    // Rose window on the apse + arched door on the tower
    m.sbox(cx - 0.15f, 0.40f, cz - 1.04f, cx + 0.15f, 0.70f, cz - 1.02f, 0.34f, 0.52f, 0.88f, MAT_EMISSIVE);
    m.sbox(cx - 0.015f, 0.40f, cz - 1.045f, cx + 0.015f, 0.70f, cz - 1.04f, 0.90f, 0.86f, 0.78f);
    m.sbox(cx - 0.15f, 0.54f, cz - 1.045f, cx + 0.15f, 0.56f, cz - 1.04f, 0.90f, 0.86f, 0.78f);
    // Bell tower with belfry openings, cornice, spire and cross
    m.sbox(cx - 0.28f, 0.02f, cz + 0.48f, cx + 0.28f, 1.92f, cz + 1.04f, 0.90f, 0.86f, 0.78f);
    m.door_z(cx, cz + 1.04f, 1.0f, 0.10f, 0.40f, 0.30f, 0.20f, 0.14f);
    m.sbox(cx - 0.09f, 1.34f, cz + 1.04f, cx + 0.09f, 1.72f, cz + 1.065f, 0.12f, 0.12f, 0.15f);
    m.sbox(cx - 0.09f, 1.34f, cz + 0.455f, cx + 0.09f, 1.72f, cz + 0.48f, 0.12f, 0.12f, 0.15f);
    m.sbox(cx - 0.305f, 1.34f, cz + 0.67f, cx - 0.28f, 1.72f, cz + 0.85f, 0.12f, 0.12f, 0.15f);
    m.sbox(cx + 0.28f, 1.34f, cz + 0.67f, cx + 0.305f, 1.72f, cz + 0.85f, 0.12f, 0.12f, 0.15f);
    m.cornice(cx - 0.28f, cz + 0.48f, cx + 0.28f, cz + 1.04f, 1.86f, 0.06f, 0.04f, 0.78f, 0.74f, 0.68f);
    m.pyramid(cx, cz + 0.76f, 0.34f, 0.34f, 1.92f, 2.85f, 0.24f, 0.28f, 0.36f, MAT_MATTE, CELL_SHINGLE);
    m.sbox(cx - 0.012f, 2.85f, cz + 0.748f, cx + 0.012f, 3.12f, cz + 0.772f, 0.92f, 0.82f, 0.36f);
    m.sbox(cx - 0.07f, 3.00f, cz + 0.752f, cx + 0.07f, 3.03f, cz + 0.768f, 0.92f, 0.82f, 0.36f);
}

static void emit_fire_station_3x3(MeshOut &m, int x, int y) {
    float cx = (float)x + 0.5f, cz = (float)y + 0.5f;
    m.top_rect(cx - 1.50f, cz - 1.50f, cx + 1.50f, cz + 1.50f, 0.015f, 0.60f, 0.60f, 0.62f, 1.0f, MAT_MATTE, CELL_WHITE);
    if (g_inst_sink) {
        // Asphalt apparatus forecourt apron + dedicated AAA Brick Fire Station (m23!)
        m.top_rect(cx - 1.24f, cz + 0.72f, cx + 1.24f, cz + 1.42f, 0.022f, 0.48f, 0.49f, 0.52f, 1.0f, MAT_MATTE, CELL_ASPHALT);
        emit_inst(MDL_CITY_HALL, cx, 0.02f, cz, 2.55f, 2.55f, 2.55f, 0.0f, 1.0f, 1.0f, 1.0f, 1.0f);
        emit_inst(MDL_VEH_FIRETRUCK, cx - 0.30f, 0.024f, cz + 1.12f, 0.70f, 0.70f, 0.70f, PI_F * 0.5f, 1, 1, 1, 0.5f);
        return;
    }
    m.top_rect(cx - 1.15f, cz + 0.84f, cx + 0.95f, cz + 1.40f, 0.02f, 0.40f, 0.41f, 0.44f, 1.0f, MAT_MATTE, CELL_ASPHALT);
    m.box(cx - 1.15f, 0.02f, cz - 0.78f, cx + 1.15f, 0.86f, cz + 0.78f,
          0.78f, 0.24f, 0.20f, 0.46f, 0.46f, 0.48f, CELL_BRICK, MAT_MATTE, CELL_WHITE, MAT_MATTE, 1.0f, 1.0f);
    m.cornice(cx - 1.15f, cz - 0.78f, cx + 1.15f, cz + 0.78f, 0.80f, 0.06f, 0.04f, 0.92f, 0.92f, 0.92f);
    m.parapet(cx - 1.15f, cz - 0.78f, cx + 1.15f, cz + 0.78f, 0.86f, 0.06f, 0.05f, 0.70f, 0.20f, 0.17f);
    // Garage bays: dark opening, white roll-up door with panel lines, red frame
    for (int k = -1; k <= 1; ++k) {
        float gx = cx + k * 0.68f;
        m.sbox(gx - 0.28f, 0.02f, cz + 0.78f, gx + 0.28f, 0.58f, cz + 0.80f, 0.12f, 0.12f, 0.14f);
        m.sbox(gx - 0.24f, 0.02f, cz + 0.80f, gx + 0.24f, 0.54f, cz + 0.82f, 0.92f, 0.92f, 0.92f);
        for (int s = 1; s < 4; ++s)
            m.sbox(gx - 0.24f, 0.02f + s * 0.13f, cz + 0.82f, gx + 0.24f, 0.025f + s * 0.13f, cz + 0.825f, 0.62f, 0.62f, 0.64f);
    }
    // Hose drying tower + beacon + flagpole
    m.sbox(cx + 0.65f, 0.02f, cz - 0.85f, cx + 1.15f, 1.65f, cz - 0.32f, 0.72f, 0.20f, 0.18f, MAT_MATTE, CELL_BRICK);
    m.cornice(cx + 0.65f, cz - 0.85f, cx + 1.15f, cz - 0.32f, 1.60f, 0.06f, 0.03f, 0.90f, 0.90f, 0.90f);
    m.sbox(cx + 0.78f, 1.65f, cz - 0.72f, cx + 1.02f, 1.85f, cz - 0.45f, 1.0f, 0.35f, 0.15f, MAT_EMISSIVE);
    m.sbox(cx - 1.10f, 0.02f, cz + 1.28f, cx - 1.07f, 1.10f, cz + 1.31f, 0.82f, 0.84f, 0.86f);
    m.sbox(cx - 1.07f, 0.84f, cz + 1.285f, cx - 0.78f, 1.08f, cz + 1.295f, 0.20f, 0.30f, 0.76f);
    m.hvac(cx - 0.40f, cz - 0.20f, 0.86f, 0.9f);
}

static void emit_police_station_3x3(MeshOut &m, int x, int y) {
    float cx = (float)x + 0.5f, cz = (float)y + 0.5f;
    m.top_rect(cx - 1.50f, cz - 1.50f, cx + 1.50f, cz + 1.50f, 0.015f, 0.66f, 0.70f, 0.76f, 1.0f, MAT_MATTE, CELL_WHITE);
    if (g_inst_sink) {
        emit_inst(MDL_POLICE_STATION, cx, 0.02f, cz, 2.65f, 2.65f, 2.65f, 0.0f, 1.0f, 1.0f, 1.0f, 1.0f);
        emit_inst(MDL_VEH_POLICE, cx - 0.55f, 0.02f, cz + 1.12f, 0.42f, 0.42f, 0.42f, PI_F * 0.5f, 1, 1, 1, 0.5f);
        return;
    }
    m.box(cx - 1.12f, 0.02f, cz - 0.88f, cx + 1.12f, 1.05f, cz + 0.88f,
          0.84f, 0.88f, 0.94f, 0.24f, 0.44f, 0.76f, CELL_WIN_APT, MAT_WINDOW, CELL_WHITE, MAT_MATTE, 1.0f, 1.0f);
    // Blue cornice trim
    m.sbox(cx - 1.18f, 0.96f, cz - 0.94f, cx + 1.18f, 1.12f, cz + 0.94f, 0.18f, 0.40f, 0.78f);
    m.parapet(cx - 1.18f, cz - 0.94f, cx + 1.18f, cz + 0.94f, 1.12f, 0.06f, 0.05f, 0.16f, 0.34f, 0.68f);
    // Columned portico with steps and pediment
    for (int k = 0; k < 4; ++k) {
        float px = cx - 0.45f + k * 0.30f;
        m.sbox(px - 0.03f, 0.10f, cz + 0.90f, px + 0.03f, 0.94f, cz + 0.96f, 0.92f, 0.92f, 0.94f);
    }
    m.sbox(cx - 0.56f, 0.94f, cz + 0.88f, cx + 0.56f, 1.00f, cz + 1.10f, 0.90f, 0.92f, 0.96f);
    m.sbox(cx - 0.60f, 0.02f, cz + 0.88f, cx + 0.60f, 0.06f, cz + 1.12f, 0.70f, 0.70f, 0.72f);
    m.sbox(cx - 0.64f, 0.02f, cz + 1.12f, cx + 0.64f, 0.04f, cz + 1.22f, 0.66f, 0.66f, 0.68f);
    m.door_z(cx, cz + 0.88f, 1.0f, 0.14f, 0.40f, 0.14f, 0.24f, 0.46f);
    // Central roof penthouse + light bar + antenna mast & flag
    m.sbox(cx - 0.46f, 1.12f, cz - 0.46f, cx + 0.46f, 1.42f, cz + 0.46f, 0.76f, 0.82f, 0.90f);
    m.sbox(cx - 0.20f, 1.42f, cz - 0.08f, cx, 1.56f, cz + 0.08f, 0.20f, 0.62f, 1.0f, MAT_EMISSIVE);
    m.sbox(cx, 1.42f, cz - 0.08f, cx + 0.20f, 1.56f, cz + 0.08f, 1.0f, 0.22f, 0.20f, MAT_EMISSIVE);
    m.sbox(cx + 0.30f, 1.42f, cz - 0.015f, cx + 0.33f, 2.05f, cz + 0.015f, 0.80f, 0.82f, 0.86f);
    m.sbox(cx - 0.70f, 1.12f, cz + 0.30f, cx - 0.66f, 1.60f, cz + 0.34f, 0.82f, 0.84f, 0.88f);
    m.hvac(cx + 0.80f, cz - 0.50f, 1.12f, 0.9f);
}

static void emit_coal_plant_4x4(MeshOut &m, int x, int y) {
    // 4x4 footprint: [x-1..x+3, y-1..y+3]
    float x0 = (float)(x - 1), z0 = (float)(y - 1);
    float cx = x0 + 2.0f, cz = z0 + 2.0f;
    m.top_rect(x0, z0, x0 + 4.0f, z0 + 4.0f, 0.015f, 0.44f, 0.44f, 0.46f, 1.0f, MAT_MATTE, CELL_GRAVEL);
    if (g_inst_sink) {
        emit_inst(MDL_COAL_POWER, cx, 0.02f, cz, 3.75f, 3.75f, 3.75f, 0.0f, 1.0f, 1.0f, 1.0f, 1.0f);
        return;
    }
    // Turbine hall
    m.box(x0 + 0.30f, 0.02f, z0 + 1.40f, x0 + 3.45f, 1.18f, z0 + 3.55f,
          0.56f, 0.58f, 0.62f, 0.38f, 0.40f, 0.44f, CELL_WIN_IND, MAT_WINDOW, CELL_METAL, MAT_MATTE, 1.0f, 1.0f);
    // Dark coal mound
    m.pyramid(x0 + 0.95f, z0 + 0.85f, 0.72f, 0.58f, 0.02f, 0.68f, 0.16f, 0.16f, 0.18f, MAT_MATTE, CELL_GRAVEL);
    // 4 tall striped smokestacks!
    for (int i = 0; i < 2; ++i)
        for (int j = 0; j < 2; ++j) {
            float sx = x0 + 2.25f + i * 0.95f, sz = z0 + 0.68f + j * 0.82f;
            m.frustum(sx, sz, 0.24f, 0.16f, 0.02f, 2.75f, 8, 0.64f, 0.46f, 0.40f, MAT_MATTE, CELL_BRICK);
            m.frustum(sx, sz, 0.20f, 0.175f, 2.15f, 2.48f, 8, 0.92f, 0.28f, 0.22f);
            m.frustum(sx, sz, 0.175f, 0.162f, 2.48f, 2.75f, 8, 0.95f, 0.95f, 0.95f);
        }
    (void)cx; (void)cz;
}

static void emit_nuclear_plant_4x4(MeshOut &m, int x, int y) {
    float x0 = (float)(x - 1), z0 = (float)(y - 1);
    m.top_rect(x0, z0, x0 + 4.0f, z0 + 4.0f, 0.015f, 0.66f, 0.70f, 0.74f, 1.0f, MAT_MATTE, CELL_WHITE);
    if (g_inst_sink) {
        emit_inst(MDL_NUCLEAR_POWER, x0 + 2.0f, 0.02f, z0 + 2.0f, 3.85f, 3.85f, 3.85f, 0.0f, 1.0f, 1.0f, 1.0f, 1.0f);
        return;
    }
    // Twin hyperbolic cooling towers!
    float towers[2][2] = { { x0 + 1.05f, z0 + 1.15f }, { x0 + 2.95f, z0 + 1.15f } };
    for (int k = 0; k < 2; ++k) {
        float tx = towers[k][0], tz = towers[k][1];
        m.frustum(tx, tz, 0.76f, 0.50f, 0.02f, 1.35f, 12, 0.88f, 0.90f, 0.92f, MAT_MATTE, CELL_WHITE, false);
        m.frustum(tx, tz, 0.50f, 0.60f, 1.35f, 2.55f, 12, 0.92f, 0.94f, 0.96f, MAT_MATTE, CELL_WHITE, true);
        // Dark interior rim hint
        m.frustum(tx, tz, 0.48f, 0.48f, 2.50f, 2.57f, 12, 0.36f, 0.40f, 0.45f, MAT_MATTE, CELL_WHITE, true);
    }
    // Reactor containment dome
    m.frustum(x0 + 1.25f, z0 + 2.95f, 0.72f, 0.72f, 0.02f, 1.05f, 12, 0.92f, 0.94f, 0.96f, MAT_MATTE, CELL_WHITE, false);
    m.dome(x0 + 1.25f, z0 + 2.95f, 0.72f, 1.05f, 0.68f, 12, 0.94f, 0.96f, 0.98f);
    // Control building with cyan accent
    m.box(x0 + 2.15f, 0.02f, z0 + 2.30f, x0 + 3.65f, 0.92f, z0 + 3.55f,
          0.74f, 0.80f, 0.86f, 0.28f, 0.56f, 0.82f, CELL_WIN_COM, MAT_WINDOW, CELL_WHITE, MAT_MATTE, 1.0f, 1.0f);
    m.sbox(x0 + 2.65f, 0.92f, z0 + 2.75f, x0 + 3.15f, 1.10f, z0 + 3.15f, 0.42f, 0.92f, 1.0f, MAT_EMISSIVE);
}

static void emit_stadium_4x4(MeshOut &m, int x, int y, bool active_game) {
    float x0 = (float)(x - 1), z0 = (float)(y - 1);
    float cx = x0 + 2.0f, cz = z0 + 2.0f;
    m.top_rect(x0, z0, x0 + 4.0f, z0 + 4.0f, 0.015f, 0.62f, 0.66f, 0.68f, 1.0f, MAT_MATTE, CELL_WHITE);
    if (g_inst_sink) {
        emit_inst(MDL_STADIUM, cx, 0.02f, cz, 3.88f, 3.88f, 3.88f, 0.0f, 1.0f, 1.0f, 1.0f, 1.0f);
        return;
    }
    // Striped green pitch in the center
    m.top_rect(cx - 1.22f, cz - 1.05f, cx + 1.22f, cz + 1.05f, 0.06f, 1.0f, 1.0f, 1.0f, 1.0f, MAT_MATTE, CELL_PITCH);
    // Tiered bowl stands around pitch
    m.sbox(x0 + 0.16f, 0.02f, z0 + 0.16f, x0 + 3.84f, 0.68f, z0 + 0.92f, 0.86f, 0.86f, 0.88f);
    m.sbox(x0 + 0.16f, 0.02f, z0 + 3.08f, x0 + 3.84f, 0.68f, z0 + 3.84f, 0.86f, 0.86f, 0.88f);
    m.sbox(x0 + 0.16f, 0.02f, z0 + 0.92f, x0 + 0.82f, 0.68f, z0 + 3.08f, 0.84f, 0.84f, 0.86f);
    m.sbox(x0 + 3.18f, 0.02f, z0 + 0.92f, x0 + 3.84f, 0.68f, z0 + 3.08f, 0.84f, 0.84f, 0.86f);
    // Vibrant seating stripe
    float seat_r = active_game ? 0.95f : 0.22f, seat_g = active_game ? 0.42f : 0.52f, seat_b = active_game ? 0.22f : 0.84f;
    m.sbox(x0 + 0.30f, 0.68f, z0 + 0.30f, x0 + 3.70f, 0.86f, z0 + 0.78f, seat_r, seat_g, seat_b);
    m.sbox(x0 + 0.30f, 0.68f, z0 + 3.22f, x0 + 3.70f, 0.86f, z0 + 3.70f, seat_r, seat_g, seat_b);
    m.sbox(x0 + 0.30f, 0.68f, z0 + 0.78f, x0 + 0.68f, 0.86f, z0 + 3.22f, seat_r, seat_g, seat_b);
    m.sbox(x0 + 3.32f, 0.68f, z0 + 0.78f, x0 + 3.70f, 0.86f, z0 + 3.22f, seat_r, seat_g, seat_b);
    // 4 blazing floodlight towers + glowing scoreboard/jumbotron on north stand!
    float fc[4][2] = { { x0 + 0.28f, z0 + 0.28f }, { x0 + 3.72f, z0 + 0.28f }, { x0 + 0.28f, z0 + 3.72f }, { x0 + 3.72f, z0 + 3.72f } };
    for (int k = 0; k < 4; ++k) {
        m.sbox(fc[k][0] - 0.06f, 0.86f, fc[k][1] - 0.06f, fc[k][0] + 0.06f, 1.90f, fc[k][1] + 0.06f, 0.65f, 0.68f, 0.72f);
        m.sbox(fc[k][0] - 0.16f, 1.85f, fc[k][1] - 0.16f, fc[k][0] + 0.16f, 2.08f, fc[k][1] + 0.16f, 1.0f, 0.98f, 0.86f, MAT_EMISSIVE);
    }
    m.sbox(cx - 0.62f, 0.86f, z0 + 0.18f, cx + 0.62f, 1.48f, z0 + 0.30f, 0.20f, 0.22f, 0.26f);
    m.sbox(cx - 0.56f, 0.92f, z0 + 0.30f, cx + 0.56f, 1.42f, z0 + 0.32f,
           active_game ? 0.36f : 0.18f, active_game ? 0.90f : 0.42f, active_game ? 0.48f : 0.70f, MAT_EMISSIVE);
}

static void emit_seaport_4x4(MeshOut &m, const Micropolis &sim, int x, int y) {
    float x0 = (float)(x - 1), z0 = (float)(y - 1);
    float cx = x0 + 2.0f, cz = z0 + 2.0f;
    // Full 0..4 sealed concrete quay deck + solid seawall down to water
    m.top_rect(x0, z0, x0 + 4.0f, z0 + 4.0f, 0.04f, 0.56f, 0.57f, 0.59f, 1.0f, MAT_MATTE, CELL_GRAVEL);
    m.sbox(x0, WATER_Y, z0, x0 + 4.0f, 0.04f, z0 + 4.0f, 0.44f, 0.46f, 0.48f);
    // Yellow safety quay edge stripes on water-facing sides
    bool w_e = is_water(raw_tile(sim, x + 3, y)) || is_water(raw_tile(sim, x + 3, y + 1));
    bool w_w = is_water(raw_tile(sim, x - 2, y)) || is_water(raw_tile(sim, x - 2, y + 1));
    bool w_n = is_water(raw_tile(sim, x, y - 2)) || is_water(raw_tile(sim, x + 1, y - 2));
    bool w_s = is_water(raw_tile(sim, x, y + 3)) || is_water(raw_tile(sim, x + 1, y + 3));
    if (w_e) m.top_rect(x0 + 3.82f, z0 + 0.08f, x0 + 3.92f, z0 + 3.92f, 0.046f, 0.92f, 0.76f, 0.18f, 1.0f, MAT_MATTE, CELL_WHITE);
    if (w_w) m.top_rect(x0 + 0.08f, z0 + 0.08f, x0 + 0.18f, z0 + 3.92f, 0.046f, 0.92f, 0.76f, 0.18f, 1.0f, MAT_MATTE, CELL_WHITE);
    if (w_n) m.top_rect(x0 + 0.08f, z0 + 0.08f, x0 + 3.92f, z0 + 0.18f, 0.046f, 0.92f, 0.76f, 0.18f, 1.0f, MAT_MATTE, CELL_WHITE);
    if (w_s) m.top_rect(x0 + 0.08f, z0 + 3.82f, x0 + 3.92f, z0 + 3.92f, 0.046f, 0.92f, 0.76f, 0.18f, 1.0f, MAT_MATTE, CELL_WHITE);
    if (g_inst_sink) {
        // Rotate crane boom toward whichever side actually touches water!
        float port_yaw = w_e ? 0.0f : (w_s ? -PI_F * 0.5f : (w_w ? PI_F : (w_n ? PI_F * 0.5f : 0.0f)));
        emit_inst(MDL_SEAPORT, cx, 0.04f, cz, 3.80f, 3.80f, 3.80f, port_yaw, 1.0f, 1.0f, 1.0f, 1.0f);
        if (w_e)      emit_inst(MDL_SHIP, x0 + 4.42f, WATER_Y, cz, 2.15f, 2.15f, 2.15f, 0.0f, 1, 1, 1, 0.5f);
        else if (w_w) emit_inst(MDL_SHIP, x0 - 0.42f, WATER_Y, cz, 2.15f, 2.15f, 2.15f, PI_F, 1, 1, 1, 0.5f);
        else if (w_s) emit_inst(MDL_SHIP, cx, WATER_Y, z0 + 4.42f, 2.15f, 2.15f, 2.15f, PI_F * 0.5f, 1, 1, 1, 0.5f);
        else if (w_n) emit_inst(MDL_SHIP, cx, WATER_Y, z0 - 0.42f, 2.15f, 2.15f, 2.15f, -PI_F * 0.5f, 1, 1, 1, 0.5f);
        return;
    }
    // Compact legacy fallback (sim_test)
    m.box(x0 + 0.28f, 0.04f, z0 + 0.32f, x0 + 2.15f, 0.68f, z0 + 1.65f,
          0.74f, 0.76f, 0.78f, 0.34f, 0.48f, 0.66f, CELL_METAL, MAT_MATTE, CELL_METAL, MAT_MATTE, 1.0f, 1.0f, 1.0f, false);
    m.gable_roof(x0 + 0.24f, z0 + 0.28f, x0 + 2.19f, z0 + 1.69f, 0.68f, 1.02f, 0, 0.34f, 0.48f, 0.66f, 0.72f, 0.74f, 0.78f, CELL_METAL);
    m.sbox(x0 + 0.32f, 0.04f, z0 + 2.15f, x0 + 1.25f, 0.34f, z0 + 2.65f, 0.88f, 0.28f, 0.22f, MAT_MATTE, CELL_METAL);
    m.sbox(x0 + 0.32f, 0.34f, z0 + 2.15f, x0 + 1.25f, 0.64f, z0 + 2.65f, 0.20f, 0.54f, 0.88f, MAT_MATTE, CELL_METAL);
    m.sbox(x0 + 2.75f, 0.04f, z0 + 0.75f, x0 + 2.95f, 1.95f, z0 + 0.95f, 0.94f, 0.70f, 0.16f);
    m.sbox(x0 + 2.75f, 0.04f, z0 + 2.25f, x0 + 2.95f, 1.95f, z0 + 2.45f, 0.94f, 0.70f, 0.16f);
    m.sbox(x0 + 2.65f, 1.85f, z0 + 0.60f, x0 + 3.05f, 2.02f, z0 + 2.65f, 0.96f, 0.74f, 0.18f);
}

static void emit_airport_6x6(MeshOut &m, int x, int y) {
    // 6x6 footprint: [x-1..x+5, y-1..y+5]
    float x0 = (float)(x - 1), z0 = (float)(y - 1);
    // Airfield grass (0..6 full seal) + cleanly stratified tarmac/taxiway/runway/markings (zero Z-fighting!)
    m.top_rect(x0, z0, x0 + 6.0f, z0 + 6.0f, 0.015f, 0.58f, 0.74f, 0.42f, 1.0f, MAT_MATTE, CELL_GRASS);
    m.top_rect(x0 + 0.30f, z0 + 0.30f, x0 + 5.70f, z0 + 2.45f, 0.024f, 0.56f, 0.57f, 0.59f, 1.0f, MAT_MATTE, CELL_ASPHALT);
    m.top_rect(x0 + 0.80f, z0 + 2.45f, x0 + 1.55f, z0 + 3.25f, 0.028f, 0.38f, 0.39f, 0.41f, 1.0f, MAT_MATTE, CELL_ASPHALT);
    m.top_rect(x0 + 1.15f, z0 + 2.45f, x0 + 1.21f, z0 + 3.25f, 0.034f, 0.94f, 0.80f, 0.20f, 1.0f, MAT_MATTE, CELL_WHITE);
    // Main east-west runway with crisp centerline dashes + threshold piano keys
    m.top_rect(x0 + 0.25f, z0 + 3.25f, x0 + 5.75f, z0 + 5.10f, 0.038f, 0.32f, 0.33f, 0.35f, 1.0f, MAT_MATTE, CELL_ASPHALT);
    for (int k = 0; k < 5; ++k) {
        m.top_rect(x0 + 1.08f + k * 0.82f, z0 + 4.10f, x0 + 1.54f + k * 0.82f, z0 + 4.24f, 0.048f, 0.94f, 0.94f, 0.94f, 1.0f, MAT_MATTE, CELL_WHITE);
    }
    for (int p = 0; p < 4; ++p) {
        float pz = z0 + 3.44f + p * 0.42f;
        m.top_rect(x0 + 0.38f, pz, x0 + 0.78f, pz + 0.22f, 0.048f, 0.94f, 0.94f, 0.94f, 1.0f, MAT_MATTE, CELL_WHITE);
        m.top_rect(x0 + 5.22f, pz, x0 + 5.62f, pz + 0.22f, 0.048f, 0.94f, 0.94f, 0.94f, 1.0f, MAT_MATTE, CELL_WHITE);
    }
    // Approach lights
    m.sbox(x0 + 0.16f, 0.03f, z0 + 3.45f, x0 + 0.28f, 0.18f, z0 + 3.57f, 0.20f, 1.0f, 0.40f, MAT_EMISSIVE);
    m.sbox(x0 + 0.16f, 0.03f, z0 + 4.78f, x0 + 0.28f, 0.18f, z0 + 4.90f, 0.20f, 1.0f, 0.40f, MAT_EMISSIVE);
    m.sbox(x0 + 5.72f, 0.03f, z0 + 3.45f, x0 + 5.84f, 0.18f, z0 + 3.57f, 1.0f, 0.25f, 0.20f, MAT_EMISSIVE);
    m.sbox(x0 + 5.72f, 0.03f, z0 + 4.78f, x0 + 5.84f, 0.18f, z0 + 4.90f, 1.0f, 0.25f, 0.20f, MAT_EMISSIVE);
    // Terminal building + control tower + hangar (AAA vaulted steel/glass terminal + concrete tower + barrel hangar!)
    for (int lk = 0; lk < 5; ++lk) {
        float lx = x0 + 0.85f + lk * 1.05f;
        m.sbox(lx - 0.04f, 0.036f, z0 + 3.16f, lx + 0.04f, 0.09f, z0 + 3.24f, 0.98f, 0.92f, 0.68f, MAT_EMISSIVE);
        m.sbox(lx - 0.04f, 0.036f, z0 + 5.10f, lx + 0.04f, 0.09f, z0 + 5.18f, 0.98f, 0.92f, 0.68f, MAT_EMISSIVE);
    }
    if (g_inst_sink) {
        emit_inst(MDL_AIRPORT_TERMINAL, x0 + 2.05f, 0.026f, z0 + 1.25f, 2.85f, 2.85f, 2.85f, 0.0f, 1.0f, 1.0f, 1.0f, 1.0f);
        emit_inst(MDL_AIRPORT_TOWER, x0 + 4.10f, 0.026f, z0 + 1.15f, 0.72f, 0.72f, 0.72f, 0.0f, 1.0f, 1.0f, 1.0f, 1.0f);
        emit_inst(MDL_AIRPORT_HANGAR, x0 + 5.12f, 0.026f, z0 + 1.25f, 1.18f, 1.18f, 1.18f, 0.0f, 1.0f, 1.0f, 1.0f, 1.0f);
        emit_inst(MDL_AIRPLANE, x0 + 2.95f, 0.030f, z0 + 2.25f, 1.35f, 1.35f, 1.35f, PI_F * 0.5f, 1.0f, 1.0f, 1.0f, 0.5f);
        return;
    }
    // Terminal building with cornice & two boarding jetways
    m.box(x0 + 0.65f, 0.03f, z0 + 0.55f, x0 + 3.15f, 0.85f, z0 + 1.65f,
          0.90f, 0.92f, 0.96f, 0.36f, 0.42f, 0.48f, CELL_WIN_COM, MAT_WINDOW, CELL_GRAVEL, MAT_MATTE, 1.0f, 1.0f);
    m.cornice(x0 + 0.65f, z0 + 0.55f, x0 + 3.15f, z0 + 1.65f, 0.82f, 0.06f, 0.08f, 0.82f, 0.86f, 0.90f);
    m.sbox(x0 + 1.25f, 0.24f, z0 + 1.65f, x0 + 1.44f, 0.42f, z0 + 2.15f, 0.78f, 0.82f, 0.86f);
    m.sbox(x0 + 2.35f, 0.24f, z0 + 1.65f, x0 + 2.54f, 0.42f, z0 + 2.15f, 0.78f, 0.82f, 0.86f);
    // Parked white regional airliner by jetway 2
    m.sbox(x0 + 2.48f, 0.10f, z0 + 2.02f, x0 + 3.22f, 0.26f, z0 + 2.18f, 0.96f, 0.96f, 0.98f);
    m.sbox(x0 + 2.76f, 0.14f, z0 + 1.72f, x0 + 2.94f, 0.18f, z0 + 2.48f, 0.84f, 0.88f, 0.94f);
    m.sbox(x0 + 3.14f, 0.26f, z0 + 2.07f, x0 + 3.24f, 0.42f, z0 + 2.13f, 0.18f, 0.46f, 0.84f);
    // Control tower + beacon + small radar mast
    m.frustum(x0 + 4.10f, z0 + 1.15f, 0.30f, 0.22f, 0.03f, 2.05f, 8, 0.88f, 0.90f, 0.92f);
    m.frustum(x0 + 4.10f, z0 + 1.15f, 0.44f, 0.52f, 2.05f, 2.50f, 8, 0.35f, 0.72f, 0.95f, MAT_WINDOW, CELL_WIN_COM);
    m.sbox(x0 + 4.02f, 2.50f, z0 + 1.07f, x0 + 4.18f, 2.75f, z0 + 1.23f, 1.0f, 0.28f, 0.22f, MAT_EMISSIVE);
    m.sbox(x0 + 3.60f, 0.03f, z0 + 0.65f, x0 + 3.66f, 0.95f, z0 + 0.71f, 0.68f, 0.72f, 0.76f);
    m.sbox(x0 + 3.44f, 0.95f, z0 + 0.64f, x0 + 3.82f, 1.10f, z0 + 0.72f, 0.92f, 0.94f, 0.96f);
    // Hangar
    m.box(x0 + 4.75f, 0.03f, z0 + 0.55f, x0 + 5.65f, 0.52f, z0 + 2.05f, 0.72f, 0.76f, 0.80f, 0.50f, 0.54f, 0.60f, CELL_METAL, MAT_MATTE, CELL_METAL, MAT_MATTE, 1, 1);
    m.gable_roof(x0 + 4.72f, z0 + 0.52f, x0 + 5.68f, z0 + 2.08f, 0.52f, 0.88f, 1, 0.46f, 0.50f, 0.56f, 0.72f, 0.76f, 0.80f, CELL_METAL);
}

static bool is_center_of_multitile(int t, int &out_kind) {
    // 3x3 developed residential (261..404)
    if (t >= 261 && t <= 404 && ((t - 261) % 9 == 4)) { out_kind = 1; return true; }
    if (t == HOSPITAL) { out_kind = 2; return true; }
    if (t == CHURCH || (t >= CHURCH1BASE && t <= CHURCH7LAST && ((t - CHURCH1BASE) % 9 == 4))) { out_kind = 3; return true; }
    // 3x3 developed commercial (432..611)
    if (t >= 432 && t <= 611 && ((t - 432) % 9 == 4)) { out_kind = 4; return true; }
    // 3x3 developed industrial (621..692)
    if (t >= 621 && t <= 692 && ((t - 621) % 9 == 4)) { out_kind = 5; return true; }
    if (t == FREEZ) { out_kind = 6; return true; }
    if (t == COMCLR) { out_kind = 7; return true; }
    if (t == INDCLR) { out_kind = 8; return true; }
    if (t == FIRESTATION) { out_kind = 9; return true; }
    if (t == POLICESTATION) { out_kind = 10; return true; }
    if (t == POWERPLANT) { out_kind = 11; return true; }
    if (t == NUCLEAR) { out_kind = 12; return true; }
    if (t == STADIUM) { out_kind = 13; return true; }
    if (t == FULLSTADIUM) { out_kind = 14; return true; }
    if (t == PORT) { out_kind = 15; return true; }
    if (t == AIRPORT) { out_kind = 16; return true; }
    return false;
}

static void emit_tile_chunk(MeshOut &m, const Micropolis &sim, int x, int y) {
    int t = raw_tile(sim, x, y);

    int mk = 0;
    if (is_center_of_multitile(t, mk)) {
        float cx = (float)x + 0.5f, cz = (float)y + 0.5f;
        switch (mk) {
        case 1:  emit_residential_3x3(m, x, y, t); break;
        case 2:  emit_hospital_3x3(m, x, y); break;
        case 3:  emit_church_3x3(m, x, y); break;
        case 4:  emit_commercial_3x3(m, x, y, t); break;
        case 5:  emit_industrial_3x3(m, x, y, t); break;
        case 6:  emit_zone_pad(m, cx, cz, 1.50f, 0.22f, 0.78f, 0.34f, 0.34f, 0.62f, 0.30f); break;
        case 7:  emit_zone_pad(m, cx, cz, 1.50f, 0.20f, 0.56f, 0.90f, 0.64f, 0.70f, 0.78f); break;
        case 8:  emit_zone_pad(m, cx, cz, 1.50f, 0.92f, 0.68f, 0.18f, 0.56f, 0.54f, 0.48f); break;
        case 9:  emit_fire_station_3x3(m, x, y); break;
        case 10: emit_police_station_3x3(m, x, y); break;
        case 11: emit_coal_plant_4x4(m, x, y); break;
        case 12: emit_nuclear_plant_4x4(m, x, y); break;
        case 13: emit_stadium_4x4(m, x, y, false); break;
        case 14: emit_stadium_4x4(m, x, y, true); break;
        case 15: emit_seaport_4x4(m, sim, x, y); break;
        case 16: emit_airport_6x6(m, x, y); break;
        }
        return;
    }

    // Outer tiles belonging to 3x3 / 4x4 / 6x6 zones: skip drawing duplicate structures;
    // their center tile already laid the continuous courtyard slab!
    // Emit only subtle fallback ground underneath in case a zone overlaps a map edge.
    if (t >= 240 && t <= LASTZONE && !(t >= HOUSE && t <= HHTHR)) return;
    if (t >= CHURCH1BASE && t <= CHURCH7LAST) return;
    if (t >= RADAR0 && t <= RADAR7) return;
    if (t >= COALSMOKE1 && t <= COALSMOKE4 + 3) return;
    if (t >= FOOTBALLGAME1 && t <= FOOTBALLGAME2 + 7) return;

    if (t == DIRT) {
        bool beveled = false;
        emit_natural_land_tile(m, sim, x, y, 1.0f, beveled);
    } else if (t >= RIVER && t <= LASTRIVEDGE) {
        emit_water_tile(m, sim, x, y, false);
    } else if (t >= FLOOD && t <= FLOOD + 3) {
        emit_water_tile(m, sim, x, y, true);
    } else if (t >= WOODS2 && t <= WOODS5) {
        // Urban Park (placed by TOOL_PARK): manicured spring-meadow lawn, stone walkway & sculpted ornamental tree!
        float cx = (float)x + 0.5f, cz = (float)y + 0.5f;
        m.top_rect((float)x, (float)y, (float)(x + 1), (float)(y + 1), 0.008f, 0.58f, 0.76f, 0.42f, 1.0f, MAT_MATTE, CELL_GRASS);
        m.top_rect((float)x + 0.38f, (float)y, (float)x + 0.62f, (float)(y + 1), 0.015f, 0.74f, 0.74f, 0.70f, 1.0f, MAT_MATTE, CELL_WHITE);
        float tone = tile_rand01(x, y, 42);
        if (g_inst_sink) {
            ModelId tid = (tile_hash(x, y, 44) & 1u) ? MDL_TREE_MAPLE : MDL_TREE_OAK;
            if (tid == MDL_TREE_MAPLE) emit_inst(tid, cx - 0.24f, 0.01f, cz + 0.20f, 0.78f, 0.85f, 0.78f, tone * 6.28f, 1.0f, 0.96f, 0.84f, 0.0f);
            else emit_inst(tid, cx + 0.24f, 0.01f, cz - 0.20f, 0.80f, 0.88f, 0.80f, tone * 6.28f, 0.96f, 1.00f, 0.94f, 0.0f);
        }
    } else if (t >= TREEBASE && t <= UNUSED_TRASH2) {
        // Lush natural forests with 45-degree smooth riverbanks & sculpted SimCity-style oaks/pines/maples!
        bool beveled = false;
        emit_natural_land_tile(m, sim, x, y, 0.94f, beveled);
        float cx = (float)x + 0.5f, cz = (float)y + 0.5f;
        float spread = beveled ? 0.10f : 0.28f;
        float ox = (tile_rand01(x, y, 10) - 0.5f) * 2.0f * spread;
        float oz = (tile_rand01(x, y, 11) - 0.5f) * 2.0f * spread;
        float tone = tile_rand01(x, y, 40);
        if (g_inst_sink) {
            uint32_t tp = tile_hash(x, y, 50) % 20u;
            if (tp < 9u) {
                float sc = 1.05f + tone * 0.40f;
                float tr = 0.90f + tone * 0.14f;
                emit_inst(MDL_TREE_OAK, cx + ox, 0.0f, cz + oz, sc, sc * (0.95f + tone * 0.12f), sc, tone * 6.28f, tr, 1.00f, 0.92f, 0.0f);
            } else if (tp < 18u) {
                float sc = 1.18f + tone * 0.50f;
                float tr = 0.90f + tone * 0.14f;
                emit_inst(MDL_TREE_PINE, cx + ox, 0.0f, cz + oz, sc * 0.92f, sc, sc * 0.92f, tone * 6.28f, tr, 0.98f, 0.94f, 0.0f);
            } else {
                float sc = 1.00f + tone * 0.35f;
                emit_inst(MDL_TREE_MAPLE, cx + ox, 0.0f, cz + oz, sc, sc, sc, tone * 6.28f, 1.0f, 0.97f, 0.88f, 0.0f);
            }
            if (t >= 32 && !beveled && ((x ^ y) & 1)) {
                ModelId sub = ((x + y) & 2) ? MDL_TREE_PINE : MDL_TREE_OAK;
                float ssc = 0.80f + tone * 0.28f;
                emit_inst(sub, cx - ox * 0.85f, 0.0f, cz - oz * 0.85f, ssc, ssc * 1.08f, ssc, (1.0f - tone) * 6.28f, 0.92f, 0.98f, 0.90f, 0.0f);
            }
        } else if (((x & 1) == 0 && (y & 1) == 0)) {
            float sc = 0.84f + tile_rand01(x, y, 30) * 0.40f;
            if ((x + y) & 2) m.pine_tree(cx + ox, cz + oz, sc, tone);
            else m.round_tree(cx + ox, cz + oz, sc * 0.90f, tone);
        }
    } else if (t >= FOUNTAIN && t <= FOUNTAIN + 3) {
        // City park plaza + refined two-tier stone fountain with paved surround
        float cx = (float)x + 0.5f, cz = (float)y + 0.5f;
        m.top_rect((float)x, (float)y, (float)(x + 1), (float)(y + 1), 0.01f, 0.58f, 0.74f, 0.42f, 1.0f, MAT_MATTE, CELL_GRASS);
        m.top_rect((float)x + 0.10f, (float)y + 0.10f, (float)x + 0.90f, (float)y + 0.90f, 0.016f, 0.66f, 0.64f, 0.60f, 1.0f, MAT_MATTE, CELL_WHITE);
        m.frustum(cx, cz, 0.36f, 0.34f, 0.016f, 0.14f, 8, 0.62f, 0.60f, 0.56f, MAT_MATTE, CELL_WHITE, false);
        m.frustum(cx, cz, 0.29f, 0.29f, 0.11f, 0.145f, 8, 0.14f, 0.48f, 0.68f, MAT_WATER, CELL_WATER, true);
        m.frustum(cx, cz, 0.07f, 0.05f, 0.14f, 0.28f, 6, 0.68f, 0.66f, 0.62f, MAT_MATTE, CELL_WHITE, true);
        m.pyramid(cx, cz, 0.045f, 0.045f, 0.28f, 0.38f, 0.42f, 0.74f, 0.90f, MAT_WATER, CELL_WATER);
    } else if (t >= RUBBLE && t <= LASTRUBBLE) {
        // Realistic scorched concrete & collapsed ruins pack (from earthquakes, fires, tornadoes & Godzilla!)
        m.top_rect((float)x, (float)y, (float)(x + 1), (float)(y + 1), 0.008f, 0.34f, 0.32f, 0.30f, 1.0f, MAT_MATTE, CELL_GRAVEL);
        if (g_inst_sink) {
            float yaw = (float)(tile_hash(x, y, 81) & 3u) * (PI_F * 0.5f);
            float sc = 0.84f + tile_rand01(x, y, 82) * 0.22f;
            emit_inst(MDL_RUINS_PACK, (float)x + 0.5f, 0.008f, (float)y + 0.5f, sc, sc, sc, yaw, 0.86f, 0.84f, 0.82f, 1.0f);
        } else {
            m.sbox((float)x + 0.16f, 0.008f, (float)y + 0.20f, (float)x + 0.58f, 0.24f, (float)y + 0.60f, 0.44f, 0.42f, 0.40f, MAT_MATTE, CELL_GRAVEL);
            m.sbox((float)x + 0.48f, 0.008f, (float)y + 0.44f, (float)x + 0.84f, 0.16f, (float)y + 0.80f, 0.36f, 0.34f, 0.32f, MAT_MATTE, CELL_GRAVEL);
        }
    } else if (t >= RADTILE && t <= RADTILE + 3) {
        // Realistic nuclear fallout ground: ash-grey crater, dark vitrified slag, hazard marker & subtle Cherenkov fissure glow!
        float cx = (float)x + 0.5f, cz = (float)y + 0.5f;
        m.top_rect((float)x, (float)y, (float)(x + 1), (float)(y + 1), 0.008f, 0.24f, 0.24f, 0.22f, 1.0f, MAT_MATTE, CELL_GRAVEL);
        m.top_rect(cx - 0.30f, cz - 0.30f, cx + 0.30f, cz + 0.30f, 0.015f, 0.12f, 0.14f, 0.14f, 1.0f, MAT_MATTE, CELL_GRAVEL);
        // Subtle recessed Cherenkov cyan-green fissure glow
        m.top_rect(cx - 0.20f, cz - 0.03f, cx + 0.20f, cz + 0.03f, 0.020f, 0.28f, 0.88f, 0.56f, 1.0f, MAT_EMISSIVE, CELL_PUFF);
        m.top_rect(cx - 0.03f, cz - 0.20f, cx + 0.03f, cz + 0.20f, 0.021f, 0.28f, 0.88f, 0.56f, 1.0f, MAT_EMISSIVE, CELL_PUFF);
        // Radiation warning post
        m.sbox(cx + 0.30f, 0.008f, cz + 0.30f, cx + 0.34f, 0.24f, cz + 0.34f, 0.24f, 0.24f, 0.26f);
        m.sbox(cx + 0.26f, 0.24f, cz + 0.29f, cx + 0.38f, 0.36f, cz + 0.35f, 0.96f, 0.80f, 0.14f);
    } else if ((t >= FIRE && t <= FIRE + 7) || (t >= TINYEXP && t <= TINYEXPLAST)) {
        // Realistic charred ruins + glowing ember bed (volumetric animated flames & smoke rendered dynamically!)
        float cx = (float)x + 0.5f, cz = (float)y + 0.5f;
        m.top_rect((float)x, (float)y, (float)(x + 1), (float)(y + 1), 0.008f, 0.18f, 0.14f, 0.12f, 1.0f, MAT_MATTE, CELL_GRAVEL);
        m.top_rect(cx - 0.30f, cz - 0.30f, cx + 0.30f, cz + 0.30f, 0.018f, 0.98f, 0.36f, 0.08f, 1.0f, MAT_EMISSIVE, CELL_PUFF);
        if (g_inst_sink) {
            float yaw = (float)(tile_hash(x, y, 87) & 3u) * (PI_F * 0.5f);
            emit_inst(MDL_RUINS_PACK, cx, 0.01f, cz, 0.88f, 0.84f, 0.88f, yaw, 0.36f, 0.30f, 0.28f, 1.0f);
        }
    } else if (t >= HOUSE && t <= HHTHR) {
        emit_house(m, x, y, t);
    } else if (is_wire_only(t)) {
        emit_power_pylon(m, sim, x, y, t);
    } else if (t == HRAILROAD || t == VRAILROAD) {
        emit_rail(m, sim, x, y, t);
    } else if (is_road_tile(t)) {
        emit_road(m, sim, x, y, t);
    } else if (is_rail_tile(t)) {
        emit_rail(m, sim, x, y, t);
    } else {
        emit_ground_grass(m, sim, x, y, 0.92f);
    }
}

} // namespace

void build_chunk_mesh(const Micropolis &sim, int cx, int cy, std::vector<WorldVertex> &out) {
    g_inst_sink = nullptr;
    out.clear();
    out.reserve(3072);
    MeshOut m{ out };
    int x0 = cx * CHUNK_W, y0 = cy * CHUNK_H;
    int x1 = x0 + CHUNK_W, y1 = y0 + CHUNK_H;
    for (int x = x0; x < x1; ++x) {
        for (int y = y0; y < y1; ++y) {
            emit_tile_chunk(m, sim, x, y);
        }
    }
}

void build_chunk_scene(const Micropolis &sim, int cx, int cy, std::vector<WorldVertex> &out, std::vector<ChunkInstance> &out_inst) {
    out.clear();
    out_inst.clear();
    out.reserve(1024);
    out_inst.reserve(128);
    g_inst_sink = &out_inst;
    MeshOut m{ out };
    int x0 = cx * CHUNK_W, y0 = cy * CHUNK_H;
    int x1 = x0 + CHUNK_W, y1 = y0 + CHUNK_H;
    for (int x = x0; x < x1; ++x) {
        for (int y = y0; y < y1; ++y) {
            emit_tile_chunk(m, sim, x, y);
        }
    }
    g_inst_sink = nullptr;
}

bool get_overlay_color(const Micropolis &sim, OverlayMode ovl, int x, int y, float *r, float *g, float *b, float *a) {
    if (ovl == OVL_NONE) return false;
    int t = raw_tile(sim, x, y);
    int fl = raw_flags(sim, x, y);

    auto ramp_good_bad = [&](float v) {
        v = std::max(0.0f, std::min(1.0f, v));
        *r = std::min(1.0f, v * 2.0f);
        *g = std::min(1.0f, (1.0f - v) * 2.0f);
        *b = 0.10f;
        *a = 0.18f + v * 0.48f;
    };

    switch (ovl) {
    case OVL_POWER:
        if (fl & PWRBIT) { *r = 1.0f; *g = 0.88f; *b = 0.18f; *a = 0.52f; return true; }
        if (fl & ZONEBIT) { *r = 1.0f; *g = 0.16f; *b = 0.16f; *a = 0.65f; return true; }
        if (is_wire_only(t)) { *r = 0.70f; *g = 0.70f; *b = 0.76f; *a = 0.40f; return true; }
        return false;
    case OVL_POP: {
        int v = sim.populationDensityMap.worldGet(x, y);
        if (v <= 0) return false;
        float k = std::min(1.0f, (float)v / 220.0f);
        *r = 0.25f + 0.75f * k; *g = 0.88f - 0.55f * k; *b = 0.95f - 0.85f * k; *a = 0.28f + 0.44f * k;
        return true;
    }
    case OVL_VALUE: {
        int v = sim.landValueMap.worldGet(x, y);
        if (v <= 0) return false;
        float k = std::min(1.0f, (float)v / 220.0f);
        *r = 0.18f + 0.10f * k; *g = 0.45f + 0.52f * k; *b = 0.90f - 0.60f * k; *a = 0.26f + 0.42f * k;
        return true;
    }
    case OVL_CRIME: {
        int v = sim.crimeRateMap.worldGet(x, y);
        if (v <= 10) return false;
        ramp_good_bad((float)v / 200.0f);
        return true;
    }
    case OVL_POLLUTION: {
        int v = sim.pollutionDensityMap.worldGet(x, y);
        if (v <= 10) return false;
        float k = std::min(1.0f, (float)v / 200.0f);
        *r = 0.72f + 0.28f * k; *g = 0.45f * (1.0f - k); *b = 0.85f * (1.0f - k * 0.5f); *a = 0.26f + 0.48f * k;
        return true;
    }
    case OVL_TRAFFIC: {
        int v = sim.trafficDensityMap.worldGet(x, y);
        if (v <= 10) return false;
        ramp_good_bad((float)v / 220.0f);
        return true;
    }
    case OVL_FIRE: {
        int v = sim.fireStationEffectMap.worldGet(x, y);
        if (v <= 0) return false;
        float k = std::min(1.0f, (float)v / 1000.0f);
        *r = 1.0f; *g = 0.35f + 0.35f * (1.0f - k); *b = 0.15f; *a = 0.22f + 0.42f * k;
        return true;
    }
    case OVL_POLICE: {
        int v = sim.policeStationEffectMap.worldGet(x, y);
        if (v <= 0) return false;
        float k = std::min(1.0f, (float)v / 1000.0f);
        *r = 0.18f; *g = 0.52f + 0.38f * k; *b = 1.0f; *a = 0.22f + 0.42f * k;
        return true;
    }
    case OVL_GROWTH: {
        int v = sim.rateOfGrowthMap.worldGet(x, y);
        if (abs(v) < 8) return false;
        if (v > 0) { *r = 0.15f; *g = 0.92f; *b = 0.45f; *a = 0.25f + std::min(0.42f, (float)v / 200.0f); }
        else       { *r = 0.96f; *g = 0.22f; *b = 0.22f; *a = 0.25f + std::min(0.42f, (float)(-v) / 200.0f); }
        return true;
    }
    default: return false;
    }
}

void build_dynamic_meshes(const Micropolis &sim, const DynamicSceneParams &params,
                          std::vector<WorldVertex> &out_opaque, std::vector<WorldVertex> &out_translucent,
                          bool skip_solid_vehicles) {
    out_opaque.clear();
    out_translucent.clear();
    out_opaque.reserve(512);
    out_translucent.reserve(2048);
    MeshOut mo{ out_opaque };
    MeshOut mt{ out_translucent };

    // Camera-window bounds for fast per-frame CPU scans (never scan all 12,000 tiles every frame!)
    const int win_x0 = std::max(0, (int)params.cam_x - 36);
    const int win_x1 = std::min(WORLD_W - 1, (int)params.cam_x + 36);
    const int win_y0 = std::max(0, (int)params.cam_z - 30);
    const int win_y1 = std::min(WORLD_H - 1, (int)params.cam_z + 30);

    // 1. World-space heatmap overlay (raised to y=0.18 above 0.14 bridges + rendered with hardware depth_bias)
    if (params.overlay != OVL_NONE) {
        for (int x = win_x0; x <= win_x1; ++x) {
            for (int y = win_y0; y <= win_y1; ++y) {
                float r, g, b, a;
                if (get_overlay_color(sim, params.overlay, x, y, &r, &g, &b, &a)) {
                    mt.top_rect((float)x + 0.04f, (float)y + 0.04f, (float)x + 0.96f, (float)y + 0.96f,
                                0.18f, r, g, b, a, MAT_UNLIT, CELL_WHITE);
                }
            }
        }
    }

    // 2. Pulsing unpowered lightning badges + realistic animated flames/smoke on FIRE/TINYEXP + radar/stadium glow!
    float pulse = 0.5f + 0.5f * sinf(params.time_sec * 5.2f);
    for (int x = win_x0; x <= win_x1; ++x) {
        for (int y = win_y0; y <= win_y1; ++y) {
            int fl = raw_flags(sim, x, y);
            int t = fl & LOMASK;
            float cx = (float)x + 0.5f, cz = (float)y + 0.5f;
            if ((fl & ZONEBIT) && !(fl & PWRBIT)) {
                if (t == FREEZ || t == COMCLR || t == INDCLR || t >= 261) {
                    float by = 1.65f + 0.22f * pulse;
                    mt.billboard(cx, by, cz, 0.62f, params.cam_x, params.cam_y, params.cam_z,
                                 1.0f, 0.28f + 0.55f * pulse, 0.10f, 0.85f, MAT_UNLIT, CELL_PUFF);
                }
            }
            if ((t >= FIRE && t <= FIRE + 7) || (t >= TINYEXP && t <= TINYEXPLAST)) {
                float flk = 0.5f + 0.5f * sinf(params.time_sec * 13.0f + (float)(x * 7 + y * 13));
                float flk2 = 0.5f + 0.5f * cosf(params.time_sec * 17.0f + (float)(x * 11 + y * 5));
                // Layered volumetric fire: deep crimson-orange base -> bright amber flame -> white-gold core -> rising dark smoke!
                mt.billboard(cx + (flk - 0.5f) * 0.14f, 0.42f + flk * 0.18f, cz + (flk2 - 0.5f) * 0.14f,
                             0.95f + flk * 0.28f, params.cam_x, params.cam_y, params.cam_z,
                             1.0f, 0.34f + 0.22f * flk, 0.06f, 0.88f, MAT_UNLIT, CELL_PUFF);
                mt.billboard(cx + (flk2 - 0.5f) * 0.10f, 0.68f + flk2 * 0.22f, cz,
                             0.62f + flk2 * 0.18f, params.cam_x, params.cam_y, params.cam_z,
                             1.0f, 0.86f, 0.28f, 0.82f, MAT_UNLIT, CELL_PUFF);
                mt.billboard(cx + 0.20f, 1.35f + flk * 0.35f, cz - 0.08f,
                             1.25f + flk * 0.35f, params.cam_x, params.cam_y, params.cam_z,
                             0.16f, 0.15f, 0.15f, 0.64f, MAT_UNLIT, CELL_PUFF);
                mt.billboard(cx + 0.48f, 2.05f + flk2 * 0.40f, cz - 0.16f,
                             1.55f + flk2 * 0.45f, params.cam_x, params.cam_y, params.cam_z,
                             0.20f, 0.20f, 0.22f, 0.48f, MAT_UNLIT, CELL_PUFF);
            } else if (t == RADAR || (t >= RADAR0 && t <= RADAR7)) {
                // Rotating airport radar dish
                float ra = params.time_sec * 2.4f;
                float dx = cosf(ra) * 0.32f, dz = sinf(ra) * 0.32f;
                mo.wire_span(cx - dx, 0.92f, cz - dz, cx + dx, 0.92f, cz + dz, 0.0f, 0.07f);
            } else if (t == FULLSTADIUM) {
                // Stadium floodlight halo beams during active game!
                mt.billboard(cx - 1.6f, 1.85f, cz - 1.3f, 1.15f, params.cam_x, params.cam_y, params.cam_z, 1.0f, 0.96f, 0.80f, 0.36f, MAT_UNLIT, CELL_PUFF);
                mt.billboard(cx + 1.6f, 1.85f, cz - 1.3f, 1.15f, params.cam_x, params.cam_y, params.cam_z, 1.0f, 0.96f, 0.80f, 0.36f, MAT_UNLIT, CELL_PUFF);
                mt.billboard(cx - 1.6f, 1.85f, cz + 1.3f, 1.15f, params.cam_x, params.cam_y, params.cam_z, 1.0f, 0.96f, 0.80f, 0.36f, MAT_UNLIT, CELL_PUFF);
                mt.billboard(cx + 1.6f, 1.85f, cz + 1.3f, 1.15f, params.cam_x, params.cam_y, params.cam_z, 1.0f, 0.96f, 0.80f, 0.36f, MAT_UNLIT, CELL_PUFF);
            }
        }
    }

    // 3. Animated 3D sprites: multi-part realistic vehicles in out_opaque, glows/wakes in out_translucent
    for (const SimSprite *sp = sim.spriteList; sp != nullptr; sp = sp->next) {
        float sx = (float)(sp->x + sp->xHot) / 16.0f;
        float sz = (float)(sp->y + sp->yHot) / 16.0f;
        float ang = (float)(sp->dir - 1) * (PI_F * 0.25f);
        switch (sp->type) {
        case SPRITE_TRAIN: {
            if (!skip_solid_vehicles) {
                mo.sbox(sx - 0.34f, 0.08f, sz - 0.15f, sx + 0.34f, 0.34f, sz + 0.15f, 0.72f, 0.20f, 0.18f, MAT_MATTE, CELL_METAL);
                mo.sbox(sx - 0.28f, 0.34f, sz - 0.13f, sx + 0.28f, 0.44f, sz + 0.13f, 0.84f, 0.82f, 0.78f);
                mo.sbox(sx - 0.22f, 0.22f, sz - 0.16f, sx + 0.22f, 0.30f, sz + 0.16f, 0.20f, 0.28f, 0.36f, MAT_WINDOW, CELL_WIN_COM);
            }
            if (params.night_factor > 0.2f) {
                mt.billboard(sx + cosf(ang) * 0.40f, 0.26f, sz + sinf(ang) * 0.40f, 0.32f,
                             params.cam_x, params.cam_y, params.cam_z, 1.0f, 0.92f, 0.68f, params.night_factor * 0.75f, MAT_UNLIT, CELL_PUFF);
            }
            break;
        }
        case SPRITE_SHIP: {
            if (!skip_solid_vehicles) {
                mo.sbox(sx - 0.62f, WATER_Y + 0.01f, sz - 0.22f, sx + 0.62f, WATER_Y + 0.18f, sz + 0.22f, 0.18f, 0.22f, 0.26f, MAT_MATTE, CELL_METAL);
                mo.sbox(sx - 0.56f, WATER_Y + 0.18f, sz - 0.19f, sx + 0.56f, WATER_Y + 0.24f, sz + 0.19f, 0.60f, 0.22f, 0.18f);
                mo.sbox(sx - 0.46f, WATER_Y + 0.24f, sz - 0.15f, sx + 0.10f, WATER_Y + 0.38f, sz + 0.15f, 0.22f, 0.46f, 0.64f, MAT_MATTE, CELL_METAL);
                mo.sbox(sx - 0.42f, WATER_Y + 0.38f, sz - 0.12f, sx - 0.08f, WATER_Y + 0.48f, sz + 0.12f, 0.72f, 0.30f, 0.24f, MAT_MATTE, CELL_METAL);
                mo.sbox(sx + 0.20f, WATER_Y + 0.24f, sz - 0.15f, sx + 0.46f, WATER_Y + 0.62f, sz + 0.15f, 0.90f, 0.91f, 0.92f);
            }
            mt.billboard(sx - cosf(ang) * 0.78f, WATER_Y + 0.03f, sz - sinf(ang) * 0.78f, 0.75f,
                         sx, 10.0f, sz, 0.85f, 0.90f, 0.95f, 0.36f, MAT_UNLIT, CELL_PUFF);
            break;
        }
        case SPRITE_HELICOPTER: {
            float hy = 2.85f + 0.16f * sinf(params.time_sec * 3.0f);
            if (!skip_solid_vehicles) {
                mo.sbox(sx - 0.26f, hy, sz - 0.13f, sx + 0.24f, hy + 0.22f, sz + 0.13f, 0.24f, 0.34f, 0.44f, MAT_MATTE, CELL_METAL);
                mo.sbox(sx + 0.18f, hy + 0.06f, sz - 0.11f, sx + 0.30f, hy + 0.18f, sz + 0.11f, 0.18f, 0.28f, 0.40f, MAT_WINDOW, CELL_WIN_COM);
                mo.sbox(sx - 0.60f, hy + 0.08f, sz - 0.035f, sx - 0.26f, hy + 0.14f, sz + 0.035f, 0.22f, 0.30f, 0.38f);
                mo.sbox(sx - 0.64f, hy + 0.06f, sz - 0.025f, sx - 0.56f, hy + 0.26f, sz + 0.025f, 0.78f, 0.22f, 0.18f);
                float rw = 0.68f * cosf(params.time_sec * 20.0f);
                float rd = 0.68f * sinf(params.time_sec * 20.0f);
                mo.wire_span(sx - rw, hy + 0.28f, sz - rd, sx + rw, hy + 0.28f, sz + rd, 0.0f, 0.04f);
                mo.wire_span(sx + rd, hy + 0.28f, sz - rw, sx - rd, hy + 0.28f, sz + rw, 0.0f, 0.04f);
            }
            break;
        }
        case SPRITE_AIRPLANE: {
            float py = 4.20f;
            float dx = cosf(ang), dz = sinf(ang);
            if (!skip_solid_vehicles) {
                mo.sbox(sx - 0.48f, py, sz - 0.12f, sx + 0.48f, py + 0.20f, sz + 0.12f, 0.90f, 0.91f, 0.93f, MAT_MATTE, CELL_METAL);
                mo.sbox(sx - 0.14f, py + 0.05f, sz - 0.78f, sx + 0.16f, py + 0.11f, sz + 0.78f, 0.80f, 0.83f, 0.87f, MAT_MATTE, CELL_METAL);
                mo.sbox(sx - 0.46f, py + 0.20f, sz - 0.03f, sx - 0.26f, py + 0.44f, sz + 0.03f, 0.16f, 0.34f, 0.64f);
                mo.sbox(sx - 0.02f, py - 0.04f, sz - 0.34f, sx + 0.16f, py + 0.05f, sz - 0.24f, 0.32f, 0.34f, 0.38f);
                mo.sbox(sx - 0.02f, py - 0.04f, sz + 0.24f, sx + 0.16f, py + 0.05f, sz + 0.34f, 0.32f, 0.34f, 0.38f);
            }
            mt.billboard(sx + dx * 0.45f, py + 0.10f, sz + dz * 0.45f, 0.32f, params.cam_x, params.cam_y, params.cam_z,
                         1.0f, 0.92f, 0.70f, 0.85f, MAT_UNLIT, CELL_PUFF);
            mt.billboard(sx, 0.05f, sz, 1.05f, sx, 10.0f, sz, 0.0f, 0.0f, 0.0f, 0.24f, MAT_UNLIT, CELL_PUFF);
            break;
        }
        case SPRITE_MONSTER: {
            // Compute Godzilla facing direction from engine doMonsterSprite frame (d = (frame-1)/3)
            int md = (sp->frame > 0) ? ((sp->frame - 1) / 3) : 0;
            static const float GX[5] = { 1.0f, 1.0f, -1.0f, -1.0f, 0.0f };
            static const float GZ[5] = { -1.0f, 1.0f, 1.0f, -1.0f, 1.0f };
            float fdx = GX[(md >= 0 && md < 5) ? md : 0];
            float fdz = GZ[(md >= 0 && md < 5) ? md : 0];
            float fl = sqrtf(fdx * fdx + fdz * fdz);
            fdx /= fl; fdz /= fl;

            // Legacy box fallback ONLY when skip_solid_vehicles == false (sim_test); real animated 3D Godzilla runs on Xbox 360!
            if (!skip_solid_vehicles) {
                float bob = fabsf(sinf(params.time_sec * 5.0f)) * 0.18f;
                mo.sbox(sx - 0.55f, 0.0f + bob, sz - 0.42f, sx + 0.55f, 2.85f + bob, sz + 0.42f, 0.18f, 0.22f, 0.26f);
                mo.sbox(sx - 0.38f, 2.85f + bob, sz - 0.32f, sx + 0.38f, 3.65f + bob, sz + 0.32f, 0.18f, 0.22f, 0.26f);
                mo.sbox(sx - 0.16f, 1.6f + bob, sz - 0.58f, sx + 0.16f, 3.35f + bob, sz - 0.42f, 0.12f, 0.65f, 1.0f, MAT_EMISSIVE);
            }

            // Volumetric Cherenkov Electric Blue Atomic Breath beam! (fires 1.7s every 5.5s, or when roaring d==4)
            float cyc = fmodf(params.time_sec, 5.5f);
            bool charging = (cyc >= 2.4f && cyc < 3.8f) || (md == 4);
            bool firing = (cyc >= 3.8f && cyc < 5.5f) || (md == 4 && cyc > 1.2f);
            float mx = sx + fdx * 1.15f, my = 3.92f, mz = sz + fdz * 1.15f;
            if (charging && !firing) {
                float ch = clampf((cyc - 2.4f) / 1.4f, 0.25f, 1.0f);
                mt.billboard(mx, my, mz, 0.65f + ch * 0.85f, params.cam_x, params.cam_y, params.cam_z,
                             0.20f, 0.78f, 1.0f, 0.72f * ch, MAT_UNLIT, CELL_PUFF);
            }
            if (firing) {
                float gx_end = sx + fdx * 6.8f, gz_end = sz + fdz * 6.8f;
                for (int s = 0; s <= 12; ++s) {
                    float u = (float)s / 12.0f;
                    float bx = mx + (gx_end - mx) * u;
                    float by = my + (0.28f - my) * u;
                    float bz = mz + (gz_end - mz) * u;
                    float pulse_b = 0.88f + 0.24f * sinf(params.time_sec * 34.0f - u * 12.0f);
                    // Outer Cherenkov plasma sheath
                    mt.billboard(bx, by, bz, (0.78f + u * 0.45f) * pulse_b, params.cam_x, params.cam_y, params.cam_z,
                                 0.10f, 0.60f, 1.0f, 0.78f, MAT_UNLIT, CELL_PUFF);
                    // Blinding white-cyan inner beam core
                    mt.billboard(bx, by, bz, (0.34f + u * 0.14f) * pulse_b, params.cam_x, params.cam_y, params.cam_z,
                                 0.86f, 0.96f, 1.0f, 0.92f, MAT_UNLIT, CELL_PUFF);
                }
                // Fiery plasma ground impact blast!
                float imp = 0.85f + 0.30f * sinf(params.time_sec * 28.0f);
                mt.billboard(gx_end, 0.55f, gz_end, 2.85f * imp, params.cam_x, params.cam_y, params.cam_z,
                             0.16f, 0.70f, 1.0f, 0.86f, MAT_UNLIT, CELL_PUFF);
                mt.billboard(gx_end, 0.85f, gz_end, 1.95f * imp, params.cam_x, params.cam_y, params.cam_z,
                             1.0f, 0.62f, 0.18f, 0.85f, MAT_UNLIT, CELL_PUFF);
                mt.billboard(gx_end, 1.75f, gz_end, 2.40f * imp, params.cam_x, params.cam_y, params.cam_z,
                             0.20f, 0.20f, 0.24f, 0.62f, MAT_UNLIT, CELL_PUFF);
            }
            break;
        }
        case SPRITE_TORNADO: {
            // Brooding supercell wall-cloud anvil + dark-slate sinuous vortex + swirling earthy debris skirt!
            for (int ring = 0; ring < 24; ++ring) {
                float u = (float)ring / 23.0f;
                float ry = 0.16f + u * 7.80f;
                float bend_x = sinf(params.time_sec * 3.8f + u * 5.2f) * (0.16f + u * 0.78f);
                float bend_z = cosf(params.time_sec * 3.2f + u * 4.6f) * (0.16f + u * 0.68f);
                float rsz = (ring < 4) ? (2.65f - ring * 0.36f) : (u > 0.75f ? (2.40f + (u - 0.75f) * 14.5f) : (0.64f + u * u * 3.20f));
                float shade = (ring < 4) ? 0.38f : (u > 0.75f ? 0.18f : (0.20f + 0.18f * (1.0f - u)));
                float r_c = (ring < 4) ? (shade + 0.10f) : shade;
                float g_c = (ring < 4) ? (shade + 0.04f) : (shade + 0.02f);
                float b_c = (ring < 4) ? (shade - 0.06f) : (shade + 0.06f);
                float alpha = (ring < 4) ? 0.70f : (u > 0.75f ? 0.80f : 0.68f);
                mt.billboard(sx + bend_x, ry, sz + bend_z, rsz, params.cam_x, params.cam_y, params.cam_z,
                             r_c, g_c, b_c, alpha, MAT_UNLIT, CELL_PUFF);
            }
            // Internal lightning flash pulsing inside upper storm funnel!
            if (sinf(params.time_sec * 11.7f) > 0.90f) {
                mt.billboard(sx, 5.2f, sz, 3.4f, params.cam_x, params.cam_y, params.cam_z,
                             0.78f, 0.90f, 1.0f, 0.82f, MAT_UNLIT, CELL_PUFF);
            }
            // Orbiting 3D debris chunks spiraling upward!
            for (int d = 0; d < 10; ++d) {
                float u = fmodf(params.time_sec * 0.45f + (float)d * 0.1f, 1.0f);
                float ang_d = params.time_sec * (7.5f + d * 0.3f) + d * 1.25f;
                float rad_d = 0.65f + u * 1.85f;
                float dx = sx + cosf(ang_d) * rad_d;
                float dz = sz + sinf(ang_d) * rad_d;
                float dy = 0.35f + u * 5.2f;
                mo.sbox(dx - 0.12f, dy - 0.04f, dz - 0.08f, dx + 0.12f, dy + 0.04f, dz + 0.08f, 0.32f, 0.28f, 0.24f);
            }
            break;
        }
        case SPRITE_EXPLOSION: {
            // Multi-stage volumetric fireball + expanding shockwave dust ring + dark mushroom smoke plume!
            float stg = clampf((float)sp->frame / 6.0f, 0.15f, 1.0f);
            float rad = 1.15f + stg * 2.45f;
            // Expanding ground shockwave dust ring
            float sr = 0.95f + stg * 3.40f;
            mt.billboard(sx, 0.25f, sz, sr * 2.0f, sx, 12.0f, sz, 0.72f, 0.66f, 0.56f, 0.58f * (1.0f - stg * 0.65f), MAT_UNLIT, CELL_PUFF);
            // Blinding white-gold initial flash (frames 1..3)
            if (sp->frame <= 3) {
                mt.billboard(sx, 1.15f, sz, rad * 1.15f, params.cam_x, params.cam_y, params.cam_z,
                             1.0f, 0.96f, 0.62f, 0.95f, MAT_UNLIT, CELL_PUFF);
            }
            // Roiling orange-crimson fireball
            mt.billboard(sx, 0.95f + stg * 1.15f, sz, rad * 1.35f, params.cam_x, params.cam_y, params.cam_z,
                         1.0f, 0.42f - stg * 0.16f, 0.08f, 0.90f * (1.0f - stg * 0.25f), MAT_UNLIT, CELL_PUFF);
            // Dark billowing mushroom smoke cap rising skyward!
            mt.billboard(sx + 0.25f, 1.85f + stg * 2.65f, sz - 0.15f, rad * 1.75f, params.cam_x, params.cam_y, params.cam_z,
                         0.16f, 0.15f, 0.16f, 0.72f, MAT_UNLIT, CELL_PUFF);
            mt.billboard(sx - 0.20f, 2.55f + stg * 2.95f, sz + 0.12f, rad * 1.50f, params.cam_x, params.cam_y, params.cam_z,
                         0.22f, 0.20f, 0.22f, 0.56f, MAT_UNLIT, CELL_PUFF);
            break;
        }
        default: break;
        }
    }

    // 3b. LIVING CITY TRAFFIC (skip entirely when instanced 3D vehicles handle it in daytime!)
    if (!skip_solid_vehicles || params.night_factor > 0.18f) {
        static const float CAR_COLORS[7][3] = {
            { 0.78f, 0.80f, 0.82f }, // silver
            { 0.20f, 0.22f, 0.25f }, // charcoal
            { 0.90f, 0.90f, 0.88f }, // white
            { 0.18f, 0.26f, 0.40f }, // navy
            { 0.56f, 0.18f, 0.18f }, // burgundy
            { 0.68f, 0.64f, 0.56f }, // warm beige
            { 0.88f, 0.70f, 0.18f }, // cab yellow
        };
        const int rad = 18;
        const int cx0 = std::max(1, (int)params.cursor.tile_x - rad);
        const int cx1 = std::min(WORLD_W - 2, (int)params.cursor.tile_x + rad);
        const int cy0 = std::max(1, (int)params.cursor.tile_y - rad);
        const int cy1 = std::min(WORLD_H - 2, (int)params.cursor.tile_y + rad);
        int spawned = 0;
        for (int tx = cx0; tx <= cx1 && spawned < 90; ++tx) {
            for (int ty = cy0; ty <= cy1 && spawned < 90; ++ty) {
                int t = raw_tile(sim, tx, ty);
                if (!is_road_tile(t)) continue;
                uint32_t h = tile_hash(tx, ty, 313);
                if ((h & 3u) != 0u) continue;
                bool ew = is_road_tile(raw_tile(sim, tx - 1, ty)) || is_road_tile(raw_tile(sim, tx + 1, ty));
                bool ns = is_road_tile(raw_tile(sim, tx, ty - 1)) || is_road_tile(raw_tile(sim, tx, ty + 1));
                if (!ew && !ns) continue;
                float dir_sign = ((h & 4u) != 0u) ? 1.0f : -1.0f;
                float spd = 0.65f + (float)((h >> 3) & 7u) * 0.11f;
                float ph = fmodf(params.time_sec * spd + (float)(h & 255u) * 0.031f, 1.0f);
                if (dir_sign < 0.0f) ph = 1.0f - ph;
                float y_road = is_road_bridge_tile(t) ? 0.228f : 0.035f;
                if (is_drawbridge_open_tile(t)) continue;
                const float *cc = CAR_COLORS[(h >> 7) % 7u];
                bool is_bus = ((h & 31u) == 12u);
                float len = is_bus ? 0.24f : 0.14f;
                float wid = is_bus ? 0.085f : 0.068f;
                float ht  = is_bus ? 0.095f : 0.056f;
                float vx = (float)tx + 0.5f, vz = (float)ty + 0.5f;
                if (ew && (!ns || ((h & 8u) != 0u))) {
                    vx = (float)tx + ph;
                    vz = (float)ty + 0.5f + dir_sign * 0.16f;
                    if (!skip_solid_vehicles) {
                        mo.sbox(vx - len * 0.5f, y_road, vz - wid * 0.5f, vx + len * 0.5f, y_road + ht, vz + wid * 0.5f,
                                cc[0], cc[1], cc[2], MAT_MATTE, CELL_METAL);
                    }
                    if (params.night_factor > 0.18f) {
                        float hx = vx + dir_sign * (len * 0.52f);
                        float rx = vx - dir_sign * (len * 0.52f);
                        mt.sbox(hx - 0.02f, y_road + 0.01f, vz - wid * 0.38f, hx + 0.02f, y_road + 0.035f, vz + wid * 0.38f,
                                1.0f, 0.94f, 0.72f, MAT_EMISSIVE, CELL_WHITE, params.night_factor);
                        mt.sbox(rx - 0.015f, y_road + 0.01f, vz - wid * 0.38f, rx + 0.015f, y_road + 0.032f, vz + wid * 0.38f,
                                1.0f, 0.16f, 0.12f, MAT_EMISSIVE, CELL_WHITE, params.night_factor);
                    }
                } else {
                    vx = (float)tx + 0.5f - dir_sign * 0.16f;
                    vz = (float)ty + ph;
                    if (!skip_solid_vehicles) {
                        mo.sbox(vx - wid * 0.5f, y_road, vz - len * 0.5f, vx + wid * 0.5f, y_road + ht, vz + len * 0.5f,
                                cc[0], cc[1], cc[2], MAT_MATTE, CELL_METAL);
                    }
                    if (params.night_factor > 0.18f) {
                        float hz = vz + dir_sign * (len * 0.52f);
                        float rz = vz - dir_sign * (len * 0.52f);
                        mt.sbox(vx - wid * 0.38f, y_road + 0.01f, hz - 0.02f, vx + wid * 0.38f, y_road + 0.035f, hz + 0.02f,
                                1.0f, 0.94f, 0.72f, MAT_EMISSIVE, CELL_WHITE, params.night_factor);
                        mt.sbox(vx - wid * 0.38f, y_road + 0.01f, rz - 0.015f, vx + wid * 0.38f, y_road + 0.032f, rz + 0.015f,
                                1.0f, 0.16f, 0.12f, MAT_EMISSIVE, CELL_WHITE, params.night_factor);
                    }
                }
                spawned++;
            }
        }
    }

    // 4. Smoke / steam / fire / dust particles
    if (params.particles) {
        for (const Particle &p : *params.particles) {
            float k = 1.0f - (p.age / p.life);
            if (k <= 0.0f) continue;
            float sz = p.size * (0.75f + 0.95f * (1.0f - k));
            mt.billboard(p.x, p.y, p.z, sz, params.cam_x, params.cam_y, params.cam_z,
                         p.r, p.g, p.b, p.a * k, MAT_UNLIT, CELL_PUFF);
        }
    }

    // 5. Crisp glowing 3D Tool Cursor Footprint (cy=0.19 clears 0.14 bridges; trimmed corners prevent double-overlap!)
    if (params.cursor.visible) {
        const int sz = params.cursor.size;
        int off = (sz > 1) ? -1 : 0;
        float x0 = (float)(params.cursor.tile_x + off);
        float z0 = (float)(params.cursor.tile_y + off);
        float x1 = x0 + (float)sz;
        float z1 = z0 + (float)sz;
        float cp = 0.72f + 0.28f * sinf(params.cursor.pulse * 6.0f);
        float cr = params.cursor.valid ? 0.22f : 1.0f;
        float cg = params.cursor.valid ? 0.92f : 0.24f;
        float cb = params.cursor.valid ? 1.0f  : 0.20f;
        float cy = 0.19f;
        float bw = 0.10f;
        // Soft tinted interior fill (translucent pass)
        mt.top_rect(x0 + bw, z0 + bw, x1 - bw, z1 - bw, cy, cr, cg, cb, 0.22f * cp, MAT_UNLIT, CELL_WHITE);
        // Solid glowing frame bars (opaque pass, non-overlapping corners!)
        mo.sbox(x0, cy, z0, x1, cy + 0.09f, z0 + bw, cr, cg, cb, MAT_EMISSIVE, CELL_WHITE, 1.0f);
        mo.sbox(x0, cy, z1 - bw, x1, cy + 0.09f, z1, cr, cg, cb, MAT_EMISSIVE, CELL_WHITE, 1.0f);
        mo.sbox(x0, cy, z0 + bw, x0 + bw, cy + 0.09f, z1 - bw, cr, cg, cb, MAT_EMISSIVE, CELL_WHITE, 1.0f);
        mo.sbox(x1 - bw, cy, z0 + bw, x1, cy + 0.09f, z1 - bw, cr, cg, cb, MAT_EMISSIVE, CELL_WHITE, 1.0f);
    }
}

void build_dynamic_mesh(const Micropolis &sim, const DynamicSceneParams &params, std::vector<WorldVertex> &out) {
    std::vector<WorldVertex> trans;
    build_dynamic_meshes(sim, params, out, trans, false);
    out.insert(out.end(), trans.begin(), trans.end());
}

void build_dynamic_instances(const Micropolis &sim, const DynamicSceneParams &params,
                             std::vector<ChunkInstance> &out_inst) {
    out_inst.clear();
    out_inst.reserve(160);
    g_inst_sink = &out_inst;

    // Real 3D CC0 sprites: exact orientation from engine/sprite.cpp!
    static const float D4X[4] = { 0.0f, 1.0f, 0.0f, -1.0f };
    static const float D4Z[4] = { -1.0f, 0.0f, 1.0f, 0.0f };
    static const float D8X[9] = { 0.0f, 0.0f, 1.0f, 1.0f, 1.0f, 0.0f, -1.0f, -1.0f, -1.0f };
    static const float D8Z[9] = { 0.0f, -1.0f, -1.0f, 0.0f, 1.0f, 1.0f, 1.0f, 0.0f, -1.0f };
    for (const SimSprite *sp = sim.spriteList; sp != nullptr; sp = sp->next) {
        if (sp->frame <= 0) continue;
        float sx = (float)(sp->x + sp->xHot) / 16.0f;
        float sz = (float)(sp->y + sp->yHot) / 16.0f;
        int d4 = (sp->dir >= 0 && sp->dir < 4) ? sp->dir : 1;
        int f8 = (sp->frame >= 1 && sp->frame <= 8) ? sp->frame : 3;
        float ang4 = atan2f(D4X[d4], D4Z[d4]);
        float ang8 = atan2f(D8X[f8], D8Z[f8]);
        switch (sp->type) {
        case SPRITE_TRAIN:
            emit_inst(MDL_TRAIN, sx, 0.06f, sz, 0.85f, 0.85f, 0.85f, ang4, 1, 1, 1, 0.5f);
            break;
        case SPRITE_BUS:
            emit_inst(MDL_VEH_BUS, sx, 0.036f, sz, 0.72f, 0.72f, 0.72f, ang4, 1, 1, 1, 0.5f);
            break;
        case SPRITE_SHIP:
            emit_inst(MDL_SHIP, sx, WATER_Y, sz, 1.55f, 1.55f, 1.55f, ang8, 1, 1, 1, 0.5f);
            break;
        case SPRITE_HELICOPTER: {
            float hy = 2.85f + 0.16f * sinf(params.time_sec * 3.0f);
            emit_inst(MDL_HELICOPTER, sx, hy, sz, 0.92f, 0.92f, 0.92f, ang8, 1, 1, 1, 0.5f);
            break;
        }
        case SPRITE_AIRPLANE: {
            float pyaw = (sp->frame >= 9) ? (PI_F * 0.5f) : ang8;
            emit_inst(MDL_AIRPLANE, sx, 4.20f, sz, 1.55f, 1.55f, 1.55f, pyaw, 1, 1, 1, 0.5f);
            break;
        }
        default: break;
        }
    }

    // Real 3D CC0 living street traffic (~140 diverse cars, SUVs, taxis, buses, vans, emergency vehicles, semis!)
    static const ModelId ROAD_VEHICLES[11] = {
        MDL_VEH_TAXI, MDL_VEH_BUS, MDL_VEH_SUV_SILVER, MDL_VEH_SUV_RED,
        MDL_VEH_HATCH, MDL_VEH_COUPE, MDL_VEH_POLICE, MDL_VEH_AMBULANCE,
        MDL_VEH_FIRETRUCK, MDL_VEH_VAN, MDL_VEH_SEMI
    };
    static const float VEH_SCALES[11] = {
        0.40f, 0.72f, 0.42f, 0.41f, 0.36f, 0.39f, 0.40f, 0.48f, 0.72f, 0.48f, 0.65f
    };

    const int rad = 16;
    const int cx0 = std::max(1, (int)params.cursor.tile_x - rad);
    const int cx1 = std::min(WORLD_W - 2, (int)params.cursor.tile_x + rad);
    const int cy0 = std::max(1, (int)params.cursor.tile_y - rad);
    const int cy1 = std::min(WORLD_H - 2, (int)params.cursor.tile_y + rad);
    int spawned = 0;
    for (int tx = cx0; tx <= cx1 && spawned < 40; ++tx) {
        for (int ty = cy0; ty <= cy1 && spawned < 40; ++ty) {
            int t = raw_tile(sim, tx, ty);
            if (!is_road_tile(t) || is_drawbridge_open_tile(t)) continue;
            uint32_t h = tile_hash(tx, ty, 313);
            if ((h % 3u) != 0u) continue;
            bool ew = is_road_tile(raw_tile(sim, tx - 1, ty)) || is_road_tile(raw_tile(sim, tx + 1, ty));
            bool ns = is_road_tile(raw_tile(sim, tx, ty - 1)) || is_road_tile(raw_tile(sim, tx, ty + 1));
            if (!ew && !ns) continue;
            float dir_sign = ((h & 4u) != 0u) ? 1.0f : -1.0f;
            float spd = 0.65f + (float)((h >> 3) & 7u) * 0.11f;
            float ph = fmodf(params.time_sec * spd + (float)(h & 255u) * 0.031f, 1.0f);
            if (dir_sign < 0.0f) ph = 1.0f - ph;
            float y_road = is_road_bridge_tile(t) ? 0.228f : 0.032f;
            uint32_t vi = (h >> 7) % 11u;
            float sc = VEH_SCALES[vi];
            if (ew && (!ns || ((h & 8u) != 0u))) {
                float vx = (float)tx + ph;
                float vz = (float)ty + 0.5f + dir_sign * 0.16f;
                float yaw = (dir_sign > 0.0f) ? (PI_F * 0.5f) : (-PI_F * 0.5f);
                emit_inst(ROAD_VEHICLES[vi], vx, y_road, vz, sc, sc, sc, yaw, 1.0f, 1.0f, 1.0f, 0.5f);
            } else {
                float vx = (float)tx + 0.5f - dir_sign * 0.16f;
                float vz = (float)ty + ph;
                float yaw = (dir_sign > 0.0f) ? 0.0f : PI_F;
                emit_inst(ROAD_VEHICLES[vi], vx, y_road, vz, sc, sc, sc, yaw, 1.0f, 1.0f, 1.0f, 0.5f);
            }
            spawned++;
        }
    }
    g_inst_sink = nullptr;
}

void spawn_burst_particles(std::vector<Particle> &particles, float tx, float tz, int size, int kind, int count) {
    static uint32_t seed = 1337u;
    auto rnd = [&]() {
        seed = seed * 1664525u + 1013904223u;
        return (float)(seed & 0xFFFFu) / 65535.0f;
    };
    float half = (float)size * 0.5f;
    for (int i = 0; i < count; ++i) {
        if (particles.size() >= 360) break;
        Particle p;
        p.x = tx + (rnd() - 0.5f) * half * 1.4f;
        p.z = tz + (rnd() - 0.5f) * half * 1.4f;
        p.y = 0.18f + rnd() * 0.45f;
        p.vx = (rnd() - 0.5f) * 1.4f;
        p.vz = (rnd() - 0.5f) * 1.4f;
        p.vy = 0.8f + rnd() * 1.8f;
        p.age = 0.0f;
        p.life = 0.55f + rnd() * 0.65f;
        p.size = 0.42f + rnd() * 0.45f;
        p.kind = kind;
        if (kind == 3) { p.r = 0.82f; p.g = 0.76f; p.b = 0.64f; p.a = 0.75f; }      // dust
        else if (kind == 4) { p.r = 0.42f; p.g = 0.96f; p.b = 1.0f; p.a = 0.85f; } // sparkle
        else if (kind == 2) { p.r = 1.0f; p.g = 0.55f; p.b = 0.14f; p.a = 0.90f; } // fire
        else { p.r = 0.35f; p.g = 0.35f; p.b = 0.38f; p.a = 0.60f; }               // smoke
        particles.push_back(p);
    }
}

void update_particles(const Micropolis &sim, std::vector<Particle> &particles, float dt, float cam_tx, float cam_tz) {
    // Advance existing particles
    for (size_t i = 0; i < particles.size();) {
        Particle &p = particles[i];
        p.age += dt;
        if (p.age >= p.life) {
            particles[i] = particles.back();
            particles.pop_back();
            continue;
        }
        p.x += p.vx * dt;
        p.y += p.vy * dt;
        p.z += p.vz * dt;
        if (p.kind == 0 || p.kind == 1) p.vx += 0.35f * dt; // gentle breeze drift
        ++i;
    }

    // Spawn ambient smoke/steam/fire near camera focus
    static float accum = 0.0f;
    static uint32_t rng = 987654321u;
    auto rnd = [&]() { rng = rng * 1664525u + 1013904223u; return (float)(rng & 0xFFFFu) / 65535.0f; };
    accum += dt;
    if (accum < 0.08f) return;
    accum = 0.0f;

    int x0 = std::max(0, (int)cam_tx - 24);
    int x1 = std::min(WORLD_W - 1, (int)cam_tx + 24);
    int y0 = std::max(0, (int)cam_tz - 20);
    int y1 = std::min(WORLD_H - 1, (int)cam_tz + 20);

    for (int k = 0; k < 24 && particles.size() < 340; ++k) {
        int rx = x0 + (int)(rnd() * (float)(x1 - x0 + 1));
        int ry = y0 + (int)(rnd() * (float)(y1 - y0 + 1));
        if (rx >= WORLD_W || ry >= WORLD_H) continue;
        int t = raw_tile(sim, rx, ry);
        if (t == POWERPLANT) {
            Particle p = { (float)rx + 1.3f, 2.85f, (float)ry - 0.1f, 0.35f, 0.95f, 0.12f, 0.65f, 0, 2.2f, 0.32f, 0.32f, 0.36f, 0.58f, 0 };
            particles.push_back(p);
        } else if (t == NUCLEAR) {
            Particle p = { (float)rx + (rnd() > 0.5f ? 0.05f : 1.95f), 2.65f, (float)ry + 0.15f, 0.25f, 0.85f, 0.08f, 0.85f, 0, 2.4f, 0.94f, 0.96f, 1.0f, 0.52f, 1 };
            particles.push_back(p);
        } else if ((t >= FIRE && t <= FIRE + 7) || (t >= TINYEXP && t <= TINYEXPLAST)) {
            // Rising embers + black fire smoke!
            Particle p = { (float)rx + 0.5f + (rnd() - 0.5f) * 0.4f, 0.55f, (float)ry + 0.5f + (rnd() - 0.5f) * 0.4f,
                           (rnd() - 0.5f) * 0.45f, 1.55f + rnd() * 0.7f, (rnd() - 0.5f) * 0.45f, 0.42f, 0, 1.1f,
                           1.0f, 0.48f, 0.10f, 0.92f, 2 };
            particles.push_back(p);
        } else if (t >= RADTILE && t <= RADTILE + 3) {
            // Eerie pale radioactive fallout mist
            Particle p = { (float)rx + 0.5f + (rnd() - 0.5f) * 0.5f, 0.20f, (float)ry + 0.5f + (rnd() - 0.5f) * 0.5f,
                           0.16f, 0.45f, 0.08f, 0.65f, 0, 2.1f, 0.44f, 0.82f, 0.64f, 0.36f, 1 };
            particles.push_back(p);
        } else if (t >= RUBBLE && t <= LASTRUBBLE && rnd() < 0.25f) {
            // Residual dust/smoke wisps rising off ruined buildings
            Particle p = { (float)rx + 0.5f, 0.30f, (float)ry + 0.5f, 0.22f, 0.42f, 0.06f, 0.45f, 0, 1.6f, 0.42f, 0.40f, 0.38f, 0.38f, 0 };
            particles.push_back(p);
        } else if (t >= FOUNTAIN && t <= FOUNTAIN + 3 && rnd() < 0.30f) {
            // Subtle cool fountain spray mist
            Particle p = { (float)rx + 0.5f, 0.38f, (float)ry + 0.5f, (rnd() - 0.5f) * 0.2f, 0.38f, (rnd() - 0.5f) * 0.2f, 0.18f, 0, 0.7f, 0.86f, 0.94f, 1.0f, 0.42f, 1 };
            particles.push_back(p);
        } else if (t >= IZB && t <= 692 && ((t - 621) % 9 == 4)) {
            Particle p = { (float)rx + 1.46f, 2.0f, (float)ry + 1.32f, 0.28f, 0.72f, 0.10f, 0.48f, 0, 1.8f, 0.42f, 0.42f, 0.45f, 0.46f, 0 };
            particles.push_back(p);
        }
    }
    // Godzilla footstep dust clouds around active monster!
    for (const SimSprite *sp = sim.spriteList; sp != nullptr; sp = sp->next) {
        if (sp->type == SPRITE_MONSTER && sp->frame > 0) {
            float sx = (float)(sp->x + sp->xHot) / 16.0f;
            float sz = (float)(sp->y + sp->yHot) / 16.0f;
            if (rnd() < 0.55f && particles.size() < 340) {
                Particle p = { sx + (rnd() - 0.5f) * 1.4f, 0.18f, sz + (rnd() - 0.5f) * 1.4f,
                               (rnd() - 0.5f) * 0.9f, 0.55f + rnd() * 0.45f, (rnd() - 0.5f) * 0.9f, 0.78f, 0, 1.2f,
                               0.62f, 0.58f, 0.50f, 0.62f, 3 };
                particles.push_back(p);
            }
        }
    }
}
