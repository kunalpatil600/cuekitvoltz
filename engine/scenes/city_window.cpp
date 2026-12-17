// Scene: an evening city seen from a high apartment / office window: mid-rise residential blocks with warm windows
// near, glass office towers further out, streets traced by sodium lamps, haze and a dusk glow on the horizon.
// Made as a background plate (to sit behind a window in a Blender or Remotion shot). No signs, no text, no brands.
// Camera: 45 m up, looking out over the city, drifting sideways for parallax (8 s). City along +x, z up.
#include <cmath>
#include <vector>
#include <algorithm>
#include "scene.h"

namespace {
float rnd(int a, int b = 0, int c = 0) { return hash1(a, b, c + 4242); }
}

void build_scene(Scene& S, int, char**) {
    int world = S.mesh();
    Mesh& W = S.meshes[world];

    Material gr; gr.albedo = v3(0.03f); gr.rough = 0.9f; int ground = S.mat(gr);
    Material rd; rd.albedo = v3(0.018f); rd.rough = 0.35f; rd.spec = 0.6f; int road = S.mat(rd);
    Material lamp; lamp.emit = v3(1.f, 0.62f, 0.28f) * 40.f; int sodium = S.mat(lamp);
    Material roof; roof.albedo = v3(0.05f, 0.05f, 0.06f); roof.rough = 0.8f; int roofM = S.mat(roof);
    Material wt; wt.albedo = v3(0.25f, 0.25f, 0.27f); wt.rough = 0.6f; int tank = S.mat(wt);
    Material red; red.emit = v3(1.f, 0.05f, 0.03f) * 30.f; int beacon = S.mat(red);

    // window materials: residential (warm, small bays, many lit) and office (cool, wide bays, fewer lit)
    std::vector<int> res, off;
    for (int i = 0; i < 4; i++) {
        Material w; w.albedo = v3(0.16f + 0.03f * i, 0.14f + 0.02f * i, 0.12f); w.emit = v3(1.15f);
        w.pattern = PAT_WINDOWS; w.p0 = 3.0f; w.p1 = 2.2f + 0.4f * i; w.p2 = 0.42f; w.p3 = 100.f + i; res.push_back(S.mat(w));
        Material o; o.albedo = v3(0.05f, 0.07f, 0.1f); o.emit = v3(1.3f);
        o.pattern = PAT_WINDOWS; o.p0 = 3.8f; o.p1 = 1.5f + 0.3f * i; o.p2 = 0.3f; o.p3 = 110.f + i; off.push_back(S.mat(o));
    }

    W.box({-50, -900, -1}, {1400, 900, 0}, ground);
    const float SP = 46.f;   // block pitch
    for (int gx = 0; gx < 28; gx++) {
        float x0 = 70 + gx * SP;
        W.box({x0 - 9, -900, 0}, {x0 - 1, 900, 0.02f}, road);                    // street across the view
        for (float y = -880; y < 880; y += 26) W.box({x0 - 5.2f, y, 7.5f}, {x0 - 4.8f, y + 0.4f, 7.8f}, sodium);
        for (int gy = -18; gy <= 18; gy++) {
            float y0 = gy * SP;
            int id = gx * 101 + gy;
            if (rnd(id, 1) < 0.12f) continue;                                       // open ground / park
            float far = gx / 27.f;
            bool office = rnd(id, 2) < 0.15f + 0.45f * far;
            float w = office ? 18 + 14 * rnd(id, 3) : 14 + 16 * rnd(id, 3);
            float d = office ? 18 + 12 * rnd(id, 4) : 12 + 14 * rnd(id, 4);
            float h = office ? 50 + 170 * powf(rnd(id, 5), 2.f) * (0.5f + far) : 18 + 40 * rnd(id, 5);
            float cx = x0 + 8 + (SP - 18 - w) * rnd(id, 6), cy = y0 + (SP - 12 - d) * (rnd(id, 7) - 0.5f);
            int m = office ? off[id & 3] : res[(id >> 2) & 3];
            W.box({cx, cy - d / 2, 0}, {cx + w, cy + d / 2, h}, m, xf_id(), 59, 13.f * (id & 15));   // walls (no top)
            W.box({cx - 0.3f, cy - d / 2 - 0.3f, h}, {cx + w + 0.3f, cy + d / 2 + 0.3f, h + 0.8f}, roofM);
            if (!office && rnd(id, 8) < 0.6f)                                      // rooftop water tank
                W.box({cx + 2, cy - 1.5f, h + 0.8f}, {cx + 5, cy + 1.5f, h + 3.2f}, tank);
            if (office && h > 140) W.box({cx + w / 2 - 0.4f, cy - 0.4f, h + 0.8f}, {cx + w / 2 + 0.4f, cy + 0.4f, h + 1.6f}, beacon);
        }
    }
    S.place(world, Instance{});

    Settings& st = S.set;
    st.w = 1920; st.h = 1080; st.spp = 64; st.maxDepth = 4;
    st.fogDensity = 0.0022f; st.fogHeight = 120; st.fogAlbedo = 0.9f; st.fogG = 0.6f; st.fogCol = v3(0.7f, 0.55f, 0.75f);
    st.sunDir = norm(v3(1.f, 0.15f, 0.02f)); st.sunCol = v3(0.5f, 0.18f, 0.1f) * 0.15f; st.sunCos = cosf(3.f * PI / 180);
    st.skyZenith = v3(0.006f, 0.008f, 0.03f); st.skyHorizon = v3(0.16f, 0.07f, 0.1f);
    st.exposure = 1.0f; st.rain = 0.f; st.bloom = 0.1f;
    st.lightLo = {40, -300, -1}; st.lightHi = {500, 300, 20};   // sample only the nearer street lamps
}

void animate_scene(Scene& S, float t) {
    S.spots.clear();
    auto cam_at = [](float tt) {
        float u = std::min(std::max(tt / 8.f, 0.f), 1.f);
        float e = u * u * (3 - 2 * u);
        Camera c;
        c.pos = {0, -3.f + 6.f * e, 72};
        c.target = {600, -3.f + 6.f * e - 40, 18};
        c.vfov = 38; c.aperture = 0.f; c.focus = 300;
        return c;
    };
    S.cam0 = cam_at(t); S.cam1 = cam_at(t + 1.f / 48);
    S.set.time = t;
}
