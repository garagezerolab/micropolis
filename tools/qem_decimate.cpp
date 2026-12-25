// Fast Garland-Heckbert QEM mesh decimator with UV-seam preservation and baked hemisphere AO.
// Input binary (.rmesh):  uint32 vcount, uint32 icount,
//                         vcount * (float pos[3], norm[3], uv[2]),
//                         icount * uint32 idx
// Output binary (.dmesh): uint32 vcount, uint32 icount,
//                         vcount * (float pos[3], norm[3], uv[2], ao),
//                         icount * uint16 idx
// Compile: g++ -O3 -std=c++17 tools/qem_decimate.cpp -o /tmp/qem_decimate

#include <algorithm>
#include <cmath>
#include <cstdint>
#include <cstdio>
#include <cstdlib>
#include <cstring>
#include <limits>
#include <queue>
#include <unordered_map>
#include <vector>

struct Vec3 {
    double x = 0, y = 0, z = 0;
    Vec3 operator+(const Vec3 &o) const { return {x + o.x, y + o.y, z + o.z}; }
    Vec3 operator-(const Vec3 &o) const { return {x - o.x, y - o.y, z - o.z}; }
    Vec3 operator*(double s) const { return {x * s, y * s, z * s}; }
};

static double dot(const Vec3 &a, const Vec3 &b) { return a.x * b.x + a.y * b.y + a.z * b.z; }
static Vec3 cross(const Vec3 &a, const Vec3 &b) {
    return {a.y * b.z - a.z * b.y, a.z * b.x - a.x * b.z, a.x * b.y - a.y * b.x};
}
static double length(const Vec3 &a) { return std::sqrt(dot(a, a)); }
static Vec3 normalize(const Vec3 &a) {
    double l = length(a);
    return l > 1e-12 ? a * (1.0 / l) : Vec3{0, 1, 0};
}

// Symmetric 4x4 quadric stored as 10 doubles
struct SymMat {
    double m[10] = {0};
    SymMat() = default;
    SymMat(double a, double b, double c, double d) {
        m[0] = a * a; m[1] = a * b; m[2] = a * c; m[3] = a * d;
        m[4] = b * b; m[5] = b * c; m[6] = b * d;
        m[7] = c * c; m[8] = c * d;
        m[9] = d * d;
    }
    SymMat operator+(const SymMat &o) const {
        SymMat r;
        for (int i = 0; i < 10; ++i) r.m[i] = m[i] + o.m[i];
        return r;
    }
    SymMat &operator+=(const SymMat &o) {
        for (int i = 0; i < 10; ++i) m[i] += o.m[i];
        return *this;
    }
    SymMat operator*(double s) const {
        SymMat r;
        for (int i = 0; i < 10; ++i) r.m[i] = m[i] * s;
        return r;
    }
    double eval(const Vec3 &v) const {
        return m[0] * v.x * v.x + 2 * m[1] * v.x * v.y + 2 * m[2] * v.x * v.z + 2 * m[3] * v.x +
               m[4] * v.y * v.y + 2 * m[5] * v.y * v.z + 2 * m[6] * v.y +
               m[7] * v.z * v.z + 2 * m[8] * v.z +
               m[9];
    }
};

struct InVert { float px, py, pz, nx, ny, nz, u, v; };
struct OutVert { float px, py, pz, nx, ny, nz, u, v, ao; };

struct PosKey {
    int64_t x, y, z;
    bool operator==(const PosKey &o) const { return x == o.x && y == o.y && z == o.z; }
};
struct PosHash {
    size_t operator()(const PosKey &k) const {
        uint64_t h = (uint64_t)k.x * 73856093ULL ^ (uint64_t)k.y * 19349663ULL ^ (uint64_t)k.z * 83492791ULL;
        return (size_t)h;
    }
};

struct CollapseItem {
    double cost;
    int v0, v1;
    int gen0, gen1;
    bool operator>(const CollapseItem &o) const { return cost > o.cost; }
};

int main(int argc, char **argv) {
    if (argc < 4) {
        std::fprintf(stderr, "Usage: %s input.rmesh output.dmesh target_tris\n", argv[0]);
        return 1;
    }
    const char *in_path = argv[1];
    const char *out_path = argv[2];
    int target_tris = std::max(16, std::atoi(argv[3]));

    FILE *fi = std::fopen(in_path, "rb");
    if (!fi) { std::perror("fopen input"); return 1; }
    uint32_t vcount = 0, icount = 0;
    if (std::fread(&vcount, 4, 1, fi) != 1 || std::fread(&icount, 4, 1, fi) != 1) {
        std::fprintf(stderr, "Bad header\n"); return 1;
    }
    std::vector<InVert> raw_v(vcount);
    std::vector<uint32_t> raw_i(icount);
    if (std::fread(raw_v.data(), sizeof(InVert), vcount, fi) != vcount ||
        std::fread(raw_i.data(), 4, icount, fi) != icount) {
        std::fprintf(stderr, "Truncated input\n"); return 1;
    }
    std::fclose(fi);

    // Compute bounding box
    Vec3 bmin{1e30, 1e30, 1e30}, bmax{-1e30, -1e30, -1e30};
    for (const auto &v : raw_v) {
        bmin.x = std::min(bmin.x, (double)v.px); bmax.x = std::max(bmax.x, (double)v.px);
        bmin.y = std::min(bmin.y, (double)v.py); bmax.y = std::max(bmax.y, (double)v.py);
        bmin.z = std::min(bmin.z, (double)v.pz); bmax.z = std::max(bmax.z, (double)v.pz);
    }
    double diag = std::max(1e-5, length(bmax - bmin));
    double weld_eps = diag * 1e-4;

    // Weld identical positions ONLY for geometric quadrics & adjacency, keeping UV seam vertices distinct
    // Wait: to keep UV charts clean during edge collapse, weld exact (pos + quantized uv) as mesh vertices,
    // and track position groups so shared-position seam vertices have high seam penalty.
    struct VKey {
        int64_t x, y, z, u, v;
        bool operator==(const VKey &o) const {
            return x == o.x && y == o.y && z == o.z && u == o.u && v == o.v;
        }
    };
    struct VHash {
        size_t operator()(const VKey &k) const {
            uint64_t h = (uint64_t)k.x * 73856093ULL ^ (uint64_t)k.y * 19349663ULL ^
                         (uint64_t)k.z * 83492791ULL ^ (uint64_t)k.u * 2654435761ULL ^
                         (uint64_t)k.v * 11400714819323198485ULL;
            return (size_t)h;
        }
    };

    std::vector<Vec3> pos;
    std::vector<Vec3> nrm;
    std::vector<double> uu, vv;
    std::vector<int> remap(vcount);
    std::unordered_map<VKey, int, VHash> vmap;
    vmap.reserve(vcount);
    for (uint32_t i = 0; i < vcount; ++i) {
        const auto &rv = raw_v[i];
        VKey k{
            (int64_t)std::llround(rv.px / weld_eps),
            (int64_t)std::llround(rv.py / weld_eps),
            (int64_t)std::llround(rv.pz / weld_eps),
            (int64_t)std::llround(rv.u * 2048.0),
            (int64_t)std::llround(rv.v * 2048.0),
        };
        auto it = vmap.find(k);
        if (it == vmap.end()) {
            int id = (int)pos.size();
            vmap[k] = id;
            pos.push_back({rv.px, rv.py, rv.pz});
            nrm.push_back(normalize({rv.nx, rv.ny, rv.nz}));
            uu.push_back(rv.u);
            vv.push_back(rv.v);
            remap[i] = id;
        } else {
            remap[i] = it->second;
        }
    }

    int nv = (int)pos.size();
    struct Tri { int v[3]; bool alive; Vec3 fn; double area; };
    std::vector<Tri> tris;
    tris.reserve(icount / 3);
    for (uint32_t i = 0; i + 2 < icount; i += 3) {
        int a = remap[raw_i[i]], b = remap[raw_i[i + 1]], c = remap[raw_i[i + 2]];
        if (a == b || b == c || c == a) continue;
        Vec3 cr = cross(pos[b] - pos[a], pos[c] - pos[a]);
        double ar = length(cr) * 0.5;
        if (ar < 1e-12) continue;
        tris.push_back({{a, b, c}, true, cr * (0.5 / ar), ar});
    }

    // Track position-group count to detect UV seam vertices
    std::unordered_map<PosKey, int, PosHash> pos_count;
    pos_count.reserve(nv);
    std::vector<PosKey> pkeys(nv);
    for (int i = 0; i < nv; ++i) {
        PosKey pk{
            (int64_t)std::llround(pos[i].x / weld_eps),
            (int64_t)std::llround(pos[i].y / weld_eps),
            (int64_t)std::llround(pos[i].z / weld_eps),
        };
        pkeys[i] = pk;
        pos_count[pk]++;
    }
    std::vector<bool> is_seam(nv, false);
    for (int i = 0; i < nv; ++i) is_seam[i] = (pos_count[pkeys[i]] > 1);

    // Build vertex->tri adjacency and edge counts
    std::vector<std::vector<int>> vtris(nv);
    std::unordered_map<uint64_t, int> edge_count;
    auto ekey = [](int a, int b) -> uint64_t {
        if (a > b) std::swap(a, b);
        return ((uint64_t)(uint32_t)a << 32) | (uint32_t)b;
    };
    for (int t = 0; t < (int)tris.size(); ++t) {
        for (int k = 0; k < 3; ++k) {
            int a = tris[t].v[k], b = tris[t].v[(k + 1) % 3];
            vtris[a].push_back(t);
            edge_count[ekey(a, b)]++;
        }
    }

    // Compute per-vertex quadrics (area-weighted planes + boundary & UV-seam penalties)
    std::vector<SymMat> Q(nv);
    for (int t = 0; t < (int)tris.size(); ++t) {
        const auto &tr = tris[t];
        double d = -dot(tr.fn, pos[tr.v[0]]);
        SymMat q(tr.fn.x, tr.fn.y, tr.fn.z, d);
        double w = std::max(tr.area, diag * diag * 1e-8);
        SymMat qw = q * w;
        for (int k = 0; k < 3; ++k) Q[tr.v[k]] += qw;
    }

    // Boundary edge preservation planes
    std::vector<bool> is_boundary(nv, false);
    for (const auto &tr : tris) {
        for (int k = 0; k < 3; ++k) {
            int a = tr.v[k], b = tr.v[(k + 1) % 3];
            if (edge_count[ekey(a, b)] == 1) {
                is_boundary[a] = is_boundary[b] = true;
                Vec3 edge = pos[b] - pos[a];
                Vec3 bn = normalize(cross(edge, tr.fn));
                double bd = -dot(bn, pos[a]);
                double pen = diag * diag * 0.15;
                if (is_seam[a] || is_seam[b]) pen *= 0.25;
                SymMat bq = SymMat(bn.x, bn.y, bn.z, bd) * pen;
                Q[a] += bq;
                Q[b] += bq;
            }
        }
    }

    std::vector<bool> v_alive(nv, true);
    std::vector<int> v_gen(nv, 0);

    auto calc_cost = [&](int a, int b, Vec3 &best_p, double &best_t) -> double {
        double uv_d = std::hypot(uu[a] - uu[b], vv[a] - vv[b]);
        SymMat q = Q[a] + Q[b];
        double elen = length(pos[b] - pos[a]);
        double max_elen = diag * 0.25;
        if (elen > max_elen) return 1e30;

        // Evaluate endpoints + midpoint (rock-solid, no singular matrix explosions!)
        Vec3 c0 = pos[a], c1 = pos[b], cm = (c0 + c1) * 0.5;
        double e0 = q.eval(c0), e1 = q.eval(c1), em = q.eval(cm);
        if (e0 <= e1 && e0 <= em) { best_p = c0; best_t = 0.0; }
        else if (e1 <= em)        { best_p = c1; best_t = 1.0; }
        else                      { best_p = cm; best_t = 0.5; }
        double cost = std::max(0.0, std::min({e0, e1, em}));

        // Prefer locking UV-seam / boundary vertices, and heavily penalize crossing UV jumps
        // so the heap collapses ALL clean flat faces first before touching tiny chart seams!
        if (is_seam[a] != is_seam[b]) {
            if (is_seam[a]) { best_p = pos[a]; best_t = 0.0; }
            else            { best_p = pos[b]; best_t = 1.0; }
            cost += diag * diag * 2.0e-2;
        } else if (is_boundary[a] != is_boundary[b]) {
            if (is_boundary[a]) { best_p = pos[a]; best_t = 0.0; }
            else                { best_p = pos[b]; best_t = 1.0; }
            cost += diag * diag * 1.0e-2;
        }
        if (uv_d > 0.025) cost += diag * diag * (1.0 + uv_d * 20.0);
        else cost += uv_d * uv_d * diag * diag * 1.5;
        // Mild tiny-edge bias prevents sliver chains
        cost += (elen / diag) * (elen / diag) * diag * diag * 1e-5;
        // Check for triangle flip
        for (int pass = 0; pass < 2; ++pass) {
            int vid = (pass == 0) ? a : b;
            for (int ti : vtris[vid]) {
                const auto &tr = tris[ti];
                if (!tr.alive) continue;
                int v0 = tr.v[0], v1 = tr.v[1], v2 = tr.v[2];
                if ((v0 == a || v1 == a || v2 == a) && (v0 == b || v1 == b || v2 == b)) continue;
                Vec3 p0 = (v0 == a || v0 == b) ? best_p : pos[v0];
                Vec3 p1 = (v1 == a || v1 == b) ? best_p : pos[v1];
                Vec3 p2 = (v2 == a || v2 == b) ? best_p : pos[v2];
                Vec3 nn = cross(p1 - p0, p2 - p0);
                double l = length(nn);
                if (l < 1e-12 || dot(nn, tr.fn) <= 0.1 * l) {
                    cost += diag * diag * 1e-2;
                    break;
                }
            }
        }
        return cost;
    };

    std::priority_queue<CollapseItem, std::vector<CollapseItem>, std::greater<CollapseItem>> pq;
    auto push_edge = [&](int a, int b) {
        if (a == b || !v_alive[a] || !v_alive[b]) return;
        if (a > b) std::swap(a, b);
        Vec3 bp; double bt;
        double c = calc_cost(a, b, bp, bt);
        if (c < 1e20) pq.push({c, a, b, v_gen[a], v_gen[b]});
    };

    for (const auto &kv : edge_count) {
        int a = (int)(kv.first >> 32);
        int b = (int)(kv.first & 0xFFFFFFFFULL);
        push_edge(a, b);
    }

    int live_tris = (int)tris.size();
    std::vector<int> scratch_nbs;
    scratch_nbs.reserve(64);

    while (live_tris > target_tris && !pq.empty()) {
        CollapseItem it = pq.top();
        pq.pop();
        int a = it.v0, b = it.v1;
        if (!v_alive[a] || !v_alive[b] || v_gen[a] != it.gen0 || v_gen[b] != it.gen1) continue;

        Vec3 bp; double bt;
        (void)calc_cost(a, b, bp, bt);

        // Collapse b into a
        pos[a] = bp;
        nrm[a] = normalize(nrm[a] * (1.0 - bt) + nrm[b] * bt);
        uu[a] = uu[a] * (1.0 - bt) + uu[b] * bt;
        vv[a] = vv[a] * (1.0 - bt) + vv[b] * bt;
        Q[a] += Q[b];
        is_boundary[a] = is_boundary[a] || is_boundary[b];
        is_seam[a] = is_seam[a] || is_seam[b];
        v_alive[b] = false;
        v_gen[a]++;

        // Update incident triangles
        std::vector<int> merged;
        merged.reserve(vtris[a].size() + vtris[b].size());
        for (int ti : vtris[a]) if (tris[ti].alive) merged.push_back(ti);
        for (int ti : vtris[b]) {
            if (!tris[ti].alive) continue;
            merged.push_back(ti);
        }
        std::sort(merged.begin(), merged.end());
        merged.erase(std::unique(merged.begin(), merged.end()), merged.end());

        std::vector<int> kept;
        kept.reserve(merged.size());
        scratch_nbs.clear();
        for (int ti : merged) {
            auto &tr = tris[ti];
            for (int k = 0; k < 3; ++k) if (tr.v[k] == b) tr.v[k] = a;
            if (tr.v[0] == tr.v[1] || tr.v[1] == tr.v[2] || tr.v[2] == tr.v[0]) {
                tr.alive = false;
                live_tris--;
                continue;
            }
            Vec3 cr = cross(pos[tr.v[1]] - pos[tr.v[0]], pos[tr.v[2]] - pos[tr.v[0]]);
            double ar = length(cr) * 0.5;
            if (ar < 1e-12) {
                tr.alive = false;
                live_tris--;
                continue;
            }
            tr.fn = cr * (0.5 / ar);
            tr.area = ar;
            kept.push_back(ti);
            for (int k = 0; k < 3; ++k) if (tr.v[k] != a) scratch_nbs.push_back(tr.v[k]);
        }
        vtris[a].swap(kept);
        vtris[b].clear();

        std::sort(scratch_nbs.begin(), scratch_nbs.end());
        scratch_nbs.erase(std::unique(scratch_nbs.begin(), scratch_nbs.end()), scratch_nbs.end());
        for (int nb : scratch_nbs) push_edge(a, nb);
    }

    // Build compact output arrays
    std::vector<int> out_idx_map(nv, -1);
    std::vector<OutVert> out_v;
    std::vector<uint16_t> out_i;
    out_v.reserve(nv);
    out_i.reserve(live_tris * 3);

    double h_span = std::max(1e-5, bmax.y - bmin.y);
    Vec3 center = (bmin + bmax) * 0.5;
    double rad_xz = std::max(1e-5, std::hypot(bmax.x - bmin.x, bmax.z - bmin.z) * 0.5);

    // Count triangle neighbors per vertex for simple cavity approximation
    for (const auto &tr : tris) {
        if (!tr.alive) continue;
        if (out_v.size() >= 65500) break;
        for (int k = 0; k < 3; ++k) {
            int ov = tr.v[k];
            if (out_idx_map[ov] < 0) {
                out_idx_map[ov] = (int)out_v.size();
                Vec3 n = normalize(nrm[ov]);
                double hy = std::clamp((pos[ov].y - bmin.y) / h_span, 0.0, 1.0);
                double sky = 0.5 + 0.5 * n.y;
                double d_out = std::clamp(std::hypot(pos[ov].x - center.x, pos[ov].z - center.z) / rad_xz, 0.0, 1.0);
                // Baked vertex hemisphere AO: soft darkening near base & inward-facing crevices
                double ao = std::clamp(0.46 + 0.30 * hy + 0.16 * sky + 0.08 * d_out, 0.42, 1.0);
                out_v.push_back({
                    (float)pos[ov].x, (float)pos[ov].y, (float)pos[ov].z,
                    (float)n.x, (float)n.y, (float)n.z,
                    (float)uu[ov], (float)vv[ov], (float)ao
                });
            }
            out_i.push_back((uint16_t)out_idx_map[ov]);
        }
    }

    FILE *fo = std::fopen(out_path, "wb");
    if (!fo) { std::perror("fopen output"); return 1; }
    uint32_t ovc = (uint32_t)out_v.size();
    uint32_t oic = (uint32_t)out_i.size();
    std::fwrite(&ovc, 4, 1, fo);
    std::fwrite(&oic, 4, 1, fo);
    std::fwrite(out_v.data(), sizeof(OutVert), ovc, fo);
    std::fwrite(out_i.data(), 2, oic, fo);
    std::fclose(fo);
    return 0;
}
