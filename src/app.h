#pragma once
#include <cstdarg>
#include <stdint.h>
#include <string>
#include <vector>
#include "ui.h"
#include "mesh_builder.h"

class Micropolis;

// Platform-independent Xbox 360 gamepad input snapshot.
struct GameInput {
    float lx = 0, ly = 0;         // Left stick (-1..1, +y up)
    float rx = 0, ry = 0;         // Right stick (-1..1, +y up)
    float lt = 0, rt = 0;         // Triggers (0..1)
    uint32_t held = 0;
    uint32_t pressed = 0;         // Rising edge this frame
};

enum GameBtn {
    BTN_A          = 1u << 0,
    BTN_B          = 1u << 1,
    BTN_X          = 1u << 2,
    BTN_Y          = 1u << 3,
    BTN_LB         = 1u << 4,
    BTN_RB         = 1u << 5,
    BTN_BACK       = 1u << 6,
    BTN_START      = 1u << 7,
    BTN_UP         = 1u << 8,
    BTN_DOWN       = 1u << 9,
    BTN_LEFT       = 1u << 10,
    BTN_RIGHT      = 1u << 11,
    BTN_LS         = 1u << 12,
    BTN_RS         = 1u << 13,
};

struct SkyParams {
    float zenith[4];   // rgb + night factor
    float horizon[4];  // rgb + sun screen Y
    float ground[4];   // rgb + sun screen X
    float sun[4];      // rgb + drifting cloud phase [-pi, pi]
    float cam_fwd[4];  // xyz = forward ray, w = sunset blend [0..1]
    float cam_rgt[4];  // xyz = right ray, w = tan(fov_y/2) * aspect
    float cam_up[4];   // xyz = up ray, w = tan(fov_y/2)
};

static const uint32_t SHADOW_MAP_W = 768;
static const uint32_t SHADOW_MAP_H = 768;

struct WorldPush {
    float view_proj[16];        // column-major camera VP
    float shadow_view_proj[16]; // texel-snapped orthographic sun VP
    float cam_pos_time[4];      // xyz = eye, w = wrapped angle in [-pi, pi]
    float sun_dir_night[4];     // xyz = normalized sun dir, w = night [0..1]
    float sun_color_fog[4];     // rgb = sun light color, w = fog density
    float amb_sky[4];           // rgb = sky ambient
    float amb_ground[4];        // rgb = ground ambient
    float fog_color[4];         // rgb = fog color, w = fog start distance
    float shadow_params[4];     // xy = (1/SHADOW_W, 1/SHADOW_H), z = normalBias, w = shadow strength
};

struct App {
    Micropolis *sim = nullptr;
    UiState ui;

    // Smooth camera state
    float cam_tx = 60.0f, cam_tz = 50.0f;
    float cam_yaw = 0.35f;
    float cam_pitch = 0.72f;   // radians above horizontal
    float cam_dist = 28.0f;
    float target_yaw = 0.35f;
    float target_pitch = 0.72f;
    float target_dist = 28.0f;
    float shake_timer = 0.0f;
    float shake_mag = 0.0f;
    float z_near = 1.5f;
    float z_far = 160.0f;

    // Smooth fractional cursor position
    float cur_fx = 60.0f, cur_fz = 50.0f;
    float repeat_timer = 0.0f;
    float menu_cooldown = 0.0f;
    int last_bx = -1, last_by = -1;
    float sim_accum = 0.0f;
    float day_phase = 0.22f;   // 0..1 (0.22 = bright morning, 0.47 = golden hour, 0.78 = night)
    float minimap_timer = 0.0f;
    uint32_t last_map_serial = 0xFFFFFFFFu;

    // Chunk dirty flags & incremental map diff cache
    bool chunk_dirty[CHUNK_COUNT]{};
    bool minimap_dirty = true;
    uint16_t prev_map_tiles[120 * 100]{};
    bool prev_map_valid = false;
    uint32_t disaster_msg_seq = 0;
    int last_disaster_x = -1, last_disaster_y = -1;

    // Effects & runtime flags
    std::vector<Particle> particles;
    float rumble_timer = 0.0f;
    float rumble_low = 0.0f;
    float rumble_high = 0.0f;
    bool quit_requested = false;

    // Save directory (platform supplies "game:/saves" or host temp path)
    std::string save_dir;

    void init(Language default_lang, const std::string &saves_path);
    void shutdown();
    void update(const GameInput &in, float dt);

    void compute_camera(float aspect, float out_eye[3], SkyParams &out_sky, WorldPush &out_push) const;
    void mark_all_chunks_dirty();
    void mark_tile_dirty(int tx, int ty, int radius = 2);
    void diff_and_mark_dirty_chunks();
    void focus_camera_on(float tx, float tz, float max_dist = 28.0f);

    void refresh_save_slots();
    bool save_to_slot(int slot);
    bool load_from_slot(int slot);
    void load_featured_title_city();
    void start_new_city(int difficulty, int seed);
    void load_classic_city(int index);
    void load_scenario_index(int index);
    void set_ticker(const char *txt, bool urgent = false, float secs = 6.5f);
    void on_sim_callback(const char *name, const char *params, va_list args);
};
