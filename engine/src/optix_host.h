// OptiX host side (included by render.cu): RT-core ray traversal + the OptiX AI denoiser.
//   - one GAS per mesh (built from the same BVH-ordered triangles the shader indexes), compacted
//   - per frame an IAS over the instances; moving instances go through an SRT motion transform with keys at shutter
//     open/close (hardware motion blur), static ones get a plain matrix
//   - pipeline: raygen (path.cuh), closest hit (radiance), any hit (shadow rays skip thin glass), miss
//   - denoiser: AOV model with albedo + normal guides for stills; TEMPORAL_AOV (+ screen-space flow from the
//     depth buffer and the previous camera) for frame sequences, which keeps video from flickering
// Disabled at runtime with NEON_NO_OPTIX=1 (falls back to the software BVH + a-trous filter).
#pragma once
#include <optix.h>
#include <optix_stubs.h>
#include <optix_stack_size.h>
#include <fstream>
#include <sstream>
#include <cstring>
#include <vector>

#define OK(x) do { OptixResult r_ = (x); if (r_ != OPTIX_SUCCESS) { fprintf(stderr, "OptiX %s at %s:%d\n", optixGetErrorName(r_), __FILE__, __LINE__); exit(1); } } while (0)

struct OxParams { Dev D; int sample; };

struct OX {
    bool on = false, motion = false;
    OptixDeviceContext ctx = nullptr;
    OptixModule mod = nullptr;
    OptixProgramGroup rg = nullptr, ms = nullptr, hg = nullptr;
    OptixPipeline pipe = nullptr;
    OptixShaderBindingTable sbt{};
    std::vector<OptixTraversableHandle> gas; std::vector<CUdeviceptr> gasBuf;
    CUdeviceptr inst = 0, ias = 0, iasTmp = 0, xfBuf = 0; size_t iasSize = 0, iasTmpSize = 0, nInstCap = 0;
    std::vector<OptixTraversableHandle> xfHandle;
    CUdeviceptr params = 0;
    // denoiser
    OptixDenoiser dn = nullptr; bool temporal = false; int dw = 0, dh = 0;
    CUdeviceptr state = 0, scratch = 0, flow = 0, guidePrev = 0, guideOut = 0, prevOut = 0; size_t stateSize = 0, scratchSize = 0, guidePix = 0;
    bool havePrev = false; Camera prevCam{};
};

static void ox_log(unsigned int level, const char* tag, const char* msg, void*) { if (level <= 2) fprintf(stderr, "[optix %s] %s\n", tag, msg); }

static size_t align_up(size_t x, size_t a) { return (x + a - 1) / a * a; }

// rotation matrix (rows) -> quaternion (x, y, z, w)
static void mat_quat(const Xf& m, float q[4]) {
    float r00 = m.r0.x, r01 = m.r0.y, r02 = m.r0.z, r10 = m.r1.x, r11 = m.r1.y, r12 = m.r1.z, r20 = m.r2.x, r21 = m.r2.y, r22 = m.r2.z;
    float tr = r00 + r11 + r22;
    if (tr > 0) { float s = sqrtf(tr + 1.f) * 2; q[3] = 0.25f * s; q[0] = (r21 - r12) / s; q[1] = (r02 - r20) / s; q[2] = (r10 - r01) / s; }
    else if (r00 > r11 && r00 > r22) { float s = sqrtf(1.f + r00 - r11 - r22) * 2; q[3] = (r21 - r12) / s; q[0] = 0.25f * s; q[1] = (r01 + r10) / s; q[2] = (r02 + r20) / s; }
    else if (r11 > r22) { float s = sqrtf(1.f + r11 - r00 - r22) * 2; q[3] = (r02 - r20) / s; q[0] = (r01 + r10) / s; q[1] = 0.25f * s; q[2] = (r12 + r21) / s; }
    else { float s = sqrtf(1.f + r22 - r00 - r11) * 2; q[3] = (r10 - r01) / s; q[0] = (r02 + r20) / s; q[1] = (r12 + r21) / s; q[2] = 0.25f * s; }
}
static Xf inst_xf_host(const Instance& I, float t) {
    Xf m = xf_mul(I.local, xf_rx(I.spin0 + I.spinRate * t));
    m = xf_mul(xf_rx(I.roll0 + I.rollRate * t), m);
    m = xf_mul(xf_rz(I.yaw0 + I.yawRate * t), m);
    m.t = m.t + I.pos0 + I.vel * t;
    return m;
}
static bool inst_moves(const Instance& I) {
    return I.vel.x != 0 || I.vel.y != 0 || I.vel.z != 0 || I.yawRate != 0 || I.spinRate != 0 || I.rollRate != 0;
}

static bool ox_create(OX& O, const Scene& S, const std::vector<Tri>& tris, const std::vector<int>& blasTri) {
    if (getenv("NEON_NO_OPTIX")) return false;
    if (optixInit() != OPTIX_SUCCESS) { fprintf(stderr, "[engine] OptiX not available, using the software BVH\n"); return false; }
    std::ifstream f(NEON_PTX, std::ios::binary);
    if (!f) { fprintf(stderr, "[engine] %s missing, using the software BVH\n", NEON_PTX); return false; }
    std::stringstream ss; ss << f.rdbuf(); std::string ptx = ss.str();
    CK(cudaFree(0));
    OptixDeviceContextOptions co{}; co.logCallbackFunction = ox_log; co.logCallbackLevel = 2;
    OK(optixDeviceContextCreate(0, &co, &O.ctx));
    for (auto& I : S.insts) O.motion |= inst_moves(I);

    OptixModuleCompileOptions mco{};
    mco.optLevel = OPTIX_COMPILE_OPTIMIZATION_DEFAULT; mco.debugLevel = OPTIX_COMPILE_DEBUG_LEVEL_MINIMAL;
    OptixPipelineCompileOptions pco{};
    pco.usesMotionBlur = O.motion ? 1 : 0;
    pco.traversableGraphFlags = OPTIX_TRAVERSABLE_GRAPH_FLAG_ALLOW_ANY;
    pco.numPayloadValues = 5; pco.numAttributeValues = 2;
    pco.exceptionFlags = OPTIX_EXCEPTION_FLAG_NONE;
    pco.pipelineLaunchParamsVariableName = "params";
    pco.usesPrimitiveTypeFlags = OPTIX_PRIMITIVE_TYPE_FLAGS_TRIANGLE;
    char log[4096]; size_t ls = sizeof log;
    OK(optixModuleCreate(O.ctx, &mco, &pco, ptx.c_str(), ptx.size(), log, &ls, &O.mod));

    OptixProgramGroupOptions pgo{};
    OptixProgramGroupDesc d{};
    d.kind = OPTIX_PROGRAM_GROUP_KIND_RAYGEN; d.raygen.module = O.mod; d.raygen.entryFunctionName = "__raygen__render";
    ls = sizeof log; OK(optixProgramGroupCreate(O.ctx, &d, 1, &pgo, log, &ls, &O.rg));
    d = {}; d.kind = OPTIX_PROGRAM_GROUP_KIND_MISS; d.miss.module = O.mod; d.miss.entryFunctionName = "__miss__all";
    ls = sizeof log; OK(optixProgramGroupCreate(O.ctx, &d, 1, &pgo, log, &ls, &O.ms));
    d = {}; d.kind = OPTIX_PROGRAM_GROUP_KIND_HITGROUP;
    d.hitgroup.moduleCH = O.mod; d.hitgroup.entryFunctionNameCH = "__closesthit__radiance";
    d.hitgroup.moduleAH = O.mod; d.hitgroup.entryFunctionNameAH = "__anyhit__shadow";
    ls = sizeof log; OK(optixProgramGroupCreate(O.ctx, &d, 1, &pgo, log, &ls, &O.hg));

    OptixProgramGroup groups[3] = {O.rg, O.ms, O.hg};
    OptixPipelineLinkOptions plo{}; plo.maxTraceDepth = 1;
    ls = sizeof log; OK(optixPipelineCreate(O.ctx, &pco, &plo, groups, 3, log, &ls, &O.pipe));
    OptixStackSizes st{};
    for (auto g : groups) OK(optixUtilAccumulateStackSizes(g, &st, O.pipe));
    unsigned int dcT, dcS, cont;
    OK(optixUtilComputeStackSizes(&st, 1, 0, 0, &dcT, &dcS, &cont));
    OK(optixPipelineSetStackSize(O.pipe, dcT, dcS, cont, O.motion ? 3 : 2));

    // shader binding table: header-only records
    auto rec = [&](OptixProgramGroup g) {
        char h[OPTIX_SBT_RECORD_HEADER_SIZE]; OK(optixSbtRecordPackHeader(g, h));
        CUdeviceptr p; CK(cudaMalloc((void**)&p, OPTIX_SBT_RECORD_HEADER_SIZE));
        CK(cudaMemcpy((void*)p, h, OPTIX_SBT_RECORD_HEADER_SIZE, cudaMemcpyHostToDevice));
        return p;
    };
    O.sbt.raygenRecord = rec(O.rg);
    O.sbt.missRecordBase = rec(O.ms); O.sbt.missRecordStrideInBytes = OPTIX_SBT_RECORD_HEADER_SIZE; O.sbt.missRecordCount = 1;
    O.sbt.hitgroupRecordBase = rec(O.hg); O.sbt.hitgroupRecordStrideInBytes = OPTIX_SBT_RECORD_HEADER_SIZE; O.sbt.hitgroupRecordCount = 1;

    // one GAS per mesh from the BVH-ordered triangles (primitive index + blasTri = shader triangle index)
    size_t gasBytes = 0;
    for (size_t m = 0; m < S.meshes.size(); m++) {
        size_t n = S.meshes[m].tris.size();
        if (n == 0) { O.gas.push_back(0); O.gasBuf.push_back(0); continue; }
        std::vector<float3> v(n * 3);
        for (size_t i = 0; i < n; i++) {
            const Tri& T = tris[blasTri[m] + i];
            v[3 * i] = make_float3(T.a.x, T.a.y, T.a.z); v[3 * i + 1] = make_float3(T.b.x, T.b.y, T.b.z); v[3 * i + 2] = make_float3(T.c.x, T.c.y, T.c.z);
        }
        CUdeviceptr vb; CK(cudaMalloc((void**)&vb, v.size() * sizeof(float3)));
        CK(cudaMemcpy((void*)vb, v.data(), v.size() * sizeof(float3), cudaMemcpyHostToDevice));
        unsigned int flags = OPTIX_GEOMETRY_FLAG_NONE;
        OptixBuildInput bi{}; bi.type = OPTIX_BUILD_INPUT_TYPE_TRIANGLES;
        bi.triangleArray.vertexFormat = OPTIX_VERTEX_FORMAT_FLOAT3; bi.triangleArray.vertexStrideInBytes = sizeof(float3);
        bi.triangleArray.numVertices = (unsigned)v.size(); bi.triangleArray.vertexBuffers = &vb;
        bi.triangleArray.flags = &flags; bi.triangleArray.numSbtRecords = 1;
        OptixAccelBuildOptions ao{}; ao.buildFlags = OPTIX_BUILD_FLAG_ALLOW_COMPACTION | OPTIX_BUILD_FLAG_PREFER_FAST_TRACE; ao.operation = OPTIX_BUILD_OPERATION_BUILD;
        OptixAccelBufferSizes bs; OK(optixAccelComputeMemoryUsage(O.ctx, &ao, &bi, 1, &bs));
        CUdeviceptr tmp, out, csz; CK(cudaMalloc((void**)&tmp, bs.tempSizeInBytes)); CK(cudaMalloc((void**)&out, bs.outputSizeInBytes)); CK(cudaMalloc((void**)&csz, 8));
        OptixAccelEmitDesc em{}; em.type = OPTIX_PROPERTY_TYPE_COMPACTED_SIZE; em.result = csz;
        OptixTraversableHandle h;
        OK(optixAccelBuild(O.ctx, 0, &ao, &bi, 1, tmp, bs.tempSizeInBytes, out, bs.outputSizeInBytes, &h, &em, 1));
        size_t compact; CK(cudaMemcpy(&compact, (void*)csz, 8, cudaMemcpyDeviceToHost));
        CUdeviceptr fin = out;
        if (compact < bs.outputSizeInBytes) {
            CK(cudaMalloc((void**)&fin, compact));
            OK(optixAccelCompact(O.ctx, 0, h, fin, compact, &h));
            CK(cudaDeviceSynchronize()); cudaFree((void*)out);
        } else compact = bs.outputSizeInBytes;
        cudaFree((void*)tmp); cudaFree((void*)vb); cudaFree((void*)csz);
        O.gas.push_back(h); O.gasBuf.push_back(fin); gasBytes += compact;
    }
    CK(cudaMalloc((void**)&O.params, sizeof(OxParams)));
    printf("[engine] OptiX on (RT cores): %zu GAS, %.1f MB%s\n", O.gas.size(), gasBytes / 1048576.0, O.motion ? ", motion blur" : "");
    O.on = true;
    return true;
}

// per frame: instance transforms (motion keys at shutter open/close) -> IAS
static OptixTraversableHandle ox_frame_ias(OX& O, const Scene& S) {
    size_t n = S.insts.size();
    float t0 = S.set.time, t1 = S.set.time + std::max(S.set.shutter, 1e-5f);
    size_t xfStride = align_up(sizeof(OptixSRTMotionTransform), OPTIX_TRANSFORM_BYTE_ALIGNMENT);
    if (n > O.nInstCap) {
        if (O.inst) { cudaFree((void*)O.inst); cudaFree((void*)O.xfBuf); }
        CK(cudaMalloc((void**)&O.inst, n * sizeof(OptixInstance)));
        CK(cudaMalloc((void**)&O.xfBuf, n * xfStride + OPTIX_TRANSFORM_BYTE_ALIGNMENT));
        O.nInstCap = n; O.xfHandle.assign(n, 0);
    }
    CUdeviceptr xfBase = align_up(O.xfBuf, OPTIX_TRANSFORM_BYTE_ALIGNMENT);
    std::vector<OptixInstance> in; in.reserve(n);
    std::vector<unsigned char> xfHost(n * xfStride, 0);
    for (size_t i = 0; i < n; i++) {
        OptixTraversableHandle g = O.gas[S.instMesh[i]];
        if (!g) continue;
        const Instance& I = S.insts[i];
        OptixInstance oi{};
        oi.instanceId = (unsigned)i; oi.visibilityMask = 255; oi.sbtOffset = 0; oi.flags = OPTIX_INSTANCE_FLAG_NONE;
        if (O.motion && inst_moves(I)) {
            OptixSRTMotionTransform mt{};
            mt.child = g;
            mt.motionOptions.numKeys = 2; mt.motionOptions.flags = OPTIX_MOTION_FLAG_NONE;
            mt.motionOptions.timeBegin = t0; mt.motionOptions.timeEnd = t1;
            for (int k = 0; k < 2; k++) {
                Xf X = inst_xf_host(I, k ? t1 : t0);
                float q[4]; mat_quat(X, q);
                OptixSRTData& s = mt.srtData[k];
                s = {}; s.sx = s.sy = s.sz = 1.f;
                s.qx = q[0]; s.qy = q[1]; s.qz = q[2]; s.qw = q[3];
                s.tx = X.t.x; s.ty = X.t.y; s.tz = X.t.z;
            }
            memcpy(&xfHost[i * xfStride], &mt, sizeof mt);
            if (!O.xfHandle[i]) OK(optixConvertPointerToTraversableHandle(O.ctx, xfBase + i * xfStride, OPTIX_TRAVERSABLE_TYPE_SRT_MOTION_TRANSFORM, &O.xfHandle[i]));
            float idm[12] = {1, 0, 0, 0, 0, 1, 0, 0, 0, 0, 1, 0};
            memcpy(oi.transform, idm, sizeof idm);
            oi.traversableHandle = O.xfHandle[i];
        } else {
            Xf X = inst_xf_host(I, 0.5f * (t0 + t1));
            float m[12] = {X.r0.x, X.r0.y, X.r0.z, X.t.x, X.r1.x, X.r1.y, X.r1.z, X.t.y, X.r2.x, X.r2.y, X.r2.z, X.t.z};
            memcpy(oi.transform, m, sizeof m);
            oi.traversableHandle = g;
        }
        in.push_back(oi);
    }
    if (O.motion) CK(cudaMemcpy((void*)xfBase, xfHost.data(), xfHost.size(), cudaMemcpyHostToDevice));
    CK(cudaMemcpy((void*)O.inst, in.data(), in.size() * sizeof(OptixInstance), cudaMemcpyHostToDevice));
    OptixBuildInput bi{}; bi.type = OPTIX_BUILD_INPUT_TYPE_INSTANCES;
    bi.instanceArray.instances = O.inst; bi.instanceArray.numInstances = (unsigned)in.size();
    OptixAccelBuildOptions ao{}; ao.buildFlags = OPTIX_BUILD_FLAG_PREFER_FAST_TRACE; ao.operation = OPTIX_BUILD_OPERATION_BUILD;
    OptixAccelBufferSizes bs; OK(optixAccelComputeMemoryUsage(O.ctx, &ao, &bi, 1, &bs));
    if (bs.outputSizeInBytes > O.iasSize) { if (O.ias) cudaFree((void*)O.ias); CK(cudaMalloc((void**)&O.ias, bs.outputSizeInBytes)); O.iasSize = bs.outputSizeInBytes; }
    if (bs.tempSizeInBytes > O.iasTmpSize) { if (O.iasTmp) cudaFree((void*)O.iasTmp); CK(cudaMalloc((void**)&O.iasTmp, bs.tempSizeInBytes)); O.iasTmpSize = bs.tempSizeInBytes; }
    OptixTraversableHandle h;
    OK(optixAccelBuild(O.ctx, 0, &ao, &bi, 1, O.iasTmp, O.iasTmpSize, O.ias, O.iasSize, &h, nullptr, 0));
    CK(cudaDeviceSynchronize());
    return h;
}

static void ox_launch(OX& O, const Dev& d, int sample, int w, int h) {
    OxParams p{d, sample};
    CK(cudaMemcpy((void*)O.params, &p, sizeof p, cudaMemcpyHostToDevice));
    OK(optixLaunch(O.pipe, 0, O.params, sizeof(OxParams), &O.sbt, w, h, 1));
}

// screen-space flow (pixels, previous -> current) from the primary-hit depth and the previous camera
__global__ void k_flow(float2* flow, const float* dep, Camera cur, Camera prev, int w, int h) {
    int x = blockIdx.x * blockDim.x + threadIdx.x, y = blockIdx.y * blockDim.y + threadIdx.y;
    if (x >= w || y >= h) return;
    float asp = (float)w / h;
    V3 fw = norm(cur.target - cur.pos), rt = norm(cross(fw, v3(0, 0, 1))), up = cross(rt, fw);
    float th = tanf(cur.vfov * PI / 360.f);
    float sx = (2 * (x + 0.5f) / w - 1) * th * asp, sy = (1 - 2 * (y + 0.5f) / h) * th;
    V3 dir = norm(fw + rt * sx + up * sy);
    V3 P = cur.pos + dir * fminf(dep[y * w + x], 5000.f);
    V3 pf = norm(prev.target - prev.pos), pr = norm(cross(pf, v3(0, 0, 1))), pu = cross(pr, pf);
    float pth = tanf(prev.vfov * PI / 360.f);
    V3 q = P - prev.pos; float z = dot(q, pf);
    float2 fl = make_float2(0, 0);
    if (z > 1e-3f) {
        float px = (dot(q, pr) / z / (pth * asp) + 1) * 0.5f * w - 0.5f;
        float py = (1 - dot(q, pu) / z / pth) * 0.5f * h - 0.5f;
        fl = make_float2(x - px, y - py);
    }
    flow[y * w + x] = fl;
}

static OptixImage2D img(CUdeviceptr p, int w, int h, OptixPixelFormat f, unsigned px) {
    OptixImage2D i{}; i.data = p; i.width = w; i.height = h; i.pixelStrideInBytes = px; i.rowStrideInBytes = w * px; i.format = f; return i;
}

// denoise `in` (float3, linear HDR) -> `out`, guided by albedo + world normal (+ flow for sequences)
static void ox_denoise(OX& O, const Settings& st, const Camera& cam, float3* in, float3* out, float3* alb, float3* nrm, float* dep) {
    int w = st.w, h = st.h;
    bool temporal = st.temporal != 0;
    if (!O.dn || w != O.dw || h != O.dh || temporal != O.temporal) {
        if (O.dn) { optixDenoiserDestroy(O.dn); cudaFree((void*)O.state); cudaFree((void*)O.scratch); if (O.flow) { cudaFree((void*)O.flow); cudaFree((void*)O.guidePrev); cudaFree((void*)O.guideOut); cudaFree((void*)O.prevOut); O.flow = 0; } }
        OptixDenoiserOptions opt{}; opt.guideAlbedo = 1; opt.guideNormal = 1; opt.denoiseAlpha = OPTIX_DENOISER_ALPHA_MODE_COPY;
        OK(optixDenoiserCreate(O.ctx, temporal ? OPTIX_DENOISER_MODEL_KIND_TEMPORAL_AOV : OPTIX_DENOISER_MODEL_KIND_AOV, &opt, &O.dn));
        OptixDenoiserSizes sz; OK(optixDenoiserComputeMemoryResources(O.dn, w, h, &sz));
        O.stateSize = sz.stateSizeInBytes; O.scratchSize = sz.withoutOverlapScratchSizeInBytes; O.guidePix = sz.internalGuideLayerPixelSizeInBytes;
        CK(cudaMalloc((void**)&O.state, O.stateSize)); CK(cudaMalloc((void**)&O.scratch, O.scratchSize));
        OK(optixDenoiserSetup(O.dn, 0, w, h, O.state, O.stateSize, O.scratch, O.scratchSize));
        if (temporal) {
            CK(cudaMalloc((void**)&O.flow, (size_t)w * h * sizeof(float2)));
            CK(cudaMalloc((void**)&O.guidePrev, (size_t)w * h * O.guidePix)); CK(cudaMalloc((void**)&O.guideOut, (size_t)w * h * O.guidePix));
            CK(cudaMemset((void*)O.guidePrev, 0, (size_t)w * h * O.guidePix));
            CK(cudaMalloc((void**)&O.prevOut, (size_t)w * h * sizeof(float3)));
        }
        O.dw = w; O.dh = h; O.temporal = temporal; O.havePrev = false;
        printf("[engine] OptiX denoiser: %s\n", temporal ? "temporal AOV (sequence)" : "AOV (still)");
    }
    OptixDenoiserParams dp{}; dp.blendFactor = 0.f;
    OptixDenoiserGuideLayer g{};
    g.albedo = img((CUdeviceptr)alb, w, h, OPTIX_PIXEL_FORMAT_FLOAT3, sizeof(float3));
    g.normal = img((CUdeviceptr)nrm, w, h, OPTIX_PIXEL_FORMAT_FLOAT3, sizeof(float3));
    OptixDenoiserLayer L{};
    L.input = img((CUdeviceptr)in, w, h, OPTIX_PIXEL_FORMAT_FLOAT3, sizeof(float3));
    L.output = img((CUdeviceptr)out, w, h, OPTIX_PIXEL_FORMAT_FLOAT3, sizeof(float3));
    L.type = OPTIX_DENOISER_AOV_TYPE_BEAUTY;
    if (temporal) {
        dim3 bs(16, 8), gs((w + 15) / 16, (h + 7) / 8);
        k_flow<<<gs, bs>>>((float2*)O.flow, dep, cam, O.havePrev ? O.prevCam : cam, w, h);
        g.flow = img(O.flow, w, h, OPTIX_PIXEL_FORMAT_FLOAT2, sizeof(float2));
        g.previousOutputInternalGuideLayer = img(O.guidePrev, w, h, OPTIX_PIXEL_FORMAT_INTERNAL_GUIDE_LAYER, (unsigned)O.guidePix);
        g.outputInternalGuideLayer = img(O.guideOut, w, h, OPTIX_PIXEL_FORMAT_INTERNAL_GUIDE_LAYER, (unsigned)O.guidePix);
        L.previousOutput = O.havePrev ? img(O.prevOut, w, h, OPTIX_PIXEL_FORMAT_FLOAT3, sizeof(float3)) : L.input;
        dp.temporalModeUsePreviousLayers = O.havePrev ? 1 : 0;
    }
    OK(optixDenoiserInvoke(O.dn, 0, &dp, O.state, O.stateSize, &g, &L, 1, 0, 0, O.scratch, O.scratchSize));
    if (temporal) {
        CK(cudaMemcpy((void*)O.prevOut, out, (size_t)w * h * sizeof(float3), cudaMemcpyDeviceToDevice));
        std::swap(O.guidePrev, O.guideOut);
        O.prevCam = cam; O.havePrev = true;
    }
    CK(cudaDeviceSynchronize());
}
