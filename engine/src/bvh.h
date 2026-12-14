// Binned-SAH bounding volume hierarchy over triangles (built on the CPU, traversed on the GPU).
#pragma once
#include <vector>
#include <algorithm>
#include "mesh.h"

struct Node {          // 32 bytes; leaf if count > 0 (first = first triangle), else first = left child (right = first+1)
    V3 lo; int first;
    V3 hi; int count;
};

struct BVH {
    std::vector<Node> nodes;
    std::vector<Tri> tris;   // reordered

    void build(std::vector<Tri> in) {
        tris = std::move(in);
        int n = (int)tris.size();
        nodes.clear();
        nodes.reserve(2 * n + 1);
        std::vector<V3> cen(n);
        for (int i = 0; i < n; i++) cen[i] = (tris[i].a + tris[i].b + tris[i].c) / 3.f;
        nodes.push_back({});
        struct Job { int node, first, count; };
        std::vector<Job> stack{{0, 0, n}};
        while (!stack.empty()) {
            Job j = stack.back(); stack.pop_back();
            V3 lo = v3(1e30f), hi = v3(-1e30f), clo = v3(1e30f), chi = v3(-1e30f);
            for (int i = j.first; i < j.first + j.count; i++) {
                const Tri& t = tris[i];
                lo = vmin(lo, vmin(t.a, vmin(t.b, t.c))); hi = vmax(hi, vmax(t.a, vmax(t.b, t.c)));
                clo = vmin(clo, cen[i]); chi = vmax(chi, cen[i]);
            }
            Node& nd = nodes[j.node];
            nd.lo = lo; nd.hi = hi;
            if (j.count <= 4) { nd.first = j.first; nd.count = j.count; continue; }
            // binned SAH over the widest centroid axis
            const int B = 16;
            int axis = 0; V3 ext = chi - clo;
            if (ext.y > ext.x) axis = 1;
            if (ext.z > comp(ext, axis)) axis = 2;
            float cmin = comp(clo, axis), cext = comp(ext, axis);
            int split = -1, mid = 0;
            if (cext > 1e-6f) {
                V3 blo[B], bhi[B]; int bc[B] = {0};
                for (int b = 0; b < B; b++) { blo[b] = v3(1e30f); bhi[b] = v3(-1e30f); }
                for (int i = j.first; i < j.first + j.count; i++) {
                    int b = std::min(B - 1, (int)((comp(cen[i], axis) - cmin) / cext * B));
                    const Tri& t = tris[i];
                    blo[b] = vmin(blo[b], vmin(t.a, vmin(t.b, t.c))); bhi[b] = vmax(bhi[b], vmax(t.a, vmax(t.b, t.c))); bc[b]++;
                }
                auto area = [](V3 a, V3 b) { V3 e = b - a; return e.x < 0 ? 0.f : 2 * (e.x * e.y + e.y * e.z + e.z * e.x); };
                float best = 1e30f;
                for (int s = 1; s < B; s++) {
                    V3 l0 = v3(1e30f), l1 = v3(-1e30f), r0 = v3(1e30f), r1 = v3(-1e30f); int nl = 0, nr = 0;
                    for (int b = 0; b < s; b++) if (bc[b]) { l0 = vmin(l0, blo[b]); l1 = vmax(l1, bhi[b]); nl += bc[b]; }
                    for (int b = s; b < B; b++) if (bc[b]) { r0 = vmin(r0, blo[b]); r1 = vmax(r1, bhi[b]); nr += bc[b]; }
                    if (!nl || !nr) continue;
                    float c = area(l0, l1) * nl + area(r0, r1) * nr;
                    if (c < best) { best = c; split = s; }
                }
                if (split > 0 && best < area(lo, hi) * j.count) {
                    auto it = std::partition(tris.begin() + j.first, tris.begin() + j.first + j.count, [&](const Tri& t) {
                        V3 c = (t.a + t.b + t.c) / 3.f;
                        return std::min(B - 1, (int)((comp(c, axis) - cmin) / cext * B)) < split;
                    });
                    mid = (int)(it - tris.begin()) - j.first;
                }
            }
            if (mid <= 0 || mid >= j.count) {
                if (j.count <= 12) { nd.first = j.first; nd.count = j.count; continue; }
                // fallback: median split on the axis
                std::nth_element(tris.begin() + j.first, tris.begin() + j.first + j.count / 2, tris.begin() + j.first + j.count,
                                 [&](const Tri& a, const Tri& b) { return comp(a.a + a.b + a.c, axis) < comp(b.a + b.b + b.c, axis); });
                mid = j.count / 2;
            }
            for (int i = j.first; i < j.first + j.count; i++) cen[i] = (tris[i].a + tris[i].b + tris[i].c) / 3.f;
            int L = (int)nodes.size();
            nodes.push_back({}); nodes.push_back({});
            nodes[j.node].first = L; nodes[j.node].count = 0;
            stack.push_back({L, j.first, mid});
            stack.push_back({L + 1, j.first + mid, j.count - mid});
        }
    }
};
