// OptiX device programs: the same path tracer (path.cuh) with ray traversal on the RT cores.
// Compiled to PTX by CMake (neon_programs.ptx) and loaded by the host at runtime.
//   radiance rays: closest hit, any-hit disabled            -> payload (prim, instance, t, u, v)
//   shadow rays:   any-hit only (skips thin glass), first hit ends the ray -> payload 0 = blocked
#include <optix.h>
#include "device.cuh"

struct Params { Dev D; int sample; };
// raw storage: Params has default member initialisers (Settings), which __constant__ cannot run
extern "C" { __constant__ __align__(16) unsigned char params[sizeof(Params)]; }
__device__ __forceinline__ const Params& prm() { return *reinterpret_cast<const Params*>(params); }

__device__ bool trace(const Dev& D, V3 O, V3 Dir, float tmax, float time, Hit& h, bool shadow) {
    unsigned int p0 = 0, p1 = 0, p2 = 0, p3 = 0, p4 = 0;
    if (shadow) {
        p0 = 0u;   // blocked unless the miss program runs
        optixTrace(D.handle, make_float3(O.x, O.y, O.z), make_float3(Dir.x, Dir.y, Dir.z), 1e-4f, tmax, time, 255,
                   OPTIX_RAY_FLAG_TERMINATE_ON_FIRST_HIT | OPTIX_RAY_FLAG_DISABLE_CLOSESTHIT, 0, 1, 0, p0, p1, p2, p3, p4);
        return p0 != 0xFFFFFFFFu;
    }
    p0 = 0xFFFFFFFFu;
    optixTrace(D.handle, make_float3(O.x, O.y, O.z), make_float3(Dir.x, Dir.y, Dir.z), 1e-4f, tmax, time, 255,
               OPTIX_RAY_FLAG_DISABLE_ANYHIT, 0, 1, 0, p0, p1, p2, p3, p4);
    if (p0 == 0xFFFFFFFFu) { h.t = tmax; h.tri = -1; return false; }
    h.inst = (int)p1;
    h.tri = D.insts[h.inst].triOff + (int)p0;
    h.t = __uint_as_float(p2); h.u = __uint_as_float(p3); h.v = __uint_as_float(p4);
    return true;
}

#include "path.cuh"

extern "C" __global__ void __raygen__render() {
    uint3 i = optixGetLaunchIndex();
    render_sample(prm().D, (int)i.x, (int)i.y, prm().sample);
}

extern "C" __global__ void __closesthit__radiance() {
    float2 b = optixGetTriangleBarycentrics();
    optixSetPayload_0(optixGetPrimitiveIndex());
    optixSetPayload_1(optixGetInstanceId());
    optixSetPayload_2(__float_as_uint(optixGetRayTmax()));
    optixSetPayload_3(__float_as_uint(b.x));
    optixSetPayload_4(__float_as_uint(b.y));
}

extern "C" __global__ void __anyhit__shadow() {
    const Dev& D = prm().D;
    int tri = D.insts[optixGetInstanceId()].triOff + (int)optixGetPrimitiveIndex();
    if (D.mats[D.tris[tri].mat].glass > 0) optixIgnoreIntersection();
}

extern "C" __global__ void __miss__all() { optixSetPayload_0(0xFFFFFFFFu); }
