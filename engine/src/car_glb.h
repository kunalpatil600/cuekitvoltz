// Shared: load the CC-BY concept car (.glb) as a body mesh + 4 spinning wheel meshes, mapped to engine materials.
#pragma once
#include <cstdio>
#include <map>
#include <string>
#include <algorithm>
#include "scene.h"
#include "gltf.h"

struct CarMats { int paint, carglass, trim, chrome, tire, rim, darkmetal; };
// ------------------------------------------------------------------ car from a CC-BY model (.glb): body + 4 wheel meshes
// "Sports Car Concept" by VertaScan (Sketchfab, CC BY 4.0) -- credited in assets/credits.json and engine/README.md.
struct CarModel { int body = -1; int wheel[4]; V3 wheelPos[4]; float wheelR = 0.36f; V3 head[2]; V3 lo, hi; bool ok = false; };

inline CarModel load_car_glb(Scene& S, const CarMats& M, const char* path) {
    CarModel C;
    gltf::Model G;
    if (!gltf::load(path, G)) return C;
    // our materials for the model's material names
    std::vector<int> mm(G.mats.size(), M.trim);
    for (size_t i = 0; i < G.mats.size(); i++) {
        const gltf::Mat& g = G.mats[i]; const std::string& n = g.name;
        Material x;
        if (n == "Car_Paint") { x = S.mats[M.paint]; x.albedo = v3(0.3f, 0.004f, 0.01f); x.metal = 0.f; x.rough = 0.4f; x.spec = 0.12f; x.coat = 1.f; x.coatRough = 0.01f; mm[i] = S.mat(x); }
        else if (n == "gl.wind") mm[i] = M.carglass;
        else if (n == "trim") mm[i] = M.trim;
        else if (n == "steel") mm[i] = M.chrome;
        else if (n == "initialShadingGroup") mm[i] = M.tire;
        else if (n.find("x1SG") != std::string::npos) { x.albedo = v3(0.18f); x.metal = 1.f; x.rough = 0.3f; mm[i] = S.mat(x); }   // gunmetal rims
        else if (n.find("x3SG") != std::string::npos) mm[i] = M.darkmetal;
        else if (maxc(g.emit) > 0) {
            x.albedo = g.base * 0.5f;
            float k = n == "brake_lights" ? 9.f : n == "fog_lights" ? 30.f : n == "blinker" ? 1.5f : 0.35f;   // night-time glow (rim accent = the rest, subtle)
            x.emit = norm(g.emit) * k; mm[i] = S.mat(x);
        }
    }
    // glTF y-up -> ours z-up: (x, y, z) -> (x, -z, y)
    auto cv = [](V3 p) { return v3(p.x, -p.z, p.y); };
    V3 lo = v3(1e9f), hi = v3(-1e9f), brake = v3(0); int nb = 0;
    for (auto& g : G.groups) {
        if (g.node.rfind("Plane", 0) == 0) continue;            // a stray ground plane in the file
        for (auto& p : g.P) { V3 q = cv(p); lo = vmin(lo, q); hi = vmax(hi, q); }
        if (g.material >= 0 && G.mats[g.material].name == "brake_lights") for (auto& p : g.P) { brake += cv(p); nb++; }
    }
    V3 ext = hi - lo, ctr = (lo + hi) * 0.5f;
    bool alongY = ext.y > ext.x;
    float carLen = alongY ? ext.y : ext.x, sc = 4.6f / carLen;
    // rotate so the length runs along x and the brake lights sit at -x
    V3 bc = nb ? brake / (float)nb - ctr : v3(-1, 0, 0);
    float rot = alongY ? (bc.y > 0 ? PI / 2 : -PI / 2) : (bc.x > 0 ? PI : 0.f);   // Rz(+90) sends +y to -x
    Xf R = xf_rz(rot);
    printf("[car] length along %s, brake-light offset (%.2f, %.2f), rotate %.0f deg\n", alongY ? "y" : "x", bc.x, bc.y, rot * 180 / PI);
    auto tr = [&](V3 p) { V3 q = xf_v(R, (cv(p) - ctr) * sc); return q; };
    // ground: lowest point -> z = 0
    float zmin = 1e9f;
    for (auto& g : G.groups) if (g.node.rfind("Plane", 0) != 0) for (auto& p : g.P) zmin = std::min(zmin, tr(p).z);
    auto T = [&](V3 p) { V3 q = tr(p); q.z -= zmin; return q; };
    auto TN = [&](V3 n) { return norm(xf_v(R, cv(n))); };
    // wheels: node "Rims&Tires.002_Rims&Tires.00k_<material>" -> key "Rims&Tires.002_Rims&Tires.00k"
    std::map<std::string, std::vector<const gltf::Group*>> wheels;
    C.body = S.mesh();
    Mesh& body = S.meshes[C.body];
    C.lo = v3(1e9f); C.hi = v3(-1e9f);
    for (auto& g : G.groups) {
        if (g.node.rfind("Plane", 0) == 0) continue;
        if (g.node.rfind("Rims&Tires", 0) == 0) { size_t a = g.node.find('_'); size_t b = g.node.find('_', a + 1); wheels[g.node.substr(0, b)].push_back(&g); continue; }
        int m = g.material >= 0 ? mm[g.material] : M.trim;
        for (size_t k = 0; k + 2 < g.P.size(); k += 3) {
            V3 a = T(g.P[k]), b = T(g.P[k + 1]), c = T(g.P[k + 2]);
            V3 n0 = TN(g.N[k]), n1 = TN(g.N[k + 1]), n2 = TN(g.N[k + 2]);
            if (len(g.N[k]) < 0.5f) { V3 fn = norm(cross(b - a, c - a)); n0 = n1 = n2 = fn; }
            body.tri_n(a, b, c, n0, n1, n2, m);
            C.lo = vmin(C.lo, vmin(a, vmin(b, c))); C.hi = vmax(C.hi, vmax(a, vmax(b, c)));
        }
    }
    // headlights: the front light material clusters (fog_lights), left/right
    V3 hs[2] = {v3(0), v3(0)}; int hn[2] = {0, 0};
    for (auto& g : G.groups)
        if (g.material >= 0 && G.mats[g.material].name == "fog_lights")
            for (auto& p : g.P) { V3 q = T(p); int s = q.y > 0; hs[s] += q; hn[s]++; }
    for (int s = 0; s < 2; s++) C.head[s] = hn[s] ? hs[s] / (float)hn[s] : v3(C.hi.x - 0.1f, s ? 0.6f : -0.6f, 0.65f);
    int wi = 0;
    for (auto& [key, gs] : wheels) {
        if (wi >= 4) break;
        V3 wlo = v3(1e9f), whi = v3(-1e9f);
        for (auto* g : gs) for (auto& p : g->P) { V3 q = T(p); wlo = vmin(wlo, q); whi = vmax(whi, q); }
        V3 wc = (wlo + whi) * 0.5f;
        C.wheelR = (whi.z - wlo.z) * 0.5f;
        C.wheel[wi] = S.mesh(); C.wheelPos[wi] = wc;
        Mesh& wm = S.meshes[C.wheel[wi]];
        Xf toMesh = xf_rz(-PI / 2);      // car y (axle) -> mesh x, so the instance spin turns the wheel
        for (auto* g : gs) {
            int m = g->material >= 0 ? mm[g->material] : M.tire;
            for (size_t k = 0; k + 2 < g->P.size(); k += 3) {
                V3 a = xf_v(toMesh, T(g->P[k]) - wc), b = xf_v(toMesh, T(g->P[k + 1]) - wc), c = xf_v(toMesh, T(g->P[k + 2]) - wc);
                wm.tri_n(a, b, c, xf_v(toMesh, TN(g->N[k])), xf_v(toMesh, TN(g->N[k + 1])), xf_v(toMesh, TN(g->N[k + 2])), m);
            }
        }
        wi++;
    }
    C.ok = wi == 4;
    printf("[car] model %.2f x %.2f x %.2f m, %zu body tris, wheels %d (r %.2f m)\n", C.hi.x - C.lo.x, C.hi.y - C.lo.y, C.hi.z - C.lo.z,
           body.tris.size(), wi, C.wheelR);
    return C;
}
