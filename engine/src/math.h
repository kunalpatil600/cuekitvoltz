// Small vector / transform maths shared by host (C++) and device (CUDA). z is up, x is forward along the road.
#pragma once
#include <cmath>
#include <cstdint>

#ifdef __CUDACC__
#define HD __host__ __device__ __forceinline__
#else
#define HD inline
#endif

struct V3 { float x, y, z; };
HD V3 v3(float x, float y, float z) { return {x, y, z}; }
HD V3 v3(float s) { return {s, s, s}; }
HD V3 operator+(V3 a, V3 b) { return {a.x + b.x, a.y + b.y, a.z + b.z}; }
HD V3 operator-(V3 a, V3 b) { return {a.x - b.x, a.y - b.y, a.z - b.z}; }
HD V3 operator-(V3 a) { return {-a.x, -a.y, -a.z}; }
HD V3 operator*(V3 a, V3 b) { return {a.x * b.x, a.y * b.y, a.z * b.z}; }
HD V3 operator*(V3 a, float s) { return {a.x * s, a.y * s, a.z * s}; }
HD V3 operator*(float s, V3 a) { return {a.x * s, a.y * s, a.z * s}; }
HD V3 operator/(V3 a, float s) { float r = 1.f / s; return {a.x * r, a.y * r, a.z * r}; }
HD V3 operator/(V3 a, V3 b) { return {a.x / b.x, a.y / b.y, a.z / b.z}; }
HD V3& operator+=(V3& a, V3 b) { a.x += b.x; a.y += b.y; a.z += b.z; return a; }
HD V3& operator*=(V3& a, V3 b) { a.x *= b.x; a.y *= b.y; a.z *= b.z; return a; }
HD V3& operator*=(V3& a, float s) { a.x *= s; a.y *= s; a.z *= s; return a; }
HD float dot(V3 a, V3 b) { return a.x * b.x + a.y * b.y + a.z * b.z; }
HD V3 cross(V3 a, V3 b) { return {a.y * b.z - a.z * b.y, a.z * b.x - a.x * b.z, a.x * b.y - a.y * b.x}; }
HD float len(V3 a) { return sqrtf(dot(a, a)); }
HD V3 norm(V3 a) { float l = len(a); return l > 0 ? a / l : v3(0, 0, 1); }
HD V3 vmin(V3 a, V3 b) { return {fminf(a.x, b.x), fminf(a.y, b.y), fminf(a.z, b.z)}; }
HD V3 vmax(V3 a, V3 b) { return {fmaxf(a.x, b.x), fmaxf(a.y, b.y), fmaxf(a.z, b.z)}; }
HD float maxc(V3 a) { return fmaxf(a.x, fmaxf(a.y, a.z)); }
HD float lum(V3 a) { return 0.2126f * a.x + 0.7152f * a.y + 0.0722f * a.z; }
HD V3 lerp(V3 a, V3 b, float t) { return a + (b - a) * t; }
HD float lerpf(float a, float b, float t) { return a + (b - a) * t; }
HD float clampf(float v, float a, float b) { return fminf(fmaxf(v, a), b); }
HD float smooth(float a, float b, float x) { float t = clampf((x - a) / (b - a), 0.f, 1.f); return t * t * (3 - 2 * t); }
HD float comp(V3 a, int i) { return i == 0 ? a.x : i == 1 ? a.y : a.z; }

// rigid transform: p' = R p + t (R orthonormal, rows r0..r2) -> inverse is the transpose
struct Xf { V3 r0, r1, r2, t; };
HD Xf xf_id() { return {{1, 0, 0}, {0, 1, 0}, {0, 0, 1}, {0, 0, 0}}; }
HD V3 xf_v(const Xf& m, V3 v) { return {dot(m.r0, v), dot(m.r1, v), dot(m.r2, v)}; }
HD V3 xf_p(const Xf& m, V3 p) { return xf_v(m, p) + m.t; }
HD V3 xf_iv(const Xf& m, V3 v) { return m.r0 * v.x + m.r1 * v.y + m.r2 * v.z; }   // R^T v
HD V3 xf_ip(const Xf& m, V3 p) { return xf_iv(m, p - m.t); }
HD Xf xf_mul(const Xf& a, const Xf& b) {   // a * b (apply b first)
    V3 c0 = {b.r0.x, b.r1.x, b.r2.x}, c1 = {b.r0.y, b.r1.y, b.r2.y}, c2 = {b.r0.z, b.r1.z, b.r2.z};
    Xf o;
    o.r0 = {dot(a.r0, c0), dot(a.r0, c1), dot(a.r0, c2)};
    o.r1 = {dot(a.r1, c0), dot(a.r1, c1), dot(a.r1, c2)};
    o.r2 = {dot(a.r2, c0), dot(a.r2, c1), dot(a.r2, c2)};
    o.t = xf_p(a, b.t);
    return o;
}
HD Xf xf_rz(float a) { float c = cosf(a), s = sinf(a); return {{c, -s, 0}, {s, c, 0}, {0, 0, 1}, {0, 0, 0}}; }
HD Xf xf_ry(float a) { float c = cosf(a), s = sinf(a); return {{c, 0, s}, {0, 1, 0}, {-s, 0, c}, {0, 0, 0}}; }
HD Xf xf_rx(float a) { float c = cosf(a), s = sinf(a); return {{1, 0, 0}, {0, c, -s}, {0, s, c}, {0, 0, 0}}; }
HD Xf xf_t(V3 t) { Xf m = xf_id(); m.t = t; return m; }

// orthonormal basis around n
HD void onb(V3 n, V3& t, V3& b) {
    float s = n.z >= 0 ? 1.f : -1.f;
    float a = -1.f / (s + n.z), c = n.x * n.y * a;
    t = {1 + s * n.x * n.x * a, s * c, -s * n.x};
    b = {c, s + n.y * n.y * a, -n.y};
}

// integer hash -> [0,1)
HD uint32_t hash_u(uint32_t x) { x ^= x >> 16; x *= 0x7feb352dU; x ^= x >> 15; x *= 0x846ca68bU; x ^= x >> 16; return x; }
HD float hash1(int a, int b = 0, int c = 0) { return (hash_u((uint32_t)a * 73856093u ^ hash_u((uint32_t)b * 19349663u ^ hash_u((uint32_t)c * 83492791u))) & 0xffffff) / 16777216.f; }

static constexpr float PI = 3.14159265358979f;
