// Scene: golden-hour haze over a dense megacity, seen from a broken road on the outskirts. A red concept car is parked
// on the cracked asphalt; palms, shacks, barriers and debris in front; two tower clusters (one joined by a sky bridge)
// with abstract art screens and neon glyph signs; distant skyline lost in the haze. Original composition: the reference
// image only set the mood. Everything except the car (CC-BY model) is generated here.
#include <cmath>
#include <cstring>
#include <vector>
#include <algorithm>
#include "scene.h"
#include "car_glb.h"

namespace {
float rnd(int a, int b = 0, int c = 0) { return hash1(a, b, c + 9000); }

struct DM {
    int ground, curb, concrete, concreteDark, steel, glassT, roofMetal, shack, palmTrunk, palmLeaf, barrier, amber, lampHead, pole, cable, rubble;
    std::vector<int> windows, posters, signs, neon;
};

DM mats(Scene& S) {
    DM m;
    Material g; g.pattern = PAT_CRACKED; g.p0 = 6.0f; g.p1 = 1; m.ground = S.mat(g);
    Material c; c.albedo = v3(0.42f, 0.4f, 0.37f); c.pattern = PAT_CONCRETE; m.concrete = S.mat(c);
    Material cd; cd.albedo = v3(0.22f, 0.21f, 0.2f); cd.pattern = PAT_CONCRETE; m.concreteDark = S.mat(cd);
    Material cb; cb.albedo = v3(0.3f, 0.29f, 0.27f); cb.pattern = PAT_CONCRETE; m.curb = S.mat(cb);
    Material st; st.albedo = v3(0.25f); st.metal = 0.9f; st.rough = 0.45f; m.steel = S.mat(st);
    Material gt; gt.albedo = v3(0.05f, 0.07f, 0.09f); gt.rough = 0.06f; gt.spec = 1.f; m.glassT = S.mat(gt);
    Material rm; rm.albedo = v3(0.3f, 0.28f, 0.25f); rm.metal = 0.6f; rm.rough = 0.55f; m.roofMetal = S.mat(rm);
    Material sh; sh.albedo = v3(0.35f, 0.3f, 0.24f); sh.pattern = PAT_CONCRETE; m.shack = S.mat(sh);
    Material pt; pt.albedo = v3(0.16f, 0.12f, 0.08f); pt.rough = 0.9f; m.palmTrunk = S.mat(pt);
    Material pl; pl.albedo = v3(0.05f, 0.09f, 0.03f); pl.rough = 0.6f; pl.spec = 0.4f; m.palmLeaf = S.mat(pl);
    Material br; br.albedo = v3(0.5f, 0.48f, 0.44f); br.pattern = PAT_CONCRETE; m.barrier = S.mat(br);
    Material am; am.emit = v3(1.f, 0.55f, 0.15f) * 25.f; am.albedo = v3(0.6f, 0.4f, 0.1f); m.amber = S.mat(am);
    Material lh; lh.emit = v3(1.f, 0.78f, 0.5f) * 35.f; m.lampHead = S.mat(lh);
    Material po; po.albedo = v3(0.12f); po.metal = 0.7f; po.rough = 0.5f; m.pole = S.mat(po);
    Material ca; ca.albedo = v3(0.02f); m.cable = S.mat(ca);
    Material ru; ru.albedo = v3(0.25f, 0.23f, 0.2f); ru.pattern = PAT_CONCRETE; m.rubble = S.mat(ru);
    for (int i = 0; i < 4; i++) {   // daytime facades: few lit windows, reflective glass
        Material w; w.albedo = v3(0.12f + 0.06f * i, 0.12f + 0.05f * i, 0.13f + 0.04f * i); w.emit = v3(0.9f);
        w.pattern = PAT_WINDOWS; w.p0 = 3.3f + 0.25f * i; w.p1 = 1.4f + 0.45f * i; w.p2 = 0.12f + 0.05f * i; w.p3 = (float)i;
        m.windows.push_back(S.mat(w));
    }
    // abstract art screens: emissive gradient pairs (bright enough to read in daylight)
    V3 A[6] = {{1.f, 0.3f, 0.6f}, {0.2f, 0.7f, 1.f}, {1.f, 0.75f, 0.2f}, {0.6f, 0.3f, 1.f}, {0.2f, 1.f, 0.7f}, {1.f, 0.35f, 0.2f}};
    V3 B[6] = {{0.3f, 0.2f, 1.f}, {1.f, 0.3f, 0.8f}, {1.f, 0.2f, 0.3f}, {0.2f, 0.9f, 1.f}, {0.2f, 0.3f, 1.f}, {1.f, 0.85f, 0.4f}};
    for (int i = 0; i < 12; i++) {
        Material p; p.pattern = PAT_POSTER; p.emit = A[i % 6] * 5.f; p.albedo = B[(i + 2) % 6]; p.p2 = (float)(i * 7 + 3);
        m.posters.push_back(S.mat(p));   // p0/p1 (screen size) set per instance below via a copy
    }
    V3 N[5] = {{1.f, 0.4f, 0.15f}, {0.25f, 0.85f, 1.f}, {1.f, 0.25f, 0.7f}, {0.6f, 0.35f, 1.f}, {1.f, 0.85f, 0.3f}};
    for (int i = 0; i < 5; i++) {
        Material sg; sg.emit = N[i] * 7.f; sg.pattern = PAT_NEON_SIGN; sg.p0 = 1.4f; sg.p1 = (float)(i * 5 + 2); m.signs.push_back(S.mat(sg));
        Material ne; ne.emit = N[i] * 9.f; m.neon.push_back(S.mat(ne));
    }
    return m;
}

int poster_mat(Scene& S, const DM& M, int k, float w, float h) {
    Material p = S.mats[M.posters[k % M.posters.size()]];
    p.p0 = w; p.p1 = h;
    return S.mat(p);
}

// a tower: body (+ setbacks), optional steel exoskeleton, art screens and glyph signs on the face toward the camera
void tower(Scene& S, Mesh& W, const DM& M, int id, float cx, float cy, float w, float d, float h, bool dressed) {
    int wm = M.windows[id % 4];
    float uoff = rnd(id, 1) * 700;
    float x0 = cx - w / 2, x1 = cx + w / 2, y0 = cy - d / 2, y1 = cy + d / 2;
    float hb = h * (0.6f + 0.3f * rnd(id, 2));
    W.box({x0, y0, 0}, {x1, y1, hb}, wm, xf_id(), 63, uoff);
    float ins = std::min(w, d) * (0.12f + 0.1f * rnd(id, 3));
    W.box({x0 + ins, y0 + ins, hb}, {x1 - ins, y1 - ins, h}, M.windows[(id + 1) % 4], xf_id(), 63, uoff + 200);
    // rooftop plant, mast, crown band
    W.box({cx - w * 0.15f, cy - d * 0.15f, h}, {cx + w * 0.15f, cy + d * 0.15f, h + 4}, M.concreteDark);
    if (rnd(id, 4) < 0.6f) W.box({cx - 0.3f, cy - 0.3f, h + 4}, {cx + 0.3f, cy + 0.3f, h + 18 + 20 * rnd(id, 5)}, M.steel);
    if (rnd(id, 6) < 0.5f) W.box({x0 + ins, y0 + ins - 0.2f, h - 1.2f}, {x1 - ins, y1 - ins + 0.2f, h - 0.6f}, M.neon[id % 5]);
    if (!dressed) return;
    // the camera sits at -x: dress the -x face (and the -y face for the left cluster)
    float fx = x0 - 0.3f;
    // steel exoskeleton lattice on some towers
    if (rnd(id, 7) < 0.35f) {
        for (float z = 8; z < hb; z += 9) W.box({fx - 0.6f, y0, z}, {fx - 0.3f, y1, z + 0.5f}, M.steel);
        for (float y = y0; y <= y1 + 0.01f; y += d / 4) W.box({fx - 0.6f, y - 0.3f, 0}, {fx - 0.3f, y + 0.3f, hb}, M.steel);
    }
    // art screens (vertical and horizontal) on the face
    int ns = 1 + (int)(rnd(id, 8) * 3);
    for (int k = 0; k < ns; k++) {
        bool vert = rnd(id, 9, k) < 0.55f;
        float sw = vert ? std::min(d * 0.5f, 10.f + 8 * rnd(id, 10, k)) : std::min(d * 0.8f, 18.f + 14 * rnd(id, 10, k));
        float sh = vert ? sw * (1.8f + rnd(id, 11, k)) : sw * 0.5f;
        float zc = 12 + (hb - sh - 14) * rnd(id, 12, k);
        float yc = y0 + sw / 2 + (d - sw) * rnd(id, 13, k);
        if (zc + sh > hb) continue;
        int pm = poster_mat(S, M, id * 3 + k, sw, sh);
        // screen in the y-z plane facing -x: box face -x has u along -y... build a quad with u along y, v along z
        V3 a = {fx - 0.9f, yc + sw / 2, zc}, b = {fx - 0.9f, yc - sw / 2, zc}, c = {fx - 0.9f, yc - sw / 2, zc + sh}, dd = {fx - 0.9f, yc + sw / 2, zc + sh};
        W.quad(a, b, c, dd, pm);
        W.box({fx - 0.85f, yc - sw / 2 - 0.3f, zc - 0.3f}, {fx - 0.3f, yc + sw / 2 + 0.3f, zc + sh + 0.3f}, M.steel);
    }
    // vertical glyph sign blade at a corner
    if (rnd(id, 14) < 0.7f) {
        float hs = 14 + 30 * rnd(id, 15), zb = 8 + 20 * rnd(id, 16);
        float yb = rnd(id, 17) < 0.5f ? y0 + 1 : y1 - 3;
        V3 a = {fx - 2.5f, yb + 2, zb}, b = {fx - 2.5f, yb, zb}, c = {fx - 2.5f, yb, zb + hs}, dd = {fx - 2.5f, yb + 2, zb + hs};
        W.quad(a, b, c, dd, M.signs[id % 5]);
        W.box({fx - 2.45f, yb - 0.1f, zb - 0.2f}, {fx - 0.3f, yb + 2.1f, zb}, M.steel);
    }
}

void palm(Mesh& W, const DM& M, int id, float x, float y, float h) {
    float lean = (rnd(id, 1) - 0.5f) * 0.5f, dir = rnd(id, 2) * 2 * PI;
    V3 p = {x, y, 0};
    int segs = 14;
    V3 top = p;
    for (int i = 0; i < segs; i++) {
        float t0 = (float)i / segs, t1 = (float)(i + 1) / segs;
        auto at = [&](float t) { float b = lean * t * t * h; return v3(x + cosf(dir) * b, y + sinf(dir) * b, t * h); };
        V3 a = at(t0), b = at(t1);
        V3 d = b - a; float L = len(d);
        V3 ax = d / L, sd = norm(cross(v3(0, 0, 1), ax)); if (len(cross(v3(0, 0, 1), ax)) < 1e-3f) sd = {1, 0, 0};
        V3 up = cross(ax, sd);
        Xf X; X.r0 = {ax.x, sd.x, up.x}; X.r1 = {ax.y, sd.y, up.y}; X.r2 = {ax.z, sd.z, up.z}; X.t = a;
        float r = 0.22f - 0.07f * t0;
        W.cylinder(0, L, r, 8, M.palmTrunk, X, false);
        W.cylinder(L * 0.85f, L, r * 1.12f, 8, M.palmTrunk, X, false);   // ring bumps
        top = b;
    }
    // crown: drooping fronds with saw-tooth leaflets
    int nf = 14;
    for (int f = 0; f < nf; f++) {
        float az = 2 * PI * f / nf + rnd(id, 3, f) * 0.4f;
        float Lf = 3.2f + 1.4f * rnd(id, 4, f), lift = 0.6f + 0.5f * rnd(id, 5, f);
        V3 fd = {cosf(az), sinf(az), 0}, side = {-sinf(az), cosf(az), 0};
        int n = 10;
        for (int k = 0; k < n; k++) {
            float t0 = (float)k / n, t1 = (float)(k + 1) / n;
            auto P = [&](float t) { return top + fd * (Lf * t) + v3(0, 0, lift * t - 1.9f * t * t); };
            V3 a = P(t0), b = P(t1);
            float w0 = 0.75f * sinf(PI * (0.15f + 0.85f * t0)), w1 = 0.75f * sinf(PI * (0.15f + 0.85f * t1));
            V3 drop0 = v3(0, 0, -0.25f * w0), drop1 = v3(0, 0, -0.25f * w1);
            // two leaflet rows, slightly drooping, zig-zag tips
            for (float s : {-1.f, 1.f}) {
                V3 tipa = a + side * (s * w0) + drop0, tipb = b + side * (s * w1) + drop1;
                V3 mid = (a + b) * 0.5f + side * (s * (w0 + w1) * 0.62f) + (drop0 + drop1) * 0.6f;
                W.tri(a, b, mid, M.palmLeaf);
                W.tri(a, mid, tipa, M.palmLeaf);
                W.tri(b, tipb, mid, M.palmLeaf);
            }
        }
    }
}

void build(Scene& S, Mesh& W, const DM& M) {
    // ground: one big cracked plane (uv: u along x, v across from y = -60 so the faded line sits at y = -54 + 6)
    for (float x = -40; x < 1400; x += 40)
        for (float y = -600; y < 600; y += 40) {
            V3 a = {x, y, 0}, b = {x + 40, y, 0}, c = {x + 40, y + 40, 0}, d = {x, y + 40, 0};
            W.tri(a, b, c, M.ground, x, y + 3, x + 40, y + 3, x + 40, y + 43);
            W.tri(a, c, d, M.ground, x, y + 3, x + 40, y + 43, x, y + 43);
        }
    // broken curb / sidewalk edges along the road (y = -7 and y = +10), with gaps
    for (float sd : {-7.f, 10.f})
        for (float x = -30; x < 260; x += 3.2f) {
            if (rnd((int)x, (int)sd, 1) < 0.18f) continue;
            float tilt = (rnd((int)x, (int)sd, 2) - 0.5f) * 0.08f;
            W.box({x, sd - 0.3f, 0}, {x + 3.0f, sd + 0.3f, 0.22f + tilt}, M.curb);
        }
    // foreground left: concrete jersey barriers with amber warning lamps, and rubble
    for (int k = 0; k < 4; k++) {
        float x = 1.5f + k * 3.4f, y = 4.2f + 0.25f * k;
        Xf X = xf_mul(xf_t({x, y, 0}), xf_rz(0.12f - 0.05f * k));
        W.box({-1.6f, -0.32f, 0}, {1.6f, 0.32f, 0.35f}, M.barrier, X);
        W.box({-1.6f, -0.18f, 0.35f}, {1.6f, 0.18f, 0.85f}, M.barrier, X);
        W.box({-1.6f, -0.1f, 0.85f}, {1.6f, 0.1f, 1.0f}, M.barrier, X);
        if (k % 2 == 0) { W.box({-0.1f, -0.06f, 1.0f}, {0.1f, 0.06f, 1.12f}, M.pole, X); W.box({-0.09f, -0.07f, 1.12f}, {0.09f, 0.07f, 1.24f}, M.amber, X); }
    }
    for (int i = 0; i < 140; i++) {   // rubble and debris slabs
        float x = -5 + 90 * rnd(i, 30), y = -30 + 60 * rnd(i, 31);
        if (fabsf(y - 1.0f) < 4 && x > 8 && x < 26) continue;   // keep the car's spot clear
        float s = 0.15f + 0.9f * powf(rnd(i, 32), 3.f);
        Xf X = xf_mul(xf_t({x, y, 0}), xf_mul(xf_rz(rnd(i, 33) * 6.28f), xf_rx((rnd(i, 34) - 0.5f) * 0.4f)));
        W.box({-s, -s * 0.6f, -0.05f}, {s, s * 0.6f, s * 0.35f}, rnd(i, 35) < 0.7f ? M.rubble : M.concreteDark, X);
    }
    // street lamp (right foreground) with a warm head, and utility poles with sagging cables
    {
        float x = 34, y = -9;
        W.box({x - 0.15f, y - 0.15f, 0}, {x + 0.15f, y + 0.15f, 11}, M.pole);
        W.box({x - 0.1f, y, 10.8f}, {x + 0.1f, y + 2.6f, 11}, M.pole);
        W.box({x - 0.35f, y + 2.2f, 10.55f}, {x + 0.35f, y + 3.1f, 10.8f}, M.pole);
        W.box({x - 0.3f, y + 2.25f, 10.5f}, {x + 0.3f, y + 3.05f, 10.55f}, M.lampHead);
    }
    std::vector<V3> poles;
    for (int k = 0; k < 6; k++) { float x = 18 + 26 * k, y = 15 + 2 * rnd(k, 40); poles.push_back({x, y, 9.5f}); W.box({x - 0.14f, y - 0.14f, 0}, {x + 0.14f, y + 0.14f, 10}, M.pole); W.box({x - 0.08f, y - 1.2f, 9.4f}, {x + 0.08f, y + 1.2f, 9.55f}, M.pole); }
    for (size_t k = 0; k + 1 < poles.size(); k++)
        for (float off : {-1.0f, 0.f, 1.0f}) {
            V3 A = poles[k] + v3(0, off, 0), B = poles[k + 1] + v3(0, off, 0);
            for (int i = 0; i < 10; i++) {
                float t0 = i / 10.f, t1 = (i + 1) / 10.f;
                V3 a = lerp(A, B, t0) - v3(0, 0, 1.3f * sinf(PI * t0)), b = lerp(A, B, t1) - v3(0, 0, 1.3f * sinf(PI * t1));
                V3 d = b - a; float L = len(d); V3 ax = d / L, sd = norm(cross(v3(0, 0, 1), ax)), up = cross(ax, sd);
                Xf X; X.r0 = {ax.x, sd.x, up.x}; X.r1 = {ax.y, sd.y, up.y}; X.r2 = {ax.z, sd.z, up.z}; X.t = a;
                W.box({0, -0.015f, -0.015f}, {L, 0.015f, 0.015f}, M.cable, X);
            }
        }
    // mid-ground: low shacks and sheds with slanted metal roofs, both sides of the road
    for (int i = 0; i < 40; i++) {
        float side = i % 2 ? 1.f : -1.f;
        float x = 45 + 200 * rnd(i, 50), y = side * (16 + 40 * rnd(i, 51));
        float w = 5 + 7 * rnd(i, 52), d = 4 + 5 * rnd(i, 53), h = 2.6f + 2 * rnd(i, 54);
        W.box({x, y, 0}, {x + w, y + d, h}, M.shack);
        V3 a = {x - 0.4f, y - 0.4f, h + 0.6f}, b = {x + w + 0.4f, y - 0.4f, h + 0.6f}, c = {x + w + 0.4f, y + d + 0.4f, h - 0.1f}, dd = {x - 0.4f, y + d + 0.4f, h - 0.1f};
        W.quad(a, b, c, dd, M.roofMetal);
        if (rnd(i, 55) < 0.4f) W.box({x + 0.5f, y - 0.05f, h - 0.6f}, {x + w - 0.5f, y + 0.05f, h - 0.45f}, M.neon[i % 5]);
    }
    // palms
    float px[] = {38, 52, 61, 74, 96, 108, 123, 47, 85, 140, 155};
    float py[] = {22, -24, 31, -36, 26, -18, 40, 42, -48, 30, -40};
    for (int i = 0; i < 11; i++) palm(W, M, i, px[i], py[i], 9 + 6 * rnd(i, 60));
    // left cluster (dense, dressed toward the camera), right cluster with a sky bridge, far skyline in the haze
    int id = 0;
    for (int i = 0; i < 26; i++) {
        float x = 280 + 220 * rnd(i, 70), y = 50 + 220 * rnd(i, 71);
        float w = 22 + 26 * rnd(i, 72), d = 22 + 26 * rnd(i, 73), h = 90 + 260 * powf(rnd(i, 74), 1.3f);
        tower(S, W, M, id++, x, y, w, d, h, true);
    }
    for (int i = 0; i < 22; i++) {
        float x = 620 + 260 * rnd(i, 80), y = -90 - 260 * rnd(i, 81);
        float w = 25 + 25 * rnd(i, 82), d = 25 + 25 * rnd(i, 83), h = 60 + 150 * powf(rnd(i, 84), 1.2f);
        tower(S, W, M, id++, x, y, w, d, h, true);
    }
    // the bridge tower pair: two slabs joined high up
    tower(S, W, M, id++, 640, -150, 34, 30, 190, true);
    tower(S, W, M, id++, 640, -240, 34, 30, 205, true);
    W.box({628, -225, 160}, {652, -165, 176}, M.windows[2]);
    W.box({627, -225, 175}, {653, -165, 176}, M.neon[1]);
    for (int i = 0; i < 70; i++) {
        float x = 800 + 800 * rnd(i, 90), y = -700 + 1300 * rnd(i, 91);
        tower(S, W, M, id++, x, y, 30 + 30 * rnd(i, 92), 30 + 30 * rnd(i, 93), 80 + 300 * powf(rnd(i, 94), 1.4f), false);
    }
}
CarModel CAR;
}  // namespace

void build_scene(Scene& S, int, char**) {
    DM M = mats(S);
    int world = S.mesh();
    build(S, S.meshes[world], M);
    S.place(world, Instance{});
    // car: same CC-BY concept model, parked at an angle on the broken road
    Material paint; paint.albedo = {0.3f, 0.004f, 0.01f}; paint.spec = 0.12f; paint.rough = 0.4f; paint.coat = 1.f; paint.coatRough = 0.01f; paint.pattern = PAT_CARPAINT;
    Material glass; glass.glass = 1.f; glass.albedo = {0.22f, 0.24f, 0.27f};
    Material trim; trim.albedo = v3(0.015f); trim.rough = 0.4f;
    Material chrome; chrome.albedo = v3(0.9f); chrome.metal = 1.f; chrome.rough = 0.12f;
    Material tire; tire.albedo = v3(0.02f); tire.rough = 0.75f; tire.spec = 0.3f;
    Material rim; rim.albedo = v3(0.35f); rim.metal = 1.f; rim.rough = 0.25f;
    Material dm; dm.albedo = v3(0.04f); dm.metal = 0.8f; dm.rough = 0.35f;
    CarMats CM{S.mat(paint), S.mat(glass), S.mat(trim), S.mat(chrome), S.mat(tire), S.mat(rim), S.mat(dm)};
    CAR = load_car_glb(S, CM, "assets/library/sketchfab/sports-car-concept-edbeac/sports-car-concept.glb");
    if (CAR.ok) {
        Instance I; I.pos0 = {13.5f, -2.4f, 0}; I.yaw0 = -0.3f;
        S.place(CAR.body, I);
        for (int i = 0; i < 4; i++) { Instance Wi = I; Wi.local = xf_mul(xf_t(CAR.wheelPos[i]), xf_rz(PI / 2)); S.place(CAR.wheel[i], Wi); }
    }
    Settings& st = S.set;
    st.w = 1920; st.h = 816; st.spp = 96; st.maxDepth = 4;
    st.sunDir = norm(v3(-0.35f, 0.75f, 0.17f)); st.sunCol = v3(5.2f, 3.9f, 2.7f); st.sunCos = cosf(0.6f * PI / 180);
    st.skyZenith = v3(0.12f, 0.25f, 0.55f) * 1.2f; st.skyHorizon = v3(0.95f, 0.78f, 0.62f) * 1.3f;
    st.fogDensity = 0.0032f; st.fogHeight = 60.f; st.fogAlbedo = 0.88f; st.fogG = 0.55f; st.fogCol = v3(1.f, 0.86f, 0.68f);
    st.exposure = 0.55f; st.rain = 0; st.bloom = 0.05f;
    st.lightLo = {-40, -80, -1}; st.lightHi = {200, 80, 60};
}

void animate_scene(Scene& S, float t) {
    S.spots.clear();
    Camera c; c.pos = {2.0f, -4.2f, 1.0f}; c.target = {60, 4, 14}; c.vfov = 34; c.aperture = 0.f; c.focus = 16;
    S.cam0 = S.cam1 = c;
    S.set.time = t;
}
