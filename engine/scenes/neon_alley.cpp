// Scene: a narrow neon shopping street at night, eye level, looking down the road. Brick block on the left, blue-grey
// concrete block with a lit convenience store on the right, vertical neon blade signs, signs hung on gantries across
// the street, a pink-braced tower at the end. Matched to a user reference (layout/lighting); signs carry abstract
// glyphs only. Street runs along +x, left side = +y, z up.
#include <cmath>
#include <vector>
#include <algorithm>
#include "scene.h"

namespace {
float rnd(int a, int b = 0, int c = 0) { return hash1(a, b, c + 4242); }

struct AM {
    int road, line, yellow, black, sidewalk, curb, brick, brickDark, concBlue, concGrey, concDark, frame, darkGlass,
        winCool, winWarm, winDim, steel, bollard, storeLight, person, pipe, acUnit, backDark, wallEnd;
    std::vector<int> items;
};

enum { PINK, HOTPINK, CYAN, BLUE, YELLOW, RED, WHITEPINK, PURPLE, ORANGE, NCOL };
const V3 NEON[NCOL] = {{1.f, 0.18f, 0.62f}, {1.f, 0.1f, 0.45f}, {0.2f, 0.9f, 1.f}, {0.3f, 0.42f, 1.f}, {1.f, 0.78f, 0.15f},
                       {1.f, 0.16f, 0.1f}, {1.f, 0.78f, 0.92f}, {0.62f, 0.3f, 1.f}, {1.f, 0.45f, 0.08f}};
int tube[NCOL];

AM mats(Scene& S) {
    AM m;
    Material r; r.albedo = v3(0.13f, 0.13f, 0.14f); r.pattern = PAT_CONCRETE; m.road = S.mat(r);
    Material l; l.albedo = v3(0.75f); l.rough = 0.5f; m.line = S.mat(l);
    Material y; y.albedo = v3(0.75f, 0.55f, 0.04f); y.rough = 0.5f; m.yellow = S.mat(y);
    Material bk; bk.albedo = v3(0.02f); m.black = S.mat(bk);
    Material sw; sw.albedo = v3(0.28f, 0.28f, 0.3f); sw.pattern = PAT_SIDEWALK; m.sidewalk = S.mat(sw);
    Material cb; cb.albedo = v3(0.35f, 0.35f, 0.36f); cb.pattern = PAT_CONCRETE; m.curb = S.mat(cb);
    Material b; b.albedo = v3(0.34f, 0.12f, 0.08f); b.pattern = PAT_BRICK; m.brick = S.mat(b);
    Material bd; bd.albedo = v3(0.22f, 0.09f, 0.07f); bd.pattern = PAT_BRICK; m.brickDark = S.mat(bd);
    Material cbl; cbl.albedo = v3(0.22f, 0.28f, 0.34f); cbl.pattern = PAT_CONCRETE; m.concBlue = S.mat(cbl);
    Material cg; cg.albedo = v3(0.3f, 0.31f, 0.34f); cg.pattern = PAT_CONCRETE; m.concGrey = S.mat(cg);
    Material cd; cd.albedo = v3(0.12f, 0.13f, 0.16f); cd.pattern = PAT_CONCRETE; m.concDark = S.mat(cd);
    Material fr; fr.albedo = v3(0.55f, 0.57f, 0.6f); fr.rough = 0.4f; m.frame = S.mat(fr);
    Material dg; dg.albedo = v3(0.015f); dg.rough = 0.04f; dg.spec = 1.f; m.darkGlass = S.mat(dg);
    Material wc; wc.albedo = v3(0.5f); wc.emit = v3(0.78f, 0.86f, 1.f) * 0.7f; m.winCool = S.mat(wc);
    Material ww; ww.albedo = v3(0.5f); ww.emit = v3(1.f, 0.8f, 0.55f) * 0.6f; m.winWarm = S.mat(ww);
    Material wd; wd.albedo = v3(0.3f); wd.emit = v3(0.35f, 0.45f, 0.7f) * 0.35f; m.winDim = S.mat(wd);
    Material st; st.albedo = v3(0.1f, 0.1f, 0.12f); st.metal = 0.7f; st.rough = 0.45f; m.steel = S.mat(st);
    Material bo; bo.albedo = v3(0.55f, 0.04f, 0.04f); bo.rough = 0.35f; bo.spec = 0.8f; m.bollard = S.mat(bo);
    Material sl; sl.emit = v3(1.f, 0.72f, 0.38f) * 16.f; m.storeLight = S.mat(sl);
    Material pe; pe.albedo = v3(0.008f); pe.rough = 0.8f; m.person = S.mat(pe);
    Material pp; pp.albedo = v3(0.25f, 0.26f, 0.28f); pp.metal = 0.5f; pp.rough = 0.5f; m.pipe = S.mat(pp);
    Material ac; ac.albedo = v3(0.6f, 0.62f, 0.64f); ac.rough = 0.5f; m.acUnit = S.mat(ac);
    Material ba; ba.albedo = v3(0.025f, 0.025f, 0.035f); ba.rough = 0.4f; m.backDark = S.mat(ba);
    Material we; we.albedo = v3(0.08f, 0.09f, 0.12f); we.pattern = PAT_WINDOWS; we.emit = v3(1.1f); we.p0 = 3.2f; we.p1 = 2.2f; we.p2 = 0.35f; we.p3 = 3; m.wallEnd = S.mat(we);
    V3 IC[8] = {{0.8f, 0.1f, 0.1f}, {0.1f, 0.4f, 0.8f}, {0.9f, 0.8f, 0.2f}, {0.2f, 0.7f, 0.3f}, {0.9f, 0.9f, 0.9f}, {0.9f, 0.5f, 0.1f}, {0.6f, 0.2f, 0.7f}, {0.3f, 0.8f, 0.9f}};
    for (int i = 0; i < 8; i++) { Material it; it.albedo = IC[i]; it.rough = 0.35f; it.spec = 0.8f; m.items.push_back(S.mat(it)); }
    for (int i = 0; i < NCOL; i++) { Material t; t.emit = NEON[i] * 16.f; t.albedo = NEON[i]; tube[i] = S.mat(t); }
    return m;
}

int glyph_mat(Scene& S, int col, float cell, int seed, float k = 9.f) {
    Material g; g.pattern = PAT_NEON_SIGN; g.emit = NEON[col] * k; g.p0 = cell; g.p1 = (float)seed; g.p2 = 0.075f; return S.mat(g);
}
int panel_mat(Scene& S, V3 c, float k) { Material p; p.emit = c * k; p.albedo = c; return S.mat(p); }

// sign facing -x (toward the camera) in the plane x = xs: y in [y0, y0 + w], z in [z0, z0 + h].
// back: backing box material; glyph col/seed; frame tube colour (-1 none); panel: optional lit panel behind the glyphs
void sign(Scene& S, Mesh& W, const AM& M, float xs, float y0, float z0, float w, float h, int gcol, int seed, int fcol,
          int panel = -1, float gk = 9.f) {
    W.box({xs, y0, z0}, {xs + 0.22f, y0 + w, z0 + h}, panel >= 0 ? panel : M.backDark);
    float in = std::min(w, h) * 0.1f;
    float cell = std::min(w, h) - 2 * in;
    int gm = glyph_mat(S, gcol, cell, seed, gk);
    float gx = xs - 0.012f;
    W.quad({gx, y0 + w - in, z0 + in}, {gx, y0 + in, z0 + in}, {gx, y0 + in, z0 + h - in}, {gx, y0 + w - in, z0 + h - in}, gm);
    if (fcol >= 0) {
        float t = 0.05f, fx0 = xs - 0.05f, fx1 = xs - 0.01f;
        W.box({fx0, y0, z0}, {fx1, y0 + w, z0 + t}, tube[fcol]);
        W.box({fx0, y0, z0 + h - t}, {fx1, y0 + w, z0 + h}, tube[fcol]);
        W.box({fx0, y0, z0}, {fx1, y0 + t, z0 + h}, tube[fcol]);
        W.box({fx0, y0 + w - t, z0}, {fx1, y0 + w, z0 + h}, tube[fcol]);
    }
}

// window in a wall facing +y (sy = +1) or -y (sy = -1) at plane y = wy: x in [x0, x1], z in [z0, z1]
void window(Mesh& W, const AM& M, float wy, int sy, float x0, float x1, float z0, float z1, int glass, int cols = 2) {
    float d = 0.12f * sy;
    W.box({x0, std::min(wy, wy + d), z0}, {x1, std::max(wy, wy + d), z1}, glass, xf_id(), sy > 0 ? 4 : 8);
    float t = 0.06f, o = 0.04f * sy;
    float ya = std::min(wy + d, wy + d + o), yb = std::max(wy + d, wy + d + o);
    W.box({x0, ya, z0}, {x1, yb, z0 + t}, M.frame);
    W.box({x0, ya, z1 - t}, {x1, yb, z1}, M.frame);
    W.box({x0, ya, (z0 + z1) / 2 + 0.15f}, {x1, yb, (z0 + z1) / 2 + 0.15f + t}, M.frame);
    for (int i = 0; i <= cols; i++) { float x = x0 + (x1 - x0) * i / cols; W.box({x - t / 2, ya, z0}, {x + t / 2, yb, z1}, M.frame); }
    W.box({x0 - 0.08f, std::min(wy, wy + 0.18f * sy), z0 - 0.1f}, {x1 + 0.08f, std::max(wy, wy + 0.18f * sy), z0}, M.concGrey);   // sill
}

void person(Mesh& W, const AM& M, float x, float y, float h, bool hat) {
    W.box({x - 0.17f, y - 0.11f, 0.f}, {x - 0.02f, y + 0.11f, h * 0.47f}, M.person);
    W.box({x + 0.02f, y - 0.11f, 0.f}, {x + 0.17f, y + 0.11f, h * 0.47f}, M.person);
    W.box({x - 0.22f, y - 0.14f, h * 0.45f}, {x + 0.22f, y + 0.14f, h * 0.82f}, M.person);
    W.box({x - 0.1f, y - 0.1f, h * 0.83f}, {x + 0.1f, y + 0.1f, h * 0.97f}, M.person);
    if (hat) { W.box({x - 0.18f, y - 0.18f, h * 0.95f}, {x + 0.18f, y + 0.18f, h * 0.965f}, M.person); W.box({x - 0.1f, y - 0.1f, h * 0.95f}, {x + 0.1f, y + 0.1f, h * 1.03f}, M.person); }
}

void bollard(Mesh& W, const AM& M, float x, float y) {
    W.cylinder(0, 0.95f, 0.06f, 10, M.bollard, xf_mul(xf_t({x, y, 0}), xf_ry(-PI / 2)));
    W.cylinder(0.95f, 1.0f, 0.075f, 10, M.line, xf_mul(xf_t({x, y, 0}), xf_ry(-PI / 2)));
}

// road cross-section (y): left curb face y = 3.6, left building line 6.6; right curb -4.4, right building line -8.0
const float YL = 3.6f, YLB = 6.6f, YR = -4.4f, YRB = -8.0f;

void street(Mesh& W, const AM& M) {
    W.box({-10, YR, -0.2f}, {140, YL, 0}, M.road);
    W.box({-10, YL, -0.2f}, {140, YLB, 0.15f}, M.sidewalk);
    W.box({-10, YRB, -0.2f}, {140, YR, 0.15f}, M.sidewalk);
    W.box({-10, YL, 0}, {140, YL + 0.18f, 0.16f}, M.curb);
    W.box({-10, YR - 0.18f, 0}, {140, YR, 0.16f}, M.curb);
    // centre line: long dashes slightly left of the middle
    for (float x = 5; x < 130; x += 9) W.box({x, 0.15f, 0}, {x + 6, 0.27f, 0.006f}, M.line);
    // zebra crossing across the road at x 2..5.6, bars along x
    for (float y = YR + 0.4f; y < YL - 0.4f; y += 1.0f) W.box({2.0f, y, 0}, {5.6f, y + 0.5f, 0.007f}, M.line);
    // yellow/black dashed stop strip
    for (float y = YR; y < YL; y += 0.5f) W.box({7.2f, y, 0}, {7.5f, y + 0.25f, 0.007f}, M.yellow), W.box({7.2f, y + 0.25f, 0}, {7.5f, y + 0.5f, 0.007f}, M.black);
    // tactile paving at both corners
    W.box({-1.5f, YL + 0.3f, 0.15f}, {3.f, YL + 0.9f, 0.165f}, M.yellow);
    W.box({4.5f, YR - 0.9f, 0.15f}, {9.f, YR - 0.3f, 0.165f}, M.yellow);
}

void left_side(Scene& S, Mesh& W, const AM& M) {
    float y = YLB;
    // L1: brick, x -10..13, h 17, recessed dark shop at street level
    W.box({-10, y, 0}, {13, 40, 17}, M.brick, xf_id(), 63, 0);
    W.box({-6, y - 0.05f, 0.15f}, {8, y + 0.02f, 3.3f}, M.backDark);
    W.box({-10, y - 0.25f, 3.3f}, {13, y, 3.6f}, M.concGrey);   // floor band
    window(W, M, y, -1, -7.5f, -3.0f, 8.2f, 10.8f, M.winCool, 3);
    window(W, M, y, -1, -7.5f, -3.0f, 4.6f, 7.2f, M.winDim, 3);
    // bay window box at x 1..6 floors 2-3
    W.box({1.f, y - 1.0f, 4.2f}, {6.f, y, 11.6f}, M.brick);
    window(W, M, y - 1.0f, -1, 1.4f, 5.6f, 8.2f, 10.8f, M.winCool, 2);
    window(W, M, y - 1.0f, -1, 1.4f, 5.6f, 4.8f, 7.2f, M.winWarm, 2);
    window(W, M, y, -1, 8.f, 12.f, 8.2f, 10.8f, M.winDim, 2);
    window(W, M, y, -1, 8.f, 12.f, 12.6f, 15.f, M.winCool, 2);
    window(W, M, y, -1, -7.5f, -3.f, 12.6f, 15.f, M.winDim, 3);
    W.cylinder(0, 17, 0.07f, 8, M.pipe, xf_mul(xf_t({12.7f, y - 0.12f, 0}), xf_ry(-PI / 2)));   // down pipe
    // the big lit blade sign (white-pink panel, pink frame) at x 9.5
    sign(S, W, M, 9.4f, y - 2.1f, 4.0f, 1.3f, 5.6f, HOTPINK, 11, PINK, panel_mat(S, v3(1.f, 0.8f, 0.9f), 3.5f), 5.f);
    W.box({9.45f, y - 0.8f, 6.0f}, {9.55f, y, 6.1f}, M.steel), W.box({9.45f, y - 0.8f, 9.0f}, {9.55f, y, 9.1f}, M.steel);
    // small sign by the shop door
    sign(S, W, M, 11.f, y - 0.6f, 1.4f, 0.55f, 0.9f, BLUE, 12, PINK);
    // L2: darker brick, x 13..30, h 24
    W.box({13, y + 0.4f, 0}, {30, 40, 24}, M.brickDark);
    for (int f = 0; f < 5; f++) for (int b = 0; b < 4; b++) {
        float x0 = 14.f + b * 4.1f, z0 = 4.2f + f * 3.9f;
        window(W, M, y + 0.4f, -1, x0, x0 + 2.4f, z0, z0 + 2.2f, rnd(f, b, 1) < 0.35f ? M.winCool : rnd(f, b, 2) < 0.4f ? M.winWarm : M.darkGlass, 2);
    }
    sign(S, W, M, 17.5f, y - 1.4f, 5.5f, 1.0f, 6.f, ORANGE, 13, YELLOW);
    sign(S, W, M, 20.0f, y - 1.2f, 2.6f, 0.9f, 3.f, CYAN, 14, BLUE);
    sign(S, W, M, 24.5f, y - 1.1f, 4.0f, 0.8f, 4.5f, YELLOW, 15, RED);
    sign(S, W, M, 27.0f, y - 1.2f, 7.0f, 1.0f, 5.f, PINK, 16, PURPLE);
    // L3..L5 further down, concrete + signs
    float xs[4] = {30, 44, 58, 74};
    for (int i = 0; i < 3; i++) {
        float h = 18 + 10 * rnd(i, 3);
        W.box({xs[i], y + 0.2f, 0}, {xs[i + 1], 40, h}, i % 2 ? M.concDark : M.brickDark);
        for (int f = 0; f < (int)(h / 3.6f) - 1; f++) for (int b = 0; b < 3; b++) {
            float x0 = xs[i] + 1.5f + b * 4.2f, z0 = 4.f + f * 3.6f;
            if (rnd(i, f, b) < 0.5f) window(W, M, y + 0.2f, -1, x0, x0 + 2.4f, z0, z0 + 2.f, rnd(i, f, b + 9) < 0.5f ? M.winCool : M.winWarm, 2);
        }
        for (int k = 0; k < 3; k++) {
            float sx = xs[i] + 3 + 4.5f * k, sh = 3 + 4 * rnd(i, k, 5);
            sign(S, W, M, sx, y - 1.2f, 3 + 6 * rnd(i, k, 6), 0.9f, sh, (i * 3 + k) % NCOL, 20 + i * 3 + k, (i * 3 + k + 4) % NCOL);
        }
    }
}

void store(Scene& S, Mesh& W, const AM& M, float x0, float x1, float y) {
    // interior box (open front), floor, ceiling lights, shelves with products
    float d = 5.f, h = 3.4f;
    W.box({x0, y - d, 0}, {x1, y - d + 0.1f, h}, M.concGrey);                // back wall
    W.box({x0, y - d, h}, {x1, y, h + 0.1f}, M.frame);                        // ceiling
    W.box({x0, y - d, 0.15f}, {x1, y, 0.17f}, M.frame);                       // floor
    for (float x = x0 + 1.f; x < x1 - 0.5f; x += 2.2f)
        for (float yy = y - d + 1.f; yy < y - 0.5f; yy += 1.8f) W.box({x, yy, h - 0.04f}, {x + 1.4f, yy + 0.3f, h}, M.storeLight);
    // fridges on the left part (glass doors with items), shelves elsewhere
    int k = 0;
    for (float x = x0 + 0.3f; x < x1 - 0.6f; x += 1.15f, k++) {
        float sy = y - d + 0.1f;
        W.box({x, sy, 0.17f}, {x + 1.05f, sy + 0.55f, 2.2f}, M.frame);
        for (int sh = 0; sh < 5; sh++) {
            float z = 0.4f + sh * 0.38f;
            W.box({x + 0.05f, sy + 0.5f, z - 0.02f}, {x + 1.f, sy + 0.56f, z}, M.frame);
            for (int it = 0; it < 6; it++) {
                float ix = x + 0.08f + it * 0.155f, ih = 0.18f + 0.1f * rnd(k, sh, it);
                W.box({ix, sy + 0.3f, z}, {ix + 0.12f, sy + 0.52f, z + ih}, M.items[(int)(rnd(k, sh, it + 20) * 8) % 8]);
            }
        }
    }
    // centre gondola
    for (float x = x0 + 1.5f; x < x1 - 2.f; x += 3.5f) {
        W.box({x, y - 2.8f, 0.17f}, {x + 2.6f, y - 2.2f, 1.5f}, M.frame);
        for (int it = 0; it < 14; it++) for (int sh = 0; sh < 3; sh++) {
            float ix = x + 0.1f + it * 0.18f, z = 0.35f + sh * 0.4f;
            W.box({ix, y - 2.25f, z}, {ix + 0.14f, y - 2.15f, z + 0.22f}, M.items[(it * 3 + sh * 5 + (int)x) % 8]);
        }
    }
    // front: frame mullions + a lit sign band above
    for (float x = x0; x <= x1 + 0.01f; x += (x1 - x0) / 4) W.box({x - 0.06f, y - 0.06f, 0.15f}, {x + 0.06f, y + 0.06f, h}, M.frame);
    W.box({x0 - 0.2f, y - 0.1f, h}, {x1 + 0.2f, y + 0.5f, h + 0.7f}, M.frame);
    W.box({x0 - 0.2f, y + 0.5f, h + 0.05f}, {x1 + 0.2f, y + 0.52f, h + 0.65f}, panel_mat(S, v3(0.95f, 0.97f, 1.f), 1.5f));
    // posters on the glass column
    W.box({x1 - 1.2f, y + 0.07f, 0.9f}, {x1 - 0.3f, y + 0.09f, 2.2f}, panel_mat(S, v3(0.5f, 0.7f, 1.f), 0.6f));
}

void right_side(Scene& S, Mesh& W, const AM& M) {
    float y = YRB;
    // R1: corner block x 6..18 (a side street in front of it): store on the street face, dark shop + flats on the -x face
    W.box({6, -40, 3.4f}, {18, y, 23}, M.concBlue);
    W.box({6, -40, 0}, {18, y - 5.1f, 3.4f}, M.concDark);
    W.box({5.97f, -22, 0.15f}, {6.f, y - 0.5f, 3.2f}, M.backDark);
    store(S, W, M, 6.2f, 17.8f, y);
    W.box({5.4f, -22, 3.4f}, {6.f, y, 3.9f}, M.concGrey);   // canopy over the side shop
    // posters on the side shop
    W.box({5.9f, y - 2.4f, 0.7f}, {5.95f, y - 1.2f, 2.3f}, panel_mat(S, v3(0.6f, 0.7f, 1.f), 0.35f));
    W.box({5.9f, y - 4.4f, 0.9f}, {5.95f, y - 3.0f, 2.2f}, panel_mat(S, v3(0.9f, 0.5f, 0.3f), 0.3f));
    W.box({5.9f, y - 9.f, 1.0f}, {5.95f, y - 7.8f, 2.4f}, panel_mat(S, v3(0.3f, 0.6f, 1.f), 0.5f));
    for (int f = 0; f < 4; f++) {
        float z0 = 5.0f + f * 4.4f;
        // street face: windows + balcony
        window(W, M, y, 1, 7.f, 11.f, z0, z0 + 2.6f, f % 2 ? M.winCool : M.winWarm, 2);
        W.box({12.f, y, z0 - 0.5f}, {17.5f, y + 1.0f, z0 - 0.35f}, M.concGrey);
        W.box({12.f, y + 0.95f, z0 - 0.35f}, {17.5f, y + 1.0f, z0 + 0.7f}, M.frame);
        window(W, M, y, 1, 12.5f, 17.f, z0, z0 + 2.6f, f == 0 ? M.winCool : M.winDim, 2);
        // -x face: bay box + windows, AC units
        W.box({5.0f, y - 6.f, z0 - 0.6f}, {6.f, y - 1.f, z0 + 3.2f}, M.concBlue);
        W.box({4.95f, y - 5.6f, z0}, {5.0f, y - 1.4f, z0 + 2.6f}, f == 1 ? M.winCool : M.darkGlass);
        W.box({5.3f, y - 9.f, z0 + 2.8f}, {6.f, y - 8.1f, z0 + 3.4f}, M.acUnit);
        W.box({5.94f, y - 14.f, z0}, {6.f, y - 10.f, z0 + 2.6f}, f % 2 ? M.winWarm : M.darkGlass);
    }
    // blade signs on R1 (blue-framed glyph column, pink one, "square" sign, far top pink)
    sign(S, W, M, 10.0f, y + 1.3f, 3.9f, 1.1f, 5.4f, BLUE, 31, CYAN, -1, 12.f);
    sign(S, W, M, 14.6f, y + 1.3f, 5.0f, 0.95f, 4.6f, WHITEPINK, 32, PINK, -1, 10.f);
    sign(S, W, M, 15.2f, y + 0.5f, 7.0f, 2.4f, 1.6f, CYAN, 33, PURPLE, -1, 10.f);
    sign(S, W, M, 4.6f, y - 3.5f, 13.f, 1.1f, 4.8f, PINK, 34, BLUE, -1, 12.f);
    W.box({4.55f, y - 3.4f, 11.6f}, {4.8f, y - 2.5f, 12.6f}, tube[PINK]);   // round-ish disc sign below
    // pedestrian sign + pole
    W.cylinder(0, 2.6f, 0.04f, 8, M.pipe, xf_mul(xf_t({10.2f, YR - 0.5f, 0}), xf_ry(-PI / 2)));
    W.box({10.1f, YR - 0.85f, 2.6f}, {10.15f, YR - 0.15f, 3.3f}, panel_mat(S, v3(0.15f, 0.45f, 1.f), 1.5f));
    W.box({10.08f, YR - 0.6f, 2.75f}, {10.1f, YR - 0.4f, 3.15f}, panel_mat(S, v3(1.f), 2.f));
    // R2: x 16..32, h 15, white-lit windows, set forward
    W.box({18, -40, 0}, {34, y + 0.4f, 15}, M.concGrey);
    for (int f = 0; f < 3; f++) for (int b = 0; b < 4; b++) {
        float x0 = 17.f + b * 3.8f, z0 = 4.4f + f * 3.5f;
        window(W, M, y + 0.4f, 1, x0, x0 + 2.4f, z0, z0 + 2.1f, f == 1 && b < 3 ? M.winCool : rnd(f, b, 7) < 0.3f ? M.winWarm : M.darkGlass, 2);
    }
    W.box({16, y + 0.4f, 0.15f}, {32, y + 0.45f, 3.2f}, M.backDark);
    sign(S, W, M, 21.f, y + 1.5f, 4.0f, 0.9f, 4.f, RED, 35, YELLOW);
    sign(S, W, M, 27.f, y + 1.4f, 3.2f, 0.8f, 3.f, WHITEPINK, 36, PINK);
    // R3..R5
    float xs[4] = {34, 46, 60, 76};
    for (int i = 0; i < 3; i++) {
        float h = 20 + 12 * rnd(i, 4);
        W.box({xs[i], -40, 0}, {xs[i + 1], y + 0.2f, h}, i % 2 ? M.concBlue : M.concDark);
        for (int f = 0; f < (int)(h / 3.6f) - 1; f++) for (int b = 0; b < 3; b++) {
            float x0 = xs[i] + 1.5f + b * 4.2f, z0 = 4.f + f * 3.6f;
            if (rnd(i, f, b + 30) < 0.55f) window(W, M, y + 0.2f, 1, x0, x0 + 2.4f, z0, z0 + 2.f, rnd(i, f, b + 40) < 0.6f ? M.winCool : M.winWarm, 2);
        }
        for (int k = 0; k < 3; k++) {
            float sx = xs[i] + 2 + 4.5f * k, sh = 2.5f + 4 * rnd(i, k, 15);
            sign(S, W, M, sx, y + 1.3f, 3 + 5 * rnd(i, k, 16), 0.8f, sh, (i * 3 + k + 2) % NCOL, 50 + i * 3 + k, (i * 3 + k + 6) % NCOL);
        }
    }
}

// gantry: posts on both sidewalks + beam across at height z
void gantry(Mesh& W, const AM& M, float x, float z) {
    W.box({x - 0.12f, YL + 0.4f, 0}, {x + 0.12f, YL + 0.64f, z + 0.3f}, M.steel);
    W.box({x - 0.12f, YR - 0.64f, 0}, {x + 0.12f, YR - 0.4f, z + 0.3f}, M.steel);
    W.box({x - 0.12f, YR - 0.64f, z}, {x + 0.12f, YL + 0.64f, z + 0.3f}, M.steel);
    W.box({x - 0.06f, YR - 0.64f, z - 1.2f}, {x + 0.06f, YL + 0.64f, z - 1.1f}, M.steel);
}

void overhead(Scene& S, Mesh& W, const AM& M) {
    gantry(W, M, 16.f, 12.5f);
    sign(S, W, M, 16.3f, -2.2f, 13.2f, 6.f, 1.4f, WHITEPINK, 61, PINK, panel_mat(S, v3(0.9f, 0.1f, 0.5f), 0.6f), 12.f);
    sign(S, W, M, 16.3f, -1.4f, 15.0f, 5.f, 1.1f, BLUE, 62, PINK, panel_mat(S, v3(0.85f, 0.1f, 0.6f), 0.5f), 10.f);
    gantry(W, M, 26.f, 7.6f);
    // the big yellow sign with a red frame, hung from the gantry
    sign(S, W, M, 26.3f, -0.6f, 5.4f, 4.6f, 1.9f, YELLOW, 63, RED, -1, 14.f);
    sign(S, W, M, 26.3f, -1.9f, 5.6f, 1.2f, 1.5f, ORANGE, 64, -1, -1, 10.f);
    W.box({26.35f, 0.f, 7.3f}, {26.4f, 0.06f, 7.6f}, M.steel), W.box({26.35f, 3.6f, 7.3f}, {26.4f, 3.66f, 7.6f}, M.steel);
    gantry(W, M, 38.f, 8.2f);
    sign(S, W, M, 38.3f, -1.5f, 6.5f, 3.6f, 0.9f, PINK, 65, CYAN, -1, 12.f);
    sign(S, W, M, 38.3f, 2.2f, 5.6f, 1.8f, 0.7f, YELLOW, 66, -1, -1, 10.f);
    gantry(W, M, 50.f, 7.0f);
    sign(S, W, M, 50.3f, -0.5f, 5.2f, 4.0f, 1.0f, RED, 67, YELLOW, -1, 12.f);
    gantry(W, M, 62.f, 8.0f);
    sign(S, W, M, 62.3f, -2.f, 6.4f, 3.f, 0.8f, PINK, 68, -1, -1, 12.f);
    sign(S, W, M, 62.3f, 1.4f, 5.8f, 2.f, 0.7f, ORANGE, 69, -1, -1, 12.f);
    gantry(W, M, 74.f, 7.5f);
    sign(S, W, M, 74.3f, -1.f, 6.f, 3.f, 0.8f, CYAN, 70, PINK, -1, 12.f);
    // overhead cables
    for (int i = 0; i < 6; i++) { float z = 9 + i * 0.7f; W.box({10.f + i * 9, YR - 4, z}, {10.05f + i * 9, YL + 3, z + 0.03f}, M.steel); }
}

// end of the street: a low dark block across, the pink-braced tower and a pink-crowned tower behind
void backdrop(Scene& S, Mesh& W, const AM& M) {
    W.box({88, -30, 0}, {96, 30, 14}, M.wallEnd);
    W.box({76, -12, 0}, {88, 12, 9}, M.concDark);
    // tower A: x 120..142, y -6..16, h 120; pink corner tubes + X brace on the -x face
    float ax = 100, ay0 = -6, ay1 = 16, ah = 140;
    W.box({ax, ay0, 0}, {ax + 22, ay1, ah}, M.wallEnd);
    int pk = panel_mat(S, NEON[PINK], 30.f);
    W.box({ax - 0.6f, ay0 - 0.3f, 20}, {ax, ay0 + 0.3f, ah}, pk);
    W.box({ax - 0.6f, ay1 - 0.3f, 20}, {ax, ay1 + 0.3f, ah}, pk);
    for (int s = 0; s < 2; s++) {   // X: two diagonal bars from z 40 to 90
        V3 a = {ax - 0.8f, s ? ay0 : ay1, 30}, b = {ax - 0.8f, s ? ay1 : ay0, 85};
        V3 d = b - a; float L = len(d);
        Xf X = xf_mul(xf_t(a), xf_mul(xf_rx(atan2f(d.z, d.y) * (s ? 1.f : 1.f)), xf_id()));
        (void)X;
        // build the bar as a thin quad strip in the plane x = ax - 0.8
        V3 nn = norm(v3(0, -d.z, d.y)) * 0.35f;
        W.quad(a - nn * 1.6f, b - nn * 1.6f, b + nn * 1.6f, a + nn * 1.6f, pk);
        (void)L;
    }
    W.box({ax - 0.6f, ay0, 30}, {ax, ay1, 31}, pk);
    W.box({ax - 0.6f, ay0, 85}, {ax, ay1, 86}, pk);
    W.box({ax - 0.6f, ay0, 120}, {ax, ay1, 121}, pk);
    // tower B: pink crown, right of A
    float bx = 125, by0 = -22, by1 = -8, bh = 72;
    W.box({bx, by0, 0}, {bx + 20, by1, bh}, M.wallEnd);
    W.box({bx + 2, by0 + 2, bh}, {bx + 18, by1 - 2, bh + 6}, M.concDark);
    W.box({bx - 0.6f, by0, bh - 1}, {bx, by1, bh}, pk);
    W.box({bx - 0.6f, by0, bh + 5}, {bx, by1, bh + 6}, pk);
    W.box({bx - 0.6f, by0, bh - 1}, {bx, by0 + 1, bh + 6}, pk);
    W.box({bx - 0.6f, by1 - 1, bh - 1}, {bx, by1, bh + 6}, pk);
    W.box({bx + 1.4f, by0 + 4, bh + 6}, {bx + 2, by1 - 4, bh + 12}, pk);
    // horizon filler blocks
    for (int i = 0; i < 10; i++) {
        float x = 110 + 25 * rnd(i, 1), y = -60 + 120 * rnd(i, 2), w = 12 + 10 * rnd(i, 3), h = 30 + 50 * rnd(i, 4);
        if (y > -30 && y < 20) continue;
        W.box({x, y, 0}, {x + w, y + w, h}, M.wallEnd);
    }
}
}  // namespace

void build_scene(Scene& S, int, char**) {
    AM M = mats(S);
    int world = S.mesh();
    Mesh& W = S.meshes[world];
    street(W, M);
    left_side(S, W, M);
    right_side(S, W, M);
    overhead(S, W, M);
    backdrop(S, W, M);
    // street furniture
    for (float x = 4.5f; x < 30; x += 2.2f) bollard(W, M, x, YL + 0.55f);
    for (float x = 9.5f; x < 22; x += 2.4f) bollard(W, M, x, YR - 0.55f);
    W.cylinder(0, 0.85f, 0.3f, 14, M.concGrey, xf_mul(xf_t({1.2f, YL + 1.3f, 0.15f}), xf_ry(-PI / 2)));   // bin
    W.box({-4.f, YL + 0.4f, 0}, {0.5f, YLB - 0.2f, 0.75f}, M.concGrey);                                    // low wall
    W.box({13.5f, YR - 1.4f, 0.15f}, {15.5f, YR - 0.8f, 1.0f}, M.concGrey);                                 // planter block
    person(W, M, 8.6f, YR - 2.2f, 1.8f, true);
    person(W, M, 23.5f, YL + 1.2f, 1.75f, false);
    person(W, M, 26.0f, YL + 1.6f, 1.7f, false);
    person(W, M, 40.f, YR - 1.0f, 1.7f, false);
    S.place(world, Instance{});

    Settings& st = S.set;
    st.w = 1920; st.h = 1008; st.spp = 96; st.maxDepth = 4;
    st.fogDensity = 0.0025f; st.fogHeight = 40; st.fogAlbedo = 0.8f; st.fogG = 0.4f; st.fogCol = v3(0.4f, 0.55f, 1.f);
    st.sunDir = norm(v3(0.25f, 0.55f, 0.8f)); st.sunCol = v3(0.06f, 0.1f, 0.3f); st.sunCos = cosf(4.f * PI / 180);
    st.skyZenith = v3(0.003f, 0.01f, 0.05f); st.skyHorizon = v3(0.01f, 0.03f, 0.11f);
    st.exposure = 0.42f; st.rain = 0; st.bloom = 0.08f;
    st.lightLo = {-10, -12, -1}; st.lightHi = {80, 12, 30};
}

void animate_scene(Scene& S, float t) {
    S.spots.clear();
    // cool street lights over the road so the asphalt reads like the reference
    for (int i = 0; i < 4; i++) {
        float x = 12 + i * 12;
        S.spots.push_back({v3(x, 0.f, 9.f), norm(v3(0.3f, 0, -1)), v3(0.7f, 0.8f, 1.f) * 60.f, cosf(0.6f), cosf(1.0f), -1});
    }
    Camera c; c.pos = {-4.0f, -0.4f, 2.2f}; c.target = {35.f, -9.0f, 8.4f}; c.vfov = 64; c.aperture = 0.f; c.focus = 20;
    S.cam0 = S.cam1 = c;
    S.set.time = t;
}
