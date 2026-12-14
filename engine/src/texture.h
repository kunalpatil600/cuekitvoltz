// Host texture loader: any image ffmpeg can read -> rgb8 at a fixed size, appended to the scene's texture store.
// Paths are relative to the repo root (run.sh runs from there). Same path + size loads once.
#pragma once
#include <cstdio>
#include <string>
#include "scene.h"

inline int load_tex(Scene& S, const std::string& path, int w = 1024, int h = 0) {
    if (h <= 0) h = w;
    std::string key = path + "@" + std::to_string(w) + "x" + std::to_string(h);
    for (size_t i = 0; i < S.texPath.size(); i++) if (S.texPath[i] == key) return (int)i;
    std::string cmd = "ffmpeg -loglevel error -i '" + path + "' -vf scale=" + std::to_string(w) + ":" + std::to_string(h) +
                      ":flags=lanczos -f rawvideo -pix_fmt rgb24 - 2>/dev/null";
    FILE* f = popen(cmd.c_str(), "r");
    size_t n = (size_t)w * h * 3, off = S.texData.size();
    S.texData.resize(off + n);
    size_t got = f ? fread(S.texData.data() + off, 1, n, f) : 0;
    if (f) pclose(f);
    if (got != n) { fprintf(stderr, "[tex] failed to load %s (%zu/%zu bytes)\n", path.c_str(), got, n); S.texData.resize(off); return -1; }
    S.texInfo.push_back({(int)off, w, h});
    S.texPath.push_back(key);
    return (int)S.texInfo.size() - 1;
}

// an ambientCG material folder: assets/library/ambientcg/<id>/<id>_2K-JPG_{Color,NormalGL,Roughness}.jpg
struct PBRTex { int alb = -1, nrm = -1, rgh = -1; };
inline PBRTex load_acg(Scene& S, const std::string& id, int res = 1024) {
    std::string b = "assets/library/ambientcg/" + id + "/" + id + "_2K-JPG_";
    if (FILE* f = fopen((b + "Color.jpg").c_str(), "r")) fclose(f); else b = "assets/library/ambientcg/" + id + "/" + id + "_1K-JPG_";
    PBRTex t;
    t.alb = load_tex(S, b + "Color.jpg", res);
    t.nrm = load_tex(S, b + "NormalGL.jpg", res);
    t.rgh = load_tex(S, b + "Roughness.jpg", res);
    return t;
}
// apply a PBR set to a material: tile size in metres
inline Material pbr(const PBRTex& t, float tile, V3 tint = {1, 1, 1}, float roughMul = 1.f, float nrm = 1.f) {
    Material m; m.albedo = tint; m.tAlb = t.alb; m.tNrm = t.nrm; m.tRgh = t.rgh; m.rough = roughMul; m.spec = 0.5f;
    m.tileU = m.tileV = tile; m.nrmStr = nrm; return m;
}
