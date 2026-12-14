// neon engine: procedural scene (C++) -> GPU path tracer (CUDA) -> post -> frames.
// usage: neon --out <dir> [--frames a:b] [--fps 24] [--spp 64] [--w 1920 --h 816] [--preview] [--no-denoise] [--bounces N] [scene args]
#include <chrono>
#include <cstdio>
#include <cstdlib>
#include <cstring>
#include <string>
#include <sys/stat.h>
#include "render.h"
#include "post.h"

static void prog(int s, int n) { fprintf(stderr, "\r  sample %d/%d   ", s, n); }

int main(int argc, char** argv) {
    std::string out = "renders/neon";
    int f0 = 0, f1 = 0, spp = -1, w = -1, h = -1, bounces = -1; float fps = 24; bool preview = false, dn = true; int debug = 0; float fog = -1;
    for (int i = 1; i < argc; i++) {
        std::string a = argv[i];
        auto nxt = [&]() { return i + 1 < argc ? argv[++i] : (char*)""; };
        if (a == "--out") out = nxt();
        else if (a == "--frames") { std::string s = nxt(); auto c = s.find(':'); f0 = atoi(s.substr(0, c).c_str()); f1 = c == std::string::npos ? f0 : atoi(s.substr(c + 1).c_str()); }
        else if (a == "--fps") fps = atof(nxt());
        else if (a == "--spp") spp = atoi(nxt());
        else if (a == "--bounces") bounces = atoi(nxt());
        else if (a == "--w") w = atoi(nxt());
        else if (a == "--h") h = atoi(nxt());
        else if (a == "--preview") preview = true;
        else if (a == "--no-denoise") dn = false;
        else if (a == "--debug") debug = atoi(nxt());
        else if (a == "--fog") fog = atof(nxt());
    }
    mkdir(out.c_str(), 0755);
    auto T0 = std::chrono::steady_clock::now();
    Scene S;
    build_scene(S, argc, argv);
    if (w > 0) S.set.w = w;
    if (h > 0) S.set.h = h;
    if (spp > 0) S.set.spp = spp;
    if (preview) { S.set.w /= 2; S.set.h /= 2; if (spp < 0) S.set.spp = 16; }
    animate_scene(S, f0 / fps);   // so the renderer sees which instances move (OptiX motion-blur pipeline)
    Renderer* R = renderer_create(S);
    auto T1 = std::chrono::steady_clock::now();
    printf("[engine] scene built + uploaded in %.1f s; %dx%d, %d spp\n", std::chrono::duration<float>(T1 - T0).count(), S.set.w, S.set.h, S.set.spp);
    std::vector<float> rgb, depth; std::vector<uint8_t> px;
    for (int f = f0; f <= f1; f++) {
        auto a = std::chrono::steady_clock::now();
        animate_scene(S, f / fps);
        S.set.shutter = 0.5f / fps;
        if (w > 0) S.set.w = w;
        if (h > 0) S.set.h = h;
        if (spp > 0) S.set.spp = spp;
        if (preview) { S.set.w = (w > 0 ? w : 1920) / 2; S.set.h = (h > 0 ? h : 816) / 2; if (spp < 0) S.set.spp = 16; }
        S.set.debug = debug;
        if (bounces > 0) S.set.maxDepth = bounces;
        S.set.temporal = f1 > f0 ? 1 : 0;
        if (fog >= 0) S.set.fogDensity = fog;
        if (debug) { S.set.rain = 0; S.set.bloom = 0; }
        renderer_frame(R, S, f, rgb, depth, dn && !debug, prog);
        add_rain(S, rgb, depth, S.set.rain);
        bloom(rgb, S.set.w, S.set.h, S.set.bloom);
        finish(rgb, S.set.w, S.set.h, S.set.exposure, f, px);
        char path[512];
        snprintf(path, sizeof path, "%s/%04d.ppm", out.c_str(), f);
        write_ppm(path, px, S.set.w, S.set.h);
        float dt = std::chrono::duration<float>(std::chrono::steady_clock::now() - a).count();
        fprintf(stderr, "\r");
        printf("[engine] frame %d/%d  %.1f s  -> %s\n", f, f1, dt, path);
        fflush(stdout);
    }
    renderer_destroy(R);
    return 0;
}
