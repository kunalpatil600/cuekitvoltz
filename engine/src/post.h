// Post-processing on the CPU: rain streaks (3-D drops lit by the spot lights, depth-tested, motion-blurred),
// bloom, chromatic aberration, ACES tonemap, colour grade, vignette, grain -> 8-bit RGB.
#pragma once
#include <vector>
#include <cstdio>
#include <cstdint>
#include "scene.h"

inline Xf inst_xf_host(const Instance& I, float t) {
    Xf m = xf_mul(I.local, xf_rx(I.spin0 + I.spinRate * t));
    m = xf_mul(xf_rx(I.roll0 + I.rollRate * t), m);
    m = xf_mul(xf_rz(I.yaw0 + I.yawRate * t), m);
    m.t = m.t + I.pos0 + I.vel * t;
    return m;
}

struct Proj {   // pinhole projection matching the renderer's camera
    V3 p, fw, rt, up; float th, asp; int w, h;
    Proj(const Camera& c, int w_, int h_) : w(w_), h(h_) {
        p = c.pos; fw = norm(c.target - c.pos); rt = norm(cross(fw, v3(0, 0, 1))); up = cross(rt, fw);
        th = tanf(c.vfov * PI / 360.f); asp = (float)w / h;
    }
    bool to(V3 q, float& x, float& y, float& dist) const {
        V3 d = q - p; float z = dot(d, fw);
        if (z < 0.2f) return false;
        float sx = dot(d, rt) / z / (th * asp), sy = dot(d, up) / z / th;
        x = (sx + 1) * 0.5f * w; y = (1 - sy) * 0.5f * h; dist = len(d);
        return true;
    }
};

inline void add_rain(const Scene& S, std::vector<float>& img, const std::vector<float>& depth, float amount) {
    if (amount <= 0) return;
    int w = S.set.w, h = S.set.h;
    float t0 = S.set.time, t1 = S.set.time + S.set.shutter;
    Proj P0(S.cam0, w, h), P1(S.cam1, w, h);
    // drops live in fixed world cells around the camera so they stay continuous from frame to frame
    V3 cp = S.cam0.pos, fw = norm(S.cam0.target - S.cam0.pos);
    const float cell = 0.55f, H = 14.f, fall = 9.5f;
    int cx0 = (int)floorf((cp.x - 40) / cell), cx1 = (int)floorf((cp.x + 40) / cell);
    int cy0 = (int)floorf((cp.y - 40) / cell), cy1 = (int)floorf((cp.y + 40) / cell);
    std::vector<float> blur;   // ambient light the drops pick up: a coarse copy of the frame
    int bw = w / 16 + 1, bh = h / 16 + 1; blur.assign(bw * bh * 3, 0);
    for (int y = 0; y < h; y++) for (int x = 0; x < w; x++) for (int c = 0; c < 3; c++) blur[((y / 16) * bw + x / 16) * 3 + c] += img[(y * w + x) * 3 + c] / 256.f;
    for (int gx = cx0; gx <= cx1; gx++) for (int gy = cy0; gy <= cy1; gy++) {
        for (int k = 0; k < 2; k++) {
            float rx = hash1(gx, gy, 11 + k), ry = hash1(gx, gy, 23 + k), rz = hash1(gx, gy, 37 + k);
            V3 base = {(gx + rx) * cell, (gy + ry) * cell, 0};
            V3 dc = base - cp;
            if (dot(dc, fw) < 0.3f || len(dc) > 40) continue;
            float z0 = fmodf(rz * H - fall * t0 + 1000 * H, H), z1 = z0 - fall * (t1 - t0) * 1.6f;   // streak length
            V3 a = {base.x + 0.25f * t0, base.y, z0}, b = {base.x + 0.25f * t1, base.y, z1};
            float xa, ya, da, xb, yb, db;
            if (!P0.to(a, xa, ya, da) || !P1.to(b, xb, yb, db)) continue;
            // light on the drop: spot lights (headlights, lamps) + ambient from the frame
            V3 Lc = v3(0);
            for (const SpotLight& sl : S.spots) {
                V3 sp = sl.pos, sd = sl.dir;
                if (sl.inst >= 0) { Xf X = inst_xf_host(S.insts[sl.inst], t0); sp = xf_p(X, sp); sd = xf_v(X, sd); }
                V3 d = a - sp; float dl = len(d);
                float c = dot(d / dl, sd);
                Lc += sl.col * (smooth(sl.cosOuter, sl.cosInner, c) / (dl * dl + 1.f));
            }
            int bx = std::min(bw - 1, std::max(0, (int)(xa / 16))), by = std::min(bh - 1, std::max(0, (int)(ya / 16)));
            Lc += v3(blur[(by * bw + bx) * 3], blur[(by * bw + bx) * 3 + 1], blur[(by * bw + bx) * 3 + 2]) * 0.6f;
            float fade = amount * 0.22f * smooth(40.f, 4.f, da) * smooth(0.4f, 1.5f, da);
            V3 col = Lc * fade;
            if (maxc(col) < 1e-4f) continue;
            // rasterise the streak (1 px wide, anti-aliased along its length), depth-tested
            float dx = xb - xa, dy = yb - ya; int n = (int)(sqrtf(dx * dx + dy * dy)) + 2;
            if (n > 400) continue;
            for (int i = 0; i <= n; i++) {
                float t = (float)i / n, x = xa + dx * t, y = ya + dy * t;
                int ix = (int)x, iy = (int)y;
                if (ix < 0 || iy < 0 || ix >= w - 1 || iy >= h) continue;
                float dd = da + (db - da) * t;
                float fx = x - ix;
                float taper = sinf(PI * t);
                for (int o = 0; o < 2; o++) {
                    int px = ix + o, id = iy * w + px;
                    if (depth[id] < dd) continue;
                    float wgt = (o ? fx : 1 - fx) * taper / n * 6.f;
                    img[id * 3] += col.x * wgt; img[id * 3 + 1] += col.y * wgt; img[id * 3 + 2] += col.z * wgt;
                }
            }
        }
    }
}

inline void bloom(std::vector<float>& img, int w, int h, float amount) {
    if (amount <= 0) return;
    std::vector<float> acc(img.size(), 0.f);
    std::vector<float> cur = img; int cw = w, ch = h;
    float wts[6] = {0.25f, 0.35f, 0.5f, 0.7f, 0.9f, 1.0f};
    for (int lvl = 0; lvl < 6; lvl++) {
        int nw = std::max(1, cw / 2), nh = std::max(1, ch / 2);
        std::vector<float> nx(nw * nh * 3);
        for (int y = 0; y < nh; y++) for (int x = 0; x < nw; x++) for (int c = 0; c < 3; c++) {
            float s = 0; int k = 0;
            for (int dy = 0; dy < 2; dy++) for (int dx = 0; dx < 2; dx++) {
                int xx = std::min(cw - 1, x * 2 + dx), yy = std::min(ch - 1, y * 2 + dy);
                s += cur[(yy * cw + xx) * 3 + c]; k++;
            }
            nx[(y * nw + x) * 3 + c] = s / k;
        }
        // 3-tap blur at this level
        std::vector<float> bl = nx;
        for (int pass = 0; pass < 2; pass++) {
            std::vector<float> t = bl;
            for (int y = 0; y < nh; y++) for (int x = 0; x < nw; x++) for (int c = 0; c < 3; c++) {
                int a = pass ? std::max(0, y - 1) : y, b = pass ? std::min(nh - 1, y + 1) : y;
                int a2 = pass ? x : std::max(0, x - 1), b2 = pass ? x : std::min(nw - 1, x + 1);
                bl[(y * nw + x) * 3 + c] = 0.25f * t[((pass ? a : y) * nw + (pass ? x : a2)) * 3 + c] + 0.5f * t[(y * nw + x) * 3 + c] +
                                           0.25f * t[((pass ? b : y) * nw + (pass ? x : b2)) * 3 + c];
            }
        }
        // upsample (bilinear) into the full-res accumulator
        float sx = (float)nw / w, sy = (float)nh / h;
        for (int y = 0; y < h; y++) for (int x = 0; x < w; x++) {
            float fx = (x + 0.5f) * sx - 0.5f, fy = (y + 0.5f) * sy - 0.5f;
            int x0 = std::max(0, std::min(nw - 1, (int)floorf(fx))), y0 = std::max(0, std::min(nh - 1, (int)floorf(fy)));
            int x1 = std::min(nw - 1, x0 + 1), y1 = std::min(nh - 1, y0 + 1);
            float ax = clampf(fx - x0, 0, 1), ay = clampf(fy - y0, 0, 1);
            for (int c = 0; c < 3; c++) {
                float v = lerpf(lerpf(bl[(y0 * nw + x0) * 3 + c], bl[(y0 * nw + x1) * 3 + c], ax), lerpf(bl[(y1 * nw + x0) * 3 + c], bl[(y1 * nw + x1) * 3 + c], ax), ay);
                acc[(y * w + x) * 3 + c] += v * wts[lvl];
            }
        }
        cur.swap(nx); cw = nw; ch = nh;
    }
    for (size_t i = 0; i < img.size(); i++) img[i] = img[i] * (1 - amount) + acc[i] * amount / 3.7f * 1.6f;
}

inline float aces(float x) { return clampf((x * (2.51f * x + 0.03f)) / (x * (2.43f * x + 0.59f) + 0.14f), 0.f, 1.f); }

inline void finish(const std::vector<float>& img, int w, int h, float exposure, int frame, std::vector<uint8_t>& out) {
    out.resize(w * h * 3);
    for (int y = 0; y < h; y++) for (int x = 0; x < w; x++) {
        float u = (x + 0.5f) / w * 2 - 1, v = (y + 0.5f) / h * 2 - 1;
        float r2 = u * u + v * v;
        // chromatic aberration: red/blue sampled slightly outward/inward toward the edges
        auto at = [&](float sx, float sy, int c) {   // bilinear: sub-pixel shifts stay smooth (no stair-steps)
            sx = clampf(sx, 0.f, w - 1.001f); sy = clampf(sy, 0.f, h - 1.001f);
            int x0 = (int)sx, y0 = (int)sy; float fx = sx - x0, fy = sy - y0;
            auto P = [&](int xx, int yy) { return img[(yy * w + xx) * 3 + c]; };
            return lerpf(lerpf(P(x0, y0), P(x0 + 1, y0), fx), lerpf(P(x0, y0 + 1), P(x0 + 1, y0 + 1), fx), fy);
        };
        float ca = 0.45f * r2 * (w / 1920.f);
        V3 c = {at(x + u * ca, y + v * ca, 0), at(x, y, 1), at(x - u * ca, y - v * ca, 2)};
        c = c * exposure;
        // grade: cool shadows, magenta-warm highlights, slight saturation boost
        float l = lum(c);
        c = c + v3(-0.004f, 0.002f, 0.01f) * (1 - smooth(0.f, 0.3f, l)) + v3(0.02f, -0.01f, 0.015f) * smooth(0.5f, 3.f, l);
        c = vmax(v3(0), lerp(v3(lum(c)), c, 1.12f));
        V3 t = {aces(c.x), aces(c.y), aces(c.z)};
        float vig = 1 - 0.38f * powf(r2 * 0.5f, 1.3f);
        t = t * vig;
        float g = (hash1(x, y, frame) - 0.5f) * 0.004f;   // fine film grain (kept low: reads as speckle in the darks)
        for (int k = 0; k < 3; k++) {
            float s = clampf(comp(t, k) + g, 0.f, 1.f);
            s = s <= 0.0031308f ? 12.92f * s : 1.055f * powf(s, 1 / 2.4f) - 0.055f;   // sRGB
            out[(y * w + x) * 3 + k] = (uint8_t)(clampf(s, 0.f, 1.f) * 255.f + 0.5f);
        }
    }
}

inline bool write_ppm(const char* path, const std::vector<uint8_t>& px, int w, int h) {
    FILE* f = fopen(path, "wb");
    if (!f) return false;
    fprintf(f, "P6\n%d %d\n255\n", w, h);
    fwrite(px.data(), 1, px.size(), f);
    fclose(f);
    return true;
}
