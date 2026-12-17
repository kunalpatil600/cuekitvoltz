// Scene: an original Japanese-style cyberpunk back street at night after rain. Wet asphalt with puddles, 3-5 storey
// plaster / brick shophouses with lit shops, shutters and printed boards, vertical neon signs (invented names,
// engine/tools/make_signs.py), paper lanterns, vending machines, AC units, power poles with a web of cables, a big old
// tree at a small shrine corner, and mega towers with a hologram screen at the end of the street.
// Textures: ambientCG (CC0). Font for the signs: Noto Sans JP (SIL OFL). Street along +x, left = +y, z up.
#include <cmath>
#include <vector>
#include <string>
#include <algorithm>
#include "scene.h"
#include "texture.h"

namespace {
int gSignV = 0, gSignH = 0;
float rnd(int a, int b = 0, int c = 0) { return hash1(a, b, c + 777); }

struct NM {
    int road, walk, curb, kerbStone, grass, dirt;
    std::vector<int> wall;          // facade materials (plaster/brick variants)
    int slab, frameAl, darkGlass, thinGlass, curtain[3], roomWarm, roomCool, roomDim, roomBack;
    int shutter, rust, wood, metalDark, concrete, pole, cable, acBody, acFan, lantern, lanternCap, pipe;
    int bark, leaf[3];
    int shopLight[3], shopBack, shelf, items[6];
    int towerWin[3], holo, holo2, steel;
    std::vector<int> neonV, neonH, boards, vend; int vendBody[2];
    std::vector<V3> neonVsz, neonHsz, boardSz;   // (w, h) in metres for each texture
};

NM mats(Scene& S) {
    NM m;
    // ground
    { PBRTex t = load_acg(S, "Asphalt031", 1024); Material a = pbr(t, 3.f, v3(0.75f), 1.f, 1.f); a.wet = 1.f; m.road = S.mat(a); }
    { PBRTex t = load_acg(S, "PavingStones081", 1024); Material a = pbr(t, 1.6f, v3(0.8f), 1.f, 1.f); a.wet = 0.7f; m.walk = S.mat(a); }
    { PBRTex t = load_acg(S, "Concrete034", 1024); Material a = pbr(t, 1.5f, v3(0.7f)); a.wet = 0.5f; m.curb = S.mat(a); m.kerbStone = m.curb;
      Material c = pbr(t, 3.f, v3(0.55f, 0.56f, 0.6f)); m.concrete = S.mat(c); m.slab = S.mat(pbr(t, 2.f, v3(0.45f))); }
    { PBRTex t = load_acg(S, "Grass004", 1024); m.grass = S.mat(pbr(t, 1.5f, v3(0.35f, 0.4f, 0.3f))); }
    m.dirt = m.grass;
    // facades
    const char* W[5] = {"PaintedPlaster017", "PaintedPlaster010", "Plaster001", "Bricks094", "Bricks085"};
    V3 tint[8] = {{0.85f, 0.82f, 0.78f}, {0.6f, 0.65f, 0.7f}, {0.8f, 0.7f, 0.6f}, {0.9f, 0.9f, 0.9f}, {0.7f, 0.75f, 0.68f}, {0.55f, 0.5f, 0.55f}, {0.85f, 0.78f, 0.7f}, {0.6f, 0.62f, 0.66f}};
    for (int i = 0; i < 8; i++) {
        PBRTex t = load_acg(S, W[i % 5], 1024);
        Material a = pbr(t, i % 5 >= 3 ? 2.0f : 3.f, tint[i], 1.f, 1.2f);
        m.wall.push_back(S.mat(a));
    }
    { PBRTex t = load_acg(S, "CorrugatedSteel007A", 1024); m.shutter = S.mat(pbr(t, 1.5f, v3(0.7f), 1.f, 1.5f)); }
    { PBRTex t = load_acg(S, "Rust009", 1024); Material a = pbr(t, 1.5f, v3(0.8f)); a.metal = 0.4f; m.rust = S.mat(a); }
    { PBRTex t = load_acg(S, "Wood049", 1024); m.wood = S.mat(pbr(t, 1.2f, v3(0.7f))); }
    { PBRTex t = load_acg(S, "Bark014", 1024); m.bark = S.mat(pbr(t, 1.2f, v3(0.75f), 1.f, 1.5f)); }
    { PBRTex t = load_acg(S, "Metal009", 1024); Material a = pbr(t, 1.f, v3(0.5f), 1.f); a.metal = 0.8f; m.metalDark = S.mat(a); m.steel = m.metalDark; }
    Material fa; fa.albedo = v3(0.55f, 0.56f, 0.58f); fa.metal = 0.8f; fa.rough = 0.35f; m.frameAl = S.mat(fa);
    Material dg; dg.albedo = v3(0.01f); dg.rough = 0.03f; dg.spec = 1.f; m.darkGlass = S.mat(dg);
    Material tg; tg.albedo = v3(0.85f, 0.9f, 0.9f); tg.glass = 1.f; m.thinGlass = S.mat(tg);
    V3 cc[3] = {{0.75f, 0.72f, 0.62f}, {0.35f, 0.42f, 0.55f}, {0.6f, 0.3f, 0.3f}};
    for (int i = 0; i < 3; i++) { Material c; c.albedo = cc[i]; c.rough = 0.9f; c.spec = 0.2f; m.curtain[i] = S.mat(c); }
    Material rw; rw.albedo = v3(0.6f); rw.emit = v3(1.f, 0.72f, 0.42f) * 2.6f; m.roomWarm = S.mat(rw);
    Material rc; rc.albedo = v3(0.6f); rc.emit = v3(0.7f, 0.82f, 1.f) * 2.4f; m.roomCool = S.mat(rc);
    Material rd; rd.albedo = v3(0.4f); rd.emit = v3(0.5f, 0.35f, 0.7f) * 0.4f; m.roomDim = S.mat(rd);
    Material rb; rb.albedo = v3(0.03f); m.roomBack = S.mat(rb);
    Material po; po.albedo = v3(0.42f, 0.42f, 0.4f); po.rough = 0.7f; m.pole = S.mat(po);
    Material cb; cb.albedo = v3(0.015f); cb.rough = 0.4f; m.cable = S.mat(cb);
    Material ab; ab.albedo = v3(0.62f, 0.62f, 0.6f); ab.rough = 0.45f; m.acBody = S.mat(ab);
    Material af; af.albedo = v3(0.05f); af.metal = 0.5f; m.acFan = S.mat(af);
    Material la; la.albedo = v3(0.9f, 0.2f, 0.1f); la.emit = v3(1.f, 0.28f, 0.08f) * 5.f; m.lantern = S.mat(la);
    Material lc; lc.albedo = v3(0.03f); m.lanternCap = S.mat(lc);
    Material pp; pp.albedo = v3(0.35f, 0.36f, 0.38f); pp.rough = 0.5f; pp.metal = 0.3f; m.pipe = S.mat(pp);
    V3 lv[3] = {{0.05f, 0.11f, 0.035f}, {0.07f, 0.13f, 0.04f}, {0.04f, 0.08f, 0.03f}};
    for (int i = 0; i < 3; i++) { Material l; l.albedo = lv[i]; l.rough = 0.45f; l.spec = 0.5f; m.leaf[i] = S.mat(l); }
    V3 sl[3] = {{1.f, 0.85f, 0.65f}, {0.85f, 0.92f, 1.f}, {1.f, 0.6f, 0.35f}};
    for (int i = 0; i < 3; i++) { Material l; l.emit = sl[i] * 12.f; m.shopLight[i] = S.mat(l); }
    Material sb; sb.albedo = v3(0.5f, 0.48f, 0.45f); sb.rough = 0.7f; m.shopBack = S.mat(sb);
    Material sh; sh.albedo = v3(0.6f); sh.metal = 0.6f; sh.rough = 0.4f; m.shelf = S.mat(sh);
    V3 ic[6] = {{0.8f, 0.1f, 0.1f}, {0.1f, 0.35f, 0.8f}, {0.9f, 0.8f, 0.2f}, {0.2f, 0.7f, 0.3f}, {0.9f, 0.9f, 0.9f}, {0.9f, 0.45f, 0.1f}};
    for (int i = 0; i < 6; i++) { Material it; it.albedo = ic[i]; it.rough = 0.4f; it.spec = 0.7f; m.items[i] = S.mat(it); }
    for (int i = 0; i < 3; i++) {
        Material w; w.albedo = v3(0.06f + 0.03f * i, 0.07f + 0.03f * i, 0.1f + 0.03f * i); w.emit = v3(1.3f);
        w.pattern = PAT_WINDOWS; w.p0 = 3.6f; w.p1 = 1.6f + 0.6f * i; w.p2 = 0.4f; w.p3 = (float)i; m.towerWin[i] = S.mat(w);
    }
    Material h1; h1.pattern = PAT_POSTER; h1.emit = v3(0.2f, 0.7f, 1.f) * 0.9f; h1.albedo = v3(1.f, 0.2f, 0.7f); h1.p0 = 40; h1.p1 = 70; h1.p2 = 17; m.holo = S.mat(h1);
    Material h2; h2.pattern = PAT_POSTER; h2.emit = v3(1.f, 0.35f, 0.2f) * 1.0f; h2.albedo = v3(0.6f, 0.2f, 1.f); h2.p0 = 50; h2.p1 = 28; h2.p2 = 5; m.holo2 = S.mat(h2);
    // signs: textures from make_signs.py (pixel size -> metres)
    struct SD { const char* n; int w, h; };
    SD nv[] = {{"n_ramen_v", 180, 720}, {"n_izakaya_v", 180, 560}, {"n_repair_v", 180, 720}, {"n_hotel_v", 180, 860}, {"n_karaoke_v", 170, 680}, {"n_yakkyoku_v", 180, 400}, {"n_bar_v", 150, 450}};
    for (auto& d : nv) {
        int t = load_tex(S, std::string("engine/assets/signs/") + d.n + ".png", d.w, d.h);
        float wm = 0.75f, hm = wm * d.h / d.w;
        Material a; a.tEmit = t; a.emit = v3(14.f); a.albedo = v3(0.02f); a.rough = 0.3f; a.tileU = wm; a.tileV = hm;
        m.neonV.push_back(S.mat(a)); m.neonVsz.push_back(v3(wm, hm, 0));
    }
    SD nh[] = {{"n_neon", 768, 224}, {"n_open", 384, 160}, {"n_yoichi", 512, 384}, {"n_ryu", 320, 320}, {"n_cyber", 512, 320}};
    for (auto& d : nh) {
        int t = load_tex(S, std::string("engine/assets/signs/") + d.n + ".png", d.w, d.h);
        float hm = d.h > 300 ? 1.3f : 0.8f, wm = hm * d.w / d.h;
        Material a; a.tEmit = t; a.emit = v3(12.f); a.albedo = v3(0.02f); a.tileU = wm; a.tileV = hm;
        m.neonH.push_back(S.mat(a)); m.neonHsz.push_back(v3(wm, hm, 0));
    }
    SD bd[] = {{"b_ramen", 1024, 256}, {"b_denki", 1024, 256}, {"b_yakkyoku", 1024, 256}, {"b_sushi", 768, 256}, {"b_pachi", 1024, 256}, {"b_kissa", 768, 224}};
    for (auto& d : bd) {
        int t = load_tex(S, std::string("engine/assets/signs/") + d.n + ".png", d.w, d.h);
        Material a; a.tAlb = t; a.tEmit = t; a.albedo = v3(0.8f); a.emit = v3(0.9f); a.rough = 0.35f; a.spec = 0.6f;
        m.boards.push_back(S.mat(a)); m.boardSz.push_back(v3((float)d.w / d.h, 1, 0));
    }
    for (int i = 0; i < 2; i++) {
        int t = load_tex(S, std::string("engine/assets/signs/v_vend") + std::to_string(i + 1) + ".png", 360, 640);
        Material a; a.tAlb = t; a.tEmit = t; a.albedo = v3(0.8f); a.emit = v3(2.2f); a.rough = 0.1f; a.spec = 1.f; a.tileU = 0.9f; a.tileV = 1.6f;
        m.vend.push_back(S.mat(a));
    }
    { Material a; a.albedo = v3(0.6f, 0.05f, 0.05f); a.rough = 0.3f; a.spec = 0.8f; m.vendBody[0] = S.mat(a);
      Material b; b.albedo = v3(0.05f, 0.2f, 0.55f); b.rough = 0.3f; b.spec = 0.8f; m.vendBody[1] = S.mat(b); }
    return m;
}

// textured quad that shows a whole texture once: material tile = (w, h); a->b = image left->right, a->d = up
void tquad(Mesh& W, V3 a, V3 b, V3 d, int mat) { W.quad(a, b, b + (d - a), d, mat); }

// ------------------------------------------------------------------ street-facing facade helpers
// A facade lies in the plane y = fy, facing the street (sy = -1 for the left side at +y, +1 for the right side at -y).
// "along" coordinate x; outward = sy (towards the street).
struct Fac { float fy; int sy; };
V3 FP(const Fac& F, float x, float out, float z) { return {x, F.fy + F.sy * out, z}; }
void fbox(Mesh& W, const Fac& F, float x0, float x1, float o0, float o1, float z0, float z1, int m) {
    float ya = F.fy + F.sy * o0, yb = F.fy + F.sy * o1;
    W.box({x0, std::min(ya, yb), z0}, {x1, std::max(ya, yb), z1}, m);
}
// a quad on the facade plane (offset out), u along +x for the left side and -x for the right side (reads correctly)
void fquad(Mesh& W, const Fac& F, float x0, float x1, float out, float z0, float z1, int m) {
    if (F.sy < 0) W.quad(FP(F, x0, out, z0), FP(F, x1, out, z0), FP(F, x1, out, z1), FP(F, x0, out, z1), m);
    else W.quad(FP(F, x1, out, z0), FP(F, x0, out, z0), FP(F, x0, out, z1), FP(F, x1, out, z1), m);
}

void window(Mesh& W, const NM& M, const Fac& F, float x0, float x1, float z0, float z1, int id) {
    float dep = 0.35f;
    // recess: room back panel (lit or dark), curtain, thin glass at the front, aluminium frame, sill, maybe AC/railing
    float r = rnd(id, 1);
    int room = r < 0.35f ? M.roomWarm : r < 0.55f ? M.roomCool : r < 0.7f ? M.roomDim : M.roomBack;
    fquad(W, F, x0, x1, -dep, z0, z1, room);
    fbox(W, F, x0 - 0.02f, x0, -dep, 0, z0, z1, M.slab); fbox(W, F, x1, x1 + 0.02f, -dep, 0, z0, z1, M.slab);
    fbox(W, F, x0, x1, -dep, 0, z1 - 0.02f, z1, M.slab); fbox(W, F, x0, x1, -dep, 0, z0, z0 + 0.02f, M.slab);
    float cf = rnd(id, 2);
    if (cf < 0.6f) {   // curtains drawn part way from one side, or a blind from the top
        int cm = M.curtain[(int)(rnd(id, 3) * 3) % 3];
        if (cf < 0.3f) fquad(W, F, x0, x0 + (x1 - x0) * (0.25f + 0.5f * rnd(id, 4)), -dep + 0.06f, z0, z1, cm);
        else fquad(W, F, x0, x1, -dep + 0.06f, z1 - (z1 - z0) * (0.2f + 0.5f * rnd(id, 5)), z1, cm);
    }
    fquad(W, F, x0, x1, -0.1f, z0, z1, M.thinGlass);
    float t = 0.05f;
    fbox(W, F, x0, x1, -0.12f, -0.04f, z0, z0 + t, M.frameAl); fbox(W, F, x0, x1, -0.12f, -0.04f, z1 - t, z1, M.frameAl);
    fbox(W, F, x0, x0 + t, -0.12f, -0.04f, z0, z1, M.frameAl); fbox(W, F, x1 - t, x1, -0.12f, -0.04f, z0, z1, M.frameAl);
    fbox(W, F, (x0 + x1) / 2 - t / 2, (x0 + x1) / 2 + t / 2, -0.12f, -0.04f, z0, z1, M.frameAl);
    fbox(W, F, x0 - 0.08f, x1 + 0.08f, 0, 0.12f, z0 - 0.08f, z0, M.slab);
    if (rnd(id, 6) < 0.35f) {   // railing balconette (rusty)
        fbox(W, F, x0 - 0.1f, x1 + 0.1f, 0.25f, 0.3f, z0 + 0.85f, z0 + 0.9f, M.rust);
        for (float x = x0; x <= x1 + 0.01f; x += 0.12f) fbox(W, F, x, x + 0.02f, 0.26f, 0.28f, z0, z0 + 0.88f, M.rust);
        fbox(W, F, x0 - 0.1f, x1 + 0.1f, 0, 0.32f, z0 - 0.06f, z0, M.slab);
    }
}

void ac_unit(Mesh& W, const NM& M, const Fac& F, float x, float z) {
    fbox(W, F, x, x + 0.8f, 0.02f, 0.3f, z, z + 0.55f, M.acBody);
    // fan grille: dark disc approximated by a box + a few bars
    fbox(W, F, x + 0.1f, x + 0.5f, 0.3f, 0.31f, z + 0.08f, z + 0.47f, M.acFan);
    for (int i = 0; i < 4; i++) fbox(W, F, x + 0.1f, x + 0.5f, 0.31f, 0.32f, z + 0.12f + i * 0.1f, z + 0.13f + i * 0.1f, M.acBody);
    fbox(W, F, x + 0.05f, x + 0.1f, 0, 0.3f, z - 0.06f, z, M.rust); fbox(W, F, x + 0.7f, x + 0.75f, 0, 0.3f, z - 0.06f, z, M.rust);
    // drain pipe running down
    fbox(W, F, x + 0.76f, x + 0.79f, 0.04f, 0.07f, 0.4f, z, M.pipe);
}

void lantern(Mesh& W, const NM& M, V3 p, float r = 0.22f) {
    std::vector<std::pair<float, float>> prof;
    for (int i = 0; i <= 8; i++) { float t = (float)i / 8; prof.push_back({-r * 1.3f + t * r * 2.6f, r * (0.55f + 0.45f * sinf(t * PI))}); }
    W.lathe(prof, 12, M.lantern, xf_mul(xf_t(p), xf_ry(-PI / 2)));
    W.cylinder(r * 1.3f, r * 1.45f, r * 0.55f, 10, M.lanternCap, xf_mul(xf_t(p), xf_ry(-PI / 2)));
    W.cylinder(-r * 1.45f, -r * 1.3f, r * 0.55f, 10, M.lanternCap, xf_mul(xf_t(p), xf_ry(-PI / 2)));
}

// a shophouse on one side of the street: x0..x1 along, height h, depth 12
void shophouse(Scene& S, Mesh& W, const NM& M, const Fac& F, float x0, float x1, float h, int id) {
    float fy = F.fy;
    int wm = M.wall[id % M.wall.size()];
    float back = fy - F.sy * 14;
    W.box({x0, std::min(fy, back), 3.4f}, {x1, std::max(fy, back), h}, wm);
    { float sb = fy - F.sy * 4.5f; W.box({x0, std::min(sb, back), 0}, {x1, std::max(sb, back), 3.4f}, M.concrete); }
    // parapet + roof clutter (water tank, railing)
    fbox(W, F, x0, x1, 0, 0.25f, h, h + 0.9f, wm);
    if (rnd(id, 30) < 0.6f) {
        float cx = x0 + (x1 - x0) * (0.3f + 0.4f * rnd(id, 31));
        W.cylinder(h + 0.9f, h + 2.4f, 0.65f, 14, M.slab, xf_mul(xf_t({cx, fy - F.sy * 3.f, 0}), xf_ry(-PI / 2)));
    }
    // ground floor shop: recessed 0.9 m, lit interior
    float rec = 0.9f, sd = 4.5f, gz = 3.3f;
    int light = M.shopLight[id % 3];
    fbox(W, F, x0 + 0.25f, x1 - 0.25f, -sd, -sd + 0.1f, 0, gz, M.shopBack);                 // back wall
    fbox(W, F, x0 + 0.25f, x1 - 0.25f, -sd, -rec, gz - 0.05f, gz, M.slab);                   // ceiling
    fbox(W, F, x0 + 0.25f, x1 - 0.25f, -sd, -rec, 0, 0.05f, M.slab);                          // floor
    fbox(W, F, x0 + 0.1f, x0 + 0.25f, -sd, 0, 0, gz, wm); fbox(W, F, x1 - 0.25f, x1 - 0.1f, -sd, 0, 0, gz, wm);
    for (float x = x0 + 0.8f; x < x1 - 0.8f; x += 1.6f) fbox(W, F, x, x + 1.0f, -sd + 0.6f, -sd + 0.75f, gz - 0.08f, gz - 0.05f, light);
    // shelves with goods along the back and one side
    for (float x = x0 + 0.5f; x < x1 - 0.9f; x += 1.0f) {
        fbox(W, F, x, x + 0.9f, -sd + 0.1f, -sd + 0.5f, 0, 2.1f, M.shelf);
        for (int s = 0; s < 4; s++) for (int k = 0; k < 5; k++) {
            float ix = x + 0.05f + k * 0.17f, z = 0.25f + s * 0.48f, ih = 0.15f + 0.15f * rnd(id, s, k + (int)(x * 7));
            fbox(W, F, ix, ix + 0.13f, -sd + 0.15f, -sd + 0.45f, z, z + ih, M.items[(int)(rnd(id, s * 9 + k, (int)x) * 6) % 6]);
        }
    }
    float st = rnd(id, 7);
    if (st < 0.35f) {   // shutter half down
        float sz = 1.4f + 1.2f * rnd(id, 8);
        fquad(W, F, x0 + 0.25f, x1 - 0.25f, -rec + 0.05f, sz, gz, M.shutter);
        fbox(W, F, x0 + 0.25f, x1 - 0.25f, -rec, -rec + 0.25f, gz - 0.05f, gz + 0.15f, M.metalDark);
    } else {           // glazed front with mullions + door
        fquad(W, F, x0 + 0.25f, x1 - 0.25f, -rec, 0.05f, gz - 0.3f, M.thinGlass);
        for (float x = x0 + 0.25f; x <= x1 - 0.2f; x += (x1 - x0 - 0.5f) / 3) fbox(W, F, x - 0.03f, x + 0.03f, -rec - 0.03f, -rec + 0.03f, 0, gz, M.frameAl);
    }
    fbox(W, F, x0, x1, 0, 0.6f, gz, gz + 0.12f, M.slab);   // canopy slab
    // printed board above the shop (backlit)
    int bi = id % (int)M.boards.size();
    float bw = std::min(x1 - x0 - 0.4f, M.boardSz[bi].x * 1.0f), bh = bw / M.boardSz[bi].x;
    if (bh > 1.2f) { bh = 1.2f; bw = bh * M.boardSz[bi].x; }
    float bx = (x0 + x1) / 2 - bw / 2;
    Material bm = S.mats[M.boards[bi]]; bm.tileU = bw; bm.tileV = bh; int bmi = S.mat(bm);
    fbox(W, F, bx - 0.05f, bx + bw + 0.05f, 0.1f, 0.3f, gz + 0.15f, gz + 0.25f + bh, M.metalDark);
    fquad(W, F, bx, bx + bw, 0.31f, gz + 0.2f, gz + 0.2f + bh, bmi);
    // upper floors: windows, AC units, pipes
    int floors = (int)((h - 3.6f) / 3.0f);
    int nb = std::max(1, (int)((x1 - x0) / 2.6f));
    float bayw = (x1 - x0) / nb;
    for (int f = 0; f < floors; f++) {
        float z0 = 4.4f + f * 3.0f;
        fbox(W, F, x0, x1, 0, 0.1f, z0 - 0.75f, z0 - 0.6f, M.slab);   // floor line
        for (int b = 0; b < nb; b++) {
            float wx0 = x0 + b * bayw + bayw * 0.18f, wx1 = x0 + (b + 1) * bayw - bayw * 0.18f;
            window(W, M, F, wx0, wx1, z0, z0 + 1.6f, id * 100 + f * 10 + b);
            if (rnd(id, f, b + 50) < 0.3f) ac_unit(W, M, F, wx1 + 0.05f > x1 - 0.85f ? wx0 - 0.9f : wx1 + 0.05f, z0 - 0.4f);
        }
    }
    // vertical neon blade at one end of the facade (faces -x, readable from the street)
    if (rnd(id, 9) < 0.75f) {
        int k = (gSignV++) % (int)M.neonV.size();
        float w = M.neonVsz[k].x, hs = M.neonVsz[k].y;
        float zb = 4.0f + 3.f * rnd(id, 11);
        if (zb + hs > h) zb = std::max(3.6f, h - hs - 0.3f);
        float sx = x0 + 0.4f, yo = 0.5f;   // sign plane x = sx, from out 0.5 to 0.5 + w
        float ya = F.fy + F.sy * (yo + w), yb = F.fy + F.sy * yo;
        // facing -x: image left -> right must run towards -y as seen from -x, i.e. from larger y to smaller y
        float yL = std::max(ya, yb), yR = std::min(ya, yb);
        W.box({sx, yR - 0.04f, zb - 0.06f}, {sx + 0.18f, yL + 0.04f, zb + hs + 0.06f}, M.metalDark);
        tquad(W, {sx - 0.01f, yL, zb}, {sx - 0.01f, yR, zb}, {sx - 0.01f, yL, zb + hs}, M.neonV[k]);
        W.box({sx + 0.05f, std::min(F.fy, yb), zb + 0.3f}, {sx + 0.1f, std::max(F.fy, yb), zb + 0.36f}, M.metalDark);
        W.box({sx + 0.05f, std::min(F.fy, yb), zb + hs - 0.36f}, {sx + 0.1f, std::max(F.fy, yb), zb + hs - 0.3f}, M.metalDark);
    }
    // flat neon sign on the facade
    if (rnd(id, 12) < 0.55f) {
        int k = (gSignH++) % (int)M.neonH.size();
        float w = M.neonHsz[k].x, hs = M.neonHsz[k].y;
        if (w < x1 - x0 - 1.f) {
            float cx = x0 + 0.5f + (x1 - x0 - 1.f - w) * rnd(id, 14), z = gz + 1.6f + 1.4f * rnd(id, 15);
            if (z + hs < h - 0.5f) { fbox(W, F, cx - 0.05f, cx + w + 0.05f, 0, 0.12f, z - 0.05f, z + hs + 0.05f, M.roomBack); fquad(W, F, cx, cx + w, 0.13f, z, z + hs, M.neonH[k]); }
        }
    }
    // lanterns along the canopy on some shops
    if (rnd(id, 16) < 0.45f) for (float x = x0 + 0.6f; x < x1 - 0.4f; x += 0.9f) lantern(W, M, FP(F, x, 0.45f, gz - 0.35f));
    // downpipe
    fbox(W, F, x1 - 0.18f, x1 - 0.1f, 0.02f, 0.1f, 0, h, M.pipe);
}

// ------------------------------------------------------------------ tree
struct Br { V3 p, d; float len, r; int depth; };
void branch_seg(Mesh& W, int mat, V3 a, V3 b, float ra, float rb, float v0) {
    V3 ax = norm(b - a), t, bb; onb(ax, t, bb);
    const int n = 10;
    float L = len(b - a);
    for (int i = 0; i < n; i++) {
        float a0 = 2 * PI * i / n, a1 = 2 * PI * (i + 1) / n;
        V3 d0 = t * cosf(a0) + bb * sinf(a0), d1 = t * cosf(a1) + bb * sinf(a1);
        V3 p00 = a + d0 * ra, p10 = a + d1 * ra, p01 = b + d0 * rb, p11 = b + d1 * rb;
        float u0 = a0 * ra * 1.2f, u1 = a1 * ra * 1.2f;
        W.tri_n(p00, p10, p11, d0, d1, d1, mat, u0, v0, u1, v0, u1, v0 + L);
        W.tri_n(p00, p11, p01, d0, d1, d0, mat, u0, v0, u1, v0 + L, u0, v0 + L);
    }
}
void leaves(Mesh& W, const NM& M, V3 c, float rad, int seed, int count) {
    for (int i = 0; i < count; i++) {
        float u = rnd(seed, i, 1), v = rnd(seed, i, 2), w = rnd(seed, i, 3);
        float th = 2 * PI * u, ph = acosf(2 * v - 1), rr = rad * cbrtf(w);
        V3 p = c + v3(sinf(ph) * cosf(th), sinf(ph) * sinf(th), cosf(ph) * 0.6f) * rr;
        V3 nrm = norm(v3(rnd(seed, i, 4) - 0.5f, rnd(seed, i, 5) - 0.5f, rnd(seed, i, 6) * 0.8f + 0.2f));
        V3 t, b; onb(nrm, t, b);
        float s = 0.09f + 0.05f * rnd(seed, i, 7);
        int m = M.leaf[(int)(rnd(seed, i, 8) * 3) % 3];
        V3 tip = p + t * s * 1.6f, l = p + b * s * 0.5f + t * s * 0.6f, r = p - b * s * 0.5f + t * s * 0.6f;
        W.tri(p, r, tip, m); W.tri(p, tip, l, m);
    }
}
void tree(Mesh& W, const NM& M, V3 base, int seed) {
    std::vector<Br> st;
    st.push_back({base, norm(v3(0.05f, 0.32f, 1)), 4.6f, 0.75f, 0});
    int leafSeed = seed * 1000;
    while (!st.empty()) {
        Br b = st.back(); st.pop_back();
        // segment the branch with a slight random bend
        int segs = 4;
        V3 p = b.p, d = b.d; float r = b.r, v = 0;
        for (int i = 0; i < segs; i++) {
            float rn = b.r * (1.f - 0.35f * (i + 1) / segs);
            V3 q = p + d * (b.len / segs);
            branch_seg(W, M.bark, p, q, r, rn, v);
            v += b.len / segs; p = q; r = rn;
            d = norm(d + v3(rnd(seed, b.depth * 31 + i, 1) - 0.5f, rnd(seed, b.depth * 37 + i, 2) - 0.5f, 0.15f) * 0.25f);
            seed++;
        }
        if (b.depth >= 4 || r < 0.03f) { leaves(W, M, p, 0.9f, leafSeed++, 110); continue; }
        if (b.depth >= 3) leaves(W, M, p, 0.7f, leafSeed++, 50);
        int kids = b.depth == 0 ? 4 : 3;
        for (int k = 0; k < kids; k++) {
            float az = 2 * PI * (k + rnd(seed, k, 3) * 0.6f) / kids, el = 0.45f + 0.35f * rnd(seed, k, 4) + (b.depth == 0 ? 0.1f : 0.f);
            V3 t, bb; onb(d, t, bb);
            V3 nd = norm(d * cosf(el) + (t * cosf(az) + bb * sinf(az)) * sinf(el) * 1.3f + v3(0, 0.35f, 0.12f));
            st.push_back({p, nd, b.len * (0.72f + 0.15f * rnd(seed, k, 5)), r * 0.72f, b.depth + 1});
        }
        seed += 7;
    }
}

// ------------------------------------------------------------------ poles + cables
void catenary(Mesh& W, int mat, V3 a, V3 b, float sag, float r = 0.012f) {
    const int n = 12;
    for (int i = 0; i < n; i++) {
        float t0 = (float)i / n, t1 = (float)(i + 1) / n;
        V3 p0 = a + (b - a) * t0, p1 = a + (b - a) * t1;
        p0.z -= sag * 4 * t0 * (1 - t0); p1.z -= sag * 4 * t1 * (1 - t1);
        V3 d = p1 - p0; float L = len(d);
        V3 ax = d / L, t, bb; onb(ax, t, bb);
        Xf X; X.r0 = {ax.x, t.x, bb.x}; X.r1 = {ax.y, t.y, bb.y}; X.r2 = {ax.z, t.z, bb.z}; X.t = p0;
        W.cylinder(0, L, r, 4, mat, X, false);
    }
}
void power_pole(Mesh& W, const NM& M, float x, float y, std::vector<V3>& tops) {
    W.cylinder(0, 10.5f, 0.17f, 12, M.pole, xf_mul(xf_t({x, y, 0}), xf_ry(-PI / 2)));
    for (int k = 0; k < 2; k++) {
        float z = 9.2f - k * 1.1f;
        W.box({x - 0.06f, y - 0.9f, z}, {x + 0.06f, y + 0.9f, z + 0.1f}, M.metalDark);
        for (int j = -1; j <= 1; j++) tops.push_back({x, y + j * 0.8f, z + 0.15f});
    }
    W.cylinder(6.4f, 7.5f, 0.32f, 12, M.pole, xf_mul(xf_t({x, y + (y > 0 ? -0.45f : 0.45f), 0}), xf_ry(-PI / 2)));   // transformer
    W.box({x - 0.15f, y - 0.2f, 2.2f}, {x + 0.15f, y + 0.2f, 2.9f}, M.acBody);   // meter box
}

void vending(Mesh& W, const NM& M, const Fac& F, float x, int k) {
    fbox(W, F, x, x + 1.0f, 0.05f, 0.8f, 0, 1.85f, M.vendBody[k % 2]);
    fquad(W, F, x + 0.05f, x + 0.95f, 0.81f, 0.15f, 1.75f, M.vend[k % 2]);
}
}  // namespace

void build_scene(Scene& S, int, char**) {
    NM M = mats(S);
    int world = S.mesh();
    Mesh& W = S.meshes[world];
    const float RL = 3.0f, RR = -3.0f, BL = 4.6f, BR = -4.6f;
    // street
    W.box({-20, RR, -0.3f}, {160, RL, 0}, M.road);
    W.box({-20, RL, -0.3f}, {160, 40, 0.14f}, M.walk);
    W.box({-20, -40, -0.3f}, {160, RR, 0.14f}, M.walk);
    W.box({-20, RL, 0}, {160, RL + 0.15f, 0.15f}, M.curb);
    W.box({-20, RR - 0.15f, 0}, {160, RR, 0.15f}, M.curb);
    // painted lines: faded white edge lines + a stop line
    Material ln; ln.albedo = v3(0.6f); ln.rough = 0.5f; ln.wet = 0.8f; int lm = S.mat(ln);
    W.box({-20, RL - 0.35f, 0}, {160, RL - 0.25f, 0.004f}, lm);
    W.box({-20, RR + 0.25f, 0}, {160, RR + 0.35f, 0.004f}, lm);
    W.box({6.5f, RR + 0.3f, 0}, {6.9f, 0.f, 0.004f}, lm);
    // manhole
    W.cylinder(0, 0.006f, 0.4f, 20, M.metalDark, xf_mul(xf_t({12.f, -1.2f, 0}), xf_ry(-PI / 2)));

    // left side (+y) and right side (-y) shophouses
    Fac FL{BL, -1}, FR{BR, +1};
    float x = -6; int id = 0;
    while (x < 95) {
        float w = 5.5f + 4.f * rnd(id, 1), h = 9.f + 9.f * rnd(id, 2);
        Fac f = FL; f.fy += 0.5f * rnd(id, 3);
        shophouse(S, W, M, f, x, x + w, h, id);
        x += w; id++;
    }
    x = -6;
    while (x < 95) {
        float w = 5.5f + 4.f * rnd(id, 1), h = 9.f + 10.f * rnd(id, 2);
        if (x < 19 && x + w > 10) { // the shrine corner with the big tree: gap x 15..25
            if (x < 10) { shophouse(S, W, M, FR, x, 10, h, id); }
            x = 22; id++; continue;
        }
        Fac f = FR; f.fy -= 0.5f * rnd(id, 3);
        shophouse(S, W, M, f, x, x + w, h, id);
        x += w; id++;
    }
    // shrine corner: low stone wall, a grass/earth bed, the tree, a stone lantern, a taller block behind
    W.box({10, -12, 0}, {22, BR, 0.25f}, M.grass);
    W.box({10, BR - 0.3f, 0}, {14.8f, BR, 0.7f}, M.concrete); W.box({16.2f, BR - 0.3f, 0}, {22, BR, 0.7f}, M.concrete);
    W.box({10, -12, 0}, {10.3f, BR, 0.7f}, M.concrete);
    W.box({21.7f, -12, 0}, {22, BR, 0.7f}, M.concrete);
    for (int i = 0; i < 2; i++) {   // simple torii-like gate in dark red-painted wood
        Material tr; tr.albedo = v3(0.45f, 0.06f, 0.04f); tr.rough = 0.5f; int tm = S.mat(tr);
        W.cylinder(0, 3.4f, 0.12f, 10, tm, xf_mul(xf_t({14.7f, BR - 1.0f, 0}), xf_ry(-PI / 2)));
        W.cylinder(0, 3.4f, 0.12f, 10, tm, xf_mul(xf_t({16.3f, BR - 1.0f, 0}), xf_ry(-PI / 2)));
        W.box({14.1f, BR - 1.15f, 3.1f}, {16.9f, BR - 0.85f, 3.3f}, tm);
        W.box({13.9f, BR - 1.2f, 3.45f}, {17.1f, BR - 0.8f, 3.65f}, M.lanternCap);
        break;
    }
    lantern(W, M, {14.1f, BR - 0.7f, 2.4f}, 0.25f); lantern(W, M, {16.9f, BR - 0.7f, 2.4f}, 0.25f);
    tree(W, M, {17.5f, -7.8f, 0.25f}, 11);
    W.box({10, -40, 0}, {22, -12, 26}, M.wall[5]);
    for (int f = 0; f < 6; f++) for (int b = 0; b < 3; b++) window(W, M, Fac{-12.f, +1}, 11.f + b * 3.6f, 13.f + b * 3.6f, 4.f + f * 3.4f, 5.7f + f * 3.4f, 9000 + f * 10 + b);

    // vending machines + clutter on the pavements
    vending(W, M, FL, 7.f, 0); vending(W, M, FL, 8.05f, 1);
    vending(W, M, FR, 30.f, 1);
    for (int i = 0; i < 6; i++) {   // bins, crates, bikes' worth of boxes
        float bx = 4 + 13 * i + 3 * rnd(i, 70); float by = (i % 2 ? RL + 0.6f : RR - 1.0f);
        W.box({bx, by, 0.14f}, {bx + 0.6f, by + 0.45f, 0.14f + 0.5f + 0.4f * rnd(i, 71)}, i % 3 ? M.wood : M.shutter);
    }
    // power poles both sides + cable web
    std::vector<V3> tops;
    std::vector<std::vector<V3>> poleTops;
    for (int i = 0; i < 6; i++) {
        float px = 3 + i * 16.f; float py = (i % 2 ? RL + 0.7f : RR - 0.7f);
        std::vector<V3> t; power_pole(W, M, px, py, t); poleTops.push_back(t);
    }
    for (size_t i = 0; i + 1 < poleTops.size(); i++)
        for (size_t j = 0; j < poleTops[i].size(); j++) catenary(W, M.cable, poleTops[i][j], poleTops[i + 1][j % poleTops[i + 1].size()], 0.5f + 0.3f * rnd((int)i, (int)j, 80));
    for (size_t i = 0; i < poleTops.size(); i++) for (int k = 0; k < 4; k++) {   // service drops to the buildings
        V3 a = poleTops[i][k % poleTops[i].size()];
        float side = a.y > 0 ? BL : BR;
        V3 b = {a.x - 4 + 8 * rnd((int)i, k, 81), side, 5.5f + 3 * rnd((int)i, k, 82)};
        catenary(W, M.cable, a, b, 0.35f);
    }
    for (int k = 0; k < 10; k++) {   // cables strung across the street between facades
        float cx = 2 + 9 * k + 3 * rnd(k, 83);
        catenary(W, M.cable, {cx, BL, 6.5f + 3 * rnd(k, 84)}, {cx + 2 * rnd(k, 85) - 1, BR, 6.f + 3 * rnd(k, 86)}, 0.6f);
    }
    // lantern string across the street
    for (int k = 0; k < 2; k++) {
        float cx = 30 + 25 * k, z = 5.2f;
        catenary(W, M.cable, {cx, BL, z + 0.5f}, {cx, BR, z + 0.5f}, 0.5f);
        for (float y = BR + 0.6f; y < BL - 0.5f; y += 0.8f) { float t = (y - BR) / (BL - BR); lantern(W, M, {cx, y, z + 0.5f - 0.5f * 4 * t * (1 - t) - 0.35f}, 0.17f); }
    }

    // end of the street: mega towers with lit windows, a hologram screen and a giant vertical sign
    float tx[4] = {125, 150, 170, 200}, ty[4] = {-14, 18, -45, 5}, tw[4] = {30, 26, 34, 40}, th[4] = {190, 240, 160, 300};
    for (int i = 0; i < 4; i++) W.box({tx[i], ty[i] - tw[i] / 2, 0}, {tx[i] + tw[i], ty[i] + tw[i] / 2, th[i]}, M.towerWin[i % 3], xf_id(), 63, 37.f * i);
    W.quad({124.f, 4.f, 60}, {124.f, -36.f, 60}, {124.f, -36.f, 130}, {124.f, 4.f, 130}, M.holo);
    W.quad({149.f, 34.f, 120}, {149.f, 6.f, 120}, {149.f, 6.f, 148}, {149.f, 34.f, 148}, M.holo2);
    { int k = 3; float w = 9.f, hs = w * 860 / 180; Material a = S.mats[M.neonV[k]]; a.tileU = w; a.tileV = hs; a.emit = v3(20.f); int mm = S.mat(a);
      tquad(W, {148.5f, 31.f, 160}, {148.5f, 22.f, 160}, {148.5f, 31.f, 160 + hs}, mm); }
    S.place(world, Instance{});

    Settings& st = S.set;
    st.w = 1920; st.h = 1080; st.spp = 128; st.maxDepth = 4;
    st.fogDensity = 0.0045f; st.fogHeight = 45; st.fogAlbedo = 0.85f; st.fogG = 0.5f; st.fogCol = v3(0.55f, 0.6f, 1.f);
    st.sunDir = norm(v3(-0.3f, 0.4f, 0.85f)); st.sunCol = v3(0.03f, 0.05f, 0.14f); st.sunCos = cosf(5.f * PI / 180);
    st.skyZenith = v3(0.004f, 0.006f, 0.025f); st.skyHorizon = v3(0.05f, 0.04f, 0.12f);
    st.exposure = 0.9f; st.rain = 0.45f; st.bloom = 0.09f;
    st.lightLo = {-12, -16, -1}; st.lightHi = {90, 16, 25};
}

void animate_scene(Scene& S, float t) {
    S.spots.clear();
    // street lamps on the poles: warm sodium-white cones onto the wet road
    for (int i = 0; i < 6; i++) {
        float px = 3 + i * 16.f, py = (i % 2 ? 3.7f : -3.7f);
        S.spots.push_back({v3(px + 0.5f, py * 0.7f, 7.6f), norm(v3(0.15f, -py * 0.08f, -1)), v3(1.f, 0.78f, 0.55f) * 120.f, cosf(0.55f), cosf(1.0f), -1});
    }
    // camera: frame 0 = the still; then one slow glide down the street (8 s), under the tree canopy, gently
    // drifting and looking up at the signs + canopy as it passes, easing out at the end
    auto cam_at = [](float tt) {
        float u = std::min(std::max(tt / 8.f, 0.f), 1.f);
        float e = u * u * (3 - 2 * u);
        float x = -3.5f + 34.f * e;
        Camera c;
        c.pos = {x, -0.6f + 0.9f * sinf(e * PI), 1.65f + 0.25f * sinf(e * PI)};
        float look = sinf(std::min(std::max((x - 2.f) / 22.f, 0.f), 1.f) * PI);   // peaks while passing the tree
        c.target = {c.pos.x + 43.5f, -0.4f - 6.f * look, 7.0f + 9.f * look};
        c.vfov = 52; c.aperture = 0.f; c.focus = 18;
        return c;
    };
    Camera c = cam_at(t);
    S.cam0 = c; S.cam1 = cam_at(t + 1.f / 48);
    // NEON_CAM="px,py,pz,tx,ty,tz,vfov[,dx]" overrides the camera (dx = sideways drift in metres over 8 s), e.g. a
    // high "apartment window" view over the rooftops to the towers
    if (const char* e = getenv("NEON_CAM")) {
        float v[8] = {0, 0, 0, 1, 0, 0, 50, 0};
        sscanf(e, "%f,%f,%f,%f,%f,%f,%f,%f", v, v + 1, v + 2, v + 3, v + 4, v + 5, v + 6, v + 7);
        auto at = [&](float tt) { Camera k; float d = v[7] * std::min(std::max(tt / 8.f, 0.f), 1.f);
            k.pos = {v[0], v[1] + d, v[2]}; k.target = {v[3], v[4] + d, v[5]}; k.vfov = v[6]; k.aperture = 0.f; k.focus = 60; return k; };
        S.cam0 = at(t); S.cam1 = at(t + 1.f / 48);
    }
    S.set.time = t;
}
