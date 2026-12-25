#pragma once
#include <stdint.h>
#include <vector>
#include "localization.h"
#include "mesh_builder.h"

class Micropolis;

static constexpr int SCREEN_W = 1280;
static constexpr int SCREEN_H = 720;

enum UiTexId {
    UITEX_WHITE = 0,
    UITEX_FONT = 1,
    UITEX_ROUND = 2,
    UITEX_ICONS = 3,
    UITEX_MINIMAP = 4,
    UITEX_COUNT = 5
};

struct UiVertex {
    float x, y;          // location 0: POSITION (pixels)
    float r, g, b, a;    // location 1: COLOR
    float u, v;          // location 2: TEXCOORD0
};

struct UiBatch {
    UiTexId tex;
    uint32_t first_vertex;
    uint32_t vertex_count;
};

struct UiDrawList {
    std::vector<UiVertex> verts;
    std::vector<UiBatch> batches;
    void clear() { verts.clear(); batches.clear(); }
};

enum AppScreen {
    SCR_TITLE = 0,
    SCR_PLAYING,
    SCR_NEW_CITY,
    SCR_SCENARIOS,
    SCR_CLASSIC_CITIES,
    SCR_PAUSE,
    SCR_BUDGET,
    SCR_EVAL,
    SCR_GRAPHS,
    SCR_QUERY,
    SCR_DISASTERS,
    SCR_SAVE,
    SCR_LOAD,
    SCR_OPTIONS,
};

enum CameraPreset {
    CAM_DIORAMA = 0,
    CAM_ISO = 1,
    CAM_TOPDOWN = 2,
    CAM_CINEMATIC = 3,
    CAM_PRESET_COUNT = 4
};

enum TimePreset {
    TIME_AUTO = 0,
    TIME_DAY = 1,
    TIME_SUNSET = 2,
    TIME_NIGHT = 3,
    TIME_COUNT = 4
};

struct SaveSlotInfo {
    bool used;
    char name[32];
    int year;
    int funds;
    int population;
};

struct QueryInfo {
    int x, y;
    int tile;
    bool powered;
    bool is_zone;
    int density;    // 0..3
    int value;      // 0..3
    int crime;      // 0..3
    int pollution;  // 0..3
    int growth;     // 0..3
    int traffic;    // 0..255
};

struct UiState {
    AppScreen screen = SCR_TITLE;
    Language lang = LANG_IT;
    int menu_idx = 0;
    int tool_idx = 9; // Default: Road (easy to start!)
    bool drawer_open = false;
    int drawer_cat = 0;
    int drawer_item = 0;
    CameraPreset cam_preset = CAM_DIORAMA;
    TimePreset time_preset = TIME_AUTO;
    OverlayMode overlay = OVL_NONE;
    int sim_speed = 2; // 0=pause, 1=slow, 2=med, 3=fast
    bool auto_budget = true;
    bool auto_bulldoze = true;
    bool auto_disasters = false;
    bool invert_cam = false;
    float sfx_volume = 0.80f;
    float music_volume = 0.25f;
    int new_difficulty = 0;
    int new_seed = 1;
    bool graph_120y = false;
    bool psp_cam_mode = false;

    // Live camera frustum center on minimap
    float cam_target_x = 60.0f;
    float cam_target_z = 50.0f;
    float cam_zoom = 28.0f;
    int cursor_x = 60;
    int cursor_y = 50;
    bool cursor_valid = true;

    // Toast / advisor ticker
    char ticker_text[160] = {0};
    float ticker_timer = 0.0f;
    bool ticker_urgent = false;

    // Budget edit cursor
    int budget_row = 0; // 0=tax, 1=road, 2=fire, 3=police
    int tax_rate = 7;
    int road_pct = 100;
    int fire_pct = 100;
    int police_pct = 100;

    // Active query
    QueryInfo query{};

    // Persistent save slots
    SaveSlotInfo slots[4]{};

    // Scrolling lists (scenarios / classic cities)
    int list_scroll = 0;

    // Animation clock
    float time_sec = 0.0f;
};

// Render live 120x100 minimap RGBA (0xAARRGGBB) from simulation + overlay.
void build_minimap_pixels(const Micropolis &sim, OverlayMode ovl, uint32_t *out_120x100);

// Build all 2D UI quads for the current screen state.
void build_ui(const Micropolis &sim, const UiState &ui, UiDrawList &dl);

// Helper: measure UTF-8 string width in pixels (uses generated Segoe UI atlas).
float ui_measure_text(const char *utf8, bool bold, float scale);

// Tool cost lookup matching engine/tool.cpp.
int ui_tool_cost(int tool_id);
int ui_tool_size(int tool_id);
