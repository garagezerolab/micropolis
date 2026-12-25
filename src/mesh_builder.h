#pragma once
#include <stdint.h>
#include <vector>

class Micropolis;
struct ChunkInstance;

// Shared vertex format matching src/shaders/world.vert (52 bytes/vertex, 4-byte aligned).
struct WorldVertex {
    float x, y, z;          // location 0: POSITION
    float r, g, b, a;       // location 1: COLOR
    float nx, ny, nz, mat;  // location 2: TEXCOORD0 (normal + material code)
    float u, v;             // location 3: TEXCOORD1 (atlas UV)
};

// Material codes read by src/shaders/world.frag:
//   0.00 = matte lit surface (walls, roofs, ground, trees)
//   0.25 = animated shimmering water
//   0.50 = reflective window facade (glows warmly at night where atlas.a < 0.8)
//   0.75 = always-emissive beacon / floodlight / fire / neon
//   1.00 = unlit translucent overlay / particle / cursor
static constexpr float MAT_MATTE = 0.00f;
static constexpr float MAT_WATER = 0.25f;
static constexpr float MAT_WINDOW = 0.50f;
static constexpr float MAT_EMISSIVE = 0.75f;
static constexpr float MAT_UNLIT = 1.00f;

static constexpr int CHUNK_W = 15;
static constexpr int CHUNK_H = 10;
static constexpr int CHUNKS_X = 120 / CHUNK_W; // 8
static constexpr int CHUNKS_Y = 100 / CHUNK_H; // 10
static constexpr int CHUNK_COUNT = CHUNKS_X * CHUNKS_Y;

enum OverlayMode {
    OVL_NONE = 0,
    OVL_POWER,
    OVL_POP,
    OVL_VALUE,
    OVL_CRIME,
    OVL_POLLUTION,
    OVL_TRAFFIC,
    OVL_FIRE,
    OVL_POLICE,
    OVL_GROWTH,
    OVL_COUNT
};

// Build static opaque diorama geometry for one chunk (15x10 tiles).
void build_chunk_mesh(const Micropolis &sim, int cx, int cy, std::vector<WorldVertex> &out);
// APEX 360: builds ground/roads/water mesh + real CC0 3D model instances for one chunk.
void build_chunk_scene(const Micropolis &sim, int cx, int cy, std::vector<WorldVertex> &out, std::vector<ChunkInstance> &out_inst);

// Build dynamic translucent / animated pass (overlays, sprites, beacons, unpowered badges, particles, cursor).

// Build dynamic translucent / animated pass (overlays, sprites, beacons, unpowered badges, particles, cursor).
struct Particle {
    float x, y, z;
    float vx, vy, vz;
    float size;
    float age, life;
    float r, g, b, a;
    int kind; // 0 = smoke, 1 = steam, 2 = fire/ember, 3 = dust, 4 = sparkle
};

struct CursorPreview {
    bool visible;
    int tile_x, tile_y;
    int size;       // 1, 3, 4, or 6
    bool valid;     // enough funds / valid placement
    float pulse;    // animation phase
};

struct DynamicSceneParams {
    float time_sec;
    float night_factor;     // 0..1
    float cam_x, cam_y, cam_z;
    OverlayMode overlay;
    CursorPreview cursor;
    const std::vector<Particle> *particles;
};

void build_dynamic_mesh(const Micropolis &sim, const DynamicSceneParams &params, std::vector<WorldVertex> &out);
// Patch A: separates solid 3D sprites/cursor bars (opaque depth-write + backface cull) from alpha decals/billboards.
void build_dynamic_meshes(const Micropolis &sim, const DynamicSceneParams &params,
                          std::vector<WorldVertex> &out_opaque, std::vector<WorldVertex> &out_translucent,
                          bool skip_solid_vehicles = false);
// APEX 360: builds real 3D CC0 instanced road traffic + airplanes + helicopters + ships + trains.
void build_dynamic_instances(const Micropolis &sim, const DynamicSceneParams &params,
                             std::vector<ChunkInstance> &out_inst);

// Spawn ambient smoke/fire/steam/fountain particles gently across active zones.
void update_particles(const Micropolis &sim, std::vector<Particle> &particles, float dt, float cam_target_x, float cam_target_z);
void spawn_burst_particles(std::vector<Particle> &particles, float tx, float tz, int size, int kind, int count);

// Returns RGB heatmap color (0..1) for a tile under the given overlay; false if tile shouldn't be tinted.
bool get_overlay_color(const Micropolis &sim, OverlayMode ovl, int x, int y, float *r, float *g, float *b, float *a);
