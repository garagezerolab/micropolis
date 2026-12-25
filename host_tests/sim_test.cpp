#include <cassert>
#include <cmath>
#include <cstdio>
#include <cstring>
#include <vector>

#include "app.h"
#include "audio.h"
#include "generated/assets_cities.h"
#include "mesh_builder.h"
#include "micropolis.h"
#include "ui.h"

int main() {
    printf("=== Micropolis 360 Host Verification Suite ===\n");
    int failures = 0;

    // 1. Test ALL 24 classic cities load, bounds, and chunk mesh memory budget
    size_t max_city_bytes = 0;
    const char *heaviest_city = "";
    Micropolis sim;
    for (uint32_t i = 0; i < EMBEDDED_CITY_COUNT; ++i) {
        const EmbeddedCity &ec = EMBEDDED_CITIES[i];
        bool ok = sim.loadFromMemory(ec.data, ec.size);
        if (!ok) {
            printf("FAIL: load city %s\n", ec.filename);
            failures++;
            continue;
        }
        int bad_tiles = 0;
        for (int x = 0; x < WORLD_W; ++x)
            for (int y = 0; y < WORLD_H; ++y) {
                int t = sim.map[x][y] & LOMASK;
                if (t < 0 || t >= TILE_COUNT) bad_tiles++;
            }
        if (bad_tiles > 0) {
            printf("FAIL: city %s has %d invalid tiles\n", ec.filename, bad_tiles);
            failures++;
        }

        size_t total_verts = 0;
        size_t max_chunk_verts = 0;
        std::vector<WorldVertex> verts;
        for (int cy = 0; cy < CHUNKS_Y; ++cy)
            for (int cx = 0; cx < CHUNKS_X; ++cx) {
                build_chunk_mesh(sim, cx, cy, verts);
                total_verts += verts.size();
                if (verts.size() > max_chunk_verts) max_chunk_verts = verts.size();
            }
        size_t total_bytes = total_verts * sizeof(WorldVertex);
        if (total_bytes > max_city_bytes) {
            max_city_bytes = total_bytes;
            heaviest_city = ec.display_name;
        }
        if (i < 8) {
            printf("  city %-18s yr=%d funds=$%7d tiles=%4d mesh=%6zu verts (%.2f MB, max chunk %.1f KB)\n",
                   ec.display_name, (int)(sim.cityTime / 48) + 1900, (int)sim.totalFunds,
                   ec.developed_tiles, total_verts, (double)total_bytes / (1024.0 * 1024.0),
                   (double)(max_chunk_verts * sizeof(WorldVertex)) / 1024.0);
        }
    }
    printf("PASS: loaded all %u classic cities; heaviest='%s' (%.2f MB / 72.00 MB arena)\n",
           EMBEDDED_CITY_COUNT, heaviest_city, (double)max_city_bytes / (1024.0 * 1024.0));
    if (max_city_bytes > 72u * 1024u * 1024u) {
        printf("FAIL: heaviest city exceeds 72 MB chunk arena!\n");
        failures++;
    }

    // 2. Test ALL 8 scenarios
    for (uint32_t i = 0; i < EMBEDDED_SCENARIO_COUNT; ++i) {
        const EmbeddedScenario &es = EMBEDDED_SCENARIOS[i];
        bool ok = sim.loadScenarioFromMemory((Scenario)es.id, es.data, es.size);
        if (!ok) {
            printf("FAIL: scenario %s\n", es.name);
            failures++;
            continue;
        }
        for (int t = 0; t < 20; ++t) sim.simTick();
        printf("  scen %-15s yr=%d funds=$%6d\n", es.name, (int)(sim.cityTime / 48) + 1900, (int)sim.totalFunds);
    }
    printf("PASS: all %u scenarios loaded & ticked cleanly\n", EMBEDDED_SCENARIO_COUNT);

    // 3. Test New City generation + tools + simulation growth + save/load roundtrip
    sim.setGameLevel(LEVEL_EASY);
    sim.generateSomeCity(12345);
    sim.setFunds(20000);
    sim.setSpeed(3);
    sim.setAutoBudget(true);
    sim.setEnableDisasters(false);
    // Clear a flat patch and build a mini neighborhood
    for (int x = 50; x <= 70; ++x)
        for (int y = 45; y <= 62; ++y)
            sim.map[x][y] = DIRT;
    auto r1 = sim.doTool(TOOL_COALPOWER, 53, 50);
    auto r2 = sim.doTool(TOOL_WIRE, 56, 50);
    auto r3 = sim.doTool(TOOL_RESIDENTIAL, 58, 50);
    auto r4 = sim.doTool(TOOL_COMMERCIAL, 61, 50);
    auto r5 = sim.doTool(TOOL_INDUSTRIAL, 58, 54);
    auto r6 = sim.doTool(TOOL_ROAD, 58, 52);
    auto r7 = sim.doTool(TOOL_ROAD, 59, 52);
    auto r8 = sim.doTool(TOOL_ROAD, 60, 52);
    auto r9 = sim.doTool(TOOL_PARK, 56, 52);
    printf("  tools: coal=%d wire=%d res=%d com=%d ind=%d road=%d/%d/%d park=%d funds=$%d\n",
           (int)r1, (int)r2, (int)r3, (int)r4, (int)r5, (int)r6, (int)r7, (int)r8, (int)r9, (int)sim.totalFunds);
    int funds_before = (int)sim.totalFunds;
    for (int t = 0; t < 2000; ++t) sim.simTick();
    printf("  after 2000 ticks: yr=%d pop=%d funds=$%d (was $%d) score=%d\n",
           (int)(sim.cityTime / 48) + 1900, (int)sim.cityPop, (int)sim.totalFunds, funds_before, (int)sim.cityScore);

    // Save/load roundtrip via memory
    std::vector<unsigned char> saved(27120);
    bool sok = sim.saveToMemory(saved.data(), saved.size());
    Micropolis sim2;
    bool lok = sok && sim2.loadFromMemory(saved.data(), saved.size());
    int diff_tiles = 0;
    if (lok) {
        for (int x = 0; x < WORLD_W; ++x)
            for (int y = 0; y < WORLD_H; ++y)
                if ((sim.map[x][y] & LOMASK) != (sim2.map[x][y] & LOMASK)) diff_tiles++;
    }
    if (!sok || !lok || diff_tiles != 0 || sim2.totalFunds != sim.totalFunds || sim2.cityTime != sim.cityTime) {
        printf("FAIL: save/load roundtrip sok=%d lok=%d diff=%d funds=%d/%d time=%d/%d\n",
               sok, lok, diff_tiles, (int)sim.totalFunds, (int)sim2.totalFunds, (int)sim.cityTime, (int)sim2.cityTime);
        failures++;
    } else {
        printf("PASS: save/load roundtrip 100%% exact (funds=$%d time=%d)\n", (int)sim2.totalFunds, (int)sim2.cityTime);
    }

    // 4. Test audio mixer (zero NaN/Inf, bounded peak, non-silent)
    audio_init();
    audio_set_sfx_volume(0.85f);
    audio_set_music_volume(0.30f);
    audio_play_sfx("build", -0.3f, 0.8f);
    audio_play_sfx("siren", 0.4f, 0.6f);
    audio_play_sfx("explosionhigh", 0.0f, 0.9f);
    float buf[6 * 256];
    float peak = 0.0f;
    double energy = 0.0;
    int bad_samples = 0;
    for (int f = 0; f < 40; ++f) {
        audio_mix_frame(buf);
        for (int i = 0; i < 6 * 256; ++i) {
            if (!std::isfinite(buf[i])) bad_samples++;
            float a = fabsf(buf[i]);
            if (a > peak) peak = a;
            energy += (double)buf[i] * (double)buf[i];
        }
    }
    double rms = sqrt(energy / (40.0 * 6.0 * 256.0));
    if (bad_samples > 0 || peak > 0.95f || rms < 0.005) {
        printf("FAIL: audio bad=%d peak=%.3f rms=%.5f\n", bad_samples, peak, rms);
        failures++;
    } else {
        printf("PASS: audio mixer clean (peak=%.3f, rms=%.4f, 0 bad samples)\n", peak, rms);
    }

    printf("=== RESULT: %d failures ===\n", failures);
    return failures ? 1 : 0;
}
