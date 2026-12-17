// Device code shared by the CUDA-kernel renderer (software BVH, render.cu) and the OptiX renderer (RT cores,
// optix_programs.cu): scene data, noise, surface patterns + textures, BSDF, lights, fog, sky.
// The includer defines `trace()` and then includes path.cuh (the path tracer body).
#pragma once
#include <cstdio>
#include <cuda_runtime.h>
#include "scene.h"

struct LightTri { int tri, inst; float cdf, w; };

struct Dev {
    Node* nodes; Tri* tris; Instance* insts; Material* mats; SpotLight* spots; LightTri* lights; int* triLight;
    int nInst, nSpots, nLights; float lightTotal;
    Camera c0, c1; Settings set; int frameSeed;
    float3* accum; float3* alb; float3* nrm; float* dep;
    const unsigned char* tex; const TexInfo* texInfo;
    unsigned long long handle;   // OptiX top-level traversable (0 when the software BVH is used)
};

// ------------------------------------------------------------------ rng
struct Rng { uint32_t s; __device__ float next() { s = s * 747796405u + 2891336453u; uint32_t w = ((s >> ((s >> 28u) + 4u)) ^ s) * 277803737u; w = (w >> 22u) ^ w; return (w >> 8) * (1.f / 16777216.f); } };

__device__ Xf inst_xf(const Instance& I, float t) {
    Xf m = xf_mul(I.local, xf_rx(I.spin0 + I.spinRate * t));
    m = xf_mul(xf_rx(I.roll0 + I.rollRate * t), m);
    m = xf_mul(xf_rz(I.yaw0 + I.yawRate * t), m);
    m.t = m.t + I.pos0 + I.vel * t;
    return m;
}

struct Hit { float t, u, v; int tri, inst; };

// ------------------------------------------------------------------ procedural noise
__device__ float vnoise(float x, float y) {
    int ix = (int)floorf(x), iy = (int)floorf(y); float fx = x - ix, fy = y - iy;
    fx = fx * fx * (3 - 2 * fx); fy = fy * fy * (3 - 2 * fy);
    float a = hash1(ix, iy), b = hash1(ix + 1, iy), c = hash1(ix, iy + 1), d = hash1(ix + 1, iy + 1);
    return lerpf(lerpf(a, b, fx), lerpf(c, d, fx), fy);
}
__device__ float fbm(float x, float y) { float s = 0, a = 0.5f; for (int i = 0; i < 5; i++) { s += a * vnoise(x, y); x *= 2.03f; y *= 2.03f; a *= 0.5f; } return s; }

// ------------------------------------------------------------------ surface
struct Surf { V3 albedo, emit, n; float rough, metal, coat, coatRough, spec, glass; V3 cn; };   // cn: clear-coat normal (no flakes)

__device__ V3 tex_rgb(const Dev& D, int id, float u, float v) {
    TexInfo ti = D.texInfo[id];
    float x = (u - floorf(u)) * ti.w - 0.5f, y = (1.f - (v - floorf(v))) * ti.h - 0.5f;
    int x0 = (int)floorf(x), y0 = (int)floorf(y); float fx = x - x0, fy = y - y0;
    auto px = [&](int i, int j) {
        i = ((i % ti.w) + ti.w) % ti.w; j = ((j % ti.h) + ti.h) % ti.h;
        const unsigned char* q = D.tex + ti.off + 3 * (j * ti.w + i);
        return v3(q[0], q[1], q[2]) * (1.f / 255.f);
    };
    return lerp(lerp(px(x0, y0), px(x0 + 1, y0), fx), lerp(px(x0, y0 + 1), px(x0 + 1, y0 + 1), fx), fy);
}
__device__ V3 srgb_lin(V3 c) { return v3(powf(c.x, 2.2f), powf(c.y, 2.2f), powf(c.z, 2.2f)); }

__device__ Surf shade(const Dev& D, const Material& M, V3 P, V3 n, float u, float v, float time, V3 tg = V3{0, 0, 0}, V3 bt = V3{0, 0, 0}) {
    Surf s{M.albedo, M.emit, n, M.rough, M.metal, M.coat, M.coatRough, M.spec, M.glass, n};
    {
        float tu = u / M.tileU, tv = v / M.tileV;
        if (M.tAlb >= 0) s.albedo = M.albedo * srgb_lin(tex_rgb(D, M.tAlb, tu, tv));
        if (M.tEmit >= 0) s.emit = M.emit * srgb_lin(tex_rgb(D, M.tEmit, tu, tv));
        if (M.tRgh >= 0) s.rough = fminf(1.f, M.rough * tex_rgb(D, M.tRgh, tu, tv).x);
        if (M.tNrm >= 0 && dot(tg, tg) > 1e-12f) {
            V3 t = norm(tg - n * dot(n, tg));
            V3 b = cross(n, t); if (dot(b, bt) < 0) b = -b;
            V3 m = tex_rgb(D, M.tNrm, tu, tv) * 2.f - v3(1.f);
            s.n = norm(t * (m.x * M.nrmStr) + b * (m.y * M.nrmStr) + n * fmaxf(m.z, 0.2f));
        }
    }
    switch (M.pattern) {
    case PAT_WINDOWS: {
        float fh = M.p0, bw = M.p1;
        int fl = (int)floorf(v / fh), bay = (int)floorf(u / bw);
        float fu = u / bw - bay, fv = v / fh - fl;
        bool win = fu > 0.1f && fu < 0.9f && fv > 0.16f && fv < 0.86f;
        bool rib = fu < 0.04f || fu > 0.96f;
        if (win) {
            s.albedo = v3(0.012f); s.rough = 0.04f; s.spec = 1.0f; s.metal = 0;
            float floorLit = hash1(fl, (int)(M.p3 * 7), 11) < 0.82f ? 1.f : 0.f;   // whole dark floors
            float h = hash1(bay, fl, (int)(u * 0.01f + 1000));
            if (h < M.p2 * floorLit) {
                float k = hash1(bay, fl, 77);
                V3 c = k < 0.45f ? v3(1.0f, 0.72f, 0.42f) : k < 0.75f ? v3(0.62f, 0.8f, 1.0f) : k < 0.88f ? v3(0.95f, 0.35f, 0.9f) : v3(0.35f, 1.0f, 0.95f);
                if (M.p3 >= 100.f)   // homely palette (p3 = 100 + seed): warm tungsten, soft white, a few cool tube lights
                    c = k < 0.55f ? v3(1.0f, 0.66f, 0.36f) : k < 0.85f ? v3(1.0f, 0.88f, 0.7f) : v3(0.78f, 0.9f, 1.0f);
                float blind = smooth(0.3f, 0.32f, fv) * (hash1(bay, fl, 5) < 0.4f ? 0.5f : 1.f);   // half-drawn blinds
                s.emit = c * (M.emit.x * (0.4f + 0.9f * hash1(bay, fl, 9)) * (0.35f + 0.65f * blind));
            } else s.emit = v3(0);
        } else {
            s.emit = v3(0);
            s.albedo = rib ? M.albedo * 1.4f : M.albedo; s.rough = 0.55f; s.spec = 0.4f;
        }
    } break;
    case PAT_WET_ROAD: {
        float x = P.x, y = P.y;
        float pud = smooth(0.42f, 0.52f, fbm(x * 0.09f + 3.1f, y * 0.25f));
        float grain = fbm(x * 3.f, y * 3.f);
        s.albedo = v3(0.035f + 0.025f * grain) * (1 - 0.45f * pud);
        s.rough = lerpf(0.16f, 0.01f, pud); s.spec = 1.0f; s.coat = 0.35f + pud * 0.65f; s.coatRough = 0.01f;
        // lane paint from uv: u along the road (m), v across (m from the left edge)
        float lane = M.p0;   // lane width
        float vv = v / lane, fvv = vv - floorf(vv);
        bool dash = (fmodf(fabsf(u), 12.f) < 5.f) && (fvv < 0.025f || fvv > 0.975f) && v > 0.5f && v < M.p1 - 0.5f;
        bool edge = (v > 0.3f && v < 0.45f) || (v > M.p1 - 0.45f && v < M.p1 - 0.3f);
        if (dash || edge) { s.albedo = v3(0.55f) * (0.8f + 0.2f * grain); s.rough = lerpf(0.35f, 0.08f, pud); }
        // rain ripples: expanding rings from random drops in a 0.6 m grid
        V3 dn = v3(0);
        float cs = 0.6f;
        int cx = (int)floorf(x / cs), cy = (int)floorf(y / cs);
        for (int i = -1; i <= 1; i++) for (int j = -1; j <= 1; j++) {
            int gx = cx + i, gy = cy + j;
            float px = (gx + hash1(gx, gy, 1)) * cs, py = (gy + hash1(gx, gy, 2)) * cs;
            float per = 0.7f + 0.6f * hash1(gx, gy, 3);
            float ph = fmodf(time + hash1(gx, gy, 4) * per, per) / per;
            float r = ph * 0.45f, dx = x - px, dy = y - py, dd = sqrtf(dx * dx + dy * dy) + 1e-4f;
            float w = sinf((dd - r) * 60.f) * expf(-fabsf(dd - r) * 25.f) * (1 - ph);
            dn = dn + v3(dx / dd, dy / dd, 0) * w;
        }
        s.n = norm(n + dn * (0.06f + 0.18f * pud));
    } break;
    case PAT_SIDEWALK: {
        float gu = fabsf(u - roundf(u)), gv = fabsf(v - roundf(v * 1.f) / 1.f);
        bool grout = gu < 0.02f || gv < 0.02f;
        float t = hash1((int)floorf(u), (int)floorf(v), 3);
        float pud = smooth(0.55f, 0.62f, fbm(P.x * 0.2f, P.y * 0.4f));
        s.albedo = grout ? v3(0.02f) : M.albedo * (0.8f + 0.4f * t) * (1 - 0.3f * pud);
        s.rough = lerpf(0.3f, 0.03f, pud); s.spec = 0.8f;
    } break;
    case PAT_NEON_SIGN: {
        // neon-tube glyphs: each cell (p0 metres) holds an abstract character of 2-4 strokes on a 3x3 node grid
        // (no real script or brand); tubes have a bright core and a soft halo, the sign has a dim backing
        float cs = M.p0;
        int gx = (int)floorf(u / cs), gy = (int)floorf(v / cs);
        float lx = u / cs - gx, ly = v / cs - gy;
        int seed = (int)M.p1;
        float dmin = 1e3f;
        int ns = (M.p2 > 0 ? 3 : 2) + (int)(hash1(gx, gy, seed) * 3.f);
        for (int k = 0; k < ns; k++) {
            int a = (int)(hash1(gx, gy, seed * 7 + k) * 9.f), b;
            int ax = a % 3, ay = a / 3;
            bool horiz = hash1(gx, gy, seed * 13 + k) < 0.5f;
            int len_ = 1 + (int)(hash1(gx, gy, seed * 17 + k) * 2.f);
            int bx = horiz ? min(2, ax + len_) : ax, by = horiz ? ay : min(2, ay + len_);
            if (bx == ax && by == ay) { bx = ax > 0 ? ax - 1 : ax + 1; }
            (void)b;
            float x0 = 0.2f + 0.3f * ax, y0 = 0.18f + 0.32f * ay, x1 = 0.2f + 0.3f * bx, y1 = 0.18f + 0.32f * by;
            float dx = x1 - x0, dy = y1 - y0, t = clampf(((lx - x0) * dx + (ly - y0) * dy) / (dx * dx + dy * dy + 1e-6f), 0.f, 1.f);
            float ex = lx - x0 - dx * t, ey = ly - y0 - dy * t;
            dmin = fminf(dmin, sqrtf(ex * ex + ey * ey));
        }
        float th = M.p2 > 0 ? M.p2 : 0.035f;
        float core = 1.f - smooth(th, th + 0.025f, dmin);
        float halo = expf(-dmin * 14.f) * 0.18f;
        float flick = hash1(gy / 4, (int)(time * 5.f), seed) < 0.03f ? 0.3f : 1.f;   // occasional flicker per word
        s.emit = M.emit * ((core + halo) * flick) + M.emit * 0.015f;
        s.albedo = v3(0.02f); s.rough = 0.25f;
    } break;
    case PAT_STRIPES: {
        float f = u / M.p0 - time * M.p1; f -= floorf(f);
        s.emit = M.emit * (f < 0.35f ? 1.f : 0.06f);
    } break;
    case PAT_CRACKED: {
        float x = P.x, y = P.y;
        // voronoi F2-F1 -> crack lines
        float sc = 0.55f, px = x * sc, py = y * sc; int cx = (int)floorf(px), cy = (int)floorf(py);
        float f1 = 9, f2 = 9;
        for (int i = -1; i <= 1; i++) for (int j = -1; j <= 1; j++) {
            float fx = cx + i + hash1(cx + i, cy + j, 5), fy = cy + j + hash1(cx + i, cy + j, 6);
            float d = (px - fx) * (px - fx) + (py - fy) * (py - fy);
            if (d < f1) { f2 = f1; f1 = d; } else if (d < f2) f2 = d;
        }
        float edge = sqrtf(f2) - sqrtf(f1);
        float crack = (1 - smooth(0.0f, 0.035f, edge)) * smooth(0.35f, 0.6f, fbm(x * 0.3f, y * 0.3f));
        float patch = smooth(0.55f, 0.6f, fbm(x * 0.08f + 7, y * 0.08f));
        float dust = fbm(x * 1.7f, y * 1.7f);
        V3 base = lerp(v3(0.11f, 0.105f, 0.1f), v3(0.07f, 0.07f, 0.075f), patch) * (0.75f + 0.5f * dust);
        base = lerp(base, v3(0.2f, 0.17f, 0.13f), smooth(0.6f, 0.8f, fbm(x * 0.5f + 3, y * 0.5f)) * 0.5f);   // sand
        if (M.p1 > 0) {   // faded painted line
            float dl = fabsf(v - M.p0);
            float paint = (1 - smooth(0.06f, 0.09f, dl)) * smooth(0.3f, 0.7f, fbm(x * 0.6f, y * 2.f)) * (fmodf(fabsf(u), 9.f) < 5.f ? 1.f : 0.f);
            base = lerp(base, v3(0.55f, 0.42f, 0.1f), paint * 0.8f);
        }
        s.albedo = base * (1 - 0.85f * crack); s.rough = 0.85f; s.spec = 0.35f;
        s.n = norm(n + v3(dust - 0.5f, fbm(y * 1.7f, x * 1.7f) - 0.5f, 0) * 0.15f);
    } break;
    case PAT_CONCRETE: {
        float b = fbm(P.x * 0.15f + P.y * 0.15f, P.z * 0.15f);
        float streak = fbm((P.x + P.y) * 2.5f, P.z * 0.08f);
        float base = smooth(3.f, 0.f, P.z) * 0.35f;
        s.albedo = M.albedo * (0.75f + 0.5f * b) * (1 - 0.35f * smooth(0.5f, 0.8f, streak)) * (1 - base);
        s.rough = 0.8f; s.spec = 0.4f;
    } break;
    case PAT_POSTER: {
        float W = M.p0, Hh = M.p1; int seed = (int)M.p2;
        float a = u / W - floorf(u / W), b = v / Hh - floorf(v / Hh);
        V3 c1 = M.emit, c2 = M.albedo * maxc(M.emit) / fmaxf(maxc(M.albedo), 1e-3f);
        V3 c = lerp(c1, c2, smooth(0.f, 1.f, b * 0.8f + a * 0.2f));
        float ccx = 0.3f + 0.4f * hash1(seed, 1), ccy = 0.35f + 0.4f * hash1(seed, 2), rr = 0.12f + 0.15f * hash1(seed, 3);
        float dc = sqrtf((a - ccx) * (a - ccx) * (W / Hh) * (W / Hh) + (b - ccy) * (b - ccy));
        c = lerp(c, v3(maxc(c1) * 1.2f), (1 - smooth(rr - 0.01f, rr + 0.01f, dc)) * 0.85f);           // bright disc
        float band = fmodf(a * 3.f + b * (1.5f + hash1(seed, 4)) + 10, 1.f);
        c = c * (band < 0.12f ? 0.25f : 1.f);                                                        // diagonal bands
        float scan = 0.85f + 0.15f * sinf(v * 90.f);                                                 // screen lines
        float edge = smooth(0.f, 0.02f, a) * smooth(1.f, 0.98f, a) * smooth(0.f, 0.02f, b) * smooth(1.f, 0.98f, b);
        s.emit = c * (scan * edge); s.albedo = v3(0.02f); s.rough = 0.3f;
    } break;
    case PAT_BRICK: {
        float bh = 0.075f, bw = 0.24f;
        int row = (int)floorf(v / bh);
        float uu = u + (row & 1) * bw * 0.5f;
        int col = (int)floorf(uu / bw);
        float fu = uu / bw - col, fv = v / bh - row;
        bool mortar = fu < 0.04f || fv < 0.13f;
        float h = hash1(col, row, 21), g = fbm(P.x * 0.4f + P.y * 0.4f, P.z * 0.4f);
        V3 b = M.albedo * (0.65f + 0.55f * h) * (0.8f + 0.4f * g);
        if (hash1(col, row, 22) < 0.08f) b = b * 0.55f;
        s.albedo = mortar ? v3(0.09f, 0.085f, 0.08f) * (0.8f + 0.4f * g) : b;
        s.rough = 0.85f; s.spec = 0.3f;
        if (mortar) s.n = norm(n * 0.9f);
    } break;
    case PAT_CARPAINT: {
        // metallic flakes: tiny random normal tilts under the clear coat
        int fx = (int)floorf(P.x * 900), fy = (int)floorf(P.y * 900), fz = (int)floorf(P.z * 900);
        V3 j = v3(hash1(fx, fy, fz) - 0.5f, hash1(fy, fz, fx) - 0.5f, hash1(fz, fx, fy) - 0.5f);
        s.n = norm(n + j * 0.06f);   // flakes tilt the base layer only; the coat keeps s.cn
    } break;
    default: break;
    }
    return s;
}

// ------------------------------------------------------------------ BSDF (diffuse + GGX spec + GGX coat), in world space
__device__ float D_ggx(float nh, float a) { float a2 = a * a, d = nh * nh * (a2 - 1) + 1; return a2 / (PI * d * d + 1e-12f); }
__device__ float G1(float nv, float a) { float a2 = a * a; return 2 * nv / (nv + sqrtf(a2 + (1 - a2) * nv * nv) + 1e-12f); }
__device__ V3 fresnel(V3 f0, float c) { float m = powf(1 - clampf(c, 0.f, 1.f), 5.f); return f0 + (v3(1) - f0) * m; }

struct Lobes { float pd, ps, pc; V3 f0; float as, ac; };
__device__ Lobes lobes(const Surf& s) {
    Lobes L;
    L.f0 = lerp(v3(0.08f * s.spec), s.albedo, s.metal);
    L.as = fmaxf(0.002f, s.rough * s.rough); L.ac = fmaxf(0.002f, s.coatRough * s.coatRough);
    float wd = lum(s.albedo) * (1 - s.metal), ws = fmaxf(0.12f, lum(L.f0) * 2.5f), wc = s.coat * 0.25f;
    float t = wd + ws + wc; L.pd = wd / t; L.ps = ws / t; L.pc = wc / t;
    return L;
}
__device__ void bsdf_eval(const Surf& s, const Lobes& L, V3 n, V3 wo, V3 wi, V3& f, float& pdf) {
    float nl = dot(n, wi), nv = dot(n, wo);
    f = v3(0); pdf = 0;
    if (nl <= 0 || nv <= 0) return;
    V3 h = norm(wo + wi); float nh = fmaxf(dot(n, h), 0.f), vh = fmaxf(dot(wo, h), 1e-4f);
    V3 Fs = fresnel(L.f0, vh);
    float Fc = s.coat * (0.04f + 0.96f * powf(1 - vh, 5.f));
    V3 diff = s.albedo * ((1 - s.metal) / PI) * (1 - lum(Fs)) * (1 - Fc);
    float Ds = D_ggx(nh, L.as);
    V3 spec = Fs * (Ds * G1(nl, L.as) * G1(nv, L.as) / (4 * nl * nv)) * (1 - Fc);
    // clear coat on its own (smooth) normal
    float cl = fmaxf(dot(s.cn, wi), 1e-4f), cv = fmaxf(dot(s.cn, wo), 1e-4f), ch = fmaxf(dot(s.cn, h), 0.f);
    float Dc = D_ggx(ch, L.ac);
    float coat = (dot(s.cn, wi) > 0 && dot(s.cn, wo) > 0) ? Fc * Dc * G1(cl, L.ac) * G1(cv, L.ac) / (4 * cl * cv) : 0.f;
    f = diff + spec + v3(coat);
    pdf = L.pd * nl / PI + L.ps * Ds * nh / (4 * vh) + L.pc * Dc * ch / (4 * vh);
}
__device__ V3 ggx_h(V3 n, float a, float u1, float u2) {
    float phi = 2 * PI * u1, ct = sqrtf((1 - u2) / (1 + (a * a - 1) * u2)), st = sqrtf(fmaxf(0.f, 1 - ct * ct));
    V3 t, b; onb(n, t, b);
    return norm(t * (st * cosf(phi)) + b * (st * sinf(phi)) + n * ct);
}

// ------------------------------------------------------------------ lights
__device__ float hg(float c, float g) { float d = 1 + g * g - 2 * g * c; return (1 - g * g) / (4 * PI * d * sqrtf(d)); }

__device__ void tri_world(const Dev& D, int tri, int inst, float time, V3& a, V3& b, V3& c, Xf& X) {
    X = inst_xf(D.insts[inst], time);
    const Tri& T = D.tris[tri];
    a = xf_p(X, T.a); b = xf_p(X, T.b); c = xf_p(X, T.c);
}
// emissive triangle sample: returns point, normal, emission, pdf (area measure, includes selection)
__device__ bool sample_light(const Dev& D, Rng& r, float time, V3& p, V3& nl, V3& Le, float& pdfA, int& li) {
    if (D.nLights == 0) return false;
    float x = r.next() * D.lightTotal;
    int lo = 0, hi = D.nLights - 1;
    while (lo < hi) { int m = (lo + hi) / 2; if (D.lights[m].cdf < x) lo = m + 1; else hi = m; }
    li = lo;
    const LightTri& L = D.lights[lo];
    V3 a, b, c; Xf X; tri_world(D, L.tri, L.inst, time, a, b, c, X);
    float u = r.next(), v = r.next(); if (u + v > 1) { u = 1 - u; v = 1 - v; }
    p = a + (b - a) * u + (c - a) * v;
    V3 cr = cross(b - a, c - a); float area = 0.5f * len(cr);
    nl = cr / (2 * area + 1e-12f);
    const Tri& T = D.tris[L.tri];
    float uu = T.ua + (T.ub - T.ua) * u + (T.uc - T.ua) * v, vv = T.va + (T.vb - T.va) * u + (T.vc - T.va) * v;
    Surf s = shade(D, D.mats[T.mat], p, nl, uu, vv, time);
    Le = s.emit;
    pdfA = (L.w / D.lightTotal) / area;
    return true;
}
__device__ float light_pdfA(const Dev& D, int tri, int inst, float time) {
    int li = D.triLight[tri];
    if (li < 0) return 0;
    V3 a, b, c; Xf X; tri_world(D, tri, inst, time, a, b, c, X);
    float area = 0.5f * len(cross(b - a, c - a));
    return (D.lights[li].w / D.lightTotal) / area;
}
__device__ V3 spot_eval(const Dev& D, int i, float time, V3 P, V3& L, float& dist) {
    const SpotLight& S = D.spots[i];
    V3 sp = S.pos, sd = S.dir;
    if (S.inst >= 0) { Xf X = inst_xf(D.insts[S.inst], time); sp = xf_p(X, sp); sd = xf_v(X, sd); }
    V3 d = sp - P; dist = len(d); L = d / dist;
    float c = dot(-L, sd);
    return S.col * (smooth(S.cosOuter, S.cosInner, c) / (dist * dist));
}
__device__ V3 spot_pos(const Dev& D, int i, float time) {
    const SpotLight& S = D.spots[i];
    if (S.inst >= 0) { Xf X = inst_xf(D.insts[S.inst], time); return xf_p(X, S.pos); }
    return S.pos;
}
__device__ V3 sky(const Settings& st, V3 d, bool disk = true) {
    float h = clampf(d.z, -0.2f, 1.f);
    V3 c = lerp(st.skyHorizon, st.skyZenith, sqrtf(fmaxf(h, 0.f)));
    if (maxc(st.sunCol) > 0) {
        float cs = fmaxf(dot(d, st.sunDir), 0.f);
        c = c + st.sunCol * (0.035f * powf(cs, 6.f) + 0.06f * powf(cs, 60.f) + 0.3f * powf(cs, 900.f));   // aureole
        if (disk && cs > st.sunCos) c = c + st.sunCol / (2 * PI * (1 - st.sunCos));
        if (d.z < 0) c = c * fmaxf(0.2f, 1 + d.z * 3);
    }
    return c;
}
// exponential height fog: optical depth along o + d t, free-flight distance sampling, local density
__device__ float fog_sigma(const Settings& st, float z) { return st.fogDensity * expf(-fmaxf(z, -5.f) / st.fogHeight); }
__device__ float fog_tau(const Settings& st, V3 o, V3 d, float t) {
    float k = fog_sigma(st, o.z), H = st.fogHeight;
    if (fabsf(d.z) * t < 1e-3f * H) return k * t;
    return k * H / d.z * (1 - expf(-d.z * t / H));
}
__device__ float fog_sample(const Settings& st, V3 o, V3 d, float u) {
    float tau = -logf(1 - u), k = fog_sigma(st, o.z), H = st.fogHeight;
    if (k <= 0) return 1e30f;
    if (fabsf(d.z) < 1e-5f) return tau / k;
    float a = 1 - tau * d.z / (k * H);
    if (a <= 0) return 1e30f;
    return -H / d.z * logf(a);
}
__device__ V3 sun_dir_sample(const Settings& st, Rng& r) {
    float ct = 1 - r.next() * (1 - st.sunCos), st_ = sqrtf(fmaxf(0.f, 1 - ct * ct)), ph = 2 * PI * r.next();
    V3 t, b; onb(st.sunDir, t, b);
    return norm(t * (st_ * cosf(ph)) + b * (st_ * sinf(ph)) + st.sunDir * ct);
}
