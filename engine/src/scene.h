// Scene description shared by the scene code (host) and the renderer (device).
#pragma once
#include <vector>
#include <string>
#include "bvh.h"

// procedural patterns evaluated in the shader at the hit point
enum Pattern : int {
    PAT_NONE = 0,
    PAT_WINDOWS,     // building facade: floors x bays of windows, some lit (u,v in metres); p0 floor h, p1 bay w, p2 lit share
    PAT_WET_ROAD,    // asphalt with puddles + rain ripples (world xy); lane paint via uv
    PAT_NEON_SIGN,   // abstract animated glyph blocks (no real text / brands); p0 cell size
    PAT_STRIPES,     // emissive scrolling light stripes; p0 period
    PAT_SIDEWALK,    // paving tiles, wet
    PAT_CARPAINT,    // metallic flakes in the base coat
    PAT_CRACKED,     // dry broken asphalt: voronoi cracks, patches, dust (world xy); faded line at v = p0 (uv) if p1 > 0
    PAT_CONCRETE,    // weathered concrete: blotches, vertical rain streaks, darker base (world pos)
    PAT_POSTER,      // abstract art screen (uv in metres, size p0 x p1, seed p2): gradient emit -> albedo colour, circle, bands
    PAT_BRICK,       // running-bond brick wall (uv in metres: u along, v up), per-brick colour variation, mortar
};

struct Material {
    V3 albedo = {0.5f, 0.5f, 0.5f};
    V3 emit = {0, 0, 0};
    float rough = 0.5f;      // base specular roughness (GGX alpha = rough^2)
    float metal = 0.f;
    float coat = 0.f;        // clear coat weight
    float coatRough = 0.03f;
    float spec = 0.5f;       // dielectric specular weight (F0 0.04 * 2 * spec)
    float glass = 0.f;       // 1 = smooth dielectric (refraction), tinted by albedo
    float ior = 1.5f;
    int pattern = PAT_NONE;
    float p0 = 0, p1 = 0, p2 = 0, p3 = 0;
    // image textures (ids from load_tex, -1 = none); uv in metres / tile size. albedo/emit multiply the sRGB maps,
    // rough multiplies the roughness map, nrmStr scales the tangent-space (OpenGL) normal map
    int tAlb = -1, tNrm = -1, tRgh = -1, tEmit = -1;
    float tileU = 1, tileV = 1, nrmStr = 1;
    float wet = 0;           // puddles: darker, glossy, clear-coated where fbm(world xy) is high
};

struct TexInfo { int off, w, h; };

// one piece of geometry (a BLAS) placed by an animated rigid transform:
// world(t) = T(pos0 + vel*t) * Rz(yaw0 + yawRate*t) * local * Rspin(spin0 + spinRate*t) about local x
struct Instance {
    int nodeOff = 0, triOff = 0;
    Xf local = xf_id();
    V3 pos0 = {0, 0, 0}, vel = {0, 0, 0};
    float yaw0 = 0, yawRate = 0;
    float spin0 = 0, spinRate = 0;
    float roll0 = 0, rollRate = 0;   // body roll about x (lean), small
};

struct SpotLight {     // analytic light (headlights, street lamps): position, direction, cone, colour * intensity (W/sr-ish)
    V3 pos, dir, col;
    float cosInner, cosOuter;
    int inst;          // -1 = static, else attached to this instance (pos/dir in instance-local space)
};

struct Camera { V3 pos, target; float vfov; float aperture; float focus; };

struct Settings {
    int w = 1920, h = 816, spp = 64, maxDepth = 4;
    float time = 0, shutter = 1.f / 48;
    float fogDensity = 0.012f, fogAlbedo = 0.9f, fogG = 0.55f;
    float fogHeight = 1e5f;     // exponential height fog: density(z) = fogDensity * exp(-z / fogHeight) (huge = uniform)
    V3 sunDir = {0, 0, 1}, sunCol = {0, 0, 0};   // directional sun (towards the sun), irradiance colour; 0 = no sun
    float sunCos = 0.99996f;    // cos of the sun's angular radius (soft shadows)
    V3 fogCol = {1, 1, 1};      // haze tint of in-scattered light
    V3 skyZenith = {0.004f, 0.004f, 0.012f}, skyHorizon = {0.06f, 0.03f, 0.09f};
    float exposure = 1.0f;
    float rain = 1.0f;          // rain streak amount (post)
    float bloom = 0.08f;
    int temporal = 0;           // 1 = frame sequence (temporal denoiser), set by main
    int debug = 0;              // 1 = primary-hit normals, 2 = primary-hit albedo, 3 = depth
    V3 lightLo = {-1e9f, -1e9f, -1e9f}, lightHi = {1e9f, 1e9f, 1e9f};   // emissive tris outside this box are not sampled as lights
};

// host-side scene: several meshes become BLASes, instances place them
struct Scene {
    std::vector<Material> mats;
    std::vector<Mesh> meshes;          // index = BLAS id
    std::vector<int> instMesh;         // instance -> mesh id
    std::vector<Instance> insts;
    std::vector<SpotLight> spots;
    Camera cam0, cam1;                 // camera at shutter open / close (interpolated)
    Settings set;
    std::vector<unsigned char> texData;   // rgb8 texels of every texture
    std::vector<TexInfo> texInfo;
    std::vector<std::string> texPath;

    int mat(const Material& m) { mats.push_back(m); return (int)mats.size() - 1; }
    int mesh() { meshes.emplace_back(); return (int)meshes.size() - 1; }
    int place(int meshId, const Instance& in) { instMesh.push_back(meshId); insts.push_back(in); return (int)insts.size() - 1; }
};

// scene entry points implemented by each scene file: geometry once, then per-frame animation (camera, settings)
void build_scene(Scene& S, int argc, char** argv);
void animate_scene(Scene& S, float t);
