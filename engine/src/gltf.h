// Minimal .glb (binary glTF 2.0) loader: a tiny JSON parser, node hierarchy (matrix or TRS), triangle primitives
// (POSITION, NORMAL, indices), material factors (base colour, metallic, roughness, emissive * strength, clearcoat).
// Textures are not loaded. Output: triangles in the glTF scene space, grouped by the mesh node they came from.
#pragma once
#include <cstdio>
#include <cstring>
#include <cstdlib>
#include <array>
#include <map>
#include <memory>
#include <string>
#include <vector>
#include "math.h"

namespace gltf {

struct J {   // JSON value
    enum T { NUL, BOOL, NUM, STR, ARR, OBJ } t = NUL;
    double n = 0; bool b = false; std::string s;
    std::vector<J> a; std::map<std::string, J> o;
    const J& operator[](const std::string& k) const { static J nul; auto it = o.find(k); return it == o.end() ? nul : it->second; }
    const J& operator[](size_t i) const { static J nul; return i < a.size() ? a[i] : nul; }
    bool has(const std::string& k) const { return o.count(k) > 0; }
    double num(double d = 0) const { return t == NUM ? n : d; }
    size_t size() const { return t == ARR ? a.size() : 0; }
};

struct Parser {
    const char* p; const char* e;
    void ws() { while (p < e && (*p == ' ' || *p == '\n' || *p == '\r' || *p == '\t')) p++; }
    J val() {
        ws(); J v;
        if (*p == '{') {
            v.t = J::OBJ; p++; ws();
            if (*p == '}') { p++; return v; }
            while (true) { ws(); std::string k = str(); ws(); p++; v.o[k] = val(); ws(); if (*p == ',') { p++; continue; } p++; break; }
        } else if (*p == '[') {
            v.t = J::ARR; p++; ws();
            if (*p == ']') { p++; return v; }
            while (true) { v.a.push_back(val()); ws(); if (*p == ',') { p++; continue; } p++; break; }
        } else if (*p == '"') { v.t = J::STR; v.s = str(); }
        else if (!strncmp(p, "true", 4)) { v.t = J::BOOL; v.b = true; p += 4; }
        else if (!strncmp(p, "false", 5)) { v.t = J::BOOL; p += 5; }
        else if (!strncmp(p, "null", 4)) { p += 4; }
        else { v.t = J::NUM; char* q; v.n = strtod(p, &q); p = q; }
        return v;
    }
    std::string str() {
        std::string s; p++;
        while (p < e && *p != '"') {
            if (*p == '\\') { p++; char c = *p; s += c == 'n' ? '\n' : c == 't' ? '\t' : c == 'u' ? '?' : c; if (c == 'u') p += 4; p++; }
            else s += *p++;
        }
        p++;
        return s;
    }
};

struct Mat { std::string name; V3 base{0.8f, 0.8f, 0.8f}; float metal = 1, rough = 1; V3 emit{0, 0, 0}; float clearcoat = 0; };
struct Group { std::string node; std::string mesh; int material; std::vector<V3> P, N; };   // triangles: P/N in threes
struct Model { std::vector<Mat> mats; std::vector<Group> groups; };

// matrices are column-major like glTF
inline std::array<float, 16> mul(const std::array<float, 16>& a, const std::array<float, 16>& b) {
    std::array<float, 16> r{};
    for (int c = 0; c < 4; c++) for (int rr = 0; rr < 4; rr++) { float s = 0; for (int k = 0; k < 4; k++) s += a[k * 4 + rr] * b[c * 4 + k]; r[c * 4 + rr] = s; }
    return r;
}
inline std::array<float, 16> node_matrix(const J& n) {
    std::array<float, 16> m{1, 0, 0, 0, 0, 1, 0, 0, 0, 0, 1, 0, 0, 0, 0, 1};
    if (n.has("matrix")) { for (int i = 0; i < 16; i++) m[i] = (float)n["matrix"][i].num(); return m; }
    float tx = 0, ty = 0, tz = 0, qx = 0, qy = 0, qz = 0, qw = 1, sx = 1, sy = 1, sz = 1;
    if (n.has("translation")) { tx = n["translation"][0].num(); ty = n["translation"][1].num(); tz = n["translation"][2].num(); }
    if (n.has("rotation")) { qx = n["rotation"][0].num(); qy = n["rotation"][1].num(); qz = n["rotation"][2].num(); qw = n["rotation"][3].num(1); }
    if (n.has("scale")) { sx = n["scale"][0].num(1); sy = n["scale"][1].num(1); sz = n["scale"][2].num(1); }
    float R[9] = {1 - 2 * (qy * qy + qz * qz), 2 * (qx * qy + qz * qw), 2 * (qx * qz - qy * qw),
                  2 * (qx * qy - qz * qw), 1 - 2 * (qx * qx + qz * qz), 2 * (qy * qz + qx * qw),
                  2 * (qx * qz + qy * qw), 2 * (qy * qz - qx * qw), 1 - 2 * (qx * qx + qy * qy)};   // column-major
    m = {R[0] * sx, R[1] * sx, R[2] * sx, 0, R[3] * sy, R[4] * sy, R[5] * sy, 0, R[6] * sz, R[7] * sz, R[8] * sz, 0, tx, ty, tz, 1};
    return m;
}

inline bool load(const char* path, Model& out) {
    FILE* f = fopen(path, "rb");
    if (!f) { fprintf(stderr, "gltf: cannot open %s\n", path); return false; }
    fseek(f, 0, SEEK_END); long sz = ftell(f); fseek(f, 0, SEEK_SET);
    std::vector<unsigned char> d(sz);
    if (fread(d.data(), 1, sz, f) != (size_t)sz) { fclose(f); return false; }
    fclose(f);
    uint32_t magic, jl; memcpy(&magic, &d[0], 4); memcpy(&jl, &d[12], 4);
    if (magic != 0x46546C67) { fprintf(stderr, "gltf: not a .glb\n"); return false; }
    Parser ps{(const char*)&d[20], (const char*)&d[20] + jl};
    J j = ps.val();
    const unsigned char* bin = nullptr;
    size_t off = 20 + jl;
    if (off + 8 <= d.size()) bin = &d[off + 8];
    for (size_t i = 0; i < j["materials"].size(); i++) {
        const J& m = j["materials"][i]; Mat mt; mt.name = m["name"].s;
        const J& p = m["pbrMetallicRoughness"];
        if (p.has("baseColorFactor")) mt.base = {(float)p["baseColorFactor"][0].num(), (float)p["baseColorFactor"][1].num(), (float)p["baseColorFactor"][2].num()};
        mt.metal = (float)p["metallicFactor"].num(1); mt.rough = (float)p["roughnessFactor"].num(1);
        if (m.has("emissiveFactor")) {
            float s = (float)m["extensions"]["KHR_materials_emissive_strength"]["emissiveStrength"].num(1);
            mt.emit = v3((float)m["emissiveFactor"][0].num(), (float)m["emissiveFactor"][1].num(), (float)m["emissiveFactor"][2].num()) * s;
        }
        mt.clearcoat = (float)m["extensions"]["KHR_materials_clearcoat"]["clearcoatFactor"].num(0);
        out.mats.push_back(mt);
    }
    auto accessor = [&](int ai, std::vector<float>& fl, std::vector<uint32_t>& ix, int& comps) {
        const J& a = j["accessors"][ai]; const J& bv = j["bufferViews"][(size_t)a["bufferView"].num()];
        size_t base = (size_t)bv["byteOffset"].num(0) + (size_t)a["byteOffset"].num(0);
        int ct = (int)a["componentType"].num(); size_t cnt = (size_t)a["count"].num();
        std::string ty = a["type"].s; comps = ty == "VEC3" ? 3 : ty == "VEC2" ? 2 : ty == "VEC4" ? 4 : 1;
        size_t csz = ct == 5126 || ct == 5125 ? 4 : ct == 5123 || ct == 5122 ? 2 : 1;
        size_t stride = (size_t)bv["byteStride"].num(0); if (!stride) stride = csz * comps;
        for (size_t i = 0; i < cnt; i++)
            for (int c = 0; c < comps; c++) {
                const unsigned char* q = bin + base + i * stride + c * csz;
                if (ct == 5126) { float v; memcpy(&v, q, 4); fl.push_back(v); }
                else if (ct == 5125) { uint32_t v; memcpy(&v, q, 4); ix.push_back(v); }
                else if (ct == 5123) { uint16_t v; memcpy(&v, q, 2); ix.push_back(v); }
                else if (ct == 5121) ix.push_back(*q);
            }
    };
    // walk the default scene
    std::vector<std::pair<int, std::array<float, 16>>> stack;
    const J& sc = j["scenes"][(size_t)j["scene"].num(0)];
    std::array<float, 16> I{1, 0, 0, 0, 0, 1, 0, 0, 0, 0, 1, 0, 0, 0, 0, 1};
    for (size_t i = 0; i < sc["nodes"].size(); i++) stack.push_back({(int)sc["nodes"][i].num(), I});
    while (!stack.empty()) {
        auto [ni, parent] = stack.back(); stack.pop_back();
        const J& n = j["nodes"][ni];
        auto W = mul(parent, node_matrix(n));
        for (size_t c = 0; c < n["children"].size(); c++) stack.push_back({(int)n["children"][c].num(), W});
        if (!n.has("mesh")) continue;
        const J& mesh = j["meshes"][(size_t)n["mesh"].num()];
        for (size_t pi = 0; pi < mesh["primitives"].size(); pi++) {
            const J& pr = mesh["primitives"][pi];
            if ((int)pr["mode"].num(4) != 4) continue;
            std::vector<float> pos, nor; std::vector<uint32_t> idx, dummy; int cp, cn = 0, ci;
            accessor((int)pr["attributes"]["POSITION"].num(), pos, dummy, cp);
            if (pr["attributes"].has("NORMAL")) accessor((int)pr["attributes"]["NORMAL"].num(), nor, dummy, cn);
            if (pr.has("indices")) { std::vector<float> fx; accessor((int)pr["indices"].num(), fx, idx, ci); }
            else for (uint32_t k = 0; k < pos.size() / 3; k++) idx.push_back(k);
            Group g; g.node = n["name"].s; g.mesh = mesh["name"].s; g.material = (int)pr["material"].num(-1);
            auto tp = [&](uint32_t k) { float x = pos[k * 3], y = pos[k * 3 + 1], z = pos[k * 3 + 2];
                return v3(W[0] * x + W[4] * y + W[8] * z + W[12], W[1] * x + W[5] * y + W[9] * z + W[13], W[2] * x + W[6] * y + W[10] * z + W[14]); };
            auto tn = [&](uint32_t k) { if (nor.empty()) return v3(0, 0, 0); float x = nor[k * 3], y = nor[k * 3 + 1], z = nor[k * 3 + 2];
                return norm(v3(W[0] * x + W[4] * y + W[8] * z, W[1] * x + W[5] * y + W[9] * z, W[2] * x + W[6] * y + W[10] * z)); };
            for (size_t k = 0; k + 2 < idx.size(); k += 3)
                for (int q = 0; q < 3; q++) { g.P.push_back(tp(idx[k + q])); g.N.push_back(tn(idx[k + q])); }
            out.groups.push_back(std::move(g));
        }
    }
    return true;
}
}  // namespace gltf
