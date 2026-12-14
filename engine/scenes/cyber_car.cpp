// Scene: a red sports car (original design, no brand) driving through a neon cyberpunk city at night in heavy rain.
// Everything is generated here in code: road, sidewalks, towers with lit windows, neon signs, lamps, bridges, cables,
// the car body (lofted sections), wheels (lathe), lights. Units: metres; z up; the road runs along +x.
#include <cmath>
#include <vector>
#include <algorithm>
#include <cstring>
#include <map>
#include <string>
#include "scene.h"
#include "car_glb.h"

namespace {
const float FPS = 24, SPEED = 21.f;           // m/s (~75 km/h)
const float LANE_Y = -1.9f;                   // car lane centre
int carInst = -1, wheelInst[4], underInst = -1;

float rnd(int a, int b = 0, int c = 0) { return hash1(a, b, c); }

// smooth interpolation through (x, y) keys (monotone cubic-ish via smoothstep between keys)
float curve(const std::vector<std::pair<float, float>>& k, float x) {
    if (x <= k.front().first) return k.front().second;
    for (size_t i = 0; i + 1 < k.size(); i++)
        if (x <= k[i + 1].first) {
            float t = (x - k[i].first) / (k[i + 1].first - k[i].first);
            t = t * t * (3 - 2 * t);
            return k[i].second + (k[i + 1].second - k[i].second) * t;
        }
    return k.back().second;
}

// ------------------------------------------------------------------ materials
struct Mats {
    int asphalt, sidewalk, curb, concrete, darkmetal, glassbldg, paint, carglass, trim, chrome, tire, rim, caliper,
        head, tail, under, interior, lampHead, pole, cable, bridge, bridgeLight, cyanStrip;
    std::vector<int> neon, stripes, windows, signs, billboards;
};

Mats make_mats(Scene& S) {
    Mats m;
    Material a;
    a.pattern = PAT_WET_ROAD; a.p0 = 3.5f; a.p1 = 14.f; m.asphalt = S.mat(a);
    Material sw; sw.albedo = {0.09f, 0.09f, 0.1f}; sw.pattern = PAT_SIDEWALK; m.sidewalk = S.mat(sw);
    Material cb; cb.albedo = v3(0.12f); cb.rough = 0.25f; m.curb = S.mat(cb);
    Material cc; cc.albedo = v3(0.05f); cc.rough = 0.6f; m.concrete = S.mat(cc);
    Material dm; dm.albedo = v3(0.04f); dm.metal = 0.8f; dm.rough = 0.35f; m.darkmetal = S.mat(dm);
    Material gb; gb.albedo = {0.01f, 0.012f, 0.02f}; gb.rough = 0.05f; gb.spec = 1.f; m.glassbldg = S.mat(gb);
    Material p; p.albedo = {0.34f, 0.0f, 0.004f}; p.metal = 0.55f; p.rough = 0.28f; p.coat = 1.f; p.coatRough = 0.03f; p.spec = 0.6f; p.pattern = PAT_CARPAINT; m.paint = S.mat(p);
    Material g; g.glass = 1.f; g.albedo = {0.22f, 0.24f, 0.27f}; m.carglass = S.mat(g);
    Material tr; tr.albedo = v3(0.015f); tr.rough = 0.4f; tr.spec = 0.5f; m.trim = S.mat(tr);
    Material ch; ch.albedo = v3(0.9f); ch.metal = 1.f; ch.rough = 0.12f; m.chrome = S.mat(ch);
    Material ty; ty.albedo = v3(0.02f); ty.rough = 0.75f; ty.spec = 0.3f; m.tire = S.mat(ty);
    Material rm; rm.albedo = v3(0.35f); rm.metal = 1.f; rm.rough = 0.25f; m.rim = S.mat(rm);
    Material cl; cl.albedo = {0.8f, 0.6f, 0.05f}; cl.rough = 0.3f; cl.coat = 0.5f; m.caliper = S.mat(cl);
    Material hd; hd.albedo = v3(0.9f); hd.emit = v3(1.0f, 1.0f, 1.15f) * 60.f; m.head = S.mat(hd);
    Material tl; tl.albedo = v3(0.3f, 0.01f, 0.01f); tl.emit = v3(1.f, 0.04f, 0.05f) * 30.f; m.tail = S.mat(tl);
    Material ug; ug.albedo = v3(0.1f); ug.emit = v3(0.15f, 0.45f, 1.f) * 18.f; m.under = S.mat(ug);
    Material in; in.albedo = v3(0.02f); in.rough = 0.7f; m.interior = S.mat(in);
    Material lh; lh.albedo = v3(0.9f); lh.emit = v3(0.75f, 0.9f, 1.f) * 30.f; m.lampHead = S.mat(lh);
    Material pl; pl.albedo = v3(0.03f); pl.metal = 0.7f; pl.rough = 0.4f; m.pole = S.mat(pl);
    Material ca; ca.albedo = v3(0.01f); ca.rough = 0.6f; m.cable = S.mat(ca);
    Material br; br.albedo = v3(0.04f); br.rough = 0.5f; m.bridge = S.mat(br);
    Material bl; bl.emit = v3(0.3f, 0.9f, 1.f) * 12.f; bl.pattern = PAT_STRIPES; bl.p0 = 3.f; bl.p1 = 0.8f; m.bridgeLight = S.mat(bl);
    Material cs; cs.emit = v3(0.2f, 0.85f, 1.f) * 10.f; m.cyanStrip = S.mat(cs);
    // neon palette: magenta, cyan, purple, hot pink, orange, electric blue
    V3 pal[6] = {{0.2f, 0.45f, 1.f}, {0.15f, 0.9f, 1.f}, {0.55f, 0.2f, 1.f}, {0.85f, 0.15f, 0.9f}, {1.f, 0.5f, 0.1f}, {0.35f, 0.25f, 1.f}};   // blue, cyan, purple, magenta, orange accent, violet
    for (int i = 0; i < 6; i++) {
        Material n; n.emit = pal[i] * 22.f; n.albedo = v3(0.05f); m.neon.push_back(S.mat(n));
        Material st; st.emit = pal[i] * 14.f; st.pattern = PAT_STRIPES; st.p0 = 2.5f; st.p1 = 0.6f + 0.3f * i; m.stripes.push_back(S.mat(st));
        Material sg; sg.emit = pal[i] * 16.f; sg.pattern = PAT_NEON_SIGN; sg.p0 = 0.55f; sg.p1 = (float)i * 3 + 1; m.signs.push_back(S.mat(sg));
        Material bb; bb.emit = pal[i] * 9.f; bb.pattern = PAT_NEON_SIGN; bb.p0 = 1.1f; bb.p1 = (float)i * 5 + 2; m.billboards.push_back(S.mat(bb));
    }
    for (int i = 0; i < 4; i++) {   // facade windows: concrete/glass towers with different floor heights and lit shares
        Material w; w.albedo = v3(0.03f + 0.02f * i); w.emit = v3(3.5f + i); w.pattern = PAT_WINDOWS;
        w.p0 = 3.4f + 0.3f * i; w.p1 = 1.6f + 0.5f * i; w.p2 = 0.28f + 0.07f * i; w.p3 = (float)i;
        m.windows.push_back(S.mat(w));
    }
    return m;
}

// ------------------------------------------------------------------ city
void building(Mesh& W, const Mats& M, Scene& S, float x0, float x1, float side, float yNear, float depth, float hgt, int id, bool front) {
    float y0 = side > 0 ? yNear : -yNear - depth, y1 = side > 0 ? yNear + depth : -yNear;
    int wm = M.windows[id % M.windows.size()];
    float podium = front ? 6.f : 0.f;
    float uoff = rnd(id, 1) * 900.f;
    if (front) {
        // podium: dark shopfront with a glowing glass storefront strip and a neon band
        W.box({x0, y0, 0}, {x1, y1, podium}, M.concrete, xf_id(), 63, uoff);
        float yf = side > 0 ? y0 - 0.02f : y1 + 0.02f;
        W.box({x0 + 0.6f, std::min(yf, yf - 0.05f * side), 0.3f}, {x1 - 0.6f, std::max(yf, yf - 0.05f * side), 3.6f}, M.glassbldg);
        int nm = M.neon[id % 6];
        W.box({x0 + 0.3f, std::min(yf - 0.15f * side, yf - 0.25f * side), 4.0f}, {x1 - 0.3f, std::max(yf - 0.15f * side, yf - 0.25f * side), 4.18f}, nm);
        // warm interior glow behind the storefront
        Material dummy; (void)dummy;
        W.box({x0 + 0.8f, std::min(yf + 0.6f * side, yf + 0.65f * side), 0.3f}, {x1 - 0.8f, std::max(yf + 0.6f * side, yf + 0.65f * side), 3.5f}, M.windows[(id + 1) % 4]);
    }
    // tower body + setback + crown
    float hb = hgt * (0.55f + 0.25f * rnd(id, 2));
    W.box({x0, y0, podium}, {x1, y1, hb}, wm, xf_id(), 63, uoff);
    float ins = 1.5f + 2.f * rnd(id, 3);
    if (x1 - x0 > 2 * ins + 4 && y1 - y0 > 2 * ins + 4) {
        W.box({x0 + ins, y0 + ins, hb}, {x1 - ins, y1 - ins, hgt}, M.windows[(id + 2) % 4], xf_id(), 63, uoff + 333);
        // crown light lines on the top edge
        int cm = M.neon[(id * 7) % 6];
        W.box({x0 + ins, y0 + ins - 0.1f, hgt - 0.3f}, {x1 - ins, y0 + ins + 0.05f, hgt}, cm);
        W.box({x0 + ins, y1 - ins - 0.05f, hgt - 0.3f}, {x1 - ins, y1 - ins + 0.1f, hgt}, cm);
        if (rnd(id, 4) < 0.5f) {   // antenna with a red beacon
            float ax = (x0 + x1) / 2, ay = (y0 + y1) / 2;
            W.box({ax - 0.15f, ay - 0.15f, hgt}, {ax + 0.15f, ay + 0.15f, hgt + 12}, M.pole);
            W.box({ax - 0.3f, ay - 0.3f, hgt + 12}, {ax + 0.3f, ay + 0.3f, hgt + 12.6f}, M.tail);
        }
    }
    if (!front) return;
    float yf = side > 0 ? y0 : y1;
    // vertical neon light strips at the street-facing corners
    if (rnd(id, 5) < 0.7f) {
        int sm = M.stripes[(id * 3) % 6];
        for (float xc : {x0 + 0.2f, x1 - 0.2f})
            W.box({xc - 0.12f, std::min(yf, yf - 0.25f * side), podium}, {xc + 0.12f, std::max(yf, yf - 0.25f * side), hb * 0.9f}, sm);
    }
    // horizontal LED bands every few floors
    if (rnd(id, 6) < 0.45f) {
        int nm = M.neon[(id + 3) % 6];
        for (float z = podium + 9; z < hb - 3; z += 12 + 6 * rnd(id, 7))
            W.box({x0, std::min(yf, yf - 0.12f * side), z}, {x1, std::max(yf, yf - 0.12f * side), z + 0.12f}, nm);
    }
    // blade signs sticking out over the sidewalk (abstract glyph grid, no real text)
    int nb = (int)((x1 - x0) / 9.f);
    for (int k = 0; k < nb; k++) {
        if (rnd(id, 8, k) < 0.35f) continue;
        float xc = x0 + (k + 0.5f) * (x1 - x0) / nb;
        float zb = 6.5f + 8 * rnd(id, 9, k), hs = 5 + 9 * rnd(id, 10, k);
        int sm = M.signs[(id + k) % 6];
        float ya = yf - side * 0.1f, yb = yf - side * 1.6f;
        W.box({xc - 0.09f, std::min(ya, yb), zb}, {xc + 0.09f, std::max(ya, yb), zb + hs}, sm);
        W.box({xc - 0.11f, std::min(ya, yb) - 0.05f, zb - 0.1f}, {xc + 0.11f, std::max(ya, yb) + 0.05f, zb}, M.darkmetal);
    }
    // big billboard on the facade
    if (rnd(id, 11) < 0.5f && hb > 30) {
        float bw = std::min(x1 - x0 - 2, 10.f + 6 * rnd(id, 12)), bh = bw * 0.55f;
        float xc = (x0 + x1) / 2, zc = podium + 12 + 20 * rnd(id, 13);
        int bm = M.billboards[(id * 5) % 6];
        W.box({xc - bw / 2, std::min(yf - 0.35f * side, yf - 0.45f * side), zc}, {xc + bw / 2, std::max(yf - 0.35f * side, yf - 0.45f * side), zc + bh}, bm);
        W.box({xc - bw / 2 - 0.2f, std::min(yf - 0.25f * side, yf - 0.34f * side), zc - 0.2f}, {xc + bw / 2 + 0.2f, std::max(yf - 0.25f * side, yf - 0.34f * side), zc + bh + 0.2f}, M.darkmetal);
    }
}

void build_city(Scene& S, Mesh& W, const Mats& M) {
    const float X0 = -120, X1 = 520;
    // road (uv: u along x, v across from the left edge y=-7), sidewalks, curbs, cyan curb light strips
    for (float x = X0; x < X1; x += 20) {
        V3 a = {x, -7, 0}, b = {x + 20, -7, 0}, c = {x + 20, 7, 0}, d = {x, 7, 0};
        W.tri(a, b, c, M.asphalt, x, 0, x + 20, 0, x + 20, 14);
        W.tri(a, c, d, M.asphalt, x, 0, x + 20, 14, x, 14);
    }
    for (float s : {-1.f, 1.f}) {
        float yi = 7 * s, yo = 13 * s;
        W.box({X0, std::min(yi, yo), 0}, {X1, std::max(yi, yo), 0.15f}, M.sidewalk);
        W.box({X0, std::min(yi, yi + 0.3f * s), 0}, {X1, std::max(yi, yi + 0.3f * s), 0.16f}, M.curb);
        W.box({X0, std::min(yi + 0.02f * s, yi + 0.08f * s), 0.16f}, {X1, std::max(yi + 0.02f * s, yi + 0.08f * s), 0.19f}, M.cyanStrip);
    }
    // median: thin raised divider with a magenta light line
    W.box({X0, -0.25f, 0}, {X1, 0.25f, 0.22f}, M.curb);
    W.box({X0, -0.05f, 0.22f}, {X1, 0.05f, 0.26f}, M.neon[0]);
    // front row of buildings on both sides, alleys between
    int id = 0;
    for (float s : {-1.f, 1.f}) {
        float x = X0;
        while (x < X1) {
            float wdt = 10 + 18 * rnd(id, 20), gap = rnd(id, 21) < 0.3f ? 3 + 3 * rnd(id, 22) : 0.4f;
            float hgt = 28 + 140 * powf(rnd(id, 23), 1.6f);
            building(W, M, S, x, x + wdt, s, 13.5f, 14 + 14 * rnd(id, 24), hgt, id, true);
            x += wdt + gap; id++;
        }
    }
    // second and third rows: taller towers, windows only
    for (float s : {-1.f, 1.f})
        for (int row = 0; row < 2; row++) {
            float x = X0 - 60;
            while (x < X1 + 80) {
                float wdt = 18 + 24 * rnd(id, 30);
                float hgt = 60 + 220 * powf(rnd(id, 31), 1.3f) * (row ? 1.3f : 1.f);
                building(W, M, S, x, x + wdt, s, 45.f + row * 50 + 10 * rnd(id, 32), 18 + 10 * rnd(id, 33), hgt, id, false);
                x += wdt + 6 + 10 * rnd(id, 34); id++;
            }
        }
    // far end of the avenue: a wall of towers across the vista
    for (int k = 0; k < 6; k++) building(W, M, S, X1 + 30 + 25 * k, X1 + 50 + 25 * k, (k % 2 ? 1.f : -1.f), 0.f, 30, 120 + 150 * rnd(k, 40), id++, false);
    // street lamps every 28 m, both sides, arm over the road
    for (float s : {-1.f, 1.f})
        for (float x = X0 + 10; x < X1; x += 28) {
            float y = 7.8f * s;
            W.box({x - 0.1f, y - 0.1f, 0.15f}, {x + 0.1f, y + 0.1f, 8.5f}, M.pole);
            W.box({x - 0.06f, std::min(y, y - 2.6f * s), 8.35f}, {x + 0.06f, std::max(y, y - 2.6f * s), 8.5f}, M.pole);
            W.box({x - 0.3f, std::min(y - 2.2f * s, y - 2.9f * s), 8.15f}, {x + 0.3f, std::max(y - 2.2f * s, y - 2.9f * s), 8.35f}, M.pole);
            W.box({x - 0.25f, std::min(y - 2.25f * s, y - 2.85f * s), 8.1f}, {x + 0.25f, std::max(y - 2.25f * s, y - 2.85f * s), 8.15f}, M.lampHead);
        }
    // elevated pedestrian bridges with light strips underneath
    for (float xb : {95.f, 230.f, 380.f}) {
        W.box({xb - 2.5f, -14, 14}, {xb + 2.5f, 14, 15.2f}, M.bridge);
        W.box({xb - 1.5f, -14, 13.95f}, {xb + 1.5f, 14, 14.0f}, M.bridgeLight);
        W.box({xb - 2.5f, -14, 15.2f}, {xb - 2.3f, 14, 16.3f}, M.darkmetal);
        W.box({xb + 2.3f, -14, 15.2f}, {xb + 2.5f, 14, 16.3f}, M.darkmetal);
        W.box({xb - 2.5f, -14, 15.15f}, {xb + 2.5f, 14, 15.25f}, M.neon[(int)xb % 6]);
    }
    // sagging cables across the street
    for (float x = X0 + 30; x < X1; x += 41) {
        float zc = 18 + 8 * rnd((int)x, 50);
        for (int k = 0; k < 12; k++) {
            float t0 = k / 12.f, t1 = (k + 1) / 12.f;
            float ya = -13.5f + 27 * t0, yb = -13.5f + 27 * t1;
            float za = zc - 2.5f * sinf(PI * t0), zb = zc - 2.5f * sinf(PI * t1);
            V3 A = {x, ya, za}, B = {x + 0.0f, yb, zb};
            V3 d = B - A; float L = len(d);
            Xf X; X.r0 = d / L; X.r1 = norm(cross(v3(0, 0, 1), X.r0)); X.r2 = cross(X.r0, X.r1);
            Xf R{{X.r0.x, X.r1.x, X.r2.x}, {X.r0.y, X.r1.y, X.r2.y}, {X.r0.z, X.r1.z, X.r2.z}, A};
            W.box({0, -0.02f, -0.02f}, {L, 0.02f, 0.02f}, M.cable, R);
        }
    }
    (void)S;
}

// ------------------------------------------------------------------ car (original design)
void build_car(Mesh& C, const Mats& M) {
    // side profile keys (x from rear -2.3 to front +2.3)
    std::vector<std::pair<float, float>> top = {{-2.34f, 0.62f}, {-2.26f, 0.8f}, {-2.0f, 0.88f}, {-1.6f, 0.95f}, {-1.0f, 1.1f}, {-0.55f, 1.19f},
                                                {0.05f, 1.19f}, {0.45f, 1.06f}, {0.8f, 0.9f}, {1.4f, 0.84f}, {2.0f, 0.7f}, {2.25f, 0.55f}, {2.36f, 0.42f}};
    std::vector<std::pair<float, float>> belt = {{-2.3f, 0.8f}, {-1.6f, 0.9f}, {-0.8f, 0.9f}, {0.5f, 0.86f}, {1.2f, 0.8f}, {2.3f, 0.5f}};
    std::vector<std::pair<float, float>> halfw = {{-2.34f, 0.62f}, {-2.2f, 0.86f}, {-1.4f, 0.99f}, {-0.3f, 0.95f}, {1.4f, 0.99f}, {2.1f, 0.92f}, {2.36f, 0.8f}};
    const float WF = 1.42f, WR = -1.38f, WRAD = 0.36f;
    auto botz = [&](float x) {
        float b = 0.17f + 0.12f * smooth(1.9f, 2.34f, x) + 0.1f * smooth(-1.95f, -2.33f, x);
        for (float xw : {WF, WR}) {
            float dx = fabsf(x - xw), R = WRAD + 0.07f;
            if (dx < R) b = std::max(b, 0.36f + sqrtf(R * R - dx * dx) * 0.98f);
        }
        return b;
    };
    const int NI = 120, NJ = 64;
    std::vector<std::vector<V3>> rings;
    for (int i = 0; i <= NI; i++) {
        float x = -2.33f + 4.67f * i / NI;
        float tz = curve(top, x), bz = botz(x), bl = curve(belt, x), hw = curve(halfw, x);
        bool cabin = x > -1.75f && x < 0.85f;
        float roofW = cabin ? 0.66f : hw;
        std::vector<V3> ring;
        for (int j = 0; j < NJ; j++) {
            float th = 2 * PI * j / NJ;            // 0 = +y side, pi/2 = top
            float c = cosf(th), s = sinf(th);
            float e = 0.42f;                       // superellipse exponent (lower = boxier)
            float yy = (c >= 0 ? 1 : -1) * powf(fabsf(c), e) * hw;
            float zc = (tz + bz) / 2, hz = (tz - bz) / 2;
            float zz = zc + (s >= 0 ? 1 : -1) * powf(fabsf(s), e * 1.6f) * hz;
            if (zz > bl) yy *= lerpf(1.f, roofW / hw, smooth(bl, tz, zz));   // tumblehome over the beltline
            ring.push_back({x, yy, zz});
        }
        rings.push_back(ring);
    }
    auto matOf = [&](V3 p, V3 n) {
        float tz = curve(top, p.x), bl = curve(belt, p.x);
        bool cabin = p.x > -1.65f && p.x < 0.78f;
        if (p.z < 0.3f) return M.trim;                               // sills / lower trim
        if (cabin && p.z > bl + 0.035f && p.z < tz - 0.035f) {
            if (fabsf(p.x + 0.42f) < 0.05f && fabsf(n.y) > 0.4f) return M.paint;   // B pillar
            return M.carglass;
        }
        if (cabin && p.z >= tz - 0.035f && fabsf(p.y) < 0.5f) return M.carglass;  // panoramic roof
        return M.paint;
    };
    C.loft(rings, matOf);
    // end caps (closed nose and tail)
    for (int e : {0, NI}) {
        V3 ctr = v3(0);
        for (auto& p : rings[e]) ctr += p;
        ctr = ctr / (float)NJ;
        for (int j = 0; j < NJ; j++) {
            V3 a = rings[e][j], b = rings[e][(j + 1) % NJ];
            if (e == 0) C.tri(ctr, b, a, M.trim); else C.tri(ctr, a, b, M.paint);
        }
    }
    // dark interior (seats, dash) so the glass shows a cabin, not the inside of the shell
    C.box({-1.5f, -0.72f, 0.3f}, {0.7f, 0.72f, 0.62f}, M.interior);
    C.box({-0.9f, -0.62f, 0.62f}, {-0.55f, -0.1f, 1.02f}, M.interior);
    C.box({-0.9f, 0.1f, 0.62f}, {-0.55f, 0.62f, 1.02f}, M.interior);
    C.box({0.35f, -0.72f, 0.62f}, {0.7f, 0.72f, 0.86f}, M.interior);
    // LED headlight blades + DRL, full-width tail bar, underglow
    for (float s : {-1.f, 1.f}) {
        Xf X = xf_mul(xf_t({2.2f, s * 0.6f, 0.64f}), xf_rz(-s * 0.28f));
        C.box({-0.03f, -0.24f, -0.025f}, {0.04f, 0.24f, 0.025f}, M.head, X);
        C.box({-0.03f, -0.22f, -0.07f}, {0.035f, 0.18f, -0.055f}, M.head, X);
    }
    C.box({-2.36f, -0.7f, 0.74f}, {-2.25f, 0.7f, 0.77f}, M.tail);
    for (float s : {-1.f, 1.f}) C.box({-2.32f, s * 0.58f - 0.16f, 0.66f}, {-2.22f, s * 0.58f + 0.14f, 0.7f}, M.tail);
    for (float s : {-1.f, 1.f}) C.box({-1.0f, s * 0.82f - 0.04f, 0.13f}, {1.0f, s * 0.82f + 0.04f, 0.15f}, M.under);
    // front splitter, rear diffuser fins, side intakes, mirrors, rear wing, exhaust
    C.box({1.9f, -0.85f, 0.16f}, {2.38f, 0.85f, 0.2f}, M.trim);
    for (float y = -0.6f; y <= 0.61f; y += 0.3f) C.box({-2.36f, y - 0.015f, 0.17f}, {-1.95f, y + 0.015f, 0.34f}, M.trim);
    for (float s : {-1.f, 1.f}) {
        for (float xs : {0.78f, -0.55f}) C.box({xs - 0.006f, s * 0.97f - 0.03f, 0.32f}, {xs + 0.006f, s * 0.97f + 0.035f, 0.86f}, M.trim);   // door seams
        C.box({0.55f, s * 0.96f - 0.04f, 0.9f}, {0.62f, s * 1.08f, 0.93f}, M.trim);
        C.box({0.5f, s * 1.06f - 0.06f, 0.88f}, {0.7f, s * 1.06f + 0.08f, 1.0f}, M.paint);
        C.box({-2.04f, s * 0.42f - 0.025f, 0.86f}, {-1.97f, s * 0.42f + 0.025f, 1.0f}, M.trim);
        C.cylinder(-2.42f, -2.3f, 0.045f, 14, M.chrome, xf_t({0, s * 0.32f, 0.3f}));
    }
    C.box({-2.22f, -0.86f, 1.0f}, {-1.92f, 0.86f, 1.025f}, M.trim);
    C.box({-2.24f, -0.88f, 0.94f}, {-2.2f, -0.82f, 1.05f}, M.trim);
    C.box({-2.24f, 0.82f, 0.94f}, {-2.2f, 0.88f, 1.05f}, M.trim);
    // dark wheel wells
    for (float xw : {WF, WR}) C.box({xw - 0.45f, -0.9f, 0.6f}, {xw + 0.45f, 0.9f, 0.82f}, M.trim);
}

void build_wheel(Mesh& Wh, const Mats& M) {
    // lathe around local x (axle); outer face at +x
    Wh.lathe({{-0.125f, 0.255f}, {-0.135f, 0.3f}, {-0.12f, 0.345f}, {-0.08f, 0.362f}, {0.08f, 0.362f}, {0.12f, 0.345f}, {0.135f, 0.3f}, {0.125f, 0.255f}}, 40, M.tire);
    Wh.lathe({{0.12f, 0.255f}, {0.1f, 0.248f}, {0.06f, 0.24f}}, 40, M.rim);                 // rim lip
    Wh.lathe({{0.02f, 0.0f}, {0.02f, 0.24f}}, 32, M.trim);                                   // dark barrel face
    for (int k = 0; k < 5; k++) {                                                            // 5 split spokes
        float a = 2 * PI * k / 5;
        for (float off : {-0.07f, 0.07f}) {
            Xf X = xf_rx(a + off);
            Wh.box({0.05f, -0.018f, 0.05f}, {0.1f, 0.018f, 0.245f}, M.rim, X);
        }
    }
    Wh.cylinder(0.06f, 0.11f, 0.06f, 16, M.chrome);                                          // hub
    Wh.cylinder(-0.02f, 0.01f, 0.2f, 32, M.darkmetal);                                       // brake disc
    Wh.box({-0.04f, -0.07f, 0.12f}, {0.04f, 0.07f, 0.23f}, M.caliper, xf_rx(0.6f));          // caliper (stays put visually: blurred anyway)
}

CarModel CAR;
}  // namespace

// ------------------------------------------------------------------ entry points
void build_scene(Scene& S, int argc, char** argv) {
    Mats M = make_mats(S);
    int world = S.mesh();   // mesh 0 = static world (light focus box applies to it)
    build_city(S, S.meshes[world], M);
    S.place(world, Instance{});
    bool procedural = false;
    for (int i = 1; i < argc; i++) if (!strcmp(argv[i], "--procedural-car")) procedural = true;
    if (!procedural) CAR = load_car_glb(S, CarMats{M.paint, M.carglass, M.trim, M.chrome, M.tire, M.rim, M.darkmetal}, "assets/library/sketchfab/sports-car-concept-edbeac/sports-car-concept.glb");
    if (CAR.ok) {
        carInst = S.place(CAR.body, Instance{});
        // blue underglow strips along the sills
        int ug = S.mesh();
        for (float sd : {-1.f, 1.f}) S.meshes[ug].box({CAR.lo.x + 0.9f, sd * 0.7f - 0.04f, 0.1f}, {CAR.hi.x - 0.9f, sd * 0.7f + 0.04f, 0.12f}, M.under);
        S.place(ug, Instance{});   // re-attached to the car in animate_scene
        underInst = (int)S.insts.size() - 1;
        for (int i = 0; i < 4; i++) {
            Instance I; I.local = xf_mul(xf_t(CAR.wheelPos[i]), xf_rz(PI / 2));
            wheelInst[i] = S.place(CAR.wheel[i], I);
        }
    } else {
        int car = S.mesh();
        build_car(S.meshes[car], M);
        carInst = S.place(car, Instance{});
        int wheel = S.mesh();
        build_wheel(S.meshes[wheel], M);
        float wx[4] = {1.42f, 1.42f, -1.38f, -1.38f}, wy[4] = {0.86f, -0.86f, 0.86f, -0.86f};
        for (int i = 0; i < 4; i++) {
            Instance I;
            I.local = xf_mul(xf_t({wx[i], wy[i], 0.362f}), xf_rz(wy[i] > 0 ? PI / 2 : -PI / 2));
            wheelInst[i] = S.place(wheel, I);
        }
    }
    S.set.w = 1920; S.set.h = 816; S.set.spp = 64; S.set.maxDepth = 4;
    S.set.fogDensity = 0.0028f; S.set.fogAlbedo = 0.8f; S.set.fogG = 0.65f;
    S.set.skyZenith = {0.003f, 0.003f, 0.01f}; S.set.skyHorizon = {0.05f, 0.025f, 0.08f};
    S.set.exposure = 0.6f; S.set.rain = 1.0f; S.set.bloom = 0.06f;
    S.set.lightLo = {-60, -60, -1}; S.set.lightHi = {400, 60, 120};   // the stretch the 8 s shot covers
}

void animate_scene(Scene& S, float t) {
    // car path: forward at SPEED with a gentle lane drift; heading follows the path
    auto pos = [&](float tt) { return v3(10 + SPEED * tt, LANE_Y + 0.35f * sinf(0.55f * tt), 0); };
    float dt = 1e-3f;
    V3 p = pos(t), v = (pos(t + dt) - pos(t)) / dt;
    float yaw = atan2f(v.y, v.x);
    Instance& C = S.insts[carInst];
    C.vel = v; C.pos0 = p - v * t; C.yaw0 = yaw; C.yawRate = 0; C.roll0 = 0.012f * sinf(0.55f * t + 1.2f);
    for (int i = 0; i < 4; i++) {
        Instance& W = S.insts[wheelInst[i]];
        W.vel = C.vel; W.pos0 = C.pos0; W.yaw0 = C.yaw0; W.roll0 = C.roll0;
        float w = SPEED / (CAR.ok ? CAR.wheelR : 0.362f);
        W.spinRate = CAR.ok ? w : ((i % 2 == 0) ? w : -w);   // model wheels share one axle direction; procedural ones are mirrored
        W.spin0 = 0;
    }
    if (underInst >= 0) { Instance& U = S.insts[underInst]; U.vel = C.vel; U.pos0 = C.pos0; U.yaw0 = C.yaw0; U.roll0 = C.roll0; }
    // spot lights: the two headlights (attached to the car) + street lamps near the camera
    S.spots.clear();
    for (float s : {-1.f, 1.f}) {
        SpotLight L; L.pos = CAR.ok ? CAR.head[s > 0] + v3(0.05f, 0, 0) : v3(2.28f, s * 0.6f, 0.64f); L.dir = norm(v3(1, -s * 0.03f, -0.07f)); L.col = v3(1.f, 1.f, 1.12f) * 260.f;
        L.cosInner = cosf(10 * PI / 180); L.cosOuter = cosf(24 * PI / 180); L.inst = carInst; S.spots.push_back(L);
    }
    for (float sd : {-1.f, 1.f})
        for (float x = -110; x < 520; x += 28) {
            if (x < p.x - 40 || x > p.x + 140) continue;
            SpotLight L; L.pos = {x, 7.8f * sd - 2.55f * sd, 8.05f}; L.dir = norm(v3(0, -0.15f * sd, -1)); L.col = v3(0.75f, 0.9f, 1.f) * 90.f;
            L.cosInner = cosf(30 * PI / 180); L.cosOuter = cosf(55 * PI / 180); L.inst = -1; S.spots.push_back(L);
        }
    // camera: low angle, tracking; orbits from the rear-left quarter toward the side over the shot
    auto cam = [&](float tt) {
        V3 cp = pos(tt);
        float k = smooth(0.f, 8.f, tt);
        V3 off = lerp(v3(-5.6f, -3.4f, 0.42f), v3(4.6f, -4.3f, 0.46f), k);
        float shake = 0.015f;
        off = off + v3(shake * sinf(tt * 13.1f), shake * sinf(tt * 17.3f + 1), shake * sinf(tt * 11.7f + 2));
        Camera c; c.pos = cp + off; c.target = cp + v3(0.6f - 0.5f * k, 0, 0.6f); c.vfov = 38; c.aperture = 0.0f; c.focus = len(off);
        return c;
    };
    S.cam0 = cam(t); S.cam1 = cam(t + S.set.shutter);
    S.set.time = t;
}
