// Procedural mesh builder (host): every shape is generated in code. UVs are in metres on buildings/roads so the
// shaders can draw windows, lane lines and puddles at real scale.
#pragma once
#include <vector>
#include <functional>
#include "math.h"

struct Tri {          // GPU layout: one flat triangle with smooth normals, uvs, material
    V3 a, b, c;
    V3 na, nb, nc;
    float ua, va, ub, vb, uc, vc;
    int mat;
};

struct Mesh {
    std::vector<Tri> tris;

    void tri(V3 a, V3 b, V3 c, int m, float ua = 0, float va = 0, float ub = 0, float vb = 0, float uc = 0, float vc = 0) {
        V3 n = norm(cross(b - a, c - a));
        tris.push_back({a, b, c, n, n, n, ua, va, ub, vb, uc, vc, m});
    }
    void tri_n(V3 a, V3 b, V3 c, V3 na, V3 nb, V3 nc, int m, float ua = 0, float va = 0, float ub = 0, float vb = 0, float uc = 0, float vc = 0) {
        tris.push_back({a, b, c, na, nb, nc, ua, va, ub, vb, uc, vc, m});
    }
    // quad a-b-c-d (counter-clockwise seen from the front); uv: u along a->b in metres, v along a->d
    void quad(V3 a, V3 b, V3 c, V3 d, int m, float u0 = 0, float v0 = 0) {
        float lu = len(b - a), lv = len(d - a);
        tri(a, b, c, m, u0, v0, u0 + lu, v0, u0 + lu, v0 + lv);
        tri(a, c, d, m, u0, v0, u0 + lu, v0 + lv, u0, v0 + lv);
    }
    // axis-aligned box (in a transform), faces outward, uv in metres; `faces` bitmask: +x -x +y -y +z -z
    void box(V3 lo, V3 hi, int m, const Xf& X = xf_id(), int faces = 63, float uoff = 0) {
        V3 p[8];
        for (int i = 0; i < 8; i++) p[i] = xf_p(X, {i & 1 ? hi.x : lo.x, i & 2 ? hi.y : lo.y, i & 4 ? hi.z : lo.z});
        if (faces & 1)  quad(p[1], p[3], p[7], p[5], m, uoff);   // +x
        if (faces & 2)  quad(p[2], p[0], p[4], p[6], m, uoff);   // -x
        if (faces & 4)  quad(p[3], p[2], p[6], p[7], m, uoff);   // +y
        if (faces & 8)  quad(p[0], p[1], p[5], p[4], m, uoff);   // -y
        if (faces & 16) quad(p[4], p[5], p[7], p[6], m, uoff);   // +z
        if (faces & 32) quad(p[0], p[2], p[3], p[1], m, uoff);   // -z
    }
    // cylinder along local x from x0 to x1, radius r, n segments, smooth sides, optional caps
    void cylinder(float x0, float x1, float r, int n, int m, const Xf& X = xf_id(), bool caps = true, int capm = -1) {
        for (int i = 0; i < n; i++) {
            float a0 = 2 * PI * i / n, a1 = 2 * PI * (i + 1) / n;
            V3 d0 = {0, cosf(a0), sinf(a0)}, d1 = {0, cosf(a1), sinf(a1)};
            V3 p00 = xf_p(X, v3(x0, 0, 0) + d0 * r), p01 = xf_p(X, v3(x1, 0, 0) + d0 * r);
            V3 p10 = xf_p(X, v3(x0, 0, 0) + d1 * r), p11 = xf_p(X, v3(x1, 0, 0) + d1 * r);
            V3 n0 = xf_v(X, d0), n1 = xf_v(X, d1);
            tri_n(p00, p10, p11, n0, n1, n1, m);
            tri_n(p00, p11, p01, n0, n1, n0, m);
            if (caps) {
                int cm = capm < 0 ? m : capm;
                tri(xf_p(X, {x1, 0, 0}), p01, p11, cm);
                tri(xf_p(X, {x0, 0, 0}), p10, p00, cm);
            }
        }
    }
    // surface of revolution around local x: profile points (x, radius); smooth normals
    void lathe(const std::vector<std::pair<float, float>>& prof, int n, int m, const Xf& X = xf_id()) {
        for (size_t k = 0; k + 1 < prof.size(); k++) {
            float xa = prof[k].first, ra = prof[k].second, xb = prof[k + 1].first, rb = prof[k + 1].second;
            float dx = xb - xa, dr = rb - ra;
            float nl = sqrtf(dx * dx + dr * dr) + 1e-9f;
            float nx = -dr / nl, nr = dx / nl;   // profile normal
            for (int i = 0; i < n; i++) {
                float a0 = 2 * PI * i / n, a1 = 2 * PI * (i + 1) / n;
                V3 d0 = {0, cosf(a0), sinf(a0)}, d1 = {0, cosf(a1), sinf(a1)};
                V3 A = xf_p(X, v3(xa, 0, 0) + d0 * ra), B = xf_p(X, v3(xa, 0, 0) + d1 * ra);
                V3 Cc = xf_p(X, v3(xb, 0, 0) + d1 * rb), D = xf_p(X, v3(xb, 0, 0) + d0 * rb);
                V3 n0 = xf_v(X, norm(v3(nx, 0, 0) + d0 * nr)), n1 = xf_v(X, norm(v3(nx, 0, 0) + d1 * nr));
                tri_n(A, B, Cc, n0, n1, n1, m);
                tri_n(A, Cc, D, n0, n1, n0, m);
            }
        }
    }
    // loft: rings[i][j] (closed rings, same count), smooth normals from the grid; material per quad via callback
    void loft(const std::vector<std::vector<V3>>& R, const std::function<int(V3, V3)>& matOf, const Xf& X = xf_id()) {
        int ni = (int)R.size(), nj = (int)R[0].size();
        std::vector<V3> N(ni * nj, v3(0));
        auto P = [&](int i, int j) { return R[i][(j + nj) % nj]; };
        for (int i = 0; i < ni; i++)
            for (int j = 0; j < nj; j++) {
                V3 du = P(std::min(i + 1, ni - 1), j) - P(std::max(i - 1, 0), j);
                V3 dv = P(i, j + 1) - P(i, j - 1);
                N[i * nj + j] = norm(cross(du, dv));
            }
        for (int i = 0; i + 1 < ni; i++)
            for (int j = 0; j < nj; j++) {
                int j1 = (j + 1) % nj;
                V3 a = P(i, j), b = P(i + 1, j), c = P(i + 1, j1), d = P(i, j1);
                V3 na = N[i * nj + j], nb = N[(i + 1) * nj + j], nc = N[(i + 1) * nj + j1], nd = N[i * nj + j1];
                V3 ctr = (a + b + c + d) * 0.25f;
                int m = matOf(ctr, norm(na + nb + nc + nd));
                tri_n(xf_p(X, a), xf_p(X, b), xf_p(X, c), xf_v(X, na), xf_v(X, nb), xf_v(X, nc), m);
                tri_n(xf_p(X, a), xf_p(X, c), xf_p(X, d), xf_v(X, na), xf_v(X, nc), xf_v(X, nd), m);
            }
    }
    void append(const Mesh& o) { tris.insert(tris.end(), o.tris.begin(), o.tris.end()); }
};
