//@@emit_house
static void emit_house(MeshOut &m, int x, int y, int t) {
    float cx = (float)x + 0.5f, cz = (float)y + 0.5f;
    float h_pick = tile_rand01(x, y, 7);
    int tier = t - HOUSE; // 0..11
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
               0.01f, 0.34f, 0.66f, 0.30f, 1.0f, MAT_MATTE, CELL_GRASS);
    m.top_rect(cx - 0.06f, cz + bd + 0.08f, cx + 0.06f, (float)y + 0.96f, 0.013f,
               0.74f, 0.72f, 0.68f, 1.0f, MAT_MATTE, CELL_WHITE);
    m.box(cx - bw, 0.01f, cz - bd, cx + bw, bh, cz + bd,
          WALLS[wc][0], WALLS[wc][1], WALLS[wc][2],
          WALLS[wc][0], WALLS[wc][1], WALLS[wc][2],
          CELL_WIN_RES, MAT_WINDOW, CELL_WHITE, MAT_MATTE, 0.5f, 0.5f, 1.0f, false);
    m.gable_roof(cx - bw - 0.04f, cz - bd - 0.04f, cx + bw + 0.04f, cz + bd + 0.04f,
                 bh, bh + 0.28f, axis, ROOFS[rc][0], ROOFS[rc][1], ROOFS[rc][2],
                 WALLS[wc][0], WALLS[wc][1], WALLS[wc][2], CELL_SHINGLE);
    int dc = (int)(tile_rand01(x, y, 13) * 3.99f);
    m.house_details(cx, cz, bw, bd, bh, 0.28f, axis, DOORS[dc][0], DOORS[dc][1], DOORS[dc][2]);
    // Low picket fence along the street with a gap for the walkway
    m.sbox((float)x + 0.06f, 0.01f, (float)y + 0.93f, cx - 0.10f, 0.08f, (float)y + 0.95f, 0.94f, 0.94f, 0.92f);
    m.sbox(cx + 0.10f, 0.01f, (float)y + 0.93f, (float)x + 0.94f, 0.08f, (float)y + 0.95f, 0.94f, 0.94f, 0.92f);
    // Small garden bush
    m.round_tree(cx + (axis ? -0.34f : 0.34f), cz + 0.30f, 0.38f, h_pick);
}

//@@emit_residential_3x3
static void emit_residential_3x3(MeshOut &m, int x, int y, int t) {
    float cx = (float)x + 0.5f, cz = (float)y + 0.5f;
    int idx = (t - RZB) / 9; // 0..15 (value*4 + den)
    int val = idx / 4;       // 0..3
    int den = idx % 4;       // 0..3
    float h = tile_rand01(x, y, 21);

    // Courtyard slab
    m.top_rect(cx - 1.44f, cz - 1.44f, cx + 1.44f, cz + 1.44f, 0.015f,
               0.35f, 0.63f, 0.32f, 1.0f, MAT_MATTE, CELL_GRASS);
    m.top_rect(cx - 1.24f, cz - 1.24f, cx + 1.24f, cz + 1.24f, 0.022f,
               0.78f, 0.77f, 0.74f, 1.0f, MAT_MATTE, CELL_WHITE);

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
        // Penthouse setback
        m.box(cx - 0.54f, bh, cz - 0.50f, cx + 0.54f, bh + 0.55f, cz + 0.50f,
              wr * 1.02f, wg * 1.02f, wb * 1.02f, 0.42f, 0.50f, 0.58f, CELL_WIN_APT, MAT_WINDOW, CELL_WHITE, MAT_MATTE, 1.0f, 1.0f);
        m.cornice(cx - 0.54f, cz - 0.50f, cx + 0.54f, cz + 0.50f, bh + 0.52f, 0.035f, 0.04f, 0.88f, 0.86f, 0.82f);
        m.hvac(cx - 0.66f, cz - 0.62f, bh, 0.8f);
        m.hvac(cx + 0.66f, cz + 0.62f, bh, 0.8f);
        if (den == 2) m.water_tank(cx + 0.66f, cz - 0.60f, bh, 1.0f);
        if (den >= 3 && val >= 2) {
            m.sbox(cx - 0.24f, bh + 0.55f, cz - 0.24f, cx + 0.24f, bh + 0.72f, cz + 0.24f, 0.96f, 0.92f, 0.78f, MAT_EMISSIVE);
        }
        if (den >= 3) {
            m.sbox(cx - 0.015f, bh + 0.55f, cz - 0.015f, cx + 0.015f, bh + 1.15f, cz + 0.015f, 0.78f, 0.80f, 0.84f);
            m.sbox(cx - 0.035f, bh + 1.12f, cz - 0.035f, cx + 0.035f, bh + 1.18f, cz + 0.035f, 1.0f, 0.25f, 0.20f, MAT_EMISSIVE);
        }
    }
}

//@@emit_commercial_3x3
static void emit_commercial_3x3(MeshOut &m, int x, int y, int t) {
    float cx = (float)x + 0.5f, cz = (float)y + 0.5f;
    int idx = (t - CZB) / 9; // 0..19
    int val = idx / 5;       // 0..3
    int den = idx % 5;       // 0..4
    float h = tile_rand01(x, y, 41);

    // Sleek urban plaza with paving inlay
    m.top_rect(cx - 1.46f, cz - 1.46f, cx + 1.46f, cz + 1.46f, 0.015f,
               0.68f, 0.71f, 0.76f, 1.0f, MAT_MATTE, CELL_WHITE);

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
        // Iconic stepped glass skyscraper with piers, setback terraces, crown and beacon
        float bh = (den == 3 ? 3.2f : 4.6f) + val * 0.65f + h * 0.75f;
        // Grand lobby podium with glazing and canopy
        m.box(cx - 1.22f, 0.02f, cz - 1.22f, cx + 1.22f, 0.62f, cz + 1.22f,
              0.68f, 0.72f, 0.80f, 0.40f, 0.44f, 0.50f, CELL_WIN_COM, MAT_WINDOW, CELL_WHITE, MAT_MATTE, 1.0f, 1.0f);
        m.sbox(cx - 1.10f, 0.05f, cz + 1.22f, cx + 1.10f, 0.40f, cz + 1.245f, 0.10f, 0.16f, 0.22f);
        m.sbox(cx - 1.10f, 0.05f, cz - 1.245f, cx + 1.10f, 0.40f, cz - 1.22f, 0.10f, 0.16f, 0.22f);
        m.sbox(cx - 0.55f, 0.44f, cz + 1.22f, cx + 0.55f, 0.49f, cz + 1.52f, 0.22f, 0.26f, 0.32f);
        m.sbox(cx - 0.50f, 0.02f, cz + 1.46f, cx - 0.46f, 0.44f, cz + 1.50f, 0.82f, 0.84f, 0.86f);
        m.sbox(cx + 0.46f, 0.02f, cz + 1.46f, cx + 0.50f, 0.44f, cz + 1.50f, 0.82f, 0.84f, 0.86f);
        m.cornice(cx - 1.22f, cz - 1.22f, cx + 1.22f, cz + 1.22f, 0.60f, 0.05f, 0.04f, 0.84f, 0.86f, 0.90f);
        // Lower shaft with piers & mid-height band
        float h1 = bh * 0.66f;
        m.box(cx - 0.94f, 0.62f, cz - 0.94f, cx + 0.94f, h1, cz + 0.94f,
              gr, gg, gb, 0.40f, 0.46f, 0.54f, CELL_WIN_COM, MAT_WINDOW, CELL_WHITE, MAT_MATTE, 1.0f, 1.0f);
        m.corner_columns(cx - 0.94f, cz - 0.94f, cx + 0.94f, cz + 0.94f, 0.62f, h1, 0.09f, 0.78f, 0.80f, 0.85f);
        m.cornice(cx - 0.94f, cz - 0.94f, cx + 0.94f, cz + 0.94f, h1 * 0.5f, 0.04f, 0.035f, 0.86f, 0.88f, 0.92f);
        m.cornice(cx - 0.94f, cz - 0.94f, cx + 0.94f, cz + 0.94f, h1 - 0.05f, 0.05f, 0.05f, 0.88f, 0.90f, 0.94f);
        m.parapet(cx - 0.94f, cz - 0.94f, cx + 0.94f, cz + 0.94f, h1, 0.06f, 0.05f, 0.74f, 0.76f, 0.80f);
        // Upper setback shaft
        m.box(cx - 0.66f, h1, cz - 0.66f, cx + 0.66f, bh, cz + 0.66f,
              gr * 1.12f, gg * 1.12f, gb * 1.12f, 0.48f, 0.54f, 0.62f, CELL_WIN_COM, MAT_WINDOW, CELL_WHITE, MAT_MATTE, 1.0f, 1.0f);
        m.corner_columns(cx - 0.66f, cz - 0.66f, cx + 0.66f, cz + 0.66f, h1, bh, 0.07f, 0.80f, 0.82f, 0.88f);
        m.cornice(cx - 0.66f, cz - 0.66f, cx + 0.66f, cz + 0.66f, bh - 0.05f, 0.05f, 0.05f, 0.90f, 0.92f, 0.96f);
        m.hvac(cx - 0.80f, cz + 0.76f, h1, 0.8f);
        m.hvac(cx + 0.80f, cz - 0.76f, h1, 0.8f);
        // Glass crown + lit band + spire + red aviation beacon
        m.box(cx - 0.42f, bh, cz - 0.42f, cx + 0.42f, bh + 0.48f, cz + 0.42f,
              gr * 1.20f, gg * 1.20f, gb * 1.20f, 0.85f, 0.92f, 1.0f, CELL_WIN_COM, MAT_WINDOW, CELL_WHITE, MAT_MATTE, 1.0f, 1.0f, 1.0f, false);
        m.pyramid(cx, cz, 0.42f, 0.42f, bh + 0.48f, bh + 0.86f, 0.74f, 0.88f, 0.98f, MAT_MATTE, CELL_WHITE);
        m.sbox(cx - 0.435f, bh + 0.30f, cz - 0.435f, cx + 0.435f, bh + 0.35f, cz + 0.435f, 0.80f, 0.92f, 1.0f, MAT_EMISSIVE);
        m.sbox(cx - 0.025f, bh + 0.80f, cz - 0.025f, cx + 0.025f, bh + 1.55f, cz + 0.025f, 0.82f, 0.86f, 0.90f);
        m.sbox(cx - 0.07f, bh + 1.52f, cz - 0.07f, cx + 0.07f, bh + 1.66f, cz + 0.07f, 1.0f, 0.25f, 0.20f, MAT_EMISSIVE);
    }
}

//@@emit_industrial_3x3
static void emit_industrial_3x3(MeshOut &m, int x, int y, int t) {
    float cx = (float)x + 0.5f, cz = (float)y + 0.5f;
    int idx = (t - IZB) / 9; // 0..7
    int den = idx % 4;
    float h = tile_rand01(x, y, 57);

    // Concrete industrial apron with painted safety line
    m.top_rect(cx - 1.46f, cz - 1.46f, cx + 1.46f, cz + 1.46f, 0.015f,
               0.54f, 0.53f, 0.50f, 1.0f, MAT_MATTE, CELL_GRAVEL);
    m.top_rect(cx - 1.30f, cz + 1.26f, cx + 1.30f, cz + 1.30f, 0.02f, 0.92f, 0.78f, 0.16f, 1.0f, MAT_MATTE, CELL_WHITE);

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

//@@emit_hospital_3x3
static void emit_hospital_3x3(MeshOut &m, int x, int y) {
    float cx = (float)x + 0.5f, cz = (float)y + 0.5f;
    m.top_rect(cx - 1.44f, cz - 1.44f, cx + 1.44f, cz + 1.44f, 0.015f, 0.72f, 0.76f, 0.78f, 1.0f, MAT_MATTE, CELL_WHITE);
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

//@@emit_church_3x3
static void emit_church_3x3(MeshOut &m, int x, int y) {
    float cx = (float)x + 0.5f, cz = (float)y + 0.5f;
    m.top_rect(cx - 1.44f, cz - 1.44f, cx + 1.44f, cz + 1.44f, 0.015f, 0.34f, 0.64f, 0.32f, 1.0f, MAT_MATTE, CELL_GRASS);
    m.top_rect(cx - 0.12f, cz + 1.04f, cx + 0.12f, cz + 1.44f, 0.02f, 0.76f, 0.74f, 0.70f, 1.0f, MAT_MATTE, CELL_WHITE);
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

//@@emit_fire_station_3x3
static void emit_fire_station_3x3(MeshOut &m, int x, int y) {
    float cx = (float)x + 0.5f, cz = (float)y + 0.5f;
    m.top_rect(cx - 1.46f, cz - 1.46f, cx + 1.46f, cz + 1.46f, 0.015f, 0.64f, 0.64f, 0.66f, 1.0f, MAT_MATTE, CELL_WHITE);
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

//@@emit_police_station_3x3
static void emit_police_station_3x3(MeshOut &m, int x, int y) {
    float cx = (float)x + 0.5f, cz = (float)y + 0.5f;
    m.top_rect(cx - 1.46f, cz - 1.46f, cx + 1.46f, cz + 1.46f, 0.015f, 0.68f, 0.72f, 0.78f, 1.0f, MAT_MATTE, CELL_WHITE);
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
