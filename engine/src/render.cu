// GPU path tracer: every pixel's colour is computed here.
// Per sample: camera ray (thin lens, motion-blur time) -> instance BVH traversal -> homogeneous fog (free-flight
// scattering + equi-angular sampling of spot lights for visible beams) -> surface: procedural pattern, emission (MIS),
// next-event estimation to one emissive triangle (MIS) + one spot light, BSDF sample (diffuse / GGX spec / clear coat
// / thin glass), Russian roulette. Then an edge-aware a-trous denoiser guided by albedo, normal and depth.
#include "device.cuh"
#include "render.h"

#define CK(x) do { cudaError_t e_ = (x); if (e_ != cudaSuccess) { fprintf(stderr, "CUDA %s at %s:%d\n", cudaGetErrorString(e_), __FILE__, __LINE__); exit(1); } } while (0)

// ------------------------------------------------------------------ software traversal (fallback when OptiX is unavailable)

__device__ __forceinline__ bool box_hit(V3 lo, V3 hi, V3 o, V3 inv, float tmax, float& tn) {
    float t0x = (lo.x - o.x) * inv.x, t1x = (hi.x - o.x) * inv.x;
    float t0y = (lo.y - o.y) * inv.y, t1y = (hi.y - o.y) * inv.y;
    float t0z = (lo.z - o.z) * inv.z, t1z = (hi.z - o.z) * inv.z;
    float a = fmaxf(fmaxf(fminf(t0x, t1x), fminf(t0y, t1y)), fminf(t0z, t1z));
    float b = fminf(fminf(fmaxf(t0x, t1x), fmaxf(t0y, t1y)), fmaxf(t0z, t1z));
    tn = a;
    return b >= fmaxf(a, 0.f) && a < tmax;
}

// shadow = true: any opaque hit ends the search (glass is ignored)
__device__ bool trace(const Dev& D, V3 O, V3 Dir, float tmax, float time, Hit& h, bool shadow) {
    h.t = tmax; h.tri = -1;
    for (int ii = 0; ii < D.nInst; ii++) {
        const Instance& I = D.insts[ii];
        Xf X = inst_xf(I, time);
        V3 o = xf_ip(X, O), d = xf_iv(X, Dir);
        V3 inv = {1.f / (fabsf(d.x) > 1e-9f ? d.x : 1e-9f), 1.f / (fabsf(d.y) > 1e-9f ? d.y : 1e-9f), 1.f / (fabsf(d.z) > 1e-9f ? d.z : 1e-9f)};
        int stack[40]; int sp = 0; stack[sp++] = I.nodeOff;
        while (sp) {
            const Node nd = D.nodes[stack[--sp]];
            float tn;
            if (!box_hit(nd.lo, nd.hi, o, inv, h.t, tn)) continue;
            if (nd.count > 0) {
                for (int k = 0; k < nd.count; k++) {
                    int ti = I.triOff + nd.first + k;
                    const Tri& T = D.tris[ti];
                    V3 e1 = T.b - T.a, e2 = T.c - T.a, p = cross(d, e2);
                    float det = dot(e1, p);
                    if (fabsf(det) < 1e-12f) continue;
                    float id = 1.f / det; V3 s = o - T.a;
                    float u = dot(s, p) * id; if (u < 0 || u > 1) continue;
                    V3 q = cross(s, e1);
                    float v = dot(d, q) * id; if (v < 0 || u + v > 1) continue;
                    float t = dot(e2, q) * id;
                    if (t > 1e-4f && t < h.t) {
                        if (shadow && D.mats[T.mat].glass > 0) continue;
                        h.t = t; h.u = u; h.v = v; h.tri = ti; h.inst = ii;
                        if (shadow) return true;
                    }
                }
            } else {
                int l = I.nodeOff + nd.first, r = l + 1;
                float tl, tr;
                bool hl = box_hit(D.nodes[l].lo, D.nodes[l].hi, o, inv, h.t, tl);
                bool hr = box_hit(D.nodes[r].lo, D.nodes[r].hi, o, inv, h.t, tr);
                if (hl && hr) { if (tl < tr) { stack[sp++] = r; stack[sp++] = l; } else { stack[sp++] = l; stack[sp++] = r; } }
                else if (hl) stack[sp++] = l;
                else if (hr) stack[sp++] = r;
            }
        }
    }
    return h.tri >= 0;
}

#include "path.cuh"

__global__ void k_sample(Dev D, int sample) {
    int px = blockIdx.x * blockDim.x + threadIdx.x, py = blockIdx.y * blockDim.y + threadIdx.y;
    render_sample(D, px, py, sample);
}

// ------------------------------------------------------------------ a-trous denoiser (guided by albedo, normal, depth)
__global__ void k_atrous(const float3* in, float3* out, const float3* alb, const float3* nrm, const float* dep, int w, int h, int step, float sc, float sn, float sd, float sa) {
    int x = blockIdx.x * blockDim.x + threadIdx.x, y = blockIdx.y * blockDim.y + threadIdx.y;
    if (x >= w || y >= h) return;
    const float k[3] = {3.f / 8, 1.f / 4, 1.f / 16};
    int i = y * w + x;
    float3 c0 = in[i], a0 = alb[i], n0 = nrm[i]; float d0 = dep[i];
    float3 sum = make_float3(0, 0, 0); float ws = 0;
    float l0 = 0.2126f * c0.x + 0.7152f * c0.y + 0.0722f * c0.z;
    for (int dy = -2; dy <= 2; dy++) for (int dx = -2; dx <= 2; dx++) {
        int xx = min(max(x + dx * step, 0), w - 1), yy = min(max(y + dy * step, 0), h - 1), j = yy * w + xx;
        float3 c = in[j], a = alb[j], n = nrm[j]; float d = dep[j];
        float l = 0.2126f * c.x + 0.7152f * c.y + 0.0722f * c.z;
        float wc = expf(-fabsf(logf(1 + l) - logf(1 + l0)) / sc);
        float nn0 = n0.x * n0.x + n0.y * n0.y + n0.z * n0.z, nn = n.x * n.x + n.y * n.y + n.z * n.z;
        float wn = (nn0 < 0.25f || nn < 0.25f) ? (nn0 < 0.25f && nn < 0.25f ? 1.f : 0.2f)   // fog / glass pixels have no surface normal
                                               : powf(fmaxf(0.f, (n.x * n0.x + n.y * n0.y + n.z * n0.z) * rsqrtf(nn * nn0)), sn);
        float wd = expf(-fabsf(d - d0) / (sd * (d0 + 1e-3f) * step));
        float da = fabsf(a.x - a0.x) + fabsf(a.y - a0.y) + fabsf(a.z - a0.z);
        float wa = expf(-da / sa);
        float wgt = k[abs(dx)] * k[abs(dy)] * wc * wn * wd * wa;
        sum.x += c.x * wgt; sum.y += c.y * wgt; sum.z += c.z * wgt; ws += wgt;
    }
    out[i] = ws > 1e-8f ? make_float3(sum.x / ws, sum.y / ws, sum.z / ws) : c0;
}
__global__ void k_scale(float3* a, float3* o, int n, float s) {
    int i = blockIdx.x * blockDim.x + threadIdx.x;
    if (i < n) o[i] = make_float3(a[i].x * s, a[i].y * s, a[i].z * s);
}

// ------------------------------------------------------------------ host side
#include <optix_function_table_definition.h>
#include "optix_host.h"

struct Renderer {
    OX ox;
    Dev d{};
    std::vector<int> blasNode, blasTri;
    std::vector<LightTri> lights;
    float3 *b0 = nullptr, *b1 = nullptr;
    int w = 0, h = 0;
};

Renderer* renderer_create(const Scene& S) {
    auto* R = new Renderer;
    std::vector<Node> nodes; std::vector<Tri> tris;
    size_t total = 0;
    for (size_t m = 0; m < S.meshes.size(); m++) {
        BVH b; b.build(S.meshes[m].tris);
        R->blasNode.push_back((int)nodes.size()); R->blasTri.push_back((int)tris.size());
        nodes.insert(nodes.end(), b.nodes.begin(), b.nodes.end());
        tris.insert(tris.end(), b.tris.begin(), b.tris.end());
        total += b.tris.size();
    }
    printf("[engine] %zu triangles in %zu meshes, %zu BVH nodes\n", total, S.meshes.size(), nodes.size());
    // emissive light list: every emissive triangle of every instance (patterns weighted by their lit share)
    std::vector<int> triLight(tris.size(), -1);
    float acc = 0;
    for (size_t ii = 0; ii < S.insts.size(); ii++) {
        int m = S.instMesh[ii];
        for (int t = R->blasTri[m]; t < R->blasTri[m] + (int)S.meshes[m].tris.size(); t++) {
            const Material& M = S.mats[tris[t].mat];
            float e = lum(M.emit);
            if (e <= 0) continue;
            float share = M.tEmit >= 0 ? 0.3f : M.pattern == PAT_WINDOWS ? M.p2 * 0.45f : M.pattern == PAT_NEON_SIGN ? 0.4f : M.pattern == PAT_STRIPES ? 0.4f : 1.f;
            float area = 0.5f * len(cross(tris[t].b - tris[t].a, tris[t].c - tris[t].a));
            V3 cen = (tris[t].a + tris[t].b + tris[t].c) / 3.f;
            if (S.instMesh[ii] == 0 && (cen.x < S.set.lightLo.x || cen.y < S.set.lightLo.y || cen.z < S.set.lightLo.z ||
                                        cen.x > S.set.lightHi.x || cen.y > S.set.lightHi.y || cen.z > S.set.lightHi.z)) continue;
            float w = area * e * share;
            if (w <= 0) continue;
            acc += w;
            if (triLight[t] < 0) triLight[t] = (int)R->lights.size();
            R->lights.push_back({t, (int)ii, acc, w});
        }
    }
    printf("[engine] %zu emissive light triangles\n", R->lights.size());
    Dev& d = R->d;
    CK(cudaMalloc(&d.nodes, nodes.size() * sizeof(Node))); CK(cudaMemcpy(d.nodes, nodes.data(), nodes.size() * sizeof(Node), cudaMemcpyHostToDevice));
    CK(cudaMalloc(&d.tris, tris.size() * sizeof(Tri))); CK(cudaMemcpy(d.tris, tris.data(), tris.size() * sizeof(Tri), cudaMemcpyHostToDevice));
    {
        std::vector<unsigned char> td = S.texData; if (td.empty()) td.resize(4);
        std::vector<TexInfo> ti = S.texInfo; if (ti.empty()) ti.push_back({0, 1, 1});
        unsigned char* a; TexInfo* b;
        CK(cudaMalloc(&a, td.size())); CK(cudaMemcpy(a, td.data(), td.size(), cudaMemcpyHostToDevice));
        CK(cudaMalloc(&b, ti.size() * sizeof(TexInfo))); CK(cudaMemcpy(b, ti.data(), ti.size() * sizeof(TexInfo), cudaMemcpyHostToDevice));
        d.tex = a; d.texInfo = b;
        printf("[engine] %zu textures, %.1f MB\n", S.texInfo.size(), td.size() / 1048576.0);
    }
    CK(cudaMalloc(&d.mats, S.mats.size() * sizeof(Material))); CK(cudaMemcpy(d.mats, S.mats.data(), S.mats.size() * sizeof(Material), cudaMemcpyHostToDevice));
    CK(cudaMalloc(&d.triLight, triLight.size() * sizeof(int))); CK(cudaMemcpy(d.triLight, triLight.data(), triLight.size() * sizeof(int), cudaMemcpyHostToDevice));
    if (!R->lights.empty()) { CK(cudaMalloc(&d.lights, R->lights.size() * sizeof(LightTri))); CK(cudaMemcpy(d.lights, R->lights.data(), R->lights.size() * sizeof(LightTri), cudaMemcpyHostToDevice)); }
    d.nLights = (int)R->lights.size(); d.lightTotal = acc;
    CK(cudaMalloc(&d.insts, S.insts.size() * sizeof(Instance)));
    CK(cudaMalloc(&d.spots, 512 * sizeof(SpotLight)));   // per-frame spot list (headlights + nearby lamps)
    ox_create(R->ox, S, tris, R->blasTri);
    return R;
}

void renderer_frame(Renderer* R, const Scene& S, int frameSeed, std::vector<float>& rgb, std::vector<float>& depth, bool denoise, void (*progress)(int, int)) {
    Dev& d = R->d;
    std::vector<Instance> ins = S.insts;
    for (size_t i = 0; i < ins.size(); i++) { ins[i].nodeOff = R->blasNode[S.instMesh[i]]; ins[i].triOff = R->blasTri[S.instMesh[i]]; }
    CK(cudaMemcpy(d.insts, ins.data(), ins.size() * sizeof(Instance), cudaMemcpyHostToDevice));
    int ns = (int)std::min<size_t>(512, S.spots.size());
    if (ns) CK(cudaMemcpy(d.spots, S.spots.data(), ns * sizeof(SpotLight), cudaMemcpyHostToDevice));
    d.nInst = (int)ins.size(); d.nSpots = ns;
    d.c0 = S.cam0; d.c1 = S.cam1; d.set = S.set; d.frameSeed = frameSeed;
    int w = S.set.w, h = S.set.h, n = w * h;
    if (w != R->w || h != R->h) {
        if (R->b0) { cudaFree(d.accum); cudaFree(d.alb); cudaFree(d.nrm); cudaFree(d.dep); cudaFree(R->b0); cudaFree(R->b1); }
        CK(cudaMalloc(&d.accum, n * sizeof(float3))); CK(cudaMalloc(&d.alb, n * sizeof(float3)));
        CK(cudaMalloc(&d.nrm, n * sizeof(float3))); CK(cudaMalloc(&d.dep, n * sizeof(float)));
        CK(cudaMalloc(&R->b0, n * sizeof(float3))); CK(cudaMalloc(&R->b1, n * sizeof(float3)));
        R->w = w; R->h = h;
    }
    CK(cudaMemset(d.accum, 0, n * sizeof(float3)));
    dim3 bs(16, 8), gs((w + 15) / 16, (h + 7) / 8);
    d.handle = R->ox.on ? ox_frame_ias(R->ox, S) : 0;
    for (int s = 0; s < S.set.spp; s++) {
        if (R->ox.on) ox_launch(R->ox, d, s, w, h);
        else k_sample<<<gs, bs>>>(d, s);
        CK(cudaGetLastError());
        if (progress && (s % 8 == 7 || s == S.set.spp - 1)) { CK(cudaDeviceSynchronize()); progress(s + 1, S.set.spp); }
    }
    CK(cudaDeviceSynchronize());
    k_scale<<<(n + 255) / 256, 256>>>(d.accum, R->b0, n, 1.f / S.set.spp);
    float3* cur = R->b0; float3* nxt = R->b1;
    if (denoise && R->ox.on) {
        ox_denoise(R->ox, S.set, S.cam0, R->b0, R->b1, d.alb, d.nrm, d.dep);
        cur = R->b1;
    } else if (denoise) {
        float sc = 0.9f;
        for (int it = 0; it < 4; it++) {
            k_atrous<<<gs, bs>>>(cur, nxt, d.alb, d.nrm, d.dep, w, h, 1 << it, sc, 64.f, 0.02f, 0.08f);
            std::swap(cur, nxt); sc *= 0.6f;
        }
    }
    CK(cudaDeviceSynchronize());
    rgb.resize(n * 3); depth.resize(n);
    CK(cudaMemcpy(rgb.data(), cur, n * sizeof(float3), cudaMemcpyDeviceToHost));
    CK(cudaMemcpy(depth.data(), d.dep, n * sizeof(float), cudaMemcpyDeviceToHost));
}

void renderer_destroy(Renderer* R) {
    Dev& d = R->d;
    cudaFree(d.nodes); cudaFree(d.tris); cudaFree(d.mats); cudaFree(d.triLight); cudaFree(d.lights); cudaFree(d.insts); cudaFree(d.spots);
    cudaFree(d.accum); cudaFree(d.alb); cudaFree(d.nrm); cudaFree(d.dep); cudaFree(R->b0); cudaFree(R->b1);
    delete R;
}
