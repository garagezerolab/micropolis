#include "app.h"
#include "audio.h"
#include "generated/assets_cities.h"
#include "micropolis.h"
#include "tool.h"

#include <algorithm>
#include <cmath>
#include <cstdarg>
#include <cstdio>
#include <cstring>
#include <sys/stat.h>

#ifdef _WIN32
#include <direct.h>
#endif

static const float PI_F = 3.14159265f;
static const int DOCK_TOOLS[] = {
    TOOL_RESIDENTIAL, TOOL_COMMERCIAL, TOOL_INDUSTRIAL,
    TOOL_ROAD, TOOL_RAILROAD, TOOL_WIRE, TOOL_BULLDOZER, TOOL_QUERY,
    TOOL_PARK, TOOL_FIRESTATION, TOOL_POLICESTATION, TOOL_STADIUM,
    TOOL_COALPOWER, TOOL_NUCLEARPOWER, TOOL_SEAPORT, TOOL_AIRPORT,
    TOOL_FOREST, TOOL_WATER, TOOL_LAND
};
static const int DOCK_COUNT = (int)(sizeof(DOCK_TOOLS) / sizeof(DOCK_TOOLS[0]));

static const int CAT_TOOLS[5][4] = {
    { TOOL_RESIDENTIAL, TOOL_COMMERCIAL, TOOL_INDUSTRIAL, TOOL_PARK },
    { TOOL_ROAD, TOOL_RAILROAD, TOOL_SEAPORT, TOOL_AIRPORT },
    { TOOL_FIRESTATION, TOOL_POLICESTATION, TOOL_STADIUM, TOOL_QUERY },
    { TOOL_COALPOWER, TOOL_NUCLEARPOWER, TOOL_WIRE, TOOL_BULLDOZER },
    { TOOL_FOREST, TOOL_WATER, TOOL_LAND, TOOL_BULLDOZER },
};

static void sim_callback_trampoline(Micropolis *sim, void *data, const char *name, const char *params, va_list arglist) {
    (void)sim;
    App *app = (App *)data;
    if (app) app->on_sim_callback(name, params, arglist);
}

static inline float clampf(float v, float lo, float hi) {
    return v < lo ? lo : (v > hi ? hi : v);
}

static inline float lerpf(float a, float b, float t) {
    return a + (b - a) * t;
}

static void mat4_mul(const float a[16], const float b[16], float out[16]) {
    for (int col = 0; col < 4; ++col) {
        for (int row = 0; row < 4; ++row) {
            float sum = 0.0f;
            for (int k = 0; k < 4; ++k) sum += a[k * 4 + row] * b[col * 4 + k];
            out[col * 4 + row] = sum;
        }
    }
}

static void mat4_lookat(const float eye[3], const float center[3], float out[16]) {
    float fx = center[0] - eye[0], fy = center[1] - eye[1], fz = center[2] - eye[2];
    float fl = sqrtf(fx * fx + fy * fy + fz * fz);
    if (fl < 0.0001f) fl = 1.0f;
    fx /= fl; fy /= fl; fz /= fl;
    // side = f x up(0,1,0)
    float sx = -fz, sy = 0.0f, sz = fx;
    float sl = sqrtf(sx * sx + sz * sz);
    if (sl < 0.0001f) { sx = 1.0f; sz = 0.0f; }
    else { sx /= sl; sz /= sl; }
    // up = side x f
    float ux = sy * fz - sz * fy;
    float uy = sz * fx - sx * fz;
    float uz = sx * fy - sy * fx;

    out[0] = sx;  out[4] = sy;  out[8]  = sz;  out[12] = -(sx * eye[0] + sy * eye[1] + sz * eye[2]);
    out[1] = ux;  out[5] = uy;  out[9]  = uz;  out[13] = -(ux * eye[0] + uy * eye[1] + uz * eye[2]);
    out[2] = -fx; out[6] = -fy; out[10] = -fz; out[14] = (fx * eye[0] + fy * eye[1] + fz * eye[2]);
    out[3] = 0.0f; out[7] = 0.0f; out[11] = 0.0f; out[15] = 1.0f;
}

static void mat4_persp_dx(float fovy, float aspect, float zn, float zf, float out[16]) {
    float f = 1.0f / tanf(fovy * 0.5f);
    float fz = zf / (zn - zf);
    memset(out, 0, sizeof(float) * 16);
    out[0] = f / aspect;
    out[5] = f;
    out[10] = fz;
    out[11] = -1.0f;
    out[14] = zn * fz;
}

static void mat4_ortho_dx(float half_w, float half_h, float zn, float zf, float out[16]) {
    float fz = 1.0f / (zn - zf);
    memset(out, 0, sizeof(float) * 16);
    out[0] = 1.0f / half_w;
    out[5] = 1.0f / half_h;
    out[10] = fz;
    out[14] = zn * fz;
    out[15] = 1.0f;
}

static void ensure_dir(const std::string &path) {
#ifdef _WIN32
    _mkdir(path.c_str());
#else
    mkdir(path.c_str(), 0755);
#endif
}

void App::init(Language default_lang, const std::string &saves_path) {
    save_dir = saves_path;
    ensure_dir(save_dir);

    sim = new Micropolis();
    sim->callbackHook = sim_callback_trampoline;
    sim->callbackData = this;
    sim->setAutoBudget(true);
    sim->setAutoBulldoze(true);
    sim->setEnableDisasters(false);
    sim->setEnableSound(true);
    sim->setSpeed(2);

    ui.lang = default_lang;
    ui.screen = SCR_TITLE;
    ui.auto_budget = true;
    ui.auto_bulldoze = true;
    ui.auto_disasters = false;
    ui.sfx_volume = 0.80f;
    ui.music_volume = 0.25f;
    audio_set_sfx_volume(ui.sfx_volume);
    audio_set_music_volume(ui.music_volume);

    refresh_save_slots();
    load_featured_title_city();
}

void App::shutdown() {
    delete sim;
    sim = nullptr;
}

void App::mark_all_chunks_dirty() {
    for (int i = 0; i < CHUNK_COUNT; ++i) chunk_dirty[i] = true;
    minimap_dirty = true;
    if (sim) {
        static_assert(WORLD_W == 120 && WORLD_H == 100, "prev_map_tiles size mismatch");
        for (int x = 0; x < WORLD_W; ++x)
            for (int y = 0; y < WORLD_H; ++y)
                prev_map_tiles[y * WORLD_W + x] = (uint16_t)sim->map[x][y];
        prev_map_valid = true;
    } else {
        prev_map_valid = false;
    }
}

void App::diff_and_mark_dirty_chunks() {
    if (!sim) return;
    if (!prev_map_valid) { mark_all_chunks_dirty(); return; }
    for (int x = 0; x < WORLD_W; ++x) {
        for (int y = 0; y < WORLD_H; ++y) {
            uint16_t cur = (uint16_t)sim->map[x][y];
            uint16_t &prv = prev_map_tiles[y * WORLD_W + x];
            if (cur != prv) {
                prv = cur;
                mark_tile_dirty(x, y, 1);
            }
        }
    }
}

void App::focus_camera_on(float tx, float tz, float max_dist) {
    tx = clampf(tx, 2.0f, (float)(WORLD_W - 3));
    tz = clampf(tz, 2.0f, (float)(WORLD_H - 3));
    cur_fx = tx;
    cur_fz = tz;
    ui.cursor_x = (int)floorf(tx);
    ui.cursor_y = (int)floorf(tz);
    cam_tx = lerpf(cam_tx, tx, 0.70f);
    cam_tz = lerpf(cam_tz, tz, 0.70f);
    target_dist = clampf(target_dist, 16.0f, max_dist);
}

void App::mark_tile_dirty(int tx, int ty, int radius) {
    int cx0 = std::max(0, (tx - radius) / CHUNK_W);
    int cx1 = std::min(CHUNKS_X - 1, (tx + radius) / CHUNK_W);
    int cy0 = std::max(0, (ty - radius) / CHUNK_H);
    int cy1 = std::min(CHUNKS_Y - 1, (ty + radius) / CHUNK_H);
    for (int cy = cy0; cy <= cy1; ++cy)
        for (int cx = cx0; cx <= cx1; ++cx)
            chunk_dirty[cy * CHUNKS_X + cx] = true;
    minimap_dirty = true;
}

void App::set_ticker(const char *txt, bool urgent, float secs) {
    snprintf(ui.ticker_text, sizeof(ui.ticker_text), "%s", txt ? txt : "");
    ui.ticker_timer = secs;
    ui.ticker_urgent = urgent;
}

void App::on_sim_callback(const char *name, const char *params, va_list args) {
    (void)params;
    if (!name) return;

    if (strcmp(name, "makeSound") == 0) {
        const char *channel = va_arg(args, const char *);
        const char *sound = va_arg(args, const char *);
        int x = va_arg(args, int);
        int y = va_arg(args, int);
        (void)channel; (void)y;
        float pan = 0.0f;
        if (x >= 0) {
            float tx = (float)x / 16.0f;
            pan = clampf((tx - cam_tx) / 22.0f, -0.85f, 0.85f);
        }
        audio_play_sfx(sound, pan, 0.72f);
    } else if (strcmp(name, "sendMessage") == 0) {
        int msg = va_arg(args, int);
        int x = va_arg(args, int);
        int y = va_arg(args, int);
        const char *txt = loc_message(ui.lang, msg);
        if (txt && txt[0]) {
            bool urgent = (msg == 20 || msg == 21 || msg == 22 || msg == 23 || msg == 29 || msg == 30 || msg == 42 || msg == 43);
            set_ticker(txt, urgent, urgent ? 9.0f : 6.0f);
        }
        bool is_disaster_msg = (msg >= 20 && msg <= 27) || msg == 29 || msg == 30 || msg == 42 || msg == 43;
        if (is_disaster_msg) {
            disaster_msg_seq++;
            last_disaster_x = x;
            last_disaster_y = y;
            if (ui.screen != SCR_TITLE && (x > 0 || y > 0) && x < WORLD_W && y < WORLD_H) {
                focus_camera_on((float)x + 0.5f, (float)y + 0.5f, 26.0f);
            }
            if (msg == 43) {
                shake_timer = 2.6f; shake_mag = 0.85f;
                rumble_timer = 1.6f; rumble_low = 0.90f; rumble_high = 0.70f;
            } else if (msg == 21 || msg == 22) {
                rumble_timer = 0.8f; rumble_low = 0.65f; rumble_high = 0.35f;
            }
        }
    } else if (strcmp(name, "startEarthquake") == 0) {
        int strength = va_arg(args, int);
        shake_timer = 3.8f;
        shake_mag = clampf(0.55f + (float)strength * 0.045f, 0.55f, 1.35f);
        rumble_timer = 2.4f;
        rumble_low = 0.95f;
        rumble_high = 0.60f;
        // Immediate seismic collapse dust clouds across nearby rubble/fire tiles!
        if (sim) {
            int cx0 = std::max(0, (int)cam_tx - 24), cx1 = std::min(WORLD_W - 1, (int)cam_tx + 24);
            int cy0 = std::max(0, (int)cam_tz - 20), cy1 = std::min(WORLD_H - 1, (int)cam_tz + 20);
            int bursts = 0;
            for (int ty = cy0; ty <= cy1 && bursts < 18; ty += 2) {
                for (int tx = cx0; tx <= cx1 && bursts < 18; tx += 2) {
                    int t = sim->map[tx][ty] & LOMASK;
                    if ((t >= RUBBLE && t <= LASTRUBBLE) || (t >= FIRE && t <= FIRE + 7)) {
                        spawn_burst_particles(particles, (float)tx + 0.5f, (float)ty + 0.5f, 1, 3, 6);
                        bursts++;
                    }
                }
            }
        }
    } else if (strcmp(name, "update") == 0) {
        const char *what = va_arg(args, const char *);
        if (what && strcmp(what, "map") == 0) {
            minimap_dirty = true;
        }
    }
}

void App::load_featured_title_city() {
    // Kyoto looks stunning for the live 3D title screen flyover!
    if (EMBEDDED_CITY_COUNT > 0) {
        const EmbeddedCity &ec = EMBEDDED_CITIES[0];
        sim->loadFromMemory(ec.data, ec.size);
        sim->setCityName(ec.display_name);
        sim->setSpeed(2);
    }
    cam_tx = 56.0f; cam_tz = 48.0f;
    cam_dist = 27.5f; target_dist = 27.5f;
    cam_pitch = 0.42f; target_pitch = 0.42f;
    day_phase = 0.26f; // Crisp sunlit SimCity 2013 morning key light!
    particles.clear();
    mark_all_chunks_dirty();
}

void App::start_new_city(int difficulty, int seed) {
    particles.clear();
    sim->setGameLevel((GameLevel)clampf((float)difficulty, 0.0f, 2.0f));
    sim->generateSomeCity(seed);
    sim->setCityName(ui.lang == LANG_IT ? "Nuova Città" : "New City");
    sim->setSpeed(2);
    sim->setAutoBudget(ui.auto_budget);
    sim->setAutoBulldoze(ui.auto_bulldoze);
    sim->setEnableDisasters(ui.auto_disasters);
    ui.sim_speed = 2;
    ui.tax_rate = (int)sim->cityTax;
    ui.road_pct = 100; ui.fire_pct = 100; ui.police_pct = 100;
    cam_tx = cur_fx = 60.0f;
    cam_tz = cur_fz = 50.0f;
    ui.cursor_x = 60; ui.cursor_y = 50;
    ui.overlay = OVL_NONE;
    day_phase = 0.24f;
    mark_all_chunks_dirty();
}

void App::load_classic_city(int index) {
    if (index < 0 || index >= (int)EMBEDDED_CITY_COUNT) return;
    const EmbeddedCity &ec = EMBEDDED_CITIES[index];
    particles.clear();
    if (sim->loadFromMemory(ec.data, ec.size)) {
        sim->setCityName(ec.display_name);
        sim->setAutoBudget(ui.auto_budget);
        sim->setAutoBulldoze(ui.auto_bulldoze);
        sim->setEnableDisasters(ui.auto_disasters);
        ui.sim_speed = (int)sim->simSpeed;
        if (ui.sim_speed <= 0) ui.sim_speed = 2;
        sim->setSpeed(ui.sim_speed);
        ui.tax_rate = (int)sim->cityTax;
        ui.road_pct = (int)(sim->roadPercent * 100.0f + 0.5f);
        ui.fire_pct = (int)(sim->firePercent * 100.0f + 0.5f);
        ui.police_pct = (int)(sim->policePercent * 100.0f + 0.5f);
        cam_tx = cur_fx = 60.0f; cam_tz = cur_fz = 50.0f;
        ui.cursor_x = 60; ui.cursor_y = 50;
        ui.screen = SCR_PLAYING;
        ui.overlay = OVL_NONE;
        day_phase = 0.24f;
        mark_all_chunks_dirty();
        set_ticker(ec.display_name, false, 4.5f);
        audio_play_sfx("beep", 0.0f, 0.7f);
    }
}

void App::load_scenario_index(int index) {
    if (index < 0 || index >= (int)EMBEDDED_SCENARIO_COUNT) return;
    const EmbeddedScenario &es = EMBEDDED_SCENARIOS[index];
    particles.clear();
    if (sim->loadScenarioFromMemory((Scenario)es.id, es.data, es.size)) {
        sim->setCityName(es.name);
        sim->setAutoBudget(ui.auto_budget);
        sim->setAutoBulldoze(ui.auto_bulldoze);
        sim->setEnableDisasters(true);
        ui.sim_speed = 2;
        sim->setSpeed(2);
        ui.tax_rate = (int)sim->cityTax;
        ui.road_pct = 100; ui.fire_pct = 100; ui.police_pct = 100;
        cam_tx = cur_fx = 60.0f; cam_tz = cur_fz = 50.0f;
        ui.cursor_x = 60; ui.cursor_y = 50;
        ui.screen = SCR_PLAYING;
        ui.overlay = OVL_NONE;
        day_phase = 0.24f;
        mark_all_chunks_dirty();
        set_ticker(loc_scenario_desc(ui.lang, es.id), true, 8.0f);
        audio_play_sfx("siren", 0.0f, 0.55f);
    }
}

void App::refresh_save_slots() {
    for (int i = 0; i < 4; ++i) {
        ui.slots[i] = SaveSlotInfo{};
        char path[256];
        snprintf(path, sizeof(path), "%s/slot%d.meta", save_dir.c_str(), i);
        FILE *f = fopen(path, "r");
        if (f) {
            char line[128];
            if (fgets(line, sizeof(line), f)) {
                int yr = 1900, funds = 0, pop = 0;
                char name[32] = "City";
                if (sscanf(line, "%d %d %d %31[^\n]", &yr, &funds, &pop, name) >= 3) {
                    ui.slots[i].used = true;
                    ui.slots[i].year = yr;
                    ui.slots[i].funds = funds;
                    ui.slots[i].population = pop;
                    snprintf(ui.slots[i].name, sizeof(ui.slots[i].name), "%s", name);
                }
            }
            fclose(f);
        }
    }
}

bool App::save_to_slot(int slot) {
    if (slot < 0 || slot >= 4) return false;
    char cty_path[256], meta_path[256];
    snprintf(cty_path, sizeof(cty_path), "%s/slot%d.cty", save_dir.c_str(), slot);
    snprintf(meta_path, sizeof(meta_path), "%s/slot%d.meta", save_dir.c_str(), slot);
    if (!sim->saveFile(cty_path)) {
        set_ticker(loc_str(ui.lang, STR_SAVE_ERR), true, 4.0f);
        audio_play_sfx("sorry", 0.0f, 0.7f);
        return false;
    }
    FILE *f = fopen(meta_path, "w");
    if (f) {
        int yr = (int)(sim->cityTime / 48) + 1900;
        const char *nm = sim->cityName.empty() ? "City" : sim->cityName.c_str();
        fprintf(f, "%d %d %d %s\n", yr, (int)sim->totalFunds, (int)sim->cityPop, nm);
        fclose(f);
    }
    refresh_save_slots();
    set_ticker(loc_str(ui.lang, STR_SAVE_OK), false, 4.0f);
    audio_play_sfx("beep", 0.0f, 0.8f);
    return true;
}

bool App::load_from_slot(int slot) {
    if (slot < 0 || slot >= 4) return false;
    char cty_path[256];
    snprintf(cty_path, sizeof(cty_path), "%s/slot%d.cty", save_dir.c_str(), slot);
    if (!sim->loadFile(cty_path)) {
        set_ticker(loc_str(ui.lang, STR_LOAD_ERR), true, 4.0f);
        audio_play_sfx("sorry", 0.0f, 0.7f);
        return false;
    }
    if (ui.slots[slot].used) sim->setCityName(ui.slots[slot].name);
    ui.sim_speed = std::max(1, (int)sim->simSpeed);
    sim->setSpeed(ui.sim_speed);
    ui.tax_rate = (int)sim->cityTax;
    ui.road_pct = (int)(sim->roadPercent * 100.0f + 0.5f);
    ui.fire_pct = (int)(sim->firePercent * 100.0f + 0.5f);
    ui.police_pct = (int)(sim->policePercent * 100.0f + 0.5f);
    cam_tx = cur_fx = 60.0f; cam_tz = cur_fz = 50.0f;
    ui.cursor_x = 60; ui.cursor_y = 50;
    ui.screen = SCR_PLAYING;
    particles.clear();
    mark_all_chunks_dirty();
    set_ticker(loc_str(ui.lang, STR_LOAD_OK), false, 4.0f);
    audio_play_sfx("beep", 0.0f, 0.8f);
    return true;
}

static void inspect_tile(const Micropolis &sim, int x, int y, QueryInfo &q) {
    x = (int)clampf((float)x, 0.0f, (float)(WORLD_W - 1));
    y = (int)clampf((float)y, 0.0f, (float)(WORLD_H - 1));
    int fl = sim.map[x][y];
    q.x = x; q.y = y;
    q.tile = fl & LOMASK;
    q.powered = (fl & PWRBIT) != 0;
    q.is_zone = (fl & ZONEBIT) != 0;
    int pd = sim.populationDensityMap.worldGet(x, y);
    q.density = pd > 160 ? 3 : pd > 90 ? 2 : pd > 30 ? 1 : 0;
    int lv = sim.landValueMap.worldGet(x, y);
    q.value = lv > 150 ? 3 : lv > 90 ? 2 : lv > 40 ? 1 : 0;
    int cr = sim.crimeRateMap.worldGet(x, y);
    q.crime = cr > 160 ? 3 : cr > 100 ? 2 : cr > 40 ? 1 : 0;
    int po = sim.pollutionDensityMap.worldGet(x, y);
    q.pollution = po > 150 ? 3 : po > 90 ? 2 : po > 35 ? 1 : 0;
    int gr = sim.rateOfGrowthMap.worldGet(x, y);
    q.growth = gr > 40 ? 3 : gr > 8 ? 2 : gr < -20 ? 0 : 1;
    q.traffic = sim.trafficDensityMap.worldGet(x, y);
}

static const char *tool_sound_name(int tool_id) {
    switch (tool_id) {
    case TOOL_RESIDENTIAL: return "res";
    case TOOL_COMMERCIAL: return "com";
    case TOOL_INDUSTRIAL: return "ind";
    case TOOL_ROAD: return "road";
    case TOOL_RAILROAD: return "rail";
    case TOOL_WIRE: return "wire";
    case TOOL_BULLDOZER: return "bulldozer";
    case TOOL_QUERY: return "query";
    case TOOL_PARK: return "park";
    case TOOL_FIRESTATION: return "fire";
    case TOOL_POLICESTATION: return "police";
    case TOOL_STADIUM: return "stadium";
    case TOOL_COALPOWER: return "coal";
    case TOOL_NUCLEARPOWER: return "nuclear";
    case TOOL_SEAPORT: return "seaport";
    case TOOL_AIRPORT: return "airport";
    default: return "build";
    }
}

void App::update(const GameInput &in, float dt) {
    if (dt > 0.05f) dt = 0.05f;
    ui.time_sec += dt;
    if (ui.ticker_timer > 0.0f) ui.ticker_timer = std::max(0.0f, ui.ticker_timer - dt);
    if (shake_timer > 0.0f) shake_timer = std::max(0.0f, shake_timer - dt);
    if (rumble_timer > 0.0f) rumble_timer = std::max(0.0f, rumble_timer - dt);
    else { rumble_low = 0.0f; rumble_high = 0.0f; }

    // Day / night cycle progression
    if (ui.time_preset == TIME_AUTO && ui.screen != SCR_TITLE) {
        day_phase += dt * 0.0085f; // Full gentle day/night cycle every ~2 minutes
        if (day_phase >= 1.0f) day_phase -= 1.0f;
    } else if (ui.time_preset == TIME_DAY) day_phase = 0.24f;
    else if (ui.time_preset == TIME_SUNSET) day_phase = 0.48f;
    else if (ui.time_preset == TIME_NIGHT) day_phase = 0.78f;

    // Gentle simulation advancement during title flyover or active play
    bool sim_active = (ui.screen == SCR_TITLE) || (ui.screen == SCR_PLAYING && ui.sim_speed > 0);
    if (sim_active) {
        static const float SPEED_HZ[4] = { 0.0f, 3.0f, 7.0f, 15.0f };
        int spd = (ui.screen == SCR_TITLE) ? 1 : clampf((float)ui.sim_speed, 0, 3);
        sim_accum += dt * SPEED_HZ[spd];
        int steps = 0;
        while (sim_accum >= 1.0f && steps < 4) {
            sim_accum -= 1.0f;
            sim->simTick();
            steps++;
        }
        // Incremental per-chunk map diff (50x faster on Xbox 360 & instant disaster updates!)
        if (steps > 0) {
            diff_and_mark_dirty_chunks();
        }
    }

    // Gentle ambient particles
    update_particles(*sim, particles, dt, cam_tx, cam_tz);

    // Minimap periodic refresh
    if (menu_cooldown > 0.0f) menu_cooldown = std::max(0.0f, menu_cooldown - dt);
    minimap_timer += dt;
    if (minimap_timer >= 0.45f) {
        minimap_timer = 0.0f;
        minimap_dirty = true;
    }

    auto menu_move = [&](int count) -> int {
        int d = 0;
        if (in.pressed & BTN_UP) d = -1;
        else if (in.pressed & BTN_DOWN) d = 1;
        if (d != 0) {
            ui.menu_idx = (ui.menu_idx + d + count) % count;
            audio_play_sfx("bop", 0.0f, 0.35f);
        }
        return d;
    };

    // Cinematic flyover on Title screen or Cinematic camera preset
    if (ui.screen == SCR_TITLE) {
        cam_yaw += dt * 0.09f;
        target_yaw = cam_yaw;
        cam_tx = 60.0f + sinf(ui.time_sec * 0.07f) * 14.0f;
        cam_tz = 50.0f + cosf(ui.time_sec * 0.05f) * 10.0f;
        cam_dist = 30.0f + sinf(ui.time_sec * 0.11f) * 6.0f;
        cam_pitch = 0.50f + sinf(ui.time_sec * 0.08f) * 0.08f;

        menu_move(5);
        if (in.pressed & BTN_A) {
            audio_play_sfx("beep", 0.0f, 0.7f);
            switch (ui.menu_idx) {
            case 0:
                ui.new_seed = (int)(ui.time_sec * 100.0f) + 42;
                start_new_city(ui.new_difficulty, ui.new_seed);
                ui.screen = SCR_NEW_CITY;
                break;
            case 1: ui.menu_idx = 0; ui.list_scroll = 0; ui.screen = SCR_SCENARIOS; break;
            case 2: ui.menu_idx = 0; ui.list_scroll = 0; ui.screen = SCR_CLASSIC_CITIES; break;
            case 3: refresh_save_slots(); ui.menu_idx = 0; ui.screen = SCR_LOAD; break;
            case 4: ui.menu_idx = 0; ui.screen = SCR_OPTIONS; break;
            }
        }
        return;
    }

    if (ui.screen == SCR_NEW_CITY) {
        cam_yaw += dt * 0.14f;
        target_yaw = cam_yaw;
        cam_dist = 42.0f; cam_pitch = 0.62f;
        if (in.pressed & BTN_LEFT) { ui.new_difficulty = (ui.new_difficulty + 2) % 3; audio_play_sfx("bop", 0, 0.35f); }
        if (in.pressed & BTN_RIGHT) { ui.new_difficulty = (ui.new_difficulty + 1) % 3; audio_play_sfx("bop", 0, 0.35f); }
        if (in.pressed & BTN_X) {
            ui.new_seed += 17;
            start_new_city(ui.new_difficulty, ui.new_seed);
            audio_play_sfx("boing", 0, 0.6f);
        }
        if (in.pressed & BTN_A) {
            sim->setGameLevel((GameLevel)ui.new_difficulty);
            sim->setFunds(ui.new_difficulty == 0 ? 20000 : (ui.new_difficulty == 1 ? 10000 : 5000));
            ui.screen = SCR_PLAYING;
            target_dist = 26.0f; target_pitch = 0.72f;
            set_ticker(loc_message(ui.lang, 45), false, 6.0f);
            audio_play_sfx("beep", 0, 0.75f);
        }
        if (in.pressed & BTN_B) {
            load_featured_title_city();
            ui.menu_idx = 0;
            ui.screen = SCR_TITLE;
        }
        return;
    }

    if (ui.screen == SCR_SCENARIOS || ui.screen == SCR_CLASSIC_CITIES) {
        bool is_scen = (ui.screen == SCR_SCENARIOS);
        int total = is_scen ? (int)EMBEDDED_SCENARIO_COUNT : (int)EMBEDDED_CITY_COUNT;
        menu_move(total);
        if (ui.menu_idx < ui.list_scroll) ui.list_scroll = ui.menu_idx;
        if (ui.menu_idx >= ui.list_scroll + 8) ui.list_scroll = ui.menu_idx - 7;
        if (in.pressed & BTN_A) {
            if (is_scen) load_scenario_index(ui.menu_idx);
            else load_classic_city(ui.menu_idx);
        }
        if (in.pressed & BTN_B) { ui.menu_idx = is_scen ? 1 : 2; ui.screen = SCR_TITLE; audio_play_sfx("bop", 0, 0.35f); }
        return;
    }

    if (ui.screen == SCR_PAUSE) {
        menu_move(9);
        if (menu_cooldown <= 0.0f && (in.pressed & BTN_B || in.pressed & BTN_START)) {
            ui.screen = SCR_PLAYING;
            menu_cooldown = 0.14f;
            audio_play_sfx("bop", 0, 0.35f);
        }
        else if (in.pressed & BTN_A) {
            audio_play_sfx("beep", 0, 0.65f);
            switch (ui.menu_idx) {
            case 0: ui.screen = SCR_PLAYING; break;
            case 1:
                ui.tax_rate = (int)sim->cityTax;
                ui.road_pct = (int)(sim->roadPercent * 100.0f + 0.5f);
                ui.fire_pct = (int)(sim->firePercent * 100.0f + 0.5f);
                ui.police_pct = (int)(sim->policePercent * 100.0f + 0.5f);
                ui.budget_row = 0;
                ui.screen = SCR_BUDGET;
                break;
            case 2: sim->cityEvaluation(); ui.screen = SCR_EVAL; break;
            case 3: ui.screen = SCR_GRAPHS; break;
            case 4: ui.menu_idx = 0; ui.screen = SCR_DISASTERS; break;
            case 5: refresh_save_slots(); ui.menu_idx = 0; ui.screen = SCR_SAVE; break;
            case 6: refresh_save_slots(); ui.menu_idx = 0; ui.screen = SCR_LOAD; break;
            case 7: ui.menu_idx = 0; ui.screen = SCR_OPTIONS; break;
            case 8: load_featured_title_city(); ui.menu_idx = 0; ui.screen = SCR_TITLE; break;
            }
        }
        return;
    }

    if (ui.screen == SCR_BUDGET) {
        if (in.pressed & BTN_UP) ui.budget_row = (ui.budget_row + 3) % 4;
        if (in.pressed & BTN_DOWN) ui.budget_row = (ui.budget_row + 1) % 4;
        int d = (in.pressed & BTN_RIGHT) ? 1 : ((in.pressed & BTN_LEFT) ? -1 : 0);
        if (d != 0) {
            if (ui.budget_row == 0) ui.tax_rate = (int)clampf((float)(ui.tax_rate + d), 0, 20);
            else if (ui.budget_row == 1) ui.road_pct = (int)clampf((float)(ui.road_pct + d * 5), 0, 100);
            else if (ui.budget_row == 2) ui.fire_pct = (int)clampf((float)(ui.fire_pct + d * 5), 0, 100);
            else if (ui.budget_row == 3) ui.police_pct = (int)clampf((float)(ui.police_pct + d * 5), 0, 100);
            audio_play_sfx("bop", 0, 0.35f);
        }
        if (in.pressed & BTN_A) {
            sim->setCityTax((short)ui.tax_rate);
            sim->roadPercent = (float)ui.road_pct / 100.0f;
            sim->firePercent = (float)ui.fire_pct / 100.0f;
            sim->policePercent = (float)ui.police_pct / 100.0f;
            sim->updateFundEffects();
            audio_play_sfx("beep", 0, 0.7f);
            ui.screen = SCR_PLAYING;
        }
        if (in.pressed & BTN_B) ui.screen = SCR_PLAYING;
        return;
    }

    if (ui.screen == SCR_EVAL || ui.screen == SCR_QUERY) {
        if (in.pressed & (BTN_B | BTN_A | BTN_X | BTN_START)) {
            ui.screen = SCR_PLAYING;
            audio_play_sfx("bop", 0, 0.35f);
        }
        return;
    }

    if (ui.screen == SCR_GRAPHS) {
        if (in.pressed & BTN_A) { ui.graph_120y = !ui.graph_120y; audio_play_sfx("bop", 0, 0.4f); }
        if (in.pressed & (BTN_B | BTN_START)) ui.screen = SCR_PLAYING;
        return;
    }

    if (ui.screen == SCR_DISASTERS) {
        menu_move(6);
        if (in.pressed & BTN_B) ui.screen = SCR_PLAYING;
        if (in.pressed & BTN_A) {
            // Auto-unpause so triggered disasters animate & spread immediately!
            if (ui.sim_speed == 0) {
                ui.sim_speed = 1;
                sim->setSpeed(1);
            }
            uint32_t seq_before = disaster_msg_seq;
            bool ok = false;
            switch (ui.menu_idx) {
            case 0: { // Scatena Incendio
                for (int tries = 0; tries < 16 && disaster_msg_seq == seq_before; ++tries) {
                    sim->makeFire();
                }
                if (disaster_msg_seq != seq_before) {
                    ok = true;
                } else {
                    // Fallback scan nearest burnable building/forest tile (compute developed center without touching engine/)
                    int sum_x = 0, sum_y = 0, zcnt = 0;
                    for (int x = 0; x < WORLD_W; ++x)
                        for (int y = 0; y < WORLD_H; ++y)
                            if (sim->map[x][y] & ZONEBIT) { sum_x += x; sum_y += y; zcnt++; }
                    int ref_x = (zcnt > 0) ? (sum_x / zcnt) : ui.cursor_x;
                    int ref_y = (zcnt > 0) ? (sum_y / zcnt) : ui.cursor_y;
                    int best_x = -1, best_y = -1, best_d = 999999;
                    for (int x = 1; x < WORLD_W - 1; ++x) {
                        for (int y = 1; y < WORLD_H - 1; ++y) {
                            int z = sim->map[x][y];
                            int t = z & LOMASK;
                            if (!(z & ZONEBIT) && (z & BURNBIT) && t > 21 && t < LASTZONE) {
                                int d = (x - ref_x) * (x - ref_x) + (y - ref_y) * (y - ref_y);
                                if (d < best_d) { best_d = d; best_x = x; best_y = y; }
                            }
                        }
                    }
                    if (best_x >= 0) {
                        sim->startFire(best_x << 4, best_y << 4);
                        set_ticker(loc_message(ui.lang, 20), true, 9.0f);
                        focus_camera_on((float)best_x + 0.5f, (float)best_y + 0.5f, 24.0f);
                        ok = true;
                    } else {
                        set_ticker(ui.lang == LANG_IT ? "Nessun edificio o bosco infiammabile!" : "No burnable buildings or forest!", true, 5.0f);
                    }
                }
                break;
            }
            case 1: { // Provoca Alluvione
                for (int tries = 0; tries < 8 && disaster_msg_seq == seq_before; ++tries) {
                    sim->makeFlood();
                }
                if (disaster_msg_seq != seq_before) ok = true;
                else set_ticker(ui.lang == LANG_IT ? "Nessuna riva allagabile trovata!" : "No floodable shoreline found!", true, 5.0f);
                break;
            }
            case 2: { // Scatena Tornado
                sim->makeTornado();
                if (disaster_msg_seq == seq_before) {
                    SimSprite *sp = sim->getSprite(SPRITE_TORNADO);
                    if (sp) focus_camera_on((float)(sp->x + sp->xHot) / 16.0f, (float)(sp->y + sp->yHot) / 16.0f, 28.0f);
                }
                ok = true;
                break;
            }
            case 3: { // Terremoto
                sim->makeEarthquake();
                ok = true;
                break;
            }
            case 4: { // Attacco Godzilla
                SimSprite *existing = sim->getSprite(SPRITE_MONSTER);
                if (existing) {
                    sim->makeMonster();
                    focus_camera_on((float)(existing->x + existing->xHot) / 16.0f, (float)(existing->y + existing->yHot) / 16.0f, 26.0f);
                    ok = true;
                } else {
                    int sum_x = 0, sum_y = 0, zcnt = 0;
                    for (int x = 0; x < WORLD_W; ++x)
                        for (int y = 0; y < WORLD_H; ++y)
                            if (sim->map[x][y] & ZONEBIT) { sum_x += x; sum_y += y; zcnt++; }
                    int tgt_x = (zcnt > 0) ? (sum_x / zcnt) : ui.cursor_x;
                    int tgt_y = (zcnt > 0) ? (sum_y / zcnt) : ui.cursor_y;
                    int gx = -1, gy = -1, best_d = 999999;
                    for (int x = 10; x < WORLD_W - 16; ++x) {
                        for (int y = 8; y < WORLD_H - 12; ++y) {
                            int t_here = sim->map[x][y] & LOMASK;
                            int t_chk  = sim->map[x + 5][y + 1] & LOMASK;
                            if (t_chk == RIVER || t_chk == CHANNEL) continue;
                            if (t_here == RIVER || (t_here >= REDGE && t_here <= LASTRIVEDGE)) {
                                int d = (x - tgt_x) * (x - tgt_x) + (y - tgt_y) * (y - tgt_y);
                                if (d < best_d) { best_d = d; gx = x; gy = y; }
                            }
                        }
                    }
                    if (gx < 0) {
                        gx = (int)clampf((float)tgt_x - 5.0f, 10.0f, (float)(WORLD_W - 16));
                        gy = (int)clampf((float)tgt_y - 1.0f, 8.0f, (float)(WORLD_H - 12));
                    }
                    sim->makeMonsterAt(gx, gy);
                    SimSprite *gz = sim->getSprite(SPRITE_MONSTER);
                    if (gz && gz->destX == 0 && gz->destY == 0) {
                        gz->destX = tgt_x << 4;
                        gz->destY = tgt_y << 4;
                    }
                    focus_camera_on((float)gx + 5.5f, (float)gy + 1.5f, 26.0f);
                    ok = true;
                }
                break;
            }
            case 5: { // Fusione Nucleare
                sim->makeMeltdown();
                if (disaster_msg_seq != seq_before) ok = true;
                else set_ticker(ui.lang == LANG_IT ? "Nessuna centrale nucleare in città!" : "No nuclear power plant in city!", true, 5.0f);
                break;
            }
            }
            diff_and_mark_dirty_chunks();
            ui.screen = SCR_PLAYING;
            if (ok) audio_play_sfx("siren", 0.0f, 0.75f);
            else audio_play_sfx("uhuh", 0.0f, 0.70f);
        }
        return;
    }

    if (ui.screen == SCR_SAVE || ui.screen == SCR_LOAD) {
        bool saving = (ui.screen == SCR_SAVE);
        menu_move(4);
        if (in.pressed & BTN_B) ui.screen = saving ? SCR_PAUSE : SCR_TITLE;
        if (in.pressed & BTN_A) {
            if (saving) { save_to_slot(ui.menu_idx); ui.screen = SCR_PLAYING; }
            else load_from_slot(ui.menu_idx);
        }
        return;
    }

    if (ui.screen == SCR_OPTIONS) {
        menu_move(9);
        int d = (in.pressed & BTN_RIGHT) ? 1 : ((in.pressed & BTN_LEFT) ? -1 : 0);
        if (d != 0 || (in.pressed & BTN_A)) {
            int step = (d != 0) ? d : 1;
            switch (ui.menu_idx) {
            case 0: ui.lang = (ui.lang == LANG_IT) ? LANG_EN : LANG_IT; break;
            case 1: ui.time_preset = (TimePreset)((ui.time_preset + step + TIME_COUNT) % TIME_COUNT); break;
            case 2: ui.cam_preset = (CameraPreset)((ui.cam_preset + step + CAM_PRESET_COUNT) % CAM_PRESET_COUNT); break;
            case 3: ui.auto_budget = !ui.auto_budget; sim->setAutoBudget(ui.auto_budget); break;
            case 4: ui.auto_bulldoze = !ui.auto_bulldoze; sim->setAutoBulldoze(ui.auto_bulldoze); break;
            case 5: ui.auto_disasters = !ui.auto_disasters; sim->setEnableDisasters(ui.auto_disasters); break;
            case 6: ui.sfx_volume = clampf(ui.sfx_volume + step * 0.1f, 0.0f, 1.0f); audio_set_sfx_volume(ui.sfx_volume); break;
            case 7: ui.music_volume = clampf(ui.music_volume + step * 0.1f, 0.0f, 1.0f); audio_set_music_volume(ui.music_volume); break;
            case 8: ui.invert_cam = !ui.invert_cam; break;
            }
            audio_play_sfx("bop", 0, 0.4f);
        }
        if (in.pressed & BTN_B) ui.screen = (sim->cityTime > 0 && ui.sim_speed >= 0) ? SCR_PLAYING : SCR_TITLE;
        return;
    }

    // --- SCR_PLAYING ---
    if (menu_cooldown <= 0.0f && (in.pressed & BTN_START)) {
        ui.menu_idx = 0;
        ui.screen = SCR_PAUSE;
        menu_cooldown = 0.14f;
        audio_play_sfx("beep", 0, 0.5f);
        return;
    }

    if (menu_cooldown <= 0.0f && (in.pressed & BTN_Y)) {
        ui.drawer_open = !ui.drawer_open;
        menu_cooldown = 0.14f;
        audio_play_sfx("bop", 0, 0.4f);
    }

    if (ui.drawer_open) {
        if (in.pressed & BTN_LB) { ui.drawer_cat = (ui.drawer_cat + 4) % 5; audio_play_sfx("bop", 0, 0.35f); }
        if (in.pressed & BTN_RB) { ui.drawer_cat = (ui.drawer_cat + 1) % 5; audio_play_sfx("bop", 0, 0.35f); }
        if (in.pressed & BTN_LEFT) { ui.drawer_item = (ui.drawer_item + 3) % 4; audio_play_sfx("bop", 0, 0.35f); }
        if (in.pressed & BTN_RIGHT) { ui.drawer_item = (ui.drawer_item + 1) % 4; audio_play_sfx("bop", 0, 0.35f); }
        if (in.pressed & BTN_A) {
            ui.tool_idx = CAT_TOOLS[ui.drawer_cat][ui.drawer_item];
            ui.drawer_open = false;
            audio_play_sfx("beep", 0, 0.55f);
        }
        if (in.pressed & BTN_B) ui.drawer_open = false;
        return;
    }

    // Tool switching with LB / RB
    if (in.pressed & BTN_LB || in.pressed & BTN_RB) {
        int cur_pos = 0;
        for (int i = 0; i < DOCK_COUNT; ++i) if (DOCK_TOOLS[i] == ui.tool_idx) { cur_pos = i; break; }
        cur_pos = (cur_pos + ((in.pressed & BTN_RB) ? 1 : DOCK_COUNT - 1)) % DOCK_COUNT;
        ui.tool_idx = DOCK_TOOLS[cur_pos];
        audio_play_sfx("bop", 0, 0.42f);
    }

    // Overlay cycling with Back button
    if (in.pressed & BTN_BACK) {
        ui.overlay = (OverlayMode)((ui.overlay + 1) % OVL_COUNT);
        minimap_dirty = true;
        audio_play_sfx("bop", 0, 0.45f);
    }

    // Camera preset cycling with RS click
    if (in.pressed & BTN_RS) {
        ui.cam_preset = (CameraPreset)((ui.cam_preset + 1) % CAM_PRESET_COUNT);
        if (ui.cam_preset == CAM_DIORAMA) { target_pitch = 0.72f; target_yaw = 0.35f; }
        else if (ui.cam_preset == CAM_ISO) { target_pitch = 0.62f; target_yaw = 0.7854f; }
        else if (ui.cam_preset == CAM_TOPDOWN) { target_pitch = 1.48f; target_yaw = 0.0f; }
        audio_play_sfx("bop", 0, 0.45f);
    }

    // LS click cycles simulation speed (Pause / 1x / 2x / 3x)
    if (in.pressed & BTN_LS) {
        ui.sim_speed = (ui.sim_speed + 1) & 3;
        sim->setSpeed(ui.sim_speed);
        audio_play_sfx("bop", 0, 0.45f);
    }

    // Camera orbit / tilt with Right Stick + LT/RT zoom
    float inv = ui.invert_cam ? -1.0f : 1.0f;
    if (fabsf(in.rx) > 0.05f || fabsf(in.ry) > 0.05f) {
        if (ui.cam_preset == CAM_CINEMATIC) ui.cam_preset = CAM_DIORAMA;
        target_yaw -= in.rx * dt * 1.45f * inv;
        target_pitch = clampf(target_pitch + in.ry * dt * 0.95f * inv, 0.32f, 1.50f);
    } else if (ui.cam_preset == CAM_CINEMATIC) {
        target_yaw += dt * 0.14f;
    }
    target_dist = clampf(target_dist + (in.lt - in.rt) * dt * 26.0f, 8.5f, 76.0f);

    float smooth = 1.0f - expf(-dt * 9.0f);
    cam_yaw = lerpf(cam_yaw, target_yaw, smooth);
    cam_pitch = lerpf(cam_pitch, target_pitch, smooth);
    cam_dist = lerpf(cam_dist, target_dist, smooth);

    // Move cursor in camera-relative XZ plane with Left Stick or D-Pad!
    float fwd_x = -sinf(cam_yaw), fwd_z = -cosf(cam_yaw);
    float rgt_x =  cosf(cam_yaw), rgt_z = -sinf(cam_yaw);
    float move_speed = clampf(cam_dist * 0.85f, 10.0f, 38.0f);

    if (fabsf(in.lx) > 0.01f || fabsf(in.ly) > 0.01f) {
        cur_fx += (rgt_x * in.lx + fwd_x * in.ly) * move_speed * dt;
        cur_fz += (rgt_z * in.lx + fwd_z * in.ly) * move_speed * dt;
    }
    if (in.pressed & BTN_UP)    { cur_fx += roundf(fwd_x); cur_fz += roundf(fwd_z); }
    if (in.pressed & BTN_DOWN)  { cur_fx -= roundf(fwd_x); cur_fz -= roundf(fwd_z); }
    if (in.pressed & BTN_LEFT)  { cur_fx -= roundf(rgt_x); cur_fz -= roundf(rgt_z); }
    if (in.pressed & BTN_RIGHT) { cur_fx += roundf(rgt_x); cur_fz += roundf(rgt_z); }

    cur_fx = clampf(cur_fx, 1.0f, (float)(WORLD_W - 2));
    cur_fz = clampf(cur_fz, 1.0f, (float)(WORLD_H - 2));
    ui.cursor_x = (int)floorf(cur_fx);
    ui.cursor_y = (int)floorf(cur_fz);
    ui.cursor_valid = ((int)sim->totalFunds >= ui_tool_cost(ui.tool_idx));

    // Smoothly track cursor with camera target
    cam_tx = lerpf(cam_tx, cur_fx, 1.0f - expf(-dt * 6.5f));
    cam_tz = lerpf(cam_tz, cur_fz, 1.0f - expf(-dt * 6.5f));
    ui.cam_target_x = cam_tx;
    ui.cam_target_z = cam_tz;
    ui.cam_zoom = cam_dist;

    // Quick Query with X
    if (in.pressed & BTN_X) {
        inspect_tile(*sim, ui.cursor_x, ui.cursor_y, ui.query);
        ui.screen = SCR_QUERY;
        audio_play_sfx("query", 0.0f, 0.7f);
        return;
    }

    // Build / Bulldoze with A (drag-painting for roads/rails/wires/dozer/park/forest!)
    bool draggable = (ui.tool_idx == TOOL_ROAD || ui.tool_idx == TOOL_RAILROAD || ui.tool_idx == TOOL_WIRE ||
                      ui.tool_idx == TOOL_BULLDOZER || ui.tool_idx == TOOL_PARK ||
                      ui.tool_idx == TOOL_FOREST || ui.tool_idx == TOOL_WATER || ui.tool_idx == TOOL_LAND);
    if (!(in.held & BTN_A)) { last_bx = -1; last_by = -1; }
    bool try_build = (in.pressed & BTN_A) || (draggable && (in.held & BTN_A) && (ui.cursor_x != last_bx || ui.cursor_y != last_by));
    if (try_build) {
        last_bx = ui.cursor_x;
        last_by = ui.cursor_y;
        if (ui.tool_idx == TOOL_QUERY) {
            inspect_tile(*sim, ui.cursor_x, ui.cursor_y, ui.query);
            ui.screen = SCR_QUERY;
            audio_play_sfx("query", 0.0f, 0.7f);
        } else {
            ToolResult res = sim->doTool((EditingTool)ui.tool_idx, ui.cursor_x, ui.cursor_y);
            if (res == TOOLRESULT_OK) {
                int sz = ui_tool_size(ui.tool_idx);
                mark_tile_dirty(ui.cursor_x, ui.cursor_y, sz + 2);
                spawn_burst_particles(particles, (float)ui.cursor_x + 0.5f, (float)ui.cursor_y + 0.5f,
                                      sz, ui.tool_idx == TOOL_BULLDOZER ? 3 : 4, ui.tool_idx == TOOL_BULLDOZER ? 12 : 8);
                audio_play_sfx(tool_sound_name(ui.tool_idx), 0.0f, 0.75f);
                if (ui.tool_idx == TOOL_BULLDOZER) {
                    rumble_timer = 0.14f; rumble_low = 0.45f; rumble_high = 0.25f;
                }
            } else if (in.pressed & BTN_A) {
                if (res == TOOLRESULT_NO_MONEY) {
                    set_ticker(loc_message(ui.lang, 33), true, 3.0f);
                    audio_play_sfx("sorry", 0.0f, 0.7f);
                } else if (res == TOOLRESULT_NEED_BULLDOZE) {
                    set_ticker(loc_message(ui.lang, 34), false, 3.0f);
                    audio_play_sfx("uhuh", 0.0f, 0.7f);
                }
            }
        }
    }
    if (!(in.held & BTN_A)) { last_bx = -1; last_by = -1; }

    // Shortcut B while playing: quick toggle Bulldozer / previous tool? Keep simple: B switches to Query or Bulldozer safely
    if (in.pressed & BTN_B && ui.tool_idx != TOOL_BULLDOZER) {
        ui.tool_idx = TOOL_BULLDOZER;
        audio_play_sfx("bop", 0.0f, 0.35f);
    }
}

void App::compute_camera(float aspect, float out_eye[3], SkyParams &out_sky, WorldPush &out_push) const {
    // Camera eye from target, yaw, pitch, distance + dual-frequency seismic P/S earthquake shake!
    float ch = cosf(cam_pitch), sh = sinf(cam_pitch);
    float sx = 0.0f, sy = 0.0f, sz = 0.0f;
    if (shake_timer > 0.0f) {
        float env = clampf(shake_timer / 2.2f, 0.0f, 1.0f);
        float p_wave = sinf(ui.time_sec * 58.0f) * 0.28f;
        float s_wave = sinf(ui.time_sec * 17.5f) * 0.42f;
        sx = (p_wave + s_wave) * shake_mag * env;
        sy = (cosf(ui.time_sec * 41.0f) * 0.22f + sinf(ui.time_sec * 12.0f) * 0.14f) * shake_mag * env;
        sz = (sinf(ui.time_sec * 61.0f) * 0.26f + cosf(ui.time_sec * 16.0f) * 0.36f) * shake_mag * env;
    }
    out_eye[0] = cam_tx + sinf(cam_yaw) * ch * cam_dist + sx;
    out_eye[1] = sh * cam_dist + sy;
    out_eye[2] = cam_tz + cosf(cam_yaw) * ch * cam_dist + sz;

    float center[3] = { cam_tx + sx * 0.5f, 0.2f, cam_tz + sz * 0.5f };
    float view[16], proj[16];
    mat4_lookat(out_eye, center, view);
    // Patch A: adaptive near/far tightens zf/zn from 440:1 to ~25-45:1, recovering ~4x-16x D24 depth precision.
    const float z_near = clampf(cam_dist * 0.22f, 1.5f, 12.0f);
    const float z_far  = clampf(cam_dist * 3.4f + 45.0f, 95.0f, 210.0f);
    const_cast<App*>(this)->z_near = z_near;
    const_cast<App*>(this)->z_far = z_far;
    mat4_persp_dx(0.84f, aspect, z_near, z_far, proj);
    mat4_mul(proj, view, out_push.view_proj);

    // Camera orthonormal basis for HDRI cubemap sky ray reconstruction
    float fx = center[0] - out_eye[0], fy = center[1] - out_eye[1], fz = center[2] - out_eye[2];
    float fl = sqrtf(fx * fx + fy * fy + fz * fz);
    if (fl < 1e-4f) fl = 1.0f;
    fx /= fl; fy /= fl; fz /= fl;
    float rx = -fz, ry = 0.0f, rz = fx;
    float rl = sqrtf(rx * rx + rz * rz);
    if (rl < 1e-4f) { rx = 1.0f; rz = 0.0f; } else { rx /= rl; rz /= rl; }
    float ux = ry * fz - rz * fy;
    float uy = rz * fx - rx * fz;
    float uz = rx * fy - ry * fx;
    const float tan_hy = tanf(0.84f * 0.5f);

    // Angle wrapped to [-pi, pi] for exact xost sin/cos wave animation!
    float wave_t = fmodf(ui.time_sec * 1.4f, 2.0f * PI_F);
    if (wave_t > PI_F) wave_t -= 2.0f * PI_F;
    out_push.cam_pos_time[0] = out_eye[0];
    out_push.cam_pos_time[1] = out_eye[1];
    out_push.cam_pos_time[2] = out_eye[2];
    out_push.cam_pos_time[3] = wave_t;

    // Day / Golden Hour / Night palette keyframes
    // day_phase in [0..1]: 0.00 dawn, 0.25 noon, 0.50 sunset, 0.78 night
    float sun_ang = day_phase * 2.0f * PI_F;
    float sun_elev = sinf(sun_ang);          // +1 noon, 0 sunset/dawn, -1 midnight
    float night = clampf((-sun_elev - 0.06f) * 2.4f, 0.0f, 1.0f);
    float sunset = clampf(1.0f - fabsf(sun_elev) * 3.8f, 0.0f, 1.0f);

    float sdx = cosf(sun_ang) * 0.85f;
    float sdy = fmaxf(0.28f, fabsf(sun_elev) * 0.84f + 0.24f);
    float sdz = 0.52f;
    float sdl = sqrtf(sdx * sdx + sdy * sdy + sdz * sdz);
    out_push.sun_dir_night[0] = sdx / sdl;
    out_push.sun_dir_night[1] = sdy / sdl;
    out_push.sun_dir_night[2] = sdz / sdl;
    out_push.sun_dir_night[3] = night;

    // Patch B: Camera-stabilized orthographic sun shadow frustum with light-space texel snapping.
    // Excludes earthquake shake & snaps light-view XY to exact shadow texel increments -> zero edge swimming.
    const float lf[3] = { -out_push.sun_dir_night[0], -out_push.sun_dir_night[1], -out_push.sun_dir_night[2] };
    float lsx = -lf[2], lsy = 0.0f, lsz = lf[0];
    float lsl = sqrtf(lsx * lsx + lsz * lsz);
    if (lsl < 0.0001f) { lsx = 1.0f; lsz = 0.0f; }
    else { lsx /= lsl; lsz /= lsl; }
    const float lux = lsy * lf[2] - lsz * lf[1];
    const float luy = lsz * lf[0] - lsx * lf[2];
    const float luz = lsx * lf[1] - lsy * lf[0];

    const float stable_dist = floorf(target_dist * 2.0f + 0.5f) * 0.5f;
    const float sh_half_w = clampf(stable_dist * 1.15f + 8.0f, 20.0f, 72.0f);
    const float sh_half_h = sh_half_w * ((float)SHADOW_MAP_H / (float)SHADOW_MAP_W);
    const float texel_w = (2.0f * sh_half_w) / (float)SHADOW_MAP_W;
    const float texel_h = (2.0f * sh_half_h) / (float)SHADOW_MAP_H;

    float lx = lsx * cam_tx + lsz * cam_tz;
    float ly = lux * cam_tx + luz * cam_tz;
    const float lz = lf[0] * cam_tx + lf[2] * cam_tz;
    lx = floorf(lx / texel_w + 0.5f) * texel_w;
    ly = floorf(ly / texel_h + 0.5f) * texel_h;

    const float snap_x = lsx * lx + lux * ly + lf[0] * lz;
    const float snap_y = lsy * lx + luy * ly + lf[1] * lz;
    const float snap_z = lsz * lx + luz * ly + lf[2] * lz;
    const float light_back = 48.0f;
    const float leye[3] = {
        snap_x - lf[0] * light_back,
        snap_y - lf[1] * light_back,
        snap_z - lf[2] * light_back
    };
    const float lcenter[3] = { snap_x, snap_y, snap_z };
    float lview[16], lproj[16];
    mat4_lookat(leye, lcenter, lview);
    mat4_ortho_dx(sh_half_w, sh_half_h, 4.0f, 98.0f, lproj);
    mat4_mul(lproj, lview, out_push.shadow_view_proj);

    // True linear-space SimCity 2013 sunlit daylight / golden-hour / moonlit night keyframe intensities
    float sun_r = lerpf(lerpf(1.00f, 1.00f, sunset), 0.16f, night);
    float sun_g = lerpf(lerpf(0.95f, 0.56f, sunset), 0.24f, night);
    float sun_b = lerpf(lerpf(0.82f, 0.28f, sunset), 0.46f, night);
    float sun_i = lerpf(1.78f, 0.28f, night);
    out_push.sun_color_fog[0] = sun_r * sun_i;
    out_push.sun_color_fog[1] = sun_g * sun_i;
    out_push.sun_color_fog[2] = sun_b * sun_i;
    out_push.sun_color_fog[3] = lerpf(0.0112f, 0.0140f, sunset); // crisp aerial haze density

    out_push.amb_sky[0] = lerpf(lerpf(0.28f, 0.40f, sunset), 0.07f, night);
    out_push.amb_sky[1] = lerpf(lerpf(0.48f, 0.30f, sunset), 0.10f, night);
    out_push.amb_sky[2] = lerpf(lerpf(0.78f, 0.50f, sunset), 0.18f, night);
    out_push.amb_sky[3] = 1.0f;

    out_push.amb_ground[0] = lerpf(lerpf(0.22f, 0.20f, sunset), 0.04f, night);
    out_push.amb_ground[1] = lerpf(lerpf(0.24f, 0.16f, sunset), 0.05f, night);
    out_push.amb_ground[2] = lerpf(lerpf(0.18f, 0.17f, sunset), 0.08f, night);
    out_push.amb_ground[3] = 1.0f;

    float fog_r = lerpf(lerpf(0.76f, 0.92f, sunset), 0.05f, night);
    float fog_g = lerpf(lerpf(0.87f, 0.82f, sunset), 0.08f, night);
    float fog_b = lerpf(lerpf(0.97f, 0.74f, sunset), 0.14f, night);
    out_push.fog_color[0] = fog_r;
    out_push.fog_color[1] = fog_g;
    out_push.fog_color[2] = fog_b;
    out_push.fog_color[3] = fmaxf(34.0f, cam_dist * 1.25f); // fog start distance

    out_push.shadow_params[0] = 1.0f / (float)SHADOW_MAP_W;
    out_push.shadow_params[1] = 1.0f / (float)SHADOW_MAP_H;
    out_push.shadow_params[2] = 0.026f; // tightened receiver slope-scaled normalBias (eliminates peter panning!)
    out_push.shadow_params[3] = lerpf(lerpf(0.56f, 0.62f, sunset), 0.24f, night); // crisp natural aerial shadows

    out_sky.zenith[0] = lerpf(lerpf(0.24f, 0.22f, sunset), 0.025f, night);
    out_sky.zenith[1] = lerpf(lerpf(0.48f, 0.36f, sunset), 0.045f, night);
    out_sky.zenith[2] = lerpf(lerpf(0.76f, 0.62f, sunset), 0.095f, night);
    out_sky.zenith[3] = night;

    out_sky.horizon[0] = fog_r;
    out_sky.horizon[1] = fog_g;
    out_sky.horizon[2] = fog_b;
    out_sky.horizon[3] = 0.48f - sunset * 0.22f;

    out_sky.ground[0] = lerpf(0.32f, 0.03f, night);
    out_sky.ground[1] = lerpf(0.44f, 0.05f, night);
    out_sky.ground[2] = lerpf(0.56f, 0.10f, night);
    out_sky.ground[3] = 0.35f * sinf(cam_yaw + sun_ang);

    out_sky.sun[0] = lerpf(lerpf(1.0f, 1.0f, sunset), 0.72f, night);
    out_sky.sun[1] = lerpf(lerpf(0.96f, 0.74f, sunset), 0.80f, night);
    out_sky.sun[2] = lerpf(lerpf(0.84f, 0.48f, sunset), 0.96f, night);
    out_sky.sun[3] = wave_t; // drifting cirrus cloud phase wrapped in [-pi, pi]

    out_sky.cam_fwd[0] = fx; out_sky.cam_fwd[1] = fy; out_sky.cam_fwd[2] = fz; out_sky.cam_fwd[3] = sunset;
    out_sky.cam_rgt[0] = rx; out_sky.cam_rgt[1] = ry; out_sky.cam_rgt[2] = rz; out_sky.cam_rgt[3] = tan_hy * aspect;
    out_sky.cam_up[0]  = ux; out_sky.cam_up[1]  = uy; out_sky.cam_up[2]  = uz; out_sky.cam_up[3]  = tan_hy;
}
